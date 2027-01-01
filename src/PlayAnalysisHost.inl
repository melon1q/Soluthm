// The window behind the menu bar's "play history analysis". It opens on two square buttons: the play history and
// the skill profile (SkillProfileHost.inl). The history is every saved play as a list, and one play in detail
// on another page of the same window. The history file keeps totals and a replay per play; the detail comes
// from running that replay through the play's own judgement again (judgeReplaySilently), so older plays have
// it too. It is shown only when the replay reproduces the result it was saved with.
// A play has a second page with the patterns of its chart (PatternAnalysisHost.inl).
// Included from Main.cpp after the chart windows, before the top menu bar.
constexpr UINT WM_PLAY_ANALYSIS_LIST = WM_APP + 133, WM_PLAY_ANALYSIS_DETAIL = WM_APP + 134, WM_PATTERN_ANALYSIS = WM_APP + 135, WM_SKILL_PROFILE = WM_APP + 136;

// The chart a replay was judged on and what the play got of each note, for the pattern page.
struct PlayedNotes { bms::Chart chart; std::vector<float> credit; };
struct PlayAnalysisResult {
    std::shared_ptr<const bms::PlayAnalysis> data; // null when it could not be worked out
    std::shared_ptr<const PlayedNotes> played;     // with data; the window hands it to the pattern worker
    double border{};                               // the gauge's clear border, 0 for one that fails when empty
    bms::ChartMode mode{bms::ChartMode::Unknown};
    const wchar_t* reason{};                       // why there is no data
};

// The chart as the play had it: the loading worker's steps, then prepareSelectedChartData's lane options.
bms::Chart chartOfReplay(const std::filesystem::path& path, const bms::ReplayData& replay, const std::wstring& rule) {
    bms::BmsParser parser(false, 0, false);
    parser.useSeeds(replay.controlSeed, replay.optionSeed);
    auto chart = parser.parse(path).chart;
    if (const auto mode = bms::selectedLongNoteMode(chart, bms::ruleLongNoteChoice(rule)); mode != chart.longNoteMode) {
        chart.longNoteMode = mode;
        for (auto& note : chart.notes) if (note.longNote()) note.mode = mode;
    }
    bms::applyAssists(chart, (replay.assists & 1) != 0, (replay.assists & 2) != 0);
    bms::applyExtraLongNotes(chart, static_cast<bms::ExtraLongNote>(std::min((replay.assists >> 5) & 7, bms::extraLongNoteCount - 1)), chart.optionSeed);
    bms::applyExtraNotes(chart, (replay.assists >> 3) & 3);
    chart.expandJudge = (replay.assists & 4) != 0;
    bms::applyDpOption(chart, bms::dpOptionFromInt(replay.dpOption));
    chart.courseJudgeLimit = 0;
    const auto trainer = replay.trainer ? std::to_wstring(replay.trainer) : std::wstring{};
    if (!bms::validTrainer(trainer)) throw std::runtime_error("bad trainer pattern");
    const auto lanes = trainer.empty() ? bms::laneOptionFromInt(replay.laneOption) : bms::LaneOption::Random;
    const bool correctSRandom = replay.sRandomCorrection == 1;
    if (replay.adaptive && !bms::applyLaneArrangement(chart, replay.adaptive->lanes)) throw std::runtime_error("bad adaptive lanes");
    bms::applyLaneOption(chart, lanes, replay.laneSeed, 0, trainer, correctSRandom);
    bms::applyLaneOption(chart, bms::laneOptionFromInt(replay.laneOption2P), replay.laneSeed, 1, {}, correctSRandom);
    return chart;
}

// The judgement works on the play's globals. On the select screen they still hold the last play, and the library's
// own chart is in the list, so the pass gets a clean state and everything is put back when it ends.
class PlayAnalysisState {
    int index_, active_ = gActiveChartIndex;
    bms::Chart chart_;
    ResultScore score_ = gResultScore;
    BattleTally tally_ = gBattleTally;
    PlayFeedback feedback_ = gFeedback;
    GrooveGauge gauge_ = gGrooveGauge;
    bms::TimingStats timing_ = gTimingStats;
    bms::ForcedOptions options_ = gChartOptions;
    PitchSettings pitch_ = gPlayPitch;
    std::shared_ptr<const bms::ReplayData> replay_ = gReplay;
    bool autoplay_ = std::exchange(gAutoplay, false), practice_ = std::exchange(gPractice.enabled, false),
        standby_ = std::exchange(gPracticeStandby, false), benchmark_ = std::exchange(gNoInputBenchmark, false),
        playing_ = gPlaying, paused_ = gPaused;
    double playhead_ = gPlayhead;
    size_t bgaEvent_ = gBgaEventIndex;
    int side_ = gJudgedSide, lane_ = gJudgedLane;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    decltype(gLr2Play) lr2_ = gLr2Play;
#endif
public:
    PlayAnalysisState(int index, bms::Chart chart) : index_(index), chart_(std::exchange(gCharts[static_cast<size_t>(index)], std::move(chart))) {
        const auto& played = gCharts[static_cast<size_t>(index)];
        gActiveChartIndex = index;
        gChartOptions = bms::forcedOptions(played);
        gPlayPitch = PitchSettings{};
        gBgaEventIndex = played.bga.size(); // no pictures
#ifdef BMS_ENABLE_SKIN_BINDINGS
        gLr2Play.resetTimers(0); // an ending left over from the last play would stop the replay
#endif
    }
    PlayAnalysisState(const PlayAnalysisState&) = delete;
    PlayAnalysisState& operator=(const PlayAnalysisState&) = delete;
    ~PlayAnalysisState() {
        gPlayAnalysis = nullptr;
        gGhostPass = false;
        gReplayClock.reset();
        gReplayCursor.clear();
        gCharts[static_cast<size_t>(index_)] = std::move(chart_);
        gActiveChartIndex = active_;
        gResultScore = score_; gBattleTally = tally_; gFeedback = std::move(feedback_); gGrooveGauge = gauge_;
        gTimingStats = timing_; gChartOptions = std::move(options_); gPlayPitch = pitch_; gReplay = std::move(replay_);
        gAutoplay = autoplay_; gPractice.enabled = practice_; gPracticeStandby = standby_; gNoInputBenchmark = benchmark_;
        gPlaying = playing_; gPaused = paused_; gPlayhead = playhead_;
        gBgaEventIndex = bgaEvent_; gJudgedSide = side_; gJudgedLane = lane_;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        gLr2Play = std::move(lr2_);
#endif
        gHit.clear(); gMineHit.clear(); gLingeringLongNotes.clear(); gReleasedLongNotes.clear();
        gHolds.fill(LongNoteHold{}); gPressed.fill(false);
        gKeyBeams.reset(); gScratchDisc.reset();
        gJudgementText.clear(); gJudgementUntil = {};
    }
};

// Works out one kept replay of gCharts[index], on the window thread. Select screen only.
PlayAnalysisResult analyzePlay(int index, const std::shared_ptr<const bms::ReplayData>& replay, const std::wstring& rule) {
    PlayAnalysisResult out;
    out.reason = L"채보를 읽을 수 없어 상세 분석을 할 수 없습니다.";
    if (!replay || index < 0 || index >= static_cast<int>(gCharts.size()) || gPlaying || gLoading) return out;
    try {
        auto chart = chartOfReplay(gCharts[static_cast<size_t>(index)].path, *replay, rule);
        out.mode = chart.mode;
        if (chart.notes.empty()) return out;
        if (chartRecordId(chart).key != replay->chartKey || bms::replayLayoutFingerprint(chart) != replay->layout) {
            out.reason = L"채보 파일이 플레이할 때와 달라 상세 분석을 할 수 없습니다.";
            return out;
        }
        const double duration = std::max(chart.durationSeconds, chart.notes.back().timeSeconds);
        auto analysis = std::make_shared<bms::PlayAnalysis>();
        const PlayAnalysisState state(index, std::move(chart));
        const bool same = judgeReplaySilently(gCharts[static_cast<size_t>(index)], replay,
            [&] { analysis->begin(duration, gGrooveGauge.value(), gCharts[static_cast<size_t>(index)].notes.size()); gPlayAnalysis = analysis.get(); },
            [&](const bms::ReplayEvent& event) { analysis->gauge(event.playhead, gGrooveGauge.value()); });
        gPlayAnalysis = nullptr;
        out.border = gGrooveGauge.chartBorder();
        if (same) {
            auto& judged = gCharts[static_cast<size_t>(index)]; // `state` puts the library's own back
            auto credit = analysis->credit(judged);
            out.played = std::make_shared<const PlayedNotes>(PlayedNotes{std::move(judged), std::move(credit)});
            out.data = std::move(analysis);
            out.reason = nullptr;
        }
        else out.reason = L"리플레이가 저장된 결과를 재현하지 못해 상세 분석을 할 수 없습니다.";
    } catch (const std::exception&) {
        out.data.reset(); out.played.reset();
    }
    return out;
}

