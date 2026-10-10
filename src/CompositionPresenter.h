#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <wrl/client.h>

// Upload the existing BGRA raster to a composition swap chain.
class CompositionPresenter {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<IDXGISwapChain1> swap_;
    Ptr<IDCompositionDevice> composition_;
    Ptr<IDCompositionTarget> target_;
    Ptr<IDCompositionVisual> visual_;
    int width_{}, height_{};
public:
    void reset() {
        if (target_) { target_->SetRoot(nullptr); composition_->Commit(); }
        visual_.Reset(); target_.Reset(); composition_.Reset(); swap_.Reset();
        context_.Reset(); device_.Reset(); width_ = height_ = 0;
    }
    bool present(HWND window, const void* pixels, int width, int height) {
        if (!pixels || width <= 0 || height <= 0) return false;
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
        }
        Ptr<ID3D11Texture2D> buffer;
        if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&buffer)))) { reset(); return false; }
        context_->UpdateSubresource(buffer.Get(), 0, nullptr, pixels, width * 4, 0);
        if (FAILED(swap_->Present(0, 0))) { reset(); return false; }
        return true;
    }
};
