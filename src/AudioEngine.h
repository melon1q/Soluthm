#pragma once
#include <span>

#include "AudioEffects.h"
#include "AudioEqualizer.h"
#include "AudioOutputFormat.h"
#include "BmsParser.h"
#include "LatestEffectRequest.h"
#include "PlayheadSmoother.h"

#include <atomic>
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <set>
#include <windows.h>
#include <mmsystem.h>
#include <audioclient.h>
#include <chrono>

namespace asio_output { class Output; }

class AudioEngine {
public:
    // Per-chart budget for pre-decoded keysound PCM. Keysound-heavy charts (e.g. ~750 one-second
    // OGG slices) legitimately exceed 512MB once decoded to 16-bit stereo, so x64 builds allow 2GB.
    static constexpr size_t kChartDecodeLimitBytes =
        (sizeof(void*) >= 8 ? 2048ull : 512ull) * 1024ull * 1024ull;

    AudioEngine(); // out of line: asio_output::Output is complete only in the .cpp
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool prepare(const bms::Chart& chart, std::wstring& error, const std::atomic_bool* cancelled = nullptr,
        bool tolerateDecodeFailures = false, size_t* decodeFailureCount = nullptr);
    // Replaces the prepared song's BGM with the chart's, without decoding again (a practice section moves notes
    // into BGM before each run). Only while output is stopped.
    void rescheduleSong(const bms::Chart& chart);
    // The output owner creates the loader, a worker prepares it without opening
    // output, and the owner adopts its song only after the worker has finished.
    [[nodiscard]] std::unique_ptr<AudioEngine> makeSongLoader();
    void adoptPreparedSong(AudioEngine& loader);
    bool loadEffect(const std::wstring& effectId, const std::filesystem::path& path, std::wstring& error);
    // Call only while output is stopped: the render thread reads the effect bank without a lock.
    void unloadEffect(const std::wstring& effectId) { if (!running_ && !worker_.joinable()) effects_.erase(effectId); }
    bool hasEffect(const std::wstring& effectId) const { return effects_.count(effectId) != 0; }
    void loadDiagnosticBeep();
    void loadReadyBpmBeep();
    bool start(std::wstring& error);
    bool startAt(double seconds, std::wstring& error, double playbackRate = 1.0);
    // rate: how fast the song runs. transpose: how far its pitch moves (1 keeps it).
    void normalize(const bms::Chart&,const std::filesystem::path&,const std::atomic_bool*);
    bool setReplayRate(double rate);
    double replayRate() const noexcept { return replaySpeed_; }
    void enableReplayClock(bool enabled){replayClock_=enabled; replaySpeed_=1;}
    bool preparePlaybackRate(double rate, std::wstring& error, const std::atomic_bool* cancelled = nullptr,
        double transpose = 1.0);
    double playbackRate() const noexcept { return playbackRate_; }
    bool startEffectsOnly(std::wstring& error);
    bool pause() noexcept;
    bool resume() noexcept;
    bool isPaused() const noexcept { return paused_.load(); }
    void stop();
    void requestStop() noexcept;
    bool renderWorkerStopped() const noexcept { return !renderWorkerActive_.load(); }
    void releaseSong();
    void setWasapiExclusiveEnabled(bool enabled) noexcept { exclusiveOutputRequested_.store(enabled, std::memory_order_relaxed); }
    bool wasapiExclusiveEnabled() const noexcept { return exclusiveOutputRequested_.load(std::memory_order_relaxed); }
    bool usingWasapiExclusive() const noexcept { return exclusiveModeActive_.load(std::memory_order_relaxed); }
    bool fellBackFromWasapiExclusive() const noexcept { return exclusiveModeFallback_.load(std::memory_order_relaxed); }
    // Whether the default device accepts any exclusive format. Opens no stream.
    static bool exclusiveFormatAvailable();
    // ASIO carries the song's output when a driver is named (never the menu sounds or replay playback). A
    // driver that will not open falls back to WASAPI shared and counts as fellBackFromWasapiExclusive().
    struct Endpoint { std::wstring id,name; };
    static std::vector<Endpoint> endpoints();
    static void selectEndpoint(std::wstring id);
    static std::shared_ptr<void> watchDefaultEndpoint();
    static bool consumeDefaultChange();
    bool endpointFallback() const noexcept { return endpointFallback_; }
    static std::vector<std::wstring> asioDrivers();
    void setAsioDriver(const std::wstring& name) { asioDriver_ = name; }
    bool usingAsio() const noexcept { return asio_ != nullptr; }
    const std::wstring& asioError() const noexcept { return asioError_; }
    uint32_t asioLatencyFrames() const noexcept;
    void trigger(const std::wstring& sampleId);
    bool triggerEffect(const std::wstring& effectId);
    // Length of a loaded system sound in seconds, or 0 when it is not loaded.
    double effectSeconds(const std::wstring& effectId) const {
        const auto found = effects_.find(effectId);
        return found == effects_.end() || !found->second || sampleRate_ == 0 ? 0.0 :
            static_cast<double>(found->second->samples().size() / channels_) / sampleRate_;
    }
    void setVolumes(int master, int music, int keys, int effects) noexcept;
    void setMusicFadeIn(uint32_t durationMs) noexcept;
    // One equalizer for the whole program: every engine (play, previews, system sounds) reads it,
    // and a change is heard from the next mixed block.
    static void setEqualizer(const EqualizerSettings& settings) noexcept {
        equalizerSettings_.store(settings.pack(), std::memory_order_relaxed);
    }
    static EqualizerSettings equalizer() noexcept {
        return EqualizerSettings::unpack(equalizerSettings_.load(std::memory_order_relaxed));
    }
    // The effector's three slots, shared and applied the same way (before the equalizer).
    static void setEffector(const EffectSettings& settings) noexcept {
        effectorSettings_.store(settings.pack(), std::memory_order_relaxed);
    }
    static EffectSettings effector() noexcept {
        return EffectSettings::unpack(effectorSettings_.load(std::memory_order_relaxed));
    }
    bool setBufferFrames(uint32_t frames) noexcept;
    uint32_t bufferFrames() const noexcept { return requestedBufferFrames_.load(); }
    uint32_t deviceBufferFrames() const noexcept { return deviceBufferFrames_; }
    // Shared mode: how far ahead the render thread fills (engine period + requested block), and the period
    // it was derived from. Exclusive mode and replay playback fill the whole device buffer.
    uint32_t queueTargetFrames() const noexcept { return queueTargetFrames_; }
    uint32_t enginePeriodFrames() const noexcept { return enginePeriodFrames_; }
    uint32_t sampleRate() const noexcept { return sampleRate_; }
    double positionSeconds() const;
    double lastRawPositionSeconds() const { return lastRawPositionSeconds_; }
    double durationSeconds() const noexcept { return durationSeconds_; }
    size_t decodedBytes() const noexcept { return songPcmBytes_ + ratePcmBytes_; }
    bool isRunning() const noexcept { return running_.load(); }
    // The output device went away (unplugged, disabled, driver reset): the render thread stopped and
    // the next successful start clears this. Set by the render thread, read by the UI thread.
    bool deviceLost() const noexcept;
    // UI thread, after deviceLost(): freeze positionSeconds() where the song was, as a pause does,
    // so the game holds still until the output is opened again (startAt).
    void holdAfterDeviceLoss() noexcept;

private:
    friend struct AudioEngineTestAccess;
#ifdef BMS_PERF_DIAGNOSTICS
    std::atomic<uint64_t> emptyPaddingEvents_{}, renderFailures_{};
#endif
    struct AudioData {
        std::vector<int16_t> pcm;
        std::shared_ptr<const AudioData> stem;
        size_t offset{}, length{}; // interleaved samples
        std::span<const int16_t> samples() const {
            if (stem) return std::span<const int16_t>(stem->pcm).subspan(offset, length);
            return pcm;
        }
    };
    struct BgmFrame { uint64_t frame{}; std::wstring id; };
    // sampleId points at the voice's key in the song sample map (stable while the song is loaded); a new
    // voice of the same WAV id cuts the older one at its start (LR2 / beatoraja), fading over cutFadeFrames.
    // It is the id, not the data, that decides: identical files may share one decoded buffer.
    static constexpr uint64_t noStop = ~uint64_t{};
    static constexpr uint64_t cutFadeFrames = 64;
    struct Voice { const AudioData* data{}; uint64_t startFrame{}; bool keySound{}; bool effectSound{};
        const std::wstring* sampleId{}; uint64_t stopFrame = noStop; };
    void startSongVoice(const std::wstring* sampleId, const AudioData* data, uint64_t frame, bool keySound);

