# Static Implementation Coverage Audit Findings

**Auditor:** Audit Agent B (Static Implementation Coverage, READ-ONLY)  
**Scope:** `C:\IrrigationApp` (`include/**`, `src/**`, `docs/SPEC.md`, `docs/DECISIONS.md`, `docs/ARCHITECTURE.md`, test file presence under `tests/**`)  
**Companion Artifact:** [`IMPLEMENTATION_MATRIX.csv`](IMPLEMENTATION_MATRIX.csv)

> **Important Note on Verification Status:**  
> Audit Agent B performed **static source-code inspection only** and did **not** build or execute tests. Therefore, fully implemented requirements with matching test files are marked `NOT_RUN` (never `VERIFIED`) in the matrix. All static code gaps, unwired UI, and spec omissions are marked honestly as `PARTIAL`, `UNCONNECTED_UI`, or `MISSING_CODE`.

---

## 1. Status Summary (79 Unique `REQ-*` IDs in `SPEC.md`)

| Status | Count | Meaning |
|---|---:|---|
| `NOT_RUN` | **46** | Static code & matching test files present; runtime verification deferred to test execution agent |
| `PARTIAL` | **21** | Core or partial UI exists, but specified sub-features/dialogs/formats are missing |
| `UNCONNECTED_UI` | **2** | Core engine implemented & headlessly tested, but production UI/service callers are missing (`REQ-CMD-011`, `REQ-PERS-002`) |
| `MISSING_CODE` | **1** | `REQ-VAL-012` referenced in Section 7.2 heading range but omitted in `SPEC.md` body (along with `REQ-VAL-011`) |
| `INTENTIONALLY_EXCLUDED` | **9** | `REQ-EXCL-001`–`REQ-EXCL-009` excluded per `SPEC.md` Section 8 / `DEC-01` / `DEC-14` |
| `VERIFIED` / `UNTESTED` / `FAILING` / `OUT_OF_SCOPE` | **0** | Not applicable / not executed in static audit |
| **Total** | **79** | Exact match to unique `REQ-*` IDs extracted from `docs/SPEC.md` |

---

## 2. `ErrorCode::NotImplemented`, Hardcoded Values, Stubs & Dead Code

### 2.1 `TODO` / `FIXME` / `HACK` / `XXX` Scan
- **Result:** **0 occurrences** found across `src/**` and `include/**`.

### 2.2 `ErrorCode::NotImplemented` Returns
1. **Binary DWG import & export** (`src/core/cad_import_export.cpp:2242, 2255, 2273, 2307`):
   - Returns `ErrorCode::NotImplemented` with message advising conversion to ASCII DXF.
   - **UI mismatch:** `MainWindow::onImportVectorTriggered` (`src/ui/main_window.cpp:4092`) and `MainWindow::onExportVectorTriggered` (`src/ui/main_window.cpp:4144`) still include `DWG (*.dwg)` in file dialogs.
2. **MapInfo MIF export** (`src/core/cad_import_export.cpp:2323`):
   - Returns `ErrorCode::NotImplemented` (`"MIF export is not implemented; use DXF, SHP, or CSV."`).
   - **UI mismatch:** `MainWindow::onExportVectorTriggered` (`src/ui/main_window.cpp:4144`) still offers `MapInfo MIF (*.mif)` in the Save dialog.
3. **Defensive null-engine guards in UI** (`src/ui/main_window.cpp:1672, 1865, 1947, 1978, 2000, 2032, 2072, 2112, 2149, 2246, 2288, 2314, 2364, 2397, 2435, 2457, 2493, 2537`):
   - These are defensive checks when injected engine pointers are null (not stubs; real engines are created by default).

### 2.3 Hardcoded Values & Unit Bugs
1. **Plot template keywords** (`src/core/plotting.cpp:315–318, 330–332, 355–356`):
   - `#LHRS#` is hardcoded to `"0"`.
   - `#MILE#` is hardcoded to `"0"`.
   - `#BRCI#` reuses `co.address` and `#BRCT#` reuses `co.name`; `#BRCO#`/`#BRNM#`/`#BRAP#` all return `co.branch`.
   - `#CDAT#` and `#LDAT#` both emit raw ISO date instead of short/long formatted dates.
2. **Plot layout cost context left at `0.0`** (`src/ui/main_window.cpp:3790–3810`):
   - `MainWindow::onPlotLayoutTriggered` constructs `PlotContext` without populating `materialCost`, `laborCost`, `installCost`, or `taxRatePct` (so `#MCOST#`, `#LCOST#`, `#ICOST#`, `#TAXR#` always render `0.00`).
