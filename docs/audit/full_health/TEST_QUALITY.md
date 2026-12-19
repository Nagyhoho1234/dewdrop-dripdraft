# Agent C — Test Quality Audit (`TEST_QUALITY.md`)

- **Scope**: `C:\IrrigationApp\tests\core\`, `C:\IrrigationApp\tests\acceptance\`, `C:\IrrigationApp\tests\ui\`, `C:\IrrigationApp\tests\common\`, `C:\IrrigationApp\tests\PENDING_TESTS.md`
- **Method**: Direct primary-source inspection of test code, CMake definitions, and targeted cross-checks against `src\core` and `src\ui`. No claims from `PROGRESS.md` or prior audits were trusted.
- **Status Vocabulary**: `PASS` | `WARN` | `FAIL` | `BLOCKED` | `NOT_RUN` | `NOT_VERIFIED` | `OUT_OF_SCOPE`
- **Audit Date**: 2026-12-19

---

## 1. Test Suite Inventory & Framework Summary

| Suite / Dir | Files (`.cpp`) | Total LOC | Test Cases / Slots | Framework | Status |
|---|---:|---:|---:|---|---|
| `tests/core/` | 20 | 8,729 | 147 `TEST_CASE` | Custom `test_harness.hpp` | WARN |
| `tests/acceptance/` | 15 | 11,932 | 107 `TEST_CASE` | Custom `test_harness.hpp` | WARN |
| `tests/ui/` | 2 | 1,294 | 23 slots (14 + 9) | `Qt6::Test` (`QT_QPA_PLATFORM=offscreen`) | WARN |
| **Total** | **37** | **21,955** | **277** | — | **WARN** |

### Framework & Build-Configuration Observations
- **No skip/disable mechanism in `test_harness.hpp`** (`tests/common/test_harness.hpp:1-125`): Only `CHECK`, `REQUIRE`, `CHECK_EQ`, `CHECK_NEAR` exist. A `Select-String` scan across all 37 `.cpp` files found **0** `QSKIP`, **0** disabled/blacklisted tests, and **0** commented-out `TEST_CASE`s.
- **Globbed test sources**: `tests/core/CMakeLists.txt:1-3` and `tests/acceptance/CMakeLists.txt:1-4` use `file(GLOB ... CONFIGURE_DEPENDS *.cpp)`.
- **Stale test tracking doc**: `tests/PENDING_TESTS.md:3-119` still describes Milestones 1–10 only, calls `.dwg` a `NotImplemented` stub, lists `1.5 m/s` / `20` iterations as factory defaults, and states nozzle assemblies are disallowed — contradicting current M11–M13 code and tests. (Severity: **P3**, Status: **WARN**, Module: `tests/PENDING_TESTS.md`.)

---

## 2. Summary of Findings by Severity

| ID | Severity | Status | Owning Module / File | Summary |
|---|---|---|---|---|
| TQ-01 | P1 | FAIL | `tests/core/test_cad_import_export.cpp:248-253` | Corrupt DWG test string contains embedded `\x00`; implicit `std::string(const char*)` truncates it to 6 bytes (`"AC1027"`), so corrupt payload parsing is never exercised. |
| TQ-02 | P1 | FAIL | `tests/core`, `tests/acceptance`, `tests/ui` | Zero locale / decimal-comma (`LC_NUMERIC`) tests anywhere in the repository. |
| TQ-03 | P1 | FAIL | `tests/core/test_catalog_m2.cpp`, `tests/acceptance/test_catalog_m2_acceptance.cpp` | SQLite schema migration / rejection paths (`schema_version = 0`, `> 1`, missing `catalog_meta`) in `src/core/catalog_sqlite.cpp:898-902` have zero tests. |
| TQ-04 | P1 | FAIL | `tests/core/test_hydraulic_engine.cpp`, `tests/acceptance/test_hydraulics_m6_acceptance.cpp` | Out-of-TIN `runDesign` behavior, AT-01 split-vs-presplit equivalence, and AT-02b `L -> Z` re-run on an already-solved project are all untested. |
| TQ-05 | P1 | NOT_VERIFIED | `tests/ui/` | Native Win32 (`windows` platform plugin) interactive verification (DPI, OS `QPrintDialog`/`QFileDialog`, `UserToolsDialog`/`QProcess`, drag/drop, context menu, modal Cancel flows, real fonts) is `NOT_RUN`; all UI automation runs under `QT_QPA_PLATFORM=offscreen`. |
| TQ-06 | P2 | WARN | `tests/ui/test_ui_interactive.cpp:296-298` | Tautological assertions `cleanFields(...).itemsModified >= 0` and `orphan.removedCount >= 0`. |
| TQ-07 | P2 | WARN | `tests/ui/test_ui_interactive.cpp:259-263` | Conditional `if (copyBtn != nullptr)` silently passes if `reportCopyButton` is missing or renamed. |
| TQ-08 | P2 | WARN | `tests/ui/test_ui_shell.cpp:814-831`, `tests/ui/test_ui_interactive.cpp:173-210` | PDF/PNG/TIFF/WMF/EMF export/import tests verify only magic bytes, `size() > 100`, `16x16`, or `!img.isNull()` — no pixel or semantic rendering verification. |
| TQ-09 | P2 | WARN | `tests/acceptance/test_import_repair_m10_acceptance.cpp:283,523-549` | Stale test name `"and DWG stub"`; DWG and MIF round-trips only assert `detectedFormat` and `entitiesImported >= 1` with no entity geometry/attribute checks. |
| TQ-10 | P2 | WARN | `tests/core/test_cad_import_export.cpp:204,274` | Unclosed `std::ifstream ifs` locks `roundtrip.dwg` during `cleanupDir(dir)` on Windows, permanently leaving `%TEMP%\irr_cad_dwg_test\` behind (3 files). |
| TQ-11 | P2 | WARN | `tests/core/test_tapes_m13.cpp`, `tests/acceptance/test_tapes_m13_acceptance.cpp` | M13 gaps: downhill slope asserted only in comment (not tested), no negative/zero geometry or pressure error cases, no mixed tape+outlet zone test, and `Tape Factor` (`useIterationMethod == false`) is untested and unimplemented in `src/core`. |
| TQ-12 | P2 | WARN | `tests/acceptance/test_m11_m12_acceptance.cpp:17-63,192` | M11 misses division/chained-ops/negative-offset/overflow/locale edge cases; M12 uses non-strict `>=` for retail vs wholesale cost (`grandTotalCost >= grandTotalCost`) and skips >2-hop cycles. |
| TQ-13 | P2 | WARN | `tests/ui/test_ui_shell.cpp`, `tests/ui/test_ui_interactive.cpp` | AT-03b, AT-03c, and AT-03e have zero UI tests (only AT-03a and AT-03d are exercised via UI). Most M7–M10 dialogs are only constructed non-modally without accept/cancel/edit interaction. |
| TQ-14 | P2 | WARN | `tests/acceptance/test_hydraulics_m6_acceptance.cpp:315,487,1120,1133`, `tests/core/test_hydraulics_models.cpp:105`, `tests/core/test_hydraulic_engine.cpp:223`, `tests/acceptance/test_reports_m7_acceptance.cpp:608-619,986` | Self-referential expected values call production helpers (`computeValveHeadlossM`, `computeRiserHeadChangeM`, `computeHazenWilliamsHeadlossM`, `computeAllAreaSummaries`) rather than independent reference numbers. |
| TQ-15 | P3 | WARN | `tests/core/test_core_main.cpp:4-9` | Baseline stub test `"Baseline core project creation stub"` remains in `test_core`. |
| TQ-16 | P3 | WARN | `tests/core/test_cad_import_export.cpp:622` | Raster import unit test writes literal `"fake_png_bytes"` instead of a valid PNG. |
| TQ-17 | P3 | WARN | `tests/ui/test_ui_interactive.cpp:309-313` | Comment claims invalid `DesignParameters` spacing warning check, but test only asserts `dpDlg.designParameters().maxVelocityIterations == 1000`. |
| TQ-18 | P3 | WARN | `tests/acceptance/test_reports_m7_acceptance.cpp:263` | `checkColumnOrRowValue` falls back to scanning the entire row for a matching number when the target column header is not found. |
| TQ-19 | P3 | WARN | `tests/PENDING_TESTS.md:3-119` | Test tracking document is stale relative to M11–M13, DWG support, and current `DesignParameters` defaults. |

---

## 3. Detailed Findings

### 3.1 Trivial, Tautological, Silent-Skip & Weak Assertions

1. **TQ-01 — Truncated corrupt DWG payload (`FAIL`, P1)**
   - Evidence: `tests/core/test_cad_import_export.cpp:24-28,248-253`
     `writeTextFile(corruptPath, "AC1027\x00\x00invalid-binary-payload");`
     `writeTextFile` takes `const std::string&`, so the C-string literal is truncated at the first `\x00`. Only 6 bytes (`"AC1027"`) are written; `invalid-binary-payload` is never placed in the file.
   - Reproduction: Replace with `std::string("AC1027\x00\x00invalid-binary-payload", 30)` or inspect `std::filesystem::file_size(corruptPath)`.
   - Owning module: `tests/core/test_cad_import_export.cpp` (`cad_import_export` test suite).

2. **TQ-06 — Tautological `>= 0` checks (`WARN`, P2)**
   - Evidence: `tests/ui/test_ui_interactive.cpp:296-298`
     `QVERIFY(catMgr->cleanFields(catCopy).itemsModified >= 0);`
     `QVERIFY(orphan.removedCount >= 0);`
     Neither assertion can ever fail for non-negative counts, and no dirty field or orphan nozzle is inserted to verify actual behavior.
   - Reproduction: Code inspection; also execute `test_ui_interactive.exe`.
   - Owning module: `tests/ui/test_ui_interactive.cpp`.

3. **TQ-07 — Conditional assertion silently skips missing widget (`WARN`, P2)**
   - Evidence: `tests/ui/test_ui_interactive.cpp:259-263`
     `if (copyBtn != nullptr) { copyBtn->click(); QVERIFY(!QApplication::clipboard()->text().isEmpty()); }`
     If `reportCopyButton` is removed or renamed, the test passes silently.
   - Reproduction: Rename `reportCopyButton` in `ReportViewerDialog` (conceptual); code inspection confirms no `QVERIFY(copyBtn != nullptr)`.
   - Owning module: `tests/ui/test_ui_interactive.cpp`.

4. **TQ-08 — Magic-byte / non-null-only PDF, PNG, TIFF, WMF, EMF checks (`WARN`, P2)**
   - Evidence:
     - `tests/ui/test_ui_shell.cpp:814-831`: Checks `pdfFile.size() > 100` and `pdfHead.startsWith("%PDF-")`; checks `pngFile.size() > 100` and `pngHead == "\x89PNG\r\n\x1a\n"`. No PDF page/text/vector parsing or PNG pixel check.
     - `tests/ui/test_ui_interactive.cpp:173-180`: `sample.tif`, `sample.pcx`, `sample.wmf` (~1 KB synthetic fixtures) only verify `!img.isNull()` and `16x16` dimensions — no pixel values checked.
     - `tests/ui/test_ui_interactive.cpp:208-210`: Re-loaded exported `out.tif`, `out.wmf`, `out.emf` only verify `!img.isNull()` — not even dimensions or presence of the drawn rectangle.
   - Reproduction: Inspect cited lines; a blank white image or empty valid PDF passes.
   - Owning module: `tests/ui/test_ui_shell.cpp`, `tests/ui/test_ui_interactive.cpp`, `src/ui/raster_codec.cpp`.

5. **TQ-09 — Weak DWG/MIF acceptance assertions & stale title (`WARN`, P2)**
   - Evidence: `tests/acceptance/test_import_repair_m10_acceptance.cpp:283,523-549`
     Title reads `"AC-M10-DXF: Feet round-trip, geometry conversion, and DWG stub"`. DWG re-import (lines 523–537) and MIF re-import (lines 540–548) check only `detectedFormat` and `entitiesImported >= 1` — no coordinate, layer, text, or entity-type verification. (Core test `test_cad_import_export.cpp:216-245` checks Text/Circle/Arc/Polyline/Symbol, but still omits Contour, Pipe, SingleLine coordinates, and layers.)
   - Owning module: `tests/acceptance/test_import_repair_m10_acceptance.cpp`.

6. **TQ-15 — Residual baseline stub test (`WARN`, P3)**
   - Evidence: `tests/core/test_core_main.cpp:4-9` (`TEST_CASE("Baseline core project creation stub")`). Redundant construction-only check of `Project::createNew`.
   - Owning module: `tests/core/test_core_main.cpp`.

7. **TQ-16 — Fake PNG payload in core raster import test (`WARN`, P3)**
   - Evidence: `tests/core/test_cad_import_export.cpp:622`: `writeTextFile(imgPath, "fake_png_bytes");`. Validates metadata/path logic only, not image decoding.
   - Owning module: `tests/core/test_cad_import_export.cpp`.

8. **TQ-17 — Misleading comment / untested dialog validation (`WARN`, P3)**
   - Evidence: `tests/ui/test_ui_interactive.cpp:309-313` comments `"// Non-empty project with invalid DesignParameters spacing warning check"` but only executes `QVERIFY(dpDlg.designParameters().maxVelocityIterations == 1000);`.
   - Owning module: `tests/ui/test_ui_interactive.cpp`.

9. **TQ-18 — Row-wide numeric fallback weakens column verification (`WARN`, P3)**
   - Evidence: `tests/acceptance/test_reports_m7_acceptance.cpp:263` (`if` column missing, falls back to `hasNumberNear(joinRow(row), expected, tol)`).
   - Owning module: `tests/acceptance/test_reports_m7_acceptance.cpp`.

10. **TQ-10 — Unclosed `std::ifstream` causes Windows temp-dir leak (`WARN`, P2)**
    - Evidence: `tests/core/test_cad_import_export.cpp:204,274`. `std::ifstream ifs(dwgOut, std::ios::binary);` remains open in scope when `cleanupDir(dir)` calls `std::filesystem::remove_all(dir, ec)`. Confirmed at runtime: `%TEMP%\irr_cad_dwg_test\` persists after every `test_core.exe` run containing `roundtrip.dwg`, `roundtrip.mid`, and `roundtrip.mif`.
    - Reproduction: Run `test_core.exe` and inspect `C:\Users\de8xh\AppData\Local\Temp\irr_cad_dwg_test\`.
    - Owning module: `tests/core/test_cad_import_export.cpp`.

### 3.2 Circular / Self-Referential Expected Values

- **TQ-14 (`WARN`, P2)**: Multiple hydraulic and report assertions compute their "expected" value by invoking production functions directly rather than independent reference values or closed-form constants:
  - `tests/acceptance/test_hydraulics_m6_acceptance.cpp:315`: `computeValveHeadlossM(...)` used to verify `zone.valveHeadlossM`.
  - `tests/acceptance/test_hydraulics_m6_acceptance.cpp:487`: `computeRiserHeadChangeM(qM3s, *riserCat)` used to verify `oRes->riserHeadChangeM`.
  - `tests/acceptance/test_hydraulics_m6_acceptance.cpp:1120`: `computeHazenWilliamsHeadlossM(...)` used to verify `computeRiserHeadChangeM`.
  - `tests/acceptance/test_hydraulics_m6_acceptance.cpp:1133`: `computeValveHeadlossM(...)` used to verify `evaluateInlinePrv`.
  - `tests/core/test_hydraulics_models.cpp:105`: `computeHazenWilliamsHeadlossM(...)` used to verify `computeRiserHeadChangeM`.
  - `tests/core/test_hydraulic_engine.cpp:223`: `computeValveHeadlossM(...)` used to verify `zone.valveHeadlossM`.
  - `tests/acceptance/test_reports_m7_acceptance.cpp:608-619,986`: Compares report cells directly against `runDesign` outputs and `areas->computeAllAreaSummaries(project)`.
  - `tests/core/test_hydraulic_reports.cpp:400-430`: Compares formatted cell strings against `z` fields from `runDesign`.
  - *Note*: `tests/acceptance/test_ref_ver_verification.cpp:25-142` honestly marks `REF-VER-01..06` as `NOT_VERIFIED` against the reference software and checks stored analytical formulas.

---

## 4. Required Edge-Case & Acceptance-Path Coverage Matrix

| Area | Requirement / Edge Case | Evidence | Status | Severity |
|---|---|---|---|---|
| **SQLite migrations** | `v0 -> v1`, `schema_version = 0`, `> kCurrentCatalogSchemaVersion`, missing `catalog_meta` | `src/core/catalog_sqlite.cpp:866,876,898-902` has rejection code; zero tests in `test_catalog_m2.cpp` or `test_catalog_m2_acceptance.cpp` (only corrupt non-SQLite bytes tested at `test_catalog_m2.cpp:245-252`). | FAIL | P1 |
| **Out-of-TIN `runDesign`** | Running full hydraulic design when network nodes lie outside TIN domain | Tested only in `test_terrain_and_areas.cpp:205-275` (`interpolateProjectNodeElevations`, `computePipeLength3D`). Zero `runDesign` tests with out-of-TIN nodes in `test_hydraulic_engine.cpp` or `test_hydraulics_m6_acceptance.cpp`. | FAIL | P1 |
| **AT-01 split vs pre-split** | Equivalence of `runDesign` results when pipe is split by inline valve placement vs pre-split fixture | `AC-M4-AT01` (`test_network_m4_acceptance.cpp:356-480`) splits pipe without running `runDesign`; `AC-M6-AT01` (`test_hydraulics_m6_acceptance.cpp:215-370`) uses pre-split fixture only. No equivalence assertion exists. | FAIL | P1 |
| **AT-02b `L -> Z` re-run** | Switching an already-solved `ZonePipeType::L` project to `Z` and re-running `runDesign` | `AC-M6-AT02` (`test_hydraulics_m6_acceptance.cpp:515-520`) runs fresh `L` and fresh `Z` projects separately; never tests mutation + re-run state reset. | FAIL | P1 |
| **AT-03a UI path** | Unconnected outlet pause/mark/clear/continue in UI | Covered under offscreen in `test_ui_shell.cpp:500-514`. | PASS | — |
| **AT-03b UI path** | Unconnected control valve blocking dialog/diagnostic in UI | Headless only (`test_hydraulics_m6_acceptance.cpp:575`); no test in `tests/ui/`. | FAIL | P2 |
| **AT-03c UI path** | Direct outlet-to-WS blocking error in UI | Headless only (`test_hydraulics_m6_acceptance.cpp:604`); no test in `tests/ui/`. | FAIL | P2 |
| **AT-03d UI path** | Deleting CV between Mainline/Zone blocked in UI | Covered under offscreen in `test_ui_shell.cpp:383-394`. | PASS | — |
| **AT-03e UI path** | Water supply flow exceeded warning in UI | Headless only (`test_hydraulics_m6_acceptance.cpp:619`); no test in `tests/ui/`. | FAIL | P2 |
| **DWG entity fidelity & corrupt DWG** | Round-trip of all entity types/layers/coords & corrupt binary DWG payload | Corrupt DWG payload truncated to 6 bytes (`test_cad_import_export.cpp:249`); acceptance test checks only `entitiesImported >= 1` (`test_import_repair_m10_acceptance.cpp:523-537`). Core test misses Contour/Pipe/Line coordinates & layers. | FAIL | P1 |
| **M13 tape — negative/boundary** | Negative length, negative/zero inlet pressure, zero emitter spacing, non-positive `K`, empty vertices | `test_tapes_m13.cpp:48-130` tests only `Q=0`/`spacing=0` in `computeTapeNominalSdrLphPer100m`, `maxIter=0` (DES-557), low inlet 8m warning, Kd=2.5, assembly flag, and DES-499. | WARN | P2 |
| **M13 tape — slope** | Uphill AND downhill slope effect on tail pressure | `test_tapes_m13.cpp:69-75` comment mentions downhill, but only `uphill` vs `flat40` is actually tested. | WARN | P2 |
| **M13 tape — DES-499 & DES-557** | Tape directly on ControlValve (`DES-499`) and non-convergence (`DES-557`) | Both covered in `test_tapes_m13.cpp:78-83,108-129`. | PASS | — |
| **M13 tape — Tape Factor** | `useIterationMethod == false` legacy Tape Factor path | Zero tests in `tests/`. `Select-String` across `src/core/` and `include/irrigation/contracts/` confirms **no Tape Factor implementation exists** (only comment on `catalog.hpp:129`). | FAIL | P2 |
| **M13 tape — mixed zone** | Zone containing both `TapeEntity` and `OutletEntity` | Zero tests in `test_tapes_m13.cpp` or `test_tapes_m13_acceptance.cpp` (only homogeneous tape zones tested). | WARN | P2 |
| **M11 arithmetic edge cases** | Addition/subtraction, rounding, US units, unknown/non-numeric/malformed tokens | Covered in `test_m11_m12_acceptance.cpp:17-63`. Missing: negative offset edge cases, chained expressions, overflow/huge numbers, decimal-comma locale, and `#LENGTH/2#`. | WARN | P2 |
| **M12 nozzle assembly cycles & pricing** | Self/mutual cycles, empty, qty<=0, Y/A/X BOM expansion, wholesale vs retail pricing | Covered in `test_m11_m12_acceptance.cpp:65-211`. **Defect**: line 192 asserts `bomRetail >= bomWholesale` (non-strict `>=` instead of `>`). Missing: 3-hop cycle, nested assembly pricing recalculation. | WARN | P2 |
| **Locale (`LC_NUMERIC` / comma decimal)** | Formatting/parsing numbers under decimal-comma locales (e.g., `de_DE`) | Zero occurrences of `setlocale` or `LC_NUMERIC` in `tests/`. | FAIL | P1 |
| **Raster / PDF / WMF / EMF semantic checks** | Valid rendered geometry, pixel diff, PDF text/vectors, non-blank output | Magic bytes / `size() > 100` / `!isNull()` only (`test_ui_shell.cpp:814-831`, `test_ui_interactive.cpp:173-210`). | WARN | P2 |
| **M7–M10 dialog interactivity** | Accept/Cancel/validation/edit flows across dialogs | Mostly non-modal constructor + getter smoke checks (`test_ui_shell.cpp:563-597,685-720,833-849,929-942`). | WARN | P2 |

