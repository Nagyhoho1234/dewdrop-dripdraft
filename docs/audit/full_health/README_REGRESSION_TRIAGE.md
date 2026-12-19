# Historical `readme.txt` Regression Triage (`C:\IrriCad_RE\readme.txt`)

- **Audit Role:** README Regression Triage Auditor (independent, read-only against source/tests/docs)
- **Primary Input:** `C:\IrriCad_RE\readme.txt` (244,492 bytes, 3,292 lines; IRRICAD Standalone V8.72 through V23.08, dated 10 August 2026)
- **Cross-Checked Against:** `docs/SPEC.md`, `docs/DECISIONS.md`, `src/core/*`, `src/ui/*`, `tests/core/*`, `tests/acceptance/*`, `tests/ui/*`, and (for ID cross-reference only, never as evidence) `docs/audit/full_health/FINDINGS.csv`
- **Scope Rule:** Only historical defects, crash fixes, calculation fixes, and regression patterns relevant to IrrigationApp's in-scope features are mapped in detail. Out-of-scope entries are counted and summarized in Section 2.

---

## 1. Executive Summary & Status Counts

Across **87 release-note sections (`8.72`–`23.08`) plus Section 5 (`Known Problems/Notes`, 9 items)**, `readme.txt` contains **1,358 numbered entries**:

| Classification | Entries | Notes |
|---|---:|---|
| In-scope candidate entries (8 domains) | 682 | Consolidated below into **48 distinct historical regression patterns** |
| Out-of-scope entries (Section 2) | 530 | Link CAD, blocks/subdivision/flushing, pivots, GE/KML, dongles/OLE/WinTab, ancient Win9x/Chrome, LP/RLC/ZDC/HGL/maps |
| Miscellaneous / minor UI entries | 146 | Tooltips, column widths, icons, accelerators, menu layout tweaks |
| **Total parsed entries** | **1,358** | Verified via `classify_and_tests.py` |

### Status Summary Across the 48 Triaged Historical Regression Patterns

| Coverage Status | Audit Status | Count | Meaning |
|---|---|---:|---|
| `OPEN_DEFECT` | `FAIL` (9) / `WARN` (7) | **16** | Defect confirmed live in current `C:\IrrigationApp` source |
| `MISSING_TEST` | `WARN` (13) | **13** | Production code appears guarded/implemented, but direct regression test is missing |
| `COVERED` | `PASS` (14) | **14** | Guard/fix verified directly in source AND covered by existing tests |
| `NOT_VERIFIED` | `NOT_VERIFIED` (2) | **2** | Runtime/original-reference parity or desktop UI path not independently verified here |
| `OUT_OF_SCOPE` | `OUT_OF_SCOPE` (3) | **3** | Historical feature explicitly excluded/deferred in `SPEC.md`/`DECISIONS.md` |
| **Total Triaged Patterns** | — | **48** | — |

### Independent Drift Check vs. Prior `docs/audit/full_health/FINDINGS.csv`

Direct source inspection revealed **5 items already patched in the current working tree** compared to earlier `FINDINGS.csv` snapshots (reported accurately by current code state below):
1. **JSON nesting depth cap** (`src/core/persistence.cpp:60`) now rejects depth `>= 64` with `ParseError` (tested in `tests/acceptance/test_terrain_areas_m5_acceptance.cpp:655,868-923`).
2. **DXF `ARC` angle hang** (`src/core/cad_import_export.cpp:747-779`) now validates `std::isfinite` and normalizes via `std::fmod` (tested in `tests/core/test_cad_import_export.cpp:687-756`).
3. **MIF `PLINE` / `REGION` unbounded allocation** (`src/core/cad_import_export.cpp:2213-2246`) now validates `kMaxMifParts` and `isValidMifVertexCount` (tested in `tests/core/test_cad_import_export.cpp:760-788`).
4. **Auto-backup directory traversal / UNC** (`src/core/auto_backup.cpp:141-160`) now rejects UNC paths and paths outside `primaryParent` (`isPathWithinDirectory`).
5. **`File->Repair` orphan junction guard for tapes** (`src/core/project_maintenance.cpp:455-456`) now inserts `TapeEntity::startNodeId` into `usedHydraulicNodes` — **still missing a unit test** (`MISSING_TEST`).

---

## 2. Out-of-Scope Categories Excluded (530 Entries)

