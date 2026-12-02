#pragma once

#include "AudioEngine.h"
#include <mfapi.h>

// Decode once off the UI thread, then reuse the complete chart for every range.
class PracticePreview {
    std::atomic_bool cancelled_{false};
    std::atomic_bool ready_{false};
    std::thread worker_;
    std::thread rateWorker_;
    std::atomic_bool rateCancelled_{false}, rateDone_{false};
    bool rateOkay_{};
    std::wstring rateError_;
    std::unique_ptr<AudioEngine> audio_;
    std::wstring error_;
    std::wstring outputError_;
    bool prepareThrew_{}, rateThrew_{};
    double start_{}, end_{}, rate_{1};
    bool requested_{}, pending_{};
    std::chrono::steady_clock::time_point changed_{};
    friend struct PracticePreviewTestAccess;

    template<class Work>
    static void startWorker(std::thread& thread, std::atomic_bool& done, bool& threw, Work work) noexcept {
        done.store(false, std::memory_order_relaxed);
        threw = false;
        try {
            thread = std::thread([&done, &threw, work = std::move(work)]() mutable {
                try { work(); }
                catch (...) { threw = true; }
                done.store(true, std::memory_order_release);
            });
        } catch (...) {
            threw = true;
            done.store(true, std::memory_order_release);
        }
    }
public:
    ~PracticePreview() { reset(); }
    void reset() {
        stop();
        cancelled_ = true;
        if (worker_.joinable()) worker_.join();
        audio_.reset(); ready_ = false; requested_ = pending_ = false; error_.clear();
    }
    void prepare(const bms::Chart& chart) {
        reset(); cancelled_ = false;
        try {
            startWorker(worker_, ready_, prepareThrew_, [this, copy = bms::Chart(chart)]() mutable {
                struct Apartment {
                    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
                } apartment;
                auto audio = std::make_unique<AudioEngine>();
                for (const auto& note : copy.notes)
                    if (!note.sampleId.empty()) copy.bgm.push_back({note.timeSeconds, note.sampleId});
                if (audio->prepare(copy, error_, &cancelled_, true) && !cancelled_) audio_ = std::move(audio);
            });
        } catch (...) {
            prepareThrew_ = true;
            ready_.store(true, std::memory_order_release);
        }
    }
    void stop() {
        requested_ = pending_ = false;
        outputError_.clear();
        rateCancelled_ = true;
        if (rateWorker_.joinable()) rateWorker_.join();
        rateDone_ = false;
        if (ready_.load(std::memory_order_acquire) && audio_) audio_->stop();
    }
    void select(double start, double end, double rate) {
        stop(); start_ = start; end_ = end; rate_ = rate;
        requested_ = pending_ = true; changed_ = std::chrono::steady_clock::now();
    }
    void tick(int master, int volume, uint32_t buffer) {
        if (!requested_ || !ready_.load(std::memory_order_acquire) || !audio_) return;
        audio_->setVolumes(master, volume, volume, 0);
        if (pending_ && std::chrono::steady_clock::now() - changed_ >= std::chrono::milliseconds(150)) {
            if (!rateWorker_.joinable() && !rateDone_.load(std::memory_order_acquire)) {
                rateCancelled_ = false; rateError_.clear();
                startWorker(rateWorker_, rateDone_, rateThrew_, [this, rate = rate_] {
                    rateOkay_ = audio_->preparePlaybackRate(rate, rateError_, &rateCancelled_);
                });
                return;
            }
            if (!rateDone_.load(std::memory_order_acquire)) return;
            if (rateWorker_.joinable()) rateWorker_.join();
            if (rateThrew_ || !rateOkay_) { requested_ = pending_ = false; return; }
            audio_->setBufferFrames(buffer);
            pending_ = false;
            if (!audio_->startAt(start_, outputError_, rate_)) requested_ = false;
        }
        if (!pending_ && audio_->isRunning() && audio_->positionSeconds() >= end_) stop();
    }
    bool failed() const noexcept {
        if (!ready_.load(std::memory_order_acquire)) return false;
        if (prepareThrew_ || !error_.empty() || !outputError_.empty()) return true;
        return rateDone_.load(std::memory_order_acquire) && (rateThrew_ || !rateOkay_);
    }
    bool playing() const { return ready_.load(std::memory_order_acquire) && audio_ && audio_->isRunning(); }
};
