#pragma once

struct LaneLayout {
    static constexpr int defaultKeyWidth = 68;
    static constexpr int defaultScratchWidth = 104;
    int fieldX{}, keyWidth = defaultKeyWidth, scratchWidth = defaultScratchWidth;
    // IIDX-style odd buttons (1/3/5/7) are wider while preserving the original
    // seven-key total width: 4*74 + 3*60 == 7*68.
    int width(int lane) const { return lane == 0 ? scratchWidth : keyWidth + (lane % 2 == 1 ? 6 : -8); }
    int left(int lane) const {
        int x = fieldX + scratchWidth;
        for (int prior = 1; prior < lane; ++prior) x += width(prior);
        return lane == 0 ? fieldX : x;
    }
    int right(int lane) const { return left(lane) + width(lane); }
    int totalWidth() const { return scratchWidth + keyWidth * 7; }
};