struct PlayAnalysisRow {
    bms::history::Play play;
    std::wstring title; // empty when the library has no such chart
    std::wstring words; // title and artist in lower case, for the search
};
struct PlayAnalysisDetail { std::optional<std::string> replay; std::optional<bms::history::Play> previous; };

enum class PlayAnalysisView { home, history, skill };
struct PlayAnalysisWindow {
    static constexpr int playLimit = 1000;
    PlayAnalysisView view = PlayAnalysisView::home;
    int choice{}; // the home button that Enter opens
    std::vector<PlayAnalysisRow> rows;
    std::vector<int> shown; // indices into rows, after the filter
    bool loaded{}, hideQuits{};
    HWND search{};
    std::vector<std::wstring> query; // every word has to be found
    int selected{}, listScroll{};
    int open = -1;          // the row on the detail page, -1 on the list; only in the history view
    bool working{};
    int detailScroll{}, detailHeight{};
    int skillScroll{}, skillHeight{};
    bool fromSkill{};       // the open play was chosen in the skill profile and leads back there
    std::optional<bms::history::Play> previous;
    std::shared_ptr<const bms::ReplayData> replay;
    PlayAnalysisResult result;
    POINT mouse{-1, -1};
    bool escapeDown{};
    int wheel{};
};
PlayAnalysisWindow gPlayAnalysisWindow;
WPARAM gPlayAnalysisRequest{}; // the latest question to the history worker; older answers are dropped

struct PlayAnalysisLayout {
    RECT client{}, top{}, back{}, search{}, filter{}, count{}, replay{}, body{};
    std::array<RECT, 2> tabs{}; // the play, its chart's patterns; under the bar of the detail page
    std::array<RECT, 2> choices{}; // the squares of the home page
    int rowHeight = ui(28), margin = ui(20), tabHeight = ui(34);
    explicit PlayAnalysisLayout(HWND window) {
        GetClientRect(window, &client);
        const int height = ui(48), pad = ui(9);
        top = {0, 0, client.right, height};
        back = {ui(12), pad, ui(112), height - pad};
        count = {client.right - margin - ui(110), pad, client.right - margin, height - pad};
        filter = {count.left - ui(200), pad, count.left, height - pad};
        search = {back.right + ui(12), pad, filter.left - ui(20), height - pad};
        replay = {client.right - ui(152), pad, client.right - ui(12), height - pad};
        for (int i = 0; i < 2; ++i) tabs[static_cast<size_t>(i)] = {margin + i * ui(128), height, margin + i * ui(128) + ui(120), height + tabHeight};
        const int gap = ui(32), side = std::max<int>(1, std::min<int>({ui(260), (client.right - margin * 2 - gap) / 2, client.bottom - margin * 2}));
        const int left = (client.right - side * 2 - gap) / 2, upper = (client.bottom - side) / 2;
        for (int i = 0; i < 2; ++i) choices[static_cast<size_t>(i)] = {left + i * (side + gap), upper, left + i * (side + gap) + side, upper + side};
        // The list has its column titles above the rows, the detail page its tabs.
        body = {0, height + (gPlayAnalysisWindow.view == PlayAnalysisView::skill ? 0 : gPlayAnalysisWindow.open < 0 ? rowHeight : tabHeight), client.right, std::max<LONG>(client.bottom, height + rowHeight)};
    }
    int visible() const { return body.bottom - body.top; }
};

int playAnalysisContentHeight(const PlayAnalysisLayout& layout) {
    const auto& state = gPlayAnalysisWindow;
    if (state.view == PlayAnalysisView::skill) return state.skillHeight;
    return state.open < 0 ? static_cast<int>(state.shown.size()) * layout.rowHeight : state.detailHeight;
}
int& playAnalysisScroll() {
    if (gPlayAnalysisWindow.view == PlayAnalysisView::skill) return gPlayAnalysisWindow.skillScroll;
    return gPlayAnalysisWindow.open < 0 ? gPlayAnalysisWindow.listScroll : gPlayAnalysisWindow.detailScroll;
}

void syncPlayAnalysisScroll(HWND window) {
    if (gPlayAnalysisWindow.view == PlayAnalysisView::home) { InvalidateRect(window, nullptr, FALSE); return; } // nothing to scroll
    const PlayAnalysisLayout layout(window);
    const int height = playAnalysisContentHeight(layout);
    int& scroll = playAnalysisScroll();
    scroll = std::clamp(scroll, 0, std::max(0, height - layout.visible()));
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0, std::max(0, height - 1),
        static_cast<UINT>(std::max(0, layout.visible())), scroll, 0};
    SetScrollInfo(window, SB_VERT, &info, TRUE);
    InvalidateRect(window, nullptr, FALSE);
}
void scrollPlayAnalysis(HWND window, int to) {
    if (gPlayAnalysisWindow.view == PlayAnalysisView::home) return;
    playAnalysisScroll() = to;
    syncPlayAnalysisScroll(window);
}
void enterSkillProfile(HWND window); // SkillProfileHost.inl
void leaveSkillProfile(HWND window);
// The list keeps its search, selection and scroll position while another view is shown.
void showPlayAnalysisView(HWND window, PlayAnalysisView view) {
    auto& state = gPlayAnalysisWindow;
    const bool history = view == PlayAnalysisView::history, skill = view == PlayAnalysisView::skill;
    SetFocus(window);
    if (state.view == PlayAnalysisView::skill && !skill) leaveSkillProfile(window);
    state.view = view;
    ShowWindow(state.search, history && state.open < 0 ? SW_SHOWNA : SW_HIDE);
    ShowScrollBar(window, SB_VERT, history || skill);
    syncPlayAnalysisScroll(window);
    if (skill) enterSkillProfile(window);
}
void openPlayAnalysisChoice(HWND window, int choice) {
    gPlayAnalysisWindow.choice = choice;
    showPlayAnalysisView(window, choice ? PlayAnalysisView::skill : PlayAnalysisView::history);
}

// The pattern page (PatternAnalysisHost.inl)
bool patternPageShown();
void showPatternPage(HWND window, bool shown);
void clearPatternPage();
void requestPatterns(const bms::history::Play& play, const std::wstring& title, int chart, std::shared_ptr<const bms::ReplayData> replay,
    std::shared_ptr<const PlayedNotes> played);

void filterPlayAnalysis() {
    auto& state = gPlayAnalysisWindow;
    const int kept = state.selected >= 0 && state.selected < static_cast<int>(state.shown.size()) ? state.shown[static_cast<size_t>(state.selected)] : 0;
    state.shown.clear();
    state.selected = 0;
    for (int i = 0; i < static_cast<int>(state.rows.size()); ++i) {
        const auto& row = state.rows[static_cast<size_t>(i)];
        if (state.hideQuits && row.play.abandoned) continue;
        if (!std::all_of(state.query.begin(), state.query.end(), [&](const auto& word) { return row.words.find(word) != std::wstring::npos; })) continue;
        if (i <= kept) state.selected = static_cast<int>(state.shown.size());
        state.shown.push_back(i);
    }
}
void selectPlayAnalysisRow(HWND window, int row) {
    auto& state = gPlayAnalysisWindow;
    if (state.shown.empty()) return;
    const PlayAnalysisLayout layout(window);
    state.selected = std::clamp(row, 0, static_cast<int>(state.shown.size()) - 1);
    const int top = state.selected * layout.rowHeight;
    int scroll = state.listScroll;
    if (top < scroll) scroll = top;
    if (top + layout.rowHeight > scroll + layout.visible()) scroll = top + layout.rowHeight - layout.visible();
    scrollPlayAnalysis(window, scroll);
}

