# Audit D — Categorized Test Quality & Coverage Gaps

**Audit Date:** 2026-12-19  
**Auditor:** Audit Agent D (Read-Only Test & Acceptance Audit)  
**Repository:** `C:\IrrigationApp`  
**Companion Report:** [`TEST_RESULTS.md`](TEST_RESULTS.md)

---

## 1. Severity Summary

| Category | Count of Notable Gaps | Highest Severity |
|---|---|---|
| Weak / trivial / stub / construction-only tests | 8 groups (incl. 18 UI dialogs) | **High** |
| Circular / self-referential assertions | 9 instances | **High** |
| Hardcoded expected values lacking derivation / contradicting reference | 5 instances | **Critical** (`REF-VER-04`, `REF-VER-05`, Variation `%`) |
| Missing negative, boundary, unit-conversion, round-trip & error-path tests | 12 areas | **High** |
| Missing real binary DWG / external CAD / raster fixtures | 3 areas | **Medium** |
| Deferred / excluded features (arithmetic labels, nozzle assemblies, driplines) | 3 areas | **Low–Medium** (intentional MVP exclusions, partial guard coverage) |
| Missing UI automation & visual rendering tests | Full interactive layer | **High** |
| Unverified / mismatched reference outputs (`REF-VER-01`–`06`) | 6 items (2 mismatches, 4 not verified) | **Critical** |

---

## 2. Weak, Trivial, Construction-Only & Stub Tests

1. **Leftover stub test:** `tests/core/test_core_main.cpp:4-9` (`"Baseline core project creation stub"`) only checks `layers.size() == 16`, `entities.empty()`, and `units.preset == Metric`. Redundant with `AC-LAYER-001` and `test_units_and_model.cpp`.
2. **18 UI dialogs are only constructed and spot-checked for 1 getter** in `tests/ui/test_ui_shell.cpp` — none are shown, executed, clicked, or checked for signal/slot behavior:
   - M7 (`lines 560-590`): `DesignParametersDialog`, `ZoneRunTimesDialog` (only static `parseRunTime("1:30")`), `ViewErrorsDialog` (`visibleRowCount() >= 1`), `ReportSettingsDialog`, `ReportViewerDialog` (`!currentHtml().isEmpty()`).
   - M8 (`lines 684-713`): `ShowFittingsDialog`, `BatchChangeFittingsDialog`, `PipeFittingMatchDialog`, `SupplierMultipliersDialog`, `CostingReportOptionsDialog`, `BomReportViewerDialog`.
   - M9 (`lines 826-841`): `LabelSettingsDialog`, `PlotTemplateEditorDialog`, `PlotLayoutDialog`, `PrintExportDialog`.
   - M10 (`lines 920-932`): `ImportExportSettingsDialog`, `ScaleImageDialog`, `RepairSummaryDialog`, `UserToolsDialog`.
3. **Unchecked return contents on disk repair:** `tests/ui/test_ui_shell.cpp:912` calls `window.repairProjectFileOnDisk(projPath)` and only checks `QVERIFY(diskRep.has_value())` — never verifies repair counts or on-disk file mutations.
4. **Magic-byte-only PDF & PNG export checks:** `tests/ui/test_ui_shell.cpp:809-824` only checks `%PDF-` / `\x89PNG\r\n\x1a\n` and `size() > 100`. It does **not** verify rendered pixels, paper dimensions, scale accuracy, title-block text, legend content, `"DRAFT"` watermark, or file stamp.
5. **Conflated non-convergence assertion:** `tests/acceptance/test_hydraulics_m6_acceptance.cpp:948-952` (`AC-M6-AT04b`) passes `maxVelocityIterations = 0` and checks `!nonConvRes.ok() || !nonConvRes.value->converged`. Because `hydraulic_engine.cpp:1099` rejects `<= 0` upfront as invalid input, this test does **not** exercise genuine iterative non-convergence (only `test_hydraulic_engine.cpp` with `maxVelocityIterations = 1` does).
6. **Weak MIF import assertions:** `tests/core/test_cad_import_export.cpp:437` asserts only `entitiesImported == 4` without checking entity types, coordinates, or `.mid` attributes. (`AC-M10-SHP-CSV` checks MIF geometry, but still skips `.mid` attribute parsing.)
7. **Shallow BOM export & Junction BOM checks:**
   - `tests/acceptance/test_fittings_bom_m8_acceptance.cpp:417` checks `JunctionBom` only for `!sections.empty()` and `!items.empty()`, without checking per-junction rows, coordinates, or selected fitting IDs.
   - `tests/acceptance/test_fittings_bom_m8_acceptance.cpp:990-1005` checks 6-format BOM export using trivial character checks (`find('<')`, `find("{\\rtf")`, `find(',')`, `find('\t')`) rather than XML well-formedness, CSV quoting/column count, TSV tab counts, or RTF brace balance.
