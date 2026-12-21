#pragma once
// beatoraja / BMZ assist and extra options that change the chart or the judge windows:
// EXPAND JUDGE (skin event 301), EX NOTE (350) and EX LONG NOTE (353). Written from the
// documented behaviour of those players, not from their code.
#include "BmsParser.h"
#include "Judgement.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace bms {

// ---- EXPAND JUDGE
// beatoraja's custom judge at its default rates: PGREAT and GREAT four times wider, GOOD 100 %. Each window
// stays inside BAD and is never narrower than the one before it; BAD and POOR do not change.
inline constexpr double expandJudgeRate = 4.0;
inline JudgementWindows expandJudgementWindows(JudgementWindows w, double bad) {
    w.pGreatMs = std::min(w.pGreatMs * expandJudgeRate, bad);
    w.greatMs = std::clamp(w.greatMs * expandJudgeRate, w.pGreatMs, bad);
    w.goodMs = std::clamp(w.goodMs, w.greatMs, bad);
    return w;
}

// ---- Lanes the extra options may use
// Key lanes of a chart's mode (scratch excluded unless asked), in left-to-right order per side.
inline std::vector<int> chartKeyLanes(const Chart& chart, bool scratch) {
    std::vector<int> lanes;
    if (chart.mode == ChartMode::PopnNine) {
        for (int lane = 0; lane < 9; ++lane) lanes.push_back(lane);
        return lanes;
    }
    if (chart.mode == ChartMode::Keyboard24) { // the wheel is not a key
        for (int lane = 0; lane < 24; ++lane) lanes.push_back(lane);
        return lanes;
    }
    for (int lane = 0; lane < smallModeKeys(chart.mode); ++lane) lanes.push_back(lane);
    if (!lanes.empty()) return lanes;
    int keys = 0, sides = 1;
    switch (chart.mode) {
    case ChartMode::FiveKey: keys = 5; break;
    case ChartMode::SevenKey: keys = 7; break;
    case ChartMode::TenKey: keys = 5; sides = 2; break;
    case ChartMode::FourteenKey: keys = 7; sides = 2; break;
    default: return lanes;
    }
    for (int side = 0; side < sides; ++side) {
        if (scratch) lanes.push_back(side * 8);
        for (int key = 1; key <= keys; ++key) lanes.push_back(side * 8 + key);
    }
    return lanes;
}

// ---- EX NOTE
// beatoraja's EXTRA NOTE: at each moment of the chart, up to depth background (BGM) sounds become playable
// notes on key lanes that are free then. The note keeps the sound and its time. A lane is free when no note,
// long note body or mine of that lane is within extraNoteGapSeconds (beatoraja checks the moment only; the gap
// keeps moved notes from landing a few milliseconds from another note). A sound goes back to the lane it used
// last when that lane is free; otherwise lanes are tried in turn from where the last placement stopped.
// Deterministic: the same chart always gives the same notes. Returns how many sounds were moved.
inline constexpr int extraNoteMaxDepth = 3;
inline constexpr double extraNoteGapSeconds = 0.05;
inline int applyExtraNotes(Chart& chart, int depth) {
    depth = std::clamp(depth, 0, extraNoteMaxDepth);
    const auto lanes = chartKeyLanes(chart, false);
    if (!depth || lanes.empty() || chart.bgm.empty()) return 0;
    struct Span { double start, end; };
    std::array<std::vector<Span>, maxLanes> busy;
    std::array<double, maxLanes> longest{};
    const auto occupy = [&](int lane, double start, double end) {
        if (lane < 0 || lane >= maxLanes) return;
        auto& list = busy[static_cast<std::size_t>(lane)];
        const Span span{start - extraNoteGapSeconds, end + extraNoteGapSeconds};
        list.insert(std::upper_bound(list.begin(), list.end(), span.start,
            [](double t, const Span& s) { return t < s.start; }), span);
        longest[static_cast<std::size_t>(lane)] = std::max(longest[static_cast<std::size_t>(lane)], span.end - span.start);
    };
    const auto free = [&](int lane, double time) {
        const auto& list = busy[static_cast<std::size_t>(lane)];
        auto it = std::upper_bound(list.begin(), list.end(), time, [](double t, const Span& s) { return t < s.start; });
        while (it != list.begin()) {
            --it;
            if (it->end >= time) return false;
            if (it->start < time - longest[static_cast<std::size_t>(lane)]) break;
        }
        return true;
    };
    for (const auto& note : chart.notes) occupy(note.lane, note.timeSeconds, note.timeSeconds + note.lengthSeconds);
    for (const auto& mine : chart.mines) occupy(mine.lane, mine.timeSeconds, mine.timeSeconds);

    std::stable_sort(chart.bgm.begin(), chart.bgm.end(), [](const BgmEvent& a, const BgmEvent& b) { return a.timeSeconds < b.timeSeconds; });
    std::vector<bool> moved(chart.bgm.size());
    std::map<std::wstring, int, std::less<>> lastLane;
    std::size_t pointer = 0;
    int count = 0;
    for (std::size_t first = 0; first < chart.bgm.size();) {
        std::size_t end = first;
        while (end < chart.bgm.size() && chart.bgm[end].timeSeconds == chart.bgm[first].timeSeconds) ++end;
        int placed = 0;
        for (std::size_t i = first; i < end && placed < depth; ++i) {
            const auto& event = chart.bgm[i];
            if (event.sampleId.empty()) continue;
            int lane = -1;
            if (const auto last = lastLane.find(event.sampleId); last != lastLane.end() && free(last->second, event.timeSeconds))
                lane = last->second;
            for (std::size_t step = 0; lane < 0 && step < lanes.size(); ++step) {
                const auto at = (pointer + step) % lanes.size();
                if (free(lanes[at], event.timeSeconds)) { lane = lanes[at]; pointer = (at + 1) % lanes.size(); }
            }
            if (lane < 0) break; // every lane is taken at this moment
            chart.notes.push_back(Note{lane, event.timeSeconds, 0, event.sampleId, L"", LongNoteMode::LN});
            occupy(lane, event.timeSeconds, event.timeSeconds);
            lastLane[event.sampleId] = lane;
            moved[i] = true;
            ++placed;
            ++count;
        }
        first = end;
    }
    if (!count) return 0;
    std::size_t index = 0;
    std::erase_if(chart.bgm, [&](const BgmEvent&) { return moved[index++]; });
    std::stable_sort(chart.notes.begin(), chart.notes.end(), [](const Note& a, const Note& b) { return a.timeSeconds < b.timeSeconds; });
    return count;
}

