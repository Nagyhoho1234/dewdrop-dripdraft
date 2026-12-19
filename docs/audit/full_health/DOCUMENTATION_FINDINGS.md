# Original Documentation Compliance Audit Findings (Agent A)

- **Audit Scope:** Read-only compliance verification of `C:\IrrigationApp` against primary reference documentation in `C:\IrriCad_RE\extracted\*` (`FQHelp`, `IRRICAD_Standalone_Tutorials`, `A_Simple_Orchard_Design`, `ReleaseNotes`), `docs\SPEC.md`, `docs\DECISIONS.md`, `docs\ROADMAP.md`, `docs\ACCEPTANCE_TESTS.md`, and `docs\M13_TAPE_MATRIX.md`.
- **Companion Matrix:** [`ORIGINAL_DOC_MATRIX.csv`](ORIGINAL_DOC_MATRIX.csv) (`177` total rows: `89` Forward, `88` Reverse covering every unique `REQ-*` ID in `SPEC.md`).
- **Missing Reference Artifact Note:** **No standalone `Readme.txt` exists anywhere under `C:\IrriCad_RE`** (verified via recursive search for `*readme*`). `ReleaseNotes/full_text.md` repeatedly defers minor bug fixes to `Readme.txt` (e.g., lines `1547`, `2087`, `2713`, `3246`), so those patch-level historical regression items are unavailable in this RE package.
- **Methodology Note:** All `PASS` labels in this static documentation audit reflect verified **doc-to-spec-to-code traceability or exact constant/table matches** (`[static audit]`). Runtime behavior execution is performed independently by other audit agents; numerical hypotheses without original reference software outputs remain strictly `NOT_VERIFIED`.

---

## 1. Status Summary Counts (`ORIGINAL_DOC_MATRIX.csv`)

| Status | Overall (`177`) | Forward (`89`) | Reverse (`88`) |
|---|---:|---:|---:|
| `PASS` | `78` | `22` | `56` |
| `WARN` | `41` | `27` | `14` |
| `FAIL` | `12` | `7` | `5` |
| `BLOCKED` | `0` | `0` | `0` |
| `NOT_RUN` | `0` | `0` | `0` |
| `NOT_VERIFIED` | `5` | `4` | `1` |
| `OUT_OF_SCOPE` | `41` | `29` | `12` |
| **Total** | **`177`** | **`89`** | **`88`** |

---

## 2. Prioritized Findings

### P1 — High Severity (Material Spec/Code/Doc Contradictions & Missing Claimed Features)

#### `DOC-F01` — Assembly BOM Usage Codes `Y` / `A` / `X` Are Inverted (M12 / `FQHelp` §3.7.3.1)
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_core` (`bom_costing`), `tests/acceptance`
- **Original Source:** `FQHelp/full_text.md` §3.7.3.1 (lines `8368–8378`):
  - `Y`: **broken down into individual components** in reports.
  - `A`: **listed as a single assembly description**, NOT broken down.
  - `X`: **listed as in `A`**, **PLUS** constituent breakdown at end of report.
- **Spec Citation:** `docs/SPEC.md` `REQ-DOM-011` matches `FQHelp` §3.7.3.1 verbatim.
- **Evidence:** `src/core/bom_costing.cpp:366-380`:
  - `if (usage == "A") return true;` (expands `A`!)
  - `if (usage == "X") return opts.expandUsageXAssemblies;` (replaces single assembly line instead of keeping single line + appending end-of-report breakdown!)
  - `// Usage "Y" or other: keep as single line item. return false;` (does NOT expand `Y`!)
  - `tests/acceptance/test_m11_m12_acceptance.cpp:97, 155-177` **codifies this inversion** (`asmNz.base.usageCode = "A"; // expand in BOM`).
- **Reproduction Path:** Create any assembly (including nozzle assembly `NZ_ASM_FILTERED` in `AC-M12-NZASM`) with `usageCode = "Y"` and generate `BomReportKind::Bom`; the assembly stays unexploded. Set `usageCode = "A"`; it explodes into member items. Set `usageCode = "X"` with `expandUsageXAssemblies = true`; the assembly line disappears instead of appearing alongside an end-of-report breakdown.
- **Action:** Invert `shouldExpandAssembly` to match `FQHelp` §3.7.3.1 / `REQ-DOM-011`, add a dedicated end-of-report breakdown section for `Usage = X`, and fix `test_m11_m12_acceptance.cpp`.

