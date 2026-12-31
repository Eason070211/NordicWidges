#include "InlineEditor.h"

#include "GdiUtil.h"
#include "Theme.h"

namespace nw {

namespace {

constexpr wchar_t kEditorClass[] = L"NordicWidgets.InlineEdit";
constexpr int kEditControlId = 1;

struct EditorState {
    HWND popup = nullptr;
    HWND edit = nullptr;
    HWND widgetHwnd = nullptr;
    HFONT font = nullptr;
    HBRUSH bgBrush = nullptr;
    bool multiline = false;
    bool closing = false;
    bool everActive = false;
    bool suppressChange = false;
    int pad = 6;
    std::wstring initialText;
    InlineEditor::TextFn onCommit;
    InlineEditor::CancelFn onCancel;
    InlineEditor::TextFn onChange;
};

EditorState g_ed;

using GetDpiForWindowFn = UINT(WINAPI*)(HWND);

UINT QueryDpi(HWND hwnd) {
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

std::wstring GetEditText(HWND edit) {
    std::wstring text;
    if (!edit || !::IsWindow(edit)) return text;
    const int len = ::GetWindowTextLengthW(edit);
    if (len <= 0) return text;
    text.resize(static_cast<size_t>(len) + 1);
    const int copied = ::GetWindowTextW(edit, text.data(), len + 1);
    text.resize(copied > 0 ? static_cast<size_t>(copied) : 0);
    return text;
}

// EDIT controls expect CRLF line breaks; stored text may contain bare LF.
std::wstring ToCrLf(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size() + 8);
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'\n' && (i == 0 || in[i - 1] != L'\r')) out.push_back(L'\r');
        out.push_back(in[i]);
    }
    return out;
}

