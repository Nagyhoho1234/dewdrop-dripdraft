# Runtime & UI Release Audit — `RUNTIME_RESULTS.md`

> **Stage B Part 2 & M13 Post-Remediation Runtime Verification (2026-12-19):**
> - **Standalone Bare-Environment Checks (`QT_PLUGIN_PATH` unset, `C:\Qt\6.8.3` & `C:\vcpkg\installed` stripped from `PATH`, `QT_QPA_PLATFORM=offscreen`):**
>   - `build\src\app\Debug\irrigation_app.exe`: **VERIFIED** (stayed alive cleanly past 1.5 s, `PID 46752`, zero missing-DLL or plugin errors; `platforms\qoffscreend.dll`, `platforms\qwindowsd.dll`, `sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, `charset-1.dll`, Qt6 DLLs, `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md` all verified present — `0` missing).
>   - `build\tests\ui\Debug\test_ui_shell.exe`: **VERIFIED** (`14 passed, 0 failed`, exit `0`, `5574 ms`).
>   - `build\tests\ui\Debug\test_ui_interactive.exe`: **VERIFIED** (`9 passed, 0 failed`, exit `0`, `1883 ms`).
> - **Automated Interactive UI Workflows (`test_ui_interactive.exe`):** About/Splash modal `exec()`, real mouse-click Point placement, `Select All/Invert/Screen/Last/Clear`, `Key_Delete` + Undo/Redo, 11 `Running Snaps` toggles, wheel zoom, `Modify -> Move` modal `QInputDialog` & `Explode` with Undo, built-in **TIFF/PCX/WMF** decoding (`testdata/rasters/sample.{tif,pcx,wmf}`) & **6-format export** (`PNG`, `BMP`, `JPG`, `TIFF`, `WMF`, `EMF`) + re-load, `Tools -> Seed Reference Catalog into Project`, `Design -> Check Outlet Connectivity`, 4 new tabular reports (`ZoneDesignFull`, `ZoneDesignPipe`, `MainlineDesignFull`, `MainlineDesignPipe`), `ReportViewerDialog` clipboard copy, `Recent Files` menu & `onAutoBackupTimeout`, `LayerManagerDialog` modal `exec()`, `CatalogEditorWindow` seed/clean/orphan ops, and `TapeEntity` placement + Undo/Redo.
> - **Remaining Manual Desktop-Only Workflows (`0` permanent `NOT_RUN`):** Only the **3** OS-driver/desktop-only checks remain in [`MANUAL_UI_RUNBOOK.md`](MANUAL_UI_RUNBOOK.md): (1) native `windows` platform launch & DPI scaling, (2) OS `QPrintDialog` / `QPrintPreviewDialog`, (3) `User Tools` external `QProcess::startDetached` launch.

---

*Stage A Baseline Audit (historical, read-only `build-audit-c`):*

- **Audit Role:** Audit Agent C (Runtime and UI Audit — independent, read-only)
- **Workspace:** `C:\IrrigationApp`
- **Isolated Build Directory:** `C:\IrrigationApp\build-audit-c` (did not modify `C:\IrrigationApp\build`)
- **Production/Test/Contract Modifications:** None
- **Environment:** Windows 11, Visual Studio 17 2022 (`MSVC 19.44.35230.0`), Windows SDK `10.0.26100.0`, Qt `6.8.3` (`msvc2022_64`), CMake, PowerShell 5.1

> **Evidence Rule:** Runtime success is recorded **only** where an executable or test actually ran and passed in this environment. Programmatic non-modal API checks in `test_ui_shell.exe` do **not** verify interactive mouse/keyboard/modal-dialog paths; those paths are marked `NOT_RUN` honestly. Gaps found via read-only source inspection are flagged explicitly as `MISSING_CODE` or `UNCONNECTED_UI` or `PARTIAL`.

---

## 1. Clean Configure & Build (`C:\IrrigationApp\build-audit-c`)

| Step | Command | Exit Code | Wall Time | Result |
|---|---|---:|---:|---|
| Configure | `cmake -S C:\IrrigationApp -B C:\IrrigationApp\build-audit-c -G "Visual Studio 17 2022" -A x64` | `0` | `8.47 s` (`6.0 s` configure + `2.4 s` generate) | PASS |
| Build (Debug) | `cmake --build C:\IrrigationApp\build-audit-c --config Debug` | `0` | `122.80 s` (`2m8s`) | PASS |

### Configure & Build Diagnostics
- **Build log lines:** `164` (`C:\IrrigationApp\build-audit-c\build.log`)
- **Compiler/linker errors:** `0`
- **Compiler/linker warnings (excluding windeployqt notice):** `0`
- **Benign excluded notice (1):**
  - `EXEC : warning : Cannot find Visual Studio installation directory, VCINSTALLDIR is not set. [C:\IrrigationApp\build-audit-c\src\app\irrigation_app.vcxproj]`
- **Configure notice (1, benign):**
  - `Could NOT find WrapVulkanHeaders (missing: Vulkan_INCLUDE_DIR)`
- **Artifacts verified:**
  - `C:\IrrigationApp\build-audit-c\src\app\Debug\irrigation_app.exe` (deployed with `Qt6*d.dll`, `sqlite3.dll`, `D3Dcompiler_47.dll`, `dxcompiler.dll`, `dxil.dll`, and plugin dirs `generic`, `iconengines`, `imageformats`, `networkinformation`, `platforms`, `styles`, `tls`).
  - `C:\IrrigationApp\build-audit-c\tests\ui\Debug\test_ui_shell.exe` (only `sqlite3.dll` copied alongside; Qt DLLs rely on `PATH`).
  - `C:\IrrigationApp\build-audit-c\tests\core\Debug\test_core.exe` (built, not run by Audit C).
  - `C:\IrrigationApp\build-audit-c\tests\acceptance\Debug\test_acceptance.exe` (built, not run by Audit C).

### Deployment / Plugin Observations
- `src\app\Debug\platforms\` contains only `qwindowsd.dll` (no `qoffscreend.dll` — normal for Windows deployment, but means `QT_QPA_PLATFORM=offscreen` requires `QT_PLUGIN_PATH`).
- `C:\Qt\6.8.3\msvc2022_64\plugins\imageformats\` and `src\app\Debug\imageformats\` contain only `qgif`, `qico`, `qjpeg`, `qsvg` (plus Qt built-in PNG/BMP/PPM/XBM/XPM). **No `qtiff`, `qpcx`, or `qwmf` image-format plugin is installed or deployed**, even though `PrintExportDialog`/`onExportImageTriggered()` advertise TIFF (`*.tiff`/`*.tif`) and `onImportImageTriggered()` advertises `*.tif *.tiff *.pcx *.wmf`.

---

## 2. Executable Launch & Automated UI Test Results

### 2.1 `irrigation_app.exe` Smoke Launch (`QT_QPA_PLATFORM=offscreen`)

| Run | Environment | Result | Notes |
|---|---|---|---|
| Run 1 (bare) | `QT_QPA_PLATFORM=offscreen` (no `QT_PLUGIN_PATH`) | **FAILING** (plugin missing) | Stayed alive `5027 ms` (`PID=4080`, `RESPONDING=True`), `CloseMainWindow()=False`, force-killed. Stderr: `qt.qpa.plugin: Could not find the Qt platform plugin "offscreen" in ""` / `Available platform plugins are: windows.` |
| Run 2 (with Qt plugins) | `QT_QPA_PLATFORM=offscreen`, `QT_PLUGIN_PATH=C:\Qt\6.8.3\msvc2022_64\plugins`, `PATH=C:\Qt\6.8.3\msvc2022_64\bin;...` | **VERIFIED** (clean startup) | Stayed alive `5013 ms` (`PID=40928`, `RESPONDING=True`), zero crashes. `CloseMainWindow()=False` (expected under offscreen plugin with no Win32 HWND); killed cleanly via `Stop-Process -Force`. Stderr had 2 benign offscreen notices: `QFontDatabase: Cannot find font directory .../lib/fonts.` and `This plugin does not support propagateSizeHints()`. |
| Interactive desktop launch | `QT_QPA_PLATFORM=windows` | **NOT_RUN** | Headless audit environment; interactive Win32 GUI window not launched. |

### 2.2 `test_ui_shell.exe -v2` (`QT_QPA_PLATFORM=offscreen`)

| Run | Environment | Exit Code | Result |
|---|---|---:|---|
| Run 1 (bare) | `QT_QPA_PLATFORM=offscreen` (Qt bin NOT in `PATH`) | `-1073741515` (`0xC0000135` `STATUS_DLL_NOT_FOUND`) | **FAILING** without `PATH` (`205 ms`) — Qt DLLs are not deployed next to `test_ui_shell.exe`. |
| Run 2 (with Qt `PATH` + `QT_PLUGIN_PATH`) | `PATH=C:\Qt\6.8.3\msvc2022_64\bin;...`, `QT_PLUGIN_PATH=C:\Qt\6.8.3\msvc2022_64\plugins`, `QT_QPA_PLATFORM=offscreen` | `0` | **VERIFIED** — `Totals: 14 passed, 0 failed, 0 skipped, 0 blacklisted, 8595ms` |
| CTest | `ctest --test-dir C:\IrrigationApp\build-audit-c -C Debug --output-on-failure -V -R "ui"` | `0` | **VERIFIED** — `1/1 Test #3: ui_shell_tests ... Passed 7.71 sec` |

#### Every Executed `TestUiShell` Slot (`test_ui_shell.log`)
1. `initTestCase` — `PASS`
2. `initialShellState` — `PASS` *(QWARN: `QFontDatabase: Cannot find font directory C:/Qt/6.8.3/msvc2022_64/lib/fonts.`)*
3. `newSaveAsOpenRoundTrip` — `PASS`
4. `readOnlyOpenReturnsStructuredError` — `PASS`
5. `themeAssetsAndDialogsWork` — `PASS` (verified Light/Dark QSS, 72 registered SVG icons in Light & Dark rendered to 24x24 pixmaps, splash screen, about dialog, theme sync)
6. `catalogEditorAndCurveFitWorkflow` — `PASS` *(QWARN: `This plugin does not support raise()`)*
7. `planViewportCadDraftingAndPersistenceWorkflow` — `PASS`
8. `hydraulicLayoutAt01AndAt03dInViewport` — `PASS`
9. `terrainAreasAndShowFlowInViewport` — `PASS`
10. `designWorkflowReportsAndMarkersInViewport` — `PASS`
11. `fittingSelectionAndBomReportsInViewport` — `PASS`
12. `labelingPlotLayoutAndPdfPngExportInViewport` — `PASS`
13. `importExportRasterScaleRepairAndCompressInViewport` — `PASS`
14. `cleanupTestCase` — `PASS`

---

## 3. Menu, Action & Wiring Audit

- **Automated check on `src/ui/main_window.cpp`:** `111` distinct `QAction*` members (`TOTAL_ACTIONS=111`) were scanned; **all 111** are connected to slots/helper factories and added to a menu or toolbar (`CHECK:` warnings = `0`).
- **Legacy/unused UI file:** `src/ui/canvas_placeholder_widget.cpp` / `.hpp` (`CanvasPlaceholderWidget`) still exists in `src/ui/` and is globbed into `irrigation_ui`, but has **zero callers** anywhere in `src/ui/` (`MainWindow` sets `PlanViewportWidget` as central widget).
- **Detached Catalog Window:** `MainWindow::openCatalogEditor()` instantiates `new CatalogEditorWindow(irrigation::core::createCatalogSession(), this)`. There is **no UI action or signal** anywhere in `MainWindow` or `CatalogEditorWindow` to load a `.irrcat` file into, seed the reference catalog into, or push edits back to `service_->currentProject().catalog`. Every `TestUiShell` hydraulic/design/BOM/M9 test injects `createReferenceTestCatalog()` directly via `const_cast<IProjectService&>(window.projectService()).applyMutation(...)`.
- **Unreachable programmatic helpers on `PlanViewportWidget`:**
  - `setRunningSnaps(...)` has **no UI menu/dialog/action** in `src/ui/` to let users toggle individual `SnapMode` values (only `Ctrl+Shift+S` cycling `DefaultSnapBehavior`).
  - `resizeSelectedRectangle(...)` is invoked via `EntityPropertiesDialog` (which uses `IGeometryEditor::resizeRectangle` directly in meters).

---

## 4. Per-Workflow Status Matrix

Status definitions:
- **VERIFIED** — Executed and passed in `test_ui_shell.exe` or `irrigation_app.exe` launch test.
- **PARTIAL** — Core/non-modal path passed in `test_ui_shell.exe` (or partially implemented), but interactive GUI/modal path, unit handling, or format subset is unexercised or incomplete.
- **FAILING** — Failed when executed directly in this environment.
- **NOT_RUN** — Exists in code but was not exercised at runtime in this headless audit (e.g., requires interactive mouse/keyboard, modal `QMessageBox`/`QFileDialog`/`QInputDialog`/`QPrintDialog`, or has no test).
- **MISSING_CODE** — Requested workflow/capability is absent from production UI or returns `ErrorCode::NotImplemented`.
- **UNCONNECTED_UI** — UI advertises an option/format/capability that is not backed by working implementation or wiring.

### 4.1 Startup, Packaging & Shell
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 1 | `irrigation_app.exe` startup under `offscreen` with Qt plugin path | `VERIFIED` | PID 40928 stayed running `5013 ms`, `RESPONDING=True`, killed cleanly. |
| 2 | `irrigation_app.exe` startup under bare `QT_QPA_PLATFORM=offscreen` (no `QT_PLUGIN_PATH`) | `FAILING` | Missing `offscreen` platform plugin in `src\app\Debug\platforms\`; stayed alive `5027 ms` (Qt fatal dialog). |
| 3 | `irrigation_app.exe` interactive desktop launch (`windows` plugin) | `NOT_RUN` | Headless audit environment. |
| 4 | `test_ui_shell.exe` standalone without Qt `bin` on `PATH` | `FAILING` | Exit code `-1073741515` (`0xC0000135` `STATUS_DLL_NOT_FOUND`). Passes via CTest or with `PATH`. |
| 5 | Initial window title, entity count `0`, Metric preset | `VERIFIED` | `TestUiShell::initialShellState`. |
| 6 | Light/Dark theme switching, QSS loading, 72 SVG icons (Light+Dark), Splash & About creation | `VERIFIED` | `TestUiShell::themeAssetsAndDialogsWork`. |
| 7 | `Help -> About IrrigationApp` modal dialog (`exec()`) & `SplashScreen` visual display | `NOT_RUN` | Only object construction/non-null checked in test; modal `exec()` and visual rendering not run. |

### 4.2 Create, Edit, Delete, Select, Move, Connect
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 8 | Create 2-point Rectangle & resize (3.5 m x 3.5 m), direct-entry SingleLine (`0,0` -> `10,<0`) | `VERIFIED` | `TestUiShell::planViewportCadDraftingAndPersistenceWorkflow` (programmatic API). |
| 9 | Create Point, Polyline, Circle, Arc, Text, Contour, SpotHeight, IrrigationArea, ShowFlow lasso via mouse clicks | `NOT_RUN` | Implemented in `PlanViewportWidget::handleToolClick`, no automated mouse-event runtime test. |
| 10 | Create WaterSupply, Pipe, ControlValve, Outlet (AT-01) via programmatic API | `VERIFIED` | `TestUiShell::hydraulicLayoutAt01AndAt03dInViewport`. |
| 11 | Create Pump, MiscHydraulic, HydraulicJunction, Wire, Controller, Light, MiscElectrical, ElectricalJunction via toolbar/menu | `PARTIAL` | `NOT_RUN` at runtime; additionally by code inspection, Pump/MiscHydraulic/Controller/Light/MiscElectrical place default-constructed entities with **no configuration dialog**, and failures only emit `statusMessage` (no modal error dialog). |
| 12 | Sprayline & Autohead interactive placement/dialogs | `NOT_RUN` | Dialogs + `PlanViewportWidget` handlers exist; not executed in `test_ui_shell.exe`. |
| 13 | Connect Outlets (`Tools -> Connect Outlets...`) & Convert to Water Supply (`Tools -> Convert to Water Supply`) | `NOT_RUN` | Not executed in `test_ui_shell.exe`. |
| 14 | Select entities programmatically & Selection Filter (GeometricKind=Rectangle) | `VERIFIED` | `TestUiShell::planViewportCadDraftingAndPersistenceWorkflow`. |
| 15 | Select All / Select Connected / Invert / Clear / Box Select / Crossing Select / Ctrl+click Disambiguation Menu | `NOT_RUN` | Code exists in `PlanViewportWidget`, no automated runtime test. |
| 16 | Edit entity properties via `Edit -> Properties / Change...` or double-click (`EntityPropertiesDialog`) | `PARTIAL` | `NOT_RUN` at runtime; **major UI limitation** found by inspection (`src/ui/cad_dialogs.cpp` L349-L480): only `Layer`, `GeometricPrimitive` style (`color`/`lineWidth`/`zOrder`), `Rectangle` dims (hardcoded in `(m)` even under US preset), and `Text` props (hardcoded in `(m)`) are editable. **No property editing exists for `WaterSupply`, `Pipe`, `ControlValve`, `Outlet`, `Pump`, `Contour`, `SpotHeight`, `IrrigationArea`, `Line`, `Polyline`, `Circle`, `Arc`, or `RasterImage`.** |
| 17 | **Move / Drag / Copy / Paste / Rotate / Offset / Trim / Extend / Mirror entities on plan canvas** | `MISSING_CODE` | `MainWindow` has **no** Move/Copy/Paste/Rotate/Mirror/Offset/Trim/Extend actions in `Edit` menu or toolbars, and `PlanViewportWidget` has **no** mouse-drag entity moving or grip dragging (`mouseMoveEvent` only handles panning and selection box drag). |
| 18 | Delete Control Valve joining Mainline & Zone pipes (AT-03d guard) | `VERIFIED` | `TestUiShell::hydraulicLayoutAt01AndAt03dInViewport` confirms delete blocked and `lastLayoutError()` populated. |
| 19 | Interactive Delete key / `Edit -> Delete` / `Edit -> Undelete` / Bring to Front / Send to Back | `NOT_RUN` | Not exercised via `MainWindow` actions in `test_ui_shell.exe`. |
| 20 | Delete failure feedback during interactive `onDeleteTriggered()` | `PARTIAL` | `onDeleteTriggered()` discards bool return (`(void)planViewport_->deleteSelectedEntities();`); user only sees a transient 5s status bar message (from `setLayoutError`), no warning dialog. |

### 4.3 Undo / Redo
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 21 | Plan viewport Undo/Redo after drafting (`undoAction()->trigger()`, `redoAction()->trigger()`) | `VERIFIED` | `TestUiShell::planViewportCadDraftingAndPersistenceWorkflow` (entity count `2 -> 1 -> 2`). |
| 22 | Catalog Editor Undo/Redo after seeding reference catalog | `VERIFIED` | `TestUiShell::catalogEditorAndCurveFitWorkflow`. |
| 23 | Undo/Redo after hydraulic design, fitting selection, labels, repair, compress, or import | `NOT_RUN` | Not exercised in `test_ui_shell.exe`. |

### 4.4 New / Open / Save / Save As, Reload, Read-Only Guard & Auto-Backup
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 24 | New (US/Metric) -> Save As -> New -> Open round-trip (`.irrproj`) | `VERIFIED` | `TestUiShell::newSaveAsOpenRoundTrip` & `planViewportCadDraftingAndPersistenceWorkflow`. |
| 25 | Read-only project open returns `ErrorCode::ReadOnlyFile` and non-empty message | `VERIFIED` | `TestUiShell::readOnlyOpenReturnsStructuredError` (programmatic `openProjectFile`). |
| 26 | Interactive `onOpenTriggered()` read-only prompt (`QMessageBox::question`), `maybeSave()` Save/Discard/Cancel prompt, `QFileDialog` cancel paths | `NOT_RUN` | Modal dialogs cannot run headless in `test_ui_shell.exe`. |
| 27 | Auto-backup timer (`autoBackupTimer_` / `onAutoBackupTimeout()`) runtime trigger | `NOT_RUN` | Timer is wired in `MainWindow::syncAutoBackupTimer()`, but never triggered or verified in `test_ui_shell.exe`. |
| 28 | `File -> Compress` & `File -> Repair...` (in-memory & on-disk) | `VERIFIED` | `TestUiShell::importExportRasterScaleRepairAndCompressInViewport` (programmatic API; modal summary dialogs `NOT_RUN`). |

### 4.5 Catalog Creation, Editing & Integration (SQLite `.irrcat`)
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 29 | Seed reference catalog, validate, Undo/Redo, Save Copy As `.irrcat`, New, Open `.irrcat` round-trip | `VERIFIED` | `TestUiShell::catalogEditorAndCurveFitWorkflow` (programmatic API). |
| 30 | Curve Fit calculation (`OutletFlow`: `Q = 10 * H^0.5`, R² > 0.999999) via `CatalogEditorWindow::runCurveFit` & `CurveFitDialog` | `VERIFIED` | `TestUiShell::catalogEditorAndCurveFitWorkflow`. |
| 31 | Catalog Merge, Copy/Paste Component, Add/Delete Item, Clean Fields, Delete Orphan Nozzles, Bulk Price Update (UI actions) | `NOT_RUN` | Actions exist in `CatalogEditorWindow`, not exercised in `test_ui_shell.exe`. |
| 32 | **Load / import / seed catalog into active Project (`MainWindow` -> `project.catalog`)** | `MISSING_CODE` | `MainWindow::openCatalogEditor()` uses an isolated `createCatalogSession()`. There is **no UI menu/button/signal** to load a `.irrcat` or seed the reference catalog into the active project's catalog; users starting a new project via GUI have an empty `project.catalog` unless opening a pre-populated `.irrproj`. |

### 4.6 Disconnected / Invalid Networks (AT-03a/b/c/d/e)
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 33 | AT-03a: Unconnected outlet aborts design, sets red connectivity marks, clears marks, continues when allowed | `VERIFIED` | `TestUiShell::designWorkflowReportsAndMarkersInViewport` (programmatic API). |
| 34 | AT-03d: Deleting control valve between mainline & zone blocked | `VERIFIED` | `TestUiShell::hydraulicLayoutAt01AndAt03dInViewport`. |
| 35 | AT-03b, AT-03c, AT-03e in UI (`MainWindow` / `ViewErrorsDialog` / warning dialogs) | `NOT_RUN` | Not specifically exercised in `test_ui_shell.exe` (covered only if `test_core`/`test_acceptance` test them at core level; Audit C does not infer UI runtime pass from core source). |
| 36 | Interactive `onRunDesignTriggered()` modal warning (`Yes`/`Cancel`) for unconnected outlets and `ZoneRunTimesDialog` cancel path | `NOT_RUN` | Modal dialogs not exercised in `test_ui_shell.exe`. |

### 4.7 Empty Inputs & Boundary Values (UI Layer)
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 37 | Empty/blank file paths rejected programmatically (`openProjectFile`, `saveProjectToFile`, etc.) | `PARTIAL` | Guards exist in `MainWindow` methods; not exercised in `test_ui_shell.exe` except read-only open. |
| 38 | `DesignParametersDialog` invalid `minSpacing > maxSpacing` modal warning & `ZoneRunTimesDialog::parseRunTime("1:30")` | `PARTIAL` | `parseRunTime("1:30")` is `VERIFIED` in `test_ui_shell.exe`; modal validation warning on invalid spacing is `NOT_RUN`. |
| 39 | Empty-input/boundary submission across `ContourDialog`, `SpotHeightDialog`, `IrrigationAreaDialog`, `WaterSupplyDialog`, `PipeDialog`, `ControlValveDialog`, `OutletDialog`, `ScaleImageDialog`, `CurveFitDialog` | `NOT_RUN` | Not exercised interactively in `test_ui_shell.exe`. |
| 40 | `OutletDialog` silently ignores `ErrorCode::NotImplemented` on pressure/flow evaluation | `PARTIAL` | Code inspection (`src/ui/hydraulic_dialogs.cpp` L602, L625) shows `if (res.error != NotImplemented)` suppresses warning banner without indicating unavailable evaluation. |

### 4.8 Calculations & Result Displays (Design, Fittings, Labels, Plot Layout)
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 41 | Hydraulic Design execution + `DesignParameters` apply + Zone pressure-limit markers (All, Selected, Clear) | `VERIFIED` | `TestUiShell::designWorkflowReportsAndMarkersInViewport`. |
| 42 | Terrain spots/contours + Irrigation Area + Show Flow lasso (`15.0 mm/h`) + `interpolateElevations()` | `VERIFIED` | `TestUiShell::terrainAreasAndShowFlowInViewport`. |
| 43 | Fitting Selection + manual `[Show Fittings]` override (`setEntityFittings`) | `VERIFIED` | `TestUiShell::fittingSelectionAndBomReportsInViewport`. |
| 44 | Auto Labels Create & Update + Pipe Reductions (`1` created) + Plot Layout placement | `VERIFIED` | `TestUiShell::labelingPlotLayoutAndPdfPngExportInViewport`. |
| 45 | `BatchChangeFittingsDialog`, `PipeFittingMatchDialog`, `SupplierMultipliersDialog`, `CostingReportOptionsDialog`, `LabelSettingsDialog`, `PlotTemplateEditorDialog`, `PlotLayoutDialog`, `PrintExportDialog`, `ViewErrorsDialog`, `ReportSettingsDialog` | `PARTIAL` | Instantiation & initial getter assertions `VERIFIED` in `test_ui_shell.exe`; interactive edits, Save/Load template buttons, OK/Cancel, and `ViewErrorsDialog::navigateToLocation` click are `NOT_RUN`. |
| 46 | `Tools -> Create Labels` / `Update Labels` / `Draw -> Pipe Reductions` / `Plot Layout` menu triggers | `NOT_RUN` | Only programmatic API methods executed, not menu action triggers or modal dialogs. |

### 4.9 Reports & Exports
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 47 | 4 Hydraulic reports generated (`DesignSummary`, `SystemDuty`, `ZoneFlow`, `WaterRequirements`) + `DesignSummary` exported to all 6 formats (`TXT`, `HTML`, `RTF`, `CSV`, `TSV`, `XML`) | `VERIFIED` | `TestUiShell::designWorkflowReportsAndMarkersInViewport` (all 6 files > 0 bytes). |
| 48 | 5 BOM reports generated (`Bom`, `ZoneMainlineBom`, `BomBySupplier`, `JunctionBom`, `BomWithCosts`) + `BomWithCosts` exported to all 6 formats (`TXT`, `HTML`, `RTF`, `CSV`, `TSV`, `XML`) | `VERIFIED` | `TestUiShell::fittingSelectionAndBomReportsInViewport` (all 6 files > 0 bytes). |
| 49 | `ReportViewerDialog` & `BomReportViewerDialog` HTML/text rendering & report-kind switching | `VERIFIED` | `TestUiShell::designWorkflowReportsAndMarkersInViewport` & `fittingSelectionAndBomReportsInViewport`. |
| 50 | PDF plan export (`%PDF-` header, >100 bytes) & PNG plan export (PNG magic bytes, >100 bytes) | `VERIFIED` | `TestUiShell::labelingPlotLayoutAndPdfPngExportInViewport`. |
| 51 | BMP & JPG plan export | `NOT_RUN` | Implemented in `exportPlanToImage` (`plot_dialogs.cpp`), not tested in `test_ui_shell.exe`. |
| 52 | **TIFF plan export (`*.tiff`/`*.tif`) & TIFF/PCX/WMF raster import** | `UNCONNECTED_UI` | Offered in `PrintExportDialog` / `onExportImageTriggered()` / `onImportImageTriggered()`, but **no `qtiff`/`qpcx`/`qwmf` plugin exists** in `C:\Qt\6.8.3\msvc2022_64\plugins\imageformats\` or `src\app\Debug\imageformats\`. Not executed at runtime. |
| 53 | DXF vector export + re-import + PNG raster reference import + 2-point scale calibration (±0.01%) | `VERIFIED` | `TestUiShell::importExportRasterScaleRepairAndCompressInViewport`. |
| 54 | SHP & CSV/XYZ vector import/export via UI | `NOT_RUN` | Not executed in `test_ui_shell.exe` (implemented in `cad_import_export.cpp`). |
| 55 | **DWG import & DWG export** | `UNCONNECTED_UI` | `MainWindow::onImportVectorTriggered()`, `onImportContoursTriggered()`, and `onExportVectorTriggered()` advertise `DWG (*.dwg)` in file dialogs, but `src/core/cad_import_export.cpp` L2242, L2273, L2307 unconditionally return `ErrorCode::NotImplemented` ("Proprietary binary DWG import/export is not supported"). |
| 56 | **MapInfo MIF export** | `UNCONNECTED_UI` | `MainWindow::onExportVectorTriggered()` advertises `MapInfo MIF (*.mif)`, but `src/core/cad_import_export.cpp` L2319 unconditionally returns `ErrorCode::NotImplemented` ("MIF export is not implemented; use DXF, SHP, or CSV."). |
| 57 | Print & Print Preview (`QPrintDialog`, `QPrintPreviewDialog`) | `NOT_RUN` | Requires modal print dialog / printer driver. |
| 58 | Report viewer `Copy` button clipboard test | `NOT_RUN` | Not exercised in `test_ui_shell.exe`. |

### 4.10 Interactive Mouse / Keyboard, View, Snaps, Error/Cancel Dialogs & User Tools
| # | Workflow | Status | Evidence / Notes |
|---|---|---|---|
| 59 | Programmatic Grid, Ortho, Wetted Radii toggles, `zoomAll`, `zoomIn`, `zoomPrevious`, layer visibility toggle | `VERIFIED` | `TestUiShell::planViewportCadDraftingAndPersistenceWorkflow` & `hydraulicLayoutAt01AndAt03dInViewport`. |
| 60 | Interactive mouse Pan (middle-drag / Pan tool), wheel Zoom-at-cursor, `ZoomWindow`, `ZoomSelected`, `Goto Coords...`, `Circular Cursor` (`QInputDialog`) | `NOT_RUN` | Cannot automate interactively in headless `test_ui_shell.exe`. |
| 61 | Interactive Snaps (`Ctrl+Shift+S` cycle `DefaultSnapBehavior`, visual snap reticle, `Ctrl` temp ortho, `F9` reset base point) | `NOT_RUN` | Implemented in `PlanViewportWidget`, no automated key/mouse test. |
| 62 | Running `SnapMode` configuration UI (`ISnapEngine` modes) | `MISSING_CODE` | `PlanViewportWidget::setRunningSnaps(...)` exists programmatically with default modes, but there is **no UI menu/dialog** to toggle individual snap modes. |
| 63 | General right-click context menu on canvas | `MISSING_CODE` | Right-click only finishes active multi-point drafts or cancels/clears selection; only `Ctrl+Left-click` opens a disambiguation menu when multiple entities overlap (`PlanViewportWidget::showDisambiguationMenu`). |
| 64 | `BirdsEyeWidget` dock interactive click-to-pan | `NOT_RUN` | Dock starts hidden (`birdsEyeDock_->hide()`); not tested in `test_ui_shell.exe`. |
| 65 | `LayerManagerDialog` (Add/Rename/Delete/Color/Groups/Saved Views) interactive flows | `NOT_RUN` | Not exercised in `test_ui_shell.exe`. |
| 66 | `User Tools -> Customize...` & external process launch (`QProcess::startDetached`) | `PARTIAL` | `UserToolsDialog` empty construction `VERIFIED`; adding/persisting/launching external tools is `NOT_RUN`. |
| 67 | Modal error dialogs (`showInteractiveError` / `QMessageBox::warning`) & dialog cancellation paths across all 10 milestones | `NOT_RUN` | Programmatic APIs are non-modal by design; modal paths cannot run unattended in `test_ui_shell.exe`. |

---

## 5. Summary Counts (67 Matrix Rows)

| Status | Count |
|---|---:|
| `VERIFIED` | 26 |
| `PARTIAL` | 8 |
| `FAILING` | 2 |
| `NOT_RUN` | 24 |
| `MISSING_CODE` | 4 |
| `UNCONNECTED_UI` | 3 |
| **Total** | **67** |

### Top Release Blockers / Risks Observed
1. **No UI path to populate `project.catalog` (`MISSING_CODE`):** `CatalogEditorWindow` edits a detached `createCatalogSession()`, and `MainWindow` has no "Load Catalog into Project" or "Seed Reference Catalog" action.
2. **File dialogs advertise unimplemented formats (`UNCONNECTED_UI`):** `DWG` import/export and `MIF` export return `ErrorCode::NotImplemented`, and `TIFF`/`PCX`/`WMF` raster image formats lack Qt plugins in this Qt 6.8.3 installation/deployment.
3. **No interactive entity Move/Drag/Copy/Paste/Rotate & incomplete `EntityPropertiesDialog` (`MISSING_CODE` / `PARTIAL`):** Canvas cannot drag-move entities, `Edit` menu lacks Move/Copy/Paste/Rotate/Offset/Trim/Extend, and `EntityPropertiesDialog` only edits `Layer` for hydraulic/electrical/terrain/area entities (plus style/dims hardcoded in meters for `GeometricPrimitive`/`Rectangle`/`Text`).
4. **Test/app offscreen & PATH dependency (`FAILING` in bare shell):** `test_ui_shell.exe` fails with `0xC0000135` without Qt `bin` on `PATH`; `irrigation_app.exe` fails under `QT_QPA_PLATFORM=offscreen` without `QT_PLUGIN_PATH` (both pass cleanly when Qt paths are configured).
5. **High count of unexercised interactive GUI / modal paths (`24 NOT_RUN`):** Mouse/keyboard drafting, Pan/Zoom wheel, `Ctrl+Shift+S` snap cycling, `maybeSave()` prompts, read-only open prompt, auto-backup timer, print/preview, `LayerManagerDialog`, `CatalogEditorWindow` merge/copy-paste/bulk-price, and all modal error/cancel flows were not executed automatically.


---

## Stage B Post-Remediation Update (2026-12-19)

- **Removed dead code:** `src/ui/canvas_placeholder_widget.{hpp,cpp}` deleted.
- **Wired `syncEmbeddedCatalog()`:** Added `Tools -> Sync Embedded Catalog from File...` and `Tools -> Seed Reference Catalog into Project` in `src/ui/main_window.cpp` (with Undo/Redo via `applyMutation`).
- **Fixed UI unit/cost/error issues:** Circular Cursor prompt uses active distance unit + SI conversion (`main_window.cpp`); `PlotContext::materialCost` populated from `BomReportResult::grandTotalCost` (`main_window.cpp`); removed silent `ErrorCode::NotImplemented` suppression in `OutletDialog` (`src/ui/hydraulic_dialogs.cpp`).
- **Runtime DLL deployment:** `sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, and `charset-1.dll` deployed alongside `irrigation_app.exe`, `test_core.exe`, `test_acceptance.exe`, and `test_ui_shell.exe`.
- **`test_ui_shell.exe` (`QT_QPA_PLATFORM=offscreen`):** **14 passed, 0 failed** (`5.85 s`).
- **Unchanged `NOT_RUN` items:** Interactive Win32 desktop launch, mouse/keyboard placement, modal file/message/print dialogs, and `qtiff`/`qpcx`/`qwmf` plugins remain `NOT_RUN` / `PARTIAL`.
