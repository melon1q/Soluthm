// The virtual SETTINGS folder of the song list: ROOT > SETTINGS > category > setting rows. Selection,
// slider and check settings change in the list (left / right); the rest open the settings window page.
// Rows follow the order of Assets/UI/settings.rml. Included after the settings window.

enum class SettingRowKind { Select, Range, Check, Open };
// category: the settings window page (see customRandomSettingsCategory in Main.cpp).
struct SettingRow { int category; const wchar_t* name; SettingRowKind kind; int command=0, low=0, high=0, step=1; const wchar_t* unit=L""; const wchar_t* note=L""; }; // note: what the search says of an Open row
struct SettingCategory { int page; const wchar_t* name; };
constexpr std::array<SettingCategory,10> settingCategories{{{generalSettingsCategory,L"GENERAL"},{0,L"GAMEPLAY"},{6,L"INPUT"},{2,L"AUDIO"},
    {1,L"DISPLAY"},{graphicsSettingsCategory,L"GRAPHICS"},{5,L"SKIN"},{7,L"IR"},{3,L"SONG LIBRARY"},{advancedSettingsCategory,L"ADVANCED"}}};

const std::vector<SettingRow>& settingRows() {
    using K=SettingRowKind;
    static const std::vector<SettingRow> rows{
        {generalSettingsCategory,L"Top Menu Bar",K::Select,ID_TOP_MENU_BAR},
        {generalSettingsCategory,L"Resource Monitor",K::Check,ID_RESOURCE_USAGE},
        {generalSettingsCategory,L"Language, Theme & Updates...",K::Open},
        {0,L"Note Speed",K::Select,ID_SPEED},
        {0,L"HI-SPEED FIX",K::Select,ID_HI_SPEED_FIX},
        {0,L"Green Number (0 = CLASSIC)",K::Range,ID_GREEN_NUMBER,0,2000,10},
        {0,L"Lane Option (1P)",K::Select,ID_LANE_OPTION},
        {0,L"Auto Scratch (1P)",K::Select,ID_AUTO_SCRATCH},
        {0,L"Auto Scratch (2P, 10K/14K)",K::Select,ID_AUTO_SCRATCH_2P},
        {0,L"BPM Guide",K::Select,ID_BPM_GUIDE},
        {0,L"Show Hidden Notes",K::Select,ID_HIDDEN_NOTE},
        {0,L"Mark Processed Notes",K::Select,ID_PROCESSED_NOTE},
        {0,L"Lane Option (2P, 10K/14K)",K::Select,ID_LANE_OPTION_2P},
        {0,L"DP Option (FLIP / BATTLE)",K::Select,ID_DP_OPTION},
        {0,L"Adaptive Random: Mode",K::Select,ID_ADAPTIVE_MODE},
        {0,L"Adaptive Random: Strength",K::Range,ID_ADAPTIVE_STRENGTH,0,100,10,L"%"},
        {0,L"Adaptive Random: Jacks",K::Check,ID_ADAPTIVE_FACTOR},
        {0,L"Adaptive Random: Trills",K::Check,ID_ADAPTIVE_FACTOR+1},
        {0,L"Adaptive Random: Stairs",K::Check,ID_ADAPTIVE_FACTOR+2},
        {0,L"Adaptive Random: Chords",K::Check,ID_ADAPTIVE_FACTOR+3},
        {0,L"Adaptive Random: One Hand",K::Check,ID_ADAPTIVE_FACTOR+4},
        {0,L"Adaptive Random: Weak Lanes",K::Check,ID_ADAPTIVE_FACTOR+5},
        {0,L"Adaptive Random: Scratch + Keys",K::Check,ID_ADAPTIVE_FACTOR+6},
        {0,L"NO MINE",K::Check,ID_NO_MINE},
        {0,L"LEGACY NOTE",K::Check,ID_LEGACY_NOTE},
        {0,L"7KEY Trainer...",K::Open,0,0,0,1,L"",L"플레이 · 7KEY 트레이너의 고정 배치를 정하거나 마지막·리플레이 배치를 불러옵니다."},
        {0,L"Gauge Mode",K::Select,ID_GROOVE_GAUGE},
        {0,L"Gauge Auto Shift",K::Select,ID_GAUGE_AUTO_SHIFT},
        {0,L"Bottom Shiftable Gauge",K::Select,ID_GAUGE_SHIFT_BOTTOM},
        {0,L"Accuracy Limit",K::Select,ID_ACCURACY_LIMIT},
        {0,L"FAST / SLOW Display",K::Select,ID_TIMING_HINT},
        {0,L"Judge Line Position",K::Range,ID_JUDGE_POSITION,-4096,4096,1,L" px"},
        {0,L"Lane Cover",K::Range,ID_LANE_COVER,0,100,5,L"%"},
        {0,L"HIDDEN",K::Range,ID_LANE_HIDDEN,0,100,5,L"%"},
        {0,L"Song Intro",K::Select,ID_INTRO_ENABLE},
        {0,L"3 Second Start Wait",K::Select,ID_START_WAIT},
        {0,L"Ready BPM Beeps",K::Select,ID_READY_BPM_BEEP},
        {0,L"Record Screenshot",K::Select,ID_RECORD_SCREENSHOT},
        {0,L"Play Screen Preview...",K::Open},
        {0,L"Note Display Timing",K::Range,ID_NOTE_DISPLAY_OFFSET,-200,200,1,L" ms"},
        {0,L"Judge Timing",K::Range,ID_JUDGE_TIMING_OFFSET,-100,100,1,L" ms"},
        {0,L"Auto Judge Adjust",K::Select,ID_AUTO_JUDGE_MODE},
        {0,L"Per-Lane Auto Judge",K::Select,ID_LANE_AUTO_JUDGE},
        {6,L"Key Bindings...",K::Open},
        {6,L"Controller Polling Rate",K::Select,ID_CONTROLLER_POLL_RATE},
        {2,L"Master Volume",K::Range,ID_VOLUME_BASE,0,100,5,L"%"},
        {2,L"Music Volume",K::Range,ID_VOLUME_BASE+1,0,100,5,L"%"},
        {2,L"Key Sound Volume",K::Range,ID_VOLUME_BASE+2,0,100,5,L"%"},
        {2,L"Effect Volume",K::Range,ID_VOLUME_BASE+3,0,100,5,L"%"},
        {2,L"Normalize Play Volume",K::Check,ID_NORMALIZE_PLAY},
        {2,L"Select BGM Volume",K::Range,ID_SELECT_BGM_VOLUME,0,100,5,L"%"},
        {2,L"Song Preview",K::Check,ID_SONG_PREVIEW},
        {2,L"Preview Volume",K::Range,ID_PREVIEW_VOLUME,0,100,5,L"%"},
        {2,L"Normalize Preview Volume",K::Check,ID_NORMALIZE_PREVIEW},
        {2,L"Equalizer",K::Check,ID_EQUALIZER},
        {2,L"Effector (FX)",K::Check,ID_EFFECTOR},
        {2,L"Pitch",K::Check,ID_PITCH},
        {2,L"Sound & BGM Folders...",K::Open},
        {2,L"Audio Latency",K::Range,ID_AUDIO_LATENCY,-200,200,1,L" ms"},
        {2,L"Audio Output",K::Select,ID_AUDIO_OUTPUT_MODE},
        {2,L"Output Buffer",K::Select,ID_SOUND_BUFFER},
        {1,L"Screen Mode",K::Select,ID_SCREEN_MODE},
        {1,L"Resolution",K::Select,ID_RESOLUTION},
        {1,L"Frame Target",K::Select,ID_FPS},
        {1,L"Select Screen FPS",K::Select,ID_SELECT_FPS},
        {1,L"Select Screen Power Saving",K::Select,ID_SELECT_POWER_SAVING},
        {1,L"Power Saving Delay",K::Select,ID_SELECT_POWER_DELAY},
        {1,L"Power Saving FPS",K::Select,ID_SELECT_POWER_FPS},
        {1,L"Custom FPS (1-1500)",K::Range,ID_FPS,1,1500,10,L" FPS"},
        {graphicsSettingsCategory,L"BGA Autoplay Only",K::Select,ID_BGA_AUTO_ONLY},
        {graphicsSettingsCategory,L"BGA Output Mode",K::Select,ID_BGA_OUTPUT_MODE},
        {graphicsSettingsCategory,L"Keep Key Viewer Counts",K::Check,ID_BGA_KEY_COUNT_RETAIN},
        {graphicsSettingsCategory,L"Universal BGA File...",K::Open},
        {graphicsSettingsCategory,L"BGA Video Resolution Scale",K::Select,ID_BGA_VIDEO_RESOLUTION},
        {graphicsSettingsCategory,L"BGA Sharpening Strength",K::Select,ID_BGA_SHARPENING},
        {graphicsSettingsCategory,L"BGA Video FPS Limit",K::Select,ID_BGA_VIDEO_FPS},
        {graphicsSettingsCategory,L"BGA Brightness",K::Range,ID_BGA_DARKNESS,0,100,10,L"%"},
        {graphicsSettingsCategory,L"LR2 Skin Aspect",K::Select,ID_LR2_ASPECT},
        {graphicsSettingsCategory,L"LR2 SD/HD Upscale Filter",K::Select,ID_LR2_UPSCALE},
        {graphicsSettingsCategory,L"Low Latency",K::Select,ID_LOW_LATENCY},
        {graphicsSettingsCategory,L"Use GPU",K::Check,ID_COMPOSITION},
        {graphicsSettingsCategory,L"Note Subpixel",K::Check,ID_NOTE_SUBPIXEL},
        {graphicsSettingsCategory,L"Note Antialiasing",K::Check,ID_NOTE_ANTIALIAS},
        {5,L"LR2 Skin Selection & Options...",K::Open},
        {7,L"Player & Internet Ranking...",K::Open},
        {7,L"Score Target (IR / Profile)...",K::Open,0,0,0,1,L"",L"IR · 라이벌 · 점수를 비교할 타깃을 정합니다. #1, next, best, @별칭, profile:id"},
        {3,L"Song Library...",K::Open},
        {3,L"Library Filters...",K::Open,0,0,0,1,L"",L"곡 관리 · 라이브러리 필터 · 검색 조건으로 목록을 거르거나 가상 폴더로 저장합니다."},
        {3,L"Difficulty Tables...",K::Open},
        {advancedSettingsCategory,L"GPU Usage Limit",K::Range,ID_GPU_LIMIT,10,100,5,L"%"},
        {advancedSettingsCategory,L"DirectComposition",K::Check,ID_DIRECT_COMPOSITION},
        {advancedSettingsCategory,L"CPU Performance Mode",K::Check,ID_CPU_PERFORMANCE},
        {advancedSettingsCategory,L"CPU Usage Limit",K::Range,ID_CPU_LIMIT,10,100,5,L"%"},
        {advancedSettingsCategory,L"Memory Usage Limit",K::Range,ID_MEMORY_LIMIT,10,100,5,L"%"},
    };
    return rows;
}

