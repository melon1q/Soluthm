// The pattern page of the play history analysis: a radar of what the chart asks for (PatternAnalysis.h), as its
// author wrote it, as this play's lane options arranged it, what the play got of that, and against another chart. A worker of its own reads the
// cache, parses and analyses; the window thread only draws. It needs no replay and no reproduced result, and a chart
// file that is gone only costs the page what the cache does not hold.
// Included from PlayAnalysisHost.inl after its drawing helpers.

struct PatternJob {
    WPARAM request{};
    std::wstring key;                                // the play's chart record key
    std::filesystem::path path, cache;               // no path when the library has no such file
    std::shared_ptr<const bms::ReplayData> replay;   // for this play's arrangement; may be null
    std::wstring rule;
    std::shared_ptr<const PlayedNotes> played;       // when the replay reproduced its result
};
struct PatternResult {
    std::shared_ptr<const bms::pattern::Analysis> original, arranged;
    std::optional<bms::pattern::PlayedRates> played; // of the arranged chart's load, by metric
    const wchar_t* reason{}; // why there is no original
};

// One job, on the worker. `stale` says that nobody waits for it any more.
template <class Stale> PatternResult analyzePatterns(const PatternJob& job, const bms::pattern::Cache& cache, Stale&& stale) {
    using namespace bms::pattern;
    PatternResult out;
    // A key that is a path says nothing about the content: such charts are analysed every time.
    const bool keep = job.key.starts_with(L"sha256:");
    const auto find = [&](const std::optional<std::uint64_t>& layout) -> std::shared_ptr<const Analysis> {
        if (keep) if (auto found = cache.load({job.key, layout})) return std::make_shared<const Analysis>(std::move(*found));
        return nullptr;
    };
    const auto work = [&](const bms::Chart& chart, const std::optional<std::uint64_t>& layout) -> std::shared_ptr<const Analysis> {
        auto result = analyze(chart);
        if (!result) return nullptr;
        if (keep) cache.save({job.key, layout}, *result);
        return std::make_shared<const Analysis>(std::move(*result));
    };
    out.original = find({});
    if (!out.original) {
        out.reason = L"채보 파일이 없고 저장된 분석도 없어 패턴을 표시할 수 없습니다.";
        if (job.path.empty() || stale()) return out;
        const auto chart = originalChart(job.path);
        out.reason = L"채보 파일이 기록과 다르거나 읽을 수 없어 패턴을 분석할 수 없습니다.";
        if (recordChartId(chart.path, chart.md5, chart.sha256).key != job.key) return out;
        out.original = work(chart, {});
        if (!out.original) { out.reason = L"이 채보의 키 모드나 노트 시각은 패턴 분석을 지원하지 않습니다."; return out; }
    }
    out.reason = nullptr;
    if (!job.replay || job.replay->chartKey != job.key || stale()) return out;
    out.arranged = find(job.replay->layout);
    if (job.played) { // the loads of the notes are not kept, so this chart is always analysed
        NoteLoads loads;
        if (auto result = analyze(job.played->chart, &loads)) {
            out.played = playedRates(loads, job.played->credit);
            if (!out.arranged) {
                if (keep) cache.save({job.key, job.replay->layout}, *result);
                out.arranged = std::make_shared<const Analysis>(std::move(*result));
            }
        }
    }
    if (!out.arranged && !job.path.empty()) try {
        const auto chart = chartOfReplay(job.path, *job.replay, job.rule);
        if (recordChartId(chart.path, chart.md5, chart.sha256).key == job.key && bms::replayLayoutFingerprint(chart) == job.replay->layout)
            out.arranged = work(chart, job.replay->layout);
    } catch (const std::exception&) {} // an arrangement this build does not know: the original is enough
    return out;
}

