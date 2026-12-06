struct SkinField {
    HWND control;
    const wchar_t* section;
    std::wstring key, fallback, baseline, initial;
    bool path{}, choice{}, numeric{}, check{};
    int minimum{}, maximum{};
};
std::vector<SkinField> skinFields;
HWND customFps{};

std::wstring skinPathEncode(const std::wstring& path){int n=WideCharToMultiByte(CP_UTF8,0,path.data(),int(path.size()),nullptr,0,nullptr,nullptr);std::string bytes(n,0);WideCharToMultiByte(CP_UTF8,0,path.data(),int(path.size()),bytes.data(),n,nullptr,nullptr);std::wstring out=L"utf8:";for(unsigned char c:bytes){out+=L"0123456789abcdef"[c>>4];out+=L"0123456789abcdef"[c&15];}return out;}
std::wstring skinPathDecode(const std::wstring& value){if(!value.starts_with(L"utf8:"))return value;std::string bytes;for(size_t i=5;i+1<value.size();i+=2){try{bytes+=char(std::stoi(value.substr(i,2),nullptr,16));}catch(...){return {};}}int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0);std::wstring out(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),out.data(),n);return out;}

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
void reloadSkinFields() {
    for (auto& field : skinFields) {
        field.baseline = soluthm::iniText(config,field.section,field.key.c_str());
        const auto& value = field.baseline.empty() ? field.fallback : field.baseline;
        if (field.choice) selectSkinChoice(field.control,value,field.fallback);
        else if (field.check) SendMessageW(field.control,BM_SETCHECK,value==L"0"?BST_UNCHECKED:BST_CHECKED,0);
        else SetWindowTextW(field.control,(field.path ? skinPathDecode(value) : value).c_str());
        field.initial = skinFieldValue(field);
    }
}

constexpr int playerPage = 0, skinPage = 2;
void settingCaption(int page,const wchar_t* title,int x,int y,int width=175) {
    control(L"STATIC",title,x,y+4,width,24,0,page);
}
void settingEdit(int page,const wchar_t* title,int x,int y,int width,int id,const wchar_t* section,
    const wchar_t* key,const wchar_t* fallback,int minimum,int maximum) {
    settingCaption(page,title,x,y);
    HWND input=control(L"EDIT",L"",x+175,y,width,28,id,page,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP);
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

// One [LR2Skin] slot per screen. The game accepts an LR2 (.lr2skin) or a beatoraja (.json / .luaskin)
// file in each; a beatoraja file only fits the screens it can be converted for (no value: LR2 only).
struct LauncherSkinSlot { const wchar_t* key; const wchar_t* label; std::optional<soluthm::skin::ScreenKind> kind; };
using SkinScreen = soluthm::skin::ScreenKind;
const std::array<LauncherSkinSlot,12> launcherSkinSlots{{
    {L"Select",L"Select",SkinScreen::Select},{L"Decide",L"Decide",SkinScreen::SongIntro},
    {L"Play7",L"Play 7KEY",SkinScreen::Play},{L"Play5",L"Play 5KEY",SkinScreen::Play},
    {L"Play14",L"Play 14KEY",SkinScreen::Play},{L"Play10",L"Play 10KEY",SkinScreen::Play},
    {L"Play9",L"Play 9KEY",SkinScreen::Play},{L"Result",L"Result",SkinScreen::Result},
    {L"SoundSet",L"Sound set",std::nullopt},{L"CourseResult",L"Course result",SkinScreen::Result},
    {L"SkinSelect",L"Skin select",std::nullopt},{L"KeyConfig",L"Key config",std::nullopt}}};
constexpr int skinEditId = 150, skinBrowseId = 170, skinClearId = 190;

void createSkinSettings() {
    const int page=skinPage;
    for(int i=0;i<int(launcherSkinSlots.size());++i) {
        const int y=57+i*33;
        settingCaption(page,launcherSkinSlots[size_t(i)].label,35,y,130);
        HWND input=control(L"EDIT",L"",165,y,520,28,skinEditId+i,page,WS_BORDER|ES_AUTOHSCROLL|ES_READONLY|WS_TABSTOP);
        skinFields.push_back({input,L"LR2Skin",launcherSkinSlots[size_t(i)].key,L"",{},{},true});
        control(L"BUTTON",L"Browse",695,y,85,28,skinBrowseId+i,page,WS_TABSTOP);
        control(L"BUTTON",L"Clear",790,y,75,28,skinClearId+i,page,WS_TABSTOP);
    }
    settingCheck(page,L"Score graph",35,57+12*33+6,200,210,L"LR2Skin",L"ScoreGraph",L"1");
    settingCheck(page,L"BGA extend",250,57+12*33+6,200,211,L"LR2Skin",L"BgaExtend",L"0");
}
void createPlayerSettings() {
    const int page=playerPage;
    const std::initializer_list<std::pair<int,const wchar_t*>> laneOptions{
        {0,L"OFF"},{1,L"MIRROR"},{2,L"RANDOM"},{3,L"S-RANDOM"},{4,L"H-RANDOM"},{5,L"ALL-SCR"},{6,L"R-RANDOM"}};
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
}
// Validates a beatoraja file for the given screen with the same converter the game uses.
bool beatorajaSkinReadable(const std::filesystem::path& path,soluthm::skin::ScreenKind screen){
    return soluthm::skin::beatoraja::isBeatorajaSkin(path)&&bool(soluthm::skin::beatoraja::convert(path,{},screen).loaded);
}
void pickSkinSlot(int slot){
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return;
    COMDLG_FILTERSPEC filter{L"LR2 / beatoraja skin",L"*.lr2skin;*.json;*.luaskin"};dialog->SetFileTypes(1,&filter);dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_NOCHANGEDIR);
    std::error_code error;const auto skins=base/L"Assets/Skins";Microsoft::WRL::ComPtr<IShellItem> folder;
    if(std::filesystem::is_directory(skins,error)&&SUCCEEDED(SHCreateItemFromParsingName(skins.c_str(),nullptr,IID_PPV_ARGS(&folder))))dialog->SetFolder(folder.Get());
    if(dialog->Show(window)!=S_OK)return;Microsoft::WRL::ComPtr<IShellItem> item;PWSTR value{};if(FAILED(dialog->GetResult(&item))||FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&value)))return;
    const std::filesystem::path path(value);CoTaskMemFree(value);
    const auto& entry=launcherSkinSlots[size_t(slot)];
    if(soluthm::skin::beatoraja::isBeatorajaSkin(path)) {
        if(!entry.kind||!beatorajaSkinReadable(path,*entry.kind)){message(L"Cannot use this beatoraja skin for this screen. Selection unchanged.");return;}
    } else if(_wcsicmp(path.extension().c_str(),L".lr2skin")!=0){message(L"Unsupported skin file. Selection unchanged.");return;}
    SetWindowTextW(GetDlgItem(window,skinEditId+slot),path.c_str());
}
