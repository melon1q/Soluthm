// Included into Main.cpp: practice on the play screen, as beatoraja does it. The setup rows stay where the BGA goes
// for the whole practice, which shows no BGA. The loaded play waits on them; key 1 starts a run of the section, and
// the run's end comes back here without loading again. PracticeMode.h owns the values and rules.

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

// A fully parsed chart about to be practised: the rows' defaults, then what was saved for this chart.
void loadPracticeSetup(const bms::Chart& chart) {
    gPracticePresetSection = L"Practice_" + recordSectionForPath(normalizedRecordPath(chart.path));
    gPracticeTitle = chart.title + (chart.subtitle.empty() ? L"" : L"  " + chart.subtitle);
    gPracticeNotes = practiceNoteBuckets(chart);
    gPracticeJudges.clear(); gPracticeTimings.clear();
    gPractice.configure(chart);
    gPractice.enabled = true;
    if (!gSettingsFile.empty()) gPractice.load([](const wchar_t* key) {
        wchar_t value[64]{};
        GetPrivateProfileStringW(gPracticePresetSection.c_str(), key, L"", value, 64, gSettingsFile.c_str());
        return std::wstring(value);
    });
    gPracticeCursor = 0;
}

// The chart for one run: the section and FLIP, then the practice lane options with a new arrangement.
void armPracticeRun(int index) {
    applyPracticeChart(index);
    auto& chart = gCharts[static_cast<size_t>(index)];
    gPlayLaneOption = PracticeMode::laneChoice(gPractice.option1P);
    gPlayLaneOption2P = PracticeMode::laneChoice(gPractice.option2P);
    gPlayLaneSeed = (uint64_t(std::random_device{}()) << 32) ^ std::random_device{}();
    bms::applyLaneOption(chart, gPlayLaneOption, gPlayLaneSeed);
    bms::applyLaneOption(chart, gPlayLaneOption2P, gPlayLaneSeed, 1);
    gPlayLayout = bms::replayLayoutFingerprint(chart);
    indexLaneNotes(chart);
}

// Shows the setup on the play screen: after loading, and again when a run ends. The song stays loaded.
void enterPracticeStandby() {
    const int index = gActiveChartIndex;
    if (!gPlaying || !gPractice.enabled || index < 0 || index >= static_cast<int>(gCharts.size())) return;
    gAudio.stop();
    clearAccuracyRestart(); // drops a queued end or restart of the run just left
    gPracticeStandby = true;
    ++gPracticePanelRevision;
    gPaused = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setSoluthmSkinAnimationPaused(false);
#endif
    showPracticeChart(index); // the whole chart again, so the lanes show what follows START
    indexLaneNotes(gCharts[static_cast<size_t>(index)]);
    resetPlayState(gCharts[static_cast<size_t>(index)]);
    gFramePacer.reset(gTargetFps);
    SetFocus(gWindow);
    InvalidateRect(gWindow, nullptr, FALSE);
}

// A run is over (section end, empty gauge, giving up): keep its judgement graphs and show the setup.
void endPracticeRun() {
    if (!gPlaying || !gPractice.enabled || gPracticeStandby) return;
    gPracticeJudges = gBeatorajaJudgeBuckets;
    gPracticeTimings = gBeatorajaTimingBuckets;
    enterPracticeStandby();
}

// Key 1: play the section as the rows are set.
void startPracticeRun() {
    const int index = gActiveChartIndex;
    if (!gPracticeStandby || !gPlaying || !gPractice.valid() || index < 0 || index >= static_cast<int>(gCharts.size())) return;
    savePracticeSettings();
    gPracticeStandby = false;
    armPracticeRun(index);
    gAudio.stop();
    gAudio.rescheduleSong(gCharts[static_cast<size_t>(index)]); // notes outside the section now sound as BGM
    restartPlayback(); // prepares FREQUENCY and starts one second before the section
    if (!gPlaying) return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    emitSoluthmSkinEvent("play.start");
#endif
    triggerSystemSound(bms::SystemSound::PlayReady);
}

void movePracticeCursor(int direction) {
    if (!gPracticeStandby) return;
    gPracticeCursor = gPractice.nextRow(gPracticeCursor, direction);
    ++gPracticePanelRevision;
    gBgaBackplateDirty = true;
}

// fast (key 4 held): beatoraja's turbo steps.
void changePracticeValue(int direction, bool fast) {
    const int index = gActiveChartIndex;
    if (!gPracticeStandby || index < 0 || index >= static_cast<int>(gCharts.size())) return;
    gPractice.adjust(gPracticeCursor, direction, fast);
    gPlayhead = gPractice.playFromSeconds(); // the lanes follow START
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gLr2Play.start = gPlayhead;
#endif
    configurePlayGauge(gCharts[static_cast<size_t>(index)]); // the gauge on screen follows its rows
    ++gPracticePanelRevision;
    gBgaBackplateDirty = true;
}