#### `DOC-F02` — M13 Tape BOM Takeoff Billed as Integer `"ea"` & Misfiled Under `"Mainline"`
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_core` (`bom_costing`)
- **Original Source:** `FQHelp/full_text.md` §3.8.2 (lines `8580–8648`); `SPEC.md` `REQ-DOM-050`, `REQ-CALC-007`.
- **Evidence:**
  1. `src/core/bom_costing.cpp:566-593` (`buildBomLines`): `CatalogGroup::Pipes` invokes `computePipeTakeoff` (allowance %, rounding, rolls, `price_basis`), `CatalogGroup::Wires` gets `unitLabel = "m"`, and **`CatalogGroup::Tapes` falls into the `else` branch** with `line.unitLabel = "ea"`, formatted to `0` decimal places (`formatFixed(item.quantity, 0)`), skipping `Extra Allowance %`, `Rounding`, `Roll / Length`, and `price_basis` (`per_length` vs `per_roll`).
  2. `src/core/bom_costing.cpp:695-748` (`classifyEntitiesByZone`): BFS records `PipeEntity` and node entities per zone, but never assigns `TapeEntity` via `startNodeId`; line `745–748` drops **every `TapeEntity` into `"Mainline"`** in `Zone / Mainline BOM`.
  3. `tests/acceptance/test_tapes_m13_acceptance.cpp:146-156` only asserts `item.quantity > 80.0 && item.extendedPrice > 0.0`, missing `unitLabel == "ea"`, missing roll/allowance takeoff, and missing zone grouping.
- **Reproduction Path:** Run `BomReportKind::BomWithCosts` and `BomReportKind::ZoneMainlineBom` on `makeTapeZoneProject(3, false, 20.0)`; inspect tape `unitLabel` (`"ea"`), displayed quantity (rounded integer meters even under `US` feet), and section header (`"Mainline"`).
- **Action:** Add explicit `CatalogGroup::Tapes` takeoff branch (distance unit conversion, `Extra Allowance %`, `Rounding`, `Roll / Length`, `price_basis`), and map `TapeEntity` to its `startNodeId`'s zone in `classifyEntitiesByZone`.

#### `DOC-F03` — M13 Legacy `Tape Factor` Flag (`useIterationMethod = false`) Silently Ignored
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_core` (`hydraulic_engine`, `hydraulics_models`, `validator`)
- **Original Source:** `FQHelp/full_text.md` §2.4.11 (`line 4198`) and §3.8.2 (`lines 8650–8689`), including ALL-CAPS warning: *"DO NOT USE OLD TAPE DATA WITH THE ITERATION METHOD, AS THE RESULTS WILL BE INCORRECT."*
- **Evidence:** `useIterationMethod` is serialized in `catalog_sqlite.cpp:472,497` and `persistence.cpp:1145,1174,1907,2099`, but **never read anywhere in `hydraulic_engine.cpp`, `hydraulics_models.cpp`, or `validator.cpp`**. Both `hydraulic_engine.cpp:1780-1782` and `2477-2478` unconditionally call `solveTapeLateralIteration`.
- **Reproduction Path:** Set `tape.useIterationMethod = false` on a `TapeCatalogItem` with legacy `Tape Factor` parameters and call `runDesign(proj)`. No error or warning fires; the solver silently executes the Iteration model.
- **Action:** Either implement the legacy `Tape Factor` calculation or explicitly block/warn in `validator.cpp` and `hydraulic_engine.cpp` when `useIterationMethod == false`.

