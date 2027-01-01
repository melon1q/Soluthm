// The top menu bar and its drop-down menus. Both are owned popups, not children: the game's
// DirectComposition visual is topmost and would cover a child window on GPU and skinned screens. They never
// take the keyboard from the game. A pinned bar overlays the screen; no renderer reserves room for it.
HWND gTopMenuBarWindow{};
HWND gTopMenuDropdown{};
HWND gTopMenuReplayDropdown{};
int gTopMenuBarHover = -1;
int gTopMenuOpen = -1;         // the menu that is dropped down, or -1
int gTopMenuItemHover = -1;
int gTopMenuReplayHover = -1;
constexpr UINT_PTR ID_TOP_MENU_BAR_WATCH = 1; // runs only while a menu is open or an auto-hidden bar is up

// The last one is the display mode button at the right end of the bar.
constexpr std::array<const wchar_t*, 8> topMenuTitles{L"게임", L"파일", L"채보", L"플레이", L"보기", L"도구", L"도움말", L"..."};
constexpr int topMenuPlay = 3, topMenuView = 4, topMenuTools = 5, topMenuHelp = 6, topMenuOptions = 7;

// Menu commands. Values below topMenuSettingsEnd open that page of the settings window.
constexpr int topMenuSettingsEnd = settingsCategoryCount, topMenuQuit = topMenuSettingsEnd,
    topMenuOpenFolder = topMenuQuit + 1, topMenuOpenDocument = topMenuQuit + 2;
constexpr int topMenuChartPreview = topMenuQuit + 3, topMenuChartDetails = topMenuQuit + 4;
constexpr int topMenuBarModeFirst = topMenuQuit + 5; // + TopMenuBarMode
constexpr int topMenuImportPackages = topMenuBarModeFirst + 3, topMenuCopyChartPath = topMenuImportPackages + 1,
    topMenuReplayFirst = topMenuCopyChartPath + 1;
constexpr int topMenuAutomaticSlots = static_cast<int>(bms::replaySlotCount);
constexpr int topMenuReplayEnd = topMenuReplayFirst + topMenuAutomaticSlots + 4;
constexpr int topMenuNormal = topMenuReplayEnd, topMenuAuto = topMenuNormal + 1, topMenuPractice = topMenuAuto + 1,
    topMenuRandom = topMenuPractice + 1, topMenuContinuous = topMenuRandom + 1,
    topMenuShowReplays = topMenuContinuous + 1;
constexpr int topMenuFullscreen = topMenuShowReplays + 1, topMenuFps = topMenuFullscreen + 1,
    topMenuHistory = topMenuFps + 1, topMenuRefreshSkin = topMenuHistory + 1,
    topMenuSongMemo = topMenuRefreshSkin + 1, topMenuRules = topMenuSongMemo + 1, topMenuCourse = topMenuRules + 1;
constexpr int topMenuIntegrity = topMenuCourse + 1, topMenuDuplicates = topMenuIntegrity + 1;
constexpr int topMenuSaveOptions = topMenuDuplicates + 1, topMenuLoadOptions = topMenuSaveOptions + 1,
    topMenuResetOptions = topMenuLoadOptions + 1;
constexpr int topMenuGuide = topMenuResetOptions + 1, topMenuAbout = topMenuGuide + 1,
    topMenuPlayAnalysis = topMenuAbout + 1, topMenuProfiler = topMenuPlayAnalysis + 1,
    topMenuSkillProfile = topMenuProfiler + 1;
void postSkillProfileWindow() { PostMessageW(gWindow, WM_TOP_MENU_COMMAND, topMenuSkillProfile, 0); }
#include "PlayEditorHost.inl"
bool copySongText(const std::wstring& text);
void startFolderAuto(bool enterSelectedFolder);
#include "LibraryToolsHost.inl"
#include "ChartPlayOptionsHost.inl"
#include "HelpHost.inl"
struct TopMenuEntry { const wchar_t* label; int command; bool enabled{true}; bool separated{}; bool checked{}; };
std::vector<TopMenuEntry> gTopMenuEntries; // of the open menu
std::vector<TopMenuEntry> gTopMenuReplayEntries;
std::filesystem::path gTopMenuFolder, gTopMenuDocument; // of the chart selected when the file menu opened

