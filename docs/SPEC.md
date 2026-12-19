# Functional & Technical Specification

## 1. Purpose, Conventions & Scope Overview

### 1.1 Purpose
This specification defines the functional, domain, algorithmic, persistence, and validation requirements for **the application**: a standalone desktop software system for designing, sizing, analyzing, costing, and plotting turf and landscape pressurized-irrigation networks.

### 1.2 Notation & Uncertainty Convention
- Throughout this document, the software system is referred to exclusively as **the application**.
- Dual measurement examples follow the convention `US Customary (Metric)`, e.g., `30 psi (21 m)`.
- Any provisional numerical or behavioral hypothesis awaiting external reference-output comparison is explicitly marked **`UNVERIFIED_AGAINST_REFERENCE`** and linked to its closed decision record in [`DECISIONS.md`](DECISIONS.md). All 18 baseline open questions are **CLOSED**; see [`OPEN_QUESTIONS.md`](OPEN_QUESTIONS.md).
- Every normative requirement carries a stable identifier (`REQ-*`) for verification and traceability.

### 1.3 System Summary
The application combines:
1. A **2D scaled CAD plan workspace** with optional 3D terrain elevation data (contours and spot heights), layers, snaps, raster underlays, and CAD/GIS vector import/export.
2. A **component catalog and editor** storing hydraulic performance curves, connection metadata, visual symbols/styles, assemblies, and wholesale/retail/multiplier pricing.
3. A **topological hydraulic network model** partitioning a single water supply and upstream mainline network from up to 36 downstream control-valve zones containing lateral/submain pipes, discrete outlets (sprinklers, emitters, demand points), risers, pumps, and inline/online hydraulic accessories.
4. A **single-pass hydraulic design engine** that verifies connectivity, computes zone run times from irrigated areas (or user input), interpolates node elevations, sizes computer-selected pipes by maximum flow velocity, solves nominal-flow pipe networks for each zone and sequentially operated valve on the mainline, checks component operating envelopes, and back-calculates actual open-valve outlet pressures from available supply head.
5. A **rule-based automatic fitting selector and costing engine** that resolves 1- to 4-port junctions into minimum-cost compatible catalog fittings/assemblies and produces Bills of Materials (BOMs), hydraulic reports, automatic plan labels, and scaled plot layouts.

---

## 2. Domain Model & Entities

### 2.1 Workspace, Coordinates, Units & Layers

