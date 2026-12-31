#pragma once
// Log.h - tiny append-only diagnostics log (%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log).
// Logging is only performed at lifecycle events, never on a timer.

#include <string>
#include <string_view>

namespace nw {

void Log(std::wstring_view message);

}  // namespace nw
