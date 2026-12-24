// Owned Welcome window available at startup and from system settings.
std::wstring chartUiText(std::wstring_view korean); // ChartUiText.inl
int gSetupStep{};
constexpr int welcomeWidth = 688, welcomeHeight = 492;

void paintWelcomeWindow(HWND window, HDC dc) {
    RECT client{};
    GetClientRect(window, &client);
    const HBRUSH background = CreateSolidBrush(uiBackground());
    FillRect(dc, &client, background);
    DeleteObject(background);

    const int saved = SaveDC(dc);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, welcomeWidth, welcomeHeight, nullptr);
    SetViewportExtEx(dc, client.right, client.bottom, nullptr);
    SetBkMode(dc, TRANSPARENT);
    const auto font = [](int height, int weight, const wchar_t* face) {
        return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    const HFONT titleFont = font(30, FW_SEMIBOLD, L"Segoe UI");
    const HFONT labelFont = font(16, FW_BOLD, L"Malgun Gothic");
    const HFONT bodyFont = font(15, FW_NORMAL, L"Malgun Gothic");
    SelectObject(dc, titleFont);
    constexpr wchar_t title[] = L"WELCOME TO SOLUTHM";
    SIZE titleSize{};
    GetTextExtentPoint32W(dc, title, static_cast<int>(std::size(title) - 1), &titleSize);
    const int titleLeft = (welcomeWidth - titleSize.cx - 52) / 2;
    const auto icon = reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON),
        IMAGE_ICON, 40, 40, LR_SHARED));
    if (icon) DrawIconEx(dc, titleLeft, 40, icon, 40, 40, 0, nullptr, DI_NORMAL);
    SetTextColor(dc, uiForeground());
    RECT titleRect{titleLeft + 52, 40, welcomeWidth - 36, 80};
    DrawTextW(dc, title, -1, &titleRect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    struct Section { const wchar_t* label; const wchar_t* text; };
    constexpr Section sections[]{
        {L"BMS 파일 추가", L"채보(.bms, .bmson)가 들어 있는 폴더를 선곡 화면에 끌어 놓으세요.\n원래 위치에서 사용하려면 F1 → 곡 관리 → 곡 라이브러리에서 폴더를 등록하세요."},
        {L"스킨 추가", L"LR2나 beatoraja 스킨 폴더를 선곡 화면에 끌어 놓으세요.\nF12를 누르면 선곡·플레이·결과 화면별로 스킨을 고를 수 있습니다."},
        {L"Soluthm 기능", L"랜덤 조건을 직접 지정하거나 구간을 골라 연습할 수 있습니다.\nF6으로 화면을 저장하고, 설정에서 기록 갱신 시 자동 저장을 켜거나 끌 수 있습니다."},
        {L"기본 조작", L"선곡은 ↑ / ↓, 시작은 Enter, 플레이 종료는 Esc입니다.\n기본 7키는 Z S X D C F V, 스크래치는 왼쪽 Shift / Ctrl입니다. F1에서 키를 바꿀 수 있습니다."},
    };
    int y = 111;
    for (const auto& section : sections) {
        SelectObject(dc, labelFont);
        SetTextColor(dc, uiForeground());
        RECT label{42, y, welcomeWidth - 42, y + 24};
        DrawTextW(dc, chartUiText(section.label).c_str(), -1, &label, DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, bodyFont);
        SetTextColor(dc, uiForeground());
        RECT text{42, y + 25, welcomeWidth - 42, y + 74};
        DrawTextW(dc, chartUiText(section.text).c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX);
        y += 80;
    }
    RestoreDC(dc, saved);
    DeleteObject(bodyFont);
    DeleteObject(labelFont);
    DeleteObject(titleFont);
}

