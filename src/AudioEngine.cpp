#include "PerformanceTrace.h"
#include "AudioEngine.h"
#include "AsioOutput.h"
#include <fstream>
#include <map>
#include <tuple>
#include <unordered_set>
#include "ExperimentProfile.h"
#include "PitchStretch.h"

#include <algorithm>
#include <utility>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <avrt.h>
#pragma comment(lib, "avrt.lib")

#define STB_VORBIS_IMPLEMENTATION
#define STB_VORBIS_NO_PUSHDATA_API
#pragma warning(push)
#pragma warning(disable: 4244 4456 4457 4701)
#include "../third_party/stb_vorbis.c"
#pragma warning(pop)

using Microsoft::WRL::ComPtr;

namespace {

bool decodeOggFile(const std::filesystem::path& path, std::vector<int16_t>& pcm,
    uint32_t outputRate, uint32_t outputChannels, std::wstring& error) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) { error = L"OGG 음원 파일을 열 수 없습니다: " + path.wstring(); return false; }
    const auto fileSize = input.tellg();
    if (fileSize <= 0 || fileSize > static_cast<std::streamoff>(512ull * 1024ull * 1024ull) ||
        fileSize > static_cast<std::streamoff>(std::numeric_limits<int>::max())) {
        error = L"OGG 음원 파일 크기가 유효하지 않거나 디코딩 한도를 넘었습니다: " + path.wstring();
        return false;
    }
    std::vector<unsigned char> encoded(static_cast<size_t>(fileSize));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(encoded.data()), static_cast<std::streamsize>(encoded.size()))) {
        error = L"OGG 음원 파일을 읽지 못했습니다: " + path.wstring();
        return false;
    }

    int sourceChannels = 0, sourceRate = 0;
    short* decoded = nullptr;
    const int sourceFrames = stb_vorbis_decode_memory(encoded.data(), static_cast<int>(encoded.size()),
        &sourceChannels, &sourceRate, &decoded);
    const std::unique_ptr<short, decltype(&free)> ownedDecoded(decoded, &free);
    if (sourceFrames <= 0 || !decoded || sourceChannels <= 0 || sourceRate <= 0) {
        error = L"OGG Vorbis 음원을 디코딩할 수 없습니다: " + path.wstring();
        return false;
    }

    const uint64_t outputFrames = (static_cast<uint64_t>(sourceFrames) * outputRate + static_cast<uint32_t>(sourceRate) / 2) /
        static_cast<uint32_t>(sourceRate);
    if (outputFrames == 0 || outputFrames > (512ull * 1024ull * 1024ull) / (outputChannels * sizeof(int16_t))) {
        error = L"디코딩된 OGG 음원이 메모리 한도를 넘었습니다: " + path.wstring();
        return false;
    }

    pcm.resize(static_cast<size_t>(outputFrames) * outputChannels);
    for (uint64_t frame = 0; frame < outputFrames; ++frame) {
        const double sourcePosition = static_cast<double>(frame) * sourceRate / outputRate;
        const uint64_t first = std::min<uint64_t>(static_cast<uint64_t>(sourcePosition), static_cast<uint64_t>(sourceFrames - 1));
        const uint64_t second = std::min<uint64_t>(first + 1, static_cast<uint64_t>(sourceFrames - 1));
        const float fraction = static_cast<float>(sourcePosition - first);
        for (uint32_t channel = 0; channel < outputChannels; ++channel) {
            const int sourceChannel = sourceChannels == 1 ? 0 : std::min<int>(static_cast<int>(channel), sourceChannels - 1);
            const size_t aIndex = static_cast<size_t>(first) * sourceChannels + sourceChannel;
            const size_t bIndex = static_cast<size_t>(second) * sourceChannels + sourceChannel;
            const float sample = decoded[aIndex] + (decoded[bIndex] - decoded[aIndex]) * fraction;
            pcm[static_cast<size_t>(frame) * outputChannels + channel] = static_cast<int16_t>(std::clamp(sample, -32768.0f, 32767.0f));
        }
    }
    return true;
}

// Plays interleaved stereo faster (higher) or slower (lower), by linear interpolation.
std::vector<int16_t> resampleStereo(std::span<const int16_t> input, double ratio) {
    const size_t frames = input.size() / 2;
    std::vector<int16_t> output(static_cast<size_t>(std::llround(frames / ratio)) * 2);
    for (size_t frame = 0; frame < output.size() / 2; ++frame) {
        const double at = frame * ratio;
        const size_t first = std::min(frames - 1, static_cast<size_t>(at)), second = std::min(first + 1, frames - 1);
        for (size_t channel = 0; channel < 2; ++channel) {
            const int a = input[first * 2 + channel], b = input[second * 2 + channel];
            output[frame * 2 + channel] = static_cast<int16_t>(std::clamp(a + (b - a) * (at - first), -32768.0, 32767.0));
        }
    }
    return output;
}

} // namespace

AudioEngine::AudioEngine() = default;
AudioEngine::~AudioEngine() { stop(); }

namespace {
// Endpoint selection is shared by song, preview and UI engines. No callbacks touch engine state.
std::mutex endpointMutex;
std::wstring selectedEndpoint;
std::atomic_bool defaultChanged{};
HRESULT chooseEndpoint(IMMDeviceEnumerator* enumerator, IMMDevice** device, bool* fallback=nullptr) {
    std::wstring id;
    { std::lock_guard lock(endpointMutex); id=selectedEndpoint; }
    if(!id.empty()){
        ComPtr<IMMDevice> preferred;
        DWORD state{};
        if(SUCCEEDED(enumerator->GetDevice(id.c_str(),&preferred)) &&
           SUCCEEDED(preferred->GetState(&state)) && (state&DEVICE_STATE_ACTIVE)){
            *device=preferred.Detach();
            return S_OK;
        }
        if(fallback)*fallback=true;
    }
    return enumerator->GetDefaultAudioEndpoint(eRender,eConsole,device);
}
class EndpointWatcher final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,IMMNotificationClient> {
public:
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow,ERole role,LPCWSTR) override {
        if(flow==eRender&&role==eConsole)defaultChanged.store(true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR,DWORD) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY) override {return S_OK;}
};
}
std::shared_ptr<void> AudioEngine::watchDefaultEndpoint(){
    ComPtr<IMMDeviceEnumerator> devices;
    auto watcher=Microsoft::WRL::Make<EndpointWatcher>();
    if(!watcher||FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))||
       FAILED(devices->RegisterEndpointNotificationCallback(watcher.Get())))return {};
    return std::shared_ptr<void>(watcher.Get(),[devices,watcher](void*){
        devices->UnregisterEndpointNotificationCallback(watcher.Get());
    });
}
bool AudioEngine::consumeDefaultChange(){return defaultChanged.exchange(false);}
void AudioEngine::selectEndpoint(std::wstring id){
    std::lock_guard lock(endpointMutex);
    selectedEndpoint=std::move(id);
}
std::vector<AudioEngine::Endpoint> AudioEngine::endpoints(){
    std::vector<Endpoint> out;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> list;
    UINT count{};
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)))||
       FAILED(devices->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&list))||FAILED(list->GetCount(&count)))return out;
    for(UINT i=0;i<count&&i<128;++i){
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> props;
        LPWSTR raw{};
        if(FAILED(list->Item(i,&device))||FAILED(device->GetId(&raw)))continue;
        std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> id(raw,&CoTaskMemFree);
        PROPVARIANT name{};
        if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,&props)))props->GetValue(PKEY_Device_FriendlyName,&name);
        out.push_back({raw,name.vt==VT_LPWSTR&&name.pwszVal?name.pwszVal:raw});
        PropVariantClear(&name);
    }
    return out;
}

std::vector<std::wstring> AudioEngine::asioDrivers() {
    std::vector<std::wstring> names;
    for (const auto& driver : asio_output::drivers()) names.push_back(driver.name);
    return names;
}

uint32_t AudioEngine::asioLatencyFrames() const noexcept { return asio_ ? asio_->latencyFrames() : 0; }

bool AudioEngine::deviceLost() const noexcept { return deviceLost_.load() || (asio_ && asio_->failed()); }

void AudioEngine::holdAfterDeviceLoss() noexcept {
    if (paused_) return;
    pausedPositionSeconds_ = positionSeconds();
    pausedAt_ = std::chrono::steady_clock::now();
    paused_ = true;
    if (asio_) {
        asioError_ = asio_->failureText();
        asio_->setPaused(true); // a driver asking for a reset may still be calling
    }
}

