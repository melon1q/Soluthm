// The skill profile behind the second button of the play history analysis: the table levels in reach, a radar of the
// player's skill and the patterns they do better or worse at (SkillProfile.h). Each chart counts with its best kept
// play that reached the end. A play is worked out from its replay as on the detail page, on the window thread since
// the judgement uses the game's globals: one at a time, off a timer, so the window keeps answering. The results are
// kept in the pattern cache; the file is only touched on the history worker.
// Included from PlayAnalysisHost.inl after the pattern page.

struct SkillChart { int row{}; bms::skill::Play play; }; // a row of the history list
struct SkillTable { std::wstring name, symbol; std::vector<bms::skill::Level> levels; bms::skill::Limits limits; };
struct SkillRecommendation { std::wstring key, title, difficulty, reason; double rank{}; };
struct SkillAnswer { // from the history worker: the plays that were worked out before, or one replay
    std::vector<std::pair<int, bms::skill::Play>> known;
    std::optional<std::string> replay;
    int row = -1;
    std::optional<std::vector<SkillRecommendation>> recommendations;
};
struct SkillPage {
    static constexpr int chartLimit = 300, bestRows = 10;
    bool started{}, waiting{};            // the history list is in; an answer is on its way
    std::vector<bms::ChartMode> modes;    // with finished plays, the most played first
    size_t mode{};
    std::vector<int> queue;               // rows still to work out
    int total{}, failed{};
    std::vector<SkillChart> charts;
    std::vector<std::pair<std::wstring, std::string>> unsaved;
    bms::skill::Profile profile;
    std::vector<SkillTable> tables;
    std::vector<SkillRecommendation> recommendations;
    std::vector<std::pair<RECT, std::wstring>> recommendationHits;
    bool recommending{};
    // Where the last drawing put what can be clicked.
    std::vector<RECT> tabs;
    std::vector<std::pair<RECT, int>> best;
};
SkillPage gSkillPage;
WPARAM gSkillRequest{};
constexpr UINT_PTR ID_SKILL_STEP = 1;

std::filesystem::path skillCacheFile() { return gSettingsFile.empty() ? std::filesystem::path{} : gSettingsFile.parent_path() / L"pattern-cache.sqlite"; }
// The number of a play starts over with a new history file, so its time belongs to its name.
std::wstring skillPlayName(const bms::history::Play& play) { return std::to_wstring(play.id) + L":" + std::to_wstring(play.playedAt) + L":" + play.chart; }

// A play of the detail page's analysis in the figures the profile needs. Its chart is analysed here: about 1 ms.
std::optional<bms::skill::Play> skillPlayOf(const PlayAnalysisResult& result) {
    if (!result.data || !result.played) return std::nullopt;
    bms::pattern::NoteLoads loads;
    const auto analysis = bms::pattern::analyze(result.played->chart, &loads);
    if (!analysis || !analysis->notes) return std::nullopt;
    const auto& timing = result.data->timing();
    return bms::skill::playOf(*analysis, bms::pattern::playedRates(loads, result.played->credit), timing.count, timing.mean(), timing.deviation());
}

std::unordered_map<std::wstring_view, int> skillLibrary() {
    std::unordered_map<std::wstring_view, int> out;
    for (size_t i = 0; i < gChartRecordKeys.size() && i < gCharts.size(); ++i) out.try_emplace(gChartRecordKeys[i], static_cast<int>(i));
    return out;
}
bool skillPlayCounts(const bms::history::Play& play, const std::wstring& rule) { return !play.abandoned && play.notes > 0 && play.rule == rule; }

