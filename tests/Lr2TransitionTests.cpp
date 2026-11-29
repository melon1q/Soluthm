// Checks that nothing of SevenMania's own screens can show between LR2 screens. It runs the real host
// through select -> decide -> loading -> play -> result -> select with an autoplayed chart, and every
// time the GPU output is not on screen it reads what the window shows instead: its GDI surface must hold
// the last LR2 frame, and no SevenMania child control may be visible. This reads the window's own surface,
// not the monitor.
//
// usage: SevenManiaLr2TransitionTests <repository> <output folder> [settings.ini whose LR2 skins to use]
#include "../src/Main.cpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using Clock = std::chrono::steady_clock;
void require(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); }

struct Probe {
    std::vector<uint32_t> frame; // The last LR2 frame that left the screen.
    int frameWidth{}, frameHeight{};
    bool armed{};                // Set once the first LR2 frame has been on screen.
    std::map<std::string, int> violations;
    std::map<std::string, double> gaps; // Longest time without a GPU frame, by transition.
    std::string lastShown = "start";
    Clock::time_point released{};
    int teardowns{}, samples{};
} probe;
std::filesystem::path evidence; // Pictures of the first violations are saved here.
int evidenceCount{};
void savePicture(const std::filesystem::path& file, const uint32_t* pixels, int width, int height) {
    if (!pixels || width <= 0 || height <= 0) return;
    Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE*>(const_cast<uint32_t*>(pixels)));
    const CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    image.Save(file.c_str(), &png);
}

std::string stageName() {
    if (gShowingResult) return "result";
    if (gPlaying) return "play";
    if (gLoading) return songEntryActive() ? "decide" : "loading";
    return "select";
}
void violate(const std::string& where, const std::string& what) {
    ++probe.violations[probe.lastShown + " -> " + stageName() + " | " + where + " | " + what];
}

struct Surface {
    int width{}, height{};
    std::vector<uint32_t> pixels;
};
// What the window itself holds under any GPU output, child windows included.
Surface readSurface() {
    RECT client{}; GetClientRect(gWindow, &client);
    Surface out{client.right, client.bottom, {}};
    const HDC window = GetDCEx(gWindow, nullptr, DCX_CACHE);
    const HDC memory = CreateCompatibleDC(window);
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = out.width; info.bmiHeader.biHeight = -out.height;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void* bits{};
    const HBITMAP bitmap = CreateDIBSection(window, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    require(window && memory && bitmap, "surface readback allocation failed");
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, out.width, out.height, window, 0, 0, SRCCOPY);
    GdiFlush();
    out.pixels.assign(static_cast<uint32_t*>(bits), static_cast<uint32_t*>(bits) + size_t(out.width) * out.height);
    SelectObject(memory, old); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(gWindow, window);
    return out;
}
// A color no skin screen here uses, standing in for whatever the window drew before the LR2 screen.
void paintStale() {
    const HDC window = GetDCEx(gWindow, nullptr, DCX_CACHE);
    RECT client{}; GetClientRect(gWindow, &client);
    const HBRUSH brush = CreateSolidBrush(RGB(255, 0, 255));
    FillRect(window, &client, brush);
    DeleteObject(brush); ReleaseDC(gWindow, window); GdiFlush();
}
bool close(uint32_t a, uint32_t b) {
    for (int shift = 0; shift < 24; shift += 8)
        if (std::abs(int((a >> shift) & 255) - int((b >> shift) & 255)) > 8) return false;
    return true;
}
// The share of sampled surface pixels that show the last LR2 frame (stretched to the window if needed).
double heldShare(const Surface& surface) {
    if (probe.frame.empty() || surface.width <= 0 || surface.height <= 0) return 0;
    size_t same = 0, total = 0;
    for (int y = 3; y < surface.height; y += 11)
        for (int x = 3; x < surface.width; x += 11, ++total)
            same += close(surface.pixels[size_t(y) * surface.width + x],
                probe.frame[size_t(y * probe.frameHeight / surface.height) * probe.frameWidth + x * probe.frameWidth / surface.width]);
    return total ? double(same) / total : 0;
}
std::string describe(const Surface& surface) {
    size_t stale = 0, black = 0, total = 0;
    for (size_t i = 0; i < surface.pixels.size(); i += 97, ++total) {
        stale += close(surface.pixels[i], 0x00ff00ff);
        black += close(surface.pixels[i], 0);
    }
    if (stale * 10 > total) return "the old window picture is exposed";
    if (black * 10 > total * 9) return "the screen is blank";
    return "something other than the LR2 frame is drawn";
}
void sample(const char* where) {
    if (!probe.armed || !gWindow) return;
    ++probe.samples;
    const bool showing = gCompositionPresenter.showing();
    // A DirectComposition frame covers the child windows; the child-window output sits under them.
    if (!(showing && gCompositionPresenter.usesDirectComposition())) {
        const std::array<std::pair<const char*, HWND>, 6> children{{{"song list", gList}, {"folder label", gFolder},
            {"info label", gInfo}, {"status label", gStatus}, {"hidden-files button", gHiddenSongs}, {"result button", gResultNext}}};
        for (const auto& [name, child] : children)
            if (child && IsWindowVisible(child)) violate(where, std::string("SevenMania ") + name + " visible");
    }
    if (showing) {
        if (probe.released != Clock::time_point{}) {
            auto& longest = probe.gaps[probe.lastShown + " -> " + stageName()];
            longest = std::max(longest, std::chrono::duration<double, std::milli>(Clock::now() - probe.released).count());
            probe.released = {};
        }
        probe.lastShown = stageName();
        return;
    }
    const auto surface = readSurface();
    const double share = heldShare(surface);
    if (share >= 0.97) return;
    violate(where, describe(surface));
    if (evidenceCount < 4) {
        const auto number = std::to_wstring(++evidenceCount);
        savePicture(evidence / (L"violation-" + number + L"-window.png"), surface.pixels.data(), surface.width, surface.height);
        savePicture(evidence / (L"violation-" + number + L"-last-lr2-frame.png"), probe.frame.data(), probe.frameWidth, probe.frameHeight);
        std::cout << "evidence " << evidenceCount << ": " << where << ", matching share " << share << ", window "
            << surface.width << "x" << surface.height << ", frame " << probe.frameWidth << "x" << probe.frameHeight << std::endl;
    }
}

