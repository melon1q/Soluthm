#pragma once
#include <chrono>

// Paces GPU submissions to a share of the output rate. It is time based: paint
// attempts can far outnumber queue slots, so counting attempts would not limit anything.
// Ask only once the output queue can accept a frame.
class GpuSubmitLimiter {
public:
    using Clock = std::chrono::steady_clock;
    // baseHz: submissions per second without a limit.
    bool due(Clock::time_point now, double baseHz, int percent) {
        if (percent >= 100 || percent <= 0 || baseHz <= 0) { next_ = {}; return true; }
        const auto seconds = [](double value) {
            return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(value));
        };
        const auto period = seconds(100.0 / (baseHz * percent));
        if (next_ == Clock::time_point{} || now - next_ > period) next_ = now; // first frame or a stall: no burst
        if (now + seconds(0.25 / baseHz) < next_) return false; // tolerate timer jitter
        next_ += period;
        return true;
    }
    void reset() { next_ = {}; }
private:
    Clock::time_point next_{};
};
