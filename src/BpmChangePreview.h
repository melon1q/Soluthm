#pragma once
#include <cstddef>
#include <cstdint>

namespace bms {
// BMZ "BPM CHANGE PREVIEW": the next tempo change that lies within a lead time of the playhead.
struct BpmChangePreview {
    bool active{};
    double from{}, to{};       // the current tempo and the tempo after the change
    double changeSeconds{};    // chart time of the change
    std::size_t index = SIZE_MAX; // tempo event of the change (identifies it; SIZE_MAX when none)
};

// Follows the playhead over a chart's time-sorted tempo events. Each update only moves forward over the
// events the playhead passed; the next real change is searched again only when one was passed, so a frame
// does no allocation and, normally, no search. A playhead that goes back (practice restart) starts over.
class BpmChangeCursor {
public:
    void reset() noexcept { next_ = 0; change_ = SIZE_MAX; }
    // tempos: indexable events with timeSeconds and bpm, sorted by time (the Chart's `tempos`).
    template <class Tempos>
    BpmChangePreview update(const Tempos& tempos, double initialBpm, double playhead, double leadSeconds) noexcept {
        const std::size_t count = tempos.size();
        if (next_ > count || (next_ > 0 && playhead < tempos[next_ - 1].timeSeconds)) reset();
        bool moved = change_ == SIZE_MAX;
        while (next_ < count && tempos[next_].timeSeconds <= playhead) { ++next_; moved = true; }
        const double current = next_ > 0 ? tempos[next_ - 1].bpm : initialBpm;
        if (moved) {
            // The next time whose last event (several may share one time) differs from the current tempo.
            change_ = count;
            for (std::size_t first = next_; first < count;) {
                std::size_t last = first;
                while (last + 1 < count && tempos[last + 1].timeSeconds == tempos[first].timeSeconds) ++last;
                if (tempos[last].bpm != current) { change_ = last; break; }
                first = last + 1;
            }
        }
        BpmChangePreview preview;
        preview.from = current;
        if (change_ < count && tempos[change_].timeSeconds - playhead <= leadSeconds) {
            preview.active = true;
            preview.to = tempos[change_].bpm;
            preview.changeSeconds = tempos[change_].timeSeconds;
            preview.index = change_;
        } else preview.to = current;
        return preview;
    }
private:
    std::size_t next_{};            // first event after the playhead
    std::size_t change_ = SIZE_MAX; // next differing event (count when none, SIZE_MAX = search again)
};
}
