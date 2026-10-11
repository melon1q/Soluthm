#pragma once

#include "BmsParser.h"
#include <cwctype>
#include <unordered_map>

namespace bms {

inline std::wstring trimSongTitle(std::wstring title) {
    while (!title.empty() && std::iswspace(title.back())) title.pop_back();
    const auto first = title.find_first_not_of(L" \t\r\n");
    return first == std::wstring::npos ? L"" : title.substr(first);
}

inline std::wstring songTitleWithoutChartLabel(const std::wstring& title) {
    auto base = trimSongTitle(title);
    // Old charts often put the chart label in #TITLE instead of #SUBTITLE.
    while (!base.empty() && base.back() == L']') {
        int depth = 0;
        size_t opening = std::wstring::npos;
        for (size_t i = base.size(); i-- > 0;) {
            if (base[i] == L']') ++depth;
            else if (base[i] == L'[' && --depth == 0) { opening = i; break; }
        }
        if (opening == std::wstring::npos || opening == 0) break;
        auto candidate = trimSongTitle(base.substr(0, opening));
        if (candidate.empty()) break;
        base = std::move(candidate);
    }
    return base.empty() ? title : base;
}

inline std::wstring songDirectoryIdentity(const Chart& chart) {
    return toLower(chart.path.parent_path().lexically_normal().generic_wstring());
}

inline std::vector<std::wstring> canonicalSongTitles(const std::vector<Chart>& charts) {
    std::vector<std::wstring> titles;
    titles.reserve(charts.size());
    std::unordered_map<std::wstring, std::vector<size_t>> siblings;
    for (size_t i = 0; i < charts.size(); ++i) {
        titles.push_back(songTitleWithoutChartLabel(charts[i].title));
        siblings[songDirectoryIdentity(charts[i])].push_back(i);
    }
    const auto candidates = titles;
    for (const auto& [directory, indices] : siblings) {
        for (size_t i : indices) {
            const auto full = toLower(candidates[i]);
            for (size_t j : indices) {
                const auto& base = candidates[j];
                if (base.empty() || base.size() >= titles[i].size() || !full.starts_with(toLower(base))) continue;
                if (!std::iswspace(full[base.size()])) continue;
                const auto suffix = trimSongTitle(full.substr(base.size()));
                // Parenthesized and dash labels need a corroborating sibling
                // base title. Never merge ordinary prefixes such as Song / Song 2.
                const bool roundLabel = suffix.size() > 2 && suffix.front() == L'(' && suffix.back() == L')';
                const bool dashLabel = suffix.size() > 2 && suffix[0] == L'-' && std::iswspace(suffix[1]);
                if (roundLabel || dashLabel) titles[i] = base;
            }
        }
    }
    return titles;
}

inline std::wstring songGroupIdentity(const Chart& chart, const std::wstring& baseTitle) {
    auto identity = songDirectoryIdentity(chart);
    identity.push_back(L'\x1f'); identity += toLower(baseTitle);
    identity.push_back(L'\x1f'); identity += std::to_wstring(static_cast<int>(chart.mode));
    // #ARTIST may include a different chart author for each difficulty.
    return identity;
}

} // namespace bms
