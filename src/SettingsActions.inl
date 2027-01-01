// Included by Main.cpp inside its application namespace. Device operations
// remain here; their inputs and SettingsController contain no UI handles.
// What the play tools hold decides the record file and the song list, so it changes on song select only.
bool playToolsAvailable() {
    return !gStartupSplash && !gPlaying && !gLoading && !gShowingResult && !gCourse.active() && !gCourseResultShown;
}
std::wstring changeUniversalBgaFile(HWND owner, bool clear) {
    if (!playToolsAvailable()) return L"곡 선택 화면에서 변경하세요.";
    if (clear) gUniversalBgaFile.clear();
    else {
        std::array<wchar_t, 32768> path{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog); dialog.hwndOwner = owner;
        dialog.lpstrFilter = L"Image / Video\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.mp4;*.m4v;*.mov;*.wmv;*.avi;*.mpeg;*.mpg;*.m1v;*.m2v\0All files\0*.*\0\0";
        dialog.lpstrFile = path.data(); dialog.nMaxFile = static_cast<DWORD>(path.size());
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) return {};
        const std::filesystem::path selected(path.data());
        if (!UniversalBgaOutput::supports(selected)) return L"지원하지 않는 이미지 또는 영상 형식입니다.";
        if (BgaVideoLayers::isVideo(selected)) {
            VideoBga video;
            if (!video.open(selected)) return L"영상 파일을 열 수 없습니다.";
        } else {
            Gdiplus::Bitmap image(selected.c_str());
            if (image.GetLastStatus() != Gdiplus::Ok || !image.GetWidth() || !image.GetHeight() ||
                uint64_t(image.GetWidth()) * image.GetHeight() > 16ull * 1024 * 1024) return L"이미지 파일을 열 수 없습니다.";
        }
        gUniversalBgaFile = selected;
    }
    refreshUniversalBgaAvailability();
    saveDisplaySettings();
    return {};
}
// After [PlayTools] or [Filters] changed: reads them again with the records of the rules they select.
void reloadPlayRules() {
    gScoreSource = 0;
    loadPlayRecords();
    rebuildChartRecordKeys();
    irSkinInvalidate();
    rebuildSongRows(selectedGroupIndex());
}

