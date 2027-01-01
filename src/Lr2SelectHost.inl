// The skin selector inside a select skin's panel, SkinSelectScreen.inl likewise.
void fillLr2SkinSelector(soluthm::skin::lr2::SelectFrame& frame,int visibleRows);
void pressLr2SkinSelector(int id,bool increment);
void scrollLr2SkinSelector(float position);
void applyPendingLr2SelectSkin();
// The native list remains the navigation and accessibility model.
bool gLr2SelectActive{};
// The selector can change the saved path while the current skin still owns its panel.
std::filesystem::path gLr2SelectRuntimeFile;
bool gLr2SelectSkinPending{};
int gLr2SelectPanel{};
using Lr2SelectClock=std::chrono::steady_clock;
std::array<Lr2SelectClock::time_point,6> gLr2PanelOpened{},gLr2PanelClosed{};
// When the LR2 select scene last came on screen (its timer 0); #STARTINPUT counts from here.
Lr2SelectClock::time_point gLr2SelectShownAt{};
std::optional<soluthm::skin::lr2::SelectControl> gLr2SliderDrag;
std::optional<soluthm::skin::BeatorajaSelectControl> gBeatorajaSelectDrag;
bool gLr2SliderChanged{}; // A volume or EFFECTS panel drag to save when it ends.

constexpr std::array<int,3> lr2VolumeChannels{0,2,1}; // LR2 master, keys, BGM.
// When each LR2 key (1P 0-9, 2P 10-19) went down on the select screen, and its virtual key.
std::array<Lr2SelectClock::time_point,20> gLr2KeyDown{};
std::array<UINT,20> gLr2KeyVk{};

void finishLr2SliderDrag() {
    if(!gLr2SliderDrag&&!gBeatorajaSelectDrag)return;
    gLr2SliderDrag.reset();
    gBeatorajaSelectDrag.reset();
    if(gLr2SliderChanged) {
        gLr2SliderChanged=false;
        saveDisplaySettings();
    }
    if(GetCapture()==gWindow)ReleaseCapture();
}

void resetLr2SelectControls() {
    finishLr2SliderDrag();
    gLr2SelectPanel=0;
    gLr2PanelOpened={};
    gLr2PanelClosed={};
    gLr2KeyDown={};
    gLr2SearchEditing=false;
}

// The LR2 key a lane key stands for: the 7KEY lanes are 1P scratch and keys 1-7, the 14KEY 2P lanes
// are 2P 10-17. -1 for any other key.
int lr2SelectKey(WPARAM key,LPARAM detail) {
    key=bms::physicalKey(key,detail);
    for(int lane=0;lane<8;++lane)if(bms::laneKeyFor(gKeyProfiles,bms::ChartMode::SevenKey,lane)==key||(key&&bms::scratchBKeyFor(gKeyProfiles,bms::ChartMode::SevenKey,lane)==key))return lane;
    for(int lane=8;lane<16;++lane)if(bms::laneKeyFor(gKeyProfiles,bms::ChartMode::FourteenKey,lane)==key||(key&&bms::scratchBKeyFor(gKeyProfiles,bms::ChartMode::FourteenKey,lane)==key))return lane+2;
    return -1;
}

// [LR2Skin] ScoreGraph, which LR2 play skins read for options 38/39; read once and kept here.
bool lr2ScoreGraph(std::optional<bool> set=std::nullopt) {
    static std::optional<bool> shown;
    if(set) {
        shown=*set;
        WritePrivateProfileStringW(L"LR2Skin",L"ScoreGraph",*set?L"1":L"0",gSettingsFile.c_str());
    }
    if(!shown)shown=GetPrivateProfileIntW(L"LR2Skin",L"ScoreGraph",1,gSettingsFile.c_str())!=0;
    return *shown;
}

// [LR2Skin] BgaExtend: BGA SIZE (button 73), options 30/31. The skin places the BGA for each.
bool lr2BgaExtend(std::optional<bool> set=std::nullopt) {
    static std::optional<bool> extend;
    if(set) {
        extend=*set;
        WritePrivateProfileStringW(L"LR2Skin",L"BgaExtend",*set?L"1":L"0",gSettingsFile.c_str());
    }
    if(!extend)extend=GetPrivateProfileIntW(L"LR2Skin",L"BgaExtend",0,gSettingsFile.c_str())!=0;
    return *extend;
}

// Gauge cell (0 groove, 1 survival, 3 easy) of the chart's best known clear, or -1.
int lr2BestGauge(const PlayRecord* record) {
    if(!record||!record->bestKnownClear)return -1;
    switch(record->bestKnownClear->lamp) {
        case RecordClearLamp::AssistEasy: case RecordClearLamp::Easy: return 3;
        case RecordClearLamp::Normal: return 0;
        case RecordClearLamp::Hard: case RecordClearLamp::ExHard: return 1;
        default: return -1; // A full combo does not tell the gauge.
    }
}

// Song-select state the skin's IF blocks see at load time.
// 46/47: the difficulty filter is enabled/disabled, an LR2 setup option. Soluthm always has the filter
// (button 10), so 46 is on; the default theme puts its difficulty level panel in "#IF ... 46".
std::map<int,bool> lr2SelectLoadOptions() {
    return {{0,false},{3,false},{21,false},{22,false},{23,false},{24,false},{25,false},{26,false},
        {30,true},{31,false},{40,false},{41,true},{46,true},{47,false},{50,true},{51,false},{52,true},{53,false}};
}

bool postSetting(int id, int value);
void toggleSelectedFavorite(); // Main.cpp
void cycleSelectedFavorite(bool forward); // Main.cpp

// LR2's gauge button cells: groove, survival, death, easy, p-attack, g-attack.
constexpr std::array lr2GaugeOrder{GrooveGaugeMode::Normal,GrooveGaugeMode::Hard,GrooveGaugeMode::Death,
    GrooveGaugeMode::Easy,GrooveGaugeMode::PAttack,GrooveGaugeMode::GAttack};
// The skin has six cells; the beatoraja gauges show as the nearest one (ASSIST EASY as easy, EX-HARD as survival, HAZARD as death).
int lr2GaugeCell(GrooveGaugeMode mode) {
    if(mode==GrooveGaugeMode::AssistEasy)mode=GrooveGaugeMode::Easy;
    else if(mode==GrooveGaugeMode::ExHard)mode=GrooveGaugeMode::Hard;
    else if(mode==GrooveGaugeMode::Hazard)mode=GrooveGaugeMode::Death;
    const auto at=std::find(lr2GaugeOrder.begin(),lr2GaugeOrder.end(),mode);
    return at==lr2GaugeOrder.end()?0:static_cast<int>(at-lr2GaugeOrder.begin());
}

// LR2 lamps: 0 not played, 1 failed, 2 easy, 3 normal, 4 hard, 5 full combo.
// A clear whose gauge is unknown counts as normal.



// Notes the record's EX score is out of: the count saved with the record, else (older records) the
// chart's, kept with a library row's metadata. The bars ask every frame, so it is read only for an
// older record with an EX score. 0 when unknown.
int lr2RecordNotes(const PlayRecord* record, size_t chartIndex) {
    if(!record)return 0;
    if(record->noteCount)return *record->noteCount;
    if(!record->bestExScore)return 0;
    return lr2ChartSummary(chartIndex).judgementNotes;
}

// Bar rank: 0 without a score, then 1 F up to 8 AAA in ninths of the maximum EX score, as LR2 ranks it.
// A record saved before EX scores were kept (or without a known note count) falls back to the
// accuracy score's share of its maximum.
int lr2BarRank(const PlayRecord* record,int notes) {
    if(!record||!record->played)return 0;
    int rank=1;
    if(record->bestExScore&&notes>0&&*record->bestExScore<=2LL*notes)
        return soluthm::skin::lr2::exScoreRank(*record->bestExScore,notes);
    if(record->bestAccuracyScore<=0)return 0;
    for(const int bound:{6,9,12,15,18,21,24})
        if(27LL*record->bestAccuracyScore>=bound*1'000'000LL)++rank;
    return rank;
}

// The selected chart's best record for the record numbers.
soluthm::skin::lr2::SelectRecord lr2SelectRecord(const PlayRecord* record,int notes) {
    soluthm::skin::lr2::SelectRecord out;
    out.noteCount=notes;
    if(!record||!record->played)return out;
    // A score or count beyond the chart's notes belongs to a different version of the chart.
    const auto fits=[notes](const std::optional<int>& value,long long limit) {
        return value&&(notes<=0||*value<=limit)?value:std::nullopt;
    };
    out.exScore=fits(record->bestExScore,2LL*notes);
    out.missCount=fits(record->minMissCount,notes);
    if(record->bestAccuracyScore>0)out.points=static_cast<int>(record->bestAccuracyScore/5); // as result number 120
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

void fillLr2PlayChartState(soluthm::skin::lr2::PlayFrame& frame,const bms::Chart& chart) {
    std::error_code error;
    frame.stageFile=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,error);
    // The parser hands the stage file to finishImage when the chart has no back picture of its own.
    frame.backBmp=!chart.finishImage.empty()&&chart.finishImage!=chart.titleImage&&
        std::filesystem::is_regular_file(chart.finishImage,error);
    frame.judgeRank=chart.rankDefaulted?-1:chart.rank;
    frame.playLevel=lr2ChartLevel(chart);
    frame.noteCount=static_cast<int>(bms::judgementNoteCount(chart));
    frame.judgeTiming=gTimingOffsets.judgeMs;
    frame.gaugeCell=lr2GaugeCell(playGaugeMode()); // A replay plays on the gauge it was recorded with.
    // What this play uses, decided before the skin loads: a replay, a retry and a course can all differ
    // from the settings.
    frame.laneOption=static_cast<int>(gPlayLaneOption);
    frame.laneOption2P=static_cast<int>(gPlayLaneOption2P);
    frame.autoScratch=gPlayAutoScratch1P;frame.autoScratch2P=gPlayAutoScratch2P;
    frame.stage=lr2StageOption();
    frame.courseKind=lr2CourseKind();
    frame.hiSpeedFix=static_cast<int>(gHiSpeedFix);
    frame.targetKind=static_cast<int>(gTargetKind);
    if(gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())) {
        const auto index=static_cast<std::size_t>(gActiveChartIndex);
        frame.folderLevels=lr2FolderLevels(index);
        const auto* record=playRecordForChart(index);
        frame.clearLamp=lr2ClearLamp(record);
        const auto best=lr2SelectRecord(record,frame.noteCount);
        frame.playCount=best.playCount;
        frame.recordJudgements=best.judgements;
        if(record&&record->played&&record->bestExScore&&*record->bestExScore<=2LL*frame.noteCount)
            frame.bestExScore=static_cast<int>(*record->bestExScore);
    }
    frame.targetExScore=currentTargetExScore(frame.bestExScore,frame.noteCount);
}

soluthm::skin::lr2::ScreenData lr2PlayScreenData(const bms::Chart& chart) {
    auto data=lr2SongData(chart);
    std::error_code error;
    if(!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,error))data.stageImage=chart.titleImage;
    if(!chart.finishImage.empty()&&chart.finishImage!=chart.titleImage&&
       std::filesystem::is_regular_file(chart.finishImage,error))data.backImage=chart.finishImage;
    soluthm::skin::lr2::SelectFrame labels;
    labels.targetKind=static_cast<int>(gTargetKind);
    data.targetName=labels.optionText(1);
    return data;
}

// The LR2 bar body (SRC_BAR_BODY index) of a list row that is not a song: 0 song, 1 folder, 2 custom
// folder, 4 rival folder, 5 random select, 6 course folder, 8 course. Mapped as beatoraja does with
// skins such as WMIX: difficulty tables, their levels, ALL SONGS and FAVORITE are custom folders, the
// course folders are course folders, and SETTINGS takes the rival folder's colour so it stands apart.
int lr2FolderBarBody(int id) {
    if(bms::ui::isRandomSelectRow(id))return 5;            // random selection commands
    if(id<=bms::ui::settingsItemRowBase)return 0;           // a setting: the song bar, with its value as the level
    if(id==bms::ui::settingsRowId)return 4;
    if(id<bms::ui::settingsRowId)return 1;                 // the SETTINGS categories
    if(id==favoriteFolderId||id==ignoreFolderId||id==-2||isFilterFolderId(id)||isHistoryFolderId(id)||isGoalFolderId(id))return 2;
    if(id<=courseFolderBase)return 6;                      // COURSE and the class courses
    if(id<=courseRowBase)return 8;                         // one course
    if(id<=tableRowBase)return 2;                          // a difficulty table and its levels
    return 1;                                              // UP and the song folders
}

const bms::course::Course* selectCourseAt(int row) {
    LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
    if(!ListView_GetItem(gList,&item)||item.lParam>courseRowBase||item.lParam<=courseFolderBase)return nullptr;
    const int code=courseRowBase-static_cast<int>(item.lParam);
    return tableCourse(code/courseCodeStride,code%courseCodeStride);
}

// A highlighted course row: the stages the skin's course view shows.
void fillLr2CourseRow(soluthm::skin::lr2::SelectFrame& frame,int row) {
    const auto* course=selectCourseAt(row);
    if(!course)return;
    const auto charts=bms::course::resolve(*course,gCourseLibrary);
    frame.courseRow=true;
    frame.courseKind=soluthm::skin::lr2::courseKindOption(true,bms::course::constraintsOf(*course).grade,survivalGauge(gGrooveGaugeMode));
    frame.courseStageCount=static_cast<int>(charts.size());
    for(std::size_t i=0;i<charts.size()&&i<frame.courseStages.size();++i) {
        if(charts[i]<0||charts[i]>=static_cast<int>(gCharts.size()))continue;
        const auto& chart=gCharts[static_cast<std::size_t>(charts[i])];
        frame.courseStages[i]={chart.difficulty,lr2ChartLevel(chart),chart.title,chart.subtitle};
    }
}

struct Lr2SelectRowCache {
    const soluthm::skin::lr2::PreviewScene* scene{};
    std::array<int,4> window{};
    std::shared_ptr<const soluthm::skin::lr2::SelectRows> rows;
} gLr2SelectRowCache;

