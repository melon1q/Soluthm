#pragma once
#include "AudioEngine.h"
#include <condition_variable>
#include <optional>
#include <set>
#include <mfapi.h>

// Decode on one reusable worker. A new selection cancels and replaces older work.
class SongPreview {
    struct Prepared {
        std::unique_ptr<AudioEngine> audio;
        std::shared_ptr<std::atomic_bool> cancellation;
        double start{}, length{}, chartOffset{};
    };
    std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    std::optional<bms::Chart> requested_;
    std::shared_ptr<std::atomic_bool> cancelled_;
    std::optional<Prepared> completed_, active_;
    std::wstring error_;
    bool stopping_{};
    void workerLoop() {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(com)) return;
        for (;;) {
            bms::Chart chart;
            std::shared_ptr<std::atomic_bool> cancellation;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] { return stopping_ || requested_.has_value(); });
                if (stopping_) break;
                chart = std::move(*requested_); requested_.reset(); cancellation = cancelled_;
            }
            std::wstring error;
            try {
                Prepared result; result.audio = std::make_unique<AudioEngine>(); result.cancellation = cancellation;
                result.start = chart.previewStartSeconds; result.length = chart.previewDurationSeconds;
                auto candidates = chart.previewAudioCandidates;
                if (!chart.previewAudio.empty() && std::find(candidates.begin(), candidates.end(), chart.previewAudio) == candidates.end())
                    candidates.insert(candidates.begin(), chart.previewAudio);
                bool prepared = false;
                for (const auto& file : candidates) {
                    if (cancellation->load()) break;
                    bms::Chart previewChart;
                    previewChart.samples[L"preview"] = file;
                    previewChart.bgm.push_back({0, L"preview"});
                    if (result.audio->prepare(previewChart, error, cancellation.get())) {
                        result.chartOffset = chart.previewStartSeconds;
                        result.start = 0; result.length = result.audio->durationSeconds();
                        prepared = true; break;
                    }
                }
                if (!prepared && !cancellation->load()) {
                    for (const auto& note : chart.notes) chart.bgm.push_back({note.timeSeconds, note.sampleId});
                    // Only decode samples which can contribute before the preview ends.
                    std::set<std::wstring> used;
                    std::erase_if(chart.bgm, [&](const bms::BgmEvent& event) {
                        if (event.timeSeconds >= result.start + result.length) return true;
                        used.insert(event.sampleId); return false;
                    });
                    std::erase_if(chart.samples, [&](const auto& entry) { return !used.contains(entry.first); });
                    prepared = result.audio->prepare(chart, error, cancellation.get(), true);
                }
                if (prepared && !cancellation->load()) {
                    if (result.start >= result.audio->durationSeconds()) result.start = 0;
                    result.length = std::min(result.length, result.audio->durationSeconds() - result.start);
                    std::lock_guard lock(mutex_);
                    if (!stopping_ && !cancellation->load()) completed_ = std::move(result);
                }
            } catch (...) { error = L"미리보기 음원을 준비하지 못했습니다."; }
            if (!error.empty() && !cancellation->load()) {
                std::lock_guard lock(mutex_); if (!stopping_ && !cancellation->load()) error_ = error;
            }
        }
        CoUninitialize();
    }
public:
    ~SongPreview() { shutdown(); }
    bool playing() const { return active_ && active_->audio->isRunning(); }
    std::wstring lastError() { std::lock_guard lock(mutex_); return error_; }
    double chartTime(double fallback) const { return playing() ? active_->chartOffset + active_->audio->positionSeconds() : fallback; }
    void reset() {
        { std::lock_guard lock(mutex_); if (cancelled_) *cancelled_ = true; requested_.reset(); completed_.reset(); error_.clear(); }
        active_.reset();
    }
    void select(const bms::Chart& chart) {
        reset();
        { std::lock_guard lock(mutex_); cancelled_ = std::make_shared<std::atomic_bool>(false); requested_ = chart; }
        if (!worker_.joinable()) worker_ = std::thread(&SongPreview::workerLoop, this);
        changed_.notify_one();
    }
    void tick(int master, int volume, int buffer) {
        std::optional<Prepared> ready;
        { std::lock_guard lock(mutex_); if (completed_) { ready = std::move(completed_); completed_.reset(); } }
        if (ready) {
            active_ = std::move(ready);
            active_->audio->setVolumes(master, volume, volume, 0);
            active_->audio->setBufferFrames(buffer);
            std::wstring error;
            if (active_->length <= 0 || !active_->audio->startAt(active_->start, error)) {
                active_.reset(); std::lock_guard lock(mutex_);
                error_ = error.empty() ? L"재생할 미리보기 음원이 없습니다." : error;
            }
        }
        if (!active_) return;
        active_->audio->setVolumes(master, volume, volume, 0);
        if (active_->audio->positionSeconds() >= active_->start + active_->length) {
            std::wstring error;
            active_->audio->setBufferFrames(buffer);
            if (!active_->audio->startAt(active_->start, error)) active_.reset();
        }
    }
    void shutdown() {
        reset();
        { std::lock_guard lock(mutex_); stopping_ = true; }
        changed_.notify_all();
        if (worker_.joinable()) worker_.join();
    }
};