// A SevenMania control that appears or draws while no GPU frame covers the window is on screen.
LRESULT CALLBACK controlWatch(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR name) {
    const bool appears = message == WM_SHOWWINDOW && wParam;
    const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (probe.armed && !gCompositionPresenter.showing() && (appears || (message == WM_PAINT && IsWindowVisible(window))))
        violate(appears ? "shown during a gap" : "painted during a gap",
            std::string("SevenMania ") + reinterpret_cast<const char*>(name));
    return result;
}

LRESULT CALLBACK ownerProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const LRESULT result = windowProc(window, message, wParam, lParam);
    if (message == WM_PAINT) sample("after paint");
    return result;
}

// The parts of the player loop these screens need.
void step() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message); DispatchMessageW(&message);
    }
    if (gPlaying && gPaused) resumePlayback(); // The test window can lose focus on a desktop in use.
    gPauseWhenPlayStarts = false;
    if (gPlaying) updatePlaybackFrame();
    else if (gLoading && gLoadResult.playback) { pollPreparingPlayback(true, false); tickTransitionFrame(); }
    else if (gShowingResult) tickTransitionFrame();
    else { InvalidateRect(gWindow, nullptr, FALSE); UpdateWindow(gWindow); }
    sample("loop");
    Sleep(2);
}
template<class Done> void runUntil(Done done, const char* what, int seconds = 30) {
    const auto limit = Clock::now() + std::chrono::seconds(seconds);
    while (!done()) {
        if (Clock::now() >= limit) {
            if (!gLr2SelectFile.empty() && !gLr2SelectScene) {
                sevenmania::skin::lr2::Options options; options.screen = sevenmania::skin::lr2::ScreenType::Select;
                const auto load = inspectLr2Scene(gLr2SelectFile, options, nullptr);
                for (const auto& diagnostic : load.diagnostics)
                    std::cout << "LR2 line " << diagnostic.line << ": " << diagnostic.message << std::endl;
            }
            std::cout << "select attempted=" << gLr2SelectAttempted << " scene=" << bool(gLr2SelectScene) << " active=" << gLr2SelectActive
                << " gpuFailed=" << gLr2SelectGpuFailed << " composition=" << gCompositionEnabled << " pixels=" << bool(gBackBufferPixels)
                << " showing=" << gCompositionPresenter.showing() << " stage=" << gCompositionPresenter.lastFailureStage()
                << " splash=" << gStartupSplash << " charts=" << gCharts.size() << std::endl;
            wchar_t status[512]{}; GetWindowTextW(gStatus, status, 512);
            char narrow[1024]{}; WideCharToMultiByte(CP_UTF8, 0, status, -1, narrow, 1024, nullptr, nullptr);
            std::cout << "status: " << narrow << " | load phase " << int(gPlaybackLoad.phase()) << " cancelled " << gLoadCancelled
                << " job error " << gPlaybackJob.error.size() << " applied " << gPlaybackJob.applied << std::endl;
            require(false, std::string("timed out waiting for ") + what + " (stage " + stageName() + ")");
        }
        step();
    }
}
void runFor(int milliseconds) {
    const auto end = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (Clock::now() < end) step();
}
// Before leaving a screen: the window surface under it holds an old picture.
void leave() { if (gCompositionPresenter.showing()) paintStale(); }

