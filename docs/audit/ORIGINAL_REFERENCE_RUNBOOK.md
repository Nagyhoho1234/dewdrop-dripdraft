# Original Reference Software Verification Runbook

This runbook covers **only** the remaining `NOT_VERIFIED` numerical/behavioral hypotheses that could not be resolved from `FQHelp/full_text.md` or the `IRRICAD_Standalone_Tutorials` screenshots (`Fig 4-2`, `Fig 4-3`, `Fig 4-4`, `Fig 4-10`).

> **Already Document-Verified (No Manual Run Needed):**
> - `REF-VAR-01` (`Outlet Variation % = (Max - Min) / Max × 100`): verified from Tutorial `Fig 4-2` (`page_0016_fig_01.png`: `(55.07−44.77)/55.07 = 18.70%`), `Fig 4-10` (`page_0023_fig_01.png`: `(30.27−26.64)/30.27 = 11.99%`), and lines `2017–2019` / `2191–2193`.
> - `REF-VER-06` (Under-pressurized PRV `DES 602`): verified from `FQHelp` §6.12.3 `DES 602` (`lines 27594–27600`: leaves zone pressures unadjusted with warning).

---

## Case 1 — `REF-VER-01`: SI Hazen-Williams Prefactor & 3D Pipe Length

- **Starting Design:** New Metric project (`Units: Metric`, `Design Size: Medium`, flat `Z = 0` except step 1c).
- **Inputs & Components:**
  - Water Supply: `Head = 50.000 m`, `Static Head = 50.000 m`, `Max Flow = 10.000 L/s` at `(0.0, 0.0)`.
  - Fixed Pipe `P1`: `Actual Internal Dia = 25.000 mm`, `Hazen-Williams C = 140.0`, `Computer Sized = OFF`.
  - Fixed Pipe `P2`: `Actual Internal Dia = 40.000 mm`, `Hazen-Williams C = 143.0`, `Computer Sized = OFF`.
  - Control Valve: `0 headloss` (or record valve loss separately).
  - Demand Point `D1`: `Nominal Flow = 0.500 L/s (1800.0 L/h)`, `Target Pressure = 30.000 m`.
  - Demand Point `D2`: `Nominal Flow = 2.000 L/s (7200.0 L/h)`, `Target Pressure = 30.000 m`.
- **Actions:**
  1. Run 1a: Connect Supply `(0,0)` -> CV `(5,0)` -> `P1` (`L = 10.000 m`) -> `D1` `(15,0)`. Run `Design -> Design`. Open `Reports -> Zone Design Full`.
  2. Run 1b: Replace `P1`/`D1` with `P2` (`L = 50.000 m`) -> `D2` `(55,0)`. Run `Design -> Design`. Open `Reports -> Zone Design Full`.
  3. Run 1c: Set node elevations `CV = 0.000 m`, `D1 = 6.000 m`, horizontal pipe `P1` length `8.000 m`. Run `Design -> Design`. Open `Reports -> Zone Design Full` & `Pipe Report`.

| Subcase | Field to Record | Unit / Precision | Original Software Output |
|---|---|---|---|
| 1a | `P1` friction headloss (excl. valve loss) | `m` (4 dec.) | |
| 1b | `P2` friction headloss (excl. valve loss) | `m` (4 dec.) | |
| 1c | `P1` hydraulic pipe length (`2D` vs `3D`) | `m` (4 dec.) | |
| 1c | `P1` friction headloss (excl. `6.000 m` elev. head) | `m` (4 dec.) | |

---

## Case 2 — `REF-VER-02`: Single-Outlet Precipitation Intensity

- **Starting Design:** New Metric project with `Tutorial` catalog loaded.
- **Inputs & Components:**
  - Outlet A: `Q = 1000.0 L/h`, `Radius = 5.000 m`, `Arc = 360.0°`.
  - Outlet B: `Q = 250.0 L/h`, `Radius = 5.000 m`, `Arc = 90.0°`.
- **Actions:** Open `Hydraulic -> Outlet`, enter each parameter pair, read the `Intensity` field shown in the dialog before placing.

| Subcase | Field to Record | Unit / Precision | Original Software Output |
|---|---|---|---|
| 2a | Outlet A `Intensity` (`360°`) | `mm/h` (2 dec.) | |
| 2b | Outlet B `Intensity` (`90°`) | `mm/h` (2 dec.) | |

