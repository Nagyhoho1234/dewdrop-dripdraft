# Agent Assignments & Exclusive File Ownership (Milestone 1)

All four Phase 2 agents execute concurrently inside `C:\IrrigationApp` using isolated build directories to prevent CMake/MSBuild collisions.

> **Strict Rules for All Agents:**
> - Do NOT access `C:\IrriCad_RE` or any external product documentation.
> - Do NOT modify root `CMakeLists.txt`, `include/irrigation/contracts/**`, `include/irrigation/ui/theme_contract.hpp`, `tests/common/**`, `tests/ui/**`, or `docs/**` (except Agent D owns `docs/DESIGN_SYSTEM.md`).
> - Do NOT modify files owned by another agent.
> - Do NOT broaden the specification or start Milestone 2+ features.
> - If a contract change is needed, report the requested signature and rationale to the Lead and continue independent work.

---

## Agent A — Core Model and Persistence

- **Exclusive File Ownership:**
  - `src/core/**`
  - `include/application/core/**`
  - `tests/core/**`
- **Dedicated Build Directory:** `C:\IrrigationApp\build-agent-a`
- **Build & Test Targets:** `irrigation_core`, `test_core`
- **Tasks:**
  1. Complete `units.cpp` conversions across all unit enums (`US` & `Metric` presets, length, pressure, flow, velocity, area, volume, precipitation).
  2. Complete/verify `layers.cpp`, `catalog.cpp` (including `portsCanMate`), `entities.cpp`, and `project.cpp`.
  3. Implement `validator.cpp` (`IProjectValidator`) covering:
     - `REQ-LIM-001` quantitative limits (1 water supply, 1 pipe on water supply, <=4 junction connections, <=36 valves, <=1 valve per zone, <=200 pipes / <=400 junctions per mainline/zone, <=50 irrigation areas, 3–91 area vertices, <=260 supplier codes, multipliers `[0.0001, 9.9999]`).
     - `REQ-VAL-001`–`REQ-VAL-008` topological and domain rules (mainline/zone separation, block deleting control valve joining mainline & zone pipes, no direct outlet-to-supply path, unconnected outlet & valve diagnostics with `(X, Y)`, no duplicate parallel pipes or self-loops, no coincident point hydraulic entities with valve-under-head exception, 2-port inline constraint for pumps & inline misc hydraulics, 1-port online misc check, pumps/PRVs excluded from loops, unique non-empty zone names, irrigation area polygon checks, built-in & non-empty user layer deletion guards, catalog field & assembly rules including cycle detection and single-outlet-per-outlet-assembly rule).
  4. Implement `persistence.cpp` (`IProjectRepository`) using `nlohmann::json` following `docs/ARCHITECTURE.md` Section 4 exactly:
     - Deterministic sorted-key JSON output.
     - Full round-trip for all metadata, settings, layers, groups, views, catalog snapshot (all 17 groups + tables), all 17 entity types, persisted hydraulic results, selected fittings, and diagnostics.
     - Preserve unknown fields (`UnknownData::extraJson`), unknown entity types (`unknownEntitiesJson`), and unknown catalog items (`unknownItemsJson`).
     - Reject malformed JSON (`ErrorCode::ParseError`) and unsupported `schema_version` (`ErrorCode::UnsupportedSchemaVersion`).
     - Read-only file guard (`ErrorCode::ReadOnlyFile`) on load (unless `allowReadOnlyOpen`) and save.
     - Atomic-safe file write (write temp file in same directory, then rename/replace).
  5. Implement `auto_backup.cpp` (`IAutoBackupService`) and complete `project_service.cpp` (`IProjectService`) with backup-session suppression and clean dirty-flag management.
  6. Add comprehensive unit tests in `tests/core/`.
- **Must remain strictly Qt-independent.**

---

## Agent B — Qt Application Shell

- **Exclusive File Ownership:**
  - `src/ui/*` (top-level files only; do NOT modify `src/ui/style/**`)
  - `src/app/**`
