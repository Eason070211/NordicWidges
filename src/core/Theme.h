#pragma once
// Theme.h - Scandinavian Editorial palette and shared card painting helpers.
//
// One restrained, warm neutral palette across every widget. No gradients, no
// glassmorphism, no shadows, no textures, no animation.

#include "Common.h"

namespace nw::theme {

// ---- Colour system (Scandinavian Editorial) --------------------------------
inline constexpr COLORREF kWarmWhite = RGB(0xF7, 0xF6, 0xF0);     // #F7F6F0 card surface
inline constexpr COLORREF kSoftIvory = RGB(0xF0, 0xEE, 0xE6);    // #F0EEE6 secondary surface
inline constexpr COLORREF kCharcoal = RGB(0x30, 0x32, 0x2F);     // #30322F primary text
inline constexpr COLORREF kMutedSage = RGB(0x92, 0x9B, 0x89);    // #929B89 accent
inline constexpr COLORREF kWarmGrey = RGB(0xA0, 0x9E, 0x94);     // #A09E94 muted text
inline constexpr COLORREF kSubtleBorder = RGB(0xE5, 0xE3, 0xDB); // #E5E3DB hairline border

// ---- Geometry ---------------------------------------------------------------
inline constexpr int kCornerRadiusDip = 15;  // 14-16 DIP range
inline constexpr int kWidgetGapDip = 10;     // target visual gap between cards (8-12 DIP)

inline constexpr int kWeightLight = 300;
inline constexpr int kWeightRegular = 400;
inline constexpr int kWeightMedium = 500;

inline int ScaleDip(int dip, UINT dpi) { return ::MulDiv(dip, static_cast<int>(dpi), 96); }

// Fills the whole target with the card colour and draws a 1px rounded hairline border.
// The rounded silhouette itself is enforced by the window region (see ApplyWindowRegion).
inline void PaintCardBackground(HDC dc, int width, int height, COLORREF fill, UINT dpi) {
    RECT r{0, 0, width, height};
    HBRUSH brush = ::CreateSolidBrush(fill);
    if (brush) {
        ::FillRect(dc, &r, brush);
        ::DeleteObject(brush);
    }

    const int radius = ScaleDip(kCornerRadiusDip, dpi) * 2;
    if (radius <= 0) {
        HBRUSH frameBrush = ::CreateSolidBrush(kSubtleBorder);
        if (frameBrush) {
            ::FrameRect(dc, &r, frameBrush);
            ::DeleteObject(frameBrush);
        }
        return;
    }

    HPEN pen = ::CreatePen(PS_SOLID, 1, kSubtleBorder);
    HGDIOBJ oldPen = ::SelectObject(dc, pen);
    HGDIOBJ oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
    ::RoundRect(dc, 0, 0, width, height, radius, radius);
    ::SelectObject(dc, oldBrush);
    ::SelectObject(dc, oldPen);
    ::DeleteObject(pen);
}

}  // namespace nw::theme