int topMenuBarHeight() { return ui(32); }
RECT topMenuBarItemRect(int index) {
    if (index == topMenuOptions) {
        RECT client{};
        GetClientRect(gTopMenuBarWindow, &client);
        return {client.right - ui(48), 0, client.right - ui(8), topMenuBarHeight()};
    }
    const int left = ui(8) + index * ui(72);
    return {left, 0, left + ui(72), topMenuBarHeight()};
}

int topMenuEntryHeight() { return ui(30); }
RECT topMenuEntryRect(const std::vector<TopMenuEntry>& entries, int index, int width) {
    int top = ui(4);
    for (int i = 0; i < index; ++i) top += topMenuEntryHeight() + (entries[static_cast<std::size_t>(i + 1)].separated ? ui(9) : 0);
    return {0, top, width, top + topMenuEntryHeight()};
}

void closeTopMenuReplay() {
    if (!IsWindowVisible(gTopMenuReplayDropdown)) return;
    ShowWindow(gTopMenuReplayDropdown, SW_HIDE);
    gTopMenuReplayHover = -1;
    InvalidateRect(gTopMenuDropdown, nullptr, FALSE);
}

void closeTopMenu() {
    if (gTopMenuOpen < 0) return;
    gTopMenuOpen = gTopMenuItemHover = -1;
    closeTopMenuReplay();
    if (IsWindow(gTopMenuDropdown)) ShowWindow(gTopMenuDropdown, SW_HIDE);
    if (IsWindow(gTopMenuBarWindow)) InvalidateRect(gTopMenuBarWindow, nullptr, FALSE);
}

// The settings pages in the order of the settings window's own list, then the rest of each menu.
std::vector<TopMenuEntry> topMenuEntries(int menu, bool showReplays) {
    if (menu == 0)
        return {{L"빠른 설정", 4}, {L"일반 설정", generalSettingsCategory}, {L"플레이 설정", 0}, {L"입력 설정", 6},
                {L"오디오 설정", 2}, {L"화면 설정", 1}, {L"그래픽 설정", graphicsSettingsCategory}, {L"스킨 설정", 5},
                {L"IR 설정", 7}, {L"곡 관리 설정", 3}, {L"고급 설정", advancedSettingsCategory},
                {L"판정 · 리플레이 자동 저장", topMenuRules, canImportDrop(), true},
                {L"게임 종료", topMenuQuit, true, true}};
    if (menu == topMenuOptions) {
        std::vector<TopMenuEntry> modes{{L"자동 숨기기", topMenuBarModeFirst}, {L"고정", topMenuBarModeFirst + 1},
                                        {L"숨기기", topMenuBarModeFirst + 2}};
        modes[static_cast<std::size_t>(gTopMenuBarMode)].checked = true;
        return modes;
    }
    if (menu == topMenuHelp) return {{L"사용 가이드", topMenuGuide}, {L"Soluthm 정보", topMenuAbout}};
    if (menu == topMenuTools) {
        const bool ready = canImportDrop() && !gCourse.active() && !gCharts.empty();
        return {{L"BMS 무결성 검사", topMenuIntegrity, ready}, {L"중복 채보 관리", topMenuDuplicates, ready},
            {L"성능 프로파일러", topMenuProfiler, true, true, gProfilerWindow != nullptr}};
    }
    const int index = chartWindowIndex();
    if (menu == topMenuView)
        return {{L"전체화면 전환", topMenuFullscreen, true, false, gScreenMode == 2},
            {L"FPS 표시", topMenuFps, true, false, gShowResourceUsage},
            {L"플레이 기록", topMenuHistory, index >= 0, true},
            {L"스킨 새로고침", topMenuRefreshSkin, canImportDrop()}};
    if (menu == topMenuPlay) {
        const bool onSelect = canImportDrop() && !gCourse.active();
        const bool selected = onSelect && index >= 0 && gCharts[index].playable;
        if (!showReplays) {
            bool hasSongs = false;
            if (onSelect && !gShowHiddenCharts) {
                for (int row = 0; row < ListView_GetItemCount(gList); ++row) {
                    LVITEMW item{};
                    item.mask = LVIF_PARAM;
                    item.iItem = row;
                    if (ListView_GetItem(gList, &item) && item.lParam >= 0) { hasSongs = true; break; }
                }
            }
            return {{L"플레이 기록 분석", topMenuPlayAnalysis, onSelect}, {L"일반 플레이", topMenuNormal, selected, true}, {L"오토플레이", topMenuAuto, selected},
                {L"리플레이", topMenuShowReplays, selected}, {L"구간 연습", topMenuPractice, selected},
                {L"커스텀 코스 제작", topMenuCourse, onSelect && !gCharts.empty(), true},
                {L"랜덤 선곡", topMenuRandom, hasSongs, true}, {L"연속 플레이", topMenuContinuous, hasSongs}};
        }
        constexpr std::array labels{L"최고 EX 점수", L"최근 플레이", L"최소 BP", L"최대 콤보",
            L"슬롯 1", L"슬롯 2", L"슬롯 3", L"슬롯 4"};
        std::vector<TopMenuEntry> entries;
        const bool canReplay = selected;
        const auto key = canReplay ? chartRecordId(gCharts[index]).key : std::wstring{};
        auto& store = replayStore();
        const auto slots = canReplay ? store.availableSlots(key) : bms::ReplaySlots{};
        for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
            bool enabled = false;
            if (i < topMenuAutomaticSlots) enabled = slots[i];
            else if (canReplay) {
                auto path = store.file(key, bms::ReplaySlot::Last);
                path += L".manual" + std::to_wstring(i - topMenuAutomaticSlots + 1);
                std::error_code error;
                enabled = std::filesystem::is_regular_file(path, error);
            }
            entries.push_back({labels[i], topMenuReplayFirst + i, enabled, i == topMenuAutomaticSlots});
        }
        return entries;
    }
    if (menu == 2) {
        const bool onSelect = canImportDrop() && !gCourse.active();
        const auto key = onSelect ? chartPlayOptionsKey(index) : std::wstring{};
        const bool saved = bms::loadChartPlayOptions(chartPlayOptionsFile(), key).has_value();
        return {{L"채보 미리보기", topMenuChartPreview, index >= 0}, {L"채보 상세 정보 보기", topMenuChartDetails, index >= 0},
            {L"곡 메모", topMenuSongMemo, gSongMemoOpen || (index >= 0 && !gShowingResult), true, gSongMemoOpen},
            {L"플레이 옵션 저장", topMenuSaveOptions, !key.empty(), true}, {L"플레이 옵션 불러오기", topMenuLoadOptions, saved},
            {L"플레이 옵션 초기화", topMenuResetOptions, saved}};
    }
    gTopMenuFolder = index >= 0
        ? gCharts[static_cast<std::size_t>(index)].path.parent_path() : std::filesystem::path{};
    gTopMenuDocument = gTopMenuFolder.empty() ? std::filesystem::path{} : soluthm::findSongDocument(gTopMenuFolder);
    std::vector<TopMenuEntry> entries{{L"곡 · 스킨 가져오기", topMenuImportPackages, canImportDrop() && !gDropImportWorker.joinable()},
        {L"곡 폴더 열기", topMenuOpenFolder, !gTopMenuFolder.empty(), true},
        {L"곡 경로 복사", topMenuCopyChartPath, index >= 0}};
    if (!gTopMenuDocument.empty()) entries.push_back({L"곡 README 열기", topMenuOpenDocument});
    return entries;
}

