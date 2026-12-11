#pragma once
#include <d2d1.h>
#include <cstring>

namespace soluthm::skin {
// Tracks the transform inside one draw pass. Local effects may change it and
// restore it before returning to the pass.
class DrawTransform {
public:
    DrawTransform(ID2D1RenderTarget& target, const D2D1_MATRIX_3X2_F& current)
        : target_(target), current_(current) {}

    void set(const D2D1_MATRIX_3X2_F& matrix) {
        if (std::memcmp(&current_, &matrix, sizeof(matrix)) == 0) return;
        target_.SetTransform(matrix);
        current_ = matrix;
    }

private:
    ID2D1RenderTarget& target_;
    D2D1_MATRIX_3X2_F current_;
};
}
