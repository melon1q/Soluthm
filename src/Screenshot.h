#pragma once
// F6: saves what the game window shows as a PNG. The picture is read from the desktop, so one path
// covers every screen (GDI, D3D11, DirectComposition, child controls) without touching the renderer,
// and the read, the encode and the disk write all run on a worker thread.
//
// Include after <windows.h> and <gdiplus.h>; GDI+ has to be running until wait() has returned.
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace bms {

inline std::wstring screenshotFileName(const SYSTEMTIME& time) {
    wchar_t name[48]{};
    swprintf_s(name, L"%04u%02u%02u_%02u%02u%02u_%03u.png", static_cast<unsigned>(time.wYear),
        static_cast<unsigned>(time.wMonth), static_cast<unsigned>(time.wDay), static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute), static_cast<unsigned>(time.wSecond), static_cast<unsigned>(time.wMilliseconds));
    return name;
}

// Writes the window's client area as it is on the desktop. False if nothing could be read or written.
inline bool captureWindowToPng(HWND window, const std::filesystem::path& path) {
    // A new thread does not inherit the UI thread's DPI context; read true pixels like the game draws.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RECT client{};
    POINT origin{};
    if (!GetClientRect(window, &client) || !ClientToScreen(window, &origin) || client.right <= 0 || client.bottom <= 0)
        return false;
    const int width = client.right, height = client.bottom;
    const HDC screen = GetDC(nullptr);
    if (!screen) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    bool saved = false;
    if (memory && bitmap && pixels) {
        const HGDIOBJ previous = SelectObject(memory, bitmap);
        if (BitBlt(memory, 0, 0, width, height, screen, origin.x, origin.y, SRCCOPY | CAPTUREBLT)) {
            GdiFlush();
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
            static constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
            // 32bppRGB: the fourth byte of a desktop read is not an alpha channel.
            Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppRGB, static_cast<BYTE*>(pixels));
            saved = image.GetLastStatus() == Gdiplus::Ok && image.Save(path.c_str(), &png, nullptr) == Gdiplus::Ok;
        }
        SelectObject(memory, previous);
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return saved;
}

// One screenshot at a time. request(), wait() and path() belong to the window's thread.
class ScreenshotWriter {
public:
    ~ScreenshotWriter() { wait(); }
    // Posts doneMessage (wParam: 1 saved, 0 failed; lParam: 1 automatic, 0 asked for by the player) to the window.
    // An automatic one is only taken while the window is in front. False while one is still being written.
    bool request(HWND window, std::filesystem::path path, UINT doneMessage, bool automatic = false) {
        if (busy_) return false;
        wait();
        path_ = std::move(path);
        busy_ = true;
        try {
            worker_ = std::thread([this, window, doneMessage, automatic, target = path_] {
                bool saved = false;
                try {
                    if (!automatic || (GetForegroundWindow() == window && !IsIconic(window)))
                        saved = captureWindowToPng(window, target);
                } catch (...) {}
                busy_ = false;
                PostMessageW(window, doneMessage, saved ? 1 : 0, automatic ? 1 : 0);
            });
        } catch (...) {
            busy_ = false;
            return false;
        }
        return true;
    }
    void wait() { if (worker_.joinable()) worker_.join(); }
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::thread worker_;
    std::atomic<bool> busy_{false};
    std::filesystem::path path_;
};

} // namespace bms
