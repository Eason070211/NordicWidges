# Nordic Widgets 1.2.0 — Command Reference

## System tray

### Desktop

| Command | Behaviour |
|---|---|
| Hide All Widgets | Hides every widget for the current application session. |
| Show All Widgets | Restores widgets at their saved positions. |
| Lock All Widgets | Locks widget positions; internal controls remain interactive. |
| Unlock All Widgets | Allows widgets to be moved again. |
| Reset Default Layout | Uses the existing layout algorithm; widget content is preserved. |
| Rescan Desktop Icons | Runs the existing one-shot UI Automation scan. |

Visibility does not change persisted `enabled` flags, positions, lock state or widget data.
A fresh application launch starts visible. If Explorer restarts while widgets are hidden,
new HWNDs remain hidden until Show All is selected.

Locking is movement-only; it does not disable To-do or Memo interactions.

### Tools

- **Open Data Folder** — opens `%LOCALAPPDATA%\\NordicWidgets`.
- **Open Log File** — opens `%LOCALAPPDATA%\\NordicWidgets\\nordicwidgets.log` using the
  system-associated application.

If Windows cannot open a path, the application reports the error and continues running.

## Windows x64 build and release

The Windows workflow builds with Visual Studio 2022 using the checked-in
`windows-x64` CMake preset. Pull requests and branch builds upload
`NordicWidgets.exe` as a workflow artifact. A version tag such as `v1.2.0` creates a
GitHub Release and attaches the executable as a binary asset.

The executable is not committed in the source tree.

## Not included in 1.2.0

No CLI, Command Palette, global hotkey, external IPC, scripting engine or Weather widget.
