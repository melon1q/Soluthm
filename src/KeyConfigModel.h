#pragma once
// Key config rules without any window: which rows a key mode has, which controller field a row maps, and
// how binding a key or a button that another row holds exchanges them. Shared by the game's key config
// screens (KeyConfigScreen.inl) and the installer (installer/Maintenance.cpp), so both bind the same way.
#include "ControllerModel.h"
#include "KeyLaneMap.h"
#include <array>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

namespace bms::keyconfig {

// The controller slot (DP numbering: 0 1P scratch, 1-7 1P keys, 8 2P scratch, 9-15 2P keys) a profile slot
// uses; see controllerSlotLane. -1 when the mode has none there.
inline int controllerSlot(int mode, int slot) {
    if (mode == 2) return slot < 7 ? slot + 1 : slot < 9 ? slot + 2 : -1; // PMS: 1P keys 1-7, then 2P keys 1-2
    if (mode == 3) return slot < 6 ? slot : slot < 12 ? slot + 2 : -1;    // 10K: 2P starts at controller slot 8
    return slot < KeyProfiles::counts[mode] ? slot : -1;
}
inline int* controllerField(controller::Config& config, int slot) {
    if (slot == 0) return &config.scratchCw;
    if (slot >= 1 && slot <= 7) return &config.keys[static_cast<std::size_t>(slot - 1)];
    if (slot == 8) return &config.scratch2pCw;
    if (slot >= 9 && slot <= 15) return &config.keys2p[static_cast<std::size_t>(slot - 9)];
    return nullptr;
}
// Rows: the mode's lanes in screen order, one for each side's second scratch key, then START and SELECT
// (their keyboard keys are Q and W; only the controller button can be changed).
inline int laneRows(int mode) {
    return KeyProfiles::counts[mode] + (KeyProfiles::scratchSlot(mode, 0) >= 0) + (KeyProfiles::scratchSlot(mode, 1) >= 0);
}
inline int rows(int mode) { return laneRows(mode) + 2; }
// 0 START, 1 SELECT, -1 any other row.
inline int systemRow(int mode, int row) { return row >= laneRows(mode) ? row - laneRows(mode) : -1; }
// The side whose second scratch key a row holds, or -1 for a lane row.
inline int scratchSide(int mode, int row) {
    return row < KeyProfiles::counts[mode] || row >= laneRows(mode) ? -1 : row - KeyProfiles::counts[mode];
}
inline UINT& rowKey(KeyProfiles& profiles, int mode, int row) {
    static std::array<UINT, 2> fixed{'Q', 'W'};
    if (const int system = systemRow(mode, row); system >= 0) return fixed[static_cast<std::size_t>(system)];
    const int side = scratchSide(mode, row);
    if (side >= 0) return profiles.scratchB[static_cast<std::size_t>(mode)][static_cast<std::size_t>(side)];
    return profiles.keys[static_cast<std::size_t>(mode)][static_cast<std::size_t>(keyProfileCaptureSlot(mode, row))];
}
inline std::wstring rowName(int mode, int row) {
    if (const int system = systemRow(mode, row); system >= 0) return system ? L"SELECT" : L"START";
    const int side = scratchSide(mode, row);
    if (side < 0) return keyProfileSlotName(mode, keyProfileCaptureSlot(mode, row));
    return keyProfileSlotName(mode, KeyProfiles::scratchSlot(mode, side)) + L" B";
}
// The controller field a row maps. A scratch's two rows are its two turning directions.
inline int* rowControllerField(controller::Config& config, int mode, int row) {
    if (const int system = systemRow(mode, row); system >= 0) return system ? &config.select : &config.menu;
    const int side = scratchSide(mode, row);
    if (side >= 0) return side ? &config.scratch2pCcw : &config.scratchCcw;
    return controllerField(config, controllerSlot(mode, keyProfileCaptureSlot(mode, row)));
}
inline std::wstring controllerText(controller::Config& config, int mode, int row) {
    const int* field = rowControllerField(config, mode, row);
    if (!field) return L"-";
    std::wstring text;
    if (*field >= 0) text = L"BUTTON " + std::to_wstring(*field + 1);
    if (field == &config.scratchCw && config.axis >= 0 && config.mode > 0) {
        constexpr const wchar_t* axes[]{L"X", L"Y", L"Z", L"Rx", L"Ry", L"Rz", L"S1", L"S2"};
        text += (text.empty() ? L"" : L" + ") + std::wstring(L"AXIS ") + axes[std::clamp(config.axis, 0, 7)];
    }
    return text.empty() ? L"---" : text;
}

// Puts a keyboard key on one row of a profile; nothing is saved. False with why not: nothing changed.
inline bool bindKey(KeyProfiles& profiles, int mode, int row, UINT key, std::wstring& status) {
    status.clear();
    if (systemRow(mode, row) >= 0) {
        status = L"START는 Q, SELECT는 W 키로 고정입니다. 컨트롤러 버튼만 지정할 수 있습니다.";
        return false;
    }
    if (KeyProfiles::reservedKey(key)) {
        status = L"Enter, Esc, 방향키, F1~F12, 숫자, Q, W, Alt, Windows 키는 지정할 수 없습니다.";
        return false;
    }
    UINT& target = rowKey(profiles, mode, row);
    // A key another row of this mode had moves there in exchange, so every lane keeps a distinct key.
    for (int i = 0; i < rows(mode); ++i) {
        UINT& other = rowKey(profiles, mode, i);
        if (&other == &target || other != key) continue;
        if (!target && scratchSide(mode, i) < 0) {
            status = L"이미 다른 레인에 지정한 키입니다.";
            return false;
        }
        other = target;
    }
    target = key;
    return true;
}

// Puts a controller button, or with axis >= 0 the turntable axis, on one row; nothing is saved.
inline bool bindController(controller::Config& config, int mode, int row, int button, int axis, std::wstring& status) {
    status.clear();
    int* field = rowControllerField(config, mode, row);
    if (!field) { status = L"이 레인에는 컨트롤러 버튼을 지정할 수 없습니다."; return false; }
    if (axis >= 0) {
        config.axis = axis;
        if (config.mode == 0) config.mode = 1; // a turntable axis
    } else {
        // A button another lane had moves there in exchange.
        std::array<int*, 20> fields{&config.scratchCw, &config.scratchCcw, &config.scratch2pCw, &config.scratch2pCcw, &config.menu, &config.select};
        for (std::size_t i = 0; i < 7; ++i) { fields[6 + i] = &config.keys[i]; fields[13 + i] = &config.keys2p[i]; }
        for (int* other : fields) if (other != field && *other == button) *other = *field;
        *field = button;
    }
    config.enabled = true;
    return true;
}

// Whether a row takes a turned turntable: the 1P scratch's first direction.
inline bool takesAxis(int mode, int row) {
    return systemRow(mode, row) < 0 && scratchSide(mode, row) < 0 &&
        controllerSlot(mode, keyProfileCaptureSlot(mode, row)) == 0;
}
// A button pressed since the baseline as {button, -1}, or a turned turntable as {-1, axis}. What is
// returned joins the baseline, so holding it does not count again.
inline std::optional<std::pair<int, int>> newPress(const controller::Sample& sample,
                                                   controller::Sample& baseline, bool turntable) {
    if (!sample.connected) return std::nullopt;
    if (!baseline.connected) { baseline = sample; return std::nullopt; }
    for (int button = 0; button < 128; ++button)
        if (sample.buttons[static_cast<std::size_t>(button)] && !baseline.buttons[static_cast<std::size_t>(button)]) {
            baseline.buttons[static_cast<std::size_t>(button)] = true;
            return std::pair{button, -1};
        }
    for (int button = 0; button < 128; ++button) // released buttons may be pressed again
        if (!sample.buttons[static_cast<std::size_t>(button)]) baseline.buttons[static_cast<std::size_t>(button)] = false;
    if (turntable)
        for (int axis = 0; axis < 8; ++axis)
            if (std::abs(sample.axes[static_cast<std::size_t>(axis)] - baseline.axes[static_cast<std::size_t>(axis)]) > 12000) {
                baseline.axes = sample.axes;
                return std::pair{-1, axis};
            }
    return std::nullopt;
}

// Writes one key mode's keyboard keys. 7K also keeps the older [KeyBindings] section in step, which the
// game reads first and copies over the 7K profile.
inline bool saveKeys(const std::filesystem::path& file, KeyProfiles profiles, int mode) {
    if (mode == 1) {
        constexpr const wchar_t* names[]{L"Scratch", L"Key1", L"Key2", L"Key3", L"Key4", L"Key5", L"Key6", L"Key7"};
        for (int i = 0; i < 8; ++i)
            if (!WritePrivateProfileStringW(L"KeyBindings", names[i], std::to_wstring(profiles.keys[1][static_cast<std::size_t>(i)]).c_str(), file.c_str())) return false;
        for (auto& second : profiles.scratchB[1]) // a lane took it
            if (std::find(profiles.keys[1].begin(), profiles.keys[1].begin() + 8, second) != profiles.keys[1].begin() + 8) second = 0;
    }
    profiles.save(file, mode);
    return true;
}

inline std::wstring keyName(UINT key) {
    if (key == VK_LSHIFT) return L"L-SHIFT";
    if (key == VK_RSHIFT) return L"R-SHIFT";
    if (key == VK_LCONTROL) return L"L-CTRL";
    if (key == VK_RCONTROL) return L"R-CTRL";
    if (key == VK_LMENU) return L"L-ALT";
    if (key == VK_RMENU) return L"R-ALT";
    if (key == VK_SPACE) return L"SPACE";
    if (key >= 'A' && key <= 'Z') return std::wstring(1, static_cast<wchar_t>(key));
    if (key >= '0' && key <= '9') return std::wstring(1, static_cast<wchar_t>(key));
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return L"NUM " + std::to_wstring(key - VK_NUMPAD0);
    if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
    wchar_t name[80]{};
    UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    LONG keyData = static_cast<LONG>(scan << 16);
    if ((scan & 0xff00) == 0xe000) keyData |= (1L << 24);
    if (GetKeyNameTextW(keyData, name, static_cast<int>(std::size(name))) > 0) return name;
    return L"VK " + std::to_wstring(key);
}

} // namespace bms::keyconfig
