// Included after PlaybackFrame.inl: runs the ghost's replay through the play's judgement while loading.

constexpr int ghostNoJudgement=-2; // gSkinJudgementGrade before a step that judges nothing

// Judges a replay from start to end without sound, screen or records. begin runs once everything is set up,
// observe after each step. The caller resets the play afterwards. False when the result is not the one the
// replay recorded.
bool judgeReplaySilently(const bms::Chart& chart,const std::shared_ptr<const bms::ReplayData>& replay,
                         const std::function<void()>& begin,const std::function<void(const bms::ReplayEvent&)>& observe) {
    const bool showingResult=std::exchange(gShowingResult,false);
    const bool autoScratch=std::exchange(gPlayAutoScratch,false); // the ghost pressed its own scratch
    const auto laneMs=std::exchange(gPlayLaneMs,{}); // the replay sets the offsets it was judged with
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto lr2State=gLr2Play;
#endif
    gGhostPass=true;
    gReplay=replay;
    const auto notes=static_cast<int>(bms::judgementNoteCount(chart));
    gHit.assign(chart.notes.size(),false);
    gLingeringLongNotes.clear();gReleasedLongNotes.clear();
    gResultScore.reset(notes);
    gBattleTally.reset(notes);
    gFeedback.reset();
    configurePlayGauge(chart); // the recorded gauge, as gReplay is set
    indexLaneNotes(chart);
    gHolds.fill(LongNoteHold{});
    gPressed.fill(false);
    resetMines();
    gAutoPlayCursor.clear();
    gReplayRecorder.reset(false);
    gReplayCursor.reset(gReplay);
    gReplayClock.reset();
    resetFailureEnding();
    clearAccuracyRestart();
    gMissScanIndex=0;gBenchmarkSoundIndex=0;gPlayhead=0;gPlayAbandoned=false;
    gPlaying=true;gPaused=false;
    gSkinJudgementGrade=ghostNoJudgement;
    if(begin)begin();
    runReplayUntil(chart,std::numeric_limits<double>::infinity(),false,observe);

    const bool same=gResultScore.exScore()==replay->exScore&&gResultScore.matchesRecorded(replay->judgements)&&
        static_cast<int>(gFeedback.maxCombo())==replay->maxCombo&&gResultScore.missCount()==replay->missCount;

    gPlaying=false;gPaused=false;
    gReplay.reset();
    gReplayCursor.reset(nullptr);
    gReplayClock.reset();
    gGhostPass=false;
    gShowingResult=showingResult;
    gPlayAutoScratch=autoScratch;
    gPlayLaneMs=laneMs;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gLr2Play=lr2State;
    gBeatorajaRecentJudges.reset();
#endif
    gBeatorajaJudgeBuckets.clear();gBeatorajaTimingBuckets.clear();gBeatorajaEarlyLate={};
    gBeatorajaJudgeOffsetMs=0;gBeatorajaEmptyPoor=false;gSkinJudgementGrade=-1;
    gTimingHint=gTimingHintScratch=gTimingHintKeys=0;
    gTimingStats.reset();
    gPlayAbandoned=false;
    resetFailureEnding();
    return same;
}

