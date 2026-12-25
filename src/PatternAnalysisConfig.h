#pragma once
// Every weight, threshold and reference of the pattern analysis engine (PatternAnalysis.cpp). The formulas are in
// docs/PatternAnalysis.md. None of these numbers is a proven difficulty model: the references are fitted to a small
// set of charts, or only estimated where ModeProfile::basis says so.
// Changing a value that a stored result depends on changes engineFingerprint(), so old results are never read again.
// Raise engineVersion when the algorithm itself changes.
#include "BmsParser.h"
#include <array>
#include <bit>
#include <cstdint>

namespace bms::pattern {

inline constexpr int engineVersion = 1;

// Saved in the cache by position: append only (and raise engineVersion).
enum class Metric : int { Notes, Peak, Chord, Jack, Anchor, Stair, Complex, Scratch, Trill, LongNote, Delay, Stamina, SofLan, Count };
inline constexpr std::size_t metricCount = static_cast<std::size_t>(Metric::Count);

// Doubles only, so the whole table can be hashed. Seconds unless the name says otherwise.
struct Tuning {
    // Rows: notes this close are one simultaneous press. Later ones, up to delayMax, are a DELAY (a flam).
    double rowTolerance = 0.001, delayFull = 0.008, delayMax = 0.035;
    // Load over time: slots of `slot`, read through a window of `window`.
    double slot = 0.25, window = 1.0;
    // Aggregation: exponentially weighted mean of the highest loads, over about this long.
    double burstHorizon = 4, sustainHorizon = 30, burstShare = 0.4;
    // NOTES: burst, sustained and average share; the average is taken over at least minimumSeconds.
    double notesBurst = 0.25, notesSustain = 0.45, notesAverage = 0.30, minimumSeconds = 4;
    // PEAK: share of the 250 / 500 / 1000 ms windows, and of the maximum against the 95th percentile.
    double peak250 = 0.25, peak500 = 0.35, peak1000 = 0.40, peakMaximum = 0.4, peakPercentile = 0.95;
    // CHORD: (keys - 1)^size, more for a changed shape, by the time since the last chord.
    double chordSize = 1.2, chordChange = 0.35, chordLink = 0.5, chordInterval = 0.125, chordSpeed = 0.5;
    // JACK: the same lane in consecutive rows. Repeats with other rows between them count at jackInterposed.
    double jackMax = 0.35, jackInterval = 0.125, jackSpeed = 1.2, jackInterposed = 0.25, jackInterposedMax = 0.15;
    // How a repeat grows with the length of its chain: chainBase, up to chainBase + chainGain.
    double chainBase = 0.6, chainGain = 0.9, chainLength = 4;
    // ANCHOR: a steady repeat with other lanes between or beside it; companions that change count in full.
    double anchorMax = 0.4, anchorInterval = 0.2, anchorSpeed = 1.2, anchorSteady = 1.3, anchorSame = 0.05, anchorCompanion = 0.2;
    // STAIR and TRILL: notes in the chain before it counts in full, by the time between rows.
    double stairMax = 0.3, stairFull = 3, trillMax = 0.3, trillFull = 4, moveInterval = 0.1, moveSpeed = 0.5;
    // SCRATCH: by the time since the last one; each key within scratchNear adds; keys during a held scratch.
    double scratchInterval = 0.25, scratchSpeed = 0.8, scratchSlowest = 0.5, scratchNear = 0.1, scratchKey = 0.25, scratchHeldKey = 0.15;
    // LN: the hold itself, a judged release, and each key pressed while others are held.
    double holdBase = 0.5, holdRelease = 0.5, holdOverlap = 0.5;
    // COMPLEX: variety = share of unpatterned notes, of overlapping patterns and of changing rhythm; the load is the
    // density times variety^contrast. Without the contrast the axis hardly differs from NOTES.
    double complexFree = 0.50, complexOverlap = 0.35, complexRhythm = 0.15, complexContrast = 2, rhythmMax = 0.5, rhythmSimple = 0.5;
    // STAMINA: long windows over a long horizon.
    double staminaWindow = 4, staminaHorizon = 90;
    // SOF-LAN: mean distance from the main speed (octaves), speed changes and stops a minute.
    double soflanDistance = 1.0, soflanChange = 0.15, soflanStop = 0.15, soflanStep = 0.03;
    // The most any speed factor may reach, so that broken charts do not run away.
    double speedLimit = 4;
};
inline constexpr Tuning tuning{};

// How the references of a mode were set. Shown to the player with the scores.
//  Fitted: 7 keys, from charts of known level (docs/PatternAnalysis.md). Estimated: scaled from 7 keys by judgement,
//  as no charts of known level were at hand.
enum class Basis { Fitted, Estimated };

// score = 100 * (raw / reference)^curve. The loads of a pattern are its density times its intensity, so they spread
// over a far wider range than plain density: the square root brings them back. Not part of any cached value.
//                                              NOTES PEAK CHORD JACK ANCHOR STAIR COMPLEX SCR TRILL LN  DELAY STAM SOF
inline constexpr std::array<double, metricCount> curve{1, 1, 0.5, 0.5, 0.5, 0.5, 1, 0.5, 0.5, 0.5, 0.5, 1, 1};

// The raw value that scores 100, by mode: about what a 7 key chart of level 12 of the usual tables has.
struct ModeProfile {
    ChartMode mode;
    Basis basis;
    std::array<double, metricCount> reference;
};
//                                                          NOTES PEAK CHORD JACK ANCHOR STAIR COMPLEX SCR TRILL LN DELAY STAM SOF
inline constexpr std::array<double, metricCount> sevenKeyReference{16, 23.5, 14.5, 4, 4, 4.5, 8, 5, 4.5, 4, 4, 10.5, 1};
constexpr ModeProfile estimated(ChartMode mode, double all, double chord) {
    auto reference = sevenKeyReference;
    for (std::size_t i = 0; i < metricCount; ++i)
        if (const auto metric = static_cast<Metric>(i); metric != Metric::SofLan) reference[i] *= metric == Metric::Chord ? chord : all;
    return {mode, Basis::Estimated, reference};
}
inline constexpr ModeProfile profiles[]{
    {ChartMode::SevenKey, Basis::Fitted, sevenKeyReference},
    estimated(ChartMode::FiveKey, 0.75, 0.55),
    estimated(ChartMode::TenKey, 1.0, 1.1),
    estimated(ChartMode::FourteenKey, 1.15, 1.5),
    estimated(ChartMode::PopnNine, 0.95, 1.0),
    estimated(ChartMode::FourKey, 0.9, 0.5),
    estimated(ChartMode::SixKey, 1.0, 0.85),
    estimated(ChartMode::EightKey, 1.1, 1.1),
    estimated(ChartMode::Keyboard24, 1.2, 1.3),
};
constexpr const ModeProfile& profileOf(ChartMode mode) {
    for (const auto& profile : profiles) if (profile.mode == mode) return profile;
    return profiles[std::size(profiles) - 1]; // Unknown and Other are never analysed
}

// Changes with the version, the tuning and the references (COMPLEX weighs patterns by them): part of the cache key.
constexpr std::uint64_t engineFingerprint() {
    std::uint64_t hash = 14695981039346656037ull;
    const auto add = [&hash](std::uint64_t value) {
        for (int byte = 0; byte < 8; ++byte) { hash ^= (value >> (byte * 8)) & 0xff; hash *= 1099511628211ull; }
    };
    add(engineVersion);
    static_assert(sizeof(Tuning) % sizeof(double) == 0);
    for (const auto word : std::bit_cast<std::array<std::uint64_t, sizeof(Tuning) / sizeof(double)>>(tuning)) add(word);
    for (const auto& profile : profiles) {
        add(static_cast<std::uint64_t>(profile.mode));
        for (const double value : profile.reference) add(std::bit_cast<std::uint64_t>(value));
    }
    return hash;
}

} // namespace bms::pattern
