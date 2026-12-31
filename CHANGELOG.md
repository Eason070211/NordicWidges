# Changelog

## 1.2.0 — desktop workflow commands and Windows release pipeline

- Added tray **Desktop** commands: Hide/Show All Widgets, Lock/Unlock All Widgets,
  Reset Default Layout and Rescan Desktop Icons.
- Added tray **Tools** commands: Open Data Folder and Open Log File.
- Added bulk visibility and locking operations to WidgetHost. Bulk locking saves only
  when a widget's lock state actually changes.
- Hide All is session-only: it does not modify persisted enabled flags, positions, lock
  state, To-do data or Memo text. A fresh launch starts visible; Explorer recreation
  honours the active session visibility state.
- Widget windows are created hidden and shown only after renderer initialization.
- Hiding all widgets commits and closes any active To-do / Memo inline editor so the editor popup cannot remain floating above the hidden desktop widgets.
- The Windows build job is pinned to the `windows-2022` runner to match the project's Visual Studio 2022 generator.
- Replaced two deprecated `wcsncpy` calls in the Manager list population with bounded `std::wmemcpy` and explicit termination to keep the MSVC build warning-free.
- Added a Windows x64 GitHub Actions workflow to build the Visual Studio 2022 Release
  executable, run host-side logic tests, upload the executable as a workflow artifact,
  and attach it to GitHub Releases on version tags.
- Updated project and executable resource version to 1.2.0.
- No local Windows build is claimed; the hosted workflow must provide the Windows result.


## 1.1.4 — fix: widgets can sit flush against desktop icons (pixel-accurate drag placement)

- Reported: an ordinary desktop icon could be dragged next to a widget, but dragging a
  large widget (e.g. 3×3 To-do) near icons always left one empty cell between them, and a
  nominal 3×3 gap could not be used. Root cause was not the widget rectangle as such but
  the placement model: widgets could only live on grid columns/rows, and a drop was
  accepted or rejected per whole grid cell (`IsPlacementFree` / `CellBlockedByDesktop`),
  so any icon crossing a cell boundary blocked the entire cell even though the remaining
  area was empty.
- `WidgetConfig` gains optional `position.offsetX` / `position.offsetY` (fine pixel
  offset inside the cell, `0 <= offset < cell size`). Old config files without these
  fields load as offset 0 and behave exactly as before; the JSON schema stays at 1.
- Drag release (`FinishDrag`) now uses pixel-accurate collision: the widget rectangle is
  tested against desktop icons, other widgets and reserved areas with edge contact
  allowed (`IsPixelRectFree`). Candidate positions are the normal grid lines plus every
  obstacle edge (`left - w`, `right`, `top - h`, `bottom`) and the work-area edges; the
  free candidate closest to where the widget was dropped wins (`FindFreePixelPosition`).
  Result: on the grid the familiar snap is kept; when icons block the grid slot the
  widget slides flush against the icon (or into an off-grid 3×3 gap) without overlapping.
  If no legal position exists at all, the widget returns to its previous saved position.
- `CreateWindowForInstance`, `OnDisplayChanged` and `ResetDefaultLayout` handle the new
  offsets (clamped into the work area, offsets cleared on reset); `AddWidget` and
  reserved-area / manager flows are unchanged.
- Version 1.1.4 (resource 1.1.4.0).

## 1.1.3 — fix: inline editor still opened scrolled sideways until clicked

- In 1.1.2 the EDIT child was resized to full width, but its text and selection were
  still assigned during `WM_CREATE`, while the edit was still at its 8–10 px placeholder
  width. The EDIT stored the horizontal scroll offset computed for that tiny width and
  kept it after the resize, so the text opened shifted/cut off and only returned to
  normal after a click reset the caret and scroll position.
- `InlineEditor::Open()` now creates the popup, runs `LayoutEdit(popup)` with the final
  popup size, and only then applies the initial text and selection
  (`ApplyInitialTextAndSelection()`). After `SetFocus` it verifies focus once (retrying
  with `SetActiveWindow`) and forces `EM_SCROLLCARET` plus an immediate repaint, so the
  editor opens in its correct state without an extra click.
- Version 1.1.3 (resource 1.1.3.0); no other behaviour change.

## 1.1.2 — fix: inline editor showed only a sliver of the text

- Fixed the To-do / Memo input popup showing only the last half character while editing.
  `LayoutEdit()` called `GetClientRect()` on the popup from inside `WM_CREATE`; for a
  freshly created popup that can return 0×0 before the initial size is applied, so the
  EDIT child kept the 8 px minimum width. With `ES_AUTOHSCROLL` and the text pre-selected,
  the edit scrolled to the caret and only a sliver near the right edge was visible.
  - `LayoutEdit()` now falls back to the popup's window rect (the popup has no
    non-client area; the frame is painted in `WM_PAINT`) when the client rect is empty.
  - `InlineEditor::Open()` re-runs `LayoutEdit(popup)` after `ShowWindow` and re-applies
    the initial selection (single-line: select-all for quick replace; multi-line: caret at
    end), so scrolling is recalculated with the final width.
  - Vertical padding inside the popup is now `pad / 2` instead of `pad`, giving the EDIT
    control enough height for the 13 DIP font at 100–200% scaling.
