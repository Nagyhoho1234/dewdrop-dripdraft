# Acceptance Test Suite

## 1. Purpose & Execution Conventions

This document defines repeatable end-to-end acceptance tests for **the application**, derived from the two baseline design workflows:
1. **Very Basic Single-Outlet System** (`AT-01`)
2. **Simple Four-Corner Turf System** (`AT-02`)
3. **Connectivity, Editing & Validation Guardrails** exercised by those workflows (`AT-03`)

### 1.1 Determinism & Reference Test Catalog Fixture
To make every test repeatable both interactively (via UI actions) and headless/programmatically (via automated integration tests), fixed canvas coordinates are provided where manual mouse placement would otherwise introduce pipe-length variance.

Each test runs against a seeded **Reference Test Catalog** containing:
- **Enabled Mainline Pipes (`Usage = M`, PVC)** and **Zone Pipes (`Usage = Z` for PVC; `Usage = L` for Polyethylene)** spanning standard nominal diameters `1/2" (15 mm)` through `4" (100 mm)` with positive `Actual Diameter`, standard smooth-pipe Hazen-Williams `Pipe Roughness` $C \in [137.2, 148.0]$, `Allowable Pressure`, and distinct `Plotting Colors`.
- **Control Valves:**
  - `3/4" (20 mm) Electric Valve` (positive $K, n$, $C \ge 0$, valid `[Min Flow, Max Flow]`)
  - `1" (25 mm) Electric Valve` (positive $K, n$, $C \ge 0$, valid `[Min Flow, Max Flow]`)
- **Outlets & Linked Nozzles:**
  - `Lawn Pop-Up Sprinkler` with `16/9 Nozzle` (calibrated so flow tolerance yields `14.11%` allowable pressure variation under `REF-VAR-01` `(Max - Min) / Max × 100` around default nominal pressure)
  - `Big Impact Drive Sprinkler` with `4.9 mm Nozzle` (alternate single-outlet fixture)
  - `Garden Spray Sprinkler` (`Variable` or `Matched` part-circle body) with `10 Garden Nozzle` (calibrated at target `28 psi / 20 m` so flow tolerance yields `12.8% ± 0.9%` allowable pressure variation and `4 x Q_outlet <= 10 gpm / 40 L/min`)
- **Outlet Connectors (`Risers`):**
  - `1/2" x 1/2" Flexible Swing Joint` (`Height Above Ground = 0`, positive `Equiv. Length Diameter` and `HL Equiv. Length`)
- **Fittings (`PVC` & `LDP` matching `Pipe Fitting Matching Table`):**
  - Plain/reducing `Tees`, `Lateral Take Offs`, `90° Elbows`, and `Couplers/Adapters` mating the pipes, valves, swing-joint risers, and outlets.

*(Note: Reference catalog regression coefficients $K, n$ for sample components are verified against seeded fixture equations and empirical bounds below; closed decisions are documented in [`DECISIONS.md`](DECISIONS.md).)*

---

## 2. Test Case AT-01: Very Basic Single-Outlet System

### 2.1 Objective
Verify that the application can lay out, connect, velocity-size, hydraulically analyze, report, and persist a minimal pressurized network consisting of 1 water supply, 1 mainline pipe, 1 control valve (`Zone no. 1`), 1 zone pipe, and 1 sprinkler outlet.

### 2.2 Preconditions & Inputs
| Parameter | US Customary Value | Metric Equivalent |
|---|---|---|
| Active Catalog | Reference Test Catalog | Reference Test Catalog |
| Unit Preset | `US` | `Metric` |
| Design Size | `Medium` | `Medium` |
| Default Snap Mode | `Connect` | `Connect` |
| Water Supply Position | `(0.0 ft, 0.0 ft)` | `(0.0 m, 0.0 m)` |
| Water Supply `Head` | `42 psi` | `30 m` |
| Water Supply `Static Head` | `42 psi` | `30 m` |
| Water Supply `Flow` | `10 gpm` | `40 L/min` |
| Mainline Pipe | `Computer Selected` (`Computer Sized = true`), `(0.0, 0.0) -> (50.0 ft, 0.0)` | `(0.0, 0.0) -> (15.0 m, 0.0)` |
| Control Valve | `3/4" (20 mm) Electric Valve` at `(50.0 ft, 0.0)`, `Zone Name = Zone no. 1`, `Pipe Type = Z` | At `(15.0 m, 0.0)` |
| Zone Pipe | `Computer Selected` (`Computer Sized = true`), `(50.0 ft, 0.0) -> (100.0 ft, 0.0)` | `(15.0 m, 0.0) -> (30.0 m, 0.0)` |
| Outlet | `Lawn Pop-Up Sprinkler`, `Nozzle = 16/9`, catalog default `Pressure` & `Flow`, `Riser = None`, at `(100.0 ft, 0.0)` | At `(30.0 m, 0.0)` |
| Zone Run Time (`Zone no. 1`) | `1:0` (`1 hr 0 min`) | `1:0` (`1 hr 0 min`) |

