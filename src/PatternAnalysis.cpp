#include "PatternAnalysis.h"
#include "NoteDensity.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace bms::pattern {
namespace {

constexpr const Tuning& T = tuning;
constexpr std::uint32_t bit(int lane) { return 1u << lane; }

// Which lanes are keys, which are the turntable, and which belong to one hand's half of the controller.
struct Lanes {
    std::uint32_t keys{}, table{};
    std::array<std::uint32_t, 2> side{};
    explicit Lanes(ChartMode mode) {
        const auto range = [](int first, int count) { return ((1u << count) - 1) << first; };
        switch (mode) {
        case ChartMode::FiveKey: keys = range(1, 5); table = bit(0); break;
        case ChartMode::SevenKey: keys = range(1, 7); table = bit(0); break;
        case ChartMode::TenKey: keys = range(1, 5) | range(9, 5); table = bit(0) | bit(8); break;
        case ChartMode::FourteenKey: keys = range(1, 7) | range(9, 7); table = bit(0) | bit(8); break;
        case ChartMode::PopnNine: keys = range(0, 9); break;
        case ChartMode::Keyboard24: keys = range(0, 24); table = bit(24) | bit(25); break;
        default: keys = range(0, smallModeKeys(mode)); break;
        }
        const bool doubles = mode == ChartMode::TenKey || mode == ChartMode::FourteenKey;
        side = {doubles ? range(0, 8) : keys | table, doubles ? range(8, 8) : 0};
    }
    std::size_t hand(int lane) const { return side[0] & bit(lane) ? 0 : 1; }
    std::uint32_t sideOf(int lane) const { return side[hand(lane)]; }
};

struct Hit { double time, end; int lane, index; bool release; };
struct Row { double time; std::uint32_t mask; int first, count; };

// (interval / dt)^power, so 1 at the interval, more when faster.
double speed(double dt, double interval, double power) { return std::min(T.speedLimit, std::pow(interval / std::max(dt, 1e-4), power)); }
double chain(int length) { return T.chainBase + T.chainGain * (1 - std::exp(-(length - 1) / T.chainLength)); }
// How different two sets of lanes are: 0 the same, 1 nothing in common.
double distance(std::uint32_t a, std::uint32_t b) {
    const int all = std::popcount(a | b);
    return all ? 1.0 - static_cast<double>(std::popcount(a & b)) / all : 0;
}
template <class Do> void each(std::uint32_t mask, Do&& action) {
    for (; mask; mask &= mask - 1) action(std::countr_zero(mask));
}

double percentile(std::vector<double>& values, double share) { // reorders the values
    if (values.empty()) return 0;
    const auto at = values.begin() + static_cast<std::ptrdiff_t>(std::lround(share * static_cast<double>(values.size() - 1)));
    std::nth_element(values.begin(), at, values.end());
    return *at;
}

// The mean of the highest loads, each weighing less than the one above it: exp(-seconds ranked above / horizon).
// `sorted` is descending. A load held for the horizon counts 63 %, for three times as long 95 %.
double highest(const std::vector<float>& sorted, double horizon) {
    const double keep = std::exp(-T.slot / horizon);
    double sum = 0, weight = 1 - keep;
    for (const float value : sorted) {
        if (value <= 0 || weight < 1e-9) break;
        sum += value * weight;
        weight *= keep;
    }
    return sum;
}

class Engine {
    const Chart& chart_;
    NoteLoads* loads_;
    Lanes lanes_;
    Analysis out_;
    std::vector<Hit> hits_;
    std::vector<Row> rows_;
    double start_{};
    std::size_t slots_{};
    // Loads per slot: one line per metric, then the notes no pattern explains and the changes of rhythm.
    enum Extra : std::size_t { Free = metricCount, Rhythm, Rows, Channels };
    std::array<std::vector<float>, Channels> sums_;
    std::array<std::vector<double>, metricCount> intervals_;

