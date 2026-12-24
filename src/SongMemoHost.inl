// Song memos (the model and its file: SongMemo.h): a borderless panel over the select screen with the input and
// its post button, one line, and the selected song's memos, newest first. Opened from the chart menu; it stays
// up and follows the selection. An owned popup like the menu bar, because the game's DirectComposition visual
// would cover a child window. Unlike the bar it takes the keyboard, so PlayerLoop hands its messages past every
// game shortcut.
constexpr std::size_t songMemoDraftLimit = 32;

bms::SongMemoStore gSongMemos;
bool gSongMemosLoaded = false;
HWND gSongMemoEdit{};
HFONT gSongMemoFont{}, gSongMemoIconFont{};
int gSongMemoFontHeight{};
std::wstring gSongMemoSong;                 // the song shown (the path of its first chart), or empty
std::set<std::string> gSongMemoKeys;        // every key of its charts
std::vector<std::string> gSongMemoPostKeys; // what a post records, the chart under the cursor first
std::vector<std::pair<std::wstring, std::wstring>> gSongMemoDrafts; // unposted input by song, oldest first
std::optional<POINT> gSongMemoOffset;       // where it was dragged to in the game window, for this run
std::optional<POINT> gSongMemoDrag;         // the cursor within the panel while it is dragged
std::vector<std::pair<RECT, std::uint64_t>> gSongMemoRows; // memos on screen, for the right click
int gSongMemoScroll{}, gSongMemoDivider{};
bool gSongMemoAsking = false;               // a message box of the panel is up
bool gSongMemoEscape = false;

std::filesystem::path songMemoFile() { return favoritesFile().parent_path() / L"song-memos.txt"; }
bms::SongMemoStore& songMemoStore() {
    // A file that could not be read is tried again.
    if (!gSongMemosLoaded || !gSongMemos.readable()) { gSongMemos.load(songMemoFile()); gSongMemosLoaded = true; }
    return gSongMemos;
}

std::wstring songMemoInput() {
    if (!gSongMemoEdit) return {};
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(gSongMemoEdit)), L'\0');
    if (!text.empty()) text.resize(static_cast<std::size_t>(GetWindowTextW(gSongMemoEdit, text.data(), static_cast<int>(text.size()) + 1)));
    return text;
}

int songMemoPadding() { return ui(12); }
RECT songMemoButtonRect() {
    RECT client{};
    GetClientRect(gSongMemoWindow, &client);
    const int pad = songMemoPadding(), size = ui(28);
    return {client.right - pad - size, pad, client.right - pad, pad + size};
}

int songMemoLineHeight() {
    const HDC dc = GetDC(gSongMemoWindow);
    const HGDIOBJ previous = SelectObject(dc, gSongMemoFont);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, previous);
    ReleaseDC(gSongMemoWindow, dc);
    return std::max(1, static_cast<int>(metrics.tmHeight));
}

