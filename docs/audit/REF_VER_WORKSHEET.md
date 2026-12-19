# Reference-Output Verification Worksheet (`REF-VER-01`–`REF-VER-06` & `REF-VAR-01`)

> **Status Policy:** Under the release audit remediation rules, **no** `REF-VER` item may be marked `VERIFIED` based solely on standard formulas, code review, self-generated expectations, or absence of crashes. Items lacking original reference software outputs remain strictly **`NOT_VERIFIED`**.
> Automated regression harness: [`tests/acceptance/test_ref_ver_verification.cpp`](../../tests/acceptance/test_ref_ver_verification.cpp) | Stored inputs: [`testdata/ref_ver/ref_ver_cases.json`](../../testdata/ref_ver/ref_ver_cases.json).

## Summary Matrix

| ID | Decision | Current Status | Code Location | Known Conflict / Finding |
|---|---|---|---|---|
| `REF-VER-01` | `DEC-02` | `NOT_VERIFIED` | `src/core/hydraulics_models.cpp` (`computeHazenWilliamsHeadlossM`) | `FQHelp` does not publish the exact SI prefactor (`10.674` vs `10.65`–`10.68`). |
| `REF-VER-02` | `DEC-03` | `NOT_VERIFIED` | `src/core/curve_fitting.cpp` (`computeSingleOutletIntensityMmh`) | `FQHelp` omits the explicit single-outlet intensity denominator. |
| `REF-VER-03` | `DEC-04` | `NOT_VERIFIED` | `src/core/hydraulics_models.cpp` (`computeRequiredValvePressureLs`) | `FQHelp` omits exact least-squares weights and PRV-exclusion formula. |
| `REF-VER-04` | `DEC-06` | `NOT_VERIFIED` (table fixed) | `src/core/hydraulics_models.cpp` (`kSmoothPipeRoughnessTable`) | Table updated from 13-row (off by up to `-2.2`) to verbatim 15-row `FQHelp` Appendix C §6.4 (`13→137.2` .. `300→150.0`). End-to-end riser loss parity awaits reference run. |
| `REF-VER-05` | `DEC-07` | `DEFAULTS_ALIGNED` (runtime tie-break `NOT_VERIFIED`) | `include/irrigation/contracts/project.hpp` (`DesignParameters`) | Defaults updated per `FQHelp` Fig 5-117/5-119 (`2.0 m/s`, `1.5 m/s`, `1000`, `0.001`). Tie-break parity awaits reference run. |
| `REF-VER-06` | `DEC-09` | `DOCUMENT_VERIFIED` | `src/core/hydraulics_models.cpp` (`evaluateInlinePrv`), `src/core/hydraulic_engine.cpp` | Resolved per `FQHelp` §2.4.9 & §6.12.3 `DES 602` (lines 27594–27600): insufficient upstream pressure emits `DES 602` warning and leaves pressures throughout the zone unadjusted. |
| `REF-VAR-01` | `DEC-05` | `DOCUMENT_VERIFIED` | `src/core/hydraulics_models.cpp` (`computeOutletVariationPct`), `src/core/hydraulic_engine.cpp` | Resolved per Tutorial `Fig 4-2` (`page_0016_fig_01.png`), `Fig 4-10` (`page_0023_fig_01.png`), & lines 2017–2019/2191–2193: `(Max - Min) / Max × 100`. |

> **Manual Execution Runbook:** The remaining 5 `NOT_VERIFIED` cases (`REF-VER-01`–`05`) are consolidated in [`ORIGINAL_REFERENCE_RUNBOOK.md`](ORIGINAL_REFERENCE_RUNBOOK.md).

## Harvested Tutorial Screenshot Evidence
- **Fig 4-2 (`page_0016_fig_01.png`, AT-01):** `Zone Head (D/S) = 54.77 psi`, `(U/S) = 56.89 psi`, `Total Zone Flow = 7.46 US gpm`, `Valve Headloss = 2.12 psi`, `Allowable Pressure = 44.77–55.07 psi` (`18.70%`), `Allowable Flow = 425.17–469.93 US gph` (`9.52%`), `Actual Pressure = 45.19 psi` (`0.00%`).
- **Fig 4-3 (`page_0016_fig_02.png`, AT-01 Full):** `0.75" PV2`, `L = 329.5 ft`, `Flow = 7.5 US gpm`, `Vel = 3.5 ft/s`, `Headloss = 9.58 psi`.
- **Fig 4-4 (`page_0017_fig_01.png`, AT-01 Duty):** `Pressure = 58.32 psi`, `Flow = 7.46 US gpm`, `On 1:0:0`, `Off 1:1:0`.
- **Fig 4-10 (`page_0023_fig_01.png`, AT-02):** `Zone Head (D/S) = 27.80 psi`, `(U/S) = 28.53 psi`, `Total Zone Flow = 1.83 US gpm`, `Valve Headloss = 0.72 psi`, `Allowable Pressure = 26.64–30.27 psi` (`11.99%`), `Allowable Flow = 26.09–28.83 US gph` (`9.52%`), `Actual Pressure = 26.92 psi` (`0.01%`).
*(These screenshots confirm `REF-VAR-01`, but omit `PV2` internal diameter/`C`, intensity denominator, least-squares formula, riser loss breakdown, and pipe tie-break order — so `REF-VER-01`–`05` remain `NOT_VERIFIED`.)*

---

## Manual Reference Software Test Worksheets

Run each scenario identically in the original reference software (unavailable in this offline remediation environment) and record the exact reported values in the **Reference Output** column. Update `testdata/ref_ver/ref_ver_cases.json` and file a defect for every deviation exceeding the stated tolerance.

