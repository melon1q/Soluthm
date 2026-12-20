#pragma once
// Display-only tally of a one-player BATTLE: what each copy of the chart (0 = 1P lanes, 1 = 2P lanes) scored,
// for the two panels of a battle skin. The play's own score, combo and gauge are kept elsewhere.
#include "ResultScore.h"
#include <algorithm>
#include <array>

class BattleTally {
public:
    struct Side {
        ResultScore score;
        int combo{}, maxCombo{};
        // Notes fully judged; a long note counts once both halves are in.
        int judgedNotes() const {
            int notes = 0;
            for (const int count : score.judgementCounts()) notes += count;
            return notes;
        }
        bool fullCombo() const {
            const auto counts = score.judgementCounts();
            return score.noteCount() > 0 && judgedNotes() >= score.noteCount() && counts[3] + counts[4] == 0;
        }
    };
    // totalNotes is the arranged chart's: BATTLE copies the 1P side, so each side has half of them.
    void reset(int totalNotes) {
        for (auto& side : sides_) {
            side.score.reset(totalNotes / 2);
            side.combo = side.maxCombo = 0;
        }
    }
    void judge(int side, TimingJudgement judgement, int units) { at(side).score.apply(judgement, units); }
    void emptyPoor(int side, bool early) { at(side).score.addEmptyPoor(early); }
    void addCombo(int side, unsigned count) {
        auto& target = at(side);
        target.combo += static_cast<int>(count);
        target.maxCombo = std::max(target.maxCombo, target.combo);
    }
    void breakCombo(int side) { at(side).combo = 0; }
    const Side& side(int index) const { return sides_[index ? 1 : 0]; }
private:
    Side& at(int index) { return sides_[index ? 1 : 0]; }
    std::array<Side, 2> sides_{};
};
