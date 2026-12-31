#include "WidgetHost.h"

#include "FontManager.h"
#include "InlineEditor.h"
#include "Log.h"
#include "Theme.h"
#include "manager/ManagerWindow.h"

namespace nw {

namespace {

bool RectsOverlap(const RECT& a, const RECT& b) {
    // Rectangles that only share an edge do not overlap, so flush placement is legal.
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

RECT WidgetScreenRect(const WidgetConfig& cfg, const MonitorContext& mc) {
    const int x = mc.work.left + cfg.col * mc.cellW + cfg.offsetX;
    const int y = mc.work.top + cfg.row * mc.cellH + cfg.offsetY;
    const int w = cfg.cols * mc.cellW;
    const int h = cfg.rows * mc.cellH;
    return RECT{x, y, x + w, y + h};
}

RECT ReservedScreenRect(const ReservedArea& a, const MonitorContext& mc) {
    const int x = mc.work.left + a.col * mc.cellW;
    const int y = mc.work.top + a.row * mc.cellH;
    const int w = a.cols * mc.cellW;
    const int h = a.rows * mc.cellH;
    return RECT{x, y, x + w, y + h};
}

// Re-expresses the stored (col,row) + pixel offset, clamped into the work area, as a
// canonical grid anchor plus 0 <= offset < cell size. Older configs without offset
// fields behave exactly as before (offset = 0).
void NormalizeWidgetPosition(WidgetConfig& cfg, const MonitorContext& mc) {
    const int w = cfg.cols * mc.cellW;
    const int h = cfg.rows * mc.cellH;
    long long relX = static_cast<long long>(cfg.col) * mc.cellW + cfg.offsetX;
    long long relY = static_cast<long long>(cfg.row) * mc.cellH + cfg.offsetY;
    const long long maxX = std::max<long long>(0, (mc.work.right - mc.work.left) - w);
    const long long maxY = std::max<long long>(0, (mc.work.bottom - mc.work.top) - h);
    relX = std::clamp(relX, 0LL, maxX);
    relY = std::clamp(relY, 0LL, maxY);
    cfg.col = static_cast<int>(relX / mc.cellW);
    cfg.row = static_cast<int>(relY / mc.cellH);
    cfg.offsetX = static_cast<int>(relX - static_cast<long long>(cfg.col) * mc.cellW);
    cfg.offsetY = static_cast<int>(relY - static_cast<long long>(cfg.row) * mc.cellH);
    cfg.monitor = mc.device;
    cfg.dpi = mc.dpi;
    cfg.pixelWidth = w;
    cfg.pixelHeight = h;
}

void SetWidgetPixelPosition(WidgetConfig& cfg, const MonitorContext& mc, int x, int y) {
    const int w = cfg.cols * mc.cellW;
    const int h = cfg.rows * mc.cellH;
    const long long relX = static_cast<long long>(x) - mc.work.left;
    const long long relY = static_cast<long long>(y) - mc.work.top;
    cfg.col = static_cast<int>(relX / mc.cellW);
    cfg.row = static_cast<int>(relY / mc.cellH);
    cfg.offsetX = static_cast<int>(relX - static_cast<long long>(cfg.col) * mc.cellW);
    cfg.offsetY = static_cast<int>(relY - static_cast<long long>(cfg.row) * mc.cellH);
    cfg.monitor = mc.device;
    cfg.dpi = mc.dpi;
    cfg.pixelWidth = w;
    cfg.pixelHeight = h;
}

}  // namespace

// ===========================================================================
// Construction / lifecycle
// ===========================================================================

WidgetHost::WidgetHost(HINSTANCE hInstance) : hInst_(hInstance) {}

WidgetHost::~WidgetHost() {
    Shutdown();
}

void WidgetHost::RegisterWindowClasses() {
    WNDCLASSEXW hostWc{};
    hostWc.cbSize = sizeof(hostWc);
    hostWc.lpfnWndProc = &WidgetHost::HostProcStatic;
    hostWc.hInstance = hInst_;
    hostWc.lpszClassName = kHostWindowClass;
    hostWc.hIcon = static_cast<HICON>(
        ::LoadImageW(hInst_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    ::RegisterClassExW(&hostWc);

    WNDCLASSEXW widgetWc{};
    widgetWc.cbSize = sizeof(widgetWc);
    widgetWc.style = CS_DBLCLKS;
    widgetWc.lpfnWndProc = &WidgetHost::WidgetProcStatic;
    widgetWc.hInstance = hInst_;
    widgetWc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    widgetWc.lpszClassName = kWidgetWindowClass;
    widgetWc.hbrBackground = nullptr;  // every pixel is painted from the cached back-buffer
    ::RegisterClassExW(&widgetWc);
}

bool WidgetHost::CreateHostWindow() {
    hostHwnd_ = ::CreateWindowExW(0, kHostWindowClass, kAppDisplayName, WS_OVERLAPPED,
                                  0, 0, 0, 0, nullptr, nullptr, hInst_, this);
    return hostHwnd_ != nullptr;
}

bool WidgetHost::Start() {
    EnsureConfigDirectory();
    if (!LoadConfig(config_)) {
        config_ = AppConfig{};  // first run (or unreadable file) - defaults are created below
    }
    const bool firstRun = !config_.loadedFromDisk;

    RegisterWindowClasses();
    taskbarCreatedMsg_ = ::RegisterWindowMessageW(L"TaskbarCreated");

    if (!CreateHostWindow()) {
        Log(L"Failed to create host message window");
        return false;
    }

    Log(std::wstring(L"Nordic Widgets ") + kAppVersion + L" starting");
    Log(L"UI font: " + FontManager::DescribeSelection());

    // Locate the desktop layer (Progman / WorkerW). nullptr => fallback mode.
    adapter_.Acquire();
    Log(std::wstring(L"Desktop layer at startup: ") + adapter_.ModeName() +
        (adapter_.usingFallback() ? L" (desktop host not found - using bottom-most fallback)"
                                  : L""));

    // One-shot desktop icon occupancy scan (UI Automation; reserved areas as fallback).
    RefreshDesktopIcons(true);

    std::vector<WidgetConfig> stored = std::move(config_.widgets);
    config_.widgets.clear();
    for (WidgetConfig& cfg : stored) {
        if (!cfg.enabled) continue;  // disabled entries are not instantiated
        if (!CreateInstanceFromConfig(std::move(cfg))) {
            Log(L"Failed to create a stored widget instance");
        }
    }

    if (firstRun && instances_.empty()) {
        // Sensible first-run layout: Clock (2x2) at the top-right of the primary
        // monitor, Calendar (3x2) directly to its left.
        AddWidget(L"Clock");
        AddWidget(L"Calendar");
    }

    SaveConfiguration();
    tray_.Add(hostHwnd_, hInst_, kMsgTray);
    started_ = true;
    LogDesktopDiagnostics(L"startup");
    Log(L"Widget host started");
    return true;
}

void WidgetHost::Shutdown() {
    if (!started_ && !hostHwnd_) return;
    started_ = false;

    InlineEditor::Close(true);
    ResetPointer();
    tray_.Remove();
    if (manager_) {
        manager_->Destroy();
        manager_.reset();
    }
    for (auto& up : instances_) {
        DestroyInstanceWindow(*up);
    }
    instances_.clear();

    if (hostHwnd_) {
        HWND h = hostHwnd_;
        hostHwnd_ = nullptr;
        if (::IsWindow(h)) ::DestroyWindow(h);
    }
    Log(L"Widget host stopped");
}

void WidgetHost::RunMessageLoop() {
    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
}

void WidgetHost::RequestQuit() {
    if (quitting_) return;
    quitting_ = true;
    InlineEditor::Close(true);
    SaveConfiguration();
    // WM_CLOSE destroys the host window and ends the message loop; Shutdown() then tears
    // down the manager, tray icon and widget windows in order.
    if (hostHwnd_) ::PostMessageW(hostHwnd_, WM_CLOSE, 0, 0);
}

// ===========================================================================
// Configuration persistence
// ===========================================================================

void WidgetHost::SaveWidgetStates() {
    for (auto& up : instances_) {
        if (up->widget) up->cfg.state = up->widget->SaveState();
    }
}

void WidgetHost::SaveConfiguration() {
    SaveWidgetStates();
    config_.widgets.clear();
    config_.widgets.reserve(instances_.size());
    for (const auto& up : instances_) config_.widgets.push_back(up->cfg);
    if (!SaveConfig(config_)) {
        Log(L"Warning: could not write widgets.json");
    }
}

// ===========================================================================
// Instance & window creation
// ===========================================================================

bool WidgetHost::CreateInstanceFromConfig(WidgetConfig cfg) {
    auto inst = std::make_unique<WidgetInstance>();
    inst->cfg = std::move(cfg);
    inst->host = this;
    if (!CreateInstanceObjects(*inst)) return false;
    instances_.push_back(std::move(inst));
    return true;
}

bool WidgetHost::CreateInstanceObjects(WidgetInstance& inst) {
    inst.widget = WidgetRegistry::Instance().Create(inst.cfg.type);
    if (!inst.widget) return false;
    inst.widget->SetUniqueId(inst.cfg.id);
    // LoadState before Initialize so the first layout already reflects saved state.
    inst.widget->LoadState(inst.cfg.state);
    if (!CreateWindowForInstance(inst)) {
        if (inst.hwnd) {
            if (inst.dropRegistered) {
                ::RevokeDragDrop(inst.hwnd);
                inst.dropRegistered = false;
            }
            if (::IsWindow(inst.hwnd)) ::DestroyWindow(inst.hwnd);
            inst.hwnd = nullptr;
        }
        inst.widget.reset();
        return false;
    }
    return true;
}

void WidgetHost::ApplyWindowRegion(HWND hwnd, int width, int height, UINT dpi) {
    const int radius = std::max(1, theme::ScaleDip(theme::kCornerRadiusDip, dpi));
    // CreateRoundRectRgn corner arguments are the full ellipse width/height (diameter).
    HRGN rgn = ::CreateRoundRectRgn(0, 0, width + 1, height + 1, radius * 2 + 1, radius * 2 + 1);
    if (!rgn) return;
    if (!::SetWindowRgn(hwnd, rgn, TRUE)) {
        ::DeleteObject(rgn);
    }
}

bool WidgetHost::CreateWindowForInstance(WidgetInstance& inst) {
    MonitorContext mc = ResolveMonitor(inst.cfg.monitor);
    const int gridCols = mc.GridColumns();
    const int gridRows = mc.GridRows();

    inst.cfg.monitor = mc.device;
    inst.cfg.dpi = mc.dpi;
    inst.cfg.cols = std::clamp(inst.cfg.cols, 1, std::max(1, gridCols));
    inst.cfg.rows = std::clamp(inst.cfg.rows, 1, std::max(1, gridRows));
    NormalizeWidgetPosition(inst.cfg, mc);

    inst.pxW = inst.cfg.cols * mc.cellW;
    inst.pxH = inst.cfg.rows * mc.cellH;
    inst.cfg.pixelWidth = inst.pxW;
    inst.cfg.pixelHeight = inst.pxH;

    const int screenX = mc.work.left + inst.cfg.col * mc.cellW + inst.cfg.offsetX;
    const int screenY = mc.work.top + inst.cfg.row * mc.cellH + inst.cfg.offsetY;

    HWND parent = adapter_.host();
    if (parent && !::IsWindow(parent)) parent = adapter_.Acquire();

    HWND hwnd = nullptr;
    if (parent) {
        // Child of the desktop layer. Map the screen position into the parent's client area.
        POINT pt{screenX, screenY};
        ::MapWindowPoints(HWND_DESKTOP, parent, &pt, 1);
        hwnd = ::CreateWindowExW(0, kWidgetWindowClass, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                 pt.x, pt.y, inst.pxW, inst.pxH, parent, nullptr, hInst_, &inst);
    } else {
        // Fallback: bottom-most, non-activating tool window (never always-on-top).
        hwnd = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kWidgetWindowClass, L"",
                                 WS_POPUP, screenX, screenY, inst.pxW, inst.pxH, nullptr,
                                 nullptr, hInst_, &inst);
    }
    if (!hwnd) return false;
    inst.hwnd = hwnd;

    // Above SHELLDLL_DefView among the desktop host's children (so the widget is visible
    // and receives the mouse), or bottom-most in fallback mode.
    if (parent) {
        ::SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        ::SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    ApplyWindowRegion(hwnd, inst.pxW, inst.pxH, mc.dpi);

    WidgetInitContext ctx;
    ctx.hwnd = hwnd;
    ctx.hostWindow = hostHwnd_;
    ctx.id = inst.cfg.id;
    ctx.widthPx = inst.pxW;
    ctx.heightPx = inst.pxH;
    ctx.dpi = mc.dpi;
    ctx.requestSave = [this]() { SaveConfiguration(); };
    if (!inst.widget->Initialize(ctx)) return false;
    inst.widget->Start();

    // Register the drop target. Widgets refuse every OLE drop (see IDropTarget below).
    if (SUCCEEDED(::RegisterDragDrop(hwnd, static_cast<IDropTarget*>(this)))) {
        inst.dropRegistered = true;
    }

    // Create hidden first; show only after renderer initialization. Explorer-driven HWND
    // recreation therefore honours the session-wide Hide All state without persisting it.
    if (widgetsVisible_) {
        ::ShowWindow(hwnd, SW_SHOWNA);
        ::InvalidateRect(hwnd, nullptr, FALSE);
    }
    return true;
}

void WidgetHost::DestroyInstanceWindow(WidgetInstance& inst) {
    if (inst.hwnd && InlineEditor::IsOpenForWidget(inst.hwnd)) {
        InlineEditor::Close(true);
    }
    if (pointer_.inst == &inst) {
        ResetPointer();
    }
    if (inst.dropRegistered) {
        ::RevokeDragDrop(inst.hwnd);
        inst.dropRegistered = false;
    }
    if (inst.hwnd) {
        HWND h = inst.hwnd;
        inst.hwnd = nullptr;
        if (::IsWindow(h)) ::DestroyWindow(h);
    }
    if (inst.widget) {
        inst.widget->Shutdown();
        inst.widget.reset();
    }
}

void WidgetHost::RecreateAllWindows() {
    InlineEditor::Close(true);
    ResetPointer();
    for (auto& up : instances_) {
        WidgetInstance& inst = *up;
        if (inst.widget) inst.cfg.state = inst.widget->SaveState();
        DestroyInstanceWindow(inst);
        if (!CreateInstanceObjects(inst)) {
            Log(L"Failed to recreate window for widget " + inst.cfg.type);
        }
    }
}

void WidgetHost::MoveWidgetTo(WidgetInstance& inst, int screenX, int screenY, int width, int height,
                              bool raiseToTop) {
    if (!inst.hwnd || !::IsWindow(inst.hwnd)) return;
    HWND parent = ::GetParent(inst.hwnd);
    POINT pt{screenX, screenY};
    if (parent) ::MapWindowPoints(HWND_DESKTOP, parent, &pt, 1);
    UINT flags = SWP_NOACTIVATE;
    HWND insertAfter = nullptr;
    if (raiseToTop) {
        insertAfter = HWND_TOP;
    } else {
        flags |= SWP_NOZORDER;
    }
    ::SetWindowPos(inst.hwnd, insertAfter, pt.x, pt.y, width, height, flags);
}

// ===========================================================================
// Grid placement helpers
// ===========================================================================

bool WidgetHost::CellBlockedByDesktop(const std::wstring& monitor, int col, int row, int cols,
                                      int rows) const {
    // 1. Manual reserved areas (always honoured; primary fallback when UIA is unusable).
    for (const ReservedArea& a : config_.settings.reservedAreas) {
        if (!a.monitor.empty() && _wcsicmp(a.monitor.c_str(), monitor.c_str()) != 0) continue;
        const bool overlap = !(col + cols <= a.col || a.col + a.cols <= col ||
                               row + rows <= a.row || a.row + a.rows <= row);
        if (overlap) return true;
    }

    // 2. UI Automation icon rectangles (when the last scan succeeded).
    if (!config_.settings.avoidDesktopIcons || iconRects_.empty()) return false;
    MonitorContext mc;
    if (!MonitorByDevice(monitor, mc)) return false;
    RECT cellRect{mc.work.left + col * mc.cellW, mc.work.top + row * mc.cellH,
                  mc.work.left + (col + cols) * mc.cellW, mc.work.top + (row + rows) * mc.cellH};
    for (const RECT& r : iconRects_) {
        RECT inter{};
        if (::IntersectRect(&inter, &cellRect, &r)) return true;
    }
    return false;
}

bool WidgetHost::IsPlacementFree(const std::wstring& monitor, const WidgetInstance* ignore, int col,
                                 int row, int cols, int rows) const {
    for (const auto& up : instances_) {
        const WidgetInstance* other = up.get();
        if (other == ignore || !other->cfg.enabled) continue;
        if (_wcsicmp(other->cfg.monitor.c_str(), monitor.c_str()) != 0) continue;
        const bool overlap = !(col + cols <= other->cfg.col || other->cfg.col + other->cfg.cols <= col ||
                               row + rows <= other->cfg.row || other->cfg.row + other->cfg.rows <= row);
        if (overlap) return false;
    }
    if (CellBlockedByDesktop(monitor, col, row, cols, rows)) return false;
    return true;
}

bool WidgetHost::FindFreeCell(const MonitorContext& mc, const WidgetInstance* ignore, int cols,
                              int rows, bool fromRight, int& outCol, int& outRow) const {
    const int maxCol = std::max(0, mc.GridColumns() - cols);
    const int maxRow = std::max(0, mc.GridRows() - rows);
    for (int r = 0; r <= maxRow; ++r) {
        for (int i = 0; i <= maxCol; ++i) {
            const int c = fromRight ? (maxCol - i) : i;
            if (IsPlacementFree(mc.device, ignore, c, r, cols, rows)) {
                outCol = c;
                outRow = r;
                return true;
            }
        }
    }
    return false;
}

bool WidgetHost::FindNearestFreeCell(const MonitorContext& mc, const WidgetInstance* ignore,
                                     int cols, int rows, int desiredCol, int desiredRow, int& outCol,
                                     int& outRow) const {
    const int maxCol = std::max(0, mc.GridColumns() - cols);
    const int maxRow = std::max(0, mc.GridRows() - rows);
    bool found = false;
    long long best = 0;
    int bestCol = desiredCol;
    int bestRow = desiredRow;
    for (int r = 0; r <= maxRow; ++r) {
        for (int c = 0; c <= maxCol; ++c) {
            const long long dc = c - desiredCol;
            const long long dr = r - desiredRow;
            const long long dist = dc * dc + dr * dr;
            if (found && dist >= best) continue;
            if (!IsPlacementFree(mc.device, ignore, c, r, cols, rows)) continue;
            best = dist;
            bestCol = c;
            bestRow = r;
            found = true;
        }
    }
    if (found) {
        outCol = bestCol;
        outRow = bestRow;
    }
    return found;
}

bool WidgetHost::IsPixelRectFree(const MonitorContext& mc, const WidgetInstance* ignore,
                                 const RECT& rc) const {
    if (rc.left < mc.work.left || rc.top < mc.work.top || rc.right > mc.work.right ||
        rc.bottom > mc.work.bottom) {
        return false;
    }

    for (const auto& up : instances_) {
        const WidgetInstance* other = up.get();
        if (other == ignore || !other->cfg.enabled) continue;
        if (_wcsicmp(other->cfg.monitor.c_str(), mc.device.c_str()) != 0) continue;
        if (RectsOverlap(rc, WidgetScreenRect(other->cfg, mc))) return false;
    }

    for (const ReservedArea& a : config_.settings.reservedAreas) {
        if (!a.monitor.empty() && _wcsicmp(a.monitor.c_str(), mc.device.c_str()) != 0) continue;
        if (RectsOverlap(rc, ReservedScreenRect(a, mc))) return false;
    }

    if (config_.settings.avoidDesktopIcons) {
        for (const RECT& icon : iconRects_) {
            if (RectsOverlap(rc, icon)) return false;
        }
    }
    return true;
}

bool WidgetHost::FindFreePixelPosition(const MonitorContext& mc, const WidgetInstance* ignore,
                                       int width, int height, int desiredX, int desiredY, int& outX,
                                       int& outY) const {
    if (width > mc.work.right - mc.work.left || height > mc.work.bottom - mc.work.top) return false;
    const int maxX = mc.work.right - width;
    const int maxY = mc.work.bottom - height;

    std::vector<int> xs;
    std::vector<int> ys;
    auto addX = [&](int x) {
        if (x >= mc.work.left && x <= maxX) xs.push_back(x);
    };
    auto addY = [&](int y) {
        if (y >= mc.work.top && y <= maxY) ys.push_back(y);
    };

    // Standard grid lines first: when nothing interferes the widget keeps its familiar
    // grid-aligned snap (nearest grid slot wins because it is usually closest to the
    // dropped position).
    for (int c = 0;; ++c) {
        const int x = mc.work.left + c * mc.cellW;
        if (x > maxX) break;
        addX(x);
    }
    for (int r = 0;; ++r) {
        const int y = mc.work.top + r * mc.cellH;
        if (y > maxY) break;
        addY(y);
    }
    addX(mc.work.left);
    addX(maxX);
    addY(mc.work.top);
    addY(maxY);

    // Candidate positions that sit flush against an obstacle edge. A candidate is legal
    // when its rectangle does not overlap anything, so an off-grid icon (or a group of
    // icons) no longer blocks the whole surrounding grid cell.
    auto addObstacle = [&](const RECT& r) {
        addX(r.left - width);
        addX(r.right);
        addY(r.top - height);
        addY(r.bottom);
    };
    if (config_.settings.avoidDesktopIcons) {
        for (const RECT& icon : iconRects_) addObstacle(icon);
    }
    for (const auto& up : instances_) {
        const WidgetInstance* other = up.get();
        if (other == ignore || !other->cfg.enabled) continue;
        if (_wcsicmp(other->cfg.monitor.c_str(), mc.device.c_str()) != 0) continue;
        addObstacle(WidgetScreenRect(other->cfg, mc));
    }
    for (const ReservedArea& a : config_.settings.reservedAreas) {
        if (!a.monitor.empty() && _wcsicmp(a.monitor.c_str(), mc.device.c_str()) != 0) continue;
        addObstacle(ReservedScreenRect(a, mc));
    }

    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());

    bool found = false;
    long long bestScore = 0;
    for (int x : xs) {
        for (int y : ys) {
            const RECT rc{x, y, x + width, y + height};
            if (!IsPixelRectFree(mc, ignore, rc)) continue;
            const long long dx = static_cast<long long>(x) - desiredX;
            const long long dy = static_cast<long long>(y) - desiredY;
            long long score = dx * dx + dy * dy;
            // Tie-break: prefer exact grid alignment on an axis (1 px penalty is enough
            // to prefer grid when distances are equal, but never overrides a closer slot).
            if ((x - mc.work.left) % mc.cellW != 0) score += 1;
            if ((y - mc.work.top) % mc.cellH != 0) score += 1;
            if (!found || score < bestScore) {
                found = true;
                bestScore = score;
                outX = x;
                outY = y;
            }
        }
    }
    return found;
}

// ===========================================================================
// Desktop icon scan
// ===========================================================================

void WidgetHost::RefreshDesktopIcons(bool logResult) {
    if (!config_.settings.avoidDesktopIcons) {
        iconRects_.clear();
        iconScanOk_ = false;
        iconStatus_ = L"automatic scan disabled (reserved areas only)";
        if (logResult) Log(L"Desktop icons: automatic avoidance disabled in settings");
        if (manager_) manager_->RefreshDesktopStatus();
        return;
    }

    DesktopIconScan scan;
    try {
        scan = ScanDesktopIcons();
    } catch (...) {
        // Never allow a desktop-icon scan failure to take down the host at startup.
        scan = DesktopIconScan{};
        scan.detail = L"UIA scan aborted: unexpected C++ exception (reserved-area fallback active)";
    }
    iconRects_ = std::move(scan.rects);
    iconScanOk_ = scan.succeeded;
    iconStatus_ = scan.detail;
    if (logResult) {
        Log(L"Desktop icons: " + scan.detail +
            (scan.succeeded ? L"" : L" -> reserved-area fallback active"));
    }
    if (manager_) manager_->RefreshDesktopStatus();
}

std::wstring WidgetHost::DesktopIconStatus() const {
    if (!config_.settings.avoidDesktopIcons) {
        return L"Desktop icons: automatic scan disabled - using reserved areas";
    }
    return L"Desktop icons: " + iconStatus_;
}

// ===========================================================================
// Management operations
// ===========================================================================

bool WidgetHost::AddWidget(const std::wstring& type) {
    WidgetTypeInfo info;
    if (!WidgetRegistry::Instance().Find(type, info)) return false;

    // Adding a widget is one of the events that refreshes the icon occupancy map.
    RefreshDesktopIcons(true);

    const MonitorContext mc = PrimaryMonitor();
    WidgetConfig cfg;
    cfg.id = NewGuidString();
    cfg.type = info.type;
    cfg.monitor = mc.device;
    cfg.dpi = mc.dpi;
    cfg.cols = info.defaultCols;
    cfg.rows = info.defaultRows;
    cfg.enabled = true;

    int col = 0;
    int row = 0;
    // Prefer the top-right area of the primary monitor, avoiding existing widgets,
    // desktop icons and reserved areas.
    if (!FindFreeCell(mc, nullptr, cfg.cols, cfg.rows, true, col, row)) {
        col = 0;
        row = 0;
    }
    cfg.col = col;
    cfg.row = row;

    if (!CreateInstanceFromConfig(std::move(cfg))) return false;
    SaveConfiguration();
    RefreshManager();
    return true;
}

bool WidgetHost::RemoveWidget(size_t index) {
    if (index >= instances_.size()) return false;
    DestroyInstanceWindow(*instances_[index]);
    instances_.erase(instances_.begin() + static_cast<std::ptrdiff_t>(index));
    SaveConfiguration();
    RefreshManager();
    return true;
}

bool WidgetHost::ToggleLock(size_t index) {
    if (index >= instances_.size()) return false;
    instances_[index]->cfg.locked = !instances_[index]->cfg.locked;
    SaveConfiguration();
    RefreshManager();
    return true;
}

void WidgetHost::SetAllWidgetsLocked(bool locked) {
    bool changed = false;
    for (auto& up : instances_) {
        if (!up) continue;
        if (up->cfg.locked != locked) {
            up->cfg.locked = locked;
            changed = true;
        }
    }
    if (!changed) return;
    SaveConfiguration();
    RefreshManager();
    Log(locked ? L"All widgets locked" : L"All widgets unlocked");
}

bool WidgetHost::AllWidgetsLocked() const {
    return !instances_.empty() &&
           std::all_of(instances_.begin(), instances_.end(),
                       [](const std::unique_ptr<WidgetInstance>& inst) {
                           return inst && inst->cfg.locked;
                       });
}

void WidgetHost::SetAllWidgetsVisible(bool visible) {
    if (widgetsVisible_ == visible) return;

    // The To-do / Memo editor is a separate top-level popup owned by the host. Commit
    // the active edit before hiding desktop widgets so no orphan editor remains visible.
    if (!visible && InlineEditor::IsOpen()) {
        InlineEditor::Close(true);
    }

    widgetsVisible_ = visible;
    for (auto& up : instances_) {
        if (!up || !up->hwnd || !::IsWindow(up->hwnd)) continue;
        if (visible) {
            ::ShowWindow(up->hwnd, SW_SHOWNA);
            ::InvalidateRect(up->hwnd, nullptr, FALSE);
        } else {
            ::ShowWindow(up->hwnd, SW_HIDE);
        }
    }
    // Visibility is session-only: never modify enabled flags, positions, lock state or
    // widget-private To-do / Memo data.
    Log(visible ? L"All widgets shown" : L"All widgets hidden (session only)");
}

bool WidgetHost::WidgetHasUserData(size_t index) const {
    if (index >= instances_.size()) return false;
    const WidgetInstance* inst = instances_[index].get();
    return inst && inst->widget && inst->widget->HasUserData();
}

void WidgetHost::ResetDefaultLayout() {
    RefreshDesktopIcons(true);

    const MonitorContext mc = PrimaryMonitor();
    const int gridCols = mc.GridColumns();
    const int gridRows = mc.GridRows();

    struct Placed {
        int c, r, w, h;
    };
    std::vector<Placed> placed;
    placed.reserve(instances_.size());

    // Clocks first (right-most column), then all remaining widgets to their left.
    std::vector<size_t> order;
    order.reserve(instances_.size());
    for (size_t i = 0; i < instances_.size(); ++i) {
        if (instances_[i]->cfg.type == L"Clock") order.push_back(i);
    }
    for (size_t i = 0; i < instances_.size(); ++i) {
        if (instances_[i]->cfg.type != L"Clock") order.push_back(i);
    }

    auto overlaps = [&](int c, int r, int w, int h) {
        for (const Placed& p : placed) {
            if (!(c + w <= p.c || p.c + p.w <= c || r + h <= p.r || p.r + p.h <= r)) return true;
        }
        return CellBlockedByDesktop(mc.device, c, r, w, h);
    };

    for (size_t idx : order) {
        WidgetInstance& inst = *instances_[idx];
        inst.cfg.cols = std::clamp(inst.cfg.cols, 1, std::max(1, gridCols));
        inst.cfg.rows = std::clamp(inst.cfg.rows, 1, std::max(1, gridRows));
        const int maxCol = std::max(0, gridCols - inst.cfg.cols);
        const int maxRow = std::max(0, gridRows - inst.cfg.rows);

        int foundCol = 0;
        int foundRow = 0;
        bool found = false;
        for (int r = 0; r <= maxRow && !found; ++r) {
            for (int c = maxCol; c >= 0 && !found; --c) {
                if (!overlaps(c, r, inst.cfg.cols, inst.cfg.rows)) {
                    foundCol = c;
                    foundRow = r;
                    found = true;
                }
            }
        }
        placed.push_back(Placed{foundCol, foundRow, inst.cfg.cols, inst.cfg.rows});
        inst.cfg.monitor = mc.device;
        inst.cfg.col = foundCol;
        inst.cfg.row = foundRow;
        inst.cfg.offsetX = 0;
        inst.cfg.offsetY = 0;
    }

    // Positions only: widget state (tasks, memo text, settings) is untouched.
    OnDisplayChanged();
    SaveConfiguration();
    RefreshManager();
}

void WidgetHost::ShowManager() {
    if (!manager_) {
        manager_ = std::make_unique<ManagerWindow>(*this);
        manager_->Register(hInst_);
    }
    manager_->Show();
}

void WidgetHost::RefreshManager() {
    if (manager_) manager_->RefreshList();
}

const WidgetHost::WidgetInstance* WidgetHost::WidgetAt(size_t index) const {
    if (index >= instances_.size()) return nullptr;
    return instances_[index].get();
}

void WidgetHost::HandleTrayCommand(int commandId) {
    if (commandId >= IDM_TRAY_ADD_FIRST) {
        const std::vector<WidgetTypeInfo> types = WidgetRegistry::Instance().Types();
        const size_t index = static_cast<size_t>(commandId - IDM_TRAY_ADD_FIRST);
        if (index < types.size()) AddWidget(types[index].type);
        return;
    }

    switch (commandId) {
        case IDM_TRAY_OPEN_MANAGER:
            ShowManager();
            break;
        case IDM_TRAY_TOGGLE_VISIBILITY:
            SetAllWidgetsVisible(!widgetsVisible_);
            break;
        case IDM_TRAY_TOGGLE_LOCKS:
            SetAllWidgetsLocked(!AllWidgetsLocked());
            break;
        case IDM_TRAY_RESET_LAYOUT:
            ResetDefaultLayout();
            break;
        case IDM_TRAY_RESCAN_ICONS:
            RefreshDesktopIcons(true);
            break;
        case IDM_TRAY_OPEN_DATA_FOLDER: {
            EnsureConfigDirectory();
            const std::wstring path = ConfigDirectory();
            if (!path.empty()) {
                const HINSTANCE result = ::ShellExecuteW(nullptr, L"open", path.c_str(),
                                                         nullptr, nullptr, SW_SHOWNORMAL);
                if (reinterpret_cast<INT_PTR>(result) <= 32) {
                    Log(L"Failed to open the Nordic Widgets data folder");
                    ::MessageBoxW(hostHwnd_, L"Could not open the Nordic Widgets data folder.",
                                  L"Nordic Widgets", MB_OK | MB_ICONWARNING);
                }
            }
            break;
        }
        case IDM_TRAY_OPEN_LOG_FILE: {
            const std::wstring path = LogFilePath();
            if (!path.empty() && ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
                const HINSTANCE result = ::ShellExecuteW(nullptr, L"open", path.c_str(),
                                                         nullptr, nullptr, SW_SHOWNORMAL);
                if (reinterpret_cast<INT_PTR>(result) <= 32) {
                    Log(L"Failed to open the Nordic Widgets log file");
                    ::MessageBoxW(hostHwnd_, L"Could not open the log file.",
                                  L"Nordic Widgets", MB_OK | MB_ICONWARNING);
                }
            } else {
                ::MessageBoxW(hostHwnd_, L"The log file does not exist yet.",
                              L"Nordic Widgets", MB_OK | MB_ICONINFORMATION);
            }
            break;
        }
        case IDM_TRAY_QUIT:
            RequestQuit();
            break;
        default:
            break;
    }
}

bool WidgetHost::ConfirmRemoveWithUserData(const WidgetInstance& inst, HWND owner) {
    if (!inst.widget || !inst.widget->HasUserData()) return true;
    const std::wstring text =
        L"Remove this " + inst.cfg.type +
        L" widget?\n\nIt contains saved content (tasks or memo text) that will be deleted "
        L"permanently.";
    const int answer = ::MessageBoxW(owner, text.c_str(), L"Nordic Widgets",
                                     MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
    return answer == IDYES;
}

// ===========================================================================
// Display / shell change handling
// ===========================================================================

void WidgetHost::OnDisplayChanged() {
    if (!started_ || pointer_.mode == PointerState::Mode::Dragging) return;
    bool changed = false;

    for (auto& up : instances_) {
        WidgetInstance& inst = *up;
        if (!inst.hwnd || !inst.widget || !::IsWindow(inst.hwnd)) continue;

        const MonitorContext mc = ResolveMonitor(inst.cfg.monitor);
        const int oldCol = inst.cfg.col;
        const int oldRow = inst.cfg.row;
        const int oldOffsetX = inst.cfg.offsetX;
        const int oldOffsetY = inst.cfg.offsetY;
        const UINT oldDpi = inst.cfg.dpi;
        const int newW = inst.cfg.cols * mc.cellW;
        const int newH = inst.cfg.rows * mc.cellH;
        NormalizeWidgetPosition(inst.cfg, mc);
        const int sx = mc.work.left + inst.cfg.col * mc.cellW + inst.cfg.offsetX;
        const int sy = mc.work.top + inst.cfg.row * mc.cellH + inst.cfg.offsetY;

        RECT wr{};
        ::GetWindowRect(inst.hwnd, &wr);
        const bool moved = (wr.left != sx || wr.top != sy || (wr.right - wr.left) != newW ||
                            (wr.bottom - wr.top) != newH);
        const bool resized = (newW != inst.pxW || newH != inst.pxH || mc.dpi != oldDpi);
        const bool cfgChanged = (inst.cfg.monitor != mc.device || inst.cfg.col != oldCol ||
                                 inst.cfg.row != oldRow || inst.cfg.offsetX != oldOffsetX ||
                                 inst.cfg.offsetY != oldOffsetY || mc.dpi != oldDpi);
        if (!moved && !resized && !cfgChanged) continue;

        MoveWidgetTo(inst, sx, sy, newW, newH, false);
        if (resized) {
            inst.pxW = newW;
            inst.pxH = newH;
            ApplyWindowRegion(inst.hwnd, newW, newH, mc.dpi);
            inst.widget->Resize(newW, newH, mc.dpi);
        }
        changed = true;
    }

    // Display scaling / resolution / icon spacing may have changed the desktop icon layout.
    if (started_) RefreshDesktopIcons(true);

    if (changed) {
        SaveConfiguration();
        RefreshManager();
    }
}

void WidgetHost::OnShellRestarted() {
    Log(L"TaskbarCreated received - Explorer restarted");
    InlineEditor::Close(true);
    ResetPointer();
    shellRetryCount_ = 0;
    if (hostHwnd_) ::SetTimer(hostHwnd_, kRetryTimerId, 400, nullptr);
}

void WidgetHost::OnShellRetry() {
    adapter_.Acquire();
    const bool layerReady = !adapter_.usingFallback();
    if (!layerReady && shellRetryCount_ < 12) {
        ++shellRetryCount_;  // still starting up - the 400 ms timer keeps firing
        return;
    }
    if (hostHwnd_) ::KillTimer(hostHwnd_, kRetryTimerId);
    shellRetryCount_ = 0;
    Log(std::wstring(L"Desktop layer after shell restart: ") + adapter_.ModeName() +
        (adapter_.usingFallback() ? L" (desktop host not restored - fallback windows)" : L""));
    tray_.ReAdd();
    RefreshDesktopIcons(true);
    // Child windows of the old Progman/WorkerW were destroyed with Explorer: rebuild them.
    // Widget state (tasks, memo text) is saved before destroying and restored afterwards.
    RecreateAllWindows();
    LogDesktopDiagnostics(L"shell-restart");
    RefreshManager();
}

// ===========================================================================
// Desktop-layer diagnostics
// ===========================================================================

void WidgetHost::LogDesktopDiagnostics(const wchar_t* context) {
    std::wstring msg = std::wstring(L"Desktop diagnostics [") + context + L"]: mode=" +
                       adapter_.ModeName() + L"; ";
    if (adapter_.host()) {
        msg += desktopdiag::DescribeHierarchy(adapter_.host());
    } else {
        msg += L"host=<none> (fallback: bottom-most popup tool windows)";
    }
    Log(msg);

    const HWND host = adapter_.host();
    const int defViewZ = host ? desktopdiag::ZOrderIndex(
                                    ::FindWindowExW(host, nullptr, L"SHELLDLL_DefView", nullptr))
                              : -1;
    for (size_t i = 0; i < instances_.size(); ++i) {
        const WidgetInstance& inst = *instances_[i];
        if (!inst.hwnd || !::IsWindow(inst.hwnd)) continue;
        RECT wr{};
        ::GetWindowRect(inst.hwnd, &wr);
        const int z = desktopdiag::ZOrderIndex(inst.hwnd);
        const wchar_t* relation = L"n/a";
        if (host && z >= 0) {
            if (defViewZ < 0) relation = L"above DefView (absent)";
            else relation = (z < defViewZ) ? L"above DefView" : L"BELOW DefView";
        }
        wchar_t buf[256]{};
        std::swprintf(buf, 256, L"widget[%u] %ls hwnd=0x%p parent=%ls z=%d (%ls) rect=(%ld,%ld)-(%ld,%ld)",
                      static_cast<unsigned>(i), inst.cfg.type.c_str(), static_cast<void*>(inst.hwnd),
                      desktopdiag::WindowClass(::GetParent(inst.hwnd)).c_str(), z, relation,
                      wr.left, wr.top, wr.right, wr.bottom);
        Log(buf);
    }
}

// ===========================================================================
// Tray icon & context menus
// ===========================================================================

void WidgetHost::OnTrayMessage(WPARAM wParam, LPARAM lParam) {
    const UINT event = LOWORD(lParam);
    if (event == WM_CONTEXTMENU || event == WM_RBUTTONUP) {
        ShowTrayMenu(GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam));
    } else if (event == NIN_SELECT || event == NIN_KEYSELECT) {
        ShowManager();
    }
}

void WidgetHost::ShowTrayMenu(int screenX, int screenY) {
    HMENU menu = ::CreatePopupMenu();
    if (!menu) return;
    ::AppendMenuW(menu, MF_STRING, IDM_TRAY_OPEN_MANAGER, L"Open Manager");
    ::SetMenuDefaultItem(menu, IDM_TRAY_OPEN_MANAGER, FALSE);
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    // "Add Widget" submenu is populated dynamically from WidgetRegistry, so newly
    // registered types appear automatically (Weather remains absent until implemented).
    HMENU addMenu = ::CreatePopupMenu();
    if (addMenu) {
        const std::vector<WidgetTypeInfo> types = WidgetRegistry::Instance().Types();
        for (size_t i = 0; i < types.size(); ++i) {
            ::AppendMenuW(addMenu, MF_STRING, IDM_TRAY_ADD_FIRST + static_cast<UINT>(i),
                          types[i].displayName.c_str());
        }
        ::AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(addMenu), L"Add Widget");
    }
    HMENU desktopMenu = ::CreatePopupMenu();
    if (desktopMenu) {
        const UINT widgetFlags = instances_.empty() ? MF_GRAYED : MF_STRING;
        ::AppendMenuW(desktopMenu, widgetFlags, IDM_TRAY_TOGGLE_VISIBILITY,
                      widgetsVisible_ ? L"Hide All Widgets" : L"Show All Widgets");
        ::AppendMenuW(desktopMenu, widgetFlags, IDM_TRAY_TOGGLE_LOCKS,
                      AllWidgetsLocked() ? L"Unlock All Widgets" : L"Lock All Widgets");
        ::AppendMenuW(desktopMenu, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(desktopMenu, widgetFlags, IDM_TRAY_RESET_LAYOUT,
                      L"Reset Default Layout");
        ::AppendMenuW(desktopMenu, MF_STRING, IDM_TRAY_RESCAN_ICONS,
                      L"Rescan Desktop Icons");
        ::AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(desktopMenu), L"Desktop");
    }

    HMENU toolsMenu = ::CreatePopupMenu();
    if (toolsMenu) {
        ::AppendMenuW(toolsMenu, MF_STRING, IDM_TRAY_OPEN_DATA_FOLDER, L"Open Data Folder");
        ::AppendMenuW(toolsMenu, MF_STRING, IDM_TRAY_OPEN_LOG_FILE, L"Open Log File");
        ::AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(toolsMenu), L"Tools");
    }

    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, IDM_TRAY_QUIT, L"Quit Nordic Widgets");

