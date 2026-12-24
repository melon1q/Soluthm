#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

// The in-game frame profiler (docs/FrameProfiler.md). Always compiled in; while it is off every probe costs one
// relaxed bool load. Only the UI thread records, so workers that run instrumented code are ignored.
//
// One row is one accepted submission (Present returned S_OK, or a GDI BitBlt). Times are CPU milliseconds of the
// UI thread unless the name says GPU. A stage's self time leaves out the stages nested in it, so the self times
// of a row add up to its CPU time; inclusive times overlap and must not be added.
namespace frameprof {

enum class Stage : std::uint8_t {
    Other, Logic, Prepare, Skin, Text, Bga, RmlUpdate, RmlRender, Readback, Direct2D, Upload, GdiPaint, Composition, Present, Count
};
// Time the UI thread was not working on a frame. Profiler is the cost of the profiler's own window.
enum class Wait : std::uint8_t { Limiter, Latency, Output, Idle, Profiler, Count };
enum class Counter : std::uint8_t {
    DrawCommands,   // Direct2D drawing commands issued (Direct2D may batch them into fewer D3D11 draws)
    D3DDraws,       // draws this program issues to D3D11 itself (Hybrid upscale)
    TargetSwitches, // render target changes this program asks for
    Uploads, UploadBytes, Textures, Readbacks, Flushes, TextMisses,
    LoopTurns,      // player loop turns since the previous row
    Refused,        // attempts that ended without output: the queue was full, or nothing was to be drawn
    Redrawn,        // finished pictures Present turned down and a newer one replaced
    Count
};
enum class GpuSpan : std::uint8_t { Upload, Draw, Upscale, Copy, RmlUi, Count };
enum class Scene : std::uint8_t { None, Select, Loading, Play, Paused, Result, Count };
enum class SkinFormat : std::uint8_t { None, Soluthm, Beatoraja, Lr2, Count };
enum class Output : std::uint8_t { Gpu, Gdi };
// What the diagnostic switches can leave out. Memory only; stop() turns them all back on.
enum class Feature : std::uint8_t { Animation, RmlUi, Direct2D, Text, Artwork, Bga, Count };
enum class Content : std::uint8_t { Sprite, Text, Artwork, Bga };

template<class E> constexpr std::size_t count = static_cast<std::size_t>(E::Count);
template<class E> constexpr std::size_t slot(E value) { return static_cast<std::size_t>(value); }

inline constexpr float missing = std::numeric_limits<float>::quiet_NaN();

struct Totals {
    float cpu{};
    std::array<float, count<Stage>> self{}, inclusive{};
    std::array<std::uint32_t, count<Counter>> counters{};
    void add(const Totals& other) {
        cpu += other.cpu;
        for (std::size_t i = 0; i < self.size(); ++i) { self[i] += other.self[i]; inclusive[i] += other.inclusive[i]; }
        for (std::size_t i = 0; i < counters.size(); ++i) counters[i] += other.counters[i];
    }
};

struct Row {
    std::uint64_t serial{};     // the drawing that was submitted; GPU results come back under it
    double time{};              // seconds since collection started
    float interval = missing;   // ms since the previous row; missing when nothing was due to move before it
    float refused{};            // CPU ms of attempts that gave no output since the previous row
    float target{};             // the frame rate limit in effect, 0 when there is none
    float gpu = missing;        // the whole GPU bracket of the drawing
    std::array<float, count<GpuSpan>> gpuSpans{};
    std::array<float, count<Wait>> waits{};
    Totals totals;
    Scene scene{};
    SkinFormat skin{};
    Output output{};
    std::uint8_t disabled{};    // one bit per Feature
    bool transition{};          // the first row of another screen or skin: its interval is the change itself
};

class Recorder {
public:
    static constexpr std::size_t capacity = 49152; // 30 s at 1500 FPS and a little more (about 12 MB)
    std::atomic<bool> active{};     // the profiler is open: switches apply
    std::atomic<bool> collecting{}; // and rows are being written