// The levels of every registered table, from the best records and the listed plays of the rule in use.
void readSkillTables(bms::ChartMode mode) {
    auto& page = gSkillPage;
    page.tables.clear();
    struct Evidence { bool finished{}, cleared{}, hard{}, quit{}; };
    std::unordered_map<std::wstring_view, Evidence> evidence;
    const auto rule = ruleSuffix();
    for (const auto& row : gPlayAnalysisWindow.rows) {
        if (row.play.rule != rule) continue;
        auto& one = evidence[row.play.chart];
        (row.play.abandoned ? one.quit : one.finished) = true;
        if (row.play.abandoned) continue;
        one.cleared |= row.play.lamp < 0 ? row.play.cleared : row.play.lamp >= static_cast<int>(RecordClearLamp::Easy);
        one.hard |= row.play.lamp >= static_cast<int>(RecordClearLamp::Hard);
    }
    std::vector<std::pair<const bms::Chart*, Evidence>> charts;
    for (const auto& [key, index] : skillLibrary()) {
        const auto& chart = gCharts[static_cast<size_t>(index)];
        if (chart.mode != mode) continue;
        Evidence one;
        if (const auto found = evidence.find(key); found != evidence.end()) one = found->second;
        // A record without a clear does not tell a failed play from one that was quit, so only its clear counts.
        if (const auto* record = gPlayRecordStore.findPlayed(std::wstring(key))) {
            const int lamp = record->bestKnownClear ? static_cast<int>(record->bestKnownClear->lamp) : record->cleared ? static_cast<int>(RecordClearLamp::Normal) : 0;
            if (lamp >= static_cast<int>(RecordClearLamp::Easy)) one.finished = one.cleared = true;
            one.hard |= lamp >= static_cast<int>(RecordClearLamp::Hard);
        }
        if (one.finished || one.quit) charts.push_back({&chart, one});
    }
    for (const auto& loaded : gTables) {
        SkillTable table{tableDisplayName(loaded), loaded.table.symbol, {}, {}};
        for (const auto& view : loaded.levels) {
            bms::skill::Level level{view.level};
            for (const auto& [chart, one] : charts) if (bms::table::levelHas(view, chart->md5, chart->sha256)) {
                level.finished += one.finished; level.cleared += one.cleared; level.hard += one.hard;
                level.quit += !one.finished;
            }
            if (level.finished || level.quit) table.levels.push_back(std::move(level));
        }
        if (table.levels.empty()) continue;
        table.limits = bms::skill::limits(table.levels);
        page.tables.push_back(std::move(table));
    }
    // The table that says most first.
    const auto weight = [](const SkillTable& table) { int n = 0; for (const auto& level : table.levels) n += level.finished; return n; };
    std::stable_sort(page.tables.begin(), page.tables.end(), [&](const auto& a, const auto& b) { return weight(a) > weight(b); });
}

void summarizeSkill() {
    auto& page = gSkillPage;
    std::vector<bms::skill::Play> plays;
    plays.reserve(page.charts.size());
    for (const auto& chart : page.charts) plays.push_back(chart.play);
    page.profile = bms::skill::summarize(plays);
    std::stable_sort(page.charts.begin(), page.charts.end(), [](const auto& a, const auto& b) { return bms::skill::overall(a.play) > bms::skill::overall(b.play); });
}

void saveSkillPlays() {
    auto& page = gSkillPage;
    if (page.unsaved.empty() || skillCacheFile().empty()) { page.unsaved.clear(); return; }
    gHistory.post([plays = std::exchange(page.unsaved, {}), file = skillCacheFile()](bms::history::Store&) {
        if (bms::pattern::Cache cache; cache.open(file)) cache.savePlays(plays);
    });
}

// Starts over with one key mode: its levels at once, then what was worked out before, then the rest play by play.
void chooseSkillMode(HWND window, size_t mode) {
    auto& page = gSkillPage;
    auto& state = gPlayAnalysisWindow;
    if (mode >= page.modes.size()) return;
    KillTimer(window, ID_SKILL_STEP);
    saveSkillPlays();
    page.mode = mode;
    page.queue.clear(); page.charts.clear();
    page.failed = 0;
    page.profile = {}; page.recommendations.clear(); page.recommending = false;
    readSkillTables(page.modes[mode]);
    std::unordered_map<std::wstring_view, int> best;
    const auto library = skillLibrary();
    const auto rule = ruleSuffix();
    for (int i = 0; i < static_cast<int>(state.rows.size()); ++i) {
        const auto& play = state.rows[static_cast<size_t>(i)].play;
        const long long judged = std::accumulate(play.judgements.begin(), play.judgements.end(), 0LL);
        // One that ended early says where the player fell, not how they play a pattern that comes later.
        if (!skillPlayCounts(play, rule) || !play.hasReplay || judged * 100 < bms::history::nearGaugeProgress * static_cast<long long>(play.notes)) continue;
        const auto found = library.find(play.chart);
        if (found == library.end() || gCharts[static_cast<size_t>(found->second)].mode != page.modes[mode]) continue;
        const auto accuracy = [&](int row) { const auto& p = state.rows[static_cast<size_t>(row)].play; return bms::judgementAccuracy(p.judgements, p.notes); };
        if (const auto [at, added] = best.try_emplace(play.chart, i); !added && accuracy(i) > accuracy(at->second)) at->second = i;
    }
    for (const auto& [chart, row] : best) page.queue.push_back(row);
    std::sort(page.queue.begin(), page.queue.end()); // newest first
    if (page.queue.size() > SkillPage::chartLimit) page.queue.resize(SkillPage::chartLimit);
    page.total = static_cast<int>(page.queue.size());
    page.waiting = !page.queue.empty();
    ++gSkillRequest;
    if (page.waiting) {
        std::vector<std::pair<int, std::wstring>> names;
        for (const int row : page.queue) names.push_back({row, skillPlayName(state.rows[static_cast<size_t>(row)].play)});
        gHistory.post([names = std::move(names), file = skillCacheFile(), request = gSkillRequest, target = gWindow](bms::history::Store&) {
            auto out = std::make_unique<SkillAnswer>();
            if (bms::pattern::Cache cache; !file.empty() && cache.open(file))
                for (const auto& [row, name] : names) if (const auto data = cache.loadPlay(name)) if (auto play = bms::skill::unpack(*data)) out->known.push_back({row, std::move(*play)});
            if (PostMessageW(target, WM_SKILL_PROFILE, request, reinterpret_cast<LPARAM>(out.get()))) out.release();
        });
    }
    state.skillScroll = 0;
    syncPlayAnalysisScroll(window);
}

