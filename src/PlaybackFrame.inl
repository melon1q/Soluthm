// Everything the passing of time alone judges at judgeT: holds, mines and notes left unplayed. True when
// it changed the play, which is when a replay has to run the same step. It may end the play.
// judgeT is the common judge time; each lane is judged at its own.
bool judgeElapsed(const bms::Chart& chart, double judgeT) {
    const auto& notes = chart.notes;
    bool changed = false;
    const bool lr2 = playUsesLr2Judgement();
    const double scale = playbackTimingScale();
    const auto windows = currentJudgementWindows();
    std::array<double,bms::maxLanes> laneTimes;
    for (int lane = 0; lane < bms::maxLanes; ++lane) laneTimes[lane] = laneJudgeTime(judgeT, lane);
    const double latest = *std::max_element(laneTimes.begin(), laneTimes.end()); // bounds the time-sorted scans
    const auto timeOf = [&](int lane) { return lane >= 0 && lane < bms::maxLanes ? laneTimes[lane] : judgeT; };
    for (size_t lane = 0; lane < gHolds.size(); ++lane) {
        const double laneT=laneTimes[lane];
        const unsigned ticks=gHolds[lane].takeGaugeTicks(laneT);
        if(ticks)changed=true;
        for(unsigned tick=0;tick<ticks;++tick)gGrooveGauge.holdTick(gPressed[lane]);
        if(gGrooveGauge.depleted() && !gNoInputBenchmark){finishPlayback();return changed;}
        const HoldResult result=gHolds[lane].update(laneT,gPressed[lane],windows.goodMs/1000.0*scale,lr2);
        if(result!=HoldResult::None)changed=true;
        resolveHold(lane,result);
        if (!gPlaying||gAccuracyRestartPending) return changed;
        if (gPressed[lane] && (!lr2 || !gHolds[lane].isLn())) {
            const unsigned combo=gHolds[lane].takeComboTicks(laneT);
            if(combo){changed=true;lr2JudgeLane(lane);}
            showHoldCombo(combo);
        }
    }
    if(gMineHit.size()!=chart.mines.size())gMineHit.assign(chart.mines.size(),false);
    for(size_t mine=0;mine<chart.mines.size();++mine) {
        const auto& n=chart.mines[mine];
        if(n.timeSeconds>latest)break; // mines are time-sorted (applyStaticOptions)
        if(gMineHit[mine]||n.timeSeconds>timeOf(n.lane))continue;
        gMineHit[mine]=true;changed=true;
        if(n.timeSeconds<(gPractice.enabled?gPractice.startSeconds:0))continue;
        // Autoplay steps around mines; one inside a long note it must hold, or on a note's own time, is ignored.
        if(n.lane>=0 && n.lane<bms::maxLanes && gPressed[n.lane] && !autoPlayedLane(n.lane)) {
            gGrooveGauge.damage(n.damage);playKeySound(L"00");setJudgement(L"MINE",RGB(255,64,64));
            if(gGrooveGauge.depleted() && !gNoInputBenchmark){finishPlayback();return true;}
        }
    }
    if (gNoInputBenchmark) {
        HUD_SCOPE(BenchmarkKeysounds);
        for (; gBenchmarkSoundIndex < notes.size() && notes[gBenchmarkSoundIndex].timeSeconds <= gPlayhead; ++gBenchmarkSoundIndex) {
            const auto& note = notes[gBenchmarkSoundIndex];
            if (gPractice.enabled && note.timeSeconds < gPractice.startSeconds) continue;
            if (!note.sampleId.empty()) playKeySound(note.sampleId);
        }
    }
    // A scratch may have a longer legacy deadline than a following key note.
    // Expire each eligible note independently; advance only over resolved heads.
    const double minimumSlow=!lr2 && bms::usesOfficialJudgement(chart)
        ? std::min(windows.badMs,bms::officialJudgeWindow(chart.rank).badSlow*chart.judgeScale) : windows.badMs;
    for(size_t i=gMissScanIndex;i<notes.size() && notes[i].timeSeconds<latest-minimumSlow/1000*scale;++i) {
        if(gPractice.enabled&&notes[i].timeSeconds<gPractice.startSeconds){gHit[i]=true;continue;}
        const double laneT=timeOf(notes[i].lane);
        if(!gHit[i] && notes[i].timeSeconds<laneT-minimumSlow/1000*scale &&
            (lr2 || bms::laneNoteExpired(chart,notes[i],laneT,scale,playJudgementProfile()))) {
            gHit[i]=true;changed=true;
            if(notes[i].longNote())gLingeringLongNotes.push_back(i);
            lr2JudgeLane(static_cast<std::size_t>(std::max(0,notes[i].lane)));
            if(gPlayAnalysis)gPlayAnalysis->aim(i); // its missed tail, too
            showTimingJudgement(TimingJudgement::Poor,2);
            if(!gPlaying||gAccuracyRestartPending)return true;
            scoreMissedChargeTail(notes[i]);
            if(bms::applyMissedChargeTail(gGrooveGauge,notes[i]) && gGrooveGauge.depleted() && !gNoInputBenchmark){finishPlayback();return true;}
        }
    }
    while(gMissScanIndex<notes.size() && gHit[gMissScanIndex])++gMissScanIndex;
    return changed;
}

