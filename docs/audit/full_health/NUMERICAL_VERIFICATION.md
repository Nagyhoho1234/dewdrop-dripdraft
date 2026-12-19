# Independent Numerical & Reference Verification Audit

- **Auditor:** Agent D — Numerical and Reference Verification Auditor
- **Scope:** Core hydraulic, curve-fitting, tape-iteration, BOM/costing, labeling, irrigation-area, and unit-conversion math in `C:\IrrigationApp` verified independently against first principles and primary `C:\IrriCad_RE` documentation/screenshots.
- **Independent Verification Scripts (Temp Dir):**
  - `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_d\verify_all.py`
  - `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_d\verify_extra.py`
- **Allowed Status Labels:** `PASS`, `WARN`, `FAIL`, `BLOCKED`, `NOT_RUN`, `NOT_VERIFIED`, `OUT_OF_SCOPE`
- **Disclaimer:** No `PROGRESS.md` or prior `docs\audit\*` conclusions were trusted as evidence. Every number below was recomputed independently in Python or read directly from primary source files / original `C:\IrriCad_RE` images.

---

## 1. Executive Status Summary

| Status | Count | Items |
|---|---|---|
| `PASS` | 8 | Smooth-pipe 15-row table (`hydraulics_models.cpp`), `REF-VER-06` `DES 602` threshold/zone bypass, `REF-VAR-01` `(Max-Min)/Max*100` formula vs 4 screenshots, Curve-fitting OLS / quadratic pump / PC `n=0`, `DEC-10` proportional sharing & area precip/runtime, `DEC-11`/`DEC-12` pipe takeoff & roll math, NIST unit conversion factors, `test_ref_ver_verification.cpp` internal consistency |
| `WARN` | 9 | `REF-VER-05` `demGridSizeM`/`maxContours` vs Fig 5-119, Seed catalog `C` drift vs Appendix C, `Multiplier` mode applies `retailDiscountPct`, `solveTapeLateralIteration` silent `0.05 m` fallback, `DES 499` Step-3 fallthrough, `sawTape` overwriting `mixedLimits`, `labeling.cpp` 3-dp pre-rounding & sci-notation rejection, `bom_costing.cpp` `ZoneMainlineBom` qty vs cost basis & non-junction `z=0`, `SPEC.md`/`FQHelp`/`ACCEPTANCE_TESTS.md` contradictions |
| `FAIL` | 3 | **M13 Tape `baseZ` hardcoded flat** on sloped terrain (`hydraulic_engine.cpp:1776-1782, 2469-2475`), **`CatalogGroup::Tapes` formatted as `"ea"`** (0 decimals) instead of `"m"` in BOM (`bom_costing.cpp:495, 588`), **`nominalSdrLphPer100m` missing** from `Show Flow` / `ZoneFlow` / management reports (`hydraulic_reports.cpp`, `terrain_areas.cpp`) |
| `NOT_VERIFIED` | 4 | `REF-VER-01` (exact Hazen-Williams constant/exponents & 3D length vs original software), `REF-VER-02` (single-outlet intensity denominator vs original software), `REF-VER-03` (least-squares mixed-tolerance weighting & PRV exclusion vs original software), `REF-VER-04` (runtime riser equiv-length headloss vs original software) |
| `BLOCKED` | 0 | — |
| `NOT_RUN` | 0 | — |
| `OUT_OF_SCOPE` | 0 | — |

---

## 2. Verification Matrix (Core Formulas & Reference Items)

