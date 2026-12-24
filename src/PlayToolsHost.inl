// Playing the current list one chart after another (F10) and a chart given on the command line.
// The play tools settings are in PlayToolsSettings.inl.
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
        }catch(...){uiMessageBox(gWindow,L"채보를 해석하거나 재생할 수 없습니다.",file.c_str(),MB_ICONERROR);}
    }else if(gQueueRunning){
        if(gContinuous.empty()){gQueueRunning=false;return;}
        auto path=std::move(gContinuous.back());gContinuous.pop_back();
        auto it=std::find_if(gCharts.begin(),gCharts.end(),[&](auto& c){return c.path==path;});
        if(it!=gCharts.end())beginSelectedChart(false,true,{},int(it-gCharts.begin()));
    }
}
