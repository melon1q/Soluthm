#pragma once
#include "skin/SkinPackage.h"
#include <filesystem>
#include <string>
#include <vector>

// Partial beatoraja JSON skin support (play screens only).
// The beatoraja .json play skin is converted into the container-neutral SkinPackage
// model and then validated by SkinLoader::prepare, like any native package.
// Notes, lanes, judgement, gauge and BGA stay engine-drawn; see docs/BeatorajaSkinSupport.md.
namespace soluthm::skin::beatoraja {
// Lenient text cleanup for libGDX-style JSON: comments and trailing commas are removed.
std::wstring sanitizeJson(const std::wstring& text);
// True if the file looks like a beatoraja JSON skin (".json" with a "destination" array).
bool isBeatorajaSkin(const std::filesystem::path& file) noexcept;
struct ConvertResult {
    LoadResult loaded;                 // validated package (Play screen only)
    std::vector<std::string> notes;    // skipped/unsupported parts, for diagnostics
};
ConvertResult convert(const std::filesystem::path& file, Limits limits = {}) noexcept;
// beatoraja/LR2 reference IDs mapped to Soluthm binding names (empty when unsupported).
const char* numberBinding(int ref) noexcept;
const char* textBinding(int ref) noexcept;
}
