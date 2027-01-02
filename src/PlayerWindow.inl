LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_COMMAND && LOWORD(wParam) == IDC_IR_SKIN && HIWORD(wParam) == BN_CLICKED &&
            reinterpret_cast<HWND>(lParam) == gIrSkinButton) {
        // Keep the keyboard on the game after the mouse opens the IR dialog.
        SetFocus(window);
        openInternetRanking();
        return 0;
    }
    // Before the skin screens take the mouse; the message is not consumed here.
    if (message == WM_MOUSEMOVE) topMenuBarPointerMoved(static_cast<short>(HIWORD(lParam)));
    if (message == WM_MOVE || message == WM_ENABLE) { syncTopMenuBar(); syncSongMemoWindow(); }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(lr2SelectInputLocked(message))return 0;
    if(message==WM_SETCURSOR&&lr2SelectSetCursor(lParam))return TRUE;
    if(lr2SelectInput(window,message,wParam,lParam))return 0;
    if(beatorajaResultInput(window,message,wParam,lParam))return 0;
#endif
    switch (message) {
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if (gStartupSplash) return 0;
        if (adjustBrowseShortcut(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)), message == WM_LBUTTONDOWN)) return 0;
        break;
    case WM_CREATE: {
        gWindow = window;
        historyAttach(); // the records were loaded before the window existed
#ifdef BMS_ENABLE_SKIN_BINDINGS
        gCompositionPresenter.onRetire=[](const std::vector<uint32_t>& pixels,int width,int height){
            gLr2FrameHold.keep(gWindow,pixels,width,height);
        };
#endif
        DragAcceptFiles(window,TRUE);
        BufferedPaintInit();
        const int currentThreadPriority = GetThreadPriority(GetCurrentThread());
        if (currentThreadPriority != THREAD_PRIORITY_ERROR_RETURN)
            gDefaultThreadPriority = currentThreadPriority;
        loadKeyBindings();
        loadSettingsLanguage(); // the menu bar and the chart windows use it before the settings window opens
        loadDisplaySettings();
        irSignIn();
        gController.initialize(window);gController.load(gSettingsFile.wstring());
        gController.restIfUnavailable();
        restartControllerPolling();
        if (gCpuPerformanceMode && !applyCpuPerformanceMode()) gCpuPerformanceMode = false;
        gControlBrush = CreateSolidBrush(RGB(16, 20, 28));
        gFont = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        gSmallFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        gIrSkinButton = CreateWindowW(L"BUTTON", L"IR (F11)", WS_CHILD | BS_PUSHBUTTON,
            0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_IR_SKIN)), nullptr, nullptr);
        SendMessageW(gIrSkinButton, WM_SETFONT, reinterpret_cast<WPARAM>(gSmallFont), FALSE);
        refreshUiScale();
        gFolder = CreateWindowW(L"STATIC", uiText(L"곡 폴더를 선택하세요.").c_str(), WS_CHILD | SS_ENDELLIPSIS | SS_NOPREFIX, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_FOLDER)), nullptr, nullptr);
        gList = CreateWindowW(WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER | LVS_SHAREIMAGELISTS, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST)), nullptr, nullptr);
        SetWindowSubclass(gList, songListSubclass, 1, 0);
        ListView_SetExtendedListViewStyle(gList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(gList, RGB(64, 64, 64));
        ListView_SetTextBkColor(gList, RGB(64, 64, 64));
        gSongRowImages = ImageList_Create(1, ui(songListFallbackRowHeight), ILC_COLOR32, 1, 1);
        if (gSongRowImages) ListView_SetImageList(gList, gSongRowImages, LVSIL_SMALL);
        const std::array<std::pair<std::wstring, int>, 2> columns{ {{uiText(L"레벨"), 72}, {uiText(L"곡명 / 채보"), 380}} };
        for (int i = 0; i < static_cast<int>(columns.size()); ++i) {
            LVCOLUMNW column{}; column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            column.pszText = const_cast<LPWSTR>(columns[static_cast<size_t>(i)].first.c_str());
            column.cx = columns[static_cast<size_t>(i)].second; column.iSubItem = i;
            ListView_InsertColumn(gList, i, &column);
        }
        gInfo = CreateWindowW(L"STATIC", uiText(L"곡을 선택하면 상세 정보가 표시됩니다.").c_str(), WS_CHILD | SS_NOPREFIX, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_INFO)), nullptr, nullptr);
        gStatus = CreateWindowW(L"STATIC", uiText(L"곡 폴더를 선택하거나 기존 곡 라이브러리를 불러오세요.").c_str(), WS_CHILD, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_STATUS)), nullptr, nullptr);
        gHiddenSongs = CreateWindowW(L"BUTTON", uiFormat(L"숨겨진 파일 보기 ({0})", 0).c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_HIDDEN_SONGS)), nullptr, nullptr);
        gResultNext = CreateWindowW(L"BUTTON", L"NEXT", WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_RESULT_NEXT)), nullptr, nullptr);
        SendMessageW(gResultNext, WM_SETFONT, reinterpret_cast<WPARAM>(gResultNextFont), TRUE);
        ShowWindow(gResultNext, SW_HIDE);
        EnableWindow(gHiddenSongs, FALSE);
        for (HWND control : { gFolder, gInfo, gStatus, gHiddenSongs }) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(gSmallFont), TRUE);
        SendMessageW(gList, WM_SETFONT, reinterpret_cast<WPARAM>(gListFont), TRUE);
        if (gStartupSplash) ShowWindow(gList, SW_HIDE);
        updateHiddenSongsVisibility();
        layoutControls();
#ifdef BMS_ENABLE_SKIN_BINDINGS
        restoreSkinSelection();
