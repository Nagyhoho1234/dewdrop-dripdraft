# Dewdrop DripDraft — Code Review Handoff for Claude

**Date:** 2026-12-19
**Workspace:** `C:\IrrigationApp` (not a git repository)
**Product Display Name:** Dewdrop DripDraft
**Internal CMake / Binary / Settings IDs:** `irrigation_app`, `QSettings("IrrigationApp", "IrrigationApp")`

This handoff gives you everything needed to review the architecture, core algorithms, UI, security hardening, test quality, licensing, and release readiness of **Dewdrop DripDraft**.

---

## 1. Project Identity, Environment & Hard Boundaries

- **Platform & Toolchain:** Windows 11, C++20, CMake, Visual Studio 2026 (v18) / MSVC 19.52 x64 (`/W4 /permissive-`; the VS 2022 v143 toolset is not installed on this machine), Qt 6.8.3 (`C:/Qt/6.8.3/msvc2022_64`), vcpkg classic (`C:/vcpkg/installed/x64-windows`).
- **License:** **GPL-3.0-or-later**
  - Root license & notices: `LICENSE`, `THIRD_PARTY_NOTICES`, `vcpkg.json`
  - Compliance & source-distribution docs: `docs/SOURCE_DISTRIBUTION.md`, `docs/audit/LICENSE_AUDIT.md`, `docs/audit/full_health/LICENSE_HEALTH.md`, `resources/icons/LICENSE.md`
  - SPDX headers on first-party `.hpp`/`.cpp` files (`// SPDX-License-Identifier: GPL-3.0-or-later`, `// Copyright (C) 2026 IrrigationApp Contributors`).
  - Third-party dependencies: GPL-3.0 `libredwg` (+ `iconv-2`, `charset-1`), LGPLv3 Qt 6, Public Domain SQLite3, MIT `nlohmann-json`, custom built-in TIFF/PCX raster codecs (`src/ui/raster_codec.cpp`).
- **Architectural & Scope Boundaries:**
  - `include/irrigation/contracts/` (**24 pure C++20 STL headers**) and `src/core/` (**25 `.cpp` files**) must remain **100% Qt-independent** with zero third-party headers or symbols leaking into public contracts.
  - Legacy integrations permanently excluded as `WONT_FIX_LEGACY` (`DEC-14`): OLE container embedding, WinTab digitizers, direct serial pen plotters.
  - `C:\IrriCad_RE` contains original reference docs for compliance audits only. Never copy/trace vendor assets or introduce prohibited vendor/product names, extensions, or error codes into first-party UI or public docs.

---

## 2. Authoritative Documentation Map

### Product Scope, Decisions & Architecture
- `docs/SPEC.md` — functional and domain requirements
- `docs/DECISIONS.md` — authoritative product-owner decisions (all 18 OQs `CLOSED`)
- `docs/OPEN_QUESTIONS.md` — closed question index linking to `DECISIONS.md`
- `docs/ROADMAP.md` — milestone plan
- `docs/ACCEPTANCE_TESTS.md` — acceptance criteria
- `docs/ARCHITECTURE.md` — layer boundaries, contract design, provenance
- `docs/DESIGN_SYSTEM.md` — light/dark tokens, icons, typography, spacing
- `docs/M13_TAPE_MATRIX.md` — Milestone 13 integral-emitter tape/dripline matrix
- `docs/PORTING_LINUX_MACOS.md` — Linux/macOS build & portability plan
- `docs/PROGRESS.md` — chronological log (latest: **Section 21**)

### Detailed UI & Algorithm Specs (Recent Implementation Targets)
- `docs/GUI_LAYOUT_AND_TOOLBARS.md` — docking layout, 14 menus, toolbars, Layer Bar, Curve Fit panel, Status Bar
- `docs/MENUS_AND_COMMANDS.md` — menu hierarchy, context menus, command state machines, shortcuts
- `docs/DIALOGS_AND_CONTROLS.md` — entity/CAD/hydraulic/plot/BOM/catalog dialogs and 14-tab Settings sheet
- `docs/REPORTS_TEMPLATES_AND_UI_APPENDICES.md` — report schemas, `#KEYWORD#` tables, 51 line types, sort keys, palettes
- `docs/METHODS_AND_ALGORITHMS.md` — mathematical, hydraulic, DEM, tape, macro, fitting, plotting, labeling, CAD & maintenance algorithms

