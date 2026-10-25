#include "../src/Main.cpp"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

std::uint32_t printList() {
    RECT bounds{}; GetClientRect(gList, &bounds);
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = bounds.right; info.bmiHeader.biHeight = -bounds.bottom;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void* pixels{};
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    require(bitmap && pixels, "unable to allocate native list capture");
    HGDIOBJ previous = SelectObject(dc, bitmap);
    SendMessageW(gList, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
    GdiFlush();
    const auto* first = static_cast<const std::uint32_t*>(pixels);
    const bool rendered = std::any_of(first, first + static_cast<size_t>(bounds.right) * bounds.bottom,
        [](auto pixel) { return (pixel & 0xFFFFFFu) != 0; });
    const auto bottomPixel = first[static_cast<size_t>(bounds.right) * bounds.bottom - 1] & 0xFFFFFFu;
    SelectObject(dc, previous); DeleteObject(bitmap); DeleteDC(dc);
    require(rendered && gRmlSongList.enabled(), "native list did not use its RmlUi painter");
    return bottomPixel;
}
} // namespace

int wmain() {
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&gGdiPlusToken, &input, nullptr) != Gdiplus::Ok) return 1;
    int result = 0;
    try {
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES};
        InitCommonControlsEx(&controls);
        // No wWinMain startup: no settings file, song scan or audio device.
        gSettingsFile.clear(); gCpuPerformanceMode = false;
        gSongPreviewEnabled = false; gBrowseBackgroundMode = 0;
        WNDCLASSW type{};
        type.lpfnWndProc = windowProc; type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"BmsRmlUiListHostTest";
        require(RegisterClassW(&type) != 0, "unable to register native test window");
        HWND window = CreateWindowW(type.lpszClassName, L"RmlUi host test", WS_OVERLAPPEDWINDOW,
            0, 0, 1280, 800, nullptr, nullptr, type.hInstance, nullptr);
        require(window && gList, "unable to create actual browse controls");
        std::cout << "Browse controls created.\n" << std::flush;

        for (int song = 0; song < 60; ++song) {
            for (int variant = 0; variant < 2; ++variant) {
                bms::Chart chart;
                chart.path = std::filesystem::path(L"C:/BmsSyntheticRmlUiFixture") / std::to_wstring(song) /
                    (std::to_wstring(variant) + L".bms");
                chart.title = L"곡 제목 <&> " + std::to_wstring(song);
                chart.artist = L"Test 작곡가"; chart.subtitle = variant ? L"ANOTHER" : L"NORMAL";
                chart.playLevel = variant ? L"12" : L"5";
                chart.playable = true; chart.mode = bms::ChartMode::SevenKey;
                gCharts.push_back(std::move(chart));
            }
        }
        buildSongGroups(); rebuildSongRows();
        std::cout << "Synthetic library connected.\n" << std::flush;
        require(ListView_GetItemCount(gList) == 60 && selectedGroupIndex() == 0, "fixture grouping/initial selection failed");
        printList();
        std::cout << "Native list painted.\n" << std::flush;
        SendMessageW(gList, WM_KEYDOWN, VK_DOWN, 0);
        require(selectedGroupIndex() == 1, "native keyboard navigation lost Rust selection");
        const int beforeVariant = selectedIndex();
        require(cycleSelectedVariant(1) && selectedIndex() != beforeVariant, "variant navigation failed with RmlUi painting");
        const auto selectedPath = gCharts[static_cast<size_t>(selectedIndex())].path;
        toggleSongSort();
        std::cout << "Keyboard, variant and sort processed.\n" << std::flush;
        require(gCharts[static_cast<size_t>(selectedIndex())].path == selectedPath, "sorting lost the selected chart");
        ListView_EnsureVisible(gList, 20, FALSE);
        printList();
        std::cout << "Scrolled list painted.\n" << std::flush;
        RECT row{}; require(ListView_GetItemRect(gList, 20, &row, LVIR_BOUNDS), "native row bounds unavailable");
        LVHITTESTINFO hit{}; hit.pt = {20, (row.top + row.bottom) / 2};
        require(ListView_HitTest(gList, &hit) == 20, "display row and native hit testing disagree");
        // ListView can enter a drag-detection message loop on button-down.
        // Queue both events so that loop can receive the matching button-up.
        PostMessageW(gList, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(hit.pt.x, hit.pt.y));
        PostMessageW(gList, WM_LBUTTONUP, 0, MAKELPARAM(hit.pt.x, hit.pt.y));
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        require(ListView_GetNextItem(gList, -1, LVNI_SELECTED) == 20, "native row click selection failed");
        std::cout << "Mouse click processed.\n" << std::flush;
        SetWindowPos(window, nullptr, 0, 0, 1000, 720, SWP_NOZORDER | SWP_NOACTIVATE);
        printList();
        captureBrowseBackdrop();
        std::cout << "Browse backdrop captured.\n" << std::flush;
        require(gResultBackdropPixels && gRmlSongList.enabled(), "browse/result capture failed with RmlUi list");
        ListView_DeleteAllItems(gList);
        require(printList() == 0x404040u, "empty native list did not reveal the parent browse background");
        DestroyWindow(window); gWindow = nullptr;
        std::cout << "RmlUi host: native keyboard, mouse, sort, variant, scroll, resize and browse capture passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; result = 1;
        if (gWindow && IsWindow(gWindow)) DestroyWindow(gWindow);
    }
    Gdiplus::GdiplusShutdown(gGdiPlusToken);
    return result;
}
