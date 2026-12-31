UINT laneKey(int lane) {
    auto mode=bms::ChartMode::SevenKey;
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size()))mode=gCharts[gActiveChartIndex].mode;
    return bms::laneKeyFor(gKeyProfiles,mode,lane);
}
UINT laneScratchBKey(int lane) {
    auto mode=bms::ChartMode::SevenKey;
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size()))mode=gCharts[gActiveChartIndex].mode;
    return bms::scratchBKeyFor(gKeyProfiles,mode,lane);
}
int keyLane(WPARAM key, LPARAM detail) {
    const UINT pressed=bms::physicalKey(key,detail);
    int count=8;if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size()))count=bms::chartLanes(gCharts[gActiveChartIndex]);
    for(int lane=0;lane<count;++lane)if(laneKey(lane)==pressed||(pressed&&laneScratchBKey(lane)==pressed))return lane;
    return -1;
}

// autoNote >= 0 is an autoplay press: it judges that note as PGREAT whatever the frame's exact time.
// The player's own keys do nothing during autoplay.
void pressLane(int lane, int autoNote = -1,int direction=0) {
    HUD_SCOPE(InputDown);
    const bool automatic = autoNote >= 0;
    if (!gPlaying || gPracticeStandby || gAccuracyRestartPending || gNoInputBenchmark || autoPlayedLane(lane) != automatic || lane < 0 || lane >= bms::maxLanes || gPressed[static_cast<size_t>(lane)]) return;
    if (replaying() != gReplayClock.has_value()) return; // While watching, only the recorded presses count.
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(lr2PlayEnding())return;
#endif
    BMS_PERF_SCOPE(inputMs);BMS_PERF_COUNT(keyDown);
    gPlayhead = heardPlayhead();BMS_PERF_EVENT(1,lane,gPlayhead);
    gReplayRecorder.add({direction==1?bms::ReplayAction::ScratchA:direction==2?bms::ReplayAction::ScratchB:bms::ReplayAction::Press,lane,gPlayhead,judgePlayhead()});
    const auto& chart = gCharts[static_cast<size_t>(gActiveChartIndex)];
    updateBgaState(chart, gPlayhead);
    gPressed[static_cast<size_t>(lane)] = true;
    if(!automatic&&!replaying()&&!gGhostPass)gBgaKeyCounter.press(chart.mode,lane);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene) {gLr2Play.keyOn[lane]=gPlayhead;gLr2Play.keyOff[lane]=-1;}
    if(const int slot=beatorajaTimerSlot(lane);slot>=0){setBeatorajaSkinTimer(beatorajaKeyTimer(100,slot),true);setBeatorajaSkinTimer(beatorajaKeyTimer(120,slot),false);}
#endif
    lr2JudgeLane(static_cast<std::size_t>(lane));
    if(!gGhostPass)gBgaSwitch.press(chart,lane,gPlayhead);
    if (lane == 0 && bms::hasScratch(chart.mode)) gScratchDisc.update(gPlayhead, true);
    gKeyBeams.setPressed(lane, true, gPlayhead);
    if(gHolds[lane].active() && chart.notes[gHolds[lane].noteIndex()].mode==bms::LongNoteMode::HCN) return;
    const auto& notes=chart.notes;
    const double judgeT=laneJudgePlayhead(lane);
    const bool lr2 = playUsesLr2Judgement();
    const double scale = playbackTimingScale();
    const double start = gPractice.enabled ? gPractice.startSeconds : 0;
    const auto lr2Press = lr2 && !automatic ? bms::judgeLr2Press(chart,gHit,lane,judgeT,scale,start)
        : bms::Lr2PressJudgement{};
    for (const auto index : lr2Press.extraBads) {
        gHit[index] = true;
        if (notes[index].longNote()) gLingeringLongNotes.push_back(index);
        const bool early = judgeT < notes[index].timeSeconds;
        ++gBeatorajaEarlyLate[static_cast<size_t>(TimingJudgement::Bad)][early ? 0 : 1];
        countBeatorajaBucket(gBeatorajaTimingBuckets,notes[index].timeSeconds,early ? 2u : 6u);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2PlayScene || lr2SlotActive(gLr2ResultFile)) ++(early ? gLr2Play.fastCount : gLr2Play.slowCount);
