# Independent Release Audit — Stage A Baseline (`v1.0.0`) & Stage B Post-Remediation Re-Audit

- **Audit Date:** 2026-12-19
- **Implementation Workspace:** `C:\IrrigationApp` (`v1.0.0` + Stage B Remediation)
- **Reference Workspace:** `C:\IrriCad_RE` (`FQHelp`, `IRRICAD_Standalone_Tutorials` basic & simple-turf workflows)
- **Stage A Verdict:** **`BLOCKED`**
- **Stage B Post-Remediation Verdict:** **`BLOCKED`** *(see Section 0 below)*

> **Release Gate Rule:** The verdict MUST remain **`BLOCKED`** while any in-scope requirement is `MISSING_CODE`, `MISSING_IN_SPEC`, `PARTIAL`, `UNCONNECTED_UI`, `FAILING`, `NOT_VERIFIED`, or lacks required end-to-end verification. Deferred labels, `ErrorCode::NotImplemented` returns, and `REF-VER-*` tracking notes do NOT satisfy release readiness.

---

## 0. Stage B Post-Remediation Re-Audit Summary (2026-12-19)

### 0.1 Remediated & Verified in Stage B
- **Binary DWG Import & Export (`REQ-PERS-006`, `AC-M10-DWG`) — `VERIFIED` (code + external fixtures + round-trip):**
  - Integrated **LibreDWG 0.13.3** (`unofficial::libredwg::libredwg`, GPL-3.0, linked `PRIVATE` to `irrigation_core` with `#undef DLL_EXPORT` guard in `src/core/cad_import_export.cpp`). Evaluated against writing a parser from scratch (`docs/ARCHITECTURE.md`).
  - Added real external-CAD binary `.dwg` fixtures in `testdata/dwg/` (`sample_2000.dwg`, `sample_2018.dwg`, `external_mixed_2000.dwg` from LibreDWG 0.13.3 public test-data; `README.md` records provenance).
  - Supported entities imported/exported: `LINE`, `LWPOLYLINE`, `POLYLINE_2D`/`3D`, `CIRCLE`, `ARC`, `ELLIPSE`, `POINT`, `TEXT`/`MTEXT`, `INSERT`/`BLOCK_HEADER`, contours, spot heights, irrigation areas, pipes, wires, and hydraulic/electrical point nodes.
  - Unsupported Model Space entities in `external_mixed_2000.dwg` emit individual `DiagnosticSeverity::Warning` entries naming each entity type and hex handle (`handle 0x...`) without aborting import.
  - Corrupt DWG payloads return `ErrorCode::ParseError` (zero `NotImplemented` returns remain for DWG).