*(Note: Placing a single continuous `Computer Selected` pipe from `(0, 0)` to `(100 ft, 0)` and inserting the `Control Valve` midway at `(50 ft, 0)` shall produce the exact same split mainline/zone graph and identical hydraulic outputs.)*

### 2.3 Actions
1. Create a new project (`File -> New`), load the Reference Test Catalog, select the `US` (or `Metric`) unit preset, and set `Design Size` to `Medium`.
2. Place the `Water Supply` at `(0, 0)` and enter `Head = 42 psi (30 m)`, `Static Head = 42 psi (30 m)`, `Flow = 10 gpm (40 L/min)`.
3. Select `Hydraulic -> Pipe` (`Computer Selected`), connect start point to the center of the `Water Supply`, extend horizontally to `(100 ft, 0)` / `(30 m, 0)`, and terminate the pipe chain (`Right-click -> Restart`).
4. Select `Hydraulic -> Outlet`, choose `Lawn Pop-Up Sprinkler` with nozzle `16/9` at its default nominal pressure and flow, and connect it to the free right-hand pipe junction at `(100 ft, 0)` / `(30 m, 0)`.
5. Select `Hydraulic -> Control Valve`, choose `3/4" (20 mm) Electric Valve` with downstream `Pipe Type = Z`, place it on the pipe at `(50 ft, 0)` / `(15 m, 0)`, and accept the auto-assigned name `Zone no. 1`.
6. Execute `Design -> Design`. When the `Zone Run Times` dialog opens (showing `Zone no. 1` defaulted to `0:0` because no `Irrigation Area` is present), enter `1:0` and confirm `[OK]`.
7. Open `Reports -> Design/Costing Reports -> Design Summary` and `System Duty Report`.
8. Save the project to disk (`File -> Save As`), close/clear the workspace (`File -> New`), and reopen the saved project (`File -> Open`).

### 2.4 Expected Outputs & Tolerances
1. **Topological & Visual Connectivity:**
   - Upon connecting the `Water Supply`, `Control Valve`, and `Outlet`, no black junction square remains visible at `(0, 0)`, `(50 ft, 0)`, or `(100 ft, 0)`.
   - The pipe upstream of `Zone no. 1` is classified as `Mainline`; the pipe downstream of `Zone no. 1` is classified as `Zone`.
   - Zero connectivity warnings or errors are raised at the start of `Design`.
2. **Velocity Pipe Sizing:**
   - Mainline pipe is assigned the smallest enabled `M`-usage catalog pipe whose fluid velocity at $Q_{\text{nom}}$ satisfies $v \le V_{\max,\text{mainline}}$.
   - Zone pipe is assigned the smallest enabled `Z`-usage catalog pipe whose fluid velocity at $Q_{\text{nom}}$ satisfies $v \le V_{\max,\text{zone}}$.
   - Both pipe segments update on canvas to their assigned catalog `Plotting Colors`.
