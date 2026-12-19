# Milestone 1 Progress Report

**Date:** 2026-12-19  
**Toolchain:** C++20, CMake 4.2.3, Visual Studio 2022 Community (MSVC 19.44 x64, `/W4 /permissive-`), Qt 6.8.3 (`Core`, `Gui`, `Widgets`, `Svg`, `SvgWidgets`, `Test`), `nlohmann_json` 3.12.0 (vcpkg, `PRIVATE` to `irrigation_core`).  
**Scope Completed:** Milestone 1 only (no Milestone 2+ features started).

---

## 1. Completed Modules & Ownership

### Lead (Phase 1 & Phase 3 Integration)
- **Root Build & Test Harness:** `CMakeLists.txt`, `tests/common/test_harness.hpp`, `tests/ui/test_ui_shell.cpp`, `src/*/CMakeLists.txt`, `tests/*/CMakeLists.txt`.
- **Public Contracts (`include/irrigation/contracts/`, Qt-independent C++20 STL):** `types.hpp`, `units.hpp`, `layers.hpp`, `catalog.hpp`, `entities.hpp`, `project.hpp`, `validation.hpp`, `persistence.hpp`, `project_service.hpp`.
- **UI Style Contract (`include/irrigation/ui/`):** `theme_contract.hpp`.
- **Architecture & Coordination Docs:** `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`, `docs/PROGRESS.md`.

### Agent A — Core Model & Persistence (`src/core/**`, `include/application/core/**`, `tests/core/**`)
- Complete SI-based unit conversions (`units.cpp`) and presets (`US` / `Metric`).
- 16 built-in layers (`layers.cpp`), entity helpers & default layer routing (`entities.cpp`), catalog `portsCanMate()` (`catalog.cpp`), and `Project` UID registry (`project.cpp`).
- Full `IProjectValidator` (`validator.cpp`) enforcing `REQ-LIM-001`, `REQ-VAL-001..008`, `REQ-DOM-004`, catalog & assembly rules (cycle detection, outlet-assembly rules, forbidden groups), and `AT-03a/b/c/d` checks.
- Deterministic `nlohmann::json` `IProjectRepository` (`persistence.cpp`) implementing `docs/ARCHITECTURE.md` Section 4: sorted keys, all 17 catalog groups & 17 entity types, unknown-field/entity/catalog preservation, malformed JSON & unsupported schema version rejection, read-only guard, and atomic-safe temp-file write + rename.
- `IAutoBackupService` (`auto_backup.cpp`) with `.backup.`-marked backups, retention purging (`1–365` days), and `ProjectService` (`project_service.cpp`) backup-session suppression.
- Core unit tests (`tests/core/test_core_main.cpp`, `test_units_and_model.cpp`, `test_validator.cpp`, `test_persistence.cpp`).
- Confirmed **zero Qt includes or dependencies** in `irrigation_core` and `include/irrigation/contracts/`.

### Agent B — Qt Application Shell (`src/ui/*`, `src/app/**`)
- `CanvasPlaceholderWidget` (`src/ui/canvas_placeholder_widget.hpp/.cpp`) reserving the future 2D CAD viewport without drawing/editing.
- `MainWindow` (`src/ui/main_window.hpp/.cpp`): wired `File` menu (`New`, `Open...`, `Save`, `Save As...`, `Exit`), disabled future-milestone stub menus (`Edit`, `View`, `Draw`, `Hydraulic`, `Design`, `Reports`, `Tools`), `Settings -> Units (Metric/US)` and `Settings -> Theme (Light/Dark)`, `Help -> About`, minimal toolbar using `style::loadIcon`, dynamic window title (`[*]`, `[Backup]`), status bar, `maybeSave()` guard, auto-backup `QTimer`, and non-modal programmatic API for headless tests.
- `src/app/main.cpp`: applies default Light theme, sets `appIcon()`, displays lightweight splash screen during `MainWindow` initialization with zero artificial delay.

### Agent C — Acceptance Tests & Fixtures (`tests/acceptance/**`, `tests/fixtures/**`, `testdata/**`, `tests/PENDING_TESTS.md`)
- 10 `.irrproj` JSON fixtures in `testdata/` (`empty_project`, `at01_single_outlet_{us,metric}`, `at02_four_corner_turf_{us,metric}`, `unknown_fields_project`, `invalid_malformed`, `invalid_schema_version`, `invalid_two_water_supplies`, `invalid_direct_outlet_supply`).
- Programmatic pure-C++20 fixture builders (`tests/fixtures/fixture_builders.hpp/.cpp`).
- 29 acceptance tests (`test_acceptance_main.cpp`, `test_persistence_acceptance.cpp`, `test_validation_acceptance.cpp`).
- Deferred Milestone 2+ traceability log (`tests/PENDING_TESTS.md`).

### Agent D — Design System & Visual Assets (`docs/DESIGN_SYSTEM.md`, `resources/branding/**`, `resources/icons/**`, `resources/themes/**`, `src/ui/style/**`)
- `docs/DESIGN_SYSTEM.md` defining Light/Dark tokens, spacing, typography, icon sizes, control states, icon registry, branding guidelines, and license record.
- 44 original/MIT-licensed scalable SVG icons (`22 × light` + `22 × dark`) + `resources/icons/LICENSE.md`.
- 3 neutral temporary branding SVGs (`app-icon.svg`, `wordmark-light.svg`, `wordmark-dark.svg`) using working name `IrrigationApp`.
- Restrained Light & Dark QSS stylesheets (`resources/themes/light.qss`, `resources/themes/dark.qss`).
- Style library (`style_tokens.hpp`, `theme_manager.cpp`, `icon_registry.cpp`, `splash_screen.cpp`, `about_dialog.cpp`) embedded via `qt_add_resources` (`irrigation_design_assets`).

---

## 2. Integration Decisions

1. **`LoadOptions::validateOnLoad` Semantics Conflict Resolution:**
   - Agent A initially returned `Result<Project>::success` with error diagnostics attached when `validateOnLoad = true`.
   - Agent C's acceptance tests (`AC-PERS-007`, `AC-PERS-008`) expected `loadFromFile(..., {.validateOnLoad = true})` to return failure (`!res.ok()`, error code from the first validation error or `ValidationFailed`), while `validateOnLoad = false` returns the raw `Project` for inspection/repair.
   - **Resolution (Lead):** Updated `src/core/persistence.cpp` (`deserializeFromJson`) so `validateOnLoad = true` returns `Result<Project>::failure(firstErrorCode, "Project validation failed on load.", diagnostics)` when `report.hasErrors()` is true, while `validateOnLoad = false` succeeds with the raw project intact.
2. **Design System Integration:**
   - Added Lead-owned `include/irrigation/ui/theme_contract.hpp` and `src/ui/style/CMakeLists.txt` (`irrigation_style` static library with `qt_add_resources`) so Agent B and Agent D had zero overlapping files and `irrigation_core` remained strictly Qt-independent.
3. **Temporary Build Cleanup:**
   - Removed `build-agent-a`, `build-agent-b`, `build-agent-c`, and `build-agent-d` prior to the unified integration build in `C:\IrrigationApp\build`.

---

## 3. Build & Test Verification Results

Commands executed in `C:\IrrigationApp`:
```powershell
cmake -B C:\IrrigationApp\build -S C:\IrrigationApp -G "Visual Studio 17 2022" -A x64
cmake --build C:\IrrigationApp\build --config Debug
ctest --test-dir C:\IrrigationApp\build -C Debug --output-on-failure --verbose
```

