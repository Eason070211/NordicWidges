#pragma once
// Common.h - shared Windows includes, Win32 version guards and project-wide constants.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <ole2.h>
#include <shlobj.h>
#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "resource.h"

namespace nw {

inline constexpr wchar_t kAppDisplayName[] = L"Nordic Widgets";
inline constexpr wchar_t kAppVersion[] = L"1.1.4";

// Window class names
inline constexpr wchar_t kHostWindowClass[] = L"NordicWidgets.Host";
inline constexpr wchar_t kWidgetWindowClass[] = L"NordicWidgets.Widget";
inline constexpr wchar_t kManagerWindowClass[] = L"NordicWidgets.Manager";

// Private window messages
inline constexpr UINT kMsgShowManager = WM_APP + 1;
inline constexpr UINT kMsgTray = WM_APP + 2;

// Single-instance mutex (per user session)
inline constexpr wchar_t kSingleInstanceMutex[] =
    L"Local\\NordicWidgets.SingleInstance.{7D4C2B0E-3A61-4E8B-9C2F-51A0D2E6B9A4}";

// Autostart registry value name under HKCU\...\CurrentVersion\Run
inline constexpr wchar_t kAutostartValueName[] = L"NordicWidgets";

}  // namespace nw
