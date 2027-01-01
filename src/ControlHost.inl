// The beatoraja controls: keyboard messages become logical buttons (LogicalInput.h) and its commands run
// the engine's own functions. Lanes are still judged where they always were (keyLane -> pressLane).
// Included by Main.cpp just before the window procedure, after every function the commands run.

std::int64_t controlNow() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Every note head is judged and no long note is held: what is left of the song only has to play out.
bool allNotesJudged() {
    if (!gPlaying || gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return false;
    const auto& notes = gCharts[static_cast<std::size_t>(gActiveChartIndex)].notes;
    for (std::size_t i = gMissScanIndex; i < notes.size() && i < gHit.size(); ++i)
        if (!gHit[i]) return false;
    return std::none_of(gHolds.begin(), gHolds.end(), [](const LongNoteHold& hold) { return hold.active(); });
}

// The song list itself is what the player is looking at (no popup, search typing or information panel).
bool onSelectScreen() {
    return !gPlaying && !gShowingResult && !gLoading && gList && !gSettingsWindow &&
        !gStartupSplash && !gCapturingBindings && !gControllerConfiguring && !gKeyConfigWindow && !gSkinSelectWindow && !gLr2SkinSelectOpen && !gLr2KeyConfigOpen &&
        !gSongInfoVisible && !gChartWindow && !gLr2SearchEditing;
}

// A chosen song is fading the select skin out: nothing moves any more.
bool selectFading() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    return gLr2SelectFadeAt != std::chrono::steady_clock::time_point{};
#else
    return false;
#endif
}

bms::input::Screen controlScreen() {
    using bms::input::Screen;
    if (gSettingsWindow || gCapturingBindings || gStartupSplash || gControllerConfiguring) return Screen::Other;
    if (gPlaying && gPracticeStandby) return Screen::Practice;
    if (gPlaying) {
        if (gPaused) return Screen::Other;
        if (gFailureEndingStarted) return Screen::PlayEnding;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (lr2PlayEnding()) return Screen::PlayEnding;
#endif
        return allNotesJudged() ? Screen::PlayAfterLastNote : Screen::Play;
    }
    // The wait before the song takes the play's controls, so hi-speed and cover can be set there.
    if (gLoading && gLoadResult.playback) {
        if (gLoadCancelled) return Screen::Other;
        return songEntryActive() ? Screen::Decide : Screen::Play;
    }
    if (gShowingResult) return Screen::Result;
    return onSelectScreen() && !selectFading() ? Screen::Select : Screen::Other;
}

bms::ChartMode controlChartMode() {
    return gActiveChartIndex >= 0 && gActiveChartIndex < static_cast<int>(gCharts.size()) ?
        gCharts[static_cast<std::size_t>(gActiveChartIndex)].mode : bms::ChartMode::SevenKey;
}

// The logical button a key is, and which side of the keyboard it came from (two keys can be one button).
std::optional<std::pair<bms::input::Button, unsigned>> controlButton(WPARAM key, LPARAM detail) {
    using bms::input::Button;
    const UINT pressed = bms::physicalKey(key, detail);
    if (pressed == 'Q') return std::pair{Button::Start, 1u};
    if (pressed == 'W') return std::pair{Button::Select, 1u};
    if (pressed == VK_UP) return std::pair{Button::Up, 1u};
    if (pressed == VK_DOWN) return std::pair{Button::Down, 1u};
    const int lane = keyLane(key, detail);
    // 24KEY keys are only lanes: they have no logical button (handleControlMessage sends them on).
    if (lane < 0 || controlChartMode() == bms::ChartMode::Keyboard24) return std::nullopt;
    if (!bms::hasScratch(controlChartMode()))
        return lane < 9 ? std::optional{std::pair{bms::input::keyButton(lane + 1), 1u}} : std::nullopt;
    const unsigned side = lane >= 8 ? 2u : 1u;
    if (lane % 8 == 0) return std::pair{pressed == laneScratchBKey(lane) ? Button::ScratchB : Button::ScratchA, side};
    return std::pair{bms::input::keyButton(lane % 8), side};
}

