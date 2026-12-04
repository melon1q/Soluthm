#pragma once
#include <d2d1_3.h>
#include <wrl/client.h>
#include <span>

namespace soluthm::skin {
struct BatchedSprite {
    D2D1_RECT_F destination;
    D2D1_RECT_U source;
};

// The caller supplies consecutive sprites using one bitmap, transform and clip.
class SpriteBatch {
public:
    void setTarget(ID2D1RenderTarget* target) noexcept {
        batch_.Reset();
        context_.Reset();
        if(target&&SUCCEEDED(target->QueryInterface(IID_PPV_ARGS(&context_))))
            context_->CreateSpriteBatch(&batch_);
    }

    bool available() const noexcept {return batch_!=nullptr;}

    bool draw(ID2D1Bitmap* bitmap,std::span<const BatchedSprite> sprites,
              D2D1_BITMAP_INTERPOLATION_MODE interpolation) const noexcept {
        if(!batch_||sprites.size()<2)return false;
        batch_->Clear();
        if(FAILED(batch_->AddSprites(static_cast<UINT32>(sprites.size()),&sprites.front().destination,
            &sprites.front().source,nullptr,nullptr,sizeof(BatchedSprite),sizeof(BatchedSprite))))return false;
        const auto antialias=context_->GetAntialiasMode();
        context_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        context_->DrawSpriteBatch(batch_.Get(),bitmap,interpolation,D2D1_SPRITE_OPTIONS_CLAMP_TO_SOURCE_RECTANGLE);
        context_->SetAntialiasMode(antialias);
        return true;
    }

private:
    Microsoft::WRL::ComPtr<ID2D1DeviceContext3> context_;
    Microsoft::WRL::ComPtr<ID2D1SpriteBatch> batch_;
};
}
