#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>

namespace sevenmania {
// The last LR2 frame, kept on the window's own surface. The GPU output is torn down and rebuilt between
// screens, and until the next LR2 frame is ready the window shows what it holds itself; without this
// that is an old SevenMania picture.
class Lr2FrameHold {
public:
    // pixels are BGRA, top-down. Empty pixels (a frame that could not be read back) paint black.
    // Called while the GPU output still covers the window, so the picture is there when it goes.
    void keep(HWND window, const std::vector<uint32_t>& pixels, int width, int height) {
        pixels_ = pixels;
        width_ = width;
        height_ = height;
        RECT client{};
        if (!IsWindow(window) || !GetClientRect(window, &client)) return;
        // Not GetDC: the window clips its children, and the picture must also reach under the GPU
        // output child window.
        if (const HDC dc = GetDCEx(window, nullptr, DCX_CACHE)) {
            draw(dc, client);
            ReleaseDC(window, dc);
            GdiFlush();
        }
    }
    void draw(HDC dc, const RECT& client) const {
        if (empty() || width_ <= 0 || height_ <= 0 || pixels_.size() < static_cast<size_t>(width_) * height_) {
            FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            return;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width_;
        info.bmiHeader.biHeight = -height_;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        const int mode = SetStretchBltMode(dc, COLORONCOLOR);
        StretchDIBits(dc, client.left, client.top, client.right - client.left, client.bottom - client.top,
            0, 0, width_, height_, pixels_.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        SetStretchBltMode(dc, mode);
    }
    bool empty() const noexcept { return pixels_.empty(); }
    void clear() noexcept { pixels_.clear(); }

private:
    std::vector<uint32_t> pixels_;
    int width_{}, height_{};
};
}