#endif
        if (gPlayAnalysis) gPlayAnalysis->aim(index);
        showTimingJudgement(TimingJudgement::Bad, 2);
        if (gPlaying && !gAccuracyRestartPending) scoreMissedChargeTail(notes[index]); // its hold never starts
        if (!gPlaying || gAccuracyRestartPending || gFailureEndingStarted) return;
    }
    const int nearest=automatic ? (static_cast<size_t>(autoNote)<gHit.size()&&!gHit[static_cast<size_t>(autoNote)]?autoNote:-1)
        : lr2 ? lr2Press.noteIndex : bms::nearestLaneNote(chart,gHit,lane,judgeT,scale,playJudgementProfile(),start);
    if (nearest >= 0) {
        gHit[static_cast<size_t>(nearest)] = true;
        const auto& note = notes[static_cast<size_t>(nearest)];
        const auto grade=automatic ? TimingJudgement::PGreat
            : lr2 ? lr2Press.grade : *bms::judgeLaneOffset(chart,judgeT,lane,(judgeT-note.timeSeconds)/scale,playJudgementProfile());
        const bool deferLn = lr2 && note.longNote() && note.mode == bms::LongNoteMode::LN;
        if (!lr2 || grade <= TimingJudgement::Good) {
            gFeedback.hit(lane, gPlayhead, !deferLn);
            if (!deferLn) gBattleTally.addCombo(gJudgedSide, 1);
        }
        gComboPop.start();
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if((gLr2PlayScene||gGhostPass)&&grade<=TimingJudgement::Good)gLr2Play.bomb[lane]=gPlayhead;
        if(const int slot=beatorajaTimerSlot(lane);slot>=0&&grade<=TimingJudgement::Good)setBeatorajaSkinTimer(beatorajaKeyTimer(50,slot),true,true);
#endif
        if (!note.sampleId.empty()) playKeySound(note.sampleId);
        if (note.longNote()) {
            gHolds[static_cast<size_t>(lane)].start(static_cast<size_t>(nearest),note.timeSeconds+note.lengthSeconds,judgeT,note.mode,grade,bms::isScratchLane(chart,lane)?direction:0);
        }
        if (gPlayAnalysis) gPlayAnalysis->aim(static_cast<size_t>(nearest));
        if (!deferLn) showTimingJudgement(grade,note.longNote() && note.mode==bms::LongNoteMode::LN?0:2);
        // Auto-adjust learns from the raw offset (before the judge offset) so the correction cannot feed back into itself.
        if (!automatic && !replaying() && gAutoJudgeMode!=bms::AutoJudgeAdjuster::Off && !gPractice.enabled && static_cast<int>(grade)<=static_cast<int>(TimingJudgement::Good)) {
            const double raw=(gPlayhead-note.timeSeconds)/playbackTimingScale()*1000.0;
            // A scratch would skew the common offset, but not that of its own lane.
            if(gPlayLaneJudge)gLaneJudge.feed(static_cast<size_t>(lane),raw);
            else if(!bms::isScratchLane(chart,lane))gAutoJudge.feed(raw);
        }
        const double signedOffset=judgeT-note.timeSeconds;
        // Beatoraja FAST/SLOW counts (410-419) and last offset (525, early positive).
        if(!automatic&&std::abs(signedOffset)>0.000001)
        {
            ++gBeatorajaEarlyLate[static_cast<std::size_t>(std::min(static_cast<int>(grade),4))][signedOffset<0?0:1];
            if(grade!=TimingJudgement::PGreat)
                countBeatorajaBucket(gBeatorajaTimingBuckets,note.timeSeconds,(signedOffset<0?0u:4u)+static_cast<std::size_t>(grade)-1);
        }
        if(!automatic)gTimingStats.add(lane,signedOffset*1000/playbackTimingScale());
        if(gPlayAnalysis)gPlayAnalysis->time(lane,note.timeSeconds,signedOffset*1000/playbackTimingScale());
        gBeatorajaJudgeOffsetMs=static_cast<int>(std::lround(-signedOffset*1000/playbackTimingScale()));
#ifdef BMS_ENABLE_SKIN_BINDINGS
        pushBeatorajaRecentJudge(gBeatorajaJudgeOffsetMs);
        if(!deferLn&&!gGhostPass){
            if(!automatic)setBeatorajaKeyJudge(lane,static_cast<int>(grade),signedOffset<0);
            gBeatorajaPerfectSide=automatic||grade!=TimingJudgement::PGreat||!gBeatorajaJudgeOffsetMs?0:gBeatorajaJudgeOffsetMs>0?1:2;
        }
#endif
        const bool beyondThreshold=gTimingThresholdMs>0 && std::abs(signedOffset)*1000/scale+1e-7>=gTimingThresholdMs;
        const bool showHint=!automatic && gTimingHintCondition!=3 && std::abs(signedOffset)>0.000001 &&
            (static_cast<int>(grade)>gTimingHintCondition || beyondThreshold);
        gTimingHint=showHint?(signedOffset<0?-1:1):0;
        setSeparatedTimingHint(lane);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        // Counters keep the original grade rule even when the display includes PGREAT.
        if(showHint&&grade==TimingJudgement::PGreat)gLr2Play.fastSlow[gLr2Play.judgeSide?1:0]=signedOffset<0?1:2;
        if((gLr2PlayScene||lr2SlotActive(gLr2ResultFile))&&!automatic&&grade!=TimingJudgement::PGreat&&std::abs(signedOffset)>0.000001) {
            const bool early=signedOffset<0;
            gLr2Play.fastSlow[gLr2Play.judgeSide?1:0]=gTimingHint<0?1:gTimingHint>0?2:0;
            ++(early?gLr2Play.fastCount:gLr2Play.slowCount);
        }
#endif
    } else {
        const auto emptyPoor=!automatic&&playUsesEmptyPoor()
            ? (lr2 ? lr2Press.emptyPoor : bms::emptyPoorOffset(chart,lane,judgeT,scale,start)) : std::nullopt;
        const auto& indices = gLaneNoteIndices[static_cast<size_t>(lane)];
        if (!indices.empty()) {
            const auto next = std::upper_bound(indices.begin(), indices.end(), gPlayhead,
                [&](double time, size_t noteIndex) { return time < notes[noteIndex].timeSeconds; });
            const size_t noteIndex = next == indices.begin() ? indices.front() : *std::prev(next);
            const auto hidden=bms::hiddenAt(chart,lane,gPlayhead);
            if(hidden && (notes[noteIndex].timeSeconds>gPlayhead || hidden->timeSeconds>=notes[noteIndex].timeSeconds)) playKeySound(hidden->sampleId);
            else if (!notes[noteIndex].sampleId.empty()) playKeySound(notes[noteIndex].sampleId);
        } else if(const auto hidden=bms::hiddenAt(chart,lane,gPlayhead)) playKeySound(hidden->sampleId);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        setBeatorajaKeyJudge(lane,emptyPoor?5:-1,emptyPoor&&*emptyPoor<0);
#endif
        if(emptyPoor){showEmptyPoor(*emptyPoor);setSeparatedTimingHint(lane);} // last: an emptied gauge ends the play
    }
    InvalidateRect(gWindow, nullptr, FALSE);
}