3. **Hydraulic Calculations & `Design Summary` Report:**
   - `Zone`: `Zone no. 1`
   - `Total zone flow`: equals $Q_{\text{nom}} = K \cdot H_{\text{nom}}^n$ within `± 0.01 gpm (± 0.05 L/min)`.
   - `Min allowable outlet pressure` and `Max allowable outlet pressure`: match $H_{\text{nom}}(1 - \delta_-/100)^{1/n}$ and $H_{\text{nom}}(1 + \delta_+/100)^{1/n}$ within `± 0.05 psi (± 0.05 m)`.
   - `Allowable outlet pressure variation`: **`14.11% ± 0.2%`** (matching `REF-VAR-01` `(Max - Min) / Max × 100` for the `Lawn Pop-Up Sprinkler` + `16/9` nozzle fixture).
   - `Actual outlet pressure variation`: **`0.0%`** (exact tolerance `0.00%`: with a single outlet in the zone, $P_{\min,\text{actual}} = P_{\max,\text{actual}}$ identically).
   - `Pressure loss through valve`: equals $\Delta H_{\text{valve}} = K_v Q_{\text{nom}}^{n_v} + C_v$ within `± 0.05 psi (± 0.05 m)`.
   - `Present pressure downstream of valve`: equals $H_{\text{WS}} - \Delta H_{\text{mainline}} - \Delta H_{\text{valve}}$ within `± 0.05 psi (± 0.05 m)`.
   - `Present min outlet pressure` = `Present max outlet pressure`: equals $H_{\text{present,valve,DS}} - \Delta H_{\text{zone}}$ within `± 0.05 psi (± 0.05 m)`.
   - Required downstream valve pressure: equals $H_{\text{nom}} + \Delta H_{\text{zone}}$ within `± 0.05 psi (± 0.05 m)`.
4. **`System Duty Report`:**
   - Lists 1 duty row for the Water Supply (`Duty No = 1`, `Time On = 0:00`, `Time Off = 1:00`), `Flow` $= Q_{\text{nom}}$ (`± 0.01 gpm`), and required `Pressure` $= H_{\text{nom}} + \Delta H_{\text{zone}} + \Delta H_{\text{valve}} + \Delta H_{\text{mainline}}$ (`± 0.05 psi`).
5. **Persistence Round-Trip:**
   - Reopened project preserves all entity coordinates, assigned pipe sizes, `Computer Sized = true` flags, `Zone no. 1` run time (`1:0`), and report figures without re-running `Design`.

---

## 3. Test Case AT-02: Simple Four-Corner Turf System

### 3.1 Objective
Verify background rectangle drawing & resizing, database symbol scaling, corner sprinkler placement with risers (`Flexible Swing Joint`), manual wetted-arc orientation (`0°, 270°, 180°, 90°`), U-shaped perimeter piping with live status-bar flow checking, `Midpoint`-snapped supply T-connection, velocity sizing (`L` and `Z` pipe types), symmetric network hydraulic analysis, and automatic fitting selection.

### 3.2 Preconditions & Inputs
| Parameter | US Customary Value | Metric Equivalent |
|---|---|---|
| Active Catalog | Reference Test Catalog | Reference Test Catalog |
| Unit Preset | `US` | `Metric` |
| Default Pipe Line Width | `2` | `2` |
| Base Database Symbol Size | `1.5 ft` (`Update Database Symbols = true`) | `0.5 m` (`Update Database Symbols = true`) |
| Turf Boundary Rectangle | `2-Point Rectangle`, corner `(0, 0)`, resized via `Change` to `Width = 11.4 ft`, `Height = 11.4 ft` | Corner `(0, 0)`, `Width = 3.5 m`, `Height = 3.5 m` |
| Water Supply | At `(32.8 ft, 5.7 ft)`; `Head = 30 psi`, `Static Head = 30 psi`, `Flow = 10 gpm` | At `(10.0 m, 1.75 m)`; `Head = 21 m`, `Static Head = 21 m`, `Flow = 40 L/min` |
| Corner Outlets (x4) | `Garden Spray Sprinkler`, `Nozzle = 10 Garden Nozzle`, `Pressure = 28 psi`, `Arc = 90°`, `Riser = 1/2" x 1/2" Flexible Swing Joint` | `Pressure = 20 m`, `Arc = 90°`, `Riser = 1/2" x 1/2" Flexible Swing Joint` |
| Outlet Coordinates & Wetted-Arc `Start Angle` | • `O_BL` at `(0, 0)` $\rightarrow$ `Start Angle = 0°`<br>• `O_TL` at `(0, 11.4 ft)` $\rightarrow$ `Start Angle = 270°`<br>• `O_TR` at `(11.4 ft, 11.4 ft)` $\rightarrow$ `Start Angle = 180°`<br>• `O_BR` at `(11.4 ft, 0)` $\rightarrow$ `Start Angle = 90°` | • `O_BL` at `(0, 0)` $\rightarrow$ `0°`<br>• `O_TL` at `(0, 3.5 m)` $\rightarrow$ `270°`<br>• `O_TR` at `(3.5 m, 3.5 m)` $\rightarrow$ `180°`<br>• `O_BR` at `(3.5 m, 0)` $\rightarrow$ `90°` |
| Perimeter Pipe Chain | `Computer Selected`: `O_TL -> O_TR -> O_BR -> O_BL` | `O_TL -> O_TR -> O_BR -> O_BL` |
| Supply Branch Pipe | `Computer Selected`: `Water Supply (32.8, 5.7) -> Midpoint of (O_TR, O_BR) at (11.4 ft, 5.7 ft)` | `(10.0, 1.75) -> (3.5 m, 1.75 m)` |
| Control Valve | `1" (25 mm) Electric Valve` on supply branch at `(22.1 ft, 5.7 ft)`, `Zone Name = Zone no. 1`, `Pipe Type = L` *(Sub-case AT-02b: `Pipe Type = Z`)* | At `(6.75 m, 1.75 m)` |
| Zone Run Time (`Zone no. 1`) | `1:0` (`1 hr 0 min`) | `1:0` (`1 hr 0 min`) |

