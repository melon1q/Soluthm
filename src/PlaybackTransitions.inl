#ifdef BMS_ENABLE_SKIN_BINDINGS
// The play skin's own ending length: an LR2 scene's #CLOSE/#FADEOUT, else a beatoraja play skin's
// close/fadeout (its fail shutters run on timer 3, the clear fade on timer 2). 0 = no ending to wait for.
int skinPlayEndingMilliseconds(bool failed) {
    if(gLr2PlayScene)return gLr2GpuFailed?0:failed?gLr2PlayScene->closeMilliseconds():gLr2PlayScene->fadeoutMilliseconds();
    return beatorajaPlayEndingMilliseconds(failed);
}
bool skinPlayEndingAvailable() {return gLr2PlayScene||beatorajaSkinActive();}

bool lr2PlayEnding() {
    return gPlaying&&skinPlayEndingAvailable()&&gLr2Play.endingAt!=std::chrono::steady_clock::time_point{};
}

// An LR2 play skin shows its own ending before the result: the fail shutters for #CLOSE milliseconds,
// or a fade for #FADEOUT. True while that is still running; the play is frozen meanwhile.
soluthm::skin::lr2::ScreenType currentLr2PlayScreen() {
    using soluthm::skin::lr2::ScreenType;
    if(gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size()))return ScreenType::Play7Key;
    const auto& chart=gCharts[gActiveChartIndex];
    return lr2PlayScreen(chart.mode,lr2BattleChart(chart)).value_or(ScreenType::Play7Key);
}

void reportLr2PlayGpuFailure(std::wstring_view stage) {
    const auto screen=currentLr2PlayScreen();
    reportLr2Failure(screen,lr2PlayFile(screen),stage);
}

void sampleLr2ResultGauge() {
    if((!lr2SlotActive(gLr2ResultFile)&&!beatorajaResultSkinActive())||gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size()))return;
    auto& state=gLr2Play;
    const double start=gPractice.enabled?gPractice.startSeconds:0.;
    const double end=gPractice.enabled?gPractice.endSeconds:gCharts[gActiveChartIndex].durationSeconds;
    if(end<=start||!std::isfinite(gPlayhead))return;
    const auto slot=static_cast<std::size_t>(std::clamp((gPlayhead-start)/(end-start),0.,1.)*(state.gaugeHistory.size()-1));
    const auto gauge=static_cast<float>(gGrooveGauge.value());
    const auto score=static_cast<float>(gResultScore.exScore());
    while(state.gaugeSamples<=slot) {
        state.gaugeHistory[state.gaugeSamples]=gauge;
        state.scoreHistory[state.gaugeSamples++]=score;
    }
    state.gaugeHistory[slot]=gauge;
    state.scoreHistory[slot]=score;
}

// The lane cover as drawn for this frame (0-1). Display only: the setting is read, never written.
// It starts closing 500 ms after the last note is judged, or when the ending (FADEOUT, CLOSE, QUIT)
// starts if that is earlier.
float lr2LaneCoverShare(int settingPercent) {
    const auto& state=gLr2Play;
    const bool ending=state.endingAt!=std::chrono::steady_clock::time_point{};
    const double endingAge=ending?std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-state.endingAt).count():-1.;
    const double judgedAge=state.allJudgedAt<0?-1.:(gPlayhead-state.allJudgedAt)*1000;
    const int duration=ending?state.endingMilliseconds:gLr2PlayScene?gLr2PlayScene->fadeoutMilliseconds():0;
    return soluthm::skin::lr2::laneCoverDisplay(settingPercent,
        soluthm::skin::lr2::laneCoverClosingAge(judgedAge,endingAge),duration);
}
bool lr2HoldFinish() {
    if(!gPlaying||!skinPlayEndingAvailable()||gPractice.enabled||gNoInputBenchmark||gAccuracyRestartPending)return false;
    auto& state=gLr2Play;
    const auto now=std::chrono::steady_clock::now();
    if(state.endingAt==std::chrono::steady_clock::time_point{}) {
        state.endingFailed=gGrooveGauge.depleted()||gPlayAbandoned;
        state.endingMilliseconds=skinPlayEndingMilliseconds(state.endingFailed);
        if(state.endingMilliseconds<=0)return false;
        state.endingAt=now;
    }
    // Not drawn yet; a second without a frame starts the clock anyway so the result still opens.
    if(state.endingClockPending) {
        if(now-state.endingAt<std::chrono::seconds(1))return true;
        state.endingClockPending=false;state.endingAt=now;
    }
    return now-state.endingAt<std::chrono::milliseconds(state.endingMilliseconds);
}
#endif