int readSettingValue(int id) {
    if(id==ID_SEPARATOR_OPACITY)return gSeparatorOpacity;
    if (id >= ID_VOLUME_BASE && id < ID_VOLUME_BASE + 4) return gVolumes[id - ID_VOLUME_BASE];
    if (id >= ID_COLOR_BASE && id < ID_COLOR_BASE + 8) return gLaneColors[id - ID_COLOR_BASE];
    if (id >= ID_SEPARATOR_BASE && id < ID_SEPARATOR_BASE + 7) return gLaneSeparators[id - ID_SEPARATOR_BASE];
    if (id >= ID_AUTO_LANE && id < ID_AUTO_LANE + autoLaneKeys1P) return gAutoLanes >> (id - ID_AUTO_LANE) & 1;
    if (id >= ID_AUTO_LANE_2P && id < ID_AUTO_LANE_2P + autoLaneKeys2P) return gAutoLanes2P >> (id - ID_AUTO_LANE_2P) & 1;
    switch (id) {
    case ID_FPS: return gTargetFps;
    case ID_SPEED: return int(std::lround(gNoteSpeed * 4));
    case ID_HI_SPEED_FIX: return int(gHiSpeedFix);
    case ID_LANE_OPTION: return int(gLaneOption);
    case ID_LANE_OPTION_2P: return int(gLaneOption2P);
    case ID_DP_OPTION: return int(gDpOption);
    case ID_ADAPTIVE_FACTOR: case ID_ADAPTIVE_FACTOR+1: case ID_ADAPTIVE_FACTOR+2: case ID_ADAPTIVE_FACTOR+3:
    case ID_ADAPTIVE_FACTOR+4: case ID_ADAPTIVE_FACTOR+5: case ID_ADAPTIVE_FACTOR+6:
        return gAdaptiveSettings.uses(static_cast<bms::adaptive::Factor>(id - ID_ADAPTIVE_FACTOR));
    case ID_ADAPTIVE_MODE: return int(gAdaptiveSettings.mode);
    case ID_ADAPTIVE_STRENGTH: return gAdaptiveSettings.strength;
    case ID_GAUGE_AUTO_SHIFT: return gGaugeAutoShift;
    case ID_GAUGE_SHIFT_BOTTOM: return gGaugeShiftBottom;
    case ID_SELECT_FPS: return gSelectFrameClock.setting();
    case ID_SELECT_POWER_SAVING: return gSelectPowerSaving;
    case ID_DISCORD_PRESENCE: return gDiscordPresenceEnabled;
    case ID_TOP_MENU_BAR: return static_cast<int>(gTopMenuBarMode);
    case ID_SELECT_POWER_DELAY: return gSelectPowerDelay;
    case ID_SELECT_POWER_FPS: return gSelectPowerFps;
    case ID_BGA_VIDEO_FPS: return gBgaVideoFps;
    case ID_SKIN_JUDGEMENT_MODE:return gSkinJudgementMode;
    case ID_SKIN_COMBO_MODE:return gSkinComboMode;
    case ID_JUDGE_POSITION: return gJudgeLineOffset;
    case ID_LANE_TRANSPARENCY: return gLaneTransparency;
    case ID_BGA_DARKNESS: return gBgaBrightness;
    case ID_BGA_OUTPUT_MODE: return static_cast<int>(gBgaOutputMode);
    case ID_BGA_KEY_COUNT_RETAIN: return gBgaKeyCountRetain;
    case ID_BGA_VIDEO_RESOLUTION: return gBgaVideoScalePercent;
    case ID_BGA_SHARPENING: return gBgaSharpening;
    case ID_LANE_COVER: return gLaneCoverPercent;
    case ID_LANE_HIDDEN: return gLaneHiddenPercent;
    case ID_SCREEN_MODE: return gScreenMode;
    case ID_GEAR_POSITION: return gGearPosition;
    case ID_COMPOSITION: return gCompositionEnabled;
    case ID_DIRECT_COMPOSITION: return gDirectCompositionEnabled;
    case ID_LR2_ASPECT: return gLr2Stretch;
    case ID_LR2_UPSCALE: return static_cast<int>(gLr2UpscaleFilter);
    case ID_JUDGEMENT_PROFILE: return int(gJudgementProfile);
    case ID_NOTE_HEIGHT: return kFixedNoteHeight;
    case ID_GROOVE_GAUGE: return int(gGrooveGaugeMode);
    case ID_INTRO_ENABLE: return gIntroEnabled;
    case ID_CONTROLLER_POLL_RATE: return gControllerPollingRate;
    case ID_READY_BPM_BEEP: return gReadyBpmBeep;
    case ID_RECORD_SCREENSHOT: return gRecordScreenshot;
    case ID_START_WAIT: return gStartWaitEnabled;
    case ID_AUTO_SCRATCH: return gAutoScratch;
    case ID_AUTO_SCRATCH_2P: return gAutoScratch2P;
    case ID_HIDE_AUTO_LANES: return gHideAutoLanes;
    case ID_BGA_AUTO_ONLY: return gBgaAutoOnly;
    case ID_BPM_GUIDE: return gBpmGuide;
    case ID_HIDDEN_NOTE: return gShowHiddenNotes;
    case ID_PROCESSED_NOTE: return gMarkProcessedNotes;
    case ID_PREVIEW_START: return gPreviewStartMode;
    case ID_TIMING_HINT: return gTimingHintCondition;
    case ID_ACCURACY_LIMIT: return int(gAccuracyLimit);
    case ID_SOUND_BUFFER: return gSoundBufferFrames;
    case ID_AUDIO_OUTPUT_MODE: return audioOutputChoice();
    case ID_BROWSE_BACKGROUND: return gBrowseBackgroundMode;
    case ID_BACKGROUND_BLUR: return gBackgroundBlur;
    case ID_BACKGROUND_OPACITY: return gBackgroundOpacity;
    case ID_SONG_PREVIEW: return gSongPreviewEnabled;
    case ID_PREVIEW_VOLUME: return gPreviewVolume;
    case ID_SELECT_BGM_VOLUME: return gSelectBgmVolume;
    case ID_EQUALIZER: return AudioEngine::equalizer().enabled;
    case ID_EFFECTOR: return AudioEngine::effector().enabled;
    case ID_PITCH: return gPitch.on;
    case ID_AUDIO_LATENCY: return gTimingOffsets.audioMs;
    case ID_NOTE_DISPLAY_OFFSET: return gTimingOffsets.displayMs;
    case ID_JUDGE_TIMING_OFFSET: return gTimingOffsets.judgeMs;
    case ID_AUTO_JUDGE_MODE: return gAutoJudgeMode;
    case ID_LANE_AUTO_JUDGE: return gLaneJudgeEnabled;
    case ID_CPU_LIMIT: return gCpuLimitPercent;
    case ID_MEMORY_LIMIT: return gMemoryLimitPercent;
    case ID_GPU_LIMIT: return gGpuLimitPercent;
    case ID_RESOURCE_USAGE: return gShowResourceUsage;
    case ID_COMBO_TEXT_Y: return gComboTextYOffset;
    case ID_JUDGEMENT_TEXT_Y: return gJudgementTextYOffset;
    case ID_CPU_PERFORMANCE: return gCpuPerformanceMode;
    case ID_NOTE_SUBPIXEL: return gNoteSubpixel;
    case ID_NOTE_ANTIALIAS: return gNoteAntialias;
    case ID_LOW_LATENCY: return gReflexRequested;
    case ID_GREEN_NUMBER: return gGreenTarget;
    case ID_NORMALIZE_PLAY: return gNormalizePlay;
    case ID_NORMALIZE_PREVIEW: return gNormalizePreview;
    case ID_NO_MINE: return gNoMine;
    case ID_LEGACY_NOTE: return gLegacy;
    case ID_RESOLUTION:
        if (!gResolutionConfigured) return 0;
        for (size_t i = 0; i < gResolutionOptions.size(); ++i)
            if (gResolutionOptions[i].width == gResolutionWidth && gResolutionOptions[i].height == gResolutionHeight) return int(i + 1);
        return -1;
    default: return 0;
    }
}

