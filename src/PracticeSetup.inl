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
    gPracticeNotes = practiceNoteBuckets(chart);
    gPracticeJudges.clear(); gPracticeTimings.clear(); gPracticeCounts = {};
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
    const auto moved = bms::applyLaneOption(chart, gPlayLaneOption, gPlayLaneSeed);
    const auto moved2P = bms::applyLaneOption(chart, gPlayLaneOption2P, gPlayLaneSeed, 1);
    gBeatorajaLaneMap = {bms::laneArrangement(chart, 0, gPlayLaneOption, moved), bms::laneArrangement(chart, 1, gPlayLaneOption2P, moved2P)};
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

PracticeCounts livePracticeCounts();

// A run is over (section end, empty gauge, giving up): keep its judge counts and graphs and show the setup.
void endPracticeRun() {
    if (!gPlaying || !gPractice.enabled || gPracticeStandby) return;
    gPracticeJudges = gBeatorajaJudgeBuckets;
    gPracticeTimings = gBeatorajaTimingBuckets;
    gPracticeCounts = livePracticeCounts();
    enterPracticeStandby();
}

// Key 1: play the section as the rows are set.
void startPracticeRun() {
    const int index = gActiveChartIndex;
    if (!gPracticeStandby || !gPlaying || !gPractice.valid() || index < 0 || index >= static_cast<int>(gCharts.size())) return;
    savePracticeSettings();
    gAudio.stop();
    // The sounds for this speed: FREQUENCY moves their pitch with it, as in beatoraja; SONG SPEED keeps the pitch.
    // Made here so that a failure leaves the player on the setup; the start below then finds them ready.
    std::wstring error;
    if (!gAudio.preparePlaybackRate(playbackTimingScale(), error, nullptr,
            std::clamp(gPractice.rate() * gPlayPitch.transpose(), 0.5, 2.0))) {
        MessageBoxW(gWindow, error.c_str(), L"배속 음원을 준비하지 못했습니다", MB_ICONERROR | MB_OK);
        return;
    }
    gPracticeStandby = false;
    armPracticeRun(index);
    gAudio.rescheduleSong(gCharts[static_cast<size_t>(index)]); // notes outside the section now sound as BGM
    restartPlayback(); // starts one second before the section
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

// The panel is beatoraja's (SkinPractice, SkinNoteDistributionGraph): rows top left, judge counts beside them and
// the note graph in the bottom quarter of the BGA region. Sizes are for a 737-pixel-tall region, beatoraja's
// 16:9 box on a 1080p screen, where its text is 18 pixels on 22-pixel lines.
struct PracticeFrame {
    double unit{};
    int x{}, y{};
    RECT graph{}, counts{};
    int px(double value) const { return static_cast<int>(std::lround(value * unit)); }
};

PracticeFrame practiceFrame(int width, int height) {
    PracticeFrame frame;
    frame.unit = std::min(height / 737.0, width / 580.0);
    frame.x = width / 8;
    frame.y = height / 8;
    frame.graph = {0, height - height / 4, width, height};
    frame.counts = {frame.x + frame.px(250), frame.y, frame.x + frame.px(490), frame.y + frame.px(22 * 6)};
    return frame;
}

void fillPractice(HDC dc, const RECT& area, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// Fixed pitch: the judge labels line their colons up with spaces.
void practiceText(HDC dc, const PracticeFrame& frame, int x, int y, const std::wstring& text, COLORREF color) {
    static HFONT font{};
    static int size{};
    if (const int wanted = std::max(8, frame.px(18)); !font || wanted != size) {
        if (font) DeleteObject(font);
        size = wanted;
        font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"MS Gothic");
    }
    const auto old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, text.c_str(), static_cast<int>(text.size()));
    SelectObject(dc, old);
}

constexpr COLORREF practiceOrange = RGB(255, 165, 0);

// While key 4 (large steps) or key 2 (scratch changes the value) is held, the rows change colour.
bool practiceKeyHeld(bms::input::Button button) { return gPracticeStandby && gControls.held(button); }

