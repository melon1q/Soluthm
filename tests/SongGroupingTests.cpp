#include "SongGrouping.h"
#include "SongLibrary.h"
#include "ChartOrdering.h"
#include <algorithm>
#include <iostream>
#include <map>
#include <stdexcept>
#include <windows.h>

void print(const std::wstring& text) {
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), length, nullptr, nullptr);
    std::cout << utf8;
}

void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }

bms::Chart chart(const wchar_t* title, const wchar_t* artist, const wchar_t* folder = L"songs/track",
    bms::ChartMode mode = bms::ChartMode::SevenKey) {
    bms::Chart result;
    result.title = title; result.artist = artist; result.path = std::filesystem::path(folder) / L"chart.bme"; result.mode = mode;
    return result;
}

int wmain(int argc, wchar_t** argv) {
    try {
        const std::vector<bms::Chart> fixtures{
            chart(L"FREEDOM DiVE [LIGHT 7]", L"xi"),
            chart(L"FREEDOM DiVE [NORMAL 7]", L"xi / obj: other"),
            chart(L"FREEDOM DiVE [GALAXY]", L"xi / air"),
            chart(L"FREEDOM DiVE", L"xi"),
            chart(L"FREEDOM DiVE (carnival)", L"xi obj. author"),
            chart(L"FREEDOM DiVE - SINGULARITY", L"xi"),
            chart(L"FREEDoM Dibeyond!!", L"xi"),
            chart(L"FREEDOM DiVE 2", L"xi"),
            chart(L"FREEDOM DiVE [ANOTHER 14]", L"xi", L"songs/track", bms::ChartMode::FourteenKey),
            chart(L"FREEDOM DiVE [LIGHT 7]", L"xi", L"songs/another"),
            chart(L"slic.hertz", L"Sobrem", L"songs/slic"),
            chart(L"slic.hertz", L"Sobrem", L"songs/slic")
        };
        const auto bases = bms::canonicalSongTitles(fixtures);
        const auto first = bms::songGroupIdentity(fixtures[0], bases[0]);
        for (size_t i = 1; i <= 5; ++i)
            require(bms::songGroupIdentity(fixtures[i], bases[i]) == first, "chart title and author variations did not merge");
        for (size_t i = 6; i <= 9; ++i)
            require(bms::songGroupIdentity(fixtures[i], bases[i]) != first, "unrelated title, folder, or mode was merged");
        require(bms::songGroupIdentity(fixtures[10], bases[10]) == bms::songGroupIdentity(fixtures[11], bases[11]), "subtitle-based grouping regressed");
        require(fixtures[0].title == L"FREEDOM DiVE [LIGHT 7]" && fixtures[1].artist == L"xi / obj: other", "original metadata was modified");
        require(bms::songTitleWithoutChartLabel(L"[Original Song]") == L"[Original Song]", "whole bracketed title disappeared");
        require(bms::songTitleWithoutChartLabel(L"Song [NORMAL] [7KEY]") == L"Song", "stacked labels did not normalize");
        require(bms::songTitleWithoutChartLabel(L"Song[NORMAL 7]") == L"Song", "label without separating space did not normalize");
        require(bms::songTitleWithoutChartLabel(L"Song [unfinished") == L"Song [unfinished", "malformed label changed title");
        std::cout << "Synthetic grouping checks passed.\n";

        // Read-only inspection of real libraries; never copies or edits songs.
        for (int argument = 1; argument < argc; ++argument) {
            const auto charts = bms::scanSongFolder(argv[argument]);
            const auto titles = bms::canonicalSongTitles(charts);
            std::map<std::wstring, std::vector<size_t>> groups;
            for (size_t i = 0; i < charts.size(); ++i) groups[bms::songGroupIdentity(charts[i], titles[i])].push_back(i);
            std::cout << charts.size() << " charts -> " << groups.size() << " groups\n";
            std::wstring lightIdentity, normalIdentity;
            for (size_t i = 0; i < charts.size(); ++i) {
                if (bms::toLower(charts[i].title) == L"freedom dive [light 7]") lightIdentity = bms::songGroupIdentity(charts[i], titles[i]);
                if (bms::toLower(charts[i].title) == L"freedom dive [normal 7]") normalIdentity = bms::songGroupIdentity(charts[i], titles[i]);
            }
            if (!lightIdentity.empty() || !normalIdentity.empty())
                require(!lightIdentity.empty() && lightIdentity == normalIdentity, "real Light 7 and Normal 7 remain separate");
            for (auto& [identity, indices] : groups) {
                std::stable_sort(indices.begin(), indices.end(), [&](size_t a, size_t b) { return bms::comparePlayLevelAscending(charts[a], charts[b]) < 0; });
                const auto& firstChart = charts[indices.front()];
                print(L"  " + titles[indices.front()] + L" | mode=" + std::to_wstring(static_cast<int>(firstChart.mode))
                    + L" | charts=" + std::to_wstring(indices.size()) + L" | initial=" + firstChart.path.filename().wstring()
                    + L" | level=" + firstChart.playLevel + L"\n");
            }
        }
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