// Sets the initial text and selection once the EDIT control already has its final
// width. Doing this in WM_CREATE (when the edit was still at its placeholder size)
// made the EDIT compute a horizontal scroll offset for that tiny width; that offset
// survived the later resize, so the editor opened scrolled sideways and only snapped
// back after a click reset the caret/scroll state.
void ApplyInitialTextAndSelection() {
    if (!g_ed.edit) return;
    g_ed.suppressChange = true;
    const std::wstring initial = g_ed.multiline ? ToCrLf(g_ed.initialText) : g_ed.initialText;
    ::SetWindowTextW(g_ed.edit, initial.c_str());
    g_ed.suppressChange = false;
    const int len = ::GetWindowTextLengthW(g_ed.edit);
    if (g_ed.multiline) {
        ::SendMessageW(g_ed.edit, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    } else {
        ::SendMessageW(g_ed.edit, EM_SETSEL, 0, -1);  // pre-select for quick replace
    }
    ::SendMessageW(g_ed.edit, EM_SCROLLCARET, 0, 0);
}

void LayoutEdit(HWND popup) {
    if (!g_ed.edit) return;
    // The popup is a plain WS_POPUP (the 1 px frame is painted, not a WS_BORDER), so the
    // client area equals the window area. During WM_CREATE GetClientRect can still report
    // 0x0 before the initial size is applied; using the window rect (with the client rect
    // as a sanity check once valid) keeps the EDIT child full width from the start.
    // Previously the edit kept an 8 px width, so a selected/typed string scrolled to the
    // caret and showed only the last half character.
    int w = 0;
    int h = 0;
    RECT cr{};
    if (::GetClientRect(popup, &cr)) {
        w = cr.right - cr.left;
        h = cr.bottom - cr.top;
    }
    if (w <= 0 || h <= 0) {
        RECT wr{};
        ::GetWindowRect(popup, &wr);
        w = wr.right - wr.left;
        h = wr.bottom - wr.top;
    }
    const int padX = g_ed.pad;
    const int padY = std::max(2, g_ed.pad / 2);
    ::MoveWindow(g_ed.edit, padX, padY, std::max(8, w - padX * 2), std::max(8, h - padY * 2), TRUE);
}

LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR /*id*/,
                                  DWORD_PTR /*ref*/) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) {
            if (!g_ed.multiline) {
                InlineEditor::Close(true);  // single-line: Enter commits
                return 0;
            }
            if (::GetKeyState(VK_CONTROL) & 0x8000) {
                InlineEditor::Close(true);  // multi-line: Ctrl+Enter commits
                return 0;
            }
        } else if (wp == VK_ESCAPE) {
            // Single-line: Escape cancels. Multi-line: Escape commits (already autosaved).
            InlineEditor::Close(g_ed.multiline);
            return 0;
        }
    }
    return ::DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK EditorProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            const UINT dpi = QueryDpi(hwnd);
            g_ed.popup = hwnd;
            g_ed.pad = theme::ScaleDip(6, dpi);
            g_ed.bgBrush = ::CreateSolidBrush(theme::kSoftIvory);
            const int fontPx = theme::ScaleDip(g_ed.multiline ? 12 : 13, dpi);
            g_ed.font = gdi::CreateUiFont(fontPx, theme::kWeightRegular, L"Segoe UI");
            if (g_ed.font == nullptr) {
                g_ed.font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
            }

            DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_LEFT;
            if (g_ed.multiline) {
                style |= ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
            } else {
                style |= ES_AUTOHSCROLL;
            }
            g_ed.edit = ::CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, hwnd,
                                          reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditControlId)),
                                          nullptr, nullptr);
            if (g_ed.edit) {
                ::SendMessageW(g_ed.edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_ed.font), FALSE);
                ::SetWindowSubclass(g_ed.edit, &EditSubclassProc, 1, 0);
            }
            LayoutEdit(hwnd);
            // Text and selection are applied by InlineEditor::Open() after the popup has
            // been created with its final size and LayoutEdit() has run - see
            // ApplyInitialTextAndSelection().
            return 0;
        }

        case WM_SIZE:
            LayoutEdit(hwnd);
            return 0;

        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wp);
            if (dc) {
                ::SetTextColor(dc, theme::kCharcoal);
                ::SetBkColor(dc, theme::kSoftIvory);
            }
            return reinterpret_cast<LRESULT>(g_ed.bgBrush ? g_ed.bgBrush
                                                          : ::GetStockObject(WHITE_BRUSH));
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = ::BeginPaint(hwnd, &ps);
            if (dc) {
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                if (g_ed.bgBrush) ::FillRect(dc, &rc, g_ed.bgBrush);
                HBRUSH border = ::CreateSolidBrush(theme::kMutedSage);
                if (border) {
                    ::FrameRect(dc, &rc, border);
                    ::DeleteObject(border);
                }
            }
            ::EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_COMMAND: {
            if (LOWORD(wp) == kEditControlId && HIWORD(wp) == EN_CHANGE && !g_ed.suppressChange &&
                !g_ed.closing && g_ed.onChange) {
                const std::wstring text = GetEditText(g_ed.edit);
                if (g_ed.onChange) g_ed.onChange(text);
            }
            return 0;
        }

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_ACTIVE) {
                g_ed.everActive = true;
            } else if (LOWORD(wp) == WA_INACTIVE && g_ed.everActive && !g_ed.closing) {
                InlineEditor::Close(true);  // focus moved elsewhere: keep what was typed
            }
            return 0;

        case WM_CLOSE:
            InlineEditor::Close(true);
            return 0;

        case WM_NCDESTROY: {
            // Safety net: if the popup was destroyed through its owner (host shutdown),
            // release the shared state and GDI objects here.
            if (g_ed.popup == hwnd) {
                HFONT font = g_ed.font;
                HBRUSH brush = g_ed.bgBrush;
                g_ed = EditorState{};
                if (font && font != ::GetStockObject(DEFAULT_GUI_FONT)) ::DeleteObject(font);
                if (brush) ::DeleteObject(brush);
            }
            return ::DefWindowProcW(hwnd, msg, wp, lp);
        }

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