// The select screen plays every key mode with the 7KEY bindings, as beatoraja does.
std::optional<bms::input::Button> selectButton(UINT pressed) {
    using bms::input::Button;
    if (pressed == 'Q') return Button::Start;
    if (pressed == 'W') return Button::Select;
    if (pressed == VK_UP) return Button::Up;
    if (pressed == VK_DOWN) return Button::Down;
    if (!pressed) return std::nullopt;
    for (int lane = 0; lane < 8; ++lane) {
        if (bms::laneKeyFor(gKeyProfiles, bms::ChartMode::SevenKey, lane) == pressed)
            return lane ? bms::input::keyButton(lane) : Button::ScratchA;
        if (!lane && bms::scratchBKeyFor(gKeyProfiles, bms::ChartMode::SevenKey, lane) == pressed) return Button::ScratchB;
    }
    return std::nullopt;
}

// The button each held key went down as: the screen (and with it the mapping) may change before it is let go.
std::array<std::optional<std::pair<bms::input::Button, unsigned>>, 256> gKeyButtons;
constexpr unsigned digitFiveSource = 4; // the 5 key stands in for START and SELECT together

void releaseControlKey(UINT key, bms::input::Commands& out) {
    if (key >= gKeyButtons.size() || !gKeyButtons[key]) return;
    const auto [button, source] = *std::exchange(gKeyButtons[key], std::nullopt);
    gControls.release(button, source, controlNow(), out);
}
// A new press (not the keyboard's repeat) of a key still marked as held: its key-up went elsewhere.
void pressControlKey(UINT key, bms::input::Button button, unsigned source, bool repeated, bms::input::Commands& out) {
    if (key >= gKeyButtons.size()) return;
    if (!repeated) releaseControlKey(key, out);
    if (gKeyButtons[key]) return;
    gKeyButtons[key] = std::pair{button, source};
    gControls.press(button, source, controlNow(), out);
}
bool gDigitFiveHeld{};
void releaseDigitFive(bms::input::Commands& out) {
    if (!std::exchange(gDigitFiveHeld, false)) return;
    gControls.release(bms::input::Button::Start, digitFiveSource, controlNow(), out);
    gControls.release(bms::input::Button::Select, digitFiveSource, controlNow(), out);
}

// ---- Select screen options (START / SELECT held)

void optionChanged(const std::wstring& text) {
    setStatus(text);
    triggerSystemSound(bms::SystemSound::OptionChange);
    InvalidateRect(gWindow, nullptr, FALSE);
}

void stepDoubleOption(int direction) {
    const int next = (static_cast<int>(gDpOption) + (direction > 0 ? 1 : bms::dpOptionCount - 1)) % bms::dpOptionCount;
    if (postSetting(ID_DP_OPTION, next))
        optionChanged(uiFormat(L"DP 옵션: {0}", bms::dpOptionName(bms::dpOptionFromInt(next))));
}

void stepLaneOption(bool second, int direction) {
    const int current = static_cast<int>(second ? gLaneOption2P : gLaneOption);
    const int next = (current + (direction > 0 ? 1 : bms::laneOptionCount - 1)) % bms::laneOptionCount;
    if (postSetting(second ? ID_LANE_OPTION_2P : ID_LANE_OPTION, next))
        optionChanged(uiFormat(second ? L"2P 배치: {0}" : L"1P 배치: {0}", bms::laneOptionName(static_cast<bms::LaneOption>(next))));
}

void stepGauge() {
    const int next = (static_cast<int>(gGrooveGaugeMode) + 1) % grooveGaugeModeCount;
    if (postSetting(ID_GROOVE_GAUGE, next))
        optionChanged(uiFormat(L"게이지: {0}", grooveGaugeModeName(static_cast<GrooveGaugeMode>(next))));
}

void stepHiSpeedFix() {
    static constexpr std::array<const wchar_t*, bms::hiSpeedFixCount> names{
        L"Off", L"Start BPM", L"Max BPM", L"Main BPM", L"Min BPM", L"Constant"};
    int count = bms::hiSpeedFixCount;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // Only the values the skin's picture shows (LR2 skins have five: OFF to MIN BPM, no CONSTANT).
    const int shown = gLr2SelectActive && gLr2SelectScene ? gLr2SelectScene->buttonStates(55) : 0;
    if (shown > 0) count = std::min(shown, count);
#endif
    const int current = static_cast<int>(gHiSpeedFix);
    const int next = current + 1 >= count ? 0 : current + 1;
    if (postSetting(ID_HI_SPEED_FIX, next))
        optionChanged(std::wstring(L"HI-SPEED FIX: ") + names[static_cast<std::size_t>(next)]);
}

