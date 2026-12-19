# Release Readiness Checklist (`RELEASE_CHECKLIST.md`)

Current Verdict: **`BLOCKED`** *(0 open `P0`; 0 open `P1` code defects; 2 external/manual `P1` gates + clean-VM `FH-P2-10` remain)* — Every item below must be marked **`PASS`** with fresh verification evidence before changing the release verdict to **`READY`**.

## 1. `P0` Critical Safety & Release-Build Gates
- [x] **`FH-P0-01`**: 3,000-level nested JSON returns structured `ErrorCode::ParseError` (zero stack overflow / crash). *(`PASS` — Debug & Release `test_core`)*
- [x] **`FH-P0-02`**: Crafted DXF `ARC` (`50=1e20, 51=0`) terminates immediately with normalized angle or error (zero hang). *(`PASS` — Debug & Release `test_core`)*
- [x] **`FH-P0-03`**: `Release` x64 configuration builds cleanly (`0` errors, `0` C++ warnings), passes all CTest suites (`5/5`, `329/329`, `4.13 s`), and links **zero** `*D.dll` Debug CRT or Qt Debug libraries (`dumpbin /DEPENDENTS` verified on extracted CPack ZIP `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\`).

## 2. `P1` Correctness, Data Integrity & Feature Completeness Gates
- [x] **`FH-P1-01`**: `File -> Repair` preserves junctions referenced by `TapeEntity::startNodeId` (`PASS` — exhaustive `std::visit` + regression test).
- [x] **`FH-P1-02`**: Assembly BOM usage codes match `FQHelp` §3.7.3.1 & `SPEC.md:69` (`Y` = explode, `A` = single line, `X` = single line + trailing `"Usage X Assembly Breakdown"` section) (`PASS` — Debug & Release).
- [x] **`FH-P1-03`**: Sloped `TapeEntity` laterals interpolate elevation `z(x,y)` per vertex and match analytical uphill (`+2%`, `+5%`) and downhill (`-3%`) expectations (`PASS` — Debug & Release).
- [x] **`FH-P1-11`**: `CatalogGroup::Tapes` reports in length units (`m`/`ft`) with allowance/rounding/`price_basis` and groups under its parent valve zone (not `"Mainline"`) (`PASS` — Debug & Release).
- [x] **`FH-P1-12`**: `useIterationMethod == false` (`Tape Factor`) executes legacy formula + emits `FQHelp §3.8.2` warning; `Nominal SDR` wired into `Show Flow` and `ZoneFlow`/`ZoneDesignFull`/`ZoneDesignPipe` (`PASS` — Debug & Release).
- [x] **`FH-P1-13`**: `CatalogEditorWindow` includes `Section::Tapes` CRUD; `TapeDialog` supports catalog selection, live `Nominal SDR`, regulation, submain min pressure; `PlanTool::PlaceTape` & `SelectionFilterDialog` wired; `TapeEntity` handled across geometry, editing, fitting, plotting, reports, and repair (`PASS` — Debug & Release).
- [x] **`FH-P1-14`**: `CatalogEditorWindow` provides assembly member editing (forbidding `Pipes`/`Tapes`/`Wires` + cycle check), editable `ConnectionPort` editors across all 10 groups (incl. Cross Major/Minor), `linkedNozzleIds`/tolerance editing, Find/Replace (Undo/Redo), Settings->Units Metric/US, and pure in-memory read-only Tools->SQL Query (`PASS` — Debug & Release `ui_catalog_tests` `9/9`).
- [x] **`FH-P1-15`**: Placement & property dialogs exist for `Pump`, `MiscHydraulic` (PRV), `Electrical` (`Controller`/`Light`/`MiscElectrical`/`Junction`/`Wire`), and all 18 entity types in `EntityPropertiesDialog` (with display units & read-only `selectedFittings`); `Break`/`Trim`/`Extend`/`Resize`/`ChangeType` wired; real parameter prompts for `Rotate`/`CopyArray`/`CopyMirror`/`CopyOffset`/`DeleteType` (`PASS` — Debug & Release `ui_interactive_tests` `20/20`).
- [x] **`FH-P1-16`**: Design Details metadata dialog (`Settings -> Project Details...`) exposes `laborHours`/`mileage`/dates/rep/signature fields; silent keyword aliasing removed in `plotting.cpp` (`PASS` — Debug & Release).

## 3. `P1` Security & Performance Gates
- [x] **`FH-P1-04`**: Crafted MIF (`Pline 2000000000`) rejected cleanly in ms with bounded memory (`PASS` — Debug & Release).
- [x] **`FH-P1-05`**: 24-level diamond assembly DAG completes in ms with exact `2^24` memoized quantity (`PASS` — Debug & Release).
- [x] **`FH-P1-06`**: Untrusted `.irrproj` `backup_directory` cannot create files or delete `*.backup.*` outside canonical project dir (`PASS` — Debug & Release).
- [x] **`FH-P1-07`**: Crafted 110 B TIFF / 129 B PCX rejected cleanly in `< 50 ms` before allocation (`PASS` — Debug & Release).
- [x] **`FH-P1-08`**: 4,000-contour `sampleElevation()` uses cached TIN + spatial grid (all `161` core tests incl. benchmark finish in `466 ms` total in Release) (`PASS`).

## 4. `P1` Packaging, Deployment & GPL-3.0 Licensing Gates
- [x] **`FH-P1-09`**: `CMakeLists.txt` defines `install()` and `CPack` rules producing `IrrigationApp-1.0.0-win64.zip` (`31,830,535` B) and `IrrigationApp-1.0.0-Source.zip` (`1,415,179` B) under `C:\IrrigationApp\build\packages\`.
- [x] **`FH-P1-10`**: `vcpkg.json` pins exact ports; `docs/SOURCE_DISTRIBUTION.md` provides GPL-3.0 §6(b) offer template & build recipe; deployed inside Release ZIP. *(Distribution-only: fill maintainer contact placeholder before public release.)*
- [x] **`FH-P2-01` & `FH-P2-18`**: `85/85` first-party source files (+ `test_ui_catalog.cpp`) carry `GPL-3.0-or-later` SPDX headers; `THIRD_PARTY_NOTICES` includes exact versions & verbatim `nlohmann/json` MIT notice.
- [ ] **`FH-P2-10`**: Isolated Release package launches cleanly on a **clean Windows VM** (no Qt SDK, no vcpkg, no VS installed). *(Bare-env launch on dev host passed `PID 36280`.)*

## 5. `P1` Automated Test Quality, Reference Parity & Desktop Verification Gates
- [x] **`FH-P1-17`**: Corrupt DWG test buffer constructed with explicit 30-byte length (no `\x00` truncation); `%TEMP%\irr_cad_dwg_test` leak closed.
- [x] **`FH-P1-18`**: Automated tests pass for `LC_NUMERIC` decimal-comma locale, SQLite `schema_version` (`0`, `>1`, missing table, corrupt header, mismatch) rejection, out-of-TIN `runDesign`, AT-01 split-vs-presplit, and AT-02b `L -> Z` re-run (`PASS` — Debug & Release).
- [ ] **`FH-P1-19`**: All **12 cases** in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md) executed in the original software and reconciled within justified tolerances.
- [ ] **`FH-P1-20`**: All native Win32 desktop (`windows` plugin) checks executed and recorded `PASS` (DPI scaling, `QPrintDialog`/`QFileDialog`, `User Tools`, drag/drop, context menus, modal Cancel, real fonts, graceful `WM_CLOSE`).
- [ ] **`FH-P2-09`**: Teardown UAF fixed (`MainWindow`/`CatalogEditorWindow`); `0/20` soak repros — monitor with ProcDump/WER if ever seen again.
- [x] **`FH-RT-01` & `FH-RT-09`**: Locale-independent `std::from_chars` / `std::locale::classic()` parsing & formatting (`cad_import_export.cpp`, `labeling.cpp`), and `computeValveHeadlossM()` returns `0.0` at `Q == 0.0` while preserving PRV static intercept per `DES-602` (`PASS` — Debug & Release).

## 6. Final Re-Audit Gate
- [ ] Run a fresh read-only consolidation audit verifying zero open `P0`/`P1` findings, zero `FAIL`/`NOT_RUN`/`NOT_VERIFIED` required gates, and reconciled `SPEC.md` / `DECISIONS.md` / `ACCEPTANCE_TESTS.md` / `ARCHITECTURE.md` documentation.