3. **Hardcoded metric prompt in Circular Cursor** (`src/ui/main_window.cpp:2892`):
   - `QInputDialog::getDouble(this, tr("Circular Cursor"), tr("Radius (m):"), ...)` ignores active `UnitSettings` (shows `m` even in US mode).

### 2.4 Unused / Dead Code
- **`src/ui/canvas_placeholder_widget.hpp` & `.cpp`:** Legacy Milestone 1 placeholder widget has **zero references** anywhere outside itself in `src/ui/`, `src/app/`, or `tests/ui/`.

---

## 3. High-Impact Missing / Partial Features

| Severity | Area / Requirement | Gap Description & Exact Location |
|---|---|---|
| **HIGH** | **Unwired Catalog Auto-Sync** (`REQ-PERS-002`) | `ICatalogManager::syncEmbeddedCatalog` is implemented (`src/core/catalog_manager.cpp:1315`) and tested, but has **zero callers** in `src/core/project_service.cpp` or `src/ui/main_window.cpp`. Neither project open nor `Design -> Design` checks the working catalog timestamp or offers `Update Entities from Database`. |
| **HIGH** | **Unconnected CAD Editing Commands** (`REQ-CMD-011`) | `IGeometryEditor` (`src/core/cad_editing.cpp`) implements `moveEntities`, `moveVertex`, `copyLinear`, `copyRadial`, `copyArray`, `copyMirror`, `copyOffset`, `rotateEntities`, `changeType`, `deleteType`, `explodeEntity`, `breakEntity`, `trimEntity`, `extendEntity`, and `resizeRectangle`. **Zero UI callers** exist in `src/ui/` for Move, MovePoint, Copy*, Rotate, ChangeType, DeleteType, Explode, Break, Trim, or Extend. Only Undo, Redo, Delete, Undelete, Z-Order, and Rectangle Resize (via `EntityPropertiesDialog`) are exposed. |
| **HIGH** | **Missing Export Options & Formats** (`REQ-CMD-022`, `REQ-PERS-006`) | `PrintExportOptions` (`include/irrigation/contracts/plotting.hpp:127–143`) and `exportPlanToPdf` (`src/ui/plot_dialogs.cpp:832–1048`) lack **PDF compression**, **font embedding**, and **open/permissions passwords**. `RasterImageFormat` (`plotting.hpp:42–47`) lacks **`EMF` and `WMF`**. `VectorFileFormat` (`cad_import_export.hpp:17–25`) lacks **`WMF`** export. |
| **HIGH** | **DWG & MIF Export Not Implemented** (`REQ-PERS-006`) | `cad_import_export.cpp:2242, 2255, 2273, 2307, 2323` return `ErrorCode::NotImplemented`, while file dialogs in `main_window.cpp:4092, 4144` still advertise them. |
| **MEDIUM** | **Catalog Editor UI Gaps** (`REQ-DOM-013`, `REQ-CMD-023`) | `CatalogEditorWindow` (`src/ui/catalog_editor_window.cpp`) is single-document (no multi-doc tabs), has only an `isAssemblyCheck_` checkbox (lines `705, 717, 1318, 1330`) with **no assembly member editor** (`New/Edit/Finish Assembly`), lacks `Find`/`Replace`, lacks an outlet nozzle add/remove list editor, lacks an in-window `Units` menu, and has only bulk price update rather than a SQL query editor. |
| **MEDIUM** | **Missing Settings & Metadata Dialogs** (`REQ-DOM-001`, `REQ-DOM-002`, `REQ-PERS-001`, `REQ-PERS-004`, `REQ-CMD-003`, `REQ-CMD-004`) | No UI dialogs exist to edit: (1) `User Origin (X0,Y0)` & enable flag, (2) per-quantity units & `statusBarPrecision`, (3) `Client`/`Company`/`Design Details` project metadata, (4) `AutoBackupSettings`, (5) `Grid` spacing/origin & `Ortho Angle`, (6) `Snap Tolerance` min/max & individual 11 `Running Snaps`. Additionally, `labelSettings_`, `activePlotTemplate_`, `importExportSettings_`, `pressureMarkerSettings_`, and `costingReportOptions_` are stored only in `MainWindow` member memory (not persisted in `.irrproj`). |
| **MEDIUM** | **Missing Font/Color Mapping UI** (`REQ-PERS-006`) | `ImportExportSettings::fontMap` and `colorMap` are used inside DXF import (`src/core/cad_import_export.cpp:124, 640, 760`), but `ImportExportSettingsDialog` (`src/ui/import_repair_dialogs.cpp:74–170`) has no table editor for them. |
| **MEDIUM** | **Missing Hydraulic / Electrical Placement Dialogs** (`REQ-DOM-034`, `REQ-DOM-035`, `REQ-DOM-040`) | `MainWindow::onHydraulicToolTriggered` (`src/ui/main_window.cpp:2924–2966`) shows config dialogs only for Water Supply, Pipe, Control Valve, and Outlet. `PlacePump`, `PlaceMiscHydraulic` (incl. PRV set pressure), `PlaceWire`, `PlaceController`, `PlaceLight`, and `PlaceMiscElectrical` fall through to `default: break;` with no catalog picker dialog. |
| **MEDIUM** | **Missing Drawing Primitives & Selection Modes in UI** (`REQ-DOM-041`, `REQ-CMD-010`, `REQ-CMD-012`) | UI lacks creation tools for `DoubleLine`, `Polygon`, `Ellipse`, `BezierCurve`, `SplineCurve`, `Hatch`, `Fill`, `Dimensions`, `Symbol`, and `Create Symbol`. UI lacks `Select Lasso`, `Select Last Object`, `Select Adjoining`, and `Select Screen`. UI lacks `Create Wetted Radii` menu action and remaining entity conversion targets. |
| **LOW** | **Viewport Interaction Gaps** (`REQ-CMD-001`, `REQ-CMD-004`, `REQ-DOM-038`) | Right-click in `PlanViewportWidget::mousePressEvent` (`src/ui/plan_viewport_widget.cpp:2059–2075`) commits/cancels drafts instead of opening state-aware context menus. `Alt` snap suppression is absent. Mouse-wheel bindings are not configurable. `Autohead` (`src/ui/main_window.cpp:2985–3005`) requires a pre-selected `IrrigationAreaEntity` rather than interactive polygon drawing. |
| **LOW** | **Contour Import Warning Cap & Schema Migrations** (`REQ-LIM-001`, `REQ-DOM-010`) | `terrain_areas.cpp:1313` warns at `4,000` solver segments, but `cad_import_export.cpp` lacks the `32,750` import warning. `catalog_sqlite.cpp:845–849` implements only schema version `1` (no multi-version migration steps yet). |
| **LOW** | **Spec Numbering Gap** (`REQ-VAL-012`) | `docs/SPEC.md` Section 7.2 heading reads `REQ-VAL-001 – REQ-VAL-012`, yet the body defines `REQ-VAL-001` through `REQ-VAL-010` only (omits `REQ-VAL-011` and `REQ-VAL-012`). |

