#pragma once

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>
#include "Mpeg1Video.h"
#include "VideoNv12.h"
#include "BgaVideoResolution.h"

using Microsoft::WRL::ComPtr;

class VideoBga {
    static constexpr DWORD videoStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    static constexpr DWORD mediaSource = static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE);
public:
    using Plane = std::vector<uint8_t>;
    static constexpr size_t slotBytes = 8u * 1024 * 1024;
    static constexpr size_t slotCount = 3;
    static constexpr size_t cacheBytes = slotCount * slotBytes;
    static constexpr bool fitsSlot(uint64_t pixelCount, size_t planeBytes) {
        return planeBytes <= slotBytes && pixelCount <= (slotBytes - planeBytes) / sizeof(uint32_t);
    }
private:
    struct Frame {
        LONGLONG time{};
        mutable std::vector<uint32_t> pixels;
        mutable bool converted{};
        std::shared_ptr<Plane> plane;
    };
    // Two decoder frames plus up to three published frames. Never overwrite
    // a plane retained by the presenter or by an external frame snapshot.
    std::array<std::shared_ptr<Plane>, 5> planes_;
    std::shared_ptr<Plane> acquirePlane() {
        const size_t bytes = nv12::bytes(nv12Size_.width, nv12Size_.height);
        if (bytes > slotBytes) return std::make_shared<Plane>();
        size_t remaining = cacheBytes;
        std::shared_ptr<Plane>* vacant = nullptr;
        for (auto& slot : planes_) {
            if (!slot) { vacant = &slot; continue; }
            if (slot.use_count() == 1) {
                std::atomic_thread_fence(std::memory_order_acquire);
                return slot;
            }
            remaining -= slot->capacity();
        }
        auto plane = std::make_shared<Plane>(bytes);
        if (vacant && plane->capacity() <= std::min(slotBytes,remaining)) *vacant = plane;
        return plane;
    }
    ComPtr<IMFSourceReader> reader_;
    Mpeg1Video mpeg1_;
    Frame current_, pending_;
    bool hasPending_{};
    UINT32 width_{}, height_{};
    bms::VideoFrameSize nv12Size_{};
    int stride_{};
    LONGLONG duration_{};
    double frameRate_=30;
    LONGLONG timestampOrigin_{};
    bool hasTimestampOrigin_{};
    bool nv12_{};                 // decoder outputs NV12; pixels are converted from it
    nv12::Matrix matrix_{nv12::Matrix::Bt709};
    bool fullRange_{};
    UINT32 planeHeight_{};        // NV12 luma rows in the buffer (1088 for a 1080p H.264 frame)

    bool readFrame(Frame& frame, bool& endOfStream) {
        endOfStream = false;
        if(mpeg1_.ready()) {
            double time{};
            if(!mpeg1_.read(frame.pixels,time)){endOfStream=true;return false;}
            frame.time=static_cast<LONGLONG>(std::llround(time*10'000'000.0));
            hasTimestampOrigin_=true;timestampOrigin_=0;return true;
        }
        for (int attempt = 0; attempt < 8; ++attempt) {
            DWORD flags{};
            LONGLONG timestamp{};
            ComPtr<IMFSample> sample;
            const HRESULT hr = reader_->ReadSample(videoStream, 0, nullptr, &flags, &timestamp, &sample);
            if (FAILED(hr)) return false;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) { endOfStream = true; return false; }
            if (!sample) continue;
            ComPtr<IMFMediaBuffer> buffer;
            if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;
            if (nv12_) {
                frame.plane.reset();
                frame.plane = acquirePlane();
                frame.plane->resize(nv12::bytes(nv12Size_.width, nv12Size_.height));
            }
            BYTE* bytes{}; DWORD maximum{}, length{};
            if (FAILED(buffer->Lock(&bytes, &maximum, &length))) return false;
            if (nv12_) {
                // Luma pitch is the default stride; decoders may pad the plane height
                // (1080 -> 1088), so derive the chroma offset from the buffer length.
                const size_t pitch = static_cast<size_t>(std::abs(stride_));
                // The buffer may hold more luma rows than MF_MT_FRAME_SIZE says (1080 reported,
                // 1088 coded): the chroma plane starts after the *coded* rows, so derive them
                // from the contiguous length (pitch * rows * 3/2) when that is plausible.
                const int reported = int(std::max(planeHeight_, height_));
                const int derived = pitch ? int(length / pitch * 2 / 3) : 0;
                const int alignedHeight = derived >= reported && derived <= reported + 64 ? derived : reported;
                const bool packed = nv12::pack(bytes, length, pitch, int(width_), int(height_), alignedHeight, *frame.plane,
                    nv12Size_.width, nv12Size_.height);
                buffer->Unlock();
                if (!packed) return false;
                frame.converted = false; // Keep the old allocation until CPU pixels are requested.
                if (!hasTimestampOrigin_) { timestampOrigin_ = std::max<LONGLONG>(0, timestamp); hasTimestampOrigin_ = true; }
                frame.time = timestamp - timestampOrigin_;
                return true;
            }
            const size_t rowBytes = static_cast<size_t>(width_) * 4;
            const size_t pitch = static_cast<size_t>(std::abs(stride_));
            if (pitch < rowBytes || length < pitch * height_) { buffer->Unlock(); return false; }
            frame.pixels.resize(static_cast<size_t>(width_) * height_);
            for (UINT32 y = 0; y < height_; ++y) {
                const UINT32 sourceY = stride_ < 0 ? height_ - 1 - y : y;
                const auto* row = reinterpret_cast<const uint32_t*>(bytes + static_cast<size_t>(sourceY) * pitch);
                auto* output = frame.pixels.data() + static_cast<size_t>(y) * width_;
                for (UINT32 x = 0; x < width_; ++x) output[x] = row[x] | 0xff000000u;
            }
            buffer->Unlock();
            // MPEG/MP4 files can begin with a positive container timestamp.
            // That is not a delay authored into the BMS video event.
            if (!hasTimestampOrigin_) {
                timestampOrigin_ = std::max<LONGLONG>(0, timestamp);
                hasTimestampOrigin_ = true;
            }
            frame.time = timestamp - timestampOrigin_;
            return true;
        }
        return false;
    }

    bool seekStart(LONGLONG time = 0) {
        if(mpeg1_.ready())return mpeg1_.rewind();
        PROPVARIANT position{};
        PropVariantInit(&position);
        position.vt = VT_I8;
        position.hVal.QuadPart = time;
        const HRESULT hr = reader_->SetCurrentPosition(GUID_NULL, position);
        PropVariantClear(&position);
        return SUCCEEDED(hr);
    }

