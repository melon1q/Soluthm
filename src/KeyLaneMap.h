#pragma once
#include "BmsParser.h"
#include "KeyProfiles.h"

namespace bms {

// Index into KeyProfiles for a chart mode (5K, 7K, PMS 9K, 10K, 14K).
inline int keyProfileIndex(ChartMode mode) {
    switch (mode) {
    case ChartMode::FiveKey: return 0;
    case ChartMode::PopnNine: return 2;
    case ChartMode::TenKey: return 3;
    case ChartMode::FourteenKey: return 4;
    default: return 1;
    }
}

// Profile slot of a chart lane, or -1 if the lane has no key in this mode.
// 10K profile slots are 6 + 6; the parser places the second player at lanes 8-13.
inline int keyProfileSlot(ChartMode mode, int lane) {
    const int profile = keyProfileIndex(mode);
    int slot = lane;
    if (profile == 3) {
        if (lane >= 8 && lane < 14) slot = lane - 2;
        else if (lane >= 6) return -1;
    }
    if (slot < 0 || slot >= KeyProfiles::counts[profile]) return -1;
    return slot;
}

inline UINT laneKeyFor(const KeyProfiles& profiles, ChartMode mode, int lane) {
    const int slot = keyProfileSlot(mode, lane);
    return slot < 0 ? 0 : profiles.keys[keyProfileIndex(mode)][slot];
}

}  // namespace bms