### Audits & External Verification Artifacts
- `docs/audit/full_health/EXECUTIVE_HEALTH_REPORT.md`
- `docs/audit/full_health/FINDINGS.csv`
- `docs/audit/full_health/RELEASE_CHECKLIST.md`
- `docs/audit/full_health/ORIGINAL_REFERENCE_RUNBOOK.md` (12 unresolved reference-parity cases; **do not modify or invent outputs**)
- `docs/audit/MANUAL_UI_RUNBOOK.md` (native Windows desktop & clean-VM checks)

---

## 3. Repository Layout & File Counts

| Directory | Files | Purpose |
|---|---:|---|
| `include/` (`include/irrigation/contracts/`) | 26 (24 headers) | Pure C++20 STL public contracts |
| `src/core/` | 26 (25 `.cpp` + `CMakeLists.txt`) | Qt-independent core library (`irrigation_core`) |
| `src/ui/` (includes `src/ui/style/`) | 49 | Qt 6 widgets, dialogs, docks, theme/icon system, raster codec (`irrigation_ui`, `irrigation_style`) |
| `src/app/` | 3 | `main.cpp`, `app_icon.rc`, `CMakeLists.txt` (`irrigation_app`) |
| `resources/` | 290 | Dewdrop DripDraft SVGs + `app-icon.ico`, SVG command icons + license, light/dark QSS |
| `tests/core/` | 21 | Core unit & regression tests (`test_core`) |
| `tests/acceptance/` | 16 | Acceptance suites M1–M13 (`test_acceptance`) |
| `tests/ui/` | 5 | Qt Test suites (`test_ui_shell`, `test_ui_interactive`, `test_ui_catalog`, `test_ui_new_gui`) |
| `docs/` | 45 | Specs, UI/algorithm docs, audits, handoff |

### Key Files by Subsystem
- **Contracts (`include/irrigation/contracts/`):** `types.hpp`, `units.hpp`, `layers.hpp`, `entities.hpp`, `catalog.hpp`, `catalog_store.hpp`, `project.hpp`, `project_service.hpp`, `validation.hpp`, `persistence.hpp`, `geometry_cad.hpp`, `cad_editing.hpp`, `cad_import_export.hpp`, `network_layout.hpp`, `terrain_areas.hpp`, `curve_fitting.hpp`, `hydraulics_models.hpp`, `hydraulic_engine.hpp`, `hydraulic_reports.hpp`, `fitting_selection.hpp`, `bom_costing.hpp`, `labeling.hpp`, `plotting.hpp`, `project_maintenance.hpp`.
- **Core (`src/core/`):** `hydraulics_models.cpp`, `hydraulic_engine.cpp`, `hydraulic_reports.cpp`, `terrain_areas.cpp`, `network_layout.cpp`, `fitting_selection.cpp`, `bom_costing.cpp`, `labeling.cpp`, `plotting.cpp`, `curve_fitting.cpp`, `cad_import_export.cpp`, `cad_editing.cpp`, `geometry_cad.cpp`, `persistence.cpp`, `auto_backup.cpp`, `catalog_sqlite.cpp`, `catalog_manager.cpp`, `project_maintenance.cpp`, `project_service.cpp`, `validator.cpp`, `layers.cpp`, `units.cpp`, `entities.cpp`, `catalog.cpp`, `project.cpp`.
- **UI (`src/ui/` & `src/ui/style/`):** `main_window.cpp/.hpp`, `plan_viewport_widget.cpp/.hpp` (~5,935 LOC), `layer_manager_dialog.cpp/.hpp`, `birds_eye_widget.cpp/.hpp`, `catalog_editor_window.cpp/.hpp`, `curve_fit_panel.cpp/.hpp`, `curve_fit_dialog.cpp/.hpp`, `settings_sheet_dialog.cpp/.hpp`, `fittings_bom_dialogs.cpp/.hpp`, `hydraulic_dialogs.cpp/.hpp`, `drawing_dialogs.cpp/.hpp`, `cad_dialogs.cpp/.hpp`, `plot_dialogs.cpp/.hpp`, `terrain_area_dialogs.cpp/.hpp`, `design_dialogs.cpp/.hpp`, `import_repair_dialogs.cpp/.hpp`, `match_change_dialog.cpp/.hpp`, `object_info_dialog.cpp/.hpp`, `toolbar_customize_dialog.cpp/.hpp`, `line_types.hpp`, `path_utils.hpp`, `raster_codec.cpp/.hpp`, plus `style/{about_dialog.cpp, icon_registry.cpp, splash_screen.cpp, style_tokens.hpp, theme_manager.cpp}`.

