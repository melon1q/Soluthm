#pragma once
#include "BmsParser.h"
#include <filesystem>

namespace soluthm {

// A song folder's description file: a readme*.txt if there is one, otherwise the first .txt by name.
// Empty when the folder has none.
inline std::filesystem::path findSongDocument(const std::filesystem::path& directory) {
    std::filesystem::path result;
    std::error_code error;
    const std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator it(directory, error); !error && it != end; it.increment(error)) {
        std::error_code entryError;
        if (bms::toLower(it->path().extension().wstring()) != L".txt" || !it->is_regular_file(entryError)) continue;
        if (bms::toLower(it->path().stem().wstring()).starts_with(L"readme")) return it->path();
        if (result.empty() || it->path() < result) result = it->path();
    }
    return result;
}

}
