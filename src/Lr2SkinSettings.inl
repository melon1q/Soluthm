// LR2 skin selection on the settings skin page. Included by Main.cpp before SettingsRmlPage.inl.
// The command line still overrides these values for one run and is never written back.
#ifdef BMS_ENABLE_SKIN_BINDINGS
struct Lr2ScreenSlot {
    const char* element;
    const wchar_t* iniKey;
    const wchar_t* label;
    soluthm::skin::lr2::ScreenType type;
    std::filesystem::path* file;
};
constexpr std::size_t lr2ScreenSlotCount=18;
std::array<Lr2ScreenSlot,lr2ScreenSlotCount> lr2ScreenSlots() {
    using soluthm::skin::lr2::ScreenType;
    return {{{"lr2-select",L"Select",L"선곡",ScreenType::Select,&gLr2SelectFile},
             {"lr2-decide",L"Decide",L"곡 시작",ScreenType::Decide,&gLr2DecideFile},
             {"lr2-play7",L"Play7",L"7KEY 플레이",ScreenType::Play7Key,&gLr2PlayFile},
             {"lr2-play5",L"Play5",L"5KEY 플레이",ScreenType::Play5Key,&gLr2Play5File},
             {"lr2-play14",L"Play14",L"14KEY 플레이",ScreenType::Play14Key,&gLr2Play14File},
             {"lr2-play10",L"Play10",L"10KEY 플레이",ScreenType::Play10Key,&gLr2Play10File},
             {"lr2-play9",L"Play9",L"9KEY 플레이",ScreenType::Play9Key,&gLr2Play9File},
             {"lr2-result",L"Result",L"결과",ScreenType::Result,&gLr2ResultFile},
             {"lr2-soundset",L"SoundSet",L"사운드셋",ScreenType::SoundSet,&gLr2SoundSetFile},
             {"lr2-courseresult",L"CourseResult",L"코스 결과",ScreenType::CourseResult,&gLr2CourseResultFile},
             {"lr2-skinselect",L"SkinSelect",L"스킨 선택",ScreenType::SkinSelect,&gLr2SkinSelectFile},
             {"lr2-keyconfig",L"KeyConfig",L"키 설정",ScreenType::KeyConfig,&gLr2KeyConfigFile},
             {"lr2-play7battle",L"Play7Battle",L"7KEY BATTLE 플레이",ScreenType::Play7Battle,&gLr2Play7BattleFile},
             {"lr2-play5battle",L"Play5Battle",L"5KEY BATTLE 플레이",ScreenType::Play5Battle,&gLr2Play5BattleFile},
             {"lr2-play24",L"Play24",L"24KEY 플레이",ScreenType::Play24Key,&gLr2Play24File},
             {"lr2-play4",L"Play4",L"4KEY 플레이",ScreenType::Play4Key,&gLr2Play4File},
             {"lr2-play6",L"Play6",L"6KEY 플레이",ScreenType::Play6Key,&gLr2Play6File},
             {"lr2-play8",L"Play8",L"8KEY 플레이",ScreenType::Play8Key,&gLr2Play8File}}};
}
std::filesystem::path gLr2SkinRoot;
std::filesystem::path gLr2LegacySkinRoot;
std::vector<soluthm::skin::lr2::SkinEntry> gLr2Skins;
int gLr2CustomScreen{};
std::string gLr2CustomItem;

// Separators and letter case differ between a typed path, a saved one and a directory scan.
bool sameLr2SkinFile(std::filesystem::path a,std::filesystem::path b) {
    a=a.lexically_normal().make_preferred();
    b=b.lexically_normal().make_preferred();
    return _wcsicmp(a.c_str(),b.c_str())==0;
}
std::string lr2Utf8(std::wstring_view text) {
    if(text.empty())return {};
    const int size=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string out(static_cast<std::size_t>(std::max(0,size)),'\0');
    if(size>0)WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),size,nullptr,nullptr);
    return out;
}
// Same lossless "utf8:<hex>" form as the Soluthm skin path: existing INI files can be ANSI.
void writeLr2IniPath(const wchar_t* key,const std::filesystem::path& path) {
    if(gSettingsFile.empty())return;
    std::wstring encoded;
    if(!path.empty()) {
        constexpr wchar_t hex[]=L"0123456789abcdef";
        encoded=L"utf8:";
        for(unsigned char c:lr2Utf8(path.wstring())){encoded.push_back(hex[c>>4]);encoded.push_back(hex[c&15]);}
        if(encoded.size()>32000)return;
    }
    WritePrivateProfileStringW(L"LR2Skin",key,encoded.c_str(),gSettingsFile.c_str());
}
std::filesystem::path readLr2IniPath(const wchar_t* key) {
    std::wstring text(32768,L'\0');
    const auto count=GetPrivateProfileStringW(L"LR2Skin",key,L"",text.data(),static_cast<DWORD>(text.size()),gSettingsFile.c_str());
    if(count>=text.size()-1)return {};
    text.resize(count);
    if(text==L"@Soluthm/Play7")return {}; // Retired temporary bundle.
    if(!text.starts_with(L"utf8:"))return text;
    std::string bytes;
    const auto digit=[](wchar_t c){return c>=L'0'&&c<=L'9'?c-L'0':c>=L'a'&&c<=L'f'?c-L'a'+10:-1;};
    for(std::size_t i=5;i+1<text.size();i+=2) {
        const int high=digit(text[i]),low=digit(text[i+1]);
        if(high<0||low<0)return {};
        bytes.push_back(static_cast<char>(high*16+low));
    }
    try{return skinWide(bytes);}catch(const std::exception&){return {};}
}
void saveLr2SkinSettings() {
    if(gLr2CommandLine)return;
    for(const auto& slot:lr2ScreenSlots())writeLr2IniPath(slot.iniKey,*slot.file);
}
// A screen whose file is gone keeps using the Soluthm skin; the others are unaffected.
void loadLr2SkinSettings(const std::filesystem::path& executableDirectory=executableFolder()) {
    gLr2SkinRoot=executableDirectory/L"Assets/Skins";
    gLr2LegacySkinRoot=executableDirectory/L"Theme";
    gLr2SkinsScanned=false;
    if(gLr2CommandLine||gSettingsFile.empty())return;
    for(const auto& slot:lr2ScreenSlots()) {
        const auto path=readLr2IniPath(slot.iniKey);
        std::error_code error;
        *slot.file=!path.empty()&&std::filesystem::is_regular_file(path,error)?path:std::filesystem::path{};
    }
}
// Why each assigned skin cannot be drawn, or empty. Checked once per file and choice set.
std::array<std::filesystem::path,lr2ScreenSlotCount> gLr2CheckedFile;
std::array<std::wstring,lr2ScreenSlotCount> gLr2SlotError;