void InlineEditor::Open(HWND ownerHost, HWND widgetHwnd, const RECT& rectScreen,
                        const std::wstring& initial, bool multiline, TextFn onCommit,
                        CancelFn onCancel, TextFn onChange) {
    if (g_ed.popup) Close(true);

    // A widget may still hold the mouse capture from the click that opened this editor.
    // Release it so the popup's EDIT control receives normal mouse input.
    if (::GetCapture()) ::ReleaseCapture();

    static bool registered = false;
    HINSTANCE inst = static_cast<HINSTANCE>(::GetModuleHandleW(nullptr));
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &EditorProc;
        wc.hInstance = inst;
        wc.hCursor = ::LoadCursorW(nullptr, IDC_IBEAM);
        wc.lpszClassName = kEditorClass;
        if (::RegisterClassExW(&wc)) registered = true;
    }

    g_ed = EditorState{};
    g_ed.widgetHwnd = widgetHwnd;
    g_ed.multiline = multiline;
    g_ed.initialText = initial;
    g_ed.onCommit = std::move(onCommit);
    g_ed.onCancel = std::move(onCancel);
    g_ed.onChange = std::move(onChange);

    RECT rc = rectScreen;
    HMONITOR mon = ::MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && ::GetMonitorInfoW(mon, &mi)) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (rc.left < mi.rcWork.left) rc.left = mi.rcWork.left;
        if (rc.top < mi.rcWork.top) rc.top = mi.rcWork.top;
        if (rc.left + w > mi.rcWork.right) rc.left = std::max<LONG>(mi.rcWork.left, mi.rcWork.right - w);
        if (rc.top + h > mi.rcWork.bottom) rc.top = std::max<LONG>(mi.rcWork.top, mi.rcWork.bottom - h);
        rc.right = rc.left + w;
        rc.bottom = rc.top + h;
    }

    HWND popup = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kEditorClass, L"", WS_POPUP,
                                   rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                                   ownerHost, nullptr, inst, nullptr);
    if (!popup) {
        g_ed = EditorState{};
        return;
    }
    // CreateWindowExW has applied the final popup size: lay the EDIT out first, then
    // set text/selection so the EDIT calculates its caret and scroll position for the
    // full width from the very beginning.
    LayoutEdit(popup);
    ApplyInitialTextAndSelection();
    ::ShowWindow(popup, SW_SHOW);
    ::SetForegroundWindow(popup);
    if (::GetForegroundWindow() != popup) {
        // Fallback when the foreground lock refused the request: briefly attach to the
        // current foreground thread's input queue so SetForegroundWindow is permitted.
        const HWND fg = ::GetForegroundWindow();
        const DWORD fgThread = fg ? ::GetWindowThreadProcessId(fg, nullptr) : 0;
        const DWORD thisThread = ::GetCurrentThreadId();
        if (fgThread && fgThread != thisThread &&
            ::AttachThreadInput(thisThread, fgThread, TRUE)) {
            ::SetForegroundWindow(popup);
            ::AttachThreadInput(thisThread, fgThread, FALSE);
        }
    }
    if (g_ed.edit) {
        ::SetFocus(g_ed.edit);
        if (::GetFocus() != g_ed.edit) {
            // Foreground activation can still be asynchronous right after ShowWindow;
            // retry once so typing works immediately without an extra click.
            ::SetActiveWindow(popup);
            ::SetFocus(g_ed.edit);
        }
        ::SendMessageW(g_ed.edit, EM_SCROLLCARET, 0, 0);
        ::InvalidateRect(g_ed.edit, nullptr, TRUE);
        ::UpdateWindow(g_ed.edit);
    }
}

void InlineEditor::Close(bool commit) {
    if (!g_ed.popup) return;
    g_ed.closing = true;
    HWND popup = g_ed.popup;
    HWND edit = g_ed.edit;
    const std::wstring text = GetEditText(edit);
    TextFn commitCb = commit ? g_ed.onCommit : TextFn{};
    CancelFn cancelCb = commit ? CancelFn{} : g_ed.onCancel;
    HFONT font = g_ed.font;
    HBRUSH brush = g_ed.bgBrush;

    // Detach the state before destroying so nested notifications are ignored.
    g_ed = EditorState{};
    if (popup && ::IsWindow(popup)) ::DestroyWindow(popup);
    if (font && font != ::GetStockObject(DEFAULT_GUI_FONT)) ::DeleteObject(font);
    if (brush) ::DeleteObject(brush);
    if (commitCb) commitCb(text);
    else if (cancelCb) cancelCb();
}

bool InlineEditor::IsOpen() {
    return g_ed.popup != nullptr;
}

bool InlineEditor::IsOpenForWidget(HWND widgetHwnd) {
    return g_ed.popup != nullptr && g_ed.widgetHwnd == widgetHwnd;
}

}  // namespace nw
