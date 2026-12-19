# Audit D — Test Execution, Traceability & Reference Parity Results

> **Stage B Part 2 & M13 Post-Remediation Run (2026-12-19):**
> - **Clean Build (`C:\IrrigationApp\build`, Debug, MSVC 19.44 x64, `/W4 /permissive-`):** **0 errors, 0 compiler warnings** (only benign `windeployqt` `VCINSTALLDIR` notice). All 9 targets built cleanly (`irrigation_style_resources_1`, `irrigation_style`, `irrigation_core`, `irrigation_ui`, `irrigation_app`, `test_core`, `test_acceptance`, `test_ui_shell`, `test_ui_interactive`).
> - **Full Verbose CTest (`ctest --test-dir C:\IrrigationApp\build -C Debug --output-on-failure -V`):** **100% passed (4/4 suites, 277/277 tests, 9.05 s):**
>   - `core_tests` (`test_core.exe`): **147 passed, 0 failed** (`0.33 s`) — includes `DWG and MIF export/import round-trips`, `REF-VAR-01`, `test_plotting` (`#LHRS#`/`#MILE#`), and `test_tapes_m13`.
>   - `acceptance_tests` (`test_acceptance.exe`): **107 passed, 0 failed** (`1.08 s`) — includes `AC-M13-01..06`, `AC-M11-ARITH`, `AC-M12-NZASM`, `AC-M6-HYP` (`DEC-09`/`DES-602`), `AC-M7-AT01` (`14.11 ± 0.2`), and `REF-VER-01..06 & REF-VAR-01`.
>   - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **14 passed, 0 failed** (`5.67 s`).
>   - `ui_interactive_tests` (`test_ui_interactive.exe`, `QT_QPA_PLATFORM=offscreen`): **9 passed, 0 failed** (`1.95 s`) — covers About/Splash `exec()`, mouse clicks/Delete/Undo/Redo/running snaps/wheel zoom, `Move`/`Explode` Undo, TIFF/PCX/WMF load + 6-format export (PNG/BMP/JPG/TIFF/WMF/EMF), `Seed Reference Catalog` + 4 new tabular reports + clipboard copy, `LayerManagerDialog`/`CatalogEditorWindow`, and `TapeEntity` placement + Undo/Redo.
> - **Bare-Environment Standalone Execution (`QT_PLUGIN_PATH` unset, Qt & vcpkg stripped from `PATH`):** `test_ui_shell.exe` (**14/14, exit `0`**), `test_ui_interactive.exe` (**9/9, exit `0`**).
> - **Reference Parity Status:** `REF-VAR-01` and `REF-VER-06` (`DES 602`) are **`DOCUMENT_VERIFIED`**; `REF-VER-01`–`05` remain **`NOT_VERIFIED`** pending original software runs in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md).

---

*Stage A Baseline Audit (historical, read-only `build-audit-d`):*

**Audit Date:** 2026-12-19  
**Auditor:** Audit Agent D (Read-Only Test & Acceptance Audit)  
**Repository:** `C:\IrrigationApp`  
**Isolated Build Directory:** `C:\IrrigationApp\build-audit-d` (existing `C:\IrrigationApp\build` untouched)  
**Configuration:** Debug (`Visual Studio 17 2022` x64, MSVC 19.44.35230.0, Qt 6.8.3, `QT_QPA_PLATFORM=offscreen`)  
**Scope:** Independent clean build, full test suite execution, acceptance-test traceability (`AT-01`–`AT-04f`), and reference-output parity audit (`REF-VER-01`–`REF-VER-06`).