void writeText(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
// A screen that is one flat color, so each LR2 screen can be told from the others.
std::filesystem::path flatSkin(const std::filesystem::path& folder, int type, Gdiplus::Color color) {
    std::filesystem::create_directories(folder);
    Gdiplus::Bitmap pixel(8, 8, PixelFormat32bppARGB);
    { Gdiplus::Graphics graphics(&pixel); graphics.Clear(color); }
    const CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    require(pixel.Save((folder / L"flat.png").c_str(), &png) == Gdiplus::Ok, "fixture image save failed");
    const auto skin = folder / L"flat.lr2skin";
    writeText(skin, "#INFORMATION," + std::to_string(type) + ",Flat,SevenMania\n#IMAGE,flat.png\n#ENDOFHEADER\n"
        "#SRC_IMAGE,0,0,0,0,8,8,1,1,0,0\n#DST_IMAGE,0,0,0,0,640,480,0,255,255,255,255,0,0,0,0\n" +
        // A select skin must have a song bar.
        (type == 5 ? std::string("#SRC_BAR_BODY,0,0,0,0,8,8\n#BAR_CENTER,0\n#BAR_AVAILABLE,0,0\n"
            "#DST_BAR_BODY_OFF,0,0,400,200,200,30,0,255,255,255,255\n"
            "#DST_BAR_BODY_ON,0,0,400,200,200,30,0,255,255,255,255\n") : std::string()));
    return skin;
}

void writeChart(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder);
    {
        std::ofstream file(folder / L"silence.wav", std::ios::binary);
        const auto u16 = [&](unsigned v) { file.put(char(v)); file.put(char(v >> 8)); };
        const auto u32 = [&](unsigned v) { u16(v & 65535); u16(v >> 16); };
        file.write("RIFF", 4); u32(36 + 8820); file.write("WAVEfmt ", 8); u32(16); u16(1); u16(1);
        u32(44100); u32(88200); u16(2); u16(16); file.write("data", 4); u32(8820);
        const std::array<char, 8820> zeros{}; file.write(zeros.data(), zeros.size());
    }
    // BPM 240: one measure is one second.
    writeText(folder / L"transition.bms", "#PLAYER 1\n#TITLE transition\n#BPM 240\n#RANK 2\n#WAV01 silence.wav\n"
        "#00111:0101\n#00119:0001\n#00212:0101\n");
}

struct Skins { std::filesystem::path select, decide, play, result; };

