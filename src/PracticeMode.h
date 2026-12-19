// SPDX-License-Identifier: GPL-3.0-only
// Compatibility adaptation of beatoraja PracticeConfiguration and PracticeModifier
// by exch and beatoraja contributors. Modified for Soluthm, 2026-12-07.
// See docs/licenses/beatoraja-GPL-3.0.txt and docs/PracticeMode-2026-12-07.md.
#pragma once
#include "ChartRules.h"
#include "IndependentGauge.h"
#include "LaneOption.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <string>

// The practice setup (beatoraja's rows, ranges and steps, plus Soluthm's SONG SPEED) and what it does to the chart
// being practised.
struct PracticeMode {
    // Setup rows in beatoraja's order, with SONG SPEED beside FREQUENCY. The last two show only for 10K / 14K charts.
    enum Row : int { StartTime, EndTime, GaugeType, GaugeCategory, GaugeValue, JudgeRank, Total, Frequency, SongSpeed,
        GraphType, Option1P, Option2P, OptionDP, rowCount };
    static constexpr int gaugeTypeCount = 9, categoryCount = 4, graphTypeCount = 3, laneChoiceCount = 10, popnLaneChoiceCount = 7;

    bool enabled{};
    bool previewRange{};
    double startSeconds{}, endSeconds = 1, maximumSeconds = 1, chartSeconds{};
    int gaugeType = 2, category = 1, gaugeValue = 20;      // NORMAL, SEVENKEYS, 20 %
    int judgeRank = 75, chartJudgeRank = 75;               // percent; the second is the chart's own
    double total = 260, chartTotalValue = 260;             // TOTAL; the second is the chart's own
    int ratePercent = 100, graphType = 0;
    int songSpeedTenths = 10;                              // SONG SPEED 0.5 .. 2.0, in tenths so steps do not drift
    int option1P = 0, option2P = 0;                        // beatoraja's list order, see laneChoice()
    bool flip{}, doublePlay{}, popn{};

    static double floorTenth(double seconds) { return std::floor(seconds * 10 + 1e-6) / 10; }
    static double roundTenth(double seconds) { return std::round(seconds * 10) / 10; }
    // FREQUENCY moves speed and pitch together; SONG SPEED changes only the speed. The run is at their product.
    double rate() const noexcept { return ratePercent / 100.0; }
    double songSpeed() const noexcept { return songSpeedTenths / 10.0; }
    double timeScale() const noexcept { return rate() * songSpeed(); }

    // Defaults for a chart that lasts duration seconds.
    void configure(double duration) {
        *this = PracticeMode{};
        chartSeconds = std::isfinite(duration) ? std::max(0.0, duration) : 0.0;
        maximumSeconds = endSeconds = std::max(1.0, floorTenth(chartSeconds + 1.0));
    }
    // The same, with the gauge category, judge rank and TOTAL of a fully parsed chart.
    void configure(const bms::Chart& chart) {
        configure(chart.durationSeconds);
        doublePlay = chart.mode == bms::ChartMode::TenKey || chart.mode == bms::ChartMode::FourteenKey;
        popn = chart.mode == bms::ChartMode::PopnNine;
        category = popn ? 2 : chart.mode == bms::ChartMode::FiveKey || chart.mode == bms::ChartMode::TenKey ? 0 : 1;
        chartJudgeRank = judgeRank = std::clamp(static_cast<int>(std::lround(bms::lr2RankPercent(chart, 0))), 1, 400);
        chartTotalValue = total = bms::chartTotal(chart, bms::judgementNoteCount(chart));
    }
    // The latest section start: two seconds before the chart ends.
    double startLimit() const { return std::max(0.0, std::min(floorTenth(chartSeconds - 2.0), maximumSeconds - 1.0)); }

    int rows() const noexcept { return doublePlay ? rowCount : static_cast<int>(Option2P); }
    int nextRow(int row, int direction) const noexcept { return (row + (direction > 0 ? 1 : rows() - 1)) % rows(); }

