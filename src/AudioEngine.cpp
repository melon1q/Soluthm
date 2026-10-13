#include "AudioEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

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
    if (sourceFrames <= 0 || !decoded || sourceChannels <= 0 || sourceRate <= 0) {
        if (decoded) free(decoded);
        error = L"OGG Vorbis 음원을 디코딩할 수 없습니다: " + path.wstring();
        return false;
    }

    const uint64_t outputFrames = (static_cast<uint64_t>(sourceFrames) * outputRate + static_cast<uint32_t>(sourceRate) / 2) /
        static_cast<uint32_t>(sourceRate);
    if (outputFrames == 0 || outputFrames > (512ull * 1024ull * 1024ull) / (outputChannels * sizeof(int16_t))) {
        free(decoded);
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
    free(decoded);
    return true;
}

} // namespace

AudioEngine::~AudioEngine() { stop(); }

bool AudioEngine::decodeFile(const std::filesystem::path& path, AudioData& data, std::wstring& error) const {
    if (bms::toLower(path.extension().wstring()) == L".ogg")
        return decodeOggFile(path, data.pcm, sampleRate_, channels_, error);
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
        if (prepareCancelled_ && prepareCancelled_->load()) { error = L"불러오기를 취소했습니다."; return false; }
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
        data.pcm.insert(data.pcm.end(), begin, begin + currentLength / sizeof(int16_t));
        buffer->Unlock();
    }
    if (data.pcm.empty()) { error = L"음원 파일에 재생할 오디오가 없습니다: " + path.wstring(); return false; }
    if (data.pcm.size() % channels_ != 0) data.pcm.resize(data.pcm.size() - data.pcm.size() % channels_);
    return true;
}

bool AudioEngine::loadEffect(const std::wstring& effectId, const std::filesystem::path& path, std::wstring& error) {
    auto audio = std::make_shared<AudioData>();
    if (!decodeFile(path, *audio, error)) return false;
    effects_[effectId] = std::move(audio);
    return true;
}

bool AudioEngine::prepare(const bms::Chart& chart, std::wstring& error, const std::atomic_bool* cancelled) {
    prepareCancelled_ = cancelled;
    stop();
    samples_.clear();
    bgm_.clear();
    durationSeconds_ = chart.durationSeconds;
    nextBgm_ = 0;
    size_t decodedBytes = 0;
    constexpr size_t totalLimit = 512ull * 1024ull * 1024ull;
    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> decodedFiles;
    for (const auto& [id, path] : chart.samples) {
        if (cancelled && cancelled->load()) { error = L"불러오기를 취소했습니다."; return false; }
        const auto pathKey = bms::toLower(path.lexically_normal().wstring());
        auto existing = decodedFiles.find(pathKey);
        if (existing != decodedFiles.end()) {
            samples_[id] = existing->second;
            continue;
        }
        auto audio = std::make_shared<AudioData>();
        if (!decodeFile(path, *audio, error)) return false;
        const size_t nextBytes = audio->pcm.size() * sizeof(int16_t);
        if (nextBytes > totalLimit - decodedBytes) {
            error = L"채보의 디코딩 음원이 전체 메모리 한도(512MB)를 넘었습니다.";
            return false;
        }
        decodedBytes += nextBytes;
        samples_[id] = audio;
        decodedFiles[pathKey] = std::move(audio);
    }
    for (const auto& event : chart.bgm)
        bgm_.push_back({ static_cast<uint64_t>(std::max(0.0, event.timeSeconds) * sampleRate_), event.sampleId });
    std::stable_sort(bgm_.begin(), bgm_.end(), [](const BgmFrame& a, const BgmFrame& b) { return a.frame < b.frame; });
    for (const auto& event : bgm_) {
        if (!samples_.contains(event.id)) continue;
        const double sampleLength = static_cast<double>(samples_.at(event.id)->pcm.size()) / (sampleRate_ * channels_);
        durationSeconds_ = std::max(durationSeconds_, static_cast<double>(event.frame) / sampleRate_ + sampleLength);
    }
    return true;
}