void stepTarget(bool forward) {
    static constexpr std::array<const wchar_t*, bms::targetKindCount> names{
        L"MY BEST", L"RANK AAA", L"RANK AA", L"RANK A", L"DEFAULT", L"OFF"};
    gTargetKind = bms::nextTargetKind(gTargetKind, forward);
    saveDisplaySettings();
    optionChanged(uiFormat(L"타깃: {0}", names[static_cast<std::size_t>(gTargetKind)]));
}

void toggleBga() {
    static int remembered = 50;
    if (gBgaBrightness > 0) remembered = gBgaBrightness;
    const int next = gBgaBrightness > 0 ? 0 : remembered;
    if (next == 0) postSetting(ID_BGA_AUTO_ONLY, 0); // this key turns the BGA plainly off and on
    if (postSetting(ID_BGA_DARKNESS, next)) optionChanged(next ? L"BGA: 켜기" : L"BGA: 끄기");
}

void stepAutoJudge() {
    static constexpr std::array<const wchar_t*, 3> names{L"Off", L"Suggest After Song", L"Realtime"};
    const int next = (gAutoJudgeMode + 1) % 3;
    if (postSetting(ID_AUTO_JUDGE_MODE, next))
        optionChanged(uiFormat(L"자동 판정 조정: {0}", names[static_cast<std::size_t>(next)]));
}

void stepNoteTiming(int direction) {
    const int next = bms::clampOffsetMs(gTimingOffsets.displayMs + direction);
    if (postSetting(ID_NOTE_DISPLAY_OFFSET, next))
        optionChanged(uiFormat(L"노트 표시 타이밍: {0} ms", next));
}

// ---- Select screen actions

// Moves to the next replay slot the selected chart has (any slot when it has none).
void toggleReplaySlot() {
    bms::ReplaySlots available{};
    const int index = selectedIndex();
    if (index >= 0 && index < static_cast<int>(gCharts.size()))
        available = replayStore().availableSlots(chartRecordId(gCharts[static_cast<std::size_t>(index)]).key);
    gSelectReplaySlot = bms::nextReplaySlot(gSelectReplaySlot, available);
    constexpr std::array<const wchar_t*, bms::replaySlotCount> names{L"최고 점수", L"최근 플레이", L"최소 미스", L"최대 콤보"};
    const auto slot = static_cast<std::size_t>(gSelectReplaySlot);
    optionChanged(uiFormat(L"리플레이 {0}: {1}", slot + 1, uiText(names[slot])));
}

// Key 7 on a chart: watch its replay, or play it when there is none.
void watchOrPlaySelected() {
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return;
    const auto key = chartRecordId(gCharts[static_cast<std::size_t>(index)]).key;
    auto data = replayStore().load(key, gSelectReplaySlot);
    if (!data) data = replayStore().load(key, bms::ReplaySlot::Last);
    if (data) beginSelectedChart(false, false, std::make_shared<const bms::ReplayData>(std::move(*data)));
    else beginSelectedChart();
}

// Keys 1 / 3 / 5 / 7: a folder or settings row opens; a chart is played, practised, auto-played or watched.
void runSelectKey(int key) {
    gAudio.triggerEffect(L"click");
    if (navigateSongFolder()) return;
    if (key == 3) openPracticeSetup();
    else if (key == 5) beginSelectedChart(false, true);
    else if (key == 7) watchOrPlaySelected();
    else beginSelectedChart();
}

void showSelectPanel([[maybe_unused]] int panel) {
    if (panel) clearSongListHeldKey();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (!gLr2SelectActive) return;
    if (panel) setLr2SelectPanel(panel);
    else if (gLr2SelectPanel >= 1 && gLr2SelectPanel <= 3) setLr2SelectPanel(0);
    InvalidateRect(gWindow, nullptr, FALSE);
#endif
}

// ---- Hi-speed and lane cover while playing (and in the wait before the song)

bool gPlayAdjusted = false; // saved when the play is over, not on every repeat of a held key

void playViewAdjusted() {
    gBgaBackplateDirty = true;
    if (gLoading) {
        gPlayPreview.touched();
        gPlayPreview.requested = false;
        gPlaybackJob.previewDirty = true;
    }
    InvalidateRect(gWindow, nullptr, FALSE);
}

void savePlayAdjustments() {
    if (!gPlayAdjusted) return;
    gPlayAdjusted = false;
    saveDisplaySettings();
    if (gGreenTarget > 0)
        WritePrivateProfileStringW(L"PlayTools", L"Green", std::to_wstring(gGreenTarget).c_str(), gSettingsFile.c_str());
}

// The chart's own options exist only once this play's chart is prepared.
bool playChartPrepared() { return gPlaying || (gPlaybackJob.active && gPlaybackJob.applied); }

