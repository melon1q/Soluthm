// The native list remains the navigation and accessibility model.
bool gLr2SelectActive{};
int gLr2SelectPanel{};
using Lr2SelectClock=std::chrono::steady_clock;
std::array<Lr2SelectClock::time_point,6> gLr2PanelOpened{},gLr2PanelClosed{};
std::optional<sevenmania::skin::lr2::SelectControl> gLr2SliderDrag;
bool gLr2SliderVolumeChanged{};

constexpr std::array<int,3> lr2VolumeChannels{0,2,1}; // LR2 master, keys, BGM.

void finishLr2SliderDrag() {
    if(!gLr2SliderDrag)return;
    gLr2SliderDrag.reset();
    if(gLr2SliderVolumeChanged) {
        gLr2SliderVolumeChanged=false;
        saveDisplaySettings();
    }
    if(GetCapture()==gWindow)ReleaseCapture();
}

void resetLr2SelectControls() {
    finishLr2SliderDrag();
    gLr2SelectPanel=0;
    gLr2PanelOpened={};
    gLr2PanelClosed={};
}

// Song-select state the skin's IF blocks see at load time.
std::map<int,bool> lr2SelectLoadOptions() {
    return {{0,false},{3,false},{21,false},{22,false},{23,false},{24,false},{25,false},{26,false},
        {30,true},{31,false},{40,false},{41,true},{46,false},{50,true},{51,false},{52,true},{53,false}};
}

bool postSetting(int id, int value);

// LR2's gauge button cells: groove, survival, death, easy, p-attack, g-attack.
int lr2GaugeCell() {
    return gGrooveGaugeMode==GrooveGaugeMode::Hard?1:gGrooveGaugeMode==GrooveGaugeMode::Easy?3:0;
}

// LR2 lamps: 0 not played, 1 failed, 2 easy, 3 normal, 4 hard, 5 full combo.
// A clear whose gauge is unknown counts as normal.
int lr2ClearLamp(const PlayRecord* record) {
    if(!record||(!record->played&&!record->cleared))return 0;
    if(record->bestKnownClear) {
        constexpr std::array<int,9> lamps{1,2,2,3,4,4,5,5,5}; // Indexed by RecordClearLamp.
        return lamps[std::min<std::size_t>(static_cast<std::size_t>(record->bestKnownClear->lamp),lamps.size()-1)];
    }
    return record->cleared?3:1;
}

// Notes the record's EX score is out of: the count saved with the record, else (older records) the
// chart's when its notes are loaded. Library rows may hold only metadata, and the bars ask every frame,
// so the notes are scanned only for an older record with an EX score. 0 when unknown.
int lr2RecordNotes(const PlayRecord* record,const bms::Chart& chart) {
    if(!record)return 0;
    if(record->noteCount)return *record->noteCount;
    if(!record->bestExScore)return 0;
    return static_cast<int>(std::min<std::size_t>(bms::judgementNoteCount(chart),INT32_MAX));
}

// Bar rank: 0 without a score, then 1 F up to 8 AAA in ninths of the maximum EX score, as LR2 ranks it.
// A record saved before EX scores were kept (or without a known note count) falls back to the
// accuracy score's share of its maximum.
int lr2BarRank(const PlayRecord* record,int notes) {
    if(!record||!record->played)return 0;
    int rank=1;
    if(record->bestExScore&&notes>0&&*record->bestExScore<=2LL*notes)
        return sevenmania::skin::lr2::exScoreRank(*record->bestExScore,notes);
    if(record->bestAccuracyScore<=0)return 0;
    for(const int bound:{6,9,12,15,18,21,24})
        if(27LL*record->bestAccuracyScore>=bound*1'000'000LL)++rank;
    return rank;
}

// The selected chart's best record for the record numbers.
sevenmania::skin::lr2::SelectRecord lr2SelectRecord(const PlayRecord* record,int notes) {
    sevenmania::skin::lr2::SelectRecord out;
    out.noteCount=notes;
    if(!record||!record->played)return out;
    // A score or count beyond the chart's notes belongs to a different version of the chart.
    const auto fits=[notes](const std::optional<int>& value,long long limit) {
        return value&&(notes<=0||*value<=limit)?value:std::nullopt;
    };
    out.exScore=fits(record->bestExScore,2LL*notes);
    out.missCount=fits(record->minMissCount,notes);
    out.playCount=record->playCount;
    out.clearCount=record->clearCount;
    out.maxCombo=static_cast<int>(std::min<unsigned>(record->maxCombo,INT32_MAX));
    if(record->bestJudgements) {
        long long total=0;
        for(const int count:*record->bestJudgements)total+=count;
        if(notes<=0||total<=notes)out.judgements=record->bestJudgements;
    }
    return out;
}

