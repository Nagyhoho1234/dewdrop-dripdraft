# Prioritized Remediation Plan (`REMEDIATION_PLAN.md`)

> **POST-REMEDIATION STATUS — WAVE 2 (2026-12-19):** ALL code-fixable `P0`, `P1`, and targeted `P2`/`P3` items (`FH-P0-01..03`, `FH-P1-01..18`, `FH-RT-01`, `FH-RT-09`, `FH-P2-01..08`, `FH-P2-12`, `FH-P2-16..19`, `FH-P2-22`, `FH-P3-01`, `FH-P3-03..07`) are **`PASS`** and verified in **both Debug (`14.52 s`) and clean Release (`4.13 s`) (`5/5` CTest suites, `329/329` passed each)**. `0` `FAIL` rows remain in [`FINDINGS.csv`](FINDINGS.csv).
> **Remaining external/manual gates (Release remains `BLOCKED`):**
> - **`FH-P1-19` (`NOT_VERIFIED`):** 12 original-software cases in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md).
> - **`FH-P1-20` (`NOT_RUN`):** Native Win32 desktop UI checks in [`../MANUAL_UI_RUNBOOK.md`](../MANUAL_UI_RUNBOOK.md) against `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe`.
> - **`FH-P2-10` (`WARN`):** Clean Windows VM launch test (`NOT_VERIFIED`).
> - **Distribution-only (`FH-P1-10` note):** Maintainer contact placeholder in `docs/SOURCE_DISTRIBUTION.md`.

All **58 findings** from [`FINDINGS.csv`](FINDINGS.csv) are scheduled below strictly by severity (`P0 -> P1 -> P2 -> P3`) and dependency order. **Nothing is hidden behind "deferred", "tracked", or "non-blocking" labels.**

---

## Wave 0 — Immediate `P0` Blockers (Parallelizable)

| Order | Finding(s) | Workstream / Owner | Action | Parallel? |
|---|---|---|---|---|
| 0.1 | `FH-P0-01` | Core Persistence (`persistence.cpp`) | Add iterative JSON nesting-depth guard (`<= 64`) before DOM parse; add 3,000-level adversarial test. | Yes |
| 0.2 | `FH-P0-02` | Core CAD I/O (`cad_import_export.cpp`) | Replace DXF `ARC` `while` loops with `std::fmod()` + `std::isfinite()`; add `50=1e20, 51=0` regression test. | Yes |
| 0.3 | `FH-P0-03` | Build & Release (`CMakeLists.txt`, `src/app/CMakeLists.txt`) | Configure, build, deploy, and run CTest + bare-env launch in **`Release`** configuration with redistributable VC++ runtime (zero `*D.dll` Debug CRT dependencies). | Yes |

---

## Wave 1 — `P1` Correctness, Security, Performance & Compliance

### Track 1A — Security & Performance Hardening (Parallelizable with 1B/1C)
- **`FH-P1-04`** (`cad_import_export.cpp`): Validate MIF `Pline` vertex count against remaining file bytes & cap before `reserve()`.
- **`FH-P1-05`** (`bom_costing.cpp`): Memoize assembly expansion & cap DAG recursion depth.
- **`FH-P1-06`** (`auto_backup.cpp`): Reject/prompt untrusted `.irrproj` `backup_directory` paths outside safe app-managed folder before creating dirs or deleting `*.backup.*`.
- **`FH-P1-07`** (`raster_codec.cpp`): Enforce max file read size, overflow-safe `width * height * bpp` pixel budget (`<= 64M` px) before TIFF/PCX allocations.
- **`FH-P1-08`** (`terrain_areas.cpp`): Cache built TIN per terrain revision and add spatial grid/BVH lookup (target `< 1 s` for 4,000 contours).

