// Key config screen: black, key modes on the left (like the skin select screen) and one row per lane with
// its keyboard key and controller button in red. Click a red text (or press Enter on a row), then press a
// keyboard key or a controller button: the lane is mapped to it and saved at once. Opened by the LR2 select
// skin's KEY CONFIG button (13). Keyboard keys are per mode (KeyProfiles); controller buttons are one set
// shared by every mode (controller::Config), so a button changed here shows in the other modes too.
// With a key config skin (screen type 8) that skin is shown instead (an LR2 skin draws its own inputs, a
// beatoraja skin gets this list drawn over it); see the end of this file.
// Included by SettingsWindow.inl after SkinSelectScreen.inl.

constexpr int keyConfigRowSlots = 28; // slot rows in keyconfig.rml
constexpr UINT_PTR keyConfigPollTimer = 1;

bool gLr2KeyConfigOpen{};          // the chosen key config skin (screen type 8) covers the select screen
bms::ui::RmlSettingsHost gKeyConfigPage;
HWND gKeyConfigWindow{};
int gKeyConfigMode = 1;        // KeyProfiles index: 0 5K, 1 7K, 2 9K, 3 10K, 4 14K, 5 24K, 6 4K, 7 6K, 8 8K
int gKeyConfigRow = 0;         // focused row (screen order)
int gKeyConfigListening = -1;  // row waiting for a key or button, or -1
bool gKeyConfigAwaitRelease = false;
bool gKeyConfigConnected = false;
std::wstring gKeyConfigStatus;
bms::controller::Sample gKeyConfigBaseline; // controller state when listening began: only new presses count

std::string keyConfigUtf8(const std::wstring& text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(0, size)), '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// The screen's own text, and a message with a lane name in it, in the settings window's language.
std::wstring keyConfigText(const std::wstring& korean) { return playerWide(settingsStatusText(keyConfigUtf8(korean))); }

// The controller slot (DP numbering: 0 1P scratch, 1-7 1P keys, 8 2P scratch, 9-15 2P keys) a profile slot
// uses; see controllerSlotLane. -1 when the mode has none there.
int keyConfigControllerSlot(int mode, int slot) {
    if (mode == 5) return -1; // 24KEY is keyboard only
    if (mode == 2) return slot < 7 ? slot + 1 : slot < 9 ? slot + 2 : -1; // PMS: 1P keys 1-7, then 2P keys 1-2
    if (mode == 3) return slot < 6 ? slot : slot < 12 ? slot + 2 : -1;    // 10K: 2P starts at controller slot 8
    if (mode >= 6) { // 4K, 6K, 8K
        const auto chart = mode == 6 ? bms::ChartMode::FourKey : mode == 7 ? bms::ChartMode::SixKey : bms::ChartMode::EightKey;
        for (int at = 0; at < 8; ++at) if (bms::controllerSlotLane(chart, at) == slot) return at;
        return -1;
    }
    return slot < bms::KeyProfiles::counts[mode] ? slot : -1;
}
int* keyConfigControllerField(bms::controller::Config& config, int controllerSlot) {
    if (controllerSlot == 0) return &config.scratchCw;
    if (controllerSlot >= 1 && controllerSlot <= 7) return &config.keys[static_cast<std::size_t>(controllerSlot - 1)];
    if (controllerSlot == 8) return &config.scratch2pCw;
    if (controllerSlot >= 9 && controllerSlot <= 15) return &config.keys2p[static_cast<std::size_t>(controllerSlot - 9)];
    return nullptr;
}
// Rows: the mode's lanes in screen order, one for each side's second scratch key, then START and SELECT
// (their keyboard keys are Q and W; only the controller button can be changed).
int keyConfigLaneRows(int mode) {
    return bms::KeyProfiles::counts[mode] + (bms::KeyProfiles::scratchSlot(mode, 0) >= 0) + (bms::KeyProfiles::scratchSlot(mode, 1) >= 0);
}
int keyConfigRows(int mode) { return keyConfigLaneRows(mode) + 2; }
// 0 START, 1 SELECT, -1 any other row.
int keyConfigSystemRow(int mode, int row) { return row >= keyConfigLaneRows(mode) ? row - keyConfigLaneRows(mode) : -1; }
// The side whose second scratch key a row holds, or -1 for a lane row.
int keyConfigScratchSide(int mode, int row) {
    return row < bms::KeyProfiles::counts[mode] || row >= keyConfigLaneRows(mode) ? -1 : row - bms::KeyProfiles::counts[mode];
}
UINT& keyConfigRowKey(int mode, int row) {
    static std::array<UINT, 2> fixed{'Q', 'W'};
    if (const int system = keyConfigSystemRow(mode, row); system >= 0) return fixed[static_cast<std::size_t>(system)];
    const int side = keyConfigScratchSide(mode, row);
    if (side >= 0) return gKeyProfiles.scratchB[static_cast<std::size_t>(mode)][static_cast<std::size_t>(side)];
    return gKeyProfiles.keys[static_cast<std::size_t>(mode)][static_cast<std::size_t>(bms::keyProfileCaptureSlot(mode, row))];
}
std::wstring keyConfigRowName(int mode, int row) {
    if (const int system = keyConfigSystemRow(mode, row); system >= 0) return system ? L"SELECT" : L"START";
    const int side = keyConfigScratchSide(mode, row);
    if (side < 0) return keyConfigText(bms::keyProfileSlotName(mode, bms::keyProfileCaptureSlot(mode, row)));
    return keyConfigText(bms::keyProfileSlotName(mode, bms::KeyProfiles::scratchSlot(mode, side))) + L" B";
}
// The controller field a row maps. A scratch's two rows are its two turning directions.
int* keyConfigRowControllerField(bms::controller::Config& config, int mode, int row) {
    if (const int system = keyConfigSystemRow(mode, row); system >= 0) return system ? &config.select : &config.menu;
    const int side = keyConfigScratchSide(mode, row);
    if (side >= 0) return side ? &config.scratch2pCcw : &config.scratchCcw;
    return keyConfigControllerField(config, keyConfigControllerSlot(mode, bms::keyProfileCaptureSlot(mode, row)));
}
std::wstring keyConfigControllerText(int mode, int row) {
    auto& config = gController.config;
    const int* field = keyConfigRowControllerField(config, mode, row);
    if (!field) return L"-";
    std::wstring text;
    if (*field >= 0) text = L"BUTTON " + std::to_wstring(*field + 1);
    if (field == &config.scratchCw && config.axis >= 0 && config.mode > 0) {
        constexpr const wchar_t* axes[]{L"X", L"Y", L"Z", L"Rx", L"Ry", L"Rz", L"S1", L"S2"};
        text += (text.empty() ? L"" : L" + ") + std::wstring(L"AXIS ") + axes[std::clamp(config.axis, 0, 7)];
    }
    return text.empty() ? L"---" : text;
}

