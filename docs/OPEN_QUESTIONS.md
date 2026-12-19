# Open Questions Archive (All Resolved — CLOSED)

All 18 previously open questions (`OQ-01` through `OQ-18`) have been resolved and recorded in [`DECISIONS.md`](DECISIONS.md).

> **Status Policy:** Every question below is **`CLOSED`**. Do not reopen resolved product-scope decisions during later milestones. Items marked **`UNVERIFIED_AGAINST_REFERENCE`** are provisional implementation hypotheses (not open questions) tracked independently under [`DECISIONS.md` Section 3](DECISIONS.md#3-separate-reference-output-verification-backlog-non-blocking).

## Summary Index

| ID | Area | Status | Decision Record | Verification Tag | Impacted Milestones |
|---|---|---|---|---|---|
| `OQ-01` | Scope / Domain | **CLOSED** | [`DEC-01`](DECISIONS.md#dec-01-oq-01) | Product Decision | M4, M6, M8 |
| `OQ-02` | Hydraulics | **CLOSED** | [`DEC-02`](DECISIONS.md#dec-02-oq-02) | `UNVERIFIED_AGAINST_REFERENCE` | M6 |
| `OQ-03` | Hydraulics / UI | **CLOSED** | [`DEC-03`](DECISIONS.md#dec-03-oq-03) | `UNVERIFIED_AGAINST_REFERENCE` | M2, M4 |
| `OQ-04` | Hydraulics | **CLOSED** | [`DEC-04`](DECISIONS.md#dec-04-oq-04) | `UNVERIFIED_AGAINST_REFERENCE` | M6 |
| `OQ-05` | Hydraulics / Reports | **CLOSED** | [`DEC-05`](DECISIONS.md#dec-05-oq-05) | Product Decision | M6, M7 |
| `OQ-06` | Hydraulics | **CLOSED** | [`DEC-06`](DECISIONS.md#dec-06-oq-06) | `UNVERIFIED_AGAINST_REFERENCE` | M6 |
| `OQ-07` | Pipe Sizing | **CLOSED** | [`DEC-07`](DECISIONS.md#dec-07-oq-07) | `UNVERIFIED_AGAINST_REFERENCE` (numerical defaults only) | M6 |
| `OQ-08` | Elevations | **CLOSED** | [`DEC-08`](DECISIONS.md#dec-08-oq-08) | Product Decision | M5, M6 |
| `OQ-09` | Hydraulics | **CLOSED** | [`DEC-09`](DECISIONS.md#dec-09-oq-09) | `UNVERIFIED_AGAINST_REFERENCE` | M6 |
| `OQ-10` | Areas / Reports | **CLOSED** | [`DEC-10`](DECISIONS.md#dec-10-oq-10) | Product Decision | M5, M7 |
| `OQ-11` | Costing / Reports | **CLOSED** | [`DEC-11`](DECISIONS.md#dec-11-oq-11) | Product Decision | M8 |
| `OQ-12` | Costing / BOM | **CLOSED** | [`DEC-12`](DECISIONS.md#dec-12-oq-12) | Product Decision | M2, M8 |
| `OQ-13` | Catalog / Schema | **CLOSED** | [`DEC-13`](DECISIONS.md#dec-13-oq-13) | Product Decision | M1, M2, M8, M9, M10 |
| `OQ-14` | Platform / I/O | **CLOSED** | [`DEC-14`](DECISIONS.md#dec-14-oq-14) | Product Decision | M3, M9, M10 |
| `OQ-15` | UX / Editing | **CLOSED** | [`DEC-15`](DECISIONS.md#dec-15-oq-15) | Product Decision | M2, M3, M4 |
| `OQ-16` | Catalog | **CLOSED** | [`DEC-16`](DECISIONS.md#dec-16-oq-16) | Product Decision | M2 |
| `OQ-17` | Fittings | **CLOSED** | [`DEC-17`](DECISIONS.md#dec-17-oq-17) | Product Decision | M2, M8 |
| `OQ-18` | UX / Conversion | **CLOSED** | [`DEC-18`](DECISIONS.md#dec-18-oq-18) | Product Decision | M3, M4 |

---

## Closed Question Records

### OQ-01: Landscape Driplines vs. Excluded Agricultural Tapes — **CLOSED**
- **Resolution:** [`DEC-01`](DECISIONS.md#dec-01-oq-01) — Exclude integral-emitter tapes/driplines from MVP (`REQ-EXCL-001`). Model drip irrigation via discrete point `Outlets` / `Demand Points`.

### OQ-02: Exact Hazen-Williams Constants & 2D vs. 3D Length in Pipe Friction — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE`)
- **Resolution:** [`DEC-02`](DECISIONS.md#dec-02-oq-02) — Standard SI Hazen-Williams ($10.674 \cdot L \cdot Q^{1.852} \cdot C^{-1.852} \cdot d^{-4.8704}$) using 3D pipe length $L_{3D}$. Reference check tracked as `REF-VER-01`.

### OQ-03: Single-Outlet `Intensity` Dialog Formula — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE`)
- **Resolution:** [`DEC-03`](DECISIONS.md#dec-03-oq-03) — Outlet flow divided by wetted sector area ($\pi R^2 \cdot \theta / 360$). Reference check tracked as `REF-VER-02`.

### OQ-04: Least-Squares Required Downstream Control Valve Pressure — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE`)
- **Resolution:** [`DEC-04`](DECISIONS.md#dec-04-oq-04) — Unweighted least squares over unregulated downstream outlets, excluding PRV-regulated branches. Reference check tracked as `REF-VER-03`.

### OQ-05: Allowable Pressure Window for PC (`n = 0`) Nozzles & Mixed-Outlet Zones — **CLOSED**
- **Resolution:** [`DEC-05`](DECISIONS.md#dec-05-oq-05) — For `n = 0`, use catalog `[Min Pressure, Max Pressure]` with pressure-independent flow. Validate each outlet against its own allowable limits; never substitute a primary outlet's nominal pressure for the whole zone; report `"mixed limits"` when a common envelope is not meaningful; report worst normalized deviation; nominal flow editing remains available.

### OQ-06: Reference Roughness `C` for Outlet Connector (`Riser`) Equivalent Length — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE`)
- **Resolution:** [`DEC-06`](DECISIONS.md#dec-06-oq-06) — Interpolate smooth-pipe roughness `C` from the documented table (`13 mm -> 137.2` to `300 mm -> 150.0`), clamping at endpoints. Reference check tracked as `REF-VER-04`.

### OQ-07: Velocity Pipe-Sizing Defaults & Same-Diameter Candidate Tie-Breaking — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE` on numerical defaults only)
- **Resolution:** [`DEC-07`](DECISIONS.md#dec-07-oq-07) — Provisional defaults `1.5 m/s` max velocity and `20` iterations (`REF-VER-05`). Explicit non-converged result required on non-convergence. Tie-break hydraulically equivalent eligible candidates by: (1) lowest cost under active pricing basis, (2) lowest sufficient allowable-pressure class, (3) stable catalog ID. Display sort order must not affect selection.

### OQ-08: Digital Elevation Model (DEM) Interpolation Kernel — **CLOSED**
- **Resolution:** [`DEC-08`](DECISIONS.md#dec-08-oq-08) — Implement flat-project elevations first so terrain does not block initial hydraulic milestones. Later implement constrained Delaunay/TIN interpolation respecting contour segments; linear interpolation inside domain; return unknown elevation with warning outside domain (no silent clamping).

### OQ-09: PRV Behavior Under Insufficient Upstream Pressure — **CLOSED** (`UNVERIFIED_AGAINST_REFERENCE`)
- **Resolution:** [`DEC-09`](DECISIONS.md#dec-09-oq-09) — Behave passively/fully open, subtract applicable losses ($K Q^n + C$, clamped $\le P_{\text{set}}$), and emit a warning. Reference check tracked as `REF-VER-06`.

### OQ-10: Multi-Zone `Contrib. Area` Partitioning in `Water Requirements` Report — **CLOSED**
- **Resolution:** [`DEC-10`](DECISIONS.md#dec-10-oq-10) — Partition shared contributing area proportionally by zone flow.

### OQ-11: Applicability of `Supplier Code Multipliers` to `BOM with Costs` — **CLOSED**
- **Resolution:** [`DEC-11`](DECISIONS.md#dec-11-oq-11) — Support `Wholesale`, `Retail`, and `Multiplier` pricing consistently and display the active pricing basis in the report header.

### OQ-12: Cost Calculation Basis When Pipe `Roll / Length > 0` — **CLOSED**
- **Resolution:** [`DEC-12`](DECISIONS.md#dec-12-oq-12) — Explicit `price_basis` field (`per_length` / `per_roll`, legacy default `per_length`). Apply allowances and required rounding first, compute whole rolls/sticks, then charge `roll_count × roll_length × per_length_price` (or `roll_count × per_roll_price`).

### OQ-13: Catalog Storage Format, Serialization & Minor Edge Rules — **CLOSED**
- **Resolution:** [`DEC-13`](DECISIONS.md#dec-13-oq-13) — Deterministic versioned JSON for projects, SQLite with stable IDs and schema migrations for catalogs, SI units internally, structured connection codes, no nozzle assemblies in MVP, deferred label arithmetic, large binaries kept as separate referenced files.

### OQ-14: Legacy Hardware & OS Integrations (OLE, Digitizer Tablets, Serial Pen Plotters) — **CLOSED**
- **Resolution:** [`DEC-14`](DECISIONS.md#dec-14-oq-14) — Defer OLE embedding, WinTab digitizers, and serial pen plotters.

### OQ-15: Multi-Step Undo/Redo in the Plan Workspace — **CLOSED**
- **Resolution:** [`DEC-15`](DECISIONS.md#dec-15-oq-15) — Implement multi-step Undo/Redo for canvas editing (and catalog editing).

### OQ-16: Linking `Outlets` to `Default Nozzle` — **CLOSED**
- **Resolution:** [`DEC-16`](DECISIONS.md#dec-16-oq-16) — Use stable unique catalog IDs rather than 10-character description prefixes.

### OQ-17: Port Orientation of Reducing `Crosses` — **CLOSED**
- **Resolution:** [`DEC-17`](DECISIONS.md#dec-17-oq-17) — `Major` ports form the opposite primary axis; `Minor` ports form the opposite perpendicular axis.

### OQ-18: Geometric-to-`Water Supply` Conversion & Hydraulic Keyboard Coordinate Entry — **CLOSED**
- **Resolution:** [`DEC-18`](DECISIONS.md#dec-18-oq-18) — Allow precise keyboard coordinate entry for both hydraulic and geometric point placement. Defer general geometric-to-hydraulic conversion until basic creation workflows work; later permit conversion of one selected point, symbol, or circle into the singleton `Water Supply` only when no supply exists.
