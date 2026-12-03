// The beatoraja controls: keyboard messages become logical buttons (LogicalInput.h) and its commands run
// the engine's own functions. Lanes are still judged where they always were (keyLane -> pressLane).
// Included by Main.cpp after the gameplay files.

#ifdef BMS_ENABLE_SKIN_BINDINGS
bool lr2PlayInputLocked(); // Lr2SelectHost.inl, included later
#endif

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

bms::input::Screen controlScreen() {
    using bms::input::Screen;
    if (gSettingsWindow || gCapturingBindings || gPracticeWindow || gStartupSplash || gControllerConfiguring) return Screen::Other;
    if (gPlaying) {
        if (gPaused) return Screen::Other;
        if (gFailureEndingStarted) return Screen::PlayEnding;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (lr2PlayEnding()) return Screen::PlayEnding;
#endif
        return allNotesJudged() ? Screen::PlayAfterLastNote : Screen::Play;
    }
    // The wait before the song takes the play's controls, so hi-speed and cover can be set there.
    if (gLoading && gLoadResult.playback) return gLoadCancelled ? Screen::Other : Screen::Play;
    return Screen::Other;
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
    if (lane < 0) return std::nullopt;
    if (controlChartMode() == bms::ChartMode::PopnNine)
        return lane < 9 ? std::optional{std::pair{bms::input::keyButton(lane + 1), 1u}} : std::nullopt;
    const unsigned side = lane >= 8 ? 2u : 1u;
    if (lane % 8 == 0) return std::pair{pressed == laneScratchBKey(lane) ? Button::ScratchB : Button::ScratchA, side};
    return std::pair{bms::input::keyButton(lane % 8), side};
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
}

// The chart's own options exist only once this play's chart is prepared.
bool playChartPrepared() { return gPlaying || (gPlaybackJob.active && gPlaybackJob.applied); }

void changePlayHiSpeed(int direction) {
    if (gCourse.running() && gCourse.constraints().noSpeed) return; // no_speed
    const double delta = 0.25 * direction;
    if (playChartPrepared() && gChartOptions.manualHiSpeed)
        gChartOptions.hiSpeed = std::clamp((gChartOptions.hiSpeed > 0 ? gChartOptions.hiSpeed : gNoteSpeed) + delta, 0.25, 100.0);
    else {
        gNoteSpeed = std::clamp(gNoteSpeed + delta, 0.5, 10.0);
        gPlayAdjusted = true;
    }
    playViewAdjusted();
}

// direction +1 covers more from the top. With the cover off and HIDDEN on, it moves HIDDEN instead, the
// other way round (its edge follows the same turn of the scratch).
void changePlayCover(int direction) {
    if (playChartPrepared() && gChartOptions.hidden == L"m-sudden" && gLaneCoverPercent == 0)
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
    clearAccuracyRestart();
    if (!gPaused && allNotesJudged()) finishPlayback();
    else quitPausedPlayback();
}

int gRetryRequest = 0; // asked for while the play's ending runs: 1 a new arrangement, 2 the same one

bool retryAllowed() {
    return !gCourse.running() && !gPractice.enabled && !gAutoplay && !replaying() && !gNoInputBenchmark;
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
            static_cast<int>(gPlayLaneOption), static_cast<int>(gPlayLaneOption2P)};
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

// ---- Commands

void runControlCommands(const bms::input::Commands& commands) {
    using bms::input::Action;
    for (const auto& command : commands) {
        switch (command.action) {
        case Action::HiSpeed: changePlayHiSpeed(command.value); break;
        case Action::Cover: changePlayCover(command.value); break;
        case Action::CoverToggle: togglePlayCover(); break;
        case Action::Stop: stopPlay(); break;
        case Action::Finish: finishPlayback(); break;
        case Action::RetryNew: gRetryRequest = 1; break;
        case Action::RetrySame: gRetryRequest = 2; break;
        default: break;
        }
    }
}

void syncControlScreen(bms::input::Commands& commands) {
    gControls.setNineKeys(controlChartMode() == bms::ChartMode::PopnNine);
    gControls.setScreen(controlScreen(), commands);
}

// Once per loop: the long hold and the repeats of held buttons.
void tickControls() {
    bms::input::Commands commands;
    syncControlScreen(commands);
    if (gControls.pending()) gControls.tick(controlNow(), commands);
    runControlCommands(commands);
}

// The window lost focus: no key-up will arrive for what is held.
void releaseControls() {
    bms::input::Commands commands;
    gControls.releaseAll(commands);
    runControlCommands(commands);
}

// START / SELECT held before the song keeps it waiting until a second after they are let go; so does a
// window that lost focus, until a second after it is back.
bool playStartAllowed() {
    if (gStartAwaitsFocus) return false;
    if (gControls.modifierHeld()) gStartNotBefore = controlNow() + 1000;
    return !gControls.modifierHeld() && controlNow() >= gStartNotBefore;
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
    const Screen screen = gControls.screen();
    const bool playScreen = screen == Screen::Play || screen == Screen::PlayAfterLastNote || screen == Screen::PlayEnding;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (playScreen && gLoading && lr2PlayInputLocked()) return true;
#endif
    if (wheel) {
        if (screen != Screen::Play) return false;
        static int remainder = 0;
        remainder += GET_WHEEL_DELTA_WPARAM(message.wParam);
        const int notches = remainder / WHEEL_DELTA;
        remainder %= WHEEL_DELTA;
        for (int i = 0; i < std::abs(notches); ++i) changePlayCover(notches > 0 ? -1 : 1);
        return true;
    }
    const bool repeated = down && (message.lParam & (1LL << 30)) != 0;
    if (message.wParam == VK_ESCAPE) {
        if (!playScreen) return false;
        if (down && !repeated) stopPlay();
        return down;
    }
    const auto button = controlButton(message.wParam, message.lParam);
    if (!button) return false;
    if (down) gControls.press(button->first, button->second, controlNow(), commands);
    else gControls.release(button->first, button->second, controlNow(), commands);
    runControlCommands(commands);
    if (!playScreen) return false;
    const auto which = button->first;
    // Lanes go on to be judged, untranslated so a Korean IME composes nothing from them.
    if (bms::input::keyNumber(which) || which == bms::input::Button::ScratchA || which == bms::input::Button::ScratchB) {
        DispatchMessageW(&message);
        return true;
    }
    return true; // START, SELECT and the arrows are only controls here
}