// automatic marks autoplay's own release. During autoplay the player's releases (and the release of every
// lane when the window loses focus) leave autoplay's keys down; a replay's keys are left down the same way.
// judged is false for a replayed lift: a key that came up without being judged.
void releaseLaneInput(int lane, bool automatic = false, bool judged = true) {
    HUD_SCOPE(InputUp);
    if(lane<0||lane>=bms::maxLanes||!gPressed[lane])return;
    if(gPlaying&&autoPlayedLane(lane)&&!automatic)return;
    if(gPlaying&&replaying()&&!gReplayClock)return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool frozen=lr2PlayEnding(); // A release during the skin's ending is not judged.
#else
    const bool frozen=false;
#endif
    const bool judging=judged&&gPlaying&&!gPaused&&!frozen&&gActiveChartIndex>=0;
    if(gPlaying&&!frozen&&!judging)gReplayRecorder.add({bms::ReplayAction::Lift,lane,gPlayhead,judgePlayhead()});
    if(judging){
        BMS_PERF_SCOPE(inputMs);BMS_PERF_COUNT(keyUp);
        gPlayhead=heardPlayhead();BMS_PERF_EVENT(2,lane,gPlayhead);
        const double judgeT=laneJudgePlayhead(lane);
        gReplayRecorder.add({bms::ReplayAction::Release,lane,gPlayhead,judgePlayhead()});
        lr2JudgeLane(static_cast<std::size_t>(lane));
        const bool lr2 = playUsesLr2Judgement();
        if (!lr2 || !gHolds[lane].isLn()) showHoldCombo(gHolds[lane].takeComboTicks(judgeT));
        // Autoplay lets go exactly at the tail, so a late frame still ends the hold as a clean release.
        resolveHold(lane,gHolds[lane].release(judgeT,automatic?std::numeric_limits<double>::max():
            currentJudgementWindows().goodMs/1000.0*playbackTimingScale(),lr2));
    }
    gPressed[lane]=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene) {gLr2Play.keyOff[lane]=gPlayhead;gLr2Play.keyOn[lane]=-1;}
    if(const int slot=beatorajaTimerSlot(lane);slot>=0){setBeatorajaSkinTimer(beatorajaKeyTimer(120,slot),true);setBeatorajaSkinTimer(beatorajaKeyTimer(100,slot),false);}