bool triggerSystemSound(bms::SystemSound sound);
// An empty gauge or QUIT: stop the song where it is and play playstop, once, before the fail shutters
// (or the result fade) run. The playhead stays at the last heard time, so the picture holds still.
void beginFailureEnding() {
    if (gFailureEndingStarted || !gPlaying || gPractice.enabled || gNoInputBenchmark || gAccuracyRestartPending) return;
    if (!bms::playStopsOnFailure(gGrooveGauge.depleted(), gPlayAbandoned)) return;
    gFailureEndingPlayhead = gPlayhead;
    gFailureEndingStarted = true;
    gAudio.releaseSong();
    startUiEffects();
    const auto stop = bms::SystemSound::PlayStop;
    gPlayStopSeconds = triggerSystemSound(stop) ? gAudio.effectSeconds(bms::systemSoundInfo(stop).effectId) : 0;
    gPlayStopStartedAt = std::chrono::steady_clock::now();
}

void finishPlayback() {
    if (!gPlaying) return; // Finalize scores and capture the frame only once.
    if (gGhostPass) { gPlaying = false; return; } // the ghost's play has no result
    // beatoraja practice has no result screen: the section's end, an empty gauge and giving up go back to the
    // setup. Posted, because callers are still walking the chart that going back restores.
    if (gPractice.enabled) {
        if (!gPracticeEndPending) gPracticeEndPending = PostMessageW(gWindow, WM_PRACTICE_END, static_cast<WPARAM>(gPlaybackGeneration), 0) != FALSE;
        return;
    }
    stopWebcamCapture();
    beginFailureEnding();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(!lr2PlayEnding())sampleLr2ResultGauge();
    if(lr2HoldFinish())return;
    const bool endingShown=skinPlayEndingAvailable()&&gLr2Play.endingAt!=std::chrono::steady_clock::time_point{};
#else
    const bool endingShown=false;
#endif
    savePlayAdjustments();
    resetResultFade();
    gResultFadeWidth = gBackBufferWidth; gResultFadeHeight = gBackBufferHeight;
    if (gBgaOutputMode != bms::BgaOutputMode::Webcam && gBackBufferWidth > 0 && gBackBufferHeight > 0) {
        GdiFlush();
        if (!gCompositionEnabled || !gCompositionPresenter.captureLastFrame(gResultFadePixels, gBackBufferWidth, gBackBufferHeight)) {
            if (gBackBufferPixels) {
                const auto* pixels = static_cast<const uint32_t*>(gBackBufferPixels);
                gResultFadePixels.assign(pixels, pixels + static_cast<size_t>(gBackBufferWidth) * gBackBufferHeight);
            } else gResultFadePixels.clear();
        }
    }
    // Cover any synchronous repaint caused by tearing down the GPU child window.
    gResultFade.start();
    finishPresentDiagnostics();
    gPlaying = false;
    soluthm::crash::setContext(L"result screen");
    gPlaybackLoad.reset();
    gPaused = false;
    gShowingResult = true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    enterBeatorajaResultSkin();
#endif
    gResultRetryKey = 0;
    gIrResult.reset();
    irSkinInvalidate(); // A new result asks again, so the rank before this play is known.
    gIrResultSubmitted = false;
    const bool playAbandoned = gPlayAbandoned; // cleared below, before the history row is written
    // A play whose judge offset was moved by realtime auto-adjust stays eligible for the IR.
    if (ruleSuffix().empty() && !gCourse.active() && playSavesRecord() && !gPlayAbandoned && gChartOptions.rate == 1.0 &&
        playJudgementProfile() == JudgementProfile::Normal) {
        auto attempt = bms::ir::newAttempt();
        if (!attempt.empty()) {
            auto lamp = currentClearInfo(bms::playOutcome(gGrooveGauge.clearConditionMet(),
                gGrooveGauge.depleted(), gPlayAbandoned).cleared).lamp;
            const auto& units = gResultScore.judgementUnits();
            if (lamp == RecordClearLamp::Perfect && (units[1] || units[2])) lamp = RecordClearLamp::FullCombo;
            gIrResult = bms::ir::Score{gResultScore.exScore(), gResultScore.value(), static_cast<int>(lamp) + 1,
                static_cast<int>(gFeedback.maxCombo()), units, std::move(attempt)};
        }
    }
    // beatoraja: playstop when the play is quit, otherwise clear / fail as the result opens.
    auto resultSound = bms::SystemSound::ResultFail;
    {
        auto outcome = bms::playOutcome(gGrooveGauge.clearConditionMet(), gGrooveGauge.depleted(), gPlayAbandoned);
        courseStageFinished(outcome);
        gResultGaugeCleared = outcome.cleared;
        gResultGaugeFailed = outcome.failed;
        // playstop already sounded when the play failed; the result itself is clear or fail.
        resultSound = outcome.cleared ? bms::SystemSound::ResultClear : bms::SystemSound::ResultFail;
        gPlayAbandoned = false;
    }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    loadLr2Result();
#endif
    if (gAutoJudgeUsedThisPlay) {saveDisplaySettings(); gAutoJudgeUsedThisPlay = false;} // realtime mode moved the offset
    gAutoJudgePending = gAutoJudgeMode == bms::AutoJudgeAdjuster::Suggest && !gPractice.enabled &&
        !gNoInputBenchmark && !gAutoplay && !replaying();
    // The comparisons below need the saved records. While they cannot be read, no play counts as an improvement
    // that may replace a kept replay.
    if (!gPlayRecordStore.readable() && playSavesRecord()) gPlayRecordStore.load();
    const bool recordsKnown = gPlayRecordStore.readable();
    // Automatic IR submission on a new record compares with the record saved before this play.
    bool beatRecord = false;
    if (gIrResult && gActiveChartIndex >= 0 && gActiveChartIndex < static_cast<int>(gCharts.size())) {
        const auto* previous = playRecordForChart(static_cast<size_t>(gActiveChartIndex));
        const int previousLamp = !previous ? -1 : previous->bestKnownClear ? static_cast<int>(previous->bestKnownClear->lamp) + 1 :
            previous->cleared ? static_cast<int>(RecordClearLamp::Normal) + 1 : static_cast<int>(RecordClearLamp::Failed) + 1;
        beatRecord = !previous || !previous->bestExScore || gIrResult->ex > *previous->bestExScore || gIrResult->lamp > previousLamp;
    }
    bool captureRecord = false;
    if (playSavesRecord() && gActiveChartIndex >= 0 && gActiveChartIndex < static_cast<int>(gCharts.size())) {
        const auto& playedChart = gCharts[static_cast<size_t>(gActiveChartIndex)];
        std::optional<PlayRecord> before;
        if (const auto* record = playRecordForChart(static_cast<size_t>(gActiveChartIndex))) before = *record;
        const auto* local = gPlayRecordStore.findPlayed(chartRecordId(playedChart).key);
        const bool improved = gRecordScreenshot && !playAbandoned && gResultScore.noteCount() > 0 &&
            (!local || (local->bestExScore && gResultScore.exScore() > *local->bestExScore) ||
             (!local->bestExScore && gResultScore.value() > local->bestAccuracyScore) ||
             static_cast<int>(currentClearInfo(gResultGaugeCleared).lamp) > recordLampValue(*local));
        const bool ex=!local||!local->bestExScore||gResultScore.exScore()>*local->bestExScore;
        const bool lamp=!local||static_cast<int>(currentClearInfo(gResultGaugeCleared).lamp)>recordLampValue(*local);
        const bool bp=!local||!local->minMissCount||gResultScore.missCount()<*local->minMissCount;
        const bool combo=!local||gFeedback.maxCombo()>local->maxCombo;
        const std::array<bool,7> matches{false,recordsKnown&&ex,recordsKnown&&lamp,recordsKnown&&bp,recordsKnown&&combo,
            recordsKnown&&(ex||lamp||bp||combo),true};
        const bool saved = savePlayRecord(playedChart, gResultGaugeCleared,
            gFeedback.maxCombo(), gResultScore.value(), L"LR2-JUDGE-1", playedChart.rank);
        captureRecord = saved && improved;
        const auto replay = saveReplayOfPlay(playedChart, gResultGaugeCleared);
        if(replay && !playAbandoned){
            for(size_t slot=0;slot<gReplayRules.size();++slot)
                if(matches[gReplayRules[slot]]&&!replayStore().saveManual(*replay,int(slot+1)))
                    setStatus(uiFormat(L"리플레이 자동 저장 실패 #{0}",slot+1));
        }
        historyRecordPlay(playedChart, before, gResultGaugeCleared, playAbandoned, replay);
    } else if (!gAutoplay && !replaying()) {
        // ADAPTIVE RANDOM leaves the records, the history and the automatic replay slots alone. Its replay waits here
        // for the player to keep it (saveResultReplay).
        if (bms::playKeepsAdaptiveReplay(playRecordExclusions()) && gActiveChartIndex >= 0 && gActiveChartIndex < static_cast<int>(gCharts.size()))
            gAdaptiveReplay = replayOfPlay(gCharts[static_cast<size_t>(gActiveChartIndex)], gResultGaugeCleared);
        if (const auto timing = timingSummaryText(); !timing.empty()) setStatus(timing);
    }
    irAutoSubmitResult(gResultGaugeCleared, beatRecord);
    gReplayCursor.clear();
    // A fail ending already swapped the song for UI output; stopping it again would cut playstop.
    const bool failureEnding = gFailureEndingStarted;
    if (!failureEnding) gAudio.releaseSong();
    gBgaRaster.reset();
    gUniversalBga.reset();
    gBgaKeyCounter.transition(gBgaKeyCountRetain);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gLr2PlayScene.reset();
#endif
    gCompositionPresenter.reset();
    releaseBgaBackplate();
    if (!failureEnding) startUiEffects();
    gFailureEndingStarted = false;
    const int resultSoundDelay = failureEnding ? bms::resultSoundDelayMs(gPlayStopSeconds,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - gPlayStopStartedAt).count()) : 0;
    if (resultSoundDelay > 0 && gWindow) {
        gPendingResultSound = resultSound;
        SetTimer(gWindow, ID_RESULT_SOUND, static_cast<UINT>(resultSoundDelay), nullptr);
    } else triggerSystemSound(resultSound);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // The clear, the record and the replays of this play are settled now. Building the skin takes a tenth of
    // a second or more, so it waits until the outgoing picture has faded to black (see WM_PAINT).
    gBeatorajaResultSkinDue=!gLr2ResultScene;