void AudioEngine::renderAsio(void* context, float* mix, uint32_t frames) {
    auto& engine = *static_cast<AudioEngine*>(context);
    const size_t samples = static_cast<size_t>(frames) * channels_;
    if (!engine.running_.load()) { std::fill_n(mix, samples, 0.0f); return; }
    engine.fillBuffer(nullptr, frames);
    std::copy_n(engine.mixBuffer_.data(), samples, mix);
}

bool AudioEngine::startAsio(double startSeconds) {
    // A driver configuring itself on first use asks to be opened again, so one refused start is retried.
    for (int attempt = 0; attempt < 2; ++attempt)
        if (openAsio(startSeconds)) return true;
    return false;
}

bool AudioEngine::openAsio(double startSeconds) {
    asio_ = asio_output::Output::open(asioDriver_, sampleRate_, framesPerBuffer_, &renderAsio, this, asioError_);
    if (!asio_) return false;
    deviceBufferFrames_ = asio_->bufferFrames();
    prepareTransport(deviceBufferFrames_, startSeconds);
    running_ = true;
    if (!asio_->start(asioError_)) {
        running_ = false;
        asio_.reset();
        deviceBufferFrames_ = 0;
        return false;
    }
    playbackEpoch_ = std::chrono::steady_clock::now();
    deviceLost_ = false;
    return true;
}

bool AudioEngine::decodeFile(const std::filesystem::path& path, AudioData& data, std::wstring& error,
    const std::atomic_bool* cancelled) const {
    BMS_TRACE_ZONE("Audio decode");
    if (bms::toLower(path.extension().wstring()) == L".ogg") {
        if (decodeOggFile(path, data.pcm, sampleRate_, channels_, error)) return true;
        data.pcm.clear(); // Try installed Windows decoders for non-Vorbis Ogg or mislabeled files.
    }
    ComPtr<IMFSourceReader> reader;
    HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader);
    if (FAILED(hr)) {
        error = L"Windows Media Foundation에서 음원을 열지 못했습니다. WAV·MP3 또는 Windows Ogg 코덱 설치를 확인하세요: " + path.wstring();
        return false;
    }

    ComPtr<IMFMediaType> outputType;
    hr = MFCreateMediaType(&outputType);
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels_);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate_);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, channels_ * sizeof(int16_t));
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate_ * channels_ * sizeof(int16_t));
    if (SUCCEEDED(hr)) hr = reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    if (SUCCEEDED(hr)) hr = reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);
    if (SUCCEEDED(hr)) hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, outputType.Get());
    if (FAILED(hr)) {
        error = L"오디오 형식을 PCM으로 변환할 수 없습니다: " + path.wstring();
        return false;
    }

    constexpr size_t maxSamples = 512ull * 1024ull * 1024ull / sizeof(int16_t);
    for (;;) {
        if (cancelled && cancelled->load()) { error = L"불러오기를 취소했습니다."; return false; }
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample);
        if (FAILED(hr)) { error = L"음원 디코딩 중 오류가 발생했습니다: " + path.wstring(); return false; }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        hr = sample->ConvertToContiguousBuffer(&buffer);
        if (FAILED(hr)) { error = L"음원 데이터를 읽을 수 없습니다: " + path.wstring(); return false; }
        BYTE* bytes = nullptr;
        DWORD maxLength = 0, currentLength = 0;
        hr = buffer->Lock(&bytes, &maxLength, &currentLength);
        if (FAILED(hr)) { error = L"음원 버퍼를 잠글 수 없습니다: " + path.wstring(); return false; }
        if (data.pcm.size() + currentLength / sizeof(int16_t) > maxSamples) {
            buffer->Unlock();
            error = L"음원 사전 디코딩 한도(512MB)를 넘었습니다: " + path.wstring();
            return false;
        }
        const auto* begin = reinterpret_cast<const int16_t*>(bytes);
        try {
            data.pcm.insert(data.pcm.end(), begin, begin + currentLength / sizeof(int16_t));
        } catch (...) {
            buffer->Unlock(); // a failed allocation must not leave the media buffer locked
            throw;
        }
        buffer->Unlock();
    }
    if (data.pcm.empty()) { error = L"음원 파일에 재생할 오디오가 없습니다: " + path.wstring(); return false; }
    if (data.pcm.size() % channels_ != 0) data.pcm.resize(data.pcm.size() - data.pcm.size() % channels_);
    return true;
}

void AudioEngine::configureDecodeRate() {
    if (decodeRateReady_) return;
    decodeRateReady_ = true;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX* format{};
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) &&
        SUCCEEDED(chooseEndpoint(enumerator.Get(),&device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.GetAddressOf()))) &&
        SUCCEEDED(client->GetMixFormat(&format))) {
        if (format->nSamplesPerSec >= 8000 && format->nSamplesPerSec <= 192000) sampleRate_ = format->nSamplesPerSec;
        CoTaskMemFree(format);
    }
}

bool AudioEngine::loadEffect(const std::wstring& effectId, const std::filesystem::path& path, std::wstring& error) {
    if (worker_.joinable() || running_) {
        error = L"오디오 출력을 멈춘 뒤 효과음을 바꿀 수 있습니다.";
        return false;
    }
    configureDecodeRate();
    auto audio = std::make_shared<AudioData>();
    if (!decodeFile(path, *audio, error)) return false;
    effects_[effectId] = std::move(audio);
    return true;
}

void AudioEngine::loadDiagnosticBeep() {
    if (worker_.joinable() || running_) return;
    configureDecodeRate();auto tone=std::make_shared<AudioData>();
    const size_t frames=static_cast<size_t>(sampleRate_*.045);tone->pcm.resize(frames*2);
    for(size_t i=0;i<frames;++i) {
        const double envelope=std::min({1.0,i/(sampleRate_*.003),(frames-1-i)/(sampleRate_*.005)});
        const auto value=static_cast<int16_t>(std::sin(i*880*6.283185307179586/sampleRate_)*5000*envelope);
        tone->pcm[i*2]=tone->pcm[i*2+1]=value;
    }
    effects_[L"fps-drop"]=std::move(tone);
}

void AudioEngine::loadReadyBpmBeep() {
    if (worker_.joinable() || running_) return;
    auto tone = std::make_shared<AudioData>();
    const size_t frames = static_cast<size_t>(sampleRate_ * .04);
    tone->pcm.resize(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const double envelope = std::min({1.0, i / (sampleRate_ * .004), (frames - 1 - i) / (sampleRate_ * .008)});
        const auto sample = static_cast<int16_t>(std::sin(i * 1040 * 6.283185307179586 / sampleRate_) * 3200 * envelope);
        tone->pcm[i * 2] = tone->pcm[i * 2 + 1] = sample;
    }
    effects_[L"ready-bpm"] = std::move(tone);
}

std::unique_ptr<AudioEngine> AudioEngine::makeSongLoader() {
    configureDecodeRate();
    auto loader = std::make_unique<AudioEngine>();
    loader->sampleRate_ = sampleRate_;
    loader->decodeRateReady_ = true;
    loader->pcmBudget_ = pcmBudget_;
    return loader;
}

void AudioEngine::adoptPreparedSong(AudioEngine& loader) {
    stop();
    songGain_=loader.songGain_;
    samples_.swap(loader.samples_);
    playbackSamples_.swap(loader.playbackSamples_);
    bgm_.swap(loader.bgm_);
    std::swap(durationSeconds_, loader.durationSeconds_);
    std::swap(slicedChart_, loader.slicedChart_);
    std::swap(preparedRate_, loader.preparedRate_);
    std::swap(preparedTranspose_, loader.preparedTranspose_);
    std::swap(songPcmBytes_, loader.songPcmBytes_);
    std::swap(ratePcmBytes_, loader.ratePcmBytes_);
    nextBgm_ = 0;
    triggeredSlices_.clear();
}

