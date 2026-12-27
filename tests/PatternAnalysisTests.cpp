// Tests of the pattern analysis engine on charts made for one pattern each, and its cache.
//   --dump <list>   one line of raw values and scores per chart path in a text file (for fitting the references)
//   --bench <list>  time of parsing, analysis and the cache over those charts, and of very large synthetic charts
#include "PatternAnalysis.h"
#include "PatternCache.h"
#include "SkillProfile.h"
#include "ChartRules.h"
#include "LaneOption.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

// Every allocation of this program is counted, so --bench can tell what one analysis takes.
std::atomic<std::size_t> heldBytes{}, mostBytes{};
void* operator new(std::size_t size) {
    void* out = std::malloc(size ? size : 1);
    if (!out) throw std::bad_alloc();
    const auto held = heldBytes += _msize(out);
    if (held > mostBytes) mostBytes = held; // the bench runs on one thread
    return out;
}
void operator delete(void* memory) noexcept { if (memory) { heldBytes -= _msize(memory); std::free(memory); } }
void operator delete(void* memory, std::size_t) noexcept { operator delete(memory); }

namespace {
using namespace bms::pattern;
using bms::Chart;
using bms::ChartMode;
namespace fs = std::filesystem;
int checks = 0;

void require(bool good, const std::string& text) { ++checks; if (!good) throw std::runtime_error(text); }
std::string narrow(Metric metric) { std::string out; for (const wchar_t* c = name(metric); *c; ++c) out += static_cast<char>(*c); return out; }

// ---- Synthetic charts ----
struct Maker {
    Chart chart;
    explicit Maker(ChartMode mode = ChartMode::SevenKey) { chart.mode = mode; }
    Maker& note(double time, int lane, double length = 0, bms::LongNoteMode mode = bms::LongNoteMode::LN) {
        bms::Note n;
        n.lane = lane; n.timeSeconds = time; n.lengthSeconds = length; n.mode = mode;
        chart.notes.push_back(n);
        return *this;
    }
};
// A row of lanes every `gap` seconds for `seconds`, repeating the sequence.
Chart repeat(const std::vector<std::vector<int>>& rows, double gap, double seconds, ChartMode mode = ChartMode::SevenKey) {
    Maker out(mode);
    const int count = static_cast<int>(seconds / gap + 0.5);
    for (int i = 0; i < count; ++i) for (const int lane : rows[static_cast<std::size_t>(i) % rows.size()]) out.note(i * gap, lane);
    return out.chart;
}
const std::vector<std::vector<int>> jacks{{4}}, stairs{{1}, {2}, {3}, {4}, {5}, {6}, {7}, {6}, {5}, {4}, {3}, {2}}, trills{{2}, {5}},
    anchors{{1}, {3}, {1}, {5}, {1}, {2}, {1}, {6}, {1}, {4}, {1}, {7}}, chords{{1, 2}, {4, 5}, {6, 7}},
    scratches{{0, 3}, {5}, {0, 1}, {6}, {0, 4}, {2}}, mixed{{4}, {1}, {6}, {3}, {7}, {2}, {5}, {1}, {4}, {7}, {3}, {6}, {2}, {5}};

Analysis run(const Chart& chart, NoteLoads* loads = nullptr) {
    const auto out = analyze(chart, loads);
    require(out.has_value(), "a valid chart was refused");
    for (const auto& metric : out->metrics)
        require(std::isfinite(metric.raw) && metric.raw >= 0 && std::isfinite(metric.fastestMs), "a value is not a finite number");
    return *out;
}
double raw(const Chart& chart, Metric metric) { return run(chart)[metric].raw; }
void rises(const std::vector<double>& values, const std::string& text) {
    for (std::size_t i = 1; i < values.size(); ++i)
        require(values[i] > values[i - 1] * 1.01, text + ": step " + std::to_string(i) + " went from " + std::to_string(values[i - 1]) + " to " + std::to_string(values[i]));
}
bool close(double a, double b, double share = 1e-6) { return std::abs(a - b) <= share * std::max({1.0, std::abs(a), std::abs(b)}); }
void sameScores(const Analysis& a, const Analysis& b, const std::string& text, double share = 1e-6, bool scroll = true) {
    for (std::size_t m = 0; m < metricCount; ++m) {
        if (!scroll && static_cast<Metric>(m) == Metric::SofLan) continue;
        require(close(a.metrics[m].raw, b.metrics[m].raw, share), text + ": " + narrow(static_cast<Metric>(m)) + " " +
            std::to_string(a.metrics[m].raw) + " against " + std::to_string(b.metrics[m].raw));
    }
}

// ---- Tests ----
void strengthTests() {
    const struct { Metric metric; const std::vector<std::vector<int>>& rows; } patterns[]{
        {Metric::Jack, jacks}, {Metric::Stair, stairs}, {Metric::Trill, trills}, {Metric::Anchor, anchors}, {Metric::Chord, chords},
        {Metric::Scratch, scratches}, {Metric::Notes, mixed}, {Metric::Peak, mixed}, {Metric::Complex, mixed}, {Metric::Stamina, mixed}};
    for (const auto& [metric, rows] : patterns) {
        std::vector<double> faster, longer, more;
        for (const double gap : {0.2, 0.15, 0.11, 0.08}) faster.push_back(raw(repeat(rows, gap, 30), metric));
        rises(faster, narrow(metric) + " by speed");
        if (metric == Metric::Peak) continue; // the densest second is the same
        for (const double seconds : {4.0, 10.0, 25.0, 60.0}) longer.push_back(raw(repeat(rows, 0.12, seconds), metric));
        rises(longer, narrow(metric) + " by duration");
        // The same pattern in 1, 2, 4 of every 8 seconds of an otherwise slow chart.
        for (const int share : {1, 2, 4}) {
            Maker out;
            int at = 0;
            for (double time = 0; time < 64;) {
                const bool on = std::fmod(time, 8.0) < share;
                for (const int lane : rows[static_cast<std::size_t>(at++) % rows.size()]) out.note(time, lane);
                time += on ? 0.1 : 0.5;
            }
            more.push_back(raw(out.chart, metric));
        }
        rises(more, narrow(metric) + " by frequency");
    }
    std::vector<double> sizes, delays, holds;
    for (int size = 2; size <= 6; ++size) {
        std::vector<std::vector<int>> rows(2);
        for (int lane = 1; lane <= size; ++lane) { rows[0].push_back(lane); rows[1].push_back(8 - lane); }
        sizes.push_back(raw(repeat(rows, 0.25, 30), Metric::Chord));
    }
    rises(sizes, "CHORD by size");
    for (const int share : {0, 1, 2, 4}) { // of every four chords, how many are flams of 15 ms
        Maker out;
        for (int i = 0; i < 120; ++i) out.note(i * 0.25, 2).note(i * 0.25 + (i % 4 < share ? 0.015 : 0), 5);
        delays.push_back(raw(out.chart, Metric::Delay));
    }
    require(delays[0] == 0, "DELAY without a flam");
    rises({delays.begin() + 1, delays.end()}, "DELAY by frequency");
    for (const int held : {0, 1, 2}) { // keys played while that many long notes are held
        Maker out;
        for (int i = 0; i < 30; ++i) {
            for (int h = 0; h < held; ++h) out.note(i, 1 + h, 0.95);
            for (int k = 1; k < 8; ++k) out.note(i + k * 0.125, 4 + k % 4);
        }
        holds.push_back(raw(out.chart, Metric::LongNote));
    }
    require(holds[0] == 0, "LN without a long note");
    rises({holds.begin() + 1, holds.end()}, "LN by holds");
    Maker plain, charge;
    for (int i = 0; i < 40; ++i) { plain.note(i * 0.5, 1 + i % 7, 0.3); charge.note(i * 0.5, 1 + i % 7, 0.3, bms::LongNoteMode::CN); }
    require(raw(charge.chart, Metric::LongNote) > raw(plain.chart, Metric::LongNote) * 1.2, "a judged release adds nothing");
}

void selectivityTests() {
    const struct { Metric metric; const std::vector<std::vector<int>>& rows; } pure[]{
        {Metric::Jack, jacks}, {Metric::Stair, stairs}, {Metric::Trill, trills}, {Metric::Anchor, anchors}, {Metric::Chord, chords}, {Metric::Scratch, scratches}};
    for (const auto& [own, rows] : pure) {
        const auto result = run(repeat(rows, 0.1, 30));
        for (const auto other : {Metric::Chord, Metric::Jack, Metric::Anchor, Metric::Stair, Metric::Trill, Metric::Scratch, Metric::LongNote, Metric::Delay})
            if (other != own) require(score(result, own) > score(result, other) * 1.5, narrow(own) + " chart scores " + std::to_string(score(result, own)) +
                " but " + narrow(other) + " " + std::to_string(score(result, other)));
    }
    require(raw(repeat(jacks, 0.1, 30), Metric::Anchor) == 0, "a lone jack is no anchor");
    require(raw(repeat(jacks, 0.1, 30), Metric::Stair) == 0 && raw(repeat(trills, 0.1, 30), Metric::Stair) == 0, "a jack or a trill is no stair");
    require(raw(repeat({{1}, {2}}, 0.1, 30), Metric::Stair) == 0, "a trill of neighbours is no stair");
    require(raw(repeat(stairs, 0.1, 30), Metric::Jack) == 0, "a stair is no jack");
    // 7 of the left side and 1 of the right are not neighbours; nor are the two halves one hand's trill.
    const auto across = run(repeat({{6}, {7}, {9}, {10}}, 0.1, 30, ChartMode::FourteenKey));
    require(across[Metric::Stair].raw == 0, "a stair crossed the two sides");
    require(raw(repeat({{7}, {9}}, 0.1, 30, ChartMode::FourteenKey), Metric::Trill) == 0, "a trill crossed the two sides");
    // Notes of the other side between them, and scratches alone, do not break a side's pattern.
    const struct { Metric metric; std::vector<std::vector<int>> rows; } hands[]{{Metric::Jack, jacks}, {Metric::Stair, stairs}, {Metric::Trill, trills}};
    for (const auto& [metric, rows] : hands) {
        const double alone = raw(repeat(rows, 0.12, 30, ChartMode::FourteenKey), metric);
        Maker both(ChartMode::FourteenKey), turned, pair(ChartMode::FourteenKey);
        for (int i = 0; i < 250; ++i) for (const int lane : rows[static_cast<std::size_t>(i) % rows.size()]) {
            both.note(i * 0.12, lane).note(i * 0.12 + 0.06, 9 + i * 3 % 7);
            turned.note(i * 0.12, lane).note(i * 0.12 + 0.06, 0);
            pair.note(i * 0.12, lane).note(i * 0.12, lane + 8);
        }
        const auto same = [&](double value, const char* text) { require(value > alone * 0.95 && value < alone * 1.6, narrow(metric) + " " + text + ": " + std::to_string(value) + " against " + std::to_string(alone)); };
        same(raw(both.chart, metric), "with the other hand between");
        same(raw(turned.chart, metric), "with scratches between");
        require(close(raw(pair.chart, metric), alone * 2, 0.02), narrow(metric) + " of two hands at once is not twice that of one");
    }
    // The scratch and the wheel of 24 keys.
    require(raw(repeat({{24, 3}, {25}}, 0.2, 30, ChartMode::Keyboard24), Metric::Scratch) > 0, "the wheel is not counted");
    // Three stairs side by side are one movement.
    require(close(raw(repeat({{1, 3, 5}, {2, 4, 6}, {3, 5, 7}}, 0.1, 30), Metric::Stair), raw(repeat({{1}, {2}, {3}}, 0.1, 30), Metric::Stair), 0.35), "parallel stairs count once each");
    require(raw(repeat({{0}}, 0.1, 30), Metric::Jack) == 0, "repeated scratches are no jack");
    require(raw(repeat({{0}}, 0.1, 30, ChartMode::PopnNine), Metric::Jack) > 0, "lane 0 of 9 keys is a key");
    require(raw(repeat({{0, 3}, {5}}, 0.2, 30), Metric::Scratch) > raw(repeat({{0}, {5}}, 0.2, 30), Metric::Scratch), "keys with a scratch add nothing");
}

void balanceTests() {
    // Length alone: the same density for one, three and six minutes.
    const auto minute = run(repeat(mixed, 0.1, 60)), three = run(repeat(mixed, 0.1, 180)), six = run(repeat(mixed, 0.1, 360));
    for (const auto metric : {Metric::Notes, Metric::Peak, Metric::Complex}) {
        require(three[metric].raw < minute[metric].raw * 1.12, narrow(metric) + " grows with length alone");
        require(six[metric].raw < three[metric].raw * 1.02, narrow(metric) + " keeps growing with length");
    }
    // One dense second against dense throughout: PEAK sees the burst, NOTES and STAMINA the whole.
    Maker burst;
    int at = 0;
    for (double time = 0; time < 60; time += time >= 30 && time < 31 ? 0.05 : 0.4) burst.note(time, mixed[static_cast<std::size_t>(at++) % mixed.size()][0]);
    const auto spike = run(burst.chart), flat = run(repeat(mixed, 0.05, 60)), slow = run(repeat(mixed, 0.4, 60));
    require(spike[Metric::Peak].raw > slow[Metric::Peak].raw * 2, "PEAK misses a burst");
    require(spike[Metric::Peak].raw < flat[Metric::Peak].raw * 0.7, "one second counts as much as a minute");
    require(spike[Metric::Notes].raw < flat[Metric::Notes].raw * 0.35, "NOTES follows one second");
    require(spike[Metric::Stamina].raw < flat[Metric::Stamina].raw * 0.25, "STAMINA follows one second");
    // Irregular but slow is not complex.
    std::mt19937 random(7);
    Maker loose, even, dense;
    double time = 0;
    for (int i = 0; i < 180; ++i) {
        loose.note(time, 1 + static_cast<int>(random() % 7));
        time += 0.15 + 0.4 * (random() % 1000) / 1000.0;
    }
    for (int i = 0; i < 600; ++i) dense.note(i * 0.08, mixed[static_cast<std::size_t>(i) % mixed.size()][0]);
    require(raw(loose.chart, Metric::Complex) < raw(dense.chart, Metric::Complex) * 0.5, "a slow irregular chart is called complex");
    // Overlapping patterns are more complex than one of them at the same density.
    const auto overlap = repeat({{0, 1, 3}, {1}, {2}, {0, 3}, {4}, {4}, {5, 7}, {6}}, 0.1, 40), single = repeat(stairs, 0.1 * 8 / 12, 40);
    require(raw(overlap, Metric::Complex) > raw(single, Metric::Complex) * 1.5, "overlap adds nothing to COMPLEX");
}

void invariantTests() {
    std::mt19937 random(3);
    Maker maker;
    double time = 1;
    for (int i = 0; i < 900; ++i) {
        time += 0.06 * (1 + random() % 3);
        std::vector<int> lanes{0, 1, 2, 3, 4, 5, 6, 7};
        std::shuffle(lanes.begin(), lanes.end(), random);
        for (unsigned k = 0; k <= random() % 3; ++k) maker.note(time, lanes[k], lanes[k] && random() % 9 == 0 ? 0.05 : 0);
    }
    const auto& chart = maker.chart;
    const auto base = run(chart);
    auto later = chart;
    for (auto& note : later.notes) note.timeSeconds += 4; // whole seconds: the same slots
    sameScores(base, run(later), "moved in time", 1e-3);
    auto mirrored = chart;
    bms::applyLaneOption(mirrored, bms::LaneOption::Mirror, 0);
    sameScores(base, run(mirrored), "MIRROR", 1e-4);
    auto shuffled = chart;
    std::shuffle(shuffled.notes.begin(), shuffled.notes.end(), random);
    sameScores(base, run(shuffled), "unsorted notes", 1e-4);
    auto random7 = chart;
    bms::applyLaneOption(random7, bms::LaneOption::Random, 12345);
    const auto arranged = run(random7);
    require(close(arranged[Metric::Notes].raw, base[Metric::Notes].raw) && close(arranged[Metric::Peak].raw, base[Metric::Peak].raw) &&
        close(arranged[Metric::Jack].raw, base[Metric::Jack].raw, 1e-4), "RANDOM moves whole lanes: density and jacks stay");
    require(!close(arranged[Metric::Stair].raw, base[Metric::Stair].raw, 1e-3), "RANDOM left the stairs as they were");
    // The loads of the notes add up to what was counted.
    NoteLoads loads;
    const auto again = run(chart, &loads);
    double notes = 0;
    for (const auto& load : loads) notes += load[0];
    require(loads.size() == chart.notes.size() && notes == again.notes, "note loads do not match the notes");
    require(pack(again) == pack(run(chart)), "asking for the loads changed the analysis");
    // A play that hits everything gets all of the load, half of each note half of it, and none of it nothing.
    for (const float credit : {1.0f, 0.5f, 0.0f}) {
        const auto rates = playedRates(loads, std::vector<float>(chart.notes.size(), credit));
        for (std::size_t m = 0; m < metricCount; ++m) {
            const auto metric = static_cast<Metric>(m);
            require(metric == Metric::SofLan || rates[m].has_value() == (again[metric].raw > 0), narrow(metric) + ": load and raw value disagree");
            require(!rates[m] || close(*rates[m], credit, 1e-5), narrow(metric) + ": rate of an even play");
        }
    }
    // Only the pattern whose notes are missed loses: jacks on one half, stairs on the other.
    {
        Maker two;
        for (int i = 0; i < 60; ++i) two.note(i * 0.15, 4).note(20 + i * 0.1, 1 + i % 7);
        std::sort(two.chart.notes.begin(), two.chart.notes.end(), [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; });
        std::vector<float> credit;
        for (const auto& note : two.chart.notes) credit.push_back(note.timeSeconds < 15 ? 0.0f : 1.0f);
        run(two.chart, &loads);
        const auto rates = playedRates(loads, credit);
        const auto rate = [&](Metric m) { return rates[static_cast<std::size_t>(m)].value_or(-1); };
        require(rate(Metric::Jack) == 0 && rate(Metric::Stair) == 1 && close(rate(Metric::Notes), 0.5), "misses are not credited to their pattern");
    }
}

void write(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }
Chart parse(const fs::path& file, const std::string& text) {
    write(file, text);
    auto chart = originalChart(file);
    require(!chart.notes.empty(), "the test chart has no notes");
    return chart;
}
// BPM changes and STOP go through the real parser.
void timingTests(const fs::path& folder) {
    // Sixteen slots a measure and seven keys. half: the same notes, with every measure cut in two.
    const auto lines = [](int from, int to, bool half) {
        std::string out;
        char line[128];
        const char* channels[]{"11", "12", "13", "14", "15", "18", "19"};
        for (int m = from; m <= to; ++m) for (int k = 0; k < 7; ++k) {
            std::string whole(32, '0');
            for (int slot = k; slot < 16; slot += 5 + (k + m) % 3) { whole[static_cast<std::size_t>(slot) * 2 + 1] = 'A'; }
            if (!half) { sprintf_s(line, "#%03d%s:%s\n", m, channels[k], whole.c_str()); out += line; }
            else for (int part = 0; part < 2; ++part) {
                const int measure = from + (m - from) * 2 + part;
                sprintf_s(line, "#%03d%s:%s\n", measure, channels[k], whole.substr(static_cast<std::size_t>(part) * 16, 16).c_str());
                out += line;
            }
        }
        return out;
    };
    const std::string head = "#PLAYER 1\n#TITLE t\n#WAV0A a.wav\n#STOP01 192\n#BPM01 300\n";
    const auto normal = parse(folder / L"even.bms", head + "#BPM 150\n" + lines(1, 20, false));
    // One beat a measure at 75 BPM lasts as long as half a measure at 150 BPM.
    std::string slow = head + "#BPM 75\n";
    for (int m = 1; m <= 40; ++m) { char line[32]; sprintf_s(line, "#%03d02:0.25\n", m); slow += line; }
    const auto rewritten = parse(folder / L"half.bms", slow + lines(1, 20, true));
    require(normal.notes.size() == rewritten.notes.size(), "the two notations differ in notes");
    sameScores(run(normal), run(rewritten), "another BPM notation of the same times", 1e-3);

    const auto stopped = parse(folder / L"stop.bms", head + "#BPM 150\n#01009:01\n" + lines(1, 20, false));
    const auto base = run(normal), halted = run(stopped);
    require(stopped.stops.size() == 1 && halted.stops == 1, "the STOP is not seen");
    require(close(halted.seconds, base.seconds + 1.6, 1e-3), "a STOP of a measure at 150 BPM lasts 1.6 s");
    require(halted[Metric::SofLan].raw > base[Metric::SofLan].raw && base[Metric::SofLan].raw == 0, "SOF-LAN misses the STOP");
    require(close(halted[Metric::Peak].raw, base[Metric::Peak].raw, 0.03), "a STOP changed the densest moments");

    const auto faster = parse(folder / L"fast.bms", head + "#BPM 150\n#01108:01\n" + lines(1, 20, false));
    const auto doubled = run(faster);
    require(doubled[Metric::Peak].raw > base[Metric::Peak].raw * 1.5, "double BPM halves the intervals");
    require(doubled.speedChanges == 1 && doubled[Metric::SofLan].raw > 0.3, "SOF-LAN misses the BPM change");

    // The original analysis of a #RANDOM chart does not depend on where the file is or when it is read.
    const std::string branches = head + "#BPM 150\n#RANDOM 4\n#IF 1\n" + lines(1, 4, false) + "#ENDIF\n#IF 2\n" + lines(1, 8, false) +
        "#ENDIF\n#IF 3\n" + lines(1, 12, false) + "#ENDIF\n#IF 4\n" + lines(1, 16, false) + "#ENDIF\n";
    fs::create_directories(folder / L"other");
    sameScores(run(parse(folder / L"random.bms", branches)), run(parse(folder / L"other" / L"copy.bms", branches)), "#RANDOM by folder");
}

void edgeTests() {
    for (int mode = 0; mode <= static_cast<int>(bms::lastChartMode); ++mode) {
        Chart empty;
        empty.mode = static_cast<ChartMode>(mode);
        const auto result = analyze(empty);
        const bool known = empty.mode != ChartMode::Unknown && empty.mode != ChartMode::Other;
        require(result.has_value() == known, "mode " + std::to_string(mode) + " accepted wrongly");
        if (!known) continue;
        for (const auto& metric : result->metrics) require(metric.raw == 0 && metric.count == 0, "an empty chart has a value");
        std::array<bool, metricCount> seen{};
        for (const auto axis : axes(empty.mode)) seen[static_cast<std::size_t>(axis)] = true;
        for (std::size_t i = 0; i < extraCount(empty.mode); ++i) {
            require(!seen[static_cast<std::size_t>(extras(empty.mode)[i])], "a metric is shown twice");
            seen[static_cast<std::size_t>(extras(empty.mode)[i])] = true;
        }
        require(std::count(seen.begin(), seen.end(), true) == (hasTurntable(empty.mode) ? 13 : 12), "a metric is not shown");
    }
    const auto one = run(Maker().note(0, 1).chart), two = run(Maker().note(0, 1).note(0.05, 1).chart), row = run(Maker().note(5, 1).note(5, 3).note(5, 5).chart);
    for (const auto* result : {&one, &two, &row})
        for (std::size_t m = 0; m < metricCount; ++m)
            require(score(ChartMode::SevenKey, static_cast<Metric>(m), result->metrics[m].raw) < 60, "a chart of three notes or fewer scores high in " + narrow(static_cast<Metric>(m)));
    require(!analyze(Maker().note(0, 1).note(std::numeric_limits<double>::quiet_NaN(), 2).chart), "a time that is no number was accepted");
    require(!analyze(Maker().note(0, 1).note(1e9, 2).chart), "a chart of thirty years was accepted");
    require(run(Maker().note(0, 1).note(1, 99).note(2, -4).chart).notes == 1, "a lane outside the mode was counted");
    const auto extreme = run(repeat({{1, 2, 3, 4, 5, 6, 7}}, 0.01, 20));
    require(score(extreme, Metric::Notes) > 200, "scores are capped");
}

void cacheTests(const fs::path& folder) {
    const auto file = folder / L"pattern-cache.sqlite";
    const auto original = run(repeat(mixed, 0.1, 30)), played = run(repeat(stairs, 0.1, 30));
    const CacheKey key{L"sha256:테스트", {}}, layout{L"sha256:테스트", 42};
    {
        Cache cache(3);
        require(cache.open(file) && !cache.load(key), "a new cache has a result");
        require(cache.save(key, original) && cache.save(layout, played), "saving failed");
        sameScores(*cache.load(key), original, "cached original", 0);
        sameScores(*cache.load(layout), played, "cached arrangement", 0);
        require(cache.load(key)->metrics[0].curve == original.metrics[0].curve && cache.load(key)->mode == original.mode, "the cache lost the curve or the mode");
        require(cache.save(key, original) && cache.rows() == 2, "saving twice made two rows");
        for (int i = 0; i < 5; ++i) cache.save({L"sha256:" + std::to_wstring(i), {}}, original);
        require(cache.rows() == 3 && cache.load({L"sha256:4", {}}) && !cache.load(key), "the row limit does not hold");
        require(!cache.load({L"sha256:4", {}}, engineFingerprint() + 1), "a result of another engine was read");
    }
    {
        Cache cache;
        require(cache.open(file, engineFingerprint() + 1) && cache.rows() == 0, "results of another engine were kept");
    }
    write(folder / L"broken.sqlite", std::string(5000, 'x'));
    Cache cache;
    require(cache.open(folder / L"broken.sqlite") && cache.save(key, original) && cache.load(key), "a broken cache file was not replaced");
    auto data = pack(original);
    require(unpack(data.data(), data.size()).has_value() && !unpack(data.data(), data.size() - 1), "size of a result is not checked");
    const double bad = std::numeric_limits<double>::quiet_NaN();
    std::memcpy(data.data() + 8, &bad, sizeof bad);
    require(!unpack(data.data(), data.size()), "a value that is no number was read");
}

void skillTests(const fs::path& folder) {
    using namespace bms::skill;
    const auto at = [](Metric metric) { return static_cast<std::size_t>(metric); };
    // A play of a chart that scores `level` everywhere: `rate` in general, `jack` on its jacks.
    const auto play = [&](double level, double rate, double jack) {
        bms::skill::Play out;
        out.mode = ChartMode::SevenKey;
        for (std::size_t i = 0; i < metricCount; ++i) { out.raw[i] = sevenKeyReference[i] * std::pow(level / 100, 1 / curve[i]); out.notes[i] = 100; out.rate[i] = rate; }
        out.rate[at(Metric::Jack)] = jack;
        out.timed = 100; out.meanMs = -5; out.deviationMs = 10;
        return out;
    };
    const auto close = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    require(!summarize({}).overall && !summarize({}).accuracy && !summarize({}).meanMs, "a profile of nothing has figures");
    std::vector<bms::skill::Play> plays{play(100, 0.9, 0.8), play(100, 0.9, 0.8)};
    require(!summarize(plays).overall && summarize(plays).weaknesses.empty(), "two charts were enough for a skill");
    plays.push_back(play(100, 0.9, 0.81));
    require(summarize(plays).overall && summarize(plays)[Metric::Jack].lean && summarize(plays).weaknesses.empty(), "three charts made a weakness");
    for (int i = 0; i < 2; ++i) plays.push_back(play(100, 0.9, 0.81));
    auto profile = summarize(plays);
    require(close(*profile.overall, 90) && close(*profile.accuracy, 90) && close(*profile.meanMs, -5) && close(*profile.deviationMs, 10), "figures of equal plays");
    require(profile.weaknesses == std::vector{Metric::Jack} && profile.strengths.empty() && close(*profile[Metric::Jack].lean, -9.4), "the weak pattern was not found");
    require(!profile[Metric::Notes].lean && !profile[Metric::SofLan].skill, "NOTES or SOF-LAN was judged as a pattern");
    // Easy charts played as well add nothing against the hard ones, and never read as a weakness.
    const double before = *profile.overall;
    for (int i = 0; i < 40; ++i) plays.push_back(play(20, 0.99, 0.99));
    profile = summarize(plays);
    require(*profile.overall < before && *profile.overall > 25, "the best charts do not weigh most");
    for (int i = 0; i < 20; ++i) plays.push_back(play(110, 0.95, 0.95));
    require(close(*summarize(plays).overall, 104.5), "more than the best charts count");
    // A lean that changes sides from chart to chart is no strength.
    require(summarize({play(100, 0.9, 0.97), play(100, 0.9, 0.84), play(100, 0.9, 0.96), play(100, 0.9, 0.85), play(100, 0.9, 0.96)}).strengths.empty(), "noise was called a strength");
    auto few = play(100, 0.9, 0.5);
    few.notes[at(Metric::Jack)] = fewestNotes - 1;
    require(summarize({few, few, few, few, few}).weaknesses.empty() && summarize({few, few, few, few, few})[Metric::Jack].charts == 0, "a few notes made a weakness");

    const std::vector<Level> levels{{L"!", 9, 9, 0, 0}, {L"1", 4, 4, 1, 0}, {L"2", 10, 7, 0, 0}, {L"3", 10, 6, 0, 0}, {L"4", 2, 2, 0, 0}, {L"5", 1, 0, 0, 3}, {L"6", 0, 0, 0, 2}, {L"OLD", 5, 5, 0, 0}};
    require(limits(levels).steady == 2 && limits(levels).highest == 4 && limits({}).steady == -1, "the levels in reach");
    require(reach(levels[3]) == Reach::Trying && reach(levels[4]) == Reach::TooFew && reach(levels[6]) == Reach::None, "the state of a level");

    const auto file = folder / L"skill.sqlite";
    const auto data = pack(plays[0]);
    {
        Cache cache(3);
        require(cache.open(file) && !cache.loadPlay(L"0") && cache.savePlays({{L"0", data}, {L"1", data}, {L"1", data}}), "plays were not saved");
        require(cache.loadPlay(L"0") == data && unpack(*cache.loadPlay(L"1"))->rate == plays[0].rate, "a saved play changed");
        for (int i = 2; i < 8; ++i) cache.savePlays({{std::to_wstring(i), data}});
        require(!cache.loadPlay(L"0") && cache.loadPlay(L"7") && cache.rows() == 0, "the plays have no limit, or are among the charts");
        require(!cache.loadPlay(L"7", engineFingerprint() + 1), "a play of another engine was read");
    }
    { Cache cache; require(cache.open(file, engineFingerprint() + 1) && !cache.loadPlay(L"7"), "plays of another engine were kept"); }
    auto broken = plays[0];
    broken.rate[2] = 5;
    require(!unpack(data.substr(1)) && !unpack(pack(broken)), "a broken play was read");
}

// ---- Real charts ----
std::vector<std::pair<fs::path, std::string>> readList(const wchar_t* file) { // path, then anything after a tab
    std::ifstream input(file);
    std::vector<std::pair<fs::path, std::string>> out;
    for (std::string line; std::getline(input, line);) {
        const auto tab = line.find('\t');
        const auto path = line.substr(0, tab);
        out.push_back({fs::path(std::u8string(path.begin(), path.end())), tab == std::string::npos ? "" : line.substr(tab + 1)});
    }
    return out;
}
void dump(const wchar_t* list) {
    std::cout << "mode\tnotes\tseconds";
    for (std::size_t m = 0; m < metricCount; ++m) std::cout << "\t" << narrow(static_cast<Metric>(m));
    std::cout << "\ttags\n";
    for (const auto& [path, tags] : readList(list)) {
        const auto chart = originalChart(path);
        const auto result = analyze(chart);
        if (!result || !result->notes) { // what was left out, and why
            std::cerr << (result ? "no notes" : "refused") << "\tmode " << static_cast<int>(chart.mode) << "\tnotes " << chart.notes.size() << "\t" << path.extension().string() << "\n";
            continue;
        }
        std::cout << static_cast<int>(result->mode) << "\t" << result->notes << "\t" << result->seconds;
        for (const auto& metric : result->metrics) std::cout << "\t" << metric.raw;
        std::cout << "\t" << tags << "\n";
    }
}
double milliseconds(std::chrono::steady_clock::time_point from) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); }
void report(const char* text, std::vector<double> times) {
    std::sort(times.begin(), times.end());
    printf("%-28s n=%zu  median %.3f  p95 %.3f  max %.3f ms\n", text, times.size(), times[times.size() / 2], times[times.size() * 95 / 100], times.back());
}
void bench(const wchar_t* list, const fs::path& folder) {
    Cache cache;
    require(cache.open(folder / L"bench.sqlite"), "no cache file");
    std::vector<double> parsing, analysis, saving, loading;
    int index = 0;
    for (const auto& [path, tags] : readList(list)) {
        auto from = std::chrono::steady_clock::now();
        const auto chart = originalChart(path);
        parsing.push_back(milliseconds(from));
        from = std::chrono::steady_clock::now();
        const auto result = analyze(chart);
        analysis.push_back(milliseconds(from));
        if (!result) continue;
        const CacheKey key{L"bench:" + std::to_wstring(index++), {}};
        from = std::chrono::steady_clock::now();
        cache.save(key, *result);
        saving.push_back(milliseconds(from));
        from = std::chrono::steady_clock::now();
        require(cache.load(key).has_value(), "a saved result is gone");
        loading.push_back(milliseconds(from));
    }
    report("parse", parsing); report("analyze", analysis); report("cache save", saving); report("cache hit", loading);
    printf("a result: %zu bytes, a row of the cache: %zu bytes\n", sizeof(Analysis), pack(Analysis{}).size());
    for (const int thousands : {2, 20, 100, 500}) {
        const auto chart = repeat(mixed, 0.02, thousands * 20.0);
        std::vector<double> times;
        times.reserve(9);
        const std::size_t before = heldBytes;
        mostBytes = before;
        for (int i = 0; i < 9; ++i) { const auto from = std::chrono::steady_clock::now(); require(analyze(chart).has_value(), "refused"); times.push_back(milliseconds(from)); }
        const std::size_t most = mostBytes, after = heldBytes;
        report((std::to_string(thousands) + "k notes").c_str(), times);
        printf("  while analysing at most %.2f MB, afterwards %zu bytes\n", static_cast<double>(most - before) / 1048576, after - before);
    }
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const auto folder = fs::temp_directory_path() / (L"SoluthmPatternTests-" + std::to_wstring(GetCurrentProcessId()));
    int result = 0;
    try {
        fs::create_directories(folder);
        if (argc == 3 && std::wstring_view(argv[1]) == L"--dump") dump(argv[2]);
        else if (argc == 3 && std::wstring_view(argv[1]) == L"--bench") bench(argv[2], folder);
        else {
            strengthTests(); selectivityTests(); balanceTests(); invariantTests(); timingTests(folder); edgeTests(); cacheTests(folder); skillTests(folder);
            std::cout << "Pattern analysis tests passed (" << checks << " checks)\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << "\n";
        result = 1;
    }
    std::error_code error;
    fs::remove_all(folder, error);
    return result;
}
