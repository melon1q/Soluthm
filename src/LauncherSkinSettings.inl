struct SkinField {
    HWND control;
    const wchar_t* section;
    std::wstring key, fallback, baseline, initial;
    bool path{}, choice{}, numeric{}, check{};
    int minimum{}, maximum{};
    bool folder{}; // a typed or picked directory; a changed value must exist
};
std::vector<SkinField> skinFields;
HWND customFps{};

std::wstring skinPathEncode(const std::wstring& path){int n=WideCharToMultiByte(CP_UTF8,0,path.data(),int(path.size()),nullptr,0,nullptr,nullptr);std::string bytes(n,0);WideCharToMultiByte(CP_UTF8,0,path.data(),int(path.size()),bytes.data(),n,nullptr,nullptr);std::wstring out=L"utf8:";for(unsigned char c:bytes){out+=L"0123456789abcdef"[c>>4];out+=L"0123456789abcdef"[c&15];}return out;}
std::wstring skinPathDecode(const std::wstring& value){if(!value.starts_with(L"utf8:"))return value;std::string bytes;for(size_t i=5;i+1<value.size();i+=2){try{bytes+=char(std::stoi(value.substr(i,2),nullptr,16));}catch(...){return {};}}int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0);std::wstring out(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),out.data(),n);return out;}
std::wstring wideUtf8(const std::string& text){if(text.empty())return {};const int n=MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);std::wstring out(size_t(std::max(n,0)),L'\0');if(n>0)MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),out.data(),n);return out;}
std::wstring lowerPath(const std::filesystem::path& path){auto text=path.lexically_normal().wstring();for(auto& c:text)c=static_cast<wchar_t>(towlower(c));return text;}

