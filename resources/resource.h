#pragma once
// Resource identifiers shared between app.rc and the C++ sources.

#define IDI_APP_ICON 101

// Tray / command identifiers
#define IDM_TRAY_OPEN_MANAGER 101
#define IDM_TRAY_ADD_CLOCK 102
#define IDM_TRAY_ADD_CALENDAR 103
#define IDM_TRAY_QUIT 104
#define IDM_TRAY_RESCAN_ICONS 105
#define IDM_TRAY_TOGGLE_VISIBILITY 106
#define IDM_TRAY_TOGGLE_LOCKS 107
#define IDM_TRAY_RESET_LAYOUT 108
#define IDM_TRAY_OPEN_DATA_FOLDER 109
#define IDM_TRAY_OPEN_LOG_FILE 110
// Dynamic "Add Widget" submenu: command id = IDM_TRAY_ADD_FIRST + registry index.
#define IDM_TRAY_ADD_FIRST 200
