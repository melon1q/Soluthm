#pragma once

namespace bms {

// Persisted choices for the gameplay BGA area.
enum class BgaOutputMode { ChartBga = 0, UniversalBga = 1, KeyViewer = 2, Webcam = 3 };

constexpr BgaOutputMode normalizeBgaOutputMode(int value) noexcept {
    switch (value) {
    case 1: return BgaOutputMode::UniversalBga;
    case 2: return BgaOutputMode::KeyViewer;
    case 3: return BgaOutputMode::Webcam;
    default: return BgaOutputMode::ChartBga;
    }
}

enum class BgaAreaContent { ChartBga, UniversalBga, KeyViewer, PracticePanel, Webcam };

struct PlayBgaOutput {
    BgaAreaContent content;

    constexpr bool usesChartBga() const noexcept { return content == BgaAreaContent::ChartBga; }
    constexpr bool isPracticePanel() const noexcept { return content == BgaAreaContent::PracticePanel; }
    constexpr bool isKeyViewer() const noexcept { return content == BgaAreaContent::KeyViewer; }
    constexpr bool isUniversalBga() const noexcept { return content == BgaAreaContent::UniversalBga; }
    constexpr bool isWebcam() const noexcept { return content == BgaAreaContent::Webcam; }
    constexpr bool hasContent(bool chartHasBga) const noexcept { return !usesChartBga() || chartHasBga; }
    constexpr bool visible(int brightness) const noexcept { return isPracticePanel() || isKeyViewer() || isWebcam() || brightness > 0; }
};

constexpr PlayBgaOutput resolvePlayBgaOutput(BgaOutputMode requested, bool practice, bool universalConfigured = false) noexcept {
    if (practice) return {BgaAreaContent::PracticePanel};
    switch (requested) {
    case BgaOutputMode::UniversalBga:
        return {universalConfigured ? BgaAreaContent::UniversalBga : BgaAreaContent::ChartBga};
    case BgaOutputMode::KeyViewer:
        return {BgaAreaContent::KeyViewer};
    case BgaOutputMode::Webcam:
        return {BgaAreaContent::Webcam};
    case BgaOutputMode::ChartBga:
    default:
        return {BgaAreaContent::ChartBga};
    }
}

struct WebcamPlayState {
    bool playing{}, paused{}, loading{}, practice{}, autoplay{}, replay{}, ending{}, foreground{}, hasBgaArea{true};
};

constexpr bool webcamCaptureAllowed(BgaOutputMode mode, const WebcamPlayState& state) noexcept {
    return mode == BgaOutputMode::Webcam && state.playing && !state.paused && !state.loading &&
        !state.practice && !state.autoplay && !state.replay && !state.ending && state.foreground && state.hasBgaArea;
}

} // namespace bms
