#pragma once
#include "PerformanceTrace.h"
#include "HudFrameProbe.h"
#include "LowLatency.h"
#include "ReflexBackend.h"
#include "DirtyRect.h"
#include "BgaSourceImage.h"
#include "VideoNv12.h"
#include "Lr2FrameScale.h"
#include "Lr2HybridUpscale.h"
#include "GpuFrameTimer.h"
#include "skin/SpriteBatch.h"
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <d2d1.h>
#include <d2d1_1.h>
#include <memory>
#include <optional>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <array>
#include <chrono>

// Hardware composition: CPU backdrop, GPU note rectangles, premultiplied HUD.
class CompositionPresenter {
    friend struct GpuTestAccess;
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11Texture2D> frame_;
    Ptr<IDXGISwapChain1> swap_;
    Ptr<IDXGIAdapter3> memoryAdapter_;
    Ptr<IDCompositionDevice> composition_;
    Ptr<IDCompositionTarget> target_;
    Ptr<IDCompositionVisual> visual_;
    Ptr<ID2D1Factory> drawingFactory_;
    Ptr<ID2D1RenderTarget> drawingTarget_;
    Ptr<ID2D1SolidColorBrush> brush_;
    Ptr<ID2D1Bitmap> overlay_;
    Ptr<ID2D1Bitmap> deck_;
    GpuFrameTimer gpuTimer_;
    bool profiled_{};
    double pendingGpuMilliseconds_{};
    int gpuUsagePercent_{};
    bool gpuTimingReady_{};
    bool gpuTimingEnabled_{};
    std::chrono::steady_clock::time_point gpuUsageWindow_{};
    int deckWidth_{}, deckHeight_{};
    bool frameFailed_{}, presentationDeferred_{}, pendingFrame_{}, copiedForPresent_{};
    struct Rectangle { D2D1_RECT_F bounds; COLORREF color{}; Ptr<ID2D1Bitmap> sprite; float opacity = 1; bool clipped{};D2D1_RECT_F clip{};bool mask{}; std::optional<D2D1_RECT_F> source; bool linearSource{}; };
    std::vector<Rectangle> rectangles_;
    soluthm::skin::SpriteBatch noteBatch_;
    struct CachedSprite { uint64_t id{}, used{}; Ptr<ID2D1Bitmap> bitmap; };
    std::vector<CachedSprite> sprites_;
    uint64_t spriteClock_{};
    HANDLE presentationReady_{};
    bool hybridReadyPermit_{};
    bool vsync_{};
    bool shown_{};
    bool antialias_ = true;
    bool directComposition_ = true;
    bool overlayOnly_{};
    bool modernDrawing_{};
    bool spriteBatching_{};
    bool blackBackdrop_{};
    bool directBackbuffer_{}; // requested; used only where the drawing target can be retargeted
    bool lastFrameDirect_{};  // the newest frame is in the swap chain only, not in frame_
    Ptr<ID2D1Bitmap1> backBufferTarget_; // set when this swap chain takes direct frames
    uint64_t directFrames_{};
    HWND outputWindow_{};
    using FrameOverlay = void (*)(ID2D1RenderTarget*,int,int);
    FrameOverlay frameOverlay_{}, frameForeground_{},frameIntro_{},outputPlayOverlay_{};
    std::optional<std::size_t> foregroundBoundary_;
    std::optional<std::size_t> outputOverlayBoundary_;
    bool playLayersAtOutput_{};
    std::optional<soluthm::skin::lr2::FrameScale> frameScale_;
    Ptr<ID2D1Bitmap1> nativeFrame_, nativeBackdrop_;
    Ptr<ID3D11Texture2D> nativeHybridTexture_;
    Lr2HybridUpscale hybridUpscale_;
    D2D1_SIZE_U failedNativeSize_{};
    bool upscaleDrawFailed_{};
    static LRESULT CALLBACK outputProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCHITTEST) return HTTRANSPARENT;
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{}; BeginPaint(window, &paint); EndPaint(window, &paint); return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    // An LR2 skin's new output stays off screen until its first frame is complete (see reveal).
    bool createOutputWindow(HWND parent, int width, int height) {
        WNDCLASSW type{}; type.lpfnWndProc = outputProc;
        type.hInstance = GetModuleHandleW(nullptr); type.lpszClassName = L"BmsGpuOutputSurface";
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        // Flip-model presentation permanently disables GDI on its HWND. Keep it
        // off the application HWND, which must paint the song browser with GDI.
        outputWindow_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, type.lpszClassName, L"",
            WS_CHILD | (modernDrawing_ ? 0 : WS_VISIBLE) | WS_DISABLED | WS_CLIPSIBLINGS, 0, 0, width, height,
            parent, nullptr, type.hInstance, nullptr);
        if (outputWindow_) SetWindowPos(outputWindow_, HWND_BOTTOM, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return outputWindow_ != nullptr;
    }
    latency::Controller lowLatency_;
    int overlayWidth_{}, overlayHeight_{};
    int width_{}, height_{};
    Ptr<ID2D1Bitmap> hybridBackdrop_, hybridLayer_;
    // GPU-scaled BGA still: small source bitmap drawn into the BGA area with linear filtering.
    Ptr<ID2D1Bitmap> sourceBackdrop_;
    std::shared_ptr<const BgaSourceImage> hybridSource_, uploadedSource_;
    // NV12 video BGA: dynamic NV12 texture -> D3D11 video processor -> BGRA texture -> D2D.
    nv12::View hybridVideo_;
    std::shared_ptr<const std::vector<uint8_t>> uploadedVideoPlane_;
    nv12::Matrix uploadedVideoMatrix_{};
    bool uploadedVideoFullRange_{};
    Ptr<ID3D11VideoDevice> videoDevice_; Ptr<ID3D11VideoContext> videoContext_;
    Ptr<ID3D11VideoProcessorEnumerator> videoEnumerator_; Ptr<ID3D11VideoProcessor> videoProcessor_;
    Ptr<ID3D11Texture2D> videoNv12Upload_, videoNv12_, videoRgb_;
    Ptr<ID3D11VideoProcessorInputView> videoInput_; Ptr<ID3D11VideoProcessorOutputView> videoOutput_;
    Ptr<ID2D1Bitmap> videoBitmap_;
    int videoWidth_{}, videoHeight_{};
    bool videoFailed_{}, videoActive_{};
    uint64_t videoOffered_{}, videoUploads_{};
    const char* videoFailStage_ = "";
    HRESULT videoFailHr_ = S_OK; UINT videoFormatSupport_ = 0;
    void releaseVideo() {
        videoBitmap_.Reset(); videoOutput_.Reset(); videoInput_.Reset(); videoRgb_.Reset(); videoNv12_.Reset(); videoNv12Upload_.Reset();
        videoProcessor_.Reset(); videoEnumerator_.Reset(); videoContext_.Reset(); videoDevice_.Reset();
        videoWidth_ = videoHeight_ = 0; uploadedVideoPlane_.reset(); videoActive_ = false;
    }
    bool prepareVideo(int width, int height) {
        if (videoProcessor_ && width == videoWidth_ && height == videoHeight_) return true;
        releaseVideo();
        if (FAILED(device_.As(&videoDevice_)) || FAILED(context_.As(&videoContext_))) { videoFailStage_ = "video-interfaces"; return false; }
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
        content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        content.InputWidth = content.OutputWidth = UINT(width); content.InputHeight = content.OutputHeight = UINT(height);
        content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        if (FAILED(videoDevice_->CreateVideoProcessorEnumerator(&content, &videoEnumerator_)) ||
            FAILED(videoDevice_->CreateVideoProcessor(videoEnumerator_.Get(), 0, &videoProcessor_))) { videoFailStage_ = "video-processor"; return false; }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = UINT(width); desc.Height = UINT(height); desc.MipLevels = 1; desc.ArraySize = 1; desc.SampleDesc.Count = 1;
        // CPU writes go to a dynamic texture (WRITE_DISCARD renames: no GPU wait); the video
        // processor reads a DEFAULT-usage copy, since drivers reject dynamic input views.
        desc.Format = DXGI_FORMAT_NV12; desc.Usage = D3D11_USAGE_DYNAMIC; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE; desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateTexture2D(&desc, nullptr, &videoNv12Upload_))) { videoFailStage_ = "nv12-upload-texture"; return false; }
        UINT support = 0;
        videoEnumerator_->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &support);
        videoFormatSupport_ = support;
        if (!(support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT)) { videoFailStage_ = "nv12-input-unsupported"; return false; }
        desc.Usage = D3D11_USAGE_DEFAULT; desc.CPUAccessFlags = 0;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; desc.Usage = D3D11_USAGE_DEFAULT; desc.CPUAccessFlags = 0;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device_->CreateTexture2D(&desc, nullptr, &videoRgb_))) { videoFailStage_ = "rgb-texture"; return false; }
        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input{}; input.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output{}; output.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        // Drivers differ in which bind flags they accept for video-processor input textures.
        for (const UINT bind : {UINT(D3D11_BIND_DECODER), UINT(D3D11_BIND_SHADER_RESOURCE),
                 UINT(D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE), UINT(D3D11_BIND_RENDER_TARGET), 0u}) {
            D3D11_TEXTURE2D_DESC nv12Desc{};
            videoNv12Upload_->GetDesc(&nv12Desc);
            nv12Desc.Usage = D3D11_USAGE_DEFAULT; nv12Desc.CPUAccessFlags = 0; nv12Desc.BindFlags = bind;
            videoNv12_.Reset(); videoInput_.Reset();
            if (FAILED(device_->CreateTexture2D(&nv12Desc, nullptr, &videoNv12_))) continue;
            videoFailHr_ = videoDevice_->CreateVideoProcessorInputView(videoNv12_.Get(), videoEnumerator_.Get(), &input, &videoInput_);
            if (SUCCEEDED(videoFailHr_)) break;
        }
        if (!videoInput_) { videoFailStage_ = "processor-input-view"; return false; }
        if (FAILED(videoDevice_->CreateVideoProcessorOutputView(videoRgb_.Get(), videoEnumerator_.Get(), &output, &videoOutput_))) { videoFailStage_ = "processor-output-view"; return false; }
        Ptr<IDXGISurface> surface;
        if (FAILED(videoRgb_.As(&surface))) { videoFailStage_ = "rgb-surface"; return false; }
        const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        if (FAILED(drawingTarget_->CreateSharedBitmap(__uuidof(IDXGISurface), surface.Get(), &props, &videoBitmap_))) { videoFailStage_ = "shared-bitmap"; return false; }
        videoContext_->VideoProcessorSetStreamAutoProcessingMode(videoProcessor_.Get(), 0, FALSE);
        videoContext_->VideoProcessorSetStreamFrameFormat(videoProcessor_.Get(), 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE out{}; out.RGB_Range = 0; // full-range RGB
        videoContext_->VideoProcessorSetOutputColorSpace(videoProcessor_.Get(), &out);
        videoWidth_ = width; videoHeight_ = height;
        if (profiled_) frameprof::note(frameprof::Counter::Textures, 3);
        return true;
    }
    // uploadedBytes() counts what its users always have counted; the profiler also gets the calls.
    void noteUpload(uint64_t bytes) { uploadedBytes_ += bytes; if (profiled_) frameprof::noteUpload(bytes); }
    bool uploadVideo() {
        const auto& v = hybridVideo_;
        if (!prepareVideo(v.width, v.height)) return false;
        // Resizing the CPU canvas can republish the same decoded plane.
        // Retain the plane itself so the decoder cannot recycle it while cached here.
        if (v.plane == uploadedVideoPlane_ && v.matrix == uploadedVideoMatrix_ &&
            v.fullRange == uploadedVideoFullRange_) return true;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(videoNv12Upload_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) { videoFailStage_ = "nv12-map"; return false; } // renamed: no GPU wait
        auto* target = static_cast<uint8_t*>(mapped.pData);
        const auto* source = v.plane->data();
        if (mapped.RowPitch == UINT(v.width)) std::memcpy(target, source, v.plane->size());
        else for (int y = 0; y < v.height + v.height / 2; ++y)
            std::memcpy(target + size_t(y) * mapped.RowPitch, source + size_t(y) * v.width, size_t(v.width));
        context_->Unmap(videoNv12Upload_.Get(), 0);
        context_->CopyResource(videoNv12_.Get(), videoNv12Upload_.Get()); // GPU-side copy, both planes
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE in{};
        in.YCbCr_Matrix = v.matrix == nv12::Matrix::Bt709 ? 1 : 0;
        in.Nominal_Range = v.fullRange ? D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255 : D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
        videoContext_->VideoProcessorSetStreamColorSpace(videoProcessor_.Get(), 0, &in);
        D3D11_VIDEO_PROCESSOR_STREAM stream{}; stream.Enable = TRUE; stream.pInputSurface = videoInput_.Get();
        if (FAILED(videoContext_->VideoProcessorBlt(videoProcessor_.Get(), videoOutput_.Get(), 0, 1, &stream))) { videoFailStage_ = "processor-blt"; return false; }
        noteUpload(nv12::bytes(v.width, v.height)); ++videoUploads_;
        uploadedVideoPlane_ = v.plane;
        uploadedVideoMatrix_ = v.matrix;
        uploadedVideoFullRange_ = v.fullRange;
        return true;
    }
    std::shared_ptr<const uint32_t> hybridLayerPixels_, uploadedLayerPixels_;
    std::shared_ptr<const uint32_t> hybridPixelOwner_, uploadedPixels_;
    const uint32_t* hybridPixels_{};
    uint64_t hybridGeneration_{}, uploadedHybridGeneration_{};
    SIZE hybridSize_{};
    bool hybridFrame_{};
    float hybridDarkness_{}, hybridLaneOpacity_{};
    RECT hybridLane_{};
    // snapshot mirrors the bitmap contents so unchanged HUD pixels are not re-uploaded.
