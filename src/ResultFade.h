#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

// Presentation-only clock: never changes judgement or audio time.
class ResultFade {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto outDuration = std::chrono::milliseconds(200);
    static constexpr auto inDuration = std::chrono::milliseconds(250);
    // hold: stay black after fading out, until reveal() says that the incoming screen is on it.
    void start(Clock::time_point now = Clock::now(), bool hold = false) { started_ = now; active_ = true; holding_ = hold; }
    void reset() { active_ = holding_ = false; }
    bool dark(Clock::time_point now) const { return active_ && holding_ && now - started_ >= outDuration; }
    void reveal(Clock::time_point now) {
        if (dark(now)) { started_ = now - outDuration; holding_ = false; }
    }
    bool active() const { return active_; }
    bool outgoing(Clock::time_point now) const { return active_ && now - started_ < outDuration; }
    bool finished(Clock::time_point now) const { return active_ && !holding_ && now - started_ >= outDuration + inDuration; }
    std::uint8_t alpha(Clock::time_point now) const { return static_cast<std::uint8_t>(std::lround(255 * darkness(now))); }
    double darkness(Clock::time_point now) const {
        if (!active_) return 0;
        if (dark(now)) return 1;
        const auto elapsed = now - started_;
        const double t = elapsed < outDuration ?
            std::chrono::duration<double>(elapsed).count() / std::chrono::duration<double>(outDuration).count() :
            1.0 - std::chrono::duration<double>(elapsed - outDuration).count() / std::chrono::duration<double>(inDuration).count();
        const double x = std::clamp(t, 0.0, 1.0);
        return x * x * (3 - 2 * x);
    }
private:
    Clock::time_point started_{};
    bool active_{};
    bool holding_{};
};
