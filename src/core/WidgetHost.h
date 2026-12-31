#pragma once
// WidgetHost.h - the single-process core of Nordic Widgets.
//
// Owns:
//   * a hidden top-level message window (receives WM_TIMECHANGE, WM_DISPLAYCHANGE,
//     WM_SETTINGCHANGE, WM_POWERBROADCAST, TaskbarCreated, tray callbacks),
//   * the widget instances and their borderless windows (parented to the desktop layer
//     by DesktopLayerAdapter, or bottom-most fallback windows when no layer is available),
//   * the on-disk configuration (atomic JSON writes),
//   * pointer routing: interactive widget controls consume presses; non-interactive
//     areas start a grid-snapped drag only after the system drag threshold is exceeded,
//   * desktop icon avoidance (one-shot UI Automation scan + manual reserved areas),
//   * the manager window (created lazily) and the tray icon,
//   * an IDropTarget that rejects every drop (files dragged from Explorer are refused
//     with DROPEFFECT_NONE and never opened / imported).

#include "Common.h"
#include "Config.h"
#include "DesktopIcons.h"
#include "DesktopLayerAdapter.h"
#include "GridMetrics.h"
#include "TrayIcon.h"
#include "WidgetRegistry.h"

namespace nw {

class ManagerWindow;

class WidgetHost final : public IDropTarget {
public:
    struct WidgetInstance {
        WidgetConfig cfg;
        std::unique_ptr<IWidget> widget;
        HWND hwnd = nullptr;
        int pxW = 0;
        int pxH = 0;
        bool dropRegistered = false;
        WidgetHost* host = nullptr;
    };

    explicit WidgetHost(HINSTANCE hInstance);
    ~WidgetHost();

    bool Start();
    void Shutdown();
    void RequestQuit();
    void RunMessageLoop();

    // ----- Management operations (manager UI / tray menu) --------------------
    bool AddWidget(const std::wstring& type);
    bool RemoveWidget(size_t index);
    bool ToggleLock(size_t index);
    void SetAllWidgetsLocked(bool locked);
    bool AllWidgetsLocked() const;
    void SetAllWidgetsVisible(bool visible);
    bool WidgetsVisible() const { return widgetsVisible_; }
    void ResetDefaultLayout();
    void ShowManager();
    void RefreshManager();
    void HandleTrayCommand(int commandId);

    // ----- Queries ------------------------------------------------------------
    size_t WidgetCount() const { return instances_.size(); }
    const WidgetInstance* WidgetAt(size_t index) const;
    bool WidgetHasUserData(size_t index) const;
    const DesktopLayerAdapter& Layer() const { return adapter_; }
    HINSTANCE instance() const { return hInst_; }
    std::wstring DesktopIconStatus() const;

    // Re-runs the UI Automation desktop icon scan (startup, add, move, shell
    // restart, display change, user refresh). Never polled.
    void RefreshDesktopIcons(bool logResult);

    void SaveConfiguration();

    // ----- Message entry points ----------------------------------------------
    LRESULT OnHostMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT OnWidgetMessage(WidgetInstance* inst, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // ----- IDropTarget: reject everything ------------------------------------
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* dataObject, DWORD keyState, POINTL pt,
                                        DWORD* effect) override;
    HRESULT STDMETHODCALLTYPE DragOver(DWORD keyState, POINTL pt, DWORD* effect) override;
    HRESULT STDMETHODCALLTYPE DragLeave() override;
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* dataObject, DWORD keyState, POINTL pt,
                                   DWORD* effect) override;

private:
    // Pointer state machine. Either the widget consumed the press ("Widget"), or the
    // host is waiting for the drag threshold ("DragPending") / moving the window
    // ("Dragging").
    struct PointerState {
        enum class Mode { None, Widget, DragPending, Dragging };
        Mode mode = Mode::None;
        WidgetInstance* inst = nullptr;
        POINT downClient{};
        POINT downScreen{};
        POINT lastClient{};
        int startLeft = 0;
        int startTop = 0;
        int startW = 0;
        int startH = 0;
    };

    static LRESULT CALLBACK HostProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK WidgetProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void RegisterWindowClasses();
    bool CreateHostWindow();
    bool CreateInstanceFromConfig(WidgetConfig cfg);
    bool CreateInstanceObjects(WidgetInstance& inst);
    bool CreateWindowForInstance(WidgetInstance& inst);
    void DestroyInstanceWindow(WidgetInstance& inst);
    void RecreateAllWindows();
    void OnDisplayChanged();
    void OnShellRestarted();
    void OnShellRetry();
    void ApplyWindowRegion(HWND hwnd, int width, int height, UINT dpi);
    void MoveWidgetTo(WidgetInstance& inst, int screenX, int screenY, int width, int height,
                      bool raiseToTop);

    bool IsPlacementFree(const std::wstring& monitor, const WidgetInstance* ignore, int col,
                         int row, int cols, int rows) const;
    bool CellBlockedByDesktop(const std::wstring& monitor, int col, int row, int cols,
                              int rows) const;
    bool FindFreeCell(const MonitorContext& mc, const WidgetInstance* ignore, int cols, int rows,
                      bool fromRight, int& outCol, int& outRow) const;
    bool FindNearestFreeCell(const MonitorContext& mc, const WidgetInstance* ignore, int cols,
                             int rows, int desiredCol, int desiredRow, int& outCol,
                             int& outRow) const;
    // Pixel-accurate placement used when a drag ends: a position is free when the
    // widget rectangle does not overlap any other widget, desktop icon or reserved
    // area (touching edges is allowed, so the widget can sit flush against an icon).
    bool IsPixelRectFree(const MonitorContext& mc, const WidgetInstance* ignore,
                         const RECT& rc) const;
    bool FindFreePixelPosition(const MonitorContext& mc, const WidgetInstance* ignore, int width,
                               int height, int desiredX, int desiredY, int& outX,
                               int& outY) const;

    // Pointer routing helpers
    void PointerDown(WidgetInstance* inst, HWND hwnd, POINT clientPt);
    void PointerMove(WidgetInstance* inst, HWND hwnd, POINT clientPt);
    void PointerUp(WidgetInstance* inst, HWND hwnd, POINT clientPt);
    void PointerCaptureLost(WidgetInstance* inst, HWND hwnd);
    void FinishDrag(WidgetInstance* inst);
    void ResetPointer();

    // Desktop diagnostics
    void LogDesktopDiagnostics(const wchar_t* context);

    void OnTrayMessage(WPARAM wParam, LPARAM lParam);
    void ShowTrayMenu(int screenX, int screenY);
    void ShowWidgetContextMenu(WidgetInstance& inst, POINT screenPt);
    bool ConfirmRemoveWithUserData(const WidgetInstance& inst, HWND owner);
    void SaveWidgetStates();

    static constexpr UINT kRetryTimerId = 100;

    HINSTANCE hInst_ = nullptr;
    HWND hostHwnd_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;
    AppConfig config_;
    DesktopLayerAdapter adapter_;
    std::vector<std::unique_ptr<WidgetInstance>> instances_;
    std::unique_ptr<ManagerWindow> manager_;
    TrayIcon tray_;
    PointerState pointer_;
    LONG refCount_ = 1;
    int shellRetryCount_ = 0;
    bool started_ = false;
    bool quitting_ = false;
    bool widgetsVisible_ = true;  // session-only; fresh launch starts visible

    // Desktop icon occupancy
    std::vector<RECT> iconRects_;
    bool iconScanOk_ = false;
    std::wstring iconStatus_ = L"not scanned yet";
};

}  // namespace nw
