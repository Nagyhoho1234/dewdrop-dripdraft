# Architecture & Module Boundaries

This document defines the module boundaries, public contracts, packaging/licensing architecture, and canonical `.irrproj` persistence schema for **IrrigationApp** (current repository state through Milestones M1–M13). All implementation work must conform to this document and the public headers under `include/irrigation/contracts/`.

---

## 1. Layering & Module Boundaries

```text
+-------------------------------------------------------------------+
|  src/app/ (irrigation_app executable, Qt 6 Widgets)               |
|    - QApplication startup, theme init, splash, MainWindow         |
+---------------------------------+---------------------------------+
                                  |
+---------------------------------v---------------------------------+
|  src/ui/ (irrigation_ui static lib, Qt 6 Core/Gui/Widgets)        |
|    - MainWindow, CanvasPlaceholderWidget, menus, status bar       |
|    - Depends on include/irrigation/contracts/ AND                 |
|      include/irrigation/ui/theme_contract.hpp                     |
+----------------+--------------------------------+-----------------+
                 |                                |
+----------------v----------------+  +------------v-----------------+
| src/ui/style/ (irrigation_style |  | src/core/ (irrigation_core   |
| static lib, Qt 6 Widgets + Svg) |  | static lib, PURE C++20)      |
| - Themes, palettes, QSS         |  | - Domain model, units,       |
| - Icon registry & SVG assets    |  |   layers, catalog,           |
| - Splash screen & About dialog  |  |   validation, JSON           |
| - Embeds :/branding, :/icons,   |  |   persistence, auto-backup   |
|   :/themes via qt_add_resources |  | - NO Qt dependencies         |
+---------------------------------+  +------------------------------+

tests/
  common/test_harness.hpp   - Lightweight C++20 test macros (Lead-owned)
  core/                     - Core unit tests (Agent A)
  acceptance/ + fixtures/   - Acceptance tests through public contracts (Agent C)
  testdata/ (root testdata) - Concrete .irrproj JSON fixtures (Agent C)
  ui/                       - Offscreen Qt6::Test shell smoke tests (Lead)
```

### Hard Boundary Rules
1. **`irrigation_core` is strictly Qt-independent.** No `Q*` header, Qt macro, or Qt CMake target may be linked or included from `include/irrigation/contracts/`, `include/application/core/`, or `src/core/`.
2. **Public contracts expose only C++20 STL.** `nlohmann/json.hpp` is a `PRIVATE` dependency of `irrigation_core` and never leaks into public headers.
3. **UI contains no core logic.** `irrigation_ui` interacts with domain state exclusively through `irrigation::core::IProjectService` and value types from `include/irrigation/contracts/`.
4. **Acceptance tests target public contracts only.** No acceptance test includes internal headers from `include/application/core/` or `src/core/`.

---

## 2. Public Contract Headers (`include/irrigation/contracts/`)

Owned exclusively by the Lead. Changes require an explicit request to the Lead.