---

## 4. Build, Test & Packaging Commands (Windows PowerShell 5.1)

> Note: Windows PowerShell 5.1 does **not** support `&&` or `||`. Use `;` and check `$LASTEXITCODE`.

```powershell
# Configure (once)
cmake -S C:\IrrigationApp -B C:\IrrigationApp\build -G "Visual Studio 18 2026" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake

# Use all 24 cores / 48 threads (MultiToolTask + per-project /MP)
$env:UseMultiToolTask='true'; $env:EnforceProcessCountAcrossBuilds='true'

# Debug build & full CTest
cmake --build C:\IrrigationApp\build --config Debug --parallel 48 -- /p:CL_MPCount=48
ctest --test-dir C:\IrrigationApp\build -C Debug -j 16 --output-on-failure

# Release build & full CTest
cmake --build C:\IrrigationApp\build --config Release --parallel 48 -- /p:CL_MPCount=48
ctest --test-dir C:\IrrigationApp\build -C Release -j 16 --output-on-failure
# (UI test post-build DLL copy / windeployqt can race under parallel builds: re-run the build once if it fails with file-in-use.)

# Release CPack binary + source ZIPs
Push-Location C:\IrrigationApp\build
cpack -C Release -G ZIP --config CPackConfig.cmake -B C:\IrrigationApp\build\packages
cpack -G ZIP --config CPackSourceConfig.cmake -B C:\IrrigationApp\build\packages
Pop-Location
```

### Last Verified Baseline (2026-12-19)
- **Debug build:** 0 errors, 0 C++ warnings (`/W4 /permissive-`)
- **Debug CTest:** **6/6 suites passed** (24.88 s)
- **Release build:** 0 errors, 0 C++ warnings (`/W4 /permissive-`)
- **Release CTest:** **6/6 suites passed** (5.35 s) — **363 passed, 0 failed, 0 skipped**:
  - `core_tests`: **196 passed**
  - `acceptance_tests`: **112 passed**
  - `ui_shell_tests`: **14 passed**
  - `ui_interactive_tests`: **20 passed**
  - `ui_catalog_tests`: **9 passed**
  - `ui_new_gui_tests`: **12 passed**
