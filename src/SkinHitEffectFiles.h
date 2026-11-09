#pragma once

#include <filesystem>
#include <map>
#include <climits>

inline std::map<int, std::filesystem::path> skinHitEffectFiles(const std::filesystem::path& root) {
    std::map<int, std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(root / L"HitEffects", error), end;
        !error && it != end; it.increment(error)) {
        const auto path = it->path();
        if (_wcsicmp(path.extension().c_str(), L".png") != 0 || !it->is_regular_file(error)) continue;
        const auto stem = path.stem().wstring();
        if (stem.empty() || stem.front() == L'0' || stem.find_first_not_of(L"0123456789") != std::wstring::npos) continue;
        const auto number = std::wcstoll(stem.c_str(), nullptr, 10);
        if (number <= INT_MAX) files.emplace(static_cast<int>(number), path);
    }
    return files;
}