void changePlayHiSpeed(int direction) {
    if (gCourse.running() && gCourse.constraints().noSpeed) return; // no_speed
    const double delta = 0.25 * direction;
    const bool manual = playChartPrepared() && gChartOptions.manualHiSpeed;
    // FLOATING: the speed keys move the green number instead (10 per press, 1 with Shift). Faster is smaller.
    if (gGreenTarget > 0 && !manual) {
        const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 1 : 10;
        gGreenTarget = std::clamp(gGreenTarget - direction * step, 1, 2000);
        gPlayAdjusted = true; // written with the other play adjustments, not on every key press
        setStatus(L"GREEN " + std::to_wstring(gGreenTarget));
        playViewAdjusted();
        return;
    }
    if (manual)
        gChartOptions.hiSpeed = std::clamp((gChartOptions.hiSpeed > 0 ? gChartOptions.hiSpeed : gNoteSpeed) + delta, 0.25, 100.0);
    else {
        gNoteSpeed = std::clamp(gNoteSpeed + delta, 0.5, 10.0);
        gPlayAdjusted = true;
    }
    playViewAdjusted();
}

// LIFT raises the judge line (a negative judge-line offset). direction +1 lowers it, like the cover's edge;
// it stops at the normal position, which turns LIFT off.
void changePlayLift(int direction) {
    const int nominal = int(std::lround(gWindowHeight * 2.0 / 3.0));
    const int step = std::max(1, int(std::lround(gWindowHeight / 200.0)));
    gJudgeLineOffset = std::clamp(gJudgeLineOffset + direction * step, std::min(0, 40 - nominal), 0);
    gPlayAdjusted = true;
    playViewAdjusted();
}

// direction +1 covers more from the top. Like IIDX, SUDDEN+ moves first while it is open; with SUDDEN+ at 0%
// and LIFT on, LIFT moves. With the cover off and HIDDEN on, it moves HIDDEN instead, the other way round
// (its edge follows the same turn of the scratch).
void changePlayCover(int direction) {
    const bool authored = playChartPrepared() && gChartOptions.hidden == L"m-sudden" && gLaneCoverPercent == 0;
    if ((authored ? gAuthoredCoverPercent : gLaneCoverPercent) == 0 && gJudgeLineOffset < 0) {
        changePlayLift(direction);
        return;
    }
    if (authored)
        gAuthoredCoverPercent = std::clamp(gAuthoredCoverPercent + direction, 0, 100);
    else {
        if (gLaneCoverPercent == 0 && gLaneHiddenPercent > 0) gLaneHiddenPercent = std::clamp(gLaneHiddenPercent - direction, 0, 100);
        else gLaneCoverPercent = std::clamp(gLaneCoverPercent + direction, 0, 100);
        gPlayAdjusted = true;
    }
    playViewAdjusted();
}

void togglePlayCover() {
    static int remembered = 20;
    if (gLaneCoverPercent > 0) {
        remembered = gLaneCoverPercent;
        gLaneCoverPercent = 0;
    } else gLaneCoverPercent = remembered;
    gPlayAdjusted = true;
    playViewAdjusted();
}

// ---- Stop, retry

// Esc, START+SELECT held, or the window losing focus.
void stopPlay() {
    if (!gPlaying) {
        if (gLoading && gLoadResult.playback && !gLoadCancelled) {
            gLoadCancelled = true;
            setStatus(L"불러오기를 취소하고 있습니다...");
        }
        return;
    }
    if (gFailureEndingStarted) return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (lr2PlayEnding()) return;
#endif
    if (gPracticeStandby) { showBrowseView(); return; } // from the setup, back to the song list
    clearAccuracyRestart();
    if (gPractice.enabled) { endPracticeRun(); return; } // from a run, back to the setup
    if (!gPaused && allNotesJudged()) finishPlayback();
    else quitPausedPlayback();
}

int gRetryRequest = 0; // asked for while the play's ending runs: 1 a new arrangement, 2 the same one

bool retryAllowed() {
    return !gCourse.running() && !gCourseResultShown && !gPractice.enabled && !gAutoplay && !replaying() && !gNoInputBenchmark;
}

// As the ending of a stopped or failed play closes: START alone retries with a new arrangement, SELECT
// alone with the same one (pressed during the ending, or still held).
int takeRetryRequest(bool eligible) {
    int request = std::exchange(gRetryRequest, 0);
    if (!eligible || !retryAllowed()) return 0;
    const bool start = gControls.held(bms::input::Button::Start), select = gControls.held(bms::input::Button::Select);
    if (!request && start != select) request = start ? 1 : 2;
    return request;
}