void searchPlayAnalysis(HWND window) {
    auto& state = gPlayAnalysisWindow;
    wchar_t text[128]{};
    GetWindowTextW(state.search, text, static_cast<int>(std::size(text)));
    std::wistringstream words(bms::toLower(text));
    state.query.assign(std::istream_iterator<std::wstring, wchar_t>(words), {});
    filterPlayAnalysis();
    state.selected = state.listScroll = 0; // the first match
    syncPlayAnalysisScroll(window);
}
// The search box has the keyboard, but the keys that move through and open the list still do so.
LRESULT CALLBACK playAnalysisSearchProc(HWND edit, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    const HWND window = GetParent(edit);
    if (message == WM_KEYDOWN) {
        switch (wParam) {
        case VK_ESCAPE: // clears the search first; only another press leaves the list
            if (lParam & (1LL << 30)) return 0;
            if (GetWindowTextLengthW(edit)) { SetWindowTextW(edit, L""); return 0; }
            return SendMessageW(window, message, wParam, lParam);
        case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT: case VK_RETURN: return SendMessageW(window, message, wParam, lParam);
        case VK_TAB: SetFocus(window); return 0;
        }
    }
    if (message == WM_KEYUP && wParam == VK_ESCAPE) return SendMessageW(window, message, wParam, lParam);
    if (message == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB)) return 0; // no beep
    if (message == WM_NCDESTROY) RemoveWindowSubclass(edit, playAnalysisSearchProc, id);
    return DefSubclassProc(edit, message, wParam, lParam);
}
// A plain edit control inside the rounded box that the list page draws.
void createPlayAnalysisSearch(HWND window) {
    auto& state = gPlayAnalysisWindow;
    SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | WS_CLIPCHILDREN);
    const RECT box = PlayAnalysisLayout(window).search;
    TEXTMETRICW metrics{};
    const HDC dc = GetDC(window);
    const HGDIOBJ previous = SelectObject(dc, gSmallFont);
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, previous);
    ReleaseDC(window, dc);
    const int height = std::min<int>(metrics.tmHeight, box.bottom - box.top - 2), pad = ui(10);
    state.search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, box.left + pad, (box.top + box.bottom - height) / 2,
        box.right - box.left - pad * 2, height, window, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!state.search) return;
    SendMessageW(state.search, WM_SETFONT, reinterpret_cast<WPARAM>(gSmallFont), FALSE);
    SendMessageW(state.search, EM_SETLIMITTEXT, 100, 0);
    SendMessageW(state.search, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(chartUiText(L"곡명, 아티스트 검색 (Ctrl+F)").c_str()));
    SetWindowSubclass(state.search, playAnalysisSearchProc, 1, 0);
}

// The library's chart for a record key now; the library may have been replaced since the window opened.
int playAnalysisChart(const std::wstring& key) {
    for (size_t i = 0; i < gChartRecordKeys.size() && i < gCharts.size(); ++i) {
        std::error_code error;
        if (gChartRecordKeys[i] == key && std::filesystem::is_regular_file(gCharts[i].path, error)) return static_cast<int>(i);
    }
    return -1;
}

std::wstring playAnalysisDate(long long at, const wchar_t* format) {
    wchar_t text[40]{};
    const time_t seconds = static_cast<time_t>(at);
    tm local{};
    if (!localtime_s(&local, &seconds)) wcsftime(text, 40, format, &local);
    return text;
}
std::wstring playAnalysisLamp(const bms::history::Play& play) {
    if (play.abandoned) return chartUiText(L"중단");
    constexpr const wchar_t* lamps[]{L"FAILED", L"ASSIST EASY", L"EASY", L"NORMAL", L"HARD", L"EX-HARD", L"FULL COMBO", L"PERFECT", L"MAX"};
    return play.lamp >= 0 && play.lamp < static_cast<int>(std::size(lamps)) ? lamps[play.lamp] : L"-";
}
double playAnalysisExRate(const bms::history::Play& play) { return play.notes > 0 ? play.ex * 50.0 / play.notes : 0; }
std::wstring signedText(double value, int precision) { return (value >= 0 ? L"+" : L"") + number(value, precision); }

// `row` is one of state.rows, whether the list shows it or not.
void openPlayAnalysisRow(HWND window, int row) {
    auto& state = gPlayAnalysisWindow;
    SetFocus(window); // the search box is on the list page only
    ShowWindow(state.search, SW_HIDE);
    state.open = row;
    state.detailScroll = state.detailHeight = 0;
    state.previous.reset(); state.replay.reset(); state.result = {};
    state.working = true;
    clearPatternPage();
    ++gPlayAnalysisRequest;
    gHistory.post([play = state.rows[static_cast<size_t>(state.open)].play, request = gPlayAnalysisRequest, target = gWindow](bms::history::Store& store) {
        auto out = std::make_unique<PlayAnalysisDetail>();
        out->replay = store.replay(play.id);
        out->previous = store.playBefore(play);
        if (PostMessageW(target, WM_PLAY_ANALYSIS_DETAIL, request, reinterpret_cast<LPARAM>(out.get()))) out.release();
    });
    syncPlayAnalysisScroll(window);
}
void openPlayAnalysisDetail(HWND window, int row) { // a row of the list
    auto& state = gPlayAnalysisWindow;
    if (row < 0 || row >= static_cast<int>(state.shown.size())) return;
    state.selected = row;
    openPlayAnalysisRow(window, state.shown[static_cast<size_t>(row)]);
}
void openSkillPlay(HWND window, int row) {
    auto& state = gPlayAnalysisWindow;
    state.open = row; // before the view changes: the search box stays hidden
    showPlayAnalysisView(window, PlayAnalysisView::history);
    state.fromSkill = true;
    openPlayAnalysisRow(window, row);
}
void leavePlayAnalysisDetail(HWND window) {
    auto& state = gPlayAnalysisWindow;
    state.open = -1;
    state.working = false;
    state.previous.reset(); state.replay.reset(); state.result = {};
    clearPatternPage();
    ++gPlayAnalysisRequest;
    if (std::exchange(state.fromSkill, false)) { showPlayAnalysisView(window, PlayAnalysisView::skill); return; }
    ShowWindow(state.search, SW_SHOWNA);
    syncPlayAnalysisScroll(window);
}

void setPlayAnalysisList(WPARAM request, std::vector<bms::history::Play> plays) {
    auto& state = gPlayAnalysisWindow;
    if (request != gPlayAnalysisRequest || !gChartWindow || state.loaded) return;
    std::unordered_map<std::wstring_view, size_t> charts;
    for (size_t i = 0; i < gChartRecordKeys.size() && i < gCharts.size(); ++i) charts.try_emplace(gChartRecordKeys[i], i);
    state.rows.reserve(plays.size());
    for (auto& play : plays) {
        PlayAnalysisRow row{std::move(play), {}, {}};
        if (const auto found = charts.find(row.play.chart); found != charts.end()) {
            const auto& chart = gCharts[found->second];
            row.title = chart.title.empty() ? chart.path.filename().wstring() : chart.title;
            if (!chart.subtitle.empty()) row.title += L" " + chart.subtitle;
            row.words = bms::toLower(row.title + L"\n" + chart.artist);
            if (row.title.size() > 200) row.title.resize(200);
        }
        state.rows.push_back(std::move(row));
    }
    state.loaded = true;
    filterPlayAnalysis();
    syncPlayAnalysisScroll(gChartWindow);
    if (state.view == PlayAnalysisView::skill) enterSkillProfile(gChartWindow);
}

void setPlayAnalysisDetail(WPARAM request, PlayAnalysisDetail detail) {
    auto& state = gPlayAnalysisWindow;
    if (request != gPlayAnalysisRequest || !gChartWindow || state.open < 0 || !state.working) return;
    const auto& [play, title, words] = state.rows[static_cast<size_t>(state.open)];
    state.previous = std::move(detail.previous);
    auto replay = detail.replay ? bms::parseReplay(*detail.replay) : std::nullopt;
    const auto kept = replay ? std::make_shared<const bms::ReplayData>(std::move(*replay)) : nullptr;
    const int index = playAnalysisChart(play.chart);
    UpdateWindow(gChartWindow); // "working" is on screen before the window thread is busy
    if (!kept) state.result.reason = L"저장된 리플레이가 없어 요약만 표시합니다.";
    else if (index < 0) state.result.reason = L"라이브러리에서 채보를 찾을 수 없어 요약만 표시합니다.";
    else {
        state.replay = kept;
        state.result = analyzePlay(index, state.replay, play.rule);
    }
    // On its worker, whatever became of the replay.
    requestPatterns(play, title.empty() ? chartUiText(L"(라이브러리에 없는 채보)") : title, index, kept, std::move(state.result.played));
    state.working = false;
    syncPlayAnalysisScroll(gChartWindow);
}

// Only a play that reproduces, under the rule in use: loading takes the LN choice from the current settings.
bool playAnalysisCanReplay() {
    const auto& state = gPlayAnalysisWindow;
    return state.open >= 0 && state.replay && state.result.data && state.rows[static_cast<size_t>(state.open)].play.rule == ruleSuffix();
}
void watchPlayAnalysisReplay() {
    if (!playAnalysisCanReplay()) return;
    const auto replay = gPlayAnalysisWindow.replay;
    const int index = playAnalysisChart(replay->chartKey);
    if (index < 0) return;
    closeChartWindow();
    beginSelectedChart(false, false, replay, index);
}

