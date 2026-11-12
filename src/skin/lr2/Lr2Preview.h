#pragma once
#include "Lr2Parser.h"
#include <memory>

struct ID2D1DeviceContext;

namespace sevenmania::skin::lr2 {
class PreviewScene {
public:
    PreviewScene();
    ~PreviewScene();
    bool load(const Document& document, std::vector<Diagnostic>& diagnostics);
    bool prepare(ID2D1DeviceContext* target);
    void releaseDevice();
    void draw(ID2D1DeviceContext* target, double milliseconds, int width, int height) const;
    std::size_t imageCount() const noexcept;
    std::size_t layerCount() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

int runPreview(const std::filesystem::path& file, unsigned designWidth=0, unsigned designHeight=0);
}
