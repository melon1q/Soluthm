struct SkinField {
    HWND control;
    const wchar_t* section;
    std::wstring key, fallback, baseline, initial;
    bool path{}, choice{}, numeric{}, check{};
    int minimum{}, maximum{};
    bool named{};   // value is a name from launcherNoteGroups (item data 0 = automatic)
};
std::vector<SkinField> skinFields;
HWND customFps{}, hitEffectChoice{}, noteGroupChoice{};
std::vector<std::wstring> launcherNoteGroups;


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
    if (field.named) {
        const int index = selected(field.control);
        const auto item = index < 0 ? 0 : static_cast<size_t>(SendMessageW(field.control, CB_GETITEMDATA, index, 0));
        return item > 0 && item <= launcherNoteGroups.size() ? skinSettingEncode(launcherNoteGroups[item - 1]) : std::wstring();
    }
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
std::filesystem::path launcherSkinFile() {
    wchar_t path[32768]{};
    GetWindowTextW(GetDlgItem(window,60), path, 32768);
    auto skin = std::filesystem::path(path);
    if (skin.empty()) {
        const auto skins = base / L"Assets/Skins";
        skin = skins / L"DefaultSkin/DefaultReference.semaskin";
        std::error_code error;
        if (!std::filesystem::is_regular_file(skin,error)) skin = skins / L"DefaultReference.semaskin";
    }
    return skin;
}
// Lists Notes/<name>-NoteGroup.png of the selected skin folder; the label is the name before "-NoteGroup".
void refreshLauncherNoteGroups(const std::wstring* wanted = nullptr) {
    std::wstring name;
    if (wanted) name = *wanted;
    else {
        const auto old = selected(noteGroupChoice);
        const auto item = old < 0 ? 0 : static_cast<size_t>(SendMessageW(noteGroupChoice, CB_GETITEMDATA, old, 0));
        name = old < 0 ? skinSettingDecode(soluthm::iniText(config,L"Skin",L"NoteGroup"))
            : item > 0 && item <= launcherNoteGroups.size() ? launcherNoteGroups[item - 1] : std::wstring();
    }
    launcherNoteGroups.clear();
    for (auto& entry : skinNoteGroupFiles(launcherSkinFile().parent_path())) launcherNoteGroups.push_back(entry.first);
    SendMessageW(noteGroupChoice,CB_RESETCONTENT,0,0);
    addSkinChoice(noteGroupChoice,0,L"Auto / Default");
    int chosen = 0;
    for (size_t i = 0; i < launcherNoteGroups.size(); ++i) {
        addSkinChoice(noteGroupChoice,int(i + 1),launcherNoteGroups[i]);
        if (_wcsicmp(launcherNoteGroups[i].c_str(), name.c_str()) == 0) chosen = int(i + 1);
    }
    select(noteGroupChoice, chosen);
}
void refreshLauncherHitEffects() {
    refreshLauncherNoteGroups();
    const auto old = selected(hitEffectChoice);
    const auto value = old < 0 ? soluthm::iniText(config,L"Skin",L"HitEffect") :
        std::to_wstring(SendMessageW(hitEffectChoice, CB_GETITEMDATA, old, 0));
    wchar_t path[32768]{};
    GetWindowTextW(GetDlgItem(window,60), path, 32768);
    auto skin = std::filesystem::path(path);
    if (skin.empty()) {
        const auto skins = base / L"Assets/Skins";
        skin = skins / L"DefaultSkin/DefaultReference.semaskin";
        std::error_code error;
        if (!std::filesystem::is_regular_file(skin,error)) skin = skins / L"DefaultReference.semaskin";
    }
    SendMessageW(hitEffectChoice,CB_RESETCONTENT,0,0);
    addSkinChoice(hitEffectChoice,0,L"Auto / Default");
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput startup;
    if (Gdiplus::GdiplusStartup(&token,&startup,nullptr) == Gdiplus::Ok) {
        for (const auto& [number,file] : skinHitEffectFiles(skin.parent_path())) {
            TurntableImage image;
            const int frames = skinHitEffectFrames(file);
            if (frames >= 1 && frames <= 32 && loadRasterPngFile(file,image) && image.width()%frames==0)
                addSkinChoice(hitEffectChoice,number,std::to_wstring(number)+L".png");
        }
        Gdiplus::GdiplusShutdown(token);
    }
    selectSkinChoice(hitEffectChoice,value,L"0");
}
void reloadSkinFields() {
    for (auto& field : skinFields) {
        field.baseline = soluthm::iniText(config,field.section,field.key.c_str());
        const auto& value = field.baseline.empty() ? field.fallback : field.baseline;
        if (field.control == hitEffectChoice) {
            refreshLauncherHitEffects();
            selectSkinChoice(field.control,value,field.fallback);
        } else if (field.named) {
            const auto name = skinSettingDecode(value);
            refreshLauncherNoteGroups(&name);
        } else if (field.choice) selectSkinChoice(field.control,value,field.fallback);
        else if (field.check) SendMessageW(field.control,BM_SETCHECK,value==L"0"?BST_UNCHECKED:BST_CHECKED,0);
        else SetWindowTextW(field.control,(field.path ? skinPathDecode(value) : value).c_str());
        field.initial = skinFieldValue(field);
    }
}
constexpr int skinPage = 0, playerPage = 3;
void settingCaption(int page,const wchar_t* title,int x,int y,int width=175) {
    control(L"STATIC",title,x,y+4,width,24,0,page);
}
void settingEdit(int page,const wchar_t* title,int x,int y,int width,int id,const wchar_t* section,
    const wchar_t* key,const wchar_t* fallback,int minimum,int maximum,bool numeric=true,bool path=false) {
    settingCaption(page,title,x,y);
    HWND input=control(L"EDIT",L"",x+175,y,width,28,id,page,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP|(numeric?0:ES_READONLY));
    skinFields.push_back({input,section,key,fallback,{},{},path,false,numeric,false,minimum,maximum});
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
void createSkinSettings() {
    const int page=skinPage;
    settingEdit(page,L"Skin package",35,57,430,60,L"Skin",L"PackagePath",L"",0,0,false,true);
    control(L"BUTTON",L"Browse...",650,57,96,28,61,page,WS_TABSTOP);
    control(L"BUTTON",L"Default",757,57,108,28,62,page,WS_TABSTOP);
    settingCombo(page,L"Hybrid box background",35,96,430,64,L"Browse",L"Background",L"2",
        {{0,L"Solid"},{1,L"Song BGA / video"},{2,L"Song title image"},{3,L"Custom image"}});
    settingEdit(page,L"Custom image",35,135,430,67,L"Browse",L"CustomBackground",L"",0,0,false);
    control(L"BUTTON",L"Choose image...",650,135,215,28,68,page,WS_TABSTOP);
    settingEdit(page,L"Blur (0~100)",35,174,220,65,L"Browse",L"Blur",L"20",0,100);
    settingEdit(page,L"Opacity (0~100)",470,174,220,66,L"Browse",L"Opacity",L"10",0,100);
    const std::initializer_list<std::pair<int,const wchar_t*>> modes{{-1,L"Skin"},{0,L"Font"},{1,L"Image"}};
    settingCombo(page,L"Judgement display",35,213,220,70,L"Skin",L"JudgementMode",L"1",modes);
    settingCombo(page,L"Combo display",470,213,220,71,L"Skin",L"ComboMode",L"1",modes);
    settingEdit(page,L"Judgement Y offset",35,252,220,63,L"Gameplay",L"JudgementTextYOffset",L"0",-256,256);
    hitEffectChoice=settingCombo(page,L"Hit effect",470,252,220,72,L"Skin",L"HitEffect",L"0",{});
    settingCaption(page,L"Note image",35,291);
    noteGroupChoice=control(L"COMBOBOX",L"",210,291,220,180,79,page,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
    skinFields.push_back({noteGroupChoice,L"Skin",L"NoteGroup",L"",{},{},false,false,false,false,0,0,true});
    settingCombo(page,L"Gear position",470,291,103,74,L"Display",L"GearPosition",L"1",{{0,L"Left"},{1,L"Center"},{2,L"Right"}});
    settingCheck(page,L"Mirror UI",753,291,112,77,L"Skin",L"MirrorGearUi",L"0");
    settingEdit(page,L"Lane opacity (0~100)",35,330,220,75,L"Display",L"LaneTransparency",L"34",0,100);
    settingEdit(page,L"Separator opacity",470,330,220,76,L"Display",L"SeparatorOpacity",L"100",0,100);
    settingCaption(page,L"Separators",35,369);
    for(int i=0;i<7;++i) {
        const auto title=i==0?L"S|1":std::to_wstring(i)+L"|"+std::to_wstring(i+1);
        settingCheck(page,title.c_str(),210+i*88,369,83,90+i,L"Display",(L"Separator"+std::to_wstring(i)).c_str(),i==0?L"1":L"0");
    }
    for(int lane=0;lane<8;++lane) {
        const int x=35+(lane%4)*207, y=408+(lane/4)*36;
        const auto title=lane==0?L"Scratch":L"Key "+std::to_wstring(lane);
        settingCaption(page,title.c_str(),x,y,84);
        auto input=control(L"COMBOBOX",L"",x+88,y,110,120,100+lane,page,CBS_DROPDOWNLIST|WS_TABSTOP);
        addSkinChoice(input,lane==0?3:7,lane==0?L"Green":L"White");
        addSkinChoice(input,lane==0?4:2,lane==0?L"Red":L"Blue");
        skinFields.push_back({input,L"NoteColors",L"Lane"+std::to_wstring(lane),lane==0?L"4":lane%2?L"7":L"2",{},{},false,true});
    }
    // Beatoraja result skin (type 7): replaces only the result screen; empty keeps the package's result screen.
    settingEdit(page,L"Beatoraja result skin",35,486,430,80,L"Skin",L"BeatorajaResultPath",L"",0,0,false,true);
    control(L"BUTTON",L"Browse...",650,486,96,28,81,page,WS_TABSTOP);
    control(L"BUTTON",L"Clear",757,486,108,28,82,page,WS_TABSTOP);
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
// Validates a Beatoraja file for the given screen with the same converter the game uses.
bool beatorajaSkinReadable(const std::filesystem::path& path,soluthm::skin::ScreenKind screen){
    return soluthm::skin::beatoraja::isBeatorajaSkin(path)&&bool(soluthm::skin::beatoraja::convert(path,{},screen).loaded);
}
void pickBeatorajaResultSkin(){
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return;
    COMDLG_FILTERSPEC filter{L"Beatoraja result skin",L"*.json;*.luaskin"};dialog->SetFileTypes(1,&filter);dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_NOCHANGEDIR);
    if(dialog->Show(window)!=S_OK)return;Microsoft::WRL::ComPtr<IShellItem> item;PWSTR value{};if(FAILED(dialog->GetResult(&item))||FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&value)))return;
    const std::filesystem::path path(value);CoTaskMemFree(value);
    if(!beatorajaSkinReadable(path,soluthm::skin::ScreenKind::Result)){message(L"Cannot read the result skin (type 7). Selection unchanged.");return;}
    SetWindowTextW(GetDlgItem(window,80),path.c_str());
}
void pickSkinAsset(bool skin){
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))return;
    COMDLG_FILTERSPEC filter{skin?L"Soluthm / beatoraja skin":L"Image",skin?L"*.semaskin;*.json;*.luaskin":L"*.png;*.jpg;*.jpeg;*.bmp"};dialog->SetFileTypes(1,&filter);dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_NOCHANGEDIR);
    if(dialog->Show(window)!=S_OK)return;Microsoft::WRL::ComPtr<IShellItem> item;PWSTR value{};if(FAILED(dialog->GetResult(&item))||FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&value)))return;
    const std::filesystem::path path(value);CoTaskMemFree(value);
    if(skin){const bool readable=soluthm::skin::beatoraja::isBeatorajaSkin(path)?beatorajaSkinReadable(path,soluthm::skin::ScreenKind::Play):bool(soluthm::skin::SkinLoader{}.load(path));if(!readable){message(L"Cannot read the skin. Selection unchanged.");return;}SetWindowTextW(GetDlgItem(window,60),path.c_str());refreshLauncherHitEffects();}
    else {soluthm::SettingsGate gate(config);if(!gate.acquire()){message(L"Close the game before changing the image.");return;}ULONG_PTR token{};Gdiplus::GdiplusStartupInput startup;Gdiplus::GdiplusStartup(&token,&startup,nullptr);std::wstring name,error;const bool copied=copyUserBackgroundImage(path,base/L"Assets",name,error);Gdiplus::GdiplusShutdown(token);if(!copied){message(error);return;}SetWindowTextW(GetDlgItem(window,67),name.c_str());select(GetDlgItem(window,64),3);}
}