#endif
        return 0;
    }
    case WM_SIZE:
        if(!songEntryActive()&&(gWindowWidth!=LOWORD(lParam)||gWindowHeight!=HIWORD(lParam)))gSongIntro.reset();
        hideSettingsPreviewOverlay();
        gWindowWidth = LOWORD(lParam); gWindowHeight = HIWORD(lParam); layoutControls();
        if(gRmlSettingsPageActive) syncRmlSettingsState();
        syncTopMenuBar();
        syncSongMemoWindow();
        return 0;
    case WM_DPICHANGED: {
        // Windowed: take the suggested rectangle. Borderless/fullscreen re-fit the monitor in true pixels.
        const auto* suggested = reinterpret_cast<const RECT*>(lParam);
        if (gScreenMode == 0 && suggested) SetWindowPos(window, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        else applyScreenMode(true);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
        const UINT dpi = std::max(96u, GetDpiForWindow(window));
        limits->ptMinTrackSize.x = MulDiv(960, static_cast<int>(dpi), 96);
        limits->ptMinTrackSize.y = MulDiv(680, static_cast<int>(dpi), 96);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, RGB(218, 228, 240));
        SetBkMode(dc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
    }
    case WM_TOP_MENU_COMMAND:
        runTopMenuCommand(static_cast<int>(wParam));
        return 0;
    case WM_APPLY_SETTINGS: {
        const auto results = settingsController().drain();
        for (const auto& [id, value] : settingsController().snapshot()) { (void)value; refreshSettingControls(id); }
        std::wstring status;
        for (const auto& result : results) if (!result.applied) status = result.error;
        if (gSettingsWindow || !status.empty()) setBindingStatus(status);
        refreshSettingFolderRows();
        if(gSettingsPreviewShowing) { InvalidateRect(gSettingsPreviewOverlay,nullptr,FALSE); UpdateWindow(gSettingsPreviewOverlay); }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_LOAD_PROGRESS:
        if (gLoading && !gLoadResult.playback) {
            if (gStartupSplash) gStartupProgress = wParam == 1 ? static_cast<int>(lParam) / 4 : 25 + static_cast<int>(lParam) * 3 / 4;
            setStatus(uiFormat(wParam == 1 ? L"곡 폴더 복사 중... {0}%" : L"채보 분석 중... {0}%", lParam));
        }
        return 0;
    case WM_LIBRARY_PROGRESS:
        if(!gPlaying&&!gShowingResult){gLibraryIndexStatus=L"라이브러리 확인 중... "+std::to_wstring(wParam)+L"%";setStatus(gLibraryIndexStatus);if(gRmlSettingsPage.window())gRmlSettingsPage.setText("library-status",settingsStatusText(settingsUtf8(gLibraryIndexStatus)));}
        return 0;
    case WM_LIBRARY_ACTION: {
        if(gPlaying||gShowingResult||gLoading){setStatus(L"곡 선택 화면에서 라이브러리를 관리하세요.");return 0;}
        if(wParam==1){std::vector<std::filesystem::path> paths;if(bms::ui::chooseSongSources(gSettingsWindow?gSettingsWindow:window,gLibrarySources.withoutOwnFolders()||gCurrentFolder.empty()?executableFolder():gCurrentFolder,paths,false,uiText))registerLibraryPaths(paths);}
        else if(wParam==2&&gLibrarySourceSelection<gLibrarySources.roots.size()){
            gSongIndexWorker.cancel();gLibrarySources.remove(gLibrarySourceSelection);gLibrarySourceSelection=0;gLibrarySources.save();startLibraryValidation();
        } else if(wParam==3&&gLibrarySourceSelection<gLibrarySources.roots.size())startLibraryValidation(gLibrarySources.roots[gLibrarySourceSelection]);
        else if(wParam==4){gSongPreview.clearCache();gBrowseAudioKey.clear();startLibraryValidation();}
        else if(wParam==5||wParam==6)applyLibraryView();
        else if(wParam==8&&gLibrarySourceSelection<gLibrarySources.roots.size()){
            // Change a registered folder's path, as the launcher's Edit does: the new one replaces it.
            const auto old=gLibrarySourceSelection;std::vector<std::filesystem::path> paths;
            if(bms::ui::chooseSongSources(gSettingsWindow?gSettingsWindow:window,gLibrarySources.roots[old],paths,false,uiText)&&!paths.empty()){
                auto path=paths.front();std::error_code ec;if(!std::filesystem::is_directory(path,ec))path=path.parent_path();
                if(gLibrarySources.add(path)){gSongIndexWorker.cancel();gLibrarySources.remove(old);gLibrarySourceSelection=gLibrarySources.roots.size()-1;gLibrarySources.save();startLibraryValidation();}
                else gLibraryIndexStatus=L"이미 등록된 폴더입니다.";
            }
        }
        syncLibrarySettings();return 0;
    }
    case WM_DROPFILES:
        beginDropImport(window, reinterpret_cast<HDROP>(wParam));
        return 0;
    case WM_DROP_IMPORT_DONE:
        finishDropImport(window);
        return 0;
    case WM_TABLES_UPDATED:
        applyTableResults();
        return 0;
    case WM_HISTORY_READY:
        historyReady(std::unique_ptr<HistorySets>(reinterpret_cast<HistorySets*>(lParam)));
        return 0;
    case WM_HISTORY_TEXT: {
        const std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lParam));
        if (!wParam) { if (gShowingResult) setStatus(*text); return 0; }
        // The song information panel, if it still shows the chart asked about.
        if (gSongInfoVisible && selectedIndex() == int(wParam) - 1) { gSongInfoText += *text; InvalidateRect(window, nullptr, FALSE); }
        return 0;
    }
    case WM_HISTORY_REPLAY: {
        const std::unique_ptr<std::string> text(reinterpret_cast<std::string*>(lParam));
        auto data = text->empty() ? std::nullopt : bms::parseReplay(*text);
        if (!data) { setStatus(L"이 플레이의 리플레이가 없습니다"); return 0; }
        if (gPlaying || gLoading || gShowingResult || selectedIndex() != int(wParam)) return 0;
        beginSelectedChart(false, false, std::make_shared<const bms::ReplayData>(std::move(*data)));
        return 0;
    }
    case WM_HISTORY_WINDOW_TEXT: {
        const std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lParam));
        setChartHistoryText(wParam, *text);
        return 0;
    }
    case WM_PLAY_ANALYSIS_LIST: {
        const std::unique_ptr<std::vector<bms::history::Play>> plays(reinterpret_cast<std::vector<bms::history::Play>*>(lParam));
        setPlayAnalysisList(wParam, std::move(*plays));
        return 0;
    }
    case WM_PLAY_ANALYSIS_DETAIL: {
        const std::unique_ptr<PlayAnalysisDetail> detail(reinterpret_cast<PlayAnalysisDetail*>(lParam));
        setPlayAnalysisDetail(wParam, std::move(*detail));
        return 0;
    }
    case WM_PATTERN_ANALYSIS: {
        const std::unique_ptr<PatternResult> patterns(reinterpret_cast<PatternResult*>(lParam));
        setPatternResult(wParam, std::move(*patterns));
        return 0;
    }
    case WM_ADAPTIVE_PROFILES:
        gAdaptiveProfiles = std::unique_ptr<AdaptiveProfiles>(reinterpret_cast<AdaptiveProfiles*>(lParam));
        syncAdaptiveSettings();
        return 0;
    case WM_SKILL_PROFILE: {
        const std::unique_ptr<SkillAnswer> answer(reinterpret_cast<SkillAnswer*>(lParam));
        setSkillAnswer(wParam, std::move(*answer));
        return 0;
    }
    case WM_LIBRARY_INDEX: {
        if(gSettingsWindow&&gSongIndexWorker.hasPending()){
            gLibraryIndexStatus=L"라이브러리 확인 완료 · 설정을 닫으면 목록에 반영됩니다.";syncLibrarySettings();return 0;
        }
        if(gPlaying||gShowingResult||gLoading||gSettingsWindow||songListMoving())return 0;
        auto update=gSongIndexWorker.take();if(!update)return 0;
        if(!update->complete){gLibraryIndexStatus=update->warnings.front();setStatus(gLibraryIndexStatus);syncLibrarySettings();return 0;}
        const int oldIndex=selectedIndex();const auto selected=oldIndex>=0&&oldIndex<int(gCharts.size())?gCharts[size_t(oldIndex)].path:std::filesystem::path{};
        gSongFolders.remember(std::max(0,ListView_GetNextItem(gList,-1,LVNI_SELECTED)));
        gCurrentFolder=gLibrarySources.roots.empty()?std::filesystem::path{}:gLibrarySources.roots.front();
        gSongFolders.invalidate();gCharts=std::move(update->charts);gSongFolders.knownFolders=std::move(update->folders);
        rebuildPartialLoadSummary();rebuildChartRecordKeys();buildSongGroups();int preferred=restoreLibraryChart(selected);
        rebuildSongRows(preferred);gLibraryIndexStatus=gLibrarySources.withoutOwnFolders()?L"곡 폴더: (없음) · SETTINGS > SYSTEM > Song Library에서 등록하거나 폴더를 창에 끌어다 놓으세요.":update->warnings.empty()?L"곡 라이브러리 확인 완료":update->warnings.front();setStatus(gLibraryIndexStatus);syncLibrarySettings();return 0;
    }
    case WM_COURSE_NEXT: startCourseStage();return 0;
    case WM_SCREENSHOT_DONE:
        setStatus(wParam ? uiFormat(L"스크린샷 저장: {0}", gScreenshot.path().wstring()) : std::wstring(L"스크린샷을 저장하지 못했습니다."));
        // Skins show no status line, so say it with a sound too; never over a song. The automatic capture of a
        // new record (lParam) stays silent: nobody pressed a key, and it would sound over the result.
        if (wParam && !lParam && !gPlaying && !gLoading) triggerSystemSound(bms::SystemSound::OptionChange);
        return 0;
    case WM_PLAY_CHART_READY: acceptPlaybackChart(static_cast<std::uintptr_t>(wParam));return 0;
    case WM_AUTO_JUDGE_SUGGEST: {
        if (gPlaying || gLoading || gShowingResult) return 0;
        const auto targets = gAutoJudge.resultTargets(gTimingOffsets);
        // With per-lane calibration only the lanes' judge timing can be corrected.
        const bool perLane = gPlayLaneJudge;
        const auto laneTargets = gLaneJudge.targets(gPlayLaneMs, gTimingOffsets.judgeMs);
        gAutoJudge.reset();
        gLaneJudge.reset();
        if (gAutoJudgeMode != bms::AutoJudgeAdjuster::Suggest || (perLane && !gLaneJudgeEnabled)) return 0;

        struct OffsetChoice {
            int bms::TimingOffsets::* field;
            const wchar_t* name;
            const wchar_t* description;
        };
        static constexpr std::array choices{
            OffsetChoice{&bms::TimingOffsets::judgeMs, L"판정 시점", L"판정 기준만 이동"},
            OffsetChoice{&bms::TimingOffsets::audioMs, L"오디오 지연", L"오디오에 맞춰 판정·노트·BGA 기준을 함께 이동"},
            OffsetChoice{&bms::TimingOffsets::displayMs, L"노트 표시", L"노트가 판정선에 닿는 시점만 이동"}
        };
        static constexpr int firstButtonId = 100;
        std::array<std::wstring, choices.size()> labels;
        std::array<TASKDIALOG_BUTTON, choices.size()> buttons{};
        UINT count = 0;
        for (size_t i = 0; i < choices.size(); ++i) {
            const auto& choice = choices[i];
            const int current = gTimingOffsets.*choice.field, target = targets.*choice.field;
            if (perLane) {
                labels[i] = choice.field == &bms::TimingOffsets::judgeMs
                    ? uiText(L"레인별 판정 시점") + L"\n" + uiText(L"위 레인의 판정 기준만 이동")
                    : uiText(choice.name) + L" · " + std::to_wstring(current) + L" ms\n" + uiText(L"레인별 판정 자동 보정 중에는 사용할 수 없습니다");
                buttons[count++] = {firstButtonId + static_cast<int>(i), labels[i].c_str()};
                continue;
            }
            if (current == target) continue;
            labels[i] = uiText(choice.name) + L" · " + std::to_wstring(current) + L" → " +
                std::to_wstring(target) + L" ms\n" + uiText(choice.description);
            buttons[count++] = {firstButtonId + static_cast<int>(i), labels[i].c_str()};
        }
        if (!count || (perLane && laneTargets == gPlayLaneMs)) return 0;

        const auto title = uiText(L"자동 판정 보정"), instruction = uiText(L"보정할 오프셋을 선택하세요.");
        auto content = uiText(L"이번 플레이의 FAST/SLOW 경향을 바탕으로 계산한 값입니다.");
        if (perLane)
            for (int lane = 0; lane < bms::maxLanes; ++lane)
                if (const auto at = static_cast<size_t>(lane); laneTargets[at] != gPlayLaneMs[at])
                    content += L"\n[" + laneJudgeName(gPlayLaneJudgeMode, lane) + L"]  " + signedMs(gPlayLaneMs[at]) + L" → " +
                        signedMs(laneTargets[at]) + L" ms";
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize = sizeof(dialog);
        dialog.hwndParent = gWindow;
        dialog.dwFlags = TDF_USE_COMMAND_LINKS | TDF_POSITION_RELATIVE_TO_WINDOW;
        dialog.dwCommonButtons = TDCBF_CANCEL_BUTTON;
        dialog.pszWindowTitle = title.c_str();
        dialog.pszMainInstruction = instruction.c_str();
        dialog.pszContent = content.c_str();
        dialog.cButtons = count;
        dialog.pButtons = buttons.data();
        dialog.nDefaultButton = IDCANCEL;
        if (perLane) dialog.pfCallback = [](HWND page, UINT notification, WPARAM, LPARAM, LONG_PTR) -> HRESULT {
            if (notification == TDN_CREATED)
                for (size_t i = 0; i < choices.size(); ++i)
                    if (choices[i].field != &bms::TimingOffsets::judgeMs)
                        SendMessageW(page, TDM_ENABLE_BUTTON, static_cast<WPARAM>(firstButtonId) + i, FALSE);
            return S_OK;
        };
        int selected{};
        if (SUCCEEDED(TaskDialogIndirect(&dialog, &selected, nullptr, nullptr)) &&
            selected >= firstButtonId && selected < firstButtonId + static_cast<int>(choices.size())) {
            const auto field = choices[static_cast<size_t>(selected - firstButtonId)].field;
            if (perLane) { // only what the dialog listed: a lane the game played itself keeps its saved offset
                for (size_t lane = 0; lane < laneTargets.size(); ++lane)
                    if (laneTargets[lane] != gPlayLaneMs[lane]) gLaneJudgeOffsets[gPlayLaneJudgeMode][lane] = laneTargets[lane];
            } else gTimingOffsets.*field = targets.*field;
            saveDisplaySettings();
        }
        return 0;
    }
    case WM_LOAD_FINISHED:
        if(wParam){completePlaybackWorker(static_cast<std::uintptr_t>(wParam));return 0;}
        if (gLoadWorker.joinable()) gLoadWorker.join();
        if(gLoadResult.playback){if(gLoadCancelled)gPlaybackLoad.cancel();else if(!gLoadResult.error.empty())gPlaybackLoad.fail();else gPlaybackLoad.resourcesLoaded();}
        if (gLoadResult.playback && !gLoadCancelled && gLoadResult.error.empty()) {
            const bool hasTitle = gLoadResult.index >= 0 && gLoadResult.index < static_cast<int>(gCharts.size()) &&
                !gCharts[static_cast<size_t>(gLoadResult.index)].titleImage.empty();
            if (!hasTitle) {
                finishSelectedChart();
                return 0;
            }
            gTitleFadeOutStarted = std::max(std::chrono::steady_clock::now(), gPlaybackLoadStarted + titleFadeDuration);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        gLoading = false;
        EnableWindow(gHiddenSongs, gShowHiddenCharts || std::any_of(gCharts.begin(), gCharts.end(), [](const auto& chart) { return !chart.playable; }));
        if (gLoadCancelled) {
            if (!gLoadResult.playback) ListView_DeleteItem(gList, 0);
            else {
                gAudio.releaseSong(); gLoadResult.chart = {};
                gVideoBga.reset();
    gBgaVideos.reset();gBgaSwitch.reset();
                startUiEffects();
                for (HWND control : {gList, gHiddenSongs})
                    if (control) ShowWindow(control, SW_SHOW);
            }
            setStatus(L"불러오기를 취소했습니다."); updateSelection(); finishStartupSplash(); return 0;
        }
        if (!gLoadResult.error.empty()) {
            if (!gLoadResult.playback) ListView_DeleteItem(gList, 0);
            else {
                gAudio.releaseSong(); gLoadResult.chart = {};
                gVideoBga.reset();
    gBgaVideos.reset();gBgaSwitch.reset();
                startUiEffects();
                for (HWND control : {gList, gHiddenSongs})
                    if (control) ShowWindow(control, SW_SHOW);
            }
            setStatus(gLoadResult.error); updateSelection(); finishStartupSplash(); return 0;
        }
        if (gLoadResult.playback) finishSelectedChart();
        else {
            gCurrentFolder = gLoadResult.folder;
            setText(gFolder, uiFormat(L"곡 폴더: {0}", gCurrentFolder.wstring()));
            if (!gSettingsFile.empty()) WritePrivateProfileStringW(L"Library", L"LastFolder", gCurrentFolder.c_str(), gSettingsFile.c_str());
            gSongFolders.invalidate();gCharts = std::move(gLoadResult.charts);
            rebuildPartialLoadSummary();
            rebuildChartRecordKeys();
            buildSongGroups();
            std::vector<size_t> previews;
            for (const auto& song : gSongSiblings) {
                const auto& chart = gCharts[song.preview];
                if (!chart.playable && chart.previewAudio.empty()) continue;
                previews.push_back(song.preview);
            }
            gSongPreview.prewarm(gCharts, previews);
            gSongFolders.configure(gLibrarySources.navigationRoots(),gLibrarySources.originalFolders);
            if(!gLoadResult.cachedIndex)gSongFolders.knownFolders=std::move(gLoadResult.libraryFolders);
            const auto restored=gSongFolders.restoreSaved(gCharts);
            rebuildSongRows(restoreLibraryChart(restored));
            if(gLoadResult.cachedIndex)startLibraryValidation();
            // No validation follows a full scan, so it also gives validation's hint for an empty source list.
            else gLibraryIndexStatus=gLibrarySources.withoutOwnFolders()?L"곡 폴더: (없음) · SETTINGS > SYSTEM > Song Library에서 등록하거나 폴더를 창에 끌어다 놓으세요.":
                gLoadResult.importWarnings.empty()?L"곡 라이브러리 확인 완료":gLoadResult.importWarnings.front();
            std::wstring status = uiFormat(L"{0}곡 · {1}개 채보를 불러왔습니다. 분석 {2}초", ListView_GetItemCount(gList), gCharts.size(), number(gLoadResult.scanSeconds, 2));
            if (gLoadResult.copiedFiles) status += uiFormat(L" · {0}개 파일을 Songs에 복사했습니다.", gLoadResult.copiedFiles);
            if (gLoadResult.unchangedFiles) status += uiFormat(L" · 변경 없는 {0}개 파일은 유지했습니다.", gLoadResult.unchangedFiles);
            if(!gLoadResult.importWarnings.empty())status+=uiFormat(L" · {0}개 항목 추가 실패: {1}",gLoadResult.importWarnings.size(),uiText(gLoadResult.importWarnings.front()));
            if(gLoadResult.cachedIndex)status+=uiText(L" · 캐시 확인 중");
            setStatus(!gLoadResult.cachedIndex&&gLibrarySources.withoutOwnFolders()?gLibraryIndexStatus:status);
            startUiEffects();
        }
        finishStartupSplash();
        return 0;
    case WM_DRAWITEM: {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (item && item->CtlID == ID_RESULT_NEXT) {
            fillRect(item->hDC, item->rcItem, (item->itemState & ODS_SELECTED) ? RGB(32, 75, 102) : RGB(21, 54, 77));
            HBRUSH border = CreateSolidBrush(RGB(90, 205, 245));
            if (border) { FrameRect(item->hDC, &item->rcItem, border); DeleteObject(border); }
            SetBkMode(item->hDC, TRANSPARENT);
            SetTextColor(item->hDC, RGB(245, 250, 255));
            HGDIOBJ oldFont = SelectObject(item->hDC, gResultNextFont ? gResultNextFont : gFont);
            RECT text = item->rcItem;
            DrawTextW(item->hDC, L"NEXT", -1, &text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (oldFont) SelectObject(item->hDC, oldFont);
            if (item->itemState & ODS_FOCUS) DrawFocusRect(item->hDC, &item->rcItem);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_OPEN: { gAudio.triggerEffect(L"click"); PostMessageW(window,WM_LIBRARY_ACTION,1,0); return 0; }
        case ID_RESCAN: gAudio.triggerEffect(L"click"); if(!gLoading&&!gPlaying){gSongPreview.clearCache();gBrowseAudioKey.clear();startLibraryValidation();} return 0;
        case ID_PLAY: gAudio.triggerEffect(L"click"); beginSelectedChart(); return 0;
        case ID_PRACTICE_PLAY: gAudio.triggerEffect(L"click"); openPracticeSetup(); return 0;
        case ID_RESULT_NEXT: requestResultExit(true); return 0;
        case ID_SETTINGS: gAudio.triggerEffect(L"click"); openSettings(); return 0;
        case ID_HIDDEN_SONGS:
            gAudio.triggerEffect(L"click");
            if (gLoading || gPlaying || gShowingResult) return 0;
            gBrowseSelections[gShowHiddenCharts ? 1 : 0] = selectedGroupIndex();
            gShowHiddenCharts = !gShowHiddenCharts;
            rebuildSongRows(gBrowseSelections[gShowHiddenCharts ? 1 : 0]);
            return 0;
        case ID_HELP:
            MessageBoxW(gSettingsWindow ? gSettingsWindow : window, (uiText(L"현재 키 배치: ") + keySummary() + uiText(L"\r\n설정창에서 키 배치, 판정선 위치, 기본 배속, 레인 투명도, 레인 커버, 레인 구분선, BGA 밝기, 기어 위치, DirectComposition, 레인별 노트 색상, 60 / 144 / 240 / 400 FPS 또는 무제한을 변경합니다. 판정선 위치는 미리보기를 보며 조절할 수 있습니다.\r\n\r\n곡 선택: ↑↓·스크래치 이동 / Enter·→ 열기·플레이 / ← 폴더 닫기\r\n곡에서 1·3·5·7번 건반: 플레이·연습·오토플레이·리플레이 (2·4번: 폴더 닫기, 6번: 리플레이 최고·최근 전환)\r\nQ(START) 누른 채 건반: 배치·게이지·HI-SPEED FIX, 스크래치: 타깃 / Q+W(또는 5): BGA·자동 판정·표시 타이밍\r\n숫자 0 검색 / 1 키 모드 / 2 정렬 / 6 키 설정 / 8 같은 폴더 / 9 채보 오류\r\nF1 설정 열기 / F2 다시 검색 / F3 리소스 표시 / F4 전체화면 / F8 즐겨찾기 / F12 스킨 선택 / Esc 길게: 종료\r\n플레이: Q+홀수·짝수 건반 배속, Q+스크래치·↑↓·휠 레인 커버, Q 두 번 커버 켜기·끄기, Esc 또는 Q+W 1초 중단\r\n결과: 건반·Enter 확인, 5·7번을 누른 채 나가면 새 배치·같은 배치로 다시 시작\r\n\r\n노트 입력은 ±150ms에서 PERFECT / GREAT / GOOD로 표시하고, 놓친 노트는 MISS로 표시합니다. 실제 화면의 표시 빈도는 Windows 디스플레이 설정의 모니터 주사율에도 영향을 받습니다.")).c_str(), uiText(L"사용법").c_str(), MB_ICONINFORMATION | MB_OK);
            return 0;
        }
        break;
    case WM_NOTIFY: {
        auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header->hwndFrom == gList && header->code == LVN_ITEMCHANGED) {
            const auto* change = reinterpret_cast<const NMLISTVIEW*>(lParam);
            if (change->iItem >= 0 && (change->uChanged & LVIF_STATE) &&
                (change->uNewState & LVIS_SELECTED) && !(change->uOldState & LVIS_SELECTED)) {
                selectSongGroupFromListRow(change->iItem);
                updateSelection();
            }
            return 0;
        }
        if (header->hwndFrom == gList && header->code == NM_CLICK) { gAudio.triggerEffect(L"click"); return 0; }
        if (header->hwndFrom == gList && header->code == NM_DBLCLK) { beginSelectedChart(); return 0; }
        if (header->hwndFrom == gList && header->code == NM_RDBLCLK) {
            const int row = reinterpret_cast<NMLISTVIEW*>(lParam)->iItem;
            if (!gLoading && !gPlaying && !gShowingResult && row >= 0 && row < ListView_GetItemCount(gList)) {
                ListView_SetItemState(gList, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                gAudio.triggerEffect(L"click");
                openPracticeSetup();
            }
            return 0;
        }
        if (header->hwndFrom == gList && header->code == LVN_KEYDOWN) {
            const auto key = reinterpret_cast<NMLVKEYDOWN*>(lParam)->wVKey;
            if(key==VK_ESCAPE&&navigateSongFolder(true))return 0;
            if (key == VK_UP || key == VK_DOWN) gAudio.triggerEffect(L"songlistscroll");
            if (key == VK_RETURN) { gAudio.triggerEffect(L"click"); startSelectedChartFromEnter(); return 0; }
        }
        if (header->hwndFrom == gList && header->code == NM_CUSTOMDRAW) return handleCustomDraw(lParam);
        break;
    }
    case WM_KEYDOWN:
        if(gSongInfoVisible){if(wParam==VK_ESCAPE){gSongInfoVisible=false;ShowWindow(gList,SW_SHOWNA);InvalidateRect(window,nullptr,FALSE);}return 0;}
        if(wParam==VK_ESCAPE&&navigateSongFolder(true))return 0;
    if (handleBrowseShortcut(message, wParam, lParam)) return 0;
        if (gLoading) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
            if (lr2PlayInputLocked()) return 0;
#endif
            if (wParam == VK_ESCAPE) { gLoadCancelled = true; setStatus(L"불러오기를 취소하고 있습니다..."); }
            else if (wParam == VK_RETURN && (lParam & (1LL << 30)) == 0 && skipSongEntry()) InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (gCapturingBindings) {
            if (wParam == VK_ESCAPE) { cancelKeyBindingCapture(); return 0; }
            if (gCaptureAwaitRelease || (lParam & (1LL << 30)) != 0) return 0;
            acceptBindingKey(normalizedKey(wParam, lParam));
            return 0;
        }
        if (gPlaying) {
            const bool repeated = (lParam & (1LL << 30)) != 0;
            // A lost audio device holds the play: any key goes on with the default device, Esc stops.
            if (gPaused) {
                if (!repeated) { if (wParam == VK_ESCAPE) stopPlay(); else resumePlayback(); }
                return 0;
            }
            // Hi-speed, cover and START / SELECT arrive through handleControlMessage (ControlHost.inl).
            if (wParam == VK_ESCAPE) { if (!repeated) stopPlay(); return 0; }
            const int lane = keyLane(wParam, lParam);
            if (lane >= 0) { keyboardLaneDown(lane, wParam, lParam); return 0; }
        } else if (gShowingResult) {
            if (gResultFade.active()) return 0;
            // A held key's repeats are ignored: on an LR2 result the first press only shows the score update.
            if ((wParam == VK_RETURN || wParam == VK_ESCAPE) && (lParam & (1LL << 30)) == 0) { requestResultExit(); return 0; }
            return 0;
        } else {
            if (wParam == VK_RETURN) { gAudio.triggerEffect(L"click"); startSelectedChartFromEnter(); return 0; }
        }
        break;
    case WM_SYSKEYDOWN:
        if (gCapturingBindings) {
            setStatus(L"Alt 키와 Alt 조합은 Windows 메뉴 키이므로 레인에 지정할 수 없습니다.");
            return 0;
        }
        break;
    case WM_SYSCOMMAND:
        // F10 or Alt alone would open the window menu, whose own loop stops the game until the next input.
        // Alt+Space (lParam is the space) still opens it.
        if ((wParam & 0xFFF0) == SC_KEYMENU && lParam == 0) return 0;
        break;
    case WM_KEYUP:
    if (handleBrowseShortcut(message, wParam, lParam)) return 0;
        if (gCapturingBindings) {
            gCaptureAwaitRelease = false;
            return 0;
        }
        if (gPlaying) {
            int lane = keyLane(wParam, lParam);
            if (lane >= 0) {
                keyboardLaneUp(lane, wParam, lParam);
                return 0;
            }
        }
        break;
    case WM_SETFOCUS:
        if (!gPlaying && !gShowingResult && (!gLoading || !gLoadResult.playback) && !gSettingsWindow)
            focusBrowseInput();
        break;
    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE && !gPlaying && !gShowingResult &&
            (!gLoading || !gLoadResult.playback) && !gSettingsWindow)
            focusBrowseInput();
        break;
    case WM_KILLFOCUS:
        if (gCapturingBindings && !gSettingsWindow) cancelKeyBindingCapture();
        releaseControls();
        gKeyboardPressed.fill(false);gControllerPressed.fill(false);gController.mapper.reset();
        for(int lane=0;lane<bms::maxLanes;++lane)releaseLaneInput(lane,false,false); // not a release the player made
        break; // a result stays until the player leaves it
    case WM_ACTIVATEAPP:
        if (!wParam) {
            releaseControls(); // no key-up will arrive
            // The play does not wait in the background: it stops (a no-input benchmark keeps running). A song
            // still loading starts only once the window is back.
            if (gPlaying && !gPaused && !gNoInputBenchmark) PostMessageW(window, WM_PLAY_FOCUS_LOST, 0, 0);
            else if (!gPlaying && gLoading && gLoadResult.playback && !gNoInputBenchmark) gStartAwaitsFocus = true;
        } else if (gStartAwaitsFocus) {
            gStartAwaitsFocus = false;
            gStartNotBefore = controlNow() + 1000;
        }
        break;
    case WM_PLAY_FOCUS_LOST:
        if (gPlaying && !gPaused && !gPracticeStandby) stopPlay(); // the practice setup just waits
        return 0;
    case WM_PRACTICE_END:
        if (gPracticeEndPending && wParam == static_cast<WPARAM>(gPlaybackGeneration)) {
            gPracticeEndPending = false;
            endPracticeRun();
        }
        return 0;
    case WM_PLAY_RETRY:
        retryPlay(wParam != 0);
        return 0;
    case WM_ACCURACY_RESTART:
        if(gAccuracyRestartPending&&wParam==static_cast<WPARAM>(gPlaybackGeneration)){
            gAccuracyRestartPending=false;
            if(gPlaying&&!gPaused&&!gLoading&&gAccuracyLimit!=AccuracyLimit::None)restartPlayback();
        }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DEVICECHANGE:
        // Sent several times while a device is set up; look for the controller once it has settled.
        if(gController.config.enabled&&!gController.listening())SetTimer(window,ID_CONTROLLER_RETURN,500,nullptr);
        break;
    case WM_TIMER:
        if (wParam == ID_RECORD_SCREENSHOT_TIMER) {
            KillTimer(window, ID_RECORD_SCREENSHOT_TIMER);
            if (gRecordScreenshot && gShowingResult && gPlaybackGeneration == gRecordScreenshotGeneration &&
                GetForegroundWindow() == window && !IsIconic(window)) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
                if (gLr2ResultScene) {
                    if (gLr2ResultExitStart != std::chrono::steady_clock::time_point{}) return 0;
                    const double elapsed = PlaybackLoadJob::elapsed(gLr2ResultStart);
                    if (gLr2ResultStart == std::chrono::steady_clock::time_point{} ||
                        soluthm::skin::lr2::resultUpdateAge(gLr2ResultScene->resultInput(), elapsed, gLr2ResultKeyAt) < 0) {
                        SetTimer(window, ID_RECORD_SCREENSHOT_TIMER, 50, nullptr);
                        return 0;
                    }
                }
#endif
                if (gResultFade.active()) {
                    SetTimer(window, ID_RECORD_SCREENSHOT_TIMER, 50, nullptr);
                    return 0;
                }
                InvalidateRect(window, nullptr, FALSE);
                UpdateWindow(window);
                SYSTEMTIME now{};
                GetLocalTime(&now);
                gScreenshot.request(window, screenshotDestination(now), WM_SCREENSHOT_DONE, true);
            }
            return 0;
        }
        if (wParam == ID_DROP_IMPORT_NOTICE) { finishDropImport(window); return 0; }
        if(wParam==ID_CONTROLLER_POLL){pollControllerInput();return 0;}
        if(wParam==ID_CONTROLLER_RETURN){
            KillTimer(window,ID_CONTROLLER_RETURN);
            if(gController.wake())restartControllerPolling();
            return 0;
        }
        if(wParam==ID_RESULT_SOUND) {
            KillTimer(window,ID_RESULT_SOUND);
            if(gShowingResult&&gPendingResultSound!=bms::SystemSound::Count)triggerSystemSound(gPendingResultSound);
            gPendingResultSound=bms::SystemSound::Count;
            return 0;
        }
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(wParam==ID_SKIN_RETRY){retrySkinSelection();return 0;}
        if (wParam == ID_SKIN_ANIMATION) {
            // While a frame clock redraws the screen, this timer would add frames beyond its rate.
            // Screens without one, and any screen behind a modal window, keep it.
            const auto now = SelectFrameClock::Clock::now();
            const bool clocked = gTransitionFrameClock.running(now) ||
                (!gLoading && !gShowingResult && selectSceneAnimating() && gSelectFrameClock.running(now));
            if (!gPlaying && !clocked) InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if(wParam==ID_LR2_SELECT_FADE) {
            KillTimer(window,ID_LR2_SELECT_FADE);
            // The song starts only if it is still the one chosen; otherwise the select screen comes back.
            if(gLr2SelectFadeAt!=std::chrono::steady_clock::time_point{}&&selectedIndex()==gLr2SelectFadeIndex&&
               !gPlaying&&!gLoading&&!gShowingResult&&!gSettingsWindow) {
                gLr2SelectFadeFinishing=true;
                beginSelectedChart(gLr2SelectFadePractice,gLr2SelectFadeAutoplay,std::move(gLr2SelectFadeReplay));
                gLr2SelectFadeFinishing=false;
            }
            gLr2SelectFadeAt={};
            gLr2SelectFadeIndex=-1;
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(wParam==ID_LR2_RESULT_ANIMATION) {
            if(gShowingResult&&gLr2ResultScene) {
                using namespace std::chrono;
                const auto now=steady_clock::now();
                if(gLr2ResultExitStart!=steady_clock::time_point{}&&
                   now-gLr2ResultExitStart>=milliseconds(gLr2ResultScene->fadeoutMilliseconds())) {
                    finishResultExit();
                } else if(!gIrDialogOpen&&gLr2ResultStart!=steady_clock::time_point{}&&gLr2ResultScene->sceneMilliseconds()>0&&
                          now-gLr2ResultStart>=milliseconds(gLr2ResultScene->sceneMilliseconds())) {
                    beginLr2ResultExit(now);
                }
                if(gShowingResult&&!gTransitionFrameClock.running(now))InvalidateRect(window,nullptr,FALSE);
            }
            return 0;
        }
#endif
        if (wParam == ID_RESULT_LEAVE) {
            KillTimer(window, ID_RESULT_LEAVE);
            if (gShowingResult) finishResultExit();
            return 0;
        }
        if (wParam == ID_RESULT_FADE) {
            // The result's frames follow the monitor clock. This timer ends the fade, and draws it
            // only behind a modal window, where that clock stands still.
            const auto now = ResultFade::Clock::now();
            if (gResultFade.finished(now)) {
                resetResultFade();
                syncNativeResultNext();
            } else {
                if (IsIconic(window) || !IsWindowVisible(window)) gResultFade.reveal(now); // no frame will come to do it
                if (gTransitionFrameClock.running(now)) return 0;
            }
            InvalidateRect(window, nullptr, FALSE);
            UpdateWindow(window);
            return 0;
        }
        if (wParam == ID_BENCHMARK_NEXT) { KillTimer(window, ID_BENCHMARK_NEXT); continueBenchmarkSeries(); return 0; }
        if (wParam == ID_PAUSE_PRESENT_RETRY) {
            KillTimer(window, ID_PAUSE_PRESENT_RETRY);
            if (gPlaying && gPaused && gCompositionEnabled && !gGpuUnavailable) {
                InvalidateRect(window, nullptr, FALSE);
                UpdateWindow(window);
            }
            return 0;
        }
        break;
    case WM_PAINT: {
        HUD_SCOPE(WindowPaint);
        notePaintEntry();
#ifdef BMS_HUD_FRAME_PROBE
        if(gLatencyInputPump)HUD_COUNT(InputPaint);if(gPaused)HUD_COUNT(PausedPaint);if(GetForegroundWindow()!=gWindow)HUD_COUNT(UnfocusedPaint);
#endif
        if (gPlaying && !gPaused && gLatencyInputPump) {
            HUD_COUNT(DeferredInputPaint);
            PAINTSTRUCT deferred{}; BeginPaint(window, &deferred); EndPaint(window, &deferred);
            return 0; // The simulation update below re-invalidates after input sampling.
        }
        const frameprof::FrameScope profiledFrame;
        noteProfiledScreen();
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(window, &ps);
        RECT client{};
        GetClientRect(window, &client);
        const int width = client.right - client.left;
        syncIrSkinButton(width);
        syncTopMenuBar();
        syncSongMemoWindow(); // every change of the selected song repaints
        const int height = client.bottom - client.top;
        ensureBackBuffer(dc, width, height);
        const auto resultFadeNow=gShowingResult&&gResultFade.active()?ResultFade::Clock::now():ResultFade::Clock::time_point{};
        const bool resultCovered=gShowingResult&&gResultFade.outgoing(resultFadeNow);
        // The first result frame is drawn on black, whatever it costs. The fade in starts when it is done.
        struct FadeReveal {
            bool dark;
            ~FadeReveal() { if (dark) gResultFade.reveal(ResultFade::Clock::now()); }
        } const fadeReveal{gShowingResult&&gResultFade.dark(resultFadeNow)};
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(presentLr2Select(width,height)) {
            EndPaint(window,&ps);
            return 0;
        }
#endif
        // Not reached under the LR2 select scene: the list it covers need not be redrawn every frame.
        if (!gPlaying && !gShowingResult && gRmlSongList.enabled() && gList)
            InvalidateRect(gList, nullptr, FALSE);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(gBeatorajaDecideOn) {
            if(gLoading&&!gLoadCancelled&&songEntryActive()) {
                if(width>0&&height>0&&gBackBufferPixels&&presentBeatorajaDecide(width,height)) {
                    EndPaint(window,&ps);
                    return 0;
                }
                if(width>0&&height>0) {
                    reportLr2Failure(soluthm::skin::lr2::ScreenType::Decide,gLr2DecideFile,L"GPU 출력 실패");
                    gBeatorajaDecideOn=false;
                    gBeatorajaDecideSkin.releaseGpu();
                    gCompositionPresenter.reset();
                }
            } else {
                gBeatorajaDecideOn=false;
                gBeatorajaDecideSkin.releaseGpu();
                gCompositionPresenter.reset();
            }
        }
        if(gLr2DecideScene) {
            if(gLoading&&!gLoadCancelled&&songEntryActive()) {
                if(width>0&&height>0&&gBackBufferDc&&gBackBufferPixels) {
                    if(presentLr2Decide(width,height)) {
                        EndPaint(window,&ps);
                        return 0;
                    }
                    reportLr2Failure(soluthm::skin::lr2::ScreenType::Decide,gLr2DecideFile,L"GPU 출력 실패");
                    gLr2DecideScene.reset();
                    gCompositionPresenter.reset();
                } else {
                    gLr2FrameHold.draw(dc,client);
                    EndPaint(window,&ps);
                    return 0;
                }
            } else {
                gLr2DecideScene.reset();
                gCompositionPresenter.reset();
            }
        }
        // The LR2 play screen is on while the chart loads; its gear slides in on timers 0 and 40.
        if(gLoading&&!gLoadCancelled&&gLoadResult.playback&&width>0&&height>0&&gBackBufferPixels&&
           presentLr2PlayLeadIn(width,height)) {
            EndPaint(window,&ps);
            return 0;
        }
        // Between LR2 screens only LR2 pictures show: while the next one is not ready, the last frame
        // stays (live on the GPU, or held on the window surface) and Soluthm draws nothing.
        if(gLoading&&gLoadResult.playback&&waitingForLr2Play()&&(gCompositionPresenter.showing()||!gLr2FrameHold.empty())) {
            // The loader waits for a paint before preparing GPU resources.
            if(gPlaybackJob.active&&gPlaybackJob.applied)gPlaybackJob.painted=true;
            if(!gCompositionPresenter.showing())gLr2FrameHold.draw(dc,client);
            EndPaint(window,&ps);
            return 0;
        }
        if(gShowingResult&&gLr2ResultScene&&
           (gResultFade.active()||width<=0||height<=0||!gBackBufferPixels)) {
            // Presenter teardown can synchronously repaint before the LR2 result is ready.
            gLr2FrameHold.draw(dc,client);
            EndPaint(window,&ps);
            return 0;
        }
        if(gShowingResult&&gLr2ResultScene&&width>0&&height>0&&gBackBufferPixels) {
            const auto now=std::chrono::steady_clock::now();
            if(gLr2ResultStart==std::chrono::steady_clock::time_point{})gLr2ResultStart=now;
            const double exitAge=gLr2ResultExitStart==std::chrono::steady_clock::time_point{}?-1.:
                std::chrono::duration<double,std::milli>(now-gLr2ResultExitStart).count();
            const double resultElapsed=std::chrono::duration<double,std::milli>(now-gLr2ResultStart).count();
            soluthm::skin::lr2::ScreenTimers resultTimers;
            resultTimers.fadeout=exitAge;
            if(gBrowseSelectedAt!=std::chrono::steady_clock::time_point{})
                resultTimers.songBar=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-gBrowseSelectedAt).count();
            resultTimers.updateScore=soluthm::skin::lr2::resultUpdateAge(gLr2ResultScene->resultInput(),resultElapsed,gLr2ResultKeyAt);
            gLr2ResultScene->setResultIr(gCourseResultShown ? nullptr : irSkinView());
            if(presentLr2Screen(*gLr2ResultScene,resultElapsed,width,height,nullptr,resultTimers)) {
                EndPaint(window,&ps);
                return 0;
            }
            reportLr2Failure(gCourseResultShown?soluthm::skin::lr2::ScreenType::CourseResult:soluthm::skin::lr2::ScreenType::Result,
                gCourseResultShown?gLr2CourseResultFile:gLr2ResultFile,L"GPU 출력 실패");
            gLr2ResultScene.reset();
            KillTimer(window,ID_LR2_RESULT_ANIMATION);
            gCompositionPresenter.reset();
            if(exitAge>=0) {
                EndPaint(window,&ps);
                showBrowseView();
                return 0;
            }
            syncNativeResultNext();
        }
        const bool lr2PlayPending=gPlaying&&gLr2PlayScene&&!gLr2GpuFailed;
        if(lr2PlayPending&&(!gBackBufferDc||!gBackBufferBitmap)) {
            gLr2FrameHold.draw(dc,client);
            EndPaint(window,&ps);
            return 0;
        }
        if((gSkinRetryPending||!gSkinApplication.active())&&!lr2PlayPending&&
           !(gLoading&&gLoadResult.playback&&waitingForLr2Play())) {
            gCompositionPresenter.reset();fillRect(dc,client,RGB(0,0,0));drawSkinFailureNotice(dc,client);skinVisibility(false);
            EndPaint(window,&ps);
            return 0;
        }
        if(gBeatorajaResultSkinDue&&gShowingResult&&!resultCovered) {
            gBeatorajaResultSkinDue=false;
            showBeatorajaResultSkin();
        }
        if(presentBeatorajaResult(width,height,resultFadeNow)) {
            EndPaint(window,&ps);
            return 0;
        }
#endif
        if (gBackBufferDc && gBackBufferBitmap) {
            bool gpuSkinPreview=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
            gpuSkinPreview=gLoading&&gLoadResult.playback&&gPlaybackLoad.preparing()&&gPlaybackJob.applied&&
                !songEntryActive()&&!waitingForLr2Play()&&gSkinApplication.playfieldPackage();
#endif
            gGpuFrame = (gPlaying||gpuSkinPreview) && gCompositionEnabled && !gGpuUnavailable;
            gCompositionPresenter.setDirectComposition(gDirectCompositionEnabled);
            gCompositionPresenter.setVsync(gTargetFps == vsyncFps);
            gCompositionPresenter.setAntialias(gNoteAntialias);
            if(gGpuFrame) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
                const bool lr2=gPlaying&&gLr2PlayScene&&!gLr2GpuFailed;
                gCompositionPresenter.setModernDrawing(lr2,!lr2&&gSkinApplication.isBeatoraja());
                bool prepared=gCompositionPresenter.prepare(window,width,height);
                if(lr2&&width>0&&height>0&&(!prepared||!gLr2PlayScene->prepare(
                    static_cast<ID2D1DeviceContext*>(gCompositionPresenter.renderTarget())))) {
                    gLr2PlayScene->releaseDevice();
                    gLr2GpuFailed=true;
                    reportLr2PlayGpuFailure(L"GPU 준비 실패");
                    gCompositionPresenter.setModernDrawing(false);
                    prepared=gCompositionPresenter.prepare(window,width,height);
                } else if(lr2&&prepared) {
                    gLr2RuntimeErrors[static_cast<std::size_t>(currentLr2PlayScreen())].clear();
                }
#else
                const bool prepared=gCompositionPresenter.prepare(window,width,height);
#endif
                if(!prepared) { gGpuFrame=false; gGpuUnavailable=true; notePresentFallback(); }
            }
            if (gGpuFrame) {
                const int limit = gTargetFps > 0 ? gTargetFps : unlimitedFpsLimit;
                gCompositionPresenter.lowLatency().request(gReflexRequested && !gPaused ? latency::Mode::Reflex : latency::Mode::Off,
                    gTargetFps == uncappedFps ? 0u : static_cast<uint32_t>((1'000'000 + limit - 1) / limit));
            }
            // Uncapped (test) keeps drawing while the queue is busy; present() then drops the frame.
            if (gGpuFrame && (gPlaying || gTargetFps == vsyncFps) && gTargetFps != uncappedFps && !gCompositionPresenter.canBeginHybridFrame()) {
                // Aligned VSync found the queue still busy: paint on the ready signal (the
                // pre-alignment behaviour) for ~0.25 s rather than waiting for the next slot.
                if (gTargetFps == vsyncFps && gVsyncReadyWake && gFramePacer.vblankAligned()) gFramePacer.suspendVblank(60);
                // Keep audio/input/judgement updates running, but avoid painting
                // CPU gear/HUD frames the compositor cannot accept yet.
                BMS_PERF_SET(presentDeferred, true);
                if (gPaused) SetTimer(window, ID_PAUSE_PRESENT_RETRY, 24, nullptr);
                gGpuFrame = false;
                EndPaint(window, &ps);
                return 0;
            }
            // After the queue check, so that only frames that could be submitted count.
            if (gPlaying && gGpuFrame && !shouldRenderGpuFrame()) {
                gGpuFrame = false;
                EndPaint(window, &ps);
                return 0;
            }
            {HUD_SCOPE(ResourceStats);recordResourceFrame(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());}
            if (!HUD_LEGACY_REFLEX()&&gPlaying && !gPaused && gGpuFrame) gCompositionPresenter.lowLatency().renderStart();
#ifdef BMS_ENABLE_SKIN_BINDINGS
            if(!prepareAppliedSkinGpu(gpuSkinPreview)&&gGpuFrame&&(gpuSkinPreview||gSkinApplication.playfieldPackage()))gGpuFrame=false;
#endif
            if (HUD_LEGACY_REFLEX()&&gPlaying&&!gPaused&&gGpuFrame) gCompositionPresenter.lowLatency().renderStart();
            if (gPlaying && gPrewarmTextPending) prewarmPlayText();
            std::optional<soluthm::skin::lr2::FrameScale> upscale;
#ifdef BMS_ENABLE_SKIN_BINDINGS
            if(gGpuFrame&&gLr2PlayScene&&!gLr2GpuFailed) {
                upscale=gLr2PlayScene->upscale(gLr2UpscaleFilter,width,height);
                if(upscale&&(!gLr2PlayScene->playLanes(upscale->width,upscale->height)||
                             !gCompositionPresenter.setFrameUpscale(*upscale,true)))upscale.reset();
            }
#endif
#ifdef BMS_ENABLE_SKIN_BINDINGS
            // A Soluthm screen takes over: an older LR2 picture must not fill a later gap.
            if(!gStartupSplash&&!gLoading&&!(gPlaying&&gLr2PlayScene&&!gLr2GpuFailed))gLr2FrameHold.clear();
#endif
            {FRAME_STAGE(GdiPaint);
            if (gPlaying) drawGameScreen(gBackBufferDc,upscale?&*upscale:nullptr);
            else if (gShowingResult) {if(!resultCovered)drawResultScreen(gBackBufferDc);} // covered: the fade fills the window
            else if (gLoading && gLoadResult.playback) drawPreparingPlayback(gBackBufferDc);
            else if (gStartupSplash) drawStartupSplash(gBackBufferDc);
            else drawBrowseScreen(gBackBufferDc);
            if(gLoading&&(songEntryActive()||waitingForLr2Play()))drawPlaybackProgress(gBackBufferDc);
            if (!resultCovered&&!gStartupSplash&&!songEntryActive()&&!(gLoading&&gLoadResult.playback&&waitingForLr2Play()))
                drawResourceUsageOverlay(gBackBufferDc);
            if (gShowingResult) drawResultFade(gBackBufferDc,resultFadeNow);
            }
            {HUD_SCOPE(FinalGdiFlush);FRAME_STAGE(GdiPaint);GdiFlush();} // Complete GDI writes before the D3D texture upload reads the DIB.
            bool pauseFrameDeferred = false;
            { BMS_PERF_SCOPE(presentMs);
                const uint64_t submittedBefore = gCompositionPresenter.submittedFrames();
                gDiagPresentStart = std::chrono::steady_clock::now();
#if defined(BMS_PERF_DIAGNOSTICS) || defined(BMS_HUD_FRAME_PROBE)
                gCompositionPresenter.setGpuTimingEnabled(true);
#else
                gCompositionPresenter.setGpuTimingEnabled(gProfileRendering || gShowResourceUsage);
#endif
                bool presented = gGpuFrame && gCompositionPresenter.present(window, gBackBufferPixels, width, height);
#ifdef BMS_ENABLE_SKIN_BINDINGS
                if(!presented&&upscale&&std::string_view(gCompositionPresenter.lastFailureStage())=="lr2-upscale-draw") {
                    notePresentFallback();
                    if(gCompositionPresenter.prepare(window,width,height)&&gLr2PlayScene->prepare(
                        static_cast<ID2D1DeviceContext*>(gCompositionPresenter.renderTarget()))) {
                        prepareAppliedSkinGpu();
                        drawGameScreen(gBackBufferDc);
                        drawResourceUsageOverlay(gBackBufferDc);
                        GdiFlush();
                        presented=gCompositionPresenter.present(window,gBackBufferPixels,width,height);
                    }
                }
#endif
                if (presented) notePresentWork();
                if (presented && gCompositionPresenter.submittedFrames() != submittedBefore) notePresentSubmitted(true);
                BMS_PERF_SET(presentDeferred, presented && gCompositionPresenter.presentationDeferred());
                pauseFrameDeferred = presented && gPaused && gCompositionPresenter.presentationDeferred();
                if (!presented) {
                    if (gGpuFrame) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
                        if(gLr2PlayScene&&!gLr2GpuFailed) {
                            gLr2PlayScene->releaseDevice();
                            gLr2GpuFailed=true;
                            reportLr2PlayGpuFailure(L"GPU 출력 실패");
                        }
#endif
                        gGpuFrame = false; gGpuUnavailable = true; notePresentFallback();
                        if(gpuSkinPreview)drawPreparingPlayback(gBackBufferDc);
                        else drawGameScreen(gBackBufferDc);
                        GdiFlush();
                    }
                    gCompositionPresenter.reset();
                    {FRAME_STAGE(GdiPaint);BitBlt(dc, 0, 0, width, height, gBackBufferDc, 0, 0, SRCCOPY);}
                    notePresentSubmitted(false);
                    frameprof::recorder.accepted(frameprof::Output::Gdi);
                    if (gPlaying && !gPaused && gTargetFps == vsyncFps) {
                        FRAME_WAIT(Output);
                        GdiFlush();
                        DwmFlush();
                    }
                }
            }
            if (pauseFrameDeferred) SetTimer(window, ID_PAUSE_PRESENT_RETRY, 24, nullptr);
            else KillTimer(window, ID_PAUSE_PRESENT_RETRY);
            gGpuFrame = false;
        } else {
            if (gPlaying) drawGameScreen(dc);
            else if (gShowingResult) { if(!resultCovered)drawResultScreen(dc); drawResultFade(dc,resultFadeNow); }
            else if (gLoading && gLoadResult.playback) drawPreparingPlayback(dc);
            else if (gStartupSplash) drawStartupSplash(dc);
            else drawBrowseScreen(dc);
        }
        EndPaint(window, &ps); return 0;
    }
    case WM_CLOSE:
        if (!gPlaying && !gRestartForProfile && lParam != soluthm::update::closeForUpdate && uiMessageBox(window, L"Soluthm를 종료하시겠습니까?", L"종료 확인", MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return 0;
        if (gLoading) gLoadCancelled = true;
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        stopWebcamCapture();
        if (gDropImportWorker.joinable()) {
            gDropImportWorker.request_stop();
            gDropImportWorker.join();
        }
        savePlayAdjustments();
        closeFrameProfiler();
        gTableRefresh.stop();saveLibraryNavigation();gSongIndexWorker.cancel();
        gScreenshot.wait(); // before GDI+ shuts down
        gHistory.stop();    // after every queued history write
        gPatternWorker.stop(); // drops what waits: its results can be worked out again
        KillTimer(window,ID_CONTROLLER_POLL);gController.reconnect(nullptr);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        finishLr2SkinWarm(true);
        unloadSkinSelection();
        gSkinPreviewRender.stop();
#endif
        settingsController().clearPending();
        gRmlSettingsPage.close();
        gRmlSettingsHost.close();
        gCompositionPresenter.onRetire=nullptr; // No picture to keep for a window that is going away.
        gRmlSongList.reset();
        gStartupSplashImage.reset();
        BufferedPaintUnInit();
        resetResultFade();
        gLoadCancelled = true;gPlaybackLoad.cancel();
        if (gLoadWorker.joinable()) gLoadWorker.join();
        if(gPlaybackJob.active){samplePlaybackLoadMemory();reportPlaybackLoad("shutdown");gPlaybackJob.releaseChart();gPlaybackJob.active=false;}
#ifdef BMS_ENABLE_SKIN_BINDINGS
        gLr2PlayScene.reset();
        gLr2DecideScene.reset();
        gLr2ResultScene.reset();
        gLr2SelectScene.reset();
        KillTimer(window,ID_LR2_RESULT_ANIMATION);
#endif
        gCompositionPresenter.reset();
        if (gPracticeStandby) savePracticeSettings();
        gAudio.stop();
        gSongPreview.shutdown();
        gSelectionAudio.shutdown();
        gBrowseBackdrop.shutdown();
        gVideoBga.reset();
    gBgaVideos.reset();gBgaSwitch.reset();
        restoreFullscreenDisplay();
        gTextRaster.clear(); gHudTextRaster.clear(); gHudMaskRaster.clear();
        gResourceTextRaster.clear();
        if (gFont) DeleteObject(gFont);
        if (gSmallFont) DeleteObject(gSmallFont);
        if (gPracticeHudFont) DeleteObject(gPracticeHudFont);
        if (gPlayNoteFont) DeleteObject(gPlayNoteFont);
        if (gListFont) DeleteObject(gListFont);
        if (gListSelectedFont) DeleteObject(gListSelectedFont);
        if (gListLevelFont) DeleteObject(gListLevelFont);
        if (gListSelectedLevelFont) DeleteObject(gListSelectedLevelFont);
        if (gBrowseTitleFont) DeleteObject(gBrowseTitleFont);
        if (gBrowseSongTitleFont) DeleteObject(gBrowseSongTitleFont);
        if (gBrowseSongInfoFont) DeleteObject(gBrowseSongInfoFont);
        if (gBrowseLevelFont) DeleteObject(gBrowseLevelFont);
        if (gBrowseRankFont) DeleteObject(gBrowseRankFont);
        if (gBrowseMetadataFont) DeleteObject(gBrowseMetadataFont);
        if (gSongRowImages) ImageList_Destroy(gSongRowImages);
        if (gHudBoldFont) DeleteObject(gHudBoldFont);
        if (gGaugeModeFont) DeleteObject(gGaugeModeFont);
        if (gComboFont) DeleteObject(gComboFont);
        if (gJudgementFont) DeleteObject(gJudgementFont);
        gEmbeddedHudFont.reset();
        if (gResultRankFont) DeleteObject(gResultRankFont);
        if (gResultScoreFont) DeleteObject(gResultScoreFont);
        if (gResultTitleFont) DeleteObject(gResultTitleFont);
        if (gResultDetailsFont) DeleteObject(gResultDetailsFont);
        if (gResultNextFont) DeleteObject(gResultNextFont);
        if (gPlayFont) DeleteObject(gPlayFont);
        if (gPlaySmallFont) DeleteObject(gPlaySmallFont);
        releaseSettingsPreviewResources();
        if (gControlBrush) DeleteObject(gControlBrush);
        if (gBackBufferDc && gBackBufferOriginalBitmap) SelectObject(gBackBufferDc, gBackBufferOriginalBitmap);
        if (gBackBufferBitmap) DeleteObject(gBackBufferBitmap);
        if (gBackBufferDc) DeleteDC(gBackBufferDc);
        if (gResultBackdropDc && gResultBackdropOriginalBitmap) SelectObject(gResultBackdropDc, gResultBackdropOriginalBitmap);
        if (gResultBackdropBitmap) DeleteObject(gResultBackdropBitmap);
        if (gResultBackdropDc) DeleteDC(gResultBackdropDc);
        if (gBgaBackplateDc && gBgaBackplateOriginalBitmap) SelectObject(gBgaBackplateDc, gBgaBackplateOriginalBitmap);
        if (gBgaBackplateBitmap) DeleteObject(gBgaBackplateBitmap);
        if (gBgaBackplateDc) DeleteDC(gBgaBackplateDc);
        for (const auto& [color, brush] : gBrushCache) { (void)color; if (brush) DeleteObject(brush); }
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
