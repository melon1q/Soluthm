#include "AudioEngine.h"
#include "AsioOutput.h"
#include "SongPreview.h"
#include "SelectionAudio.h"
#include "PracticePreview.h"
#include "PreviewTiming.h"

#include <mfapi.h>
#include <chrono>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <windows.h>

namespace {

void writeWave(const std::filesystem::path& path) {
    constexpr uint32_t rate = 44100;
    constexpr uint16_t channels = 2, bits = 16;
    constexpr uint32_t frames = 44100;
    constexpr uint32_t dataSize = frames * channels * sizeof(int16_t);
    std::ofstream out(path, std::ios::binary);
    auto write = [&out](const auto& value) { out.write(reinterpret_cast<const char*>(&value), sizeof(value)); };
    out.write("RIFF", 4); uint32_t riff = 36 + dataSize; write(riff); out.write("WAVEfmt ", 8);
    uint32_t fmtSize = 16; write(fmtSize); uint16_t format = 1; write(format); write(channels); write(rate);
    uint32_t byteRate = rate * channels * bits / 8; write(byteRate); uint16_t align = channels * bits / 8; write(align); write(bits);
    out.write("data", 4); write(dataSize);
    for (uint32_t i = 0; i < frames; ++i) {
        const double phase = 6.283185307179586 * 523.25 * i / rate;
        const int16_t sample = static_cast<int16_t>(std::sin(phase) * 4500.0);
        write(sample); write(sample);
    }
}

} // namespace

