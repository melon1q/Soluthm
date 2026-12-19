#pragma once

#include "BmsParser.h"
#include "PlayRecordStore.h"
#include "TargetScore.h"
#include <limits>

namespace bms::goal_folders {
enum Folder { Keys, Scratch, Hard, ExHard, RankA, RankAA, RankAAA, Max, FullCombo, Count };
inline constexpr std::array names{
    L"KEY PRACTICE", L"SCRATCH PRACTICE", L"HARD ALMOST", L"EX-HARD ALMOST",
    L"A ALMOST", L"AA ALMOST", L"AAA ALMOST", L"MAX ALMOST", L"FC ALMOST"
};
using Mask = uint16_t;
inline constexpr Mask bit(Folder folder) { return static_cast<Mask>(1u << folder); }

inline Mask matches(const ChartSummary& summary, const PlayRecord* record, bool nearHard, bool nearExHard) {
    Mask folders{};
    const int heads = summary.judgementNotes - summary.chargeTailCount;
    if (heads > 0 && summary.scratchNotes >= 0) {
        const auto scratch = 100LL * summary.scratchNotes;
        if (scratch <= 5LL * heads) folders |= bit(Keys);
        if (scratch >= 15LL * heads) folders |= bit(Scratch);
    }
    const int notes = summary.judgementNotes;
    if (!record || !record->played || notes <= 0 || (record->noteCount && *record->noteCount != notes))
        return folders;

    const auto lamp = record->bestKnownClear ? record->bestKnownClear->lamp : RecordClearLamp::Failed;
    if (nearHard && lamp < RecordClearLamp::Hard) folders |= bit(Hard);
    if (nearExHard && lamp < RecordClearLamp::ExHard) folders |= bit(ExHard);
    if (lamp < RecordClearLamp::FullCombo && record->maxCombo > 0 && record->maxCombo < static_cast<unsigned>(notes)) {
        const auto missingCombo = static_cast<unsigned>(notes) - record->maxCombo;
        const bool lowBp = record->minMissCount && *record->minMissCount >= 0 && *record->minMissCount <= std::max(2, notes / 200);
        if (missingCombo <= static_cast<unsigned>(std::max(1, notes / 50)) || lowBp) folders |= bit(FullCombo);
    }

    if (!record->bestExScore || notes > (std::numeric_limits<int>::max)() / 2) return folders;
    const int best = *record->bestExScore;
    const auto closeTo = [best, notes](TargetKind target, int percent, int window) {
        const int border = targetExScore(target, {}, notes, percent);
        const auto gap = static_cast<long long>(border) - best;
        return best > 0 && gap > 0 && 100 * gap <= 2LL * notes * window;
    };
    if (closeTo(TargetKind::Default, 100, 2)) folders |= bit(Max);
    else if (closeTo(TargetKind::RankAAA, 0, 3)) folders |= bit(RankAAA);
    else if (closeTo(TargetKind::RankAA, 0, 3)) folders |= bit(RankAA);
    else if (closeTo(TargetKind::RankA, 0, 3)) folders |= bit(RankA);
    return folders;
}
} // namespace bms::goal_folders
