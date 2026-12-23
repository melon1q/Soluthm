#pragma once
#include <climits>
#include <filesystem>
#include <system_error>
#include <vector>

namespace bms {
enum class WalkStep { Enter, Skip, Stop };

// Visits everything under root, parents before their contents, as recursive_directory_iterator does. That
// iterator turns into the end iterator on the first folder it cannot open, which silently drops every later
// folder; here only the failing folder is lost and unreadable(folder) is told about it. Folders without
// access permission are passed over silently, and links and junctions are not followed.
// visit(entry, depth) decides whether a folder is entered; its answer for a file only matters when it is Stop.
template <class Visit, class Unreadable>
void walkDirectory(const std::filesystem::path& root, Visit&& visit, Unreadable&& unreadable, int maxDepth = INT_MAX) {
    namespace fs = std::filesystem;
    struct Level { fs::path folder; fs::directory_iterator at; };
    std::vector<Level> levels;
    const auto open = [&](const fs::path& folder) {
        std::error_code error;
        fs::directory_iterator at(folder, fs::directory_options::skip_permission_denied, error);
        if (error) unreadable(folder);
        else levels.push_back({folder, std::move(at)});
    };
    open(root);
    while (!levels.empty()) {
        auto& level = levels.back();
        if (level.at == fs::directory_iterator{}) { levels.pop_back(); continue; }
        const fs::directory_entry entry = *level.at;
        std::error_code error;
        level.at.increment(error); // an error ends this folder only
        if (error) unreadable(level.folder);
        const int depth = static_cast<int>(levels.size()) - 1;
        const auto step = visit(entry, depth);
        if (step == WalkStep::Stop) return;
        if (step == WalkStep::Skip || depth >= maxDepth) continue;
        std::error_code status;
        const auto type = entry.symlink_status(status).type();
        if (!status && type == fs::file_type::directory) open(entry.path());
    }
}
} // namespace bms
