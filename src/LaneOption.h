#pragma once
// Lane options applied to a freshly loaded chart before play: OFF, MIRROR, RANDOM, S-RANDOM, H-RANDOM,
// ALL-SCR and R-RANDOM. The first six follow LR2's random option (select button 42/43, string 63;
// best-record conditions 126-131), so a stored value 0-5 is also the LR2 button cell; R-RANDOM (6) is
// beatoraja's and is appended, because the value is saved in settings, records and replays.
//  - MIRROR / RANDOM move whole lanes; S-RANDOM places every note on its own lane.
//  - H-RANDOM is S-RANDOM that also avoids the lanes the previous timing used (no jacks when it can be helped).
//  - ALL-SCR is S-RANDOM with the scratch lane in the pool: scratch notes land on keys and key notes on the scratch.
//  - R-RANDOM rotates the key lanes: every lane moves the same number of places to the right (wrapping), 1 to n-1 of them.
// The 1P option moves the 1P side; the 2P option (LR2 button 43) moves the second side of a 10K/14K chart.
// Without ALL-SCR the scratch never moves. A single-play chart has no 2P side, so the 2P option does nothing.
#include "BmsParser.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace bms {
enum class LaneOption : int { Off, Mirror, Random, SRandom, HRandom, AllScr, RRandom, Count };
inline constexpr int laneOptionCount = static_cast<int>(LaneOption::Count);

inline LaneOption laneOptionFromInt(int value) noexcept {
    return value >= 0 && value < laneOptionCount ? static_cast<LaneOption>(value) : LaneOption::Off;
}
inline const wchar_t* laneOptionName(LaneOption option) noexcept {
    switch (option) {
    case LaneOption::Mirror: return L"MIRROR";
    case LaneOption::Random: return L"RANDOM";
    case LaneOption::SRandom: return L"S-RANDOM";
    case LaneOption::HRandom: return L"H-RANDOM";
    case LaneOption::AllScr: return L"ALL-SCR";
    case LaneOption::RRandom: return L"R-RANDOM";
    default: return L"OFF";
    }
}
// Back from a stored name; unknown or empty text is OFF (records from before the option existed).
inline LaneOption laneOptionFromName(const std::wstring& name) noexcept {
    for (int i = 0; i < laneOptionCount; ++i)
        if (name == laneOptionName(static_cast<LaneOption>(i))) return static_cast<LaneOption>(i);
    return LaneOption::Off;
}

// The key lanes of one side of a chart (side 0 = 1P, 1 = 2P), left to right (Note::lane numbering).
// The 2P side exists only in 10K and 14K charts; otherwise it is empty.
inline std::vector<int> laneOptionKeys(const Chart& chart, int side = 0) {
    std::vector<int> lanes;
    if (side == 0) {
        const int first = chart.mode == ChartMode::PopnNine ? 0 : 1;
        const int last = chart.mode == ChartMode::PopnNine ? 8 :
            chart.mode == ChartMode::FiveKey || chart.mode == ChartMode::TenKey ? 5 : 7;
        for (int lane = first; lane <= last; ++lane) lanes.push_back(lane);
    } else if (chart.mode == ChartMode::TenKey || chart.mode == ChartMode::FourteenKey) {
        const int last = chart.mode == ChartMode::TenKey ? 13 : 15;
        for (int lane = 9; lane <= last; ++lane) lanes.push_back(lane);
    }
    return lanes;
}
// The scratch lane of that side, or -1 when it has none (PMS, the 2P side of a single-play chart).
inline int laneOptionScratch(const Chart& chart, int side = 0) {
    if (chart.mode == ChartMode::PopnNine || chart.mode == ChartMode::Unknown || chart.mode == ChartMode::Other) return -1;
    if (side == 0) return 0;
    return chart.mode == ChartMode::TenKey || chart.mode == ChartMode::FourteenKey ? 8 : -1;
}