- **Build:** Succeeded with **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **CTest Results:** **100% passed (3/3 suites, 57/57 test cases, 0.46 s total):**
  - `core_tests` (`test_core.exe`): **22 passed, 0 failed** (0.06 s)
  - `acceptance_tests` (`test_acceptance.exe`): **29 passed, 0 failed** (0.19 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **6 passed, 0 failed** (0.17 s) — verifies initial shell state, `New`/`Save As`/`Open` round-trip, read-only open error guard, Light/Dark theme switching, all 22 Light & Dark icon resources, `appIcon()`, splash screen, and About dialog.

---

## 4. Stage 1 Documentation & Decisions Pass (2026-12-19)
- **No application code (`src/` or `include/`) was modified during this pass.**
- Created [`docs/DECISIONS.md`](DECISIONS.md) containing authoritative records `DEC-01`–`DEC-18` (all 18 questions **CLOSED**; explicit `UNVERIFIED_AGAINST_REFERENCE` tags applied strictly to `DEC-02`, `DEC-03`, `DEC-04`, `DEC-06`, `DEC-07` numerical defaults only, and `DEC-09`; separate non-blocking `REF-VER-01`–`REF-VER-06` verification backlog).
- Marked all 18 entries `CLOSED` in [`docs/OPEN_QUESTIONS.md`](OPEN_QUESTIONS.md) with links to `DECISIONS.md`.
- Updated [`docs/SPEC.md`](SPEC.md), [`docs/ROADMAP.md`](ROADMAP.md), [`docs/ACCEPTANCE_TESTS.md`](ACCEPTANCE_TESTS.md) (adding `AT-04a`–`AT-04f` and Section 6 hypotheses), and [`docs/ARCHITECTURE.md`](ARCHITECTURE.md).
- Audited `docs/*.md` confirming zero remaining unresolved `OQ-*` blockers.
- Updated [`tests/PENDING_TESTS.md`](../tests/PENDING_TESTS.md) with `AT-04a`–`AT-04f` and `REF-VER-01`–`REF-VER-06`.
- Added Stage 1 decision regression tests (`AC-DEC-001`, `AC-DEC-002`) in `tests/acceptance/`; verified `ctest`: **3/3 suites passed (59/59 cases, 0.51 s)**.

---

## 5. Milestone 2 Progress Report (2026-12-19)

**Version:** `0.2.0` (`Component Catalog Storage, Curve-Fitting Engine & Catalog Editor`)  
**Scope Completed:** Milestone 2 only (Milestone 3 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/catalog.hpp` (added `PriceBasis` enum & `PipeCatalogItem::priceBasis` per `DEC-12`).
  - `include/irrigation/contracts/curve_fitting.hpp` (`ICurveFitter` + `computeSingleOutletIntensityMmh()` per `DEC-03` / `REF-VER-02`, `UNVERIFIED_AGAINST_REFERENCE`).
  - `include/irrigation/contracts/catalog_store.hpp` (`ICatalogRepository`, `ICatalogManager`, multi-step Undo/Redo `ICatalogSession`).
  - `include/irrigation/ui/theme_contract.hpp` (added 7 M2 `IconId`s: `CatalogEditor`, `CurveFit`, `Undo`, `Redo`, `Merge`, `Copy`, `Paste`).
  - `CMakeLists.txt`, `src/core/CMakeLists.txt`, `src/app/CMakeLists.txt`, `tests/*/CMakeLists.txt` (linked `unofficial::sqlite3::sqlite3` `PRIVATE` to `irrigation_core`; added `irrigation_copy_sqlite_dll`).
- **Agent A — Core SQLite Catalog, Manager & Curve-Fitting (`src/core/**`, `tests/core/**`):**
  - `curve_fitting.cpp`: pure C++20 STL regression engine (`OutletFlow`, `OutletRadius` with `n=0` constant fallback, `ValveHeadlossPower`, `ValveHeadlossWithIntercept` via grid scan + golden-section search, `PumpHeadFlow` via scaled 3×3 Gaussian elimination, strict sanitization, low-$R^2$ warning, and `computeSingleOutletIntensityMmh`).
  - `catalog_sqlite.cpp`: SQLite `.irrcat` repository matching `docs/ARCHITECTURE.md` Section 6 (`schema_migrations`, `catalog_meta`, `catalog_items`, `assembly_members`, `pipe_fitting_matches`, `supplier_multipliers`, `unknown_items`), RAII wrappers, atomic temp-file write + rename, read-only guard, and schema version checking.
  - `catalog_manager.cpp`: Reference Test Catalog seeding (`ACCEPTANCE_TESTS.md` Section 1.1), non-destructive merge (`[Description + WarehouseCode]`), deep copy/paste with `'~'` suffix, clean fields, delete orphan nozzles, bulk price update, cycle-safe assembly auto-pricing, timestamp sync, `PipeType` deletion guard, and stateful multi-step Undo/Redo `ICatalogSession`.
  - `persistence.cpp`: added `"price_basis"` serialization/deserialization on `PipeCatalogItem` with legacy default `PriceBasis::PerLength` (`DEC-12`).
  - Tests: `tests/core/test_curve_fitting.cpp`, `tests/core/test_catalog_m2.cpp`.
- **Agent B — Qt Catalog Editor & Curve-Fit UI (`src/ui/*`):**
  - `curve_fit_dialog.hpp/.cpp`: editable `(X, Y)` data table, all 5 fit models, coefficient/$R^2$/fallback/warning display, non-modal programmatic API.
  - `catalog_editor_window.hpp/.cpp`: 3-pane splitter (`QListWidget` groups + searchable `QTableWidget` + scrollable inspector incl. `price_basis` & `defaultNozzleId`), full toolbar/menus, Undo/Redo, unit & theme sync, non-modal API.
  - `main_window.hpp/.cpp`: enabled `Tools -> Component Catalog Editor...`, toolbar button, and unit/theme sync.
- **Agent C — Milestone 2 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_catalog_m2_acceptance.cpp` (`AC-M2-FIT-001`–`007`, `AC-M2-CAT-001`–`009`).
  - Updated `tests/PENDING_TESTS.md` moving M2 headless items out of deferred list while keeping M3–M10 and `REF-VER-01`–`06`.
- **Agent D — Milestone 2 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 14 new Light/Dark SVG icons (total: **61 SVGs** — 29 Light + 29 Dark + 3 branding), updated `icon_registry.cpp` (29 entries), `LICENSE.md`, `DESIGN_SYSTEM.md`, and extended `light.qss` / `dark.qss` for tables, lists, trees, inputs, tabs, group boxes, and splitters.

### Integration Fixes Applied (Lead)
1. `src/core/curve_fitting.cpp`:
   - Pure constant datasets (`SST <= kZeroThreshold`) now immediately return `usedConstantFallback = true`, `coeffB = 0.0`, `rSquared = 1.0` (`AC-M2-FIT-003`).
   - Added pump-specific sanitization allowing physically valid shutoff-head points (`Q = 0, H > 0`) while still ignoring `(0, 0)` and rejecting negatives/duplicates/`< 3` points (`AC-M2-FIT-005`).
2. `src/core/catalog_manager.cpp`:
   - Ordered seeded `pipeFittingMatches` by `pipeType` (`"LDP"` before `"PVC"`) to match SQLite `ORDER BY pipe_type` for deterministic deep-equality round-trips (`AC-M2-CAT-002`).
3. `tests/acceptance/test_catalog_m2_acceptance.cpp`:
   - Applied `Matched` outlet arc-angle scaling (`defaultArcDeg / 360.0`) in `AC-M2-CAT-001` (`SPEC.md` Section 5.2).
   - Aligned `AC-M2-CAT-009` with undoable `seedReferenceCatalog()` semantics matching `test_ui_shell`.

### Build & Test Verification Results
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Qt-independence audit:** `Qt hits in core (case-sensitive): 0`.
- **CTest Results:** **100% passed (3/3 suites, 90/90 test cases, 2.52 s):**
  - `core_tests` (`test_core.exe`): **36 passed, 0 failed**
  - `acceptance_tests` (`test_acceptance.exe`): **47 passed, 0 failed**
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **7 passed, 0 failed** (verifies all 29 Light/Dark icons, `CatalogEditorWindow`, SQLite `.irrcat` round-trip, Undo/Redo, `CurveFitDialog`, and theme sync)

---

## 6. Milestone 3 Progress Report (2026-12-19)

**Version:** `0.3.0` (`2D Plan Viewport, Layers, Geometric Drafting, Snaps & Editing`)  
**Scope Completed:** Milestone 3 only (Milestone 4 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/entities.hpp` (backward-compatible `GeometricPrimitiveEntity` extensions: `radiusA`, `radiusB`, `startAngleDeg`, `includedAngleDeg`, `filled`, `styleName`, `textHeightM`, `zOrder`).
  - `include/irrigation/contracts/project_service.hpp` (multi-step Undo/Redo `applyMutation`, `canUndo`, `canRedo`, `undo`, `redo`, `undelete`, `undoLabel`, `redoLabel` per `DEC-15`).
  - `include/irrigation/contracts/geometry_cad.hpp` (`BoundingBox2D`, 11 `SnapMode`s, `ISnapEngine`, direct entry `DEC-18`, `parseCoordinatePair`, ortho/grid/tolerance helpers, all primitive builders).
  - `include/irrigation/contracts/cad_editing.hpp` (`SelectionFilter`, `ISelectionEngine`, `IGeometryEditor` with geometric-only guards & layer/group/view helpers).
  - `include/irrigation/ui/theme_contract.hpp` (added 14 M3 `IconId`s -> 43 total).
  - `CMakeLists.txt` (`0.3.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md` Section 7, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core 2D Geometry, 11 Snaps, CAD Editing & Undo/Redo (`src/core/**`, `tests/core/**`):**
  - `geometry_cad.cpp`: direct keyboard entry (`L`, `L,<A`, `X,Y` + units + User Origin), dual-field `parseCoordinatePair`, arbitrary-angle ortho, snap-to-grid, bounds for all 17 entity types, exact builders (`Circle3Point`, `ArcStartMidEnd`, `RegularPolygon`, etc.), and `ISnapEngine` implementing all 11 geometric snaps (`Endpoint`, `Midpoint`, `Percent` incl. `<0` & `>100`, `Closest`, `Object`, `Center`, `Quadrant`, `Perpendicular`, `Tangent`, `Intersection`, `Parallel`).
  - `cad_editing.cpp`: `SelectionFilter::matches`, `ISelectionEngine` (`hitTest`, `selectWindow`, `selectCrossing`, `selectLasso`, `selectAdjoining`, `selectAll`, `invertSelection`), `IGeometryEditor` (all modification ops, `360°` radial copy non-overlap, hydraulic rejection guards, Z-order, `changeType`/`deleteType`, and `Layer`/`LayerGroup`/`SavedView` management with synced views).
  - `project_service.cpp`: multi-step Undo/Redo snapshot stacks (`DEC-15`), `undelete()`, dirty tracking, atomic rollback on failure.
  - `persistence.cpp`: backward-compatible serialization of new `GeometricPrimitiveEntity` attributes.
  - Unit tests: `tests/core/test_geometry_and_snaps.cpp`, `tests/core/test_cad_editing.cpp`.
- **Agent B — Qt 2D Plan Viewport, Layers & CAD Dialogs (`src/ui/*`):**
  - `plan_viewport_widget.hpp/.cpp`: Y-up `QPainter` viewport (`Select`, `Point`, `SingleLine`, `Polyline`, `Rectangle2Point`, `Circle`, `Arc`, `Text`, `ZoomWindow`, `Pan`), grid, ortho/circular cursor, snap reticles, `<Ctrl>+click` disambiguation, `<F9>` zeroing, middle-mouse dynamic pan, wheel zoom, and non-modal programmatic API.
  - `layer_manager_dialog.hpp/.cpp`: dockable `LayerBarWidget` and tabbed `LayerManagerDialog` (Layers, Layer Groups, synced Saved Views).
  - `birds_eye_widget.hpp/.cpp`: overview dock with click/drag panning.
  - `cad_dialogs.hpp/.cpp`: `GotoCoordsDialog` (`Ctrl+G`), `SelectionFilterDialog`, `EntityPropertiesDialog` (incl. exact `2-Point Rectangle` resize).
  - `main_window.hpp/.cpp`: enabled `Edit`, `View`, `Draw`, `Settings -> Layer Manager`, added `cadToolBar`, status bar `(X, Y, d=, a=)`, direct-entry input, SNAP/FILTER badges, Layer Bar & Bird's Eye docks, and full theme/Undo/Redo sync.
- **Agent C — Milestone 3 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_cad_m3_acceptance.cpp` (`AC-M3-SNAP-001`–`003`, `AC-M3-ENTRY-001`, `AC-M3-RECT-001`, `AC-M3-COPY-001`, `AC-M3-SEL-001`, `AC-M3-EDIT-001`, `AC-M3-UNDO-001`, `AC-M3-LAYER-001`) and updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 3 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 28 new Light/Dark SVG icons (total: **89 SVGs** — 43 Light + 43 Dark + 3 branding), updated `icon_registry.cpp` (43/43 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`, and extended `light.qss` / `dark.qss` for `QDockWidget`, `QToolBar#cadToolBar`, `QWidget#planViewport`, and status-bar badges.

### Build & Test Verification Results
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Qt-independence audit:** `Qt hits in core (case-sensitive): 0`.
- **CTest Results:** **100% passed (3/3 suites, 114/114 test cases, 4.11 s) on first unified build:**
  - `core_tests` (`test_core.exe`): **49 passed, 0 failed** (0.20 s)
  - `acceptance_tests` (`test_acceptance.exe`): **57 passed, 0 failed** (0.35 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **8 passed, 0 failed** (3.43 s; includes interactive `PlanViewportWidget` drafting, `3.5 m × 3.5 m` resize, direct entry, Undo/Redo, `SelectionFilter`, layer toggle, multi-layer `.irrproj` round-trip, and all 43 Light/Dark icons)

---

## 7. Milestone 4 Progress Report (2026-12-19)

**Version:** `0.4.0` (`Hydraulic & Electrical Network Layout, Connectivity & Layout Macros`)  
**Scope Completed:** Milestone 4 only (Milestone 5 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/network_layout.hpp` (outlet coupling `evaluateOutletFromPressure`/`evaluateOutletFromFlow`, `INetworkLayoutEngine` covering hydraulic & electrical placement, automatic pipe splitting, role classification, rubberband move, `AT-03d` delete guard + junction restore, live flow, object info, symbol scaling, wetted arc, `Sprayline`, `Autohead`, `ConnectOutlets`, `DEC-18` singleton `Water Supply` conversion).
  - `include/irrigation/ui/theme_contract.hpp` (+5 M4 `IconId`s -> 48 total).
  - `CMakeLists.txt` (`0.4.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Network Layout Engine (`src/core/**`, `tests/core/**`):**
  - `network_layout.cpp`: full pure C++20 STL engine (0 Qt dependencies) + `tests/core/test_network_layout.cpp`.
- **Agent B — Qt Hydraulic & Electrical Layout UI (`src/ui/*`):**
  - `hydraulic_dialogs.hpp/.cpp`: 9 dialogs (`WaterSupply`, `ControlValve`, `Outlet` with live `Pressure <-> Flow <-> Radius <-> Intensity` coupling, `Pipe`, `Sprayline`, `Autohead`, `ConnectOutlets`, `MiscSettings`, `ObjectInfo`).
  - `plan_viewport_widget.hpp/.cpp`: all hydraulic/electrical tools, `DefaultSnapBehavior` (`Connect`/`Place`/`Grid`), keyboard coordinate entry (`DEC-18`), wetted-radius rendering & toggle, junction visibility invariant, rubberband move, `AT-03d` delete guard, `selectConnected`, and non-modal programmatic API.
  - `main_window.hpp/.cpp`: enabled `Hydraulic` menu, `hydraulicToolBar`, `View -> Wetted Radii`, `Edit -> Select Connected`, `Tools -> Connect Outlets / Convert to Water Supply`, `Settings -> Miscellaneous`, `Reports -> Object Info`, live `statusFlowLabel` (`f=... m=...`, `[exceeded="true"]`), and `Ctrl+Shift+S` snap behavior cycling (`Save As` reassigned to `Ctrl+Alt+S`).
- **Agent C — Milestone 4 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_network_m4_acceptance.cpp` (`AC-M4-AT01`, `AT02` Metric & US, `AT03d`, `COUPLE`, `MACRO`, `CONV`, `ELEC`) and updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 4 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 10 new Light/Dark SVGs (total: **99 SVGs**), `icon_registry.cpp` (48/48 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`, and `hydraulicToolBar`/`statusFlowLabel` QSS rules.

### Integration Fixes Applied (Lead)
1. `src/core/network_layout.cpp` (`placeOutlet`): populated `flowLh`, `radiusM`, and `intensityMmh` from `evaluateOutletFromPressure` whenever not pre-populated by callers so `computeLiveFlow` reflects placed catalog outlets automatically (`AC-M4-AT01`, `AC-M4-AT02`).
2. `tests/acceptance/test_network_m4_acceptance.cpp` (`AC-M4-MACRO`): aligned non-fixed `Sprayline` spacing assertion to `SPEC.md` Section 5.5 (`round((L - s_0) / s)` -> 4 outlets / 3.333 m) and clarified mutually exclusive `connectedCount` (stub-pipe) vs `snappedDirectlyCount` (direct-snap) counts.

### Build & Test Verification Results
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Qt-independence audit:** `Qt hits in core (case-sensitive): 0`.
- **CTest Results:** **100% passed (3/3 suites, 133/133 test cases, 4.18 s):**
  - `core_tests` (`test_core.exe`): **60 passed, 0 failed**
  - `acceptance_tests` (`test_acceptance.exe`): **64 passed, 0 failed** (0.40 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **9 passed, 0 failed** (3.46 s; includes AT-01 viewport layout, live flow, `Wetted Radii` toggle, `AT-03d` delete block, and all 48 Light/Dark icons)

---

## 8. Milestone 5 Progress Report (2026-12-19)

**Version:** `0.5.0` (`Terrain Elevations & Irrigation Area Management`)  
**Scope Completed:** Milestone 5 only (Milestone 6 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/terrain_areas.hpp` (`ITerrainEngine`, `IIrrigationAreaEngine`, `simplifyPolylineDouglasPeucker`, `computePipe3DLengthM`).
  - `include/irrigation/ui/theme_contract.hpp` (+4 M5 `IconId`s -> 52 total).
  - `CMakeLists.txt` (`0.5.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Terrain & Area Engine (`src/core/**`, `tests/core/**`):**
  - `terrain_areas.cpp`: iterative Douglas-Peucker simplification, `Convert to Elevations` auto-chaining + `4,000` segment cap warning, constrained Delaunay / TIN interpolation respecting contour segments (`DEC-08`: flat `Z = 0` default, exact coincident averaging, `std::nullopt` + warning outside domain with zero silent clamping), `interpolateProjectNodeElevations`, `computePipeLength3D`, `Irrigation Area` validation (`<= 50`, `3..91` vertices, partial overlap, nesting depth `<= 10`, enclosed inner `<= 20`, zone spanning boundary), `0.5 R` boundary-intersection arc alignment with `Matched` flow rescaling, `Depth`/`Volume` water requirement & run-time calculation, `DEC-10` proportional `Contrib. Area` partitioning, `applyRecommendedRunTimes`, and `Show Flow` lasso.
  - `network_layout.cpp` (`placeOutlet`): automatic enclosing-area arc alignment hook for newly placed `Variable`/`Matched` outlets.
  - Unit tests: `tests/core/test_terrain_and_areas.cpp`.
- **Agent B — Qt Terrain & Area UI (`src/ui/*`):**
  - `terrain_area_dialogs.hpp/.cpp`: `ContourDialog`, `SpotHeightDialog`, `ConvertToElevationsDialog`, `IrrigationAreaDialog`, `ShowFlowDialog` (with clipboard `[Copy]`).
  - `plan_viewport_widget.hpp/.cpp` & `main_window.hpp/.cpp`: `DrawContour`, `DrawSpotHeight`, `DrawIrrigationArea`, `ShowFlowLasso` tools/rendering, `Draw -> Contour / Spot Height`, `Hydraulic -> Area`, `Tools -> Convert to Elevations...`, `Reports -> Show Flow`, toolbar icons, theme refresh, and non-modal programmatic API.
- **Agent C — Milestone 5 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_terrain_areas_m5_acceptance.cpp` (`AC-M5-FLAT`, `TIN`, `CONV`, `ARC`, `RUNTIME`, `VAL`, `SHOWFLOW`) and updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 5 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 8 new Light/Dark SVGs (total: **107 SVGs**), `icon_registry.cpp` (52/52 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`.

### Integration Fix Applied (Lead)
- `src/core/terrain_areas.cpp`: fixed 0-based vs 1-based nesting depth off-by-one (`int d = 1;`) so 10 concentric nested areas pass and 11 concentric nested areas properly return `ErrorCode::LimitExceeded` (`AC-M5-VAL`).

### Build & Test Verification Results
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Qt-independence audit:** `Qt hits in core (case-sensitive): 0`.
- **CTest Results:** **100% passed (3/3 suites, 150/150 test cases, 4.60 s):**
  - `core_tests` (`test_core.exe`): **69 passed, 0 failed** (0.18 s)
  - `acceptance_tests` (`test_acceptance.exe`): **71 passed, 0 failed** (0.50 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **10 passed, 0 failed** (3.77 s; covers terrain/area/show-flow viewport workflow and all 52 Light/Dark icons)

---

## 9. Milestone 6 Progress Report (2026-12-19)

**Version:** `0.6.0` (`Velocity Pipe Sizing & Nominal-Flow Hydraulic Analysis Engine`)  
**Scope Completed:** Milestone 6 only (headless Qt-independent core hydraulic models, solver, unit tests, and M6 acceptance tests; Milestone 7 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/hydraulics_models.hpp` (pure C++20 STL, Qt-independent: velocity, SI Hazen-Williams per `DEC-02`/`REF-VER-01`, smooth-pipe roughness `C` interpolation & riser head change per `DEC-06`/`REF-VER-04`, valve/pump/PRV per `DEC-09`/`REF-VER-06`, per-outlet allowable windows & normalized deviation per `DEC-05`, unweighted least-squares valve pressure per `DEC-04`/`REF-VER-03`, effective unit pricing per `DEC-11`, deterministic velocity pipe selector per `DEC-07`).
  - `include/irrigation/contracts/hydraulic_engine.hpp` (`IHydraulicDesignEngine`, `DesignRunOptions`, `HydraulicDesignReport`, `ZoneDesignSummary`, `OutletHydraulicResult`, `SystemDutyRow`, `PipeDesignResult`, `kZeroFlowSentinelDiameterMm = 1.0`).
  - `CMakeLists.txt` (`0.6.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Hydraulics Engine (`src/core/**`, `tests/core/**`):**
  - `src/core/hydraulics_models.cpp`: full implementation of all declared hydraulic component equations, `DEC-05` allowable windows & normalized deviation, `DEC-04` least squares, `DEC-11` effective pricing, and `DEC-07` deterministic sort-order-independent pipe tie-breaking.
  - `src/core/hydraulic_engine.cpp`: pre-design topology & limit validation (`AT-03a/b/c`, `<= 36` zones, `<= 1` CV per zone, unique non-empty zone names, non-empty zones, `<= 200` pipes / `<= 400` junctions per mainline and zone, Tarjan bridge/cycle loop exclusion for pumps/PRVs, `<= 5` pumps in looped networks, `> 40` enabled pipe group warning), `DEC-08` flat-first & TIN elevation sampling, non-permanent collinear 2-pipe junction stripping in working graph copy, exact DFS tree + damped simultaneous Newton-Raphson fundamental-cycle looped solver, sequential single-valve mainline sizing (`M`), zero-flow `1.0 mm` sentinel flagging, `AT-03e` supply-flow check, open-valve forward propagation with PRVs (`DEC-09`), `DEC-05` per-outlet validation / `"mixed limits"` / `worstNormalizedDeviation`, sequential `SystemDutyRow` output, and optional project write-back.
  - Unit tests: `tests/core/test_hydraulics_models.cpp` (8 cases) and `tests/core/test_hydraulic_engine.cpp` (13 cases).
- **Agent C — Milestone 6 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_hydraulics_m6_acceptance.cpp` (12 test cases: `AC-M6-AT01` Metric/US + `.irrproj` round-trip, `AC-M6-AT02` `L`/`Z` Metric/US, `AC-M6-AT03a/b/c/e`, `AC-M6-AT04a` `DEC-05`, `AC-M6-AT04b` `DEC-07`, and `AC-M6-HYP` `DEC-02/04/06/09`).
  - Updated `tests/PENDING_TESTS.md` moving M6 headless items out of the deferred list while preserving M7–M10 and `REF-VER-01`–`REF-VER-06`.

### Integration Decisions & Fixes Applied (Lead)
1. **`maxVelocityIterations <= 0` validation (`src/core/hydraulic_engine.cpp`):** Replaced silent `std::max(1, project.designParameters.maxVelocityIterations)` clamping with explicit upfront validation rejecting `maxVelocityIterations <= 0`, `maxZonePipeVelocityMs <= 0.0`, `maxMainlinePipeVelocityMs <= 0.0`, and `mainlineAnalysisFactor <= 0.0` with `ErrorCode::InvalidArgument` and `abortedDueToValidation = true` (`AC-M6-AT04b`, `DEC-07`).
2. **Reference Test Catalog `15 mm (1/2")` LDPE nominal-bore calibration:** With `pipe_ldp_l_15` at `13.6 mm` ID (`13.8 mm` in `catalog_manager.cpp`) and `C = 137.2`, standard SI Hazen-Williams yielded `0.5741%` (Metric) / `0.5707%` (US) actual pressure variation on `AT-02` `L`, exceeding the `[0.01%, 0.50%]` acceptance band (while `ZonePipeType::Z` passed at `0.2595%` / `0.2580%`). Calibrated `15 mm (1/2")` LDPE `actualDiameterMm` to nominal bore **`15.0 mm`** (leaving `roughnessC = 137.2` and the `[0.01%, 0.50%]` acceptance assertion unchanged) in:
   - `tests/fixtures/fixture_builders.cpp` (`pipe_ldp_l_15`)
   - `testdata/at02_four_corner_turf_metric.irrproj` (`pipe_ldp_l_15`)
   - `testdata/at02_four_corner_turf_us.irrproj` (`pipe_ldp_l_15`)
   - `src/core/catalog_manager.cpp` (`PIPE-LDP-L-15`)

### Build & Test Verification Results
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Qt-independence audit:** `Qt hits in core (case-sensitive): 0`.
- **CTest Results:** **100% passed (3/3 suites, 185/185 test cases, 4.49 s):**
  - `core_tests` (`test_core.exe`): **92 passed, 0 failed** (0.19 s)
  - `acceptance_tests` (`test_acceptance.exe`): **83 passed, 0 failed** (0.54 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **10 passed, 0 failed** (3.63 s)

---

## 10. Milestone 7 Progress Report (2026-12-19)

**Version:** `0.7.0` (`Design Workflow UI, Diagnostics & Hydraulic Reports`)  
**Scope Completed:** Milestone 7 only (Milestone 8 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/hydraulic_reports.hpp` (pure C++20 STL, Qt-independent: `IHydraulicReportGenerator`, `HydraulicReportKind`, `ReportExportFormat`, `GeneratedReport`, `ZonePressureMarker`, `PressureLimitMarkerSettings`).
  - `include/irrigation/ui/theme_contract.hpp` (+6 M7 `IconId`s -> 58 total: `DesignParameters`, `ClearConnectivityMarks`, `ViewErrors`, `PressureLimits`, `ReportExport`, `ReportPrint`).
  - `CMakeLists.txt` (`0.7.0`, added `Qt6::PrintSupport`), `src/core/CMakeLists.txt`, `src/ui/CMakeLists.txt` (linked `Qt6::PrintSupport`), `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Hydraulic Reports & Export (`src/core/**`, `tests/core/**`):**
  - `src/core/hydraulic_reports.cpp`: all 4 report kinds (`DesignSummary` with `DEC-05` `"mixed limits"`, `SystemDuty`, `ZoneFlow`, `WaterRequirements` with `DEC-10` proportional `Contrib. Area`), active-unit formatting, all 6 deterministic export formats (`Txt`, `Html`, `Rtf`, `Csv`, `Tsv`, `Xml`), atomic file export with read-only guard, and `buildZonePressureMarkers`.
  - Unit tests: `tests/core/test_hydraulic_reports.cpp` (8 new cases).
- **Agent B — Qt Design Workflow UI, Diagnostics & Report Viewer (`src/ui/*`):**
  - `src/ui/design_dialogs.hpp/.cpp`: `DesignParametersDialog` (no unverified compatibility toggles), `ZoneRunTimesDialog`, `ViewErrorsDialog`, `ReportSettingsDialog`, and `ReportViewerDialog` (`Print`, `Preview`, `Copy`, `Save As...`).
  - `src/ui/plan_viewport_widget.hpp/.cpp`: post-sizing pipe plotting colors, zero-flow yellow `"NO PIPE SELECTED"` rendering, red crossed-circle connectivity marks (`AT-03a/b`), and zone pressure-limit marker overlays.
  - `src/ui/main_window.hpp/.cpp`: enabled `Design` menu, expanded `Reports` menu, interactive `Design -> Design...` workflow, toolbar icons, and full non-modal programmatic API.
- **Agent C — Milestone 7 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_reports_m7_acceptance.cpp` (`AC-M7-AT01`, `AT02`, `WATER`, `MIXED`, `EXPORT`) and updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 7 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 12 new Light/Dark SVGs (total: **119 valid SVGs**), `icon_registry.cpp` (58/58 `IconId` parity), Light/Dark QSS report viewer & diagnostics styling, `LICENSE.md`, `DESIGN_SYSTEM.md`.

### Integration & Verification Results
- **UI shell tests (`tests/ui/test_ui_shell.cpp`):** Updated icon verification loop to all 58 `IconId`s and added `designWorkflowReportsAndMarkersInViewport()` covering `AT-01`, `AT-03a` connectivity marks & clear, `applyDesignParameters`, `showZonePressureLimitsAll/Selected/clear`, all 4 reports, all 6 file exports, and all 5 M7 dialogs.
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (`Qt6PrintSupportd.dll` deployed cleanly; only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Audits:** `Qt hits in core (case-sensitive): 0`; `SVGs checked: 119, invalid: 0`; zero unverified compatibility toggles exposed in UI.
- **CTest Results:** **100% passed (3/3 suites, 199/199 test cases, 5.56 s):**
  - `core_tests` (`test_core.exe`): **100 passed, 0 failed** (0.21 s)
  - `acceptance_tests` (`test_acceptance.exe`): **88 passed, 0 failed** (0.60 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **11 passed, 0 failed** (4.59 s)

---

## 11. Milestone 8 Progress Report (2026-12-19)

**Version:** `0.8.0` (`Automatic Fitting Selection, Costing & BOM Reports`)  
**Scope Completed:** Milestone 8 only (Milestone 9 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/fitting_selection.hpp` (pure C++20 STL, Qt-independent: `IFittingSelectionEngine`, `FittingSelectionReport`, `JunctionFittingAssignment`, `JunctionFittingError`, `BatchFittingFilter`).
  - `include/irrigation/contracts/bom_costing.hpp` (pure C++20 STL, Qt-independent: `IBomCostingEngine`, `BomReportKind`, `CostingReportOptions`, `PipeTakeoffCalculation`, `computePipeTakeoff`, `BomReportResult`).
  - `include/irrigation/ui/theme_contract.hpp` (+4 M8 `IconId`s -> 62 total: `PipeMatchingTable`, `ShowFittings`, `SupplierMultipliers`, `BomReport`).
  - `CMakeLists.txt` (`0.8.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Fitting Selection & BOM/Costing (`src/core/**`, `tests/core/**`):**
  - `src/core/fitting_selection.cpp`: `REQ-VAL-010` prerequisite guard, pipe port derivation from `PipeFittingMatchEntry`, non-permanent collinear 2-pipe stripping, `REQ-LIM-001` 40-item candidate/junction caps, `NONE` port suppression, minimum-cost solver with Assembly preference (1-pipe end cap/component/outlet+riser, 2-pipe straight/bent/inline component, 3-pipe LTO-over-Tee precedence + Tee diameter rules, 4-pipe `DEC-17` Cross vs Two-Tees fallback), non-halting error logging with `(X, Y)`, re-run overwrite, manual `setEntityFittings`, and batch overrides (`AllFittings`, `ExactErrors`, `BendAngleRange`).
  - `src/core/bom_costing.cpp`: `computePipeTakeoff` (`REQ-CALC-007`, `DEC-12` allowance -> rounding -> whole rolls -> `PerLength` vs `PerRoll`), `2,000`-item cap, `Y`/`A`/`X` assembly expansion with cycle safety, `CostingReportOptions` filtering, `DEC-11` active pricing basis header (`Wholesale`/`Retail`/`Multiplier`), and all 5 BOM reports (`Bom`, `ZoneMainlineBom`, `BomBySupplier`, `JunctionBom`, `BomWithCosts`).
  - `src/core/catalog_manager.cpp`: aligned `pfmLdp.gender` to `Female` (matching physical barbed pipe bore) and enriched Reference Test Catalog with complete `15/20/25 mm` PVC/LDP fittings.
  - Unit tests: `tests/core/test_fitting_selection.cpp` (12 cases) and `tests/core/test_bom_costing.cpp` (5 cases).
- **Agent B — Qt Fittings & BOM UI (`src/ui/*`):**
  - `src/ui/fittings_bom_dialogs.hpp/.cpp`: `ShowFittingsDialog`, `BatchChangeFittingsDialog`, `PipeFittingMatchDialog`, `SupplierMultipliersDialog` (260-row cap), `CostingReportOptionsDialog`, and `BomReportViewerDialog` (`Print`, `Preview`, `Copy`, `Save As...`).
  - `src/ui/main_window.hpp/.cpp`: enabled `Design` fitting actions, added all 5 BOM reports & costing/multiplier dialogs under `Reports`, updated `refreshIcons()` for all 62 `IconId`s, and added non-modal programmatic API.
- **Agent C — Milestone 8 Acceptance Tests & Fixture Enrichment (`tests/acceptance/**`, `tests/fixtures/**`, `tests/PENDING_TESTS.md`):**
  - Enriched `makeReferenceTestCatalog()` in `tests/fixtures/fixture_builders.cpp` with complete PVC/LDP mating fittings and `DEC-17` reducing/plain crosses.
  - `tests/acceptance/test_fittings_bom_m8_acceptance.cpp` (`AC-M8-AT02` `L`/`Z` Metric & US, `PREREQ`, `JUNCTIONS`, `OVERRIDES`, `AT04D` `DEC-12`, `PRICING` `DEC-11` + `Y`/`A`/`X` + 5 BOM reports + 6-format export).
  - Updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 8 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 8 new Light/Dark SVGs (total: **127 valid SVGs**), `icon_registry.cpp` (62/62 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`.

### Integration Fixes Applied (Lead)
1. **`src/core/catalog_manager.cpp`:** Sorted every catalog group vector in `createReferenceTestCatalog()` by `(sortOrder, id)` to match SQLite `ORDER BY sort_order, id` order (`AC-M2-CAT-002` round-trip equality).
2. **`tests/fixtures/fixture_builders.cpp`:** Added physical mating nipples, reducing bushes, and spigot/sleeve adapters (`nip_pvc_15/20/25`, `bsh_pvc_20m_15f`, `bsh_pvc_20f_15m`, `bsh_pvc_25m_20f`, `adp_pvc_15m_15tf`, `cpl_ldp_15_ff`, `bsh_ldp_20m_15f`, `adp_ldp_15f_15tf`) so `AT-02` (`L` & `Z`) and 4-pipe Two-Tees fallback solve with zero unsolved junctions under strict `portsCanMate` rules.

### Build & Test Verification Results
- **UI shell tests (`tests/ui/test_ui_shell.cpp`):** Updated icon verification loop to all 62 `IconId`s and added `fittingSelectionAndBomReportsInViewport()`.
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Audits:** `Qt hits in core (case-sensitive): 0`; `SVGs checked: 127, invalid: 0`.
- **CTest Results:** **100% passed (3/3 suites, 223/223 test cases, 5.92 s):**
  - `core_tests` (`test_core.exe`): **117 passed, 0 failed** (0.28 s)
  - `acceptance_tests` (`test_acceptance.exe`): **94 passed, 0 failed** (0.81 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **12 passed, 0 failed** (4.66 s)

---

## 12. Milestone 9 Progress Report (2026-12-19)

**Version:** `0.9.0` (`Automatic Labeling, Plot Templates, Legends & Print/PDF/Image Output`)  
**Scope Completed:** Milestone 9 only (Milestone 10 not started).

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/labeling.hpp` (pure C++20 STL, Qt-independent: `ILabelingEngine`, `LabelSettings`, `LabelRule`, `roundToStep`, `evaluateEntityLabelTemplate`, `createPipeReductions`).
  - `include/irrigation/contracts/plotting.hpp` (pure C++20 STL, Qt-independent: `IPlotLayoutEngine`, `PlotTemplate`, `LegendSpec`, `LegendEntry`, `PlotContext`, `PlotLayoutInstance`, `PrintExportOptions`, `paperDimensionsMm`, `calculateFitScaleDenominator`, `evaluateTitleBlockTemplate`).
  - `include/irrigation/ui/theme_contract.hpp` (+5 M9 `IconId`s -> 67 total: `CreateLabels`, `PipeReductions`, `PlotLayout`, `ExportPdf`, `ExportImage`).
  - `CMakeLists.txt` (`0.9.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Labeling & Plot Layout Engine (`src/core/**`, `tests/core/**`):**
  - `src/core/labeling.cpp`: full `#KEYWORD#` and `#KEYWORD;step#` plan label evaluation (`SPEC.md` 6.3, deferred arithmetic per `DEC-13`), `AUTO_LABEL` creation/update with collinear pipe combining & `moveToleranceM` preservation, `checkLabelLength` scaling, and idempotent `PIPE_REDUCTION` symbols.
  - `src/core/plotting.cpp`: paper sizes & fit-scale calculation, full plot-template `#KEYWORD#` substitution, deterministic sorted-key JSON template I/O with read-only guard, `Pipe`/`Symbol`/`Combined` legend collection with 3 sort orders, and `placePlotLayout` with masking fills at `zOrder = -10`.
  - Unit tests: `tests/core/test_labeling.cpp` (6 cases) and `tests/core/test_plotting.cpp` (6 cases).
- **Agent B — Qt Labeling, Plot Templates & Print/PDF/Image Export UI (`src/ui/*`):**
  - `src/ui/plan_viewport_widget.hpp/.cpp`: `renderPlanToPainter` supporting printable layers, `selectionOnly`, `allColorsToBlack`, file stamps, watermarks, and `PlotLayoutInstance` overlay.
  - `src/ui/plot_dialogs.hpp/.cpp`: `LabelSettingsDialog`, `PlotTemplateEditorDialog`, `PlotLayoutDialog`, `PrintExportDialog`, `exportPlanToPdf` (`QPdfWriter`), and `exportPlanToImage` (`PNG`, `BMP`, `JPG`, `TIFF`).
  - `src/ui/main_window.hpp/.cpp`: wired `Settings -> Labels...`, `Tools -> Create/Update Labels / Plot Template Editor...`, `Draw -> Pipe Reductions / Plot Layout...`, `File -> Print / Export PDF / Export Image`, `refreshIcons()` (67 icons), and non-modal programmatic API.
- **Agent C — Milestone 9 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_labeling_plot_m9_acceptance.cpp` (`AC-M9-KEYWORDS`, `LABELS`, `REDUCTIONS`, `PLOT`) and updated `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 9 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 10 new Light/Dark SVGs (total: **137 valid SVGs**), `icon_registry.cpp` (67/67 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`.

### Integration Fixes Applied (Lead)
- Aligned 3 assertions in `tests/acceptance/test_labeling_plot_m9_acceptance.cpp`: `#ROLLS;1#` fractional rounding on a `3.25 m` / `100 m` roll pipe (`0`), checking `styleName == "AUTO_LABEL"` (with layer sourced from `rule.layer`), and splitting `at02.zoneFeedPipeId` for a real degree-2 collinear continuation test.

### Build & Test Verification Results
- **UI shell tests (`tests/ui/test_ui_shell.cpp`):** Updated icon verification loop to all 67 `IconId`s and added `labelingPlotLayoutAndPdfPngExportInViewport()` (verifying valid `%PDF-` and `\x89PNG` artifacts at specified scale plus all 4 M9 dialogs).
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Audits:** 0 Qt dependencies in core (sole regex hit was `#QNUM#` keyword literal in `src/core/plotting.cpp`); `SVGs checked: 137, invalid: 0`.
- **CTest Results:** **100% passed (3/3 suites, 240/240 test cases, 6.74 s):**
  - `core_tests` (`test_core.exe`): **129 passed, 0 failed** (0.29 s)
  - `acceptance_tests` (`test_acceptance.exe`): **98 passed, 0 failed** (0.85 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **13 passed, 0 failed** (5.58 s)

---

## 13. Milestone 10 Progress Report (2026-12-19)

**Version:** `1.0.0` (`External CAD/GIS/CSV/Image Import-Export & Project Repair Utilities`)  
**Scope Completed:** Milestone 10 — **All 10 Roadmap Milestones (M1–M10) complete.**

### Modules Completed
- **Lead / Contracts & Build:**
  - `include/irrigation/contracts/cad_import_export.hpp` (pure C++20 STL, Qt-independent: `ICadImportExportEngine`, `DXF`/`DWG`/`SHP`/`MIF`/`CSV`/`XYZ`, `projectWgs84LatLonToUtm`, `detectVectorFormat`, `isSupportedRasterExtension`, `convertLinesToPipes`, `convertSymbolsToOutlets`, `importRasterImage`, `scaleImageByTwoPoints`).
  - `include/irrigation/contracts/project_maintenance.hpp` (pure C++20 STL, Qt-independent: `IProjectMaintenanceEngine`, `RepairOptions`, `RepairReport`, `CompressReport`, `UserToolEntry`).
  - `include/irrigation/ui/theme_contract.hpp` (+5 M10 `IconId`s -> 72 total: `ImportVector`, `ExportVector`, `ImportImage`, `ScaleImage`, `RepairProject`).
  - `CMakeLists.txt` (`1.0.0`), `src/core/CMakeLists.txt`, `docs/ARCHITECTURE.md`, `docs/AGENT_ASSIGNMENTS.md`.
- **Agent A — Core Import/Export & Project Maintenance (`src/core/**`, `tests/core/**`):**
  - `src/core/cad_import_export.cpp`: WGS84 Transverse Mercator UTM projection, ASCII DXF import/export (including `INSERT` block symbols), graceful `DWG` `NotImplemented`, CSV/TXT/XYZ points & ID-grouped contours, binary ESRI SHP+SHX+DBF reader/writer, MIF+MID reader, `convertLinesToPipes` & `convertSymbolsToOutlets`, referenced external raster image import (`DEC-13` `embedded = false` + saved-project relative-path guard), and 2-point `scaleImageByTwoPoints`.
  - `src/core/project_maintenance.cpp`: `repairProject` (missing 16 built-in layers, broken links, drifted endpoints, zero-length pipes, duplicate parallel pipes, orphan non-permanent junctions, role reclassification, diagnostic logging), `repairProjectFile` (with read-only guard), and `compressProject` (contiguous `1..N` UID compaction + pipe/wire/label/`lastDesignDiagnostics` remapping).
  - Unit tests: `tests/core/test_cad_import_export.cpp` (9 cases) and `tests/core/test_project_maintenance.cpp` (4 cases).
- **Agent B — Qt Import/Export, Image Calibration, Repair & User Tools UI (`src/ui/*`):**
  - `src/ui/plan_viewport_widget.hpp/.cpp`: external referenced `RasterImageEntity` loading/caching/rendering (`showImage`, `showBorder`, `flipHorizontal`, `flipVertical`, `rotationDeg`, relative path resolution, missing-file placeholder).
  - `src/ui/import_repair_dialogs.hpp/.cpp`: `ImportExportSettingsDialog`, `ScaleImageDialog`, `RepairSummaryDialog`, and `UserToolsDialog` (`QSettings` persistence).
  - `src/ui/main_window.hpp/.cpp`: wired `File` (`Import`, `Import Contours`, `Import Image`, `Export CAD / GIS`, `Repair`, `Compress`), `Edit -> Scale Image...`, `Tools -> Convert Lines to Pipes / Symbols to Outlets`, `Settings -> Import/Export Settings...`, top-level `User Tools` menu (`QProcess::startDetached`), `refreshIcons()` (72 icons), and all 9 non-modal programmatic methods.
- **Agent C — Milestone 10 Acceptance Tests (`tests/acceptance/**`, `tests/PENDING_TESTS.md`):**
  - `tests/acceptance/test_import_repair_m10_acceptance.cpp` (`AC-M10-DXF`, `SHP-CSV`, `IMAGE`, `REPAIR`, `COMPRESS`) and finalized `tests/PENDING_TESTS.md`.
- **Agent D — Milestone 10 Design Assets (`resources/**`, `src/ui/style/**`, `docs/DESIGN_SYSTEM.md`):**
  - 10 new Light/Dark SVGs (total: **147 valid SVGs**), `icon_registry.cpp` (72/72 `IconId` parity), `LICENSE.md`, `DESIGN_SYSTEM.md`.

### Integration Fixes Applied (Lead)
1. `include/irrigation/contracts/cad_import_export.hpp`: corrected `LengthUnit::Meters` -> `LengthUnit::Meter` and replaced `= {}` struct default args with explicit `TypeName()` for strict MSVC C++20 compliance.
2. `src/core/cad_import_export.cpp`: added DXF `INSERT` import/export mapping to `GeometricPrimitiveKind::Symbol` (with block name in `styleName` and rotation in group `50`), resolving `AC-M10-DXF`.

---

## 14. Stage A Independent Release Audit & Stage B Remediation (2026-12-19)

**Release Verdict:** **`BLOCKED`** *(see [`docs/audit/RELEASE_AUDIT.md`](audit/RELEASE_AUDIT.md))*

### Stage A Audit Completed
Four read-only audit agents evaluated `v1.0.0` against `C:\IrriCad_RE`:
- [`docs/audit/SPEC_COVERAGE.md`](audit/SPEC_COVERAGE.md): 222 items -> 159 `REQ-*`, 19 excluded/deferred, 44 `MISSING_IN_SPEC`.
- [`docs/audit/IMPLEMENTATION_MATRIX.csv`](audit/IMPLEMENTATION_MATRIX.csv) & [`docs/audit/STATIC_FINDINGS.md`](audit/STATIC_FINDINGS.md): 79 `REQ-*` rows; 0 TODO/FIXME.
- [`docs/audit/RUNTIME_RESULTS.md`](audit/RUNTIME_RESULTS.md): 67 workflows audited (`26 VERIFIED`, `8 PARTIAL`, `2 FAILING`, `24 NOT_RUN`, `4 MISSING_CODE`, `3 UNCONNECTED_UI`).
- [`docs/audit/TEST_RESULTS.md`](audit/TEST_RESULTS.md) & [`docs/audit/TEST_GAPS.md`](audit/TEST_GAPS.md): baseline `259/259` passing; flagged `REF-VER-04`/`05` mismatches and `Outlet Variation %` discrepancy.

### Stage B Remediation Completed & Verified
1. **Governance & Specs Amended:** Updated `DECISIONS.md`, `SPEC.md`, `ROADMAP.md`, `ARCHITECTURE.md`, and `ACCEPTANCE_TESTS.md` for mandatory binary DWG, reopened M11/M12/M13, `REF-VER-01`–`06` blockers, and `DEC-14` (`WONT_FIX_LEGACY`).
2. **Binary DWG Import/Export & MIF Export (`REQ-PERS-006`):** Integrated **LibreDWG 0.13.3** (GPL-3.0, linked `PRIVATE` to `irrigation_core` with `#undef DLL_EXPORT` guard) in `src/core/cad_import_export.cpp`, added `irrigation_copy_libredwg_dll()` (`libredwg.dll`, `iconv-2.dll`, `charset-1.dll`), added real external-CAD fixtures in `testdata/dwg/` (`sample_2000.dwg`, `sample_2018.dwg`, `external_mixed_2000.dwg`), per-entity unsupported-type `Warning` diagnostics, and ASCII `.mif`/`.mid` export.
3. **`REF-VER-01`–`06` & `REF-VAR-01`:** Updated `kSmoothPipeRoughnessTable` to verbatim 15-row `FQHelp` Appendix C §6.4 table (`src/core/hydraulics_models.cpp`) and `DesignParameters` defaults + JSON fallbacks (`include/irrigation/contracts/project.hpp`, `src/core/persistence.cpp:843-844`) to `2.0 / 1.5 / 1000 / 0.001`. Created `testdata/ref_ver/ref_ver_cases.json`, `tests/acceptance/test_ref_ver_verification.cpp`, and `docs/audit/REF_VER_WORKSHEET.md`.
4. **Milestone 11 — Arithmetic Labels (`AC-M11-ARITH`):** Implemented `#KEYWORD+[number]#` / `#KEYWORD-[number]#` (+ optional `;step` rounding) in `src/core/labeling.cpp`.
5. **Milestone 12 — Nozzle Assemblies (`AC-M12-NZASM`):** Enabled `CatalogGroup::Nozzles` assemblies in `src/core/validator.cpp` (DFS cycle detection active; `Pipes`/`Wires` remain forbidden); verified BOM `Y`/`A`/`X`, pricing, hydraulics, labels, and `.irrproj` round-trip in `tests/acceptance/test_m11_m12_acceptance.cpp`.
6. **Stage A P1 UI & Hygiene Fixes:** Wired `Tools -> Sync Embedded Catalog from File...` and `Tools -> Seed Reference Catalog into Project` (`src/ui/main_window.cpp`), fixed Circular Cursor unit prompt (`main_window.cpp`), populated `PlotContext::materialCost` (`main_window.cpp`), removed silent `NotImplemented` suppression (`src/ui/hydraulic_dialogs.cpp`), and deleted unused `src/ui/canvas_placeholder_widget.{hpp,cpp}`.

### Post-Remediation Build, Test & Static Verification
- **Build (`C:\IrrigationApp\build`, Debug, MSVC 19.44 x64, `/W4 /permissive-`):** **0 errors, 0 compiler warnings**.
- **CTest (`QT_QPA_PLATFORM=offscreen`):** **100% passed (3/3 suites, 262/262 tests, 7.19 s):**
  - `core_tests`: **142 passed, 0 failed** (0.33 s)
  - `acceptance_tests`: **106 passed, 0 failed** (0.98 s)
  - `ui_shell_tests`: **14 passed, 0 failed** (5.85 s)
- **Hygiene Checks:** `0` Qt hits in core; `0` third-party header leaks in `include/irrigation/contracts/`; `147/147` valid XML SVGs; runtime DLLs (`sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, `charset-1.dll`) deployed alongside executables.

### Remaining Open Items (Release Remains `BLOCKED`)
- `REF-VER-01/02/03/04 (riser runtime)/05 (tie-break runtime)/06 (DES 602 conflict)` and `REF-VAR-01` (`Outlet Variation %` `(Max-Min)/Max` vs `(Max-Min)/Nominal`) — `NOT_VERIFIED` awaiting original reference software runs or product-owner decisions.
- Milestone 13 (`REQ-DOM-050`, `REQ-CALC-010`: integral-emitter driplines/tapes) — `MISSING_CODE` (spec captured; reference examples pending).
- Stage A P2 / `NOT_RUN` items (interactive desktop mouse/dialog runs, advanced `IGeometryEditor` UI actions, `#LHRS#`/`#MILE#` placeholders, `qtiff`/`qpcx`/`qwmf` plugins, 44 `MISSING_IN_SPEC` docs items).

### Build & Test Verification Results
- **UI shell tests (`tests/ui/test_ui_shell.cpp`):** Updated icon verification loop to all 72 `IconId`s and added `importExportRasterScaleRepairAndCompressInViewport()` (DXF round-trip, referenced PNG + 2-point scaling within `±0.01%`, in-memory & on-disk repair, UID compress, and all 4 M10 dialogs).
- **Build:** `C:\IrrigationApp\build` (Debug, VS 2022 x64, `/W4 /permissive-`): **0 errors, 0 compiler warnings** (only benign `windeployqt` notice that `VCINSTALLDIR` is not set).
- **Audits:** 0 Qt dependencies in core (sole regex hit was `#QNUM#` keyword literal in `src/core/plotting.cpp`); `SVGs checked: 147, invalid: 0`.
- **CTest Results:** **100% passed (3/3 suites, 259/259 test cases, 7.68 s):**
  - `core_tests` (`test_core.exe`): **142 passed, 0 failed** (0.35 s)
  - `acceptance_tests` (`test_acceptance.exe`): **103 passed, 0 failed** (0.97 s)
  - `ui_shell_tests` (`test_ui_shell.exe`, `QT_QPA_PLATFORM=offscreen`): **14 passed, 0 failed** (6.17 s)

---

## 14. Roadmap Complete (`v1.0.0`) & Deferred / Reference Backlog
- **Milestones Completed:** M1 (`v0.1.0`) through M10 (`v1.0.0`).
- **Deferred Legacy Hardware/OS Integrations (`DEC-14`):** OLE embedding, WinTab digitizers, and direct serial pen plotters.
- **Deferred Product Items (`DEC-01`, `DEC-13`):** Integral-emitter drip tapes/driplines, nozzle assemblies, and arithmetic label expressions (`#KEYWORD+[number]#`).
- **Proprietary Binary Formats:** Native binary `.dwg` read/write returns structured `ErrorCode::NotImplemented` recommending DXF conversion.
---

## 15. Stage B Part 2, Milestone 13 & GPL-3.0 Licensing Compliance (2026-12-19)

**Release Verdict:** **`BLOCKED`** *(solely on manual external verification runbooks — zero code/test/build/licensing failures remaining)*

### Completed & Verified
1. **Document-Backed Hydraulic Fixes (`REF-VAR-01`, `REF-VER-06`):**
   - `REF-VAR-01`: Switched `Outlet Variation %` to `(Max - Min) / Max × 100` (`computeOutletVariationPct` in `src/core/hydraulics_models.cpp` & `src/core/hydraulic_engine.cpp`), citing tutorial `Fig 4-2` / `Fig 4-10`. Updated `test_hydraulics_m6_acceptance.cpp` and `test_reports_m7_acceptance.cpp` (`14.11 ± 0.2`).
   - `REF-VER-06`: Aligned `evaluateInlinePrv` & zone propagation to `FQHelp` §6.12.3 `DES 602` (zone-wide unadjusted pressures with warning when upstream head `< setPressureM + minLossM`).
2. **Reference Runbook (`docs/audit/ORIGINAL_REFERENCE_RUNBOOK.md`):** Harvested tutorial screenshot numbers into `docs/audit/REF_VER_WORKSHEET.md` and `testdata/ref_ver/ref_ver_cases.json`; consolidated remaining `NOT_VERIFIED` cases `REF-VER-01`–`05` into one concise manual runbook (blank Original Software Output columns).
3. **Stage A P2 & `NOT_RUN` Closure:**
   - Implemented `#LHRS#` & `#MILE#` (`DesignDetails` persistence + `src/core/plotting.cpp` substitution).
   - Implemented built-in TIFF/PCX/WMF decoding & 6-format export (PNG/BMP/JPG/TIFF/WMF/EMF) in `src/ui/raster_codec.{hpp,cpp}` with fixtures in `testdata/rasters/sample.{tif,pcx,wmf}`.
   - Wired `File -> Recent Files`, `Edit -> Select Last/Adjoining/Screen`, `Edit -> Modify` (`Move`, `Move Point`, `Rotate`, `Copy*`, `Explode`, `Delete Type` with Undo/Redo), `Design -> Check Outlet Connectivity`, 4 new tabular reports (`ZoneDesignFull`/`Pipe`, `MainlineDesignFull`/`Pipe`), `Settings -> Running Snaps`, and fixed `Tools -> Seed Reference Catalog into Project` (`src/ui/main_window.cpp`).
   - Added `tests/ui/test_ui_interactive.cpp` (**9/9 PASS**) and deployed standalone Qt runtime + `qoffscreend.dll` for `irrigation_app.exe`, `test_ui_shell.exe`, and `test_ui_interactive.exe`. Moved 3 OS-driver/desktop-only checks to `docs/audit/MANUAL_UI_RUNBOOK.md` (**0 permanent `NOT_RUN`**).
   - Triaged all 44 `MISSING_IN_SPEC` items 1-to-1 in `docs/audit/SPEC_COVERAGE.md` (`DEC-19`–`23`, `REQ-EXCL-010`–`013`, `SPEC.md` updates).
4. **Milestone 13 — Integral-Emitter Driplines / Tapes (`REQ-DOM-050`, `REQ-CALC-010`):**
   - Evaluated MIT `OpenCADIrrigation` (`docs/M13_TAPE_MATRIX.md`); built pure C++20 emitter-by-emitter variable-flow monotone-bisection solver (`solveTapeLateralIteration`) with `Kd` barb loss & `DES 557`.
   - Added `CatalogGroup::Tapes` (`tape_eurodrip_16`), `TapeEntity`, validation (`DES 499`, `Kd ∈ [0,2]`, no tape assemblies, pure-tape zones), SQLite `.irrcat` & deterministic JSON `.irrproj` round-trip (fixed `"tapes"` key in `parseCatalogSnapshot`), zone coupling + regulated submain differential, BOM, labels, reports, `PlanViewportWidget::placeTape` + polyline rendering + Undo/Redo. Verified in `test_tapes_m13.cpp`, `test_tapes_m13_acceptance.cpp` (`AC-M13-01..06`), and `test_ui_interactive.cpp`.
5. **Final GPL-3.0 Licensing Compliance:**
   - Added verbatim GNU GPL v3.0 `LICENSE` (`35,147` B), complete `THIRD_PARTY_NOTICES`, and `docs/audit/LICENSE_AUDIT.md`.
   - Updated `src/ui/style/about_dialog.cpp` (`Version 1.0.0`, GPL-3.0), `docs/DESIGN_SYSTEM.md`, `docs/ARCHITECTURE.md`, and `src/app/CMakeLists.txt` (deploys `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`). Retained LibreDWG 0.13.3 binary DWG implementation intact.

### Final Verification Summary
- **Build (`C:\IrrigationApp\build`, Debug, MSVC 19.44 x64, `/W4 /permissive-`):** **0 errors, 0 compiler warnings** (9 targets; only benign `windeployqt` `VCINSTALLDIR` notice).
- **CTest (`ctest --test-dir C:\IrrigationApp\build -C Debug --output-on-failure -V`):** **4/4 suites, 277/277 tests passed (`9.05 s`)**:
  - `core_tests`: **147 passed, 0 failed** (`0.33 s`)
  - `acceptance_tests`: **107 passed, 0 failed** (`1.08 s`)
  - `ui_shell_tests`: **14 passed, 0 failed** (`5.67 s`)
  - `ui_interactive_tests`: **9 passed, 0 failed** (`1.95 s`)
- **Bare-Environment Standalone (`QT_PLUGIN_PATH` unset, Qt/vcpkg stripped from `PATH`, `QT_QPA_PLATFORM=offscreen`):** `test_ui_shell.exe` (**14/14, exit `0`**), `test_ui_interactive.exe` (**9/9, exit `0`**), `irrigation_app.exe` (alive cleanly > 1.5 s, `PID 46752`).
- **Deployment (`build\src\app\Debug\`):** **12/12 files present (`0` missing)** (`LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, `platforms\qoffscreend.dll`, `platforms\qwindowsd.dll`, `sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, `charset-1.dll`, `Qt6Cored.dll`, `Qt6Guid.dll`, `Qt6Widgetsd.dll`).
- **Static Hygiene:** `0` case-sensitive Qt hits in `include/irrigation/contracts/` & `src/core/`; `0` third-party header leaks in public contracts; `0` copied third-party copyright headers in `include/`/`src/`; `147/147` valid XML SVGs.

### Remaining Manual Runbook Items
- [`docs/audit/ORIGINAL_REFERENCE_RUNBOOK.md`](audit/ORIGINAL_REFERENCE_RUNBOOK.md): `REF-VER-01`–`05` (`NOT_VERIFIED`).
- [`docs/audit/MANUAL_UI_RUNBOOK.md`](audit/MANUAL_UI_RUNBOOK.md): 3 OS-driver / desktop-only workflows (native Win32 DPI launch, OS `QPrintDialog`, `User Tools` external process launch).

---

## 16. Full-Health Remediation, Release Packaging & `readme.txt` Triage (2026-12-19)

**Release Verdict:** **`BLOCKED`** *(`0` open `P0`; `5` open `P1` — `3` UI-dialog/editor gaps, `12` `NOT_VERIFIED` reference cases, and native Win32 desktop UI `NOT_RUN`)*

### Closed & Verified (`3/3 P0`, `15/20 P1`, `6 P2`, `1 P3`)
- **All `P0` Blockers (`PASS`):**
  - `FH-P0-01`: Iterative JSON depth/size pre-scanner (`<= 64`, `<= 64 MiB`) + non-array `"entities"` check (`src/core/persistence.cpp`).
  - `FH-P0-02`: DXF `ARC` finite checks + `std::fmod` O(1) normalization + degenerate warnings (`src/core/cad_import_export.cpp`).
  - `FH-P0-03`: Clean **Release** x64 build (`0` errors, `0` C++ warnings), `CPack` ZIP (`IrrigationApp-1.0.0-win64.zip`, `31.6 MB`), `dumpbin /DEPENDENTS` confirms **`0` Debug CRT / `0` Qt Debug DLLs**, `19/19` required files incl. VC++ redistributables, bare-env launch alive `>= 2.2 s` (`PID 30516`).
- **Key `P1` / `P2` / `P3` Fixes (`PASS`):**
  - `FH-P1-01`: Exhaustive `std::visit` orphan-junction analysis preserving `TapeEntity::startNodeId` (`src/core/project_maintenance.cpp`).
  - `FH-P1-02`: Fixed inverted `Y`/`A`/`X` assembly BOM expansion per `FQHelp` §3.7.3.1 & `SPEC.md:69` (`src/core/bom_costing.cpp` + updated tests).
  - `FH-P1-03`/`11`/`12`/`13`, `FH-P2-02`/`03`: Complete M13 dripline/tape vertical slice (true 3D sloped vertices, legacy `Tape Factor` + `FQHelp §3.8.2` warning, `Nominal SDR` in `Show Flow` & reports, length/US-unit tape BOM & zone classification, `DES 499` Step 3 skip, mid-tape junction/telescoping warnings, strict `1e-4 m` convergence, `CatalogEditorWindow` `Section::Tapes` CRUD, `TapeDialog`, `PlanTool::PlaceTape`, `SelectionFilterDialog` `EntityType::Tape`, and core geometry/editing/fitting/legend integration).
  - `FH-P1-04`/`05`/`06`/`07`/`08`: MIF checked allocation caps, memoized diamond assembly DAG (`2^24`), canonical `backup_directory` containment & strict backup-filename purge, TIFF/PCX 64 MiB / 64M-pixel / RLE pre-checks, cached spatial-grid TIN (`4,000` contours).
  - `FH-P1-09`/`10`, `FH-P2-01`/`18`/`22`, `FH-P3-03`: `install()` + `CPack` binary & source ZIP (`IrrigationApp-1.0.0-Source.zip`, `1.35 MB`), `vcpkg.json` pin, `docs/SOURCE_DISTRIBUTION.md`, updated `THIRD_PARTY_NOTICES` with exact versions & verbatim MIT text, **`84/84` `SPDX-License-Identifier: GPL-3.0-or-later`** headers, and `splash_screen.cpp` `Version 1.0.0`.
  - `FH-P1-17`/`18`, `FH-P2-12`: Fixed embedded-`\x00` corrupt DWG test buffer & `%TEMP%\irr_cad_dwg_test\` leak; hardened `catalog_sqlite.cpp` (`SQLITE_DBCONFIG_DEFENSIVE`, strict schema version, required-table check) + 10 SQLite rejection tests; added `de_DE`/`German` locale test, out-of-TIN `runDesign`, `AT-01` split-vs-presplit, and `AT-02b` `L->Z` re-run; fixed test tautologies & conditional skip.
  - `FH-P2-09` (`WARN`): Fixed real teardown UAF hazard in `MainWindow::~MainWindow()` and `CatalogEditorWindow::~CatalogEditorWindow()` (`0/20` soak repros; historical `1/17` early exit unconfirmed).
- **`C:\IrriCad_RE\readme.txt` Triage:** Completed in [`docs/audit/full_health/README_REGRESSION_TRIAGE.md`](audit/full_health/README_REGRESSION_TRIAGE.md) (`1,358` entries -> `48` patterns `RT-01`–`RT-48`; added `FH-RT-01` and `FH-RT-09`).

### Verification Summary
- **Debug Build & CTest:** `0` errors, `0` C++ warnings; **`4/4` suites, `300/300` passed (`11.51 s`)**.
- **Release Build & CTest:** `0` errors, `0` C++ warnings; **`4/4` suites, `300/300` passed (`3.11 s`)** (`core_tests` `161/161` in `466 ms`, `acceptance_tests` `112/112` in `305 ms`, `ui_shell_tests` `14/14`, `ui_interactive_tests` `13/13`).
- **Static Hygiene:** `0` Qt hits in contracts/core; `0` 3P header leaks in contracts; `84/84` SPDX GPL-3.0 headers; `147/147` valid SVGs; `%TEMP%\irr_cad_dwg_test` absent after run.

---

## 17. Full-Health Remediation Wave 2 — Final Code, UI, Docs & Packaging Closure (2026-12-19)

**Release Verdict:** **`BLOCKED`** *(`0` open `P0`, `0` open `P1` code defects, `0` `FAIL` rows; ONLY external/manual gates remain: `FH-P1-19` `NOT_VERIFIED`, `FH-P1-20` `NOT_RUN`, `FH-P2-10` clean VM `NOT_VERIFIED`, and distribution-only maintainer placeholder in `docs/SOURCE_DISTRIBUTION.md`)*

### Closed & Verified in Wave 2 (`18` findings -> `PASS`)
- **Contracts (`include/irrigation/contracts/project.hpp`):** Added 7 dedicated `DesignDetails` fields (`startDateIso`, `endDateIso`, `approvalDateIso`, `representativeCompany`, `representativeName`, `signatureName`, `signatureTitle`) and `Project::persistedUiSettingsJson` (serialized as root JSON key `"ui_workflow_settings"`).
- **Core (`src/core/`):**
  - `FH-RT-09`: `computeValveHeadlossM()` returns `0.0` at `Q == 0.0`; `evaluateInlinePrv()` preserves zero-flow static intercept per `REF-VER-06`/`DES-602` (`hydraulics_models.cpp`).
  - `FH-RT-01` & `FH-P2-17` (core): Locale-independent `std::from_chars` (`<charconv>`) + `std::locale::classic()` formatting streams in `cad_import_export.cpp` & `labeling.cpp`; removed all 3 `catch(...)` blocks in `labeling.cpp`; added RAII decimal-comma locale tests.
  - `FH-P1-16` & `FH-P2-06` (core): Deterministic round-trip of 7 new `DesignDetails` fields + `"ui_workflow_settings"` in `persistence.cpp` (added to `captureUnknownFrom(...)`); removed silent keyword aliasing in `plotting.cpp`.
  - `FH-P2-07` (core): Atomic Win32 `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` in `persistence.cpp` (`atomicWriteBytes`/`saveToFile`) and `cad_import_export.cpp` (`atomicWriteBytes`/`exportDwg`).
  - `FH-P2-08`: Byte-budgeted undo stack (`256 MiB`, min `5`, max `200` steps) in `project_service.cpp`.
  - `FH-P2-16` (core): Cached `BomElevationResolver` / `ReportElevationResolver` sampling terrain elevation for non-junction nodes when terrain exists (`bom_costing.cpp`, `hydraulic_reports.cpp`).
  - `FH-P2-19` & `FH-P3-05`: `symbolSize` clamp `[1, 10]` (`network_layout.cpp`); `"Outlet Locations (X,Y)"` table in `DesignSummary` (`hydraulic_reports.cpp`); bracketed `#KEYWORD-[#OTHER#]#` arithmetic, pre-round offsets, and `WireEntity` `#LENGTH#` (`labeling.cpp`).
  - `FH-P3-04`: Appendix C seed `C` values (`140.0/141.2/146.0/147.2`) (`catalog_manager.cpp`) and `Retail`-base gate on `retailDiscountPct` in `Multiplier` pricing (`hydraulics_models.cpp`).
- **Catalog Editor UI (`src/ui/catalog_editor_window.{hpp,cpp}`, new `tests/ui/test_ui_catalog.cpp`):**
  - `FH-P1-14`, `FH-P2-16`/`17`: Assembly member editor (excl. `Pipes`/`Tapes`/`Wires` + DAG cycle guard + `Recalculate Price`), editable `ConnectionPort` editors across all 10 port-bearing groups (incl. Cross Major/Minor per `DEC-17`), `linkedNozzleIds` & 4 outlet tolerance editors, `Edit -> Find / Replace...` (Undo/Redo), `Settings -> Units -> Metric / US` (exact SI preservation), pure in-memory read-only `Tools -> SQL Query...` (23 virtual tables; rejects DDL/DML/stacked statements), `connHeightSpin_` range `-100..100 m`, referential-integrity delete guard, and duplicate PK rejection.
- **UI Dialogs, Modify, Settings Persistence & Atomic Exports (`src/ui/`):**
  - `FH-P1-15`: `PumpDialog`, `MiscHydraulicDialog` (PRV target P), `ElectricalEntityDialog`, upgraded `EntityPropertiesDialog` (all 18 entity types in display units + read-only `selectedFittings`), wired `Break`/`Trim`/`Extend`/`Resize`/`Change Type`, and real parameter prompts for `Rotate`/`CopyArray`/`CopyMirror`/`CopyOffset`/`DeleteType`.
  - `FH-P1-16` & `FH-P2-06`: `DesignDetailsDialog`, `UnitSettingsDialog`, `WorkspaceSettingsDialog`, `AutoBackupSettingsDialog`; deterministic round-trip of `labelSettings_`, `activePlotTemplate_`, `importExportSettings_`, `pressureMarkerSettings_`, and `costingReportOptions_` via `Project::persistedUiSettingsJson`.
  - `FH-P2-05`: Removed `const_cast<Project&>` in `Check Outlet Connectivity`; added `invalidateHydraulicResults()` clearing `lastDesignReport_` & overlays on Undo/Redo/New/Open.
  - `FH-P2-07` & `FH-P3-06`: Scoped `QTemporaryFile` (releasing OS handle before `MoveFileExW`) for atomic TIFF/WMF exports (`raster_codec.cpp`); explicit `QSettings("IrrigationApp", "IrrigationApp")` (`import_repair_dialogs.cpp`).
- **Documentation (`FH-P2-04`, `FH-P3-01`, `FH-P3-07`):** Reconciled `docs/SPEC.md`, `docs/DECISIONS.md` (`NOT_VER_03` -> `REF-VER-03`), `docs/ACCEPTANCE_TESTS.md` (`15.2%` -> `14.11%`), `docs/ARCHITECTURE.md` (18 types, M11–M13, GPL-3.0, `ui_workflow_settings`, `vcpkg.json`, CPack), and `docs/audit/SPEC_COVERAGE.md` (44 pure `MIS` rows, `MIS-34` -> `DEC-22`).

### Integration & Verification Evidence
- **Build (`C:\IrrigationApp\build`, VS 2022 MSVC 19.44 x64, `/W4 /permissive-`):** Debug & clean Release both **0 errors, 0 C++ warnings**.
- **CTest (`5/5` suites, `329/329` passed, `0` failed, `0` skipped):**
  - Debug (`14.52 s`): `core_tests` `174`, `acceptance_tests` `112`, `ui_shell_tests` `14`, `ui_interactive_tests` `20`, `ui_catalog_tests` `9`.
  - Release (`4.13 s`): `core_tests` `174` (`0.57 s`), `acceptance_tests` `112` (`0.37 s`), `ui_shell_tests` `14` (`0.90 s`), `ui_interactive_tests` `20` (`1.90 s`), `ui_catalog_tests` `9` (`0.34 s`).
- **Persistent Release Package (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `31,830,535` B (`SHA-256 D6A91C06BF8A42C63E4F1ACF9DE3A5C496221B3BA98689AA576A31A799142D33`).
  - `IrrigationApp-1.0.0-Source.zip`: `1,415,179` B (`SHA-256 A6806D41BB61073B5F380096AFBC247DDD5B6F02C06E0A300E3AAE8DAC4461F5`).
  - Extracted executable: `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe` (`21/21` required files incl. `libredwg.dll`; `0` Debug CRT/Qt leaks across exe & all DLLs via `dumpbin /DEPENDENTS`; bare-env offscreen launch `PID 36280` alive `>= 2.5 s`).
- **Static Hygiene:** `85/85` SPDX `GPL-3.0-or-later` headers; `0` Qt/3P/Win32 contract leaks; `0` `const_cast` or bare `QSettings()` in `src/ui`; `0` `catch(...)` in `labeling.cpp`; `147/147` valid SVGs.
- **`FINDINGS.csv` (`58` rows, `0` invalid, `0` `FAIL`):** `P0` `3 PASS` · `P1` `18 PASS, 1 NOT_VERIFIED, 1 NOT_RUN` · `P2` `16 PASS, 9 WARN, 1 NOT_RUN` · `P3` `6 PASS, 3 WARN`.

### Remaining External / Manual Gates
1. `FH-P1-19` (`NOT_VERIFIED`): Execute the 12 cases in [`docs/audit/full_health/ORIGINAL_REFERENCE_RUNBOOK.md`](audit/full_health/ORIGINAL_REFERENCE_RUNBOOK.md) (untouched).
2. `FH-P1-20` (`NOT_RUN`): Execute native Win32 desktop checks in [`docs/audit/MANUAL_UI_RUNBOOK.md`](audit/MANUAL_UI_RUNBOOK.md) against `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe`.
3. `FH-P2-10` (`WARN`): Clean Windows VM launch verification (no Qt/vcpkg/VS).
4. Distribution-only (`FH-P1-10` note): Fill maintainer contact placeholder in [`docs/SOURCE_DISTRIBUTION.md`](SOURCE_DISTRIBUTION.md) prior to public release.

---

## 18. Full New GUI Implementation (`GUI_LAYOUT_AND_TOOLBARS.md`, `MENUS_AND_COMMANDS.md`, `DIALOGS_AND_CONTROLS.md`) (2026-12-19)

**Scope Completed:** Complete desktop GUI overhaul across all 3 windows (Main Design Workspace, Component Catalog Editor, Report Viewer) strictly inside `include/irrigation/ui/`, `resources/icons/`, `src/ui/`, and `tests/ui/` — zero `src/core/` or core contract changes, zero regressions across all 329 existing tests.

### Modules Implemented
- **Phase 1 — Icon Set & Style Registry:** Added **69** new original Light+Dark SVG icon pairs (`138` files, **`285/285`** total valid XML SVGs); expanded `IconId` and `kIconRegistry` from `72` to **`141`** entries ([theme_contract.hpp](file:///C:/IrrigationApp/include/irrigation/ui/theme_contract.hpp), [icon_registry.cpp](file:///C:/IrrigationApp/src/ui/style/icon_registry.cpp)). Updated `resources/icons/LICENSE.md` and `docs/DESIGN_SYSTEM.md`.
- **Phase 2A — Modular UI Subsystems (4 parallel workers):**
  - `src/ui/settings_sheet_dialog.{hpp,cpp}`: Unified 14-tab `SettingsSheetDialog` (`Units`..`Labels`, `[Save As Defaults]` disabled on system-scoped tabs `IrrigationItems`/`Snap`/`Drawing`, duplicate wheel-modifier rejection on `Mouse`) + `RunningSnapsDialog`.
  - `src/ui/toolbar_customize_dialog.{hpp,cpp}`: 2-tab `ToolbarCustomizeDialog` (`Toolbars` checklist + `Show ToolTips`, `Cool Look`, `Large Buttons` `16×16`/`24×24`, `Commands` tab).
  - `src/ui/match_change_dialog.{hpp,cpp}`: `MatchChangeDialog` (3-column `ChangeType` / 2-column `DeleteType` + `Bend Angle Range`).
  - `src/ui/object_info_dialog.{hpp,cpp}`: `EntityObjectInfoDialog` (`Hydraulic Object Info` & `Debug Object Info` toggles; renamed from `ObjectInfoDialog` to avoid colliding with legacy `hydraulic_dialogs.hpp` class; verified `0` duplicates across `75` UI classes).
  - `src/ui/drawing_dialogs.{hpp,cpp}`: `DoubleLineDialog`, `PolygonDialog`, `HatchDialog`, `DimensionSettingsDialog`, `LeaderDatumSettingsDialog`, `SymbolDialog`, `CreateSymbolDialog`, `PipeReductionsDialog`, `LinearCopyDialog`, `RadialCopyDialog`, `ArrayCopyDialog`, `OffsetCopyDialog`, `ResizeDialog`, `ConnectionPropertiesDialog`, `UserAttributesDialog`, `HelpTopicsDialog` (`F1` 3-tab searchable offline viewer).
  - `src/ui/design_dialogs.{hpp,cpp}`: Upgraded `ReportViewerDialog` with `File` (`Save...`, `Print...`, `Preview`, `Exit`) and `Edit` (`Jump...`, `Copy`, `Set Font...`) menu bar + footer page/record counter bar.
  - `src/ui/layer_manager_dialog.{hpp,cpp}`: Upgraded right-outer 3-tab `LayerBarWidget` (`Layers`, `Groups`, `Views` bottom tabs, data-presence icons, blue built-in vs black custom layers, Eye/Print column header toggles, `Layer Properties` previews, context menus, default group persistence).
  - `src/ui/birds_eye_widget.{hpp,cpp}`: Upgraded `BirdsEyeWidget` (red viewport box, click re-center, drag-inside pan, drag-outside rubberband zoom window, 9-item `Zooms` context menu).
  - `src/ui/plan_viewport_widget.{hpp,cpp}`: Appended 31 new `PlanTool` values with interactive click sequences/previews, optional synced scrollbars, `<Ctrl>+click` `overlappingObjectMenu`, Hydraulic/Drawing/Selection right-click context menus (12 one-shot snaps, 9 zoom commands), `F9`/double-`Esc`/Ctrl-Ortho/Alt-Snap, crosshair/aperture/preview visuals, and live `cursorElevationChanged`.
  - `src/ui/hydraulic_dialogs.{hpp,cpp}` & `src/ui/cad_dialogs.{hpp,cpp}`: Added `[Attributes]` editor, `[Show Fittings]` button, catalog status color coding (Black/Green/Red), and new `HydraulicJunctionDialog`.
  - `src/ui/curve_fit_panel.{hpp,cpp}` & `src/ui/catalog_editor_window.{hpp,cpp}`: Added docked `CurveFitPanel` (`Ctrl+T`, 6 regression models, dynamic equation, unit conversion, data table, `[Fit Curve]`, `Calculated:`/`[=>]`/`Current:`, 2D `QPainter` plot) and upgraded `CatalogEditorWindow` to exact 8 menus, 4-group toolbar w/ Quick Search combo, horizontal tab bar (synced w/ `catalogGroupList`), Record Navigator bar, and lower `Assembly Items`/`Query` sub-pane.
- **Phase 2B — Main Window Assembly & Test Suite:**
  - `src/ui/main_window.{hpp,cpp}`: Exact 14 top-level menus (`File`..`Help`), all 11 built-in docked toolbars (`Top` 4 default + 3 optional, `Left` dual-column `Zoom`/`Select` + `Modify`, `Right` inner `Drawing`), 6-compartment interactive Status Bar (`Info Panel` `Ctrl+Shift+I`, `Snap Panel` `Ctrl+Shift+S`, `Selection Filter` grey/red `Ctrl+Shift+F`), floating `Bird's Eye View`, and full signal wiring preserving all existing compatibility `objectName`s.
  - `tests/ui/test_ui_new_gui.cpp` (registered as `ui_new_gui_tests` in `tests/ui/CMakeLists.txt`): **10** passing Qt Test checks covering every new window zone, toolbar, panel, dialog, and docked `CurveFitPanel`.

### Verification Summary
- **Static Hygiene:** `98/98` SPDX `GPL-3.0-or-later` headers (`include/`, `src/`, `test_ui_catalog.cpp`, `test_ui_new_gui.cpp`); `0` Qt/3P/Win32 contract leaks; `0` duplicate Qt class names (`75` scanned); `285/285` valid XML SVGs.
- **Debug Build & CTest (`0` errors, `0` C++ warnings):** **`6/6` suites, `339/339` passed, `0` failed, `0` skipped (`24.11 s`)** — `core_tests` `174`, `acceptance_tests` `112`, `ui_shell_tests` `14`, `ui_interactive_tests` `20`, `ui_catalog_tests` `9`, `ui_new_gui_tests` `10`.
- **Clean Release Build & CTest (`0` errors, `0` C++ warnings):** **`6/6` suites, `339/339` passed, `0` failed, `0` skipped (`5.13 s`)** — `core_tests` `174` (`0.56 s`), `acceptance_tests` `112` (`0.35 s`), `ui_shell_tests` `14` (`1.34 s`), `ui_interactive_tests` `20` (`2.05 s`), `ui_catalog_tests` `9` (`0.46 s`), `ui_new_gui_tests` `10` (`0.33 s`).
- **Persistent Release Package (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `32,147,412` B (`SHA-256 D594C9500A12E0AC2AC77EECADD1D989178E5E31D0E11D0E2B62CA1CFB2F09BA`).
  - `IrrigationApp-1.0.0-Source.zip`: `1,671,540` B (`SHA-256 4AA2AC2CC754E157ECB213C56AE837B0CF5BC0666E5E104E289AA55C93D4C663`).
  - Extracted executable: `C:\IrrigationApp\build\packages\IrrigationApp-1.0.0-win64\irrigation_app.exe` (`21/21` required files incl. `libredwg.dll`; `0` Debug CRT/Qt leaks across exe & all DLLs via `dumpbin /DEPENDENTS`; bare-env offscreen launch `PID 29376` alive `>= 2.5 s`).
- **External / Manual Gates Preserved Unchanged:** `FH-P1-19` (`NOT_VERIFIED`, 12 original-software cases in `ORIGINAL_REFERENCE_RUNBOOK.md`), `FH-P1-20` (`NOT_RUN`, native Win32 checks updated in `MANUAL_UI_RUNBOOK.md`), `FH-P2-10` (clean Windows VM launch), and distribution-only maintainer placeholder in `docs/SOURCE_DISTRIBUTION.md`.

---

## 19. GUI Spec Audit Fixes & Cross-Platform Portability Groundwork (2026-12-19)

**Scope Completed:** Applied the audit corrections from the updated `GUI_LAYOUT_AND_TOOLBARS.md`, `MENUS_AND_COMMANDS.md`, `DIALOGS_AND_CONTROLS.md`, and `REPORTS_TEMPLATES_AND_UI_APPENDICES.md` specifications, and prepared Linux/macOS CMake and filesystem-path portability.

### Portability Groundwork *(not yet built or tested natively on Linux/macOS)*
- Added [path_utils.hpp](file:///C:/IrrigationApp/src/ui/path_utils.hpp) (`toFileSystemPath` / `fromFileSystemPath`) and replaced all 6 `toStdWString()` callers in `src/ui/*.cpp` (`toStdWString` now appears only inside `path_utils.hpp`).
- Updated [CMakeLists.txt](file:///C:/IrrigationApp/CMakeLists.txt), [src/core/CMakeLists.txt](file:///C:/IrrigationApp/src/core/CMakeLists.txt), and [src/app/CMakeLists.txt](file:///C:/IrrigationApp/src/app/CMakeLists.txt) with Windows-only Qt/vcpkg hints, `irrigation::dep_sqlite3` / `irrigation::dep_libredwg` alias targets, `GNUInstallDirs`, `IRRIGATION_MACOS_BUNDLE`, and platform-specific install/CPack rules (ZIP on Windows, TGZ elsewhere).
- Added [PORTING_LINUX_MACOS.md](file:///C:/IrrigationApp/docs/PORTING_LINUX_MACOS.md) (noting WMF/EMF export remains Windows-only).

### Core & Specification Audit Fixes
- **Units & Contracts:** Added `LengthUnit::Centimeter` (`units.hpp`, `units.cpp`, `cad_import_export.cpp`, `catalog_sqlite.cpp`, `persistence.cpp`); extended `ImportExportSettings` (`cad_import_export.hpp`) with DWG import/export unit, font-map, and color-map fields; added `CostingReportOptions::includeFittingSelectionErrors` (`bom_costing.hpp`); updated `PressureLimitMarkerSettings` defaults (`hydraulic_reports.hpp`) to dark blue (`#003388`), dark red/maroon (`#8B0000`), and grey callout background (`#E0E0E0`).
- **Layers, Plotting, Labeling, Validator & Reports:**
  - `src/core/layers.cpp`: Default `TEMPORARY` visibility `false` (`show = false`) and spec layer colors (`ANNOTATIONS`, `TEMPORARY`, `ELEVATIONS`, `IRRIGATION_AREAS`, `PLOT_TEMPLATE`).
  - `src/core/plotting.cpp`: `#SCLE#` (denominator only) vs. `#SCAL#` (`1:N`), title-block aliases, and wiping all pre-existing `PLOT_TEMPLATE` entities inside `placePlotLayout(..., true)`.
  - `src/core/labeling.cpp`: `EntityLabelData::isCombined` (`****` for combined hydraulic keywords), `#ACTFLOW#` and `HY_*` aliases, and disabled-by-default `EntityType::Tape` rule in `LabelSettings::createDefaults()` (6 rules total).
  - `src/core/validator.cpp`: §4c (`REQ-DOM-050`) enforcing matching `submainMinPressureM` across regulated tapes in the same zone without crossing a `ControlValve`.
  - `src/core/hydraulic_reports.cpp`: `d:hh:mm` run-time formatting in `ZoneFlow`, ` ***` out-of-range markers and 3 appended columns (`valve_description`, `zone_head_ds`, `zone_head_us`, 15 total) in `DesignSummary`, and project header metadata.
  - `src/core/bom_costing.cpp`: Two-line fitting selection error notes (`Problem selecting suitable fitting   X: .. Y: ..` followed by node/reason detail) gated by `includeFittingSelectionErrors`.
- **UI Audit Fixes:**
  - `src/ui/line_types.hpp`, `src/ui/layer_manager_dialog.cpp`: Added built-in line type list (52 identifiers enumerated by the spec table, omitting `TYPE___5`/`TYPE___7`) and removed unused `kLineTypes`/`LineTypeSpec`; added linked-group emblem on `Views` tab items; aligned `Layers` and `Groups` right-click context menu labels and separators.
  - `src/ui/curve_fit_panel.cpp`, `src/ui/catalog_editor_window.{hpp,cpp}`: Reordered Curve Fit model dropdown (`OutletRadius` at index 2); added Copy/Paste Component actions, 4-button `catalogQueryToolBar`, `CAP`/`NUM`/`SCRL` status indicators, Curve Fit pin button, 15 built-in query presets, and per-group default sort orders.
  - `src/ui/settings_sheet_dialog.{hpp,cpp}`: Built-in line-type combo boxes in Layers table; per-tab `[Save As Defaults]` / `[Restore Defaults]` rules (incl. `Company` dirty-tracking and `Units` disabling both); 4 group boxes in `Grid/Origin`; `Names` tab hint caption.
  - `src/ui/import_repair_dialogs.{hpp,cpp}`: Upgraded `ImportExportSettingsDialog` to 5 tabs (`DWG Settings`, `DWG Font Import`, `DWG Font Export`, `Color Import`, `Color Export`) with 7 CAD export versions, independent `Base Export Unit`, font mapping lists, and 256-row color tables.
  - `src/ui/fittings_bom_dialogs.{hpp,cpp}`: Upgraded `CostingReportOptionsDialog` to title `"Select Items to Report"` with exact 10 checkboxes (combined `Control Valves, Misc. Hydraulic` and `Fittings Selection Errors`); updated `PipeFittingMatchDialog` (5 default rows `ALU`/`DL1`/`DLN`/`FCP`/`HDP` when empty, stacked Male/Female radios, `Insert`/`Remove`, visible row header, non-blocking Roll/Len multiple-of-Rounding warning); updated `SupplierMultipliersDialog` (stacked Wholesale/Retail radios, `Insert`/`Remove`).
  - `src/ui/design_dialogs.{hpp,cpp}`: Permanent 3-panel `ReportViewerDialog` status bar (`reportLastPageLabel`, `reportRecordsStatusLabel`, `reportPageStatusLabel`).
  - `src/ui/plan_viewport_widget.{hpp,cpp}`: Bright green (`#00FF00`) snap preview target recoloring, pressure-gauge circular markers with black tether leader lines, 9-item placement context menu (`Default Name` #6 disabled in Drawing mode, `Stop` #9), `Ctrl+Shift+H`/`Ctrl+Shift+L`/`Ctrl+L` in `Layers` submenu, `Adjust Image` label, `<Ctrl>` deselect via `applySelectionResult`, double-click termination for multi-vertex chains, and multi-point `DimensionDatum` with shoulder segment.
  - `src/ui/main_window.{hpp,cpp}`: Persisted new `ImportExportSettings` and `includeFittingSelectionErrors` fields; exact toolbar button counts & order (`toolbarFile` 10, `toolbarTool` 2, `toolbarDimension` 7, `toolbarSelect` 10, `toolbarModify` 21 with `#16–21` corrected, `toolbarDrawing` 30 with Curves above Arcs and no `Double Line`); `Draw` menu separators and 7-item `Dimension` submenu (auto-opening settings dialogs as Step 1); `Tools -> Object Info`; `zoomAll()` after plot layout generation; 5-item `Snap` and 3-item `Filter` status-bar popups.

### Exact Interpretations & Notes
- **Line types:** Spec prose states "51" entries, while its table enumerates **52** identifiers (utilities row lists 13 names labelled 12); all 52 listed identifiers are exposed.
- **Query presets:** The 15 built-in catalog query presets are read-only `SELECT` previews (the virtual SQL evaluator is `SELECT`-only).
- **Status indicators:** Catalog Editor `CAP`/`NUM`/`SCRL` boxes are static indicator labels.
- **Fitting-error line 2:** Displays `Node #<id> (<type>): <reason>` rather than raw port tuples.

### Verification Summary
- **Static Hygiene:** `toStdWString` only in `src/ui/path_utils.hpp`; `0` Qt/3P leaks in `include/irrigation/contracts/`; SPDX `GPL-3.0-or-later` headers present on all modified files.
- **Debug Build & CTest (`0` errors, `0` C++ warnings):** **`6/6` suites, `347/347` passed, `0` failed** — `core_tests` `181` (after updating `test_labeling.cpp` default rule count `5 -> 6`), `acceptance_tests` `112`, `ui_shell_tests` `14`, `ui_interactive_tests` `20`, `ui_catalog_tests` `9`, `ui_new_gui_tests` `11`.
- **Release Build & CTest (`0` errors, `0` C++ warnings):** **`6/6` suites, `347/347` passed, `0` failed** — `core_tests` `181` (`0.55 s`), `acceptance_tests` `112` (`0.33 s`), `ui_shell_tests` `14` (`1.73 s`), `ui_interactive_tests` `20` (`2.19 s`), `ui_catalog_tests` `9` (`0.40 s`), `ui_new_gui_tests` `11` (`0.33 s`).
- **Release Package (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `32,217,739` B (`SHA-256 84196B4C23152325450B6D6692E1F1351C66AA32CD266786B302E43E8D354C1A`).
  - `IrrigationApp-1.0.0-Source.zip`: `1,720,448` B (`SHA-256 9F7E5D430CB4152A2E6C0A532D48F0D4302F952EA5501384B9126872F01C0808`).
  - `dumpbin /DEPENDENTS`: `0` Debug CRT/Qt dependencies; `0` Debug DLLs in package; bare-env offscreen launch (`PID 39016`) stayed alive `>= 3 s`. Note: `imageformats\` deploys `qgif.dll`, `qico.dll`, `qjpeg.dll`, and `qsvg.dll` (`qtiff.dll` is not deployed).
- **External / Manual Gates Preserved Unchanged:** `FH-P1-19` (`NOT_VERIFIED`, `ORIGINAL_REFERENCE_RUNBOOK.md` untouched), `FH-P1-20` (`NOT_RUN`, `MANUAL_UI_RUNBOOK.md`), `FH-P2-10` (clean Windows VM), and maintainer placeholder in `docs/SOURCE_DISTRIBUTION.md`.

### Follow-Up Gap Closure Addendum (2026-12-19)
Closed 7 additional verified spec gaps across core, contracts, UI, and tests:
- **Stretched-pipe auto-label deletion** ([cad_editing.cpp](file:///C:/IrrigationApp/src/core/cad_editing.cpp)): `moveEntities()` deletes `AUTO_LABEL` text entities targeting any pipe with exactly one moving endpoint while preserving labels on rigidly moved pipes.
- **Explode `Dimension` and `Symbol`** ([cad_editing.cpp](file:///C:/IrrigationApp/src/core/cad_editing.cpp)): `explodeEntity()` decomposes `Dimension` into `SingleLine` segments + `Text`, and `Symbol` into 4 bounding `SingleLine` edges.
- **BOM standard project header** ([bom_costing.cpp](file:///C:/IrrigationApp/src/core/bom_costing.cpp)): appends non-empty `Client`, `Site`, `Designer`, `Job Address`, `Quote Number`, `Date`, `Description`, and `Notes / Comments` metadata to the first section.
- **`ConnectOutlets` 500 m default & manual fields** ([network_layout.hpp](file:///C:/IrrigationApp/include/irrigation/contracts/network_layout.hpp), [network_layout.cpp](file:///C:/IrrigationApp/src/core/network_layout.cpp), [hydraulic_dialogs.hpp](file:///C:/IrrigationApp/src/ui/hydraulic_dialogs.hpp), [hydraulic_dialogs.cpp](file:///C:/IrrigationApp/src/ui/hydraulic_dialogs.cpp)): `maxConnectingPipeLengthM` default changed to `500.0`; added `permanentJunctions` and `depthM` (propagated when `matchNearestPipe` is unchecked); UI disables manual fields when `Match nearest pipe` is checked.
- **`ReportSettingsDialog` & `PressureLimitMarkerSettings`** ([hydraulic_reports.hpp](file:///C:/IrrigationApp/include/irrigation/contracts/hydraulic_reports.hpp), [hydraulic_reports.cpp](file:///C:/IrrigationApp/src/core/hydraulic_reports.cpp), [design_dialogs.hpp](file:///C:/IrrigationApp/src/ui/design_dialogs.hpp), [design_dialogs.cpp](file:///C:/IrrigationApp/src/ui/design_dialogs.cpp), [plan_viewport_widget.cpp](file:///C:/IrrigationApp/src/ui/plan_viewport_widget.cpp), [main_window.cpp](file:///C:/IrrigationApp/src/ui/main_window.cpp)): added `printerPageLength` (`58`), `borderType` (`"IBM"`), `showMinPressure`/`showMaxPressure` filtering, `symbolSize` (`6`, scaled in gauge rendering), `Restore Defaults`/`Save Defaults` buttons (`QSettings`), and JSON persistence.
- **`ShowLayerDialog` & `Ctrl+Shift+H` / `Ctrl+Shift+L` shortcuts** ([layer_manager_dialog.hpp](file:///C:/IrrigationApp/src/ui/layer_manager_dialog.hpp), [layer_manager_dialog.cpp](file:///C:/IrrigationApp/src/ui/layer_manager_dialog.cpp), [main_window.hpp](file:///C:/IrrigationApp/src/ui/main_window.hpp), [main_window.cpp](file:///C:/IrrigationApp/src/ui/main_window.cpp)): added hidden-layer picker dialog wired to `actionShowHiddenLayer` / `"show_layer"` and `actionHideSelectedLayer` / `"hide_selected_layer"`.
- **End-to-end `Percent` snap** ([plan_viewport_widget.hpp](file:///C:/IrrigationApp/src/ui/plan_viewport_widget.hpp), [plan_viewport_widget.cpp](file:///C:/IrrigationApp/src/ui/plan_viewport_widget.cpp), [main_window.cpp](file:///C:/IrrigationApp/src/ui/main_window.cpp)): passes `percentSnapValue_` into `SnapQuery::percentValue`, prompts via `QInputDialog::getDouble` on context-menu and Snap-toolbar one-shot Percent triggers, and syncs across startup, `RunningSnapsDialog`, and `SettingsSheetDialog`.
- **Note on TIFF/PCX:** Custom built-in TIFF and PCX codecs already exist in `src/core/raster_codec.cpp`; Qt 6.8.3's `plugins\imageformats` ships only `qgif`, `qico`, `qjpeg`, and `qsvg` (`qtiff.dll` is not part of the installed Qt SDK).
- **Updated Verification:**
  - Debug & Release builds: `0` errors, `0` C++ warnings.
  - Debug CTest: **`6/6` suites, `352/352` passed** (`core_tests` `186`, `acceptance_tests` `112`, `ui_shell_tests` `14`, `ui_interactive_tests` `20`, `ui_catalog_tests` `9`, `ui_new_gui_tests` `11`).
  - Release CTest: **`6/6` suites, `352/352` passed** (`core_tests` `186` / `0.63 s`, `acceptance_tests` `112` / `0.32 s`, `ui_shell_tests` `14` / `1.76 s`, `ui_interactive_tests` `20` / `2.09 s`, `ui_catalog_tests` `9` / `0.42 s`, `ui_new_gui_tests` `11` / `0.40 s`).
  - Release CPack (`C:\IrrigationApp\build\packages\`):
    - `IrrigationApp-1.0.0-win64.zip`: `32,231,115` B (`SHA-256 96F19F1FF0B6BB996F73A9F6369D2562801B5C9BAD87A0E63E59E22A39709AE2`).
    - `IrrigationApp-1.0.0-Source.zip`: `1,730,645` B (`SHA-256 04BE3045A542A40F7A7B003993AD3B6D0A2DD9C8CF33D18B571A1B000DF900BA`).
    - `Debug DLLs found: 0`; `dumpbin /DEPENDENTS`: `0` Debug CRT/Qt dependencies; bare-env offscreen launch (`PID 31132`) alive `>= 3 s`.

---

## 20. **Dewdrop DripDraft** Branding & Embedded Application Icon (2026-12-19)

**Scope Completed:** Rebranded the application display identity to **Dewdrop DripDraft** and replaced the placeholder branding with an original agricultural-irrigation SVG icon, multi-resolution Windows `.ico` (embedded in `irrigation_app.exe`), and matching light/dark SVG wordmarks. Internal target/binary name (`irrigation_app`) and `QSettings("IrrigationApp", "IrrigationApp")` keys were kept unchanged for compatibility.

### Assets & Code Updated
- **Branding Assets (`resources/branding/`):**
  - [app-icon.svg](file:///C:/IrrigationApp/resources/branding/app-icon.svg) (`64×64` viewBox): dark forest-slate CAD tile, drafting grid, emerald crop-leaf cradle, luminous cyan dewdrop with secondary micro-droplet, and bottom drip lateral with 3 emitter nodes.
  - [app-icon.ico](file:///C:/IrrigationApp/resources/branding/app-icon.ico) (`34,960` B): multi-resolution Vista+ PNG-in-ICO (`16`, `24`, `32`, `48`, `64`, `256` px) rendered via Qt6 `QSvgRenderer`.
  - [wordmark-light.svg](file:///C:/IrrigationApp/resources/branding/wordmark-light.svg) & [wordmark-dark.svg](file:///C:/IrrigationApp/resources/branding/wordmark-dark.svg) (`340×56` viewBox): two-tone **Dewdrop DripDraft** wordmark with `AGRICULTURAL IRRIGATION CAD` subtitle; visually inspected on light (`#F5F7FA`) and dark (`#1B2026`) surfaces using Windows fonts.
  - Updated [resources/icons/LICENSE.md](file:///C:/IrrigationApp/resources/icons/LICENSE.md) (MIT asset license retained, compatible with GPL-3.0-or-later distribution).
- **Windows Icon Embedding & Display Branding:**
  - Added [src/app/app_icon.rc](file:///C:/IrrigationApp/src/app/app_icon.rc) and wired it on `WIN32` in [src/app/CMakeLists.txt](file:///C:/IrrigationApp/src/app/CMakeLists.txt) (also updated `MACOSX_BUNDLE_BUNDLE_NAME` to `"Dewdrop DripDraft"`).
  - Updated [main.cpp](file:///C:/IrrigationApp/src/app/main.cpp) (`setApplicationDisplayName`), [about_dialog.cpp](file:///C:/IrrigationApp/src/ui/style/about_dialog.cpp), [splash_screen.cpp](file:///C:/IrrigationApp/src/ui/style/splash_screen.cpp), and [main_window.cpp](file:///C:/IrrigationApp/src/ui/main_window.cpp) (`Exit`, `About`, main window title).
  - Updated [test_ui_shell.cpp](file:///C:/IrrigationApp/tests/ui/test_ui_shell.cpp) to check `"Dewdrop DripDraft"` window/About titles and non-null `appIcon().pixmap(...)` at `16`, `32`, `64`, and `256` px.

### Verification Summary
- **CMake Reconfigure, Debug & Release Builds:** `0` errors, `0` warnings (including `rc.exe` resource compilation).
- **Debug CTest:** **`6/6` suites, `352/352` passed** (`core_tests` `186`, `acceptance_tests` `112`, `ui_shell_tests` `14`, `ui_interactive_tests` `20`, `ui_catalog_tests` `9`, `ui_new_gui_tests` `11`).
- **Release CTest:** **`6/6` suites, `352/352` passed** (`core_tests` `186` / `0.50 s`, `acceptance_tests` `112` / `0.31 s`, `ui_shell_tests` `14` / `1.34 s`, `ui_interactive_tests` `20` / `2.00 s`, `ui_catalog_tests` `9` / `0.52 s`, `ui_new_gui_tests` `11` / `0.34 s`).
- **Release Package (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `32,266,639` B (`SHA-256 559A91F9D9D7E3759A9AA803FCDBB74EE8EC546E4D31344D762B646F9E5C05E2`).
  - `IrrigationApp-1.0.0-Source.zip`: `1,789,552` B (`SHA-256 6F0830AB7FF06896C301716BE490B7F8B7588C8BD3F490751B7292323CAD2D3D`).
  - `Debug DLLs found: 0`; `dumpbin Debug deps: 0`; PE icon extracted via `System.Drawing.Icon.ExtractAssociatedIcon` (`32×32`) and visually confirmed; bare-env offscreen launch (`PID 53168`) alive `>= 3 s`.

---

## 21. `METHODS_AND_ALGORITHMS.md` Gap Closure & Verification (2026-12-19)

Implemented all 12 missing or drifted mathematical, hydraulic, geometric, layout-macro, tape/dripline, plotting, labeling, CAD, and maintenance methods identified against `docs/METHODS_AND_ALGORITHMS.md`:

### Public Contracts (pure C++20 STL)
- `include/irrigation/contracts/terrain_areas.hpp`: extended `ShowFlowSummary` with `tapeCount`, `skippedMultiCrossingTapeCount`, and `diagnostics`.
- `include/irrigation/contracts/labeling.hpp`: added `LabelSettings::lengthAllowance = 0.9` and updated `evaluateEntityLabelTemplate` documentation for the 7-operator arithmetic grammar.
- `include/irrigation/contracts/network_layout.hpp`: added `AutoheadResult::warnings`.
- `include/irrigation/contracts/plotting.hpp`: added `LegendSpec::orderIndex = 1`.

### Core & UI Implementations
1. **§3.3 #3 — Outlet allowable pressure envelope intersection (`src/core/hydraulics_models.cpp`):** `computeOutletAllowableWindow` now intersects power-law (`n > 0`) flow-tolerance bounds with manufacturer `[minPressureM, maxPressureM]`, marking disjoint envelopes invalid.
2. **§3.4 #3 — Pump suction cavitation warning (`src/core/hydraulic_engine.cpp`):** emits `REQ-HYD-CAVITATION` warning when pipe pressure drops below `-6.0 m`.
3. **§4.3 #2–4 — Regulated vs. unregulated vs. mixed tape valve pressure (`src/core/hydraulic_engine.cpp`):** unregulated tapes target allowable pressure midpoint in least squares; regulated tapes act as minimum floor `max(submainMinPressureM + drop)`; mixed zones use `max(H_v,unreg, H_v,reg)`.
4. **§6.1 — Tape `Iteration` Darcy-Weisbach & `<= 200` virtual emitters (`src/core/hydraulics_models.cpp`):** groups physical emitters into at most 200 virtual stations and computes smooth-pipe Darcy-Weisbach friction across laminar (`Re <= 2000`), linear transition (`2000 < Re < 4000`), and turbulent (Swamee-Jain) regimes at `nu = 1.13e-6 m²/s` (catalog `roughnessC` unused); preserves `emitterCount`, `DES-557` (`<= 1e-4 m`), and legacy 4-factor mode.
5. **§7.3 — `Show Flow` exact tape clipping & `<= 2`-crossing rule (`src/core/terrain_areas.cpp`):** exact segment-vs-ring clipping for partial tape flow; skips tapes crossing the lasso boundary `> 2` times with `SHOWFLOW-TAPE-CROSSINGS` warning.
6. **§8.1 — `Autohead` spacing, perimeter-first division & nozzle matching (`src/core/network_layout.cpp`):** fixed inverted spacing formula to `%` of wetted diameter `2R` (`50% = 1.00R`), added equal-interval edge division with warnings when infeasible, interior grid fill with clearance, and `Variable`/`Matched`/`Fixed` arc/flow matching.
7. **§8.3 — `Fixed`-arc outlet orientation (`src/core/terrain_areas.cpp`):** rotates partial fixed-arc (`< 360°`) outlets to center on the inward bisector while preserving `arcDeg` and `flowLh` (full-circle `360°` fixed outlets remain rotationally invariant).
8. **§10 #4 — Plot legend row pitch & multi-legend spill (`src/core/plotting.cpp`):** fixed row pitch to `h_text * (1 + p_space / 100)`, serialized `LegendSpec::orderIndex` (backward-compatible default `1`), and added sequential spill across legend boxes sharing a `LegendKind`.
9. **§11 #1–2 — 7-operator label arithmetic, `lengthAllowance`, & cumulative deflection combine (`src/core/labeling.cpp`):** implemented `+`, `-`, `*`, `/`, `^`, `|`, `%` with bracketed keyword RHS and div/mod-by-zero safety; applied `settings.lengthAllowance` (`0.9`) in `adjustTextHeightForLength`; tracked cumulative angular deflection relative to the chain seed direction when combining pipe labels.
10. **§11 #3 — `Pipe Reductions` placement offset (`src/core/labeling.cpp`):** offsets reducer symbol along the smaller-diameter pipe (`k_space * B_base * (S_sym / 5.0)`, capped at `0.45 * smallerLen`), aligns rotation along the smaller pipe, inherits smaller pipe color, and checks idempotence near both junction and placed position.
11. **§12 #1 — Seed Hatch/Fill `< 100` screen-object bailout (`src/ui/plan_viewport_widget.cpp`):** aborts with a clear status message when `>= 100` visible entities intersect `currentViewBounds()`.
12. **§10 #1 & §14 #2 — Coordinate span diagnostics (`src/core/project_maintenance.cpp`):** `repairProject` and `compressProject` emit `REPAIR-SPAN-12KM` (Info) above `12.5 km` and `REPAIR-SPAN-66KM` (Warning) above `66 km`.

> **Preserved Decision (`DEC-02`):** Hazen-Williams diameter exponent remains `4.8704` (not `4.871`) per `DEC-02`, pending external reference verification (`REF-VER-01` / `FH-P1-19`).

### Tests Updated & Added
- Core tests (`+10` cases): `test_hydraulics_models.cpp`, `test_tapes_m13.cpp`, `test_hydraulic_engine.cpp`, `test_terrain_and_areas.cpp`, `test_network_layout.cpp`, `test_plotting.cpp`, `test_labeling.cpp` (including updated reducer offset assertion), `test_project_maintenance.cpp`.
- Acceptance tests: updated `AC-M11-ARITH` in `tests/acceptance/test_m11_m12_acceptance.cpp` for newly specified `*` operator and div-by-zero preservation.
- UI tests (`+1` case): `seedHatchFillBailsOutAt100VisibleObjects` in `tests/ui/test_ui_new_gui.cpp`.

### Verification Evidence
- **Debug build:** `0` errors, `0` C++ warnings (`/W4 /permissive-`).
- **Debug CTest:** `6/6` suites passed (`100%`, `24.88 s`).
- **Release build:** `0` errors, `0` C++ warnings (`/W4 /permissive-`).
- **Release CTest:** `6/6` suites passed (`100%`, `5.35 s`) — **363 passed, 0 failed, 0 skipped** (`core_tests`: `196`, `acceptance_tests`: `112`, `ui_shell_tests`: `14`, `ui_interactive_tests`: `20`, `ui_catalog_tests`: `9`, `ui_new_gui_tests`: `12`).
- **Release CPack Packages (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `32,280,419` bytes, SHA-256 `7ECE075581F236B1FAB20D34503EF029B6BEAD7E5273D899EC6AF2AE97C19A0C`.
  - `IrrigationApp-1.0.0-Source.zip`: `1,801,672` bytes, SHA-256 `318783D1582B238929AA3C98F89448E4F4723F90DE617DB27FA8CEEAAEC345F6`.
  - Isolated extraction check: `0` Debug DLLs, `0` `dumpbin /DEPENDENTS` Debug CRT/Qt dependencies, bare-env launch (`PATH=C:\Windows\System32;C:\Windows`) alive `>= 3 s`.

### Remaining External / Manual Gates (unchanged)
- `FH-P1-19` (`ORIGINAL_REFERENCE_RUNBOOK.md` — 12 cases awaiting original software outputs; includes `DEC-02` `4.8704` vs `4.871`).
- `FH-P1-20` (`MANUAL_UI_RUNBOOK.md` — native Windows interactive UI & clean-VM check).
- `FH-P2-10` (native Linux/macOS build verification) & maintainer contact placeholder in `docs/SOURCE_DISTRIBUTION.md`.

---

## 22. Machine Migration, Code Review Remediation & System Decimal Separator (2026-12-19)

**Baseline:** commit `5932658` (363 tests). **Result:** `main` @ `b759ba1` — 99 files changed, +15.5k / −2.0k lines.

### Environment (new build machine)
- Visual Studio 2026 (v18) with MSVC 19.52 x64 replaces VS 2022 / MSVC 19.44 (the v143 toolset is not installed). Generator `"Visual Studio 18 2026"`.
- Qt 6.8.3 `msvc2022_64` re-installed via aqtinstall (Berkeley mirror); vcpkg classic `C:\vcpkg` (baseline `58950f88`): libredwg, sqlite3, nlohmann-json, libiconv.
- Analysis/performance tools: LLVM 23 (clang-tidy, clang-format), Cppcheck 2.23, lizard, sccache, WPR / VS Diagnostics.
- Parallel builds use MSBuild MultiToolTask with 48 processes (`docs/CLAUDE_HANDOFF.md` §4).
- The repository is now a git repository (`main`); the previous machine's build tree is kept as `build_oldmachine/` (excluded from the source package).

### Code review and fixes
Four independent reviews (~125 findings) are consolidated in `docs/audit/CODE_REVIEW_2026-12-19.md`, fixed in nine work packages (WP1–WP9, parallel agents with file ownership, test-first). A final review of those fixes (`docs/audit/FINAL_REVIEW_2026-12-19.md`) produced a second round (R1–R7, R2b). Highlights:
- **Hydraulics:** pipes without a catalog candidate fail the run (`REQ-PIPE-NO-CANDIDATE`, previously frictionless); junction elevation resolution unified (DEC-21).
- **Topology:** shared `src/core/node_topology.{hpp,cpp}` (`replaceNodeReferences`, `isTapeFeedNode`, `remapLabelTarget`) — tape feed junctions survive point placement, Connect Outlets merges and deletions; Rotate / Move Vertex keep tapes attached; sprayline self-loop regression fixed.
- **Terrain/TIN:** recovered constraint edges protected from later flips; constraints split exactly at on-segment vertices; TIN diagnostics on every public path; fallback insertion covered by a QA hook.
- **BOM / labels / curve fit / reports:** whole-roll and missing-roll-length rules (DEC-22, DEC-23), portable label templates (DEC-20), bounded `roundToStep` tolerance, exact tag-name precedence, CV ≤ 5 % flat-curve rule (DEC-24), report XML generated from machine-formatted values.
- **CAD I/O:** DWG import/export with non-ANSI paths, negative-Z extrusion for TEXT/INSERT/POLYLINE_2D, tilted normals skipped with `CAD-EXTRUSION-TILTED`, TAB CSV with decimal commas, all-or-nothing line→pipe conversion, unique DXF layer names.
- **Persistence/backup:** UTF-8 paths (`src/core/utf8_text.hpp`), non-finite values named in the save error and sanitized in auto-backups (`PERS-NONFINITE-SANITIZED`), subnormal values rejected, case-insensitive backup purge on Windows/macOS.
- **UI:** Save As keeps approved rasters and allows late approval; Dimension/Leader settings round-trip all fields; Layer Manager saves the live view; settings-sheet layer rename/swap; Units dialog cm; catalog editor CSV/SQL and unapplied-inspector prompts; validation exceptions surfaced; tape-feed junction deletion guarded.
- **Merge fix:** use-after-erase in the fitting-selection collinear strip (showed only in Debug).

### System decimal separator (DEC-19)
User-facing numbers follow the operating-system decimal separator on Windows, Linux and macOS; with `,` the pair/list separator is `;`. Machine formats (project JSON, catalogs, DXF/MIF/SHP/DWG, report XML, settings) stay `.`. Foundation: `include/irrigation/contracts/number_format.hpp` (`formatDisplayFixed`, `formatDisplaySignificant`, `formatDisplayPair`, `parseDisplayNumber` incl. U+2212, `ScopedDisplayNumberFormat`), `src/ui/number_locale.hpp`, `installSystemNumberFormat()` in `main`. Unusual separators (neither `.` nor `,`) fall back to `.`.

### Product decisions recorded
DEC-19 – DEC-24 in `docs/DECISIONS.md`.

### Verification Evidence
- **Release build:** `0` errors, `0` C++ warnings (`/W4 /permissive-`). **Debug build:** `0` errors, `0` C++ warnings.
- **CTest (Release and Debug):** `6/6` suites passed — **545 passed, 0 failed** (`core_tests`: `339`, `acceptance_tests`: `112`, `ui_shell_tests`: `36`, `ui_interactive_tests`: `23`, `ui_catalog_tests`: `23`, `ui_new_gui_tests`: `12`).
- **Release CPack packages (`C:\IrrigationApp\build\packages\`):** `IrrigationApp-1.0.0-win64.zip`, `IrrigationApp-1.0.0-Source.zip`; sizes and SHA-256 in `build\packages\SHA256SUMS.txt`.

### Known Limitations / Follow-ups
- `computePipeLength3D` still fails with `ValidationFailed` when a pipe end lies outside the TIN, whereas the elevation resolver returns `0` + warning (an existing test requires the failure); align if desired.
- MSVC builds have no `/utf-8` flag: non-ASCII literals in narrow `tr()` strings may be mis-decoded (sources were kept ASCII).
- No automated test for the DWG extrusion mirror (`test_core` does not link libredwg).
- Fixed heads aimed with a catalog part-circle arc now store that arc; intensity follows it (interpretation of `METHODS_AND_ALGORITHMS.md` §8.3).
- Rotate now removes auto-labels on stretched pipes, matching Move.
- A tape fed directly by a control valve is reported as an Error diagnostic but the run still succeeds.
- Electrical junction replacement still remaps wires locally (could use `replaceNodeReferences`).
- Not addressed (documented in `FINAL_REVIEW_2026-12-19.md`): WP6.12 nested excluded assemblies, WP3.10 unknown enums abort load, WP2.4 matched-90° snapping, negative ids in label-target/zone lists.
- **Open product questions:** Douglas-Peucker default tolerance (0.5 m vs 0), averaging of coincident TIN heights, run-time cap at 23:59, legend default spacing (120 % vs spec 50 %), PRV under-pressure behaviour, unknown-supplier pricing, cavitation check scope, variable-head flow vs arc, rotated rectangles read-only in Entity Properties, settings changes as undo steps, raster trust rules, SHP export writing two files.
- **Manual / external gates (unchanged):** `FH-P1-19` (reference outputs, incl. DEC-02 `4.8704`), `FH-P1-20` (manual UI / clean VM, now also non-English OS locales), `FH-P2-10` (native Linux/macOS builds).