---

## Case 3 — `REF-VER-03`: Least-Squares Required Valve Pressure & PRV Exclusion

- **Starting Design:** New Metric project, flat `Z = 0`, 1 Control Valve (`Zone no. 1`).
- **Inputs & Components:**
  - Branch 1 (unregulated): `Demand Point 1`, `H_nom = 20.000 m`, pipe headloss `CV->D1 ≈ 1.000 m`.
  - Branch 2 (unregulated): `Demand Point 2`, `H_nom = 20.000 m`, pipe headloss `CV->D2 ≈ 2.000 m`.
  - Branch 3 (unregulated): `Demand Point 3`, `H_nom = 20.000 m`, pipe headloss `CV->D3 ≈ 3.000 m`.
  - Branch 4 (added in 3b): Inline PRV (`Set Pressure = 18.000 m`) feeding `Demand Point 4` (`H_nom = 30.000 m`).
- **Actions:**
  1. Run 3a (Branches 1–3 only): `Design -> Design` -> `Reports -> Zone Design Summary`. Record `Required Valve Pressure (D/S)` and exact pipe headlosses `CV->D1/D2/D3`.
  2. Run 3b (add Branch 4 with PRV): `Design -> Design` -> `Reports -> Zone Design Summary`. Record `Required Valve Pressure (D/S)`.

| Subcase | Field to Record | Unit / Precision | Original Software Output |
|---|---|---|---|
| 3a | Actual `dH` `CV->D1`, `CV->D2`, `CV->D3` | `m` (3 dec.) | |
| 3a | `Required Valve Pressure (D/S)` | `m` (3 dec.) | |
| 3b | `Required Valve Pressure (D/S)` (with PRV branch) | `m` (3 dec.) | |
| 3b | Any warnings emitted | Exact text | |

---

## Case 4 — `REF-VER-04`: Smooth-Pipe Roughness `C` & Riser Equivalent-Length Headloss

- **Starting Design:** New Metric project, flat `Z = 0`, single outlet zone (`Q = 0.250 L/s = 900.0 L/h`).
- **Inputs & Components:**
  - Outlet Connector (riser): `HL Equiv. Length = 1.500 m`, `Equiv. Length Diameter = 22.000 mm` (midpoint between Appendix C `19 mm -> 138.8` and `25 mm -> 140.0`), `Height Above Ground = 0.300 m`.
- **Actions:** Connect Supply -> CV -> fixed large pipe (negligible loss) -> Outlet with riser. Run `Design -> Design` -> `Reports -> Zone Design Full`.

| Subcase | Field to Record | Unit / Precision | Original Software Output |
|---|---|---|---|
| 4a | `Out Loss` (riser friction loss) | `m` (4 dec.) | |
| 4a | Elevation change across riser | `m` (3 dec.) | |
| 4a | Total pressure drop across riser | `m` (4 dec.) | |

---

## Case 5 — `REF-VER-05`: Equivalent-Diameter Pipe-Sizing Tie-Break Order

- **Starting Design:** New Metric project with two enabled `Zone` (`Z`) pipes having **identical** `Actual Internal Diameter = 25.000 mm` and `C = 140.0`, `maxZonePipeVelocityMs = 2.0 m/s`:
  - Candidate `PIPE_Z_CHEAP_HI`: `Wholesale = $1.00/m`, `Allowable Pressure = 100.0 m`, listed **second** in catalog order.
  - Candidate `PIPE_Z_PRICEY_LO`: `Wholesale = $2.00/m`, `Allowable Pressure = 60.0 m`, listed **first** in catalog order.
- **Actions:**
  1. Run 5a: Single computer-sized zone pipe carrying `0.500 L/s` (`v = 1.019 m/s <= 2.0 m/s`). Run `Design -> Design`. Record selected pipe ID.
  2. Run 5b: Set both pipes to `Wholesale = $1.50/m`; keep `Allowable Pressure` `60.0 m` vs `100.0 m` (working pressure `40.0 m`). Re-run `Design -> Design`. Record selected pipe ID.

| Subcase | Field to Record | Precision | Original Software Output |
|---|---|---|---|
| 5a | Selected pipe ID (price vs catalog order) | Exact ID | |
| 5b | Selected pipe ID (pressure class tie-break) | Exact ID | |
