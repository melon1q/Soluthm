#pragma once
// What the setup (src/installer/Soluthm.nsi) leaves to the game's own code, with no window: checking
// the chosen folder, putting the files in place (all or nothing), removing them again, and writing the
// one-time settings in the game's own formats. See docs/Installer-2026-12-05.md.
#include "SharedStartupSettings.h"
#include "SongLibrarySources.h"
#include "skin/lr2/Lr2SkinLibrary.h"
#include <array>
#include <fstream>
#include <functional>
#include <optional>
#include <set>

namespace soluthm::installer {
namespace fs = std::filesystem;

inline constexpr wchar_t manifestName[] = L"install-manifest.txt";
inline constexpr wchar_t maintenanceName[] = L"SoluthmMaintenance.exe";
inline constexpr wchar_t backupExtension[] = L".soluthm-old";

inline std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(std::size_t(size > 0 ? size : 0), '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}
inline std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(std::size_t(size > 0 ? size : 0), L'\0');
    if (size > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), out.data(), size);
    return out;
}

// A path that stays inside the install folder: relative, no drive or stream, no "." or "..", and no
// part that Windows would silently rename.
inline bool safeRelative(const std::wstring& text) {
    if (text.empty() || text.size() > 400 || text.find(L':') != text.npos) return false;
    std::size_t begin = 0;
    for (;;) {
        const auto end = text.find_first_of(L"/\\", begin);
        const auto part = text.substr(begin, end == text.npos ? text.npos : end - begin);
        if (part.empty() || part == L"." || part == L".." || part.back() == L'.' || part.back() == L' ') return false;
        if (end == text.npos) return true;
        begin = end + 1;
    }
}

// ---- install folder ------------------------------------------------------------------------------
inline fs::path environmentFolder(const wchar_t* name) {
    wchar_t text[32768]{};
    const auto count = GetEnvironmentVariableW(name, text, 32768);
    return count && count < 32768 ? fs::path(text) : fs::path();
}
// The game writes next to its exe, so folders only an administrator can write to are refused.
inline bool protectedFolder(const fs::path& folder) {
    for (const auto* name : {L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"SystemRoot"})
        if (const auto root = environmentFolder(name); !root.empty() && bms::libraryContains(root, folder)) return true;
    return false;
}
inline bool hasInstallation(const fs::path& folder) {
    std::error_code error;
    return fs::is_regular_file(folder / manifestName, error);
}
// What an uninstall leaves behind: only the user's own songs and skins.
inline bool onlyUserFolders(const fs::path& folder) {
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().wstring();
        std::error_code status;
        if (!it->is_directory(status) || (_wcsicmp(name.c_str(), L"Songs") != 0 && _wcsicmp(name.c_str(), L"Theme") != 0)) return false;
    }
    return !error;
}
// A folder holding other things gets a "Soluthm" subfolder, so removing the game later cannot touch
// them. A portable (unzipped) copy of the game is installed over.
inline fs::path chooseInstallFolder(const fs::path& requested) {
    std::error_code error;
    const auto folder = fs::absolute(requested).lexically_normal();
    if (folder != folder.root_path()) {
        if (!fs::exists(folder, error) || onlyUserFolders(folder)) return folder;
        if (hasInstallation(folder) || fs::is_regular_file(folder / L"Soluthm.exe", error)) return folder;
    }
    return folder / L"Soluthm";
}
// The answer the setup gets for a folder: its exit code from --check-folder.
enum class FolderState { Ready = 0, Protected = 1, UseSubfolder = 2, PortableCopy = 3, GameRunning = 4 };
inline FolderState folderState(const fs::path& requested) {
    const auto folder = fs::absolute(requested).lexically_normal();
    const auto chosen = chooseInstallFolder(folder);
    if (protectedFolder(chosen)) return FolderState::Protected;
    if (chosen != folder) return FolderState::UseSubfolder;
    std::error_code error;
    return !hasInstallation(folder) && fs::is_regular_file(folder / L"Soluthm.exe", error) ? FolderState::PortableCopy : FolderState::Ready;
}

