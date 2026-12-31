# Nordic Widgets 1.2.0 — Architecture

Single native Windows executable (C++20 / Win32 / GDI). No Python, Node, Electron,
WebView, Qt or any third-party runtime. This document describes the 1.1.0 architecture;
the 1.0.0 components (host lifecycle, tray, autostart, Clock, Calendar, atomic JSON
config, desktop layer adapter, OLE drop rejection) are preserved and extended in place.

---

## 1. Module map

```
src/main.cpp                      wWinMain: single-instance mutex, Per-Monitor V2 DPI,
                                  OleInitialize (drag & drop + UI Automation STA), common controls
src/core/
  Common.h                        includes, class names, kAppVersion, tray ids
  Config.h/.cpp                   AppConfig / AppSettings / WidgetConfig <-> widgets.json
  Json.h/.cpp                     dependency-free JSON parser / serializer
  Utf.h/.cpp                      UTF-8 <-> UTF-16 helpers
  Log.h/.cpp                      append-only lifecycle log (nordicwidgets.log)
  WidgetRegistry.h/.cpp           factory registry: Clock, Calendar, Todo, Memo (+ future Weather)
  IWidget.h                       widget contract (rendering, pointer routing, state)
  WidgetBase.h/.cpp               cached DIBSection renderer + default pointer handling
  Theme.h                         Scandinavian Editorial palette, 15 DIP radius, weights
  FontManager.h/.cpp              Manrope -> Segoe UI Variable -> Segoe UI selection
  GdiUtil.h                       text/font/rect helpers
  GridMetrics.h/.cpp              monitor work area, DPI, desktop icon grid cell size
  CalendarMath.h                  pure Gregorian math (unit-tested on the host)
  DesktopLayerAdapter.h/.cpp      Progman / WorkerW discovery + diagnostic helpers
  DesktopIcons.h/.cpp             one-shot UI Automation desktop icon scan (raw COM vtable-slot calls)
  InlineEditor.h/.cpp             lightweight native text-input popup (EDIT control)
  WidgetHost.h/.cpp               owner of windows, pointer routing, placement, tray, persistence
  TrayIcon.h/.cpp                 Shell_NotifyIcon wrapper
  Autostart.h/.cpp                HKCU Run entry
src/widgets/
  ClockWidget.*                   24 h clock, 2 x 2 cells, minutely wake-up
  CalendarWidget.*                month calendar, 3 x 2 cells, daily wake-up, wheel month browse
  TodoWidget.*                    interactive To-do list, 3 x 3 cells
  MemoWidget.*                    plain-text memo, 3 x 2 cells
src/manager/
  ManagerWindow.*                 Win32 management GUI
resources/                        icon, manifest, version resource (1.1.0.0)
config/widgets.example.json       example configuration incl. settings + all four widgets
tests/test_logic.cpp              host-side unit tests (JSON, calendar math, state shapes)
docs/                             this file, DESKTOP_LAYER.md, UIA_DESKTOP_ICONS.md, TESTING.md
```

Threading model is unchanged: **one UI thread**, one message loop, no worker threads.
All work is event-driven: timers fire only for the clock (minute boundary), the calendar
(local midnight) and the memo save debounce (one-shot ~600 ms after the last keystroke).

---

## 2. Widget lifecycle (unchanged, extended interface)

1. `WidgetRegistry::Create(type)` constructs the widget object.
2. `SetUniqueId(cfg.id)` then `LoadState(cfg.state)` (state is loaded before any window
   or font exists so the first frame already shows saved tasks/text).
3. Host creates the widget HWND (child of the desktop layer, or bottom-most fallback).
4. `Initialize(WidgetInitContext)` — receives HWND, hidden host window, size, DPI and a
   `requestSave` callback; allocates buffers, builds fonts, paints the static layer.
5. `Start()` — arms the widget's low-frequency timer (Clock/Calendar) or does nothing.
6. `Resize()` on DPI / grid-size changes; `Paint()` blits the invalidated region.
7. `Shutdown()` releases GDI objects and kills timers; the HWND is destroyed before the
   object is freed by the host.

`SaveState()` returns the widget-private JSON stored under `widgets[].state`.
`RequestSave()` (from `WidgetBase`) invokes the host callback → `SaveConfiguration()`
walks every instance, calls `SaveState()` and rewrites `widgets.json` atomically
(`widgets.json.tmp` + `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`).

### 1.1.0 IWidget additions

```cpp
bool OnPointerDown(POINT pt, bool rightButton);  // true = consumed (no drag)
void OnPointerMove(POINT pt);
void OnPointerUp(POINT pt);
bool OnMouseWheel(int delta, POINT pt);
bool OnContextMenu(POINT pt);                    // true = widget showed its own menu
bool HasUserData() const;                        // drives Remove confirmation
```

