#include "TimingCalibration.h"
#include "TimingOffsets.h"
#include "PlayheadSmoother.h"

#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

static bms::AutoJudgeAdjuster filled(double bias, double sigma, int n, unsigned seed = 7) {
    std::mt19937 rng(seed); std::normal_distribution<double> noise(bias, sigma);
    bms::AutoJudgeAdjuster a; for (int i = 0; i < n; ++i) a.feed(noise(rng)); return a;
}

int main() {
    try {
        // Offsets: sign conventions and rate scaling.
        bms::TimingOffsets o; o.audioMs = 40; o.displayMs = 10; o.judgeMs = -5;
        require(std::abs(bms::heardSeconds(1.0, o, 1.0) - 0.96) < 1e-9, "audio latency delays the heard clock");
        require(std::abs(bms::heardSeconds(1.0, o, 2.0) - 0.92) < 1e-9, "offset scales with playback rate");
        require(std::abs(bms::judgeSeconds(1.0, o, 1.0) - 1.005) < 1e-9, "judge offset only moves judgement");
        require(std::abs(bms::drawSeconds(1.0, o, 1.0) - 1.01) < 1e-9, "display offset only moves drawing");
        require(bms::clampOffsetMs(999) == 200 && bms::clampOffsetMs(-999) == -200, "offset clamp");

        // Playhead smoother: a 10 ms staircase audio clock read at 240 FPS advances evenly.
        {
            bms::PlayheadSmoother s; const double frame = 1.0 / 240;
            double last = s.next(0, 0, 1.0), minStep = 1, maxStep = 0, worst = 0;
            for (int i = 1; i <= 240 * 5; ++i) {
                const double now = i * frame, stair = std::floor(now / 0.01) * 0.01;
                const double out = s.next(stair, now, 1.0);
                if (i > 240) { minStep = std::min(minStep, out - last); maxStep = std::max(maxStep, out - last); worst = std::max(worst, std::abs(out - now)); }
                last = out;
            }
            require(maxStep - minStep < frame * 0.05, "smoothed steps stay within 5% of a frame");
            require(worst < 0.012, "smoothed clock stays within about one device period of real time");
            const double before = s.next(5.0, 5.0, 1.0);
            require(std::abs(s.next(7.0, 5.0 + frame, 1.0) - 7.0) < 1e-9, "a large forward jump snaps");
            require(s.next(1.0, 5.0 + 2 * frame, 1.0) >= 7.0 && before <= 7.0, "a large backward jump holds instead of rewinding");
        }

        // Not enough data: no estimate.
        require(!filled(10, 5, 29).suggestion(0), "needs at least 30 samples");

        // Consistent late bias is found, with the right sign.
        auto late = filled(12, 6, 100);
        auto target = late.suggestion(0);
        require(target && *target >= 10 && *target <= 14, "late bias estimated");
        auto early = filled(-9, 6, 100);
        target = early.suggestion(0);
        require(target && *target <= -7 && *target >= -11, "early bias estimated");

        // Small bias inside the deadband is ignored.
        require(!filled(1.0, 6, 100).suggestion(0), "deadband keeps small bias");

        // Already corrected: judge offset matches bias, so nothing to change (no feedback loop).
        require(!filled(12, 6, 100).suggestion(12), "no change once corrected");

        // Result options are independent, and use the residual after the existing judge offset.
        const bms::TimingOffsets current{40, -5, 4};
        const auto lateTargets = filled(12, 0.1, 100).resultTargets(current);
        require(lateTargets.audioMs == 48 && lateTargets.displayMs == 3 && lateTargets.judgeMs == 12,
            "late result delays judgement or advances note display by the remaining 8 ms");
        const auto earlyTargets = filled(-6, 0.1, 100).resultTargets(current);
        require(earlyTargets.audioMs == 30 && earlyTargets.displayMs == -15 && earlyTargets.judgeMs == -6,
            "early result reverses each correction");
        const auto cappedTargets = filled(108, 0.1, 100).resultTargets({195, 25, 100});
        require(cappedTargets.audioMs == 200 && cappedTargets.displayMs == 33 && cappedTargets.judgeMs == 100,
            "saturation applies to each result option separately");
        const auto stableTargets = filled(5, 0.1, 100).resultTargets(current);
        require(stableTargets.audioMs == current.audioMs && stableTargets.displayMs == current.displayMs &&
            stableTargets.judgeMs == current.judgeMs, "result options stay hidden inside the deadband");

        // Outliers (accidental presses) do not move the estimate much.
        bms::AutoJudgeAdjuster noisy = filled(8, 4, 90);
        for (int i = 0; i < 10; ++i) noisy.feed(i % 2 ? 180.0 : -170.0);
        target = noisy.suggestion(0);
        require(target && *target >= 6 && *target <= 10, "outliers rejected");

        // Realtime stepping is damped to 2 ms per update and respects the interval.
        auto stepper = filled(30, 3, 100);
        int judge = 0;
        require(stepper.step(judge) == 2, "step capped at 2ms");
        require(stepper.step(2) == 2, "no second step before the update interval");
        for (int i = 0; i < 20; ++i) stepper.feed(30.0);
        require(stepper.step(2) == 4, "next step after interval");

        // Persistence check: bias that only appears in the newer half is not applied.
        bms::AutoJudgeAdjuster shifting;
        for (int i = 0; i < 50; ++i) shifting.feed(0.0);
        for (int i = 0; i < 50; ++i) shifting.feed(9.0);
        require(!shifting.suggestion(0), "inconsistent halves are not applied");

        // Per-lane calibration: each lane follows its own bias, on top of the common judge offset.
        {
            bms::LaneJudgeAdjuster lanes;
            for (int i = 0; i < 60; ++i) { lanes.feed(1, 12.0); lanes.feed(2, -9.0); lanes.feed(3, 4.0); if (i < 29) lanes.feed(5, 20.0); }
            bms::LaneOffsets offsets{}; offsets[4] = 7;
            const auto targets = lanes.targets(offsets, 4);
            require(targets[1] == 8 && targets[2] == -13, "lanes are corrected in their own direction, less the common offset");
            require(targets[3] == 0 && targets[4] == 7 && targets[5] == 0, "lanes without a clear bias keep their offset");
            require(lanes.step(1, 0, 4) == 2 && lanes.step(1, 2, 4) == 2 && lanes.step(2, 0, 4) == -2, "realtime steps are damped per lane");
            lanes.reset(); require(lanes.targets(offsets, 4) == offsets, "reset clears every lane");

            bms::LaneOffsetTable table{};
            table[2][0] = 3; table[2][7] = -12; table[7][25] = 200;
            const auto text = bms::laneOffsetsText(table);
            require(bms::parseLaneOffsets(text) == table, "lane offsets read back");
            require(bms::laneOffsetsText({}).empty() && bms::parseLaneOffsets(L"") == bms::LaneOffsetTable{}, "no lane offsets");
            const auto damaged = bms::parseLaneOffsets(L"2:5,999,x;5:1");
            require(damaged[2][0] == 5 && damaged[2][1] == 200 && damaged[2][2] == 0 && damaged[5][0] == 0, "damaged lane offsets");
            require(bms::parseLaneOffsets(L"99:1") == bms::LaneOffsetTable{}, "unknown mode");
        }

        // Reset clears history.
        late.reset(); require(!late.suggestion(0) && late.samples() == 0, "reset clears");
        std::cout << "TimingCalibrationTests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << "\n";
        return 1;
    }
}
