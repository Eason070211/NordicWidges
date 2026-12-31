# Desktop layer: research notes, implementation and limits

This document explains how `DesktopLayerAdapter` + `WidgetHost` place widget windows on
the Windows desktop layer, why the approach was chosen, what the known limitations are,
and how to check the result on a real Windows machine.

**Nothing here has been run on Windows yet** (the authoring environment was Linux). The
code follows the documented/observed behaviour of Explorer's desktop window hierarchy;
use the checklist in `docs/TESTING.md` to confirm each point.

---

## 1. The relevant part of Explorer's window hierarchy

Explorer's desktop consists of two layers inside a top-level host window:

```
Progman                          top-level window, class "Progman", title "Program Manager"
 └─ SHELLDLL_DefView             hosts the desktop view (class "SHELLDLL_DefView")
     ├─ SysListView32            class "SysListView32", window name "FolderView"
     │   └─ ...                  the desktop icons (one item per icon)
     └─ (other view children)
```

On Windows 10 (and Windows 11 before 24H2) the desktop view usually lives under a
`WorkerW` window instead of directly under `Progman`:

```
Progman
WorkerW                          top-level, class "WorkerW"
 └─ SHELLDLL_DefView
     └─ SysListView32 ("FolderView")
WorkerW                          (an extra worker spawned on request; used as wallpaper layer)
```

On Windows 11 24H2 and later, `SHELLDLL_DefView` is again a direct child of `Progman`.

Key properties that matter:

- `Progman` / the desktop `WorkerW` sit at the **bottom of the top-level z-order**. Every
  normal application window is above them, so a child of these windows is automatically
  covered by ordinary windows — without any `WS_EX_TOPMOST`.
- `SHELLDLL_DefView` is a child that fills the desktop; `SysListView32` fills it and draws
  the icons and wallpaper. Child windows are painted and hit-tested in sibling z-order,
  so a child placed **above** `SHELLDLL_DefView` in the host's child order is visible and
  receives mouse input; a child placed **below** it is drawn over by the list view and
  cannot receive clicks on its visible area (the list view covers every pixel).
- `Progman` / `WorkerW` are not activatable application windows; clicking a child does not
  raise them above normal windows.

### The `0x052C` message

Sending `WM_COMMAND`-style message `0x052C` (`SendMessageTimeout(progman, 0x052C, 0, 0, ...)`)
asks Explorer to create the extra `WorkerW` that wallpaper applications parent themselves
to. It is undocumented but has been stable for years. `DesktopLayerAdapter` sends it
**only as a fallback** when neither a `Progman`-hosted nor a `WorkerW`-hosted
`SHELLDLL_DefView` can be found, and then retries the lookup. In the normal case
(Windows 10/11 with default Explorer) the message is not needed at all.

---

## 2. What `DesktopLayerAdapter` does

`DesktopLayerAdapter::Acquire()` (`src/core/DesktopLayerAdapter.cpp`):

1. If a previously resolved host handle is still a valid window, reuse it.
2. `FindWindowW(L"Progman", nullptr)`. If not found → **fallback**.
3. If `Progman` has a direct child `SHELLDLL_DefView` → mode **Progman**, host = `Progman`.
4. Else enumerate top-level windows; find a `WorkerW` that has a `SHELLDLL_DefView` child →
   mode **WorkerW**, host = that `WorkerW`.
5. Else `SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL | SMTO_ABORTIFHUNG, 500)`
   and repeat steps 3–4 (plus one documented variant `(0x052C, 0x0D, 0x01)`).
6. Still nothing → **fallback** (returns `nullptr`).

Handles are never cached across shell restarts (the `IsWindow` check invalidates them) and
never written to disk or hard-coded.

### Widget window placement

`WidgetHost::CreateWindowForInstance` (`src/core/WidgetHost.cpp`):

- If a host exists: creates the widget window with
  `WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS` and parent = host, then
  `SetWindowPos(hwnd, HWND_TOP, ...)` → above `SHELLDLL_DefView` among the host's children.
- Position: the logical position is stored in screen coordinates (monitor work-area origin +
  grid cell × cell size) and converted with `MapWindowPoints(HWND_DESKTOP, host, ...)`, so
  negative-coordinate multi-monitor layouts work.
- `SetWindowRgn` with `CreateRoundRectRgn` gives the rounded silhouette (12 DIP radius).
- `RegisterDragDrop(hwnd, host)` registers the drop target (see §4).

### Why this satisfies the requirements

| Requirement | How |
|---|---|
| Widget is on the desktop, not a floating window | It is a child of Explore's desktop host; it has no top-level presence, no taskbar button (child windows never appear in the taskbar), no caption. |
| Ordinary windows cover the widget | The host lives at the bottom of the top-level z-order; no `TOPMOST` flag anywhere. |
| Widget never jumps above apps | Child of a non-foreground host window; never activated; z-order within host only. |
| Widget is visible and draggable | Placed above `SHELLDLL_DefView`; mouse messages go to the widget; `SetCapture` keeps the drag. |
| Win+D (Show Desktop) | "Show Desktop" raises the desktop (Progman/WorkerW), it does not hide or destroy it, so its child widgets stay visible; after restoring, the raised apps cover them again. |
| Explorer restart | Explorer destroys `Progman`/`WorkerW`, which destroys child widgets. `TaskbarCreated` → re-`Acquire()` → recreate windows → re-add tray icon (with a short retry timer while Explorer is starting). |