bool applySettingValue(int id, int value, std::wstring& error) {
    if(id==ID_SEPARATOR_OPACITY){gSeparatorOpacity=value;gPlaybackJob.previewDirty=true;return true;}
    if (id >= ID_VOLUME_BASE && id < ID_VOLUME_BASE + 4) {
        gVolumes[id - ID_VOLUME_BASE] = value;
        gAudio.setVolumes(gVolumes[0], gVolumes[1], gVolumes[2], gVolumes[3]); return true;
    }
    if (id >= ID_COLOR_BASE && id < ID_COLOR_BASE + 8) {
        const auto colors = noteColors(id - ID_COLOR_BASE);
        if (value != colors[0] && value != colors[1]) return false;
        gLaneColors[id - ID_COLOR_BASE] = value;
        return true;
    }
    if (id >= ID_SEPARATOR_BASE && id < ID_SEPARATOR_BASE + 7) { gLaneSeparators[id - ID_SEPARATOR_BASE] = value != 0; return true; }
    if (id >= ID_AUTO_LANE && id < ID_AUTO_LANE_2P + autoLaneKeys2P) { // takes effect from the next play
        const bool second = id >= ID_AUTO_LANE_2P;
        const int bit = 1 << (id - (second ? ID_AUTO_LANE_2P : ID_AUTO_LANE));
        int& lanes = second ? gAutoLanes2P : gAutoLanes;
        lanes = value ? lanes | bit : lanes & ~bit;
        return true;
    }
    if (id >= ID_ADAPTIVE_FACTOR && id < ID_ADAPTIVE_ANALYZE) {
        const int bit = 1 << (id - ID_ADAPTIVE_FACTOR);
        gAdaptiveSettings.factors = value ? gAdaptiveSettings.factors | bit : gAdaptiveSettings.factors & ~bit;
        return true;
    }
    switch (id) {
    case ID_FPS: gTargetFps = value; gFramePacer.reset(value); break;
    case ID_SPEED: gNoteSpeed = value / 4.0; break;
    case ID_HI_SPEED_FIX: gHiSpeedFix = static_cast<bms::HiSpeedFix>(value); break;
    case ID_LANE_OPTION: case ID_LANE_OPTION_2P: // takes effect from the next play
        (id == ID_LANE_OPTION ? gLaneOption : gLaneOption2P) = bms::laneOptionFromInt(value);
        // A skin's button shows it as RANDOM, which is recorded.
        if (bms::laneOptionFromInt(value) == bms::LaneOption::Adaptive) setStatus(L"ADAPTIVE RANDOM" + uiText(L" (기록되지 않음)"));
        break;
    case ID_DP_OPTION: gDpOption = bms::dpOptionFromInt(value); break;
    case ID_ADAPTIVE_MODE: gAdaptiveSettings.mode = bms::adaptive::modeFromInt(value); break; // these too
    case ID_ADAPTIVE_STRENGTH: gAdaptiveSettings.strength = value; break;
    case ID_GAUGE_AUTO_SHIFT: gGaugeAutoShift = value; break; // takes effect from the next play
    case ID_GAUGE_SHIFT_BOTTOM: gGaugeShiftBottom = value; break;
    case ID_SELECT_FPS: gSelectFrameClock.setFps(value); gSelectMonitorCheck = {}; break;
    case ID_SELECT_POWER_SAVING: gSelectPowerSaving = value != 0; break;
    case ID_DISCORD_PRESENCE: gDiscordPresenceEnabled = value != 0; break;
    case ID_TOP_MENU_BAR:
        gTopMenuBarMode = soluthm::topMenuBarModeFromInt(value);
        gTopMenuBarRevealed = false;
        syncTopMenuBar();
        break;
    case ID_SELECT_POWER_DELAY: gSelectPowerDelay = value; break;
    case ID_SELECT_POWER_FPS: gSelectPowerFps = value; break;
    case ID_BGA_VIDEO_FPS: gBgaVideoFps = value; break;
    case ID_SKIN_JUDGEMENT_MODE:case ID_SKIN_COMBO_MODE:
        value=1;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(auto failure=gSkinApplication.setHudModes(id==ID_SKIN_JUDGEMENT_MODE?value:gSkinJudgementMode,id==ID_SKIN_COMBO_MODE?value:gSkinComboMode)){error=skinWide(failure->message);return false;}
#endif
        (id==ID_SKIN_JUDGEMENT_MODE?gSkinJudgementMode:gSkinComboMode)=value;break;
    case ID_JUDGEMENT_PROFILE: gJudgementProfile = JudgementProfile::Normal; break;
    case ID_GROOVE_GAUGE: gGrooveGaugeMode = static_cast<GrooveGaugeMode>(value); break;
    case ID_INTRO_ENABLE:gIntroEnabled=value;break;
    case ID_CONTROLLER_POLL_RATE: gControllerPollingRate = value; restartControllerPolling(); break;
    case ID_READY_BPM_BEEP: gReadyBpmBeep = value != 0; break;
    case ID_RECORD_SCREENSHOT: gRecordScreenshot = value != 0; break;
    case ID_START_WAIT:gStartWaitEnabled=value;break;
    case ID_AUTO_SCRATCH:gAutoScratch=value!=0;break;
    case ID_AUTO_SCRATCH_2P:gAutoScratch2P=value!=0;break;
    case ID_HIDE_AUTO_LANES:gHideAutoLanes=value!=0;break;
    case ID_BGA_AUTO_ONLY:gBgaAutoOnly=value!=0;gBgaBackplateDirty=true;break;
    case ID_BPM_GUIDE:gBpmGuide=value!=0;break; // takes effect from the next play
    case ID_HIDDEN_NOTE:gShowHiddenNotes=value!=0;break;
    case ID_PROCESSED_NOTE:gMarkProcessedNotes=value!=0;break;
    case ID_PREVIEW_START: gPreviewStartMode=std::clamp(value,0,2);break;
    case ID_TIMING_HINT: gTimingHintCondition=value;gTimingHint=0;break;
    case ID_ACCURACY_LIMIT: gAccuracyLimit=static_cast<AccuracyLimit>(value);clearAccuracyRestart();break;
    case ID_NOTE_HEIGHT: gNoteHeight = ui(kFixedNoteHeight); break;   // fixed (FHD size, scaled), not a setting
    case ID_GEAR_POSITION:
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if((gGearPosition==0&&value==2)||(gGearPosition==2&&value==0)){const int choice=MessageBoxW(gSettingsWindow,skinWide(settingsText("주변 UI 사물의 위치를 좌우 반전해 배치할까요?")).c_str(),skinWide(settingsText("기어 배치 전환")).c_str(),MB_YESNOCANCEL|MB_ICONQUESTION);if(choice==IDCANCEL)return false;gSkinMirrorUi=choice==IDYES;}
        else gSkinMirrorUi=false;
#endif
        gGearPosition = value; gBgaBackplateDirty = true; break;
    case ID_BGA_VIDEO_RESOLUTION: gBgaVideoScalePercent = value; break;
    case ID_BGA_OUTPUT_MODE:
        if (!playToolsAvailable()) { error = L"곡 선택 화면에서 변경하세요."; return false; }
        gBgaOutputMode = bms::normalizeBgaOutputMode(value); gBgaBackplateDirty = true; break;
    case ID_BGA_KEY_COUNT_RETAIN:
        gBgaKeyCountRetain = value != 0;
        if (!gPlaying && !gLoading) gBgaKeyCounter.transition(gBgaKeyCountRetain);
        gBgaBackplateDirty = true; break;
    case ID_BGA_SHARPENING: gBgaSharpening = value; break;
    case ID_BGA_DARKNESS: gBgaBrightness = value; gBgaDarkness = 100 - value; gBgaBackplateDirty = true; break;
    case ID_LANE_TRANSPARENCY: gLaneTransparency = value; gBgaBackplateDirty = true; break;
    case ID_LANE_COVER: gLaneCoverPercent = value; break;
    case ID_LANE_HIDDEN: gLaneHiddenPercent = value; break;
    case ID_JUDGE_POSITION: {
        const int nominal = int(std::lround(gWindowHeight * 2.0 / 3.0));
        gJudgeLineOffset = std::clamp(value, 40 - nominal, std::max(40, gWindowHeight - 112) - nominal); break;
    }
    case ID_COMBO_TEXT_Y: gComboTextYOffset = value; break;
    case ID_JUDGEMENT_TEXT_Y: gJudgementTextYOffset = value; break;
    case ID_BACKGROUND_BLUR: gBackgroundBlur = value; gSongPreview.tick(gVolumes[0], gPreviewVolume, gSoundBufferFrames); break;
    case ID_BACKGROUND_OPACITY: gBackgroundOpacity = value; gSongPreview.tick(gVolumes[0], gPreviewVolume, gSoundBufferFrames); break;
    case ID_PREVIEW_VOLUME: gPreviewVolume = value; gSongPreview.tick(gVolumes[0], gPreviewVolume, gSoundBufferFrames); break;
    case ID_SELECT_BGM_VOLUME: gSelectBgmVolume = std::clamp(value, 0, 100); break;
    case ID_AUDIO_LATENCY: gTimingOffsets.audioMs = bms::clampOffsetMs(value); gAutoJudge.reset(); gLaneJudge.reset(); break; // history depends on A
    case ID_JUDGE_TIMING_OFFSET: gTimingOffsets.judgeMs = bms::clampOffsetMs(value, bms::TimingOffsets::judgeLimitMs); break;
    case ID_AUTO_JUDGE_MODE: gAutoJudgeMode = std::clamp(value, 0, 2); gAutoJudge.reset(); gLaneJudge.reset(); break;
    case ID_LANE_AUTO_JUDGE: gLaneJudgeEnabled = value != 0; break; // from the next play
    case ID_NOTE_DISPLAY_OFFSET: gTimingOffsets.displayMs = bms::clampOffsetMs(value); break;
    case ID_BROWSE_BACKGROUND: gBrowseBackgroundMode = value; updateBrowseMedia(); break;
    case ID_SONG_PREVIEW: gSongPreviewEnabled = value != 0; updateBrowseMedia(); break;
    case ID_EQUALIZER: {
        auto equalizer = AudioEngine::equalizer();
        equalizer.enabled = value != 0;
        AudioEngine::setEqualizer(equalizer);
        break;
    }
    case ID_PITCH: gPitch.on = value != 0; break; // from the next play
    case ID_EFFECTOR: {
        auto effector = AudioEngine::effector();
        effector.enabled = value != 0;
        AudioEngine::setEffector(effector);
        break;
    }
    case ID_CPU_LIMIT: gCpuLimitPercent = value; break;
    case ID_GPU_LIMIT: gGpuLimitPercent = value; gGpuSubmitLimiter.reset(); break;
    case ID_MEMORY_LIMIT:
        if (!gSystemResources.setMemoryLimitPercent(value, error)) { gMemoryLimitError = error; return false; }
        gMemoryLimitPercent = value; gMemoryLimitError.clear(); break;
    case ID_RESOURCE_USAGE: gShowResourceUsage = value != 0; break;
    case ID_CPU_PERFORMANCE: {
        const bool previous = gCpuPerformanceMode; gCpuPerformanceMode = value != 0;
        if (!applyCpuPerformanceMode()) { gCpuPerformanceMode = previous; error = L"CPU 성능 우선 모드를 적용하지 못했습니다."; return false; }
        break;
    }
    case ID_SOUND_BUFFER:
        gSoundBufferFrames = value;
        gAudio.setBufferFrames(value);
        if (!gPlaying && !(gLoading && gLoadResult.playback)) startUiEffects();
        break;
    case ID_AUDIO_OUTPUT_MODE:
    {
        const auto& choices=outputChoices();
        if(value<0||value>=int(choices.size())){error=L"출력 장치를 다시 선택하세요.";return false;}
        const auto& choice=choices[value];
        gAudioOutputMode=choice.mode;
        if(choice.mode==2)gAsioDriver=choice.id;
        else gOutputEndpoint=choice.id;
        AudioEngine::selectEndpoint(gOutputEndpoint);
        applyAudioOutputMode();
    }
        gAudioModeNotice.clear();
        if (gAudioOutputMode == 1 && !AudioEngine::exclusiveFormatAvailable())
            gAudioModeNotice = L"이 출력 장치는 WASAPI 독점 모드를 열 수 없어 공유 모드로 재생합니다. Windows 소리 설정의 '앱이 이 장치를 단독으로 제어' 허용 여부를 확인하세요.";
        if (!gPlaying && !gLoading && !gShowingResult) {
            gSelectionAudio.stopMusic();
            startUiEffects();
            gSongPreview.reset();
            gBrowseAudioKey.clear();
            gBrowseSelectedAt = std::chrono::steady_clock::now();
        }
        break;
    case ID_NOTE_SUBPIXEL: gNoteSubpixel = value != 0; break;
    case ID_NOTE_ANTIALIAS: gNoteAntialias = value != 0; break;
    case ID_LR2_ASPECT:
        if(value!=0&&value!=1)return false;
        gLr2Stretch=value==1;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        for(auto* scene:{gLr2SelectScene.get(),gLr2DecideScene.get(),gLr2PlayScene.get(),gLr2ResultScene.get()})
            if(scene)scene->setStretch(gLr2Stretch);
#endif
        break;
    case ID_LR2_UPSCALE:
        if(value<0||value>=static_cast<int>(lr2UpscaleLabels.size()))return false;
        gLr2UpscaleFilter=soluthm::skin::lr2::upscaleFilterFromSetting(value);
        gCompositionPresenter.retryUpscale();
        InvalidateRect(gWindow,nullptr,FALSE);
        break;
    case ID_LOW_LATENCY:
        gReflexRequested = value != 0;
        if (!gReflexRequested) gCompositionPresenter.lowLatency().request(latency::Mode::Off);
        break;
    case ID_DIRECT_COMPOSITION:
        gDirectCompositionEnabled = value != 0; gCompositionPresenter.setDirectComposition(gDirectCompositionEnabled); gGpuUnavailable = false; break;
    case ID_COMPOSITION:
        gCompositionEnabled = value != 0; gGpuSubmitLimiter.reset(); gGpuUnavailable = false; gCompositionPresenter.reset(); break;
    case ID_RESOLUTION:
        if (value > int(gResolutionOptions.size())) { error = L"현재 사용할 수 없는 해상도입니다."; return false; }
        gResolutionConfigured = value != 0;
        gResolutionWidth = value ? gResolutionOptions[value - 1].width : 0;
        gResolutionHeight = value ? gResolutionOptions[value - 1].height : 0;
        [[fallthrough]];
    case ID_SCREEN_MODE: {
        if (id == ID_SCREEN_MODE) gScreenMode = value;
        applyScreenMode(true);
        const int nominal = int(std::lround(gWindowHeight * 2.0 / 3.0));
        gJudgeLineOffset = std::clamp(gJudgeLineOffset, 40 - nominal, std::max(40, gWindowHeight - 112) - nominal);
        break;
    }
    case ID_GREEN_NUMBER: case ID_NORMALIZE_PLAY: case ID_NORMALIZE_PREVIEW: case ID_NO_MINE: case ID_LEGACY_NOTE: {
        if (!playToolsAvailable()) { error = L"곡 선택 화면에서 변경하세요."; return false; }
        const wchar_t* key = id == ID_GREEN_NUMBER ? L"Green" : id == ID_NORMALIZE_PLAY ? L"Normalize" :
            id == ID_NORMALIZE_PREVIEW ? L"Preview" : id == ID_NO_MINE ? L"NoMine" : L"Legacy";
        if (gSettingsFile.empty() || !WritePrivateProfileStringW(L"PlayTools", key, std::to_wstring(value).c_str(), gSettingsFile.c_str())) {
            error = L"설정 저장 실패";
            return false;
        }
        if (id == ID_GREEN_NUMBER) gGreenTarget = value;
        else if (id == ID_NORMALIZE_PLAY) gNormalizePlay = value != 0;
        else if (id == ID_NORMALIZE_PREVIEW) {
            gNormalizePreview = value != 0;
            gSongPreview.setNormalization(gNormalizePreview ? gSettingsFile.parent_path() : std::filesystem::path{});
            gBrowseAudioKey.clear(); // plays the preview again
        } else reloadPlayRules();
        break;
    }
    default: error = L"지원하지 않는 설정입니다."; return false;
    }
    return true;
}