void runTopMenuCommand(int command) {
    const auto open = [](const std::filesystem::path& path, const wchar_t* failure) {
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(gWindow, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            setStatus(chartUiText(failure));
    };
    gAudio.triggerEffect(L"click");
    if (command >= 0 && command < topMenuSettingsEnd) {
        openSettings();
        if (gSettingsWindow) selectSettingsCategory(command);
    } else if (command == topMenuRules || command == topMenuCourse) {
        if(canImportDrop()&&!gCourse.active())openPlayEditor(command==topMenuCourse);
    } else if (command == topMenuIntegrity || command == topMenuDuplicates) {
        if (canImportDrop() && !gCourse.active() && !gCharts.empty()) openLibraryTool(command == topMenuDuplicates);
    } else if (command >= topMenuSaveOptions && command <= topMenuResetOptions) {
        if (!canImportDrop() || gCourse.active()) return;
        if (command == topMenuSaveOptions) saveSelectedPlayOptions();
        else if (command == topMenuLoadOptions) loadSelectedPlayOptions();
        else removeSelectedPlayOptions();
    } else if (command == topMenuGuide) {
        openHelpGuideWindow();
    } else if (command == topMenuProfiler) {
        toggleFrameProfiler();
    } else if (command == topMenuPlayAnalysis) {
        openPlayAnalysisWindow();
    } else if (command == topMenuSkillProfile) { // no menu item: the settings window asks for it
        openSkillProfileWindow();
    } else if (command == topMenuAbout) {
        openAboutWindow();
    } else if (command == topMenuQuit) {
        PostMessageW(gWindow, WM_CLOSE, 0, 0);
    } else if (command == topMenuImportPackages) {
        openPackageImportPicker();
    } else if (command == topMenuFullscreen) {
        postSetting(ID_SCREEN_MODE, gScreenMode == 2 ? 0 : 2);
    } else if (command == topMenuFps) {
        postSetting(ID_RESOURCE_USAGE, gShowResourceUsage ? 0 : 1);
    } else if (command == topMenuHistory) {
        openChartHistoryWindow();
    } else if (command == topMenuRefreshSkin) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (!canImportDrop()) return;
        rescanLr2Skins();
        gBeatorajaResultFromSlot = false;
        gBeatorajaCourseResultSource.clear();
        restoreSkinSelection();
        applyLr2SkinSettings();
#endif
    } else if (command >= topMenuNormal && command <= topMenuContinuous) {
        if (!canImportDrop() || gCourse.active()) return;
        if (command == topMenuRandom) startRandomSelectedSong(false);
        else if (command == topMenuContinuous) startFolderAuto(false);
        else if (selectedIndex() >= 0) {
            if (command == topMenuPractice) openChartPreviewWindow();
            else beginSelectedChart(false, command == topMenuAuto);
        }
    } else if (command == topMenuCopyChartPath) {
        const int index = chartWindowIndex();
        if (index >= 0)
            setStatus(chartUiText(copySongText(gCharts[index].path.wstring()) ? L"곡 경로 복사 완료" : L"곡 경로 복사 실패"));
    } else if (command >= topMenuReplayFirst && command < topMenuReplayEnd) {
        const int slot = command - topMenuReplayFirst;
        if (slot < topMenuAutomaticSlots) startSelectedReplay(static_cast<bms::ReplaySlot>(slot));
        else startSelectedReplay(bms::ReplaySlot::Last, false, slot - topMenuAutomaticSlots + 1);
    } else if (command == topMenuOpenFolder && !gTopMenuFolder.empty()) {
        open(gTopMenuFolder, L"곡 폴더를 열 수 없습니다.");
    } else if (command == topMenuOpenDocument && !gTopMenuDocument.empty()) {
        open(gTopMenuDocument, L"곡 설명 파일을 열 수 없습니다.");
    } else if (command == topMenuChartPreview) {
        openChartPreviewWindow();
    } else if (command == topMenuChartDetails) {
        openChartInfoWindow();
    } else if (command == topMenuSongMemo) {
        toggleSongMemo();
    } else if (command >= topMenuBarModeFirst && command <= topMenuBarModeFirst + 2) {
        postSetting(ID_TOP_MENU_BAR, command - topMenuBarModeFirst); // saved and applied like the settings window's
    }
}

