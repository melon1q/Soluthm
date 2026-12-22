#pragma once
// One saved set of play options per chart. The file is an INI with a section per chart, named by the
// chart's hash key (FavoriteSet::key), so it follows the chart through renames and rescans.
#include <windows.h>
#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace bms {
// The order of the values. Green is the FLOATING speed target; the rest are settings.
inline constexpr std::array<const wchar_t*, 13> chartPlayOptionNames{
    L"Gauge", L"GaugeAutoShift", L"BottomShiftableGauge", L"LaneOption", L"LaneOption2P", L"DpOption",
    L"AutoScratch", L"AutoScratch2P", L"HiSpeedFix", L"SpeedSteps", L"LaneCover", L"Hidden", L"Green"};
using ChartPlayOptions = std::array<int, chartPlayOptionNames.size()>;

// Replaces what the chart had, in one write.
inline bool saveChartPlayOptions(const std::filesystem::path& file, const std::wstring& key, const ChartPlayOptions& values) {
    if (key.empty()) return false;
    std::wstring section;
    for (size_t i = 0; i < values.size(); ++i) {
        section += std::wstring(chartPlayOptionNames[i]) + L"=" + std::to_wstring(values[i]);
        section.push_back(L'\0');
    }
    section.push_back(L'\0');
    return WritePrivateProfileSectionW(key.c_str(), section.c_str(), file.c_str()) != FALSE;
}

// Nothing when the chart has no saved set, or an incomplete one.
inline std::optional<ChartPlayOptions> loadChartPlayOptions(const std::filesystem::path& file, const std::wstring& key) {
    if (key.empty()) return std::nullopt;
    ChartPlayOptions values{};
    for (size_t i = 0; i < values.size(); ++i) {
        values[i] = static_cast<int>(GetPrivateProfileIntW(key.c_str(), chartPlayOptionNames[i], -1, file.c_str()));
        if (values[i] < 0) return std::nullopt;
    }
    return values;
}
} // namespace bms
