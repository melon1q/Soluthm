#pragma once
#include "AudioEngine.h"
#include <condition_variable>
#include <optional>
#include <set>
#include <deque>
#include <future>
#include <mfapi.h>

// Sequential library prefetch and foreground requests share one decoder worker.
class SongPreview {
    friend struct SongPreviewTestAccess;
    struct Prepared {
        std::unique_ptr<AudioEngine> audio;
        std::shared_ptr<std::atomic_bool> cancellation;
        double start{}, length{}, chartOffset{};
        uint64_t age{};
    };
    std::filesystem::path normalization_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    std::optional<bms::Chart> requested_;
    struct WarmupEntry {
        std::filesystem::path path;
        std::optional<std::pair<double, double>> previewRange;
    };
    std::deque<WarmupEntry> warmup_;
    std::unordered_map<std::wstring, Prepared> cache_;
    // Freeing decoded audio takes up to tens of milliseconds, and the UI thread takes mutex_ on every loop turn.
    // What leaves the cache waits here until the worker frees it without the lock.
    std::vector<Prepared> discarded_;
    std::shared_ptr<std::atomic_bool> warmCancelled_ = std::make_shared<std::atomic_bool>(false);
    std::wstring desiredKey_, activeKey_, inFlightKey_;
    uint64_t age_{};
    bool warmupPaused_{};
    std::shared_ptr<std::atomic_bool> cancelled_;
    std::shared_ptr<std::atomic_bool> inFlightCancellation_;
    std::optional<Prepared> active_;
    // Opening and closing an output device takes long enough to stall a select frame, so it runs on its own
    // thread, one at a time. The engine belongs to that thread until the result is taken.
    struct DeviceResult { std::shared_ptr<Prepared> item; bool closed{}, opened{}; std::wstring error; };
    std::future<DeviceResult> device_;
    bool restarting_{}; // the loop point reopens the output; the preview still counts as playing
    double restartTime_{};
    std::wstring error_;
    bool stopping_{};
    void stopActive() {
        if (!active_) return;
        active_->audio->stop();
        {
            std::lock_guard lock(mutex_);
            store(activeKey_, std::move(*active_));
            active_.reset();
            activeKey_.clear();
        }
        changed_.notify_one();
    }
    template<class Work> static std::future<DeviceResult> onDeviceThread(Prepared&& prepared, Work work) {
        auto item = std::make_shared<Prepared>(std::move(prepared)); // std::async needs a copyable task
        return std::async(std::launch::async, [item, work] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            DeviceResult result; result.item = item;
            work(result);
            if (SUCCEEDED(com)) CoUninitialize();
            return result;
        });
    }
    void closeActive() {
        if (!active_) return;
        active_->audio->setVolumes(0, 0, 0, 0);
        device_ = onDeviceThread(std::move(*active_), [](DeviceResult& result) {
            result.item->audio->stop();
            result.closed = true;
        });
        active_.reset();
    }
    void openOutput(Prepared&& prepared) {
        device_ = onDeviceThread(std::move(prepared), [](DeviceResult& result) {
            auto& item = *result.item;
            result.opened = item.length > 0 && item.audio->startAt(item.start, result.error);
        });
    }
    // Takes the finished device work back, waiting for it if it is still running.
    void finishDevice() {
        if (!device_.valid()) return;
        auto result = device_.get();
        restarting_ = false;
        if (result.opened) { active_ = std::move(*result.item); return; }
        {
            std::lock_guard lock(mutex_);
            if (result.closed) store(activeKey_, std::move(*result.item));
            else if (activeKey_ == desiredKey_) error_ = result.error.empty() ? L"재생할 미리보기 음원이 없습니다." : result.error;
            activeKey_.clear();
        }
        changed_.notify_one();
    }
    // Lock held. True when older entries had to leave for it.
    bool store(const std::wstring& key, Prepared result) {
        result.age = ++age_;
        if (const auto same = cache_.find(key); same != cache_.end()) discarded_.push_back(std::exchange(same->second, std::move(result)));
        else cache_.emplace(key, std::move(result));
        bool evicted = false;
        size_t bytes = 0;
        for (const auto& [name, item] : cache_) bytes += item.audio->decodedBytes();
        while (!cache_.empty() && (cache_.size() > 64 || bytes > 256ull * 1024 * 1024)) {
            auto oldest = cache_.end();
            for (auto it = cache_.begin(); it != cache_.end(); ++it) {
                if (it->first == desiredKey_) continue;
                if (oldest == cache_.end() || it->second.age < oldest->second.age) oldest = it;
            }
            if (oldest == cache_.end()) break;
            bytes -= oldest->second.audio->decodedBytes();
            discarded_.push_back(std::move(oldest->second)); cache_.erase(oldest);
            evicted = true;
        }
        return evicted;
    }
    void workerLoop() {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(com)) return;
        for (;;) {
            bms::Chart chart;
            std::optional<std::pair<double, double>> warmupRange;
            std::shared_ptr<std::atomic_bool> cancellation;
            std::vector<Prepared> discarded;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] { return stopping_ || !discarded_.empty() || requested_.has_value() || (!warmupPaused_ && !warmup_.empty()); });
                if (stopping_) break;
                if (!discarded_.empty()) { discarded.swap(discarded_); continue; } // freed after the lock
                if (requested_) { chart = std::move(*requested_); requested_.reset(); cancellation = cancelled_; }
                else {
                    chart.path = std::move(warmup_.front().path);
                    warmupRange = warmup_.front().previewRange;
                    warmup_.pop_front();
                    chart.catalogOnly = true;
                    cancellation = warmCancelled_;
                }
                if (cache_.contains(chart.path.wstring()) || (!activeKey_.empty() && chart.path.wstring() == activeKey_)) continue;
                inFlightKey_ = chart.path.wstring();
                inFlightCancellation_ = cancellation;
            }
            std::wstring error;
            try {
                std::filesystem::path cache;
                {std::lock_guard lock(mutex_);cache=normalization_;}
                if(chart.catalogOnly)chart=bms::BmsParser().parse(chart.path).chart;
                if (warmupRange) {
                    chart.previewStartSeconds = warmupRange->first;
                    chart.previewDurationSeconds = warmupRange->second;
                }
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
                        if(!cache.empty())result.audio->normalize(previewChart,cache,cancellation.get());
                        result.chartOffset = chart.previewStartSeconds;
                        result.start = 0; result.length = result.audio->durationSeconds();
                        prepared = true; break;
                    }
                }
                if (!prepared && !cancellation->load()) {
                    for (const auto& note : chart.notes) {
                        if(!note.sampleId.empty())chart.bgm.push_back({note.timeSeconds,note.sampleId});
                        if(note.longNote() && !note.endSampleId.empty())chart.bgm.push_back({note.timeSeconds+note.lengthSeconds,note.endSampleId});
                    }
                    // Only decode samples which can contribute before the preview ends.
                    std::set<std::wstring> used;
                    std::erase_if(chart.bgm, [&](const bms::BgmEvent& event) {
                        if (event.timeSeconds >= result.start + result.length) return true;
                        used.insert(event.sampleId); return false;
                    });
                    if(!chart.bmson)std::erase_if(chart.samples,[&](const auto& entry){return !used.contains(entry.first);});
                    prepared = result.audio->prepare(chart, error, cancellation.get(), true);
                    if(prepared&&!cache.empty()){
                        chart.notes.clear(); // already included in preview BGM
                        result.audio->normalize(chart,cache,cancellation.get());
                    }
                }
                if (prepared && !cancellation->load()) {
                    if (result.start >= result.audio->durationSeconds()) result.start = 0;
                    result.length = std::min(result.length, result.audio->durationSeconds() - result.start);
                    std::lock_guard lock(mutex_);
                    // Once the cache is full, warming on would only push out what was warmed before.
                    if (!stopping_ && !cancellation->load() && store(chart.path.wstring(), std::move(result)) && cancellation == warmCancelled_)
                        warmup_.clear();
                }
            } catch (...) { error = L"미리보기 음원을 준비하지 못했습니다."; }
            { std::lock_guard lock(mutex_);
              if (!error.empty() && !cancellation->load() && chart.path.wstring() == desiredKey_) error_ = error;
              inFlightKey_.clear(); inFlightCancellation_.reset(); }
        }
        CoUninitialize();
    }