// The same conditions under which the settings window disables a control.
bool settingRowEnabled(int command) {
    if(command==ID_BGA_OUTPUT_MODE)return playToolsAvailable();
    if(command==ID_GPU_LIMIT||command==ID_DIRECT_COMPOSITION)return gCompositionEnabled;
    if(command>=ID_GREEN_NUMBER&&command<=ID_LEGACY_NOTE)return playToolsAvailable();
    if(command==ID_LOW_LATENCY)return gReflexRequested||(gCompositionEnabled&&latency::cachedReflexCapability().supported&&
        gCompositionPresenter.lowLatency().status(latency::Mode::Reflex)!=latency::Status::SessionDisabled);
    return true;
}

std::vector<std::pair<int,std::wstring>> settingRowOptions(const SettingRow& row) {
    if(row.kind==SettingRowKind::Check)return{{0,L"Off"},{1,L"On"}};
    // English labels for the lists the settings window words in Korean.
    const auto list=[](std::initializer_list<const wchar_t*> labels){
        std::vector<std::pair<int,std::wstring>> out;for(const auto* label:labels)out.emplace_back(int(out.size()),label);return out;};
    switch(row.command) {
    case ID_BGA_OUTPUT_MODE: return list({L"Default (BGA)",L"Universal BGA",L"Key Viewer",L"Webcam"});
    case ID_AUTO_JUDGE_MODE: return list({L"Off",L"Suggest After Song",L"Realtime"});
    case ID_HI_SPEED_FIX: return list({L"Off",L"Start BPM",L"Max BPM",L"Main BPM",L"Min BPM",L"Constant"});
    case ID_TIMING_HINT: return list({L"Below PGREAT",L"Below GREAT",L"Below GOOD",L"None"});
    case ID_ACCURACY_LIMIT: return list({L"None",L"Below PGREAT",L"Below GREAT",L"Below GOOD",L"Below BAD"});
    case ID_SCREEN_MODE: return list({L"Windowed",L"Borderless",L"Fullscreen"});
    case ID_LR2_ASPECT: return list({L"Keep Aspect",L"Stretch"});
    case ID_LR2_UPSCALE: return list({L"Original",L"Bicubic",L"Nearest Neighbor",L"Hybrid (SD, Experimental)"});
    case ID_LOW_LATENCY: return list({L"Off",L"NVIDIA Reflex"});
    case ID_AUDIO_OUTPUT_MODE: {
        std::vector<std::pair<int,std::wstring>> out;
        for(const auto& choice:outputChoices())out.emplace_back(int(out.size()),choice.label);
        return out;
    }
    case ID_RESOLUTION: {
        std::vector<std::pair<int,std::wstring>> out{{0,L"Auto"}};
        for(const auto& size:gResolutionOptions)out.emplace_back(int(out.size()),std::to_wstring(size.width)+L" × "+std::to_wstring(size.height));
        return out;
    }
    case ID_FPS: {
        std::vector<std::pair<int,std::wstring>> out;
        for(size_t i=0;i<frameRateValues.size();++i) {
            const int fps=frameRateValues[i];
            if(fps==-2)continue; // the "custom" placeholder is not a value
            out.emplace_back(fps,fps==0?std::wstring(L"Unlimited (max 1500 FPS)"):fps==uncappedFps?std::wstring(L"Uncapped (Test)"):std::wstring(frameRateLabels[i]));
        }
        if(gTargetFps>0&&std::find(frameRateValues.begin(),frameRateValues.end(),gTargetFps)==frameRateValues.end())
            out.emplace_back(gTargetFps,L"Custom: "+std::to_wstring(gTargetFps)+L" FPS");
        return out;
    }
    }
    std::vector<std::pair<int,std::wstring>> options;
    for(const auto& [value,label]:rmlSettingsOptions(row.command)) {
        const int length=MultiByteToWideChar(CP_UTF8,0,label.data(),int(label.size()),nullptr,0);
        std::wstring wide(static_cast<size_t>(length),L'\0');
        MultiByteToWideChar(CP_UTF8,0,label.data(),int(label.size()),wide.data(),length);
        options.emplace_back(std::stoi(value),std::move(wide));
    }
    return options;
}

