// SoluthmMaintenance: the part of installing that needs the game's own code. The setup itself is the
// NSIS script Soluthm.nsi, which calls --check-folder, --install and --remove and then opens --setup
// (song folders, skin, keys). Installed next to the game it also checks for and applies updates.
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

constexpr wchar_t windowTitle[] = L"Soluthm 설정";
constexpr wchar_t uninstallerName[] = L"Uninstall.exe"; // written by Soluthm.nsi
constexpr int clientWidth = 700, clientHeight = 520;
constexpr UINT doneMessage = WM_APP + 1;
constexpr UINT_PTR padTimer = 1;

// Songs..Summary are the setup steps, in order.
enum Page { Songs, Skin, Keys, Summary, Progress, Maintain };
enum Control {
    IdBack = 100, IdNext, IdCancel,
    IdSongList, IdSongAdd, IdSongRemove,
    IdSkinKeep, IdSkinLr2, IdSkinSoluthm, IdSkinTheme, IdThemePath, IdThemeBrowse,
    IdKeyMode, IdKeyList, IdKeyBind, IdKeyDefaults, IdKeyStatus,
    IdUpdateMode, IdSummary, IdProgressText, IdProgressBar,
    IdMaintainSetup, IdCheckUpdate, IdMaintainRemove
};
enum class Job { None, Save, Check, ApplyUpdate };

struct JobResult {
    bool ok{};
    std::wstring message;
    std::optional<update::Release> release; // Job::Check
};

HINSTANCE instance;
HWND window;
HFONT font, titleFont;
int page = Songs;
std::vector<std::pair<HWND, int>> controls; // control, page (-1: always shown)
Job job = Job::None;
std::thread worker;
std::atomic_bool cancelled{};
std::mutex resultMutex;
JobResult jobResult;

fs::path self, settings, installFolder, appToRestart;
core::Current current;
bool maintenance{};      // the maintenance window, which setup and a check return to
DWORD launcherProcess{}; // closed before an update it asked for
std::vector<fs::path> songRoots;
bms::KeyProfiles keys;
std::array<bool, 5> keyModes{};
bms::controller::Config padConfig;
bool padChanged{};
bms::controller::Device pad; // only read here; padConfig is what gets saved
bms::controller::Sample padBaseline;
int keyMode = 1, listening = -1;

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
bool sameFolder(const fs::path& a, const fs::path& b) { return !a.empty() && !b.empty() && bms::libraryPathKey(a) == bms::libraryPathKey(b); }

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
        if (owner == DWORD(target) && IsWindowVisible(top)) PostMessageW(top, WM_CLOSE, 0, 0);
        return TRUE;
    }, LPARAM(id));
}

// ---- pages -------------------------------------------------------------------------------------------
void updateButtons() {
    const bool wizard = page <= Summary;
    ShowWindow(item(IdBack), wizard && page != Songs ? SW_SHOW : SW_HIDE);
    ShowWindow(item(IdNext), wizard ? SW_SHOW : SW_HIDE);
    setText(IdNext, page == Summary ? L"저장" : L"다음 >");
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

// Fills the pages from the settings file, so that going through them again changes nothing by itself.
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
    setText(IdThemePath, L"");
    setText(IdKeyStatus, L"");
}

core::SkinChoice skinChoice() {
    return checked(IdSkinLr2) ? core::SkinChoice::BundledLr2 : checked(IdSkinSoluthm) ? core::SkinChoice::Soluthm :
        checked(IdSkinTheme) ? core::SkinChoice::Theme : core::SkinChoice::Keep;
}

std::wstring summary() {
    std::wstring out = L"곡 폴더\r\n";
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
    return out;
}