    std::size_t slotOf(double time) const {
        // A microsecond of slack: a note on the edge of a slot must not change sides with the rounding of its time.
        return std::min(slots_ - 1, static_cast<std::size_t>(std::max(0.0, (time - start_ + 1e-6) / T.slot)));
    }
    void add(std::size_t channel, double time, double weight) { sums_[channel][slotOf(time)] += static_cast<float>(weight); }
    void give(Metric metric, const Hit& hit, double weight) {
        if (loads_) (*loads_)[static_cast<std::size_t>(hit.index)][static_cast<std::size_t>(metric)] += static_cast<float>(weight);
    }
    void add(Metric metric, const Hit& hit, double weight, double interval = 0, int length = 0) {
        const auto at = static_cast<std::size_t>(metric);
        add(at, hit.time, weight);
        give(metric, hit, weight);
        auto& result = out_[metric];
        ++result.count;
        result.chain = std::max(result.chain, length);
        if (interval > 0) intervals_[at].push_back(interval);
    }

    bool prepare() {
        const auto valid = lanes_.keys | lanes_.table;
        if (!lanes_.keys) return false;
        hits_.reserve(chart_.notes.size());
        for (std::size_t i = 0; i < chart_.notes.size(); ++i) {
            const auto& note = chart_.notes[i];
            if (note.lane < 0 || note.lane >= maxLanes || !(valid & bit(note.lane))) continue;
            if (!std::isfinite(note.timeSeconds) || !std::isfinite(note.lengthSeconds)) return false;
            hits_.push_back({note.timeSeconds, note.timeSeconds + (note.longNote() ? note.lengthSeconds : 0), note.lane, static_cast<int>(i),
                note.longNote() && note.mode != LongNoteMode::LN});
        }
        const auto earlier = [](const Hit& a, const Hit& b) { return a.time < b.time; };
        if (!std::is_sorted(hits_.begin(), hits_.end(), earlier)) std::stable_sort(hits_.begin(), hits_.end(), earlier);
        out_.notes = static_cast<int>(hits_.size());
        if (hits_.empty()) return true;
        start_ = hits_.front().time;
        out_.seconds = hits_.back().time - start_;
        if (!(out_.seconds < noteDensityMaxSeconds)) return false;
        slots_ = static_cast<std::size_t>(out_.seconds / T.slot) + 1;
        for (auto& line : sums_) line.assign(slots_, 0.0f);
        rows_.reserve(hits_.size());
        for (int i = 0; i < static_cast<int>(hits_.size()); ++i) {
            const auto& hit = hits_[static_cast<std::size_t>(i)];
            if (rows_.empty() || hit.time - rows_.back().time > T.rowTolerance) rows_.push_back({hit.time, 0, i, 0});
            rows_.back().mask |= bit(hit.lane);
            ++rows_.back().count;
        }
        return true;
    }