- **Release CPack Packages (`C:\IrrigationApp\build\packages\`):**
  - `IrrigationApp-1.0.0-win64.zip`: `32,280,419` bytes, SHA-256 `7ECE075581F236B1FAB20D34503EF029B6BEAD7E5273D899EC6AF2AE97C19A0C`
  - `IrrigationApp-1.0.0-Source.zip`: `1,801,672` bytes, SHA-256 `318783D1582B238929AA3C98F89448E4F4723F90DE617DB27FA8CEEAAEC345F6`
  - Isolated extraction check: **0 Debug DLLs** (note: `qcertonlybackend.dll` and `qschannelbackend.dll` are Release TLS plugins whose names happen to end in `d`), **0 `dumpbin /DEPENDENTS` Debug CRT/Qt deps**, bare-env launch (`PATH=C:\Windows\System32;C:\Windows`) alive `>= 3 s`.

---

## 5. Most Recent Changes (Highest-Priority Review Targets)

1. **`METHODS_AND_ALGORITHMS.md` 12-Item Gap Closure** (`docs/PROGRESS.md` Section 21)
   - Contract additions: `ShowFlowSummary` (`tapeCount`, `skippedMultiCrossingTapeCount`, `diagnostics`) in `terrain_areas.hpp`; `LabelSettings::lengthAllowance = 0.9` in `labeling.hpp`; `AutoheadResult::warnings` in `network_layout.hpp`; `LegendSpec::orderIndex = 1` in `plotting.hpp`.
   - `src/core/hydraulics_models.cpp`: power-law nozzle tolerance window intersected with `[minPressureM, maxPressureM]` (§3.3 #3); `solveTapeLateralIteration` switched to `<= 200` virtual emitters and smooth-pipe Darcy-Weisbach at `nu = 1.13e-6 m²/s` across laminar / linear-transition / Swamee-Jain turbulent regimes, ignoring `roughnessC` (§6.1).
   - `src/core/hydraulic_engine.cpp`: `REQ-HYD-CAVITATION` warning below `-6.0 m` (§3.4 #3); unregulated tapes (midpoint in least squares) vs. regulated tapes (`max(submainMinPressureM + drop)` floor) and `max(H_v,unreg, H_v,reg)` for mixed zones (§4.3).
   - `src/core/terrain_areas.cpp`: exact segment-vs-ring tape clipping and `> 2`-crossing skip (`SHOWFLOW-TAPE-CROSSINGS`) in `computeShowFlowLasso` (§7.3); partial fixed-arc (`< 360°`) inward rotation preserving `arcDeg`/`flowLh` while leaving `360°` fixed circles untouched (§8.3).
   - `src/core/network_layout.cpp`: fixed `placeAutohead` spacing to `%` of wetted diameter `2R` (`50% = 1.00R`), perimeter-first equal-interval edge division with infeasible-edge warnings, interior grid fill with `0.5 * sMin` clearance, and `Variable`/`Matched`/`Fixed` arc/flow matching (§8.1).
   - `src/core/plotting.cpp`: legend row pitch fixed to `h_text * (1 + spacingPct / 100)`, `orderIndex` serialized with default `1`, sequential spill across legend boxes sharing a `LegendKind` (§10 #4).
   - `src/core/labeling.cpp`: full 7-operator arithmetic (`+`, `-`, `*`, `/`, `^`, `|`, `%`) with bracketed RHS and div/mod-by-zero guards; `lengthAllowance` (`0.9`) in `adjustTextHeightForLength`; cumulative deflection check vs. chain seed segment when combining pipe labels (§11 #1–2); `createPipeReductions` offset along smaller pipe (`kSpace * B_base * (S_sym / 5.0)`, capped at `0.45 * smallLen`), rotation alignment, smaller-pipe color inheritance, dual-location idempotence (§11 #3).
   - `src/core/project_maintenance.cpp`: `REPAIR-SPAN-12KM` (Info) and `REPAIR-SPAN-66KM` (Warning) diagnostics in `repairProject` and `compressProject` (§10 #1, §14 #2).
   - `src/ui/plan_viewport_widget.cpp`: `< 100` visible on-screen object bailout in `commitHatchOrFillSeed` (§12 #1).
   - Tests: `+10` new core tests (`test_hydraulics_models.cpp`, `test_tapes_m13.cpp`, `test_hydraulic_engine.cpp`, `test_terrain_and_areas.cpp`, `test_network_layout.cpp`, `test_plotting.cpp`, `test_labeling.cpp`, `test_project_maintenance.cpp`), updated `AC-M11-ARITH` in `tests/acceptance/test_m11_m12_acceptance.cpp`, and added `seedHatchFillBailsOutAt100VisibleObjects` in `tests/ui/test_ui_new_gui.cpp`.
2. **Dewdrop DripDraft Rebranding & Windows PE Icon** (`docs/PROGRESS.md` Section 20)
   - `resources/branding/app-icon.svg`, `app-icon.ico` (16/24/32/48/64/256 px), `wordmark-light.svg`, `wordmark-dark.svg`, `src/app/app_icon.rc`.
3. **Full GUI Spec Audit Fixes & Portability Prep** (`docs/PROGRESS.md` Sections 18–19)
   - 14 menus, 11 toolbars, Layer Bar (`line_types.hpp` 52 line types), Bird's Eye View, Catalog Editor + Curve Fit panel, 14-tab Settings sheet, 5-tab Import/Export settings, Pipe Fitting Matching Table, Supplier Multipliers, 10-checkbox Costing options, Report Viewer 3-panel status bar, `path_utils.hpp`.

---

## 6. Intentional Decisions, Open External Gates & Caveats

- **`DEC-02` Hazen-Williams Exponent (`4.8704` vs `4.871`):** Intentionally kept at `4.8704` (asserted to `1e-9` in existing tests) per `DEC-02` until external `REF-VER-01` outputs are provided. Do not change silently.
- **Unresolved External / Manual Release Gates (still open):**
  - `FH-P1-19`: 12 numerical parity cases in `docs/audit/full_health/ORIGINAL_REFERENCE_RUNBOOK.md` awaiting original reference software outputs.
  - `FH-P1-20`: Native Windows desktop interactive & clean-VM verification in `docs/audit/MANUAL_UI_RUNBOOK.md`.
  - `FH-P2-10`: Native Linux/macOS build & runtime verification (`docs/PORTING_LINUX_MACOS.md`).
  - Distribution-only placeholder: Maintainer contact info in `docs/SOURCE_DISTRIBUTION.md`.
- **Line-Ending & Tooling Notes:**
  - Some legacy files (`src/core/labeling.cpp`, `src/ui/main_window.cpp`, `src/ui/fittings_bom_dialogs.cpp`) use CRLF line endings.
  - Because this workspace is not a git repo, review files directly on disk rather than expecting `git diff`.

---

## 7. Suggested Code Review Checklist for Claude

1. **Hydraulics & Numerical Accuracy**
   - `src/core/hydraulics_models.cpp`: Check Darcy-Weisbach transition blend monotonicity (`2000 < Re < 4000`), `emittersPerStation` scaling of barb loss `kd * emittersPerStation * v^2/(2g)`, shooting-method bracket/convergence edge cases on steep downhill tapes, and disjoint nozzle `[minPressureM, maxPressureM]` handling.
   - `src/core/hydraulic_engine.cpp`: Check regulated vs. unregulated vs. mixed tape valve-pressure logic when a regulated tape also sits downstream of a PRV, `REQ-HYD-CAVITATION` threshold checks, PRV zone-abort behavior (`DES-602`), and `(Max - Min)/Max * 100` variation math (`REF-VAR-01`).
2. **Geometry, Terrain & Layout Macros**
   - `src/core/network_layout.cpp`: Check `placeAutohead` edge division for CW vs. CCW polygons, concave vertices, very short edges, and `Matched` vs. `Variable` arc/flow matching.
   - `src/core/terrain_areas.cpp`: Check `computeShowFlowLasso` clipping on collinear polygon edges, vertices lying directly on the lasso ring, and self-touching polylines; check `alignOutletWithRing` for partial `Fixed` arcs and `360°` exclusion.
3. **Labeling, Plotting & BOM**
   - `src/core/labeling.cpp`: Check 7-operator arithmetic parser on negative numbers, chained operators, bracketed `USER<TAG>` vs. built-in numeric keywords, `^` overflow/NaN, and `%` negative operands; check BFS cumulative deflection dependence on `seedId` iteration order; check `createPipeReductions` for 3-pipe junctions and very short segments.
   - `src/core/plotting.cpp`: Check legend spill when a legend box is too short even for its title or first row, and check JSON round-trip with older `.irrtpl` files missing `orderIndex`.
   - `src/core/bom_costing.cpp`: Spot-check Y/A/X assembly expansion, DAG memoization, and roll pricing rounding order (`DEC-12`).
4. **UI Architecture, Memory Safety & Portability**
   - Review `src/ui/plan_viewport_widget.cpp` (~5,935 LOC) and `src/ui/main_window.cpp` for decomposition candidates, Qt ownership/signal hygiene, Undo/Redo atomicity, `commitHatchOrFillSeed` off-layer/bounds edge cases (e.g., `PipeEntity` bounds), and any Windows-only assumptions blocking Linux/macOS builds.
5. **Security & Parser Hardening**
   - `src/core/persistence.cpp`: Bounded JSON depth parser (`64`-level nesting protection).
   - `src/core/cad_import_export.cpp`: DXF arc `fmod` bounds, MIF/SHP/DWG allocation caps, corrupt-file diagnostics.
   - `src/core/auto_backup.cpp`: Backup directory containment & deletion safety.
   - `src/ui/raster_codec.cpp`: TIFF/PCX dimension & allocation overflow checks.
6. **Test Quality**
   - Confirm newly added tests check independent analytical truth rather than mirroring production formulas, and flag missing boundary/negative/locale/round-trip coverage.
