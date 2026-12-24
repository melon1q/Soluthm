// SoluthmMaintenance: the part of installing that needs the game's own code. The setup itself, with
// every page, is the NSIS script Soluthm.nsi; the commands it calls here show no window and write
// anything to tell the user into --message. Installed next to the game, this exe also checks for and
// applies updates, which is the only time it opens a window.
#include "installer/InstallerCore.h"
#include "installer/InstallerText.h"
#include "installer/UpdateCheck.h"
#include "AppVersion.h"
#include "DifficultyTableFetch.h"
#include "UpdateLaunch.h"
#include <commctrl.h>
#include <shellapi.h>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
namespace fs = std::filesystem;
namespace core = soluthm::installer;
namespace update = soluthm::update;

constexpr wchar_t windowTitle[] = L"Soluthm 업데이트";
constexpr int clientWidth = 520, clientHeight = 150;
constexpr UINT doneMessage = WM_APP + 1;
enum Control { IdText = 100, IdBar, IdCancel };
enum class Job { None, Check, ApplyUpdate };

struct JobResult {
    bool ok{};
    std::wstring message;
    std::optional<update::Release> release; // Job::Check
};

HINSTANCE instance;
HWND window;
Job job = Job::None;
std::thread worker;
std::atomic_bool cancelled{};
std::mutex resultMutex;
JobResult jobResult;

fs::path self, settings, installFolder, appToRestart, messageFile;
DWORD launcherProcess{}; // closed before an update it asked for
core::Language language = core::systemLanguage(); // the setup's; the update window takes the game's
bool requestedByGame{};   // that process is the game itself (Settings > Other > Check for Updates)

// ---- small helpers ---------------------------------------------------------------------------------
int scaled(int value) { return MulDiv(value, int(GetDpiForSystem()), 96); }
HWND item(int id) { return GetDlgItem(window, id); }
std::wstring shown(std::wstring_view korean) { return core::translated(korean, language); }
void inform(const std::wstring& message, UINT icon = MB_ICONINFORMATION) { MessageBoxW(window, shown(message).c_str(), shown(windowTitle).c_str(), icon); }
bool ask(const std::wstring& message) { return MessageBoxW(window, shown(message).c_str(), shown(windowTitle).c_str(), MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES; }

// ---- processes -------------------------------------------------------------------------------------
std::wstring quoted(const std::wstring& value) { return L"\"" + value + L"\""; }
// The started process, or null. The caller closes it.
HANDLE spawn(const fs::path& exe, const std::wstring& arguments, const fs::path& directory) {
    std::wstring command = quoted(exe.wstring()) + (arguments.empty() ? L"" : L" " + arguments);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.c_str(), &startup, &process)) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}
bool launch(const fs::path& exe, const std::wstring& arguments, const fs::path& directory) {
    const HANDLE process = spawn(exe, arguments, directory);
    if (process) CloseHandle(process);
    return process != nullptr;
}
// Starts a program of the install folder again without it checking for updates once more.
void restart(const fs::path& folder, const fs::path& program) {
    if (program.empty()) return;
    SetEnvironmentVariableW(update::skipVariable, L"1");
    launch(folder / program, L"", folder);
}
// A copy outside the install folder, so that folder's files can be replaced.
fs::path copyToTemp() {
    const auto temp = fs::temp_directory_path();
    std::error_code error;
    // Earlier copies could not delete themselves.
    for (fs::directory_iterator it(temp, error), end; !error && it != end; it.increment(error)) {
        if (!it->path().filename().wstring().starts_with(L"SoluthmUpdate-")) continue;
        std::error_code ignored;
        for (fs::directory_iterator file(it->path(), ignored), last; !ignored && file != last; file.increment(ignored))
            if (file->path().filename().wstring().starts_with(L"Soluthm")) DeleteFileW(file->path().c_str());
        RemoveDirectoryW(it->path().c_str());
    }
    const auto folder = temp / (L"SoluthmUpdate-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    fs::create_directories(folder);
    fs::copy_file(self, folder / core::maintenanceName);
    return folder / core::maintenanceName;
}
void waitForProcess(DWORD id) {
    if (!id) return;
    if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, id)) {
        WaitForSingleObject(process, 30000);
        CloseHandle(process);
    }
}
bool gameIsRunning() {
    soluthm::SettingsGate gate(settings);
    return !gate.acquire();
}
void closeProcessWindows(DWORD id) {
    if (!id) return;
    EnumWindows([](HWND top, LPARAM target) -> BOOL {
        DWORD owner{};
        GetWindowThreadProcessId(top, &owner);
        if (owner == DWORD(target) && IsWindowVisible(top)) PostMessageW(top, WM_CLOSE, 0, update::closeForUpdate);
        return TRUE;
    }, LPARAM(id));
}