// ---- Drawing ----
// Judgement colours, PGREAT to POOR: checked for contrast between neighbours and for colour blindness against each
// theme's background. The names and counts are always written beside them.
COLORREF playAnalysisColor(size_t grade) {
    constexpr COLORREF light[]{RGB(37, 125, 224), RGB(0, 184, 148), RGB(242, 166, 0), RGB(106, 76, 226), RGB(236, 70, 71)};
    constexpr COLORREF dark[]{RGB(51, 140, 237), RGB(0, 168, 136), RGB(210, 142, 5), RGB(152, 135, 239), RGB(235, 98, 99)};
    return gLightUi ? light[grade] : dark[grade];
}
constexpr const wchar_t* playAnalysisGrades[]{L"PGREAT", L"GREAT", L"GOOD", L"BAD", L"POOR"};

void playAnalysisText(HDC dc, RECT rect, const std::wstring& text, COLORREF color, UINT align = DT_LEFT) {
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), -1, &rect, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}
// A filled box with the soft corners of the system's own buttons; without a mask, all four.
enum PlayAnalysisCorners { topLeft = 1, topRight = 2, bottomRight = 4, bottomLeft = 8, allCorners = 15 };
void playAnalysisBox(HDC dc, const RECT& rect, COLORREF color, int radius = ui(4), int corners = allCorners) {
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return;
    const int size = std::min({radius * 2, width, height});
    Gdiplus::Graphics graphics(dc);
    if (!corners || size < 2 || graphics.GetLastStatus() != Gdiplus::Ok) { fillRect(dc, rect, color); return; }
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf); // whole numbers are pixel edges, as in fillRect
    Gdiplus::GraphicsPath path;
    const auto corner = [&](int which, int x, int y, int arcX, int arcY, float angle) {
        if (corners & which) path.AddArc(arcX, arcY, size, size, angle, 90.0f);
        else path.AddLine(x, y, x, y);
    };
    const int left = rect.left, top = rect.top, right = rect.right, bottom = rect.bottom;
    corner(topLeft, left, top, left, top, 180.0f);
    corner(topRight, right, top, right - size, top, 270.0f);
    corner(bottomRight, right, bottom, right - size, bottom - size, 0.0f);
    corner(bottomLeft, left, bottom, left, bottom - size, 90.0f);
    path.CloseFigure();
    const Gdiplus::SolidBrush brush(Gdiplus::Color(GetRValue(color), GetGValue(color), GetBValue(color)));
    graphics.FillPath(&brush, &path);
}
void playAnalysisOutlined(HDC dc, const RECT& rect, COLORREF fill, COLORREF border) {
    playAnalysisBox(dc, rect, border);
    playAnalysisBox(dc, {rect.left + 1, rect.top + 1, rect.right - 1, rect.bottom - 1}, fill, ui(4) - 1);
}
void playAnalysisButton(HDC dc, const RECT& rect, const std::wstring& text, bool enabled) {
    const bool hover = enabled && PtInRect(&rect, gPlayAnalysisWindow.mouse);
    playAnalysisOutlined(dc, rect, hover ? uiHover() : uiButton(), uiBorder());
    playAnalysisText(dc, rect, text, enabled ? uiForeground() : RGB(130, 130, 130), DT_CENTER);
}

#include "PatternAnalysisHost.inl"
#include "SkillProfileHost.inl"

bool patternPageShown() { return gPatternPage.shown; }
void showPatternPage(HWND window, bool shown) {
    if (gPatternPage.shown == shown) return;
    gPatternPage.shown = shown;
    gPlayAnalysisWindow.detailScroll = gPlayAnalysisWindow.detailHeight = 0;
    syncPlayAnalysisScroll(window);
}

std::array<RECT, 8> playAnalysisColumns(const PlayAnalysisLayout& layout) {
    // date, title, lamp, EX, accuracy, BP, gauge, arrangement; the title takes what is left
    constexpr std::array<int, 8> widths{120, 0, 104, 124, 72, 52, 92, 92};
    int fixed = 0;
    for (const int w : widths) fixed += ui(w);
    std::array<RECT, 8> out{};
    int x = layout.margin;
    for (size_t i = 0; i < widths.size(); ++i) {
        const int width = widths[i] ? ui(widths[i]) : std::max<int>(ui(80), layout.client.right - layout.margin * 2 - fixed);
        out[i] = {x, 0, x + width - ui(10), layout.rowHeight};
        x += width;
    }
    return out;
}

void paintPlayAnalysisList(HDC dc, const PlayAnalysisLayout& layout) {
    const auto& state = gPlayAnalysisWindow;
    const bool failed = gHistory.file().empty() || gHistoryFailureShown;
    if (!state.loaded || state.shown.empty()) {
        playAnalysisText(dc, layout.body, chartUiText(!state.loaded ? failed ? L"플레이 이력 파일을 열 수 없습니다." : L"불러오는 중…" : state.rows.empty() ? L"기록 없음" : L"조건에 맞는 기록 없음"), uiMuted(), DT_CENTER);
    }
    const auto columns = playAnalysisColumns(layout);
    constexpr std::array<UINT, 8> align{DT_LEFT, DT_LEFT, DT_LEFT, DT_RIGHT, DT_RIGHT, DT_RIGHT, DT_LEFT, DT_LEFT};
    const auto cells = [&](int top, const std::array<std::wstring, 8>& texts, COLORREF color, COLORREF titleColor) {
        for (size_t i = 0; i < texts.size(); ++i) {
            RECT rect = columns[i];
            OffsetRect(&rect, 0, top);
            playAnalysisText(dc, rect, texts[i], i == 1 ? titleColor : color, align[i]);
        }
    };
    for (int row = state.listScroll / layout.rowHeight; row < static_cast<int>(state.shown.size()); ++row) {
        const int top = layout.body.top + row * layout.rowHeight - state.listScroll;
        if (top >= layout.body.bottom) break;
        const RECT line{0, top, layout.client.right, top + layout.rowHeight};
        const bool hover = PtInRect(&line, state.mouse) && PtInRect(&layout.body, state.mouse);
        if (row == state.selected || hover) playAnalysisBox(dc, {ui(8), top + 1, line.right - ui(8), line.bottom - 1}, uiHover());
        if (row == state.selected) playAnalysisBox(dc, {ui(8), top + ui(6), ui(11), line.bottom - ui(6)}, playAnalysisColor(0), ui(2));
        const auto& [play, title, words] = state.rows[static_cast<size_t>(state.shown[static_cast<size_t>(row)])];
        cells(top, {playAnalysisDate(play.playedAt, L"%m/%d %H:%M"), title.empty() ? chartUiText(L"(라이브러리에 없는 채보)") : title, playAnalysisLamp(play),
            std::to_wstring(play.ex) + L" (" + number(playAnalysisExRate(play), 1) + L"%)", number(bms::judgementAccuracy(play.judgements, play.notes), 2) + L"%",
            std::to_wstring(play.miss), play.gauge, play.lane}, play.abandoned ? uiMuted() : uiForeground(), title.empty() ? uiMuted() : uiForeground());
    }
    // Over the rows: the bar and the column titles stay in place.
    fillRect(dc, {0, 0, layout.client.right, layout.body.top}, uiBackground());
    playAnalysisButton(dc, layout.back, L"← " + chartUiText(L"처음"), true);
    const int box = ui(16), boxTop = (layout.filter.top + layout.filter.bottom - box) / 2;
    const RECT check{layout.filter.left, boxTop, layout.filter.left + box, boxTop + box};
    playAnalysisOutlined(dc, check, state.hideQuits ? playAnalysisColor(0) : uiBackground(), state.hideQuits ? playAnalysisColor(0) : uiMuted());
    playAnalysisOutlined(dc, layout.search, uiBackground(), GetFocus() == state.search ? playAnalysisColor(0) : uiBorder());
    if (state.hideQuits) playAnalysisText(dc, check, L"✓", RGB(255, 255, 255), DT_CENTER | DT_NOCLIP);
    RECT label = layout.filter;
    label.left = check.right + ui(8);
    playAnalysisText(dc, label, chartUiText(L"중단한 플레이 숨기기"), uiForeground());
    if (state.loaded) playAnalysisText(dc, layout.count,
        std::to_wstring(state.shown.size()) + L" / " + std::to_wstring(state.rows.size()), uiMuted(), DT_RIGHT);
    cells(layout.top.bottom, {chartUiText(L"날짜"), chartUiText(L"곡"), chartUiText(L"클리어"), L"EX SCORE", chartUiText(L"정확도"), L"BP", chartUiText(L"게이지"), chartUiText(L"배치")}, uiMuted(), uiMuted());
    fillRect(dc, {0, layout.body.top - 1, layout.client.right, layout.body.top}, uiBorder());
}

