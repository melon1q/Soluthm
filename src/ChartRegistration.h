#pragma once

#include "ChartRules.h"
#include <cstddef>
#include <filesystem>

// Which charts the IR can register for a player, by file hash and a note count that a second source can confirm.
namespace bms::ir {

// The server's default limit for an uploaded chart file; a larger file is registered by the operator.
inline constexpr std::size_t maxRegistrationBytes = 262144;

// Why a chart must be registered by hand, or null when it may be registered automatically. A RANDOM chart has a
// hash per branch that no outside source knows, and an HCN chart needs a combo limit above its note count.
inline const char* registrationBlocker(const Chart& chart) {
    if (!chart.randomSelections.empty()) return "RANDOM chart requires registration per branch";
    for (const auto& note : chart.notes)
        if (note.longNote() && note.mode == LongNoteMode::HCN) return "HCN chart requires a verified combo_limit";
    return nullptr;
}

// The file formats whose SHA-256 is the hash of the file itself; the server checks the uploaded bytes against it.
inline bool uploadableFormat(const std::filesystem::path& path) {
    auto extension = path.extension().wstring();
    for (auto& ch : extension)
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    return extension == L".bms" || extension == L".bme" || extension == L".bml" || extension == L".pms";
}

} // namespace bms::ir
