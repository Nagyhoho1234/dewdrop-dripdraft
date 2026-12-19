# Code Health & Architecture Audit (`CODE_HEALTH.md`)

**Auditor:** Agent B — Implementation and Architecture Health Auditor (read-only)  
**Scope:** `include/`, `src/`, `CMakeLists.txt`, `resources/`, `docs/ARCHITECTURE.md`, `docs/SPEC.md`, `docs/DECISIONS.md`  
**Evidence Policy:** All claims verified directly from primary source files. `PROGRESS.md` and prior `docs/audit/*` reports were NOT treated as proof. No build or test execution was performed by Agent B; requirements whose code exists without concrete static defects are marked `NOT_VERIFIED` rather than `PASS`.

---

## 1. Executive Summary & Status Counts

### `IMPLEMENTATION_MATRIX.csv` Status Counts (86 rows total, 0 invalid statuses)
| Status | Count | Meaning |
|---|---:|---|
| `PASS` | 0 | Runtime verification not performed by Agent B (static audit only) |
| `WARN` | 35 | Implemented with partial gaps, UI wiring omissions, inconsistencies, or non-atomic export paths |
| `FAIL` | 11 | Concrete missing, broken, or contradictory implementation (`REQ-DOM-011`, `REQ-DOM-013`, `REQ-DOM-034`, `REQ-DOM-035`, `REQ-DOM-040`, `REQ-DOM-050`, `REQ-CMD-011`, `REQ-CMD-023`, `REQ-CALC-007`, `REQ-PERS-005`, `REQ-EXCL-001`) |
| `BLOCKED` | 0 | — |
| `NOT_RUN` | 0 | — |
| `NOT_VERIFIED` | 28 | Code implemented with no concrete static defect found; runtime/reference verification deferred to build/test & reference-comparison auditors |
| `OUT_OF_SCOPE` | 12 | Explicit scope exclusions (`REQ-EXCL-002`–`REQ-EXCL-013`) |

### Clean Architectural Boundaries Verified
- **Public contracts (`include/irrigation/contracts/*.hpp`)**: Zero `#include` leaks of Qt, `nlohmann/json`, `sqlite3`, or `libredwg` (`Select-String` returned 0 hits).
- **`src/core/` Qt independence**: Zero Qt headers or Qt types referenced in `src/core/` (all `q*` matches were local math/flow variables `qCumM3s`, `qty`, `qp`, `qDeg`, `<queue>`).
- **Third-party library isolation (`src/core/CMakeLists.txt`)**: `nlohmann_json::nlohmann_json`, `unofficial::sqlite3::sqlite3`, and `unofficial::libredwg::libredwg` are all linked `PRIVATE` to `irrigation_core`.
- **No `TODO`/`FIXME`/`HACK`/`XXX`/`STUB` comments** found anywhere in `include/` or `src/`.
- **Icon assets**: `resources/icons/light/` = 72 files, `resources/icons/dark/` = 72 files (matches `ARCHITECTURE.md` claim).
- **M11 Arithmetic labels**: Documented grammar (`#KEYWORD+[number]#`, `#KEYWORD-[number]#`, optional `;step`) IS genuinely implemented in `src/core/labeling.cpp:950-1045`.
- **Binary DWG**: Native binary `.dwg` import & export via LibreDWG 0.13.3 IS implemented in `src/core/cad_import_export.cpp:2431-3070` with per-entity unsupported warnings (`REQ-PERS-006`).
- **Core JSON & SQLite round-trip**: `DesignParameters` (FQHelp defaults), `DesignDetails` (`labor_hours`/`mileage`), `TapeEntity`, `CatalogGroup::Tapes`, and `unknownData` all serialize and deserialize cleanly in `persistence.cpp` and `catalog_sqlite.cpp`.

---

## 2. Structured Findings (Severity-Tiered)

### P1 — Critical Correctness, Data-Loss & Core-Feature Failures

