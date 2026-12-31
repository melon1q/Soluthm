#include "PlayToolsHost.inl"
#include "LibraryShortcuts.inl"
// Consume the whole Esc press so key repeat cannot close the player after dismissing song info.
bool handleSongInfoEscape(UINT message, WPARAM key) {
    static bool consumed = false;
    if (key != VK_ESCAPE) return false;
    if (message == WM_KEYUP) {
        const bool wasConsumed = consumed;
        consumed = false;
        return wasConsumed;
    }
    if (message != WM_KEYDOWN) return false;
    if (consumed) return true;
    if (!gSongInfoVisible) return false;
    gSongInfoVisible = false;
    InvalidateRect(gWindow, nullptr, FALSE);
    consumed = true;
    return true;
}

// F6 (as in beatoraja and LR2) saves a screenshot on any screen, into screenshot\ beside the program.
bool handleScreenshotShortcut(const MSG& message) {
    if (message.message != WM_KEYDOWN || message.wParam != VK_F6) return false;
    if ((message.lParam & (1LL << 30)) || !gWindow || IsIconic(gWindow)) return true; // key repeat, or nothing to see
    SYSTEMTIME now{};
    GetLocalTime(&now);
    gScreenshot.request(gWindow, screenshotDestination(now), WM_SCREENSHOT_DONE);
    return true;
}

bool handleSettingsShortcut(const MSG& message) {
    if ((message.message != WM_KEYDOWN && message.message != WM_KEYUP) || message.wParam != VK_F1) return false;
    if (message.message == WM_KEYDOWN && (message.lParam & (1LL << 30)) == 0 && !gSettingsWindow) {
        endQuitHold();
        if (skinSelectOwns(message.hwnd) || keyConfigOwns(message.hwnd))
            SendMessageW(GetAncestor(message.hwnd, GA_ROOT), WM_CLOSE, 0, 0);
        openSettings();
    }
    return true;
}

// F5 opens and closes the frame profiler on any screen, play included.
bool handleProfilerShortcut(const MSG& message) {
    if (message.message != WM_KEYDOWN || message.wParam != VK_F5) return false;
    if (!(message.lParam & (1LL << 30))) toggleFrameProfiler();
    return true;
}

// The select screen redraws on every frame of its clock while something on it moves by itself.
bool selectSceneAnimating() {
    return gBrowseBackgroundMode == 1 || gBrowseTextOverflow || gRmlSongList.needsAnimation()
#ifdef BMS_ENABLE_SKIN_BINDINGS
        || gLr2SelectActive || (gSelectFrameClock.idle() && gSkinApplication.animating())
#endif
        ;
}

// Wakes the loop for the next frame of a SelectFrameClock. A message wait counts whole milliseconds, so without this timer the
// loop polls through the last one. Null where Windows has no high-resolution timer.
class SelectFrameTimer {
public:
    SelectFrameTimer() : timer_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {}
    ~SelectFrameTimer() { if (timer_) CloseHandle(timer_); }
    SelectFrameTimer(const SelectFrameTimer&) = delete;
    SelectFrameTimer& operator=(const SelectFrameTimer&) = delete;
    HANDLE arm(SelectFrameClock::Clock::duration remaining) {
        LARGE_INTEGER due{};
        due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count() / 100;
        return timer_ && due.QuadPart < 0 && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) ? timer_ : nullptr;
    }
private:
    HANDLE timer_{};
};

// A result skin that moves is drawn on the transition clock, which follows the monitor.
bool resultSceneAnimating() {
    if (gShowingResult && gResultFade.active()) return true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (!gShowingResult) return false;
    if (gLr2ResultScene) return true;
    const auto& skin = gCourseResultShown ? gBeatorajaCourseResultSkin : gBeatorajaResultSkin;
    return gCompositionEnabled && !gGpuUnavailable && skin.active() && skin.animating();
#else
    return false;
#endif
}

// ID_SKIN_ANIMATION redraws this screen: a select screen that only the play skin animates.
bool skinTimerAnimating() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    return gSkinApplication.animating();
#else
    return false;
#endif
}

// Return to the wizard only when the active editor has closed.
void advanceSetup(){
    if(!gSetupStep||gLoading||gPlaying||gShowingResult||gSettingsWindow||gKeyConfigWindow||gSkinSelectWindow)return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2KeyConfigOpen||gLr2SkinSelectOpen)return;