bool AudioEngine::start(std::wstring& error) { return startOutput(error, false); }

bool AudioEngine::startEffectsOnly(std::wstring& error) { return startOutput(error, true); }

bool AudioEngine::startOutput(std::wstring& error, bool effectsOnly) {
    stop();
    // Snapshot the setting while stopped; a running mixer must keep its buffer size.
    framesPerBuffer_ = requestedBufferFrames_.load();
    if ((effectsOnly && effects_.empty()) || (!effectsOnly && samples_.empty() && effects_.empty())) {
        error = L"재생할 음원이 없습니다."; return false;
    }
    effectsOnly_ = effectsOnly;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(channels_);
    format.nSamplesPerSec = sampleRate_;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(channels_ * sizeof(int16_t));
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    audioEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!audioEvent_ || !stopEvent_) { error = L"오디오 이벤트를 만들 수 없습니다."; stop(); return false; }
    MMRESULT mm = waveOutOpen(&waveOut_, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(audioEvent_), 0, CALLBACK_EVENT);
    if (mm != MMSYSERR_NOERROR) { error = L"오디오 출력 장치를 열지 못했습니다."; stop(); return false; }

    buffers_.clear();
    buffers_.resize(bufferCount_);
    for (auto& buffer : buffers_) {
        buffer.samples.resize(framesPerBuffer_ * channels_);
        buffer.header.lpData = reinterpret_cast<LPSTR>(buffer.samples.data());
        buffer.header.dwBufferLength = static_cast<DWORD>(buffer.samples.size() * sizeof(int16_t));
        mm = waveOutPrepareHeader(waveOut_, &buffer.header, sizeof(WAVEHDR));
        if (mm != MMSYSERR_NOERROR) { error = L"오디오 버퍼를 준비하지 못했습니다."; stop(); return false; }
    }
    nextFrame_ = 0;
    nextBgm_ = 0;
    voices_.clear();
    { std::lock_guard lock(triggerMutex_); pendingTriggers_.clear(); pendingEffect_.clear(); }
    running_ = true;
    for (auto& buffer : buffers_) {
        fillBuffer(buffer);
        mm = waveOutWrite(waveOut_, &buffer.header, sizeof(WAVEHDR));
        if (mm != MMSYSERR_NOERROR) { error = L"오디오 버퍼를 출력하지 못했습니다."; stop(); return false; }
    }
    worker_ = std::thread(&AudioEngine::workerLoop, this);
    return true;
}