#### F-01: `File -> Repair` Deletes Non-Permanent Junctions Feeding `TapeEntity`s (Data Loss)
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** `src/core/project_maintenance.cpp`
- **Evidence:** `src/core/project_maintenance.cpp:444-456` — `repairProject()` step 6 (`options.removeOrphanJunctions`) builds `usedHydraulicNodes` only from `PipeEntity::startNodeId`/`endNodeId` and completely ignores `TapeEntity::startNodeId`.
- **Reproduction Path:** Place a non-permanent `HydraulicJunctionEntity`, connect a `TapeEntity` whose `startNodeId` references that junction (no `PipeEntity` attached, or after pipe removal), run `File -> Repair` with `removeOrphanJunctions = true`. The junction is deleted silently, dangling `tape->startNodeId`.
- **Note:** `compressProject()` at line 584 *does* remap `tape->startNodeId`, so the omission is specific to `repairProject()`.

#### F-02: `bom_costing.cpp::shouldExpandAssembly()` Inverts Usage Codes `Y` and `A` and Breaks `X`
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** `src/core/bom_costing.cpp`
- **Evidence:**
  - `docs/SPEC.md` `REQ-DOM-011` specifies: `Y` = enabled, **explode** into constituent parts; `A` = enabled, **list as single assembly line item**; `X` = enabled, **list as single assembly line item plus constituent breakdown at end of report**.
  - `src/core/bom_costing.cpp:366-380`:
    - `if (usage == "A") return true;` (explodes!)
    - `if (usage == "X") return opts.expandUsageXAssemblies;` (explodes *in-place*, replacing the parent item rather than emitting parent + end-of-report breakdown!)
    - `// Usage "Y" or other: keep as single line item. return false;`
- **Reproduction Path:** Create an assembly item with `usageCode = "Y"` (or `"A"`), place it in a project, and generate any BOM report. `Y` appears as a single line item while `A` explodes.

#### F-03: M13 `TapeEntity` & `CatalogGroup::Tapes` Missing Across 8 Core & UI Subsystems
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** Multiple (`catalog_editor_window`, `main_window`, `geometry_cad`, `cad_editing`, `terrain_areas`, `cad_dialogs`, `fitting_selection`, `plotting`, `hydraulic_reports`)
- **Evidence (verified via repo-wide scan comparing `PipeEntity`/`CatalogGroup::Pipes` vs `TapeEntity`/`CatalogGroup::Tapes`):**
  1. `src/ui/catalog_editor_window.cpp:85-105` — No `Section::Tapes`; users cannot create, view, edit, or delete tape catalog items.
  2. `src/ui/main_window.cpp:1217-1255` — `Tape (Dripline)...` action hardcodes `proj.catalog.tapes.front()`, prompts only for raw `"Lateral length (m):"` via `QInputDialog::getDouble` (ignores active units), and always creates a 2-point horizontal segment (no catalog picker, inlet pressure, regulation flag, submain min pressure, or polyline bends).
  3. `src/core/geometry_cad.cpp:895-920` (and lines 173, 346, 1016) — `TapeEntity` omitted from `computeEntityBounds`, `computeProjectBounds`, and snap geometry (`Zoom All` ignores tapes; snaps ignore tape vertices).
  4. `src/core/cad_editing.cpp:865-915` (and lines 177, 322, 1019, 1173, 2074) — `TapeEntity` omitted from hit testing, selection, `moveEntityInPlace`, `rotateEntityInPlace`, copy, and delete guards.
  5. `src/core/terrain_areas.cpp` (0 occurrences of `Tape`/`nominalSdr`) — `nominalSdrLphPer100m` is never included in `Show Flow` lasso or `Irrigation Area` precipitation/run-time calculations.
  6. `src/ui/cad_dialogs.cpp:220-236` — `SelectionFilterDialog` omits `EntityType::Tape` (lists only 17 entity types).
  7. `src/core/fitting_selection.cpp` (0 occurrences), `src/core/plotting.cpp` (0 occurrences), `src/core/hydraulic_reports.cpp` (0 occurrences) — no tape inlet fittings, plot legend entries, or tabular tape report rows.
  8. `src/core/project_maintenance.cpp:444-456` — see F-01.

