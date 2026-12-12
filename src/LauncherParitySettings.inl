// Settings the launcher had and the in-game settings did not: the monitor, the LR2 BGA size, the update
// mode with an update check, and changing a song folder's path. Same keys the launcher writes, so either
// can change them. Included by SettingsWindow.inl before SettingsRmlPage.inl.

void syncRmlSettingsState(const std::wstring& status);
std::vector<std::pair<std::string,std::string>> rmlSettingsOptions(int command);

struct DisplayMonitorChoice { std::wstring device, label; bool primary{}; };
std::vector<DisplayMonitorChoice> displayMonitors() {
    std::vector<DisplayMonitorChoice> monitors;
    DISPLAY_DEVICEW device{};
    for (DWORD n = 0;; ++n) {
        device = {};
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, n, &device, 0)) break;
        if (device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
            monitors.push_back({device.DeviceName, std::wstring(device.DeviceName) + L" · " + device.DeviceString,
                (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0});
    }
    return monitors;
}
std::string parityUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(length, 0)), '\0');
    if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
    return out;
}

// An installed copy has the maintenance tool that checks for and applies updates.
bool updatesAvailableHere() {
    std::error_code error;
    return std::filesystem::is_regular_file(executableFolder() / L"install-manifest.txt", error) &&
        std::filesystem::is_regular_file(executableFolder() / L"SoluthmMaintenance.exe", error);
}
std::wstring gUpdateMessage;

// Choices that never change, set once when the page is built.
void fillLauncherParitySettings() {
    gRmlSettingsPage.setOptions("display-bga-extend", {{"0", settingsText("보통")}, {"1", settingsText("확대 (EXTEND)")}});
    gRmlSettingsPage.setOptions("update-mode", {{"0", settingsText("자동")}, {"1", settingsText("수동")}});
}

void syncLauncherParitySettings() {
    if (!gRmlSettingsPage.window()) return;
    if (gSettingsCategory == 1) { // the monitor list asks Windows, so only for the Display page
        const auto monitors = displayMonitors();
        wchar_t wanted[64]{};
        GetPrivateProfileStringW(L"Display", L"Monitor", L"", wanted, 64, gSettingsFile.c_str());
        std::vector<std::pair<std::string, std::string>> options;
        std::size_t selected = 0;
        for (std::size_t i = 0; i < monitors.size(); ++i) {
            options.emplace_back(std::to_string(i), parityUtf8(monitors[i].label) + (monitors[i].primary ? "  · " + settingsText("기본 모니터") : ""));
            if (monitors[i].primary && !wanted[0]) selected = i;
            if (monitors[i].device == wanted) selected = i;
        }
        if (options.empty()) options.emplace_back("none", settingsText("(모니터를 찾지 못함)"));
        gRmlSettingsPage.setOptions("display-monitor", options);
        gRmlSettingsPage.setValue("display-monitor", monitors.empty() ? "none" : std::to_string(selected));
        gRmlSettingsPage.setEnabled("display-monitor", !gPlaying && !gLoading && monitors.size() > 1);
    }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool extend = lr2BgaExtend();
    gRmlSettingsPage.setValue("display-bga-extend", extend ? "1" : "0");
    gRmlSettingsPage.setClass("display-bga-extend:0", "on", !extend);
    gRmlSettingsPage.setClass("display-bga-extend:1", "on", extend);
#else
    gRmlSettingsPage.setEnabled("display-bga-extend", false);
#endif
    const bool installed = updatesAvailableHere();
    wchar_t mode[16]{};
    GetPrivateProfileStringW(L"Update", L"Mode", L"", mode, 16, gSettingsFile.c_str());
    const bool automatic = std::wstring(mode) == L"auto";
    gRmlSettingsPage.setValue("update-mode", automatic ? "0" : "1");
    gRmlSettingsPage.setClass("update-mode:0", "on", automatic);
    gRmlSettingsPage.setClass("update-mode:1", "on", !automatic);
    gRmlSettingsPage.setEnabled("update-mode", installed);
    gRmlSettingsPage.setEnabled("update-check", installed && !gPlaying && !gShowingResult && !gLoading); // installing closes the game
    gRmlSettingsPage.setText("update-status", settingsText(parityUtf8(!gUpdateMessage.empty() ? gUpdateMessage :
        installed ? L"자동이면 게임을 시작할 때 새 버전을 확인합니다." : L"설치 프로그램으로 설치한 경우에만 업데이트를 확인할 수 있습니다.")));
}

// Moves the game to the chosen monitor now, keeping the screen mode.
void moveToMonitor(const std::wstring& device) {
    if (gSettingsFile.empty() || !WritePrivateProfileStringW(L"Display", L"Monitor", device.c_str(), gSettingsFile.c_str())) return;
    restoreFullscreenDisplay();
    soluthm::placeConfiguredMonitor(gWindow, gSettingsFile);
    // The new monitor may offer other sizes; a chosen size it lacks falls back to Auto, as the settings window does.
    gResolutionOptions = availableResolutions(gWindow);
    if (gResolutionConfigured && std::none_of(gResolutionOptions.begin(), gResolutionOptions.end(), [](const auto& resolution) {
            return resolution.width == gResolutionWidth && resolution.height == gResolutionHeight; })) {
        gResolutionConfigured = false;
        gResolutionWidth = gResolutionHeight = 0;
    }
    applyScreenMode(true);
    saveDisplaySettings();
    gRmlSettingsPage.setOptions("resolution", rmlSettingsOptions(ID_RESOLUTION));
}

// Starts the maintenance tool's check. If the user installs, it closes this game, waits for it to exit
// (which releases the settings gate), installs, and starts Soluthm.exe again.
void checkForUpdateNow() {
    const auto exe = executableFolder() / L"SoluthmMaintenance.exe";
    std::wstring command = L"\"" + exe.wstring() + L"\" --check --app Soluthm.exe --wait-pid " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!updatesAvailableHere() || !CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
            executableFolder().c_str(), &startup, &process)) {
        gUpdateMessage = L"업데이트 확인을 시작하지 못했습니다.";
        return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    gUpdateMessage = L"업데이트를 확인하고 있습니다. 새 버전을 설치하면 Soluthm이 닫히고 설치가 끝난 뒤 다시 열립니다.";
}

// True when the element belongs to this section.
bool handleLauncherParitySetting(const std::string& id, const std::string& value) {
    if (id == "display-monitor") {
        const auto monitors = displayMonitors();
        try {
            const auto index = std::stoul(value);
            if (index < monitors.size() && !gPlaying && !gLoading) moveToMonitor(monitors[index].device);
        } catch (...) {}
        syncRmlSettingsState(L"");
        return true;
    }
    if (id == "display-bga-extend") {
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (value == "0" || value == "1") lr2BgaExtend(value == "1");
#endif
        syncRmlSettingsState(L"");
        return true;
    }
    if (id == "update-mode") {
        if ((value == "0" || value == "1") && !gSettingsFile.empty())
            WritePrivateProfileStringW(L"Update", L"Mode", value == "1" ? L"manual" : L"auto", gSettingsFile.c_str());
        gUpdateMessage.clear();
        syncRmlSettingsState(L"");
        return true;
    }
    if (id == "update-check") { checkForUpdateNow(); syncRmlSettingsState(L""); return true; }
    if (id == "library-edit") { PostMessageW(gWindow, WM_LIBRARY_ACTION, 8, 0); return true; }
    return false;
}