// Loads the skin the way the game will, without a GPU device, and reports the first fatal problem.
std::wstring lr2SkinLoadError(const Lr2ScreenSlot& slot) {
    using namespace soluthm::skin::lr2;
    if(slot.type==ScreenType::SoundSet)return {}; // Sounds, not a scene.
    if(beatorajaSkinFile(*slot.file)) {
        const auto target=isResultScreen(static_cast<int>(slot.type))?soluthm::skin::ScreenKind::Result:
            isSelectScreen(static_cast<int>(slot.type))?soluthm::skin::ScreenKind::Select:
            slot.type==ScreenType::Decide?soluthm::skin::ScreenKind::SongIntro:soluthm::skin::ScreenKind::Play;
        const auto converted=soluthm::skin::beatoraja::convert(*slot.file,{},target);
        return converted.loaded?std::wstring{}:skinWide(converted.loaded.error->message);
    }
    if(beatorajaOnlyScreen(slot.type))return slot.label+std::wstring(L"에는 beatoraja 스킨만 쓸 수 있습니다");
    try {
        Options options;
        options.screen=slot.type;
        options.choices=lr2SkinChoices(*slot.file);
        // One representative game state per screen: a selected song, a stage image, a cleared result.
        if(isSelectScreen(static_cast<int>(slot.type)))options.initialOptions=lr2SelectLoadOptions();
        else if(slot.type==ScreenType::Decide) {
            DecideState chosen;
            chosen.stageFile=true;
            options.initialOptions=decideOptions(chosen);
        }
        else if(isResultScreen(static_cast<int>(slot.type))) {
            ResultState cleared;
            cleared.cleared=true;
            if(slot.type==ScreenType::CourseResult)cleared.courseStages={3};
            options.initialOptions=resultOptions(cleared);
        }
        else options.condition=[type=static_cast<int>(slot.type)](int id)->std::optional<bool> {
            PlayFrame state;
            state.keys=playKeys(type);
            state.battle=isBattleScreen(type);
            if(const auto enabled=state.option(std::abs(id)))return *enabled==(id>0);
            return std::nullopt;
        };
        ScreenData song;
        song.songText.fill(L"Text");
        auto result=inspectLr2Scene(*slot.file,options,&song);
        if(result.scene)return {};
        std::string reason="스킨을 읽을 수 없습니다";
        for(const auto& diagnostic:result.diagnostics)if(diagnostic.error){
            return diagnostic.source.wstring()+L":"+std::to_wstring(diagnostic.line)+L" "+skinWide(diagnostic.message);
        }
        // A missing include is the usual cause: the theme is not where its paths say it is.
        for(const auto& diagnostic:result.diagnostics)
            if(diagnostic.message.starts_with("INCLUDE skipped")) {
                const auto name=diagnostic.message.find("): ");
                if(name!=std::string::npos)reason+=" · 찾지 못한 파일: "+diagnostic.message.substr(name+3);
                break;
            }
        return skinWide(reason);
    } catch(const std::exception&) {
        return L"스킨을 읽는 중 오류가 발생했습니다";
    }
}

// The chosen sound set's files, all empty without one.
decltype(bms::SystemSoundFolders::set) currentLr2SoundSet() {
    if(gLr2SoundSetFile.empty())return {};
    return soluthm::skin::lr2::readSoundSet(gLr2SoundSetFile,lr2SkinChoices(gLr2SoundSetFile));
}
// Sounds are reloaded only when the set's files changed: reloading stops the menu audio for a moment.
void applyLr2SoundSet() {
    if(currentLr2SoundSet()!=gSystemSoundFolders.set)reloadSystemSounds(true);
}

// The next paint or play start loads the newly chosen files.
void applyLr2SkinSettings() {
    gLr2CheckedFile={};
    gLr2RuntimeErrors={};
    if(gLr2SelectActive||gLr2SelectScene||gBeatorajaSelectSkin.active()) {
        gLr2SelectActive=false;
        dropLr2SkinSelect();
        dropLr2KeyConfig();
        resetLr2SelectControls();
        gLr2SelectScene.reset();
        gBeatorajaSelectSkin.clear();
        gCompositionPresenter.reset();
    }
    gLr2SelectRuntimeFile.clear();
    gLr2SelectSkinPending=false;
    gLr2SelectShownAt={};
    if(gLr2SelectFadeAt!=Lr2SelectClock::time_point{}){
        KillTimer(gWindow,ID_LR2_SELECT_FADE);
        gLr2SelectFadeAt={};
        gLr2SelectFadeIndex=-1;
        gLr2SelectFadeReplay.reset();
    }
    gLr2SelectAttempted=false;
    gLr2SelectGpuFailed=false;
    gLr2DecideScene.reset();
    resetBeatorajaDecide();
    syncBeatorajaSkinSlots();
    applyLr2SoundSet();
    if(gWindow)InvalidateRect(gWindow,nullptr,FALSE);
}
// CUSTOMOFFSET parts in LR2 order (x, y, w, h, r, a) and the slider range for each.
struct Lr2OffsetPart {const char* label;int range;};
constexpr std::array<Lr2OffsetPart,6> lr2OffsetParts{{{"X",640},{"Y",640},{"W",640},{"H",640},{"회전(R)",360},{"투명도(A)",255}}};
// Settings item "k<offset>.<part>": the part index, or a value past the end when malformed.
std::size_t lr2OffsetPart(const std::string& item) {
    const auto dot=item.find('.');
    if(dot==std::string::npos)return lr2OffsetParts.size();
    try{return static_cast<std::size_t>(std::stoul(item.substr(dot+1)));}catch(const std::exception&){return lr2OffsetParts.size();}
}