// Holds one waiting job: a newer one takes its place. Its cache file closes after half a minute without work.
class PatternWorker {
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::optional<PatternJob> next_;
    std::atomic<WPARAM> latest_{};
    std::atomic<bool> stop_{};
    void run(HWND target) {
        std::optional<bms::pattern::Cache> cache;
        std::filesystem::path file;
        for (;;) {
            PatternJob job;
            {
                std::unique_lock lock(mutex_);
                const auto ready = [&] { return stop_ || next_; };
                if (!changed_.wait_for(lock, std::chrono::seconds(30), ready)) { cache.reset(); changed_.wait(lock, ready); }
                if (stop_) return;
                job = std::move(*next_);
                next_.reset();
            }
            auto out = std::make_unique<PatternResult>();
            try {
                if (!cache || file != job.cache) {
                    cache.emplace();
                    file = job.cache;
                    if (!file.empty()) cache->open(file); // without a file every chart is analysed anew
                }
                *out = analyzePatterns(job, *cache, [&] { return stop_ || latest_ != job.request; });
            } catch (const std::exception&) {
                *out = {};
                out->reason = L"채보 파일이 기록과 다르거나 읽을 수 없어 패턴을 분석할 수 없습니다.";
            }
            if (PostMessageW(target, WM_PATTERN_ANALYSIS, job.request, reinterpret_cast<LPARAM>(out.get()))) out.release();
        }
    }
public:
    void post(PatternJob job, HWND target) {
        latest_ = job.request;
        { std::lock_guard lock(mutex_); next_ = std::move(job); }
        if (!thread_.joinable()) thread_ = std::thread([this, target] { run(target); });
        changed_.notify_one();
    }
    void forget() { latest_ = 0; std::lock_guard lock(mutex_); next_.reset(); }
    void stop() {
        if (!thread_.joinable()) return;
        { std::lock_guard lock(mutex_); stop_ = true; }
        changed_.notify_one();
        thread_.join();
        stop_ = false;
        next_.reset();
    }
    ~PatternWorker() { stop(); }
};
PatternWorker gPatternWorker;

struct PatternPage {
    bool shown{};                  // this page is in front of the play's own
    bool working{};
    WPARAM request{};              // the answer it waits for
    PatternResult result;
    std::wstring key, title;       // of the open chart
    struct Pinned { std::wstring key, title; std::shared_ptr<const bms::pattern::Analysis> analysis; };
    std::optional<Pinned> pinned;  // the chart to compare with; it stays while the window is open
    bms::pattern::Metric selected{bms::pattern::Metric::Notes};
    // Where the last drawing put what can be clicked.
    RECT pin{}, unpin{}, toggle{};
    std::array<RECT, bms::pattern::metricCount> rows{}, labels{};
};
PatternPage gPatternPage;
bool gShowPlayedPatterns = true; // the button beside this play's outline; it stays when the window closes
WPARAM gPatternRequest{};

void clearPatternPage() { // back on the list, or before another play
    auto& page = gPatternPage;
    page.working = false;
    page.request = 0;
    page.result = {};
    page.key.clear(); page.title.clear();
    page.pin = page.unpin = page.toggle = {}; page.rows = {}; page.labels = {};
    gPatternWorker.forget();
}
void requestPatterns(const bms::history::Play& play, const std::wstring& title, int chart, std::shared_ptr<const bms::ReplayData> replay,
    std::shared_ptr<const PlayedNotes> played) {
    auto& page = gPatternPage;
    if (!++gPatternRequest) ++gPatternRequest;
    page.request = gPatternRequest;
    page.working = true;
    page.key = play.chart;
    page.title = title;
    gPatternWorker.post({page.request, play.chart, chart >= 0 ? gCharts[static_cast<size_t>(chart)].path : std::filesystem::path{},
        gSettingsFile.empty() ? std::filesystem::path{} : gSettingsFile.parent_path() / L"pattern-cache.sqlite", std::move(replay), play.rule, std::move(played)}, gWindow);
}
void setPatternResult(WPARAM request, PatternResult result) {
    auto& page = gPatternPage;
    if (!page.working || request != page.request || !gChartWindow) return;
    page.result = std::move(result);
    page.working = false;
    if (page.shown) syncPlayAnalysisScroll(gChartWindow);
}

// ---- Radar ----
// One outline on the radar. A new kind of outline, such as a player's skill over many plays, is one more of these with
// the same scale: 100 is the reference. An axis without a value leaves a gap.
struct RadarSeries {
    std::wstring name;
    COLORREF color{};
    Gdiplus::DashStyle dash{Gdiplus::DashStyleSolid};
    bool filled{}, square{}; // square marks tell this play apart without its colour
    std::array<std::optional<double>, 8> values;
};
constexpr double radarLimit = 200;
// This play's outline: a magenta far from the chart's blue, also for the colour blind. Checked with the three others.
COLORREF playedPatternColor() { return gLightUi ? RGB(194, 50, 138) : RGB(201, 63, 146); }

void paintRadarMark(HDC dc, int x, int y, COLORREF color, int size, bool square) { playAnalysisBox(dc, {x - size, y - size, x + size, y + size}, color, square ? 0 : size); }

