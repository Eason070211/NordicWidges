#pragma once
// GridMetrics.h - monitor geometry, per-monitor DPI and the desktop icon grid.
//
// The widget grid is derived from the Windows desktop icon spacing
// (SM_CXICONSPACING / SM_CYICONSPACING, which mirror SPI_ICONHORIZONTALSPACING /
// SPI_ICONVERTICALSPACING), scaled for the DPI of the target monitor. No pixel
// sizes are hard-coded.

#include "Common.h"

namespace nw {

struct MonitorContext {
    RECT bounds{};        // full monitor rect (virtual-screen coordinates)
    RECT work{};          // work area (excludes taskbar)
    UINT dpi = 96;        // effective DPI of the monitor
    int cellW = 75;       // one icon-grid cell width in physical pixels
    int cellH = 75;       // one icon-grid cell height in physical pixels
    bool primary = false;
    std::wstring device;  // e.g. "\\.\DISPLAY1"

    int GridColumns() const {
        const int w = work.right - work.left;
        return std::max(1, w / std::max(1, cellW));
    }
    int GridRows() const {
        const int h = work.bottom - work.top;
        return std::max(1, h / std::max(1, cellH));
    }
};

// Icon grid cell size for a DPI. Reads SM_CXICONSPACING / SM_CYICONSPACING through
// GetSystemMetricsForDpi, falling back to SPI_ICONHORIZONTALSPACING / SPI_ICONVERTICALSPACING.
int IconSpacing(bool horizontal, UINT dpi);

MonitorContext PrimaryMonitor();
MonitorContext MonitorAtPoint(POINT screenPoint);
bool MonitorByDevice(std::wstring_view device, MonitorContext& out);
// Returns the monitor with the given device name, or the primary monitor if it is gone.
MonitorContext ResolveMonitor(std::wstring_view device);

// Human-readable short name for a device path ("\\.\DISPLAY1" -> "DISPLAY1").
std::wstring ShortMonitorName(std::wstring_view device);

}  // namespace nw
