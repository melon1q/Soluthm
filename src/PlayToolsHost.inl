std::wstring gOpenFilter; // a saved filter Apply opens as its ROOT folder
INT_PTR CALLBACK playToolsDialog(HWND w,UINT msg,WPARAM wp,LPARAM) {
    auto get=[&](int id){wchar_t s[256]{};GetDlgItemTextW(w,id,s,256);return std::wstring(s);};
    auto put=[&](int id,const std::wstring& value){SetDlgItemTextW(w,id,value.c_str());};
    auto problem=[&](const std::wstring& text){MessageBoxW(w,chartUiText(text).c_str(),L"Soluthm",MB_ICONWARNING);return TRUE;};
    auto list=[&]{
        SendDlgItemMessageW(w,3109,CB_RESETCONTENT,0,0);
        wchar_t keys[4096]{};
        GetPrivateProfileStringW(L"Filters",nullptr,L"",keys,4096,gSettingsFile.c_str());
        for(auto p=keys;*p;p+=wcslen(p)+1)SendDlgItemMessageW(w,3109,CB_ADDSTRING,0,LPARAM(p));
    };
    if(msg==WM_INITDIALOG){
        themeUtility(w);
        // Labels, buttons and the caption, before any value is filled in.
        const auto localize=[](HWND window,LPARAM)->BOOL{
            wchar_t text[256]{};
            if(GetWindowTextW(window,text,256))SetWindowTextW(window,chartUiText(text).c_str());
            return TRUE;
        };
        localize(w,0);
        EnumChildWindows(w,localize,0);
        put(3101,std::to_wstring(gGreenTarget));
        CheckDlgButton(w,3102,gNormalizePlay);
        CheckDlgButton(w,3103,gNormalizePreview);
        CheckDlgButton(w,3104,gNoMine);
        CheckDlgButton(w,3105,gLegacy);
        put(3106,gTrainer);put(3107,gOnlineTarget);put(3108,gSongSearch);
        SendDlgItemMessageW(w,3109,CB_LIMITTEXT,48,0);
        for(int id:{3101,3106,3107,3108})SendDlgItemMessageW(w,id,EM_SETLIMITTEXT,200,0);
        list();return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    int id=LOWORD(wp);
    if(id==IDCANCEL){EndDialog(w,0);return TRUE;}
    if(id==3109&&HIWORD(wp)==CBN_SELCHANGE){
        auto at=SendDlgItemMessageW(w,3109,CB_GETCURSEL,0,0);
        wchar_t key[4096]{};
        if(at!=CB_ERR&&SendDlgItemMessageW(w,3109,CB_GETLBTEXT,at,LPARAM(key))!=CB_ERR)
            put(3108,toolSetting(key,L"Filters"));
        return TRUE;
    }
    if(id==3111||id==3112){
        auto map=toolSetting(id==3111?L"Last":L"Replay");
        if(map.empty())return problem(L"저장된 7KEY 배치가 없습니다.");
        put(3106,map);return TRUE;
    }
    if(id!=IDOK&&id!=3113&&id!=3114)return FALSE;
    auto name=get(3109),word=get(3108);
    bms::SongQuery q(bms::toLower(word));
    if(id!=3114&&!q.error.empty()){
        constexpr std::wstring_view prefix=L"잘못된 검색 조건: ";
        return problem(q.error.starts_with(prefix)?chartUiText(prefix)+q.error.substr(prefix.size()):q.error);
    }
    if(id!=IDOK){
        if(name.empty()||name.find_first_of(L"[]=;")!=name.npos||name.front()==L' '||name.back()==L' ')
            return problem(L"폴더 이름을 확인하세요.");
        if(id==3113&&word.empty())return problem(L"검색 조건을 입력하세요.");
        if(id==3113&&toolSetting(name.c_str(),L"Filters").empty()&&SendDlgItemMessageW(w,3109,CB_GETCOUNT,0,0)>=64)
            return problem(L"최대 64개까지 저장할 수 있습니다.");
        if(!WritePrivateProfileStringW(L"Filters",name.c_str(),id==3113?word.c_str():nullptr,gSettingsFile.c_str()))
            return problem(L"폴더 저장 실패");
        list();if(id==3113)put(3109,name);else put(3108,L"");
        return TRUE;
    }
    BOOL ok{};
    auto green=GetDlgItemInt(w,3101,&ok,FALSE);
    if(!ok||green>2000)return problem(L"녹색 숫자는 0~2000 사이로 입력하세요.");
    auto trainer=bms::toLower(get(3106)),target=bms::toLower(get(3107));
    if(!bms::validTrainer(trainer))return problem(L"1~7을 중복 없이 입력하고 랜덤 자리는 x로 채우세요.");
    if(!target.empty()&&target!=L"#1"&&target!=L"best"&&target!=L"next"&&!rivalProfileId(target)&&
        !(target.front()==L'@'&&bms::ir::validAlias(target.substr(1))))return problem(L"타깃을 확인하세요.");
    auto save=[&](const wchar_t* key,std::wstring v){return WritePrivateProfileStringW(L"PlayTools",key,v.c_str(),gSettingsFile.c_str());};
    if(!save(L"Green",std::to_wstring(green))||!save(L"Trainer",trainer)||!save(L"Target",target)||
       !save(L"Normalize",std::to_wstring(IsDlgButtonChecked(w,3102)))||!save(L"Preview",std::to_wstring(IsDlgButtonChecked(w,3103)))||
       !save(L"NoMine",std::to_wstring(IsDlgButtonChecked(w,3104)))||!save(L"Legacy",std::to_wstring(IsDlgButtonChecked(w,3105))))
        return problem(L"설정 저장 실패");
    // A saved filter opens as its folder; any other query filters the current list like a search word.
    gOpenFilter=!name.empty()&&!toolSetting(name.c_str(),L"Filters").empty()?name:L"";
    if(gOpenFilter.empty()){
        if(!word.empty()&&word!=gSongSearch)WritePrivateProfileStringW(L"Search",L"1",word.c_str(),gSettingsFile.c_str());
        gSongSearch=word;gQuery=std::move(q);
    }
    EndDialog(w,IDOK);return TRUE;
}

void openPlayTools(){
    if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(3100),gWindow,playToolsDialog,0)!=IDOK)return;
    gScoreSource=0;
    gBrowseAudioKey.clear();
    loadPlayRecords();rebuildChartRecordKeys();irSkinInvalidate();
    if(!gOpenFilter.empty()){
        for(size_t i=0;i<gFilterFolders.size();++i)if(gFilterFolders[i].first==gOpenFilter){
            gSameFolder.clear();gFavoriteFolder=gIgnoreFolder=false;
            gCourseFolder=gTableView=gTableLevel=gSettingsFolder=-1;
            gFilterFolder=int(i);gHistoryFolder=-1;gFilterQuery=bms::SongQuery(bms::toLower(gFilterFolders[i].second));
            gSongSearch.clear();gQuery=bms::SongQuery();
        }
        gOpenFilter.clear();
    }
    rebuildSongRows(selectedGroupIndex());
    setStatus(L"F7 "+ruleSuffix()+L" "+gOnlineTarget+L" "+(gFilterFolder>=0?gFilterFolders[size_t(gFilterFolder)].first:gSongSearch));
    InvalidateRect(gWindow,nullptr,FALSE);
}