> **Governance note:** `docs/PROGRESS.md` was treated strictly as an index, not as proof of completion. All results below are derived from fresh execution in `build-audit-d`, direct inspection of test/production source files, and primary inspection of `C:\IrriCad_RE\extracted\` text and figures.

---

## 1. Clean Build Summary

| Step | Command | Result | Duration | Notes |
|---|---|---|---|---|
| Configure | `cmake -S C:\IrrigationApp -B C:\IrrigationApp\build-audit-d -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake` | **PASS** (exit `0`) | `9.5s` config / `0.3s` gen | Non-fatal: `Could NOT find WrapVulkanHeaders (missing: Vulkan_INCLUDE_DIR)`. `nlohmann_json 3.12.0`, `unofficial-sqlite3`, and `Qt6 6.8.3` found. |
| Build | `cmake --build C:\IrrigationApp\build-audit-d --config Debug --parallel` | **PASS** (exit `0`) | `1m 18s` | All 8 targets built (`irrigation_style_resources_1`, `irrigation_style`, `irrigation_core`, `irrigation_ui`, `irrigation_app`, `test_core`, `test_acceptance`, `test_ui_shell`). 0 compiler errors, 0 C++ compiler warnings. 1 deployment warning: `windeployqt`: `Cannot find Visual Studio installation directory, VCINSTALLDIR is not set.` |

---

## 2. Test Execution Results

### 2.1 Verbose CTest Run

Command: `$env:QT_QPA_PLATFORM='offscreen'; ctest --test-dir C:\IrrigationApp\build-audit-d -C Debug --output-on-failure --verbose`

| # | CTest Target | Executable | Passed | Failed | Skipped | Disabled / Blacklisted | CTest Real Time | Status |
|---|---|---|---|---|---|---|---|---|
| 1 | `core_tests` | `tests/core/Debug/test_core.exe` | **142** | 0 | 0 | 0 | `0.36 s` | **PASS** |
| 2 | `acceptance_tests` | `tests/acceptance/Debug/test_acceptance.exe` | **103** | 0 | 0 | 0 | `1.13 s` | **PASS** |
| 3 | `ui_shell_tests` | `tests/ui/Debug/test_ui_shell.exe` | **14*** | 0 | 0 | 0 | `8.61 s` (`8340 ms` QtTest) | **PASS** |
| **Total** | **3 targets** | — | **259** | **0** | **0** | **0** | **`10.43 s`** | **100% PASS** |

\* `QtTest` includes `initTestCase()` and `cleanupTestCase()` inside the `14 passed` total (`12` actual test slots + `2` lifecycle slots).

### 2.2 Direct Executable Runs

| Executable | Environment | Passed | Failed | Skipped | Disabled / Blacklisted | Exit Code | Elapsed Time |
|---|---|---|---|---|---|---|---|
| `build-audit-d\tests\core\Debug\test_core.exe` | Default | **142** | 0 | 0 | 0 | `0` | `334 ms` |
| `build-audit-d\tests\acceptance\Debug\test_acceptance.exe` | Default | **103** | 0 | 0 | 0 | `0` | `8935 ms`† |
| `build-audit-d\tests\ui\Debug\test_ui_shell.exe` | `QT_QPA_PLATFORM=offscreen`, Qt `bin` on `PATH` | **14*** | 0 | 0 | 0 | `0` | `9734 ms` (`9675 ms` QtTest) |

† Standalone `test_acceptance.exe` ran concurrently with `ctest` and `test_ui_shell.exe`, accounting for higher elapsed wall time (`8935 ms`) vs `1.13 s` inside sequential `ctest`.

**Runtime warnings observed in `ui_shell_tests`:**
- `QWARN : TestUiShell::initialShellState() QFontDatabase: Cannot find font directory C:/Qt/6.8.3/msvc2022_64/lib/fonts.`
- `QWARN : TestUiShell::catalogEditorAndCurveFitWorkflow() This plugin does not support raise()`

### 2.3 Suite Inventory

| Suite | Source Files |
|---|---|
| `core_tests` (142 tests) | `test_bom_costing.cpp`, `test_cad_editing.cpp`, `test_cad_import_export.cpp`, `test_catalog_m2.cpp`, `test_core_main.cpp` (includes 1 stub test), `test_curve_fitting.cpp`, `test_fitting_selection.cpp`, `test_geometry_and_snaps.cpp`, `test_hydraulic_engine.cpp`, `test_hydraulic_reports.cpp`, `test_hydraulics_models.cpp`, `test_labeling.cpp`, `test_network_layout.cpp`, `test_persistence.cpp`, `test_plotting.cpp`, `test_project_maintenance.cpp`, `test_terrain_and_areas.cpp`, `test_units_and_model.cpp`, `test_validator.cpp` |
| `acceptance_tests` (103 tests) | `test_acceptance_main.cpp`, `test_cad_m3_acceptance.cpp`, `test_catalog_m2_acceptance.cpp`, `test_fittings_bom_m8_acceptance.cpp`, `test_hydraulics_m6_acceptance.cpp`, `test_import_repair_m10_acceptance.cpp`, `test_labeling_plot_m9_acceptance.cpp`, `test_network_m4_acceptance.cpp`, `test_persistence_acceptance.cpp`, `test_reports_m7_acceptance.cpp`, `test_terrain_areas_m5_acceptance.cpp`, `test_validation_acceptance.cpp` |
| `ui_shell_tests` (12 slots + init/cleanup) | `tests/ui/test_ui_shell.cpp` |

---

## 3. Acceptance Test Traceability Matrix (`docs/ACCEPTANCE_TESTS.md`)

| Workflow | Headless E2E | UI E2E (`test_ui_shell`) | Original Reference Parity | Evidence & Caveats |
|---|---|---|---|---|
| **AT-01** (Single-Outlet, Metric & US) | **PASS** (synthetic catalog) | **PARTIAL** | **NOT_VERIFIED** | Headless: `AC-M4-AT01`, `AC-M6-AT01`, `AC-M7-AT01`, `AC-PERS-002`. UI: `hydraulicLayoutAt01AndAt03dInViewport` & `designWorkflowReportsAndMarkersInViewport` cover Metric via non-modal API only (no `Zone Run Times` modal, no Save→Close→Reopen report check without re-running Design, no canvas pipe color / hidden-junction visual check). Missing test proving continuous-pipe + inline-CV split yields identical hydraulics to pre-split layout. |
| **AT-02** (4-Corner Turf, `Pipe Type = L`, Metric & US) | **PASS** (synthetic catalog) | **MISSING** | **NOT_VERIFIED** | Headless: `AC-M4-AT02`, `AC-M6-AT02`, `AC-M7-AT02`, `AC-M8-AT02`, `AC-PERS-003`. `AC-M4-AT02` instantiates `snapEngine` but never calls it (hardcodes midpoint `{3.5, 1.75}`). `AC-M8-AT02` checks item counts & raw pipe lengths but does **not** assert specific fitting types/IDs at each corner/midpoint/valve node. No UI test runs AT-02. |
| **AT-02b** (4-Corner Turf, `Pipe Type = Z`, Metric & US) | **PASS** (synthetic catalog) | **MISSING** | **NOT_VERIFIED** | Headless: `AC-M6-AT02`, `AC-M7-AT02`, `AC-M8-AT02`. Builds fresh `ZonePipeType::Z` projects rather than switching an already-designed `L` project to `Z` and re-running `Design`. No UI test. |
| **AT-03a** (Unconnected 5th outlet, exclude `4q`, clear marks) | **PASS** | **PARTIAL** | **N/A** | Headless: `AC-VAL-AT03a`, `AC-M6-AT03a`. UI: tested on AT-01 (not AT-02) via `runHydraulicDesign(opts)` flag; no red crossed-circle render check or Cancel/Continue modal prompt test. |
| **AT-03b** (Unconnected control valve blocks design) | **PASS** | **MISSING** | **N/A** | Headless: `AC-VAL-AT03b`, `AC-M6-AT03b`. No UI test verifying design blocking or junction marker display. |
| **AT-03c** (Direct outlet-to-WS rejected) | **PASS** | **MISSING** | **N/A** | Headless: `AC-VAL-AT03c`, `AC-M6-AT03c`, `AC-PERS-008`. No UI test. |
| **AT-03d** (Deleting CV between mainline & zone blocked) | **PASS** | **PARTIAL** | **N/A** | Headless: `AC-VAL-AT03d`, `AC-M4-AT03d`. UI: `vp->deleteSelectedEntities()` rejects deletion and checks non-empty error string, but does not verify message instructs deleting adjacent pipe or test `Modify -> Delete` QAction / message dialog. |
| **AT-03e** (Zone flow exceeds WS capacity warning) | **PASS** | **MISSING** | **N/A** | Headless: `AC-M6-AT03e`. No UI test verifying warning appears in `Reports -> View Errors`. |
| **AT-04a** (`DEC-05`: PC `n = 0` & mixed-outlet zones) | **PASS** | **MISSING** | **N/A** (product decision) | Headless: `AC-M4-COUPLE`, `AC-M6-AT04a`, `AC-M7-MIXED`, `AC-DEC-001`. No UI test. |
| **AT-04b** (`DEC-07`: Non-convergence & deterministic tie-breaking) | **PASS** (unit/partial) | **MISSING** | **MISMATCH** (defaults; see `REF-VER-05`) | `AC-M6-AT04b` uses `maxVelocityIterations = 0` (triggers validation rejection, not solver non-convergence!). True non-convergence (`maxVelocityIterations = 1` on loop) is only in `test_hydraulic_engine.cpp`. Tie-breaking is tested in `selectPipeByVelocity()`, not end-to-end via `runDesign()` with shuffled `catalog.pipes`. |
| **AT-04c** (`DEC-08`: Flat-first & constrained Delaunay/TIN) | **PASS** (unit/partial) | **MISSING** | **N/A** (product decision) | Headless: `AC-M5-FLAT`, `AC-M5-TIN`, `test_hydraulic_engine.cpp` (3D slope). Missing end-to-end `runDesign()` test with a hydraulic node **outside** the TIN domain verifying warning propagation and non-clamping. |
| **AT-04d** (`DEC-12`: Explicit `price_basis` roll pricing) | **PASS** | **MISSING** | **N/A** (product decision) | Headless: `AC-M2-CAT-007`, `AC-M8-AT04D`. Missing invalid-type JSON test and SQLite legacy column-omission test. No UI test. |
| **AT-04e** (`DEC-13`: SQLite migrations, JSON, referenced binaries, no nozzle assemblies) | **PARTIAL** | **PARTIAL** | **N/A** (product decision) | v1 `.irrcat` round-trip, referenced PNG (`embedded == false`), and validator rejection of nozzle assemblies PASS. **No schema-migration test** (no older→v1 upgrade or SQLite `UnsupportedSchemaVersion` test). No CatalogManager/SQLite/UI test rejecting nozzle assemblies. |
| **AT-04f** (`DEC-18`: Keyboard coordinate entry & singleton WS conversion) | **PASS** | **PARTIAL** | **N/A** (product decision) | Headless: `AC-M3-ENTRY-001`, `AC-M4-CONV`. UI tests `submitDirectEntry` for `SingleLine` only — **missing** UI tests for hydraulic point keyboard entry, `Goto Coords`, and singleton WS conversion. |

---

## 4. Reference-Output Verification Audit (`REF-VER-01` – `REF-VER-06`)

Primary reference sources inspected:
- `C:\IrriCad_RE\extracted\FQHelp\full_text.md` (1,048,090 bytes)
- `C:\IrriCad_RE\extracted\FQHelp\figures\page_0574_fig_01.png` (Figure 5-117), `page_0576_fig_01.jpg` (Figure 5-119)
- `C:\IrriCad_RE\extracted\IRRICAD_Standalone_Tutorials\full_text.md` (309,462 bytes)
- `C:\IrriCad_RE\extracted\IRRICAD_Standalone_Tutorials\figures\page_0016_fig_01.png` (Fig 4-2), `page_0016_fig_02.png` (Fig 4-3), `page_0017_fig_01.png` (Fig 4-4), `page_0023_fig_01.png` (Fig 4-10)

### 4.1 `REF-VER-01`–`REF-VER-06` Parity Matrix

| ID | Decision | Hypothesis | Status | Primary Reference Findings |
|---|---|---|---|---|
| **`REF-VER-01`** | `DEC-02` | SI Hazen-Williams prefactor `10.674`, exponents `1.852` / `-4.8704`, and 3D slope length | **`NOT_VERIFIED`** | `FQHelp` Appendix H (lines 25573–25610, p. 614) lists Pump ($H=AQ^2+BQ+C$, m & L/s), Outlet Flow ($Q=KH^n$, L/h & m), Outlet Radius ($R=KH^n$, m & m), and Valve ($H=KQ^n+C$, m & m³/h) formulas, **but does not print Hazen-Williams coefficients/exponents**. `FQHelp` confirms 3D slope lengths exist (`#LENGTH3D#`, `#ROLLS3D#`, p. 616+ and line 27280), but does not specify whether friction headloss always uses 3D vs 2D length. Tutorial Fig 4-3 shows one pipe (`0.75" PV2`, `7.5 US gpm`, `329.5 ft`, `9.58 psi`, `Max. Vel 3.5 ft/s`) without actual ID or `C`, insufficient to uniquely verify `10.674` / exponents. |
| **`REF-VER-02`** | `DEC-03` | Single-outlet `Intensity = Q / (π R² · θ/360)` and rounding | **`NOT_VERIFIED`** | `FQHelp` lines 3863–3912 (pp. 58–59) confirms qualitatively that `Variable` outlets hold flow constant (intensity scales inversely with arc) and `Matched` outlets hold intensity constant (flow scales with arc). **No exact denominator formula (sector area vs head-to-head square) or rounding rule is published.** |
| **`REF-VER-03`** | `DEC-04` | Unweighted least-squares valve pressure over unregulated outlets, excluding PRV branches | **`NOT_VERIFIED`** *(qualitative partial match)* | `FQHelp` Section 6.7.5 (lines 25199–25203, p. 603) explicitly confirms least squares is used: *"the pressure is set so the sum of the squares of the pressure difference between average and the allowable pressure at each outlet is minimized."* Line 4915 notes PRVs are accounted for when determining control valve pressure. **No exact equation, weighting scheme, or worked multi-outlet / PRV numeric example is published.** |
| **`REF-VER-04`** | `DEC-06` | Smooth-pipe Hazen-Williams `C` table for riser equivalent length | **`MISMATCH_FOUND`** | `FQHelp` Section 6.4 *Appendix C: Hazen-Williams C Values* (lines 24742–24796, p. 593) provides the **exact 15-row reference table** (table below). `src/core/hydraulics_models.cpp:19-33` uses a **different 13-row table** differing by up to **`-2.2` in `C`** (`80 mm`: `145.0` vs `147.2`), and unit tests hardcode the app's own incorrect values. |
| **`REF-VER-05`** | `DEC-07` | Provisional factory defaults: `1.5 m/s` max velocity (zone & mainline), `20` max velocity iterations | **`MISMATCH_FOUND`** | `FQHelp` Fig 5-117 (`page_0574_fig_01.png`) and Fig 5-119 (`page_0576_fig_01.jpg`) show: **Max zone velocity = `2 m/s`** (App: `1.5 m/s` — **mismatch**), **Max mainline velocity = `1.5 m/s`** (App: `1.5 m/s` — **match**), **Max. for Velocity iterations = `1000`** (App: `20` — **mismatch**; `20` in FQHelp line 23226 is the text default for *Maximum Contours for Interpolation*, not velocity iterations!), **Mainline analysis factor = `0.001`** (App: `0.001` — **match**), **D.E.M. Grid size = `100`** in screenshot (`0` auto in text p. 555; App: `0.0`), **Max. contours for interpolation = `100`** in screenshot (`20` in text p. 555; App: `20`). |
| **`REF-VER-06`** | `DEC-09` | Under-pressurized inline PRV passive loss + clamping + warning | **`NOT_VERIFIED`** *(qualitative partial match)* | `FQHelp` lines 4088–4105 (p. 63) confirms PRVs require a minimum pressure threshold determined by the headloss equation and *"will not work as designed"* below it. **No explicit clamping equation or worked under-pressurized numeric output is published.** |

