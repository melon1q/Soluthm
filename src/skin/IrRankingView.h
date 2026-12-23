#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// What a skin can show of the internet ranking of one chart. LR2 and beatoraja give some of the same
// numbers different meanings, so each has its own reader over the same data.
namespace soluthm::skin {

// None: signed in, but the screen shows nothing that can be ranked. Waiting: not asked yet.
enum class IrStatus : std::uint8_t { Offline, None, Waiting, Loading, Loaded, Failed };

struct IrRankingRow {
    std::wstring name;
    int exScore{}, rank{};
    int lamp{}; // server lamp: 1 FAIL, 2 ASSIST, 3 EASY, 4 NORMAL, 5 HARD, 6 EX HARD, 7 FC, 8 PERFECT; 0 unknown
};

// beatoraja's ClearType (0 no play, 1 failed, 2 assist easy, 3 light assist, 4 easy .. 9 perfect, 10 max).
constexpr int irBeatorajaClear(int lamp) noexcept {
    constexpr int clears[]{0, 1, 2, 4, 5, 6, 7, 8, 9};
    return lamp >= 0 && lamp <= 8 ? clears[lamp] : 0;
}

struct IrRankingView {
    static constexpr std::size_t rowSlots = 10;
    // Rows the server sends at most: a full answer may leave players out.
    static constexpr std::size_t serverRows = 20;
    // Rows kept: a skin shows rowSlots of them, from `offset` on (result ranking scroll, beatoraja slider 8).

    IrStatus status = IrStatus::Offline;
    std::array<IrRankingRow, serverRows> rows;
    std::size_t rowCount{}, offset{};
    std::optional<int> rank, previousRank;
    std::wstring player;                      // the signed-in name, once the server has a record of it
    std::optional<int> players;               // empty when the answer may be cut short
    std::optional<std::array<int, 9>> lamps;  // players by best server lamp, 0 to 8

    // Counts the players of a complete answer: every row of it, not only the ones kept.
    template <class Rows> void count(const Rows& all) {
        players.reset();
        lamps.reset();
        if (all.size() >= serverRows) return;
        players = static_cast<int>(all.size());
        std::array<int, 9> counted{};
        for (const auto& row : all) {
            const int lamp = row.score.lamp;
            if (lamp < 1 || lamp > 8) return; // an old server sends no lamps
            ++counted[static_cast<std::size_t>(lamp)];
        }
        lamps = counted;
    }

    static constexpr bool isOption(int id) noexcept { return id == 50 || id == 51 || id == 334 || (id >= 601 && id <= 608); }
    // LR2 shows one picture for loading (601); beatoraja also reports the request as busy (608).
    std::optional<bool> option(int id, bool beatoraja) const noexcept {
        if (!isOption(id)) return std::nullopt;
        switch (id) {
            case 50: return status == IrStatus::Offline;
            case 51: return status != IrStatus::Offline;
            case 334: return rank && previousRank && *rank < *previousRank;
            case 601: return status == IrStatus::Loading;
            case 602: return status == IrStatus::Loaded;
            case 603: return status == IrStatus::Loaded && rowCount == 0;
            case 604: return status == IrStatus::Failed;
            case 606: return status == IrStatus::Waiting;
            case 608: return beatoraja && status == IrStatus::Loading;
        }
        return false; // 605 banned chart and 607
    }

    // Where a result opens the list: beatoraja puts the player's own row in the middle when it is past the tenth.
    std::size_t openingOffset() const noexcept {
        return rank && *rank > 10 && static_cast<std::size_t>(*rank) <= rowCount ? static_cast<std::size_t>(*rank) - 5 : 0;
    }

    // Players whose best clear is among beatoraja's clear types first..last.
    std::optional<int> clearCount(int first, int last) const noexcept {
        if (!lamps) return std::nullopt;
        int sum = 0;
        for (int lamp = 0; lamp <= 8; ++lamp)
            if (irBeatorajaClear(lamp) >= first && irBeatorajaClear(lamp) <= last) sum += (*lamps)[static_cast<std::size_t>(lamp)];
        return sum;
    }
    // Percent of the players, or its first decimal.
    std::optional<int> share(std::optional<int> count_, bool afterDot) const noexcept {
        if (!count_ || !players || *players <= 0) return std::nullopt;
        return afterDot ? static_cast<int>(*count_ * 1000LL / *players % 10) : static_cast<int>(*count_ * 100LL / *players);
    }

