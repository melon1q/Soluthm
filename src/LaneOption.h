#pragma once
// Lane options applied to a freshly loaded chart before play. The value is saved in settings, records and
// replays, so new options are only appended. 0-5 follow LR2's random option (select button 42/43,
// string 63; best-record conditions 126-131); the later ones are beatoraja's.
//  - MIRROR / RANDOM move whole lanes; S-RANDOM places every note on its own lane.
//  - H-RANDOM is S-RANDOM that also avoids the lanes the previous timing used (no jacks when it can be helped).
//  - ALL-SCR is S-RANDOM with the scratch lane in the pool: scratch notes land on keys and key notes on the scratch.
//  - R-RANDOM rotates the key lanes: every lane moves the same number of places to the right (wrapping), 1 to n-1 of them.
//  - SPIRAL rotates the key lanes a little further at every timing, by one step (1 to n-1) chosen per play. The
//    rotation stands still while a key long note is held.
//  - CROSS is fixed, with no randomness: neighbouring keys swap in pairs from both edges (7 keys: 1-2 and 6-7).
//  - RANDOM-EX is RANDOM with the scratch lane in the pool, so a whole key lane can become the scratch lane.
//  - S-RANDOM-EX is S-RANDOM with the scratch lane in the pool that also rests a lane: one used within the
//    last 40 ms is taken only when no other is free, the longest rested first.
//  - ADAPTIVE RANDOM is worked out from the player's own plays before the song starts (AdaptiveRandom.h) and kept as
//    a list of lanes (LaneArrangement.h). applyLaneOption itself does nothing for it.
// The 1P option moves the 1P side; the 2P option (LR2 button 43) moves the second side of a 10K/14K chart.
// The scratch moves only with ALL-SCR, RANDOM-EX and S-RANDOM-EX. A single-play chart has no 2P side, so the
// 2P option does nothing.
#include "BmsParser.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace bms {
enum class LaneOption : int { Off, Mirror, Random, SRandom, HRandom, AllScr, RRandom, Spiral, Cross, RandomEx, SRandomEx, Adaptive, Count };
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
    case LaneOption::Spiral: return L"SPIRAL";
    case LaneOption::Cross: return L"CROSS";
    case LaneOption::RandomEx: return L"RANDOM-EX";
    case LaneOption::SRandomEx: return L"S-RANDOM-EX";
    case LaneOption::Adaptive: return L"ADAPTIVE RANDOM";
    default: return L"OFF";
    }
}
// Back from a stored name; unknown or empty text is OFF (records from before the option existed).
inline LaneOption laneOptionFromName(const std::wstring& name) noexcept {
    for (int i = 0; i < laneOptionCount; ++i)
        if (name == laneOptionName(static_cast<LaneOption>(i))) return static_cast<LaneOption>(i);
    return LaneOption::Off;
}

// The cell of a beatoraja skin's random button (42/43). Its order is OFF, MIRROR, RANDOM, R-RANDOM, S-RANDOM,
// SPIRAL, H-RANDOM, ALL-SCR, RANDOM-EX, S-RANDOM-EX; it has none for CROSS and ADAPTIVE RANDOM, which show as RANDOM.
inline int beatorajaLaneOptionCell(LaneOption option) noexcept {
    switch (option) {
    case LaneOption::Mirror: return 1;
    case LaneOption::Random: case LaneOption::Cross: case LaneOption::Adaptive: return 2;
    case LaneOption::RRandom: return 3;
    case LaneOption::SRandom: return 4;
    case LaneOption::Spiral: return 5;
    case LaneOption::HRandom: return 6;
    case LaneOption::AllScr: return 7;
    case LaneOption::RandomEx: return 8;
    case LaneOption::SRandomEx: return 9;
    default: return 0;
    }
}

