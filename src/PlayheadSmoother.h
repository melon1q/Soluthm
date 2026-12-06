#pragma once
#include <algorithm>
#include <cmath>

namespace bms {
// Audio endpoint clocks advance in steps (often one device period, ~10 ms) and can briefly report an
// older position. Drawing straight from them makes notes move unevenly from frame to frame even at a
// steady frame rate. This follows the audio position with a steady clock whose speed is trimmed toward
// it: per-frame advance stays even, the long-run position stays on the audio clock, large jumps snap,
// and the result never goes backward. Corrections scale with elapsed time, not with how often it is
// asked, so input events that read the clock mid-frame do not change its behaviour.
class PlayheadSmoother {
public:
    static constexpr double snapSeconds = 0.05;  // farther than this from the audio clock: jump to it
    static constexpr double settleSeconds = 0.25; // time constant for closing the remaining error
    static constexpr double maxTrim = 0.02;       // clock speed may differ from nominal by at most 2%

    void reset() noexcept { valid_ = false; }

    // target: audio position in seconds for time `now` (steady clock seconds); rate: nominal speed.
    double next(double target, double now, double rate) noexcept {
        if (!valid_ || rate != rate_ || now < now_ || !std::isfinite(target)) {
            valid_ = std::isfinite(target); position_ = valid_ ? target : position_; now_ = now; rate_ = rate;
            return position_;
        }
        const double dt = now - now_;
        now_ = now;
        const double predicted = position_ + dt * rate;
        const double error = target - predicted;
        if (std::abs(error) > snapSeconds * std::max(rate, 0.1)) {
            position_ = std::max(position_, target); // a backward jump holds still rather than rewinding
            return position_;
        }
        const double limit = maxTrim * dt * rate;
        position_ = predicted + std::clamp(error * std::min(1.0, dt / settleSeconds), -limit, limit);
        return position_;
    }

private:
    bool valid_{};
    double position_{}, now_{}, rate_{1};
};
} // namespace bms