int lr2ChartLevel(const bms::Chart& chart) {
    const auto level=bms::numericPlayLevel(chart);
    return level?static_cast<int>(std::clamp(double(*level),0.,9999.)):-1;
}

// Rows the list still has to travel after the selection moved, for the bar slide.
float lr2SelectScroll(int selected,int count) {
    constexpr double slideMilliseconds=120;
    static int lastSelected=-1,lastCount=0;
    static float from=0;
    static Lr2SelectClock::time_point moved{};
    const auto now=Lr2SelectClock::now();
    const auto remaining=[&] {
        const double age=std::chrono::duration<double,std::milli>(now-moved).count();
        return moved==Lr2SelectClock::time_point{}||age>=slideMilliseconds?0.f:from*float(1-age/slideMilliseconds);
    };
    if(count!=lastCount||lastSelected<0||selected<0) {
        // A different list, not a move within it.
        from=0;moved={};
    } else if(selected!=lastSelected) {
        int delta=selected-lastSelected;
        if(delta>count/2)delta-=count;
        else if(delta<-count/2)delta+=count;
        from=std::clamp(remaining()+float(delta),-1.f,1.f);
        moved=now;
    }
    lastSelected=selected;lastCount=count;
    return remaining();
}

sevenmania::skin::lr2::SelectFrame captureLr2Select(const sevenmania::skin::lr2::PreviewScene& scene,int width,int height) {
    using namespace sevenmania::skin::lr2;
    SelectFrame frame;
    const int index=selectedIndex();
    if(index>=0&&index<static_cast<int>(gCharts.size())) {
        const auto& chart=gCharts[index];
        frame.song=lr2SongData(chart);
        frame.songSelected=true;
        frame.difficulty=chart.difficulty;
        frame.level=lr2ChartLevel(chart);
        frame.banner=chart.banner;
        constexpr std::array<int,7> keyCounts{0,5,7,10,14,9,0}; // Indexed by bms::ChartMode.
        frame.keys=keyCounts[std::min<std::size_t>(static_cast<std::size_t>(chart.mode),keyCounts.size()-1)];
        frame.judgeRank=chart.rankDefaulted?-1:chart.rank;
        frame.hasBga=!chart.bga.empty()||!chart.fallbackVideo.empty();
        // Scanning the notes is too slow to repeat every frame; the answer only changes with the selection.
        static const bms::Chart* scanned=nullptr;
        static std::size_t scannedNotes=0;
        static bool scannedLongNotes=false;
        if(scanned!=&chart||scannedNotes!=chart.notes.size()) {
            scanned=&chart;
            scannedNotes=chart.notes.size();
            scannedLongNotes=std::any_of(chart.notes.begin(),chart.notes.end(),[](const auto& note){return note.longNote();});
        }
        frame.hasLongNotes=scannedLongNotes;
        frame.song.numbers.noteCount=static_cast<int>(bms::judgementNoteCount(chart));
        frame.song.numbers.minBpm=frame.song.numbers.maxBpm=chart.initialBpm;
        for(const auto& tempo:chart.tempos) {
            frame.song.numbers.minBpm=std::min(frame.song.numbers.minBpm,tempo.bpm);
            frame.song.numbers.maxBpm=std::max(frame.song.numbers.maxBpm,tempo.bpm);
        }
        frame.bpmChange=frame.song.numbers.minBpm!=frame.song.numbers.maxBpm;
        if(const auto* record=playRecordForChart(index)) {
            const int notes=lr2RecordNotes(record,chart);
            frame.clearLamp=lr2ClearLamp(record);
            frame.rank=lr2BarRank(record,notes);
            frame.song.numbers.maxCombo=static_cast<int>(record->maxCombo);
            frame.record=lr2SelectRecord(record,notes);
        }
    }
    const auto now=Lr2SelectClock::now();
    const auto age=[now](Lr2SelectClock::time_point started) {
        return started==Lr2SelectClock::time_point{}?-1.:
            std::chrono::duration<double,std::milli>(now-started).count();
    };
    frame.selectionAge=std::max(0.,age(gBrowseSelectedAt));
    frame.panel=gLr2SelectPanel;
    for(std::size_t panel=0;panel<frame.panelOn.size();++panel) {
        frame.panelOn[panel]=age(gLr2PanelOpened[panel]);
        frame.panelOff[panel]=age(gLr2PanelClosed[panel]);
    }
    constexpr std::array<int,6> keyCells{2,1,4,3,5,0}; // Same order as KeyModeFilter.
    frame.keyMode=keyCells[static_cast<std::size_t>(gKeyModeFilter)];
    frame.gaugeCell=lr2GaugeCell();
    for(std::size_t i=0;i<lr2VolumeChannels.size();++i)frame.volumes[i]=gVolumes[lr2VolumeChannels[i]]/100.f;
    const int count=ListView_GetItemCount(gList);
    const int selected=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    frame.canScroll=count>1;
    frame.scroll=lr2SelectScroll(selected,count);
    POINT cursor{};
    RECT client{};
    if(GetForegroundWindow()==gWindow&&GetCursorPos(&cursor)&&ScreenToClient(gWindow,&cursor)&&
       GetClientRect(gWindow,&client)&&PtInRect(&client,cursor)) {
        frame.mouseX=float(cursor.x);frame.mouseY=float(cursor.y);
    }
    if(count>1&&selected>=0)frame.listPosition=float(selected)/(count-1);
    if(count<=0||selected<0)return frame;
    const auto& groups=gSongSelection.groups();
    if(const int group=selectedGroupIndex();frame.songSelected&&group>=0&&group<static_cast<int>(groups.size())) {
        for(const auto chartIndex:groups[static_cast<std::size_t>(group)].chartIndices) {
            if(chartIndex>=gCharts.size())continue;
            const auto& sibling=gCharts[chartIndex];
            if(sibling.difficulty<1||sibling.difficulty>5)continue;
            const auto difficulty=static_cast<std::size_t>(sibling.difficulty-1);
            if(!frame.folderCharts[difficulty]++)frame.folderLevels[difficulty]=lr2ChartLevel(sibling);
        }
    }
    // Slots nearest the cursor claim their row first, so a list shorter than the bar column is drawn
    // once instead of the same rows cycling through every remaining bar.
    std::array<int,maxSelectBars> slots{};
    for(int slot=0;slot<maxSelectBars;++slot)slots[slot]=slot;
    std::stable_sort(slots.begin(),slots.end(),[center=scene.selectCenter()](int a,int b) {
        return std::abs(a-center)<std::abs(b-center);
    });
    std::vector<bool> shown(static_cast<std::size_t>(count));
    for(const int slot:slots) {
        const auto bar=scene.selectBar(slot,width,height);
        if(!bar)continue;
        const int row=wrapSongListRow(selected+slot-scene.selectCenter(),count);
        if(row<0||row>=count||shown[static_cast<std::size_t>(row)])continue;
        shown[static_cast<std::size_t>(row)]=true;
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item))continue;
        auto& visual=frame.rows[slot];
        visual.row=row;
        const auto group=static_cast<int>(item.lParam);
        if(group>=0&&group<static_cast<int>(groups.size())&&!groups[group].chartIndices.empty()) {
            const auto& charts=groups[group];
            const auto chartIndex=charts.chartIndices[std::min(charts.selectedVariant,charts.chartIndices.size()-1)];
            if(chartIndex>=gCharts.size())continue;
            const auto& chart=gCharts[chartIndex];
            visual.title=chart.title+(chart.subtitle.empty()?L"":L" "+chart.subtitle);
            visual.level=chart.playLevel;
            visual.difficulty=chart.difficulty;
            visual.levelValue=lr2ChartLevel(chart);
            const auto* record=playRecordForChart(chartIndex);
            visual.lamp=lr2ClearLamp(record);
            visual.rank=lr2BarRank(record,lr2RecordNotes(record,chart));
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
        gLr2SelectGpuFailed=false;
        if(gLr2SelectActive) {
            gLr2SelectActive=false;
            resetLr2SelectControls();
            gLr2SelectScene->releaseDevice();
            gCompositionPresenter.reset();
        }
        return false;
    }
    if(gLr2SelectGpuFailed)return false;
    static auto started=std::chrono::steady_clock::now();
    if(!gLr2SelectAttempted) {
        gLr2SelectAttempted=true;
        Options options;
        options.screen=ScreenType::Select;
        options.initialOptions=lr2SelectLoadOptions();
        gLr2SelectScene=loadLr2Screen(gLr2SelectFile,options,{});
    }
    if(!gLr2SelectScene)return false;
    if(!gLr2SelectActive)started=std::chrono::steady_clock::now();
    auto frame=captureLr2Select(*gLr2SelectScene,width,height);
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    gLr2SelectActive=presentLr2Screen(*gLr2SelectScene,elapsed,width,height,&frame);
    if(!gLr2SelectActive) {
        resetLr2SelectControls();
        gLr2SelectScene->releaseDevice();
        gLr2SelectGpuFailed=true;
        reportLr2Failure(ScreenType::Select,gLr2SelectFile,L"GPU 출력 실패");
        gCompositionPresenter.reset();
    } else {
        gLr2RuntimeErrors[static_cast<std::size_t>(ScreenType::Select)].clear();
    }
    return gLr2SelectActive;
}