    bool start() {
        try { rows_ = std::make_unique<Row[]>(capacity); } catch (...) { return false; }
        thread_ = GetCurrentThreadId();
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        toMilliseconds_ = 1000.0 / static_cast<double>(frequency.QuadPart);
        off_ = {};
        clear();
        active = collecting = true;
        return true;
    }
    void stop() {
        active = collecting = false;
        off_ = {};
        rows_.reset();
        written_ = 0;
    }
    void clear() {
        written_ = 0; depth_ = 0; frame_ = 0; origin_ = ticks(); previous_ = 0;
        accepted_ = drew_ = held_ = false;
        base_ = attempt_ = heldTotals_ = {};
        waits_ = {}; rmlGpu_ = 0; refused_ = 0;
        nested_ = {};
    }
    void setCollecting(bool on) {
        if (!active || on == collecting) return;
        collecting = on;
        depth_ = 0; frame_ = 0; nested_ = {}; // whatever is open now belongs to neither side
        attempt_ = base_ = heldTotals_ = {}; waits_ = {}; refused_ = 0; held_ = accepted_ = drew_ = false;
        previous_ = 0;
    }
    bool here() const noexcept { return GetCurrentThreadId() == thread_; }

    // Stages and waits. enter() returns the depth leave() must close, or -1.
    int enter(Stage stage) noexcept { return push(static_cast<std::uint8_t>(stage), false); }
    int enter(Wait wait) noexcept { return push(static_cast<std::uint8_t>(wait), true); }
    void leave(int depth) noexcept {
        if (depth < 0 || !collecting || depth_ != static_cast<unsigned>(depth) + 1) return;
        const Open open = open_[--depth_];
        const double elapsed = static_cast<double>(ticks() - open.start) * toMilliseconds_;
        Open* parent = depth_ ? &open_[depth_ - 1] : nullptr;
        if (open.wait) {
            waits_[open.id] += static_cast<float>(std::max(0.0, elapsed - open.children));
            if (parent) { parent->children += elapsed; parent->waited += elapsed; }
            return;
        }
        const double work = std::max(0.0, elapsed - open.waited);
        const bool root = frame_ && depth == root_; // a frame counts for itself, whatever it was started from
        Totals& totals = frame_ ? attempt_ : base_;
        totals.self[open.id] += static_cast<float>(std::max(0.0, elapsed - open.children));
        if (--nested_[open.id] == 0) totals.inclusive[open.id] += static_cast<float>(work);
        if (parent) { parent->children += elapsed; parent->waited += root ? elapsed : open.waited; }
        if (root || !parent || parent->wait) totals.cpu += static_cast<float>(work);
    }

    // Forgets the innermost scope: its time stays with whatever is open around it.
    void abandon(int depth) noexcept {
        if (depth < 0 || !collecting || depth_ != static_cast<unsigned>(depth) + 1) return;
        if (const Open& open = open_[--depth_]; !open.wait) --nested_[open.id];
    }

    // A frame attempt: everything from the state update (play) or WM_PAINT to its end. Nested ones join the first.
    void beginFrame() noexcept {
        if (frame_++) return;
        attempt_ = {};
        accepted_ = drew_ = rejected_ = false;
        root_ = enter(Stage::Other);
    }
    void endFrame() {
        if (!frame_ || --frame_) return;
        ++frame_; // the root still belongs to the attempt
        leave(root_);
        frame_ = 0;
        if (accepted_) { commit(); return; }
        if (rejected_ && (drew_ || held_)) {
            // The picture is finished and waits for room in the queue.
            if (drew_) { discardHeld(); heldTotals_ = attempt_; }
            else heldTotals_.add(attempt_);
            held_ = true;
        } else {
            refused_ += attempt_.cpu;
            ++base_.counters[slot(Counter::Refused)];
        }
        attempt_ = {};
        rejected_ = drew_ = false;
    }
    void drew() noexcept { if (collecting && here()) { drew_ = true; ++drawing_; } }
    std::uint64_t drawing() const noexcept { return drawing_; }
    void rejected() noexcept { if (collecting && here()) rejected_ = true; }
    void accepted(Output output) {
        if (!collecting || !here()) return;
        acceptedAt_ = ticks();
        output_ = output;
        if (output == Output::Gdi) ++drawing_; // no GPU result may find this row
        accepted_ = true;
        if (!frame_) commit();
    }
    // Nothing is due to move: the gap until the next frame is not a slow frame.
    void suspend() noexcept { previous_ = 0; }
    void setContext(Scene scene, SkinFormat skin, double target) noexcept {
        if (scene != scene_ || skin != skin_) transition_ = true;
        else if (static_cast<float>(target) != target_) previous_ = 0;
        scene_ = scene; skin_ = skin; target_ = static_cast<float>(target);
    }