- **Dedicated Build Directory:** `C:\IrrigationApp\build-agent-b`
- **Build & Test Targets:** `irrigation_ui`, `irrigation_app`
- **Tasks:**
  1. Implement `CanvasPlaceholderWidget` (`src/ui/canvas_placeholder_widget.hpp/.cpp`) marking the future 2D CAD canvas area without implementing drawing or editing.
  2. Implement `MainWindow` (`src/ui/main_window.hpp/.cpp`):
     - Constructor accepts `std::unique_ptr<irrigation::core::IProjectService>` (defaulting to `createProjectService()`).
     - Menu bar: wired `File` (`New`, `Open...`, `Save`, `Save As...`, `Exit`), disabled future-milestone stub menus (`Edit`, `View`, `Draw`, `Hydraulic`, `Design`, `Reports`, `Tools`), `Settings -> Units -> US Preset / Metric Preset` (wired to `IProjectService::setUnitPreset`), `Settings -> Theme -> Light / Dark` (wired to `irrigation::ui::style::applyTheme` and refreshing icons), and `Help -> About` (opening `style::createAboutDialog(this)`).
     - Minimal toolbar (`New`, `Open`, `Save`, `Save As`) using `style::loadIcon(...)`.
     - Status bar showing project name + dirty marker, active unit preset, entity count, and ready/status message.
     - Dynamic window title: `<displayName>[*] - IrrigationApp` (plus `[Backup]` if `isBackupSession`).
     - Unsaved-changes guard (`maybeSave()`) before `New`, `Open`, and close.
     - Non-modal programmatic methods (`newProjectAction`, `openProjectFile`, `saveCurrentProject`, `saveProjectToFile`, `setThemeMode`) usable by both menu slots and headless tests, plus `lastError()` getter and `errorOccurred` signal (do not call blocking `QMessageBox::exec()` from the programmatic methods).
     - Periodic `QTimer` connected to `IProjectService::triggerAutoBackup()` when `autoBackup.enabled` is true.
  3. Implement `src/app/main.cpp`: apply default theme via `style::applyTheme(app, ThemeMode::Light)`, set `app.setWindowIcon(style::appIcon())`, display `style::createSplashScreen()` during `MainWindow` construction and call `splash->finish(&window)` immediately after `window.show()` with no artificial delay.
- **Must NOT implement core validation/persistence logic or modify `src/ui/style/**`, `resources/branding/**`, `resources/icons/**`, or `resources/themes/**`.**

---

## Agent C — Acceptance Tests and Fixtures

- **Exclusive File Ownership:**
  - `tests/acceptance/**`
  - `tests/fixtures/**`
  - `testdata/**`
  - `tests/PENDING_TESTS.md`
- **Dedicated Build Directory:** `C:\IrrigationApp\build-agent-c`
- **Build & Test Targets:** `irrigation_core`, `test_acceptance`
- **Tasks:**
  1. Create `.irrproj` JSON fixtures in `testdata/` following `docs/ARCHITECTURE.md` Section 4 exactly:
     - `empty_project.irrproj`
     - `at01_single_outlet_us.irrproj`, `at01_single_outlet_metric.irrproj`
     - `at02_four_corner_turf_us.irrproj`, `at02_four_corner_turf_metric.irrproj`
     - `unknown_fields_project.irrproj`
     - `invalid_malformed.irrproj`, `invalid_schema_version.irrproj`, `invalid_two_water_supplies.irrproj`, `invalid_direct_outlet_supply.irrproj`
  2. Create programmatic C++20 fixture builders in `tests/fixtures/` using ONLY `include/irrigation/contracts/**` (Reference Test Catalog, AT-01, AT-02 `L`/`Z`, AT-03a/b/c/d, boundary cases: 36 vs 37 zones, 4 vs 5 junction connections, 91 vs 92 irrigation area vertices, 260 vs 261 supplier codes, 2 vs 3 pump connections, duplicate parallel pipe, valve-under-head exception, assembly cycle, built-in vs user layer deletion).
  3. Implement acceptance tests in `tests/acceptance/` exercising only public contracts (`IProjectRepository`, `IProjectValidator`, `IAutoBackupService`, `IProjectService`, `units.hpp`).
  4. Write `tests/PENDING_TESTS.md` documenting every `ACCEPTANCE_TESTS.md` requirement that depends on post-Milestone-1 interfaces, mapped to its Roadmap milestone.