### 2.1 `REF-VER-01` — Hazen-Williams SI Prefactor & 3D Length (`DEC-02`)
- **Status:** `NOT_VERIFIED` (analytical math `PASS`; exact original software constant unverified)
- **Severity:** `P2` (release verification blocker per `DECISIONS.md:159`)
- **Owning Module:** `src/core/hydraulics_models.cpp:68-85`, `src/core/hydraulic_engine.cpp:126`
- **Independent Python Derivation (`verify_all.py`):**
  - Derived from US Williams-Hazen $V = 1.318 C R^{0.63} S^{0.54}$ with exact exponents $1/0.54 = 1.851852$, $2.63/0.54 = 4.870370$: **$k_{\text{SI}} = 10.669917$** (`+0.0383%` diff vs code's `10.674`).
  - Derived from SI rounded $V = 0.849 C R^{0.63} S^{0.54}$: **$k_{\text{SI}} = 10.674161$** (exact match to `10.674`).
  - Derived from US pressure-loss formula $h_{f,\text{psi}} = 4.52 L_{\text{ft}} Q_{\text{gpm}}^{1.852} / (C^{1.852} d_{\text{in}}^{4.8704})$: **$k_{\text{SI}} = 10.653554$** (`+0.1919%` diff vs `10.674`).
  - Variant `10.666`: `-0.0750%` vs `10.674`; `10.670`: `-0.0375%` vs `10.674`.
  - Checked `testdata/ref_ver/ref_ver_cases.json` samples:
    - `minimal` (`Q=0.0005 m³/s, L=10 m, d=25 mm, C=140`): JSON `0.553176 m` vs `10.674`: `0.553176 m` (diff `2.25e-07 m`); `10.666`: `0.552762 m`; exact `1.318`: `0.553933 m`.
    - `representative` (`Q=0.002 m³/s, L=50 m, d=40 mm, C=143`): JSON `3.512768 m` vs `10.674`: `3.512768 m` (diff `2.93e-07 m`); `10.666`: `3.510135 m`; exact `1.318`: `3.516908 m`.
    - `boundary_zero_flow`: `0.0 m`.
  - **Tutorial Fig 4-2/4-3 Reverse Check (`IRRICAD_Standalone_Tutorials/figures/page_0016_fig_02.png`):**
    - Pipe `0.75 PV2`, `Q = 7.46 US gpm`, `L = 329.5 ft`, `Max. Vel = 3.5 ft/s`, `Headloss = 9.58 psi`.
    - Implied internal diameter from $v = 3.5\text{ ft/s}$: **`0.933 in` (`23.70 mm`)** (consistent with 3/4" Class 200 PVC `0.936 in`, NOT Sch 40 `0.824 in` which gives `4.49 ft/s`).
    - At `d = 0.936 in` (`23.77 mm`): `v = 3.48 ft/s`, `hf(C=138.8) = 9.17 psi`, `hf(C=140.0) = 9.02 psi`, `hf(C=150.0) = 7.94 psi`. Implied `C ≈ 135.6` for `hf = 9.58 psi` (likely slightly smaller ID ~`0.925 in` with `C = 140`, yielding `9.58 psi`!). Cannot isolate `10.674` vs `10.666` vs `10.654` without knowing the exact catalog `d` and `C` inside `Tutorial.mdb` — remains `NOT_VERIFIED`.
  - **Duplication Note (`P3`):** Prefactor `10.674` is duplicated in `hydraulics_models.cpp:83` and `hydraulic_engine.cpp:126` (`computeHazenWilliamsResistance`).
  - **3D vs 2D Elevation Consistency Bug (`P2`):** `hydraulic_engine.cpp:1612-1637` interpolates terrain elevations for ALL hydraulic nodes in memory, yet only persists `elevationM` onto `HydraulicJunctionEntity` (`1633`). Consequently, `bom_costing.cpp:210` (`getNodeElevation`) and `hydraulic_reports.cpp:958-963` (`nodeElev`) treat all non-junction nodes (`WaterSupply`, `ControlValve`, `Outlet`, `Pump`, `MiscHydraulic`) as `z = 0.0`, producing different 3D pipe lengths than the hydraulic solver on sloped sites.

### 2.2 `REF-VER-02` — Single-Outlet Intensity & Curve Fitting (`DEC-03`)
- **Status:** `NOT_VERIFIED` (single-outlet denominator vs original software); `PASS` (curve-fitting math)
- **Severity:** `P2` (release verification blocker)
- **Owning Module:** `src/core/curve_fitting.cpp:88-580`
- **Evidence & Checks:**
  - `computeSingleOutletIntensityMmh` (`curve_fitting.cpp:582-589`): computes `flowLh / (pi * R^2 * (arcDeg / 360.0))`.
    - `1000 L/h, R=5 m, 360°` → `12.732395 mm/h` (vs head-to-head square $Q/R^2 = 40.00\text{ mm/h}$, factor $\pi = 3.1416\times$).
    - `250 L/h, R=5 m, 90°` → `12.732395 mm/h` (vs $Q/R^2 = 10.00\text{ mm/h}$).
    - `R=0` → `0.0`.
  - `fitOutletPowerWithFallback` (`curve_fitting.cpp:200-260`): log-log OLS `(y = K * x^n)`; exact constant dataset (`SST <= 1e-30`) sets `n=0, K=meanY, R^2=1.0, usedConstantFallback=true`; noisy dataset with `R^2 < 0.90` falls back to constant only if `constR2 > pf.rSquared`.
  - `fitHeadloss` (`curve_fitting.cpp:382-460`): golden-section + 200-step grid scan on `C in [0, min(y) - 1e-9)` minimizing original-space SSE. Note: power fit inside `fitPowerWithFixedIntercept` (`122-186`) uses log-log OLS, while `R^2` and SSE are evaluated in **original `y`-space** (good).
  - `fitPumpCurve` (`curve_fitting.cpp:462-565`): scaled normal equations ($u = x / \max x$) solved via Gaussian elimination with partial pivoting. Independently verified on $H = -0.02 Q^2 - 0.1 Q + 45$: exact recovery to `< 1e-8`.
  - Reproduction: `python verify_all.py` & `python verify_extra.py`.

### 2.3 `REF-VER-03` — Least-Squares Required Valve Pressure & PRV Exclusion (`DEC-04`)
- **Status:** `NOT_VERIFIED` (analytical math `PASS`; mixed-tolerance weighting & PRV exclusion vs original software unverified)
- **Severity:** `P2` (release verification blocker)
- **Owning Module:** `src/core/hydraulics_models.cpp:281-291`, `src/core/hydraulic_engine.cpp:2028-2065`
- **Evidence & Checks:**
  - `FQHelp` §6.7.5 (lines 25194–25204): *"the pressure is set so the sum of the squares of the pressure difference between average and the allowable pressure at each outlet is minimized."*
  - Minimizing $\sum_{i \in U} ((H - \Delta H_i) - H_{\text{nom},i})^2$ yields exact unweighted arithmetic mean $H^* = \frac{1}{|U|}\sum_{i \in U}(H_{\text{nom},i} + \Delta H_i)$.
  - Independently verified in `verify_all.py`: `single -> 22.50 m`, `three -> 22.00 m`, `mixed_excl_prv -> 25.00 m`, empty `-> nullopt`, each confirmed strict SSE minimum.
  - Note: Whether the original software uses **unweighted** least squares or weights by allowable pressure band width (or excludes PRV-regulated branches as `hydraulic_engine.cpp:2045` does) cannot be determined from `FQHelp` alone → remains `NOT_VERIFIED`.

### 2.4 `REF-VER-04` — Smooth-Pipe Hazen-Williams `C` 15-Row Table (`DEC-06`)
- **Status:** `PASS` (table & interpolation verbatim exact); `NOT_VERIFIED` (riser runtime headloss vs original software)
- **Severity:** `P2` (riser runtime check); `P3` (seed catalog drift below)
- **Owning Module:** `src/core/hydraulics_models.cpp:19-35, 87-114`; `src/core/catalog_manager.cpp:428-436`
- **Evidence:**
  - Every single one of the 15 rows in `hydraulics_models.cpp:19-35` matches `FQHelp` Appendix C §6.4 (lines 24742–24796) verbatim:
    `13→137.2, 16→137.8, 19→138.8, 25→140.0, 32→141.2, 40→143.0, 50→144.4, 65→146.0, 80→147.2, 100→148.0, 125→148.6, 155→149.0, 190→149.3, 225→149.5, 300→150.0`.
  - Linear interpolation at midpoint `22 mm`: `138.8 + 0.5*(140.0 - 138.8) = 139.4000`. Clamps cleanly to `137.2` (`<= 13 mm`) and `150.0` (`>= 300 mm`).
  - **Finding `F-NUM-01` (`WARN`, `P3`, `catalog_manager.cpp:428-436`):** The reference *seed catalog* pipe array `kSpecs` uses linearly invented `C` values instead of Appendix C §6.4 for 4 sizes: `25 mm: 140.2` (vs `140.0`), `32 mm: 141.6` (vs `141.2`), `65 mm: 145.6` (vs `146.0`), `80 mm: 146.8` (vs `147.2`).

### 2.5 `REF-VER-05` — Factory Defaults & Velocity Pipe-Sizing Tie-Break (`DEC-07`)
- **Status:** `WARN`
- **Severity:** `P2`
- **Owning Module:** `include/irrigation/contracts/project.hpp:68-73`, `src/core/persistence.cpp:841-843`, `src/core/hydraulics_models.cpp:326-429`
- **Comparison vs Original Screenshots (`FQHelp/figures/page_0574_fig_01.png` Fig 5-117 & `page_0576_fig_01.jpg` Fig 5-119):**

| Parameter | Screenshot Default | Code Default (`project.hpp` / `persistence.cpp`) | Status |
|---|---|---|---|
| Maximum zone velocity | `2 m/s` (Fig 5-117) | `2.0` (`project.hpp:68`) | `PASS` |
| Maximum mainline velocity | `1.5 m/s` (Fig 5-117) | `1.5` (`project.hpp:69`) | `PASS` |
| Max. for Velocity (iterations) | `1000` (Fig 5-119) | `1000` (`project.hpp:70`) | `PASS` |
| Mainline analysis factor | `0.001` (Fig 5-119) | `0.001` (`project.hpp:71`) | `PASS` |
| D.E.M. Grid size | **`100`** (Fig 5-119) | **`0.0` (auto)** (`project.hpp:72`, `persistence.cpp:841`) | `WARN` |
| Max. contours for interpolation | **`100`** (Fig 5-119) | **`20`** (`project.hpp:73`, `persistence.cpp:843`) | `WARN` |
| Info delay time | `2500 ms` (Fig 5-119) | Not modeled (UI-only) | `OUT_OF_SCOPE` |

- **Tie-Break Order (`hydraulics_models.cpp:399-421`):** Deterministic and catalog-display-order-independent: (1) smallest `actualDiameterMm` within velocity limit, (2) lowest `effectiveUnitPrice`, (3) lowest sufficient `allowablePressureM`, (4) lexicographical `CatalogItemId`. Matches `DEC-07`.

### 2.6 `REF-VER-06` — Under-Pressurized Inline PRV (`DES 602`, `DEC-09`)
- **Status:** `PASS` (threshold & zone behavior); `WARN` (multi-PRV / mainline interaction edge case)
- **Severity:** `P2`
- **Owning Module:** `src/core/hydraulics_models.cpp:140-171`, `src/core/hydraulic_engine.cpp:1069, 2304-2311`
- **Evidence vs `FQHelp` §2.4.9 (lines 4088–4095) & §6.12.3 `DES 602` (lines 27594–27600):**
  - Exact threshold: `upstreamHeadM >= setPressureM + minLossM` where `minLossM = computeValveHeadlossM(|Q_m3h|, k, n, interceptC)` (returns `interceptC` at `Q = 0`).
  - Under-pressurized: emits `"DES 602: Pressure too low to operate PRV. No adjustments made."`, sets `downstreamHeadM = upstreamHeadM`, `headlossM = 0.0`, `passiveFullyOpen = true`.
  - Zone-wide unadjusted rule: `hydraulic_engine.cpp:2304-2311` re-runs `propagatePressures(..., enablePrvRegulation = false)` across the entire zone when any PRV sets `actProp.prvInsufficient = true`. Matches FQHelp verbatim: *"When this problem occurs, the pressures throughout the zone are not adjusted."*
  - **Edge-Case Note (`WARN`, `P3`):** On the **mainline** (`hydraulic_engine.cpp:2195-2210`), `actMain.prvInsufficient` is NOT checked for a full-network bypass; only the individual under-pressurized PRV becomes passive.

### 2.7 `REF-VAR-01` — Outlet Variation (%) Formula (`DEC-05`)
- **Status:** `PASS` (code matches all 4 original software screenshots)
- **Severity:** `P2` (documentation contradiction — see §3)
- **Owning Module:** `src/core/hydraulics_models.cpp:173-179`
- **Independent Recomputation Against All 4 Original Software Screenshots:**

| Screenshot Source | Min | Max | Nominal | Screenshot `%` | `(Max−Min)/Max × 100` | Error | `(Max−Min)/Nom × 100` | Error |
|---|---|---|---|---|---|---|---|---|
| Tutorial Fig 4-2 (`page_0016_fig_01.png`) Allow Flow | `425.17` | `469.93` | `447.55` | **`9.52%`** | **`9.52%`** | `+0.00` | `10.00%` | `+0.48` |
| Tutorial Fig 4-2 (`page_0016_fig_01.png`) Allow Press | `44.77` | `55.07` | `50.00` | **`18.70%`** | **`18.70%`** | `+0.00` | `20.60%` | `+1.90` |
| Tutorial Fig 4-10 (`page_0023_fig_01.png`) Allow Flow | `26.09` | `28.83` | `27.46` | **`9.52%`** | **`9.50%`** | `−0.02` | `9.98%` | `+0.46` |
| Tutorial Fig 4-10 (`page_0023_fig_01.png`) Allow Press | `26.64` | `30.27` | `28.00` | **`11.99%`** | **`11.99%`** | `+0.00` | `12.96%` | `+0.97` |
| Tutorial Fig 4-28 (`page_0040_fig_01.png`) Allow Press | `12.00` | `13.80` | `12.00` | **`13.04%`** | **`13.04%`** | `+0.00` | `15.00%` | `+1.96` |
| Tutorial Fig 4-28 (`page_0040_fig_01.png`) Actual Press | `12.00` | `13.22` | `12.00` | **`9.28%`** | **`9.23%`** | `−0.05` | `10.17%` | `+0.89` |
| Orchard Fig SM 8 (`page_0008_fig_01.png`) Allow Flow | `12.90` | `14.26` | `13.58` | **`9.52%`** | **`9.54%`** | `+0.02` | `10.01%` | `+0.49` |
| Orchard Fig SM 8 (`page_0008_fig_01.png`) Actual Flow | `13.01` | `14.20` | `13.58` | **`8.42%`** | **`8.38%`** | `−0.04` | `8.76%` | `+0.34` |
| Orchard Fig SM 8 (`page_0008_fig_01.png`) Allow Press | `16.44` | `20.70` | `18.50` | **`20.59%`** | **`20.58%`** | `−0.01` | `23.03%` | `+2.44` |
| Orchard Fig SM 8 (`page_0008_fig_01.png`) Actual Press | `16.74` | `20.50` | `18.50` | **`18.33%`** | **`18.34%`** | `+0.01` | `20.32%` | `+1.99` |

- Edge cases in `computeOutletVariationPct` (`hydraulics_models.cpp:173-179`): returns `0.0` for uniform `(0, 0)`, `maxValue <= 0`, `maxValue < minValue`, or non-finite inputs.
- **Note on `AT-01` (`OUT-LAWN-POPUP`, `±3.8%`, `n=0.5`):** `lo = 0.962² = 0.9254`, `hi = 1.038² = 1.0774`. Under `(Max-Min)/Max`, allowable variation is **`14.11%`** (NOT `15.20%`, which was `(Max-Min)/Nom`).

### 2.8 Milestone 13 — `solveTapeLateralIteration` & Zone Coupling (`REQ-CALC-010`)
- **Status:** `FAIL` (3 concrete defects: flat `baseZ`, `Nominal SDR` absent from reports/`Show Flow`, BOM `"ea"` unit; discrete solver math itself is exact)
- **Severity:** **`P1`** (flat `baseZ` corrupts sloped drip-tape hydraulics!) / **`P2`** (missing SDR & wrong BOM unit)
- **Owning Modules:** `src/core/hydraulics_models.cpp:431-636`, `src/core/hydraulic_engine.cpp:1757-1797, 2430-2496`
- **Independent Python Solver Verification (`verify_all.py`):**
  - Eurodrip `1.7 L/h @ 0.4 m` (`FQHelp/figures/page_0200_fig_01.png` Fig 3-8): `q(10 m) = 0.469 × 10^0.56 = 1.7028 L/h`; `Nominal SDR = (100/0.4)*1.7 = 425.00 L/h/100m` (`425.71` from exact `K*10^n`).
  - Discrete mass balance error: `0.0` to `1.4e-20 m³/s` (machine precision exact).
  - Emitter barb loss formula: $h_b = K_d v^2 / (2g)$ using upstream cumulative flow $q_{\text{cum}}$. Sensitivity on 100 m flat lateral (`H_in = 10 m`): `Kd=0.0 → Q=0.10798 L/s (var 19.81%)`, `Kd=0.5 → 0.10352 L/s (27.72%)`, `Kd=1.0 → 0.09967 L/s (34.27%)`, `Kd=2.0 → 0.09333 L/s (44.50%)`.
  - Unreachable uphill head (`100 m, +15 m, H_in = 10 m`): `converged = False` → `DES 557` (`totalFlowLs = 0.0`).
- **Concrete Findings:**
  1. **`F-NUM-02` (`FAIL`, `P1`, `hydraulic_engine.cpp:1776-1782` & `2469-2475`):** **`baseZ` hardcoded flat along every tape lateral!** Both Step 1 and Step 3 push `Point3D{vp.x, vp.y, baseZ}` using only the *start node's* elevation for EVERY vertex of the tape, completely ignoring terrain slope/contours/DEM along the lateral! Quantified error on the 30.05 m bent lateral from `test_tapes_m13_acceptance.cpp` (`H_in = 10 m`):
     - Flat (`baseZ` bug): `P = [9.885, 9.996] m`, **`var = 1.11%`**, `Q = 0.03530 L/s`
     - True `+2%` uphill: `P = [9.290, 9.988] m`, **`var = 6.99%`**, `Q = 0.03470 L/s` (`6.3×` variation error!)
     - True `+5%` uphill: `P = [8.398, 9.976] m`, **`var = 15.81%`**, `Q = 0.03377 L/s` (`14.2×` variation error!)
     - True `-5%` downhill: `P = [10.015, 11.371] m`, **`var = 11.93%`**, `Q = 0.03677 L/s`
     - **Repro:** Place a tape lateral across sloped contours in a project and call `HydraulicDesignEngine::runDesign`; inspect `tape.hydraulicResult->minEmitterPressureM` / `maxEmitterPressureM` — identical to a flat lateral.
  2. **`F-NUM-03` (`FAIL`, `P2`, `hydraulic_reports.cpp`, `terrain_areas.cpp`):** **`nominalSdrLphPer100m` is completely unconsumed in `Show Flow`, `ZoneFlow`, and all management reports.** Searching both `src/core/hydraulic_reports.cpp` and `src/core/terrain_areas.cpp` for `Tape`, `SDR`, or `nominalSdr` returns **0 matches**. Directly contradicts `FQHelp` §3.8.2 (lines 8657–8660) and `docs/M13_TAPE_MATRIX.md:20`.
  3. **`F-NUM-04` (`WARN`, `P2`, `hydraulic_engine.cpp:1757, 2430-2436`):** `DES 499` (tape directly connected to control valve) emits an `Error` diagnostic in Step 1 and `continue`s without setting `hardValidationError`, AND Step 3 (`2430-2436`) does not guard against `tapeEnt->startNodeId == cv.base.uid`, so Step 3 still solves and persists `hydraulicResult` on the forbidden tape.
  4. **`F-NUM-05` (`WARN`, `P2`, `hydraulics_models.cpp:595-597`):** `solveTapeLateralIteration` silently accepts up to **`0.05 m` (5 cm)** inlet-head residual as `converged = true` when the primary `1e-4 m` tolerance is not reached within `maxIterations` (hardcoded to `200` at `hydraulic_engine.cpp:1787, 2478`).
  5. **`F-NUM-06` (`WARN`, `P3`, `hydraulic_engine.cpp:2491-2496`):** When `sawTape == true` in a zone with `mixedLimits == true` (lines 2404–2410), the `sawTape` block unconditionally overwrites `minActualOutletPressureM`, `maxActualOutletPressureM`, and `actualVariationPct`, breaking the `"mixed limits"` invariant.

### 2.9 BOM Takeoff, Rounding & Pricing (`DEC-11`, `DEC-12`)
- **Status:** `FAIL` (`CatalogGroup::Tapes` unit/rounding defect); `PASS` (`PipeTakeoffCalculation` math)
- **Severity:** **`P2`**
- **Owning Module:** `src/core/bom_costing.cpp:28-66, 210, 495, 578-588, 787`; `src/core/hydraulics_models.cpp:293-324`
- **Concrete Findings:**
  1. **`F-NUM-07` (`FAIL`, `P2`, `bom_costing.cpp:495, 588`):** `accumulateEntityIntoBucket` accumulates `TapeEntity` **length in meters** (`len3d`) under `CatalogGroup::Tapes`, yet `buildBomLines()` only checks `CatalogGroup::Pipes` and `CatalogGroup::Wires` (`588`)! `CatalogGroup::Tapes` falls into the `else` branch with `unitLabel = "ea"`, which `formatBomQuantity` formats with `formatFixed(qty, 0)` (integer rounding, no unit conversion to `ft` in US mode!).
     - **Repro:** Run `BomCostingEngine::generateBomReport(BomReportKind::BomWithCosts, proj)` on a project with a 30.5 m tape in US units; the line item displays `31 ea` instead of `100.07 ft`.
  2. **`F-NUM-08` (`WARN`, `P2`, `bom_costing.cpp:49, 578, 787`):** In `ZoneMainlineBom` (`useZoneRounding = true`), `line.quantity` is `calc.zoneRoundedLengthM` (half-up `std::floor(l1 + 0.5)` ignoring `roundingStepM`), whereas `line.extendedPrice` is `calc.extendedCost` computed from `l2 = ceil(l1 / step) * step` and whole rolls! Quantity × unit price will not equal extended price when `roundingStepM > 0` or `rollLengthM > 0`.
  3. **`F-NUM-09` (`WARN`, `P3`, `hydraulics_models.cpp:302-321`):** In `Multiplier` pricing mode, `computeEffectiveCatalogUnitPrice` unconditionally multiplies by `(1.0 - params.retailDiscountPct / 100.0)` at line 319 — even when `sup->basePrice == BasePriceType::Wholesale`. Needs explicit confirmation whether retail discount should apply to wholesale-based multiplier entries.
  4. **`PipeTakeoffCalculation` Verification (`PASS`):** Order matches `DEC-12`: `l1 = raw * (1 + allowPct/100)` → `l2 = ceil(l1 / step - 1e-12) * step` → `rolls = ceil(l2 / rollLen - 1e-12)` → `PerRoll: rolls * unitPrice`, `PerLength: rolls * rollLen * unitPrice` (or `l2 * unitPrice` if `rollLen == 0`).

### 2.10 M11 Label Arithmetic (`#KEYWORD+[num]#`, `#KEYWORD-[num]#`, `;step`)
- **Status:** `WARN`
- **Severity:** `P3`
- **Owning Module:** `src/core/labeling.cpp:726, 1004-1050, 1670-1676`
- **Checks & Findings:**
  - Grammar correctly handles `#KEYWORD+[num]#`, `#KEYWORD-[num]#`, optional `;step`, active display unit conversion, missing/unknown keywords preserved verbatim, and `roundToStep` half-away-from-zero (`std::round(v/s)*s`).
  - **`F-NUM-10` (`WARN`, `P3`, `labeling.cpp:1036`):** Calls `resolvePlanKeyword(keyword, std::nullopt, ...)` which truncates/rounds `rawBase` to **3 decimal places** (`setprecision(3)`) BEFORE parsing it back to `double` and adding `offset` (e.g., `12.3456 + 0.0004` evaluates as `12.3464` instead of `12.3460`).
  - **`F-NUM-11` (`WARN`, `P3`, `labeling.cpp:1004-1015`):** Scientific notation offsets (e.g., `#LENGTH+1.5e-2#`) are rejected as invalid because `numStr.find_first_of("+-*/")` matches the exponent sign.
  - **`F-NUM-12` (`WARN`, `P3`, `labeling.cpp:726`):** `buildEntityLabelData` does not populate `length2dM`/`length3dM` for `WireEntity` (`LENGTH` always resolves to `0`).

### 2.11 Irrigation Area Precipitation, Run Times, `0.5R` Arc Alignment & `DEC-10`
- **Status:** `PASS`
- **Owning Module:** `src/core/terrain_areas.cpp:1810-1880, 2245-2315`
- **Checks:**
  - Precipitation: `totalFlowLh / netAreaM2` (exact identity: $1\text{ L/h} / 1\text{ m}^2 \equiv 1\text{ mm/h}$).
  - Run time: `(requiredVolumeM3 * 1000.0 / totalFlowLh) * 60.0` minutes, rounded to nearest minute (`llround`).
  - `DEC-10` proportional sharing: `contribArea = netArea * (zoneFlowInArea / totalFlow)`, `appliedVol = reqVol * fraction`. Conservation verified exactly: $\sum c_i = 1000.0\text{ m}^2$, $\sum V_i = 25.0\text{ m}^3$, per-zone precip equals area precip (`5.0000 mm/h`).
  - `0.5R` arc alignment: `testRadiusM = 0.5 * throwRadiusM` (`terrain_areas.cpp:1840`), updates `Matched` flow proportionally by `newIncludedDeg / oldArcDeg`.

### 2.12 Unit Conversions (`src/core/units.cpp`)
- **Status:** `PASS`
- **Checks (`verify_all.py`):** All 16 key NIST/SI conversion factors checked against exact definitions (`ft`, `in`, `m head`, `ft head`, `kPa`, `kg/cm²`, `psi`, `atm`, `bar`, `US gpm`, `Imp gpm`, `m³/h`, `acre`, `ac-ft`, `in/h`, `mm/h`). Maximum relative error: `4.4e-10` (due to rounding of printed reference constant; internal `units.cpp` uses exact `kFootToMeter = 0.3048`, `kInchToMeter = 0.0254`, `kUsGallonToLiter = 3.785411784`, `kImperialGallonToLiter = 4.54609`, `kPsiToKpa = 6.894757293168361`, `kGravityMs2 = 9.80665`).

### 2.13 Audit of `ref_ver_cases.json` & `test_ref_ver_verification.cpp`
- **Status:** `PASS` (no fabricated reference outputs; `NOT_VERIFIED` properly preserved)
- **Observation (`WARN`, `P3`):** `test_ref_ver_verification.cpp:43-58` compares `computeHazenWilliamsHeadlossM` and `computeSingleOutletIntensityMmh` against analytical values stored in `ref_ver_cases.json` (which are mathematically accurate for the *hypothesized* equations `10.674` and sector area, NOT independent original-software outputs). `ref_ver_cases.json` correctly keeps `reference_output_*` as `null` and `status: "NOT_VERIFIED"` for `REF-VER-01/02/03`. `REF-VER-04` has `reference_riser_loss_output_m: null`. `REF-VER-05` omits `demGridSizeM` and `maxContoursForInterpolation` (hiding the Fig 5-119 mismatch noted in §2.5).

---

## 3. Contradictions Across Primary Docs, Tutorials, Spec, Decisions & Code

| # | Severity | Contradicting Locations | Conflict Description |
|---|---|---|---|
| C1 | `P2` | `FQHelp` §5.13.5.3 (lines 23869–23880) **vs.** Tutorial screenshots `Fig 4-2`, `Fig 4-10`, `Fig 4-28`, Orchard `Fig SM 8` & Tutorial text (lines 2017–2019, 2191–2193) | `FQHelp` text defines Outlet Variation % as **`(Max−Min)/Nominal`**. All 4 actual software screenshots and tutorial text compute **`(Max−Min)/Max × 100`**. Code follows the screenshots (`hydraulics_models.cpp:173-179`). |
| C2 | `P2` | `docs/SPEC.md:302-303` **vs.** `docs/SPEC.md:486`, `docs/DECISIONS.md:174`, `hydraulics_models.cpp:173-179` | Main body of `SPEC.md` lines 302–303 still contains the stale `(H_max − H_min) / H_nom × 100%` LaTeX equations, contradicting its own amendment at line 486. |
| C3 | `P2` | `docs/ACCEPTANCE_TESTS.md:19, 78` & `catalog_manager.cpp:545, 600` comments **vs.** `docs/ACCEPTANCE_TESTS.md:248` & `test_hydraulics_m6_acceptance.cpp` | `ACCEPTANCE_TESTS.md:78` still states `15.2% ± 0.2%` for `AT-01`, while line 248 and `catalog_manager.cpp` actual runtime yield **`14.11%`** under `(Max−Min)/Max`. |
| C4 | `P2` | `docs/DECISIONS.md:168` (`REF-VER-05: FIXED_TO_DOC_TABLE`) **vs.** `project.hpp:72-73` & `persistence.cpp:841,843` vs `FQHelp` Fig 5-119 | `DECISIONS.md` marks `REF-VER-05` fixed to Fig 5-117/5-119, but `demGridSizeM` (`0.0` vs `100`) and `maxContoursForInterpolation` (`20` vs `100`) still diverge. Also `DECISIONS.md:166` contains typo `NOT_VER_03`. |
| C5 | `P2` | `docs/M13_TAPE_MATRIX.md:20` & `FQHelp` §3.8.2 (lines 8657–8660) **vs.** `src/core/hydraulic_reports.cpp` & `src/core/terrain_areas.cpp` | Matrix claims `ZoneFlow` Nominal SDR is implemented; neither `hydraulic_reports.cpp` nor `terrain_areas.cpp` references `Tape`, `SDR`, or `nominalSdr`. |
| C6 | `P3` | `FQHelp` Appendix C §6.4 (lines 24742–24796) **vs.** `src/core/catalog_manager.cpp:428-436` | Seed catalog uses `140.2, 141.6, 145.6, 146.8` for `25, 32, 65, 80 mm` instead of Appendix C `140.0, 141.2, 146.0, 147.2`. |