// ---- files ---------------------------------------------------------------------------------------
// Replaces files so that a failure leaves the folder as it was: what is already there is renamed
// aside first (which also works for a running exe) and put back unless commit() is reached.
class Replacement {
    struct Step { fs::path target, backup; };
    std::vector<Step> steps_;
    bool committed_{};
    std::uint64_t number_{GetTickCount64()};
public:
    Replacement() = default;
    Replacement(const Replacement&) = delete;
    bool write(const fs::path& target, const std::function<bool(std::ofstream&)>& content) {
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        Step step{target, {}};
        if (fs::exists(target, error)) {
            if (fs::is_directory(target, error)) return false;
            step.backup = target;
            step.backup += L"." + std::to_wstring(number_++) + backupExtension;
            if (!MoveFileExW(target.c_str(), step.backup.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
        }
        steps_.push_back(step);
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out || !content(out)) return false;
        out.close();
        return !out.fail();
    }
    void commit() {
        committed_ = true;
        std::error_code error;
        for (const auto& step : steps_)
            if (!step.backup.empty()) fs::remove(step.backup, error); // a running exe stays until next time
    }
    ~Replacement() {
        if (committed_) return;
        std::error_code error;
        for (auto step = steps_.rbegin(); step != steps_.rend(); ++step) {
            fs::remove(step->target, error);
            if (!step->backup.empty()) MoveFileExW(step->backup.c_str(), step->target.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }
};

inline std::vector<std::wstring> readManifest(const fs::path& folder) {
    std::vector<std::wstring> files;
    std::ifstream in(folder / manifestName, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        const auto path = wide(line);
        if (safeRelative(path)) files.push_back(path); // an edited list cannot reach outside the folder
    }
    return files;
}

// Backups a running exe kept from an earlier replacement.
inline void removeOldBackups(const fs::path& folder, const std::vector<std::wstring>& files) {
    std::set<fs::path> directories;
    for (const auto& file : files) directories.insert((folder / file).parent_path());
    std::error_code error;
    for (const auto& directory : directories)
        for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            if (it->path().extension() == backupExtension) { std::error_code ignored; fs::remove(it->path(), ignored); }
}
inline void removeEmptyParents(const fs::path& folder, const std::vector<std::wstring>& files) {
    std::set<std::wstring> relative;
    for (const auto& file : files)
        for (auto parent = fs::path(file).parent_path(); !parent.empty(); parent = parent.parent_path()) relative.insert(parent.wstring());
    std::vector<std::wstring> deepest(relative.begin(), relative.end());
    std::sort(deepest.begin(), deepest.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    for (const auto& directory : deepest) RemoveDirectoryW((folder / directory).c_str()); // fails unless empty
}

// Copies everything under `source` into `folder`, plus `maintenance` as the maintenance exe, lists
// them in the manifest and removes what the previous version had and this one does not.
inline bool installFiles(const fs::path& source, const fs::path& maintenance, const fs::path& folder, std::wstring& error) {
    try {
        std::vector<std::pair<std::wstring, fs::path>> files; // name in the folder, file to copy
        for (const auto& item : fs::recursive_directory_iterator(source)) {
            if (!item.is_regular_file()) continue;
            const auto relative = item.path().lexically_relative(source).generic_wstring();
            if (!safeRelative(relative)) { error = L"설치할 수 없는 파일 이름입니다: " + relative; return false; }
            if (_wcsicmp(relative.c_str(), maintenanceName) != 0) files.emplace_back(relative, item.path());
        }
        if (files.empty()) { error = L"설치할 파일이 없습니다."; return false; }
        std::sort(files.begin(), files.end());
        files.emplace_back(maintenanceName, maintenance);
        const auto previous = readManifest(folder);
        fs::create_directories(folder);
        std::vector<std::wstring> written;
        {
            Replacement replacement;
            for (const auto& [relative, from] : files) {
                const auto size = fs::file_size(from);
                if (!replacement.write(folder / fs::path(relative).make_preferred(), [&](std::ofstream& out) {
                        if (!size) return true;
                        std::ifstream in(from, std::ios::binary);
                        return in && out << in.rdbuf() && std::uintmax_t(out.tellp()) == size;
                    })) {
                    error = L"파일을 쓸 수 없습니다: " + relative + L"\n게임·런처·편집기를 닫고 다시 시도하세요.";
                    return false;
                }
                written.push_back(relative);
            }
            if (!replacement.write(folder / manifestName, [&](std::ofstream& out) {
                    for (const auto& file : written) out << utf8(file) << "\r\n";
                    return bool(out);
                })) { error = L"설치 목록을 쓸 수 없습니다."; return false; }
            replacement.commit();
        }
        std::vector<std::wstring> stale;
        for (const auto& file : previous)
            if (std::none_of(written.begin(), written.end(), [&](const auto& now) { return _wcsicmp(now.c_str(), file.c_str()) == 0; })) stale.push_back(file);
        std::error_code ignored;
        for (const auto& file : stale) fs::remove(folder / file, ignored);
        removeEmptyParents(folder, stale);
        removeOldBackups(folder, written);
        return true;
    } catch (const std::exception&) {
        error = L"설치 중 파일 오류가 발생했습니다. 폴더 권한과 남은 공간을 확인하세요.";
        return false;
    }
}

// Deletes only what the manifest lists. Songs, imported themes and anything else stay, and so do the
// folders that still hold them.
inline bool uninstallFiles(const fs::path& folder, std::wstring& error) {
    const auto files = readManifest(folder);
    if (files.empty()) { error = L"설치 목록(install-manifest.txt)이 없어 삭제하지 않았습니다."; return false; }
    removeOldBackups(folder, files);
    std::wstring failed;
    for (const auto& file : files) {
        const auto target = folder / fs::path(file).make_preferred();
        std::error_code status;
        if (fs::is_directory(target, status)) continue;
        SetFileAttributesW(target.c_str(), FILE_ATTRIBUTE_NORMAL);
        std::error_code removal;
        fs::remove(target, removal);
        if (removal && failed.size() < 600) failed += L"\n" + file;
    }
    removeEmptyParents(folder, files);
    if (!failed.empty()) { error = L"지우지 못한 파일이 있습니다. 프로그램을 닫고 다시 시도하세요." + failed; return false; }
    std::error_code ignored;
    fs::remove(folder / manifestName, ignored);
    RemoveDirectoryW(folder.c_str());
    return true;
}

// Settings and play records. Only the standard folder is removed: an overridden settings path may
// point into a folder that holds other things.
inline bool removeUserData(const fs::path& settings, std::wstring& error) {
    const auto appData = environmentFolder(L"APPDATA");
    const auto folder = settings.parent_path();
    if (appData.empty() || bms::libraryPathKey(folder) != bms::libraryPathKey(appData / L"BmsPlayer")) {
        error = L"설정 위치가 표준 폴더가 아니어서 남겨 두었습니다: " + folder.wstring();
        return false;
    }
    std::error_code code;
    fs::remove_all(folder, code);
    if (code) { error = L"설정 폴더를 모두 지우지 못했습니다: " + folder.wstring(); return false; }
    return true;
}

// ---- one-time settings ---------------------------------------------------------------------------
struct Lr2Slot { const wchar_t* key; soluthm::skin::lr2::ScreenType type; };
// The [LR2Skin] keys of Lr2SkinSettings.inl.
inline constexpr std::array<Lr2Slot, 18> lr2Slots{{
    {L"Select", soluthm::skin::lr2::ScreenType::Select}, {L"Decide", soluthm::skin::lr2::ScreenType::Decide},
    {L"Play7", soluthm::skin::lr2::ScreenType::Play7Key}, {L"Play5", soluthm::skin::lr2::ScreenType::Play5Key},
    {L"Play14", soluthm::skin::lr2::ScreenType::Play14Key}, {L"Play10", soluthm::skin::lr2::ScreenType::Play10Key},
    {L"Play9", soluthm::skin::lr2::ScreenType::Play9Key}, {L"Result", soluthm::skin::lr2::ScreenType::Result},
    {L"SoundSet", soluthm::skin::lr2::ScreenType::SoundSet}, {L"CourseResult", soluthm::skin::lr2::ScreenType::CourseResult},
    {L"SkinSelect", soluthm::skin::lr2::ScreenType::SkinSelect}, {L"KeyConfig", soluthm::skin::lr2::ScreenType::KeyConfig},
    {L"Play7Battle", soluthm::skin::lr2::ScreenType::Play7Battle}, {L"Play5Battle", soluthm::skin::lr2::ScreenType::Play5Battle},
    {L"Play24", soluthm::skin::lr2::ScreenType::Play24Key}, {L"Play4", soluthm::skin::lr2::ScreenType::Play4Key},
    {L"Play6", soluthm::skin::lr2::ScreenType::Play6Key}, {L"Play8", soluthm::skin::lr2::ScreenType::Play8Key}}};

enum class SkinChoice { Keep, BundledLr2, Soluthm, Theme };

struct Setup {
    std::optional<std::vector<fs::path>> songRoots; // empty optional: leave as it is
    SkinChoice skin{SkinChoice::Keep};
    std::wstring theme; // a folder name under <install>/Theme
    std::optional<bool> autoUpdate;
};

struct Current {
    std::vector<fs::path> songRoots;
    bool autoUpdate{true};
    bool exists{};
};

// What the settings file says now, as the game would read it.
inline Current readCurrent(const fs::path& settings, const fs::path& installFolder) {
    Current current;
    std::error_code error;
    current.exists = fs::is_regular_file(settings, error);
    if (!current.exists) return current;
    bms::SongLibrarySources sources;
    sources.initialize(installFolder / L"Songs", settings);
    current.songRoots = sources.roots;
    current.autoUpdate = soluthm::iniText(settings, L"Update", L"Mode") != L"manual";
    return current;
}

// ---- what the setup pages and this code pass each other ------------------------------------------
// One "key=value" per line in UTF-16LE, which NSIS reads and writes with FileReadUTF16LE and
// FileWriteUTF16LE. A command line would be cut at NSIS's 1024 character strings.
inline std::vector<std::wstring> readLines(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    std::vector<std::wstring> lines;
    std::wstring line;
    for (std::size_t i = 0; i + 1 < bytes.size(); i += 2) {
        const auto c = wchar_t((unsigned char)bytes[i] | ((unsigned char)bytes[i + 1] << 8));
        if (!i && c == 0xFEFF) continue;
        if (c == L'\n') {
            lines.push_back(std::move(line));
            line.clear();
        } else if (c != L'\r') line += c;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}
inline bool writeLines(const fs::path& file, const std::vector<std::wstring>& lines) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    for (const auto& line : lines) {
        const auto text = line + L"\r\n";
        out.write(reinterpret_cast<const char*>(text.data()), std::streamsize(text.size() * sizeof(wchar_t)));
    }
    out.flush();
    return bool(out);
}
// What the pages start from.
inline std::vector<std::wstring> currentLines(const Current& current) {
    std::vector<std::wstring> lines{std::wstring(L"exists=") + (current.exists ? L"1" : L"0"),
                                    std::wstring(L"update=") + (current.autoUpdate ? L"auto" : L"manual")};
    for (const auto& root : current.songRoots) lines.push_back(L"song=" + root.wstring());
    return lines;
}

struct Choices {
    Setup setup;
    fs::path themeSource; // with SkinChoice::Theme: the folder to copy into Theme
};
// The pages' answers. The song list replaces the saved one only with "songs=changed", so a page that
// could not show the saved list cannot empty it. Nothing for a line that cannot be understood.
inline std::optional<Choices> readChoices(const fs::path& file) {
    std::error_code error;
    if (!fs::is_regular_file(file, error)) return std::nullopt;
    Choices choices;
    std::vector<fs::path> songs;
    bool songsChanged = false;
    for (const auto& line : readLines(file)) {
        if (line.empty()) continue;
        const auto equal = line.find(L'=');
        if (equal == line.npos) return std::nullopt;
        const auto key = line.substr(0, equal), value = line.substr(equal + 1);
        if (key == L"songs" && value == L"changed") songsChanged = true;
        else if (key == L"song" && fs::path(value).is_absolute()) songs.emplace_back(value);
        else if (key == L"skin" && value == L"keep") choices.setup.skin = SkinChoice::Keep;
        else if (key == L"skin" && value == L"lr2") choices.setup.skin = SkinChoice::BundledLr2;
        else if (key == L"skin" && value == L"soluthm") choices.setup.skin = SkinChoice::Soluthm;
        else if (key == L"skin" && value == L"theme") choices.setup.skin = SkinChoice::Theme;
        else if (key == L"theme" && (value.empty() || fs::path(value).is_absolute())) choices.themeSource = value;
        else if (key == L"update" && (value == L"auto" || value == L"manual")) choices.setup.autoUpdate = value == L"auto";
        else return std::nullopt;
    }
    if (songsChanged) choices.setup.songRoots = std::move(songs);
    if (choices.setup.skin == SkinChoice::Theme && choices.themeSource.empty()) return std::nullopt;
    return choices;
}

inline std::wstring encodeSkinPath(const fs::path& path) {
    if (path.empty()) return {};
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring out = L"utf8:";
    for (const unsigned char c : utf8(path.wstring())) { out += hex[c >> 4]; out += hex[c & 15]; }
    return out;
}

// The skin file for each slot. A theme covers the screens it has; the game's own screens it lacks
// come from the bundled skin. Battle screens are only ever chosen by the player, as in the game.
inline std::array<fs::path, lr2Slots.size()> resolveSkins(const fs::path& installFolder, SkinChoice choice, const std::wstring& theme) {
    namespace lr2 = soluthm::skin::lr2;
    std::array<fs::path, lr2Slots.size()> files;
    if (choice != SkinChoice::BundledLr2 && choice != SkinChoice::Theme) return files;
    const auto skinRoot = installFolder / L"Assets" / L"Skins", themeRoot = installFolder / L"Theme";
    const auto bundled = lr2::findSkins(skinRoot);
    const auto themes = choice == SkinChoice::Theme ? lr2::findSkins(themeRoot) : std::vector<lr2::SkinEntry>{};
    for (std::size_t i = 0; i < lr2Slots.size(); ++i) {
        const int type = static_cast<int>(lr2Slots[i].type);
        if (choice == SkinChoice::Theme && !lr2::isBattleScreen(type)) files[i] = lr2::themeSkin(themes, {themeRoot}, theme, type, {});
        if (files[i].empty() && type <= static_cast<int>(lr2::ScreenType::Result))
            files[i] = lr2::themeSkin(bundled, {skinRoot}, L"Lr2Default", type, {});
    }
    return files;
}

// Writes the chosen settings in one replacement of the file. False when the game is running or the
// file cannot be written; nothing is changed then.
inline bool applySettings(const fs::path& settings, const fs::path& installFolder, const Setup& setup, std::wstring& error) {
    std::array<fs::path, lr2Slots.size()> skins;
    try {
        skins = resolveSkins(installFolder, setup.skin, setup.theme);
    } catch (const std::exception&) { error = L"스킨 폴더를 읽지 못했습니다."; return false; }
    if ((setup.skin == SkinChoice::BundledLr2 || setup.skin == SkinChoice::Theme) &&
        std::all_of(skins.begin(), skins.end(), [](const auto& file) { return file.empty(); })) {
        error = L"적용할 LR2 스킨 파일을 찾지 못했습니다.";
        return false;
    }
    const bool saved = soluthm::atomicSettingsUpdate(settings, [&](const fs::path& temp) {
        const auto write = [&](const wchar_t* section, const wchar_t* key, const std::wstring& value) {
            return WritePrivateProfileStringW(section, key, value.c_str(), temp.c_str()) != FALSE;
        };
        // First: a new profile must still get the bundled skin on its first start.
        if (!soluthm::seedLr2SetupForNewSettings(settings, temp)) return false;
        if (setup.songRoots) {
            bms::SongLibrarySources sources;
            sources.initialize(installFolder / L"Songs", temp);
            sources.roots.clear();
            for (const auto& root : *setup.songRoots) sources.add(root);
            if (!sources.save()) return false;
        }
        if (setup.skin != SkinChoice::Keep) {
            for (std::size_t i = 0; i < lr2Slots.size(); ++i)
                if (!write(L"LR2Skin", lr2Slots[i].key, encodeSkinPath(skins[i]))) return false;
            if (setup.skin == SkinChoice::Soluthm && !write(L"Skin", L"PackagePath", L"")) return false;
            // The Soluthm skin leaves the slots empty on purpose: the game fills them with its bundled skins on the
            // next start, which only happens while SetupPending is on.
            if (!write(L"LR2Skin", L"SetupPending", setup.skin == SkinChoice::Soluthm ? L"1" : L"0")) return false;
        }
        if (setup.autoUpdate && !write(L"Update", L"Mode", *setup.autoUpdate ? L"auto" : L"manual")) return false;
        return write(L"Soluthm", L"SettingsVersion", L"1");
    });
    if (!saved) error = L"설정을 저장하지 못했습니다. 게임이 실행 중이면 종료한 뒤 다시 시도하세요.";
    return saved;
}

// Copies a skin folder the player picked into <install>/Theme and returns its theme name. A folder
// already there is used as it is; an existing theme of the same name is never overwritten.
inline std::optional<std::wstring> importTheme(const fs::path& source, const fs::path& installFolder, std::wstring& error) {
    try {
        const auto folder = bms::libraryResolvedPath(source);
        const auto themeRoot = installFolder / L"Theme";
        const auto name = folder.filename().wstring();
        if (!fs::is_directory(folder) || name.empty() || soluthm::skin::lr2::findSkins(folder).empty()) {
            error = L"LR2 스킨 파일(.lr2skin)이 있는 폴더를 고르세요.";
            return std::nullopt;
        }
        if (_wcsicmp(name.c_str(), L"LR2files") == 0 || _wcsicmp(name.c_str(), L"Theme") == 0) {
            error = L"LR2files나 Theme 전체가 아니라 스킨 하나의 폴더를 고르세요.";
            return std::nullopt;
        }
        fs::create_directories(themeRoot);
        if (bms::libraryPathKey(folder.parent_path()) == bms::libraryPathKey(bms::libraryResolvedPath(themeRoot))) return name;
        if (bms::libraryContains(folder, installFolder)) {
            error = L"설치 폴더를 포함하는 폴더는 가져올 수 없습니다.";
            return std::nullopt;
        }
        std::uint64_t bytes = 0, count = 0;
        for (const auto& item : fs::recursive_directory_iterator(folder)) {
            if (item.is_regular_file()) bytes += item.file_size();
            if (++count > 50000 || bytes > (4ull << 30)) { error = L"스킨 폴더가 너무 큽니다."; return std::nullopt; }
        }
        std::wstring target = name;
        for (int number = 2; fs::exists(themeRoot / target); ++number) target = name + L" (" + std::to_wstring(number) + L")";
        std::error_code code;
        fs::copy(folder, themeRoot / target, fs::copy_options::recursive, code);
        if (code) {
            std::error_code ignored;
            fs::remove_all(themeRoot / target, ignored); // only the folder this call created
            error = L"스킨 폴더를 복사하지 못했습니다.";
            return std::nullopt;
        }
        return target;
    } catch (const std::exception&) {
        error = L"스킨 폴더를 읽지 못했습니다.";
        return std::nullopt;
    }
}
} // namespace soluthm::installer