// The lanes of a mode as they stand on screen, with their names.
std::vector<std::pair<int, std::wstring>> playAnalysisLanes(bms::ChartMode mode) {
    using bms::ChartMode;
    std::vector<std::pair<int, std::wstring>> out;
    const auto scratch = chartUiText(L"스크래치");
    if (mode == ChartMode::Keyboard24) {
        out = {{24, chartUiText(L"휠") + L" 1"}, {25, chartUiText(L"휠") + L" 2"}};
        for (int lane = 0; lane < 24; ++lane) out.push_back({lane, std::to_wstring(lane + 1)});
        return out;
    }
    if (const int keys = mode == ChartMode::PopnNine ? 9 : bms::smallModeKeys(mode)) {
        for (int lane = 0; lane < keys; ++lane) out.push_back({lane, std::to_wstring(lane + 1)});
        return out;
    }
    const int keys = mode == ChartMode::FiveKey || mode == ChartMode::TenKey ? 5 : 7;
    const bool doubles = mode == ChartMode::TenKey || mode == ChartMode::FourteenKey;
    const std::wstring first = doubles ? L"1P " : L"", second = L"2P ";
    out.push_back({0, first + scratch});
    for (int key = 1; key <= keys; ++key) out.push_back({key, first + std::to_wstring(key)});
    if (doubles) {
        for (int key = 1; key <= keys; ++key) out.push_back({8 + key, second + std::to_wstring(key)});
        out.push_back({8, second + scratch});
    }
    return out;
}

