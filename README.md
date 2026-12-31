# Nordic Desktop Widgets 1.2.0

A quiet collection of native Windows desktop objects: **Clock**, **Calendar**, interactive
**To-do List** and plain-text **Memo**, managed by a small Manager window and a tray icon.
One lightweight native x64 executable: C++20 + Win32 + GDI, statically linked CRT in Release.

- No Python / Node runtime, no Electron / Chromium / WebView / Qt.
- No cloud dependency; all widget content is stored locally.
- No animations, no polling, no continuous render loop.

> **Verification status of this repository**: the source tree was authored and
> cross-compiled on Linux (MinGW-w64 GCC 10 → `NordicWidgets.exe`, PE32+ x86-64). The
> host-side logic tests pass (450,664 checks, 0 failures).
>
> **Windows field test of 1.1.0:** the cross-compiled 1.1.0 exe was started on a real
> Windows 10/11 machine and exited immediately after `Desktop layer at startup` (log),
> with Application Error event 1000: `Exception code: 0x40000015`, fault offset
> `0x4b34a` in `NordicWidgets.exe`. Root cause: MinGW-w64 GCC 10 at `-O2` devirtualised
> the file-local UIA abstract "interface" structs to `__cxa_pure_virtual` when
> `CoCreateInstance(CUIAutomation)` succeeds — see `docs/UIA_DESKTOP_ICONS.md` §2.4.
>
> **1.1.1 fixes this** (explicit COM vtable-slot dispatch + `try/catch` guards, `oleaut32`
> linked) and the 1.1.1 exe was confirmed to start on the user's Windows machine (log
> reaches `Widget host started`; To-do widget visible). **1.1.2** is a follow-up UI fix:
> the inline To-do/Memo editor popup was only 8 px wide (text showed as a sliver of the
> last character) — see `CHANGELOG.md`. **1.1.3** fixes the follow-up report that the
> editor still opened with the text shifted until a click (the EDIT computed its
> horizontal scroll offset while still at placeholder width; text/selection are now
> applied only after the final layout). **1.1.4** fixes drag placement: widgets can now
> sit flush against desktop icons / other widgets instead of being forced to leave a
> whole grid cell empty (`position.offsetX/offsetY`). 1.1.4 is verified here by build +
> disassembly but not yet run on Windows, and MSVC has not been run here. Everything that depends on real
> Windows — Explorer window hierarchy, UIA desktop icon scan results, OLE drop from desktop
> icons, focus of the input popup, real CPU/memory numbers — is listed as a manual test in
> `docs/TESTING.md`. No performance numbers are claimed.

---

## 1. What is new in 1.1.0 (with the 1.1.1 startup fix)

- **To-do List widget** (3 × 3 grid cells): `+` adds a draft row and opens a native
  single-line input popup (Enter commits, Escape cancels); checkbox toggles complete
  (muted text + strike, stays visible); click text to edit; right-click → Edit / Delete;
  wheel scrolls long lists and a subtle thumb appears only on overflow. Per-instance
  persistence in config `state.tasks`.
- **Memo widget** (3 × 2): click the body to type in a native multi-line editor popup;
  plain text only, wrapped; ~600 ms debounce autosave, final save on close; survives
  restarts; multiple independent instances. Persisted in `state.text`.
- **Pointer routing redesign**: `IWidget` gained `OnPointerDown/Move/Up`, `OnMouseWheel`,
  `OnContextMenu`, `HasUserData()`. Interactive controls consume the press; dragging only
  starts on non-interactive areas after the system drag threshold (`SM_CXDRAG/SM_CYDRAG`).
  Locked widgets stay fully interactive but never move.
- **Desktop icon avoidance**: one-shot read-only UI Automation scan of the desktop icon
  list view (`DesktopIcons.cpp`) builds an occupancy map in grid cells; placements (Add,
  drag snap, Reset Layout) avoid occupied cells. Manual fallback:
  `settings.reservedAreas` in `widgets.json`. Details + real-Windows verification steps:
  `docs/UIA_DESKTOP_ICONS.md`.
