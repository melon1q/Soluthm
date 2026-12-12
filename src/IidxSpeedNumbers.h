#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace bms {

struct IidxSpeedNumbers {
    std::optional<int> green;
    int white{};
    int lift{};
};

// SUDDEN+ and LIFT each use the full lane as their reference. Green counts
// tenths of a 60 Hz frame at the current scroll rate, independent of refresh rate.
inline IidxSpeedNumbers iidxSpeedNumbers(double fullLane, double liftedLane,
    double suddenPixels, double hiddenPixels, double pixelsPerSecond) {
    const auto permille = [fullLane](double pixels) {
        return fullLane > 0
            ? static_cast<int>(std::lround(std::clamp(pixels / fullLane, 0.0, 1.0) * 1000))
            : 0;
    };
    IidxSpeedNumbers result{std::nullopt, permille(suddenPixels), permille(fullLane - liftedLane)};
    const double visible = std::max(0.0, liftedLane - suddenPixels - hiddenPixels);
    if (visible == 0) result.green = 0;
    else if (pixelsPerSecond > 0)
        result.green = static_cast<int>(std::lround(std::min(visible / pixelsPerSecond * 600,
            static_cast<double>(std::numeric_limits<int>::max()))));
    return result;
}

} // namespace bms
