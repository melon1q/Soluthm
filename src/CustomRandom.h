#pragma once

#include "ChartOrdering.h"

#include <string_view>

namespace bms::ui {

struct CustomRandomRange {
    bool enabled{};
    int minimum{};
    int maximum{};

    bool contains(double value) const noexcept {
        return !enabled || (value >= minimum && value <= maximum);
    }
};

struct CustomRandomFilters {
    static constexpr int maxLevel = 9999;
    static constexpr int maxSeconds = 86400;
    static constexpr int maxArtistLength = 128;

    CustomRandomRange level{false, 0, 12};
    CustomRandomRange duration{false, 0, 180};
    bool artistEnabled{};
    std::wstring artist;
    bool favoriteEnabled{};
    bool favorite{true};

    bool matches(const Chart& chart, bool isFavorite, std::wstring_view artistQuery) const {
        if (favoriteEnabled && favorite != isFavorite) return false;
        if (duration.enabled && (!(chart.durationSeconds > 0) || !duration.contains(chart.durationSeconds))) return false;
        if (level.enabled) {
            const auto value = numericPlayLevel(chart);
            if (!value || !level.contains(*value)) return false;
        }
        return !artistEnabled || toLower(chart.artist).find(artistQuery) != std::wstring::npos;
    }

    std::wstring title() const {
        std::wstring result;
        const auto append = [&](std::wstring_view part) {
            if (!result.empty()) result += L", ";
            result += part;
        };
        const auto range = [](const CustomRandomRange& value) {
            auto text = std::to_wstring(value.minimum);
            if (value.minimum != value.maximum) text += L"~" + std::to_wstring(value.maximum);
            return text;
        };
        if (level.enabled) append(range(level) + L" Lv");
        if (duration.enabled) append(range(duration) + L" s");
        if (artistEnabled) append(artist);
        if (favoriteEnabled) append(favorite ? L"Favorites" : L"Non-favorites");
        return result;
    }
};

} // namespace bms::ui