- **Desktop-layer diagnostics**: `nordicwidgets.log` now records layer mode, host class,
  `SHELLDLL_DefView` relationship and Z index, child order and each widget's parent/Z/rect.
- **Manager redesign**: columns Widget / Monitor / Grid position / Locked (no GUID);
  dynamic `+ Add Widget` menu from `WidgetRegistry`; `Remove Selected` confirms when the
  widget stores content; `Lock Position` ↔ `Unlock Position` follows the selection;
  `Reset Default Layout` repositions only; status line shows the desktop-icon scan result.
- **Tray menu**: Open Manager, **Add Widget** submenu (dynamic from the registry),
  Rescan desktop icons, Quit.
- **Visual system — Scandinavian Editorial**: Warm White `#F7F6F0`, Soft Ivory `#F0EEE6`,
  Charcoal `#30322F`, Muted Sage `#929B89`, Warm Grey `#A09E94`, Subtle Border `#E5E3DB`;
  corner radius 15 DIP; font order **Manrope → Segoe UI Variable → Segoe UI**;
  all Johnston 100 / Transport for London references removed.
- **1.1.1 fix:** startup crash on Windows inside the desktop-icon UIA scan (MinGW
  devirtualisation to `__cxa_pure_virtual`); UIA bindings now use explicit COM
  vtable-slot calls, scan and entry point are `try/catch`-guarded, `oleaut32` linked.
  No UI, feature or config-schema change.
- **1.1.2 fix:** inline To-do / Memo editor popup was created before the popup had its
  final size, so the EDIT child stayed at its 8 px minimum width and only showed a sliver
  of the last character. Layout now uses the popup's window rect during creation, is
  re-run after `ShowWindow`, and re-applies the initial selection.
- **1.1.3 fix:** the editor still opened with text shifted/cut until a click, because
  text/selection were set while the EDIT was still at its placeholder width and the EDIT
  kept that horizontal scroll offset after resizing. Text and selection are now applied
  only after the popup/EDIT have their final size; focus is re-checked once and the
  control receives `EM_SCROLLCARET` + an immediate repaint.
- **1.1.4 fix:** dragging a widget near desktop icons no longer leaves a mandatory empty
  grid cell. Drag release is now pixel-accurate against icon/widget/reserved rectangles
  (touching edges allowed), using optional `position.offsetX/offsetY` for off-grid
  flush positions; old configs without offsets load unchanged.
- CMake project version 1.1.4, version resource 1.1.4.0, JSON schema unchanged
  (`schema: 1`, backwards compatible with 1.0.0 files).

---

## 2. Repository layout

```
src/main.cpp                    entry point (single instance, Per-Monitor V2 DPI, OLE init)
src/core/                       host + infrastructure (see docs/ARCHITECTURE.md §1)
  WidgetHost.*                  windows, pointer routing, placement, tray, persistence
  DesktopLayerAdapter.*         Progman / WorkerW discovery + desktop diagnostics
  DesktopIcons.*                UI Automation desktop icon scan (one-shot)
  InlineEditor.*                native popup text editor for To-do / Memo
  WidgetBase.* / IWidget.h      widget rendering + 1.1.0 input contract
  Theme.h / FontManager.*       Scandinavian Editorial palette + font selection
  Config.* / Json.* / Log.* / GridMetrics.* / TrayIcon.* / Autostart.* / CalendarMath.h
src/widgets/                    ClockWidget, CalendarWidget, TodoWidget, MemoWidget
src/manager/ManagerWindow.*     management GUI
resources/                      icon, manifest, version info (1.1.4.0)
config/widgets.example.json     example configuration (settings + all four widgets)
docs/ARCHITECTURE.md            architecture of 1.1.1
docs/DESKTOP_LAYER.md           desktop layer, diagnostics log, limits
docs/UIA_DESKTOP_ICONS.md       UI Automation PoC, occupancy map, fallback, verification
docs/TESTING.md                 acceptance checklist, manual test procedures, perf sheet
tests/test_logic.cpp            host-side unit tests (JSON, calendar math, state shapes)
scripts/                        MSVC build .bat, cross-compile .sh, measure-perf.ps1
prebuilt/mingw-w64-verification/  cross-compiled NordicWidgets.exe (not Windows-tested)
```

