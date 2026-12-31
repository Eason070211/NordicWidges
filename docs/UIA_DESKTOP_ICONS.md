# Desktop icon avoidance — UI Automation proof of concept

Status: **implemented, cross-compiled, and executed on real Windows** — the 1.1.0 build
crashed at startup before any UIA method actually executed (root cause and fix in §2.4);
1.1.1 starts on Windows with the fix in place (the host reaches `Widget host started`
and widgets render). The UIA summary line from that run still has to be read from
`nordicwidgets.log` (see §6 step 1). The UIA results themselves (list view found, icon rectangles, timing) are still
unobserved on a real Windows 10/11 machine. The code is a read-only proof of concept with
a documented manual fallback (reserved areas), so desktop icon avoidance degrades
gracefully if UI Automation does not expose the desktop icons on a given Windows build.
The verification procedure in section 6 must be run on real Windows before relying on
automatic detection.

---

## 1. Requirements being addressed

- A widget must not be placed in a grid cell occupied by a desktop icon.
- The scanner runs only when necessary (never polled, never on a timer):
  startup, adding a widget, releasing a dragged widget, Explorer restart,
  display / DPI / icon-spacing changes, explicit user refresh (tray item).
- Read-only: no Explorer injection, no `ReadProcessMemory`, no hooks, no shell
  extensions, no modification of the user's desktop icons, files or positions.
- If detection is unreliable: preserve manual positioning and provide a reserved-area
  configuration.

---

## 2. Implementation

### 2.1 UI Automation client (`src/core/DesktopIcons.cpp`)

`ScanDesktopIcons()` runs on the host UI thread (COM apartment initialised by
`OleInitialize` in `main.cpp`). Because MinGW-w64 does not ship the UI Automation client
interfaces, the file declares the needed vtable slot numbers and exact COM method
signatures locally and calls every method through the COM vtable with an explicit
function-pointer type (`ComSlot<Fn>(obj, slot)`, offset = slot × 8 on x64), **not**
through C++ `virtual` methods — see §2.4 for why. Slot numbers follow the Windows SDK /
Wine IDL. The same code compiles with MSVC and MinGW, and the whole scan is wrapped in
`try/catch(...)` so a failure can never abort startup.

APIs used (logical names from the specification):

| Specification API | How it is used |
|---|---|
| `IUIAutomation` | `CoCreateInstance(CLSID_CUIAutomation, IID_IUIAutomation)` |
| `IUIAutomation::GetRootElement` | root element of the desktop tree |
| `IUIAutomation::CreatePropertyCondition` / `CreateAndCondition` | conditions below |
| `IUIAutomationElement::FindFirst` / `FindAll` | locate the desktop list view, enumerate items |
| `IUIAutomationElement::get_CurrentBoundingRectangle` | screen-space icon rectangles |
| UIA ControlType `ListItem` (50007) | desktop icons |
| UIA ControlType `List` (50008) + ClassName `SysListView32` | desktop icon list view |

Query sequence:

1. Condition `ControlType == List AND ClassName == "SysListView32"`;
   `root->FindFirst(TreeScope_Descendants, …)` → desktop icon list view element.
2. `listView->FindAll(TreeScope_Children, ControlType == ListItem AND ClassName == "SysListView32")`.
   If that returns 0 items, retry `FindAll(TreeScope_Descendants, ListItem)` (some builds
   nest the items one level deeper).
3. Best-effort fallback if the list view was not found:
   `root->FindAll(TreeScope_Descendants, ListItem AND ClassName == "SysListView32")`.
4. For every item: `get_CurrentBoundingRectangle(&rc)`; rectangles with positive width and
   height are collected in screen coordinates.

Diagnostics: every call produces a one-line summary that is written to
`nordicwidgets.log` and shown in the manager status line, e.g.

```
UIA scan: ok, listView=found, items=14, rects=14, elapsed=18ms
UIA scan: failed, listView=missing, items=0, rects=0 -> reserved-area fallback active
UIA unavailable: CoCreateInstance(CUIAutomation) failed hr=0x80040154
```

Note: the scan is synchronous on the UI thread. A busy/unresponsive Explorer could delay
the call; this is mitigated in practice by Windows' own cross-process UIA timeout and the
fact the scan only runs on the events listed above. If measurements on the target machine
show a noticeable stall (see `elapsed=` in the log), the documented fallback is to set
`"avoidDesktopIcons": false` and use reserved areas.

### 2.2 Occupancy map and placement (`WidgetHost`)