| Header | Responsibility |
|---|---|
| `types.hpp` | `EntityId`, `CatalogItemId`, `Point2D`, `Point3D`, `ColorRgba`, `RunTimeDuration`, `UnknownData`, `ErrorCode`, `Diagnostic`, `Result<T>`, `Status` |
| `units.hpp` | `UnitPreset`, unit enums, `UnitSettings`, unit conversion functions, symbol/label helpers |
| `layers.hpp` | 16 built-in `BuiltInLayerId` values, `Layer`, `LayerGroup`, `SavedView`, `CurrentLayerOverrides`, helpers |
| `catalog.hpp` | All 18 catalog group schemas (`Pipes`, `Tapes`, `Valves`, `OtherHydraulics`, `Pumps`, `Outlets`, `Nozzles`, `OutletConnectors`, `LateralTakeOffs`, `Couplers`, `Elbows`, `Tees`, `Crosses`, `Wires`, `Controllers`, `Lights`, `OtherElectrics`, `Miscellaneous`), `ConnectionPort`, `portsCanMate()`, `AssemblyMember`, `PipeFittingMatchEntry`, `SupplierMultiplierEntry`, `CatalogSnapshot` |
| `entities.hpp` | All 18 entity structs (`WaterSupply`, `Pipe`, `Tape`, `ControlValve`, `Outlet`, `Pump`, `MiscHydraulic`, `HydraulicJunction`, `IrrigationArea`, `Contour`, `SpotHeight`, `Wire`, `Controller`, `Light`, `MiscElectrical`, `ElectricalJunction`, `GeometricPrimitive`, `RasterImage`), `EntityVariant`, `SelectedFittingRecord`, `PipeHydraulicResult`, `TapeHydraulicResult`, `WettedRadiusArc`, helpers |
| `project.hpp` | `DesignSize`, `PricingType`, metadata structs (`DesignDetails` incl. `startDateIso`, `endDateIso`, `approvalDateIso`, `representativeCompany`, `representativeName`, `signatureName`, `signatureTitle`, `laborHours`, `mileage`), `DesignParameters` (`2.0`/`1.5 m/s`, `1000` iters), `WorkspaceSettings`, `AutoBackupSettings`, `Project` (incl. `persistedUiSettingsJson`) |
| `validation.hpp` | `ValidationReport`, `IProjectValidator`, `createProjectValidator()` |
| `persistence.hpp` | `kProjectFileExtension` (`.irrproj`), `LoadOptions`, `SaveOptions`, `IProjectRepository`, `IAutoBackupService`, factories |
| `project_service.hpp` | `ProjectSessionState`, `IProjectService`, `createProjectService()` (default and DI overloads) |
| `curve_fitting.hpp` | `CurveFitKind`, `DataPoint`, `CurveFitResult`, `ICurveFitter`, `createCurveFitter()`, `computeSingleOutletIntensityMmh()` (`DEC-03`, `UNVERIFIED_AGAINST_REFERENCE`) |
| `catalog_store.hpp` | `.irrcat` SQLite repository (`ICatalogRepository`), `ICatalogManager`, multi-step Undo/Redo `ICatalogSession`, factories |
| `geometry_cad.hpp` | `BoundingBox2D`, 11 `SnapMode`s, `ISnapEngine`, direct keyboard entry (`DEC-18`), ortho/grid/tolerance helpers, geometric primitive builders |
| `cad_editing.hpp` | `SelectionFilter`, `ISelectionEngine`, `IGeometryEditor` (modifications, geometric-only guards, layers/groups/views) |
| `network_layout.hpp` | Outlet coupling (`DEC-03`, `DEC-05`), `INetworkLayoutEngine` (hydraulic/electrical placement, pipe splitting, rubberband move, live flow, `Sprayline`/`Autohead`, `ConnectOutlets`, `DEC-18` singleton WS conversion) |
| `terrain_areas.hpp` | `ITerrainEngine` (flat-first + constrained Delaunay/TIN, unknown outside domain per `DEC-08`, Douglas-Peucker, 3D pipe length) & `IIrrigationAreaEngine` (`0.5 R` arc alignment, net area, run times, `DEC-10` proportional area, `Show Flow` lasso) |
| `hydraulics_models.hpp` | Pure Qt-independent hydraulic component equations & sizing helpers: SI Hazen-Williams (`DEC-02`), smooth-pipe roughness `C` & riser loss (`DEC-06`), valve/pump/PRV (`DEC-09`), per-outlet allowable windows & normalized deviation (`DEC-05`), unweighted least-squares valve pressure (`DEC-04`), effective pricing (`DEC-11`), deterministic velocity pipe selector (`DEC-07`) |
| `hydraulic_engine.hpp` | `IHydraulicDesignEngine` (`runDesign`), `DesignRunOptions`, `HydraulicDesignReport`, `ZoneDesignSummary`, `OutletHydraulicResult`, `SystemDutyRow`, `PipeDesignResult`, `kZeroFlowSentinelDiameterMm = 1.0` |
| `hydraulic_reports.hpp` | Pure Qt-independent `IHydraulicReportGenerator`: `DesignSummary`, `SystemDuty`, `ZoneFlow`, `WaterRequirements` reports (`DEC-05`, `DEC-10`), 6 export formats (`Txt`, `Html`, `Rtf`, `Csv`, `Tsv`, `Xml`), atomic file export, and `buildZonePressureMarkers` |
| `fitting_selection.hpp` | Pure Qt-independent `IFittingSelectionEngine`: minimum-cost 1/2/3/4-pipe fitting solver (`REQ-CALC-006`, `REQ-VAL-010`, `DEC-17`), collinear stripping, manual `setEntityFittings`, and `applyBatchFittingOverride` |
| `bom_costing.hpp` | Pure Qt-independent `IBomCostingEngine` & `computePipeTakeoff`: `DEC-12` explicit `price_basis` roll pricing, `DEC-11` `Wholesale`/`Retail`/`Multiplier` pricing, `Y`/`A`/`X` assembly expansion, 2,000-item cap, and 5 BOM report kinds |
| `labeling.hpp` | Pure Qt-independent `ILabelingEngine`, `LabelSettings`, `#KEYWORD#`, `#KEYWORD;step#`, and M11 arithmetic label expression (`#KEYWORD+[number]#` / `#KEYWORD-[number]#` with optional `;step`) substitution, pipe label combining, `moveToleranceM` preservation, and `createPipeReductions` |
| `plotting.hpp` | Pure Qt-independent `IPlotLayoutEngine`, `PlotTemplate` JSON I/O, title-block `#KEYWORD#` substitution, `Pipe`/`Symbol`/`Combined` legends, `placePlotLayout`, and `PrintExportOptions` |
| `cad_import_export.hpp` | Pure Qt-independent `ICadImportExportEngine`, native binary `DWG` (via GNU LibreDWG `0.13.3#1`, `GPL-3.0-or-later`, directly linked `PRIVATE` to `irrigation_core`), `DXF`/`SHP`/`MIF`/`CSV`/`XYZ` vector import/export, WGS84 UTM projection, `convertLinesToPipes` / `convertSymbolsToOutlets` (`DEC-18`), referenced raster image import (`DEC-13`), and 2-point `scaleImageByTwoPoints` |
| `project_maintenance.hpp` | Pure Qt-independent `IProjectMaintenanceEngine` (`repairProject`, `repairProjectFile`, `compressProject`) and `UserToolEntry` (`REQ-PERS-005`) |