---

## 3. Building

### 3.1 Official Windows build (MSVC, x64 Release)

Requirements: Visual Studio 2022 ("Desktop development with C++"), CMake ≥ 3.20.

```bat
scripts\build-release.bat
:: or:
cmake --preset windows-x64
cmake --build --preset release
```

Output: `build-release\Release\NordicWidgets.exe` (Release, static CRT `/MT`, `/W4
/permissive- /utf-8`, manifest embedded via `resources/app.rc`, `/MANIFEST:NO`).
Tests binary: `build-release\Release\NordicLogicTests.exe`.

> This MSVC build has not been executed in the authoring environment; it is part of the
> real-Windows verification steps in `docs/TESTING.md` §1.

### 3.2 Linux cross-compile verification (what was run here)

```bash
# MinGW-w64 GCC 10 toolchain in /tmp/mwroot (not part of the repo)
NW_BUILD_DIR=/tmp/nw-build-11 bash scripts/cross-build-mingw.sh /tmp/mwroot/usr
g++ -std=c++20 -O2 -I src -I src/core tests/test_logic.cpp src/core/Json.cpp -o /tmp/test_logic && /tmp/test_logic
```

Result: clean build of `NordicWidgets.exe` (PE32+ GUI x86-64, statically linked libgcc /
libstdc++, zero compiler warnings), unit tests `450664 checks, 0 failures`.

---

## 4. Running

1. Start `NordicWidgets.exe`. First run creates `%LOCALAPPDATA%\NordicWidgets\widgets.json`
   with a Clock and a Calendar; a tray icon appears; log at
   `%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log`.
2. Tray icon: left click / double click → Manager. Right click → Open Manager,
   Add Widget ▸ Clock / Calendar / To-do List / Memo, Rescan desktop icons, Quit.
3. Widget interaction:
   - **Clock / Calendar**: wheel over Calendar browses months (display only).
   - **To-do**: `+` opens the input popup; type, Enter commits, Escape cancels.
     Click the circle to complete/uncomplete; click the text to edit; right-click a row
     for Delete. Wheel scrolls.
   - **Memo**: click the text area to edit; Enter adds a line, Ctrl+Enter or Escape or
     clicking elsewhere closes and saves; content autosaves while typing (debounced).
   - Drag a widget by its non-interactive area (header title / gaps / memo caption strip):
     snaps to the grid cell after the drag threshold, avoids other widgets, desktop icons
     and reserved areas.
   - Right-click a widget background: Lock/Unlock position, Remove this widget (confirms
     if content is stored), Open Manager.
4. Dropping files or shortcuts from the Explorer desktop onto a widget is refused
   (`DROPEFFECT_NONE`); the desktop icons themselves are untouched.

Data locations: `%LOCALAPPDATA%\NordicWidgets\widgets.json` (tasks and memo text live in
each widget's `state`), `nordicwidgets.log`, `widgets.json.invalid` (backup of an
unparseable config).

---

## 5. Configuration (`widgets.json`)

