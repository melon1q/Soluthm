#pragma once

struct LaneLayout {
    static constexpr int defaultKeyWidth = 68;
    static constexpr int defaultScratchWidth = 104;
    int fieldX{}, keyWidth = defaultKeyWidth, scratchWidth = defaultScratchWidth;
    // Keep white-key lanes at the base width and black-key lanes narrower.
    int width(int lane) const { return lane == 0 ? scratchWidth : keyWidth + (lane % 2 == 1 ? 0 : -8); }
    int left(int lane) const {
        int x = fieldX + scratchWidth;
        for (int prior = 1; prior < lane; ++prior) x += width(prior);
        return lane == 0 ? fieldX : x;
    }
    int right(int lane) const { return left(lane) + width(lane); }
    int totalWidth() const {
        int total = scratchWidth;
        for (int lane = 1; lane <= 7; ++lane) total += width(lane);
        return total;
    }
};
