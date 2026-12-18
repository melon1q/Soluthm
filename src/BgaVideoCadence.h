#pragma once

#include <array>
#include <chrono>

namespace bms {

inline constexpr std::array bgaVideoFpsOptions{0, 30, 20, 15};

constexpr int normalizeBgaVideoFps(int fps) {
    for (const int option : bgaVideoFpsOptions)
        if (option == fps) return fps;
    return 0;
}

// Schedule work on a wall-clock grid. The actual chart timestamp still goes
// to the decoder, so the cap does not change play speed or accumulate drift.
class BgaVideoCadence {
public:
    using Clock = std::chrono::steady_clock;

    explicit BgaVideoCadence(int fps = 0) {
        fps = normalizeBgaVideoFps(fps);
        if (fps) period_ = std::chrono::nanoseconds(1'000'000'000LL / fps);
    }

    bool shouldRequest(double chartTime, Clock::time_point now, bool urgent = false) {
        if (period_ == Clock::duration::zero()) return true;
        const bool discontinuity = chartTime < previousTime_ || chartTime - previousTime_ > .25;
        previousTime_ = chartTime;
        if (urgent || discontinuity || next_ == Clock::time_point{} || now - next_ >= period_) {
            next_ = now + period_;
            return true;
        }
        if (now < next_) return false;
        next_ += period_;
        return true;
    }

private:
    Clock::duration period_{};
    Clock::time_point next_{};
    double previousTime_{};
};

} // namespace bms
