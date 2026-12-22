#pragma once
// One saved set of play options per chart. The file is an INI with a section per chart, named by the
// chart's hash key (FavoriteSet::key), so it follows the chart through renames and rescans.
#include <windows.h>
#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace bms {
// The integer options, in the order of the values: first the game's settings, then those of the F7 play
// tools and the LN choice.
inline constexpr std::array<const wchar_t*, 21> chartPlayOptionNames{
    L"Gauge", L"GaugeAutoShift", L"BottomShiftableGauge", L"LaneOption", L"LaneOption2P", L"DpOption",
    L"AutoScratch", L"AutoScratch2P", L"HiSpeedFix", L"SpeedSteps", L"LaneCover", L"Hidden", L"BpmGuide",
    L"Green", L"NoMine", L"Legacy", L"ExpandJudge", L"JudgeArea", L"ExtraNote", L"ExtraLongNote", L"LnChoice"};
inline constexpr size_t chartPlaySettingCount = 13;
struct ChartPlayOptions {
    std::array<int, chartPlayOptionNames.size()> values{};
    std::wstring trainer; // 7KEY trainer map; empty is off
    bool operator==(const ChartPlayOptions&) const = default;
};

// Replaces what the chart had, in one write.
inline bool saveChartPlayOptions(const std::filesystem::path& file, const std::wstring& key, const ChartPlayOptions& options) {
    if (key.empty()) return false;
    std::wstring section;
    const auto add = [&](const wchar_t* name, const std::wstring& value) {
        section += std::wstring(name) + L"=" + value;
        section.push_back(L'\0');
    };
    for (size_t i = 0; i < options.values.size(); ++i) add(chartPlayOptionNames[i], std::to_wstring(options.values[i]));
    add(L"Trainer", options.trainer);
    section.push_back(L'\0');
    return WritePrivateProfileSectionW(key.c_str(), section.c_str(), file.c_str()) != FALSE;
}

// Frees the chart's slot. A chart without one is left as it is.
inline bool removeChartPlayOptions(const std::filesystem::path& file, const std::wstring& key) {
    return !key.empty() && WritePrivateProfileStringW(key.c_str(), nullptr, nullptr, file.c_str()) != FALSE;
}

// Nothing when the chart has no saved set, or an incomplete one.
inline std::optional<ChartPlayOptions> loadChartPlayOptions(const std::filesystem::path& file, const std::wstring& key) {
    if (key.empty()) return std::nullopt;
    ChartPlayOptions options;
    for (size_t i = 0; i < options.values.size(); ++i) {
        options.values[i] = static_cast<int>(GetPrivateProfileIntW(key.c_str(), chartPlayOptionNames[i], -1, file.c_str()));
        if (options.values[i] < 0) return std::nullopt;
    }
    wchar_t trainer[64]{};
    GetPrivateProfileStringW(key.c_str(), L"Trainer", L"", trainer, 64, file.c_str());
    options.trainer = trainer;
    return options;
}
} // namespace bms