// From the result screen: the same chart again, without the decide screen.
void retryPlay(bool sameArrangement) {
    if (!gShowingResult || !retryAllowed()) return;
    const int index = gActiveChartIndex;
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return;
    std::optional<PlayRetry> same;
    if (sameArrangement) {
        const auto& chart = gCharts[static_cast<std::size_t>(index)];
        same = PlayRetry{chart.controlSeed, chart.optionSeed, gPlayLaneSeed,
            static_cast<int>(gPlayLaneOption), static_cast<int>(gPlayLaneOption2P),
            static_cast<int>((gGhost||gIrBattleEx) ? bms::DpOption::Ghost : gPlayDpOption), // a ghost battle is retried as one
            gAdaptivePlan};
    }
    gAutoJudgePending = false; // its question would hold up the next play
    showBrowseView();
    if (gShowingResult || gPlaying || gLoading) return;
    gPendingRetry = same;
    const int intro = std::exchange(gIntroEnabled, 0);
    beginSelectedChart(false, false, {}, index);
    gIntroEnabled = intro;
    gPendingRetry.reset();
}

// The only way off the result screen: key 5 / 7 pressed there and still held starts the chart again,
// with a new arrangement or the same one.
void finishResultExit() {
    KillTimer(gWindow, ID_RESULT_LEAVE);
    const int key = std::exchange(gResultRetryKey, 0);
    if (key && retryAllowed() && gControls.held(bms::input::keyButton(key))) { retryPlay(key == 7); return; }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (showLr2CourseResult()) return;
#endif
    showBrowseView();
}

// ---- Commands

void runControlCommands(const bms::input::Commands& commands) {
    using bms::input::Action;
    std::optional<int> panel; // the 5 key presses two buttons at once: only the last panel opens
    for (const auto& command : commands) {
        switch (command.action) {
        case Action::HiSpeed: changePlayHiSpeed(command.value); break;
        case Action::Cover: changePlayCover(command.value); break;
        case Action::CoverToggle: togglePlayCover(); break;
        case Action::Stop: stopPlay(); break;
        case Action::Finish: finishPlayback(); break;
        case Action::RetryNew: gRetryRequest = 1; break;
        case Action::RetrySame: gRetryRequest = 2; break;
        case Action::MoveStart: holdSongListMove(command.value); break;
        case Action::MoveStop:
            if (gSongListHeldKey == static_cast<UINT>(command.value > 0 ? VK_DOWN : VK_UP)) clearSongListHeldKey();
            break;
        case Action::SelectKey: runSelectKey(command.value); break;
        case Action::FolderClose: navigateSongFolder(true); break;
        case Action::ReplaySlot: toggleReplaySlot(); break;
        case Action::Panel: panel = command.value; break;
        case Action::LaneOption1: stepLaneOption(false, command.value); break;
        case Action::LaneOption2: stepLaneOption(true, command.value); break;
        case Action::DoubleOption: stepDoubleOption(command.value); break;
        case Action::Target: stepTarget(command.value > 0); break;
        case Action::Gauge: stepGauge(); break;
        case Action::HiSpeedFix: stepHiSpeedFix(); break;
        case Action::Bga: toggleBga(); break;
        case Action::AutoAdjust: stepAutoJudge(); break;
        case Action::NoteTiming: stepNoteTiming(command.value); break;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        // beatoraja select skins only: LR2 skins keep SELECT alone and both + 2 / 4 / 6 without actions.
        case Action::Assist: if (gBeatorajaSelectSkin.active()) pressBeatorajaAssistKey(command.value); break;
        case Action::GaugeShift: if (gBeatorajaSelectSkin.active()) pressBeatorajaSelectButton(78, true); break;
        case Action::Duration: if (gBeatorajaSelectSkin.active()) stepBeatorajaDuration(command.value); break;
#endif
        case Action::DecideSkip:
            if (skipSongEntry()) InvalidateRect(gWindow, nullptr, FALSE);
            break;
        case Action::DecideCancel: stopPlay(); break;
        case Action::ResultOk:
            requestResultExit(false, retryAllowed() && (command.value == 5 || command.value == 7) ? command.value : 0);
            break;
        case Action::PracticeCursor: movePracticeCursor(command.value); break;
        case Action::PracticeValue: changePracticeValue(command.value, gControls.held(bms::input::Button::K4)); break;
        case Action::PracticeStart: startPracticeRun(); break;
        case Action::PracticeBack:
            if (gPracticeStandby) showBrowseView();
            break;
        default: break;
        }
    }
    if (panel) showSelectPanel(*panel);
}