`WidgetInitContext` gained `hostWindow` (menu owner / popup owner, the hidden host
window) and `requestSave`. The old `OnMouseEvent` hook was replaced by `OnMouseWheel`
and `OnContextMenu`; Clock/Calendar behaviour is unchanged (Calendar wheel still
browses months).

---

## 3. Pointer routing and dragging (WidgetHost state machine)

`PointerState::Mode` ∈ { `None`, `Widget`, `DragPending`, `Dragging` }.

```
WM_LBUTTONDOWN(client pt)
  ├─ widget->OnPointerDown(pt, false) == true
  │     → Mode::Widget, SetCapture(hwnd), remember press point
  │       (checkbox / + button / text / memo body: action fires, never a drag)
  └─ false
        ├─ cfg.locked → ignore (locked widgets stay fully interactive)
        └─ Mode::DragPending, SetCapture, remember window rect + screen press point

WM_MOUSEMOVE
  ├─ Mode::Widget     → widget->OnPointerMove(pt)
  └─ DragPending      → if |dx| < max(4, SM_CXDRAG) and |dy| < max(4, SM_CYDRAG): ignore
                        else → Mode::Dragging
     Dragging         → MoveWidgetTo(startRect + delta)  (no z-order change)

WM_LBUTTONUP
  ├─ Mode::Widget     → ReleaseCapture, widget->OnPointerUp(pt)
  ├─ Mode::Dragging   → ReleaseCapture, FinishDrag() (re-scan icons, grid snap, save)
  └─ Mode::DragPending→ ReleaseCapture, nothing (a plain click never moves the widget)

WM_CAPTURECHANGED     → PointerCaptureLost(): Widget → widget->OnPointerUp(last),
                        Dragging → FinishDrag(), DragPending → cancel
WM_MOUSEWHEEL         → ScreenToClient(lParam) → widget->OnMouseWheel(delta, pt)
WM_RBUTTONUP          → widget->OnContextMenu(pt); if false → host menu
                        (Lock/Unlock position, Remove this widget, Open Manager)
```

Additional rules:
- Opening an inline editor for another widget (or losing activation) commits and closes
  the previous editor: `InlineEditor::Open` always commits an existing session first.
- `Remove this widget` from the host context menu asks for confirmation when
  `HasUserData()` is true — same rule as the manager.
- Left-click gestures never change Z-order; only the end of a real drag raises the
  widget to `HWND_TOP` of the desktop host (fallback mode: `HWND_BOTTOM`).

---

## 4. Widgets

### Clock (2 × 2 cells) — unchanged behaviour, restyled
`GetLocalTime`, timer armed to the next minute boundary (or second when `showSeconds`),
light-weight (300) large numerals in Charcoal on Warm White, centred.

### Calendar (3 × 2 cells) — unchanged behaviour, restyled
Monday-first month grid, today dot in Muted Sage, weekday labels Warm Grey, title weight
500, timer armed to local midnight, wheel browses ±120 months (display only).

### To-do List (3 × 3 cells, type key `Todo`)
- Header: "Tasks" (drag handle) + 22 DIP "+" button drawn in Muted Sage.
- Rows: 27 DIP, circular 12 DIP indicator + single-line text (ellipsis).
  Incomplete = Warm Grey ring; complete = filled Muted Sage circle + Warm White check,
  text Warm Grey with a 1 px strike. Completed rows stay visible; nothing is auto-hidden.
- `+`: appends a draft row (`draft = true`, never persisted), scrolls it into view and opens
  the single-line `InlineEditor` over the row. Enter commits (empty → row removed),
  Escape cancels and removes the draft.
- Checkbox click toggles `completed`; text click opens the editor pre-filled (text
  pre-selected); right-click on a row shows `Edit task` / `Delete task`.
- Wheel scrolls by `delta / WHEEL_DELTA` rows; a 3 DIP Warm Grey thumb appears only when
  the list overflows. No scrollbar control, no animation.
- State: `{"tasks":[{"id":"t1","text":"...","completed":false}, ...]}` — array order is
  the display order; ids are `t<N>` with the counter restored from the loaded ids.
- Every mutation calls `RequestSave()` immediately (atomic whole-config write).

### Memo (3 × 2 cells, type key `Memo`)
- 18 DIP header strip labelled "MEMO" (muted caption) — the only drag handle; the body
  (from header bottom to 12 DIP bottom padding) is interactive.
