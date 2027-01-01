#pragma once
// What one play did in detail: judgements per lane, timing errors and the gauge over time. Filled while a kept
// replay runs through the play's own judgement (PlayAnalysisHost.inl); this only counts, it judges nothing.
#include "BmsParser.h"
#include "TimingStats.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bms {

// The accuracy weights of ResultScore, PGREAT to POOR. Notes never reached count as nothing.
inline constexpr std::array<int, 5> judgementWeights{100, 80, 50, 0, 0};
template <class Counts>
double judgementAccuracy(const Counts& counts, long long notes) {
    double sum = 0;
    for (std::size_t i = 0; i < 3; ++i) sum += static_cast<double>(judgementWeights[i]) * counts[i];
    return notes > 0 ? sum / static_cast<double>(notes) : 0.0;
}

class PlayAnalysis {
public:
    static constexpr int gaugeSlots = 600, trendSlots = 40; // the most a play keeps, however long it is
    struct Lane {
        std::array<std::int64_t, 5> units{}; // two per note, by TimingJudgement
        int timed{}, fast{}, slow{};
        double sumMs{}, squaresMs{};
        std::array<int, 5> counts() const {
            std::array<int, 5> out{};
            for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<int>(units[i] / 2);
            return out;
        }
        int notes() const { int n = 0; for (const int c : counts()) n += c; return n; }
        double accuracy() const { return judgementAccuracy(counts(), notes()); } // of the notes judged on this lane
        double meanMs() const { return timed ? sumMs / timed : 0; }
    };
    struct GaugePoint { double time{}, value{}; }; // the gauge from this time on
    struct Trend { int count{}; double sumMs{}; double mean() const { return count ? sumMs / count : 0; } };

    void begin(double duration, double gauge, std::size_t notes = 0) {
        *this = {};
        earned_.assign(notes, 0);
        duration_ = std::isfinite(duration) && duration > 0 ? duration : 1;
        gauge_.push_back({0, gauge});
    }
    void aim(std::size_t note) { note_ = note; } // the note, by its index in the chart, that is judged next
    void judge(int lane, int grade, int units) {
        if (note_ < earned_.size() && grade >= 0 && grade < 5 && units > 0) earned_[note_] += judgementWeights[static_cast<std::size_t>(grade)] * units;
        if (valid(lane) && grade >= 0 && grade < 5 && units > 0) lanes_[static_cast<std::size_t>(lane)].units[static_cast<std::size_t>(grade)] += units;
    }
    void emptyPoor() { ++emptyPoors_; }
    // Early is negative, as in TimingStats. noteSeconds: where in the song the note is.
    void time(int lane, double noteSeconds, double errorMs) {
        if (!std::isfinite(errorMs)) return;
        timing_.add(lane, errorMs);
        if (valid(lane)) {
            auto& l = lanes_[static_cast<std::size_t>(lane)];
            ++l.timed; l.sumMs += errorMs; l.squaresMs += errorMs * errorMs; l.fast += errorMs < 0; l.slow += errorMs > 0;
        }
        auto& trend = trend_[static_cast<std::size_t>(slot(noteSeconds, trendSlots))];
        ++trend.count; trend.sumMs += errorMs;
    }
    void gauge(double seconds, double value) {
        if (gauge_.empty() || !std::isfinite(seconds) || !std::isfinite(value)) return;
        auto& last = gauge_.back();
        const double time = std::clamp(seconds, last.time, std::max(last.time, duration_));
        end_ = std::max(end_, time);
        if (value == last.value) return;
        if (gauge_.size() > 1 && slot(time, gaugeSlots) == slot(last.time, gaugeSlots)) last.value = value;
        else gauge_.push_back({time, value});
    }

    double duration() const { return duration_; }
    double end() const { return end_; } // the last step of the play; earlier than the song's end after a fail or quit
    const TimingStats& timing() const { return timing_; }
    const std::array<Lane, maxLanes>& lanes() const { return lanes_; }
    const std::array<Trend, trendSlots>& trend() const { return trend_; }
    const std::vector<GaugePoint>& gaugePoints() const { return gauge_; }
    double gaugeAt(double seconds) const {
        const auto next = std::upper_bound(gauge_.begin(), gauge_.end(), seconds, [](double t, const GaugePoint& p) { return t < p.time; });
        return gauge_.empty() ? 0 : next == gauge_.begin() ? next->value : std::prev(next)->value;
    }
    // What the play got of each note, 0 to 1. The tail of a CN or HCN is judged too and is half of its note.
    std::vector<float> credit(const Chart& chart) const {
        std::vector<float> out(chart.notes.size());
        for (std::size_t i = 0; i < std::min(out.size(), earned_.size()); ++i) {
            const bool charge = chart.notes[i].longNote() && chart.notes[i].mode != LongNoteMode::LN;
            out[i] = std::min(1.0f, static_cast<float>(earned_[i]) / (charge ? 400.0f : 200.0f));
        }
        return out;
    }
    int emptyPoors() const { return emptyPoors_; }
    int fast() const { int n = 0; for (const auto& l : lanes_) n += l.fast; return n; }
    int slow() const { int n = 0; for (const auto& l : lanes_) n += l.slow; return n; }

    // The histogram for display: 5 ms bars centred on 0, out to +-150 ms. Presses further off are left out.
    static constexpr int barMs = 5, bars = 2 * TimingStats::fineRangeMs / barMs + 1;
    std::array<int, bars> histogram() const {
        std::array<int, bars> out{};
        for (int ms = -TimingStats::fineRangeMs; ms <= TimingStats::fineRangeMs; ++ms)
            out[static_cast<std::size_t>((ms + TimingStats::fineRangeMs + barMs / 2) / barMs)] +=
                timing_.fine[static_cast<std::size_t>(ms + TimingStats::fineRangeMs)];
        return out;
    }

private:
    static bool valid(int lane) { return lane >= 0 && lane < maxLanes; }
    int slot(double seconds, int slots) const {
        return static_cast<int>(std::clamp(seconds / duration_, 0.0, 1.0) * (slots - 1));
    }
    double duration_{1}, end_{};
    std::array<Lane, maxLanes> lanes_{};
    std::array<Trend, trendSlots> trend_{};
    std::vector<GaugePoint> gauge_;
    std::vector<int> earned_; // by note, two units of up to 100 for each judgement
    std::size_t note_{};
    TimingStats timing_;
    int emptyPoors_{};
};

// The LN choice a history row's rule was played with (ruleSuffix: "-v2-lr2-ln3..."), 0 for none.
inline int ruleLongNoteChoice(const std::wstring& rule) {
    constexpr std::wstring_view prefix = L"-v2-lr2-ln";
    if (!rule.starts_with(prefix) || rule.size() <= prefix.size()) return 0;
    const wchar_t digit = rule[prefix.size()];
    return digit >= L'0' && digit <= L'9' ? digit - L'0' : 0;
}

} // namespace bms
