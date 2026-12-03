// The select screen quits only when Esc is held for three seconds. A black window over the client area
// darkens meanwhile; being a window of its own, it covers whatever draws the screen (GDI, the child
// controls or the LR2 GPU scene). Letting go early removes it.
constexpr UINT_PTR ID_QUIT_HOLD = 0xB520;
constexpr ULONGLONG quitHoldMilliseconds = 3000;
HWND gQuitFade{};
ULONGLONG gQuitHoldStarted{}; // 0 while Esc is not being held to quit.

void endQuitHold() {
    if (!gQuitHoldStarted) return;
    gQuitHoldStarted = 0;
    KillTimer(gWindow, ID_QUIT_HOLD);
    if (gQuitFade) DestroyWindow(gQuitFade);
    gQuitFade = nullptr;
}

void drawQuitFade(ULONGLONG held) {
    if (!gQuitFade) return;
    RECT client{};
    POINT origin{};
    GetClientRect(gWindow, &client);
    ClientToScreen(gWindow, &origin);
    SetLayeredWindowAttributes(gQuitFade, 0, static_cast<BYTE>(255 * held / quitHoldMilliseconds), LWA_ALPHA);
    SetWindowPos(gQuitFade, nullptr, origin.x, origin.y, client.right, client.bottom,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void CALLBACK quitHoldTick(HWND, UINT, UINT_PTR, DWORD) {
    if (!gQuitHoldStarted) return;
    // The key-up never arrives if focus was lost, and the screen can change under a held key.
    if (GetForegroundWindow() != gWindow || !(GetAsyncKeyState(VK_ESCAPE) & 0x8000) ||
        gPlaying || gShowingResult || gLoading || gSettingsWindow) {
        endQuitHold();
        return;
    }
    const ULONGLONG held = GetTickCount64() - gQuitHoldStarted;
    if (held < quitHoldMilliseconds) {
        drawQuitFade(held);
        return;
    }
    gQuitHoldStarted = 0;
    KillTimer(gWindow, ID_QUIT_HOLD);
    gQuitFade = nullptr; // Owned by the main window, so destroyed with it.
    ShowWindow(gWindow, SW_HIDE); // Hidden first, so the select screen does not flash back while closing.
    DestroyWindow(gWindow);
}

void beginQuitHold() {
    if (gQuitHoldStarted) return;
    constexpr const wchar_t* className = L"SoluthmQuitFade";
    static const ATOM registered = [] {
        WNDCLASSW type{};
        type.lpfnWndProc = DefWindowProcW;
        type.hInstance = GetModuleHandleW(nullptr);
        type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        type.lpszClassName = L"SoluthmQuitFade";
        return RegisterClassW(&type);
    }();
    (void)registered;
    gQuitFade = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
        className, L"", WS_POPUP, 0, 0, 1, 1, gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
    gQuitHoldStarted = GetTickCount64();
    drawQuitFade(0);
    SetTimer(gWindow, ID_QUIT_HOLD, 15, quitHoldTick);
}