bool AudioEngine::prepare(const bms::Chart& chart, std::wstring& error, const std::atomic_bool* cancelled,
    bool tolerateDecodeFailures, size_t* decodeFailureCount) {
    configureDecodeRate();
    if (decodeFailureCount) *decodeFailureCount = 0;
    releaseSong();
    double duration = 0;
    decltype(samples_) samples;
    decltype(bgm_) bgm;
    size_t decodedBytes = 0;
    const auto reservePcm = [&](size_t sampleCount) {
        if (sampleCount > (pcmBudget_ - decodedBytes) / sizeof(int16_t)) {
            error = L"채보의 음원이 전체 PCM 메모리 한도를 넘었습니다.";
            return false;
        }
        decodedBytes += sampleCount * sizeof(int16_t);
        return true;
    };
    const auto cancelledLoading = [&] {
        if (!cancelled || !cancelled->load()) return false;
        error = L"불러오기를 취소했습니다.";
        return true;
    };
    const auto countPcm = [](const auto& bank) {
        size_t bytes = 0;
        std::unordered_set<const AudioData*> counted;
        for (const auto& [id, sample] : bank) {
            const auto* owner = sample->stem ? sample->stem.get() : sample.get();
            if (counted.insert(owner).second) bytes += owner->pcm.size() * sizeof(int16_t);
        }
        return bytes;
    };
    BMS_TRACE_ZONE("Audio prepare");
    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> decodedFiles;
    for (const auto& [id, path] : chart.samples) {
        if (cancelledLoading()) return false;
        const auto pathKey = bms::toLower(path.lexically_normal().wstring());
        auto existing = decodedFiles.find(pathKey);
        if (existing != decodedFiles.end()) {
            samples[id] = existing->second;
            continue;
        }
        auto audio = std::make_shared<AudioData>();
        if (!decodeFile(path, *audio, error, cancelled)) {
            if (cancelled && cancelled->load()) return false;
            if (tolerateDecodeFailures) {
                if (decodeFailureCount) ++*decodeFailureCount;
                continue;
            }
            return false;
        }
        if (!reservePcm(audio->pcm.size())) return false;
        samples[id] = audio;
        decodedFiles[pathKey] = std::move(audio);
    }
    using EffectKey = std::tuple<size_t, double, double>;
    std::unordered_map<const AudioData*, std::map<EffectKey, std::shared_ptr<AudioData>>> transformedFiles;
    for(auto& [id,audio]:samples) {
        if (cancelledLoading()) return false;
        const auto key=chart.objectBase==62?id:bms::toLower(id);
        const auto fx=chart.sampleEffects.find(key);
        if(fx==chart.sampleEffects.end() && chart.wavVolume==100) continue;
        const double pitch=fx==chart.sampleEffects.end()?1.0:std::pow(2.0,(fx->second.pitch-60)/12.0);
        const double gain=chart.wavVolume/100.0*(fx==chart.sampleEffects.end()?1.0:fx->second.volume/100.0);
        const size_t sourceFrames=audio->pcm.size()/channels_;
        double frames=sourceFrames/pitch;
        if(fx!=chart.sampleEffects.end() && fx->second.durationMilliseconds>0)
            frames=std::min(frames,fx->second.durationMilliseconds*sampleRate_/1000);
        if (!std::isfinite(frames) || frames < 0 ||
            frames > static_cast<double>(pcmBudget_ / (channels_ * sizeof(int16_t))) ||
            !std::isfinite(gain)) {
            error = L"채보의 변환 음원이 전체 PCM 메모리 한도를 넘었거나 유효하지 않습니다.";
            return false;
        }
        const size_t outputFrames=static_cast<size_t>(frames);
        if (pitch == 1.0 && gain == 1.0 && outputFrames == sourceFrames) continue;
        auto& transformed = transformedFiles[audio.get()][{outputFrames, pitch, gain}];
        if (transformed) { audio = transformed; continue; }
        if (!reservePcm(outputFrames * channels_)) return false;
        transformed=std::make_shared<AudioData>();
        transformed->pcm.resize(outputFrames*channels_);
        for(size_t frame=0;frame<outputFrames;++frame) {
            const double at=frame*pitch;const auto first=std::min(sourceFrames-1,static_cast<size_t>(at));const auto second=std::min(first+1,sourceFrames-1);
            for(size_t c=0;c<channels_;++c) transformed->pcm[frame*channels_+c]=static_cast<int16_t>(std::clamp(
                (audio->pcm[first*channels_+c]+(audio->pcm[second*channels_+c]-audio->pcm[first*channels_+c])*(at-first))*gain,-32768.0,32767.0));
        }
        audio=transformed;
    }
    transformedFiles.clear();
    decodedFiles.clear();
    decodedBytes = countPcm(samples);
    // bmson stems are decoded once, then sliced at authored pulse boundaries.
    // A restarted stem is often cut at the same range again; equal ranges share one buffer.
    std::map<std::tuple<const AudioData*, size_t, size_t>, std::shared_ptr<AudioData>> cuts;
    struct CutUsage { size_t samples{}, ranges{}; bool compact{}; };
    std::unordered_map<const AudioData*, CutUsage> usage;
    for(const auto& [id,slice]:chart.sampleSlices) {
        if (cancelledLoading()) return false;
        const auto source=samples.find(slice.source);if(source==samples.end())continue;
        const auto& pcm=source->second->pcm;const size_t frames=pcm.size()/channels_;
        const size_t first=static_cast<size_t>(std::min(static_cast<double>(frames), std::max(0.0, slice.offset * sampleRate_)));
        const size_t length=slice.duration<0?frames-first:static_cast<size_t>(std::clamp(
            std::max(0.0, slice.duration * sampleRate_), 0.0, static_cast<double>(frames-first)));
        auto& sliced=cuts[{source->second.get(),first,length}];
        if (!sliced) {
            sliced=std::make_shared<AudioData>();
            sliced->stem = source->second;
            sliced->offset = first * channels_;
            sliced->length = length * channels_;
            auto& used = usage[sliced->stem.get()];
            used.samples += sliced->length;
            ++used.ranges;
        }
        samples[id]=sliced;
    }
    // Remove stem IDs before rate preparation. Dense cuts share immutable storage.
    // For sparse stems retain only the smaller set of distinct cuts.
    for(const auto& [id,slice]:chart.sampleSlices) samples.erase(slice.source);
    // Rounding each pulse interval down can leave a frame per cut unused.
    // Copy only if it saves more than that and the temporary storage fits.
    for (auto& [stem, used] : usage) {
        if (used.samples + used.ranges * channels_ >= stem->pcm.size()) continue;
        if (used.samples > (pcmBudget_ - decodedBytes) / sizeof(int16_t)) continue;
        decodedBytes += used.samples * sizeof(int16_t);
        used.compact = true;
    }
    for (auto& [key, cut] : cuts) {
        if (cancelledLoading()) return false;
        if (!usage.at(cut->stem.get()).compact) continue;
        const auto range = cut->samples();
        cut->pcm.assign(range.begin(), range.end());
        cut->stem.reset();
    }
    if (!cuts.empty()) decodedBytes = countPcm(samples);
    for(const auto& [id,group]:chart.sampleGroups) {
        if (cancelledLoading()) return false;
        size_t size=0;
        for(const auto& member:group)if(samples.contains(member))size=std::max(size,samples.at(member)->samples().size());
        if (!reservePcm(size)) return false;
        auto combined=std::make_shared<AudioData>();
        combined->pcm.resize(size);std::set<std::wstring> seen;
        for(const auto& member:group)if(seen.insert(member).second && samples.contains(member)) {
            const auto pcm=samples.at(member)->samples();
            for(size_t i=0;i<pcm.size();++i)combined->pcm[i]=static_cast<int16_t>(std::clamp(int(combined->pcm[i])+int(pcm[i]),-32768,32767));
        }
        samples[id]=std::move(combined);
    }
    bgm = bgmSchedule(chart, samples, duration);
    if (cancelledLoading()) return false;
    songPcmBytes_ = countPcm(samples);
    songGain_=1;
    samples_.swap(samples);
    bgm_.swap(bgm);
    durationSeconds_ = duration;
    slicedChart_ = chart.bmson;
    error.clear();
    return true;
}

