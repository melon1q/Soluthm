#pragma once
#include <array>
#include "skin/SkinPackage.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Partial beatoraja JSON skin support (play screens only).
// The beatoraja .json play skin is converted into the container-neutral SkinPackage
// model and then validated by SkinLoader::prepare, like any native package.
// A 7KEY note set can supply lane geometry and note images; see docs/BeatorajaSkinSupport.md.
namespace soluthm::skin::beatoraja {
// "soluthm" block extension (docs/SoluthmSkinExtension-v1-draft.md): the version this build reads, and the
// select button id of each named action. Negative, because a plain beatoraja "act" is clamped to 0 or more.
inline constexpr int soluthmExtensionVersion = 1;
inline constexpr int soluthmAccuracyLimitAction = -100;
// BMZ's select action that starts today's statistics (numbers 1930-1942) over; the one negative "act" kept.
inline constexpr int beatorajaBmzDailyResetAction = -10100;
// Lenient text cleanup for libGDX-style JSON: comments and trailing commas are removed.
std::wstring sanitizeJson(const std::wstring& text);
// Routes .luaskin files and JSON files with a Beatoraja destination to the converter.
bool isBeatorajaSkin(const std::filesystem::path& file) noexcept;
struct ConvertResult {
    LoadResult loaded;                 // validated package (Play screen only)
    std::vector<std::string> notes;    // skipped/unsupported parts, for diagnostics
};
// target: ScreenKind::Play accepts play skins (type 0-4, 16, 17); ScreenKind::Result accepts result skins (type 7).
ConvertResult convert(const std::filesystem::path& file, Limits limits = {}, ScreenKind target = ScreenKind::Play) noexcept;
// Header of a Beatoraja skin file (type, name, author) for skin lists. Empty when it is not one.
// bmz: it uses BMZ's extensions (the `bmz` table or bmz... fields, BMZ value numbers, or a 4/6/8KEYS play type).
struct SkinHeader { int type = -1; std::string name, author; bool bmz = false; };
// What a skin list writes before the name.
inline const char* formatTag(const SkinHeader& header) noexcept { return header.bmz ? "[BMZ] " : "[beatoraja] "; }
std::optional<SkinHeader> readHeader(const std::filesystem::path& file) noexcept;
// A skin's custom options (property), file choices (filepath) and offsets with the selections stored in
// <skin file>.options.json, which convert() reads. Empty when the file is not a readable beatoraja skin.
struct SkinCustomization {
    struct Option { std::wstring name; std::vector<std::wstring> items; std::size_t selected{}; };
    struct File { std::wstring name; std::vector<std::wstring> choices; std::size_t selected{}; }; // file names
    struct Offset { std::wstring name; std::array<bool,6> axes{}; std::array<int,6> values{}; };    // x y w h r a
    std::vector<Option> options;
    std::vector<File> files;
    std::vector<Offset> offsets;
};
std::optional<SkinCustomization> readCustomization(const std::filesystem::path& file) noexcept;
bool saveCustomization(const std::filesystem::path& file, const SkinCustomization& customization) noexcept;
// beatoraja/LR2 reference IDs mapped to Soluthm binding names (empty when unsupported).
const char* numberBinding(int ref, ScreenKind screen = ScreenKind::Play) noexcept;
const char* textBinding(int ref) noexcept;
}