    ::SetForegroundWindow(hostHwnd_);
    const UINT cmd = ::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                        screenX, screenY, hostHwnd_, nullptr);
    ::DestroyMenu(menu);
    ::PostMessageW(hostHwnd_, WM_NULL, 0, 0);
    if (cmd) HandleTrayCommand(static_cast<int>(cmd));
}

void WidgetHost::ShowWidgetContextMenu(WidgetInstance& inst, POINT screenPt) {
    size_t index = static_cast<size_t>(-1);
    for (size_t i = 0; i < instances_.size(); ++i) {
        if (instances_[i].get() == &inst) {
            index = i;
            break;
        }
    }
    if (index == static_cast<size_t>(-1)) return;

    HMENU menu = ::CreatePopupMenu();
    if (!menu) return;
    ::AppendMenuW(menu, MF_STRING, 1, inst.cfg.locked ? L"Unlock position" : L"Lock position");
    ::AppendMenuW(menu, MF_STRING, 2, L"Remove this widget");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, 3, L"Open Nordic Widgets Manager");

    ::SetForegroundWindow(hostHwnd_);
    const UINT cmd = ::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                        screenPt.x, screenPt.y, hostHwnd_, nullptr);
    ::DestroyMenu(menu);
    ::PostMessageW(hostHwnd_, WM_NULL, 0, 0);

    switch (cmd) {
        case 1: ToggleLock(index); break;
        case 2:
            if (ConfirmRemoveWithUserData(inst, hostHwnd_)) RemoveWidget(index);
            break;
        case 3: ShowManager(); break;
        default: break;
    }
}

