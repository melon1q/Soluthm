#include "GrooveGauge.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void expectNear(double actual, double expected, const char* message) {
    require(std::abs(actual - expected) < 0.00001, message);
}

// Exercise runtime judgement dispatch; MSVC optimization of the fully constant fixture crashes CL.exe.
__declspec(noinline) void applyJudgement(GrooveGauge& gauge, TimingJudgement judgement) { gauge.apply(judgement); }

int main() {
    try {
        GrooveGauge gauge;
        expectNear(gauge.value(), 100.0, "initial gauge");
        applyJudgement(gauge, TimingJudgement::Great);
        expectNear(gauge.value(), 100.0, "GREAT maintains gauge");
        applyJudgement(gauge, TimingJudgement::PGreat);
        expectNear(gauge.value(), 100.0, "GREAT!! maintains gauge");
        applyJudgement(gauge, TimingJudgement::Good);
        expectNear(gauge.value(), 99.0, "GOOD small loss");
        applyJudgement(gauge, TimingJudgement::Bad);
        expectNear(gauge.value(), 96.0, "BAD loss");
        applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 91.0, "POOR larger loss");
        for (int i = 0; i < 100; ++i) applyJudgement(gauge, TimingJudgement::PGreat);
        expectNear(gauge.value(), 91.0, "good hits must not restore lost gauge");
        for (int i = 0; i < 100; ++i) applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 0.0, "gauge floors at zero");
        require(gauge.depleted(), "zero gauge must cause failure");
        applyJudgement(gauge, TimingJudgement::PGreat);
        require(gauge.depleted(), "empty gauge must not revive");
        gauge.reset();
        expectNear(gauge.value(), 100.0, "reset gauge");
        for (int i = 0; i < 19; ++i) applyJudgement(gauge, TimingJudgement::Poor);
        require(!gauge.depleted(), "5 percent gauge must remain playable");
        applyJudgement(gauge, TimingJudgement::Poor);
        require(gauge.depleted(), "twentieth poor must empty full gauge");
        std::cout << "Groove gauge: judgement deltas, limits and reset passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