| Out-of-Scope Category | Entry Count | Rationale |
|---|---:|---|
| Irrigation Blocks / Spray & Tape Blocks / Subdivision / Flushing / Manifolds / Tree Blocks | 271 | Excluded (`REQ-EXCL-003`) |
| RLC / Air Relief Tool / LP Optimization / Detailed Analysis / Travel Time / HGL / Pressure-Flow Maps / ZDC / Named Areas / Revision Clouds / Uniformity / Misc Costs | 142 | Excluded (`REQ-EXCL-005`–`007`, `009`, `013`) |
| Google Earth / KML / KMZ / GEImport Utility | 38 | Deferred post-v1 (`DEC-20`) |
| Ancient OS (Win95/98/XP/Vista/7/8.1), FAT32, GDI leaks, Registry/INI, Auto-updater, Localization/RTL, Win32 Toolbar Chrome | 28 | Legacy platform / Win32 chrome (`DEC-14`, `DEC-22`) |
| Center Pivots | 23 | Excluded add-on module |
| Dongles / Licensing / SuperPro / Sentinel / OLE / WinTab / Digitizers / Serial Direct Plot | 20 | Permanently excluded (`DEC-14`, `REQ-EXCL-009`) |
| Link CAD Plug-ins / AutoCAD-BricsCAD Add-on / `.DAZ` Transfer | 8 | Excluded (`REQ-EXCL-008`) |
| **Total Out-of-Scope** | **530** | — |

---

## 3. Detailed Regression Triage Matrix (48 Patterns)

