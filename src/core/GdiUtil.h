#pragma once
// GdiUtil.h - small GDI helpers shared by the widgets.

#include "Common.h"

namespace nw::gdi {

inline void FillSolidRect(HDC dc, const RECT& rc, COLORREF color) {
    HBRUSH brush = ::CreateSolidBrush(color);
    if (brush) {
        ::FillRect(dc, &rc, brush);
        ::DeleteObject(brush);
    }
}

inline SIZE MeasureText(HDC dc, std::wstring_view text, HFONT font) {
    SIZE size{0, 0};
    if (!font || !dc) return size;
    HGDIOBJ old = ::SelectObject(dc, font);
    ::GetTextExtentPoint32W(dc, text.data(), static_cast<int>(text.size()), &size);
    ::SelectObject(dc, old);
    return size;
}

inline void DrawTextLine(HDC dc, std::wstring_view text, const RECT& rc, HFONT font, COLORREF color,
                         UINT format) {
    if (!font) return;
    HGDIOBJ oldFont = ::SelectObject(dc, font);
    const int oldMode = ::SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = ::SetTextColor(dc, color);
    RECT r = rc;
    ::DrawTextW(dc, text.data(), static_cast<int>(text.size()), &r, format | DT_NOPREFIX);
    ::SetTextColor(dc, oldColor);
    ::SetBkMode(dc, oldMode);
    ::SelectObject(dc, oldFont);
}

inline HFONT CreateUiFont(int pixelHeight, int weight, const wchar_t* family) {
    return ::CreateFontW(-pixelHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, family);
}

}  // namespace nw::gdi
