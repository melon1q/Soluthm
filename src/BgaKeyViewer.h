#pragma once
#include "LaneLayout.h"
#include "KeyLaneMap.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

class BgaKeyCounter {
public:
    using Counts = std::array<uint64_t, LaneLayout::maxLanes>;
    void press(bms::ChartMode mode, int lane) noexcept {
        if (bms::keyProfileSlot(mode, lane) < 0) return;
        auto& count = counts_[bms::keyProfileIndex(mode)][lane];
        if (count < (std::numeric_limits<uint64_t>::max)()) ++count;
    }
    const Counts& counts(bms::ChartMode mode) const noexcept { return counts_[bms::keyProfileIndex(mode)]; }
    void transition(bool retain) noexcept { if (!retain) counts_ = {}; }
private:
    std::array<Counts, bms::KeyProfiles::profileCount> counts_{};
};

struct BgaViewerKey {
    RECT rect{};
    int lane{};
    bool scratch{};
    bool upper{};
};
struct BgaViewerLayout {
    std::array<BgaViewerKey, LaneLayout::maxLanes> keys{};
    int count{};
};

inline BgaViewerLayout bgaViewerLayout(RECT area, const LaneLayout& layout, bool scratchRight) {
    BgaViewerLayout result;
    const int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0) return result;
    const int groups = layout.keyboard || layout.players == 2 ? 2 : 1;
    const int keys = layout.keyboard ? 12 : layout.popn ? 9 : layout.keys;
    const bool scratch = layout.keyboard || (!layout.popn && !layout.scratchless);
    const int horizontalUnits = keys + 1 + (scratch ? 3 : 0);
    const int verticalUnits = 4 * groups + groups - 1;
    const int margin = std::min(width, height) / 24;
    const int unit = std::min((width - 2 * margin) / horizontalUnits, (height - 2 * margin) / verticalUnits);
    if (unit <= 0) return result;
    const int gap = std::max(1, unit / 8);
    const int button = std::max(1, 2 * unit - gap);
    const int diameter = std::max(1, 3 * unit - gap);
    const int left = area.left + (width - horizontalUnits * unit) / 2;
    const int top = area.top + (height - verticalUnits * unit) / 2;
    for (int group = 0; group < groups; ++group) {
        const bool right = layout.keyboard ? false : layout.players == 2 ? group == 1 : scratchRight;
        const int y = top + group * 5 * unit;
        const int keyLeft = left + (scratch && !right ? 3 * unit : 0);
        for (int i = 0; i < keys; ++i) {
            const int lane = layout.keyboard ? group * 12 + i : scratch ? group * 8 + i + 1 : i;
            const bool upper = i % 2 != 0;
            const int x = keyLeft + i * unit;
            const int keyY = y + (upper ? 0 : 2 * unit);
            result.keys[result.count++] = {{x,keyY,x+button,keyY+button},lane,false,upper};
        }
        if (scratch) {
            const int lane = layout.keyboard ? 24 + group : group * 8;
            const int x = right ? left + (keys + 1) * unit : left;
            const int scratchY = y + (4 * unit - diameter) / 2;
            result.keys[result.count++] = {{x,scratchY,x+diameter,scratchY+diameter},lane,true,false};
        }
    }
    return result;
}

inline void drawBgaViewerText(HDC dc, RECT rect, const std::wstring& text) {
    const int length = static_cast<int>(text.size());
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width < 3 || height < 3) return;
    SIZE size{};
    if (GetTextExtentPoint32W(dc, text.c_str(), length, &size) && size.cx > 0 && size.cy > 0 &&
        (size.cx > width || size.cy > height)) {
        const float scale = std::min(float(width) / size.cx, float(height) / size.cy);
        const int saved = SaveDC(dc);
        if (saved) {
            const XFORM transform{scale,0,0,scale,rect.left+(width-size.cx*scale)/2,rect.top+(height-size.cy*scale)/2};
            const bool transformed = SetGraphicsMode(dc, GM_ADVANCED) && SetWorldTransform(dc, &transform);
            if (transformed) {
                SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
                TextOutW(dc, 0, 0, text.c_str(), length);
            }
            RestoreDC(dc, saved);
            if (transformed) return;
        }
    }
    DrawTextW(dc,text.c_str(),length,&rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
}

inline void drawBgaKeyViewer(HDC dc, RECT area, const LaneLayout& layout, bool scratchRight,
    const std::array<bool, LaneLayout::maxLanes>& pressedKeys, const BgaKeyCounter::Counts& counts, HFONT font) {
    const auto geometry = bgaViewerLayout(area, layout, scratchRight);
    const int saved = SaveDC(dc);
    if (!saved) return;
    IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
    if (font) SelectObject(dc, font);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetBkMode(dc, TRANSPARENT);
    for (int i = 0; i < geometry.count; ++i) {
        const auto& key = geometry.keys[i];
        const bool pressed = pressedKeys[key.lane];
        const auto r = key.rect;
        const int width = r.right - r.left, height = r.bottom - r.top;
        const COLORREF idle = key.scratch ? RGB(65, 76, 94) : key.upper ? RGB(40, 53, 71) : RGB(226, 232, 240);
        SetDCBrushColor(dc, pressed ? RGB(73, 202, 255) : idle);
        if (key.scratch) Ellipse(dc, r.left, r.top, r.right, r.bottom);
        else RoundRect(dc, r.left, r.top, r.right, r.bottom, std::max(2,width/5), std::max(2,height/5));
        if (width < 12 || height < 12) continue;
        const auto label = key.scratch ? std::wstring(L"S") : std::to_wstring(layout.keyboard || layout.popn || layout.scratchless ? key.lane + 1 : key.lane % 8);
        const auto count = std::to_wstring(counts[key.lane]);
        SetTextColor(dc, pressed || (!key.scratch && !key.upper) ? RGB(10, 24, 39) : RGB(234, 241, 250));
        const int inset=key.scratch?std::max(2,width/6):2;
        const RECT labelRect{r.left+inset,r.top+1,r.right-inset,r.top+height/2};
        const RECT countRect{r.left+inset,r.top+height/2,r.right-inset,r.bottom-1};
        drawBgaViewerText(dc,labelRect,label);
        drawBgaViewerText(dc,countRect,count);
    }
    RestoreDC(dc, saved);
}
