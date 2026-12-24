#pragma once

#include "Judgement.h"
#include "BmsParser.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

class ResultScore {
    static constexpr int maximumScore_ = 1'000'000;
    int score_ = 0;
    int64_t totalUnits_{}, processedUnits_{}, earnedWeight_{}, exHalfUnits_{};
    std::array<int64_t, 5> judgementUnits_{}; // Indexed by TimingJudgement.
    std::array<int, 2> emptyPoors_{}; // early, late
    int missedTails_{};
public:
    // Every note has two units. Ordinary notes earn both at the head;
    // long notes split them equally between head and release.
    void reset(int totalNotes) {
        score_ = 0; processedUnits_ = earnedWeight_ = exHalfUnits_ = 0; judgementUnits_.fill(0); emptyPoors_.fill(0); missedTails_ = 0;
        totalUnits_ = static_cast<int64_t>(std::max(0, totalNotes)) * 2;
    }
    void apply(TimingJudgement judgement, int units = 2) {
        if (units <= 0 || totalUnits_ <= 0 || processedUnits_ >= totalUnits_) return;
        const int64_t acceptedUnits = std::min<int64_t>(units, totalUnits_ - processedUnits_);
        int accuracy = 0;
        switch (judgement) {
        case TimingJudgement::PGreat: accuracy = 100; exHalfUnits_ += 2 * acceptedUnits; break;
        case TimingJudgement::Great: accuracy = 80; exHalfUnits_ += acceptedUnits; break;
        case TimingJudgement::Good: accuracy = 50; break;
        case TimingJudgement::Bad:
        case TimingJudgement::Poor: break;
        }
        judgementUnits_[static_cast<std::size_t>(judgement)] += acceptedUnits;
        processedUnits_ += acceptedUnits;
        earnedWeight_ += acceptedUnits * accuracy;
        // Round only the cumulative display value, keeping fractional awards.
        score_ = static_cast<int>(earnedWeight_ * maximumScore_ / (totalUnits_ * 100));
    }
    // The tail of a charge note whose head was missed: one POOR more. BP is the same, as it counts unjudged notes.
    void missTail() { if (processedUnits_ < totalUnits_) { apply(TimingJudgement::Poor); ++missedTails_; } }
    int missedTails() const { return missedTails_; }
    // Whether counts are this play's. Replays saved before missTail() left those tails out of POOR.
    bool matchesRecorded(std::array<int, 5> counts) const {
        const auto own = judgementCounts();
        if (counts == own) return true;
        counts[4] += missedTails_;
        return counts == own;
    }
    // An empty POOR (a press near a note that hits nothing) judges no note: it only counts, and joins BP.
    void addEmptyPoor(bool early) { auto& count = emptyPoors_[early ? 0 : 1]; if (count < INT32_MAX / 2) ++count; }
    int emptyPoors(bool early) const { return emptyPoors_[early ? 0 : 1]; }
    int emptyPoorCount() const { return emptyPoors_[0] + emptyPoors_[1]; }
    int value() const { return score_; }
    int exScore() const { return static_cast<int>(std::min<int64_t>(exHalfUnits_ / 2, INT32_MAX)); }
    const std::array<int64_t, 5>& judgementUnits() const { return judgementUnits_; }
    std::int64_t beatorajaPoint(bms::ChartMode mode, int maxCombo) const {
        const auto [perfect,great,good,bad,poor]=judgementCounts();
        const std::int64_t notes=noteCount();
        if(notes==0)return 0;
        switch(mode){
        case bms::ChartMode::FiveKey:
        case bms::ChartMode::TenKey:
            return (100000LL*perfect+100000LL*great+50000LL*good)/notes;
        case bms::ChartMode::SevenKey:
        case bms::ChartMode::FourteenKey:
        case bms::ChartMode::FourKey: // these follow the 7KEY rules
        case bms::ChartMode::SixKey:
        case bms::ChartMode::EightKey:
            return (150000LL*perfect+100000LL*great+20000LL*good)/notes+50000LL*maxCombo/notes;
        case bms::ChartMode::PopnNine:
            return (100000LL*perfect+70000LL*great+40000LL*good)/notes;
        default:
            return (1000000LL*perfect+700000LL*great+400000LL*good)/notes;
        }
    }
    // Notes per judgement (PGreat, Great, Good, Bad, Poor); a long note's half units count once both halves are in.
    std::array<int, 5> judgementCounts() const {
        std::array<int, 5> counts{};
        for (std::size_t grade = 0; grade < counts.size(); ++grade)
            counts[grade] = static_cast<int>(std::min<int64_t>(judgementUnits_[grade] / 2, INT32_MAX));
        return counts;
    }
    // Notes that broke the combo: Bad and Poor, plus the notes a failed or abandoned play never reached.
    int noteMissCount() const {
        const int64_t units = judgementUnits_[3] + judgementUnits_[4] + (totalUnits_ - processedUnits_);
        return static_cast<int>(std::min<int64_t>((units + 1) / 2, INT32_MAX));
    }
    // The miss count (BP) of LR2 and beatoraja: the missed notes and the empty POORs.
    int missCount() const {
        return static_cast<int>(std::min<int64_t>(int64_t{noteMissCount()} + emptyPoorCount(), INT32_MAX));
    }
    int noteCount() const { return static_cast<int>(std::min<int64_t>(totalUnits_ / 2, INT32_MAX)); }
    static std::wstring_view rankForScore(int score) {
        if (score >= 950'000) return L"S";
        if (score >= 900'000) return L"AAA";
        if (score >= 800'000) return L"AA";
        if (score >= 700'000) return L"A";
        if (score >= 600'000) return L"B";
        if (score >= 500'000) return L"C";
        return L"F";
    }
    std::wstring_view rank() const { return rankForScore(score_); }
};
