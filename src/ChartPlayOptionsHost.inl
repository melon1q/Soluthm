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

// The options in use now.
bms::ChartPlayOptions currentPlayOptions() {
    bms::ChartPlayOptions options;
    for (size_t i = 0; i < chartPlayOptionSettings.size(); ++i) options.values[i] = readSettingValue(chartPlayOptionSettings[i]);
    const int tools[]{gGreenTarget, gNoMine, gLegacy, gExpandJudge, gJudgeArea, gExtraNoteDepth, gExtraLongNote, gLnChoice};
    static_assert(std::size(tools) == bms::chartPlayOptionNames.size() - bms::chartPlaySettingCount);
    std::copy(std::begin(tools), std::end(tools), options.values.begin() + bms::chartPlaySettingCount);
    options.trainer = gTrainer;
    return options;
}

// Lists the options in a window that follows the light or dark theme. It only informs; nothing is asked.
void showPlayOptions(const wchar_t* heading, const bms::ChartPlayOptions& options) {
    const int index = chartWindowIndex();
    if (gChartWindow || index < 0) return;
    const auto& [gauge, autoShift, bottom, lane, lane2P, dp, scratch, scratch2P, speedFix, speed, cover, hidden, bpmGuide,
        green, noMine, legacy, expandJudge, judgeArea, extraNote, extraLong, ln] = options.values;
    const auto onOff = [](int value) { return std::wstring(value ? L"ON" : L"OFF"); };
    const auto percent = [](int value) { return value ? std::to_wstring(value) + L"%" : std::wstring(L"OFF"); };
    constexpr const wchar_t* speedFixes[]{L"끔", L"시작 BPM", L"최대 BPM", L"주 BPM", L"최소 BPM", L"일정 (BPM 변화 무시)"};
    constexpr const wchar_t* longNotes[]{L"AUTO LN", L"AUTO CN", L"AUTO HCN", L"FORCE LN", L"FORCE CN", L"FORCE HCN"};
    constexpr const wchar_t* extraLongNames[]{L"OFF", L"REMOVE LN", L"ADD LN", L"ADD CN", L"ADD HCN", L"ADD ALL"};
    const auto named = [](const auto& names, int value) {
        return std::wstring(value >= 0 && value < static_cast<int>(std::size(names)) ? names[value] : L"-");
    };
    ChartInfoSection gaugeSection{L"게이지", {
        {L"게이지", grooveGaugeModeName(static_cast<GrooveGaugeMode>(gauge))},
        {L"자동 변환", chartUiText(gaugeAutoShiftName(autoShift))},
        {L"변환 하한", grooveGaugeModeName(grooveModeFor(static_cast<soluthm::independent_gauge::Kind>(bottom)))}}};
    ChartInfoSection arrangement{L"배치", {
        {L"1P 배치", bms::laneOptionName(bms::laneOptionFromInt(lane))},
        {L"2P 배치", bms::laneOptionName(bms::laneOptionFromInt(lane2P))},
        {L"DP 옵션", bms::dpOptionName(bms::dpOptionFromInt(dp))},
        {L"1P 오토 스크래치", onOff(scratch)}, {L"2P 오토 스크래치", onOff(scratch2P)},
        {L"7KEY 트레이너", options.trainer.empty() ? std::wstring(L"OFF") : options.trainer}}};
    ChartInfoSection screen{L"화면", {
        {L"하이스피드 고정", chartUiText(named(speedFixes, speedFix))}, {L"배속", chartNumber(speed / 4.0)},
        {L"녹색 숫자", green ? std::to_wstring(green) : std::wstring(L"OFF")},
        {L"레인 커버", percent(cover)}, {L"HIDDEN", percent(hidden)}, {L"BPM 가이드", onOff(bpmGuide)}}};
    ChartInfoSection rules{L"규칙 · 어시스트", {
        {L"LN 방식", named(longNotes, ln)}, {L"NO MINE", onOff(noMine)}, {L"LEGACY NOTE", onOff(legacy)},
        {L"EXPAND JUDGE", onOff(expandJudge)}, {L"JUDGE AREA", onOff(judgeArea)},
        {L"EX NOTE", extraNote ? L"LEVEL " + std::to_wstring(extraNote) : std::wstring(L"OFF")},
        {L"EX LONG NOTE", named(extraLongNames, extraLong)}}};
    for (auto* section : {&gaugeSection, &arrangement, &screen, &rules}) {
        section->title = chartUiText(section->title);
        for (auto& row : section->rows) row.label = chartUiText(row.label);
    }
    gChartInfo = {std::vector<ChartInfoSection>{std::move(gaugeSection), std::move(arrangement)},
        std::vector<ChartInfoSection>{std::move(screen), std::move(rules)}, {}};
    showChartSections(chartUiText(heading) + L" - " + gCharts[static_cast<std::size_t>(index)].title, ui(640));
}

void saveSelectedPlayOptions() {
    const auto options = currentPlayOptions();
    const bool saved = bms::saveChartPlayOptions(chartPlayOptionsFile(), chartPlayOptionsKey(chartWindowIndex()), options);
    setStatus(chartUiText(saved ? L"플레이 옵션을 저장했습니다." : L"플레이 옵션을 저장하지 못했습니다."));
    if (saved) showPlayOptions(L"저장한 플레이 옵션", options);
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
    // What is in use now, not what the file says: a value that could not be applied shows as it is.
    showPlayOptions(applied ? L"불러온 플레이 옵션" : L"일부 플레이 옵션을 불러오지 못했습니다.", currentPlayOptions());
}