public:
    // Everything that decides a region's pixels, as told by the code that paints them.
    using RegionStamp = std::array<int64_t, 17>; // 10 shared values, then 7 of the region's own (26 beam widths, 16 bits each)
private:
    struct CpuRegion { RECT rect{}; Ptr<ID2D1Bitmap> bitmap; std::vector<uint32_t> snapshot; std::optional<RegionStamp> stamp, uploaded; };
    std::vector<CpuRegion> hybridRegions_;
    bool regionsPainted_{};
    std::size_t underlayCount_{}; // leading draw commands that go below the frame overlay
    uint64_t submittedFrames_{}, deferredFrames_{}, uploadedBytes_{};
    double totalGpuMilliseconds_{};
    uint64_t gpuSamples_{};
    std::chrono::steady_clock::time_point presentationWindow_{};
    uint64_t presentationWindowFrames_{};
    unsigned presentationFps_{};
public:
    // Generic UI overlay, prepared by the owner before drawing. Native notes/HUD stay above it.
    ID2D1RenderTarget* renderTarget() const noexcept {return drawingTarget_.Get();}
    void setFrameIntro(FrameOverlay overlay) noexcept {frameIntro_=overlay;}
    void setFrameOverlay(FrameOverlay overlay) noexcept {frameOverlay_=overlay;}
    void setFrameForeground(FrameOverlay overlay) noexcept {frameForeground_=overlay;foregroundBoundary_.reset();}
    void markFrameForegroundBoundary() noexcept {foregroundBoundary_=rectangles_.size();}
    explicit CompositionPresenter(bool overlayOnly = false) : overlayOnly_(overlayOnly) {
        if (!overlayOnly_) lowLatency_.install(latency::Mode::Reflex, std::make_unique<latency::ReflexBackend>());
    }
    ~CompositionPresenter() { reset(); }
    // True while a frame of this presenter is on screen over the window.
    bool showing() const noexcept { return shown_; }
    // Called before a modern-drawing (LR2 skin) frame leaves the screen, with its pixels (BGRA, top-down;
    // empty when they could not be read back). The window's own surface is still covered at that point.
    std::function<void(const std::vector<uint32_t>& pixels, int width, int height)> onRetire;
    // Called after the output was torn down: only the window's own surface and child windows show now.
    std::function<void()> onReleased;
    void setVsync(bool enabled) { vsync_ = enabled; }
    void setAntialias(bool enabled) { antialias_ = enabled; }
    void setModernDrawing(bool enabled,bool spriteBatching=false) {
        if(modernDrawing_==enabled&&spriteBatching_==spriteBatching)return;
        releaseOutput();
        modernDrawing_=enabled;
        spriteBatching_=spriteBatching;
    }
    void setBlackBackdrop(bool enabled) noexcept {blackBackdrop_=enabled;}
    // A/B switch (default off): true skips HUD region/overlay uploads whose pixels did not
    // change. Measured on dive_l7 (cap 600, 240Hz) it raised missed intervals, so it is opt-in.
    void setSkipUnchangedUploads(bool enabled) { skipUnchangedUploads_ = enabled; }
    // Output queue depth (1 = lowest latency). 2 absorbs VSync jitter at +1 refresh latency.
    void setFrameLatency(unsigned frames) {
        frames = std::clamp(frames, 1u, 3u);
        if (frames == frameLatency_) return;
        reset(); frameLatency_ = frames;
    }
    unsigned frameLatency() const { return frameLatency_; }
    bool skipUnchangedUploads() const { return skipUnchangedUploads_; }
    void setDirectComposition(bool enabled) {
        if (directComposition_ == enabled) return;
        releaseOutput(); directComposition_ = enabled;
    }
    bool usesDirectComposition() const { return composition_ != nullptr; }
    // Opt-in (A/B): gameplay frames of the hybrid renderer are drawn straight into the back buffer instead of
    // into frame_ and then copied. Only the sprite-batching path (a Beatoraja play skin) is retargeted; the
    // built-in gear, LR2 skins and CPU frames keep the copy. Off by default: frame_ was introduced so that
    // drawing never waits for a back buffer the compositor still holds, and that has not been measured here.
    void setDirectBackbuffer(bool enabled) {
        if (directBackbuffer_ == enabled) return;
        reset(); directBackbuffer_ = enabled;
    }
    bool directBackbuffer() const { return directBackbuffer_; }
    // Whether the frame being built skips frame_.
    bool drawsDirect() const { return backBufferTarget_ && hybridFrame_ && !frameScale_; }
    uint64_t directFrames() const { return directFrames_; }
    const latency::Controller& lowLatency() const { return lowLatency_; }
    latency::Controller& lowLatency() { return lowLatency_; }
    // Releases the output and the device.
    void reset() {
        releaseOutput();
        memoryAdapter_.Reset(); context_.Reset(); device_.Reset();
    }
    // Releases the output but keeps the device: destroying and creating one takes about 35 ms, which showed as a
    // still picture whenever the next screen needed another kind of output.
    void releaseOutput() {
        const bool live = swap_ != nullptr;
        if (shown_ && modernDrawing_ && onRetire) {
            std::vector<uint32_t> pixels;
            try {
                if (!captureLastFrame(pixels, width_, height_)) pixels.clear();
                onRetire(pixels, width_, height_);
            } catch (...) { OutputDebugStringW(L"Soluthm: the last LR2 frame could not be kept."); }
        }
        shown_ = false;
        frameOverlay_=nullptr;frameForeground_=nullptr;frameIntro_=nullptr;
        frameScale_.reset(); outputOverlayBoundary_.reset(); playLayersAtOutput_=false; outputPlayOverlay_=nullptr;
        nativeFrame_.Reset(); nativeBackdrop_.Reset(); failedNativeSize_={};
        nativeHybridTexture_.Reset(); hybridUpscale_={};
        noteBatch_.setTarget(nullptr);
        lowLatency_.detach();
        hybridLayer_.Reset(); hybridLayerPixels_.reset(); uploadedLayerPixels_.reset();
        sourceBackdrop_.Reset(); hybridSource_.reset(); uploadedSource_.reset();
        releaseVideo(); hybridVideo_ = {}; videoFailed_ = false;
        hybridBackdrop_.Reset(); hybridPixelOwner_.reset(); uploadedPixels_.reset(); hybridPixels_ = nullptr; hybridFrame_ = false;
        hybridRegions_.clear(); uploadedHybridGeneration_ = 0;
        hybridReadyPermit_ = false;
        presentationWindow_ = {}; presentationWindowFrames_ = 0; presentationFps_ = 0;
        if (target_) { target_->SetRoot(nullptr); composition_->Commit(); }
        if (presentationReady_) { CloseHandle(presentationReady_); presentationReady_ = nullptr; }
        rectangles_.clear(); sprites_.clear(); frame_.Reset();
        backBufferTarget_.Reset(); lastFrameDirect_ = false;
        presentationDeferred_ = false; pendingFrame_ = false; copiedForPresent_ = false;
        overlay_.Reset(); deck_.Reset(); deckWidth_ = deckHeight_ = 0;
        gpuTimer_.reset(); pendingGpuMilliseconds_ = 0; gpuUsagePercent_ = 0; gpuTimingReady_ = false;
        gpuUsageWindow_ = {};
        brush_.Reset(); drawingTarget_.Reset(); drawingFactory_.Reset();
        rectangles_.clear(); overlayWidth_ = overlayHeight_ = 0;
        visual_.Reset(); target_.Reset(); composition_.Reset(); swap_.Reset();
        if (context_) { context_->ClearState(); context_->Flush(); }
        width_ = height_ = 0;
        if (outputWindow_) { DestroyWindow(outputWindow_); outputWindow_ = nullptr; }
        if (live && onReleased) onReleased();
    }
    // False after device loss, or when the graphics adapters changed since the device was created.
    bool deviceReusable() const {
        Ptr<IDXGIDevice> dxgi; Ptr<IDXGIAdapter> adapter; Ptr<IDXGIFactory2> factory;
        return SUCCEEDED(device_->GetDeviceRemovedReason()) && SUCCEEDED(device_.As(&dxgi)) &&
            SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(&factory))) && factory->IsCurrent();
    }
    // Leaves nothing behind, the device included, when it fails.
    bool createOutput(HWND window, int width, int height) {
        HRESULT hr = S_OK;
        if (!device_) {
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                &device_, nullptr, &context_);
            if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, // no video support: NV12 path stays off
                D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device_, nullptr, &context_);
            if (FAILED(hr) && overlayOnly_) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device_, nullptr, &context_);
        }
        Ptr<IDXGIDevice> dxgi; Ptr<IDXGIAdapter> adapter; Ptr<IDXGIFactory2> factory;
        if (FAILED(hr) || FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
            FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) { fail("device", FAILED(hr) ? hr : E_FAIL); reset(); return false; }
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = width; desc.Height = height; desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        // Direct frames are drawn into the buffer while the previous one may still be on screen.
        // A third buffer keeps them apart; the frame latency still limits what is queued.
        const bool direct = directBackbuffer_ && spriteBatching_ && !modernDrawing_ && !overlayOnly_;
        desc.BufferCount = direct ? 3 : 2; desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        if (directComposition_) {
            if (FAILED(factory->CreateSwapChainForComposition(device_.Get(), &desc, nullptr, &swap_)) ||
                FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition_))) ||
                FAILED(composition_->CreateTargetForHwnd(window, TRUE, &target_)) ||
                FAILED(composition_->CreateVisual(&visual_)) || FAILED(visual_->SetContent(swap_.Get())) ||
                (!modernDrawing_ && (FAILED(target_->SetRoot(visual_.Get())) || FAILED(composition_->Commit())))) { fail("swapchain-dcomp", E_FAIL); reset(); return false; }
        } else {
            if (!createOutputWindow(window, width, height) ||
                FAILED(factory->CreateSwapChainForHwnd(device_.Get(), outputWindow_, &desc, nullptr, nullptr, &swap_))) {
                fail("swapchain-hwnd", E_FAIL); reset(); return false;
            }
        }
        factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
        width_ = width; height_ = height;
        DXGI_ADAPTER_DESC adapterInfo{};
        adapter->GetDesc(&adapterInfo);
        adapter.As(&memoryAdapter_);
        lowLatency_.attach({device_.Get(), adapterInfo.VendorId});
        Ptr<IDXGISwapChain2> latencySwap;
        if (FAILED(swap_.As(&latencySwap)) || FAILED(latencySwap->SetMaximumFrameLatency(frameLatency_)) ||
            !(presentationReady_ = latencySwap->GetFrameLatencyWaitableObject())) { fail("latency", E_FAIL); reset(); return false; }
        // Draw into our own texture, which the compositor never holds. Updating a
        // displayed backbuffer can otherwise stall even when Present uses interval 0.
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = width; texture.Height = height; texture.MipLevels = 1; texture.ArraySize = 1;
        texture.Format = desc.Format; texture.SampleDesc.Count = 1;
        texture.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        Ptr<IDXGISurface> surface;
        if (SUCCEEDED(device_->CreateTexture2D(&texture, nullptr, &frame_)) && SUCCEEDED(frame_.As(&surface))) {
            if (overlayOnly_ || modernDrawing_ || spriteBatching_) {
                Ptr<ID2D1Device> drawingDevice;
                Ptr<ID2D1DeviceContext> drawingContext;
                Ptr<ID2D1Bitmap1> drawingBitmap;
                if (SUCCEEDED(D2D1CreateDevice(dxgi.Get(), nullptr, &drawingDevice)) &&
                    SUCCEEDED(drawingDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &drawingContext)) &&
                    SUCCEEDED(drawingContext->CreateBitmapFromDxgiSurface(surface.Get(),
                        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                            D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_IGNORE), 96, 96), &drawingBitmap))) {
                    drawingContext->SetDpi(96, 96);
                    drawingContext->SetTarget(drawingBitmap.Get());
                    drawingTarget_ = drawingContext;
                    // Buffer 0 of a flip-model D3D11 swap chain is always the current back buffer.
                    // If this fails, frames keep going through frame_.
                    Ptr<IDXGISurface> back;
                    if (direct && SUCCEEDED(swap_->GetBuffer(0, IID_PPV_ARGS(&back))))
                        drawingContext->CreateBitmapFromDxgiSurface(back.Get(),
                            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_IGNORE), 96, 96), &backBufferTarget_);
                }
            }
            if (!drawingTarget_&&!overlayOnly_&&!modernDrawing_&&
                SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, drawingFactory_.GetAddressOf()))) {
                drawingFactory_->CreateDxgiSurfaceRenderTarget(surface.Get(),
                D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                    D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_IGNORE), 96, 96), &drawingTarget_);
            }
        }
        if (!drawingTarget_ ||
            FAILED(drawingTarget_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) { fail("d2d", E_FAIL); reset(); return false; }
        noteBatch_.setTarget(drawingTarget_.Get());
        HUD_COUNT(TargetChanges);
        gpuTimer_.create(device_.Get()); // without queries, frames are drawn but not timed
        if (profiled_) frameprof::noteTexture();
        gpuUsageWindow_ = std::chrono::steady_clock::now();
        return true;
    }
    bool prepare(HWND window, int width, int height) {
        HUD_SCOPE(PresenterPrepare);
        if (width <= 0 || height <= 0) return false;
        if (!swap_ || width != width_ || height != height_) {
            releaseOutput();
            if (device_ && !deviceReusable()) reset();
            const bool reused = device_ != nullptr;
            // A kept device that cannot make this output gets one retry with a new device.
            if (!createOutput(window, width, height) && (!reused || !createOutput(window, width, height))) return false;
        }
        rectangles_.clear(); underlayCount_ = 0;
        frameScale_.reset(); outputOverlayBoundary_.reset(); playLayersAtOutput_=false; outputPlayOverlay_=nullptr;
        frameFailed_ = false;
        blackBackdrop_ = false;
        presentationDeferred_ = false; pendingFrame_ = false; copiedForPresent_ = false;
        hybridFrame_ = false;
        return true;
    }
    void retryUpscale() noexcept { upscaleDrawFailed_=false; failedNativeSize_={}; }
    bool setFrameUpscale(soluthm::skin::lr2::FrameScale scale, bool cpuBackdrop) {
        using soluthm::skin::lr2::UpscaleFilter;
        if (upscaleDrawFailed_ || (!modernDrawing_ && !overlayOnly_) || !drawingTarget_ ||
            scale.width>width_ || scale.height>height_) return false;
        const auto size=D2D1::SizeU(scale.width,scale.height);
        const auto matches=[&](D2D1_SIZE_U other) { return size.width==other.width&&size.height==other.height; };
        if (matches(failedNativeSize_)) return false;
        auto* target=static_cast<ID2D1DeviceContext*>(drawingTarget_.Get());
        const auto format=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
        HRESULT hr=S_OK;
        if (scale.filter==UpscaleFilter::Hybrid && hybridUpscale_.enabled()) {
            if (!nativeHybridTexture_) {
                D3D11_TEXTURE2D_DESC texture{};
                texture.Width=size.width; texture.Height=size.height;
                texture.MipLevels=texture.ArraySize=1;
                texture.Format=format.format;
                texture.SampleDesc.Count=1;
                texture.BindFlags=D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                Ptr<ID3D11Texture2D> native;
                Ptr<IDXGISurface> surface;
                Ptr<ID2D1Bitmap1> bitmap;
                if (SUCCEEDED(device_->CreateTexture2D(&texture,nullptr,&native)) &&
                    SUCCEEDED(native.As(&surface)) &&
                    SUCCEEDED(target->CreateBitmapFromDxgiSurface(surface.Get(),
                        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,format,96,96),&bitmap)) &&
                    hybridUpscale_.prepare(device_.Get(),native.Get(),frame_.Get())) {
                    nativeHybridTexture_=native;
                    nativeFrame_=bitmap;
                } else hybridUpscale_.disable();
            }
        }
        if (scale.filter==UpscaleFilter::Hybrid && !hybridUpscale_.enabled()) scale.filter=UpscaleFilter::Bicubic;
        if (!nativeFrame_ || !matches(nativeFrame_->GetPixelSize())) {
            nativeFrame_.Reset(); nativeBackdrop_.Reset();
            nativeHybridTexture_.Reset(); hybridUpscale_.releaseInput();
            hr=target->CreateBitmap(size,nullptr,0,
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,format,96,96),&nativeFrame_);
        }
        if (nativeBackdrop_ && !matches(nativeBackdrop_->GetPixelSize())) nativeBackdrop_.Reset();
        if (SUCCEEDED(hr)&&cpuBackdrop&&!nativeBackdrop_) {
            hr=target->CreateBitmap(size,nullptr,0,
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,format,96,96),&nativeBackdrop_);
        }
        if (FAILED(hr)) {
            failedNativeSize_=size;
            OutputDebugStringW(L"LR2 upscale: native bitmap creation failed. Using original rendering.\n");
            return false;
        }
        frameScale_=scale;
        return true;
    }
    // Native application controls use client coordinates above the filtered LR2 frame.
    void markOutputOverlayBoundary() { outputOverlayBoundary_=rectangles_.size(); }
    void drawPlayLayersAtOutput(FrameOverlay beforeNotes=nullptr) noexcept {
        playLayersAtOutput_=true;
        outputPlayOverlay_=beforeNotes;
    }
    bool drawsPlayLayersAtOutput() const noexcept { return playLayersAtOutput_&&frameScale_.has_value(); }
    RECT bgaViewport_{};
    void setBgaViewport(RECT area){bgaViewport_=area;}
    void releaseSourceBackdrop() {
        hybridSource_.reset(); uploadedSource_.reset(); sourceBackdrop_.Reset();
        uploadedHybridGeneration_ = ~uint64_t{};
    }
    void hybridBackground(const uint32_t* pixels, uint64_t generation, int darkness,
        RECT lane, int laneOpacity, const std::vector<RECT>& regions, std::shared_ptr<const uint32_t> owner = {},
        std::shared_ptr<const uint32_t> layer = {}, std::shared_ptr<const BgaSourceImage> source = {}, nv12::View video = {}, SIZE rasterSize = {}) {
        if (rasterSize.cx <= 0 || rasterSize.cy <= 0) rasterSize = {width_, height_};
        if (hybridSize_.cx != rasterSize.cx || hybridSize_.cy != rasterSize.cy) {
            hybridBackdrop_.Reset(); uploadedPixels_.reset();
            hybridLayer_.Reset(); uploadedLayerPixels_.reset();
        }
        hybridSize_ = rasterSize;
        hybridVideo_ = video && !(video.width & 1) && !(video.height & 1) ? std::move(video) : nv12::View{};
        hybridSource_ = source && source->width > 0 && source->height > 0 &&
            source->pixels.size() == static_cast<size_t>(source->width) * source->height ? std::move(source) : nullptr;
        hybridLayerPixels_ = std::move(layer);
        hybridPixelOwner_ = std::move(owner);
        hybridFrame_ = true; hybridPixels_ = pixels; hybridGeneration_ = generation;
        hybridDarkness_ = std::clamp(darkness, 0, 100) / 100.0f;
        hybridLane_ = lane; hybridLaneOpacity_ = std::clamp(laneOpacity, 0, 100) / 100.0f;
        if (hybridRegions_.size() != regions.size()) hybridRegions_.resize(regions.size());
        for (size_t i = 0; i < regions.size(); ++i) {
            if (!EqualRect(&hybridRegions_[i].rect, &regions[i])) { hybridRegions_[i].bitmap.Reset(); hybridRegions_[i].snapshot.clear(); }
            hybridRegions_[i].rect = regions[i];
            hybridRegions_[i].stamp.reset();
        }
        regionsPainted_ = false;
    }
    // A stamped region is re-uploaded only when its stamp differs from the uploaded one.
    void setRegionStamp(std::size_t region, const RegionStamp& stamp) { if (region < hybridRegions_.size()) hybridRegions_[region].stamp = stamp; }
    // Something no stamp describes was painted this frame: upload every region now and again once it is clean.
    void invalidateRegionStamps() noexcept { regionsPainted_ = true; }
    std::size_t commandCount() const noexcept { return rectangles_.size(); }
    // Draws the commands queued since `first` below the frame overlay, like CPU-painted pixels.
    void drawBelowOverlay(std::size_t first) {
        if (first >= rectangles_.size()) return;
        underlayCount_ = rectangles_.size() - first;
        std::rotate(rectangles_.begin(), rectangles_.begin() + first, rectangles_.end());
    }
    uint64_t submittedFrames() const { return submittedFrames_; }
    bool videoActive() const { return videoActive_; }
    uint64_t videoOffered() const { return videoOffered_; }
    uint64_t videoUploads() const { return videoUploads_; }
    const char* videoFailStage() const { return videoFailStage_; }
    HRESULT videoFailResult() const { return videoFailHr_; }
    UINT videoFormatSupport() const { return videoFormatSupport_; }
    uint64_t deferredFrames() const { return deferredFrames_; }
    uint64_t uploadedBytes() const { return uploadedBytes_; }
    double gpuMilliseconds() const { return totalGpuMilliseconds_; }
    uint64_t gpuSamples() const { return gpuSamples_; }
    void setGpuTimingEnabled(bool enabled) { gpuTimingEnabled_ = enabled; }
    // Only the game's own output reports to the frame profiler (FrameProfiler.h).
    void setProfiled(bool enabled) { profiled_ = enabled; }
    std::optional<uint64_t> videoMemoryUsage(DXGI_MEMORY_SEGMENT_GROUP segment) const {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (!memoryAdapter_ || FAILED(memoryAdapter_->QueryVideoMemoryInfo(0, segment, &info))) return std::nullopt;
        return info.CurrentUsage;
    }
    // Read back once at the end of a song, never in the gameplay frame loop.
    bool captureLastFrame(std::vector<uint32_t>& pixels, int width, int height) {
        if (!frame_ || width != width_ || height != height_) return false;
        D3D11_TEXTURE2D_DESC desc{}; frame_->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
        Ptr<ID3D11Texture2D> staging;
        if (FAILED(device_->CreateTexture2D(&desc, nullptr, &staging))) return false;
        // Direct frames never reach frame_. Buffer 0 then holds the newest frame not yet presented, or else one
        // a few presents old (flip-sequential keeps the contents).
        Ptr<ID3D11Texture2D> newest = frame_;
        if (lastFrameDirect_ && FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(newest.ReleaseAndGetAddressOf())))) return false;
        context_->CopyResource(staging.Get(), newest.Get());
        // Allocate before Map so an allocation failure cannot leave a mapped resource.
        pixels.resize(static_cast<size_t>(width) * height);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        for (int y = 0; y < height; ++y)
            std::copy_n(reinterpret_cast<const uint32_t*>(static_cast<const unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch), width, pixels.data() + static_cast<size_t>(y) * width);
        context_->Unmap(staging.Get(), 0);
        return true;
    }
    unsigned presentationFps() const { return presentationFps_; }
    // MsgWait consumes an auto-reset event just like WaitForSingleObject.
    // Transfer that permit to present(), rather than waiting for it twice.
    HANDLE presentationWaitHandle() const {
        return presentationDeferred_ && !hybridReadyPermit_ ? presentationReady_ : nullptr;
    }
    bool acceptPresentationWake(HANDLE signaled) {
        if (!signaled || signaled != presentationWaitHandle()) return false;
        hybridReadyPermit_ = true;
        return true;
    }
    bool hasPendingFrame() const { return pendingFrame_; }
    // Present itself turned a finished back buffer down; it can be submitted again without drawing.
    bool presentationRejected() const { return presentationDeferred_ && pendingFrame_ && copiedForPresent_; }
    bool resubmitRejectedFrame() { return !presentationRejected() || submitBackBuffer(); }
    void rectangle(float left, float top, float right, float bottom, COLORREF color, float opacity = 1.0f) {
        if (left < right && top < bottom && opacity > 0) rectangles_.push_back({{left, top, right, bottom}, color, {}, std::min(opacity, 1.0f)});
    }
    bool bitmapSprite(ID2D1Bitmap* bitmap, D2D1_RECT_F bounds, float opacity, const RECT* clip = nullptr,
                      std::optional<D2D1_RECT_F> source = std::nullopt,bool linearSource=false) {
        if (!bitmap) return false;
        if (opacity <= 0 || (clip && (bounds.right <= clip->left || bounds.left >= clip->right ||
                                     bounds.bottom <= clip->top || bounds.top >= clip->bottom))) return true;
        rectangles_.push_back({bounds, 0, Ptr<ID2D1Bitmap>(bitmap), opacity});
        rectangles_.back().source=source;
        rectangles_.back().linearSource=linearSource;
        if (clip) {
            auto& rectangle = rectangles_.back();
            rectangle.clipped = true;
            rectangle.clip = D2D1::RectF(static_cast<float>(clip->left), static_cast<float>(clip->top),
                static_cast<float>(clip->right), static_cast<float>(clip->bottom));
        }
        return true;
    }
    bool sprite(const uint32_t* pixels, int width, int height, int left, int top, int drawWidth, int drawHeight,
        uint64_t id, float opacity = 1, bool premultiplied = true, const RECT* clip = nullptr) {
        if (!drawingTarget_ || !pixels || width <= 0 || height <= 0) return false;
        auto found = std::find_if(sprites_.begin(), sprites_.end(), [&](const auto& entry) { return entry.id == id; });
        if (found == sprites_.end()) {
            std::vector<uint32_t> converted;
            if (!premultiplied) {
                converted.resize(static_cast<size_t>(width) * height);
                for (size_t i = 0; i < converted.size(); ++i) {
                    const uint32_t p = pixels[i]; const unsigned a = p >> 24;
                    const unsigned r = (((p >> 16) & 255) * a + 127) / 255;
                    const unsigned g = (((p >> 8) & 255) * a + 127) / 255;
                    const unsigned b = ((p & 255) * a + 127) / 255;
                    converted[i] = (a << 24) | (r << 16) | (g << 8) | b;
                }
                pixels = converted.data();
            }
            CachedSprite entry; entry.id = id;
            FRAME_STAGE(Upload);
            if (FAILED(drawingTarget_->CreateBitmap(D2D1::SizeU(width, height), pixels, width * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &entry.bitmap))) { frameFailed_ = true; return false; }
            frameprof::noteTexture(uint64_t(width) * height * 4);
            if (sprites_.size() >= 32) sprites_.erase(std::min_element(sprites_.begin(), sprites_.end(),
                [](const auto& a, const auto& b) { return a.used < b.used; }));
            sprites_.push_back(std::move(entry)); found = std::prev(sprites_.end());
        }
        found->used = ++spriteClock_;
        return bitmapSprite(found->bitmap.Get(), D2D1::RectF(static_cast<float>(left), static_cast<float>(top),
            static_cast<float>(left + drawWidth), static_cast<float>(top + drawHeight)), opacity, clip);
    }
    void deck(const uint32_t* pixels, int width, int height, int stride, int left, int top) {
        if (width <= 0 || height <= 0) return;
        FRAME_STAGE(Upload);
        HRESULT uploaded;
        const bool created = !deck_ || width != deckWidth_ || height != deckHeight_;
        if (!deck_ || width != deckWidth_ || height != deckHeight_) {
            deck_.Reset();
            uploaded = drawingTarget_->CreateBitmap(D2D1::SizeU(width, height), pixels, stride * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &deck_);
            if (SUCCEEDED(uploaded)) { deckWidth_ = width; deckHeight_ = height; }
        } else uploaded = deck_->CopyFromMemory(nullptr, pixels, stride * 4);
        if (FAILED(uploaded)) { frameFailed_ = true; return; }
        if (created) frameprof::noteTexture(uint64_t(width) * height * 4);
        else frameprof::noteUpload(uint64_t(width) * height * 4);
        rectangles_.push_back({D2D1::RectF(static_cast<float>(left), static_cast<float>(top),
            static_cast<float>(left + width), static_cast<float>(top + height)), 0, deck_, 1});
    }
    bool maskSprite(const uint32_t* pixels,int w,int h,int x,int y,int dw,int dh,uint64_t id,COLORREF color) {
        if(!sprite(pixels,w,h,x,y,dw,dh,id))return false;
        auto& command=rectangles_.back();command.mask=true;command.color=color;return true;
    }
    // Reserve the auto-reset readiness signal before CPU painting, then consume
    // that reservation in present(). Never wait twice for the same frame.
    bool canBeginHybridFrame() {
        if (hybridReadyPermit_) return true;
        const DWORD ready = WaitForSingleObject(presentationReady_, 0);
        if (ready == WAIT_OBJECT_0) hybridReadyPermit_ = true;
        if (ready == WAIT_TIMEOUT) { presentationDeferred_ = true; ++deferredFrames_; }
        return ready != WAIT_TIMEOUT; // present() handles invalid/device-lost state.
    }
    struct OverlayDraw {
        void (*draw)(void*, ID2D1RenderTarget*, int, int);
        void* data;
        bool replacesBackdrop;
    };
    bool present(HWND window, const void* pixels, int width, int height,
        const uint32_t* foreground = nullptr, int fw = 0, int fh = 0, int foregroundX = 0,
        OverlayDraw overlay = {nullptr, nullptr}) {
        HUD_SCOPE(PresenterTotal);
        if ((!pixels && !overlayOnly_) || width <= 0 || height <= 0) return false;
        if ((!swap_ || width != width_ || height != height_) && !prepare(window, width, height)) return false;
        if (frameFailed_) { fail("frame-resource", deviceStatus()); reset(); return false; }
        presentationDeferred_ = false;
        pendingFrame_ = true;
        copiedForPresent_ = false;
        const bool profiling = profiled_ && frameprof::on();
        if (gpuTimingEnabled_ || profiling) collectGpuTiming();
        // Check before uploading/drawing in both rendering modes. Retain only
        // the latest CPU frame while the output queue is occupied.
        const DWORD ready = hybridReadyPermit_ ? WAIT_OBJECT_0 : WaitForSingleObject(presentationReady_, 0);
        if (ready == WAIT_TIMEOUT) { HUD_COUNT(QueueDeferred);presentationDeferred_ = true; ++deferredFrames_; return true; }
        if (ready != WAIT_OBJECT_0) { fail("wait", HRESULT_FROM_WIN32(GetLastError())); reset(); return false; }
        hybridReadyPermit_ = true;
        if (profiling) frameprof::recorder.drew();
        if (gpuTimingEnabled_ || profiling) beginGpuTiming(profiling);
        const bool drawn = drawFrame(pixels, width, foreground, fw, fh, foregroundX, overlay);
        if (!drawn) {
            finishGpuTiming();
            const HRESULT status=deviceStatus();
            if (frameScale_) {
                upscaleDrawFailed_=SUCCEEDED(status);
                OutputDebugStringW(L"LR2 upscale: rendering failed. Using original rendering.\n");
            }
            fail(frameScale_?"lr2-upscale-draw":"draw", status); reset(); return false;
        }
        // A full presentation queue is normal, not a lost device. Keep drawing the
        // newest frame and submit only when there is room; never wait for a refresh.
        BMS_PERF_SCOPE(gpuQueueMs);
        FRAME_STAGE(Composition);
        lastFrameDirect_ = drawsDirect();
        if (lastFrameDirect_) ++directFrames_; // already in the back buffer
        else {
            Ptr<ID3D11Texture2D> buffer;
            {HUD_SCOPE(SwapBufferGet);if (const HRESULT got = swap_->GetBuffer(0, IID_PPV_ARGS(&buffer)); FAILED(got)) { finishGpuTiming(); fail("getbuffer", got); reset(); return false; }}
            {HUD_SCOPE(Copy);context_->CopyResource(buffer.Get(), frame_.Get());}
        }
        finishGpuTiming(lastFrameDirect_ ? frameprof::GpuSpan::Draw : frameprof::GpuSpan::Copy);
        copiedForPresent_ = true;
        lowLatency_.renderEnd();
        return submitBackBuffer();
    }
    // A rejected nonblocking Present leaves the same completed back buffer available.
    bool retryPendingFrame(HWND window, const void* pixels, int width, int height) {
        if (pendingFrame_ && copiedForPresent_ && width == width_ && height == height_)
            return submitBackBuffer();
        return present(window, pixels, width, height);
    }
