// SoluthmSetup: the setup wizard (a setup exe carrying the payload), and, without a payload, the
// installed SoluthmMaintenance.exe that updates and removes. The work is in InstallerCore.h.
#include "installer/InstallerCore.h"
#include "installer/UpdateCheck.h"
#include "AppVersion.h"
#include "DifficultyTableFetch.h"
#include "UpdateLaunch.h"
#include <wrl/client.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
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
using Microsoft::WRL::ComPtr;

constexpr wchar_t windowTitle[] = L"Soluthm 설치";
constexpr wchar_t uninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Soluthm";
constexpr int clientWidth = 700, clientHeight = 520;
constexpr UINT progressMessage = WM_APP + 1, doneMessage = WM_APP + 2;
constexpr UINT_PTR padTimer = 1;

enum Page { Welcome, Location, Songs, Skin, Keys, Summary, Progress, Done, Remove, Maintain, PageCount };
enum Control {
    IdBack = 100, IdNext, IdCancel,
    IdInstallRadio, IdRemoveRadio,
    IdFolder, IdBrowseFolder, IdStartMenu, IdDesktop, IdUpdateMode,
    IdSongList, IdSongAdd, IdSongRemove,
    IdSkinKeep, IdSkinLr2, IdSkinSoluthm, IdSkinTheme, IdThemePath, IdThemeBrowse,
    IdKeyMode, IdKeyList, IdKeyBind, IdKeyDefaults, IdKeyStatus,
    IdSummary, IdProgressText, IdProgressBar, IdDoneText, IdRunGame,
    IdRemoveText, IdRemoveData, IdCheckUpdate, IdMaintainRemove
};
enum class Job { None, Install, Uninstall, ApplyUpdate, Update, Check };

struct JobResult {
    bool ok{};
    std::wstring message;
    std::optional<update::Release> release; // Job::Check
    fs::path setup;                         // Job::ApplyUpdate: the verified download
};

HINSTANCE instance;
HWND window;
HFONT font, titleFont;
int page = Welcome;
std::vector<std::pair<HWND, int>> controls; // control, page (-1: always shown)
Job job = Job::None;
std::thread worker;
std::atomic_bool cancelled{};
std::mutex resultMutex;
JobResult jobResult;

fs::path self,settings, installFolder, existingInstall, appToRestart;
core::Current current;
bool uninstallOnly{}; // started as the uninstaller: no way back to the wizard
bool maintenance{};   // the installed maintenance window, which a check returns to
DWORD launcherProcess{}; // closed before an update it asked for
std::vector<fs::path> songRoots;
bms::KeyProfiles keys;
std::array<bool, 5> keyModes{};
bms::controller::Config padConfig;
bool padChanged{};
bms::controller::Device pad; // only read here; padConfig is what gets saved
bms::controller::Sample padBaseline;
int keyMode = 1, listening = -1;
update::Release pendingRelease;

// ---- small helpers ---------------------------------------------------------------------------------
int scaled(int value) { return MulDiv(value, int(GetDpiForSystem()), 96); }
HWND item(int id) { return GetDlgItem(window, id); }
std::wstring text(HWND control) {
    std::wstring out(std::size_t(GetWindowTextLengthW(control)) + 1, L'\0');
    out.resize(std::size_t(GetWindowTextW(control, out.data(), int(out.size()))));
    return out;
}
void setText(int id, const std::wstring& value) { SetWindowTextW(item(id), value.c_str()); }
bool checked(int id) { return SendMessageW(item(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
void check(int id, bool on) { SendMessageW(item(id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
void inform(const std::wstring& message, UINT icon = MB_ICONINFORMATION) { MessageBoxW(window, message.c_str(), windowTitle, icon); }
bool ask(const std::wstring& message, UINT icon = MB_ICONQUESTION) {
    return MessageBoxW(window, message.c_str(), windowTitle, MB_YESNO | MB_DEFBUTTON2 | icon) == IDYES;
}
HWND add(const wchar_t* type, const wchar_t* caption, int x, int y, int w, int h, int id, int owner, DWORD style = 0, DWORD extended = 0) {
    HWND control = CreateWindowExW(extended, type, caption, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y), scaled(w), scaled(h),
        window, reinterpret_cast<HMENU>(INT_PTR(id)), instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    controls.emplace_back(control, owner);
    return control;
}
void heading(const wchar_t* caption, int owner) {
    HWND control = add(L"STATIC", caption, 24, 18, 652, 32, 0, owner);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont), TRUE);
}
void label(const wchar_t* caption, int x, int y, int w, int h, int owner, int id = 0) { add(L"STATIC", caption, x, y, w, h, id, owner); }
void button(const wchar_t* caption, int x, int y, int w, int id, int owner) { add(L"BUTTON", caption, x, y, w, 32, id, owner, WS_TABSTOP); }
void checkbox(const wchar_t* caption, int x, int y, int w, int id, int owner) { add(L"BUTTON", caption, x, y, w, 26, id, owner, BS_AUTOCHECKBOX | WS_TABSTOP); }
void radio(const wchar_t* caption, int x, int y, int w, int id, int owner, bool first = false) {
    add(L"BUTTON", caption, x, y, w, 28, id, owner, BS_AUTORADIOBUTTON | WS_TABSTOP | (first ? WS_GROUP : 0));
}

std::vector<fs::path> pickFolders(bool multiple) {
    std::vector<fs::path> picked;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return picked;
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (multiple ? FOS_ALLOWMULTISELECT : 0));
    if (dialog->Show(window) != S_OK) return picked;
    ComPtr<IShellItemArray> items;
    DWORD count{};
    if (FAILED(dialog->GetResults(&items)) || FAILED(items->GetCount(&count))) return picked;
    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> shell;
        PWSTR path{};
        if (SUCCEEDED(items->GetItemAt(i, &shell)) && SUCCEEDED(shell->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            picked.emplace_back(path);
            CoTaskMemFree(path);
        }
    }
    return picked;
}

fs::path knownFolder(REFKNOWNFOLDERID id) {
    PWSTR path{};
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path))) out = path;
    CoTaskMemFree(path);
    return out;
}