    uint32_t sampleRate_ = 44100;
    bool decodeRateReady_{};
    OutputSample outputSample_ = OutputSample::Int16;
    uint32_t outputChannels_ = 2;
    static constexpr uint32_t channels_ = 2;
    std::atomic<uint32_t> requestedBufferFrames_{256};
    uint32_t framesPerBuffer_ = 256;

    bool decodeFile(const std::filesystem::path& path, AudioData& data, std::wstring& error,
        const std::atomic_bool* cancelled = nullptr) const;
    void configureDecodeRate();
    void workerLoop();
    void prepareTransport(uint32_t mixFrames, double startSeconds);
    bool startAsio(double startSeconds);
    bool openAsio(double startSeconds);
    static void renderAsio(void* context, float* mix, uint32_t frames);
    void fillBuffer(int16_t* target, uint32_t frames);
    bool renderAvailable();
    bool startOutput(std::wstring& error, bool effectsOnly, double startSeconds = 0, double playbackRate = 1.0);
    double playbackRate_ = 1.0;
    uint64_t transportStartFrame_{};

    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> samples_;
    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> playbackSamples_;
    size_t pcmBudget_ = kChartDecodeLimitBytes;
    size_t songPcmBytes_{}, ratePcmBytes_{};
    double preparedRate_ = 1.0, preparedTranspose_ = 1.0;
    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> effects_;
    std::vector<BgmFrame> bgm_;
    // The BGM schedule of a chart, and how long the song lasts with these samples.
    std::vector<BgmFrame> bgmSchedule(const bms::Chart& chart,
        const std::unordered_map<std::wstring, std::shared_ptr<AudioData>>& samples, double& duration) const;
    double durationSeconds_{};
    size_t nextBgm_{};
    std::vector<Voice> voices_;
    std::mutex triggerMutex_;
    std::vector<std::wstring> pendingTriggers_;
    LatestEffectRequest pendingEffect_;
    bool effectsOnly_{};
    bool slicedChart_{};
    // Every sample id of a sliced chart and whether it has sounded; filled before output starts, so the
    // render thread only sets flags.
    std::unordered_map<std::wstring, bool> triggeredSlices_;
    bool firstSliceTrigger(const std::wstring& id);
    std::atomic_bool running_{ false };
    std::atomic_bool paused_{ false };
    bool endpointFallback_{};
    std::atomic_bool deviceLost_{ false };
    std::atomic_bool exclusiveOutputRequested_{ false };
    std::atomic_bool exclusiveModeActive_{ false }, exclusiveModeFallback_{ false };
    mutable std::mutex deviceMutex_;
    double pausedPositionSeconds_{};
    std::chrono::steady_clock::time_point pausedAt_{};
    std::atomic<uint64_t> nextFrame_{ 0 };
    // Song frames passed over after an underrun. The device clock never counts them, the position must.
    std::atomic<uint64_t> skippedFrames_{ 0 };
    std::atomic<uint64_t> musicFadeDurationFrames_{};
    uint64_t musicFadeStartFrame_{}, musicFadeEndFrame_{};
    std::atomic<float> masterVolume_{ 1.0f }, musicVolume_{ 1.0f }, keyVolume_{ 1.0f }, effectVolume_{ 1.0f };
    float songGain_=1;
    bool replayClock_{};
    double replaySpeed_=1;
    // A changed replay speed is not followed by every device's clock, so from then on the position comes from
    // the song frames the device has taken: published by the render thread with the time they were read.
    bool replayMixClock_{};
    double replayLagSeconds_{0.015}; // output time from being taken to being heard; measured at normal speed
    std::atomic<uint64_t> consumedFrame_{};
    std::atomic<int64_t> consumedAt_{}; // steady_clock ticks; 0 while the pair is being written
    void publishConsumed(uint32_t padding) noexcept;
    double consumedPositionSeconds() const noexcept;
    IAudioClient* audioClient_{};
    IAudioRenderClient* renderClient_{};
    IAudioClock* audioClock_{};
    uint64_t clockFrequency_{};
    uint64_t qpcFrequency_{};
    std::wstring asioDriver_, asioError_;
    std::unique_ptr<asio_output::Output> asio_;
    double playedBeforeResetSeconds_{}; // output time the device clock counted before an exclusive resume
    uint32_t deviceBufferFrames_{};
    // Set before the render thread starts, like framesPerBuffer_.
    uint32_t queueTargetFrames_{};
    uint32_t enginePeriodFrames_{};
    std::chrono::steady_clock::time_point playbackEpoch_{};
    HANDLE audioEvent_{};
    HANDLE stopEvent_{};
    std::thread worker_;
    std::atomic_bool renderWorkerActive_{false};
    std::vector<float> mixBuffer_;
    inline static std::atomic<uint64_t> equalizerSettings_{0};
    Equalizer equalizer_;
    inline static std::atomic<uint64_t> effectorSettings_{0};
    EffectRack rack_;
    std::vector<float> keyBus_, bgmBus_; // used only while a slot targets the key or BGM sounds
    mutable double lastRawPositionSeconds_{};
    mutable double lastPositionSeconds_{};
    mutable double unsmoothedPositionSeconds_{};
    mutable bool useWallClock_{};
    mutable bms::PlayheadSmoother smoother_;
    mutable std::chrono::steady_clock::time_point smootherEpoch_{};
    mutable uint64_t smootherStartFrame_{};
};
