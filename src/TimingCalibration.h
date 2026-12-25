#pragma once
#include "TimingOffsets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cwchar>
#include <optional>
#include <string>
#include <utility>

namespace bms {
// Estimates the player's FAST/SLOW bias from raw hit offsets.
// Samples are "raw": (heardTime - noteTime) in real milliseconds BEFORE the judge offset is applied,
// so changing the judge offset never feeds back into the history. Positive = late (SLOW).
class BiasEstimator {
public:
    static constexpr size_t capacity = 100;
    static constexpr size_t minimumSamples = 30;
    void clear() noexcept { count_ = 0; head_ = 0; }
    void add(double ms) noexcept {
        ring_[head_] = ms; head_ = (head_ + 1) % capacity; if (count_ < capacity) ++count_;
    }
    size_t size() const noexcept { return count_; }
    bool ready() const noexcept { return count_ >= minimumSamples; }
    // Trimmed mean (20% each side) after MAD outlier rejection. Empty until ready().
    std::optional<double> estimate() const noexcept {
        if (!ready()) return std::nullopt;
        std::array<double, capacity> v{}; copyChronological(v);
        const double median = medianOf(v.data(), count_);
        std::array<double, capacity> dev{};
        for (size_t i = 0; i < count_; ++i) dev[i] = std::abs(v[i] - median);
        const double mad = medianOf(dev.data(), count_);
        const double limit = std::max(3.0 * 1.4826 * mad, 15.0);
        std::array<double, capacity> kept{}; size_t n = 0;
        for (size_t i = 0; i < count_; ++i) if (std::abs(v[i] - median) <= limit) kept[n++] = v[i];
        if (n == 0) return median;
        std::sort(kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(n));
        const size_t trim = n / 5;
        double sum = 0; size_t used = 0;
        for (size_t i = trim; i + trim < n; ++i) { sum += kept[i]; ++used; }
        return used ? sum / static_cast<double>(used) : kept[n / 2];
    }
    // Medians of the older and newer halves of the history (for persistence checks).
    std::optional<std::pair<double, double>> halves() const noexcept {
        if (!ready()) return std::nullopt;
        std::array<double, capacity> v{}; copyChronological(v);
        const size_t mid = count_ / 2;
        return std::pair{medianOf(v.data(), mid), medianOf(v.data() + mid, count_ - mid)};
    }
private:
    static double medianOf(double* data, size_t n) noexcept {
        if (n == 0) return 0;
        std::sort(data, data + static_cast<std::ptrdiff_t>(n));
        return n % 2 ? data[n / 2] : (data[n / 2 - 1] + data[n / 2]) * 0.5;
    }
    void copyChronological(std::array<double, capacity>& out) const noexcept {
        const size_t start = count_ < capacity ? 0 : head_;
        for (size_t i = 0; i < count_; ++i) out[i] = ring_[(start + i) % capacity];
    }
    std::array<double, capacity> ring_{};
    size_t count_{}, head_{};
};

// Moves the judge offset toward the estimated bias in small, damped steps.
class AutoJudgeAdjuster {
public:
    enum Mode { Off = 0, Suggest = 1, Realtime = 2 };
    static constexpr double deadbandMs = 3.0;
    static constexpr int maxStepMs = 2;
    static constexpr int updateInterval = 20;
    void reset() noexcept { estimator_.clear(); sinceUpdate_ = 0; }
    void feed(double rawMs) noexcept { estimator_.add(rawMs); ++sinceUpdate_; }
    size_t samples() const noexcept { return estimator_.size(); }
    // Next judge offset for the realtime mode; returns the current value when nothing should change.
    int step(int currentMs) noexcept {
        if (sinceUpdate_ < updateInterval) return currentMs;
        sinceUpdate_ = 0;
        const auto target = suggestion(currentMs);
        if (!target) return currentMs;
        const int diff = *target - currentMs;
        const int delta = std::clamp(static_cast<int>(std::lround(diff * 0.5)), -maxStepMs, maxStepMs);
        return clampOffsetMs(currentMs + delta, TimingOffsets::judgeLimitMs);
    }
    // Full-correction target (rounded ms) when the bias is persistent and larger than the deadband.
    std::optional<int> suggestion(int currentMs) const noexcept {
        const auto delta = correction(currentMs);
        if (!delta) return std::nullopt;
        const int target = clampOffsetMs(currentMs + *delta, TimingOffsets::judgeLimitMs);
        return target == currentMs ? std::nullopt : std::optional{target};
    }

