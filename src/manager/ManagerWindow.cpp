#include "manager/ManagerWindow.h"

#include "core/Autostart.h"
#include "core/FontManager.h"
#include "core/GridMetrics.h"
#include "core/WidgetHost.h"
#include "core/WidgetRegistry.h"

namespace nw {

namespace {

using GetDpiForWindowFn = UINT(WINAPI*)(HWND);

UINT QueryWindowDpi(HWND hwnd) {
    static const GetDpiForWindowFn fn = [] {
        HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
        if (!user32) return static_cast<GetDpiForWindowFn>(nullptr);
        return reinterpret_cast<GetDpiForWindowFn>(::GetProcAddress(user32, "GetDpiForWindow"));
    }();
    if (fn && hwnd) {
        const UINT dpi = fn(hwnd);
        if (dpi > 0) return dpi;
    }
    return 96;
}

int CALLBACK SetFontProc(HWND child, LPARAM lParam) {
    ::SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(lParam), TRUE);
    return TRUE;
}

constexpr int kClientWidthDip = 540;
constexpr int kClientHeightDip = 358;

}  // namespace

ManagerWindow::ManagerWindow(WidgetHost& host) : host_(host) {}

ManagerWindow::~ManagerWindow() {
    Destroy();
}

bool ManagerWindow::Register(HINSTANCE instance) {
    inst_ = instance;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &ManagerWindow::WndProcStatic;
    wc.hInstance = instance;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(::LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON),
                                               IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = kManagerWindowClass;
    if (!::RegisterClassExW(&wc)) {
        return ::GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    return true;
}

void ManagerWindow::Show() {
    if (!hwnd_) {
        dpi_ = QueryWindowDpi(nullptr);  // refined from WM_CREATE via GetDpiForWindow
        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        const DWORD exStyle = WS_EX_APPWINDOW;
        hwnd_ = ::CreateWindowExW(exStyle, kManagerWindowClass, L"Nordic Widgets Manager", style,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, nullptr, nullptr, inst_,
                                  this);
        if (!hwnd_) return;
    }
    RefreshList();
    ::ShowWindow(hwnd_, SW_SHOWNORMAL);
    ::UpdateWindow(hwnd_);
    ::SetForegroundWindow(hwnd_);
}

void ManagerWindow::Destroy() {
    if (hwnd_) {
        HWND h = hwnd_;
        hwnd_ = nullptr;
        if (::IsWindow(h)) ::DestroyWindow(h);
    }
    if (fontUi_) {
        ::DeleteObject(fontUi_);
        fontUi_ = nullptr;
    }
    ready_ = false;
}

void ManagerWindow::CreateChildren() {
    const DWORD buttonStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | BS_CENTER;
    auto makeButton = [this, buttonStyle](const wchar_t* text, int id) -> HWND {
        return ::CreateWindowExW(0, L"BUTTON", text, buttonStyle, 0, 0, 10, 10, hwnd_,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst_, nullptr);
    };

    list_ = ::CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
            LVS_NOSORTHEADER,
        0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdList)), inst_, nullptr);
    ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    btnAdd_ = makeButton(L"+ Add Widget", kIdAdd);
    btnDelete_ = makeButton(L"Remove Selected", kIdDelete);
    btnLock_ = makeButton(L"Lock Position", kIdLock);
    btnReset_ = makeButton(L"Reset Default Layout", kIdReset);
    chkAutostart_ = ::CreateWindowExW(
        0, L"BUTTON", L"Start with Windows", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdAutostart)), inst_,
        nullptr);
    btnQuit_ = makeButton(L"Quit Nordic Widgets", kIdQuit);
    status_ = ::CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
                                0, 0, 10, 10, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdStatus)), inst_,
                                nullptr);

    CreateColumns();
    ready_ = true;
}

