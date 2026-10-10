#pragma once
#include "Judgement.h"
#include <algorithm>

class GrooveGauge {
    double value_ = 20.0;
public:
    void reset() { value_ = 20.0; }
    void apply(TimingJudgement judgement) {
        switch (judgement) {
        case TimingJudgement::PGreat: value_ = std::min(100.0, value_ + 2.0); break;
        case TimingJudgement::Great: break;
        case TimingJudgement::Good: value_ = std::max(0.0, value_ - 1.0); break;
        case TimingJudgement::Bad: value_ = std::max(0.0, value_ - 3.0); break;
        case TimingJudgement::Poor: value_ = std::max(0.0, value_ - 5.0); break;
        }
    }
    double value() const { return value_; }
};
