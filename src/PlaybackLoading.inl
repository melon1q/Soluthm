// Included after loading worker setup; shares the existing UI-owned engine state.
// The play's gauge, on the first start and on a restart. Practice uses the gauge its setup chose.
void configurePlayGauge(const bms::Chart& chart) {
    if(gPractice.enabled) {
        const auto count=bms::judgementNoteCount(chart);
        gGrooveGauge.configurePractice(count,gPractice.gaugeKind(),gPractice.gaugeProfile(),bms::chartTotal(chart,count),gPractice.gaugeValue);
        return;
    }
    if(gCourse.running()&&gCourse.constraints().gaugeKeys){
        using namespace soluthm::independent_gauge;
        const int keys=gCourse.constraints().gaugeKeys;
        const auto count=bms::judgementNoteCount(chart);
        gGrooveGauge.configureCourse(count,playGaugeMode(),keys==5?Profile::FiveKeys:keys==9?Profile::Pms:Profile::SevenKeys,bms::chartTotal(chart,count));
        return;
    }
    gGrooveGauge.setAutoShift(playGaugeAutoShift(),playGaugeShiftBottom());
    bms::configurePlaybackGauge(gGrooveGauge,chart,playGaugeMode(),false);
    if(gChartOptions.gaugeAuthored&&!gCourse.running())gGrooveGauge.configureAuthored(gChartOptions.gameLevel,gChartOptions.extra);
}

void indexLaneNotes(const bms::Chart& chart) {
    gLongNoteIndex = {};
    for (auto& indices : gLaneNoteIndices) indices.clear();
    for (size_t i = 0; i < chart.notes.size(); ++i)
        if (chart.notes[i].lane >= 0 && chart.notes[i].lane < bms::maxLanes)
            gLaneNoteIndices[static_cast<size_t>(chart.notes[i].lane)].push_back(i);
}

