#pragma once
// TrayIcon.h - Shell_NotifyIcon wrapper (system tray entry for the background host).

#include "Common.h"

namespace nw {

class TrayIcon {
public:
    ~TrayIcon();

    // Adds the icon. callbackMessage is delivered to ownerHwnd (see kMsgTray).
    bool Add(HWND ownerHwnd, HINSTANCE instance, UINT callbackMessage);
    void Remove();
    // Re-adds the icon after Explorer restarted (TaskbarCreated broadcast).
    bool ReAdd();

    bool added() const { return added_; }

private:
    NOTIFYICONDATAW data_{};
    bool added_ = false;
    UINT callbackMessage_ = 0;
};

}  // namespace nw