// ---- processes -------------------------------------------------------------------------------------
std::wstring quoted(const std::wstring& value) { return L"\"" + value + L"\""; }
bool spawn(const fs::path& exe, const std::wstring& arguments, const fs::path& directory) {
    std::wstring command = quoted(exe.wstring()) + (arguments.empty() ? L"" : L" " + arguments);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.c_str(), &startup, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
// Starts a program of the install folder again without it checking for updates once more.
void restart(const fs::path& folder, const fs::path& program) {
    if (program.empty()) return;
    SetEnvironmentVariableW(update::skipVariable, L"1");
    spawn(folder / program, L"", folder);
}
// A copy outside the install folder, so that folder's files can be replaced or removed.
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

// ---- registry and shortcuts --------------------------------------------------------------------------
std::wstring registryText(const wchar_t* name) {
    wchar_t value[32768]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, uninstallKey, name, RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS) return {};
    return value;
}
void registerInstall(const fs::path& folder) {
    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, uninstallKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    const auto put = [&](const wchar_t* name, const std::wstring& value) {
        RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), DWORD((value.size() + 1) * sizeof(wchar_t)));
    };
    const auto number = [&](const wchar_t* name, DWORD value) { RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)); };
    put(L"DisplayName", L"Soluthm");
    put(L"DisplayVersion", SOLUTHM_VERSION_WTEXT);
    put(L"Publisher", L"Soluthm");
    put(L"InstallLocation", folder.wstring());
    put(L"DisplayIcon", (folder / L"Soluthm.exe").wstring());
    put(L"UninstallString", quoted((folder / core::maintenanceName).wstring()) + L" --uninstall");
    std::uintmax_t bytes = 0;
    std::error_code error;
    for (const auto& file : core::readManifest(folder)) {
        const auto size = fs::file_size(folder / file, error);
        if (!error) bytes += size;
    }
    number(L"EstimatedSize", DWORD(bytes / 1024));
    number(L"NoModify", 1);
    number(L"NoRepair", 1);
    RegCloseKey(key);
}
bool sameFolder(const fs::path& a, const fs::path& b) { return !a.empty() && !b.empty() && bms::libraryPathKey(a) == bms::libraryPathKey(b); }

bool createShortcut(const fs::path& link, const fs::path& target, const std::wstring& arguments) {
    ComPtr<IShellLinkW> shell;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))) || FAILED(shell.As(&file))) return false;
    shell->SetPath(target.c_str());
    shell->SetArguments(arguments.c_str());
    shell->SetWorkingDirectory(target.parent_path().c_str());
    std::error_code error;
    fs::create_directories(link.parent_path(), error);
    return SUCCEEDED(file->Save(link.c_str(), TRUE));
}
// Only a shortcut that points into `folder` is removed, so another copy's shortcuts stay.
void removeShortcut(const fs::path& link, const fs::path& folder) {
    ComPtr<IShellLinkW> shell;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))) || FAILED(shell.As(&file)) ||
        FAILED(file->Load(link.c_str(), STGM_READ))) return;
    wchar_t target[32768]{};
    if (shell->GetPath(target, 32768, nullptr, SLGP_RAWPATH) == S_OK && bms::libraryContains(folder, target)) DeleteFileW(link.c_str());
}
fs::path startMenuFolder() { return knownFolder(FOLDERID_Programs) / L"Soluthm"; }
fs::path desktopLink() { return knownFolder(FOLDERID_Desktop) / L"Soluthm.lnk"; }
void createShortcuts(const fs::path& folder, bool startMenu, bool desktop) {
    if (startMenu) {
        createShortcut(startMenuFolder() / L"Soluthm.lnk", folder / L"Soluthm.exe", L"");
        createShortcut(startMenuFolder() / L"Soluthm 런처.lnk", folder / L"SoluthmLauncher.exe", L"");
        createShortcut(startMenuFolder() / L"Soluthm 제거.lnk", folder / core::maintenanceName, L"--uninstall");
    }
    if (desktop) createShortcut(desktopLink(), folder / L"Soluthm.exe", L"");
}
void removeInstallRecords(const fs::path& folder) {
    for (const auto* name : {L"Soluthm.lnk", L"Soluthm 런처.lnk", L"Soluthm 제거.lnk"}) removeShortcut(startMenuFolder() / name, folder);
    RemoveDirectoryW(startMenuFolder().c_str());
    removeShortcut(desktopLink(), folder);
    if (sameFolder(registryText(L"InstallLocation"), folder)) RegDeleteKeyW(HKEY_CURRENT_USER, uninstallKey);
}

// ---- pages -------------------------------------------------------------------------------------------
void updateButtons() {
    const bool wizard = page >= Welcome && page <= Summary;
    ShowWindow(item(IdBack), (wizard && page != Welcome) || (page == Remove && !uninstallOnly) ? SW_SHOW : SW_HIDE);
    ShowWindow(item(IdNext), wizard || page == Remove || page == Done ? SW_SHOW : SW_HIDE);
    ShowWindow(item(IdCancel), page == Done ? SW_HIDE : SW_SHOW);
    setText(IdNext, page == Summary ? L"설치" : page == Remove ? L"삭제" : page == Done ? L"마침" : L"다음 >");
    setText(IdCancel, page == Maintain ? L"닫기" : L"취소");
}
void showPage(int next) {
    if (page == Keys && next != Keys) {
        listening = -1;
        KillTimer(window, padTimer);
    }
    page = next;
    for (const auto& [control, owner] : controls)
        if (owner >= 0) ShowWindow(control, owner == page ? SW_SHOW : SW_HIDE);
    updateButtons();
    InvalidateRect(window, nullptr, TRUE);
}