- **REQ-DOM-001 (Coordinate Space):** The application shall represent plan geometry in a 2D Cartesian world coordinate system `(X, Y)` with optional interpolated elevation `Z` at hydraulic point nodes and junctions. An optional `User Origin (X0, Y0)` offset (`Enable User Origin`) shall shift displayed and reported coordinates without altering internal world coordinates used for CAD/GIS round-tripping.
- **REQ-DOM-002 (Units System):** The application shall provide one-click `[US]` and `[Metric]` unit presets as well as independent per-quantity display/entry unit selection (distance, diameter, pressure/head, flow, velocity, area, volume, precipitation intensity, paper dimensions, imported CAD base unit) and configurable status-bar decimal precision. Unit selections shall synchronize between the design workspace and the component catalog editor.
  - Supported pressure units shall include at minimum: `m`, `ft`, `kPa`, `kg/cm²`, `psi`, `atm`, `bar`.
  - Supported flow units shall include at minimum: `L/s`, `L/min`, `L/h`, `m³/h`, `US gpm`, `US gph`, `Imperial gpm`, `Imperial gph`.
  - Supported radius/length units shall include at minimum: `m`, `mm`, `ft`, `in`.
  - Internal canonical storage and calculation units shall be **SI** across domain, catalog, and solver engines; convert only at UI and import/export boundaries ([`DEC-13`](DECISIONS.md#dec-13-oq-13)).
- **REQ-DOM-003 (Layer Architecture):** Every canvas entity shall belong to a layer. Placing an entity with `<DEFAULT>` layer routing shall automatically assign it to one of 16 built-in system layers (unless overridden by a group-level current-layer setting for `Drawing`, `Hydraulic`, `Electrical`, or `Elevation`):
  1. `ANNOTATIONS` (automatic labels and pipe-reduction symbols)
  2. `TEMPORARY` (reserved system layer)
  3. `TEXT`
  4. `DRAWING_SYMBOLS`
  5. `DRAWING` (geometric primitives and dimensions)
  6. `ELEVATIONS` (contours and spot heights)
  7. `OUTLETS`
  8. `CONTROL_VALVES`
  9. `PIPES`
  10. `SPRAYLINES` (legacy reserved layer)
  11. `JUNCTIONS`
  12. `IRRIGATION_AREAS`
  13. `MISC_HYDRAULIC` (water supplies, pumps, miscellaneous hydraulic items)
  14. `ELECTRICAL`
  15. `OUTLET_WETTED_RADII`
  16. `PLOT_TEMPLATE`
- **REQ-DOM-004 (Layer Properties, Groups & Views):**
  - Built-in layers cannot be deleted; user-created layers may be added, renamed, and deleted only when empty (`0` entities).
  - Each layer shall have `Name`, `Show` (visibility), `Print` (printable only when both `Show` and `Print` are enabled), `Color`, `Line Type`, and `Line Width`.
  - The application shall support named **Layer Groups** (visibility presets savable as global defaults) and named **Views** (saved zoom/pan extents, optionally auto-synced to same-named Layer Groups).

---

### 2.2 Component Catalog Model

- **REQ-DOM-010 (Catalog Architecture):** Component definitions shall be managed in an external **SQLite** component catalog database (`.irrcat`) with stable IDs and schema migrations ([`DEC-13`](DECISIONS.md#dec-13-oq-13)) and mirrored (for used items only) inside each saved project file's embedded catalog snapshot.
- **REQ-DOM-011 (Common Component Properties):** Every catalog item across all component groups shall possess:
  - `Description`: Required string, max 40 characters (primary human-readable identifier in dialogs, legends, and BOMs).
  - `Warehouse Code`: Optional string, max 32 characters (used with `Description` for duplicate detection during catalog merges).
  - `Supplier Code`: Required 4-character code referencing an entry in the Supplier Code Multipliers table.
  - `Label`: Short text string substituted for the `#LABEL#` plan-label keyword.
  - `Usage Code`: Availability and reporting flag:
    - Standard items: `Y` (enabled), `N` or blank (disabled).
    - Pipes: `L` (lateral/zone group 1, typically polyethylene), `Z` (zone/submain group 2, typically PVC), `M` (mainline upstream of control valves), any combination (`LM`, `LZ`, `ZM`, `LZM`), or blank (disabled).
    - Assemblies: `Y` (enabled; explode into constituent parts in BOMs), `A` (enabled; list as single assembly line item), `X` (enabled; list as single assembly line item plus constituent breakdown at end of report), `N` or blank (disabled).
  - `Wholesale Cost`: Numeric currency value ($\ge 0$).
  - `Retail Price`: Numeric currency value ($\ge 0$).
  - `Sort Order`: Numeric priority field (default `10000`; lower numbers sort first, followed by group-specific default sort keys).
  - Visual attributes (catalog-locked; editable in the Catalog Editor rather than per-instance geometric properties):
    - Linear hydraulic/electrical items (`Pipes`, `Wires`): `Plotting Color` and `Plotting Line Type` (from 50 standard line styles).
    - Point hydraulic/electrical items: `Plotting Symbol`, `Symbol Size` (`1` to `9`, where `5` equals the project's `Base Database Symbol Size`), `Plotting Color`, and `Use Symbol Colors` (multi-color override flag).
- **REQ-DOM-012 (Connection Code Tuple & Mating Rule):** Pipe-to-fitting and fitting-to-component ports shall be described by a 3-part connection tuple `(Matching Code, Gender, Connection Type)` plus `Nominal Diameter`:
  - `Matching Code`: Up to 4 characters (e.g., `LDP`, `PVC`, `COMP`, `NPT`, `FLA`, `BSP`), or `NONE` on `Outlets` and `Outlet Connectors` to suppress automatic fitting selection at that port.
  - `Gender`: `M` (Male) or `F` (Female).
  - `Connection Type` (joint style): Single-character or short code (e.g., `S` = Slip/solvent-weld, `T` = Threaded, `B` = Barbed or Bolted, `F` = Flanged).
  - **Compatibility Rule:** Two ports mate directly if and only if their `Nominal Diameters` are equal, their `Matching Codes` are equal (with pipe material mapped via the `Pipe Fitting Matching Table`), their `Connection Types` are equal, and their `Genders` are opposite (`M` $\leftrightarrow$ `F`). Connection codes are stored as structured attributes (`matching_code`, `gender`, `connection_type`, `nominal_diameter_mm`), with `gender = none` and `connection_type = ""` when `matching_code = NONE` ([`DEC-13`](DECISIONS.md#dec-13-oq-13)).
- **REQ-DOM-013 (Assemblies):**
  - Assemblies shall be supported in all catalog component groups **except `Pipes`, `Tapes`, and `Wires`** (nozzle assemblies were reopened and implemented under **Milestone 12** per amended [`DEC-13`](DECISIONS.md#dec-13-oq-13); tape assemblies are prohibited under `REQ-DOM-050`).
  - An assembly exposes the outer hydraulic/connection schema of its host group while holding an ordered list of `(Component Reference, Quantity)` pairs drawn from any catalog group (including `Pipes`, where `Quantity = 1` represents 1 unit of length, and `Miscellaneous`).
  - Assemblies may nest other assemblies, **must contain at least one member item**, **must not reference themselves (no cycles)**, and **Outlet assemblies may contain at most one Outlet item** (and cannot nest another Outlet assembly).
  - Assembly `Wholesale Cost` and `Retail Price` are automatically calculated as the quantity-weighted sum of constituent prices.
  - Automatic fitting selection evaluates only the assembly's outer port definitions, without checking internal part-to-part mating.
- **REQ-DOM-014 (Pipe Fitting Matching Table):** Each catalog/project shall maintain a `Pipe Fitting Matching Table` (up to all defined 4-char `Pipe Types`) containing:
  - `Pipe Type` ($\le 4$ chars; cannot be deleted while referenced by catalog items)
  - `Connection Gender` (`M` or `F`; socketed pipes are modeled uniformly with one gender)
  - `Connection Type` (1-char joint code)
  - `Fitting Type` ($\le 4$-char matching code)
  - `Maximum Angle` (degrees of allowable joint/pipe deflection without requiring an elbow fitting)
  - `Extra Allowance` (% length added to raw pipe takeoff in BOMs)
  - `Rounding` (length increment to which pipe totals are rounded up in BOMs)
  - `Roll / Length` (length per roll or stick; `0` reports linear footage/meterage, `> 0` reports roll/stick counts)
- **REQ-DOM-015 (Supplier Code Multipliers Table):** The application shall support up to **260** 4-character `Supplier Codes`, each defining:
  - `Description`, `Supplier Code` (4 chars), `Base Price` (`Wholesale` or `Retail`), and four multipliers `Multiplier A, B, C, D` (each in `[0.0001, 9.9999]`, with `Multiplier A` always enabled and `B, C, D` individually toggleable).

#### Catalog Component Group Schemas

- **REQ-DOM-016 (Pipes Group):** `Pipe Type`, `Nominal Diameter` (for fitting matching), `Actual Diameter` (`> 0`, internal diameter for friction/velocity calculations), `Pipe Roughness` (`> 0`, Hazen-Williams $C$ factor), `Allowable Pressure` (maximum working pressure rating), `Price Basis` (`per_length` or `per_roll`; legacy records with unknown or omitted basis default to `per_length` per [`DEC-12`](DECISIONS.md#dec-12-oq-12)). Default sort: `Sort Order, Pipe Type, Nominal Diameter, Allowable Pressure, Description` (display ordering only; must not affect engineering pipe sizing selection per [`DEC-07`](DECISIONS.md#dec-07-oq-07)).
- **REQ-DOM-017 (Valves Group — Control Valves):** `Inlet Connection Code`, `Outlet Connection Code`, `Inlet Diameter`, `Outlet Diameter`, Headloss `Constant` ($K$), Headloss `Index` ($n$), Headloss `Intercept` ($C$, startup/cracking head), `Minimum Flow`, `Maximum Flow`.
- **REQ-DOM-018 (Other Hydraulics Group — Misc. Hydraulic Items):** `Inlet Connection Code`, `Outlet Connection Code` (must be blank for 1-port on-line items such as air release valves), `Inlet Diameter`, `Outlet Diameter` (must be `0` for on-line items), Headloss `Constant` ($K$), `Index` ($n$), `Intercept` ($C$), `Fitting Type` (`PRV` for Pressure-Reducing Valves, blank otherwise), `Minimum Flow`, `Maximum Flow`.
- **REQ-DOM-019 (Pumps Group):** `Inlet Connection Code`, `Outlet Connection Code`, `Inlet Diameter`, `Outlet Diameter`, Quadratic Head-Flow Curve Factors `A`, `B`, `C`, `Minimum Flow`, `Maximum Flow`.
- **REQ-DOM-020 (Outlets & Demand Points Group):**
  - `Inlet Connection Code` (may use `NONE`), `Inlet Diameter`, `Arc Type` $\in \{\text{Fixed}, \text{Variable}, \text{Matched}, \text{Demand Point}\}$.
  - For `Fixed`, `Variable`, and `Matched` outlets: links to 1 or more `Nozzle` records; stores `Default Nozzle` referenced by stable unique catalog ID rather than description prefix ([`DEC-16`](DECISIONS.md#dec-16-oq-16)), `Default Pressure`, `Default Watering Arc` (`0°–360°`), `Flow Tolerance % Above`, `Flow Tolerance % Below`.
  - For `Demand Point` outlets: links to **no** nozzles; stores `Default Pressure`, `Default Flow`, `Pressure Tolerance % Above`, `Pressure Tolerance % Below`.
- **REQ-DOM-021 (Nozzles Group):** `COV` (coefficient of manufacturing variation, dimensionless decimal), `Radius Equation A` ($K_r$), `Radius Equation B` ($n_r$), `Arc` (`0°–360°`; must be `360°` when linked to a `Matched` outlet), `Flow Constant` ($K$), `Flow Index` ($n$; `0` for pressure-compensating constant-flow fit), `Minimum Pressure` (manufacturer recommended min), `Maximum Pressure` (manufacturer recommended max).
- **REQ-DOM-022 (Outlet Connectors / Risers Group):** `Inlet Connection Code`, `Outlet Connection Code` (may use `NONE`), `Inlet Diameter`, `Outlet Diameter`, `Height Above Ground` (`0` for flush pop-ups, `> 0` for elevated risers, `< 0` for subsurface installation), `Equiv. Length Diameter` (reference smooth pipe ID), `HL Equiv. Length` (equivalent length for friction loss only, excluding static elevation head).
- **REQ-DOM-023 (Fitting Groups):**
  1. `Lateral Take Offs (LTOs)`: `Major Pipe Type` (single Pipe Type code), `Minor Connection Code`, `Min Submain Diameter` (minimum run pipe diameter pierceable/fittable), `Lateral Diameter` (branch nominal diameter).
  2. `Couplers & End Caps`: `Major Connection Code`, `Minor Connection Code` (blank for End Caps), `Major Diameter`, `Minor Diameter` (`0` for End Caps).
  3. `Elbows / Bends`: `Major Connection Code`, `Minor Connection Code`, `Major Diameter`, `Bend Angle` (degrees), `Minor Diameter`.
  4. `Tees`: `Major Connection Code` (straight-through run ports), `Minor Connection Code` (branch port), `Major Diameter` (straight run), `Minor Diameter` (branch, whether smaller, equal, or larger than run).
  5. `Crosses`: `Major Connection Code`, `Minor Connection Code`, `Major Diameter`, `Minor Diameter` (`Major` ports form the opposite primary through-axis; `Minor` ports form the opposite perpendicular cross-axis per [`DEC-17`](DECISIONS.md#dec-17-oq-17)).
- **REQ-DOM-024 (Electrical & Miscellaneous Takeoff Groups — Non-Analytical):**
  - Stored for drawing placement, legends, labeling, and BOM/costing takeoff only (zero electrical calculations):
    1. `Wires`: `Wire Type` ($\le 3$ chars), `Nominal Size`, `Resistance`, `Voltage Rating`.
    2. `Controllers`: `Number of Stations`.
    3. `Lights`: `Rating` (W), `Nominal Voltage` (V), `Volt Tolerance % Above`, `Volt Tolerance % Below`.
    4. `Other Electrics`: `Rating` (W), `Voltage` (V).
    5. `Miscellaneous`: `Size / Diameter 1`, `Size / Diameter 2` (non-canvas items included via Assemblies or manual junction fitting edits).

---

### 2.3 Design Canvas Entities & Properties

Every canvas entity has an internal `UID`, `Layer`, and optional free-form/XML-tagged `User Attributes` string (on hydraulic/electrical entities).

#### Hydraulic Entities
- **REQ-DOM-030 (Water Supply):** Singleton point entity representing the system water source.
  - Properties: `Name` (auto-numbered default, e.g., `Water Supply No 1`), `Head` (mandatory dynamic working pressure/head available at design flow; negative for static water depth below ground in a pumped well; small positive e.g. `0.1` rather than `0` for zero-head surface water), `Static Head` (recorded for reports only), `Flow` (mandatory maximum available supply flow rate), `Symbol Name`, `Symbol Size` (`0–9`), `Color`, `Orientation` (degrees), `User Attributes`.
- **REQ-DOM-031 (Pipe):** 2-node straight hydraulic line segment connecting two point hydraulic items/junctions.
  - Properties: `Catalog Pipe Item` (or `Computer Selected` placeholder prior to sizing), `Computer Sized` (boolean: when `true`, diameter is selected/reselected on every `Design` run; when `false`, fixed diameter is preserved for hydraulic analysis), `Permanent Junctions` (boolean), `Line Width`, `Layer`, `User Attributes`.
  - Derived network role: `Mainline` if upstream of all Control Valves; `Zone` if downstream of a Control Valve.
  - Derived hydraulic state (after `Design`): `Flow`, `Velocity`, `Headloss`, `Start Pressure`, `End Pressure`, `Elevation Change`, `2D Length`, `3D Length`.
- **REQ-DOM-032 (Control Valve & Zone):** Point entity partitioning `Mainline` (upstream) from `Zone` (downstream). Placing a Control Valve defines a Zone encompassing the valve and all downstream connected zone pipes, accessories, and outlets.
  - Properties: `Catalog Valve Item` (always user-selected; never auto-sized), `Zone Name` (mandatory unique string per valve; auto-numbered), `Downstream Pipe Type` (`L` or `Z`, controlling which catalog pipe usage group is eligible when velocity-sizing downstream zone pipes), `Orientation`, `Selected Fittings` list, `User Attributes`.
- **REQ-DOM-033 (Outlet & Wetted Radius):** Point discharge entity within a Zone.
  - Properties: `Catalog Outlet Item`, `Linked Nozzle` (if non-Demand Point), target `Pressure`, `Flow`, `Arc` (`0°–360°`, locked for `Fixed`, editable for `Variable`/`Matched`), `Radius` (wetted throw radius), `Intensity` (single-head application rate), `Demand Point Symbol` (single character, if Demand Point), optional `Riser` (`Catalog Outlet Connector`), `Orientation`, `Selected Fittings` list, `User Attributes`.
  - Companion `Wetted Radius` entity (on `OUTLET_WETTED_RADII` layer when `Create Wetted Radii` is enabled): circular or sector arc characterized by `Radius`, `Start Angle` (`0°–360°` CCW from positive X-axis / East), and `Included Angle` (`Arc`).
- **REQ-DOM-034 (Pump):** Inline 2-port point entity boosting head according to its catalog `H-Q` curve.
  - Properties: `Catalog Pump Item`, `Orientation`, `Selected Fittings` list, `User Attributes`.
- **REQ-DOM-035 (Misc. Hydraulic Item):** 2-port inline (or 1-port online) accessory entity.
  - Properties: `Catalog Other Hydraulics Item`, `Target Downstream Pressure` (editable **only** when catalog item `Fitting Type = PRV`), `Orientation`, `Selected Fittings` list, `User Attributes`.
- **REQ-DOM-036 (Hydraulic Junction):** Implicit or explicit node joining 1 to 4 pipe endpoints where no other point hydraulic entity is present.
  - Properties: `Permanent` (boolean: if `false`, collinear 2-pipe junctions on a straight run of identical pipe are removed automatically during `Design` and `Fitting Selection`; if `true`, preserved to force an elevation sample point or pipe-diameter transition), `Symbol Name`, `Symbol Size`, `Color`, `Orientation`, `Selected Fittings` list.
  - **Visibility Invariant:** Junction symbols appear **only** at pipe-to-pipe nodes and unconnected pipe ends. Connecting a point hydraulic item (`Water Supply`, `Control Valve`, `Outlet`, `Pump`, `Misc. Hydraulic`) to a pipe endpoint replaces/hides the junction symbol; deleting that point item restores a junction node.
- **REQ-DOM-037 (Irrigation Area):** Closed polygon (`3` to `91` vertices, non-self-intersecting) serving two independent functions: (a) automatic inward alignment of enclosed part-circle sprinkler arcs, and (b) water-requirement & zone run-time calculation.
  - Properties: `Name` (auto-numbered), `Set Arc Orientation Using Area` (boolean: retroactively aligns already-placed enclosed outlets on dialog confirmation; newly placed outlets inside an existing Area align automatically regardless), `Max. Intensity` (maximum allowable mean precipitation rate), `Required Quantity of Water` (mode: `Depth` or `Volume`, plus numeric value), `Layer`, `Color`, `Line Type`, `Line Width`.
- **REQ-DOM-038 (Transient Layout Macros — Non-Persistent Entities):**
  1. `Sprayline` placement macro: Takes Pipe properties, Outlet/Nozzle/Riser properties, `Outlet Spacing`, `Offset` from start, and `Fixed Spacing` flag; immediately decomposes upon placement into discrete `Pipe` segments, `Outlet` entities, and `Wetted Radius` arcs.
  2. `Autohead` placement macro: Takes a representative Outlet/Nozzle/Riser and a user-drawn closed polygon boundary; populates discrete `Outlet` entities inside the polygon attempting to match precipitation rate within configured spacing overlap limits (`Autohead Spacing Limits %`, default `40%` min to `60%` max, where `50%` = head-to-head).

#### Elevation, Electrical & CAD Presentation Entities
- **REQ-DOM-039 (Elevation Entities):** `Contour` (multi-segment polyline with scalar `Height`) and `Spot Height` (point marker `+` with scalar `Height`), placed on `ELEVATIONS` by default.
- **REQ-DOM-040 (Electrical Entities):** `Wire` (2-node line segment), `Controller`, `Light`, `Misc. Electrical`, and `Electrical Junction` (2 to 4 connections; `Permanent` flag has no operational effect). Used strictly for plan drafting and BOM/costing takeoff.
- **REQ-DOM-041 (Geometric, Annotation & Plot Entities):**
  - Primitives: `Point`, `Single Line`, `Double Line` (`Left Offset`, `Right Offset`, `Solid Fill`), `Continuous Line` / `Polyline`, `Rectangle` (`2-Point`, `3-Point`), `Polygon` (`Center` inscribed/circumscribed, `Side`, `Irregular`), `Circle` (`3-Point`, `Diameter`, `Center-Radius`), `Ellipse`, `Bezier Curve` (`Single`, `Continuous`), `Spline Curve`, `Arc` (`Start-Mid-End`, `Center-Start-End`, `Elliptical`), `Hatch` (`Pattern`, `Scale`, `Angle`, `Show Boundary`), `Fill` (solid color).
  - Annotations: Associative `Dimensions` (`Linear`, `Angular`, `Radial`, `Diameter`, `Ordinate`, `Leader`, `Datum`), `Symbol` (reusable vector symbol block, `Width`, `Height`, `Orientation`, `Maintain Shape`, `Dynamically Size`, `Use Placement Color`), `Text` (font, world height, orientation, justification, character/line spacing, `[Load ASCII]`, `[Paste]`), `Automatic Labels` (`#KEYWORD#`-driven dynamic text with optional background fill/border), `Pipe Reduction` symbols, `Zone Pressure Limit` min/max markers, `Raster Image` (kept as a separate referenced relative/absolute file rather than embedding raw bytes in project JSON per [`DEC-13`](DECISIONS.md#dec-13-oq-13); scale, rotation, flip, border/image display toggles).
  - Plotting: `Plot Layout` instance generated from a `Plot Template` containing an `Active Area` rectangle, static graphics/title block, `#KEYWORD#` text placeholders (see Section 6.3), masking `Fills`, and auto-populated `Legends` (`Pipe`, `Symbol`, or `Combined`).

---

## 3. Commands & User Interface Requirements

### 3.1 Workspace Controls, Placement Aids & Snaps
- **REQ-CMD-001 (Viewport & Mouse Controls):**
  - Left-click places points or selects objects (click-move-click, not press-and-drag, for lines, pipes, zoom windows, selection windows, and image frames).
  - Right-click opens context menus tailored to `Drawing`, `Hydraulic`, or `Selection` state (`Done`, `Restart`, `Close`, `Undo Vertex`, `Snaps`, `Running Snaps`, `Zooms`, `Default Name`, `Object Info`, `Layers`, `Modify`).
  - Zoom/Pan commands: `Redraw` (`<Esc>` aborts long redraw), `Zoom All` (visible layers), `Zoom In`, `Zoom Out`, `Zoom Previous`, `Zoom Window`, `Zoom Selected`, `Pan`, `Dynamic Pan` (middle-mouse drag), `Goto Coords` (`<Ctrl>+G`, supporting dual-field `<Ctrl>+V` coordinate paste), and floating `Bird's Eye View`.
  - Configurable mouse-wheel bindings (`Wheel`, `Shift+Wheel`, `Ctrl+Wheel`) for `Zoom` (`1 < Zoom Factor < 10`), `Vertical Scroll`, and `Horizontal Scroll` with per-action `Reverse` toggles.
- **REQ-CMD-002 (Direct Keyboard Entry & Measurement):**
  - Precise keyboard coordinate entry shall be supported for both **geometric drawing tools and hydraulic point placement** ([`DEC-18`](DECISIONS.md#dec-18-oq-18)), typing numbers into the status bar followed by `<Enter>` to place points by `Distance` (`L`), polar `Distance,<Angle` (`L,<A`), or absolute world `Coordinates` (`X,Y`).
  - Pressing `<F9>` in `Select Object` or `Drawing` modes zeroes the status-bar relative distance (`d=0`) and angle (`a=`) counter at the cursor position.
- **REQ-CMD-003 (Ortho, Grid & Circular Cursor):**
  - `Ortho Mode` constrains segments to orthogonal axes rotated by configurable `Ortho Angle` (works for both geometric and hydraulic tools; holding `<Ctrl>` temporarily inverts `Ortho Mode`).
  - `Grid` configures `X/Y Spacing`, `Origin (X, Y)`, and `Display Grid Points`.
  - `Circular Cursor` draws a guide circle of user-specified world `Radius` around the crosshairs (works for geometric and hydraulic tools; auto-disabled while `Snap to Grid` is active).
- **REQ-CMD-004 (Snaps & Hydraulic Connection Tolerance):**
  - Three `Default Snap Modes` (cycled via Status Bar Snap Panel or `<Ctrl>+<Shift>+S`):
    1. `Connect` (default): automatically connects hydraulic/electrical items within effective snap tolerance.
    2. `Place`: places items without connecting.
    3. `Snap to Grid`: locks cursor strictly to grid intersections.
  - One-shot `Place` snap (`Right-click -> Snaps -> Place`) temporarily suppresses connection for the next single click while in `Connect` mode.
  - Eleven geometric snaps (usable one-shot or persistently via `Running Snaps`, temporarily suppressed while holding `<Alt>`): `Midpoint`, `Endpoint`, `Perpendicular` (snap or pre-click constraint), `Percent` (supports `<0` and `>100` extensions), `Object`, `Intersection`, `Tangent` (snap or pre-click constraint), `Closest`, `Center`, `Quadrant`, `Parallel`.
  - Effective connection/snap radius converts screen `Snap Tolerance` (in paper `in` or `mm`) to world distance at current zoom and clamps it to `[Min Tolerance, Max Tolerance]` (in world `ft` or `m`).
- **REQ-CMD-005 (Status Bar Panels):**
  - Live prompt/coordinate readout (`X, Y`, `d=`, `a=`), plus live cumulative connected zone flow vs. water supply maximum flow (`f=<zone_flow> m=<supply_max_flow>`) while connecting outlets to a network with an existing Water Supply.
  - Right-clickable `Info Panel` (`<Ctrl>+<Shift>+I`): displays `UID`, `Connections`, `Selected Item Count`, `Cumulative Length`, `Elevation and Depth`, `Cumulative Area`, `Cumulative Nominal Flow`, and `Select Connected` (`<Ctrl>+<Shift>+C`).
  - `Snap Panel` (`<Ctrl>+<Shift>+S`) and `Selection Filter Panel` (`<Ctrl>+<Shift>+F`, highlighted red when active).

### 3.2 Selection, Modification & Conversion Commands
- **REQ-CMD-010 (Selection & Filtering):**
  - Modes: `Select Object` (`Single Select` vs `Multi Select`; `<Shift>`+click adds/toggles; `<Ctrl>`+click opens overlapping-object disambiguation list; double- `<Esc>` clears selection and returns to `Select Object`), `Clear Selection`, `Invert Selection`, `Select Window` (strictly inside), `Select Crossing` (inside or intersecting), `Select Lasso`, `Select Last Object`, `Select Adjoining` (chained shared endpoints), `Select Connected` (entire hydraulically connected component), `Select Screen`, `Select All`.
  - `Selection Filter`: single-criterion AND filter across `Layer`, `Color`, `Line Type`, `Line Width`, `Entity Type`, and `Group` (`Drawing`, `Hydraulic`, `Electrical`).
- **REQ-CMD-011 (Modification Commands):**
  - `Delete`, `Edit -> Undelete`, and command-pattern multi-step **`Undo`/`Redo`** across both the plan workspace and the Catalog Editor ([`DEC-15`](DECISIONS.md#dec-15-oq-15)).
  - `Change` (or double-click item): edits single entity properties and `[Show Fittings]` override list. When multiple hydraulic entities are selected, `Change` hides catalog component/size selectors.
  - `Change Type` & `Delete Type`: operates on the current selection set by picking a template entity, specifying new values (for `Change Type`), and checking property predicates in a two-column `Match / Change` dialog (including `All Fittings`, `Exact Errors`, and `Bend Angle Range` predicates for batch fitting fixes).
  - `Move`: topology-preserving rubberband move for hydraulic nodes (stretches attached pipes) and pipes (moves endpoint hydraulic nodes).
  - `Move Point`: edits single vertex of geometric polygons/lines/areas (disallowed on hydraulic pipe endpoints).
  - `Copy`: `Linear`, `Radial` (suppresses duplicate overlapping final copy when `Span Angle = 360°`), `Array`, `Multiple` (required for connected hydraulic subgraphs; `Linear`/`Radial`/`Array`/`Offset` reject connected hydraulic objects), `Mirror`, `Offset` (`<Shift>`+click repeats last copy without dialog).
  - `Rotate` (point hydraulic symbols pivot about center; rotating wetted radius rotates spray orientation), `Z-Order` (`Move to Front` / `Move to Back`), `Scale Image` (2-point known-distance calibration).
  - Geometric-only editing tools (explicitly disallowed on hydraulic entities): `Explode`, `Resize`, `Break`, `Trim`, `Extend`.
- **REQ-CMD-012 (Entity Conversion & Utility Tools):**
  - General geometric-to-hydraulic entity conversion is **deferred** until core creation workflows are complete ([`DEC-18`](DECISIONS.md#dec-18-oq-18)). Once enabled:
    - `Point, Symbol, Circle` $\rightarrow$ **replaces** with `Control Valve`, `Outlet`, `Misc. Hydraulic`, `Pump`, `Light`, `Controller`, `Misc. Electrical`; conversion of a single selected `Point`, `Symbol`, or `Circle` to the singleton `Water Supply` is permitted **only when no `Water Supply` already exists** ([`DEC-18`](DECISIONS.md#dec-18-oq-18)).
    - `Line, Polyline` $\rightarrow$ **replaces** with `Pipe`, `Sprayline`, `Wire` (lines should be converted to pipes before symbols are converted to point hydraulic items so point items auto-connect).
    - `Rectangle, Polyline, Polygon, Bezier, Spline` (single closed selection) $\rightarrow$ **copies** into `Irrigation Area` (preserving source geometry).
  - `Tools -> Convert to Elevations`: converts lines/polylines/curves (auto-chaining connected segments) to `Contours` and points/symbols to `Spot Heights`.
  - `Tools -> Connect Outlets`: automatically inserts lateral stub pipes (either `Match nearest pipe` or user-specified pipe properties) from unconnected outlets to the nearest pipe within `Maximum length of connecting pipe` (or snaps directly onto the pipe if within connection tolerance).
  - `Tools -> Create Wetted Radii`, `Create Symbol` (max 32-char name; `Drawing` vs `Catalog` `100 x 100 in` frame), `Create Labels`, `Update Labels`.

### 3.3 Design, Fitting Selection, Reporting & Plotting Commands
- **REQ-CMD-020 (Design Menu):**
  - `Design Parameters` dialog (`Hydraulic`, `Economic`, and `Analysis` tabs with `[Save as Defaults]` and `[Restore Defaults]`).
  - `Design`: executes the end-to-end hydraulic verification, `Zone Run Times` confirmation (`Zone Name`, `On` duration `hours:mins`), velocity pipe sizing, and hydraulic analysis pipeline.
  - `Clear Connectivity Marks`: removes red crossed-circle unconnected-entity markers from the canvas.
  - `Computer Selection of Fittings`: strips non-permanent collinear 2-pipe junctions and assigns minimum-cost catalog fittings to every hydraulic connection.
  - `Pipe Fitting Matching Table`: edits pipe-to-fitting mapping, deflection angle tolerances, and BOM pipe length allowances/rounding/roll lengths.
- **REQ-CMD-021 (Reports Menu):**
  - `Show Flow`: interactive lasso polygon tool computing enclosed `Plan Area`, `Outlet Count`, `Total Nominal Flow`, and mean `Precipitation Rate` (with `[Copy]` to clipboard).
  - `View Errors`: displays warnings and errors logged during the most recent `Design` or `Repair` session.
  - `Show Zone Pressure Limits` (`All Valves`, `Selected Valves`, `Clear Markers`) and `Report Settings` (min/max pressure gauge marker style, label text/background/layer/position).
  - `Supplier Code Multipliers` and `Costing Report Options` (component-group inclusion checkboxes + `Usage X` assembly breakdown toggle).
  - Standard `Design / Costing Reports` (viewable, printable, clipboard-copyable, and savable as `.rtf`, `.htm`, `.txt`, plus direct template export tags `#CSV#`, `#TSV#`, `#TXT#`, `#XML#`):
    1. `Water Requirements` (per zone & per Irrigation Area: `Flow`, `Contrib. Area`, `Depth App.`, `Depth Req.`, `Volume App.`, `Volume Req.`)
    2. `Zone Flow Report` (`Zone Name`, `# Outlets`, `Flow`, and—when Areas exist—`Operating Time`, `Precip. Rate`, `Maximum Precip. Rate`)
    3. `Design Summary` (per zone: `Total zone flow`, `Min/Max allowable outlet pressure`, `Allowable outlet pressure variation %`, `Actual outlet pressure variation %`, `Present pressure downstream of valve`, `Pressure loss through valve`, `Present min/max outlet pressure`; plus required valve pressure summary)
    4. `System Duty Report` (`Water Supply`, `Duty No`, `Time On`, `Time Off`, required `Pressure`, required `Flow`)
    5. `BOM` (unpriced total quantities/lengths + fitting selection errors)
    6. `Zone / Mainline BOM` (quantities/lengths + warehouse codes grouped by individual zone and mainline + fitting errors)
    7. `BOM by Supplier` (page-broken per `Supplier Code` with warehouse codes + fitting errors)
    8. `Junction BOM` (`Junction UID`, `(X, Y)` coordinates, unrounded quantities, item descriptions per junction)
    9. `BOM with Costs` (itemized quantities/lengths, extended prices, design total price + fitting errors)
- **REQ-CMD-022 (Plot Template & Printing Commands):**
  - `Plot Template` authoring tools: `Edit Template`, `Make Active Area`, `Make Legend` (`Pipe`, `Symbol`, or `Combined`; `Order`; `Between Line Spacing %`), `Move Fills to Back`, `Save Template`.
  - `Draw -> Plot Layout`: places selected template at target `Paper Size`, `Orientation`, and `Print Scale` (`[Calculate]` from view), substituting `#KEYWORDS#` and populating legends.
  - `File -> Print`, `File -> Export PDF File` (compression, font embedding, metadata, watermark, optional open/permissions passwords), `File -> Export Image File` (`BMP`, `JPG`, `TIFF`, `PNG`, `EMF`, `WMF`).
- **REQ-CMD-023 (Component Catalog Editor):**
  - Multi-document catalog window supporting `New`, `Open`, `Save Copy As`, `Merge` (non-destructive import of non-matching `[Description + Warehouse Code]` records with merge report log), `Undo`/`Redo`, `Copy/Paste Component` (clones linked nozzles/assembly members and appends `~` on name collision), `Find`/`Replace`, `Add/Edit/Delete Item`, `New/Edit/Finish Assembly`, `Edit/Add/Remove Nozzles`, `Curve Fit` panel (`Ctrl+T`), `Clean Fields`, `Delete Orphan Nozzles`, `Units`, and SQL/bulk `Query` price updates.

---

## 4. Core Workflows

### 4.1 Standard Turf & Landscape Design Workflow (`REQ-WF-001`)
1. **Project & Catalog Setup:** Create a new project; select the active component catalog, measurement units (`US` or `Metric`), `Design Size` (`Small` $\le 330\text{ ft} / 100\text{ m}$, `Medium` $\le 1640\text{ ft} / 500\text{ m}$, `Large` $> 1640\text{ ft} / 500\text{ m}$, which sets `Base Database Symbol Size`), pipe line widths, and client/company/project metadata.
2. **Site Plan & Elevation Entry:** Draw site boundaries with geometric tools/snaps, or import CAD/GIS/CSV vector geometry, contour/spot-height elevations, and scaled raster aerial/site images.
3. **Water Supply Placement:** Place the single `Water Supply` first, entering `Head`, `Static Head`, and `Flow` so live cumulative flow checks operate during layout.
4. **Sprinkler, Pipe & Zone Layout:**
   - Optionally enclose irrigated turf/garden beds with `Irrigation Area` polygons to orient part-circle sprinkler arcs automatically and/or specify target water depth/volume and max precipitation intensity.
   - Place outlets singly (`Outlet`), uniformly along lines (`Sprayline` macro), or inside irregular polygons (`Autohead` macro), or convert imported CAD lines/symbols.
   - Connect outlets with `Pipes` (`Computer Selected` or fixed catalog sizes with `Computer Sized` unchecked), monitoring cumulative zone flow against supply `Flow` (or checking groupings with `Reports -> Show Flow`).
   - Place `Control Valves` (selecting valve size and downstream `Pipe Type` `L` or `Z`, assigning unique `Zone Names`) between zone networks and the mainline piping leading back to the `Water Supply`. Optionally insert `Pumps` or `Misc. Hydraulic` items (isolating valves, backflow preventers, PRVs).
5. **Hydraulic Design & Sizing (`Design -> Design`):**
   - **Step 5a (Outlet Connectivity Check):** Verifies every outlet has a path to a Control Valve. If unconnected outlets exist, marks them, reports `(X, Y)` coordinates, and lets the user **Cancel** or **Continue** (ignoring unconnected outlets).
   - **Step 5b (Valve Connectivity & Limit Check):** Verifies every Control Valve connects to the Water Supply, no outlet connects directly to the Water Supply without an intervening Control Valve, and total Control Valves $\le 36$. Blocks execution on failure.
   - **Step 5c (Area Loading & Zone Run Times):** Computes recommended run times for zones inside `Irrigation Areas` (defaulting remaining zones to `0:00`) and presents the modal `Zone Run Times` table (`Zone Name`, `On` `hours:mins`) for user entry/adjustment.
   - **Step 5d (Zone Sizing & Analysis):** Removes non-permanent collinear 2-pipe junctions; interpolates junction elevations; sizes `Computer Sized` zone pipes (`L` or `Z`) by `Maximum Zone Pipe Velocity`; solves zone hydraulics at nominal outlet flows; computes least-squares required downstream valve pressure; checks outlet pressures against allowable pressure tolerance windows.
   - **Step 5e (Control Valve Analysis):** Computes valve pressure loss at total zone flow and checks manufacturer `[Minimum Flow, Maximum Flow]`.
   - **Step 5f (Sequential Mainline Sizing & Analysis):** Evaluates zones running **sequentially, one valve at a time**; sizes `Computer Sized` mainline (`M`) pipes by `Maximum Mainline Pipe Velocity`; evaluates pump curves; checks supply `Flow` capacity and compares available vs. required pressure at each valve.
   - **Step 5g (Actual Outlet Pressure Recalculation):** Using Water Supply `Head` (and pumps/PRVs) with control valves assumed **fully open (unthrottled)**, calculates resulting actual downstream valve pressures and actual operating pressures at every outlet, logging any out-of-range warnings to `View Errors`.
6. **Iterative Refinement:** Inspect `Design Summary`, `Zone Flow`, `Water Requirements`, `System Duty`, and `Show Zone Pressure Limits`. Adjust pipe sizes (locking `Computer Sized = false`), valve sizes, max velocities, or zone groupings and re-run `Design` as needed.
7. **Fitting Selection & Costing:** Run `Design -> Computer Selection of Fittings`; inspect BOM/Costing reports for unsolved junction errors; customize catalog rules or apply `[Show Fittings]` manual/batch overrides (noting re-running automatic fitting selection overwrites manual `[Show Fittings]` edits).
8. **Annotation & Output:** Generate `Create Labels` (`Update Labels` after hydraulic changes), place `Pipe Reductions`, insert `Plot Layout` with legends and title block, and print or export to `PDF`, `DXF`/`DWG`, image, and report files.

---

## 5. Calculations & Algorithms

### 5.1 Catalog Curve-Fitting Regressions (`REQ-CALC-001`)
- Requires $\ge 3$ valid positive data pairs; `(0, 0)` pairs are ignored; negative values, single-column zeros, duplicate pressures (in flow/radius fits), or duplicate flows (in loss/pump fits) are rejected.
- If goodness-of-fit $r^2 < 0.90$:
  - For **Outlet Flow** and **Outlet Radius** power curves, the application shall test a horizontal constant-value line (`Index = 0`); if the horizontal line achieves $r^2 > 0.90$ (pressure-compensating behavior), it is selected; if both have $r^2 < 0.90$, the higher-$r^2$ fit is selected and a low-$r^2$ warning is displayed.
  - For **Valve/Misc. Headloss** and **Pump** fits, a low-$r^2$ warning is displayed when $r^2 < 0.90$.

### 5.2 Component Hydraulic Equations (`REQ-CALC-002`)
Expressed in canonical internal calculation units:

1. **Outlet Nozzle Flow** ($Q$ in $\text{L/h}$, $H$ in $\text{m}$ head, watering arc $\theta \in (0, 360]$ degrees):
   - `Fixed` or `Variable` arc type:
     $$Q(H) = K \cdot H^n$$
   - `Matched` arc type (catalog $K, n$ calibrated at $360^\circ$):
     $$Q(H, \theta) = K \cdot H^n \cdot \frac{\theta}{360}$$
   - `Demand Point`: fixed user-specified $Q = Q_{\text{demand}}$ independent of $H$.
   - Dialog inverse coupling (when user edits `Flow` on non-Demand-Point outlet): for $n \neq 0$, $H = (Q_{\text{360-equiv}} / K)^{1/n}$; for pressure-compensating nozzles ($n = 0$), nominal flow editing remains available and changes demand without affecting pressure responsiveness ([`DEC-05`](DECISIONS.md#dec-05-oq-05)).
2. **Outlet Wetted Throw Radius** ($R$ in $\text{m}$, $H$ in $\text{m}$ head):
   $$R(H) = K_r \cdot H^{n_r}$$
3. **Single-Outlet Application `Intensity` (Dialog Field):**
   - Computed as single-outlet discharge divided by wetted circular sector area: $I = Q / (\pi R^2 \cdot \frac{\theta}{360})$, converted to the active display unit (`mm/h` or `in/h`) at the UI boundary. *(Implemented behind a focused internal helper; tagged `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-03`](DECISIONS.md#dec-03-oq-03) / `REF-VER-02`.)*
4. **Outlet Allowable Operating Pressure Window ([`DEC-05`](DECISIONS.md#dec-05-oq-05)):**
   - For `Demand Point` with pressure tolerances $(+\tau_+, -\tau_-)$ around nominal pressure $H_{\text{nom}}$:
     $$H_{\min,\text{allow}} = H_{\text{nom}} \left(1 - \frac{\tau_-}{100}\right), \qquad H_{\max,\text{allow}} = H_{\text{nom}} \left(1 + \frac{\tau_+}{100}\right)$$
   - For nozzle-based outlets with flow tolerances $(+\delta_+, -\delta_-)$ around $Q_{\text{nom}} = Q(H_{\text{nom}})$ and $n > 0$:
     $$H_{\min,\text{allow}} = H_{\text{nom}} \left(1 - \frac{\delta_-}{100}\right)^{1/n}, \qquad H_{\max,\text{allow}} = H_{\text{nom}} \left(1 + \frac{\delta_+}{100}\right)^{1/n}$$
   - For pressure-compensating nozzles ($n = 0$): use catalog `[Minimum Pressure, Maximum Pressure]` as the allowable interval; flow remains pressure-independent within that interval.
   - **Mixed-Outlet Zones:** Validate every outlet against its own allowable limits. Do **not** substitute a primary outlet's nominal pressure for the whole zone. When a common zone-level pressure envelope is not meaningful, report `"mixed limits"`. Report the worst normalized deviation relative to each outlet's own target or allowable range.
   - Reported zone pressure variation percentages (when limits are uniform; `DOCUMENT_VERIFIED` per **`REF-VAR-01`**, `IRRICAD_Standalone_Tutorials` Fig 4-2 `page_0016_fig_01.png`, Fig 4-10 `page_0023_fig_01.png`, and Fig 4-28 `page_0040_fig_01.png`; returns `0.0%` for uniform zero, negative max, `min > max`, or non-finite values):
     $$\text{Allowable Variation (\%)} = \frac{H_{\max,\text{allow}} - H_{\min,\text{allow}}}{H_{\max,\text{allow}}} \times 100\%$$
     $$\text{Actual Variation (\%)} = \frac{H_{\max,\text{actual}} - H_{\min,\text{actual}}}{H_{\max,\text{actual}}} \times 100\%$$
5. **Control Valve & Misc. Hydraulic Item Headloss** ($H_{\text{loss}}$ in $\text{m}$, $Q$ in $\text{m}^3/\text{h}$):
   $$H_{\text{loss}}(Q) = K \cdot Q^n + C$$
   - For a **PRV** (`Fitting Type = PRV` with set pressure $P_{\text{set}}$): when upstream head $H_{\text{up}} \ge P_{\text{set}} + H_{\text{loss,min}}(Q)$, downstream pressure is regulated to $P_{\text{set}}$; if $H_{\text{up}}$ is insufficient, the PRV behaves passively/fully open, subtracts applicable losses ($K Q^n + C$, clamped so downstream pressure never exceeds $P_{\text{set}}$), and emits a warning. *(Tagged `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-09`](DECISIONS.md#dec-09-oq-09) / `REF-VER-06`.)*
6. **Pump Head Gain** ($H_{\text{pump}}$ in $\text{m}$, $Q$ in $\text{L/s}$):
   $$H_{\text{pump}}(Q) = A Q^2 + B Q + C$$
   *(Parallel pumps must be modeled as a single catalog entry with doubled flow $2Q$ at each head; series pumps may be placed sequentially inline on a branched pipe or combined by doubling head $2H$ at each flow.)*
7. **Pipe Velocity & Hazen-Williams Friction Headloss:**
   - Fluid velocity in pipe of internal diameter $d$ (`Actual Diameter`) carrying volumetric flow $Q$:
     $$v = \frac{4 Q}{\pi d^2}$$
   - Pipe friction loss uses standard SI **Hazen-Williams** over 3D hydraulic pipe length $L_{3D}$: $h_f = 10.674 \cdot L_{3D} \cdot Q^{1.852} \cdot C^{-1.852} \cdot d^{-4.8704}$ ($Q$ in $\text{m}^3/\text{s}$, $L_{3D}, d, h_f$ in $\text{m}$). *(Implemented behind a focused internal interface; tagged `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-02`](DECISIONS.md#dec-02-oq-02) / `REF-VER-01`.)*
   - Hydrostatic head-to-pressure conversion: `1 m head = 1 m elevation`, `0.434 psi per ft` of elevation.
8. **Outlet Connector (Riser) Headloss & Elevation Offset:**
   - Total head difference from lateral pipe node to outlet nozzle:
     $$\Delta H_{\text{riser}} = h_{f,\text{equiv}}(Q, d_{\text{equiv}}, L_{\text{equiv}}) + h_{\text{above\_ground}}$$
     where $h_{f,\text{equiv}}$ is smooth-pipe friction loss over `HL Equiv. Length` at `Equiv. Length Diameter` using Hazen-Williams $C$ interpolated from the documented smooth-pipe table (`13 mm -> 137.2` to `300 mm -> 150.0`, clamped at endpoints; tagged `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-06`](DECISIONS.md#dec-06-oq-06) / `REF-VER-04`), and $h_{\text{above\_ground}}$ is `Height Above Ground`.

### 5.3 Elevation Interpolation & 3D Length (`REQ-CALC-003`, [`DEC-08`](DECISIONS.md#dec-08-oq-08))
- Flat-project elevations (`Z = 0` or uniform plane) are supported first so terrain interpolation does not block initial hydraulic milestones.
- Elevations are interpolated **at hydraulic junctions and point nodes only** (never mid-segment; long undulating straight pipes require `Permanent` junctions to sample intermediate terrain).
- Terrain interpolation uses **constrained Delaunay / TIN** triangulation respecting contour segments as constraints (`Maximum Contours for Interpolation = 20` default in `[10, 50]`, `DEM Grid Size = 0.0` auto default, Douglas-Peucker `Contour Simplification Tolerance = 0.5 m` default; note `FQHelp` Fig 5-119 screenshot shows `100` / `100` whereas `FQHelp` text p. 555 states `0` auto / `20` — tracked alongside `REF-VER-05`), interpolating linearly inside the supported triangulation domain.
- Nodes outside the supported triangulation domain return **unknown elevation** (`std::nullopt`) with an explicit warning; never silently clamp to the nearest elevation.
- Segment 3D length between nodes $i, j$:
  $$L_{3D} = \sqrt{(X_j - X_i)^2 + (Y_j - Y_i)^2 + (Z_j - Z_i)^2}$$

### 5.4 Velocity-Based Pipe Sizing & Hydraulic Network Analysis (`REQ-CALC-004`)
1. **Nominal-Flow Demand Model:** Every connected outlet $i$ in zone $z$ demands a fixed nominal flow $Q_{\text{nom},i}$ evaluated at its configured target nominal pressure $H_{\text{nom},i}$. Total zone flow is $Q_z = \sum_{i \in z} Q_{\text{nom},i}$.
2. **Velocity Pipe Sizing (`Computer Sized = true`):**
   - Candidate catalog pipes are filtered by `Usage Code`: `M` for mainline pipes; `L` or `Z` for zone pipes per the controlling valve's `Pipe Type`. (Up to the first 40 enabled pipes per group are loaded.)
   - For each `Computer Sized` pipe carrying flow $Q > 0$, select the smallest eligible candidate pipe such that $v(Q, d_{\text{actual}}) \le V_{\max}$ (implemented defaults aligned with `FQHelp` Fig 5-117 / Fig 5-119: `maxZonePipeVelocityMs = 2.0 m/s`, `maxMainlinePipeVelocityMs = 1.5 m/s`, `maxVelocityIterations = 1000`, `mainlineAnalysisFactor = 0.001`; tracked under [`DEC-07`](DECISIONS.md#dec-07-oq-07) / `REF-VER-05`. *Documentation discrepancy:* `FQHelp` Fig 5-119 screenshot shows `D.E.M. Grid Size = 100` and `Max. Contours = 100`, whereas `FQHelp` text p. 555 states `0` (auto) and `20`). Failure to converge must return an explicit non-converged result. Hydraulically equivalent eligible candidates are ranked deterministically by: (1) lowest cost under the active pricing basis, (2) lowest sufficient allowable-pressure class, and (3) stable catalog ID — catalog display order must **not** affect engineering selection ([`DEC-07`](DECISIONS.md#dec-07-oq-07)). If even the largest enabled pipe exceeds $V_{\max}$, abort/warn (`Max velocity criteria exceeded`).
   - **Zero-Flow Pipes ($Q = 0$):** Cannot be velocity-sized; flagged visually in yellow on the plan with `NO PIPE SELECTED` and assigned sentinel diameter `0.04 in (1 mm)` in reports until manually sized.
3. **Zone Network Solver & Least-Squares Required Valve Pressure:**
   - Solves pipe flows (supporting branched and looped zone topologies, `Mainline Analysis Factor = 0.001` default convergence ratio) and relative nodal head drops $\Delta H_{\text{valve}\to i}$ from the downstream side of the control valve to each outlet $i$ (incorporating elevation differences, riser losses/heights, and any inline PRVs).
   - Computes **required downstream control valve pressure** $H_{\text{req,valve,DS}}(z)$ by unweighted least squares over unregulated downstream outlets $U$ (excluding PRV-regulated branches): $H_{\text{req,valve,DS}} = \frac{1}{|U|}\sum_{i\in U}(H_{\text{nom},i} + \Delta H_{\text{valve}\to i})$. *(Tagged `UNVERIFIED_AGAINST_REFERENCE` per [`DEC-04`](DECISIONS.md#dec-04-oq-04) / `REF-VER-03`.)*
4. **Sequential Single-Zone Mainline Solver & Open-Valve Pressure Recalculation:**
   - Evaluates each zone $z \in \{1 \dots N_{\text{zones}}\}$ operating **one valve at a time**:
     - Sizes each `Computer Sized` mainline pipe for the maximum sequential flow it experiences across all single-zone runs (exact multi-zone envelope rule on shared mainline branches is `UNKNOWN`, though under velocity sizing $d(Q)$ is monotone non-decreasing in $Q$ so sizing for $\max_z Q_{e,z}$ is uniquely determined!).
     - For each active zone $z$ with flow $Q_z$:
       - Checks $Q_z \le Q_{\text{WS,max}}$ and valve flow $Q_{\min,\text{valve}} \le Q_z \le Q_{\max,\text{valve}}$ and pump flow $Q_{\min,\text{pump}} \le Q_{\text{pump}} \le Q_{\max,\text{pump}}$.
       - Solves mainline friction losses, elevation changes, and pump head gains from Water Supply to valve $z$ to obtain required Water Supply pressure $H_{\text{req,WS}}(z)$ and actual available upstream valve pressure $H_{\text{avail,valve,US}}(z)$ given Water Supply `Head` $H_{\text{WS}}$.
       - Warns if $H_{\text{avail,valve,US}}(z) - H_{\text{loss,valve}}(Q_z) < H_{\text{req,valve,DS}}(z)$.
       - Computes **present (actual) downstream valve pressure** assuming the control valve is fully open:
         $$H_{\text{act,valve,DS}}(z) = H_{\text{avail,valve,US}}(z) - H_{\text{loss,valve}}(Q_z)$$
       - Propagates $H_{\text{act,valve,DS}}(z)$ forward through the zone network (respecting any downstream PRVs) to obtain **present (actual) operating pressures** at all outlets and pipe nodes, checking pipe pressures against catalog `Allowable Pressure`, negative node pressures (`< 0`), and outlet pressures against $[H_{\min,\text{allow}}, H_{\max,\text{allow}}]$.

### 5.5 Irrigation Area Precipitation, Run Times & Arc Alignment (`REQ-CALC-005`)
- **Net Area & Outlet Containment:** An `Irrigation Area` $A$ excludes the area and outlets of any strictly nested inner `Irrigation Area`. Only outlets physically inside $A$'s net polygon contribute to $Q_A = \sum_{i \in A} Q_{\text{nom},i}$.
- **Mean Precipitation Rate & Run Time:**
  $$\text{Precip. Rate}_A = \frac{Q_A}{\text{Area}_A}, \qquad V_{\text{req},A} = \begin{cases} d_{\text{req},A} \times \text{Area}_A & \text{(Depth mode)} \\ V_{\text{entered},A} & \text{(Volume mode)} \end{cases}, \qquad T_{\text{run},A} = \frac{V_{\text{req},A}}{Q_A}$$
  All zones enclosed in $A$ receive recommended operating time $T_{\text{run},A}$. Shared `Contrib. Area` per zone in `Water Requirements` is partitioned proportionally by zone flow within $A$ ($\text{Area}_A \times Q_{z,A} / Q_A$) per [`DEC-10`](DECISIONS.md#dec-10-oq-10).
- **Automatic Boundary Arc Alignment:** Tests intersection of each enclosed `Variable` or `Matched` outlet with the `Irrigation Area` boundary at radius **$0.5 \times R$** (half the wetted throw radius, permitting corner overspray) to orient `Start Angle` and adjust `Included Angle` (rescaling flow proportionally if `Matched`).
- **Sprayline Non-Fixed Spacing:** For segment length $L$ with `Offset` $s_0$ and target `Outlet Spacing` $s$ when `Fixed Spacing = false`: places an outlet at start (or offset) and end of segment with $k = \text{round}((L - s_0)/s)$ equal intervals of actual spacing $(L - s_0)/k$ (exact rounding boundary when $L < s$ is `UNKNOWN`).

### 5.6 Automatic Fitting Selection Algorithm (`REQ-CALC-006`)
- Prerequisite: All `Computer Sized` pipes must have been sized by `Design`. Non-permanent collinear 2-pipe junctions (within `Maximum Angle` deflection tolerance) with identical pipe diameter/type are removed first.
- Every remaining junction has degree $1 \le k \le 4$. Ports with connection code `NONE` require no fittings. Where multiple valid fitting combinations exist, **the application selects the combination with the lowest total cost** (Assemblies count as a single item and are preferred over multi-part equivalents when cheaper or matching):
  1. **1-Pipe Free End:** Selects compatible End Cap (`Couplers` with blank minor code and `Minor Diameter = 0`).
  2. **2-Port Straight Connection** (deflection $\le$ `Maximum Angle`, using average tolerance if joining two different `Pipe Types`): Searches `Couplers` for 1 fitting, then 2-fitting, then up to **3-fitting** chains satisfying gender/type/diameter mating.
  3. **2-Port Bent Connection** (deflection $>$ `Maximum Angle`): First searches `Elbows / Bends` for a single plain or reducing bend within `Bend Angle ± Angle Tolerance`; otherwise searches up to **3 equal-diameter elbows** (ignoring gender during angle composition) plus straight coupler/reducer chains (up to 15 total elements max; combinations of unequal-diameter elbows are never used).
  4. **3-Pipe Junction:**
     - **Precedence 1 (`Lateral Take Offs`):** Searches `LTOs` (`Major Pipe Type` matching run pipe and `Run Diameter >= Min Submain Diameter`), first single LTO, then LTO + couplers.
     - **Precedence 2 (`Tees`):** Determines major run axis from the two pipes spanning the largest inter-pipe angle (if one adjacent angle is $\approx 90^\circ$, aligns major axis perpendicular to that $90^\circ$ branch; otherwise aligns major axis along the **shorter** of the two candidate run pipes). Selects Tee diameter: (a) all equal $\rightarrow$ plain tee; (b) major equal, minor different $\rightarrow$ reducing/increasing tee, else plain tee of major size; (c) one major = minor $\rightarrow$ plain tee of major size; (d) all different $\rightarrow$ major = largest diameter, reducing tee for minor if available, else plain tee of largest size. Resolves up to 3 bends on unaligned legs and up to 3 straight couplers per port.
  5. **4-Pipe Junction:**
     - Uses a **Cross** (reducing cross matching max diameter of each axis, else plain cross of max overall diameter, falling back to Two Tees if unavailable) if $> 2$ entry angles are near $90^\circ$ or any two adjacent angles are near $90^\circ$.
     - Otherwise decomposes into **Two Tees** (`Group 1`: one angle $\approx 180^\circ$; `Group 2`: two opposite angles $\approx 90^\circ$; `Group 3`: pair of adjacent angles summing closest to $180^\circ$), treating the inter-tee nipple connection as male-to-female and resolving remaining bends/couplers.
- Unsolved junctions do not halt execution with modal popups; instead, structured error descriptions and `(X, Y)` coordinates are written to the BOM/Costing reports and each entity's `[Show Fittings]` dialog.

### 5.7 BOM Quantities & Pricing Calculations (`REQ-CALC-007`)
- **Pipe Length Takeoff:** Sum 3D lengths per catalog pipe item $\rightarrow$ add `Extra Allowance %`: $L_1 = L_{3D} \cdot (1 + \text{Extra\%}/100)$.
  - In `BOM`, `BOM by Supplier`, and `BOM with Costs`: round **up** to next multiple of `Rounding` ($r > 0$): $L_2 = \lceil L_1 / r \rceil \cdot r$; if `Roll / Length` $R_{\text{roll}} > 0$, compute whole rolls $\lceil L_2 / R_{\text{roll}} \rceil$. Costing uses explicit catalog `price_basis` (`per_length` or `per_roll`; legacy records default to `per_length`): apply allowances and rounding first, compute whole rolls/sticks, then charge `roll_count × roll_length × per_length_price` for `per_length` basis (or `roll_count × per_roll_price` for `per_roll` basis) per [`DEC-12`](DECISIONS.md#dec-12-oq-12).
  - In `Zone / Mainline BOM`: add `Extra Allowance %` (half-up integer rounded) and round total to nearest integer (`< 0.5` down, `>= 0.5` up) without `Rounding` step; report rolls if `Roll / Length > 0`.
  - In `Junction BOM`: report unrounded lengths.
- **Component Pricing (`Default Pricing Type` in `Design Parameters -> Economic Parameters`):**
  1. `Wholesale`: $\text{Price} = \text{WholesaleCost} \times \left(1 + \frac{\text{Margin\%}}{100}\right)$
  2. `Retail`: $\text{Price} = \text{RetailPrice} \times \left(1 - \frac{\text{Discount\%}}{100}\right)$
  3. `Multiplier`: $\text{Price} = \text{BasePrice}_{\text{supplier}} \times \left(\prod_{m \in \text{Enabled}(A..D)} M_{\text{supplier},m}\right) \times \left(1 - \frac{\text{Discount\%}}{100}\right)$
  - `BOM with Costs` shall support all three pricing modes (`Wholesale`, `Retail`, `Multiplier`) consistently and display the active pricing basis in the report header ([`DEC-11`](DECISIONS.md#dec-11-oq-11)).

---

## 6. Persistence, Import/Export & Template Keyword Requirements

### 6.1 Native Project Persistence & Backups (`REQ-PERS-001`)
- Saving a project (`File -> Save` / `Save As`) shall persist in a versioned deterministic JSON project file (`.irrproj`, keeping large binary resources as separate referenced files per [`DEC-13`](DECISIONS.md#dec-13-oq-13)):
  1. All geometric, elevation, hydraulic, electrical, annotation, image-reference/embedded-raster, and plot-layout entities with their `UIDs`, layers, and connectivity links.
  2. All project-scoped settings (`Units`, `Irrigation - Design Specific`, `Design Parameters`, `Pipe Fitting Matching Table`, `Supplier Code Multipliers`, `Labels`, `Client`, `Company`, `Design Details`, `Names`, `Grid/Origin`, `Layers/Groups/Views`, and last-used dialog selections).
  3. Last computed hydraulic design results, zone run times, selected fittings, and fitting error logs.
  4. The referenced working component catalog path plus an **embedded catalog snapshot** of all components, nozzles, and assemblies used in the project.
- **Catalog Synchronization (`REQ-PERS-002`):** Each project stores the modification timestamp of its working catalog. When opening a project (or running `Design` while open), if the working catalog has a newer timestamp, the embedded catalog snapshot updates automatically; existing canvas entities refresh their visual symbols/colors only if `Update Entities from Database` is enabled.
- **Read-Only Guard (`REQ-PERS-003`):** Opening or saving a project or catalog that is marked Read-Only on disk shall be detected up front with a clear actionable error message.
- **Automatic Backup & Recovery (`REQ-PERS-004`):** When `Automatic Backup` is enabled, the application shall periodically write backup copies every $N$ minutes to a configurable backup folder without overwriting the user's primary saved file, auto-purging backups older than `1–365` days (default `7` days), and disabling auto-save while a backup file itself is open until saved under a normal project name.
- **Integrity Repair & Compaction (`REQ-PERS-005`):** `File -> Repair` (operable on an open project or an unopened project file from a clean workspace) shall audit and heal broken entity/CAD links, duplicate/zero-length pipes, orphan junctions, endpoint coordinate drift, and invalid zone/mainline cross-connections, logging findings to `View Errors`. `File -> Compress` shall compact entity ID tables.

### 6.2 External Import & Export Formats (`REQ-PERS-006`)
- **Vector / GIS / Tabular Import (`File -> Import` & `Import Contours`):** `DXF`, `DWG`, `SHP` (with attribute-to-label, layer, and elevation field mapping; geographic Lat/Lon supported in `UTM WGS84 Projection` only), `MIF`, `CSV` / `TXT` / `XYZ` (with `ID`-grouped polylines required for contour CSVs), plus configured import unit scaling and font/color mapping tables.
- **Raster Image Import (`File -> Import Image`):** `BMP`, `JPG`, `GIF`, `TIF`, `WMF`, `PCX`, `PNG` (kept as separate referenced files via absolute or relative path — relative disallowed on unsaved `Untitled` projects — rather than embedding raw bytes in project JSON per [`DEC-13`](DECISIONS.md#dec-13-oq-13)).
- **Exports:** Vector (`DXF`, **binary `DWG` via LibreDWG**, `SHP`, `MIF`, `WMF`), `PDF` (`File -> Export PDF File`), Raster (`BMP`, `JPG`, `TIFF`, `PNG`, `EMF`, `WMF`), and Reports (`RTF`, `HTML`, `TXT`, `CSV`, `TSV`, `XML`).
- **Binary DWG Requirement (Release Blocker, Amended):** Binary `.dwg` import and export are mandatory release deliverables (via GNU LibreDWG), supporting all required geometric and irrigation entities (`POINT`, `LINE`, `LWPOLYLINE`, `POLYLINE`/`VERTEX`, `CIRCLE`, `ARC`, `TEXT`/`MTEXT`, `INSERT`, layers, colors, elevations, units, contours, pipes, point hydraulics). Unsupported DWG entity types MUST be reported individually as warnings rather than silently dropped or aborting the entire file without details. DXF-only recommendations do not satisfy this requirement.

### 6.3 Automatic Label & Plot Template Keywords (`REQ-PERS-007`)
- **Plan Label `#KEYWORDS#`:** `#DEPTH#`, `#DEPTHUNIT#`, `#DESC#`, `#DIA1#`, `#DIA2#`, `#DIAUNIT#`, `#ELEV#`, `#ELEVUNIT#`, `#HY_ELVCHG#`, `#HY_ELVPCHG#`, `#HY_FLOW#`, `#HY_HL#`, `#HY_MAX_F#`, `#HY_MAX_HL#`, `#HY_MAX_P#`, `#HY_MAX_PABS#`, `#HY_MAX_V#`, `#HY_MIN_F#`, `#HY_MIN_HL#`, `#HY_MIN_P#`, `#HY_MIN_PABS#`, `#HY_MIN_V#`, `#HY_PRESS#`, `#HY_PABS#`, `#LABEL#`, `#LENGTH#`, `#LENGTH3D#`, `#LENUNIT#`, `#NAME#`, `#PRESSUNIT#`, `#ROLLS#`, `#ROLLS3D#`, `#TYPE#`, `#UID#`, `#USER#`, `#USERn#`, `#USER<tag>#`, `#VELUNIT#`, plus rounding modifiers `#KEYWORD;step#` (e.g., `#LENGTH;0.5#`, `#ROLLS;1#`) and arithmetic offset expressions `#KEYWORD+[number]#` / `#KEYWORD-[number]#` (optionally combined with `;step`, e.g., `#LENGTH+0.5;0.1#`; reopened as **Milestone 11** per amended [`DEC-13`](DECISIONS.md#dec-13-oq-13)).
- **Plot Template `#KEYWORDS#`:** `#FLAG#`/`#CONA#`/`#COLN#`/`#COSN#` (company names), `#COAD#`, `#COPH#`, `#COFA#`, `#BRCO#`, `#BRNM#`, `#BRCI#`, `#BRPH#`, `#BRFX#`, `#BRAP#`, `#BRCT#` (branch details), `#NUMB#` (project filename), `#SCLE#`/`#SCAL#` (plan scale), `#DATE#`/`#XDTE#` (design date), `#CDAT#`/`#LDAT#` (current short/long date), `#DESG#`/`#DESR#` (designer), `#TITL#` (site/title), `#DDES#` (description), `#NOTE#` (notes), `#JOAD#` (job address), `#QNUM#` (quote number), `#CLNT#`/`#CLNA#`/`#CLSN#`/`#CLAD#`/`#CLHP#`/`#CLPH#`/`#CLFA#`/`#CLCO#` (client details), `#SDATE#`, `#EDATE#`, `#ADATE#`, `#REPCO#`, `#REPNM#`, `#LHRS#`, `#MILE#`, `#ICOST#`, `#LCOST#`, `#MCOST#`, `#TAXR#`, `#SIGNT#`, `#SIGTL#`.

---

## 7. Validation Rules, Topological Invariants & System Limits

### 7.1 Quantitative System Limits (`REQ-LIM-001`)

| Constrained Resource | Hard Limit | Behavior When Exceeded |
|---|---:|---|
| Water supplies per project | **1** | Placement/design rejected (`Only one water supply allowed`) |
| Pipes connected directly to Water Supply | **1** | Water supply must terminate a single branch (never inline) |
| Connections at any single junction | **4** | 5th connection blocked / pipe chain auto-terminated |
| Control valves (zones) per project | **36** | `Design` aborts (`Maximum number of zones exceeded`) |
| Control valves per zone | **1** | `Design` aborts (`More than one control valve connected to a zone`) |
| Sequential on/off run-time entries per zone | **1** | Single duration (`hours:mins`) per zone |
| Pipes per mainline | **200** | `Design` aborts |
| Pipes per zone | **200** | `Design` aborts |
| Junctions per mainline | **400** | `Design` aborts |
| Junctions per zone | **400** | `Design` aborts |
| Enabled catalog pipe sizes per usage (`M`, `L`, `Z`) | **40** | Warning issued; only first 40 sorted items loaded |
| Pumps in a network containing loops | **5** | `Design` aborts (and pumps must lie on branched segments outside loops) |
| Irrigation Areas per project | **50** | Placement/design blocked |
| Enclosed Irrigation Areas inside an outer Area | **20** (max nesting depth **10**) | `Design` warns/discards area |
| Boundary vertices per Irrigation Area | **91** | Area creation rejected / discarded |
| Contour segments / spot heights in solver | **4,000** (`32,750` import warning) | Excess segments ignored unless simplified |
| Candidate catalog fittings per internal connection | **40** | Warning issued; first 40 items evaluated |
| Distinct fittings assigned to a single junction | **40** | Excess ignored / fitting error logged |
| Unique catalog items costed per project | **2,000** | Costing aborts (`Design too big to cost`) |
| Supplier codes in Multiplier Table | **260** | Table row limit |
| Custom report templates in menu | **100** | Excess templates omitted from menu |
| Hatch/Fill seed-point screen object count | **< 100** | Seed fill/hatch fails if $\ge 100$ objects on screen |

### 7.2 Topological & Domain Validation Rules (`REQ-VAL-001` – `REQ-VAL-012`)
- **REQ-VAL-001 (Mainline/Zone Separation):** Mainline items (upstream of Control Valves) and Zone items (downstream of Control Valves) shall never connect directly without an intervening Control Valve. Deleting a Control Valve that currently joins a mainline pipe and a zone pipe shall be **blocked** until one of the adjacent pipes is deleted first.
- **REQ-VAL-002 (No Direct Outlet-to-Supply Path):** Outlets shall never connect directly to the Water Supply without an intervening Control Valve (`Design` blocks execution).
- **REQ-VAL-003 (No Coincident Point Entities or Duplicate Pipes):** Two point hydraulic items (e.g., two outlets, two control valves, or an outlet and a valve that also feeds zone piping) shall not occupy the same position without an intervening pipe segment *(exception: a valve-under-head configuration where a Control Valve connects to a mainline pipe on one side and directly to a single Outlet on the other with no downstream zone pipes)*. Duplicate parallel pipes connecting the exact same pair of junctions are rejected.
- **REQ-VAL-004 (2-Port Inline Constraint for Pumps & Misc. Hydraulics):** Pumps and inline `Misc. Hydraulic` items must connect to at most 2 pipes (1 inlet, 1 outlet) and cannot sit at a 3- or 4-pipe branch junction.
- **REQ-VAL-005 (Loop Exclusions for Pumps & PRVs):** Neither `Pumps` nor `PRVs` may be placed inside a closed pipe loop (they are permitted only on branched sections of a network where flow direction is unique).
- **REQ-VAL-006 (Unique Zone Names & Non-Empty Zones):** Every Control Valve must have a unique `Zone Name` and at least one connected downstream Outlet (`No outlets entered for a zone` blocks design).
- **REQ-VAL-007 (Irrigation Area Integrity):** Every `Irrigation Area` used in design must be closed, have complete water-requirement/max-intensity data (or be deleted if used solely for temporary arc alignment), must not partially overlap another `Irrigation Area` (strict nesting only), and **no single Zone may span across an Irrigation Area boundary**.
- **REQ-VAL-008 (Catalog Hydraulic Parameter Validity):** Pipes used in design must have `Actual Diameter > 0` and `Pipe Roughness > 0`; nozzles must have `Minimum Pressure <= Maximum Pressure`.
- **REQ-VAL-009 (Recommended vs. Absolute Operating Envelopes):**
  - Entering a nozzle pressure outside catalog `[Minimum Pressure, Maximum Pressure]` or connecting outlets whose cumulative flow exceeds Water Supply `Flow` triggers an interactive warning (user may override or cancel during layout).
  - During `Design`, flows or pressures outside component envelopes (outlet allowable pressure window, pipe `Allowable Pressure`, negative pipe pressures, valve `[Min Flow, Max Flow]`, pump `[Min Flow, Max Flow]` or near-zero pump head, PRV insufficient upstream head, water supply `Flow` or `Head` deficit) generate non-fatal warnings recorded in `View Errors` and reflected in reports.
- **REQ-VAL-010 (Prerequisite Ordering for Fitting Selection):** Running `Computer Selection of Fittings` while any `Computer Sized` pipe remains unsized shall be blocked with an error instructing the user to run `Design` first.

---

## 8. Explicit Scope Exclusions

The following features are **strictly excluded** from the application's scope:

- **REQ-EXCL-001 (Moved to Milestone 13 — Integral-Emitter Landscape Driplines / Tapes):** Reopened per amended [`DEC-01`](DECISIONS.md#dec-01-oq-01). No longer excluded permanently; specified below for **Milestone 13** (`REQ-DOM-050` / `REQ-CALC-010`). Discrete point drippers/micro-emitters do NOT constitute feature parity for driplines/tapes.
  - **REQ-DOM-050 (Tape/Dripline Entities — Milestone 13, `FQHelp` §2.4.11 & §3.8.2):** Single-entity lateral with built-in wall emitters, `Usage` code `L` or blank, NO tape assemblies, non-computer-sized, no telescoping diameters, no junctions (warning during Design), optional polyline bends (`Right-click|Done`), `COV`, `Nominal Diameter`, `Actual Diameter` (hydraulic ID), `Tape Roughness`, `Allowable Pressure`, `Default Inlet Pressure`, `Minimum/Maximum Pressure`, `Zone Pressure Tolerance % Above/Below`, `Nominal SDR` (`(100 / spacing) * emitterFlow` for `Show Flow` & management reports), `Regulated` flag + `Submain Min Pressure` differential, and `Iteration` method fields (`Emitter Barb Factor Kd` in `[0, 2]`, `Emitter Constant`, `Emitter Index`, `Emitter Spacing`) vs legacy DOS `Tape Factor` method.
  - **REQ-CALC-010 (Tape Hydraulics — Milestone 13):** Variable-flow lateral `Iteration` solver accounting for emitter discharge $q = K H^n$ and barb minor loss $K_d$ along emitter spacing, warning when inlet pressure leaves `[tolBelow, tolAbove]` or when junctions/telescoping appear (`DES 499`, `DES 557`).
- **REQ-EXCL-002 (Connected Spraylines):** Persistent single-entity "connected sprayline" laterals with emitter-barb minor-loss models are excluded. *(Only the transient `Sprayline` layout macro that immediately decomposes into standard `Pipe` segments and discrete `Outlets` is included.)*
- **REQ-EXCL-003 (Irrigation Blocks & Block Entities):** Automated agricultural spray blocks, tape blocks, irrigation block entities, automatic submain/flushing-manifold generation, lateral group spacings, and block subdivision tools are excluded.
- **REQ-EXCL-004 (Multiple Water Supplies):** Multi-supply networks, multi-supply flow-sharing iteration, and independent multi-mainline water-supply assignments in a single project are excluded (strictly 1 Water Supply per project).
- **REQ-EXCL-005 (Complex Operating Schedules):** Concurrent multi-valve operation ("system flows" running multiple zones simultaneously), multiple on/off windows per zone, water-supply availability time windows, and cycle-day scheduling matrices are excluded (zones operate strictly sequentially, one valve at a time, with a single `hours:mins` run duration per zone).
- **REQ-EXCL-006 (Detailed Hydraulic Analysis):** Iterative pressure-dependent emitter discharge convergence (recomputing non-pressure-compensating outlet flows $Q = K H^n$ from actual field pressures at a manually fixed downstream valve pressure) and `Zone Design Configuration` tables are excluded.
- **REQ-EXCL-007 (LP-Based Pipe Sizing & Economic Pipe Optimization):** Linear-programming (`LP`) pressure-constrained pipe sizing, capital-cost vs. annual-pumping-energy-cost optimization, post-LP pipe diameter rationalization, and annualized running-cost reports are excluded (computer pipe sizing uses maximum flow velocity exclusively).
- **REQ-EXCL-008 (Host-CAD Plug-in / "Link" Integration):** Embedded plug-in operation inside third-party CAD host applications is excluded; the application is a standalone desktop executable.
- **REQ-EXCL-009 (Out-of-Scope / Disabled Baseline Features):**
  - Electrical circuit analysis (voltage drop, current draw, wire gauge sizing, controller station capacity validation).
  - `Moving Grid`, standalone `Miscellaneous Costs` dialog, `PDF Layer Export`, hydraulic gradeline profile plots, and zone pressure/flow contour heatmaps.
  - Hardware USB/parallel protection dongles and legacy DOS binary file converters.
  - Legacy OS/hardware integrations permanently marked **`WONT_FIX_LEGACY`** (non-blocking) per [`DEC-14`](DECISIONS.md#dec-14-oq-14): OLE container embedding, WinTab digitizer tablets, and direct serial pen plotters. Modern clipboard, OS printing, PDF/raster/CAD (incl. binary DWG) export, and raster underlay calibration remain required.
- **REQ-EXCL-010 (Legacy/Obsolete File Formats — `DEC-20`):** `.vcd`, `.gcd`, `~Convert-Model.vcd`, `.amp`, `.frc`, FastQuote `v7.x–v10.5x` downgrade export, `Queries.irq` excluded (`.kml`/`.kmz` deferred post-v1).
- **REQ-EXCL-011 (Legacy Text-Mode Report Tooling — `DEC-21`):** `ReportEditor.exe`/`#Sort#`, v4 fixed-width page-length/border text reports, `Edit|Jump`, and separate `File|Reports Print Setup` excluded (superseded by Qt `ReportViewerDialog` + OS printing).
- **REQ-EXCL-012 (Legacy MDI & Win32 Chrome — `DEC-22`):** MDI `Window` layout commands, `Cool Look` toolbar customizer, `Show Scroll Bars`, `Info Delay Time`, Catalog `Tools|Options` Jet/codepage toggles & `View|Status Bar`, and legacy `Import Image` checkboxes excluded.
- **REQ-EXCL-013 (Deferred Pro/Specialty & Reference-Only Items — `DEC-23`):** `Zone|Cut Pipe` + cut-pipe/valve-connector tolerances, `Settings|Names` `~` template syntax, custom snap aperture/preview color dialog, `#SCOPE#` & 12 redundant legacy plot aliases, vector-font slant/mono/fill/aspect controls, and printed handbook reference tables excluded/deferred.

---

## 9. Triage Amendments Added from `MISSING_IN_SPEC` Audit (2026-12-19)

- **REQ-CMD-006 (Recent Files MRU & Help Menu):** `File -> Recent Files` MRU submenu (`QSettings`) and `Help -> About` menu. *(Implemented.)*
- **REQ-CMD-020 (Amendment — Standalone Connectivity Check):** `Design -> Check Outlet Connectivity` standalone command alongside `Design -> Design`. *(Implemented.)*
- **REQ-CMD-021 (Amendment — 4 Tabular Hydraulic Reports):** Adds `Zone Design Full`, `Zone Design Pipe Report`, `Mainline Design Full`, and `Mainline Design Pipe Report` (`Standalone Tutorials` §1.1.4.5 Fig 4-3 & §1.1.6.8). *(Implemented in `hydraulic_reports.cpp`, `design_dialogs.cpp`, `main_window.cpp`.)*
- **REQ-CMD-024 (`User Tools -> Customize`):** External program launcher persisted in `QSettings`. *(Implemented in M10.)*
- **REQ-CALC-002 (Amendment — Verbatim 15-Row Smooth-Pipe `C` Table & `DES 602`):** `FQHelp` Appendix C §6.4 (`13→137.2, 16→137.8, 19→138.8, 25→140.0, 32→141.2, 40→143.0, 50→144.4, 65→146.0, 80→147.2, 100→148.0, 125→148.6, 155→149.0, 190→149.3, 225→149.5, 300→150.0`) and `FQHelp` §6.12.3 `DES 602` (under-pressurized PRV leaves zone pressures unadjusted with warning). *(Implemented.)*
- **REQ-CALC-004 (Amendment — `REF-VAR-01` Outlet Variation %):** `(Max - Min) / Max × 100` per `IRRICAD_Standalone_Tutorials` Fig 4-2 / Fig 4-10 / Fig 4-28 (`0.0` for uniform zero, negative max, `min > max`, or non-finite values). *(Implemented.)*
- **REQ-PERS-001 / REQ-PERS-007 (Amendment — `laborHours` `#LHRS#` & `mileage` `#MILE#`):** Persisted in `design_details` (`labor_hours`, `mileage`) and substituted by `evaluateTitleBlockTemplate`. *(Implemented.)*
- **REQ-DOM-011 (Amendment — `DEC-19`):** `Warehouse Code` ≤ 32 chars, `Label` uncapped, `Symbol Size` `1–10`.
- **Section 7.2 Numbering Closure:** Active validation rules are `REQ-VAL-001`–`REQ-VAL-010` (closing prior `REQ-VAL-011`/`012` heading gap); additional warning notes (`INPT 7` `>150°` variable arc, `INPT 8` cosmetic fixed arc, `DES 498` `6–7 m` pump suction allowance, `Autohead` spacing/arc warnings, valve-under-head corner note, coplanar junction depth, catalog link status colors, `Check Label Length`/`Move Tolerance`/`****` placeholder, independent pressure-limit marker move/delete) are tracked as targeted enhancements under `REQ-VAL-009` / `REQ-CALC-006` / `REQ-PERS-007`.