// Draws into `rect` and returns where each axis is labelled.
std::array<RECT, 8> paintRadar(HDC dc, const RECT& rect, const std::array<std::wstring, 8>& names, const std::vector<RadarSeries>& series, int emphasized) {
    // The figures stand side by side under the name, four of them in two lines.
    const int perLine = series.size() > 3 ? 2 : 3, figureLine = ui(20), labelWidth = ui(112);
    const int labelHeight = figureLine * (series.size() > 3 ? 3 : 2), centerX = (rect.left + rect.right) / 2, centerY = (rect.top + rect.bottom) / 2;
    const int radius = std::max(ui(40), std::min((static_cast<int>(rect.right - rect.left)) / 2 - labelWidth, static_cast<int>(rect.bottom - rect.top) / 2 - labelHeight - ui(4)));
    const auto at = [&](size_t axis, double value) {
        const double angle = -std::numbers::pi / 2 + axis * std::numbers::pi / 4, length = radius * std::clamp(value, 0.0, radarLimit) / radarLimit;
        return Gdiplus::PointF(static_cast<float>(centerX + length * std::cos(angle)), static_cast<float>(centerY + length * std::sin(angle)));
    };
    const auto color = [](COLORREF c, BYTE alpha = 255) { return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c)); };
    {
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const Gdiplus::Pen grid(color(uiBorder())), strong(color(uiMuted()));
        for (const double ring : {50.0, 100.0, 150.0, 200.0}) {
            std::array<Gdiplus::PointF, 8> points;
            for (size_t i = 0; i < 8; ++i) points[i] = at(i, ring);
            graphics.DrawPolygon(ring == 100 ? &strong : &grid, points.data(), 8);
        }
        for (size_t i = 0; i < 8; ++i) graphics.DrawLine(static_cast<int>(i) == emphasized ? &strong : &grid, at(i, 0), at(i, radarLimit));
        for (const auto& one : series) {
            std::array<Gdiplus::PointF, 8> points;
            bool whole = true;
            for (size_t i = 0; i < 8; ++i) { points[i] = at(i, one.values[i].value_or(0)); whole = whole && one.values[i]; }
            if (one.filled && whole) { const Gdiplus::SolidBrush brush(color(one.color, 40)); graphics.FillPolygon(&brush, points.data(), 8); }
            Gdiplus::Pen pen(color(one.color), static_cast<float>(std::max(2, ui(2))));
            pen.SetDashStyle(one.dash);
            for (size_t i = 0; i < 8; ++i) if (one.values[i] && one.values[(i + 1) % 8]) graphics.DrawLine(&pen, points[i], points[(i + 1) % 8]);
        }
    }
    for (const auto& one : series) for (size_t i = 0; i < 8; ++i)
        if (one.values[i]) { const auto point = at(i, *one.values[i]); paintRadarMark(dc, static_cast<int>(point.X), static_cast<int>(point.Y), one.color, ui(3), one.square); }
    SelectObject(dc, gSmallFont);
    for (const int ring : {100, 200}) {
        const auto point = at(0, ring);
        playAnalysisText(dc, {static_cast<int>(point.X) + ui(4), static_cast<int>(point.Y), static_cast<int>(point.X) + ui(40), static_cast<int>(point.Y) + ui(18)}, std::to_wstring(ring), uiMuted());
    }
    std::array<RECT, 8> labels{};
    for (size_t i = 0; i < 8; ++i) {
        const auto point = at(i, radarLimit);
        const int side = i == 0 || i == 4 ? 0 : i < 4 ? 1 : -1, x = static_cast<int>(point.X) + side * ui(8), y = static_cast<int>(point.Y);
        const int left = side == 0 ? x - labelWidth / 2 : side > 0 ? x : x - labelWidth;
        const int top = i == 0 ? y - labelHeight - ui(4) : i == 4 ? y + ui(4) : y - labelHeight / 2;
        labels[i] = {left, top, left + labelWidth, top + labelHeight};
        const UINT align = side == 0 ? DT_CENTER : side > 0 ? DT_LEFT : DT_RIGHT;
        playAnalysisText(dc, {left, top, left + labelWidth, top + figureLine}, names[i], static_cast<int>(i) == emphasized ? uiForeground() : uiMuted(), align);
        // The real figure of every outline, in the order of the legend, however far outside the radar it is.
        const int slot = ui(36), total = slot * std::min(perLine, static_cast<int>(series.size()));
        const int first = side == 0 ? x - total / 2 : side > 0 ? left : left + labelWidth - total;
        for (int n = 0; n < static_cast<int>(series.size()); ++n) {
            const auto& one = series[static_cast<size_t>(n)];
            const int from = first + n % perLine * slot, line = top + (1 + n / perLine) * figureLine;
            fillRect(dc, {from, line + ui(8), from + ui(4), line + ui(12)}, one.color);
            playAnalysisText(dc, {from + ui(6), line, from + slot, line + figureLine}, one.values[i] ? number(*one.values[i], 0) : L"-", uiForeground());
        }
    }
    return labels;
}