// ===========================================================================
// Host message window
// ===========================================================================

LRESULT CALLBACK WidgetHost::HostProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* host = static_cast<WidgetHost*>(cs->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(host));
        return TRUE;
    }
    auto* host = reinterpret_cast<WidgetHost*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!host) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return host->OnHostMessage(msg, wp, lp);
}

LRESULT WidgetHost::OnHostMessage(UINT msg, WPARAM wp, LPARAM lp) {
    if (taskbarCreatedMsg_ && msg == taskbarCreatedMsg_) {
        OnShellRestarted();
        return 0;
    }
    switch (msg) {
        case kMsgShowManager:
            ShowManager();
            return 0;
        case kMsgTray:
            OnTrayMessage(wp, lp);
            return 0;
        case WM_TIMECHANGE:
            for (auto& up : instances_) {
                if (up->widget) up->widget->OnSystemTimeChanged();
            }
            return 0;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DPICHANGED:
            OnDisplayChanged();
            return 0;
        case WM_FONTCHANGE:
            FontManager::InvalidateCache();
            Log(L"UI font: " + FontManager::DescribeSelection());
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND ||
                wp == PBT_APMRESUMECRITICAL) {
                for (auto& up : instances_) {
                    if (up->widget) up->widget->OnSystemTimeChanged();
                }
                OnDisplayChanged();
            }
            return TRUE;
        case WM_TIMER:
            if (wp == kRetryTimerId) {
                OnShellRetry();
                return 0;
            }
            break;
        case WM_QUERYENDSESSION:
            InlineEditor::Close(true);
            SaveConfiguration();
            return TRUE;
        case WM_ENDSESSION:
            if (wp) SaveConfiguration();
            return 0;
        case WM_CLOSE:
            if (hostHwnd_) ::DestroyWindow(hostHwnd_);
            return 0;
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return ::DefWindowProcW(hostHwnd_, msg, wp, lp);
}

