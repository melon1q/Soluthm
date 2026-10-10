#pragma once

#include "Judgement.h"
#include <algorithm>
#include <string_view>

class ResultScore {
    static constexpr int maximumScore_ = 1'000'000;
    int score_ = maximumScore_;
    int totalEvents_ = 1;
public:
    void reset(int totalEvents) { score_ = maximumScore_; totalEvents_ = std::max(1, totalEvents); }
    void apply(TimingJudgement judgement) {
        int penalty = 0;
        switch (judgement) {
        case TimingJudgement::PGreat:
        case TimingJudgement::Great: penalty = 0; break;
        case TimingJudgement::Good: penalty = 25; break;
        case TimingJudgement::Bad: penalty = 60; break;
        case TimingJudgement::Poor: penalty = 100; break;
        }
        const int eventShare = (maximumScore_ + totalEvents_ - 1) / totalEvents_;
        score_ = std::max(0, score_ - (eventShare * penalty + 99) / 100);
    }
    int value() const { return score_; }
    std::wstring_view rank() const {
        if (score_ >= 950'000) return L"S";
        if (score_ >= 900'000) return L"AAA";
        if (score_ >= 800'000) return L"AA";
        if (score_ >= 700'000) return L"A";
        if (score_ >= 600'000) return L"B";
        if (score_ >= 500'000) return L"C";
        return L"F";
    }
};
