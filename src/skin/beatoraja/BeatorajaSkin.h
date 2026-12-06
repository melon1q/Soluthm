#pragma once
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
struct SkinHeader { int type = -1; std::string name, author; };
std::optional<SkinHeader> readHeader(const std::filesystem::path& file) noexcept;
// beatoraja/LR2 reference IDs mapped to Soluthm binding names (empty when unsupported).
const char* numberBinding(int ref, ScreenKind screen = ScreenKind::Play) noexcept;
const char* textBinding(int ref) noexcept;
}
