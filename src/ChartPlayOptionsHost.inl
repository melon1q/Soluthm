// "Save / load play options" of the top menu bar's chart menu.
std::filesystem::path chartPlayOptionsFile() { return favoritesFile().parent_path() / L"chart-play-options.ini"; }

// The settings behind bms::chartPlayOptionNames, all but the last (the green number).
constexpr std::array<int, bms::chartPlayOptionNames.size() - 1> chartPlayOptionSettings{
    ID_GROOVE_GAUGE, ID_GAUGE_AUTO_SHIFT, ID_GAUGE_SHIFT_BOTTOM, ID_LANE_OPTION, ID_LANE_OPTION_2P, ID_DP_OPTION,
    ID_AUTO_SCRATCH, ID_AUTO_SCRATCH_2P, ID_HI_SPEED_FIX, ID_SPEED, ID_LANE_COVER, ID_LANE_HIDDEN};

std::wstring chartPlayOptionsKey(int index) {
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return {};
    const auto& chart = gCharts[static_cast<std::size_t>(index)];
    auto key = bms::FavoriteSet::key("sha256:", chart.sha256);
    if (key.empty()) key = bms::FavoriteSet::key("md5:", chart.md5);
    return std::wstring(key.begin(), key.end()); // ASCII
}

void saveSelectedPlayOptions() {
    bms::ChartPlayOptions values{};
    for (size_t i = 0; i < chartPlayOptionSettings.size(); ++i) values[i] = readSettingValue(chartPlayOptionSettings[i]);
    values.back() = gGreenTarget;
    const bool saved = bms::saveChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()), values);
    setStatus(chartUiText(saved ? L"플레이 옵션을 저장했습니다." : L"플레이 옵션을 저장하지 못했습니다."));
}

void loadSelectedPlayOptions() {
    const auto values = bms::loadChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()));
    if (!values) return;
    bool applied = true;
    for (size_t i = 0; i < chartPlayOptionSettings.size(); ++i)
        applied = applyNativeSetting(chartPlayOptionSettings[i], (*values)[i]) && applied;
    gGreenTarget = std::clamp(values->back(), 0, 2000);
    if (!gSettingsFile.empty())
        WritePrivateProfileStringW(L"PlayTools", L"Green", std::to_wstring(gGreenTarget).c_str(), gSettingsFile.c_str());
    triggerSystemSound(bms::SystemSound::OptionChange); // skins show no status line
    if (applied) setStatus(chartUiText(L"플레이 옵션을 불러왔습니다."));
}