void ManagerWindow::CreateColumns() {
    if (!list_) return;
    while (ListView_DeleteColumn(list_, 0)) {
    }

    struct Column {
        const wchar_t* title;
        int widthDip;
        int format;
    };
    const Column columns[] = {
        {L"Widget", 120, LVCFMT_LEFT},
        {L"Monitor", 110, LVCFMT_LEFT},
        {L"Grid position", 160, LVCFMT_LEFT},
        {L"Locked", 80, LVCFMT_LEFT},
    };
    int index = 0;
    for (const Column& col : columns) {
        LVCOLUMNW lvc{};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT | LVCF_SUBITEM;
        lvc.fmt = col.format;
        lvc.cx = Dip(col.widthDip);
        lvc.pszText = const_cast<wchar_t*>(col.title);
        lvc.iSubItem = index;
        ::SendMessageW(list_, LVM_INSERTCOLUMNW, static_cast<WPARAM>(index),
                       reinterpret_cast<LPARAM>(&lvc));
        ++index;
    }
}

void ManagerWindow::ApplyFonts() {
    if (fontUi_) {
        ::DeleteObject(fontUi_);
        fontUi_ = nullptr;
    }
    fontUi_ = ::CreateFontW(-static_cast<int>(::MulDiv(9, static_cast<int>(dpi_), 72)), 0, 0, 0,
                            FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, FontManager::UiFamily());
    if (!fontUi_) return;
    ::EnumChildWindows(hwnd_, &SetFontProc, reinterpret_cast<LPARAM>(fontUi_));
    ::SendMessageW(hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(fontUi_), TRUE);
}

void ManagerWindow::Layout(int clientW, int clientH) {
    if (!ready_ || clientW <= 0 || clientH <= 0) return;

    const int margin = Dip(14);
    const int gap = Dip(8);
    const int rowH = Dip(30);
    const int statusH = Dip(18);
    const int contentW = std::max(Dip(300), clientW - margin * 2);
    const int listH = std::max(Dip(100), clientH - margin - Dip(12) - rowH - Dip(10) - rowH -
                                            Dip(10) - statusH - margin);

    ::MoveWindow(list_, margin, margin, contentW, listH, TRUE);

    // Row 1: [+ Add Widget] [Remove Selected] ................ [Lock/Unlock Position]
    const int y1 = margin + listH + Dip(12);
    int x = margin;
    const int wAdd = Dip(112);
    const int wDelete = Dip(128);
    ::MoveWindow(btnAdd_, x, y1, wAdd, rowH, TRUE);
    x += wAdd + gap;
    ::MoveWindow(btnDelete_, x, y1, wDelete, rowH, TRUE);
    x += wDelete + gap;
    const int wLock = std::max(Dip(120), margin + contentW - x);
    ::MoveWindow(btnLock_, x, y1, wLock, rowH, TRUE);

    // Row 2: [Reset Default Layout] [x] Start with Windows ............ [Quit Nordic Widgets]
    const int y2 = y1 + rowH + Dip(10);
    const int wReset = Dip(148);
    const int wQuit = Dip(138);
    ::MoveWindow(btnReset_, margin, y2, wReset, rowH, TRUE);
    const int chkX = margin + wReset + gap;
    const int chkW = std::max(Dip(140), (margin + contentW - wQuit - gap) - chkX);
    ::MoveWindow(chkAutostart_, chkX, y2 + Dip(5), chkW, rowH - Dip(6), TRUE);
    ::MoveWindow(btnQuit_, margin + contentW - wQuit, y2, wQuit, rowH, TRUE);

    // Row 3: desktop icon scan status line.
    const int y3 = y2 + rowH + Dip(8);
    ::MoveWindow(status_, margin, y3, contentW, statusH, TRUE);
}

int ManagerWindow::SelectedIndex() const {
    if (!list_) return -1;
    return ListView_GetNextItem(list_, -1, LVNI_SELECTED);
}

