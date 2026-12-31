#pragma once
// IWidget.h - the contract every widget type implements.
//
// A widget is a pure-GDI content object owned by WidgetHost. It never creates its
// own frame: the host owns the HWND (a borderless child of the desktop layer), routes
// messages to it, and calls into this interface. Widgets keep their own cached
// back-buffer so painting is a single BitBlt of the invalidated region.
//
// Pointer input model (1.1.0):
//   * The host forwards every button-down in client coordinates to OnPointerDown().
//   * Returning true means the widget consumed the press (an interactive control such
//     as a checkbox, the + button or a memo body) and the host will NOT start dragging;
//     the widget then receives OnPointerMove/OnPointerUp until release.
//   * Returning false lets the host start a drag (when the widget is unlocked). A small
//     movement threshold distinguishes a click from a drag, so a plain click on a
//     non-interactive area never moves the widget.
//   * Locked widgets still receive all pointer events: locking only disables dragging.

#include "Common.h"
#include "Json.h"

namespace nw {

struct WidgetInitContext {
    HWND hwnd = nullptr;         // host-provided window (may be replaced after shell restart)
    HWND hostWindow = nullptr;   // hidden host message window (menu owner / popup parent)
    std::wstring id;             // unique instance id ("{GUID}")
    int widthPx = 0;             // widget pixel size at the current monitor DPI
    int heightPx = 0;
    UINT dpi = 96;
    // Persists the full configuration (including this widget's SaveState()) to disk
    // now, using the existing atomic JSON writer.
    std::function<void()> requestSave;
};

class IWidget {
public:
    virtual ~IWidget() = default;

    // Widget type key used in config and registry ("Clock", "Calendar", "Todo", "Memo").
    virtual const wchar_t* Type() const = 0;

    virtual void SetUniqueId(std::wstring id) = 0;
    virtual const std::wstring& UniqueId() const = 0;

    // Called once after the window exists (order: SetUniqueId -> LoadState -> Initialize ->
    // Start). Creates GDI resources, sizes fonts for the DPI and paints the first frame.
    virtual bool Initialize(const WidgetInitContext& ctx) = 0;

    // Arms the widget's low-frequency timer(s) and performs the first refresh.
    virtual void Start() = 0;

    // Releases all GDI objects and kills timers. The widget object is destroyed afterwards.
    virtual void Shutdown() = 0;

    // Resizes / DPI change: rebuild caches, re-select fonts, repaint.
    virtual bool Resize(int widthPx, int heightPx, UINT dpi) = 0;

    // Blits the cached back-buffer for the given client-area rectangle.
    virtual void Paint(HDC hdc, const RECT& updateRect) = 0;

    // WM_TIMER from the host-owned window (timer id is private to the widget).
    virtual void OnTimer(UINT_PTR timerId) = 0;

    // ---- Pointer routing (client coordinates) -------------------------------
    // Returns true when the press landed on an interactive element and was consumed.
    virtual bool OnPointerDown(POINT pt, bool rightButton) = 0;
    virtual void OnPointerMove(POINT pt) = 0;
    virtual void OnPointerUp(POINT pt) = 0;
    // WM_MOUSEWHEEL: wheelDelta is a multiple of WHEEL_DELTA (120). Returns true if used.
    virtual bool OnMouseWheel(int delta, POINT pt) = 0;
    // WM_RBUTTONUP. Return true when the widget handled it (e.g. a task context menu);
    // false lets the host show the standard widget menu (Lock / Remove / Manager).
    virtual bool OnContextMenu(POINT pt) = 0;

    // True when the widget currently stores user content (tasks, memo text). Used by
    // the manager and context menu to ask for confirmation before removal.
    virtual bool HasUserData() const = 0;

    // System clock / time zone / DST changed, or the machine resumed from sleep.
    virtual void OnSystemTimeChanged() = 0;

    // Widget-private state persisted inside its config entry ("state" object).
    virtual json::Value SaveState() const = 0;
    virtual void LoadState(const json::Value& state) = 0;
};

}  // namespace nw