- Body click opens the multi-line `InlineEditor` covering the body. Plain text only,
  wrapped with `DrawTextW(DT_WORDBREAK | DT_EDITCONTROL)` and clipped to the body rect;
  placeholder "Click to write..." when empty.
- Every change: text member updated, memo repainted, one-shot 600 ms debounce timer
  (`WidgetBase::kDebounceTimerId`) restarted. On timer fire or editor commit → `RequestSave()`
  (one disk write per typing burst, plus one final write on close).
- State: `{"text":"line1\r\nline2"}`. Newlines normalised to CRLF for the EDIT control;
  CRLF survives JSON escaping unchanged. Tabs/spaces preserved; empty/whitespace-only
  memo returns `HasUserData() == false`.

### InlineEditor (shared native popup)
- Class `NordicWidgets.InlineEdit`, `WS_POPUP`, `WS_EX_TOOLWINDOW | WS_EX_TOPMOST`
  (never a taskbar button, owned by the hidden host window so it dies with the host).
- Child `EDIT` control with Soft Ivory background, Charcoal text, 1 px Muted Sage frame;
  font = selected UI family.
- Single-line: Enter → commit, Escape → cancel, focus loss → commit.
- Multi-line: Enter → newline, Ctrl+Enter → commit/close, Escape → commit/close,
  focus loss → commit/close. ESC never discards memo text (it is already autosaved).
- Foreground handling: `SetForegroundWindow`; if refused, briefly attaches to the
  foreground thread input queue and retries. Stays open if it never became active.
- `Close(commit)` detaches global state before `DestroyWindow` so nested activation
  notifications are ignored; callbacks run after the popup is gone (re-entrancy safe).

---

## 5. Configuration format (widgets.json)

Backwards compatible with 1.0.0 (schema stays `1`; missing `settings` defaults apply):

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
    { "id": "{GUID}", "type": "Clock|Calendar|Todo|Memo", "monitor": "\\\\.\\DISPLAY1",
      "position": {"col": 20, "row": 2}, "size": {"cols": 3, "rows": 3, "pixelWidth": 225, "pixelHeight": 225},
      "dpi": 96, "locked": false, "enabled": true, "state": { } }
  ]
}
```

- `settings.avoidDesktopIcons` — enables the UI Automation icon scan (default true).
- `settings.reservedAreas` — manual cell rectangles kept free of widgets. Honoured
  always (also when the UIA scan fails or is disabled); an empty `monitor` matches every
  monitor. Grid coordinates are cell units relative to that monitor's work area.

---

## 6. Desktop icon occupancy (summary — details in UIA_DESKTOP_ICONS.md)

- `DesktopIcons.cpp` performs a one-shot read-only UI Automation query: find the desktop
  `SysListView32` List element, enumerate its `ListItem` children, read
  `CurrentBoundingRectangle` (screen pixels).
- `WidgetHost::RefreshDesktopIcons()` replaces `iconRects_` and logs a one-line summary.
  Trigger points: startup, AddWidget, drag release (FinishDrag), Explorer restart,
  display/DPI/settings change, Reset Layout, tray "Rescan desktop icons". Never polled.
- `CellBlockedByDesktop(monitor, col, row, cols, rows)` is the single predicate used by
  `IsPlacementFree()` (and therefore by `FindFreeCell`, `FindNearestFreeCell`,
  `ResetDefaultLayout`): true if the cell rectangle overlaps any reserved area or any
  icon rectangle (screen-space intersection test).
- If the scan fails (`succeeded == false`), the host logs the reason, keeps the old map
  empty and relies on reserved areas; placement still avoids other widgets.

---

## 7. Manager window

Native `ManagerWindow` (class `NordicWidgets.Manager`), lazily created, hidden instead of
destroyed on close. Client 540 × 358 DIP.

- ListView columns: Widget (registry display name), Monitor (short device name),
  Grid position (`col, row (WxH)`), Locked (Yes/No). The GUID is not displayed.
- `+ Add Widget` → popup menu built from `WidgetRegistry::Instance().Types()` at click
  time; choosing an item calls `WidgetHost::AddWidget(type)` (Weather absent until
  registered).
- `Remove Selected` → confirms via `MessageBox` only when `WidgetHasUserData()` is true.
- `Lock Position` / `Unlock Position` → label and enabled state follow the selected row
  (`LVN_ITEMCHANGED`); toggles only `cfg.locked`.
- `Reset Default Layout` → recomputes positions (Clocks right-most first, then others,
  avoiding widgets/icons/reserved areas); never touches `state`.
- `Start with Windows` checkbox (HKCU Run, unchanged).
- `Quit Nordic Widgets` → `RequestQuit()` (commits editor, saves config, closes host).
- Status line at the bottom mirrors `WidgetHost::DesktopIconStatus()` (last UIA scan
  summary or fallback message).

Tray icon: `Open Manager` (default), `Add Widget` submenu (dynamic, registry order),
`Rescan desktop icons`, `Quit Nordic Widgets`.

---

## 8. Visual system (Scandinavian Editorial)

| Token | Value |
|---|---|
| Warm White | `#F7F6F0` (card surface) |
| Soft Ivory | `#F0EEE6` (editor background) |
| Charcoal | `#30322F` (primary text) |
| Muted Sage | `#929B89` (accent: +, check, today dot, editor frame) |
| Warm Grey | `#A09E94` (muted text, rings, strike, thumb) |
| Subtle Border | `#E5E3DB` (1 px card outline) |