// The rows and the graph, drawn in a 600x600 design.
void drawPracticeRows(HDC dc) {
    const auto fill = [&](RECT r, COLORREF color) {
        SetDCBrushColor(dc, color);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    const auto font = [](int size, int weight) {
        return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    };
    const HFONT large = font(24, FW_BOLD), normal = font(19, FW_SEMIBOLD), caption = font(13, FW_NORMAL);
    const auto old = SelectObject(dc, normal);
    SetBkMode(dc, TRANSPARENT);
    const auto text = [&](const std::wstring& value, RECT r, HFONT face, COLORREF color, UINT align = DT_LEFT) {
        SelectObject(dc, face); SetTextColor(dc, color);
        DrawTextW(dc, value.c_str(), -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    constexpr COLORREF white = RGB(240, 244, 250), dim = RGB(150, 160, 180), accent = RGB(255, 214, 20);

    fill({0, 0, 600, 600}, RGB(10, 12, 18));
    text(L"PRACTICE MODE", {20, 6, 580, 40}, large, accent);
    text(gPracticeTitle, {20, 40, 580, 64}, normal, white);

    constexpr int rowTop = 70, rowStep = 29, rowHeight = 27;
    for (int row = 0; row < gPractice.rows(); ++row) {
        const int top = rowTop + row * rowStep;
        const bool selected = row == gPracticeCursor;
        if (selected) fill({14, top, 586, top + rowHeight}, RGB(48, 66, 112));
        text(PracticeMode::label(row), {24, top, 270, top + rowHeight}, normal, selected ? white : dim);
        text(L":  " + gPractice.value(row), {290, top, 560, top + rowHeight}, normal, selected ? accent : white);
    }

    // Per-second graph of the chart (NOTETYPE) or of the last run (JUDGE, EARLYLATE).
    constexpr RECT graph{20, 424, 580, 520};
    fill(graph, RGB(22, 26, 38));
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
    int legendX = graph.left;
    for (const auto& [name, color] : legend) {
        fill({legendX, 528, legendX + 11, 539}, color);
        text(name, {legendX + 16, 523, legendX + 108, 544}, caption, dim);
        legendX += 110;
    }

    text(L"PRESS 1KEY TO PLAY", {20, 546, 580, 574}, large, accent, DT_CENTER);
    text(L"↑↓·스크래치: 선택   ←→·2번+스크래치: 변경   4번: 크게   Esc: 나가기", {20, 576, 580, 596}, caption, dim, DT_CENTER);

    SelectObject(dc, old);
    DeleteObject(large); DeleteObject(normal); DeleteObject(caption);
}

// Draws the setup into a canvas. area is where it goes, in canvas pixels; shownX / shownY say how the canvas is
// stretched when it reaches the screen, so the text keeps its shape there.
void drawPracticePanel(HDC dc, const RECT& area, double shownX, double shownY) {
    const double areaWidth = area.right - area.left, areaHeight = area.bottom - area.top;
    if (areaWidth <= 0 || areaHeight <= 0 || !(shownX > 0) || !(shownY > 0)) return;
    const double scale = std::min(areaWidth * shownX, areaHeight * shownY) / 600.0;
    const int saved = SaveDC(dc);
    SetGraphicsMode(dc, GM_ADVANCED);
    XFORM transform{};
    transform.eM11 = static_cast<FLOAT>(scale / shownX);
    transform.eM22 = static_cast<FLOAT>(scale / shownY);
    transform.eDx = static_cast<FLOAT>(area.left + (areaWidth - 600 * scale / shownX) / 2);
    transform.eDy = static_cast<FLOAT>(area.top + (areaHeight - 600 * scale / shownY) / 2);
    SetWorldTransform(dc, &transform);
    drawPracticeRows(dc);
    RestoreDC(dc, saved);
}

// A screen with no BGA box of its own: the wider side of the lanes.
RECT practiceBesideLanes(int width, int height, int fieldX, int fieldWidth) {
    const int right = fieldX + fieldWidth;
    RECT area = width - right >= fieldX ? RECT{right, height / 8, width, height * 7 / 8} : RECT{0, height / 8, fieldX, height * 7 / 8};
    InflateRect(&area, -width / 100, 0);
    return area;
}

// beatoraja skins layer their own art over the BGA (a black plate during practice), so there the setup goes on top
// of the finished frame. area is in window pixels.
void drawPracticeOverlay(HDC dc, const RECT& area) {
    struct Canvas {
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap{};
        HGDIOBJ initial{};
        uint32_t* pixels{};
        int width{}, height{};
        uint64_t revision{}, id{0x5052414354000000ull}; // "PRACT"; the presenter caches sprites by id
        ~Canvas() { if (initial) SelectObject(dc, initial); if (bitmap) DeleteObject(bitmap); DeleteDC(dc); }
    };
    static Canvas canvas;
    const int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0 || !canvas.dc) return;
    const bool resized = width != canvas.width || height != canvas.height;
    if (resized) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        void* bits{};
        const HBITMAP bitmap = CreateDIBSection(canvas.dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) return;
        const HGDIOBJ replaced = SelectObject(canvas.dc, bitmap);
        if (!canvas.initial) canvas.initial = replaced;
        if (canvas.bitmap) DeleteObject(canvas.bitmap);
        canvas.bitmap = bitmap;
        canvas.pixels = static_cast<uint32_t*>(bits);
        canvas.width = width; canvas.height = height;
    }
    if (resized || canvas.revision != gPracticePanelRevision) {
        canvas.revision = gPracticePanelRevision;
        ++canvas.id;
        const RECT whole{0, 0, width, height};
        FillRect(canvas.dc, &whole, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        drawPracticePanel(canvas.dc, whole, 1, 1);
        GdiFlush();
        for (size_t i = 0, count = static_cast<size_t>(width) * height; i < count; ++i) canvas.pixels[i] |= 0xff000000u;
    }
    if (gGpuFrame) gCompositionPresenter.sprite(canvas.pixels, width, height, area.left, area.top, width, height, canvas.id);
    else BitBlt(dc, area.left, area.top, width, height, canvas.dc, 0, 0, SRCCOPY);
}

// beatoraja has the practice option on the select screen only as a way in; the setup itself is the play screen.
void openPracticeSetup() {
    if (gLoading || gPlaying || gShowingResult || gSettingsWindow) return;
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size()) || !gCharts[static_cast<size_t>(index)].playable) return;
    beginSelectedChart(true);
}