#### `DOC-F04` — M13 Missing `CatalogEditorWindow` Tapes UI & Missing Claimed `TapeDialog`
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_ui` (`catalog_editor_window`, `main_window`, `hydraulic_dialogs`)
- **Original Source:** `FQHelp` §2.4.11 & §3.8.2 Fig 3-8 (`page_0200_fig_01.png`); `docs/M13_TAPE_MATRIX.md` line `20`.
- **Evidence:**
  1. `src/ui/catalog_editor_window.cpp` has **0 references** to `CatalogGroup::Tapes` / `Tapes` — users cannot view, add, edit, or delete tapes in the Catalog Editor.
  2. `docs/M13_TAPE_MATRIX.md` row `7` claims "`TapeDialog`, `Hydraulic -> Tape (Dripline)...`", but **no `TapeDialog` exists anywhere in `src/ui/`**. `src/ui/main_window.cpp:1217-1255` opens only a bare `QInputDialog::getDouble(..., "Lateral length (m):", 20.0, ...)`, hardcodes `proj.catalog.tapes.front()`, forces `defaultInletPressureM`, and exposes no tape selector, `Regulated` flag, `Submain Min Pressure`, or polyline bend drawing.
  3. `tests/ui/test_ui_interactive.cpp:332-345` bypasses the menu action and calls `vp->placeTape(tape)` directly.
- **Action:** Implement a `Tapes` section in `CatalogEditorWindow` and a proper `TapeDialog` + interactive polyline tool matching `REQ-DOM-050`; update `M13_TAPE_MATRIX.md` to reflect actual status.

#### `DOC-F05` — M13 `Nominal SDR` Unused in Reports & `Show Flow` (Contradicts `M13_TAPE_MATRIX.md`)
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_core` (`hydraulic_reports`, `terrain_areas`)
- **Original Source:** `FQHelp` §3.8.2 (`lines 8638–8648`): *"This number is only used in the Show Flow function and in the Management reports."*
- **Evidence:** `computeTapeNominalSdrLphPer100m` (`src/core/hydraulics_models.cpp:435-441`) has **zero callers in `src/`** (unit-tested only in `test_tapes_m13.cpp:46-50`). Neither `src/core/hydraulic_reports.cpp` nor `src/core/terrain_areas.cpp:2312-2336` (`computeShowFlowLasso`) contains a single reference to `TapeEntity` or `nominalSdrLphPer100m`, contradicting `docs/M13_TAPE_MATRIX.md` line `19` (`"`ZoneFlow` Nominal SDR"`).
- **Action:** Integrate `TapeEntity` length × `nominalSdrLphPer100m / 100.0` into `computeShowFlowLasso` and `ZoneFlow` report, or correct `M13_TAPE_MATRIX.md`.

#### `DOC-F06` — M13 Missing Mid-Tape Junction & Telescoping Checks (Contradicts `M13_TAPE_MATRIX.md`)
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_core` (`validator`, `hydraulic_engine`)
- **Original Source:** `FQHelp` §2.4.11 (`lines 4200–4205`); `ReleaseNotes` §3.1.1 (`line 1583`, `DES_487`).
- **Evidence:** `docs/M13_TAPE_MATRIX.md` line `16` claims `"warn on mid-tape junctions / telescoping"`. In reality, `validator.cpp:1033-1071` and `hydraulic_engine.cpp:1747-1792` only enforce `DES 499` (direct `ControlValve -> Tape`), `>= 2` vertices, valid `startNodeId`, and known `catalogTapeId`. There are **0 checks** for mid-tape junctions or telescoping diameters.
- **Action:** Add geometric/topological warnings during `Design` when a node/pipe connects to an interior tape vertex or segment, or when unequal tape diameters connect in series.

#### `DOC-F07` — Triaged `MISSING_IN_SPEC` Item `Settings|Design Details -> Misc` Claimed "Implemented" Without UI Fields or Distinct Fields
- **Severity:** `P1` | **Status:** `FAIL` | **Owning Module:** `irrigation_ui`, `irrigation_core` (`plotting`, `persistence`)
- **Original Source:** `FQHelp` §5.9.4 (`#SDATE#`, `#EDATE#`, `#ADATE#`, `#REPCO#`, `#REPNM#`, `#LHRS#`, `#MILE#`, `#ICOST#`, `#LCOST#`, `#MCOST#`, `#TAXR#`, `#SIGNT#`, `#SIGTL#`).
- **Evidence:** `docs/audit/SPEC_COVERAGE.md` §5 lists this item under `"Added to SPEC.md (Implemented)"`. Actual inspection finds:
  - `src/core/persistence.cpp:980-996` persists `labor_hours` and `mileage`, **but `src/ui/` has zero widgets/editors for `laborHours`, `mileage`, or any other Misc Design Details field**.
  - `src/core/plotting.cpp:352-365` silently aliases `#SDATE#`, `#EDATE#`, `#ADATE#` to `currentDateIso`/`designDateIso`, `#REPCO#` to `co.branch`, `#REPNM#` & `#SIGNT#` to `dd.designer`, and `#SIGTL#` to `dd.designDateIso`.
