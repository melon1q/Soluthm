#pragma once

// State of the top menu bar, kept apart from the window that shows it (TopMenuBarHost.inl).
namespace soluthm {

enum class TopMenuBarMode { AutoHide = 0, Pinned = 1, Hidden = 2 };

constexpr TopMenuBarMode topMenuBarModeFromInt(int value) noexcept {
    return value == 1 ? TopMenuBarMode::Pinned : value == 2 ? TopMenuBarMode::Hidden : TopMenuBarMode::AutoHide;
}

// available: the current screen allows a menu bar. revealed: the pointer has called up an auto-hidden bar.
constexpr bool topMenuBarVisible(TopMenuBarMode mode, bool available, bool revealed) noexcept {
    return available && (mode == TopMenuBarMode::Pinned || (mode == TopMenuBarMode::AutoHide && revealed));
}

}
