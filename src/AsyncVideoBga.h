#pragma once
#include "VideoBga.h"
#include "BgaRaster.h"
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

// Decode and scale off the UI thread. Only the latest completed frame is kept,
// so video cannot build an unbounded queue or block the note/input loop.
class AsyncVideoBga {
public:
    struct Frame { int width{}, height{}; uint64_t generation{}; std::vector<uint32_t> pixels; };
private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    bool stopping_{};
    double desiredTime_{};
    int desiredWidth_{}, desiredHeight_{};
    uint64_t request_{}, observed_{};
    std::shared_ptr<const Frame> latest_;
public:
    ~AsyncVideoBga() { reset(); }
    void reset() {
        { std::lock_guard lock(mutex_); stopping_ = true; }
        changed_.notify_all();
        if (worker_.joinable()) worker_.join();
        std::lock_guard lock(mutex_);
        latest_.reset(); desiredTime_ = 0; desiredWidth_ = desiredHeight_ = 0; request_ = observed_ = 0;
    }
    bool open(const std::filesystem::path& path, int width = 1280, int height = 720) {
        reset();
        { std::lock_guard lock(mutex_); stopping_ = false; desiredWidth_ = width; desiredHeight_ = height; ++request_; }
        worker_ = std::thread([this, path] {
            if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
            {
                VideoBga video;
                if (video.open(path)) {
                    uint64_t consumed = 0, generation = 0;
                    int scaledWidth = 0, scaledHeight = 0;
                    for (;;) {
                        double time; int width, height;
                        {
                            std::unique_lock lock(mutex_);
                            changed_.wait(lock, [&] { return stopping_ || request_ != consumed; });
                            if (stopping_) break;
                            consumed = request_; time = desiredTime_; width = desiredWidth_; height = desiredHeight_;
                        }
                        const bool updated = video.update(time);
                        if (!video.ready() || (!updated && width == scaledWidth && height == scaledHeight)) continue;
                        auto frame = std::make_shared<Frame>(); frame->width = width; frame->height = height;
                        if (!BgaRaster::scaleVideoFrame(video.width(), video.height(), video.pixels(), width, height, frame->pixels)) continue;
                        frame->generation = ++generation;
                        { std::lock_guard lock(mutex_); if (stopping_) break; latest_ = std::move(frame); }
                        scaledWidth = width; scaledHeight = height;
                    }
                }
            }
            CoUninitialize();
        });
        return true;
    }
    void request(double time, int width, int height) {
        { std::lock_guard lock(mutex_); desiredTime_ = time; desiredWidth_ = width; desiredHeight_ = height; ++request_; }
        changed_.notify_one();
    }
    bool update(double time) {
        bool changed;
        { std::lock_guard lock(mutex_); desiredTime_ = time; ++request_;
          const uint64_t generation = latest_ ? latest_->generation : 0;
          changed = generation != observed_; observed_ = generation; }
        changed_.notify_one(); return changed;
    }
    std::shared_ptr<const Frame> frame() const { std::lock_guard lock(mutex_); return latest_; }
    bool ready() const { return static_cast<bool>(frame()); }
};
