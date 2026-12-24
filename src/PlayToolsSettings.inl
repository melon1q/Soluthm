// The settings that were the F7 play tools window: typed fields, their buttons and the saved library filters.
// The plain values go through SettingsController. Included by SettingsWindow.inl after PlayerSettings.inl.
// Both settings surfaces share every rule here; only reading and filling a field differs.

enum PlayToolField { ToolGreen, ToolTrainer, ToolTarget, FilterQuery, FilterName, PlayToolFieldCount };
enum PlayToolAction {
    ToolGreenApply, ToolTrainerLast, ToolTrainerReplay, ToolTrainerApply, ToolTargetApply,
    FilterSave, FilterDelete, FilterApply, PlayToolActionCount
};
constexpr std::array<const char*, PlayToolFieldCount> playToolFields{
    "tool-green", "tool-trainer", "tool-target", "filter-query", "filter-name"};
constexpr std::array<const char*, PlayToolActionCount> playToolActions{
    "tool-green-apply", "tool-trainer-last", "tool-trainer-replay", "tool-trainer-apply", "tool-target-apply",
    "filter-save", "filter-delete", "filter-apply"};
constexpr std::array<int, PlayToolFieldCount> playToolLimits{4, 7, 200, 200, 48};
constexpr int playToolFieldId = 7800, playToolActionId = 7820; // native controls; the filter name is a combo box
constexpr WPARAM RML_ACTION_PLAY_TOOL = 0x7200;                // + PlayToolAction

constexpr char filterQueryExample[] = "level:12  lamp:<hard  artist:xi  ln:true";
constexpr char playToolsUnavailable[] = "곡 선택 화면에서 변경하세요.";
std::vector<std::wstring> gFilterChoices;                 // the names behind the options of the RML list
std::array<int, 2> gGreenShown{-1, -1};                   // last filled into the native and the RML field

std::vector<std::wstring> savedFilterNames() {
    std::vector<wchar_t> keys(32768);
    GetPrivateProfileStringW(L"Filters", nullptr, L"", keys.data(), static_cast<DWORD>(keys.size()), gSettingsFile.c_str());
    std::vector<std::wstring> names;
    for (const auto* p = keys.data(); *p; p += wcslen(p) + 1) names.emplace_back(p);
    return names;
}

HWND playToolControl(int field) { return gSettingsBody ? GetDlgItem(gSettingsBody, playToolFieldId + field) : nullptr; }

std::wstring playToolText(int field) {
    if (gRmlSettingsPageActive) return playerWide(gRmlSettingsPage.value(playToolFields[field]));
    wchar_t text[256]{};
    if (const HWND control = playToolControl(field)) GetWindowTextW(control, text, static_cast<int>(std::size(text)));
    return text;
}

void setPlayToolText(int field, const std::wstring& text) {
    if (gRmlSettingsPageActive) gRmlSettingsPage.setValue(playToolFields[field], playerUtf8(text));
    else if (const HWND control = playToolControl(field)) SetWindowTextW(control, text.c_str());
}

void fillFilterChoices(bool rml) {
    gFilterChoices = savedFilterNames();
    if (rml) {
        std::vector<std::pair<std::string, std::string>> options{{"none", settingsText("(새 폴더)")}};
        for (std::size_t i = 0; i < gFilterChoices.size(); ++i) options.emplace_back(std::to_string(i), playerUtf8(gFilterChoices[i]));
        gRmlSettingsPage.setOptions("filter-list", options);
        gRmlSettingsPage.setValue("filter-list", "none");
    } else if (const HWND combo = playToolControl(FilterName)) {
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (const auto& name : gFilterChoices) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
    }
}