std::shared_ptr<const soluthm::skin::lr2::SelectRows> captureLr2SelectRows(
    const soluthm::skin::lr2::PreviewScene& scene,int width,int height,int barCenterRow,int count) {
    using namespace soluthm::skin::lr2;
    auto& cache=gLr2SelectRowCache;
    const std::array window{width,height,barCenterRow,count};
    if(cache.scene==&scene&&cache.window==window&&cache.rows)return cache.rows;
    auto rows=std::make_shared<SelectRows>();
    // Nearest slots claim a row first. If two distances match, the left slot wins.
    const int center=scene.selectCenter();
    std::array<int,maxSelectBars> slots{};
    for(int slot=0;slot<maxSelectBars;++slot)slots[slot]=slot;
    std::sort(slots.begin(),slots.end(),[center](int a,int b){
        return std::pair{std::abs(a-center),a}<std::pair{std::abs(b-center),b};
    });
    std::array<bool,maxSelectBars> shown{};
    const auto& groups=gSongSelection.groups();
    for(const int slot:slots){
        if(!scene.selectBar(slot,width,height))continue;
        const int row=wrapSongListRow(static_cast<std::int64_t>(barCenterRow)+slot-center,count);
        if(row<0||row>=count)continue;
        // A slot range cannot wrap to the same row when the list is at least as long as the range.
        if(count<maxSelectBars&&std::exchange(shown[static_cast<std::size_t>(row)],true))continue;
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item))continue;
        auto& visual=(*rows)[slot];
        visual.row=row;
        const auto group=static_cast<int>(item.lParam);
        if(group>=0&&group<static_cast<int>(groups.size())&&!groups[group].chartIndices.empty()){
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
            visual.rank=lr2BarRank(record,lr2RecordNotes(record,chartIndex));
        }else{
            wchar_t label[1024]{};
            ListView_GetItemText(gList,row,1,label,1024);
            visual.title=item.lParam==bms::ui::customRandomSelectRowId?gCustomRandomTitle:label;
            const bool setting=item.lParam<=bms::ui::settingsItemRowBase;
            visual.body=lr2FolderBarBody(static_cast<int>(item.lParam));
            if(setting){
                auto parts=bms::ui::splitSettingRow(visual.title);
                visual.title=std::move(parts.title);visual.level=std::move(parts.value);visual.levelAtDigits=true;
            }
        }
    }
    cache={&scene,window,rows};
    return rows;
}

soluthm::skin::lr2::SelectFrame captureLr2Select(const soluthm::skin::lr2::PreviewScene& scene,int width,int height) {
    using namespace soluthm::skin::lr2;
    SelectFrame frame;
    frame.ir=*irSkinView();
    frame.playerName=displayPlayerName();
    const int index=selectedIndex();
    if(index>=0&&index<static_cast<int>(gCharts.size())) {
        const auto& chart=gCharts[index];
        frame.song=lr2SongData(chart);
        frame.songSelected=true;
        frame.difficulty=chart.difficulty;
        frame.level=lr2ChartLevel(chart);
        frame.levelText=chart.playLevel;
        frame.banner=chart.banner;
        frame.keys=lr2ChartKeys(chart.mode);
        frame.judgeRank=chart.rankDefaulted?-1:chart.rank;
        frame.hasBga=!chart.bga.empty()||!chart.fallbackVideo.empty();
        const auto& summary = lr2ChartSummary(index);
        frame.hasLongNotes = summary.hasLongNotes;
        frame.song.numbers.noteCount = summary.judgementNotes;
        frame.song.numbers.minBpm = summary.minBpm;
        frame.song.numbers.maxBpm = summary.maxBpm;
        frame.bpmChange=frame.song.numbers.minBpm!=frame.song.numbers.maxBpm;
        frame.hasReplay=replayStore().hasCachedReplay(chartRecordId(chart).key);
        frame.favorite=isFavoriteChart(chart);
        frame.ignored=isIgnoredChart(chart);
        if(const auto* record=playRecordForChart(index)) {
            const int notes=lr2RecordNotes(record,index);
            frame.clearLamp=lr2ClearLamp(record);
            frame.rank=lr2BarRank(record,notes);
            frame.song.numbers.maxCombo=static_cast<int>(record->maxCombo);
            frame.record=lr2SelectRecord(record,notes);
            frame.bestGauge=lr2BestGauge(record);
            // Lane option of the best clear; records from before the option count as OFF.
            frame.bestLaneOption=record->clearOptions?static_cast<int>(bms::laneOptionFromName(record->clearOptions->lane)):0;
        }
    }
    const auto now=Lr2SelectClock::now();
    const auto age=[now](Lr2SelectClock::time_point started) {
        return started==Lr2SelectClock::time_point{}?-1.:
            std::chrono::duration<double,std::milli>(now-started).count();
    };
    frame.selectionAge=std::max(0.,age(gBrowseSelectedAt));
    frame.fadeoutAge=age(gLr2SelectFadeAt);
    // Summed once per change of the records, not every frame.
    const auto& totals=gPlayRecordStore.totals();
    frame.totals={totals.playCount,totals.clearCount,totals.judgements,totals.playSeconds};
    frame.panel=gLr2SelectPanel;
    for(std::size_t panel=0;panel<frame.panelOn.size();++panel) {
        frame.panelOn[panel]=age(gLr2PanelOpened[panel]);
        frame.panelOff[panel]=age(gLr2PanelClosed[panel]);
    }
    constexpr std::array<int,bms::keyModeFilterCount> keyCells{2,1,4,3,5,0}; // Same order as KeyModeFilter; the modes LR2 lacks show ALL.
    frame.keyMode=keyCells[static_cast<std::size_t>(gKeyModeFilter)];
    frame.difficultyFilter=gDifficultyFilter;
    frame.sortMode=static_cast<int>(gSongSort)<5?static_cast<int>(gSongSort):2;
    frame.searchText=gSongSearch;
    frame.searchEditing=gLr2SearchEditing;
    frame.laneOption=static_cast<int>(gLaneOption);
    frame.laneOption2P=static_cast<int>(gLaneOption2P);
    frame.dpOption=static_cast<int>(gDpOption);
    frame.autoScratch=gAutoScratch;frame.autoScratch2P=gAutoScratch2P;
    frame.targetKind=static_cast<int>(gTargetKind);
    frame.targetRate=gDefaultTargetRate;
    frame.gaugeCell=lr2GaugeCell(gGrooveGaugeMode);
    frame.saveLamp=lr2SaveLamp(gGrooveGaugeMode);
    for(std::size_t i=0;i<lr2VolumeChannels.size();++i)frame.volumes[i]=gVolumes[lr2VolumeChannels[i]]/100.f;
    const auto equalizer=AudioEngine::equalizer();
    frame.equalizerOn=equalizer.enabled;
    frame.equalizerGains=equalizer.gains;
    const auto effector=AudioEngine::effector();
    for(std::size_t i=0;i<frame.effects.size();++i) {
        const auto& slot=effector.slots[i];
        frame.effects[i]={effector.enabled&&slot.on,slot.type,slot.target,slot.first,slot.second};
    }
    frame.pitchOn=gPitch.on;
    frame.pitchType=gPitch.type;
    frame.pitchSemitones=gPitch.semitones;
    frame.hiSpeed=gNoteSpeed;
    frame.judgeTiming=gTimingOffsets.judgeMs;
    frame.hiSpeedFix=static_cast<int>(gHiSpeedFix);
    frame.laneCover=gLaneCoverPercent;
    frame.laneHidden=gLaneHiddenPercent;
    frame.lift=gJudgeLineOffset<0;
    frame.autoJudge=gAutoJudgeMode;
    frame.screenMode=gScreenMode;
    frame.bgaEnabled=gBgaBrightness>0;
    frame.bgaAutoOnly=gBgaAutoOnly;
    frame.scoreGraph=lr2ScoreGraph();
    frame.bgaExtended=lr2BgaExtend();
    // A key released while another window had focus never sent its key-up.
    const bool foreground=GetForegroundWindow()==gWindow;
    for(std::size_t key=0;key<gLr2KeyDown.size();++key) {
        if(gLr2KeyDown[key]!=Lr2SelectClock::time_point{}&&(!foreground||!(GetAsyncKeyState(static_cast<int>(gLr2KeyVk[key]))&0x8000)))
            gLr2KeyDown[key]={};
        frame.keyOn[key]=age(gLr2KeyDown[key]);
    }
    const int count=ListView_GetItemCount(gList);
    const int selected=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    frame.canScroll=count>1;
    POINT cursor{};
    RECT client{};
    if(GetForegroundWindow()==gWindow&&GetCursorPos(&cursor)&&ScreenToClient(gWindow,&cursor)&&
       GetClientRect(gWindow,&client)&&PtInRect(&client,cursor)) {
        frame.mouseX=float(cursor.x);frame.mouseY=float(cursor.y);
    }
    if(count>1&&selected>=0)frame.listPosition=float(selected)/(count-1);
    if(count<=0||selected<0)return frame;
    if (!frame.songSelected) {
        wchar_t label[1024]{};
        ListView_GetItemText(gList, selected, 1, label, 1024);
        frame.song.songText[0] = isCustomRandomListRow(selected) ? gCustomRandomTitle : label;
        frame.song.songText[2] = frame.song.songText[0];
        fillLr2CourseRow(frame, selected);
    }
    int barCenterRow = selected;
    const auto target = static_cast<std::int64_t>(std::llround(gSongListScroll.target));
    if (frame.canScroll && wrapSongListRow(target, count) == selected) {
        // Whole rows change the content of the slots. The fraction moves them between skin positions.
        const double remaining = gSongListScroll.target - gSongListScroll.positionAt(now);
        const auto wholeRows = static_cast<std::int64_t>(remaining);
        barCenterRow = wrapSongListRow(target - wholeRows, count);
        frame.scroll = static_cast<float>(remaining - static_cast<double>(wholeRows));
    }
    const int current=index;
    if(const auto* song=frame.songSelected&&current>=0&&current<static_cast<int>(gCharts.size())?songSiblings(current):nullptr) {
        for(const auto chartIndex:song->charts) {
            if(chartIndex>=gCharts.size())continue;
            const auto& sibling=gCharts[chartIndex];
            if(sibling.mode!=gCharts[static_cast<std::size_t>(current)].mode||sibling.difficulty<1||sibling.difficulty>5)continue;
            const auto difficulty=static_cast<std::size_t>(sibling.difficulty-1);
            if(!frame.folderCharts[difficulty]++) {
                // The first chart of a difficulty stands for it, for the level and the clear lamp alike.
                frame.folderLevels[difficulty]=lr2ChartLevel(sibling);
                frame.folderLamps[difficulty]=lr2ClearLamp(playRecordForChart(chartIndex));
            }
        }
    }
    frame.cachedRows=captureLr2SelectRows(scene,width,height,barCenterRow,count);
    fillLr2SkinSelector(frame,scene.skinSelectorRows());
    return frame;
}

// The controls held back by holdSelectControlsForLr2 return: under the LR2 scene once it covers them,
// or on Soluthm's own select screen when the scene cannot draw.
// A select skin draws the whole screen, so Soluthm's own hidden-files button must not stay on top of it:
// it would take the clicks meant for the skin's buttons. Called every frame the skin is presented.
bool gHiddenSongsHiddenBySkin{};
void hideHiddenSongsUnderSkin() {
    gHiddenSongsHiddenBySkin=true;
    if(gHiddenSongs&&IsWindowVisible(gHiddenSongs))ShowWindow(gHiddenSongs,SW_HIDE);
}
// Brings the button back once no select skin is in use (the skin was cleared or failed to load). A skin that is only
// between two presentations, such as after a play, keeps it hidden.
void restoreHiddenSongsWithoutSkin() {
    if(!gHiddenSongsHiddenBySkin||gLr2SelectActive)return;
    if((!gLr2SelectFile.empty()||!gLr2SelectRuntimeFile.empty())&&!gLr2SelectGpuFailed)return;
    gHiddenSongsHiddenBySkin=false;
    updateHiddenSongsVisibility();
}

void releaseLr2SelectControls() {
    if(!gLr2SelectControlsHeld)return;
    gLr2SelectControlsHeld=false;
    ShowWindow(gList,SW_SHOWNA);
    updateHiddenSongsVisibility();
    if(GetFocus()==gWindow)SetFocus(gList);
}

// The skin's own skin select screen, drawn over the select screen (SkinSelectScreen.inl).
bool lr2SkinSelectShowing();
bool presentLr2SkinSelect(int width,int height);
bool lr2SkinSelectMouse(HWND window,UINT message,WPARAM wParam,LPARAM lParam);
bool lr2SkinSelectHasCursor();
void dropLr2SkinSelect();
// The skin's own key config screen likewise (KeyConfigScreen.inl).
bool lr2KeyConfigShowing();
bool presentLr2KeyConfig(int width,int height);
bool lr2KeyConfigMouse(HWND window,UINT message,WPARAM wParam,LPARAM lParam);
bool lr2KeyConfigHasCursor();
void dropLr2KeyConfig();

// Beatoraja type 5 uses the same list, scrolling, settings and transition handlers as the LR2 host.
soluthm::skin::SkinApplication gBeatorajaSelectSkin;
soluthm::skin::SkinDataProvider gBeatorajaSelectData;
bool gBeatorajaSelectNeedsAnalysis{};
bool gBeatorajaSelectFolderBars{};
bool gBeatorajaSelectBuiltOnline{},gBeatorajaSelectReadsOnline{}; // sign-in state the skin was built with, and whether it asked
std::size_t gSelectRankingOffset{}; // first ranking row shown (slider 8); a new selection starts at the top

std::shared_ptr<const soluthm::skin::IrRankingView> selectRankingView() {
    static std::shared_ptr<const soluthm::skin::IrRankingView> from,shown;
    const auto view=irSkinView();
    if(from!=view)from=shown=view;
    const auto offset=std::min(gSelectRankingOffset,view->rowCount?view->rowCount-1:std::size_t{});
    if(shown->offset!=offset){
        auto moved=std::make_shared<soluthm::skin::IrRankingView>(*view);
        moved->offset=offset;shown=std::move(moved);
    }
    return shown;
}