// Judges gGhost's replay and keeps the timeline.
bool buildGhostTimeline(const bms::Chart& chart) {
    bms::GhostState state;
    std::array<bool,bms::ghostLaneCount> pressed{};
    std::array<double,bms::ghostLaneCount> bomb{};bomb.fill(-1);
    std::array<std::pair<bool,std::size_t>,bms::ghostLaneCount> held{};
    std::size_t firstOpen=0,dropped=0;
    const auto capture=[&](const bms::ReplayEvent& event) {
        const double time=event.playhead;
        for(std::size_t lane=0;lane<bms::ghostLaneCount;++lane) {
            const auto& hold=gHolds[lane];
            const std::pair<bool,std::size_t> holding{hold.active(),hold.active()?hold.noteIndex():0};
            bool bombed=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
            bombed=gLr2Play.bomb[lane]!=bomb[lane];
            bomb[lane]=gLr2Play.bomb[lane];
#endif
            if(gPressed[lane]==pressed[lane]&&!bombed&&holding==held[lane])continue;
            pressed[lane]=gPressed[lane];held[lane]=holding;
            gGhostTimeline.add(bms::GhostLaneEvent{time,static_cast<int>(lane),pressed[lane],bombed,hold});
        }
        // A step judges notes near its time only; three seconds covers every window and offset.
        for(std::size_t i=firstOpen;i<chart.notes.size()&&chart.notes[i].timeSeconds<=time+3;++i)
            if(gHit[i])gGhostTimeline.judged(i,time);
        while(firstOpen<chart.notes.size()&&gGhostTimeline.judgedYet(firstOpen))++firstOpen;
        for(;dropped<gLingeringLongNotes.size();++dropped)gGhostTimeline.dropped(gLingeringLongNotes[dropped],time);

        const bool judgedNow=gSkinJudgementGrade!=ghostNoJudgement;
        const auto combo=static_cast<int>(gFeedback.combo());
        const double gauge=gGrooveGauge.value();
        const bool hard=survivalGauge(shownGaugeMode());
        const bool changed=judgedNow||combo!=state.side.combo||gauge!=state.gauge||hard!=state.hardGauge||
            gResultScore.emptyPoorCount()!=state.side.score.emptyPoorCount()||
            gResultScore.judgementUnits()!=state.side.score.judgementUnits();
        if(!changed)return;
        state.time=time;
        state.side.score=gResultScore;
        state.side.combo=combo;
        state.side.maxCombo=static_cast<int>(gFeedback.maxCombo());
        if(gauge>state.gauge)state.gaugeUpAt=time;
        if(gauge<100)state.gaugeFullAt=-1;
        else if(state.gauge<100)state.gaugeFullAt=time;
        state.gauge=gauge;
        state.hardGauge=hard;
        if(judgedNow) {
            // MINE (5) and an empty POOR show LR2's judge 0.
            state.judge=gBeatorajaEmptyPoor||gSkinJudgementGrade<0||gSkinJudgementGrade>4?0:5-gSkinJudgementGrade;
            state.judgeAt=time;
#ifdef BMS_ENABLE_SKIN_BINDINGS
            state.fastSlow=gLr2Play.fastSlow[0];
#endif
            gSkinJudgementGrade=ghostNoJudgement;
        }
        gGhostTimeline.add(state);
    };
    const auto begin=[&] {
        state.time=-std::numeric_limits<double>::infinity();
        state.side.score=gResultScore;
        state.gauge=gGrooveGauge.value();
        state.hardGauge=survivalGauge(shownGaugeMode());
        gGhostTimeline.begin(chart.notes.size(),state);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        for(std::size_t lane=0;lane<bms::ghostLaneCount;++lane)bomb[lane]=gLr2Play.bomb[lane];
#endif
    };
    const bool same=judgeReplaySilently(chart,gGhost,begin,capture);
    if(!same)gGhostTimeline.clear();
    return same;
}

// The ghost a play of this chart would face: the best saved replay, when the chart and the battle skin allow
// it. Otherwise nothing, with the reason in `notice`; the chart is then played as usual.
std::shared_ptr<const bms::ReplayData> loadGhostReplay(const bms::Chart& chart,std::wstring& notice) {
    if(chart.mode!=bms::ChartMode::SevenKey&&chart.mode!=bms::ChartMode::FiveKey) {
        notice=L"G-BATTLE은 5KEY·7KEY 채보만 지원합니다.";return nullptr;
    }
    bool screen=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto battle=lr2PlayScreen(chart.mode,true);
    screen=gCompositionEnabled&&battle&&soluthm::skin::lr2::isBattleScreen(static_cast<int>(*battle));
#endif
    if(!screen) {
        notice=uiFormat(L"G-BATTLE: 설정에서 LR2 {0} BATTLE 스킨을 지정해야 합니다.",chart.mode==bms::ChartMode::FiveKey?L"5KEY":L"7KEY");
        return nullptr;
    }
    auto saved=replayStore().load(chartRecordId(chart).key,bms::ReplaySlot::Best);
    if(!saved||saved->dpOption!=static_cast<int>(bms::DpOption::Off)) {
        notice=L"G-BATTLE: 이 채보의 리플레이가 아직 없어 평소대로 플레이합니다.";return nullptr;
    }
    return std::make_shared<const bms::ReplayData>(std::move(*saved));
}