#endif
    gVideoBga.reset();
    gBgaVideos.reset();gBgaSwitch.reset();
    gPressed.fill(false);gKeyboardPressed.fill(false);gControllerPressed.fill(false);gController.mapper.reset();clearAccuracyRestart();
    gHolds.fill(LongNoteHold{});
    gAutoPlayCursor.clear();
    gLingeringLongNotes.clear();gReleasedLongNotes.clear();
    resetMines();
    ShowWindow(gResultNext, SW_HIDE);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2ResultScene) {
        resetResultFade();
    } else
#endif
    {
        gResultFade.start(ResultFade::Clock::now(), true); // revealed by the first frame of the result
        SetTimer(gWindow, ID_RESULT_FADE, 4, nullptr);
    }
    SetFocus(gWindow);
    InvalidateRect(gWindow, nullptr, TRUE);
    KillTimer(gWindow, ID_RECORD_SCREENSHOT_TIMER);
    if (captureRecord) {
        gRecordScreenshotGeneration = gPlaybackGeneration;
        // Let the result fade and the compositor finish displaying the result.
        SetTimer(gWindow, ID_RECORD_SCREENSHOT_TIMER, 550, nullptr);
    }
    // START / SELECT through a stopped or failed play's ending: straight into another try.
    if (const int retry = takeRetryRequest(failureEnding && endingShown)) PostMessageW(gWindow, WM_PLAY_RETRY, retry == 2, 0);
    if (gNoInputBenchmark && gBenchmarkRepeat > 0 && !gBenchmarkChart.empty() && !gPractice.enabled) {
        ++gBenchmarkPlays;
        SetTimer(gWindow, ID_BENCHMARK_NEXT, 3000, nullptr); // let the result fade and CSV writes finish
    }
}

