// Installer core without any window: folder choice, install/uninstall, one-time settings read back with
// the game's own code, the file the setup pages pass over, and release selection. Works only inside the folder given
// as the first argument; touches no registry, profile or network.
#include "installer/InstallerCore.h"
#include "installer/UpdateCheck.h"
#include <iostream>

namespace fs = std::filesystem;
namespace core = soluthm::installer;
namespace update = soluthm::update;

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::wcerr << L"FAIL line " << __LINE__ << L": " << L## #condition << L'\n'; } } while (false)

static void put(const fs::path& file, const std::string& content) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << content;
}
static std::string get(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
static std::string lr2(int type, const char* name) {
    return "#INFORMATION," + std::to_string(type) + "," + name + ",tester,\r\n";
}

static void testPaths() {
    for (const auto* good : {L"Soluthm.exe", L"Assets/UI/settings.rml", L"Assets\\Fonts\\a b.ttf"}) CHECK(core::safeRelative(good));
    for (const auto* bad : {L"", L"..", L"../x", L"a/../../x", L"/x", L"\\x", L"C:\\x", L"a//b", L"a/.", L"a./b", L"x:stream"})
        CHECK(!core::safeRelative(bad));
}

static void testInstall(const fs::path& root) {
    const auto source = root / L"package", target = root / L"installed";
    put(source / L"Soluthm.exe", "game-1");
    put(source / L"Assets/UI/a.rml", "ui");
    put(source / L"Songs/README.txt", "songs");
    put(source / L"old-only.txt", "old");
    const auto helper = root / L"helper.exe";
    put(helper, "HELPER");
    put(source / L"empty.txt", "");
    std::wstring error;
    CHECK(core::installFiles(source, helper, target, error));
    CHECK(get(target / L"Soluthm.exe") == "game-1");
    CHECK(get(target / core::maintenanceName) == "HELPER");
    CHECK(fs::exists(target / L"empty.txt"));
    CHECK(core::readManifest(target).size() == 6);
    put(target / L"Songs/mine/chart.bms", "user");

    // An update that cannot finish leaves the previous version.
    fs::remove(source / L"old-only.txt");
    put(source / L"Soluthm.exe", "game-2");
    put(source / L"zz-blocked", "new");
    fs::create_directories(target / L"zz-blocked"); // a folder where a file must go
    CHECK(!core::installFiles(source, helper, target, error));
    CHECK(get(target / L"Soluthm.exe") == "game-1");
    CHECK(get(target / L"old-only.txt") == "old");
    fs::remove(target / L"zz-blocked");

    CHECK(core::installFiles(source, helper, target, error));
    CHECK(get(target / L"Soluthm.exe") == "game-2");
    CHECK(!fs::exists(target / L"old-only.txt"));
    for (const auto& item : fs::recursive_directory_iterator(target)) CHECK(item.path().extension() != core::backupExtension);

    // A tampered list cannot reach outside the folder.
    put(root / L"outside.txt", "keep");
    std::ofstream(target / core::manifestName, std::ios::app) << "../outside.txt\r\n";
    CHECK(core::uninstallFiles(target, error));
    CHECK(fs::exists(root / L"outside.txt"));
    CHECK(!fs::exists(target / L"Soluthm.exe") && !fs::exists(target / L"Assets"));
    CHECK(get(target / L"Songs/mine/chart.bms") == "user");
    CHECK(!core::uninstallFiles(target, error)); // nothing listed any more

    CHECK(core::chooseInstallFolder(root / L"new-place") == root / L"new-place");
    CHECK(core::chooseInstallFolder(target) == target);              // only the user's songs are left
    CHECK(core::chooseInstallFolder(root) == root / L"Soluthm");     // holds other things
    CHECK(core::folderState(root / L"new-place") == core::FolderState::Ready);
    CHECK(core::folderState(root) == core::FolderState::UseSubfolder);
    put(root / L"portable/Soluthm.exe", "unzipped");
    CHECK(core::folderState(root / L"portable") == core::FolderState::PortableCopy);
    CHECK(core::folderState(core::environmentFolder(L"ProgramFiles") / L"Soluthm") == core::FolderState::Protected);
    CHECK(!core::removeUserData(root / L"settings/keybindings.ini", error));
}

static void testSettings(const fs::path& root) {
    namespace lr2parser = soluthm::skin::lr2;
    const auto install = root / L"game", settings = root / L"profile/keybindings.ini", songs = root / L"곡 폴더";
    fs::create_directories(songs);
    // A bundled screen the theme lacks fills the slot (the shipped skin has only 7-key play).
    put(install / L"Assets/Skins/Lr2Default/select.lr2skin", lr2(5, "default select"));
    put(install / L"Assets/Skins/Lr2Default/play.lr2skin", lr2(0, "default play"));
    put(root / L"MySkin/play.lr2skin", lr2(0, "mine"));

    std::wstring error;
    const auto theme = core::importTheme(root / L"MySkin", install, error);
    CHECK(theme && *theme == L"MySkin" && fs::exists(install / L"Theme/MySkin/play.lr2skin"));
    const auto again = core::importTheme(root / L"MySkin", install, error);
    CHECK(again && *again == L"MySkin (2)"); // an existing theme is not overwritten
    CHECK(!core::importTheme(songs, install, error));

    // As the setup pages write it: UTF-16LE lines.
    const auto choices = root / L"choices.txt";
    CHECK(core::writeLines(choices, {L"songs=changed", L"song=" + songs.wstring(), L"skin=theme",
                                     L"theme=" + (root / L"MySkin").wstring(), L"update=auto"}));
    const auto read = core::readChoices(choices);
    CHECK(read && read->setup.skin == core::SkinChoice::Theme && read->themeSource == root / L"MySkin");
    CHECK(read && read->setup.songRoots && read->setup.songRoots->size() == 1 && read->setup.songRoots->front() == songs);
    core::Setup setup = read ? read->setup : core::Setup{};
    setup.theme = *theme;
    CHECK(core::applySettings(settings, install, setup, error));

    const auto current = core::readCurrent(settings, install);
    CHECK(current.exists && current.autoUpdate);
    CHECK(current.songRoots.size() == 1 && bms::libraryPathKey(current.songRoots[0]) == bms::libraryPathKey(songs));
    CHECK(GetPrivateProfileIntW(L"LR2Skin", L"SetupPending", 1, settings.c_str()) == 0);
    // Stored paths are encoded byte for byte, so the expected ones need native separators.
    const auto stored = [&](const wchar_t* relative) { return core::encodeSkinPath(install / fs::path(relative).make_preferred()); };
    CHECK(soluthm::iniText(settings, L"LR2Skin", L"Play7") == stored(L"Theme/MySkin/play.lr2skin"));
    CHECK(soluthm::iniText(settings, L"LR2Skin", L"Select") == // the theme has no select screen
          stored(L"Assets/Skins/Lr2Default/select.lr2skin"));

    const auto prefill = core::currentLines(current);
    CHECK(prefill.size() == 3 && prefill[0] == L"exists=1" && prefill[1] == L"update=auto" && prefill[2].starts_with(L"song="));

    // Without "songs=changed" an empty list does not empty the saved one.
    CHECK(core::writeLines(choices, {L"skin=keep", L"update=manual"}));
    const auto untouched = core::readChoices(choices);
    CHECK(untouched && !untouched->setup.songRoots && core::applySettings(settings, install, untouched->setup, error));
    CHECK(core::readCurrent(settings, install).songRoots.size() == 1 && !core::readCurrent(settings, install).autoUpdate);
    CHECK(core::writeLines(choices, {L"skin=other"}));
    CHECK(!core::readChoices(choices));
    CHECK(core::writeLines(choices, {L"skin=theme"}));
    CHECK(!core::readChoices(choices));
    CHECK(!core::readChoices(root / L"missing.txt"));

    core::Setup plain;
    plain.skin = core::SkinChoice::Soluthm;
    CHECK(core::applySettings(settings, install, plain, error));
    CHECK(soluthm::iniText(settings, L"LR2Skin", L"Play7").empty());
    CHECK(GetPrivateProfileIntW(L"LR2Skin", L"SetupPending", 0, settings.c_str()) == 1); // the game assigns its skins on the next start
    CHECK(core::readCurrent(settings, install).songRoots.size() == 1); // untouched parts stay

    // A new profile with nothing chosen still gets the bundled skin on the first start.
    const auto fresh = root / L"fresh/keybindings.ini";
    CHECK(core::applySettings(fresh, install, core::Setup{}, error));
    CHECK(GetPrivateProfileIntW(L"LR2Skin", L"SetupPending", 0, fresh.c_str()) == 1);
}

static void testReleases() {
    const auto version = [](const wchar_t* text) { return *update::parseVersion(text); };
    CHECK(update::newer(version(L"0.9.0"), version(L"0.9.0-beta.1")));
    CHECK(update::newer(version(L"0.9.0-beta.2"), version(L"0.9.0-beta.1")));
    CHECK(update::newer(version(L"0.9.0-beta.10"), version(L"0.9.0-beta.9")));
    CHECK(update::newer(version(L"v0.10.0"), version(L"0.9.9")));
    CHECK(!update::newer(version(L"0.4.0"), version(L"0.9.0-beta.1")));
    CHECK(!update::parseVersion(L"latest"));
    CHECK(update::parseVersion(L"v0.5.7.1-beta").has_value());
    CHECK(update::newer(version(L"0.5.7.1-beta"), version(L"0.5.7-beta")));
    CHECK(update::newer(version(L"0.5.8-beta"), version(L"0.5.7.1-beta")));
    CHECK(!update::newer(version(L"0.5.7.0-beta"), version(L"0.5.7-beta")));
    CHECK(!update::parseVersion(L"0.5.7.x-beta"));

    const std::wstring digest(64, L'a');
    const auto release = [&](const std::wstring& tag, const std::wstring& name, const std::wstring& host, const std::wstring& sum, bool draft = false) {
        return L"{\"tag_name\":\"" + tag + L"\",\"draft\":" + (draft ? L"true" : L"false") + L",\"prerelease\":true,\"assets\":[{\"name\":\"" + name +
            L"\",\"size\":3,\"digest\":\"" + sum + L"\",\"browser_download_url\":\"" + host + tag + L"/" + name + L"\"}]}";
    };
    const std::wstring ours = update::downloadPrefix, good = L"sha256:" + digest;
    const auto json = L"[" + release(L"v0.4.0", L"SoluthmSetup-0.4.0.exe", ours, good) + L"," +
        release(L"v0.9.1", L"SoluthmSetup-0.9.1.exe", ours, good) + L"," +
        release(L"v0.9.5", L"Release.zip", ours, good) + L"," +
        release(L"v0.9.6", L"SoluthmSetup-0.9.6.exe", L"https://example.invalid/", good) + L"," +
        release(L"v0.9.7", L"SoluthmSetup-0.9.7.exe", ours, L"") + L"," +
        release(L"v0.9.8", L"SoluthmSetup-0.9.8.exe", ours, good, true) + L"]";
    const auto picked = update::pickRelease(json, L"0.9.0-beta.1");
    CHECK(picked && picked->version == L"0.9.1" && picked->sha256 == digest && picked->size == 3);
    CHECK(!update::pickRelease(json, L"0.9.1"));
    bool threw = false;
    try { update::pickRelease(L"{\"message\":\"rate limit\"}", L"0.9.0"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);

    const update::Release abc{L"1.0.0", L"", L"BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD", 3};
    CHECK(update::matches("abc", abc));
    CHECK(!update::matches("abd", abc));
    CHECK(!update::matches("abcd", abc));
}

int wmain(int argc, wchar_t** argv) {
    const fs::path base = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / L"SoluthmInstallerTests";
    const auto root = fs::absolute(base) / (L"run-" + std::to_wstring(GetCurrentProcessId()));
    try {
        fs::create_directories(root);
        testPaths();
        testInstall(root / L"files");
        testSettings(root / L"settings");
        testReleases();
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "FAIL exception: " << error.what() << '\n';
    }
    std::error_code ignored;
    fs::remove_all(root, ignored); // only the folder this run created
    std::wcout << (failures ? L"InstallerTests: FAILED " + std::to_wstring(failures) : std::wstring(L"InstallerTests: all passed")) << L'\n';
    return failures ? 1 : 0;
}