public:
    // The decoder and the async output pool share the same NV12 allocations.
    // Drop only cache references. Current, pending and published frames remain valid.
    void trimPlaneCache(size_t remaining = cacheBytes,
                        const std::array<const Plane*, slotCount>& charged = {}) {
        for (auto& plane : planes_) {
            if (!plane || std::find(charged.begin(),charged.end(),plane.get()) != charged.end()) continue;
            if (plane->capacity() > remaining) plane.reset();
            else remaining -= plane->capacity();
        }
    }
    void reset() {
        reader_.Reset();mpeg1_.reset(); planes_ = {}; current_ = {}; pending_ = {}; hasPending_ = false;
        width_ = height_ = 0; nv12Size_ = {}; stride_ = 0; duration_ = 0; nv12_ = false; fullRange_ = false; matrix_ = nv12::Matrix::Bt709; planeHeight_ = 0;
        timestampOrigin_ = 0; hasTimestampOrigin_ = false;frameRate_=30;
    }

    // Set once at startup (SOLUTHM_VIDEO_NV12); read by decode workers.
    inline static bool nv12Output = false;
    bool open(const std::filesystem::path& path, int scalePercent = 100) {
        reset();
        const auto native=[&](bool wantNv12) -> bool {
            ComPtr<IMFAttributes> attributes;
            if (FAILED(MFCreateAttributes(&attributes, 2)) || FAILED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)) ||
                FAILED(MFCreateSourceReaderFromURL(path.c_str(), attributes.Get(), &reader_))) { reset(); return false; }
            if (FAILED(reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE)) ||
                FAILED(reader_->SetStreamSelection(videoStream, TRUE))) { reset(); return false; }
            ComPtr<IMFMediaType> output;
            if (FAILED(MFCreateMediaType(&output)) || FAILED(output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) ||
                FAILED(output->SetGUID(MF_MT_SUBTYPE, wantNv12 ? MFVideoFormat_NV12 : MFVideoFormat_RGB32)) ||
                FAILED(reader_->SetCurrentMediaType(videoStream, nullptr, output.Get()))) { reset(); return false; }
            ComPtr<IMFMediaType> actual;
            if (FAILED(reader_->GetCurrentMediaType(videoStream, &actual)) ||
                FAILED(MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &width_, &height_)) || width_ == 0 || height_ == 0 ||
                static_cast<uint64_t>(width_) * height_ * 4 > 256ull * 1024 * 1024) { reset(); return false; }
            if (wantNv12) {
                // Decoders may report the coded size (1920x1088) with a smaller visible aperture.
                planeHeight_ = height_;
                MFVideoArea aperture{};
                if (SUCCEEDED(actual->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&aperture), sizeof(aperture), nullptr)) &&
                    aperture.OffsetX.value == 0 && aperture.OffsetY.value == 0 && aperture.Area.cx > 0 && aperture.Area.cy > 0 &&
                    UINT32(aperture.Area.cx) <= width_ && UINT32(aperture.Area.cy) <= height_) {
                    width_ = UINT32(aperture.Area.cx) & ~1u; height_ = UINT32(aperture.Area.cy) & ~1u;
                }
                if ((width_ & 1) || (height_ & 1) || width_ == 0 || height_ == 0) { reset(); return false; }
                nv12Size_ = bms::scaleBgaVideoSize(int(width_), int(height_), std::min(scalePercent, 100), true);
                nv12_ = true;
                const UINT32 matrix = MFGetAttributeUINT32(actual.Get(), MF_MT_YUV_MATRIX, MFVideoTransferMatrix_Unknown);
                matrix_ = matrix == MFVideoTransferMatrix_BT601 || (matrix != MFVideoTransferMatrix_BT709 && height_ < 720) ? nv12::Matrix::Bt601 : nv12::Matrix::Bt709;
                fullRange_ = MFGetAttributeUINT32(actual.Get(), MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235) == MFNominalRange_0_255;
            }
            UINT32 numerator{},denominator{};
            if(SUCCEEDED(MFGetAttributeRatio(actual.Get(),MF_MT_FRAME_RATE,&numerator,&denominator)) && numerator&&denominator)frameRate_=static_cast<double>(numerator)/denominator;
            UINT32 stride{};
            if (SUCCEEDED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) stride_ = static_cast<int32_t>(stride);
            else stride_ = static_cast<int>(nv12_ ? width_ : width_ * 4);
            PROPVARIANT duration{};
            PropVariantInit(&duration);
            if (SUCCEEDED(reader_->GetPresentationAttribute(mediaSource, MF_PD_DURATION, &duration)) && duration.vt == VT_UI8)
                duration_ = static_cast<LONGLONG>(duration.uhVal.QuadPart);
            PropVariantClear(&duration);
            return true;
        };
        if(nv12Output&&native(true))return true;
        reset();
        if(native(false))return true;
        reset();
        if(!mpeg1_.open(path))return false;
        width_=mpeg1_.width();height_=mpeg1_.height();stride_=int(width_*4);frameRate_=mpeg1_.frameRate();
        return true;
    }

    bool update(double seconds, bool loop = true) {
        if (!reader_&&!mpeg1_.ready()) return false;
        bool changed = false;
        const bool firstUpdate = !hasTimestampOrigin_;
        // Establish the original stream timestamp before a preview/seek jumps
        // ahead, otherwise that seek's first sample would become time zero.
        if (firstUpdate) {
            bool eos{};
            if (!readFrame(current_, eos)) { current_ = {}; return false; }
            changed = true;
        }
        const LONGLONG target = duration_ > 0
            ? static_cast<LONGLONG>((loop ? std::fmod(std::max(0.0, seconds),duration_/10'000'000.0) : std::clamp(seconds,0.0,std::max(0.0,duration_/10'000'000.0-0.000001))) * 10'000'000.0)
            : static_cast<LONGLONG>(std::max(0.0, seconds) * 10'000'000.0);
        if ((ready() && target < current_.time) ||
            (firstUpdate && target > 10'000'000)) {
            if (!seekStart(target)) return false;
            current_ = {};
            pending_ = {}; hasPending_ = false;
        }
        for (;;) {
            if (hasPending_) {
                if (pending_.time > target) break;
                std::swap(current_, pending_); hasPending_ = false; changed = true;
            }
            bool eos{};
            if (readFrame(pending_, eos)) { hasPending_ = true; continue; }
            if (eos && loop && duration_ <= 0 && ready()) {
                duration_ = current_.time + static_cast<LONGLONG>(std::llround(10'000'000.0/frameRate_));
                if(target>=duration_&&seekStart()) {
                    current_={};pending_={};hasPending_=false;
                    return update(seconds,loop);
                }
            }
            break; // The next clock update handles looping through the normal modulo/rewind path.
        }
        return changed;
    }

    const std::vector<uint32_t>& pixels() const {
        if (current_.plane && !current_.converted) {
            current_.pixels.resize(size_t(nv12Size_.width) * nv12Size_.height);
            nv12::toBgra(current_.plane->data(), nv12Size_.width, nv12Size_.height, matrix_, fullRange_, current_.pixels.data());
            current_.converted = true;
        }
        return current_.pixels;
    }
    std::shared_ptr<const Plane> sharedNv12() const { return current_.plane; }
    const std::vector<uint8_t>& nv12Pixels() const { static const Plane empty; return current_.plane ? *current_.plane : empty; }
    nv12::Matrix nv12Matrix() const { return matrix_; }
    bool nv12FullRange() const { return fullRange_; }
    double frameRate() const{return frameRate_;}
    double positionSeconds() const{return current_.time/10'000'000.0;}
    bms::VideoFrameSize nv12Size() const { return nv12Size_; }
    int width() const { return static_cast<int>(width_); }
    int height() const { return static_cast<int>(height_); }
    bool ready() const { return current_.plane || !current_.pixels.empty(); }
};