bool prepareSelectedChartData(bool deferred=false) {
    gPlayArtworkStale=true;
    gAdaptivePlan.reset();
    if(gPlaybackLoad.phase()!=bms::PlaybackLoadPhase::PreparingPlay)return false;
    if(!bms::gameplayModeAllowed(gLoadResult.chart)){
        const auto reason=bms::gameplayModeBlockReason(gLoadResult.chart);
        setStatus(reason);return false;
    }
    const int index = gLoadResult.index;
    if(index<0||index>=static_cast<int>(gCharts.size()))return false;
    gActiveChartIndex = index;
    gLoadResult.chart.partialLoad = gLoadResult.chart.partialLoad || gCharts[static_cast<size_t>(index)].partialLoad;
    appendPartialLoadReason(gLoadResult.chart, gCharts[static_cast<size_t>(index)].partialLoadReason);
    gLoadResult.chart.previewStartSeconds = gCharts[static_cast<size_t>(index)].previewStartSeconds;
    gLoadResult.chart.previewDurationSeconds = gCharts[static_cast<size_t>(index)].previewDurationSeconds;
    // What the DP option did to the parsed chart (nothing where it has no use). The entry it replaces is kept.
    gPlayDpOption = bms::dpOptionFromInt(gLoadResult.chart.dpOption);
    if (gPlayDpOption != bms::DpOption::Off || !ruleSuffix().empty() || gCourse.running() || gLoadResult.chart.extraChanged ||
        gLoadResult.chart.expandJudge) {
        gDpLibraryChart = std::move(gCharts[static_cast<size_t>(index)]);
        gDpLibraryIndex = index;
    }
    gCharts[static_cast<size_t>(index)] = std::move(gLoadResult.chart);
    gLr2ChartSummaries.erase(index);
    auto& playingChart = gCharts[static_cast<size_t>(index)];
    playingChart.courseJudgeLimit=gCourse.running()?gCourse.constraints().judgeLimit:0;
    gSpeedTransition={};
    gReopenOutput=gRecoverShared=false;
    gChartOptions=bms::forcedOptions(playingChart);gAuthoredCoverPercent=0;
    gBgaVideoStartSeconds = bms::bgaVideoStartSeconds(playingChart);
    if (gPractice.enabled) {
        loadPracticeSetup(playingChart);
        if (const auto& request = gPlaybackJob.previewPractice)
            gPractice.selectPreviewRange(request->start, request->end);
    }
    // The 1P lane option rearranges this play's freshly parsed notes; a restart keeps the arrangement.
    // Practice has its own lane options and never changes the saved ones.
    const auto recorded = gReplay ? gReplay : gGhost; // the arrangement of a replay, also when it is a ghost
    const bool correctSRandom=!recorded||recorded->sRandomCorrection==1;
    gPlayLaneOption = recorded ? bms::laneOptionFromInt(recorded->laneOption) : gRetry ? bms::laneOptionFromInt(gRetry->laneOption) :
        gPractice.enabled ? PracticeMode::laneChoice(gPractice.option1P) : gLaneOption;
    gPlayLaneSeed = recorded ? recorded->laneSeed : gRetry ? gRetry->laneSeed : (uint64_t(std::random_device{}()) << 32) ^ std::random_device{}();
    gPlayLaneOption2P = recorded ? bms::laneOptionFromInt(recorded->laneOption2P) : gRetry ? bms::laneOptionFromInt(gRetry->laneOption2P) :
        gPractice.enabled ? PracticeMode::laneChoice(gPractice.option2P) : gLaneOption2P;
    if (gCourse.running()) { // a class course limits what the lane options may do
        gPlayLaneOption = bms::laneOptionFromInt(bms::course::restrictLaneOption(gCourse.constraints(), static_cast<int>(gPlayLaneOption)));
        gPlayLaneOption2P = bms::laneOptionFromInt(bms::course::restrictLaneOption(gCourse.constraints(), static_cast<int>(gPlayLaneOption2P)));
    }
    // ADAPTIVE RANDOM is no option for a course, whose runs are records, nor for a side the chart does not have:
    // there it would only make the play unofficial.
    for(const int side:{0,1})
        if(auto& option=side?gPlayLaneOption2P:gPlayLaneOption;option==bms::LaneOption::Adaptive&&
            (gCourse.running()||bms::laneOptionKeys(playingChart,side).size()<2))option=bms::LaneOption::Off;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    loadLr2PlaySkin(playingChart); // after the lane options are decided: the skin's buttons show them
    // Only the battle screen shows a ghost: without it the play would go unrecorded for nothing.
    if (gGhost && !gLr2PlayScene) {
        const auto screen = lr2PlayScreen(playingChart.mode, true);
        if (screen && soluthm::skin::lr2::isBattleScreen(static_cast<int>(*screen))) { // one is assigned, and failed
            gReplayNotice = L"G-BATTLE: 배틀 스킨을 불러오지 못했습니다. 스킨을 바꾸거나 DP 옵션을 끄고 플레이하세요.";
            setStatus(gReplayNotice);
            return false;
        }
    }
#endif
    if (gPractice.enabled) {
        // The chart stays whole until a run starts: the section, FLIP and lane options are applied then.
        gPracticeOriginalChart.reset();
        showPracticeChart(index);
    } else {
        gArrangement=recorded?(recorded->trainer?std::to_wstring(recorded->trainer):L""):
            gCourse.running()?L"":bms::trainerMap(gTrainer,gPlayLaneSeed);
        if(!gArrangement.empty()){
            if(!bms::validTrainer(gArrangement))return false;
            gPlayLaneOption=bms::LaneOption::Random;
            if(!gGhost)WritePrivateProfileStringW(L"PlayTools",L"Last",gArrangement.c_str(),gSettingsFile.c_str());
        }
        if(!applyAdaptiveLanes(playingChart,recorded)){
            gReplayNotice=L"리플레이에 저장된 배치가 이 채보와 맞지 않아 재생할 수 없습니다.";
            setStatus(gReplayNotice);
            return false;
        }
        const auto actual=bms::applyLaneOption(playingChart,gPlayLaneOption,gPlayLaneSeed,0,gArrangement,correctSRandom);
        if(gReplay&&playingChart.mode==bms::ChartMode::SevenKey&&actual.size()==7){
            std::wstring lanes;
            for(auto lane:actual)lanes+=wchar_t(L'0'+lane);
            if(bms::validTrainer(lanes))WritePrivateProfileStringW(L"PlayTools",L"Replay",lanes.c_str(),gSettingsFile.c_str());
        }
        gBeatorajaLaneMap[0]=bms::laneArrangement(playingChart,0,gPlayLaneOption,actual);
        const auto actual2P=bms::applyLaneOption(playingChart, gPlayLaneOption2P, gPlayLaneSeed, 1,{},correctSRandom);
        gBeatorajaLaneMap[1]=bms::laneArrangement(playingChart,1,gPlayLaneOption2P,actual2P);
    }
    gPlayLayout = bms::replayLayoutFingerprint(playingChart);
    if (recorded && (recorded->layout != gPlayLayout || recorded->chartKey != chartRecordId(playingChart).key)) {
        gReplayNotice = gGhost ? L"고스트를 저장할 때와 채보 배치가 달라 G-BATTLE을 할 수 없습니다. DP 옵션을 끄고 플레이하세요."
            : L"리플레이를 저장할 때와 채보 배치가 달라 재생할 수 없습니다.";
        setStatus(gReplayNotice);
        return false;
    }
    rebuildPartialLoadSummary();
    // Before the resets below, which then clear what working out the ghost's play left behind.
    if (gGhost && !buildGhostTimeline(playingChart)) {
        gReplayNotice = L"고스트의 저장된 결과를 재현하지 못해 G-BATTLE을 할 수 없습니다. DP 옵션을 끄고 플레이하세요.";
        setStatus(gReplayNotice);
        return false;
    }
    if(gIrBattleRequested){
        if(gChartOptions.rate==1 && ruleSuffix().empty() && playJudgementProfile()==JudgementProfile::Normal)
            gIrBattleEx=onlineTarget(static_cast<int>(bms::judgementNoteCount(playingChart)));
        if(!gIrBattleEx){
            gReplayNotice=L"IR G-BATTLE: 라이벌 기록이 없습니다. 로그인과 일반 판정·기본 규칙을 확인하고 선곡에서 조회 후 다시 시도하세요.";
            setStatus(gReplayNotice);
            return false;
        }
    }
    gHit.assign(gCharts[static_cast<size_t>(index)].notes.size(), false);
    gLingeringLongNotes.clear();gReleasedLongNotes.clear();
    gResultScore.reset(static_cast<int>(bms::judgementNoteCount(gCharts[index])));
    gBattleTally.reset(static_cast<int>(bms::judgementNoteCount(gCharts[index])));
    gFeedback.reset();
    gPlayAbandoned=false;
    resetFailureEnding();
    configurePlayGauge(gCharts[index]);
    courseCarryGauge();
    gKeyBeams.reset();
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size())) {
        const auto layout=bms::chartLayout(gCharts[gActiveChartIndex],0,68,104);
        gKeyBeams.configure(layout);gFeedback.configure(layout);
    }
    gScratchDisc.reset();
    indexLaneNotes(gCharts[static_cast<size_t>(index)]);
    gMissScanIndex = 0;
    gAutoJudge.reset();gAutoJudgeUsedThisPlay=false;gAutoJudgePending=false;
    gPressed.fill(false);gKeyboardPressed.fill(false);gControllerPressed.fill(false);gController.mapper.reset();clearAccuracyRestart();
    gBgaKeyCounter.transition(gBgaKeyCountRetain);
    gHolds.fill(LongNoteHold{});
    resetMines();
    setPlayAutoLanes(playingChart);
    resetAutoPlay();
    // Like auto scratch, the guide stays off in a course and the no-input benchmark. Whether it is an assist needs the
    // fully parsed chart (a library row may hold metadata only), so it is decided here, before recording starts.
    gPlayBpmGuide = gPractice.enabled || (gBpmGuide && !gCourse.running() && !gNoInputBenchmark);
    gPlayBpmGuideAssist = gPlayBpmGuide && !gPractice.enabled && !gAutoplay && !gReplay && bms::tempoVaries(playingChart);
    gPlayExtraAssist = !gPractice.enabled && !gAutoplay && !gReplay && (playingChart.expandJudge || playingChart.extraAssist);
    resetReplaySession();
    gPlayhead = gPractice.enabled ? gPractice.playFromSeconds() : 0;
    gBgaEventIndex = 0;
    gBgaActiveImages.fill(L"");gBgaActiveImages[1]=L"00";
    gMissBgaUntil = 0;gPoorBgaStart=-1;
    startPlayBgaRaster(playingChart, deferred);
    gBgaBackplateDirty = true;
    updateBgaState(gCharts[static_cast<size_t>(index)], gPlayhead);
    gJudgementText.clear();
    gJudgementUntil = {};
    gComboPop.reset();
    gJudgementPop.reset();
    gTextRaster.clear(); gHudTextRaster.clear(); gHudMaskRaster.clear();
    ShowWindow(gList, SW_HIDE);
    ShowWindow(gFolder, SW_HIDE);
    ShowWindow(gStatus, SW_HIDE);
    ShowWindow(gInfo, SW_HIDE);
    ShowWindow(gHiddenSongs, SW_HIDE);
    ShowWindow(gResultNext, SW_HIDE);
    SetFocus(gWindow);
    // gPlaying stays false until audio output has successfully started.
    gTitleFadeOutStarted = {};
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(!deferred)prepareSkinForPlayback();
#endif
    return true;
}