std::vector<AudioEngine::BgmFrame> AudioEngine::bgmSchedule(const bms::Chart& chart,
    const std::unordered_map<std::wstring, std::shared_ptr<AudioData>>& samples, double& duration) const {
    duration = chart.durationSeconds;
    for (const auto& note : chart.notes) if (samples.contains(note.sampleId))
        duration = std::max(duration, note.timeSeconds + samples.at(note.sampleId)->samples().size() / double(sampleRate_ * channels_));
    std::vector<BgmFrame> bgm;
    for (const auto& event : chart.bgm)
        bgm.push_back({ static_cast<uint64_t>(std::max(0.0, event.timeSeconds) * sampleRate_), event.sampleId });
    std::stable_sort(bgm.begin(), bgm.end(), [](const BgmFrame& a, const BgmFrame& b) { return a.frame < b.frame; });
    for (const auto& event : bgm) {
        if (!samples.contains(event.id)) continue;
        const double sampleLength = static_cast<double>(samples.at(event.id)->samples().size()) / (sampleRate_ * channels_);
        duration = std::max(duration, static_cast<double>(event.frame) / sampleRate_ + sampleLength);
    }
    return bgm;
}

void AudioEngine::rescheduleSong(const bms::Chart& chart) {
    if (running_ || worker_.joinable()) return; // the render thread reads the schedule without a lock
    double duration = 0;
    bgm_ = bgmSchedule(chart, samples_, duration);
    durationSeconds_ = duration;
    nextBgm_ = 0;
}

bool AudioEngine::start(std::wstring& error) { return startOutput(error, false); }
bool AudioEngine::preparePlaybackRate(double rate, std::wstring& error, const std::atomic_bool* cancelled,
    double transpose) {
    if (!std::isfinite(rate) || rate < 0.1 || rate > 10.0 || running_ ||
        !std::isfinite(transpose) || transpose < 0.5 || transpose > 2.0) {
        error = L"배속 음원을 준비할 수 없는 상태입니다."; return false;
    }
    if (rate == preparedRate_ && transpose == preparedTranspose_) return true;
    playbackSamples_.clear(); preparedRate_ = preparedTranspose_ = 1.0; ratePcmBytes_ = 0;
    if (rate == 1.0 && transpose == 1.0) return true;
    try {
        std::unordered_map<const AudioData*, std::shared_ptr<AudioData>> unique;
        size_t total = 0;
        const size_t available = std::min<size_t>(pcmBudget_ - songPcmBytes_, 1024ull * 1024 * 1024);
        decltype(playbackSamples_) playbackSamples;
        for (const auto& [id, sample] : samples_) {
            if (cancelled && cancelled->load()) return false;
            auto& stretched = unique[sample.get()];
            if (!stretched) {
                const auto outputFrames = std::llround((sample->samples().size() / channels_) / rate);
                if (static_cast<uint64_t>(outputFrames) > (available - total) / (channels_ * sizeof(int16_t))) {
                    error = L"채보의 배속 음원이 전체 PCM 메모리 한도를 넘었습니다.";
                    return false;
                }
                stretched = std::make_shared<AudioData>();
                // Move the pitch by resampling, then bring the length to the song's speed keeping that pitch.
                // FREQUENCY (rate equal to transpose) is the resampling alone.
                std::vector<int16_t> shifted;
                if (transpose != 1.0) shifted = resampleStereo(sample->samples(), transpose);
                if (!stretchPitchPreserving(transpose != 1.0 ? std::span<const int16_t>(shifted) : sample->samples(), sampleRate_, rate / transpose,
                    stretched->pcm, cancelled)) return false;
                total += stretched->samples().size()*sizeof(int16_t);
            }
            playbackSamples[id] = stretched;
        }
        playbackSamples_.swap(playbackSamples);
        ratePcmBytes_ = total;
        preparedRate_ = rate;
        preparedTranspose_ = transpose;
        return true;
    } catch (...) {
        error = L"피치를 유지하는 배속 음원 준비에 실패했습니다.";
        return false;
    }
}
// Worker-only, one second of stereo scratch space. Limit event metadata and
// work for pathological charts. Cache slots are shared by foreground/preview.
void AudioEngine::normalize(const bms::Chart& chart,const std::filesystem::path& root,const std::atomic_bool* cancel) {
    if(!sampleRate_||durationSeconds_>1200||bgm_.size()>200000||chart.notes.size()>100000)return;
    struct Event {uint64_t start;std::span<const int16_t> pcm;};
    std::vector<Event> events;
    uint64_t hash=1469598103934665603ull;
    auto add=[&](uint64_t word){hash=(hash^word)*1099511628211ull;};
    add(sampleRate_);
    for(auto c:chart.sha256)add(c);
    std::unordered_map<const AudioData*,uint64_t> digests;
    uint64_t work{};
    auto schedule=[&](uint64_t start,const std::wstring& id){
        auto it=samples_.find(id);
        if(it==samples_.end()||cancel->load())return;
        auto pcm=it->second->samples();
        auto [d,fresh]=digests.try_emplace(it->second.get(),0);
        if(fresh){
            for(size_t i=0;i<pcm.size();++i){
                if(!(i%65536)&&cancel->load())return;
                d->second=(d->second^uint16_t(pcm[i]))*1099511628211ull;
            }
        }
        add(start);add(pcm.size());add(d->second);
        events.push_back({start*2,pcm});
        work+=pcm.size();
    };
    for(auto& e:bgm_)schedule(e.frame,e.id);
    for(auto& n:chart.notes){
        schedule(uint64_t(std::max(0.,n.timeSeconds)*sampleRate_),n.sampleId);
        if(n.longNote())schedule(uint64_t(std::max(0.,n.timeSeconds+n.lengthSeconds)*sampleRate_),n.endSampleId);
    }
    if(cancel->load()||events.empty()||work>600000000)return;
    auto dir=root/L"VolumeCache";
    auto file=dir/(std::to_wstring(hash%1024)+L".gain");
    uint64_t key{};float gain{};
    if(std::ifstream(file)>>key>>gain && key==hash && gain>0 && gain<=4){songGain_=gain;return;}
    std::sort(events.begin(),events.end(),[](auto& a,auto& b){return a.start<b.start;});
    std::vector<float> mix(sampleRate_*2);
    double peak{},energy{};
    uint64_t count{};
    size_t first{};
    for(uint64_t base=0;first<events.size();base+=mix.size()){
        if(cancel->load()||base>uint64_t(sampleRate_)*2400)return;
        std::fill(mix.begin(),mix.end(),0.f);
        for(size_t i=first;i<events.size()&&events[i].start<base+mix.size();++i){
            auto& e=events[i];
            const auto end=std::min(base+mix.size(),e.start+e.pcm.size());
            for(auto j=std::max(base,e.start);j<end;++j)mix[j-base]+=e.pcm[j-e.start];
            if(i==first&&end==e.start+e.pcm.size())++first;
        }
        double block{};
        for(double x:mix){peak=std::max(peak,std::abs(x));block+=x*x;}
        if(block>mix.size()*1024.){energy+=block;count+=mix.size();}
    }
    if(!count||!peak)return;
    songGain_=float(std::min({4.,30000./peak,3600./std::sqrt(energy/count)}));
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    if(!ec)std::ofstream(file)<<hash<<' '<<songGain_;
}

bool AudioEngine::setReplayRate(double rate){
    if(!replayClock_||!audioClient_||paused_)return false;
    IAudioClockAdjustment* clock{};
    if(FAILED(audioClient_->GetService(IID_PPV_ARGS(&clock))))return false;
    const auto hr=clock->SetSampleRate(float(sampleRate_*rate));
    clock->Release();
    if(FAILED(hr))return false;
    if(!replayMixClock_){
        positionSeconds();
        const double position=unsmoothedPositionSeconds_; // the smoothed one may still be settling
        if(position-static_cast<double>(transportStartFrame_)/sampleRate_>0.2*playbackRate_)
            replayLagSeconds_=std::clamp((consumedPositionSeconds()-position)/playbackRate_,0.0,0.1);
        replayMixClock_=true;
    }
    replaySpeed_=rate;
    smoother_.reset();
    return true;
}

bool AudioEngine::startAt(double seconds, std::wstring& error, double playbackRate) {
    if (!std::isfinite(seconds) || seconds < 0 || seconds > durationSeconds_ ||
        !std::isfinite(playbackRate) || playbackRate < 0.1 || playbackRate > 10.0) {
        error = L"재생 시작 위치 또는 재생 속도가 올바르지 않습니다.";
        return false;
    }
    return startOutput(error, false, seconds, playbackRate);
}

bool AudioEngine::startEffectsOnly(std::wstring& error) { return startOutput(error, true); }