// The view is shown, or the history list has arrived while it is.
void enterSkillProfile(HWND window) {
    auto& page = gSkillPage;
    const auto& state = gPlayAnalysisWindow;
    if (!state.loaded) return;
    if (page.started) { SetTimer(window, ID_SKILL_STEP, USER_TIMER_MINIMUM, nullptr); return; }
    page.started = true;
    std::vector<std::pair<bms::ChartMode, int>> modes;
    const auto library = skillLibrary();
    const auto rule = ruleSuffix();
    const auto count = [&](bms::ChartMode mode, int plays) {
        if (mode == bms::ChartMode::Unknown || mode == bms::ChartMode::Other) return;
        const auto found = std::find_if(modes.begin(), modes.end(), [&](const auto& one) { return one.first == mode; });
        if (found == modes.end()) modes.push_back({mode, plays}); else found->second += plays;
    };
    for (const auto& row : state.rows)
        if (const auto found = library.find(row.play.chart); found != library.end() && skillPlayCounts(row.play, rule)) count(gCharts[static_cast<size_t>(found->second)].mode, 1);
    for (const auto& [key, index] : library) // clears from before the history, too
        if (const auto* record = gPlayRecordStore.findPlayed(std::wstring(key)); record && record->cleared) count(gCharts[static_cast<size_t>(index)].mode, 0);
    std::stable_sort(modes.begin(), modes.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const auto& [mode, plays] : modes) page.modes.push_back(mode);
    chooseSkillMode(window, 0);
}
void leaveSkillProfile(HWND window) { KillTimer(window, ID_SKILL_STEP); saveSkillPlays(); }

