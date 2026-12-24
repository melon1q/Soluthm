#pragma once
#include <algorithm>

namespace bms {

// The scroll rate FLOATING sizes the lane for. Spacing is inversely proportional to it, so following a
// sudden drop (BPM, #SCROLL or a STOP) at once would throw the notes on screen out past the far end of the
// lane. A rise is followed at once; a drop only as fast as leaves a note at the far end standing still,
// so no note already shown moves back or disappears.
class FloatingScrollRate {
public:
    // A faster passage shorter than this (a warp) is not worth protecting: its notes were never readable.
    static constexpr double settleSeconds = 0.2;
    static constexpr double rewindSeconds = 0.25; // going back farther than this is a restart or a seek

    void reset() noexcept { *this = FloatingScrollRate{}; }

    // rate: scroll rate now. position: scroll position now. laneRate: the rate at which one unit of position
    // spans the lane up to its far end (or cover). Returns 0 until the chart has scrolled forward once.
    double next(double rate, double seconds, double position, double laneRate) noexcept {
        if (seconds < seconds_ - rewindSeconds) reset();
        const double advance = started_ ? std::max(0.0, position - position_) : 0.0;
        started_ = true;
        seconds_ = seconds;
        position_ = position;
        if (rate <= 0) { // STOP or reverse scroll: keep the spacing, but not that of a warp
            held_ = std::min(held_, settled_);
            return held_;
        }
        if (held_ <= 0) return held_ = settled_ = rate;
        if (rate >= held_) {
            if (rate > held_ && held_ <= settled_) raisedAt_ = seconds;
            held_ = rate;
        } else {
            if (held_ > settled_) held_ = std::max(rate, settled_);
            held_ = std::max(rate, held_ - advance * laneRate);
            settled_ = held_;
        }
        if (seconds - raisedAt_ >= settleSeconds) settled_ = held_;
        return held_;
    }

private:
    bool started_{};
    double seconds_{}, position_{}, held_{}, settled_{}, raisedAt_{};
};

} // namespace bms
