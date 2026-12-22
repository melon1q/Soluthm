// The window behind the menu bar's "chart preview": the whole chart on its lanes, the start at the bottom and
// time going up, with buttons that jump to the places that stand out. Heights follow beats, so BPM changes
// and stops do not stretch the bars; they are written beside the lanes instead. Shows the chart as written,
// without lane options.
struct ChartPreview {
    struct Lane { int left{}, width{}; COLORREF note{}, back{}; }; // in ui() units from the first lane's left edge
    struct Object { std::size_t lane{}; double beat{}, endBeat{}; bool mine{}; };
    struct Mark { double beat{}; std::wstring text; COLORREF color{}; };
    struct Button { std::wstring text; double beat{}, endBeat{}; int branch = -1; };
    enum class Drag { None, Chart, ChartBar, PanelBar, PracticeRange };

    std::filesystem::path path;
    std::vector<bms::RandomBranch> branches;
    std::vector<Lane> lanes;
    int lanesWidth{};
    std::vector<Object> objects;
    std::vector<double> bars;
    std::vector<double> barTimes;
    double practiceEndTime{}, practiceEndBeat{};
    int practiceAnchor = -1, practiceEdge = -1;
    std::vector<Mark> marks; // by beat
    std::vector<Button> buttons;
    double endBeat{};

    double scroll{}; // the beat at the bottom of the view
    int panelScroll{};
    double flashBeat{}, flashEnd{};
    bool flashing{};
    int hover = -1;
    Drag drag = Drag::None;
    int dragY{};
};
ChartPreview gChartPreview;
constexpr UINT_PTR ID_CHART_PREVIEW_FLASH = 1;

constexpr COLORREF previewBpmColor = RGB(110, 220, 130), previewStopColor = RGB(255, 190, 70), previewScrollColor = RGB(220, 130, 255),
    previewJudgeColor = RGB(120, 210, 230), previewMineColor = RGB(255, 130, 40), previewFlashColor = RGB(255, 230, 90);

// Chart time to beats: the BPM added up over time, standing still through stops.
class ChartBeats {
    struct Point { double time{}, beat{}, rate{}; };
    std::vector<Point> points_;
public:
    explicit ChartBeats(const bms::Chart& chart) {
        struct Change { double time{}; int kind{}; double bpm{}; }; // kind 0: BPM, 1: stop begins, -1: stop ends
        std::vector<Change> changes;
        for (const auto& tempo : chart.tempos) changes.push_back({tempo.timeSeconds, 0, tempo.bpm});
        for (const auto& stop : chart.stops) {
            changes.push_back({stop.timeSeconds, 1, 0});
            changes.push_back({stop.timeSeconds + stop.value, -1, 0});
        }
        std::stable_sort(changes.begin(), changes.end(), [](const Change& a, const Change& b) { return a.time < b.time; });
        double bpm = chart.initialBpm;
        int stopped = 0;
        points_.push_back({0, 0, bpm / 60});
        for (const auto& change : changes) {
            const double beat = at(change.time);
            if (change.kind == 0) bpm = change.bpm; else stopped += change.kind;
            points_.push_back({change.time, beat, stopped > 0 ? 0 : bpm / 60});
        }
    }
    double at(double time) const {
        const auto next = std::upper_bound(points_.begin(), points_.end(), time, [](double value, const Point& point) { return value < point.time; });
        const auto& point = next == points_.begin() ? *next : *std::prev(next);
        const double beat = point.beat + std::max(0.0, time - point.time) * point.rate;
        return std::isfinite(beat) ? beat : point.beat;
    }
};

