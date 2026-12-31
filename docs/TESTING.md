# Testing, acceptance checklist and performance measurement — 1.2.0

> **Environment status.** Authored and cross-compiled on Linux: MinGW-w64 GCC 10 →
> `NordicWidgets.exe` (PE32+ x86-64), zero warnings; host-side logic tests `450664
> checks, 0 failures`.
>
> **Windows field test so far (2026-12-31):** the 1.1.0 cross-compiled exe was run on a
> real Windows 10/11 machine and failed to start — log ended at `Desktop layer at startup`,
> Application Error event 1000 showed `0x40000015` at offset `0x4b34a`; root cause was
> the MinGW `-O2` devirtualisation to `__cxa_pure_virtual` in the UIA scan (details in
> `docs/UIA_DESKTOP_ICONS.md` §2.4 and §5 below). **1.1.1 fixed that** and was confirmed
> to start on Windows (user log reached `Widget host started`; To-do widget rendered).
> **1.1.2** fixed the inline editor being only 8 px wide; a follow-up report showed the
> text still opened shifted until a click (scroll offset computed at placeholder width),
> fixed in **1.1.3**. **1.1.4** changes drag-release placement to pixel-accurate
collision so a widget can sit flush against a desktop icon (optional `offsetX/offsetY`).
1.1.4 has not yet been re-run on Windows; **MSVC has not been run.** Every `[ ]` item below is open until checked
> on a real Windows 10/11 machine. Fill in the results log (§5) — never assume a pass.

---

## 1. Build checks (Windows, MSVC — not run in the authoring environment)

- [ ] `scripts\build-release.bat` (or `cmake --preset windows-x64` +
      `cmake --build --preset release`) configures and builds with **0 errors**.
- [ ] Release build is x64, static CRT (`dumpbin /dependents NordicWidgets.exe` shows no
      VC runtime DLLs), manifest embedded (Per-Monitor V2 DPI, common controls v6,
      `asInvoker`), version resource = 1.1.4.0.
- [ ] `build-release\Release\NordicLogicTests.exe` → `0 failures`.
- [ ] Optional cross-check: `scripts\cross-build-mingw.sh` (already passes on Linux).

Record compiler warnings (expected: none; `/W4 /permissive-`).

---

## 2. Acceptance criteria (1.1.0 specification)

| # | Criterion | Where tested | Pass |
|---|---|---|---|
| 1 | Existing Clock still works | §3.7 | [ ] |
| 2 | Existing Calendar still works | §3.8 | [ ] |
| 3 | Manrope preferred over Johnston 100; order Manrope → Segoe UI Variable → Segoe UI | §3.1 | [ ] |
| 4 | To-do can create tasks | §3.3 | [ ] |
| 5 | To-do can edit tasks | §3.3 | [ ] |
| 6 | To-do can complete and uncomplete tasks | §3.3 | [ ] |
| 7 | To-do can delete tasks | §3.3 | [ ] |
| 8 | Tasks persist after restarting | §3.3 / §3.12 | [ ] |
| 9 | Memo supports multiple lines | §3.4 | [ ] |
| 10 | Memo automatically saves | §3.4 | [ ] |
| 11 | Memo persists after restarting | §3.4 / §3.12 | [ ] |
| 12 | Widget clicks do not accidentally start dragging | §3.2 | [ ] |
| 13 | Widget dragging still works | §3.2 | [ ] |
| 14 | Locked widgets remain interactive | §3.2 | [ ] |
| 15 | Manager dynamically lists available widget types | §3.9 | [ ] |
| 16 | Remove Selected works safely (confirmation with content) | §3.9 | [ ] |
| 17 | Reset Layout does not erase content | §3.9 | [ ] |
| 18 | Desktop icon overlap investigated on real Windows | §3.5 / DESKTOP_LAYER §7 | [ ] |
| 19 | UI Automation detection tested or documented fallback provided | §3.5 / UIA_DESKTOP_ICONS §6 | [ ] |
| 20 | Real Explorer file drag-and-drop rejected on widgets | §3.6 | [ ] |
| 21 | Normal Windows file operations still work | §3.6 | [ ] |
| 22 | Explorer restart restores widgets and their data | §3.12 | [ ] |
| 23 | No Python or Node runtime needed | §3.1 | [ ] |
| 24 | Actual Windows Release build succeeds | §1 | [ ] |
| 25 | No fabricated test results or performance numbers | §5 | [ ] |