void openWindow(const std::filesystem::path& repository, const std::filesystem::path& output, const Skins& skins) {
    gSettingsFile = output / L"settings.ini";
    DeleteFileW(gSettingsFile.c_str());
    const auto put = [&](const wchar_t* section, const wchar_t* key, const wchar_t* value) {
        require(WritePrivateProfileStringW(section, key, value, gSettingsFile.c_str()) != FALSE, "settings write failed");
    };
    put(L"Display", L"ScreenMode", L"0");
    put(L"Display", L"GpuRendering", L"1");
    put(L"Gameplay", L"StartWait", L"0");
    put(L"Sound", L"MasterVolume", L"0");
    put(L"Sound", L"SongPreview", L"0");
    gPlayRecordsFile = output / L"records.ini";
    gWindow = CreateWindowExW(0, L"Lr2TransitionOwner", L"LR2 transition check", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        40, 40, 1280, 760, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    require(gWindow, "window creation failed");
    ShowWindow(gWindow, SW_SHOWNOACTIVATE);
    SetWindowPos(gWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    require(applySkinFile(repository / L"Assets/Skins/DefaultSkin/DefaultReference.semaskin", false),
        "the SevenMania default skin did not load");
    gVolumes[0] = 0;
    gLr2SelectFile = skins.select; gLr2DecideFile = skins.decide; gLr2PlayFile = skins.play; gLr2ResultFile = skins.result;
    gLr2SelectScene.reset(); gLr2SelectAttempted = false; gLr2SelectGpuFailed = false;

    auto chart = bms::BmsParser().parse(output / L"chart/transition.bms").chart;
    require(chart.playable, "fixture chart is not playable");
    auto hidden = chart; // Gives the hidden-files button a reason to show.
    hidden.title = L"blocked"; hidden.path = output / L"chart/blocked.bms"; hidden.playable = false;
    gCurrentFolder = output / L"chart";
    gCharts = {chart, hidden};
    rebuildChartRecordKeys();
    buildSongGroups();
    rebuildSongRows();
    // The root may list only folders (ALL SONGS): open the first one until the song has a row.
    for (int depth = 0; depth < 3 && selectedIndex() != 0; ++depth) {
        int song = -1, folder = -1;
        for (int row = 0; row < ListView_GetItemCount(gList); ++row) {
            LVITEMW item{}; item.mask = LVIF_PARAM; item.iItem = row;
            if (!ListView_GetItem(gList, &item)) continue;
            if (item.lParam >= 0) song = row; else if (item.lParam <= -2 && folder < 0) folder = row;
        }
        const int row = song >= 0 ? song : folder;
        if (row < 0) break;
        selectSongListRow(row, row, false); selectSongGroupFromListRow(row); updateSelection();
        if (song < 0) navigateSongFolder();
    }
    require(selectedIndex() == 0, "the fixture chart is not selected");
    SetWindowSubclass(gList, controlWatch, 3, reinterpret_cast<DWORD_PTR>("song list"));
    SetWindowSubclass(gHiddenSongs, controlWatch, 3, reinterpret_cast<DWORD_PTR>("hidden-files button"));

    // The player's own handler keeps the frame; the probe only records which frame left the screen.
    const auto keep = gCompositionPresenter.onRetire;
    gCompositionPresenter.onRetire = [keep](const std::vector<uint32_t>& pixels, int width, int height) {
        if (!pixels.empty()) { probe.frame = pixels; probe.frameWidth = width; probe.frameHeight = height; }
        if (keep) keep(pixels, width, height);
    };
    gCompositionPresenter.onReleased = [] {
        if (!probe.armed) return;
        ++probe.teardowns;
        if (probe.released == Clock::time_point{}) probe.released = Clock::now();
        sample("output torn down");
    };

    paintStale();
    require(close(readSurface().pixels[size_t(100) * 200], 0x00ff00ff), "the window surface cannot be read back");
}

bool run(bool directComposition, bool intro) {
    const std::string name = std::string("DirectComposition=") + (directComposition ? "1" : "0") + " SongIntro=" + (intro ? "1" : "0");
    gDirectCompositionEnabled = directComposition;
    gIntroEnabled = intro;
    probe.violations.clear(); probe.gaps.clear(); probe.teardowns = probe.samples = 0;
    std::set<std::string> seen;
    const auto selectShown = [] { return !gLoading && !gPlaying && !gShowingResult && gLr2SelectActive && gCompositionPresenter.showing(); };
    runUntil(selectShown, "the select screen");
    probe.armed = true;
    seen.insert("select");
    for (int round = 0; round < 2; ++round) {
        runFor(250);
        leave();
        beginSelectedChart(false, true); // Autoplay: nothing is written to the play records.
        // Without a decide screen an LR2 select skin may fade out first; loading starts after that.
        require(gLoading || gLr2SelectFadeAt != Clock::time_point{}, "the play did not start loading");
        runUntil([] { return gLoading; }, "loading to start");
        bool staled = false;
        runUntil([&] {
            if (gLoading && gCompositionPresenter.showing()) {
                if (songEntryActive() && gLr2DecideScene) seen.insert("decide");
                if (!songEntryActive()) seen.insert("lead-in");
                if (!staled) { staled = true; paintStale(); }
            }
            return gPlaying && gCompositionPresenter.showing();
        }, "the first play frame");
        require(gLr2PlayScene && !gLr2GpuFailed, "the LR2 play scene is not drawing");
        seen.insert("play");
        runFor(600);
        leave();
        runUntil([] { return gShowingResult && gCompositionPresenter.showing(); }, "the result screen", 45);
        require(gLr2ResultScene != nullptr, "the LR2 result scene is not drawing");
        seen.insert("result");
        runFor(800);
        leave();
        // An LR2 result may ignore early keys or use the first one for the score update, so press again.
        auto pressed = Clock::time_point{};
        runUntil([&] {
            if (gShowingResult && Clock::now() - pressed > std::chrono::milliseconds(700)) {
                pressed = Clock::now();
                requestResultExit();
                sample("result key");
            }
            return selectShown();
        }, "the select screen again", 45);
    }
    runFor(300);
    require(!intro || seen.contains("decide"), "the decide screen was never on screen");
    require(IsWindowVisible(gList) && GetWindowLongPtrW(gList, GWL_STYLE) & WS_VISIBLE, "the song list did not come back on select");

    std::cout << "== " << name << ": teardowns " << probe.teardowns << ", checks " << probe.samples
        << ", violation kinds " << probe.violations.size() << '\n';
    for (const auto& [what, count] : probe.violations) std::cout << "   FAIL x" << count << "  " << what << '\n';
    for (const auto& [transition, milliseconds] : probe.gaps)
        std::cout << "   gap " << transition << ": " << int(milliseconds + .5) << " ms without a GPU frame\n";
    const bool passed = probe.violations.empty();
    return passed;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3 && argc != 4) return 2;
    std::cout << std::unitbuf;
    // A modal box or a hang must not leave the test window on the desktop.
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(200));
        std::cout << "ERROR: watchdog timeout" << std::endl;
        ExitProcess(4);
    }).detach();
    const auto repository = std::filesystem::absolute(argv[1]);
    const auto output = std::filesystem::absolute(argv[2]);
    std::filesystem::remove_all(output);
    std::filesystem::create_directories(output);
    Gdiplus::GdiplusStartupInput input; Gdiplus::GdiplusStartup(&gGdiPlusToken, &input, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE); // The song's sounds are decoded as in the player.
    int result = 0;
    try {
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES}; InitCommonControlsEx(&controls);
        WNDCLASSW type{}; type.lpfnWndProc = ownerProc; type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"Lr2TransitionOwner";
        require(RegisterClassW(&type) != 0, "window class registration failed");
        evidence = output;
        writeChart(output / L"chart");
        Skins skins;
        if (argc == 4) {
            // The given settings file is only read.
            gSettingsFile = std::filesystem::absolute(argv[3]);
            skins = {readLr2IniPath(L"Select"), readLr2IniPath(L"Decide"), readLr2IniPath(L"Play7"), readLr2IniPath(L"Result")};
            gSettingsFile.clear();
        } else {
            skins = {flatSkin(output / L"select", 5, Gdiplus::Color(255, 20, 160, 60)),
                flatSkin(output / L"decide", 6, Gdiplus::Color(255, 30, 70, 200)),
                repository / L"Assets/Skins/Lr2Default/Play/play_7.lr2skin",
                flatSkin(output / L"result", 7, Gdiplus::Color(255, 200, 110, 20))};
        }
        for (const auto* skin : {&skins.select, &skins.decide, &skins.play, &skins.result})
            require(std::filesystem::is_regular_file(*skin), "an LR2 skin file is missing");
        openWindow(repository, output, skins);
        bool passed = true;
        for (const bool directComposition : {false, true})
            for (const bool intro : {true, false})
                passed &= run(directComposition, intro);
        probe.armed = false;
        gAudio.stop();
        std::cout << (passed ? "PASS: only LR2 pictures showed between the LR2 screens\n" :
            "FAIL: SevenMania's own surface showed between LR2 screens\n");
        ExitProcess(passed ? 0 : 1); // Process teardown releases the window and the player's threads.
    } catch (const std::exception& error) {
        std::cout << "ERROR: " << error.what() << std::endl;
        ExitProcess(3); // The window and the load worker are still alive; skip their teardown.
    }
    Gdiplus::GdiplusShutdown(gGdiPlusToken); gGdiPlusToken = 0; CoUninitialize();
    return result;
}
