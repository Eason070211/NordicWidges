#pragma once
// DesktopIcons.h - one-shot UI Automation probe for desktop icon occupied areas.
//
// The scanner asks Windows UI Automation for the desktop icon list view
// (ClassName "SysListView32", ControlType List) and enumerates its ListItem children,
// returning their bounding rectangles in screen coordinates. These rectangles are
// converted by WidgetHost into an occupancy map of desktop grid cells so widgets are
// never placed on top of a desktop icon.
//
// Design constraints:
//   * Event-driven only: called at startup, when adding a widget, after a widget is
//     moved, after Explorer restarts, on display/icon metrics changes and on an
//     explicit user refresh. Never polled, never runs on a timer.
//   * Read-only: no Explorer injection, no ReadProcessMemory, no hooks, no changes to
//     the user's files or icon positions.
//   * Failure is expected on some builds: the caller falls back to the manual
//     reserved-area configuration (see AppSettings::reservedAreas).
//
// The needed UI Automation COM interfaces are declared locally (exact vtable layout
// from the Windows SDK IDL) so the project builds both with MSVC and with MinGW-w64,
// which does not ship the UIAutomation client interfaces.

#include "Common.h"

namespace nw {

struct DesktopIconScan {
    bool uiaAvailable = false;   // COM UIAutomation object + root element obtained
    bool listViewFound = false;  // desktop icon list view element located
    bool succeeded = false;      // icon enumeration completed (maybe zero icons)
    std::vector<RECT> rects;     // desktop icon bounds (screen coordinates)
    std::wstring detail;         // diagnostic summary for nordicwidgets.log
    unsigned elapsedMs = 0;
};

// Runs a one-shot scan on the calling thread (must be COM-initialised; the host UI
// thread is initialised through OleInitialize()).
DesktopIconScan ScanDesktopIcons();

}  // namespace nw