    void add(Counter counter, std::uint32_t amount = 1) noexcept {
        if (!collecting || !here()) return;
        (frame_ ? attempt_ : base_).counters[slot(counter)] += amount;
    }
    void upload(std::uint64_t bytes) noexcept {
        add(Counter::Uploads);
        add(Counter::UploadBytes, static_cast<std::uint32_t>(std::min<std::uint64_t>(bytes, UINT32_MAX)));
    }
    // Late by a few frames: find the row the drawing became. A drawing that was never shown has none.
    void gpuResult(std::uint64_t drawing, double total, const std::array<double, count<GpuSpan>>& spans) noexcept {
        if (!rows_) return;
        for (std::size_t back = 1; back <= std::min<std::uint64_t>(written_, 64); ++back) {
            Row& row = rows_[(written_ - back) % capacity];
            if (row.serial < drawing) return;
            if (row.serial != drawing) continue;
            row.gpu = static_cast<float>(total);
            for (std::size_t i = 0; i < spans.size(); ++i)
                if (i != slot(GpuSpan::RmlUi)) row.gpuSpans[i] = static_cast<float>(spans[i]);
            return;
        }
    }
    // RmlUi draws on its own device, before the frame that shows it; its result joins the next row.
    void rmlGpu(double milliseconds) noexcept { if (collecting) rmlGpu_ += static_cast<float>(milliseconds); }

    // Diagnostic switches.
    void setOff(Feature feature, bool off) noexcept {
        off_[slot(feature)] = active && off;
        previous_ = 0;
    }
    bool off(Feature feature) const noexcept { return off_[slot(feature)]; }
    std::uint8_t disabled() const noexcept {
        std::uint8_t bits = 0;
        for (std::size_t i = 0; i < off_.size(); ++i) if (off_[i]) bits |= static_cast<std::uint8_t>(1u << i);
        return bits;
    }
    // Counts drawing commands and says whether to issue them.
    bool draws(Content content, std::uint32_t commands) noexcept {
        if (!here()) return true;
        if (off(Feature::Direct2D) || (content == Content::Text && off(Feature::Text)) ||
            (content == Content::Artwork && off(Feature::Artwork)) || (content == Content::Bga && off(Feature::Bga))) return false;
        add(Counter::DrawCommands, commands);
        return true;
    }

    std::uint64_t written() const noexcept { return written_; }
    std::size_t size() const noexcept { return static_cast<std::size_t>(std::min<std::uint64_t>(written_, capacity)); }
    // 0 is the oldest row still held.
    const Row& row(std::size_t index) const noexcept { return rows_[(written_ - size() + index) % capacity]; }
    double now() const noexcept { return static_cast<double>(ticks() - origin_) * toMilliseconds_ / 1000; }

private:
    struct Open { std::int64_t start{}; double children{}, waited{}; std::uint8_t id{}; bool wait{}; };