bool AudioEngine::pause() noexcept {
    if (!running_ || (!audioClient_ && !asio_)) return false;
    if (paused_) return true;
    pausedPositionSeconds_ = positionSeconds();
    pausedAt_ = std::chrono::steady_clock::now();
    paused_ = true;
    if (asio_) { asio_->setPaused(true); return true; } // the driver keeps running on silence
    std::lock_guard lock(deviceMutex_);
    if (!audioClient_ || FAILED(audioClient_->Stop())) {
        paused_ = false;
        return false;
    }
    return true;
}

bool AudioEngine::resume() noexcept {
    if (!running_ || (!audioClient_ && !asio_)) return false;
    if (!paused_) return true;
    if (asio_) {
        if (deviceLost()) return false;
        if (pausedAt_ != std::chrono::steady_clock::time_point{})
            playbackEpoch_ += std::chrono::steady_clock::now() - pausedAt_;
        pausedAt_ = {};
        paused_ = false;
        asio_->setPaused(false);
        return true;
    }
    std::lock_guard lock(deviceMutex_);
    if (!audioClient_) return false;
    if (pausedAt_ != std::chrono::steady_clock::time_point{})
        playbackEpoch_ += std::chrono::steady_clock::now() - pausedAt_;
    pausedAt_ = {};
    // An event-driven exclusive stream can stall after Stop()/Start(): its buffer events no longer line up.
    // Empty it and open it again as at the first start; the device clock restarts, so keep what was played.
    if (exclusiveModeActive_) {
        UINT64 position{};
        if (!audioClock_ || !clockFrequency_ || FAILED(audioClock_->GetPosition(&position, nullptr)) ||
            FAILED(audioClient_->Reset())) return false;
        playedBeforeResetSeconds_ += static_cast<double>(position) / clockFrequency_;
        // The queued audio was dropped with the reset, so mix from what was actually heard.
        nextFrame_ = static_cast<uint64_t>(std::llround(transportStartFrame_ / playbackRate_) +
            std::llround(playedBeforeResetSeconds_ * sampleRate_)) + skippedFrames_.load();
        ResetEvent(audioEvent_);
        if (!renderAvailable()) return false;
    }
    // The frames taken before the pause are not older for it.
    if (consumedAt_.load()) consumedAt_ = std::chrono::steady_clock::now().time_since_epoch().count();
    if (FAILED(audioClient_->Start())) return false;
    paused_ = false;
    return true;
}

bool AudioEngine::exclusiveFormatAvailable() {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX* mix{};
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) ||
        FAILED(chooseEndpoint(enumerator.Get(),&device)) ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.GetAddressOf()))) ||
        FAILED(client->GetMixFormat(&mix))) return false;
    WAVEFORMATEXTENSIBLE format{};
    OutputSample sample{};
    const bool found = findExclusiveFormat(client.Get(), mix->nSamplesPerSec, mix, format, sample);
    CoTaskMemFree(mix);
    return found;
}

bool AudioEngine::startOutput(std::wstring& error, bool effectsOnly, double startSeconds, double playbackRate) {
    stop();
    exclusiveModeFallback_ = false;
    // System sounds use no song bank, so there is nothing to prepare for them. A restart keeps the
    // pitch the bank was prepared with.
    if (!effectsOnly && !preparePlaybackRate(playbackRate, error, nullptr, preparedTranspose_)) return false;
    framesPerBuffer_ = requestedBufferFrames_.load();
    if ((effectsOnly && effects_.empty()) || (!effectsOnly && samples_.empty() && effects_.empty())) {
        error = L"재생할 음원이 없습니다."; return false;
    }
    effectsOnly_ = effectsOnly;
    playbackRate_ = playbackRate;
    if (!asioDriver_.empty() && !effectsOnly && !replayClock_) {
        asioError_.clear();
        if (startAsio(startSeconds)) return true;
        exclusiveModeFallback_ = true;
    }
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
    endpointFallback_=false;
    if (SUCCEEDED(hr)) hr = chooseEndpoint(enumerator.Get(),&device,&endpointFallback_);
    if (SUCCEEDED(hr)) hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&audioClient_));
    if (FAILED(hr)) { error = L"WASAPI 오디오 출력 장치를 열지 못했습니다."; stop(); return false; }
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(channels_);
    format.nSamplesPerSec = sampleRate_;
    playbackRate_ = playbackRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(channels_ * sizeof(int16_t));
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if(!framesPerBuffer_){
        REFERENCE_TIME period{}, minimum{};
        if(SUCCEEDED(audioClient_->GetDevicePeriod(&period,&minimum)) && period>0)
            framesPerBuffer_=static_cast<uint32_t>(std::clamp(std::ceil(double(period)*sampleRate_/1e7),32.,4096.));
        else framesPerBuffer_=256;
    }
    WAVEFORMATEX* deviceFormat{};
    audioClient_->GetMixFormat(&deviceFormat);
    const std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> ownedDeviceFormat(deviceFormat, &CoTaskMemFree);
    const bool floatFormat = deviceFormat && deviceFormat->wBitsPerSample == 32 &&
        (deviceFormat->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
        (deviceFormat->wFormatTag == WAVE_FORMAT_EXTENSIBLE && deviceFormat->cbSize >= 22 &&
        IsEqualGUID(reinterpret_cast<WAVEFORMATEXTENSIBLE*>(deviceFormat)->SubFormat, MFAudioFormat_Float)));
    const bool sharedFloat = floatFormat && deviceFormat->nSamplesPerSec == format.nSamplesPerSec && deviceFormat->nChannels >= 1 && deviceFormat->nChannels <= 8;
    outputSample_ = sharedFloat ? OutputSample::Float32 : OutputSample::Int16;
    outputChannels_ = sharedFloat ? deviceFormat->nChannels : channels_;
    WAVEFORMATEX* streamFormat = sharedFloat ? deviceFormat : &format;
    const DWORD flags = (replayClock_?AUDCLNT_STREAMFLAGS_RATEADJUST:0) | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (sharedFloat ? 0 : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY);
    ComPtr<IAudioClient3> lowLatency;
    bool initialized = false;
    uint32_t sharedPeriod = 0;
    const bool requestExclusive = !replayClock_ && exclusiveOutputRequested_.load(std::memory_order_relaxed);
    exclusiveModeActive_ = false;
    if (requestExclusive) {
        WAVEFORMATEXTENSIBLE exclusiveFormat{};
        OutputSample exclusiveSample{};
        if (findExclusiveFormat(audioClient_, sampleRate_, deviceFormat, exclusiveFormat, exclusiveSample)) {
            const WAVEFORMATEX* wanted = &exclusiveFormat.Format;
            REFERENCE_TIME minimumPeriod{};
            REFERENCE_TIME duration = static_cast<REFERENCE_TIME>(
                (static_cast<uint64_t>(framesPerBuffer_) * 10'000'000ull + sampleRate_ - 1) / sampleRate_);
            if (SUCCEEDED(audioClient_->GetDevicePeriod(nullptr, &minimumPeriod)))
                duration = std::max(duration, minimumPeriod);

            constexpr DWORD exclusiveFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
            hr = audioClient_->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, exclusiveFlags, duration, duration, wanted, nullptr);
            if (hr == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
                UINT32 alignedFrames{};
                if (SUCCEEDED(audioClient_->GetBufferSize(&alignedFrames)) && alignedFrames > 0) {
                    const REFERENCE_TIME alignedDuration = static_cast<REFERENCE_TIME>(
                        (static_cast<uint64_t>(alignedFrames) * 10'000'000ull + wanted->nSamplesPerSec / 2) /
                        wanted->nSamplesPerSec);
                    audioClient_->Release(); audioClient_ = nullptr;
                    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&audioClient_));
                    if (SUCCEEDED(hr))
                        hr = audioClient_->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, exclusiveFlags,
                            alignedDuration, alignedDuration, wanted, nullptr);
                }
            }
            initialized = SUCCEEDED(hr);
            if (initialized) {
                exclusiveModeActive_ = true;
                outputSample_ = exclusiveSample;
                outputChannels_ = exclusiveFormat.Format.nChannels;
            }
        }
    }
    if (!initialized) {
        if (requestExclusive) {
            exclusiveModeFallback_ = true;
            lowLatency.Reset();
            if (audioClient_) { audioClient_->Release(); audioClient_ = nullptr; }
            hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&audioClient_));
            if (FAILED(hr)) { error = L"WASAPI 출력 장치를 다시 열지 못했습니다."; stop(); return false; }
        }
        if (!replayClock_ && SUCCEEDED(audioClient_->QueryInterface(IID_PPV_ARGS(&lowLatency)))) {
            UINT32 defaultPeriod{}, fundamental{}, minimum{}, maximum{};
            hr = lowLatency->GetSharedModeEnginePeriod(streamFormat, &defaultPeriod, &fundamental, &minimum, &maximum);
            if (SUCCEEDED(hr) && fundamental > 0) {
                const UINT32 period = std::clamp(((framesPerBuffer_ + fundamental - 1) / fundamental) * fundamental, minimum, maximum);
                initialized = SUCCEEDED(lowLatency->InitializeSharedAudioStream(flags, period, streamFormat, nullptr));
                if (initialized) sharedPeriod = period;
            }
        }
        if (!initialized) hr = audioClient_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, streamFormat, nullptr);
    }
    if (!initialized && FAILED(hr)) { error = L"WASAPI 오디오 버퍼를 준비하지 못했습니다."; stop(); return false; }
    audioEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    hr = audioEvent_ && stopEvent_ ? audioClient_->SetEventHandle(audioEvent_) : E_OUTOFMEMORY;
    if (SUCCEEDED(hr)) hr = audioClient_->GetBufferSize(&deviceBufferFrames_);
    if (SUCCEEDED(hr)) hr = audioClient_->GetService(IID_PPV_ARGS(&renderClient_));
    if (SUCCEEDED(hr)) hr = audioClient_->GetService(IID_PPV_ARGS(&audioClock_));
    if (SUCCEEDED(hr)) hr = audioClock_->GetFrequency(&clockFrequency_);
    if (FAILED(hr)) { error = L"WASAPI 출력 서비스를 준비하지 못했습니다."; stop(); return false; }
    // Shared mode reports a device buffer of about two default periods whatever was asked for, and a new
    // key sound waits behind everything queued in it. Queue only what the engine takes per period plus the
    // requested block. A rate-adjusted replay drains faster than that, so it keeps the whole buffer.
    queueTargetFrames_ = deviceBufferFrames_;
    if (!exclusiveModeActive_) {
        REFERENCE_TIME defaultPeriod{};
        if (!sharedPeriod && SUCCEEDED(audioClient_->GetDevicePeriod(&defaultPeriod, nullptr)) && defaultPeriod > 0)
            sharedPeriod = static_cast<uint32_t>((static_cast<uint64_t>(defaultPeriod) * sampleRate_ + 9'999'999) / 10'000'000);
        if (sharedPeriod && !replayClock_)
            queueTargetFrames_ = std::min(deviceBufferFrames_, sharedPeriod + framesPerBuffer_);
    }
    enginePeriodFrames_ = sharedPeriod;
    LARGE_INTEGER qpcFrequency{};
    if (QueryPerformanceFrequency(&qpcFrequency) && qpcFrequency.QuadPart > 0)
        qpcFrequency_ = static_cast<uint64_t>(qpcFrequency.QuadPart);
    prepareTransport(deviceBufferFrames_, startSeconds);
    running_ = true;
    if (!renderAvailable() || FAILED(audioClient_->Start())) {
        error = L"WASAPI 오디오 출력을 시작하지 못했습니다."; stop(); return false;
    }
    playbackEpoch_ = std::chrono::steady_clock::now();
    deviceLost_ = false;
    renderWorkerActive_ = true;
    worker_ = std::thread(&AudioEngine::workerLoop, this);
    return true;
}