int selectSkinFadeoutMilliseconds() {
    if(!gLr2SelectActive)return 0;
    if(gBeatorajaSelectSkin.active())
        return gBeatorajaSelectSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).fadeout;
    return gLr2SelectScene?gLr2SelectScene->fadeoutMilliseconds():0;
}

// beatoraja lamps: 0 no play, 1 failed, 2 assist, 3 light assist, 4 easy, 5 normal, 6 hard, 7 ex-hard,
// 8 full combo, 9 perfect, 10 max. A clear whose gauge is unknown counts as normal.
int beatorajaLamp(const PlayRecord* record) {
    if(!record||(!record->played&&!record->cleared))return 0;
    if(record->bestKnownClear) {
        constexpr std::array<int,9> lamps{1,2,4,5,6,7,8,9,10}; // Indexed by RecordClearLamp.
        const int lamp=lamps[std::min<std::size_t>(static_cast<std::size_t>(record->bestKnownClear->lamp),lamps.size()-1)];
        return record->cleared&&lamp<2?5:lamp;
    }
    return record->cleared?5:1;
}

struct BeatorajaFolderStats {
    std::array<int,soluthm::skin::beatorajaLampCount> lamps{};
    std::array<int,5> difficulties{};
    int charts{};
};
std::unordered_map<int,BeatorajaFolderStats> gBeatorajaFolderStats;
void rebuildBeatorajaFolderStats() {
    gBeatorajaFolderStats.clear();
    // Index only the folders shown in this list. Table levels and songs use their own list on entry.
    std::map<std::wstring,int,std::less<>> directories;
    std::optional<std::pair<std::wstring,int>> rootSongs;
    std::unordered_map<std::wstring_view,std::vector<int>> md5Folders,sha256Folders;
    const auto indexLevel=[&](const bms::table::LevelView& level,int id){
        for(const auto& hash:level.md5)md5Folders[hash].push_back(id);
        for(const auto& hash:level.sha256)sha256Folders[hash].push_back(id);
    };
    const int rows=ListView_GetItemCount(gList);
    bms::goal_folders::Mask visibleGoals{};
    for(int row=0;row<rows;++row){
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item))continue;
        const int id=static_cast<int>(item.lParam);
        if(id>=0)break; // folder and command rows precede song rows
        if(id==-1)continue;
        if(isGoalFolderId(id)){
            visibleGoals|=bms::goal_folders::bit(static_cast<bms::goal_folders::Folder>(goalFolderBase-id));
            gBeatorajaFolderStats.try_emplace(id);
        }else if(id==favoriteFolderId||id==ignoreFolderId||id==-2){
            gBeatorajaFolderStats.try_emplace(id);
        }else if(id<=courseRowBase){
            continue;
        }else if(id<=levelRowBase){
            const auto index=static_cast<std::size_t>(levelRowBase-id);
            if(gTableView<0||static_cast<std::size_t>(gTableView)>=gTables.size())continue;
            const auto& levels=gTables[gTableView].levels;
            if(index<levels.size())indexLevel(levels[index],id);
        }else if(id<=tableRowBase){
            const auto index=static_cast<std::size_t>(tableRowBase-id);
            if(index<gTables.size())
                for(const auto& level:gTables[index].levels)indexLevel(level,id);
        }else{
            const auto index=static_cast<std::size_t>(-3-id);
            if(index>=gSongFolders.folders.size())continue;
            const auto& path=gSongFolders.folders[index];
            if(path==L"ROOT SONGS")rootSongs.emplace(bms::libraryPathKey(gSongFolders.location()),id);
            else directories.emplace(bms::libraryPathKey(path),id);
        }
    }
    if(gBeatorajaFolderStats.empty()&&directories.empty()&&!rootSongs&&md5Folders.empty()&&sha256Folders.empty())return;

    const bool all=gBeatorajaFolderStats.contains(-2);
    const bool favorites=gBeatorajaFolderStats.contains(favoriteFolderId);
    const bool ignored=gBeatorajaFolderStats.contains(ignoreFolderId);
    std::unordered_map<int,std::size_t> lastTableChart;
    for(std::size_t i=0;i<gCharts.size();++i){
        const auto& chart=gCharts[i];
        if(chart.playable==gShowHiddenCharts||!bms::keyModeFilterMatches(gKeyModeFilter,chart.mode)||
            !bms::difficultyFilterMatches(gDifficultyFilter,chart.difficulty))continue;
        int lamp=-1;
        const auto add=[&](int id){
            if(lamp<0)lamp=beatorajaLamp(playRecordForChart(i));
            auto& stats=gBeatorajaFolderStats[id];
            ++stats.charts;
            ++stats.lamps[static_cast<std::size_t>(lamp)];
            if(chart.difficulty>=1&&chart.difficulty<=5)++stats.difficulties[static_cast<std::size_t>(chart.difficulty-1)];
        };
        if(isIgnoredChart(chart)){
            if(ignored)add(ignoreFolderId);
            continue;
        }
        if(all)add(-2);
        if(favorites&&isFavoriteChart(chart))add(favoriteFolderId);
        if(visibleGoals&&i<gChartGoalFolders.size()){
            const auto goals=visibleGoals&gChartGoalFolders[i];
            for(int folder=0;folder<bms::goal_folders::Count;++folder)
                if(goals&bms::goal_folders::bit(static_cast<bms::goal_folders::Folder>(folder)))add(goalFolderBase-folder);
        }
        const auto addTableMatches=[&](const auto& index,const std::wstring& hash){
            if(hash.empty())return;
            const auto matches=index.find(hash);
            if(matches==index.end())return;
            for(const auto id:matches->second){
                auto& last=lastTableChart[id];
                if(last==i+1)continue; // the two hashes or multiple levels can match the same folder
                last=i+1;
                add(id);
            }
        };
        addTableMatches(md5Folders,chart.md5);
        addTableMatches(sha256Folders,chart.sha256);
        if(directories.empty()&&!rootSongs)continue;
        const auto parent=gSongFolders.displayParent(chart.path);
        const auto key=bms::libraryPathKey(parent.empty()?chart.path.parent_path():parent);
        const std::wstring_view directory=key;
        if(rootSongs&&directory==rootSongs->first)add(rootSongs->second);
        const auto addDirectory=[&](std::wstring_view prefix){
            if(const auto it=directories.find(prefix);it!=directories.end())add(it->second);
        };
        addDirectory(directory);
        for(std::size_t slash=directory.find(L'/');slash!=directory.npos;slash=directory.find(L'/',slash+1)){
            if(slash>0)addDirectory(directory.substr(0,slash));
            if(slash+1<directory.size())addDirectory(directory.substr(0,slash+1));
        }
    }
}

const BeatorajaFolderStats& beatorajaFolderStats(int id) {
    static const BeatorajaFolderStats empty;
    const auto found=gBeatorajaFolderStats.find(id);
    return found!=gBeatorajaFolderStats.end()?found->second:empty;
}
// One list row as a beatoraja bar (see BeatorajaSelectBar for the numbering).
soluthm::skin::BeatorajaSelectBar buildBeatorajaSelectBar(int row,int& id) {
    soluthm::skin::BeatorajaSelectBar bar;
    LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
    if(!ListView_GetItem(gList,&item))return bar;
    bar.row=row;
    const auto& groups=gSongSelection.groups();
    const auto group=static_cast<int>(item.lParam);
    id=group;
    if(group>=0&&group<static_cast<int>(groups.size())&&!groups[group].chartIndices.empty()) {
        const auto& charts=groups[group];
        const auto chartIndex=charts.chartIndices[std::min(charts.selectedVariant,charts.chartIndices.size()-1)];
        if(chartIndex>=gCharts.size())return {};
        const auto& chart=gCharts[chartIndex];
        bar.type=0;bar.text=2;
        bar.title=bms::table::utf8(chart.title+(chart.subtitle.empty()?L"":L" "+chart.subtitle));
        bar.difficulty=chart.difficulty>=0&&chart.difficulty<=5?chart.difficulty:0;
        bar.level=lr2ChartLevel(chart);
        const auto* record=playRecordForChart(chartIndex);
        bar.lamp=beatorajaLamp(record);
        if(lr2ChartSummary(chartIndex).hasLongNotes)bar.labels|=1<<bms::songBarLongNoteLabel(chart,gLnChoice);
        if(!chart.randomSelections.empty())bar.labels|=2;
        if(!chart.mines.empty())bar.labels|=4;
        return bar;
    }
    wchar_t label[1024]{};
    ListView_GetItemText(gList,row,1,label,1024);
    std::wstring title=item.lParam==bms::ui::customRandomSelectRowId?gCustomRandomTitle:label;
    const bool setting=item.lParam<=bms::ui::settingsItemRowBase;
    if(setting){auto parts=bms::ui::splitSettingRow(title);title=parts.value.empty()?parts.title:parts.title+L" : "+parts.value;}
    bar.title=bms::table::utf8(title);
    bar.lamp=-1;
    switch(setting?0:lr2FolderBarBody(static_cast<int>(item.lParam))){
    case 2:bar.type=2;bar.text=6;break;   // difficulty table
    case 8:bar.type=3;bar.text=7;break;   // one course
    case 0:case 4:case 5:bar.type=5;bar.text=9;break; // settings, and the RANDOM row (a command bar)
    default:bar.type=1;bar.text=4;break;  // folders, course folders, UP
    }
    if(gBeatorajaSelectFolderBars&&(bar.type==1||bar.type==2))bar.folderLamps=beatorajaFolderStats(group).lamps;
    return bar;
}

struct BeatorajaSelectBarCache {
    struct Row {
        int index=-1,id=-1;
        soluthm::skin::BeatorajaSelectBar bar;
    };
    // A window uses up to 60 slots. Retain recently visited rows without storing the entire library.
    std::array<Row,128> rows;
    std::array<int,5> window{};
    std::shared_ptr<const soluthm::skin::BeatorajaSelectList> list;

    const Row& at(int row) {
        auto& entry=rows[static_cast<std::size_t>(row)%rows.size()];
        if(entry.index!=row){
            entry={};
            entry.index=row;
            entry.bar=buildBeatorajaSelectBar(row,entry.id);
        }
        return entry;
    }
} gBeatorajaSelectBarCache;

void invalidateSkinSelectBars() {
    gLr2SelectRowCache={};
    gBeatorajaSelectBarCache={};
}

// Each frame has its own scroll fraction, while the row window is shared until its contents change.
void captureBeatorajaSelectBars(int slots,int center,int selected,soluthm::skin::BeatorajaPlayState& state) {
    auto& cache=gBeatorajaSelectBarCache;
    const int slotCount=std::clamp(slots,0,60);
    const int count=ListView_GetItemCount(gList);
    gBeatorajaSelectData.setBeatorajaRate(soluthm::skin::BeatorajaRate::SelectPosition,
        count>1&&selected>=0?double(selected)/(count-1):0.);
    int barCenterRow=selected;
    float scroll=0;
    std::array<int,soluthm::skin::beatorajaLampCount> selectedFolderLamps{};
    if(count>0&&selected>=0){
        const auto& entry=cache.at(selected);
        state.selectBar=entry.bar.type;
        state.selectLamp=std::max(0,entry.bar.lamp);
        state.selectRandom=bms::ui::isRandomSelectRow(entry.id);
        if(state.selectBar==1||state.selectBar==2){
            const auto& stats=beatorajaFolderStats(entry.id);
            selectedFolderLamps=stats.lamps;
            gBeatorajaSelectData.setBeatorajaSelectNumber(300,stats.charts);
            for(std::size_t i=0;i<stats.lamps.size();++i)
                gBeatorajaSelectData.setBeatorajaSelectNumber(320+static_cast<int>(i),stats.lamps[i]);
            for(std::size_t i=0;i<stats.difficulties.size();++i)
                gBeatorajaSelectData.setBeatorajaSelectNumber(45+static_cast<int>(i),stats.difficulties[i]);
        }
        const auto target=static_cast<std::int64_t>(std::llround(gSongListScroll.target));
        if(count>1&&wrapSongListRow(target,count)==selected){
            const double remaining=gSongListScroll.target-gSongListScroll.positionAt(Lr2SelectClock::now());
            const auto wholeRows=static_cast<std::int64_t>(remaining);
            barCenterRow=wrapSongListRow(target-wholeRows,count);
            scroll=static_cast<float>(remaining-static_cast<double>(wholeRows));
        }
    }
    const std::array window{slotCount,center,count,selected,barCenterRow};
    if(!cache.list||cache.window!=window){
        auto list=std::make_shared<soluthm::skin::BeatorajaSelectList>();
        list->bars.resize(static_cast<std::size_t>(slotCount));
        list->selectedFolderLamps=selectedFolderLamps;
        if(count>0&&selected>=0){
            // Keep the nearest slots contiguous. The left slot wins a distance tie.
            const int visible=std::min(count,slotCount);
            const int first=std::clamp(center-visible/2,0,slotCount-visible);
            for(int slot=first;slot<first+visible;++slot){
                const int row=wrapSongListRow(static_cast<std::int64_t>(barCenterRow)+slot-center,count);
                list->bars[static_cast<std::size_t>(slot)]=cache.at(row).bar;
            }
        }
        cache.window=window;
        cache.list=std::move(list);
    }
    gBeatorajaSelectData.setBeatorajaSelect(cache.list,scroll);
}
void captureBeatorajaSelectAnalysis(soluthm::skin::SkinDataProvider& provider,
    const bms::Chart* chart,bool needed,Lr2SelectClock::time_point selectedAt,soluthm::skin::BeatorajaPlayState& state);

