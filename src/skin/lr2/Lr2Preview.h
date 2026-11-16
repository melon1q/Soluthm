#pragma once
#include "Lr2ImageModel.h"
#include <memory>

struct ID2D1DeviceContext;
struct ID2D1Bitmap;

namespace sevenmania::skin::lr2 {
struct PlayLane { int left{}, right{}, noteBottom{}, noteHeight{}; };
struct NoteSprite { ID2D1Bitmap* bitmap{}; float x{}, y{}, width{}, height{}; };
class PreviewScene {
public:
    PreviewScene();
    ~PreviewScene();
    bool load(const Document& document, std::vector<Diagnostic>& diagnostics, bool play=false);
    bool prepare(ID2D1DeviceContext* target);
    void releaseDevice();
    void draw(ID2D1DeviceContext* target, double milliseconds, int width, int height) const;
    std::size_t imageCount() const noexcept;
    std::size_t layerCount() const noexcept;
    std::optional<std::array<PlayLane,8>> playLanes(int width,int height) const noexcept;
    NoteSprite noteSprite(int lane,double milliseconds,PlayNotePart part=PlayNotePart::Tap,
                          double heldMilliseconds=-1) const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

int runPreview(const std::filesystem::path& file, unsigned designWidth=0, unsigned designHeight=0);
}