8. **Unused test dependency / minor structural gaps:**
   - `tests/acceptance/test_network_m4_acceptance.cpp:153` instantiates `snapEngine` inside `runAt02Scenario` but **never calls it** — midpoint splitting is tested using hardcoded `{3.5, 1.75}` rather than exercising `ISnapEngine::findSnap(Midpoint)`.
   - `tests/acceptance/test_reports_m7_acceptance.cpp:493, 1254` checks RTF only for prefix `{\rtf1` and trailing `}` (no brace balance check, unlike `test_hydraulic_reports.cpp`).

---

## 3. Circular / Self-Referential Assertions

Tests below derive their expected values by invoking the **same production functions or outputs under test**, meaning bugs in those functions would silently pass:

| File & Location | Production Symbol Reused as Expected Oracle | Impact |
|---|---|---|
| `tests/core/test_hydraulic_reports.cpp:400, 425, 541, 569, 653, 664` | `convertFlow`, `convertPressure`, `ZoneDesignSummary` fields | Report formatting tests cannot catch errors in unit conversions or hydraulic outputs. |
| `tests/acceptance/test_reports_m7_acceptance.cpp:563, 608, 696, 762, 1095` | `core::convertFlow`, `core::convertPressure` via `formatFlowInProjectUnits` / `formatPressureInProjectUnits`, plus `design.zones[0]` | Ignores independent SI constants already defined in `fixture_builders.hpp`. |
| `tests/acceptance/test_reports_m7_acceptance.cpp:1209` | `mz.worstNormalizedDeviation` | Checks formatted `DesignSummary` deviation against the engine's own struct field with wide `0.05` tol, plus `containsInsensitive(rowText, "mixed limits")` instead of column-level checks. |
| `tests/acceptance/test_reports_m7_acceptance.cpp:986` | `areas->computeAllAreaSummaries(project)` | `AC-M7-WATER` checks `WaterRequirements` report cells against the production area engine rather than independent literals (`33.33 m²`, `66.67 m²`). |
| `tests/acceptance/test_hydraulics_m6_acceptance.cpp:312, 484` | `computeValveHeadlossM()`, `computeRiserHeadChangeM()` | Valve loss and riser head change in `AC-M6-AT01`/`AT02` are verified against the production helpers themselves. |
| `tests/core/test_hydraulics_models.cpp:98` | `computeHazenWilliamsHeadlossM()` | Riser head change test derives expected friction loss from the function under test. |
| `tests/core/test_network_layout.cpp:140` | `computeSingleOutletIntensityMmh()` | Coupling test checks `intensityMmh` against the production helper. |
| `tests/acceptance/test_network_m4_acceptance.cpp:261, 456, 868` | `evaluateOutletFromPressure()` | Computes `expectedTotalFlowLs` and Autohead `radiusM` using production coupling code. |
| `tests/acceptance/test_labeling_plot_m9_acceptance.cpp:223, 227` | `roundToStep()` | Verifies `#LENGTH;0.5#` and `#ROLLS;1#` outputs against `roundToStep()` itself. |
| `tests/acceptance/test_fittings_bom_m8_acceptance.cpp:392` | `computePipeTakeoff()` | `AC-M8-AT02` derives expected BOM pipe `quantity` and `rolls` from the production takeoff calculator. |

