# Prioritized Remediation Plan (Post-Stage A Audit — Stage B Status Updated 2026-12-19)

> **Stage B Remediation Status (Updated 2026-12-19 — Part 2 + M13 + GPL-3.0 Complete):**
> - **DONE & VERIFIED:** `P0-DWG` (LibreDWG 0.13.3 binary DWG read/write + external fixtures), `P0-REF04` (15-row verbatim Appendix C table fixed; runtime parity `NOT_VERIFIED`), `P0-REF05` (defaults aligned to `FQHelp` Fig 5-117/5-119; runtime tie-break `NOT_VERIFIED`), **`REF-VAR-01`** (`DOCUMENT_VERIFIED` — `(Max-Min)/Max × 100`), **`REF-VER-06`** (`DOCUMENT_VERIFIED` — `FQHelp` `DES 602` zone-wide unadjusted pressures), `P0-REFVER` (worksheet + consolidated [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md)), **`P1-M11`** (Arithmetic Labels), **`P1-M12`** (Nozzle Assemblies), **`P1-M13`** (`REQ-DOM-050` & `REQ-CALC-010` — Driplines/Tapes full vertical slice with emitter-by-emitter solver, `AC-M13-01..06` passing), **`P1-CATSYNC`** (`Tools -> Seed Reference Catalog into Project` / `Sync Embedded Catalog`), **`P1-MIF`** (MIF/MID export), **`P1-UNITS`** (Circular Cursor unit, `PlotContext::materialCost`, `#LHRS#`/`#MILE#`), **`P2-CADUI`** (`Edit -> Modify` / `Select Last/Adjoining/Screen` / `Running Snaps` / 4 new tabular reports / `Check Outlet Connectivity` / `Recent Files`), **`P2-PDF`/Rasters** (built-in TIFF/PCX/WMF load & PNG/BMP/JPG/TIFF/WMF/EMF export with real fixtures), **`P2-TESTS`** (`test_ui_interactive.exe` 9/9 + standalone `qoffscreend.dll` bare-env passing), **`P2-SPEC`** (all 44 `MISSING_IN_SPEC` triaged 1-to-1 in `SPEC_COVERAGE.md`), **P3 cleanup** (dead `CanvasPlaceholderWidget` removed, `OutletDialog` error banner fixed), and **GPL-3.0 licensing compliance** (`LICENSE`, `THIRD_PARTY_NOTICES`, `LICENSE_AUDIT.md`, About dialog, deployment).
> - **STILL OPEN (BLOCKING RELEASE — MANUAL VERIFICATION ONLY):**
>   1. `REF-VER-01`–`05` (`NOT_VERIFIED`) — awaiting original reference software runs recorded in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md).
>   2. 3 OS-driver / interactive desktop checks — documented in [`MANUAL_UI_RUNBOOK.md`](MANUAL_UI_RUNBOOK.md).

Prioritized strictly per release audit severity and user instructions:

- **P0:** Crashes, incorrect calculations, data loss, broken persistence, release-blocking binary DWG & reference-verification mismatches.
- **P1:** Missing core workflows, unreachable required commands, reopened functional deferrals (Arithmetic Labels, Nozzle Assemblies, Driplines/Tapes).
- **P2:** Missing tests, secondary behavior, reports, edge cases, `MISSING_IN_SPEC` documentation omissions.
- **P3:** Cosmetic, dead code, or optional improvements.

---

## P0 — Critical Blockers (Fix Immediately in Stage B)

