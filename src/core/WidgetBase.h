#pragma once
// WidgetBase.h - shared cached-backbuffer GDI renderer for all widgets.
//
// Rendering model (performance-first):
//   * bgDc_  : the static layer (card background + hairline border). Painted once per
//              size/DPI change and never again until the geometry changes.
//   * backDc_ : the composed frame. Dynamic content is drawn on top of a copy of the
//              static layer restricted to DynamicRect().
//   * Refresh() restores only DynamicRect() from bgDc_, redraws the dynamic content into
//              backDc_ and calls InvalidateRect() for that rectangle only.
//   * Paint() is a single BitBlt of the invalidated region from backDc_.
// No animation loop, no polling: updates happen only when the widget's own timer fires,
// after a user interaction, or when the system reports a clock/display change.

#include "Common.h"
#include "IWidget.h"

namespace nw {

class WidgetBase : public IWidget {
public:
    ~WidgetBase() override;

    void SetUniqueId(std::wstring id) override { id_ = std::move(id); }
    const std::wstring& UniqueId() const override { return id_; }

    bool Initialize(const WidgetInitContext& ctx) override;
    void Start() override;
    void Shutdown() override;
    bool Resize(int widthPx, int heightPx, UINT dpi) override;
    void Paint(HDC hdc, const RECT& updateRect) override;
    void OnTimer(UINT_PTR timerId) override;
    void OnSystemTimeChanged() override;

    bool OnPointerDown(POINT pt, bool rightButton) override;
    void OnPointerMove(POINT pt) override;
    void OnPointerUp(POINT pt) override;
    bool OnMouseWheel(int delta, POINT pt) override;
    bool OnContextMenu(POINT pt) override;
    bool HasUserData() const override { return false; }

protected:
    static constexpr UINT_PTR kTimerId = 1;          // refresh timer (Clock / Calendar)
    static constexpr UINT_PTR kDebounceTimerId = 2;  // deferred persistence (Memo)

    HWND hwnd_ = nullptr;
    HWND hostWindow_ = nullptr;
    std::wstring id_;
    int w_ = 0;
    int h_ = 0;
    UINT dpi_ = 96;

    // Subclass hooks ---------------------------------------------------------
    // Recompute layout metrics and (re)create GDI fonts. Called on every resize/DPI change.
    virtual void OnLayout() = 0;
    // Paint the static layer (background).
    virtual void DrawBackground(HDC dc) = 0;
    // Client-space rectangle that contains all dynamic content.
    virtual RECT DynamicRect() const = 0;
    // Paint all dynamic content into the back-buffer DC.
    virtual void DrawDynamic(HDC dc) = 0;
    virtual void OnStart() {}
    virtual void OnShutdown() {}

    // Helpers ----------------------------------------------------------------
    // Copies DynamicRect() from bgDc_ to backDc_, redraws dynamic content and marks only
    // that rectangle for repaint.
    void Refresh();
    // Repaints everything (used after resize / initial creation).
    void RefreshAll();
    void ArmTimer(UINT delayMs);
    void DisarmTimer();
    // Asks the host to persist the configuration now (atomic JSON write).
    void RequestSave();
    int Dip(int value) const { return ::MulDiv(value, static_cast<int>(dpi_), 96); }

private:
    bool CreateBuffers();
    void DestroyBuffers();

    HDC backDc_ = nullptr;
    HDC bgDc_ = nullptr;
    HBITMAP backBmp_ = nullptr;
    HBITMAP bgBmp_ = nullptr;
    HGDIOBJ backOld_ = nullptr;
    HGDIOBJ bgOld_ = nullptr;
    bool started_ = false;
    std::function<void()> requestSave_;
};

}  // namespace nw