    // One pass over the rows, with what each lane did last. Constant work per lane and row.
    void scan() {
        struct Lane {
            double time = -1e300, gap{}, heldUntil = -1e300;
            int row = -10, step = -10, repeats{}, // its last row, and that row's number among those of its side
                anchor{}, up = 1, down = 1, stair = 1, trill = 1;
            std::uint32_t since{}, companions{}; // lanes seen after its last note; those between its last two
        };
        std::array<Lane, maxLanes> lane{};
        std::array<double, 2> lastTable{-1e300, -1e300};
        // JACK, STAIR and TRILL follow the rows in which a side has keys: neither the other side's notes nor a scratch
        // between two keys breaks them.
        struct Side { int step = -1; double time = -1e300, gap = 1e300; std::uint32_t before{}; };
        std::array<Side, 2> sides;
        double lastChord = -1e300;
        std::uint32_t lastChordKeys = 0, before = 0;
        for (int r = 0; r < static_cast<int>(rows_.size()); ++r) {
            const Row& row = rows_[static_cast<std::size_t>(r)];
            const double now = row.time, gap = r ? now - rows_[static_cast<std::size_t>(r - 1)].time : 1e300;
            const auto keys = row.mask & lanes_.keys;
            const int keyCount = std::popcount(keys);
            for (std::size_t s = 0; s < 2; ++s) if (keys & lanes_.side[s]) { ++sides[s].step; sides[s].gap = now - sides[s].time; sides[s].time = now; }
            for (auto& l : lane) l.since |= keys;
            std::uint32_t held = 0;
            for (int i = 0; i < maxLanes; ++i) if (lane[static_cast<std::size_t>(i)].heldUntil > now + T.rowTolerance) held |= bit(i);

            double chordLoad = 0;
            const double chordGap = now - lastChord;
            if (keyCount >= 2) {
                const bool linked = chordGap <= T.chordLink;
                chordLoad = std::pow(keyCount - 1, T.chordSize) * (1 + (linked ? T.chordChange * distance(keys, lastChordKeys) : 0)) *
                    speed(std::min(chordGap, T.chordLink), T.chordInterval, T.chordSpeed);
                lastChord = now;
                lastChordKeys = keys;
                auto& result = out_[Metric::Chord];
                ++result.count;
                result.chain = std::max(result.chain, keyCount);
                if (linked) intervals_[static_cast<std::size_t>(Metric::Chord)].push_back(chordGap);
            }
            add(Rows, now, 1);
            if (r >= 2 && gap <= T.rhythmMax) {
                const double earlier = rows_[static_cast<std::size_t>(r - 1)].time - rows_[static_cast<std::size_t>(r - 2)].time;
                if (earlier <= T.rhythmMax) {
                    const double ratio = std::abs(std::log2(gap / earlier)), whole = std::round(ratio);
                    if (ratio > 0.1) add(Rhythm, now, std::abs(ratio - whole) <= 0.1 ? T.rhythmSimple : 1.0);
                }
            }

            // The stair and trill chains read the previous row, so the new values are written after the whole row.
            struct Move { int up = 1, down = 1, stair = 1, trill = 1; };
            std::array<Move, maxLanes> moves{};
            each(keys, [&](int i) {
                auto& move = moves[static_cast<std::size_t>(i)];
                const auto& own = sides[lanes_.hand(i)];
                const auto near = own.before;
                if (near & bit(i)) return;
                if (own.gap <= T.stairMax) {
                    const auto from = [&](int other) { // a key next to it, in the last row and released by now
                        return other >= 0 && other < maxLanes && (near & bit(other)) && !(keys & bit(other));
                    };
                    if (from(i - 1)) { const auto& l = lane[static_cast<std::size_t>(i - 1)]; move.up = l.up + 1; move.stair = l.stair + 1; }
                    if (from(i + 1)) { const auto& l = lane[static_cast<std::size_t>(i + 1)]; move.down = l.down + 1; move.stair = std::max(move.stair, l.stair + 1); }
                }
                if (own.gap <= T.trillMax && near && lane[static_cast<std::size_t>(i)].step == own.step - 2) {
                    int best = 0;
                    each(near, [&](int other) { best = std::max(best, lane[static_cast<std::size_t>(other)].trill); });
                    move.trill = best + 1;
                }
            });

            // Stairs that run side by side in chords are one movement of the hand: the row counts as one for each side.
            std::array<int, 2> stairs{};
            each(keys, [&](int i) { const auto& move = moves[static_cast<std::size_t>(i)]; stairs[lanes_.hand(i)] += std::max(move.up, move.down) >= 3; });

            for (int n = row.first; n < row.first + row.count; ++n) {
                const Hit& hit = hits_[static_cast<std::size_t>(n)];
                const auto at = static_cast<std::size_t>(hit.lane);
                auto& l = lane[at];
                add(Metric::Notes, hit, 1);
                if (l.row == r) continue; // a second note on the lane at the same moment is only density
                const double dt = now - l.time;
                const auto side = lanes_.sideOf(hit.lane);
                const int heldBeside = std::popcount(held & side & lanes_.keys & ~bit(hit.lane));
                if (hit.end > hit.time) add(Metric::LongNote, hit, T.holdBase);
                if (hit.release) {
                    add(static_cast<std::size_t>(Metric::LongNote), std::min(hit.end, start_ + out_.seconds), T.holdRelease);
                    give(Metric::LongNote, hit, T.holdRelease);
                }
                if (lanes_.table & bit(hit.lane)) {
                    // Keys pressed together with it or just before or after, on its own side.
                    int near = 0;
                    for (int k = r; k >= 0 && now - rows_[static_cast<std::size_t>(k)].time <= T.scratchNear; --k)
                        near += std::popcount(rows_[static_cast<std::size_t>(k)].mask & lanes_.keys & side);
                    for (int k = r + 1; k < static_cast<int>(rows_.size()) && rows_[static_cast<std::size_t>(k)].time - now <= T.scratchNear; ++k)
                        near += std::popcount(rows_[static_cast<std::size_t>(k)].mask & lanes_.keys & side);
                    auto& last = lastTable[side == lanes_.side[0] ? 0 : 1];
                    const double since = now - last;
                    last = now;
                    add(Metric::Scratch, hit, std::max(T.scratchSlowest, speed(since, T.scratchInterval, T.scratchSpeed)) *
                        (1 + T.scratchKey * std::min(near, 4)), since <= 1 ? since : 0);
                } else {
                    if (chordLoad > 0) { // shared by its keys, so that the row adds up to the load of the chord
                        const double share = chordLoad / keyCount;
                        add(static_cast<std::size_t>(Metric::Chord), now, share);
                        give(Metric::Chord, hit, share);
                    }
                    bool explained = false;
                    const auto& own = sides[lanes_.hand(hit.lane)];
                    const bool consecutive = l.step == own.step - 1;
                    if (consecutive && dt <= T.jackMax) {
                        ++l.repeats;
                        add(Metric::Jack, hit, speed(dt, T.jackInterval, T.jackSpeed) * chain(l.repeats), dt, l.repeats + 1);
                        explained = true;
                    } else {
                        l.repeats = 0;
                        if (dt <= T.jackInterposedMax) {
                            const double load = T.jackInterposed * speed(dt, T.jackInterval, T.jackSpeed) * T.chainBase;
                            add(static_cast<std::size_t>(Metric::Jack), now, load);
                            give(Metric::Jack, hit, load);
                        }
                    }
                    const auto companions = l.since & side & lanes_.keys & ~bit(hit.lane);
                    if (dt <= T.anchorMax && companions) {
                        const bool steady = l.gap > 0 && std::max(dt / l.gap, l.gap / dt) <= T.anchorSteady;
                        l.anchor = steady ? l.anchor + 1 : 1;
                        if (l.anchor >= 2)
                            add(Metric::Anchor, hit, speed(dt, T.anchorInterval, T.anchorSpeed) * chain(l.anchor) *
                                (T.anchorSame + (1 - T.anchorSame) * distance(companions, l.companions)) *
                                (1 + T.anchorCompanion * (std::min(std::popcount(companions), 3) - 1)), dt, l.anchor + 1);
                    } else l.anchor = 0;
                    l.companions = companions;
                    l.gap = dt <= T.anchorMax ? dt : 0;
                    const auto& move = moves[at];
                    if (std::max(move.up, move.down) >= 3) {
                        add(Metric::Stair, hit, std::min(1.0, (move.stair - 2) / T.stairFull) * speed(own.gap, T.moveInterval, T.moveSpeed) / stairs[lanes_.hand(hit.lane)], own.gap, move.stair);
                        explained = true;
                    }
                    if (move.trill >= 3) {
                        add(Metric::Trill, hit, std::min(1.0, (move.trill - 2) / T.trillFull) * speed(own.gap, T.moveInterval, T.moveSpeed), own.gap, move.trill);
                        explained = true;
                    }
                    if (r && gap <= T.delayMax && before & lanes_.keys & ~bit(hit.lane)) add(Metric::Delay, hit, std::min(1.0, gap / T.delayFull), gap);
                    if (heldBeside) add(Metric::LongNote, hit, T.holdOverlap * std::min(heldBeside, 3));
                    if (held & side & lanes_.table) {
                        add(static_cast<std::size_t>(Metric::Scratch), now, T.scratchHeldKey);
                        give(Metric::Scratch, hit, T.scratchHeldKey);
                    }
                    if (!explained) add(Free, now, 1);
                    l.step = own.step;
                    l.up = move.up; l.down = move.down; l.stair = move.stair; l.trill = move.trill;
                }
                l.time = now;
                l.row = r;
                l.heldUntil = hit.end > hit.time ? hit.end : -1e300;
            }
            each(row.mask, [&](int i) { lane[static_cast<std::size_t>(i)].since = 0; });
            for (std::size_t s = 0; s < 2; ++s) if (keys & lanes_.side[s]) sides[s].before = keys & lanes_.side[s];
            before = keys;
        }
    }

