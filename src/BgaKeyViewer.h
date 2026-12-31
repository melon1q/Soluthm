#pragma once
#include "LaneLayout.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <string>

inline void drawBgaKeyViewer(HDC dc, RECT area, const LaneLayout& layout, const std::array<bool, LaneLayout::maxLanes>& pressedKeys, HFONT font) {
    const int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0) return;
    const int rows = layout.keyboard || layout.players == 2 ? 2 : 1;
    const int perRow = layout.keyboard ? 14 : layout.players == 2 ? 8 : layout.laneCount();
    if (width < perRow || height < rows) return;
    const int gap = std::min({std::max(1, width / 120), (width - perRow) / (perRow + 1), (height - rows) / (rows + 1)});
    const int cell = std::max(1, (width - gap * (perRow + 1)) / perRow);
    const int cellHeight = std::max(1, std::min(cell * 2, (height - gap * (rows + 1)) / rows));
    const int startY = area.top + (height - rows * cellHeight - (rows - 1) * gap) / 2;
    const int saved = SaveDC(dc);
    if (!saved) return;
    IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    int position = 0;
    for (int row = 0; row < rows; ++row) {
        const int end = std::min(layout.laneCount(), (row + 1) * perRow);
        int count = 0;
        for (int i = position; i < end; ++i) if (layout.width(layout.laneAt(i)) > 0) ++count;
        int x = area.left + (width - count * cell - std::max(0, count - 1) * gap) / 2;
        const int y = startY + row * (cellHeight + gap);
        for (; position < end; ++position) {
            const int lane = layout.laneAt(position);
            if (layout.width(lane) <= 0) continue;
            const bool pressed = pressedKeys[lane];
            RECT key{x, y, x + cell, y + cellHeight};
            const bool scratch = layout.keyboard ? lane >= 24 : !layout.popn && !layout.scratchless && lane % 8 == 0;
            SetDCBrushColor(dc, pressed ? RGB(73, 202, 255) : scratch ? RGB(70, 45, 52) : RGB(34, 45, 62));
            FillRect(dc, &key, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            if (cell >= 13 && cellHeight >= 12) {
                const auto label = scratch ? std::wstring(L"S") : std::to_wstring(layout.keyboard ? lane + 1 : layout.popn || layout.scratchless ? lane + 1 : lane % 8);
                SetTextColor(dc, pressed ? RGB(5, 18, 30) : RGB(232, 241, 250));
                DrawTextW(dc, label.c_str(), static_cast<int>(label.size()), &key, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            x += cell + gap;
        }
    }
    RestoreDC(dc, saved);
}