// Off the timer: asks for the next replay. The answer works it out and sets the timer again.
void stepSkillProfile(HWND window) {
    auto& page = gSkillPage;
    KillTimer(window, ID_SKILL_STEP);
    if (page.waiting || page.queue.empty() || gPlayAnalysisWindow.view != PlayAnalysisView::skill) return;
    page.waiting = true;
    const int row = page.queue.front();
    gHistory.post([row, id = gPlayAnalysisWindow.rows[static_cast<size_t>(row)].play.id, request = gSkillRequest, target = gWindow](bms::history::Store& store) {
        auto out = std::make_unique<SkillAnswer>();
        out->row = row;
        out->replay = store.replay(id);
        if (PostMessageW(target, WM_SKILL_PROFILE, request, reinterpret_cast<LPARAM>(out.get()))) out.release();
    });
}
void requestSkillRecommendations() {
    auto& page = gSkillPage;
    if (page.recommending || !page.profile.overall || page.charts.empty()) return;
    const auto mode = page.modes[page.mode];
    const auto library = skillLibrary();
    auto levelOf = [](const bms::Chart& chart) {
        try {
            size_t end{};
            double n = std::stod(chart.playLevel, &end);
            return end == chart.playLevel.size() && std::isfinite(n) ? n : -1.0;
        } catch (...) { return -1.0; }
    };
    std::vector<double> levels;
    for (const auto& entry : page.charts) {
        const auto& play = gPlayAnalysisWindow.rows[static_cast<size_t>(entry.row)].play;
        const auto it = library.find(play.chart);
        if (it == library.end()) continue;
        const double level = levelOf(gCharts[static_cast<size_t>(it->second)]);
        if (level >= 0) levels.push_back(level);
        if (levels.size() >= 20) break;
    }
    if (levels.empty()) return;
    std::sort(levels.begin(), levels.end());
    const double level = levels[levels.size() / 2];
    struct Candidate { std::wstring key, title, difficulty; std::filesystem::path path; double distance; };
    std::vector<Candidate> candidates;
    for (const auto& [key, index] : library) {
        const auto& chart = gCharts[static_cast<size_t>(index)];
        if (!chart.playable || chart.mode != mode || isIgnoredChart(chart)) continue;
        const double n = levelOf(chart);
        if (n < 0 || std::abs(n - level) > 2) continue;
        if (const auto* record = gPlayRecordStore.findPlayed(std::wstring(key)); record && record->cleared) continue;
        candidates.push_back({std::wstring(key), chart.title + L" " + chart.subtitle, L"Lv." + chart.playLevel, chart.path, std::abs(n - level)});
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        return a.distance == b.distance ? a.key < b.key : a.distance < b.distance;
    });
    if (candidates.size() > 120) candidates.resize(120);
    for (auto& candidate : candidates) {
        const auto found = library.find(candidate.key);
        if (found == library.end()) continue;
        const auto& table = chartTableText(gCharts[static_cast<size_t>(found->second)]);
        if (!table.level.empty()) candidate.difficulty += L" / " + table.level;
    }
    page.recommending = true;
    gHistory.post([candidates = std::move(candidates), profile = page.profile, mode,
                   file = skillCacheFile(), request = gSkillRequest, target = gWindow](bms::history::Store&) {
        auto out = std::make_unique<SkillAnswer>();
        auto& rows = out->recommendations.emplace();
        bms::pattern::Cache cache;
        if (!file.empty()) cache.open(file);
        using namespace bms::pattern;
        for (const auto& candidate : candidates) try {
            const auto result = analyzePatterns({request, candidate.key, candidate.path, file, {}, {}, {}}, cache, [] { return false; });
            if (!result.original || result.original->mode != mode || !result.original->notes) continue;
            const auto& analysis = *result.original;
            double demand = 0;
            for (auto metric : {Metric::Notes, Metric::Peak, Metric::Complex, Metric::Stamina})
                demand += score(mode, metric, analysis[metric].raw) / 4;
            const double ratio = demand / std::max(1.0, *profile.overall);
            if (ratio < 0.65 || ratio > 1.5) continue;
            double rank = 1 - std::abs(ratio - 1.1), bonus = 0;
            std::wstring reason = L"적정 난이도";
            for (auto metric : profile.weaknesses) {
                if (analysis[metric].count < bms::skill::fewestNotes || !profile[metric].skill) continue;
                const double load = score(mode, metric, analysis[metric].raw) / std::max(1.0, *profile[metric].skill);
                if (load >= 0.7 && load <= 1.6 && 0.4 - std::abs(load - 1.1) * 0.3 > bonus) {
                    bonus = 0.4 - std::abs(load - 1.1) * 0.3;
                    reason = std::wstring(name(metric)) + L" 연습";
                }
            }
            rows.push_back({candidate.key, candidate.title, candidate.difficulty, std::move(reason), rank + bonus});
        } catch (const std::exception&) {}
        std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.rank > b.rank; });
        if (rows.size() > 15) rows.resize(15);
        if (PostMessageW(target, WM_SKILL_PROFILE, request, reinterpret_cast<LPARAM>(out.get()))) out.release();
    });
}

void setSkillAnswer(WPARAM request, SkillAnswer answer) {
    auto& page = gSkillPage;
    auto& state = gPlayAnalysisWindow;
    if (request != gSkillRequest || !gChartWindow) return;
    if (answer.recommendations) {
        page.recommending = false;
        page.recommendations = std::move(*answer.recommendations);
        syncPlayAnalysisScroll(gChartWindow);
        return;
    }
    if (!page.waiting) return;
    page.waiting = false;
    if (answer.row < 0) {
        for (auto& [row, play] : answer.known) {
            std::erase(page.queue, row);
            if (play.mode == page.modes[page.mode]) page.charts.push_back({row, std::move(play)});
            else ++page.failed;
        }
    } else {
        if (state.view != PlayAnalysisView::skill || gPlaying || gLoading) { // stays in the queue
            if (state.view == PlayAnalysisView::skill) SetTimer(gChartWindow, ID_SKILL_STEP, 1000, nullptr);
            return;
        }
        std::erase(page.queue, answer.row);
        const auto& play = state.rows[static_cast<size_t>(answer.row)].play;
        auto parsed = answer.replay ? bms::parseReplay(*answer.replay) : std::nullopt;
        std::optional<bms::skill::Play> result;
        if (parsed) result = skillPlayOf(analyzePlay(playAnalysisChart(play.chart), std::make_shared<const bms::ReplayData>(std::move(*parsed)), play.rule));
        if (result && result->mode == page.modes[page.mode]) {
            page.unsaved.push_back({skillPlayName(play), bms::skill::pack(*result)});
            page.charts.push_back({answer.row, std::move(*result)});
        } else ++page.failed;
        if (page.queue.empty()) saveSkillPlays();
    }
    summarizeSkill();
    if (page.queue.empty()) requestSkillRecommendations();
    if (state.view != PlayAnalysisView::skill) return;
    syncPlayAnalysisScroll(gChartWindow);
    if (!page.queue.empty()) SetTimer(gChartWindow, ID_SKILL_STEP, USER_TIMER_MINIMUM, nullptr);
}