void AudioEngine::prepareTransport(uint32_t mixFrames, double startSeconds) {
    mixBuffer_.resize(static_cast<size_t>(mixFrames) * channels_);
    voices_.reserve(4096); // the render thread must not grow it
    triggeredSlices_.clear();
    if (slicedChart_) for (const auto& sample : samples_) triggeredSlices_.emplace(sample.first, false);
    equalizer_.reset();
    keyBus_.resize(mixBuffer_.size());
    bgmBus_.resize(mixBuffer_.size());
    rack_.prepare(sampleRate_);
    transportStartFrame_ = static_cast<uint64_t>(startSeconds * sampleRate_);
    lastRawPositionSeconds_ = lastPositionSeconds_ = static_cast<double>(transportStartFrame_) / sampleRate_;
    useWallClock_ = false;
    playedBeforeResetSeconds_ = 0;
    skippedFrames_ = 0;
    replayMixClock_ = false; // a new stream runs at normal speed until setReplayRate()
    replaySpeed_ = 1;
    consumedAt_ = 0;
    nextFrame_ = static_cast<uint64_t>(std::llround(transportStartFrame_ / playbackRate_)); nextBgm_ = 0; voices_.clear();
    musicFadeStartFrame_ = nextFrame_.load(std::memory_order_relaxed);
    const uint64_t fadeFrames = musicFadeDurationFrames_.load(std::memory_order_relaxed);
    musicFadeEndFrame_ = fadeFrames > std::numeric_limits<uint64_t>::max() - musicFadeStartFrame_
        ? std::numeric_limits<uint64_t>::max() : musicFadeStartFrame_ + fadeFrames;
    { std::lock_guard lock(triggerMutex_); pendingTriggers_.clear(); pendingEffect_.clear(); }
}

void AudioEngine::requestStop() noexcept {
    running_ = false;
    if (stopEvent_) SetEvent(stopEvent_);
}

void AudioEngine::stop() {
    requestStop();
    paused_ = false;
    pausedAt_ = {};
    pausedPositionSeconds_ = 0;
    if (worker_.joinable()) worker_.join();
    renderWorkerActive_ = false;
    asio_.reset(); // returns once the driver has stopped calling
    if (audioClient_) { audioClient_->Stop(); audioClient_->Reset(); }
    if (audioClock_) { audioClock_->Release(); audioClock_ = nullptr; }
    if (renderClient_) { renderClient_->Release(); renderClient_ = nullptr; }
    if (audioClient_) { audioClient_->Release(); audioClient_ = nullptr; }
    deviceBufferFrames_ = queueTargetFrames_ = enginePeriodFrames_ = 0; clockFrequency_ = 0;
    if (audioEvent_) { CloseHandle(audioEvent_); audioEvent_ = nullptr; }
    if (stopEvent_) { CloseHandle(stopEvent_); stopEvent_ = nullptr; }
    mixBuffer_.clear(); voices_.clear();
    playbackEpoch_ = {};
    qpcFrequency_ = 0;
    lastRawPositionSeconds_ = lastPositionSeconds_ = 0;
    useWallClock_ = false;
    exclusiveModeActive_ = false;
    { std::lock_guard lock(triggerMutex_); pendingTriggers_.clear(); pendingEffect_.clear(); }
}

void AudioEngine::releaseSong() {
    stop();triggeredSlices_.clear();slicedChart_=false;
    playbackSamples_.clear(); playbackSamples_.rehash(0); preparedRate_ = preparedTranspose_ = 1.0;
    samples_.clear(); samples_.rehash(0);
    songPcmBytes_ = ratePcmBytes_ = 0;
    std::vector<BgmFrame>().swap(bgm_);
    std::vector<Voice>().swap(voices_);
    std::vector<float>().swap(mixBuffer_);
    durationSeconds_ = 0;
}

void AudioEngine::trigger(const std::wstring& sampleId) {
    if (!running_) return;
    std::unique_lock lock(triggerMutex_,std::defer_lock);
    {BMS_PERF_SCOPE(triggerLockMs);lock.lock();}
    pendingTriggers_.push_back(sampleId);
}

bool AudioEngine::triggerEffect(const std::wstring& effectId) {
    if (!running_) return false;
    const auto found = effects_.find(effectId);
    if (found == effects_.end()) return false;
    std::lock_guard lock(triggerMutex_);
    pendingEffect_.submit(effectId);
    return true;
}

void AudioEngine::setVolumes(int master, int music, int keys, int effects) noexcept {
    masterVolume_.store(std::clamp(master, 0, 100) / 100.0f, std::memory_order_relaxed);
    musicVolume_.store(std::clamp(music, 0, 100) / 100.0f, std::memory_order_relaxed);
    keyVolume_.store(std::clamp(keys, 0, 100) / 100.0f, std::memory_order_relaxed);
    effectVolume_.store(std::clamp(effects, 0, 100) / 100.0f, std::memory_order_relaxed);
}