bool gQueueRunning{};
void startFolderAuto(bool enterSelectedFolder = true){
    if(enterSelectedFolder&&selectedIndex()<0)navigateSongFolder();
    gContinuous.clear();
    const auto& groups=gSongSelection.groups();
    for(int i=ListView_GetItemCount(gList)-1;i>=0;--i){
        LVITEMW row{};row.mask=LVIF_PARAM;row.iItem=i;
        if(!ListView_GetItem(gList,&row)||size_t(row.lParam)>=groups.size())continue;
        const auto& group=groups[size_t(row.lParam)];
        for(auto idx:group.chartIndices)if(chartMatchesKeyMode(idx)&&gCharts[idx].playable)gContinuous.push_back(gCharts[idx].path);
    }
    gQueueRunning=!gContinuous.empty();
    if(!gQueueRunning)setStatus(L"현재 목록에 재생 가능한 채보가 없습니다.");
}

void tickDirectPlay(){
    if(gStartupSplash||gSettingsWindow||gLoading||gPlaying||gCourse.active())return;
    if(gShowingResult){if(gQueueRunning)requestResultExit();return;}
    if(!gDirectSong.empty()){
        auto file=std::exchange(gDirectSong,std::filesystem::path{});
        try{
            auto chart=bms::BmsParser().parse(file).chart;
            if(!chart.playable)throw std::runtime_error("chart");
            auto found=std::find_if(gCharts.begin(),gCharts.end(),[&](auto& c){return c.path==file;});
            int index=int(found-gCharts.begin());
            if(found==gCharts.end()){
                gCharts.push_back(std::move(chart));
                rebuildChartRecordKeys();buildSongGroups();rebuildSongRows(-1);
            }
            beginSelectedChart(false,gDirectAuto,{},index);
        }catch(...){MessageBoxW(gWindow,L"채보를 해석하거나 재생할 수 없습니다.",file.c_str(),MB_ICONERROR);}
    }else if(gQueueRunning){
        if(gContinuous.empty()){gQueueRunning=false;return;}
        auto path=std::move(gContinuous.back());gContinuous.pop_back();
        auto it=std::find_if(gCharts.begin(),gCharts.end(),[&](auto& c){return c.path==path;});
        if(it!=gCharts.end())beginSelectedChart(false,true,{},int(it-gCharts.begin()));
    }
}