std::filesystem::path lr2ChoiceStore() {return gSettingsFile.parent_path()/L"lr2-skins.txt";}
// Header with the user's selections applied, plus the root its file patterns resolve against.
std::optional<soluthm::skin::lr2::Document> lr2SkinHeader(const std::filesystem::path& file) {
    soluthm::skin::lr2::Options options;
    options.headerOnly=true;
    options.choices=lr2SkinChoices(file);
    auto result=soluthm::skin::lr2::parse(file,options);
    if(!result)return std::nullopt;
    return std::move(*result.document);
}

// A beatoraja Lua skin has to be run to learn its name and screen, up to 0.15 s each, so what a file said is kept
// until its size or time changes. JSON files that are no skin are kept too. Holds only the files of the last scan.
struct SkinHeaderEntry {
    std::uintmax_t size{};
    std::filesystem::file_time_type time{};
    std::optional<soluthm::skin::beatoraja::SkinHeader> header;
};
using SkinHeaderCache=std::map<std::wstring,SkinHeaderEntry>;
constexpr const char* lr2SkinTag="[LR2] "; // the LR2 counterpart of beatoraja::formatTag
SkinHeaderCache gSkinHeaders; // owned by gSkinHeaderWarm while it runs
std::jthread gSkinHeaderWarm;

// Every skin under one root: LR2 skins by name, then beatoraja skins in folder order. One walk for both formats,
// with the limits of findSkins. Headers missing from `known` are read on several threads; `used` gets what was seen.
std::vector<soluthm::skin::lr2::SkinEntry> scanSkinRoot(const std::filesystem::path& root,const SkinHeaderCache& known,
    SkinHeaderCache& used,std::stop_token stop={},int priority=THREAD_PRIORITY_NORMAL) {
    using namespace soluthm::skin;
    const lr2::SkinSearchLimits limits;
    constexpr std::size_t beatorajaLimit=256;
    std::vector<lr2::SkinEntry> skins,found;
    if(root.empty())return skins;
    struct Candidate {std::filesystem::path file;SkinHeaderEntry entry;bool read{};};
    std::vector<Candidate> candidates;
    std::size_t entries=0;
    bms::walkDirectory(root,[&](const std::filesystem::directory_entry& found,int) {
        using bms::WalkStep;
        if(stop.stop_requested()||++entries>limits.entries)return WalkStep::Stop;
        const auto& path=found.path();
        const auto extension=path.extension();
        const bool lr2Skin=_wcsicmp(extension.c_str(),L".lr2skin")==0||_wcsicmp(extension.c_str(),L".lr2ss")==0;
        std::error_code status;
        if((!lr2Skin&&!beatorajaSkinFile(path))||!found.is_regular_file(status))return WalkStep::Enter;
        if(lr2Skin) {
            if(skins.size()>=limits.skins)return WalkStep::Enter;
            lr2::Options options;
            options.headerOnly=true;
            if(auto result=lr2::parse(path,options))skins.push_back({path,std::move(result.document->header)});
            return WalkStep::Enter;
        }
        Candidate candidate{path,{}};
        std::error_code sizeError,timeError;
        candidate.entry.size=found.file_size(sizeError);
        candidate.entry.time=found.last_write_time(timeError);
        if(const auto old=known.find(path.wstring());!sizeError&&!timeError&&old!=known.end()&&
                old->second.size==candidate.entry.size&&old->second.time==candidate.entry.time) {
            candidate.entry=old->second;
            candidate.read=true;
        }
        candidates.push_back(std::move(candidate));
        return WalkStep::Enter;
    },[](const std::filesystem::path&){},limits.depth);
    std::sort(skins.begin(),skins.end(),[](const auto& a,const auto& b) {
        return a.header.name!=b.header.name?a.header.name<b.header.name:a.file<b.file;
    });
    for(auto& skin:skins)skin.header.name=lr2SkinTag+skin.header.name;
    // Read in blocks, so a folder full of other JSON files stops soon after the last skin that is offered.
    constexpr std::size_t block=128;
    for(std::size_t first=0;first<candidates.size()&&found.size()<beatorajaLimit&&!stop.stop_requested();first+=block) {
        const auto last=std::min(first+block,candidates.size());
        std::vector<Candidate*> missing;
        for(auto i=first;i<last;++i)if(!candidates[i].read)missing.push_back(&candidates[i]);
        std::atomic<std::size_t> next{};
        const auto read=[&] {
            for(std::size_t i;!stop.stop_requested()&&(i=next++)<missing.size();) {
                missing[i]->entry.header=beatoraja::readHeader(missing[i]->file);
                missing[i]->read=true;
            }
        };
        {
            const auto count=std::min<std::size_t>(missing.size(),std::clamp(std::thread::hardware_concurrency(),1u,8u));
            std::vector<std::jthread> helpers;
            try {
                while(helpers.size()+1<count)helpers.emplace_back([&]{SetThreadPriority(GetCurrentThread(),priority);read();});
            } catch(const std::system_error&) {} // Fewer threads: this one reads the rest.
            read();
        }
        for(auto i=first;i<last&&found.size()<beatorajaLimit;++i) {
            auto& candidate=candidates[i];
            if(!candidate.read)continue;
            if(const auto& header=candidate.entry.header;header&&lr2::beatorajaScreenType(header->type)) {
                lr2::SkinEntry entry{candidate.file,{}};
                entry.header.type=header->type;
                entry.header.name=beatoraja::formatTag(*header)+header->name;
                entry.header.author=header->author;
                found.push_back(std::move(entry));
            }
            // A Lua skin can fail for want of a file it loads (a theme still being copied): try it again next time.
            if(candidate.entry.header||_wcsicmp(candidate.file.extension().c_str(),L".luaskin")!=0)
                used.insert_or_assign(candidate.file.wstring(),std::move(candidate.entry));
        }
    }
    skins.insert(skins.end(),std::make_move_iterator(found.begin()),std::make_move_iterator(found.end()));
    return skins;
}