### 3.3 Actions
1. Start a new project (`File -> New`), select the Reference Test Catalog, set `Pipe Line Width = 2` and `Create Wetted Radii = true`, and choose `US` (or `Metric`) units.
2. Draw a `2-Point Rectangle` (`Draw -> Rectangle -> 2 Point`), then edit it via `Modify -> Change` so lower-left is `(0, 0)` and `Width = 11.4 ft (3.5 m)`, `Height = 11.4 ft (3.5 m)`. Execute `View -> Zoom All`.
3. Place the `Water Supply` to the right at `(32.8 ft, 5.7 ft)` / `(10.0 m, 1.75 m)` with `Head = 30 psi (21 m)`, `Static Head = 30 psi (21 m)`, `Flow = 10 gpm (40 L/min)`.
4. Open `Settings -> Miscellaneous`, set `Base Database Symbol Size = 1.5 ft (0.5 m)` with `Update Database Symbols` checked, and click `[OK]`.
5. Open `Hydraulic -> Outlet`, select `Garden Spray Sprinkler`, `10 Garden Nozzle`, set `Pressure = 28 psi (20 m)`, `Arc = 90°`, and `Riser = 1/2" x 1/2" Flexible Swing Joint`. Place 4 outlets at the 4 rectangle corners (`O_BL`, `O_TL`, `O_TR`, `O_BR`).
6. Use `Modify -> Change` on each of the 4 wetted-radius arcs to set `Start Angle` to `0°` (`O_BL`), `270°` (`O_TL`), `180°` (`O_TR`), and `90°` (`O_BR`), keeping `Included Angle = 90°`.
7. Select `Hydraulic -> Pipe` (`Computer Selected`) and click sequentially on `O_TL`, `O_TR`, `O_BR`, and `O_BL`, observing the live status-bar flow readout `f=<cumulative_flow> m=10 gpm (40 L/min)`, then `Right-click -> Restart`.
8. Draw a `Computer Selected` pipe from the `Water Supply` to the right-hand perimeter pipe using `Right-click -> Snaps -> Midpoint` on segment `(O_TR, O_BR)` (snapping to `(11.4 ft, 5.7 ft)` / `(3.5 m, 1.75 m)`), then `Right-click -> Restart`.
9. Select `Hydraulic -> Control Valve`, pick `1" (25 mm) Electric Valve` with `Pipe Type = L`, and place it midway along the horizontal branch at `(22.1 ft, 5.7 ft)` / `(6.75 m, 1.75 m)`, accepting default name `Zone no. 1`.
10. Run `Design -> Design`, enter `1:0` in `Zone Run Times`, and confirm `[OK]`.
11. Inspect `Reports -> Design/Costing Reports -> Design Summary`, `Zone Flow Report`, `System Duty Report`, and `Hydraulic Object Info` on each pipe segment and outlet.
12. Run `Design -> Computer Selection of Fittings` and inspect `Reports -> Design/Costing Reports -> BOM` and `Junction BOM`.