---

## 4. `UNVERIFIED_AGAINST_REFERENCE` Compliance Check

Verified across `include/**`, `src/**`, and `src/ui/*.cpp`:
- Tags appear **only** as internal documentation comments in:
  - `include/irrigation/contracts/curve_fitting.hpp:63` (`DEC-03` / `REF-VER-02`)
  - `include/irrigation/contracts/hydraulics_models.hpp:15, 27, 36, 43, 64, 127` (`DEC-02`, `DEC-04`, `DEC-06`, `DEC-09`)
- **Zero user-facing compatibility toggles or settings** exist in `DesignParametersDialog` or any other UI file.

---

## 5. Reverse Mapping (Implemented APIs / UI Without Matching `SPEC.md` Requirement)

| Item | Location | Assessment |
|---|---|---|
| **User Tools Menu & External Launcher** | `include/irrigation/contracts/project_maintenance.hpp` (`UserToolEntry`); `src/ui/import_repair_dialogs.cpp` (`UserToolsDialog`); `src/ui/main_window.cpp:4056–4085, 4265–4320` | Extra convenience feature launching external executables via `QProcess::startDetached`. **No matching `REQ-*` in `SPEC.md`.** Also check `tests/ui/test_ui_shell.cpp` — no dedicated launch test verified. |
| **Light / Dark Theme System** | `include/irrigation/ui/theme_contract.hpp`; `src/ui/style/*`; `Settings -> Theme` menu | UI theming enhancement (`Light`/`Dark` QSS + SVG icon registry). Not a `SPEC.md` requirement. |
| **Seed Reference Catalog in File Menu** | `src/ui/catalog_editor_window.cpp:443–446, 522, 1650, 2002` (`seedRefAction_`) | Test-fixture helper exposed directly under `Catalog Editor -> File -> Seed Reference Catalog`. Consider hiding behind debug/dev flag or documenting as sample data loader. |
| **Print Watermark, File Stamp & PDF Metadata** | `include/irrigation/contracts/plotting.hpp:134–141`; `src/ui/plot_dialogs.cpp:879–905` | `watermarkText` and `pdfTitle`/`pdfAuthor`/`pdfSubject` exist; `fileStampText` is an addition beyond `REQ-CMD-022` (while required PDF compression/embedding/passwords remain missing). |
| **Extra `MainWindow` Non-Modal Test APIs** | `src/ui/main_window.hpp:58–158` | Programmatic headless test entry points (appropriate for Qt6::Test automation; not user-facing). |
| **Orphan Dead Widget (`CanvasPlaceholderWidget`)** | `src/ui/canvas_placeholder_widget.hpp` / `.cpp` | Unused Milestone 1 artifact. Recommend removing during cleanup. |