---

## 3. Manual test procedures

Prepare a clean profile: close the app, delete `%LOCALAPPDATA%\NordicWidgets\widgets.json`.
Use the log `%LOCALAPPDATA%\NordicWidgets\nordicwidgets.log` throughout.

### 3.1 First run, logging, font (criteria 3, 23)
- [ ] Start `NordicWidgets.exe`: tray icon appears, Clock (2×2) and Calendar (3×2) appear
      at the right of the primary monitor, no taskbar button, no console window.
- [ ] Log contains `Nordic Widgets 1.1.0 starting`, `UI font: …` and
      `Desktop layer at startup: …`.
- [ ] With Manrope installed → `UI font: Manrope (installed)`; without Manrope on
      Windows 11 → `Segoe UI Variable (installed)`; Windows 10 without Manrope →
      `Segoe UI (fallback)`. (Install/uninstall Manrope to exercise all three; verify no
      mention of Johnston anywhere in the binary strings or log.)
- [ ] Task Manager: only `NordicWidgets.exe`, no other runtime processes.

### 3.2 Pointer routing: click vs drag, lock (criteria 12, 13, 14)
- [ ] Left-click (no movement) on Clock, Calendar, To-do background, Memo header: widget
      does not move.
- [ ] Click the To-do `+`, a checkbox, task text, Memo body: the click acts on the
      control and the widget does NOT move.
- [ ] Press on a non-interactive area (To-do title "Tasks", empty list space, Memo
      "MEMO" caption strip, Clock/Calendar background), move > ~4 px, release: widget
      follows the cursor and snaps to a grid cell.
- [ ] Press on a non-interactive area, release without moving: nothing moves.
- [ ] Lock a widget (context menu or Manager): dragging no longer moves it; clicking `+`,
      checkbox, task text, Memo body still works fully.
- [ ] Unlock: dragging works again.

### 3.3 To-do List (criteria 4–8)
- [ ] Manager → `+ Add Widget` → `To-do List`: appears 3×3 cells, "Tasks" header, sage `+`,
      Warm White card, Charcoal text.
- [ ] Click `+`: a draft row appears and a single-line input popup opens over the row with
      keyboard focus. Type "Buy milk", press Enter: row shows the task; log/JSON
      `widgets.json` → `state.tasks` contains it.
- [ ] Click `+`, type "abc", press Escape: draft disappears, no task added.
- [ ] Click `+`, press Enter with empty text (or only spaces): no task added.
- [ ] Click the circle next to "Buy milk": fills sage with a check, text turns Warm Grey
      with a strike; click again: back to incomplete. Task stays visible both ways.
- [ ] Click the text "Buy milk": popup opens pre-filled and pre-selected; type "Buy oat
      milk", Enter: text updated. Open editor, change text, Escape: original text kept.
- [ ] Right-click a task: menu shows Edit task / Delete task; Delete removes the row.
      Right-click on empty list space: standard widget menu (Lock/Remove/Manager).
- [ ] Add 12 tasks: list scrolls with the mouse wheel and a thin Warm Grey thumb appears
      at the right; wheel up returns; adding a task scrolls it into view.
- [ ] Add a second To-do widget: its list is independent of the first.
- [ ] Close the app (tray → Quit) and restart: all tasks, their order, completed states
      and edited texts are restored. Long text shows an ellipsis, not an overflow.
- [ ] Unicode text (accents, CJK, emoji) commits and survives restart.

### 3.4 Memo (criteria 9–11)
- [ ] Manager → `+ Add Widget` → `Memo`: 3×2 cells, "MEMO" caption, placeholder
      "Click to write...".
- [ ] Click the body: a multi-line popup opens over the body with the caret at the end.
      Type two lines using Enter: text appears wrapped in the memo; Enter inserts a new
      line (does not close the popup).