// The input is as tall as its lines, up to a part of the panel; the line and the memos follow it.
void layoutSongMemo() {
    if (!gSongMemoEdit) return;
    RECT client{};
    GetClientRect(gSongMemoWindow, &client);
    const RECT button = songMemoButtonRect();
    const int pad = songMemoPadding(), line = songMemoLineHeight();
    const int top = pad + std::max(0, static_cast<int>(button.bottom - button.top) - line) / 2;
    const int width = std::max(1, static_cast<int>(button.left) - pad * 2);
    const int most = std::max(1, std::min(8, static_cast<int>(client.bottom) / 2 / line));
    RECT current{};
    GetClientRect(gSongMemoEdit, &current);
    // The width first: it decides where the lines wrap.
    SetWindowPos(gSongMemoEdit, nullptr, pad, top, width, std::max(line, static_cast<int>(current.bottom)), SWP_NOZORDER | SWP_NOACTIVATE);
    const int lines = static_cast<int>(SendMessageW(gSongMemoEdit, EM_GETLINECOUNT, 0, 0));
    const int height = std::clamp(lines, 1, most) * line;
    SetWindowPos(gSongMemoEdit, nullptr, pad, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    // A box that just grew had already scrolled its first line away.
    if (lines <= most) SendMessageW(gSongMemoEdit, EM_LINESCROLL, 0, -lines);
    else SendMessageW(gSongMemoEdit, EM_SCROLLCARET, 0, 0);
    gSongMemoDivider = std::max(top + height, static_cast<int>(button.bottom)) + pad;
    InvalidateRect(gSongMemoWindow, nullptr, FALSE);
}

void updateSongMemoFonts() {
    const int height = ui(16);
    if (height == gSongMemoFontHeight && gSongMemoFont) return;
    const auto make = [height](const wchar_t* face) {
        return CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    };
    const HFONT text = make(L"Segoe UI"), icon = make(L"Segoe MDL2 Assets");
    SendMessageW(gSongMemoEdit, WM_SETFONT, reinterpret_cast<WPARAM>(text), TRUE);
    if (gSongMemoFont) DeleteObject(gSongMemoFont);
    if (gSongMemoIconFont) DeleteObject(gSongMemoIconFont);
    gSongMemoFont = text;
    gSongMemoIconFont = icon;
    gSongMemoFontHeight = height;
    layoutSongMemo();
}

void keepSongMemoDraft() {
    if (gSongMemoSong.empty()) return;
    std::erase_if(gSongMemoDrafts, [](const auto& draft) { return draft.first == gSongMemoSong; });
    auto text = songMemoInput();
    if (text.empty()) return;
    gSongMemoDrafts.emplace_back(gSongMemoSong, std::move(text));
    if (gSongMemoDrafts.size() > songMemoDraftLimit) gSongMemoDrafts.erase(gSongMemoDrafts.begin());
}

#ifdef BMS_ENABLE_SKIN_BINDINGS
// For skins: the newest memo of the song at this row, and how many it has. Looked up again only when the row's
// chart or the store changes, and the file is read once here (not again every frame when it cannot be read).
void captureSongMemoSkinData(soluthm::skin::SkinDataProvider& provider, int index) {
    static std::wstring song, newest;
    static std::uint64_t revision{};
    static std::size_t count{};
    if (!gSongMemosLoaded) songMemoStore();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) {
        song.clear(); newest.clear(); count = 0;
    } else if (const std::wstring& identity = gCharts[static_cast<std::size_t>(index)].path.native();
               identity != song || revision != gSongMemos.revision()) {
        song = identity;
        revision = gSongMemos.revision();
        std::set<std::string> keys;
        const auto add = [&keys](const bms::Chart& chart) {
            for (auto key : {bms::FavoriteSet::key("sha256:", chart.sha256), bms::FavoriteSet::key("md5:", chart.md5)})
                if (!key.empty()) keys.insert(std::move(key));
        };
        add(gCharts[static_cast<std::size_t>(index)]);
        if (const auto* siblings = songSiblings(index))
            for (const auto other : siblings->charts) if (other < gCharts.size()) add(gCharts[other]);
        const auto found = gSongMemos.find(keys);
        count = found.size();
        newest = found.empty() ? std::wstring() : found.front()->text;
        std::replace(newest.begin(), newest.end(), L'\n', L' ');
    }
    using soluthm::skin::BindingId;
    provider.setWide(BindingId::SelectMemo, newest);
    provider.set(BindingId::SelectHasMemo, count != 0);
    provider.set(BindingId::SelectMemoCount, static_cast<std::int64_t>(count));
}
#endif

// A song is all of its charts, so any difficulty under the cursor shows the same memos.
void showSongMemoSong(int index) {
    const auto* song = songSiblings(index);
    const auto first = song && !song->charts.empty() && song->charts.front() < gCharts.size()
        ? song->charts.front() : static_cast<std::size_t>(index);
    const std::wstring& identity = gCharts[first].path.native();
    if (identity == gSongMemoSong) return;
    keepSongMemoDraft();
    gSongMemoSong = identity;
    gSongMemoKeys.clear();
    gSongMemoPostKeys.clear();
    const auto add = [](const bms::Chart& chart) {
        const auto sha = bms::FavoriteSet::key("sha256:", chart.sha256), md5 = bms::FavoriteSet::key("md5:", chart.md5);
        if (!sha.empty()) gSongMemoKeys.insert(sha);
        if (!md5.empty()) gSongMemoKeys.insert(md5);
        if (const auto& chosen = sha.empty() ? md5 : sha; !chosen.empty()) gSongMemoPostKeys.push_back(chosen);
    };
    add(gCharts[static_cast<std::size_t>(index)]);
    if (song) for (const auto other : song->charts)
        if (other != static_cast<std::size_t>(index) && other < gCharts.size()) add(gCharts[other]);
    songMemoStore();
    gSongMemoScroll = 0;
    const auto draft = std::find_if(gSongMemoDrafts.begin(), gSongMemoDrafts.end(),
        [](const auto& item) { return item.first == gSongMemoSong; });
    SetWindowTextW(gSongMemoEdit, draft == gSongMemoDrafts.end() ? L"" : draft->second.c_str());
    layoutSongMemo();
}