### 4.2 Exact `REF-VER-04` Smooth-Pipe Hazen-Williams `C` Table Comparison

Source: `FQHelp/full_text.md` lines 24748–24796 (Section 6.4, p. 593) vs `src/core/hydraulics_models.cpp:19-33` (and `tests/core/test_hydraulics_models.cpp:73-88`).

| Diameter (mm) | Ref Inches | Ref `C` (FQHelp App. C) | App `C` (`hydraulics_models.cpp`) | Delta (`App - Ref`) |
|---|---|---|---|---|
| 13 | ½ | **137.2** | 137.2 | `0.0` (match) |
| 16 | — | **137.8** | *(omitted; interp ≈ 137.97)* | `+0.17` |
| 19 | ¾ | **138.8** | *(omitted; interp ≈ 138.74; app uses `20 -> 139.0`)* | `-0.06` |
| 25 | 1 | **140.0** | 140.0 | `0.0` (match) |
| 32 | 1¼ | **141.2** | 141.0 | **`-0.2`** |
| 40 | 1½ | **143.0** | 142.0 | **`-1.0`** |
| 50 | 2 | **144.4** | 143.0 | **`-1.4`** |
| 65 | 2½ | **146.0** | 144.0 | **`-2.0`** |
| 80 | 3 | **147.2** | 145.0 | **`-2.2`** |
| 100 | 4 | **148.0** | 146.0 | **`-2.0`** |
| 125 | 5 | **148.6** | *(omitted; interp = 146.75)* | **`-1.85`** |
| 155 | 6 | **149.0** | *(omitted; app uses `150 -> 147.5`, interp ≈ 147.6)* | **`-1.40`** |
| 190 | 8 | **149.3** | *(omitted; app uses `200 -> 148.5`, interp ≈ 148.3)* | **`-1.00`** |
| 225 | 9 | **149.5** | *(omitted; interp = 148.9)* | **`-0.60`** |
| 300 | 12 | **150.0** | 150.0 | `0.0` (match) |