### 2.1 UI Style Contract (`include/irrigation/ui/theme_contract.hpp`)

Owned exclusively by the Lead. Unlike `include/irrigation/contracts/`, this header depends on Qt 6 Core/Gui/Widgets and defines the narrow boundary between **Agent B** (`src/ui/`, `src/app/`) and **Agent D** (`src/ui/style/`, `resources/branding/`, `resources/icons/`, `resources/themes/`):
- `ThemeMode` (`Light`, `Dark`) and `IconId` enum registry for standard and irrigation-specific commands (72 icons as of Milestone 10; `irrigation_ui` links `Qt6::PrintSupport` for report/plan printing, preview, and PDF export).
- `initStyleResources()`, `currentTheme()`, `applyTheme()`, `loadStyleSheet()`, `buildPalette()`.
- `appIcon()`, `loadIcon()`, `loadIconByName()`, `iconResourcePath()`, `brandingResourcePath()`, `registeredIconNames()`.
- `createSplashScreen()` (zero artificial delay) and `createAboutDialog()`.
- Qt resource prefix is `/`, mapped from `resources/`: `:/branding/...`, `:/icons/...`, `:/themes/...` (resource group name: `irrigation_design_assets`).

---

## 3. Canonical Internal Units & Closed Design Decisions

All 18 baseline open questions are **CLOSED** in [`docs/DECISIONS.md`](DECISIONS.md) (`DEC-01`–`DEC-18`). Key architectural decisions:

- **`DEC-13` (Storage Formats, Internal Units & Connection Codes):**
  - Projects persist in versioned deterministic JSON (`.irrproj`).
  - External component catalogs persist in **SQLite** (`.irrcat`) with stable IDs and schema migrations (introduced in Milestone 2).
  - Internal physical quantities are stored in SI units (`m`, `mm` for diameters, `m` head for pressure, `L/s` for supply/pipe flow, `L/h` for outlet flow, `m³/h` for valve/pump/misc flow bounds, `m/s` for velocity, `mm/h` for intensity, `m³` for volume); convert only at UI and import/export boundaries.
  - `ConnectionPort` stores 3 explicit fields (`matching_code`, `gender`, `connection_type`) plus `nominal_diameter_mm`. When `matching_code == "NONE"`, `gender` is `"none"` and `connection_type` is `""`.
  - `AssemblyMember` carries an optional `pipe_length_unit` field.
  - Assemblies are disallowed on `Pipes`, `Tapes`, and `Wires`. Nozzle assemblies are implemented under **Milestone 12** (`DEC-13`, `AC-M12-NZASM`).
  - Large binary resources (e.g., raster images) are kept as separate referenced files rather than embedded in project JSON.
  - Arithmetic label expressions (`#KEYWORD+[number]#` / `#KEYWORD-[number]#` with optional `;step`) are implemented under **Milestone 11** (`DEC-13`, `AC-M11-ARITH`).
  - Integral-emitter landscape driplines/tapes (`CatalogGroup::Tapes`, `EntityType::Tape`, `TapeCatalogItem`, `TapeEntity`, `TapeHydraulicResult`) are implemented under **Milestone 13** (`DEC-01`, `REQ-DOM-050`, `REQ-CALC-010`, `AC-M13-DRIP`).
  - OLE embedding, WinTab digitizers, and direct serial pen plotters are permanently excluded as `WONT_FIX_LEGACY` (`DEC-14`).
