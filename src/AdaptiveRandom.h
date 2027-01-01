#pragma once
// ADAPTIVE RANDOM: lays the notes of a chart out for one player. The plays the skill profile has worked out say which
// patterns that player gets less of than the rest (profileOf). A beam search then goes through the chart once, before
// the song starts, and gives every key note a lane, weighing those patterns against staying close to the original.
//
// Only lanes change, and only among the keys of one side: the number of notes, their times, lengths and sounds and
// every scratch stay. What a note may never do (share a lane at one moment, lie inside a held long note) is not a
// cost but left out of the search. The same chart, settings, profile and seed give the same lanes: the work is
// limited by counting, never by the clock. No Win32, no files, no globals. See docs/AdaptiveRandom.md.
#include "LaneArrangement.h"
#include "SkillProfile.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace bms::adaptive {

// Written to replays. Raise it when the same input may give other lanes; replays keep their lanes either way.
inline constexpr int algorithmVersion = 1;

enum class Mode : int { Performance, Balanced, Training, Count };
// Saved in the settings by position: append only.
enum class Factor : int { Jack, Trill, Stair, Chord, Hand, Lane, Scratch, Count };
inline constexpr int modeCount = static_cast<int>(Mode::Count);
inline constexpr std::size_t factorCount = static_cast<std::size_t>(Factor::Count);
inline constexpr int allFactors = (1 << factorCount) - 1;
inline Mode modeFromInt(int value) noexcept { return value >= 0 && value < modeCount ? static_cast<Mode>(value) : Mode::Performance; }

struct Settings {
    Mode mode{Mode::Performance};
    int strength{70}; // percent; 0 keeps the original
    int factors{allFactors}; // a bit for each Factor
    bool uses(Factor factor) const noexcept { return factors >> static_cast<int>(factor) & 1; }
    bool operator==(const Settings&) const = default;
};

// ---- The player ----
struct Profile {
    int charts{};
    std::array<skill::Lean, factorCount> leans{}; // of Lane, its weakest lane
    // 0 to 1. Both stay 0 unless the lean is clear: a few plays name no weakness.
    std::array<double, factorCount> weakness{}, strength{};
    std::array<double, maxLanes> lanes{};       // how weak each lane is, 0 to 1
    std::array<double, skill::gapCount> gaps{1, 1, 1, 1, 1}; // how much a pattern weighs at that pace, 1 or more
    double stairs{};                            // the easier direction: up to 1 to the right, down to -1 to the left
    bool known() const noexcept { return charts >= skill::fewestLeaning; }
    bool anyWeakness() const noexcept { return std::any_of(weakness.begin(), weakness.end(), [](double x) { return x > 0; }); }
};

inline double severity(double lean) { return std::clamp(0.35 + 0.65 * (std::abs(lean) - skill::leastLean) / 8.0, 0.0, 1.0); }