void AudioEngine::setMusicFadeIn(uint32_t durationMs) noexcept {
    const uint64_t frames = static_cast<uint64_t>(sampleRate_) * durationMs / 1000;
    musicFadeDurationFrames_.store(frames, std::memory_order_relaxed);
}

bool AudioEngine::setBufferFrames(uint32_t frames) noexcept {
    switch (frames) {
    case 0: case 32: case 64: case 128: case 256: case 512: case 1024:
        requestedBufferFrames_.store(frames);
        return true;
    default: return false;
    }
}

double AudioEngine::positionSeconds() const {
    if (paused_) return pausedPositionSeconds_;
    if ((!audioClient_ && !asio_) || playbackEpoch_ == std::chrono::steady_clock::time_point{}) return 0;
    const double startSeconds = static_cast<double>(transportStartFrame_) / sampleRate_;
    const double wallPositionSeconds = startSeconds + std::max(0.0,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - playbackEpoch_).count()) * playbackRate_;
    double positionSeconds = wallPositionSeconds;
    // Where the output clock stands (seconds of output since this stream opened) and how old that figure is.
    double deviceSeconds{}, sampleAge{};
    bool haveClock = false;
    UINT64 position{}, qpcPosition{};
    if (asio_) haveClock = asio_->position(deviceSeconds, sampleAge);
    else if (audioClock_ && clockFrequency_ && SUCCEEDED(audioClock_->GetPosition(&position, &qpcPosition))) {
        haveClock = true;
        deviceSeconds = playedBeforeResetSeconds_ + static_cast<double>(position) / clockFrequency_;
        // GetPosition returns a QPC timestamp paired with its stream position.
        LARGE_INTEGER qpcNow{};
        if (qpcPosition && qpcFrequency_ && QueryPerformanceCounter(&qpcNow)) {
            const double now100ns = static_cast<double>(qpcNow.QuadPart) * 10'000'000.0 / qpcFrequency_;
            sampleAge = std::clamp((now100ns - static_cast<double>(qpcPosition)) / 10'000'000.0, 0.0, 0.05);
        }
    }
    if (haveClock) {
        // Use the stream clock for the sample currently reaching the output device;
        // wall time alone can run ahead of buffered audio and make BGA lead the song.
        const double skippedSeconds = static_cast<double>(skippedFrames_.load()) / sampleRate_;
        lastRawPositionSeconds_ = std::max(lastRawPositionSeconds_, startSeconds + (deviceSeconds + skippedSeconds) * playbackRate_);
        // Interpolate only from the clock's own timestamp to keep the rendered playhead smooth.
        const double audioPositionSeconds = lastRawPositionSeconds_ + sampleAge * playbackRate_ * replaySpeed_;
        // An output underrun can stop the stream clock while the device emits silence.
        // Preserve the game's real-time transport on wall time until the stream clock has caught up:
        // the renderer passes over the lost frames, so afterwards that clock is what is heard again.
        const double behind = wallPositionSeconds - audioPositionSeconds;
        if (!replayClock_ && behind > 0.10 * playbackRate_) useWallClock_ = true;
        else if (behind < 0.05 * playbackRate_) useWallClock_ = false;
        if (!useWallClock_) positionSeconds = audioPositionSeconds;
        if (replayMixClock_) positionSeconds = consumedPositionSeconds() - replayLagSeconds_ * playbackRate_ * replaySpeed_;
    }
    unsmoothedPositionSeconds_ = positionSeconds;
    // The endpoint clock moves in device-period steps; follow it with an evenly advancing clock so notes
    // scroll the same distance per frame. A new start, seek or resume changes the epoch and restarts it.
    if (smootherEpoch_ != playbackEpoch_ || smootherStartFrame_ != transportStartFrame_) {
        smoother_.reset(); smootherEpoch_ = playbackEpoch_; smootherStartFrame_ = transportStartFrame_;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    positionSeconds = smoother_.next(positionSeconds, now, playbackRate_*replaySpeed_);
    // Keep transport monotonic if the endpoint briefly reports an older sample position.
    lastPositionSeconds_ = std::max(lastPositionSeconds_, positionSeconds);
    return lastPositionSeconds_;
}

bool AudioEngine::renderAvailable() {
    BMS_TRACE_ZONE("WASAPI render buffer");
    UINT32 padding{};
    if (!exclusiveModeActive_.load(std::memory_order_relaxed) &&
        (FAILED(audioClient_->GetCurrentPadding(&padding)) || padding > deviceBufferFrames_)) return false;
#ifdef BMS_PERF_DIAGNOSTICS
    if (!exclusiveModeActive_.load(std::memory_order_relaxed) && padding == 0 && running_.load() && !paused_.load())
        ++emptyPaddingEvents_;
#endif
    publishConsumed(padding);
    // The fill before Start() takes the whole buffer: the render thread is not up yet to follow it.
    const uint32_t target = playbackEpoch_ == std::chrono::steady_clock::time_point{}
        ? deviceBufferFrames_ : queueTargetFrames_;
    const UINT32 available = exclusiveModeActive_.load(std::memory_order_relaxed)
        ? deviceBufferFrames_ : padding < target ? target - padding : 0;
    if (!available) return true;
    // Real time decides what sounds next after an underrun. A replay has no player to keep up with, and its
    // speed may differ from real time, so it simply goes on from where it stopped.
    if (!replayClock_ && playbackEpoch_ != std::chrono::steady_clock::time_point{}) {
        const auto elapsed = static_cast<uint64_t>(std::chrono::duration<double>(std::chrono::steady_clock::now() - playbackEpoch_).count() * sampleRate_);
        const auto outputStart = static_cast<uint64_t>(std::llround(transportStartFrame_ / playbackRate_));
        const uint64_t due = outputStart + elapsed + padding, next = nextFrame_.load();
        if (due > next) { skippedFrames_ += due - next; nextFrame_ = due; }
    }
    BYTE* output{};
    if (FAILED(renderClient_->GetBuffer(available, &output))) return false;
    for (uint32_t offset = 0; offset < available;) {
        const uint32_t frames = std::min(framesPerBuffer_, available - offset);
        if (outputSample_ == OutputSample::Int16 && outputChannels_ == channels_) {
            fillBuffer(reinterpret_cast<int16_t*>(output) + static_cast<size_t>(offset) * channels_, frames);
        } else {
            fillBuffer(nullptr, frames);
            writeOutputFrames(mixBuffer_.data(), frames,
                output + static_cast<size_t>(offset) * outputChannels_ * outputSampleBytes(outputSample_),
                outputChannels_, outputSample_);
        }
        offset += frames;
    }
    return SUCCEEDED(renderClient_->ReleaseBuffer(available, 0));
}

void AudioEngine::publishConsumed(uint32_t padding) noexcept {
    const uint64_t next = nextFrame_.load();
    consumedAt_ = 0;
    consumedFrame_ = next > padding ? next - padding : 0;
    consumedAt_ = std::chrono::steady_clock::now().time_since_epoch().count();
}

double AudioEngine::consumedPositionSeconds() const noexcept {
    uint64_t frame{};
    int64_t at{};
    for (int attempt = 0; attempt < 8; ++attempt) {
        at = consumedAt_.load();
        frame = consumedFrame_.load();
        if (at && at == consumedAt_.load()) break;
    }
    const double age = at ? std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch() -
        std::chrono::steady_clock::duration(at)).count() : 0;
    return (static_cast<double>(frame) / sampleRate_ + std::clamp(age, 0.0, 0.05) * replaySpeed_) * playbackRate_;
}

bool AudioEngine::firstSliceTrigger(const std::wstring& id) {
    const auto slice = triggeredSlices_.try_emplace(id, false).first;
    return !std::exchange(slice->second, true);
}

void AudioEngine::startSongVoice(const std::wstring* sampleId, const AudioData* data, uint64_t frame, bool keySound) {
    uint64_t stop = noStop;
    for (auto& voice : voices_) {
        if (voice.effectSound || voice.sampleId != sampleId) continue;
        if (voice.startFrame < frame) voice.stopFrame = std::min(voice.stopFrame, frame); // the older sound stops here
        else if (voice.startFrame > frame) stop = std::min(stop, voice.startFrame);       // a later one stops this
    }
    voices_.push_back({ data, frame, keySound, false, sampleId, stop });
}