Corner radius: 15 DIP (window region via `CreateRoundRectRgn` + hairline `RoundRect`).
Widget spacing: the grid cell is `SM_CXICONSPACING/SM_CYICONSPACING`; an optional 1-cell
gap (`theme::kWidgetGapDip = 10`) documents the 8–12 DIP target. No gradients,
glassmorphism, heavy shadows, icons, textures or animations.

Fonts (`FontManager`, cached, invalidated on `WM_FONTCHANGE`):
1. `Manrope` (if installed) → "Manrope (installed)"
2. `Segoe UI Variable` — probes `Segoe UI Variable Display`, `Text`, `Small` → "Segoe UI Variable (installed)"
3. `Segoe UI` → "Segoe UI (fallback)"

No Johnston / Transport for London reference exists anywhere in the 1.1.0 source or
resources. No font files are bundled.

---

## 9. Rendering & idle behaviour

Unchanged from 1.0.0: two cached DIBSection layers per widget (`bgDc_` static card,
`backDc_` composed frame), `Refresh()` copies only `DynamicRect()` from the static layer
and invalidates only that rectangle, `Paint()` is one `BitBlt`. No continuous loop.
1.1.0 additions do not introduce timers: To-do repaints only on mutation/scroll; Memo
repaints only when text changes; InlineEditor is a normal Win32 window painted by the OS.

---

## 10. Desktop layer & diagnostics (summary — details in DESKTOP_LAYER.md)

- `DesktopLayerAdapter::Acquire()` unchanged: Progman (Win11 24H2+) → WorkerW hosting
  `SHELLDLL_DefView` (Win10 / earlier 11) → send `0x052C` to Progman and retry →
  bottom-most no-activate tool window fallback. No `HWND_TOPMOST`, no hooks/injection.
- 1.1.0 adds `desktopdiag::DescribeHierarchy / DescribeWindow / ZOrderIndex / ChildrenOrder`
  and `WidgetHost::LogDesktopDiagnostics(context)` which logs: layer mode, host class,
  whether `SHELLDLL_DefView` is a direct child and at which Z index, `SysListView32`
  presence, host child order (top→bottom), and for each widget: HWND, parent class,
  Z index within the parent, `above DefView` / `BELOW DefView`, and screen rect.
  Logged at startup, after Explorer restart, and every layer acquisition failure path.
- OLE drop rejection (`IDropTarget` → `DROPEFFECT_NONE` everywhere) is unchanged.


---

## 5. Desktop command workflow (1.2.0)

The system tray exposes desktop-wide operations without expanding the Manager window.

- **Desktop**: Hide/Show All, Lock/Unlock All, Reset Default Layout and Rescan Desktop
  Icons.
- **Tools**: Open Data Folder and Open Log File.

### Visibility state

`widgetsVisible_` is an in-memory session state. It is independent of
`WidgetConfig::enabled`, which represents a persisted disabled widget instance.

Widget HWNDs are created without `WS_VISIBLE`. After the widget renderer initializes
and its OLE drop target is registered, the host shows the window only when the session
visibility flag is true. This avoids an initial partially rendered frame and lets Explorer
recreation respect Hide All. A fresh process starts with widgets visible.

Hide All does not save configuration, change enabled flags, alter lock state or touch
To-do / Memo data.

### Bulk locking

`SetAllWidgetsLocked` updates only each instance's existing `locked` flag. It saves once
if at least one value changes, then refreshes the Manager list. Locking affects movement
only; all widget-specific controls remain usable.

### Release pipeline

The Windows workflow uses the repository's `windows-x64` CMake configure preset (Visual
Studio 2022, static CRT, logic tests enabled). It builds Release, runs
`NordicLogicTests.exe`, uploads `NordicWidgets.exe` as a workflow artifact, and attaches
the executable to a GitHub Release when a version tag is pushed. The executable is not
committed to the source tree.
