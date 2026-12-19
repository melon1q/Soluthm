#pragma once
#include "SongLibrary.h"
#include "SongLibrarySources.h"
#include <objbase.h>
#include <charconv>
#include <memory>
#include <sstream>
#include <stop_token>
#include <system_error>

namespace bms::drop_import {
namespace fs = std::filesystem;

constexpr uintmax_t maxBytes = 4ull * 1024 * 1024 * 1024;
constexpr size_t maxEntries = 50'000;
constexpr size_t maxDropItems = 128;

enum Kind : unsigned { Song = 1, Skin = 2 };
struct Result {
    size_t songs{}, skins{};
    std::vector<std::wstring> errors;
};
using JsonSkin = bool (*)(const fs::path&);

inline void checkCancelled(std::stop_token stop) {
    if (stop.stop_requested()) throw LibraryError(L"가져오기를 취소했습니다.");
}

inline DWORD attributes(const fs::path& path) {
    const DWORD value = GetFileAttributesW(path.c_str());
    if (value == INVALID_FILE_ATTRIBUTES || (value & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))
        throw LibraryError(L"파일을 읽을 수 없거나 링크가 포함되어 있습니다.");
    return value;
}

inline unsigned fileKind(const fs::path& path, JsonSkin jsonSkin) {
    if (isChartFile(path)) return Song;
    const auto ext = toLower(path.extension().wstring());
    if (ext == L".lr2skin" || ext == L".lr2ss" || ext == L".luaskin" || ext == L".semaskin" ||
        (ext == L".json" && jsonSkin && jsonSkin(path))) return Skin;
    return 0;
}

struct DisposeHandle {
    void operator()(void* handle) const { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, DisposeHandle>;

// Windows supplies bsdtar. Invoke it directly so archive names never reach a command shell.
inline std::string runTar(const fs::path& directory, const std::wstring& arguments, std::stop_token stop) {
    wchar_t system[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH) throw LibraryError(L"Windows 압축 해제 도구를 찾을 수 없습니다.");
    const auto tar = fs::path(system) / L"tar.exe";
    auto command = L"\"" + tar.wstring() + L"\" " + arguments;
    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    HANDLE read{}, write{};
    if (!CreatePipe(&read, &write, &inheritable, 0))
        throw LibraryError(L"압축 파일 검사에 필요한 파이프를 열 수 없습니다.");
    Handle pipeRead(read), pipeWrite(write);
    Handle nullFile(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &inheritable, OPEN_EXISTING, 0, nullptr));
    if (!SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0) || nullFile.get() == INVALID_HANDLE_VALUE)
        throw LibraryError(L"압축 해제 도구를 준비할 수 없습니다.");
    STARTUPINFOW startup{sizeof(startup)};
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = startup.hStdError = nullFile.get();
    startup.hStdOutput = write;
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(tar.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
        directory.c_str(), &startup, &info))
        throw LibraryError(L"Windows tar.exe를 실행할 수 없습니다.");
    Handle process(info.hProcess), thread(info.hThread);
    pipeWrite.reset();

    std::string output;
    try {
        char buffer[8192];
        for (;;) {
            checkCancelled(stop);
            DWORD available{};
            if (!PeekNamedPipe(read, nullptr, 0, nullptr, &available, nullptr)) {
                if (GetLastError() == ERROR_BROKEN_PIPE) break;
                throw LibraryError(L"압축 해제 도구의 출력을 읽을 수 없습니다.");
            }
            if (!available) {
                if (WaitForSingleObject(process.get(), 50) != WAIT_OBJECT_0) continue;
                if (!PeekNamedPipe(read, nullptr, 0, nullptr, &available, nullptr) || !available) break;
            }
            DWORD got{};
            if (!ReadFile(read, buffer, std::min<DWORD>(available, sizeof(buffer)), &got, nullptr))
                throw LibraryError(L"압축 해제 도구의 출력을 읽을 수 없습니다.");
            if (output.size() + got > 16 * 1024 * 1024)
                throw LibraryError(L"압축 파일 목록이 너무 큽니다.");
            output.append(buffer, got);
        }
        while (WaitForSingleObject(process.get(), 50) == WAIT_TIMEOUT) checkCancelled(stop);
        DWORD code{};
        if (!GetExitCodeProcess(process.get(), &code) || code != 0)
            throw LibraryError(L"압축 파일을 읽거나 해제할 수 없습니다. 파일 형식, 암호 설정 또는 남은 공간을 확인하세요.");
    } catch (...) {
        TerminateProcess(process.get(), 1);
        WaitForSingleObject(process.get(), INFINITE);
        throw;
    }
    return output;
}