// One play per chart, all of one key mode, as skill::summarize takes them.
inline Profile profileOf(const std::vector<skill::Play>& plays) {
    Profile out;
    out.charts = static_cast<int>(plays.size());
    const auto leaning = [&plays](auto&& tallyOf) {
        std::vector<double> leans;
        for (const auto& play : plays) {
            const skill::Tally& tally = tallyOf(play);
            if (tally.notes >= skill::fewestNotes) leans.push_back((tally.rate() - std::max(0.0, play.rate[0])) * 100);
        }
        return skill::leanOf(leans);
    };
    const auto set = [&out](Factor factor, const skill::Lean& lean) {
        const auto i = static_cast<std::size_t>(factor);
        out.leans[i] = lean;
        if (lean.clear()) (lean.mean < 0 ? out.weakness : out.strength)[i] = severity(lean.mean);
    };
    const auto ofMetric = [&](skill::Metric metric) {
        std::vector<double> leans;
        for (const auto& play : plays) if (skill::says(play, metric)) leans.push_back((play.rate[static_cast<std::size_t>(metric)] - play.rate[0]) * 100);
        return skill::leanOf(leans);
    };
    set(Factor::Jack, ofMetric(skill::Metric::Jack));
    set(Factor::Trill, ofMetric(skill::Metric::Trill));
    set(Factor::Chord, ofMetric(skill::Metric::Chord));
    set(Factor::Stair, ofMetric(skill::Metric::Stair));
    set(Factor::Hand, leaning([](const skill::Play& play) -> const skill::Tally& { return play.habits.oneHand; }));
    set(Factor::Scratch, leaning([](const skill::Play& play) -> const skill::Tally& { return play.habits.besideScratch; }));

    // A lane is weak by its accuracy, or by presses that scatter more than those of the other lanes.
    skill::Lean weakest;
    double most = 0;
    for (std::size_t lane = 0; lane < out.lanes.size(); ++lane) {
        const auto accuracy = leaning([lane](const skill::Play& play) -> const skill::Tally& { return play.habits.lanes[lane]; });
        std::vector<double> spread; // the lane's mean distance from 0 over that of the whole play, in ms
        for (const auto& play : plays) {
            const auto& timing = play.habits.timing[lane];
            if (timing.notes >= skill::fewestNotes)
                spread.push_back(std::sqrt(timing.squaresMs / timing.notes) - std::sqrt(play.deviationMs * play.deviationMs + play.meanMs * play.meanMs));
        }
        const auto scatter = skill::leanOf(spread);
        double weak = accuracy.clear() && accuracy.mean < 0 ? severity(accuracy.mean) : 0;
        if (scatter.clear() && scatter.mean > 1) weak = std::min(1.0, weak + std::min(0.5, scatter.mean / 16));
        out.lanes[lane] = weak;
        if (weak > most || (most == 0 && accuracy.known() && (!weakest.charts || accuracy.mean < weakest.mean))) { most = std::max(most, weak); weakest = accuracy; }
    }
    out.leans[static_cast<std::size_t>(Factor::Lane)] = weakest;
    out.weakness[static_cast<std::size_t>(Factor::Lane)] = most;

    for (std::size_t gap = 0; gap < out.gaps.size(); ++gap)
        if (const auto lean = leaning([gap](const skill::Play& play) -> const skill::Tally& { return play.habits.gaps[gap]; }); lean.clear() && lean.mean < 0)
            out.gaps[gap] = 1 + severity(lean.mean);
    std::vector<double> directions;
    for (const auto& play : plays) if (const auto &up = play.habits.rising, &down = play.habits.falling; up.notes >= skill::fewestNotes && down.notes >= skill::fewestNotes)
        directions.push_back((up.rate() - down.rate()) * 100);
    if (const auto lean = skill::leanOf(directions); lean.clear()) out.stairs = lean.mean > 0 ? severity(lean.mean) : -severity(lean.mean);
    return out;
}

// What each pattern costs in the search; below 0 it is sought (TRAINING).
inline std::array<double, factorCount> weightsOf(const Settings& settings, const Profile& profile) {
    std::array<double, factorCount> out{};
    // TRAINING goes for what the plays say is weak. While they say nothing, every chosen pattern counts alike.
    bool target = false;
    for (std::size_t i = 0; i < factorCount; ++i) target |= settings.uses(static_cast<Factor>(i)) && profile.weakness[i] > 0;
    for (std::size_t i = 0; i < factorCount; ++i) {
        if (!settings.uses(static_cast<Factor>(i))) continue;
        if (settings.mode != Mode::Training) out[i] = profile.weakness[i] > 0 ? 1 + 2 * profile.weakness[i] : 1 - 0.6 * profile.strength[i];
        else if (profile.weakness[i] > 0) out[i] = -(0.6 + 1.2 * profile.weakness[i]);
        else if (!target) out[i] = -0.3;
    }
    return out;
}

// ---- The search ----
struct Result {
    LaneArrangement lanes;
    int moved{};     // notes on another lane than in the chart
    bool fallback{}; // no usable arrangement was found: the lanes are the original ones
};

inline constexpr double sameMoment = 1e-6;
inline constexpr double fastestJack = 0.095;  // seconds: no note is given a quicker repeat than this, unless the chart has it there
inline constexpr double trainingJack = 0.120; // TRAINING seeks no quicker repeat
inline constexpr int trainingRun = 4;         // nor more of them in a row
inline constexpr double trainingLoad = 4.0;   // nor more than about 8 notes a second for one hand
inline constexpr std::size_t widestBeam = 24, narrowestBeam = 6, beamNotes = 160'000, mostNotes = 200'000;

