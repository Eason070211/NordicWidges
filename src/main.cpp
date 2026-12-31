// main.cpp - Nordic Desktop Widgets entry point.
//
// A single-process, native Win32 background host. No Python, no Electron/WebView, no
// third-party runtimes. Release builds link the C/C++ runtime statically (/MT).

#include "core/Common.h"
#include "core/Log.h"
#include "core/WidgetHost.h"
#include "core/WidgetRegistry.h"

namespace {

using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);

// The manifest already declares PerMonitorV2; this call is a belt-and-braces measure for
// hosts that ignore the manifest (and a no-op when the manifest was honoured).
void EnablePerMonitorDpiAwareness() {
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    auto fn = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
        ::GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (!fn) return;
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == (DPI_AWARENESS_CONTEXT)-4
    fn(reinterpret_cast<DPI_AWARENESS_CONTEXT>(static_cast<intptr_t>(-4)));
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, PWSTR /*commandLine*/,
                    int /*showCmd*/) {
    // ---- single instance: a second launch just opens the manager of the running host --
    HANDLE mutex = ::CreateMutexW(nullptr, TRUE, nw::kSingleInstanceMutex);
    if (mutex && ::GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = ::FindWindowW(nw::kHostWindowClass, nullptr)) {
            ::PostMessageW(existing, nw::kMsgShowManager, 0, 0);
        }
        ::CloseHandle(mutex);
        return 0;
    }

    EnablePerMonitorDpiAwareness();

    // OLE is required for RegisterDragDrop / IDropTarget on the widget windows.
    const HRESULT oleHr = ::OleInitialize(nullptr);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    ::InitCommonControlsEx(&icc);

    nw::RegisterBuiltinWidgets();

    int exitCode = 0;
    try {
        nw::WidgetHost host(hInstance);
        if (host.Start()) {
            host.RunMessageLoop();
            host.Shutdown();
        } else {
            exitCode = 1;
        }
    } catch (...) {
        // Last line of defence: leave a trace in the log instead of terminating silently.
        nw::Log(L"Fatal: uncaught C++ exception in the host entry point");
        exitCode = 1;
    }

    if (SUCCEEDED(oleHr)) ::OleUninitialize();
    if (mutex) ::CloseHandle(mutex);
    return exitCode;
}