inline bool safeArchiveName(std::string_view encoded) {
    std::string name;
    for (size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] != '\\') { name.push_back(encoded[i]); continue; }
        if (encoded.size() - i < 4) return false;
        unsigned byte{};
        for (size_t j = 1; j <= 3; ++j) {
            const char digit = encoded[i + j];
            if (digit < '0' || digit > '7') return false;
            byte = byte * 8 + (digit - '0');
        }
        if (byte > 255) return false;
        name.push_back(static_cast<char>(byte));
        i += 3;
    }
    // The Windows build of bsdtar writes mtree names in the active ANSI code page.
    const auto decode = [&](UINT codePage) {
        const int size = static_cast<int>(name.size());
        const int chars = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, name.data(), size, nullptr, 0);
        std::wstring path(chars, L' ');
        if (chars) MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, name.data(), size, path.data(), chars);
        return path;
    };
    auto path = decode(CP_ACP);
    if (path.empty()) path = decode(CP_UTF8);
    std::wstring_view rest(path);
    if (rest == L".") return true;
    if (rest.starts_with(L"./")) rest.remove_prefix(2);
    if (rest.ends_with(L'/')) rest.remove_suffix(1);
    size_t depth{};
    while (!rest.empty()) {
        const auto slash = rest.find(L'/');
        const auto part = rest.substr(0, slash);
        if (++depth > 32 || part.empty() || part.back() == L'.' || part.back() == L' ' ||
            part.find_first_of(L"\\:\"<>|?*") != part.npos ||
            std::any_of(part.begin(), part.end(), [](wchar_t c) { return c < 32; })) return false;
        auto stem = part.substr(0, part.find(L'.'));
        while (stem.ends_with(L' ')) stem.remove_suffix(1);
        const auto device = toLower(std::wstring(stem));
        if (device == L"con" || device == L"prn" || device == L"aux" || device == L"nul" ||
            device == L"conin$" || device == L"conout$" ||
            (device.size() == 4 && (device.starts_with(L"com") || device.starts_with(L"lpt")) &&
                std::wstring_view(L"0123456789¹²³").find(device.back()) != std::wstring_view::npos)) return false;
        if (slash == rest.npos) return true;
        rest.remove_prefix(slash + 1);
    }
    return false;
}

inline void checkArchive(const std::string& manifest) {
    std::istringstream input(manifest);
    std::string line;
    if (!std::getline(input, line) || (line != "#mtree" && line != "#mtree\r"))
        throw LibraryError(L"압축 파일 목록을 확인할 수 없습니다.");
    size_t count{};
    uintmax_t bytes{};
    while (std::getline(input, line)) {
        if (line.empty()) continue;
        std::istringstream entry(line);
        std::string name, item, type;
        uintmax_t size{};
        bool sizeFound = false;
        entry >> name;
        if (++count > maxEntries) throw LibraryError(L"압축 파일의 항목 수가 너무 많습니다.");
        if (!safeArchiveName(name)) throw LibraryError(L"압축 파일에 사용할 수 없는 경로가 있습니다.");
        while (entry >> item) {
            if (item.starts_with("type=")) type = item.substr(5);
            if (item.starts_with("size=")) {
                const char* end = item.data() + item.size();
                const auto parsed = std::from_chars(item.data() + 5, end, size);
                sizeFound = parsed.ec == std::errc{} && parsed.ptr == end;
            }
        }
        if (type == "dir") continue;
        if (type != "file" || !sizeFound) throw LibraryError(L"압축 파일에 일반 파일이나 폴더 이외의 항목이 있습니다.");
        if (size > maxBytes - bytes) throw LibraryError(L"압축 해제 크기가 4 GiB를 초과합니다.");
        bytes += size;
    }
    if (!count) throw LibraryError(L"비어 있는 압축 파일입니다.");
}