#endif
    if(lane==0)gScratchDisc.update(gPlayhead,false);
    gKeyBeams.setPressed(lane,false,gPlayhead);
    InvalidateRect(gWindow,nullptr,FALSE);
}
// A scratch lane has two keys (A / B): which of them are down, while gKeyboardPressed[lane] is set.
std::array<unsigned char,bms::maxLanes> gScratchKeys{};

void reverseScratch(int lane){
    if(!gPlaying||gPaused||gActiveChartIndex<0||!gHolds[lane].bss()||!gHolds[lane].active()||(replaying()&&!gReplayClock))return;
    if(!replaying()&&!gGhostPass)gBgaKeyCounter.press(gCharts[gActiveChartIndex].mode,lane);
    gPlayhead=heardPlayhead();
    const auto t=laneJudgePlayhead(lane);
    gReplayRecorder.add({bms::ReplayAction::Reverse,lane,gPlayhead,judgePlayhead()});
    resolveHold(lane,gHolds[lane].reverse(t,currentJudgementWindows().goodMs/1000.0*playbackTimingScale()));
}
void keyboardLaneDown(int lane, WPARAM key, LPARAM detail) {
    const unsigned char bit=bms::physicalKey(key,detail)==laneScratchBKey(lane)?2:1;
    // Bit 30 is the state of the side-less VK_SHIFT / VK_CONTROL, so pressing the other side looks like an
    // auto-repeat. For those two, ignore it only when this lane is already down; any other repeat (e.g. a
    // key held across a restart, which clears gKeyboardPressed) is always ignored.
    if((detail&(1LL<<30))!=0&&((key!=VK_SHIFT&&key!=VK_CONTROL)||gKeyboardPressed[lane]))return;
    if(!gKeyboardPressed[lane])gScratchKeys[lane]=0;
    else if(gScratchKeys[lane]&bit)return;
    // Turning the other way while the first key is down scratches again, unless it holds a long note.
    const bool reversed=gKeyboardPressed[lane]&&gScratchKeys[lane]!=0;
    gScratchKeys[lane]|=bit;
    gKeyboardPressed[lane]=true;
    if(gHolds[lane].reversed(bit)){reverseScratch(lane);return;}
    if(reversed&&!gHolds[lane].active())releaseLaneInput(lane);
    pressLane(lane,-1,laneScratchBKey(lane)?bit:0);
}
void keyboardLaneUp(int lane, WPARAM key, LPARAM detail) {
    gScratchKeys[lane]&=static_cast<unsigned char>(~(bms::physicalKey(key,detail)==laneScratchBKey(lane)?2:1));
    if(gScratchKeys[lane])return; // the other scratch key is still down
    gKeyboardPressed[lane]=false;
    if(!gControllerPressed[lane])releaseLaneInput(lane);
}