```json
{
  "schema": 1,
  "settings": {
    "avoidDesktopIcons": true,
    "reservedAreas": [
      { "monitor": "\\\\.\\DISPLAY1", "col": 0, "row": 0, "cols": 1, "rows": 25 }
    ]
  },
  "widgets": [
    { "id": "{GUID}", "type": "Clock", "monitor": "\\\\.\\DISPLAY1",
      "position": { "col": 23, "row": 0 }, "size": { "cols": 2, "rows": 2, "pixelWidth": 150, "pixelHeight": 150 },
      "dpi": 96, "locked": false, "enabled": true, "state": { "showSeconds": false } },
    { "id": "{GUID}", "type": "Todo", "monitor": "\\\\.\\DISPLAY1",
      "position": { "col": 20, "row": 2 }, "size": { "cols": 3, "rows": 3, "pixelWidth": 225, "pixelHeight": 225 },
      "dpi": 96, "locked": false, "enabled": true,
      "state": { "tasks": [ { "id": "t1", "text": "Review PR", "completed": false } ] } },
    { "id": "{GUID}", "type": "Memo", "monitor": "\\\\.\\DISPLAY1",
      "position": { "col": 20, "row": 5 }, "size": { "cols": 3, "rows": 2, "pixelWidth": 225, "pixelHeight": 150 },
      "dpi": 96, "locked": false, "enabled": true,
      "state": { "text": "Line 1\r\nLine 2" } }
  ]
}
```

- Widget types: `Clock` (2×2), `Calendar` (3×2), `Todo` (3×3, UI name "To-do List"),
  `Memo` (3×2). `Weather` is reserved for a future release: registering it in
  `WidgetRegistry.cpp` makes it appear in both Add Widget menus automatically.
- `settings.avoidDesktopIcons` toggles the automatic UIA desktop icon scan.
- `settings.reservedAreas`: grid cells kept free of widgets (manual fallback; empty
  `monitor` = all monitors; always honoured).
- Files are written atomically (`.tmp` + `MoveFileExW(..., REPLACE_EXISTING | WRITE_THROUGH)`).
  The GUID `id` is diagnostics-only and not shown in the manager UI.
- Full example: `config/widgets.example.json`.

---

## 6. Desktop layer, icons, and diagnostics (summary)

- Widgets are borderless children of the desktop host: `Progman` when `SHELLDLL_DefView`
  is its direct child (Windows 11 24H2+), otherwise the `WorkerW` that hosts
  `SHELLDLL_DefView` (Windows 10 / earlier 11); `0x052C` to Progman is sent only as a
  fallback; if no host exists widgets fall back to bottom-most `WS_EX_NOACTIVATE` tool
  windows. **Never `HWND_TOPMOST`** — normal windows cover widgets.
- Explorer restart (`TaskbarCreated`): 400 ms retry loop re-acquires the host, re-scans
  icons, recreates every widget window from saved state (tasks/memo survive) and re-adds
  the tray icon.
- Diagnostics are logged at startup and after restart — see `docs/DESKTOP_LAYER.md` §7.
- Desktop icon avoidance: `docs/UIA_DESKTOP_ICONS.md` (PoC scope, API usage, occupancy
  map, reserved-area fallback, known limitations, real-Windows verification steps).
- Drag & drop is rejected on every widget via `IDropTarget`; see `docs/DESKTOP_LAYER.md` §4
  for the manual real-desktop check and the documented backup plan if a build does not
  deliver drops to desktop-host children.

---

## 7. Style guide (Scandinavian Editorial / Nordic Modernism)

- Colours: Warm White `#F7F6F0` cards, Soft Ivory `#F0EEE6` editor background, Charcoal
  `#30322F` text, Muted Sage `#929B89` accents (+ button, completed check, today dot,
  editor frame), Warm Grey `#A09E94` muted text / rings / thumb, Subtle Border `#E5E3DB`
  hairline. No saturated colours.
- Geometry: 15 DIP corner radius, 14 DIP side padding, grid-cell sizing (2×2, 3×2, 3×3,
  3×2). Inter-widget spacing comes from the icon grid; `theme::kWidgetGapDip = 10`
  documents the 8–12 DIP target.