// The game window is held while the box is up, so the song under the panel cannot change or start.
int askSongMemo(const std::wstring& text, UINT flags) {
    gSongMemoAsking = true;
    releaseControls();
    const bool enabled = IsWindowEnabled(gWindow) != FALSE;
    EnableWindow(gWindow, FALSE);
    const int answer = MessageBoxW(gSongMemoWindow, text.c_str(), L"Soluthm", flags);
    if (enabled && IsWindow(gWindow)) EnableWindow(gWindow, TRUE);
    gSongMemoAsking = false;
    return answer;
}

void reportSongMemoFailure(bms::SongMemoStore::Result result) {
    using Result = bms::SongMemoStore::Result;
    if (result == Result::Saved || result == Result::Empty) return;
    std::wstring text = chartUiText(
        result == Result::NoChart ? L"이 곡은 채보 해시를 알 수 없어 메모를 남길 수 없습니다."
        : result == Result::TooLong ? L"메모는 4,000자까지 쓸 수 있습니다."
        : result == Result::Full ? L"메모를 더 저장할 수 없습니다. 필요 없는 메모를 지워 주세요."
        : result == Result::Unreadable ? L"메모 파일을 읽을 수 없어 저장하지 않았습니다."
        : L"메모를 저장하지 못했습니다.");
    if (result == Result::Unreadable) text += L"\n" + songMemoFile().wstring();
    askSongMemo(text, MB_OK | MB_ICONWARNING);
}