// Reads the headers ahead of the skin page, below normal priority, so opening the page finds them ready.
void warmLr2SkinHeaders() {
    if(gSkinHeaderWarm.joinable()||!gSkinHeaders.empty()||gPlaying||gLoading)return;
    try {
        gSkinHeaderWarm=std::jthread([roots=std::array{gLr2SkinRoot,gLr2LegacySkinRoot}](std::stop_token stop) {
            SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            try {
                SkinHeaderCache used;
                for(const auto& root:roots)scanSkinRoot(root,{},used,stop,THREAD_PRIORITY_BELOW_NORMAL);
                gSkinHeaders=std::move(used);
            } catch(const std::exception&) {} // The page reads them itself.
        });
    } catch(const std::system_error&) {}
}
void finishLr2SkinWarm(bool cancel=false) {
    if(!gSkinHeaderWarm.joinable())return;
    if(cancel)gSkinHeaderWarm.request_stop();
    gSkinHeaderWarm.join();
}
// A Lua skin can take its name from another file, which the size and time of the skin file do not show:
// an asked-for rescan reads everything again.
void rescanLr2Skins() {
    finishLr2SkinWarm(true);
    gSkinHeaders.clear();
    gLr2SkinsScanned=false;
}

// Search the installation skin folder and retain discovery in the legacy Theme folder.
// Beatoraja skins in the same folders: play skins of every key mode, select, decide and result skins are offered in those LR2 slots.
void ensureLr2SkinsScanned() {
    if(gLr2SkinsScanned)return;
    finishLr2SkinWarm();
    gLr2SkinsScanned=true;
    // Both folders at once: with the headers known, walking them is what takes the time.
    SkinHeaderCache used,legacyUsed;
    std::vector<soluthm::skin::lr2::SkinEntry> legacy;
    const auto scanLegacy=[&]{legacy=scanSkinRoot(gLr2LegacySkinRoot,gSkinHeaders,legacyUsed);};
    std::future<void> other;
    try{other=std::async(std::launch::async,scanLegacy);}catch(const std::system_error&){}
    gLr2Skins=scanSkinRoot(gLr2SkinRoot,gSkinHeaders,used);
    if(other.valid())other.get();
    else scanLegacy();
    used.merge(legacyUsed);
    gSkinHeaders=std::move(used);
    // LR2 skins of both roots first, then the beatoraja ones.
    gLr2Skins.insert(gLr2Skins.end(),std::make_move_iterator(legacy.begin()),std::make_move_iterator(legacy.end()));
    std::stable_partition(gLr2Skins.begin(),gLr2Skins.end(),[](const auto& skin){return !beatorajaSkinFile(skin.file);});
    // Sound sets live in an LR2 installation's Sound folder; offer those of the one the sound folders point into.
    std::vector<std::filesystem::path> searched;
    for(const auto* folder:{&gSystemSoundFolders.sound,&gSystemSoundFolders.bgm})
        for(auto path=*folder;!path.empty()&&path!=path.root_path();path=path.parent_path()) {
            if(_wcsicmp(path.filename().c_str(),L"LR2files")!=0)continue;
            if(std::find(searched.begin(),searched.end(),path)!=searched.end())break;
            searched.push_back(path);
            for(auto& entry:soluthm::skin::lr2::findSkins(path/L"Sound"))
                if(entry.header.type==static_cast<int>(soluthm::skin::lr2::ScreenType::SoundSet)) {
                    entry.header.name=lr2SkinTag+entry.header.name;
                    gLr2Skins.push_back(std::move(entry));
                }
            break;
        }
}

// The skin shipped with the game (Assets/Skins/Lr2Default). Setup gives it the slots it covers.
bool bundledLr2Skin(const std::filesystem::path& file) {
    const auto bundled=(gLr2SkinRoot/L"Lr2Default").lexically_normal();
    const auto relative=file.lexically_normal().lexically_relative(bundled);
    return !relative.empty()&&*relative.begin()!=L"..";
}

std::map<int,std::filesystem::path> bundledBeatorajaSkins(const std::filesystem::path& folder) {
    std::map<int,std::filesystem::path> found;
    std::error_code error;
    std::filesystem::directory_iterator it(folder,error);
    for(;!error&&it!=std::filesystem::directory_iterator{};it.increment(error)) {
        const auto& path=it->path();
        if(!beatorajaSkinFile(path))continue;
        if(const auto header=soluthm::skin::beatoraja::readHeader(path))found.emplace(header->type,path);
    }
    return found;
}

// Meridian is the default wherever it has a screen. The previous bundled beatoraja skin covers the other modes.
std::map<int,std::filesystem::path> bundledBeatorajaSkins() {
    auto found=bundledBeatorajaSkins(gLr2SkinRoot/L"Meridian");
    found.merge(bundledBeatorajaSkins(gLr2SkinRoot/L"DefaultSkin"/L"beatoraja"));
    return found;
}

// Existing profiles that used the previous bundled defaults switch once. Explicitly chosen other skins,
// and later choices of the old bundled skin, remain valid.
void migrateMeridianDefaults() {
    if(gSettingsFile.empty()||gLr2CommandLine||
       GetPrivateProfileIntW(L"LR2Skin",L"MeridianDefaultsApplied",0,gSettingsFile.c_str()))return;
    const auto meridian=bundledBeatorajaSkins(gLr2SkinRoot/L"Meridian");
    if(meridian.empty())return;
    const auto previous=bundledBeatorajaSkins(gLr2SkinRoot/L"DefaultSkin"/L"beatoraja");
    auto defaults=meridian;
    defaults.insert(previous.begin(),previous.end());
    bool saved=true;
    for(const auto& slot:lr2ScreenSlots()) {
        const int type=static_cast<int>(slot.type);
        const auto next=defaults.find(type);
        if(next==defaults.end())continue;
        const auto old=previous.find(type);
        const bool oldDefault=meridian.contains(type)&&old!=previous.end()&&sameLr2SkinFile(*slot.file,old->second);
        // An absent key predates per-screen setup; a saved empty value explicitly requests the built-in renderer.
        wchar_t first[2]{};
        GetPrivateProfileStringW(L"LR2Skin",slot.iniKey,L"?",first,2,gSettingsFile.c_str());
        if(!oldDefault&&!(slot.file->empty()&&first[0]==L'?'))continue;
        *slot.file=next->second;
        writeLr2IniPath(slot.iniKey,*slot.file);
        saved&=sameLr2SkinFile(readLr2IniPath(slot.iniKey),*slot.file);
    }
    if(saved)WritePrivateProfileStringW(L"LR2Skin",L"MeridianDefaultsApplied",L"1",gSettingsFile.c_str());
}