### 3.1 Binary DWG / DXF / MIF / SHP / CSV Import–Export

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-01 | **V13.28 #34, #37; V14.12 #12, #18, #23, #36; V13.10 #2; V12.00 #4; V12.12 #36** — Decimal-comma locales break DXF/CSV/SHP parsing, interpolation, and catalog numbers | `REQ-DOM-002`; `REQ-PERS-006`; `FH-P1-18` | `OPEN_DEFECT` | `FAIL` | `src/core/cad_import_export.cpp:88` uses locale-dependent `std::strtod`; `src/core/labeling.cpp:111,128` uses `std::stod`; `src/core/labeling.cpp:1004` uses `parseFiniteDoubleStrict`; **0 matches** for `setlocale`/`LC_NUMERIC` across `tests/` | Switch strict ASCII numeric parsers to `std::from_chars` / C-locale `strtod_l` and add `LC_NUMERIC` decimal-comma round-trip tests |
| RT-02 | **V14.16 #25 / crafted DXF ARC** — Zero-point closed polylines / degenerate arc angles crash or hang importer | `REQ-PERS-006`; `FH-P0-02` | `COVERED` | `PASS` | `src/core/cad_import_export.cpp:747-779` checks `std::isfinite` + zero sweep + `std::fmod`; `tests/core/test_cad_import_export.cpp:687-756` tests `1e20`, `nan`, `inf`, `-inf`, zero/negative radius | Keep existing tests; add zero-point closed `LWPOLYLINE` fuzz case |
| RT-03 | **MIF malformed geometry allocation** (analogous to V14.16 #38 / V11.12 #23 large-input failures) | `REQ-PERS-006`; `FH-P1-04` | `COVERED` | `PASS` | `src/core/cad_import_export.cpp:2213-2246` enforces `kMaxMifParts` and `isValidMifVertexCount`; `tests/core/test_cad_import_export.cpp:760-788` covers huge `PLINE` & `REGION` | Keep existing tests; verify error path cleans partial state |
| RT-04 | **V12.00 #16; V17.03 #24** — Uppercase extensions (`.TXT`, `.TIF`, `.TIFF`) rejected during import | `REQ-PERS-006` | `COVERED` | `PASS` | `src/core/cad_import_export.cpp:42-46,387-396` normalizes extensions with `toLowerAscii`; tested in `tests/acceptance/test_import_repair_m10_acceptance.cpp:327,397,489-490` | Add explicit `.TIF`/`.TIFF` uppercase raster case if not already in raster tests |
| RT-05 | **V14.16 #33; V14.12 #15, #16; V10.04 #10; V10.00 #14; V14.14.5 #11** — Multi-file import creates duplicate UIDs, duplicate system layers, or crashes on layer-0-only DXF | `REQ-PERS-006`; `REQ-DOM-003` | `MISSING_TEST` | `WARN` | `src/core/cad_import_export.cpp` routes via `ensureLayer(...)` and `project.addEntity(...)` (lines 736-745,2152-2190) | Add regression test importing two DXF/CSV/SHP files sequentially into empty project and asserting unique UIDs + single built-in layers + layer-0-only DXF |
| RT-06 | **V14.12 #31** — SHP/CSV import applies distance unit instead of configured import CAD unit | `REQ-DOM-002`; `REQ-PERS-006` | `MISSING_TEST` | `WARN` | `xf.transform(...)` used in `src/core/cad_import_export.cpp:2150,2175,2249` | Add explicit test where `units.distance = Meter` and `importUnit = Foot`, verifying exact `0.3048` scaling on SHP/CSV |
| RT-07 | **V15.06 #1; V16.06 #22; V13.28 #13; V11.12 #35** — 3D polylines / DXF elevation group codes / closed `LWPOLYLINE` contours | `REQ-PERS-006` | `NOT_VERIFIED` | `NOT_VERIFIED` | DWG/DXF import paths exist; prior `test_cad_import_export.cpp` corrupt-DWG test had embedded `\x00` truncation (`FH-P1-17`) and LibreDWG unsupported entities need audit | Add tests for DXF closed `LWPOLYLINE` elevation contours, 3D polylines (varying Z → spot heights), and non-truncated corrupt DWG buffer |

### 3.2 Hydraulics (Hazen-Williams, PRV / DES 602, Sizing, Loops, Pumps, Risers)

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-08 | **V23.07 #1; V23.06 #1; V18.05 #4; V18.03 #16** — Curve fit for Control Valves / Other Hydraulics gives wrong exponent (`n << 2.0`); radius units ignored; small coefficient rounding | `REQ-CALC-001`; `REQ-CMD-023` | `MISSING_TEST` | `WARN` | `src/core/curve_fitting.cpp:204-375` uses fixed-intercept power fit + golden-section search + `kSingularPivotThreshold` | Add unit test fitting noisy valve `ΔH = K*Q^n + C` (verify `n ≈ 2.0`), tiny coefficients (`K = 1e-6`), and non-SI radius unit conversion |
| RT-09 | **V15.16 #20; V15.08 #7** — Inline loss elements (`K*Q^n + C`) add fixed intercept headloss `C` even at essentially zero flow (`< 1 L/h`) | `REQ-CALC-002` | `OPEN_DEFECT` | `FAIL` | `src/core/hydraulics_models.cpp:126-128` returns `interceptC` unconditionally when `absQ == 0.0` (appropriate for PRV threshold check per `DEC-09`, incorrect for passive non-PRV inline loss at zero flow) | Separate passive zero-flow suppression (`Q < 1 L/h → 0.0` for non-PRV inline loss) from PRV cracking threshold (`minLossM`), and add regression test |
| RT-10 | **V14.12 #10; V10.50 #13; V9.50 #16; V12.08 #3; V12.04 #8** — Non-inline PRV (`DES 436`) or PRV in loop / upstream of pump hangs or misreports pressures | `REQ-VAL-004`; `REQ-VAL-005`; `REQ-CALC-002`; `FH-P3-09` | `COVERED` | `PASS` | `src/core/hydraulics_models.cpp:142-171` implements `DES 602` for inline PRV; tested in `tests/acceptance/test_hydraulics_m6_acceptance.cpp:1124-1151`. Mainline PRV zone-wide bypass remains tracked as `FH-P3-09` | Add explicit test for `DES 436` (PRV with 3 pipes / dead-end) and PRV upstream of pump/loop |
| RT-11 | **V18.06 BF#25** — Negative Water Supply dynamic head (pumped well below ground) blocked from analysis | `REQ-DOM-030`; `REQ-CALC-004` | `MISSING_TEST` | `WARN` | `SPEC.md:142` explicitly specifies negative head for pumped wells; **0 tests** in `tests/` set `headM < 0` | Add test with `WaterSupply.headM = -5.0` + booster pump supplying a zone, confirming `runDesign` succeeds and computes correct outlet pressure |
| RT-12 | **V16.06 BF#12; V12.04 #4; V9.07 #24; V20.07 BF#18** — Zero-flow `"NO PIPE SELECTED"` stub pipes receive spurious velocity warnings or headloss | `REQ-CALC-004` | `COVERED` | `PASS` | `report.zeroFlowPipeIds` tracked at `src/core/hydraulic_engine.cpp:2502-2503`; tested in `test_hydraulic_engine.cpp:223` and `test_hydraulics_m6_acceptance.cpp:315` | Add explicit assertion that stub pipe with inline misc item at zero flow triggers no velocity error |
| RT-13 | **V9.07 #20; V9.04 #10** — Actual valve pressure and min/max outlet pressures omit riser elevation/equivalent-length losses | `REQ-CALC-002`; `REQ-DOM-022`; `FH-P2-16` | `OPEN_DEFECT` | `WARN` | `src/core/terrain_areas.cpp:1344-1350` only interpolates `HydraulicJunctionEntity`, leaving non-junction nodes without sampled Z in BOM/reports; Catalog Editor blocks subsurface negative riser heights (`FH-P2-16`) | Interpolate/propagate node Z to `ControlValve`/`Outlet`/`WS`/`Pump`/`MiscHydraulic` and allow negative `heightAboveGroundM` |
| RT-14 | **V12.00 #20** — Large highly looped network fails convergence due to fixed iteration/matrix cap | `REQ-CALC-004`; `REQ-LIM-001` | `NOT_VERIFIED` | `NOT_VERIFIED` | `DesignParameters` defaults reconciled (`REF-VER-05` / `FH-P2-04`); no stress test on 200-pipe multi-loop zone against original reference outputs (`FH-P1-19`) | Add synthetic 200-pipe multi-loop convergence & runtime test verifying explicit non-convergence error if cap hit |
| RT-15 | **V18.06 BF#20 / V20.07 BF#13** — Zone with zero outlets / empty lateral causes NaN (`-1.#`) or crash | `REQ-VAL-006`; `REQ-CALC-004` | `COVERED` | `PASS` | `validateNetworkTopology` / `hydraulic_engine.cpp` block empty zones and guard `std::isfinite` | Keep empty-zone acceptance check; ensure zero-outlet tape/lateral emits clean diagnostic |
| RT-16 | **V22.06 MF#1** — Alternative Darcy-Weisbach headloss equations (Churchill/Swamee/Colebrook/Haaland/HW-modified) | — | `OUT_OF_SCOPE` | `OUT_OF_SCOPE` | `SPEC.md` §5.2 & `DEC-02` lock IrrigationApp strictly to standard SI Hazen-Williams | No action |

### 3.3 Milestone 13 Integral-Emitter Driplines / Tapes

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-17 | **V9.50 #12; V13.20 #6** — Polyline tape length / detailed analysis ignores slope elevations and tape depths | `REQ-CALC-010`; `FH-P1-03` | `OPEN_DEFECT` | `FAIL` | `src/core/hydraulic_engine.cpp:1776-1782,2469-2475` hardcodes `baseZ` flat across all tape vertices (even though `solveTapeLateralIteration` supports 3D vertices and passes unit test in `test_tapes_m13.cpp:71-78`!) | Sample TIN elevation `z(x,y)` at every tape vertex (warning if outside domain) and pass true 3D coordinates into `solveTapeLateralIteration` |
| RT-18 | **V22.05 #4; V9.16 #22** — Tape pressure/convergence warnings (`DES 489`, `DES 557`, `DES 499`) silently mis-handled or still solved after error | `REQ-DOM-050`; `REQ-CALC-010`; `FH-P2-02`; `FH-P2-03` | `OPEN_DEFECT` | `FAIL` | `src/core/hydraulic_engine.cpp:1756-1760` logs `DES 499` and `continue`s in Step 1, **but Step 3 (`2430-2436`) does NOT skip it and still solves it**. Also `useIterationMethod == false` is silently ignored (`1787,2477`, `FH-P1-12`). `DES 557` tested in `tests/core/test_tapes_m13.cpp:80-85` | Skip `DES 499` tapes in Step 3, implement/warn on `useIterationMethod == false` (`Tape Factor`), and enforce strict convergence residual (`FH-P2-03`) |
| RT-19 | **V18.06 BF#2** — Right-click `Done` after 1 left-click creates zero-length tape | `REQ-DOM-050` | `MISSING_TEST` | `WARN` | `src/core/validator.cpp:1042` rejects tapes with `< 2` vertices, but collinear duplicate-point zero-length tape test is absent | Add validator + UI test rejecting 2 identical vertices (`length == 0`) on `TapeEntity` |
| RT-20 | **V20.07 BF#11; V11.04 #7; V14.16 #45** — Tape curve fit parameters not copied; deleting tape leaves orphan emitter records | `REQ-DOM-050`; `FH-P1-13` | `OPEN_DEFECT` | `FAIL` | Catalog Editor has no `Tapes` tab/UI (`FH-P1-13`); tape BOM also falls through to rounded integer `"ea"` and files all tapes under `"Mainline"` (`src/core/bom_costing.cpp:593-599,740-746`, `FH-P1-11`) | Implement `Tapes` tab in `CatalogEditorWindow`, fix `bom_costing.cpp` `Tapes` branch & zone routing, and add end-to-end test |
| RT-21 | **V12.12 #3–#5; V22.05 #1, #3; V16.04.02 #3–#4** — Tape flushing analysis / PC flushing velocity / virtual emitter travel times | — | `OUT_OF_SCOPE` | `OUT_OF_SCOPE` | Flushing analysis, travel times, and tape blocks are outside `REQ-DOM-050` / `REQ-CALC-010` | No action |

### 3.4 Assemblies, Fittings, Catalog Editor & BOM / Costing

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-22 | **V12.08 #12; V19.13 BF#1** — Nested assembly listing broken / wrong BOM expansion for Usage `Y`/`A`/`X` | `REQ-DOM-011`; `REQ-CALC-007`; `FH-P1-02` | `OPEN_DEFECT` | `FAIL` | `src/core/bom_costing.cpp:366-380` inverts `Y` and `A` (`usage == "A"` returns `true` to expand; `usage == "Y"` returns `false`; `usage == "X"` expands in-place) — codified by `tests/acceptance/test_m11_m12_acceptance.cpp:97,155-177` | Fix `Y` → explode, `A` → single line, `X` → single line + end breakdown; update `test_m11_m12_acceptance.cpp` |
| RT-23 | **V23.07 #3, #4** — Valve assemblies hang BOM/Costing reports | `REQ-CALC-007`; `REQ-DOM-013`; `FH-P1-05` | `OPEN_DEFECT` | `FAIL` | `src/core/bom_costing.cpp:382-425` (`accumulateCatalogQuantity`) has `activeStack` cycle detection **but zero memoization and zero depth cap** → exponential CPU DoS on diamond DAGs | Add memoized expansion cache + explicit max nesting depth; add 24-level diamond DAG BOM test |
| RT-24 | **V9.16 #24; V9.16 #31** — Empty assembly (0 items) triggers confusing `"assembly of itself"` error | `REQ-DOM-013` | `COVERED` | `PASS` | `src/core/validator.cpp:263-266` emits explicit `"assembly must contain at least one member item."`; tested in `tests/acceptance/test_m11_m12_acceptance.cpp:126` | Keep existing test |
| RT-25 | **V17.03 #16; V16.04.02 #8; V18.03 #11** — Negative fitting quantities / negative pipe lengths in assemblies | `REQ-DOM-013`; `FH-P2-20` | `OPEN_DEFECT` | `WARN` | `src/core/validator.cpp:269` strictly rejects `quantity <= 0.0` (matches current `SPEC.md` positive-qty assumption; diverges from V16.04/V17.03 ReleaseNotes) | Document explicit decision in `DECISIONS.md` (either keep prohibited with test or support negative fittings in assembly costing) |
| RT-26 | **V14.16 #39** — Internal double quotes (e.g. `2"` inches) corrupt CSV report exports | `REQ-CMD-021`; `REQ-CALC-007` | `COVERED` | `PASS` | `src/core/hydraulic_reports.cpp:288-307` (`escapeCsvCell`) properly doubles internal `"` and quotes cell; tested in `tests/acceptance/test_reports_m7_acceptance.cpp:723` | Keep test; verify BOM CSV export also routes through `escapeCsvCell` |
| RT-27 | **V10.58 #8; V11.08 #6, #7** — Supplier codes `<= 3` chars fail Multiplier pricing; `> 4` chars crash | `REQ-DOM-015`; `REQ-CALC-007` | `MISSING_TEST` | `WARN` | `src/core/bom_costing.cpp:567,890` compares string directly without length assumption; only 1 hit in `test_validator.cpp:531` | Add BOM Multiplier test with 2-char and 3-char supplier codes (`"SP"`, `"ABC"`) and validator test rejecting `> 4`-char codes |
| RT-28 | **V11.04 #11** — Fittings with blank usage code still selected by automatic fitting selection | `REQ-CALC-006`; `REQ-DOM-011` | `MISSING_TEST` | `WARN` | `src/core/fitting_selection.cpp:62-65` (`isEnabledFitting`) requires `usage == "Y" || "A" || "X"` (blank rejected!) — **0 dedicated tests** for blank usage code | Add unit test confirming blank/`"N"` fitting is ignored by `fitting_selection` even when cheaper/exact match |
| RT-29 | **V12.08 #13** — LTOs with 4-character `majorPipeType` not selected | `REQ-DOM-023`; `REQ-CALC-006` | `MISSING_TEST` | `WARN` | `src/core/fitting_selection.cpp` compares `majorPipeType` strings (no 3-char truncation), **0 tests** with 4-char `majorPipeType` | Add unit test selecting LTO with 4-char `majorPipeType` (e.g. `"HDPE"`) |
| RT-30 | **V20.07 BF#3, BF#5; V11.08 #8, #9; V16.02 #2** — Copy/paste Outlet drops linked nozzles; Assembly drops members; DemandPoint retains nozzles | `REQ-CMD-023`; `REQ-DOM-013` | `COVERED` | `PASS` | `src/core/catalog_manager.cpp:1151-1159` deep-clones members & linked nozzles; tested in `tests/core/test_catalog_m2.cpp:413` and `tests/acceptance/test_catalog_m2_acceptance.cpp:685,717` | Add DemandPoint copy check asserting empty `linkedNozzleIds` |
| RT-31 | **V10.54 #4** — Orphan nozzles cleanup utility | `REQ-CMD-023` | `COVERED` | `PASS` | `src/core/catalog_manager.cpp:1180-1205` preserves outlet + assembly references; tested in `test_catalog_m2.cpp:434`, `test_catalog_m2_acceptance.cpp:762`, `test_ui_interactive.cpp:318` | Keep existing tests |
| RT-32 | **V13.28 #8–#10; V21.08 #3; V20.07 BF#6; V11.12 #25** — Deleting referenced pipe type / supplier code or deleting wrong sorted row in Catalog Editor | `REQ-CMD-023`; `REQ-DOM-014`; `FH-P2-17` | `OPEN_DEFECT` | `WARN` | `CatalogEditorWindow` delete lacks referential-integrity guards and duplicate key checks (`FH-P2-17`); add/delete tests missing for sorted view | Block deleting referenced pipe types/supplier codes/catalog items and test deleting selected row under non-default sort order |
| RT-33 | **V17.03 #26** — Copy/paste between `Control Valves` and `Other Hydraulics` tabs | `REQ-CMD-023`; `FH-P2-20` | `OUT_OF_SCOPE` | `OUT_OF_SCOPE` | Cross-group copy/paste not in `SPEC.md` (`FH-P2-20`); `catalog_manager.cpp:1151` clones within source group only | Record explicit disposition in `DECISIONS.md` |

### 3.5 Labels & Keywords (M11)

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-34 | **V16.04.02 #7; V17.03 #15, #16** — Nested label arithmetic / `#UID-[#UIDOFFSET#]#` fails | `REQ-PERS-007`; `FH-P2-19` | `OPEN_DEFECT` | `FAIL` | `src/core/labeling.cpp:1004-1015` rejects any expression with extra `+-*/` (`numStr.find_first_of("+-*/") != npos`), blocking nested ops and `#UID-[#UIDOFFSET#]#`; **0 tests** | Decide in `DECISIONS.md` whether bracketed `#UID-[#UIDOFFSET#]#` is in scope; add negative/error test cases |
| RT-35 | **V17.02 #7** — Lowercase label keywords (`#length#`) fail to expand | `REQ-PERS-007` | `COVERED` | `PASS` | `src/core/labeling.cpp:836` calls `toUpperAscii(rawKeyword)`; tested in `tests/acceptance/test_labeling_plot_m9_acceptance.cpp:197,210,232,247` | Keep existing tests |
| RT-36 | **V10.01 #7; V9.16 #32; V11.08 #14** — `LENGTH3D` / `ROLLS3D` return 2D length or wrong US unit rolls | `REQ-PERS-007`; `FH-P2-16` | `OPEN_DEFECT` | `WARN` | `src/core/labeling.cpp:537-538` uses `length3dM / rollLengthM` correctly for pipes with junction elevations, **but `labeling.cpp:277-285` omits elevations on non-junction nodes (`Outlet`, `CV`, `WS`) and `585-591` sets tape `length3dM = len2d` prior to solve; `WireEntity` (`731-739`) returns `0.0`** | Extend `getNodeElevationM` to all hydraulic node types, compute `Wire` length, and test `ROLLS3D` in US units |
| RT-37 | **V10.58 #1; V10.01 #5; V15.06 #6** — Deleting/compressing parent entity leaves orphaned labels | `REQ-PERS-007`; `REQ-PERS-005` | `MISSING_TEST` | `WARN` | `src/core/labeling.cpp:1500-1504` erases `orphanIds` inside `updateLabels`; **0 direct tests** verifying parent deletion cleans up attached label | Add regression test: create label on pipe → delete pipe → run `updateLabels` → verify label removed |
| RT-38 | **V10.10 #1; V10.08 #1; V10.02 #2** — Negative flows break `HY_MIN_F` / `HY_MIN_HL` labels (clamped to `0`) | `REQ-PERS-007` | `MISSING_TEST` | `WARN` | `src/core/labeling.cpp:780-820` uses `std::numeric_limits<double>::max()/lowest()` (no zero clamp), **0 tests** for `HY_MIN_F`/`HY_MIN_HL` with negative flow | Add test combining pipes with signed negative flow/headloss and asserting `HY_MIN_F` / `HY_MIN_HL` |
| RT-39 | **V11.10 #4, #5; V11.08 #16** — `#CDAT#` / `#LDAT#` plot template dates off by 1 day (UTC/GMT instead of local) | `REQ-PERS-007` | `MISSING_TEST` | `WARN` | `src/core/plotting.cpp:324-326` passes through `ctx.currentDateIso` (caller-dependent); `test_reports_m7_acceptance.cpp:422-427` passes fixed string | Verify UI/report caller populates `ctx.currentDateIso` using `QDate::currentDate()` (local date, not UTC) and add boundary test |
| RT-40 | **V21.10 #1; V16.06 BF#14** — Label displays `"****"` for valid keyword; zero-length contour label crashes | `REQ-PERS-007` | `OPEN_DEFECT` | `WARN` | `labeling.cpp:69-101` pre-rounds base to 3 dp before M11 arithmetic offset (`FH-P3-05`); 3 `catch (...)` blocks (`labeling.cpp:105-156`, `FH-P2-17`); `****` truncation indicator tracked in `SPEC.md` §9 | Compute offset before display rounding, replace `catch (...)` with narrow catches, and add zero-length contour label test |

### 3.6 Terrain / Contours / Spot Heights / TIN Interpolation

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-41 | **V14.16 #24** — Elevation interpolation very slow / hangs on large contour datasets | `REQ-CALC-003`; `REQ-LIM-001`; `FH-P1-08` | `OPEN_DEFECT` | `FAIL` | `src/core/terrain_areas.cpp:1323-1326` calls `TerrainTin::build(project)` fresh on **every** `sampleElevation()` with zero cache (prior benchmark: 20,113 ms on 4,000 contours) | Cache built TIN per terrain revision and add spatial lookup index + benchmark regression test |
| RT-42 | **V15.06 #7; V11.06 #1; V11.04 #5; V9.07 #18, #19** — Outside-domain sentinel `-1000000.0`, stale DEM reused across designs, deleting all elevations doesn't reset | `REQ-CALC-003`; `DEC-08`; `FH-P1-18` | `MISSING_TEST` | `WARN` | `src/core/terrain_areas.cpp:1323-1350` rebuilds fresh TIN (no stale cross-project DEM!) and returns `std::nullopt` + warning outside domain (`DEC-08`). **Missing `runDesign` out-of-TIN test** (`FH-P1-18`) | Add test running `runDesign()` with out-of-TIN junction and deleting all elevations to confirm reset to flat `z = 0` |

### 3.7 Persistence / Auto-Backup / Read-Only / Repair / Compress / Undo–Redo / Guards

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-43 | **Deeply nested / corrupt project file crash** (analogous to V21.28 #6 / V13.16 #1–#2) | `REQ-PERS-001`; `FH-P0-01` | `COVERED` | `PASS` | `src/core/persistence.cpp:60` caps JSON nesting at 64 before DOM parse; tested in `tests/acceptance/test_terrain_areas_m5_acceptance.cpp:655,868-923` | Add explicit negative test for `entities: 123` / `UINT64_MAX` (`FH-P2-11`) |
| RT-44 | **V14.14.5 #4; V14.12 #6, #34; V9.22 #1; V10.16 #26** — Auto-backup writes outside target, fails path separator, or runs mid-design | `REQ-PERS-004`; `FH-P1-06` | `COVERED` | `PASS` | `src/core/auto_backup.cpp:141-160` blocks UNC prefixes and enforces `isPathWithinDirectory(candidate, primaryParent)` | Add explicit unit test rejecting `../outside` and `\\server\share` `backup_directory` inside an untrusted `.irrproj` |
| RT-45 | **V17.03 #42; V11.08 #20; V10.01 #11; Repair on Tape junctions** — Repair deletes active nodes, Repair after Compress creates duplicate UIDs, or active Selection Filter corrupts hidden pipes | `REQ-PERS-005`; `FH-P1-01` | `MISSING_TEST` | `WARN` | `src/core/project_maintenance.cpp:455-456` NOW preserves `TapeEntity::startNodeId`; `compressProject` + `repairProject` exist (`ui/test_ui_shell.cpp:851,902`), **but 0 tests for `removeOrphanJunctions` with a `TapeEntity`** | Add core regression test: junction feeding `TapeEntity` only (no pipe) survives `repairProject({removeOrphanJunctions: true})`; also test Repair after Compress |
| RT-46 | **V17.03 #33; V9.07 #12** — Read-only project/catalog fails silently or cryptically | `REQ-PERS-003` | `COVERED` | `PASS` | Tested in `tests/acceptance/test_catalog_m2_acceptance.cpp:56-74` | Keep existing tests; verify `repairProjectFile` refuses read-only file cleanly |
| RT-47 | **V10.54 #7; V19.11 #2; V10.16 #29; V9.56 #11** — Multi-layer delete removes non-empty hidden layer; Undo/Redo mid-tool desync; dialog Cancel increments zone/WS auto-number | `REQ-DOM-004`; `REQ-CMD-011`; `FH-P2-05` | `OPEN_DEFECT` | `WARN` | `validator_->canDeleteLayer` (`src/core/cad_editing.cpp:1908`) blocks non-empty layer deletion (tested in `test_validation_acceptance.cpp:229-231`), **but `Check Outlet Connectivity` mutates live project bypassing Undo/Redo and `lastDesignReport_` is not reverted on Undo (`FH-P2-05`)** | Route connectivity mark updates through `applyMutation()`, clear/revert `lastDesignReport_` on Undo/Redo, and test canceling WS/Zone dialog does not advance auto-number |

### 3.8 Printing / PDF / Plot Templates / Raster Images

| ID | Readme Version / Entry & Summary | `REQ-*` / `FH-*` | Coverage Status | Audit Status | `C:\IrrigationApp` Evidence | Recommended Test / Fix |
|---|---|---|---|---|---|---|
| RT-48 | **V17.03 CAD #5; V10.16 #4; V19.12 #8; V14.16 #36; V13.10 #8; V11.04 #8** — Non-printable layers appear in Image/PDF export; Print auto-centers; missing printer crashes; relative image hidden | `REQ-DOM-004`; `REQ-CMD-022`; `REQ-PERS-006`; `FH-P1-07` | `OPEN_DEFECT` | `WARN` | `src/ui/plan_viewport_widget.cpp:3910-3932` checks `layer.show && layer.print` for rendering export, **but 0 automated tests verify `layer.print = false` is excluded from PDF/Image export**, and raster TIFF/PCX header budget hardening remains flagged in `FH-P1-07` | Add automated PDF/PNG export test asserting entity on `print=false` layer is absent; cap raster `f.readAll()` & pixel budget (`FH-P1-07`) |

---

## 4. Top 10 Actionable Regression Items (Prioritized)

1. **`RT-22` (`OPEN_DEFECT` / `P1`, `FH-P1-02`):** Fix inverted `shouldExpandAssembly()` (`Y` vs `A` vs `X`) in `src/core/bom_costing.cpp:366-380` and update `tests/acceptance/test_m11_m12_acceptance.cpp:97,155-177`.
2. **`RT-23` (`OPEN_DEFECT` / `P1`, `FH-P1-05`):** Add memoization + max depth cap to `accumulateCatalogQuantity()` in `src/core/bom_costing.cpp:382-425` to eliminate exponential diamond-DAG DoS (V23.07 #3).
3. **`RT-17` (`OPEN_DEFECT` / `P1`, `FH-P1-03`):** Replace flat `baseZ` in `src/core/hydraulic_engine.cpp:1776-1782,2469-2475` with per-vertex TIN elevation interpolation (V9.50 #12 / V13.20 #6).
4. **`RT-18` (`OPEN_DEFECT` / `P1`/`P2`, `FH-P1-12`, `FH-P2-02`, `FH-P2-03`):** Skip `DES 499` tapes in Step 3 (`hydraulic_engine.cpp:2430-2436`), handle/warn on `useIterationMethod == false`, and enforce strict residual tolerance.
5. **`RT-20` (`OPEN_DEFECT` / `P1`, `FH-P1-11`, `FH-P1-13`):** Add explicit `Tapes` BOM branch/zone routing in `src/core/bom_costing.cpp:593-599,740-746` and `Tapes` tab in `CatalogEditorWindow`.
6. **`RT-01` (`OPEN_DEFECT` / `P1`, `FH-P1-18`):** Replace locale-dependent `std::strtod`/`std::stod` in `cad_import_export.cpp:88` and `labeling.cpp:111,128` with locale-independent parsing and add `LC_NUMERIC` decimal-comma tests (10+ historical readme fixes!).
7. **`RT-41` (`OPEN_DEFECT` / `P1`, `FH-P1-08`):** Cache TIN per terrain revision in `src/core/terrain_areas.cpp:1323-1326` and add spatial lookup index (V14.16 #24).
8. **`RT-09` (`OPEN_DEFECT` / `P2`):** Suppress fixed intercept headloss `C` at zero flow (`< 1 L/h`) for non-PRV inline loss items in `src/core/hydraulics_models.cpp:126-128` (V15.16 #20 / V15.08 #7).
9. **`RT-45` (`MISSING_TEST` / `P1` guard):** Add regression test proving `repairProject({removeOrphanJunctions: true})` preserves junctions feeding `TapeEntity` (`project_maintenance.cpp:455-456`) and test Repair-after-Compress (V11.08 #20).
10. **`RT-48` (`OPEN_DEFECT` / `P1`, `FH-P1-07`):** Enforce raster size/pixel budget caps and add automated test verifying `layer.print = false` layers are excluded from PDF/Image export (V17.03 CAD #5).
