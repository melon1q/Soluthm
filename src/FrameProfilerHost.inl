// The frame profiler's window, its CSV files and the unattended recording for comparable runs
// (docs/FrameProfiler.md). The window is an owned popup that never takes the keyboard and moves without a modal
// loop, so the game keeps running behind it. It belongs to no skin. Its own drawing is timed as Wait::Profiler.
HWND gProfilerWindow{};

namespace profilerwindow {

using frameprof::recorder;
constexpr int designWidth = 940, designHeight = 660;
constexpr UINT_PTR refreshTimer = 1;
constexpr UINT refreshMilliseconds = 250;

enum Command { None, Close, Pause, Reset, Export, OpenFolder, Window10, Window20, Window30, FirstSwitch };
struct Hit { RECT rect{}; int command{}; };

// CSV names; the window's labels are in stageRows and countNames.
constexpr std::array<const char*, frameprof::count<frameprof::Stage>> stageNames{"other", "logic", "prepare", "skin", "text", "bga",
    "rmlui_update", "rmlui_render", "readback", "direct2d", "upload", "gdi_paint", "composition", "present"};
constexpr std::array<const char*, frameprof::count<frameprof::Wait>> waitNames{"limiter", "latency", "output", "idle", "profiler"};
constexpr std::array<const char*, frameprof::count<frameprof::Counter>> counterNames{"d2d_commands", "d3d_draws", "target_switches",
    "uploads", "upload_bytes", "textures", "readbacks", "flushes", "text_misses", "loop_turns", "no_output", "redrawn"};
constexpr std::array<const char*, frameprof::count<frameprof::GpuSpan>> spanNames{"upload", "draw", "upscale", "copy", "rmlui"};
constexpr std::array<const char*, frameprof::count<frameprof::Scene>> sceneNames{"none", "select", "loading", "play", "paused", "result"};
constexpr std::array<const char*, frameprof::count<frameprof::SkinFormat>> skinNames{"none", "soluthm", "beatoraja", "lr2"};
constexpr std::array<const char*, frameprof::count<frameprof::Feature>> featureNames{"animation", "rmlui", "direct2d", "text", "artwork", "bga"};

std::string withoutNames(std::uint8_t disabled) {
    std::string text;
    for (std::size_t i = 0; i < featureNames.size(); ++i)
        if (disabled & (1u << i)) { if (!text.empty()) text += '+'; text += featureNames[i]; }
    return text;
}

// ---- CSV ----
// Recording stands still while the worker reads the rows, so nothing is copied and the game never waits for the disk.
struct Exporter {
    enum class State { Idle, Running, Done, Failed };
    std::atomic<State> state{State::Idle};
    std::filesystem::path file;
    std::jthread worker;