### 4.3 Worked Reference Outputs Found in `IRRICAD_Standalone_Tutorials`

These screenshots document worked outputs from the original reference software (with its original proprietary component database — **not** present in `C:\IrrigationApp`):

- **AT-01 Tutorial (`page_0016_fig_01.png` Fig 4-2, `page_0016_fig_02.png` Fig 4-3, `page_0017_fig_01.png` Fig 4-4):**
  - Sprinkler: `4.9 mm` nozzle (Tutorials line 861), pipe length **`329.5 ft`** (`0.75" PV2`, `7.5 US gpm`, `Max. Vel 3.5 ft/s`, headloss **`9.58 psi`**) — differs from `ACCEPTANCE_TESTS.md` synthetic fixture (`50 ft + 50 ft`, `Lawn Pop-Up + 16/9`).
  - Zone Summary: `Zone Head (D/S) = 54.77 psi`, `Zone Head (U/S) = 56.89 psi`, `Valve Headloss = 2.12 psi`, `Total Zone Flow = 7.46 US gpm`, `Actual Flow = 427.08 US gph`, `Actual Pressure = 45.19 psi` (`54.77 - 9.58 = 45.19`).
  - Allowable Flow: `425.17`–`469.93 US gph` (**`9.52%`** = `(469.93 - 425.17) / 469.93`).
  - Allowable Pressure: `44.77`–`55.07 psi` (**`18.70%`** = `(55.07 - 44.77) / 55.07`).
  - System Duty Report: `Supply no. 1`, Duty `1`, On `1:0:0`, Off `1:1:0`, Pressure **`58.32 psi`**, Flow **`7.46 US gpm`**.