void refreshSongs() {
    SendMessageW(item(IdSongList), LB_RESETCONTENT, 0, 0);
    for (const auto& root : songRoots) SendMessageW(item(IdSongList), LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(root.c_str()));
    SendMessageW(item(IdSongList), LB_SETHORIZONTALEXTENT, scaled(2000), 0);
}
void refreshKeys() {
    HWND list = item(IdKeyList);
    const int top = ListView_GetTopIndex(list);
    ListView_DeleteAllItems(list);
    for (int row = 0; row < bms::keyconfig::rows(keyMode); ++row) {
        auto name = bms::keyconfig::rowName(keyMode, row);
        LVITEMW entry{};
        entry.mask = LVIF_TEXT;
        entry.iItem = row;
        entry.pszText = name.data();
        ListView_InsertItem(list, &entry);
        const UINT key = bms::keyconfig::rowKey(keys, keyMode, row);
        auto keyboard = row == listening ? std::wstring(L"입력 대기") : key ? bms::keyconfig::keyName(key) : std::wstring(L"---");
        auto controller = row == listening ? std::wstring(L"...") : bms::keyconfig::controllerText(padConfig, keyMode, row);
        ListView_SetItemText(list, row, 1, keyboard.data());
        ListView_SetItemText(list, row, 2, controller.data());
    }
    if (top > 0) ListView_EnsureVisible(list, std::min(top + ListView_GetCountPerPage(list), bms::keyconfig::rows(keyMode)) - 1, FALSE);
    if (listening >= 0) {
        ListView_SetItemState(list, listening, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, listening, FALSE);
    }
}
void stopListening(const std::wstring& status) {
    listening = -1;
    KillTimer(window, padTimer);
    setText(IdKeyStatus, status);
    refreshKeys();
}
void startListening(int row) {
    if (row < 0 || row >= bms::keyconfig::rows(keyMode)) { setText(IdKeyStatus, L"바꿀 레인을 목록에서 고르세요."); return; }
    listening = row;
    padBaseline = pad.poll(false, [](const bms::controller::State&) {}, true);
    setText(IdKeyStatus, bms::keyconfig::rowName(keyMode, row) + L": 키보드 키나 컨트롤러 버튼을 누르세요. (Esc 취소)");
    SetTimer(window, padTimer, 16, nullptr);
    refreshKeys();
    SetFocus(item(IdKeyList));
}
void pollPad() {
    if (listening < 0) return;
    const auto sample = pad.poll(false, [](const bms::controller::State&) {}, true);
    const auto press = bms::keyconfig::newPress(sample, padBaseline, bms::keyconfig::takesAxis(keyMode, listening));
    if (!press) return;
    std::wstring status;
    if (bms::keyconfig::bindController(padConfig, keyMode, listening, press->first, press->second, status)) padChanged = true;
    stopListening(status);
}
// True when the message was a keystroke of a binding in progress.
bool captureKey(const MSG& message) {
    if (page != Keys || listening < 0 || message.message < WM_KEYFIRST || message.message > WM_KEYLAST) return false;
    if (message.hwnd != window && !IsChild(window, message.hwnd)) return false;
    if (message.message == WM_SYSKEYDOWN) {
        if (message.wParam == VK_F4) return false;
        setText(IdKeyStatus, L"Alt 키와 Alt 조합은 지정할 수 없습니다.");
        return true;
    }
    if (message.message != WM_KEYDOWN || (message.lParam & (1LL << 30))) return true;
    if (message.wParam == VK_ESCAPE) { stopListening(L"취소했습니다."); return true; }
    std::wstring status;
    if (bms::keyconfig::bindKey(keys, keyMode, listening, bms::physicalKey(message.wParam, message.lParam), status)) {
        keyModes[std::size_t(keyMode)] = true;
        stopListening(L"");
    } else setText(IdKeyStatus, status);
    return true;
}

// Fills the wizard from the settings file, so that going through it again changes nothing by itself.
void loadCurrent() {
    current = core::readCurrent(settings, installFolder);
    songRoots = current.songRoots;
    keys = current.keys;
    keyModes = {};
    padConfig = current.controller;
    padChanged = false;
    pad.deviceId = current.controllerDevice;
    refreshSongs();
    refreshKeys();
    SendMessageW(item(IdUpdateMode), CB_SETCURSEL, current.autoUpdate ? 0 : 1, 0);
    EnableWindow(item(IdSkinKeep), current.exists);
    for (int id : {IdSkinKeep, IdSkinLr2, IdSkinSoluthm, IdSkinTheme}) check(id, false);
    check(current.exists ? IdSkinKeep : IdSkinLr2, true);
}

core::SkinChoice skinChoice() {
    return checked(IdSkinLr2) ? core::SkinChoice::BundledLr2 : checked(IdSkinSoluthm) ? core::SkinChoice::Soluthm :
        checked(IdSkinTheme) ? core::SkinChoice::Theme : core::SkinChoice::Keep;
}
bool autoUpdateChosen() { return SendMessageW(item(IdUpdateMode), CB_GETCURSEL, 0, 0) == 0; }