### 3.4 Expected Outputs & Tolerances
1. **Geometry, Symbol Scaling & Arc Orientation:**
   - All hydraulic symbols rescale immediately to base world size `1.5 ft (0.5 m)`.
   - Each corner outlet's `90°` wetted sector faces strictly inward into the `11.4 ft x 11.4 ft (3.5 m x 3.5 m)` square (`O_BL: [0°, 90°]`, `O_TL: [270°, 360°]`, `O_TR: [180°, 270°]`, `O_BR: [90°, 180°]`).
2. **Connectivity & Midpoint Split:**
   - Connecting the branch pipe via `Midpoint` snap splits the right-edge pipe `(O_TR, O_BR)` into two equal `5.7 ft (1.75 m)` zone pipe segments (`± 0.001 ft / m`) meeting at a visible 3-pipe `Hydraulic Junction` at `(11.4 ft, 5.7 ft)` / `(3.5 m, 1.75 m)`.
   - Placing `Zone no. 1` splits the horizontal supply pipe into one `10.7 ft (3.25 m)` `Mainline` pipe (upstream) and one `10.7 ft (3.25 m)` `Zone` pipe (downstream).
   - No unconnected junction markers appear at the 4 outlets, the control valve, or the water supply.
   - Live status-bar flow readout reaches $4 \times Q_{\text{outlet}}$ against $m = 10\text{ gpm } (40\text{ L/min})$.
3. **Exact Conservation of Flow Across Segments:**
   - Let $q = Q_{\text{outlet}}(28\text{ psi} / 20\text{ m}, 90^\circ)$. Pipe flows must equal (tolerance `± 1e-4 gpm / L/min`):
     - Top pipe `(O_TR -> O_TL)`: $1 q$
     - Bottom pipe `(O_BR -> O_BL)`: $1 q$
     - Upper-right half-pipe `(Midpoint -> O_TR)`: $2 q$
     - Lower-right half-pipe `(Midpoint -> O_BR)`: $2 q$
     - Zone feed pipe `(Valve -> Midpoint)`: $4 q$
     - Mainline pipe `(Water Supply -> Valve)`: $4 q$
4. **Pipe Sizing (`L` vs. `Z` Sub-case):**
   - With `Pipe Type = L`, all 5 zone pipe segments receive `L`-usage (polyethylene) pipe diameters and the mainline pipe receives an `M`-usage diameter.
   - In sub-case `AT-02b` (`Pipe Type = Z`), re-running `Design` reassigns all 5 zone pipe segments to `Z`-usage (PVC) pipe diameters.
5. **Symmetry & `Design Summary` Pressure Tolerances:**
   - By geometric and hydraulic symmetry across $Y = 5.7\text{ ft } (1.75\text{ m})$:
     - $P_{\text{actual}}(O_{\text{TR}}) = P_{\text{actual}}(O_{\text{BR}}) = P_{\max,\text{actual}}$ within `± 0.001 psi (± 0.001 m)`.
     - $P_{\text{actual}}(O_{\text{TL}}) = P_{\text{actual}}(O_{\text{BL}}) = P_{\min,\text{actual}}$ within `± 0.001 psi (± 0.001 m)`.
     - $P_{\max,\text{actual}} > P_{\min,\text{actual}}$ (difference equals friction headloss along one `11.4 ft / 3.5 m` end pipe carrying flow $1 q$).
   - Riser friction loss over `HL Equiv. Length` is included identically at all 4 outlets.
   - `Allowable outlet pressure variation`: **`12.8% ± 0.9%`** (encompassing both `12.8%` and `11.99%` catalog nozzle exponent variants).
   - `Actual outlet pressure variation`: **`0.1%`** (acceptance band: **`0.01% <= Actual Variation <= 0.50%`**, strictly `< Allowable Variation`).
