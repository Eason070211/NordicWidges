#include "TrayIcon.h"

namespace nw {

TrayIcon::~TrayIcon() {
    Remove();
}

bool TrayIcon::Add(HWND ownerHwnd, HINSTANCE instance, UINT callbackMessage) {
    data_ = NOTIFYICONDATAW{};
    data_.cbSize = sizeof(NOTIFYICONDATAW);
    data_.hWnd = ownerHwnd;
    data_.uID = 1;
    data_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data_.uCallbackMessage = callbackMessage;
    callbackMessage_ = callbackMessage;

    HICON icon = static_cast<HICON>(::LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                                 ::GetSystemMetrics(SM_CXSMICON),
                                                 ::GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!icon) icon = ::LoadIconW(nullptr, IDI_APPLICATION);
    data_.hIcon = icon;
    wcsncpy_s(data_.szTip, ARRAYSIZE(data_.szTip), L"Nordic Widgets", _TRUNCATE);

    if (!::Shell_NotifyIconW(NIM_ADD, &data_)) {
        added_ = false;
        return false;
    }

    // NOTIFYICON_VERSION_4: callback carries the event in LOWORD(lParam) and the screen
    // position in wParam (GET_X_LPARAM / GET_Y_LPARAM).
    data_.uVersion = NOTIFYICON_VERSION_4;
    ::Shell_NotifyIconW(NIM_SETVERSION, &data_);

    added_ = true;
    return true;
}

void TrayIcon::Remove() {
    if (!added_) return;
    ::Shell_NotifyIconW(NIM_DELETE, &data_);
    added_ = false;
}

bool TrayIcon::ReAdd() {
    added_ = false;
    if (!::Shell_NotifyIconW(NIM_ADD, &data_)) return false;
    data_.uVersion = NOTIFYICON_VERSION_4;
    ::Shell_NotifyIconW(NIM_SETVERSION, &data_);
    added_ = true;
    return true;
}

}  // namespace nw