std::wstring summary() {
    std::wstring out = L"설치 위치\r\n  " + installFolder.wstring() + L"\r\n\r\n곡 폴더\r\n";
    if (songRoots.empty()) out += L"  (없음 · 게임에서 추가할 수 있습니다)\r\n";
    for (const auto& root : songRoots) out += L"  " + root.wstring() + L"\r\n";
    const auto skin = skinChoice();
    out += L"\r\n스킨\r\n  ";
    out += skin == core::SkinChoice::BundledLr2 ? L"기본 LR2 스킨" : skin == core::SkinChoice::Soluthm ? L"Soluthm 기본 스킨" :
        skin == core::SkinChoice::Theme ? L"가져오기: " + text(item(IdThemePath)) : L"현재 설정 유지";
    out += L"\r\n\r\n키 설정\r\n  ";
    constexpr const wchar_t* names[]{L"5K", L"7K", L"9K", L"10K", L"14K"};
    std::wstring changed;
    for (int mode = 0; mode < 5; ++mode)
        if (keyModes[std::size_t(mode)]) changed += std::wstring(changed.empty() ? L"" : L", ") + names[mode];
    out += changed.empty() ? std::wstring(L"키보드 변경 없음") : L"키보드 변경: " + changed;
    if (padChanged) out += L" · 컨트롤러 변경";
    out += L"\r\n\r\n업데이트\r\n  ";
    out += autoUpdateChosen() ? L"자동 (시작할 때 확인하고 묻지 않고 설치)" : L"수동 (직접 확인)";
    out += L"\r\n\r\n바로가기\r\n  ";
    out += std::wstring(checked(IdStartMenu) ? L"시작 메뉴 " : L"") + (checked(IdDesktop) ? L"바탕 화면" : L"");
    if (!checked(IdStartMenu) && !checked(IdDesktop)) out += L"만들지 않음";
    return out;
}

// ---- jobs --------------------------------------------------------------------------------------------
void report(std::size_t done, std::size_t total) { PostMessageW(window, progressMessage, total ? done * 100 / total : 0, 0); }
void startJob(Job kind, const std::wstring& caption, bool marquee, std::function<JobResult()> work) {
    if (worker.joinable()) worker.join();
    job = kind;
    cancelled = false;
    setText(IdProgressText, caption);
    const auto bar = item(IdProgressBar);
    SetWindowLongPtrW(bar, GWL_STYLE, WS_CHILD | WS_VISIBLE | (marquee ? PBS_MARQUEE : 0));
    SendMessageW(bar, PBM_SETMARQUEE, marquee, 30);
    SendMessageW(bar, PBM_SETPOS, 0, 0);
    showPage(Progress);
    EnableWindow(item(IdCancel), kind != Job::Uninstall);
    worker = std::thread([work = std::move(work)] {
        JobResult outcome;
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        try {
            outcome = work();
        } catch (const std::exception&) {
            outcome = {false, L"작업 중 오류가 발생했습니다. 폴더 권한과 남은 공간을 확인하세요."};
        }
        if (com) CoUninitialize();
        { std::lock_guard lock(resultMutex); jobResult = std::move(outcome); }
        PostMessageW(window, doneMessage, 0, 0);
    });
}