#### F-04: `CatalogEditorWindow` Lacks Essential Editing Workflows (Assemblies, Ports, Linked Nozzles, Visuals, Find/Replace, Units, SQL Query)
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** `src/ui/catalog_editor_window.cpp`
- **Evidence:**
  - `catalog_editor_window.cpp:705-717, 1318-1330`: `isAssemblyCheck_` is a bare checkbox with NO UI to inspect, add, remove, or reorder `assemblyMembers` (or `pipeLengthUnit`), no `New/Edit/Finish Assembly` workflow, and no guard disabling `isAssembly` on `Pipes`/`Wires`.
  - `catalog_editor_window.cpp:763-888, 1456-1482`: `Couplers`, `Tees`, `Crosses` show read-only `portSummaryLabel_`; `Valves`, `OtherHydraulics`, `Pumps`, `Outlets`, `OutletConnectors`, `LateralTakeOffs`, `Elbows` omit `ConnectionPort` fields entirely.
  - `catalog_editor_window.cpp:816-839, 2608-2622`: `PageOutlets` edits `defaultNozzleId` only — no UI to add/remove `linkedNozzleIds` or edit `flowToleranceAbove/BelowPct` and `pressureToleranceAbove/BelowPct`.
  - No `VisualStyle` editor (symbol, size, color, line type, `useSymbolColors`).
  - No `Find`/`Replace` dialog, no `Units` dialog, no SQL `Query` editor (only `BulkPriceUpdateDialog` exists at line 2461).
- **Reproduction Path:** Open `CatalogEditorWindow`, select any Outlet, Valve, Coupling, or Assembly item — required domain fields cannot be authored in the UI.

#### F-05: Missing Placement Dialogs & Properties Editing for `Pump`, `MiscHydraulic`, `Controller`, `Light`, `MiscElectrical`, and All Post-Placement Hydraulic Entities
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** `src/ui/plan_viewport_widget.cpp`, `src/ui/hydraulic_dialogs.hpp`, `src/ui/cad_dialogs.cpp`
- **Evidence:**
  - `src/ui/plan_viewport_widget.cpp:1776-1799`: `PlanTool::PlacePump` inserts a default-constructed `PumpEntity` with empty `catalogPumpId`.
  - `src/ui/plan_viewport_widget.cpp:1800-1823`: `PlanTool::PlaceMiscHydraulic` inserts a default-constructed `MiscHydraulicEntity` with empty `catalogItemId` and `std::nullopt` `targetDownstreamPressureM` (PRV cannot be configured).
  - `src/ui/hydraulic_dialogs.hpp:1-230`: No `PumpDialog`, `MiscHydraulicDialog`, `TapeDialog`, `ControllerDialog`, `LightDialog`, or `MiscElectricalDialog`.
  - `src/ui/cad_dialogs.cpp:365-483` & `src/ui/main_window.cpp:3288-3293`: `EntityPropertiesDialog` only edits `Layer` (all types) and `Color`/`LineWidth`/`Z-Order`/`Rectangle`/`Text` (geometric primitives). Placed `WaterSupply`, `Pipe`, `Tape`, `ControlValve`, `Outlet`, `Pump`, `MiscHydraulic`, `HydraulicJunction`, `IrrigationArea`, `Contour`, `SpotHeight`, and all Electrical entities cannot be edited after placement, and there is no `[Show Fittings]` button or `userAttributes` field.