// The key lanes of one side of a chart (side 0 = 1P, 1 = 2P), left to right (Note::lane numbering).
// The 2P side exists only in 10K and 14K charts; otherwise it is empty.
inline std::vector<int> laneOptionKeys(const Chart& chart, int side = 0) {
    std::vector<int> lanes;
    if (chart.mode == ChartMode::Keyboard24) { // the wheel's two lanes never move
        if (side == 0) for (int lane = 0; lane < 24; ++lane) lanes.push_back(lane);
    } else if (const int keys = smallModeKeys(chart.mode)) {
        if (side == 0) for (int lane = 0; lane < keys; ++lane) lanes.push_back(lane);
    } else if (side == 0) {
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
// The scratch lane of that side, or -1 when it has none (PMS, 4K, 6K, 8K, 24K, the 2P side of a single-play chart).
inline int laneOptionScratch(const Chart& chart, int side = 0) {
    if (!hasScratch(chart.mode) || chart.mode == ChartMode::Unknown || chart.mode == ChartMode::Other) return -1;
    if (side == 0) return 0;
    return chart.mode == ChartMode::TenKey || chart.mode == ChartMode::FourteenKey ? 8 : -1;
}

// Lane auto play: the note lanes (bit = Note::lane) of the checked keys, which count from the left of each side
// (bit 0 = key 1), so one setting fits every mode. Keys the chart does not have are left out. 24K has more keys
// than the setting covers and takes none.
inline std::uint32_t autoPlayKeyLanes(const Chart& chart, int keys1P, int keys2P) {
    std::uint32_t mask = 0;
    if (chart.mode == ChartMode::Keyboard24) return mask;
    for (int side = 0; side < 2; ++side) {
        const auto lanes = laneOptionKeys(chart, side);
        for (size_t key = 0; key < lanes.size(); ++key)
            if ((side ? keys2P : keys1P) >> key & 1) mask |= 1u << lanes[key];
    }
    return mask;
}

// Which original key sits on each key of a side (BMZ numbers 450-459 / 460-469): entry i is the key at position
// i from the left, counted from 1, with the scratch lane after the last key. target is what applyLaneOption
// returned for that side. All zero without a fixed arrangement (S-RANDOM, SPIRAL and the like) or without that side.
inline std::array<int, 10> laneArrangement(const Chart& chart, int side, LaneOption option, const std::vector<int>& target) {
    std::array<int, 10> out{};
    auto lanes = laneOptionKeys(chart, side);
    if (lanes.empty()) return out;
    const auto pool = [&] {
        auto moved = lanes;
        if (option == LaneOption::RandomEx) if (const int scratch = laneOptionScratch(chart, side); scratch >= 0) moved.insert(moved.begin(), scratch);
        return moved;
    }();
    if (option != LaneOption::Off && target.size() != pool.size()) return out;
    if (const int scratch = laneOptionScratch(chart, side); scratch >= 0) lanes.push_back(scratch);
    const auto position = [&](int lane) { return static_cast<size_t>(std::find(lanes.begin(), lanes.end(), lane) - lanes.begin()); };
    for (size_t i = 0; i < lanes.size() && i < out.size(); ++i) out[i] = static_cast<int>(i) + 1;
    if (option != LaneOption::Off)
        for (size_t i = 0; i < pool.size(); ++i)
            if (const auto to = position(target[i]); to < out.size()) out[to] = static_cast<int>(position(pool[i])) + 1;
    return out;
}

// Moves one side's notes (with their hidden key sounds and mines). For the whole-lane options (MIRROR, RANDOM,
// R-RANDOM, CROSS, RANDOM-EX) returns the lane each original lane went to, in the order of laneOptionKeys, with the
// scratch first for RANDOM-EX; empty for the other options. S-RANDOM, H-RANDOM, ALL-SCR and S-RANDOM-EX pick a lane
// per note, never one a long note is still holding or one another note already uses at the same moment; a note with
// no such lane keeps its own.
// The 2P side draws from its own random stream, so the same seed gives the two sides different results.
inline std::vector<int> applyLaneOption(Chart& chart, LaneOption option, uint64_t seed, int side = 0, const std::wstring& arrangement = {}, bool correctSRandom = true) {
    const auto keys = laneOptionKeys(chart, side);
    if (option == LaneOption::Off || option == LaneOption::Adaptive || keys.size() < 2) return {};
    // The lanes notes may land on: the keys, plus the scratch for ALL-SCR and the two EX options.
    std::vector<int> pool = keys;
    if (option == LaneOption::AllScr || option == LaneOption::RandomEx || option == LaneOption::SRandomEx) {
        if (const int scratch = laneOptionScratch(chart, side); scratch >= 0) pool.insert(pool.begin(), scratch);
    }
    const auto isPool = [&](int lane) { return std::find(pool.begin(), pool.end(), lane) != pool.end(); };
    std::mt19937_64 random(side == 0 ? seed : seed ^ 0x9E3779B97F4A7C15ull);
    constexpr double sameMoment = 1e-6;
    if (option == LaneOption::Mirror || option == LaneOption::Random || option == LaneOption::RRandom ||
        option == LaneOption::Cross || option == LaneOption::RandomEx) {
        std::vector<int> target = pool; // the keys, except for RANDOM-EX
        if (option == LaneOption::Mirror) std::reverse(target.begin(), target.end());
        else if (option == LaneOption::RRandom) // the n-1 non-trivial rotations, evenly
            std::rotate(target.begin(), target.begin() + std::uniform_int_distribution<size_t>(1, target.size() - 1)(random), target.end());
        else if (option == LaneOption::Cross) {
            const size_t count = target.size();
            for (size_t i = 0; i + 1 < count / 2; i += 2) {
                std::swap(target[i], target[i + 1]);
                std::swap(target[count - 1 - i], target[count - 2 - i]);
            }
        } else if(option==LaneOption::Random&&arrangement.size()==7&&pool.size()==7){
            for(size_t i=0;i<7;++i)target[i]=arrangement[i]-L'0';
        } else std::shuffle(target.begin(), target.end(), random);
        const auto map = [&](int& lane) {
            const auto at = std::find(pool.begin(), pool.end(), lane);
            if (at != pool.end()) lane = target[static_cast<size_t>(at - pool.begin())];
        };
        for (auto& note : chart.notes) map(note.lane);
        for (auto& hidden : chart.invisible) map(hidden.lane);
        for (auto& mine : chart.mines) map(mine.lane);
        return target;
    }
    if (option == LaneOption::Spiral) {
        // Every timing that has anything playable (either side, the scratch and long note ends included) turns
        // the keys one step further, unless a key long note started earlier is still held or ends right then.
        std::vector<double> times;
        std::vector<std::pair<double, double>> keyHolds;
        for (const auto& note : chart.notes) {
            times.push_back(note.timeSeconds);
            if (!note.longNote()) continue;
            times.push_back(note.timeSeconds + note.lengthSeconds);
            if (isPool(note.lane)) keyHolds.push_back({note.timeSeconds, note.timeSeconds + note.lengthSeconds});
        }
        for (const auto& hidden : chart.invisible) times.push_back(hidden.timeSeconds);
        for (const auto& mine : chart.mines) times.push_back(mine.timeSeconds);
        std::sort(times.begin(), times.end());
        times.erase(std::unique(times.begin(), times.end(), [](double a, double b) { return b - a <= sameMoment; }), times.end());
        std::sort(keyHolds.begin(), keyHolds.end());

        const size_t count = keys.size();
        const size_t step = std::uniform_int_distribution<size_t>(1, count - 1)(random);
        std::vector<size_t> turns;
        turns.reserve(times.size());
        size_t turn = 0, nextHold = 0;
        double heldUntil = -1e300;
        for (const double time : times) {
            while (nextHold < keyHolds.size() && keyHolds[nextHold].first < time - sameMoment)
                heldUntil = std::max(heldUntil, keyHolds[nextHold++].second);
            if (heldUntil < time - sameMoment) turn = (turn + step) % count;
            turns.push_back(turn);
        }
        const auto map = [&](int& lane, double time) {
            const auto at = std::find(keys.begin(), keys.end(), lane);
            if (at == keys.end()) return;
            const auto when = std::lower_bound(times.begin(), times.end(), time - sameMoment);
            if (when == times.end()) return;
            lane = keys[(static_cast<size_t>(at - keys.begin()) + turns[static_cast<size_t>(when - times.begin())]) % count];
        };
        for (auto& note : chart.notes) map(note.lane, note.timeSeconds);
        for (auto& hidden : chart.invisible) map(hidden.lane, hidden.timeSeconds);
        for (auto& mine : chart.mines) map(mine.lane, mine.timeSeconds);
        return {};
    }
    // S-RANDOM, H-RANDOM, ALL-SCR, S-RANDOM-EX. Notes are in time order; a lane is busy until its long note's end,
    // and taken for the instant a note lands on it. H-RANDOM also steers clear of the previous timing's lanes;
    // S-RANDOM and S-RANDOM-EX of lanes whose last note (or long note end) is not yet 40 ms old.
    constexpr double restSeconds = 0.040;
    const bool avoidJacks = option == LaneOption::HRandom;
    const bool restLanes = option == LaneOption::SRandomEx || (correctSRandom && option == LaneOption::SRandom);
    std::vector<double> busyUntil(maxLanes, -1e300), takenAt(maxLanes, -1e300), lastUsed(maxLanes, -1e300);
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
        if (restLanes) {
            std::vector<int> rested;
            for (const int lane : free)
                if (time - lastUsed[static_cast<size_t>(lane)] > restSeconds + sameMoment) rested.push_back(lane);
            if (rested.empty()) { // none has rested long enough: the longest rested
                double oldest = 1e300;
                for (const int lane : free) oldest = std::min(oldest, lastUsed[static_cast<size_t>(lane)]);
                for (const int lane : free)
                    if (lastUsed[static_cast<size_t>(lane)] <= oldest + sameMoment) rested.push_back(lane);
            }
            free = std::move(rested);
        }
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
        lastUsed[static_cast<size_t>(note.lane)] = note.timeSeconds + (note.longNote() ? note.lengthSeconds : 0.0);
        if (note.longNote()) busyUntil[static_cast<size_t>(note.lane)] = note.timeSeconds + note.lengthSeconds;
    }
    // Hidden key sounds and mines take a lane no long note holds then; they may share a note's moment.
    std::vector<std::pair<double, double>> holds[maxLanes];
    for (const auto& note : chart.notes)
        if (note.longNote() && note.lane >= 0 && note.lane < maxLanes) holds[note.lane].push_back({note.timeSeconds, note.timeSeconds + note.lengthSeconds});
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

// DP options, as beatoraja's double option (select event 54). Saved in settings and replays: append only.
//  - FLIP swaps the two sides of a 10K/14K chart, scratches included.
//  - BATTLE makes a 5K/7K chart 10K/14K by copying the 1P side to 2P as it is (not mirrored); both copies sound.
//  - L-ASSIST is BATTLE with the scratch notes played as BGM, so neither side has a scratch to turn
//    (beatoraja's "BATTLE AS").
// BATTLE and L-ASSIST are assists: such a play is not a record. The lane options come after, on the arranged chart.
enum class DpOption : int { Off, Flip, Battle, LAssist, Ghost, Count };
inline constexpr int dpOptionCount = static_cast<int>(DpOption::Count);

inline DpOption dpOptionFromInt(int value) noexcept {
    return value >= 0 && value < dpOptionCount ? static_cast<DpOption>(value) : DpOption::Off;
}
inline const wchar_t* dpOptionName(DpOption option) noexcept {
    switch (option) {
    case DpOption::Flip: return L"FLIP";
    case DpOption::Battle: return L"BATTLE";
    case DpOption::LAssist: return L"L-ASSIST";
    case DpOption::Ghost: return L"G-BATTLE"; // leaves the chart alone; the host faces a saved replay
    default: return L"OFF";
    }
}
inline bool dpOptionBattle(DpOption option) noexcept { return option == DpOption::Battle || option == DpOption::LAssist; }
// What the option does on a chart of this mode: OFF where it has nothing to do.
inline DpOption effectiveDpOption(DpOption option, ChartMode mode) noexcept {
    if (option == DpOption::Flip) return mode == ChartMode::TenKey || mode == ChartMode::FourteenKey ? option : DpOption::Off;
    if (dpOptionBattle(option)) return mode == ChartMode::FiveKey || mode == ChartMode::SevenKey ? option : DpOption::Off;
    return DpOption::Off;
}
// The key mode a chart of this mode is played in under the option.
inline ChartMode dpPlayMode(ChartMode mode, DpOption option) noexcept {
    if (!dpOptionBattle(effectiveDpOption(option, mode))) return mode;
    return mode == ChartMode::FiveKey ? ChartMode::TenKey : ChartMode::FourteenKey;
}

// Arranges a freshly parsed chart, before its sounds are prepared (L-ASSIST adds BGM). Returns what was applied
// and leaves it in Chart::dpOption.
inline DpOption applyDpOption(Chart& chart, DpOption option) {
    const auto applied = effectiveDpOption(option, chart.mode);
    chart.dpOption = static_cast<int>(applied);
    if (applied == DpOption::Flip) {
        const auto swapSide = [](int& lane) { if (lane >= 0 && lane < 16) lane ^= 8; };
        for (auto& note : chart.notes) swapSide(note.lane);
        for (auto& hidden : chart.invisible) swapSide(hidden.lane);
        for (auto& mine : chart.mines) swapSide(mine.lane);
    } else if (dpOptionBattle(applied)) {
        const auto earlier = [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; };
        chart.mode = dpPlayMode(chart.mode, applied);
        if (applied == DpOption::LAssist) {
            // Before the copy, so each scratch sound is queued once. A long note's end sound goes along.
            std::erase_if(chart.notes, [&chart](const Note& note) {
                if (note.lane != 0) return false;
                if (!note.sampleId.empty()) chart.bgm.push_back({note.timeSeconds, note.sampleId});
                if (note.longNote() && !note.endSampleId.empty())
                    chart.bgm.push_back({note.timeSeconds + note.lengthSeconds, note.endSampleId});
                return true;
            });
            std::erase_if(chart.mines, [](const MineNote& mine) { return mine.lane == 0; });
            std::stable_sort(chart.bgm.begin(), chart.bgm.end(), earlier);
        }
        const auto copySide = [&earlier](auto& list) {
            const size_t count = list.size();
            list.reserve(count * 2);
            for (size_t i = 0; i < count; ++i) {
                if (list[i].lane < 0 || list[i].lane >= 8) continue;
                auto copy = list[i];
                copy.lane += 8;
                list.push_back(std::move(copy));
            }
            std::stable_sort(list.begin(), list.end(), earlier);
        };
        copySide(chart.notes);
        copySide(chart.invisible);
        copySide(chart.mines);
    }
    return applied;
}
} // namespace bms
