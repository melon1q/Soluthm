#pragma once
// Beta crash reporting: a minidump plus a short text report on an unhandled exception,
// std::terminate, abort, a pure virtual call or a CRT invalid parameter, and a small session
// log. Everything goes under <settings folder>/Crashes and <settings folder>/Logs; nothing is
// sent anywhere. The next start shows where the report of the previous crash was written.
#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <iterator>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include "AppVersion.h"

namespace soluthm::crash {

namespace detail {
using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
    PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

// Fixed buffers: the handler must not allocate (the heap may be what broke).
inline wchar_t crashFolder[MAX_PATH]{};
inline wchar_t logFile[MAX_PATH]{};
inline wchar_t context[1024]{};
inline MiniDumpWriteDumpFn writeDump{};
inline std::atomic_flag handling = ATOMIC_FLAG_INIT;
inline SRWLOCK contextLock = SRWLOCK_INIT;

inline const wchar_t* exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return L"ACCESS_VIOLATION";
    case EXCEPTION_STACK_OVERFLOW: return L"STACK_OVERFLOW";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return L"INT_DIVIDE_BY_ZERO";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return L"ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return L"IN_PAGE_ERROR";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return L"ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_PRIV_INSTRUCTION: return L"PRIV_INSTRUCTION";
    case 0xE06D7363: return L"C++ exception";
    case 0xC0000409: return L"STACK_BUFFER_OVERRUN / fail-fast";
    default: return L"";
    }
}

inline void moduleOf(const void* address, wchar_t* name, DWORD size, DWORD_PTR& offset) {
    name[0] = 0; offset = 0;
    HMODULE module{};
    if (address && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCWSTR>(address), &module) && module) {
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameW(module, path, MAX_PATH)) {
            const wchar_t* slash = std::wcsrchr(path, L'\\');
            wcsncpy_s(name, size, slash ? slash + 1 : path, _TRUNCATE);
        }
        offset = reinterpret_cast<DWORD_PTR>(address) - reinterpret_cast<DWORD_PTR>(module);
    }
}

inline void writeUtf8(HANDLE file, const wchar_t* text) {
    char buffer[4096];
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, buffer, sizeof(buffer), nullptr, nullptr);
    if (length > 1) { DWORD written{}; WriteFile(file, buffer, DWORD(length - 1), &written, nullptr); }
}

inline void appendLogLine(const wchar_t* line) {
    if (!logFile[0]) return;
    const HANDLE file = CreateFileW(logFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME now{}; GetLocalTime(&now);
    wchar_t stamp[64];
    swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u:%02u.%03u  ", now.wYear, now.wMonth, now.wDay,
        now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    writeUtf8(file, stamp); writeUtf8(file, line); writeUtf8(file, L"\r\n");
    CloseHandle(file);
}

// reason: a short label when there is no SEH record (terminate, abort, ...).
inline void writeReport(EXCEPTION_POINTERS* exception, const wchar_t* reason) {
    if (handling.test_and_set()) return; // first crash only; others wait for the process to end
    if (!crashFolder[0]) return;
    CreateDirectoryW(crashFolder, nullptr);
    SYSTEMTIME now{}; GetLocalTime(&now);
    wchar_t base[MAX_PATH], dumpPath[MAX_PATH], textPath[MAX_PATH];
    swprintf_s(base, L"%s\\Soluthm-%04u%02u%02u-%02u%02u%02u-%lu", crashFolder, now.wYear, now.wMonth, now.wDay,
        now.wHour, now.wMinute, now.wSecond, GetCurrentProcessId());
    swprintf_s(dumpPath, L"%s.dmp", base);
    swprintf_s(textPath, L"%s.txt", base);

    bool dumped = false;
    if (writeDump) {
        const HANDLE dump = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (dump != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
            const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory |
                MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
            dumped = writeDump(GetCurrentProcess(), GetCurrentProcessId(), dump, type, exception ? &info : nullptr, nullptr, nullptr) != FALSE;
            CloseHandle(dump);
            if (!dumped) DeleteFileW(dumpPath);
        }
    }

    wchar_t line[2048];
    const HANDLE text = CreateFileW(textPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (text != INVALID_HANDLE_VALUE) {
        writeUtf8(text, L"\xFEFF"); // BOM so Notepad shows Korean paths correctly
        swprintf_s(line, L"Soluthm %s crash report\r\n", SOLUTHM_VERSION_WTEXT); writeUtf8(text, line);
        swprintf_s(line, L"Time: %04u-%02u-%02u %02u:%02u:%02u\r\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
        writeUtf8(text, line);
        if (exception && exception->ExceptionRecord) {
            const auto* record = exception->ExceptionRecord;
            wchar_t module[MAX_PATH]; DWORD_PTR offset{};
            moduleOf(record->ExceptionAddress, module, MAX_PATH, offset);
            swprintf_s(line, L"Exception: 0x%08lX %s\r\nAddress: %s+0x%llX\r\n", record->ExceptionCode,
                exceptionName(record->ExceptionCode), module[0] ? module : L"?", static_cast<unsigned long long>(offset));
            writeUtf8(text, line);
            if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
                swprintf_s(line, L"Access: %s 0x%llX\r\n", record->ExceptionInformation[0] == 0 ? L"read" :
                    record->ExceptionInformation[0] == 1 ? L"write" : L"execute",
                    static_cast<unsigned long long>(record->ExceptionInformation[1]));
                writeUtf8(text, line);
            }
        } else {
            swprintf_s(line, L"Reason: %s\r\n", reason ? reason : L"unknown"); writeUtf8(text, line);
        }
        swprintf_s(line, L"Thread: %lu\r\nDump: %s\r\n", GetCurrentThreadId(), dumped ? dumpPath : L"(not written)");
        writeUtf8(text, line);
        AcquireSRWLockShared(&contextLock);
        swprintf_s(line, L"Context: %s\r\n", context[0] ? context : L"-");
        ReleaseSRWLockShared(&contextLock);
        writeUtf8(text, line);
        writeUtf8(text, L"\r\n이 폴더의 .txt와 .dmp 파일을 함께 보내 주세요.\r\n");
        CloseHandle(text);
        // The next start reads this marker and tells the player where the report is.
        wchar_t marker[MAX_PATH];
        swprintf_s(marker, L"%s\\last-crash.txt", crashFolder);
        const HANDLE markerFile = CreateFileW(marker, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (markerFile != INVALID_HANDLE_VALUE) { writeUtf8(markerFile, textPath); CloseHandle(markerFile); }
    }
    swprintf_s(line, L"CRASH %s -> %s", exception && exception->ExceptionRecord ?
        exceptionName(exception->ExceptionRecord->ExceptionCode) : (reason ? reason : L"unknown"), textPath);
    appendLogLine(line);
}

inline LONG WINAPI unhandledFilter(EXCEPTION_POINTERS* exception) {
    writeReport(exception, nullptr);
    return EXCEPTION_EXECUTE_HANDLER;
}

[[noreturn]] inline void reportAndExit(const wchar_t* reason) {
    writeReport(nullptr, reason);
    TerminateProcess(GetCurrentProcess(), 3);
    std::_Exit(3);
}

inline void onTerminate() { reportAndExit(L"std::terminate (uncaught C++ exception)"); }
inline void onAbort(int) { reportAndExit(L"abort()"); }
inline void onPureCall() { reportAndExit(L"pure virtual call"); }
inline void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    reportAndExit(L"CRT invalid parameter");
}

inline std::wstring readUtf8File(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return {};
    std::wstring text(bytes.size(), L'\0');
    const int length = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), int(bytes.size()), text.data(), int(text.size()));
    text.resize(length > 0 ? size_t(length) : 0);
    return text;
}
} // namespace detail