    // LR2 select screen: 92 rank, 93 players, 94 clear rate, 200 players, and 210-219 as count and rate
    // pairs for FAILED, EASY, CLEAR, HARD and FULL COMBO.
    static constexpr bool isLr2SelectNumber(int id) noexcept {
        return (id >= 92 && id <= 94) || id == 200 || (id >= 210 && id <= 219);
    }
    // LR2 result screen: 179 rank, 180 players, 181 clear rate, 182 the rank before this play.
    static constexpr bool isLr2ResultNumber(int id) noexcept { return id >= 179 && id <= 182; }
    std::optional<int> lr2Number(int id) const noexcept {
        if (id == 92 || id == 179) return rank;
        if (id == 93 || id == 180 || id == 200) return players;
        if (id == 94 || id == 181) return share(clearCount(2, 10), false);
        if (id == 182) return previousRank;
        if (id < 210 || id > 219) return std::nullopt;
        // Assist counts as EASY and EX HARD as HARD, as the song list's own lamps do.
        constexpr int first[]{1, 2, 5, 6, 8}, last[]{1, 4, 5, 7, 10};
        const int kind = (id - 210) / 2;
        const auto counted = clearCount(first[kind], last[kind]);
        return id % 2 ? share(counted, false) : counted;
    }

private:
    // beatoraja's per-clear IDs: count, rate and first decimal, for clear types first..last.
    struct ClearIds { int count, rate, afterDot, first, last; };
    static constexpr ClearIds clearIds[]{
        {202, 203, 230, 0, 0}, {210, 211, 234, 1, 1}, {204, 205, 231, 2, 2}, {206, 207, 232, 3, 3},
        {212, 213, 235, 4, 4}, {214, 215, 236, 5, 5}, {216, 217, 237, 6, 6}, {208, 209, 233, 7, 7},
        {218, 219, 238, 8, 8}, {222, 223, 239, 9, 9}, {224, 225, 240, 10, 10},
        {226, 227, 241, 2, 10}, {228, 229, 242, 8, 10}};

public:
    static constexpr bool isBeatorajaNumber(int ref) noexcept {
        if ((ref >= 179 && ref <= 182) || ref == 200 || (ref >= 380 && ref <= 399)) return true;
        for (const auto& ids : clearIds)
            if (ref == ids.count || ref == ids.rate || ref == ids.afterDot) return true;
        return false;
    }
    std::optional<int> beatorajaNumber(int ref) const noexcept {
        if (ref == 179) return rank;
        if (ref == 180 || ref == 200) return players;
        if (ref == 181) return share(clearCount(2, 10), false);
        if (ref == 182) return previousRank;
        if (ref >= 380 && ref <= 399) {
            const auto row = offset + static_cast<std::size_t>(ref % 10);
            if (row >= rowCount) return std::nullopt;
            return ref < 390 ? rows[row].exScore : rows[row].rank;
        }
        for (const auto& ids : clearIds) {
            if (ref == ids.count) return clearCount(ids.first, ids.last);
            if (ref == ids.rate) return share(clearCount(ids.first, ids.last), false);
            if (ref == ids.afterDot) return share(clearCount(ids.first, ids.last), true);
        }
        return std::nullopt;
    }
    // Image index 390-399: the clear type of that row, or -1 without one.
    static constexpr bool isBeatorajaClearImage(int ref) noexcept { return ref >= 390 && ref <= 399; }
    int beatorajaClearImage(int ref) const noexcept {
        const auto row = offset + static_cast<std::size_t>(ref - 390);
        return isBeatorajaClearImage(ref) && row < rowCount && rows[row].lamp ? irBeatorajaClear(rows[row].lamp) : -1;
    }
    // Strings 120-129 the row names, 1020 the ranking's name and 1021 the signed-in player.
    static constexpr bool isBeatorajaText(int ref) noexcept { return (ref >= 120 && ref <= 129) || ref == 1020 || ref == 1021; }
    std::wstring beatorajaText(int ref) const {
        if (ref == 1020) return status == IrStatus::Offline ? L"" : L"Soluthm IR";
        if (ref == 1021) return player;
        const auto row = offset + static_cast<std::size_t>(ref - 120);
        return ref >= 120 && ref <= 129 && row < rowCount ? rows[row].name : L"";
    }
};

} // namespace soluthm::skin