---

## 5. Qt `offscreen` vs Native Win32 (`windows` Plugin) Verification Gap

All automated UI tests run with `QT_QPA_PLATFORM=offscreen` (`tests/ui/CMakeLists.txt:67,103`). The following desktop behaviors are **`NOT_VERIFIED` / `NOT_RUN`** on the native `windows` platform plugin:

- **High-DPI / multi-monitor scaling** (`devicePixelRatio` rendering, icon crispness, viewport hit-testing).
- **OS Print Dialog & physical/PDF printer driver** (`QPrintDialog` invoked in `src/ui/design_dialogs.cpp:1064`, `fittings_bom_dialogs.cpp:1500`, `main_window.cpp:4219`).
- **Native OS File Dialogs** (`QFileDialog` across `catalog_editor_window.cpp`, `design_dialogs.cpp`, `fittings_bom_dialogs.cpp`, `main_window.cpp`, `plot_dialogs.cpp`).
- **User Tools external process launch** (`UserToolsDialog` and `QProcess::startDetached` at `src/ui/main_window.cpp:4803-4832`).
- **Interactive mouse drag, rubber-band, pan, context menus, modal Cancel flows, and unsaved-changes `QMessageBox` prompts** (only click/wheel/Move-dialog-accept are driven in `test_ui_interactive.cpp`).
- **Window Z-order / `raise()` / `propagateSizeHints()`** (explicitly unsupported by `offscreen` plugin per `QWARN` logs).
- **Font metrics & text clipping** (`offscreen` emits `QFontDatabase: Cannot find font directory .../lib/fonts`).