// The section is playing: not the setup, and not still loading.
bool practiceRunning() { return !gPracticeStandby && !gPlaybackLoad.preparing(); }

uint64_t practiceRowsStamp() {
    return gPracticePanelRevision << 3 | (practiceKeyHeld(bms::input::Button::K4) ? 1u : 0u) |
        (practiceKeyHeld(bms::input::Button::K2) ? 2u : 0u) | (gPlaybackLoad.preparing() ? 4u : 0u);
}

void paintPracticeRows(HDC dc, const PracticeFrame& frame) {
    const bool turbo = practiceKeyHeld(bms::input::Button::K4), sideways = practiceKeyHeld(bms::input::Button::K2);
    for (int row = 0; row < gPractice.rows(); ++row) {
        std::wstring value = gPractice.value(row);
        if (row == PracticeMode::Total && value.ends_with(L".0")) value.resize(value.size() - 2); // TOTAL : 280
        const COLORREF color = row == gPracticeCursor ? (turbo ? practiceOrange : RGB(255, 255, 0)) :
            sideways ? RGB(127, 127, 127) : RGB(0, 255, 255);
        practiceText(dc, frame, frame.x, frame.y + frame.px(22.0 * row), std::wstring(PracticeMode::label(row)) + L" : " + value, color);
    }
    if (!gPlaybackLoad.preparing())
        practiceText(dc, frame, frame.x, frame.y + frame.px(22.0 * std::max(12, gPractice.rows()) + 12), L"PRESS 1KEY TO PLAY", practiceOrange);
}

// This run's judgements as total, FAST, SLOW.
PracticeCounts livePracticeCounts() {
    PracticeCounts counts{};
    const auto totals = gResultScore.judgementCounts();
    for (size_t grade = 0; grade < totals.size(); ++grade) {
        const int total = totals[grade], fast = gBeatorajaEarlyLate[grade][0];
        int slow = gBeatorajaEarlyLate[grade][1];
        if (grade == 4) slow = std::max(slow, total - fast); // a note never pressed is a SLOW POOR in beatoraja
        counts[grade] = {total, fast, slow};
    }
    counts[5] = {gResultScore.emptyPoorCount(), gResultScore.emptyPoors(true), gResultScore.emptyPoors(false)};
    return counts;
}

// A run counts live; the setup keeps the last run's numbers, as beatoraja does.
PracticeCounts shownPracticeCounts() { return practiceRunning() ? livePracticeCounts() : gPracticeCounts; }

uint64_t practiceCountsStamp() {
    uint64_t stamp = gPracticePanelRevision;
    for (const auto& grade : shownPracticeCounts())
        for (const int value : grade) stamp = stamp * 1000003u + static_cast<uint64_t>(value);
    return stamp;
}

void paintPracticeCounts(HDC dc, const PracticeFrame& frame) {
    // beatoraja calls the empty POOR KPOOR here.
    static constexpr const wchar_t* labels[]{L"PGREAT :", L"GREAT  :", L"GOOD   :", L"BAD    :", L"POOR   :", L"KPOOR  :"};
    const auto counts = shownPracticeCounts();
    for (size_t row = 0; row < std::size(labels); ++row) {
        const auto& value = counts[row];
        practiceText(dc, frame, frame.counts.left, frame.counts.top + frame.px(22.0 * row),
            std::wstring(labels[row]) + L" " + std::to_wstring(value[0]) + L" " + std::to_wstring(value[1]) + L" " +
            std::to_wstring(value[2]), RGB(255, 255, 255));
    }
}

int practiceGraphSeconds() { return std::max(1, static_cast<int>(std::ceil(std::clamp(gPractice.maximumSeconds, 0.0, 36000.0)))); }

// x of a chart time on the graph, and the width of its start, end and play position lines.
int practiceGraphX(const RECT& graph, double seconds) {
    return graph.left + static_cast<int>(std::clamp(seconds / practiceGraphSeconds(), 0.0, 1.0) * (graph.right - graph.left));
}
int practiceMarkerWidth(const RECT& graph) {
    return std::max(2, static_cast<int>(std::lround((graph.right - graph.left) * 0.6 / practiceGraphSeconds())));
}
RECT practiceMarker(const RECT& graph, double seconds) {
    const int width = practiceMarkerWidth(graph);
    const int left = std::min<int>(practiceGraphX(graph, seconds), graph.right - width);
    return {left, graph.top, left + width, graph.bottom};
}

