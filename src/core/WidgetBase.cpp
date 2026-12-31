#include "WidgetBase.h"

namespace nw {

WidgetBase::~WidgetBase() {
    DestroyBuffers();
}

bool WidgetBase::Initialize(const WidgetInitContext& ctx) {
    hwnd_ = ctx.hwnd;
    hostWindow_ = ctx.hostWindow;
    id_ = ctx.id;
    requestSave_ = ctx.requestSave;
    return Resize(ctx.widthPx, ctx.heightPx, ctx.dpi);
}

bool WidgetBase::Resize(int widthPx, int heightPx, UINT dpi) {
    if (widthPx <= 0 || heightPx <= 0) return false;
    if (backDc_ && widthPx == w_ && heightPx == h_ && dpi == dpi_) return true;

    DestroyBuffers();
    w_ = widthPx;
    h_ = heightPx;
    dpi_ = dpi ? dpi : 96;

    // Let the widget rebuild fonts/layout metrics for the new geometry first, then
    // allocate the buffers and paint the static layer exactly once.
    OnLayout();
    if (!CreateBuffers()) return false;

    DrawBackground(bgDc_);
    RefreshAll();
    return true;
}

void WidgetBase::Start() {
    started_ = true;
    OnStart();
}

void WidgetBase::Shutdown() {
    if (hwnd_) DisarmTimer();
    OnShutdown();
    DestroyBuffers();
    started_ = false;
}

void WidgetBase::OnTimer(UINT_PTR timerId) {
    // Default: nothing. Concrete widgets override and re-arm their timer.
    (void)timerId;
}

void WidgetBase::OnSystemTimeChanged() {}

bool WidgetBase::OnPointerDown(POINT /*pt*/, bool /*rightButton*/) {
    return false;
}

void WidgetBase::OnPointerMove(POINT /*pt*/) {}

void WidgetBase::OnPointerUp(POINT /*pt*/) {}

bool WidgetBase::OnMouseWheel(int /*delta*/, POINT /*pt*/) {
    return false;
}

bool WidgetBase::OnContextMenu(POINT /*pt*/) {
    return false;
}

void WidgetBase::Paint(HDC hdc, const RECT& updateRect) {
    if (!backDc_ || !backBmp_) return;
    const int w = updateRect.right - updateRect.left;
    const int h = updateRect.bottom - updateRect.top;
    if (w <= 0 || h <= 0) return;
    ::BitBlt(hdc, updateRect.left, updateRect.top, w, h, backDc_, updateRect.left, updateRect.top,
             SRCCOPY);
}

void WidgetBase::Refresh() {
    if (!backDc_ || !bgDc_ || !hwnd_) return;
    RECT r = DynamicRect();
    r.left = std::clamp(r.left, 0L, static_cast<LONG>(w_));
    r.top = std::clamp(r.top, 0L, static_cast<LONG>(h_));
    r.right = std::clamp(r.right, 0L, static_cast<LONG>(w_));
    r.bottom = std::clamp(r.bottom, 0L, static_cast<LONG>(h_));
    if (r.right <= r.left || r.bottom <= r.top) return;

    ::BitBlt(backDc_, r.left, r.top, r.right - r.left, r.bottom - r.top, bgDc_, r.left, r.top,
             SRCCOPY);
    DrawDynamic(backDc_);
    ::InvalidateRect(hwnd_, &r, FALSE);
}

void WidgetBase::RefreshAll() {
    if (!backDc_ || !bgDc_ || !hwnd_) return;
    ::BitBlt(backDc_, 0, 0, w_, h_, bgDc_, 0, 0, SRCCOPY);
    DrawDynamic(backDc_);
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void WidgetBase::ArmTimer(UINT delayMs) {
    if (!hwnd_) return;
    if (delayMs == 0) delayMs = 50;
    ::SetTimer(hwnd_, kTimerId, delayMs, nullptr);
}

void WidgetBase::DisarmTimer() {
    if (hwnd_) ::KillTimer(hwnd_, kTimerId);
}

void WidgetBase::RequestSave() {
    if (requestSave_) requestSave_();
}

bool WidgetBase::CreateBuffers() {
    HDC screen = ::GetDC(nullptr);
    if (!screen) return false;

    backDc_ = ::CreateCompatibleDC(screen);
    bgDc_ = ::CreateCompatibleDC(screen);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w_;
    bi.bmiHeader.biHeight = -h_;  // top-down DIB
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    backBmp_ = ::CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bits = nullptr;
    bgBmp_ = ::CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ::ReleaseDC(nullptr, screen);

    if (!backDc_ || !bgDc_ || !backBmp_ || !bgBmp_) {
        DestroyBuffers();
        return false;
    }
    backOld_ = ::SelectObject(backDc_, backBmp_);
    bgOld_ = ::SelectObject(bgDc_, bgBmp_);
    return true;
}

void WidgetBase::DestroyBuffers() {
    if (backDc_ && backOld_) {
        ::SelectObject(backDc_, backOld_);
        backOld_ = nullptr;
    }
    if (bgDc_ && bgOld_) {
        ::SelectObject(bgDc_, bgOld_);
        bgOld_ = nullptr;
    }
    if (backBmp_) {
        ::DeleteObject(backBmp_);
        backBmp_ = nullptr;
    }
    if (bgBmp_) {
        ::DeleteObject(bgBmp_);
        bgBmp_ = nullptr;
    }
    if (backDc_) {
        ::DeleteDC(backDc_);
        backDc_ = nullptr;
    }
    if (bgDc_) {
        ::DeleteDC(bgDc_);
        bgDc_ = nullptr;
    }
}

}  // namespace nw
