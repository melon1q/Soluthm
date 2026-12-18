#pragma once
// NV12 (4:2:0, Y plane then interleaved UV plane) helpers shared by the video decoder
// (CPU copy for HUD regions / GDI paths) and the GPU video-processor path.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace nv12 {

enum class Matrix { Bt601, Bt709 };

// One decoded NV12 frame, tightly packed: width*height luma bytes, then width*height/2 UV bytes.
struct View {
    int width{}, height{};
    Matrix matrix{Matrix::Bt709};
    bool fullRange{};
    uint64_t generation{};
    const uint8_t* data{};
    std::shared_ptr<const void> owner; // keeps `data` alive
    // Partial CPU frames must be completed before a failed video upload falls back to RGB.
    const uint32_t* (*complete)(const void*){};
    explicit operator bool() const { return data && width > 0 && height > 0; }
};

inline size_t bytes(int width, int height) { return static_cast<size_t>(width) * height * 3 / 2; }

// Fixed-point (x1024) YUV -> BGRA, matching the D3D11 video processor's nominal
// ranges (16-235 limited, or 0-255 full). Chroma is shared by each 2x2 block.
inline void convertRow(const uint8_t* source, int width, int height, Matrix matrix, bool fullRange,
                       int y, int left, int right, uint32_t* row) {
    struct Coefficients { int y, rv, gu, gv, bu; };
    const Coefficients c = fullRange
        ? (matrix == Matrix::Bt709 ? Coefficients{1024, 1613, 192, 479, 1900} : Coefficients{1024, 1436, 352, 731, 1815})
        : (matrix == Matrix::Bt709 ? Coefficients{1192, 1836, 218, 546, 2163} : Coefficients{1192, 1634, 401, 833, 2066});
    const int yOffset = fullRange ? 0 : 16;
    const uint8_t* uvPlane = source + static_cast<size_t>(width) * height;
    const auto clamp = [](int v) { return static_cast<uint32_t>(std::clamp(v >> 10, 0, 255)); };
    const uint8_t* luma = source + static_cast<size_t>(y) * width;
    const uint8_t* uv = uvPlane + static_cast<size_t>(y / 2) * width;
    for (int x = left; x < right; ++x) {
        const int l = (luma[x] - yOffset) * c.y + 512;
        const int u = uv[x & ~1] - 128, v = uv[(x & ~1) + 1] - 128;
        row[x] = 0xff000000u | (clamp(l + c.rv * v) << 16) | (clamp(l - c.gu * u - c.gv * v) << 8) | clamp(l + c.bu * u);
    }
}

inline void toBgra(const uint8_t* source, int width, int height, Matrix matrix, bool fullRange, uint32_t* out) {
    for (int y = 0; y < height; ++y)
        convertRow(source, width, height, matrix, fullRange, y, 0, width, out + size_t(y) * width);
}

// Copy a decoder buffer (luma pitch `pitch`, chroma plane starting after `alignedHeight`
// luma rows) into a tightly packed NV12 frame.
inline bool pack(const uint8_t* buffer, size_t length, size_t pitch, int width, int height, int alignedHeight,
                 std::vector<uint8_t>& out, int outputWidth = 0, int outputHeight = 0) {
    if (!outputWidth && !outputHeight) { outputWidth = width; outputHeight = height; }
    if (outputWidth <= 0 || outputHeight <= 0 || outputWidth > 16384 || outputHeight > 16384 ||
        uint64_t(outputWidth) * outputHeight * 4 > 256ull * 1024 * 1024 ||
        (outputWidth & 1) || (outputHeight & 1)) return false;
    if (width <= 0 || height <= 0 || (width & 1) || (height & 1) || pitch < static_cast<size_t>(width) || alignedHeight < height) return false;
    const size_t chromaOffset = pitch * static_cast<size_t>(alignedHeight);
    if (length < chromaOffset + pitch * static_cast<size_t>(height / 2 - 1) + static_cast<size_t>(width)) return false;
    out.resize(bytes(outputWidth, outputHeight));
    if (outputWidth > width || outputHeight > height) {
        const auto interpolate = [pitch](const uint8_t* input, uint8_t* output, int sw, int sh,
                                         int dw, int dh, int channels) {
            constexpr int unit = 256;
            const auto position = [](int index, int source, int target) {
                const auto centered = (int64_t(2 * index + 1) * source * unit) / (2 * target) - unit / 2;
                return static_cast<int>(std::clamp<int64_t>(centered, 0, int64_t(source - 1) * unit));
            };
            const auto mix = [](int a, int b, int weight) { return a * (unit - weight) + b * weight; };
            for (int y = 0; y < dh; ++y) {
                const int sy = position(y, sh, dh);
                const int y0 = sy / unit, y1 = std::min(y0 + 1, sh - 1);
                const auto* first = input + size_t(y0) * pitch;
                const auto* second = input + size_t(y1) * pitch;
                for (int x = 0; x < dw; ++x) {
                    const int sx = position(x, sw, dw);
                    const int x0 = sx / unit * channels, x1 = std::min(sx / unit + 1, sw - 1) * channels;
                    for (int c = 0; c < channels; ++c) {
                        const int top = mix(first[x0 + c], first[x1 + c], sx % unit);
                        const int bottom = mix(second[x0 + c], second[x1 + c], sx % unit);
                        *output++ = static_cast<uint8_t>((mix(top, bottom, sy % unit) + unit * unit / 2) / (unit * unit));
                    }
                }
            }
        };
        interpolate(buffer, out.data(), width, height, outputWidth, outputHeight, 1);
        interpolate(buffer + chromaOffset, out.data() + size_t(outputWidth) * outputHeight,
                    width / 2, height / 2, outputWidth / 2, outputHeight / 2, 2);
        return true;
    }
    if (outputWidth != width || outputHeight != height) {
        // Nearest-neighbor reduction directly from the decoder's padded buffer.
        const auto decimate = [pitch, height, outputHeight](const uint8_t* input, uint8_t* output,
                                  int samples, int target, int rows, int channels) {
            const uint64_t step = (uint64_t(samples) << 32) / target;
            for (int y = 0; y < rows; ++y) {
                const auto sourceY = ((2ull * y + 1) * height) / (2ull * outputHeight);
                const auto* row = input + sourceY * pitch;
                uint64_t x = step / 2;
                for (int i = 0; i < target; ++i, x += step) {
                    const auto offset = (x >> 32) * channels;
                    for (int c = 0; c < channels; ++c) *output++ = row[offset + c];
                }
            }
        };
        decimate(buffer, out.data(), width, outputWidth, outputHeight, 1);
        decimate(buffer + chromaOffset, out.data() + size_t(outputWidth) * outputHeight,
                 width / 2, outputWidth / 2, outputHeight / 2, 2);
        return true;
    }
    for (int y = 0; y < height; ++y)
        std::copy_n(buffer + static_cast<size_t>(y) * pitch, width, out.data() + static_cast<size_t>(y) * width);
    uint8_t* uvOut = out.data() + static_cast<size_t>(width) * height;
    for (int y = 0; y < height / 2; ++y)
        std::copy_n(buffer + chromaOffset + static_cast<size_t>(y) * pitch, width, uvOut + static_cast<size_t>(y) * width);
    return true;
}

} // namespace nv12