- **Must NOT modify production code or weaken requirements to make tests pass.**

---

## Agent D — Design System and Visual Assets

- **Exclusive File Ownership:**
  - `docs/DESIGN_SYSTEM.md`
  - `resources/branding/**`
  - `resources/icons/**`
  - `resources/themes/**`
  - `src/ui/style/**` (except do not modify `src/ui/style/CMakeLists.txt` unless strictly needed; its `CONFIGURE_DEPENDS` globs pick up new files automatically)
- **Dedicated Build Directory:** `C:\IrrigationApp\build-agent-d`
- **Build & Test Targets:** `irrigation_style`, `irrigation_app`
- **Tasks:**
  1. Author `docs/DESIGN_SYSTEM.md` defining a modern, restrained engineering/CAD visual system: color tokens, spacing scale, typography, icon sizes (`16/20/24 px`), control states, light/dark token tables, icon registry mapping, and asset license attribution.
  2. Create scalable SVG command icons under `resources/icons/light/` and `resources/icons/dark/` for every `IconId` in `include/irrigation/ui/theme_contract.hpp` (consistent open-source/MIT-style vector icons for standard commands + original SVG artwork for irrigation-specific commands). Record licenses/provenance in `resources/icons/LICENSE.md`.
  3. Create neutral temporary branding assets using working name `IrrigationApp`: `resources/branding/app-icon.svg`, `resources/branding/wordmark-light.svg`, `resources/branding/wordmark-dark.svg`.
  4. Author crisp Light and Dark QSS stylesheets: `resources/themes/light.qss`, `resources/themes/dark.qss`.
  5. Implement all functions declared in `include/irrigation/ui/theme_contract.hpp` (`theme_manager.cpp`, `icon_registry.cpp`, `splash_screen.cpp`, `about_dialog.cpp`). Splash screen must NOT deliberately delay startup.
- **Must NOT modify core logic, project persistence, tests, Agent B's UI files (`src/ui/*`, `src/app/**`), or copy/derive assets from the original commercial application. No raster screenshots as UI assets.**

---

## Milestone 2 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply:
- **Agent A:** `src/core/curve_fitting.cpp`, `src/core/catalog_sqlite.cpp`, `src/core/catalog_manager.cpp`, `price_basis` support in `src/core/persistence.cpp`, and M2 unit tests in `tests/core/`.
- **Agent B:** `src/ui/curve_fit_dialog.hpp/.cpp`, `src/ui/catalog_editor_window.hpp/.cpp`, and enabling `Tools -> Component Catalog Editor...` + unit/theme sync in `src/ui/main_window.hpp/.cpp`.
- **Agent C:** `tests/acceptance/test_catalog_m2_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 14 SVG icons (`7 × light` + `7 × dark`) for M2 `IconId` entries (`catalog-editor`, `curve-fit`, `undo`, `redo`, `merge`, `copy`, `paste`), `src/ui/style/icon_registry.cpp`, `resources/icons/LICENSE.md`, `docs/DESIGN_SYSTEM.md`, and extended form/table/tree QSS styling in `resources/themes/{light,dark}.qss`.

---

## Milestone 3 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply:
- **Agent A:** `src/core/geometry_cad.cpp`, `src/core/cad_editing.cpp`, multi-step Undo/Redo + Undelete in `src/core/project_service.cpp`, new `GeometricPrimitiveEntity` fields in `src/core/persistence.cpp`, and M3 unit tests in `tests/core/`.
- **Agent B:** `src/ui/plan_viewport_widget.hpp/.cpp`, `src/ui/layer_manager_dialog.hpp/.cpp`, `src/ui/birds_eye_widget.hpp/.cpp`, `src/ui/cad_dialogs.hpp/.cpp`, and wiring `MainWindow` menus/toolbars/status bar/docks.
- **Agent C:** `tests/acceptance/test_cad_m3_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 28 SVG icons (`14 × light` + `14 × dark`) for M3 `IconId` entries, `src/ui/style/icon_registry.cpp` (43 total), `resources/icons/LICENSE.md`, `docs/DESIGN_SYSTEM.md`, and extended dock/CAD-toolbar/viewport/status-badge QSS in `resources/themes/{light,dark}.qss`.

