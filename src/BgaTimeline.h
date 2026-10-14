#pragma once

#include "BmsParser.h"

#include <algorithm>

namespace bms {

// BGA time zero follows the first background-music event. Some charts place
// playable notes and BGA events before their music actually begins.
inline double bgaTimelineSeconds(const Chart& chart, double chartSeconds) noexcept {
    if (chart.bgm.empty()) return chartSeconds;
    const auto firstMusic = std::min_element(chart.bgm.begin(), chart.bgm.end(),
        [](const BgmEvent& a, const BgmEvent& b) { return a.timeSeconds < b.timeSeconds; });
    return chartSeconds - std::max(0.0, firstMusic->timeSeconds);
}

} // namespace bms