// Draws the detail page from `top` and returns the y below it.
int paintPlayAnalysisDetail(HDC dc, const PlayAnalysisLayout& layout, int top) {
    const auto& state = gPlayAnalysisWindow;
    const auto& play = state.rows[static_cast<size_t>(state.open)].play;
    const auto* data = state.result.data.get();
    const int left = layout.margin, right = layout.client.right - layout.margin, line = ui(24), gap = ui(16);
    const bool hovering = PtInRect(&layout.body, state.mouse) != FALSE;
    int y = top + ui(12);
    const std::wstring dot = L"  ·  ";

    std::wstring info = playAnalysisDate(play.playedAt, L"%Y-%m-%d %H:%M") + dot + playAnalysisLamp(play) + dot +
        chartUiText(L"게이지") + L" " + (play.gauge.empty() ? L"-" : play.gauge) + dot + chartUiText(L"배치") + L" " + (play.lane.empty() ? L"-" : play.lane);
    if (data) info += dot + L"FAST " + std::to_wstring(data->fast()) + L" / SLOW " + std::to_wstring(data->slow());
    playAnalysisText(dc, {left, y, right, y + line}, info, uiForeground());
    y += line;
    std::wstring change = chartUiText(L"비교할 이전 플레이 없음");
    if (state.previous) {
        const int ex = play.ex - state.previous->ex, miss = play.miss - state.previous->miss;
        change = chartUiText(L"직전 플레이(중단 제외) 대비") + L"  EX " + signedText(ex, 0) + dot + L"BP " + signedText(miss, 0);
    }
    if (!state.working) playAnalysisText(dc, {left, y, right, y + line}, change, uiMuted());
    y += line + ui(8);

    // Figures
    const auto timed = [&](double value, bool sign) { return data && data->timing().count ? (sign ? signedText(value, 1) : number(value, 1)) + L" ms" : std::wstring(L"-"); };
    const std::array<std::array<std::wstring, 3>, 6> tiles{{
        {L"EX SCORE", std::to_wstring(play.ex), L"/ " + std::to_wstring(play.notes * 2LL) + L" (" + number(playAnalysisExRate(play), 2) + L"%)"},
        {chartUiText(L"정확도"), number(bms::judgementAccuracy(play.judgements, play.notes), 2) + L"%", {}},
        {chartUiText(L"평균 타이밍"), timed(data ? data->timing().mean() : 0, true), data && data->timing().count ? (data->timing().mean() < 0 ? L"FAST" : data->timing().mean() > 0 ? L"SLOW" : L"") : L""},
        {chartUiText(L"표준 편차"), timed(data ? data->timing().deviation() : 0, false), {}},
        {L"BP", std::to_wstring(play.miss), {}},
        {chartUiText(L"최대 콤보"), std::to_wstring(play.combo), L"/ " + std::to_wstring(play.notes)}}};
    const int tileGap = ui(8), tileWidth = (right - left - tileGap * 5) / 6, tileHeight = ui(84);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int x = left + static_cast<int>(i) * (tileWidth + tileGap), pad = ui(10);
        playAnalysisBox(dc, {x, y, x + tileWidth, y + tileHeight}, uiButton());
        SelectObject(dc, gSmallFont);
        playAnalysisText(dc, {x + pad, y + ui(6), x + tileWidth - ui(4), y + ui(28)}, tiles[i][0], uiMuted());
        playAnalysisText(dc, {x + pad, y + ui(56), x + tileWidth - ui(4), y + ui(78)}, tiles[i][2], uiMuted());
        SelectObject(dc, gFont);
        playAnalysisText(dc, {x + pad, y + ui(28), x + tileWidth - ui(4), y + ui(56)}, tiles[i][1], uiForeground());
    }
    y += tileHeight + gap;

    const auto heading = [&](RECT rect, const std::wstring& title, const std::wstring& readout) {
        SelectObject(dc, gFont);
        playAnalysisText(dc, rect, title, uiForeground());
        SelectObject(dc, gSmallFont);
        playAnalysisText(dc, rect, readout, uiMuted(), DT_RIGHT);
    };

    // Judgement counts: the key to the colours below as well.
    heading({left, y, right, y + ui(28)}, chartUiText(L"판정"), {});
    y += ui(32);
    const int unreached = std::max(0, play.notes - std::accumulate(play.judgements.begin(), play.judgements.end(), 0));
    const int cell = (right - left) / 7;
    for (int i = 0; i < 7; ++i) {
        const int x = left + i * cell;
        if (i < 5) playAnalysisBox(dc, {x, y + ui(6), x + ui(12), y + ui(18)}, playAnalysisColor(static_cast<size_t>(i)), ui(3));
        const int value = i < 5 ? play.judgements[static_cast<size_t>(i)] : i == 5 ? unreached : data ? data->emptyPoors() : -1;
        const auto name = i < 5 ? std::wstring(playAnalysisGrades[i]) : chartUiText(i == 5 ? L"미도달" : L"빈 POOR");
        playAnalysisText(dc, {x + (i < 5 ? ui(18) : 0), y, x + cell - ui(4), y + line}, name, uiMuted());
        std::wstring count = value < 0 ? L"-" : std::to_wstring(value);
        if (i < 6 && play.notes > 0) count += L"  (" + number(value * 100.0 / play.notes, 1) + L"%)"; // an empty POOR judges no note
        playAnalysisText(dc, {x + (i < 5 ? ui(18) : 0), y + line, x + cell - ui(4), y + line * 2}, count, uiForeground());
    }
    y += line * 2 + gap;

    if (!data) {
        playAnalysisText(dc, {left, y, right, y + ui(60)}, chartUiText(state.working ? L"분석 중…" : state.result.reason ? state.result.reason : L"-"), uiMuted(), DT_CENTER);
        return y + ui(72);
    }

    const COLORREF ink = playAnalysisColor(0);
    const int axis = ui(44), label = ui(22);
    const auto timeAxis = [&](const RECT& plot, int steps) {
        for (int i = 0; i <= steps; ++i) {
            const int x = plot.left + MulDiv(plot.right - plot.left, i, steps);
            playAnalysisText(dc, {x - ui(40), plot.bottom + ui(2), x + ui(40), plot.bottom + label}, chartTime(data->duration() * i / steps), uiMuted(), i == steps ? DT_CENTER : DT_CENTER);
        }
    };
    const auto inPlot = [&](const RECT& plot) { return hovering && PtInRect(&plot, state.mouse); };
    const auto secondsAt = [&](const RECT& plot, int x) { return data->duration() * (x - plot.left) / std::max(1L, plot.right - plot.left); };

    // Gauge over time. Held level between the steps that moved it; it stops where the play stopped.
    {
        const RECT plot{left + axis, y + ui(34), right - ui(16), y + ui(34) + ui(170)};
        const int height = plot.bottom - plot.top;
        const auto yOf = [&](double value) { return plot.bottom - static_cast<int>(std::lround(std::clamp(value, 0.0, 100.0) / 100 * height)); };
        const auto xOf = [&](double seconds) { return plot.left + static_cast<int>(std::lround(std::clamp(seconds / data->duration(), 0.0, 1.0) * (plot.right - plot.left))); };
        std::wstring readout = state.result.border > 0 ? chartUiText(L"클리어 기준") + L" " + number(state.result.border, 0) + L"%" : chartUiText(L"0%가 되면 실패");
        for (int value = 0; value <= 100; value += 25) {
            fillRect(dc, {plot.left, yOf(value), plot.right, yOf(value) + 1}, uiBorder());
            playAnalysisText(dc, {left, yOf(value) - ui(10), plot.left - ui(8), yOf(value) + ui(10)}, std::to_wstring(value), uiMuted(), DT_RIGHT);
        }
        if (state.result.border > 0) {
            const int borderY = yOf(state.result.border);
            for (int x = plot.left; x < plot.right; x += ui(10)) fillRect(dc, {x, borderY, std::min<LONG>(x + ui(5), plot.right), borderY + 1}, uiForeground());
        }
        std::vector<POINT> points;
        for (const auto& point : data->gaugePoints()) {
            if (!points.empty()) points.push_back({xOf(point.time), points.back().y});
            points.push_back({xOf(point.time), yOf(point.value)});
        }
        if (!points.empty()) points.push_back({xOf(data->end()), points.back().y});
        const HPEN pen = CreatePen(PS_SOLID, std::max(2, ui(2)), ink);
        const HGDIOBJ previousPen = SelectObject(dc, pen);
        Polyline(dc, points.data(), static_cast<int>(points.size()));
        SelectObject(dc, previousPen);
        DeleteObject(pen);
        if (inPlot(plot)) {
            const double seconds = std::min(secondsAt(plot, state.mouse.x), data->end());
            const double value = data->gaugeAt(seconds);
            const int x = xOf(seconds), dotSize = ui(4);
            fillRect(dc, {x, plot.top, x + 1, plot.bottom}, uiMuted());
            playAnalysisBox(dc, {x - dotSize, yOf(value) - dotSize, x + dotSize, yOf(value) + dotSize}, ink, dotSize);
            readout = chartTime(seconds) + dot + number(value, 1) + L"%";
        }
        heading({left, y, right, y + ui(28)}, chartUiText(L"게이지 변화"), readout);
        timeAxis(plot, 4);
        y = plot.bottom + label + gap;
    }

    // Two halves: how far off the presses were, and when.
    {
        const int half = (right - left - gap * 2) / 2, height = ui(150);
        const RECT histogram{left, y + ui(34), left + half, y + ui(34) + height};
        const auto bars = data->histogram();
        const int peak = std::max(1, *std::max_element(bars.begin(), bars.end()));
        constexpr int range = bms::TimingStats::fineRangeMs, count = bms::PlayAnalysis::bars;
        const int width = histogram.right - histogram.left;
        const auto xOfMs = [&](double ms) { return histogram.left + static_cast<int>(std::lround((ms / bms::PlayAnalysis::barMs + count / 2 + .5) * width / count)); };
        std::wstring readout = chartUiText(L"세로 점선: 평균");
        for (int i = 0; i < count; ++i) {
            const int x0 = histogram.left + width * i / count, x1 = histogram.left + width * (i + 1) / count;
            const int value = bars[static_cast<size_t>(i)];
            const int tall = value ? std::max(2, MulDiv(value, height, peak)) : 0;
            const bool hover = inPlot(histogram) && state.mouse.x >= x0 && state.mouse.x < x1;
            if (hover) {
                fillRect(dc, {x0, histogram.top, x1, histogram.bottom}, uiHover());
                readout = signedText((i - count / 2) * bms::PlayAnalysis::barMs, 0) + L" ms" + dot + std::to_wstring(value);
            }
            playAnalysisBox(dc, {x0, histogram.bottom - tall, std::max(x0 + 1, x1 - 1), histogram.bottom}, ink, ui(2), topLeft | topRight);
        }
        fillRect(dc, {histogram.left, histogram.bottom, histogram.right, histogram.bottom + 1}, uiBorder());
        fillRect(dc, {xOfMs(0), histogram.top, xOfMs(0) + 1, histogram.bottom}, uiMuted());
        if (data->timing().count) {
            const int x = std::clamp<int>(xOfMs(data->timing().mean()), histogram.left, histogram.right);
            for (int dash = histogram.top; dash < histogram.bottom; dash += ui(8)) fillRect(dc, {x, dash, x + std::max(1, ui(2)), dash + ui(4)}, uiForeground());
        }
        for (const int ms : {-100, -50, 0, 50, 100})
            playAnalysisText(dc, {xOfMs(ms) - ui(30), histogram.bottom + ui(2), xOfMs(ms) + ui(30), histogram.bottom + label}, signedText(ms, 0), uiMuted(), DT_CENTER);
        playAnalysisText(dc, {histogram.left, histogram.top, histogram.left + ui(60), histogram.top + label}, L"FAST", uiMuted());
        playAnalysisText(dc, {histogram.right - ui(60), histogram.top, histogram.right, histogram.top + label}, L"SLOW", uiMuted(), DT_RIGHT);
        static_assert(range == 150);
        heading({histogram.left, y, histogram.right, y + ui(28)}, chartUiText(L"판정 히스토그램"), readout);

        const RECT plot{histogram.right + gap * 2 + axis, histogram.top, right - ui(16), histogram.bottom};
        const int middle = (plot.top + plot.bottom) / 2, slots = bms::PlayAnalysis::trendSlots;
        double largest = 10;
        for (const auto& slot : data->trend()) largest = std::max(largest, std::abs(slot.mean()));
        const double scale = std::ceil(largest / 10) * 10;
        for (int i = -1; i <= 1; ++i) {
            const int at = middle + i * height / 2;
            fillRect(dc, {plot.left, at, plot.right, at + 1}, i ? uiBorder() : uiMuted());
            playAnalysisText(dc, {plot.left - axis, at - ui(10), plot.left - ui(8), at + ui(10)}, signedText(i * scale, 0), uiMuted(), DT_RIGHT);
        }
        readout = chartUiText(L"위 FAST · 아래 SLOW (ms)");
        for (int i = 0; i < slots; ++i) {
            const auto& slot = data->trend()[static_cast<size_t>(i)];
            const int x0 = plot.left + MulDiv(plot.right - plot.left, i, slots), x1 = plot.left + MulDiv(plot.right - plot.left, i + 1, slots);
            if (inPlot(plot) && state.mouse.x >= x0 && state.mouse.x < x1) {
                fillRect(dc, {x0, plot.top, x1, plot.bottom}, uiHover());
                readout = chartTime(data->duration() * i / slots) + dot + (slot.count ? signedText(slot.mean(), 1) + L" ms (" + std::to_wstring(slot.count) + L")" : L"-");
            }
            if (!slot.count) continue;
            const int off = static_cast<int>(std::lround(slot.mean() / scale * height / 2));
            playAnalysisBox(dc, {x0, middle + std::min(off, 0), std::max(x0 + 1, x1 - 1), middle + std::max(off, 0) + 1}, ink, ui(2),
                off < 0 ? topLeft | topRight : bottomLeft | bottomRight);
        }
        heading({histogram.right + gap * 2, y, right, y + ui(28)}, chartUiText(L"타이밍 추이"), readout);
        timeAxis(plot, 2);
        y = histogram.bottom + label + gap;
    }

    // Lanes: every figure is written out, so this is the table behind the colours too.
    heading({left, y, right, y + ui(28)}, chartUiText(L"레인별 판정 정확도"), chartUiText(L"판정된 노트 기준"));
    y += ui(32);
    const int name = ui(84), accuracy = ui(76), mean = ui(92), split = ui(110), notes = ui(64);
    const int barLeft = left + name, barRight = right - accuracy - mean - split - notes - ui(8);
    const auto laneCells = [&](const std::wstring& n, const std::wstring& a, const std::wstring& m, const std::wstring& s, COLORREF color) {
        int x = barRight + ui(8);
        for (const auto& [text, width] : {std::pair{n, notes}, std::pair{a, accuracy}, std::pair{m, mean}, std::pair{s, split}}) {
            playAnalysisText(dc, {x, y, x + width, y + line}, text, color, DT_RIGHT);
            x += width;
        }
    };
    playAnalysisText(dc, {left, y, barLeft, y + line}, chartUiText(L"레인"), uiMuted());
    laneCells(chartUiText(L"노트"), chartUiText(L"정확도"), chartUiText(L"평균 타이밍"), L"FAST / SLOW", uiMuted());
    y += line;
    for (const auto& [index, text] : playAnalysisLanes(state.result.mode)) {
        const auto& lane = data->lanes()[static_cast<size_t>(index)];
        const auto counts = lane.counts();
        const int total = lane.notes();
        const RECT row{left, y, right, y + ui(28)};
        std::wstring shown = text;
        if (total) {
            int before = 0;
            for (size_t grade = 0; grade < counts.size(); ++grade) {
                const int x0 = barLeft + MulDiv(barRight - barLeft, before, total);
                before += counts[grade];
                const int x1 = barLeft + MulDiv(barRight - barLeft, before, total);
                if (x1 > x0) playAnalysisBox(dc, {x0, y + ui(5), before < total && x1 - x0 > ui(3) ? x1 - std::max(1, ui(2)) : x1, y + ui(19)}, playAnalysisColor(grade), ui(4),
                    (x0 == barLeft ? topLeft | bottomLeft : 0) | (before == total ? topRight | bottomRight : 0)); // the ends of the whole bar
            }
        } else fillRect(dc, {barLeft, y + ui(12), barRight, y + ui(12) + 1}, uiBorder());
        playAnalysisText(dc, {left, y, barLeft - ui(6), y + line}, shown, uiForeground());
        laneCells(std::to_wstring(total), total ? number(lane.accuracy(), 2) + L"%" : L"-", lane.timed ? signedText(lane.meanMs(), 1) + L" ms" : L"-",
            lane.timed ? std::to_wstring(lane.fast) + L" / " + std::to_wstring(lane.slow) : L"-", uiForeground());
        if (hovering && total && PtInRect(&row, state.mouse)) { // the exact counts in place of the bar
            std::wstring exact;
            for (size_t grade = 0; grade < counts.size(); ++grade) exact += (grade ? L"  " : L"") + std::wstring(playAnalysisGrades[grade]) + L" " + std::to_wstring(counts[grade]);
            fillRect(dc, {barLeft, y, barRight, y + line}, uiBackground());
            playAnalysisBox(dc, {barLeft, y, barRight, y + line}, uiHover());
            playAnalysisText(dc, {barLeft + ui(6), y, barRight, y + line}, exact, uiForeground());
        }
        y += ui(28);
    }
    return y + ui(16);
}

