std::optional<int> handlePlayerArguments() {
    int argumentCount{};
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool lr2Preview=arguments&&argumentCount>1&&std::wcscmp(arguments[1],L"--lr2-preview")==0;
    const bool lr2Play=arguments&&argumentCount>1&&std::wcscmp(arguments[1],L"--lr2-play-skin")==0;
    const bool lr2Play5=arguments&&argumentCount>1&&(std::wcscmp(arguments[1],L"--lr2-play5-skin")==0||
        std::wcscmp(arguments[1],L"--lr2-play14-skin")==0||std::wcscmp(arguments[1],L"--lr2-play10-skin")==0||
        std::wcscmp(arguments[1],L"--lr2-play9-skin")==0);
    const bool lr2Decide=arguments&&argumentCount>1&&std::wcscmp(arguments[1],L"--lr2-decide-skin")==0;
    const bool lr2Result=arguments&&argumentCount>1&&std::wcscmp(arguments[1],L"--lr2-result-skin")==0;
    const bool lr2Select=arguments&&argumentCount>1&&std::wcscmp(arguments[1],L"--lr2-select-skin")==0;
    if(lr2Preview||lr2Play||lr2Play5||lr2Decide||lr2Result||lr2Select) {
        const auto options=parseLr2LaunchOptions(argumentCount,arguments);
        LocalFree(arguments);
        arguments=nullptr;
        if(!options) {
            uiMessageBox(nullptr,L"Soluthm.exe --lr2-preview \"play.lr2skin\" [--resolution 1920x1080]\n"
                L"Soluthm.exe --lr2-play-skin \"play.lr2skin\" [--lr2-play5-skin|--lr2-play14-skin|--lr2-play10-skin|--lr2-play9-skin \"play.lr2skin\"] [--resolution 1920x1080] [--lr2-decide-skin \"decide.lr2skin\"]\n"
                L"Soluthm.exe --lr2-select-skin \"select.lr2skin\" [--lr2-decide-skin \"decide.lr2skin\"] [--lr2-result-skin \"result.lr2skin\"]",
                L"Soluthm LR2 Skin",MB_ICONERROR);
            return 1;
        }
        if(lr2Preview)return soluthm::skin::lr2::runPreview(options->play,options->width,options->height);
        gLr2CommandLine=true;
        gLr2PlayFile=options->play;
        gLr2Play5File=options->play5;
        gLr2Play14File=options->play14;
        gLr2Play10File=options->play10;
        gLr2Play9File=options->play9;
        gLr2DecideFile=options->decide;
        gLr2ResultFile=options->result;
        gLr2SelectFile=options->select;
        gLr2PlayWidth=options->width;
        gLr2PlayHeight=options->height;
    }
#endif
    if (arguments && argumentCount > 1 && std::wcscmp(arguments[1], L"--catalog") == 0) {
        const int result = bms::runCatalogCommand(argumentCount, arguments);
        LocalFree(arguments);
        return result;
    }
    if(arguments&&argumentCount>1&&(arguments[1][0]!=L'-'||!wcscmp(arguments[1],L"--autoplay"))){
        gDirectAuto=!wcscmp(arguments[1],L"--autoplay");
        std::error_code ec;
        if(argumentCount==2+int(gDirectAuto))gDirectSong=std::filesystem::absolute(arguments[argumentCount-1],ec);
        LocalFree(arguments);arguments=nullptr;
        const auto ext=bms::toLower(gDirectSong.extension().wstring());
        if(ec||!std::filesystem::is_regular_file(gDirectSong,ec)){
            uiMessageBox(nullptr,L"채보 파일을 찾을 수 없습니다. Soluthm.exe [--autoplay] \"song.bms\"",L"Soluthm",MB_ICONERROR);return 1;
        }
        if(ext!=L".bms"&&ext!=L".bme"&&ext!=L".bml"&&ext!=L".pms"&&ext!=L".bmson"){
            uiMessageBox(nullptr,L"지원하지 않는 채보 형식입니다.",L"Soluthm",MB_ICONERROR);return 1;
        }
    }
    soluthm::gauge_trial::TrialOptions gaugeTrialOptions;
    bool hasGaugeTrialOption=false,invalidGaugeTrialOption=false;
    for(int i=1;arguments && i<argumentCount;++i) {
        if(std::wcscmp(arguments[i],L"--gauge-compat-test")==0)gGaugeCompatibilityTest=true;
        const auto result=soluthm::gauge_trial::parseTrialOption(arguments[i],gaugeTrialOptions);
        hasGaugeTrialOption|=result!=soluthm::gauge_trial::TrialOptionResult::Unrecognized;
        invalidGaugeTrialOption|=result==soluthm::gauge_trial::TrialOptionResult::Invalid;
    }
    if (arguments) LocalFree(arguments);

    if(invalidGaugeTrialOption || (hasGaugeTrialOption && !gGaugeCompatibilityTest)) {
        uiMessageBox(nullptr,L"게이지 시험 옵션이 잘못되었거나 --gauge-compat-test가 없습니다.",L"Soluthm 게이지 시험",MB_OK | MB_ICONERROR);
        return 1;
    }
    if(gGaugeCompatibilityTest) {
        gGrooveGauge.setCompatibilityEnabled(true);
        gGrooveGauge.setCompatibilityTrialOptions(gaugeTrialOptions.selected,gaugeTrialOptions.shift,gaugeTrialOptions.bottom,gaugeTrialOptions.profile);
        uiMessageBox(nullptr,L"게이지 호환 시험 모드입니다. 플레이 기록은 저장되지 않습니다. 채보 전용 게이지 설정이 있는 곡에는 기존 규칙이 적용됩니다.",L"Soluthm 게이지 시험",MB_OK | MB_ICONINFORMATION);
    }
    return std::nullopt;
}

