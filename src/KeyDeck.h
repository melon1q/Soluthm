#pragma once
#include "LaneLayout.h"
#include "TurntableImage.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

class ScratchDisc {
    double angle_{}, lastTime_{};
    bool stopped_{};
public:
    void reset() { angle_ = lastTime_ = 0; stopped_ = false; }
    void update(double time, bool pressed) {
        constexpr double pi = 3.141592653589793;
        if (!stopped_) angle_ = std::fmod(angle_ + std::max(0.0, time - lastTime_) * pi, 2 * pi);
        lastTime_ = time;
        stopped_ = pressed;
    }
    double angle() const { return angle_; }
};

// Procedural controller panel; direct pixels keep high-FPS rendering inexpensive.
class KeyDeck {
public:
    static void draw(uint32_t* pixels, int width, int height, int fieldX, int laneWidth, int judgeY, const std::array<bool, 8>& pressed, double discAngle = 0, int scratchWidth = 0, const TurntableImage* turntable = nullptr) {
        if (!pixels || width <= 0 || height <= 0 || laneWidth <= 0) return;
        const int panelTop = judgeY + 4;
        const LaneLayout layout{ fieldX, laneWidth, scratchWidth > 0 ? scratchWidth : laneWidth };
        const int left = std::max(0, fieldX), right = std::min(width, fieldX + layout.totalWidth());
        if (left >= right) return;
        for (int y = std::max(0, panelTop + 83); y < height; ++y)
            std::fill_n(pixels + static_cast<size_t>(y) * width + left, right - left, 0xff171c22u);
        const double cosine = std::cos(discAngle), sine = std::sin(discAngle);
        for (int y = std::max(0, panelTop); y < std::min(height, panelTop + 108); ++y) {
            const int py = y - panelTop;
            for (int x = std::max(0, fieldX); x < std::min(width, fieldX + layout.totalWidth()); ++x) {
                const int relativeX = x - fieldX;
                int lane = 0;
                for (int candidate = 1; candidate < 8; ++candidate) {
                    if (relativeX >= layout.left(candidate) - fieldX) lane = candidate;
                    else break;
                }
                const int px = x - layout.left(lane);
                const int thisLaneWidth = layout.width(lane);
                uint32_t color = py < 3 ? 0xff67717au : py > 82 ? 0xff171c22u : 0xff232a32u;
                if (lane == 0) {
                    if (!turntable || !turntable->loaded()) {
                        const double dx = px - (layout.scratchWidth - 1) / 2.0, dy = py - 42.0;
                        const double radius = std::hypot(dx, dy);
                        const double outer = std::min(40.0, layout.scratchWidth * 0.44);
                        if (radius < outer) color = 0xffc4ced4u;
                        if (radius < outer - 2) color = pressed[0] ? 0xff38bdf8u : 0xff698b70u;
                        if (radius < outer - 4) color = 0xff10151cu;
                        if (radius < outer - 8 && radius > outer - 10) color = 0xff353d48u;
                        const double hub = outer * 0.36;
                        if (radius < hub) color = pressed[0] ? 0xff72dcffu : 0xff344eabu;
                        if (radius < hub - 1) color = pressed[0] ? 0xff38bdf8u : 0xff293a78u;
                        if (radius > hub + 2 && radius < outer - 6 && dx * cosine + dy * sine > 0 && std::abs(-dx * sine + dy * cosine) < 1.3) color = 0xffaebdccu;
                    }
                } else {
                    const int ky = py - (pressed[static_cast<size_t>(lane)] ? 2 : 0);
                    if (px >= 5 && px < thisLaneWidth - 5 && ky >= 5 && ky < 79) color = 0xff090d12u;
                    if (px >= 8 && px < thisLaneWidth - 8 && ky >= 7 && ky < 69) {
                        const bool white = lane % 2 != 0;
                        const int shade = white ? 235 - (ky - 7) * 100 / 62 : 93 - (ky - 7) * 53 / 62;
                        color = 0xff000000u | (shade << 16) | (shade << 8) | shade;
                        if (ky < 10 || px == 8) color = white ? 0xfff2f5f7u : 0xffa7b0b8u;
                    }
                    if (px >= 12 && px < thisLaneWidth - 12 && ky >= 73 && ky < 77) color = 0xff606a73u;
                }
                if (pressed[static_cast<size_t>(lane)] && py >= 5 && py < 82) {
                    color = 0xff000000u | (((color >> 16) & 255) / 2 << 16) |
                        (((color >> 8) & 255) / 2 << 8) | ((color & 255) / 2);
                }
                pixels[static_cast<size_t>(y) * width + x] = color;
            }
        }
        if (turntable && turntable->loaded())
            turntable->draw(pixels, width, height, fieldX + layout.scratchWidth / 2, panelTop + 42, discAngle);
    }
};