    static std::int64_t ticks() noexcept { LARGE_INTEGER value{}; QueryPerformanceCounter(&value); return value.QuadPart; }
    int push(std::uint8_t id, bool wait) noexcept {
        if (!here() || depth_ == open_.size()) return -1;
        if (!wait) ++nested_[id];
        open_[depth_] = {ticks(), 0, 0, id, wait};
        return static_cast<int>(depth_++);
    }
    void discardHeld() noexcept {
        if (!held_) return;
        refused_ += heldTotals_.cpu;
        ++base_.counters[slot(Counter::Redrawn)];
        heldTotals_ = {};
        held_ = false;
    }
    void commit() {
        if (drew_ || output_ == Output::Gdi) discardHeld();
        if (!previous_) { base_ = {}; waits_ = {}; refused_ = rmlGpu_ = 0; } // of the stillness, not of this frame
        Row& row = rows_[written_ % capacity];
        row = {};
        row.serial = drawing_;
        row.time = static_cast<double>(acceptedAt_ - origin_) * toMilliseconds_ / 1000;
        if (previous_) row.interval = static_cast<float>(static_cast<double>(acceptedAt_ - previous_) * toMilliseconds_);
        row.transition = std::exchange(transition_, false);
        previous_ = acceptedAt_;
        row.refused = refused_;
        row.target = target_;
        row.waits = waits_;
        row.totals = base_;
        row.totals.add(attempt_);
        if (held_) row.totals.add(heldTotals_);
        row.gpuSpans[slot(GpuSpan::RmlUi)] = rmlGpu_;
        row.scene = scene_; row.skin = skin_; row.output = output_;
        row.disabled = disabled();
        ++written_;
        base_ = attempt_ = heldTotals_ = {};
        waits_ = {}; refused_ = 0; rmlGpu_ = 0;
        held_ = accepted_ = drew_ = rejected_ = false;
    }