// ---- Drawing ----
std::wstring skillLevelName(const SkillTable& table, int level) { return level < 0 ? L"-" : table.symbol + table.levels[static_cast<size_t>(level)].name; }

// Draws the page from `top` and returns the y below it.
int paintSkillPage(HDC dc, const PlayAnalysisLayout& layout, int top) {
    using namespace bms::pattern;
    auto& page = gSkillPage;
    const auto& state = gPlayAnalysisWindow;
    const auto& profile = page.profile;
    const int left = layout.margin, right = layout.client.right - layout.margin, line = ui(24), gap = ui(18);
    const bool hovering = PtInRect(&layout.body, state.mouse) != FALSE;
    int y = top + ui(12);
    page.best.clear(); page.recommendationHits.clear();
    if (!state.loaded || page.modes.empty()) {
        const bool failed = gHistory.file().empty() || gHistoryFailureShown;
        playAnalysisText(dc, {left, y, right, y + ui(80)}, chartUiText(!state.loaded ? failed ? L"플레이 이력 파일을 열 수 없습니다." : L"불러오는 중…" :
            L"끝까지 플레이한 기록이 아직 없습니다."), uiMuted(), DT_CENTER);
        return y + ui(92);
    }
    const auto mode = page.modes[page.mode];
    const auto heading = [&](const RECT& rect, const std::wstring& title, const std::wstring& note) {
        SelectObject(dc, gFont);
        playAnalysisText(dc, rect, title, uiForeground());
        SelectObject(dc, gSmallFont);
        playAnalysisText(dc, rect, note, uiMuted(), DT_RIGHT);
    };
    const auto charts = [](int count) { return chartUiText(L"채보") + L" " + std::to_wstring(count); };
    const bool working = !page.queue.empty();

    // The sum of it
    const auto steady = std::find_if(page.tables.begin(), page.tables.end(), [](const auto& table) { return table.limits.steady >= 0; });
    const auto highest = std::find_if(page.tables.begin(), page.tables.end(), [](const auto& table) { return table.limits.highest >= 0; });
    const auto figure = [](const std::optional<double>& value, int precision, const wchar_t* unit) { return value ? number(*value, precision) + unit : std::wstring(L"-"); };
    const std::array<std::array<std::wstring, 3>, 5> tiles{{
        {chartUiText(L"안정 레벨"), steady == page.tables.end() ? L"-" : skillLevelName(*steady, steady->limits.steady), steady == page.tables.end() ? chartUiText(L"자료 부족") : steady->name},
        {chartUiText(L"최고 클리어"), highest == page.tables.end() ? L"-" : skillLevelName(*highest, highest->limits.highest), highest == page.tables.end() ? L"" : highest->name},
        {chartUiText(L"실력 점수"), figure(profile.overall, 0, L""), profile.overall ? charts(profile.charts) : chartUiText(L"자료 부족")},
        {chartUiText(L"평균 정확도"), figure(profile.accuracy, 1, L"%"), charts(profile.charts)},
        {chartUiText(L"평균 타이밍"), profile.meanMs ? signedText(*profile.meanMs, 1) + L" ms" : L"-",
            profile.meanMs ? (*profile.meanMs < 0 ? L"FAST" : L"SLOW") + std::wstring(L"  ·  ±") + number(*profile.deviationMs, 1) + L" ms" : L""}}};
    const int tileGap = ui(8), tileWidth = (right - left - tileGap * 4) / 5, tileHeight = ui(84);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int x = left + static_cast<int>(i) * (tileWidth + tileGap), pad = ui(10);
        playAnalysisBox(dc, {x, y, x + tileWidth, y + tileHeight}, uiButton());
        SelectObject(dc, gSmallFont);
        playAnalysisText(dc, {x + pad, y + ui(6), x + tileWidth - ui(4), y + ui(28)}, tiles[i][0], uiMuted());
        playAnalysisText(dc, {x + pad, y + ui(56), x + tileWidth - ui(4), y + ui(78)}, tiles[i][2], uiMuted());
        SelectObject(dc, gFont);
        playAnalysisText(dc, {x + pad, y + ui(28), x + tileWidth - ui(4), y + ui(56)}, tiles[i][1], uiForeground());
    }
    SelectObject(dc, gSmallFont);
    y += tileHeight + ui(6);
    if (working) {
        const int done = page.total - static_cast<int>(page.queue.size());
        playAnalysisText(dc, {left, y, left + ui(220), y + line}, chartUiText(L"리플레이 분석 중…") + L"  " + std::to_wstring(done) + L" / " + std::to_wstring(page.total), uiMuted());
        const RECT track{left + ui(228), y + ui(9), right, y + ui(15)};
        playAnalysisBox(dc, track, uiBorder(), ui(3));
        playAnalysisBox(dc, {track.left, track.top, track.left + MulDiv(track.right - track.left, done, std::max(1, page.total)), track.bottom}, playAnalysisColor(0), ui(3));
        y += line;
    }
    y += gap - ui(6);

    // Strengths and weaknesses: against the player's own accuracy in the same plays.
    const int half = (right - left - gap) / 2;
    const int pointsTop = y;
    for (int side = 0; side < 2; ++side) {
        const auto& list = side ? profile.weaknesses : profile.strengths;
        const int x = left + side * (half + gap), to = x + half;
        y = pointsTop;
        heading({x, y, to, y + ui(28)}, chartUiText(side ? L"약점" : L"강점"), side ? L"" : chartUiText(L"같은 플레이의 전체 정확도와 비교"));
        y += ui(32);
        if (list.empty()) playAnalysisText(dc, {x, y, to, y + line}, chartUiText(working ? L"분석 중…" : profile.charts < bms::skill::fewestLeaning ? L"자료 부족" : L"뚜렷한 패턴 없음"), uiMuted());
        for (const auto metric : list) {
            const auto& pattern = profile[metric];
            playAnalysisBox(dc, {x, y + ui(2), x + ui(4), y + line * 2 - ui(2)}, playAnalysisColor(side ? 4 : 1), ui(2));
            playAnalysisText(dc, {x + ui(12), y, to, y + line}, name(metric), uiForeground());
            playAnalysisText(dc, {x + ui(12), y, to, y + line}, signedText(*pattern.lean, 1) + L"%p  ·  " + charts(pattern.charts), uiForeground(), DT_RIGHT);
            playAnalysisText(dc, {x + ui(12), y + line, to, y + line * 2}, chartUiText(patternMeaning(metric)), uiMuted());
            y += line * 2 + ui(6);
        }
    }
    y = pointsTop + ui(32) + static_cast<int>(std::max<size_t>({1, profile.strengths.size(), profile.weaknesses.size()})) * (line * 2 + ui(6)) + ui(6);

    heading({left, y, right, y + ui(28)}, chartUiText(L"맞춤 채보 추천"), chartUiText(L"누르면 일반 플레이를 시작합니다"));
    y += ui(32);
    if (page.recommendations.empty()) {
        playAnalysisText(dc, {left, y, right, y + line}, chartUiText(working || page.recommending ? L"분석 중…" : L"추천에 필요한 기록 또는 적합한 채보가 없습니다."), uiMuted());
        y += line;
    }

    for (const auto& recommendation : page.recommendations) {
        const RECT box{left, y, right, y + ui(30)};
        page.recommendationHits.push_back({box, recommendation.key});
        if (hovering && PtInRect(&box, state.mouse)) playAnalysisBox(dc, box, uiHover());
        playAnalysisText(dc, {left + ui(8), y, left + ui(160), box.bottom}, recommendation.difficulty, uiForeground());
        playAnalysisText(dc, {left + ui(168), y, right - ui(200), box.bottom}, recommendation.title, uiForeground());
        playAnalysisText(dc, {right - ui(200), y, right - ui(8), box.bottom}, chartUiText(recommendation.reason), uiMuted(), DT_RIGHT);
        y = box.bottom;
    }
    y += gap;

    // The radar with its figures beside it
    heading({left, y, right, y + ui(28)}, chartUiText(L"실력 레이더"), chartUiText(profileOf(mode).basis == Basis::Fitted ? L"100 = 기준 채보를 완벽히 친 값" : L"100 = 기준값(이 키 모드는 추정)"));
    y += ui(32);
    {
        const int height = ui(400), split = left + std::min(ui(500), (right - left) * 11 / 20);
        const auto shown = axes(mode);
        std::array<std::wstring, 8> names;
        RadarSeries series{chartUiText(L"실력 레이더"), playAnalysisColor(0), Gdiplus::DashStyleSolid, true, false, {}};
        for (size_t i = 0; i < 8; ++i) { names[i] = name(shown[i]); series.values[i] = profile[shown[i]].skill; }
        paintRadar(dc, {left, y, split, y + height}, names, {series}, -1);
        const int x = split + ui(20), first = ui(96), cell = (right - x - first) / 3;
        int at = y + ui(8);
        const auto row = [&](const std::wstring& head, const std::array<std::wstring, 3>& cells, COLORREF color) {
            playAnalysisText(dc, {x, at, x + first, at + line}, head, color);
            for (int i = 0; i < 3; ++i) playAnalysisText(dc, {x + first + i * cell, at, x + first + (i + 1) * cell - ui(4), at + line}, cells[static_cast<size_t>(i)], color, DT_RIGHT);
            at += line;
        };
        row(chartUiText(L"지표"), {chartUiText(L"실력"), chartUiText(L"평소 대비"), chartUiText(L"채보")}, uiMuted());
        fillRect(dc, {x, at, right, at + 1}, uiBorder());
        at += ui(4);
        const auto patternRow = [&](Metric metric) {
            const auto& pattern = profile[metric];
            row(name(metric), {pattern.skill ? number(*pattern.skill, 0) : L"-", pattern.lean ? signedText(*pattern.lean, 1) + L"%p" : L"-", std::to_wstring(pattern.charts)}, pattern.skill ? uiForeground() : uiMuted());
        };
        for (const auto metric : shown) patternRow(metric);
        const auto more = extras(mode);
        for (size_t i = 0; i < extraCount(mode); ++i) if (more[i] != Metric::SofLan) patternRow(more[i]);
        y += height + gap;
    }

    // Levels in reach, a table of its own for each: their levels do not compare.
    heading({left, y, right, y + ui(28)}, chartUiText(L"가능한 난이도"), chartUiText(L"막대: 끝까지 한 채보 중 클리어한 비율"));
    y += ui(32);
    if (page.tables.empty()) {
        playAnalysisText(dc, {left, y, right, y + line}, chartUiText(gTables.empty() ? L"등록한 난이도표가 없습니다. 설정에서 난이도표를 추가하면 표시됩니다." : L"난이도표에 있는 채보의 기록이 없습니다."), uiMuted());
        y += line;
    }
    for (const auto& table : page.tables) {
        playAnalysisText(dc, {left, y, right - ui(440), y + line}, table.name, uiForeground());
        playAnalysisText(dc, {right - ui(440), y, right, y + line}, chartUiText(L"안정 레벨") + L" " + skillLevelName(table, table.limits.steady) + L"  ·  " +
            chartUiText(L"최고 클리어") + L" " + skillLevelName(table, table.limits.highest), uiForeground(), DT_RIGHT);
        y += line + ui(2);
        const int label = ui(120), text = ui(250), status = ui(84);
        for (const auto& level : table.levels) {
            const RECT track{left + label, y + ui(7), right - text - status - ui(12), y + ui(17)};
            playAnalysisText(dc, {left + ui(8), y, left + label - ui(6), y + line}, table.symbol + level.name, uiForeground());
            playAnalysisBox(dc, track, uiButton(), ui(4));
            if (level.cleared) playAnalysisBox(dc, {track.left, track.top, track.left + MulDiv(track.right - track.left, level.cleared, level.finished), track.bottom}, playAnalysisColor(0), ui(4));
            std::wstring counts = level.finished ? chartUiText(L"클리어") + L" " + std::to_wstring(level.cleared) + L" / " + std::to_wstring(level.finished) : std::wstring{};
            if (level.hard) counts += L"  ·  HARD " + std::to_wstring(level.hard);
            if (level.quit) counts += (counts.empty() ? L"" : L"  ·  ") + chartUiText(L"중단만") + L" " + std::to_wstring(level.quit);
            playAnalysisText(dc, {right - text - status, y, right - status, y + line}, counts, uiMuted());
            const auto reached = bms::skill::reach(level);
            const wchar_t* words[]{L"-", L"자료 부족", L"도전", L"안정"};
            playAnalysisText(dc, {right - status, y, right, y + line}, chartUiText(words[static_cast<size_t>(reached)]), reached == bms::skill::Reach::Steady ? uiForeground() : uiMuted(), DT_RIGHT);
            y += line;
        }
        y += ui(12);
    }
    y += gap - ui(12);

    // The plays behind the score; each opens on its own page.
    heading({left, y, right, y + ui(28)}, chartUiText(L"대표 기록"), chartUiText(L"누르면 플레이 분석을 엽니다"));
    y += ui(32);
    if (page.charts.empty()) { playAnalysisText(dc, {left, y, right, y + line}, chartUiText(working ? L"분석 중…" : L"자료 부족"), uiMuted()); y += line; }
    for (size_t i = 0; i < std::min<size_t>(page.charts.size(), SkillPage::bestRows); ++i) {
        const auto& chart = page.charts[i];
        const auto& row = state.rows[static_cast<size_t>(chart.row)];
        const RECT box{left, y, right, y + ui(28)};
        page.best.push_back({box, chart.row});
        if (hovering && PtInRect(&box, state.mouse)) playAnalysisBox(dc, box, uiHover());
        int x = right - ui(8);
        for (const auto& [text, width] : {std::pair{number(bms::skill::overall(chart.play), 0), ui(60)}, std::pair{number(bms::judgementAccuracy(row.play.judgements, row.play.notes), 2) + L"%", ui(80)},
                 std::pair{playAnalysisLamp(row.play), ui(110)}, std::pair{playAnalysisDate(row.play.playedAt, L"%Y-%m-%d"), ui(100)}}) {
            playAnalysisText(dc, {x - width, y, x, box.bottom}, text, uiForeground(), DT_RIGHT);
            x -= width;
        }
        playAnalysisText(dc, {left + ui(8), y, x - ui(8), box.bottom}, std::to_wstring(i + 1) + L".  " + row.title, uiForeground());
        y = box.bottom;
    }
    y += gap;
    std::vector<std::wstring> notes{chartUiText(L"채보마다 현재 규칙으로 끝까지 친 가장 정확한 플레이를 씁니다. 최근 기록 1000건에서 찾습니다."),
        chartUiText(L"강점과 약점은 본인의 평소 정확도와 비교한 값입니다. 다른 플레이어와 비교한 값이 아닙니다.")};
    if (page.failed) notes.push_back(chartUiText(L"재현하지 못해 뺀 플레이") + L": " + std::to_wstring(page.failed));
    for (const auto& note : notes) { playAnalysisText(dc, {left, y, right, y + ui(20)}, note, uiMuted()); y += ui(20); }
    return y + ui(16);
}