- **ASCII `.mif`/`.mid` Export (`REQ-PERS-006`) — `VERIFIED`:** Implemented `exportMifBundle` in `src/core/cad_import_export.cpp` with round-trip tests in `test_cad_import_export.cpp` and `test_import_repair_m10_acceptance.cpp`.
- **`REF-VER-04` Smooth-Pipe Roughness Table (`DEC-06`) — Table `FIXED` (end-to-end riser loss `NOT_VERIFIED`):** Updated `kSmoothPipeRoughnessTable` in `src/core/hydraulics_models.cpp` to the verbatim 15-row `FQHelp` Appendix C §6.4 table (`13 mm → 137.2` .. `300 mm → 150.0`).
- **`REF-VER-05` Factory Defaults (`DEC-07`) — Defaults `ALIGNED` (runtime tie-break `NOT_VERIFIED`):** Updated `DesignParameters` defaults (`include/irrigation/contracts/project.hpp`) and JSON fallback defaults (`src/core/persistence.cpp:843-844`) to `FQHelp` Fig 5-117/5-119 values (`maxZonePipeVelocityMs = 2.0`, `maxMainlinePipeVelocityMs = 1.5`, `maxVelocityIterations = 1000`, `mainlineAnalysisFactor = 0.001`).
- **`REF-VER-01`–`06` & `REF-VAR-01` Harness — `CREATED`:** Stored cases in [`testdata/ref_ver/ref_ver_cases.json`](../../testdata/ref_ver/ref_ver_cases.json), automated regression tests in [`tests/acceptance/test_ref_ver_verification.cpp`](../../tests/acceptance/test_ref_ver_verification.cpp), and manual reference-software worksheets in [`REF_VER_WORKSHEET.md`](REF_VER_WORKSHEET.md).
- **Milestone 11 — Arithmetic Label Expressions (`AC-M11-ARITH`, reopened `DEC-13`) — `VERIFIED`:** Implemented `#KEYWORD+[number]#` / `#KEYWORD-[number]#` (+ optional `;step` rounding, display-unit offset, literal preservation for invalid/unknown/non-numeric tokens) in `src/core/labeling.cpp`. Tested in `test_labeling.cpp`, `test_labeling_plot_m9_acceptance.cpp`, and `test_m11_m12_acceptance.cpp`.
- **Milestone 12 — Nozzle Assemblies (`AC-M12-NZASM`, reopened `DEC-13`) — `VERIFIED`:** Removed `CatalogGroup::Nozzles` from `assemblyForbiddenOnGroup` in `src/core/validator.cpp` (kept `Pipes`/`Wires` forbidden, DFS cycle detection active). Verified BOM expansion (`Y`/`A`/`X`), `Wholesale`/`Retail`/`Multiplier` pricing, hydraulic run, save/load round-trip, and labels in `test_m11_m12_acceptance.cpp` and `test_validation_acceptance.cpp`.
- **Stage A P1 UI & Hygiene Fixes — `VERIFIED` (build + static check):**
  - Wired `ICatalogManager::syncEmbeddedCatalog()` via `Tools -> Sync Embedded Catalog from File...` and `Tools -> Seed Reference Catalog into Project` in `src/ui/main_window.cpp` (Undo/Redo enabled via `applyMutation`).
  - Fixed hardcoded `"Radius (m):"` in `src/ui/main_window.cpp` Circular Cursor prompt to use active distance unit and SI conversion.
  - Populated `PlotContext::materialCost` from `BomReportResult::grandTotalCost` in `src/ui/main_window.cpp`.
  - Removed silent `ErrorCode::NotImplemented` suppression in `src/ui/hydraulic_dialogs.cpp`.
  - Deleted unused dead files `src/ui/canvas_placeholder_widget.{hpp,cpp}`.
- **Permanent Non-Blocking Legacy Exclusions (`DEC-14`):** OLE embedding, WinTab digitizers, and direct serial pen plotters marked `WONT_FIX_LEGACY`.

### 0.2 Stage B Part 2, Milestone 13 & GPL-3.0 Compliance (Verified 2026-12-19)
- **`REF-VAR-01` (`Outlet Variation %`) — `DOCUMENT_VERIFIED`:** Updated `src/core/hydraulics_models.cpp` (`computeOutletVariationPct`) & `src/core/hydraulic_engine.cpp` to `(Max - Min) / Max × 100` (with zero-max / negative / reversed / non-finite guards) matching tutorial screenshots (`Fig 4-2`, `Fig 4-10`). Updated `AC-M6-AT01` & `AC-M7-AT01` (`14.11 ± 0.2`).
- **`REF-VER-06` (`DEC-09` Under-Pressurized PRV `DES 602`) — `DOCUMENT_VERIFIED`:** Updated `evaluateInlinePrv` & zone propagation (`src/core/hydraulic_engine.cpp`) per `FQHelp` §6.12.3 `DES 602` to leave zone pressures unadjusted with warning when upstream head `< setPressureM + minLossM`.
- **Consolidated Reference Runbook:** Harvested tutorial screenshot numbers into [`REF_VER_WORKSHEET.md`](REF_VER_WORKSHEET.md) & [`testdata/ref_ver/ref_ver_cases.json`](../../testdata/ref_ver/ref_ver_cases.json); created [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) for the 5 remaining `NOT_VERIFIED` items (`REF-VER-01`–`05`).
- **Stage A P2 & `NOT_RUN` Closure — `VERIFIED`:**
  - Implemented `#LHRS#` & `#MILE#` (`DesignDetails` persistence + `plotting.cpp` substitution).
  - Implemented built-in TIFF/PCX/WMF decode & PNG/BMP/JPG/TIFF/WMF/EMF export (`src/ui/raster_codec.{hpp,cpp}` + `testdata/rasters/sample.{tif,pcx,wmf}`).
  - Wired `File -> Recent Files`, `Edit -> Select Last/Adjoining/Screen`, `Edit -> Modify` (`Move`, `Move Point`, `Rotate`, `Copy*`, `Explode`, `Delete Type` with Undo/Redo), `Design -> Check Outlet Connectivity`, 4 new tabular reports (`ZoneDesignFull`/`Pipe`, `MainlineDesignFull`/`Pipe`), `Settings -> Running Snaps`, and fixed `Tools -> Seed Reference Catalog into Project`.
  - Automated interactive Qt tests in `tests/ui/test_ui_interactive.cpp` (**9/9 PASS**) and documented the 3 OS-driver/desktop-only workflows in [`MANUAL_UI_RUNBOOK.md`](MANUAL_UI_RUNBOOK.md) (**0 permanent `NOT_RUN`**).
  - Triaged all 44 `MISSING_IN_SPEC` items 1-to-1 in [`SPEC_COVERAGE.md`](SPEC_COVERAGE.md) (`DEC-19`–`23`, `REQ-EXCL-010`–`013`, `SPEC.md` Section 7.2/9 updates).
