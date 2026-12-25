// Favorite charts: the hash keys, the toggle and the file.
#include "Favorites.h"
#include "ChartPlayOptions.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <windows.h>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << "\n"; }
}
const std::wstring md5(32, L'a'), md5Upper(32, L'A'), other(32, L'b'), sha(64, L'c');
} // namespace

void chartPlayOptionTests() {
    const auto file = std::filesystem::temp_directory_path() / L"soluthm-chart-play-options-test.ini";
    std::filesystem::remove(file);
    const std::wstring first = L"sha256:" + sha, second = L"md5:" + md5;
    bms::ChartPlayOptions hard{{2, 0, 1, 2, 0, 0, 0, 0, 3, 10, 25, 0, 1, 300, 1, 0, 1, 0, 2, 1, 3}, L"1xx4xxx"};
    auto mirror = hard;
    mirror.values[3] = 1;
    mirror.trainer.clear();
    check(!bms::loadChartPlayOptions(file, first), "nothing is saved at first");
    check(bms::saveChartPlayOptions(file, first, hard) && bms::saveChartPlayOptions(file, second, mirror), "options are saved");
    check(bms::loadChartPlayOptions(file, first) == hard && bms::loadChartPlayOptions(file, second) == mirror, "each chart loads its own options");
    check(bms::saveChartPlayOptions(file, first, mirror) && bms::loadChartPlayOptions(file, first) == mirror, "saving again replaces the one slot");
    check(!bms::saveChartPlayOptions(file, L"", hard) && !bms::loadChartPlayOptions(file, L""), "a chart with no hash has no slot");
    check(bms::removeChartPlayOptions(file, first) && !bms::loadChartPlayOptions(file, first) &&
        bms::loadChartPlayOptions(file, second).has_value(), "reset frees only that chart's slot");
    std::filesystem::remove(file);
}

int main() {
    chartPlayOptionTests();
    bms::FavoriteSet set;
    check(!set.contains(md5, sha) && set.size() == 0, "empty at first");
    check(set.toggle(md5, sha) && set.contains(md5, sha) && set.size() == 1, "toggled on, stored once under the SHA-256");
    check(set.contains(L"", sha) && set.contains(md5, L"") == false, "SHA-256 alone finds it; the MD5 alone does not (only the SHA-256 was stored)");
    check(!set.toggle(md5, sha) && !set.contains(md5, sha) && set.size() == 0, "toggled off");

    check(set.toggle(md5, L"") && set.contains(md5Upper, L"") && set.size() == 1, "MD5 is the fallback key, case does not matter");
    check(set.contains(md5, sha), "a chart that later gets a SHA-256 still matches by its MD5");
    check(!set.toggle(md5, sha) && set.size() == 0, "removing by either hash clears both keys");

    check(!set.toggle(L"", L"") && set.size() == 0, "a chart with no hash is never added");
    check(!set.toggle(L"not-hex!", L"") && set.size() == 0 && !bms::FavoriteSet::hasHash(L"zz", L""), "text that is not a hash is no key");
    check(bms::FavoriteSet::hasHash(md5, L"") && bms::FavoriteSet::hasHash(L"", sha), "hasHash");

    set.toggle(md5, sha);
    set.toggle(other, L"");
    const auto file = std::filesystem::temp_directory_path() / L"soluthm-favorites-test" / L"favorites.txt";
    std::filesystem::remove_all(file.parent_path());
    check(set.save(file) && std::filesystem::exists(file), "saved (the folder is created)");
    bms::FavoriteSet loaded;
    check(loaded.load(file) && loaded.size() == 2 && loaded.contains(md5, sha) && loaded.contains(other, L"") && !loaded.contains(L"", L""), "loaded back");

    { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << "sha256:" << std::string(64, 'd') << "\r\njunk\r\nmd5:xyz\r\n\r\nmd5:" << std::string(32, 'e') << "\r\n"; }
    check(loaded.load(file) && loaded.size() == 2 && loaded.contains(L"", std::wstring(64, L'd')) && loaded.contains(std::wstring(32, L'e'), L""), "bad lines are skipped, CRLF is fine");
    bms::FavoriteSet missing;
    check(!missing.load(file.parent_path() / L"none.txt") && missing.size() == 0, "a missing file is an empty set");
    check(!missing.unread(), "a missing file can be written");
    {
        // Another program holds the file while it is first read: the list must survive the next save.
        const HANDLE lock = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        check(lock != INVALID_HANDLE_VALUE && !missing.load(file) && missing.unread(), "a locked file is unread, not empty");
        CloseHandle(lock);
        missing.toggle(md5, sha);
        check(!missing.save(file) && loaded.load(file) && loaded.size() == 2, "an unread list was saved over the file");
        check(missing.load(file) && !missing.unread() && missing.size() == 2 && (missing.toggle(md5, sha), missing.save(file)) &&
            loaded.load(file) && loaded.size() == 3, "a list that could be read again is saved whole");
    }
    std::filesystem::remove_all(file.parent_path());

    if (failures == 0) std::cout << "BmsFavoritesTests passed\n";
    return failures == 0 ? 0 : 1;
}
