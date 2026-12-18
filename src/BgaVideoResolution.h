#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace bms {

struct VideoFrameSize {
    int width, height;
    bool operator==(const VideoFrameSize&) const = default;
};

inline constexpr std::array<std::pair<int, const wchar_t*>, 7> bgaVideoScaleOptions{{
    {25, L"0.25x"}, {50, L"0.5x"}, {75, L"0.75x"}, {100, L"1x"},
    {125, L"1.25x"}, {150, L"1.5x"}, {200, L"2x"}
}};

inline constexpr std::array<const wchar_t*, 4> bgaSharpeningLabels{L"끔", L"약하게", L"중간", L"강하게"};
inline constexpr int bgaSharpeningMax = static_cast<int>(bgaSharpeningLabels.size()) - 1;

constexpr int normalizeBgaVideoScalePercent(int percent) {
    for (const auto& option : bgaVideoScaleOptions)
        if (option.first == percent) return percent;
    return 100;
}

constexpr VideoFrameSize scaleBgaVideoSize(int width, int height, int percent, bool even) {
    percent = normalizeBgaVideoScalePercent(percent);
    if (percent == 100 || width <= 0 || height <= 0) return {width, height};
    const int alignment = even ? 2 : 1;
    const auto scale = [percent, alignment](int size) {
        return std::max<int64_t>(alignment, (int64_t(size) * percent / (100 * alignment)) * alignment);
    };
    const auto scaledWidth = scale(width), scaledHeight = scale(height);
    // Keep within the D3D11 texture dimension and the existing BGRA frame budget.
    if (scaledWidth > 16384 || scaledHeight > 16384 ||
        scaledWidth * scaledHeight * 4 > 256ll * 1024 * 1024)
        return {width, height};
    return {int(scaledWidth), int(scaledHeight)};
}

} // namespace bms