void AudioEngine::stop() {
    positionClock_.reset();
    running_ = false;
    if (stopEvent_) SetEvent(stopEvent_);
    if (waveOut_) waveOutReset(waveOut_);
    if (audioEvent_) SetEvent(audioEvent_);
    if (worker_.joinable()) worker_.join();
    if (waveOut_) {
        for (auto& buffer : buffers_) if (buffer.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(waveOut_, &buffer.header, sizeof(WAVEHDR));
        waveOutClose(waveOut_);
        waveOut_ = nullptr;
    }
    buffers_.clear();
    if (audioEvent_) { CloseHandle(audioEvent_); audioEvent_ = nullptr; }
    if (stopEvent_) { CloseHandle(stopEvent_); stopEvent_ = nullptr; }
    voices_.clear();
    { std::lock_guard lock(triggerMutex_); pendingTriggers_.clear(); pendingEffect_.clear(); }
}

void AudioEngine::trigger(const std::wstring& sampleId) {
    if (!running_) return;
    std::lock_guard lock(triggerMutex_);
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

bool AudioEngine::setBufferFrames(uint32_t frames) noexcept {
    switch (frames) {
    case 32: case 64: case 128: case 256: case 512: case 1024:
        requestedBufferFrames_.store(frames);
        return true;
    default: return false;
    }
}

double AudioEngine::positionSeconds() const {
    if (!waveOut_) return 0;
    MMTIME position{};
    position.wType = TIME_SAMPLES;
    if (waveOutGetPosition(waveOut_, &position, sizeof(position)) == MMSYSERR_NOERROR && position.wType == TIME_SAMPLES) {
        const double raw = static_cast<double>(position.u.sample) / sampleRate_;
        lastRawPositionSeconds_ = raw;
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        return positionClock_.update(raw, wall);
    }
    return 0;
}

void AudioEngine::fillBuffer(OutputBuffer& buffer) {
    const uint64_t start = nextFrame_.load();
    const uint64_t end = start + framesPerBuffer_;
    std::fill(buffer.samples.begin(), buffer.samples.end(), static_cast<int16_t>(0));

    while (!effectsOnly_ && nextBgm_ < bgm_.size() && bgm_[nextBgm_].frame < end) {
        const auto& event = bgm_[nextBgm_++];
        if (samples_.contains(event.id)) voices_.push_back({ samples_.at(event.id).get(), event.frame, false, false });
    }
    {
        std::lock_guard lock(triggerMutex_);
        if (!effectsOnly_) for (const auto& id : pendingTriggers_) if (samples_.contains(id)) voices_.push_back({ samples_.at(id).get(), start, true, false });
        pendingTriggers_.clear();
        const auto latestEffect = pendingEffect_.take();
        if (!latestEffect.empty()) {
            // Stop the previous effect voice as soon as the next buffer is mixed.
            voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& voice) { return voice.effectSound; }), voices_.end());
            const auto effect = effects_.find(latestEffect);
            if (effect != effects_.end()) voices_.push_back({ effect->second.get(), start, false, true });
        }
    }

    for (uint32_t frame = 0; frame < framesPerBuffer_; ++frame) {
        const uint64_t absolute = start + frame;
        int64_t left = 0, right = 0;
        for (auto& voice : voices_) {
            if (!voice.data || absolute < voice.startFrame) continue;
            const uint64_t sampleFrame = absolute - voice.startFrame;
            const size_t index = static_cast<size_t>(sampleFrame * channels_);
            if (index + 1 >= voice.data->pcm.size()) continue;
            const float gain = masterVolume_.load(std::memory_order_relaxed) * (voice.effectSound
                ? effectVolume_.load(std::memory_order_relaxed)
                : (voice.keySound ? keyVolume_.load(std::memory_order_relaxed) : musicVolume_.load(std::memory_order_relaxed)));
            left += static_cast<int64_t>(voice.data->pcm[index] * gain);
            right += static_cast<int64_t>(voice.data->pcm[index + 1] * gain);
        }
        buffer.samples[frame * 2] = static_cast<int16_t>(std::clamp<int64_t>(left, -32768, 32767));
        buffer.samples[frame * 2 + 1] = static_cast<int16_t>(std::clamp<int64_t>(right, -32768, 32767));
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [end](const Voice& voice) {
        return !voice.data || voice.startFrame + voice.data->pcm.size() / channels_ <= end;
    }), voices_.end());
    nextFrame_ = end;
}

void AudioEngine::workerLoop() {
    HANDLE waitHandles[] = { stopEvent_, audioEvent_ };
    while (running_) {
        const DWORD result = WaitForMultipleObjects(2, waitHandles, FALSE, INFINITE);
        if (result == WAIT_OBJECT_0 || !running_) break;
        if (result != WAIT_OBJECT_0 + 1) continue;
        for (auto& buffer : buffers_) {
            if ((buffer.header.dwFlags & WHDR_DONE) == 0) continue;
            buffer.header.dwFlags &= ~WHDR_DONE;
            fillBuffer(buffer);
            if (waveOutWrite(waveOut_, &buffer.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) running_ = false;
        }
    }
}