### 1. `REF-VER-01` — SI Hazen-Williams & 3D Pipe Length (`NOT_VERIFIED`)
- **Hypothesis:** `h_f = 10.674 * L_3D * |Q|^1.852 * C^-1.852 * d^-4.8704`.
- **Tolerance:** `±0.5%` relative or `±0.001 m` absolute (whichever is larger).
- **Manual Steps:**
  1. Create a flat single-pipe mainline: Supply -> 10.0 m pipe (`d_act = 25.0 mm`, `C = 140.0`) -> Demand Point `Q = 0.5 L/s (0.0005 m³/s)`. Record friction headloss.
  2. Repeat with `L = 50.0 m`, `d_act = 40.0 mm`, `C = 143.0`, `Q = 2.0 L/s`.
  3. Add a `6.0 m` elevation change over an `8.0 m` horizontal pipe (`L_3D = 10.0 m`) and record reported pipe length and friction loss.
  - Expected `IrrigationApp` values: `0.5532 m`, `3.5128 m`, `L_3D = 10.000 m`.
  - Reference Output: `[PENDING — NOT RUN]`

### 2. `REF-VER-02` — Single-Outlet Intensity (`NOT_VERIFIED`)
- **Hypothesis:** `I (mm/h) = Q (L/h) / (pi * R^2 * arc_deg / 360)`.
- **Tolerance:** `±0.5%` relative or `±0.05 mm/h`.
- **Manual Steps:**
  1. Create a `360°` sprinkler with `Q = 1000 L/h` and `R = 5.0 m`. Record reported intensity.
  2. Create a `90°` quarter-circle sprinkler with `Q = 250 L/h` and `R = 5.0 m`. Record reported intensity.
  - Expected `IrrigationApp` value: `12.73 mm/h` for both.
  - Reference Output: `[PENDING — NOT RUN]`

### 3. `REF-VER-03` — Required Valve Pressure Least Squares (`NOT_VERIFIED`)
- **Hypothesis:** `H_req,valve,DS = mean(H_nom,i + dH_valve->i)` over unregulated downstream outlets, excluding PRV-regulated branches.
- **Tolerance:** `±0.01 m`.
- **Manual Steps:**
  1. Configure a zone with three unregulated outlets having `H_nom = 20.0 m` and drops `1.0 m`, `2.0 m`, `3.0 m`. Record required valve downstream pressure.
  2. Add a PRV-regulated branch downstream with a higher pressure requirement and verify whether the valve target changes.
  - Expected `IrrigationApp` value: `22.00 m` (PRV branch excluded).
  - Reference Output: `[PENDING — NOT RUN]`

### 4. `REF-VER-04` — Smooth-Pipe Roughness `C` & Riser Head Change (`NOT_VERIFIED`)
- **Hypothesis:** Linear interpolation of verbatim 15-row `FQHelp` Appendix C §6.4 table (`13 mm → 137.2` through `300 mm → 150.0`), clamped at ends.
- **Tolerance:** `±0.01` in `C`, `±0.005 m` in riser head change.
- **Manual Steps:**
  1. Configure an outlet connector with `HL Equiv. Length = 1.5 m`, `Equiv. Length Diameter = 22.0 mm` (midpoint between `19→138.8` and `25→140.0`, expected `C = 139.4`), `Height Above Ground = 0.3 m`, and `Q = 0.25 L/s`.
  2. Run Design and inspect riser friction + elevation headloss.
  - Reference Output: `[PENDING — NOT RUN]`

### 5. `REF-VER-05` — Pipe-Sizing Defaults & Tie-Breaking (`DEFAULTS_ALIGNED` / tie-break `NOT_VERIFIED`)
- **Documented Defaults (`FQHelp` Fig 5-117 & Fig 5-119):**
  - `maxZonePipeVelocityMs = 2.0 m/s`
  - `maxMainlinePipeVelocityMs = 1.5 m/s`
  - `maxVelocityIterations = 1000`
  - `mainlineAnalysisFactor = 0.001`
- **Manual Steps:** Verify tie-breaking order when two pipes have identical internal diameter (cost -> pressure class -> ID) regardless of catalog order.
  - Reference Output: `[PENDING — NOT RUN]`

### 6. `REF-VER-06` — Under-Pressurized PRV (`CONFLICT_NOT_VERIFIED`)
- **Conflict:** `DEC-09` treats an under-pressurized PRV as passive/fully open (applying friction/intercept loss and clamping downstream head below upstream head with a warning). `FQHelp` `DES 602` (`lines 27594–27600`) states zone pressures are left unadjusted.
- **Manual Steps:**
  1. Place an inline PRV set to `25.0 m` on a branch where upstream head is `20.0 m`.
  2. Record the emitted warning text and exact downstream head in the reference report.
  - Resolution Needed: Product-owner decision between `DEC-09` passive-loss behavior and `DES 602` unadjusted behavior.
  - Reference Output: `[PENDING — NOT RUN]`

### 7. `REF-VAR-01` — Outlet Variation (%) Formula (`DEFECT_NOT_VERIFIED`)
- **Observed Discrepancy:**
  - Tutorial screenshots (`page_0016_fig_01.png` Fig 4-2, `page_0023_fig_01.png` Fig 4-10): `(Max - Min) / Max × 100`
  - Current `src/core/hydraulic_engine.cpp:2324-2330`: `(Max - Min) / Nominal × 100`
- **Numeric Example:** `Nominal = 21.0 m`, `Min = 20.0 m`, `Max = 22.0 m`:
  - `(Max - Min) / Max × 100 = 9.09%`
  - `(Max - Min) / Nominal × 100 = 9.52%`
- **Resolution Needed:** Confirm denominator (`Max` vs `Nominal`) against original reference software Design Summary output or record an intentional deviation decision.
