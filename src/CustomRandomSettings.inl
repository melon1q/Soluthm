constexpr int customRandomTabId = 7700;

enum CustomRandomField {
    RandomLevelEnabled, RandomLevelMin, RandomLevelMax,
    RandomDurationEnabled, RandomDurationMin, RandomDurationMax,
    RandomArtistEnabled, RandomArtist,
    RandomFavoriteEnabled, RandomFavorite,
    CustomRandomFieldCount
};
constexpr int customRandomApplyId = customRandomTabId + CustomRandomFieldCount + 1;

constexpr std::array<const char*, CustomRandomFieldCount> customRandomFields{
    "random-level-enabled", "random-level-min", "random-level-max",
    "random-duration-enabled", "random-duration-min", "random-duration-max",
    "random-artist-enabled", "random-artist",
    "random-favorite-enabled", "random-favorite"
};

bool customRandomToggle(int field) {
    return field == RandomLevelEnabled || field == RandomDurationEnabled ||
        field == RandomArtistEnabled || field == RandomFavoriteEnabled;
}

std::optional<int> customRandomNumber(std::wstring_view text, int limit) {
    if (text.empty()) return std::nullopt;
    int value = 0;
    for (const auto ch : text) {
        if (ch < L'0' || ch > L'9') return std::nullopt;
        value = value * 10 + (ch - L'0');
        if (value > limit) return std::nullopt;
    }
    return value;
}

bool saveCustomRandomSettings(const bms::ui::CustomRandomFilters& filters) {
    std::wstring entries;
    const auto add = [&](const wchar_t* key, const std::wstring& value) {
        entries += key;
        entries += L'=';
        entries += value;
        entries += L'\0';
    };
    add(L"LevelEnabled", std::to_wstring(filters.level.enabled));
    add(L"LevelMin", std::to_wstring(filters.level.minimum));
    add(L"LevelMax", std::to_wstring(filters.level.maximum));
    add(L"DurationEnabled", std::to_wstring(filters.duration.enabled));
    add(L"DurationMin", std::to_wstring(filters.duration.minimum));
    add(L"DurationMax", std::to_wstring(filters.duration.maximum));
    add(L"ArtistEnabled", std::to_wstring(filters.artistEnabled));
    add(L"Artist", L":" + filters.artist); // Protect artist names wrapped in quotes from profile API unquoting.
    add(L"FavoriteEnabled", std::to_wstring(filters.favoriteEnabled));
    add(L"Favorite", std::to_wstring(filters.favorite));
    if (gSettingsFile.empty() || !WritePrivateProfileSectionW(L"CustomRandom", entries.c_str(), gSettingsFile.c_str()))
        return false;

    gCustomRandom = filters;
    gCustomRandomTitle = filters.title();
    if (gCustomRandomTitle.empty()) gCustomRandomTitle = customRandomName;
    if (gList) {
        LVFINDINFOW find{};
        find.flags = LVFI_PARAM;
        find.lParam = bms::ui::customRandomSelectRowId;
        const int row = ListView_FindItem(gList, -1, &find);
        if (row >= 0) {
            auto label = customRandomListLabel();
            ListView_SetItemText(gList, row, 1, label.data());
            gSongListRenderWindowStart = songListInvalidRenderWindow;
#ifdef BMS_ENABLE_SKIN_BINDINGS
            invalidateSkinSelectBars();
#endif
            InvalidateRect(gList, nullptr, FALSE);
            InvalidateRect(gWindow, nullptr, FALSE);
        }
    }
    return true;
}

template <typename ReadValue>
const char* applyCustomRandomSettings(ReadValue read) {
    bms::ui::CustomRandomFilters filters;
    const auto levelMin = customRandomNumber(read(RandomLevelMin), filters.maxLevel);
    const auto levelMax = customRandomNumber(read(RandomLevelMax), filters.maxLevel);
    if (!levelMin || !levelMax || *levelMin > *levelMax)
        return "레벨은 0~9999 범위에서 최솟값이 최댓값 이하여야 합니다.";
    const auto durationMin = customRandomNumber(read(RandomDurationMin), filters.maxSeconds);
    const auto durationMax = customRandomNumber(read(RandomDurationMax), filters.maxSeconds);
    if (!durationMin || !durationMax || *durationMin > *durationMax)
        return "곡 길이는 0~86400초 범위에서 최솟값이 최댓값 이하여야 합니다.";
    filters.level = {read(RandomLevelEnabled) == L"1", *levelMin, *levelMax};
    filters.duration = {read(RandomDurationEnabled) == L"1", *durationMin, *durationMax};
    filters.artistEnabled = read(RandomArtistEnabled) == L"1";
    filters.artist = read(RandomArtist);
    const auto first = filters.artist.find_first_not_of(L" \t");
    if (first == std::wstring::npos) filters.artist.clear();
    else filters.artist = filters.artist.substr(first, filters.artist.find_last_not_of(L" \t") - first + 1);
    if (filters.artist.size() > filters.maxArtistLength || filters.artist.find_first_of(L"\r\n") != std::wstring::npos)
        return "작곡가는 한 줄에 최대 128자로 입력하세요.";
    if (filters.artistEnabled && filters.artist.empty()) return "작곡가를 입력하세요.";
    filters.favoriteEnabled = read(RandomFavoriteEnabled) == L"1";
    filters.favorite = read(RandomFavorite) == L"1";
    return saveCustomRandomSettings(filters) ? "커스텀 랜덤 설정을 저장했습니다." : "커스텀 랜덤 설정을 저장하지 못했습니다.";
}