    // The load per second around each slot: `window` seconds, the slot in the middle.
    std::vector<float> rate(const std::vector<float>& sums, double window) const {
        const auto width = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(window / T.slot)));
        std::vector<float> out(sums.size());
        double sum = 0;
        const std::size_t ahead = width / 2; // slots after it; the rest come before
        for (std::size_t i = 0; i < std::min(ahead, sums.size()); ++i) sum += sums[i];
        for (std::size_t i = 0; i < sums.size(); ++i) {
            if (i + ahead < sums.size()) sum += sums[i + ahead];
            if (i + ahead >= width) sum -= sums[i + ahead - width];
            out[i] = static_cast<float>(std::max(0.0, sum) / window);
        }
        return out;
    }

    void measure(MetricResult& result, const std::vector<float>& load, const std::vector<float>& density) const {
        std::vector<float> sorted;
        sorted.reserve(load.size());
        double total = 0;
        std::size_t playing = 0;
        for (std::size_t i = 0; i < load.size(); ++i) {
            if (load[i] > 1e-6f) sorted.push_back(load[i]);
            total += load[i];
            playing += density[i] > 0;
            auto& point = result.curve[i * MetricResult::curvePoints / load.size()];
            point = std::max(point, load[i]);
        }
        std::sort(sorted.begin(), sorted.end(), std::greater<>());
        result.peak = sorted.empty() ? 0 : sorted.front();
        result.burst = highest(sorted, T.burstHorizon);
        result.sustained = highest(sorted, T.sustainHorizon);
        result.average = total * T.slot / std::max(T.minimumSeconds, static_cast<double>(playing) * T.slot);
        result.raw = T.burstShare * result.burst + (1 - T.burstShare) * result.sustained;
        if (result.burst <= 0) return;
        double run = 0;
        for (const float value : load) {
            if (value >= result.burst / 2) { run += T.slot; result.activeSeconds += T.slot; } else run = 0;
            result.longestSeconds = std::max(result.longestSeconds, run);
        }
    }

    void density() {
        constexpr std::array<double, 3> windows{0.25, 0.5, 1.0};
        const std::array<double, 3> shares{T.peak250, T.peak500, T.peak1000};
        // Weighed by the time until the next note, so that a burst counts for its seconds and not for its many notes.
        std::vector<std::pair<double, double>> counts(hits_.size());
        double raw = 0;
        for (std::size_t w = 0; w < windows.size(); ++w) {
            std::size_t end = 0;
            for (std::size_t i = 0; i < hits_.size(); ++i) { // from each note on: the window its press opens
                while (end < hits_.size() && hits_[end].time < hits_[i].time + windows[w] - 1e-6) ++end;
                const double next = i + 1 < hits_.size() ? hits_[i + 1].time - hits_[i].time : windows[w];
                counts[i] = {static_cast<double>(end - i) / windows[w], std::min(next, windows[w])};
            }
            std::sort(counts.begin(), counts.end(), std::greater<>());
            out_.densityMaximum[w] = counts.front().first;
            double above = 0, total = 0;
            for (const auto& [count, time] : counts) total += time;
            for (const auto& [count, time] : counts) {
                out_.densityHigh[w] = count;
                if ((above += time) >= (1 - T.peakPercentile) * total) break;
            }
            if (loads_) for (std::size_t i = 0, to = 0, done = 0; i < hits_.size(); ++i) { // the notes of those windows
                while (to < hits_.size() && hits_[to].time < hits_[i].time + windows[w] - 1e-6) ++to;
                if (static_cast<double>(to - i) / windows[w] < out_.densityHigh[w]) continue;
                for (done = std::max(done, i); done < to; ++done) give(Metric::Peak, hits_[done], shares[w]);
            }
            raw += shares[w] * (T.peakMaximum * out_.densityMaximum[w] + (1 - T.peakMaximum) * out_.densityHigh[w]);
        }
        out_[Metric::Peak].raw = raw;
        out_[Metric::Peak].count = out_.notes;
    }

    void complexity(const std::array<std::vector<float>, metricCount>& rates, std::vector<float>& load) const {
        const auto free = rate(sums_[Free], T.window), rhythm = rate(sums_[Rhythm], T.window), rows = rate(sums_[Rows], T.window);
        const auto& notes = rates[static_cast<std::size_t>(Metric::Notes)];
        const auto& reference = profileOf(chart_.mode).reference;
        constexpr std::array patterns{Metric::Chord, Metric::Jack, Metric::Anchor, Metric::Stair, Metric::Trill, Metric::Scratch, Metric::LongNote};
        load.resize(notes.size());
        for (std::size_t i = 0; i < notes.size(); ++i) {
            if (notes[i] <= 0) continue;
            // How many patterns run at once, each against its own reference: 0 for one alone, 1 for three alike.
            double sum = 0, squares = 0;
            for (const auto metric : patterns) {
                const auto at = static_cast<std::size_t>(metric);
                const double x = std::min(1.5, rates[at][i] / reference[at]);
                sum += x;
                squares += x * x;
            }
            const double overlap = squares > 0 ? std::clamp((sum * sum / squares - 1) / 2, 0.0, 1.0) * std::min(1.0, sum) : 0;
            const double variety = T.complexFree * std::min(1.0f, free[i] / notes[i]) + T.complexOverlap * overlap +
                (rows[i] > 0 ? T.complexRhythm * std::min(1.0f, rhythm[i] / rows[i]) : 0);
            load[i] = static_cast<float>(notes[i] * std::pow(variety, T.complexContrast));
        }
    }

    // How the scroll moves away from its main speed. Constant changes of BPM count, whatever the notes do.
    void scroll() {
        auto& result = out_[Metric::SofLan];
        const double end = start_ + out_.seconds, minutes = std::max(T.minimumSeconds, out_.seconds) / 60;
        std::vector<std::pair<double, int>> speeds; // speed and the notes at it
        std::size_t next = 0;
        double current = 1;
        const auto& events = chart_.scroll;
        for (const auto& hit : hits_) {
            while (next < events.size() && events[next].timeSeconds <= hit.time + 1e-9) current = events[next++].speed;
            if (!std::isfinite(current)) current = 1;
            if (speeds.empty() || speeds.back().first != current) speeds.push_back({current, 0});
            ++speeds.back().second;
        }
        auto totals = speeds;
        std::sort(totals.begin(), totals.end());
        double main = 1;
        int most = 0;
        for (std::size_t i = 0; i < totals.size();) {
            int count = 0;
            const double value = totals[i].first;
            for (; i < totals.size() && totals[i].first == value; ++i) count += totals[i].second;
            if (value > 0 && count > most) { most = count; main = value; }
        }
        double sum = 0;
        for (const auto& [value, count] : speeds) sum += count * (value > 0 ? std::min(2.0, std::abs(std::log2(value / main))) : 2.0);
        out_.speedDistance = sum / out_.notes;
        double last = 0;
        for (const auto& event : events) {
            if (event.timeSeconds > end) break;
            if (event.speed == 0) continue; // a STOP, counted below
            if (event.timeSeconds > start_ && last != 0 && std::abs(event.speed - last) > T.soflanStep * std::abs(last)) ++out_.speedChanges;
            last = event.speed;
        }
        for (const auto& stop : chart_.stops) out_.stops += stop.timeSeconds >= start_ && stop.timeSeconds <= end && stop.value > 0;
        result.count = out_.speedChanges + out_.stops;
        result.raw = T.soflanDistance * out_.speedDistance + T.soflanChange * std::log2(1 + out_.speedChanges / minutes) +
            T.soflanStop * std::log2(1 + out_.stops / minutes);
    }