- `iconRects_` = rectangles from the last successful scan; `iconScanOk_` / `iconStatus_`
  hold the result for diagnostics.
- `RefreshDesktopIcons(log)` replaces the map. Called from:
  `Start`, `AddWidget`, `FinishDrag` (drag release, before snapping), `OnShellRetry`
  (Explorer restart), `OnDisplayChanged` (display/DPI/theme/icon-spacing changes),
  `ResetDefaultLayout`, tray **Rescan desktop icons**, and settings toggle.
- `CellBlockedByDesktop(monitor, col, row, cols, rows)` returns true when the cell
  rectangle (work-area origin + cell index × icon spacing) intersects any icon rectangle
  on that monitor **or** any `settings.reservedAreas` entry.
- `IsPlacementFree()` = no other widget overlap AND `!CellBlockedByDesktop(...)`.
  This single predicate feeds `FindFreeCell` (Add Widget), `FindNearestFreeCell`
  (drag snap) and `ResetDefaultLayout`, so all placement paths avoid icons.
- Grid conversion: cell (col,row) rectangle in screen pixels =
  `work.left + col*cellW`, `work.top + row*cellH`, size `cols*cellW × rows*cellH`, where
  `cellW/cellH` are `SM_CXICONSPACING/SM_CYICONSPACING` scaled per monitor DPI
  (`GridMetrics`). Icon rectangles (screen pixels) are compared via `IntersectRect`.
- The application never moves, hides, reads or modifies desktop icons.

### 2.3 Reserved-area fallback (`settings.reservedAreas`)

```json
"settings": {
  "avoidDesktopIcons": true,
  "reservedAreas": [
    { "monitor": "\\\\.\\DISPLAY1", "col": 0, "row": 0, "cols": 1, "rows": 60 }
  ]
}
```

- Coordinates are grid cells relative to the monitor work area; an empty `monitor`
  string matches every monitor.
- Reserved areas are always honoured, whether or not the UIA scan succeeds.
- To use only reserved areas: set `"avoidDesktopIcons": false` (the manager status line
  then reads `Desktop icons: automatic scan disabled - using reserved areas`).
- Typical use: reserve the left icon column(s) of the primary monitor; widgets will be
  placed in the remaining free cells and dragging a widget onto an icon or reserved cell
  snaps it to the nearest free cell. The config file is read at startup.

---

### 2.4 Postmortem: 1.1.0 "无法启动" crash on Windows (fixed in 1.1.1)

Field evidence from the 1.1.0 cross-compiled exe on Windows 10/11:

- `%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log` ends at `Desktop layer at startup: …`
  — the very next step is `RefreshDesktopIcons(true)` → `ScanDesktopIcons()`.
- Application Error event 1000: `Exception code: 0x40000015` (`STATUS_FATAL_APP_EXIT`),
  fault offset `0x4b34a`, faulting module `NordicWidgets.exe`; disassembly places that
  offset right after `abort()` inside `__gnu_cxx::__verbose_terminate_handler`, in the
  branch that prints `terminate called without an active exception`.
- Disassembly of `ScanDesktopIcons` in the 1.1.0 exe showed the reason: after
  `CoCreateInstance` succeeded, the compiled code did `result.uiaAvailable = true;` and
  then `call __cxa_pure_virtual` instead of loading the COM vtable and calling slot 5.
  MinGW-w64 GCC 10's `-O2` devirtualiser had folded every call on the file-local abstract
  `IUIAutomation*` / `IUIAutomationElement*` structs (no overrider in the translation
  unit) to the pure-virtual stub, which aborts via `std::terminate`. As a side effect the
  same optimisation deleted the rest of the scan code and the `SysAllocString` import, so
  the failure only appears when `CUIAutomation` can actually be created — i.e. on a normal
  Windows desktop, where the user saw the process exit before any widget or tray icon.

Fix in 1.1.1:

1. All UIA calls are made through `ComSlot<Fn>(obj, slot)` function pointers (§2.1). The
   slot indices are typed constants next to the `using Fn = HRESULT (STDMETHODCALLTYPE*)…`
   declarations; no C++ `virtual` interface structs exist in the file any more.
2. `ScanDesktopIcons()` and `WidgetHost::RefreshDesktopIcons()` catch `...`; `wWinMain`
   also catches anything escaping the host. A scan failure falls back to reserved areas.
3. `oleaut32` is linked explicitly; `-fno-devirtualize` is added to the MinGW verification
   compile options (MSVC build options unchanged).