void ManagerWindow::RefreshList() {
    if (!list_ || !hwnd_) return;
    const int previousSelection = SelectedIndex();

    ::SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list_);

    const size_t count = host_.WidgetCount();
    for (size_t i = 0; i < count; ++i) {
        const WidgetHost::WidgetInstance* inst = host_.WidgetAt(i);
        if (!inst) continue;

        wchar_t typeText[64]{};
        WidgetTypeInfo info;
        const std::wstring& typeLabel =
            WidgetRegistry::Instance().Find(inst->cfg.type, info) ? info.displayName : inst->cfg.type;
        const size_t typeChars = std::min(typeLabel.size(), ARRAYSIZE(typeText) - 1);
        if (typeChars > 0) std::wmemcpy(typeText, typeLabel.data(), typeChars);
        typeText[typeChars] = L'\\0';

        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = static_cast<int>(i);
        item.iSubItem = 0;
        item.pszText = typeText;
        item.lParam = static_cast<LPARAM>(i);
        ::SendMessageW(list_, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));

        const std::wstring monitor = ShortMonitorName(inst->cfg.monitor);
        wchar_t grid[64]{};
        std::swprintf(grid, 64, L"col %d, row %d (%dx%d)", inst->cfg.col, inst->cfg.row,
                      inst->cfg.cols, inst->cfg.rows);
        const wchar_t* locked = inst->cfg.locked ? L"Yes" : L"No";

        auto setSubItem = [&](int sub, const wchar_t* text) {
            LVITEMW subItem{};
            subItem.mask = LVIF_TEXT;
            subItem.iItem = static_cast<int>(i);
            subItem.iSubItem = sub;
            subItem.pszText = const_cast<wchar_t*>(text);
            ::SendMessageW(list_, LVM_SETITEMTEXTW, static_cast<WPARAM>(i),
                           reinterpret_cast<LPARAM>(&subItem));
        };
        setSubItem(1, monitor.c_str());
        setSubItem(2, grid);
        setSubItem(3, locked);
    }

    ::SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    ::InvalidateRect(list_, nullptr, TRUE);

    if (previousSelection >= 0 && static_cast<size_t>(previousSelection) < count) {
        ListView_SetItemState(list_, previousSelection, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    }

    if (chkAutostart_) {
        ::CheckDlgButton(hwnd_, kIdAutostart, autostart::IsEnabled() ? BST_CHECKED : BST_UNCHECKED);
    }
    UpdateActionState();
    RefreshDesktopStatus();
}

void ManagerWindow::RefreshDesktopStatus() {
    if (status_ && hwnd_) {
        ::SetWindowTextW(status_, host_.DesktopIconStatus().c_str());
    }
}

void ManagerWindow::UpdateActionState() {
    if (!hwnd_ || !ready_) return;
    const int sel = SelectedIndex();
    if (btnDelete_) ::EnableWindow(btnDelete_, sel >= 0);
    if (btnLock_) {
        ::EnableWindow(btnLock_, sel >= 0);
        const WidgetHost::WidgetInstance* inst =
            sel >= 0 ? host_.WidgetAt(static_cast<size_t>(sel)) : nullptr;
        const wchar_t* label = (inst && inst->cfg.locked) ? L"Unlock Position" : L"Lock Position";
        ::SetWindowTextW(btnLock_, label);
    }
}

void ManagerWindow::ShowAddWidgetMenu() {
    if (!btnAdd_ || !hwnd_) return;
    const std::vector<WidgetTypeInfo> types = WidgetRegistry::Instance().Types();
    HMENU menu = ::CreatePopupMenu();
    if (!menu) return;
    for (size_t i = 0; i < types.size(); ++i) {
        ::AppendMenuW(menu, MF_STRING, static_cast<UINT>(i + 1), types[i].displayName.c_str());
    }

    RECT br{};
    ::GetWindowRect(btnAdd_, &br);
    const int x = br.left;
    const int y = br.bottom;
    const UINT cmd = ::TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD |
                                                  TPM_NONOTIFY,
                                        x, y, hwnd_, nullptr);
    ::DestroyMenu(menu);
    if (cmd >= 1 && static_cast<size_t>(cmd) <= types.size()) {
        host_.AddWidget(types[cmd - 1].type);
        RefreshList();
    }
}

