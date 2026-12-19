# Final Review Findings & Round-2 Fix Plan — 2026-12-19

> **Status (2026-12-19): DONE.** R1–R7 and the R2b follow-up (all remaining elevation consumers use the shared resolver) are merged into `main` (`b759ba1`); Release and Debug build with zero warnings, 545/545 tests pass. Residual items and deviations are listed in `docs/PROGRESS.md` §22 "Known Limitations / Follow-ups".

Source: read-only review of `git diff 5932658 main` (Phase 1 fixes + Phase 3 system decimal separator).
"probe" = executed against the built core; "read" = traced in code. Line numbers are approximate (main @ review time).
The global rules of `CODE_REVIEW_2026-12-19.md` still apply (own only your files, test-first with independent expected values,
preserve line endings — never `sed -i` CRLF files in Git Bash, use binary-safe edits — zero warnings, full ctest green).

## Product-owner decisions (2026-12-19) — implement exactly
- **D-R2-1 Junction elevation:** add a "user-set elevation" flag on junction-type nodes. Hand-entered elevations (Entity Properties, explicit API) set the flag and are always respected. Without the flag, elevation is a cache: terrain runs re-sample it from the TIN, flat runs (no terrain / interpolation off) reset it to 0. Every module (hydraulic engine, BOM, reports, fitting selection, labeling) uses ONE shared resolver. Persist the flag (default false; legacy files: false).
- **D-R2-2 BOM rolls (Zone/Mainline and normal):** rolls = ceil(length incl. allowance / roll length) with a tolerant ceil (100.4 m → 2 rolls on 100 m rolls; 0.4 m → 1 roll). The displayed rounded length may stay rounded.
- **D-R2-3 Per-roll pipe without roll length:** cost as 1 roll per pipe item, mark the BOM row visibly ("roll length missing") and add a warning.
- **D-R2-4 PC dripper flat fallback:** choose n = 0 (constant flow) only when the coefficient of variation of the flows is ≤ 5 %; otherwise power fit (with the existing low-R² warning when poor).
- **Label templates are project data:** operands, `;step` and numeric USER/DEPTH tag values must parse identically on every machine: accept both '.' and ',' as decimal separator regardless of the display locale (no ambiguity: ';' separates the step, ',' is not used elsewhere in the grammar). Only label *output* is localized.

---

## R1 — Network topology & CAD editing (Opus)
**Owns:** `src/core/network_layout.cpp` (CRLF), `src/core/cad_editing.cpp`, `src/core/fitting_selection.cpp` (only items below + lines needed for the shared helper), `src/core/project.cpp`, `include/irrigation/contracts/{network_layout,cad_editing,project}.hpp`; may add `src/core/node_topology.{hpp,cpp}` and add it to `src/core/CMakeLists.txt`; tests `test_network_layout.cpp`, `test_cad_editing.cpp`, `test_fitting_selection.cpp`, `test_units_and_model.cpp`, `test_network_m4_acceptance.cpp`, `test_cad_m3_acceptance.cpp`.
1. **[High, regression, probe] Sprayline self-loop:** `network_layout.cpp:1516-1535` — leading/trailing piece shorter than snap tolerance snaps onto the adjacent outlet → "Self-loop pipe is not allowed." (start (0,0) end (9.2,0) spacing 3; or offset 0.2). Skip pieces shorter than the snap tolerance, or place with explicit end junction and no snapping. Test residuals below tolerance.
2. **[High, probe/read] Tape feed junctions erased by layout paths:** placing a point item on a junction (`:2267-2277`), Connect Outlets snap-merge into a pipe-end junction (`:1907-1921`), deleting a point item (`:984-996`), deleting a pipe erases a non-permanent end junction that feeds a tape (`:1027-1029`). Create ONE shared helper "replace node A by node B" that remaps pipes, tapes (`startNodeId`), wires and label `TARGET=`; never auto-erase a junction referenced by a tape. Use it in all four paths (and, if straightforward, in fitting_selection's strip and project_maintenance's merge — project_maintenance.cpp may be edited only to call the helper).
3. **[Med, probe] Rotate / Move Vertex detach tapes:** `cad_editing.cpp:1305-1332` (rotate) vs move at `1041-1100`; `moveVertex` `:1181`. Rotating a feed junction leaves the tape's first vertex; rotating a tape leaves its node; moving tape vertex 0 detaches the inlet. Mirror the Move handling.
4. **[Low] fitting_selection:** strip leaves `AUTO_LABEL;TARGET=` dangling (`:1024-1025`) — use the helper; `Solution::truncate` (`:340`) doesn't update `assemblyCount`.
5. **[Low] Phase 3 leftovers in network_layout:** hardcoded `", "` between two localized numbers (`:596, 609-610, 1703`) → `displayNumberFormat().listSeparator` + space; two raw 0xA7 bytes in comments (~1517, ~1751) → replace with "Section".