    static void append(std::string& out, double value, int decimals) {
        if (std::isnan(value)) return; // not measured: an empty field, never 0
        char text[48]{};
        out.append(text, static_cast<std::size_t>(std::max(0, std::snprintf(text, sizeof(text), "%.*f", decimals, value))));
    }
    static bool writeRows(const std::filesystem::path& path) {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        std::string out = "time_s,scene,skin,output,transition,switched_off,target_fps,interval_ms,cpu_ms,gpu_ms,no_output_cpu_ms";
        for (const auto* name : spanNames) out += std::string(",gpu_") + name + "_ms";
        for (const auto* name : stageNames) out += std::string(",cpu_self_") + name + "_ms";
        for (const auto* name : stageNames) out += std::string(",cpu_inclusive_") + name + "_ms";
        for (const auto* name : waitNames) out += std::string(",wait_") + name + "_ms";
        for (const auto* name : counterNames) out += std::string(",n_") + name;
        out += '\n';
        const std::size_t rows = recorder.size();
        for (std::size_t i = 0; i < rows && stream; ++i) {
            const auto& row = recorder.row(i);
            const auto field = [&](double value, int decimals) { out += ','; append(out, value, decimals); };
            append(out, row.time, 6);
            out += ','; out += sceneNames[frameprof::slot(row.scene)];
            out += ','; out += skinNames[frameprof::slot(row.skin)];
            out += row.output == frameprof::Output::Gpu ? ",gpu," : ",gdi,";
            out += row.transition ? '1' : '0';
            out += ','; out += withoutNames(row.disabled);
            field(row.target, 0); field(row.interval, 4); field(row.totals.cpu, 4); field(row.gpu, 4); field(row.refused, 4);
            for (std::size_t s = 0; s < row.gpuSpans.size(); ++s) // without a result the main spans are unknown
                field(std::isnan(row.gpu) && s != frameprof::slot(frameprof::GpuSpan::RmlUi) ? frameprof::missing : row.gpuSpans[s], 4);
            for (const float value : row.totals.self) field(value, 4);
            for (const float value : row.totals.inclusive) field(value, 4);
            for (const float value : row.waits) field(value, 4);
            for (const auto value : row.totals.counters) out += ',' + std::to_string(value);
            out += '\n';
            if (out.size() > (1u << 20)) { stream.write(out.data(), static_cast<std::streamsize>(out.size())); out.clear(); }
        }
        stream.write(out.data(), static_cast<std::streamsize>(out.size()));
        return static_cast<bool>(stream.flush());
    }
    static bool writeSummary(const std::filesystem::path& path, double seconds) {
        std::vector<float> scratch;
        const auto summary = frameprof::summarize(recorder, seconds, scratch);
        std::string out = "metric,average,minimum,maximum,p50,p95,p99,samples\n";
        const auto line = [&](const std::string& name, const frameprof::Distribution& d) {
            out += name;
            for (const double value : {d.average, d.minimum, d.maximum, d.p50, d.p95, d.p99}) { out += ','; append(out, d.samples ? value : NAN, 4); }
            out += ',' + std::to_string(d.samples) + '\n';
        };
        const auto single = [&](const std::string& name, double value) { out += name + ','; append(out, value, 4); out += ",,,,,,\n"; };
        if (const auto size = recorder.size()) {
            const auto& newest = recorder.row(size - 1);
            out += std::string("scene_") + sceneNames[frameprof::slot(newest.scene)] + "_skin_" + skinNames[frameprof::slot(newest.skin)] + ",,,,,,,\n";
            if (newest.disabled) out += "switched_off_" + withoutNames(newest.disabled) + ",,,,,,,\n";
        }
        single("frames", static_cast<double>(summary.rows));
        single("fps", summary.fps); single("fps_low_1_percent", summary.lowFps); single("fps_target", summary.target);
        single("pacing_error_ms", summary.pacingError); single("long_intervals", static_cast<double>(summary.longIntervals));
        line("interval_ms", summary.interval); line("cpu_ms", summary.cpu); line("gpu_ms", summary.gpu);
        for (std::size_t i = 0; i < stageNames.size(); ++i) {
            single(std::string("cpu_self_") + stageNames[i] + "_ms", summary.stages[i].self);
            single(std::string("cpu_inclusive_") + stageNames[i] + "_ms", summary.stages[i].inclusive);
        }
        for (std::size_t i = 0; i < spanNames.size(); ++i) single(std::string("gpu_") + spanNames[i] + "_ms", summary.gpuSpans[i]);
        for (std::size_t i = 0; i < waitNames.size(); ++i) single(std::string("wait_") + waitNames[i] + "_ms", summary.waits[i]);
        for (std::size_t i = 0; i < counterNames.size(); ++i) single(std::string("n_") + counterNames[i], summary.counters[i]);
        single("no_output_cpu_ms", summary.refused);
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream.write(out.data(), static_cast<std::streamsize>(out.size()));
        return static_cast<bool>(stream.flush());
    }
    // `resume`: whether rows are written again once the files are done.
    void start(std::filesystem::path path, double seconds) {
        if (state == State::Running || !recorder.active) return;
        recorder.setCollecting(false);
        file = std::move(path);
        state = State::Running;
        if (worker.joinable()) worker.join();
        worker = std::jthread([this, seconds] {
            bool written = false;
            try {
                std::filesystem::create_directories(file.parent_path());
                auto summary = file;
                summary.replace_filename(file.stem().wstring() + L"-summary.csv");
                written = writeRows(file) && writeSummary(summary, seconds);
            } catch (...) {}
            state = written ? State::Done : State::Failed;
        });
    }
    void finish() { if (worker.joinable()) worker.join(); }
};
Exporter exporter;

std::filesystem::path outputFolder() { return soluthm::settingsPath().parent_path() / L"profiler"; }

// ---- Window ----
struct State {
    int dpiScale{96};       // 96 is the design size
    HDC dc{}, backdropDc{};
    HBITMAP bitmap{}, backdrop{};
    HGDIOBJ original{}, backdropOriginal{};
    HFONT text{}, strong{}, big{};
    HPEN grid{}, cpu{}, gpu{}, target{}, hover{};
    bool light{};
    std::vector<Hit> hits;
    int hovered{};
    POINT pointer{-1, -1};
    bool dragging{};
    POINT dragFrom{};
    int seconds{10};
    int refreshes{};
    bool paused{};          // asked for by the user, unlike the pause during an export
    std::vector<float> scratch;
    std::vector<POINT> points;
    frameprof::Summary summary;
    float lastTransition = frameprof::missing;
    std::wstring message;
};
State state;

int px(int design) { return MulDiv(design, state.dpiScale, 96); }
RECT area(int left, int top, int right, int bottom) { return {px(left), px(top), px(right), px(bottom)}; }

void label(const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT align = DT_LEFT) {
    SelectObject(state.dc, font);
    SetTextColor(state.dc, color);
    DrawTextW(state.dc, text.c_str(), static_cast<int>(text.size()), &rect, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}
std::wstring decimal(double value, int decimals = 2) {
    if (!std::isfinite(value)) return L"–";
    wchar_t text[48]{};
    swprintf_s(text, L"%.*f", decimals, value);
    return text;
}
std::wstring byteText(double bytes) {
    return bytes >= 1048576 ? decimal(bytes / 1048576, 2) + L" MB" : bytes >= 1024 ? decimal(bytes / 1024, 1) + L" KB" : decimal(bytes, 0) + L" B";
}

void releaseDrawing() {
    if (state.dc) {
        SelectObject(state.dc, GetStockObject(DEFAULT_GUI_FONT));
        SelectObject(state.dc, GetStockObject(BLACK_PEN));
        if (state.original) SelectObject(state.dc, state.original);
        DeleteDC(state.dc);
    }
    if (state.backdropDc) {
        if (state.backdropOriginal) SelectObject(state.backdropDc, state.backdropOriginal);
        DeleteDC(state.backdropDc);
    }
    for (HGDIOBJ object : std::initializer_list<HGDIOBJ>{state.bitmap, state.backdrop, state.text, state.strong, state.big, state.grid, state.cpu,
             state.gpu, state.target, state.hover}) if (object) DeleteObject(object);
    state.dc = state.backdropDc = nullptr;
    state.bitmap = state.backdrop = nullptr;
    state.original = state.backdropOriginal = nullptr;
    state.text = state.strong = state.big = nullptr;
    state.grid = state.cpu = state.gpu = state.target = state.hover = nullptr;
}
bool prepareDrawing(HWND window) {
    if (state.dc && state.light == gLightUi) return true;
    releaseDrawing();
    state.light = gLightUi;
    const HDC screen = GetDC(window);
    state.dc = CreateCompatibleDC(screen);
    state.backdropDc = CreateCompatibleDC(screen);
    state.bitmap = CreateCompatibleBitmap(screen, px(designWidth), px(designHeight));
    state.backdrop = CreateCompatibleBitmap(screen, px(designWidth), px(designHeight));
    ReleaseDC(window, screen);
    if (!state.dc || !state.backdropDc || !state.bitmap || !state.backdrop) { releaseDrawing(); return false; }
    state.original = SelectObject(state.dc, state.bitmap);
    state.backdropOriginal = SelectObject(state.backdropDc, state.backdrop);
    SetBkMode(state.dc, TRANSPARENT);
    const auto font = [](int size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    };
    state.text = font(12, FW_NORMAL); state.strong = font(12, FW_SEMIBOLD); state.big = font(19, FW_SEMIBOLD);
    // The two series colors are told apart by color blind readers on both backgrounds.
    state.cpu = CreatePen(PS_SOLID, std::max(1, px(2) * 3 / 4), gLightUi ? RGB(42, 120, 214) : RGB(57, 135, 229));
    state.gpu = CreatePen(PS_SOLID, std::max(1, px(2) * 3 / 4), gLightUi ? RGB(235, 104, 52) : RGB(217, 89, 38));
    state.grid = CreatePen(PS_SOLID, 1, gLightUi ? RGB(225, 227, 230) : RGB(52, 52, 52));
    state.target = CreatePen(PS_DASH, 1, uiMuted());
    state.hover = CreatePen(PS_SOLID, 1, uiMuted());
    return true;
}

const wchar_t* sceneLabel(frameprof::Scene scene) {
    using frameprof::Scene;
    switch (scene) {
    case Scene::Select: return L"선곡";
    case Scene::Loading: return L"로딩";
    case Scene::Play: return L"플레이";
    case Scene::Paused: return L"일시정지";
    case Scene::Result: return L"결과";
    default: return L"시작 화면";
    }
}

void refreshStatistics() {
    state.summary = frameprof::summarize(recorder, state.seconds, state.scratch);
    state.lastTransition = frameprof::missing;
    const std::size_t size = recorder.size();
    for (std::size_t i = size; i-- > 0;) {
        const auto& row = recorder.row(i);
        if (row.time < recorder.row(size - 1).time - 60) break;
        if (row.transition && !std::isnan(row.interval)) { state.lastTransition = row.interval; break; }
    }
}

struct Series { HPEN pen; float (*value)(const frameprof::Row&); };

// One time graph with one axis. A pixel column that covers several frames shows their whole range, so a single
// long frame is never averaged away; a stretch without samples is a gap.
void drawGraph(RECT bounds, const std::wstring& title, std::span<const Series> series, double top, double guide, bool showFps) {
    const HDC dc = state.dc;
    fillRect(dc, bounds, uiBackground());
    const RECT plot{bounds.left + px(46), bounds.top + px(22), bounds.right, bounds.bottom - px(4)};
    const int width = plot.right - plot.left, height = plot.bottom - plot.top;
    const std::size_t size = recorder.size();
    const double newest = size ? recorder.row(size - 1).time : 0;
    const double end = recorder.collecting ? recorder.now() : newest, begin = end - state.seconds;
    const auto toY = [&](double value) { return static_cast<int>(plot.bottom - std::clamp(value / top, 0.0, 1.0) * height); };

    SelectObject(dc, state.grid);
    for (int line = 0; line <= 2; ++line) {
        const double value = top * line / 2;
        const int y = std::min(toY(value), static_cast<int>(plot.bottom) - 1);
        MoveToEx(dc, plot.left, y, nullptr); LineTo(dc, plot.right, y);
        const int middle = std::clamp(y, static_cast<int>(plot.top) + px(7), static_cast<int>(plot.bottom) - px(7));
        label(decimal(value, top < 10 ? 1 : 0), {bounds.left, middle - px(8), plot.left - px(6), middle + px(8)}, state.text, uiMuted(), DT_RIGHT);
    }
    if (guide > 0 && guide < top) {
        SelectObject(dc, state.target);
        MoveToEx(dc, plot.left, toY(guide), nullptr); LineTo(dc, plot.right, toY(guide));
    }

    std::size_t first = size;
    while (first > 0 && recorder.row(first - 1).time >= begin) --first;
    IntersectClipRect(dc, plot.left, plot.top, plot.right, plot.bottom);
    for (const auto& one : series) {
        SelectObject(dc, one.pen);
        int column = -1;
        float low = 0, high = 0, last = 0;
        const auto flush = [&] {
            if (column < 0) return;
            const int x = plot.left + column;
            state.points.push_back({x, toY(low)}); state.points.push_back({x, toY(high)}); state.points.push_back({x, toY(last)});
        };
        const auto stroke = [&] {
            flush(); column = -1;
            if (state.points.size() > 1) Polyline(dc, state.points.data(), static_cast<int>(state.points.size()));
            state.points.clear();
        };
        for (std::size_t i = first; i < size; ++i) {
            const auto& row = recorder.row(i);
            const float value = one.value(row);
            if (std::isnan(row.interval)) stroke(); // drawn after a rest
            if (std::isnan(value)) continue;
            const int at = std::clamp(static_cast<int>((row.time - begin) / state.seconds * width), 0, width - 1);
            if (at != column) { flush(); column = at; low = high = value; }
            low = std::min(low, value); high = std::max(high, value); last = value;
        }
        stroke();
    }
    std::wstring caption = title;
    if (first < size && PtInRect(&plot, state.pointer)) {
        const double at = begin + static_cast<double>(state.pointer.x - plot.left) / width * state.seconds;
        std::size_t from = first, to = size; // the first row at or after the pointer
        while (from < to) { const auto middle = (from + to) / 2; if (recorder.row(middle).time < at) from = middle + 1; else to = middle; }
        const auto& row = recorder.row(std::min(from, size - 1));
        SelectObject(dc, state.hover);
        MoveToEx(dc, state.pointer.x, plot.top, nullptr); LineTo(dc, state.pointer.x, plot.bottom);
        caption = decimal(row.time - end, 2) + L" s   ";
        if (showFps) caption += decimal(row.interval) + L" ms" + (row.interval > 0 ? L" (" + decimal(1000.0 / row.interval, 0) + L" FPS)" : L"");
        else caption += L"CPU " + decimal(row.totals.cpu) + L" ms   GPU " + decimal(row.gpu) + L" ms";
    }
    SelectClipRgn(dc, nullptr);
    label(caption, {plot.left, bounds.top, plot.right - (series.size() > 1 ? px(110) : 0), bounds.top + px(20)}, state.strong, uiForeground());
    if (series.size() > 1) {
        const std::array names{L"CPU", L"GPU"};
        int x = plot.right - px(104);
        for (std::size_t i = 0; i < series.size() && i < names.size(); ++i, x += px(54)) {
            SelectObject(dc, series[i].pen);
            MoveToEx(dc, x, bounds.top + px(10), nullptr); LineTo(dc, x + px(14), bounds.top + px(10));
            label(names[i], {x + px(18), bounds.top, x + px(54), bounds.top + px(20)}, state.text, uiForeground());
        }
    }
}
double axisTop(double wanted) {
    for (const double top : {0.5, 1., 2., 4., 6., 10., 16., 20., 30., 40., 60., 100., 200., 500., 1000.}) if (wanted <= top) return top;
    return 2000;
}
void drawGraphs() {
    const auto& s = state.summary;
    const double period = s.target > 0 ? 1000 / s.target : 0;
    const Series work[]{{state.cpu, [](const frameprof::Row& row) { return row.totals.cpu; }}, {state.gpu, [](const frameprof::Row& row) { return row.gpu; }}};
    drawGraph(area(16, 248, 456, 392), chartUiText(L"프레임 시간 (ms)"), work, axisTop(std::max(s.cpu.p99, s.gpu.p99) * 1.3), 0, false);
    const Series gaps[]{{state.cpu, [](const frameprof::Row& row) { return row.interval; }}};
    std::wstring title = chartUiText(L"프레임 간격 (ms)");
    if (period > 0) title += L"  · " + chartUiText(L"점선은 목표") + L" " + decimal(period) + L" ms (" + decimal(s.target, 0) + L" FPS)";
    drawGraph(area(16, 400, 456, 556), title, gaps, axisTop(std::max(s.interval.p99 * 1.3, period * 1.6)), period, true);
}

void button(int command, RECT rect, const std::wstring& text, bool chosen = false, bool enabled = true) {
    const bool hot = enabled && state.hovered == command;
    fillRect(state.dc, rect, chosen || hot ? uiBorder() : uiBackground());
    frameRect(state.dc, rect, uiBorder());
    label(text, rect, state.text, enabled ? uiForeground() : uiMuted(), DT_CENTER);
    if (enabled) state.hits.push_back({rect, command});
}

// The window is drawn in parts, a quarter at each refresh, so that no single frame of the game pays for all of it.
// What never changes by itself (Korean labels are the slow part of GDI text) is kept in `backdrop`; a refresh copies
// a part back and writes only its numbers.
struct Cells {
    int left, name, cell; // design pixels: where a line starts, its name's width and the width of one value
};
constexpr Cells spreadCells{16, 110, 55}, stageCells{476, 168, 70};
constexpr int tileTop = 42, spreadTop = 150, stageTop = 42, stageStep = 17, countTop = 361, countStep = 17;

void values(const Cells& cells, int top, std::initializer_list<std::wstring> texts, COLORREF color) {
    int x = cells.left + cells.name;
    for (const auto& text : texts) {
        if (!text.empty()) label(text, area(x, top, x + cells.cell, top + 18), state.text, color, DT_RIGHT);
        x += cells.cell;
    }
}
void name(const Cells& cells, int top, const std::wstring& text, bool head = false) {
    label(text, area(cells.left, top, cells.left + cells.name, top + 18), head ? state.strong : state.text, uiForeground());
}

struct StageRow { const wchar_t* name; frameprof::Stage stage; };
constexpr StageRow stageRows[]{
    {L"스킨 렌더링", frameprof::Stage::Skin}, {L"텍스트", frameprof::Stage::Text}, {L"BGA", frameprof::Stage::Bga},
    {L"Direct2D 그리기", frameprof::Stage::Direct2D}, {L"RmlUi 업데이트", frameprof::Stage::RmlUpdate},
    {L"RmlUi 렌더링", frameprof::Stage::RmlRender}, {L"GPU 결과 읽기", frameprof::Stage::Readback},
    {L"텍스처 업로드", frameprof::Stage::Upload}, {L"최종 합성", frameprof::Stage::Composition}, {L"Present", frameprof::Stage::Present},
    {L"화면 데이터 준비", frameprof::Stage::Prepare}, {L"게임 로직·입력", frameprof::Stage::Logic},
    {L"GDI 화면 구성", frameprof::Stage::GdiPaint}, {L"기타", frameprof::Stage::Other}};
constexpr int stageTotal = stageTop + 20 + static_cast<int>(std::size(stageRows)) * stageStep + 3;
constexpr const wchar_t* tileNames[]{L"실제 FPS", L"목표 FPS", L"1% Low FPS", L"간격 편차 (ms)",
    L"Present CPU (ms)", L"제한 대기 (ms)", L"긴 프레임 수", L"GPU 점유 (측정)"};
constexpr const wchar_t* countNames[]{L"출력 대기 (ms)", L"지연 제어 대기 (ms)", L"유휴 (ms)", L"프로파일러 창 (ms)",
    L"출력 없이 끝난 CPU (ms)", L"측정 밖 (ms)", L"그리기 명령 (D2D)", L"그리기 호출 (D3D11)", L"렌더 타깃 전환", L"강제 Flush",
    L"텍스처 업로드 횟수", L"텍스처 업로드 양", L"텍스처 생성", L"GPU 결과 읽기 횟수", L"글자 캐시 미스", L"루프 회전",
    L"출력 없이 끝난 갱신", L"다시 그린 화면"};

void drawBackdrop() {
    using frameprof::Feature;
    const HDC dc = state.dc;
    const RECT all{0, 0, px(designWidth), px(designHeight)};
    fillRect(dc, all, uiBackground());
    frameRect(dc, all, uiBorder());
    state.hits.clear();
    label(chartUiText(L"성능 프로파일러"), area(16, 8, 200, 36), state.strong, uiForeground());
    button(Close, area(900, 8, 928, 34), L"✕");
    for (int i = 0; i < 8; ++i) {
        const int left = 16 + i % 4 * 111, top = tileTop + i / 4 * 50;
        label(chartUiText(tileNames[i]), area(left, top, left + 109, top + 18), state.text, uiMuted());
    }
    name(spreadCells, spreadTop, chartUiText(L"최근 구간") + L" (ms)", true);
    values(spreadCells, spreadTop, {chartUiText(L"평균"), chartUiText(L"최소"), chartUiText(L"최대"), L"P50", L"P95", L"P99"}, uiMuted());
    name(spreadCells, spreadTop + 20, chartUiText(L"프레임 간격"));
    name(spreadCells, spreadTop + 40, chartUiText(L"CPU 프레임"));
    name(spreadCells, spreadTop + 60, chartUiText(L"GPU 프레임"));

    name(stageCells, stageTop, chartUiText(L"단계별 시간") + L" (ms)", true);
    values(stageCells, stageTop, {L"CPU " + chartUiText(L"평균"), L"CPU " + chartUiText(L"최대"), L"CPU " + chartUiText(L"포함"),
        L"GPU " + chartUiText(L"평균")}, uiMuted());
    for (int i = 0; i < static_cast<int>(std::size(stageRows)); ++i) name(stageCells, stageTop + 20 + i * stageStep, chartUiText(stageRows[i].name));
    fillRect(dc, area(476, stageTotal - 2, 924, stageTotal - 1), uiBorder());
    name(stageCells, stageTotal, chartUiText(L"합계"));
    label(chartUiText(L"평균 열만 더할 수 있습니다. 포함 시간은 안쪽 단계와 겹칩니다."), area(476, stageTotal + 19, 924, stageTotal + 36), state.text, uiMuted());
    label(chartUiText(L"↓ 분리 불가: Direct2D가 묶어 보내므로 렌더링 끄기로 비교하세요."), area(476, stageTotal + 36, 924, stageTotal + 53), state.text, uiMuted());
    label(chartUiText(L"대기와 횟수 (프레임당 평균)"), area(476, countTop, 924, countTop + 18), state.strong, uiForeground());
    for (int i = 0; i < static_cast<int>(std::size(countNames)); ++i) {
        const int left = i % 2 ? 708 : 476, line = countTop + 19 + i / 2 * countStep;
        label(chartUiText(countNames[i]), area(left, line, left + 150, line + countStep), state.text, uiMuted());
    }

    label(chartUiText(L"렌더링 끄기 (임시)"), area(16, 588, 150, 610), state.strong, uiForeground());
    const std::array switches{L"스킨 애니메이션", L"RmlUi", L"Direct2D", L"텍스트", L"배너·스테이지 파일", L"BGA"};
    constexpr std::array lefts{150, 284, 370, 466, 552, 716, 800};
    for (std::size_t i = 0; i < switches.size(); ++i) {
        const int command = FirstSwitch + static_cast<int>(i);
        const RECT row = area(lefts[i], 588, lefts[i + 1] - 6, 610), box = area(lefts[i], 592, lefts[i] + 14, 606);
        frameRect(dc, box, state.hovered == command ? uiForeground() : uiMuted());
        if (recorder.off(static_cast<Feature>(i))) label(L"✕", box, state.strong, uiForeground(), DT_CENTER);
        label(chartUiText(switches[i]), area(lefts[i] + 20, 588, lefts[i + 1] - 6, 610), state.text, uiForeground());
        state.hits.push_back({row, command});
    }
    const bool exporting = exporter.state == Exporter::State::Running;
    button(Pause, area(16, 620, 100, 646), chartUiText(state.paused ? L"계속" : L"일시정지"), state.paused, !exporting);
    button(Reset, area(106, 620, 190, 646), chartUiText(L"초기화"), false, !exporting);
    button(Export, area(196, 620, 290, 646), chartUiText(L"CSV 저장"), false, !exporting);
    button(OpenFolder, area(296, 620, 390, 646), chartUiText(L"폴더 열기"));
    for (int i = 0; i < 3; ++i) {
        const int seconds = (i + 1) * 10;
        button(Window10 + i, area(400 + i * 56, 620, 450 + i * 56, 646), std::to_wstring(seconds) + chartUiText(L"초"), state.seconds == seconds);
    }
    std::wstring message = state.message;
    if (message.empty() && recorder.disabled()) message = chartUiText(L"렌더링이 일부 꺼져 있습니다. 창을 닫으면 되돌아갑니다.");
    label(message, area(576, 620, 924, 646), state.text, uiMuted());

    SelectObject(state.backdropDc, state.backdrop);
    BitBlt(state.backdropDc, 0, 0, px(designWidth), px(designHeight), dc, 0, 0, SRCCOPY);
}
void clearPart(RECT part) {
    BitBlt(state.dc, part.left, part.top, part.right - part.left, part.bottom - part.top, state.backdropDc, part.left, part.top, SRCCOPY);
}

void drawOverview() {
    using namespace frameprof;
    const auto& s = state.summary;
    clearPart(area(200, 8, 896, 36));
    std::wstring where = chartUiText(L"측정된 프레임이 없습니다.");
    if (const std::size_t size = recorder.size()) {
        const auto& row = recorder.row(size - 1);
        const std::array skins{L"–", L"Soluthm", L"beatoraja", L"LR2"};
        where = chartUiText(sceneLabel(row.scene)) + L" · " + skins[slot(row.skin)] + L" · " + (row.output == Output::Gpu ? L"GPU" : L"GDI");
        if (!std::isnan(state.lastTransition)) where += L" · " + chartUiText(L"마지막 화면 전환") + L" " + decimal(state.lastTransition, 0) + L" ms";
    }
    if (!recorder.collecting) where += L" · " + chartUiText(L"측정 일시정지");
    label(where, area(200, 8, 890, 36), state.text, uiMuted());

    const double period = s.interval.average;
    const auto known = [&](double value, int decimals) { return s.interval.samples ? decimal(value, decimals) : std::wstring(L"–"); };
    const std::array<std::wstring, 8> tiles{known(s.fps, 1), s.target > 0 ? decimal(s.target, 0) : L"–", known(s.lowFps, 1), known(s.pacingError, 2),
        decimal(s.stages[slot(Stage::Present)].self), decimal(s.waits[slot(Wait::Limiter)]), decimal(static_cast<double>(s.longIntervals), 0),
        s.gpu.samples && period > 0 ? decimal((s.gpu.average + s.gpuSpans[slot(GpuSpan::RmlUi)]) / period * 100, 1) + L"%" : L"–"};
    for (int i = 0; i < 8; ++i) {
        const int left = 16 + i % 4 * 111, top = tileTop + 17 + i / 4 * 50;
        clearPart(area(left, top, left + 109, top + 27));
        label(tiles[static_cast<std::size_t>(i)], area(left, top, left + 109, top + 27), state.big, uiForeground());
    }
    clearPart(area(126, spreadTop + 20, 460, spreadTop + 80));
    int top = spreadTop + 20;
    for (const auto* d : {&s.interval, &s.cpu, &s.gpu}) {
        const auto value = [&](double v) { return d->samples ? decimal(v) : std::wstring(L"–"); };
        values(spreadCells, top, {value(d->average), value(d->minimum), value(d->maximum), value(d->p50), value(d->p95), value(d->p99)}, uiForeground());
        top += 20;
    }
}
// Direct2D batches skin, text and BGA into one stream, so the GPU time of each cannot be told apart.
void drawStages() {
    using namespace frameprof;
    const auto& s = state.summary;
    clearPart(area(644, stageTop + 20, 926, stageTotal - 3));
    clearPart(area(644, stageTotal, 926, stageTotal + 18));
    const auto timed = [&](double value) { return s.gpu.samples ? decimal(value) : std::wstring(L"–"); };
    const auto span = [&](GpuSpan which) { return s.gpuSpans[slot(which)]; };
    for (int i = 0; i < static_cast<int>(std::size(stageRows)); ++i) {
        const auto& stage = s.stages[slot(stageRows[i].stage)];
        std::wstring gpu;
        switch (stageRows[i].stage) {
        case Stage::Skin: case Stage::Text: case Stage::Bga: gpu = L"↓"; break;
        case Stage::Direct2D: gpu = timed(span(GpuSpan::Draw)); break;
        case Stage::Upload: gpu = timed(span(GpuSpan::Upload)); break;
        case Stage::Composition: gpu = timed(span(GpuSpan::Upscale) + span(GpuSpan::Copy)); break;
        case Stage::RmlRender: gpu = decimal(span(GpuSpan::RmlUi)); break;
        default: break;
        }
        values(stageCells, stageTop + 20 + i * stageStep, {decimal(stage.self), decimal(stage.maximum), decimal(stage.inclusive), gpu}, uiForeground());
    }
    values(stageCells, stageTotal, {decimal(s.cpu.average), decimal(s.cpu.maximum), L"", timed(s.gpu.average)}, uiForeground());
}
void drawCounts() {
    using namespace frameprof;
    const auto& s = state.summary;
    double waits = 0;
    for (const double wait : s.waits) waits += wait;
    const double uncovered = s.interval.samples ? std::max(0.0, s.interval.average - s.cpu.average - s.refused - waits) : missing;
    const auto wait = [&](Wait which) { return decimal(s.waits[slot(which)]); };
    const auto each = [&](Counter which, int decimals = 1) { return decimal(s.counters[slot(which)], decimals); };
    const std::array<std::wstring, std::size(countNames)> texts{wait(Wait::Output), wait(Wait::Latency), wait(Wait::Idle), wait(Wait::Profiler),
        decimal(s.refused), decimal(uncovered), each(Counter::DrawCommands, 0), each(Counter::D3DDraws), each(Counter::TargetSwitches),
        each(Counter::Flushes), each(Counter::Uploads), byteText(s.counters[slot(Counter::UploadBytes)]), each(Counter::Textures, 2),
        each(Counter::Readbacks, 2), each(Counter::TextMisses, 2), each(Counter::LoopTurns), each(Counter::Refused), each(Counter::Redrawn, 2)};
    for (int column = 0; column < 2; ++column)
        clearPart(area(column ? 858 : 626, countTop + 19, column ? 926 : 694, countTop + 19 + static_cast<int>(texts.size() / 2) * countStep));
    for (int i = 0; i < static_cast<int>(texts.size()); ++i) {
        const int left = i % 2 ? 858 : 626, line = countTop + 19 + i / 2 * countStep;
        label(texts[static_cast<std::size_t>(i)], area(left, line, left + 66, line + countStep), state.text, uiForeground(), DT_RIGHT);
    }
}

void redrawAll(HWND window) {
    if (!prepareDrawing(window)) return;
    drawBackdrop(); drawOverview(); drawStages(); drawCounts(); drawGraphs();
    GdiFlush();
    InvalidateRect(window, nullptr, FALSE);
}
// One refresh: the graphs and a part of the numbers.
void refresh(HWND window) {
    if (!state.dc || state.light != gLightUi) { refreshStatistics(); redrawAll(window); return; }
    switch (state.refreshes++ % 4) {
    case 0: refreshStatistics(); break;
    case 1: drawOverview(); break;
    case 2: drawStages(); break;
    default: drawCounts(); break;
    }
    drawGraphs();
    GdiFlush();
    InvalidateRect(window, nullptr, FALSE);
}

// Repaint the game: a switch must show on a screen that is otherwise still.
void repaintGame() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gSkinApplication.redrawOverlays();
#endif
    RedrawWindow(gWindow, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void run(HWND window, int command) {
    switch (command) {
    case Close: DestroyWindow(window); return;
    case Pause:
        state.paused = !state.paused;
        recorder.setCollecting(!state.paused);
        break;
    case Reset:
        recorder.clear();
        state.message.clear();
        break;
    case Export: {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t name[64]{};
        swprintf_s(name, L"soluthm-profile-%04u%02u%02u-%02u%02u%02u.csv", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
        exporter.start(outputFolder() / name, state.seconds);
        state.message = chartUiText(L"CSV를 저장하고 있습니다...");
        break;
    }
    case OpenFolder: {
        std::error_code error;
        std::filesystem::create_directories(outputFolder(), error);
        ShellExecuteW(gWindow, L"open", outputFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    case Window10: case Window20: case Window30: state.seconds = (command - Window10 + 1) * 10; break;
    default:
        if (command >= FirstSwitch && command < FirstSwitch + static_cast<int>(featureNames.size())) {
            const auto feature = static_cast<frameprof::Feature>(command - FirstSwitch);
            recorder.setOff(feature, !recorder.off(feature));
            repaintGame();
        }
    }
    refreshStatistics();
    redrawAll(window);
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    FRAME_WAIT(Profiler);
    const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (exporter.state == Exporter::State::Done || exporter.state == Exporter::State::Failed) {
            state.message = exporter.state == Exporter::State::Done
                ? exporter.file.filename().wstring() : chartUiText(L"CSV를 저장하지 못했습니다.");
            exporter.state = Exporter::State::Idle;
            recorder.setCollecting(!state.paused);
            redrawAll(window);
            return 0;
        }
        refresh(window);
        return 0;
    case WM_LBUTTONDOWN:
        for (const auto& hit : state.hits) if (PtInRect(&hit.rect, point)) return 0; // acts on release
        state.dragging = true;
        GetCursorPos(&state.dragFrom);
        SetCapture(window);
        return 0;
    case WM_LBUTTONUP:
        if (state.dragging) { ReleaseCapture(); return 0; }
        for (const auto& hit : state.hits) if (PtInRect(&hit.rect, point)) { run(window, hit.command); break; }
        return 0;
    case WM_CAPTURECHANGED: state.dragging = false; return 0;
    case WM_MOUSEMOVE: {
        if (state.dragging) {
            POINT now{};
            GetCursorPos(&now);
            RECT bounds{};
            GetWindowRect(window, &bounds);
            SetWindowPos(window, nullptr, bounds.left + now.x - state.dragFrom.x, bounds.top + now.y - state.dragFrom.y, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            state.dragFrom = now;
            return 0;
        }
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        int hovered = None;
        for (const auto& hit : state.hits) if (PtInRect(&hit.rect, point)) hovered = hit.command;
        state.pointer = point; // the graphs follow at their own rate
        if (hovered != state.hovered) { state.hovered = hovered; redrawAll(window); }
        return 0;
    }
    case WM_MOUSELEAVE:
        state.pointer = {-1, -1};
        if (state.hovered) { state.hovered = None; redrawAll(window); }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        if (state.dc) BitBlt(dc, 0, 0, px(designWidth), px(designHeight), state.dc, 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, refreshTimer);
        gProfilerWindow = nullptr;
        releaseDrawing();
        {
            const bool changed = recorder.disabled() != 0;
            exporter.finish(); // it still reads the rows
            exporter.state = Exporter::State::Idle;
            recorder.stop();
            state = {};
            if (changed) repaintGame();
        }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void open() {
    if (gProfilerWindow || !gWindow) return;
    if (!recorder.active && !recorder.start()) { setStatus(chartUiText(L"프로파일러 메모리를 확보하지 못했습니다.")); return; }
    WNDCLASSW type{};
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = L"SoluthmFrameProfiler";
    RegisterClassW(&type); // fails harmlessly once registered

    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    state = {};
    state.dpiScale = std::max(48, std::min({static_cast<int>(GetDpiForWindow(gWindow)),
        MulDiv(96, work.right - work.left, designWidth), MulDiv(96, work.bottom - work.top, designHeight)}));
    RECT owner{};
    GetWindowRect(gWindow, &owner);
    const int width = px(designWidth), height = px(designHeight);
    const int x = std::clamp(static_cast<int>(owner.right) - width - px(16), static_cast<int>(work.left), std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width));
    const int y = std::clamp(static_cast<int>(owner.top) + px(48), static_cast<int>(work.top), std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - height));
    gProfilerWindow = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, L"Soluthm Frame Profiler", WS_POPUP,
        x, y, width, height, gWindow, nullptr, type.hInstance, nullptr);
    if (!gProfilerWindow) { recorder.stop(); return; }
    refreshStatistics();
    redrawAll(gProfilerWindow);
    ShowWindow(gProfilerWindow, SW_SHOWNOACTIVATE);
    SetTimer(gProfilerWindow, refreshTimer, refreshMilliseconds, nullptr);
}

// ---- Unattended recording ----
// SOLUTHM_PROFILER_CSV=<file> records from SOLUTHM_PROFILER_DELAY seconds after start (5) for
// SOLUTHM_PROFILER_SECONDS (10) and writes the file. SOLUTHM_PROFILER_OFF names switches to turn off, joined by
// commas; SOLUTHM_PROFILER_WINDOW=1 also opens the window. Nothing is saved to the settings.
std::filesystem::path automaticFile;
double automaticSeconds = 10;

std::wstring environmentText(const wchar_t* name) {
    std::wstring value(32768, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
    return value;
}
void CALLBACK automaticStep(HWND window, UINT, UINT_PTR id, DWORD) {
    KillTimer(window, id);
    if (exporter.state != Exporter::State::Idle) {
        if (exporter.state == Exporter::State::Running) { SetTimer(window, id, 100, automaticStep); return; }
        exporter.finish();
        exporter.state = Exporter::State::Idle;
        if (gProfilerWindow) recorder.setCollecting(true); else recorder.stop();
        automaticFile.clear();
        return;
    }
    if (automaticFile.empty() || !recorder.active) return;
    if (automaticSeconds > 0) {
        recorder.clear();
        SetTimer(window, id, static_cast<UINT>(automaticSeconds * 1000), automaticStep);
        automaticSeconds = -automaticSeconds; // recorded next time
        return;
    }
    exporter.start(automaticFile, -automaticSeconds);
    SetTimer(window, id, 100, automaticStep);
}
void startAutomatic() {
    automaticFile = environmentText(L"SOLUTHM_PROFILER_CSV");
    if (automaticFile.empty() || !automaticFile.is_absolute()) { automaticFile.clear(); return; }
    automaticSeconds = static_cast<double>(std::clamp<long long>(environmentInteger(L"SOLUTHM_PROFILER_SECONDS", 10), 1, 300));
    if (environmentInteger(L"SOLUTHM_PROFILER_WINDOW", 0) == 1) open();
    if (!recorder.active && !recorder.start()) return;
    const auto wanted = environmentText(L"SOLUTHM_PROFILER_OFF");
    for (std::size_t i = 0; i < featureNames.size(); ++i) {
        const std::string_view name = featureNames[i];
        if ((L"," + wanted + L",").find(L"," + std::wstring(name.begin(), name.end()) + L",") != std::wstring::npos)
            recorder.setOff(static_cast<frameprof::Feature>(i), true);
    }
    const auto delay = std::clamp<long long>(environmentInteger(L"SOLUTHM_PROFILER_DELAY", 5), 0, 600);
    SetTimer(gWindow, ID_PROFILER_AUTOMATIC, static_cast<UINT>(delay * 1000), automaticStep);
}

} // namespace profilerwindow

void toggleFrameProfiler() {
    if (gProfilerWindow) DestroyWindow(gProfilerWindow);
    else profilerwindow::open();
}
// The game window is going away.
void closeFrameProfiler() {
    if (gProfilerWindow) DestroyWindow(gProfilerWindow);
    profilerwindow::exporter.finish();
    frameprof::recorder.stop();
}

bool selectSceneAnimating(); // PlayerLoop.inl

// Tells the recorder which screen the coming frame belongs to.
void noteProfiledScreen() {
    if (!frameprof::on()) return;
    using frameprof::Scene;
    using frameprof::SkinFormat;
    Scene scene = Scene::Select;
    SkinFormat skin = SkinFormat::Soluthm;
    double target = 0;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gSkinApplication.isBeatoraja()) skin = SkinFormat::Beatoraja;
#endif
    if (gPlaying) {
        scene = gPaused ? Scene::Paused : Scene::Play;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2PlayScene && !gLr2GpuFailed) skin = SkinFormat::Lr2;
#endif
        static HMONITOR monitor{};
        static int monitorHz{};
        if (gTargetFps == vsyncFps)
            if (const HMONITOR current = MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST); current != monitor) {
                monitor = current;
                monitorHz = monitorRefreshHz();
            }
        target = gPaused || gTargetFps == uncappedFps ? 0 : gTargetFps == vsyncFps ? monitorHz : gTargetFps > 0 ? gTargetFps : unlimitedFpsLimit;
    } else if (gShowingResult) {
        scene = Scene::Result;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2ResultScene) skin = SkinFormat::Lr2;
        else if (beatorajaResultSkinActive()) skin = SkinFormat::Beatoraja;
        if (gLr2ResultScene) target = gTransitionFrameClock.fps();
#endif
    } else if (gLoading && gLoadResult.playback) {
        scene = Scene::Loading;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2DecideScene || gLr2PlayScene) skin = SkinFormat::Lr2;
#endif
        target = gTransitionFrameClock.fps();
    } else if (gStartupSplash) {
        scene = Scene::None;
        skin = SkinFormat::None;
    } else {
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2SelectActive) skin = gLr2SelectScene ? SkinFormat::Lr2 : SkinFormat::Beatoraja;
#endif
        // Without the clock, the skin timer or an input draws this screen, and no rate is aimed at.
        if (songListMoving() || selectSceneAnimating()) target = gSelectFrameClock.fps();
    }
    frameprof::recorder.setContext(scene, skin, target);
}