// Runs the recorded steps the song has reached, in order, with the times they were recorded at. Nothing
// else is judged while a replay is watched.
void runReplayUntil(const bms::Chart& chart, double playhead, bool seeking = false,
    const std::function<void(const bms::ReplayEvent&)>& observe = {}) {
    const double livePlayhead = gPlayhead;
    gReplayCursor.due(playhead, [&chart, seeking, &observe](const bms::ReplayEvent& event) {
        // A failure ends the play in the middle of a frame; nothing after it was judged.
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (lr2PlayEnding()) return false;
#endif
        if (!gPlaying || gPaused || gFailureEndingStarted) return false;
        if (event.action == bms::ReplayAction::LaneOffset) { // judges nothing, so it is no step to observe
            constexpr double limit = bms::TimingOffsets::limitMs;
            gPlayLaneMs[static_cast<size_t>(event.lane)] = static_cast<int>(std::lround(std::clamp(event.judge, -limit, limit)));
            return true;
        }
        gReplayClock = event;
        gPlayhead = event.playhead;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (seeking) sampleLr2ResultGauge();
#else
        (void)seeking;
#endif
        if(!gGhostPass&&event.lane>=0&&event.lane<int(gReplayLights.size())){
            using Action=bms::ReplayAction;
            auto& key=gReplayLights[event.lane];
            if(event.action==Action::Press||event.action==Action::ScratchA||event.action==Action::ScratchB||
               event.action==Action::Reverse){
                key.down=true;
                key.until=event.playhead+.12;
                key.direction=event.action==Action::ScratchA?L'←':event.action==Action::ScratchB?L'→':
                    event.action==Action::Reverse?L'↔':wchar_t{};
            }else if(event.action==Action::Release||event.action==Action::Lift)key.down=false;
        }
        switch (event.action) {
        case bms::ReplayAction::Reverse: reverseScratch(event.lane);break;
        case bms::ReplayAction::ScratchA: pressLane(event.lane,-1,1);break;
        case bms::ReplayAction::ScratchB: pressLane(event.lane,-1,2);break;
        case bms::ReplayAction::Press: pressLane(event.lane); break;
        case bms::ReplayAction::Release: releaseLaneInput(event.lane); break;
        case bms::ReplayAction::Lift: releaseLaneInput(event.lane, false, false); break;
        case bms::ReplayAction::Tick: judgeElapsed(chart, event.judge); break;
        case bms::ReplayAction::Quit: gPlayAbandoned = true; finishPlayback(); break;
        case bms::ReplayAction::LaneOffset: break; // applied above
        }
        gReplayClock.reset();
        if (observe) observe(event);
        return gPlaying;
    });
    gReplayClock.reset();
    gPlayhead = gFailureEndingStarted ? gFailureEndingPlayhead : livePlayhead;
}