// The green number also changes from the search window, so it follows the value, but never undoes typing.
void syncPlayToolSettings() {
    const bool rml = gRmlSettingsPage.window() != nullptr;
    const bool available = playToolsAvailable();
    if (rml) {
        if (gGreenShown[1] != gGreenTarget && gRmlSettingsPage.setValue("tool-green", std::to_string(gGreenTarget)))
            gGreenShown[1] = gGreenTarget;
        for (const char* id : playToolFields) gRmlSettingsPage.setEnabled(id, available);
        for (const char* id : playToolActions) gRmlSettingsPage.setEnabled(id, available);
        for (const char* id : {"filter-list", "normalize-play", "normalize-preview", "no-mine", "legacy-note"})
            gRmlSettingsPage.setEnabled(id, available);
    }
    if (gRmlSettingsPageActive) return;
    if (gGreenShown[0] != gGreenTarget)
        if (const HWND control = playToolControl(ToolGreen)) {
            SetWindowTextW(control, std::to_wstring(gGreenTarget).c_str());
            gGreenShown[0] = gGreenTarget;
        }
    const auto enable = [&](int id) { if (const HWND control = GetDlgItem(gSettingsBody, id)) EnableWindow(control, available); };
    for (int field = 0; field < PlayToolFieldCount; ++field) enable(playToolFieldId + field);
    for (int action = 0; action < PlayToolActionCount; ++action) enable(playToolActionId + action);
    for (int id : {ID_NORMALIZE_PLAY, ID_NORMALIZE_PREVIEW, ID_NO_MINE, ID_LEGACY_NOTE}) enable(id);
}

// When a page is built: later syncs must not undo typing.
void fillPlayToolSettings(bool rml) {
    const std::array<std::wstring, PlayToolFieldCount> values{std::to_wstring(gGreenTarget), gTrainer, gOnlineTarget, gSongSearch, L""};
    fillFilterChoices(rml);
    if (rml) gRmlSettingsPage.setText("filter-query-example", filterQueryExample); // holds a '<'
    for (int field = 0; field < PlayToolFieldCount; ++field) {
        if (rml) gRmlSettingsPage.setValue(playToolFields[field], playerUtf8(values[field]));
        else if (const HWND control = playToolControl(field)) SetWindowTextW(control, values[field].c_str());
    }
    gGreenShown[rml ? 1 : 0] = gGreenTarget;
}

bool savePlayTool(const wchar_t* key, const std::wstring& value) {
    return !gSettingsFile.empty() && WritePrivateProfileStringW(L"PlayTools", key, value.c_str(), gSettingsFile.c_str());
}

std::wstring applyGreenNumber() {
    const auto text = playToolText(ToolGreen);
    const bool digits = !text.empty() && text.size() <= 4 && text.find_first_not_of(L"0123456789") == text.npos;
    const int green = digits ? _wtoi(text.c_str()) : -1;
    if (green < 0 || green > 2000) return L"녹색 숫자는 0~2000 사이로 입력하세요.";
    const auto result = settingsController().set(ID_GREEN_NUMBER, green);
    return result.applied ? L"녹색 숫자를 저장했습니다." : result.error;
}

std::wstring applyTrainer() {
    const auto trainer = bms::toLower(playToolText(ToolTrainer));
    if (!bms::validTrainer(trainer)) return L"1~7을 중복 없이 입력하고 랜덤 자리는 x로 채우세요.";
    if (!savePlayTool(L"Trainer", trainer)) return L"설정 저장 실패";
    reloadPlayRules();
    return trainer.empty() ? L"7KEY 트레이너를 껐습니다." : L"7KEY 트레이너를 저장했습니다.";
}

std::wstring applyTarget() {
    const auto target = bms::toLower(playToolText(ToolTarget));
    if (!target.empty() && target != L"#1" && target != L"best" && target != L"next" && !rivalProfileId(target) &&
        !(target.front() == L'@' && bms::ir::validAlias(target.substr(1)))) return L"타깃을 확인하세요.";
    if (!savePlayTool(L"Target", target)) return L"설정 저장 실패";
    reloadPlayRules(); // also reads the rival profile's records
    return target.empty() ? L"타깃을 해제했습니다." : L"타깃을 저장했습니다.";
}

std::wstring saveOrDeleteFilter(bool save) {
    const auto name = playToolText(FilterName), word = playToolText(FilterQuery);
    if (save) {
        const bms::SongQuery query(bms::toLower(word));
        if (!query.error.empty()) return query.error;
    }
    if (name.empty() || name.find_first_of(L"[]=;") != name.npos || name.front() == L' ' || name.back() == L' ')
        return L"폴더 이름을 확인하세요.";
    if (save && word.empty()) return L"검색 조건을 입력하세요.";
    if (save && toolSetting(name.c_str(), L"Filters").empty() && savedFilterNames().size() >= static_cast<std::size_t>(filterFolderLimit))
        return L"최대 64개까지 저장할 수 있습니다.";
    if (gSettingsFile.empty() || !WritePrivateProfileStringW(L"Filters", name.c_str(), save ? word.c_str() : nullptr, gSettingsFile.c_str()))
        return L"폴더 저장 실패";
    fillFilterChoices(gRmlSettingsPageActive);
    setPlayToolText(FilterName, save ? name : L"");
    if (!save) setPlayToolText(FilterQuery, L"");
    if (save && gRmlSettingsPageActive)
        for (std::size_t i = 0; i < gFilterChoices.size(); ++i)
            if (gFilterChoices[i] == name) gRmlSettingsPage.setValue("filter-list", std::to_string(i));
    reloadPlayRules(); // the ROOT list shows the saved filters
    return save ? L"폴더를 저장했습니다." : L"폴더를 삭제했습니다.";
}