#endif
    constexpr const wchar_t* prompts[]={L"",L"1 / 3   키 설정\n\n플레이 키를 지정할까요? 키 설정을 마치고 창을 닫으면 다음 단계로 넘어갑니다.",
        L"2 / 3   곡 폴더\n\nBMS 또는 bmson 파일이 있는 폴더를 라이브러리에 등록할까요?",
        L"3 / 3   스킨 선택\n\n선곡, 플레이, 결과 화면에 사용할 스킨을 선택할까요?"};
    const int step=gSetupStep;
    const int answer=MessageBoxW(gWindow,(chartUiText(prompts[step])+L"\n\n"+chartUiText(L"아니요는 이 단계 건너뛰기, 취소는 마법사 종료입니다.")).c_str(),
        chartUiText(L"Soluthm 초기 설정").c_str(),MB_YESNOCANCEL|MB_ICONQUESTION);
    gSetupStep=step==3||answer==IDCANCEL?0:step+1;
    if(answer==IDYES){
        if(step==1)openKeyConfigScreen();
        if(step==2)SendMessageW(gWindow,WM_LIBRARY_ACTION,1,0);
        if(step==3)openSkinSelectScreen();
    }
}
// Windows sends F10 as a system (menu) key. Without Alt it is one of the game's keys, so it becomes an ordinary one.
// Shift+F10 stays the context menu key of text fields.
void plainF10(MSG& message) {
    if (message.wParam != VK_F10 || (message.lParam & (1LL << 29)) != 0) return;
    if (!gPlaying && (GetKeyState(VK_SHIFT) & 0x8000)) return;
    if (message.message == WM_SYSKEYDOWN) message.message = WM_KEYDOWN;
    else if (message.message == WM_SYSKEYUP) message.message = WM_KEYUP;
}
int runPlayerLoop(bool welcomePending) {
    const auto endpointWatcher=AudioEngine::watchDefaultEndpoint();
    SelectFrameTimer clockTimer;
    const auto waitForTransitionFrame = [&clockTimer] {
        const HANDLE timer = clockTimer.arm(gTransitionFrameClock.remaining(SelectFrameClock::Clock::now()));
        waitForPlaybackWork(timer, timer ? INFINITE : transitionWaitMilliseconds());
    };
    MSG message{};
    bool running = true;
    std::optional<POINT> lastPointerPosition;
    soluthm::DiscordPresence discordPresence;
    std::string_view previousDiscordScene;
    int previousDiscordChart = -1;
    std::uint64_t previousDiscordGeneration{};
    while (running) {
        frameprof::note(frameprof::Counter::LoopTurns);
        auto& latencyControl = gCompositionPresenter.lowLatency();
        bool latencyFrame = false;
        if (gPlaying && !gPaused && gCompositionEnabled && !gGpuUnavailable &&
            (latencyControl.active() == latency::Mode::Reflex || gFramePacer.due())) {
            BMS_PERF_SCOPE(latencyWaitMs);
            frameprof::loopWait.end();FRAME_WAIT(Latency);
            latencyFrame = latencyControl.beginFrame();
        }
        // The work of this turn. It ends before a frame starts and before loopWait changes.
        std::optional<frameprof::Scope<frameprof::Stage>> turn(std::in_place, frameprof::Stage::Logic);
        gSelectionAudio.tickDecision();
        pollAudioDevice();
        gLatencyInputPump = latencyFrame;
        bool handled = false;
        {HUD_SCOPE_IF(InputPump,latencyFrame);
        // Bound message processing so continuous input cannot starve a due frame.
        for (int processed = 0; processed < 64 && !(welcomePending && !gStartupSplash) &&
            PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE); ++processed) {
            handled = true;
            if (message.message == WM_QUIT) { running = false; break; }
            if (gSelectPowerSaving && !gPlaying && !gShowingResult && !gLoading) {
                if (message.message == WM_MOUSEMOVE || message.message == WM_NCMOUSEMOVE) {
                    if (!lastPointerPosition || message.pt.x != lastPointerPosition->x || message.pt.y != lastPointerPosition->y)
                        gLastSelectActivity = SelectFrameClock::Clock::now();
                    lastPointerPosition = message.pt;
                } else if ((message.message >= WM_KEYFIRST && message.message <= WM_KEYLAST) ||
                           (message.message >= WM_MOUSEFIRST && message.message <= WM_MOUSELAST) ||
                           message.message == WM_INPUT || message.message == WM_ACTIVATE) {
                    gLastSelectActivity = SelectFrameClock::Clock::now();
                }
            }
            if (handleTopMenuMessage(message)) continue;
            // The chart windows keep their own keys: Enter there must not start the song behind it.
            if (gChartWindow && (message.hwnd == gChartWindow || IsChild(gChartWindow, message.hwnd))) {
                TranslateMessage(&message); DispatchMessageW(&message); continue;
            }
            // So does the song memo panel: what is typed there is text, not play, browsing or quitting.
            if (gSongMemoWindow && (message.hwnd == gSongMemoWindow || IsChild(gSongMemoWindow, message.hwnd))) {
                TranslateMessage(&message); DispatchMessageW(&message); continue;
            }
            if (gProfilerWindow && message.hwnd == gProfilerWindow) { DispatchMessageW(&message); continue; }
            if (handleSettingsShortcut(message)) continue;
            if (handleScreenshotShortcut(message)) continue;
            if (handleProfilerShortcut(message)) continue;
            if (skinSelectOwns(message.hwnd)) { TranslateMessage(&message); DispatchMessageW(&message); continue; }
            if (lr2SkinSelectKey(message)) continue;
            if (lr2KeyConfigKey(message)) continue;
            if (keyConfigOwns(message.hwnd)) {
                // While a lane waits for its key, every key goes to the popup, whichever of its windows has focus.
                if (keyConfigCapturesKey(message.message)) { SendMessageW(gKeyConfigWindow, message.message, message.wParam, message.lParam); continue; }
                TranslateMessage(&message); DispatchMessageW(&message); continue;
            }
            if(!gSettingsWindow&&handleSongInfoEscape(message.message,message.wParam))continue;
            if (handleSettingsCaptureMessage(message.message,message.wParam,message.lParam)) continue;
            if(gSettingsWindow&&!gCapturingBindings&&message.message==WM_KEYDOWN&&message.wParam=='F'&&(GetKeyState(VK_CONTROL)&0x8000)){
                if(!(message.lParam&(1LL<<30)))PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,ID_SETTINGS_SEARCH,0);
                continue;
            }
            if (gRmlSettingsHost.owns(message.hwnd) || gRmlSettingsPage.owns(message.hwnd)) {
                TranslateMessage(&message); DispatchMessageW(&message); continue;
            }
            if (handleInternetRankingShortcut(message)) continue;
            plainF10(message);
            if(message.message==WM_KEYDOWN&&!gSettingsWindow){
                if (replaying() && gPlaying && (message.wParam == VK_LEFT || message.wParam == VK_RIGHT ||
                    message.wParam == VK_HOME || message.wParam == VK_PRIOR || message.wParam == VK_NEXT)) {
                    if (!(message.lParam & (1LL << 30))) {
                        if ((GetKeyState(VK_CONTROL) & 0x8000) && (message.wParam == VK_LEFT || message.wParam == VK_RIGHT)) {
                            seekReplayMeasure(message.wParam == VK_LEFT);
                            continue;
                        }
                        const double step = message.wParam == VK_PRIOR || message.wParam == VK_NEXT ? 30 : 5;
                        const bool backwards = message.wParam == VK_LEFT || message.wParam == VK_PRIOR;
                        seekReplay(message.wParam == VK_HOME ? 0 : heardPlayhead() + (backwards ? -step : step));
                    }
                    continue;
                }
                if(gQueueRunning&&(message.wParam==VK_ESCAPE||message.wParam==VK_F10)){
                    if(message.wParam==VK_ESCAPE){gQueueRunning=false;gContinuous.clear();}
                    if(!(message.lParam&(1LL<<30)))stopPlay();
                    continue;
                }
                if(gReplay&&gPlaying&&!gPaused&&message.wParam>=VK_F7&&message.wParam<=VK_F10){
                    constexpr double rates[]={0.25,0.5,1,2};
                    if(!(message.lParam&(1LL<<30))&&!gAudio.setReplayRate(rates[message.wParam-VK_F7]))
                        setStatus(L"이 오디오 장치에서 리플레이 배속을 지원하지 않습니다.");
                    continue;
                }
            }
            if(libraryShortcut(message))continue;
            if (handleControlMessage(message)) continue;
            if (gSettingsWindow && !gCapturingBindings && message.message == WM_KEYDOWN && message.wParam == VK_F9) {
                SendMessageW(gSettingsWindow, WM_KEYDOWN, VK_F9, message.lParam); continue;
            }
            if (!gSettingsWindow && gLoading && message.message == WM_KEYDOWN) {
                if (gPlaybackLoad.preparing() && previewKey(message.wParam)) continue;
                if (message.wParam == VK_ESCAPE) {
                    gLoadCancelled = true; setStatus(L"불러오기를 취소하고 있습니다..."); continue;
                }
            }
            // Browse shortcuts also work while the list or hidden-files control owns focus.
            if (!gPlaying && !gShowingResult && !gSettingsWindow && !gLoading &&
                message.message == WM_KEYDOWN && message.wParam == VK_RETURN) {
                if ((message.lParam & (1LL << 30)) == 0) {
                    gAudio.triggerEffect(L"click");
                    startSelectedChartFromEnter();
                }
                continue;
            }
#ifdef BMS_ENABLE_SKIN_BINDINGS
            const bool typingSearch = gLr2SearchEditing; // Esc then clears the search word.
#else
            const bool typingSearch = false;
#endif
            if (handleBrowseShortcut(message.message, message.wParam, message.lParam)) continue;
            if (!gPlaying && !gShowingResult && !gSettingsWindow && !typingSearch && message.wParam == VK_ESCAPE &&
                (message.message == WM_KEYDOWN || message.message == WM_KEYUP)) {
                if (message.message == WM_KEYUP) endQuitHold();
                else if (!gLoading && (message.lParam & (1LL << 30)) == 0) beginQuitHold();
                continue;
            }
            if (gSettingsWindow && !gCapturingBindings && IsDialogMessageW(gSettingsWindow, &message)) continue;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        }
        gLatencyInputPump = false;
        if (!running) { latencyControl.endFrame(); break; }
        if(gSetupStep)advanceSetup();
        if (welcomePending && !gStartupSplash) {
            welcomePending = false;
            // Paint the ready selection screen before the Welcome dialog takes focus.
            UpdateWindow(gWindow);
            showFirstRunWelcome(gWindow);
            continue;
        }
        if (const HANDLE controller = controllerPollWaitHandle();
            controller && WaitForSingleObject(controller, 0) == WAIT_OBJECT_0) {
            if (!gControllerPollTimer.arm(gControllerPollingRate)) restartControllerPolling();
            pollControllerInput();
            handled = true;
        }
        tickControls();
        syncWebcamCapture();
        syncSongMemoWindow();
        if(gQueueRunning||!gDirectSong.empty())tickDirectPlay();
        if (gDiscordPresenceEnabled && !gNoInputBenchmark) {
            std::string_view scene = "Selecting a song";
            int chart = -1;
            if (gLoading && gLoadResult.playback) {
                scene = "Preparing to play";
                chart = gLoadResult.index;
            } else if (gPlaying || gShowingResult) {
                chart = gActiveChartIndex;
                if (gShowingResult) scene = "Viewing results";
                else if (gPaused) scene = "Paused";
                else if (gPracticeStandby) scene = "Setting up practice";
                else if (gPractice.enabled) scene = "Practicing";
                else if (replaying()) scene = "Watching a replay";
                else if (gAutoplay) scene = "Watching autoplay";
                else scene = "Playing a chart";
            }
            if (scene != previousDiscordScene || chart != previousDiscordChart ||
                (chart >= 0 && gPlaybackGeneration != previousDiscordGeneration)) {
                const std::wstring_view title = chart >= 0 && chart < static_cast<int>(gCharts.size()) ?
                    std::wstring_view(gCharts[chart].title) : std::wstring_view{};
                discordPresence.publish(scene, title);
                previousDiscordScene = scene;
                previousDiscordChart = chart;
                previousDiscordGeneration = gPlaybackGeneration;
            }
        } else if (!previousDiscordScene.empty()) {
            discordPresence.publish();
            previousDiscordScene = {};
        }
        if (!gPlaying || gPaused) latencyControl.endFrame();
        if (gOutputWakeReady) {
            gOutputWakeReady = false;
            handled = true;
            // A due simulation/Reflex frame will paint the freshest state and
            // consume the reserved permit itself. Never invoke SDK Sleep twice.
            if (!latencyFrame && (gPaused || !gFramePacer.due())) retryPendingGpuOutput();
        }
        const bool browsing = !gPlaying && !gShowingResult && !gLoading;
        const bool listMoving = browsing && songListMoving();
        int idleFps = 0;
        if (browsing) {
            const auto selectNow = SelectFrameClock::Clock::now();
            const bool eligible = gSelectPowerSaving && !gStartupSplash && !gSettingsWindow && !listMoving && !gControls.pending();
            if (!eligible || gLastSelectActivity == SelectFrameClock::Clock::time_point{}) gLastSelectActivity = selectNow;
            idleFps = SelectFrameClock::idleLimit(selectNow, gLastSelectActivity, eligible, gSelectPowerDelay, gSelectPowerFps);
            gSelectFrameClock.setIdleFps(idleFps);
            tickBrowseMedia();
            // Select frames follow the select FPS setting (60, 120 or the monitor), not the play frame target.
            // The same clock drives held UP/DOWN and the list slide, so the list moves before it is drawn.
            followSelectMonitor();
            if ((listMoving || selectSceneAnimating()) && gSelectFrameClock.due(SelectFrameClock::Clock::now())) {
                turn.reset();
                frameprof::loopWait.end();
                gSelectFrameClock.advance(SelectFrameClock::Clock::now());
                if (listMoving) { FRAME_STAGE(Logic); tickSongListAnimations(); }
                if (selectSceneAnimating()) { InvalidateRect(gWindow, nullptr, FALSE); UpdateWindow(gWindow); }
            }
        } else {
            gLastSelectActivity = {};
            gSelectFrameClock.setIdleFps(0);
            if (gSongListHeldKey || gSongListScroll.animating) tickSongListAnimations(); // drops both
            gSelectionAudio.stopMusic();if(!gBrowseMediaKey.empty())stopBrowseMedia();
        }
        if (!(gLoading && gLoadResult.playback) && !gShowingResult) gTransitionClockActive = false; // re-read the monitor next time
        // While a play frame is awaited by polling, a turn that found nothing to do was part of the wait.
        if (frameprof::on() && gPlaying && !handled && !latencyFrame && !gFramePacer.due()) turn->abandon();
        turn.reset();
        if (gPlaying && gPaused) {
            frameprof::recorder.suspend();
            frameprof::loopWait.begin(frameprof::Wait::Idle);
            const DWORD waitResult = waitForPlaybackWork(nullptr, gShowResourceUsage ? 500 : INFINITE);
            if (gShowResourceUsage && waitResult == WAIT_TIMEOUT) {
                gSystemResources.sample();
                InvalidateRect(gWindow, nullptr, FALSE);
                UpdateWindow(gWindow);
            }
            continue;
        }
        if (gPlaying) {
            if (latencyFrame || gFramePacer.due()) {
                frameprof::loopWait.end();
                if (gShowResourceUsage || gCpuLimitPercent < 100) gSystemResources.sample();
                const int cpuWait = gSystemResources.cpuThrottleWaitMilliseconds(gCpuLimitPercent, gTargetFps);
                if (cpuWait > 0) {
                    FRAME_WAIT(Limiter);
                    MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(cpuWait), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                }
                updatePlaybackFrame();
                FRAME_STAGE(Logic);
                latencyControl.endFrame();
                updateVblankAlignment();
                gFramePacer.advance();
                continue;
            }
            frameprof::loopWait.begin(frameprof::Wait::Limiter);
            if (gFramePacer.pollBeforeDeadline()) {
                if (const HANDLE output = pendingGpuOutputHandle(); output && WaitForSingleObject(output, 0) == WAIT_OBJECT_0) {
                    gOutputWakeReady = gCompositionPresenter.acceptPresentationWake(output);
                    continue;
                }
                YieldProcessor();
                continue;
            }
            HANDLE timer = gFramePacer.arm();
            waitForPlaybackWork(timer, timer ? INFINITE : 1);
        } else if (gLoading && gLoadResult.playback) {
            { FRAME_STAGE(Prepare); pollPreparingPlayback(); }
            // Right after a frame there is the most time until the next one.
            if (tickTransitionFrame() && gPlaybackJob.active && gPlaybackJob.applied && !gLoadCancelled) prewarmPlayTextStep();
            frameprof::loopWait.begin(frameprof::Wait::Limiter);
            waitForTransitionFrame();
        } else if (resultSceneAnimating()) {
            // The LR2 result's timer keeps handling its exit; its frames follow the monitor here.
            tickTransitionFrame();
            frameprof::loopWait.begin(frameprof::Wait::Limiter);
            waitForTransitionFrame();
        } else {
            const bool hasFrameDrivenBrowseWork = browsing && (selectSceneAnimating() || listMoving);
            const bool browseWorkerPending = !gLoading && !gShowingResult &&
                (gSongPreview.retiring() || !gBrowseReplayLookup.empty() || gReplayStore.hasPendingDisplaySlots() ||
                 (!gSettingsWindow && gSongIndexWorker.hasPending()));
            const bool previewPolling = browsing && gSongPreviewEnabled;
            const bool hasPeriodicBrowseWork = hasFrameDrivenBrowseWork || browseWorkerPending || previewPolling;
            const auto waitFrom = SelectFrameClock::Clock::now();
            const HANDLE frameTimer = hasFrameDrivenBrowseWork ? clockTimer.arm(gSelectFrameClock.remaining(waitFrom)) : nullptr;
            DWORD waitMs = frameTimer ? INFINITE : hasFrameDrivenBrowseWork ? gSelectFrameClock.waitMilliseconds(waitFrom) :
                gShowResourceUsage ? 500 : INFINITE;
            if (idleFps && !waitMs && !gSelectFrameClock.due(SelectFrameClock::Clock::now())) waitMs = 1;
            if (previewPolling) waitMs = std::min<DWORD>(waitMs, idleFps ? 33 : 16);
            if (browseWorkerPending) waitMs = std::min<DWORD>(waitMs, 33);
            if (gControls.pending()) waitMs = std::min<DWORD>(waitMs, 10); // a held option button repeats
            // A frame Present rejected has no handle to wait on; offer it again shortly.
            const bool rejected = selectSkinOnScreen() && gCompositionPresenter.presentationRejected();
            if (rejected) waitMs = std::min<DWORD>(waitMs, 1);
            const HANDLE output = pendingSelectOutputHandle();
            std::array<HANDLE, 3> handles{};
            DWORD count = 0;
            if (output) handles[count++] = output; // first: the result below is compared with it
            if (const HANDLE controller = controllerPollWaitHandle()) handles[count++] = controller;
            if (frameTimer) handles[count++] = frameTimer;
            // With nothing due to move, the gap until the next picture is not a slow frame.
            if (frameprof::on() && !hasFrameDrivenBrowseWork && !skinTimerAnimating()) frameprof::recorder.suspend();
            frameprof::loopWait.begin(output || rejected ? frameprof::Wait::Output :
                hasFrameDrivenBrowseWork ? frameprof::Wait::Limiter : frameprof::Wait::Idle);
            const DWORD waitResult = MsgWaitForMultipleObjectsEx(count, handles.data(), waitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (output || rejected || !hasFrameDrivenBrowseWork) frameprof::loopWait.end();
            if (output && waitResult == WAIT_OBJECT_0 && gCompositionPresenter.acceptPresentationWake(output)) {
                InvalidateRect(gWindow, nullptr, FALSE);
                UpdateWindow(gWindow);
            }
            const auto resubmitted = [] { const frameprof::FrameScope profiledFrame; return gCompositionPresenter.resubmitRejectedFrame(); };
            if (rejected && !resubmitted()) {
                InvalidateRect(gWindow, nullptr, FALSE); // the device is gone; paint rebuilds it
                UpdateWindow(gWindow);
            }
            if (gShowResourceUsage && !hasPeriodicBrowseWork && waitResult == WAIT_TIMEOUT) {
                gSystemResources.sample();
                InvalidateRect(gWindow, nullptr, FALSE);
                UpdateWindow(gWindow);
            }
        }
    }
    return static_cast<int>(message.wParam);
}
