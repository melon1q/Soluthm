// The window behind the menu bar's "chart details": the selected chart's figures, gathered once when it
// opens so a library refresh behind it cannot change what it points at. Like the settings window it
// disables the game window while it is up.
struct ChartInfoRow { std::wstring label, value; };
struct ChartInfoSection { std::wstring title; std::vector<ChartInfoRow> rows; };
std::array<std::vector<ChartInfoSection>, 3> gChartInfo; // left column, right column, full width below
bool gChartHistoryVisible{};
WPARAM gChartHistoryRequest{};

// The chart the chart windows are about, or -1 on a row without one.
int chartWindowIndex() {
    const int index = gShowingResult ? gActiveChartIndex : selectedIndex();
    return index >= 0 && index < static_cast<int>(gCharts.size()) ? index : -1;
}

std::wstring chartTime(double seconds) {
    const int whole = static_cast<int>(std::clamp(seconds, 0.0, 1e6));
    const auto rest = std::to_wstring(whole % 60);
    return std::to_wstring(whole / 60) + (rest.size() < 2 ? L":0" : L":") + rest;
}

std::array<std::vector<ChartInfoSection>, 3> gatherChartInfo(std::size_t index) {
    // Parsed again for every figure; the library keeps only what the list shows.
    const auto path = gCharts[index].path;
    const auto parsed = bms::BmsParser(false, 0, false).parse(path);
    const auto& chart = parsed.chart;
    if (chart.notes.empty() && chart.title.empty()) throw std::runtime_error("unreadable chart");

    const auto text = [](std::wstring value) {
        if (value.size() > 200) value = value.substr(0, 200) + L"…";
        return value.empty() ? std::wstring(L"-") : value;
    };
    const auto count = [](std::size_t value) { return std::to_wstring(value); };

    std::array<std::size_t, 4> notes{}; // key, key long, scratch, scratch long
    for (const auto& note : chart.notes) {
        const bool scratch = chart.mode != bms::ChartMode::PopnNine && note.lane % 8 == 0;
        ++notes[static_cast<std::size_t>(scratch ? note.longNote() ? 3 : 2 : note.longNote() ? 1 : 0)];
    }
    const auto tempo = calculateChartTempoSummary(chart);
    const auto density = bms::noteDensity(chart);

    constexpr const wchar_t* difficulties[]{L"BEGINNER", L"NORMAL", L"HYPER", L"ANOTHER", L"INSANE"};
    constexpr const wchar_t* ranks[]{L"VERY HARD", L"HARD", L"NORMAL", L"EASY", L"VERY EASY"};
    std::wstring rank = chart.extendedRank > 0 ? L"#DEFEXRANK " + chartNumber(chart.extendedRank)
        : std::wstring(ranks[std::clamp(chart.rank, 0, 4)]) + (chart.rankDefaulted ? L" " + chartUiText(L"(기본값)") : L"");

    ChartInfoSection song{L"곡", {{L"제목", text(chart.title)}, {L"부제", text(chart.subtitle)},
        {L"아티스트", text(chart.artist)}, {L"부아티스트", text(chart.subartist)}, {L"장르", text(chart.genre)},
        {L"코멘트", text(chart.comment)}}};
    ChartInfoSection play{L"채보", {{L"키 모드", chartUiText(bms::BmsParser::modeLabel(chart.mode))}, {L"레벨", text(chart.playLevel)},
        {L"난이도", chart.difficulty >= 1 && chart.difficulty <= 5 ? difficulties[chart.difficulty - 1] : L"-"},
        {L"판정 랭크", rank}, {L"TOTAL", chart.total >= 0 ? chartNumber(chart.total) : chartUiText(L"미지정")},
        {L"LN 방식", chart.longNoteMode == bms::LongNoteMode::HCN ? L"HCN" : chart.longNoteMode == bms::LongNoteMode::CN ? L"CN" : L"LN"},
        {L"길이", chartTime(chart.durationSeconds)}}};
    if (!chart.randomSelections.empty()) play.rows.push_back({L"RANDOM", chartUiText(L"분기 채보: 한 가지 분기 기준")});

    ChartInfoSection bpm{L"BPM", {{L"시작", chartNumber(chart.initialBpm)}, {L"주 BPM", chartNumber(tempo.mainBpm)},
        {L"범위", chartNumber(tempo.minBpm) + L" – " + chartNumber(tempo.maxBpm)}, {L"STOP", count(chart.stops.size())}}};
    ChartInfoSection note{L"노트", {{L"전체", count(chart.notes.size())}, {L"일반 / 롱", count(notes[0]) + L" / " + count(notes[1])},
        {L"스크래치", count(notes[2]) + L" / " + chartUiText(L"롱") + L" " + count(notes[3])}, {L"지뢰", count(chart.mines.size())},
        {L"밀도", chartUiText(L"평균") + L" " + number(density.average, 2) + L" · " + chartUiText(L"최대") + L" " + number(density.peak, 0) + L" · " + chartUiText(L"종반") + L" " + number(density.end, 2)}}};
    ChartInfoSection record{L"내 기록", {}};
    if (const auto* best = playRecordForChart(index)) {
        const auto optional = [](const std::optional<int>& value) { return value ? std::to_wstring(*value) : std::wstring(L"-"); };
        record.rows = {{L"클리어", chartUiText(best->cleared ? L"클리어함" : L"미클리어")}, {L"BEST EX", optional(best->bestExScore)},
            {L"최소 BP", optional(best->minMissCount)}, {L"최대 콤보", std::to_wstring(best->maxCombo)},
            {L"플레이", optional(best->playCount)}};
    } else {
        record.rows = {{L"기록", chartUiText(L"기록 없음")}};
    }
    ChartInfoSection file{L"파일", {{L"경로", path.wstring()}, {L"MD5", text(chart.md5)}, {L"SHA-256", text(chart.sha256)}}};
    for (auto* section : {&song, &play, &bpm, &note, &record, &file}) {
        section->title = chartUiText(section->title);
        for (auto& row : section->rows) row.label = chartUiText(row.label);
    }
    return {std::vector<ChartInfoSection>{std::move(song), std::move(play)},
            std::vector<ChartInfoSection>{std::move(bpm), std::move(note), std::move(record)},
            std::vector<ChartInfoSection>{std::move(file)}};
}

