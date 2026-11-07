#include "PresentationDiagnostics.h"
#include <iostream>
#include <stdexcept>
static void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
using Clock = std::chrono::steady_clock;
using std::chrono::microseconds;
static presentdiag::Summary run(presentdiag::Config config, int frames, int periodUs, int missEvery, bool gdiAt = false) {
    presentdiag::Session session; auto t = Clock::time_point{} + std::chrono::seconds(1);
    session.begin(config, 10, t);
    for (int i = 0; i < frames; ++i) {
        t += microseconds(missEvery && i && i % missEvery == 0 ? periodUs * 2 : periodUs);
        session.submitted(true, t);
    }
    if (gdiAt) { session.fallback("present", 0x887A0005L, t); session.submitted(false, t); }
    return session.finish(25, t);
}
int main() { try {
    presentdiag::Config vsync{}; vsync.vsync = true; vsync.refreshHz = 144;
    auto clean = run(vsync, 2000, 6944, 0);
    check(clean.classification == "gpu-vsync-clean", "steady vsync must be clean");
    check(clean.missedIntervals == 0 && clean.deferred == 15, "deferred delta or misses wrong");
    check(clean.p50Ms > 6.9 && clean.p50Ms < 7.0, "p50 interval wrong");
    auto missed = run(vsync, 2000, 6944, 20);
    check(missed.classification == "vsync-frame-miss" && missed.missedIntervals == 99, "vsync misses not detected");
    auto gdi = run(vsync, 100, 6944, 0, true);
    check(gdi.classification == "gdi-fallback" && gdi.firstFallbackStage == "present" && gdi.fallbacks == 1, "gdi fallback not classified");
    presentdiag::Config capped{}; capped.targetFps = 500; capped.refreshHz = 144;
    auto unsynced = run(capped, 2000, 2000, 0);
    check(unsynced.classification == "unsynced-flip", "fps cap faster than refresh must not count as misses");
    presentdiag::Session paused; auto t = Clock::time_point{} + std::chrono::seconds(1); paused.begin(vsync, 0, t);
    for (int i = 0; i < 100; ++i) { t += microseconds(6944); paused.submitted(true, t); }
    paused.gap(); t += std::chrono::seconds(5);
    for (int i = 0; i < 100; ++i) { t += microseconds(6944); paused.submitted(true, t); }
    check(paused.finish(0, t).maxMs < 8, "pause gap counted as a frame interval");
    const auto row = presentdiag::csvRow("a\"b.bms", gdi);
    check(row.rfind("\"a\"\"b.bms\",", 0) == 0 && row.find("gdi-fallback") != std::string::npos && row.back() == '\n', "csv row malformed");
    std::cout << "presentation diagnostics tests passed\n"; return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
