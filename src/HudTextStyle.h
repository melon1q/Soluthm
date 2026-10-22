#pragma once
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <string>

class EmbeddedHudFont {
    HANDLE handle_{};
public:
    EmbeddedHudFont() = default;
    EmbeddedHudFont(const EmbeddedHudFont&) = delete;
    EmbeddedHudFont& operator=(const EmbeddedHudFont&) = delete;
    ~EmbeddedHudFont() { reset(); }
    bool load(HMODULE module = GetModuleHandleW(nullptr)) {
        if (handle_) return true;
        const auto resource = FindResourceW(module, MAKEINTRESOURCEW(2001), RT_RCDATA);
        if (!resource) return false;
        const auto loaded = LoadResource(module, resource);
        auto* bytes = loaded ? LockResource(loaded) : nullptr;
        DWORD fonts{};
        if (bytes) handle_ = AddFontMemResourceEx(bytes, SizeofResource(module, resource), nullptr, &fonts);
        return handle_ && fonts;
    }
    void reset() { if (handle_) RemoveFontMemResourceEx(handle_); handle_ = nullptr; }
};

inline int hudRainbowPhase(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) {
    return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() / 20 % 12);
}
inline COLORREF hudRainbowColor(int phase, size_t letter) {
    const int hue = (phase * 30 + static_cast<int>(letter) * 65) % 360;
    const int segment = hue / 60, fraction = (hue % 60) * 255 / 60;
    const int high = phase % 2 ? 225 : 255, low = 32;
    const int rise = low + (high-low)*fraction/255, fall = high-(high-low)*fraction/255;
    switch (segment) {
    case 0: return RGB(high,rise,low); case 1: return RGB(fall,high,low);
    case 2: return RGB(low,high,rise); case 3: return RGB(low,fall,high);
    case 4: return RGB(rise,low,high); default: return RGB(high,low,fall);
    }
}
// Draw the outline once per cached sprite, not once per gameplay frame.
inline void drawHudTextBody(HDC dc, const std::wstring& text, RECT bounds, HFONT font, COLORREF color, int rainbowPhase = -1) {
    const int saved = SaveDC(dc);
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SIZE size{}; GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&size);
    const int x=(bounds.left+bounds.right-size.cx)/2, y=(bounds.top+bounds.bottom-size.cy)/2;
    auto stroke = [&](int width, COLORREF edge) {
        LOGBRUSH brush{BS_SOLID,edge,0};
        HPEN pen=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_JOIN_ROUND|PS_ENDCAP_ROUND,width,&brush,0,nullptr);
        const auto old=SelectObject(dc,pen);
        BeginPath(dc); TextOutW(dc,x,y,text.c_str(),static_cast<int>(text.size())); EndPath(dc); StrokePath(dc);
        SelectObject(dc,old); DeleteObject(pen);
    };
    stroke(12,RGB(0,0,0)); stroke(6,RGB(255,255,255));
    if (rainbowPhase < 0) {
        SetTextColor(dc,color); TextOutW(dc,x,y,text.c_str(),static_cast<int>(text.size()));
    } else {
        for(size_t i=0;i<text.size();++i) {
            SIZE prefix{}; if(i) GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(i),&prefix);
            SetTextColor(dc,hudRainbowColor(rainbowPhase,i)); TextOutW(dc,x+prefix.cx,y,text.c_str()+i,1);
        }
    }
    RestoreDC(dc,saved);
}