// Next benchmark play of the same chart, or close the game after the last one.
void continueBenchmarkSeries() {
    if (!gNoInputBenchmark || gPlaying || gLoading) return;
    if (gBenchmarkPlays >= gBenchmarkRepeat) {
        gBenchmarkChart.clear();
        if (gBenchmarkExit && gWindow) DestroyWindow(gWindow);
        return;
    }
    if (gShowingResult) showBrowseView();
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size()) || gCharts[static_cast<size_t>(index)].path != gBenchmarkChart) {
        setStatus(L"벤치마크 반복: 선택된 곡이 바뀌어 반복을 중단했습니다.");
        gBenchmarkChart.clear(); return;
    }
    gBenchmarkAutoStarting = true;
    beginSelectedChart();
    gBenchmarkAutoStarting = false;
}

void holdPlayback();
void pausePlayback(bool) {
    HUD_SCOPE(PauseTransition);
    // The fail ending has already stopped the song; pausing would cut playstop and stall the ending.
    if (!gPlaying || gPaused || gFailureEndingStarted || !gAudio.pause()) return;
    holdPlayback();
}

// The held state once the song itself is stopped (a lost audio device). There is no menu: any key goes
// on, Esc stops the play.
void holdPlayback() {
    gPlayhead = heardPlayhead();
    gPaused = true;
    stopWebcamCapture();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setSoluthmSkinAnimationPaused(true);
#endif
    gCompositionPresenter.lowLatency().endFrame();
    gCompositionPresenter.lowLatency().request(latency::Mode::Off);
    InvalidateRect(gWindow, nullptr, TRUE);
}

