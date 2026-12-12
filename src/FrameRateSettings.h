#pragma once
#include <array>
#include <algorithm>

inline constexpr int vsyncFps = -1;
inline constexpr int unlimitedFpsLimit = 1500;
// Test-only: no frame pacing at all (no 1500 Hz ceiling).
inline constexpr int uncappedFps = -3;
inline constexpr bool validFpsSetting(int fps) { return fps == vsyncFps || fps == uncappedFps || (fps >= 0 && fps <= unlimitedFpsLimit); }
// Fixed rates ascend first, then the special modes. Settings store the FPS value, never the index.
inline constexpr int customFpsChoice = -2;
inline constexpr std::array<int, 11> frameRateValues{60, 144, 240, 400, 600, 800, 1000, 0, vsyncFps, customFpsChoice, uncappedFps};
inline constexpr std::array<const wchar_t*, 11> frameRateLabels{
    L"60 FPS", L"144 FPS", L"240 FPS", L"400 FPS", L"600 FPS", L"800 FPS", L"1000 FPS", L"무제한 (최대 1500 FPS)", L"VSync", L"사용자 설정", L"완전 무제한 (테스트)"};
inline int frameRateIndex(int fps) {
    auto found = std::find(frameRateValues.begin(), frameRateValues.end(), fps);
    if (found == frameRateValues.end()) found = std::find(frameRateValues.begin(), frameRateValues.end(), customFpsChoice);
    return static_cast<int>(found - frameRateValues.begin());
}
