#pragma once
// A player's skill summed up from many plays: how much of each pattern they get, which patterns they do better or worse
// than the rest of the same play, and the table levels they clear. Counting only: no Win32, no files, no globals.
// The host (SkillProfileHost.inl) works the plays out and draws. The definitions are in docs/PlayAnalysis.md.
#include "PatternAnalysis.h"
#include "PlayHabits.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <optional>
#include <string>
#include <vector>

namespace bms::skill {

using pattern::Metric;
using pattern::metricCount;

// One play that reached the end of its chart, worked out from its replay.
struct Play {
    ChartMode mode{ChartMode::Unknown};
    std::array<double, metricCount> raw{}; // of the arrangement that was played
    std::array<int, metricCount> notes{};  // notes that were part of the pattern
    std::array<double, metricCount> rate{}; // the share of the pattern's load the play got, -1 without load
    int timed{};
    double meanMs{}, deviationMs{};
    Habits habits{}; // for the adaptive lane option
};

inline Play playOf(const pattern::Analysis& analysis, const pattern::PlayedRates& rates, int timed, double meanMs, double deviationMs) {
    Play out;
    out.mode = analysis.mode;
    for (std::size_t i = 0; i < metricCount; ++i) {
        out.raw[i] = analysis.metrics[i].raw;
        out.notes[i] = analysis.metrics[i].count;
        out.rate[i] = rates[i].value_or(-1);
    }
    out.timed = timed; out.meanMs = meanMs; out.deviationMs = deviationMs;
    return out;
}

template <class Value, class Do> void visitFields(Value& play, Do&& field) {
    field(play.mode); field(play.raw); field(play.notes); field(play.rate); field(play.timed); field(play.meanMs); field(play.deviationMs);
    visitHabits(play.habits, field);
}
inline std::string pack(const Play& play) {
    std::string out;
    visitFields(play, [&out](const auto& value) { out.append(reinterpret_cast<const char*>(&value), sizeof value); });
    return out;
}
// Empty unless the size is right and the numbers are possible.
inline std::optional<Play> unpack(const std::string& data) {
    Play out;
    std::size_t need = 0;
    visitFields(out, [&need](const auto& value) { need += sizeof value; });
    if (data.size() != need) return std::nullopt;
    const char* from = data.data();
    visitFields(out, [&from](auto& value) { std::memcpy(&value, from, sizeof value); from += sizeof value; });
    const int mode = static_cast<int>(out.mode);
    bool good = mode >= 0 && mode <= static_cast<int>(lastChartMode) && out.timed >= 0 && std::isfinite(out.meanMs) && std::isfinite(out.deviationMs) && possible(out.habits);
    for (std::size_t i = 0; i < metricCount; ++i)
        good = good && std::isfinite(out.raw[i]) && out.raw[i] >= 0 && out.notes[i] >= 0 && out.rate[i] >= -1 && out.rate[i] <= 1.001;
    return good ? std::optional(out) : std::nullopt;
}

inline constexpr int fewestCharts = 3;   // below this there is no figure
inline constexpr int fewestLeaning = 5;  // below this a pattern is not called a strength or weakness
inline constexpr int fewestNotes = 20;   // of a pattern, for a chart to say something about it
inline constexpr int bestCharts = 20;    // the charts a skill is made of
inline constexpr double fall = 0.9;      // what each further one weighs against the one above it
inline constexpr double leastLean = 0.5; // percentage points

// The best `bestCharts` values, the higher ones weighing more. Empty with too few.
inline std::optional<double> bestMean(std::vector<double> values) {
    if (values.size() < static_cast<std::size_t>(fewestCharts)) return std::nullopt;
    std::sort(values.begin(), values.end(), std::greater<>());
    double sum = 0, weights = 0, weight = 1;
    for (std::size_t i = 0; i < std::min<std::size_t>(values.size(), bestCharts); ++i, weight *= fall) { sum += values[i] * weight; weights += weight; }
    return sum / weights;
}

inline bool says(const Play& play, Metric metric) {
    const auto i = static_cast<std::size_t>(metric);
    return metric != Metric::SofLan && play.rate[i] >= 0 && play.notes[i] >= fewestNotes;
}
inline double value(const Play& play, Metric metric) {
    const auto i = static_cast<std::size_t>(metric);
    return pattern::score(play.mode, metric, play.raw[i]) * std::max(0.0, play.rate[i]);
}
// One figure for a play: the measures of density follow the levels of known tables best (docs/PatternAnalysis.md).
inline double overall(const Play& play) {
    double sum = 0;
    for (const auto metric : {Metric::Notes, Metric::Peak, Metric::Complex, Metric::Stamina}) sum += value(play, metric);
    return sum / 4;
}

// How far something lies above (+) or below the accuracy of the same plays, in percentage points, one value a chart.
struct Lean {
    double mean{}, error{}; // and its standard error
    int charts{};
    bool known() const { return charts >= fewestLeaning; }
    bool clear() const { return known() && std::abs(mean) >= leastLean && std::abs(mean) > error * 2; }
};
inline Lean leanOf(const std::vector<double>& values) {
    Lean out;
    out.charts = static_cast<int>(values.size());
    if (values.size() < 2) { if (!values.empty()) out.mean = values[0]; return out; }
    const double n = out.charts;
    double spread = 0;
    for (const double value : values) out.mean += value / n;
    for (const double value : values) spread += (value - out.mean) * (value - out.mean);
    out.error = std::sqrt(spread / (n - 1) / n);
    return out;
}

struct Pattern {
    std::optional<double> skill; // 100 is the mode's reference
    std::optional<double> lean;  // percentage points above (+) or below the accuracy of the same plays
    double error{};              // the standard error of that
    int charts{};
};
struct Profile {
    std::optional<double> overall, accuracy, meanMs, deviationMs;
    int charts{};
    std::array<Pattern, metricCount> patterns{};
    std::vector<Metric> strengths, weaknesses; // clear ones only, the clearest first, three at most
    const Pattern& operator[](Metric metric) const { return patterns[static_cast<std::size_t>(metric)]; }
};

// One play per chart, all of one key mode.
inline Profile summarize(const std::vector<Play>& plays) {
    Profile out;
    out.charts = static_cast<int>(plays.size());
    std::vector<double> all;
    double accuracy = 0, timed = 0, sum = 0, squares = 0;
    for (const auto& play : plays) {
        all.push_back(overall(play));
        accuracy += std::max(0.0, play.rate[0]) * 100;
        timed += play.timed;
        sum += play.timed * play.meanMs;
        squares += play.timed * (play.deviationMs * play.deviationMs + play.meanMs * play.meanMs);
    }
    out.overall = bestMean(all);
    if (!plays.empty()) out.accuracy = accuracy / static_cast<double>(plays.size());
    if (timed > 0) { out.meanMs = sum / timed; out.deviationMs = std::sqrt(std::max(0.0, squares / timed - *out.meanMs * *out.meanMs)); }
    for (std::size_t i = 0; i < metricCount; ++i) {
        const auto metric = static_cast<Metric>(i);
        auto& pattern = out.patterns[i];
        std::vector<double> values, leans;
        for (const auto& play : plays) if (says(play, metric)) {
            values.push_back(value(play, metric));
            leans.push_back((play.rate[i] - play.rate[0]) * 100);
        }
        pattern.charts = static_cast<int>(values.size());
        pattern.skill = bestMean(values);
        // NOTES is the accuracy itself.
        if (metric == Metric::Notes || pattern.charts < fewestCharts) continue;
        const auto lean = leanOf(leans);
        pattern.lean = lean.mean;
        pattern.error = lean.error;
        if (lean.clear()) (lean.mean > 0 ? out.strengths : out.weaknesses).push_back(metric);
    }
    for (auto* list : {&out.strengths, &out.weaknesses}) {
        std::stable_sort(list->begin(), list->end(), [&](Metric a, Metric b) { return std::abs(*out[a].lean) > std::abs(*out[b].lean); });
        if (list->size() > 3) list->resize(3);
    }
    return out;
}

// ---- Table levels ----
struct Level {
    std::wstring name;
    int finished{}; // charts with a play that was not quit, or a clear
    int cleared{}, hard{};
    int quit{};     // charts that were only ever quit
};
enum class Reach { None, TooFew, Trying, Steady };
inline Reach reach(const Level& level) {
    if (!level.finished) return Reach::None;
    if (level.finished < fewestCharts) return Reach::TooFew;
    return level.cleared * 10 >= level.finished * 7 ? Reach::Steady : Reach::Trying;
}
// Levels without a figure ("!", "OLD CHARTS") have no place in the order.
inline bool ranked(const Level& level) { return std::any_of(level.name.begin(), level.name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; }); }
// In the table's order, easy to hard: the highest steady level, and the highest above it with a clear. -1: none.
struct Limits { int steady{-1}, highest{-1}; };
inline Limits limits(const std::vector<Level>& levels) {
    Limits out;
    for (int i = 0; i < static_cast<int>(levels.size()); ++i) {
        const auto& level = levels[static_cast<std::size_t>(i)];
        if (!ranked(level)) continue;
        if (reach(level) == Reach::Steady) out.steady = i;
        if (level.cleared) out.highest = i;
    }
    return out;
}

} // namespace bms::skill
