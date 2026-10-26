std::string settingsUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(length, '\0'); WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), out.data(), length, nullptr, nullptr);
    return out;
}
void refreshAllNativeSettings() {
    if (gRmlSettingsPageActive) return;
    for (const auto& [id, value] : settingsController().snapshot()) { (void)value; refreshSettingControls(id); }
}
void syncRmlSettingsState(const std::wstring& status = L"") {
    if (!gRmlSettingsPage.window()) return;
    gRmlSettingsPage.setChecked("resource-usage", gShowResourceUsage);
    gRmlSettingsPage.setText("resource-state", gShowResourceUsage ? "켜짐" : "꺼짐");
    gRmlSettingsPage.setText("settings-status", status.empty() ? "변경사항이 자동으로 저장됩니다." : settingsUtf8(status));
}
void hideRmlSettingsPage() {
    if (gRmlSettingsPage.window()) ShowWindow(gRmlSettingsPage.window(), SW_HIDE);
    gRmlSettingsPageActive = false;
}
bool showRmlSettingsPage() {
    if (!gRmlSettingsPageEnabled || gRmlSettingsPageFailed || gNativeOtherFallback || !gSettingsWindow) return false;
    try {
        if (!gRmlSettingsPage.window()) {
            const auto root = gRmlSettingsAssetRoot.empty() ? executableFolder() / L"Assets/UI" : gRmlSettingsAssetRoot;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(root / L"settings.rcss", ec)) throw std::runtime_error("Missing settings.rcss");
            const auto changed = [](const std::string& id, const std::string& value) {
                if (id == "resource-usage") {
                    if (!postSetting(ID_RESOURCE_USAGE, value == "1" ? 1 : 0))
                        syncRmlSettingsState(L"설정 요청을 전달하지 못했습니다.");
                    return;
                }
                if (id == "settings-close") { PostMessageW(gSettingsWindow, WM_CLOSE, 0, 0); return; }
                if (id == "nav-other" && gRmlSettingsPageActive) return;
                if (id == "native-fallback") { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_FALLBACK, 1, 0); return; }
                if (id == "native-other") { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_NAVIGATE, 3, 1); return; }
                for (const auto& [name, category] : {std::pair{"nav-summary",4}, {"nav-gameplay",0}, {"nav-graphics",1}, {"nav-sound",2}, {"nav-other",3}})
                    if (id == name) { PostMessageW(gSettingsWindow, WM_RML_SETTINGS_NAVIGATE, category, 0); return; }
            };
            const auto failed = [] { if (gSettingsWindow) PostMessageW(gSettingsWindow, WM_RML_SETTINGS_FALLBACK, 0, 0); };
            if (!gRmlSettingsPage.openEmbedded(gSettingsWindow, root / L"settings.rml", changed, failed, false))
                throw std::runtime_error(settingsUtf8(gRmlSettingsPage.error()));
            if (!gRmlSettingsPage.setChecked("resource-usage", gShowResourceUsage) ||
                !gRmlSettingsPage.setText("settings-status", "변경사항이 자동으로 저장됩니다."))
                throw std::runtime_error("Settings document is missing required controls");
        }
        syncRmlSettingsState();
        gRmlSettingsPageActive = true;
        for (const auto& [control, category] : gSettingsControlCategory) { (void)category; ShowWindow(control, SW_HIDE); }
        ShowWindow(gSettingsBody, SW_HIDE);
        ShowScrollBar(gSettingsWindow, SB_VERT, FALSE);
        RECT bounds{}; GetClientRect(gSettingsWindow, &bounds);
        SetWindowPos(gRmlSettingsPage.window(), HWND_TOP, 0, 0, bounds.right, bounds.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(gRmlSettingsPage.window());
        if (IsWindowVisible(gRmlSettingsPage.window())) { SetFocus(gRmlSettingsPage.window()); gRmlSettingsPage.focus("resource-usage"); }
        return true;
    } catch (const std::exception& e) {
        gRmlSettingsPageFailed = true; gRmlSettingsPage.close(); gRmlSettingsPageActive = false;
        const std::string detail = e.what();
        setBindingStatus(L"새 설정 화면을 열 수 없어 기존 설정을 사용합니다. " + std::wstring(detail.begin(), detail.end()));
        return false;
    }
}