- **Action:** Add UI fields in Design Details settings dialog for `laborHours`, `mileage`, and remaining distinct fields, or narrow `SPEC.md` §9 / `SPEC_COVERAGE.md` §5 truthfully.

---

### P2 — Medium Severity (Documentation Drift, Partial Features & Regression Gaps)

#### `DOC-F08` — Stale Defaults & Contradictions in `SPEC.md` and `DECISIONS.md` vs `FQHelp` Fig 5-117 / Fig 5-119
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `docs`, `irrigation_core` (`project.hpp`)
- **Evidence:**
  1. `FQHelp` Fig 5-119 (`page_0576_fig_01.jpg`) shows **`D.E.M. Grid size = 100`** and **`Max. contours for interpolation = 100`**, whereas `SPEC.md` §5.3 specifies `20 default in [10, 50]` and `include/irrigation/contracts/project.hpp:72-73` defaults to `demGridSizeM = 0.0` and `maxContoursForInterpolation = 20`.
  2. `SPEC.md` §5.4 and `DECISIONS.md` `DEC-07` body still state stale `1.5 m/s / 20 iterations (UNVERIFIED_AGAINST_REFERENCE)`, contradicting `DECISIONS.md` §3 `REF-VER-05` and `project.hpp:68-71` (`2.0 m/s` zone, `1.5 m/s` mainline, `1000` iters, `0.001` factor).
  3. `SPEC.md` §2.2 `REQ-DOM-013` still says `"(nozzle assemblies disallowed in MVP per DEC-13)"`, contradicting reopened M12.
  4. `SPEC.md` §8 (`Explicit Scope Exclusions`) still contains active M13 requirements `REQ-DOM-050` / `REQ-CALC-010` under `REQ-EXCL-001`.
  5. `SPEC.md` §7.2 heading still says `REQ-VAL-001 – REQ-VAL-012` though only `001–010` exist.

#### `DOC-F09` — M13 Solver & Engine Gaps: Flat `baseZ`, Hardcoded `200` Iters, Missing `allowableVariationPct` & Fittings
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core` (`hydraulic_engine`, `hydraulics_models`, `fitting_selection`)
- **Evidence:**
  - `src/core/hydraulic_engine.cpp:1767-1778, 2469-2478` assigns constant `baseZ` from `startNodeId` to all bent tape polyline vertices instead of interpolating terrain elevation along vertices.
  - `src/core/hydraulic_engine.cpp:2478` hardcodes `maxIterations = 200` instead of `project.designParameters.maxVelocityIterations` (`1000`), and `src/core/hydraulics_models.cpp:614-616` relaxes convergence tolerance from `1e-4` to `0.05 m` after loop exhaustion.
  - `src/core/hydraulic_engine.cpp:1785-1792, 2487-2497` updates `actualVariationPct` for tapes but does not populate `minAllowableOutletPressureM`, `maxAllowableOutletPressureM`, or `allowableVariationPct` for tape-only zones.
  - `src/core/fitting_selection.cpp` contains **0 references** to `TapeEntity`.
  - `DES 561` (`FQHelp` §6.12.3 line `27505`: `"No pipe sizes have been enabled for:-"`) is absent from `src/core/`.
  - Note on `FQHelp` §3.8.2 (`line 8619`): `FQHelp` states `Tape Roughness` is *"not actually used in the 'Iteration' method"*, whereas `solveTapeLateralIteration` uses `tapeCat.roughnessC` in Hazen-Williams plus `Kd v²/(2g)`. Document this intentional engineering difference explicitly.

#### `DOC-F10` — M11 Arithmetic Label Syntax Differs From `ReleaseNotes` §3.5.10 (`#UIDOFFSET#` / Brackets)
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core` (`labeling`)
- **Original Source:** `ReleaseNotes/full_text.md` §3.5.10 (`lines 4594–4625`). `FQHelp` contains **0** references to arithmetic label syntax.
- **Evidence:** `src/core/labeling.cpp:995-1065` implements unbracketed `#KEYWORD+[number]#` / `#KEYWORD-[number]#` (matching `SPEC.md` `REQ-PERS-007`), **not** IRRICAD's documented `#UID-[#UIDOFFSET#]#` or bracketed `#UID-[17500]#`.