void paintPlayAnalysisHome(HDC dc, const PlayAnalysisLayout& layout) {
    const auto& state = gPlayAnalysisWindow;
    constexpr const wchar_t* names[]{L"플레이 기록 분석", L"실력 프로필"};
    constexpr const wchar_t* notes[]{L"지난 플레이를 찾아 자세히 봅니다", L"종합 실력, 가능한 난이도,\n강점과 약점"};
    for (int i = 0; i < 2; ++i) {
        const RECT& box = layout.choices[static_cast<size_t>(i)];
        const bool hover = PtInRect(&box, state.mouse) != FALSE;
        playAnalysisOutlined(dc, box, hover ? uiHover() : uiButton(), state.choice == i ? playAnalysisColor(0) : uiBorder());
        const int side = box.right - box.left, middle = (box.left + box.right) / 2, icon = side / 9, center = box.top + side * 3 / 10;
        const COLORREF ink = playAnalysisColor(0);
        if (!i) { // the rows of a list
            for (int row = -1; row <= 1; ++row) {
                const int y = center + row * icon * 3 / 4, half = std::max(1, icon / 6);
                playAnalysisBox(dc, {middle - icon, y - half, middle - icon + half * 2, y + half}, ink, half);
                playAnalysisBox(dc, {middle - icon + half * 4, y - half, middle + icon, y + half}, ink, half);
            }
        } else { // a radar without figures
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::Pen pen(Gdiplus::Color(GetRValue(ink), GetGValue(ink), GetBValue(ink)), static_cast<float>(std::max(2, ui(2))));
            for (const float size : {1.0f, .5f}) {
                std::array<Gdiplus::PointF, 6> points;
                for (size_t at = 0; at < points.size(); ++at) {
                    const float angle = static_cast<float>(at) * 1.0471976f;
                    points[at] = {static_cast<float>(middle) + std::sin(angle) * static_cast<float>(icon) * size, static_cast<float>(center) - std::cos(angle) * static_cast<float>(icon) * size};
                }
                graphics.DrawPolygon(&pen, points.data(), static_cast<int>(points.size()));
            }
        }
        const int pad = ui(12), title = box.top + side / 2;
        SelectObject(dc, gFont);
        playAnalysisText(dc, {box.left + pad, title, box.right - pad, title + ui(32)}, chartUiText(names[i]), uiForeground(), DT_CENTER);
        SelectObject(dc, gSmallFont);
        RECT note{box.left + pad, title + ui(38), box.right - pad, box.bottom - ui(12)};
        SetTextColor(dc, uiMuted());
        DrawTextW(dc, chartUiText(notes[i]).c_str(), -1, &note, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }
}

void paintPlayAnalysis(HWND window, HDC dc) {
    auto& state = gPlayAnalysisWindow;
    const PlayAnalysisLayout layout(window);
    fillRect(dc, layout.client, uiBackground());
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, gSmallFont);
    if (state.view == PlayAnalysisView::home) { paintPlayAnalysisHome(dc, layout); return; }
    if (state.view == PlayAnalysisView::skill) {
        const int from = layout.body.top - state.skillScroll, height = paintSkillPage(dc, layout, from) - from;
        paintSkillBar(dc, layout);
        if (height != state.skillHeight) { state.skillHeight = height; syncPlayAnalysisScroll(window); }
        return;
    }
    if (state.open < 0) { paintPlayAnalysisList(dc, layout); return; }
    const int from = layout.body.top - state.detailScroll;
    const int height = (patternPageShown() ? paintPatternPage(dc, layout.body, layout.margin, from, state.mouse) : paintPlayAnalysisDetail(dc, layout, from)) - from;
    if (height != state.detailHeight) { // known once drawn: put the scroll bar right and draw again
        state.detailHeight = height;
        syncPlayAnalysisScroll(window);
    }
    SelectObject(dc, gSmallFont);
    fillRect(dc, {0, 0, layout.client.right, layout.body.top}, uiBackground());
    fillRect(dc, {0, layout.body.top - 1, layout.client.right, layout.body.top}, uiBorder());
    for (size_t i = 0; i < layout.tabs.size(); ++i) {
        const bool front = patternPageShown() == (i == 1), hover = PtInRect(&layout.tabs[i], state.mouse) != FALSE;
        const RECT& tab = layout.tabs[i];
        playAnalysisText(dc, tab, chartUiText(i ? L"패턴 분석" : L"플레이 분석"), front || hover ? uiForeground() : uiMuted(), DT_CENTER);
        if (front) fillRect(dc, {tab.left, tab.bottom - ui(3), tab.right, tab.bottom}, playAnalysisColor(0));
    }
    playAnalysisButton(dc, layout.back, L"← " + chartUiText(state.fromSkill ? L"프로필" : L"목록"), true);
    if (state.replay) playAnalysisButton(dc, layout.replay, chartUiText(L"리플레이 보기"), playAnalysisCanReplay());
    const auto& title = state.rows[static_cast<size_t>(state.open)].title;
    SelectObject(dc, gFont);
    playAnalysisText(dc, {layout.back.right + ui(16), layout.top.top, layout.replay.left - ui(12), layout.top.bottom},
        title.empty() ? chartUiText(L"(라이브러리에 없는 채보)") : title, uiForeground());
}