6. **Fitting Selection & BOM Verification:**
   - `BOM` and `Junction BOM` list:
     - `4` x `Garden Spray Sprinkler`, `4` x `10 Garden Nozzle`, `4` x `1/2" x 1/2" Flexible Swing Joint`
     - `1` x `1" (25 mm) Electric Valve`
     - Compatible tee / lateral take-off at the 3-pipe midpoint junction `(11.4 ft, 5.7 ft)`, `90°` elbow/take-off fittings at `O_TR` and `O_BR`, end/elbow connections at `O_TL` and `O_BL`, valve adapters at `Zone no. 1`, and summed pipe lengths matching total network geometry (`11.4 + 5.7 + 5.7 + 11.4 = 34.2 ft [10.5 m]` zone perimeter + `10.7 ft [3.25 m]` zone stub + `10.7 ft [3.25 m]` mainline, plus configured `Extra Allowance %` and `Rounding`).

---

## 4. Test Suite AT-03: Connectivity & Validation Guardrails

### AT-03a: Unconnected Outlet Detection & Marker Clearing
- **Inputs & Actions:** Load completed `AT-02` project. Set `Default Snap Mode` to `Place` (or invoke `Right-click -> Snaps -> Place`) and place a 5th `Garden Spray Sprinkler` at `(5.0 ft, 5.0 ft)` without connecting it to any pipe. Run `Design -> Design`.
- **Expected Output:**
  1. The application warns that an outlet at `(5.0, 5.0)` (`± 0.01`) is unconnected, marks it on the canvas with a red crossed-circle indicator, and prompts to **Cancel** or **Continue**.
  2. Choosing **Continue** completes hydraulic analysis for the 4 connected outlets in `Zone no. 1` while excluding the 5th unconnected outlet from `Total zone flow` (`Total zone flow` remains $4 q$).
  3. Invoking `Design -> Clear Connectivity Marks` removes the red crossed-circle marker from the canvas.

### AT-03b: Unconnected Control Valve Blocks Design
- **Inputs & Actions:** Load `AT-01`, delete the mainline pipe between the `Water Supply` and `Zone no. 1`, and invoke `Design -> Design`.
- **Expected Output:** Design **terminates** before sizing/analysis, reporting the `(X, Y)` coordinates of the unconnected control valve `Zone no. 1` and displaying a visible junction marker showing lack of connection.

### AT-03c: Direct Outlet-to-Water-Supply Connection Rejected
- **Inputs & Actions:** In a new project, place a `Water Supply` at `(0, 0)`, connect a `Pipe` from `(0, 0)` to `(20 ft, 0)`, connect an `Outlet` directly at `(20 ft, 0)` with **no** `Control Valve`, and invoke `Design -> Design`.
- **Expected Output:** `Design` blocks execution with a validation error requiring a `Control Valve` between any `Outlet` and the `Water Supply`.

### AT-03d: Deleting Control Valve Between Mainline and Zone Pipes Blocked
- **Inputs & Actions:** Load completed `AT-01` (where `Zone no. 1` connects upstream to the mainline pipe and downstream to the zone pipe), select `Zone no. 1`, and invoke `Modify -> Delete`.
- **Expected Output:** Deletion is **rejected** with validation message instructing the user to delete either the adjacent mainline pipe or the adjacent zone pipe before deleting the control valve.

### AT-03e: Zone Flow Exceeding Water Supply Capacity Warning
- **Inputs & Actions:** Load `AT-02`, edit `Water Supply` `Flow` via `Modify -> Change` down to `1.0 gpm (3.8 L/min)` (less than $4 q$), and run `Design -> Design`.
- **Expected Output:** `Design` emits a `Water supply flow exceeded` warning logged in `Reports -> View Errors`.

---

## 5. Decision-Driven Acceptance & Regression Tests (`AT-04`)

Derived from the modified decisions recorded in [`DECISIONS.md`](DECISIONS.md):

- **AT-04a (`DEC-05` — Pressure-Compensating `n = 0` & Mixed-Outlet Zones):**
  - A nozzle with `n = 0` uses catalog `[minPressureM, maxPressureM]` as its allowable operating pressure interval; flow stays constant across pressures inside that interval.
  - Editing nominal flow updates zone demand without introducing pressure sensitivity.
  - In a zone mixing outlets with different nominal pressures or tolerances, each outlet is validated against its own limits; no primary outlet's nominal pressure is substituted for the zone; report displays `"mixed limits"` when no common envelope is meaningful and reports the worst normalized deviation relative to each outlet's own target/allowable range.