// Manual reset keeps the wake pending while the player is waiting on other handles.
class ControllerPollTimer {
public:
    ControllerPollTimer() {
        timer_ = CreateWaitableTimerExW(nullptr, nullptr,
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION | CREATE_WAITABLE_TIMER_MANUAL_RESET, TIMER_ALL_ACCESS);
        if (!timer_) timer_ = CreateWaitableTimerW(nullptr, TRUE, nullptr);
    }
    ~ControllerPollTimer() { if (timer_) CloseHandle(timer_); }
    HANDLE handle() const { return armed_ ? timer_ : nullptr; }
    bool arm(int hz) {
        LARGE_INTEGER due{};
        due.QuadPart = -10'000'000LL / hz;
        armed_ = timer_ && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE);
        return armed_;
    }
    void stop() {
        if (timer_) CancelWaitableTimer(timer_);
        armed_ = false;
    }
private:
    HANDLE timer_{};
    bool armed_{};
} gControllerPollTimer;

HANDLE controllerPollWaitHandle() {
    return gControllerConfiguring ? nullptr : gControllerPollTimer.handle();
}

void restartControllerPolling() {
    if (!gWindow) return;
    KillTimer(gWindow, ID_CONTROLLER_POLL);
    if (!gController.listening()) {
        gControllerPollTimer.stop();
    } else if (!gControllerPollTimer.arm(gControllerPollingRate)) {
        SetTimer(gWindow, ID_CONTROLLER_POLL, 1000 / gControllerPollingRate, nullptr);
    }
}

void pollControllerInput() {
    if(gControllerConfiguring)return;
    const bool wasListening=gController.listening();
    const bool active=controllerOwnerActive()&&!gSettingsWindow&&!gCapturingBindings;
    gController.poll(active,[&](const bms::controller::State& state){
        feedController(state);
        if(active&&gPlaybackLoad.preparing()){
            const auto previewMode=gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())?gCharts[gActiveChartIndex].mode:bms::ChartMode::SevenKey;
            if(bms::smallModeKeys(previewMode)){
                for(int slot=0;slot<8;++slot)if(const int lane=bms::controllerSlotLane(previewMode,slot);lane>=0)gPlayPreview.held[lane]=state.lanes[slot];
            }else for(int lane=0;lane<8;++lane)gPlayPreview.held[lane]=state.lanes[lane];
            if(std::any_of(state.lanes.begin(),state.lanes.end(),[](bool held){return held;}))gPlayPreview.touched();
            return;
        }
        const bool playing=active&&gPlaying&&!gPaused;
        auto mode=bms::ChartMode::SevenKey;
        if(gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size()))mode=gCharts[gActiveChartIndex].mode;
        for(int slot=0;slot<16;++slot){
            const int lane=bms::controllerSlotLane(mode,slot);
            if(lane<0)continue;
            const bool previous=gControllerPressed[lane],next=playing&&state.lanes[slot];
            gControllerPressed[lane]=next;
            const int direction=bms::hasScratch(mode)&&(lane==0||lane==8)?state.scratch[lane/8]:0;
            if(next&&gHolds[lane].reversed(direction)){reverseScratch(lane);continue;}
            if(next&&!previous)pressLane(lane,-1,direction);
            else if(previous&&!next&&!gKeyboardPressed[lane])releaseLaneInput(lane);
            if(slot==0&&next&&previous&&state.scratchPulse&&!gKeyboardPressed[0]&&!gHolds[0].active()){
                releaseLaneInput(0);pressLane(0,-1,direction);
            }
        }
        if(state.menuPressed&&active&&gPlaying&&gPaused)resumePlayback();
    });
    if(wasListening&&!gController.listening())restartControllerPolling(); // until WM_DEVICECHANGE
}
void openControllerSettings() {
    if(gCapturingBindings)cancelKeyBindingCapture();
    gControllerConfiguring=true;
    for(int lane=0;lane<bms::maxLanes;++lane){gControllerPressed[lane]=false;if(!gKeyboardPressed[lane])releaseLaneInput(lane);}
    bms::controller::SettingsDialog dialog(gController,gSettingsWindow?gSettingsWindow:gWindow,gSettingsFile.wstring());
    dialog.show(gWindow,[](HWND window){themeUtility(window);},uiText);
    gControllerConfiguring=false;
    restartControllerPolling();
}