void ManagerWindow::OnCommand(int id, int code) {
    (void)code;  // BTN_CLICKED == 0; only buttons/checkbox send WM_COMMAND here
    switch (id) {
        case kIdAdd:
            ShowAddWidgetMenu();
            break;
        case kIdDelete: {
            const int sel = SelectedIndex();
            if (sel < 0) {
                ::MessageBeep(MB_OK);
                break;
            }
            const size_t index = static_cast<size_t>(sel);
            if (host_.WidgetHasUserData(index)) {
                const int answer = ::MessageBoxW(
                    hwnd_,
                    L"Remove the selected widget?\n\nIt contains saved content (tasks or memo "
                    L"text) that will be deleted permanently.",
                    L"Nordic Widgets", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
                if (answer != IDYES) break;
            }
            host_.RemoveWidget(index);
            RefreshList();
            break;
        }
        case kIdLock: {
            const int sel = SelectedIndex();
            if (sel < 0) {
                ::MessageBeep(MB_OK);
                break;
            }
            host_.ToggleLock(static_cast<size_t>(sel));
            RefreshList();
            // Keep the same row selected after the refresh.
            ListView_SetItemState(list_, sel, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
            UpdateActionState();
            break;
        }
        case kIdReset:
            host_.ResetDefaultLayout();
            RefreshList();
            break;
        case kIdQuit:
            host_.RequestQuit();
            break;
        case kIdAutostart: {
            const bool want = (::IsDlgButtonChecked(hwnd_, kIdAutostart) == BST_CHECKED);
            if (!autostart::SetEnabled(want)) {
                ::MessageBoxW(hwnd_,
                              L"Could not update the per-user startup entry "
                              L"(HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run).",
                              L"Nordic Widgets", MB_ICONWARNING | MB_OK);
                ::CheckDlgButton(hwnd_, kIdAutostart,
                                 autostart::IsEnabled() ? BST_CHECKED : BST_UNCHECKED);
            }
            break;
        }
        default:
            break;
    }
}

LRESULT CALLBACK ManagerWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* self = static_cast<ManagerWindow*>(cs->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
        return TRUE;
    }
    auto* self = reinterpret_cast<ManagerWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return self->WndProc(msg, wp, lp);
}

LRESULT ManagerWindow::WndProc(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            dpi_ = QueryWindowDpi(hwnd_);
            CreateChildren();
            ApplyFonts();
            RefreshList();

            // Size for the DIP-based client area and centre on the primary work area.
            RECT wr{0, 0, Dip(kClientWidthDip), Dip(kClientHeightDip)};
            const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_STYLE));
            const DWORD exStyle = static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
            ::AdjustWindowRectEx(&wr, style, FALSE, exStyle);
            const int winW = wr.right - wr.left;
            const int winH = wr.bottom - wr.top;

            RECT work{0, 0, 1024, 768};
            ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const int x = work.left + std::max(0L, ((work.right - work.left) - winW) / 2);
            const int y = work.top + std::max(0L, ((work.bottom - work.top) - winH) / 2);
            ::SetWindowPos(hwnd_, nullptr, x, y, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }

        case WM_SIZE: {
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            Layout(rc.right, rc.bottom);
            return 0;
        }

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            const RECT* suggested = reinterpret_cast<const RECT*>(lp);
            if (suggested) {
                ::SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                               suggested->right - suggested->left,
                               suggested->bottom - suggested->top,
                               SWP_NOZORDER | SWP_NOACTIVATE);
            }
            ApplyFonts();
            CreateColumns();
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            Layout(rc.right, rc.bottom);
            return 0;
        }

        case WM_COMMAND:
            OnCommand(LOWORD(wp), HIWORD(wp));
            return 0;

        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lp);
            if (hdr && hdr->idFrom == kIdList && hdr->code == LVN_ITEMCHANGED) {
                UpdateActionState();
            }
            return 0;
        }

        case WM_CLOSE:
            // Hide instead of destroying: the manager can be reopened instantly from the tray.
            ::ShowWindow(hwnd_, SW_HIDE);
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd_, msg, wp, lp);
}

}  // namespace nw
