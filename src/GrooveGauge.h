#pragma once
#include "Judgement.h"
#include <algorithm>
#include <cstddef>

enum class GrooveGaugeMode : int { Normal, Easy, Hard };

class GrooveGauge {
    double value_ = 20.0;
    size_t noteCount_{};
    GrooveGaugeMode mode_ = GrooveGaugeMode::Normal;
    bool failed_{};
public:
    void configure(size_t noteCount, GrooveGaugeMode mode) {
        noteCount_ = noteCount;
        mode_ = mode;
        reset();
    }
    void reset() { value_ = mode_ == GrooveGaugeMode::Hard ? 100.0 : 20.0; failed_ = false; }
    void apply(TimingJudgement judgement) {
        if (failed_) return;
        const double noteGain = 200.0 / static_cast<double>(std::max<size_t>(1, noteCount_));
        double delta = 0.0;
        switch (judgement) {
        case TimingJudgement::PGreat:
        case TimingJudgement::Great:
            delta = mode_ == GrooveGaugeMode::Hard ? 0.16 : noteGain;
            break;
        case TimingJudgement::Good:
            delta = mode_ == GrooveGaugeMode::Hard ? 0.0 : noteGain / 2.0;
            break;
        case TimingJudgement::Bad:
            delta = mode_ == GrooveGaugeMode::Hard ? -5.0 : mode_ == GrooveGaugeMode::Easy ? -1.6 : -2.0;
            break;
        case TimingJudgement::Poor:
            delta = mode_ == GrooveGaugeMode::Hard ? -9.0 : mode_ == GrooveGaugeMode::Easy ? -4.8 : -6.0;
            break;
        }
        value_ = std::clamp(value_ + delta, 0.0, 100.0);
        failed_ = mode_ == GrooveGaugeMode::Hard && value_ <= 0.0;
    }
    double value() const { return value_; }
    GrooveGaugeMode mode() const { return mode_; }
    size_t noteCount() const { return noteCount_; }
    bool depleted() const { return failed_; }
    bool clearConditionMet() const {
        return mode_ == GrooveGaugeMode::Hard ? value_ > 0.0 : value_ >= 80.0;
    }
};