bool seekReplay(double requested) {
    if (!replaying() || !gPlaying || gLoading || gFailureEndingStarted ||
        gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (lr2PlayEnding()) return false;
#endif
    const bool paused = gPaused;
    const double speed = gAudio.replayRate();
    const double scale = playbackTimingScale();
    const double offset = bms::offsetChartSeconds(gTimingOffsets.audioMs, scale);
    const double duration = gAudio.durationSeconds();
    const double target = std::clamp(requested, 0.0, std::max(0.0, duration - offset));
    const double audioTarget = target == 0 ? 0 : std::clamp(target + offset, 0.0, duration);
    const auto& chart = gCharts[gActiveChartIndex];

    // Reconstruct the score, holds, gauge and pressed keys with the same event loop as playback.
    // The stopped audio engine discards keysounds from these historical events.
    gAudio.stop();
    gPaused = false;
    resetPlayState(chart);
    gTimingStats.reset();
    gBeatorajaJudgeBuckets.clear();
    gBeatorajaTimingBuckets.clear();
    gBeatorajaEarlyLate = {};
    gPoorBgaStart = -1;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gBeatorajaRecentJudges.reset();
#endif
    gPlayhead = target;
    if (target > 0) runReplayUntil(chart, target, true);
    if (!gPlaying || gFailureEndingStarted) return true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (lr2PlayEnding()) return true;
#endif
    gJudgementUntil = {};
    gKeyBeams.reset();
    gScratchDisc.reset();
    updateBgaState(chart, target);
    if (playBgaVideoVisible() && !chart.fallbackVideo.empty() && !gBgaVideos.declared())
        gVideoBga.update(std::max(0.0, target - gBgaVideoStartSeconds));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    sampleLr2ResultGauge();
    setSoluthmSkinAnimationPaused(false);
#endif
    std::wstring error;
    gAudio.enableReplayClock(true);
    gReopenOutput=false;
    if (!gAudio.startAt(audioTarget, error, scale)) {
        showBrowseView();
        setStatus(uiFormat(L"리플레이 탐색 후 오디오를 시작하지 못했습니다. {0}", uiText(error)));
        return false;
    }
    if (speed != 1 && !gAudio.setReplayRate(speed)) setStatus(L"이 오디오 장치에서는 1배속으로 계속합니다.");
    if (paused) pausePlayback(false);
    gFramePacer.reset(gTargetFps);
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}

void seekReplayMeasure(bool backwards) {
    if (gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return;
    const auto& measures = gCharts[gActiveChartIndex].measureTimes;
    if (measures.empty()) return;
    const double now = heardPlayhead();
    if (backwards) {
        const auto current = std::lower_bound(measures.begin(), measures.end(), now - 0.15);
        seekReplay(current == measures.begin() ? 0.0 : *std::prev(current));
    } else {
        const auto next = std::upper_bound(measures.begin(), measures.end(), now + 0.15);
        if (next != measures.end()) seekReplay(*next);
    }
}

void updatePlaybackFrame() {
    {FRAME_STAGE(Logic);pollControllerInput();}
    BMS_TRACE_ZONE("Playback update");
    BMS_TRACE_FRAME();
    if (!gPlaying||gAccuracyRestartPending) return;
    const frameprof::FrameScope profiledFrame;
    if (gPracticeStandby) { // the picture waits at the section start; nothing is judged
        gPlayhead = gPractice.playFromSeconds();
        InvalidateRect(gWindow, nullptr, FALSE);
        UpdateWindow(gWindow);
        return;
    }
    BMS_PERF_BEGIN();HUD_FRAME_BEGIN();
    { BMS_PERF_SCOPE(positionMs);HUD_SCOPE(AudioPosition);FRAME_STAGE(Logic); gPlayhead = heardPlayhead(); }
    BMS_PERF_SET(rawPositionSeconds, gAudio.lastRawPositionSeconds());
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // Nothing is judged while the skin's ending runs; only the picture moves.
    if(lr2PlayEnding()) {
        finishPlayback();
        // Paint now like a normal frame: a WM_PAINT left in the queue arrives during the next input
        // pump, which drops it, and the ending would never be drawn.
        if(gPlaying){InvalidateRect(gWindow,nullptr,FALSE);HUD_SCOPE(PaintDispatch);UpdateWindow(gWindow);}
        return;
    }
    sampleLr2ResultGauge();
#endif
    const int index = gActiveChartIndex;
    const double endSeconds = gPractice.enabled ? gPractice.finishSeconds() : gAudio.durationSeconds() + 0.25;
    if (index < 0 || index >= static_cast<int>(gCharts.size()) || gPlayhead >= endSeconds) {
        // Steps recorded after this run's last frame, in the final moments of the song, still count.
        if (replaying() && index >= 0 && index < static_cast<int>(gCharts.size()))
            runReplayUntil(gCharts[static_cast<size_t>(index)], std::numeric_limits<double>::infinity());
        finishPlayback();
        return;
    }
    const auto& chart = gCharts[static_cast<size_t>(index)];
    const double bgaTime = gPlayhead - gBgaVideoStartSeconds;
    { BMS_PERF_SCOPE(videoMs);HUD_SCOPE(VideoUpdate);FRAME_STAGE(Bga); if (bgaTime >= 0 && !chart.fallbackVideo.empty() &&
        !gBgaVideos.declared() && playBgaVideoVisible()) gVideoBga.update(bgaTime); }
    {HUD_SCOPE(BgaStateUpdate);FRAME_STAGE(Bga);updateBgaState(chart, gPlayhead);}
    {HUD_SCOPE(GameLogic);FRAME_STAGE(Logic);
    // Realtime auto-adjust only moves the judge offset here (never in the input path), a couple of ms at a time.
    if(gAutoJudgeMode==bms::AutoJudgeAdjuster::Realtime && !gPractice.enabled && !replaying()){
        if(gPlayLaneJudge)stepLaneJudge();
        else if(const int next=gAutoJudge.step(gTimingOffsets.judgeMs);next!=gTimingOffsets.judgeMs){gTimingOffsets.judgeMs=next;gAutoJudgeUsedThisPlay=true;}
    }
    const double judgeT=judgePlayhead();
    // Autoplay's presses and releases come before holds, mines and misses are judged at this time.
    if (gAutoplay || gPlayAutoScratch) {
        gAutoPlayCursor.due(judgeT, [](const bms::AutoPlayEvent& event) {
            if (!gPlaying || gAccuracyRestartPending) return;
            if (event.press) pressLane(event.lane, static_cast<int>(event.noteIndex));
            else releaseLaneInput(event.lane, true);
        });
        if (!gPlaying || gAccuracyRestartPending) return;
    }
    // A replay runs the recorded steps instead of judging this frame.
    if (replaying()) {
        runReplayUntil(chart, gPlayhead);
    } else {
        const auto mark = gReplayRecorder.addTick(gPlayhead, judgeT);
        if (!judgeElapsed(chart, judgeT)) gReplayRecorder.dropTick(mark);
    }
    if (!gPlaying || gAccuracyRestartPending) return;
    InvalidateRect(gWindow, nullptr, FALSE);
    }
    {HUD_SCOPE(PaintDispatch);UpdateWindow(gWindow);} // Present this frame now, independent of WM_TIMER/paint queue cadence.
    BMS_PERF_FINISH(gPlayhead);HUD_FRAME_END(gPlayhead);
}