// One block per note in one-second columns: the chart's note kinds, or how the run judged them.
void paintPracticeGraph(HDC dc, const PracticeFrame& frame) {
    static constexpr COLORREF kinds[]{RGB(0xff, 0x44, 0x44), RGB(0x44, 0x44, 0xff), RGB(0xcc, 0xcc, 0xcc), RGB(0x88, 0, 0)};
    static constexpr COLORREF grades[]{RGB(0x55, 0x55, 0x55), RGB(0, 0x88, 0xff), RGB(0, 0xff, 0x88), RGB(0xff, 0xff, 0),
        RGB(0xff, 0x88, 0), RGB(0xff, 0, 0)};
    static constexpr COLORREF timings[]{RGB(0x55, 0x55, 0x55), RGB(0x44, 0xff, 0x44), RGB(0, 0x88, 0xff), RGB(0, 0x66, 0xcc),
        RGB(0, 0x44, 0x88), RGB(0, 0x22, 0x44), RGB(0xff, 0x88, 0), RGB(0xcc, 0x66, 0), RGB(0x88, 0x44, 0), RGB(0x44, 0x22, 0)};
    const auto& judged = gPracticeStandby ? gPracticeJudges : gBeatorajaJudgeBuckets;
    const auto& timed = gPracticeStandby ? gPracticeTimings : gBeatorajaTimingBuckets;
    const int type = gPractice.graphType, seconds = practiceGraphSeconds();
    const COLORREF* colors = type == 0 ? kinds : type == 1 ? grades : timings;
    std::vector<std::vector<int>> columns(static_cast<size_t>(seconds));
    for (size_t second = 0; second < columns.size(); ++second) {
        const auto notes = second < gPracticeNotes.size() ? gPracticeNotes[second] : std::array<int, 4>{}; // key, scratch, long, mine
        if (type == 0) { columns[second] = {notes[1], notes[2], notes[0], notes[3]}; continue; }
        const auto judge = second < judged.size() ? judged[second] : std::array<int, 5>{};
        const int all = notes[0] + notes[1] + notes[2];
        if (type == 1) {
            const int done = judge[0] + judge[1] + judge[2] + judge[3] + judge[4];
            columns[second] = {std::max(0, all - done), judge[0], judge[1], judge[2], judge[3], judge[4]};
            continue;
        }
        auto time = second < timed.size() ? timed[second] : std::array<int, 8>{}; // FAST great..poor, then SLOW
        time[7] += std::max(0, judge[4] - time[3] - time[7]);
        std::vector<int> column{0, judge[0]};
        column.insert(column.end(), time.begin(), time.end());
        int done = 0; for (const int count : column) done += count;
        column[0] = std::max(0, all - done);
        columns[second] = std::move(column);
    }
    int top = 20;
    for (const auto& column : columns) {
        int sum = 0; for (const int count : column) sum += count;
        if (top < sum) top = std::min(sum / 10 * 10 + 10, 100);
    }

    const RECT& graph = frame.graph;
    const int width = graph.right - graph.left, height = graph.bottom - graph.top;
    const auto yAt = [&](double notes) { return graph.bottom - static_cast<int>(std::min(1.0, notes / top) * height); };
    fillPractice(dc, graph, RGB(0, 0, 0));
    for (int level = 10; level < top; level += 10) {
        const int shade = std::min(255, static_cast<int>(std::lround(0.007 * level * 255)));
        fillPractice(dc, {graph.left, yAt(level + 10), graph.right, yAt(level)}, RGB(shade, shade, 0));
    }
    const int line = std::max(1, width / seconds / 5);
    for (int second = 10; second < seconds; second += 10) {
        const int x = practiceGraphX(graph, second);
        fillPractice(dc, {x, graph.top, x + line, graph.bottom}, second % 60 == 0 ? RGB(64, 64, 64) : RGB(32, 32, 32));
    }
    for (int second = 0; second < seconds; ++second) {
        const int left = practiceGraphX(graph, second);
        const int right = std::max(left + 1, practiceGraphX(graph, second + 0.8));
        int stacked = 0;
        for (size_t series = 0; series < columns[static_cast<size_t>(second)].size(); ++series)
            for (int count = columns[static_cast<size_t>(second)][series]; count > 0 && stacked < top; --count, ++stacked) {
                const int bottom = yAt(stacked);
                fillPractice(dc, {left, std::min<int>(bottom - 1, yAt(stacked + 0.8)), right, bottom}, colors[series]);
            }
    }
    fillPractice(dc, practiceMarker(graph, gPractice.startSeconds), RGB(128, 255, 128));
    fillPractice(dc, practiceMarker(graph, gPractice.endSeconds), RGB(255, 128, 128));
}