- **AT-02 Tutorial (`page_0023_fig_01.png` Fig 4-10):**
  - `1" (25mm) Electric Valve`, `Zone Head (D/S) = 27.80 psi`, `Zone Head (U/S) = 28.53 psi`, `Valve Headloss = 0.72 psi`, `Total Zone Flow = 1.83 US gpm`.
  - Allowable Flow: `26.09`–`28.83 US gph` (**`9.52%`**).
  - Allowable Pressure: `26.64`–`30.27 psi` (**`11.99%`** = `(30.27 - 26.64) / 30.27`).
  - Actual Flow: `26.30 US gph` (`0.01%`), Actual Pressure: `26.92 psi` (`0.01%`).

**Additional Formula Discrepancy Discovered (`Outlet Variation %`):**  
Both reference screenshots compute `Outlet Variation (%)` as **`(Max − Min) / Max × 100`** (confirmed on 4 independent figures: `9.52%`, `18.70%`, `9.52%`, `11.99%`). By contrast, `src/core/hydraulic_engine.cpp:2324-2330`, `tests/core/test_catalog_m2.cpp:361, 376`, and `tests/acceptance/test_catalog_m2_acceptance.cpp:98` compute **`(Max − Min) / Nominal × 100`**. Because `ACCEPTANCE_TESTS.md` uses wide bands (`15.2% ± 0.2%`, `12.8% ± 0.9%`), this discrepancy is not flagged by the current test suite.

