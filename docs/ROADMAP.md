# Implementation Roadmap

This roadmap partitions the development of **the application** into small, numbered, sequentially buildable milestones. Every milestone produces a working, independently testable increment with automated verification criteria.

---

## Milestone 1: Project Scaffolding, Basic Domain Model, Persistence & Minimal Shell

### Scope (Strictly Bounded)
- Initialize desktop application repository, build/test tooling, linting, and CI test runner.
- Implement the **core in-memory domain data structures** (without hydraulic solvers, fitting algorithms, or CAD drawing tools):
  - Project container, unit-system conversions (`US` and `Metric`), layers list, project metadata (`Client`, `Company`, `Design Details`, `Design Parameters`), and entity `UID` registry.
  - Core component catalog schemas (`Pipes`, `Valves`, `Outlets`, `Nozzles`, `Outlet Connectors`, `Pumps`, `Other Hydraulics`, `Fittings`, `Electrical`, `Miscellaneous`, `Assemblies`) and embedded project catalog snapshot.
  - Core canvas & network graph entities (`Water Supply`, `Pipe`, `Control Valve`, `Outlet`, `Pump`, `Misc. Hydraulic`, `Hydraulic Junction`, `Irrigation Area`, `Contour`, `Spot Height`, basic geometric primitives) and topological invariant checks (1 water supply max, $\le 4$ connections per junction, mainline/zone separation across control valves).
- Implement **native project save/load (`Save`, `Save As`, `Open`, `New`)**, Read-Only file guard, and periodic **auto-backup** writer.
- Implement a **minimal desktop application shell**: main window, menu bar stubs, empty viewport/status bar displaying active project name and unit preset, and `File -> New / Open / Save / Save As / Exit` wiring.
- Implement unit and integration **tests** covering domain construction, topological invariants, unit conversion, and lossless save/load round-trips.

### Out of Scope for Milestone 1
- Interactive canvas rendering/drawing, catalog editor UI, hydraulic calculations, pipe sizing, fitting selection, reporting, printing, and external CAD/image import/export.

### Independent Verification Criteria
1. Automated test suite passes 100% headlessly: constructs a multi-entity project graph in memory, enforces 1-supply / 4-way-junction / valve-partition invariants, serializes to disk, reloads into a fresh instance, and asserts deep equality across all entities, metadata, settings, and embedded catalog items.
2. Read-only project file open/save attempt returns a structured error without crashing.
3. Launching the desktop executable opens the minimal shell window, executes `New`, `Save As`, and `Open` via the UI, and updates window title and status bar state.

---

## Milestone 2: Component Catalog Storage, Curve-Fitting Engine & Catalog Editor