const wchar_t* patternMeaning(bms::pattern::Metric metric) {
    constexpr const wchar_t* texts[]{L"전체 물량. 순간·지속·평균 밀도를 함께 봅니다.", L"0.25초, 0.5초, 1초 동안의 가장 높은 노트 밀도입니다.",
        L"동시치기의 크기와 빈도, 모양의 변화입니다.", L"같은 레인을 연달아 치는 속도와 길이입니다.",
        L"한 레인을 일정하게 치면서 다른 레인을 함께 치는 부담입니다.", L"이웃한 레인을 차례로 치는 속도와 길이입니다.",
        L"정형 패턴이 아니거나 여러 패턴이 겹치는 구간의 밀도입니다.", L"스크래치의 빈도와 건반이 겹치는 정도입니다.",
        L"두 곳을 번갈아 치는 속도와 길이입니다.", L"롱노트를 잡고 떼는 부담과 잡은 채 치는 노트입니다.",
        L"살짝 어긋난 동시치기의 빈도입니다.", L"긴 시간 이어지는 밀도입니다.", L"변속과 정지의 정도입니다."};
    static_assert(std::size(texts) == bms::pattern::metricCount);
    return texts[static_cast<size_t>(metric)];
}

// How the raw value came from the measured ones below it. Follows Engine::run and its density() and scroll().
std::wstring patternRawText(const bms::pattern::Analysis& analysis, bms::pattern::Metric metric) {
    using bms::pattern::Metric;
    const auto& t = bms::pattern::tuning;
    const auto& m = analysis[metric];
    const auto part = [](double weight, double value) { return number(weight, 2) + L"×" + number(value, 2); };
    const std::wstring equals = L" = " + number(m.raw, 2);
    switch (metric) {
    case Metric::Notes: return part(t.notesBurst, m.burst) + L" + " + part(t.notesSustain, m.sustained) + L" + " + part(t.notesAverage, m.average) + equals;
    case Metric::Peak: return chartUiText(L"창마다") + L" " + number(t.peakMaximum, 1) + L"×" + chartUiText(L"최대") + L" + " + number(1 - t.peakMaximum, 1) + L"×" + chartUiText(L"상위 5%") + equals;
    case Metric::Stamina: return chartUiText(L"4초 창 밀도의 상위 90초 가중 평균") + equals;
    case Metric::SofLan: {
        const double minutes = std::max(t.minimumSeconds, analysis.seconds) / 60;
        return part(t.soflanDistance, analysis.speedDistance) + L" + " + part(t.soflanChange, std::log2(1 + analysis.speedChanges / minutes)) + L" + " +
            part(t.soflanStop, std::log2(1 + analysis.stops / minutes)) + equals;
    }
    default: return part(t.burstShare, m.burst) + L" + " + part(1 - t.burstShare, m.sustained) + equals;
    }
}