**Overall Reference Numerical Parity Verdict:** **`NOT_VERIFIED`** for `REF-VER-01`, `REF-VER-02`, `REF-VER-03`, `REF-VER-06`, and AT-01/AT-02 worked outputs (missing reference DB & unpublished equations); **`MISMATCH_FOUND`** for `REF-VER-04` (smooth-pipe `C` table), `REF-VER-05` (zone velocity `1.5` vs `2 m/s` and max velocity iterations `20` vs `1000`), and `Outlet Variation (%)` denominator (`Nominal` vs `Max`).


---

## Stage B Post-Remediation Update (2026-12-19)

- **Build (`C:\IrrigationApp\build`, Debug, MSVC 19.44 x64, `/W4 /permissive-`):** 0 errors, 0 compiler warnings.
- **CTest (`QT_QPA_PLATFORM=offscreen`):** **`3/3` suites, `262/262` passed (`7.19 s`):**
  - `core_tests`: **142 passed, 0 failed** (`0.33 s`) — includes real binary DWG R2000 & ASCII MIF/MID round-trips and M11 arithmetic labels.
  - `acceptance_tests`: **106 passed, 0 failed** (`0.98 s`) — adds `AC-M10-DWG` (3 external-CAD binary `.dwg` fixtures + individual unsupported-entity `Warning` diagnostics), `AC-M11-ARITH`, `AC-M12-NZASM`, and `REF-VER-01..06 & REF-VAR-01`.
  - `ui_shell_tests`: **14 passed, 0 failed** (`5.85 s`) — verifies updated `REF-VER-05` defaults (`2.0 / 1.5 / 1000 / 0.001`).
- **`REF-VER` Status:** `REF-VER-04` 15-row table fixed; `REF-VER-05` defaults aligned (`project.hpp` + `persistence.cpp`). `REF-VER-01/02/03/04 (riser loss)/05 (tie-break)/06 (DES 602 conflict)` and `REF-VAR-01` (`Outlet Variation %`) remain **`NOT_VERIFIED`** pending original reference software runs (see [`REF_VER_WORKSHEET.md`](REF_VER_WORKSHEET.md)).
