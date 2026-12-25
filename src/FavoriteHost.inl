// Favorite charts in the host (the model and its file: Favorites.h). F8 on the select screen adds or removes the
// selected chart; the ROOT folder FAVORITE lists them. Favorites are looked up by chart hash, so the list is the
// same after a rescan. Included from Main.cpp ahead of the song list's row code.
constexpr int favoriteFolderId = -6000000; // list ID of the ROOT folder row: below the course folders' IDs (see navigateSongFolder)
bool gFavoriteFolder = false;              // select screen: inside the FAVORITE folder
bms::FavoriteSet gFavorites;
bool gFavoritesLoaded = false;

std::filesystem::path favoritesFile() {
    return (gSettingsFile.empty() ? executableFolder() : gSettingsFile.parent_path()) / L"favorites.txt";
}
bms::FavoriteSet& favoriteSet() {
    if (!gFavoritesLoaded) { gFavorites.load(favoritesFile()); gFavoritesLoaded = true; }
    return gFavorites;
}
bool isFavoriteChart(const bms::Chart& chart) { return favoriteSet().contains(chart.md5, chart.sha256); }

// Ignored charts (the third state of LR2 button 90) leave every list except the ROOT folder IGNORE.
constexpr int ignoreFolderId = favoriteFolderId - 1;
bool gIgnoreFolder = false;
bms::FavoriteSet gIgnored;
bool gIgnoredLoaded = false;
std::filesystem::path ignoredFile() { return favoritesFile().parent_path() / L"ignored.txt"; }
bms::FavoriteSet& ignoredSet() {
    if (!gIgnoredLoaded) { gIgnored.load(ignoredFile()); gIgnoredLoaded = true; }
    return gIgnored;
}
// Every list rebuild asks this of every chart: with nothing ignored, skip the hash comparison.
bool isIgnoredChart(const bms::Chart& chart) { return ignoredSet().size() != 0 && ignoredSet().contains(chart.md5, chart.sha256); }
size_t ignoredChartCount() {
    size_t count = 0;
    for (const auto& chart : gCharts) if (chart.playable && isIgnoredChart(chart)) ++count;
    return count;
}
// Before a change: a list that could not be read is read again. False while a file still cannot be read.
bool favoriteListsReady() {
    if (favoriteSet().unread()) gFavorites.load(favoritesFile());
    if (ignoredSet().unread()) gIgnored.load(ignoredFile());
    return !gFavorites.unread() && !gIgnored.unread();
}
// Inside the FAVORITE or IGNORE folder only its charts show (a group keeps just those as variants);
// everywhere else the ignored charts are left out.
bool chartInFavorites(const bms::Chart& chart) {
    if (gIgnoreFolder) return isIgnoredChart(chart);
    return !isIgnoredChart(chart) && (!gFavoriteFolder || isFavoriteChart(chart));
}
std::wstring favoriteFolderLabel() {
    size_t count = 0;
    for (const auto& chart : gCharts) if (chart.playable && isFavoriteChart(chart) && !isIgnoredChart(chart)) ++count;
    return L"FAVORITE  (" + std::to_wstring(count) + L")";
}
