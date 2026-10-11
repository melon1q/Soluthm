#include <windows.h>
#include <commctrl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <functional>
#include <stdexcept>
#include <array>

void require(bool condition, const char* text) { if (!condition) throw std::runtime_error(text); }
bool waitUntil(const std::function<bool()>& condition) {
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 5000) {
        if (condition()) return true;
        Sleep(10);
    }
    return false;
}
struct FindWindowData { DWORD pid; const wchar_t* name; HWND window{}; };
BOOL CALLBACK findWindow(HWND window, LPARAM parameter) {
    auto* data = reinterpret_cast<FindWindowData*>(parameter);
    DWORD pid{}; GetWindowThreadProcessId(window, &pid);
    wchar_t name[128]{}; GetClassNameW(window, name, 128);
    if (pid == data->pid && wcscmp(name, data->name) == 0) { data->window = window; return FALSE; }
    return TRUE;
}
HWND processWindow(DWORD pid, const wchar_t* name) {
    FindWindowData data{ pid, name };
    EnumWindows(findWindow, reinterpret_cast<LPARAM>(&data));
    return data.window;
}
struct AppProcess {
    PROCESS_INFORMATION process{};
    HWND main{};
    ~AppProcess() { stop(); }
    void stop() {
        if (!process.hProcess) return;
        if (main && IsWindow(main)) PostMessageW(main, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(process.hProcess, 5000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
        CloseHandle(process.hThread); CloseHandle(process.hProcess);
        process = {}; main = nullptr;
    }
    void start(const std::filesystem::path& exe) {
        STARTUPINFOW startup{ sizeof(startup) };
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_HIDE;
        std::wstring command = L"\"" + exe.wstring() + L"\"";
        require(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &startup, &process), "app start failed");
        require(waitUntil([&] {
            main = processWindow(process.dwProcessId, L"BmsPlayerNativeWindow");
            return main && GetDlgItem(main, 1005) && GetDlgItem(main, 1011);
        }), "main window controls not ready");
    }
    HWND settingsFromSpace(HWND keyTarget) {
        PostMessageW(keyTarget, WM_KEYDOWN, VK_SPACE, 0);
        PostMessageW(keyTarget, WM_KEYUP, VK_SPACE, 0);
        HWND settings{};
        require(waitUntil([&] { settings = processWindow(process.dwProcessId, L"BmsPlayerSettingsWindow"); return settings && GetDlgItem(settings, 1107) && !IsWindowEnabled(main); }), "Space did not open a ready settings window");
        require(!IsWindowEnabled(main), "settings did not disable browse commands");
        return settings;
    }
};
void choose(HWND settings, int id, int index) {
    HWND control = GetDlgItem(settings, id);
    require(control != nullptr, "settings control missing");
    SendMessageW(control, CB_SETCURSEL, index, 0);
    SendMessageW(settings, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(control));
}
void postKey(HWND target, UINT key) {
    PostMessageW(target, WM_KEYDOWN, key, 0);
    PostMessageW(target, WM_KEYUP, key, (1LL << 31) | (1LL << 30));
}
void screenshot(HWND window, const std::filesystem::path& file) {
    RECT bounds{}; GetWindowRect(window, &bounds);
    const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width; info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    void* pixels{};
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, bitmap);
    wchar_t className[80]{}; GetClassNameW(window, className, 80);
    const bool browseWindow = wcscmp(className, L"BmsPlayerNativeWindow") == 0;
    if (browseWindow) { ShowWindow(window, SW_SHOWNOACTIVATE); UpdateWindow(window); }
    const BOOL rendered = PrintWindow(window, dc, 2);
    if (browseWindow) ShowWindow(window, SW_HIDE);
    if (rendered) {
        const DWORD bytes = static_cast<DWORD>(width * height * 4);
        BITMAPFILEHEADER header{};
        header.bfType = 0x4d42;
        header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);
        header.bfSize = header.bfOffBits + bytes;
        std::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(&header), sizeof(header));
        stream.write(reinterpret_cast<const char*>(&info.bmiHeader), sizeof(info.bmiHeader));
        stream.write(static_cast<const char*>(pixels), bytes);
    }
    SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(nullptr, screen);
    require(rendered, "settings screenshot failed");
}
int wmain(int argc, wchar_t** argv) {
    try {
        require(argc == 3 || argc == 4, "expected player path, validation directory and optional actual song folder");
        const std::filesystem::path exe = std::filesystem::absolute(argv[1]), validation = std::filesystem::absolute(argv[2]);
        std::filesystem::create_directories(validation);
        const auto config = validation / (L"ui-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".ini");
        SetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH", config.c_str());
        AppProcess app; app.start(exe);
        // Space must work when a child list, then a child button, receives the key.
        HWND settings = app.settingsFromSpace(GetDlgItem(app.main, 1005));
        require(GetDlgItem(app.main, 1010) == nullptr && GetDlgItem(app.main, 1009) == nullptr, "old setting buttons remain in song list");
        require(GetDlgItem(settings, 1010) && GetDlgItem(settings, 1009), "setting buttons were not moved");
        choose(settings, 1012, 1); // 144 FPS
        require(GetPrivateProfileIntW(L"Display", L"FPS", 0, config.c_str()) == 144, "144 FPS selection not saved");
        choose(settings, 1012, 2); // 240 FPS
        choose(settings, 1013, 6); // 2.00x
        require(SendMessageW(GetDlgItem(settings, 1024), CB_GETCOUNT, 0, 0) == 3, "gear positions missing");
        require(SendMessageW(GetDlgItem(settings, 1024), CB_GETCURSEL, 0, 0) == 1, "gear must default to center");
        for (int position : {0, 2, 1}) {
            choose(settings, 1024, position);
            require(GetPrivateProfileIntW(L"Display", L"GearPosition", 9, config.c_str()) == static_cast<UINT>(position), "gear position not saved");
        }
        SendMessageW(GetDlgItem(settings, 1025), BM_CLICK, 0, 0);
        require(GetPrivateProfileIntW(L"Display", L"DirectComposition", 0, config.c_str()) == 1, "composition option not saved");
        HWND cover = GetDlgItem(settings, 1022);
        require(cover && SendMessageW(cover, TBM_GETPOS, 0, 0) == 0, "default cover must be none");
        for (int percent : {100, 0, 35}) {
            SendMessageW(cover, TBM_SETPOS, TRUE, percent);
            SendMessageW(settings, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, percent), reinterpret_cast<LPARAM>(cover));
            require(GetPrivateProfileIntW(L"Display", L"LaneCover", 255, config.c_str()) == static_cast<UINT>(percent), "cover not saved");
        }
        for (int i = 0; i < 7; ++i) {
            HWND button = GetDlgItem(settings, 1200 + i);
            require(button && SendMessageW(button, BM_GETCHECK, 0, 0) == (i == 0 ? BST_CHECKED : BST_UNCHECKED), "default separators");
            SendMessageW(button, BM_CLICK, 0, 0);
            const std::wstring key = L"Separator" + std::to_wstring(i);
            require(GetPrivateProfileIntW(L"Display", key.c_str(), 255, config.c_str()) == (i == 0 ? 0u : 1u), "separator toggle not saved");
        }
        require(SendMessageW(GetDlgItem(settings, 1021), CB_GETCOUNT, 0, 0) == 11, "BGA darkness choices");
        for (int darkness : {0, 100, 50}) {
            choose(settings, 1021, darkness / 10);
            require(GetPrivateProfileIntW(L"Display", L"Brightness", 255, config.c_str()) == static_cast<UINT>(darkness), "note brightness not saved");
        }
        require(SendMessageW(GetDlgItem(settings, 1013), CB_GETCOUNT, 0, 0) == 39, "speed options must cover 0.50x through 10.00x");
        choose(settings, 1013, 38);
        require(GetPrivateProfileIntW(L"Display", L"SpeedSteps", 0, config.c_str()) == 40, "10.00x speed selection not saved");
        choose(settings, 1013, 6);
        HWND noteHeight = GetDlgItem(settings, 1027);
        require(noteHeight && SendMessageW(noteHeight, CB_GETCOUNT, 0, 0) == 15 && SendMessageW(noteHeight, CB_GETCURSEL, 0, 0) == 4,
            "note height choices or default value missing");
        choose(settings, 1027, 8);
        require(GetPrivateProfileIntW(L"Gameplay", L"NoteHeight", 0, config.c_str()) == 20, "note height selection not saved");
        choose(settings, 1027, 4);
        HWND transparency = GetDlgItem(settings, 1020);
        require(transparency && SendMessageW(transparency, TBM_GETPOS, 0, 0) == 34, "default lane transparency");
        for (int percent : {0, 100, 60}) {
            SendMessageW(transparency, TBM_SETPOS, TRUE, percent);
            SendMessageW(settings, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, percent), reinterpret_cast<LPARAM>(transparency));
            require(GetPrivateProfileIntW(L"Display", L"LaneTransparency", 255, config.c_str()) == static_cast<UINT>(percent), "transparency selection not saved");
        }
        for (int lane = 0; lane < 8; ++lane) {
            require(SendMessageW(GetDlgItem(settings, 1100 + lane), CB_GETCOUNT, 0, 0) == 10, "palette does not contain ten colors");
            choose(settings, 1100 + lane, (lane + 2) % 10);
        }
        SendMessageW(GetDlgItem(settings, 1062), BM_CLICK, 0, 0);
        require((GetWindowLongPtrW(GetDlgItem(settings, 1030), GWL_STYLE) & WS_VISIBLE) != 0, "sound tab did not show volume controls");
        const wchar_t* volumeNames[]{L"MasterVolume", L"MusicVolume", L"KeyVolume", L"SfxVolume"};
        for (int i = 0; i < 4; ++i) {
            HWND volume = GetDlgItem(settings, 1030 + i);
            const int value = 25 + i * 15;
            SendMessageW(volume, TBM_SETPOS, TRUE, value);
            SendMessageW(settings, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, value), reinterpret_cast<LPARAM>(volume));
            require(GetPrivateProfileIntW(L"Sound", volumeNames[i], 255, config.c_str()) == static_cast<UINT>(value), "sound volume was not saved");
        }
        SendMessageW(GetDlgItem(settings, 1060), BM_CLICK, 0, 0);
        SendMessageW(settings, WM_COMMAND, 1010, 0);
        const std::array<UINT, 8> keys{ VK_LSHIFT, 'Z', 'X', 'C', VK_SPACE, 'B', 'N', 'M' };
        for (UINT key : keys) postKey(settings, key);
        if (!waitUntil([&] { return GetPrivateProfileIntW(L"KeyBindings", L"Key7", 0, config.c_str()) == 'M'; })) {
            wchar_t status[256]{};
            SendMessageW(GetDlgItem(settings, 1016), WM_GETTEXT, 256, reinterpret_cast<LPARAM>(status));
            std::wcerr << L"Capture status: " << status << L'\n';
            require(false, "key capture did not save all eight keys");
        }
        require(GetPrivateProfileIntW(L"KeyBindings", L"Key4", 0, config.c_str()) == VK_SPACE, "Space could not be assigned to a playing lane");
        SendMessageW(settings, WM_COMMAND, 1010, 0);
        postKey(settings, 'A'); postKey(settings, 'A'); postKey(settings, VK_ESCAPE);
        Sleep(100);
        require(GetPrivateProfileIntW(L"KeyBindings", L"Scratch", 0, config.c_str()) == VK_LSHIFT, "cancel/duplicate key capture changed saved bindings");
        screenshot(settings, validation / L"settings.bmp");
        PostMessageW(settings, WM_CLOSE, 0, 0);
        require(waitUntil([&] { return !IsWindow(settings) && IsWindowEnabled(app.main); }), "settings close did not restore browse");
        settings = app.settingsFromSpace(GetDlgItem(app.main, 1001));
        PostMessageW(settings, WM_CLOSE, 0, 0);
        require(waitUntil([&] { return !IsWindow(settings); }), "second settings close failed");
        app.stop(); app.start(exe);
        settings = app.settingsFromSpace(GetDlgItem(app.main, 1005));
        require(SendMessageW(GetDlgItem(settings, 1012), CB_GETCURSEL, 0, 0) == 2, "FPS did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1013), CB_GETCURSEL, 0, 0) == 6, "speed did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1027), CB_GETCURSEL, 0, 0) == 4, "note height did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1024), CB_GETCURSEL, 0, 0) == 1, "gear did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1025), BM_GETCHECK, 0, 0) == BST_CHECKED, "composition did not survive restart");
        SendMessageW(GetDlgItem(settings, 1062), BM_CLICK, 0, 0);
        require(SendMessageW(GetDlgItem(settings, 1030), TBM_GETPOS, 0, 0) == 25 && SendMessageW(GetDlgItem(settings, 1033), TBM_GETPOS, 0, 0) == 70, "sound volumes did not survive restart");
        SendMessageW(GetDlgItem(settings, 1060), BM_CLICK, 0, 0);
        require(SendMessageW(GetDlgItem(settings, 1020), TBM_GETPOS, 0, 0) == 60, "lane transparency did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1022), TBM_GETPOS, 0, 0) == 35, "cover did not survive restart");
        for (int i = 0; i < 7; ++i)
            require(SendMessageW(GetDlgItem(settings, 1200 + i), BM_GETCHECK, 0, 0) == (i == 0 ? BST_UNCHECKED : BST_CHECKED), "separator did not survive restart");
        require(SendMessageW(GetDlgItem(settings, 1021), CB_GETCURSEL, 0, 0) == 5, "BGA darkness did not survive restart");
        for (int lane = 0; lane < 8; ++lane)
            require(SendMessageW(GetDlgItem(settings, 1100 + lane), CB_GETCURSEL, 0, 0) == (lane + 2) % 10, "note color did not survive restart");
        PostMessageW(settings, WM_CLOSE, 0, 0);
        require(waitUntil([&] { return !IsWindow(settings); }), "last settings close failed");
        SendMessageW(app.main, WM_COMMAND, 1002, 0); // Sample library.
        HWND list = GetDlgItem(app.main, 1005);
        require(waitUntil([&] {
            wchar_t status[1024]{};
            SendMessageW(GetDlgItem(app.main, 1007), WM_GETTEXT, 1024, reinterpret_cast<LPARAM>(status));
            return std::wstring(status).find(L"4개 채보를 불러왔습니다") != std::wstring::npos;
        }), "background scan did not finish");
        require(SendMessageW(list, LVM_GETITEMCOUNT, 0, 0) == 1, "unplayable sample charts remained in normal list");
        HWND header = reinterpret_cast<HWND>(SendMessageW(list, LVM_GETHEADER, 0, 0));
        require(SendMessageW(header, HDM_GETITEMCOUNT, 0, 0) == 2, "list should contain level and title only");
        RECT listRect{}, mainRect{}; GetWindowRect(list, &listRect); GetWindowRect(app.main, &mainRect);
        require(listRect.left > mainRect.left + (mainRect.right - mainRect.left) / 4, "song list was not moved to the right");
        RECT clientRect{}; GetClientRect(app.main, &clientRect);
        if (std::abs((listRect.right - listRect.left) - clientRect.right / 3) > 1)
            throw std::runtime_error("song list width must be one third of client width: list=" + std::to_string(listRect.right - listRect.left) +
                " client=" + std::to_string(clientRect.right));
        SendMessageW(GetDlgItem(app.main, 1028), BM_CLICK, 0, 0);
        require(SendMessageW(list, LVM_GETITEMCOUNT, 0, 0) == 3, "hidden sample charts missing");
        require(!IsWindowEnabled(GetDlgItem(app.main, 1003)), "hidden chart play button enabled");
        SendMessageW(app.main, WM_COMMAND, 1003, 0);
        require((GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) != 0, "hidden chart started via direct play command");
        SendMessageW(GetDlgItem(app.main, 1028), BM_CLICK, 0, 0);
        require(SendMessageW(list, LVM_GETITEMCOUNT, 0, 0) == 1, "normal list did not return");
        postKey(list, VK_HOME);
        require(waitUntil([&] { return SendMessageW(list, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED) == 0; }), "sample chart selection");
        SendMessageW(app.main, WM_COMMAND, 1003, 0);
        require(waitUntil([&] {
            DWORD_PTR response{};
            require(SendMessageTimeoutW(app.main, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 200, &response) != 0, "UI blocked during audio preparation");
            // The test process hides its parent window, so IsWindowVisible is
            // false even before playback. Check the child's own visibility bit.
            return (GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) == 0;
        }), "sample playback failed");
        postKey(app.main, VK_F1);
        require(waitUntil([&] { return GetPrivateProfileIntW(L"Display", L"SpeedSteps", 0, config.c_str()) == 7; }), "F1 must lower speed");
        postKey(app.main, VK_F2);
        require(waitUntil([&] { return GetPrivateProfileIntW(L"Display", L"SpeedSteps", 0, config.c_str()) == 8; }), "F2 must raise speed");
        postKey(app.main, VK_NEXT);
        require(waitUntil([&] { return GetPrivateProfileIntW(L"Display", L"BGADarkness", 255, config.c_str()) == 60; }), "PgDn must lower BGA brightness");
        postKey(app.main, VK_PRIOR);
        require(waitUntil([&] { return GetPrivateProfileIntW(L"Display", L"BGADarkness", 255, config.c_str()) == 50; }), "PgUp must raise BGA brightness");
        require(GetPrivateProfileIntW(L"Display", L"SpeedSteps", 0, config.c_str()) == 8, "BGA shortcuts changed speed");
        for (int i = 0; i < 40; ++i) postKey(app.main, VK_F2);
        require(waitUntil([&] { return GetPrivateProfileIntW(L"Display", L"SpeedSteps", 0, config.c_str()) == 40; }), "F2 must cap speed at 10.00x");
        app.stop(); app.start(exe);
        settings = app.settingsFromSpace(GetDlgItem(app.main, 1005));
        require(SendMessageW(GetDlgItem(settings, 1013), CB_GETCURSEL, 0, 0) == 38, "10.00x speed did not survive restart");
        PostMessageW(settings, WM_CLOSE, 0, 0);
        require(waitUntil([&] { return !IsWindow(settings); }), "final settings close failed");
        postKey(app.main, VK_ESCAPE);
        HWND confirm{};
        require(waitUntil([&] { confirm = FindWindowW(L"#32770", L"종료 확인"); return confirm != nullptr; }), "Escape did not show exit confirmation");
        SendMessageW(GetDlgItem(confirm, IDNO), BM_CLICK, 0, 0);
        require(waitUntil([&] { return !FindWindowW(L"#32770", L"종료 확인"); }), "No did not dismiss confirmation");
        require(WaitForSingleObject(app.process.hProcess, 0) == WAIT_TIMEOUT, "No closed the application");
        postKey(app.main, VK_ESCAPE);
        require(waitUntil([&] { confirm = FindWindowW(L"#32770", L"종료 확인"); return confirm != nullptr; }), "second Escape did not show confirmation");
        SendMessageW(GetDlgItem(confirm, IDYES), BM_CLICK, 0, 0);
        require(WaitForSingleObject(app.process.hProcess, 5000) == WAIT_OBJECT_0, "Yes did not close the application");
        app.stop();
        const auto importSource = validation / (L"ui-import-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        std::filesystem::create_directory(importSource);
        for (const auto& [file, title, artist, level] : std::array<std::array<const char*, 4>, 3>{{
            {{"light.bme", "Group Song [LIGHT 7]", "composer", "6"}},
            {{"normal.bme", "Group Song [NORMAL 7]", "composer / obj: author", "8"}},
            {{"blocked.bme", "Group Song [BLOCKED 7]", "composer", "1"}}
        }}) {
            const auto path = importSource / file;
            std::filesystem::copy_file(exe.parent_path() / L"Samples" / L"TimingAndKeys.bme", path);
            std::ofstream output(path, std::ios::app);
            output << "\n#TITLE " << title << "\n#SUBTITLE \n#ARTIST " << artist << "\n#PLAYLEVEL " << level << '\n';
            if (std::string(file) == "blocked.bme") output << "#WAV01 absent.wav\n";
        }
        std::filesystem::copy_file(exe.parent_path() / L"Samples" / L"click.wav", importSource / L"click.wav");
        WritePrivateProfileStringW(L"Library", L"LastFolder", importSource.c_str(), config.c_str());
        app.start(exe);
        auto scanComplete = [&] {
            DWORD_PTR response{};
            require(SendMessageTimeoutW(app.main, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 200, &response) != 0, "UI blocked during song import");
            wchar_t text[256]{};
            SendMessageW(GetDlgItem(app.main, 1007), WM_GETTEXT, 256, reinterpret_cast<LPARAM>(text));
            return std::wstring(text).find(L"3개 채보를 불러왔습니다") != std::wstring::npos;
        };
        require(waitUntil(scanComplete), "imported library scan did not complete");
        wchar_t storedFolder[32768]{};
        GetPrivateProfileStringW(L"Library", L"LastFolder", L"", storedFolder, 32768, config.c_str());
        const std::filesystem::path importedFolder(storedFolder);
        require(importedFolder.parent_path() == exe.parent_path() / L"Songs" && std::filesystem::exists(importedFolder / L"click.wav"),
            "import copy and persisted managed folder missing");
        app.stop();
        std::filesystem::remove_all(importSource);
        app.start(exe);
        require(waitUntil(scanComplete), "managed copy did not load after removing the original");
        HWND importedList = GetDlgItem(app.main, 1005);
        require(SendMessageW(importedList, LVM_GETITEMCOUNT, 0, 0) == 1, "title-suffix and author variations were not grouped in UI");
        postKey(importedList, VK_HOME);
        require(waitUntil([&] { return SendMessageW(importedList, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED) == 0; }), "imported chart selection");
        const auto selectedLevel = [&](const wchar_t* level, const wchar_t* label) {
            wchar_t info[2048]{};
            SendMessageW(GetDlgItem(app.main, 1008), WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(info));
            return std::wstring(info).find(level) != std::wstring::npos && std::wstring(info).find(label) != std::wstring::npos;
        };
        if (!waitUntil([&] { return selectedLevel(L"레벨 6", L"[LIGHT 7]"); })) {
            wchar_t info[2048]{};
            SendMessageW(GetDlgItem(app.main, 1008), WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(info));
            const int length = WideCharToMultiByte(CP_UTF8, 0, info, -1, nullptr, 0, nullptr, nullptr);
            std::string utf8(static_cast<size_t>(length), '\0');
            WideCharToMultiByte(CP_UTF8, 0, info, -1, utf8.data(), length, nullptr, nullptr);
            throw std::runtime_error("lowest exact level was not selected initially: " + utf8);
        }
        postKey(importedList, VK_RIGHT);
        require(waitUntil([&] { return selectedLevel(L"레벨 8", L"[NORMAL 7]"); }), "right arrow did not switch chart");
        wchar_t details[2048]{};
        SendMessageW(GetDlgItem(app.main, 1008), WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(details));
        require(std::wstring(details).find(L"composer / obj: author") != std::wstring::npos && std::wstring(details).find(L"BPM 120.0") != std::wstring::npos,
            "artist and BPM missing from left details");
        screenshot(app.main, validation / L"song-select-preview.bmp");
        SendMessageW(GetDlgItem(app.main, 1028), BM_CLICK, 0, 0);
        require(SendMessageW(importedList, LVM_GETITEMCOUNT, 0, 0) == 1 && !IsWindowEnabled(GetDlgItem(app.main, 1003)), "blocked variant was not separated into hidden list");
        SendMessageW(GetDlgItem(app.main, 1028), BM_CLICK, 0, 0);
        require(waitUntil([&] { return selectedLevel(L"레벨 8", L"[NORMAL 7]"); }), "selected difficulty was lost after hidden view");
        postKey(app.main, VK_LEFT);
        require(waitUntil([&] { return selectedLevel(L"레벨 6", L"[LIGHT 7]"); }), "left arrow did not restore chart");
        SendMessageW(app.main, WM_COMMAND, 1003, 0);
        require(waitUntil([&] { return (GetWindowLongPtrW(importedList, GWL_STYLE) & WS_VISIBLE) == 0; }), "managed chart playback failed");
        app.stop();
        std::filesystem::remove_all(importedFolder);
        if (argc == 4) {
            const std::filesystem::path folder(argv[3]);
            WritePrivateProfileStringW(L"Library", L"LastFolder", folder.c_str(), config.c_str());
            app.start(exe);
            HWND actualList = GetDlgItem(app.main, 1005);
            auto responsiveWait = [&](const std::function<bool()>& done) {
                const auto started = GetTickCount64();
                while (!done() && GetTickCount64() - started < 60000) {
                    DWORD_PTR response{};
                    require(SendMessageTimeoutW(app.main, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 250, &response) != 0, "actual-song load blocked UI");
                    Sleep(10);
                }
                require(done(), "actual song load timed out");
            };
            responsiveWait([&] {
                wchar_t status[1024]{};
                SendMessageW(GetDlgItem(app.main, 1007), WM_GETTEXT, 1024, reinterpret_cast<LPARAM>(status));
                return std::wstring(status).find(L"개 채보를 불러왔습니다") != std::wstring::npos;
            });
            postKey(actualList, VK_HOME);
            require(waitUntil([&] { return SendMessageW(actualList, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED) == 0; }), "actual chart selection failed");
            const auto rows = SendMessageW(actualList, LVM_GETITEMCOUNT, 0, 0);
            for (LRESULT row = 1; row < rows && !IsWindowEnabled(GetDlgItem(app.main, 1003)); ++row) {
                postKey(actualList, VK_DOWN);
                require(waitUntil([&] { return SendMessageW(actualList, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED) == row; }), "actual song navigation failed");
            }
            require(IsWindowEnabled(GetDlgItem(app.main, 1003)), "actual library has no playable default chart");
            SendMessageW(app.main, WM_COMMAND, 1003, 0);
            responsiveWait([&] { return (GetWindowLongPtrW(actualList, GWL_STYLE) & WS_VISIBLE) == 0; });
            std::cout << "Actual song folder scan and audio preparation: UI response remained within 250ms.\n";
            app.stop();
        }
        std::cout << "Space from list/button, moved controls, 144/240 selection, ten-color palettes, key capture/cancel, restart persistence: passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