bool finishLr2StartupSetup(bool assignSkins=true) {
    const auto skins=soluthm::skin::lr2::findSkins(gLr2SkinRoot);
    const auto own=bundledBeatorajaSkins();
    bool found=false;
    for(const auto& slot:lr2ScreenSlots()) {
        // The bundled beatoraja skin wins for every screen it covers, including skin select and course result.
        if(const auto bundled=own.find(static_cast<int>(slot.type));bundled!=own.end()) {
            found=true;
            if(assignSkins&&slot.file->empty()) {
                *slot.file=bundled->second;
                writeLr2IniPath(slot.iniKey,*slot.file);
            }
            continue;
        }
        // Only the game's own screens are set up unasked.
        if(static_cast<int>(slot.type)>static_cast<int>(soluthm::skin::lr2::ScreenType::Result))continue;
        const auto type=[&](const auto& candidate){return candidate.header.type==static_cast<int>(slot.type);};
        auto skin=std::find_if(skins.begin(),skins.end(),[&](const auto& candidate){
            return type(candidate)&&bundledLr2Skin(candidate.file);
        });
        if(skin==skins.end())skin=std::find_if(skins.begin(),skins.end(),type);
        if(skin==skins.end())continue;
        found=true;
        if(assignSkins&&slot.file->empty()) {
            *slot.file=skin->file;
            writeLr2IniPath(slot.iniKey,*slot.file);
        }
    }
    if(found&&assignSkins) {
        WritePrivateProfileStringW(L"LR2Skin",L"SetupPending",L"0",gSettingsFile.c_str());
        migrateMeridianDefaults();
    }
    return found;
}

bool needsLr2StartupSetup() {
    migrateMeridianDefaults();
    if(GetPrivateProfileIntW(L"LR2Skin",L"SetupPending",0,gSettingsFile.c_str()))
        return !finishLr2StartupSetup();
    const auto slots=lr2ScreenSlots();
    return std::none_of(slots.begin(),slots.end(),[](const auto& slot){return !slot.file->empty();})&&
        !finishLr2StartupSetup(false);
}

// Loads one assigned skin to see whether the game can draw it.
void checkLr2Slot(std::size_t index) {
    const auto slot=lr2ScreenSlots()[index];
    gLr2CheckedFile[index]=*slot.file;
    gLr2SlotError[index]=slot.file->empty()?std::wstring{}:lr2SkinLoadError(slot);
}
void showLr2SkinStatus(const std::wstring& status=L"") {
    const auto slots=lr2ScreenSlots();
    std::string failures;
    for(std::size_t index=0;index<slots.size();++index) {
        const auto label = settingsText(lr2Utf8(slots[index].label));
        if(!gLr2SlotError[index].empty()) failures+="  ["+label+" "+settingsText("사전 검사")+"] "+settingsFailureText(lr2Utf8(gLr2SlotError[index]));
        if(const auto& runtime=gLr2RuntimeErrors[static_cast<std::size_t>(slots[index].type)];!runtime.empty())
            failures+="  ["+label+" "+settingsText("실행 중")+"] "+settingsFailureText(lr2Utf8(runtime));
    }
    const auto count = std::to_string(gLr2Skins.size());
    const std::string state=!status.empty()?settingsText(lr2Utf8(status)):
        gLr2CommandLine?settingsText("명령줄 인자로 지정한 스킨을 사용 중입니다. 이번 실행에서는 여기서 바꿀 수 없습니다."):
        !gCompositionEnabled?settingsText("선택한 스킨은 GPU 렌더링이 켜져 있어야 표시됩니다."):
        !failures.empty()?settingsText("불러올 수 없는 스킨이 있습니다. 해당 화면은 Soluthm 스킨으로 표시됩니다.")+failures:
        gLr2Skins.empty()?settingsText("실행 파일 옆 Theme 폴더에 LR2나 beatoraja 스킨 폴더를 넣어 주세요."):
        effectiveSettingsLanguage()==SettingsLanguage::Korean?"스킨 "+count+"개를 찾았습니다.":
        effectiveSettingsLanguage()==SettingsLanguage::Japanese?count+"件のスキンが見つかりました。":
        count+(gLr2Skins.size()==1?" skin found.":" skins found.");
    gRmlSettingsPage.setText("lr2-status",state);
}
// The checks load every assigned skin, half a second in all, so they follow the page: one skin a tick, after paint and input.
constexpr UINT_PTR ID_LR2_SKIN_CHECK=0xB58E;
void CALLBACK checkNextLr2Slot(HWND window,UINT,UINT_PTR id,DWORD) {
    if(gSettingsCategory==5&&gRmlSettingsPage.window()) {
        const auto slots=lr2ScreenSlots();
        for(std::size_t index=0;index<slots.size();++index) {
            if(slots[index].file->empty()||sameLr2SkinFile(gLr2CheckedFile[index],*slots[index].file))continue;
            checkLr2Slot(index);
            if(!gLr2SlotError[index].empty())showLr2SkinStatus();
            return;
        }
    }
    KillTimer(window,id);
}

