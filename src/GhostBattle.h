#pragma once
// Ghost battle (DP option G-BATTLE): the best saved replay of the chart is run through the play's own
// judgement before the song starts, and what it did is kept as a timeline for the battle screen's 2P side.
#include "BattleTally.h"
#include "LongNoteHold.h"
#include <array>
#include <cstddef>
#include <limits>
#include <vector>

namespace bms {

inline constexpr std::size_t ghostLaneCount = 8; // the SP lanes of a 5KEY or 7KEY chart

// A lane of the ghost after it changed.
struct GhostLaneEvent {
    double time{};
    int lane{};
    bool pressed{};
    bool bomb{};
    LongNoteHold hold;
};
// The ghost's score and gauge from `time` on.
struct GhostState {
    double time{};
    BattleTally::Side side;
    double gauge{};
    bool hardGauge{};
    double gaugeUpAt{-1}, gaugeFullAt{-1}; // the last rise, and since when it has stood full
    int judge{-1};   // LR2 value: 5 PGREAT down to 1 POOR, 0 empty POOR, -1 none yet
    double judgeAt{-1};
    int fastSlow{};  // 1 early, 2 late
};
struct GhostLane {
    bool pressed{};
    double keyOn{-1}, keyOff{-1}, bomb{-1};
    LongNoteHold hold;
};

class GhostTimeline {
public:
    void clear() {
        events_ = {};
        states_ = {};
        judgedAt_ = {};
        droppedAt_ = {};
        rewind();
    }
    // Recording starts: the state before the first step.
    void begin(std::size_t notes, const GhostState& start) {
        clear();
        judgedAt_.assign(notes, never);
        droppedAt_.assign(notes, never);
        states_.push_back(start);
    }
    // Recording, in time order.
    void add(const GhostLaneEvent& event) { events_.push_back(event); }
    void add(const GhostState& state) { states_.push_back(state); }
    void judged(std::size_t note, double time) { if (judgedAt_[note] == never) judgedAt_[note] = time; }
    // A long note missed or let go of early: its body stays on the lane.
    void dropped(std::size_t note, double time) { if (droppedAt_[note] == never) droppedAt_[note] = time; }
    bool judgedYet(std::size_t note) const { return judgedAt_[note] != never; }

    bool empty() const { return states_.empty(); }
    // Playback: moves to the playhead. Going back (a restart) starts over.
    void seek(double playhead) {
        if (playhead < at_) rewind();
        at_ = playhead;
        for (; next_ < events_.size() && events_[next_].time <= playhead; ++next_) {
            const auto& event = events_[next_];
            auto& lane = lanes_[static_cast<std::size_t>(event.lane)];
            if (event.pressed != lane.pressed) {
                (event.pressed ? lane.keyOn : lane.keyOff) = event.time;
                (event.pressed ? lane.keyOff : lane.keyOn) = -1;
                lane.pressed = event.pressed;
            }
            if (event.bomb) lane.bomb = event.time;
            lane.hold = event.hold;
        }
        while (state_ + 1 < states_.size() && states_[state_ + 1].time <= playhead) ++state_;
    }
    const GhostLane& lane(std::size_t index) const { return lanes_[index]; }
    const GhostState& state() const { return states_[state_]; }
    // Whether the ghost's side still draws a note: not yet judged at the playhead, or a long note it dropped.
    bool noteShown(std::size_t note) const {
        return note >= judgedAt_.size() || judgedAt_[note] > at_ || droppedAt_[note] <= at_;
    }

private:
    static constexpr double never = std::numeric_limits<double>::infinity();
    void rewind() {
        at_ = -never;
        next_ = state_ = 0;
        lanes_ = {};
    }
    std::vector<GhostLaneEvent> events_;
    std::vector<GhostState> states_;
    std::vector<double> judgedAt_, droppedAt_;
    std::array<GhostLane, ghostLaneCount> lanes_{};
    std::size_t next_{}, state_{};
    double at_{-never};
};

} // namespace bms