- **Milestone 13 — Integral-Emitter Landscape Driplines / Tapes (`REQ-DOM-050`, `REQ-CALC-010`) — `VERIFIED`:**
  - Evaluated MIT `OpenCADIrrigation` (`docs/M13_TAPE_MATRIX.md`); implemented pure C++20 emitter-by-emitter variable-flow monotone-bisection solver (`solveTapeLateralIteration`) with `Kd` barb loss & `DES 557`.
  - Implemented `CatalogGroup::Tapes` (`tape_eurodrip_16`), `TapeEntity`, validation (`DES 499`, `Kd ∈ [0,2]`, no tape assemblies, pure-tape zones allowed), SQLite `.irrcat` & JSON `.irrproj` round-trip (fixed `"tapes"` key in `parseCatalogSnapshot`), zone coupling + regulated submain differential, BOM, labels, reports, `PlanViewportWidget::placeTape` + polyline rendering + Undo/Redo. Tested in `test_tapes_m13.cpp`, `test_tapes_m13_acceptance.cpp` (`AC-M13-01..06`), and `test_ui_interactive.cpp`.
- **GPL-3.0 Licensing Compliance — `VERIFIED`:** Verbatim GNU GPL v3.0 `LICENSE` (`35,147` B), `THIRD_PARTY_NOTICES`, [`LICENSE_AUDIT.md`](LICENSE_AUDIT.md), About dialog (`Version 1.0.0`, GPL-3.0), `DESIGN_SYSTEM.md`, `ARCHITECTURE.md`, and runtime deployment alongside `irrigation_app.exe`. Existing LibreDWG 0.13.3 binary DWG implementation retained intact.

### 0.3 Final Build, Test, Bare-Environment & Hygiene Evidence
- **Build (`C:\IrrigationApp\build`, Debug, MSVC 19.44 x64, `/W4 /permissive-`):** **0 errors, 0 compiler warnings** (all 9 targets; only benign `windeployqt` `VCINSTALLDIR` notice).
- **CTest (`ctest --test-dir C:\IrrigationApp\build -C Debug --output-on-failure -V`):** **`4/4` suites, `277/277` passed (`9.05 s`):**
  - `core_tests`: **147 passed, 0 failed** (`0.33 s`)
  - `acceptance_tests`: **107 passed, 0 failed** (`1.08 s`)
  - `ui_shell_tests`: **14 passed, 0 failed** (`5.67 s`)
  - `ui_interactive_tests`: **9 passed, 0 failed** (`1.95 s`)
