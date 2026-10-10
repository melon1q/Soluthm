#pragma once

#include "BmsParser.h"
#include "AudioPositionClock.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <mmsystem.h>

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool prepare(const bms::Chart& chart, std::wstring& error, const std::atomic_bool* cancelled = nullptr);
    bool start(std::wstring& error);
    void stop();
    void trigger(const std::wstring& sampleId);
    void setVolumes(int master, int music, int keys) noexcept;
    double positionSeconds() const;
    double lastRawPositionSeconds() const { return lastRawPositionSeconds_; }
    double durationSeconds() const noexcept { return durationSeconds_; }
    bool isRunning() const noexcept { return running_.load(); }

private:
    const std::atomic_bool* prepareCancelled_{};
    struct AudioData { std::vector<int16_t> pcm; };
    struct BgmFrame { uint64_t frame{}; std::wstring id; };
    struct Voice { const AudioData* data{}; uint64_t startFrame{}; bool keySound{}; };
    struct OutputBuffer { WAVEHDR header{}; std::vector<int16_t> samples; };

    static constexpr uint32_t sampleRate_ = 44100;
    static constexpr uint32_t channels_ = 2;
    static constexpr uint32_t framesPerBuffer_ = 441;
    static constexpr size_t bufferCount_ = 4;

    bool decodeFile(const std::filesystem::path& path, AudioData& data, std::wstring& error) const;
    void workerLoop();
    void fillBuffer(OutputBuffer& buffer);

    std::unordered_map<std::wstring, std::shared_ptr<AudioData>> samples_;
    std::vector<BgmFrame> bgm_;
    double durationSeconds_{};
    size_t nextBgm_{};
    std::vector<Voice> voices_;
    std::mutex triggerMutex_;
    std::vector<std::wstring> pendingTriggers_;
    std::atomic_bool running_{ false };
    std::atomic<uint64_t> nextFrame_{ 0 };
    std::atomic<float> masterVolume_{ 1.0f }, musicVolume_{ 1.0f }, keyVolume_{ 1.0f };
    HWAVEOUT waveOut_{};
    HANDLE audioEvent_{};
    HANDLE stopEvent_{};
    std::thread worker_;
    std::vector<OutputBuffer> buffers_;
    mutable AudioPositionClock positionClock_;
    mutable double lastRawPositionSeconds_{};
};