void captureBeatorajaSelectRecord(const PlayRecord* record,int notes) {
    using R=soluthm::skin::BeatorajaRate;
    auto& data=gBeatorajaSelectData;
    const auto best=lr2SelectRecord(record,notes);
    if(notes>0){
        data.setBeatorajaSelectNumber(72,2LL*notes);
        data.setBeatorajaSelectNumber(74,notes);
        data.setBeatorajaSelectNumber(106,notes);
    }
    const auto set=[&](int ref,std::optional<int> number){
        if(number)data.setBeatorajaSelectNumber(ref,*number);
    };
    set(71,best.exScore);set(101,best.exScore);
    // On select both are this record too; beatoraja answers 0 for 170 without one. Luxez-Flat's ranking DIFF uses them.
    set(171,best.exScore);data.setBeatorajaSelectNumber(170,best.exScore.value_or(0));
    set(75,best.maxCombo);set(105,best.maxCombo);
    set(76,best.missCount);set(77,best.playCount);set(78,best.clearCount);
    if(best.playCount)data.setBeatorajaSelectNumber(79,std::max(0,*best.playCount-best.clearCount.value_or(0)));
    const double scoreRate=notes>0?double(best.exScore.value_or(0))/(2.*notes):0.;
    if(best.exScore&&notes>0){
        const auto hundredths=10000LL*(*best.exScore)/(2LL*notes);
        data.setBeatorajaSelectNumber(102,hundredths/100);
        data.setBeatorajaSelectNumber(103,hundredths%100);
    }
    data.setBeatorajaRate(R::Score,scoreRate);
    data.setBeatorajaRate(R::ScoreNow,scoreRate);
    data.setBeatorajaRate(R::SelectExScore,scoreRate);
    data.setBeatorajaRate(R::Best,scoreRate);
    data.setBeatorajaRate(R::SelectCombo,notes>0?double(best.maxCombo.value_or(0))/notes:0.);
    const int target=currentTargetExScore(best.exScore,notes);
    data.setBeatorajaRate(R::Target,notes>0?double(target)/(2.*notes):0.);
    for(int grade=0;grade<5;++grade){
        const int count=best.judgements?(*best.judgements)[static_cast<std::size_t>(grade)]:0;
        // 80-84 (Luxez-Flat score detail) are the same counts as 110-114.
        if(best.judgements){
            data.setBeatorajaSelectNumber(110+grade,count);data.setBeatorajaSelectNumber(80+grade,count);
            if(notes>0)data.setBeatorajaSelectNumber(85+grade,count*100LL/notes); // 85-89 percent
        }
        data.setBeatorajaRate(static_cast<R>(int(R::SelectPerfect)+grade),notes>0?double(count)/notes:0.);
    }
}

// The rival is another local profile (target "profile:<id>"): its name, its best on this chart (271 EX score,
// 280-284 judgements, 285-289 percent, 371 lamp) and options 352-354, my best against it.
void captureBeatorajaSelectRival(int index,int notes,soluthm::skin::BeatorajaPlayState& state) {
    auto& data=gBeatorajaSelectData;
    state.rival=!gRivalProfile.empty();
    data.setBeatorajaSelectText(1,gRivalProfile);
    data.setBeatorajaSelectEventIndex(371,-1);
    const auto* record=state.rival&&index>=0?rivalRecordForChart(static_cast<std::size_t>(index)):nullptr;
    if(!record)return;
    data.setBeatorajaSelectNumber(371,beatorajaLamp(record));
    data.setBeatorajaSelectEventIndex(371,beatorajaLamp(record));
    const auto best=lr2SelectRecord(record,notes);
    if(best.exScore){
        data.setBeatorajaSelectNumber(271,*best.exScore);
        const int mine=lr2SelectRecord(playRecordForChart(static_cast<std::size_t>(index)),notes).exScore.value_or(0);
        state.targetSide=(mine>*best.exScore)-(mine<*best.exScore);
    }
    if(best.judgements)for(int grade=0;grade<5;++grade){
        const long long count=(*best.judgements)[static_cast<std::size_t>(grade)];
        data.setBeatorajaSelectNumber(280+grade,count);
        if(notes>0)data.setBeatorajaSelectNumber(285+grade,count*100/notes);
    }
}

