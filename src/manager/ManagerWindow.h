#pragma once
// ManagerWindow.h - the independent GUI management window of Nordic Widgets.
// Opened from the tray icon (left click / context menu) or by launching the exe again.
//
// 1.1.0 management flow:
//   * Widget list: type, monitor, grid position, locked state (the internal GUID is
//     diagnostics-only and not shown in the normal UI).
//   * "+ Add Widget" opens a menu populated dynamically from WidgetRegistry::Types()
//     (Clock, Calendar, To-do List, Memo; Weather appears once registered).
//   * "Remove Selected" asks for confirmation when the widget stores user content.
//   * "Lock Position" / "Unlock Position" reflects the selected widget; locking only
//     affects movement, never the widget's own interactions.
//   * "Reset Default Layout" repositions widgets only and never erases content.
//   * "Start with Windows" and "Quit Nordic Widgets".
//   * Status line: last desktop-icon scan result (UI Automation / reserved areas).

#include "Common.h"

namespace nw {

class WidgetHost;

class ManagerWindow {
public:
    explicit ManagerWindow(WidgetHost& host);
    ~ManagerWindow();

    bool Register(HINSTANCE instance);
    void Show();
    void Destroy();
    void RefreshList();
    void RefreshDesktopStatus();

    HWND hwnd() const { return hwnd_; }

private:
    enum : int {
        kIdList = 2001,
        kIdAdd = 2002,
        kIdDelete = 2003,
        kIdLock = 2004,
        kIdReset = 2005,
        kIdAutostart = 2006,
        kIdQuit = 2007,
        kIdStatus = 2008,
    };

    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT WndProc(UINT msg, WPARAM wp, LPARAM lp);

    void CreateChildren();
    void CreateColumns();
    void ApplyFonts();
    void Layout(int clientW, int clientH);
    void OnCommand(int id, int code);
    void ShowAddWidgetMenu();
    void UpdateActionState();
    int SelectedIndex() const;
    int Dip(int value) const { return ::MulDiv(value, static_cast<int>(dpi_), 96); }

    WidgetHost& host_;
    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND list_ = nullptr;
    HWND btnAdd_ = nullptr;
    HWND btnDelete_ = nullptr;
    HWND btnLock_ = nullptr;
    HWND btnReset_ = nullptr;
    HWND chkAutostart_ = nullptr;
    HWND btnQuit_ = nullptr;
    HWND status_ = nullptr;
    HFONT fontUi_ = nullptr;
    UINT dpi_ = 96;
    bool ready_ = false;
};

}  // namespace nw