// ---- updates ---------------------------------------------------------------------------------------
void startJob(Job kind, const std::wstring& caption, std::function<JobResult()> work) {
    job = kind;
    cancelled = false;
    SetWindowTextW(item(IdText), shown(caption).c_str());
    SendMessageW(item(IdBar), PBM_SETMARQUEE, TRUE, 30);
    worker = std::thread([work = std::move(work)] {
        JobResult outcome;
        try {
            outcome = work();
        } catch (const std::exception&) {
            outcome = {false, L"작업 중 오류가 발생했습니다. 폴더 권한과 남은 공간을 확인하세요."};
        }
        { std::lock_guard lock(resultMutex); jobResult = std::move(outcome); }
        PostMessageW(window, doneMessage, 0, 0);
    });
}

JobResult checkReleases() {
    std::string body;
    std::wstring error;
    if (!bms::table::httpGet(update::releasesUrl, body, error, &cancelled)) return {false, L"업데이트를 확인하지 못했습니다.\n" + error};
    try {
        JobResult outcome{true};
        outcome.release = update::pickRelease(bms::table::decodeText(body), SOLUTHM_VERSION_WTEXT);
        return outcome;
    } catch (const std::exception&) {
        return {false, L"업데이트 목록을 읽지 못했습니다."};
    }
}

std::wstring applyArguments(const update::Release& release, const fs::path& folder, DWORD wait) {
    std::wstring out = L"--apply-update --dir " + quoted(folder.wstring()) + L" --url " + quoted(release.url) +
        L" --sha " + release.sha256 + L" --size " + std::to_wstring(release.size) + L" --version " + quoted(release.version) +
        L" --wait-pid " + std::to_wstring(wait);
    if (!appToRestart.empty()) out += L" --app " + appToRestart.wstring();
    return out;
}
bool handOverToTemp(const update::Release& release, const fs::path& folder, DWORD wait) {
    try {
        const auto copy = copyToTemp();
        return launch(copy, applyArguments(release, folder, wait), copy.parent_path());
    } catch (const std::exception&) {
        return false;
    }
}