void syncControlScreen(bms::input::Commands& commands) {
    const auto mode = controlChartMode();
    gControls.setNineKeys(mode == bms::ChartMode::PopnNine);
    unsigned faster = 0;
    const int smallKeys = bms::smallModeKeys(mode);
    for (int key = 1; key <= smallKeys; ++key) if (LaneLayout::smallBlackKey(smallKeys, key - 1)) faster |= 1u << key;
    gControls.setFasterKeys(smallKeys ? faster : bms::input::LogicalInput::evenKeys);
    gControls.setScreen(controlScreen(), commands);
}

// ---- Controller

bool controllerOwnerActive() {
    const HWND front = GetForegroundWindow();
    return front == gWindow;
}

// Every sample states what is held; the layer ignores what it already knows. Sources 8 (1P) and 16 (2P).
void feedController(const bms::controller::State& state) {
    using bms::input::Button;
    static bool fed = false;
    const bool any = state.start || state.select || state.scratch[0] || state.scratch[1] ||
        std::any_of(state.lanes.begin(), state.lanes.end(), [](bool held) { return held; });
    if (!any && !fed) return;
    if (gSelectPowerSaving && !gPlaying && !gShowingResult && !gLoading)
        gLastSelectActivity = SelectFrameClock::Clock::now();
    fed = any;
    bms::input::Commands commands;
    syncControlScreen(commands);
    const auto now = controlNow();
    const auto set = [&](Button button, unsigned source, bool held) {
        if (held) gControls.press(button, source, now, commands);
        else gControls.release(button, source, now, commands);
    };
    set(Button::Start, 8, state.start);
    set(Button::Select, 8, state.select);
    // In a play the controller's slots are lanes of the chart's mode; everywhere else they are 7KEY's.
    const auto screen = gControls.screen();
    const bool playing = screen == bms::input::Screen::Play || screen == bms::input::Screen::PlayAfterLastNote ||
        screen == bms::input::Screen::PlayEnding;
    const auto mode = playing ? controlChartMode() : bms::ChartMode::SevenKey;
    const bool keysOnly = !bms::hasScratch(mode);
    std::array<std::array<bool, 10>, 2> keys{};
    for (int slot = 0; slot < 16; ++slot) {
        if (!state.lanes[static_cast<std::size_t>(slot)]) continue;
        const int lane = playing ? bms::controllerSlotLane(mode, slot) : slot;
        if (lane < 0) continue;
        if (keysOnly) { if (lane < 9) keys[0][static_cast<std::size_t>(lane + 1)] = true; }
        else if (lane % 8) keys[lane >= 8 ? 1 : 0][static_cast<std::size_t>(lane % 8)] = true;
    }
    for (std::size_t side = 0; side < 2; ++side) {
        const unsigned source = side ? 16u : 8u;
        for (int key = 1; key <= 9; ++key) set(bms::input::keyButton(key), source, keys[side][static_cast<std::size_t>(key)]);
        // 4K and 6K have no lane for the turntable, so with START it still moves the cover.
        const int turn = keysOnly && !(mode == bms::ChartMode::FourKey || mode == bms::ChartMode::SixKey) ? 0 : state.scratch[side];
        set(Button::ScratchA, source, (turn & 1) != 0);
        set(Button::ScratchB, source, (turn & 2) != 0);
    }
    runControlCommands(commands);
}

// Once per loop: the long hold and the repeats of held buttons.
void tickControls() {
    bms::input::Commands commands;
    syncControlScreen(commands);
    // START / SELECT let go while a dialog had the keyboard never sent their key-up.
    if (gControls.screen() == bms::input::Screen::Select && gControls.modifierHeld())
        for (const UINT key : {UINT{'Q'}, UINT{'W'}})
            if (gKeyButtons[key] && (GetForegroundWindow() != gWindow || !(GetAsyncKeyState(static_cast<int>(key)) & 0x8000)))
                releaseControlKey(key, commands);
    if (gDigitFiveHeld && gControls.screen() == bms::input::Screen::Select &&
        (GetForegroundWindow() != gWindow || !(GetAsyncKeyState('5') & 0x8000)))
        releaseDigitFive(commands);
    if (gControls.pending()) gControls.tick(controlNow(), commands);
    runControlCommands(commands);
}

