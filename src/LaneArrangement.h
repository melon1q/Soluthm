#pragma once
// The lanes a play was given, as a list: one letter ('A' + lane) for every note, hidden key sound and mine, in the
// order the parser leaves them. ADAPTIVE RANDOM hands its result on in this form, and a replay keeps it, so the same
// arrangement comes back whatever has become of the player's plays or of the algorithm.
#include "BmsParser.h"
#include "LaneOption.h"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace bms {

struct LaneArrangement {
    std::string notes, invisible, mines;
    bool operator==(const LaneArrangement&) const = default;
    bool empty() const noexcept { return notes.empty() && invisible.empty() && mines.empty(); }
};

inline bool validLaneText(std::string_view text) noexcept {
    return std::all_of(text.begin(), text.end(), [](char c) { return c >= 'A' && c < 'A' + maxLanes; });
}

// A lane outside the list's range is no lane of any mode: it is written as it cannot be read back.
inline LaneArrangement laneArrangementOf(const Chart& chart) {
    LaneArrangement out;
    const auto list = [](const auto& items, std::string& text) {
        text.reserve(items.size());
        for (const auto& item : items) text += item.lane >= 0 && item.lane < maxLanes ? static_cast<char>('A' + item.lane) : '?';
    };
    list(chart.notes, out.notes);
    list(chart.invisible, out.invisible);
    list(chart.mines, out.mines);
    return out;
}

// Whether the list belongs to the chart: as many notes, none of which leaves the keys of its side.
inline bool laneArrangementFits(const Chart& chart, const LaneArrangement& lanes) {
    if (lanes.notes.size() != chart.notes.size() || lanes.invisible.size() != chart.invisible.size() || lanes.mines.size() != chart.mines.size() ||
        !validLaneText(lanes.notes) || !validLaneText(lanes.invisible) || !validLaneText(lanes.mines)) return false;
    std::array<int, maxLanes> group{}; // 0 for a lane that never moves, else the side whose key it is
    for (int side = 0; side < 2; ++side) for (const int lane : laneOptionKeys(chart, side)) group[static_cast<std::size_t>(lane)] = side + 1;
    const auto fits = [&group](const auto& items, const std::string& text) {
        for (std::size_t i = 0; i < items.size(); ++i) {
            const int from = items[i].lane, to = text[i] - 'A';
            if (from == to) continue;
            if (from < 0 || from >= maxLanes || !group[static_cast<std::size_t>(from)] || group[static_cast<std::size_t>(from)] != group[static_cast<std::size_t>(to)]) return false;
        }
        return true;
    };
    return fits(chart.notes, lanes.notes) && fits(chart.invisible, lanes.invisible) && fits(chart.mines, lanes.mines);
}

// Moves everything to its listed lane. False, with the chart as it was, when the list does not belong to it.
inline bool applyLaneArrangement(Chart& chart, const LaneArrangement& lanes) {
    if (!laneArrangementFits(chart, lanes)) return false;
    const auto move = [](auto& items, const std::string& text) { for (std::size_t i = 0; i < items.size(); ++i) items[i].lane = text[i] - 'A'; };
    move(chart.notes, lanes.notes);
    move(chart.invisible, lanes.invisible);
    move(chart.mines, lanes.mines);
    return true;
}

} // namespace bms
