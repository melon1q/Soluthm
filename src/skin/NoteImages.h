#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>

namespace sevenmania::skin {
enum class NotePart { Tap, LongStart, LongBody, LongEnd, Mine };

class NoteImages {
public:
    struct Image {
        int width{}, height{};
        Microsoft::WRL::ComPtr<ID2D1Bitmap> gpuBitmap;
        HDC dc{};
        HBITMAP bitmap{};
        HGDIOBJ previous{};
        uint32_t* pixels{};
        bool opaque = true;

        Image() = default;
        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;
        ~Image() {
            if (previous) SelectObject(dc, previous);
            if (bitmap) DeleteObject(bitmap);
            if (dc) DeleteDC(dc);
        }

        void drawRaster(uint32_t* target, int stride, int rows, int left, double top,
            int right, double bottom, const RECT& clip, float opacity) const {
            const int x0 = std::max({left, 0, static_cast<int>(clip.left)});
            const int x1 = std::min({right, stride, static_cast<int>(clip.right)});
            const double y0 = std::max({top, 0.0, static_cast<double>(clip.top)});
            const double y1 = std::min({bottom, static_cast<double>(rows), static_cast<double>(clip.bottom)});
            if (x0 >= x1 || y0 >= y1) return;

            // Advance in source pixels without dividing per output pixel.
            constexpr uint64_t unit = uint64_t{1} << 24;
            const uint64_t step = width * unit / (right - left);
            const uint64_t first = (x0 - left) * step + step / 2;
            const double scaleY = height / (bottom - top);
            for (int y = static_cast<int>(std::floor(y0)); y < static_cast<int>(std::ceil(y1)); ++y) {
                const double start = std::max(y0, static_cast<double>(y));
                const double end = std::min(y1, y + 1.0);
                const auto sy = std::clamp(static_cast<int>(((start + end) * 0.5 - top) * scaleY), 0, height - 1);
                const auto* source = pixels + static_cast<size_t>(sy) * width;
                auto* output = target + static_cast<size_t>(y) * stride + x0;
                const auto alpha = static_cast<unsigned>(std::lround((end - start) * opacity * 255));
                uint64_t sx = first;
                if (opaque && alpha == 255) {
                    for (int x = x0; x < x1; ++x, sx += step) *output++ = source[sx / unit];
                } else {
                    for (int x = x0; x < x1; ++x, sx += step, ++output)
                        *output = blend(source[sx / unit], *output, alpha);
                }
            }
        }

    private:
        static uint32_t blend(uint32_t source, uint32_t target, unsigned opacity) {
            const unsigned alpha = source >> 24;
            if (alpha == 0) return target;
            if (alpha == 255 && opacity == 255) return source;
            const unsigned inverse = 255 - (alpha * opacity + 127) / 255;
            const auto channel = [&](int shift) {
                return (((source >> shift) & 255) * opacity + ((target >> shift) & 255) * inverse + 127) / 255;
            };
            return 0xff000000u | (channel(16) << 16) | (channel(8) << 8) | channel(0);
        }
    };

    void clear() {
        images_ = {};
        gpuTarget_.Reset();
    }

    void load(const std::filesystem::path& skinFile) {
        constexpr std::array names{
            std::array<const wchar_t*, 5>{L"normal.png", L"long-start.png", L"long-body.png", L"long-end.png", L"mine.png"},
            std::array<const wchar_t*, 5>{L"scratch.png", L"scratch-long-start.png", L"scratch-long-body.png", L"scratch-long-end.png", nullptr}
        };
        const auto notes = skinFile.parent_path() / L"Assets" / L"Notes";
        decltype(images_) next;
        for (size_t row = 0; row < names.size(); ++row) {
            for (size_t part = 0; part < names[row].size(); ++part) {
                if (const auto* name = names[row][part]) next[row][part] = decode(notes / name);
            }
        }
        images_ = std::move(next);
        gpuTarget_.Reset();
    }

    void prepareGpu(ID2D1RenderTarget* target) {
        if (target == gpuTarget_.Get() || !target || empty()) return;
        releaseGpu();
        gpuTarget_ = target;
        const auto properties = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        for (const auto& group : images_) {
            for (const auto& image : group) {
                if (!image) continue;
                target->CreateBitmap(D2D1::SizeU(image->width, image->height), image->pixels, image->width * 4,
                    properties, &image->gpuBitmap);
            }
        }
    }

    void releaseGpu() {
        if (!gpuTarget_) return;
        for (const auto& group : images_)
            for (const auto& image : group)
                if (image) image->gpuBitmap.Reset();
        gpuTarget_.Reset();
    }

    bool empty() const {
        for (const auto& group : images_)
            for (const auto& image : group)
                if (image) return false;
        return true;
    }

    const Image* find(NotePart part, bool scratch) const {
        const auto index = static_cast<size_t>(part);
        if (scratch && images_[1][index]) return images_[1][index].get();
        return images_[0][index].get();
    }

private:
    static std::unique_ptr<Image> decode(const std::filesystem::path& path) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) return {};
        Gdiplus::Bitmap file(path.c_str(), FALSE);
        constexpr UINT maxSide = 1024;
        const UINT width = file.GetWidth(), height = file.GetHeight();
        if (file.GetLastStatus() != Gdiplus::Ok || !width || !height || width > maxSide || height > maxSide) return {};

        auto image = std::make_unique<Image>();
        image->width = static_cast<int>(width);
        image->height = static_cast<int>(height);
        image->dc = CreateCompatibleDC(nullptr);
        if (!image->dc) return {};

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = image->width;
        info.bmiHeader.biHeight = -image->height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* pixels{};
        image->bitmap = CreateDIBSection(image->dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!image->bitmap) return {};
        image->pixels = static_cast<uint32_t*>(pixels);
        image->previous = SelectObject(image->dc, image->bitmap);
        if (!image->previous) return {};

        Gdiplus::BitmapData data{};
        const Gdiplus::Rect bounds(0, 0, image->width, image->height);
        if (file.LockBits(&bounds, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return {};
        for (int y = 0; y < image->height; ++y) {
            const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const BYTE*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride);
            std::copy_n(row, width, image->pixels + static_cast<size_t>(y) * width);
        }
        file.UnlockBits(&data);
        image->opaque = std::all_of(image->pixels, image->pixels + static_cast<size_t>(width) * height,
            [](uint32_t pixel) { return (pixel >> 24) == 255; });
        return image;
    }

    std::array<std::array<std::unique_ptr<Image>, 5>, 2> images_{};
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> gpuTarget_;
};
} // namespace sevenmania::skin