private:
    bool submitBackBuffer() {
        lowLatency_.presentStart();
        // Synchronization is opt-in; numeric/unlimited limits submit the newest
        // frame without requesting an additional vertical-blank interval.
        HUD_COUNT(PresentCalls);
        HRESULT shown;{HUD_SCOPE(Present);FRAME_STAGE(Present);shown = swap_->Present(vsync_ ? 1 : 0, DXGI_PRESENT_DO_NOT_WAIT);}
        lowLatency_.presentEnd();
        return finishPresentation(shown);
    }
public:
    int gpuUtilizationPercent() const { return gpuTimingReady_ ? gpuUsagePercent_ : -1; }
    bool presentationDeferred() const { return presentationDeferred_; }
    // Why the last GPU frame/prepare failed (kept across reset() for diagnostics).
    const char* lastFailureStage() const { return failStage_; }
    HRESULT lastFailureResult() const { return failHr_; }
private:
    unsigned frameLatency_ = 1;
    bool skipUnchangedUploads_ = false; // off by default: skipping measured 340-467 vs 128 hitches
    const char* failStage_ = "none";
    HRESULT failHr_ = S_OK;
    void fail(const char* stage, HRESULT hr) { failStage_ = stage; failHr_ = hr; }
    HRESULT deviceStatus() const { return device_ ? device_->GetDeviceRemovedReason() : E_FAIL; }
    // Puts a new output on screen once it holds a frame; until then the window shows what it held.
    void reveal() {
        if (modernDrawing_) {
            if (target_) { target_->SetRoot(visual_.Get()); composition_->Commit(); }
            if (outputWindow_) ShowWindow(outputWindow_, SW_SHOWNA);
        }
        shown_ = true;
    }
    bool finishPresentation(HRESULT shown) {
        presentationDeferred_ = false;
        if (shown == DXGI_ERROR_WAS_STILL_DRAWING) { HUD_COUNT(QueueDeferred);presentationDeferred_ = true; ++deferredFrames_; if (profiled_) frameprof::recorder.rejected(); }
        else if (SUCCEEDED(shown)) {
            hybridReadyPermit_ = false; pendingFrame_ = false;
            if (!shown_) reveal();
        }
        if (shown == S_OK) {
#ifdef BMS_HUD_FRAME_PROBE
            hudprobe::recorder.submit();
#endif
            BMS_PERF_EVENT(4,0,0); // Accepted submission, not physical scanout.
            ++submittedFrames_;
            if (profiled_) frameprof::recorder.accepted(frameprof::Output::Gpu);
            const auto now = std::chrono::steady_clock::now();
            if (presentationWindow_ == std::chrono::steady_clock::time_point{}) presentationWindow_ = now;
            ++presentationWindowFrames_;
            const double elapsed = std::chrono::duration<double>(now - presentationWindow_).count();
            if (elapsed >= 1) { presentationFps_ = static_cast<unsigned>(presentationWindowFrames_ / elapsed + 0.5); presentationWindowFrames_ = 0; presentationWindow_ = now; }
        }
        if (shown != DXGI_ERROR_WAS_STILL_DRAWING && FAILED(shown)) {
            fail(shown == DXGI_ERROR_DEVICE_REMOVED ? "present-device-removed" : "present", shown == DXGI_ERROR_DEVICE_REMOVED ? deviceStatus() : shown);
            reset(); return false;
        }
        return true;
    }
    bool uploadHybridBackdrop() {
        if (!hybridPixels_) {
            // No visible BGA. Clear the output and retain only the CPU HUD regions.
            if (videoProcessor_) releaseVideo();
            videoActive_ = false;
            sourceBackdrop_.Reset(); uploadedSource_.reset();
            hybridBackdrop_.Reset(); uploadedPixels_.reset();
            hybridLayer_.Reset(); uploadedLayerPixels_.reset();
            return true;
        }
        HUD_SCOPE(UploadBackdrop);
        videoActive_ = false;
        if (hybridVideo_) ++videoOffered_;
        if (hybridVideo_ && !videoFailed_) {
            // Any failure (no video processor, driver quirk) falls back to the RGB upload for good.
            if (uploadVideo()) videoActive_ = true; else { videoFailed_ = true; releaseVideo(); }
        }
        if (!videoActive_ && hybridVideo_.complete) {
            // The worker may have prepared only the HUD for this frame.
            try {
                hybridPixels_ = hybridVideo_.complete(hybridVideo_.fallbackOwner.get());
                hybridPixelOwner_ = {hybridVideo_.fallbackOwner, hybridPixels_};
            } catch (...) { return false; }
        }
        if (videoActive_) {
            uploadedPixels_.reset(); uploadedHybridGeneration_ = ~uint64_t{}; // full RGB refresh when leaving video
        } else if (hybridSource_) {
            HUD_SCOPE(UploadSourceBackdrop);
            if (hybridSource_ != uploadedSource_) {
                const auto& source = *hybridSource_;
                const auto size = sourceBackdrop_ ? sourceBackdrop_->GetPixelSize() : D2D1::SizeU(0, 0);
                HRESULT uploaded;
                if (size.width == UINT(source.width) && size.height == UINT(source.height))
                    uploaded = sourceBackdrop_->CopyFromMemory(nullptr, source.pixels.data(), source.width * 4);
                else {
                    sourceBackdrop_.Reset();
                    uploaded = drawingTarget_->CreateBitmap(D2D1::SizeU(source.width, source.height), source.pixels.data(), source.width * 4,
                        D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &sourceBackdrop_);
                }
                if (FAILED(uploaded)) return false;
                noteUpload(uint64_t(source.width) * source.height * 4);
                uploadedSource_ = hybridSource_;
            }
            // The full-size backdrop bitmap no longer matches uploadedPixels_: the next
            // CPU-scaled frame must be uploaded whole.
            uploadedPixels_.reset(); uploadedHybridGeneration_ = ~uint64_t{};
        } else if (!hybridBackdrop_) {
            HUD_SCOPE(BackdropCreate);
            if (FAILED(drawingTarget_->CreateBitmap(D2D1::SizeU(hybridSize_.cx, hybridSize_.cy), hybridPixels_, hybridSize_.cx * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &hybridBackdrop_))) return false;
            {HUD_SCOPE(BackdropRetain);uploadedPixels_ = hybridPixelOwner_;}
            uploadedHybridGeneration_ = hybridGeneration_; noteUpload(uint64_t(hybridSize_.cx) * hybridSize_.cy * 4);
            if (profiled_) frameprof::noteTexture();
        } else if (uploadedHybridGeneration_ != hybridGeneration_) {
            RECT dirty{0, 0, hybridSize_.cx, hybridSize_.cy};
            // Compare with the last successful upload, even when presentation skipped generations.
            // Full-width row band only: narrow partial updates of a bitmap the GPU may still
            // read cost more in GPU synchronization than the bytes they save (measured).
            if (uploadedPixels_ && hybridPixelOwner_) {
                HUD_SCOPE(BackdropCompare);
                dirty = dirtyrect::rows(uploadedPixels_.get(), size_t(hybridSize_.cx), hybridPixels_, size_t(hybridSize_.cx), hybridSize_.cx, hybridSize_.cy);
            }
            if (!dirtyrect::empty(dirty)) {
                const auto rect = D2D1::RectU(dirty.left, dirty.top, dirty.right, dirty.bottom);
                HUD_SCOPE(BackdropCopy);HUD_COUNT(BackdropCopyCalls);
                if (FAILED(hybridBackdrop_->CopyFromMemory(&rect, hybridPixels_ + static_cast<size_t>(dirty.top) * hybridSize_.cx + dirty.left, hybridSize_.cx * 4))) return false;
                noteUpload(dirtyrect::bytes(dirty));
#ifdef BMS_HUD_FRAME_PROBE
                hudprobe::recorder.count(hudprobe::BackdropUploadBytes,unsigned(dirtyrect::bytes(dirty)));
#endif
            }
            BMS_PERF_SET(backdropSavedBytes, uint64_t(hybridSize_.cx) * hybridSize_.cy * 4 - dirtyrect::bytes(dirty));
            {HUD_SCOPE(BackdropRetain);uploadedPixels_ = hybridPixelOwner_;}
            uploadedHybridGeneration_ = hybridGeneration_;
        }
        return true;
    }
    bool uploadHybrid(const uint32_t* pixels, int width) {
        HUD_SCOPE(UploadHybrid);
        BMS_PERF_SCOPE(uploadMs);
        if (!uploadHybridBackdrop()) return false;
        {HUD_SCOPE(UploadOverlay);
        if (hybridPixels_ && hybridLayerPixels_ != uploadedLayerPixels_) {
            if (!hybridLayerPixels_) hybridLayer_.Reset();
            else if (!hybridLayer_) {
                if (FAILED(drawingTarget_->CreateBitmap(D2D1::SizeU(hybridSize_.cx,hybridSize_.cy),hybridLayerPixels_.get(),hybridSize_.cx*4,
                    D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)), &hybridLayer_))) return false;
                noteUpload(uint64_t(hybridSize_.cx)*hybridSize_.cy*4);
                if (profiled_) frameprof::noteTexture();
            } else {
                // Layer buffers are immutable once published. Skip an identical one; otherwise
                // overwrite the whole bitmap so the driver need not wait for the GPU.
                const bool same = skipUnchangedUploads_ && uploadedLayerPixels_ && dirtyrect::same(uploadedLayerPixels_.get(), size_t(hybridSize_.cx),
                    hybridLayerPixels_.get(), size_t(hybridSize_.cx), hybridSize_.cx, hybridSize_.cy);
                if (!same) {
                    if (FAILED(hybridLayer_->CopyFromMemory(nullptr, hybridLayerPixels_.get(), hybridSize_.cx * 4))) return false;
                    noteUpload(uint64_t(hybridSize_.cx) * hybridSize_.cy * 4);
                }
            }
            uploadedLayerPixels_=hybridLayerPixels_;
        }
        }