- **AT-04b (`DEC-07` — Non-Convergence & Deterministic Tie-Breaking):**
  - Pipe sizing returns an explicit non-converged status when unable to converge within the iteration limit (never silently accepting an unconverged state).
  - Given hydraulically equivalent eligible pipe candidates in arbitrary display/sort orders, selection is strictly invariant and ranks by: (1) lowest cost under the active pricing basis, (2) lowest sufficient allowable-pressure class, (3) stable catalog ID.
- **AT-04c (`DEC-08` — Flat-First & Constrained Delaunay/TIN Terrain):**
  - Flat projects (`Z = 0`) execute hydraulic design without requiring terrain contours.
  - Terrain interpolation respects contour segments as constraints and interpolates linearly inside the supported triangulation domain.
  - Nodes outside the supported triangulation domain return **unknown elevation** with an explicit warning (no silent clamping to the nearest elevation).
- **AT-04d (`DEC-12` — Explicit `price_basis` Roll Pricing):**
  - Legacy JSON/catalog records omitting `price_basis` deserialize to `per_length`.
  - When `roll_length > 0`, apply `Extra Allowance %` and required length `Rounding` first, compute whole rolls $\lceil L_2 / R_{\text{roll}} \rceil$, and charge `roll_count × roll_length × per_length_price` for `per_length` basis (or `roll_count × per_roll_price` for `per_roll` basis).
- **AT-04e (`DEC-13` — Storage, Schema Migrations, Referenced Binaries & Nozzle Assemblies):**
  - External catalogs persist in SQLite (`.irrcat`) with stable IDs and `schema_migrations` version tracking; projects persist in deterministic versioned JSON (`.irrproj`).
  - Large binary resources (raster images) remain separate referenced files rather than raw embedded bytes in `.irrproj`.
  - Nozzle assemblies are reopened under **M12 (`AC-M12-NZASM`)**; pipe and wire assemblies remain rejected by validation.
- **AT-04f (`DEC-18` — Keyboard Coordinate Entry & Singleton Water Supply Conversion):**
  - Both geometric and hydraulic point placement accept precise keyboard coordinate entry (`X,Y`).
  - Converting one selected `Point`, `Symbol`, or `Circle` to `Water Supply` succeeds only when no `Water Supply` already exists in the project.

---

## 6. Reopened Release-Blocker & Follow-On Acceptance Tests (`M10-DWG`, `M11`–`M13`)

- **`AC-M10-DWG` (Binary DWG Import/Export — Release Blocker, `REQ-PERS-006`):**
  - Real binary `.dwg` fixtures (including externally converted R2000 files) import semantic geometry (`LINE`, `LWPOLYLINE`, `POLYLINE_2D`/`3D`, `CIRCLE`, `ARC`, `ELLIPSE`, `POINT`, `TEXT`, `MTEXT`, `INSERT`), coordinates, layers, colors, text heights/rotations, units, and contour/spot-height elevations.
  - Unsupported Model Space entities (e.g., `3DFACE`, `SOLID`, `SPLINE`, `HATCH`) are reported **individually** as `Warning` diagnostics containing the entity type name and handle without aborting import of supported entities.
  - Export to binary `.dwg` (R2000) writes a valid binary DWG file (`AC1015`) containing visible geometric primitives, contours, spot heights, irrigation areas, hydraulic pipes/nodes/wetted arcs, and electrical wires/nodes, and semantically round-trips through re-import.
  - ASCII `.mif`/`.mid` export writes a valid MapInfo Interchange file that round-trips through `importMif`.
- **`AC-M11-ARITH` (Arithmetic Label Expressions — Reopened `DEC-13`):**
  - Supports `#KEYWORD+[number]#`, `#KEYWORD-[number]#`, `#KEYWORD+[number];step#`, and `#KEYWORD-[number];step#` in the active display unit before `;step` rounding.
  - Preserves literal tokens unchanged for unknown/missing keywords, non-numeric keywords (e.g., `NAME`, `DESC`, `USER*`), or malformed numbers/steps.
  - Formatting is deterministic across repeated evaluations (no general expression evaluator).