// ===========================================================================
// Pointer routing
// ===========================================================================

void WidgetHost::ResetPointer() {
    pointer_ = PointerState{};
}

void WidgetHost::PointerDown(WidgetInstance* inst, HWND hwnd, POINT clientPt) {
    if (!inst || !inst->widget) return;
    if (InlineEditor::IsOpen() && !InlineEditor::IsOpenForWidget(hwnd)) {
        InlineEditor::Close(true);
    }
    // Capture first: widgets that open the InlineEditor popup release the capture, so
    // after OnPointerDown returns we can tell from GetCapture() whether the pointer is
    // still owned by this widget window.
    ::SetCapture(hwnd);

    // Interactive controls get the press first. Locking only disables dragging, never
    // the widget's own interactions.
    if (inst->widget->OnPointerDown(clientPt, false)) {
        if (::GetCapture() == hwnd) {
            pointer_ = PointerState{};
            pointer_.mode = PointerState::Mode::Widget;
            pointer_.inst = inst;
            pointer_.downClient = clientPt;
            pointer_.lastClient = clientPt;
        } else {
            ResetPointer();  // the widget opened its editor popup
        }
        return;
    }

    if (inst->cfg.locked) {  // non-interactive area of a locked widget: do nothing
        if (::GetCapture() == hwnd) ::ReleaseCapture();
        return;
    }

    POINT screenPt = clientPt;
    ::ClientToScreen(hwnd, &screenPt);
    RECT wr{};
    ::GetWindowRect(hwnd, &wr);
    pointer_ = PointerState{};
    pointer_.mode = PointerState::Mode::DragPending;
    pointer_.inst = inst;
    pointer_.downClient = clientPt;
    pointer_.lastClient = clientPt;
    pointer_.downScreen = screenPt;
    pointer_.startLeft = wr.left;
    pointer_.startTop = wr.top;
    pointer_.startW = wr.right - wr.left;
    pointer_.startH = wr.bottom - wr.top;
    if (::GetCapture() != hwnd) ::SetCapture(hwnd);
}