---

## 3. Alternatives considered and rejected

| Approach | Why not |
|---|---|
| Parent to the *wallpaper* `WorkerW` (the empty one behind the icons, classic "dynamic wallpaper" trick) | The widget would be drawn **behind** `SHELLDLL_DefView`/`SysListView32`: invisible under the desktop background and unable to receive the mouse. |
| Plain top-level window | Either it sits above all apps (`TOPMOST` — forbidden by the spec), or it behaves like a normal window (taskbar button, activation, Alt+Tab) or disappears behind the desktop on Win+D. |
| `SetParent(Progman)` "pinning" tricks / `SHELLDLL_DefView` spoofing | Unreliable across Windows versions and can break the desktop. Avoided. |
| Windows Shell hook (`SetWindowsHookEx`), `AppBar`, shell namespace extension, Active Desktop, Explorer context-menu/New-menu registration, DLL injection | Explicitly forbidden by the spec; also fragile (Explorer crashes / UAC / 32-64-bit) and unnecessary. |
| `WS_EX_LAYERED` / per-pixel alpha / DWM blur | Not needed (opaque cards); avoids extra composition cost. |

No code ever writes into another process's memory, calls `WriteProcessMemory` /
`CreateRemoteThread`, or installs hooks. The only Explorer-specific operations are
`FindWindow`, `EnumWindows`, `GetWindowRect`/`IsWindow`-style queries, `SetParent` via
`CreateWindowEx(parent)`, `SetWindowPos`, and the single `0x052C` `SendMessageTimeout`.

---

## 4. Drag & drop from the desktop onto a widget

- OLE drag & drop is the only supported path: `OleInitialize` at startup,
  `RegisterDragDrop(hwnd, this)` per widget window, `RevokeDragDrop` on window destruction.
- `WidgetHost` implements `IDropTarget`:
  `DragEnter` / `DragOver` / `Drop` always set `*pdwEffect = DROPEFFECT_NONE` (and `Drop`
  does nothing). `DragLeave` is a no-op.
- Expected UX when dragging a desktop file/shortcut over a widget: the cursor shows the
  **"no drop"** state, releasing the mouse does nothing, the file is not opened, executed or
  imported, and the widget is unchanged.
- The desktop's own drag & drop is unaffected: we never register anything on Explorer's
  windows; only the widget's own HWND is a drop target.

**Why a child of the desktop host still receives OLE drags:** OLE finds the drop target
from the window under the cursor (`WindowFromPoint` + registered targets), which works
for child windows of `Progman`/`WorkerW` just like for any other window in the same
desktop/session. This is the one item that most deserves an explicit real-world check
(see `docs/TESTING.md` §3.4) because it depends on Explorer's drag loop targeting our
child window.

### If a real-desktop check shows the drop is not intercepted

Possible platform limitation: on some builds the desktop list view may capture the drag
at a level where child windows never see `IDropTarget` messages. Mitigations, in order:

1. Confirm the widget really is above `SHELLDLL_DefView` (Spy++ / WinSpy++ child list).
2. Keep `WS_CLIPSIBLINGS` but ensure no `WS_EX_TRANSPARENT`; verify `RegisterDragDrop`
   succeeded (the host logs nothing on failure — check with a debugger breakpoint).
3. Fallback design if a platform build cannot deliver `IDropTarget` to desktop-host
   children: create the widget as a **layered child** sibling that also registers as an
   OLE drop target through a helper top-level 0×0 window positioned under the cursor
   only during `DragEnter`… (not implemented; would need verification). Documented here
   as the backup plan, not claimed as working.

---

## 5. Known limitations (to be confirmed on Windows)

1. **Widgets covering desktop icons.** 1.0.0 avoided only widget-to-widget overlap. 1.1.0
   adds a read-only UI Automation scan of the desktop icon list view (`DesktopIcons.cpp`)
   so grid cells occupied by icons are avoided, plus a manual `settings.reservedAreas`
   fallback. The scan is opportunistic: whether UIA exposes the icons on every Windows
   build/Explorer configuration is verified on real Windows (see
   `docs/UIA_DESKTOP_ICONS.md`, including the verification procedure). If the scan fails
   the host logs it and falls back to widget overlap + reserved areas. Reading the
   ListView via `ReadProcessMemory` remains deliberately not implemented.
2. **Virtual desktops (Task View).** `Progman` is shared across virtual desktops to varying
   degrees between Windows versions. Whether widgets appear on all virtual desktops or only
   the original one has not been verified.