### Track 1B — Core Data-Loss, BOM & M13 Completeness (Sequential per shared module)
1. **`FH-P1-01`** (`project_maintenance.cpp`): Include `TapeEntity::startNodeId` in `removeOrphanJunctions` reference set; add regression test.
2. **`FH-P1-02`** (`bom_costing.cpp`, `test_m11_m12_acceptance.cpp`): Fix inverted `Y`/`A`/`X` assembly expansion semantics (`Y` = explode, `A` = single line, `X` = single line + end breakdown) and fix inverted test assertions.
3. **`FH-P1-03`** (`hydraulic_engine.cpp`): Sample/interpolate terrain `z(x,y)` for every `TapeEntity` vertex (with out-of-domain warning) instead of flat `baseZ`.
4. **`FH-P1-11`** (`bom_costing.cpp`): Add explicit `CatalogGroup::Tapes` branch (distance units `m`/`ft`, allowance, rounding, `price_basis`) and assign tapes to parent valve zone (not `"Mainline"`).
5. **`FH-P1-12`** (`hydraulic_engine.cpp`, `hydraulic_reports.cpp`, `terrain_areas.cpp`): Implement legacy `Tape Factor` mode (or emit explicit warning per `FQHelp` §3.8.2) and wire `computeTapeNominalSdrLphPer100m` into `Show Flow` & management reports.
6. **`FH-P2-02` & `FH-P2-03`** (bundle cleanly with Track 1B): Stop solving `DES 499` tapes in Step 3, add mid-tape junction & telescoping warnings, and tighten `solveTapeLateralIteration` convergence tolerance (`1e-4 m`, no silent `0.05 m` pass).

### Track 1C — UI Editors, Wiring & Metadata
- **`FH-P1-13`** (`catalog_editor_window.cpp`, `main_window.cpp`, core): Add `Section::Tapes` tab, `TapeDialog` (catalog picker, regulation, submain min pressure, vertices), and wire `TapeEntity` into `geometry_cad`, `cad_editing`, `SelectionFilterDialog`, `fitting_selection`, `plotting`, `hydraulic_reports`, `repairProject`.
- **`FH-P1-14`** (`catalog_editor_window.cpp`): Add assembly member editor (enforcing no `Pipes`/`Tapes`/`Wires`), `ConnectionPort` editors across all applicable groups, `linkedNozzleIds`/tolerance editors, Find/Replace, and Units dialog.
- **`FH-P1-15`** (`main_window.cpp`, `cad_dialogs.cpp`, `hydraulic_dialogs.cpp`): Add placement/property dialogs for `Pump`, `MiscHydraulic` (PRV target pressure), `Wire`, `Controller`, `Light`, `MiscElectrical`; upgrade `EntityPropertiesDialog` for all entity types; wire `Break`/`Trim`/`Extend`/`Resize`/`ChangeType` and remove hardcoded `Copy*`/`Rotate`/`DeleteType` parameters.
- **`FH-P1-16`** (`src/ui/`, `plotting.cpp`): Add Design Details metadata dialog (`laborHours`, `mileage`, dates, rep/company) and remove silent keyword aliasing.

### Track 1D — Packaging, Licensing & Automated Tests
- **`FH-P1-09`** (`CMakeLists.txt`): Add `install()` rules + `CPack` packaging (ZIP + NSIS/WiX installer) for `Release`.
- **`FH-P1-10`** (repo root, `THIRD_PARTY_NOTICES`): Pin exact versions in `vcpkg.json`, produce GPL-3.0 §6 Corresponding Source bundle or 3-year written offer for `LibreDWG 0.13.3#1`, `libiconv 1.18#3`, `Qt 6.8.3`, and include in installer.
- **`FH-P1-17` & `FH-P1-18`** (`tests/`): Fix embedded `\x00` corrupt DWG buffer; add `LC_NUMERIC` decimal-comma locale tests, SQLite schema-version rejection tests (`0`, `>1`, missing table), out-of-TIN `runDesign`, AT-01 split-vs-presplit, and AT-02b `L->Z` re-run.

### Track 1E — Requires Manual / Original-Software Execution (Cannot Be Done Solely in Code)
- **`FH-P1-19`**: Execute all **12 cases** in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) using the original reference software (`REF-VER-01a/b/c`, `02`, `03a/b`, `04`, `05`, `06b`, `REF-VAR-01b`, `REF-TAPE-01`, `REF-TAPE-02`).
- **`FH-P1-20`**: Execute native Win32 desktop (`QT_QPA_PLATFORM=windows`) verification (DPI scaling, `QPrintDialog`/`QFileDialog`, `User Tools` launch, drag/drop, context menus, modal Cancel, real fonts, graceful `WM_CLOSE`).