void syncLr2SkinSettings(const std::wstring& status=L"") {
    if(!gRmlSettingsPage.window())return;
    // The folder scan is for the skin page only; opening that page calls this again.
    if(gSettingsCategory!=5)return;
    using Options=std::vector<std::pair<std::string,std::string>>;
    ensureLr2SkinsScanned();
    const bool allowed=!gLr2CommandLine&&!gPlaying&&!gShowingResult&&!gLoading;
    gRmlSettingsPage.setText("lr2-root",lr2Utf8(gLr2SkinRoot.lexically_normal().make_preferred().wstring()+L"\n"+gLr2LegacySkinRoot.lexically_normal().make_preferred().wstring()));
    for(const char* id:{"lr2-clear","lr2-rescan"})gRmlSettingsPage.setEnabled(id,allowed);
    const auto root=gLr2SkinRoot.lexically_normal();
    const auto slots=lr2ScreenSlots();
    Options assigned;
    bool unchecked=false;
    for(std::size_t index=0;index<slots.size();++index) {
        const auto& slot=slots[index];
        Options options{{"none",settingsText(slot.type==soluthm::skin::lr2::ScreenType::SoundSet?"기본 소리":"Soluthm 내장 스킨")}};
        std::string selected="none";
        for(std::size_t i=0;i<gLr2Skins.size();++i) {
            const auto& skin=gLr2Skins[i];
            if(skin.header.type!=static_cast<int>(slot.type))continue;
            const auto relative=skin.file.lexically_normal().lexically_relative(root);
            options.emplace_back(std::to_string(i),skin.header.name+" · "+lr2Utf8((relative.empty()?skin.file:relative).wstring()));
            if(sameLr2SkinFile(skin.file,*slot.file))selected=std::to_string(i);
        }
        if(!slot.file->empty()&&selected=="none") {
            options.emplace_back("current",lr2Utf8(slot.file->filename().wstring())+" "+settingsText("(목록 밖)"));
            selected="current";
        }
        gRmlSettingsPage.setOptions(slot.element,options);
        gRmlSettingsPage.setValue(slot.element,selected);
        gRmlSettingsPage.setEnabled(slot.element,allowed);
        if(!slot.file->empty())assigned.emplace_back(std::to_string(index),settingsText(lr2Utf8(slot.label)));
        if(slot.file->empty())gLr2SlotError[index].clear();
        else if(!sameLr2SkinFile(gLr2CheckedFile[index],*slot.file)) {
            gLr2SlotError[index].clear();
            unchecked=true;
        }
    }
    // List assigned screens in page order (5/7/9/10/14/24 keys ascending, then BATTLE); option values stay slot indices.
    constexpr std::array<int,lr2ScreenSlotCount> slotDisplayRank{0,1,5,3,9,8,7,13,16,14,17,18,12,11,10,2,4,6};
    std::stable_sort(assigned.begin(),assigned.end(),[&](const auto& a,const auto& b){
        const auto rank=[&](const std::string& value){return slotDisplayRank[static_cast<std::size_t>(std::stoi(value))];};
        return rank(a.first)<rank(b.first);
    });
    // Options of one assigned skin at a time: screen, then item, then its value.
    Options items,values;
    std::string value="none";
    bool offsetShown=false;int offsetRange=640,offsetValue=0;
    if(assigned.empty())assigned.emplace_back("none",settingsText("(지정된 스킨 없음)"));
    else {
        if(std::none_of(assigned.begin(),assigned.end(),[](const auto& entry){return entry.first==std::to_string(gLr2CustomScreen);}))
            gLr2CustomScreen=std::stoi(assigned.front().first);
        const auto& file=*slots[static_cast<std::size_t>(gLr2CustomScreen)].file;
        if(beatorajaSkinFile(file)) {
            // A beatoraja skin's property, filepath and offset entries, as the launcher's skin tab shows them.
            if(const auto bea=soluthm::skin::beatoraja::readCustomization(file)) {
                for(std::size_t i=0;i<bea->options.size();++i)
                    if(!bea->options[i].items.empty())items.emplace_back("o"+std::to_string(i),settingsText("옵션")+" · "+lr2Utf8(bea->options[i].name));
                for(std::size_t i=0;i<bea->files.size();++i)
                    if(!bea->files[i].choices.empty())items.emplace_back("f"+std::to_string(i),settingsText("파일")+" · "+lr2Utf8(bea->files[i].name));
                for(std::size_t i=0;i<bea->offsets.size();++i)
                    for(std::size_t part=0;part<lr2OffsetParts.size();++part)
                        if(bea->offsets[i].axes[part])
                            items.emplace_back("k"+std::to_string(i)+"."+std::to_string(part),settingsText("오프셋")+" · "+lr2Utf8(bea->offsets[i].name)+" · "+settingsText(lr2OffsetParts[part].label));
                if(std::none_of(items.begin(),items.end(),[](const auto& entry){return entry.first==gLr2CustomItem;}))
                    gLr2CustomItem=items.empty()?std::string{}:items.front().first;
                if(!gLr2CustomItem.empty()) {
                    const auto index=static_cast<std::size_t>(std::stoul(gLr2CustomItem.substr(1)));
                    if(gLr2CustomItem.front()=='k') {
                        const auto part=lr2OffsetPart(gLr2CustomItem);
                        if(index<bea->offsets.size()&&part<lr2OffsetParts.size()) {
                            offsetShown=true;
                            offsetValue=bea->offsets[index].values[part];
                            offsetRange=std::max(lr2OffsetParts[part].range,std::abs(offsetValue));
                        }
                    } else if(gLr2CustomItem.front()=='o'&&index<bea->options.size()) {
                        const auto& option=bea->options[index];
                        for(std::size_t i=0;i<option.items.size();++i)values.emplace_back(std::to_string(i),lr2Utf8(option.items[i]));
                        value=std::to_string(std::min(option.selected,option.items.size()-1));
                    } else if(gLr2CustomItem.front()=='f'&&index<bea->files.size()) {
                        const auto& entry=bea->files[index];
                        for(std::size_t i=0;i<entry.choices.size();++i)
                            values.emplace_back(std::to_string(i),lr2Utf8(std::filesystem::path(entry.choices[i]).stem().wstring()));
                        value=std::to_string(std::min(entry.selected,entry.choices.size()-1));
                    }
                }
            }
        } else if(const auto document=lr2SkinHeader(file)) {
            const auto& header=document->header;
            for(std::size_t i=0;i<header.options.size();++i)
                if(!header.options[i].choices.empty())items.emplace_back("o"+std::to_string(i),settingsText("옵션")+" · "+header.options[i].name);
            for(std::size_t i=0;i<header.files.size();++i)items.emplace_back("f"+std::to_string(i),settingsText("파일")+" · "+header.files[i].name);
            for(std::size_t i=0;i<header.offsets.size();++i)
                for(std::size_t part=0;part<lr2OffsetParts.size();++part)
                    if(header.offsets[i].enabled[part])
                        items.emplace_back("k"+std::to_string(i)+"."+std::to_string(part),settingsText("오프셋")+" · "+header.offsets[i].name+" · "+settingsText(lr2OffsetParts[part].label));
            if(std::none_of(items.begin(),items.end(),[](const auto& entry){return entry.first==gLr2CustomItem;}))
                gLr2CustomItem=items.empty()?std::string{}:items.front().first;
            if(!gLr2CustomItem.empty()) {
                const auto index=static_cast<std::size_t>(std::stoul(gLr2CustomItem.substr(1)));
                if(gLr2CustomItem.front()=='k') {
                    // An offset part is edited with the slider below; the value list stays empty.
                    const auto part=lr2OffsetPart(gLr2CustomItem);
                    if(index<header.offsets.size()&&part<lr2OffsetParts.size()) {
                        offsetShown=true;
                        offsetRange=lr2OffsetParts[part].range;
                        offsetValue=header.offsets[index].values[part];
                    }
                } else if(gLr2CustomItem.front()=='o') {
                    const auto& option=header.options[index];
                    for(std::size_t i=0;i<option.choices.size();++i)values.emplace_back(std::to_string(i),option.choices[i]);
                    value=std::to_string(option.selected);
                } else {
                    const auto& entry=header.files[index];
                    const auto stems=soluthm::skin::lr2::listWildcardChoices(document->root,file,entry.pattern);
                    for(std::size_t i=0;i<stems.size();++i) {
                        values.emplace_back(std::to_string(i),stems[i]);
                        // The selection wins over the default; with neither present the first file is what loads.
                        if(stems[i]==entry.selected||(value=="none"&&stems[i]==entry.defaultName))value=std::to_string(i);
                    }
                    if(value=="none"&&!stems.empty())value="0";
                }
            }
        }
    }
    if(items.empty())items.emplace_back("none",settingsText("(바꿀 항목 없음)"));
    if(values.empty())values.emplace_back("none",settingsText("(선택지 없음)"));
    gRmlSettingsPage.setOptions("lr2-custom-screen",assigned);
    gRmlSettingsPage.setValue("lr2-custom-screen",assigned.front().first=="none"?"none":std::to_string(gLr2CustomScreen));
    gRmlSettingsPage.setOptions("lr2-custom-item",items);
    gRmlSettingsPage.setValue("lr2-custom-item",items.front().first=="none"?"none":gLr2CustomItem);
    gRmlSettingsPage.setOptions("lr2-custom-value",values);
    gRmlSettingsPage.setValue("lr2-custom-value",value);
    gRmlSettingsPage.setEnabled("lr2-custom-value",allowed&&value!="none");
    gRmlSettingsPage.setVisible("lr2-custom-offset-row",offsetShown);
    if(offsetShown) {
        gRmlSettingsPage.setRange("lr2-custom-offset",-offsetRange,offsetRange);
        gRmlSettingsPage.setValue("lr2-custom-offset",std::to_string(offsetValue));
        gRmlSettingsPage.setText("lr2-custom-offset-value",std::to_string(offsetValue));
        gRmlSettingsPage.setEnabled("lr2-custom-offset",allowed);
    }
    gRmlSettingsPage.setOptions("lr2-score-graph",{{"1",settingsText("표시 (옵션 39)")},{"0",settingsText("숨김 (옵션 38)")}});
    gRmlSettingsPage.setValue("lr2-score-graph",lr2ScoreGraph()?"1":"0");
    showLr2SkinStatus(status);
    if(unchecked)SetTimer(gSettingsWindow,ID_LR2_SKIN_CHECK,USER_TIMER_MINIMUM,checkNextLr2Slot);
}