void WidgetHost::PointerMove(WidgetInstance* inst, HWND hwnd, POINT clientPt) {
    if (pointer_.inst != inst) return;
    switch (pointer_.mode) {
        case PointerState::Mode::Widget:
            pointer_.lastClient = clientPt;
            if (inst->widget) inst->widget->OnPointerMove(clientPt);
            break;

        case PointerState::Mode::DragPending:
        case PointerState::Mode::Dragging: {
            POINT screenPt = clientPt;
            ::ClientToScreen(hwnd, &screenPt);
            const int dx = screenPt.x - pointer_.downScreen.x;
            const int dy = screenPt.y - pointer_.downScreen.y;
            if (pointer_.mode == PointerState::Mode::DragPending) {
                // System drag threshold: a plain click never moves the widget.
                const int tx = std::max(4, static_cast<int>(::GetSystemMetrics(SM_CXDRAG)));
                const int ty = std::max(4, static_cast<int>(::GetSystemMetrics(SM_CYDRAG)));
                if (std::abs(dx) < tx && std::abs(dy) < ty) return;
                pointer_.mode = PointerState::Mode::Dragging;
            }
            MoveWidgetTo(*inst, pointer_.startLeft + dx, pointer_.startTop + dy, pointer_.startW,
                         pointer_.startH, false);
            break;
        }

        default:
            break;
    }
}