- **Bare-Environment Standalone (`QT_PLUGIN_PATH` unset, Qt/vcpkg stripped from `PATH`, `QT_QPA_PLATFORM=offscreen`):** `test_ui_shell.exe` (**14/14, exit `0`**), `test_ui_interactive.exe` (**9/9, exit `0`**), `irrigation_app.exe` (alive cleanly > 1.5 s, `PID 46752`).
- **Deployment Check (`build\src\app\Debug\`):** **12/12 required files present (`0` missing)**: `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, `platforms\qoffscreend.dll`, `platforms\qwindowsd.dll`, `sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, `charset-1.dll`, `Qt6Cored.dll`, `Qt6Guid.dll`, `Qt6Widgetsd.dll`.
- **Static Checks:** `0` case-sensitive Qt hits in `include/irrigation/contracts/` & `src/core/`; `0` third-party header leaks (`libredwg`, `nlohmann`, `sqlite3`) in public contracts; `0` copied third-party copyright headers in `include/`/`src/`; `147/147` valid XML SVGs.

### 0.4 Remaining Release Blockers (Why Verdict Remains **`BLOCKED`**)
| Blocker | Status | Tracking Runbook |
|---|---|---|
| `REF-VER-01` (`DEC-02`) — SI Hazen-Williams prefactor & 3D length | `NOT_VERIFIED` | [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) (Case 1) |
| `REF-VER-02` (`DEC-03`) — Single-outlet intensity denominator | `NOT_VERIFIED` | [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) (Case 2) |
| `REF-VER-03` (`DEC-04`) — Least-squares valve pressure & PRV exclusion | `NOT_VERIFIED` | [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) (Case 3) |
| `REF-VER-04` (`DEC-06`) — Riser equivalent-length headloss (15-row table fixed) | `NOT_VERIFIED` | [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) (Case 4) |
| `REF-VER-05` (`DEC-07`) — Pipe-sizing tie-break order (defaults aligned) | `NOT_VERIFIED` | [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) (Case 5) |
| 3 Desktop / OS-Driver UI Workflows (Win32 DPI launch, `QPrintDialog`, `User Tools` launch) | `MANUAL_PENDING` | [`MANUAL_UI_RUNBOOK.md`](MANUAL_UI_RUNBOOK.md) |

---

## 1. Executive Summary Across All Four Audit Agents (Stage A Baseline)

| Audit Track | Output File(s) | Key Metrics |
|---|---|---|
| **Agent A — Original Docs Coverage** | [`SPEC_COVERAGE.md`](SPEC_COVERAGE.md) | 222 items inventoried: **159 `REQ-*` (71.6%)**, **19 Excluded/Deferred (8.6%)**, **44 `MISSING_IN_SPEC` (19.8%)** |
| **Agent B — Static Coverage** | [`IMPLEMENTATION_MATRIX.csv`](IMPLEMENTATION_MATRIX.csv), [`STATIC_FINDINGS.md`](STATIC_FINDINGS.md) | 79 `REQ-*` rows: **46 `NOT_RUN`**, **21 `PARTIAL`**, **2 `UNCONNECTED_UI`**, **1 `MISSING_CODE`** (`REQ-VAL-012`), **9 `INTENTIONALLY_EXCLUDED`**; `0` TODO/FIXME; `0` unverified compat toggles |
| **Agent C — Runtime & UI** | [`RUNTIME_RESULTS.md`](RUNTIME_RESULTS.md) | Clean build: 0 errors, 0 compiler warnings (`122.80 s`). `67` workflow rows: **26 `VERIFIED`**, **8 `PARTIAL`**, **2 `FAILING`**, **24 `NOT_RUN`**, **4 `MISSING_CODE`**, **3 `UNCONNECTED_UI`** |
| **Agent D — Tests & Parity** | [`TEST_RESULTS.md`](TEST_RESULTS.md), [`TEST_GAPS.md`](TEST_GAPS.md) | Clean build (`78 s`): `3/3` CTest suites, **259/259 passed** (`142` core, `103` acceptance, `14` UI shell). **`REF-VER-04` `MISMATCH_FOUND`**, **`REF-VER-05` `MISMATCH_FOUND`**, `REF-VER-01/02/03/06` `NOT_VERIFIED`, plus `Outlet Variation %` denominator discrepancy |

---

## 2. Release Blockers (`MISSING_CODE` / `UNCONNECTED_UI` / `FAILING` / `MISMATCH_FOUND` / `NOT_VERIFIED`)

### 2.1 Implementation Defects vs. Specification Omissions

#### Implementation Defects (`MISSING_CODE`, `UNCONNECTED_UI`, `FAILING`, `MISMATCH_FOUND`)
1. **Binary DWG Import/Export (`REQ-PERS-006`) — `UNCONNECTED_UI` / `NotImplemented`:**
   - `src/core/cad_import_export.cpp:2242,2255,2273,2307,2323` return `ErrorCode::NotImplemented` with DXF recommendations.
   - `src/ui/main_window.cpp:4092,4144` still advertise `*.dwg` in file dialogs.
   - No real binary `.dwg` fixtures exist in `testdata/`.
2. **`REF-VER-04` (`DEC-06`, Appendix C Smooth-Pipe `C` Table) — `MISMATCH_FOUND`:**
   - `FQHelp` Appendix C §6.4 (`lines 24742–24796`) specifies the exact 15-row table: `13→137.2, 16→137.8, 19→138.8, 25→140.0, 32→141.2, 40→143.0, 50→144.4, 65→146.0, 80→147.2, 100→148.0, 125→148.6, 155→149.0, 190→149.3, 225→149.5, 300→150.0`.
   - `src/core/hydraulics_models.cpp:19–33` uses an incorrect 13-row table off by up to **`-2.2`** (`80 mm`: `145.0` vs `147.2`; `65 mm`: `144.0` vs `146.0`; `100 mm`: `146.0` vs `148.0`).
3. **`REF-VER-05` (`DEC-07`, Factory Defaults) — `MISMATCH_FOUND`:**
   - `FQHelp` Fig 5-117 (`page_0574_fig_01.png`) & Fig 5-119 (`page_0576_fig_01.jpg`) show: `maxZonePipeVelocityMs = 2.0 m/s` (app: `1.5`), `maxMainlinePipeVelocityMs = 1.5 m/s` (match), `maxVelocityIterations = 1000` (app: `20`), `mainlineAnalysisFactor = 0.001` (match).
4. **Outlet Pressure Variation Formula Discrepancy — `MISMATCH_FOUND` (vs. Reference Screenshots):**
   - `IRRICAD_Standalone_Tutorials` screenshots (`page_0016_fig_01.png` Fig 4-2, `page_0023_fig_01.png` Fig 4-10) use **`(Max − Min) / Max × 100`**, whereas `src/core/hydraulic_engine.cpp:2324–2330` uses **`(Max − Min) / Nominal × 100`**.
5. **MIF Export (`REQ-PERS-006`) — `UNCONNECTED_UI` / `NotImplemented`:**
   - Advertised in `src/ui/main_window.cpp:4144` export filter while `src/core/cad_import_export.cpp` only implements MIF import.
6. **Catalog Auto-Sync (`REQ-PERS-002`) — `UNCONNECTED_UI`:**
   - `ICatalogManager::syncEmbeddedCatalog` (`src/core/catalog_manager.cpp:1315`) has **zero callers** in `project_service.cpp` or `main_window.cpp`.
7. **Detached `CatalogEditorWindow` & Missing Project Catalog Load/Seed UI — `MISSING_CODE` / `PARTIAL`:**
   - `CatalogEditorWindow` edits a detached `ICatalogSession` with no Apply/Sync action to `MainWindow`'s active project, and there is no UI path to load/seed a `.irrcat` catalog into `project.catalog`.
8. **Hardcoded / Unit Bugs in UI & Plotting:**
   - `src/core/plotting.cpp:355–356` hardcodes `#LHRS#` / `#MILE#` to `"0"`.
   - `src/ui/main_window.cpp:3790–3810` leaves `PlotContext` cost fields at `0.0` (instead of querying `BomWithCosts` totals).
   - `src/ui/main_window.cpp:2892` hardcodes `"Radius (m):"` in Circular Cursor regardless of US units.
   - `src/ui/canvas_placeholder_widget.{hpp,cpp}` is unused dead code compiled into `irrigation_ui`.
   - `src/ui/outlet_dialog` silently suppresses `ErrorCode::NotImplemented`.
9. **Missing UI Wiring for Implemented Core Engines (`REQ-CMD-010`, `REQ-CMD-011`, `REQ-DOM-041`):**
   - `IGeometryEditor` ops (`moveEntities`, `moveVertex`, `copy*`, `rotateEntities`, `changeType`, `deleteType`, `explodeEntity`, `breakEntity`, `trimEntity`, `extendEntity`) and selection modes (`Lasso`, `Last Object`, `Adjoining`, `Screen`) have zero UI callers.
   - No UI to configure running `SnapMode`s or right-click canvas context menu.
   - `EntityPropertiesDialog` only edits `Layer` for hydraulic/electrical/terrain/area entities.
   - Missing raster image format plugins (`qtiff`, `qpcx`, `qwmf`) for formats advertised in `isSupportedRasterExtension`.
10. **Standalone Bare-Environment Deployment (`FAILING`):**
    - `irrigation_app.exe` does not deploy `platforms/qoffscreend.dll` (expected for desktop-only builds, fails under `QT_QPA_PLATFORM=offscreen` without `QT_PLUGIN_PATH`).
    - `test_ui_shell.exe` fails standalone (`0xC0000135` `STATUS_DLL_NOT_FOUND`) when Qt `bin` is not on `PATH`.

#### Unverified Reference Hypotheses (`NOT_VERIFIED` — Verification Blockers)
- **`REF-VER-01` (`DEC-02`):** Exact Hazen-Williams prefactor/exponents & 3D length — `NOT_VERIFIED` (omitted from `FQHelp`).
- **`REF-VER-02` (`DEC-03`):** Single-outlet `Intensity` denominator & rounding — `NOT_VERIFIED`.
- **`REF-VER-03` (`DEC-04`):** Unweighted least-squares valve pressure & PRV exclusion — `NOT_VERIFIED` (qualitative match in `FQHelp` §6.7.5).
- **`REF-VER-06` (`DEC-09`):** Under-pressurized PRV passive loss vs. unadjusted pressure (`FQHelp` `DES 602`) — `NOT_VERIFIED`.

#### Reopened Deferrals (Now Explicit Future Milestones — Still Release Blockers Until Delivered)
- **Arithmetic Label Expressions (`DEC-13` reopened -> Milestone 11):** `#KEYWORD+[number]#` / `#KEYWORD-[number]#` currently left unexpanded in `src/core/labeling.cpp`.
- **Nozzle Assemblies (`DEC-13` reopened -> Milestone 12):** Prohibited by `src/core/validator.cpp` and `src/core/catalog_manager.cpp` despite being permitted in `FQHelp` §3.7.3.1.
- **Integral-Emitter Landscape Driplines / Tapes (`DEC-01` reopened -> Milestone 13):** `MISSING_CODE`; excluded by `REQ-EXCL-001` in v1.0.0.

#### Permanent Non-Blocking Legacy Exclusions (`WONT_FIX_LEGACY`)
- OLE container embedding, WinTab digitizer hardware, and direct serial pen plotters (`DEC-14`) — permanently excluded, non-blocking.

#### Specification Omissions (`MISSING_IN_SPEC` — 44 items in [`SPEC_COVERAGE.md`](SPEC_COVERAGE.md))
- Includes `Zone/Mainline Design Full & Pipe Reports`, full 15-row Appendix C `C` table, `Zone|Cut Pipe` tolerances, field-limit mismatches (`Warehouse Code` 12 vs 32, `Label` 12 vs uncapped, `Symbol Size` 1–10 vs 1–9), legacy formats (`.vcd`/`.gcd`/`.kml`/`.amp`), report page setup / `.frc`, `Settings|Design Details -> Misc`, `REQ-VAL-011` / `REQ-VAL-012` numbering gaps, `INPT 7`/`INPT 8`, and standalone `Design|Check Outlet Connectivity`.

---

## 3. Items Not Executed at Runtime (`NOT_RUN` — 24 Workflows)
Full list in [`RUNTIME_RESULTS.md`](RUNTIME_RESULTS.md): interactive mouse/keyboard placement & snapping, modal `QMessageBox`/`QFileDialog`/`QInputDialog`/`QPrintDialog`, auto-backup timer, `BirdsEyeWidget`, `LayerManagerDialog`, catalog merge/copy-paste/bulk-price dialogs, `AT-03b/c/e` interactive dialogs, BMP/JPG/SHP/CSV UI flows, and desktop (`windows` platform plugin) visual inspection.

---

## 4. Test Gaps Summary ([`TEST_GAPS.md`](TEST_GAPS.md))
- **18 construction-only UI dialog tests** in `tests/ui/test_ui_shell.cpp` (never shown/clicked; zero `QTest::mouseClick`/`keyClick`).
- **10 circular/self-referential assertions** reusing production helpers to compute expected values.
- **Shallow checks:** `PDF`/`PNG` verify header magic + `size > 100` only; `repairProjectFileOnDisk` checks `.has_value()` only; `AC-M6-AT04b` uses `maxVelocityIterations = 0` (validation error, not iterative non-convergence); no real binary `.dwg` fixtures; no `AT-01` split-vs-presplit hydraulic equivalence test; no `runDesign()` out-of-TIN-domain test; no SQLite migration test beyond v1.

---

## 5. Stage A Verdict: **`BLOCKED`**
Remediation order is tracked in [`REMEDIATION.md`](REMEDIATION.md).
