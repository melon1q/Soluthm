#pragma once
// Note density of a chart as beatoraja's song information shows it (skin numbers 360-365), written from its
// documented behaviour. Counts go into one-second bins: a note or long-note start counts at its second, a
// CN / HCN end counts too, and every further second a long note is held counts one. Mines do not count.
#include "BmsParser.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bms {

struct NoteDensity { double peak{}, end{}, average{}; };

inline constexpr double noteDensityMaxSeconds = 6 * 60 * 60;

// The one-second bins behind it, for finding where a chart is busy or quiet. Empty without notes.
inline std::vector<int> noteDensityBins(const Chart& chart, long long* total = nullptr) {
    double last = 0;
    for (const auto& note : chart.notes) last = std::max(last, note.timeSeconds + std::max(0.0, note.lengthSeconds));
    if (chart.notes.empty() || !(last < noteDensityMaxSeconds)) return {};
    std::vector<int> bins(static_cast<std::size_t>(last) + 1);
    const auto bin = [&](double time) -> int& {
        return bins[std::min(bins.size() - 1, static_cast<std::size_t>(std::max(0.0, time)))];
    };
    long long notes = 0;
    for (const auto& note : chart.notes) {
        ++bin(note.timeSeconds);
        ++notes;
        if (!note.longNote()) continue;
        const auto first = static_cast<std::size_t>(std::max(0.0, note.timeSeconds));
        const auto lastHeld = std::min(bins.size() - 1, static_cast<std::size_t>(note.timeSeconds + note.lengthSeconds));
        for (auto second = first + 1; second <= lastHeld; ++second) ++bins[second];
        if (note.mode != LongNoteMode::LN) { ++bin(note.timeSeconds + note.lengthSeconds); ++notes; }
    }
    if (total) *total = notes;
    return bins;
}

inline NoteDensity noteDensity(const Chart& chart) {
    NoteDensity result;
    long long notes = 0;
    const auto bins = noteDensityBins(chart, &notes);
    if (bins.empty()) return result;
    result.peak = *std::max_element(bins.begin(), bins.end());
    // Average: the mean of the seconds that hold at least a quarter of the chart's mean, so long quiet parts
    // do not pull it down.
    const long long threshold = notes / static_cast<long long>(bins.size()) / 4;
    long long sum = 0, counted = 0;
    for (const int count : bins) if (count >= threshold) { sum += count; ++counted; }
    result.average = counted ? static_cast<double>(sum) / static_cast<double>(counted) : 0.0;
    // End: the busiest five-second stretch from where the notes left could still fill the gauge (TOTAL).
    std::size_t border = 0;
    if (chart.total > 0) {
        double left = static_cast<double>(notes) * (1.0 - 100.0 / chart.total);
        for (std::size_t second = 0; second < bins.size() && left > 0; ++second) {
            left -= bins[second];
            if (left <= 0) border = second;
        }
    }
    const std::size_t span = std::min<std::size_t>(5, bins.size() > border + 1 ? bins.size() - border - 1 : 0);
    if (!span) { result.end = border < bins.size() ? bins[border] : 0; return result; }
    for (std::size_t start = border; start + span <= bins.size(); ++start) {
        int window = 0;
        for (std::size_t i = 0; i < span; ++i) window += bins[start + i];
        result.end = std::max(result.end, static_cast<double>(window) / static_cast<double>(span));
    }
    return result;
}

} // namespace bms