void WidgetHost::PointerUp(WidgetInstance* inst, HWND hwnd, POINT clientPt) {
    if (pointer_.inst != inst) return;
    const PointerState::Mode mode = pointer_.mode;
    pointer_.inst = nullptr;
    pointer_.mode = PointerState::Mode::None;
    if (::GetCapture() == hwnd) ::ReleaseCapture();

    if (mode == PointerState::Mode::Widget) {
        if (inst && inst->widget) inst->widget->OnPointerUp(clientPt);
    } else if (mode == PointerState::Mode::Dragging) {
        FinishDrag(inst);
    }
    // DragPending -> a click on a non-interactive area: nothing happens, nothing moves.
}

void WidgetHost::PointerCaptureLost(WidgetInstance* inst, HWND /*hwnd*/) {
    if (pointer_.inst != inst) return;
    const PointerState::Mode mode = pointer_.mode;
    const POINT last = pointer_.lastClient;
    pointer_.inst = nullptr;
    pointer_.mode = PointerState::Mode::None;
    if (mode == PointerState::Mode::Widget) {
        if (inst && inst->widget) inst->widget->OnPointerUp(last);
    } else if (mode == PointerState::Mode::Dragging) {
        FinishDrag(inst);
    }
}

void WidgetHost::FinishDrag(WidgetInstance* inst) {
    if (!inst || !inst->hwnd || !::IsWindow(inst->hwnd)) return;
    if (::GetCapture() == inst->hwnd) ::ReleaseCapture();

    // Moving a widget refreshes the desktop icon occupancy map before snapping.
    RefreshDesktopIcons(true);

    RECT wr{};
    ::GetWindowRect(inst->hwnd, &wr);
    const POINT center{(wr.left + wr.right) / 2, (wr.top + wr.bottom) / 2};
    const MonitorContext mc = MonitorAtPoint(center);

    const int newW = inst->cfg.cols * mc.cellW;
    const int newH = inst->cfg.rows * mc.cellH;
    const int maxX = std::max<int>(mc.work.left, mc.work.right - newW);
    const int maxY = std::max<int>(mc.work.top, mc.work.bottom - newH);
    const int desiredX = std::clamp<int>(wr.left, mc.work.left, maxX);
    const int desiredY = std::clamp<int>(wr.top, mc.work.top, maxY);

    int sx = 0;
    int sy = 0;
    if (!FindFreePixelPosition(mc, inst, newW, newH, desiredX, desiredY, sx, sy)) {
        // No legal position anywhere on this monitor (extremely crowded desktop or the
        // widget is larger than the work area): keep the previous saved position.
        const MonitorContext oldMc = ResolveMonitor(inst->cfg.monitor);
        const int oldW = inst->cfg.cols * oldMc.cellW;
        const int oldH = inst->cfg.rows * oldMc.cellH;
        const int oldX = oldMc.work.left + inst->cfg.col * oldMc.cellW + inst->cfg.offsetX;
        const int oldY = oldMc.work.top + inst->cfg.row * oldMc.cellH + inst->cfg.offsetY;
        MoveWidgetTo(*inst, oldX, oldY, oldW, oldH, true);
        if (oldW != inst->pxW || oldH != inst->pxH) {
            inst->pxW = oldW;
            inst->pxH = oldH;
            ApplyWindowRegion(inst->hwnd, oldW, oldH, oldMc.dpi);
            if (inst->widget) inst->widget->Resize(oldW, oldH, oldMc.dpi);
        }
        SaveConfiguration();
        RefreshManager();
        return;
    }

    const UINT oldDpi = inst->cfg.dpi;
    SetWidgetPixelPosition(inst->cfg, mc, sx, sy);

    MoveWidgetTo(*inst, sx, sy, newW, newH, true);

    if (newW != inst->pxW || newH != inst->pxH || mc.dpi != oldDpi) {
        inst->pxW = newW;
        inst->pxH = newH;
        ApplyWindowRegion(inst->hwnd, newW, newH, mc.dpi);
        if (inst->widget) inst->widget->Resize(newW, newH, mc.dpi);
    }

    SaveConfiguration();
    RefreshManager();
}

