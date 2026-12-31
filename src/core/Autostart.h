#pragma once
// Autostart.h - per-user login autostart via HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
// No administrator rights, no service, no scheduled task.

#include <string>

namespace nw::autostart {

bool IsEnabled();
bool SetEnabled(bool enabled);

// The command line that is registered (for diagnostics / UI tooltips).
std::wstring RegisteredCommand();

}  // namespace nw::autostart