// Reads the chart with the given #RANDOM / #SWITCH branches (none: those a play in this session gets).
// Throws when it cannot be read; the view position is the caller's.
ChartPreview gatherChartPreview(const std::filesystem::path& path, std::vector<int> choices) {
    bms::BmsParser parser(false, 0, false);
    parser.chooseBranches(std::move(choices));
    const auto parsed = parser.parse(path);
    const auto& chart = parsed.chart;
    if (chart.initialBpm <= 0 || chart.mode == bms::ChartMode::Unknown || chart.mode == bms::ChartMode::Other)
        throw std::runtime_error("unreadable chart");

    ChartPreview out;
    out.path = path;
    out.branches = chart.randomBranches;
    const ChartBeats beats(chart);

    // 24KEY: the two wheel lanes, then the keys in piano colours.
    // Scratch red, odd keys white, even keys blue. The second player's scratch is on the right.
    const bool popn = chart.mode == bms::ChartMode::PopnNine;
    const bool doubles = chart.mode == bms::ChartMode::TenKey || chart.mode == bms::ChartMode::FourteenKey;
    const int keys = chart.mode == bms::ChartMode::FiveKey || chart.mode == bms::ChartMode::TenKey ? 5 : 7;
    const bool piano = chart.mode == bms::ChartMode::Keyboard24;
    const int smallKeys = bms::smallModeKeys(chart.mode);
    const auto layout = bms::chartLayout(chart, 0, 34, 52);
    std::vector<int> order;
    if (piano) order = {24, 25};
    for (int lane = 0; lane < (piano ? 24 : smallKeys ? smallKeys : popn ? 9 : keys + 1); ++lane) order.push_back(lane);
    if (doubles) {
        for (int lane = 9; lane <= 8 + keys; ++lane) order.push_back(lane);
        order.push_back(8);
    }
    std::array<int, bms::maxLanes> column;
    column.fill(-1);
    for (const int lane : order) {
        if (doubles && lane == 9) out.lanesWidth += 12; // between the two players
        const bool scratch = piano ? lane >= 24 : !popn && !smallKeys && lane % 8 == 0;
        const bool odd = piano ? !LaneLayout::blackKey(lane) : smallKeys ? !layout.smallBlackKey(lane) : (popn ? lane + 1 : lane % 8) % 2 == 1;
        column[static_cast<std::size_t>(lane)] = static_cast<int>(out.lanes.size());
        out.lanes.push_back({out.lanesWidth, piano ? 22 : scratch ? 52 : 34,
            scratch ? RGB(235, 60, 60) : odd ? RGB(240, 240, 240) : RGB(70, 135, 255),
            scratch ? RGB(52, 24, 24) : odd ? RGB(44, 44, 44) : RGB(24, 32, 56)});
        out.lanesWidth += out.lanes.back().width;
    }
    const auto add = [&](int lane, double time, double length, bool mine) {
        if (lane < 0 || lane >= static_cast<int>(column.size()) || column[static_cast<std::size_t>(lane)] < 0) return;
        const double beat = beats.at(time);
        out.objects.push_back({static_cast<std::size_t>(column[static_cast<std::size_t>(lane)]), beat, length > 0 ? beats.at(time + length) : beat, mine});
        out.endBeat = std::max(out.endBeat, out.objects.back().endBeat);
    };
    for (const auto& mine : chart.mines) add(mine.lane, mine.timeSeconds, 0, true);
    for (const auto& note : chart.notes) add(note.lane, note.timeSeconds, note.longNote() ? note.lengthSeconds : 0, false);
    out.barTimes.push_back(0);
    for (const double time : chart.measureTimes)
        if (time > out.barTimes.back() && time <= chart.durationSeconds) out.barTimes.push_back(time);
    for (const double time : out.barTimes) out.bars.push_back(beats.at(time));
    out.practiceEndTime = chart.durationSeconds + 0.0001; // include a final note exactly at the song end
    out.practiceEndBeat = beats.at(out.practiceEndTime);
    if (!out.bars.empty()) out.endBeat = std::max(out.endBeat, out.bars.back());
    out.endBeat = std::max(out.endBeat, beats.at(chart.durationSeconds)) + 1;

    const auto point = [&](std::wstring text, double beat) { out.buttons.push_back({std::move(text), beat, beat}); };
    const auto count = [](std::size_t value) { return std::to_wstring(value); };

    // Density: the busiest second, and the quietest four between the first and the last note.
    if (const auto bins = bms::noteDensityBins(chart); !bins.empty()) {
        const auto jump = [&](const wchar_t* name, std::size_t second, std::size_t span, double density) {
            out.buttons.push_back({chartUiText(name) + L"  ·  " + chartTime(static_cast<double>(second)) + L"  ·  " + chartNumber(density) + chartUiText(L"노트/초"),
                beats.at(static_cast<double>(second)), beats.at(static_cast<double>(second + span))});
        };
        const auto peak = std::max_element(bins.begin(), bins.end());
        jump(L"고점 밀도", static_cast<std::size_t>(peak - bins.begin()), 1, *peak);
        const auto first = static_cast<std::size_t>(std::find_if(bins.begin(), bins.end(), [](int value) { return value > 0; }) - bins.begin());
        const std::size_t span = std::min<std::size_t>(4, bins.size() - first);
        std::size_t quietest = first;
        long long fewest = -1;
        for (std::size_t start = first; start + span <= bins.size(); ++start) {
            long long sum = 0;
            for (std::size_t i = 0; i < span; ++i) sum += bins[start + i];
            if (fewest < 0 || sum < fewest) { fewest = sum; quietest = start; }
        }
        jump(L"저점 밀도", quietest, span, static_cast<double>(fewest) / static_cast<double>(span));
    }

    out.marks.push_back({0, L"START  BPM " + chartNumber(chart.initialBpm), previewBpmColor});
    double bpm = chart.initialBpm;
    std::size_t ordinal = 0;
    for (std::size_t i = 0; i < chart.tempos.size(); ++i) {
        const auto& tempo = chart.tempos[i];
        if (i + 1 < chart.tempos.size() && chart.tempos[i + 1].timeSeconds == tempo.timeSeconds) continue; // replaced at once
        if (tempo.bpm == bpm) continue;
        const double beat = beats.at(tempo.timeSeconds);
        point(chartUiText(L"BPM 변화") + L" " + count(++ordinal) + L"  ·  " + chartNumber(bpm) + L" → " + chartNumber(tempo.bpm), beat);
        out.marks.push_back({beat, L"BPM " + chartNumber(tempo.bpm), previewBpmColor});
        bpm = tempo.bpm;
    }

    ordinal = 0;
    for (std::size_t i = 0; i < out.branches.size(); ++i) {
        const auto& branch = out.branches[i];
        if (branch.fixed || branch.choices < 2 || branch.selected < 1) continue;
        double beat = 0;
        auto text = chartUiText(branch.isSwitch ? L"#SWITCH 분기" : L"#RANDOM 분기") + L" " + count(++ordinal);
        if (branch.firstMeasure >= 0 && !out.bars.empty()) {
            beat = out.bars[std::min(out.bars.size() - 1, static_cast<std::size_t>(branch.firstMeasure))];
            text += L"  ·  " + chartUiText(L"마디") + L" " + std::to_wstring(branch.firstMeasure);
        }
        out.buttons.push_back({std::move(text), beat, beat, static_cast<int>(i)});
    }

    ordinal = 0;
    for (const auto& stop : chart.stops) {
        const double beat = beats.at(stop.timeSeconds);
        const auto length = chartNumber(std::round(stop.value * 1000) / 1000) + chartUiText(L"초");
        point(L"STOP " + count(++ordinal) + L"  ·  " + length, beat);
        out.marks.push_back({beat, L"STOP " + length, previewStopColor});
    }

    // Chart::scroll holds BPM and SCROLL multiplied together, and 0 through stops: take the BPM back out.
    const double reference = !chart.bmson && chart.referenceBpm > 0 ? chart.referenceBpm : chart.initialBpm;
    double factor = 1;
    std::size_t tempo = 0, stop = 0;
    ordinal = 0;
    for (const auto& event : chart.scroll) {
        while (tempo + 1 < chart.tempos.size() && chart.tempos[tempo + 1].timeSeconds <= event.timeSeconds) ++tempo;
        while (stop < chart.stops.size() && chart.stops[stop].timeSeconds + chart.stops[stop].value - 1e-9 <= event.timeSeconds) ++stop;
        if (stop < chart.stops.size() && chart.stops[stop].timeSeconds - 1e-9 <= event.timeSeconds) continue;
        const double current = chart.tempos.empty() ? factor : event.speed * reference / chart.tempos[tempo].bpm;
        if (!std::isfinite(current) || std::abs(current - factor) <= 1e-6 * std::max(1.0, std::abs(factor))) continue;
        const double beat = beats.at(event.timeSeconds);
        point(L"SCROLL " + count(++ordinal) + L"  ·  " + chartNumber(factor) + L" → " + chartNumber(current), beat);
        out.marks.push_back({beat, L"SCROLL " + chartNumber(current), previewScrollColor});
        factor = current;
    }
    const auto values = [&](const std::vector<bms::ValueEvent>& events, const std::wstring& button, const std::wstring& mark, COLORREF color) {
        std::size_t shown = 0;
        for (std::size_t i = 0; i < events.size(); ++i) {
            if (i && events[i].value == events[i - 1].value) continue;
            const double beat = beats.at(events[i].timeSeconds);
            point(button + L" " + count(++shown) + L"  ·  " + chartNumber(events[i].value), beat);
            out.marks.push_back({beat, mark + L" " + chartNumber(events[i].value), color});
        }
    };
    values(chart.speeds, L"SPEED", L"SPEED", previewScrollColor);
    values(chart.judgeRanks, chartUiText(L"판정 변화"), L"EXRANK", previewJudgeColor);
    if (!chart.mines.empty()) {
        const auto first = std::min_element(chart.mines.begin(), chart.mines.end(), [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; });
        point(chartUiText(L"첫 지뢰"), beats.at(first->timeSeconds));
    }
    std::stable_sort(out.marks.begin(), out.marks.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    return out;
}

// Where everything is in the window. The panel keeps its width; on a narrow window the marks' text gives way.
struct ChartPreviewLayout {
    RECT client{}, chart{}, chartBar{}, panel{}, panelBar{};
    int lanesLeft{}, lanesRight{}, base{}; // base: the y of the beat at the bottom of the view
    double beatHeight{}, viewBeats{}, maxScroll{};
    int buttonHeight{}, maxPanelScroll{}, panelTop{};

    explicit ChartPreviewLayout(HWND window) {
        GetClientRect(window, &client);
        panelTop = ui(66);
        panelBar = {client.right - ui(14), panelTop, client.right, client.bottom};
        panel = {panelBar.left - ui(360), panelTop, panelBar.left, client.bottom};
        chartBar = {panel.left - ui(20), 0, panel.left - ui(6), client.bottom};
        chart = {0, 0, chartBar.left, client.bottom};
        lanesLeft = ui(52);
        lanesRight = lanesLeft + ui(gChartPreview.lanesWidth);
        base = client.bottom - ui(16);
        beatHeight = std::max(1, ui(64));
        viewBeats = base / beatHeight;
        maxScroll = std::max(0.0, gChartPreview.endBeat - viewBeats);
        buttonHeight = std::max(1, ui(34));
        maxPanelScroll = std::max(0, static_cast<int>(gChartPreview.buttons.size()) * buttonHeight + ui(12) -
            (static_cast<int>(client.bottom) - panelTop));
    }
    // Far-off places are only ever off the view, so they are brought near enough for an int.
    int y(double beat) const { return base - static_cast<int>(std::clamp((beat - gChartPreview.scroll) * beatHeight, -1e5, 1e5)); }
    RECT button(std::size_t index) const {
        const int top = panelTop + ui(6) + static_cast<int>(index) * buttonHeight - gChartPreview.panelScroll;
        return {panel.left + ui(6), top + ui(2), panel.right - ui(6), top + buttonHeight - ui(2)};
    }
    RECT practiceButton() const { return {panel.left + ui(6), ui(30), panel.right - ui(6), ui(62)}; }
    int practiceBar(int y) const {
        const double beat = gChartPreview.scroll + (base - y + 0.5) / beatHeight;
        const auto next = std::upper_bound(gChartPreview.bars.begin(), gChartPreview.bars.end(), beat);
        return std::max(0, static_cast<int>(next - gChartPreview.bars.begin()) - 1);
    }
    // position: 0 at the top of the track, 1 at its end. Empty when everything is in view.
    static RECT thumb(const RECT& track, double visible, double position) {
        if (visible >= 1) return {};
        const int height = std::max(ui(28), static_cast<int>((track.bottom - track.top) * visible));
        const int top = track.top + static_cast<int>((track.bottom - track.top - height) * std::clamp(position, 0.0, 1.0));
        return {track.left + ui(3), top, track.right - ui(3), top + height};
    }
    RECT chartThumb() const {
        return thumb(chartBar, viewBeats / std::max(viewBeats, gChartPreview.endBeat), maxScroll > 0 ? 1 - gChartPreview.scroll / maxScroll : 0);
    }
    RECT panelThumb() const {
        return thumb(panelBar, static_cast<double>(client.bottom - panelTop) / std::max<LONG>(1, client.bottom - panelTop + maxPanelScroll),
            maxPanelScroll > 0 ? static_cast<double>(gChartPreview.panelScroll) / maxPanelScroll : 0);
    }
    // The position that puts the middle of the thumb at y.
    static double positionAt(const RECT& track, const RECT& thumb, int y) {
        const int height = thumb.bottom - thumb.top, room = track.bottom - track.top - height;
        return room > 0 ? std::clamp(static_cast<double>(y - height / 2 - track.top) / room, 0.0, 1.0) : 0;
    }
};

void startChartPreviewPractice() {
    const auto& preview = gChartPreview;
    if (preview.practiceAnchor < 0 || gLoading || gPlaying || gCourse.active()) return;
    const auto chart = std::find_if(gCharts.begin(), gCharts.end(), [&](const auto& item) { return item.path == preview.path; });
    if (chart == gCharts.end()) {
        MessageBeep(MB_ICONWARNING);
        return;
    }
    const int first = std::min(preview.practiceAnchor, preview.practiceEdge);
    const int after = std::max(preview.practiceAnchor, preview.practiceEdge) + 1;
    PreviewPracticeRequest request{preview.barTimes[first],
        after < static_cast<int>(preview.barTimes.size()) ? preview.barTimes[after] : preview.practiceEndTime, {}};
    for (const auto& branch : preview.branches) request.branches.push_back(branch.selected);
    const auto path = preview.path;
    closeChartWindow();
    if (gShowingResult) showBrowseView();
    const auto current = std::find_if(gCharts.begin(), gCharts.end(), [&](const auto& item) { return item.path == path; });
    if (current != gCharts.end())
        beginSelectedChart(true, false, {}, static_cast<int>(current - gCharts.begin()), std::move(request));
}

void scrollChartPreview(HWND window, double beat) {
    gChartPreview.scroll = std::clamp(beat, 0.0, ChartPreviewLayout(window).maxScroll);
    InvalidateRect(window, nullptr, FALSE);
}
void scrollChartPreviewPanel(HWND window, int offset) {
    gChartPreview.panelScroll = std::clamp(offset, 0, ChartPreviewLayout(window).maxPanelScroll);
    InvalidateRect(window, nullptr, FALSE);
}
void jumpChartPreview(HWND window, double beat, double endBeat) {
    gChartPreview.flashBeat = beat;
    gChartPreview.flashEnd = endBeat;
    gChartPreview.flashing = true;
    SetTimer(window, ID_CHART_PREVIEW_FLASH, 1500, nullptr);
    scrollChartPreview(window, beat - ChartPreviewLayout(window).viewBeats / 4);
}

// Shows the chart with another branch of one block. The rest keep theirs, also where the change makes the
// file draw more or fewer of them.
void stepChartPreviewBranch(HWND window, int branch, int step) {
    auto& preview = gChartPreview;
    std::vector<int> choices;
    for (const auto& item : preview.branches) choices.push_back(item.selected);
    const auto& current = preview.branches[static_cast<std::size_t>(branch)];
    choices[static_cast<std::size_t>(branch)] = step > 0 ? (current.selected >= current.choices ? 1 : current.selected + 1)
                                                         : (current.selected <= 1 ? current.choices : current.selected - 1);
    try {
        auto next = gatherChartPreview(preview.path, std::move(choices));
        next.scroll = preview.scroll;
        next.panelScroll = preview.panelScroll;
        next.hover = preview.hover;
        preview = std::move(next);
    } catch (const std::exception&) {
        MessageBeep(MB_ICONWARNING); // nothing that can be shown in this branch; the last one stays
        return;
    }
    scrollChartPreviewPanel(window, preview.panelScroll);
    for (const auto& button : preview.buttons)
        if (button.branch == branch) { jumpChartPreview(window, button.beat, button.endBeat); break; }
}

void paintChartPreview(HDC dc, const ChartPreviewLayout& layout) {
    const auto& preview = gChartPreview;
    const double low = preview.scroll - 1, high = preview.scroll + layout.viewBeats + 1;
    const int left = layout.lanesLeft, right = layout.lanesRight;
    fillRect(dc, layout.client, uiBackground());
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, gSmallFont);
    const auto laneRect = [&](const ChartPreview::Lane& lane, int top, int bottom) {
        return RECT{left + ui(lane.left) + 1, top, left + ui(lane.left + lane.width), bottom};
    };
    for (const auto& lane : preview.lanes) fillRect(dc, laneRect(lane, 0, layout.client.bottom), lane.back);
    if (preview.practiceAnchor >= 0) {
        const int first = std::min(preview.practiceAnchor, preview.practiceEdge);
        const int after = std::max(preview.practiceAnchor, preview.practiceEdge) + 1;
        const double end = after < static_cast<int>(preview.bars.size()) ? preview.bars[after] : preview.practiceEndBeat;
        fillRect(dc, {left, layout.y(end), right, layout.y(preview.bars[first]) + 1}, RGB(42, 83, 92));
    }
    if (preview.flashing)
        fillRect(dc, {left, layout.y(preview.flashEnd) - ui(3), right, layout.y(preview.flashBeat) + ui(3)}, RGB(110, 98, 30));

    // Bars with their numbers, and a faint line on every beat counted from the bar.
    auto bar = std::lower_bound(preview.bars.begin(), preview.bars.end(), low);
    if (bar != preview.bars.begin()) --bar;
    for (; bar != preview.bars.end() && *bar <= high; ++bar) {
        const double next = std::next(bar) == preview.bars.end() ? preview.endBeat : *std::next(bar);
        for (double beat = *bar + std::max(1.0, std::floor(low - *bar)); beat < std::min(next, high) - 1e-6; ++beat)
            fillRect(dc, {left, layout.y(beat), right, layout.y(beat) + 1}, RGB(70, 70, 70));
        const int y = layout.y(*bar);
        fillRect(dc, {left - ui(6), y, right, y + 1}, RGB(150, 150, 150));
        RECT label{0, y - ui(20), left - ui(8), y + ui(2)};
        SetTextColor(dc, uiMuted());
        DrawTextW(dc, std::to_wstring(bar - preview.bars.begin()).c_str(), -1, &label, DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
    }

    // Marks: a line across the lanes and its text beside them. Texts on one spot stack upwards; what would
    // land far from its line is left to the buttons.
    auto mark = std::lower_bound(preview.marks.begin(), preview.marks.end(), low, [](const auto& item, double beat) { return item.beat < beat; });
    int free = layout.client.bottom + ui(200);
    for (; mark != preview.marks.end() && mark->beat <= high; ++mark) {
        const int y = layout.y(mark->beat);
        fillRect(dc, {left, y - 1, right + ui(8), y + 1}, mark->color);
        const int bottom = std::min(y + ui(9), free);
        if (y - bottom > ui(70)) continue;
        RECT label{right + ui(12), bottom - ui(18), layout.chart.right - ui(4), bottom};
        // The pastel marks are too pale to read as text on the light background.
        SetTextColor(dc, gLightUi ? RGB(GetRValue(mark->color) / 2, GetGValue(mark->color) / 2, GetBValue(mark->color) / 2) : mark->color);
        DrawTextW(dc, mark->text.c_str(), -1, &label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        free = bottom - ui(18);
    }

    const int noteHeight = std::max(3, ui(8));
    for (const auto& object : preview.objects) {
        if (object.beat > high || object.endBeat < low) continue;
        const auto& lane = preview.lanes[object.lane];
        const int y = layout.y(object.beat);
        if (object.mine) {
            const RECT box = laneRect(lane, y - noteHeight, y);
            fillRect(dc, box, previewMineColor);
            fillRect(dc, {box.left + 2, box.top + 2, box.right - 2, box.bottom - 2}, RGB(30, 20, 14));
            continue;
        }
        if (object.endBeat > object.beat) {
            const COLORREF body = RGB(GetRValue(lane.note) * 6 / 10, GetGValue(lane.note) * 6 / 10, GetBValue(lane.note) * 6 / 10);
            const RECT hold = laneRect(lane, layout.y(object.endBeat) - noteHeight, y);
            fillRect(dc, {hold.left + ui(4), hold.top, hold.right - ui(4), hold.bottom}, body);
            fillRect(dc, {hold.left, hold.top, hold.right, hold.top + noteHeight}, lane.note);
        }
        fillRect(dc, laneRect(lane, y - noteHeight, y), lane.note);
    }
    if (preview.flashing)
        for (const double beat : {preview.flashBeat, preview.flashEnd})
            fillRect(dc, {left - ui(6), layout.y(beat) - 1, right, layout.y(beat) + 1}, previewFlashColor);

    fillRect(dc, {layout.chartBar.left, 0, layout.client.right, layout.client.bottom}, uiBackground());
    for (std::size_t i = static_cast<std::size_t>(preview.panelScroll / layout.buttonHeight); i < preview.buttons.size(); ++i) {
        RECT box = layout.button(i);
        if (box.top >= layout.client.bottom) break;
        const auto& button = preview.buttons[i];
        fillRect(dc, box, static_cast<int>(i) == preview.hover ? (gLightUi ? uiHover() : RGB(0x48, 0x48, 0x48)) : uiButton());
        SetTextColor(dc, uiForeground());
        if (button.branch >= 0) {
            const auto& branch = preview.branches[static_cast<std::size_t>(button.branch)];
            RECT step{box.right - ui(96), box.top, box.right, box.bottom};
            fillRect(dc, {step.left, step.top, step.left + 1, step.bottom}, uiBackground());
            const auto state = std::to_wstring(branch.selected) + L"/" + std::to_wstring(branch.choices);
            DrawTextW(dc, state.c_str(), -1, &step, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            RECT arrow{step.left + ui(6), step.top, step.right - ui(6), step.bottom};
            DrawTextW(dc, L"◀", -1, &arrow, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextW(dc, L"▶", -1, &arrow, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            box.right = step.left;
        }
        box.left += ui(10);
        box.right -= ui(6);
        DrawTextW(dc, button.text.c_str(), -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    for (const RECT& thumb : {layout.chartThumb(), layout.panelThumb()})
        if (!IsRectEmpty(&thumb)) fillRect(dc, thumb, RGB(0x60, 0x60, 0x60));
    fillRect(dc, {layout.panel.left, 0, layout.client.right, layout.panel.top}, uiBackground());
    const bool canPractice = preview.practiceAnchor >= 0 && !gCourse.active();
    RECT hint{layout.panel.left + ui(8), 0, layout.panel.right, ui(29)};
    const auto text = gCourse.active() ? chartUiText(L"코스 종료 후 구간 연습 가능") : preview.practiceAnchor < 0
        ? chartUiText(L"레인에서 마디를 드래그하세요")
        : chartUiText(L"마디") + L" " + std::to_wstring(std::min(preview.practiceAnchor, preview.practiceEdge)) +
          L" – " + std::to_wstring(std::max(preview.practiceAnchor, preview.practiceEdge));
    SetTextColor(dc, uiForeground());
    DrawTextW(dc, text.c_str(), -1, &hint, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT practice = layout.practiceButton();
    fillRect(dc, practice, canPractice ? RGB(40, 90, 103) : uiButton());
    SetTextColor(dc, canPractice ? RGB(240, 250, 255) : uiMuted());
    DrawTextW(dc, chartUiText(L"이 구간 연습 (Enter)").c_str(), -1, &practice, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

LRESULT CALLBACK chartPreviewProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    using Drag = ChartPreview::Drag;
    auto& preview = gChartPreview;
    const POINT pointer{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    const auto buttonAt = [&](const ChartPreviewLayout& layout) {
        if (!PtInRect(&layout.panel, pointer)) return -1;
        const int index = (pointer.y - layout.panelTop + preview.panelScroll - ui(6)) / layout.buttonHeight;
        if (index < 0 || index >= static_cast<int>(preview.buttons.size())) return -1;
        const RECT box = layout.button(static_cast<std::size_t>(index));
        return PtInRect(&box, pointer) ? index : -1;
    };
    const auto dragBar = [&](const ChartPreviewLayout& layout) {
        if (preview.drag == Drag::ChartBar)
            scrollChartPreview(window, layout.maxScroll * (1 - ChartPreviewLayout::positionAt(layout.chartBar, layout.chartThumb(), pointer.y)));
        else
            scrollChartPreviewPanel(window, static_cast<int>(layout.maxPanelScroll * ChartPreviewLayout::positionAt(layout.panelBar, layout.panelThumb(), pointer.y)));
    };
    switch (message) {
    case WM_KEYDOWN: {
        const double page = ChartPreviewLayout(window).viewBeats * 0.9;
        switch (wParam) { // the chart goes up, so up is later
        case VK_UP: scrollChartPreview(window, preview.scroll + 1); break;
        case VK_DOWN: scrollChartPreview(window, preview.scroll - 1); break;
        case VK_PRIOR: scrollChartPreview(window, preview.scroll + page); break;
        case VK_NEXT: scrollChartPreview(window, preview.scroll - page); break;
        case VK_HOME: scrollChartPreview(window, 0); break;
        case VK_END: scrollChartPreview(window, preview.endBeat); break;
        }
        return 0;
    }
    // On release: a press would leave the key's repeat to the game window.
    case WM_KEYUP:
        if (wParam == VK_ESCAPE) closeChartWindow();
        if (wParam == VK_RETURN) startChartPreviewPractice();
        return 0;
    case WM_MOUSEWHEEL: {
        const double notches = static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
        POINT at = pointer; // screen coordinates in this message
        ScreenToClient(window, &at);
        const ChartPreviewLayout layout(window);
        if (at.x >= layout.panel.left) scrollChartPreviewPanel(window, preview.panelScroll - static_cast<int>(notches * layout.buttonHeight * 3));
        else {
            scrollChartPreview(window, preview.scroll + notches * 2);
            if (preview.drag == Drag::PracticeRange) preview.practiceEdge = layout.practiceBar(at.y);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        const ChartPreviewLayout layout(window);
        const RECT practice = layout.practiceButton();
        if (PtInRect(&practice, pointer)) {
            startChartPreviewPractice();
            return 0;
        }
        if (PtInRect(&layout.chart, pointer) && pointer.x < layout.lanesRight) {
            preview.practiceEdge = layout.practiceBar(pointer.y);
            if (!(wParam & MK_SHIFT) || preview.practiceAnchor < 0) preview.practiceAnchor = preview.practiceEdge;
            preview.drag = Drag::PracticeRange;
            SetCapture(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (const int index = buttonAt(layout); index >= 0) {
            const auto button = preview.buttons[static_cast<std::size_t>(index)];
            const RECT box = layout.button(static_cast<std::size_t>(index));
            if (button.branch >= 0 && pointer.x >= box.right - ui(96))
                stepChartPreviewBranch(window, button.branch, pointer.x >= box.right - ui(48) ? 1 : -1);
            else jumpChartPreview(window, button.beat, button.endBeat);
            return 0;
        }
        preview.drag = PtInRect(&layout.chart, pointer) ? Drag::Chart : PtInRect(&layout.chartBar, pointer) ? Drag::ChartBar :
            PtInRect(&layout.panelBar, pointer) ? Drag::PanelBar : Drag::None;
        if (preview.drag == Drag::None) return 0;
        preview.dragY = pointer.y;
        SetCapture(window);
        if (preview.drag != Drag::Chart) dragBar(layout);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const ChartPreviewLayout layout(window);
        if (preview.drag == Drag::PracticeRange) {
            preview.practiceEdge = layout.practiceBar(std::clamp(pointer.y, 0L, std::max(0L, layout.chart.bottom - 1)));
            InvalidateRect(window, nullptr, FALSE);
        } else if (preview.drag == Drag::Chart) {
            scrollChartPreview(window, preview.scroll + (pointer.y - preview.dragY) / layout.beatHeight);
            preview.dragY = pointer.y;
        } else if (preview.drag != Drag::None) {
            dragBar(layout);
        } else if (const int index = buttonAt(layout); index != preview.hover) {
            preview.hover = index;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        preview.hover = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (preview.drag != Drag::None) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        preview.drag = Drag::None;
        return 0;
    case WM_TIMER:
        if (wParam == ID_CHART_PREVIEW_FLASH) {
            KillTimer(window, ID_CHART_PREVIEW_FLASH);
            preview.flashing = false;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_CLOSE:
        closeChartWindow();
        return 0;
    case WM_DESTROY:
        gChartWindow = nullptr;
        preview = {};
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC screen = BeginPaint(window, &paint);
        const ChartPreviewLayout layout(window);
        const HDC dc = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, layout.client.right, layout.client.bottom);
        if (dc && bitmap) {
            const HGDIOBJ oldBitmap = SelectObject(dc, bitmap), oldFont = SelectObject(dc, gSmallFont);
            paintChartPreview(dc, layout);
            BitBlt(screen, 0, 0, layout.client.right, layout.client.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, oldFont);
            SelectObject(dc, oldBitmap);
        }
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void openChartPreviewWindow() {
    const int index = chartWindowIndex();
    if (gChartWindow || index < 0) return;
    const auto& chart = gCharts[static_cast<std::size_t>(index)];
    const auto title = chartUiText(L"채보 미리보기") + L" - " + chart.title;
    try {
        gChartPreview = gatherChartPreview(chart.path, {});
    } catch (const std::exception&) {
        setStatus(chartUiText(L"채보 정보를 읽을 수 없습니다. 파일 경로와 채보를 확인하세요."));
        return;
    }
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const int width = ui(52) + ui(gChartPreview.lanesWidth) + ui(170) + ui(20) + ui(360) + ui(14);
    createChartWindow(L"SoluthmChartPreview", chartPreviewProc, title, width, 0);
}