void resumePlayback() {
    HUD_SCOPE(ResumeTransition);
    gFrameStatistics.suspend();
    if (!gPaused) return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    prepareSkinForPlayback();
#endif
    if(gReopenOutput || gAudio.deviceLost() || !gAudio.resume()) {
        if(!gReopenOutput){
            gRecoveryPosition=gAudio.positionSeconds();
            gRecoverShared=gAudio.usingAsio();
            gReopenOutput=true;
        }
        // The device the song was paused on is gone (or would not restart): open the current default
        // device at the paused position. If that fails too, stay held; Esc still stops the play.
        std::wstring error;
        if (!startPlayAudio(gRecoveryPosition, error)) {
            setStatus(uiFormat(L"오디오 장치를 열지 못했습니다. 장치를 연결한 뒤 다시 계속하세요. {0}", uiText(error)));
            return;
        }
    }
    gPaused = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setSoluthmSkinAnimationPaused(false);
#endif
    SetFocus(gWindow);
    gFramePacer.reset(gTargetFps);
    InvalidateRect(gWindow, nullptr, TRUE);
}

// Once per loop: a play whose output device vanished pauses where it was; outside play the UI sounds
// are reopened, at most once a second while no device answers.
void pollAudioDevice() {
    static std::chrono::steady_clock::time_point lastRetry{};
    if (gPracticeStandby) return; // nothing is playing; the next run opens the device again
    const bool changed=!gLoading && AudioEngine::consumeDefaultChange() &&
        (gOutputEndpoint.empty()||gAudio.endpointFallback())&&!gAudio.usingAsio();
    if(changed&&gPlaying&&gPaused&&!gReopenOutput){
        gRecoveryPosition=gAudio.positionSeconds();
        gReopenOutput=true;
    }
    if(changed&&!gPlaying){
        gSongPreview.reset();
        gSelectionAudio.stopMusic();
        gBrowseAudioKey.clear();
        lastRetry={};
    }
    switch (bms::audioRecovery(changed||gAudio.deviceLost(), gPlaying, gPaused, gLoading, gFailureEndingStarted)) {
    case bms::AudioRecovery::PausePlay:
        if(changed)gAudio.pause();
        gAudio.holdAfterDeviceLoss();
        gRecoveryPosition=gAudio.positionSeconds();
        gReopenOutput=true;
        gRecoverShared=gAudio.usingAsio();
        holdPlayback();
        setStatus(gRecoverShared?uiFormat(L"ASIO 오류 · 공유 모드로 계속합니다. {0}",uiText(gAudio.asioError())):
            std::wstring(L"오디오 장치가 변경되었습니다. 아무 키나 눌러 이어서 재생하세요."));
        break;
    case bms::AudioRecovery::RestartUi: {
        const auto now = std::chrono::steady_clock::now();
        if (now - lastRetry >= std::chrono::seconds(1)) { lastRetry = now; startUiEffects(); }
        break;
    }
    default: break;
    }
}

