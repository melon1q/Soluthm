#pragma once
#include "ExperimentProfile.h"

// The profiling target uses the real player loop. The shipping target compiles
// these probes out so collecting diagnostic CSV files is always opt-in.
#ifdef BMS_PERF_DIAGNOSTICS
#include <chrono>
#include <filesystem>
#include <fstream>

namespace perf {
using Clock = std::chrono::steady_clock;
struct Frame {
    double intervalMs{}, positionMs{}, bgaMs{}, hudMs{}, syncMs{}, notesMs{}, judgementMs{}, presentMs{};
    double decodeMs{}, imageMs{}, shadeMs{}, tintMs{};
    double videoMs{}, rawPositionSeconds{};
    double resourceMs{}, overlayMs{}, deckMs{};
    double beamsMs{}, feedbackMs{}, textMs{}, bgaCopyMs{}, backplateBuildMs{}, uploadMs{}, gpuDrawMs{}, gpuQueueMs{};
    size_t visibleNotes{};
    bool rebuiltBga{};
    bool presentDeferred{};
};
struct Trace {
    Frame frame;
    std::ofstream file;
    Clock::time_point start{}, previous{}, lastFlush{};
    void session(const std::filesystem::path& path) {
        if (file.is_open()) file.close();
        file.open(path, std::ios::trunc);
        file << "playhead_s,interval_ms,frame_ms,position_ms,bga_ms,hud_ms,sync_ms,notes_ms,judgement_ms,present_ms,visible_notes,bga_rebuilt,decode_ms,image_ms,shade_ms,tint_ms,video_ms,raw_position_s,resource_ms,overlay_ms,deck_ms,beams_ms,feedback_ms,text_ms,bga_copy_ms,backplate_build_ms,upload_ms,gpu_draw_ms,gpu_queue_ms,present_deferred\n";
        previous = {}; lastFlush = Clock::now();
    }
    void begin() {
        const auto now = Clock::now();
        frame = {};
        if (previous != Clock::time_point{}) frame.intervalMs = std::chrono::duration<double, std::milli>(now - previous).count();
        start = previous = now;
    }
    void finish(double playhead) {
        const auto now = Clock::now();
        file << playhead << ',' << frame.intervalMs << ',' << std::chrono::duration<double, std::milli>(now - start).count()
            << ',' << frame.positionMs << ',' << frame.bgaMs << ',' << frame.hudMs << ',' << frame.syncMs
            << ',' << frame.notesMs << ',' << frame.judgementMs << ',' << frame.presentMs << ',' << frame.visibleNotes << ',' << frame.rebuiltBga
            << ',' << frame.decodeMs << ',' << frame.imageMs << ',' << frame.shadeMs << ',' << frame.tintMs << ',' << frame.videoMs << ',' << frame.rawPositionSeconds
            << ',' << frame.resourceMs << ',' << frame.overlayMs << ',' << frame.deckMs
            << ',' << frame.beamsMs << ',' << frame.feedbackMs << ',' << frame.textMs << ',' << frame.bgaCopyMs
            << ',' << frame.backplateBuildMs << ',' << frame.uploadMs << ',' << frame.gpuDrawMs << ',' << frame.gpuQueueMs << ',' << frame.presentDeferred << '\n';
        if (now - lastFlush >= std::chrono::seconds(1)) { file.flush(); lastFlush = now; }
    }
};
inline Trace trace;
struct Scope {
    double& elapsed;
    Clock::time_point start = Clock::now();
    explicit Scope(double& value) : elapsed(value) {}
    ~Scope() { elapsed += std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
};
}
#define BMS_PERF_JOIN2(a, b) a##b
#define BMS_PERF_JOIN(a, b) BMS_PERF_JOIN2(a, b)
#define BMS_PERF_SCOPE(field) BMS_TRACE_ZONE(#field); perf::Scope BMS_PERF_JOIN(perfScope, __LINE__)(perf::trace.frame.field)
#define BMS_PERF_SET(field, value) (perf::trace.frame.field = (value))
#define BMS_PERF_BEGIN() perf::trace.begin()
#define BMS_PERF_FINISH(time) perf::trace.finish(time)
#define BMS_PERF_SESSION(path) perf::trace.session(path)
#else
#define BMS_PERF_SCOPE(field) BMS_TRACE_ZONE(#field)
#define BMS_PERF_SET(field, value) ((void)0)
#define BMS_PERF_BEGIN() ((void)0)
#define BMS_PERF_FINISH(time) ((void)0)
#define BMS_PERF_SESSION(path) ((void)0)
#endif