namespace detail {
inline std::uint64_t mix(std::uint64_t x) noexcept { // splitmix64
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

class Side {
    static constexpr int mostKeys = 24;
    struct Item { int note, key; double end; bool held; };
    struct Row { double time; int first, count; std::uint32_t keys; double scratch, fade; }; // scratch: how close one is, 0 to 1; fade: of the loads since the last row
    struct State {
        double cost{};
        std::array<double, mostKeys> last{}, held{}; // the last press or release, and the end of a long note
        std::array<std::uint8_t, mostKeys> run{};    // rows in a row that used the key
        std::uint32_t row{}, back1{}, back2{}, back3{}; // the keys of this row and of the three before it
        std::array<double, 2> load{};                // of each hand, fading over half a second
        int highest{-1};                             // the key of the last note placed in this row
    };
    struct Step { std::uint8_t parent, key; };

    const Settings& settings_;
    const Profile& profile_;
    std::array<double, factorCount> weight_;
    std::uint64_t seed_;
    ChartMode mode_;
    std::vector<int> keys_;
    int count_;
    std::array<skill::Hand, mostKeys> hand_{};
    bool twoHands_{};
    std::vector<Item> items_;
    std::vector<Row> rows_;

    double weight(Factor factor) const { return weight_[static_cast<std::size_t>(factor)]; }
    static int sign(int x) { return (x > 0) - (x < 0); }

    // What placing this note on this key adds, patterns only.
    double pattern(const State& state, std::size_t r, int key) const {
        const auto k = static_cast<std::size_t>(key);
        const std::uint32_t bit = 1u << key;
        const double time = rows_[r].time, gap = time - state.last[k];
        const double since = r > 0 ? time - rows_[r - 1].time : 1e300, span = r > 1 ? time - rows_[r - 2].time : 1e300;
        const double pace = r > 0 ? profile_.gaps[skill::gapOf(since)] : 1;
        const auto hurry = [](double seconds) { return std::clamp((0.35 - seconds) / 0.25, 0.0, 1.0); };
        // A pattern TRAINING seeks is worth nothing where it would become more than practice.
        const bool sane = gap >= trainingJack && state.run[k] < trainingRun;
        double cost = 0;
        if (const double w = weight(Factor::Jack); w > 0 || sane) cost += w * 3 * pace * hurry(gap);
        // Back to the key of the row before last, more when that row's own key had come back too.
        if (state.back2 & bit && !(state.back1 & bit) && state.back1) {
            const double w = weight(Factor::Trill);
            if (w > 0 || sane) cost += w * pace * hurry(span / 2) * (state.back3 & state.back1 ? 1.6 : 0.8);
        }
        for (const int step : {1, -1}) {
            const int one = key - step, two = key - 2 * step;
            if (two < 0 || two >= count_ || !(state.back1 >> one & 1) || !(state.back2 >> two & 1)) continue;
            cost += weight(Factor::Stair) * pace * hurry(since) * (1 - 0.8 * profile_.stairs * step);
        }
        const auto hand = hand_[k];
        if (const double w = weight(Factor::Chord); w != 0 && state.row) {
            int beside = 0; // of this row, for the same hand
            for (auto rest = state.row; rest; rest &= rest - 1) beside += !twoHands_ || hand_[static_cast<std::size_t>(std::countr_zero(rest))] == hand;
            cost += w * (0.4 * beside + (key > 0 && state.row >> (key - 1) & 1 ? 0.15 : 0));
        }
        if (twoHands_ && hand != skill::Hand::Both) {
            const auto h = static_cast<std::size_t>(hand);
            const double fade = state.row ? 1 : rows_[r].fade, mine = state.load[h] * fade, other = state.load[1 - h] * fade;
            if (const double w = weight(Factor::Hand); w > 0 || mine < trainingLoad) cost += w * 0.35 * std::clamp(mine - other, -4.0, 4.0);
            if (hand == skill::Hand::Left && rows_[r].scratch > 0) cost += weight(Factor::Scratch) * 1.2 * rows_[r].scratch;
        } else if (twoHands_ && rows_[r].scratch > 0) cost += weight(Factor::Scratch) * 0.5 * rows_[r].scratch;
        return cost + weight(Factor::Lane) * 1.2 * profile_.lanes[static_cast<std::size_t>(keys_[k])];
    }

public:
    // The notes of one side, by time. Empty (usable() false) when there is nothing to arrange or a time is no number.
    Side(const Chart& chart, int side, const Settings& settings, const Profile& profile, std::uint64_t seed)
        : settings_(settings), profile_(profile), weight_(weightsOf(settings, profile)), seed_(mix(seed ^ static_cast<std::uint64_t>(side + 1))),
          mode_(chart.mode), keys_(laneOptionKeys(chart, side)), count_(static_cast<int>(keys_.size())) {
        if (count_ < 2 || count_ > mostKeys) return;
        for (int key = 0; key < count_; ++key) {
            hand_[static_cast<std::size_t>(key)] = skill::handOfKey(mode_, key, count_);
            twoHands_ |= hand_[static_cast<std::size_t>(key)] != skill::Hand::Both;
        }
        std::array<int, maxLanes> keyOf;
        keyOf.fill(-1);
        for (int key = 0; key < count_; ++key) keyOf[static_cast<std::size_t>(keys_[static_cast<std::size_t>(key)])] = key;
        const int scratch = laneOptionScratch(chart, side);
        std::vector<std::pair<double, double>> scratches;
        for (std::size_t i = 0; i < chart.notes.size(); ++i) {
            const auto& note = chart.notes[i];
            if (note.lane < 0 || note.lane >= maxLanes) continue;
            const double end = note.timeSeconds + (note.longNote() ? note.lengthSeconds : 0);
            if (!std::isfinite(note.timeSeconds) || !std::isfinite(end)) { items_.clear(); return; }
            if (note.lane == scratch) scratches.push_back({note.timeSeconds, end});
            if (const int key = keyOf[static_cast<std::size_t>(note.lane)]; key >= 0) items_.push_back({static_cast<int>(i), key, end, note.longNote()});
        }
        if (items_.size() > mostNotes) { items_.clear(); return; }
        const auto timeOf = [&chart](const Item& item) { return chart.notes[static_cast<std::size_t>(item.note)].timeSeconds; };
        std::stable_sort(items_.begin(), items_.end(), [&](const Item& a, const Item& b) { return timeOf(a) < timeOf(b); });
        std::sort(scratches.begin(), scratches.end());
        std::size_t passed = 0;
        double scratchEnd = -1e300; // of every scratch so far
        for (std::size_t i = 0; i < items_.size();) {
            Row row{timeOf(items_[i]), static_cast<int>(i), 0, 0, 0, rows_.empty() ? 1 : std::exp(-(timeOf(items_[i]) - rows_.back().time) / 0.5)};
            for (; i < items_.size() && timeOf(items_[i]) - row.time <= sameMoment; ++i) { ++row.count; row.keys |= 1u << items_[i].key; }
            std::stable_sort(items_.begin() + row.first, items_.begin() + static_cast<std::ptrdiff_t>(i), [](const Item& a, const Item& b) { return a.key < b.key; });
            for (; passed < scratches.size() && scratches[passed].first <= row.time; ++passed) scratchEnd = std::max(scratchEnd, scratches[passed].second);
            double away = row.time - scratchEnd; // below 0 while one is held
            if (passed < scratches.size()) away = std::min(away, scratches[passed].first - row.time);
            row.scratch = std::clamp(1 - std::max(0.0, away) / 0.2, 0.0, 1.0);
            rows_.push_back(row);
        }
    }
    bool usable() const { return !items_.empty(); }

    // The cheapest keys the beam finds, by item; with `fixed` only the original ones, to know their cost. Empty when a
    // row does not fit (overlapping notes in the chart itself) or the loading was cancelled.
    std::optional<std::pair<double, std::vector<int>>> search(double share, bool fixed, const std::atomic_bool* cancel) const {
        const std::size_t width = fixed ? 1 : std::clamp(beamNotes / std::max<std::size_t>(1, items_.size()), narrowestBeam, widestBeam);
        // How much staying put is worth beside the patterns: nearly everything at a low strength. BALANCED also
        // holds on to the way the notes move.
        const bool balanced = settings_.mode == Mode::Balanced, training = settings_.mode == Mode::Training;
        const double stay = 1.5 * (1 - share) + share * (balanced ? 0.5 : training ? 0.15 : 0.08);
        const double motion = share * (balanced ? 1.0 : training ? 0.2 : 0.1);
        std::vector<State> beam(1), next;
        beam[0].last.fill(-1e300);
        beam[0].held.fill(-1e300);
        next.reserve(width); beam.reserve(width);
        std::vector<Step> steps;
        steps.reserve(items_.size() * width);
        std::vector<std::size_t> starts;
        starts.reserve(items_.size());
        struct Choice { double cost; std::uint8_t parent, key; };
        std::vector<Choice> choices;
        choices.reserve(width * static_cast<std::size_t>(count_));
        std::array<double, mostKeys> original; // the last press or release on each key as the chart has it
        original.fill(-1e300);
        for (std::size_t r = 0; r < rows_.size(); ++r) {
            if (cancel && cancel->load(std::memory_order_relaxed)) return std::nullopt;
            const auto& row = rows_[r];
            const int lowest = r > 0 ? std::countr_zero(rows_[r - 1].keys) : 0;
            for (int n = 0; n < row.count; ++n) {
                const auto index = static_cast<std::size_t>(row.first + n);
                const auto& item = items_[index];
                const double quickest = std::min(fastestJack, row.time - original[static_cast<std::size_t>(item.key)]);
                choices.clear();
                for (std::size_t p = 0; p < beam.size(); ++p) {
                    const auto& state = beam[p];
                    int after = 0; // free keys right of the one being tried: the rest of the row needs them
                    for (int key = count_ - 1; key > state.highest; --key) {
                        const auto k = static_cast<std::size_t>(key);
                        if (state.held[k] > row.time + sameMoment) continue;
                        if (after++ < row.count - n - 1) continue;
                        if (fixed && key != item.key) continue;
                        double cost = state.cost + share * pattern(state, r, key);
                        if (key != item.key) cost += stay;
                        if (r > 0 && sign(key - std::countr_zero(state.back1)) != sign(item.key - lowest)) cost += motion;
                        if (const double gap = row.time - state.last[k]; gap < quickest - sameMoment) cost += 40 * (2 - gap / fastestJack);
                        // Too little to outweigh a pattern: it settles ties, by the seed.
                        cost += 0.03 * share * static_cast<double>(mix(seed_ ^ (static_cast<std::uint64_t>(index) << 8 | k)) >> 40) / 16777216.0;
                        choices.push_back({cost, static_cast<std::uint8_t>(p), static_cast<std::uint8_t>(key)});
                    }
                }
                if (choices.empty()) return std::nullopt;
                const auto keep = std::min(width, choices.size());
                std::partial_sort(choices.begin(), choices.begin() + static_cast<std::ptrdiff_t>(keep), choices.end(), [](const Choice& a, const Choice& b) {
                    return a.cost != b.cost ? a.cost < b.cost : a.parent != b.parent ? a.parent < b.parent : a.key < b.key;
                });
                starts.push_back(steps.size());
                next.clear();
                for (std::size_t c = 0; c < keep; ++c) {
                    const auto& choice = choices[c];
                    steps.push_back({choice.parent, choice.key});
                    auto& state = next.emplace_back(beam[choice.parent]);
                    const auto k = static_cast<std::size_t>(choice.key);
                    if (!state.row) for (auto& load : state.load) load *= row.fade;
                    state.cost = choice.cost;
                    state.last[k] = item.end;
                    if (item.held) state.held[k] = item.end;
                    state.row |= 1u << choice.key;
                    state.highest = choice.key;
                    ++state.run[k];
                    if (const auto hand = hand_[k]; hand == skill::Hand::Both) for (auto& load : state.load) load += 0.5;
                    else ++state.load[static_cast<std::size_t>(hand)];
                }
                beam.swap(next);
            }
            for (int n = 0; n < row.count; ++n) { const auto& item = items_[static_cast<std::size_t>(row.first + n)]; original[static_cast<std::size_t>(item.key)] = item.end; }
            for (auto& state : beam) {
                for (int key = 0; key < count_; ++key) if (!(state.row >> key & 1)) state.run[static_cast<std::size_t>(key)] = 0;
                state.back3 = state.back2; state.back2 = state.back1; state.back1 = std::exchange(state.row, 0);
                state.highest = -1;
            }
        }
        std::vector<int> out(items_.size());
        std::size_t at = 0; // the beam is sorted, the cheapest first
        for (std::size_t i = items_.size(); i-- > 0;) {
            const auto& step = steps[starts[i] + at];
            out[i] = step.key;
            at = step.parent;
        }
        return std::pair{beam[0].cost, std::move(out)};
    }

    // Writes the best keys into the list. False when there are none.
    bool arrange(double share, LaneArrangement& lanes, const std::atomic_bool* cancel) const {
        auto best = search(share, false, cancel);
        if (!best) return false;
        // The beam may drop the original on the way: it stays when nothing cheaper was found.
        if (const auto original = search(share, true, cancel); original && original->first <= best->first) return true;
        for (std::size_t i = 0; i < items_.size(); ++i)
            lanes.notes[static_cast<std::size_t>(items_[i].note)] = static_cast<char>('A' + keys_[static_cast<std::size_t>(best->second[i])]);
        return true;
    }
};

struct Conflicts { int overlaps{}, quickJacks{}, hiddenInHold{}, mines{}; };

// Counted in the same way for the original, which may have some of its own.
inline Conflicts conflictsOf(const Chart& chart, const LaneArrangement& lanes) {
    Conflicts out;
    struct Span { double start, end; };
    std::array<std::vector<Span>, maxLanes> spans;
    for (std::size_t i = 0; i < chart.notes.size(); ++i) {
        const auto& note = chart.notes[i];
        const int lane = lanes.notes[i] - 'A';
        if (lane < 0 || lane >= maxLanes) continue;
        spans[static_cast<std::size_t>(lane)].push_back({note.timeSeconds, note.timeSeconds + (note.longNote() ? note.lengthSeconds : 0)});
    }
    for (auto& lane : spans) {
        std::stable_sort(lane.begin(), lane.end(), [](const Span& a, const Span& b) { return a.start < b.start; });
        double end = -1e300, start = -1e300;
        for (const auto& span : lane) {
            if (span.start - start <= sameMoment || span.start < end - sameMoment) ++out.overlaps;
            else if (span.start - end < fastestJack - sameMoment) ++out.quickJacks;
            start = span.start;
            end = std::max(end, span.end);
        }
        // From here on, to look a moment up: the furthest end of all notes up to each.
        for (std::size_t i = 1; i < lane.size(); ++i) lane[i].end = std::max(lane[i].end, lane[i - 1].end);
    }
    const auto taken = [&spans](int lane, double time) {
        if (lane < 0 || lane >= maxLanes) return false;
        const auto& notes = spans[static_cast<std::size_t>(lane)];
        const auto after = std::upper_bound(notes.begin(), notes.end(), time + sameMoment, [](double t, const Span& span) { return t < span.start; });
        return after != notes.begin() && std::prev(after)->end >= time - sameMoment;
    };
    for (std::size_t i = 0; i < chart.invisible.size(); ++i) out.hiddenInHold += taken(lanes.invisible[i] - 'A', chart.invisible[i].timeSeconds);
    for (std::size_t i = 0; i < chart.mines.size(); ++i) out.mines += taken(lanes.mines[i] - 'A', chart.mines[i].timeSeconds);
    return out;
}

// Hidden key sounds and mines keep their lane unless a note has come to lie there; then the nearest free one.
inline void placeRest(const Chart& chart, int side, LaneArrangement& lanes) {
    const auto keys = laneOptionKeys(chart, side);
    struct Span { double start, end; };
    std::array<std::vector<Span>, maxLanes> spans;
    for (std::size_t i = 0; i < chart.notes.size(); ++i) {
        const auto& note = chart.notes[i];
        if (const int lane = lanes.notes[i] - 'A'; lane >= 0 && lane < maxLanes)
            spans[static_cast<std::size_t>(lane)].push_back({note.timeSeconds, note.timeSeconds + (note.longNote() ? note.lengthSeconds : 0)});
    }
    for (auto& lane : spans) {
        std::stable_sort(lane.begin(), lane.end(), [](const Span& a, const Span& b) { return a.start < b.start; });
        for (std::size_t i = 1; i < lane.size(); ++i) lane[i].end = std::max(lane[i].end, lane[i - 1].end);
    }
    const auto room = [&spans](int lane, double time) { // seconds to the nearest note of the lane
        const auto& notes = spans[static_cast<std::size_t>(lane)];
        const auto after = std::upper_bound(notes.begin(), notes.end(), time, [](double t, const Span& span) { return t < span.start; });
        double out = after == notes.end() ? 1e300 : after->start - time;
        if (after != notes.begin()) out = std::min(out, time - std::prev(after)->end);
        return out;
    };
    const auto place = [&](const auto& items, std::string& text, double wanted, bool alone) {
        std::array<double, maxLanes> used; // by another one of them at this moment
        used.fill(-1e300);
        for (std::size_t i = 0; i < items.size(); ++i) {
            const double time = items[i].timeSeconds;
            const auto from = std::find(keys.begin(), keys.end(), items[i].lane);
            if (from == keys.end() || !std::isfinite(time)) continue;
            int best = items[i].lane;
            const auto open = [&](int lane, double least) {
                return room(lane, time) > least && (!alone || std::abs(used[static_cast<std::size_t>(lane)] - time) > sameMoment);
            };
            for (const double least : {wanted, sameMoment}) {
                int nearest = 99;
                for (std::size_t k = 0; k < keys.size(); ++k) {
                    const int away = std::abs(static_cast<int>(k) - static_cast<int>(from - keys.begin()));
                    if (away < nearest && open(keys[k], least)) { nearest = away; best = keys[k]; }
                }
                if (nearest < 99) break;
            }
            text[i] = static_cast<char>('A' + best);
            used[static_cast<std::size_t>(best)] = time;
        }
    };
    place(chart.invisible, lanes.invisible, sameMoment, false);
    place(chart.mines, lanes.mines, 0.05, true);
}
} // namespace detail

// Lays out the chosen sides of a chart as its author (and the DP option) left it. Returns the original lanes when
// there is nothing to do, and with `fallback` when no usable arrangement came out.
inline Result arrange(const Chart& chart, std::array<bool, 2> sides, const Settings& settings, const Profile& profile, std::uint64_t seed,
                      const std::atomic_bool* cancel = nullptr) {
    Result out;
    const auto original = laneArrangementOf(chart);
    out.lanes = original;
    const double strength = std::clamp(settings.strength, 0, 100) / 100.0;
    if (strength <= 0 || !(settings.factors & allFactors) || chart.notes.empty()) return out;
    if (!validLaneText(original.notes) || !validLaneText(original.invisible) || !validLaneText(original.mines)) { out.fallback = true; return out; }
    const auto before = detail::conflictsOf(chart, original);
    // The second round has half the strength: milder, before giving up.
    for (const double share : {strength, strength / 2}) {
        auto lanes = original;
        bool good = true;
        for (int side = 0; side < 2 && good; ++side) {
            if (!sides[static_cast<std::size_t>(side)]) continue;
            const detail::Side search(chart, side, settings, profile, seed);
            if (search.usable()) good = search.arrange(share, lanes, cancel);
        }
        if (cancel && cancel->load(std::memory_order_relaxed)) break;
        if (!good) continue;
        if (lanes.notes != original.notes)
            for (int side = 0; side < 2; ++side) if (sides[static_cast<std::size_t>(side)]) detail::placeRest(chart, side, lanes);
        const auto after = detail::conflictsOf(chart, lanes);
        if (after.overlaps > before.overlaps || after.quickJacks > before.quickJacks || after.hiddenInHold > before.hiddenInHold ||
            after.mines > before.mines || !laneArrangementFits(chart, lanes)) continue;
        out.lanes = std::move(lanes);
        for (std::size_t i = 0; i < original.notes.size(); ++i) out.moved += out.lanes.notes[i] != original.notes[i];
        return out;
    }
    out.fallback = true;
    return out;
}

// What one play was given: made while the song loads, kept for a retry with the same lanes and for the replay.
struct Plan {
    Settings settings;
    std::array<bool, 2> sides{}; // the sides that play under the option
    Result result;
};

} // namespace bms::adaptive
