// The search window uses the same value domains, availability and save path as the SETTINGS folder.
namespace settings_search {
constexpr int filter=301,list=302,details=303,restore=304,changed=305;
int initialValue(int id){
    if(id>=ID_VOLUME_BASE&&id<ID_VOLUME_BASE+4)return 100;
    if(id>=ID_ADAPTIVE_FACTOR&&id<ID_ADAPTIVE_ANALYZE)return 1;
    switch(id){
    case ID_SPEED:return 4;
    case ID_ADAPTIVE_STRENGTH:return bms::adaptive::Settings{}.strength;
    case ID_SOUND_BUFFER:return 256;
    case ID_FPS:return 240;
    case ID_SELECT_FPS:return SelectFrameClock::defaultFps;
    case ID_SELECT_POWER_DELAY:return SelectFrameClock::defaultPowerSavingDelay;
    case ID_SELECT_POWER_FPS:return SelectFrameClock::defaultPowerSavingFps;
    case ID_CONTROLLER_POLL_RATE:return bms::controller::defaultPollingRate;
    case ID_AUTO_JUDGE_MODE:return bms::AutoJudgeAdjuster::Suggest;
    case ID_BGA_DARKNESS:case ID_PREVIEW_VOLUME:return 50;
    case ID_BGA_VIDEO_RESOLUTION:case ID_CPU_LIMIT:case ID_MEMORY_LIMIT:case ID_GPU_LIMIT:case ID_SELECT_BGM_VOLUME:return 100;
    case ID_COMPOSITION:case ID_DIRECT_COMPOSITION:case ID_NOTE_SUBPIXEL:case ID_NOTE_ANTIALIAS:
    case ID_SONG_PREVIEW:case ID_INTRO_ENABLE:case ID_START_WAIT:case ID_RECORD_SCREENSHOT:return 1;
    default:return 0;
    }
}
const wchar_t* description(const SettingRow& row){
    if(row.command>=ID_ADAPTIVE_FACTOR&&row.command<ID_ADAPTIVE_ANALYZE)return L"ADAPTIVE RANDOM이 이 패턴을 고려해 배치를 만들지 정합니다.";
    switch(row.command){
    case ID_VOLUME_BASE:return L"마스터 음량 · 게임 전체 소리의 크기를 조절합니다.";
    case ID_VOLUME_BASE+1:return L"음악 음량 · 플레이 중 배경 음악의 크기를 조절합니다.";
    case ID_VOLUME_BASE+2:return L"키음 음량 · 노트를 누를 때 재생되는 소리의 크기를 조절합니다.";
    case ID_VOLUME_BASE+3:return L"효과음 음량 · 메뉴 등 시스템 소리의 크기를 조절합니다.";
    case ID_SELECT_BGM_VOLUME:return L"선곡 화면 배경 음악의 음량을 조절합니다.";
    case ID_PREVIEW_VOLUME:return L"선곡 미리듣기 음량을 조절합니다.";
    case ID_BPM_GUIDE:return L"변속과 정지 위치를 표시합니다. 변속 곡에서는 기록이 제한됩니다.";
    case ID_LANE_COVER:return L"레인 위쪽을 가려 노트가 보이는 구간을 줄입니다.";
    case ID_LANE_HIDDEN:return L"레인 아래쪽을 가려 판정선에 가까운 노트를 숨깁니다.";
    case ID_RESOLUTION:return L"화면 해상도를 변경합니다. 자동은 창과 모니터의 기본 크기를 따릅니다.";
    case ID_SCREEN_MODE:return L"창 모드, 테두리 없는 창, 전체 화면을 전환합니다.";
    case ID_START_WAIT:return L"플레이 준비 후 시작까지 3초 동안 대기합니다.";
    case ID_READY_BPM_BEEP:return L"시작 대기 중 곡의 BPM에 맞춰 안내음을 냅니다.";
    case ID_SPEED:return L"노트 배속을 변경합니다. 음악의 재생 속도는 유지됩니다.";
    case ID_SOUND_BUFFER:return L"오디오 버퍼를 줄이면 지연을 줄일 수 있습니다. 소리가 끊기면 자동 또는 더 큰 값을 선택하세요.";
    case ID_AUDIO_OUTPUT_MODE:return L"오디오 출력 장치와 재생 방식을 선택합니다. 독점 모드와 ASIO는 다른 앱 소리를 중단시킬 수 있습니다.";
    case ID_JUDGE_TIMING_OFFSET:return L"입력 판정 시점을 조절합니다. 음악과 노트 위치는 유지됩니다.";
    case ID_NOTE_DISPLAY_OFFSET:return L"노트가 보이는 시점만 조절합니다.";
    case ID_AUDIO_LATENCY:return L"오디오 출력 지연에 맞춰 플레이 기준 시각을 보정합니다.";
    case ID_AUTO_JUDGE_MODE:return L"FAST/SLOW 경향으로 판정 보정을 제안하거나 실시간으로 적용합니다.";
    case ID_LANE_AUTO_JUDGE:return L"레인마다 FAST/SLOW 경향을 따로 분석해 판정 시점을 보정합니다. 값은 직접 바꿀 수 없습니다.";
    case ID_GREEN_NUMBER:return L"녹색 숫자 · 0은 CLASSIC, 1~2000은 BPM이 바뀌어도 노트가 보이는 시간을 맞추는 FLOATING입니다.";
    case ID_NORMALIZE_PLAY:return L"플레이 음량 정규화 · 곡마다 다른 소리 크기를 비슷하게 맞춥니다.";
    case ID_NORMALIZE_PREVIEW:return L"미리듣기 음량 정규화 · 미리듣기의 소리 크기를 비슷하게 맞춥니다.";
    case ID_NO_MINE:return L"지뢰 제거 · 지뢰 노트를 없앱니다. 기록은 따로 저장됩니다.";
    case ID_LEGACY_NOTE:return L"LN 제거 · 롱노트를 일반 노트로 바꿉니다. 기록은 따로 저장됩니다.";
    case ID_LANE_OPTION:case ID_LANE_OPTION_2P:return L"다음 플레이에서 노트 레인 배치를 바꿉니다. ADAPTIVE RANDOM은 기록과 IR에 반영되지 않습니다.";
    case ID_ADAPTIVE_MODE:return L"ADAPTIVE RANDOM의 목표 · 약점 줄이기, 원본 유지와 약점 완화, 약점 연습 중에서 고릅니다.";
    case ID_ADAPTIVE_STRENGTH:return L"ADAPTIVE RANDOM이 배치를 바꾸는 정도입니다. 0%는 원본 배치입니다.";
    case ID_BGA_DARKNESS:return L"플레이 중 배경 영상의 밝기를 조절합니다.";
    case ID_BGA_KEY_COUNT_RETAIN:return L"곡 종료나 재시작 이후에도 실행 중 키 모드별 입력 카운트를 유지합니다.";
    case ID_BGA_VIDEO_FPS:return L"BGA 영상 프레임만 제한합니다. 노트 표시 FPS는 유지됩니다.";
    case ID_FPS:return L"플레이 화면의 목표 프레임을 설정합니다.";
    case ID_SELECT_FPS:return L"선곡 화면의 목표 프레임을 설정합니다.";
    case ID_CONTROLLER_POLL_RATE:return L"키 설정 · 컨트롤러 입력을 읽는 주기를 조절합니다.";
    case ID_TIMING_HINT:return L"FAST / SLOW를 표시할 판정 범위를 지정합니다.";
    case ID_GROOVE_GAUGE:return L"게이지 증감과 클리어 조건을 변경합니다.";
    case ID_SONG_PREVIEW:return L"선곡 시 미리듣기를 켜거나 끕니다.";
    case ID_RECORD_SCREENSHOT:return L"기록 갱신 시 결과 화면을 자동으로 저장합니다.";
    case ID_SELECT_POWER_SAVING:return L"선곡 화면에서 입력이 없을 때 프레임을 줄여 절전합니다.";
    }
    if(*row.note)return row.note;
    constexpr const wchar_t* categories[]={L"게임 플레이 · 판정 · 노트",L"화면 · 해상도 · FPS",L"오디오 · 소리 · 음량",
        L"곡 관리 · 곡 폴더 · 라이브러리 · 난이도표",L"요약",L"스킨",L"키 설정 · 입력",L"IR · 플레이어 · 인터넷 랭킹",L"랜덤",
        L"일반 · 언어 · 테마 · 업데이트",L"그래픽 · 렌더링 · BGA",L"고급 · 성능 · 실험적 기능"};
    static_assert(std::size(categories)==settingsCategoryCount);
    return categories[row.category];
}
std::wstring formatted(const SettingRow& row,int value){
    if(row.kind!=SettingRowKind::Range)
        for(const auto& option:settingRowOptions(row))if(option.first==value)return uiText(option.second);
    return uiText(std::to_wstring(value)+row.unit);
}
const SettingRow* selected(HWND dialog){
    auto box=GetDlgItem(dialog,list);
    const auto pos=SendMessageW(box,LB_GETCURSEL,0,0);
    if(pos<0)return nullptr;
    const auto index=SendMessageW(box,LB_GETITEMDATA,pos,0);
    return index>=0&&size_t(index)<settingRows().size()?&settingRows()[index]:nullptr;
}
void describe(HWND dialog){
    const auto* row=selected(dialog);
    EnableWindow(GetDlgItem(dialog,IDOK),row!=nullptr);
    EnableWindow(GetDlgItem(dialog,restore),row&&row->command&&settingRowEnabled(row->command));
    std::wstring text=uiText(row?description(*row):L"검색 결과가 없습니다.");
    if(row&&row->command){
        const int current=readSettingValue(row->command);
        const auto before=gSettingsAtOpen.find(row->command);
        text+=L"\r\n";
        if(before!=gSettingsAtOpen.end()&&current!=before->second)text+=uiFormat(L"변경 전 {0}  →  ",formatted(*row,before->second));
        text+=uiFormat(L"현재 {0}     기본값 {1}",formatted(*row,current),formatted(*row,initialValue(row->command)));
    }
    SetDlgItemTextW(dialog,details,text.c_str());
}
void update(play_editor::Editor& ui){
    auto box=ui.item(list);
    auto word=bms::toLower(ui.value(filter));
    SendMessageW(box,LB_RESETCONTENT,0,0);
    for(size_t i=0;i<settingRows().size();++i){
        const auto& row=settingRows()[i];
        const auto before=gSettingsAtOpen.find(row.command);
        const bool modified=row.command&&before!=gSettingsAtOpen.end()&&before->second!=readSettingValue(row.command);
        if(IsDlgButtonChecked(ui.dialog,changed)&&!modified)continue;
        const auto label=(modified?L"*  ":L"   ")+settingRowText(row);
        if(!word.empty()&&bms::toLower(label+L" "+description(row)+L" "+uiText(description(row))).find(word)==std::wstring::npos)continue;
        auto pos=SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        if(pos>=0)SendMessageW(box,LB_SETITEMDATA,pos,i);
    }
    SendMessageW(box,LB_SETCURSEL,0,0);
    describe(ui.dialog);
}
INT_PTR CALLBACK proc(HWND dialog,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        auto& ui=*reinterpret_cast<play_editor::Editor*>(l);
        ui.dialog=dialog;
        SetWindowTextW(dialog,uiText(L"설정 검색 · 변경 내역").c_str());
        RECT r{0,0,590,448};
        AdjustWindowRect(&r,DWORD(GetWindowLongPtrW(dialog,GWL_STYLE)),FALSE);
        SetWindowPos(dialog,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER);
        ui.control(filter,L"EDIT",L"",16,16,348,30,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);
        ui.control(changed,L"BUTTON",L"변경한 항목만",380,16,192,30,BS_AUTOCHECKBOX|WS_TABSTOP);
        ui.control(list,L"LISTBOX",L"",16,58,558,244,WS_BORDER|WS_TABSTOP|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY|WS_VSCROLL);
        ui.control(details,L"STATIC",L"",16,316,558,76,SS_NOPREFIX);
        ui.button(restore,L"선택 항목 기본값 복원",16,400,200);
        ui.button(IDOK,L"설정 페이지 열기",282,400,174);
        ui.button(IDCANCEL,L"닫기",464,400,110);
        themeUtility(dialog,true);
        update(ui);
        return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    const auto id=LOWORD(w);
    auto& ui=*reinterpret_cast<play_editor::Editor*>(GetWindowLongPtrW(dialog,DWLP_USER));
    if(id==IDCANCEL)EndDialog(dialog,0);
    else if((id==filter&&HIWORD(w)==EN_CHANGE)||id==changed)update(ui);
    else if(id==list&&HIWORD(w)==LBN_SELCHANGE)describe(dialog);
    else if(const auto* row=selected(dialog)){
        if(id==IDOK||(id==list&&HIWORD(w)==LBN_DBLCLK))EndDialog(dialog,row->category+1);
        else if(id==restore&&row->command&&settingRowEnabled(row->command)){
            const auto value=initialValue(row->command);
            const auto prompt=settingRowText(*row)+L"  →  "+formatted(*row,value)+uiText(L"\n기본값을 적용하고 저장할까요?");
            if(MessageBoxW(dialog,prompt.c_str(),uiText(L"기본값 복원").c_str(),MB_YESNO|MB_DEFBUTTON2)==IDYES){
                if(!applyNativeSetting(row->command,value))ui.warn(L"설정을 변경할 수 없습니다.");
                syncRmlSettingsState();
                update(ui);
            }
        }else return FALSE;
    }else return FALSE;
    return TRUE;
}
}
void searchSettings(){
    if(!gSettingsWindow)return;
    SendMessageW(gWindow,WM_APPLY_SETTINGS,0,0);
    play_editor::Editor editor;
    struct alignas(4) Template {DLGTEMPLATE dialog;WORD menu,windowClass,title;} form{};
    form.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    form.dialog.cx=310;form.dialog.cy=235;
    const auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&form.dialog,gSettingsWindow,
        settings_search::proc,reinterpret_cast<LPARAM>(&editor));
    if(result>0&&gSettingsWindow)selectSettingsCategory(int(result-1));
}
