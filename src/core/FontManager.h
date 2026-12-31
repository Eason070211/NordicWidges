#pragma once
// FontManager.h - selects the UI typeface.
//
// Selection order (first installed family wins):
//   1. Manrope               - used when it is already installed on the machine
//   2. Segoe UI Variable     - Windows 11 ("Segoe UI Variable Display/Text/Small")
//   3. Segoe UI              - Windows 10 / 11 fallback
//
// No font files are bundled or redistributed by this project; a future bundled font
// would need its redistribution licence checked first (see README).

#include "Common.h"

namespace nw {

class FontManager {
public:
    // Family name to use for widget text. Detected once per process.
    static const wchar_t* UiFamily();

    // True when a font with the given family name is installed for the system.
    static bool IsFamilyInstalled(const wchar_t* family);

    // Clears the cached detection result (useful after WM_FONTCHANGE).
    static void InvalidateCache();

    // Human-readable description of the selection, e.g. "Manrope (installed)".
    static std::wstring DescribeSelection();
};

}  // namespace nw
