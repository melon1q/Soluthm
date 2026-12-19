#include "ScoreImport.inl"
void cycleLnChoice(bool forward) {
    constexpr const wchar_t* names[]={L"AUTO LN",L"AUTO CN",L"AUTO HCN",L"FORCE LN",L"FORCE CN",L"FORCE HCN"};
    const int next=(gLnChoice+(forward?1:5))%6;
    if(!WritePrivateProfileStringW(L"Gameplay",L"LnChoice",std::to_wstring(next).c_str(),gSettingsFile.c_str())){
        setStatus(L"LN 설정 저장 실패");
        return;
    }
    gScoreSource=0;
    loadPlayRecords();
    rebuildChartRecordKeys();
    rebuildSongRows(selectedGroupIndex());
    setStatus(names[gLnChoice]);
    InvalidateRect(gWindow,nullptr,FALSE);
}

// Window thread only. All shortcuts run outside key configuration and text input.
bool copySongText(const std::wstring& text) {
    if(text.empty() || !OpenClipboard(gWindow))return false;
    const auto size=(text.size()+1)*sizeof(wchar_t);
    auto block=GlobalAlloc(GMEM_MOVEABLE,size);
    bool copied=false;
    if(block){
        if(auto* data=GlobalLock(block)){
            memcpy(data,text.c_str(),size);
            GlobalUnlock(block);
            copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block);
        }
        if(!copied)GlobalFree(block);
    }
    CloseClipboard();
    return copied;
}

void changeFavorite(int index,bool wholeSong) {
    const auto& selected=gCharts[index];
    const bool add=!isFavoriteChart(selected);
    auto& list=favoriteSet();
    for(const auto& chart:gCharts){
        if(&chart!=&selected && (!wholeSong || chart.path.parent_path()!=selected.path.parent_path()))continue;
        if(!bms::FavoriteSet::hasHash(chart.md5,chart.sha256))continue;
        if(add!=isFavoriteChart(chart))list.toggle(chart.md5,chart.sha256);
        if(add&&isIgnoredChart(chart))ignoredSet().toggle(chart.md5,chart.sha256);
    }
    const bool saved=list.save(favoritesFile()) && (!add||ignoredSet().save(ignoredFile()));
    if(!gShowingResult)rebuildSongRows(selectedGroupIndex());
    setStatus(!saved?L"즐겨찾기 저장 실패":add?L"즐겨찾기 추가":L"즐겨찾기 해제");
}

