#include "GrooveGauge.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void expectNear(double actual, double expected, const char* message) {
    require(std::abs(actual - expected) < 0.00001, message);
}

int main() {
    try {
        GrooveGauge gauge;
        expectNear(gauge.value(), 20.0, "initial gauge");
        gauge.apply(TimingJudgement::Great);
        expectNear(gauge.value(), 20.0, "GREAT maintains gauge");
        gauge.apply(TimingJudgement::PGreat);
        expectNear(gauge.value(), 22.0, "GREAT!! raises gauge");
        gauge.apply(TimingJudgement::Good);
        expectNear(gauge.value(), 21.0, "GOOD small loss");
        gauge.apply(TimingJudgement::Bad);
        expectNear(gauge.value(), 18.0, "BAD loss");
        gauge.apply(TimingJudgement::Poor);
        expectNear(gauge.value(), 13.0, "POOR larger loss");
        for (int i = 0; i < 100; ++i) gauge.apply(TimingJudgement::PGreat);
        expectNear(gauge.value(), 100.0, "gauge caps at maximum");
        for (int i = 0; i < 100; ++i) gauge.apply(TimingJudgement::Poor);
        expectNear(gauge.value(), 0.0, "gauge floors at zero");
        gauge.reset();
        expectNear(gauge.value(), 20.0, "reset gauge");
        std::cout << "Groove gauge: judgement deltas, limits and reset passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