LRESULT CALLBACK welcomeWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: {
        RECT client{};
        GetClientRect(window, &client);
        auto setup=CreateWindowW(L"BUTTON",chartUiText(L"초기 설정 시작  →").c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,
            (client.right-232)/2,client.bottom-56,232,38,window,reinterpret_cast<HMENU>(INT_PTR(IDOK)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(setup,WM_SETFONT,reinterpret_cast<WPARAM>(gFont),TRUE);
        const auto created = CreateWindowW(L"BUTTON", chartUiText(L"닫기").c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            client.right - 44, 8, 36, 36, window, reinterpret_cast<HMENU>(INT_PTR(IDCANCEL)), GetModuleHandleW(nullptr), nullptr);
        return created ? 0 : -1;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        paintWelcomeWindow(window, dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (item.CtlID != IDCANCEL) break;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        const bool focused = (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
        const HBRUSH brush = CreateSolidBrush(pressed ? uiHover() : uiBackground());
        FillRect(item.hDC, &item.rcItem, brush);
        DeleteObject(brush);
        if (focused) {
            RECT focus = item.rcItem;
            InflateRect(&focus, -3, -3);
            DrawFocusRect(item.hDC, &focus);
        }
        const int x = (item.rcItem.left + item.rcItem.right) / 2;
        const int y = (item.rcItem.top + item.rcItem.bottom) / 2;
        const auto oldPen = SelectObject(item.hDC, GetStockObject(gLightUi?BLACK_PEN:WHITE_PEN));
        MoveToEx(item.hDC, x - 6, y - 6, nullptr); LineTo(item.hDC, x + 7, y + 7);
        MoveToEx(item.hDC, x + 6, y - 6, nullptr); LineTo(item.hDC, x - 7, y + 7);
        SelectObject(item.hDC, oldPen);
        return TRUE;
    }
    case WM_COMMAND:
        if(LOWORD(wParam)==IDOK){gSetupStep=1;DestroyWindow(window);return 0;}
        if (LOWORD(wParam) == IDCANCEL) { DestroyWindow(window); return 0; }
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool showWelcomeWindow(HWND owner) {
    const auto instance = GetModuleHandleW(nullptr);
    constexpr wchar_t className[] = L"SoluthmWelcomeWindow";
    WNDCLASSW type{};
    type.lpfnWndProc = welcomeWindowProc;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = className;
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    HWND window{};
    {
        DpiContextScope dpi(DPI_AWARENESS_CONTEXT_UNAWARE);
        MONITORINFO monitor{sizeof(monitor)};
        if (!GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
        const RECT work = monitor.rcWork;
        // Keep the popup within the monitor work area on small or highly scaled displays.
        const int width = std::min(welcomeWidth, int(work.right - work.left));
        const int height = std::min(welcomeHeight, int(work.bottom - work.top));
        window = CreateWindowExW(WS_EX_CONTROLPARENT, className, L"WELCOME TO SOLUTHM", WS_POPUP | WS_CLIPCHILDREN,
            work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
            width, height, owner, nullptr, instance, nullptr);
    }
    if (!window) return false;

    themeUtility(window);
    const HWND previousFocus = GetFocus();
    EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);
    MSG message{};
    while (IsWindow(window)) {
        const auto result = GetMessageW(&message, nullptr, 0, 0);
        if (result <= 0) {
            if (!result) PostQuitMessage(static_cast<int>(message.wParam));
            DestroyWindow(window);
            break;
        }
        if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE &&
            (message.hwnd == window || IsChild(window, message.hwnd))) {
            DestroyWindow(window);
        } else if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (IsWindow(owner)) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
        if (IsChild(owner, previousFocus)) SetFocus(previousFocus);
    }
    return true;
}

void showFirstRunWelcome(HWND owner) {
    const auto ini = rootSettingsFile();
    if (!ini.empty() && !GetPrivateProfileIntW(L"Startup", L"WelcomeSeen", 0, ini.c_str()) && showWelcomeWindow(owner))
        WritePrivateProfileStringW(L"Startup", L"WelcomeSeen", L"1", ini.c_str());
}