1. **`P0-DWG` — Real Binary DWG Import & Export (`REQ-PERS-006`)**
   - Install **`libredwg[tools]:x64-windows`** via `vcpkg` (evaluating LibreDWG 0.13.3 vs scratch parser; link `PRIVATE` to `irrigation_core`).
   - Implement real binary DWG read & write in `src/core/cad_import_export.cpp` for all required geometric & irrigation entities (`POINT`, `LINE`, `LWPOLYLINE`, `POLYLINE`/`VERTEX`, `CIRCLE`, `ARC`, `TEXT`/`MTEXT`, `INSERT`, layers, colors, elevations, units, contours, pipes, point hydraulics).
   - Report unsupported entity types **individually** as `Warning` diagnostics (never silently drop, never reject whole file without details, never merely recommend DXF).
   - Add real binary `.dwg` fixtures in `testdata/` (including tool-generated `AC1015`/R2000 binary DWG files) and full semantic round-trip tests (`AC-M10-DWG`).

2. **`P0-REF04` — Fix Appendix C Smooth-Pipe Hazen-Williams `C` Table (`REF-VER-04`, `DEC-06`)**
   - Replace the incorrect 13-row table in `src/core/hydraulics_models.cpp` (off by up to `-2.2`) with the exact verbatim 15-row `FQHelp` Appendix C §6.4 table (`13→137.2, 16→137.8, 19→138.8, 25→140.0, 32→141.2, 40→143.0, 50→144.4, 65→146.0, 80→147.2, 100→148.0, 125→148.6, 155→149.0, 190→149.3, 225→149.5, 300→150.0`).
   - Update `SPEC.md`, `test_hydraulics_models.cpp`, and `REF_VER_WORKSHEET.md`.

3. **`P0-REF05` — Fix Factory Design Parameters Defaults (`REF-VER-05`, `DEC-07`)**
   - Align `DesignParameters` defaults in `include/irrigation/contracts/project.hpp` (and `DesignParametersDialog::Restore Defaults`) with `FQHelp` Fig 5-117 / Fig 5-119: `maxZonePipeVelocityMs = 2.0`, `maxMainlinePipeVelocityMs = 1.5`, `maxVelocityIterations = 1000`, `mainlineAnalysisFactor = 0.001`.
   - Document any impact on existing tests explicitly (do not weaken acceptance requirements).

4. **`P0-REFVER` — Build `REF-VER-01`–`REF-VER-06` Verification Suite & Worksheets**
   - Create `testdata/ref_ver/ref_ver_cases.json`, `tests/acceptance/test_ref_ver_verification.cpp`, and `docs/audit/REF_VER_WORKSHEET.md`.
   - Cover minimal, representative, boundary, and mixed-input cases with analytical derivations, tolerances, and tolerance rationale.
   - Keep items lacking original reference software outputs strictly **`NOT_VERIFIED`** with manual worksheets (never fabricate reference outputs!).
   - Document the `Outlet Variation (%)` `(Max−Min)/Max` vs `(Max−Min)/Nominal` discrepancy explicitly in `REF_VER_WORKSHEET.md` and `DECISIONS.md` for product-owner sign-off (or align to documented screenshots!).

---

## P1 — Missing Core Workflows & Reopened Deferrals

5. **`P1-M11` — Arithmetic Label Expressions (Reopened `DEC-13` -> Milestone 11)**
   - Implement `#KEYWORD+[number]#` and `#KEYWORD-[number]#` (plus optional `;step` rounding) in `src/core/labeling.cpp` with unit awareness, missing-keyword handling, and deterministic formatting.
   - Add unit & acceptance tests (`AC-M11-ARITH`).

6. **`P1-M12` — Nozzle Assemblies (Reopened `DEC-13` -> Milestone 12)**
   - Remove the MVP prohibition in `src/core/validator.cpp` and `src/core/catalog_manager.cpp`.
   - Support stable catalog IDs, recursive cycle prevention, BOM (`Y`/`A`/`X`), pricing, hydraulic nozzle resolution, `.irrproj`/`.irrcat` round-trip, and labels.
   - Add unit & acceptance tests (`AC-M12-NZASM`).

