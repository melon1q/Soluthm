#pragma once
// Pattern analysis of a chart: what its notes ask of the player, as measured values (raw) and as scores against a
// reference for its key mode. It reads the notes' times and lanes only, so the chart may be the original or one that
// lane options have rearranged; the caller says which (PatternCache.h). No Win32, no globals, no file access.
#include "PatternAnalysisConfig.h"
#include <array>
#include <optional>
#include <vector>

namespace bms::pattern {

struct MetricResult {
    double raw{};                     // the measured value, in the unit docs/PatternAnalysis.md gives; never clamped
    double burst{}, sustained{};      // mean of the highest loads over about 4 s and about 30 s
    double average{};                 // mean load over the seconds that have notes
    double peak{};                    // the highest load of one window
    double activeSeconds{};           // time at half the burst load or more
    double longestSeconds{};          // the longest stretch of that
    double fastestMs{};               // 5th percentile of the pattern's intervals, 0 when it has none
    int count{};                      // notes (rows for CHORD) that were part of it
    int chain{};                      // the longest chain, for the patterns that have one
    static constexpr std::size_t curvePoints = 64;
    std::array<float, curvePoints> curve{}; // the load over the song, its highest in each part
};

struct Analysis {
    ChartMode mode{ChartMode::Unknown};
    int notes{};
    double seconds{};                 // first to last note
    // The densest 250, 500 and 1000 ms, in notes per second: the maximum and the 95th percentile.
    std::array<double, 3> densityMaximum{}, densityHigh{};
    double speedDistance{};           // SOF-LAN: mean distance from the main speed, in octaves
    int speedChanges{}, stops{};
    int branches{};                   // #RANDOM and #SWITCH blocks: this is one of several charts
    std::array<MetricResult, metricCount> metrics{};
    const MetricResult& operator[](Metric metric) const { return metrics[static_cast<std::size_t>(metric)]; }
    MetricResult& operator[](Metric metric) { return metrics[static_cast<std::size_t>(metric)]; }
};

// What each note put into each metric, by its index in Chart::notes, to weigh the judgements of a play by pattern.
// Several metrics may count one note. PEAK has the notes of the densest moments, COMPLEX and STAMINA the load around
// the note; SOF-LAN is about the scroll and has none.
using NoteLoads = std::vector<std::array<float, metricCount>>;

// Works in O(N log N) of the notes. Empty when the chart cannot be analysed: an unknown key mode, or notes with
// times that are not numbers or lie over six hours apart. A chart without notes gives all zeros.
std::optional<Analysis> analyze(const Chart& chart, NoteLoads* loads = nullptr);

// The share of each metric's load that a play got: credit is 0 to 1 for every note of the analysed chart. Empty for a
// metric without load.
using PlayedRates = std::array<std::optional<double>, metricCount>;
PlayedRates playedRates(const NoteLoads& loads, const std::vector<float>& credit);

// 100 is the mode's reference; there is no upper limit. Only drawing clamps.
double score(ChartMode mode, Metric metric, double raw);
inline double score(const Analysis& analysis, Metric metric) { return score(analysis.mode, metric, analysis[metric].raw); }

// Whether the mode has a turntable: a scratch, or the wheel of 24 keys. The others show TRILL in its place.
constexpr bool hasTurntable(ChartMode mode) { return hasScratch(mode) || mode == ChartMode::Keyboard24; }
// The eight radar axes of a mode, clockwise from the top.
constexpr std::array<Metric, 8> axes(ChartMode mode) {
    return {Metric::Notes, Metric::Peak, Metric::Chord, Metric::Jack, Metric::Anchor, Metric::Stair, Metric::Complex,
        hasTurntable(mode) ? Metric::Scratch : Metric::Trill};
}
// The measures beside the radar.
constexpr std::array<Metric, 5> extras(ChartMode mode) {
    return {hasTurntable(mode) ? Metric::Trill : Metric::LongNote, hasTurntable(mode) ? Metric::LongNote : Metric::Delay,
        hasTurntable(mode) ? Metric::Delay : Metric::Stamina, hasTurntable(mode) ? Metric::Stamina : Metric::SofLan, Metric::SofLan};
}
constexpr std::size_t extraCount(ChartMode mode) { return hasTurntable(mode) ? 5 : 4; }

constexpr const wchar_t* name(Metric metric) {
    constexpr const wchar_t* names[]{L"NOTES", L"PEAK", L"CHORD", L"JACK", L"ANCHOR", L"STAIR", L"COMPLEX", L"SCRATCH",
        L"TRILL", L"LN", L"DELAY", L"STAMINA", L"SOF-LAN"};
    return names[static_cast<std::size_t>(metric)];
}

} // namespace bms::pattern