#### F-06: `MainWindow` Missing Core `IGeometryEditor` Tools & Hardcodes Transform Parameters
- **Severity:** P1 | **Status:** `FAIL` | **Owning Module:** `src/ui/main_window.cpp`
- **Evidence (`src/ui/main_window.cpp:959-1162`):**
  - `breakEntity`, `trimEntity`, `extendEntity`, `resizeEntity`, and `changeType` exist in `src/core/cad_editing.cpp` but are **never wired** in `src/ui/`.
  - `Copy Array` (`main_window.cpp:1072`) hardcodes spacing `(2.0, 2.0)`.
  - `Copy Mirror` (`main_window.cpp:1084`) hardcodes mirror axis `(0,0) -> (0,1)`.
  - `Rotate` (`main_window.cpp:1022`) hardcodes pivot `(0,0)`.
  - `Copy Offset` (`main_window.cpp:1100`) hardcodes `side = true`.
  - `Delete Type` (`main_window.cpp:1145`) only matches `layerName` (ignores all other `ChangeTypeMatchSpec` predicates).

---

### P2 — Important Functional, Persistence, Error-Handling & Consistency Defects

#### F-07: `const_cast` Mutates Live `Project` Outside `applyMutation` / Undo-Redo
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/main_window.cpp`
- **Evidence:** `src/ui/main_window.cpp:1287` — `Check Outlet Connectivity` executes:
  ```cpp
  const auto res = designEngine_->runDesign(
      const_cast<irrigation::core::Project&>(service_->currentProject()), opts);
  ```
- **Risk:** Bypasses `IProjectService::applyMutation`, breaks `const` contract, can silently mutate project state/diagnostics without marking the document dirty or recording an undo entry.

#### F-08: M13 Tape Hydraulics Flattens Polyline Elevations & Ignores Legacy Tape Factor Mode
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/core/hydraulic_engine.cpp`, `src/core/hydraulics_models.cpp`
- **Evidence:**
  - `src/core/hydraulic_engine.cpp:2465-2474`: Sets every vertex `Z` in `verts3d` to `baseZ` (start node elevation) instead of interpolating terrain elevation at bends/tail.
  - `src/core/hydraulic_engine.cpp:2475`: Calls `solveTapeLateralIteration(...)` unconditionally without checking `tapeEnt->useIterationMethod` or `tCat->useIterationMethod` (legacy Tape Factor fields `legacyConstant`, `legacyLengthFactor`, `legacyPressureFactor`, `legacySlopeFactor` are dead data).

#### F-09: `CatalogEditorWindow` Delete Lacks Referential-Integrity Guards & Add Allows Duplicate Keys
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/catalog_editor_window.cpp`
- **Evidence:**
  - `catalog_editor_window.cpp:2210-2258`: `onDeleteItemTriggered()` erases directly from `cat.<group>` vectors without checking references from `assemblyMembers`, `outlets.linkedNozzleIds`/`defaultNozzleId`, `PipeFittingMatchEntry::pipeType`, or `SupplierMultiplierEntry::supplierCode` (violates `REQ-DOM-014` and leaves dangling catalog IDs).
  - `catalog_editor_window.cpp:2174-2189`: `onAddItemTriggered()` inserts hardcoded `"PVC"` / `"GENR"` rows into `pipeFittingMatches` / `supplierMultipliers` with no uniqueness check.

#### F-10: `OutletConnectorCatalogItem::heightAboveGroundM` Spinbox Blocks Negative Subsurface Heights
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/catalog_editor_window.cpp`
- **Evidence:** `catalog_editor_window.cpp:868` — `connHeightSpin_ = makeDoubleSpin(connPage, 0.0, kMaxNumericValue, 3);` (`min = 0.0`), rejecting `< 0` subsurface connector heights specified by `REQ-DOM-022`.