void updateLr2Slider(const sevenmania::skin::lr2::SelectControl& control,POINT point) {
    const float value=control.sliderPosition(float(point.x),float(point.y));
    if(control.slider==1) {
        const int count=ListView_GetItemCount(gList);
        if(count<=1)return;
        const int row=static_cast<int>(std::lround(double(value)*(count-1)));
        if(row!=ListView_GetNextItem(gList,-1,LVNI_SELECTED))selectSongListRow(row,row,false);
    } else {
        const int channel=lr2VolumeChannels[control.slider-17];
        const int percent=static_cast<int>(std::lround(value*100.f));
        if(gVolumes[channel]==percent)return;
        gVolumes[channel]=percent;
        gAudio.setVolumes(gVolumes[0],gVolumes[1],gVolumes[2],gVolumes[3]);
        gLr2SliderVolumeChanged=true;
    }
    InvalidateRect(gWindow,nullptr,FALSE);
}

bool lr2SelectInput(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if(gLr2SliderDrag&&(message==WM_CAPTURECHANGED||message==WM_CANCELMODE)) {
        finishLr2SliderDrag();
        return false;
    }
    if(!gLr2SelectActive||!gLr2SelectScene||gLoading||gPlaying||gShowingResult||gSongInfoVisible||gSettingsWindow)return false;
    if(message==WM_MOUSEWHEEL) {
        gSongListWheelRemainder+=GET_WHEEL_DELTA_WPARAM(wParam);
        const int notches=gSongListWheelRemainder/WHEEL_DELTA;
        gSongListWheelRemainder%=WHEEL_DELTA;
        if(notches)navigateSongList(notches>0?-1:1,std::abs(notches));
        return true;
    }
    const bool press=message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK;
    if(!press&&(!gLr2SliderDrag||(message!=WM_MOUSEMOVE&&message!=WM_LBUTTONUP)))return false;
    POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
    if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
    if(!press) {
        updateLr2Slider(*gLr2SliderDrag,point);
        if(message==WM_LBUTTONUP)finishLr2SliderDrag();
        return true;
    }
    if(const auto control=gLr2SelectScene->selectControlAt(float(point.x),float(point.y))) {
        SetFocus(gList);
        if(control->row>=0) {
            if(selectSongListRow(control->row,control->row)) {
                if(message==WM_LBUTTONDBLCLK)beginSelectedChart();
                else InvalidateRect(gWindow,nullptr,FALSE);
            }
        } else if(control->slider) {
            SetCapture(gWindow);
            gLr2SliderDrag=control;
            updateLr2Slider(*control,point);
            if(GetCapture()!=gWindow)finishLr2SliderDrag();
        } else if(message==WM_LBUTTONDOWN) {
            const int id=control->button;
            if(id>=1&&id<=6) {
                const auto now=Lr2SelectClock::now();
                const int old=gLr2SelectPanel;
                if(old) {
                    gLr2PanelOpened[old-1]={};
                    gLr2PanelClosed[old-1]=now;
                }
                gLr2SelectPanel=old==id?0:id;
                if(gLr2SelectPanel) {
                    gLr2PanelClosed[id-1]={};
                    gLr2PanelOpened[id-1]=now;
                }
            } else if(id==11)cycleKeyModeFilter(control->increment(float(point.x),float(point.y)));
            else if(id==12)toggleSongSort();
            else if(id==40) {
                // Same order as LR2 shows them, limited to the gauges this player has.
                const int next=gGrooveGaugeMode==GrooveGaugeMode::Normal?static_cast<int>(GrooveGaugeMode::Hard):
                    gGrooveGaugeMode==GrooveGaugeMode::Hard?static_cast<int>(GrooveGaugeMode::Easy):static_cast<int>(GrooveGaugeMode::Normal);
                postSetting(ID_GROOVE_GAUGE,next);
            }
            else if(id==15)beginSelectedChart();
            InvalidateRect(gWindow,nullptr,FALSE);
        }
        return true;
    }
    return window==gList;
}