// The window lost focus: no key-up will arrive for what is held.
void releaseControls() {
    bms::input::Commands commands;
    gKeyButtons = {};
    gDigitFiveHeld = false;
    gControls.releaseAll(commands);
    runControlCommands(commands);
}

// START / SELECT held before the song keeps it waiting until a second after they are let go; so does a
// window that lost focus, until a second after it is back.
bool playStartAllowed() {
    if (gStartAwaitsFocus || gSettingsWindow) return false;
    if (gControls.modifierHeld()) gStartNotBefore = controlNow() + 1000;
    return !gControls.modifierHeld() && controlNow() >= gStartNotBefore;
}

// The function and number keys of the select screen. True when the key is one of them.
bool runSelectFunctionKey(UINT key, bool press) {
    switch (key) {
    // 3 and 7 do nothing, but must not reach the list's type-ahead either.
    case '0': case '1': case '2': case '3': case '4': case '6': case '7': case '9':
    case VK_F2: case VK_F3: case VK_F4: case VK_F12: break;
    default: return false;
    }
    if (!press) return true;
    switch (key) {
    case '0':
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (gLr2SelectActive) { gLr2SearchEditing = true; InvalidateRect(gWindow, nullptr, FALSE); break; }
#endif
        setStatus(L"곡 검색은 LR2 선곡 스킨에서 쓸 수 있습니다.");
        break;
    case '1': cycleKeyModeFilter(); triggerSystemSound(bms::SystemSound::OptionChange); break;
    case '2': cycleSongSort(true); triggerSystemSound(bms::SystemSound::OptionChange); break;
    case '4': toggleReplaySlot(); break;
    case '6': openKeyConfigScreen(); break;
    case '9': showSelectedChartErrors(); break;
    case VK_F3: postSetting(ID_RESOURCE_USAGE, gShowResourceUsage ? 0 : 1); break;
    case VK_F2:
        SendMessageW(gWindow, WM_COMMAND, ID_RESCAN, 0);
        refreshDifficultyTables();
        break;
    case VK_F4: postSetting(ID_SCREEN_MODE, gScreenMode == 2 ? 0 : 2); break;
    case VK_F12: openSkinSelectScreen(); break;
    }
    return true;
}

// The select screen. True when the message is dealt with; the arrows, wheel, Enter, Esc and 8 go on to
// their usual handlers unless an option is being held.
bool handleSelectMessage(const MSG& message) {
    using bms::input::Button;
    bms::input::Commands commands;
    const bool locked =
#ifdef BMS_ENABLE_SKIN_BINDINGS
        lr2SelectInputLocked(WM_KEYDOWN) ||
#endif
        selectFading();
    if (message.message == WM_MOUSEWHEEL) {
        if (!gControls.modifierHeld()) return false;
        static int remainder = 0;
        remainder += GET_WHEEL_DELTA_WPARAM(message.wParam);
        const int notches = remainder / WHEEL_DELTA;
        remainder %= WHEEL_DELTA;
        if (!locked && gControls.panel() == 1)
            for (int i = 0; i < std::abs(notches); ++i) stepTarget(notches > 0);
        return true;
    }
    const bool down = message.message == WM_KEYDOWN;
    const bool repeated = down && (message.lParam & (1LL << 30)) != 0;
    const UINT key = bms::physicalKey(message.wParam, message.lParam);
    if (key == '5') {
        if (!down) releaseDigitFive(commands);
        else if (!repeated && !locked) {
            releaseDigitFive(commands);
            gDigitFiveHeld = true;
            gControls.press(Button::Start, digitFiveSource, controlNow(), commands);
            gControls.press(Button::Select, digitFiveSource, controlNow(), commands);
        }
        runControlCommands(commands);
        return true;
    }
    const auto button = selectButton(key);
    if (button && (*button == Button::Up || *button == Button::Down)) {
        const bool held = gControls.modifierHeld();
        if (!down) releaseControlKey(key, commands);
        else if (held && !repeated && !locked) pressControlKey(key, *button, 1, false, commands);
        runControlCommands(commands);
        return held;
    }
    // Letters never reach the list (its type-ahead) or the IME, whether or not they are bound.
    const bool letter = (key >= 'A' && key <= 'Z') || (key >= VK_OEM_1 && key <= VK_OEM_102) || key == VK_SPACE;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool skinKey = gLr2SelectActive && gLr2SelectScene && lightLr2SelectKey(message.message, message.wParam, message.lParam);
#else
    const bool skinKey = false;
#endif
    if (button) {
        if (!down) releaseControlKey(key, commands);
        else if (!repeated && !locked) pressControlKey(key, *button, 1, false, commands);
        runControlCommands(commands);
        return true;
    }
    if (letter || skinKey) {
        if (!down) releaseControlKey(key, commands);
        runControlCommands(commands);
        return true;
    }
    return runSelectFunctionKey(key, down && !repeated && !locked && !gControls.modifierHeld());
}