// ===========================================================================
// Widget windows
// ===========================================================================

LRESULT CALLBACK WidgetHost::WidgetProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* inst = static_cast<WidgetInstance*>(cs->lpCreateParams);
        if (!inst || !inst->host) return FALSE;
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(inst));
        inst->hwnd = hwnd;
        return TRUE;
    }
    auto* inst = reinterpret_cast<WidgetInstance*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!inst || !inst->host) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return inst->host->OnWidgetMessage(inst, hwnd, msg, wp, lp);
}

LRESULT WidgetHost::OnWidgetMessage(WidgetInstance* inst, HWND hwnd, UINT msg, WPARAM wp,
                                    LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = ::BeginPaint(hwnd, &ps);
            if (dc && inst && inst->widget) inst->widget->Paint(dc, ps.rcPaint);
            ::EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_TIMER:
            if (inst && inst->widget) inst->widget->OnTimer(wp);
            return 0;

        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            PointerDown(inst, hwnd, pt);
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            PointerMove(inst, hwnd, pt);
            return 0;
        }

        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            PointerUp(inst, hwnd, pt);
            return 0;
        }

        case WM_CAPTURECHANGED:
            PointerCaptureLost(inst, hwnd);
            return 0;

        case WM_MOUSEWHEEL: {
            if (!inst || !inst->widget) return 0;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};  // WM_MOUSEWHEEL: screen coords
            ::ScreenToClient(hwnd, &pt);
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (delta == 0) return 0;
            inst->widget->OnMouseWheel(delta, pt);
            return 0;
        }

        case WM_RBUTTONUP: {
            if (!inst || !inst->widget) break;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (inst->widget->OnContextMenu(pt)) return 0;
            POINT screenPt = pt;
            ::ClientToScreen(hwnd, &screenPt);
            ShowWidgetContextMenu(*inst, screenPt);
            return 0;
        }

        case WM_WINDOWPOSCHANGING: {
            // Fallback layer only: keep the widget at the very bottom of the z-order.
            if (adapter_.usingFallback()) {
                auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
                if (pos && !(pos->flags & SWP_NOZORDER)) pos->hwndInsertAfter = HWND_BOTTOM;
            }
            break;
        }

        case WM_DESTROY:
            if (inst && inst->dropRegistered) {
                ::RevokeDragDrop(hwnd);
                inst->dropRegistered = false;
            }
            return 0;

        case WM_NCDESTROY:
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return ::DefWindowProcW(hwnd, msg, wp, lp);

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