- [ ] While typing, after ~0.6 s quiet the log shows no errors and `state.text` in
      `widgets.json` updates (check file modification time — one write per burst, not per
      keystroke).
- [ ] Press Escape (or Ctrl+Enter, or click elsewhere): popup closes, text stays and is
      saved.
- [ ] Restart the app: memo text preserved, including blank lines and unicode.
- [ ] Add a second Memo: independent content.
- [ ] Dragging the memo by the "MEMO" caption strip works; clicking the body never drags it.
- [ ] Very long text is clipped to the body (no overflow outside the card).
- [ ] `Reset Default Layout` and Explorer restart keep memo text (see §3.9, §3.12).

### 3.5 Desktop icon overlap investigation + UIA (criteria 18, 19)
Run the full procedure in `docs/UIA_DESKTOP_ICONS.md` §6 on both Windows 10 and Windows 11
(or the builds available):
- [ ] Record the startup `Desktop diagnostics [startup]` block and `Desktop icons:`
      line; verify each widget's parent class and `(above DefView)`.
- [ ] Place icons in the top-left cells; widgets added or dragged there snap away from
      icon cells when the scan reports `rects > 0`.
- [ ] If the scan reports `listView=missing` or `failed`, record the exact line and the
      Windows build, then verify the documented fallback:
      `"avoidDesktopIcons": false` + `settings.reservedAreas` keeps widgets out of the
      reserved cells. (Fallback is documented in `docs/UIA_DESKTOP_ICONS.md` §2.3.)
- [ ] Tray → `Rescan desktop icons` logs exactly one new scan; no scan appears while idle
      (log stays unchanged over several minutes).

### 3.6 Drag & drop rejection (criteria 20, 21)
- [ ] With real desktop icons visible (not a simulated drop), drag a file/shortcut from
      the desktop onto each widget type: cursor shows "no drop", no `DROPEFFECT`, the
      file is not opened/moved/copied, desktop icon stays where it was.
- [ ] Drag a file within the desktop (icon to another spot) and into an Explorer window:
      normal Windows behaviour unchanged.
- [ ] Right-click desktop → New / context menus unchanged; no shell extension installed.

### 3.7 Clock (criterion 1)
- [ ] Shows HH:MM 24 h, centred, lightweight Charcoal numerals on Warm White; updates at
      the minute boundary (second boundary if `state.showSeconds = true`).
- [ ] Change system time zone/DST: updates within the next wake-up.

### 3.8 Calendar (criterion 2)
- [ ] Current month title (weight 500), Monday-first weekday labels Warm Grey, dates
      Charcoal, Muted Sage dot under today; updates at local midnight.
- [ ] Wheel over Calendar browses months (no wrap bugs); a new day resets to current month.
- [ ] Leap-year / month lengths spot check (Feb 2028, Feb 2029).

### 3.9 Manager (criteria 15–17)
- [ ] Columns: Widget, Monitor, Grid position, Locked — no GUID column.
- [ ] `+ Add Widget` menu lists exactly Clock, Calendar, To-do List, Memo (no Weather).
- [ ] Select a Clock row → button reads `Lock Position`; click → Locked = Yes, button
      becomes `Unlock Position`; selection with no row disables Remove/Lock.
- [ ] `Remove Selected` on Clock/Calendar removes immediately; on a To-do/Memo with
      content asks for confirmation (No keeps it, Yes removes; with empty content no
      prompt). Right-click → Remove on a widget with content asks as well.
- [ ] `Reset Default Layout`: widgets move to default order (Clocks right-most); tasks
      and memo text unchanged afterwards (verify before/after in `widgets.json`).
- [ ] `Start with Windows` toggles HKCU Run entry; `Quit Nordic Widgets` exits cleanly
      (tray icon gone, widgets gone, log `Widget host stopped`).

### 3.10 Tray menu
- [ ] Right-click tray: Open Manager, Add Widget ▸ (dynamic list), Rescan desktop icons,
      Quit Nordic Widgets. Left-click opens Manager. Add Widget from tray works for all
      four types.