std::wstring settingRowText(const SettingRow& row) {
    if(row.kind==SettingRowKind::Open)return row.name;
    const int value=readSettingValue(row.command);
    std::wstring shown=std::to_wstring(value)+row.unit;
    if(row.kind!=SettingRowKind::Range) {
        shown=L"Custom";
        for(const auto& option:settingRowOptions(row))if(option.first==value)shown=option.second;
    }
    return std::wstring(row.name)+L" : "+shown+(settingRowEnabled(row.command)?L"":L" (Unavailable)");
}

// Rewrites the visible values; also after the settings window or a skin button changed one.
void refreshSettingFolderRows() {
    if(gSettingsFolder<1||!gList)return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    invalidateSkinSelectBars();
#endif
    for(int row=0;row<ListView_GetItemCount(gList);++row) {
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item))continue;
        const int index=bms::ui::settingsItemRowBase-int(item.lParam);
        if(index<0||index>=int(settingRows().size()))continue;
        auto text=settingRowText(settingRows()[static_cast<size_t>(index)]);
        ListView_SetItemText(gList,row,1,text.data());
    }
    InvalidateRect(gList,nullptr,FALSE);
    InvalidateRect(gWindow,nullptr,FALSE);
}

// Steps the selected setting row. False when the selection is not a value row (so the key keeps its use).
bool changeSelectedSetting(int delta) {
    if(gSettingsFolder<1||gPlaying||gShowingResult)return false;
    const int selected=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=selected;
    if(selected<0||!ListView_GetItem(gList,&item))return false;
    const int index=bms::ui::settingsItemRowBase-int(item.lParam);
    if(index<0||index>=int(settingRows().size()))return false;
    const auto& row=settingRows()[static_cast<size_t>(index)];
    if(row.kind==SettingRowKind::Open)return false;
    if(gLoading||gSettingsWindow||!settingRowEnabled(row.command))return true;
    const int value=readSettingValue(row.command);
    int next=value;
    if(row.kind==SettingRowKind::Range) next=std::clamp(value+delta*row.step,row.low,row.high);
    else {
        const auto options=settingRowOptions(row);
        if(options.empty())return true;
        const int count=int(options.size());
        int current=-1;
        for(int i=0;i<count;++i)if(options[static_cast<size_t>(i)].first==value)current=i;
        next=options[static_cast<size_t>(current<0?0:(current+delta+count)%count)].first;
    }
    if(next==value)return true;
    const auto result=settingsController().set(row.command,next);
    if(!result.applied)setStatus(result.error);
    else triggerSystemSound(bms::SystemSound::OptionChange);
    refreshSettingFolderRows();
    return true;
}

