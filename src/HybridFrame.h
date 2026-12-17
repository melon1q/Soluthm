#pragma once
#include <windows.h>
#include <algorithm>
#include <vector>

#ifdef BMS_HYBRID_RENDERER
inline constexpr bool hybridRendererEnabled = true;
#else
inline constexpr bool hybridRendererEnabled = false;
#endif

// CPU updates the gear and small HUD areas; the GPU retains the full backdrop.
inline void hybridCpuRegions(std::vector<RECT>& result,int width,int height,int gearX,int gearWidth,
    bool leftHud=true,bool rightHud=true) {
    result.clear();
    for (RECT rect : {RECT{gearX, 0, gearX + gearWidth, height},
        RECT{0, std::max(0, height - 96), leftHud ? std::min(width, 420) : 0, height},
        RECT{std::max(0, width - 450), 0, width, rightHud ? std::min(height, 200) : 0}}) {
        rect.left = std::clamp<LONG>(rect.left, 0, width); rect.right = std::clamp<LONG>(rect.right, 0, width);
        rect.top = std::clamp<LONG>(rect.top, 0, height); rect.bottom = std::clamp<LONG>(rect.bottom, 0, height);
        if(rect.left>=rect.right||rect.top>=rect.bottom)continue;
        // Both rectangles would upload the same CPU pixels in the overlap.
        const auto contains=[&](const RECT& drawn){
            return drawn.left<=rect.left&&drawn.top<=rect.top&&drawn.right>=rect.right&&drawn.bottom>=rect.bottom;
        };
        if(std::none_of(result.begin(),result.end(),contains))result.push_back(rect);
    }
}
