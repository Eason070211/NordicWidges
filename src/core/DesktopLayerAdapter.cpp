#include "DesktopLayerAdapter.h"

namespace nw {

namespace {

constexpr UINT kMsgSpawnWorker = 0x052C;

BOOL CALLBACK FindWorkerWithDefViewProc(HWND hwnd, LPARAM lParam) {
    wchar_t cls[16]{};
    if (::GetClassNameW(hwnd, cls, 16) == 0) return TRUE;
    if (::lstrcmpiW(cls, L"WorkerW") != 0) return TRUE;
    if (::FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
        *reinterpret_cast<HWND*>(lParam) = hwnd;
        return FALSE;
    }
    return TRUE;
}

HWND FindWorkerHostingDesktopView() {
    HWND result = nullptr;
    ::EnumWindows(FindWorkerWithDefViewProc, reinterpret_cast<LPARAM>(&result));
    return result;
}

}  // namespace

HWND DesktopLayerAdapter::Acquire() {
    if (host_ && ::IsWindow(host_)) return host_;

    host_ = nullptr;
    mode_ = Mode::Fallback;

    HWND progman = ::FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;

    // 1. Windows 11 24H2+: the desktop view is a direct child of Progman.
    if (::FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
        host_ = progman;
        mode_ = Mode::Progman;
        return host_;
    }

    // 2. Windows 10 / earlier 11: a WorkerW hosts the desktop view.
    if (HWND worker = FindWorkerHostingDesktopView()) {
        host_ = worker;
        mode_ = Mode::WorkerW;
        return host_;
    }

    // Explorer has not spawned the desktop worker yet. Ask it to create one.
    DWORD_PTR unused = 0;
    ::SendMessageTimeoutW(progman, kMsgSpawnWorker, 0, 0, SMTO_NORMAL | SMTO_ABORTIFHUNG, 500,
                          &unused);

    if (::FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
        host_ = progman;
        mode_ = Mode::Progman;
        return host_;
    }
    if (HWND worker = FindWorkerHostingDesktopView()) {
        host_ = worker;
        mode_ = Mode::WorkerW;
        return host_;
    }

    // Second variant used by some builds.
    ::SendMessageTimeoutW(progman, kMsgSpawnWorker, 0x0D, 0x01, SMTO_NORMAL | SMTO_ABORTIFHUNG, 500,
                          &unused);
    if (::FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
        host_ = progman;
        mode_ = Mode::Progman;
        return host_;
    }
    if (HWND worker = FindWorkerHostingDesktopView()) {
        host_ = worker;
        mode_ = Mode::WorkerW;
        return host_;
    }

    return nullptr;  // fallback layer
}

const wchar_t* DesktopLayerAdapter::ModeName() const {
    switch (mode_) {
        case Mode::Progman: return L"Progman (desktop view child)";
        case Mode::WorkerW: return L"WorkerW (desktop view host)";
        case Mode::Fallback: return L"Fallback (bottom-most tool window)";
        default: return L"None";
    }
}

namespace desktopdiag {

std::wstring WindowClass(HWND hwnd) {
    if (!hwnd || !::IsWindow(hwnd)) return L"<invalid>";
    wchar_t cls[128]{};
    if (::GetClassNameW(hwnd, cls, 128) <= 0) return L"<unknown>";
    return cls;
}

std::wstring DescribeWindow(HWND hwnd) {
    if (!hwnd || !::IsWindow(hwnd)) return L"<invalid>";
    std::wstring out = WindowClass(hwnd);
    wchar_t title[96]{};
    if (::GetWindowTextW(hwnd, title, 96) > 0) {
        out += L"(\"";
        out += title;
        out += L"\")";
    }
    const HWND parent = ::GetParent(hwnd);
    out += L" parent=";
    out += parent ? WindowClass(parent) : L"<desktop>";
    const int z = ZOrderIndex(hwnd);
    out += L" z=" + std::to_wstring(z);
    return out;
}

int ZOrderIndex(HWND hwnd) {
    if (!hwnd || !::IsWindow(hwnd)) return -1;
    const HWND parent = ::GetParent(hwnd);
    if (!parent) return -1;
    int index = 0;
    for (HWND child = ::GetWindow(parent, GW_CHILD); child; child = ::GetWindow(child, GW_HWNDNEXT)) {
        if (child == hwnd) return index;
        ++index;
        if (index > 4096) break;  // safety valve
    }
    return -1;
}

std::wstring ChildrenOrder(HWND parent, int maxCount) {
    std::wstring out;
    if (!parent || !::IsWindow(parent)) return out;
    int index = 0;
    for (HWND child = ::GetWindow(parent, GW_CHILD); child && index < maxCount;
         child = ::GetWindow(child, GW_HWNDNEXT), ++index) {
        if (index > 0) out += L", ";
        out += WindowClass(child);
    }
    return out;
}

std::wstring DescribeHierarchy(HWND host) {
    std::wstring out;
    if (!host || !::IsWindow(host)) {
        return L"host=<none>";
    }
    out = L"host=" + WindowClass(host);
    const HWND defView = ::FindWindowExW(host, nullptr, L"SHELLDLL_DefView", nullptr);
    out += L"; SHELLDLL_DefView child=";
    if (defView) {
        out += L"yes at z=" + std::to_wstring(ZOrderIndex(defView));
        const HWND listView = ::FindWindowExW(defView, nullptr, L"SysListView32", nullptr);
        out += listView ? L" (SysListView32 present)" : L" (SysListView32 missing)";
    } else {
        out += L"no";
    }
    out += L"; children(top->bottom)=[" + ChildrenOrder(host, 12) + L"]";
    return out;
}

}  // namespace desktopdiag

}  // namespace nw
