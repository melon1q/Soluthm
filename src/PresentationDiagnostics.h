#pragma once
// Per-play presentation diagnostics: classifies what a "tearing" report most
// likely is (GDI fallback, VSync frame misses, or unsynchronized flip judder).
// The D3D11 path uses a flip-model swap chain without ALLOW_TEARING, so true
// scan-out tearing is only expected on the GDI BitBlt fallback.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace presentdiag {

struct Config {
    bool vsync{};
    int targetFps{};          // 0 = unlimited
    bool composition{};       // GPU composition setting enabled
    bool directComposition{};
    bool hybrid{};
    int refreshHz{};          // 0 = unknown
    int width{}, height{};
    bool coversMonitor{};     // borderless/fullscreen candidate for independent flip
};

struct Summary {
    Config config;
    double seconds{};
    uint64_t gpuSubmits{}, gdiFrames{}, deferred{}, fallbacks{};
    std::string firstFallbackStage;
    long firstFallbackHr{};
    double firstFallbackSeconds{-1};
    double p50Ms{}, p99Ms{}, maxMs{};
    uint64_t missedIntervals{}; // submit gap > 1.5 refresh periods
    std::string classification;
};

inline const char* classify(const Summary& s) {
    if (s.gdiFrames > 0) return "gdi-fallback";           // real tearing possible
    if (s.gpuSubmits < 2) return "insufficient-data";
    const double missRatio = double(s.missedIntervals) / double(s.gpuSubmits - 1);
    if (s.config.vsync) return missRatio > 0.01 ? "vsync-frame-miss" : "gpu-vsync-clean";
    return missRatio > 0.01 ? "unsynced-flip-frame-miss" : "unsynced-flip";
}

class Session {
    using Clock = std::chrono::steady_clock;
    bool active_{};
    Config config_{};
    Clock::time_point start_{}, last_{};
    std::vector<float> intervals_;
    uint64_t gpu_{}, gdi_{}, fallbacks_{}, deferredBase_{};
    std::string stage_; long hr_{}; double fallbackAt_{-1};
    double seconds(Clock::time_point t) const { return std::chrono::duration<double>(t - start_).count(); }
public:
    bool active() const { return active_; }
    void begin(const Config& config, uint64_t deferredCounter, Clock::time_point now = Clock::now()) {
        *this = Session{}; active_ = true; config_ = config; start_ = now; deferredBase_ = deferredCounter;
        intervals_.reserve(1 << 16);
    }
    // One accepted output frame. GPU = Present S_OK, GDI = BitBlt fallback.
    void submitted(bool gpu, Clock::time_point now = Clock::now()) {
        if (!active_) return;
        (gpu ? gpu_ : gdi_)++;
        if (gpu) {
            if (last_ != Clock::time_point{} && intervals_.size() < intervals_.capacity())
                intervals_.push_back(std::chrono::duration<float, std::milli>(now - last_).count());
            last_ = now;
        } else last_ = {};
    }
    // Pause or another non-gameplay stretch: do not count it as a frame gap.
    void gap() { last_ = {}; }
    void fallback(const char* stage, long hr, Clock::time_point now = Clock::now()) {
        if (!active_) return;
        if (!fallbacks_++) { stage_ = stage ? stage : "unknown"; hr_ = hr; fallbackAt_ = seconds(now); }
    }
    Summary finish(uint64_t deferredCounter, Clock::time_point now = Clock::now()) {
        Summary s; s.config = config_;
        if (!active_) return s;
        active_ = false;
        s.seconds = seconds(now); s.gpuSubmits = gpu_; s.gdiFrames = gdi_; s.fallbacks = fallbacks_;
        s.deferred = deferredCounter >= deferredBase_ ? deferredCounter - deferredBase_ : 0;
        s.firstFallbackStage = stage_; s.firstFallbackHr = hr_; s.firstFallbackSeconds = fallbackAt_;
        if (!intervals_.empty()) {
            auto v = intervals_; std::sort(v.begin(), v.end());
            const auto at = [&](double p) { return double(v[std::min(v.size() - 1, size_t(p * (v.size() - 1) + 0.5))]); };
            s.p50Ms = at(.5); s.p99Ms = at(.99); s.maxMs = v.back();
            const double period = config_.refreshHz > 0 ? 1000.0 / config_.refreshHz : 0;
            // Without VSync the expected gap is the FPS cap, not the refresh period.
            const double expected = !config_.vsync && config_.targetFps > 0 ? std::max(period, 1000.0 / config_.targetFps) : period;
            if (expected > 0) s.missedIntervals = uint64_t(std::count_if(intervals_.begin(), intervals_.end(),
                [&](float ms) { return ms > expected * 1.5; }));
        }
        s.classification = classify(s);
        return s;
    }
};

inline std::string csvHeader() {
    return "chart,seconds,classification,vsync,target_fps,composition,direct_composition,hybrid,refresh_hz,width,height,"
           "covers_monitor,gpu_submits,gdi_frames,deferred,fallbacks,first_fallback_stage,first_fallback_hr,"
           "first_fallback_seconds,interval_p50_ms,interval_p99_ms,interval_max_ms,missed_intervals\n";
}

inline std::string csvRow(const std::string& chartUtf8, const Summary& s) {
    std::string name = "\"";
    for (char c : chartUtf8) { if (c == '"') name += '"'; name += c; }
    name += '"';
    char buffer[512];
    const auto& c = s.config;
    std::snprintf(buffer, sizeof(buffer),
        ",%.2f,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%llu,%llu,%llu,%llu,%s,0x%08lX,%.2f,%.3f,%.3f,%.3f,%llu\n",
        s.seconds, s.classification.c_str(), c.vsync, c.targetFps, c.composition, c.directComposition, c.hybrid,
        c.refreshHz, c.width, c.height, c.coversMonitor,
        (unsigned long long)s.gpuSubmits, (unsigned long long)s.gdiFrames, (unsigned long long)s.deferred,
        (unsigned long long)s.fallbacks, s.firstFallbackStage.empty() ? "-" : s.firstFallbackStage.c_str(),
        (unsigned long)s.firstFallbackHr, s.firstFallbackSeconds, s.p50Ms, s.p99Ms, s.maxMs,
        (unsigned long long)s.missedIntervals);
    return name + buffer;
}

inline bool append(const std::filesystem::path& file, const std::string& chartUtf8, const Summary& s) {
    std::error_code error;
    const bool header = !std::filesystem::exists(file, error);
    std::ofstream out(file, std::ios::app | std::ios::binary);
    if (!out) return false;
    if (header) out << csvHeader();
    out << csvRow(chartUtf8, s);
    return bool(out);
}

} // namespace presentdiag
