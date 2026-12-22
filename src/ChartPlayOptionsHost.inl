// "Save / load / reset play options" of the top menu bar's chart menu.
std::filesystem::path chartPlayOptionsFile() { return favoritesFile().parent_path() / L"chart-play-options.ini"; }

// The settings behind the first names of bms::chartPlayOptionNames.
constexpr std::array<int, bms::chartPlaySettingCount> chartPlayOptionSettings{
    ID_GROOVE_GAUGE, ID_GAUGE_AUTO_SHIFT, ID_GAUGE_SHIFT_BOTTOM, ID_LANE_OPTION, ID_LANE_OPTION_2P, ID_DP_OPTION,
    ID_AUTO_SCRATCH, ID_AUTO_SCRATCH_2P, ID_HI_SPEED_FIX, ID_SPEED, ID_LANE_COVER, ID_LANE_HIDDEN, ID_BPM_GUIDE};

std::wstring chartPlayOptionsKey(int index) {
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return {};
    const auto& chart = gCharts[static_cast<std::size_t>(index)];
    auto key = bms::FavoriteSet::key("sha256:", chart.sha256);
    if (key.empty()) key = bms::FavoriteSet::key("md5:", chart.md5);
    return std::wstring(key.begin(), key.end()); // ASCII
}

void saveSelectedPlayOptions() {
    bms::ChartPlayOptions options;
    for (size_t i = 0; i < chartPlayOptionSettings.size(); ++i) options.values[i] = readSettingValue(chartPlayOptionSettings[i]);
    const int tools[]{gGreenTarget, gNoMine, gLegacy, gExpandJudge, gJudgeArea, gExtraNoteDepth, gExtraLongNote, gLnChoice};
    static_assert(std::size(tools) == bms::chartPlayOptionNames.size() - bms::chartPlaySettingCount);
    std::copy(std::begin(tools), std::end(tools), options.values.begin() + bms::chartPlaySettingCount);
    options.trainer = gTrainer;
    const bool saved = bms::saveChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()), options);
    setStatus(chartUiText(saved ? L"플레이 옵션을 저장했습니다." : L"플레이 옵션을 저장하지 못했습니다."));
}

// Forgets the chart's saved set only; the options in use stay as they are.
void removeSelectedPlayOptions() {
    const bool removed = bms::removeChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()));
    setStatus(chartUiText(removed ? L"저장한 플레이 옵션을 지웠습니다." : L"저장한 플레이 옵션을 지우지 못했습니다."));
}

void loadSelectedPlayOptions() {
    const auto options = bms::loadChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()));
    if (!options || gSettingsFile.empty()) return;
    bool applied = true;
    for (size_t i = 0; i < chartPlayOptionSettings.size(); ++i)
        applied = applyNativeSetting(chartPlayOptionSettings[i], options->values[i]) && applied;
    // The rest live in the settings file, where loadPlayRecords reads and range-checks them, together with
    // the records of the rules they select.
    for (size_t i = bms::chartPlaySettingCount; i < bms::chartPlayOptionNames.size(); ++i) {
        const auto* name = bms::chartPlayOptionNames[i];
        const bool ln = std::wstring_view(name) == L"LnChoice";
        applied = WritePrivateProfileStringW(ln ? L"Gameplay" : L"PlayTools", name,
            std::to_wstring(options->values[i]).c_str(), gSettingsFile.c_str()) && applied;
    }
    applied = WritePrivateProfileStringW(L"PlayTools", L"Trainer",
        bms::validTrainer(options->trainer) ? options->trainer.c_str() : L"", gSettingsFile.c_str()) && applied;
    gScoreSource = 0;
    loadPlayRecords();
    rebuildChartRecordKeys();
    irSkinInvalidate();
    rebuildSongRows(selectedGroupIndex());
    InvalidateRect(gWindow, nullptr, FALSE);
    triggerSystemSound(bms::SystemSound::OptionChange); // skins show no status line
    setStatus(chartUiText(applied ? L"플레이 옵션을 불러왔습니다." : L"일부 플레이 옵션을 불러오지 못했습니다."));
}