void startInstall() {
    core::Setup setup;
    const bool songsChanged = songRoots != current.songRoots;
    if (songsChanged) setup.songRoots = songRoots;
    setup.skin = skinChoice();
    setup.keys = keys;
    setup.keyModes = keyModes;
    if (padChanged) setup.controller = padConfig;
    setup.controllerDevice = pad.deviceId;
    setup.autoUpdate = autoUpdateChosen();
    const fs::path themeSource = setup.skin == core::SkinChoice::Theme ? fs::path(text(item(IdThemePath))) : fs::path();
    const bool startMenu = checked(IdStartMenu), desktop = checked(IdDesktop);
    startJob(Job::Install, L"설치하는 중...", false, [setup, themeSource, startMenu, desktop]() mutable -> JobResult {
        soluthm::SettingsGate gate(settings);
        if (!gate.acquire()) return {false, L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 시도하세요."};
        std::wstring error;
        if (!core::installFiles(self, installFolder, error, report, &cancelled)) return {false, error};
        registerInstall(installFolder);
        createShortcuts(installFolder, startMenu, desktop);
        // The program is installed from here on; a settings problem is reported, not undone.
        std::wstring warning;
        if (setup.skin == core::SkinChoice::Theme) {
            if (const auto name = core::importTheme(themeSource, installFolder, error)) setup.theme = *name;
            else { setup.skin = core::SkinChoice::Keep; warning = L"\r\n\r\n스킨을 가져오지 못했습니다: " + error; }
        }
        if (!core::applySettings(settings, installFolder, setup, error)) warning += L"\r\n\r\n" + error;
        return {true, L"설치를 마쳤습니다." + warning};
    });
}

void startUninstall(const fs::path& folder, bool removeData, DWORD wait) {
    installFolder = folder;
    startJob(Job::Uninstall, L"삭제하는 중...", true, [folder, removeData, wait]() -> JobResult {
        waitForProcess(wait);
        soluthm::SettingsGate gate(settings);
        if (!gate.acquire()) return {false, L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 시도하세요."};
        std::wstring error;
        if (!core::uninstallFiles(folder, error)) return {false, error};
        removeInstallRecords(folder);
        std::wstring message = L"삭제했습니다.";
        if (removeData && !core::removeUserData(settings, error)) message += L"\r\n\r\n" + error;
        std::error_code code;
        if (fs::exists(folder, code)) message += L"\r\n\r\n직접 넣은 곡·스킨 파일이 있는 폴더는 남겨 두었습니다:\r\n" + folder.wstring();
        return {true, message};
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
        return spawn(copy, applyArguments(release, folder, wait), copy.parent_path());
    } catch (const std::exception&) {
        return false;
    }
}

void startDownload(const update::Release& release, DWORD wait) {
    pendingRelease = release;
    startJob(Job::ApplyUpdate, L"새 버전 " + release.version + L"을(를) 내려받는 중...", true, [release, wait]() -> JobResult {
        waitForProcess(wait);
        if (gameIsRunning()) return {false, L"게임이 실행 중이라 업데이트하지 않았습니다."};
        std::string body;
        std::wstring error;
        if (!bms::table::httpGet(release.url, body, error, &cancelled)) return {false, L"내려받지 못했습니다.\n" + error};
        if (!update::matches(body, release)) return {false, L"내려받은 파일이 릴리스의 SHA-256과 달라 설치하지 않았습니다."};
        JobResult outcome{true};
        outcome.setup = self.parent_path() / L"SoluthmSetup-download.exe";
        std::ofstream out(outcome.setup, std::ios::binary | std::ios::trunc);
        out.write(body.data(), std::streamsize(body.size()));
        out.close();
        if (out.fail()) return {false, L"내려받은 파일을 저장하지 못했습니다."};
        return outcome;
    });
}

void startUpdate(DWORD wait) {
    startJob(Job::Update, std::wstring(SOLUTHM_VERSION_WTEXT) + L" 버전으로 업데이트하는 중...", false, [wait]() -> JobResult {
        waitForProcess(wait);
        soluthm::SettingsGate gate(settings);
        bool owned = gate.acquire();
        for (int i = 0; !owned && i < 50; ++i) { Sleep(100); owned = gate.acquire(); }
        if (!owned) return {false, L"게임이 실행 중이라 업데이트하지 않았습니다."};
        std::wstring error;
        if (!core::hasInstallation(installFolder)) return {false, L"업데이트할 설치를 찾지 못했습니다."};
        if (!core::installFiles(self, installFolder, error, report, &cancelled)) return {false, error};
        if (sameFolder(registryText(L"InstallLocation"), installFolder)) registerInstall(installFolder);
        return {true};
    });
}

void startManualCheck() { startJob(Job::Check, L"새 버전을 확인하는 중...", true, checkReleases); }

void closeProcessWindows(DWORD id) {
    if (!id) return;
    EnumWindows([](HWND top, LPARAM target) -> BOOL {
        DWORD owner{};
        GetWindowThreadProcessId(top, &owner);
        if (owner == DWORD(target) && IsWindowVisible(top)) PostMessageW(top, WM_CLOSE, 0, 0);
        return TRUE;
    }, LPARAM(id));
}

void finishJob() {
    if (worker.joinable()) worker.join();
    JobResult outcome;
    { std::lock_guard lock(resultMutex); outcome = jobResult; }
    const Job finished = job;
    job = Job::None;
    EnableWindow(item(IdCancel), TRUE);
    switch (finished) {
    case Job::Install:
    case Job::Uninstall:
        if (outcome.ok) {
            setText(IdDoneText, outcome.message);
            ShowWindow(item(IdRunGame), SW_HIDE);
            showPage(Done);
            if (finished == Job::Install) { ShowWindow(item(IdRunGame), SW_SHOW); check(IdRunGame, true); }
        } else {
            inform(outcome.message, MB_ICONWARNING);
            showPage(finished == Job::Install ? Summary : Remove);
        }
        break;
    case Job::ApplyUpdate:
        if (outcome.ok && !cancelled) {
            std::wstring arguments = L"--update --dir " + quoted(installFolder.wstring()) + L" --wait-pid " + std::to_wstring(GetCurrentProcessId());
            if (!appToRestart.empty()) arguments += L" --app " + appToRestart.wstring();
            if (!spawn(outcome.setup, arguments, outcome.setup.parent_path())) {
                inform(L"내려받은 설치 파일을 실행하지 못했습니다.", MB_ICONWARNING);
                restart(installFolder, appToRestart);
            }
        } else {
            if (!cancelled) inform(outcome.message, MB_ICONWARNING);
            restart(installFolder, appToRestart);
        }
        DestroyWindow(window);
        break;
    case Job::Update:
        if (!outcome.ok && !cancelled) inform(outcome.message, MB_ICONWARNING);
        restart(installFolder, appToRestart);
        DestroyWindow(window);
        break;
    case Job::Check:
        if (!cancelled) {
            if (!outcome.ok) inform(outcome.message, MB_ICONWARNING);
            else if (!outcome.release) inform(std::wstring(L"최신 버전입니다. (") + SOLUTHM_VERSION_WTEXT + L")");
            else if (ask(L"새 버전 " + outcome.release->version + L"이(가) 있습니다. 지금 설치할까요?" +
                         (launcherProcess ? L"\n런처를 닫고 설치한 뒤 다시 엽니다." : L""))) {
                if (gameIsRunning()) inform(L"게임을 종료한 뒤 다시 확인하세요.");
                else {
                    closeProcessWindows(launcherProcess);
                    if (!handOverToTemp(*outcome.release, installFolder, launcherProcess ? launcherProcess : GetCurrentProcessId()))
                        inform(L"업데이트를 시작하지 못했습니다.", MB_ICONWARNING);
                    DestroyWindow(window);
                    break;
                }
            }
        }
        if (maintenance) showPage(Maintain);
        else DestroyWindow(window);
        break;
    default: break;
    }
}

// ---- navigation ----------------------------------------------------------------------------------
void prepareRemovePage(const fs::path& folder) {
    installFolder = folder;
    setText(IdRemoveText, L"다음 설치를 삭제합니다.\r\n  " + folder.wstring() +
        L"\r\n\r\n설치한 프로그램 파일과 바로가기를 지웁니다. 직접 넣은 곡(Songs)과 가져온 스킨(Theme)은 남깁니다.");
    check(IdRemoveData, false);
}

bool leaveLocationPage() {
    const auto typed = fs::path(text(item(IdFolder)));
    if (!typed.is_absolute()) { inform(L"설치할 폴더의 전체 경로를 입력하세요."); return false; }
    const auto folder = core::chooseInstallFolder(typed);
    if (core::protectedFolder(folder)) {
        inform(L"게임이 설치 폴더에 파일을 쓰므로 Program Files나 Windows 폴더에는 설치할 수 없습니다.");
        return false;
    }
    if (!sameFolder(folder, typed)) {
        setText(IdFolder, folder.wstring());
        inform(L"선택한 폴더에 다른 파일이 있어 하위 폴더에 설치합니다.\n" + folder.wstring());
    }
    std::error_code error;
    if (!core::hasInstallation(folder) && fs::is_regular_file(folder / L"Soluthm.exe", error) &&
        !ask(L"이 폴더에 압축을 풀어 쓰던 Soluthm이 있습니다. 프로그램 파일을 덮어쓸까요?\n곡과 스킨은 그대로 둡니다.")) return false;
    if (!existingInstall.empty() && !sameFolder(existingInstall, folder) &&
        !ask(L"기존 설치는 그대로 남고, 제거 항목과 바로가기는 새 위치를 가리킵니다.\n" + existingInstall.wstring() + L"\n계속할까요?")) return false;
    if (gameIsRunning()) { inform(L"게임이 실행 중입니다. 게임을 종료한 뒤 계속하세요."); return false; }
    installFolder = folder;
    loadCurrent();
    return true;
}

void next() {
    switch (page) {
    case Welcome:
        if (checked(IdRemoveRadio)) { prepareRemovePage(existingInstall); showPage(Remove); }
        else showPage(Location);
        break;
    case Location: if (leaveLocationPage()) showPage(Songs); break;
    case Songs: showPage(Skin); break;
    case Skin:
        if (skinChoice() == core::SkinChoice::Theme) {
            const fs::path folder = text(item(IdThemePath));
            std::error_code error;
            if (!fs::is_directory(folder, error) || soluthm::skin::lr2::findSkins(folder).empty()) {
                inform(L"LR2 스킨 파일(.lr2skin)이 있는 폴더를 고르세요.");
                break;
            }
        }
        showPage(Keys);
        pad.initialize(window);
        pad.reconnect(window);
        refreshKeys();
        break;
    case Keys: setText(IdSummary, summary()); showPage(Summary); break;
    case Summary: startInstall(); break;
    case Remove: {
        const bool data = checked(IdRemoveData);
        if (data && !ask(L"설정, 플레이 기록, 즐겨찾기를 모두 지웁니다. 되돌릴 수 없습니다.\n" + settings.parent_path().wstring() + L"\n계속할까요?", MB_ICONWARNING)) break;
        if (!ask(L"Soluthm을 삭제할까요?\n" + installFolder.wstring())) break;
        startUninstall(installFolder, data, 0);
        break;
    }
    case Done:
        if (checked(IdRunGame) && IsWindowVisible(item(IdRunGame))) restart(installFolder, L"Soluthm.exe");
        DestroyWindow(window);
        break;
    }
}
void back() {
    if (page == Remove) showPage(Welcome);
    else if (page > Welcome && page <= Summary) {
        showPage(page - 1);
        if (page == Keys) { pad.reconnect(window); refreshKeys(); }
    }
}
void cancel() {
    if (job == Job::Uninstall) return; // half removed is worse than finishing
    if (job != Job::None) { cancelled = true; setText(IdProgressText, L"취소하는 중..."); return; }
    if (page == Done || page == Maintain || page == Remove || ask(L"설치를 취소할까요?")) DestroyWindow(window);
}

void command(int id, int notification) {
    switch (id) {
    case IdNext: next(); break;
    case IdBack: back(); break;
    case IdCancel: case IDCANCEL: cancel(); break;
    case IdBrowseFolder:
        if (const auto picked = pickFolders(false); !picked.empty()) setText(IdFolder, core::chooseInstallFolder(picked.front()).wstring());
        break;
    case IdSongAdd:
        for (const auto& folder : pickFolders(true)) {
            const auto root = bms::libraryResolvedPath(folder);
            if (std::none_of(songRoots.begin(), songRoots.end(), [&](const auto& other) { return sameFolder(other, root); })) songRoots.push_back(root);
        }
        refreshSongs();
        break;
    case IdSongRemove: {
        const auto index = SendMessageW(item(IdSongList), LB_GETCURSEL, 0, 0);
        if (index >= 0 && std::size_t(index) < songRoots.size()) songRoots.erase(songRoots.begin() + index);
        refreshSongs();
        break;
    }
    case IdThemeBrowse:
        if (const auto picked = pickFolders(false); !picked.empty()) {
            setText(IdThemePath, picked.front().wstring());
            for (int radioId : {IdSkinKeep, IdSkinLr2, IdSkinSoluthm}) check(radioId, false);
            check(IdSkinTheme, true);
        }
        break;
    case IdKeyMode:
        if (notification == CBN_SELCHANGE) {
            keyMode = std::clamp(int(SendMessageW(item(IdKeyMode), CB_GETCURSEL, 0, 0)), 0, 4);
            stopListening(L"");
        }
        break;
    case IdKeyBind: startListening(ListView_GetNextItem(item(IdKeyList), -1, LVNI_SELECTED)); break;
    case IdKeyDefaults: {
        const bms::KeyProfiles defaults;
        keys.keys[std::size_t(keyMode)] = defaults.keys[std::size_t(keyMode)];
        keys.scratchB[std::size_t(keyMode)] = defaults.scratchB[std::size_t(keyMode)];
        keyModes[std::size_t(keyMode)] = true;
        stopListening(L"이 키 모드의 키보드 배치를 기본값으로 되돌렸습니다.");
        break;
    }
    case IdCheckUpdate: startManualCheck(); break;
    case IdMaintainRemove:
        try {
            const auto copy = copyToTemp();
            if (spawn(copy, L"--uninstall-run --dir " + quoted(installFolder.wstring()) + L" --wait-pid " + std::to_wstring(GetCurrentProcessId()), copy.parent_path()))
                DestroyWindow(window);
        } catch (const std::exception&) {
            inform(L"삭제 프로그램을 시작하지 못했습니다.", MB_ICONWARNING);
        }
        break;
    }
}

void createControls() {
    heading(L"Soluthm 설치", Welcome);
    label(L"설치와 함께 곡 폴더, 스킨, 키를 한 번에 설정합니다. 나중에는 게임이나 런처에서 바꿀 수 있습니다.", 24, 70, 652, 44, Welcome);
    radio(existingInstall.empty() ? L"설치" : L"업데이트 · 복구 · 설정 다시 하기", 40, 140, 500, IdInstallRadio, Welcome, true);
    radio(L"삭제", 40, 180, 500, IdRemoveRadio, Welcome);
    check(IdInstallRadio, true);
    EnableWindow(item(IdRemoveRadio), !existingInstall.empty());
    label((std::wstring(L"설치 버전 ") + SOLUTHM_VERSION_WTEXT + (existingInstall.empty() ? L"" : L"\n설치되어 있는 위치: " + existingInstall.wstring())).c_str(),
          40, 240, 636, 80, Welcome);

    heading(L"설치 위치", Location);
    label(L"관리자 권한 없이 현재 사용자에게 설치합니다.", 24, 68, 652, 24, Location);
    add(L"EDIT", installFolder.c_str(), 24, 100, 540, 28, IdFolder, Location, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE);
    button(L"찾아보기...", 574, 98, 102, IdBrowseFolder, Location);
    checkbox(L"시작 메뉴에 바로가기 만들기", 24, 160, 400, IdStartMenu, Location);
    checkbox(L"바탕 화면에 바로가기 만들기", 24, 192, 400, IdDesktop, Location);
    check(IdStartMenu, true);
    check(IdDesktop, true);
    label(L"업데이트 방식", 24, 250, 120, 24, Location);
    HWND mode = add(L"COMBOBOX", L"", 150, 246, 414, 120, IdUpdateMode, Location, CBS_DROPDOWNLIST | WS_TABSTOP);
    SendMessageW(mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"자동 (시작할 때 확인하고 묻지 않고 설치)"));
    SendMessageW(mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"수동 (런처에서 직접 확인)"));
    label(L"새 버전은 GitHub(melon1q/Soluthm)에서 받고 SHA-256을 확인합니다. 설치 파일에 코드 서명은 없습니다.", 24, 290, 652, 40, Location);

    heading(L"곡 폴더", Songs);
    label(L"BMS 곡이 들어 있는 폴더를 등록합니다. 파일을 복사하지 않으며, 곡 목록은 게임이 처음 시작할 때 만듭니다.", 24, 64, 652, 40, Songs);
    add(L"LISTBOX", L"", 24, 110, 652, 280, IdSongList, Songs, LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE);
    button(L"폴더 추가...", 24, 400, 140, IdSongAdd, Songs);
    button(L"목록에서 제거", 174, 400, 140, IdSongRemove, Songs);

    heading(L"스킨", Skin);
    label(L"고른 테마를 선곡·플레이·결과 화면 전체에 적용합니다.", 24, 68, 652, 24, Skin);
    radio(L"현재 설정 유지", 40, 110, 500, IdSkinKeep, Skin, true);
    radio(L"기본 LR2 스킨", 40, 144, 500, IdSkinLr2, Skin);
    radio(L"Soluthm 기본 스킨", 40, 178, 500, IdSkinSoluthm, Skin);
    radio(L"가지고 있는 LR2 스킨 폴더 가져오기", 40, 212, 500, IdSkinTheme, Skin);
    add(L"EDIT", L"", 60, 248, 504, 28, IdThemePath, Skin, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE);
    button(L"찾아보기...", 574, 246, 102, IdThemeBrowse, Skin);
    label(L"고른 폴더를 설치 위치의 Theme 폴더로 복사합니다. 테마에 없는 선곡·결정·플레이·결과 화면은 기본 LR2 스킨을 씁니다.", 60, 286, 616, 44, Skin);

    heading(L"키 설정", Keys);
    label(L"키 모드", 24, 70, 70, 24, Keys);
    HWND modes = add(L"COMBOBOX", L"", 100, 66, 160, 200, IdKeyMode, Keys, CBS_DROPDOWNLIST | WS_TABSTOP);
    for (const auto* name : {L"5KEY", L"7KEY", L"9KEY (PMS)", L"10KEY", L"14KEY"}) SendMessageW(modes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(modes, CB_SETCURSEL, keyMode, 0);
    HWND list = add(WC_LISTVIEWW, L"", 24, 100, 652, 286, IdKeyList, Keys, LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    int index = 0;
    for (auto [name, width] : {std::pair{L"레인", 200}, {L"키보드", 180}, {L"컨트롤러", 240}}) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = const_cast<wchar_t*>(name);
        column.cx = scaled(width);
        ListView_InsertColumn(list, index++, &column);
    }
    button(L"선택한 레인 바꾸기", 24, 396, 180, IdKeyBind, Keys);
    button(L"기본값", 214, 396, 100, IdKeyDefaults, Keys);
    label(L"목록을 두 번 눌러도 바꿀 수 있습니다.", 330, 402, 346, 24, Keys);
    label(L"", 24, 434, 652, 24, Keys, IdKeyStatus);

    heading(L"설치 준비", Summary);
    add(L"EDIT", L"", 24, 68, 652, 380, IdSummary, Summary, ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE);

    label(L"", 24, 150, 652, 50, Progress, IdProgressText);
    add(PROGRESS_CLASSW, L"", 24, 210, 652, 22, IdProgressBar, Progress);

    heading(L"완료", Done);
    label(L"", 24, 70, 652, 220, Done, IdDoneText);
    checkbox(L"Soluthm 실행", 24, 320, 300, IdRunGame, Done);

    heading(L"삭제", Remove);
    label(L"", 24, 70, 652, 160, Remove, IdRemoveText);
    checkbox(L"설정과 플레이 기록도 삭제 (%APPDATA%\\BmsPlayer)", 24, 250, 560, IdRemoveData, Remove);

    heading(L"Soluthm 관리", Maintain);
    label((std::wstring(L"설치 버전 ") + SOLUTHM_VERSION_WTEXT + L"\n" + installFolder.wstring()).c_str(), 24, 70, 652, 60, Maintain);
    button(L"업데이트 확인", 24, 160, 200, IdCheckUpdate, Maintain);
    button(L"Soluthm 삭제...", 24, 204, 200, IdMaintainRemove, Maintain);

    button(L"< 이전", 370, 470, 96, IdBack, -1);
    button(L"다음 >", 474, 470, 96, IdNext, -1);
    button(L"취소", 580, 470, 96, IdCancel, -1);
}

LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND: command(LOWORD(wParam), HIWORD(wParam)); return 0;
    case WM_NOTIFY: {
        const auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header->idFrom == IdKeyList && header->code == NM_DBLCLK) startListening(reinterpret_cast<NMITEMACTIVATE*>(lParam)->iItem);
        return 0;
    }
    case WM_SYSCOMMAND:
        if (listening >= 0 && (wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_TIMER: if (wParam == padTimer) pollPad(); return 0;
    case WM_CTLCOLORSTATIC:
        SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case progressMessage: SendMessageW(item(IdProgressBar), PBM_SETPOS, wParam, 0); return 0;
    case doneMessage: finishJob(); return 0;
    case WM_CLOSE: cancel(); return 0;
    case WM_DESTROY: cancelled = true; if (worker.joinable()) worker.join(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool createWindow(bool visible) {
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    font = CreateFontW(-scaled(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
    titleFont = CreateFontW(-scaled(22), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = instance;
    type.lpszClassName = L"SoluthmSetup";
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hIcon = LoadIconW(instance, L"IDI_APP_ICON");
    type.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    RegisterClassW(&type);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT area{0, 0, scaled(clientWidth), scaled(clientHeight)};
    AdjustWindowRectEx(&area, style, FALSE, WS_EX_CONTROLPARENT);
    window = CreateWindowExW(WS_EX_CONTROLPARENT, type.lpszClassName, windowTitle, style, CW_USEDEFAULT, CW_USEDEFAULT,
        area.right - area.left, area.bottom - area.top, nullptr, nullptr, instance, nullptr);
    if (!window) return false;
    createControls();
    if (visible) ShowWindow(window, SW_SHOW);
    return true;
}
int messageLoop() {
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (captureKey(message)) continue;
        if (IsDialogMessageW(window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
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

    // tools/Package.ps1: --pack <folder> <output>
    if (verb == L"--pack") {
        std::wstring error;
        if (arguments.size() != 3 || !core::packPayload(self, arguments[1], arguments[2], error)) return 1;
        return 0;
    }

    settings = soluthm::settingsPath();
    const DWORD wait = DWORD(std::wcstoul(options[L"--wait-pid"].c_str(), nullptr, 10));
    // Only a bare file name of the install folder can be restarted.
    if (const auto app = fs::path(options[L"--app"]); !app.empty() && app.filename() == app && core::safeRelative(app.wstring())) appToRestart = app;
    installFolder = options[L"--dir"].empty() ? self.parent_path() : fs::path(options[L"--dir"]);

    if (verb == L"--auto-check") {
        if (!core::hasInstallation(installFolder)) return 0;
        return autoCheck(installFolder, wait);
    }
    if (verb == L"--uninstall") {
        const auto copy = copyToTemp();
        return spawn(copy, L"--uninstall-run --dir " + quoted(installFolder.wstring()) + L" --wait-pid " + std::to_wstring(GetCurrentProcessId()), copy.parent_path()) ? 0 : 1;
    }

    const auto payload = core::readPayload(self);
    if (const auto registered = fs::path(registryText(L"InstallLocation")); !registered.empty() && core::hasInstallation(registered))
        existingInstall = registered;
    if (verb.empty() && payload)
        installFolder = existingInstall.empty() ? knownFolder(FOLDERID_LocalAppData) / L"Programs" / L"Soluthm" : existingInstall;

    if (!createWindow(false)) return 1;
    if (verb == L"--uninstall-run") {
        if (!core::hasInstallation(installFolder)) { inform(L"삭제할 설치를 찾지 못했습니다.", MB_ICONWARNING); return 1; }
        uninstallOnly = true;
        waitForProcess(wait);
        prepareRemovePage(installFolder);
        showPage(Remove);
    } else if (verb == L"--apply-update") {
        update::Release release{options[L"--version"], options[L"--url"], options[L"--sha"], std::wcstoull(options[L"--size"].c_str(), nullptr, 10)};
        if (!release.url.starts_with(update::downloadPrefix) || !update::hexDigest(release.sha256) || !core::hasInstallation(installFolder)) return 1;
        startDownload(release, wait);
    } else if (verb == L"--update") {
        if (!payload) return 1;
        startUpdate(wait);
    } else if (verb == L"--check") {
        if (!core::hasInstallation(installFolder)) { inform(L"설치 프로그램으로 설치한 폴더에서만 업데이트할 수 있습니다."); return 0; }
        launcherProcess = wait;
        startManualCheck();
    } else if (payload) {
        showPage(Welcome);
    } else {
        if (!core::hasInstallation(installFolder)) { inform(L"설치 파일이 손상되었거나 설치 내용이 담겨 있지 않습니다.", MB_ICONWARNING); return 1; }
        maintenance = true;
        showPage(Maintain);
    }
    ShowWindow(window, show);
    SetForegroundWindow(window);
    return messageLoop();
}
} // namespace

int WINAPI wWinMain(HINSTANCE module, HINSTANCE, PWSTR, int show) {
    instance = module;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int code = 1;
    try {
        code = run(show);
    } catch (const std::exception&) {
        MessageBoxW(nullptr, L"설치 프로그램을 시작하지 못했습니다. 폴더 접근 권한을 확인하세요.", windowTitle, MB_ICONERROR);
    }
    CoUninitialize();
    return code;
}