### 3.11 Idle behaviour (no continuous render loop)
- [ ] Leave the app idle for 5 minutes without mouse movement: `nordicwidgets.log`
      unchanged; Task Manager CPU time of the process increases only at minute ticks
      (Clock refresh).
- [ ] To-do and Memo cause zero repaint when idle (no timer firing; check with a
      diagnostic tool or CPU delta ~0).

### 3.12 Compatibility, Explorer restart, DPI, multi-monitor (criterion 22)
- [ ] During the session: `TaskbarCreated received - Explorer restarted`, a fresh
      `Desktop icons:` line, `Desktop diagnostics [shell-restart]`, widgets and their
      tasks/memo return; tray icon returns.
- [ ] Win+D / Show Desktop: widgets remain in their expected place (see DESKTOP_LAYER §5
      for fallback-layer caveat); ordinary windows cover widgets (never topmost).
- [ ] Display scaling 100% → 125% → 100%: widgets re-snap on the grid, content wraps
      correctly, fonts crisp, corner radius scaled.
- [ ] Resolution change and second monitor: drag a widget across monitors, DPI updates,
      returns after restart on the stored monitor; icons/reserved areas on each monitor
      respected.
- [ ] Reboot / logoff with widgets containing tasks and memo text — check
      `WM_QUERYENDSESSION` save path: content intact and autostart entry works after
      re-login.

---

## 4. Performance measurement (fill in on the real Windows machine)

Use `scripts\measure-perf.ps1` (samples CPU time and working set over an idle window) or
Task Manager / Performance Monitor. **Do not fill with estimates — numbers must come from
the machine under test.**

| Scenario | Working set (MB) | Handles | Threads | CPU % idle (60 s) | CPU time delta (60 s) |
|---|---|---|---|---|---|
| Idle, 4 widgets (Clock, Calendar, To-do, Memo) | | | | | |
| Idle, Clock + Calendar only | | | | | |
| Drag in progress | | | | | |
| UIA rescan (tray) — wall time | log `elapsed=` | | | | |
| After Explorer restart, settled | | | | | |

Pass notes: single process; no worker threads; idle CPU ≈ timer-tick only.

---

## 5. Results log (append runs here)