bool validSkinNumber(const std::wstring& value, int minimum, int maximum) {
    try {
        size_t used{};
        const int number = std::stoi(value, &used);
        return used == value.size() && number >= minimum && number <= maximum;
    } catch (const std::exception&) { return false; }
}
std::wstring skinFieldValue(const SkinField& field) {
    if (field.check) return SendMessageW(field.control, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0";
    if (field.choice) {
        const int index = selected(field.control);
        return index < 0 ? field.fallback : std::to_wstring(SendMessageW(field.control, CB_GETITEMDATA, index, 0));
    }
    wchar_t text[32768]{};
    GetWindowTextW(field.control,text,32768);
    return field.path && *text ? skinPathEncode(text) : std::wstring(text);
}
void addSkinChoice(HWND control, int value, const std::wstring& text) {
    const auto index = SendMessageW(control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    if (index >= 0) SendMessageW(control, CB_SETITEMDATA, index, value);
}
void selectSkinChoice(HWND control, const std::wstring& value, const std::wstring& fallback) {
    int fallbackIndex = 0;
    for (int i = 0, count = int(SendMessageW(control, CB_GETCOUNT, 0, 0)); i < count; ++i) {
        const auto item = std::to_wstring(SendMessageW(control, CB_GETITEMDATA, i, 0));
        if (item == value) { select(control, i); return; }
        if (item == fallback) fallbackIndex = i;
    }
    select(control, fallbackIndex);
}

// ---- Skin tab: one slot per screen (the [LR2Skin] keys), each taking an LR2 (.lr2skin) or beatoraja (.json / .luaskin) file.
using Lr2Screen = soluthm::skin::lr2::ScreenType;
using SkinScreen = soluthm::skin::ScreenKind;
struct LauncherSkinSlot { const wchar_t* key; const wchar_t* label; Lr2Screen type; std::optional<SkinScreen> kind; };
// A beatoraja file only fits the screens it can be converted for (no kind: LR2 only).
const std::array<LauncherSkinSlot,16> launcherSkinSlots{{
    {L"Play7",L"7KEYS",Lr2Screen::Play7Key,SkinScreen::Play},{L"Play5",L"5KEYS",Lr2Screen::Play5Key,SkinScreen::Play},
    {L"Play14",L"14KEYS",Lr2Screen::Play14Key,SkinScreen::Play},{L"Play10",L"10KEYS",Lr2Screen::Play10Key,SkinScreen::Play},
    {L"Play9",L"9KEYS",Lr2Screen::Play9Key,SkinScreen::Play},{L"Select",L"MUSIC SELECT",Lr2Screen::Select,SkinScreen::Select},
    {L"Decide",L"DECIDE",Lr2Screen::Decide,SkinScreen::SongIntro},{L"Result",L"RESULT",Lr2Screen::Result,SkinScreen::Result},
    {L"CourseResult",L"COURSE RESULT",Lr2Screen::CourseResult,SkinScreen::Result},{L"SoundSet",L"SOUND SET",Lr2Screen::SoundSet,std::nullopt},
    {L"SkinSelect",L"SKIN SELECT",Lr2Screen::SkinSelect,SkinScreen::Select},{L"KeyConfig",L"KEY CONFIG",Lr2Screen::KeyConfig,std::nullopt},
    {L"Play24",L"24KEYS",Lr2Screen::Play24Key,SkinScreen::Play},
    {L"Play4",L"4KEYS",Lr2Screen::Play4Key,SkinScreen::Play},{L"Play6",L"6KEYS",Lr2Screen::Play6Key,SkinScreen::Play},
    {L"Play8",L"8KEYS",Lr2Screen::Play8Key,SkinScreen::Play}}};
struct SlotState { std::filesystem::path path; std::wstring baseline, initial; };
std::array<SlotState,16> slotState;
std::wstring slotValue(size_t i){return slotState[i].path.empty()?std::wstring():skinPathEncode(slotState[i].path.wstring());}

struct SkinCatalogEntry { std::filesystem::path file; std::wstring name; int type{}; };
std::vector<SkinCatalogEntry> skinCatalog;
bool skinCatalogScanned{};
std::vector<std::filesystem::path> shownSkins; // parallel to the items of the skin dropdown
HWND skinCategoryChoice{}, skinChoice{}, skinPanel{};
HFONT skinPanelBold{};
constexpr int playerPage = 0, skinPage = 2;
constexpr int categoryId = 150, skinChoiceId = 151, skinBrowseId = 152, skinUpdateId = 153, bgmBrowseId = 154, soundBrowseId = 155, bgmClearId = 156, soundClearId = 157;

// The game's own scan, repeated for the launcher: LR2 skins by header, then beatoraja skins that have a screen.
void scanSkinCatalog() {
    skinCatalog.clear();
    for (const auto& root : {base / L"Assets/Skins", base / L"Theme"}) {
        for (auto& entry : soluthm::skin::lr2::findSkins(root))
            skinCatalog.push_back({entry.file, L"[LR2] " + wideUtf8(entry.header.name), entry.header.type});
        std::error_code error;
        std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error);
        std::size_t entries = 0, found = 0;
        for (; !error && it != std::filesystem::recursive_directory_iterator{}; it.increment(error)) {
            if (++entries > 50000 || found >= 256) break;
            if (it.depth() >= 8) it.disable_recursion_pending();
            const auto& path = it->path();
            if (_wcsicmp(path.extension().c_str(), L".json") != 0 && _wcsicmp(path.extension().c_str(), L".luaskin") != 0) continue;
            std::error_code status;
            if (!it->is_regular_file(status) || !soluthm::skin::beatoraja::isBeatorajaSkin(path)) continue;
            const auto header = soluthm::skin::beatoraja::readHeader(path);
            if (!header || !soluthm::skin::lr2::beatorajaScreenType(header->type)) continue;
            skinCatalog.push_back({path, wideUtf8(soluthm::skin::beatoraja::formatTag(*header) + header->name), header->type});
            ++found;
        }
    }
    // LR2 sound sets live in the Sound folder of the LR2 installation the BGM / sound paths point into.
    std::vector<std::filesystem::path> searched;
    for (const auto* key : {L"SystemSoundFolder", L"SystemBgmFolder"})
        for (auto path = std::filesystem::path(soluthm::iniText(config, L"Sound", key)); !path.empty() && path != path.root_path(); path = path.parent_path()) {
            if (_wcsicmp(path.filename().c_str(), L"LR2files") != 0) continue;
            if (std::find(searched.begin(), searched.end(), path) != searched.end()) break;
            searched.push_back(path);
            for (auto& entry : soluthm::skin::lr2::findSkins(path / L"Sound"))
                if (entry.header.type == static_cast<int>(Lr2Screen::SoundSet))
                    skinCatalog.push_back({entry.file, L"[LR2] " + wideUtf8(entry.header.name), entry.header.type});
            break;
        }
    skinCatalogScanned = true;
}
int currentSkinSlot() { return std::clamp(selected(skinCategoryChoice), 0, int(launcherSkinSlots.size()) - 1); }
// Default, every scanned skin of the category's type, and the saved file when it lies outside the scanned folders.
void refreshSkinChoice() {
    if (!skinChoice) return;
    const int slot = currentSkinSlot();
    SendMessageW(skinChoice, CB_RESETCONTENT, 0, 0);
    shownSkins.assign(1, {});
    add(skinChoice, L"Default");
    const int type = static_cast<int>(launcherSkinSlots[size_t(slot)].type);
    std::map<std::wstring, int> counts;
    for (const auto& entry : skinCatalog) if (entry.type == type) ++counts[entry.name];
    const auto& current = slotState[size_t(slot)].path;
    int chosen = 0;
    for (const auto& entry : skinCatalog) {
        if (entry.type != type) continue;
        auto label = entry.name;
        if (counts[entry.name] > 1) label += L" (" + entry.file.parent_path().filename().wstring() + L")";
        add(skinChoice, label);
        shownSkins.push_back(entry.file);
        if (!current.empty() && lowerPath(entry.file) == lowerPath(current)) chosen = int(shownSkins.size()) - 1;
    }
    if (!current.empty() && chosen == 0) {
        add(skinChoice, current.filename().wstring() + L" (external)");
        shownSkins.push_back(current);
        chosen = int(shownSkins.size()) - 1;
    }
    select(skinChoice, chosen);
}

// ---- Options of the chosen skin, held in memory until Apply / Start Game writes them.
struct LauncherCustom {
    std::filesystem::path file;
    bool beatoraja{}, valid{}, dirty{};
    soluthm::skin::beatoraja::SkinCustomization bea;
    soluthm::skin::lr2::Document doc;
    std::vector<std::vector<std::string>> stems;     // LR2: files each CUSTOMFILE can take
    std::vector<std::string> fileValue;              // LR2: the stem in effect per CUSTOMFILE
    std::vector<std::array<int,6>> offsetValues;     // LR2
    std::set<std::tuple<int,std::size_t,std::size_t>> touched; // LR2: (kind, item, part) the user changed
};
std::map<std::wstring, LauncherCustom> customStates;
std::filesystem::path launcherChoiceStore() { return config.parent_path() / L"lr2-skins.txt"; }
LauncherCustom* customFor(const std::filesystem::path& file) {
    const auto key = lowerPath(file);
    if (const auto found = customStates.find(key); found != customStates.end()) return &found->second;
    LauncherCustom custom;
    custom.file = file;
    if (soluthm::skin::beatoraja::isBeatorajaSkin(file)) {
        custom.beatoraja = true;
        if (auto read = soluthm::skin::beatoraja::readCustomization(file)) { custom.bea = std::move(*read); custom.valid = true; }
    } else {
        soluthm::skin::lr2::Options options;
        options.headerOnly = true;
        options.choices = soluthm::skin::lr2::loadSkinChoices(launcherChoiceStore(), file);
        auto result = soluthm::skin::lr2::parse(file, options);
        if (result) {
            custom.doc = std::move(*result.document);
            for (const auto& entry : custom.doc.header.files) {
                auto stems = soluthm::skin::lr2::listWildcardChoices(custom.doc.root, file, entry.pattern);
                std::string value = stems.empty() ? std::string() : stems.front();
                for (const auto& stem : stems) if (!entry.selected.empty() && stem == entry.selected) { value = stem; break; }
                if (entry.selected.empty()) for (const auto& stem : stems) if (stem == entry.defaultName) { value = stem; break; }
                custom.stems.push_back(std::move(stems));
                custom.fileValue.push_back(std::move(value));
            }
            for (const auto& offset : custom.doc.header.offsets) custom.offsetValues.push_back(offset.values);
            custom.valid = true;
        }
    }
    return &customStates.emplace(key, std::move(custom)).first->second;
}
// Writes every edited skin. beatoraja keeps <skin>.options.json; LR2 keeps lr2-skins.txt, where only the changed items are stored.
bool writeCustomStates() {
    for (auto& [key, custom] : customStates) {
        if (!custom.dirty || !custom.valid) continue;
        if (custom.beatoraja) {
            if (!soluthm::skin::beatoraja::saveCustomization(custom.file, custom.bea)) return false;
        } else {
            auto choices = soluthm::skin::lr2::loadSkinChoices(launcherChoiceStore(), custom.file);
            const auto& header = custom.doc.header;
            for (const auto& [kind, item, part] : custom.touched) {
                if (kind == 0 && item < header.options.size() && !header.options[item].choices.empty()) {
                    const auto& option = header.options[item];
                    choices.options[option.name] = option.choices[std::min<std::size_t>(std::size_t(std::max(0, option.selected)), option.choices.size() - 1)];
                } else if (kind == 1 && item < header.files.size() && !custom.fileValue[item].empty())
                    choices.files[header.files[item].name] = custom.fileValue[item];
                else if (kind == 2 && item < header.offsets.size())
                    choices.offsets[header.offsets[item].name] = custom.offsetValues[item];
            }
            if (!soluthm::skin::lr2::saveSkinChoices(launcherChoiceStore(), custom.file, choices)) return false;
        }
        custom.dirty = false;
        custom.touched.clear();
    }
    return true;
}

// ---- The scrollable option panel
struct PanelAction { int kind{}; std::size_t item{}, part{}; int minimum{}, maximum{}; }; // kind: 0 option, 1 file, 2 offset
std::map<int, PanelAction> panelActions;
std::filesystem::path panelFile;
bool panelBuilding{};

void scrollWindowTo(HWND target, int position) {
    SCROLLINFO info{sizeof(info), SIF_ALL};
    GetScrollInfo(target, SB_VERT, &info);
    const int before = info.nPos;
    info.fMask = SIF_POS; info.nPos = position;
    SetScrollInfo(target, SB_VERT, &info, TRUE);
    GetScrollInfo(target, SB_VERT, &info);
    ScrollWindowEx(target, 0, before - info.nPos, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
}
HWND panelControl(const wchar_t* type, const wchar_t* text, int x, int y, int w, int h, int id, DWORD style = 0, HFONT font = nullptr) {
    HWND c = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y), scaled(w), scaled(h), skinPanel, reinterpret_cast<HMENU>(INT_PTR(id)), nullptr, nullptr);
    if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : launcherFont), TRUE);
    return c;
}
// The wheel scrolls the panel unless a dropdown is open; it would otherwise change the value under the pointer.
LRESULT CALLBACK panelComboWheel(HWND hwnd, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (message == WM_MOUSEWHEEL && !SendMessageW(hwnd, CB_GETDROPPEDSTATE, 0, 0)) { SendMessageW(skinPanel, WM_MOUSEWHEEL, w, l); return 0; }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, panelComboWheel, 1);
    return DefSubclassProc(hwnd, message, w, l);
}
int panelValue(const PanelAction& action) {
    const auto* custom = panelFile.empty() ? nullptr : customFor(panelFile);
    if (!custom || !custom->valid) return 0;
    if (custom->beatoraja) {
        if (action.kind == 0 && action.item < custom->bea.options.size()) return int(custom->bea.options[action.item].selected);
        if (action.kind == 1 && action.item < custom->bea.files.size()) return int(custom->bea.files[action.item].selected);
        if (action.kind == 2 && action.item < custom->bea.offsets.size()) return custom->bea.offsets[action.item].values[action.part];
        return 0;
    }
    if (action.kind == 0 && action.item < custom->doc.header.options.size()) return std::max(0, custom->doc.header.options[action.item].selected);
    if (action.kind == 1 && action.item < custom->stems.size()) {
        const auto found = std::find(custom->stems[action.item].begin(), custom->stems[action.item].end(), custom->fileValue[action.item]);
        return found == custom->stems[action.item].end() ? 0 : int(found - custom->stems[action.item].begin());
    }
    if (action.kind == 2 && action.item < custom->offsetValues.size()) return custom->offsetValues[action.item][action.part];
    return 0;
}
void setPanelValue(const PanelAction& action, int value) {
    auto* custom = panelFile.empty() ? nullptr : customFor(panelFile);
    if (!custom || !custom->valid) return;
    value = std::clamp(value, action.kind == 2 ? action.minimum : 0, action.kind == 2 ? action.maximum : std::max(0, action.maximum));
    if (custom->beatoraja) {
        if (action.kind == 0 && action.item < custom->bea.options.size()) custom->bea.options[action.item].selected = std::size_t(value);
        else if (action.kind == 1 && action.item < custom->bea.files.size()) custom->bea.files[action.item].selected = std::size_t(value);
        else if (action.kind == 2 && action.item < custom->bea.offsets.size()) custom->bea.offsets[action.item].values[action.part] = value;
        else return;
    } else {
        if (action.kind == 0 && action.item < custom->doc.header.options.size()) custom->doc.header.options[action.item].selected = value;
        else if (action.kind == 1 && action.item < custom->stems.size() && std::size_t(value) < custom->stems[action.item].size()) custom->fileValue[action.item] = custom->stems[action.item][std::size_t(value)];
        else if (action.kind == 2 && action.item < custom->offsetValues.size()) custom->offsetValues[action.item][action.part] = value;
        else return;
        custom->touched.emplace(action.kind, action.item, action.part);
    }
    custom->dirty = true;
}
void panelCommand(int id, int code, HWND source) {
    if (panelBuilding) return;
    const auto found = panelActions.find(id);
    if (found == panelActions.end()) return;
    const auto& action = found->second;
    if (code == CBN_SELCHANGE) { setPanelValue(action, selected(source)); return; }
    if (action.kind != 2) return;
    if (code == EN_CHANGE) {
        wchar_t text[32]{};
        GetWindowTextW(source, text, 32);
        wchar_t* end{};
        const long value = wcstol(text, &end, 10);
        if (end != text && !*end) setPanelValue(action, int(std::clamp<long>(value, action.minimum, action.maximum)));
    } else if (code == EN_KILLFOCUS) SetWindowTextW(source, std::to_wstring(panelValue(action)).c_str());
}
LRESULT CALLBACK skinPanelProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_VSCROLL: {
        if (l) return 0; // the spin buttons also report here; only the panel's own scroll bar scrolls it
        SCROLLINFO info{sizeof(info), SIF_ALL};
        GetScrollInfo(hwnd, SB_VERT, &info);
        int position = info.nPos;
        switch (LOWORD(w)) {
        case SB_LINEUP: position -= scaled(30); break;
        case SB_LINEDOWN: position += scaled(30); break;
        case SB_PAGEUP: position -= int(info.nPage); break;
        case SB_PAGEDOWN: position += int(info.nPage); break;
        case SB_THUMBTRACK: position = info.nTrackPos; break;
        }
        scrollWindowTo(hwnd, position);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        SCROLLINFO info{sizeof(info), SIF_POS};
        GetScrollInfo(hwnd, SB_VERT, &info);
        scrollWindowTo(hwnd, info.nPos - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * scaled(60));
        return 0;
    }
    case WM_COMMAND: panelCommand(LOWORD(w), HIWORD(w), reinterpret_cast<HWND>(l)); return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}