// Draws the whole panel into a canvas (the LR2 and software paths). area is where it goes, in canvas pixels;
// shownX / shownY say how the canvas is stretched when it reaches the screen, so the text keeps its shape there.
void drawPracticePanel(HDC dc, const RECT& area, double shownX, double shownY) {
    const double areaWidth = area.right - area.left, areaHeight = area.bottom - area.top;
    if (areaWidth <= 0 || areaHeight <= 0 || !(shownX > 0) || !(shownY > 0)) return;
    const int width = std::max(1, static_cast<int>(std::lround(areaWidth * shownX)));
    const int height = std::max(1, static_cast<int>(std::lround(areaHeight * shownY)));
    const int saved = SaveDC(dc);
    SetGraphicsMode(dc, GM_ADVANCED);
    XFORM transform{};
    transform.eM11 = static_cast<FLOAT>(areaWidth / width);
    transform.eM22 = static_cast<FLOAT>(areaHeight / height);
    transform.eDx = static_cast<FLOAT>(area.left);
    transform.eDy = static_cast<FLOAT>(area.top);
    SetWorldTransform(dc, &transform);
    const auto frame = practiceFrame(width, height);
    fillPractice(dc, {0, 0, width, height}, RGB(0, 0, 0));
    paintPracticeRows(dc, frame);
    paintPracticeCounts(dc, frame);
    paintPracticeGraph(dc, frame);
    if (practiceRunning()) fillPractice(dc, practiceMarker(frame.graph, gPlayhead), RGB(255, 255, 255));
    RestoreDC(dc, saved);
}

// That one canvas is repainted at once for the rows, and at most ten times a second for counts and play position.
uint64_t practiceCanvasStamp() {
    static uint64_t live{};
    static std::chrono::steady_clock::time_point checked{};
    if (const auto now = std::chrono::steady_clock::now(); now - checked >= std::chrono::milliseconds(100)) {
        checked = now;
        live = practiceCountsStamp() * 31 + (gPracticeStandby ? 0 : static_cast<uint64_t>(std::max(0.0, gPlayhead) * 2));
    }
    return practiceRowsStamp() * 1000003u ^ live;
}

// A screen with no BGA box of its own: the wider side of the lanes.
RECT practiceBesideLanes(int width, int height, int fieldX, int fieldWidth) {
    const int right = fieldX + fieldWidth;
    RECT area = width - right >= fieldX ? RECT{right, height / 8, width, height * 7 / 8} : RECT{0, height / 8, fieldX, height * 7 / 8};
    InflateRect(&area, -width / 100, 0);
    return area;
}