const wchar_t* skillModeName(bms::ChartMode mode) {
    using bms::ChartMode;
    switch (mode) {
    case ChartMode::FourKey: return L"4KEY"; case ChartMode::FiveKey: return L"5KEY"; case ChartMode::SixKey: return L"6KEY";
    case ChartMode::SevenKey: return L"7KEY"; case ChartMode::EightKey: return L"8KEY"; case ChartMode::TenKey: return L"10KEY";
    case ChartMode::FourteenKey: return L"14KEY"; case ChartMode::Keyboard24: return L"24KEY"; case ChartMode::PopnNine: return L"PMS";
    default: return L"-";
    }
}
// Over the page: the bar with the way back and the key modes.
void paintSkillBar(HDC dc, const PlayAnalysisLayout& layout) {
    auto& page = gSkillPage;
    fillRect(dc, {0, 0, layout.client.right, layout.top.bottom}, uiBackground());
    fillRect(dc, {0, layout.top.bottom - 1, layout.client.right, layout.top.bottom}, uiBorder());
    playAnalysisButton(dc, layout.back, L"← " + chartUiText(L"처음"), true);
    page.tabs.assign(page.modes.size(), {});
    const int width = ui(64);
    int x = layout.client.right - layout.margin - static_cast<int>(page.modes.size()) * width;
    const int first = x;
    for (size_t i = 0; i < page.modes.size(); ++i, x += width) {
        auto& tab = page.tabs[i];
        tab = {x, layout.top.top, x + width, layout.top.bottom};
        const bool front = i == page.mode;
        playAnalysisText(dc, tab, skillModeName(page.modes[i]), front || PtInRect(&tab, gPlayAnalysisWindow.mouse) ? uiForeground() : uiMuted(), DT_CENTER);
        if (front) fillRect(dc, {tab.left + ui(4), tab.bottom - ui(3), tab.right - ui(4), tab.bottom}, playAnalysisColor(0));
    }
    SelectObject(dc, gFont);
    playAnalysisText(dc, {layout.back.right + ui(16), layout.top.top, first - ui(8), layout.top.bottom}, chartUiText(L"실력 프로필"), uiForeground());
    SelectObject(dc, gSmallFont);
}

void clickSkillPage(HWND window, const PlayAnalysisLayout& layout, POINT point) {
    auto& page = gSkillPage;
    for (size_t i = 0; i < page.tabs.size(); ++i) if (PtInRect(&page.tabs[i], point)) { if (i != page.mode) chooseSkillMode(window, i); return; }
    if (!PtInRect(&layout.body, point)) return;
    for (const auto& [box, key] : page.recommendationHits) if (PtInRect(&box, point)) {
        const int index = playAnalysisChart(key);
        if (index >= 0 && !gPlaying && !gLoading) {
            closeChartWindow();
            beginSelectedChart(false, false, {}, index);
        }
        return;
    }
    for (const auto& [box, row] : page.best) if (PtInRect(&box, point)) { openSkillPlay(window, row); return; }
}
