#pragma once

#include <algorithm>
#include <array>
#include <chrono>

// Frame cadence of the song select screen while it animates, separate from the play FramePacer.
// The select screen is message-driven, so it only needs "is a frame due" and "how long may I sleep".
class SelectFrameClock {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr int defaultFps = 60;
    static constexpr std::array powerSavingDelays{5, 15, 30, 60, 120};
    static constexpr std::array powerSavingRates{5, 10, 15, 20, 30};
    static constexpr int defaultPowerSavingDelay = 30;
    static constexpr int defaultPowerSavingFps = 15;
    static constexpr int monitorFps = 0; // setting value: follow the monitor's refresh rate
    static constexpr bool validFps(int fps) noexcept { return fps == monitorFps || fps == 60 || fps == 120; }
    // The select FPS setting. The monitor setting runs at the default until followMonitor names the rate.
    void setFps(int fps) noexcept {
        setting_ = validFps(fps) ? fps : defaultFps;
        setRate(setting_ == monitorFps ? defaultFps : setting_);
    }
    // Applies the monitor's rate under the monitor setting; an unchanged rate keeps the frame grid.
    void followMonitor(int hz) noexcept {
        if (setting_ == monitorFps && std::clamp(hz, 30, 360) != fps_) setRate(hz);
    }
    // Any rate from 30 to 360 FPS, for screens that follow the monitor (LR2 song entry, loading, result).
    void setRate(int fps) noexcept {
        fps_ = std::clamp(fps, 30, 360);
        updatePeriod();
        next_ = {};
    }
    void setIdleFps(int fps) noexcept {
        if (idleFps_ == fps) return;
        idleFps_ = fps;
        updatePeriod();
    }
    static int idleLimit(Clock::time_point now, Clock::time_point lastActivity,
                         bool eligible, int delaySeconds, int fps) noexcept {
        return eligible && now - lastActivity >= std::chrono::seconds(delaySeconds) ? fps : 0;
    }
    bool idle() const noexcept { return idleFps_ != 0; }
    int setting() const noexcept { return setting_; } // what is saved and shown in the settings
    int fps() const noexcept { return idleFps_ ? std::min(fps_, idleFps_) : fps_; } // the effective frame rate
    Clock::duration period() const noexcept { return period_; }
    bool due(Clock::time_point now) const noexcept { return now >= next_; }
    // True while the player loop draws on this clock. A modal loop (message box, menu) stops it without a word.
    bool running(Clock::time_point now) const noexcept {
        return next_ != Clock::time_point{} && now - next_ < std::chrono::milliseconds(100);
    }
    // Schedule the next frame one period after the previous deadline; after a stall, from now.
    void advance(Clock::time_point now) noexcept {
        next_ = next_ == Clock::time_point{} || now - next_ > period_ ? now + period_ : next_ + period_;
    }
    Clock::duration remaining(Clock::time_point now) const noexcept { return std::max(next_ - now, Clock::duration::zero()); }
    // Whole milliseconds to wait for the next frame (rounded down, so a frame is never late by a tick).
    unsigned waitMilliseconds(Clock::time_point now) const noexcept {
        if (now >= next_) return 0;
        return static_cast<unsigned>(std::chrono::duration_cast<std::chrono::milliseconds>(next_ - now).count());
    }
private:
    void updatePeriod() noexcept {
        const auto period = std::chrono::nanoseconds(1'000'000'000LL / fps());
        if (period == period_) return;
        period_ = period;
        next_ = {};
    }
    int idleFps_{};
    int setting_ = defaultFps;
    int fps_ = defaultFps;
    Clock::duration period_ = std::chrono::nanoseconds(1'000'000'000LL / defaultFps);
    Clock::time_point next_{};
};
