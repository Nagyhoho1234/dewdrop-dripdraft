# Code Review Findings & Fix Plan — 2026-12-19

> **Status (2026-12-19): DONE.** WP1–WP9 and Phase 3 (system decimal separator) are merged; the follow-up review and its fixes are in `FINAL_REVIEW_2026-12-19.md`. Summary, verification and remaining items: `docs/PROGRESS.md` §22.

Source: four read-only reviews (core priority areas; remaining core files; TIN/catalog/persistence parsers; Qt UI).
"Confirmed" = traced through code with a concrete input (and hand/Python numerics for math); not executed in C++.
Line numbers are from the baseline commit and may drift. † = from a sub-reviewer, not re-traced.

## Global rules for every work package (WP)

1. **Own only your files.** Edit only the source files listed for your WP, plus *their* tests (the `tests/core/test_<module>.cpp` file(s) named for your WP, and the matching `tests/acceptance/*_acceptance.cpp` for your module). Do not edit `CMakeLists.txt`, other modules, or `include/irrigation/contracts/*` headers that belong to another WP. If you need a contract change in another WP's header, or a fix in another WP's file, **don't make it** — list it under "Cross-WP requests" in your report.
2. **Test first.** For each bug, add a test that fails on the baseline, then fix. Tests must check independent truth (hand-computed values), not re-run the production formula.
3. **Don't change intentional behaviour:** DEC-02 Hazen-Williams exponent 4.8704; FH-P3-04 multiplier pricing; anything marked **DECISION** below — report it, don't change it. Existing tests that encode a finding marked as a bug may be updated; say so explicitly in your report.
4. **Unicode:** never use `path::string()`, `generic_string()`, `filename().string()` for text in core. Use `src/core/utf8_text.hpp` (`irrigation::core::utf8::pathToUtf8`, `pathFromUtf8`, `sanitizeUtf8`, `truncateUtf8`, `isValidUtf8`). In UI use `irrigation::ui::toFileSystemPath` / `fromFileSystemPath` (`src/ui/path_utils.hpp`) and `QString::fromUtf8` for UTF-8 std::strings from core.
5. **Decimal separator / locale is OUT OF SCOPE for Phase 1** (separate Phase 3: system decimal separator on Win/Linux/macOS). Don't convert `toDouble`/`QString::number` calls now unless the finding is about something else. Core number *parsing* you touch should use `std::from_chars` (locale-independent).
6. Build & test in your own build dir (see the agent brief). Keep `/W4 /permissive-` at zero warnings. All existing tests must still pass (baseline: 363 = core 196, acceptance 112, ui 14+20+9+12).
7. Some files use CRLF line endings (`labeling.cpp`, `main_window.cpp`, `fittings_bom_dialogs.cpp`) — preserve them.

---

## WP1 — Hydraulics (Opus)
**Owns:** `src/core/hydraulic_engine.cpp`, `src/core/hydraulics_models.cpp`, `src/core/fitting_selection.cpp`, `include/irrigation/contracts/{hydraulic_engine,hydraulics_models,fitting_selection}.hpp`; tests `test_hydraulic_engine.cpp`, `test_hydraulics_models.cpp`, `test_tapes_m13.cpp`, `test_fitting_selection.cpp`, `test_hydraulics_m6_acceptance.cpp`, `test_tapes_m13_acceptance.cpp`, `test_fittings_bom_m8_acceptance.cpp`.