4. Verified on the 1.1.1 build: 0 `call __cxa_pure_virtual` sites in the exe;
   `ScanDesktopIcons` contains `call *0x28` (GetRootElement / FindFirst), `*0xb8`
   (CreatePropertyCondition), `*0xc8` (CreateAndCondition), `*0x30` (FindAll), `*0x18`
   (get_Length), `*0x20` (GetElement), `*0x158` (get_CurrentBoundingRectangle); import
   table is ADVAPI32, COMCTL32, GDI32, KERNEL32, msvcrt, ole32, OLEAUT32, SHELL32,
   USER32.

---

## 3. What is verified here (Linux cross-compile environment)

- `DesktopIcons.cpp`, `WidgetHost` integration, config parsing and placement logic
  **compile and link** into the Windows x64 PE executable with MinGW-w64 GCC 10 (C++20).
- The pure data shapes (`settings.reservedAreas`, task/memo state) are covered by the
  host-side unit tests (`tests/test_logic.cpp`).
- 1.1.1: no `__cxa_pure_virtual` call sites in the linked exe; expected vtable-slot
  calls present in `ScanDesktopIcons`; import table contains only system DLLs including
  `OLEAUT32.dll` (see §2.4).
- **Not verified here**: actual UIA responses on Windows 10 and Windows 11 (element
  trees differ between builds and Explorer versions), real icon coordinates, DPI-scaled
  icon spacing, timing on the UI thread. The 1.1.0 Windows run aborted before the first
  UIA call, and 1.1.1 has not been run on Windows yet. No result is claimed for those.

---

## 4. Known limitations

1. Desktop icon exposure via UIA is not contractual across Windows builds. On some
   configurations (e.g. shell replacements, certain group-by / icon-view settings or
   future Explorer versions) the list view or its items may not be found or may return
   empty rectangles. The scan reports `listView=missing` / `items=0` and the reserved-area
   fallback remains available.
2. The scan is read-only and therefore cannot place widgets inside partially occluded
   cells; a cell that intersects any icon rectangle is treated as occupied (conservative).
3. Icons positioned freely (if the user disables "Align icons to grid") still block only
   the cells their rectangles intersect; the widget snaps to the nearest free cell.
4. The scan blocks the UI thread for its duration (logged as `elapsed=…ms`). If that is
   noticeable on the target machine, disable automatic avoidance and use reserved areas.
5. Weather is not implemented; the registry supports registering it later.

---

## 5. What was deliberately not done

- No code injection into Explorer, no `ReadProcessMemory` of the ListView, no shell
  hooks, no context-menu modification, no moving or hiding of icons.
- No polling of UIA, no timer-driven scans, no background thread.

---

## 6. Verification procedure (to run on Windows 10 and Windows 11)

Prepare: several desktop icons in the top-left cells of the primary monitor; delete
`%LOCALAPPDATA%\NordicWidgets\widgets.json` for a fresh layout.

1. Start `NordicWidgets.exe`. Open `%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log`.
   Record the lines:
   - `Desktop icons: UIA scan: …` (expect `ok, listView=found, items=<count of icons>`),
   - `Desktop diagnostics [startup]: …` (host/DefView relation, widget z-order).
   Also record the manager status line text.
2. Note where the first-run Clock and Calendar were placed: they must not sit on cells
   containing icons. Compare icon count vs `items=` in the log.
3. Manager → `+ Add Widget` → add a To-do List and a Memo: new widgets avoid icons and
   existing widgets.
4. Drag a widget over an icon cell and release: it must snap to the nearest cell that is
   free of icons, widgets and reserved cells.
5. Explorer restart (Task Manager → restart Windows Explorer): log must show
   `TaskbarCreated received`, a new `Desktop icons: UIA scan …`, then
   `Desktop diagnostics [shell-restart]: …`; widgets and their tasks/memo text return.
6. Change display scaling (100% → 125% → 100%) and icon grid size (Desktop right-click →
   View): log shows a new `Desktop icons: UIA scan …` after each change.
7. Tray → `Rescan desktop icons`: log shows one new scan; manager status line updates.
8. Fallback test: add icons to an additional column. Edit `widgets.json`:
   `"avoidDesktopIcons": false` and a reserved area covering that column; restart; verify
   widgets avoid the reserved cells and the manager status says automatic scan disabled.
9. Failure handling: if the log reports `listView=missing` or `failed`, record the detail
   line, the Windows build (`winver`), the Explorer view settings, and confirm placement
   still respects widgets and reserved areas. Report the result with the log excerpt.