// Draws the sections into a client area of the given width, or only measures them; returns the height used.
int layoutChartInfo(HDC dc, int width, bool draw) {
    const int margin = ui(20), gap = ui(24), column = (width - margin * 2 - gap) / 2;
    int labelWidth = 0;
    SelectObject(dc, gSmallFont);
    for (const auto& part : gChartInfo) for (const auto& section : part) for (const auto& row : section.rows) {
        SIZE size{};
        GetTextExtentPoint32W(dc, row.label.c_str(), static_cast<int>(row.label.size()), &size);
        labelWidth = std::max(labelWidth, static_cast<int>(size.cx) + ui(14));
    }
    const auto sections = [&](const std::vector<ChartInfoSection>& list, int left, int sectionWidth, int top) {
        for (const auto& section : list) {
            SelectObject(dc, gFont);
            RECT title{left, top, left + sectionWidth, top + ui(28)};
            SetTextColor(dc, RGB(255, 255, 255));
            if (draw) {
                DrawTextW(dc, section.title.c_str(), -1, &title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                fillRect(dc, {left, title.bottom + ui(2), left + sectionWidth, title.bottom + ui(3)}, RGB(0x3a, 0x3a, 0x3a));
            }
            top = title.bottom + ui(8);
            SelectObject(dc, gSmallFont);
            for (const auto& row : section.rows) {
                constexpr UINT format = DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX;
                RECT value{left + labelWidth, top, left + sectionWidth, top};
                DrawTextW(dc, row.value.c_str(), -1, &value, format | DT_CALCRECT);
                value.right = left + sectionWidth;
                if (draw) {
                    RECT label{left, top, left + labelWidth, value.bottom};
                    SetTextColor(dc, RGB(150, 150, 150));
                    DrawTextW(dc, row.label.c_str(), -1, &label, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
                    SetTextColor(dc, RGB(218, 228, 240));
                    DrawTextW(dc, row.value.c_str(), -1, &value, format);
                }
                top = value.bottom + ui(5);
            }
            top += ui(12);
        }
        return top;
    };
    const int left = sections(gChartInfo[0], margin, column, ui(14));
    const int right = sections(gChartInfo[1], margin + column + gap, column, ui(14));
    return sections(gChartInfo[2], margin, width - margin * 2, std::max(left, right));
}

void closeChartWindow() {
    if (!gChartWindow) return;
    EnableWindow(gWindow, TRUE); // first, so the game window can take the keyboard back
    DestroyWindow(gChartWindow);
    SetFocus(gWindow);
}

LRESULT CALLBACK chartInfoProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    // On release: a press would leave the key's repeat to the game window.
    case WM_KEYUP:
        if (wParam == VK_ESCAPE) closeChartWindow();
        return 0;
    case WM_CLOSE:
        closeChartWindow();
        return 0;
    case WM_DESTROY:
        gChartWindow = nullptr;
        gChartHistoryVisible = false;
        gChartInfo = {};
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        fillRect(dc, client, RGB(0x22, 0x22, 0x22));
        SetBkMode(dc, TRANSPARENT);
        const HGDIOBJ previous = SelectObject(dc, gFont);
        layoutChartInfo(dc, client.right, true);
        SelectObject(dc, previous);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// Opens one of the chart windows over the middle of the game window, with a client area of the given size
// where the screen has room for it. Height 0 asks for most of the screen. Only one is open at a time.
void createChartWindow(const wchar_t* className, WNDPROC procedure, const std::wstring& title, int clientWidth, int clientHeight) {
    WNDCLASSW type{};
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = className;
    RegisterClassW(&type); // fails harmlessly once registered

    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    const int workWidth = work.right - work.left, workHeight = work.bottom - work.top;
    constexpr DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU, extended = WS_EX_DLGMODALFRAME;
    RECT bounds{0, 0, clientWidth, clientHeight};
    AdjustWindowRectExForDpi(&bounds, style, FALSE, extended, GetDpiForWindow(gWindow));
    const int width = std::min(static_cast<int>(bounds.right - bounds.left), workWidth);
    const int height = clientHeight ? std::min(static_cast<int>(bounds.bottom - bounds.top), workHeight) : workHeight * 9 / 10;
    RECT owner{};
    GetWindowRect(gWindow, &owner);
    const int x = std::clamp(static_cast<int>((owner.left + owner.right - width) / 2), static_cast<int>(work.left), static_cast<int>(work.right) - width);
    const int y = std::clamp(static_cast<int>((owner.top + owner.bottom - height) / 2), static_cast<int>(work.top), static_cast<int>(work.bottom) - height);

    releaseControls(); // the window takes the keyboard
    gChartWindow = CreateWindowExW(extended, className, title.c_str(), style, x, y, width, height,
        gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!gChartWindow) return;
    const BOOL darkCaption = TRUE;
    DwmSetWindowAttribute(gChartWindow, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkCaption, sizeof(darkCaption));
    EnableWindow(gWindow, FALSE);
    ShowWindow(gChartWindow, SW_SHOW);
    SetFocus(gChartWindow);
}

void openChartHistoryWindow() {
    const int index = chartWindowIndex();
    if (gChartWindow || index < 0) return;
    const auto title = chartUiText(L"플레이 기록") + L" - " + gCharts[index].title;
    gChartInfo = {};
    gChartInfo[2].push_back({chartUiText(L"최근 플레이"), {{L"", chartUiText(L"기록 없음")}}});
    createChartWindow(L"SoluthmChartInfo", chartInfoProc, title, ui(640), ui(335));
    if (!gChartWindow) return;
    gChartHistoryVisible = true;
    if (!++gChartHistoryRequest) ++gChartHistoryRequest;
    historyRequestChartText(static_cast<size_t>(index), gChartHistoryRequest);
}

void setChartHistoryText(WPARAM request, const std::wstring& text) {
    if (!gChartHistoryVisible || request != gChartHistoryRequest || !gChartWindow) return;
    gChartInfo[2].front().rows.front().value = text == L"기록 없음" ? chartUiText(L"기록 없음") : text;
    InvalidateRect(gChartWindow, nullptr, FALSE);
}

void openChartInfoWindow() {
    const int index = chartWindowIndex();
    if (gChartWindow || index < 0) return;
    try {
        gChartInfo = gatherChartInfo(static_cast<std::size_t>(index));
    } catch (const std::exception&) {
        setStatus(chartUiText(L"채보 정보를 읽을 수 없습니다. 파일 경로와 채보를 확인하세요."));
        return;
    }
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const int width = ui(860);
    const HDC screen = GetDC(gWindow);
    const HGDIOBJ previous = SelectObject(screen, gFont);
    const int height = layoutChartInfo(screen, width, false);
    SelectObject(screen, previous);
    ReleaseDC(gWindow, screen);
    createChartWindow(L"SoluthmChartInfo", chartInfoProc, chartUiText(L"채보 상세 정보"), width, height);
}
