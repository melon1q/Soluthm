#pragma once
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <d2d1.h>
#include <vector>
#include <algorithm>
#include <cstdint>

// Hardware composition: CPU backdrop, GPU note rectangles, premultiplied HUD.
class CompositionPresenter {
    friend struct GpuTestAccess;
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11Texture2D> frame_;
    Ptr<IDXGISwapChain1> swap_;
    Ptr<IDCompositionDevice> composition_;
    Ptr<IDCompositionTarget> target_;
    Ptr<IDCompositionVisual> visual_;
    Ptr<ID2D1Factory> drawingFactory_;
    Ptr<ID2D1RenderTarget> drawingTarget_;
    Ptr<ID2D1SolidColorBrush> brush_;
    Ptr<ID2D1Bitmap> overlay_;
    Ptr<ID2D1Bitmap> deck_;
    int deckWidth_{}, deckHeight_{};
    bool frameFailed_{};
    struct Rectangle { D2D1_RECT_F bounds; COLORREF color{}; Ptr<ID2D1Bitmap> sprite; float opacity = 1; };
    std::vector<Rectangle> rectangles_;
    struct CachedSprite { uint64_t id{}, used{}; Ptr<ID2D1Bitmap> bitmap; };
    std::vector<CachedSprite> sprites_;
    uint64_t spriteClock_{};
    HANDLE presentationReady_{};
    int overlayWidth_{}, overlayHeight_{};
    int width_{}, height_{};
public:
    void reset() {
        if (target_) { target_->SetRoot(nullptr); composition_->Commit(); }
        if (presentationReady_) { CloseHandle(presentationReady_); presentationReady_ = nullptr; }
        rectangles_.clear(); sprites_.clear(); frame_.Reset();
        overlay_.Reset(); deck_.Reset(); deckWidth_ = deckHeight_ = 0;
        brush_.Reset(); drawingTarget_.Reset(); drawingFactory_.Reset();
        rectangles_.clear(); overlayWidth_ = overlayHeight_ = 0;
        visual_.Reset(); target_.Reset(); composition_.Reset(); swap_.Reset();
        context_.Reset(); device_.Reset(); width_ = height_ = 0;
    }
    bool prepare(HWND window, int width, int height) {
        if (width <= 0 || height <= 0) return false;
        if (!swap_ || width != width_ || height != height_) {
            reset();
            HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                &device_, nullptr, &context_);
            Ptr<IDXGIDevice> dxgi; Ptr<IDXGIAdapter> adapter; Ptr<IDXGIFactory2> factory;
            if (FAILED(hr) || FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
                FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) { reset(); return false; }
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Width = width; desc.Height = height; desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2; desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
            if (FAILED(factory->CreateSwapChainForComposition(device_.Get(), &desc, nullptr, &swap_)) ||
                FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition_))) ||
                FAILED(composition_->CreateTargetForHwnd(window, TRUE, &target_)) ||
                FAILED(composition_->CreateVisual(&visual_)) || FAILED(visual_->SetContent(swap_.Get())) ||
                FAILED(target_->SetRoot(visual_.Get())) || FAILED(composition_->Commit())) { reset(); return false; }
            width_ = width; height_ = height;
            Ptr<IDXGISwapChain2> latencySwap;
            if (FAILED(swap_.As(&latencySwap)) || FAILED(latencySwap->SetMaximumFrameLatency(1)) ||
                !(presentationReady_ = latencySwap->GetFrameLatencyWaitableObject())) { reset(); return false; }
            // Draw into our own texture, which the compositor never holds. Updating a
            // displayed backbuffer can otherwise stall even when Present uses interval 0.
            D3D11_TEXTURE2D_DESC texture{};
            texture.Width = width; texture.Height = height; texture.MipLevels = 1; texture.ArraySize = 1;
            texture.Format = desc.Format; texture.SampleDesc.Count = 1;
            texture.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            Ptr<IDXGISurface> surface;
            if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, drawingFactory_.GetAddressOf())) ||
                FAILED(device_->CreateTexture2D(&texture, nullptr, &frame_)) || FAILED(frame_.As(&surface)) ||
                FAILED(drawingFactory_->CreateDxgiSurfaceRenderTarget(surface.Get(),
                    D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96), &drawingTarget_)) ||
                FAILED(drawingTarget_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) { reset(); return false; }
        }
        rectangles_.clear();
        frameFailed_ = false;
        return true;
    }
    void rectangle(float left, float top, float right, float bottom, COLORREF color, float opacity = 1.0f) {
        if (left < right && top < bottom) rectangles_.push_back({{left, top, right, bottom}, color, {}, std::clamp(opacity, 0.0f, 1.0f)});
    }
    bool sprite(const uint32_t* pixels, int width, int height, int left, int top, int drawWidth, int drawHeight,
        uint64_t id, float opacity = 1, bool premultiplied = true) {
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
            if (FAILED(drawingTarget_->CreateBitmap(D2D1::SizeU(width, height), pixels, width * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &entry.bitmap))) { frameFailed_ = true; return false; }
            if (sprites_.size() >= 32) sprites_.erase(std::min_element(sprites_.begin(), sprites_.end(),
                [](const auto& a, const auto& b) { return a.used < b.used; }));
            sprites_.push_back(std::move(entry)); found = std::prev(sprites_.end());
        }
        found->used = ++spriteClock_;
        rectangles_.push_back({D2D1::RectF(static_cast<float>(left), static_cast<float>(top),
            static_cast<float>(left + drawWidth), static_cast<float>(top + drawHeight)), 0, found->bitmap, opacity});
        return true;
    }
    void deck(const uint32_t* pixels, int width, int height, int stride, int left, int top) {
        if (width <= 0 || height <= 0) return;
        HRESULT uploaded;
        if (!deck_ || width != deckWidth_ || height != deckHeight_) {
            deck_.Reset();
            uploaded = drawingTarget_->CreateBitmap(D2D1::SizeU(width, height), pixels, stride * 4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &deck_);
            if (SUCCEEDED(uploaded)) { deckWidth_ = width; deckHeight_ = height; }
        } else uploaded = deck_->CopyFromMemory(nullptr, pixels, stride * 4);
        if (FAILED(uploaded)) { frameFailed_ = true; return; }
        rectangles_.push_back({D2D1::RectF(static_cast<float>(left), static_cast<float>(top),
            static_cast<float>(left + width), static_cast<float>(top + height)), 0, deck_, 1});
    }
    bool present(HWND window, const void* pixels, int width, int height,
        const uint32_t* foreground = nullptr, int fw = 0, int fh = 0, int foregroundX = 0) {
        if (!pixels || width <= 0 || height <= 0) return false;
        if ((!swap_ || width != width_ || height != height_) && !prepare(window, width, height)) return false;
        if (frameFailed_) { reset(); return false; }
        if (!drawFrame(pixels, width, foreground, fw, fh, foregroundX)) { reset(); return false; }
        // A full presentation queue is normal, not a lost device. Keep drawing the
        // newest frame and submit only when there is room; never wait for a refresh.
        const DWORD ready = WaitForSingleObject(presentationReady_, 0);
        if (ready == WAIT_TIMEOUT) return true;
        if (ready != WAIT_OBJECT_0) { reset(); return false; }
        Ptr<ID3D11Texture2D> buffer;
        if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&buffer)))) { reset(); return false; }
        context_->CopyResource(buffer.Get(), frame_.Get());
        const HRESULT shown = swap_->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
        if (shown != DXGI_ERROR_WAS_STILL_DRAWING && FAILED(shown)) { reset(); return false; }
        return true;
    }
private:
    bool drawFrame(const void* pixels, int width, const uint32_t* foreground, int fw, int fh, int foregroundX) {
        context_->UpdateSubresource(frame_.Get(), 0, nullptr, pixels, width * 4, 0);
        drawingTarget_->BeginDraw();
        for (const auto& rect : rectangles_) {
            if (rect.sprite) {
                drawingTarget_->DrawBitmap(rect.sprite.Get(), rect.bounds, rect.opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                continue;
            }
            brush_->SetColor(D2D1::ColorF(GetRValue(rect.color) / 255.0f,
                GetGValue(rect.color) / 255.0f, GetBValue(rect.color) / 255.0f));
            brush_->SetOpacity(rect.opacity);
            drawingTarget_->FillRectangle(rect.bounds, brush_.Get());
            brush_->SetOpacity(1.0f);
        }
        HRESULT uploaded = S_OK;
        if (foreground && fw > 0 && fh > 0) {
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
        const HRESULT drawn = drawingTarget_->EndDraw();
        return SUCCEEDED(uploaded) && SUCCEEDED(drawn);
    }
};