bool startPreparedChart(bool notifyFailure=true) {
    if(!gPlaybackLoad.canStart()||gLoadCancelled||songEntryActive())return false;
    if(gPlaybackJob.active&&(!gPlaybackJob.consumed||!gPlaybackJob.gpuReady||!gBgaRaster.initialPrepared()))return false;
    const int index=gActiveChartIndex;
    std::wstring error;
    gSelectionAudio.stopDecision();
    prewarmPlayText(); // loading is over; rasterize judgement glyphs before the clock starts
    // Before the audio clock starts: the log line is a small file write on this thread.
    if(index>=0&&static_cast<size_t>(index)<gCharts.size()) {
        const std::wstring chartContext=std::wstring(gAutoplay?L"autoplay: ":gPractice.enabled?L"practice: ":L"play: ")+gCharts[static_cast<size_t>(index)].path.wstring();
        soluthm::crash::setContext(chartContext);soluthm::crash::log(chartContext);
    }
    applyAudioOutputMode();
    if (gPractice.enabled) {
        // Regular practice waits for key 1. A preview's selected range runs immediately.
        gPlaybackLoad.started();gPlaying=true;gLoading=false;beginPresentDiagnostics();
        gFpsEpoch = std::chrono::steady_clock::now();gFpsFrameCount = 0;gMeasuredFps = 0;
        enterPracticeStandby();
        if (gPractice.previewRange) startPracticeRun();
        return true;
    }
    gAudio.enableReplayClock(bool(gReplay));
    if (!startPlayAudio(0, error)) {
        setStatus(error);
        if(notifyFailure)uiMessageBox(gWindow, error, L"오디오 출력을 시작하지 못했습니다", MB_ICONERROR | MB_OK);
        gPlaybackLoad.fail();gLoading=false;showBrowseView();
        return false;
    }
    gPlaybackLoad.started();gPlaying=true;gLoading=false;beginPresentDiagnostics();
    gTimingStats.reset();
    announceOnlineTarget();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    emitSoluthmSkinEvent("play.start");
#endif
    triggerSystemSound(bms::SystemSound::PlayReady);
    gFpsEpoch = std::chrono::steady_clock::now();
    gFpsFrameCount = 0;
    gMeasuredFps = 0;
    gFrameStatistics.reset();
    BMS_PERF_SESSION(executableFolder() / L"BmsPlayer-performance.csv");
    gPlayhead = 0;
    gBgaEventIndex = 0;
    gBgaActiveImages.fill(L"");gBgaActiveImages[1]=L"00";
    updateBgaState(gCharts[static_cast<size_t>(index)], gPlayhead);
    gFramePacer.reset(gTargetFps);
    gGpuLimitMonitorHz = 0; gGpuSubmitLimiter.reset(); // the refresh rate may have changed
    InvalidateRect(gWindow, nullptr, TRUE);
    return true;
}

// Preserve automatic start for phase 2; a later UI can stop after ready().
void finishSelectedChart() {
    if(gLoadCancelled){gPlaybackLoad.cancel();gLoading=false;showBrowseView();return;}
    if(!gPlaybackLoad.beginPreparation())return;
    try {
        if(!prepareSelectedChartData()) {gPlaybackLoad.fail();gLoading=false;showBrowseView();return;}
        if(gLoadCancelled){gPlaybackLoad.cancel();gLoading=false;showBrowseView();return;}
        if(gPlaybackLoad.ready()){
#ifdef BMS_ENABLE_SKIN_BINDINGS
            emitSoluthmSkinEvent("play.ready");
#endif
            startPreparedChart();
        }
    }catch(...){gPlaybackLoad.fail();gLoading=false;showBrowseView();setStatus(L"플레이 준비 중 오류가 발생했습니다.");}
}