## R2 — Junction elevation resolver + no-candidate pipes (Opus)
**Owns:** `src/core/hydraulic_engine.cpp`, `include/irrigation/contracts/{entities,hydraulic_engine}.hpp`, `src/core/entities.cpp`, `src/core/persistence.cpp` (flag only), `src/ui/cad_dialogs.cpp` (elevation field only), and *minimal call-site edits only* in `src/core/bom_costing.cpp:~246`, `src/core/hydraulic_reports.cpp:~273` (CRLF), `src/core/fitting_selection.cpp:~163`, `src/core/labeling.cpp:~725` (CRLF) to use the shared resolver; may add `src/core/elevation_resolver.{hpp,cpp}` (+ CMakeLists); tests `test_hydraulic_engine.cpp`, `test_persistence.cpp`, `test_tapes_m13.cpp`, `test_hydraulics_m6_acceptance.cpp`, plus new test file `tests/core/test_elevation_resolver.cpp`.
1. **[High] Implement D-R2-1** (flag, resolver, engine + all consumers, persistence round trip, Entity Properties sets the flag when the user edits elevation; clearing to "auto" if the dialog has/gets such an option). Audit scenario test: design on terrain (junction 50 m), delete contours, re-run → engine, BOM 3D length, reports and fitting selection all agree (10 m lateral stays 10 m); user-set junction elevation survives both run types.
2. **[Med] cad_dialogs.cpp:175-176** (Go to Coordinates) rewrites typed text via `numberLocale().toString` — on sv/fi locales it emits U+2212 which then fails to parse; use the core display formatter (`formatDisplayFixed` / `formatDisplayPair` once R3 adds it — if not present in your tree, use `irrigation::ui::formatNumber`).
3. **[Med] No-candidate pipe still frictionless and run ok:** `hydraulic_engine.cpp:1938-1948, 2158-2167` — make it a hard error (run fails or zone invalid with Error severity); update the test that asserts `res.ok()`.

## R3 — Labels, BOM, curve fit, reports, number format (Sonnet)
**Owns:** `src/core/labeling.cpp` (CRLF; except the one resolver call R2 changes ~725), `src/core/bom_costing.cpp` (except R2's ~246 call), `src/core/curve_fitting.cpp`, `src/core/hydraulic_reports.cpp` (CRLF; except R2's ~273 call), `src/core/number_format.cpp`, `include/irrigation/contracts/{number_format,labeling,bom_costing,curve_fitting,hydraulic_reports}.hpp`, `src/core/geometry_cad.cpp` (error texts only); tests `test_labeling.cpp`, `test_bom_costing.cpp`, `test_curve_fitting.cpp`, `test_hydraulic_reports.cpp`, `test_number_format.cpp`, `test_plotting.cpp`, `test_labeling_plot_m9_acceptance.cpp`, `test_reports_m7_acceptance.cpp`, `test_fittings_bom_m8_acceptance.cpp`.
1. **[High] Portable label templates** (decision above): `labeling.cpp:117-119` `parseTemplateNumber` and uses at 143-144, 525 (`DEPTH=0,75` → 0), 1019, 1087-1108, 1193, 1203. Accept '.' and ',' always. Fix the test that blesses locale-dependent parsing; add a test authoring under ',' and evaluating under '.' and vice versa.
2. **[Med] `roundToStep` epsilon** `labeling.cpp:1994-2003`: `eps = 1e-9·|q|` reaches 0.5 at q=5e8 → cap, e.g. `min(1e-9·max(1,|q|), 1e-6)`; test `#ELEV;0.000001#` with 1234.5678 → 1234.567800 and a large-quotient .4 case.
3. **[Low] `#USERA-B#`** with tags `A` and `A-B` now treated as arithmetic (`:1158-1165`) — exact tag name match must win.
4. **[Med] D-R2-2 and D-R2-3** in `bom_costing.cpp:66-83, 814-817`; update `zoneWholeRolls == 1` test to the decision; visible row marker for missing roll length.
5. **[Low] `bom_costing.cpp:911`** hardcoded `", "` between localized numbers → list separator.
6. **[Med] D-R2-4** in `curve_fitting.cpp:258-279` (CV ≤ 5 %); probe case flows 1.0,1.5,1.2,1.9 @ 10–25 m must NOT be constant; `curve_fitting.cpp:194` low-R² warning text localized.
7. **[Med] XML export heuristic:** `hydraulic_reports.cpp:97-123` rewrites any `digit,digit` ("Zone 1,5", "LPE 1,5 bar", "3,4") and doesn't cover `<diagnostic message=…>` (`:779`). Replace the heuristic: generate the XML from machine-formatted values (e.g. build the report under a temporary '.' format, or carry raw numeric values per cell). Free text must be preserved verbatim.
8. **[Med] number_format:** `parseDisplayNumber` should map U+2212 (UTF-8 E2 88 92) to '-'; `formatDisplayFixed` returns "-" above ~1e124 (`to_chars` buffer) — use a larger buffer / fall back to scientific; add a `formatDisplaySignificant(double, int digits)` (to_chars general + localizeDecimalPoint) and `formatDisplayPair(x, y, decimals)` (uses list separator) for reuse.
9. **[Low] geometry_cad.cpp:742-797** error texts say "expected X,Y" — use the current list separator.