---

## 4. Hardcoded Expected Values Lacking Derivation or Contradicting Reference

1. **`tests/core/test_hydraulics_models.cpp:73-88` & `tests/acceptance/test_hydraulics_m6_acceptance.cpp:1093-1101` (`REF-VER-04`):** Hardcode `kSmoothPipeRoughnessTable` values (`40→142.0`, `50→143.0`, `65→144.0`, `80→145.0`, `100→146.0`, `150→147.5`, `200→148.5`, `250→149.3`) with no citation — **contradicting** `FQHelp` Appendix C p. 593 (`40→143.0`, `50→144.4`, `65→146.0`, `80→147.2`, `100→148.0`, `155→149.0`, `190→149.3`, `225→149.5`; delta up to `-2.2`).
2. **`tests/acceptance/test_hydraulics_m6_acceptance.cpp:844-846` (`REF-VER-05`):** Asserts `maxZonePipeVelocityMs = 1.5` and `maxVelocityIterations = 20` — **contradicting** `FQHelp` Fig 5-117 (`2 m/s` zone velocity) and Fig 5-119 (`1000` Max. for Velocity).
3. **`tests/core/test_catalog_m2.cpp:361, 376` & `tests/acceptance/test_catalog_m2_acceptance.cpp:98` (Variation `%` formula):** Hardcode `(max - min) / nom * 100` — **contradicting** both reference Tutorial screenshots (`page_0016_fig_01.png` `18.70%` and `page_0023_fig_01.png` `11.99%`), which compute `(max - min) / max * 100`.
4. **`tests/core/test_cad_import_export.cpp:64-79` & `tests/acceptance/test_import_repair_m10_acceptance.cpp:678-698`:** Hardcode UTM easting/northing coordinates for London, Sydney, and Philadelphia with `1.0–2.0 m` tolerances and no cited external geodetic source.
5. **Overly loose report & variation tolerances:**
   - `tests/acceptance/test_hydraulics_m6_acceptance.cpp:494`: accepts `0.01% <= actualVariationPct <= 0.50%` (50× band).
   - `tests/acceptance/test_reports_m7_acceptance.cpp:32-37`: `kPressureFormatTol = 0.15`, `kPercentFormatTol = 0.25`, `kAreaFormatTol = 0.2`, `kPrecipFormatTol = 0.25` — far wider than 2-decimal display precision (`±0.005`), capable of masking rounding or unit-conversion bugs.
6. **Non-canonical fixture detail:** `tests/core/test_hydraulic_reports.cpp:188` (`buildAt01`) sets `arcDeg = 90.0` (instead of `360.0` per AT-01).

---

## 5. Missing Negative, Boundary, Unit-Conversion, Round-Trip & Error-Path Tests

1. **Hydraulic Engine (`hydraulic_engine.cpp`):**
   - Continuous-pipe + inline-CV split vs pre-split AT-01 exact hydraulic equivalence (explicitly required by `ACCEPTANCE_TESTS.md` §2.2 note).
   - Switching an already-designed `AT-02` (`L`) project to `Z` (`AT-02b`) and re-running `Design`.
   - Hydraulic node **outside** the constrained Delaunay/TIN domain during `runDesign()` (verify warning propagation and non-clamping end-to-end).
   - Negative, zero, or `NaN` water supply head / flow; zero-flow zone (`PC` outlets with `flowLh = 0`).
   - Extreme slope / elevation drop causing negative outlet pressure.
   - Missing catalog IDs (dangling valve, nozzle, riser, or pipe reference) during `runDesign()`.
   - `PRV` with `setPressure <= 0` or upstream head `< headloss` (clamping above zero).
   - Loop containing `> 5` pumps or pump+PRV inside `runDesign()` (tested only in validator).
   - Velocity sizing when **no** catalog pipe satisfies `maxVelocityMs` during end-to-end `runDesign()`.
   - Deterministic 3-tier pipe tie-breaking end-to-end through `runDesign()` with shuffled `catalog.pipes` order.
   - Persistence round-trip checking `DesignSummary` / `SystemDuty` report reproduction *without* re-running `Design` after reload.