3. **Full-screen apps / games / UAC secure desktop.** Ordinary windows and full-screen apps
   cover the widget (desired). The UAC secure desktop is a separate desktop and never shows
   widgets.
4. **Fallback mode** (`Progman`/`WorkerW` not found, e.g. a third-party desktop replacement):
   widgets are top-level `WS_POPUP` + `WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE` kept at
   `HWND_BOTTOM`. They work for display and dragging but: after Win+D the desktop is raised
   above them until they are re-lowered; some desktop replacements may hide them; they do
   not appear in Alt+Tab (tool window). The host logs which mode it uses to
   `nordicwidgets.log`.
5. **Third-party wallpaper tools** (Wallpaper Engine, Lively, etc.) also re-parent/restructure
   `WorkerW`. If such a tool is running, the adapter may find a different `WorkerW` that hosts
   the view (still correct) or fall back. Not verified in combination.
6. **DPI change of a child window.** `WM_DPICHANGED` is delivered to top-level windows; child
   widgets therefore do not rely on it. The host re-resolves monitor DPI on
   `WM_DISPLAYCHANGE` / `WM_SETTINGCHANGE` / `WM_DPICHANGED` (host window) and on drag
   release, and re-lays out widgets from their grid coordinates.
7. **Mouse wheel on the Calendar** relies on Windows 10's default "scroll inactive windows
   when I hover over them". With that option disabled, the wheel will not reach the widget
   (the widget never takes focus by design); month browsing is an optional convenience only.

---

## 6. Inspecting on your machine

- **Spy++** (Visual Studio) or **WinSpy++**: find the `NordicWidgets.Widget` window; its
  parent should be `Progman` or a `WorkerW` that also has a `SHELLDLL_DefView` child.
  In the child list of the host, the widget must be listed above `SHELLDLL_DefView`.
- `%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log` records the layer mode at startup and
  after every shell restart, e.g. `Desktop layer at startup: WorkerW (desktop view host)`.


---

## 7. Diagnostics added in 1.1.0

`WidgetHost::LogDesktopDiagnostics(context)` writes a compact report to
`nordicwidgets.log` at startup, after an Explorer restart, and on every acquisition
failure path. Example lines:

```
Desktop diagnostics [startup]: mode=WorkerW (desktop view host); host=WorkerW;
  SHELLDLL_DefView child=yes at z=1 (SysListView32 present);
  children(top->bottom)=[NordicWidgets.Widget, NordicWidgets.Widget, SHELLDLL_DefView]
widget[0] Clock hwnd=0x00000000001A0B2C parent=WorkerW z=0 (above DefView) rect=(1290,0)-(1440,150)
widget[1] Calendar hwnd=0x00000000001A0D4E parent=WorkerW z=1 (above DefView) rect=(1065,0)-(1290,150)
```

What each field answers from the 1.1.0 plan:

| Question | Field in the log |
|---|---|
| Desktop layer mode | `mode=…` (`Progman`, `WorkerW`, `Fallback`) |
| Parent window class of every widget | `widget[i] … parent=…` |
| Parent HWND containing `SHELLDLL_DefView` | `host=…; SHELLDLL_DefView child=yes at z=…` |
| Widget position in the host child Z-order | `widget[i] … z=…` and `children(top->bottom)=[…]` |
| Widget above or below the icon view | `(above DefView)` / `(BELOW DefView)` |
| Failure to acquire/restore the desktop host | `Desktop layer after shell restart: … (desktop host not restored - fallback windows)` and `host=<none> (fallback: bottom-most popup tool windows)` |
| Explorer restart modifies hierarchy | compare `[startup]` and `[shell-restart]` reports |
| Win+D appearance | manual check (see `docs/TESTING.md`); no hierarchy change is expected |

Diagnostic helpers live in `DesktopLayerAdapter.h/.cpp` (`namespace desktopdiag`):
`WindowClass`, `DescribeWindow`, `ZOrderIndex` (0 = top-most sibling),
`ChildrenOrder`, `DescribeHierarchy` — all read-only Win32 queries on windows belonging
to the desktop host; they never access another process's memory.

Related log lines:
- `Nordic Widgets 1.1.0 starting`
- `UI font: Manrope (installed)` / `Segoe UI Variable (installed)` / `Segoe UI (fallback)`
- `Desktop icons: UIA scan: ok, listView=found, items=N, rects=N, elapsed=…ms`
- `Desktop icons: … -> reserved-area fallback active` when the scan fails.

### Reproducing the icon-overlap investigation

1. Put several icons in the top-left of the primary monitor.
2. Start the app fresh; read the `[startup]` diagnostics and `Desktop icons:` line.
3. Confirm from the `widget[i]` lines that each widget's `rect` does not intersect any
   icon rectangle, and that `(above DefView)` is reported (a `BELOW DefView` means the
   widget is painted behind the icon view — set `HWND_TOP` in `CreateWindowForInstance`
   and inspect `children(top->bottom)` to see where the widget actually landed).
4. Restart Explorer and compare `[shell-restart]` with `[startup]`.