- **`DEC-15` (Undo/Redo):** Command-pattern multi-step `Undo`/`Redo` for catalog editing (M2) and canvas editing (M3).
- **`DEC-16` (Default Nozzle Linking):** `OutletCatalogItem::defaultNozzleId` references the nozzle's stable unique `CatalogItemId` (no 10-character truncation).
- **`DEC-17` (Reducing Crosses):** `CrossCatalogItem::majorPort` is the opposite collinear primary axis; `minorPort` is the opposite collinear perpendicular axis.
- **`DEC-07` (Velocity Defaults & Tie-Breaking):** Defaults updated per `FQHelp` Fig 5-117/5-119 (`maxZonePipeVelocityMs = 2.0`, `maxMainlinePipeVelocityMs = 1.5`, `maxVelocityIterations = 1000`, `mainlineAnalysisFactor = 0.001`; tracked as `REF-VER-05`). Non-convergence returns an explicit non-converged result; equivalent candidates rank by lowest cost -> lowest sufficient pressure class -> stable catalog ID.
- **LibreDWG Dependency & Distributed Application License (`GPL-3.0-or-later`):** By final product licensing decision, the complete distributed application (`IrrigationApp`), core library, UI, and first-party code are licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`, see `LICENSE`). `unofficial::libredwg::libredwg` (vcpkg `libredwg[core,tools]:x64-windows@0.13.3#1`, `GPL-3.0-or-later`) is retained directly and linked `PRIVATE` to `irrigation_core` (header isolated in `src/core/cad_import_export.cpp` with `#undef DLL_EXPORT` guard to keep public contracts clean STL). Corresponding LibreDWG source code is available at `https://ftp.gnu.org/gnu/libredwg/libredwg-0.13.3.tar.xz` and `https://www.gnu.org/software/libredwg/`. Full dependency audit: [`docs/audit/LICENSE_AUDIT.md`](audit/LICENSE_AUDIT.md), [`THIRD_PARTY_NOTICES`](../THIRD_PARTY_NOTICES), and [`docs/SOURCE_DISTRIBUTION.md`](SOURCE_DISTRIBUTION.md).
- **Dependency Manifest & Packaging (`vcpkg.json`, CPack):**
  - Repository-root `vcpkg.json` pins exact dependency versions against vcpkg baseline `58950f88544e4637524dbd6a01d0317cf4cb77fc`: `nlohmann-json` `3.12.0#2`, `sqlite3` `3.52.0` (`json1`, `rtree`, `tool`), `libredwg` `0.13.3#1` (`tools`), and `libiconv` `1.18#3` (ships `iconv-2.dll`, `charset-1.dll`).
  - `CMakeLists.txt` defaults `VCPKG_MANIFEST_MODE=OFF` (classic mode reusing pre-installed packages in `C:/vcpkg/installed/x64-windows`); pass `-DVCPKG_MANIFEST_MODE=ON` to resolve directly from `vcpkg.json`.
  - CPack is configured with `ZIP` binary and source generators (`CPackConfig.cmake` and `CPackSourceConfig.cmake`), bundling VC++ runtime DLLs via `InstallRequiredSystemLibraries`, Qt/vcpkg runtime DLLs, `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, `SOURCE_DISTRIBUTION.md`, and `vcpkg.json`. See [`docs/SOURCE_DISTRIBUTION.md`](SOURCE_DISTRIBUTION.md) for GPL-3.0 Section 6 build/packaging instructions and written-offer template.

---

## 4. Canonical Project File Format (`.irrproj`)

Both **Agent A** (`src/core/persistence.cpp`) and **Agent C** (`testdata/*.irrproj`) MUST use this exact JSON schema (UTF-8, keys written in sorted lexicographical order by `nlohmann::json::dump(2)` for deterministic output).

### 4.1 Unknown Data Preservation Rules
- Any unrecognized JSON object key encountered on the root object or any sub-object is preserved verbatim in that struct's `UnknownData::extraJson` (serialized as a JSON object string). When serializing back out, those keys are merged back into the corresponding JSON object without overwriting known keys.
- Any entity object in `entities` whose `"type"` string is unrecognized is preserved verbatim as a raw JSON string in `Project::unknownEntitiesJson` and re-emitted inside `entities` on save.
- Any catalog item object in `catalog.unknown_items` (or unknown catalog group arrays) is preserved verbatim in `CatalogSnapshot::unknownItemsJson`.

### 4.2 Root Object Keys
```json
{
  "auto_backup": {
    "backup_directory": "",
    "enabled": true,
    "interval_minutes": 10,
    "retention_days": 7
  },
  "catalog": { ... },
  "current_layer_overrides": {
    "drawing": null,
    "electrical": null,
    "elevation": null,
    "hydraulic": null
  },
  "design_parameters": {
    "autohead_max_spacing_pct": 60.0,
    "autohead_min_spacing_pct": 40.0,
    "contour_simplification_tolerance_m": 0.5,
    "default_pricing_type": "wholesale",
    "dem_grid_size_m": 0.0,
    "mainline_analysis_factor": 0.001,
    "max_contours_for_interpolation": 20,
    "max_mainline_pipe_velocity_ms": 1.5,
    "max_velocity_iterations": 1000,
    "max_zone_pipe_velocity_ms": 2.0,
    "retail_discount_pct": 0.0,
    "wholesale_margin_pct": 0.0
  },
  "entities": [ ... ],
  "last_design_diagnostics": [ ... ],
  "layer_groups": [ ... ],
  "layers": [ ... ],
  "metadata": {
    "client": { "address": "", "contact": "", "fax": "", "name": "", "phone": "" },
    "company": { "address": "", "branch": "", "fax": "", "name": "", "phone": "" },
    "design_details": {
      "approval_date_iso": "",
      "description": "",
      "design_date_iso": "",
      "designer": "",
      "end_date_iso": "",
      "job_address": "",
      "labor_hours": 0.0,
      "mileage": 0.0,
      "notes": "",
      "quote_number": "",
      "representative_company": "",
      "representative_name": "",
      "signature_name": "",
      "signature_title": "",
      "start_date_iso": "",
      "title": ""
    },
    "design_size": "medium",
    "project_name": "Untitled"
  },
  "next_entity_uid": 1,
  "saved_views": [ ... ],
  "schema_version": 1,
  "ui_workflow_settings": "",
  "units": {
    "area": "m2",
    "diameter": "mm",
    "distance": "m",
    "flow": "L/min",
    "imported_cad_base": "m",
    "paper": "mm",
    "precipitation": "mm/h",
    "preset": "metric",
    "pressure": "m",
    "status_bar_precision": 2,
    "velocity": "m/s",
    "volume": "m3"
  },
  "workspace": {
    "base_database_symbol_size_m": 0.5,
    "create_wetted_radii": true,
    "default_pipe_line_width": 1.0,
    "display_grid_points": false,
    "grid_origin": { "x": 0.0, "y": 0.0 },
    "grid_spacing_x": 1.0,
    "grid_spacing_y": 1.0,
    "max_snap_tolerance_m": 2.0,
    "min_snap_tolerance_m": 0.05,
    "ortho_angle_deg": 0.0,
    "snap_tolerance_paper_mm": 2.0,
    "user_origin": { "x": 0.0, "y": 0.0 },
    "user_origin_enabled": false
  }
}
```

*(Note: `startDateIso`, `endDateIso`, `approvalDateIso`, `representativeCompany`, `representativeName`, `signatureName`, `signatureTitle`, and `Project::persistedUiSettingsJson` are serialized deterministically by `src/core/persistence.cpp` using the `snake_case` `design_details` keys and root `"ui_workflow_settings"` key shown above.)*

### 4.3 Canonical Enum Strings
- `preset`: `"metric"`, `"us"`
- `distance` / `diameter` / `imported_cad_base` / `pipe_length_unit`: `"m"`, `"mm"`, `"ft"`, `"in"`
- `paper`: `"mm"`, `"in"`
- `pressure`: `"m"`, `"ft"`, `"kPa"`, `"kg/cm2"`, `"psi"`, `"atm"`, `"bar"`
- `flow`: `"L/s"`, `"L/min"`, `"L/h"`, `"m3/h"`, `"us_gpm"`, `"us_gph"`, `"imp_gpm"`, `"imp_gph"`
- `velocity`: `"m/s"`, `"ft/s"`
- `area`: `"m2"`, `"ha"`, `"ft2"`, `"ac"`
- `volume`: `"m3"`, `"L"`, `"us_gal"`, `"ft3"`, `"ac_ft"`
- `precipitation`: `"mm/h"`, `"in/h"`
- `design_size`: `"small"`, `"medium"`, `"large"`
- `default_pricing_type`: `"wholesale"`, `"retail"`, `"multiplier"`
- `base_price`: `"wholesale"`, `"retail"`
- `gender`: `"none"`, `"male"`, `"female"`
- `arc_type`: `"fixed"`, `"variable"`, `"matched"`, `"demand_point"`
- `network_role`: `"unclassified"`, `"mainline"`, `"zone"`
- `downstream_pipe_type`: `"L"`, `"Z"`
- `requirement_mode`: `"depth"`, `"volume"`
- `severity`: `"info"`, `"warning"`, `"error"`
- `catalog_group`: `"pipes"`, `"tapes"`, `"valves"`, `"other_hydraulics"`, `"pumps"`, `"outlets"`, `"nozzles"`, `"outlet_connectors"`, `"lateral_take_offs"`, `"couplers"`, `"elbows"`, `"tees"`, `"crosses"`, `"wires"`, `"controllers"`, `"lights"`, `"other_electrics"`, `"miscellaneous"`
- `entity.type`: `"water_supply"`, `"pipe"`, `"tape"`, `"control_valve"`, `"outlet"`, `"pump"`, `"misc_hydraulic"`, `"hydraulic_junction"`, `"irrigation_area"`, `"contour"`, `"spot_height"`, `"wire"`, `"controller"`, `"light"`, `"misc_electrical"`, `"electrical_junction"`, `"geometric_primitive"`, `"raster_image"`
- `geometric_primitive.kind`: `"point"`, `"single_line"`, `"double_line"`, `"polyline"`, `"rectangle"`, `"polygon"`, `"circle"`, `"ellipse"`, `"bezier_curve"`, `"spline_curve"`, `"arc"`, `"hatch"`, `"fill"`, `"text"`, `"symbol"`, `"dimension"`

### 4.4 Helper Sub-Object Shapes
- `Point2D`: `{ "x": 0.0, "y": 0.0 }`
- `ColorRgba`: `{ "a": 255, "b": 0, "g": 0, "r": 0 }`
- `RunTimeDuration`: `{ "hours": 0, "minutes": 0 }`
- `ConnectionPort`: `{ "connection_type": "", "gender": "none", "matching_code": "", "nominal_diameter_mm": 0.0 }`
- `VisualStyle`: `{ "plotting_color": {...}, "plotting_line_type": 1, "plotting_symbol": "", "symbol_size": 5, "use_symbol_colors": false }`
- `SelectedFittingRecord`: `{ "item_id": "", "note": "", "quantity": 1 }`
- `PipeHydraulicResult`: `{ "elevation_change_m": 0.0, "end_pressure_m": 0.0, "flow_ls": 0.0, "headloss_m": 0.0, "length_2d_m": 0.0, "length_3d_m": 0.0, "start_pressure_m": 0.0, "velocity_ms": 0.0 }`
- `WettedRadiusArc`: `{ "included_angle_deg": 360.0, "radius_m": 0.0, "start_angle_deg": 0.0 }`
- `Diagnostic`: `{ "code": 0, "entity_id": null, "location": null, "message": "", "rule_id": "", "severity": "info" }`
- `Layer`: `{ "color": {...}, "is_built_in": false, "line_type": 1, "line_width": 1.0, "name": "", "print": true, "show": true }`
- `LayerGroup`: `{ "is_global_default": false, "name": "", "visible_layers": [] }`
- `SavedView`: `{ "max_corner": {...}, "min_corner": {...}, "name": "", "synced_layer_group": null }`

### 4.5 Entity Base & Specific Keys
All entities in `entities` array carry: `"type"`, `"uid"`, `"layer"`, `"user_attributes"`.
Additional keys per entity type (matching contract struct field names converted to `snake_case`):
- `water_supply`: `"position"`, `"name"`, `"head_m"`, `"static_head_m"`, `"max_flow_ls"`, `"symbol_name"`, `"symbol_size"`, `"color"`, `"orientation_deg"`
- `pipe`: `"start_node_id"`, `"end_node_id"`, `"catalog_pipe_id"`, `"computer_sized"`, `"permanent_junctions"`, `"line_width"`, `"network_role"`, `"hydraulic_result"` (object or null)
- `control_valve`: `"position"`, `"catalog_valve_id"`, `"zone_name"`, `"downstream_pipe_type"`, `"run_time"`, `"orientation_deg"`, `"selected_fittings"`
- `outlet`: `"position"`, `"catalog_outlet_id"`, `"linked_nozzle_id"`, `"target_pressure_m"`, `"flow_lh"`, `"arc_deg"`, `"radius_m"`, `"intensity_mmh"`, `"demand_point_symbol"`, `"riser_id"`, `"orientation_deg"`, `"wetted_radius"` (object or null), `"selected_fittings"`
- `pump`: `"position"`, `"catalog_pump_id"`, `"orientation_deg"`, `"selected_fittings"`
- `misc_hydraulic`: `"position"`, `"catalog_item_id"`, `"target_downstream_pressure_m"` (number or null), `"orientation_deg"`, `"selected_fittings"`
- `hydraulic_junction`: `"position"`, `"elevation_m"` (number or null), `"permanent"`, `"symbol_name"`, `"symbol_size"`, `"color"`, `"orientation_deg"`, `"selected_fittings"`
- `irrigation_area`: `"name"`, `"vertices"` (array of `Point2D`), `"set_arc_orientation_using_area"`, `"max_intensity_mmh"`, `"requirement_mode"`, `"required_water_value"`, `"color"`, `"line_type"`, `"line_width"`
- `contour`: `"vertices"`, `"height_m"`
- `spot_height`: `"position"`, `"height_m"`
- `wire`: `"start_node_id"`, `"end_node_id"`, `"catalog_wire_id"`
- `controller`: `"position"`, `"catalog_controller_id"`, `"name"`, `"orientation_deg"`
- `light`: `"position"`, `"catalog_light_id"`, `"orientation_deg"`
- `misc_electrical`: `"position"`, `"catalog_item_id"`, `"orientation_deg"`
- `electrical_junction`: `"position"`, `"permanent"`
- `geometric_primitive`: `"kind"`, `"points"`, `"closed"`, `"text"`, `"rotation_deg"`, `"color"`, `"line_type"`, `"line_width"`
- `raster_image`: `"file_path"`, `"embedded"`, `"relative_path"`, `"origin"`, `"width_m"`, `"height_m"`, `"rotation_deg"`, `"flip_horizontal"`, `"flip_vertical"`, `"show_border"`, `"show_image"`

### 4.6 Catalog Snapshot Keys
`"catalog"` contains:
- `"working_catalog_path"`, `"working_catalog_timestamp_iso"`
- One array per `catalog_group` (`"pipes"`, `"valves"`, ..., `"miscellaneous"`)
- `"pipe_fitting_matches"`, `"supplier_multipliers"`, `"unknown_items"` (array of preserved raw JSON objects)
- Every catalog item has a `"base"` object containing: `"id"`, `"description"`, `"warehouse_code"`, `"supplier_code"`, `"label"`, `"usage_code"`, `"wholesale_cost"`, `"retail_price"`, `"sort_order"`, `"visual"`, `"is_assembly"`, `"assembly_members"` (each `{ "group", "item_id", "quantity", "pipe_length_unit" }`).
- Type-specific fields match their C++ struct members in `snake_case`.

---

## 5. Read-Only & Auto-Backup Semantics
- **Read-Only Guard (`REQ-PERS-003`):** `loadFromFile` returns `ErrorCode::ReadOnlyFile` if the file is marked read-only (unless `LoadOptions::allowReadOnlyOpen == true`). `saveToFile` always checks read-only state before writing and returns `ErrorCode::ReadOnlyFile` without truncating or corrupting the file.
- **Auto-Backup (`REQ-PERS-004`):** `IAutoBackupService::writeBackup` writes timestamped copies (containing `.backup.` marker in filename) into `backupDirectory` (or `<primary_dir>/.backups/` if empty) without overwriting the primary file, and purges backups older than `clamp(retentionDays, 1, 365)` days. When `Project::isBackupSession == true`, `IProjectService::triggerAutoBackup` does NOT overwrite/write auto-backups until the user saves via `saveProjectAs` to a non-backup path.

---

## 6. Milestone 2 Additions: SQLite Catalog (`.irrcat`) & `price_basis`
- **`PipeCatalogItem` JSON Key (`DEC-12`):** `"price_basis": "per_length" | "per_roll"`. Legacy files omitting or having an unknown `"price_basis"` default to `"per_length"`.
- **SQLite Catalog Schema (`.irrcat`, `schema_version = 1`, `DEC-13`):**
  - `schema_migrations(version INTEGER PRIMARY KEY, applied_at TEXT NOT NULL, description TEXT NOT NULL)`
  - `catalog_meta(key TEXT PRIMARY KEY, value TEXT NOT NULL)` (stores `schema_version`, `working_catalog_path`, `working_catalog_timestamp_iso`, `unknown_json`)
  - `catalog_items(id TEXT PRIMARY KEY, group_name TEXT NOT NULL, description TEXT NOT NULL, warehouse_code TEXT NOT NULL, supplier_code TEXT NOT NULL, label TEXT NOT NULL, usage_code TEXT NOT NULL, wholesale_cost REAL NOT NULL, retail_price REAL NOT NULL, sort_order INTEGER NOT NULL, is_assembly INTEGER NOT NULL, visual_json TEXT NOT NULL, type_payload_json TEXT NOT NULL, base_unknown_json TEXT NOT NULL, item_unknown_json TEXT NOT NULL)`
  - `assembly_members(parent_item_id TEXT NOT NULL, ordinal INTEGER NOT NULL, member_group TEXT NOT NULL, member_item_id TEXT NOT NULL, quantity REAL NOT NULL, pipe_length_unit TEXT, unknown_json TEXT NOT NULL, PRIMARY KEY (parent_item_id, ordinal))`
  - `pipe_fitting_matches(pipe_type TEXT PRIMARY KEY, gender TEXT NOT NULL, connection_type TEXT NOT NULL, fitting_type TEXT NOT NULL, max_angle_deg REAL NOT NULL, extra_allowance_pct REAL NOT NULL, rounding_m REAL NOT NULL, roll_length_m REAL NOT NULL, unknown_json TEXT NOT NULL)`
  - `supplier_multipliers(supplier_code TEXT PRIMARY KEY, description TEXT NOT NULL, base_price TEXT NOT NULL, mult_a REAL NOT NULL, mult_b REAL NOT NULL, mult_b_enabled INTEGER NOT NULL, mult_c REAL NOT NULL, mult_c_enabled INTEGER NOT NULL, mult_d REAL NOT NULL, mult_d_enabled INTEGER NOT NULL, unknown_json TEXT NOT NULL)`
  - `unknown_items(ordinal INTEGER PRIMARY KEY, raw_json TEXT NOT NULL)`
- **Curve-Fitting Engine:** Pure C++20 STL behind `ICurveFitter` (`src/core/curve_fitting.cpp`), zero Qt dependency.
- **SQLite Dependency:** `unofficial::sqlite3::sqlite3` is linked `PRIVATE` to `irrigation_core` (never exposed in public headers).

---

## 7. Milestone 3 Additions: Geometric CAD Fields & Editing
- **`GeometricPrimitiveEntity` optional JSON keys** (backward-compatible defaults for older `.irrproj` files):
  - `"radius_a": 0.0`, `"radius_b": 0.0`, `"start_angle_deg": 0.0`, `"included_angle_deg": 360.0`, `"filled": false`, `"style_name": ""`, `"text_height_m": 0.25`, `"z_order": 0`.
- **`IProjectService` Multi-Step Undo/Redo (`DEC-15`):** `applyMutation`, `canUndo`, `canRedo`, `undo`, `redo`, `undelete`, `undoLabel`, `redoLabel`.
- **Qt-Independent CAD Core:** `ISnapEngine` (all 11 geometric snaps), `ISelectionEngine` (hit test, window, crossing, lasso, adjoining, filter), and `IGeometryEditor` live purely inside `irrigation_core`.

---

## 8. Milestones M11–M13 Additions
- **Milestone 11 — Arithmetic Label Expressions (`REQ-PERS-007`, `DEC-13`, `AC-M11-ARITH`):** Extends `ILabelingEngine` (`src/core/labeling.cpp`) with `#KEYWORD+[number]#` and `#KEYWORD-[number]#` (optionally combined with `;step` rounding) evaluated deterministically in active display units.
- **Milestone 12 — Nozzle Assemblies (`REQ-DOM-013`, `DEC-13`, `AC-M12-NZASM`):** Permits `CatalogGroup::Nozzles` assemblies using stable catalog IDs with recursive cycle prevention, pricing, hydraulic lookup, BOM usage modes (`Y`/`A`/`X`), and `.irrproj`/`.irrcat` persistence (`Pipes`, `Tapes`, and `Wires` assemblies remain prohibited).
- **Milestone 13 — Integral-Emitter Landscape Driplines / Tapes (`REQ-DOM-050`, `REQ-CALC-010`, `DEC-01`, `AC-M13-DRIP`):** Adds the 18th catalog group (`CatalogGroup::Tapes`, `TapeCatalogItem`) and 18th entity type (`EntityType::Tape`, `TapeEntity`, `TapeHydraulicResult`), plus variable-flow `Iteration` lateral solver and `DES 499` direct-to-valve guard. Full matrix: [`docs/M13_TAPE_MATRIX.md`](M13_TAPE_MATRIX.md).