#### F-11: Five `MainWindow` Settings Objects Are In-Memory Only (Not Persisted Across Save/Reload)
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/main_window.hpp`, `src/ui/main_window.cpp`
- **Evidence:** `src/ui/main_window.hpp:318-323`:
  - `importExportSettings_`
  - `labelSettings_`
  - `activePlotTemplate_`
  - `pressureMarkerSettings_`
  - `costingReportOptions_`
  - Also `lastDesignReport_` and `lastFittingReport_` are not stored/rehydrated in `.irrproj` (only `lastDesignDiagnostics` and per-pipe `hydraulicResult` persist).

#### F-12: Missing Settings Dialogs for User Origin, Per-Quantity Units, Auto-Backup, Grid/Ortho/Snap Tolerances & Project Metadata
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/main_window.cpp`
- **Evidence:** `src/ui/main_window.cpp:1491-1540` — Settings menu only exposes `Layers`, `Label Settings`, `Import/Export Settings`, `Miscellaneous Settings` (design size + base symbol size), `Running Snaps`, `Units` (US/Metric presets only), and `Theme`. No UI exists to edit `userOriginEnabled`/`userOrigin`, per-quantity units/`statusBarPrecision`, `autoBackup` settings, `gridSpacingX/Y`/`orthoAngleDeg`/`snapTolerancePaperMm`, or `metadata.client`/`company`/`designDetails` (`labor_hours`, `mileage`).