2. **SQLite Catalog & Schema Migrations (`catalog_sqlite.cpp`):**
   - No upgrade/migration test from an older schema version to v1.
   - No `UnsupportedSchemaVersion` test on SQLite `.irrcat` with `schema_version > 1`.
   - No legacy SQLite table missing `price_basis` column default test.
3. **JSON Persistence & Error Paths (`persistence.cpp`, `project_service.cpp`):**
   - No `price_basis` invalid JSON type test (`null`, number, boolean).
   - No atomic rollback / I/O failure / corrupted-file-mid-read tests.
   - Duplicated string-stripping helper `stripJsonProperty` across `test_catalog_m2_acceptance.cpp` and `test_fittings_bom_m8_acceptance.cpp` (should be shared or use a JSON parser).
4. **Unit Conversions (`units.cpp`):**
   - `PaperUnit` (`Millimeter` ↔ `Inch`) conversion not tested.
   - No `0`, negative, very large, `NaN`, or `Inf` boundary tests on `convertLength` / `convertPressure` / `convertFlow` / etc.
   - `AC-UNIT-002` omits `KgPerCm2`, `Atm`, `Bar`, `ImperialGpm`, `ImperialGph`, `AcreFeet` (only covered in `test_units_and_model.cpp`).
5. **CAD / GIS / Raster Import Negative & Error Paths (`cad_import_export.cpp`):**
   - No malformed/truncated DXF, corrupted SHP (bad magic `!= 9994`, truncated header, missing/mismatched `.dbf`), bad CSV (non-numeric rows, inconsistent columns, empty file), or MIF missing `.mid`.
   - No test for opening `.irrproj` with a **missing/moved** external referenced raster file.
6. **Fitting Selection & BOM (`fitting_selection.cpp`, `bom_costing.cpp`):**
   - `AC-M8-AT02` does not verify exact selected fitting IDs at AT-02's 4 corners, midpoint tee, and valve adapters.
   - No negative tests for `computePipeTakeoff()` (`wholesaleCost < 0`, `extraAllowancePct < 0`, `rollLengthM < 0`, `roundingM < 0`) or missing catalog item IDs during BOM generation.
7. **Labeling & Plotting (`labeling.cpp`, `plotting.cpp`):**
   - Missing tests for `#FLUSHID#`, `#HY_MAX_F#`, `#HY_MIN_F#`, `#HY_MAX_HL#`, `#HY_MIN_HL#`, US-unit label output (`ft`, `in`, `psi`, `US gpm`, `ft/s`), dangling catalog refs, and zero-length pipe labeling.
   - Missing tests for US-unit plot layout, `keepFills = false`, corrupt template JSON, and `printScaleDenominator <= 0`.
8. **Project Maintenance (`project_maintenance.cpp`):**
   - No idempotency test for repeated `repairProject()`, no `compressProject()` test with `nullopt` `Diagnostic::entityId`, no corrupt JSON passed to `repairProjectFile()`, no read-only guard test for disk compression if exposed.

---

## 6. Missing Real Binary Fixtures

1. **Real binary `.dwg` fixtures:** `test_cad_import_export.cpp:111` and `AC-M10-DXF` write a 16-byte dummy ASCII string (`"AC1027-DUMMY-DWG"`). No real AutoCAD `.dwg` file (e.g., R2000/R2010/R2018) exists in `testdata/`.
2. **External third-party `.dxf`, `.shp`/`.dbf`/`.shx`, `.mif`/`.mid` fixtures:** All vector round-trips read files written by `IrrigationApp` itself, allowing symmetric encoder/decoder bugs to cancel out.
3. **Real raster format fixtures:** `test_cad_import_export.cpp:489` uses `"fake_png_bytes"`; `AC-M10-IMAGE` and `test_ui_shell.cpp` test only tiny PNGs (1×1 and 4×4). Real BMP, JPG/JPEG, GIF, TIF/TIFF, WMF, and PCX files are only checked via `isSupportedRasterExtension()` string matching — never decoded, placed, or scaled.