---

## Wave 2 — `P2` Hardening, Test Quality & Documentation Consistency (Parallelizable)
- **Licensing (`FH-P2-01`, `FH-P2-18`):** Add `SPDX-License-Identifier: GPL-3.0-or-later` headers across all `84` first-party `.hpp/.h/.cpp` files; update `THIRD_PARTY_NOTICES` with exact `libiconv 1.18#3` / `sqlite3 3.52.0` versions, verbatim `nlohmann/json` MIT notice, and icon license alignment.
- **State, Persistence & File Atomicity (`FH-P2-05`, `FH-P2-06`, `FH-P2-07`, `FH-P2-11`):** Remove `const_cast<Project&>` in `Check Outlet Connectivity`, revert `lastDesignReport_` on Undo, persist remaining 5 `MainWindow` settings objects in `.irrproj`, add User Origin / per-quantity units / auto-backup / snap dialogs, replace remove-before-rename with `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` & atomic TIFF/WMF writes, add file-size caps, enable `SQLITE_DBCONFIG_DEFENSIVE`, reject malformed root JSON / `UINT64_MAX`, use wide/UTF-8 DWG paths, warn on untrusted `UserTools`.
- **Memory & Performance (`FH-P2-08`, `FH-P2-22`, `FH-P2-23`):** Switch undo stack to delta/byte-budgeted snapshots; ship stripped Release bundle; clean temp files via RAII and configure offscreen fonts.
- **Runtime Reliability & Deployment (`FH-P2-09`, `FH-P2-10`, `FH-P2-21`):** Investigate `1/17` abrupt early exit in `test_ui_shell.exe` soak run with WER/ProcDump; test Release deployment on a clean Windows VM; run `clang-tidy` and ASan build in CI.
- **Test Quality (`FH-P2-12`, `FH-P2-13`, `FH-P2-14`):** Fix tautologies & conditional `if (copyBtn != nullptr)`, replace self-referential expected values, close `std::ifstream` in `test_cad_import_export.cpp:204`, strengthen DWG/M11/M12/M13 assertions, and add AT-03b/c/e UI tests.
- **Secondary Correctness & Docs (`FH-P2-04`, `FH-P2-15`, `FH-P2-16`, `FH-P2-17`, `FH-P2-19`, `FH-P2-20`, `FH-P2-24`):** Reconcile `REF-VAR-01` & `REF-VER-05` docs, fix `ZoneMainlineBom` display-vs-price mismatch, propagate elevations to BOM/reports, allow negative riser heights, add catalog delete RI guards & unique PFM/Supplier keys, replace `catch(...)` and swallowed `(void)` discards, add `Outlet Locations (X,Y)` & align `symbolSize` `1–10`, handle `DES 561` & tape-only `allowableVariationPct`, resolve `ReleaseNotes` items (`XREF`, negative assembly qty, Valve↔OtherHydraulics copy/paste).

---

## Wave 3 — `P3` Maintainability & Cleanup (Parallelizable)
- `FH-P3-01`: Sync `docs/ARCHITECTURE.md` with M11–M13 & GPL-3.0.
- `FH-P3-02`: Incrementally modularize giant `.cpp` files (`main_window.cpp`, `plan_viewport_widget.cpp`, `cad_import_export.cpp`, `catalog_editor_window.cpp`, `persistence.cpp`, `hydraulic_engine.cpp`).
- `FH-P3-03`: Update `splash_screen.cpp:87` to `Version 1.0.0`.
- `FH-P3-04`–`FH-P3-09`: Seed `C` alignment, `Multiplier` discount gate, shared `kHazenWilliamsConstant`, labeling offset rounding / `Wire` length / `mixedLimits` preservation, `QSettings` org/app name, `SPEC_COVERAGE.md` / `DECISIONS.md` typos, test stub/comment cleanup, mainline PRV `DES 602` confirmation.