#### F-13: Non-Atomic File Output Paths (Partial / Corrupted Files on Failure)
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/ui/plot_dialogs.cpp`, `src/ui/raster_codec.cpp`, `src/core/cad_import_export.cpp`
- **Evidence:**
  - `src/ui/plot_dialogs.cpp:1004-1055` (`exportPlanToPdf`): Writes directly via `QPdfWriter(filePath)` — failure leaves a truncated/corrupt PDF and overwrites any prior file. Also omits PDF compression control, font embedding control, and open/permissions passwords (`REQ-CMD-022`).
  - `src/ui/raster_codec.cpp:656-705` (`saveRasterImageFile`): Writes directly via `image.save(filePath)` (PNG/BMP/JPG) and `QFile::WriteOnly | QFile::Truncate` (TIFF/WMF).
  - `src/core/cad_import_export.cpp:292-302` (`atomicWriteBytes`) & `3058-3068` (`exportDwg`): When initial `rename` fails, fallback explicitly calls `std::filesystem::remove(targetPath)` *before* retrying `rename(tmpPath, targetPath)`; if the second rename fails, the original file is permanently deleted.

#### F-14: `bom_costing.cpp` `pipeLengthUnit` Conversion & `vector` WMF Export Gaps
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** `src/core/bom_costing.cpp`, `src/core/cad_import_export.cpp`
- **Evidence:**
  - `src/core/bom_costing.cpp:415`: `if (member.group == CatalogGroup::Pipes && member.pipeLengthUnit.has_value())` omits `CatalogGroup::Tapes`.
  - `include/irrigation/contracts/cad_import_export.hpp:17-25` & `src/core/cad_import_export.cpp:3294-3312`: `VectorFileFormat` has no `Wmf` entry (only rasterized WMF is written via `raster_codec.cpp`).

#### F-15: Silent Error Suppression (`catch (...)` and 42 `(void)` Discards)
- **Severity:** P2 | **Status:** `WARN` | **Owning Module:** Multiple
- **Evidence:**
  - Catch-all handlers: `src/core/catalog_sqlite.cpp:883` (returns `ParseError` on `stoul` failure — acceptable, though `catch (const std::exception&)` is cleaner); `src/core/labeling.cpp:116, 133, 155` (three `catch (...)` blocks).
  - Meaningful `(void)` discards (42 total across `src/`), notably:
    - `src/ui/main_window.cpp:2186` (`applyMutation` recording design diagnostics)
    - `src/ui/main_window.cpp:3836, 4378` (`applyMutation`)
    - `src/ui/plan_viewport_widget.cpp:1750, 1761, 1768, 1774, 2333` (`placeWaterSupply`, `placePipeSegment`, `placeControlValve`, `placeOutlet`, `deleteSelectedEntities`)
    - `src/core/cad_editing.cpp:2002` (`applyLayerGroup`)
    - `src/core/fitting_selection.cpp:1865` (`derivePipePort`)
    - `src/core/cad_import_export.cpp:2831, 2861, 2865` (`ensureDwgLayer`, `dwg_add_BLOCK`, `dwg_add_ENDBLK`)
    - `src/ui/layer_manager_dialog.cpp:139, 153` (`setLayerVisibility`, `setLayerPrintable`)

---

### P3 — Documentation Drift, Maintainability & Minor Issues

#### F-16: SQLite Catalog Migration Function Is a No-Op Stub & Project Schema Only Accepts v1
- **Severity:** P3 | **Status:** `WARN` | **Owning Module:** `src/core/catalog_sqlite.cpp`, `src/core/persistence.cpp`
- **Evidence:** `src/core/catalog_sqlite.cpp:897-905` (`runMigrationsIfNeeded(sqlite3* /*db*/, std::uint32_t fromVersion)`) rejects any version other than `1` with `UnsupportedSchemaVersion`. `src/core/persistence.cpp:2491` similarly rejects any `schema_version != 1`. Acceptable while v1 is the only released version, but no legacy upgrade path is tested or wired.

#### F-17: Inconsistent `QSettings` Construction
- **Severity:** P3 | **Status:** `WARN` | **Owning Module:** `src/ui/import_repair_dialogs.cpp`
- **Evidence:** `src/ui/import_repair_dialogs.cpp:518, 539` uses default `QSettings settings;`, whereas `src/ui/design_dialogs.cpp:283, 387` and `src/ui/main_window.cpp:886` pass explicit `("IrrigationApp", "IrrigationApp")`. Works via `src/app/main.cpp:8-9`, fragile in test harnesses.

#### F-18: Stale `docs/ARCHITECTURE.md` and Internal `docs/SPEC.md` Contradiction
- **Severity:** P3 | **Status:** `WARN` | **Owning Module:** `docs/ARCHITECTURE.md`, `docs/SPEC.md`
- **Evidence:**
  - `docs/ARCHITECTURE.md:57-58` still says **"All 17 catalog group schemas"** and **"All 17 entity structs"** (actually **18** each after adding `Tapes`/`Tape`).
  - `docs/ARCHITECTURE.md:208-209` canonical enum string lists omit `"tapes"` and `"tape"`.
  - `docs/ARCHITECTURE.md:242` JSON example for `metadata.design_details` omits `"labor_hours"` and `"mileage"`.
  - `docs/ARCHITECTURE.md:72` says `labeling.hpp` has **`(DEC-13 arithmetic deferred)`** despite M11 implementation.
  - `docs/ARCHITECTURE.md:102` says M11/M12/M13 are reopened/pending without marking implemented vs partial status.
  - `docs/ARCHITECTURE.md` diagram mentions `CanvasPlaceholderWidget` (superseded by `PlanViewportWidget`).
  - `docs/ARCHITECTURE.md` Hard Boundary Rules 1 & 4 reference `include/application/core/`, which contains only a 3-line `README.md`.
  - `docs/SPEC.md:246` (§5.4) still states provisional defaults `1.5 m/s` and `20 iterations`, contradicting `docs/SPEC.md` §9, `docs/DECISIONS.md` (`REF-VER-05`), and `include/irrigation/contracts/project.hpp:68-71` (`2.0 m/s` zone, `1.5 m/s` mainline, `1000` iters, `0.001` factor).

---

## 3. Architectural Maintainability Assessment

Actual total line counts (including blank lines and comments) of the 10 largest source files:

| Total Lines | File | Maintainability Concern |
|---:|---|---|
| 4,844 | `src/ui/main_window.cpp` | God object: mixes menu wiring, inline lambdas, tool dispatch, design/report/BOM/label/plot/import/repair orchestration, settings state, and auto-backup timer. |
| 3,980 | `src/ui/plan_viewport_widget.cpp` | Combines rendering, hit testing, snapping, drafting state machine, hydraulic placement, zoom/pan, and print painter export in one file. |
| 3,632 | `src/core/cad_import_export.cpp` | Bundles DXF, binary DWG (LibreDWG), SHP/DBF, MIF/MID, CSV/XYZ, UTM projection, raster path import, 2-point scaling, and entity conversion. |
| 2,766 | `src/ui/catalog_editor_window.cpp` | Monolithic UI managing 19 sections, stacked forms, manual switch dispatch per section, and inline mutation lambdas — directly contributing to `Section::Tapes` and port/assembly editor omissions. |
| 2,705 | `src/core/persistence.cpp` | Single-file hand-written JSON serializer/deserializer for all 18 entity types, 18 catalog groups, and all project structs. |
| 2,557 | `src/core/hydraulic_engine.cpp` | Combines topology parsing, collinear stripping, pipe sizing, looped network Newton solver, mainline sweep, valve/PRV propagation, and M13 tape dispatch. |
| 2,388 | `src/core/terrain_areas.cpp` | TIN triangulation, simplification, polygon ops, area run-time partitioning, arc alignment, and `Show Flow` lasso. |
| 2,198 | `src/core/network_layout.cpp` | Hydraulic/electrical placement, pipe splitting, rubberband move, live flow, `Sprayline`, `Autohead`, `ConnectOutlets`. |
| 2,121 | `src/core/fitting_selection.cpp` | Collinear cleanup, 1/2/3/4-port combinatorial search, manual/batch overrides. |
| 2,092 | `src/core/cad_editing.cpp` | Selection engine, hit testing, filter, transforms, Break/Trim/Extend, layer/group/view management. |

### Key Structural Risk
The dominant root cause behind the **M13 `TapeEntity` omissions (F-03)** and **UI wiring gaps (F-04, F-05, F-06)** is **unexhausted variant/enum dispatch across giant monolithic files** (`std::visit` / `if constexpr` chains with silent fallthrough instead of compile-time exhaustive visitors, and duplicated manual `switch(Section)` tables in `CatalogEditorWindow`). Adding `EntityType::Tape` and `CatalogGroup::Tapes` compiled cleanly without forcing updates in `geometry_cad.cpp`, `cad_editing.cpp`, `terrain_areas.cpp`, `project_maintenance.cpp`, `SelectionFilterDialog`, or `CatalogEditorWindow`.

### Recommended Priority Order (for remediation planning — NOT performed here)
1. **P1 Data Loss:** Fix `project_maintenance.cpp:444-456` to include `TapeEntity::startNodeId` in `usedHydraulicNodes`.
2. **P1 Correctness:** Fix `bom_costing.cpp:366-380` `Y`/`A`/`X` assembly expansion logic to match `SPEC.md` `REQ-DOM-011`.
3. **P1 Feature Completeness:** Wire `TapeEntity`/`CatalogGroup::Tapes` through `geometry_cad`, `cad_editing`, `terrain_areas`, `SelectionFilterDialog`, and `CatalogEditorWindow`; add placement/properties dialogs for `Pump`, `MiscHydraulic`, `Tape`, `Electrical`, and post-placement `EntityPropertiesDialog`.
4. **P1 UI Parity:** Add assembly member editor, port editors, `linkedNozzleIds`, `VisualStyle`, `Find`/`Replace`, `Units`, `User Origin`, `AutoBackup`, and `Break`/`Trim`/`Extend`/`Resize`/`ChangeType` dialogs.
5. **P2 Robustness:** Remove `const_cast` in `main_window.cpp:1287`; interpolate terrain Z along tape vertices; persist MainWindow settings in `.irrproj`; make PDF/image/DWG overwrite paths safe against partial/deleted files; fix `connHeightSpin_` min to allow negative subsurface heights.
6. **P3 Hygiene:** Refactor monolithic files with exhaustive `std::visit` helpers and reconcile `docs/ARCHITECTURE.md` + `docs/SPEC.md:246`.