#include "Lr2StartupSetup.inl"

void reportPreviousCrash(const std::filesystem::path& report) {
    if(report.empty())return;
    const std::wstring message=uiFormat(L"지난 실행에서 Soluthm이 비정상 종료되었습니다.\n오류 보고서를 다음 위치에 저장했습니다.\n\n{0}"
        L"\n\n제보할 때 같은 이름의 .txt와 .dmp 파일을 함께 보내 주세요. 보고서 폴더를 열까요?",report.wstring());
    if(MessageBoxW(nullptr,message.c_str(),L"Soluthm " SOLUTHM_VERSION_WTEXT,MB_ICONWARNING|MB_YESNO)!=IDYES)return;
    const std::wstring arguments=L"/select,\""+report.wstring()+L"\"";
    ShellExecuteW(nullptr,L"open",L"explorer.exe",arguments.c_str(),nullptr,SW_SHOWNORMAL);
}

int runPlayer(HINSTANCE instance, int show) {
    initializeSettingsPath();
    loadSettingsLanguage(); // for the messages before the settings are read
    {
        const auto reportFolder=gSettingsFile.empty()?executableFolder()/L"Config":rootSettingsFile().parent_path();
        const auto previousCrash=soluthm::crash::install(reportFolder);
        soluthm::crash::log(L"START "+soluthm::crash::systemSummary());
        soluthm::crash::setContext(L"startup");
        reportPreviousCrash(previousCrash);
    }
    // Before the gate is taken: an update replaces the files and starts the game again.
    if(soluthm::update::runStartupCheck(executableFolder(),gSettingsFile,L"Soluthm.exe"))return 0;
    soluthm::SettingsGate settingsGate(rootSettingsFile()); // one gate for every profile, as the launcher takes
    if(!settingsGate.acquire()){uiMessageBox(nullptr,L"Soluthm이 이미 실행 중이거나 설정/캐시 작업이 진행 중입니다.",L"Soluthm",MB_ICONINFORMATION);return 0;}
    // An existing file becomes UTF-16 before anything is written; a missing one is created by the
    // first-run check below (so it still counts as new) or right after it.
    soluthm::ensureUnicodeSettingsFile(gSettingsFile,false);
    loadLr2SkinSettings();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(!gLr2CommandLine&&!gSettingsFile.empty()) {
        soluthm::seedLr2SetupForNewSettings(gSettingsFile,gSettingsFile);
        if(needsLr2StartupSetup()&&!showLr2StartupSetup(instance,show))return 0;
    }
#endif
    soluthm::ensureUnicodeSettingsFile(gSettingsFile,true);
    gLibrarySources.initialize(executableFolder()/L"Songs",gSettingsFile);
#ifndef BMS_FRAME_DIAGNOSTICS
    gLibrarySources.registerBundled(executableFolder()/L"Assets"/L"Songs"/L"Soluthm Test");
#endif
    gPlayRecordsFile = gSettingsFile.empty() ? executableFolder() / L"BmsPlayer-records.ini" :
        gSettingsFile.parent_path() / L"BmsPlayer-records.ini";
#ifdef BMS_FRAME_DIAGNOSTICS
    gPlayRecordsFile=gSettingsFile.parent_path()/L"BmsPlayer-Test-records.ini";
#endif
    loadPlayRecords();
    loadDifficultyTables();
    gSystemResources.initialize();
    Gdiplus::GdiplusStartupInput gdiplusInput;
    if (Gdiplus::GdiplusStartup(&gGdiPlusToken, &gdiplusInput, nullptr) != Gdiplus::Ok) gGdiPlusToken = 0;
    gTimerResolutionRequested = timeBeginPeriod(1) == TIMERR_NOERROR;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT mf = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(mf)) {
        uiMessageBox(nullptr, L"Windows Media Foundation을 초기화하지 못했습니다.", L"Soluthm", MB_ICONERROR | MB_OK);
        if (gTimerResolutionRequested) timeEndPeriod(1);
        CoUninitialize();
        return 1;
    }
    const auto effectAssets = executableFolder() / L"Assets";
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto skinSounds = defaultSkinPath().parent_path() / L"sounds";
#else
    const std::filesystem::path skinSounds = effectAssets;
