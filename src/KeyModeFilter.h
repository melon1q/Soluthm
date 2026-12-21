#pragma once
#include "BmsParser.h"

#include <cstddef>
#include <string>

namespace bms {
// Song-select key mode filter. Tab cycles Key7 -> Key5 -> Key14 -> Key10 -> Pms9 -> Key4 -> Key6 -> Key8 -> Key24 -> All.
// The values are saved in the settings file: add new ones at the end.
enum class KeyModeFilter { Key7, Key5, Key14, Key10, Pms9, All, Key4, Key6, Key8, Key24 };
inline constexpr int keyModeFilterCount = 10;

inline KeyModeFilter nextKeyModeFilter(KeyModeFilter f) noexcept {
    switch (f) {
    case KeyModeFilter::Key7: return KeyModeFilter::Key5;
    case KeyModeFilter::Key5: return KeyModeFilter::Key14;
    case KeyModeFilter::Key14: return KeyModeFilter::Key10;
    case KeyModeFilter::Key10: return KeyModeFilter::Pms9;
    case KeyModeFilter::Pms9: return KeyModeFilter::Key4;
    case KeyModeFilter::Key4: return KeyModeFilter::Key6;
    case KeyModeFilter::Key6: return KeyModeFilter::Key8;
    case KeyModeFilter::Key8: return KeyModeFilter::Key24;
    case KeyModeFilter::Key24: return KeyModeFilter::All;
    default: return KeyModeFilter::Key7;
    }
}

inline bool keyModeFilterMatches(KeyModeFilter f, ChartMode m) noexcept {
    if (f == KeyModeFilter::All) return true;
    if (m == ChartMode::Unknown) m = ChartMode::SevenKey;
    switch (f) {
    case KeyModeFilter::Key7: return m == ChartMode::SevenKey;
    case KeyModeFilter::Key5: return m == ChartMode::FiveKey;
    case KeyModeFilter::Key14: return m == ChartMode::FourteenKey;
    case KeyModeFilter::Key10: return m == ChartMode::TenKey;
    case KeyModeFilter::Pms9: return m == ChartMode::PopnNine;
    case KeyModeFilter::Key4: return m == ChartMode::FourKey;
    case KeyModeFilter::Key6: return m == ChartMode::SixKey;
    case KeyModeFilter::Key8: return m == ChartMode::EightKey;
    case KeyModeFilter::Key24: return m == ChartMode::Keyboard24;
    default: return true;
    }
}
// Rare modes, which the cycle passes over while the library has no such chart.
inline bool keyModeFilterOptional(KeyModeFilter f) noexcept { return f > KeyModeFilter::All; }

inline const wchar_t* keyModeFilterLabel(KeyModeFilter f) noexcept {
    switch (f) {
    case KeyModeFilter::Key7: return L"7K";
    case KeyModeFilter::Key5: return L"5K";
    case KeyModeFilter::Key14: return L"14K";
    case KeyModeFilter::Key10: return L"10K";
    case KeyModeFilter::Pms9: return L"PMS";
    case KeyModeFilter::Key4: return L"4K";
    case KeyModeFilter::Key6: return L"6K";
    case KeyModeFilter::Key8: return L"8K";
    case KeyModeFilter::Key24: return L"24K";
    default: return L"ALL";
    }
}

// Song-select difficulty filter (LR2 select button 10): 0 shows every chart, 1-5 only charts whose
// #DIFFICULTY is BEGINNER, NORMAL, HYPER, ANOTHER or INSANE. Charts without a difficulty show only in 0.
inline constexpr int difficultyFilterCount = 6;
inline int difficultyFilterFromInt(int v) noexcept { return v >= 0 && v < difficultyFilterCount ? v : 0; }
inline int nextDifficultyFilter(int f, bool forward) noexcept {
    return (difficultyFilterFromInt(f) + (forward ? 1 : difficultyFilterCount - 1)) % difficultyFilterCount;
}
inline bool difficultyFilterMatches(int f, int difficulty) noexcept { return f <= 0 || f >= difficultyFilterCount || difficulty == f; }
inline const wchar_t* difficultyFilterLabel(int f) noexcept {
    static constexpr const wchar_t* names[] = {L"ALL", L"BEGINNER", L"NORMAL", L"HYPER", L"ANOTHER", L"INSANE"};
    return names[difficultyFilterFromInt(f)];
}

inline KeyModeFilter keyModeFilterFromInt(int v) noexcept {
    return v >= 0 && v < keyModeFilterCount ? static_cast<KeyModeFilter>(v) : KeyModeFilter::Key7;
}

// Song list sort (LR2 select button 12, string 61), in the cell order of LR2's sort button.
// Title is the selection model's own order (A-Z or Z-A); the others reorder its rows, ascending as in
// LR2, so unplayed and failed songs come first under CLEAR and SCORE. Ties keep the model's order.
enum class SongSort { Directory, Level, Title, Clear, Score, Artist, Bpm, Length, Miss };
inline constexpr int songSortCount = 9;
inline SongSort songSortFromInt(int v) noexcept { return v >= 0 && v < songSortCount ? static_cast<SongSort>(v) : SongSort::Title; }
inline SongSort nextSongSort(SongSort s, bool forward) noexcept {
    return static_cast<SongSort>((static_cast<int>(s) + (forward ? 1 : songSortCount - 1)) % songSortCount);
}
inline const wchar_t* songSortLabel(SongSort s) noexcept {
    static constexpr const wchar_t* names[] = {L"DIRECTORY", L"LEVEL", L"TITLE", L"CLEAR", L"SCORE",L"ARTIST",L"BPM",L"LENGTH",L"MISS"};
    return names[static_cast<int>(songSortFromInt(static_cast<int>(s)))];
}

// What a song row is sorted by: its folder (lower case), the shown chart's level (-1 unknown, listed last),
// its LR2 clear lamp (0 not played .. 5 full combo), its best score rate (0..1, -1 not played) and its
// place in the selection model's order.
struct SongSortKey {
    std::wstring directory;
    int level = -1;
    int lamp = 0;
    double score = -1;
    std::size_t order = 0;
    double numeric = -1;
};
inline bool songSortLess(SongSort s, const SongSortKey& a, const SongSortKey& b) noexcept {
    switch (s) {
    case SongSort::Artist:
        if(a.directory.empty()!=b.directory.empty())return !a.directory.empty();
        [[fallthrough]];
    case SongSort::Directory: if (a.directory != b.directory) return a.directory < b.directory; break;
    case SongSort::Bpm: case SongSort::Length: case SongSort::Miss:
        if((a.numeric>=0)!=(b.numeric>=0))return a.numeric>=0;
        if(a.numeric!=b.numeric)return a.numeric<b.numeric;
        break;
    case SongSort::Level:
        if ((a.level >= 0) != (b.level >= 0)) return a.level >= 0;
        if (a.level != b.level) return a.level < b.level;
        break;
    case SongSort::Clear: if (a.lamp != b.lamp) return a.lamp < b.lamp; break;
    case SongSort::Score: if (a.score != b.score) return a.score < b.score; break;
    default: break;
    }
    return a.order < b.order;
}
}