---

## Milestone 4 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply:
- **Agent A:** `src/core/network_layout.cpp` (outlet coupling, hydraulic/electrical placement, automatic pipe splitting, role classification, rubberband move, `AT-03d` delete guard + junction restore, live flow, object info, symbol scaling, wetted arc, `Sprayline`/`Autohead`, `ConnectOutlets`, `DEC-18` singleton WS conversion) and `tests/core/test_network_layout.cpp`.
- **Agent B:** `src/ui/hydraulic_dialogs.hpp/.cpp`, hydraulic/electrical tools & rendering in `src/ui/plan_viewport_widget.hpp/.cpp`, and `MainWindow` wiring (`Hydraulic` menu, `hydraulicToolBar`, `statusFlowLabel`, `View -> Wetted Radii`, `Edit -> Select Connected`, `Tools -> Connect Outlets / Convert to Water Supply`, `Settings -> Miscellaneous`, `Reports -> Object Info`).
- **Agent C:** `tests/acceptance/test_network_m4_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 10 SVG icons (`5 × light` + `5 × dark`) for M4 `IconId` entries (`misc-hydraulic`, `sprayline`, `autohead`, `electrical-wire`, `wetted-radii`), `src/ui/style/icon_registry.cpp` (48 total), `resources/icons/LICENSE.md`, `docs/DESIGN_SYSTEM.md`, and extended `hydraulicToolBar` / `statusFlowLabel` QSS in `resources/themes/{light,dark}.qss`.

---

## Milestone 5 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply:
- **Agent A:** `src/core/terrain_areas.cpp` (constrained Delaunay/TIN per `DEC-08`, Douglas-Peucker, `Convert to Elevations`, 3D length, `Irrigation Area` nesting/overlap/zone-span validation, `0.5 R` boundary arc alignment, water requirements + `DEC-10` proportional area, `Show Flow` lasso), auto-align hook in `src/core/network_layout.cpp` (`placeOutlet`), and `tests/core/test_terrain_and_areas.cpp`.
- **Agent B:** `src/ui/terrain_area_dialogs.hpp/.cpp`, M5 tools/rendering in `src/ui/plan_viewport_widget.hpp/.cpp`, and `MainWindow` wiring (`Draw -> Contour / Spot Height`, `Hydraulic -> Area`, `Tools -> Convert to Elevations...`, `Reports -> Show Flow`, toolbar icons).
- **Agent C:** `tests/acceptance/test_terrain_areas_m5_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 8 SVG icons (`4 × light` + `4 × dark`) for M5 `IconId` entries (`draw-contour`, `draw-spot-height`, `show-flow-lasso`, `convert-elevations`), `src/ui/style/icon_registry.cpp` (52 total), `resources/icons/LICENSE.md`, and `docs/DESIGN_SYSTEM.md`.

---

## Milestone 6 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/c`), and strict contract rules apply. Milestone 6 is purely headless Qt-independent hydraulic modeling and analysis (Agents B and D are not assigned).
- **Agent A:** `src/core/hydraulics_models.cpp`, `src/core/hydraulic_engine.cpp`, `tests/core/test_hydraulics_models.cpp`, and `tests/core/test_hydraulic_engine.cpp`.
- **Agent C:** `tests/acceptance/test_hydraulics_m6_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.

---

## Milestone 7 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply.
- **Agent A:** `src/core/hydraulic_reports.cpp` (all 4 hydraulic report kinds, 6 export formats, atomic file export, `buildZonePressureMarkers`) and `tests/core/test_hydraulic_reports.cpp`.
- **Agent B:** `src/ui/design_dialogs.hpp/.cpp`, pipe color / connectivity-mark / zero-flow / pressure-limit overlays in `src/ui/plan_viewport_widget.hpp/.cpp`, and `Design` / `Reports` menus, toolbar, interactive workflow, and non-modal programmatic API in `src/ui/main_window.hpp/.cpp` (`Qt6::PrintSupport` linked in `src/ui/CMakeLists.txt`).
- **Agent C:** `tests/acceptance/test_reports_m7_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 12 SVG icons (`6 × light` + `6 × dark`) for M7 `IconId` entries (`design-parameters`, `clear-connectivity-marks`, `view-errors`, `pressure-limits`, `report-export`, `report-print`), `src/ui/style/icon_registry.cpp` (58 total), `resources/themes/{light,dark}.qss` (report viewer & diagnostics styling), `resources/icons/LICENSE.md`, and `docs/DESIGN_SYSTEM.md`.

