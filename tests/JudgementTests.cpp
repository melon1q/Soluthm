#include "Judgement.h"
#include "ChartRules.h"
#include "LongNoteHold.h"
#include "NoteDensity.h"
#include "ResultScore.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    try {
        const auto normal = judgementWindows(JudgementProfile::Normal);
        for (double sign : {-1.0, 1.0}) {
            require(judgeTimingOffset(sign * normal.pGreatMs / 1000.0) == TimingJudgement::PGreat, "PGREAT boundary");
            require(judgeTimingOffset(sign * (normal.pGreatMs + 0.001) / 1000.0) == TimingJudgement::Great, "GREAT lower boundary");
            require(judgeTimingOffset(sign * normal.greatMs / 1000.0) == TimingJudgement::Great, "GREAT boundary");
            require(judgeTimingOffset(sign * (normal.greatMs + 0.001) / 1000.0) == TimingJudgement::Good, "GOOD lower boundary");
            require(judgeTimingOffset(sign * normal.goodMs / 1000.0) == TimingJudgement::Good, "GOOD boundary");
            require(judgeTimingOffset(sign * (normal.goodMs + 0.001) / 1000.0) == TimingJudgement::Bad, "BAD lower boundary");
            require(judgeTimingOffset(sign * normal.badMs / 1000.0) == TimingJudgement::Bad, "BAD boundary");
            require(judgeTimingOffset(sign * (normal.badMs + 0.001) / 1000.0) == TimingJudgement::Poor, "POOR beyond BAD window");
        }
        require(JUDGEMENT_WINDOW_SECONDS == 0.25, "late miss window is not 250ms");
        const std::array<std::pair<JudgementProfile, JudgementWindows>, 4> profiles{{
            {JudgementProfile::Basic, {25.0, 55.0, 180.0, 300.0}},
            {JudgementProfile::Easy, {21.0, 45.0, 150.0, 275.0}},
            {JudgementProfile::Normal, {16.67, 33.33, 116.67, 250.0}},
            {JudgementProfile::Hard, {12.50, 25.0, 90.0, 200.0}}
        }};
        for (const auto& [profile, expected] : profiles) {
            const auto actual = judgementWindows(profile);
            require(actual.pGreatMs == expected.pGreatMs && actual.greatMs == expected.greatMs &&
                actual.goodMs == expected.goodMs && actual.badMs == expected.badMs, "profile windows differ from the reference table");
            require(judgeTimingOffset(expected.pGreatMs / 1000.0, profile) == TimingJudgement::PGreat, "profile PGREAT edge");
            require(judgeTimingOffset(expected.greatMs / 1000.0, profile) == TimingJudgement::Great, "profile GREAT edge");
            require(judgeTimingOffset(expected.goodMs / 1000.0, profile) == TimingJudgement::Good, "profile GOOD edge");
            require(judgeTimingOffset(expected.badMs / 1000.0, profile) == TimingJudgement::Bad, "profile BAD edge");
            require(judgeTimingOffset((expected.badMs + 0.01) / 1000.0, profile) == TimingJudgement::Poor, "profile POOR threshold");
        }
        // Empty POOR: a press that hits nothing, within 500 ms before a note or 150 / 160 / 175 ms after it.
        {
            bms::Chart chart;
            chart.mode = bms::ChartMode::SevenKey;
            bms::Note key; key.lane = 1; key.timeSeconds = 10;
            chart.notes.push_back(key);
            const auto at = [&chart](int lane, double time, double scale = 1, double start = 0) {
                return bms::emptyPoorOffset(chart, lane, time, scale, start);
            };
            require(at(1, 9.501) && *at(1, 9.501) < 0, "early press inside 500 ms");
            require(!at(1, 9.499), "early press outside 500 ms");
            require(at(1, 10.149) && *at(1, 10.149) > 0, "late press inside 150 ms");
            require(!at(1, 10.151), "late press outside 150 ms");
            require(!at(2, 10.0), "another lane");
            require(!at(1, 9.9, 1, 10.5), "a note before the practice start");
            require(at(1, 9.1, 2) && !at(1, 8.9, 2), "the window follows the playback rate");
            chart.notes[0].lane = 0;
            require(at(0, 10.159) && !at(0, 10.161), "scratch late window is 160 ms");
            chart.mode = bms::ChartMode::PopnNine;
            require(at(0, 10.174) && !at(0, 10.176), "PMS late window is 175 ms");
        }
        {
            bms::Chart chart;
            const std::array<JudgementWindows, 4> ranks{{
                {8,24,40,200}, {15,30,60,200}, {18,40,100,200}, {21,60,120,200}
            }};
            for (int rank = 0; rank < 4; ++rank) {
                chart.rank = rank;
                const auto expected = ranks[rank];
                const auto windows = bms::lr2JudgementWindows(chart, 0);
                require(windows.pGreatMs == expected.pGreatMs && windows.greatMs == expected.greatMs &&
                    windows.goodMs == expected.goodMs && windows.badMs == expected.badMs, "LR2 RANK windows");
                for (const double sign : {-1.0, 1.0}) {
                    require(bms::judgeOffset(sign * expected.pGreatMs / 1000, windows) == TimingJudgement::PGreat, "LR2 PGREAT edge");
                    require(bms::judgeOffset(sign * (expected.greatMs + 0.01) / 1000, windows) == TimingJudgement::Good, "LR2 GOOD edge");
                    require(bms::judgeOffset(sign * 0.2, windows) == TimingJudgement::Bad, "LR2 BAD edge");
                    require(bms::judgeOffset(sign * 0.20001, windows) == TimingJudgement::Poor, "LR2 outside BAD");
                }
            }
            chart.rank = 2;
            chart.extendedRank = 62.5;
            const auto interpolated = bms::lr2JudgementWindows(chart, 0);
            require(interpolated.pGreatMs == 16.5 && interpolated.goodMs == 80 && interpolated.badMs == 200,
                "extended rank interpolates PGREAT to GOOD");
            chart.extendedRank = -1;
            chart.notes = {{0,1,0,L""}, {0,1.18,0,L""}, {0,1.2,0,L""}};
            std::vector<uint8_t> hit(3);
            const auto press = [&](double time) { return bms::judgeLr2Press(chart,hit,0,time,1); };
            const auto combo = press(1.09);
            require(combo.noteIndex == 0 && combo.grade == TimingJudgement::Good && combo.extraBads.empty(),
                "earliest GOOD takes precedence on the scratch lane");
            const auto overlapping = press(1.17);
            require(overlapping.noteIndex == 1 && overlapping.grade == TimingJudgement::PGreat &&
                overlapping.extraBads == std::vector<size_t>{0}, "overlapping late BAD is consumed before the hit");
            require(press(0.0).emptyPoor && !press(-0.001).emptyPoor, "LR2 early empty POOR edge");
            require(!press(1.401).emptyPoor, "late press never gives empty POOR");
            hit = {1,1,1};
            require(press(1.15).noteIndex < 0 && press(1.15).emptyPoor, "empty POOR does not consume future notes");

            LongNoteHold hold;
            hold.start(0, 2, 1, bms::LongNoteMode::LN, TimingJudgement::Great);
            require(hold.release(1.899, 0.1, true) == HoldResult::Bad, "premature LR2 LN release is BAD");
            hold.start(0, 2, 1, bms::LongNoteMode::LN, TimingJudgement::Great);
            require(hold.release(1.9, 0.1, true) == HoldResult::PGreat &&
                hold.headJudgement() == TimingJudgement::Great, "LR2 LN keeps the head grade");
        }
        {
            ResultScore score;
            score.reset(1);
            score.apply(TimingJudgement::PGreat);
            score.addEmptyPoor(true);
            score.addEmptyPoor(false);
            require(score.emptyPoorCount() == 2 && score.missCount() == 2, "empty POOR is part of BP");
            require(score.noteMissCount() == 0 && score.exScore() == 2 && score.judgementCounts()[4] == 0,
                "empty POOR judges no note");
            score.reset(1);
            require(score.emptyPoorCount() == 0, "reset clears empty POOR");
        }
        { // EXPAND JUDGE: PGREAT / GREAT x4 inside BAD, GOOD at least GREAT, BAD unchanged.
            using bms::judgeOfficialMilliseconds;
            require(judgeOfficialMilliseconds(-60, 2, true) == TimingJudgement::PGreat, "expanded official PGREAT");
            require(judgeOfficialMilliseconds(-60, 2, false) == TimingJudgement::Good, "plain official GOOD");
            require(judgeOfficialMilliseconds(-170, 2, true) == TimingJudgement::Great, "expanded official GREAT stays inside BAD");
            require(judgeOfficialMilliseconds(190, 2, true) == TimingJudgement::Bad, "BAD not widened");
            bms::Chart chart;
            chart.rank = 2;
            const auto plain = bms::chartJudgementWindows(chart, 0, JudgementProfile::Normal);
            chart.expandJudge = true;
            const auto wide = bms::chartJudgementWindows(chart, 0, JudgementProfile::Normal);
            require(std::abs(wide.pGreatMs - plain.pGreatMs * 4) < 1e-9 && wide.badMs == plain.badMs, "expanded RANK windows");
            require(wide.greatMs <= wide.badMs && wide.goodMs >= wide.greatMs, "expanded windows stay ordered");
        }
        { // EX NOTE: up to depth BGM sounds a moment become notes on free key lanes, never the scratch.
            bms::Chart chart;
            chart.mode = bms::ChartMode::SevenKey;
            chart.notes = {{1, 1.0, 0, L"0A"}};
            chart.bgm = {{1.0, L"01"}, {1.0, L"02"}, {2.0, L"03"}};
            require(bms::applyExtraNotes(chart, 1) == 2, "EX NOTE level 1 moves one sound a moment");
            require(chart.notes.size() == 3 && chart.bgm.size() == 1 && chart.bgm[0].sampleId == L"02", "the second sound stays BGM");
            for (const auto& note : chart.notes)
                require(note.lane >= 1 && note.lane <= 7 && !(note.timeSeconds == 1.0 && note.lane == 1 && note.sampleId != L"0A"),
                    "moved notes use free key lanes");
            require(std::is_sorted(chart.notes.begin(), chart.notes.end(), [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; }),
                "notes stay in time order");
        }
        { // EX LONG NOTE: REMOVE, and ADD up to the chart's next moment when the lane is free then.
            bms::Chart chart;
            chart.mode = bms::ChartMode::SevenKey;
            chart.notes = {{1, 1.0, 0.5, L"01", L"02", bms::LongNoteMode::CN}};
            require(bms::applyExtraLongNotes(chart, bms::ExtraLongNote::Remove, 1).removed == 1 &&
                !chart.notes[0].longNote() && chart.notes[0].endSampleId.empty(), "REMOVE makes a plain note");
            chart.notes = {{1, 1.0, 0, L"01"}, {2, 2.0, 0, L"02"}, {1, 3.0, 0, L"03"}};
            chart.measureTimes = {1.5};
            const auto added = bms::applyExtraLongNotes(chart, bms::ExtraLongNote::AddCn, 1);
            require(added.addedCharge == 2 && std::abs(chart.notes[0].lengthSeconds - 0.5) < 1e-6 &&
                chart.notes[0].mode == bms::LongNoteMode::CN, "ADD CN ends at the next moment");
            require(std::abs(chart.notes[1].lengthSeconds - 1.0) < 1e-6 && !chart.notes[2].longNote(),
                "ADD reaches the next note on another lane; the last note stays plain");
        }
        { // Note density (select screen 360-365): one-second bins, held LN seconds count, mines do not.
            bms::Chart chart;
            for (int i = 0; i < 8; ++i) chart.notes.push_back({1 + i % 7, 0.1 * i, 0, L"01"});
            chart.notes.push_back({1, 2.5, 0, L"01"});
            chart.notes.push_back({2, 3.0, 2.0, L"01", L"", bms::LongNoteMode::CN});
            chart.mines.push_back({3, 1.5});
            const auto density = bms::noteDensity(chart);
            require(density.peak == 8, "peak is the busiest second");
            require(density.end > 0 && density.end <= density.peak && density.average <= density.peak, "end and average stay under the peak");
            require(bms::noteDensity(bms::Chart{}).peak == 0, "an empty chart has no density");
        }
        std::cout << "JudgementTests: symmetric PGREAT/GREAT/GOOD/BAD/POOR boundaries passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "JudgementTests failed: " << error.what() << '\n';
        return 1;
    }
}
