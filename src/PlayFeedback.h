#pragma once
#include "LaneLayout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// One small procedural sprite, reused by all hits. No per-frame GDI objects,
// image decoding or unbounded particle allocations.
class PlayFeedback {
    static constexpr int spriteWidth = 128, spriteHeight = 128;
    struct Splash { int lane{}; double born = -1; };
    std::array<Splash, 64> splashes_{};
    std::array<uint32_t, spriteWidth * spriteHeight> sprite_{};
    size_t next_{};
    unsigned combo_{};
public:
    PlayFeedback() {
        for (int y = 0; y < spriteHeight; ++y) for (int x = 0; x < spriteWidth; ++x) {
            const double nx = (x + 0.5 - spriteWidth / 2.0) / (spriteWidth / 2.0);
            const double ny = (y + 0.5 - spriteHeight / 2.0) / (spriteHeight / 2.0);
            const double radius = std::hypot(nx, ny);
            const double coverage = std::clamp((0.82 - radius) * 64 + 0.5, 0.0, 1.0);
            const double gradient = std::clamp(radius / 0.8, 0.0, 1.0);
            const unsigned r = static_cast<unsigned>(120 - 94 * gradient);
            const unsigned g = static_cast<unsigned>(226 - 94 * gradient);
            const unsigned b = 255;
            const unsigned alpha = static_cast<unsigned>(coverage * 225);
            sprite_[static_cast<size_t>(y) * spriteWidth + x] = (alpha << 24) | (r << 16) | (g << 8) | b;
        }
    }
    static double scale(double age) {
        if (age < 0 || age >= 0.28) return 0;
        if (age < 0.18) {
            const double t = age / 0.18 - 1;
            const double eased = 1 + 2.70158 * t * t * t + 1.70158 * t * t;
            return 0.12 + 0.88 * eased;
        }
        return 1;
    }
    static double opacity(double age) {
        if (age < 0 || age >= 0.28) return 0;
        return age < 0.18 ? 1 : std::clamp((0.28 - age) / 0.10, 0.0, 1.0);
    }
    void reset() { combo_ = 0; next_ = 0; for (auto& splash : splashes_) splash.born = -1; }
    void hit(int lane, double time) {
        if (lane < 0 || lane >= 8) return;
        ++combo_;
        splashes_[next_] = { lane, time };
        next_ = (next_ + 1) % splashes_.size();
    }
    void miss() { combo_ = 0; }
    unsigned combo() const { return combo_; }
    void draw(uint32_t* pixels, int width, int height, int fieldX, int laneWidth, int judgeY, double time, int scratchWidth = 0) const {
        if (!pixels || width <= 0 || height <= 0) return;
        const LaneLayout layout{ fieldX, laneWidth, scratchWidth > 0 ? scratchWidth : laneWidth };
        for (const auto& splash : splashes_) {
            if (splash.born < 0) continue;
            const double age = time - splash.born, size = scale(age);
            if (size <= 0) continue;
            const int targetWidth = std::max(1, static_cast<int>(std::lround(layout.width(splash.lane) * 1.20 * size)));
            const int targetHeight = targetWidth;
            const int left = layout.left(splash.lane) + (layout.width(splash.lane) - 2) / 2 - targetWidth / 2;
            const int top = judgeY + 1 - targetHeight / 2;
            const unsigned fade = static_cast<unsigned>(255 * opacity(age));
            for (int y = std::max(0, top); y < std::min(height, top + targetHeight); ++y) {
                const int sy = (y - top) * spriteHeight / targetHeight;
                auto* output = pixels + static_cast<size_t>(y) * width;
                for (int x = std::max(0, left); x < std::min(width, left + targetWidth); ++x) {
                    const uint32_t color = sprite_[static_cast<size_t>(sy) * spriteWidth + (x - left) * spriteWidth / targetWidth];
                    const unsigned alpha = ((color >> 24) * fade + 127) / 255;
                    if (!alpha) continue;
                    const uint32_t before = output[x];
                    const unsigned inverse = 255 - alpha;
                    const unsigned r = (((color >> 16) & 255) * alpha + ((before >> 16) & 255) * inverse + 127) / 255;
                    const unsigned g = (((color >> 8) & 255) * alpha + ((before >> 8) & 255) * inverse + 127) / 255;
                    const unsigned b = ((color & 255) * alpha + (before & 255) * inverse + 127) / 255;
                    output[x] = 0xff000000u | (r << 16) | (g << 8) | b;
                }
            }
        }
    }
};