public:
    static constexpr uint32_t fadeDurationMs = 150;
    ~SongPreview() { shutdown(); }
    bool playing() const { return restarting_ || (active_ && active_->audio->isRunning()); }
    // True while a device is opening or closing: tick() has a result to collect.
    bool retiring() const noexcept { return device_.valid(); }
    std::wstring lastError() { std::lock_guard lock(mutex_); return error_; }
    double chartTime(double fallback) const {
        if (restarting_) return restartTime_;
        return playing() ? active_->chartOffset + active_->audio->positionSeconds() : fallback;
    }
    bool cached(const std::filesystem::path& path) { std::lock_guard lock(mutex_); return cache_.contains(path.wstring()) || (!activeKey_.empty() && activeKey_ == path.wstring()); }
    void setNormalization(const std::filesystem::path& cache){
        { std::lock_guard lock(mutex_);if(normalization_==cache)return;normalization_=cache; }
        clearCache();
    }
    void prewarm(const std::vector<bms::Chart>& charts, const std::vector<size_t>& indices) {
        clearCache();
        {
            std::lock_guard lock(mutex_);
            if(!normalization_.empty())return;
            for (const auto index : indices) {
                const auto& chart = charts[index];
                WarmupEntry entry{chart.path};
                if (!chart.catalogOnly) entry.previewRange.emplace(chart.previewStartSeconds, chart.previewDurationSeconds);
                warmup_.push_back(std::move(entry));
            }
            warmupPaused_ = false;
        }
        if (!worker_.joinable()) worker_ = std::thread(&SongPreview::workerLoop, this);
        changed_.notify_one();
    }
    void pauseWarmup(bool paused) {
        {
            std::lock_guard lock(mutex_);
            if (warmupPaused_ == paused) return;
            warmupPaused_ = paused;
        }
        if (!paused) changed_.notify_one();
    }
    void clearCache() {
        reset();
        std::lock_guard lock(mutex_); *warmCancelled_ = true;
        warmCancelled_ = std::make_shared<std::atomic_bool>(false); warmup_.clear(); cache_.clear();
    }
    void reset(bool deferStop = false) {
        // A deferred stop never waits: a device still opening is closed by the tick that collects it.
        if (!deferStop) { finishDevice(); stopActive(); }
        else if (!device_.valid()) closeActive();
        std::lock_guard lock(mutex_);
        if (cancelled_) *cancelled_ = true;
        requested_.reset();
        error_.clear();
        desiredKey_.clear();
        if (!active_ && !device_.valid()) activeKey_.clear();
    }
    void select(const bms::Chart& chart) {
        reset(true);
        { std::lock_guard lock(mutex_); desiredKey_ = chart.path.wstring(); cancelled_ = std::make_shared<std::atomic_bool>(false);
          if (!cache_.contains(desiredKey_) && activeKey_ != desiredKey_ &&
              (inFlightKey_ != desiredKey_ || !inFlightCancellation_ || inFlightCancellation_->load())) requested_ = chart; }
        if (!worker_.joinable()) worker_ = std::thread(&SongPreview::workerLoop, this);
        changed_.notify_one();
    }
    void tick(int master, int volume, int buffer, uint32_t fadeInMs = 600) {
        if (device_.valid()) {
            if (device_.wait_for(std::chrono::seconds::zero()) != std::future_status::ready) return;
            finishDevice();
        }
        if (active_ && activeKey_ != desiredKey_) { closeActive(); return; } // moved on while it was opening
        if (!active_) {
            std::optional<Prepared> ready;
            { std::lock_guard lock(mutex_);
              auto found = cache_.find(desiredKey_);
              if (found != cache_.end()) { ready = std::move(found->second); cache_.erase(found); activeKey_ = desiredKey_; } }
            if (ready) {
                ready->audio->setVolumes(master, volume, volume, 0);
                ready->audio->setMusicFadeIn(fadeInMs);
                ready->audio->setBufferFrames(buffer);
                openOutput(std::move(*ready));
            }
            return;
        }
        active_->audio->setVolumes(master, volume, volume, 0);
        if (active_->audio->positionSeconds() >= active_->start + active_->length) {
            restartTime_ = active_->chartOffset + active_->start;
            restarting_ = true;
            active_->audio->setBufferFrames(buffer);
            openOutput(std::move(*active_));
            active_.reset();
        }
    }
    void shutdown() {
        reset();
        { std::lock_guard lock(mutex_); stopping_ = true; *warmCancelled_ = true; cache_.clear(); warmup_.clear(); }
        changed_.notify_all();
        if (worker_.joinable()) worker_.join();
        discarded_.clear();
    }
};
