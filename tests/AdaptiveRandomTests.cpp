// The ADAPTIVE RANDOM engine (AdaptiveRandom.h): what it may never change, what it does with each weakness, and that
// the same input gives the same lanes. Charts are built here; nothing is read from disk.
#include "AdaptiveRandom.h"
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace bms;
using namespace bms::adaptive;

namespace {
int checks = 0;
void require(bool condition, const std::string& message) { ++checks; if (!condition) throw std::runtime_error(message); }

struct Builder {
    Chart chart;
    explicit Builder(ChartMode mode = ChartMode::SevenKey) { chart.mode = mode; chart.playable = true; }
    Builder& note(double time, int lane, double length = 0) {
        Note note;
        note.lane = lane; note.timeSeconds = time; note.lengthSeconds = length;
        note.sampleId = L"S" + std::to_wstring(chart.notes.size());
        chart.notes.push_back(note);
        return *this;
    }
};

Chart jacks(int count = 64) { Builder b; for (int i = 0; i < count; ++i) b.note(1 + i * 0.13, 1 + i / 8 % 2); return b.chart; }
Chart trills(int count = 96) { Builder b; for (int i = 0; i < count; ++i) b.note(1 + i * 0.1, i % 2 ? 3 : 2); return b.chart; }
Chart stairs(int count = 98, bool rising = true) { Builder b; for (int i = 0; i < count; ++i) b.note(1 + i * 0.1, rising ? 1 + i % 7 : 7 - i % 7); return b.chart; }
Chart leftHand(int count = 120) { Builder b; constexpr int keys[]{1, 3, 2, 1, 2, 3}; for (int i = 0; i < count; ++i) b.note(1 + i * 0.11, keys[i % 6]); return b.chart; }

// A busy chart of a mode: chords, streams, long notes, scratches, hidden sounds and mines, and valid by itself.
Chart mixed(ChartMode mode, unsigned seed, int rows = 400) {
    Builder b(mode);
    std::mt19937 random(seed);
    std::array<double, maxLanes> busy;
    busy.fill(-1);
    for (int r = 0; r < rows; ++r) {
        const double time = 1 + r * 0.1;
        std::vector<int> free;
        for (int side = 0; side < 2; ++side) {
            for (const int lane : laneOptionKeys(b.chart, side)) if (busy[static_cast<size_t>(lane)] < time - 1e-3) free.push_back(lane);
            if (const int scratch = laneOptionScratch(b.chart, side); scratch >= 0 && random() % 5 == 0) b.note(time, scratch);
        }
        for (size_t i = free.size(); i > 1; --i) std::swap(free[i - 1], free[random() % i]);
        const size_t count = std::min<size_t>(free.size(), random() % 4);
        for (size_t i = 0; i < count; ++i) {
            const double length = random() % 8 == 0 ? 0.1 * static_cast<double>(1 + random() % 6) : 0;
            b.note(time, free[i], length);
            busy[static_cast<size_t>(free[i])] = time + length;
        }
        if (count < free.size() && random() % 6 == 0) b.chart.mines.push_back({free[count], time, 5});
        if (count + 1 < free.size() && random() % 6 == 0) b.chart.invisible.push_back({free[count + 1], time + 0.05, L"H"});
    }
    return b.chart;
}

Chart arranged(Chart chart, const Result& result) { require(applyLaneArrangement(chart, result.lanes), "the lanes do not fit their chart"); return chart; }

bool isScratch(const Chart& chart, int lane) { return lane == laneOptionScratch(chart, 0) || lane == laneOptionScratch(chart, 1); }

// Everything but the lanes, and the rules lanes follow.
void sound(const Chart& before, const Chart& after, const std::string& name) {
    require(before.mode == after.mode && before.notes.size() == after.notes.size() && before.mines.size() == after.mines.size() &&
        before.invisible.size() == after.invisible.size(), name + ": a count changed");
    for (size_t i = 0; i < before.notes.size(); ++i) {
        const auto &a = before.notes[i], &b = after.notes[i];
        require(a.timeSeconds == b.timeSeconds && a.lengthSeconds == b.lengthSeconds && a.sampleId == b.sampleId && a.endSampleId == b.endSampleId && a.mode == b.mode, name + ": a note changed");
        require(isScratch(before, a.lane) == isScratch(after, b.lane) && (!isScratch(before, a.lane) || a.lane == b.lane), name + ": a scratch moved");
        if (hasScratch(before.mode)) require(a.lane / 8 == b.lane / 8, name + ": a note changed sides");
    }
    for (size_t i = 0; i < before.mines.size(); ++i) require(before.mines[i].timeSeconds == after.mines[i].timeSeconds && before.mines[i].damage == after.mines[i].damage, name + ": a mine changed");
    for (size_t i = 0; i < before.invisible.size(); ++i) require(before.invisible[i].timeSeconds == after.invisible[i].timeSeconds && before.invisible[i].sampleId == after.invisible[i].sampleId, name + ": a hidden sound changed");
    // Independent of the engine's own check: no two notes of a lane at once, and none inside a held one.
    std::array<std::vector<std::pair<double, double>>, maxLanes> lanes;
    for (const auto& note : after.notes) lanes[static_cast<size_t>(note.lane)].push_back({note.timeSeconds, note.timeSeconds + note.lengthSeconds});
    for (auto& lane : lanes) {
        std::sort(lane.begin(), lane.end());
        for (size_t i = 1; i < lane.size(); ++i) require(lane[i].first > lane[i - 1].first + 1e-6 && lane[i].first >= lane[i - 1].second - 1e-6, name + ": notes collide");
    }
    for (const auto& mine : after.mines) for (const auto& [start, end] : lanes[static_cast<size_t>(mine.lane)]) require(mine.timeSeconds < start - 1e-6 || mine.timeSeconds > end + 1e-6, name + ": a mine lies on a note");
}

int repeats(const Chart& chart, double within) { // of a lane
    std::array<double, maxLanes> last;
    last.fill(-1e9);
    int count = 0;
    for (const auto& note : chart.notes) { auto& at = last[static_cast<size_t>(note.lane)]; count += note.timeSeconds - at < within; at = note.timeSeconds; }
    return count;
}
int returns(const Chart& chart) { int count = 0; for (size_t i = 2; i < chart.notes.size(); ++i) count += chart.notes[i].lane == chart.notes[i - 2].lane && chart.notes[i].lane != chart.notes[i - 1].lane; return count; }
int steps(const Chart& chart, int direction) { int count = 0; for (size_t i = 2; i < chart.notes.size(); ++i) count += chart.notes[i].lane - chart.notes[i - 1].lane == direction && chart.notes[i - 1].lane - chart.notes[i - 2].lane == direction; return count; }
int onLeft(const Chart& chart) { int count = 0; for (const auto& note : chart.notes) count += note.lane >= 1 && note.lane <= 3; return count; }
int onLane(const Chart& chart, int lane) { int count = 0; for (const auto& note : chart.notes) count += note.lane == lane; return count; }

Profile weakAt(Factor factor) { Profile out; out.charts = 20; out.weakness[static_cast<size_t>(factor)] = 1; return out; }
Settings with(Mode mode, int strength = 100, int factors = allFactors) { return {mode, strength, factors}; }
constexpr int only(Factor factor) { return 1 << static_cast<int>(factor); }
constexpr std::array<bool, 2> both{true, true};

void patternTests() {
    const auto run = [](const Chart& chart, const Settings& settings, const Profile& profile) {
        const auto result = arrange(chart, both, settings, profile, 7);
        require(!result.fallback, "a simple chart fell back");
        auto out = arranged(chart, result);
        sound(chart, out, "patterns");
        return out;
    };
    const auto performance = with(Mode::Performance);
    const auto jack = jacks(), trill = trills(), stair = stairs(), left = leftHand();
    require(repeats(run(jack, performance, weakAt(Factor::Jack)), 0.2) * 4 < repeats(jack, 0.2), "jacks were not spread");
    require(returns(run(trill, performance, weakAt(Factor::Trill))) * 4 < returns(trill), "a trill was not spread");
    require(steps(run(stair, performance, weakAt(Factor::Stair)), 1) * 4 < steps(stair, 1), "a stair was not broken up");
    const auto hands = run(left, performance, weakAt(Factor::Hand));
    require(onLeft(left) == 120 && onLeft(hands) < 75 && onLeft(hands) > 30, "one hand kept its load");
    // A stair goes the easier way when only the direction matters.
    auto leftward = weakAt(Factor::Stair);
    leftward.stairs = -1;
    const auto turned = run(stair, performance, leftward);
    require(steps(turned, 1) < steps(stair, 1) / 4, "the harder direction stayed");

    Builder chords;
    for (int i = 0; i < 60; ++i) for (const int lane : {1, 2, 3}) chords.note(1 + i * 0.25, lane);
    const auto opened = run(chords.chart, performance, weakAt(Factor::Chord));
    require(onLeft(opened) < 150, "chords stayed in one hand");

    Builder lanes;
    for (int i = 0; i < 100; ++i) lanes.note(1 + i * 0.15, i % 2 ? 4 : 1 + i / 2 % 3);
    auto weakLane = weakAt(Factor::Lane);
    weakLane.lanes[4] = 1;
    require(onLane(run(lanes.chart, performance, weakLane), 4) * 2 < onLane(lanes.chart, 4), "the weak lane kept its notes");

    Builder scratch;
    for (int i = 0; i < 100; ++i) { if (i % 2 == 0) scratch.note(1 + i * 0.12, 0); scratch.note(1 + i * 0.12, 1 + i % 3); }
    require(onLeft(run(scratch.chart, performance, weakAt(Factor::Scratch))) < 60, "the scratch hand kept its keys");

    // A factor that is switched off does nothing by itself.
    require(onLane(run(lanes.chart, with(Mode::Performance, 100, only(Factor::Lane)), weakLane), 4) * 2 < onLane(lanes.chart, 4) &&
        onLane(run(lanes.chart, with(Mode::Performance, 100, only(Factor::Chord)), weakLane), 4) == onLane(lanes.chart, 4), "a factor that is off still worked");
    require(arrange(jack, both, with(Mode::Performance, 100, 0), weakAt(Factor::Jack), 7).moved == 0, "no factor, yet notes moved");

    // BALANCED stays closer to the chart than PERFORMANCE, TRAINING brings the weak pattern on.
    const auto busy = mixed(ChartMode::SevenKey, 5);
    const auto moved = [&](Mode mode) { return arrange(busy, both, with(mode), weakAt(Factor::Jack), 7).moved; };
    require(moved(Mode::Balanced) < moved(Mode::Performance), "BALANCED moved as much as PERFORMANCE");
    const auto count = [&](Mode mode) { return repeats(arranged(busy, arrange(busy, both, with(mode), weakAt(Factor::Jack), 7)), 0.2); };
    require(count(Mode::Training) > repeats(busy, 0.2) && count(Mode::Performance) < repeats(busy, 0.2), "TRAINING and PERFORMANCE pull the same way");
    // ... but never beyond what can be played: no quicker repeat than the chart has, and no endless one.
    Builder quick;
    for (int i = 0; i < 200; ++i) quick.note(1 + i * 0.06, 1 + i % 7);
    require(repeats(run(quick.chart, with(Mode::Training), weakAt(Factor::Jack)), fastestJack) == 0, "TRAINING made jacks no one can play");
    int longest = 0, chain = 0;
    const auto trained = run(stairs(200), with(Mode::Training), weakAt(Factor::Jack));
    for (size_t i = 1; i < trained.notes.size(); ++i) { chain = trained.notes[i].lane == trained.notes[i - 1].lane ? chain + 1 : 0; longest = std::max(longest, chain); }
    require(longest <= trainingRun, "TRAINING made an endless jack");
}

void safetyTests() {
    int fallbacks = 0, runs = 0;
    for (const auto mode : {ChartMode::FiveKey, ChartMode::SevenKey, ChartMode::TenKey, ChartMode::FourteenKey, ChartMode::PopnNine, ChartMode::FourKey,
             ChartMode::SixKey, ChartMode::EightKey, ChartMode::Keyboard24}) for (unsigned seed = 1; seed <= 3; ++seed) {
        const auto chart = mixed(mode, seed, 250);
        for (const auto kind : {Mode::Performance, Mode::Balanced, Mode::Training}) for (const int strength : {30, 100}) {
            const auto result = arrange(chart, both, with(kind, strength), seed == 1 ? Profile{} : weakAt(Factor::Trill), seed);
            sound(chart, arranged(chart, result), "mode " + std::to_string(static_cast<int>(mode)));
            fallbacks += result.fallback; ++runs;
            require(result.lanes == arrange(chart, both, with(kind, strength), seed == 1 ? Profile{} : weakAt(Factor::Trill), seed).lanes, "the same input gave other lanes");
        }
    }
    std::cout << "fallbacks: " << fallbacks << " of " << runs << '\n';
    require(fallbacks * 10 <= runs, "most charts fall back to the original");

    // Long notes on all keys but one: everything else has to go to the free one.
    Builder holds;
    for (int lane = 1; lane <= 6; ++lane) holds.note(1, lane, 5);
    for (int i = 0; i < 20; ++i) holds.note(1.2 + i * 0.2, 7);
    sound(holds.chart, arranged(holds.chart, arrange(holds.chart, both, with(Mode::Performance), {}, 3)), "holds");
    // A chart whose own notes overlap cannot be searched: it stays as it is.
    Builder broken;
    for (int lane = 1; lane <= 7; ++lane) broken.note(1, lane, 3);
    broken.note(2, 4);
    const auto kept = arrange(broken.chart, both, with(Mode::Performance), {}, 3);
    require(kept.fallback && kept.lanes == laneArrangementOf(broken.chart), "a broken chart was changed");
    auto endless = jacks();
    endless.notes[3].timeSeconds = std::numeric_limits<double>::quiet_NaN();
    require(arrange(endless, both, with(Mode::Performance), {}, 3).lanes == laneArrangementOf(endless), "a time that is no number was used");
    require(arrange(Builder().chart, both, with(Mode::Performance), {}, 3).moved == 0, "an empty chart");

    // Only the chosen side moves.
    const auto doubles = mixed(ChartMode::FourteenKey, 4);
    const auto right = arranged(doubles, arrange(doubles, {false, true}, with(Mode::Performance), {}, 3));
    bool rightMoved = false;
    for (size_t i = 0; i < doubles.notes.size(); ++i) {
        require(doubles.notes[i].lane >= 8 || doubles.notes[i].lane == right.notes[i].lane, "the other side moved");
        rightMoved |= doubles.notes[i].lane != right.notes[i].lane;
    }
    require(rightMoved, "the chosen side did not move");

    std::atomic_bool cancel{true};
    require(arrange(doubles, both, with(Mode::Performance), {}, 3, &cancel).moved == 0, "a cancelled search changed the chart");
}

void strengthTests() {
    for (const auto mode : {Mode::Performance, Mode::Balanced, Mode::Training}) {
        const auto chart = mixed(ChartMode::SevenKey, 9);
        const auto zero = arrange(chart, both, with(mode, 0), weakAt(Factor::Jack), 1);
        require(zero.lanes == laneArrangementOf(chart) && !zero.moved && !zero.fallback, "0 % changed the chart");
        const int little = arrange(chart, both, with(mode, 20), weakAt(Factor::Jack), 1).moved, all = arrange(chart, both, with(mode, 100), weakAt(Factor::Jack), 1).moved;
        require(little < all, "a low strength moves as much as the full one");
    }
}

skill::Play play(double rate, double jack, double leftLane) {
    skill::Play out;
    out.mode = ChartMode::SevenKey;
    for (size_t i = 0; i < pattern::metricCount; ++i) { out.raw[i] = 1; out.notes[i] = 100; out.rate[i] = rate; }
    out.rate[static_cast<size_t>(pattern::Metric::Jack)] = jack;
    out.timed = 1000; out.deviationMs = 12;
    for (int lane = 0; lane < 8; ++lane) {
        out.habits.lanes[static_cast<size_t>(lane)] = {100, 100 * (lane == 1 ? leftLane : rate)};
        out.habits.timing[static_cast<size_t>(lane)] = {100, 0, 100 * (lane == 6 ? 900.0 : 144.0)};
    }
    out.habits.rising = {50, 50 * (rate - 0.05)}; out.habits.falling = {50, 50 * rate};
    out.habits.gaps[0] = {50, 50 * (rate - 0.1)};
    out.habits.oneHand = {50, 50 * (rate - 0.04)};
    return out;
}

void profileTests() {
    std::vector<skill::Play> plays(4, play(0.9, 0.7, 0.6));
    const auto few = profileOf(plays);
    require(!few.known() && !few.anyWeakness() && few.lanes == std::array<double, maxLanes>{} && few.stairs == 0, "four charts named a weakness");
    require(weightsOf({}, few) == weightsOf({}, Profile{}), "four charts changed the weights");
    plays.push_back(play(0.9, 0.7, 0.6));
    const auto profile = profileOf(plays);
    const auto weak = [&](Factor factor) { return profile.weakness[static_cast<size_t>(factor)]; };
    require(profile.known() && weak(Factor::Jack) > 0.5 && weak(Factor::Hand) > 0 && weak(Factor::Lane) > 0 && weak(Factor::Trill) == 0 && weak(Factor::Scratch) == 0, "the weaknesses of a clear profile");
    require(profile.lanes[1] > 0 && profile.lanes[6] > 0 && profile.lanes[2] == 0, "weak lanes: by accuracy and by scatter");
    require(profile.stairs < 0 && profile.gaps[0] > 1 && profile.gaps[1] == 1, "the easier direction and the hard pace");
    // Plays that disagree name nothing.
    std::vector<skill::Play> mixedPlays;
    for (int i = 0; i < 6; ++i) mixedPlays.push_back(play(0.9, i % 2 ? 0.99 : 0.8, 0.9));
    require(profileOf(mixedPlays).weakness[static_cast<size_t>(Factor::Jack)] == 0, "plays that disagree named a weakness");
    const auto weights = weightsOf(with(Mode::Training), profile);
    require(weights[static_cast<size_t>(Factor::Jack)] < 0 && weights[static_cast<size_t>(Factor::Trill)] == 0, "TRAINING seeks what is not weak");

    // The habits of a play: all credit on the right, none on the left hand.
    auto chart = leftHand(60);
    for (int i = 0; i < 60; ++i) chart.notes.push_back([&] { auto note = chart.notes[static_cast<size_t>(i)]; note.timeSeconds += 20; note.lane += 4; return note; }());
    std::vector<float> credit(120, 1.0f);
    std::fill(credit.begin(), credit.begin() + 60, 0.0f);
    const auto habits = skill::habitsOf(chart, credit, PlayAnalysis{});
    require(habits.lanes[1].notes == 20 && habits.lanes[1].rate() == 0 && habits.lanes[5].rate() == 1 && habits.oneHand.notes > 80, "habits by lane and hand");
    require(habits.gaps[2].notes == 118 && habits.gaps[4].notes == 1, "habits by pace");
    const auto up = skill::habitsOf(stairs(70, true), std::vector<float>(70, 1.0f), PlayAnalysis{}), down = skill::habitsOf(stairs(70, false), std::vector<float>(70, 1.0f), PlayAnalysis{});
    require(up.rising.notes == 50 && up.falling.notes == 0 && down.falling.notes == 50 && down.rising.notes == 0, "the direction of stairs");
    auto stored = play(0.9, 0.7, 0.6);
    const auto read = skill::unpack(skill::pack(stored));
    require(read && read->habits.lanes[1].credit == stored.habits.lanes[1].credit && read->habits.timing[6].squaresMs == stored.habits.timing[6].squaresMs, "habits were not kept");
    stored.habits.oneHand.credit = -1;
    require(!skill::unpack(skill::pack(stored)), "impossible habits were read");
}

// The option itself leaves a chart alone, and a list for another chart is refused.
void arrangementTests() {
    const auto chart = mixed(ChartMode::SevenKey, 11);
    auto copy = chart;
    require(applyLaneOption(copy, LaneOption::Adaptive, 1).empty() && laneArrangementOf(copy) == laneArrangementOf(chart), "the lane option moved notes by itself");
    auto lanes = laneArrangementOf(chart);
    lanes.notes.pop_back();
    require(!applyLaneArrangement(copy, lanes), "a list that is too short was used");
    lanes = laneArrangementOf(chart);
    lanes.notes[0] = 'Z';
    require(!applyLaneArrangement(copy, lanes), "a lane the mode does not have was used");
    for (size_t i = 0; i < chart.notes.size(); ++i) if (chart.notes[i].lane == 0) { lanes = laneArrangementOf(chart); lanes.notes[i] = 'B'; break; }
    require(!applyLaneArrangement(copy, lanes) && laneArrangementOf(copy) == laneArrangementOf(chart), "a scratch became a key");
}

void timeTest() {
    const auto chart = mixed(ChartMode::FourteenKey, 3, 12000);
    const auto begin = std::chrono::steady_clock::now();
    const auto result = arrange(chart, both, with(Mode::Performance), {}, 1);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    std::cout << chart.notes.size() << " notes in " << ms << " ms, moved " << result.moved << (result.fallback ? ", fell back" : "") << '\n';
}
} // namespace

int main() {
    try {
        patternTests(); safetyTests(); strengthTests(); profileTests(); arrangementTests(); timeTest();
        std::cout << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAILED: " << error.what() << '\n'; return 1; }
}
