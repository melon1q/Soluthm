#pragma once
// What the Tools menu computes, kept apart from its windows (LibraryToolsHost.inl):
// problems of one parsed chart, and groups of byte-identical chart files.
#include "BmsParser.h"
#include "ChartHash.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>

namespace bms::tools {
// Ordered from the worst.
enum class Severity { Unplayable, MissingResource, ChartError, Notice };
struct Problem { Severity severity; std::wstring detail; };

inline std::wstring fileList(const std::vector<std::filesystem::path>& files) {
    constexpr size_t shown = 20; // a broken folder can miss thousands
    std::wstring text;
    for (size_t i = 0; i < files.size() && i < shown; ++i) text += (i ? L", " : L"") + files[i].filename().wstring();
    if (files.size() > shown) text += L" … +" + std::to_wstring(files.size() - shown);
    return std::to_wstring(files.size()) + L" · " + text;
}

// The result must come from a parser without asset recovery, or substituted files hide what is missing.
inline std::vector<Problem> chartProblems(const ParseResult& parsed) {
    const auto& chart = parsed.chart;
    std::vector<Problem> problems;
    if (!chart.playable)
        problems.push_back({Severity::Unplayable, chart.blockReason.empty() && !parsed.errors.empty() ? parsed.errors.front() : chart.blockReason});
    if (!chart.missingSampleFiles.empty())
        problems.push_back({Severity::MissingResource, L"WAV " + fileList(chart.missingSampleFiles)});
    // An empty #BANNER or #VIDEOFILE leaves the chart's own folder behind, which is no missing file.
    std::vector<std::filesystem::path> images;
    const auto addImage = [&](const std::filesystem::path& file) {
        if (file.has_filename() && !readableAssetExists(file) && std::find(images.begin(), images.end(), file) == images.end())
            images.push_back(file);
    };
    for (const auto& file : chart.missingImageFiles) addImage(file);
    for (const auto& file : {chart.banner, chart.titleImage, chart.finishImage, chart.fallbackVideo}) addImage(file);
    if (!images.empty()) problems.push_back({Severity::MissingResource, L"BMP/BGA " + fileList(images)});
    std::wstring errors;
    size_t count = 0;
    for (const auto* list : {&parsed.errors, &parsed.warnings}) for (const auto& error : *list) {
        // Already listed above by file name, or as why the chart can not be played.
        if (error.starts_with(L"음원 파일을 찾을 수 없습니다:") || error == chart.blockReason) continue;
        // A declared BMP is listed by file name; an undefined one has only this message.
        constexpr std::wstring_view bga = L"BGA 파일을 찾을 수 없습니다: ";
        if (error.starts_with(bga) && chart.bitmaps.contains(error.substr(bga.size()))) continue;
        if (++count <= 3) errors += (errors.empty() ? L"" : L" / ") + error;
    }
    if (count > 3) errors += L" … +" + std::to_wstring(count - 3);
    if (count) problems.push_back({Severity::ChartError, errors});
    if (!chart.silentSampleIds.empty())
        problems.push_back({Severity::Notice, L"#WAV " + std::to_wstring(chart.silentSampleIds.size())});
    return problems;
}

struct ChartFile {
    std::filesystem::path path;
    std::wstring title, md5, sha256;
};
inline const std::wstring& contentHash(const ChartFile& file) { return file.sha256.empty() ? file.md5 : file.sha256; }
using DuplicateGroup = std::vector<ChartFile>;

inline std::wstring pathKey(const std::filesystem::path& path) { return toLower(path.lexically_normal().wstring()); }

// Files with the same bytes. A file listed twice (overlapping song folders) is one file, not a copy.
inline std::vector<DuplicateGroup> duplicateGroups(const std::vector<ChartFile>& files) {
    std::set<std::wstring> seen;
    std::map<std::wstring, DuplicateGroup> byHash;
    for (const auto& file : files)
        if (!contentHash(file).empty() && seen.insert(pathKey(file.path)).second) byHash[contentHash(file)].push_back(file);
    std::vector<DuplicateGroup> groups;
    for (auto& [hash, group] : byHash) {
        if (group.size() < 2) continue;
        std::sort(group.begin(), group.end(), [](const auto& a, const auto& b) { return pathKey(a.path) < pathKey(b.path); });
        groups.push_back(std::move(group));
    }
    std::stable_sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) {
        return toLower(a.front().title) < toLower(b.front().title);
    });
    return groups;
}

inline std::wstring fileHash(const std::filesystem::path& path, size_t length) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > (64u << 20)) return {}; // no chart is this large
    std::ifstream input(path, std::ios::binary);
    std::vector<char> bytes(static_cast<size_t>(size));
    if (!input || (size && !input.read(bytes.data(), static_cast<std::streamsize>(size)))) return {};
    const auto hashes = chartHashes(bytes);
    return length == 32 ? hashes.md5 : hashes.sha256;
}

// Checked against the disk, not the library's cache, right before deleting: every selected file is still
// the group's content, and a file with that content stays that is none of the selected ones under another
// path (a song folder registered twice through a junction or drive letter). False if any selected file
// fails, so nothing is deleted.
inline bool safeToRemove(const std::vector<DuplicateGroup>& groups, const std::set<std::wstring>& selected) {
    size_t found = 0;
    for (const auto& group : groups) {
        std::vector<const ChartFile*> remove, keep;
        for (const auto& file : group) (selected.contains(pathKey(file.path)) ? remove : keep).push_back(&file);
        if (remove.empty()) continue;
        found += remove.size();
        for (const auto* target : remove)
            if (fileHash(target->path, contentHash(*target).size()) != contentHash(*target)) return false;
        if (std::none_of(keep.begin(), keep.end(), [&](const ChartFile* other) {
            return std::none_of(remove.begin(), remove.end(), [&](const ChartFile* target) {
                std::error_code error;
                return std::filesystem::equivalent(target->path, other->path, error) || error;
            }) && fileHash(other->path, contentHash(*other).size()) == contentHash(*other);
        })) return false;
    }
    return found && found == selected.size();
}
} // namespace bms::tools
