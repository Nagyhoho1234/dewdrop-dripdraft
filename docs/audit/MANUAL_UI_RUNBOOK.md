# Manual Desktop UI Verification Runbook

Every workflow automatable under Qt `offscreen` is now verified automatically across **4 UI test suites (`54/54` tests)** — `tests/ui/test_ui_shell.cpp` (`14/14`), `tests/ui/test_ui_interactive.cpp` (`20/20`), `tests/ui/test_ui_catalog.cpp` (`9/9`), and `tests/ui/test_ui_new_gui.cpp` (`11/11`) — in both Debug and Release builds.

Only the native Windows desktop / OS-driver-dependent workflows below remain manual (`FH-P1-20`, `NOT_RUN`):

## Isolated Release Package Under Test
- **Executable:** `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe`
- **Binary ZIP:** `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64.zip` (`32,280,419` B, SHA-256 `7ECE075581F236B1FAB20D34503EF029B6BEAD7E5273D899EC6AF2AE97C19A0C`)
- **Source ZIP:** `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-Source.zip` (`1,801,672` B, SHA-256 `318783D1582B238929AA3C98F89448E4F4723F90DE617DB27FA8CEEAAEC345F6`)
- **Automated Pre-Checks Passed:** `libredwg.dll`, `sqlite3.dll`, `iconv-2.dll`, `charset-1.dll`, `vcruntime140.dll`, `msvcp140.dll`, `vcruntime140_1.dll`, `Qt6Core/Gui/Widgets/Svg/SvgWidgets/PrintSupport/Network.dll`, `platforms\qwindows.dll`, `platforms\qoffscreen.dll`, `imageformats\qgif/qico/qjpeg/qsvg.dll` (built-in TIFF/PCX codecs in `raster_codec.cpp`; `qtiff.dll` not in Qt 6.8.3 SDK), `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, `SOURCE_DISTRIBUTION.md`, `vcpkg.json`; embedded **Dewdrop DripDraft** PE icon extracted (`32×32`); `0` Debug CRT/Qt leaks via `dumpbin /DEPENDENTS`; `0` Debug DLLs in package; bare-env launch (`PATH=C:\Windows\System32;C:\Windows`) alive `>= 3 s`.

---

## 1. Native Win32 Launch, 14-Menu Bar, 11 Docked Toolbars & DPI Scaling (`QT_QPA_PLATFORM=windows`)
- **Steps:**
  1. Launch `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe` directly from Windows File Explorer (no custom `PATH` or `QT_PLUGIN_PATH`).
  2. Verify the splash screen (`Version 1.0.0  ·  Agricultural Irrigation CAD & Hydraulic Design`) transitions smoothly without artificial delay into the **Dewdrop DripDraft** Main Design Workspace.
  3. Confirm exact **14 top-level menus**: `File`, `Edit`, `View`, `Draw`, `Hydraulic`, `Electrical`, `Settings`, `Modify`, `Tools`, `Design`, `Reports`, `Plot Template`, `User Tools`, `Help`.
  4. Confirm default docked toolbars:
     - Top row (4 visible): `File`, `Electric`, `Hydraulic`, `Tool`.
     - Left outer column: `Zoom` (11 buttons) stacked above `Select` (12 buttons).
     - Left inner column: `Modify` (21 buttons).
     - Right inner column: `Drawing` (31 buttons) between the canvas scrollbar and the right outer `Layer Bar`.
  5. Right-click any toolbar to open `Customize` (`View -> Toolbars...`): toggle `Large Buttons` (`16×16` ↔ `24×24`), `Cool Look`, `Show ToolTips`, and show/hide optional top toolbars (`Design`, `Dimension`, `Snap`). Drag a toolbar to float and re-dock it.
  6. Switch `View -> Theme -> Dark` and `Light` at 100% and 125%/150% Windows DPI scaling; confirm crisp rendering across all 141 SVG icon pairs and real Windows fonts.
  7. Verify canvas scrollbars, mouse-wheel zoom/scroll, middle-mouse pan, right-click context menus (Selection, Hydraulic, Drawing), `<Ctrl>+click` overlapping-object popup, OS drag/drop of `.irrproj`/`.dxf`, and graceful `WM_CLOSE` (`Save / Discard / Cancel` when dirty).
- **Result:** `[PENDING]`

## 2. 3-Tab Layer Bar (`Ctrl+L`), Floating Bird's Eye View & 6-Compartment Status Bar
- **Steps:**
  1. Press `Ctrl+L` to toggle the right outer `Layer Bar` (`Layers`, `Groups`, `Views` bottom tabs). Confirm built-in layers display in blue, custom layers in black, data-presence icons turn green after placing an entity, Eye/Print column headers toggle all rows, and `Layer Properties` color/line-type/line-width previews render cleanly.
  2. Test `View -> Birds Eye View`: confirm it opens as a floating thumbnail with a red viewport box; drag inside the red box to pan, drag outside to zoom-window, right-click for the 9-item `Zooms` menu.
  3. Inspect the 6-compartment Status Bar: verify left-click cycling and right-click popups on **`Info Panel` (`Ctrl+Shift+I`, 8 modes incl. `Z Coord`)**, **`Snap Panel` (`Ctrl+Shift+S`, `Connect`/`Place`/`Grid`)**, and **`Selection Filter Panel` (`Ctrl+Shift+F`, grey → bright red when active with 6-predicate tooltip)**.
- **Result:** `[PENDING]`

## 3. Unified 14-Tab `Settings` Sheet, Entity Dialogs & `Help Topics` (`F1`)
- **Steps:**
  1. Open `Settings -> Units...` (or any Settings entry) and cycle through all 14 tabs (`Units` through `Labels`); confirm `[Save As Defaults]` is disabled on system-scoped tabs (`Irrigation Items`, `Snap`, `Drawing`) and enabled on project-scoped tabs. Open `[Running Snaps]` from the `Snap` tab.
  2. Place `Pump`, `Misc. Hydraulic` (PRV), and `Electrical` entities; open `Modify -> Change` and confirm `[Attributes]`, `[Show Fittings]`, and catalog status color coding.
  3. Test `Modify -> Change Type...` (`Match / Change` 3-column dialog), `Reports -> Object Info...` (`EntityObjectInfoDialog` toggles), and `Help -> Help Topics` (`F1`, 3 tabs + Search). Confirm modal **Cancel** leaves the plan unchanged.
- **Result:** `[PENDING]`

## 4. Component Catalog Editor (`8` Menus, `4`-Group Toolbar & Docked `Curve Fit` Panel)
- **Steps:**
  1. Launch `Tools -> Component Catalog Editor...`, click **Seed Reference Catalog**.
  2. Verify exact **8 top-level menus** (`File`, `Edit`, `View`, `Component`, `Query`, `Window`, `Tools`, `Help`), 4-group top toolbar (incl. Quick Search combo), horizontal component group tab bar synced to the table, Record Navigator bar (`[|<] [<] Record [ N ] [>] [>|]`), and lower `Assembly Items` / `Query` sub-pane.
  3. Press `Ctrl+T` to toggle the right-side docked **`Curve Fit`** panel; pick `Outlet flow from pressure`, enter empirical points, click **`Fit Curve`**, verify the live 2D red curve plot & `R² %`, and click **`=>`** to transfer coefficients onto the selected nozzle/outlet.
- **Result:** `[PENDING]`

## 5. Native OS Print, Print Preview, Report Viewer Menu Bar & File Dialogs
- **Steps:**
  1. Create/open a connected `AT-01` plan, seed catalog, and run `Design -> Design`.
  2. Invoke `File -> Save As...` (native Windows `QFileDialog`), verify cancel safety & overwrite prompt, reopen the `.irrproj` and verify `Project Details` & UI workflow settings persist.
  3. Invoke `File -> Print...`, select `Microsoft Print to PDF`, print, and verify scale, title block keywords (`#SDATE#`, `#REPCO#`, `#LHRS#`, `#MILE#`), and line weights.
  4. Open `Reports -> Design / Costing Reports -> Design Summary...`, verify the `File` (`Save...`, `Print...`, `Preview`, `Exit`) and `Edit` (`Jump...`, `Copy`, `Set Font...`) menu bar plus footer `Page X / Y` counter and `"Outlet Locations (X,Y)"` table.
- **Result:** `[PENDING]`

## 6. External Process Launch via `User Tools -> Customize...` (`QProcess::startDetached`)
- **Steps:**
  1. Open `User Tools -> Customize...`, add an entry pointing to `notepad.exe` titled `Notepad`, click **OK**.
  2. Click `User Tools -> Notepad` and confirm Windows Notepad launches cleanly.
  3. Restart `irrigation_app.exe` and confirm persistence via `QSettings("IrrigationApp", "IrrigationApp")`.
- **Result:** `[PENDING]`

## 7. Clean Windows VM Verification (`FH-P2-10` — Separate External Gate)
- **Steps:**
  1. Copy `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64.zip` to a clean Windows 10/11 VM with **no** Qt SDK, vcpkg, or Visual Studio installed.
  2. Extract and double-click `irrigation_app.exe`.
  3. Confirm launch with zero missing-DLL errors (`vcruntime140.dll`, `msvcp140.dll`, `vcruntime140_1.dll`, `qwindows.dll`, `libredwg.dll`, `sqlite3.dll`).
- **Result:** `[PENDING]`
