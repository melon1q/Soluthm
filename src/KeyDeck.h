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
    static void drawScratchRim(uint32_t* pixels, int width, int height, int centerX, int centerY, bool pressed) {
        constexpr double outer = 46.0;
        for (int y = std::max(0, centerY - 47); y <= std::min(height - 1, centerY + 47); ++y) {
            auto* row = pixels + static_cast<size_t>(y) * width;
            for (int x = std::max(0, centerX - 47); x <= std::min(width - 1, centerX + 47); ++x) {
                const double radius = std::hypot(x - centerX, y - centerY);
                uint32_t color{};
                if (radius >= 45.0 && radius <= outer) color = 0xff31343du;
                else if (radius >= 43.0 && radius < 45.0) color = pressed ? 0xff747d89u : 0xffaeb7c3u;
                else if (radius >= 41.0 && radius < 43.0) color = 0xffc1c8d2u;
                else if (radius >= 39.0 && radius < 41.0) color = 0xff626a77u;
                else continue;
                row[x] = color;
            }
        }
    }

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
                    const bool keyPressed = pressed[static_cast<size_t>(lane)];
                    const int ky = py - (keyPressed ? 2 : 0);
                    const int center = thisLaneWidth / 2;
                    if (px >= 3 && px < thisLaneWidth - 3 && py >= 4 && py < 82) {
                        const int edgeLight = std::clamp(148 - std::abs(px - center) * 3, 72, 148);
                        color = 0xff000000u | (edgeLight << 16) | (edgeLight << 8) | edgeLight;
                        if (py == 4 || px == 3) color = 0xffc3c9d0u;
                        if (px == thisLaneWidth - 4 || py == 81) color = 0xff171a20u;
                    }
                    if (px >= 6 && px < thisLaneWidth - 6 && ky >= 7 && ky < 69) {
                        const bool white = lane % 2 != 0;
                        const int shade = white ? 246 - (ky - 7) * 126 / 62 : 102 - (ky - 7) * 80 / 62;
                        color = 0xff000000u | (shade << 16) | (shade << 8) | shade;
                        const int leftEdge = 6, rightEdge = thisLaneWidth - 7;
                        if (ky == 7 || px == leftEdge) color = white ? 0xfff7f8f9u : 0xffc5c9ceu;
                        if (px == rightEdge || ky == 68) color = white ? 0xff686c73u : 0xff080a0d;
                        if (ky >= 8 && ky <= 10 && px > leftEdge + 2 && px < rightEdge - 2)
                            color = white ? 0xfff8f9fau : 0xffd2d5d9u;
                    }
                    if (px >= 7 && px < thisLaneWidth - 7 && py >= 70 && py < 79) {
                        const int ledge = py < 72 ? 126 : py < 76 ? 68 : 36;
                        color = 0xff000000u | (ledge << 16) | (ledge << 8) | ledge;
                        if (py == 71) color = 0xffc4c9cfu;
                        if (py == 77 && px > 12 && px < thisLaneWidth - 12) color = 0xff858d97u;
                    }
                }
                if (pressed[static_cast<size_t>(lane)] && py >= 5 && py < 82) {
                    color = 0xff000000u | (((color >> 16) & 255) / 2 << 16) |
                        (((color >> 8) & 255) / 2 << 8) | ((color & 255) / 2);
                }
                pixels[static_cast<size_t>(y) * width + x] = color;
            }
        }
        if (turntable && turntable->loaded()) {
            const int centerX = fieldX + layout.scratchWidth / 2;
            const int centerY = panelTop + 42;
            drawScratchRim(pixels, width, height, centerX, centerY, pressed[0]);
            turntable->draw(pixels, width, height, centerX, centerY, discAngle, 80);
        }
    }
};
