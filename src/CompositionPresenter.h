#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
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
    Ptr<IDXGISwapChain1> swap_;
    Ptr<IDCompositionDevice> composition_;
    Ptr<IDCompositionTarget> target_;
    Ptr<IDCompositionVisual> visual_;
    Ptr<ID2D1Factory> drawingFactory_;
    Ptr<ID2D1RenderTarget> drawingTarget_;
    Ptr<ID2D1SolidColorBrush> brush_;
    Ptr<ID2D1Bitmap> overlay_;
    struct Rectangle { D2D1_RECT_F bounds; COLORREF color; };
    std::vector<Rectangle> rectangles_;
    int overlayWidth_{}, overlayHeight_{};
    int width_{}, height_{};
public:
    void reset() {
        if (target_) { target_->SetRoot(nullptr); composition_->Commit(); }
        overlay_.Reset(); brush_.Reset(); drawingTarget_.Reset(); drawingFactory_.Reset();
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
            if (FAILED(factory->CreateSwapChainForComposition(device_.Get(), &desc, nullptr, &swap_)) ||
                FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition_))) ||
                FAILED(composition_->CreateTargetForHwnd(window, TRUE, &target_)) ||
                FAILED(composition_->CreateVisual(&visual_)) || FAILED(visual_->SetContent(swap_.Get())) ||
                FAILED(target_->SetRoot(visual_.Get())) || FAILED(composition_->Commit())) { reset(); return false; }
            width_ = width; height_ = height;
            Ptr<IDXGISurface> surface;
            if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, drawingFactory_.GetAddressOf())) ||
                FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface))) ||
                FAILED(drawingFactory_->CreateDxgiSurfaceRenderTarget(surface.Get(),
                    D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96), &drawingTarget_)) ||
                FAILED(drawingTarget_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_))) { reset(); return false; }
        }
        rectangles_.clear();
        return true;
    }
    void rectangle(float left, float top, float right, float bottom, COLORREF color) {
        if (left < right && top < bottom) rectangles_.push_back({{left, top, right, bottom}, color});
    }
    bool present(HWND window, const void* pixels, int width, int height,
        const uint32_t* foreground = nullptr, int fw = 0, int fh = 0, int foregroundX = 0) {
        if (!pixels || width <= 0 || height <= 0) return false;
        if ((!swap_ || width != width_ || height != height_) && !prepare(window, width, height)) return false;
        if (!drawFrame(pixels, width, foreground, fw, fh, foregroundX)) { reset(); return false; }
        if (FAILED(swap_->Present(0, 0))) { reset(); return false; }
        return true;
    }
private:
    bool drawFrame(const void* pixels, int width, const uint32_t* foreground, int fw, int fh, int foregroundX) {
        Ptr<ID3D11Texture2D> buffer;
        if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&buffer)))) { reset(); return false; }
        context_->UpdateSubresource(buffer.Get(), 0, nullptr, pixels, width * 4, 0);
        drawingTarget_->BeginDraw();
        for (const auto& rect : rectangles_) {
            brush_->SetColor(D2D1::ColorF(GetRValue(rect.color) / 255.0f,
                GetGValue(rect.color) / 255.0f, GetBValue(rect.color) / 255.0f));
            drawingTarget_->FillRectangle(rect.bounds, brush_.Get());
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
