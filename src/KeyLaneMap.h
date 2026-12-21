#pragma once
#include "BmsParser.h"
#include "KeyProfiles.h"

namespace bms {

// Index into KeyProfiles for a chart mode (5K, 7K, PMS 9K, 10K, 14K, 24K, 4K, 6K, 8K).
inline int keyProfileIndex(ChartMode mode) {
    switch (mode) {
    case ChartMode::FiveKey: return 0;
    case ChartMode::PopnNine: return 2;
    case ChartMode::TenKey: return 3;
    case ChartMode::FourteenKey: return 4;
    case ChartMode::Keyboard24: return 5;
    case ChartMode::FourKey: return 6;
    case ChartMode::SixKey: return 7;
    case ChartMode::EightKey: return 8;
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

// The second key of a scratch lane, or 0.
inline UINT scratchBKeyFor(const KeyProfiles& profiles, ChartMode mode, int lane) {
    const int profile = keyProfileIndex(mode), slot = keyProfileSlot(mode, lane);
    for (int side = 0; side < 2; ++side)
        if (slot >= 0 && slot == KeyProfiles::scratchSlot(profile, side)) return profiles.scratchB[profile][side];
    return 0;
}

// The key a message stands for, as bindings store it: Shift, Ctrl and Alt by side, and the scan code's key
// while a Korean IME reports VK_PROCESSKEY (its right Ctrl arrives as VK_HANJA).
inline UINT physicalKey(WPARAM key, LPARAM detail) {
    UINT scan = static_cast<UINT>((detail >> 16) & 0xff);
    if (detail & (1LL << 24)) scan |= 0xe000;
    if (key == VK_HANJA && scan == 0xe01d) return VK_RCONTROL;
    if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || key == VK_PROCESSKEY) {
        const UINT mapped = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX);
        if (mapped != 0) return mapped;
    }
    return static_cast<UINT>(key);
}

// Key binding capture/listing follows the on-screen left-to-right order (DP: SC 1-7 | 1-7 SC), while
// KeyProfiles keeps slots in lane order. Returns the profile slot captured at position `index`.
inline int keyProfileCaptureSlot(int profile, int index) {
    if (profile == 4) return index < 8 ? index : index < 15 ? index + 1 : 8;    // 14K
    if (profile == 3) return index < 6 ? index : index < 11 ? index + 1 : 6;    // 10K
    return index;
}
// Short Korean label of a profile slot for capture prompts, e.g. "2P 3번 건반", "1P 스크래치", "5번 버튼".
inline std::wstring keyProfileSlotName(int profile, int slot) {
    if (profile == 5) return slot < 24 ? std::to_wstring(slot + 1) + L"번 건반" : slot == 24 ? L"휠 위" : L"휠 아래";
    const bool dual = profile == 3 || profile == 4;
    const int side = dual ? slot / (profile == 4 ? 8 : 6) : 0;
    const int local = dual ? slot % (profile == 4 ? 8 : 6) : slot;
    const std::wstring prefix = dual ? (side == 0 ? L"1P " : L"2P ") : L"";
    if (profile == 2) return std::to_wstring(slot + 1) + L"번 버튼";
    if (profile >= 6) return std::to_wstring(slot + 1) + L"번 건반";
    return prefix + (local == 0 ? std::wstring(L"스크래치") : std::to_wstring(local) + L"번 건반");
}

// Gear mode index used by skins (see skin/GearMode.h): 0 = 7K, 1 = 5K, 2 = 10K, 3 = 14K, 4 = PMS.
// 24KEY, 4K, 6K and 8K are 5, past gearModeCount: no skin has a gear for them.
inline int gearModeIndex(ChartMode mode) {
    switch (mode) {
    case ChartMode::FiveKey: return 1;
    case ChartMode::TenKey: return 2;
    case ChartMode::FourteenKey: return 3;
    case ChartMode::PopnNine: return 4;
    case ChartMode::Keyboard24:
    case ChartMode::FourKey:
    case ChartMode::SixKey:
    case ChartMode::EightKey: return 5;
    default: return 0;
    }
}

// Controller slots use DP numbering (0 = 1P scratch, 1-7 = 1P keys, 8 = 2P scratch, 9-15 = 2P keys).
// Returns the chart lane that slot drives in this mode, or -1 if the slot is unused.
inline int controllerSlotLane(ChartMode mode, int slot) {
    if (slot < 0 || slot > 15 || mode == ChartMode::Keyboard24) return -1; // 24KEY is keyboard only
    if (mode == ChartMode::PopnNine) {
        // PMS has no scratch: 1P keys 1-7 -> lanes 0-6, 2P keys 1-2 -> lanes 7-8.
        if (slot >= 1 && slot <= 7) return slot - 1;
        if (slot == 9 || slot == 10) return slot - 2;
        return -1;
    }
    // 4K and 6K use the 7KEY buttons their channels come from; 8K counts the scratch as its first key.
    if (smallModeKeys(mode)) return (mode == ChartMode::FourKey && slot == 3) || (mode == ChartMode::SixKey && slot == 4) ? -1 : smallModeLane(mode, slot);
    return keyProfileSlot(mode, slot) < 0 ? -1 : slot;
}

}  // namespace bms