---

## 6. Deferred-by-Decision & Scope Exclusions Verification

- **Intentionally deferred per `DEC-13`:** Arithmetic label expressions (`#KEYWORD+[number]#`) safely left unexpanded (`src/core/labeling.cpp:922–926`). Nozzle assemblies disallowed. Raster images kept as referenced files (`embedded == false`).
- **Intentionally excluded (`REQ-EXCL-001`–`REQ-EXCL-009`):** No drip-tape/dripline entities, no persistent connected sprayline entity, no irrigation block entities, single water supply enforced (`validator.cpp:26`), sequential single-valve design only, no pressure-dependent discharge solver, no LP/economic pipe sizing, no host-CAD plug-in, no electrical calc / dongles / OLE / WinTab / serial plotters (`DEC-14`).

---

## 7. Top Pre-Release Remediation Recommendations

1. **Decide release gate for DWG / MIF export:** Either hide `*.dwg` and export `*.mif` from `main_window.cpp:4092, 4144` file dialogs or implement them; do not offer options that immediately return `ErrorCode::NotImplemented`.
2. **Wire `ICatalogManager::syncEmbeddedCatalog` (`REQ-PERS-002`)** into project open / `Design -> Design` or explicitly document it as deferred post-v1.
3. **Fix unit-hardcoded Circular Cursor prompt** (`main_window.cpp:2892`) and wire `PlotContext` cost fields in `onPlotLayoutTriggered` (`main_window.cpp:3790–3810`).
4. **Clarify MVP scope vs. `SPEC.md`** for PDF compression/font embedding/passwords, `EMF`/`WMF` export, Catalog Editor assembly/find-replace/nozzle-list/SQL UI, metadata/units/auto-backup settings dialogs, and unconnected `IGeometryEditor`/`ISelectionEngine` UI actions.
5. **Clean up `CanvasPlaceholderWidget`**, review exposing `Seed Reference Catalog` in the release `File` menu, and fix the `REQ-VAL-011`/`REQ-VAL-012` numbering gap in `docs/SPEC.md`.


---

## Stage B Post-Remediation Update (2026-12-19)

- **Binary DWG & MIF `ErrorCode::NotImplemented` removed:** `src/core/cad_import_export.cpp` now implements native binary DWG read/write (LibreDWG 0.13.3, GPL-3.0, `#undef DLL_EXPORT` guard, individual unsupported-entity `Warning` diagnostics) and ASCII `.mif`/`.mid` export.
- **Reopened `DEC-13` features implemented:** M11 arithmetic labels (`src/core/labeling.cpp`) and M12 nozzle assemblies (`src/core/validator.cpp`).
- **Static P1 fixes applied:** `syncEmbeddedCatalog()` wired in `src/ui/main_window.cpp`; Circular Cursor unit string fixed; `PlotContext::materialCost` populated; `OutletDialog` silent `NotImplemented` suppression removed; `canvas_placeholder_widget.{hpp,cpp}` deleted.
- **Static hygiene re-check:** `0` Qt includes/symbols in `include/irrigation/contracts/` & `src/core/`; `0` third-party header leaks (`libredwg`, `nlohmann`, `sqlite3`) in public contracts; `147/147` valid XML SVGs.
- **Remaining static gaps:** M13 driplines/tapes (`MISSING_CODE`), `#LHRS#`/`#MILE#` placeholders in `src/core/plotting.cpp:355-356`, unconnected advanced `IGeometryEditor` actions, and 44 `MISSING_IN_SPEC` items.
