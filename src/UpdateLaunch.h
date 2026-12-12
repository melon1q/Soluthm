#pragma once
// The game's and the launcher's side of automatic updates: ask the installed maintenance exe whether
// it is taking over. Does nothing unless the installer put this copy here and "automatic" was chosen,
// so an unzipped copy, a development build and the tests never reach the network.
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <string>

namespace soluthm::update {
inline constexpr DWORD exitUpdating = 10;
// Set by the updater on the program it restarts, so a failed update cannot repeat itself.
inline constexpr wchar_t skipVariable[] = L"SOLUTHM_SKIP_UPDATE";
// lParam of the WM_CLOSE the updater sends the game it is about to update: the game closes without asking,
// since the updater waits only so long for it.
inline constexpr LPARAM closeForUpdate = 0x55504454;

inline bool automaticUpdateWanted(const std::filesystem::path& folder, const std::filesystem::path& settings) {
    std::error_code error;
    if (GetEnvironmentVariableW(skipVariable, nullptr, 0)) return false;
    if (!std::filesystem::is_regular_file(folder / L"install-manifest.txt", error) ||
        !std::filesystem::is_regular_file(folder / L"SoluthmMaintenance.exe", error)) return false;
    wchar_t mode[16]{};
    GetPrivateProfileStringW(L"Update", L"Mode", L"", mode, 16, settings.c_str());
    return std::wstring_view(mode) == L"auto";
}

// True when the caller must exit now: an update is installing and will start `program` again.
// A run with command line arguments is never interrupted.
inline bool runStartupCheck(const std::filesystem::path& folder, const std::filesystem::path& settings,
                            const wchar_t* program) {
    int count{};
    if (auto** arguments = CommandLineToArgvW(GetCommandLineW(), &count)) LocalFree(arguments);
    if (count > 1 || !automaticUpdateWanted(folder, settings)) return false;
    const auto maintenance = folder / L"SoluthmMaintenance.exe";
    std::wstring command = L"\"" + maintenance.wstring() + L"\" --auto-check --app " + program +
        L" --wait-pid " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(maintenance.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, folder.c_str(), &startup, &process))
        return false;
    CloseHandle(process.hThread);
    // The check itself gives up after a few seconds; this only guards against it hanging.
    DWORD code{};
    const bool updating = WaitForSingleObject(process.hProcess, 8000) == WAIT_OBJECT_0 &&
        GetExitCodeProcess(process.hProcess, &code) && code == exitUpdating;
    CloseHandle(process.hProcess);
    return updating;
}
} // namespace soluthm::update