void captureBeatorajaSelectOptions(soluthm::skin::BeatorajaPlayState& state) {
    using R=soluthm::skin::BeatorajaRate;
    auto& data=gBeatorajaSelectData;
    state.selectPanel=gLr2SelectPanel;
    state.gaugeType=beatorajaGaugeType(gGrooveGaugeMode);
    state.bgaEnabled=gBgaBrightness>0;
    state.cover=gLaneCoverPercent;
    state.hidden=gLaneHiddenPercent;
    state.lift=std::min(0,gJudgeLineOffset);
    state.floating=gGreenTarget>0;
    constexpr std::array<int,bms::keyModeFilterCount> keyModes{2,1,4,3,5,0}; // Beatoraja filter cells, in Soluthm KeyModeFilter order; the rest are ALL.
    constexpr std::array<int,bms::keyModeFilterCount> bmzKeyModes{2,1,4,3,5,0,10,11,12,6}; // BMZ 19250 tells them apart.
    data.setBeatorajaHostNumber(19250,bmzKeyModes[static_cast<std::size_t>(gKeyModeFilter)]);
    constexpr std::array sortModes{0,4,0,5,6,1,2,3,7}; // Directory uses the title cell when the skin has no directory sort.
    for(const auto [id,value]:{std::pair{10,gDifficultyFilter},std::pair{11,keyModes[static_cast<std::size_t>(gKeyModeFilter)]},
        std::pair{12,sortModes[static_cast<std::size_t>(gSongSort)]},std::pair{40,state.gaugeType},
        std::pair{42,bms::beatorajaLaneOptionCell(gLaneOption)},std::pair{43,bms::beatorajaLaneOptionCell(gLaneOption2P)},
        std::pair{344,bms::beatorajaLaneOptionCell(gLaneOption)},std::pair{345,bms::beatorajaLaneOptionCell(gLaneOption2P)},
        std::pair{54,gDpOption==bms::DpOption::Ghost?0:static_cast<int>(gDpOption)},std::pair{78,gGaugeAutoShift},std::pair{341,gGaugeShiftBottom},
        // beatoraja's BGA cells are ON, AUTO, OFF (Config.BGA_ON 0, BGA_AUTO 1, BGA_OFF 2), not LR2's OFF, ON, AUTOPLAY.
        std::pair{55,static_cast<int>(gHiSpeedFix)},std::pair{72,gBgaBrightness<=0?2:gBgaAutoOnly?1:0},
        // beatoraja's 75 is an OFF / ON switch; SUGGEST and REALTIME both show as ON.
        std::pair{74,gTimingOffsets.judgeMs},std::pair{75,int(gAutoJudgeMode!=bms::AutoJudgeAdjuster::Off)},
        std::pair{330,int(state.cover>0)},std::pair{331,int(state.lift<0)},std::pair{332,int(state.hidden>0)},
        std::pair{302,int(gHiSpeedFix==bms::HiSpeedFix::Constant)},std::pair{400,int(gHiSpeedFix==bms::HiSpeedFix::Constant)},
        // ASSIST OPTION 301-307 (302 REGUL SPEED is CONSTANT above) and BMZ EXTRA MODE 350 EX NOTE (0-3),
        // 353 EX LONG NOTE (OFF, REMOVE, ADD LN / CN / HCN / ALL); see ExtraModes.h.
        std::pair{304,int(gLegacy)},std::pair{305,int(gMarkProcessedNotes)},std::pair{306,int(gBpmGuide)},std::pair{307,int(gNoMine)},
        // 321-324, when each replay slot is kept (beatoraja's cells): a better score, always, fewer misses, a longer
        // combo. Soluthm's slots are fixed, so these only show.
        std::pair{321,1},std::pair{322,10},std::pair{323,3},std::pair{324,5},
        std::pair{301,int(gExpandJudge)},std::pair{303,int(gJudgeArea)},std::pair{350,gExtraNoteDepth},std::pair{353,gExtraLongNote}})
        data.setBeatorajaSelectEventIndex(id,value);
    const auto speed=static_cast<std::int64_t>(std::lround(gNoteSpeed*100));
    data.setBeatorajaSelectNumber(10,speed);
    data.setBeatorajaSelectNumber(12,gTimingOffsets.judgeMs);
    data.setBeatorajaSelectNumber(310,speed/100);
    data.setBeatorajaSelectNumber(311,speed%100);
    // HI-SPEED ADJUST (312 duration ms, 313 green number) is the FLOATING green target; green counts tenths of a
    // 60 Hz frame, so duration = green / 0.6 ms. Without FLOATING there is no target: 0, as before.
    data.setBeatorajaSelectNumber(312,gGreenTarget>0?std::lround(gGreenTarget/0.6):0);
    data.setBeatorajaSelectNumber(313,gGreenTarget);
    for(std::size_t channel=0;channel<lr2VolumeChannels.size();++channel){
        data.setBeatorajaRate(static_cast<R>(int(R::MasterVolume)+channel),gVolumes[lr2VolumeChannels[channel]]/100.);
        data.setBeatorajaSelectNumber(57+static_cast<int>(channel),gVolumes[lr2VolumeChannels[channel]]); // 0-100
    }
    { // 27-29: how long Soluthm has been running.
        FILETIME created{},exited{},kernel{},user{},now{};
        if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){
            GetSystemTimeAsFileTime(&now);
            const auto ticks=[](FILETIME t){return (static_cast<std::uint64_t>(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
            const auto up=static_cast<std::int64_t>(ticks(now)>ticks(created)?(ticks(now)-ticks(created))/10000000:0);
            data.setBeatorajaSelectNumber(27,up/3600);data.setBeatorajaSelectNumber(28,up/60%60);data.setBeatorajaSelectNumber(29,up%60);
        }
    }
    data.setBeatorajaSelectText(30,gSongSearch);
    state.lnForce=gLnChoice>=3; // FORCE LN / CN / HCN
    {
        constexpr std::array names{L"7KEYS",L"5KEYS",L"14KEYS",L"10KEYS",L"9KEYS",L"ALL",L"4KEYS",L"6KEYS",L"8KEYS",L"24KEYS"}; // KeyModeFilter order
        data.setBeatorajaSelectText(soluthm::skin::beatorajaBmzSelectModeText,names[static_cast<std::size_t>(gKeyModeFilter)]);
    }
    data.setBeatorajaSelectText(1000,gSongFolders.isRoot()?L"ROOT":gSongFolders.location().filename().wstring());
    soluthm::skin::lr2::SelectFrame labels;
    labels.targetKind=static_cast<int>(gTargetKind);
    data.setBeatorajaSelectText(3,labels.optionText(1));
    // The target list as a wheel around the current target (Luxez-Flat PLAY OPTION): 200-209 above it, nearest
    // last, and 210-219 below it, nearest first. The list wraps, as button 77 cycles through it, but stops
    // before it would show the current target again; the rest stay blank.
    for(int offset=1;offset<bms::targetKindCount&&offset<=10;++offset)
        for(const int side:{-1,1}) {
            soluthm::skin::lr2::SelectFrame neighbour;
            neighbour.targetKind=((static_cast<int>(gTargetKind)+side*offset)%bms::targetKindCount+bms::targetKindCount)%bms::targetKindCount;
            data.setBeatorajaSelectText(side<0?210-offset:209+offset,neighbour.optionText(1));
        }
    const auto& totals=gPlayRecordStore.totals();
    data.setBeatorajaSelectNumber(30,totals.playCount);
    data.setBeatorajaSelectNumber(31,totals.clearCount);
    data.setBeatorajaSelectNumber(32,std::max(0LL,totals.playCount-totals.clearCount));
    long long judged=0;
    for(int grade=0;grade<5;++grade){
        const auto count=totals.judgements[static_cast<std::size_t>(grade)];
        data.setBeatorajaSelectNumber(33+grade,count);judged+=count;
    }
    data.setBeatorajaSelectNumber(333,judged); // notes played: every judgement of every play
    const auto played=static_cast<std::int64_t>(totals.playSeconds);
    data.setBeatorajaSelectNumber(17,played/3600);data.setBeatorajaSelectNumber(18,played/60%60);data.setBeatorajaSelectNumber(19,played%60);
}

constexpr std::array<std::string_view,3> beatorajaArtworkModes{"title","backbmp","banner"};

struct BeatorajaArtworkRequest {
    std::array<std::filesystem::path,3> paths;
    std::array<bool,3> decode{};
    bool operator==(const BeatorajaArtworkRequest&) const = default;
};

struct BeatorajaSelectMedia {
    struct Artwork {
        BeatorajaArtworkRequest request;
        std::array<TurntableImage,3> images;
        std::array<bool,3> available{};
    };
    struct Document {
        std::filesystem::path directory, file;
    };

    std::future<Artwork> artworkJob;
    std::future<Document> documentJob;
    BeatorajaArtworkRequest currentArtwork;
    bool artworkReady{};
    std::array<bool,3> artworkBoxes{};
    std::array<bool,3> available{};
    std::vector<Document> documents;
    std::filesystem::path openDocument;

    static Artwork loadArtwork(BeatorajaArtworkRequest request) {
        Artwork result;
        result.request=std::move(request);
        for(std::size_t i=0;i<result.request.paths.size();++i){
            const auto& path=result.request.paths[i];
            std::error_code error;
            if(path.empty()||!std::filesystem::is_regular_file(path,error))continue;
            if(result.request.decode[i]){
                Gdiplus::Bitmap bitmap(path.c_str());
                if(!loadRasterBitmap(bitmap,result.images[i],0,0,true))continue;
            }
            result.available[i]=true;
        }
        return result;
    }

    static Document findDocument(std::filesystem::path directory) {
        auto file=soluthm::findSongDocument(directory);
        return {std::move(directory),std::move(file)};
    }

    void updateArtwork(const bms::Chart* chart,bool settled,soluthm::skin::BeatorajaPlayState& state) {
        BeatorajaArtworkRequest request;
        if(chart)request.paths={chart->titleImage,
            chart->finishImage!=chart->titleImage?chart->finishImage:std::filesystem::path{},chart->banner};
        request.decode=artworkBoxes;

        const std::uint32_t clear=0;
        if(!gLr2SelectActive||currentArtwork!=request){
            for(std::size_t i=0;i<request.decode.size();++i)
                if(request.decode[i]&&available[i])gBeatorajaSelectSkin.updateBox(beatorajaArtworkModes[i],&clear,1,1);
            currentArtwork=request;
            available={};
            artworkReady=std::all_of(request.paths.begin(),request.paths.end(),[](const auto& path){return path.empty();});
        }
        if(artworkJob.valid()&&artworkJob.wait_for(std::chrono::seconds::zero())==std::future_status::ready){
            auto result=artworkJob.get();
            if(result.request==request){
                for(std::size_t i=0;i<request.decode.size();++i){
                    const auto& image=result.images[i];
                    if(request.decode[i]&&image.loaded())
                        gBeatorajaSelectSkin.updateBox(beatorajaArtworkModes[i],image.pixels(),image.width(),image.height());
                }
                artworkReady=true;
                available=result.available;
            }
        }
        if(settled&&!artworkJob.valid()&&!artworkReady){
            artworkJob=std::async(std::launch::async,[request]{
                try{return loadArtwork(request);}
                catch(...){Artwork failed;failed.request=request;return failed;}
            });
        }
        state.stageFile=available[0];state.backBmp=available[1];state.banner=available[2];
    }

    bool updateDocument(const bms::Chart* chart,bool settled) {
        const auto directory=chart?chart->path.parent_path():std::filesystem::path{};
        if(directory!=openDocument)openDocument.clear();
        if(documentJob.valid()&&documentJob.wait_for(std::chrono::seconds::zero())==std::future_status::ready){
            auto result=documentJob.get();
            if(documents.size()==256)documents.erase(documents.begin());
            documents.push_back(std::move(result));
        }
        if(directory.empty())return false;
        const auto found=std::find_if(documents.rbegin(),documents.rend(),
            [&](const Document& entry){return entry.directory==directory;});
        if(found==documents.rend()){
            if((settled||!openDocument.empty())&&!documentJob.valid())
                documentJob=std::async(std::launch::async,[directory]{
                    try{return findDocument(directory);}
                    catch(...){return Document{directory,{}};}
                });
            return false;
        }
        // Keep recently used entries, including directories with no description.
        std::rotate(found.base()-1,found.base(),documents.end());
        const auto& file=documents.back().file;
        if(!openDocument.empty()){
            openDocument.clear();
            if(!file.empty()&&reinterpret_cast<INT_PTR>(ShellExecuteW(gWindow,L"open",file.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
                setStatus(L"곡 설명 파일을 열 수 없습니다.");
        }
        return !file.empty();
    }

    void waitForArtwork() {
        if(artworkJob.valid())artworkJob.wait();
    }
} gBeatorajaSelectMedia;
Lr2SelectClock::time_point updateBeatorajaSelectTimers(int index,int row) {
    static Lr2SelectClock::time_point selectedAt;
    static std::pair<int,int> previous{-1,-1};
    const auto now=Lr2SelectClock::now();
    const bool changed=!gLr2SelectActive||previous!=std::pair{index,row};
    if(changed){
        selectedAt=now;
        previous={index,row};
        gSelectRankingOffset=0;
    }
    const double remaining=gSongListScroll.target-gSongListScroll.positionAt(now);
    const bool moving=std::abs(remaining)>1e-3;
    auto& skin=gBeatorajaSelectSkin;
    skin.setBeatorajaTimer(11,true,changed);
    skin.setBeatorajaTimer(10,moving);
    skin.setBeatorajaTimer(12,moving&&remaining<0);
    skin.setBeatorajaTimer(13,moving&&remaining>0);
    skin.setBeatorajaTimer(14,!moving,changed);
    skin.setBeatorajaTimer(1,now-gLr2SelectShownAt>=
        std::chrono::milliseconds(skin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).input));
    skin.setBeatorajaTimer(2,gLr2SelectFadeAt!=Lr2SelectClock::time_point{});
    skin.setBeatorajaTimer(141,gSongPreview.playing());
    irSkinTimers(skin);
    return selectedAt;
}

bool presentBeatorajaSelect(int width,int height) {
    using namespace soluthm::skin;
    if(!gBeatorajaSelectSkin.active())return false;
    std::optional<frameprof::Scope<frameprof::Stage>> preparing(std::in_place,frameprof::Stage::Prepare);
    gCompositionPresenter.setModernDrawing(false,true);
    gCompositionPresenter.setDirectComposition(true);
    gCompositionPresenter.setVsync(gTargetFps==vsyncFps);
    if(!gCompositionPresenter.prepare(gWindow,width,height))return false;
    auto* target=gCompositionPresenter.renderTarget();
    if(!captureSoluthmSkinData(gBeatorajaSelectData))return false;
    setBeatorajaSkinPointer(gBeatorajaSelectSkin);

    const auto [slots,center]=gBeatorajaSelectSkin.beatorajaSongBars();
    BeatorajaPlayState state;
    const int index=selectedIndex();
    const int row=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    const auto selectedAt=updateBeatorajaSelectTimers(index,row);
    const auto* selected=index>=0&&index<static_cast<int>(gCharts.size())?&gCharts[static_cast<std::size_t>(index)]:nullptr;
    captureBeatorajaSelectBars(slots,center,row,state);
    captureBeatorajaSelectOptions(state);
    const bool mediaSettled=Lr2SelectClock::now()-selectedAt>=std::chrono::milliseconds(120);
    gBeatorajaSelectMedia.updateArtwork(selected,mediaSettled,state);
    state.songDocument=gBeatorajaSelectMedia.updateDocument(selected,mediaSettled);
    if(selected) {
        const auto& chart=*selected;
        state.keyMode=beatorajaKeyMode(chart.mode);
        state.difficulty=chart.difficulty;
        state.selectPlayable=chart.playable&&bms::gameplayModeAllowed(chart);
        state.judgeRank=std::clamp(chart.rank,0,4);
        state.hasBga=!chart.bga.empty()||!chart.fallbackVideo.empty();
        const auto& summary=lr2ChartSummary(static_cast<std::size_t>(index));
        state.longNotes=summary.hasLongNotes;
        state.bpmChange=summary.minBpm!=summary.maxBpm;
        const auto replays=replayStore().cachedSlots(chartRecordId(chart).key);
        state.replay=replays[0];state.secondReplay=replays[1];state.thirdReplay=replays[2];state.fourthReplay=replays[3];
        // A slot this chart has not filled shows what would be watched instead: the latest play.
        const int replaySlot=static_cast<int>(gSelectReplaySlot);
        state.selectReplaySlot=replays[static_cast<std::size_t>(replaySlot)]?replaySlot:replays[1]?1:-1;
        const auto* record=playRecordForChart(static_cast<std::size_t>(index));
        const int rank=lr2BarRank(record,lr2RecordNotes(record,static_cast<std::size_t>(index)));
        state.playRank=rank>0?8-rank:-1; // LR2 1 F .. 8 AAA -> beatoraja 0 AAA .. 7 F
        captureBeatorajaSelectRecord(record,summary.judgementNotes);
        captureBeatorajaSelectRival(index,summary.judgementNotes,state);
        fillBeatorajaChartOptions(state,chart);
        auto& data=gBeatorajaSelectData;
        const int level=lr2ChartLevel(chart);
        if(level>=0)data.setBeatorajaSelectNumber(96,level);
        const double levelRate=beatorajaLevelRate(state.keyMode,level);
        for(int slot=0;slot<=5;++slot) // 103 any difficulty, 105-109 only the chart's own
            data.setBeatorajaRate(static_cast<BeatorajaRate>(static_cast<int>(BeatorajaRate::Level)+slot),
                !slot||chart.difficulty==slot?levelRate:0.);
        // 400: the chart's own judge rank, #RANK or the percent of #DEFEXRANK / BMSON (read with the graphs).
        data.setBeatorajaSelectNumber(400,std::clamp(chart.rank,0,4));
        data.setBeatorajaSelectText(1030,chart.md5);
        data.setBeatorajaSelectText(1031,chart.sha256);
        data.setBeatorajaSelectNumber(90,static_cast<int>(summary.maxBpm));
        data.setBeatorajaSelectNumber(91,static_cast<int>(summary.minBpm));
        data.setBeatorajaSelectNumber(92,static_cast<int>(chart.referenceBpm>0?chart.referenceBpm:chart.initialBpm));
        if(chart.total>=0)data.setBeatorajaSelectNumber(368,static_cast<int>(chart.total));
        const auto seconds=static_cast<std::int64_t>(chart.durationSeconds);
        data.setBeatorajaSelectNumber(1163,seconds/60);
        data.setBeatorajaSelectNumber(1164,seconds%60);
        data.setBeatorajaSelectNumber(370,std::max(0,state.selectLamp));
        data.setBeatorajaSelectEventIndex(370,std::max(0,state.selectLamp)); // the clear lamp as an image set
        data.setBeatorajaSelectEventIndex(90,isIgnoredChart(chart)?2:isFavoriteChart(chart)?1:0);
    } else {
        captureBeatorajaSelectRecord(nullptr,0);
        captureBeatorajaSelectRival(-1,0,state);
        for(int slot=0;slot<=5;++slot)
            gBeatorajaSelectData.setBeatorajaRate(static_cast<BeatorajaRate>(static_cast<int>(BeatorajaRate::Level)+slot),0.);
        if(state.selectRandom)state.selectPlayable=true;
        if(const auto* course=selectCourseAt(row)){
            const auto charts=bms::course::resolve(*course,gCourseLibrary);
            const auto constraints=bms::course::constraintsOf(*course);
            state.selectPlayable=!charts.empty()&&bms::course::ownedStages(charts)==charts.size()&&constraints.unsupported.empty();
            state.courseOptions=beatorajaCourseOptions(course->constraint);
            gBeatorajaSelectData.setWide(BindingId::SongTitle,course->name);
            gBeatorajaSelectData.setWide(BindingId::SongFullTitle,course->name);
            for(std::size_t i=0;i<std::min<std::size_t>(10,charts.size());++i){
                const auto* stage=charts[i]>=0&&static_cast<std::size_t>(charts[i])<gCharts.size()?&gCharts[charts[i]]:nullptr;
                gBeatorajaSelectData.setBeatorajaSelectText(150+static_cast<int>(i),stage?
                    (stage->subtitle.empty()?stage->title:stage->title+L" "+stage->subtitle):uiText(L"미보유 채보"));
            }
        }
    }
    captureBeatorajaSelectAnalysis(gBeatorajaSelectData,selected,gBeatorajaSelectNeedsAnalysis,selectedAt,state);
    const auto ranking=selectRankingView();
    gBeatorajaSelectData.setBeatorajaRate(BeatorajaRate::RankingPosition,ranking->rowCount?double(ranking->offset)/double(ranking->rowCount):0.);
    gBeatorajaSelectData.setInternetRanking(ranking);
    gBeatorajaSelectData.setBeatorajaPlay(state);
    gBeatorajaSelectSkin.deferFontPages(); // this scene is drawn on every select frame
    if(!target||!gBeatorajaSelectSkin.prepareGpu(target,gBeatorajaSelectData.snapshot()))return false;
    gCompositionPresenter.setFrameOverlay(nullptr);
    gCompositionPresenter.setFrameForeground(nullptr);
    gCompositionPresenter.setFrameIntro(nullptr);
    preparing.reset();
    return gCompositionPresenter.present(gWindow,gBackBufferPixels,width,height,nullptr,0,0,0,
        {[](void*,ID2D1RenderTarget* drawing,int w,int h) {
            drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
            gBeatorajaSelectSkin.drawGpuAll(float(w),float(h));
        },nullptr,true});
}

void releaseLr2SelectTextures() {
    if(gLr2SelectScene)gLr2SelectScene->releaseDevice();
    gBeatorajaSelectSkin.releaseGpu();
}

bool presentLr2Select(int width,int height) {
    using namespace soluthm::skin::lr2;
    restoreHiddenSongsWithoutSkin();
    if(gLr2SelectFile.empty()&&gLr2SelectRuntimeFile.empty()){releaseLr2SelectControls();return false;}
    // The owned settings window blocks input while the LR2 select scene stays visible behind it.
    if(gPlaying||gShowingResult||gLoading||gStartupSplash||gSongInfoVisible||
       !gList||!gBackBufferPixels||width<=0||height<=0||!gCompositionEnabled) {
        gBeatorajaSelectMedia.openDocument.clear();
        gLr2SelectGpuFailed=false;
        dropLr2SkinSelect();
        dropLr2KeyConfig();
        // A load, play or result hides the controls itself; any other screen here is Soluthm's.
        if(gPlaying||gShowingResult||gLoading)gLr2SelectControlsHeld=false;
        else if(!gStartupSplash)releaseLr2SelectControls();
        if(gLr2SelectActive) {
            gLr2SelectActive=false;
            resetLr2SelectControls();
            releaseLr2SelectTextures();
            // The LR2 decide screen draws on the same presenter; rebuilding it would only delay that screen.
            if(!lr2DecideShowing())gCompositionPresenter.reset();
        }
        return false;
    }
    applyPendingLr2SelectSkin();
    if(!gLr2SelectAttempted)gLr2SelectRuntimeFile=gLr2SelectFile;
    const auto& file=gLr2SelectRuntimeFile;
    if(file.empty()){releaseLr2SelectControls();return false;}
    if(gLr2SelectGpuFailed){releaseLr2SelectControls();return false;}
    auto& started=gLr2SelectShownAt;
    if(started==Lr2SelectClock::time_point{})started=Lr2SelectClock::now();
    if(beatorajaSkinFile(file)) {
        // A skin may build its ranking rows only for a signed-in player (Luxez-Flat), and the saved account signs in
        // after the first frame: build such a skin again then. Not while an expired session signs in again.
        const bool online=!gIrSessionToken.empty();
        const bool rebuild=gLr2SelectAttempted&&gBeatorajaSelectSkin.active()&&gBeatorajaSelectReadsOnline&&
            gBeatorajaSelectBuiltOnline!=online&&(online||!irSigningIn())&&
            gLr2SelectFadeAt==Lr2SelectClock::time_point{}&&!lr2SkinSelectShowing()&&!lr2KeyConfigShowing();
        if(rebuild) {
            gLr2SelectActive=false;
            resetLr2SelectControls();
            gCompositionPresenter.reset();
        }
        if(!gLr2SelectAttempted||rebuild) {
            gLr2SelectAttempted=true;
            gBeatorajaSelectSkin.clear();
            gBeatorajaSelectBuiltOnline=online;
            soluthm::skin::beatoraja::setLoadOnline(online);
            const auto error=gBeatorajaSelectSkin.load(file,std::max(1,width),std::max(1,height),soluthm::skin::ScreenKind::Select);
            gBeatorajaSelectReadsOnline=soluthm::skin::beatoraja::loadReadOnline();
            soluthm::skin::beatoraja::setLoadOnline(false);
            if(error) {
                appendSkinLog("beatoraja select: "+error->path+": "+error->message);
                gBeatorajaSelectSkin.clear();
            } else {
                for(const auto& warning:gBeatorajaSelectSkin.warnings())logSkinWarning(warning);
                for(std::size_t i=0;i<beatorajaArtworkModes.size();++i)
                    gBeatorajaSelectMedia.artworkBoxes[i]=gBeatorajaSelectSkin.hasBox(beatorajaArtworkModes[i]);
                const auto* layout=gBeatorajaSelectSkin.screenLayout(soluthm::skin::ScreenKind::Select);
                gBeatorajaSelectNeedsAnalysis=layout&&std::any_of(layout->elements.begin(),layout->elements.end(),[](const auto& element){
                    const auto& layer=element.beatoraja;
                    return layer&&(layer->kind==soluthm::skin::BeatorajaLayer::Kind::Distribution||
                        soluthm::skin::beatorajaSelectLateNumber(layer->selectNumber)||layer->selectNumber==400||
                        std::any_of(layer->conditions.begin(),layer->conditions.end(),
                            [](int option){return std::abs(option)==178||std::abs(option)==179||std::abs(option)==1177;}));
                });
                gBeatorajaSelectFolderBars=layout&&std::any_of(layout->elements.begin(),layout->elements.end(),[](const auto& element){
                    return element.beatoraja&&element.beatoraja->kind==soluthm::skin::BeatorajaLayer::Kind::FolderLamps&&
                        element.beatoraja->barSlot>=0;
                });
            }
        }
        if(!gBeatorajaSelectSkin.active()){releaseLr2SelectControls();return false;}
        if(lr2SkinSelectShowing()&&presentLr2SkinSelect(width,height))return true;
        if(lr2KeyConfigShowing()&&presentLr2KeyConfig(width,height))return true;
        if(!gLr2SelectActive){
            started=Lr2SelectClock::now();
            rebuildBeatorajaFolderStats();
            invalidateSkinSelectBars();
            for(int i=1;i<=6;++i){
                gBeatorajaSelectSkin.setBeatorajaTimer(20+i,false);
                gBeatorajaSelectSkin.setBeatorajaTimer(30+i,false);
            }
            gBeatorajaSelectSkin.setBeatorajaTimer(1,false);
            gBeatorajaSelectSkin.enterScreen(soluthm::skin::ScreenKind::Select);
        }
        gLr2SelectActive=presentBeatorajaSelect(width,height);
        if(!gLr2SelectActive) {
            resetLr2SelectControls();
            gLr2SelectGpuFailed=true;
            reportLr2Failure(ScreenType::Select,file,L"GPU 출력 실패");
            gBeatorajaSelectSkin.releaseGpu();
            gCompositionPresenter.reset();
            InvalidateRect(gList,nullptr,FALSE);
        }
        if(!gLr2SelectActive||gCompositionPresenter.showing())releaseLr2SelectControls();
        if(gLr2SelectActive)hideHiddenSongsUnderSkin();
        return gLr2SelectActive;
    }
    if(!gLr2SelectAttempted) {
        gLr2SelectAttempted=true;
        Options options;
        options.screen=ScreenType::Select;
        options.initialOptions=lr2SelectLoadOptions();
        gLr2SelectScene=loadLr2Screen(file,options,{});
    }
    if(!gLr2SelectScene){releaseLr2SelectControls();return false;}
    if(!gLr2SelectActive){started=std::chrono::steady_clock::now();gLr2SelectRowCache={};}
    else if(lr2SkinSelectShowing()&&presentLr2SkinSelect(width,height))return true;
    else if(lr2KeyConfigShowing()&&presentLr2KeyConfig(width,height))return true;
    auto frame=[&]{FRAME_STAGE(Prepare);return captureLr2Select(*gLr2SelectScene,width,height);}();
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    gLr2SelectActive=presentLr2Screen(*gLr2SelectScene,elapsed,width,height,&frame);
    if(!gLr2SelectActive) {
        resetLr2SelectControls();
        gLr2SelectScene->releaseDevice();
        gLr2SelectGpuFailed=true;
        reportLr2Failure(ScreenType::Select,file,L"GPU 출력 실패");
        gCompositionPresenter.reset();
        InvalidateRect(gList,nullptr,FALSE);
    } else {
        gLr2RuntimeErrors[static_cast<std::size_t>(ScreenType::Select)].clear();
    }
    if(!gLr2SelectActive||gCompositionPresenter.showing())releaseLr2SelectControls();
    if(gLr2SelectActive)hideHiddenSongsUnderSkin();
    return gLr2SelectActive;
}

void setSelectSliderValue(int slider,float value) {
    if(slider==8&&gBeatorajaSelectSkin.active()) {
        // The ranking list; the very end would start it after its last row, so beatoraja ignores it.
        if(value>=0&&value<1)gSelectRankingOffset=static_cast<std::size_t>(value*float(irSkinView()->rowCount));
    } else if(slider==1) {
        const int count=ListView_GetItemCount(gList);
        if(count<=1)return;
        const int row=static_cast<int>(std::lround(double(value)*(count-1)));
        if(row!=ListView_GetNextItem(gList,-1,LVNI_SELECTED))
            selectSongListRow(row,row,false,std::chrono::milliseconds::zero());
    } else if(slider>=10&&slider<=16) {
        auto equalizer=AudioEngine::equalizer();
        int& gain=equalizer.gains[static_cast<std::size_t>(slider-10)];
        const int decibels=static_cast<int>(std::lround(value*2*EqualizerSettings::maxGainDb))-EqualizerSettings::maxGainDb;
        if(gain==decibels)return;
        gain=decibels;
        AudioEngine::setEqualizer(equalizer);
        gLr2SliderChanged=true;
    } else if(slider>=20&&slider<=25) {
        auto effector=AudioEngine::effector();
        auto& slot=effector.slots[static_cast<std::size_t>((slider-20)/2)];
        int& parameter=(slider-20)%2?slot.second:slot.first;
        const int percent=static_cast<int>(std::lround(value*100.f));
        if(parameter==percent)return;
        parameter=percent;
        AudioEngine::setEffector(effector);
        gLr2SliderChanged=true;
    } else if(slider==7) {
        scrollLr2SkinSelector(value);
    } else if(slider==26) {
        const int semitones=static_cast<int>(std::lround(value*2*PitchSettings::maxSemitones))-PitchSettings::maxSemitones;
        if(gPitch.semitones==semitones)return;
        gPitch.semitones=semitones;
        gLr2SliderChanged=true;
    } else if(slider>=17&&slider<=19) {
        const int channel=lr2VolumeChannels[slider-17];
        const int percent=static_cast<int>(std::lround(value*100.f));
        if(gVolumes[channel]==percent)return;
        gVolumes[channel]=percent;
        gAudio.setVolumes(gVolumes[0],gVolumes[1],gVolumes[2],gVolumes[3]);
        gLr2SliderChanged=true;
    }
    InvalidateRect(gWindow,nullptr,FALSE);
}

// An option panel button: the value moves through the settings controller, which applies and saves it
// like the settings screen. Off/on toggles remember the last "on" value for this run.
void pressLr2OptionButton(int id,bool increment) {
    static int laneCoverOn=0,hiddenOn=0,bgaOn=0,liftOn=0;
    switch(id) {
        case 40: {
            // LR2's order: GROOVE, SURVIVAL, DEATH, EASY, P-ATTACK, G-ATTACK.
            const std::size_t index=static_cast<std::size_t>(lr2GaugeCell(gGrooveGaugeMode));
            postSetting(ID_GROOVE_GAUGE,static_cast<int>(lr2GaugeOrder[(index+(increment?1:lr2GaugeOrder.size()-1))%lr2GaugeOrder.size()]));
            break;
        }
        case 75: postSetting(ID_AUTO_JUDGE_MODE,(gAutoJudgeMode+(increment?1:2))%3);break;
        case 57: postSetting(ID_SPEED,static_cast<int>(std::lround(gNoteSpeed*4))+(increment?1:-1));break;
        case 74: postSetting(ID_JUDGE_TIMING_OFFSET,gTimingOffsets.judgeMs+(increment?1:-1));break;
        case 55: {
            // Only the values the skin's picture shows (LR2 skins have five: OFF to MIN BPM, no CONSTANT).
            const int shown=gLr2SelectScene?gLr2SelectScene->buttonStates(55):0;
            const int count=shown>0?std::min(shown,bms::hiSpeedFixCount):bms::hiSpeedFixCount;
            const int current=static_cast<int>(gHiSpeedFix);
            const int next=current>=count?(increment?0:count-1):(current+(increment?1:count-1))%count;
            postSetting(ID_HI_SPEED_FIX,next);
            break;
        }
        case 46:
            if(gLaneCoverPercent>0)laneCoverOn=gLaneCoverPercent;
            postSetting(ID_LANE_COVER,gLaneCoverPercent>0?0:laneCoverOn>0?laneCoverOn:20);
            break;
        case 331:
            if(gJudgeLineOffset<0)liftOn=gJudgeLineOffset;
            postSetting(ID_JUDGE_POSITION,gJudgeLineOffset<0?0:liftOn<0?liftOn:-std::max(1,gWindowHeight/10));
            break;
        case 332:
            if(gLaneHiddenPercent>0)hiddenOn=gLaneHiddenPercent;
            postSetting(ID_LANE_HIDDEN,gLaneHiddenPercent>0?0:hiddenOn>0?hiddenOn:20);
            break;
        case 50: {
            // OFF -> HIDDEN -> SUDDEN -> HID+SUD -> LIFT -> SUD+LIFT (right click backwards). Each cover and LIFT
            // comes back at its last amount. LIFT is a raised judge line; turning it off returns the line to normal,
            // and a lowered line (a positive offset) is left alone.
            if(gLaneCoverPercent>0)laneCoverOn=gLaneCoverPercent;
            if(gLaneHiddenPercent>0)hiddenOn=gLaneHiddenPercent;
            if(gJudgeLineOffset<0)liftOn=gJudgeLineOffset;
            const bool lift=gJudgeLineOffset<0;
            const int current=lift?(gLaneCoverPercent>0?5:4):(gLaneHiddenPercent>0?1:0)+(gLaneCoverPercent>0?2:0);
            const int next=(current+(increment?1:5))%6;
            const bool hidden=next==1||next==3,cover=next==2||next==3||next==5,lifted=next>=4;
            postSetting(ID_LANE_HIDDEN,hidden?(hiddenOn>0?hiddenOn:20):0);
            postSetting(ID_LANE_COVER,cover?(laneCoverOn>0?laneCoverOn:20):0);
            if(lifted)postSetting(ID_JUDGE_POSITION,liftOn<0?liftOn:-std::max(1,gWindowHeight/10));
            else if(lift)postSetting(ID_JUDGE_POSITION,0);
            break;
        }
        case 72: {
            // OFF -> ON -> AUTOPLAY ONLY (right click backwards). OFF is brightness 0; it comes back at its last amount.
            if(gBgaBrightness>0)bgaOn=gBgaBrightness;
            const int current=gBgaBrightness<=0?0:gBgaAutoOnly?2:1;
            const int next=(current+(increment?1:2))%3;
            const int brightness=next==0?0:gBgaBrightness>0?gBgaBrightness:bgaOn>0?bgaOn:50;
            postSetting(ID_BGA_AUTO_ONLY,next==2?1:0);
            postSetting(ID_BGA_DARKNESS,brightness);
            break;
        }
        // Effector slot: 20-22 type, 23-25 on/off, 26-28 target.
        case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27: case 28: {
            auto effector=AudioEngine::effector();
            auto& slot=effector.slots[static_cast<std::size_t>((id-20)%3)];
            const auto step=[increment](int value,int count){return (value+(increment?1:count-1))%count;};
            if(id<23)slot.type=step(slot.type,EffectSettings::typeCount);
            else if(id<26) {
                // A slot switched on here also lifts the settings screen's effector switch.
                slot.on=!(effector.enabled&&slot.on);
                if(slot.on)effector.enabled=true;
            } else slot.target=step(slot.target,EffectSettings::targetCount);
            AudioEngine::setEffector(effector);
            saveDisplaySettings();
            break;
        }
        case 32: postSetting(ID_PITCH,gPitch.on?0:1);break;
        case 33:
            gPitch.type=(gPitch.type+(increment?1:PitchSettings::typeCount-1))%PitchSettings::typeCount;
            saveDisplaySettings();
            break;
        case 29: postSetting(ID_EQUALIZER,AudioEngine::equalizer().enabled?0:1);break;
        case 70: lr2ScoreGraph(!lr2ScoreGraph());break;
        case 73: lr2BgaExtend(!lr2BgaExtend());break;
        // Screen mode: window -> borderless -> fullscreen. Posted like the settings screen's choice, so the
        // window changes after this click is handled; the select scene redraws at the new size.
        case 80: postSetting(ID_SCREEN_MODE,(gScreenMode+(increment?1:2))%3);break;
        case 10: cycleDifficultyFilter(increment);break;
        case 42:
            postSetting(ID_LANE_OPTION,(static_cast<int>(gLaneOption)+(increment?1:bms::laneOptionCount-1))%bms::laneOptionCount);
            break;
        case 43:
            postSetting(ID_LANE_OPTION_2P,(static_cast<int>(gLaneOption2P)+(increment?1:bms::laneOptionCount-1))%bms::laneOptionCount);
            break;
        case 44: postSetting(ID_AUTO_SCRATCH,gAutoScratch?0:1);break;
        // LR2 has two buttons for the DP option: FLIP (54) on / off, and BATTLE (56) off, BATTLE, L-ASSIST, G-BATTLE.
        case 54: postSetting(ID_DP_OPTION,static_cast<int>(gDpOption==bms::DpOption::Flip?bms::DpOption::Off:bms::DpOption::Flip));break;
        case 56: {
            const auto next=gDpOption==bms::DpOption::Battle?(increment?bms::DpOption::LAssist:bms::DpOption::Off):
                gDpOption==bms::DpOption::LAssist?(increment?bms::DpOption::Ghost:bms::DpOption::Battle):
                gDpOption==bms::DpOption::Ghost?(increment?bms::DpOption::Off:bms::DpOption::LAssist):
                increment?bms::DpOption::Battle:bms::DpOption::Ghost;
            postSetting(ID_DP_OPTION,static_cast<int>(next));
            break;
        }
        case 45: postSetting(ID_AUTO_SCRATCH_2P,gAutoScratch2P?0:1);break;
        case 90: cycleSelectedFavorite(increment);break;
        case 170: case 171: case 172: case 173: case 174: case 175: case 176: case 177: case 180: case 185: case 190:
        case 220: case 221: case 222: case 223: case 224: case 225: case 226: case 227: case 228: case 229:
            pressLr2SkinSelector(id,increment);
            break;
        case 77: gTargetKind=bms::nextTargetKind(gTargetKind,increment);saveDisplaySettings();break;
        case 76:
            gDefaultTargetRate=std::clamp(gDefaultTargetRate+(increment?1:-1),bms::minDefaultTargetRate,bms::maxDefaultTargetRate);
            saveDisplaySettings();
            break;
    }
}

// Select #STARTINPUT: keys, clicks and the wheel do nothing until the scene has been up that long.
// Swallows the message while locked; lr2SelectInput and the list never see it.
bool lr2SelectInputLocked(UINT message) {
    if(!gLr2SelectActive||gLoading||gPlaying||gShowingResult||gSettingsWindow||
       lr2SkinSelectShowing()||lr2KeyConfigShowing())return false;
    switch(message) {
    case WM_KEYDOWN: case WM_CHAR: case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: case WM_MOUSEWHEEL: break;
    default: return false;
    }
    if(gLr2SelectFadeAt!=Lr2SelectClock::time_point{})return true;
    const double age=std::chrono::duration<double,std::milli>(Lr2SelectClock::now()-gLr2SelectShownAt).count();
    const int input=gBeatorajaSelectSkin.active()?gBeatorajaSelectSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).input:
        gLr2SelectScene?gLr2SelectScene->startInputMilliseconds():0;
    return soluthm::skin::lr2::sceneInputLocked(input,age);
}

// Select MOUSECURSOR: over the client area the skin draws the cursor, so the system one is hidden.
bool lr2SelectSetCursor(LPARAM lParam) {
    if(LOWORD(lParam)!=HTCLIENT||!gLr2SelectActive||!gLr2SelectScene||
       !(lr2SkinSelectShowing()?lr2SkinSelectHasCursor():lr2KeyConfigShowing()?lr2KeyConfigHasCursor():gLr2SelectScene->hasMouseCursor())||
       gLoading||gPlaying||gShowingResult||gSongInfoVisible||gSettingsWindow)return false;
    SetCursor(nullptr);
    return true;
}

// Play #STARTINPUT: while the LR2 play scene's lead-in is younger than it, the loading keys
// (Esc cancels, Enter skips the intro) are ignored.
bool lr2PlayInputLocked() {
    if(!gLr2PlayScene||gLr2GpuFailed||gLr2Play.leadInFailed)return false;
    return soluthm::skin::lr2::sceneInputLocked(gLr2PlayScene->startInputMilliseconds(),gLr2Play.leadInAge());
}

// Opens option panel 1-6 or closes the open one (0), with the skin's panel timers and sounds.
void setLr2SelectPanel(int panel) {
    const int old=gLr2SelectPanel;
    if(panel==old)return;
    const auto now=Lr2SelectClock::now();
    if(old) {
        gLr2PanelOpened[old-1]={};
        gLr2PanelClosed[old-1]=now;
        gBeatorajaSelectSkin.setBeatorajaTimer(20+old,false);
        gBeatorajaSelectSkin.setBeatorajaTimer(30+old,true,true);
    }
    gLr2SelectPanel=panel;
    if(panel) {
        gLr2PanelClosed[panel-1]={};
        gLr2PanelOpened[panel-1]=now;
        gBeatorajaSelectSkin.setBeatorajaTimer(30+panel,false);
        gBeatorajaSelectSkin.setBeatorajaTimer(20+panel,true,true);
    }
    triggerSystemSound(panel?bms::SystemSound::OptionOpen:bms::SystemSound::OptionClose);
}

void openSkinSelectScreen(); // SkinSelectScreen.inl, included later with the settings window
void openKeyConfigScreen(); // KeyConfigScreen.inl, likewise
// Buttons that step through values, which a right click steps backwards.
bool lr2SteppingButton(int id) {return id==190||(id>=220&&id<=229)||id==33||(id>=20&&id<=22)||(id>=26&&id<=28)||id==10||id==11||id==12||id==50||id==72||id==90||id==75||id==80||id==40||id==42||id==43||id==55||id==57||id==74||id==76||id==77;}

void rebuildSongRows(int preferred);
void applySongSearch(std::wstring word) {
    if(word==gSongSearch)return;
    const int previous=gSongSelection.selectedGroupIndex();
    gSongSearch=std::move(word);
    gQuery=bms::SongQuery(bms::toLower(gSongSearch));
    gBrowseSelections.fill(-1);
    gBrowseSelections[gShowHiddenCharts?1:0]=previous;
    rebuildSongRows(previous);
    setStatus(!gQuery.error.empty()?gQuery.error:gSongSearch.empty()?std::wstring(L"검색 해제"):uiFormat(L"검색: {0}",gSongSearch));
}
// Typing the search word: characters filter the list as they are typed, Backspace deletes, Enter keeps
// the word and stops typing, Esc clears it. Keys do nothing else meanwhile (Enter does not start a song).
bool lr2SearchInput(UINT message,WPARAM wParam) {
    if(message==WM_CHAR) {
        const wchar_t c=static_cast<wchar_t>(wParam);
        if(c>=0x20&&c!=0x7f&&gSongSearch.size()<64)applySongSearch(gSongSearch+c);
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    if(message==WM_KEYDOWN) {
        if(wParam==VK_RETURN){
            gLr2SearchEditing=false;
            if(!gSongSearch.empty()){
                wchar_t previous[128]{};
                for(int i=8;i>1;--i){
                    GetPrivateProfileStringW(L"Search",std::to_wstring(i-1).c_str(),L"",previous,128,gSettingsFile.c_str());
                    WritePrivateProfileStringW(L"Search",std::to_wstring(i).c_str(),previous,gSettingsFile.c_str());
                }
                WritePrivateProfileStringW(L"Search",L"1",gSongSearch.c_str(),gSettingsFile.c_str());
            }
        }
        else if(wParam==VK_ESCAPE){gLr2SearchEditing=false;applySongSearch({});}
        else if(wParam==VK_BACK&&!gSongSearch.empty())applySongSearch(gSongSearch.substr(0,gSongSearch.size()-1));
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    return message==WM_KEYUP||message==WM_SYSCHAR;
}

// Starts or ends the LR2 key timer a lane key stands for. False when the key stands for none.
bool lightLr2SelectKey(UINT message,WPARAM wParam,LPARAM lParam) {
    const int key=lr2SelectKey(wParam,lParam);
    if(key<0)return false;
    auto& down=gLr2KeyDown[static_cast<std::size_t>(key)];
    if(message==WM_KEYUP)down={};
    else if(down==Lr2SelectClock::time_point{}) {
        down=Lr2SelectClock::now();
        gLr2KeyVk[static_cast<std::size_t>(key)]=wParam==VK_SHIFT?
            MapVirtualKeyW((static_cast<UINT>(lParam)>>16)&0xff,MAPVK_VSC_TO_VK_EX):static_cast<UINT>(wParam);
    }
    InvalidateRect(gWindow,nullptr,FALSE);
    return true;
}

// Help buttons 200-206, in the order of a skin's #HELPFILE list: select screen, then panels 1-6. The texts are
// Soluthm's own, as LR2's files describe features it does not have.
void showLr2Help(int topic) {
    struct Help {const wchar_t* title;const wchar_t* text;};
    static constexpr std::array<Help,7> helps{{
        {L"선곡 화면",
         L"곡 이동: 방향키, 마우스 휠, 곡 바 클릭\n플레이: Enter 또는 곡 바 더블클릭\n"
         L"검색: 검색 칸을 클릭해 입력합니다. Enter는 유지, Esc는 지우기입니다.\n"
         L"패널의 값은 클릭해 바꾸며, 여러 값을 넘기는 버튼은 오른쪽 클릭이 반대 방향입니다."},
        {L"플레이 옵션",
         L"게이지, 레인 배치(미러·랜덤 등), 배속, HI-SPEED FIX, 레인 커버, 오토 스크래치를 고릅니다.\n"
         L"오토 스크래치를 켠 플레이는 기록을 저장하지 않습니다."},
        {L"시스템 옵션 · 스킨",
         L"스코어 그래프, 기본 타깃, BGA, 판정 타이밍과 자동 조정, 레인 커버, 화면 모드를 바꿉니다.\n"
         L"리플레이는 최고 점수·최근·최소 미스·최대 콤보 4칸에 저장합니다.\n"
         L"SKIN&SOUNDSET은 스킨 선택 화면, KEY CONFIG는 키 설정 화면을 엽니다.\n"
         L"패널 안에서 바꾼 선곡 스킨은 패널을 닫을 때 적용됩니다."},
        {L"기록",
         L"선택한 채보의 저장된 기록을 보여 줍니다.\n"
         L"오토플레이, 연습, 리플레이, 속도를 바꾼 플레이는 기록에 남지 않습니다."},
        {L"태그 정보",
         L"선택한 채보의 제목, 아티스트, 장르, 레벨을 보여 줍니다. 읽기 전용이며 편집할 수 없습니다."},
        {L"이펙터",
         L"볼륨, 7밴드 이퀄라이저, FX 1~3(종류·대상·값), PITCH를 조절합니다.\n"
         L"PITCH는 다음 플레이부터 적용됩니다. FREQ와 BGM SPEED로 속도가 바뀌면 기록과 리플레이를 저장하지 않습니다."},
        {L"플레이어 정보",
         L"저장된 기록을 합산한 플레이 횟수, 클리어 수, 판정 수를 보여 줍니다."},
    }};
    if(topic<0||topic>=static_cast<int>(helps.size()))return;
    gLr2KeyDown={}; // Keys released while the box is up never reach the select screen.
    const auto& help=helps[static_cast<std::size_t>(topic)];
    uiMessageBox(gWindow,help.text,uiFormat(L"도움말 · {0}",uiText(help.title)),MB_OK);
}



// NO MINE and LEGACY NOTE live with the play tools ([PlayTools]); LEGACY also changes which records a chart
// shows, so the lists are rebuilt as for the LN mode.
void toggleBeatorajaPlayTool(const wchar_t* key,bool on) {
    if(!WritePrivateProfileStringW(L"PlayTools",key,on?L"1":L"0",gSettingsFile.c_str())){setStatus(L"설정 저장 실패");return;}
    gScoreSource=0;
    loadPlayRecords();
    rebuildChartRecordKeys();
    rebuildSongRows(selectedGroupIndex());
}

// EXPAND JUDGE, JUDGE AREA, EX NOTE and EX LONG NOTE ([PlayTools]); none of them changes which records a chart
// shows (an assisted play is simply not a record), so the lists stay as they are.
bool saveBeatorajaExtraTool(const wchar_t* key,int value) {
    if(WritePrivateProfileStringW(L"PlayTools",key,std::to_wstring(value).c_str(),gSettingsFile.c_str()))return true;
    setStatus(L"설정 저장 실패");
    return false;
}

// HI-SPEED ADJUST keys (both + 4 / 6): the FLOATING green target, 1 per press. Without FLOATING nothing changes.
void stepBeatorajaDuration(int direction) {
    if(gGreenTarget<=0){setStatus(L"FLOATING(녹색 숫자 고정)이 꺼져 있습니다");return;}
    const int next=std::clamp(gGreenTarget+direction,1,2000);
    if(next==gGreenTarget)return;
    if(!WritePrivateProfileStringW(L"PlayTools",L"Green",std::to_wstring(next).c_str(),gSettingsFile.c_str())){setStatus(L"설정 저장 실패");return;}
    gGreenTarget=next;
    setStatus(L"GREEN "+std::to_wstring(next));
    InvalidateRect(gWindow,nullptr,FALSE);
}

void pressBeatorajaSelectButton(int id,bool forward);
// ASSIST OPTION keys 1-7 (SELECT held): beatoraja's 301-307 in key order.
void pressBeatorajaAssistKey(int key) {
    if(key<1||key>7)return;
    pressBeatorajaSelectButton(300+key,true);
}

void pressBeatorajaSelectButton(int id,bool forward) {
    if(id>=1&&id<=6){
        setLr2SelectPanel(gLr2SelectPanel==id?0:id);
        return;
    }
    switch(id){
    case 11:cycleKeyModeFilter(forward);break;
    case 12:case 312:cycleSongSort(forward);break;
    case 308:cycleLnChoice(forward);break;
    case 13:case 14:
        resetLr2SelectControls();
        if(id==13)openKeyConfigScreen();else openSkinSelectScreen();
        return;
    case 15:beginSelectedChart();return;
    case 16:beginSelectedChart(false,true);return;
    case 210:gLr2KeyDown={};openInternetRanking();return;
    case 17:{
        const int index=selectedIndex();
        if(index>=0&&static_cast<std::size_t>(index)<gCharts.size()){
            const auto& chart=gCharts[static_cast<std::size_t>(index)];
            gBeatorajaSelectMedia.openDocument=chart.path.parent_path();
            gBeatorajaSelectMedia.updateDocument(&chart,true);
        }
        return;
    }
    case 211:case 212:{ // read the song's folder again, open it in Explorer
        const int index=selectedIndex();
        if(index<0||static_cast<std::size_t>(index)>=gCharts.size())return;
        const auto folder=gCharts[static_cast<std::size_t>(index)].path.parent_path();
        if(folder.empty())return;
        if(id==212)ShellExecuteW(gWindow,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        else if(!gLoading){gSongPreview.clearCache();gBrowseAudioKey.clear();startLibraryValidation(folder);}
        return;
    }
    case 19:startSelectedReplay(bms::ReplaySlot::Best);return;
    case 316:startSelectedReplay(bms::ReplaySlot::Last);return;
    case 317:startSelectedReplay(bms::ReplaySlot::FewestMisses);return;
    case 318:startSelectedReplay(bms::ReplaySlot::LongestCombo);return;
    case 315:openPracticeSetup();return;
    case 40:{
        constexpr std::array gauges{GrooveGaugeMode::AssistEasy,GrooveGaugeMode::Easy,GrooveGaugeMode::Normal,
            GrooveGaugeMode::Hard,GrooveGaugeMode::ExHard,GrooveGaugeMode::Hazard};
        const auto next=(static_cast<std::size_t>(beatorajaGaugeType(gGrooveGaugeMode))+(forward?1:gauges.size()-1))%gauges.size();
        postSetting(ID_GROOVE_GAUGE,static_cast<int>(gauges[next]));
        break;
    }
    case 78:
        postSetting(ID_GAUGE_AUTO_SHIFT,(gGaugeAutoShift+(forward?1:gaugeAutoShiftCount-1))%gaugeAutoShiftCount);
        break;
    case 341:
        postSetting(ID_GAUGE_SHIFT_BOTTOM,(gGaugeShiftBottom+(forward?1:gaugeShiftBottomCount-1))%gaugeShiftBottomCount);
        break;
    case 54: { // beatoraja: one button over its four (it has no G-BATTLE)
        constexpr int choices=static_cast<int>(bms::DpOption::Ghost);
        const int current=gDpOption==bms::DpOption::Ghost?0:static_cast<int>(gDpOption);
        postSetting(ID_DP_OPTION,(current+(forward?1:choices-1))%choices);
        break;
    }
    case 301:if(saveBeatorajaExtraTool(L"ExpandJudge",!gExpandJudge)){gExpandJudge=!gExpandJudge;setStatus(gExpandJudge?L"EXPAND JUDGE ON"+uiText(L" (기록되지 않음)"):L"EXPAND JUDGE OFF");}break;
    case 303:if(saveBeatorajaExtraTool(L"JudgeArea",!gJudgeArea)){gJudgeArea=!gJudgeArea;setStatus(gJudgeArea?L"JUDGE AREA ON":L"JUDGE AREA OFF");}break;
    case 350:{
        const int next=(gExtraNoteDepth+(forward?1:bms::extraNoteMaxDepth))%(bms::extraNoteMaxDepth+1);
        if(saveBeatorajaExtraTool(L"ExtraNote",next)){gExtraNoteDepth=next;setStatus(next?L"EX NOTE ADD LEVEL "+std::to_wstring(next)+uiText(L" (기록되지 않음)"):L"EX NOTE OFF");}
        break;
    }
    case 353:{
        constexpr const wchar_t* names[]{L"OFF",L"REMOVE LN",L"ADD LN",L"ADD CN",L"ADD HCN",L"ADD ALL"};
        static_assert(std::size(names)==bms::extraLongNoteCount);
        const int next=(gExtraLongNote+(forward?1:bms::extraLongNoteCount-1))%bms::extraLongNoteCount;
        if(saveBeatorajaExtraTool(L"ExtraLongNote",next)){gExtraLongNote=next;setStatus(std::wstring(L"EX LONG NOTE ")+names[next]+uiText(next&&next!=2?L" (기록되지 않음)":L""));}
        break;
    }
    case 304:toggleBeatorajaPlayTool(L"Legacy",!gLegacy);setStatus(gLegacy?L"LEGACY NOTE ON":L"LEGACY NOTE OFF");break;
    case 305:postSetting(ID_PROCESSED_NOTE,gMarkProcessedNotes?0:1);break;
    case 306:postSetting(ID_BPM_GUIDE,gBpmGuide?0:1);break;
    case 307:toggleBeatorajaPlayTool(L"NoMine",!gNoMine);setStatus(gNoMine?L"NO MINE ON":L"NO MINE OFF");break;
    case 302:case 400:
        postSetting(ID_HI_SPEED_FIX,static_cast<int>(gHiSpeedFix==bms::HiSpeedFix::Constant?
            bms::HiSpeedFix::Off:bms::HiSpeedFix::Constant));
        break;
    case 42:case 43:{
        // beatoraja's random button steps through its own cell order (OFF, MIRROR, RANDOM, R-RANDOM, S-RANDOM,
        // SPIRAL, H-RANDOM, ALL-SCR, RANDOM-EX, S-RANDOM-EX), not Soluthm's saved order. CROSS and ADAPTIVE RANDOM
        // have no cell and show as RANDOM, so they come right after RANDOM.
        using bms::LaneOption;
        constexpr std::array order{LaneOption::Off,LaneOption::Mirror,LaneOption::Random,LaneOption::Cross,LaneOption::Adaptive,
            LaneOption::RRandom,LaneOption::SRandom,LaneOption::Spiral,LaneOption::HRandom,LaneOption::AllScr,
            LaneOption::RandomEx,LaneOption::SRandomEx};
        static_assert(order.size()==bms::laneOptionCount);
        const auto current=id==42?gLaneOption:gLaneOption2P;
        const auto at=static_cast<std::size_t>(std::find(order.begin(),order.end(),current)-order.begin());
        const auto next=order[at>=order.size()?0:(at+(forward?1:order.size()-1))%order.size()];
        postSetting(id==42?ID_LANE_OPTION:ID_LANE_OPTION_2P,static_cast<int>(next));
        break;
    }
    case 75:{
        // beatoraja: notes display timing auto adjust on / off. Turning it on brings back the last mode used
        // (SUGGEST or REALTIME); with none yet, REALTIME, which adjusts during play as beatoraja does.
        static int lastOn=bms::AutoJudgeAdjuster::Realtime;
        if(gAutoJudgeMode!=bms::AutoJudgeAdjuster::Off)lastOn=gAutoJudgeMode;
        postSetting(ID_AUTO_JUDGE_MODE,gAutoJudgeMode!=bms::AutoJudgeAdjuster::Off?bms::AutoJudgeAdjuster::Off:lastOn);
        break;
    }
    case 10:case 55:case 72:case 74:case 76:case 77:case 90:case 331:case 332:
        pressLr2OptionButton(id,forward);break;
    case 330:pressLr2OptionButton(46,forward);break;
    case soluthm::skin::beatoraja::beatorajaBmzDailyResetAction:resetDailyStats();break;
    case soluthm::skin::beatoraja::soluthmAccuracyLimitAction:{
        const int count=static_cast<int>(accuracyLimitLabels.size());
        postSetting(ID_ACCURACY_LIMIT,(static_cast<int>(gAccuracyLimit)+(forward?1:count-1))%count);
        break;
    }
    default:return;
    }
    triggerSystemSound(bms::SystemSound::OptionChange);
}

bool selectSkinListRow(int row) {
    const int count=ListView_GetItemCount(gList);
    if(row<0||row>=count)return false;
    const double position=gSongListScroll.positionAt(Lr2SelectClock::now());
    const auto cycle=std::llround((position-row)/count);
    return selectSongListRow(row,row+cycle*count);
}

bool beatorajaSelectMouse(HWND window,UINT message,LPARAM lParam) {
    if(message<WM_MOUSEFIRST||message>WM_MOUSELAST)return false;
    const bool left=message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK;
    const bool right=message==WM_RBUTTONDOWN;
    if(!left&&!right&&(!gBeatorajaSelectDrag||(message!=WM_MOUSEMOVE&&message!=WM_LBUTTONUP)))return true;
    POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
    if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
    const auto x=static_cast<float>(point.x),y=static_cast<float>(point.y);
    if(gBeatorajaSelectDrag){
        if(!right)setSelectSliderValue(gBeatorajaSelectDrag->slider,gBeatorajaSelectDrag->sliderPosition(x,y));
        if(message==WM_LBUTTONUP)finishLr2SliderDrag();
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    if(left)gLr2SearchEditing=false;
    if(const auto control=gBeatorajaSelectSkin.beatorajaSelectControlAt(x,y)){
        SetFocus(gList);
        if(control->slider&&left){
            SetCapture(gWindow);
            gBeatorajaSelectDrag=control;
            setSelectSliderValue(control->slider,control->sliderPosition(x,y));
            if(GetCapture()!=gWindow)finishLr2SliderDrag();
        }else if(control->row>=0&&left){
            if(selectSkinListRow(control->row)&&message==WM_LBUTTONDBLCLK)beginSelectedChart();
        }else if(control->search&&left)gLr2SearchEditing=true;
        else if(message!=WM_LBUTTONDBLCLK){
            const int direction=control->direction(x,y,right);
            if(control->button)pressBeatorajaSelectButton(control->button,direction>0);
            else if(control->action){
                const auto volumes=gBeatorajaSelectSkin.activateBeatorajaSelect(control->action,direction,gBeatorajaSelectData.snapshot());
                for(std::size_t channel=0;channel<volumes.size();++channel)
                    if(volumes[channel])setSelectSliderValue(17+static_cast<int>(channel),static_cast<float>(*volumes[channel]));
                if(std::exchange(gLr2SliderChanged,false))saveDisplaySettings();
            }
        }
    }
    InvalidateRect(gWindow,nullptr,FALSE);
    return true;
}

bool lr2SelectInput(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if((gLr2SliderDrag||gBeatorajaSelectDrag)&&(message==WM_CAPTURECHANGED||message==WM_CANCELMODE)) {
        finishLr2SliderDrag();
        return false;
    }
    if(!gLr2SelectActive||(!gLr2SelectScene&&!gBeatorajaSelectSkin.active())||gLoading||gPlaying||gShowingResult||
       gSongInfoVisible||gSettingsWindow)return false;
    if(lr2SkinSelectShowing())return lr2SkinSelectMouse(window,message,wParam,lParam);
    if(lr2KeyConfigShowing())return lr2KeyConfigMouse(window,message,wParam,lParam);
    if(gLr2SearchEditing&&lr2SearchInput(message,wParam))return true;
    // Lane keys only light the skin's key timers; the keys keep their usual meaning.
    if(message==WM_KEYDOWN||message==WM_KEYUP) {
        if(gLr2SelectScene)lightLr2SelectKey(message,wParam,lParam);
        return false;
    }
    if(message==WM_MOUSEWHEEL) {
        scrollSongListWheel(GET_WHEEL_DELTA_WPARAM(wParam));
        return true;
    }
    if(gBeatorajaSelectSkin.active())return beatorajaSelectMouse(window,message,lParam);
    // Right click turns a stepping button the other way (hi-speed down, the previous gauge, ...).
    if((message==WM_RBUTTONDOWN||message==WM_RBUTTONDBLCLK)&&!gLr2SliderDrag) {
        POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
        if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
        const auto control=gLr2SelectScene->selectControlAt(float(point.x),float(point.y));
        if(!control||!lr2SteppingButton(control->button))return true; // The .semaskin has no say here.
        SetFocus(gList);
        if(control->button==11)cycleKeyModeFilter(false);
        else if(control->button==12)cycleSongSort(false);
        else pressLr2OptionButton(control->button,false);
        triggerSystemSound(bms::SystemSound::OptionChange);
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    const bool press=message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK;
    // While the LR2 select scene is shown, the .semaskin under it (song list rows, shortcut slots,
    // hover) gets no mouse input at all; keyboard keys keep their usual meaning.
    const bool mouse=message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST;
    if(!press&&(!gLr2SliderDrag||(message!=WM_MOUSEMOVE&&message!=WM_LBUTTONUP)))return mouse;
    POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
    if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
    if(!press) {
        setSelectSliderValue(gLr2SliderDrag->slider,gLr2SliderDrag->sliderPosition(float(point.x),float(point.y)));
        if(message==WM_LBUTTONUP)finishLr2SliderDrag();
        return true;
    }
    // A click anywhere stops typing the search word; a click on it starts typing again.
    gLr2SearchEditing=false;
    if(const auto control=gLr2SelectScene->selectControlAt(float(point.x),float(point.y))) {
        SetFocus(gList);
        if(control->textField==30) {
            gLr2SearchEditing=true;
            InvalidateRect(gWindow,nullptr,FALSE);
            return true;
        }
        if(control->row>=0) {
            if(selectSkinListRow(control->row)) {
                if(message==WM_LBUTTONDBLCLK)beginSelectedChart();
                else InvalidateRect(gWindow,nullptr,FALSE);
            }
        } else if(control->slider) {
            SetCapture(gWindow);
            gLr2SliderDrag=control;
            setSelectSliderValue(control->slider,control->sliderPosition(float(point.x),float(point.y)));
            if(GetCapture()!=gWindow)finishLr2SliderDrag();
        } else if(message==WM_LBUTTONDOWN) {
            const int id=control->button;
            if(id>=1&&id<=6) {
                setLr2SelectPanel(gLr2SelectPanel==id?0:id);
            } else if(id==11){cycleKeyModeFilter(control->increment(float(point.x),float(point.y)));triggerSystemSound(bms::SystemSound::OptionChange);}
            else if(id==12){cycleSongSort(control->increment(float(point.x),float(point.y)));triggerSystemSound(bms::SystemSound::OptionChange);}
            else if(id==15)beginSelectedChart();
            else if(id==16)beginSelectedChart(false,true); // Autoplay.
            else if(id==19)startSelectedReplay(gSelectReplaySlot,true);
            else if(id==13||id==14) {
                // LR2/beatoraja: 13 is KEY CONFIG, 14 is SKIN SELECT.
                resetLr2SelectControls();
                if(id==13)openKeyConfigScreen();else openSkinSelectScreen();
                return true;
            } else if(id==210) {
                gLr2KeyDown={}; // Keys released while the window is up never reach the select screen.
                openInternetRanking();
            } else if(id>=200&&id<=206) {
                showLr2Help(id-200);
            } else {pressLr2OptionButton(id,control->increment(float(point.x),float(point.y)));triggerSystemSound(bms::SystemSound::OptionChange);}
            InvalidateRect(gWindow,nullptr,FALSE);
        }
        return true;
    }
    return true;
}