void openTopMenuReplay(int row);

LRESULT CALLBACK topMenuDropdownProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const bool submenu = window == gTopMenuReplayDropdown;
    const auto& entries = submenu ? gTopMenuReplayEntries : gTopMenuEntries;
    auto& hover = submenu ? gTopMenuReplayHover : gTopMenuItemHover;
    RECT client{};
    GetClientRect(window, &client);
    const auto entryAt = [&] {
        const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
            const RECT rect = topMenuEntryRect(entries, i, client.right);
            if (PtInRect(&rect, point)) return entries[static_cast<std::size_t>(i)].enabled ? i : -1;
        }
        return -1;
    };
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        const int entry = entryAt();
        if (!submenu) {
            if (entry >= 0 && entries[entry].command == topMenuShowReplays) openTopMenuReplay(entry);
            else closeTopMenuReplay();
        }
        if (entry != hover) {
            hover = entry;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        hover = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (const int entry = entryAt(); entry >= 0) {
            const int command = entries[static_cast<std::size_t>(entry)].command;
            if (command == topMenuShowReplays) {
                openTopMenuReplay(entry);
                return 0;
            }
            closeTopMenu();
            gTopMenuBarRevealed = false;
            syncTopMenuBar();
            PostMessageW(gWindow, WM_TOP_MENU_COMMAND, static_cast<WPARAM>(command), 0);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        fillRect(dc, client, uiBorder());
        fillRect(dc, {1, 0, client.right - 1, client.bottom - 1}, uiBackground());
        SetBkMode(dc, TRANSPARENT);
        const HGDIOBJ previous = SelectObject(dc, gSmallFont);
        for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
            const auto& entry = entries[static_cast<std::size_t>(i)];
            RECT rect = topMenuEntryRect(entries, i, client.right);
            if (entry.separated) fillRect(dc, {ui(10), rect.top - ui(5), client.right - ui(10), rect.top - ui(4)}, uiBorder());
            if (i == hover || (entry.command == topMenuShowReplays && IsWindowVisible(gTopMenuReplayDropdown)))
                fillRect(dc, {1, rect.top, client.right - 1, rect.bottom}, uiHover());
            SetTextColor(dc, entry.enabled ? uiForeground() : RGB(110, 110, 110));
            rect.left += ui(16);
            DrawTextW(dc, chartUiText(entry.label).c_str(), -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            rect.right -= ui(14);
            if (entry.command == topMenuShowReplays) DrawTextW(dc, L"›", -1, &rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            if (entry.checked) DrawTextW(dc, L"✓", -1, &rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        SelectObject(dc, previous);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HWND createTopMenuPopup(const wchar_t* className, WNDPROC procedure) {
    WNDCLASSW type{};
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = className;
    RegisterClassW(&type); // fails harmlessly once registered
    // Owned by the main window, so destroyed with it.
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    return CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, className, L"", WS_POPUP, 0, 0, 1, 1,
        gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
}

int topMenuDropdownWidth(HWND window, const std::vector<TopMenuEntry>& entries) {
    int width = ui(200); // or what the longest entry needs, with its margins and check mark
    const HDC dc = GetDC(window);
    const HGDIOBJ previous = SelectObject(dc, gSmallFont);
    for (const auto& entry : entries) {
        const auto label = chartUiText(entry.label);
        SIZE size{};
        GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &size);
        width = std::max(width, static_cast<int>(size.cx) + ui(50));
    }
    SelectObject(dc, previous);
    ReleaseDC(window, dc);
    return width;
}

void openTopMenuReplay(int row) {
    if (IsWindowVisible(gTopMenuReplayDropdown)) return;
    if (!IsWindow(gTopMenuReplayDropdown))
        gTopMenuReplayDropdown = createTopMenuPopup(L"SoluthmTopMenuDropdown", topMenuDropdownProc);
    if (!gTopMenuReplayDropdown) return;
    gTopMenuReplayEntries = topMenuEntries(topMenuPlay, true);
    RECT parent{};
    GetWindowRect(gTopMenuDropdown, &parent);
    const RECT item = topMenuEntryRect(gTopMenuEntries, row, parent.right - parent.left);
    const int width = topMenuDropdownWidth(gTopMenuReplayDropdown, gTopMenuReplayEntries);
    const int height = topMenuEntryRect(gTopMenuReplayEntries, static_cast<int>(gTopMenuReplayEntries.size()) - 1, width).bottom + ui(4);
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(gTopMenuDropdown, MONITOR_DEFAULTTONEAREST), &monitor);
    const auto work = monitor.rcWork;
    const LONG side = parent.right + width <= work.right ? parent.right : parent.left - width;
    const LONG x = std::clamp<LONG>(side, work.left, std::max(work.left, work.right - width));
    const LONG y = std::clamp<LONG>(parent.top + item.top - ui(4), work.top, std::max(work.top, work.bottom - height));
    SetWindowPos(gTopMenuReplayDropdown, HWND_TOP, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(gTopMenuReplayDropdown, nullptr, FALSE);
    InvalidateRect(gTopMenuDropdown, nullptr, FALSE);
}

void openTopMenu(int menu) {
    closeTopMenuReplay();
    if (!IsWindow(gTopMenuDropdown)) gTopMenuDropdown = createTopMenuPopup(L"SoluthmTopMenuDropdown", topMenuDropdownProc);
    if (!gTopMenuDropdown) return;
    gTopMenuEntries = topMenuEntries(menu, false);
    gTopMenuOpen = menu;
    gTopMenuItemHover = -1;
    const RECT button = topMenuBarItemRect(menu);
    const int width = topMenuDropdownWidth(gTopMenuDropdown, gTopMenuEntries);
    RECT bar{};
    GetClientRect(gTopMenuBarWindow, &bar);
    // The drop-down of the button at the right end ends with the bar instead of hanging past it.
    POINT origin{std::min<LONG>(button.left, bar.right - width), button.bottom};
    ClientToScreen(gTopMenuBarWindow, &origin);
    const int height = topMenuEntryRect(gTopMenuEntries, static_cast<int>(gTopMenuEntries.size()) - 1, width).bottom + ui(4);
    SetWindowPos(gTopMenuDropdown, HWND_TOP, origin.x, origin.y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(gTopMenuDropdown, nullptr, FALSE);
    InvalidateRect(gTopMenuBarWindow, nullptr, FALSE);
    SetTimer(gTopMenuBarWindow, ID_TOP_MENU_BAR_WATCH, 100, nullptr);
}

// Called for every posted message: a press or key anywhere else closes the open menu. True when the
// message was only meant to close it, so a click beside the menu does not also pick a song.
bool handleTopMenuMessage(const MSG& message) {
    if (gTopMenuOpen < 0) return false;
    switch (message.message) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        closeTopMenu();
        return message.wParam == VK_ESCAPE;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDBLCLK: case WM_MOUSEWHEEL:
        if (message.hwnd == gTopMenuBarWindow || message.hwnd == gTopMenuDropdown || message.hwnd == gTopMenuReplayDropdown) return false;
        closeTopMenu();
        return true;
    case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN:
        closeTopMenu();
        return false;
    }
    return false;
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
        for (int i = 0; i < static_cast<int>(topMenuTitles.size()); ++i) {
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
            // With a menu open, pointing at the other title switches to it.
            if (gTopMenuOpen >= 0 && item >= 0 && item != gTopMenuOpen) openTopMenu(item);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        if (const int item = itemAt(); item >= 0 && item != gTopMenuOpen) openTopMenu(item);
        else closeTopMenu();
        return 0;
    case WM_MOUSELEAVE: // only the highlight: the watch timer decides when an auto-hidden bar goes
        gTopMenuBarHover = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_TIMER: {
        if (wParam != ID_TOP_MENU_BAR_WATCH) return 0;
        // The song memo panel keeps the keyboard while the menu that closes it is open.
        if (const HWND front = GetForegroundWindow(); gTopMenuOpen >= 0 && front != gWindow &&
            (!gSongMemoWindow || front != gSongMemoWindow)) closeTopMenu();
        if (IsWindowVisible(gTopMenuReplayDropdown)) {
            POINT cursor{};
            RECT parent{}, replay{};
            if (GetCursorPos(&cursor) && GetWindowRect(gTopMenuDropdown, &parent) &&
                GetWindowRect(gTopMenuReplayDropdown, &replay) &&
                !PtInRect(&parent, cursor) && !PtInRect(&replay, cursor)) closeTopMenuReplay();
        }
        if (gTopMenuOpen >= 0) return 0; // an open menu keeps the bar up
        POINT cursor{};
        RECT bounds{};
        if (gTopMenuBarMode != soluthm::TopMenuBarMode::AutoHide) KillTimer(window, ID_TOP_MENU_BAR_WATCH);
        else if (GetCursorPos(&cursor) && GetWindowRect(window, &bounds) && !PtInRect(&bounds, cursor)) {
            gTopMenuBarRevealed = false;
            syncTopMenuBar();
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        fillRect(dc, client, uiBackground());
        fillRect(dc, {0, client.bottom - 1, client.right, client.bottom}, uiBorder());
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, uiForeground());
        const HGDIOBJ previous = SelectObject(dc, gSmallFont);
        for (int i = 0; i < static_cast<int>(topMenuTitles.size()); ++i) {
            RECT rect = topMenuBarItemRect(i);
            if (i == gTopMenuBarHover || i == gTopMenuOpen) fillRect(dc, rect, uiHover());
            DrawTextW(dc, chartUiText(topMenuTitles[static_cast<std::size_t>(i)]).c_str(), -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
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
        closeTopMenu();
        if (gTopMenuBarWindow && IsWindowVisible(gTopMenuBarWindow)) {
            gTopMenuBarHover = -1;
            KillTimer(gTopMenuBarWindow, ID_TOP_MENU_BAR_WATCH);
            ShowWindow(gTopMenuBarWindow, SW_HIDE);
        }
        return;
    }
    if (!IsWindow(gTopMenuBarWindow)) gTopMenuBarWindow = createTopMenuPopup(L"SoluthmTopMenuBar", topMenuBarProc);
    if (!gTopMenuBarWindow) return;
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{};
    ClientToScreen(gWindow, &origin);
    const RECT target{origin.x, origin.y, origin.x + client.right, origin.y + topMenuBarHeight()};
    RECT current{};
    GetWindowRect(gTopMenuBarWindow, &current);
    if (!EqualRect(&target, &current) || !IsWindowVisible(gTopMenuBarWindow)) {
        closeTopMenu(); // it would be left behind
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