---

## Milestone 8 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply.
- **Agent A:** `src/core/fitting_selection.cpp`, `src/core/bom_costing.cpp`, Reference Test Catalog fitting enrichment in `src/core/catalog_manager.cpp`, and unit tests `tests/core/test_fitting_selection.cpp` and `tests/core/test_bom_costing.cpp`.
- **Agent B:** `src/ui/fittings_bom_dialogs.hpp/.cpp` and enabling fitting selection, overrides, matching/multiplier tables, costing options, and all 5 BOM reports in `src/ui/main_window.hpp/.cpp`.
- **Agent C:** Enriching `makeReferenceTestCatalog()` in `tests/fixtures/fixture_builders.cpp`, creating `tests/acceptance/test_fittings_bom_m8_acceptance.cpp`, and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 8 SVG icons (`4 × light` + `4 × dark`) for M8 `IconId` entries (`pipe-matching-table`, `show-fittings`, `supplier-multipliers`, `bom-report`), `src/ui/style/icon_registry.cpp` (62 total), `resources/icons/LICENSE.md`, and `docs/DESIGN_SYSTEM.md`.

---

## Milestone 9 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply.
- **Agent A:** `src/core/labeling.cpp`, `src/core/plotting.cpp`, and unit tests `tests/core/test_labeling.cpp` and `tests/core/test_plotting.cpp`.
- **Agent B:** `renderPlanToPainter` in `src/ui/plan_viewport_widget.hpp/.cpp`, `src/ui/plot_dialogs.hpp/.cpp` (including `exportPlanToPdf` / `exportPlanToImage`), and menu/toolbar/non-modal programmatic API wiring in `src/ui/main_window.hpp/.cpp`.
- **Agent C:** `tests/acceptance/test_labeling_plot_m9_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 10 SVG icons (`5 × light` + `5 × dark`) for M9 `IconId` entries (`create-labels`, `pipe-reductions`, `plot-layout`, `export-pdf`, `export-image`), `src/ui/style/icon_registry.cpp` (67 total), `resources/icons/LICENSE.md`, and `docs/DESIGN_SYSTEM.md`.

---

## Milestone 10 Parallel Assignments (Same Exclusive Ownership)

Same exclusive file ownership, build directory isolation (`build-agent-a/b/c/d`), and strict contract rules apply.
- **Agent A:** `src/core/cad_import_export.cpp`, `src/core/project_maintenance.cpp`, and unit tests `tests/core/test_cad_import_export.cpp` and `tests/core/test_project_maintenance.cpp`.
- **Agent B:** Referenced raster image rendering in `src/ui/plan_viewport_widget.hpp/.cpp`, `src/ui/import_repair_dialogs.hpp/.cpp`, and `File`/`Edit`/`Tools`/`Settings`/`User Tools` menu & non-modal API wiring in `src/ui/main_window.hpp/.cpp`.
- **Agent C:** `tests/acceptance/test_import_repair_m10_acceptance.cpp` and updating `tests/PENDING_TESTS.md`.
- **Agent D:** 10 SVG icons (`5 × light` + `5 × dark`) for M10 `IconId` entries (`import-vector`, `export-vector`, `import-image`, `scale-image`, `repair-project`), `src/ui/style/icon_registry.cpp` (72 total), `resources/icons/LICENSE.md`, and `docs/DESIGN_SYSTEM.md`.
