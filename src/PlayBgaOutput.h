#pragma once

namespace bms {

// Persisted choices for the gameplay BGA area.
enum class BgaOutputMode { ChartBga = 0, UniversalBga = 1, KeyViewer = 2 };

constexpr BgaOutputMode normalizeBgaOutputMode(int value) noexcept {
    switch (value) {
    case 1: return BgaOutputMode::UniversalBga;
    case 2: return BgaOutputMode::KeyViewer;
    default: return BgaOutputMode::ChartBga;
    }
}

enum class BgaAreaContent { ChartBga, UniversalBga, KeyViewer, PracticePanel };

struct PlayBgaOutput {
    BgaAreaContent content;

    constexpr bool usesChartBga() const noexcept { return content == BgaAreaContent::ChartBga; }
    constexpr bool isPracticePanel() const noexcept { return content == BgaAreaContent::PracticePanel; }
    constexpr bool hasContent(bool chartHasBga) const noexcept { return !usesChartBga() || chartHasBga; }
    constexpr bool visible(int brightness) const noexcept { return isPracticePanel() || brightness > 0; }
};

constexpr PlayBgaOutput resolvePlayBgaOutput(BgaOutputMode requested, bool practice) noexcept {
    if (practice) return {BgaAreaContent::PracticePanel};
    switch (requested) {
    case BgaOutputMode::UniversalBga:
    case BgaOutputMode::KeyViewer:
        // These content renderers are reserved for future implementations.
        // Fall back to the chart until the selected renderer is available.
    case BgaOutputMode::ChartBga:
    default:
        return {BgaAreaContent::ChartBga};
    }
}

} // namespace bms