bool libraryShortcut(const MSG& m) {
    if(m.message!=WM_KEYDOWN || gSettingsWindow || gPlaying || gLoading || gStartupSplash ||
#ifdef BMS_ENABLE_SKIN_BINDINGS
       gSongInfoVisible ||
#endif
       gLr2SearchEditing || gCourse.active() || gCourseResultShown ||
       GetAncestor(m.hwnd,GA_ROOT)!=gWindow || (GetKeyState(VK_MENU)&0x8000))return false;
    const bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    const auto k=m.wParam;
    const bool repeated=(m.lParam&(1LL<<30))!=0;
    if(!gShowingResult&&ctrl&&(k==VK_UP||k==VK_DOWN)){
        if(!repeated){
            clearSongListHeldKey();
            const int count=ListView_GetItemCount(gList), step=k==VK_UP?1:-1;
            for(int row=k==VK_UP?0:count-1;row>=0&&row<count;row+=step){
                LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
                if(!ListView_GetItem(gList,&item)||item.lParam<0)continue;
                selectSongListRow(row,row,false);
                gSongListScroll.snap(row);
                ListView_EnsureVisible(gList,row,FALSE);
                InvalidateRect(gList,nullptr,FALSE);
                InvalidateRect(gWindow,nullptr,FALSE);
                break;
            }
        }
        return true;
    }
    if(!gShowingResult&&ctrl&&(GetKeyState(VK_SHIFT)&0x8000)&&k>='1'&&k<='9'){
        const int index=selectedIndex();
        if(!repeated&&index>=0)historyPlayReplay(size_t(index),int(k-'0'));
        return true;
    }
    if(!gShowingResult&&!ctrl&&(k==VK_F7||k==VK_F10)){
        if(!repeated){if(k==VK_F7)openPlayTools();else startFolderAuto();}
        return true;
    }
    if(!gShowingResult&&ctrl&&(k=='I'||k=='J')){
        if(!repeated){
            if(k=='I')importScores();
            else selectScoreSource((gScoreSource+1)%5);
        }
        return true;
    }
    if(!gShowingResult && k=='3' && !ctrl){
        if(repeated)return true;
        cycleLnChoice(true);
        return true;
    }
    if(!gShowingResult && ctrl && k=='L'){
        if(repeated)return true;
        constexpr const wchar_t* labels[]={L"ALL",L"NO PLAY",L"FAILED",L"EASY",L"NORMAL",L"HARD",L"FULL COMBO"};
        gLampFilter=(gLampFilter+2)%7-1;
        rebuildSongRows(selectedGroupIndex());setStatus(labels[gLampFilter+1]);return true;
    }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(!gShowingResult && ctrl && k=='H'){
        static int cursor=0;
        if(repeated)return true;
        wchar_t word[128]{};
        for(int i=0;i<8;++i){
            cursor=cursor%8+1;
            if(GetPrivateProfileStringW(L"Search",std::to_wstring(cursor).c_str(),L"",word,128,gSettingsFile.c_str()))break;
        }
        applySongSearch(word);return true;
    }
#endif
    if(!gShowingResult && ctrl && k==VK_F2){
        if(repeated)return true;
        const int row=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(row>=0&&ListView_GetItem(gList,&item)){
            const int id=int(item.lParam);
            int table=gTableView;
            if(id<=tableRowBase&&id>levelRowBase)table=tableRowBase-id;
            if(table>=0&&table<int(gTables.size())){refreshDifficultyTables(table);return true;}
            if(id<=-3 && size_t(-3LL-id)<gSongFolders.folders.size()){
                const auto folder=gSongFolders.folders[size_t(-3LL-id)];
                gSongPreview.clearCache();gBrowseAudioKey.clear();startLibraryValidation(folder);return true;
            }
        }
    }
    if(k!=VK_F8&&k!=VK_F9&&!(ctrl&&((k>='1'&&k<='4')||k==VK_F2||k==VK_F3||k=='P'||k=='O')))return false;
    const int index=gShowingResult?gActiveChartIndex:selectedIndex();
    if(index<0||index>=int(gCharts.size()))return false;
    if(repeated)return true;
    const auto& chart=gCharts[index];
    if(k==VK_F8||k==VK_F9){changeFavorite(index,k==VK_F8);return true;}
    if(k>='1'&&k<='4'){
        auto& store=replayStore();
        auto data=store.load(chartRecordId(chart).key,bms::ReplaySlot::Last,gShowingResult?0:int(k-'0'));
        if(gShowingResult)setStatus(gManualAvailable&&data&&store.saveManual(*data,int(k-'0'))?L"리플레이 저장 완료":L"저장할 리플레이가 없습니다");
        else if(data)beginSelectedChart(false,false,std::make_shared<const bms::ReplayData>(std::move(*data)));
        else setStatus(L"빈 리플레이 슬롯");
        return true;
    }
    if(gShowingResult)return false;
    if(k==VK_F2){
        const auto folder=chart.path.parent_path();
        if(!folder.empty()){gSongPreview.clearCache();gBrowseAudioKey.clear();startLibraryValidation(folder);}
    }else if(k=='O'){
        ShellExecuteW(gWindow,L"open",chart.path.parent_path().c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    }else setStatus(copySongText(k=='P'?chart.path.wstring():(GetKeyState(VK_SHIFT)&0x8000)?chart.sha256:chart.md5)?L"복사 완료":L"복사 실패");
    return true;
}

std::filesystem::path screenshotDestination(const SYSTEMTIME& now){
    auto dir=executableFolder()/L"screenshot";
    auto name=std::filesystem::path(bms::screenshotFileName(now)).stem().wstring();
    const int i=gPlaying||gShowingResult?gActiveChartIndex:selectedIndex();
    if(i>=0&&i<int(gCharts.size())){
        auto title=gCharts[i].title.substr(0,72);
        if(!title.empty()&&IS_HIGH_SURROGATE(title.back()))title.pop_back();
        for(auto& c:title)if(c<32||wcschr(L"<>:\"/\\|?*",c))c=L'_';
        name+=L"_"+title;
        if(gShowingResult&&!gCourseResultShown){
            constexpr const wchar_t* lamps[]={L"FAILED",L"ASSIST EASY",L"EASY",L"NORMAL",L"HARD",L"EX HARD",L"FC",L"PERFECT",L"MAX"};
            name+=L"_"+std::wstring(lamps[int(currentClearInfo(gResultGaugeCleared).lamp)]);
        }
    }
    auto path=dir/(name+L".png");
    std::error_code ec;
    for(unsigned n=1;std::filesystem::exists(path,ec);++n)path=dir/(name+L"_"+std::to_wstring(n)+L".png");
    return path;
}