// Returns true when the element belongs to this section, handled or not.
bool handleLr2SkinSetting(const std::string& id,const std::string& value) {
    if(!id.starts_with("lr2-"))return false;
    if(id=="lr2-custom-screen") {
        try{gLr2CustomScreen=std::clamp(std::stoi(value),0,static_cast<int>(lr2ScreenSlotCount)-1);}catch(const std::exception&){}
        gLr2CustomItem.clear();
        syncLr2SkinSettings();
        return true;
    }
    if(id=="lr2-custom-item"){gLr2CustomItem=value=="none"?std::string{}:value;syncLr2SkinSettings();return true;}
    // A user setting rather than a skin file, so it may change during play too (read when the next play loads).
    if(id=="lr2-score-graph"){lr2ScoreGraph(value=="1");syncLr2SkinSettings();return true;}
    if(gLr2CommandLine){syncLr2SkinSettings();return true;}
    if(gPlaying||gShowingResult||gLoading){syncLr2SkinSettings(L"곡 선택 화면에서 변경하세요.");return true;}
    if(id=="lr2-rescan"){rescanLr2Skins();syncLr2SkinSettings();return true;}
    const auto slots=lr2ScreenSlots();
    if(id=="lr2-clear") {
        const auto bundled=bundledBeatorajaSkins();
        for(const auto& slot:slots) {
            if(const auto found=bundled.find(static_cast<int>(slot.type));found!=bundled.end())
                *slot.file=found->second;
            else slot.file->clear();
        }
        migrateMeridianDefaults();
        saveLr2SkinSettings();
        applyLr2SkinSettings();
        syncLr2SkinSettings(L"모든 화면에 기본 스킨을 사용합니다.");
        return true;
    }
    for(const auto& slot:slots) {
        if(id!=slot.element)continue;
        if(value=="none")slot.file->clear();
        else if(value!="current") {
            std::size_t index=gLr2Skins.size();
            try{index=std::stoul(value);}catch(const std::exception&){}
            if(index>=gLr2Skins.size()||gLr2Skins[index].header.type!=static_cast<int>(slot.type)){syncLr2SkinSettings(L"지원하지 않는 설정 값입니다.");return true;}
            *slot.file=gLr2Skins[index].file;
        }
        if(value!="current")writeLr2IniPath(slot.iniKey,*slot.file);
        applyLr2SkinSettings();
        checkLr2Slot(static_cast<std::size_t>(&slot-slots.data())); // the skin just chosen answers at once
        syncLr2SkinSettings();
        return true;
    }
    // beatoraja skins keep their choices in their own customization store.
    if((id=="lr2-custom-offset"||id=="lr2-custom-value")&&value!="none"&&!gLr2CustomItem.empty()&&gLr2CustomScreen>=0&&
            gLr2CustomScreen<static_cast<int>(lr2ScreenSlotCount)&&beatorajaSkinFile(*slots[static_cast<std::size_t>(gLr2CustomScreen)].file)) {
        const auto& file=*slots[static_cast<std::size_t>(gLr2CustomScreen)].file;
        bool saved=false;
        try {
            auto bea=soluthm::skin::beatoraja::readCustomization(file);
            const auto index=static_cast<std::size_t>(std::stoul(gLr2CustomItem.substr(1)));
            const int number=std::stoi(value);
            bool changed=false;
            if(bea&&id=="lr2-custom-offset"&&gLr2CustomItem.front()=='k') {
                const auto part=lr2OffsetPart(gLr2CustomItem);
                if(index<bea->offsets.size()&&part<lr2OffsetParts.size()&&bea->offsets[index].axes[part]){bea->offsets[index].values[part]=std::clamp(number,-9999,9999);changed=true;}
            } else if(bea&&id=="lr2-custom-value"&&gLr2CustomItem.front()=='o'&&index<bea->options.size()&&number>=0&&std::size_t(number)<bea->options[index].items.size()) {
                bea->options[index].selected=std::size_t(number);changed=true;
            } else if(bea&&id=="lr2-custom-value"&&gLr2CustomItem.front()=='f'&&index<bea->files.size()&&number>=0&&std::size_t(number)<bea->files[index].choices.size()) {
                bea->files[index].selected=std::size_t(number);changed=true;
            }
            saved=changed&&soluthm::skin::beatoraja::saveCustomization(file,*bea);
        } catch(const std::exception&) {
        }
        if(saved)applyLr2SkinSettings();
        syncLr2SkinSettings(saved?L"":L"스킨 옵션을 저장하지 못했습니다.");
        return true;
    }
    if(id=="lr2-custom-offset"&&gLr2CustomItem.starts_with("k")&&gLr2CustomScreen>=0&&gLr2CustomScreen<static_cast<int>(lr2ScreenSlotCount)) {
        const auto& file=*slots[static_cast<std::size_t>(gLr2CustomScreen)].file;
        const auto document=file.empty()?std::nullopt:lr2SkinHeader(file);
        bool saved=false;
        try {
            const auto item=static_cast<std::size_t>(std::stoul(gLr2CustomItem.substr(1)));
            const auto part=lr2OffsetPart(gLr2CustomItem);
            if(document&&item<document->header.offsets.size()&&part<lr2OffsetParts.size()) {
                const auto& offset=document->header.offsets[item];
                const int range=lr2OffsetParts[part].range;
                auto choices=lr2SkinChoices(file);
                auto& values=choices.offsets.try_emplace(offset.name,offset.values).first->second;
                values[part]=std::clamp(std::stoi(value),-range,range);
                saved=soluthm::skin::lr2::saveSkinChoices(lr2ChoiceStore(),file,choices);
            }
        } catch(const std::exception&) {
        }
        if(saved)applyLr2SkinSettings();
        syncLr2SkinSettings(saved?L"":L"스킨 오프셋을 저장하지 못했습니다.");
        return true;
    }
    if(id=="lr2-custom-value"&&value!="none"&&!gLr2CustomItem.empty()&&gLr2CustomScreen>=0&&gLr2CustomScreen<static_cast<int>(lr2ScreenSlotCount)) {
        const auto& file=*slots[static_cast<std::size_t>(gLr2CustomScreen)].file;
        const auto document=file.empty()?std::nullopt:lr2SkinHeader(file);
        bool saved=false;
        try {
            const auto item=static_cast<std::size_t>(std::stoul(gLr2CustomItem.substr(1))),choice=static_cast<std::size_t>(std::stoul(value));
            auto choices=lr2SkinChoices(file);
            if(document&&gLr2CustomItem.front()=='o'&&item<document->header.options.size()&&choice<document->header.options[item].choices.size()) {
                choices.options[document->header.options[item].name]=document->header.options[item].choices[choice];
                saved=soluthm::skin::lr2::saveSkinChoices(lr2ChoiceStore(),file,choices);
            } else if(document&&gLr2CustomItem.front()=='f'&&item<document->header.files.size()) {
                const auto stems=soluthm::skin::lr2::listWildcardChoices(document->root,file,document->header.files[item].pattern);
                if(choice<stems.size()) {
                    choices.files[document->header.files[item].name]=stems[choice];
                    saved=soluthm::skin::lr2::saveSkinChoices(lr2ChoiceStore(),file,choices);
                }
            }
        } catch(const std::exception&) {
        }
        if(saved)applyLr2SkinSettings();
        syncLr2SkinSettings(saved?L"":L"스킨 옵션을 저장하지 못했습니다.");
    }
    return true;
}
#else
void loadLr2SkinSettings() {}
void syncLr2SkinSettings(const std::wstring& = L"") {}
bool handleLr2SkinSetting(const std::string&,const std::string&) {return false;}
#endif