std::array<std::wstring, CustomRandomFieldCount> customRandomValues() {
    const auto& filters = gCustomRandom;
    return {std::to_wstring(filters.level.enabled), std::to_wstring(filters.level.minimum), std::to_wstring(filters.level.maximum),
        std::to_wstring(filters.duration.enabled), std::to_wstring(filters.duration.minimum), std::to_wstring(filters.duration.maximum),
        std::to_wstring(filters.artistEnabled), filters.artist,
        std::to_wstring(filters.favoriteEnabled), std::to_wstring(filters.favorite)};
}

void fillCustomRandomRmlSettings() {
    gRmlSettingsPage.setOptions("random-favorite",
        {{"1", settingsText("즐겨찾기만")}, {"0", settingsText("즐겨찾기 제외")}});
    const auto values = customRandomValues();
    for (int field = 0; field < CustomRandomFieldCount; ++field) {
        if (customRandomToggle(field)) gRmlSettingsPage.setChecked(customRandomFields[field], values[field] == L"1");
        else gRmlSettingsPage.setValue(customRandomFields[field], settingsUtf8(values[field]));
    }
}

void createCustomRandomNativeSettings(HWND window) {
    const auto values = customRandomValues();
    const auto check = [&](int field, int y, const wchar_t* label) {
        const auto control = settingsControl(window, L"BUTTON", label, WS_TABSTOP | BS_AUTOCHECKBOX,
            customRandomTabId + 1 + field, 24, y, 208, 26);
        SendMessageW(control, BM_SETCHECK, values[field] == L"1" ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    const auto edit = [&](int field, int x, int y, int width, DWORD style, int limit) {
        const auto control = settingsControl(window, L"EDIT", values[field].c_str(), WS_TABSTOP | WS_BORDER | style,
            customRandomTabId + 1 + field, x, y, width, 26);
        SendMessageW(control, EM_SETLIMITTEXT, limit, 0);
    };
    settingsControl(window, L"STATIC", L"최솟값", 0, 0, 252, 112, 80, 24);
    settingsControl(window, L"STATIC", L"최댓값", 0, 0, 362, 112, 80, 24);
    check(RandomLevelEnabled, 140, L"레벨 범위");
    edit(RandomLevelMin, 252, 140, 90, ES_NUMBER, 4);
    edit(RandomLevelMax, 362, 140, 90, ES_NUMBER, 4);
    check(RandomDurationEnabled, 180, L"곡 길이 (초)");
    edit(RandomDurationMin, 252, 180, 90, ES_NUMBER, 5);
    edit(RandomDurationMax, 362, 180, 90, ES_NUMBER, 5);
    check(RandomArtistEnabled, 220, L"작곡가 (부분 일치)");
    edit(RandomArtist, 252, 220, 330, ES_AUTOHSCROLL, bms::ui::CustomRandomFilters::maxArtistLength);
    check(RandomFavoriteEnabled, 260, L"즐겨찾기 여부");
    const auto favorites = settingsControl(window, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST,
        customRandomTabId + 1 + RandomFavorite, 252, 260, 200, 100);
    SendMessageW(favorites, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"즐겨찾기만"));
    SendMessageW(favorites, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"즐겨찾기 제외"));
    SendMessageW(favorites, CB_SETCURSEL, values[RandomFavorite] == L"1" ? 0 : 1, 0);
    settingsControl(window, L"BUTTON", L"적용", WS_TABSTOP | BS_PUSHBUTTON, customRandomApplyId, 24, 310, 120, 32);
}

void applyCustomRandomNativeSettings() {
    const auto message = applyCustomRandomSettings([](int field) -> std::wstring {
        const auto control = GetDlgItem(gSettingsBody, customRandomTabId + 1 + field);
        if (customRandomToggle(field)) return SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0";
        if (field == RandomFavorite) return SendMessageW(control, CB_GETCURSEL, 0, 0) == 0 ? L"1" : L"0";
        wchar_t text[bms::ui::CustomRandomFilters::maxArtistLength + 1]{};
        GetWindowTextW(control, text, static_cast<int>(std::size(text)));
        return text;
    });
    setBindingStatus(playerWide(message));
}
