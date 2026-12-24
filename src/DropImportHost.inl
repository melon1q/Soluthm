constexpr UINT WM_DROP_IMPORT_DONE = WM_APP + 131;
constexpr UINT_PTR ID_DROP_IMPORT_NOTICE = 0xB512;
bms::drop_import::Result gDropImportResult; // read on the window thread after joining the worker
std::jthread gDropImportWorker;

bool droppedJsonSkin(const std::filesystem::path& path) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    return soluthm::skin::beatoraja::isBeatorajaSkin(path);
#else
    (void)path;
    return false;
#endif
}

bool canImportDrop() {
    return !gStartupSplash && !gPlaying && !gShowingResult && !gLoading && !gSettingsWindow && !gChartWindow;
}

void startPackageImport(HWND window, std::vector<std::filesystem::path> paths);

void openPackageImportPicker() {
    if (!canImportDrop() || gDropImportWorker.joinable()) return;
    releaseControls();
    std::vector<std::filesystem::path> paths;
    if (bms::ui::chooseSongSources(gWindow, {}, paths, true, uiText))
        startPackageImport(gWindow, std::move(paths));
}

void beginDropImport(HWND window, HDROP drop) {
    std::vector<std::filesystem::path> paths;
    const UINT count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
    if (count <= bms::drop_import::maxDropItems && canImportDrop() && !gDropImportWorker.joinable()) {
        for (UINT i = 0; i < count; ++i) {
            const UINT length = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring path(length + 1, L'\0');
            if (length && DragQueryFileW(drop, i, path.data(), length + 1) == length) {
                path.resize(length);
                paths.emplace_back(std::move(path));
            }
        }
    }
    DragFinish(drop);
    if (count > bms::drop_import::maxDropItems) {
        setStatus(L"한 번에 최대 128개 항목을 가져올 수 있습니다.");
        return;
    }
    startPackageImport(window, std::move(paths));
}

void startPackageImport(HWND window, std::vector<std::filesystem::path> paths) {
    if (paths.size() > bms::drop_import::maxDropItems) {
        setStatus(L"한 번에 최대 128개 항목을 가져올 수 있습니다.");
        return;
    }
    if (paths.empty()) {
        if (gDropImportWorker.joinable()) setStatus(L"이전 가져오기가 아직 진행 중입니다.");
        else if (!canImportDrop()) setStatus(L"곡 선택 화면에서 곡 또는 스킨을 드롭하세요.");
        return;
    }
    setStatus(L"곡과 스킨을 가져오는 중입니다...");
    try {
        gDropImportWorker = std::jthread([paths = std::move(paths), install = executableFolder(), window](std::stop_token stop) {
            try {
                gDropImportResult = bms::drop_import::run(paths, install, droppedJsonSkin, stop);
            } catch (const std::exception&) {
                gDropImportResult.errors.push_back(L"가져오기를 완료할 수 없습니다.");
            }
            PostMessageW(window, WM_DROP_IMPORT_DONE, 0, 0);
        });
    } catch (const std::system_error&) {
        setStatus(L"가져오기 작업을 시작할 수 없습니다.");
    }
}

void finishDropImport(HWND window) {
    if (!canImportDrop()) {
        SetTimer(window, ID_DROP_IMPORT_NOTICE, 250, nullptr);
        return;
    }
    KillTimer(window, ID_DROP_IMPORT_NOTICE);
    if (!gDropImportWorker.joinable()) return;
    gDropImportWorker.join();
    auto result = std::exchange(gDropImportResult, {});
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (result.skins) gLr2SkinsScanned = false;
#endif
    if (result.songs) {
        const auto songs = bms::libraryResolvedPath(executableFolder() / L"Songs");
        if (std::none_of(gLibrarySources.roots.begin(), gLibrarySources.roots.end(),
                [&](const auto& root) { return bms::libraryContains(root, songs); }) && gLibrarySources.add(songs)) {
            if (!gLibrarySources.save()) result.errors.push_back(L"곡 폴더 등록을 설정 파일에 저장하지 못했습니다.");
            gSongFolders.configure(gLibrarySources.navigationRoots(), gLibrarySources.originalFolders);
        }
        startLibraryValidation();
    }
    std::wstring message = uiFormat(L"Songs에 곡 패키지 {0}개, Theme에 스킨 패키지 {1}개를 가져왔습니다.", result.songs, result.skins);
    const auto shown = std::min<size_t>(8, result.errors.size());
    for (size_t i = 0; i < shown; ++i) {
        const auto& error = result.errors[i];
        const auto reason = error.rfind(L" — "); // after a file name, which stays as it is
        message += L"\n" + (reason == std::wstring::npos ? uiText(error) : error.substr(0, reason + 3) + uiText(error.substr(reason + 3)));
    }
    if (shown < result.errors.size()) message += uiFormat(L"\n그 외 {0}개 오류", result.errors.size() - shown);
    MessageBoxW(window, message.c_str(), uiText(L"곡 · 스킨 가져오기").c_str(), MB_OK | (result.errors.empty() ? MB_ICONINFORMATION : MB_ICONWARNING));
}