struct AudioEngineTestAccess {
    static uint32_t queuedFrames(AudioEngine& audio) {
        std::lock_guard lock(audio.deviceMutex_);
        UINT32 padding{};
        return audio.audioClient_ && SUCCEEDED(audio.audioClient_->GetCurrentPadding(&padding)) ? padding : 0;
    }
    static void verifyPitchPreservingMix() {
        AudioEngine mixer;
        mixer.sampleRate_ = 48000;
        auto tone = std::make_shared<AudioEngine::AudioData>();
        tone->pcm.resize(48000*2*2);
        for (size_t i = 0; i < tone->pcm.size()/2; ++i)
            tone->pcm[2*i] = tone->pcm[2*i+1] = static_cast<int16_t>(9000*std::sin(6.283185307179586*523.25*i/48000));
        mixer.samples_[L"tone"] = tone; mixer.samples_[L"alias"] = tone;
        const auto original = tone->pcm;
        for (double rate : {0.5, 0.75, 1.25, 1.5}) {
            mixer.stop();
            std::wstring error;
            if (!mixer.preparePlaybackRate(rate, error)) throw std::runtime_error("pitch cache preparation failed");
            const auto cached = mixer.playbackSamples_.at(L"tone");
            if (cached != mixer.playbackSamples_.at(L"alias") || !mixer.preparePlaybackRate(rate, error) ||
                mixer.playbackSamples_.at(L"tone") != cached) throw std::runtime_error("pitch cache did not reuse identical samples/rate");
            mixer.playbackRate_ = rate;
            mixer.bgm_ = {{12000, L"tone"}}; mixer.nextBgm_ = 0; mixer.nextFrame_ = 0;
            constexpr uint32_t frames = 72000;
            mixer.mixBuffer_.resize(frames*2);
            std::vector<int16_t> output(frames*2);
            mixer.fillBuffer(output.data(), frames);
            const auto onset = static_cast<size_t>(std::llround(12000/rate));
            if (std::any_of(output.begin(), output.begin()+onset*2, [](int16_t v) { return v != 0; }))
                throw std::runtime_error("practice BGM started before its scaled chart event");
            size_t first = 0, last = 0, crossings = 0;
            for (size_t i = onset+4800; i < onset+28800; ++i) {
                if (output[(i-1)*2] <= 0 && output[i*2] > 0) {
                    if (!crossings) first = i;
                    last = i; ++crossings;
                }
            }
            if (crossings < 100 || last <= first || std::abs(double(crossings-1)*48000/(last-first)-523.25) > 3)
                throw std::runtime_error("practice mixer changed pitch or sample timing");
        }
        mixer.stop();
        std::wstring error;
        if (!mixer.preparePlaybackRate(1.0, error) || !mixer.playbackSamples_.empty() || tone->pcm != original)
            throw std::runtime_error("normal rate retained pitch cache or modified original audio");
        mixer.releaseSong();
        if (mixer.decodedBytes() != 0) throw std::runtime_error("pitch cache retained song memory after release");
    }
    static void verifyMixing() {
        AudioEngine mixer;
        AudioEngine::AudioData tone;
        tone.pcm = {1000, -1000, 2000, -2000, 3000, -3000, 4000, -4000};
        mixer.mixBuffer_.resize(8);
        mixer.setVolumes(100, 50, 25, 100);
        mixer.voices_ = {{&tone, 0, false, false}, {&tone, 1, true, false}};
        std::array<int16_t, 8> result{};
        mixer.fillBuffer(result.data(), 4);
        const std::array<int16_t, 8> expected{500, -500, 1250, -1250, 2000, -2000, 2750, -2750};
        if (result != expected) throw std::runtime_error("block mixer changed voice timing or category gains");
    }
    // The same WAV id played again cuts the earlier sound (LR2 / beatoraja), fading it out over a few
    // frames; a different id, even one sharing the same decoded buffer, keeps sounding.
    static void verifyOutputFormats() {
        const float mix[]{32767.0f, -40000.0f};
        int16_t narrow[2]{}; writeOutputFrames(mix, 1, narrow, 2, OutputSample::Int16);
        uint8_t packed[6]{}; writeOutputFrames(mix, 1, packed, 2, OutputSample::Int24);
        int32_t wide[4]{1, 1, 1, 1}; writeOutputFrames(mix, 1, wide, 4, OutputSample::Int32);
        if (narrow[0] != 32767 || narrow[1] != -32768 || packed[0] != 0x00 || packed[1] != 0xff || packed[2] != 0x7f ||
            packed[3] != 0x00 || packed[4] != 0x00 || packed[5] != 0x80 || wide[0] != 32767 * 65536 ||
            wide[1] != std::numeric_limits<int32_t>::min() || wide[2] || wide[3])
            throw std::runtime_error("output sample conversion is wrong");
    }
    static void verifyExclusiveOutput(AudioEngine& audio) {
        std::wstring error;
        const bool available = AudioEngine::exclusiveFormatAvailable();
        audio.setWasapiExclusiveEnabled(true);
        for (uint32_t frames : {32u, 256u, 1024u}) {
            audio.setBufferFrames(frames);
            if (!audio.start(error)) throw std::runtime_error("exclusive-mode request could not start output");
            std::cout << "Exclusive " << frames << ": available " << available << ", used " << audio.usingWasapiExclusive()
                << ", sample type " << static_cast<int>(audio.outputSample_) << " (0=int16 1=int24 2=int32 3=float)" << ", channels " << audio.outputChannels_
                << ", device buffer " << audio.deviceBufferFrames() << "\n";
            if (available != audio.usingWasapiExclusive() || available == audio.fellBackFromWasapiExclusive())
                throw std::runtime_error("exclusive output did not match what the device accepts");
            const double before = audio.positionSeconds();
            Sleep(160);
            const double elapsed = audio.positionSeconds() - before;
            if (!audio.isRunning() || elapsed < 0.10 || elapsed > 0.30) throw std::runtime_error("exclusive transport speed is wrong");
            // The device clock, not positionSeconds(): that falls back to wall time when the stream stalls.
            const auto advances = [&] {
                audio.positionSeconds();
                const double from = audio.lastRawPositionSeconds();
                Sleep(100);
                audio.positionSeconds();
                return audio.isRunning() && audio.lastRawPositionSeconds() > from + 0.06;
            };
            for (int cycle = 0; cycle < 4; ++cycle) {
                if (!audio.pause()) throw std::runtime_error("exclusive pause failed");
                const double paused = audio.positionSeconds();
                Sleep(60);
                if (audio.positionSeconds() != paused || !audio.resume()) throw std::runtime_error("exclusive pause moved the song");
                if (!advances()) throw std::runtime_error("exclusive stream stalled after resume");
            }
            { std::lock_guard lock(audio.deviceMutex_); Sleep(80); } // a late render thread
            if (!advances()) throw std::runtime_error("exclusive stream stalled after a late mix");
            audio.stop();
        }
        audio.setWasapiExclusiveEnabled(false);
        audio.setBufferFrames(256);
    }
    // The parts that need no driver, then every driver installed on this PC.
    static void verifyAsioOutput(AudioEngine& audio, const std::filesystem::path& effect) {
        using asio_output::chooseBufferFrames;
        if (chooseBufferFrames(0,64,2048,512,-1)!=512 || chooseBufferFrames(100, 64, 2048, 512, -1) != 128 || chooseBufferFrames(100, 64, 2048, 480, 32) != 128 ||
            chooseBufferFrames(32, 64, 2048, 480, 32) != 64 || chooseBufferFrames(100, 480, 480, 480, 0) != 480)
            throw std::runtime_error("ASIO buffer size choice is wrong");
        const float mix[4]{16384.0f, -16384.0f, 40000.0f, 0.0f};
        int32_t wide[2]{};
        float unit[2]{};
        unsigned char packed[6]{};
        asio_output::writeChannel(mix, 2, 0, wide, ASIOSTInt32LSB);
        asio_output::writeChannel(mix, 2, 1, unit, ASIOSTFloat32LSB);
        asio_output::writeChannel(mix, 2, -1, packed, ASIOSTInt24LSB);
        if (wide[0] != 16384 * 65536 || wide[1] != 32767 * 65536 || unit[0] != -0.5f || unit[1] != 0.0f ||
            packed[0] || packed[1] || packed[2] || packed[5] != 0x4E)
            throw std::runtime_error("ASIO sample conversion is wrong");

        std::wstring error;
        audio.setVolumes(0, 0, 0, 0);
        audio.setAsioDriver(L"no such driver");
        if (!audio.start(error) || audio.usingAsio() || !audio.fellBackFromWasapiExclusive() || audio.asioError().empty())
            throw std::runtime_error("a missing ASIO driver did not fall back to WASAPI");
        audio.stop();

        for (const auto& name : AudioEngine::asioDrivers()) {
            for (int opening = 0; opening < 2; ++opening) {
                audio.setAsioDriver(name);
                AudioEngine shared; // a preview or menu stream still open on the same device
                std::wstring sharedError;
                if (opening == 1 && (!shared.loadEffect(L"tone", effect, sharedError) || !shared.startEffectsOnly(sharedError)))
                    throw std::runtime_error("companion shared stream did not start");
                if (!audio.start(error)) throw std::runtime_error("ASIO request could not start any output");
                if (!audio.usingAsio()) {
                    std::wcout << L"ASIO " << name << L": not opened - " << audio.asioError() << L"\n";
                    audio.stop();
                    break;
                }
                const double first = audio.positionSeconds();
                std::cout << "  position right after start " << first << " s\n";
                if (first > 0.05) throw std::runtime_error("ASIO start consumed the song before playing it");
                std::wcout << L"ASIO " << name << L": buffer " << audio.deviceBufferFrames() << L", latency "
                    << audio.asioLatencyFrames() << L" frames at " << audio.sampleRate() << L" Hz\n";
                const auto advances = [&] {
                    audio.positionSeconds();
                    const double from = audio.lastRawPositionSeconds();
                    Sleep(300);
                    audio.positionSeconds();
                    const double moved = audio.lastRawPositionSeconds() - from;
                    std::wcout << L"  raw clock moved " << moved << L" s in 0.3 s\n";
                    if (audio.deviceLost()) std::wcout << L"  lost: " << audio.asio_->failureText() << L"\n";
                    return !audio.deviceLost() && moved > 0.2 && moved < 0.4;
                };
                Sleep(200);
                if (!advances()) throw std::runtime_error("ASIO clock does not follow real time");
                for (int cycle = 0; cycle < 3; ++cycle) {
                    if (!audio.pause()) throw std::runtime_error("ASIO pause failed");
                    const double paused = audio.positionSeconds();
                    Sleep(100);
                    if (audio.positionSeconds() != paused || !audio.resume())
                        throw std::runtime_error("ASIO pause moved the song");
                    if (!advances()) throw std::runtime_error("ASIO clock stalled after resume");
                }
                // A reset request: the play holds where it was and reopens the driver from there.
                audio.asio_->simulateReset();
                if (!audio.deviceLost()) throw std::runtime_error("an ASIO reset request was ignored");
                audio.holdAfterDeviceLoss();
                const bool restarted = audio.startAt(0, error); // this song has no length to seek in
                if (!restarted || !audio.usingAsio() || audio.deviceLost() || !advances())
                    throw std::runtime_error("ASIO did not recover from a reset request");
                audio.stop();
                audio.setAsioDriver({});
                // The select screen's sounds take the device back through WASAPI between plays.
                if (!audio.start(error)) throw std::runtime_error("WASAPI did not reopen after ASIO: " + std::to_string(opening));
                Sleep(100);
                audio.stop();
            }
        }
        audio.setAsioDriver({});
    }
    static void verifyRetriggerCut() {
        AudioEngine mixer;
        mixer.sampleRate_ = 48000;
        auto tone = std::make_shared<AudioEngine::AudioData>();
        tone->pcm.assign(48000 * 2, 1000); // one second of a constant level, both channels
        mixer.samples_[L"01"] = tone; mixer.samples_[L"02"] = tone;
        mixer.setVolumes(100, 100, 100, 100);
        constexpr uint32_t block = 1024;
        mixer.mixBuffer_.resize(block * 2);
        std::vector<int16_t> out(block * 2);
        const auto mix = [&] { mixer.fillBuffer(out.data(), block); };
        mixer.running_ = true;
        mixer.trigger(L"01"); mix();                                  // frames 0-1023: one voice at 1000
        if (out[0] != 1000 || out[2 * (block - 1)] != 1000) throw std::runtime_error("first key sound did not play");
        mixer.trigger(L"01"); mix();                                  // retrigger at 1024: the first fades out
        const size_t fade = static_cast<size_t>(AudioEngine::cutFadeFrames);
        if (out[0] != 2000) throw std::runtime_error("the retriggered sound should start while the old one fades");
        if (out[2 * fade] != 1000 || out[2 * (block - 1)] != 1000) throw std::runtime_error("the old sound was not cut by the retrigger");
        if (!(out[2 * (fade / 2)] > 1000 && out[2 * (fade / 2)] < 2000)) throw std::runtime_error("the cut does not fade");
        if (mixer.voices_.size() != 1) throw std::runtime_error("the cut voice was not removed");
        mixer.trigger(L"02"); mix();                                  // another id sharing the buffer: both sound
        if (out[2 * fade] != 2000 || mixer.voices_.size() != 2) throw std::runtime_error("a different WAV id was cut");
        // A BGM event of the same id later in a block cuts a key sound started earlier in it.
        mixer.voices_.clear(); mixer.nextFrame_ = 0;
        mixer.bgm_ = {{500, L"01"}}; mixer.nextBgm_ = 0;
        mixer.trigger(L"01"); mix();
        if (out[2 * 400] != 1000 || out[2 * (500 + fade + 10)] != 1000) throw std::runtime_error("BGM retrigger did not cut the key sound");
        mixer.running_ = false;
    }
    // How far the frame now leaving the buffer is ahead of the position the game judges with, averaged.
    static double skewSeconds(AudioEngine& audio) {
        double sum = 0;
        for (int i = 0; i < 30; ++i) {
            {
                std::lock_guard lock(audio.deviceMutex_);
                UINT32 padding{};
                audio.audioClient_->GetCurrentPadding(&padding);
                sum += (double(audio.nextFrame_.load()) - padding) / audio.sampleRate_ * audio.playbackRate_ - audio.positionSeconds();
            }
            Sleep(10);
        }
        return sum / 30;
    }
    static void stall(AudioEngine& audio, int milliseconds) {
        std::lock_guard lock(audio.deviceMutex_);
        Sleep(milliseconds);
    }
    static void verifySoundFollowsPosition(AudioEngine& audio) {
        std::wstring error;
        for (const int stallMs : {40, 60, 80, 150}) {
            if (!audio.start(error)) throw std::runtime_error("underrun sync stream could not start");
            Sleep(900); // the smoothed position settles on the device clock
            const double before = skewSeconds(audio);
            stall(audio, stallMs);
            Sleep(700);
            const double after = skewSeconds(audio);
            audio.stop();
            std::cout << "Underrun " << stallMs << " ms: sound-position " << before * 1000 << " -> " << after * 1000 << " ms\n";
            // The start of a stream varies by about 10 ms; the lost sound was 50 ms.
            if (std::abs(after - before) > 0.02) throw std::runtime_error("an underrun left the sound away from the position");
        }
        for (const double speed : {0.5, 2.0}) {
            audio.enableReplayClock(true);
            if (!audio.start(error)) throw std::runtime_error("replay stream could not start");
            Sleep(900);
            // Sound still on its way to the speaker: the same time at any speed, so its song length scales with it.
            const double latency = skewSeconds(audio);
            if (audio.setReplayRate(speed)) {
                Sleep(300);
                const double from = audio.positionSeconds(), before = skewSeconds(audio);
                const auto started = std::chrono::steady_clock::now();
                const double position = audio.positionSeconds();
                Sleep(900);
                const double advance = (audio.positionSeconds() - position) /
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                const double after = skewSeconds(audio);
                std::cout << "Replay " << speed << "x: advance " << advance << ", latency at 1x " << latency * 1000 << " ms, sound-position "
                    << before * 1000 << " -> " << after * 1000 << " ms\n";
                if (from < 0.9 || std::abs(advance / speed - 1) > 0.05 || std::abs(after / speed - latency) > 0.012 || std::abs(after - before) > 0.02)
                    throw std::runtime_error("replay speed separated the sound from the position");
            } else std::cout << "Replay " << speed << "x: not supported by this device\n";
            audio.stop();
            audio.enableReplayClock(false);
        }
    }
    static void pauseMixer(AudioEngine& audio) {
        audio.running_ = false;
        SetEvent(audio.audioEvent_);
        if (audio.worker_.joinable()) audio.worker_.join();
    }
    static void resumeMixer(AudioEngine& audio) {
        audio.running_ = true;
        audio.worker_ = std::thread(&AudioEngine::workerLoop, &audio);
    }
    static uint64_t nextFrame(const AudioEngine& audio) { return audio.nextFrame_.load(); }
    static void verifyExclusiveWaitTimeout(AudioEngine& audio) {
        std::wstring error;
        if (!audio.start(error)) throw std::runtime_error("timeout test could not open WASAPI");
        if (audio.loadEffect(L"busy", L"unused.wav", error) || error.find(L"멈춘") == std::wstring::npos)
            throw std::runtime_error("active WASAPI output did not reject an effect replacement");
        pauseMixer(audio);
        const HANDLE deviceEvent = audio.audioEvent_;
        const HANDLE silentEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!silentEvent) throw std::runtime_error("timeout test could not create a wait event");
        audio.audioEvent_ = silentEvent;
        audio.exclusiveModeActive_ = true;
        const auto before = nextFrame(audio);
        resumeMixer(audio);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const bool healthy = audio.isRunning() && !audio.deviceLost() && nextFrame(audio) == before;
        pauseMixer(audio);
        audio.audioEvent_ = deviceEvent;
        CloseHandle(silentEvent);
        audio.stop();
        if (!healthy) throw std::runtime_error("exclusive timeout rendered without a signal or reported device loss");
        std::cout << "AudioTests: exclusive wait timeout skipped rendering and kept the stream active.\n";
    }
    // What the render thread does when the device fails: stop rendering and flag the loss.
    static void loseDevice(AudioEngine& audio) {
        pauseMixer(audio);
        audio.deviceLost_ = true;
    }
};