// Called for every message before TranslateMessage. True when it is dealt with.
bool handleControlMessage(MSG& message) {
    using bms::input::Screen;
    const bool down = message.message == WM_KEYDOWN, up = message.message == WM_KEYUP;
    const bool wheel = message.message == WM_MOUSEWHEEL;
    if (!down && !up && !wheel) return false;
    bms::input::Commands commands;
    syncControlScreen(commands);
    runControlCommands(commands);
    commands.clear();
    if (onSelectScreen()) return handleSelectMessage(message);
    const Screen screen = gControls.screen();
    const bool playScreen = screen == Screen::Play || screen == Screen::PlayAfterLastNote || screen == Screen::PlayEnding;
    // Decide, result and practice take their buttons here, and the keyboard's repeats are not presses.
    const bool menuScreen = screen == Screen::Decide || screen == Screen::Result || screen == Screen::Practice;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // The skin's start lock holds back presses only: a key let go during it must not stay held.
    if (!up && (playScreen || screen == Screen::Decide) && gLoading && lr2PlayInputLocked()) return true;
#endif
    if (wheel) {
        if (screen == Screen::Practice) {
            changePracticeValue(GET_WHEEL_DELTA_WPARAM(message.wParam) > 0 ? 1 : -1, false);
            return true;
        }
        if (screen != Screen::Play) return false;
        static int remainder = 0;
        remainder += GET_WHEEL_DELTA_WPARAM(message.wParam);
        const int notches = remainder / WHEEL_DELTA;
        remainder %= WHEEL_DELTA;
        for (int i = 0; i < std::abs(notches); ++i) changePlayCover(notches > 0 ? -1 : 1);
        return true;
    }
    const bool repeated = down && (message.lParam & (1LL << 30)) != 0;
    if (screen == Screen::Result && (message.wParam == VK_ESCAPE || message.wParam == VK_RETURN)) {
        if (down && !repeated) requestResultExit();
        return true;
    }
    if (message.wParam == VK_ESCAPE) {
        if (!playScreen && screen != Screen::Decide && screen != Screen::Practice) return false;
        if (down && !repeated) stopPlay();
        return down;
    }
    // The practice setup also takes Enter and the left / right arrows, which are not buttons.
    if (screen == Screen::Practice && (message.wParam == VK_RETURN || message.wParam == VK_LEFT || message.wParam == VK_RIGHT)) {
        if (down && message.wParam == VK_RETURN) { if (!repeated) startPracticeRun(); }
        else if (down) changePracticeValue(message.wParam == VK_RIGHT ? 1 : -1, gControls.held(bms::input::Button::K4));
        return true;
    }
    const UINT key = bms::physicalKey(message.wParam, message.lParam);
    auto button = controlButton(message.wParam, message.lParam);
    // Decide, result and practice use the 7KEY bindings like the select screen (controlButton follows the chart
    // played last); keys 7KEY does not have, such as the 2P side's, keep that chart's meaning.
    if (menuScreen)
        if (const auto seven = selectButton(key)) button = std::pair{*seven, 1u};
    // A key held since another screen is let go as the button it went down as.
    if (up) releaseControlKey(key, commands);
    else if (button && !(repeated && menuScreen)) pressControlKey(key, button->first, button->second, repeated, commands);
    runControlCommands(commands);
    if (!button && playScreen && controlChartMode() == bms::ChartMode::Keyboard24 && keyLane(message.wParam, message.lParam) >= 0) {
        DispatchMessageW(&message); // judged like the lanes below, untranslated as well
        return true;
    }
    if (!button) return false;
    if (menuScreen) return true;
    if (!playScreen) return false;
    const auto which = button->first;
    // Lanes go on to be judged, untranslated so a Korean IME composes nothing from them.
    if (bms::input::keyNumber(which) || which == bms::input::Button::ScratchA || which == bms::input::Button::ScratchB) {
        DispatchMessageW(&message);
        return true;
    }
    return true; // START, SELECT and the arrows are only controls here
}