LRESULT CALLBACK playAnalysisProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto& state = gPlayAnalysisWindow;
    const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    switch (message) {
    case WM_KEYDOWN: {
        if (state.view != PlayAnalysisView::history) {
            const bool home = state.view == PlayAnalysisView::home;
            switch (wParam) {
            case VK_ESCAPE: state.escapeDown = true; break;
            case VK_BACK: if (!home) showPlayAnalysisView(window, PlayAnalysisView::home); break;
            case VK_UP: if (!home) scrollPlayAnalysis(window, state.skillScroll - ui(60)); break;
            case VK_DOWN: if (!home) scrollPlayAnalysis(window, state.skillScroll + ui(60)); break;
            case VK_PRIOR: if (!home) scrollPlayAnalysis(window, state.skillScroll - PlayAnalysisLayout(window).visible()); break;
            case VK_NEXT: if (!home) scrollPlayAnalysis(window, state.skillScroll + PlayAnalysisLayout(window).visible()); break;
            case VK_HOME: if (!home) scrollPlayAnalysis(window, 0); break;
            case VK_END: if (!home) scrollPlayAnalysis(window, state.skillHeight); break;
            case VK_LEFT: case VK_RIGHT: case VK_TAB:
                if (const size_t count = gSkillPage.modes.size(); !home && count > 1) chooseSkillMode(window, (gSkillPage.mode + (wParam == VK_LEFT ? count - 1 : 1)) % count);
                if (home) { state.choice = wParam == VK_TAB ? 1 - state.choice : wParam == VK_RIGHT; InvalidateRect(window, nullptr, FALSE); }
                break;
            case VK_RETURN: case VK_SPACE: if (home && !(lParam & (1LL << 30))) openPlayAnalysisChoice(window, state.choice); break;
            }
            return 0;
        }
        const PlayAnalysisLayout layout(window);
        const bool list = state.open < 0;
        const int page = std::max(1, layout.visible() / layout.rowHeight - 1), step = ui(60);
        switch (wParam) {
        case VK_ESCAPE: state.escapeDown = true; break;
        case 'F': if (list && (GetKeyState(VK_CONTROL) & 0x8000)) { SetFocus(state.search); SendMessageW(state.search, EM_SETSEL, 0, -1); } break;
        case VK_TAB: if (list) SetFocus(state.search); else showPatternPage(window, !patternPageShown()); break;
        case VK_LEFT: case VK_RIGHT: if (!list) showPatternPage(window, wParam == VK_RIGHT); break;
        case VK_RETURN: if (list && !(lParam & (1LL << 30))) openPlayAnalysisDetail(window, state.selected); break;
        case VK_BACK: if (!list) leavePlayAnalysisDetail(window); else if (!(lParam & (1LL << 30))) showPlayAnalysisView(window, PlayAnalysisView::home); break;
        case VK_UP: list ? selectPlayAnalysisRow(window, state.selected - 1) : scrollPlayAnalysis(window, state.detailScroll - step); break;
        case VK_DOWN: list ? selectPlayAnalysisRow(window, state.selected + 1) : scrollPlayAnalysis(window, state.detailScroll + step); break;
        case VK_PRIOR: list ? selectPlayAnalysisRow(window, state.selected - page) : scrollPlayAnalysis(window, state.detailScroll - layout.visible()); break;
        case VK_NEXT: list ? selectPlayAnalysisRow(window, state.selected + page) : scrollPlayAnalysis(window, state.detailScroll + layout.visible()); break;
        case VK_HOME: list ? selectPlayAnalysisRow(window, 0) : scrollPlayAnalysis(window, 0); break;
        case VK_END: list ? selectPlayAnalysisRow(window, static_cast<int>(state.shown.size()) - 1) : scrollPlayAnalysis(window, state.detailHeight); break;
        }
        return 0;
    }
    // Esc acts on release, as in the chart windows: a press would leave the key's repeat to the game window.
    case WM_KEYUP:
        if (wParam == VK_ESCAPE && std::exchange(state.escapeDown, false)) {
            if (state.open >= 0) leavePlayAnalysisDetail(window);
            else if (state.view != PlayAnalysisView::home) showPlayAnalysisView(window, PlayAnalysisView::home);
            else closeChartWindow();
        }
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        if (point.x != state.mouse.x || point.y != state.mouse.y) { state.mouse = point; InvalidateRect(window, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        state.mouse = {-1, -1};
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_COMMAND:
        if (state.search && reinterpret_cast<HWND>(lParam) == state.search) {
            if (HIWORD(wParam) == EN_CHANGE) searchPlayAnalysis(window);
            else if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS) InvalidateRect(window, nullptr, FALSE); // its outline
        }
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(wParam), uiForeground());
        SetBkColor(reinterpret_cast<HDC>(wParam), uiBackground());
        return reinterpret_cast<LRESULT>(uiBrush());
    case WM_LBUTTONDOWN: {
        const PlayAnalysisLayout layout(window);
        SetFocus(state.view == PlayAnalysisView::history && state.open < 0 && PtInRect(&layout.search, point) ? state.search : window);
        return 0;
    }
    case WM_LBUTTONUP: {
        const PlayAnalysisLayout layout(window);
        if (state.view == PlayAnalysisView::home) {
            for (int i = 0; i < 2; ++i) if (PtInRect(&layout.choices[static_cast<size_t>(i)], point)) { openPlayAnalysisChoice(window, i); break; }
        } else if (state.open < 0 && PtInRect(&layout.back, point)) {
            showPlayAnalysisView(window, PlayAnalysisView::home);
        } else if (state.view == PlayAnalysisView::skill) {
            clickSkillPage(window, layout, point);
        } else if (state.open >= 0) {
            if (PtInRect(&layout.back, point)) leavePlayAnalysisDetail(window);
            else if (PtInRect(&layout.replay, point)) watchPlayAnalysisReplay();
            else if (PtInRect(&layout.tabs[0], point)) showPatternPage(window, false);
            else if (PtInRect(&layout.tabs[1], point)) showPatternPage(window, true);
            else if (patternPageShown() && PtInRect(&layout.body, point) && clickPatternPage(point)) InvalidateRect(window, nullptr, FALSE);
        } else if (PtInRect(&layout.filter, point)) {
            state.hideQuits = !state.hideQuits;
            filterPlayAnalysis();
            selectPlayAnalysisRow(window, state.selected);
            syncPlayAnalysisScroll(window);
        } else if (PtInRect(&layout.body, point)) {
            openPlayAnalysisDetail(window, (point.y - layout.body.top + state.listScroll) / layout.rowHeight);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        state.wheel += GET_WHEEL_DELTA_WPARAM(wParam);
        const int pixels = state.wheel * ui(84) / WHEEL_DELTA;
        if (pixels) { state.wheel = 0; scrollPlayAnalysis(window, playAnalysisScroll() - pixels); }
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO info{sizeof(info), SIF_ALL};
        GetScrollInfo(window, SB_VERT, &info);
        int to = info.nPos;
        switch (LOWORD(wParam)) {
        case SB_LINEUP: to -= ui(28); break;
        case SB_LINEDOWN: to += ui(28); break;
        case SB_PAGEUP: to -= static_cast<int>(info.nPage); break;
        case SB_PAGEDOWN: to += static_cast<int>(info.nPage); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: to = info.nTrackPos; break;
        case SB_TOP: to = 0; break;
        case SB_BOTTOM: to = info.nMax; break;
        }
        scrollPlayAnalysis(window, to);
        return 0;
    }
    case WM_TIMER:
        if (wParam == ID_SKILL_STEP) stepSkillProfile(window);
        return 0;
    case WM_CLOSE:
        closeChartWindow();
        return 0;
    case WM_DESTROY:
        gChartWindow = nullptr;
        ++gPlayAnalysisRequest;
        saveSkillPlays();
        ++gSkillRequest;
        gSkillPage = {};
        state = {};
        clearPatternPage();
        gPatternPage = {};
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC screen = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        const HDC dc = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
        if (dc && bitmap) {
            const HGDIOBJ oldBitmap = SelectObject(dc, bitmap), oldFont = SelectObject(dc, gSmallFont);
            paintPlayAnalysis(window, dc);
            BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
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

void openPlayAnalysisWindow() {
    if (!canImportDrop() || gCourse.active()) return;
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    gPlayAnalysisWindow = {};
    createChartWindow(L"SoluthmPlayAnalysis", playAnalysisProc, chartUiText(L"플레이 기록 분석"), ui(980), ui(720));
    if (!gChartWindow) return;
    SetWindowTheme(gChartWindow, gLightUi ? L"Explorer" : L"DarkMode_Explorer", nullptr); // its scroll bar
    gPlayAnalysisWindow.view = PlayAnalysisView::history;
    syncPlayAnalysisScroll(gChartWindow);
    createPlayAnalysisSearch(gChartWindow); // after the scroll bar has taken its width
    showPlayAnalysisView(gChartWindow, PlayAnalysisView::home);
    ++gPlayAnalysisRequest;
    gHistory.post([request = gPlayAnalysisRequest, target = gWindow](bms::history::Store& store) {
        auto out = std::make_unique<std::vector<bms::history::Play>>(store.recentPlays(PlayAnalysisWindow::playLimit));
        if (PostMessageW(target, WM_PLAY_ANALYSIS_LIST, request, reinterpret_cast<LPARAM>(out.get()))) out.release();
    });
}
// From the settings of ADAPTIVE RANDOM: the skill profile is what works the plays out.
void openSkillProfileWindow() {
    openPlayAnalysisWindow();
    if (gChartWindow) openPlayAnalysisChoice(gChartWindow, 1);
}