- Version 1.1.2 (resource 1.1.2.0); no UI, schema or behaviour change otherwise.

## 1.1.1 — fix: startup crash on Windows in the desktop icon scan

- **Fixed "无法启动" (app exits immediately on Windows).** Field log from the 1.1.0
  cross-compiled binary stopped after `Desktop layer at startup`; Windows Application
  Error event 1000 reported `Exception code: 0x40000015` (`STATUS_FATAL_APP_EXIT`) at
  offset `0x4b34a`, inside `__gnu_cxx::__verbose_terminate_handler` ("terminate called
  without an active exception"). Disassembly of the 1.1.0 exe showed why: MinGW-w64
  GCC 10 at `-O2` devirtualised `uia->GetRootElement(...)` on the file-local abstract
  UIA "interface" structs (no overrider exists in the translation unit) into a direct
  `call __cxa_pure_virtual`. It only took effect when `CoCreateInstance(CUIAutomation)`
  succeeded — which is every normal Windows 10/11 desktop — so the process aborted
  before the tray icon and widgets were created. (The same devirtualisation also dead-
  code-eliminated all remaining UIA calls and `SysAllocString`.)
- **Fix:** `src/core/DesktopIcons.cpp` now calls the UIA methods through the COM vtable
  with explicit function-pointer types (`ComSlot<Fn>(obj, slot)`, same slot numbers:
  `IUIAutomation` 5/23/25, `IUIAutomationElement` 5/6/43,
  `IUIAutomationElementArray` 3/4, `IUnknown::Release` 2). No C++ virtual interface
  structs remain. `ScanDesktopIcons()` and `WidgetHost::RefreshDesktopIcons()` wrap the
  scan in `try/catch(...)`; `wWinMain` catches any exception escaping the host.
- Added `oleaut32` to `target_link_libraries` (`SysAllocString` / `VariantClear` are now
  live code again). Import table of the new build: ADVAPI32, COMCTL32, GDI32, KERNEL32,
  msvcrt, ole32, OLEAUT32, SHELL32, USER32 — all system DLLs.
- MinGW verification builds add `-fno-devirtualize` as defence in depth (MSVC build
  options unchanged).
- Verified by build + disassembly: 1.1.1 exe contains **0** `call __cxa_pure_virtual`
  sites and the expected vtable-slot calls in `ScanDesktopIcons`
  (`call *0x28/0xb8/0xc8/0x30/0x18/0x20/0x158(%rax)`). Host logic tests: 450664 checks,
  0 failures. Not yet re-run on Windows at time of writing — see `docs/TESTING.md` §5.
- Version 1.1.1 (resource 1.1.1.0); UI, features, config schema identical to 1.1.0.
- Docs: `docs/UIA_DESKTOP_ICONS.md` §2.1/§2.4/§3 updated with the postmortem;
  `docs/TESTING.md` §5 records the 1.1.0 Windows failure.

## 1.1.0 — feature expansion and desktop integration refinement

- Added interactive **To-do List** widget (3×3): add via native single-line popup (Enter
  commits, Escape cancels), toggle complete, edit text, right-click delete, wheel scroll,
  per-instance persistence in config `state.tasks`.
- Added **Memo** widget (3×2): native multi-line popup editor, plain text, ~600 ms
  debounced autosave, per-instance persistence in `state.text`.
- Added `InlineEditor` native input popup (WS_EX_TOOLWINDOW, not in the taskbar).
- Extended `IWidget` with pointer routing (`OnPointerDown/Move/Up`, `OnMouseWheel`,
  `OnContextMenu`, `HasUserData`); host drag now starts only after the system drag
  threshold on non-interactive areas; locked widgets stay interactive.
- Desktop icon avoidance: one-shot read-only UI Automation scan (`DesktopIcons.cpp`),
  grid-cell occupancy test in placement; manual `settings.reservedAreas` fallback.
- Desktop-layer diagnostics logging (layer mode, parent classes, DefView relation,
  Z-order, child order, per-widget parent/Z/rect); `desktopdiag` helpers.
- Manager: new columns (no GUID), dynamic `+ Add Widget`, removal confirmation for
  content-bearing widgets, dynamic Lock/Unlock label, desktop icon status line.
- Tray: dynamic `Add Widget` submenu, `Rescan desktop icons`.
- Scandinavian Editorial palette (`#F7F6F0`, `#F0EEE6`, `#30322F`, `#929B89`, `#A09E94`,
  `#E5E3DB`), 15 DIP corner radius; font order Manrope → Segoe UI Variable → Segoe UI;
  all Johnston 100 references removed.
- Version 1.1.0 (resource 1.1.0.0); config schema unchanged and backwards compatible.
- Docs: added ARCHITECTURE.md, UIA_DESKTOP_ICONS.md; updated DESKTOP_LAYER.md,
  TESTING.md, README.md; tests extended with 1.1.0 state shapes.

## 1.0.0 — initial release

- Clock (2×2), Calendar (3×2), Manager window, tray icon, autostart, Per-Monitor DPI V2,
  desktop layer adapter with fallback, OLE drop rejection, atomic JSON configuration.