// One cached picture of the on-top panel, repainted when its stamp changes.
struct PracticeLayer {
    explicit PracticeLayer(uint64_t base) : id(base) {}
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};
    HGDIOBJ initial{};
    uint32_t* pixels{};
    int width{}, height{};
    uint64_t stamp{}, id; // the presenter caches sprites by id, so new content takes a new one
    ~PracticeLayer() { if (initial) SelectObject(dc, initial); if (bitmap) DeleteObject(bitmap); DeleteDC(dc); }

    // paint draws in panel coordinates; (originX, originY) is this layer's corner in the panel.
    template <class Paint> void show(HDC target, int left, int top, int wantedWidth, int wantedHeight,
        int originX, int originY, uint64_t wantedStamp, Paint&& paint) {
        if (wantedWidth <= 0 || wantedHeight <= 0 || !dc) return;
        const bool resized = wantedWidth != width || wantedHeight != height;
        if (resized) {
            BITMAPINFO info{};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), wantedWidth, -wantedHeight, 1, 32, BI_RGB};
            void* bits{};
            const HBITMAP next = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!next) return;
            const HGDIOBJ replaced = SelectObject(dc, next);
            if (!initial) initial = replaced;
            if (bitmap) DeleteObject(bitmap);
            bitmap = next;
            pixels = static_cast<uint32_t*>(bits);
            width = wantedWidth; height = wantedHeight;
        }
        if (resized || stamp != wantedStamp) {
            stamp = wantedStamp;
            ++id;
            const RECT whole{0, 0, width, height};
            FillRect(dc, &whole, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            SetViewportOrgEx(dc, -originX, -originY, nullptr);
            paint(dc);
            SetViewportOrgEx(dc, 0, 0, nullptr);
            GdiFlush();
            for (size_t i = 0, count = static_cast<size_t>(width) * height; i < count; ++i) pixels[i] |= 0xff000000u;
        }
        if (gGpuFrame) gCompositionPresenter.sprite(pixels, width, height, left, top, width, height, id);
        else BitBlt(target, left, top, width, height, dc, 0, 0, SRCCOPY);
    }
};

// beatoraja skins layer their own art over the BGA (a black plate during the setup), so there the panel goes on
// top of the finished frame. area is in window pixels. Rows, graph and counts are separate pictures so that a
// judgement does not upload the whole panel again.
void drawPracticeOverlay(HDC dc, const RECT& area) {
    const int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0) return;
    static PracticeLayer rows{1ull << 56}, graph{2ull << 56}, counts{3ull << 56};
    const auto frame = practiceFrame(width, height);
    rows.show(dc, area.left, area.top, width, height, 0, 0, practiceRowsStamp(),
        [&](HDC canvas) { paintPracticeRows(canvas, frame); });
    // As in beatoraja, a judgement graph follows the run every 750 ms.
    static uint64_t tick{};
    static std::chrono::steady_clock::time_point ticked{};
    if (const auto now = std::chrono::steady_clock::now(); !gPracticeStandby && gPractice.graphType != 0 &&
        now - ticked >= std::chrono::milliseconds(750)) { ticked = now; ++tick; }
    graph.show(dc, area.left, area.top + frame.graph.top, width, height - frame.graph.top, 0, frame.graph.top,
        gPracticePanelRevision << 32 | tick, [&](HDC canvas) { paintPracticeGraph(canvas, frame); });
    counts.show(dc, area.left + frame.counts.left, area.top + frame.counts.top,
        std::min<int>(width - frame.counts.left, frame.counts.right - frame.counts.left),
        frame.counts.bottom - frame.counts.top, frame.counts.left, frame.counts.top, practiceCountsStamp(),
        [&](HDC canvas) { paintPracticeCounts(canvas, frame); });
    if (practiceRunning()) { // the play position runs along the graph
        RECT cursor = practiceMarker(frame.graph, gPlayhead);
        OffsetRect(&cursor, area.left, area.top);
        if (gGpuFrame) gCompositionPresenter.rectangle(static_cast<float>(cursor.left), static_cast<float>(cursor.top),
            static_cast<float>(cursor.right), static_cast<float>(cursor.bottom), RGB(255, 255, 255));
        else fillPractice(dc, cursor, RGB(255, 255, 255));
    }
}

// beatoraja has the practice option on the select screen only as a way in; the setup itself is the play screen.
void openPracticeSetup() {
    if (gLoading || gPlaying || gShowingResult || gSettingsWindow) return;
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size()) || !gCharts[static_cast<size_t>(index)].playable) return;
    beginSelectedChart(true);
}