    // One left (-1) or right (+1) press on a row; fast is beatoraja's turbo key.
    void adjust(int row, int direction, bool fast) {
        if (previewRange && (row == StartTime || row == EndTime)) {
            startSeconds = std::min(startLimit(), roundTenth(startSeconds));
            endSeconds = std::clamp(roundTenth(endSeconds), roundTenth(startSeconds + 1), maximumSeconds);
            previewRange = false;
        }
        const int step = direction > 0 ? 1 : -1;
        const auto wrap = [step](int value, int count) { return (value + step + count) % count; };
        const double seconds = step * (fast ? 2.5 : 0.1);
        switch (row) {
        case StartTime:
            startSeconds = std::clamp(roundTenth(startSeconds + seconds), 0.0, startLimit());
            // Raising the start pushes the end along instead of stopping at it.
            endSeconds = std::min(maximumSeconds, std::max(endSeconds, roundTenth(startSeconds + 1.0)));
            break;
        case EndTime:
            endSeconds = std::min(maximumSeconds, std::max(roundTenth(startSeconds + 1.0), roundTenth(endSeconds + seconds)));
            break;
        case GaugeType: gaugeType = wrap(gaugeType, gaugeTypeCount); break;
        case GaugeCategory:
            category = wrap(category, categoryCount);
            gaugeValue = gaugeType < 3 ? (category == 2 ? 30 : 20) : 100;
            break;
        case GaugeValue:
            gaugeValue = fast && step > 0 && gaugeValue == 1 ? 10 : std::clamp(gaugeValue + step * (fast ? 10 : 1), 1, 100);
            break;
        case JudgeRank:
            judgeRank = fast && step > 0 && judgeRank == 1 ? 25 : std::clamp(judgeRank + step * (fast ? 25 : 1), 1, 400);
            break;
        case Total: total = std::clamp(total + step * (fast ? 25.0 : 5.0), 10.0, 5000.0); break;
        case Frequency: ratePercent = std::clamp(ratePercent + step * (fast ? 25 : 5), 50, 200); break;
        case SongSpeed: songSpeedTenths = std::clamp(songSpeedTenths + step * (fast ? 5 : 1), 5, 20); break;
        case GraphType: graphType = wrap(graphType, graphTypeCount); break;
        case Option1P: option1P = wrap(option1P, popn ? popnLaneChoiceCount : laneChoiceCount); break;
        case Option2P: option2P = wrap(option2P, laneChoiceCount); break;
        case OptionDP: flip = !flip; break;
        default: break;
        }
    }

    static const wchar_t* gaugeTypeName(int type) noexcept {
        static constexpr const wchar_t* names[]{L"ASSIST EASY", L"EASY", L"NORMAL", L"HARD", L"EX-HARD", L"HAZARD",
            L"GRADE", L"EX GRADE", L"EXHARD GRADE"};
        return names[std::clamp(type, 0, gaugeTypeCount - 1)];
    }
    static const wchar_t* graphName(int type) noexcept {
        static constexpr const wchar_t* names[]{L"NOTETYPE", L"JUDGE", L"EARLYLATE"};
        return names[std::clamp(type, 0, graphTypeCount - 1)];
    }
    static bms::LaneOption laneChoice(int index) noexcept {
        using bms::LaneOption;
        static constexpr LaneOption choices[]{LaneOption::Off, LaneOption::Mirror, LaneOption::Random, LaneOption::RRandom,
            LaneOption::SRandom, LaneOption::Spiral, LaneOption::HRandom, LaneOption::AllScr, LaneOption::RandomEx, LaneOption::SRandomEx};
        return choices[std::clamp(index, 0, laneChoiceCount - 1)];
    }
    static const wchar_t* label(int row) noexcept {
        static constexpr const wchar_t* labels[]{L"START TIME", L"END TIME", L"GAUGE TYPE", L"GAUGE CATEGORY", L"GAUGE VALUE",
            L"JUDGERANK", L"TOTAL", L"FREQUENCY", L"SONG SPEED", L"GRAPHTYPE", L"OPTION-1P", L"OPTION-2P", L"OPTION-DP"};
        return labels[std::clamp(row, 0, rowCount - 1)];
    }
    static std::wstring timeText(double seconds) {
        const int tenths = static_cast<int>(std::lround(std::max(0.0, seconds) * 10));
        wchar_t text[32]{};
        std::swprintf(text, 32, L"%2d:%02d.%d", tenths / 600, tenths / 10 % 60, tenths % 10);
        return text;
    }
    std::wstring value(int row) const {
        static constexpr const wchar_t* categories[]{L"FIVEKEYS", L"SEVENKEYS", L"PMS", L"LR2"};
        const auto lane = [](int index) { return index == 0 ? std::wstring(L"NORMAL") : std::wstring(bms::laneOptionName(laneChoice(index))); };
        switch (row) {
        case StartTime: return timeText(startSeconds);
        case EndTime: return timeText(endSeconds);
        case GaugeType: return gaugeTypeName(gaugeType);
        case GaugeCategory: return categories[std::clamp(category, 0, categoryCount - 1)];
        case GaugeValue: return std::to_wstring(gaugeValue);
        case JudgeRank: return std::to_wstring(judgeRank);
        case Total: { wchar_t text[32]{}; std::swprintf(text, 32, L"%.1f", total); return text; }
        case Frequency: return std::to_wstring(ratePercent);
        case SongSpeed: return std::to_wstring(songSpeedTenths / 10) + L"." + std::to_wstring(songSpeedTenths % 10);
        case GraphType: return graphName(graphType);
        case Option1P: return lane(option1P);
        case Option2P: return lane(option2P);
        case OptionDP: return flip ? L"FLIP" : L"NORMAL";
        default: return {};
        }
    }

