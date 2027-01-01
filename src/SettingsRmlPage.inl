std::string settingsUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(length, '\0'); WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), out.data(), length, nullptr, nullptr);
    return out;
}
#include "CustomRandomSettings.inl"
void syncLibrarySettings() {
    if(!gRmlSettingsPage.window())return;
    std::vector<std::pair<std::string,std::string>> options;
    for(size_t i=0;i<gLibrarySources.roots.size();++i){std::error_code ec;const auto& root=gLibrarySources.roots[i];
        auto label = settingsUtf8(root.filename().wstring()+L" · "+root.wstring());
        if (!std::filesystem::is_directory(root,ec)) label += " " + settingsText("[연결 끊김]");
        options.emplace_back(std::to_string(i),std::move(label));}
    if(options.empty())options.emplace_back("none",settingsText("(없음)"));
    if(gLibrarySourceSelection>=gLibrarySources.roots.size())gLibrarySourceSelection=0;
    gRmlSettingsPage.setOptions("library-sources",options);
    gRmlSettingsPage.setValue("library-sources",gLibrarySources.roots.empty()?"none":std::to_string(gLibrarySourceSelection));
    gRmlSettingsPage.setOptions("library-navigation",{{"0",settingsText("스마트 탐색")},{"1",settingsText("원본 폴더 탐색")}});
    gRmlSettingsPage.setValue("library-navigation",gLibrarySources.originalFolders?"1":"0");
    const bool allowed=!gPlaying&&!gShowingResult&&!gLoading;
    for(auto id:{"library-add","library-refresh","library-rescan","library-navigation"})gRmlSettingsPage.setEnabled(id,allowed);
    gRmlSettingsPage.setEnabled("library-remove",allowed&&gLibrarySourceSelection<gLibrarySources.roots.size());
    gRmlSettingsPage.setEnabled("library-edit",allowed&&gLibrarySourceSelection<gLibrarySources.roots.size());
    gRmlSettingsPage.setEnabled("library-rescan",allowed&&!gLibrarySources.roots.empty());
    gRmlSettingsPage.setText("library-status",settingsStatusText(settingsUtf8(gLibraryIndexStatus)));
}
#include "SettingsRmlBindings.inl"
// By category number; Custom Random is a section of the gameplay page here.
constexpr std::array<const char*,settingsCategoryCount> rmlPageNames{
    "gameplay","display","sound","library","summary","skin","keys","ir","","general","graphics","advanced"};
constexpr std::string_view rmlHelpTogglePrefix = "help-toggle-";
std::string rmlOpenHelp;

void setRmlSettingsHelp(const std::string& option) {
    const bool open = !option.empty() && option != rmlOpenHelp;
    if (!rmlOpenHelp.empty()) {
        gRmlSettingsPage.setVisible("help-text-" + rmlOpenHelp, false);
        gRmlSettingsPage.setClass("help-toggle-" + rmlOpenHelp, "expanded", false);
        rmlOpenHelp.clear();
    }
    if (open && gRmlSettingsPage.setVisible("help-text-" + option, true)) {
        gRmlSettingsPage.setClass("help-toggle-" + option, "expanded", true);
        rmlOpenHelp = option;
    }
}

