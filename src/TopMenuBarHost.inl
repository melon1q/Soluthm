// The top menu bar. It is an owned popup, not a child: the game's DirectComposition visual is topmost and
// would cover a child window on GPU and skinned screens. It never takes the keyboard from the game.
// Pinned overlays the top of the screen; no renderer reserves room for it.
HWND gTopMenuBarWindow{};
int gTopMenuBarHover = -1;
constexpr UINT_PTR ID_TOP_MENU_BAR_WATCH = 1; // runs only while an auto-hidden bar is up

struct TopMenuBarItem { const wchar_t* label; UINT message; WPARAM command; };
constexpr std::array<TopMenuBarItem, 2> topMenuBarItems{{
    {L"설정", WM_COMMAND, ID_SETTINGS},
    {L"게임 종료", WM_CLOSE, 0},
}};

int topMenuBarHeight() { return ui(32); }
RECT topMenuBarItemRect(int index) {
    const int left = ui(8) + index * ui(112);
    return {left, 0, left + ui(112), topMenuBarHeight()};
}

// Never over a song or a loading screen, and not while another window of the game is in front.
bool topMenuBarAvailable() {
    if (!gWindow || gStartupSplash || gPlaying || gLoading) return false;
    if (!IsWindowVisible(gWindow) || IsIconic(gWindow) || !IsWindowEnabled(gWindow)) return false;
    if ((gKeyConfigWindow && IsWindowVisible(gKeyConfigWindow)) || (gSkinSelectWindow && IsWindowVisible(gSkinSelectWindow))) return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (lr2SkinSelectShowing() || lr2KeyConfigShowing()) return false;
#endif
    return true;
}

// Height the pinned bar covers, for controls that sit at the top of the window.
int topMenuBarInset() {
    return gTopMenuBarMode == soluthm::TopMenuBarMode::Pinned && topMenuBarAvailable() ? topMenuBarHeight() : 0;
}

LRESULT CALLBACK topMenuBarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const auto itemAt = [lParam] {
        const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        for (int i = 0; i < static_cast<int>(topMenuBarItems.size()); ++i) {
            const RECT rect = topMenuBarItemRect(i);
            if (PtInRect(&rect, point)) return i;
        }
        return -1;
    };
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        if (const int item = itemAt(); item != gTopMenuBarHover) {
            gTopMenuBarHover = item;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE: // only the highlight: the watch timer decides when an auto-hidden bar goes
        gTopMenuBarHover = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_TIMER: {
        POINT cursor{};
        RECT bounds{};
        if (wParam == ID_TOP_MENU_BAR_WATCH && GetCursorPos(&cursor) && GetWindowRect(window, &bounds) &&
                !PtInRect(&bounds, cursor)) {
            gTopMenuBarRevealed = false;
            syncTopMenuBar();
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (const int item = itemAt(); item >= 0) {
            gTopMenuBarRevealed = false;
            syncTopMenuBar();
            PostMessageW(gWindow, topMenuBarItems[static_cast<std::size_t>(item)].message,
                topMenuBarItems[static_cast<std::size_t>(item)].command, 0);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        fillRect(dc, client, RGB(0x22, 0x22, 0x22));
        fillRect(dc, {0, client.bottom - 1, client.right, client.bottom}, RGB(0x3a, 0x3a, 0x3a));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(218, 228, 240));
        const HGDIOBJ previous = SelectObject(dc, gSmallFont);
        for (int i = 0; i < static_cast<int>(topMenuBarItems.size()); ++i) {
            RECT rect = topMenuBarItemRect(i);
            if (i == gTopMenuBarHover) fillRect(dc, rect, RGB(0x38, 0x38, 0x38));
            DrawTextW(dc, topMenuBarItems[static_cast<std::size_t>(i)].label, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(dc, previous);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// Shows, places or hides the bar for the current mode and screen. Called on paints and window changes.
void syncTopMenuBar() {
    const bool available = topMenuBarAvailable();
    if (!available) gTopMenuBarRevealed = false;
    if (!soluthm::topMenuBarVisible(gTopMenuBarMode, available, gTopMenuBarRevealed)) {
        if (gTopMenuBarWindow && IsWindowVisible(gTopMenuBarWindow)) {
            gTopMenuBarHover = -1;
            KillTimer(gTopMenuBarWindow, ID_TOP_MENU_BAR_WATCH);
            ShowWindow(gTopMenuBarWindow, SW_HIDE);
        }
        return;
    }
    if (!IsWindow(gTopMenuBarWindow)) {
        static const ATOM registered = [] {
            WNDCLASSW type{};
            type.lpfnWndProc = topMenuBarProc;
            type.hInstance = GetModuleHandleW(nullptr);
            type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            type.lpszClassName = L"SoluthmTopMenuBar";
            return RegisterClassW(&type);
        }();
        (void)registered;
        // Owned by the main window, so destroyed with it.
        DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        gTopMenuBarWindow = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"SoluthmTopMenuBar", L"",
            WS_POPUP, 0, 0, 1, 1, gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!gTopMenuBarWindow) return;
    }
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{};
    ClientToScreen(gWindow, &origin);
    const RECT target{origin.x, origin.y, origin.x + client.right, origin.y + topMenuBarHeight()};
    RECT current{};
    GetWindowRect(gTopMenuBarWindow, &current);
    if (!EqualRect(&target, &current) || !IsWindowVisible(gTopMenuBarWindow)) {
        SetWindowPos(gTopMenuBarWindow, HWND_TOP, target.left, target.top, client.right, topMenuBarHeight(),
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(gTopMenuBarWindow, nullptr, FALSE);
    }
}

// Pointer position over the game window. An auto-hidden bar comes up at the very top edge and is then
// watched by its timer: TrackMouseEvent on a bar just shown reports a leave before the pointer is on it.
void topMenuBarPointerMoved(int y) {
    if (gTopMenuBarMode != soluthm::TopMenuBarMode::AutoHide || gTopMenuBarRevealed || y < 0 || y >= ui(6)) return;
    gTopMenuBarRevealed = true;
    syncTopMenuBar();
    if (gTopMenuBarRevealed && gTopMenuBarWindow) SetTimer(gTopMenuBarWindow, ID_TOP_MENU_BAR_WATCH, 100, nullptr);
}
