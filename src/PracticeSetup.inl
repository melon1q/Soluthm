// Included into Main.cpp: the practice setup screen (beatoraja's practice rows and note graph). It is a
// borderless window over the game window; PracticeMode.h owns the values and rules.

namespace practice_screen {
// Layout in a 1280x720 design that is scaled to the window.
constexpr int width = 1280, height = 720, rowLeft = 48, rowRight = 608, rowTop = 128, rowStep = 38, rowHeight = 34, valueLeft = 300;
constexpr RECT graph{640, 128, 1232, 540}, backButton{48, 656, 248, 700}, startButton{1032, 656, 1232, 700};
struct View { double scale; int x, y; };
View view(HWND window) {
    RECT client{}; GetClientRect(window, &client);
    const double scale = std::max(0.1, std::min(client.right / static_cast<double>(width), client.bottom / static_cast<double>(height)));
    return {scale, static_cast<int>((client.right - width * scale) / 2), static_cast<int>((client.bottom - height * scale) / 2)};
}
}

// Notes of each chart second: keys, scratch, long notes, mines.
std::vector<std::array<int, 4>> practiceNoteBuckets(const bms::Chart& chart) {
    std::vector<std::array<int, 4>> buckets;
    const auto count = [&](double seconds, size_t kind) {
        if (!(seconds >= 0) || seconds >= 36000) return;
        const auto second = static_cast<size_t>(seconds);
        if (buckets.size() <= second) buckets.resize(second + 1);
        ++buckets[second][kind];
    };
    for (const auto& note : chart.notes) count(note.timeSeconds, note.longNote() ? 2 : bms::isScratchLane(chart, note.lane) ? 1 : 0);
    for (const auto& mine : chart.mines) count(mine.timeSeconds, 3);
    return buckets;
}

void savePracticeSettings() {
    if (gSettingsFile.empty() || gPracticePresetSection.empty()) return;
    gPractice.save([](const wchar_t* key, const std::wstring& value) {
        WritePrivateProfileStringW(gPracticePresetSection.c_str(), key, value.empty() ? nullptr : value.c_str(), gSettingsFile.c_str());
    });
}

// The song preview follows the section and speed rows; the others stay quiet.
void previewPracticeRow() {
    if (gPracticeCursor == PracticeMode::StartTime || gPracticeCursor == PracticeMode::EndTime || gPracticeCursor == PracticeMode::Frequency)
        gPracticePreview.select(gPractice.previewStart(gPracticeCursor == PracticeMode::EndTime), gPractice.endSeconds, gPractice.rate());
    else gPracticePreview.stop();
}

void movePracticeCursor(int direction) {
    if (!gPracticeWindow) return;
    gPracticeCursor = gPractice.nextRow(gPracticeCursor, direction);
    previewPracticeRow();
    InvalidateRect(gPracticeWindow, nullptr, FALSE);
}

// fast (key 4 held): beatoraja's turbo steps.
void changePracticeValue(int direction, bool fast) {
    if (!gPracticeWindow) return;
    gPractice.adjust(gPracticeCursor, direction, fast);
    if (gPracticeCursor == PracticeMode::StartTime || gPracticeCursor == PracticeMode::EndTime || gPracticeCursor == PracticeMode::Frequency)
        previewPracticeRow();
    InvalidateRect(gPracticeWindow, nullptr, FALSE);
}

void closePracticeSetup(bool start) {
    savePracticeSettings();
    if (gPracticeWindow) DestroyWindow(gPracticeWindow);
    if (start) beginSelectedChart(true);
    else updateSelection();
}

void startPracticeFromSetup() {
    if (gPracticeWindow && gPractice.valid()) closePracticeSetup(true);
}

