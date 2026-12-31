#include "GridMetrics.h"

#include <cwchar>

namespace nw {

namespace {

using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
using GetSystemMetricsForDpiFn = int(WINAPI*)(int, UINT);

constexpr int kMDTEffectiveDpi = 0;

UINT QueryMonitorDpi(HMONITOR monitor) {
    static const GetDpiForMonitorFn fn = [] {
        HMODULE shcore = ::LoadLibraryW(L"shcore.dll");
        if (!shcore) return static_cast<GetDpiForMonitorFn>(nullptr);
        return reinterpret_cast<GetDpiForMonitorFn>(::GetProcAddress(shcore, "GetDpiForMonitor"));
    }();
    if (fn) {
        UINT dpiX = 96, dpiY = 96;
        if (SUCCEEDED(fn(monitor, kMDTEffectiveDpi, &dpiX, &dpiY)) && dpiX > 0) return dpiX;
    }
    return 96;
}

int MetricsForDpi(int index, UINT dpi) {
    static const GetSystemMetricsForDpiFn fn = [] {
        HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
        if (!user32) return static_cast<GetSystemMetricsForDpiFn>(nullptr);
        return reinterpret_cast<GetSystemMetricsForDpiFn>(
            ::GetProcAddress(user32, "GetSystemMetricsForDpi"));
    }();
    if (fn) {
        const int v = fn(index, dpi);
        if (v > 0) return v;
    }
    const int v = ::GetSystemMetrics(index);
    return v > 0 ? v : 0;
}

MonitorContext MakeContext(HMONITOR monitor) {
    MonitorContext ctx;
    if (!monitor) return ctx;

    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (::GetMonitorInfoW(monitor, &mi)) {
        ctx.bounds = mi.rcMonitor;
        ctx.work = mi.rcWork;
        ctx.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        ctx.device = mi.szDevice;
    }
    ctx.dpi = QueryMonitorDpi(monitor);
    ctx.cellW = std::max(16, IconSpacing(true, ctx.dpi));
    ctx.cellH = std::max(16, IconSpacing(false, ctx.dpi));
    return ctx;
}

BOOL CALLBACK EnumMonitorsProc(HMONITOR monitor, HDC, LPRECT, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<MonitorContext>*>(lParam);
    list->push_back(MakeContext(monitor));
    return TRUE;
}

std::vector<MonitorContext> AllMonitors() {
    std::vector<MonitorContext> list;
    ::EnumDisplayMonitors(nullptr, nullptr, EnumMonitorsProc, reinterpret_cast<LPARAM>(&list));
    return list;
}

}  // namespace

int IconSpacing(bool horizontal, UINT dpi) {
    const int index = horizontal ? SM_CXICONSPACING : SM_CYICONSPACING;
    const int v = MetricsForDpi(index, dpi);
    if (v > 0) return v;

    // Legacy path: SPI_ICONHORIZONTALSPACING (0x0025) / SPI_ICONVERTICALSPACING (0x0026)
    // report the user-configured spacing in 96-DPI logical pixels.
    UINT spacing = 0;
    const UINT spi = horizontal ? SPI_ICONHORIZONTALSPACING : SPI_ICONVERTICALSPACING;
    if (::SystemParametersInfoW(spi, 0, &spacing, 0) && spacing > 0) {
        return std::max(16, static_cast<int>(::MulDiv(static_cast<int>(spacing),
                                                      static_cast<int>(dpi), 96)));
    }
    return std::max(16, static_cast<int>(::MulDiv(75, static_cast<int>(dpi), 96)));
}

MonitorContext PrimaryMonitor() {
    const POINT origin{0, 0};
    return MakeContext(::MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY));
}

MonitorContext MonitorAtPoint(POINT screenPoint) {
    return MakeContext(::MonitorFromPoint(screenPoint, MONITOR_DEFAULTTONEAREST));
}

bool MonitorByDevice(std::wstring_view device, MonitorContext& out) {
    if (device.empty()) return false;
    for (const MonitorContext& ctx : AllMonitors()) {
        if (_wcsicmp(ctx.device.c_str(), std::wstring(device).c_str()) == 0) {
            out = ctx;
            return true;
        }
    }
    return false;
}

MonitorContext ResolveMonitor(std::wstring_view device) {
    MonitorContext ctx;
    if (MonitorByDevice(device, ctx)) return ctx;
    return PrimaryMonitor();
}

std::wstring ShortMonitorName(std::wstring_view device) {
    const size_t pos = device.rfind(L'\\');
    if (pos == std::wstring_view::npos) return std::wstring(device);
    return std::wstring(device.substr(pos + 1));
}

}  // namespace nw