// Enter / double click on a row of the folder, or on the ROOT SETTINGS row; back leaves one level.
// False when the row does not belong to the settings folder.
bool navigateSettingFolder(int id,bool back) {
    if(back) {
        if(gSettingsFolder<0)return false;
        // Return to the row that was entered: a category in SETTINGS, SETTINGS (the last row) in ROOT.
        gSettingsCursor=gSettingsFolder>0?gSettingsFolder:INT_MAX;
        gSettingsFolder=gSettingsFolder>0?0:-1;
    } else if(id==-1&&gSettingsFolder>=0) return navigateSettingFolder(id,true);
    else if(id==bms::ui::settingsRowId) {
        gSongFolders.remember(std::max(0,ListView_GetNextItem(gList,-1,LVNI_SELECTED)));
        gSettingsFolder=0;gSettingsCursor=1;
        refreshOutputChoices();
        gResolutionOptions=availableResolutions(gWindow); // otherwise filled only by the settings window
    } else if(id<bms::ui::settingsRowId&&id>=bms::ui::settingsRowId-int(settingCategories.size())) {
        // INPUT is not a folder: it opens the key config screen, like the LR2 KEY CONFIG button.
        if(settingCategories[static_cast<size_t>(bms::ui::settingsRowId-1-id)].page==6) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
            resetLr2SelectControls();
#endif
            openKeyConfigScreen();
            return true;
        }
        gSettingsFolder=bms::ui::settingsRowId-id;gSettingsCursor=1;
    } else {
        const int index=bms::ui::settingsItemRowBase-id;
        if(index<0||index>=int(settingRows().size()))return false;
        const auto& row=settingRows()[static_cast<size_t>(index)];
        if(row.kind!=SettingRowKind::Open){changeSelectedSetting(1);return true;}
        openSettings();
        if(gSettingsWindow)selectSettingsCategory(row.category);
        return true;
    }
    rebuildSongRows();
    triggerSystemSound(back||id==-1?bms::SystemSound::FolderClose:bms::SystemSound::FolderOpen);
    return true;
}

// The rows of the current level, for rebuildSongRows.
std::vector<std::pair<int,std::wstring>> settingFolderEntries() {
    std::vector<std::pair<int,std::wstring>> entries{{-1,L"UP"}};
    if(gSettingsFolder==0) {
        for(int i=0;i<int(settingCategories.size());++i)entries.emplace_back(bms::ui::settingsRowId-1-i,settingCategories[static_cast<size_t>(i)].name);
    } else {
        const int page=settingCategories[static_cast<size_t>(gSettingsFolder-1)].page;
        for(int i=0;i<int(settingRows().size());++i)
            if(settingRows()[static_cast<size_t>(i)].category==page)entries.emplace_back(bms::ui::settingsItemRowBase-i,settingRowText(settingRows()[static_cast<size_t>(i)]));
    }
    return entries;
}

std::wstring settingFolderLocationText() {
    return gSettingsFolder==0?std::wstring(L"SETTINGS"):std::wstring(L"SETTINGS > ")+settingCategories[static_cast<size_t>(gSettingsFolder-1)].name;
}
