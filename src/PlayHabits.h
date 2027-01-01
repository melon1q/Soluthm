#pragma once
// What one play says about the hands that played it, beyond the patterns of PatternAnalysis.h: accuracy and timing by
// lane, by the time between rows, by the direction of a stair, while one hand does most of the work, and for keys
// beside the scratch. Counting only. SkillProfile.h keeps it with the play, AdaptiveRandom.h reads it.
#include "BmsParser.h"
#include "LaneOption.h"
#include "PlayAnalysis.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bms::skill {

enum class Hand { Left, Right, Both }; // Both: the middle key, which either thumb may take

// The hand a key belongs to, by its place among the keys of its side. In doubles play a side has one hand.
inline Hand handOfKey(ChartMode mode, int key, int keys) {
    if (mode == ChartMode::TenKey || mode == ChartMode::FourteenKey) return Hand::Both;
    if (keys % 2 && key == keys / 2) return Hand::Both;
    return key < keys / 2 ? Hand::Left : Hand::Right;
}

// Doubles only, so that a packed play has no padding.
struct Tally {
    double notes{}, credit{};
    void add(double got) { ++notes; credit += got; }
    double rate() const { return notes > 0 ? credit / notes : 0; }
};
struct LaneTiming { double notes{}, sumMs{}, squaresMs{}; };

inline constexpr std::array<double, 4> gapLimits{0.070, 0.100, 0.140, 0.200}; // seconds since the previous row
inline constexpr std::size_t gapCount = gapLimits.size() + 1;
inline std::size_t gapOf(double seconds) {
    return static_cast<std::size_t>(std::upper_bound(gapLimits.begin(), gapLimits.end(), seconds) - gapLimits.begin());
}

struct Habits {
    std::array<Tally, maxLanes> lanes{};
    std::array<LaneTiming, maxLanes> timing{};
    std::array<Tally, gapCount> gaps{};
    Tally rising{}, falling{}; // stairs to the right and to the left
    Tally oneHand{};           // notes of a hand that has most of the last half second
    Tally besideScratch{};     // keys within scratchNear of a scratch note
};

inline constexpr double scratchNear = 0.100, stairSlowest = 0.300, oneHandWindow = 0.5;
inline constexpr int oneHandNotes = 5; // in the window, and at least three times what the other hand has

// credit: 0 to 1 for every note of the chart (PlayAnalysis::credit).
inline Habits habitsOf(const Chart& chart, const std::vector<float>& credit, const PlayAnalysis& analysis) {
    Habits out;
    for (std::size_t lane = 0; lane < out.timing.size(); ++lane) {
        const auto& from = analysis.lanes()[lane];
        out.timing[lane] = {static_cast<double>(from.timed), from.sumMs, from.squaresMs};
    }
    if (credit.size() != chart.notes.size()) return out;
    for (int side = 0; side < 2; ++side) {
        const auto keys = laneOptionKeys(chart, side);
        const int scratch = laneOptionScratch(chart, side), count = static_cast<int>(keys.size());
        if (keys.empty()) continue;
        struct Hit { double time; int key; double got; };
        std::vector<Hit> hits;
        std::vector<double> scratches;
        for (std::size_t i = 0; i < chart.notes.size(); ++i) {
            const auto& note = chart.notes[i];
            if (note.lane < 0 || note.lane >= maxLanes || !std::isfinite(note.timeSeconds)) continue;
            const auto at = std::find(keys.begin(), keys.end(), note.lane);
            if (at == keys.end() && note.lane != scratch) continue;
            out.lanes[static_cast<std::size_t>(note.lane)].add(credit[i]);
            if (at == keys.end()) scratches.push_back(note.timeSeconds);
            else hits.push_back({note.timeSeconds, static_cast<int>(at - keys.begin()), credit[i]});
        }
        const auto earlier = [](const Hit& a, const Hit& b) { return a.time < b.time; };
        std::stable_sort(hits.begin(), hits.end(), earlier);
        std::sort(scratches.begin(), scratches.end());
        std::uint32_t before = 0, last = 0; // the keys of the two rows before this one
        double beforeTime = -1e300, lastTime = -1e300;
        std::size_t window = 0;
        std::array<int, 2> load{};
        const auto handAt = [&](const Hit& hit) { return handOfKey(chart.mode, hit.key, count); };
        for (std::size_t i = 0; i < hits.size();) {
            std::size_t end = i;
            std::uint32_t row = 0;
            const double time = hits[i].time;
            for (; end < hits.size() && hits[end].time - time <= 1e-3; ++end) {
                row |= 1u << hits[end].key;
                if (const auto hand = handAt(hits[end]); hand != Hand::Both) ++load[static_cast<std::size_t>(hand)];
            }
            for (; hits[window].time < time - oneHandWindow; ++window)
                if (const auto hand = handAt(hits[window]); hand != Hand::Both) --load[static_cast<std::size_t>(hand)];
            for (; i < end; ++i) {
                const auto& hit = hits[i];
                if (lastTime > -1e299) out.gaps[gapOf(time - lastTime)].add(hit.got);
                if (time - lastTime <= stairSlowest && lastTime - beforeTime <= stairSlowest) {
                    if (hit.key >= 2 && last >> (hit.key - 1) & 1 && before >> (hit.key - 2) & 1) out.rising.add(hit.got);
                    if (last >> (hit.key + 1) & 1 && before >> (hit.key + 2) & 1) out.falling.add(hit.got);
                }
                if (const auto hand = handAt(hit); hand != Hand::Both) {
                    const int mine = load[static_cast<std::size_t>(hand)], other = load[1 - static_cast<std::size_t>(hand)];
                    if (mine >= oneHandNotes && mine >= other * 3) out.oneHand.add(hit.got);
                }
                const auto beside = std::lower_bound(scratches.begin(), scratches.end(), time - scratchNear);
                if (beside != scratches.end() && *beside <= time + scratchNear) out.besideScratch.add(hit.got);
            }
            before = last; beforeTime = lastTime;
            last = row; lastTime = time;
        }
    }
    return out;
}

template <class Value, class Do> void visitHabits(Value& habits, Do&& field) {
    field(habits.lanes); field(habits.timing); field(habits.gaps); field(habits.rising); field(habits.falling);
    field(habits.oneHand); field(habits.besideScratch);
}
inline bool possible(const Habits& habits) {
    bool good = true;
    const auto tally = [&good](const Tally& one) {
        good = good && std::isfinite(one.notes) && one.notes >= 0 && std::isfinite(one.credit) && one.credit >= 0 && one.credit <= one.notes * 1.001;
    };
    for (const auto& one : habits.lanes) tally(one);
    for (const auto& one : habits.gaps) tally(one);
    tally(habits.rising); tally(habits.falling); tally(habits.oneHand); tally(habits.besideScratch);
    for (const auto& one : habits.timing)
        good = good && std::isfinite(one.notes) && one.notes >= 0 && std::isfinite(one.sumMs) && std::isfinite(one.squaresMs) && one.squaresMs >= 0;
    return good;
}

} // namespace bms::skill
