#include "PracticeMode.h"
#include "ResultScore.h"
#include <iostream>
#include <map>
#include <stdexcept>

void require(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

int main() {
    try {
        PracticeMode practice;
        practice.configure(60);
        require(practice.startSeconds == 0 && near(practice.endSeconds, 61) && practice.ratePercent == 100 &&
            practice.gaugeType == 2 && practice.gaugeValue == 20 && practice.valid(), "wrong practice defaults");
        practice.restoreRange(10, 20);
        require(practice.playFromSeconds() == 9 && practice.finishSeconds() == 21, "wrong lead-in or tail");
        require(practice.previewStart(false) == 10 && practice.previewStart(true) == 17, "wrong preview start");

        practice.adjust(PracticeMode::StartTime, 1, false);
        require(near(practice.startSeconds, 10.1) && near(practice.endSeconds, 20), "start step is not 0.1 s");
        for (int i = 0; i < 6; ++i) practice.adjust(PracticeMode::StartTime, 1, true);
        require(near(practice.startSeconds, 25.1) && near(practice.endSeconds, 26.1), "raising the start did not push the end");
        for (int i = 0; i < 100; ++i) practice.adjust(PracticeMode::StartTime, 1, true);
        require(near(practice.startSeconds, 58) && practice.valid(), "start passed the chart's last two seconds");
        for (int i = 0; i < 100; ++i) practice.adjust(PracticeMode::EndTime, -1, true);
        require(near(practice.endSeconds, 59), "end crossed the start");

        for (int i = 0; i < 50; ++i) practice.adjust(PracticeMode::Frequency, -1, false);
        require(practice.ratePercent == 50, "frequency fell below 50");
        for (int i = 0; i < 50; ++i) practice.adjust(PracticeMode::Frequency, 1, false);
        require(practice.ratePercent == 200, "frequency exceeded 200");
        require(practice.songSpeedTenths == 10 && practice.value(PracticeMode::SongSpeed) == L"1.0", "song speed does not default to 1.0");
        practice.adjust(PracticeMode::SongSpeed, 1, false);
        require(practice.value(PracticeMode::SongSpeed) == L"1.1" && near(practice.timeScale(), 2.2), "song speed step is not 0.1");
        for (int i = 0; i < 50; ++i) practice.adjust(PracticeMode::SongSpeed, -1, false);
        require(practice.songSpeedTenths == 5, "song speed fell below 0.5");
        for (int i = 0; i < 50; ++i) practice.adjust(PracticeMode::SongSpeed, 1, false);
        require(practice.songSpeedTenths == 20, "song speed exceeded 2.0");
        practice.adjust(PracticeMode::GaugeType, -1, false);
        require(practice.gaugeType == 1, "gauge type did not step back");
        practice.adjust(PracticeMode::GaugeCategory, 1, false);
        require(practice.category == 2 && practice.gaugeValue == 30, "category change did not reset the gauge value");
        practice.gaugeValue = 1; practice.adjust(PracticeMode::GaugeValue, 1, true);
        require(practice.gaugeValue == 10, "turbo from 1 did not go to 10");
        require(practice.rows() == PracticeMode::Option2P && practice.nextRow(0, -1) == PracticeMode::Option1P,
            "single play shows the double play rows");
        for (int i = 0; i < 10; ++i) practice.adjust(PracticeMode::Option1P, 1, false);
        require(practice.option1P == 0, "lane option did not wrap");

        // A section [10, 20): outside notes sound as BGM, a long note leaves whole, outside mines vanish.
        bms::Chart chart;
        chart.mode = bms::ChartMode::SevenKey;
        chart.durationSeconds = 60;
        chart.total = 300;
        chart.notes = {{1, 0, 0, L"01"}, {2, 8, 7, L"02", L"0A"}, {3, 10, 0, L"03"}, {4, 18, 7, L"04"}, {5, 20, 0, L"05"}, {6, 12, 2, L"06"}};
        chart.bgm = {{1, L"zz"}};
        chart.mines = {{1, 5, 1}, {1, 15, 1}};
        practice.configure(chart);
        require(practice.chartJudgeRank == 75 && practice.chartTotalValue == 300 && practice.category == 1, "chart defaults are wrong");
        practice.restoreRange(10, 20);
        auto section = chart;
        practice.apply(section);
        require(section.notes.size() == 2 && section.notes[0].sampleId == L"03" && section.notes[1].sampleId == L"06",
            "the section did not keep exactly the notes inside it");
        require(section.bgm.size() == 6 && section.bgm.front().sampleId == L"01" && section.mines.size() == 1,
            "outside keysounds or mines were handled wrongly");
        require(near(section.total, 300.0 * 2 / 6), "TOTAL was not scaled to the section for a groove gauge");
        require(section.judgeScale == 1 && chart.notes.size() == 6, "the chart's own judge rank changed the windows");

        practice.gaugeType = 3; practice.judgeRank = 150;
        section = chart; practice.apply(section);
        require(section.total == 300 && near(section.judgeScale, 2), "survival TOTAL or judge rank scale is wrong");

        std::map<std::wstring, std::wstring> saved;
        practice.option1P = 3;
        practice.save([&](const wchar_t* key, const std::wstring& value) { if (!value.empty()) saved[key] = value; });
        require(!saved.contains(L"Total") && saved.contains(L"JudgeRank"), "values following the chart were saved");
        PracticeMode restored; restored.configure(chart);
        restored.load([&](const wchar_t* key) { return saved.contains(key) ? saved[key] : std::wstring{}; });
        require(near(restored.startSeconds, 10) && near(restored.endSeconds, 20) && restored.judgeRank == 150 &&
            restored.gaugeType == 3 && restored.option1P == 3 && restored.total == 300, "saved settings did not restore");

        require(practice.selectPreviewRange(59.275, 60.0001) && practice.valid(),
            "a short final measure should be playable without snapping to tenths");
        require(near(practice.playFromSeconds(), 58.275) && near(practice.endSeconds, 60.0001),
            "preview section lost a measure boundary");
        practice.save([&](const wchar_t* key, const std::wstring& value) { saved[key] = value; });
        require(saved[L"Start"] == L"10.000000" && saved[L"End"] == L"20.000000",
            "preview playback replaced the saved practice range");
        practice.adjust(PracticeMode::EndTime, 1, false);
        require(!practice.previewRange && practice.valid(), "editing should resume normal practice range controls");

        bms::Chart dp = chart; dp.mode = bms::ChartMode::FourteenKey; dp.notes = {{1, 12, 0, L"01"}}; dp.mines = {};
        practice.configure(dp); practice.flip = true; practice.apply(dp);
        require(practice.rows() == PracticeMode::rowCount && dp.notes[0].lane == 9, "FLIP did not swap the sides");

        practice.configure(0);
        require(practice.valid() && practice.endSeconds == 1 && practice.startLimit() == 0, "short chart produced an unusable section");
        std::cout << "Practice rows, section conversion, TOTAL, judge rank, FLIP and persistence passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