void postSongMemo() {
    if (!gSongMemoEdit || gSongMemoSong.empty()) return;
    // A syllable still being composed belongs to the memo.
    if (const HIMC context = ImmGetContext(gSongMemoEdit)) {
        ImmNotifyIME(context, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
        ImmReleaseContext(gSongMemoEdit, context);
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char time[32]{};
    sprintf_s(time, "%04u-%02u-%02u %02u:%02u:%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    const auto result = songMemoStore().post(gSongMemoPostKeys, time, songMemoInput());
    if (result == bms::SongMemoStore::Result::Saved) {
        SetWindowTextW(gSongMemoEdit, L""); // a multiline box sends no EN_CHANGE for this
        keepSongMemoDraft();
        gSongMemoScroll = 0;
        layoutSongMemo();
        InvalidateRect(gWindow, nullptr, FALSE); // skins show the memo too
    }
    reportSongMemoFailure(result);
    if (gSongMemoEdit) SetFocus(gSongMemoEdit);
}

void removeSongMemo(std::uint64_t id) {
    if (askSongMemo(chartUiText(L"이 메모를 삭제할까요?"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    reportSongMemoFailure(songMemoStore().remove(id));
    InvalidateRect(gWindow, nullptr, FALSE);
    if (!gSongMemoWindow) return;
    InvalidateRect(gSongMemoWindow, nullptr, FALSE);
    SetFocus(gSongMemoEdit);
}

void paintSongMemo(HDC dc, const RECT& client) {
    fillRect(dc, client, uiBackground());
    SetBkMode(dc, TRANSPARENT);
    const HGDIOBJ previous = SelectObject(dc, gSongMemoIconFont);
    RECT button = songMemoButtonRect();
    SetTextColor(dc, GetWindowTextLengthW(gSongMemoEdit) ? uiForeground() : RGB(110, 110, 110));
    DrawTextW(dc, L"\xE70F", -1, &button, DT_CENTER | DT_VCENTER | DT_SINGLELINE); // the pencil
    const int pad = songMemoPadding(), left = pad, right = client.right - pad;
    fillRect(dc, {left, gSongMemoDivider, right, gSongMemoDivider + 1}, uiBorder());

    SelectObject(dc, gSongMemoFont);
    constexpr UINT format = DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL | DT_EXPANDTABS | DT_NOPREFIX;
    std::vector<const bms::SongMemo*> memos = gSongMemos.find(gSongMemoKeys);
    std::vector<int> heights;
    heights.reserve(memos.size());
    const int line = songMemoLineHeight(), gap = ui(14);
    int content = 0;
    for (const auto* memo : memos) {
        RECT measured{left, 0, right, 0};
        DrawTextW(dc, memo->text.c_str(), -1, &measured, format | DT_CALCRECT);
        heights.push_back(line + ui(2) + static_cast<int>(measured.bottom));
        content += heights.back() + gap;
    }
    const int listTop = gSongMemoDivider + 1;
    gSongMemoScroll = std::clamp(gSongMemoScroll, 0, std::max(0, content + pad - static_cast<int>(client.bottom - listTop)));
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, 0, listTop, client.right, client.bottom);
    gSongMemoRows.clear();
    int top = listTop + pad - gSongMemoScroll;
    if (!gSongMemos.readable()) {
        const auto text = chartUiText(L"메모 파일을 읽을 수 없습니다.");
        RECT message{left, top, right, client.bottom};
        SetTextColor(dc, uiMuted());
        DrawTextW(dc, text.c_str(), -1, &message, format);
    }
    for (std::size_t i = 0; i < memos.size(); ++i) {
        const int bottom = top + heights[i];
        if (bottom > listTop && top < client.bottom) {
            const std::wstring date(memos[i]->time.begin(), memos[i]->time.begin() + 10);
            RECT title{left, top, right, top + line};
            SetTextColor(dc, uiMuted());
            DrawTextW(dc, date.c_str(), -1, &title, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
            RECT body{left, top + line + ui(2), right, bottom};
            SetTextColor(dc, uiForeground());
            DrawTextW(dc, memos[i]->text.c_str(), -1, &body, format);
            gSongMemoRows.push_back({RECT{0, top, client.right, bottom}, memos[i]->id});
        }
        top = bottom + gap;
    }
    RestoreDC(dc, saved);
    SelectObject(dc, previous);
}

void closeSongMemo() {
    if (!gSongMemoOpen) return;
    gSongMemoOpen = false;
    keepSongMemoDraft();
    gSongMemoSong.clear();
    if (gSongMemoWindow) ShowWindow(gSongMemoWindow, SW_HIDE);
    focusBrowseInput(true);
}

LRESULT CALLBACK songMemoEditProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    // Esc closes on release: held, it would go on to the game window's hold-to-quit.
    if (message == WM_KEYDOWN && wParam == VK_ESCAPE) { gSongMemoEscape = true; return 0; }
    if (message == WM_KEYUP && wParam == VK_ESCAPE) { if (std::exchange(gSongMemoEscape, false)) closeSongMemo(); return 0; }
    if (message == WM_CHAR && wParam == VK_ESCAPE) return 0;
    if (message == WM_KILLFOCUS) gSongMemoEscape = false;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, songMemoEditProc, id);
    return DefSubclassProc(window, message, wParam, lParam);
}

LRESULT CALLBACK songMemoProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    switch (message) {
    case WM_SETFOCUS:
        if (gSongMemoEdit) SetFocus(gSongMemoEdit);
        return 0;
    case WM_SIZE:
        layoutSongMemo();
        return 0;
    case WM_COMMAND:
        if (gSongMemoEdit && reinterpret_cast<HWND>(lParam) == gSongMemoEdit && HIWORD(wParam) == EN_CHANGE) layoutSongMemo();
        return 0;
    case WM_CTLCOLOREDIT: {
        const HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, uiForeground());
        SetBkColor(dc, uiBackground());
        return reinterpret_cast<LRESULT>(uiBrush());
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        HDC composed{};
        const HPAINTBUFFER buffer = BeginBufferedPaint(dc, &client, BPBF_COMPATIBLEBITMAP, nullptr, &composed);
        paintSongMemo(buffer ? composed : dc, client);
        if (buffer) EndBufferedPaint(buffer, TRUE);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_SETCURSOR:
        if (reinterpret_cast<HWND>(wParam) == window && LOWORD(lParam) == HTCLIENT) {
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(window, &cursor);
            const RECT button = songMemoButtonRect();
            if (PtInRect(&button, cursor)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        }
        break;
    case WM_LBUTTONDOWN: {
        const RECT button = songMemoButtonRect();
        if (PtInRect(&button, point)) postSongMemo();
        else { gSongMemoDrag = point; SetCapture(window); } // any bare spot drags the panel
        return 0;
    }
    case WM_MOUSEMOVE:
        if (gSongMemoDrag) {
            POINT cursor{}, origin{};
            GetCursorPos(&cursor);
            ClientToScreen(gWindow, &origin);
            gSongMemoOffset = POINT{cursor.x - gSongMemoDrag->x - origin.x, cursor.y - gSongMemoDrag->y - origin.y};
            syncSongMemoWindow();
        }
        return 0;
    case WM_LBUTTONUP:
        if (gSongMemoDrag) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        gSongMemoDrag.reset();
        return 0;
    case WM_RBUTTONUP:
        if (point.y > gSongMemoDivider)
            for (const auto& [rect, id] : gSongMemoRows)
                if (PtInRect(&rect, point)) { removeSongMemo(id); break; } // the list is redrawn behind the box
        return 0;
    case WM_MOUSEWHEEL:
        gSongMemoScroll = std::max(0, gSongMemoScroll - GET_WHEEL_DELTA_WPARAM(wParam) * ui(60) / WHEEL_DELTA);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_CLOSE:
        closeSongMemo();
        return 0;
    case WM_DESTROY: // with the game window
        gSongMemoWindow = gSongMemoEdit = nullptr;
        gSongMemoOpen = false;
        gSongMemoSong.clear();
        if (gSongMemoFont) DeleteObject(gSongMemoFont);
        if (gSongMemoIconFont) DeleteObject(gSongMemoIconFont);
        gSongMemoFont = gSongMemoIconFont = nullptr;
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool createSongMemoWindow() {
    if (gSongMemoWindow) return true;
    WNDCLASSW type{};
    type.lpfnWndProc = songMemoProc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = L"SoluthmSongMemo";
    RegisterClassW(&type); // fails harmlessly once registered
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    gSongMemoWindow = CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1,
        gWindow, nullptr, type.hInstance, nullptr);
    if (!gSongMemoWindow) return false;
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND; // a plain rectangle
    DwmSetWindowAttribute(gSongMemoWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    gSongMemoEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL, 0, 0, 1, 1,
        gSongMemoWindow, nullptr, type.hInstance, nullptr);
    if (!gSongMemoEdit) { DestroyWindow(gSongMemoWindow); return false; }
    SetWindowSubclass(gSongMemoEdit, songMemoEditProc, 1, 0);
    SendMessageW(gSongMemoEdit, EM_SETLIMITTEXT, bms::SongMemoStore::maxTextLength, 0);
    return true;
}

// Shows, places, hides or refills the panel for the current screen and selection. Called once a loop and when
// the game window moves, so it costs next to nothing while nothing changed, and nothing at all in a play.
void syncSongMemoWindow() {
    if (!gSongMemoOpen || gSongMemoAsking || !gWindow) return;
    const bool available = !gPlaying && !gShowingResult && !gSettingsWindow && !gSongInfoVisible && topMenuBarAvailable();
    const int index = available ? chartWindowIndex() : -1; // folder rows have no song
    if (index < 0) {
        if (gSongMemoWindow && IsWindowVisible(gSongMemoWindow)) {
            // A play started from the menu while typing: hand the keyboard to the game first, or Windows may
            // pick another program and the song would wait or stop as if the player had left.
            if (GetForegroundWindow() == gSongMemoWindow && IsWindowEnabled(gWindow)) {
                SetForegroundWindow(gWindow);
                SetFocus(gWindow);
                focusBrowseInput(); // on the select screen the list takes it
            }
            ShowWindow(gSongMemoWindow, SW_HIDE);
        }
        return;
    }
    if (!createSongMemoWindow()) { gSongMemoOpen = false; return; }
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{};
    ClientToScreen(gWindow, &origin);
    const int margin = ui(16), top = topMenuBarHeight() + margin; // clear of the menu bar, shown or not
    const int width = std::min(ui(360), std::max(1, static_cast<int>(client.right) - margin * 2));
    const int height = std::min(ui(520), std::max(1, static_cast<int>(client.bottom) - top - margin));
    const POINT offset = gSongMemoOffset.value_or(POINT{client.right - width - margin, top});
    const int x = origin.x + std::clamp(static_cast<int>(offset.x), 0, std::max(0, static_cast<int>(client.right) - width));
    const int y = origin.y + std::clamp(static_cast<int>(offset.y), 0, std::max(0, static_cast<int>(client.bottom) - height));
    const RECT target{x, y, x + width, y + height};
    RECT current{};
    GetWindowRect(gSongMemoWindow, &current);
    const bool visible = IsWindowVisible(gSongMemoWindow) != FALSE;
    // Already up: keep its place in the order, under an open menu.
    if (!visible || !EqualRect(&target, &current))
        SetWindowPos(gSongMemoWindow, HWND_TOP, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW | (visible ? SWP_NOZORDER : 0));
    updateSongMemoFonts(); // once the panel has its size, so the input is never laid out in a sliver
    showSongMemoSong(index);
}

void toggleSongMemo() {
    if (gSongMemoOpen) { closeSongMemo(); return; }
    if (chartWindowIndex() < 0) return;
    gSongMemoOpen = true;
    syncSongMemoWindow();
    if (!gSongMemoWindow || !IsWindowVisible(gSongMemoWindow)) return;
    releaseControls(); // the panel takes the keyboard
    SetForegroundWindow(gSongMemoWindow);
    SetFocus(gSongMemoEdit);
}

// The menu bar and the memo are owned popups, not children of the game window, so a new theme repaints them here.
void repaintThemedPopups() {
    for (HWND popup : {gTopMenuBarWindow, gSongMemoWindow})
        if (popup) RedrawWindow(popup, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