std::wstring keyConfigDeviceText() {
    auto text = keyConfigText(gKeyConfigConnected ? L"컨트롤러: 연결됨" : L"컨트롤러: 연결된 장치 없음 (키보드만 지정할 수 있습니다)");
    if (gKeyConfigConnected && !gController.config.enabled) text += L" · " + keyConfigText(L"버튼을 지정하면 컨트롤러 입력이 켜집니다");
    return text;
}

void syncKeyConfig() {
    if (!gKeyConfigPage.window()) return;
    for (int mode = 0; mode < bms::KeyProfiles::profileCount; ++mode) gKeyConfigPage.setClass("mode-" + std::to_string(mode), "selected", mode == gKeyConfigMode);
    const int count = keyConfigRows(gKeyConfigMode);
    gKeyConfigRow = std::clamp(gKeyConfigRow, 0, count - 1);
    for (int row = 0; row < keyConfigRowSlots; ++row) {
        const auto id = "slot-" + std::to_string(row);
        const bool shown = row < count;
        gKeyConfigPage.setVisible(id, shown);
        if (!shown) continue;
        const bool listening = row == gKeyConfigListening;
        const UINT key = keyConfigRowKey(gKeyConfigMode, row);
        const auto pad = keyConfigControllerText(gKeyConfigMode, row);
        gKeyConfigPage.setText(id + "-label", keyConfigUtf8(keyConfigRowName(gKeyConfigMode, row)));
        gKeyConfigPage.setText(id + "-key", keyConfigUtf8(listening ? keyConfigText(L"입력 대기") : key ? keyName(key) : std::wstring(L"---")));
        gKeyConfigPage.setText(id + "-pad", keyConfigUtf8(listening ? L"..." : pad));
        gKeyConfigPage.setClass(id + "-key", "listening", listening);
        gKeyConfigPage.setClass(id + "-pad", "listening", listening);
        gKeyConfigPage.setClass(id + "-pad", "unset", pad == L"---" || pad == L"-");
        gKeyConfigPage.setClass(id, "focused", row == gKeyConfigRow);
    }
    gKeyConfigPage.scrollIntoView("slot-" + std::to_string(gKeyConfigRow));
    gKeyConfigPage.setText("device", keyConfigUtf8(keyConfigDeviceText()));
    gKeyConfigPage.setText("status", keyConfigUtf8(keyConfigText(gKeyConfigStatus)));
}

// Keys go to the popup itself while listening, so the page never turns them into navigation.
void keyConfigListen(int row) {
    if (row < 0 || row >= keyConfigRows(gKeyConfigMode)) return;
    gKeyConfigRow = row;
    gKeyConfigListening = row;
    gKeyConfigAwaitRelease = false;
    gKeyConfigBaseline = gController.poll(false, [](const bms::controller::State&) {}, true);
    gKeyConfigStatus.clear();
    if (gKeyConfigWindow) SetFocus(gKeyConfigWindow);
    syncKeyConfig();
}
void keyConfigStopListening(const std::wstring& status) {
    gKeyConfigListening = -1;
    gKeyConfigStatus = status;
    if (gKeyConfigPage.window()) SetFocus(gKeyConfigPage.window());
    syncKeyConfig();
}

// Binds a keyboard key to one row of a profile and saves it. False with why not: nothing changed.
bool keyConfigBindKey(int mode, int row, UINT key, std::wstring& status) {
    status.clear();
    if (keyConfigSystemRow(mode, row) >= 0) {
        status = L"START는 Q, SELECT는 W 키로 고정입니다. 컨트롤러 버튼만 지정할 수 있습니다.";
        return false;
    }
    if (reservedBinding(key)) {
        status = L"Enter, Esc, 방향키, F1~F12, 숫자, Q, W, Alt, Windows 키는 지정할 수 없습니다.";
        return false;
    }
    UINT& target = keyConfigRowKey(mode, row);
    // A key another row of this mode had moves there in exchange, so every lane keeps a distinct key.
    for (int i = 0; i < keyConfigRows(mode); ++i) {
        UINT& other = keyConfigRowKey(mode, i);
        if (&other == &target || other != key) continue;
        if (!target && keyConfigScratchSide(mode, i) < 0) {
            status = L"이미 다른 레인에 지정한 키입니다.";
            return false;
        }
        other = target;
    }
    target = key;
    bool saved = true;
    if (mode == 1) {
        std::array<UINT, 8> seven{};
        std::copy_n(gKeyProfiles.keys[1].begin(), 8, seven.begin());
        saved = applyLaneKeys(seven); // also keeps the older [KeyBindings] section in step
    } else gKeyProfiles.save(gSettingsFile, mode);
    if (!saved) status = L"키 배치를 저장하지 못했습니다.";
    return true;
}

// Maps a controller button, or with axis >= 0 the turntable axis, to one row and saves it.
bool keyConfigBindController(int mode, int row, int button, int axis, std::wstring& status) {
    status.clear();
    auto& config = gController.config;
    int* field = keyConfigRowControllerField(config, mode, row);
    if (!field) { status = L"이 레인에는 컨트롤러 버튼을 지정할 수 없습니다."; return false; }
    if (axis >= 0) {
        config.axis = axis;
        if (config.mode == 0) config.mode = 1; // a turntable axis
    } else {
        // A button another lane had moves there in exchange.
        std::array<int*, 20> fields{&config.scratchCw, &config.scratchCcw, &config.scratch2pCw, &config.scratch2pCcw, &config.menu, &config.select};
        for (std::size_t i = 0; i < 7; ++i) { fields[6 + i] = &config.keys[i]; fields[13 + i] = &config.keys2p[i]; }
        for (int* other : fields) if (other != field && *other == button) *other = *field;
        *field = button;
    }
    config.enabled = true;
    if (!gController.save(gSettingsFile.wstring())) status = L"컨트롤러 설정을 저장하지 못했습니다.";
    return true;
}

void keyConfigAssignKey(UINT key) {
    if (gKeyConfigListening < 0) return;
    std::wstring status;
    if (!keyConfigBindKey(gKeyConfigMode, gKeyConfigListening, key, status)) {
        gKeyConfigStatus = status;
        syncKeyConfig();
        return;
    }
    keyConfigStopListening(status);
}

void keyConfigAssignController(int button, int axis) {
    if (gKeyConfigListening < 0) return;
    std::wstring status;
    keyConfigBindController(gKeyConfigMode, gKeyConfigListening, button, axis, status);
    keyConfigStopListening(status);
}