public:
    Engine(const Chart& chart, NoteLoads* loads) : chart_(chart), loads_(loads), lanes_(chart.mode) {}
    std::optional<Analysis> run() {
        out_.mode = chart_.mode;
        out_.branches = static_cast<int>(chart_.randomBranches.size());
        if (loads_) loads_->assign(chart_.notes.size(), {});
        if (!prepare()) return std::nullopt;
        if (hits_.empty()) return out_;
        scan();
        std::array<std::vector<float>, metricCount> rates;
        for (std::size_t m = 0; m < metricCount; ++m) rates[m] = rate(sums_[m], T.window);
        const auto& notes = rates[static_cast<std::size_t>(Metric::Notes)];
        rates[static_cast<std::size_t>(Metric::Peak)] = notes;
        rates[static_cast<std::size_t>(Metric::Stamina)] = rate(sums_[static_cast<std::size_t>(Metric::Notes)], T.staminaWindow);
        complexity(rates, rates[static_cast<std::size_t>(Metric::Complex)]);
        if (loads_) for (const auto& hit : hits_) {
            const auto at = slotOf(hit.time);
            if (notes[at] > 0) give(Metric::Complex, hit, rates[static_cast<std::size_t>(Metric::Complex)][at] / notes[at]);
            give(Metric::Stamina, hit, rates[static_cast<std::size_t>(Metric::Stamina)][at]);
        }
        for (std::size_t m = 0; m < metricCount; ++m) {
            auto& result = out_.metrics[m];
            if (static_cast<Metric>(m) != Metric::SofLan) measure(result, rates[m], notes);
            if (!intervals_[m].empty()) result.fastestMs = percentile(intervals_[m], 0.05) * 1000;
        }
        auto& total = out_[Metric::Notes];
        total.raw = T.notesBurst * total.burst + T.notesSustain * total.sustained + T.notesAverage * total.average;
        auto& stamina = out_[Metric::Stamina];
        auto sorted = rates[static_cast<std::size_t>(Metric::Stamina)];
        std::sort(sorted.begin(), sorted.end(), std::greater<>());
        stamina.raw = highest(sorted, T.staminaHorizon);
        stamina.count = out_.notes;
        out_[Metric::Complex].count = static_cast<int>(std::accumulate(sums_[Free].begin(), sums_[Free].end(), 0.0));
        density();
        scroll();
        return out_;
    }
};

} // namespace

PlayedRates playedRates(const NoteLoads& loads, const std::vector<float>& credit) {
    std::array<double, metricCount> all{}, got{};
    for (std::size_t i = 0; i < loads.size(); ++i) for (std::size_t m = 0; m < metricCount; ++m) {
        all[m] += loads[i][m];
        if (i < credit.size()) got[m] += static_cast<double>(loads[i][m]) * credit[i];
    }
    PlayedRates out;
    for (std::size_t m = 0; m < metricCount; ++m) if (all[m] > 0) out[m] = got[m] / all[m];
    return out;
}

std::optional<Analysis> analyze(const Chart& chart, NoteLoads* loads) { return Engine(chart, loads).run(); }

double score(ChartMode mode, Metric metric, double raw) {
    const auto at = static_cast<std::size_t>(metric);
    return std::isfinite(raw) && raw > 0 ? 100 * std::pow(raw / profileOf(mode).reference[at], curve[at]) : 0;
}

} // namespace bms::pattern