std::vector<std::pair<std::string,std::string>> rmlSettingsOptions(int command) {
    const int id = bms::SettingsController::canonicalId(command);
    std::vector<std::pair<std::string,std::string>> options;
    auto add = [&](int value, const std::wstring& label) { options.emplace_back(std::to_string(value), settingsText(settingsUtf8(label))); };
    if (id == ID_FPS) {
        for (size_t i=0;i<frameRateValues.size();++i) add(frameRateValues[i],frameRateLabels[i]);
        if(gTargetFps>0&&std::find(frameRateValues.begin(),frameRateValues.end(),gTargetFps)==frameRateValues.end())
            options.emplace_back(std::to_string(gTargetFps),settingsText("사용자 설정")+": "+std::to_string(gTargetFps)+" FPS");
    }
    else if(id==ID_SKIN_JUDGEMENT_MODE||id==ID_SKIN_COMBO_MODE){add(-1,L"스킨 설정");add(0,L"폰트");add(1,L"이미지");}
    else if (id == ID_SPEED) for(int i=2;i<=40;++i) add(i,number(i/4.0,2)+L"x");
    // Display order differs from the stored value: off, then BPM bases from lowest to highest, then constant.
    else if (id == ID_HI_SPEED_FIX) { add(0,L"끔");add(1,L"시작 BPM");add(4,L"최소 BPM");add(3,L"주 BPM");add(2,L"최대 BPM");add(5,L"일정 (BPM 변화 무시)"); }
    else if (id == ID_SELECT_FPS) { add(60,L"60 FPS"); add(120,L"120 FPS"); add(SelectFrameClock::monitorFps,L"모니터 주사율"); }
    else if (id == ID_BGA_VIDEO_RESOLUTION) { for (const auto& [value, label] : bms::bgaVideoScaleOptions) add(value, label); }
    else if (id == ID_BGA_OUTPUT_MODE) { add(0,L"기본값(BGA)"); add(1,L"범용 BGA"); add(2,L"키 뷰어"); add(3,L"웹캠"); }
    else if (id == ID_BGA_SHARPENING) { for (int i = 0; i <= bms::bgaSharpeningMax; ++i) add(i, bms::bgaSharpeningLabels[i]); }
    else if (id == ID_BGA_VIDEO_FPS) { for (int fps : bms::bgaVideoFpsOptions) add(fps, fps ? std::to_wstring(fps)+L" FPS" : L"원본"); }
    else if (id == ID_CONTROLLER_POLL_RATE) for (int hz : bms::controller::pollingRates) add(hz, std::to_wstring(hz) + L" Hz");
    else if (id == ID_TOP_MENU_BAR) { add(0,L"자동 숨김"); add(1,L"고정"); add(2,L"숨기기"); }
    else if (id == ID_SELECT_POWER_SAVING) { add(0,L"끔"); add(1,L"켬"); }
    else if (id == ID_SELECT_POWER_DELAY) {
        for (int seconds : SelectFrameClock::powerSavingDelays)
            options.emplace_back(std::to_string(seconds), std::to_string(seconds) + settingsText("초"));
    }
    else if (id == ID_SELECT_POWER_FPS) { for (int fps : SelectFrameClock::powerSavingRates) add(fps,std::to_wstring(fps)+L" FPS"); }
    else if (id == ID_BGA_DARKNESS) for(int i=0;i<=100;i+=10) add(i,std::to_wstring(i)+L"%");
    else if (id == ID_NOTE_HEIGHT) add(36,L"36 px");
    else if (id == ID_JUDGEMENT_PROFILE) { int i=0; for(auto s:{L"BASIC",L"EASY",L"NORMAL",L"HARD"}) add(i++,s); }
    else if (id == ID_GROOVE_GAUGE) { // value = GrooveGaugeMode; listed from the easiest gauge to the hardest
        for(const auto mode:{GrooveGaugeMode::AssistEasy,GrooveGaugeMode::Easy,GrooveGaugeMode::Normal,GrooveGaugeMode::Hard,GrooveGaugeMode::ExHard,GrooveGaugeMode::Hazard,GrooveGaugeMode::Death,GrooveGaugeMode::PAttack,GrooveGaugeMode::GAttack})
            add(static_cast<int>(mode),grooveGaugeModeName(mode));
    }
    else if (id == ID_GAUGE_AUTO_SHIFT) { for (int i=0; i<gaugeAutoShiftCount; ++i) add(i, gaugeAutoShiftName(i)); }
    else if (id == ID_GAUGE_SHIFT_BOTTOM) { for (int i=0; i<gaugeShiftBottomCount; ++i) add(i, grooveGaugeModeName(grooveModeFor(static_cast<soluthm::independent_gauge::Kind>(i)))); }
    else if (id == ID_DP_OPTION) { for (int i=0; i<bms::dpOptionCount; ++i) add(i, bms::dpOptionName(bms::dpOptionFromInt(i))); }
    else if (id == ID_ADAPTIVE_MODE) { add(0,L"PERFORMANCE"); add(1,L"BALANCED"); add(2,L"TRAINING"); }
    else if (id == ID_LANE_OPTION || id == ID_LANE_OPTION_2P) { for (int i=0; i<bms::laneOptionCount; ++i) add(i, bms::laneOptionName(bms::laneOptionFromInt(i))); }
    else if(id==ID_INTRO_ENABLE||id==ID_START_WAIT||id==ID_READY_BPM_BEEP||id==ID_RECORD_SCREENSHOT||id==ID_AUTO_SCRATCH||id==ID_AUTO_SCRATCH_2P||id==ID_BGA_AUTO_ONLY||id==ID_BPM_GUIDE||id==ID_HIDDEN_NOTE||id==ID_PROCESSED_NOTE||id==ID_LANE_AUTO_JUDGE){add(0,L"Off");add(1,L"On");}
    else if(id==ID_PREVIEW_START){add(0,L"즉시 자동 시작");add(1,L"프리뷰 자동 시작");add(2,L"수동 시작");}
    else if(id==ID_TIMING_HINT){add(3,L"없음");add(0,L"PGREAT 미만");add(1,L"GREAT 미만");add(2,L"GOOD 미만");}
    else if (id == ID_ACCURACY_LIMIT) { for(int i=0;i<int(accuracyLimitLabels.size());++i)add(i,accuracyLimitLabels[i]); }
    else if (id == ID_BROWSE_BACKGROUND) { int i=0; for(auto s:{L"단색",L"BGA",L"타이틀 이미지",L"사용자 이미지"}) add(i++,s); }
    else if (id == ID_SCREEN_MODE) { add(0,L"창화면");add(1,L"보더리스 창화면");add(2,L"전체화면"); }
    else if (id == ID_LR2_ASPECT) { add(0,L"비율 유지 (레터박스)");add(1,L"화면 채우기 (스트레치)"); }
    else if (id == ID_LR2_UPSCALE) { for(int i=0;i<int(lr2UpscaleLabels.size());++i)add(i,lr2UpscaleLabels[i]); }
    else if (id == ID_RESOLUTION) {
        add(0,L"자동 (창 / 모니터 기본 크기)");
        for(size_t i=0;i<gResolutionOptions.size();++i) add(int(i+1),std::to_wstring(gResolutionOptions[i].width)+L" × "+std::to_wstring(gResolutionOptions[i].height));
    }
    else if (id == ID_GEAR_POSITION) { add(0,L"왼쪽");add(1,L"가운데");add(2,L"오른쪽"); }
    else if (id == ID_SOUND_BUFFER) for(int frames:SOUND_BUFFER_OPTIONS) add(frames,frames?std::to_wstring(frames)+L" frames":L"자동 (장치 권장값)");
    else if (id == ID_AUDIO_OUTPUT_MODE) { int value=0; for(const auto& choice:outputChoices())options.emplace_back(std::to_string(value++),settingsStatusText(settingsUtf8(choice.label))); }
    else if (id == ID_LOW_LATENCY) { add(0,L"끔");add(1,L"NVIDIA Reflex"); }
    else if (id>=ID_COLOR_BASE && id<ID_COLOR_BASE+8) for(int color : noteColors(id-ID_COLOR_BASE)) add(color,gPalette[color].name);
    return options;
}
void refreshAllNativeSettings() {
    if (gRmlSettingsPageActive) return;
    for (const auto& [id, value] : settingsController().snapshot()) { (void)value; refreshSettingControls(id); }
}
// What ADAPTIVE RANDOM knows of the player and what it will do with it, for the key modes with worked out plays.
void syncAdaptiveSettings() {
    if (!gRmlSettingsPage.window()) return;
    using namespace bms::adaptive;
    constexpr std::array<const char*, factorCount> names{"연타", "트릴", "계단", "동시치기", "한 손 집중", "레인별 편차", "스크래치 복합"};
    const auto list = [&](auto&& chosen) {
        std::string out;
        for (std::size_t i = 0; i < names.size(); ++i) if (chosen(i)) out += (out.empty() ? "" : ", ") + settingsText(names[i]);
        return out.empty() ? settingsText("없음") : out;
    };
    std::string text;
    const auto profiles = adaptiveProfiles();
    for (std::size_t mode = 0; profiles && mode < profiles->modes.size(); ++mode) {
        const auto& profile = profiles->modes[mode];
        if (!profile.charts) continue;
        const auto weights = weightsOf(gAdaptiveSettings, profile);
        text += settingsUtf8(bms::BmsParser::modeLabel(static_cast<bms::ChartMode>(mode))) + " · " + settingsText("분석한 채보") + " " + std::to_string(profile.charts) + " · ";
        if (!profile.known()) text += settingsText("채보 5개부터 약점을 판단합니다") + "\n";
        else text += settingsText("약점:") + " " + list([&](std::size_t i) { return profile.weakness[i] > 0; }) + " · " +
            settingsText("적용:") + " " + list([&](std::size_t i) { return gAdaptiveSettings.strength > 0 && weights[i] != 0; }) + "\n";
    }
    if (text.empty()) text = settingsText("분석한 플레이가 없어 중립 기준으로 배치합니다.");
    else if (text.ends_with('\n')) text.pop_back();
    gRmlSettingsPage.setText("adaptive-profile", text);
    gRmlSettingsPage.setEnabled("adaptive-analyze", playToolsAvailable());
}
void syncRmlSettingsState(const std::wstring& status = L"") {
    if (!gRmlSettingsPage.window()) return;
    gRmlSettingsPage.setClass("settings-shell","light",gLightUi);
    gRmlSettingsPage.setClass("theme-dark","on",!gLightUi);
    gRmlSettingsPage.setClass("theme-light","on",gLightUi);
    syncLibrarySettings();
    const int nominal=int(std::lround(gWindowHeight*2.0/3.0));
    gRmlSettingsPage.setRange("judge-position",40-nominal,std::max(40,gWindowHeight-112)-nominal);
    const auto snapshot = settingsController().snapshot();
    for(const auto& binding:rmlSettingBindings()) {
        const int value=snapshot.at(bms::SettingsController::canonicalId(binding.command));
        if(binding.kind==RmlSettingBinding::Text) continue; // typed; syncPlayToolSettings
        if(binding.kind==RmlSettingBinding::Check) gRmlSettingsPage.setChecked(binding.element,value!=0);
        else gRmlSettingsPage.setValue(binding.element,std::to_string(value));
        if(binding.kind==RmlSettingBinding::Select)
            for(const char* segment:{"screen-mode","summary-screen","game-gauge","summary-gauge","intro-enabled","start-wait","ready-bpm-beep","record-screenshot","bga-auto-only","bpm-guide","hidden-note","processed-note","low-latency","gear-position","auto-judge-mode","lane-auto-judge"})
                if(std::string(segment)==binding.element)
                    for(int option=0;option<grooveGaugeModeCount;++option)gRmlSettingsPage.setClass(std::string(segment)+":"+std::to_string(option),"on",option==value);
        if(binding.kind==RmlSettingBinding::Range) {
            const bool pixels=binding.command==ID_JUDGE_POSITION || binding.command==ID_COMBO_TEXT_Y || binding.command==ID_JUDGEMENT_TEXT_Y;
            const bool millis=binding.command==ID_AUDIO_LATENCY || binding.command==ID_NOTE_DISPLAY_OFFSET || binding.command==ID_JUDGE_TIMING_OFFSET;
            gRmlSettingsPage.setText(std::string(binding.element)+"-value",std::to_string(value)+(millis?" ms":pixels?" px":binding.command==ID_FPS?" FPS":"%"));
        }
    }
    // The learned lane offsets are shown, never edited.
    const auto laneOffsets=laneJudgeSummary();
    gRmlSettingsPage.setText("lane-judge-values",laneOffsets.empty()?settingsText("아직 학습된 레인별 보정값이 없습니다."):settingsUtf8(laneOffsets));
    auto mediaName=gUniversalBgaFile.empty()?settingsText("선택된 파일 없음"):settingsUtf8(gUniversalBgaFile.wstring());
    if(!gUniversalBgaFile.empty()&&!gUniversalBgaAvailable)mediaName+=" "+settingsText("[찾을 수 없음]");
    gRmlSettingsPage.setText("bga-media-name",mediaName);
    gRmlSettingsPage.setVisible("webcam-play-notice",gBgaOutputMode==bms::BgaOutputMode::Webcam);
    syncAdaptiveSettings();
    for(auto id:{"bga-output-mode","bga-media-pick","bga-media-clear"})gRmlSettingsPage.setEnabled(id,playToolsAvailable());
    gRmlSettingsPage.setVisible("lane-judge-values",gLaneJudgeEnabled||!laneOffsets.empty());
    gRmlSettingsPage.setEnabled("lane-judge-reset",!laneOffsets.empty()&&!gPlaying&&!gLoading&&!gShowingResult);
    gRmlSettingsPage.setEnabled("gpu-limit",snapshot.at(ID_COMPOSITION)!=0);
    gRmlSettingsPage.setEnabled("direct-composition",gCompositionEnabled);
    const bool reflexAvailable=latency::cachedReflexCapability().supported && gCompositionEnabled &&
        gCompositionPresenter.lowLatency().status(latency::Mode::Reflex)!=latency::Status::SessionDisabled;
    gRmlSettingsPage.setEnabled("low-latency",reflexAvailable || gReflexRequested);
    for(int option=0;option<2;++option)gRmlSettingsPage.setClass("low-latency:"+std::to_string(option),"disabled",!(reflexAvailable || gReflexRequested));
    gRmlSettingsPage.setOptions("key-mode",{{"0",settingsText("5키")},{"1",settingsText("7키")},{"2",settingsText("9키")},{"3",settingsText("10키")},{"4",settingsText("14키")},{"5",settingsText("24키")},{"6",settingsText("4키")},{"7",settingsText("6키")},{"8",settingsText("8키")}});
    gRmlSettingsPage.setValue("key-mode",std::to_string(gBindingMode));
    std::wstring summary;for(int i=0;i<bms::KeyProfiles::counts[gBindingMode];++i){summary+=keyName(gKeyProfiles.keys[gBindingMode][static_cast<size_t>(bms::keyProfileCaptureSlot(gBindingMode,i))])+((gBindingMode==3&&i==5)||(gBindingMode==4&&i==7)?L"  |  ":L"  ");}
    gRmlSettingsPage.setText("key-summary",settingsUtf8(summary));
    gRmlSettingsPage.setEnabled("bind-keys",!gCapturingBindings);
    gRmlSettingsPage.setEnabled("cancel-keys",gCapturingBindings);
    gRmlSettingsPage.setText("game-preview",settingsText(gSettingsPreviewShowing?"플레이 화면 미리보기 끄기":"플레이 화면 미리보기 켜기"));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    auto skinState = settingsStatusText(settingsUtf8(gSkinStatus));
    if (const auto* manifest = gSkinApplication.manifest()) {
        skinState += "\n" + settingsText("지원 화면:");
        for (const auto kind : manifest->supportedScreens) {
            if (kind == soluthm::skin::ScreenKind::Select) skinState += "  " + settingsText("곡 선택");
            else if (kind == soluthm::skin::ScreenKind::Play) skinState += "  " + settingsText("플레이");
            else skinState += "  " + settingsText("리절트");
        }
    }
    if (gSkinApplication.error()) skinState += "\n" + settingsText("최근 스킨 오류:") + " " + gSkinApplication.error()->message;
    gRmlSettingsPage.setText("skin-state",skinState);
    gRmlSettingsPage.setText("skin-path",settingsUtf8(gSkinSource.wstring()));
#else
    gRmlSettingsPage.setText("skin-state",settingsText("이 빌드에서는 외부 스킨을 지원하지 않습니다."));
#endif
    syncLr2SkinSettings();
    syncTableSettings();
    syncPlayerSettings();
    syncPlayToolSettings();
    syncLauncherParitySettings();
    const auto folderText=[](const std::filesystem::path& folder,const char* fallback){
        if(folder.empty())return settingsText(fallback);
        std::error_code ec;
        auto label = settingsUtf8(folder.wstring());
        if (!std::filesystem::is_directory(folder,ec)) label += " " + settingsText("[찾을 수 없음]");
        return label;
    };
    gRmlSettingsPage.setText("system-sound-folder",folderText(gSystemSoundFolders.sound,"기본 효과음"));
    gRmlSettingsPage.setText("system-bgm-folder",folderText(gSystemSoundFolders.bgm,"기본 선곡 음악"));
    for(auto id:{"system-sound-pick","system-sound-clear","system-bgm-pick","system-bgm-clear"})gRmlSettingsPage.setEnabled(id,!gPlaying&&!gLoading);
    gRmlSettingsPage.setText("settings-status", settingsStatusText(settingsUtf8(status)));
    gRmlSettingsPage.setVisible("settings-status", !status.empty());
}
void hideRmlSettingsPage() {
    if (gRmlSettingsPage.window()) ShowWindow(gRmlSettingsPage.window(), SW_HIDE);
    gRmlSettingsPageActive = false;
}
bool showRmlSettingsPage() {
    if (!gRmlSettingsPageEnabled || gRmlSettingsPageFailed || gNativeSettingsFallback || !gSettingsWindow) return false;
    try {
        if (!gRmlSettingsPage.window()) {
            loadSettingsLanguage();
            const auto root = gRmlSettingsAssetRoot.empty() ? executableFolder() / L"Assets/UI" : gRmlSettingsAssetRoot;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(root / L"settings.rcss", ec)) throw std::runtime_error("Missing settings.rcss");
            const auto changed = [](const std::string& rawId, const std::string& rawValue) {
                if(rawId=="theme-dark"||rawId=="theme-light"){
                    PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,ID_WINDOW_THEME,rawId=="theme-light");
                    return;
                }
                if(rawId=="settings-search"){PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,ID_SETTINGS_SEARCH,0);return;}
                if (rawId == "settings-language") {
                    if (rawValue.size() == 1 && rawValue[0] >= '0' && rawValue[0] <= '3')
                        PostMessageW(gSettingsWindow, WM_RML_SETTINGS_ACTION, rmlSettingsLanguageAction, rawValue[0] - '0');
                    return;
                }
                if (rawId.starts_with(rmlHelpTogglePrefix)) {
                    setRmlSettingsHelp(rawId.substr(rmlHelpTogglePrefix.size()));
                    return;
                }
                if (rawId == "random-apply") {
                    const auto message = applyCustomRandomSettings([](int field) {
                        return playerWide(gRmlSettingsPage.value(customRandomFields[field]));
                    });
                    gRmlSettingsPage.setText("random-status", settingsText(message));
                    return;
                }
                std::string id=rawId, value=rawValue;
                // Segment buttons are named "<select-id>:<value>" and drive the hidden select's binding.
                if(const auto colon=id.find(':');colon!=std::string::npos){value=id.substr(colon+1);id.resize(colon);}
                // Speed stepper buttons nudge the canonical speed setting by one step.
                for(const char* name:{"game-speed","summary-speed"}) {
                    const bool dec=id==std::string(name)+"-dec",inc=id==std::string(name)+"-inc";
                    if(dec||inc){
                        if(gCapturingBindings)cancelKeyBindingCapture();
                        if(!postSetting(ID_SPEED,settingsController().snapshot().at(ID_SPEED)+(inc?1:-1)))syncRmlSettingsState();
                        return;
                    }
                }
                if(handleLr2SkinSetting(id,value))return;
                if(handleTableSetting(id,value))return;
                if(handlePlayerSetting(id,value))return;
                if(handlePlayToolSetting(id,value))return;
                if(handleLauncherParitySetting(id,value))return;
                if(id=="key-mode"){if(gCapturingBindings)cancelKeyBindingCapture();try{gBindingMode=std::clamp(std::stoi(value),0,bms::KeyProfiles::profileCount-1);}catch(...){}syncRmlSettingsState();return;}
                if(id.starts_with("library-")) {
                    if(id=="library-sources"){try{gLibrarySourceSelection=std::stoull(value);}catch(...){}PostMessageW(gWindow,WM_LIBRARY_ACTION,7,0);return;}
                    if(gPlaying||gShowingResult||gLoading)return;
                    if(id=="library-navigation"&&(value=="0"||value=="1")){gLibrarySources.originalFolders=value=="1";PostMessageW(gWindow,WM_LIBRARY_ACTION,5,0);return;}
                    for(const auto& [name,action]:{std::pair{"library-add",1},{"library-remove",2},{"library-rescan",3},{"library-refresh",4}})
                        if(id==name){PostMessageW(gWindow,WM_LIBRARY_ACTION,action,0);return;}
                }
                if((id=="graphics-fps"||id=="summary-fps")&&value=="-2")return;
                for(const auto& binding:rmlSettingBindings()) if(id==binding.element) {
                    if(gCapturingBindings) cancelKeyBindingCapture();
                    try {
                        size_t used{}; const double parsed=std::stod(value,&used);
                        if(used!=value.size() || !std::isfinite(parsed) || parsed < INT_MIN || parsed > INT_MAX || parsed!=std::round(parsed) ||
                            !postSetting(binding.command,static_cast<int>(parsed))) syncRmlSettingsState(L"지원하지 않는 설정 값입니다.");
                    } catch(const std::exception&) { syncRmlSettingsState(L"지원하지 않는 설정 값입니다."); }
                    return;
                }
                if(id=="graphics-fps"&&value=="-2"){return;}
                if(id=="bga-media-pick"||id=="bga-media-clear") { PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,id=="bga-media-pick"?ID_BGA_MEDIA_PICK:ID_BGA_MEDIA_CLEAR,0); return; }
                for(const auto& [name,action]:{std::pair{"system-sound-pick",RML_ACTION_PICK_SOUND_FOLDER},{"system-sound-clear",RML_ACTION_CLEAR_SOUND_FOLDER},
                        {"system-bgm-pick",RML_ACTION_PICK_BGM_FOLDER},{"system-bgm-clear",RML_ACTION_CLEAR_BGM_FOLDER}})
                    if(id==name){PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,action,0);return;}
                if (id == "controller-settings") { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_ACTION, ID_CONTROLLER_SETTINGS, 0); return; }
                for(const auto& [name,action]:{std::pair{"bind-keys",ID_BIND},{"cancel-keys",IDCANCEL},{"reset-keys",ID_RESET_KEYS},{"lane-judge-reset",ID_LANE_JUDGE_RESET},{"adaptive-analyze",ID_ADAPTIVE_ANALYZE},{"game-preview",1},{"settings-help",ID_HELP},{"show-welcome",ID_SHOW_WELCOME}})
                    if(id==name) { PostMessageW(gSettingsWindow,WM_RML_SETTINGS_ACTION,action,0);return; }
                if (id == "native-fallback") { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_FALLBACK, 1, 0); return; }
                for(size_t i=0;i<rmlPageNames.size();++i)
                    if(id==std::string("native-")+rmlPageNames[i]) { PostMessageW(gSettingsWindow,WM_RML_SETTINGS_NAVIGATE,i,1); return; }
                for (size_t i = 0; i < rmlPageNames.size(); ++i)
                    if (*rmlPageNames[i] && id == std::string("nav-") + rmlPageNames[i]) { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_NAVIGATE, i, 0); return; }
            };
            const auto failed = [] { if (gSettingsWindow) PostMessageW(gSettingsWindow, WM_RML_SETTINGS_FALLBACK, 0, 0); };
            if (!gRmlSettingsPage.openEmbedded(gSettingsWindow, root / L"settings.rml", changed, failed, false))
                throw std::runtime_error(settingsUtf8(gRmlSettingsPage.error()));
            gRmlSettingsPage.translateDocument(settingsText);
            constexpr const wchar_t* titles[]{L"Settings", L"Settings", L"設定", L"설정"};
            SetWindowTextW(gSettingsWindow, titles[static_cast<unsigned>(effectiveSettingsLanguage())]);
            gRmlSettingsPage.setOptions("settings-language",
                {{"0",settingsText("시스템 기본값")},{"1","English"},{"2","日本語"},{"3","한국어"}});
            if (!gRmlSettingsPage.setValue("settings-language", std::to_string(static_cast<unsigned>(settingsLanguageChoice))))
                throw std::runtime_error("Missing settings language control");
            if (!gRmlSettingsPage.setChecked("resource-usage", gShowResourceUsage) ||
                !gRmlSettingsPage.setText("settings-status", ""))
                throw std::runtime_error("Settings document is missing required controls");
            for(const auto& binding:rmlSettingBindings()) {
                if(binding.kind==RmlSettingBinding::Select) gRmlSettingsPage.setOptions(binding.element,rmlSettingsOptions(binding.command));
                if(!gRmlSettingsPage.setValue(binding.element,"0")) throw std::runtime_error("Missing settings control");
            }
            fillPlayerSettings();
            fillPlayToolSettings(true);
            fillCustomRandomRmlSettings();
            fillLauncherParitySettings();
        }
        if (gSettingsCategory == customRandomSettingsCategory) gSettingsCategory = 0;
        setRmlSettingsHelp({});
        syncRmlSettingsState();
        for(size_t i=0;i<rmlPageNames.size();++i) {
            if(!*rmlPageNames[i])continue;
            gRmlSettingsPage.setVisible(std::string("page-")+rmlPageNames[i],int(i)==gSettingsCategory);
            gRmlSettingsPage.setClass(std::string("nav-")+rmlPageNames[i],"active",int(i)==gSettingsCategory);
        }
        gRmlSettingsPage.scrollTop("settings-content");
        gRmlSettingsPageActive = true;
        for (const auto& [control, category] : gSettingsControlCategory) { (void)category; ShowWindow(control, SW_HIDE); }
        ShowWindow(gSettingsBody, SW_HIDE);
        ShowScrollBar(gSettingsWindow, SB_VERT, FALSE);
        RECT bounds{}; GetClientRect(gSettingsWindow, &bounds);
        SetWindowPos(gRmlSettingsPage.window(), HWND_TOP, 0, 0, bounds.right, bounds.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(gRmlSettingsPage.window());
        if (IsWindowVisible(gRmlSettingsPage.window())) { SetFocus(gRmlSettingsPage.window()); gRmlSettingsPage.focus(std::string("nav-")+rmlPageNames[gSettingsCategory]); }
        return true;
    } catch (const std::exception& e) {
        gRmlSettingsPageFailed = true; gRmlSettingsPage.close(); gRmlSettingsPageActive = false;
        const std::string detail = e.what();
        setBindingStatus(uiFormat(L"새 설정 화면을 열 수 없어 기존 설정을 사용합니다. {0}", std::wstring(detail.begin(), detail.end())));
        return false;
    }
}