// Stopping a play before its last note: a scored play ends like an empty gauge (LR2 skins run their #CLOSE shutters,
// the default skin its result fade) and is recorded as FAILED. Practice and benchmarks just leave.
void quitPausedPlayback() {
    if (bms::pauseQuitAction(gPlaying, gPractice.enabled, gNoInputBenchmark, gAutoplay || replaying()) == bms::PauseQuitAction::ReturnToSelect) {
        showBrowseView();
        return;
    }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // A held play under an LR2 skin goes straight to its #CLOSE fail animation. Like a gauge fail the
    // play stops where it is: the song stays paused and nothing is resumed or re-prepared first, which
    // used to hold the picture for a moment before the result.
    if(gPaused&&skinPlayEndingAvailable()&&!gAccuracyRestartPending&&skinPlayEndingMilliseconds(true)>0) {
        gPaused=false;
        setSoluthmSkinAnimationPaused(false);
        SetFocus(gWindow);
        gReplayRecorder.add({bms::ReplayAction::Quit,0,gPlayhead,judgePlayhead()});
        gPlayAbandoned=true;
        finishPlayback(); // starts the ending and holds
        // An LR2 ending starts its clock on the first frame drawn; beatoraja timers already started.
        if(lr2PlayEnding()&&gLr2PlayScene)gLr2Play.endingClockPending=true;
        gFramePacer.reset(gTargetFps);
        InvalidateRect(gWindow,nullptr,FALSE);
        return;
    }
#endif
    resumePlayback();
    if (!gPlaying) return; // resume failed and already left for song select
    gPaused = false;       // the device may be gone; the play still ends
    gReplayRecorder.add({bms::ReplayAction::Quit, 0, gPlayhead, judgePlayhead()});
    gPlayAbandoned = true;
    finishPlayback();
}