- **`AC-M12-NZASM` (Nozzle Assemblies — Reopened `DEC-13`):**
  - Permits `CatalogGroup::Nozzles` assemblies using stable catalog IDs while continuing to reject `Pipes` and `Wires` assemblies.
  - Rejects empty nozzle assemblies, non-positive member quantities, and recursive assembly cycles (self-cycle and mutual cycle).
  - Verifies BOM expansion (`Y`/`A`/`X`), `Wholesale`/`Retail`/`Multiplier` pricing, hydraulic lookup, deterministic `.irrproj` save/load, and label formatting.
- **`AC-M13-DRIP` (Integral-Emitter Landscape Driplines/Tapes — Reopened `DEC-01`):**
  - Full requirements-to-tests matrix and acceptance cases `AC-M13-01`–`AC-M13-06` defined in [`docs/M13_TAPE_MATRIX.md`](M13_TAPE_MATRIX.md).
  - Automated tests: `tests/core/test_tapes_m13.cpp` and `tests/acceptance/test_tapes_m13_acceptance.cpp`. *(Discrete emitters are NOT substituted for tapes.)*

---

## 7. Reference-Output Verification Blockers (`REF-VER-01`–`REF-VER-06`)

Per the remediation audit rules, `REF-VER-01`–`REF-VER-06` are **explicit release verification blockers** tracked with stored inputs, analytical/reference comparisons, tolerances, and manual worksheets in `testdata/ref_ver/ref_ver_cases.json`, `tests/acceptance/test_ref_ver_verification.cpp`, and `docs/audit/REF_VER_WORKSHEET.md`. Items lacking original reference software outputs remain strictly **`NOT_VERIFIED`** (never marked verified by formula inspection or self-generated outputs):

- `REF-VER-01` (`DEC-02`): SI Hazen-Williams prefactor `10.674`/exponents and 3D pipe length. *(Status: `NOT_VERIFIED` — awaiting reference software run.)*
- `REF-VER-02` (`DEC-03`): Single-outlet intensity = flow / wetted sector area. *(Status: `NOT_VERIFIED` — awaiting reference software run.)*
- `REF-VER-03` (`DEC-04`): Unweighted least-squares valve pressure over unregulated outlets, excluding PRV branches. *(Status: `NOT_VERIFIED` — awaiting reference software run.)*
- `REF-VER-04` (`DEC-06`): Smooth-pipe Hazen-Williams `C` interpolation table for riser equivalent length. *(Updated to verbatim 15-row `FQHelp` Appendix C §6.4 table: `13 mm -> 137.2` .. `300 mm -> 150.0`; end-to-end riser loss parity still `NOT_VERIFIED` until reference software run.)*
- `REF-VER-05` (`DEC-07`): Default `DesignParameters` updated to `FQHelp` Fig 5-117/5-119 values (`maxZonePipeVelocityMs = 2.0`, `maxMainlinePipeVelocityMs = 1.5`, `maxVelocityIterations = 1000`, `mainlineAnalysisFactor = 0.001`).
- `REF-VER-06` (`DEC-09`): **`DOCUMENT_VERIFIED`** — `FQHelp` §2.4.9 & §6.12.3 `DES 602` (lines 27594–27600): insufficient upstream pressure emits `DES 602` warning and leaves pressures throughout the zone unadjusted.
- **`REF-VAR-01` (`DEC-05` — `DOCUMENT_VERIFIED`):** Tutorial screenshots (`Fig 4-2` `page_0016_fig_01.png`: `18.70%`, `Fig 4-10` `page_0023_fig_01.png`: `11.99%`, lines 2017–2019 & 2191–2193) establish **`Outlet Variation % = (Max - Min) / Max × 100`** (`0.0` for uniform zero/invalid/non-finite). Implemented in `computeOutletVariationPct` / `hydraulic_engine.cpp`; `AT-01` allowable variation with `±3.8%` flow tolerance / `n = 0.5` is `14.11%`.