void rebuildSkinPanel() {
    if (!skinPanel) return;
    panelBuilding = true;
    while (HWND child = GetWindow(skinPanel, GW_CHILD)) DestroyWindow(child);
    panelActions.clear();
    scrollWindowTo(skinPanel, 0);
    const auto& file = slotState[size_t(currentSkinSlot())].path;
    panelFile = file;
    int y = 8, id = 1000;
    const auto header = [&](const wchar_t* text) { panelControl(L"STATIC", text, 8, y, 700, 24, 0, 0, skinPanelBold); y += 30; };
    const auto row = [&](const std::wstring& label, PanelAction action, const std::vector<std::wstring>& items, int selectedItem) {
        panelControl(L"STATIC", label.c_str(), 8, y + 4, 330, 24, 0);
        HWND combo = panelControl(L"COMBOBOX", L"", 350, y, 420, 220, id, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP);
        if (!combo) return;
        for (const auto& item : items) add(combo, item);
        select(combo, selectedItem);
        SetWindowSubclass(combo, panelComboWheel, 1, 0);
        action.maximum = int(items.size()) - 1;
        panelActions[id++] = action;
        y += 34;
    };
    const auto spinner = [&](const std::wstring& label, PanelAction action, int value) {
        panelControl(L"STATIC", label.c_str(), 8, y + 4, 330, 24, 0);
        HWND edit = panelControl(L"EDIT", std::to_wstring(value).c_str(), 350, y, 130, 26, id, WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP);
        HWND spin = CreateWindowExW(0, UPDOWN_CLASSW, L"", WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ARROWKEYS | UDS_ALIGNRIGHT | UDS_NOTHOUSANDS, 0, 0, 0, 0, skinPanel, nullptr, nullptr, nullptr);
        if (spin && edit) {
            SendMessageW(spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(edit), 0);
            SendMessageW(spin, UDM_SETRANGE32, action.minimum, action.maximum);
            SendMessageW(spin, UDM_SETPOS32, 0, value);
        }
        panelActions[id++] = action;
        y += 34;
    };
    constexpr std::array<const wchar_t*, 6> axes{L"X", L"Y", L"W", L"H", L"R", L"A"};
    constexpr std::array<int, 6> lr2Range{640, 640, 640, 640, 360, 255};
    if (!file.empty())
        if (auto* custom = customFor(file); custom && custom->valid) {
            if (custom->beatoraja) {
                const auto& bea = custom->bea;
                if (!bea.options.empty()) header(L"OPTIONS");
                for (std::size_t i = 0; i < bea.options.size(); ++i)
                    row(bea.options[i].name, {0, i}, bea.options[i].items, int(std::min(bea.options[i].selected, bea.options[i].items.size() - 1)));
                if (!bea.files.empty()) header(L"FILES");
                for (std::size_t i = 0; i < bea.files.size(); ++i) {
                    std::vector<std::wstring> names;
                    for (const auto& choice : bea.files[i].choices) names.push_back(std::filesystem::path(choice).stem().wstring());
                    row(bea.files[i].name, {1, i}, names, int(std::min(bea.files[i].selected, names.size() - 1)));
                }
                if (!bea.offsets.empty()) header(L"OFFSETS");
                for (std::size_t i = 0; i < bea.offsets.size(); ++i)
                    for (std::size_t part = 0; part < axes.size(); ++part)
                        if (bea.offsets[i].axes[part])
                            spinner(bea.offsets[i].name + L" " + axes[part], {2, i, part, -9999, 9999}, bea.offsets[i].values[part]);
            } else {
                const auto& lr2 = custom->doc.header;
                bool any = false;
                for (std::size_t i = 0; i < lr2.options.size(); ++i) {
                    if (lr2.options[i].choices.empty()) continue;
                    if (!any) header(L"OPTIONS");
                    any = true;
                    std::vector<std::wstring> items;
                    for (const auto& choice : lr2.options[i].choices) items.push_back(wideUtf8(choice));
                    row(wideUtf8(lr2.options[i].name), {0, i}, items, int(std::min<std::size_t>(std::size_t(std::max(0, lr2.options[i].selected)), items.size() - 1)));
                }
                any = false;
                for (std::size_t i = 0; i < lr2.files.size(); ++i) {
                    if (custom->stems[i].empty()) continue;
                    if (!any) header(L"FILES");
                    any = true;
                    std::vector<std::wstring> items;
                    for (const auto& stem : custom->stems[i]) items.push_back(wideUtf8(stem));
                    PanelAction action{1, i};
                    row(wideUtf8(lr2.files[i].name), action, items, panelValue(action));
                }
                any = false;
                for (std::size_t i = 0; i < lr2.offsets.size(); ++i)
                    for (std::size_t part = 0; part < axes.size(); ++part) {
                        if (!lr2.offsets[i].enabled[part]) continue;
                        if (!any) header(L"OFFSETS");
                        any = true;
                        spinner(wideUtf8(lr2.offsets[i].name) + L" " + axes[part], {2, i, part, -lr2Range[part], lr2Range[part]}, custom->offsetValues[i][part]);
                    }
            }
        }
    RECT area{};
    GetClientRect(skinPanel, &area);
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE};
    info.nMin = 0; info.nMax = scaled(y + 8) - 1; info.nPage = UINT(area.bottom);
    SetScrollInfo(skinPanel, SB_VERT, &info, TRUE);
    panelBuilding = false;
}
void showSkinTab() {
    if (skinCatalogScanned) return;
    const HCURSOR previous = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    scanSkinCatalog();
    refreshSkinChoice();
    rebuildSkinPanel();
    SetCursor(previous);
}
void reloadSkinFields() {
    for (auto& field : skinFields) {
        field.baseline = soluthm::iniText(config,field.section,field.key.c_str());
        const auto& value = field.baseline.empty() ? field.fallback : field.baseline;
        if (field.choice) selectSkinChoice(field.control,value,field.fallback);
        else if (field.check) SendMessageW(field.control,BM_SETCHECK,value==L"0"?BST_UNCHECKED:BST_CHECKED,0);
        else SetWindowTextW(field.control,(field.path ? skinPathDecode(value) : value).c_str());
        field.initial = skinFieldValue(field);
    }
    for (size_t i = 0; i < slotState.size(); ++i) {
        slotState[i].baseline = soluthm::iniText(config, L"LR2Skin", launcherSkinSlots[i].key);
        slotState[i].path = skinPathDecode(slotState[i].baseline);
        slotState[i].initial = slotValue(i);
    }
    customStates.clear();
    if (skinCatalogScanned) { refreshSkinChoice(); rebuildSkinPanel(); }
}

