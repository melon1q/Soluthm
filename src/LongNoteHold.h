#pragma once

#include "Judgement.h"
#include <algorithm>
#include <cstddef>

enum class HoldResult { None, PGreat, Poor, Bad };

// Starting a note consumes its head, but its body remains active until the tail
// reaches the judgement line and its release window expires, or the player
// releases the key and the release offset can be judged.
class LongNoteHold {
public:
    void start(size_t noteIndex, double endSeconds) {
        noteIndex_ = noteIndex;
        endSeconds_ = endSeconds;
        active_ = true;
    }
    bool active() const { return active_; }
    size_t noteIndex() const { return noteIndex_; }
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
};