// Whether a row takes a turned turntable: the 1P scratch's first direction.
bool keyConfigTakesAxis(int mode, int row) {
    return keyConfigSystemRow(mode, row) < 0 && keyConfigScratchSide(mode, row) < 0 &&
        keyConfigControllerSlot(mode, bms::keyProfileCaptureSlot(mode, row)) == 0;
}
// A button pressed since the baseline as {button, -1}, or a turned turntable as {-1, axis}. What is
// returned joins the baseline, so holding it does not count again.
std::optional<std::pair<int, int>> keyConfigNewPress(const bms::controller::Sample& sample,
                                                     bms::controller::Sample& baseline, bool turntable) {
    if (!sample.connected) return std::nullopt;
    if (!baseline.connected) { baseline = sample; return std::nullopt; }
    for (int button = 0; button < 128; ++button)
        if (sample.buttons[static_cast<std::size_t>(button)] && !baseline.buttons[static_cast<std::size_t>(button)]) {
            baseline.buttons[static_cast<std::size_t>(button)] = true;
            return std::pair{button, -1};
        }
    for (int button = 0; button < 128; ++button) // released buttons may be pressed again
        if (!sample.buttons[static_cast<std::size_t>(button)]) baseline.buttons[static_cast<std::size_t>(button)] = false;
    if (turntable)
        for (int axis = 0; axis < 8; ++axis)
            if (std::abs(sample.axes[static_cast<std::size_t>(axis)] - baseline.axes[static_cast<std::size_t>(axis)]) > 12000) {
                baseline.axes = sample.axes;
                return std::pair{-1, axis};
            }
    return std::nullopt;
}

// Polled while the screen is open: the device's connection, and a new button press (or a turned
// turntable for the 1P scratch) while listening.
void keyConfigPoll() {
    const auto sample = gController.poll(false, [](const bms::controller::State&) {}, true);
    if (sample.connected != gKeyConfigConnected) { gKeyConfigConnected = sample.connected; syncKeyConfig(); }
    if (gKeyConfigListening < 0) return;
    if (const auto press = keyConfigNewPress(sample, gKeyConfigBaseline, keyConfigTakesAxis(gKeyConfigMode, gKeyConfigListening)))
        keyConfigAssignController(press->first, press->second);
}

void keyConfigSetMode(int mode) {
    gKeyConfigMode = std::clamp(mode, 0, bms::KeyProfiles::profileCount - 1);
    gKeyConfigRow = 0;
    gKeyConfigListening = -1;
    gKeyConfigStatus.clear();
    syncKeyConfig();
}

void keyConfigChanged(const std::string& id, const std::string&) {
    if (id.starts_with("mode-")) {
        try { keyConfigSetMode(std::stoi(id.substr(5))); } catch (...) {}
    } else if (id.starts_with("slot-")) {
        int row = -1;
        try { row = std::stoi(id.substr(5)); } catch (...) { return; }
        if (id.ends_with("-key") || id.ends_with("-pad")) keyConfigListen(row);
        else { gKeyConfigRow = row; gKeyConfigListening = -1; syncKeyConfig(); }
    }
}

constexpr std::array<int, bms::KeyProfiles::profileCount> keyConfigModeOrder{1, 4, 0, 3, 2, 6, 7, 8, 5}; // the order the modes are listed in

// Keys the page forwards (not listening): ↑↓ move, Enter maps, PageUp/PageDown change the mode.
void keyConfigNavigate(WPARAM key) {
    const auto& order = keyConfigModeOrder;
    constexpr int modes = bms::KeyProfiles::profileCount;
    int at = 0;
    for (int i = 0; i < modes; ++i) if (order[i] == gKeyConfigMode) at = i;
    switch (key) {
    case VK_UP: gKeyConfigRow = std::max(0, gKeyConfigRow - 1); syncKeyConfig(); break;
    case VK_DOWN: gKeyConfigRow = std::min(keyConfigRows(gKeyConfigMode) - 1, gKeyConfigRow + 1); syncKeyConfig(); break;
    case VK_RETURN: keyConfigListen(gKeyConfigRow); break;
    case VK_PRIOR: case VK_NEXT: keyConfigSetMode(order[(at + modes + (key == VK_NEXT ? 1 : -1)) % modes]); break;
    }
}