// ---- jobs --------------------------------------------------------------------------------------------
void startJob(Job kind, const std::wstring& caption, std::function<JobResult()> work) {
    if (worker.joinable()) worker.join();
    job = kind;
    cancelled = false;
    setText(IdProgressText, caption);
    SendMessageW(item(IdProgressBar), PBM_SETMARQUEE, TRUE, 30);
    showPage(Progress);
    EnableWindow(item(IdCancel), kind != Job::Save);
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

void startSave() {
    core::Setup setup;
    if (songRoots != current.songRoots) setup.songRoots = songRoots;
    setup.skin = skinChoice();
    setup.keys = keys;
    setup.keyModes = keyModes;
    if (padChanged) setup.controller = padConfig;
    setup.controllerDevice = pad.deviceId;
    setup.autoUpdate = SendMessageW(item(IdUpdateMode), CB_GETCURSEL, 0, 0) == 0;
    const fs::path themeSource = setup.skin == core::SkinChoice::Theme ? fs::path(text(item(IdThemePath))) : fs::path();
    startJob(Job::Save, L"설정을 저장하는 중...", [setup, themeSource]() mutable -> JobResult {
        if (gameIsRunning()) return {false, L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 저장하세요."};
        std::wstring error, warning;
        if (setup.skin == core::SkinChoice::Theme) {
            if (const auto name = core::importTheme(themeSource, installFolder, error)) setup.theme = *name;
            else { setup.skin = core::SkinChoice::Keep; warning = L"스킨을 가져오지 못해 스킨은 바꾸지 않았습니다: " + error; }
        }
        if (!core::applySettings(settings, installFolder, setup, error)) return {false, error};
        return {true, warning};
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
        setText(IdProgressText, release.version + L" 버전을 설치하는 중...");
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
    EnableWindow(item(IdCancel), TRUE);
    switch (finished) {
    case Job::Save:
        if (!outcome.ok) {
            inform(outcome.message, MB_ICONWARNING);
            showPage(Summary);
            break;
        }
        if (!outcome.message.empty()) inform(outcome.message, MB_ICONWARNING);
        if (maintenance) {
            inform(L"설정을 저장했습니다.");
            showPage(Maintain);
        } else DestroyWindow(window); // the setup goes on to its last page
        break;
    case Job::ApplyUpdate:
        // A cancelled or failed update leaves the installed version, which starts again either way.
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
void startSetup() {
    loadCurrent();
    showPage(Songs);
}
void showKeys() {
    showPage(Keys);
    pad.reconnect(window);
    refreshKeys();
}
void next() {
    switch (page) {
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
        showKeys();
        break;
    case Keys: setText(IdSummary, summary()); showPage(Summary); break;
    case Summary: startSave(); break;
    }
}
void back() {
    if (page == Summary) showKeys();
    else if (page > Songs && page < Summary) showPage(page - 1);
}
void cancel() {
    if (job == Job::Save) return; // a few seconds, and half saved is worse
    if (job != Job::None) {
        if (IsWindowEnabled(item(IdCancel))) { cancelled = true; setText(IdProgressText, L"취소하는 중..."); }
        return;
    }
    if (page == Maintain) DestroyWindow(window);
    else if (ask(L"설정을 저장하지 않고 닫을까요?")) {
        if (maintenance) showPage(Maintain);
        else DestroyWindow(window);
    }
}

void command(int id, int notification) {
    switch (id) {
    case IdNext: next(); break;
    case IdBack: back(); break;
    case IdCancel: case IDCANCEL: cancel(); break;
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
    case IdMaintainSetup: startSetup(); break;
    case IdCheckUpdate: startManualCheck(); break;
    case IdMaintainRemove:
        if (launch(installFolder / uninstallerName, L"", installFolder)) DestroyWindow(window);
        else inform(L"제거 프로그램(Uninstall.exe)을 시작하지 못했습니다.", MB_ICONWARNING);
        break;
    }
}

void createControls() {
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

    heading(L"저장", Summary);
    label(L"업데이트 방식", 24, 70, 120, 24, Summary);
    HWND mode = add(L"COMBOBOX", L"", 150, 66, 526, 120, IdUpdateMode, Summary, CBS_DROPDOWNLIST | WS_TABSTOP);
    SendMessageW(mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"자동 (시작할 때 확인하고 묻지 않고 설치)"));
    SendMessageW(mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"수동 (런처에서 직접 확인)"));
    label(L"새 버전은 GitHub(melon1q/Soluthm)에서 받고 SHA-256을 확인합니다. 설치 파일에 코드 서명은 없습니다.", 24, 104, 652, 40, Summary);
    add(L"EDIT", L"", 24, 150, 652, 300, IdSummary, Summary, ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE);

    label(L"", 24, 150, 652, 50, Progress, IdProgressText);
    add(PROGRESS_CLASSW, L"", 24, 210, 652, 22, IdProgressBar, Progress, PBS_MARQUEE);

    heading(L"Soluthm 관리", Maintain);
    label((std::wstring(L"설치 버전 ") + SOLUTHM_VERSION_WTEXT + L"\n" + installFolder.wstring()).c_str(), 24, 70, 652, 60, Maintain);
    button(L"곡 폴더 · 스킨 · 키 설정", 24, 160, 240, IdMaintainSetup, Maintain);
    button(L"업데이트 확인", 24, 204, 240, IdCheckUpdate, Maintain);
    button(L"Soluthm 삭제...", 24, 248, 240, IdMaintainRemove, Maintain);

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
    case doneMessage: finishJob(); return 0;
    case WM_CLOSE: cancel(); return 0;
    case WM_DESTROY: cancelled = true; if (worker.joinable()) worker.join(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool createWindow() {
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    font = CreateFontW(-scaled(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
    titleFont = CreateFontW(-scaled(22), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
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
    AdjustWindowRectEx(&area, style, FALSE, WS_EX_CONTROLPARENT);
    window = CreateWindowExW(WS_EX_CONTROLPARENT, type.lpszClassName, windowTitle, style, CW_USEDEFAULT, CW_USEDEFAULT,
        area.right - area.left, area.bottom - area.top, nullptr, nullptr, instance, nullptr);
    if (!window) return false;
    createControls();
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

// ---- called by the setup script --------------------------------------------------------------------
int installFrom(const fs::path& source) {
    std::wstring error;
    const auto state = core::folderState(installFolder);
    soluthm::SettingsGate gate(settings);
    if (state == core::FolderState::Protected || state == core::FolderState::UseSubfolder)
        error = L"이 폴더에는 설치할 수 없습니다.\n" + installFolder.wstring();
    else if (!gate.acquire()) error = L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 설치하세요.";
    else if (core::installFiles(source, self, installFolder, error)) return 0;
    inform(error, MB_ICONWARNING);
    return 1;
}
int removeInstall(bool userData) {
    std::wstring error;
    soluthm::SettingsGate gate(settings);
    if (!gate.acquire()) error = L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 삭제하세요.";
    else if (core::uninstallFiles(installFolder, error)) {
        if (userData && !core::removeUserData(settings, error)) inform(error, MB_ICONWARNING);
        return 0;
    }
    inform(error, MB_ICONWARNING);
    return 1;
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
    const DWORD wait = DWORD(std::wcstoul(options[L"--wait-pid"].c_str(), nullptr, 10));
    // Only a bare file name of the install folder can be restarted.
    if (const auto app = fs::path(options[L"--app"]); !app.empty() && app.filename() == app && core::safeRelative(app.wstring())) appToRestart = app;
    installFolder = options[L"--dir"].empty() ? self.parent_path() : fs::path(options[L"--dir"]);
    // The setup's commands name their folder; without one they must not act on the exe's own.
    if ((verb == L"--check-folder" || verb == L"--install" || verb == L"--remove") && options[L"--dir"].empty()) return 1;

    if (verb == L"--check-folder") {
        const auto state = core::folderState(installFolder);
        return int(state != core::FolderState::Protected && gameIsRunning() ? core::FolderState::GameRunning : state);
    }
    if (verb == L"--install") return options[L"--source"].empty() ? 1 : installFrom(options[L"--source"]);
    if (verb == L"--remove") return removeInstall(options[L"--user-data"] == L"1");
    if (verb == L"--auto-check") return core::hasInstallation(installFolder) ? autoCheck(installFolder, wait) : 0;

    if (!createWindow()) return 1;
    if (!core::hasInstallation(installFolder)) {
        inform(L"설치 프로그램으로 설치한 폴더에서만 사용할 수 있습니다.", MB_ICONWARNING);
        return 1;
    }
    if (verb == L"--setup") {
        startSetup();
    } else if (verb == L"--apply-update") {
        update::Release release{options[L"--version"], options[L"--url"], options[L"--sha"], std::wcstoull(options[L"--size"].c_str(), nullptr, 10)};
        if (!release.url.starts_with(update::downloadPrefix) || !update::hexDigest(release.sha256)) return 1;
        startDownload(release, wait);
    } else if (verb == L"--check") {
        launcherProcess = wait;
        startManualCheck();
    } else {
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
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    int code = 1;
    try {
        code = run(show);
    } catch (const std::exception&) {
        MessageBoxW(nullptr, L"작업 중 오류가 발생했습니다.", windowTitle, MB_ICONWARNING);
    }
    if (com) CoUninitialize();
    return code;
}