void AudioEngine::fillBuffer(int16_t* target, uint32_t frames) {
#ifdef BMS_PERF_DIAGNOSTICS
    const auto audioStart=perf::Clock::now();
    struct AudioCost {perf::Clock::time_point start;~AudioCost(){if(perf::detailed){perf::audioMixNs.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(perf::Clock::now()-start).count(),std::memory_order_relaxed);perf::audioCalls.fetch_add(1,std::memory_order_relaxed);}}} audioCost{audioStart};
#endif

    BMS_TRACE_ZONE("Audio mix");
    const uint64_t start = nextFrame_.load();
    const uint64_t end = start + frames;
    std::fill_n(mixBuffer_.data(), static_cast<size_t>(frames) * channels_, 0.0f);

    // A changed speed or pitch has its own bank (KEY PITCH changes it at normal speed).
    const auto& songSamples = playbackSamples_.empty() ? samples_ : playbackSamples_;
    while (!effectsOnly_ && nextBgm_ < bgm_.size() && bgm_[nextBgm_].frame / playbackRate_ < end) {
        const auto& event = bgm_[nextBgm_++];
        const auto sample = songSamples.find(event.id);
        if (sample != songSamples.end() && (!slicedChart_ || firstSliceTrigger(event.id)))
            startSongVoice(&sample->first, sample->second.get(), static_cast<uint64_t>(std::llround(event.frame / playbackRate_)), false);
    }
    {
#ifdef BMS_PERF_DIAGNOSTICS
        const auto lockStart=perf::Clock::now();
#endif
        std::lock_guard lock(triggerMutex_);
#ifdef BMS_PERF_DIAGNOSTICS
        if(perf::detailed)perf::audioLockNs.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(perf::Clock::now()-lockStart).count(),std::memory_order_relaxed);
#endif
        if (!effectsOnly_) for (const auto& id : pendingTriggers_) {
            const auto sample = songSamples.find(id);
            if (sample != songSamples.end() && (!slicedChart_ || firstSliceTrigger(id)))
                startSongVoice(&sample->first, sample->second.get(), start, true);
        }
        pendingTriggers_.clear();
        const auto latestEffect = pendingEffect_.take();
        if (!latestEffect.empty()) {
            // Stop the previous effect voice as soon as the next buffer is mixed.
            voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& voice) { return voice.effectSound; }), voices_.end());
            const auto effect = effects_.find(latestEffect);
            if (effect != effects_.end()) voices_.push_back({ effect->second.get(), start, false, true });
        }
    }

    const float master = masterVolume_.load(std::memory_order_relaxed);
    const float music = master * songGain_ * musicVolume_.load(std::memory_order_relaxed);
    const float keys = master * songGain_ * keyVolume_.load(std::memory_order_relaxed);
    const float effects = master * effectVolume_.load(std::memory_order_relaxed);
    const EffectSettings effector = AudioEngine::effector();
    const size_t blockSamples = static_cast<size_t>(frames) * channels_;
    // System sounds are never split off: only a master slot reaches them.
    const bool split = effector.needsBuses() && keyBus_.size() >= blockSamples && bgmBus_.size() >= blockSamples;
    if (split) {
        std::fill_n(keyBus_.data(), blockSamples, 0.0f);
        std::fill_n(bgmBus_.data(), blockSamples, 0.0f);
    }
    // Mix contiguous spans per voice, with one gain snapshot per block.
    for (const auto& voice : voices_) {
        if (!voice.data || voice.startFrame >= end) continue;
        const uint64_t first = std::max(start, voice.startFrame);
        const uint64_t cutEnd = voice.stopFrame == noStop ? noStop : voice.stopFrame + cutFadeFrames;
        const uint64_t last = std::min({end, voice.startFrame + voice.data->samples().size() / channels_, cutEnd});
        if (first >= last) continue;
        const auto* source = voice.data->samples().data() + static_cast<size_t>(first - voice.startFrame) * channels_;
        auto* bus = !split || voice.effectSound ? mixBuffer_.data() : voice.keySound ? keyBus_.data() : bgmBus_.data();
        auto* destination = bus + static_cast<size_t>(first - start) * channels_;
        const bool musicFading = !voice.effectSound && !voice.keySound && musicFadeEndFrame_ > musicFadeStartFrame_ && first < musicFadeEndFrame_;
        const bool cutting = voice.stopFrame != noStop && last > voice.stopFrame;
        if (musicFading || cutting) {
            const float base = voice.effectSound ? effects : voice.keySound ? keys : music;
            const size_t frameCount = static_cast<size_t>(last - first);
            for (size_t frame = 0; frame < frameCount; ++frame) {
                const uint64_t outputFrame = first + frame;
                float gain = base;
                if (musicFading) {
                    const float progress = outputFrame <= musicFadeStartFrame_ ? 0.0f :
                        outputFrame >= musicFadeEndFrame_ ? 1.0f :
                        static_cast<float>(outputFrame - musicFadeStartFrame_) / static_cast<float>(musicFadeEndFrame_ - musicFadeStartFrame_);
                    gain *= progress * progress * (3.0f - 2.0f * progress);
                }
                // A cut voice ramps linearly to silence instead of stopping on a click.
                if (cutting && outputFrame >= voice.stopFrame)
                    gain *= 1.0f - static_cast<float>(outputFrame - voice.stopFrame) / static_cast<float>(cutFadeFrames);
                destination[frame * channels_] += source[frame * channels_] * gain;
                destination[frame * channels_ + 1] += source[frame * channels_ + 1] * gain;
            }
        } else {
            const float gain = voice.effectSound ? effects : voice.keySound ? keys : music;
            const size_t count = static_cast<size_t>(last - first) * channels_;
            for (size_t i = 0; i < count; ++i) destination[i] += source[i] * gain;
        }
    }
    if (split) {
        rack_.process(keyBus_.data(), frames, EffectTarget::Key, effector);
        rack_.process(bgmBus_.data(), frames, EffectTarget::Bgm, effector);
        for (size_t i = 0; i < blockSamples; ++i) mixBuffer_[i] += keyBus_[i] + bgmBus_[i];
    }
    rack_.process(mixBuffer_.data(), frames, EffectTarget::Master, effector);
    equalizer_.process(mixBuffer_.data(), frames, sampleRate_, equalizerSettings_.load(std::memory_order_relaxed));
    if (target) for (size_t i = 0, count = static_cast<size_t>(frames) * channels_; i < count; ++i)
        target[i] = static_cast<int16_t>(std::clamp(mixBuffer_[i], -32768.0f, 32767.0f));
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [end](const Voice& voice) {
        return !voice.data || voice.startFrame + voice.data->samples().size() / channels_ <= end ||
            (voice.stopFrame != noStop && voice.stopFrame + cutFadeFrames <= end);
    }), voices_.end());
    nextFrame_ = end;
}

void AudioEngine::workerLoop() {
    BMS_TRACE_THREAD("WASAPI audio");
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    DWORD taskIndex{};
    HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
    if (task) AvSetMmThreadPriority(task, AVRT_PRIORITY_CRITICAL);
    HANDLE waitHandles[] = {stopEvent_, audioEvent_};
    while (running_) {
        const DWORD result = WaitForMultipleObjects(2, waitHandles, FALSE, 100);
        if (result == WAIT_OBJECT_0 || !running_) break;
        if (result != WAIT_OBJECT_0 + 1 && result != WAIT_TIMEOUT) continue;
        std::lock_guard lock(deviceMutex_);
        if (paused_) continue;
        bool outputFailed;
        if (result == WAIT_TIMEOUT && exclusiveModeActive_.load(std::memory_order_relaxed)) {
            // Exclusive event-driven buffers may only be filled when signaled.
            // Probe the stream so a disconnected device can still be detected.
            UINT32 padding{};
            const HRESULT status = audioClient_->GetCurrentPadding(&padding);
            outputFailed = status == AUDCLNT_E_DEVICE_INVALIDATED ||
                status == AUDCLNT_E_RESOURCES_INVALIDATED || status == AUDCLNT_E_SERVICE_NOT_RUNNING;
        } else {
            outputFailed = !renderAvailable();
        }
        if (outputFailed) {
#ifdef BMS_PERF_DIAGNOSTICS
            ++renderFailures_;
#endif
            deviceLost_ = true; // the UI thread pauses the play and reopens the default device
            running_ = false; break;
        }
    }
    if (task) AvRevertMmThreadCharacteristics(task);
    if (SUCCEEDED(com)) CoUninitialize();
    renderWorkerActive_ = false;
}