LRESULT CALLBACK keyConfigWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_SIZE:
        if (gKeyConfigPage.window()) MoveWindow(gKeyConfigPage.window(), 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
        return 0;
    case WM_KEYDOWN:
        if (gKeyConfigListening < 0) { if (wParam == VK_ESCAPE) DestroyWindow(window); else keyConfigNavigate(wParam); return 0; }
        if (wParam == VK_ESCAPE) { keyConfigStopListening(L"취소했습니다."); return 0; }
        if ((lParam & (1LL << 30)) == 0) keyConfigAssignKey(normalizedKey(wParam, lParam));
        return 0;
    case WM_SYSKEYDOWN:
        if (gKeyConfigListening >= 0) { gKeyConfigStatus = L"Alt 키와 Alt 조합은 지정할 수 없습니다."; syncKeyConfig(); return 0; }
        break;
    case WM_TIMER:
        if (wParam == keyConfigPollTimer) keyConfigPoll();
        return 0;
    case WM_CLOSE: DestroyWindow(window); return 0;
    case WM_DESTROY:
        KillTimer(window, keyConfigPollTimer);
        gKeyConfigPage.close();
        gKeyConfigWindow = nullptr;
        gKeyConfigListening = -1;
        gController.reconnect(gWindow); // back to the game window, which owns the device in play
        gControllerConfiguring = false;
        restartControllerPolling();
        if (IsWindow(gWindow)) { SetForegroundWindow(gWindow); SetFocus(gList ? gList : gWindow); }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool keyConfigCapturesKey(UINT message) {
    return gKeyConfigListening >= 0 && (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN ||
        message == WM_SYSKEYUP || message == WM_CHAR || message == WM_SYSCHAR || message == WM_DEADCHAR);
}
// The popup or the RmlUi page inside it: the main loop hands their messages straight to them.
bool keyConfigOwns(HWND window) {
    return gKeyConfigWindow && window && (window == gKeyConfigWindow || IsChild(gKeyConfigWindow, window));
}

// A popup over the game window, the size of its client area. Without RmlUi the settings window opens instead.
void openKeyConfigPopup() {
    if (gPlaying || gLoading || gShowingResult) return;
    if (gKeyConfigWindow) { SetForegroundWindow(gKeyConfigWindow); return; }
    releaseControls(); // the popup takes the keyboard
    static bool registered = false;
    if (!registered) {
        WNDCLASSW type{};
        type.lpfnWndProc = keyConfigWindowProc; type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"BmsPlayerKeyConfigWindow"; type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        registered = RegisterClassW(&type) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{0, 0};
    ClientToScreen(gWindow, &origin);
    gKeyConfigWindow = CreateWindowExW(0, L"BmsPlayerKeyConfigWindow", L"KEY CONFIG", WS_POPUP | WS_CLIPCHILDREN,
        origin.x, origin.y, client.right, client.bottom, gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!gKeyConfigWindow) return;
    const auto document = (gRmlSettingsAssetRoot.empty() ? executableFolder() / L"Assets/UI" : gRmlSettingsAssetRoot) / L"keyconfig.rml";
    if (!gKeyConfigPage.openEmbedded(gKeyConfigWindow, document, keyConfigChanged, {}, true)) {
        DestroyWindow(gKeyConfigWindow);
        openSettings();
        return;
    }
    gKeyConfigPage.translateDocument(settingsText);
    gKeyConfigPage.setClass("shell","light",gLightUi);
    gKeyConfigPage.forwardKeys({VK_UP, VK_DOWN, VK_RETURN, VK_PRIOR, VK_NEXT});
    // The controller is read here (the game's own polling pauses), owned by this window while it is in front.
    gControllerConfiguring = true;
    gController.initialize(gKeyConfigWindow);
    gController.reconnect(gKeyConfigWindow);
    gKeyConfigConnected = false;
    SetTimer(gKeyConfigWindow, keyConfigPollTimer, 16, nullptr);
    gKeyConfigMode = std::clamp(gBindingMode, 0, bms::KeyProfiles::profileCount - 1); gKeyConfigRow = 0; gKeyConfigListening = -1; gKeyConfigStatus.clear();
    ShowWindow(gKeyConfigWindow, SW_SHOW);
    SetFocus(gKeyConfigPage.window());
    syncKeyConfig();
}

// ---- the skin's own key config screen (screen type 8) ------------------------------------------------
// As in LR2: click an input (or step through them on the name display), then press a key or a controller
// button to bind it. Delete empties the chosen binding slot, Esc or a right click leaves, and F12 swaps the
// skin for Soluthm's own screen. F3 takes back what was changed since the
// screen opened, F2 puts the shown mode's keyboard keys back to the defaults. Slot 0 (button 150) is the keyboard key, slot 1 the controller; the rest
// are empty. LR2 keeps one binding for single and double play, so a 1P input is written to both of
// Soluthm's profiles (7K and 14K, 5K and 10K) and a 2P input to the double one.
#ifdef BMS_ENABLE_SKIN_BINDINGS
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2KeyConfigScene;
std::chrono::steady_clock::time_point gLr2KeyConfigShownAt, gLr2KeyConfigClosingAt;
int gLr2KeyConfigMode = 7, gLr2KeyConfigInput = 0, gLr2KeyConfigSlot = 0;
std::wstring gLr2KeyConfigNote; // why the last press was not taken, shown in the third slot
bms::controller::Sample gLr2KeyConfigBaseline;
// What every binding was when the screen opened (F3).
struct Lr2KeyConfigSnapshot {
    decltype(bms::KeyProfiles::keys) keys{};
    decltype(bms::KeyProfiles::scratchB) scratchB{};
    bms::controller::Config controller;
} gLr2KeyConfigSnapshot;

// A beatoraja key config skin (type 8). beatoraja draws its key list itself over the skin (its default one is
// empty), so the list is Soluthm's, on the popup's mode, row and listening state.
soluthm::skin::SkinApplication gBeatorajaKeyConfigSkin;
soluthm::skin::SkinDataProvider gBeatorajaKeyConfigData;
std::filesystem::path gBeatorajaKeyConfigSource;
std::filesystem::path gBeatorajaKeyConfigFailed; // loaded but could not be drawn: Soluthm's own screen instead
bool gBeatorajaKeyConfigShown{};
int gBeatorajaKeyConfigColumn = 0;       // 0 keyboard, 1 controller: the binding Delete empties
D2D1_SIZE_F gBeatorajaKeyConfigSize{};   // of the last frame, for hit testing

// Empties one binding of a row (column 0 keyboard, 1 controller). A lane always keeps a key, so only a
// scratch's second key and the controller can be emptied.
enum class KeyConfigUnbind { Done, KeepsKey, Nothing, SaveFailed };
KeyConfigUnbind keyConfigUnbind(int mode, int row, int column) {
    if (column == 0) {
        if (keyConfigScratchSide(mode, row) < 0) return KeyConfigUnbind::KeepsKey;
        keyConfigRowKey(mode, row) = 0;
        gKeyProfiles.save(gSettingsFile, mode);
        return KeyConfigUnbind::Done;
    }
    auto& config = gController.config;
    int* field = keyConfigRowControllerField(config, mode, row);
    if (!field) return KeyConfigUnbind::Nothing;
    *field = -1;
    if (field == &config.scratchCw) config.axis = -1;
    return gController.save(gSettingsFile.wstring()) ? KeyConfigUnbind::Done : KeyConfigUnbind::SaveFailed;
}
// Restores the bindings from when the screen opened. False when they could not be saved.
bool keyConfigRevert() {
    gKeyProfiles.keys = gLr2KeyConfigSnapshot.keys;
    gKeyProfiles.scratchB = gLr2KeyConfigSnapshot.scratchB;
    std::array<UINT, 8> seven{};
    std::copy_n(gKeyProfiles.keys[1].begin(), 8, seven.begin());
    const bool saved = applyLaneKeys(seven);
    for (int mode = 0; mode < bms::KeyProfiles::profileCount; ++mode) if (mode != 1) gKeyProfiles.save(gSettingsFile, mode);
    gController.config = gLr2KeyConfigSnapshot.controller;
    return gController.save(gSettingsFile.wstring()) && saved;
}

struct Lr2KeyTarget { int mode{}, row{}; };
int keyConfigSlotRow(int mode, int slot) {
    for (int row = 0; row < bms::KeyProfiles::counts[mode]; ++row)
        if (bms::keyProfileCaptureSlot(mode, row) == slot) return row;
    return -1;
}
// The profile rows an LR2 input stands for, the one that is displayed first.
std::vector<Lr2KeyTarget> lr2KeyTargets(int skinMode, int input) {
    if (!input) return {};
    const int side = input >= 120 ? 1 : 0;
    const int number = input - (side ? 120 : 100); // 1-9 keys, 10 scratch left, 11 right, 12 START, 13 SELECT
    const int single = skinMode == 9 ? 2 : skinMode == 7 ? 1 : 0, twin = skinMode == 7 ? 4 : 3;
    if (number >= 12) return {{single, keyConfigLaneRows(single) + number - 12}};
    if (skinMode == 9) return {{2, keyConfigSlotRow(2, number - 1)}};
    std::vector<Lr2KeyTarget> targets;
    const auto add = [&](int mode) {
        const int first = side ? bms::KeyProfiles::scratchSlot(mode, 1) : 0;
        const int row = number == 11 ? bms::KeyProfiles::counts[mode] + side
                                     : keyConfigSlotRow(mode, first + (number <= 9 ? number : 0));
        if (row >= 0) targets.push_back({mode, row});
    };
    if (!side) add(single);
    add(twin);
    return targets;
}
void lr2KeyConfigTexts(std::array<std::wstring, 10>& texts) {
    const auto targets = lr2KeyTargets(gLr2KeyConfigMode, gLr2KeyConfigInput);
    if (targets.empty()) return;
    const auto name = [](const Lr2KeyTarget& target) {
        const UINT key = keyConfigRowKey(target.mode, target.row);
        return key ? keyName(key) : std::wstring(L"---");
    };
    texts[0] = L"KEY " + name(targets.front());
    // The popup can give the double play profile its own key; say so instead of hiding it.
    if (targets.size() > 1 && name(targets[1]) != name(targets.front())) texts[0] += L" (DP " + name(targets[1]) + L")";
    texts[1] = L"PAD " + keyConfigControllerText(targets.front().mode, targets.front().row);
    texts[2] = gLr2KeyConfigNote;
}
void lr2KeyConfigSelect(int input) {
    gLr2KeyConfigInput = input;
    gLr2KeyConfigNote.clear();
    // Buttons already held do not count.
    gLr2KeyConfigBaseline = gController.poll(false, [](const bms::controller::State&) {}, true);
}
void lr2KeyConfigAssignKey(UINT key) {
    gLr2KeyConfigNote.clear();
    for (const auto& target : lr2KeyTargets(gLr2KeyConfigMode, gLr2KeyConfigInput)) {
        std::wstring status;
        const bool bound = keyConfigBindKey(target.mode, target.row, key, status);
        if (!status.empty()) gLr2KeyConfigNote = bound ? L"SAVE FAILED" : L"NOT ALLOWED";
        if (!bound) break;
        triggerSystemSound(bms::SystemSound::OptionChange);
    }
}
// Delete. A lane always keeps a key, so only a scratch's second key and the controller can be emptied.
void lr2KeyConfigUnbind() {
    gLr2KeyConfigNote.clear();
    const auto targets = lr2KeyTargets(gLr2KeyConfigMode, gLr2KeyConfigInput);
    if (targets.empty() || gLr2KeyConfigSlot > 1) return;
    for (const auto& target : targets) {
        const auto result = keyConfigUnbind(target.mode, target.row, gLr2KeyConfigSlot);
        if (result == KeyConfigUnbind::KeepsKey) gLr2KeyConfigNote = L"CAN'T BE EMPTY";
        else if (result == KeyConfigUnbind::SaveFailed) gLr2KeyConfigNote = L"SAVE FAILED";
        if (result != KeyConfigUnbind::Done) return;
        if (gLr2KeyConfigSlot == 1) break; // one controller field serves single and double play
    }
    triggerSystemSound(bms::SystemSound::OptionChange);
}
void lr2KeyConfigRevert() {
    gLr2KeyConfigNote.clear();
    if (!keyConfigRevert()) { gLr2KeyConfigNote = L"SAVE FAILED"; return; }
    triggerSystemSound(bms::SystemSound::OptionChange);
}
// F2. The controller buttons are shared by every mode, so they stay.
void lr2KeyConfigDefaults() {
    gLr2KeyConfigNote.clear();
    if (gLr2KeyConfigMode == 9) resetLaneKeys(2);
    else for (const int mode : {gLr2KeyConfigMode == 7 ? 1 : 0, gLr2KeyConfigMode == 7 ? 4 : 3}) resetLaneKeys(mode);
    triggerSystemSound(bms::SystemSound::OptionChange);
}
void lr2KeyConfigPoll() {
    const auto targets = lr2KeyTargets(gLr2KeyConfigMode, gLr2KeyConfigInput);
    if (targets.empty()) return;
    const auto sample = gController.poll(false, [](const bms::controller::State&) {}, true);
    const auto press = keyConfigNewPress(sample, gLr2KeyConfigBaseline,
        keyConfigTakesAxis(targets.front().mode, targets.front().row));
    if (!press) return;
    // One controller field serves a side in single and double play, so the first target is enough.
    std::wstring status;
    const bool bound = keyConfigBindController(targets.front().mode, targets.front().row, press->first, press->second, status);
    gLr2KeyConfigNote = status.empty() ? L"" : bound ? L"SAVE FAILED" : L"NOT ALLOWED";
    if (bound) triggerSystemSound(bms::SystemSound::OptionChange);
}

bool lr2KeyConfigShowing() { return gLr2KeyConfigOpen; }
bool lr2KeyConfigHasCursor() { return gLr2KeyConfigScene && gLr2KeyConfigScene->hasMouseCursor(); }
void dropLr2KeyConfig() {
    if (!gLr2KeyConfigOpen) return;
    gLr2KeyConfigOpen = false;
    gLr2KeyConfigScene.reset();
    gBeatorajaKeyConfigShown = false;
    gBeatorajaKeyConfigSkin.clear(); // loaded again on the next open, so changed skin options apply
    gBeatorajaKeyConfigSource.clear();
    gKeyConfigListening = -1;
    gController.reconnect(gWindow);
    gControllerConfiguring = false;
    restartControllerPolling();
    InvalidateRect(gWindow, nullptr, FALSE);
}
// What both skin screens do once their skin is loaded.
void beginSkinKeyConfig() {
    releaseControls();
    gLr2KeyConfigOpen = true;
    gLr2KeyConfigShownAt = std::chrono::steady_clock::now();
    gLr2KeyConfigClosingAt = {};
    gLr2KeyConfigSnapshot = {gKeyProfiles.keys, gKeyProfiles.scratchB, gController.config};
    // The controller is read here; the game's own polling pauses until the screen is dropped.
    gControllerConfiguring = true;
    gController.initialize(gWindow);
    gController.reconnect(gWindow);
    InvalidateRect(gWindow, nullptr, FALSE);
}
bool openBeatorajaKeyConfig() {
    using soluthm::skin::ScreenKind;
    if (sameSkinPath(gBeatorajaKeyConfigFailed, gLr2KeyConfigFile)) return false;
    syncBeatorajaSlotSkin(gBeatorajaKeyConfigSkin, gBeatorajaKeyConfigSource, gLr2KeyConfigFile, ScreenKind::Select,
        "key config");
    if (!gBeatorajaKeyConfigSkin.active()) {
        gBeatorajaKeyConfigSource.clear();
        reportLr2Failure(soluthm::skin::lr2::ScreenType::KeyConfig, gLr2KeyConfigFile, L"불러오기 실패");
        return false;
    }
    beginSkinKeyConfig();
    gBeatorajaKeyConfigShown = true;
    gKeyConfigMode = std::clamp(gBindingMode, 0, bms::KeyProfiles::profileCount - 1);
    gKeyConfigRow = 0;
    gKeyConfigListening = -1;
    gKeyConfigConnected = false;
    gKeyConfigStatus.clear();
    gBeatorajaKeyConfigColumn = 0;
    gBeatorajaKeyConfigSize = {};
    gBeatorajaKeyConfigSkin.setBeatorajaTimer(1, false);
    gBeatorajaKeyConfigSkin.setBeatorajaTimer(2, false);
    gBeatorajaKeyConfigSkin.enterScreen(ScreenKind::Select);
    return true;
}
bool openLr2KeyConfig() {
    if (gLr2KeyConfigFile.empty() || !gLr2SelectActive || gSettingsWindow) return false;
    if (beatorajaSkinFile(gLr2KeyConfigFile)) return openBeatorajaKeyConfig();
    soluthm::skin::lr2::Options options;
    options.screen = soluthm::skin::lr2::ScreenType::KeyConfig;
    options.initialOptions = lr2SelectLoadOptions();
    gLr2KeyConfigScene = loadLr2Screen(gLr2KeyConfigFile, options, {});
    if (!gLr2KeyConfigScene) return false;
    beginSkinKeyConfig();
    gLr2KeyConfigMode = gBindingMode == 2 ? 9 : gBindingMode == 0 || gBindingMode == 3 ? 5 : 7;
    gLr2KeyConfigSlot = 0;
    lr2KeyConfigSelect(0); // nothing chosen: a stray key binds nothing
    return true;
}
// #FADEOUT first, when the skin has one.
void closeLr2KeyConfig() {
    if (!gLr2KeyConfigOpen || gLr2KeyConfigClosingAt != std::chrono::steady_clock::time_point{}) return;
    gKeyConfigListening = -1;
    const int fadeout = gBeatorajaKeyConfigShown ?
        gBeatorajaKeyConfigSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).fadeout :
        gLr2KeyConfigScene->fadeoutMilliseconds();
    if (fadeout <= 0) dropLr2KeyConfig();
    else gLr2KeyConfigClosingAt = std::chrono::steady_clock::now();
}

// The beatoraja screen's list, laid out on 1280x720 and fitted into the window. Drawing and clicks use these.
struct KeyConfigFit { float scale, left, top; };
KeyConfigFit keyConfigFit(D2D1_SIZE_F size) {
    const float scale = std::max(0.01f, std::min(size.width / 1280.f, size.height / 720.f));
    return {scale, (size.width - 1280.f * scale) / 2, (size.height - 720.f * scale) / 2};
}
D2D1_RECT_F keyConfigTabRect(int at) {
    constexpr float pitch = 846.f / bms::KeyProfiles::profileCount;
    const float left = 220.f + pitch * static_cast<float>(at);
    return {left, 62, left + pitch - 6, 94};
}
D2D1_RECT_F keyConfigRowRect(int row) { // at most 20 rows (14K), and 28 closer ones in 24K
    const float pitch = gKeyConfigMode == 5 ? 17.8f : 25.f;
    const float top = 130.f + pitch * static_cast<float>(row);
    return {220, top, 1060, top + pitch - 1};
}
D2D1_RECT_F keyConfigCellRect(int row, int column) {
    const auto line = keyConfigRowRect(row);
    const float left = column ? 850.f : 630.f;
    return {left, line.top, left + 210, line.bottom};
}
bool keyConfigHits(const D2D1_RECT_F& rect, float x, float y) {
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}
void drawBeatorajaKeyConfig(ID2D1RenderTarget* target, D2D1_SIZE_F size) {
    static const auto format = [] {
        Microsoft::WRL::ComPtr<IDWriteFactory> factory;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> created;
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) &&
            SUCCEEDED(factory->CreateTextFormat(L"Malgun Gothic", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16, L"ko-kr", &created))) {
            created->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            created->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        return created;
    }();
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (!format || FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0), &brush))) return;
    D2D1_MATRIX_3X2_F old{};
    target->GetTransform(&old);
    const auto fit = keyConfigFit(size);
    target->SetTransform(D2D1::Matrix3x2F::Scale(fit.scale, fit.scale) * D2D1::Matrix3x2F::Translation(fit.left, fit.top));
    const auto fill = [&](const D2D1_RECT_F& rect, UINT32 color, float alpha = 1) {
        brush->SetColor(D2D1::ColorF(color, alpha));
        target->FillRectangle(rect, brush.Get());
    };
    const auto text = [&](const std::wstring& value, const D2D1_RECT_F& rect, UINT32 color,
                          DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_CENTER) {
        format->SetTextAlignment(align);
        brush->SetColor(D2D1::ColorF(color));
        target->DrawText(value.data(), static_cast<UINT32>(value.size()), format.Get(), rect, brush.Get(),
            D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    fill({200, 16, 1080, 704}, 0x000000, 0.82f);
    text(L"KEY CONFIG", {220, 24, 1060, 56}, 0xFFFFFF);
    constexpr std::array<const wchar_t*, bms::KeyProfiles::profileCount> modeNames{L"5KEY", L"7KEY", L"9KEY", L"10KEY", L"14KEY", L"24KEY", L"4KEY", L"6KEY", L"8KEY"};
    for (int i = 0; i < bms::KeyProfiles::profileCount; ++i) {
        const int mode = keyConfigModeOrder[static_cast<std::size_t>(i)];
        fill(keyConfigTabRect(i), mode == gKeyConfigMode ? 0x3A4A6A : 0x1C1C1C);
        text(modeNames[static_cast<std::size_t>(mode)], keyConfigTabRect(i), mode == gKeyConfigMode ? 0xFFFFFF : 0x909090);
    }
    text(L"LANE", {232, 100, 620, 126}, 0x909090, DWRITE_TEXT_ALIGNMENT_LEADING);
    text(L"KEYBOARD", {630, 100, 840, 126}, 0x909090);
    text(L"CONTROLLER", {850, 100, 1060, 126}, 0x909090);
    for (int row = 0; row < keyConfigRows(gKeyConfigMode); ++row) {
        const bool listening = row == gKeyConfigListening, focused = row == gKeyConfigRow;
        const auto line = keyConfigRowRect(row);
        fill(line, focused ? 0x30384A : 0x141414, focused ? 1.f : 0.7f);
        if (listening) {
            fill(keyConfigCellRect(row, 0), 0x6A2020);
            fill(keyConfigCellRect(row, 1), 0x6A2020);
        } else if (focused) fill(keyConfigCellRect(row, gBeatorajaKeyConfigColumn), 0x4A5670);
        const UINT key = keyConfigRowKey(gKeyConfigMode, row);
        const auto pad = keyConfigControllerText(gKeyConfigMode, row);
        text(keyConfigRowName(gKeyConfigMode, row), {232, line.top, 620, line.bottom}, 0xFFFFFF, DWRITE_TEXT_ALIGNMENT_LEADING);
        text(listening ? keyConfigText(L"입력 대기") : key ? keyName(key) : std::wstring(L"---"), keyConfigCellRect(row, 0), 0xFF5A5A);
        text(listening ? L"..." : pad, keyConfigCellRect(row, 1), pad == L"---" || pad == L"-" ? 0x808080 : 0xFF5A5A);
    }
    text(keyConfigDeviceText(), {220, 632, 1060, 654}, 0x909090);
    text(keyConfigText(gKeyConfigStatus), {220, 654, 1060, 676}, 0xFFD060);
    text(keyConfigText(L"클릭 후 키·버튼 · ↑↓←→ Enter · Del 비우기 · PgUp/Dn 모드 · F2 기본값 · F3 되돌리기 · F12 기본 화면 · Esc 닫기"),
        {204, 678, 1076, 700}, 0xB0B0B0);
    target->SetTransform(old);
}
bool presentBeatorajaKeyConfig(int width, int height) {
    using namespace soluthm::skin;
    auto& skin = gBeatorajaKeyConfigSkin;
    auto& data = gBeatorajaKeyConfigData;
    const bool closing = gLr2KeyConfigClosingAt != std::chrono::steady_clock::time_point{};
    const auto times = skin.beatorajaSceneTimes(ScreenKind::Select);
    if (closing && lr2SkinSelectAge(gLr2KeyConfigClosingAt) >= times.fadeout) { dropLr2KeyConfig(); return false; }
    if (!closing) {
        if (gSettingsWindow) gKeyConfigListening = -1; // the settings window has the input now
        const int listening = gKeyConfigListening;
        keyConfigPoll();
        if (listening >= 0 && gKeyConfigListening < 0) triggerSystemSound(bms::SystemSound::OptionChange);
    }
    gCompositionPresenter.setModernDrawing(false, true);
    gCompositionPresenter.setDirectComposition(true);
    gCompositionPresenter.setVsync(gTargetFps == vsyncFps);
    bool shown = false;
    if (gCompositionPresenter.prepare(gWindow, width, height) && captureSoluthmSkinData(data)) {
        auto* target = gCompositionPresenter.renderTarget();
        data.resetBeatorajaSelectRefs();
        skin.setBeatorajaTimer(1, lr2SkinSelectAge(gLr2KeyConfigShownAt) >= times.input);
        skin.setBeatorajaTimer(2, closing);
        setBeatorajaSkinPointer(skin);
        if (target && skin.prepareGpu(target, data.snapshot())) {
            gBeatorajaKeyConfigSize = D2D1::SizeF(float(width), float(height));
            gCompositionPresenter.setFrameOverlay(nullptr);
            gCompositionPresenter.setFrameForeground(nullptr);
            gCompositionPresenter.setFrameIntro(nullptr);
            shown = gCompositionPresenter.present(gWindow, gBackBufferPixels, width, height, nullptr, 0, 0, 0,
                {[](void*, ID2D1RenderTarget* drawing, int w, int h) {
                    drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
                    gBeatorajaKeyConfigSkin.drawGpuAll(float(w), float(h));
                    drawBeatorajaKeyConfig(drawing, D2D1::SizeF(float(w), float(h)));
                }, nullptr, true});
        }
    }
    if (shown) return true;
    reportLr2Failure(lr2::ScreenType::KeyConfig, gLr2KeyConfigFile, L"GPU 출력 실패");
    gBeatorajaKeyConfigFailed = gLr2KeyConfigFile;
    dropLr2KeyConfig();
    return false;
}
// A click on a mode, a row or one of its two bindings. Right click cancels the wait, else leaves.
bool beatorajaKeyConfigMouse(HWND window, UINT message, LPARAM lParam) {
    const bool left = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    const bool right = message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK;
    if (!left && !right) return true;
    if (lr2SkinSelectAge(gLr2KeyConfigShownAt) <
        gBeatorajaKeyConfigSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).input) return true;
    if (right) {
        if (gKeyConfigListening >= 0) keyConfigStopListening(L"취소했습니다.");
        else closeLr2KeyConfig();
        InvalidateRect(gWindow, nullptr, FALSE);
        return true;
    }
    POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    if (window != gWindow) MapWindowPoints(window, gWindow, &point, 1);
    const auto fit = keyConfigFit(gBeatorajaKeyConfigSize);
    const float x = (float(point.x) - fit.left) / fit.scale, y = (float(point.y) - fit.top) / fit.scale;
    for (int i = 0; i < bms::KeyProfiles::profileCount; ++i)
        if (keyConfigHits(keyConfigTabRect(i), x, y)) {
            keyConfigSetMode(keyConfigModeOrder[static_cast<std::size_t>(i)]);
            triggerSystemSound(bms::SystemSound::OptionChange);
        }
    for (int row = 0; row < keyConfigRows(gKeyConfigMode); ++row) {
        if (!keyConfigHits(keyConfigRowRect(row), x, y)) continue;
        const int column = keyConfigHits(keyConfigCellRect(row, 0), x, y) ? 0 :
            keyConfigHits(keyConfigCellRect(row, 1), x, y) ? 1 : -1;
        if (column < 0) { gKeyConfigRow = row; gKeyConfigListening = -1; }
        else { gBeatorajaKeyConfigColumn = column; keyConfigListen(row); }
        triggerSystemSound(bms::SystemSound::OptionChange);
    }
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
// The popup's keys (↑↓, Enter, PageUp/PageDown, Esc), with ←→ to choose the binding Delete empties and the
// LR2 screen's F2, F3 and F12.
void beatorajaKeyConfigKeyDown(const MSG& message) {
    if (gKeyConfigListening >= 0) {
        if (message.wParam == VK_ESCAPE) keyConfigStopListening(L"취소했습니다.");
        else {
            keyConfigAssignKey(normalizedKey(message.wParam, message.lParam));
            if (gKeyConfigListening < 0) triggerSystemSound(bms::SystemSound::OptionChange);
        }
        return;
    }
    switch (message.wParam) {
    case VK_ESCAPE: closeLr2KeyConfig(); break;
    case VK_F12: dropLr2KeyConfig(); openKeyConfigPopup(); break;
    case VK_LEFT: case VK_RIGHT: gBeatorajaKeyConfigColumn = message.wParam == VK_RIGHT ? 1 : 0; break;
    case VK_DELETE: {
        const auto result = keyConfigUnbind(gKeyConfigMode, gKeyConfigRow, gBeatorajaKeyConfigColumn);
        gKeyConfigStatus = result == KeyConfigUnbind::KeepsKey ? L"이 레인의 키보드 키는 비울 수 없습니다." :
            result == KeyConfigUnbind::SaveFailed ? L"컨트롤러 설정을 저장하지 못했습니다." : L"";
        if (result == KeyConfigUnbind::Done) triggerSystemSound(bms::SystemSound::OptionChange);
        break;
    }
    case VK_F2: // the shown mode's keyboard keys; the controller buttons are shared by every mode, so they stay
        resetLaneKeys(gKeyConfigMode);
        gKeyConfigStatus = L"키보드 키를 기본값으로 되돌렸습니다.";
        triggerSystemSound(bms::SystemSound::OptionChange);
        break;
    case VK_F3:
        gKeyConfigStatus = keyConfigRevert() ? L"화면을 열었을 때의 설정으로 되돌렸습니다." : L"설정을 저장하지 못했습니다.";
        triggerSystemSound(bms::SystemSound::OptionChange);
        break;
    default: keyConfigNavigate(message.wParam);
    }
}
bool presentLr2KeyConfig(int width, int height) {
    using namespace soluthm::skin::lr2;
    if (gBeatorajaKeyConfigShown) return presentBeatorajaKeyConfig(width, height);
    SelectFrame frame;
    if (gLr2KeyConfigClosingAt != std::chrono::steady_clock::time_point{}) {
        frame.fadeoutAge = lr2SkinSelectAge(gLr2KeyConfigClosingAt);
        if (frame.fadeoutAge >= gLr2KeyConfigScene->fadeoutMilliseconds()) { dropLr2KeyConfig(); return false; }
    } else lr2KeyConfigPoll();
    frame.bindMode = gLr2KeyConfigMode;
    frame.bindInput = gLr2KeyConfigInput;
    frame.bindSlot = gLr2KeyConfigSlot;
    lr2KeyConfigTexts(frame.bindTexts);
    POINT cursor{};
    if (GetCursorPos(&cursor) && ScreenToClient(gWindow, &cursor)) { frame.mouseX = float(cursor.x); frame.mouseY = float(cursor.y); }
    if (presentLr2Screen(*gLr2KeyConfigScene, lr2SkinSelectAge(gLr2KeyConfigShownAt), width, height, &frame)) return true;
    reportLr2Failure(ScreenType::KeyConfig, gLr2KeyConfigFile, L"GPU 출력 실패");
    dropLr2KeyConfig();
    return false;
}
bool lr2KeyConfigMouse(HWND window, UINT message, WPARAM, LPARAM lParam) {
    if (message < WM_MOUSEFIRST || message > WM_MOUSELAST) return false;
    if (gLr2KeyConfigClosingAt != std::chrono::steady_clock::time_point{}) return true;
    if (gBeatorajaKeyConfigShown) return beatorajaKeyConfigMouse(window, message, lParam);
    const bool left = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    const bool right = message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK;
    if (!left && !right) return true;
    if (soluthm::skin::lr2::sceneInputLocked(gLr2KeyConfigScene->startInputMilliseconds(), lr2SkinSelectAge(gLr2KeyConfigShownAt)))
        return true;
    if (right) { closeLr2KeyConfig(); return true; }
    POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    if (window != gWindow) MapWindowPoints(window, gWindow, &point, 1);
    const float x = float(point.x), y = float(point.y);
    const auto control = gLr2KeyConfigScene->selectControlAt(x, y);
    if (!control || control->slider) return true;
    const int id = control->button;
    const int direction = control->increment(x, y) ? 1 : -1;
    if (id >= 101 && id <= 133) lr2KeyConfigSelect(id);
    else if (id >= 140 && id <= 142) {
        // The name display steps through "none" and the mode's inputs.
        const auto inputs = soluthm::skin::lr2::SelectFrame::bindInputs(gLr2KeyConfigMode);
        const int count = static_cast<int>(inputs.size()) + 1;
        const auto found = std::find(inputs.begin(), inputs.end(), gLr2KeyConfigInput);
        const int at = found == inputs.end() ? 0 : static_cast<int>(found - inputs.begin()) + 1;
        const int next = (at + direction + count) % count;
        lr2KeyConfigSelect(next ? inputs[static_cast<std::size_t>(next - 1)] : 0);
    } else if (id == 143) {
        constexpr std::array<int, 3> modes{7, 9, 5}; // the order of the button's cells
        const int at = gLr2KeyConfigMode == 9 ? 1 : gLr2KeyConfigMode == 5 ? 2 : 0;
        gLr2KeyConfigMode = modes[static_cast<std::size_t>((at + direction + 3) % 3)];
        lr2KeyConfigSelect(0);
    } else if (id >= 150 && id <= 159) {
        gLr2KeyConfigSlot = id - 150;
        gLr2KeyConfigNote.clear();
    } else return true;
    triggerSystemSound(bms::SystemSound::OptionChange);
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
// While it is open every key of the game window belongs to it (Alt+F4 still closes the game).
bool lr2KeyConfigKey(const MSG& message) {
    if (!gLr2KeyConfigOpen || message.message < WM_KEYFIRST || message.message > WM_KEYLAST) return false;
    if (message.hwnd != gWindow && !IsChild(gWindow, message.hwnd)) return false;
    if (message.message == WM_SYSKEYDOWN && message.wParam == VK_F4) return false;
    if (message.message != WM_KEYDOWN || (message.lParam & (1LL << 30)) != 0 ||
        gLr2KeyConfigClosingAt != std::chrono::steady_clock::time_point{}) return true;
    if (gBeatorajaKeyConfigShown) beatorajaKeyConfigKeyDown(message);
    else if (message.wParam == VK_ESCAPE) closeLr2KeyConfig();
    else if (message.wParam == VK_F12) { dropLr2KeyConfig(); openKeyConfigPopup(); }
    else if (message.wParam == VK_DELETE) lr2KeyConfigUnbind();
    else if (message.wParam == VK_F3) lr2KeyConfigRevert();
    else if (message.wParam == VK_F2) lr2KeyConfigDefaults();
    else if (gLr2KeyConfigInput) lr2KeyConfigAssignKey(normalizedKey(message.wParam, message.lParam));
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
// The skin's own screen when one is chosen and can be drawn, else Soluthm's.
void openKeyConfigScreen() {
    if (gPlaying || gLoading || gShowingResult || gLr2KeyConfigOpen || gLr2SkinSelectOpen) return;
    if (!gKeyConfigWindow && openLr2KeyConfig()) return;
    openKeyConfigPopup();
}
#else
bool lr2KeyConfigKey(const MSG&) { return false; }
void openKeyConfigScreen() { openKeyConfigPopup(); }
#endif
