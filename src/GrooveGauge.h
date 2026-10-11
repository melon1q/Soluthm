#pragma once
#include "Judgement.h"
#include <algorithm>

class GrooveGauge {
    double value_ = 100.0;
public:
    void reset() { value_ = 100.0; }
    void apply(TimingJudgement judgement) {
        switch (judgement) {
        case TimingJudgement::PGreat:
        case TimingJudgement::Great: break;
        case TimingJudgement::Good: value_ = std::max(0.0, value_ - 1.0); break;
        case TimingJudgement::Bad: value_ = std::max(0.0, value_ - 3.0); break;
        case TimingJudgement::Poor: value_ = std::max(0.0, value_ - 5.0); break;
        }
    }
    double value() const { return value_; }
    bool depleted() const { return value_ <= 0.0; }
};
