// The native list remains the navigation and accessibility model.
bool gLr2SelectActive{};

sevenmania::skin::lr2::SelectFrame captureLr2Select(const sevenmania::skin::lr2::PreviewScene& scene,int width,int height) {
    using namespace sevenmania::skin::lr2;
    SelectFrame frame;
    const int index=selectedIndex();
    if(index>=0&&index<static_cast<int>(gCharts.size())) {
        const auto& chart=gCharts[index];
        frame.song=lr2SongData(chart);
        frame.songSelected=true;
        frame.difficulty=chart.difficulty;
        if(const auto level=bms::numericPlayLevel(chart))frame.level=static_cast<int>(std::clamp(double(*level),0.,9999.));
        frame.banner=chart.banner;
        frame.song.numbers.noteCount=static_cast<int>(bms::judgementNoteCount(chart));
        frame.song.numbers.minBpm=frame.song.numbers.maxBpm=chart.initialBpm;
        for(const auto& tempo:chart.tempos) {
            frame.song.numbers.minBpm=std::min(frame.song.numbers.minBpm,tempo.bpm);
            frame.song.numbers.maxBpm=std::max(frame.song.numbers.maxBpm,tempo.bpm);
        }
        if(const auto* record=playRecordForChart(index)) {
            frame.song.numbers.maxCombo=static_cast<int>(record->maxCombo);
            frame.record=L"BEST "+std::to_wstring(record->bestAccuracyScore)+L"  "+
                std::wstring(ResultScore::rankForScore(record->bestAccuracyScore))+L"  MAX COMBO "+std::to_wstring(record->maxCombo);
        }
    }
    frame.selectionAge=std::max(0.,std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-gBrowseSelectedAt).count());
    const int count=ListView_GetItemCount(gList);
    const int selected=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    if(count<=0||selected<0)return frame;
    const auto& groups=gSongSelection.groups();
    for(int slot=0;slot<maxSelectBars;++slot) {
        const auto bar=scene.selectBar(slot,width,height);
        if(!bar||bar->y>=height||bar->y+bar->height<=0||bar->x>=width||bar->x+bar->width<=0)continue;
        const int row=wrapSongListRow(selected+slot-scene.selectCenter(),count);
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item))continue;
        auto& visual=frame.rows[slot];
        const auto group=static_cast<int>(item.lParam);
        if(group>=0&&group<static_cast<int>(groups.size())&&!groups[group].chartIndices.empty()) {
            const auto& charts=groups[group];
            const auto chartIndex=charts.chartIndices[std::min(charts.selectedVariant,charts.chartIndices.size()-1)];
            if(chartIndex>=gCharts.size())continue;
            const auto& chart=gCharts[chartIndex];
            visual.title=chart.title+(chart.subtitle.empty()?L"":L" "+chart.subtitle);
            visual.level=chart.playLevel;
            if(const auto* record=playRecordForChart(chartIndex))visual.lamp=record->cleared?3:1;
        } else {
            wchar_t label[1024]{};
            ListView_GetItemText(gList,row,1,label,1024);
            visual.title=label;visual.body=1;
            if(slot==scene.selectCenter()&&!frame.songSelected) {
                frame.song.songText[0]=visual.title;
                frame.song.songText[2]=visual.title;
            }
        }
    }
    return frame;
}

bool presentLr2Select(int width,int height) {
    using namespace sevenmania::skin::lr2;
    if(gLr2SelectFile.empty())return false;
    if(gPlaying||gShowingResult||gLoading||gStartupSplash||gSongInfoVisible||gSettingsWindow||
       !gList||!gBackBufferPixels||width<=0||height<=0||!gCompositionEnabled) {
        if(gLr2SelectActive) {
            gLr2SelectActive=false;
            gLr2SelectScene->releaseDevice();
            gCompositionPresenter.reset();
        }
        return false;
    }
    static bool attempted=false;
    static auto started=std::chrono::steady_clock::now();
    if(!attempted) {
        attempted=true;
        Options options;
        options.screen=ScreenType::Select;
        options.initialOptions={{0,false},{3,false},{21,false},{22,false},{23,false},{24,false},{25,false},{26,false},
            {30,true},{31,false},{40,false},{41,true},{46,false},{50,true},{51,false},{52,true},{53,false}};
        gLr2SelectScene=loadLr2Screen(gLr2SelectFile,options,{});
    }
    if(!gLr2SelectScene)return false;
    if(!gLr2SelectActive)started=std::chrono::steady_clock::now();
    auto frame=captureLr2Select(*gLr2SelectScene,width,height);
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    gLr2SelectActive=presentLr2Screen(*gLr2SelectScene,elapsed,width,height,false,&frame);
    if(!gLr2SelectActive) {
        gLr2SelectScene.reset();
        gCompositionPresenter.reset();
    }
    return gLr2SelectActive;
}

bool lr2SelectInput(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if(!gLr2SelectActive||!gLr2SelectScene||gLoading||gPlaying||gShowingResult||gSongInfoVisible||gSettingsWindow)return false;
    if(message==WM_MOUSEWHEEL) {
        gSongListWheelRemainder+=GET_WHEEL_DELTA_WPARAM(wParam);
        const int notches=gSongListWheelRemainder/WHEEL_DELTA;
        gSongListWheelRemainder%=WHEEL_DELTA;
        if(notches)navigateSongList(notches>0?-1:1,std::abs(notches));
        return true;
    }
    if(message!=WM_LBUTTONDOWN&&message!=WM_LBUTTONDBLCLK)return false;
    POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
    if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
    const int count=ListView_GetItemCount(gList),current=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    if(count<=0||current<0)return false;
    for(int slot=0;slot<sevenmania::skin::lr2::maxSelectBars;++slot) {
        const auto bar=gLr2SelectScene->selectBar(slot,gWindowWidth,gWindowHeight);
        if(!bar||!bar->clickable||point.x<bar->x||point.x>=bar->x+bar->width||
           point.y<bar->y||point.y>=bar->y+bar->height)continue;
        SetFocus(gList);
        if(message==WM_LBUTTONDBLCLK)beginSelectedChart();
        else {
            const auto row=static_cast<std::int64_t>(current)+slot-gLr2SelectScene->selectCenter();
            selectSongListRow(wrapSongListRow(row,count),row);
            InvalidateRect(gWindow,nullptr,FALSE);
        }
        return true;
    }
    return window==gList;
}