// ---- Controls shared by the tabs
void settingCaption(int page,const wchar_t* title,int x,int y,int width=175) {
    control(L"STATIC",title,x,y+4,width,24,0,page);
}
void sectionHeader(int page,const wchar_t* title,int x,int y) {
    HWND header=control(L"STATIC",title,x,y,400,26,0,page);
    if(header&&skinPanelBold)SendMessageW(header,WM_SETFONT,reinterpret_cast<WPARAM>(skinPanelBold),TRUE);
}
void settingEdit(int page,const wchar_t* title,int x,int y,int width,int id,const wchar_t* section,
    const wchar_t* key,const wchar_t* fallback,int minimum,int maximum,int labelWidth=175) {
    settingCaption(page,title,x,y,labelWidth);
    HWND input=control(L"EDIT",L"",x+labelWidth,y,width,28,id,page,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP);
    skinFields.push_back({input,section,key,fallback,{},{},false,false,true,false,minimum,maximum});
}
HWND settingCombo(int page,const wchar_t* title,int x,int y,int width,int id,const wchar_t* section,
    const wchar_t* key,const wchar_t* fallback,std::initializer_list<std::pair<int,const wchar_t*>> options) {
    settingCaption(page,title,x,y);
    HWND input=control(L"COMBOBOX",L"",x+175,y,width,180,id,page,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
    for(auto [value,label]:options)addSkinChoice(input,value,label);
    skinFields.push_back({input,section,key,fallback,{},{},false,true});
    return input;
}
HWND settingCheck(int page,const wchar_t* title,int x,int y,int width,int id,const wchar_t* section,
    const wchar_t* key,const wchar_t* fallback) {
    HWND input=control(L"BUTTON",title,x,y,width,28,id,page,BS_AUTOCHECKBOX|WS_TABSTOP);
    skinFields.push_back({input,section,key,fallback,{},{},false,false,false,true});
    return input;
}
// A path box (type or Browse) with Clear, stored as the plain text the game reads.
void settingFolder(int page,const wchar_t* title,int y,int editId,int browseId,int clearId,const wchar_t* section,const wchar_t* key) {
    settingCaption(page,title,35,y,130);
    HWND input=control(L"EDIT",L"",165,y,520,28,editId,page,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP);
    skinFields.push_back({input,section,key,L"",{},{},false,false,false,false,0,0,true});
    control(L"BUTTON",L"Browse",695,y,85,28,browseId,page,WS_TABSTOP);
    control(L"BUTTON",L"Clear",790,y,75,28,clearId,page,WS_TABSTOP);
}

void createSkinSettings() {
    const int page=skinPage;
    skinPanelBold=CreateFontW(-scaled(16),0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    settingCaption(page,L"Category",35,57,70);
    skinCategoryChoice=control(L"COMBOBOX",L"",105,57,170,260,categoryId,page,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
    for(const auto& slot:launcherSkinSlots)add(skinCategoryChoice,slot.label);
    select(skinCategoryChoice,0);
    settingCaption(page,L"Skin",290,57,45);
    skinChoice=control(L"COMBOBOX",L"",335,57,350,260,skinChoiceId,page,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
    control(L"BUTTON",L"Browse",695,57,85,28,skinBrowseId,page,WS_TABSTOP);
    control(L"BUTTON",L"Update",790,57,75,28,skinUpdateId,page,WS_TABSTOP);
    WNDCLASSW panelClass{};panelClass.lpfnWndProc=skinPanelProc;panelClass.hInstance=GetModuleHandleW(nullptr);panelClass.lpszClassName=L"SoluthmSkinPanel";
    panelClass.hCursor=LoadCursorW(nullptr,IDC_ARROW);panelClass.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);RegisterClassW(&panelClass);
    skinPanel=CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_CLIENTEDGE,panelClass.lpszClassName,L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_CLIPCHILDREN,
        scaled(35),scaled(95),scaled(830),scaled(285),window,nullptr,panelClass.hInstance,nullptr);
    if(skinPanel)pages.emplace_back(skinPanel,page);
    settingCheck(page,L"Score graph",35,392,200,160,L"LR2Skin",L"ScoreGraph",L"1");
}
// [Songs] menu music and system sound folders. Same [Sound] keys the game reads at startup;
// an empty value keeps the built-in sounds.
void createSongSoundSettings() {
    sectionHeader(songsPage,L"BGM AND SOUNDS",35,402);
    settingFolder(songsPage,L"BGM folder",435,158,bgmBrowseId,bgmClearId,L"Sound",L"SystemBgmFolder");
    settingFolder(songsPage,L"Sounds folder",470,159,soundBrowseId,soundClearId,L"Sound",L"SystemSoundFolder");
}
void createPlayerSettings() {
    const int page=playerPage;
    const std::initializer_list<std::pair<int,const wchar_t*>> laneOptions{
        {0,L"OFF"},{1,L"MIRROR"},{2,L"RANDOM"},{3,L"S-RANDOM"},{4,L"H-RANDOM"},{5,L"ALL-SCR"},{6,L"R-RANDOM"},
        {7,L"SPIRAL"},{8,L"CROSS"},{9,L"RANDOM-EX"},{10,L"S-RANDOM-EX"}};
    settingCombo(page,L"Gauge",35,57,220,130,L"Gameplay",L"GrooveGaugeMode",L"0",
        {{0,L"NORMAL"},{1,L"EASY"},{2,L"HARD"},{3,L"DEATH"},{4,L"P-ATTACK"},{5,L"G-ATTACK"},{6,L"ASSIST EASY"},{7,L"EX-HARD"},{8,L"HAZARD"}});
    settingEdit(page,L"Judge offset (ms)",470,57,220,131,L"Gameplay",L"JudgeOffsetMs",L"0",-100,100);
    settingCombo(page,L"Random 1P",35,96,220,132,L"Gameplay",L"LaneOption",L"0",laneOptions);
    settingCombo(page,L"Random 2P",470,96,220,133,L"Gameplay",L"LaneOption2P",L"0",laneOptions);
    settingEdit(page,L"Hi-speed (x0.25)",35,135,220,134,L"Display",L"SpeedSteps",L"4",2,40);
    settingCombo(page,L"Hi-speed fix",470,135,220,135,L"Display",L"HiSpeedFix",L"0",
        {{0,L"OFF"},{1,L"START"},{2,L"MAX"},{3,L"MAIN"},{4,L"MIN"},{5,L"CONSTANT"}});
    settingEdit(page,L"Lane cover (0~100)",35,174,220,136,L"Display",L"LaneCover",L"0",0,100);
    settingEdit(page,L"Lane hidden (0~100)",470,174,220,137,L"Display",L"LaneHidden",L"0",0,100);
    settingCombo(page,L"Auto judge adjust",35,213,220,138,L"Gameplay",L"AutoJudgeMode",L"1",
        {{0,L"OFF"},{1,L"SUGGEST"},{2,L"REALTIME"}});
    settingCombo(page,L"Accuracy limit",470,213,220,139,L"Gameplay",L"AccuracyLimit",L"0",
        {{0,L"OFF"},{1,L"Below PGREAT"},{2,L"Below GREAT"},{3,L"Below GOOD"},{4,L"Below BAD"}});
    // A missing 2P value follows the 1P one, as the game reads it.
    const auto scratch=soluthm::iniText(config,L"Gameplay",L"AutoScratch");
    settingCheck(page,L"Auto scratch 1P",35,256,220,140,L"Gameplay",L"AutoScratch",L"0");
    settingCheck(page,L"Auto scratch 2P",470,256,220,141,L"Gameplay",L"AutoScratch2P",scratch.empty()||scratch==L"0"?L"0":L"1");
    settingCheck(page,L"Song intro",35,295,220,142,L"Gameplay",L"SongIntro",L"1");
    settingCheck(page,L"Start wait",470,295,220,143,L"Gameplay",L"StartWait",L"1");
    settingCombo(page,L"DP option",35,334,220,144,L"Gameplay",L"DpOption",L"0",{{0,L"OFF"},{1,L"FLIP"},{2,L"BATTLE"},{3,L"L-ASSIST"}});
    settingCombo(page,L"Gauge auto shift",470,334,220,145,L"Gameplay",L"GaugeAutoShift",L"0",
        {{0,L"OFF"},{1,L"CONTINUE"},{2,L"SURVIVAL TO GROOVE"},{3,L"BEST CLEAR"},{4,L"SELECT TO UNDER"}});
    settingCombo(page,L"Bottom shift gauge",35,373,220,146,L"Gameplay",L"BottomShiftableGauge",L"0",{{0,L"ASSIST EASY"},{1,L"EASY"},{2,L"NORMAL"}});
}
// Validates a beatoraja file for the given screen with the same converter the game uses.
bool beatorajaSkinReadable(const std::filesystem::path& path,soluthm::skin::ScreenKind screen){
    return soluthm::skin::beatoraja::isBeatorajaSkin(path)&&bool(soluthm::skin::beatoraja::convert(path,{},screen).loaded);
}
std::filesystem::path pickPath(const wchar_t* typeName,const wchar_t* pattern,bool folders,const std::filesystem::path& start){
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return {};
    COMDLG_FILTERSPEC filter{typeName,pattern};if(!folders)dialog->SetFileTypes(1,&filter);
    dialog->SetOptions((folders?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST)|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR);
    std::error_code error;Microsoft::WRL::ComPtr<IShellItem> folder;
    if(!start.empty()&&std::filesystem::is_directory(start,error)&&SUCCEEDED(SHCreateItemFromParsingName(start.c_str(),nullptr,IID_PPV_ARGS(&folder))))dialog->SetFolder(folder.Get());
    if(dialog->Show(window)!=S_OK)return {};Microsoft::WRL::ComPtr<IShellItem> item;PWSTR value{};if(FAILED(dialog->GetResult(&item))||FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&value)))return {};
    const std::filesystem::path path(value);CoTaskMemFree(value);return path;
}
void pickSkinFile(){
    const int slot=currentSkinSlot();
    const auto path=pickPath(L"LR2 / beatoraja skin",L"*.lr2skin;*.json;*.luaskin",false,base/L"Assets/Skins");
    if(path.empty())return;
    const auto& entry=launcherSkinSlots[size_t(slot)];
    if(soluthm::skin::beatoraja::isBeatorajaSkin(path)) {
        if(!entry.kind||!beatorajaSkinReadable(path,*entry.kind)){message(L"Cannot use this beatoraja skin for this screen. Selection unchanged.");return;}
    } else if(_wcsicmp(path.extension().c_str(),L".lr2skin")!=0){message(L"Unsupported skin file. Selection unchanged.");return;}
    slotState[size_t(slot)].path=path;refreshSkinChoice();rebuildSkinPanel();
}
void pickSkinFolder(int editId){
    const auto path=pickPath(L"",L"",true,{});
    if(!path.empty())SetWindowTextW(GetDlgItem(window,editId),path.c_str());
}
// The skin dropdown chose a different file for the current screen.
void skinChoiceChanged(){
    const int index=selected(skinChoice);
    if(index<0||index>=int(shownSkins.size()))return;
    slotState[size_t(currentSkinSlot())].path=shownSkins[size_t(index)];
    rebuildSkinPanel();
}