1. **[High, confirmed] Tape flow vanishes:** `hydraulic_engine.cpp:457-541` `stripCollinearJunctions` strips a non-permanent junction with two collinear pipes even when a tape starts there (tapes aren't edges); solver reads demand only for surviving nodes (637-645). Tape counted in zone total but not pipe flows; tape later solved at valve pressure. The existing tape test layout (`jUnreg` at (6,0) between (5,0),(7,0)) hits it — `test_hydraulic_engine.cpp:1020` only asserts `>= 20`. Fix: never strip tape start nodes or nodes with non-zero demand; tighten the test.
2. **[High, confirmed] Fitting selection deletes tape feed junction:** `fitting_selection.cpp:841-972` same strip logic, defaults `stripNonPermanentCollinearJunctions=true` and `applyResultsToProject=true` → mutates project; tape `startNodeId` dangles. UI attaches tapes to non-permanent junctions (`plan_viewport_widget.cpp:2491-2498`). Fix: skip junctions referenced by any tape or non-pipe entity.
3. **[High, confirmed] Regulated tape sizing vs check mismatch:** Step 1 (`hydraulic_engine.cpp:1839-1843, 2016`) uses `submainMinPressureM + drop`; Step 3 (`2543`) uses `targetInletP + submainMinPressureM` matching `entities.hpp:350` ("min differential above inlet"). Inlet 10 m, submainMin 3 → required valve ≈3 m (≈10 m low). Also `2546`: regulated tape solved at full submain pressure even above its regulator setting. Fix: Step 1 `targetInletP + max(0, submainMin)`; solve regulated tapes at `min(submainP, targetInletP)`.
4. **[High, confirmed] Stale junction elevations:** `hydraulic_engine.cpp:1162-1167, 1614` — after design on terrain writes ~50 m to junctions, deleting contours leaves junctions at 50 while outlets/valves are 0 → spurious negative pressure/cavitation, wrong tape 3D length. Fix: consistent elevation source per run (all from terrain or all 0 / stored, never mixed).
5. **[Med, confirmed] Empty pipe candidate list:** `1867-1879, 1932` — no catalog pipe with needed usage → diameter 0, frictionless, no diagnostic; stale `catalogPipeId` written back. Fix: error diagnostic, abort sizing for that pipe.
6. **[Med, confirmed] 40-candidate cap uses wrong order:** `250-262` sorts by `sortOrder` (default 10000) then id instead of §4.1 Order / Pipe Type / Nominal Diameter / Allowable Pressure / Description; invalid items consume slots; largest diameters can be cut → false max-velocity warnings. Fix: filter invalid first, sort per §4.1.
7. **[Med, plausible] Zero-flow pipes keep old size:** `2646-2648`; 1 mm sentinel unused.
8. **[Med, plausible] Mainline pressure checks only use peak-flow zone:** `2359-2367`.
9. **[Med, plausible] PC nozzle with no limits:** `hydraulics_models.cpp:222-229` — `flowIndex==0` with min/max 0 → window [0,0] valid → every outlet flagged. Treat 0/0 as unspecified like the `n>0` branch.
10. **[Low] Minor:** cavitation warning on any pipe < −6 m, spec says pump suction lines (§3.4) — **DECISION** (report, don't change); unconnected-outlet count project-wide copied into every zone; tape directly on valve logs Error but run succeeds; tape rising above inlet → `pressureVariationPct` > 100%.
11. **[Low, confirmed] Fitting cost vs truncated list:** `fitting_selection.cpp:1976-1988` — >40 fittings truncated but `totalUnitCost` keeps full cost.
- **DECISION (don't change):** under-pressurized PRV (`2374-2382`, `hydraulics_models.cpp:171-181`) vs §4.4 "leave zone unadjusted" — tests `test_hydraulic_engine.cpp:632, :710` encode current behaviour. Required valve pressure ignoring PRV setpoint floor (`1979, 2225`) — same decision group.
- Test gaps to add: cavitation at exactly −6 m; hand-computed Darcy-Weisbach friction loss for a tape (`test_tapes_m13.cpp:262` only checks qualitative behaviour).

## WP2 — Terrain / TIN (Opus)
**Owns:** `src/core/terrain_areas.cpp`, `include/irrigation/contracts/terrain_areas.hpp`; tests `test_terrain_and_areas.cpp`, `test_terrain_areas_m5_acceptance.cpp`.

1. **[High, confirmed in Python port] TIN silently drops points:** `terrain_areas.cpp:577-597` `inCircleCCW` threshold `det > 1e-12*max(a2²,b2²,c2²,1)` scales with 4th power of the farthest vertex; super-triangle vertices (~20·dMax) and near-cocircular points cause false rejections → cavity misses a triangle → star-shape check fails → `continue` at `1288-1297` drops the vertex silently. 1000 m square + spot heights every 2 m along y=0: 163/499 dropped; circle contour r=50 m, 720 verts on 3000 m site: 52 dropped. 1 cm from a dropped vertex sampling is off by up to 1 m; constraints through dropped vertices not recovered; O(n) `findAliveTriForVertex`. Fix: robust predicates (Shewchuk adaptive `orient2d`/`incircle`, or exact fallback with error bound), symbolic/ghost super-triangle handling, fallback insertion (split triangle/edge + Lawson flips) instead of skipping, diagnostic for any vertex still not inserted. Tests: ≥1 km sites, georeferenced coords (~650000, 5250000), collinear hull rows, cocircular arcs, near-duplicates, assert every input vertex is in the triangulation, Delaunay property check.
2. **[High, confirmed] Fixed part-circle heads inside an area face west:** `2495-2500` + `2617-2632` — "no boundary intersection" returned as arc (0°, 360°), Fixed branch centres on 180°: 90° head facing 45° gets start 135°. §8.3: head stays unchanged.
3. **[Med, confirmed] Show Flow tape crossing count wrong both ways:** `3123, 3135` — crossings at tape vertices not counted (zig-zag crossing 3× at vertices → 0, adds ~6.71 m); touching a lasso corner counts as crossing. Fix: count real inside/outside transitions.
4. **[Plausible] Fixed arc from entity default 360 instead of catalog arc (`2621`); Matched heads snap to 90° steps; Fixed heads never log "no matching arc"; run time > 23 h written uncapped.**
5. **[Low] Constraint-intersection merge:** `addOrMergeVertex` updates `rawVertices` z after `worldVertices_` copied → z contribution ignored. Theoretical sub-cm crossing window (eps mismatch 1e-8/1e-6/1e-10) — optional.
- Tests relying on default 360° `arcDeg` (`test_terrain_and_areas.cpp:373/401`) — fix them to use explicit arcs.

## WP3 — Persistence & project maintenance (Sonnet)
**Owns:** `src/core/persistence.cpp`, `project.cpp`, `project_service.cpp`, `project_maintenance.cpp`, `auto_backup.cpp`, contracts `persistence.hpp`, `project.hpp`, `project_service.hpp`, `project_maintenance.hpp`; tests `test_persistence.cpp`, `test_project_maintenance.cpp`, `test_units_and_model.cpp`, `test_persistence_acceptance.cpp`, `test_m11_m12_acceptance.cpp` (maintenance parts only).

1. **[Critical, confirmed] uid wraparound overwrites entities:** `persistence.cpp:1981, 2712, 2724-2725`, `project.cpp:22-30` — `"next_entity_uid": -1` or `"uid": -1` → UINT64_MAX → 0 → 1… `addEntity` silently replaces. Duplicate uid silently drops earlier entity. Fix: reject uid 0, duplicates, ≥ 2^53; nextUid ≥ max(uid)+1; fail on overflow.
2. **[Critical, confirmed] Tape fittings lost on load:** `persistence.cpp:2207-2208` passes the array to `parseSelectedFittings` which looks up `"selected_fittings"` inside it. Fix: `parseSelectedFittings(j)` as at 2254-2338. Add round-trip test.
3. **[High, confirmed] Unicode path crash:** `persistence.cpp:2519`, `auto_backup.cpp:36, 202, 203, 260, 279` — `filename().string()` throws on MSVC for chars outside the ANSI code page. `project_service.cpp:230` `displayName` via `filename().string()` → garbled/throw in UI on every refresh. Use utf8 helpers. Test with `L"öntözés_ű灌溉.irr"` paths.
4. **[High, confirmed] Compress leaves stale IDs:** `project_maintenance.cpp:659-679, 694-697` — unmapped IDs kept → may alias a different entity after compaction (label `TARGET=3` for deleted pipe). Repair lacks §14.1 step 8 (entity↔label links). Fix: drop unmapped targets, delete/flag orphan labels, clear diagnostics IDs of deleted entities.
5. **[High, confirmed] Repair endpoint-drift merge doesn't remap tapes/labels:** `project_maintenance.cpp:433-440` — tape `startNodeId` and label `TARGET=` still point at erased node.
6. **[High, confirmed] Saved project may not reopen:** `persistence.cpp:105-121` and `1877-1888` check unknown-fragment depth (≤64) in isolation, then insert at depth ~6 → file ~67 levels → reload fails. Fix: account for insertion depth, or validate final serialized depth before writing (fail save with clear error).
7. **[Med, plausible] Non-finite / out-of-range values accepted:** settings parsers (~876-1012, 559) accept `1e999` (inf), `1e-320`; NaN/inf serialize as `null` and reload as 0. `getOr<int>`/`getOr<uint8_t>` float→int UB, int wrap (colour 300 → 44). Entity geometry NaN/inf from JSON accepted (load) — reject non-finite on load with ParseError/diagnostic; never write non-finite.
8. **[Med] File safety:** whole file read before 64 MiB size check (`persistence.cpp:2833`) — check size first; no flush before atomic rename — flush/fsync; JSON depth cap is 64 (handoff says 3,000 — keep 64, it's the code truth; just note it).
9. **[High, confirmed] Backup cleanup deletes other projects' backups:** `auto_backup.cpp:248-272, 74` matches any `*.backup.*.irr`; `backup_directory: "."` accepted → cleanup in project folder. Fix: match only this project's stem; reject `.`/project dir as backup dir.
10. **[Low] Unknown enum values abort the whole load** while unknown keys are preserved — make unknown enums fall back + diagnostic if safe (report if not).
11. **[Low] `gender` default mismatch:** missing `gender` on fitting-match entry defaults `"male"` in persistence vs `"none"` in SQLite reader — align on `"none"` unless spec says otherwise (check docs; WP7 owns sqlite side — coordinate via report).
12. Span diagnostics ok. Test gaps: NaN/inf round trip, unknown-data depth after embedding, Unicode target path, tape fittings round trip.

## WP4 — CAD import/export (Sonnet)
**Owns:** `src/core/cad_import_export.cpp`, contract `cad_import_export.hpp`; tests `test_cad_import_export.cpp`, `test_import_repair_m10_acceptance.cpp`.

1. **[Critical, confirmed] Hostile `.dbf` → 6-10 GB allocation, `bad_alloc` crash:** `567-600` — zero-length fields accepted, field count not checked vs record size (105 KB file, 2046 zero-length fields, 40,000 records). Fix: require `1 + Σ fieldLen ≤ recordSize`, reject zero-length/duplicate fields, cap record count by file size, catch exceptions in `importVectorFile` and return a diagnostic.
2. **[High, confirmed] Raster path stored in ANSI:** `3660/3662` `generic_string()` → invalid UTF-8 in project → every Save fails ("Failed to serialize project"). Use `genericPathToUtf8`.
3. **[High, confirmed] SHP export drops all points if any line exists:** `1908`.
4. **[High, confirmed] Lon/lat import 10,000 km jump at equator:** `410-418` — zone fixed from first point but hemisphere per point; |lat| > 90 not rejected.
5. **[High, confirmed] MIF/MID attributes misaligned:** `Delimiter` clause ignored (`2063`), quotes not handled, record index not advanced for TEXT/ARC/etc. (`2208-2404`).
6. **[Med, confirmed] Exporters don't escape text:** DXF (`1194, 1279, 1281`), MIF (`3317`), CSV (`1561`) — newlines/delimiters corrupt output.
7. **[Med, plausible-high] DWG import:** `2751` tests bit 1 as closed (closed is 512; bit 1 = extrusion); extrusion (210) ignored → mirrored arcs at −X; DWG ARC/CIRCLE/ELLIPSE and DXF CIRCLE skip finiteness/radius checks (`2816-2862`, `790-799`) → NaN in project.
8. **[Med, confirmed] Default contour height unit conversion inconsistent:** SHP/MIF/DWG convert; DXF (`716`) and CSV (`1464`) don't.
9. **[Med, confirmed] Semicolon CSV with decimal comma → 0 rows + success:** `1328-1339`. Phase 1: at minimum report failure (0 rows imported = warning/error, not silent success). Full decimal-comma support is Phase 3 — but you may add delimiter auto-detection (`;` vs `,`) and comma-decimal parsing when delimiter is `;`, locale-independently.
10. **[Med, confirmed] Others:** LWPOLYLINE bulges ignored (chords); DXF POLYLINE without SEQEND leaks state into next entity; convert-lines-to-pipes deletes source line on partial success (`3543`); missing spec items: −10,000 no-elevation filter, 32,750-segment warning, Douglas-Peucker on Import Contours, SHP corrupt-file diagnostics; on non-Windows raster export deletes target before rename.

## WP5 — Network layout (Sonnet)
**Owns:** `src/core/network_layout.cpp`, contract `network_layout.hpp`; tests `test_network_layout.cpp`, `test_network_m4_acceptance.cpp`.

1. **[High, confirmed] Autohead places full-circle heads on the boundary:** `1694-1713` — interior grid starts at edges, accepts on-boundary points (12×12, R=3.5: head at (10.5,0) 1.5 m from corner head < 2.8 m min).
2. **[High, confirmed] Autohead short-edge warnings missing:** `1650, 1663` — `max(1, floor(L/Smin))` makes a 1 m edge "feasible"; infeasible edges don't pick closest achievable spacing (L=5 picks S=5 not 2.5).
3. **[Med, confirmed] Sprayline omits leading/trailing pipe pieces:** `1456-1518` — (0,0)→(10,0) spacing 3: no 9→10; offset 1: no 0→1. `test_network_layout.cpp:502` locks the bug in — update it.
4. **[Med, confirmed] Connect Outlets skips outlets near a non-junction pipe end:** `1842-1876`.
5. **[Plausible] Autohead Variable head flow scaled by arc (1729-1731) contradicts nozzle model; non-finite polygon vertices can loop forever in Autohead (guard).**

## WP6 — Labeling, plotting, BOM (Sonnet)
**Owns:** `src/core/labeling.cpp` (CRLF), `plotting.cpp`, `bom_costing.cpp`, contracts `labeling.hpp`, `plotting.hpp`, `bom_costing.hpp`; tests `test_labeling.cpp`, `test_plotting.cpp`, `test_bom_costing.cpp`, `test_labeling_plot_m9_acceptance.cpp`, `test_m11_m12_acceptance.cpp` (AC-M11-ARITH / labeling parts only).

1. **[High, confirmed] Arithmetic bypasses `****` on combined labels:** `labeling.cpp:952-1003, 1169-1206`.
2. **[Med, confirmed] Combine Pipe Labels up to 2× tolerance, seed-order dependent:** `1446-1457` (0°/4°/8°, tol 5° merge when middle seeds); `<=` should be `<`.
3. **[Med, confirmed] Pipe Reductions duplicate check suppresses real symbols:** `1793-1798` (~0.65 m radius) → middle pipe ≤ ~1.15 m loses symbol.
4. **[Med, confirmed] Update Labels ignores `lengthAllowance`:** `1659-1662` hardcodes 0.9.
5. **[Med, confirmed] `USER<TAG>` can't be LHS:** `1092-1105`.
6. **[Med, confirmed] Rounding `#KW;step#` half-way goes down:** `1907-1911` (0.35 step 0.1 → 0.3). Use a robust round (e.g. round(q) with relative epsilon or decimal-aware).
7. **[Low] Unbracketed `#LENGTH*1e-3#` / `#LENGTH+-5#` rejected; spec order `#LENGTH;0.1+5#` (§11.2) unsupported — support both orders.**
8. **[Plausible] Legend:** row pitch uses 3.5 mm title height but rows drawn at 3.0 mm (`plotting.cpp:918` vs `956`); default spacing 120% vs spec 50% — **DECISION** (report); non-last box with zero height takes every row; legacy templates all default `orderIndex` 1 → two same-kind legends now split entries (preserve legacy behaviour when all orderIndex are defaulted).
9. **[High, confirmed] BOM rounding:** `bom_costing.cpp:49, 56` fixed `-1e-12` too small (64.4 m +10% → 70.85; 180 m +10% roll 6 → 34 rolls not 33). `52` half-up goes down on exact .5 (60 m +2.5% → 61 not 62... verify: 61.5 → should be 62). Use relative tolerance / decimal-safe rounding.
10. **[High, confirmed] Zone/Mainline BOM rolls/cost use length after `r` rounding:** `55-65, 802-807` (100.4 m, r=10, roll 100 → shows 100 m but 2 rolls).
11. **[High, confirmed] Per-roll pipe with no roll length priced per metre at roll price:** `63-65` (100 m @ $50/roll → $5,000), no warning. Fix: warning + treat as… (report the chosen behaviour).
12. **[Low] Duplicate warnings (Zone/Junction BOM accumulate entities 2-4×); nested Usage-X assembly in excluded group still in X breakdown; uncacheable assemblies re-expanded (exponential on deep diamonds).**
- **DECISION:** unknown-supplier fallback (bare wholesale, no margin) — report only.
- Test gaps: `test_plotting.cpp:354/390` reuse production 3.5 mm constant; `test_bom_costing.cpp:125` lengths can't show roll bug.

## WP7 — Catalog, validator, curve fitting, geometry, CAD editing, reports (Sonnet)
**Owns:** `src/core/catalog_sqlite.cpp`, `catalog_manager.cpp`, `validator.cpp`, `curve_fitting.cpp`, `geometry_cad.cpp`, `cad_editing.cpp`, `hydraulic_reports.cpp`, matching contracts (`catalog_store.hpp`, `catalog.hpp`, `validation.hpp`, `curve_fitting.hpp`, `geometry_cad.hpp`, `cad_editing.hpp`, `hydraulic_reports.hpp`); tests `test_catalog_m2.cpp`, `test_validator.cpp`, `test_curve_fitting.cpp`, `test_geometry_and_snaps.cpp`, `test_cad_editing.cpp`, `test_hydraulic_reports.cpp`, `test_catalog_m2_acceptance.cpp`, `test_validation_acceptance.cpp`, `test_cad_m3_acceptance.cpp`, `test_reports_m7_acceptance.cpp`.

1. **[High, confirmed] Truncated catalog loads as success:** `catalog_sqlite.cpp:1068, 1094, 1124, 1218, 1246, 1273` — `while (step == SQLITE_ROW)` without checking final rc. Next save replaces the user's catalog with the partial one. Require `SQLITE_DONE`, else ParseError with `sqlite3_errmsg`.
2. **[High, confirmed] `path::string()` throws:** `catalog_sqlite.cpp:45, 963, 982, 1000, 1012, 1018, 1305`. Use `utf8_text.hpp` (and remove the local `pathToUtf8` duplicate).
3. **[High, confirmed] Invalid UTF-8 blocks project save:** `colText` returns raw bytes; `catalog_manager.cpp:134-158` `makeUniqueDescription` `substr(0,39)` splits "ő". Sanitize text columns; codepoint-aware truncation (40-char cap in code points).
4. **[Med] Unbounded JSON depth in catalog:** recursion in `captureUnknownFrom` (~410) / unknown-group path (1152-1156) / `mergeUnknownInto` (343) on deep payloads → stack overflow. Add depth cap (64) on SQLite JSON payloads.
5. **[Med, confirmed] Unknown data loss:** `readPayload` (~487-860) never captures unknown keys in `type_payload_json`; unknown `group_name` items (1150-1159) keep only `{group_name,id,type_payload}`.
6. **[Low] `gender` default `"none"` (SQLite) vs `"male"` (persistence)** — coordinate with WP3 via report.
7. **[Med, confirmed] Tape copies stay attached to original node:** `cad_editing.cpp:1281-1298, 1315-1341, 1358-1378, 1398-1416` (`allowTape=true`); SPEC REQ-CMD-011 says reject connected hydraulic objects. `moveEntities` (1022-1057) moves junction without tape first vertex / tape without updating `startNodeId`. Fix per spec.
8. **[Med, confirmed] PC flat-curve fallback never triggers:** `curve_fitting.cpp:255-271` centred R² of horizontal line is always 0. Use uncentred metric / CV test (METHODS §2.3 item 5). `test_curve_fitting.cpp:63-71` should assert `usedConstantFallback`.
9. **[Med, confirmed] Circumcircle precision at survey coords:** `geometry_cad.cpp:115-133` — translate to p1 first (22 mm error at R=0.2 m near (650000,5250000)).
10. **[Med, confirmed] Raster mirror wrong side:** `cad_editing.cpp:986-990`.
11. **[Low, confirmed] Crossing/lasso selects enclosing circle:** `cad_editing.cpp:532, 700-702` — drop centre-inside test for circles/arcs.
12. **[Low, confirmed] Validator zero-area miss at survey coords:** `validator.cpp:435-451` with tol 1e-9 at `1720` — compute relative to `ring[0]`.
13. **[Low] `validator.cpp:344` `static_cast<int>(ceil(quantity))` UB for 1e300** — bound check.
14. **[Low, confirmed] Report `fmtVal` prints "-0.00"/"nan":** `hydraulic_reports.cpp:1074-1079` — use `formatFixed`.
15. **[Low] `resizeEntity` negative scale (arc angles, ellipse/text rotation) (`cad_editing.cpp:1211`); outlet fits accept negative exponent n; `fitPumpCurve` rejects runout H=0 (a test asserts it — report, don't change).**
16. **Locale note:** `geometry_cad.cpp:107` uses `strtod` → locale-dependent on Linux/macOS (Qt sets LC_ALL). Switch to `std::from_chars`. The coordinate pair separator change (`,` vs `;`, `geometry_cad.cpp:743, 818`) is Phase 3 — don't change the syntax now.

## WP8 — Main window & plan viewport (Opus)
**Owns:** `src/ui/main_window.cpp` (CRLF), `main_window.hpp`, `src/ui/plan_viewport_widget.cpp`, `plan_viewport_widget.hpp`, `src/ui/path_utils.hpp`, `src/app/main.cpp`; tests `tests/ui/test_ui_shell.cpp`, `test_ui_interactive.cpp`, `test_ui_new_gui.cpp`.

1. **[Critical, confirmed] UNC raster path leaks NTLM credentials:** `plan_viewport_widget.cpp:532-554` → `raster_codec.cpp:788, 816` — reject UNC / paths outside the project folder unless the user confirms. Also decode raster path with `QString::fromUtf8` (core stores UTF-8 after WP4).
2. **[Critical] Exceptions from core escape Qt slots:** `ProjectService::applyMutation` has no try/catch; wrap UI→core entry points (save, open, import, catalog save) so exceptions become error dialogs, not termination.
3. **[High, confirmed] Catalog editor unsaved edits lost on exit:** `MainWindow::closeEvent` (`main_window.cpp:4453`) never closes `CatalogEditorWindow` (child, `3428`). Call `catalogEditorWindow_->close()` first; ignore event if it returns false.
4. **[High, confirmed] Per-project settings never mark dirty:** label settings, plot template, import/export, pressure markers, costing live in MainWindow members (setters 5033-5055, 6437, 6448, 6897, 7753), only synced at save (`syncPersistedUiSettingsToProject`, 4997). Sync after each dialog accept. `onSavePlotTemplateFileTriggered` (7564) claims "saved in project" but does nothing. Saving pushes a hidden "Update Persisted UI Settings" undo entry (5005) — must not appear in undo stack.
5. **[High, confirmed] Viewport state survives New/Open:** `newProjectAction`/`openProjectFile` (3296-3341) → add `PlanViewportWidget::resetForNewProject()` (clear selection, draft, history; Select tool; reset prototypes incl. `catalogTapeId`, `plan_viewport_widget.cpp:1075` unvalidated `addEntity`).
6. **[High, confirmed] Hydraulic results stale after edits:** `invalidateHydraulicResults` only on Undo/Redo/New/Open; call from `onProjectMutated` and menu handlers. Close the modeless BOM viewer (†, holds project copy) on New/Open.
7. **[High, confirmed] Radial Copy centre always (0,0):** `main_window.cpp:7431` — add centre (default selection centroid). (RadialCopyDialog is WP9's file — coordinate: WP8 adds the centre handling and, if a dialog field is needed, request it from WP9 or use a click-to-pick point.)
8. **[High] File names with accents garbled** (`main_window.cpp:3207, 4434, 4525` decode `displayName` as UTF-8; WP3 fixes `displayName` to UTF-8 — make UI decode via `QString::fromUtf8` or build from `filePath` with `fromFileSystemPath`).
9. **[Med, confirmed] `computeEntityBounds` invalid for pipes/wires:** hatch/fill count (`plan_viewport_widget.cpp:2246-2249`), Zoom Selected, Rotate/Break/Trim/Resize reference (`main_window.cpp:2045, 2140, 2247, 7480`).
10. **[Med, confirmed] Dimension labels always metres:** `plan_viewport_widget.cpp:3250, 3288, 3303, 3319, 2388`.
11. **[Med] Double-click duplicates:** `mouseDoubleClickEvent` (3941) → default calls `mousePressEvent`; Point/Outlet/Text place two; SingleLine commits zero-length line.
12. **[Med, confirmed] Recent Files:** "RecentFiles" never written; `main_window.cpp:1335` opens recent without `maybeSave()`.
13. **[Med, confirmed] Settings-sheet UI prefs:** saved to `SettingsSheet/UI` (7796) but loaded from `SettingsSheetUiDefaults` (`settings_sheet_dialog.cpp:45`) — fix the key on the main_window side (or request WP9).
14. **[Med, confirmed] Dimension Settings / Leader-Datum Settings discard values on OK:** `main_window.cpp:7303-7321`.
15. **[Med, plausible-high] Make Active Area writes world metres into paper-mm field:** `main_window.cpp:7523`.
16. **[Low] Escape doesn't cancel in-progress box-select; dot grid vanishes on large viewports (>8000 points, `4242`) — pick a coarser grid level instead; rotated raster drawn about its centre but core rotates about origin (`plan_viewport_widget.cpp:4913-4925`); Move/Linear Copy/Multiple Copy prompts say "(m)" but parse project units (`main_window.cpp:1776, 7399, 7453`).**
17. **Settings OK rewrites all layers** (`main_window.cpp:7762-7764`) — the replace happens here; the lossy rebuild is in `settings_sheet_dialog.cpp:1626-1656` (WP9). WP8: apply only changed fields / merge by index and route renames through the core rename. Coordinate with WP9's report.
- UI test gaps: unsaved-changes prompts, non-ASCII paths.

## WP9 — Dialogs (Sonnet)
**Owns:** `src/ui/curve_fit_panel.*`, `curve_fit_dialog.*`, `settings_sheet_dialog.*`, `catalog_editor_window.*`, `cad_dialogs.*`, `drawing_dialogs.*`, `plot_dialogs.*`, `import_repair_dialogs.*`, `layer_manager_dialog.*`, `toolbar_customize_dialog.*`, `birds_eye_widget.*`, `fittings_bom_dialogs.*` (CRLF), `hydraulic_dialogs.*`, `design_dialogs.*`, `terrain_area_dialogs.*`, `match_change_dialog.*`, `object_info_dialog.*`; tests `tests/ui/test_ui_catalog.cpp`.

1. **[Critical, confirmed †] Pump curve A/B wrong unit:** `curve_fit_panel.cpp:835-836` converts to m³/h; engine evaluates in L/s (`hydraulics_models.cpp:136-142`) → A 12.96× and B 3.6× too small. Plot uses same wrong conversion. Fix + test against hand-computed coefficients.
2. **[High, confirmed] Settings sheet layer rebuild is lossy:** `settings_sheet_dialog.cpp:1626-1656` builds fresh `Layer`s: drops `Layer::unknown`, alpha → 255, width shown `'f',1` (1813) rounds 0.25, "0,35" → 0.1. Preserve original Layer objects and only change edited fields; use a `QDoubleSpinBox` delegate (2 decimals) for width. (WP8 does the main_window side.)
3. **[High, confirmed †] Catalog editor Add selects wrong row:** `catalog_editor_window.cpp:5009` selects last row of a sorted/filtered model → user edits overwrite an existing item. New Assembly (6637-6657) same; can flag an existing item as assembly. Inspector edits not applied are dropped without prompt on row/section change.
4. **[High, confirmed †] Entity Properties changes geometry/flows:** rotated rectangles → unrotated bounding box on OK (`cad_dialogs.cpp:886-895, 1094-1103`); outlet flow rounded to 2 decimals in L/min and written back (1.6 L/h → 1.8 L/h; L/s → 0) (`cad_dialogs.cpp:654, 1023`). Only write back changed fields; enough precision.
5. **[Med †] Others:** Find/Replace "Current Section" rewrites whole catalog when a non-component section is current (`catalog_editor_window.cpp:6190`); "Warn before delete" never checked; curve-fit result can be applied to a different item (`curve_fit_panel.cpp:573`); custom toolbar ID collision after delete (`toolbar_customize_dialog.cpp:330`); Change Type no-op still pushes undo (find where); DXF "Use Default Mapping" ignored (`import_repair_dialogs.cpp:731`); Bird's Eye main view drifts while dragging (`birds_eye_widget.cpp:250`); Label Settings deleting a rule shifts colours below (`plot_dialogs.cpp:375`); Layer Manager "Save Current View" saves the extent from dialog-open time; Units dialog lacks cm → resets imported cm base to m; BOM default file name contains `/`; auto-backup folder with ő/ű converted via `toStdString` (use `toFileSystemPath`); Resize anchor spin boxes in raw metres without unit label (`drawing_dialogs.cpp:799-808`).
6. Settings-sheet QSettings key mismatch (`settings_sheet_dialog.cpp:45` loads `SettingsSheetUiDefaults`, main window saves `SettingsSheet/UI`) — align with WP8 (WP8 changes the main_window side; if you change the dialog side, report it).
- Decimal-comma rejections in curve-fit / assembly cells are Phase 3 (locale) — skip now.

---

## Phase 3 — System decimal separator (after merge)
Requirement: all user-facing numbers use the OS decimal separator on Windows/Linux/macOS (`QLocale::system()`); machine formats stay `.`; when decimal is `,`, coordinate pairs use `;` and spreadsheet CSV uses `;`; core gets a number-format parameter (Qt-free); core parsing via `std::from_chars`; Qt `setlocale(LC_ALL,"")` on Unix makes `strtod`/`std::to_string(double)`/printf locale-dependent — eliminate them in core.

## Not reviewed
libredwg internals; viewport `drawNonGeometricEntity`, rubber-band/grip drawing, `renderPlanToPainter`, print/PDF; main_window hydraulic/report/BOM handlers (5277-6400); `design_dialogs`, most of `drawing_dialogs`, `terrain_area_dialogs`; catalog editor SQL evaluator; constraint-recovery Delaunay quality.