// ---- EX LONG NOTE
// beatoraja's long note modifier (BMZ EXTRA MODE). Saved as numbers: append only.
enum class ExtraLongNote : int { Off, Remove, AddLn, AddCn, AddHcn, AddAll, Count };
inline constexpr int extraLongNoteCount = static_cast<int>(ExtraLongNote::Count);
struct ExtraLongNoteResult { int removed{}, addedLn{}, addedCharge{}; };
// REMOVE: every long note becomes a plain note at its start, with its start sound; the end and its sound go.
// ADD: a plain note becomes a long note that ends at the chart's next moment (the next note, BGM sound, BPM
// change, STOP or measure line, on any lane) when its own lane has nothing then. ADD ALL picks LN, CN or HCN
// for each note at random from the chart's option seed, so a replay gets the same chart back.
inline ExtraLongNoteResult applyExtraLongNotes(Chart& chart, ExtraLongNote mode, std::uint64_t seed) {
    ExtraLongNoteResult result;
    if (mode == ExtraLongNote::Remove) {
        for (auto& note : chart.notes) if (note.longNote()) {
            note.lengthSeconds = 0;
            note.endSampleId.clear();
            note.mode = LongNoteMode::LN;
            ++result.removed;
        }
        return result;
    }
    if (mode < ExtraLongNote::AddLn || mode > ExtraLongNote::AddAll) return result;
    const auto key = [](double t) { return std::llround(t * 1e6); };
    std::set<long long> moments;
    std::set<std::pair<int, long long>> taken; // lane and moment that already hold a note, LN end or mine
    for (const auto& note : chart.notes) {
        moments.insert(key(note.timeSeconds));
        taken.insert({note.lane, key(note.timeSeconds)});
        if (note.longNote()) {
            moments.insert(key(note.timeSeconds + note.lengthSeconds));
            taken.insert({note.lane, key(note.timeSeconds + note.lengthSeconds)});
        }
    }
    for (const auto& mine : chart.mines) { moments.insert(key(mine.timeSeconds)); taken.insert({mine.lane, key(mine.timeSeconds)}); }
    for (const auto& note : chart.invisible) moments.insert(key(note.timeSeconds));
    for (const auto& event : chart.bgm) moments.insert(key(event.timeSeconds));
    for (const auto& event : chart.tempos) moments.insert(key(event.timeSeconds));
    for (const auto& event : chart.stops) moments.insert(key(event.timeSeconds));
    for (const double time : chart.measureTimes) moments.insert(key(time));
    std::mt19937_64 random(seed ^ 0x45584c4e4f5445ULL);
    std::uniform_int_distribution<int> pick(0, 2);
    for (auto& note : chart.notes) {
        if (note.longNote()) continue;
        const auto next = moments.upper_bound(key(note.timeSeconds));
        if (next == moments.end() || taken.contains({note.lane, *next})) continue;
        const double end = static_cast<double>(*next) / 1e6;
        if (end - note.timeSeconds <= 0.0001) continue; // too short to be a long note
        LongNoteMode kind = mode == ExtraLongNote::AddCn ? LongNoteMode::CN : mode == ExtraLongNote::AddHcn ? LongNoteMode::HCN : LongNoteMode::LN;
        if (mode == ExtraLongNote::AddAll) kind = std::array{LongNoteMode::LN, LongNoteMode::CN, LongNoteMode::HCN}[static_cast<std::size_t>(pick(random))];
        note.lengthSeconds = end - note.timeSeconds;
        note.endSampleId.clear();
        note.mode = kind;
        taken.insert({note.lane, *next});
        (kind == LongNoteMode::LN ? result.addedLn : result.addedCharge)++;
    }
    return result;
}

} // namespace bms