#ifdef BMS_HUD_FRAME_PROBE
        unsigned probeRegion=0;
#endif
        for (auto& region : hybridRegions_) {
            const auto& r = region.rect;
            const int rw = r.right - r.left, rh = r.bottom - r.top;
            const auto* source = pixels + static_cast<size_t>(r.top) * width + r.left;
            HUD_REGION(probeRegion,unsigned(rw*rh*4));
            if (rw <= 0 || rh <= 0) continue;
            if (!regionsPainted_ && region.bitmap && region.stamp && region.stamp == region.uploaded) continue;
            HRESULT result = S_OK;
            const size_t area = static_cast<size_t>(rw) * rh;
            // Skip an unchanged region; otherwise overwrite it whole (no partial-update GPU sync).
            const bool same = skipUnchangedUploads_ && region.bitmap && region.snapshot.size() == area &&
                dirtyrect::same(region.snapshot.data(), size_t(rw), source, size_t(width), rw, rh);
            if (same) continue;
            if (!region.bitmap && profiled_) frameprof::noteTexture();
            if (!region.bitmap) result = drawingTarget_->CreateBitmap(D2D1::SizeU(rw, rh), source, width * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &region.bitmap);
            else result = region.bitmap->CopyFromMemory(nullptr, source, width * 4);
            if (FAILED(result)) { region.snapshot.clear(); return false; }
            region.uploaded = regionsPainted_ ? std::nullopt : region.stamp;
            if (!skipUnchangedUploads_) { region.snapshot.clear(); noteUpload(uint64_t(rw) * rh * 4); continue; }
            region.snapshot.resize(area);
            for (int y = 0; y < rh; ++y)
                std::memcpy(region.snapshot.data() + static_cast<size_t>(y) * rw, source + static_cast<size_t>(y) * width, static_cast<size_t>(rw) * 4);
            noteUpload(uint64_t(rw) * rh * 4);
        }
        return true;
    }
    void beginGpuTiming(bool detailed) {
        uint64_t probe = 0;
#ifdef BMS_HUD_FRAME_PROBE
        probe=hudprobe::recorder.active?hudprobe::recorder.row.serial:0;
#endif
        gpuTimer_.begin(context_.Get(), detailed ? frameprof::recorder.drawing() : 0, detailed, probe);
        if (gpuUsageWindow_.time_since_epoch().count() == 0) gpuUsageWindow_ = std::chrono::steady_clock::now();
    }
    void finishGpuTiming(frameprof::GpuSpan last = frameprof::GpuSpan::Draw) { gpuTimer_.end(context_.Get(), last); }
    void collectGpuTiming() {
        HUD_SCOPE(GpuQueryCollect);
        gpuTimer_.collect(context_.Get(), [this](const GpuFrameTimer::Result& result) {
#ifdef BMS_HUD_FRAME_PROBE
            hudprobe::recorder.gpuSample(result.tag,result.milliseconds);
#endif
            if (result.frame && profiled_ && frameprof::on()) frameprof::recorder.gpuResult(result.frame, result.milliseconds, result.spans);
            pendingGpuMilliseconds_ += result.milliseconds; totalGpuMilliseconds_ += result.milliseconds;
            ++gpuSamples_;
            gpuTimingReady_ = true;
        });
        if (!gpuTimingReady_) return;
        const auto now = std::chrono::steady_clock::now();
        if (gpuUsageWindow_.time_since_epoch().count() == 0) gpuUsageWindow_ = now;
        const double elapsed = std::chrono::duration<double, std::milli>(now - gpuUsageWindow_).count();
        if (elapsed >= 500.0) {
            gpuUsagePercent_ = std::clamp(static_cast<int>(std::lround(pendingGpuMilliseconds_ * 100.0 / elapsed)), 0, 100);
            pendingGpuMilliseconds_ = 0;
            gpuUsageWindow_ = now;
        }
    }
    bool drawFrame(const void* pixels, int width, const uint32_t* foreground, int fw, int fh, int foregroundX,
                   OverlayDraw overlay = {nullptr, nullptr}) {
        const auto* scale=frameScale_?&*frameScale_:nullptr;
        const int drawWidth=scale?scale->width:width_, drawHeight=scale?scale->height:height_;
        const bool nativeCpuBackdrop=scale&&!overlay.draw&&!overlayOnly_;
        {FRAME_STAGE(Upload);
        if (nativeCpuBackdrop) {
            if (!nativeBackdrop_ || FAILED(nativeBackdrop_->CopyFromMemory(nullptr,pixels,width*4))) return false;
            noteUpload(uint64_t(drawWidth)*drawHeight*4);
        } else if (!scale) {
            if (hybridFrame_) { if (!uploadHybrid(static_cast<const uint32_t*>(pixels), width)) return false; }
            else if (!overlayOnly_&&!blackBackdrop_&&!overlay.replacesBackdrop) { BMS_PERF_SCOPE(uploadMs);HUD_SCOPE(UploadFrame); context_->UpdateSubresource(frame_.Get(), 0, nullptr, pixels, width * 4, 0); noteUpload(uint64_t(width) * height_ * 4); }
        }
        }
        gpuTimer_.mark(context_.Get(), frameprof::GpuSpan::Upload);
        FRAME_STAGE(Direct2D);
        using frameprof::Content;
        BMS_PERF_SCOPE(gpuDrawMs);HUD_SCOPE(CompositionDraw);
#ifdef BMS_HUD_FRAME_PROBE
        hudprobe::recorder.lastBitmap=nullptr;
#endif
        auto* modern=scale?static_cast<ID2D1DeviceContext*>(drawingTarget_.Get()):nullptr;
        Ptr<ID2D1Image> output;
        if (modern) {
            modern->GetTarget(&output);
            modern->SetTarget(nativeFrame_.Get());
            frameprof::note(frameprof::Counter::TargetSwitches);
        }
        auto* direct=drawsDirect()?static_cast<ID2D1DeviceContext*>(drawingTarget_.Get()):nullptr;
        Ptr<ID2D1Image> frameTarget;
        if (direct) {
            direct->GetTarget(&frameTarget);
            direct->SetTarget(backBufferTarget_.Get());
            frameprof::note(frameprof::Counter::TargetSwitches);
        }
        {HUD_SCOPE(D2DBegin);drawingTarget_->BeginDraw();}
        if (modern) {
            modern->Clear(D2D1::ColorF(D2D1::ColorF::Black));
            if (nativeCpuBackdrop && frameprof::draws()) modern->DrawBitmap(nativeBackdrop_.Get(),
                D2D1::RectF(0,0,float(drawWidth),float(drawHeight)),1,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        HRESULT nativeDraw=S_OK;
        const auto finishUpscale=[&] {
            if (!modern) return;
            FRAME_STAGE(Composition);
            frameprof::note(frameprof::Counter::TargetSwitches);
            if (scale->filter==soluthm::skin::lr2::UpscaleFilter::Hybrid) {
                nativeDraw=modern->EndDraw();
                modern->SetTarget(output.Get());
                gpuTimer_.mark(context_.Get(), frameprof::GpuSpan::Draw);
                if (SUCCEEDED(nativeDraw)) {
                    hybridUpscale_.draw(context_.Get(),*scale);
                    frameprof::note(frameprof::Counter::TargetSwitches);
                    frameprof::note(frameprof::Counter::D3DDraws);
                }
                gpuTimer_.mark(context_.Get(), frameprof::GpuSpan::Upscale);
                modern->BeginDraw();
                modern=nullptr;
                return;
            }
            modern->SetTarget(output.Get());
            modern->Clear(D2D1::ColorF(D2D1::ColorF::Black));
            const auto destination=D2D1::RectF(scale->x,scale->y,scale->x+scale->outputWidth,scale->y+scale->outputHeight);
            const auto filter=scale->filter==soluthm::skin::lr2::UpscaleFilter::Bicubic
                ? D2D1_INTERPOLATION_MODE_CUBIC : D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
            frameprof::note(frameprof::Counter::DrawCommands);
            modern->DrawBitmap(nativeFrame_.Get(),&destination,1,filter,nullptr,nullptr);
            modern=nullptr;
        };
        if (overlayOnly_||blackBackdrop_) drawingTarget_->Clear(D2D1::ColorF(0, 0, 0));
        if (overlay.draw) overlay.draw(overlay.data, drawingTarget_.Get(), drawWidth, drawHeight);
        drawingTarget_->SetAntialiasMode(antialias_ ? D2D1_ANTIALIAS_MODE_PER_PRIMITIVE : D2D1_ANTIALIAS_MODE_ALIASED);
        if (hybridFrame_&&!scale) {
            drawingTarget_->Clear(D2D1::ColorF(0,0,0));
            const auto area=bgaViewport_.right>bgaViewport_.left&&bgaViewport_.bottom>bgaViewport_.top?D2D1::RectF(float(bgaViewport_.left),float(bgaViewport_.top),float(bgaViewport_.right),float(bgaViewport_.bottom)):D2D1::RectF(0,0,float(width_),float(height_));
            // Drawing dimmer over the black clear equals darkening afterwards, without a second blend pass.
            // A layer still needs the fill: dimming it and its backdrop separately gives other pixels.
            const float brightness = hybridLayer_ ? 1.0f : 1.0f - hybridDarkness_;
            const bool background = (videoActive_ && videoBitmap_) || (hybridSource_ && sourceBackdrop_) || hybridBackdrop_;
            if (background && !frameprof::draws(Content::Bga)) {} // left out by the profiler's switch
            else if (videoActive_ && videoBitmap_) drawingTarget_->DrawBitmap(videoBitmap_.Get(), area, brightness, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            else if (hybridSource_ && sourceBackdrop_) drawingTarget_->DrawBitmap(sourceBackdrop_.Get(), area, brightness, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            else if (hybridBackdrop_) drawingTarget_->DrawBitmap(hybridBackdrop_.Get(), area, brightness, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            brush_->SetColor(D2D1::ColorF(0, 0, 0));
            if (hybridLayer_ && frameprof::draws(Content::Bga)) {
                drawingTarget_->DrawBitmap(hybridLayer_.Get(),area);
                if (hybridDarkness_ > 0) {
                    brush_->SetOpacity(hybridDarkness_);
                    drawingTarget_->FillRectangle(area, brush_.Get()); // outside it is already black
                }
            }
            // CPU regions that cover the lane (one, or stacked parts) are opaque, on top and already shaded.
            const RECT screen{0, 0, width_, height_};
            RECT shown{};
            bool laneHidden = false;
            if (IntersectRect(&shown, &hybridLane_, &screen)) {
                LONG covered = shown.top;
                for (const auto& region : hybridRegions_)
                    if (region.bitmap && region.rect.left <= shown.left && region.rect.right >= shown.right &&
                        region.rect.top <= covered) covered = std::max(covered, region.rect.bottom);
                laneHidden = covered >= shown.bottom;
            }
            if (hybridLaneOpacity_ > 0 && !laneHidden && frameprof::draws()) {
                brush_->SetOpacity(hybridLaneOpacity_);
                drawingTarget_->FillRectangle(D2D1::RectF(float(hybridLane_.left), float(hybridLane_.top),
                    float(hybridLane_.right), float(hybridLane_.bottom)), brush_.Get());
            }
            brush_->SetOpacity(1);
            for (const auto& region : hybridRegions_) if (frameprof::draws()) drawingTarget_->DrawBitmap(region.bitmap.Get(),
                D2D1::RectF(static_cast<float>(region.rect.left), static_cast<float>(region.rect.top),
                    static_cast<float>(region.rect.right), static_cast<float>(region.rect.bottom)), 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        if(frameOverlay_&&!underlayCount_)frameOverlay_(drawingTarget_.Get(),drawWidth,drawHeight);
        // Keep the LR2 playfield in authored coordinates. Rasterize notes and
        // layers above them into the output so covers and blends see the notes.
        bool playClip=false;
        D2D1_MATRIX_3X2_F playPrevious{};
        if(drawsPlayLayersAtOutput()) {
            finishUpscale();
            drawingTarget_->GetTransform(&playPrevious);
            drawingTarget_->SetTransform(D2D1::Matrix3x2F::Scale(scale->outputWidth/drawWidth,scale->outputHeight/drawHeight)*
                D2D1::Matrix3x2F::Translation(scale->x,scale->y));
            drawingTarget_->PushAxisAlignedClip(D2D1::RectF(0,0,float(drawWidth),float(drawHeight)),D2D1_ANTIALIAS_MODE_ALIASED);
            playClip=true;
            if(outputPlayOverlay_)outputPlayOverlay_(drawingTarget_.Get(),drawWidth,drawHeight);
        }
        const auto finishPlayLayers=[&] {
            if(!playClip)return;
            drawingTarget_->PopAxisAlignedClip();
            drawingTarget_->SetTransform(playPrevious);
            playClip=false;
        };
        for (std::size_t i=0;i<rectangles_.size();++i) {
            if(frameOverlay_&&underlayCount_&&i==underlayCount_)frameOverlay_(drawingTarget_.Get(),drawWidth,drawHeight);
            if(frameForeground_&&foregroundBoundary_==i)frameForeground_(drawingTarget_.Get(),drawWidth,drawHeight);
            if(outputOverlayBoundary_==i) {
                finishPlayLayers();
                finishUpscale();
            }
            const auto& rect=rectangles_[i];
            if(rect.sprite&&rect.source&&!rect.mask&&rect.opacity==1&&noteBatch_.available()) {
                std::array<soluthm::skin::BatchedSprite,64> sprites;
                std::size_t count=0;
                for(auto next=i;next<rectangles_.size()&&count<sprites.size();++next) {
                    if(next!=i&&(outputOverlayBoundary_==next||foregroundBoundary_==next||underlayCount_==next))break;
                    const auto& sprite=rectangles_[next];
                    if(sprite.sprite.Get()!=rect.sprite.Get()||!sprite.source||sprite.mask||sprite.opacity!=1||
                       sprite.linearSource!=rect.linearSource||sprite.clipped!=rect.clipped||
                       (rect.clipped&&std::memcmp(&sprite.clip,&rect.clip,sizeof(rect.clip))!=0))break;
                    const auto& src=*sprite.source;
                    sprites[count++]={sprite.bounds,D2D1::RectU(UINT32(src.left),UINT32(src.top),UINT32(src.right),UINT32(src.bottom))};
                }
                if(count>1) {
                    if(!frameprof::draws()){i+=count-1;continue;}
                    if(rect.clipped)drawingTarget_->PushAxisAlignedClip(rect.clip,D2D1_ANTIALIAS_MODE_ALIASED);
                    const bool drawn=noteBatch_.draw(rect.sprite.Get(),{sprites.data(),count},
                        rect.linearSource?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
                    if(rect.clipped)drawingTarget_->PopAxisAlignedClip();
                    if(drawn){i+=count-1;continue;}
                }
            }
            if(!frameprof::draws())continue;
            if(rect.clipped)drawingTarget_->PushAxisAlignedClip(rect.clip,D2D1_ANTIALIAS_MODE_ALIASED);
            if (rect.sprite) {
                if(rect.mask) {
                    brush_->SetColor(D2D1::ColorF(GetRValue(rect.color)/255.f,GetGValue(rect.color)/255.f,GetBValue(rect.color)/255.f));brush_->SetOpacity(rect.opacity);
                    const auto aa=drawingTarget_->GetAntialiasMode();drawingTarget_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
                    drawingTarget_->FillOpacityMask(rect.sprite.Get(),brush_.Get(),D2D1_OPACITY_MASK_CONTENT_GRAPHICS,&rect.bounds,nullptr);
                    drawingTarget_->SetAntialiasMode(aa);brush_->SetOpacity(1);
                }else drawingTarget_->DrawBitmap(rect.sprite.Get(), &rect.bounds, rect.opacity,
                    rect.source&&!rect.linearSource?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                    rect.source?&*rect.source:nullptr);
                if(rect.clipped)drawingTarget_->PopAxisAlignedClip();
                continue;
            }
            brush_->SetColor(D2D1::ColorF(GetRValue(rect.color) / 255.0f,
                GetGValue(rect.color) / 255.0f, GetBValue(rect.color) / 255.0f));
            brush_->SetOpacity(rect.opacity);
            drawingTarget_->FillRectangle(rect.bounds, brush_.Get());
            brush_->SetOpacity(1.0f);
            if(rect.clipped)drawingTarget_->PopAxisAlignedClip();
        }
        if(frameOverlay_&&underlayCount_&&underlayCount_>=rectangles_.size())frameOverlay_(drawingTarget_.Get(),drawWidth,drawHeight);
        if(frameForeground_&&(!foregroundBoundary_||*foregroundBoundary_>=rectangles_.size()))
            frameForeground_(drawingTarget_.Get(),drawWidth,drawHeight);
        finishPlayLayers();
        finishUpscale();
        HRESULT uploaded = S_OK;
        if (foreground && fw > 0 && fh > 0 && frameprof::draws()) {
            frameprof::noteUpload(uint64_t(fw) * fh * 4);
            if (!overlay_ || fw != overlayWidth_ || fh != overlayHeight_) {
                overlay_.Reset();
                uploaded = drawingTarget_->CreateBitmap(D2D1::SizeU(fw, fh), foreground, fw * 4,
                    D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &overlay_);
                if (SUCCEEDED(uploaded)) { overlayWidth_ = fw; overlayHeight_ = fh; }
            } else uploaded = overlay_->CopyFromMemory(nullptr, foreground, fw * 4);
            if (SUCCEEDED(uploaded)) drawingTarget_->DrawBitmap(overlay_.Get(),
                D2D1::RectF(static_cast<float>(foregroundX), 0, static_cast<float>(foregroundX + fw), static_cast<float>(fh)),
                1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        if(frameIntro_)frameIntro_(drawingTarget_.Get(),width_,height_); // Above the full-frame CPU foreground too.
        HRESULT drawn;{HUD_SCOPE(D2DEnd);FRAME_STAGE(Composition);drawn = drawingTarget_->EndDraw();}
        gpuTimer_.mark(context_.Get(), frameprof::GpuSpan::Draw);
        if (direct) direct->SetTarget(frameTarget.Get()); // drops the context's hold on the back buffer
        return SUCCEEDED(nativeDraw) && SUCCEEDED(uploaded) && SUCCEEDED(drawn);
    }
};
