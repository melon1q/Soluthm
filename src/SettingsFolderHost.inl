// The virtual SETTINGS folder of the song list: ROOT > SETTINGS > category > setting rows. Selection,
// slider and check settings change in the list (left / right); the rest open the settings window page.
// Rows follow the order of Assets/UI/settings.rml. Included after the settings window.

enum class SettingRowKind { Select, Range, Check, Open };
// category: the settings window page (0 gameplay, 1 graphics, 2 sound, 3 system, 5 skin, 6 keys).
struct SettingRow { int category; const wchar_t* name; SettingRowKind kind; int command=0, low=0, high=0, step=1; const wchar_t* unit=L""; };
struct SettingCategory { int page; const wchar_t* name; };
constexpr std::array<SettingCategory,6> settingCategories{{{0,L"GAMEPLAY"},{1,L"DISPLAY"},{2,L"SOUND"},{6,L"KEY & INPUT"},{5,L"SKIN"},{3,L"SYSTEM"}}};

const std::vector<SettingRow>& settingRows() {
    using K=SettingRowKind;
    static const std::vector<SettingRow> rows{
        {0,L"노트 배속",K::Select,ID_SPEED},
        {0,L"HI-SPEED FIX",K::Select,ID_HI_SPEED_FIX},
        {0,L"레인 옵션 (1P)",K::Select,ID_LANE_OPTION},
        {0,L"오토 스크래치 (보조)",K::Select,ID_AUTO_SCRATCH},
        {0,L"레인 옵션 (2P, 10K/14K)",K::Select,ID_LANE_OPTION_2P},
        {0,L"게이지 모드",K::Select,ID_GROOVE_GAUGE},
        {0,L"정확도 제한",K::Select,ID_ACCURACY_LIMIT},
        {0,L"FAST / SLOW 표시",K::Select,ID_TIMING_HINT},
        {0,L"판정선 위치",K::Range,ID_JUDGE_POSITION,-4096,4096,1,L" px"},
        {0,L"레인 커버",K::Range,ID_LANE_COVER,0,100,5,L"%"},
        {0,L"HIDDEN (판정선 위 가림)",K::Range,ID_LANE_HIDDEN,0,100,5,L"%"},
        {0,L"BGA 밝기",K::Range,ID_BGA_DARKNESS,0,100,10,L"%"},
        {0,L"곡 진입 연출",K::Select,ID_INTRO_ENABLE},
        {0,L"시작 전 3초 대기",K::Select,ID_START_WAIT},
        {0,L"플레이 화면 미리보기...",K::Open},
        {1,L"화면 모드",K::Select,ID_SCREEN_MODE},
        {1,L"해상도",K::Select,ID_RESOLUTION},
        {1,L"LR2 스킨 화면 비율",K::Select,ID_LR2_ASPECT},
        {1,L"LR2 SD/HD 확대 필터",K::Select,ID_LR2_UPSCALE},
        {1,L"프레임 목표",K::Select,ID_FPS},
        {1,L"선곡 화면 프레임",K::Select,ID_SELECT_FPS},
        {1,L"직접 지정 (1~1500)",K::Range,ID_FPS,1,1500,10,L" FPS"},
        {1,L"저지연 기능",K::Select,ID_LOW_LATENCY},
        {1,L"GPU 사용",K::Check,ID_COMPOSITION},
        {1,L"GPU 사용 상한",K::Range,ID_GPU_LIMIT,10,100,5,L"%"},
        {1,L"DirectComposition",K::Check,ID_DIRECT_COMPOSITION},
        {1,L"노트 서브픽셀",K::Check,ID_NOTE_SUBPIXEL},
        {1,L"노트 안티앨리어싱",K::Check,ID_NOTE_ANTIALIAS},
        {2,L"마스터 음량",K::Range,ID_VOLUME_BASE,0,100,5,L"%"},
        {2,L"노래 음량",K::Range,ID_VOLUME_BASE+1,0,100,5,L"%"},
        {2,L"키음 음량",K::Range,ID_VOLUME_BASE+2,0,100,5,L"%"},
        {2,L"효과음 음량",K::Range,ID_VOLUME_BASE+3,0,100,5,L"%"},
        {2,L"선곡 BGM 음량",K::Range,ID_SELECT_BGM_VOLUME,0,100,5,L"%"},
        {2,L"하이라이트 재생",K::Check,ID_SONG_PREVIEW},
        {2,L"미리듣기 음량",K::Range,ID_PREVIEW_VOLUME,0,100,5,L"%"},
        {2,L"효과음 · 음악 폴더...",K::Open},
        {2,L"오디오 레이턴시",K::Range,ID_AUDIO_LATENCY,-200,200,1,L" ms"},
        {2,L"노트 표시 타이밍",K::Range,ID_NOTE_DISPLAY_OFFSET,-200,200,1,L" ms"},
        {2,L"판정 타이밍",K::Range,ID_JUDGE_TIMING_OFFSET,-100,100,1,L" ms"},
        {2,L"자동 판정 보정",K::Select,ID_AUTO_JUDGE_MODE},
        {2,L"WASAPI 출력 모드",K::Select,ID_AUDIO_OUTPUT_MODE},
        {2,L"출력 버퍼",K::Select,ID_SOUND_BUFFER},
        {6,L"키 배치...",K::Open},
        {6,L"컨트롤러 입력 설정...",K::Open},
        {5,L"LR2 스킨 선택 · 옵션...",K::Open},
        {3,L"시스템 자원 표시",K::Check,ID_RESOURCE_USAGE},
        {3,L"CPU 성능 우선",K::Check,ID_CPU_PERFORMANCE},
        {3,L"CPU 사용 상한",K::Range,ID_CPU_LIMIT,10,100,5,L"%"},
        {3,L"메모리 사용 상한",K::Range,ID_MEMORY_LIMIT,10,100,5,L"%"},
        {3,L"곡 라이브러리 (폴더 · 탐색 · 표시)...",K::Open},
        {3,L"난이도표...",K::Open},
    };
    return rows;
}

// The same conditions under which the settings window disables a control.
bool settingRowEnabled(int command) {
    if(command==ID_GPU_LIMIT||command==ID_DIRECT_COMPOSITION)return gCompositionEnabled;
    if(command==ID_LOW_LATENCY)return gReflexRequested||(gCompositionEnabled&&latency::probeReflex().supported&&
        gCompositionPresenter.lowLatency().status(latency::Mode::Reflex)!=latency::Status::SessionDisabled);
    return true;
}

std::vector<std::pair<int,std::wstring>> settingRowOptions(const SettingRow& row) {
    if(row.kind==SettingRowKind::Check)return{{0,L"Off"},{1,L"On"}};
    if(row.command==ID_AUTO_JUDGE_MODE)return{{0,L"끔"},{1,L"곡 종료 후 제안"},{2,L"실시간"}};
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
        shown=L"사용자 지정";
        for(const auto& option:settingRowOptions(row))if(option.first==value)shown=option.second;
    }
    return std::wstring(row.name)+L" : "+shown+(settingRowEnabled(row.command)?L"":L" (사용 불가)");
}

// Rewrites the visible values; also after the settings window or a skin button changed one.
void refreshSettingFolderRows() {
    if(gSettingsFolder<1||!gList)return;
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
        gResolutionOptions=availableResolutions(gWindow); // otherwise filled only by the settings window
    } else if(id<bms::ui::settingsRowId&&id>=bms::ui::settingsRowId-int(settingCategories.size())) {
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