// A saved filter opens as its folder; any other query filters the current list like a search word.
// Settings closes afterwards, so the list it changed is in view.
std::wstring applyFilter() {
    const auto name = playToolText(FilterName), word = playToolText(FilterQuery);
    bms::SongQuery query(bms::toLower(word));
    if (!query.error.empty()) return query.error;
    const bool saved = !name.empty() && !toolSetting(name.c_str(), L"Filters").empty();
    if (!saved) {
        if (!word.empty() && word != gSongSearch) WritePrivateProfileStringW(L"Search", L"1", word.c_str(), gSettingsFile.c_str());
        gSongSearch = word;
        gQuery = std::move(query);
    }
    gSettingsFolder = gSettingsCursor = -1; // the SETTINGS folder lists no songs
    if (saved)
        for (std::size_t i = 0; i < gFilterFolders.size(); ++i)
            if (gFilterFolders[i].first == name) {
                gSameFolder.clear();
                gFavoriteFolder = gIgnoreFolder = false;
                gCourseFolder = gTableView = gTableLevel = -1;
                gFilterFolder = static_cast<int>(i);
                gHistoryFolder = -1;
                gFilterQuery = bms::SongQuery(bms::toLower(gFilterFolders[i].second));
                gSongSearch.clear();
                gQuery = bms::SongQuery();
            }
    rebuildSongRows(selectedGroupIndex());
    setText(gStatus, saved ? name : gSongSearch); // the player's own words
    PostMessageW(gSettingsWindow, WM_CLOSE, 0, 0);
    return {};
}

void runPlayToolAction(int action) {
    const auto run = [&]() -> std::wstring {
        if (!playToolsAvailable()) return playerWide(playToolsUnavailable);
        switch (action) {
        case ToolGreenApply: return applyGreenNumber();
        case ToolTrainerLast: case ToolTrainerReplay: {
            // Only fills the field, as typing would.
            const auto map = toolSetting(action == ToolTrainerLast ? L"Last" : L"Replay");
            if (map.empty()) return L"저장된 7KEY 배치가 없습니다.";
            setPlayToolText(ToolTrainer, map);
            return {};
        }
        case ToolTrainerApply: return applyTrainer();
        case ToolTargetApply: return applyTarget();
        case FilterSave: return saveOrDeleteFilter(true);
        case FilterDelete: return saveOrDeleteFilter(false);
        case FilterApply: return applyFilter();
        default: return {};
        }
    };
    setBindingStatus(run());
}

// True when the RML element belongs here. Buttons are posted: reloading the records is too much for a UI callback.
bool handlePlayToolSetting(const std::string& id, const std::string& value) {
    if (!id.starts_with("tool-") && !id.starts_with("filter-")) return false;
    if (id == "filter-list") {
        std::size_t index = gFilterChoices.size();
        try { index = std::stoull(value); } catch (const std::exception&) {}
        const auto name = index < gFilterChoices.size() ? gFilterChoices[index] : std::wstring{};
        setPlayToolText(FilterName, name);
        if (!name.empty()) setPlayToolText(FilterQuery, toolSetting(name.c_str(), L"Filters"));
        return true;
    }
    for (int action = 0; action < PlayToolActionCount; ++action)
        if (id == playToolActions[action]) PostMessageW(gSettingsWindow, WM_RML_SETTINGS_ACTION, RML_ACTION_PLAY_TOOL + action, 0);
    return true; // the rest is typing
}