### Scope
- Implement external component catalog persistence in **SQLite** (`.irrcat`) with stable IDs and schema migrations ([`DEC-13`](DECISIONS.md#dec-13-oq-13)), catalog `Open` / `New` / `Save Copy As` / non-destructive `Merge` (with `[Description + Warehouse Code]` duplicate skipping and merge report log), `Copy/Paste Component` (cloning linked nozzles/assemblies with `~` suffix), `Clean Fields`, `Delete Orphan Nozzles`, and bulk supplier/group price multiplier updates.
- Add explicit pipe `price_basis` (`per_length` / `per_roll`, legacy default `per_length` per [`DEC-12`](DECISIONS.md#dec-12-oq-12)), link default nozzles by stable unique catalog ID ([`DEC-16`](DECISIONS.md#dec-16-oq-16)), enforce `Cross` opposite-axis topology ([`DEC-17`](DECISIONS.md#dec-17-oq-17)), and compute single-outlet intensity via a focused helper (`DEC-03`, `UNVERIFIED_AGAINST_REFERENCE`).
- Implement `Pipe Fitting Matching Table` and `Supplier Code Multipliers` management.
- Implement the **Curve-Fitting mathematical module & UI panel** for:
  - Outlet Flow ($Q = K H^n$ with $r^2 < 0.90$ horizontal constant-flow $n = 0$ fallback)
  - Outlet Wetted Radius ($R = K_r H^{n_r}$ with $r^2 < 0.90$ fallback)
  - Control Valve & Misc. Hydraulic Headloss ($H = K Q^n$ and $H = K Q^n + C$)
  - Pump Head-Flow Curve ($H = A Q^2 + B Q + C$)
  - Input validation ($\ge 3$ positive points, `(0,0)` ignored, negative/single-zero/duplicate values rejected, $r^2 < 0.90$ warning).
- Implement Assembly authoring (`Y`, `A`, `X`, `N` usage modes, auto-summed wholesale/retail prices, cycle rejection, single-outlet-per-outlet-assembly rule, forbidden on `Pipes`, `Wires`, and `Nozzles` per [`DEC-13`](DECISIONS.md#dec-13-oq-13)).
- Seed the **Reference Test Catalog** required by `ACCEPTANCE_TESTS.md`.
- Implement embedded-to-working catalog timestamp synchronization on project load.

### Independent Verification Criteria
1. Unit tests verify regression coefficients $(K, n, C, A, B, C)$ and $r^2$ against analytical synthetic datasets (including a constant-flow pressure-compensating dataset triggering $n = 0$ fallback) within `± 1e-6`.
2. Assembly cycle detection, orphan-nozzle cleanup, and catalog merge duplicate-skipping pass unit tests.
3. Catalog Editor UI creates, edits, curve-fits, copies, and saves items across all component groups and loads the Reference Test Catalog cleanly.

---

## Milestone 3: 2D Plan Viewport, Layers, Geometric Drafting, Snaps & Editing

### Scope
- Implement interactive 2D hardware-accelerated/vector plan viewport:
  - `Zoom All`, `Zoom In/Out`, `Zoom Window`, `Zoom Selected`, `Zoom Previous`, `Pan`, middle-mouse `Dynamic Pan`, `Goto Coords` (`<Ctrl>+G` with dual X/Y paste), `Bird's Eye View`, and configurable mouse-wheel zoom/scroll.
- Implement `Layer Manager` & dockable `Layer Bar` (`16` built-in layers + user layers, `Show`/`Print`/color/linetype/width, `Layer Groups`, synced `Views`).
- Implement geometric drawing tools: `Point`, `Line` (`Single`, `Double`, `Continuous`), `Polyline`, `Rectangle` (`2-Point`, `3-Point`), `Polygon` (`Center`, `Side`, `Irregular`), `Circle`/`Ellipse`, `Arc`, `Bezier`/`Spline Curve`, `Hatch`, `Fill`, `Text`, `Symbol` (`Load`/`Unload`/`Create Symbol`), and associative `Dimensions` (`Linear`, `Angular`, `Radial`, `Diameter`, `Ordinate`, `Leader`, `Datum`).
- Implement placement aids: Direct keyboard entry (`L`, `L,<A`, `X,Y`) for geometric tools, `<F9>` relative distance/angle zeroing, `Ortho Mode` (`<Ctrl>` toggle + `Ortho Angle`), `Grid` / `Snap to Grid`, `Circular Cursor`, and all 11 geometric snaps (`Midpoint`, `Endpoint`, `Perpendicular`, `Percent`, `Object`, `Intersection`, `Tangent`, `Closest`, `Center`, `Quadrant`, `Parallel`) as one-shot and `Running Snaps`.
- Implement selection (`Select Object`, `Window`, `Crossing`, `Lasso`, `Adjoining`, `Screen`, `All`, `Invert`, `Selection Filter`, `<Ctrl>`+click disambiguation) and geometric modification (`Delete`, `Undelete`, command-pattern **multi-step `Undo`/`Redo`** per [`DEC-15`](DECISIONS.md#dec-15-oq-15), `Change`, `Change Type`, `Delete Type`, `Move`, `Move Point`, `Copy` [Linear, Radial with `360°` rule, Array, Multiple, Mirror, Offset], `Rotate`, `Explode`, `Resize`, `Break`, `Trim`, `Extend`, `Z-Order`).

### Independent Verification Criteria
1. Automated geometry & snap tests verify exact coordinate placement for all 11 geometric snaps, direct entry (`34`, `34,<90`, `0,0`), `2-Point Rectangle` resizing (`11.4 ft x 11.4 ft` / `3.5 m x 3.5 m` from `AT-02`), `360°` radial copy non-overlap, and `Selection Filter` predicates.
2. Interactive UI test draws, snaps, modifies, filters, toggles layers/views, saves, and reloads a multi-layer site base plan accurately.

---

## Milestone 4: Hydraulic & Electrical Network Layout, Connectivity & Layout Macros

### Scope
- Implement hydraulic entity placement tools & property dialogs:
  - `Water Supply`, `Pipe` (`Computer Selected` / `Computer Sized`, `Permanent Junctions`), `Control Valve` (auto-numbered `Zone Name`, `<Shift>` bypass, `Pipe Type` `L`/`Z`), `Outlet` (interactive `Pressure` $\leftrightarrow$ `Flow` $\leftrightarrow$ `Radius` $\leftrightarrow$ `Intensity` coupling across `Fixed`, `Variable`, `Matched`, and `Demand Point` types + `Riser` + companion `Wetted Radius` sector), `Pump`, `Misc. Hydraulic` (with `PRV` pressure field), and `Hydraulic Junction`.
- Implement `Connect` vs `Place` vs `Snap to Grid` hydraulic snap tolerance engine (`Snap Tolerance` clamped to `[Min Tolerance, Max Tolerance]`), automatic pipe splitting when inserting inline valves/outlets/T-junctions (including `Midpoint`-snapped pipe splits), junction symbol auto-hide on point-entity connection, topology-preserving `Move` (rubberband pipe stretching), `Select Connected`, and blocking deletion of a `Control Valve` joining mainline and zone pipes (`AT-03d`).
- Implement live status-bar flow check (`f=<zone_flow> m=<supply_flow>`), `Object Info` / `Hydraulic Object Info`, `Design Size` / `Base Database Symbol Size` scaling, and `View -> Wetted Radii`.
- Implement layout helpers & conversions:
  - `Sprayline` transient placement macro (`Fixed Spacing` vs even endpoint-fitted spacing + `Offset`, `> 120%` radius warning).
  - `Autohead` irregular-polygon sprinkler placement macro (`40%–60%` default overlap limits).
  - Precise keyboard coordinate entry for hydraulic point placement ([`DEC-18`](DECISIONS.md#dec-18-oq-18)).
  - General geometric-to-hydraulic entity conversion is **deferred** until core creation workflows work; once enabled, allow converting one selected `Point`/`Symbol`/`Circle` to the singleton `Water Supply` only when no supply already exists ([`DEC-18`](DECISIONS.md#dec-18-oq-18)). Also provide `Tools -> Connect Outlets`.
- Implement `Electrical` placement tools (`Wire`, `Controller`, `Light`, `Misc. Electrical`, `Electrical Junction`) for drawing and BOM takeoff.

### Independent Verification Criteria
1. All layout and connectivity steps of `AT-01`, `AT-02` (steps 1–9), and `AT-03d` execute end-to-end: junction symbols disappear on valid connection, `Midpoint` snap splits the right-hand turf pipe into two equal `5.7 ft (1.75 m)` segments, corner wetted arcs orient to `0°/270°/180°/90°`, and live status-bar flow updates to $4 q$.
2. `Sprayline` macro tests verify immediate decomposition into discrete `Pipe` and `Outlet` entities under both fixed and even-fit spacing modes.

---

## Milestone 5: Terrain Elevations & Irrigation Area Management

### Scope
- **Note ([`DEC-08`](DECISIONS.md#dec-08-oq-08)):** Flat-project elevations are supported first so terrain interpolation does **not** block Milestone 6.
- Implement `Draw -> Contour`, `Draw -> Spot Height`, and `Tools -> Convert to Elevations` (with Douglas-Peucker contour simplification, `0.5 m` default tolerance, `4,000` segment cap).
- Implement junction/node elevation interpolation engine using **constrained Delaunay / TIN** triangulation respecting contour segments as constraints, linear interpolation inside the supported domain, and **unknown elevation with an explicit warning** outside the supported domain (no silent clamping to the nearest elevation; [`DEC-08`](DECISIONS.md#dec-08-oq-08)), plus 3D pipe/wire slope-length calculation ($L_{3D}$).
- Implement `Hydraulic -> Area` (`Irrigation Area` closed polygon, $\le 91$ vertices, $\le 50$ areas, strict nesting up to 20 inner areas / depth 10, no partial overlap, no zone spanning an area boundary):
  - Automatic part-circle sprinkler arc boundary alignment testing boundary intersection at $0.5 \times R$ (retroactive via `Set Arc Orientation Using Area` and automatic for subsequently placed outlets, rescaling flow for `Matched` heads).
  - Area water-requirement (`Depth` or `Volume`), `Max. Intensity`, net-area precipitation rate, recommended zone operating run-time calculation ($T_{\text{run}} = V_{\text{req}} / Q_{\text{area}}$), and proportional `Contrib. Area` partitioning by zone flow ([`DEC-10`](DECISIONS.md#dec-10-oq-10)).
- Implement interactive `Reports -> Show Flow` lasso tool (`Area`, `Outlets`, `Flow`, `Precipitation Rate`).

### Independent Verification Criteria
1. Unit & integration tests verify 3D pipe length on sloped terrain, elevation interpolation accuracy on synthetic planes/ridges, out-of-bounds warning generation, `0.5 R` corner sprinkler inward arc alignment on a square turf area, and exact `28 min` style run-time calculation from `Depth` + `Area` + `Flow`.

---

## Milestone 6: Velocity Pipe Sizing & Nominal-Flow Hydraulic Analysis Engine

### Scope
- Implement the complete headless **Hydraulic Design Engine** (`REQ-CALC-002` through `REQ-CALC-004`):
  1. Outlet & Control Valve connectivity validator (returning unconnected coordinates; blocking on unconnected valves, direct outlet-to-supply paths, $> 36$ zones, empty zones, or pumps/PRVs inside loops).
  2. Non-permanent collinear 2-pipe junction elimination.
  3. Velocity-based pipe diameter selector for `Computer Sized` zone (`L` or `Z` per valve) and mainline (`M`) pipes against provisional defaults (`1.5 m/s`, `20` iterations, `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-07`](DECISIONS.md#dec-07-oq-07)), returning an explicit non-converged result on non-convergence, deterministic tie-breaking (**lowest cost under active pricing basis -> lowest sufficient allowable-pressure class -> stable catalog ID**, independent of display order), and yellow `NO PIPE SELECTED` (`0.04 in / 1 mm`) flagging for zero-flow pipes.
  4. Non-linear pipe network solver (supporting branched and looped pipe networks, SI Hazen-Williams over $L_{3D}$ [`DEC-02`](DECISIONS.md#dec-02-oq-02), riser equivalent-length loss with interpolated smooth-pipe $C$ [`DEC-06`](DECISIONS.md#dec-06-oq-06), inline `Misc. Hydraulic` losses, and passive under-pressurized `PRV` behavior with warning [`DEC-09`](DECISIONS.md#dec-09-oq-09)) — all provisional numerical hypotheses implemented behind focused interfaces with regression tests and **no** user-facing compatibility toggles.
  5. Unweighted least-squares required downstream control valve pressure over unregulated outlets excluding PRV branches ([`DEC-04`](DECISIONS.md#dec-04-oq-04)), pressure-compensating (`n = 0`) catalog limits, per-outlet allowable pressure validation, `"mixed limits"` reporting, and worst normalized deviation ([`DEC-05`](DECISIONS.md#dec-05-oq-05)).
  6. Control valve headloss ($H = K Q^n + C$) and `[Min Flow, Max Flow]` validation.
  7. Sequential single-valve mainline analysis (evaluating one active zone at a time, quadratic pump curve $H = A Q^2 + B Q + C$ evaluation, supply `Flow` and required-pressure checks).
  8. Open-valve actual pressure forward-propagation from Water Supply `Head` to every valve and outlet, pipe `Allowable Pressure` and negative-pressure checks, and structured warning/error collection.

### Independent Verification Criteria
1. Automated headless acceptance tests execute `AT-01`, `AT-02` (both `Pipe Type = L` and `Pipe Type = Z`), and `AT-03a/b/c/e`, verifying conservation of mass, velocity bounds, exact `0.0%` single-outlet actual variation in `AT-01`, hydraulic symmetry ($P_{\text{TR}} = P_{\text{BR}}$, $P_{\text{TL}} = P_{\text{BL}}$) and `<= 0.5%` actual pressure variation in `AT-02`, and all error/warning triggers.

---

## Milestone 7: Design Workflow UI, Diagnostics & Hydraulic Reports

### Scope
- Wire `Design -> Design` (`Zone Run Times` modal dialog with auto-populated Area run times and manual `hours:mins` editing), `Design Parameters` dialog (`Hydraulic`, `Economic`, `Analysis` tabs), and `Clear Connectivity Marks` (red crossed-circle canvas markers).
- Implement `Reports -> View Errors` and `Reports -> Show Zone Pressure Limits` (`All Valves`, `Selected Valves`, `Clear Markers`, configurable `Report Settings` min/max pressure gauge labels) plus pipe color updates on canvas post-sizing.
- Implement the report viewer/exporter (`Print`, `Preview`, `Copy`, `Save` as `.rtf`, `.htm`, `.txt`, `#CSV#`/`#TSV#`/`#XML#`) and the four hydraulic reports:
  1. `Design Summary`
  2. `System Duty Report`
  3. `Zone Flow Report`
  4. `Water Requirements`

### Independent Verification Criteria
1. Full UI walkthroughs of `AT-01`, `AT-02`, and `AT-03a–e` pass end-to-end, generating and exporting `Design Summary`, `System Duty`, `Zone Flow`, and `Water Requirements` reports whose parsed values match Milestone 6 solver outputs.

---

## Milestone 8: Automatic Fitting Selection, Costing & BOM Reports

### Scope
- Implement `Design -> Computer Selection of Fittings` (`REQ-CALC-006`):
  - Prerequisite check that all `Computer Sized` pipes are sized.
  - Minimum-cost catalog solver for 1-pipe end caps, 2-port straight couplers/reducers ($\le 3$ items), 2-port bends (`Maximum Angle` deflection tolerance, reducing bend or $\le 3$ equal bends + couplers), 3-pipe junctions (`Lateral Take Offs` precedence before `Tees`, major-axis angle/shorter-pipe orientation, diameter rules), 4-pipe junctions (`Crosses` vs `Two Tees` Groups 1–3), `NONE` port suppression, and Assembly handling.
- Implement interactive manual & batch fitting overrides: `[Show Fittings]` (`Add`, `Replace`, `Delete`, `Quantity`) on `Change` and `Change Type` (`All Fittings`, `Exact Errors`, `Bend Angle Range`).
- Implement pipe takeoff adjustments (`3D Length`, `Extra Allowance %`, report-specific `Rounding`, `Roll / Length` counts), explicit `price_basis` roll pricing (`DEC-12`: allowances and rounding first, whole rolls, charge `roll_count × roll_length × per_length_price` or `roll_count × per_roll_price`), pricing modes (`Wholesale`, `Retail`, `Multiplier` all supported consistently with active basis in report header per [`DEC-11`](DECISIONS.md#dec-11-oq-11)), `Costing Report Options` group filters, Assembly BOM expansion (`Y`, `A`, `X`), and the five BOM/Costing reports:
  1. `BOM`
  2. `Zone / Mainline BOM`
  3. `BOM by Supplier`
  4. `Junction BOM`
  5. `BOM with Costs`

### Independent Verification Criteria
1. Unit tests verify 1-, 2-, 3-, and 4-pipe junction fitting selection (including LTO-over-Tee precedence, bend angle tolerance, cheapest-combination choice, `Y`/`A`/`X` assembly expansion, and unsolved-junction error coordinate logging).
2. Running fitting selection on `AT-02` produces a complete, zero-error BOM matching all 4 sprinklers, nozzles, swing-joint risers, control valve, pipe lengths/allowances, and junction fittings.

---

## Milestone 9: Automatic Labeling, Plot Templates, Legends & Print/PDF/Image Output

### Scope
- Implement `Settings -> Labels`, `Tools -> Create Labels`, and `Tools -> Update Labels` supporting all hydraulic/geometric/user `#KEYWORDS#`, `#KEYWORD;step#` rounding, pipe label combining (`Combine Pipe Labels` + `Angle Tolerance`, `Check Label Length`), and `Move Tolerance` preservation. *(Arithmetic label expressions deferred per [`DEC-13`](DECISIONS.md#dec-13-oq-13).)*
- Implement `Draw -> Pipe Reductions`.
- Implement `Plot Template` editor (`Edit Template`, `Make Active Area`, `Make Legend` [`Pipe`, `Symbol`, `Combined`], `Move Fills to Back`, `Save Template`) and `Draw -> Plot Layout` with title-block `#KEYWORD#` substitution and masking fills (`Keep Fills`).
- Implement `File -> Print` (with presets, scale modes, `Selection Only`, `All Colors to Black`, `File Stamp` & `Watermark`), `File -> Export PDF File` (compression, font embedding, metadata, watermark, security options), and `File -> Export Image File` (`BMP`, `JPG`, `TIFF`, `PNG`, `EMF`, `WMF`).

### Independent Verification Criteria
1. Automated tests verify `#KEYWORD#` substitution and rounding on pipes, valves, outlets, and title blocks, plus dynamic `Pipe` and `Symbol` legend population on `AT-02`.
2. Exporting `AT-02` with a placed `Plot Layout` produces valid, non-empty `PDF` and `PNG` artifacts at the specified print scale.

---

## Milestone 10: External CAD/GIS/CSV/Image Import-Export & Project Repair Utilities

### Scope
- Implement vector import/export (`DXF`, `DWG`, `SHP` with attribute/layer/elevation mapping and `UTM WGS84` Lat/Lon projection, `MIF`, `CSV`/`TXT`/`XYZ` points and `ID`-grouped polylines) including `File -> Import Contours` and `Settings -> Import/Export Settings` (unit scaling, font maps, color maps).
- Implement `File -> Import Image` (`BMP`, `JPG`, `GIF`, `TIF`, `WMF`, `PCX`, `PNG`; kept as separate referenced files per [`DEC-13`](DECISIONS.md#dec-13-oq-13); rotation/flip/border toggles) and `Modify -> Scale Image` (2-point distance calibration).
- Legacy OLE embedding, WinTab digitizers, and direct serial pen plotters are **deferred** ([`DEC-14`](DECISIONS.md#dec-14-oq-14)).
- Implement `File -> Repair` (operable on open or unopened project files; heals orphan junctions, duplicate/zero-length pipes, broken links, coordinate drift, and logs to `View Errors`) and `File -> Compress` (ID compaction).
- Implement `User Tools -> Customize` external launcher menu.

### Independent Verification Criteria
1. Round-trip `DXF` and `SHP`/`CSV` contour import tests verify accurate world scaling, layer assignment, contour height extraction, and geometric-to-hydraulic conversion (`Line -> Pipe`, `Symbol -> Outlet`).
2. `Scale Image` 2-point calibration rescales a test raster underlay to within `± 0.01%` of target world distance.
3. `File -> Repair` detects and heals intentionally injected corruption fixtures (duplicate parallel pipe, orphan junction, drifted pipe endpoint) and enables clean execution of `Design`.

---

## Milestone 11: Arithmetic Label Expressions (Reopened `DEC-13`)
- **Owner:** Agent A (`src/core/labeling.cpp`, `tests/core/test_labeling.cpp`), Agent C (`tests/acceptance/test_m11_m12_acceptance.cpp`).
- **Scope:** Implement documented `#KEYWORD+[number]#` / `#KEYWORD-[number]#` (plus optional `;step` rounding) grammar in `evaluateEntityLabelTemplate` with unit awareness, missing-keyword preservation, and deterministic formatting (no general expression evaluator).
- **Acceptance Criteria:** `AC-M11-ARITH` passes unit & acceptance checks across pipes, outlets, valves, junctions, and Metric/US units.

## Milestone 12: Nozzle Assemblies (Reopened `DEC-13`)
- **Owner:** Agent A (`src/core/validator.cpp`, `src/core/catalog_manager.cpp`, `src/core/bom_costing.cpp`, `src/core/network_layout.cpp`, `src/core/hydraulics_models.cpp`, `tests/core/`), Agent C (`tests/acceptance/test_m11_m12_acceptance.cpp`).
- **Scope:** Permit `CatalogGroup::Nozzles` assemblies using stable `CatalogItemId`s and existing `AssemblyMember` infrastructure (`FQHelp` §3.7.3.1); enforce recursive cycle detection; support BOM (`Y`/`A`/`X`), pricing, hydraulic primary-nozzle resolution, `.irrproj`/`.irrcat` round-trip, and labeling.
- **Acceptance Criteria:** `AC-M12-NZASM` verifies valid nozzle assembly creation, cycle rejection, BOM expansion, pricing, hydraulic lookup, and save/load round-trip.

## Milestone 13: Integral-Emitter Landscape Driplines / Tapes (Reopened `DEC-01` — Spec Defined, Implementation Pending)
- **Owner:** Lead + Agent A (core schema/solver), Agent B (UI dialog & polyline tool), Agent C (acceptance fixtures & tests).
- **Requirements:** `REQ-DOM-050` & `REQ-CALC-010` in [`docs/SPEC.md`](SPEC.md) grounded directly in `FQHelp` §2.4.11 & §3.8.2 (`Iteration` solver with `Kd`, emitter constant/index/spacing, `Nominal SDR`, `Regulated` submain differential, no computer sizing, no telescoping/junctions, polyline bends).
- **Acceptance Criteria:** Dedicated tape reference fixtures (`AT-13-TAPE`) verifying variable-flow emitter discharge & barb headloss against reference outputs (must NOT substitute discrete emitters).

---

## Reference-Output Verification Blockers (`REF-VER-01` – `REF-VER-06`)

Upgraded from non-blocking notes to **explicit release verification blockers** per post-Stage A audit. Tracked with worksheets and regression tests in [`docs/audit/REF_VER_WORKSHEET.md`](audit/REF_VER_WORKSHEET.md) and [`docs/DECISIONS.md`](DECISIONS.md#3-reference-output-verification-blockers-ref-ver-01--ref-ver-06).