| Date | Build / machine | Result | Notes |
|---|---|---|---|
| 2026-12-31 | Linux, MinGW-w64 GCC 10 cross-compile (authoring env) | Build OK, 0 warnings; unit tests 450664 checks / 0 failures | 1.1.0 `NordicWidgets.exe` PE32+ x86-64 produced; not executed in the authoring env |
| 2026-12-31 | Windows 10/11 (user machine), 1.1.0 MinGW verification exe | **FAIL — no window, no tray icon; process exits during startup** | Log ends at `Desktop layer at startup: Progman (desktop view child)`. Event 1000: `Exception code: 0x40000015`, fault offset `0x4b34a`, faulting module `NordicWidgets.exe` 1.1.0.0. Root cause: GCC 10 `-O2` emitted `call __cxa_pure_virtual` for `uia->GetRootElement(...)` after a successful `CoCreateInstance(CUIAutomation)`; `__verbose_terminate_handler` → `abort()`. See UIA_DESKTOP_ICONS.md §2.4 |
| 2026-12-31 | Linux, MinGW-w64 GCC 10 cross-compile 1.1.1 | Build OK, 0 warnings; unit tests 450664 / 0; disassembly: 0 `call __cxa_pure_virtual` sites, UIA vtable slots 5/23/25/5/6/43/3/4 called via `*offset(%rax)`, imports include OLEAUT32 | `DesktopIcons.cpp` rewritten to raw COM vtable-slot calls; `try/catch` guards; `oleaut32` linked; `-fno-devirtualize` on MinGW. **Awaiting Windows re-run** |
| 2026-12-31 | Windows 10/11 (user machine), 1.1.1 MinGW verification exe | **PASS (startup)** | App starts; `nordicwidgets.log` passes `Desktop layer at startup`; To-do widget visible and interactive (user screenshot). UIA scan summary line still to be transcribed from the log. New defect found: inline To-do editor popup only shows a sliver of the last character (EDIT child stuck at 8 px width) → fixed in 1.1.2 |
| 2026-12-31 | Linux, MinGW-w64 GCC 10 cross-compile 1.1.2 | Build OK, 0 warnings; unit tests 450664 / 0; disassembly unchanged: 0 `call __cxa_pure_virtual` | `LayoutEdit()` falls back to window rect; `InlineEditor::Open()` re-layouts after `ShowWindow` and re-applies selection. **Awaiting Windows check** |
| 2026-12-31 | Windows 10/11 (user machine), 1.1.2 MinGW verification exe | **Partial** — editor box is full width but text opens shifted/cut until a click | EDIT kept the horizontal scroll offset computed while it was still 8–10 px wide during `WM_CREATE`; fixed in 1.1.3 by applying text/selection only after final layout |
| 2026-12-31 | Linux, MinGW-w64 GCC 10 cross-compile 1.1.3 | Build OK, 0 warnings; unit tests 450664 / 0 | `ApplyInitialTextAndSelection()` moved to `Open()` after `LayoutEdit()`; focus retry + `EM_SCROLLCARET` + repaint. **Awaiting Windows check** |
| | Windows 10 / 11, 1.1.3 MinGW exe | _to be filled_ | Editing an existing task / adding a task must show full text, fully selected, no click needed before typing |
| 2026-12-31 | Linux, MinGW-w64 GCC 10 cross-compile 1.1.4 | Build OK, 0 warnings; unit tests 450664 / 0; 0 `call __cxa_pure_virtual` | `FinishDrag` uses `FindFreePixelPosition` / `IsPixelRectFree` with grid lines + obstacle edges; offsets persisted in `position.offsetX/offsetY` |
| | Windows 10 / 11, 1.1.4 MinGW exe | _to be filled_ | Drag 3×3 To-do next to a desktop icon (including free-positioned icons): it must sit flush with no gap and no overlap; a 3×3 empty gap between icons must accept it; in open space grid snap unchanged |
| 2026-12-31 | GitHub Actions, Windows Server 2022 / MSVC 19.44 / x64 Release 1.2.0 | Build OK; logic tests 450664 / 0; artifact uploaded | `windows-2022`, Visual Studio 2022, static CRT. Runtime interaction checks on a physical Windows desktop remain open |



---

## 6. Desktop command workflow (1.2.0)

The Windows CI job is pinned to the `windows-2022` runner to match the Visual Studio 17 2022 generator in `CMakePresets.json`.

Run these checks on Windows 10/11; source-side logic tests cannot validate tray menus,
Explorer visibility or ShellExecute behaviour.

- [ ] Tray menu shows Open Manager, Add Widget, Desktop, Tools and Quit.
- [ ] Desktop → Hide All Widgets hides every widget while leaving the tray/Manager usable.
- [ ] Add another widget while hidden; the new widget remains hidden.
- [ ] Desktop → Show All restores widgets at their saved positions.
- [ ] Hide all, restart Explorer, wait for desktop-layer recreation: widgets remain hidden;
      Show All restores them.
- [ ] Quit while hidden and relaunch: widgets start visible.
- [ ] Lock All prevents movement while To-do controls and Memo editing remain interactive.
- [ ] Unlock All restores movement.
- [ ] Repeating bulk lock/unlock is safe and does not write unchanged configuration.
- [ ] Reset Default Layout changes positions only; task and memo contents remain unchanged.
- [ ] Rescan Desktop Icons runs once; no idle polling is introduced.
- [ ] Open Data Folder opens `%LOCALAPPDATA%\\NordicWidgets`.
- [ ] Open Log File opens the current log; a missing log produces a non-fatal message.
- [ ] Repeatedly open/close nested tray menus; check for leaks or stuck menus.
- [ ] Windows workflow configures the `windows-x64` preset and builds Release.
- [ ] Workflow runs `NordicLogicTests.exe` and fails on non-zero exit status.
- [ ] Pull request workflow uploads `NordicWidgets.exe` as a downloadable workflow artifact.
- [ ] A version tag creates a GitHub Release with the executable attached.
- [ ] The executable is not committed into the source tree.