inline bool archiveFile(const fs::path& path) {
    const auto ext = toLower(path.extension().wstring());
    return ext == L".zip" || ext == L".7z" || ext == L".rar" || ext == L".tar" || ext == L".tgz" ||
        ext == L".gz" || ext == L".bz2" || ext == L".xz" || ext == L".tbz2" || ext == L".txz" || ext == L".zst";
}

inline void extract(const fs::path& source, const fs::path& target, std::stop_token stop) {
    Handle contents(CreateFileW(source.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
    if (contents.get() == INVALID_HANDLE_VALUE) throw LibraryError(L"압축 파일을 열 수 없습니다.");
    if (fs::file_size(source) > maxBytes) throw LibraryError(L"압축 파일이 4 GiB를 초과합니다.");
    checkArchive(runTar(target, L"-cf - --format mtree \"@" + source.wstring() + L"\"", stop));
    runTar(target, L"-xkf \"" + source.wstring() +
        L"\" --no-same-owner --no-same-permissions --no-acls --no-xattrs --no-fflags", stop);
}

struct Contents {
    unsigned kind{}, directKind{};
    std::vector<std::pair<fs::path, Contents>> folders;
};

inline Contents inspect(const fs::path& folder, JsonSkin jsonSkin, std::stop_token stop, size_t& entries,
    uintmax_t& bytes, bool extracted, unsigned depth = 0) {
    Contents result;
    for (const auto& item : fs::directory_iterator(folder)) {
        checkCancelled(stop);
        if (++entries > maxEntries || depth >= 32) throw LibraryError(L"가져올 항목 수 또는 폴더 깊이가 한도를 초과합니다.");
        const auto flags = attributes(item.path());
        if (flags & FILE_ATTRIBUTE_DIRECTORY) {
            auto child = inspect(item.path(), jsonSkin, stop, entries, bytes, extracted, depth + 1);
            result.kind |= child.kind;
            if (child.kind) result.folders.emplace_back(item.path(), std::move(child));
        } else {
            if (extracted && fs::hard_link_count(item.path()) > 1)
                throw LibraryError(L"압축 파일에 하드 링크가 포함되어 있습니다.");
            const auto size = item.file_size();
            if (size > maxBytes - bytes) throw LibraryError(L"가져올 파일의 합계가 4 GiB를 초과합니다.");
            bytes += size;
            result.directKind |= fileKind(item.path(), jsonSkin);
        }
    }
    result.kind |= result.directKind;
    return result;
}

struct Package { fs::path path, name; unsigned kind; };

inline void choosePackages(const fs::path& folder, const fs::path& name, const Contents& contents, std::vector<Package>& out) {
    if (contents.kind == Song || contents.kind == Skin) {
        out.push_back({folder, name, contents.kind});
    } else if (contents.kind) {
        if (contents.directKind) throw LibraryError(L"곡과 스킨을 각각의 폴더에 나눠서 가져오세요.");
        for (const auto& [path, child] : contents.folders) choosePackages(path, path.filename(), child, out);
    }
}

inline std::wstring packageName(const fs::path& source, bool archive) {
    auto name = source.filename();
    if (archive) {
        name = name.stem();
        if (toLower(name.extension().wstring()) == L".tar") name = name.stem();
    }
    return name.empty() ? L"Imported" : name.wstring();
}

inline void copyFolder(const fs::path& source, const fs::path& dest, std::stop_token stop) {
    fs::create_directory(dest);
    const auto progress = [](LARGE_INTEGER, LARGE_INTEGER, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE, LPVOID context) -> DWORD {
        return static_cast<std::stop_token*>(context)->stop_requested() ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
    };
    for (const auto& item : fs::recursive_directory_iterator(source)) {
        checkCancelled(stop);
        const auto target = dest / item.path().lexically_relative(source);
        if (attributes(item.path()) & FILE_ATTRIBUTE_DIRECTORY) fs::create_directory(target);
        else if (!CopyFileExW(item.path().c_str(), target.c_str(), progress, &stop, nullptr, COPY_FILE_FAIL_IF_EXISTS | COPY_FILE_COPY_SYMLINK))
            throw LibraryError(L"파일을 복사할 수 없습니다: " + item.path().filename().wstring());
    }
}

inline void publish(const fs::path& staging, const fs::path& root, const fs::path& name) {
    fs::create_directories(root);
    attributes(root);
    auto base = name.wstring().substr(0, 100);
    while (base.ends_with(L' ') || base.ends_with(L'.')) base.pop_back();
    if (base.empty()) base = L"Imported";
    for (unsigned suffix = 1; suffix <= 1000; ++suffix) {
        const auto target = root / (suffix == 1 ? base : base + L" (" + std::to_wstring(suffix) + L")");
        if (MoveFileExW(staging.c_str(), target.c_str(), 0)) return;
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS && !fs::exists(target))
            throw std::system_error(error, std::system_category());
    }
    throw LibraryError(L"같은 이름의 폴더가 너무 많습니다.");
}

inline Result run(const std::vector<fs::path>& paths, const fs::path& install, JsonSkin jsonSkin, std::stop_token stop) {
    Result result;
    const auto songs = install / L"Songs", theme = install / L"Theme";
    std::vector<fs::path> copied;
    for (const auto& source : paths) {
        if (stop.stop_requested()) break;
        try {
            const bool folder = (attributes(source) & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const bool archived = !folder && archiveFile(source);
            const unsigned explicitKind = folder || archived ? 0 : fileKind(source, jsonSkin);
            if (!folder && !archived && !explicitKind) throw LibraryError(L"지원하는 곡, 스킨 또는 압축 파일이 아닙니다.");
            const auto origin = libraryResolvedPath(folder || archived ? source : source.parent_path());
            if (!archived && std::any_of(copied.begin(), copied.end(), [&](const auto& old) { return libraryContains(old, origin); })) continue;
            if (!archived && (libraryContains(origin, songs) || libraryContains(origin, theme)) &&
                !libraryContains(songs, origin) && !libraryContains(theme, origin))
                throw LibraryError(L"Songs 또는 Theme을 포함한 폴더는 복사할 수 없습니다.");

            GUID id{};
            wchar_t unique[40]{};
            if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, unique, static_cast<int>(std::size(unique))))
                throw LibraryError(L"임시 폴더 이름을 만들 수 없습니다.");
            const auto stage = install / (std::wstring(L".importing-") + unique);
            if (!fs::create_directory(stage)) throw LibraryError(L"임시 폴더를 만들 수 없습니다.");
            struct Cleanup {
                fs::path path;
                ~Cleanup() { std::error_code error; fs::remove_all(path, error); }
            } cleanup{stage};
            const auto extracted = stage / L"archive";
            if (archived) {
                fs::create_directory(extracted);
                extract(origin, extracted, stop);
            }
            const auto scan = archived ? extracted : origin;
            size_t entries{};
            uintmax_t bytes{};
            auto contents = inspect(scan, jsonSkin, stop, entries, bytes, archived);
            if (explicitKind) contents.kind = explicitKind;
            std::vector<Package> packages;
            choosePackages(scan, packageName(origin, archived), contents, packages);
            if (packages.empty()) throw LibraryError(L"곡 채보나 스킨 파일이 없습니다.");
            for (const auto& package : packages) {
                checkCancelled(stop);
                const auto& root = package.kind == Song ? songs : theme;
                if (!libraryContains(root, package.path)) {
                    if (archived) publish(package.path, root, package.name);
                    else {
                        const auto working = stage / L"copy";
                        copyFolder(package.path, working, stop);
                        checkCancelled(stop);
                        publish(working, root, package.name);
                    }
                }
                ++(package.kind == Song ? result.songs : result.skins);
            }
            if (!archived) copied.push_back(origin);
        } catch (const LibraryError& error) {
            if (!stop.stop_requested()) result.errors.push_back(source.filename().wstring() + L" — " + error.message);
        } catch (const std::system_error&) {
            result.errors.push_back(source.filename().wstring() + L" — 파일을 복사하거나 저장할 수 없습니다. 경로와 쓰기 권한을 확인하세요.");
        }
    }
    return result;
}
} // namespace bms::drop_import