    // Each field is an independent alternative. Apply only the field the player selects.
    TimingOffsets resultTargets(const TimingOffsets& current) const noexcept {
        const int delta = correction(current.judgeMs).value_or(0);
        // A and J delay judgement. D advances the notes, so a player following them presses earlier.
        return {
            clampOffsetMs(current.audioMs + delta),
            clampOffsetMs(current.displayMs + delta),
            clampOffsetMs(current.judgeMs + delta, TimingOffsets::judgeLimitMs)
        };
    }
private:
    std::optional<int> correction(int judgeMs) const noexcept {
        const auto t = estimator_.estimate(); const auto h = estimator_.halves();
        if (!t || !h) return std::nullopt;
        const double diff = *t - judgeMs;
        if (std::abs(diff) < deadbandMs) return std::nullopt;
        const double older = h->first - judgeMs, newer = h->second - judgeMs;
        if (std::abs(older) < deadbandMs || std::abs(newer) < deadbandMs || (older > 0) != (diff > 0) || (newer > 0) != (diff > 0))
            return std::nullopt;
        return static_cast<int>(std::lround(*t)) - judgeMs;
    }
    BiasEstimator estimator_;
    int sinceUpdate_{};
};

// Per-lane judge offsets in ms, added to TimingOffsets::judgeMs. Only the calibration writes them.
inline constexpr size_t judgeLaneCount = 26; // bms::maxLanes
inline constexpr size_t judgeModeCount = 11; // one set per bms::ChartMode: the same lane is another key elsewhere
using LaneOffsets = std::array<int, judgeLaneCount>;
using LaneOffsetTable = std::array<LaneOffsets, judgeModeCount>;

// One adjuster per lane. The adjusters see a lane's whole judge offset (common + lane), so changing the
// common offset only changes what is left for the lane.
class LaneJudgeAdjuster {
public:
    void reset() noexcept { for (auto& lane : lanes_) lane.reset(); }
    void feed(size_t lane, double rawMs) noexcept { if (lane < lanes_.size()) lanes_[lane].feed(rawMs); }
    // The lane's next offset for the realtime mode; laneMs when nothing should change.
    int step(size_t lane, int laneMs, int judgeMs) noexcept {
        return lane < lanes_.size() ? clampOffsetMs(lanes_[lane].step(judgeMs + laneMs) - judgeMs) : laneMs;
    }
    // The full correction of every lane with a persistent bias; the other lanes keep their offset.
    LaneOffsets targets(const LaneOffsets& current, int judgeMs) const noexcept {
        auto out = current;
        for (size_t lane = 0; lane < lanes_.size(); ++lane)
            if (const auto total = lanes_[lane].suggestion(judgeMs + current[lane])) out[lane] = clampOffsetMs(*total - judgeMs);
        return out;
    }
private:
    std::array<AutoJudgeAdjuster, judgeLaneCount> lanes_{};
};

// "2:0,3,-2;5:1": the chart mode and its lanes from 0, without trailing zeros or modes that hold none.
inline std::wstring laneOffsetsText(const LaneOffsetTable& table) {
    std::wstring out;
    for (size_t mode = 0; mode < table.size(); ++mode) {
        size_t count = table[mode].size();
        while (count && !table[mode][count - 1]) --count;
        if (!count) continue;
        if (!out.empty()) out += L';';
        out += std::to_wstring(mode) + L':';
        for (size_t lane = 0; lane < count; ++lane) out += (lane ? L"," : L"") + std::to_wstring(table[mode][lane]);
    }
    return out;
}
// Stops at the first damaged part and keeps what was read before it.
inline LaneOffsetTable parseLaneOffsets(const std::wstring& text) {
    LaneOffsetTable table{};
    const wchar_t* at = text.c_str();
    for (wchar_t* end{}; *at; ++at) {
        const long mode = std::wcstol(at, &end, 10);
        if (end == at || *end != L':' || mode < 0 || mode >= static_cast<long>(judgeModeCount)) break;
        at = end;
        for (size_t lane = 0; lane < judgeLaneCount && (lane == 0 || *at == L','); ++lane) {
            const long value = std::wcstol(at + 1, &end, 10);
            if (end == at + 1) return table;
            table[static_cast<size_t>(mode)][lane] = static_cast<int>(
                std::clamp(value, -static_cast<long>(TimingOffsets::limitMs), static_cast<long>(TimingOffsets::limitMs)));
            at = end;
        }
        if (*at != L';') break;
    }
    return table;
}
} // namespace bms