#### `DOC-F11` — Missing `Outlet Locations (X,Y)` in `DesignSummary` Report
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core` (`hydraulic_reports`)
- **Original Source:** `IRRICAD_Standalone_Tutorials` Fig 4-2 (`page_0016_fig_01.png`), Fig 4-10 (`page_0023_fig_01.png`), Fig 4-28 (`page_0040_fig_01.png`).
- **Evidence:** All three tutorial summary figures include `Outlet Locations (X,Y)` for Minimum and Maximum outlet pressure; `src/core/hydraulic_reports.cpp` has **0 references** to outlet location coordinates.

#### `DOC-F12` — `DEC-19` `symbolSize` Clamped to `1–9` Instead of `1–10`
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core` (`network_layout`)
- **Evidence:** `DECISIONS.md` `DEC-19` specifies `Symbol Size 1–10`, whereas `src/core/network_layout.cpp:1339, 1341` clamps `ws->symbolSize` and `j->symbolSize` to `[1, 9]`.

#### `DOC-F13` — `ReleaseNotes` Regression Gaps: XREF Suppression, `lastDesignReport_` Undo Desync, Negative Assembly Qty
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core` (`cad_import_export`, `validator`), `irrigation_ui` (`main_window`)
- **Evidence:**
  1. `ReleaseNotes` §3.2.12.1 (`lines 2646–2650`): No XREF suppression option or test in `src/core/cad_import_export.cpp` (`0` hits for `xref`).
  2. `ReleaseNotes` §3.1.10 (`lines 2025–2036`): `MainWindow::runHydraulicDesign` (`src/ui/main_window.cpp:2202-2209`) commits atomically via `applyMutation` (so entity sizing + hydraulic results undo together), **but `MainWindow::lastDesignReport_` is cached outside `Project` and is not reverted on Undo**. No dedicated Undo-after-Design UI test exists.
  3. `ReleaseNotes` §3.6.9.2 (`lines 5025–5035`): Negative assembly quantities (cancelling surplus auto-selected fittings) are rejected by `src/core/validator.cpp:269` and skipped by `src/core/bom_costing.cpp:462`.
  4. `ReleaseNotes` §3.6.9.1 (`lines 5015–5023`): Cross-group Valve ↔ Other Hydraulics copy/paste is not implemented.

#### `DOC-F14` — `REF-VER-01`..`REF-VER-04` Remain Unverified Against Original Reference Outputs
- **Severity:** `P2` | **Status:** `NOT_VERIFIED` | **Owning Module:** `irrigation_core` (`hydraulics_models`, `hydraulic_engine`)
- **Evidence:** `tests/acceptance/test_ref_ver_verification.cpp` correctly leaves `REF-VER-01` (SI Hazen-Williams / 3D length), `REF-VER-02` (sector-area intensity), `REF-VER-03` (least-squares valve pressure — note `FQHelp` §6.7.5 line `25200` phrases objective as minimizing squared difference between *average and allowable pressure*, vs `DEC-04`'s mean of nominal + drop), and `REF-VER-04` (end-to-end riser loss parity, though all 15 table rows match Appendix C verbatim) as `NOT_VERIFIED`.
- **Verified Items:** `REF-VER-06` (`DES 602` in `hydraulics_models.cpp:142-171` & `hydraulic_engine.cpp:2303-2311`) and `REF-VAR-01` (`(Max - Min) / Max * 100`, corroborated by Tutorial Figs `4-2`, `4-10`, AND `4-28`) are `PASS` (`DOCUMENT_VERIFIED`).

#### `DOC-F15` — Targeted P2 Items in `SPEC.md` §9 Remain Unimplemented
- **Severity:** `P2` | **Status:** `WARN` | **Owning Module:** `irrigation_core`, `irrigation_ui`
- **Evidence:** Confirmed `0` hits in `src/` for: `INPT 7` (`>150°` variable arc warning), `INPT 8` (cosmetic fixed arc warning), `Autohead` spacing/arc warnings, `Change` dialog catalog link colors (bold black/green/red), `Combine Pipe Labels` `****` placeholder, and parent-move line-label deletion. Also `Help` menu (`MIS-10`) implements only `About`, omitting `Release Notes`, `Help Topics`, `Web`, and `Support Forum`.

---

### P3 — Low Severity (Audit Accounting & Classification Hygiene)

#### `DOC-F16` — `SPEC_COVERAGE.md` §5 Triage Table Arithmetic & Classification Errors
- **Severity:** `P3` | **Status:** `WARN` | **Owning Module:** `docs/audit`
- **Evidence:** Direct count of `docs/audit/SPEC_COVERAGE.md` shows **`45` table rows** containing `MISSING_IN_SPEC` (`44` pure + `1` note on `REQ-CMD-021` L337). §5 claims `44` total (`11` impl + `8` P2 + `7` DEC-20 + `4` DEC-21 + `6` DEC-22 + `8` DEC-23), yet the itemized citations actually list `9` P2 rows, `7` DEC-22 rows, and `10` DEC-23 rows. Additionally, **`Catalog Editor Recent File List` (`MIS-34`)** is misclassified under `DEC-20` (*"Legacy/Obsolete File Formats"*) despite being an editor MRU UX item.

---

## 3. Summary of the 6 Verification Mandates

1. **44 (+1 note = 45 rows) `MISSING_IN_SPEC` items:** All 45 audited individually (`MIS-01`–`MIS-45`). Of the items claimed `"Implemented"`, `MIS-06` (`Recent Files`), `MIS-09` (`User Tools`), `MIS-31`/`MIS-32` (`Zone/Mainline Design Full & Pipe Reports`), `MIS-39` (15-row `C` table), and `MIS-42` (`Check Outlet Connectivity`) exist in code; `MIS-10` (`Help` menu) is `About`-only; and **`MIS-15` (`Design Details -> Misc`) fails** due to zero UI fields and aliased keywords.
2. **M13 Dripline/Tape (`REQ-DOM-050`, `REQ-CALC-010`):** Core schema, Eurodrip Fig 3-8 fixture, `DES 499`, and emitter-by-emitter solver exist, **but 5 `FAIL`-level gaps remain** (`useIterationMethod = false` ignored, BOM billed as `"ea"` & misfiled under `Mainline`, no Catalog Editor Tapes tab / no `TapeDialog`, `Nominal SDR` unused in reports/`Show Flow`, no mid-tape junction/telescoping checks) plus `WARN` gaps (flat `baseZ`, hardcoded `200` iters, missing `allowableVariationPct`, no `DES 561`, no fitting selection).
3. **M11 & M12:** M11 unbracketed arithmetic labels work (`PASS`) with a syntax delta vs `ReleaseNotes` §3.5.10 `#UID-[#UIDOFFSET#]#` (`WARN`). M12 permits nozzle assemblies with cycle detection and persistence (`PASS`), **but `Y`/`A`/`X` BOM usage codes are critically inverted in `bom_costing.cpp:366-380` and `test_m11_m12_acceptance.cpp` (`FAIL`)**.
4. **`REF-VER-01..06` & `REF-VAR-01`:** `REF-VER-06` (`DES 602`) and `REF-VAR-01` (`(Max - Min)/Max * 100`, now confirmed on Tutorial Fig `4-28` too!) are `PASS` (`DOCUMENT_VERIFIED`); `REF-VER-05` has doc drift vs `FQHelp` Fig 5-119 (`DEM Grid = 100`, `Max Contours = 100`); `REF-VER-01..04` remain honestly `NOT_VERIFIED`.
5. **`ReleaseNotes` Historical Regressions:** Mapped across `RN-01`–`RN-16` covering DWG/DXF XREF/color map, LibreDWG, PRV min loss, `DES 487`/`557`, negative assembly qty, Undo-after-Design (`lastDesignReport_` desync), atomic abort, `DBS5-3022`, `#UIDOFFSET#`, CDT/TIN out-of-domain, read-only guard, and cross-group copy/paste.
6. **`REQ-EXCL-*` Exclusions:** `REQ-EXCL-002`–`013` carry valid explicit decisions (`DEC-01`, `DEC-14`, `DEC-20`–`23`, `SPEC` §8) and remain strictly `OUT_OF_SCOPE` (no irrigation blocks, pivots, Link, or flushing manifolds pulled into scope). Only `REQ-EXCL-001` is flagged `WARN` because reopened M13 (`REQ-DOM-050`/`REQ-CALC-010`) still sits under the `Explicit Scope Exclusions` heading in `SPEC.md` §8.