// The basis of one score: the measured value, the reference and how one becomes the other, then where it comes from.
// `played` is the line for this play's own figure, empty for none.
void paintPatternBasis(HDC dc, const RECT& rect, const bms::pattern::Analysis& analysis, bms::pattern::Metric metric, const std::wstring& played) {
    using bms::pattern::Metric;
    const auto& m = analysis[metric];
    const auto at = static_cast<size_t>(metric);
    const int line = ui(22), middle = rect.left + (rect.right - rect.left) / 2;
    int y = rect.top;
    SelectObject(dc, gFont);
    playAnalysisText(dc, {rect.left, y, rect.right, y + ui(28)}, bms::pattern::name(metric), uiForeground());
    y += ui(28);
    SelectObject(dc, gSmallFont);
    RECT words{rect.left, y, rect.right, y + ui(40)};
    SetTextColor(dc, uiMuted());
    DrawTextW(dc, chartUiText(patternMeaning(metric)).c_str(), -1, &words, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    y += ui(42);
    playAnalysisText(dc, {rect.left, y, rect.left + ui(56), y + line}, chartUiText(L"원시값"), uiMuted());
    playAnalysisText(dc, {rect.left + ui(56), y, rect.right, y + line}, patternRawText(analysis, metric), uiForeground());
    y += line;
    playAnalysisText(dc, {rect.left, y, rect.left + ui(56), y + line}, chartUiText(L"점수"), uiMuted());
    const double power = bms::pattern::curve[at];
    playAnalysisText(dc, {rect.left + ui(56), y, rect.right, y + line}, L"100 × (" + number(m.raw, 2) + L" ÷ " + number(bms::pattern::profileOf(analysis.mode).reference[at], 2) + L")" +
        (power == 1 ? L"" : L"^" + number(power, 1)) + L" = " + number(bms::pattern::score(analysis, metric), 1), uiForeground());
    y += line;
    if (!played.empty()) {
        playAnalysisText(dc, {rect.left, y, rect.left + ui(56), y + line}, chartUiText(L"플레이"), uiMuted());
        playAnalysisText(dc, {rect.left + ui(56), y, rect.right, y + line}, played, uiForeground());
        y += line;
    }
    y += ui(6);
    const auto pair = [&](const std::wstring& a, const std::wstring& av, const std::wstring& b, const std::wstring& bv) {
        for (const auto& [left, name, value] : {std::tuple{static_cast<int>(rect.left), a, av}, std::tuple{middle + ui(6), b, bv}}) {
            const int right = left == rect.left ? middle - ui(6) : static_cast<int>(rect.right);
            playAnalysisText(dc, {left, y, right, y + line}, name, uiMuted());
            playAnalysisText(dc, {left, y, right, y + line}, value, uiForeground(), DT_RIGHT);
        }
        y += line;
    };
    const auto seconds = [&](double value) { return number(value, 1) + chartUiText(L"초"); };
    if (metric == Metric::SofLan) {
        pair(chartUiText(L"주 속도와의 거리"), number(analysis.speedDistance, 2), chartUiText(L"변속 / 정지"), std::to_wstring(analysis.speedChanges) + L" / " + std::to_wstring(analysis.stops));
        return;
    }
    if (metric == Metric::Peak) {
        constexpr const wchar_t* windows[]{L"250 ms", L"500 ms", L"1000 ms"};
        for (size_t w = 0; w < 3; ++w)
            pair(std::wstring(windows[w]) + L" " + chartUiText(L"최대"), number(analysis.densityMaximum[w], 1), chartUiText(L"상위 5%"), number(analysis.densityHigh[w], 1));
    } else {
        pair(chartUiText(L"순간 (4초)"), number(m.burst, 2), chartUiText(L"지속 (30초)"), number(m.sustained, 2));
        pair(chartUiText(L"평균"), number(m.average, 2), chartUiText(L"최대"), number(m.peak, 2));
    }
    pair(chartUiText(L"강한 구간 합계"), seconds(m.activeSeconds), chartUiText(L"가장 긴 구간"), seconds(m.longestSeconds));
    pair(chartUiText(L"빠른 간격"), m.fastestMs > 0 ? number(m.fastestMs, 0) + L" ms" : L"-", chartUiText(metric == Metric::Chord ? L"최대 동시 입력" : L"가장 긴 연쇄"), m.chain ? std::to_wstring(m.chain) : L"-");
    y += ui(6);
    // The load over the song. The chart window's other time graphs use the same blue.
    const RECT plot{rect.left, y, rect.right, rect.bottom - ui(20)};
    const float top = *std::max_element(m.curve.begin(), m.curve.end());
    if (plot.bottom - plot.top < ui(16) || top <= 0) return;
    const int count = static_cast<int>(m.curve.size()), width = plot.right - plot.left;
    for (int i = 0; i < count; ++i) {
        const int tall = static_cast<int>(std::lround(m.curve[static_cast<size_t>(i)] / top * (plot.bottom - plot.top)));
        const int x = plot.left + MulDiv(width, i, count);
        if (tall > 0) fillRect(dc, {x, plot.bottom - tall, std::max<int>(x + 1, plot.left + MulDiv(width, i + 1, count) - 1), plot.bottom}, playAnalysisColor(0));
    }
    fillRect(dc, {plot.left, plot.bottom, plot.right, plot.bottom + 1}, uiBorder());
    playAnalysisText(dc, {plot.left, plot.bottom + ui(2), plot.right, plot.bottom + ui(20)}, L"0:00", uiMuted());
    playAnalysisText(dc, {plot.left, plot.bottom + ui(2), plot.right, plot.bottom + ui(20)}, chartUiText(L"시간에 따른 부하"), uiMuted(), DT_CENTER);
    playAnalysisText(dc, {plot.left, plot.bottom + ui(2), plot.right, plot.bottom + ui(20)}, chartTime(analysis.seconds), uiMuted(), DT_RIGHT);
}

// Draws the pattern page from `top` and returns the y below it.
int paintPatternPage(HDC dc, const RECT& body, int margin, int top, POINT mouse) {
    using namespace bms::pattern;
    auto& page = gPatternPage;
    const int left = margin, right = body.right - margin, line = ui(24);
    int y = top + ui(12);
    page.pin = page.unpin = page.toggle = {}; page.rows = {}; page.labels = {};
    const auto* original = page.result.original.get();
    if (!original) {
        playAnalysisText(dc, {left, y, right, y + ui(80)}, chartUiText(page.working || gPlayAnalysisWindow.working ? L"패턴 분석 중…" : page.result.reason ? page.result.reason : L"-"), uiMuted(), DT_CENTER);
        return y + ui(92);
    }
    const auto mode = original->mode;
    const auto shown = axes(mode);
    const auto* arranged = page.result.arranged.get();
    // MIRROR, or no option at all: a second outline would lie under the first.
    const bool same = arranged && std::equal(original->metrics.begin(), original->metrics.end(), arranged->metrics.begin(),
        [](const auto& a, const auto& b) { return std::abs(a.raw - b.raw) <= 1e-3 * std::max(1.0, a.raw); });
    // What this play got: the score of the chart it was played on, times the share of the load it hit.
    const auto* playedOn = page.result.played ? page.result.arranged.get() : nullptr;
    const auto playedScore = [&](Metric m) -> std::optional<double> {
        const double chart = score(*playedOn, m);
        const auto& rate = (*page.result.played)[static_cast<size_t>(m)];
        return rate ? std::optional(chart * *rate) : m != Metric::SofLan && chart <= 0 ? std::optional(0.0) : std::nullopt;
    };
    const bool showPlayed = playedOn && gShowPlayedPatterns;
    if (same) arranged = nullptr;
    const auto* other = page.pinned && page.pinned->key != page.key ? page.pinned->analysis.get() : nullptr;

    struct Shown {
        const wchar_t* head; // its column in the table
        bms::ChartMode mode;
        std::function<std::optional<double>(Metric)> value;
        RadarSeries radar;
    };
    std::vector<Shown> all;
    const auto push = [&](const wchar_t* head, const Analysis* analysis, std::wstring name, COLORREF color, Gdiplus::DashStyle dash, bool played = false) {
        if (!analysis) return;
        Shown one{head, analysis->mode, [analysis](Metric m) { return std::optional(score(*analysis, m)); }, {std::move(name), color, dash, all.empty(), played, {}}};
        if (played) one.value = playedScore;
        const auto theirs = axes(analysis->mode);
        for (size_t i = 0; i < shown.size(); ++i) if (theirs[i] == shown[i]) one.radar.values[i] = one.value(shown[i]);
        all.push_back(std::move(one));
    };
    push(L"점수", original, chartUiText(L"채보 원본"), playAnalysisColor(0), Gdiplus::DashStyleSolid);
    push(L"배치", arranged, chartUiText(L"이 플레이의 배치"), playAnalysisColor(1), Gdiplus::DashStyleDash);
    push(L"비교", other, chartUiText(L"비교") + L": " + (other ? page.pinned->title : L""), playAnalysisColor(2), Gdiplus::DashStyleDot);
    if (showPlayed) push(L"플레이", playedOn, chartUiText(L"이 플레이의 결과"), playedPatternColor(), Gdiplus::DashStyleSolid, true); // on top of the others

    // A click on an axis or a row chooses whose basis is shown.
    auto metric = page.selected;
    if (!hasTurntable(mode) && metric == Metric::Scratch) metric = Metric::Notes;

    const int radarHeight = ui(456), split = left + std::min(ui(540), (right - left) * 3 / 5);
    const RECT radar{left, y, split, y + radarHeight};
    std::array<std::wstring, 8> names;
    std::vector<RadarSeries> outlines;
    for (size_t i = 0; i < 8; ++i) names[i] = name(shown[i]);
    for (const auto& one : all) outlines.push_back(one.radar);
    const auto labels = paintRadar(dc, radar, names, outlines, static_cast<int>(std::find(shown.begin(), shown.end(), metric) - shown.begin()));
    for (size_t i = 0; i < 8; ++i) page.labels[static_cast<size_t>(shown[i])] = labels[i];

    // The legend and the comparison, then the basis of the chosen score.
    const int side = split + ui(20);
    int at = y;
    const auto legend = [&](const std::wstring& text, COLORREF color, COLORREF ink, int to) {
        fillRect(dc, {side, at + ui(10), side + ui(14), at + ui(13)}, color);
        playAnalysisText(dc, {side + ui(20), at, to, at + line}, text, ink);
        at += line;
    };
    for (const auto& one : all) if (!one.radar.square) legend(one.radar.name, one.radar.color, uiForeground(), right);
    const int half = (right - side - ui(8)) / 2;
    const auto button = [&](const RECT& rect, const wchar_t* text, bool enabled) {
        const bool hover = enabled && PtInRect(&rect, mouse) && PtInRect(&body, mouse);
        playAnalysisOutlined(dc, rect, hover ? uiHover() : uiButton(), uiBorder());
        playAnalysisText(dc, rect, chartUiText(text), enabled ? uiForeground() : RGB(130, 130, 130), DT_CENTER);
    };
    // This play's outline keeps its line while it is hidden, with the button that brings it back.
    page.toggle = {right - ui(84), at + ui(1), right, at + ui(25)};
    button(page.toggle, showPlayed || !playedOn ? L"숨기기" : L"표시", playedOn != nullptr);
    at += ui(1);
    legend(chartUiText(L"이 플레이의 결과"), showPlayed ? playedPatternColor() : uiBorder(), showPlayed ? uiForeground() : uiMuted(), page.toggle.left - ui(8));
    at += ui(7);
    page.pin = {side, at, side + half, at + ui(28)};
    page.unpin = {side + half + ui(8), at, right, at + ui(28)};
    button(page.pin, L"비교 대상으로 고정", !page.pinned || page.pinned->key != page.key);
    button(page.unpin, L"비교 해제", page.pinned.has_value());
    at += ui(32);
    if (!other) {
        playAnalysisText(dc, {side, at, right, at + ui(20)}, chartUiText(page.pinned ? L"고정됨. 목록에서 다른 기록을 열면 겹쳐 봅니다." : L"고정한 뒤 다른 기록을 열면 겹쳐 봅니다."), uiMuted());
        at += ui(20);
    }
    std::wstring playedText;
    if (showPlayed) {
        const auto& rate = (*page.result.played)[static_cast<size_t>(metric)];
        playedText = rate ? number(score(*playedOn, metric), 1) + L" × " + number(*rate * 100, 1) + L"% = " + number(*playedScore(metric), 1) : L"-";
    }
    paintPatternBasis(dc, {side, at + ui(6), right, y + radarHeight}, *original, metric, playedText);
    y += radarHeight + ui(12);

    // Every score with its basis in one table; a row can be chosen like an axis.
    const std::array<std::wstring, 6> tail{chartUiText(L"원시값"), chartUiText(L"기준값"), chartUiText(L"지속"), chartUiText(L"최장 구간"), chartUiText(L"빠른 간격"), chartUiText(L"노트")};
    const int first = ui(104), columns = static_cast<int>(all.size() + tail.size()), cell = (right - left - first - ui(8)) / columns;
    const auto row = [&](const std::wstring& name, const std::vector<std::wstring>& cells, COLORREF color) {
        playAnalysisText(dc, {left + ui(8), y, left + first, y + line}, name, color);
        for (size_t i = 0; i < cells.size(); ++i)
            playAnalysisText(dc, {left + first + static_cast<int>(i) * cell, y, left + first + static_cast<int>(i + 1) * cell - ui(4), y + line}, cells[i], color, DT_RIGHT);
    };
    std::vector<std::wstring> head;
    for (const auto& one : all) head.push_back(chartUiText(one.head));
    head.insert(head.end(), tail.begin(), tail.end());
    row(chartUiText(L"지표"), head, uiMuted());
    for (size_t i = 0; i < all.size(); ++i) fillRect(dc, {left + first + static_cast<int>(i + 1) * cell - ui(18), y + line - ui(1), left + first + static_cast<int>(i + 1) * cell - ui(4), y + line + ui(1)}, all[i].radar.color);
    y += line + ui(4);
    const auto metricRow = [&](Metric m) {
        const auto index = static_cast<size_t>(m);
        const auto& value = (*original)[m];
        const RECT box{left, y, right, y + line};
        page.rows[index] = box;
        if (m == metric || (PtInRect(&box, mouse) && PtInRect(&body, mouse))) playAnalysisBox(dc, box, uiHover());
        std::vector<std::wstring> cells;
        for (const auto& one : all) {
            // SCRATCH of a chart without a turntable, against one with it, is no measure of the pattern.
            const auto figure = m != Metric::Scratch || hasTurntable(one.mode) ? one.value(m) : std::nullopt;
            cells.push_back(figure ? number(*figure, 0) : L"-");
        }
        const bool timed = m != Metric::SofLan, levels = timed && m != Metric::Peak && m != Metric::Stamina; // those two are made otherwise
        cells.insert(cells.end(), {number(value.raw, 2), number(profileOf(mode).reference[index], 2), levels ? number(value.sustained, 2) : L"-",
            timed ? number(value.longestSeconds, 1) + chartUiText(L"초") : L"-", value.fastestMs > 0 ? number(value.fastestMs, 0) + L" ms" : L"-", std::to_wstring(value.count)});
        row(name(m), cells, uiForeground());
        y += line;
    };
    for (const auto m : shown) metricRow(m);
    fillRect(dc, {left, y + ui(3), right, y + ui(4)}, uiBorder());
    y += ui(8);
    for (size_t i = 0; i < extraCount(mode); ++i) metricRow(extras(mode)[i]);
    y += ui(8);

    // What the figures are, and what they are not.
    std::vector<std::wstring> notes{chartUiText(L"100은 7키 레벨 12 부근 채보의 값입니다. 검증된 난이도가 아니라 채보의 성향을 비교하는 참고 지표입니다.")};
    if (profileOf(mode).basis == Basis::Estimated) notes.push_back(chartUiText(L"이 키 모드의 기준값은 실제 채보로 맞추지 않은 추정값입니다."));
    if (original->branches) notes.push_back(chartUiText(L"#RANDOM 채보입니다. 원본은 여러 갈래 중 하나를 분석한 값입니다."));
    if (showPlayed) notes.push_back(chartUiText(L"플레이 결과 = 플레이한 배치의 점수 × 그 패턴의 정확도(PGREAT 100%, GREAT 80%, GOOD 50%). 치지 않은 노트는 0%입니다."));
    else if (!playedOn) notes.push_back(chartUiText(L"리플레이로 결과를 재현할 수 없어 이 플레이의 결과를 표시할 수 없습니다."));
    if (same) notes.push_back(chartUiText(L"이 플레이의 배치는 원본과 지표가 같습니다."));
    if (other && other->mode != mode) notes.push_back(chartUiText(L"비교하는 채보의 키 모드가 달라 기준값도 다릅니다. 공통인 축만 겹쳐 봅니다."));
    if (std::any_of(outlines.begin(), outlines.end(), [](const auto& s) { return std::any_of(s.values.begin(), s.values.end(), [](const auto& v) { return v && *v > radarLimit; }); }))
        notes.push_back(chartUiText(L"200을 넘는 값은 레이더 가장자리에 그리고 실제 수치를 적습니다."));
    for (const auto& note : notes) { playAnalysisText(dc, {left, y, right, y + ui(20)}, note, uiMuted()); y += ui(20); }
    playAnalysisText(dc, {left, y, right, y + ui(20)}, chartUiText(L"분석 엔진") + L" v" + std::to_wstring(engineVersion), uiMuted());
    return y + ui(32);
}

// True when the click was for the page.
bool clickPatternPage(POINT point) {
    auto& page = gPatternPage;
    if (!page.result.original) return false;
    if (PtInRect(&page.toggle, point)) { if (page.result.played) gShowPlayedPatterns = !gShowPlayedPatterns; return true; }
    if (PtInRect(&page.pin, point)) { page.pinned = PatternPage::Pinned{page.key, page.title, page.result.original}; return true; }
    if (PtInRect(&page.unpin, point)) { page.pinned.reset(); return true; }
    for (size_t i = 0; i < page.rows.size(); ++i)
        if (PtInRect(&page.rows[i], point) || PtInRect(&page.labels[i], point)) { page.selected = static_cast<bms::pattern::Metric>(i); return true; }
    return false;
}