bms::SettingsController& settingsController() {
    static bms::SettingsController controller(readSettingValue, applySettingValue, saveDisplaySettings);
    return controller;
}

// Presentation adapter. Only this section reads/writes native controls.
HWND settingControl(int id) {
    if (id >= ID_VOLUME_BASE && id < ID_VOLUME_BASE + 4) return gVolumeSliders[id - ID_VOLUME_BASE];
    if (id >= ID_COLOR_BASE && id < ID_COLOR_BASE + 8) return gColorChoices[id - ID_COLOR_BASE];
    if (id >= ID_SEPARATOR_BASE && id < ID_SEPARATOR_BASE + 7) return gSeparatorButtons[id - ID_SEPARATOR_BASE];
    switch (id) {
    case ID_FPS: return gFpsChoice; case ID_SPEED: return gSpeedChoice;
    case ID_JUDGE_POSITION: return gJudgePosition; case ID_LANE_TRANSPARENCY: return gLaneTransparencySlider;
    case ID_BGA_OUTPUT_MODE: case ID_BGA_KEY_COUNT_RETAIN: case ID_BGA_VIDEO_RESOLUTION: case ID_BGA_SHARPENING: case ID_BGA_VIDEO_FPS:
    case ID_SELECT_POWER_SAVING: case ID_SELECT_POWER_DELAY: case ID_SELECT_POWER_FPS:
    case ID_TOP_MENU_BAR: case ID_DISCORD_PRESENCE:
    case ID_NORMALIZE_PLAY: case ID_NORMALIZE_PREVIEW: case ID_NO_MINE: case ID_LEGACY_NOTE:
        return GetDlgItem(gSettingsBody, id);
    case ID_BGA_DARKNESS: return gBgaDarknessChoice; case ID_LANE_COVER: return gLaneCoverSlider;
    case ID_SCREEN_MODE: return gScreenModeChoice; case ID_GEAR_POSITION: return gGearChoice;
    case ID_COMPOSITION: return gCompositionChoice; case ID_DIRECT_COMPOSITION: return gDirectCompositionChoice;
    case ID_LR2_ASPECT: return gLr2AspectChoice;
    case ID_LR2_UPSCALE: return gLr2UpscaleChoice;
    case ID_JUDGEMENT_PROFILE: return gJudgementChoice; case ID_NOTE_HEIGHT: return gNoteHeightChoice;
    case ID_GROOVE_GAUGE: return gGrooveGaugeChoice; case ID_SOUND_BUFFER: return gSoundBufferChoice;
    case ID_AUDIO_OUTPUT_MODE: return gAudioOutputModeChoice;
    case ID_TIMING_HINT: return gTimingHintChoice;
    case ID_ACCURACY_LIMIT: return gAccuracyLimitChoice;
    case ID_SKIN_JUDGEMENT_MODE:return gSkinJudgementChoice;
    case ID_SKIN_COMBO_MODE:return gSkinComboChoice;
    case ID_BROWSE_BACKGROUND: return gBrowseBackgroundChoice; case ID_BACKGROUND_BLUR: return gBackgroundBlurSlider;
    case ID_BACKGROUND_OPACITY: return gBackgroundOpacitySlider; case ID_SONG_PREVIEW: return gSongPreviewChoice;
    case ID_PREVIEW_VOLUME: return gPreviewVolumeSlider; case ID_CPU_LIMIT: return gCpuLimitSlider;
    case ID_MEMORY_LIMIT: return gMemoryLimitSlider; case ID_GPU_LIMIT: return gGpuLimitSlider;
    case ID_RESOURCE_USAGE: return gResourceUsageChoice; case ID_COMBO_TEXT_Y: return gComboTextYSlider;
    case ID_JUDGEMENT_TEXT_Y: return gJudgementTextYSlider; case ID_CPU_PERFORMANCE: return gCpuPerformanceChoice;
    case ID_NOTE_SUBPIXEL: return gSubpixelChoice; case ID_NOTE_ANTIALIAS: return gAntialiasChoice;
    case ID_LOW_LATENCY: return gLowLatencyChoice; case ID_RESOLUTION: return gResolutionChoice;
    case ID_EQUALIZER: return gEqualizerChoice;
    case ID_EFFECTOR: return gEffectorChoice;
    case ID_PITCH: return gPitchChoice;
    default: return nullptr;
    }
}
void syncPlayToolSettings();
void refreshSettingControls(int id) {
    if (gRmlSettingsPageActive) return;
    if (!gSettingsWindow || !IsWindow(gSettingsWindow)) return;
    if (id == ID_GREEN_NUMBER) { syncPlayToolSettings(); return; } // a typed field
    const int value = readSettingValue(id); HWND control = settingControl(id);
    if (id == ID_COMPOSITION) {
        if (gGpuLimitSlider) EnableWindow(gGpuLimitSlider, gCompositionEnabled);
        if (gLowLatencyChoice) EnableWindow(gLowLatencyChoice, gCompositionEnabled && latency::cachedReflexCapability().supported &&
            gCompositionPresenter.lowLatency().status(latency::Mode::Reflex) != latency::Status::SessionDisabled);
        if (gDirectCompositionChoice) ShowWindow(gDirectCompositionChoice, gCompositionEnabled && gSettingsCategory == 1 ? SW_SHOW : SW_HIDE);
    }
    if (id == ID_RESOLUTION || id == ID_SCREEN_MODE) {
        const int nominal = int(std::lround(gWindowHeight * 2.0 / 3.0));
        if (gJudgePosition) {
            SendMessageW(gJudgePosition, TBM_SETRANGEMIN, TRUE, 40 - nominal);
            SendMessageW(gJudgePosition, TBM_SETRANGEMAX, TRUE, std::max(40, gWindowHeight - 112) - nominal);
            SendMessageW(gJudgePosition, TBM_SETPOS, TRUE, gJudgeLineOffset);
        }
        if (gScreenModeChoice) SendMessageW(gScreenModeChoice, CB_SETCURSEL, 2 - gScreenMode, 0);
        updateJudgePositionLabel();
    }
    HWND display = nullptr;
    if (id >= ID_VOLUME_BASE && id < ID_VOLUME_BASE + 4) display = gVolumeValues[id - ID_VOLUME_BASE];
    switch (id) {
    case ID_CPU_LIMIT: display = gCpuLimitValue; break; case ID_GPU_LIMIT: display = gGpuLimitValue; break;
    case ID_BACKGROUND_BLUR: display = gBackgroundBlurValue; break; case ID_BACKGROUND_OPACITY: display = gBackgroundOpacityValue; break;
    case ID_PREVIEW_VOLUME: display = gPreviewVolumeValue; break;
    case ID_LANE_TRANSPARENCY: display = gLaneTransparencyValue; break;
    case ID_MEMORY_LIMIT:
        setText(gMemoryLimitValue, std::to_wstring(value) + L"% (" + number(double(gSystemResources.totalPhysicalMemoryBytes()) * value / (100.0 * 1024 * 1024 * 1024), 1) + L" GB)"); break;
    case ID_LANE_COVER: setText(gLaneCoverValue, value ? std::to_wstring(value) + L"%" : uiText(L"없음")); break;
    case ID_JUDGE_POSITION: updateJudgePositionLabel(); break;
    case ID_COMBO_TEXT_Y: setText(gComboTextYValue, hudTextYOffsetLabel(value)); break;
    case ID_JUDGEMENT_TEXT_Y: setText(gJudgementTextYValue, hudTextYOffsetLabel(value)); break;
    }
    if (display) setText(display, std::to_wstring(value) + L"%");
    if (!control) return;
    wchar_t type[64]{}; GetClassNameW(control, type, 64);
    if (_wcsicmp(type, TRACKBAR_CLASSW) == 0) SendMessageW(control, TBM_SETPOS, TRUE, value);
    else if (_wcsicmp(type, L"Button") == 0) SendMessageW(control, BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
    else {
        int option = value;
        if (id >= ID_COLOR_BASE && id < ID_COLOR_BASE + 8) option = value == noteColors(id - ID_COLOR_BASE)[1] ? 1 : 0;
        if (id == ID_FPS) option = frameRateIndex(value);
        if (id == ID_SPEED) option = value - 2;
        if(id==ID_SKIN_JUDGEMENT_MODE||id==ID_SKIN_COMBO_MODE)option=value+1;
        if (id == ID_BGA_DARKNESS) option = value / 10;
        if (id == ID_NOTE_HEIGHT) option = 0;
        if (id == ID_SCREEN_MODE) option = 2 - value;
        if (id == ID_SOUND_BUFFER) option = int(std::find(SOUND_BUFFER_OPTIONS.begin(), SOUND_BUFFER_OPTIONS.end(), value) - SOUND_BUFFER_OPTIONS.begin());
        if (id == ID_BGA_VIDEO_FPS || id == ID_SELECT_POWER_DELAY || id == ID_SELECT_POWER_FPS || id == ID_TOP_MENU_BAR) {
            const auto count = SendMessageW(control, CB_GETCOUNT, 0, 0);
            for (int i = 0; i < count; ++i)
                if (SendMessageW(control, CB_GETITEMDATA, i, 0) == value) { option = i; break; }
        }
        if (id == ID_BGA_VIDEO_RESOLUTION) {
            const auto found = std::find_if(bms::bgaVideoScaleOptions.begin(), bms::bgaVideoScaleOptions.end(),
                                            [value](const auto& entry) { return entry.first == value; });
            option = static_cast<int>(found - bms::bgaVideoScaleOptions.begin());
        }
        SendMessageW(control, CB_SETCURSEL, option, 0);
        HWND summary = id == ID_FPS ? gSummaryFps : id == ID_SPEED ? gSummarySpeed : id == ID_BGA_DARKNESS ? gSummaryBga :
            id == ID_JUDGEMENT_PROFILE ? gSummaryJudgement : id == ID_SCREEN_MODE ? gSummaryScreenMode : id == ID_GROOVE_GAUGE ? gSummaryGauge : id == ID_ACCURACY_LIMIT ? gSummaryAccuracyLimit : nullptr;
        if (summary) SendMessageW(summary, CB_SETCURSEL, option, 0);
    }
}
bool applyNativeSetting(int id, int value) {
    const auto result = settingsController().set(id, value);
    refreshSettingControls(bms::SettingsController::canonicalId(id));
    if (!result.applied) setBindingStatus(result.error);
    if (gWindow) InvalidateRect(gWindow, nullptr, FALSE);
    return result.applied;
}
bool postSetting(int id, int value) {
    if (!IsWindow(gWindow)) return false;
    if (!settingsController().enqueue(id, value)) return false;
    if (PostMessageW(gWindow, WM_APPLY_SETTINGS, 0, 0)) return true;
    settingsController().clearPending(); return false;
}
