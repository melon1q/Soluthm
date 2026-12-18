#pragma once

#include "BgaVideoResolution.h"
#include "Lr2HybridUpscale.h"
#include <cstring>
#include <vector>

// Runs on the video worker. Readback keeps the result usable by every BGA
// compositor, including CPU-only compositing of transparent video layers.
class BgaFsr1Upscaler {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11Texture2D> input_, output_, sharpened_, readback_;
    Lr2HybridUpscale easu_{Lr2HybridUpscale::Pass::Easu}, rcas_{Lr2HybridUpscale::Pass::Rcas};
    int sharpening_;
    D3D_DRIVER_TYPE driver_;
    bool failed_{};

    bool prepare(bms::VideoFrameSize source, bms::VideoFrameSize target) {
#if BMS_HAS_LR2_HYBRID
        // Up to three output-sized textures can coexist per video worker.
        constexpr uint64_t maxOutputBytes = 64ull * 1024 * 1024;
        if (uint64_t(target.width) * target.height * sizeof(uint32_t) > maxOutputBytes) return false;
        if (FAILED(D3D11CreateDevice(nullptr, driver_, nullptr, 0, nullptr, 0,
                                     D3D11_SDK_VERSION, &device_, nullptr, &context_))) return false;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = source.width;
        desc.Height = source.height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device_->CreateTexture2D(&desc, nullptr, &input_))) return false;
        desc.Width = target.width;
        desc.Height = target.height;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | (sharpening_ ? D3D11_BIND_SHADER_RESOURCE : 0);
        if (FAILED(device_->CreateTexture2D(&desc, nullptr, &output_))) return false;
        if (sharpening_) {
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            if (FAILED(device_->CreateTexture2D(&desc, nullptr, &sharpened_)) ||
                !rcas_.prepare(device_.Get(), output_.Get(), sharpened_.Get())) {
                rcas_ = Lr2HybridUpscale{Lr2HybridUpscale::Pass::Rcas};
                sharpened_.Reset();
            }
        }
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        return SUCCEEDED(device_->CreateTexture2D(&desc, nullptr, &readback_)) &&
               easu_.prepare(device_.Get(), input_.Get(), output_.Get());
#else
        (void)source;
        (void)target;
        return false;
#endif
    }

    bool disable() {
        failed_ = true;
        easu_ = Lr2HybridUpscale{Lr2HybridUpscale::Pass::Easu};
        rcas_ = Lr2HybridUpscale{Lr2HybridUpscale::Pass::Rcas};
        sharpened_.Reset();
        readback_.Reset();
        output_.Reset();
        input_.Reset();
        context_.Reset();
        device_.Reset();
        return false;
    }

public:
    explicit BgaFsr1Upscaler(int sharpening = 0, D3D_DRIVER_TYPE driver = D3D_DRIVER_TYPE_HARDWARE)
        : sharpening_(std::clamp(sharpening, 0, bms::bgaSharpeningMax)), driver_(driver) {}

    // Sizes stay fixed for the lifetime of the worker's video stream.
    bool scale(bms::VideoFrameSize source, bms::VideoFrameSize target,
               const std::vector<uint32_t>& pixels, std::vector<uint32_t>& result) {
        if (failed_ || source.width <= 0 || source.height <= 0 || target.width < source.width ||
            target.height < source.height || pixels.size() < uint64_t(source.width) * source.height) return false;
        if (!readback_ && !prepare(source, target)) return disable();

        const UINT inputPitch = static_cast<UINT>(source.width * sizeof(uint32_t));
        const size_t outputPitch = size_t(target.width) * sizeof(uint32_t);
        result.resize(size_t(target.width) * target.height);
        context_->UpdateSubresource(input_.Get(), 0, nullptr, pixels.data(), inputPitch, 0);
        easu_.draw(context_.Get(), {soluthm::skin::lr2::UpscaleFilter::Hybrid, source.width, source.height,
                                   0, 0, float(target.width), float(target.height)});
        if (sharpened_) {
            // RCAS uses attenuation stops. Zero stops is the strongest setting.
            rcas_.draw(context_.Get(), {soluthm::skin::lr2::UpscaleFilter::Hybrid, target.width, target.height,
                                       0, 0, float(target.width), float(target.height)}, float(bms::bgaSharpeningMax - sharpening_));
        }
        context_->CopyResource(readback_.Get(), sharpened_ ? sharpened_.Get() : output_.Get());

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(readback_.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return disable();
        const auto* input = static_cast<const uint8_t*>(mapped.pData);
        for (int y = 0; y < target.height; ++y)
            std::memcpy(result.data() + size_t(y) * target.width, input + size_t(y) * mapped.RowPitch, outputPitch);
        context_->Unmap(readback_.Get(), 0);
        return true;
    }
};
