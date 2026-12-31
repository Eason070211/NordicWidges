#pragma once
// DesktopLayerAdapter.h - isolates every Explorer-specific integration used to place
// widget windows on the Windows desktop layer.
//
// Desktop window hierarchy that this adapter probes at runtime:
//
//   Progman                     (desktop top-level window)
//     |-- SHELLDLL_DefView      (desktop view host; created by Explorer)
//     |     |-- SysListView32   ("FolderView" - the desktop icons)
//     |     |-- ...
//     |-- (Widgets, when mode == Progman)
//     |
//   WorkerW                     (shell worker window; on Windows 10 the desktop view
//     |-- SHELLDLL_DefView        lives under a WorkerW instead of directly under Progman)
//     |-- (Widgets, when mode == WorkerW)
//
// Resolution order (all handles are discovered live, never hard-coded):
//   1. Progman          - SHELLDLL_DefView is a direct child of Progman
//                         (layout used by Windows 11 24H2 and later).
//   2. WorkerW          - SHELLDLL_DefView is hosted by a WorkerW window
//                         (Windows 10 / earlier Windows 11).
//                         If only one WorkerW exists and it has no view, the adapter sends
//                         the undocumented-but-widely-used WM_COMMAND 0x052C to Progman,
//                         which asks Explorer to spawn the worker, and retries once.
//   3. Fallback         - no desktop host could be found. Widgets are then created as
//                         bottom-most, no-activate, tool windows (top-level). Known
//                         limitations apply (see README "Desktop layer: behaviour & limits").
//
// The adapter never writes to another process, never injects code / hooks, never
// touches Explorer's context menus, and never persists a HWND across shell restarts.
// Child widgets parented to Program/WorkerW are destroyed by Windows when Explorer
// restarts; WidgetHost recreates them on the "TaskbarCreated" broadcast.

#include "Common.h"

namespace nw {

class DesktopLayerAdapter {
public:
    enum class Mode { None, Progman, WorkerW, Fallback };

    // Locates (or re-locates) the desktop host window. Safe to call repeatedly.
    // Returns nullptr when the fallback layer must be used.
    HWND Acquire();

    HWND host() const { return host_; }
    Mode mode() const { return mode_; }
    bool usingFallback() const { return host_ == nullptr; }
    const wchar_t* ModeName() const;

private:
    HWND host_ = nullptr;
    Mode mode_ = Mode::Fallback;
};

// Diagnostics helpers for the desktop-layer verification log (read-only, safe on any HWND).
namespace desktopdiag {

// "ClassName" or "ClassName("title")" for a window (empty when hwnd is not a window).
std::wstring WindowClass(HWND hwnd);
std::wstring DescribeWindow(HWND hwnd);

// 0-based position among the window's siblings in Z-order (0 = top-most). -1 when the
// window has no parent or is invalid.
int ZOrderIndex(HWND hwnd);

// Comma separated "ClassName xN" summary of the first maxCount children (top -> bottom).
std::wstring ChildrenOrder(HWND parent, int maxCount = 12);

// Multi-line report: host class, whether SHELLDLL_DefView is its direct child and at
// which Z index, the SysListView32 icon view, and the child-window order.
std::wstring DescribeHierarchy(HWND host);

}  // namespace desktopdiag

}  // namespace nw