---

## 7. Deferred / Excluded Features (`DEC-01`, `DEC-13`)

These features are intentionally excluded or deferred in MVP per `docs/DECISIONS.md`, with minor test-coverage gaps noted:

1. **Arithmetic label expressions (`#LENGTH+1#`, `#HY_PRESS-2#`, `#ELEV+0.5;0.1#`):** Tested only to verify they remain safely unexpanded (`DEC-13`). No evaluation tests exist (expected for MVP; required if enabled post-MVP).
2. **Nozzle assemblies (`DEC-13`):** Validator rejection is tested (`AC-DEC-001`), but **no test verifies `CatalogManager`, `CatalogSqlite`, or the Catalog Editor UI rejects nozzle assemblies cleanly**.
3. **Integral-emitter tapes / driplines (`DEC-01` / `REQ-EXCL-001`):** No dedicated test verifies that legacy or imported files containing unknown tape/dripline entity records are preserved safely and excluded from hydraulic analysis without crashing.

---

## 8. Missing UI Automation Tests

`tests/ui/test_ui_shell.cpp` executes strictly under `QT_QPA_PLATFORM=offscreen` and drives `MainWindow` / `PlanViewportWidget` via programmatic C++ methods rather than user-level Qt input simulation:

- Zero `QTest::mouseClick`, `QTest::mouseMove`, `QTest::keyClick`, or `QTest::keyClicks` interactions.
- No end-to-end UI tests for **AT-02**, **AT-02b**, **AT-03b**, **AT-03c**, **AT-03e**, **AT-04a**, **AT-04b**, **AT-04c**, **AT-04d**, **AT-04e** (embedded-flag JSON check), or **AT-04f** (hydraulic keyboard entry, `Goto Coords`, singleton WS conversion).
- No UI tests for modal dialogs (`Zone Run Times` OK/Cancel, `AT-03a` Cancel vs Continue prompt, `AT-03d` warning dialog wording).
- No visual rendering / pixel verification tests (canvas pipe colors updating to catalog `Plotting Colors`, hidden junction squares, red crossed-circle connectivity markers, wetted-arc inward orientation, Light/Dark QSS contrast, PDF/PNG raster output comparison).
- No interactive status-bar assertion verifying live `f=<flow> m=<supply_flow>` format.
- No Windows native QPA (`-platform windows`) smoke test.

---

## 9. `REF-VER` Verification Gaps

- **`REF-VER-01` (`DEC-02`):** Needs authoritative Hazen-Williams equation constants/units and explicit 2D-vs-3D friction-length confirmation (or benchmark output with known `ID` and `C`).
- **`REF-VER-02` (`DEC-03`):** Needs exact single-outlet `Intensity` formula and rounding specification from reference software output.
- **`REF-VER-03` (`DEC-04`):** Needs exact least-squares formulation, weighting, and worked multi-outlet + PRV branch exclusion reference output.
- **`REF-VER-04` (`DEC-06`):** **Actionable defect found** — update `kSmoothPipeRoughnessTable` and its regression tests to match `FQHelp` Appendix C p. 593 (15 exact rows, fixing discrepancies up to `-2.2` in `C`).
- **`REF-VER-05` (`DEC-07`):** **Actionable defect found** — decide whether to align `DesignParameters` defaults with `FQHelp` Fig 5-117/5-119 (`maxZonePipeVelocityMs = 2.0`, `maxMainlinePipeVelocityMs = 1.5`, `maxVelocityIterations = 1000`, `demGridSizeM`/`maxContoursForInterpolation` text-vs-UI discrepancy) or formally document intentional divergence in `DECISIONS.md`.
- **`REF-VER-06` (`DEC-09`):** Needs worked numerical reference output for an under-pressurized inline PRV.
- **Additional discrepancy (`Outlet Variation %`):** Align or formally document `(Max − Min) / Max × 100` (observed in both reference Tutorial summaries) vs `(Max − Min) / Nominal × 100` (currently implemented in `hydraulic_engine.cpp:2324-2330`).