void drawPracticeScreen(HDC dc, const practice_screen::View& view, bool previewFailed) {
    using namespace practice_screen;
    const auto px = [&](int x) { return view.x + static_cast<int>(std::lround(x * view.scale)); };
    const auto py = [&](int y) { return view.y + static_cast<int>(std::lround(y * view.scale)); };
    const auto scaled = [&](RECT r) { return RECT{px(r.left), py(r.top), px(r.right), py(r.bottom)}; };
    const auto fill = [&](RECT r, COLORREF color) {
        const RECT bounds = scaled(r); SetDCBrushColor(dc, color);
        FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    const auto frame = [&](RECT r, COLORREF color) {
        const RECT bounds = scaled(r); SetDCBrushColor(dc, color);
        FrameRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    const auto font = [&](int size, int weight) {
        return CreateFontW(-std::max(8, static_cast<int>(std::lround(size * view.scale))), 0, 0, 0, weight, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    };
    const HFONT large = font(36, FW_BOLD), normal = font(20, FW_SEMIBOLD), caption = font(16, FW_NORMAL);
    const auto old = SelectObject(dc, normal);
    SetBkMode(dc, TRANSPARENT);
    const auto text = [&](const std::wstring& value, RECT r, HFONT face, COLORREF color, UINT align = DT_LEFT) {
        RECT bounds = scaled(r); SelectObject(dc, face); SetTextColor(dc, color);
        DrawTextW(dc, value.c_str(), -1, &bounds, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    constexpr COLORREF white = RGB(240, 244, 250), dim = RGB(150, 160, 180), accent = RGB(255, 214, 20);

    text(L"PRACTICE MODE", {48, 24, 640, 76}, large, accent);
    text(gPracticeTitle, {48, 80, 1232, 112}, normal, white);

    for (int row = 0; row < gPractice.rows(); ++row) {
        const int top = rowTop + row * rowStep;
        const bool selected = row == gPracticeCursor;
        const RECT bounds{rowLeft, top, rowRight, top + rowHeight};
        fill(bounds, selected ? RGB(42, 56, 92) : RGB(22, 26, 36));
        if (selected) frame(bounds, accent);
        text(PracticeMode::label(row), {rowLeft + 14, top, valueLeft, top + rowHeight}, normal, selected ? white : dim);
        text(L":  " + gPractice.value(row), {valueLeft + 28, top, rowRight - 30, top + rowHeight}, normal, white);
        if (selected) {
            text(L"<", {valueLeft, top, valueLeft + 22, top + rowHeight}, normal, accent, DT_CENTER);
            text(L">", {rowRight - 28, top, rowRight - 6, top + rowHeight}, normal, accent, DT_CENTER);
        }
    }

    // Per-second graph of the chart (NOTETYPE) or of the last practice run (JUDGE, EARLYLATE).
    fill(graph, RGB(18, 21, 30));
    std::vector<std::vector<int>> columns;
    std::vector<std::pair<const wchar_t*, COLORREF>> legend;
    if (gPractice.graphType == 0) {
        legend = {{L"KEY", RGB(96, 165, 250)}, {L"SCRATCH", RGB(248, 113, 113)}, {L"LONG", RGB(250, 204, 21)}, {L"MINE", RGB(192, 80, 210)}};
        for (const auto& bucket : gPracticeNotes) columns.emplace_back(bucket.begin(), bucket.end());
    } else if (gPractice.graphType == 1) {
        legend = {{L"PGREAT", RGB(125, 225, 255)}, {L"GREAT", RGB(250, 220, 60)}, {L"GOOD", RGB(120, 220, 120)}, {L"BAD", RGB(250, 140, 60)}, {L"POOR", RGB(240, 70, 70)}};
        for (const auto& bucket : gPracticeJudges) columns.emplace_back(bucket.begin(), bucket.end());
    } else {
        legend = {{L"EARLY", RGB(80, 160, 255)}, {L"LATE", RGB(255, 100, 90)}};
        for (const auto& bucket : gPracticeTimings)
            columns.push_back({bucket[0] + bucket[1] + bucket[2] + bucket[3], bucket[4] + bucket[5] + bucket[6] + bucket[7]});
    }
    int peak = 10;
    for (const auto& column : columns) {
        int sum = 0; for (const int count : column) sum += count;
        peak = std::max(peak, sum);
    }
    const double span = std::max(1.0, gPractice.maximumSeconds);
    const int graphWidth = graph.right - graph.left, graphHeight = graph.bottom - graph.top;
    const auto xAt = [&](double seconds) { return static_cast<int>(graph.left) + static_cast<int>(std::clamp(seconds / span, 0.0, 1.0) * graphWidth); };
    for (size_t second = 0; second < columns.size() && second < span; ++second) {
        const int left = xAt(static_cast<double>(second));
        const int right = std::max(left + 1, xAt(static_cast<double>(second) + 1) - 1);
        int stacked = 0;
        for (size_t kind = 0; kind < columns[second].size() && kind < legend.size(); ++kind) {
            if (!columns[second][kind]) continue;
            const int bottom = graph.bottom - stacked * graphHeight / peak;
            stacked += columns[second][kind];
            fill({left, graph.bottom - stacked * graphHeight / peak, right, bottom}, legend[kind].second);
        }
    }
    if (columns.empty() && gPractice.graphType != 0)
        text(L"연습 플레이를 한 번 하면 표시됩니다.", graph, caption, dim, DT_CENTER);
    const int startX = xAt(gPractice.startSeconds), endX = xAt(gPractice.endSeconds);
    fill({startX, graph.top, startX + 2, graph.bottom}, RGB(80, 235, 130));
    fill({std::max<int>(graph.left, endX - 2), graph.top, std::max<int>(graph.left + 2, endX), graph.bottom}, RGB(255, 90, 90));
    frame(graph, RGB(70, 80, 105));
    text(PracticeMode::graphName(gPractice.graphType), {graph.left + 8, graph.top + 4, graph.right, graph.top + 30}, caption, white);
    int legendX = graph.left;
    for (const auto& [name, color] : legend) {
        fill({legendX, 554, legendX + 14, 568}, color);
        text(name, {legendX + 20, 548, legendX + 112, 574}, caption, dim);
        legendX += 112;
    }

    text(L"↑↓·스크래치: 선택    ←→·2번+스크래치: 변경    4번: 크게 변경", {48, 590, 1232, 616}, caption, dim);
    if (previewFailed) text(L"연습 미리듣기를 재생하지 못했습니다.", {48, 620, 640, 646}, caption, RGB(255, 170, 150));
    text(L"PRESS 1KEY TO PLAY", {360, 656, 920, 700}, normal, accent, DT_CENTER);
    for (const RECT& button : {backButton, startButton}) { fill(button, RGB(34, 40, 56)); frame(button, RGB(90, 102, 132)); }
    text(L"취소 (Esc)", backButton, normal, white, DT_CENTER);
    text(L"연습 시작 (Enter)", startButton, normal, white, DT_CENTER);

    SelectObject(dc, old);
    DeleteObject(large); DeleteObject(normal); DeleteObject(caption);
}

LRESULT CALLBACK practiceSetupProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    using namespace practice_screen;
    static bool previewFailed = false;
    switch (message) {
    case WM_CREATE:
        previewFailed = false;
        SetTimer(window, 3, 15, nullptr);
        return 0;
    case WM_TIMER:
        if (wParam == 3) {
            gPracticePreview.tick(gVolumes[0], gPreviewVolume, static_cast<uint32_t>(gSoundBufferFrames));
            if (previewFailed != gPracticePreview.failed()) {
                previewFailed = !previewFailed;
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{}; const auto dc = BeginPaint(window, &paint);
        RECT client{}; GetClientRect(window, &client);
        const auto memory = CreateCompatibleDC(dc);
        const auto bitmap = CreateCompatibleBitmap(dc, std::max(1L, client.right), std::max(1L, client.bottom));
        const auto oldBitmap = SelectObject(memory, bitmap);
        SetDCBrushColor(memory, RGB(10, 12, 18));
        FillRect(memory, &client, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        drawPracticeScreen(memory, view(window), previewFailed);
        BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
        SelectObject(memory, oldBitmap); DeleteObject(bitmap); DeleteDC(memory);
        EndPaint(window, &paint); return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_RETURN) { if (!(lParam & (1LL << 30))) startPracticeFromSetup(); return 0; }
        if (wParam == VK_ESCAPE) { closePracticeSetup(false); return 0; }
        if (wParam == VK_UP || wParam == VK_DOWN) movePracticeCursor(wParam == VK_DOWN ? 1 : -1);
        else if (wParam == VK_LEFT || wParam == VK_RIGHT)
            changePracticeValue(wParam == VK_RIGHT ? 1 : -1, gControls.held(bms::input::Button::K4));
        return 0;
    case WM_LBUTTONDOWN: {
        const auto at = view(window);
        const POINT point{static_cast<int>((static_cast<short>(LOWORD(lParam)) - at.x) / at.scale),
            static_cast<int>((static_cast<short>(HIWORD(lParam)) - at.y) / at.scale)};
        if (PtInRect(&startButton, point)) { startPracticeFromSetup(); return 0; }
        if (PtInRect(&backButton, point)) { closePracticeSetup(false); return 0; }
        if (point.x >= rowLeft && point.x < rowRight && point.y >= rowTop && point.y < rowTop + gPractice.rows() * rowStep) {
            gPracticeCursor = (point.y - rowTop) / rowStep;
            if (point.x >= valueLeft) changePracticeValue(point.x < (valueLeft + rowRight) / 2 ? -1 : 1, false);
            else { previewPracticeRow(); InvalidateRect(window, nullptr, FALSE); }
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
        changePracticeValue(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1, false);
        return 0;
    case WM_CLOSE: closePracticeSetup(false); return 0;
    case WM_DESTROY:
        KillTimer(window, 3); gPracticePreview.reset();
        gPracticeWindow = nullptr;
        gController.reconnect(gWindow);
        EnableWindow(gWindow, TRUE); SetActiveWindow(gWindow); focusBrowseInput(); return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void openPracticeSetup(bool keepSettings) {
    if (gLoading || gPlaying || gShowingResult || gSettingsWindow || gPracticeWindow) return;
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size()) || !gCharts[static_cast<size_t>(index)].playable) return;
    const auto path = gCharts[static_cast<size_t>(index)].path;
    const auto section = L"Practice_" + recordSectionForPath(normalizedRecordPath(path));
    // Coming back from a run of the same chart keeps its settings, row and judgement graph.
    if (!keepSettings || section != gPracticePresetSection || !gPracticeChart) {
        // A library row may hold metadata only; the rows' defaults and the graph need the notes.
        std::optional<bms::Chart> parsed;
        try { bms::BmsParser parser; parsed = parser.parse(path).chart; } catch (...) {}
        if (!parsed || !parsed->playable) {
            setStatus(parsed && !parsed->blockReason.empty() ? parsed->blockReason : std::wstring(L"연습할 채보를 읽지 못했습니다."));
            return;
        }
        gPracticeChart = std::move(parsed);
        gPracticePresetSection = section;
        gPracticeTitle = gPracticeChart->title + (gPracticeChart->subtitle.empty() ? L"" : L"  " + gPracticeChart->subtitle);
        gPracticeNotes = practiceNoteBuckets(*gPracticeChart);
        gPracticeJudges.clear(); gPracticeTimings.clear();
        gPractice.configure(*gPracticeChart);
        if (!gSettingsFile.empty()) gPractice.load([](const wchar_t* key) {
            wchar_t value[64]{};
            GetPrivateProfileStringW(gPracticePresetSection.c_str(), key, L"", value, 64, gSettingsFile.c_str());
            return std::wstring(value);
        });
        gPracticeCursor = 0;
    }
    stopBrowseMedia(); gSongPreview.pauseWarmup(true);
    gPracticePreview.prepare(*gPracticeChart);
    previewPracticeRow();
    WNDCLASSW type{}; type.lpfnWndProc = practiceSetupProc; type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"BmsPlayerPracticeSetup"; type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)); RegisterClassW(&type);
    RECT client{}; GetClientRect(gWindow, &client);
    POINT origin{}; ClientToScreen(gWindow, &origin);
    gPracticeWindow = CreateWindowExW(0, type.lpszClassName, L"연습 모드 설정", WS_POPUP,
        origin.x, origin.y, client.right, client.bottom, gWindow, nullptr, type.hInstance, nullptr);
    if (!gPracticeWindow) return;
    EnableWindow(gWindow, FALSE); ShowWindow(gPracticeWindow, SW_SHOW); SetFocus(gPracticeWindow);
    gController.reconnect(gPracticeWindow); // the device is read only by the window in front
}
