#pragma once

struct LaneLayout {
    static constexpr int defaultKeyWidth = 68;
    static constexpr int defaultScratchWidth = 104;
    int fieldX{}, keyWidth = defaultKeyWidth, scratchWidth = defaultScratchWidth;
    int width(int lane) const { return lane == 0 ? scratchWidth : keyWidth; }
    int left(int lane) const { return fieldX + (lane == 0 ? 0 : scratchWidth + (lane - 1) * keyWidth); }
    int right(int lane) const { return left(lane) + width(lane); }
    int totalWidth() const { return scratchWidth + keyWidth * 7; }
};