#endif
    gSystemSoundAssets = effectAssets;
    gSystemSoundSkin = skinSounds;
    gSystemSoundFolders = bms::loadSystemSoundFolders(gSettingsFile);
    reloadSystemSounds(false);
#ifdef BMS_FRAME_DIAGNOSTICS
    gAudio.loadDiagnosticBeep();
#endif
    gAudio.loadReadyBpmBeep();
    INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&controls);
    WNDCLASSEXW cls{ sizeof(cls) };
    cls.style = CS_DBLCLKS;
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    cls.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, 0));
    cls.hbrBackground = CreateSolidBrush(RGB(16, 20, 28));
    cls.lpszClassName = L"BmsPlayerNativeWindow";
    RegisterClassExW(&cls);
    WNDCLASSEXW settingsClass = cls;
    settingsClass.lpfnWndProc = settingsProc;
    settingsClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    settingsClass.lpszClassName = L"BmsPlayerSettingsWindow";
    RegisterClassExW(&settingsClass);
    WNDCLASSEXW settingsBodyClass = settingsClass;
    settingsBodyClass.lpfnWndProc = settingsBodyProc;
    settingsBodyClass.lpszClassName = L"BmsPlayerSettingsBody";
    RegisterClassExW(&settingsBodyClass);
    WNDCLASSEXW previewClass = settingsClass;
    previewClass.lpfnWndProc = settingsPreviewOverlayProc;
    previewClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    previewClass.lpszClassName = L"BmsPlayerSettingsPreviewOverlay";
    RegisterClassExW(&previewClass);
    gStartupSplash = true;
    gStartupProgress = 0;
    gStartupSplashImage.reset(Gdiplus::Bitmap::FromFile((executableFolder() / L"Assets/startup-splash.png").c_str()));
    if (gStartupSplashImage && gStartupSplashImage->GetLastStatus() != Gdiplus::Ok) gStartupSplashImage.reset();
    // The main thread works in true pixels; popups opt out with DpiContextScope (see above).
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND window = CreateWindowExW(0, cls.lpszClassName, L"SOLUTHM " SOLUTHM_VERSION_WTEXT, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 860, nullptr, nullptr, instance, nullptr);
#ifdef BMS_FRAME_DIAGNOSTICS
    if(window)SetWindowTextW(window,L"BMS Player — TEST / FPS Diagnostics");
#endif
    if (!window) {
        MFShutdown(); if (gTimerResolutionRequested) timeEndPeriod(1); CoUninitialize(); return 1;
    }
    setStatus(L"곡 라이브러리를 준비하고 있습니다...");
    soluthm::placeConfiguredMonitor(window,gSettingsFile);
    ShowWindow(window, show);
    applyScreenMode(true);
    UpdateWindow(window);
    scanFolders({}); // Only explicitly registered sources; LastFolder is not a source.
    if (!gLoading) finishStartupSplash();
    applyPresentTuning();
    gCompositionPresenter.setProfiled(true); // the game's own output; previews and tests stay out of the profile
    profilerwindow::startAutomatic();
#if !defined(BMS_FRAME_DIAGNOSTICS) && !defined(BMS_PERF_DIAGNOSTICS)
    const bool welcomePending = show != SW_HIDE && !gNoInputBenchmark &&
        !gGaugeCompatibilityTest && !gLr2CommandLine && gDirectSong.empty();
#else
    constexpr bool welcomePending = false;
#endif
    const int exitCode = runPlayerLoop(welcomePending);
    DeleteObject(cls.hbrBackground);
    gBgaRaster.reset();
    gUniversalBga.reset();
    gWebcamBga.shutdown();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gBeatorajaSelectMedia.waitForArtwork();
#endif
    if (gGdiPlusToken) Gdiplus::GdiplusShutdown(gGdiPlusToken);
    MFShutdown();
    if (gTimerResolutionRequested) timeEndPeriod(1);
    CoUninitialize();
    soluthm::crash::log(L"EXIT "+std::to_wstring(exitCode));
    return exitCode;
}
