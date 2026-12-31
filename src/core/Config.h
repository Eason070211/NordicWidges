#pragma once
// Config.h - persisted widget configuration (%LOCALAPPDATA%\NordicWidgets\widgets.json).

#include "Common.h"
#include "Json.h"

namespace nw {

// Persistent description of one widget. Position is stored in desktop-icon grid
// units (col/row cell coordinates relative to the monitor's work area) rather than
// absolute pixels, so it survives DPI / resolution / icon-spacing changes.
struct WidgetConfig {
    std::wstring id;       // unique id, "{GUID}" (diagnostics only, hidden in the manager UI)
    std::wstring type;     // "Clock" | "Calendar" | "Todo" | "Memo"
    std::wstring monitor;  // device name, e.g. "\\.\DISPLAY1"
    int col = 0;           // grid column (cell units, from work-area left)
    int row = 0;           // grid row    (cell units, from work-area top)
    int offsetX = 0;       // fine pixel offset inside the cell (0 <= offsetX < cellW);
    int offsetY = 0;       // lets a widget sit flush against an icon / work-area edge
    int cols = 2;          // width in grid cells
    int rows = 2;          // height in grid cells
    UINT dpi = 96;         // DPI the widget was last laid out at
    int pixelWidth = 0;    // last computed pixel width (informational)
    int pixelHeight = 0;   // last computed pixel height (informational)
    bool locked = false;   // position locked (not draggable; still fully interactive)
    bool enabled = true;   // disabled widgets are kept in config but not shown
    json::Value state;     // widget-private state object (tasks, memo text, showSeconds...)
};

// Manual desktop area that must stay free of widgets. Used as the fallback when the
// UI Automation desktop icon scan is unavailable or incomplete on a Windows build.
// Example: reserve the icon column on the left of DISPLAY1 -> {"monitor":"\\\\.\\DISPLAY1",
// "col":0,"row":0,"cols":1,"rows":40}. An empty monitor string applies to every monitor.
struct ReservedArea {
    std::wstring monitor;
    int col = 0;
    int row = 0;
    int cols = 0;
    int rows = 0;
};

struct AppSettings {
    bool avoidDesktopIcons = true;  // automatic UIA desktop-icon avoidance (when available)
    std::vector<ReservedArea> reservedAreas;
};

struct AppConfig {
    bool loadedFromDisk = false;
    AppSettings settings;
    std::vector<WidgetConfig> widgets;
};

// %LOCALAPPDATA%\NordicWidgets, created if missing. Empty string on failure.
std::wstring ConfigDirectory();
std::wstring ConfigFilePath();
std::wstring LogFilePath();

void EnsureConfigDirectory();

bool LoadConfig(AppConfig& out);
bool SaveConfig(const AppConfig& cfg);

// Creates a new "{xxxxxxxx-xxxx-...}" identifier.
std::wstring NewGuidString();

}  // namespace nw