// The older native settings: free space on the page each item belongs to.
void createPlayToolNativeSettings(HWND window) {
    const auto label = [&](const wchar_t* text, int x, int y, int width, int height = 24) {
        settingsControl(window, L"STATIC", text, SS_NOPREFIX, 0, x, y, width, height);
    };
    const auto edit = [&](int field, int x, int y, int width, DWORD style = ES_AUTOHSCROLL) {
        const HWND control = settingsControl(window, L"EDIT", L"", WS_TABSTOP | WS_BORDER | style, playToolFieldId + field, x, y, width, 26);
        SendMessageW(control, EM_SETLIMITTEXT, playToolLimits[field], 0);
    };
    const auto button = [&](const wchar_t* text, int action, int x, int y, int width) {
        settingsControl(window, L"BUTTON", text, WS_TABSTOP | BS_PUSHBUTTON, playToolActionId + action, x, y, width, 28);
    };
    const auto check = [&](const wchar_t* text, int id, int x, int y, int width) {
        const HWND control = settingsControl(window, L"BUTTON", text, WS_TABSTOP | BS_AUTOCHECKBOX, id, x, y, width, 30);
        SendMessageW(control, BM_SETCHECK, readSettingValue(id) ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    gCreatingSettingsCategory = 0;
    label(L"녹색 숫자 (0 = CLASSIC, 1 - 2000 = FLOATING)", 24, 764, 400);
    edit(ToolGreen, 440, 760, 90, ES_NUMBER);
    button(L"적용", ToolGreenApply, 550, 759, 90);
    check(L"지뢰 제거 (NO MINE)", ID_NO_MINE, 24, 804, 330);
    check(L"LN 제거 (LEGACY NOTE)", ID_LEGACY_NOTE, 400, 804, 330);
    label(L"7KEY 트레이너 / 1xx4xxx (비우면 끔)", 24, 854, 400);
    edit(ToolTrainer, 440, 850, 90);
    button(L"적용", ToolTrainerApply, 550, 849, 90);
    button(L"마지막 배치", ToolTrainerLast, 440, 886, 120);
    button(L"리플레이 배치", ToolTrainerReplay, 570, 886, 120);

    gCreatingSettingsCategory = 2;
    check(L"플레이 음량 정규화", ID_NORMALIZE_PLAY, 24, 748, 600);
    check(L"미리듣기 음량 정규화", ID_NORMALIZE_PREVIEW, 24, 784, 600);

    gCreatingSettingsCategory = 3;
    label(L"라이브러리 필터 · 검색 조건  /  level:12  lamp:<hard  artist:xi  ln:true", 24, 230, 700);
    edit(FilterQuery, 24, 258, 700);
    label(L"가상 폴더 · 폴더를 고르거나 이름을 입력하세요", 24, 304, 700);
    const HWND combo = settingsControl(window, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
        playToolFieldId + FilterName, 24, 332, 330, 220);
    SendMessageW(combo, CB_LIMITTEXT, playToolLimits[FilterName], 0);
    button(L"저장", FilterSave, 370, 331, 90);
    button(L"삭제", FilterDelete, 470, 331, 90);
    button(L"적용", FilterApply, 570, 331, 90);
    label(L"적용: 저장한 이름은 ROOT 폴더로 열고, 그 외에는 검색 조건으로 목록을 거릅니다. 설정창은 닫힙니다.", 24, 376, 700, 48);

    gCreatingSettingsCategory = 4; // where the native settings send the IR page
    label(L"타깃  /  #1, next, best, @별칭, profile:id", 400, 446, 330);
    edit(ToolTarget, 400, 474, 230);
    button(L"적용", ToolTargetApply, 640, 473, 90);
    gCreatingSettingsCategory = -1;
    fillPlayToolSettings(false);
}

// True when the native command belongs here.
bool handlePlayToolNativeCommand(int id, int notification) {
    if (id >= playToolActionId && id < playToolActionId + PlayToolActionCount) {
        if (notification == BN_CLICKED) runPlayToolAction(id - playToolActionId);
        return true;
    }
    if (id < playToolFieldId || id >= playToolFieldId + PlayToolFieldCount) return false;
    if (id == playToolFieldId + FilterName && notification == CBN_SELCHANGE) {
        const HWND combo = playToolControl(FilterName);
        const auto selected = SendMessageW(combo, CB_GETCURSEL, 0, 0);
        wchar_t name[4096]{};
        if (selected != CB_ERR && SendMessageW(combo, CB_GETLBTEXTLEN, selected, 0) < static_cast<LRESULT>(std::size(name)) &&
            SendMessageW(combo, CB_GETLBTEXT, selected, reinterpret_cast<LPARAM>(name)) != CB_ERR)
            setPlayToolText(FilterQuery, toolSetting(name, L"Filters"));
    }
    return true;
}