7. **`P1-M13` — Integral-Emitter Landscape Driplines / Tapes (Reopened `DEC-01` -> Milestone 13)**
   - Extract real behavioral requirements and reference examples from `C:\IrriCad_RE\extracted\FQHelp\full_text.md` into `docs/SPEC.md` and `docs/ROADMAP.md` (status remains `MISSING_CODE` until M13 implementation is executed; never fake parity with discrete emitters).

8. **`P1-CATSYNC` — Wire Catalog Auto-Sync & Project Catalog Apply (`REQ-PERS-002`)**
   - Wire `ICatalogManager::syncEmbeddedCatalog()` on project open/design in `src/core/project_service.cpp` (or `main_window.cpp`).
   - Add **Apply Catalog to Active Project** and **Seed / Load Catalog into Project** actions in `CatalogEditorWindow` / `MainWindow`.

9. **`P1-MIF` — Implement MIF/MID Export (or Remove Broken Filter)**
   - Implement real ASCII `.mif`/`.mid` export in `src/core/cad_import_export.cpp` (currently returns `NotImplemented` while advertised in `MainWindow`).

10. **`P1-UNITS` — Fix Hardcoded Unit/Cost Strings in UI & Plotting**
    - Replace hardcoded `"Radius (m):"` in `src/ui/main_window.cpp` with active distance unit label.
    - Wire real `BomWithCosts` totals into `PlotContext` when placing plot layouts.

---

## P2 — Secondary Workflows, UI Wiring & Test Coverage Gaps

11. **`P2-CADUI` — Wire Missing `IGeometryEditor` Actions, Running Snaps & Context Menu**
    - Wire `Move`, `Copy`, `Rotate`, `Explode`, `Break`, `Trim`, `Extend`, `Change Type`, `Delete Type`, `Lasso`/`Last`/`Adjoining`/`Screen` selection, running-snap toggles, and right-click canvas context menu in `PlanViewportWidget` / `MainWindow`.
12. **`P2-TESTS` — Strengthen Weak/Circular Tests & Interactive UI Tests**
    - Replace circular self-referential assertions in `test_hydraulic_reports.cpp`, `test_reports_m7_acceptance.cpp`, `test_hydraulics_models.cpp`, `test_fittings_bom_m8_acceptance.cpp`, and `test_labeling_plot_m9_acceptance.cpp` with independently computed expected values.
    - Add real iterative non-convergence test (`maxVelocityIterations = 1` on oscillating/looped network), AT-01 split-vs-presplit equivalence, AT-02b `L→Z` re-run, out-of-TIN `runDesign()`, and SQLite migration tests.
    - Expand `test_ui_shell.cpp` to exercise dialog inputs/OK/Cancel and mouse/key events where offscreen Qt allows.
13. **`P2-SPEC` — Reconcile `MISSING_IN_SPEC` Items from [`SPEC_COVERAGE.md`](SPEC_COVERAGE.md)**
    - Document Appendix C full 15-row `C` table, `REQ-VAL-011`/`012` numbering, `Zone/Mainline Design` reports, `Cut Pipe` tolerances, and field-length discrepancies (`Warehouse Code`, `Label`, `Symbol Size`).
14. **`P2-PDF` — PDF Security/Compression & Raster Plugin Coverage**
    - Add PDF metadata/compression options where Qt supports them; document/align `isSupportedRasterExtension` vs bundled Qt image plugins (`qtiff`, etc.).

---

## P3 — Cleanup & Optional Improvements

15. Remove dead `src/ui/canvas_placeholder_widget.{hpp,cpp}` or archive cleanly.
16. Remove leftover trivial stub test in `tests/core/test_core_main.cpp`.
17. Clean up silent `NotImplemented` suppression in `OutletDialog`.
18. Document `User Tools`, Light/Dark theme, and `Seed Reference Catalog` as intentional product enhancements in `SPEC.md`.
19. Mark OLE embedding, WinTab digitizers, and serial pen plotters permanently as **`WONT_FIX_LEGACY`** (`DEC-14`, non-blocking).
