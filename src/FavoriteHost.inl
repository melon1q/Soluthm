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
// Inside the FAVORITE folder only the favorites show (a group keeps just its favorite charts as variants).
bool chartInFavorites(const bms::Chart& chart) { return !gFavoriteFolder || isFavoriteChart(chart); }
std::wstring favoriteFolderLabel() {
    size_t count = 0;
    for (const auto& chart : gCharts) if (chart.playable && isFavoriteChart(chart)) ++count;
    return L"FAVORITE  (" + std::to_wstring(count) + L")";
}
