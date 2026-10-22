#pragma once

#include "Judgement.h"
#include <algorithm>
#include <cstddef>
#include <cmath>
#include <limits>

enum class HoldResult { None, PGreat, Poor, Bad };

// Starting a note consumes its head, but its body remains active until the tail
// reaches the judgement line and its release window expires, or the player
// releases the key and the release offset can be judged.
class LongNoteHold {
public:
    void start(size_t noteIndex, double endSeconds, double startSeconds = 0) {
        noteIndex_ = noteIndex;
        endSeconds_ = endSeconds;
        active_ = true;
        nextComboTickSeconds_ = startSeconds + comboIntervalSeconds_;
    }
    bool active() const { return active_; }
    size_t noteIndex() const { return noteIndex_; }
    unsigned takeComboTicks(double timeSeconds) {
        if (!active_ || !std::isfinite(timeSeconds)) return 0;
        const double until = std::min(timeSeconds, endSeconds_);
        if (until + 1e-9 < nextComboTickSeconds_) return 0;
        const auto count = static_cast<unsigned>(std::min(
            std::floor((until - nextComboTickSeconds_) / comboIntervalSeconds_ + 1e-8) + 1,
            static_cast<double>(std::numeric_limits<unsigned>::max())));
        nextComboTickSeconds_ += count * comboIntervalSeconds_;
        return count;
    }
    HoldResult update(double timeSeconds, bool pressed, double releaseWindow = LONG_NOTE_RELEASE_WINDOW_SECONDS) {
        if (!active_) return HoldResult::None;
        if (!pressed) return release(timeSeconds, releaseWindow);
        if (timeSeconds >= endSeconds_ + releaseWindow) {
            active_ = false;
            return HoldResult::Bad;
        }
        return HoldResult::None;
    }
    HoldResult release(double timeSeconds, double releaseWindow = LONG_NOTE_RELEASE_WINDOW_SECONDS) {
        if (!active_) return HoldResult::None;
        active_ = false;
        if (timeSeconds < endSeconds_ - releaseWindow) return HoldResult::Poor;
        if (timeSeconds <= endSeconds_ + releaseWindow) return HoldResult::PGreat;
        return HoldResult::Bad;
    }
    int visibleTailY(double timeSeconds, int top, int judgeY, double pixelsPerSecond) const {
        const double y = judgeY - std::max(0.0, endSeconds_ - timeSeconds) * pixelsPerSecond;
        // Clip before integer conversion, including tails far beyond the screen.
        return static_cast<int>(std::clamp(y, static_cast<double>(top), static_cast<double>(judgeY)));
    }
private:
    bool active_{};
    size_t noteIndex_{};
    double endSeconds_{};
    static constexpr double comboIntervalSeconds_ = 0.1;
    double nextComboTickSeconds_{};
};