## R4 — CAD I/O, persistence, backup (Sonnet)
**Owns:** `src/core/cad_import_export.cpp`, `src/core/persistence.cpp` (except R2's flag), `src/core/auto_backup.cpp`, `src/core/project_service.cpp`, contracts `cad_import_export.hpp`, `persistence.hpp`; tests `test_cad_import_export.cpp`, `test_persistence.cpp` (coordinate: R2 adds flag tests — keep your tests in separate TEST_CASEs), `test_import_repair_m10_acceptance.cpp`, `test_persistence_acceptance.cpp`.
1. **[Med] DWG `path::string()`:** `cad_import_export.cpp:3059, 3723` — non-ANSI DWG path throws; export throw skips libredwg cleanup. Use an ASCII temp path (copy in/out) or `GetShortPathNameW` on Windows; RAII cleanup.
2. **[Med] Extrusion partial:** `:823-846, 3240, 3266` — DXF TEXT/INSERT and DWG POLYLINE_2D/TEXT/INSERT not mirrored for negative Z extrusion; tilted normals treated as pure mirrors (use the arbitrary-axis algorithm or reject/flag tilted normals with a diagnostic).
3. **[Low] CSV import:** TAB-delimited file with decimal commas fails with a message advising ';' (`:1537-1560`) — accept comma decimals for TAB too.
4. **[Low] Convert-lines-to-pipes:** keeps source and the partial pipes (`:4262-4279`) → roll back per source line (all-or-nothing per line) so re-running doesn't duplicate.
5. **[Low] `dxfName`** can merge layers "A/B" and "A_B" (`:1347-1380`) — make sanitized names unique.
6. **[Low] Backup purge stem is case-sensitive** (`auto_backup.cpp:78-88`) — case-insensitive on Windows/macOS.
7. **[Low] Non-finite double blocks every Save** (`persistence.cpp:2769-2773`) — error must name the entity uid/field; auto-backup must not fail forever (write a sanitized copy or skip with a diagnostic).
8. **[Low] Denormal values (1e-320)** still accepted for range-checked settings (WP3.7) — reject subnormals where a positive physical quantity is expected.

## R5 — Main window, viewport, drawing/plot dialogs, layer manager (Opus)
**Owns:** `src/ui/main_window.cpp` (mixed CRLF/LF — preserve), `main_window.hpp`, `src/ui/plan_viewport_widget.cpp/.hpp`, `src/ui/drawing_dialogs.*`, `src/ui/plot_dialogs.*`, `src/ui/layer_manager_dialog.*`; tests `tests/ui/test_ui_shell.cpp`, `test_ui_interactive.cpp`, `test_ui_new_gui.cpp`.
1. **[Med, regression] Save As to another folder hides rasters:** `plan_viewport_widget.cpp:557-577, 522`; `main_window.cpp:3669-3672` — approve every currently trusted raster before switching the project path; re-run the trust check after the switch and when `showImage` changes; a raster hidden at open time must be approvable later in the session (`:579-594`).
2. **[Med] Dimension / Leader settings:** `main_window.cpp:7974-8017` — seed dialogs from the current style (add setters in the dialog files you own), consume ALL fields (~17 Dimension, 7 Leader), test a reopen-and-OK round trip.
3. **[Med] Layer Manager "Save Current View":** `layer_manager_dialog.cpp:2605-2607, 2659`; `main_window.cpp:7252-7263` — bounds captured at construction; fix (pass a provider callback or update before save).
4. **[Low] Layer rename swap:** `main_window.cpp:174-208` — rename onto a name freed by a delete in the same OK, and A↔B swaps, are refused; delete first, rename via temporary names.
5. **[Low] Phase 3 leftovers:** hardcoded `", "` between localized numbers in `plan_viewport_widget.cpp:2631-2634, 3572-3574, 4274` (stored dimension text) and `layer_manager_dialog.cpp:2318-2323`; Move Vertex prompt still says "(m)" but parses project units (`main_window.cpp:2233-2240`); fallback dimension label raw metres without unit (`plan_viewport_widget.cpp:4822-4824`).
6. **[Low] `validateCurrentProject()`** swallows exceptions and returns an empty report (`main_window.cpp:331-337`) — surface an error.
7. **[Low] Test:** `hungarianLocaleMoveCopyPromptsAndStatusText` asserts `contains(',')` which is always true due to the "x,y =" prefix — assert on the number text itself.

## R6 — Catalog editor & other dialogs, UI number helper (Sonnet)
**Owns:** `src/ui/catalog_editor_window.*`, `src/ui/hydraulic_dialogs.*`, `src/ui/curve_fit_dialog.*`, `src/ui/curve_fit_panel.*`, `src/ui/settings_sheet_dialog.*`, `src/ui/object_info_dialog.*`, `src/ui/design_dialogs.*`, `src/ui/import_repair_dialogs.*`, `src/ui/number_locale.hpp`; test `tests/ui/test_ui_catalog.cpp`.
1. **[High] Units dialog cm:** `hydraulic_dialogs.cpp:2450-2462, 2555, 2583` — `UnitSettingsDialog::makeLengthCombo` lacks Centimeter → OK resets imported-CAD base cm → m (100× import scale error). Add cm and never overwrite a stored value the combo can't represent.
2. **[Med] Catalog query CSV:** `catalog_editor_window.cpp:946, 1912-1919, 6515, 6548-6570` — delimiter must be `listSeparator()`; SQL `LIKE`/string predicates on numeric columns must compare against classic ('.') text, not localized text.
3. **[Med] Unapplied-inspector prompt:** `catalog_editor_window.cpp:4020-4031, 5387, 5441` — every `refreshInspector()` clears the dirty flag: edits silently dropped on filter hiding the item, Add, Paste, Undo/Redo, bulk price, unit preset switch, applying a fit, Save-then-close. Prompt (or auto-apply consistently) on all of these; `outletLinkNozzleCombo_` must not mark dirty.
4. **[Med] Round-trip number text on unusual locales:** `number_locale.hpp:33-37` and every `numberLocale().toString(...)` read back (sv/nb/fi/sl/lt use U+2212 minus and `×10^` exponents; ar/fa native digits). Use the core display formatters (`formatDisplayFixed`, and a local to_chars-general + `localizeDecimalPoint` for significant digits) for any text that can be re-parsed: `cad_dialogs.cpp:175-176` is R2's file — list it as a request; yours: `curve_fit_panel.cpp:798-799`, `curve_fit_dialog.cpp:421-422`, `catalog_editor_window.cpp:3947, 7011`. In `applyNumberLocale`: if the system decimal separator is neither '.' nor ',', set the default QLocale to one whose separator matches the core format (e.g. C) so spin boxes and core agree.
5. **[Low] Legacy `CurveFitDialog` still fits pumps in m³/h** (`curve_fit_dialog.cpp:281-283, 468-469`) — use L/s like the panel.
6. **[Low] Settings-sheet label-rule height** rounds 0.125 → 0.13 on any OK (`settings_sheet_dialog.cpp:1794, 1911`) — keep exact unless edited.
7. **[Low] Hardcoded `", "` between localized numbers:** `object_info_dialog.cpp:54-56`, `design_dialogs.cpp:704-707`, `import_repair_dialogs.cpp:972-975` → list separator.

## R7 — Terrain (Opus)
**Owns:** `src/core/terrain_areas.cpp`, `include/irrigation/contracts/terrain_areas.hpp`; tests `test_terrain_and_areas.cpp`, `test_terrain_areas_m5_acceptance.cpp`.
1. **[Med, probe] Constraint recovery flips out an earlier constraint** in a sub-centimetre window (`terrain_areas.cpp:1607-1631`) — protect recovered constraint edges from flips.
2. **[Med, probe] 1000 m breakline with a collinear point within 10 µm of an endpoint reported as not recovered** (`:2012`) — split constraints at collinear vertices (exact predicates) before recovery.
3. **[Low] TIN diagnostics surface on only one path** (`:2606`) — every public path that builds the TIN must return them.
4. **[Low, plausible] Fixed heads rotated for a catalog arc leave `arcDeg`/`includedAngleDeg` as-is** (`:3193-3210`) — keep entity arc consistent with the catalog arc used.
5. **Test gap:** the fallback insertion path (`:1359-1487`) is never exercised — add a test that forces it (e.g. via a test hook) or document why unreachable.

## Not addressed this round (documented)
- WP6.12 nested excluded assembly / uncacheable re-expansion; WP3.10 unknown enums abort the load; WP2.4 Matched 90° snapping and "no matching arc" log (not in spec); negative ids in label-target and zone lists still wrap (small; R3 may take the label-target part); runtime under real non-English OS locales and Linux/macOS builds (manual gates FH-P1-20 / FH-P2-10).