    std::unique_ptr<Row[]> rows_;
    std::uint64_t written_{}, drawing_{};
    DWORD thread_{};
    double toMilliseconds_{};
    std::int64_t origin_{}, previous_{}, acceptedAt_{};
    std::array<Open, 48> open_{};
    unsigned depth_{};
    std::array<unsigned, count<Stage>> nested_{};
    unsigned frame_{};
    int root_ = -1;
    bool accepted_{}, drew_{}, rejected_{}, held_{}, transition_{};
    Totals base_, attempt_, heldTotals_; // outside a frame, this attempt, a finished picture not yet taken
    std::array<float, count<Wait>> waits_{};
    float refused_{}, rmlGpu_{}, target_{};
    Scene scene_{};
    SkinFormat skin_{};
    Output output_{};
    std::array<bool, count<Feature>> off_{};
};

inline Recorder recorder;

inline bool on() noexcept { return recorder.collecting.load(std::memory_order_relaxed); }
inline bool switchable() noexcept { return recorder.active.load(std::memory_order_relaxed); }

template<class Kind> class [[nodiscard]] Scope {
    int depth_ = -1;
public:
    explicit Scope(Kind kind, bool wanted = true) noexcept { if (on() && wanted) [[unlikely]] depth_ = recorder.enter(kind); }
    ~Scope() { if (depth_ >= 0) recorder.leave(depth_); }
    void abandon() noexcept { if (depth_ >= 0) recorder.abandon(depth_); depth_ = -1; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
class [[nodiscard]] FrameScope {
    bool open_{};
public:
    FrameScope() noexcept { if (on()) [[unlikely]] { recorder.beginFrame(); open_ = true; } }
    ~FrameScope() { if (open_ && on()) recorder.endFrame(); }
    FrameScope(const FrameScope&) = delete;
    FrameScope& operator=(const FrameScope&) = delete;
};

// The player loop's wait for the next frame. It stays open across loop turns, because a turn that finds nothing
// due and polls again is waiting too; what the turns do in between (messages) counts for itself.
class LoopWait {
    int depth_ = -1;
    Wait kind_{};
public:
    void begin(Wait kind) noexcept {
        if (depth_ >= 0 && kind == kind_) return;
        end();
        if (on()) [[unlikely]] { depth_ = recorder.enter(kind); kind_ = kind; }
    }
    void end() noexcept { if (depth_ >= 0) recorder.leave(depth_); depth_ = -1; }
};
inline LoopWait loopWait;

inline void note(Counter counter, std::uint32_t amount = 1) noexcept { if (on()) [[unlikely]] recorder.add(counter, amount); }
inline void noteUpload(std::uint64_t bytes) noexcept { if (on()) [[unlikely]] recorder.upload(bytes); }
// A texture or bitmap created with its pixels, or empty when bytes is 0.
inline void noteTexture(std::uint64_t bytes = 0) noexcept {
    if (on()) [[unlikely]] { recorder.add(Counter::Textures); if (bytes) recorder.upload(bytes); }
}
// Put in front of a drawing command: counts it, and is false while a switch leaves that content out.
inline bool draws(Content content = Content::Sprite, std::uint32_t commands = 1) noexcept {
    return !switchable() || recorder.draws(content, commands);
}
inline bool off(Feature feature) noexcept { return switchable() && recorder.here() && recorder.off(feature); }
// The age in seconds of a scene or skin timer. With animation switched off it stands still at five seconds, when
// openings are over; a timer that starts again (another song) still plays its first five.
inline double settled(double seconds) noexcept { return off(Feature::Animation) ? std::min(seconds, 5.0) : seconds; }

// ---- Statistics over the newest rows ----

struct Distribution {
    std::size_t samples{};
    double average{}, minimum{}, maximum{}, p50{}, p95{}, p99{};
};
// Nearest rank. Reorders values.
inline Distribution distribution(std::vector<float>& values) {
    Distribution result;
    result.samples = values.size();
    if (values.empty()) return result;
    double sum = 0;
    for (const float value : values) sum += value;
    result.average = sum / static_cast<double>(values.size());
    std::size_t from = 0;
    const auto rank = [&](unsigned percent) {
        const std::size_t index = std::max<std::size_t>(1, (values.size() * percent + 99) / 100) - 1;
        if (index >= from) std::nth_element(values.begin() + static_cast<std::ptrdiff_t>(from), values.begin() + static_cast<std::ptrdiff_t>(index), values.end());
        from = index;
        return static_cast<double>(values[index]);
    };
    result.p50 = rank(50); result.p95 = rank(95); result.p99 = rank(99);
    const auto [low, high] = std::minmax_element(values.begin(), values.end());
    result.minimum = *low; result.maximum = *high;
    return result;
}
// Frames per second of the slowest 1% of intervals, as FrameStatistics defines it. Reorders values.
inline double lowOnePercentFps(std::vector<float>& intervals) {
    if (intervals.empty()) return 0;
    const std::size_t slow = std::max<std::size_t>(1, (intervals.size() + 99) / 100);
    if (slow < intervals.size())
        std::nth_element(intervals.begin(), intervals.begin() + static_cast<std::ptrdiff_t>(slow), intervals.end(), std::greater<>{});
    double sum = 0;
    for (std::size_t i = 0; i < slow; ++i) sum += intervals[i];
    return sum > 0 ? 1000.0 * static_cast<double>(slow) / sum : 0;
}

struct StageSummary { double self{}, maximum{}, inclusive{}; };
struct Summary {
    std::size_t rows{};
    double seconds{};         // sum of the intervals counted
    double fps{}, lowFps{}, target{};
    double pacingError{};     // mean distance of an interval from the median one, ms
    std::size_t longIntervals{}; // more than 1.5 times the median
    Distribution interval, cpu, gpu;
    std::array<StageSummary, count<Stage>> stages{};
    std::array<double, count<Wait>> waits{};    // average ms per frame
    std::array<double, count<GpuSpan>> gpuSpans{};
    std::array<double, count<Counter>> counters{}; // average per frame
    double refused{};         // average CPU ms per frame spent on attempts without output
};
// Rows of the last `window` seconds since the last change of screen, skin format, limit or switches, so that two
// states are never averaged together; the row of the change itself is left out. `scratch` is reused by the caller to avoid allocating.
inline Summary summarize(const Recorder& source, double window, std::vector<float>& scratch) {
    Summary result;
    const std::size_t size = source.size();
    if (!size) return result;
    const Row& newest = source.row(size - 1);
    std::size_t first = size;
    while (first > 0) {
        const Row& row = source.row(first - 1);
        if (row.time < newest.time - window || row.scene != newest.scene || row.skin != newest.skin ||
            row.disabled != newest.disabled || row.target != newest.target || row.transition) break;
        --first;
    }
    const std::size_t rows = size - first;
    if (!rows) return result;
    result.rows = rows;
    result.target = newest.target;
    std::size_t gpuRows = 0;
    for (std::size_t i = first; i < size; ++i) {
        const Row& row = source.row(i);
        for (std::size_t s = 0; s < result.stages.size(); ++s) {
            auto& stage = result.stages[s];
            stage.self += row.totals.self[s];
            stage.inclusive += row.totals.inclusive[s];
            stage.maximum = std::max(stage.maximum, static_cast<double>(row.totals.self[s]));
        }
        for (std::size_t w = 0; w < result.waits.size(); ++w) result.waits[w] += row.waits[w];
        for (std::size_t c = 0; c < result.counters.size(); ++c) result.counters[c] += row.totals.counters[c];
        result.refused += row.refused;
        result.gpuSpans[slot(GpuSpan::RmlUi)] += row.gpuSpans[slot(GpuSpan::RmlUi)];
        if (std::isnan(row.gpu)) continue;
        ++gpuRows;
        for (std::size_t g = 0; g < slot(GpuSpan::RmlUi); ++g) result.gpuSpans[g] += row.gpuSpans[g];
    }
    const double each = 1.0 / static_cast<double>(rows);
    for (auto& stage : result.stages) { stage.self *= each; stage.inclusive *= each; }
    for (auto& wait : result.waits) wait *= each;
    for (auto& counter : result.counters) counter *= each;
    result.refused *= each;
    result.gpuSpans[slot(GpuSpan::RmlUi)] *= each;
    if (gpuRows) for (std::size_t g = 0; g < slot(GpuSpan::RmlUi); ++g) result.gpuSpans[g] /= static_cast<double>(gpuRows);

    const auto gather = [&](auto value) {
        scratch.clear();
        for (std::size_t i = first; i < size; ++i) if (const float v = value(source.row(i)); !std::isnan(v)) scratch.push_back(v);
    };
    gather([](const Row& row) { return row.totals.cpu; });
    result.cpu = distribution(scratch);
    gather([](const Row& row) { return row.gpu; });
    result.gpu = distribution(scratch);
    gather([](const Row& row) { return row.interval; });
    result.interval = distribution(scratch);
    if (result.interval.samples) {
        result.fps = 1000.0 / std::max(1e-6, result.interval.average);
        result.seconds = result.interval.average * static_cast<double>(result.interval.samples) / 1000;
        double error = 0;
        for (const float interval : scratch) {
            error += std::abs(interval - result.interval.p50);
            if (interval > result.interval.p50 * 1.5) ++result.longIntervals;
        }
        result.pacingError = error / static_cast<double>(scratch.size());
        result.lowFps = lowOnePercentFps(scratch);
    }
    return result;
}

} // namespace frameprof

#define FRAME_PROFILE_JOIN_(a, b) a##b
#define FRAME_PROFILE_JOIN(a, b) FRAME_PROFILE_JOIN_(a, b)
#define FRAME_STAGE(stage) const frameprof::Scope<frameprof::Stage> FRAME_PROFILE_JOIN(frameStage, __LINE__)(frameprof::Stage::stage)
#define FRAME_WAIT(wait) const frameprof::Scope<frameprof::Wait> FRAME_PROFILE_JOIN(frameWait, __LINE__)(frameprof::Wait::wait)
