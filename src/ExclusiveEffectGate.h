#pragma once

#include <cstdint>

// Allows one UI effect voice at a time. The caller includes output-buffer
// latency in the reserved duration so queued audio cannot overlap audibly.
class ExclusiveEffectGate {
public:
    bool reserve(uint64_t cursor, uint64_t duration, uint64_t queuedLatency) noexcept {
        if (cursor < reservedUntil_) return false;
        reservedUntil_ = cursor + duration + queuedLatency;
        return true;
    }
    void reset() noexcept { reservedUntil_ = 0; }
    uint64_t reservedUntil() const noexcept { return reservedUntil_; }
private:
    uint64_t reservedUntil_{};
};