    soluthm::independent_gauge::Kind gaugeKind() const noexcept {
        return static_cast<soluthm::independent_gauge::Kind>(std::clamp(gaugeType, 0, gaugeTypeCount - 1));
    }
    soluthm::independent_gauge::Profile gaugeProfile() const noexcept {
        using soluthm::independent_gauge::Profile;
        static constexpr Profile profiles[]{Profile::FiveKeys, Profile::SevenKeys, Profile::Pms, Profile::BeatorajaLR2};
        return profiles[std::clamp(category, 0, categoryCount - 1)];
    }

    // Playback starts one second before the section and stops one second after it (chart seconds).
    double playFromSeconds() const noexcept { return std::max(0.0, startSeconds - 1.0); }
    double finishSeconds() const noexcept { return endSeconds + 1.0; }
    double previewStart(bool editingEnd) const {
        return editingEnd ? std::max(startSeconds, endSeconds - 3.0) : startSeconds;
    }
    void restoreRange(double start, double end) {
        if (!std::isfinite(start) || !std::isfinite(end) || end - start < 1 - 1e-6) return;
        endSeconds = std::min(maximumSeconds, std::max(1.0, roundTenth(end)));
        startSeconds = std::clamp(roundTenth(start), 0.0, std::min(startLimit(), endSeconds - 1.0));
    }
    bool selectPreviewRange(double start, double end) {
        if (!std::isfinite(start) || !std::isfinite(end) || start < 0 ||
            end > maximumSeconds || end - start <= 1e-6) return false;
        startSeconds = start;
        endSeconds = end;
        previewRange = true;
        return true;
    }
    bool valid() const noexcept {
        return ratePercent >= 50 && ratePercent <= 200 && songSpeedTenths >= 5 && songSpeedTenths <= 20 &&
            std::isfinite(startSeconds) && std::isfinite(endSeconds) &&
            startSeconds >= 0 && endSeconds - startSeconds >= (previewRange ? 1e-6 : 1.0 - 1e-6) &&
            endSeconds <= maximumSeconds + 1e-6;
    }