// Everything a run starts from, on the chart as it is now: a restart, and the practice setup and its runs.
void resetPlayState(const bms::Chart& chart) {
    gBgaKeyCounter.transition(gBgaKeyCountRetain);
    gPlayhead = gPractice.enabled ? gPractice.playFromSeconds() : 0;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene||beatorajaSkinActive()||lr2SlotActive(gLr2ResultFile)) {
        // Practice stays on this screen between runs, so the skin's lead-in is not played again.
        const double sceneLead=gPractice.enabled?gLr2Play.sceneLead:0,readyLead=gPractice.enabled?gLr2Play.readyLead:0;
        gLr2Play.resetTimers(gPlayhead);
        gLr2Play.sceneLead=sceneLead;gLr2Play.readyLead=readyLead;
    }
    if(gLr2PlayScene&&gLr2GpuFailed&&gCompositionEnabled) {
        gLr2GpuFailed=false;
        gGpuUnavailable=false;
    }
#endif
    gHit.assign(chart.notes.size(), false);
    gLingeringLongNotes.clear();gReleasedLongNotes.clear();
    gResultScore.reset(static_cast<int>(bms::judgementNoteCount(chart)));
    gBattleTally.reset(static_cast<int>(bms::judgementNoteCount(chart)));
    gFeedback.reset();
    gPlayAbandoned=false;
    resetFailureEnding();
    configurePlayGauge(chart);
    gKeyBeams.reset();
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size())) {
        const auto layout=bms::chartLayout(gCharts[gActiveChartIndex],0,68,104);
        gKeyBeams.configure(layout);gFeedback.configure(layout);
    }
    gScratchDisc.reset();
    gPressed.fill(false);gKeyboardPressed.fill(false);gControllerPressed.fill(false);gController.mapper.reset();clearAccuracyRestart();
    gHolds.fill(LongNoteHold{});
    resetMines();
    resetAutoPlay();
    resetReplaySession();
    gMissScanIndex = 0;
    gAutoJudge.reset();
    gBenchmarkSoundIndex = 0;
    gBgaEventIndex = 0;
    gBgaActiveImages.fill(L"");gBgaActiveImages[1]=L"00";
    gMissBgaUntil = 0;
    gJudgementText.clear();
    gJudgementUntil = {};
    gComboPop.reset();
    gJudgementPop.reset();
    gTextRaster.clear(); gHudTextRaster.clear(); gHudMaskRaster.clear();
    const auto bgaCanvas=playBgaCanvas();
    startPlayBgaRaster(chart, false);
    if (playBgaImagesVisible() && !chart.fallbackVideo.empty()) {
        gVideoBga.request(std::max(0.0, gPlayhead - gBgaVideoStartSeconds), bgaCanvas.right, bgaCanvas.bottom, true);
        gVideoBga.waitUntilPrepared();
    }
    releaseBgaBackplate();
    updateBgaState(chart, gPlayhead);
    // The practice graphs show one run.
    if (gPractice.enabled) { gBeatorajaJudgeBuckets.clear(); gBeatorajaTimingBuckets.clear(); gBeatorajaEarlyLate = {}; }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    prepareSkinForPlayback();
#endif
}

void restartPlayback() {
    gFrameStatistics.reset();
    // A failed play goes on to its result; the song it would restart is already released.
    if (!gPlaying || gLoading || gPracticeStandby || gFailureEndingStarted || gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return;
    if (gCourse.running()) { setStatus(L"코스에서는 곡을 다시 시작할 수 없습니다."); return; } // the stages are one run
    if(gAudio.isRunning()&&!gAudio.isPaused()&&!gAudio.pause())gAudio.stop();
    gPaused = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setSoluthmSkinAnimationPaused(false);
#endif
    resetPlayState(gCharts[static_cast<size_t>(gActiveChartIndex)]);
    std::wstring error;
    if (!startPlayAudio(gPractice.enabled ? gPractice.playFromSeconds() : 0, error)) {
        showBrowseView();
        uiMessageBox(gWindow, error, L"곡을 다시 시작하지 못했습니다", MB_ICONERROR | MB_OK);
        return;
    }
    gPrewarmTextPending = true; // first gameplay frame; never between pause and audio restart
    SetFocus(gWindow);
    gFramePacer.reset(gTargetFps);
    InvalidateRect(gWindow, nullptr, TRUE);
}