// Downloads the setup, checks it against the release and runs it silently over the install folder.
void startDownload(const update::Release& release, DWORD wait) {
    startJob(Job::ApplyUpdate, L"새 버전 " + release.version + L"을(를) 내려받는 중...", [release, wait]() -> JobResult {
        waitForProcess(wait);
        if (gameIsRunning()) return {false, L"게임이 실행 중이라 업데이트하지 않았습니다."};
        std::string body;
        std::wstring error;
        if (!bms::table::httpGet(release.url, body, error, &cancelled)) return {false, L"내려받지 못했습니다.\n" + error};
        if (!update::matches(body, release)) return {false, L"내려받은 파일이 릴리스의 SHA-256과 달라 설치하지 않았습니다."};
        const auto setup = self.parent_path() / L"SoluthmSetup-download.exe";
        std::ofstream out(setup, std::ios::binary | std::ios::trunc);
        out.write(body.data(), std::streamsize(body.size()));
        out.close();
        if (out.fail()) return {false, L"내려받은 파일을 저장하지 못했습니다."};
        if (cancelled) return {false, L"취소했습니다."};
        EnableWindow(item(IdCancel), FALSE); // stopping the setup half way would be worse
        SetWindowTextW(item(IdText), shown(release.version + L" 버전을 설치하는 중...").c_str());
        // NSIS: /D is last and never quoted, even with spaces.
        const HANDLE process = spawn(setup, L"/S /D=" + installFolder.wstring(), setup.parent_path());
        if (!process) return {false, L"내려받은 설치 파일을 실행하지 못했습니다."};
        WaitForSingleObject(process, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(process, &code);
        CloseHandle(process);
        if (code) return {false, L"업데이트를 설치하지 못했습니다. 설치 파일을 직접 실행하면 다시 설치할 수 있습니다."};
        return {true};
    });
}

void startManualCheck() { startJob(Job::Check, L"새 버전을 확인하는 중...", checkReleases); }

void finishJob() {
    if (worker.joinable()) worker.join();
    JobResult outcome;
    { std::lock_guard lock(resultMutex); outcome = jobResult; }
    const Job finished = job;
    job = Job::None;
    if (finished == Job::ApplyUpdate) {
        // A cancelled or failed update leaves the installed version, which starts again either way.
        if (!outcome.ok && !cancelled) inform(outcome.message, MB_ICONWARNING);
        restart(installFolder, appToRestart);
    } else if (finished == Job::Check && !cancelled) {
        if (!outcome.ok) inform(outcome.message, MB_ICONWARNING);
        else if (!outcome.release) inform(std::wstring(L"최신 버전입니다. (") + SOLUTHM_VERSION_WTEXT + L")");
        else if (ask(L"새 버전 " + outcome.release->version + L"이(가) 있습니다. 지금 설치할까요?" +
                     (requestedByGame ? L"\nSoluthm을 닫고 설치한 뒤 다시 엽니다." : launcherProcess ? L"\n런처를 닫고 설치한 뒤 다시 엽니다." : L""))) {
            // The game that asked holds the settings gate itself; it is closed below and waited for.
            if (!requestedByGame && gameIsRunning()) inform(L"게임을 종료한 뒤 다시 확인하세요.");
            else {
                closeProcessWindows(launcherProcess);
                if (!handOverToTemp(*outcome.release, installFolder, launcherProcess ? launcherProcess : GetCurrentProcessId()))
                    inform(L"업데이트를 시작하지 못했습니다.", MB_ICONWARNING);
            }
        }
    }
    DestroyWindow(window);
}

LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wParam) == IdCancel || LOWORD(wParam) == IDCANCEL) SendMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case doneMessage: finishJob(); return 0;
    case WM_CLOSE:
        if (job == Job::None) DestroyWindow(hwnd);
        else if (IsWindowEnabled(item(IdCancel))) { cancelled = true; SetWindowTextW(item(IdText), shown(L"취소하는 중...").c_str()); }
        return 0;
    case WM_DESTROY: cancelled = true; if (worker.joinable()) worker.join(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool createWindow() {
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    const HFONT font = CreateFontW(-scaled(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = instance;
    type.lpszClassName = L"SoluthmMaintenance";
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hIcon = LoadIconW(instance, L"IDI_APP_ICON");
    type.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    RegisterClassW(&type);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT area{0, 0, scaled(clientWidth), scaled(clientHeight)};
    AdjustWindowRectEx(&area, style, FALSE, 0);
    window = CreateWindowExW(0, type.lpszClassName, shown(windowTitle).c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
        area.right - area.left, area.bottom - area.top, nullptr, nullptr, instance, nullptr);
    if (!window) return false;
    const auto add = [&](const wchar_t* kind, const wchar_t* caption, int x, int y, int w, int h, int id, DWORD extra) {
        const HWND control = CreateWindowExW(0, kind, caption, WS_CHILD | WS_VISIBLE | extra, scaled(x), scaled(y), scaled(w), scaled(h),
            window, reinterpret_cast<HMENU>(INT_PTR(id)), instance, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    };
    add(L"STATIC", L"", 20, 20, 480, 44, IdText, 0);
    add(PROGRESS_CLASSW, L"", 20, 68, 480, 20, IdBar, PBS_MARQUEE);
    add(L"BUTTON", shown(L"취소").c_str(), 404, 104, 96, 30, IdCancel, WS_TABSTOP);
    return true;
}

// Within a few seconds: is there a newer release? Being offline must not delay the game.
int autoCheck(const fs::path& folder, DWORD app) {
    struct State { std::mutex mutex; std::optional<update::Release> release; HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); };
    auto state = std::make_shared<State>();
    std::thread([state] {
        try {
            auto outcome = checkReleases();
            std::lock_guard lock(state->mutex);
            state->release = outcome.release;
        } catch (...) {}
        SetEvent(state->done);
    }).detach();
    if (WaitForSingleObject(state->done, 3000) != WAIT_OBJECT_0) ExitProcess(0);
    std::lock_guard lock(state->mutex);
    if (!state->release || gameIsRunning()) return 0;
    return handOverToTemp(*state->release, folder, app) ? int(update::exitUpdating) : 0;
}

// ---- called by the setup script: no windows ----------------------------------------------------------
void tell(const std::wstring& message) {
    if (!messageFile.empty()) core::writeLines(messageFile, {shown(message)});
}
int installFrom(const fs::path& source) {
    std::wstring error;
    const auto state = core::folderState(installFolder);
    soluthm::SettingsGate gate(settings);
    if (state == core::FolderState::Protected || state == core::FolderState::UseSubfolder)
        error = L"이 폴더에는 설치할 수 없습니다.\n" + installFolder.wstring();
    else if (!gate.acquire()) error = L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 설치하세요.";
    else if (core::installFiles(source, self, installFolder, error)) return 0;
    tell(error);
    return 1;
}
int removeInstall(bool userData) {
    std::wstring error;
    soluthm::SettingsGate gate(settings);
    if (!gate.acquire()) error = L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 삭제하세요.";
    else if (core::uninstallFiles(installFolder, error)) {
        if (userData && !core::removeUserData(settings, error)) tell(error);
        return 0;
    }
    tell(error);
    return 1;
}
int applyChoices(const fs::path& file) {
    const auto choices = core::readChoices(file);
    if (!choices || !core::hasInstallation(installFolder)) {
        tell(L"설치 화면에서 고른 값을 읽지 못해 설정을 저장하지 않았습니다.");
        return 1;
    }
    if (gameIsRunning()) {
        tell(L"게임이 실행 중이라 설정을 저장하지 않았습니다.");
        return 1;
    }
    auto setup = choices->setup;
    std::wstring error, warning;
    if (setup.skin == core::SkinChoice::Theme) {
        if (const auto name = core::importTheme(choices->themeSource, installFolder, error)) setup.theme = *name;
        else { setup.skin = core::SkinChoice::Keep; warning = L"스킨을 가져오지 못해 스킨은 바꾸지 않았습니다.\n" + error; }
    }
    if (!core::applySettings(settings, installFolder, setup, error)) {
        tell(error);
        return 1;
    }
    if (!warning.empty()) tell(warning);
    return 0;
}

int run(int show) {
    int count{};
    LPWSTR* raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw) return 1;
    const std::vector<std::wstring> arguments(raw + 1, raw + count);
    LocalFree(raw);
    std::map<std::wstring, std::wstring> options;
    for (std::size_t i = 1; i + 1 < arguments.size(); i += 2) options[arguments[i]] = arguments[i + 1];
    const std::wstring verb = arguments.empty() ? L"" : arguments[0];

    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    self = path;
    settings = soluthm::settingsPath();
    messageFile = options[L"--message"];
    const DWORD wait = DWORD(std::wcstoul(options[L"--wait-pid"].c_str(), nullptr, 10));
    // Only a bare file name of the install folder can be restarted.
    if (const auto app = fs::path(options[L"--app"]); !app.empty() && app.filename() == app && core::safeRelative(app.wstring())) appToRestart = app;
    installFolder = options[L"--dir"].empty() ? self.parent_path() : fs::path(options[L"--dir"]);

    // The setup's commands name what they act on; without it they must not act on the exe's own folder.
    const auto given = [&](std::initializer_list<const wchar_t*> names) {
        for (const auto* name : names) if (options[name].empty()) return false;
        return true;
    };
    if (verb == L"--check-folder") {
        if (!given({L"--dir"})) return 1;
        const auto state = core::folderState(installFolder);
        return int(state != core::FolderState::Protected && gameIsRunning() ? core::FolderState::GameRunning : state);
    }
    if (verb == L"--install") return given({L"--dir", L"--source"}) ? installFrom(options[L"--source"]) : 1;
    if (verb == L"--remove") return given({L"--dir"}) ? removeInstall(options[L"--user-data"] == L"1") : 1;
    if (verb == L"--read-settings")
        return given({L"--dir", L"--out"}) && core::writeLines(options[L"--out"], core::currentLines(core::readCurrent(settings, installFolder))) ? 0 : 1;
    if (verb == L"--check-theme") {
        std::error_code error;
        return given({L"--source"}) && fs::path(options[L"--source"]).is_absolute() && fs::is_directory(options[L"--source"], error) &&
            !soluthm::skin::lr2::findSkins(options[L"--source"]).empty() ? 0 : 1;
    }
    if (verb == L"--apply-settings") return given({L"--dir", L"--choices"}) ? applyChoices(options[L"--choices"]) : 1;
    if (verb == L"--auto-check") return core::hasInstallation(installFolder) ? autoCheck(installFolder, wait) : 0;

    language = core::savedLanguage(soluthm::activeSettingsPath().wstring());
    if (!createWindow()) return 1;
    if (!core::hasInstallation(installFolder)) {
        inform(L"설치 프로그램으로 설치한 폴더에서만 사용할 수 있습니다.", MB_ICONWARNING);
        return 1;
    }
    if (verb == L"--apply-update") {
        update::Release release{options[L"--version"], options[L"--url"], options[L"--sha"], std::wcstoull(options[L"--size"].c_str(), nullptr, 10)};
        if (!release.url.starts_with(update::downloadPrefix) || !update::hexDigest(release.sha256)) return 1;
        startDownload(release, wait);
    } else { // --check, or started by hand
        if (verb == L"--check") launcherProcess = wait;
        requestedByGame = launcherProcess && appToRestart == L"Soluthm.exe";
        startManualCheck();
    }
    ShowWindow(window, show);
    SetForegroundWindow(window);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
} // namespace

int WINAPI wWinMain(HINSTANCE module, HINSTANCE, PWSTR, int show) {
    instance = module;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    try {
        return run(show);
    } catch (const std::exception&) {
        return 1;
    }
}
