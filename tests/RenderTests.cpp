// Exercise the exact renderer used by the app, including real BGA event changes.
// This target is opt-in and never links into the distributed player.
#include "../src/Main.cpp"
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) { std::wcerr << L"Usage: BmsRenderTests chart.bme trace.csv\n"; return 2; }
    auto parsed = bms::BmsParser().parse(argv[1]);
    if (!parsed.chart.playable) { std::wcerr << parsed.chart.blockReason << L'\n'; return 1; }
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&gGdiPlusToken, &input, nullptr) != Gdiplus::Ok) return 1;
    gWindow = CreateWindowW(L"STATIC", L"Render fixture", WS_OVERLAPPEDWINDOW,
        0, 0, 1280, 860, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    RECT client{}; GetClientRect(gWindow, &client);
    gWindowWidth = client.right; gWindowHeight = client.bottom;
    HDC reference = GetDC(gWindow);
    ensureBackBuffer(reference, client.right, client.bottom);
    gCharts.push_back(std::move(parsed.chart));
    gActiveChartIndex = 0;
    gHit.assign(gCharts[0].notes.size(), 0);
    gNoteSpeed = argc > 3 ? std::stod(argv[3]) : 5;
    const double firstSecond = argc > 4 ? std::stod(argv[4]) : 3;
    gFpsEpoch = std::chrono::steady_clock::now();
    BMS_PERF_SESSION(std::filesystem::path(argv[2]));
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 240; ++i) {
        gPlayhead = firstSecond + i / 15.0;
        gMissBgaUntil = gPlayhead + 2.5;
        BMS_PERF_BEGIN();
        updateBgaState(gCharts[0], gPlayhead);
        drawGameScreen(gBackBufferDc);
        GdiFlush();
        BMS_PERF_FINISH(gPlayhead);
    }
    const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::cout << "240 real BGA/notes renders: " << milliseconds << " ms, average " << milliseconds / 240 << " ms\n";
    perf::trace.file.close();
    ReleaseDC(gWindow, reference);
    SelectObject(gBackBufferDc, gBackBufferOriginalBitmap);
    DeleteObject(gBackBufferBitmap); DeleteDC(gBackBufferDc);
    if (gBgaBackplateDc) {
        SelectObject(gBgaBackplateDc, gBgaBackplateOriginalBitmap);
        DeleteObject(gBgaBackplateBitmap); DeleteDC(gBgaBackplateDc);
    }
    DestroyWindow(gWindow);
    for (const auto& [color, brush] : gBrushCache) { (void)color; DeleteObject(brush); }
    gBgaRaster.reset();
    Gdiplus::GdiplusShutdown(gGdiPlusToken); gGdiPlusToken = 0;
    return 0;
}