// Keysound-heavy charts such as [EBIMAYO]GOODRUSH decode to ~563MB of PCM and must still load on x64.
static_assert(sizeof(void*) < 8 || AudioEngine::kChartDecodeLimitBytes >= 1024ull * 1024ull * 1024ull,
    "x64 per-chart keysound decode budget must admit keysound-heavy charts above 512MB");

int main(int argc, char** argv) {
    if(argc==2&&std::string(argv[1])=="--selection-policy"){
        for(int configured=0;configured<=100;++configured){if(SelectionAudio::musicVolume(configured,false)!=configured||SelectionAudio::musicVolume(configured,true)!=std::min(configured,5)||SelectionAudio::musicVolume(configured,false)!=configured)return 30;}
        const auto missing=std::filesystem::current_path()/L"Validation"/(L"MissingSelectionAudio-"+std::to_wstring(GetCurrentProcessId()));std::filesystem::create_directories(missing);
        SelectionAudio audio;audio.initialize(missing,{},{missing,missing});if(!audio.musicPath().empty()||audio.decisionReady())return 31;audio.initialize(missing);audio.tickMusic(100,80,false,32);audio.tickMusic(100,80,true,32);audio.decide(100,100,32);audio.tickDecision();audio.stopMusic();audio.shutdown();
        std::cout<<"PASS: 101 volume/duck/restore policies and absent optional files (no playback)\n";return 0;
    }

    const HRESULT comStartup = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const HRESULT startup = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(startup)) {
        std::cerr << "Media Foundation startup failed.\n";
        return 1;
    }
    int result = 0;
    const auto root = std::filesystem::temp_directory_path() /
        (L"BmsPlayerAudioTests_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        std::filesystem::create_directories(root);
        {
            // OGG files whose comment header asks for more than the file holds (CVE-2023-45679, 45680, 45681).
            const auto u32 = [](std::uint32_t value) { return std::string(reinterpret_cast<const char*>(&value), 4); };
            const auto page = [&](char flags, std::uint32_t number, const std::string& packet) {
                return std::string("OggS\0", 5) + flags + std::string(8, '\0') + u32(1) + u32(number) + u32(0) + '\1' +
                    static_cast<char>(packet.size()) + packet;
            };
            const auto identity = "\1vorbis" + u32(0) + '\2' + u32(44100) + u32(0) + u32(0) + u32(0) + '\xB8' + '\1';
            std::string items;
            for (int i = 0; i < 8; ++i) items += u32(1) + 'a';
            const std::pair<std::uint32_t, std::string> comments[]{
                {0x20000001, items + u32(0xFFFFFFFE)}, {0x10000000, {}}, {64, u32(0xFFFFFFFE)}, {1, u32(0x7FFFFFFF)}};
            for (const auto& [count, tail] : comments) {
                const auto file = root / L"broken.ogg";
                { std::ofstream out(file, std::ios::binary); out << page(2, 0, identity) << page(0, 1, "\3vorbis" + u32(1) + 'x' + u32(count) + tail); }
                AudioEngine engine;
                std::wstring reason;
                if (engine.loadEffect(L"broken", file, reason)) throw std::runtime_error("a damaged OGG file was accepted");
            }
        }
        const auto wavePath = root / L"generated-tone.wav";
        writeWave(wavePath);
        bms::Chart chart;
        chart.path = root / L"tone.bms";
        chart.samples.emplace(L"01", wavePath);
        {
            auto sectionChart = chart;
            sectionChart.durationSeconds = 3;
            sectionChart.bgm.push_back({0, L"01"});
            PracticePreview section;
            section.prepare(sectionChart);
            section.select(0, 2, 1);
            section.select(0.2, 0.5, 0.5);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!section.playing() && std::chrono::steady_clock::now() < deadline) {
                section.tick(0, 0, 256); Sleep(10);
            }
            if (!section.playing()) throw std::runtime_error("practice section preview did not start");
            Sleep(150); section.tick(0, 0, 256);
            if (!section.playing()) throw std::runtime_error("practice preview ignored selected slow rate");
            Sleep(550); section.tick(0, 0, 256);
            if (section.playing()) throw std::runtime_error("practice preview did not stop at latest selected end");
            std::filesystem::remove(wavePath);
            section.select(0, 0.2, 1.5);
            const auto changedDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!section.playing() && std::chrono::steady_clock::now() < changedDeadline) {
                section.tick(0, 0, 256); Sleep(10);
            }
            if (!section.playing()) throw std::runtime_error("practice range change decoded audio again");
            section.stop();
            if (section.playing()) throw std::runtime_error("practice preview remained audible after close");
            section.reset(); writeWave(wavePath);
        }
        AudioEngine audio;
        std::wstring error;
        if (!audio.prepare(chart, error)) {
            std::wcerr << L"Generated WAV decode test failed: " << error << L"\n";
            result = 1;
        } else {
            std::cout << "AudioTests: generated WAV decoded with Windows Media Foundation.\n";
        }
        if (result == 0) {
            const auto corruptSample = root / L"corrupt-sample.wav";
            std::ofstream(corruptSample, std::ios::binary).put('x');
            auto partialChart = chart;
            partialChart.samples.emplace(L"02", corruptSample);
            size_t decodeFailures{};
            if (!audio.prepare(partialChart, error, nullptr, true, &decodeFailures) || decodeFailures != 1 || audio.decodedBytes() == 0)
                throw std::runtime_error("recoverable sample decode failure did not preserve the playable audio set");
            if (!audio.prepare(chart, error)) throw std::runtime_error("full sample reload after partial decode failed");
        }
        if (result == 0) {
            if (audio.decodedBytes() == 0) throw std::runtime_error("decoded song memory was not allocated");
            audio.releaseSong();
            if (audio.decodedBytes() != 0 || audio.durationSeconds() != 0 || audio.isRunning())
                throw std::runtime_error("song memory was retained after release");
            if (!audio.prepare(chart, error)) throw std::runtime_error("song reload after release failed");
            AudioEngineTestAccess::verifyMixing();
            audio.setVolumes(0, 0, 0, 0);
            AudioEngineTestAccess::verifyExclusiveWaitTimeout(audio);
            AudioEngineTestAccess::verifyPitchPreservingMix();
            AudioEngineTestAccess::verifyRetriggerCut();
            AudioEngineTestAccess::verifyOutputFormats();
            AudioEngineTestAccess::verifyExclusiveOutput(audio);
            AudioEngineTestAccess::verifyAsioOutput(audio, wavePath);
            audio.setVolumes(0, 0, 0, 0);
            const auto watcher=AudioEngine::watchDefaultEndpoint();
            if(!watcher||AudioEngine::endpoints().empty())throw std::runtime_error("endpoint enumeration or registration failed");
            AudioEngine::selectEndpoint(L"missing-test-endpoint");
            if(!audio.setBufferFrames(0)||!audio.start(error)||!audio.endpointFallback()||!audio.queueTargetFrames())
                throw std::runtime_error("auto buffer or missing endpoint fallback failed");
            audio.stop();
            AudioEngine::selectEndpoint({});
            for (uint32_t frames : {32u, 64u, 128u, 256u, 512u, 1024u}) {
                if (!audio.setBufferFrames(frames) || audio.bufferFrames() != frames || !audio.start(error))
                    throw std::runtime_error("configured audio buffer could not start output");
                const uint32_t target = audio.queueTargetFrames(), period = audio.enginePeriodFrames();
                std::cout << "Requested block " << frames << ", device buffer " << audio.deviceBufferFrames()
                    << ", engine period " << period << ", queue target " << target << " frames at " << audio.sampleRate() << " Hz\n";
                if (!period || target != std::min(audio.deviceBufferFrames(), period + frames))
                    throw std::runtime_error("shared queue target ignored the requested buffer");
                for (int voice = 0; voice < 256; ++voice) audio.trigger(L"01");
                const double before = audio.positionSeconds();
                Sleep(40); // the fill before the stream starts takes the whole buffer
                for (int poll = 0; poll < 12; ++poll) {
                    Sleep(10);
                    if (AudioEngineTestAccess::queuedFrames(audio) > target)
                        throw std::runtime_error("shared stream queued more than its target");
                }
                if (!audio.isRunning()) throw std::runtime_error("configured audio buffer stopped unexpectedly");
                const double elapsed = audio.positionSeconds() - before;
                if (elapsed < 0.10 || elapsed > 0.25) throw std::runtime_error("dense polyphony altered transport speed");
                audio.stop();
            }
            if (audio.setBufferFrames(441) || audio.bufferFrames() != 1024)
                throw std::runtime_error("unsupported buffer value altered the setting");
            audio.setBufferFrames(32);
            if (!audio.start(error)) throw std::runtime_error("underrun regression stream could not start");
            AudioEngineTestAccess::pauseMixer(audio);
            const double beforeStall = audio.positionSeconds();
            Sleep(220);
            const double afterStall = audio.positionSeconds();
            if (afterStall - beforeStall < 0.20) throw std::runtime_error("underrun slowed game time");
            AudioEngineTestAccess::resumeMixer(audio);
            Sleep(40);
            if (AudioEngineTestAccess::nextFrame(audio) + 1024 < static_cast<uint64_t>(audio.positionSeconds() * audio.sampleRate()))
                throw std::runtime_error("underrun recovery replayed overdue audio");
            audio.stop();
            std::cout << "AudioTests: WASAPI six sizes, 256 voices, forced underrun and real-time recovery passed.\n";
            AudioEngineTestAccess::verifySoundFollowsPosition(audio);
            chart.bgm.push_back({0, L"01"});
            if (!audio.prepare(chart, error) || !audio.startAt(0.5, error)) throw std::runtime_error("preview seek failed");
            Sleep(60);
            const double previewPosition = audio.positionSeconds();
            Sleep(120);
            const double previewAdvance = audio.positionSeconds() - previewPosition;
            if (previewPosition < 0.5 || previewPosition > 0.75 || previewAdvance < 0.10 || previewAdvance > 0.25 || !audio.isRunning())
                throw std::runtime_error("preview seek offset or playback speed failed");
            audio.stop();
            for (double rate : {0.5, 0.75, 1.25, 1.5}) {
                if (!audio.startAt(0.25, error, rate)) throw std::runtime_error("practice rate output failed");
                Sleep(80);
                const double position = audio.positionSeconds();
                const auto started = std::chrono::steady_clock::now();
                Sleep(160);
                const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                if (std::abs(audio.positionSeconds() - position - elapsed * rate) > 0.045 || std::abs(audio.playbackRate() - rate) > 0.0001)
                    throw std::runtime_error("practice audio and chart transport rates diverged");
                if (!audio.pause()) throw std::runtime_error("practice pause failed");
                const double paused = audio.positionSeconds();
                Sleep(40);
                if (audio.positionSeconds() != paused || !audio.resume()) throw std::runtime_error("practice pause changed chart position");
                audio.stop();
            }
            {
                // A lost device: the UI freezes the song where it was, a plain resume fails, and reopening the
                // default device at that position continues the song and clears the loss.
                if (!audio.startAt(0.25, error)) throw std::runtime_error("device loss test could not start");
                Sleep(120);
                AudioEngineTestAccess::loseDevice(audio);
                if (!audio.deviceLost() || audio.isRunning()) throw std::runtime_error("device loss was not reported");
                audio.holdAfterDeviceLoss();
                const double held = audio.positionSeconds();
                Sleep(40);
                if (audio.positionSeconds() != held || held < 0.25) throw std::runtime_error("device loss did not hold the song position");
                if (audio.resume()) throw std::runtime_error("resume succeeded on a lost device");
                if (!audio.startAt(held, error) || audio.deviceLost() || std::abs(audio.positionSeconds() - held) > 0.05)
                    throw std::runtime_error("reopening the device did not continue the song");
                audio.stop();
            }
            if (audio.startAt(0, error, 0.09) || audio.startAt(0, error, 10.01)) throw std::runtime_error("out-of-range practice rate accepted");
            if (!audio.startAt(0, error) || audio.playbackRate() != 1.0) throw std::runtime_error("practice speed leaked into normal playback");
            audio.stop();
            std::cout << "AudioTests: practice 0.5x-1.5x, seek offset, pause and normal-rate restoration passed.\n";
            SongPreview preview;
            bms::Chart broken; broken.path = root / L"broken.bms"; broken.previewAudio = root / L"missing.wav";
            preview.select(broken);
            chart.previewAudio = wavePath; chart.previewStartSeconds = 42;
            const auto corrupt = root / L"preview-corrupt.wav";
            std::ofstream(corrupt, std::ios::binary).put('x');
            chart.previewAudioCandidates = {corrupt, wavePath};
            preview.select(chart);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!preview.playing() && std::chrono::steady_clock::now() < deadline) {
                preview.tick(0, 0, 256); Sleep(10);
            }
            if (!preview.playing() || preview.chartTime(0) < 42 || preview.chartTime(0) >= 43)
                throw std::runtime_error("latest preview or BGA timeline offset failed");
            preview.reset();
            if (preview.playing()) throw std::runtime_error("preview did not stop on cancellation");
            bms::Chart fallback;
            fallback.path = root / L"fallback.bms";
            fallback.previewAudio = corrupt; fallback.samples[L"01"] = wavePath;
            fallback.samples[L"02"] = root / L"missing-key.wav";
            fallback.bgm = {{0, L"01"}, {0, L"02"}};
            preview.select(fallback);
            const auto fallbackDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!preview.playing() && std::chrono::steady_clock::now() < fallbackDeadline) {
                preview.tick(0, 0, 256); Sleep(10);
            }
            if (!preview.playing() || !preview.lastError().empty()) throw std::runtime_error("unreadable preview did not fall back to usable chart audio");
            preview.shutdown();
            std::ofstream(chart.path) << "#TITLE Preview\n#BPM 120\n#PREVIEW generated-tone.wav\n"
                "#WAV01 generated-tone.wav\n#00111:01\n";
            std::ofstream(fallback.path) << "#TITLE Fallback\n#BPM 120\n#PREVIEW preview-corrupt.wav\n"
                "#WAV01 generated-tone.wav\n#00111:01\n";
            SongPreview warm;
            warm.pauseWarmup(true);
            warm.prewarm({chart, fallback}, {0, 1});
            const auto warmDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while ((!warm.cached(chart.path) || !warm.cached(fallback.path)) && std::chrono::steady_clock::now() < warmDeadline) Sleep(10);
            if (!warm.cached(chart.path) || !warm.cached(fallback.path) || warm.playing())
                throw std::runtime_error("sequential background preview preparation failed or played without selection");
            std::filesystem::remove(wavePath);
            // The output opens on its own thread; the cached decode (its source file is gone) must still start.
            const auto startWarm = [&] {
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                do { warm.tick(0, 0, 256); Sleep(1); } while (!warm.playing() && std::chrono::steady_clock::now() < until);
            };
            warm.select(chart); startWarm();
            if (!warm.playing() || warm.chartTime(0) < 42) throw std::runtime_error("warm preview was decoded again on selection");
            warm.reset(); warm.select(fallback); startWarm();
            if (!warm.playing()) throw std::runtime_error("second sequentially prepared preview could not be reused");
            warm.reset(); warm.select(chart); startWarm();
            if (!warm.playing()) throw std::runtime_error("returning to a cached preview lost prepared audio");
            warm.clearCache();
            if (warm.cached(chart.path) || warm.cached(fallback.path) || warm.playing())
                throw std::runtime_error("library reload retained old prepared preview audio");
            warm.shutdown(); writeWave(wavePath);
        }
        if (result == 0 && argc > 1) {
            if ((std::string(argv[1]) == "--preview-chart" || std::string(argv[1]) == "--preview-group") && argc == 3) {
                const bool grouped = std::string(argv[1]) == "--preview-group";
                bms::Chart actual;
                if (grouped) {
                    std::vector<bms::Chart> charts;
                    for (const auto* file : {L"dive_l7.bme", L"dive_n7.bme", L"dive_a7.bme"})
                        charts.push_back(bms::BmsParser().parse(std::filesystem::path(argv[2]) / file).chart);
                    const auto representative = bms::sharePreviewTiming(charts, {0, 1, 2});
                    actual = charts[representative];
                    for (const auto& variant : charts) if (variant.previewStartSeconds != actual.previewStartSeconds)
                        throw std::runtime_error("actual grouped variants use different highlights");
                } else actual = bms::BmsParser().parse(argv[2]).chart;
                if (!actual.playable || actual.notes.empty() || actual.previewStartSeconds <= 0)
                    throw std::runtime_error("actual chart did not select a playable highlight");
                SongPreview actualPreview;
                if (grouped) {
                    actualPreview.prewarm({actual}, {0});
                    const auto cacheDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                    while (!actualPreview.cached(actual.path) && std::chrono::steady_clock::now() < cacheDeadline) Sleep(10);
                    if (!actualPreview.cached(actual.path)) throw std::runtime_error("actual group did not prewarm");
                }
                const auto selectedAt = std::chrono::steady_clock::now();
                actualPreview.select(actual);
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                while (!actualPreview.playing() && std::chrono::steady_clock::now() < deadline) {
                    actualPreview.tick(0, 0, 256); Sleep(10);
                }
                if (!actualPreview.playing()) {
                    std::wcerr << actualPreview.lastError() << L'\n';
                    throw std::runtime_error("actual chart preview did not start");
                }
                const double selectionMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - selectedAt).count();
                Sleep(250); actualPreview.tick(0, 0, 256);
                const double time = actualPreview.chartTime(0);
                if (actual.previewAudio.empty() && (time < actual.previewStartSeconds + 0.2 || time > actual.previewStartSeconds + 1))
                    throw std::runtime_error("actual highlight audio position or rate is wrong");
                std::wcout << L"Actual preview: " << actual.title << L", start=" << actual.previewStartSeconds
                    << L" sec, audio timeline=" << time << L" sec, dedicated preview=" << !actual.previewAudio.empty() << L'\n';
                if (grouped) std::wcout << L"Three grouped charts share this section; cached selection startup=" << selectionMs << L" ms\n";
                actualPreview.shutdown();
            } else if (std::string(argv[1]) == "--effects" && argc == 4) {
                AudioEngine effects;
                std::wstring effectError;
                if (!effects.loadEffect(L"levelchange", argv[2], effectError) || !effects.loadEffect(L"click", argv[3], effectError)) {
                    std::wcerr << L"UI effect MP3 decode test failed: " << effectError << L"\n";
                    result = 1;
                } else std::cout << "AudioTests: both UI effect MP3 files decoded.\n";
            } else {
                const std::filesystem::path externalPath(argv[1]);
                bms::Chart encodedChart;
                if (bms::toLower(externalPath.extension().wstring()) == L".ogg")
                    encodedChart.samples.emplace(L"01", externalPath);
                else {
                    auto externalParsed = bms::BmsParser().parse(externalPath);
                    if (!externalParsed.chart.playable) {
                        std::wcerr << L"External chart is not playable: " << externalParsed.chart.blockReason << L"\n";
                        result = 1;
                    } else encodedChart = std::move(externalParsed.chart);
                }
                AudioEngine encodedAudio;
                std::wstring encodedError;
                if (result == 0 && !encodedAudio.prepare(encodedChart, encodedError)) {
                    std::wcerr << L"Encoded audio decode test failed: " << encodedError << L"\n";
                    result = 1;
                } else if (result == 0) std::cout << "AudioTests: external encoded audio decode passed.\n";
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "AudioTests failed: " << error.what() << "\n";
        result = 1;
    }
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    MFShutdown();
    if (SUCCEEDED(comStartup)) CoUninitialize();
    return result;
}
