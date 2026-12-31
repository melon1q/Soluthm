#pragma once
#include "AsyncBgaRaster.h"
#include "AsyncVideoBga.h"
#include "BgaVideoLayers.h"

class UniversalBgaOutput {
    bms::Chart imageChart_;
    AsyncBgaRaster image_;
    AsyncVideoBga video_;
    bool videoActive_{};
    bool imageActive_{};
    uint64_t generation_{};
public:
    static bool supports(const std::filesystem::path& file) {
        const auto ext = bms::toLower(file.extension().wstring());
        return BgaVideoLayers::isVideo(file) || ext == L".png" || ext == L".jpg" || ext == L".jpeg" ||
            ext == L".bmp" || ext == L".gif" || ext == L".tif" || ext == L".tiff";
    }
    void reset() {
        video_.reset(); image_.reset(); imageChart_ = {};
        videoActive_ = imageActive_ = false; generation_ = 0;
    }
    void begin(const std::filesystem::path& file, int width, int height, double time,
        int scale, int sharpening, int fps) {
        reset();
        if (file.empty()) return;
        if (BgaVideoLayers::isVideo(file)) {
            videoActive_ = video_.open(file, width, height, true, 0, time, scale, sharpening, fps);
        } else {
            imageChart_.bitmaps[L"01"] = file;
            imageChart_.bga.push_back({0, bms::BgaLayer::Base, L"01"});
            image_.begin(imageChart_, width, height, 0, 1);
            imageActive_ = true;
        }
    }
    bool update(double time, int width, int height) {
        if (videoActive_) {
            video_.request(time, width, height);
            const auto frame = video_.frame();
            if (!frame || frame->width != width || frame->height != height || frame->generation == generation_) return false;
            generation_ = frame->generation;
            return true;
        }
        if (!imageActive_) return false;
        image_.canvas(width, height, 1);
        return image_.update(0);
    }
    bool initialPrepared() { return !imageActive_ || image_.initialPrepared(); }
    std::shared_ptr<const AsyncVideoBga::Frame> videoFrame(int width, int height) const {
        if (!videoActive_) return {};
        auto frame = video_.frame();
        return frame && frame->width == width && frame->height == height ? frame : nullptr;
    }
    bool drawImage(uint32_t* pixels) {
        // The asynchronous raster may fall back to synchronous decoding with very large canvases.
        if (!imageActive_ || image_.requiresSynchronousDecode()) return false;
        return image_.draw(imageChart_, L"01", pixels);
    }
};