// ===========================================================================
// IDropTarget - reject every drop
// ===========================================================================

HRESULT STDMETHODCALLTYPE WidgetHost::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IDropTarget) {
        *ppv = static_cast<IDropTarget*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE WidgetHost::AddRef() {
    return static_cast<ULONG>(::InterlockedIncrement(&refCount_));
}

ULONG STDMETHODCALLTYPE WidgetHost::Release() {
    const LONG value = ::InterlockedDecrement(&refCount_);
    return value < 0 ? 0u : static_cast<ULONG>(value);
}

HRESULT STDMETHODCALLTYPE WidgetHost::DragEnter(IDataObject* /*dataObject*/, DWORD /*keyState*/,
                                                POINTL /*pt*/, DWORD* effect) {
    // Refuse everything: desktop files/shortcuts must never be opened, executed or
    // imported by dropping them onto a widget.
    if (effect) *effect = DROPEFFECT_NONE;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE WidgetHost::DragOver(DWORD /*keyState*/, POINTL /*pt*/, DWORD* effect) {
    if (effect) *effect = DROPEFFECT_NONE;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE WidgetHost::DragLeave() {
    return S_OK;
}

HRESULT STDMETHODCALLTYPE WidgetHost::Drop(IDataObject* /*dataObject*/, DWORD /*keyState*/,
                                           POINTL /*pt*/, DWORD* effect) {
    if (effect) *effect = DROPEFFECT_NONE;
    return S_OK;
}

}  // namespace nw