    // beatoraja PracticeModifier: a note outside [start, end) is no longer played but still sounds. A long note
    // leaves whole when either end is outside, mines outside are dropped, and ASSIST EASY, EASY and NORMAL get
    // the TOTAL scaled to the notes that remain. FLIP then swaps the two sides (lane options come after).
    void apply(bms::Chart& chart) const {
        const auto before = bms::judgementNoteCount(chart);
        const double baseTotal = total != chartTotalValue ? total : bms::chartTotal(chart, before);
        const auto outside = [this](double time) { return time < startSeconds - 1e-6 || time >= endSeconds - 1e-6; };
        std::vector<bms::Note> kept;
        kept.reserve(chart.notes.size());
        for (auto& note : chart.notes) {
            const double tail = note.timeSeconds + note.lengthSeconds;
            if (!outside(note.timeSeconds) && !(note.longNote() && outside(tail))) { kept.push_back(std::move(note)); continue; }
            if (!note.sampleId.empty()) chart.bgm.push_back({note.timeSeconds, note.sampleId});
            if (note.longNote() && !note.endSampleId.empty()) chart.bgm.push_back({tail, note.endSampleId});
        }
        chart.notes = std::move(kept);
        std::stable_sort(chart.bgm.begin(), chart.bgm.end(), [](const auto& a, const auto& b) { return a.timeSeconds < b.timeSeconds; });
        std::erase_if(chart.mines, [&](const bms::MineNote& mine) { return outside(mine.timeSeconds); });
        chart.total = gaugeType < 3 && before > 0
            ? baseTotal * static_cast<double>(bms::judgementNoteCount(chart)) / static_cast<double>(before) : baseTotal;
        // JUDGERANK widens or narrows whatever windows the chart uses; at the chart's own value nothing changes.
        chart.judgeScale = judgeRank == chartJudgeRank ? 1.0 : static_cast<double>(judgeRank) / std::max(1, chartJudgeRank);
        if (flip && doublePlay) {
            const auto swapSide = [](int& lane) { if (lane >= 0 && lane < 16) lane = lane < 8 ? lane + 8 : lane - 8; };
            for (auto& note : chart.notes) swapSide(note.lane);
            for (auto& hidden : chart.invisible) swapSide(hidden.lane);
            for (auto& mine : chart.mines) swapSide(mine.lane);
        }
    }

    // Kept per chart. write(key, text): an empty text removes the key (the value follows the chart).
    template<class Write> void save(Write&& write) const {
        if (!previewRange) {
            write(L"Start", std::to_wstring(startSeconds));
            write(L"End", std::to_wstring(endSeconds));
        }
        write(L"GaugeType", std::to_wstring(gaugeType));
        write(L"GaugeCategory", std::to_wstring(category));
        write(L"GaugeValue", std::to_wstring(gaugeValue));
        write(L"JudgeRank", judgeRank == chartJudgeRank ? std::wstring{} : std::to_wstring(judgeRank));
        write(L"Total", total == chartTotalValue ? std::wstring{} : std::to_wstring(total));
        write(L"Frequency", std::to_wstring(ratePercent));
        write(L"SongSpeedTenths", std::to_wstring(songSpeedTenths));
        write(L"GraphType", std::to_wstring(graphType));
        write(L"Option1P", std::to_wstring(option1P));
        write(L"Option2P", std::to_wstring(option2P));
        write(L"Flip", std::to_wstring(flip ? 1 : 0));
    }
    // read(key) returns an empty text for a key that was never saved. Call after configure().
    template<class Read> void load(Read&& read) {
        const auto number = [&](const wchar_t* key, double fallback, double low, double high) {
            const std::wstring text = read(key);
            wchar_t* end{};
            const double parsed = std::wcstod(text.c_str(), &end);
            return end == text.c_str() || !std::isfinite(parsed) ? fallback : std::clamp(parsed, low, high);
        };
        const auto integer = [&](const wchar_t* key, int fallback, int low, int high) {
            return static_cast<int>(number(key, fallback, low, high));
        };
        restoreRange(number(L"Start", startSeconds, 0, maximumSeconds), number(L"End", endSeconds, 0, maximumSeconds));
        gaugeType = integer(L"GaugeType", gaugeType, 0, gaugeTypeCount - 1);
        category = integer(L"GaugeCategory", category, 0, categoryCount - 1);
        gaugeValue = integer(L"GaugeValue", gaugeValue, 1, 100);
        judgeRank = integer(L"JudgeRank", judgeRank, 1, 400);
        total = number(L"Total", total, 10, 5000);
        ratePercent = integer(L"Frequency", ratePercent, 50, 200);
        songSpeedTenths = integer(L"SongSpeedTenths", songSpeedTenths, 5, 20);
        graphType = integer(L"GraphType", graphType, 0, graphTypeCount - 1);
        option1P = integer(L"Option1P", option1P, 0, (popn ? popnLaneChoiceCount : laneChoiceCount) - 1);
        option2P = integer(L"Option2P", option2P, 0, laneChoiceCount - 1);
        flip = doublePlay && integer(L"Flip", 0, 0, 1) != 0;
    }
};