// Call once, early, from the UI thread. settingsFolder is usually %APPDATA%\BmsPlayer.
// Returns the report path of a crash from the previous run (empty when there was none).
inline std::filesystem::path install(const std::filesystem::path& settingsFolder) {
    using namespace detail;
    std::error_code error;
    const auto crashes = settingsFolder / L"Crashes";
    const auto logs = settingsFolder / L"Logs";
    std::filesystem::create_directories(crashes, error);
    std::filesystem::create_directories(logs, error);
    wcsncpy_s(crashFolder, crashes.c_str(), _TRUNCATE);
    const auto log = logs / L"soluthm.log";
    // Keep one previous log; a session log is small, so 1 MiB holds many runs.
    if (std::filesystem::file_size(log, error) > (1u << 20) && !error) {
        std::filesystem::rename(log, logs / L"soluthm.old.log", error);
    }
    wcsncpy_s(logFile, log.c_str(), _TRUNCATE);

    if (const HMODULE dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    }
    ULONG guarantee = 64 * 1024; // room for the handler after a stack overflow
    SetThreadStackGuarantee(&guarantee);
    SetUnhandledExceptionFilter(unhandledFilter);
    std::set_terminate(onTerminate);
    std::signal(SIGABRT, onAbort);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _set_purecall_handler(onPureCall);
    _set_invalid_parameter_handler(onInvalidParameter);

    std::filesystem::path previous;
    const auto marker = crashes / L"last-crash.txt";
    if (std::filesystem::exists(marker, error)) {
        previous = readUtf8File(marker);
        std::filesystem::remove(marker, error);
    }
    return previous;
}

// What the player was doing (screen, chart path, ...). Shown in the crash report.
inline void setContext(std::wstring_view text) {
    using namespace detail;
    AcquireSRWLockExclusive(&contextLock);
    const size_t count = std::min(text.size(), std::size(context) - 1);
    std::wmemcpy(context, text.data(), count);
    context[count] = 0;
    ReleaseSRWLockExclusive(&contextLock);
}

inline void log(std::wstring_view text) {
    std::wstring line(text);
    detail::appendLogLine(line.c_str());
}

// One line describing this machine and build, for the session log.
inline std::wstring systemSummary() {
    std::wstring summary = L"Soluthm " SOLUTHM_VERSION_WTEXT L" (built " __DATE__ L")";
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (const auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) {
            OSVERSIONINFOW version{sizeof(version)};
            if (rtlGetVersion(&version) == 0) {
                summary += L" | Windows " + std::to_wstring(version.dwMajorVersion) + L"." +
                    std::to_wstring(version.dwMinorVersion) + L"." + std::to_wstring(version.dwBuildNumber);
            }
        }
    }
    DISPLAY_DEVICEW device{sizeof(device)};
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); ++i) {
        if (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) { summary += L" | GPU "; summary += device.DeviceString; break; }
        device = DISPLAY_DEVICEW{sizeof(device)};
    }
    DEVMODEW mode{}; mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode)) {
        summary += L" | " + std::to_wstring(mode.dmPelsWidth) + L"x" + std::to_wstring(mode.dmPelsHeight) +
            L"@" + std::to_wstring(mode.dmDisplayFrequency) + L"Hz";
    }
    return summary;
}

} // namespace soluthm::crash
