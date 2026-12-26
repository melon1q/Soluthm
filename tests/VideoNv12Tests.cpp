#include "VideoNv12.h"
#include "BgaVideoResolution.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
static void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
static int channel(uint32_t p, int shift) { return int((p >> shift) & 255); }
int main() { try {
    using namespace nv12;
    std::vector<uint8_t> frame(bytes(4, 2));
    uint32_t out[8]{};
    const auto fill = [&](uint8_t y, uint8_t u, uint8_t v) {
        std::fill_n(frame.begin(), 8, y); for (size_t i = 8; i < frame.size(); i += 2) { frame[i] = u; frame[i + 1] = v; }
    };
    fill(16, 128, 128); toBgra(frame.data(), 4, 2, Matrix::Bt709, false, out);
    check(out[0] == 0xff000000u, "limited black");
    fill(235, 128, 128); toBgra(frame.data(), 4, 2, Matrix::Bt709, false, out);
    check(channel(out[0], 16) >= 254 && channel(out[0], 8) >= 254 && channel(out[0], 0) >= 254, "limited white");
    fill(0, 128, 128); toBgra(frame.data(), 4, 2, Matrix::Bt601, true, out);
    check(out[0] == 0xff000000u, "full-range black");
    // BT.709 limited red (R'G'B' 1,0,0): Y=63 U=102 V=240.
    fill(63, 102, 240); toBgra(frame.data(), 4, 2, Matrix::Bt709, false, out);
    check(channel(out[0], 16) >= 250 && channel(out[0], 8) <= 5 && channel(out[0], 0) <= 5, "BT.709 red");
    // BT.601 limited red: Y=81 U=90 V=240.
    fill(81, 90, 240); toBgra(frame.data(), 4, 2, Matrix::Bt601, false, out);
    check(channel(out[0], 16) >= 250 && channel(out[0], 8) <= 5 && channel(out[0], 0) <= 5, "BT.601 red");
    // pack(): padded pitch and plane height (1080 -> 1088 style).
    const int w = 4, h = 2, pitch = 8, aligned = 4;
    std::vector<uint8_t> buffer(pitch * aligned * 3 / 2, 0xee);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) buffer[y * pitch + x] = uint8_t(10 * y + x);
    for (int x = 0; x < w; ++x) buffer[pitch * aligned + x] = uint8_t(100 + x);
    std::vector<uint8_t> packed;
    check(pack(buffer.data(), buffer.size(), pitch, w, h, aligned, packed) && packed.size() == bytes(w, h), "pack failed");
    check(packed[0] == 0 && packed[5] == 11 && packed[8] == 100 && packed[11] == 103, "pack layout wrong");
    const auto expected = packed;
    check(pack(expected.data(), expected.size(), w, w, h, h, packed) && packed == expected,
          "contiguous NV12 pack layout wrong");
    std::vector<uint8_t> paddedLuma(w * aligned + w * h / 2, 0xee);
    std::copy_n(expected.begin(), w * h, paddedLuma.begin());
    std::copy_n(expected.begin() + w * h, w * h / 2, paddedLuma.begin() + w * aligned);
    check(pack(paddedLuma.data(), paddedLuma.size(), w, w, h, aligned, packed) && packed == expected,
          "bulk NV12 pack included luma padding or missed chroma");
    check(!pack(buffer.data(), buffer.size(), pitch, 3, 2, aligned, packed), "odd width accepted");
    check(!pack(buffer.data(), 10, pitch, w, h, aligned, packed), "short buffer accepted");
    check(pack(buffer.data(), buffer.size(), pitch, w, h, aligned, packed, 2, 2) &&
          packed == std::vector<uint8_t>{1, 3, 11, 13, 102, 103}, "scaled padded NV12 layout");
    check(!pack(buffer.data(), buffer.size(), pitch, w, h, aligned, packed, 3, 2), "odd output width accepted");
    using bms::VideoFrameSize;
    check(!pack(buffer.data(), buffer.size(), pitch, w, h, aligned, packed, 8, 4), "NV12 pack must not enlarge");
    using bms::scaleBgaVideoSize;
    check(scaleBgaVideoSize(1920, 1080, 50, true) == VideoFrameSize{960, 540}, "0.5x HD scale");
    check(scaleBgaVideoSize(320, 240, 50, true) == VideoFrameSize{160, 120}, "0.5x SD scale");
    check(scaleBgaVideoSize(1920, 1080, 125, true) == VideoFrameSize{2400, 1350}, "1.25x scale");
    check(scaleBgaVideoSize(1920, 1080, 100, true) == VideoFrameSize{1920, 1080}, "1x scale");
    check(scaleBgaVideoSize(1080, 1920, 75, true) == VideoFrameSize{810, 1440}, "portrait NV12 scale");
    check(scaleBgaVideoSize(26, 10, 25, true) == VideoFrameSize{6, 2}, "even NV12 dimensions");
    check(scaleBgaVideoSize(26, 10, 25, false) == VideoFrameSize{6, 2}, "fractional RGB dimensions");
    check(scaleBgaVideoSize(8192, 8192, 200, false) == VideoFrameSize{8192, 8192}, "oversized frame");
    check(scaleBgaVideoSize(1920, 1080, 999, false) == VideoFrameSize{1920, 1080}, "invalid scale");
    {   // Informational: CPU cost of one 1080p conversion (decode worker, not the frame loop).
        std::vector<uint8_t> big(bytes(1920, 1080), 128); std::vector<uint32_t> rgb(1920 * 1080);
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 10; ++i) toBgra(big.data(), 1920, 1080, Matrix::Bt709, false, rgb.data());
        std::cout << "1080p NV12->BGRA: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 10 << " ms\n";
    }
    std::cout << "nv12 tests passed\n"; return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