- Typography: font family order **Manrope → Segoe UI Variable (Display/Text/Small) →
  Segoe UI**; Clock numerals weight 300 centred 24 h; Calendar title weight 500, weekday
  labels Regular Warm Grey, dates Regular Charcoal, sage dot under today; To-do regular
  title, light-weight rows; Memo comfortable wrapped body text.
- No gradients, glassmorphism, heavy shadows, decorative icons, animated backgrounds or
  textures. Font files are not bundled (if one is bundled later its redistribution
  licence must be checked first).

---

## 8. Performance design (numbers must be measured on Windows)

- Static card layer cached per widget as a DIBSection; dynamic content drawn only into
  `DynamicRect()`; `Paint()` is a single `BitBlt` of the invalidated rectangle.
- Wake-ups: Clock once per minute boundary (per second only if `showSeconds`), Calendar
  once per local midnight, To-do/Memo only on user input, Memo debounce timer is
  one-shot; UI Automation scan only on the explicit events listed above. No worker
  threads, no polling loops.
- Measure on the real machine with `scripts/measure-perf.ps1` and fill the sheet in
  `docs/TESTING.md` §4. **No numbers are fabricated here.**

---

## 9. Known limitations (unverified on real Windows in this environment)

1. MSVC Release build and all runtime behaviour await verification on Windows 10/11
   (`docs/TESTING.md`).
2. UI Automation exposure of desktop icons varies by Windows build; automatic avoidance
   may be incomplete — reserved areas are the documented fallback
   (`docs/UIA_DESKTOP_ICONS.md`). The scan runs synchronously on the UI thread.
3. OLE drops from real desktop icons depend on Explorer's drag loop delivering
   `IDropTarget` messages to desktop-host children; verify per `docs/TESTING.md` §3.5.
4. Inline editor focus relies on the process being allowed to take the foreground after
   the user's click (with an AttachThreadInput retry); if the popup never becomes active
   it stays open but receives no keystrokes.
5. Fallback layer limits (third-party desktop replacements, Win+D raising the desktop),
   virtual desktops, third-party wallpaper tools — see `docs/DESKTOP_LAYER.md` §5.
6. Wheel input relies on Windows 10+ "scroll inactive windows when hovering" being enabled.
7. Weather is intentionally not implemented; only the registry extension point exists.
8. No bundled font; Manrope must already be installed for it to be used.


---

## 10. Desktop commands and Windows Release builds (1.2.0)

The notification-area menu now includes two compact submenus:

### Desktop
- **Hide All Widgets / Show All Widgets** temporarily hides or restores every widget
  window. Visibility is session-only and never changes persisted `enabled` flags,
  positions, lock state, To-do tasks or Memo text.
- **Lock All Widgets / Unlock All Widgets** changes the position lock for every widget.
  Widget controls remain interactive while locked.
- **Reset Default Layout** reuses the existing collision-aware layout operation and
  preserves all widget content.
- **Rescan Desktop Icons** runs the existing one-shot UI Automation scan.

### Tools
- **Open Data Folder** opens `%LOCALAPPDATA%\\NordicWidgets`.
- **Open Log File** opens `nordicwidgets.log` using the associated application.

Widget windows are created hidden and shown only after initialization. If Explorer
restarts while Hide All is active, recreated desktop child windows remain hidden. A fresh
application launch starts with widgets visible.

### Windows x64 Release asset

The GitHub Actions workflow `.github/workflows/windows-release.yml` runs on the Windows Server 2022 GitHub-hosted runner and uses the existing
Visual Studio 2022 `windows-x64` preset, builds the Release executable, runs
`NordicLogicTests.exe`, and uploads `NordicWidgets.exe` as a workflow artifact for
pull requests and branch builds. A version tag such as `v1.2.0` creates a GitHub Release
with the executable attached. The binary and its SHA-256 checksum are published as workflow artifacts and GitHub Release assets; neither is committed to the source tree.