// Moves one side's key notes (with their hidden key sounds and mines) and returns, for MIRROR and
// RANDOM and R-RANDOM, the lane each original key lane went to (index = position in laneOptionKeys); empty for the
// other options. S-RANDOM, H-RANDOM and ALL-SCR pick a lane per note, never one a long note is still
// holding or one another note already uses at the same moment; a note with no such lane keeps its own.
// The 2P side draws from its own random stream, so the same seed gives the two sides different results.
inline std::vector<int> applyLaneOption(Chart& chart, LaneOption option, uint64_t seed, int side = 0) {
    const auto keys = laneOptionKeys(chart, side);
    if (option == LaneOption::Off || keys.size() < 2) return {};
    // The lanes notes may land on: the keys, plus the scratch for ALL-SCR.
    std::vector<int> pool = keys;
    if (option == LaneOption::AllScr) {
        if (const int scratch = laneOptionScratch(chart, side); scratch >= 0) pool.insert(pool.begin(), scratch);
    }
    const auto isPool = [&](int lane) { return std::find(pool.begin(), pool.end(), lane) != pool.end(); };
    std::mt19937_64 random(side == 0 ? seed : seed ^ 0x9E3779B97F4A7C15ull);
    if (option == LaneOption::Mirror || option == LaneOption::Random || option == LaneOption::RRandom) {
        std::vector<int> target = keys;
        if (option == LaneOption::Mirror) std::reverse(target.begin(), target.end());
        else if (option == LaneOption::RRandom) // the n-1 non-trivial rotations, evenly
            std::rotate(target.begin(), target.begin() + std::uniform_int_distribution<size_t>(1, target.size() - 1)(random), target.end());
        else std::shuffle(target.begin(), target.end(), random);
        const auto map = [&](int& lane) {
            const auto at = std::find(keys.begin(), keys.end(), lane);
            if (at != keys.end()) lane = target[static_cast<size_t>(at - keys.begin())];
        };
        for (auto& note : chart.notes) map(note.lane);
        for (auto& hidden : chart.invisible) map(hidden.lane);
        for (auto& mine : chart.mines) map(mine.lane);
        return target;
    }
    // S-RANDOM, H-RANDOM, ALL-SCR. Notes are in time order; a lane is busy until its long note's end, and
    // taken for the instant a note lands on it. H-RANDOM also steers clear of the previous timing's lanes.
    constexpr double sameMoment = 1e-6;
    const bool avoidJacks = option == LaneOption::HRandom;
    std::vector<double> busyUntil(16, -1e300), takenAt(16, -1e300);
    double currentTime = -1e300;
    std::vector<int> currentLanes, previousLanes;
    const auto pick = [&](double time, bool avoidPrevious) -> int {
        std::vector<int> free;
        for (const int lane : pool)
            if (busyUntil[static_cast<size_t>(lane)] < time - sameMoment &&
                std::abs(takenAt[static_cast<size_t>(lane)] - time) > sameMoment &&
                (!avoidPrevious || std::find(previousLanes.begin(), previousLanes.end(), lane) == previousLanes.end()))
                free.push_back(lane);
        if (free.empty()) return -1;
        return free[std::uniform_int_distribution<size_t>(0, free.size() - 1)(random)];
    };
    for (auto& note : chart.notes) {
        if (!isPool(note.lane)) continue;
        if (std::abs(note.timeSeconds - currentTime) > sameMoment) {
            previousLanes = std::move(currentLanes);
            currentLanes.clear();
            currentTime = note.timeSeconds;
        }
        int lane = avoidJacks ? pick(note.timeSeconds, true) : -1;
        if (lane < 0) lane = pick(note.timeSeconds, false);
        if (lane >= 0) note.lane = lane;
        currentLanes.push_back(note.lane);
        takenAt[static_cast<size_t>(note.lane)] = note.timeSeconds;
        if (note.longNote()) busyUntil[static_cast<size_t>(note.lane)] = note.timeSeconds + note.lengthSeconds;
    }
    // Hidden key sounds and mines take a lane no long note holds then; they may share a note's moment.
    std::vector<std::pair<double, double>> holds[16];
    for (const auto& note : chart.notes)
        if (note.longNote() && note.lane >= 0 && note.lane < 16) holds[note.lane].push_back({note.timeSeconds, note.timeSeconds + note.lengthSeconds});
    const auto held = [&](int lane, double time) {
        for (const auto& [start, end] : holds[lane]) if (time >= start - sameMoment && time <= end + sameMoment) return true;
        return false;
    };
    const auto pickFree = [&](double time, int fallback) {
        std::vector<int> free;
        for (const int lane : pool) if (!held(lane, time)) free.push_back(lane);
        return free.empty() ? fallback : free[std::uniform_int_distribution<size_t>(0, free.size() - 1)(random)];
    };
    for (auto& hidden : chart.invisible) if (isPool(hidden.lane)) hidden.lane = pickFree(hidden.timeSeconds, hidden.lane);
    for (auto& mine : chart.mines) if (isPool(mine.lane)) mine.lane = pickFree(mine.timeSeconds, mine.lane);
    return {};
}
} // namespace bms
