#pragma once
#include <algorithm>
#include <cstdint>

namespace bms {

struct VideoFrameSize {
    int width, height;
    bool operator==(const VideoFrameSize&) const = default;
};

constexpr int bgaVideoHeightLimit(int height) {
    return height == 720 || height == 480 || height == 360 ? height : 0;
}

constexpr VideoFrameSize limitBgaVideoSize(int width, int height, int limit, bool even) {
    limit = bgaVideoHeightLimit(limit);
    if (!limit || width <= 0 || height <= 0) return {width, height};
    const int maxWidth = limit == 480 ? 854 : limit * 16 / 9;
    if (width <= maxWidth && height <= limit) return {width, height};
    const int alignment = even ? 2 : 1;
    const auto align = [alignment](int size) { return std::max(alignment, size / alignment * alignment); };
    if (int64_t(width) * limit > int64_t(height) * maxWidth)
        return {maxWidth, align(int(int64_t(height) * maxWidth / width))};
    return {align(int(int64_t(width) * limit / height)), limit};
}

} // namespace bms
