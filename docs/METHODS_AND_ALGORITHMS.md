# Complete Mathematical, Hydraulic, Geometric & Maintenance Methods Specification

## 1. Purpose, Scope & `UNKNOWN` Convention

This specification documents the complete mathematical formulas, canonical internal units, step-by-step geometric and combinatorial algorithms, tolerance equations, edge-case fallbacks, and manual discrepancies for **every method** referenced across the menus, toolbars, dialogs, and reports of **the application**:
- **Section 2:** Component Catalog `Curve Fit` Regression Methods (All 6 Models & $R^2$)
- **Section 3:** Component Hydraulics, Pipe Friction, Riser Equivalent-Length Loss & Operating Envelopes
- **Section 4:** Velocity Pipe Sizing, Sparse-Matrix Network Analysis, Least-Squares Valve Pressure & Open-Valve Recalculation
- **Section 5:** `Standard DEM Method` Terrain Elevation Interpolation & `Simplify Contours` (Douglas-Peucker)
- **Section 6:** Integral-Emitter `Tape` (Dripline) `Iteration` Method vs. Legacy Empirical Factor Method *(Milestone 13)*
- **Section 7:** `Irrigated Area` Precipitation, Run Times, `Water Requirements` Partitioning & `Show Flow` Lasso Method
- **Section 8:** Automated Placement & Connection Macros (`Autohead`, `Sprayline`, `Set Arc Orientation Using Area`, `Outlet Connector` & All 6 `Snap` Tolerances)
- **Section 9:** `Computer Selection of Fittings` Complete Combinatorial Cost-Minimization Algorithm
- **Section 10:** Coordinate Projections (`UTM WGS84`), `Scale Image`, `Digitizer` Registration, `Plot Layout -> [Calculate]` & `Legend` Row-Overflow Math
- **Section 11:** Automatic Labeling (`Combine Pipe Labels`, Length/Move Tolerances, Rounding/Arithmetic) & `Pipe Reductions` Placement Method
- **Section 12:** Geometric CAD Algorithms (`Hatch`/`Fill` Seed & Island Rules, `Double Line`, `Bezier`/`Spline`, `Offset Copy`, `Dimension` Witness Extensions)
- **Section 13:** BOM Takeoff, Rounding/Rolls Across All 5 BOM Reports, Assemblies (`Y`/`A`/`X`), Multipliers, Margin/Discount & Project Costing
- **Section 14:** Project & Catalog Maintenance Methods (`Repair`, `Compress`, Catalog `Merge`, `Clean Fields`, `Delete Orphan Nozzles`, Timestamp Sync)

**Strict Uncertainty Rule:** Where the authoritative specification manuals do not disclose an internal proprietary formula, tie-breaker, or convergence threshold, that specific sub-detail is explicitly marked **`UNKNOWN`** rather than invented.

Companion UI specifications:
- `GUI_LAYOUT_AND_TOOLBARS.md` — Window frames, top/left/right button toolbars, docked panels, and status bars.
- `MENUS_AND_COMMANDS.md` — Full menu hierarchies, context menus, command state machines, and keyboard/mouse shortcuts.
- `DIALOGS_AND_CONTROLS.md` — Field-by-field control specifications for every modal and modeless dialog.
- `REPORTS_TEMPLATES_AND_UI_APPENDICES.md` — Rendered report visual layouts, Plot Template rules, `#KEYWORD#` matrices, 51 line types, 18 catalog sort orders, and Screen Message anatomy.

---

## 2. Component Catalog `Curve Fit` Regression Methods (`Ctrl+T`)

### 2.1 Canonical Catalog Storage Units (Pre-Regression Unit Conversion)
Users may enter up to **10 empirical data pairs** (`1..10`) in any supported display unit (`7` pressure units: `m`, `ft`, `kPa`, `kg/cm²`, `psi`, `atm`, `bar`; `8` flow units: `L/s`, `L/min`, `L/h`, `m³/h`, `US gpm`, `US gph`, `Imp gpm`, `Imp gph`; `4` radius units: `m`, `mm`, `ft`, `in`).

**Critical Rule:** Before running any regression, **the application** converts all non-zero input pairs into the **canonical internal metric storage units** specific to each component equation (because catalog coefficients `K, n, C` and `A, B, C` are stored and evaluated by the hydraulic engine strictly in these canonical units):

| # | `Curve Fit` Dropdown Model | Algebraic Form | Canonical Dependent Unit ($Y$) | Canonical Independent Unit ($X$) | Target Catalog Table & Fields |
|---:|---|---|---|---|---|
| 1 | `Pump head from flow` | $H = A Q^2 + B Q + C$ | $H$: **meters (`m`)** | $Q$: **litres/second (`L/s`)** | `Pumps` (`A`, `B`, `C`) *(Note: Pump `Minimum Flow` and `Maximum Flow` fields are stored internally in **`m³/h`**)* |
| 2 | `Outlet flow from pressure` | $Q = K H^n$ | $Q$: **litres/hour (`L/h`)** | $H$: **meters (`m`)** | `Nozzles` (`Flow Constant K`, `Flow Index n`) |
| 3 | `Outlet wetted radius from pressure` | $R = K H^n$ | $R$: **meters (`m`)** | $H$: **meters (`m`)** | `Nozzles` (`Radius Constant K`, `Radius Index n`) |
| 4 | `Valve pressure loss from flow` | $H = K Q^n$ *($C = 0$ fixed)* | $H$: **meters (`m`)** | $Q$: **cubic meters/hour (`m³/h`)** | `Valves` (`Constant K`, `Index n`, `Intercept = 0`) |
| 5 | `Valve pressure loss from flow, with intercept` | $H = K Q^n + C$ | $H, C$: **meters (`m`)** | $Q$: **cubic meters/hour (`m³/h`)** | `Valves` (`Constant K`, `Index n`, `Intercept C`) |
| 6 | `Miscellaneous pressure loss from flow` | $H = K Q^n + C$ | $H, C$: **meters (`m`)** | $Q$: **cubic meters/hour (`m³/h`)** | `Other Hydraulics` (`Constant K`, `Index n`, `Intercept C`) |

### 2.2 Input Validation Pre-Checks
1. **Silent Zero-Row Ignore:** Rows where **both** cells are `(0, 0)` are ignored silently.
2. **Minimum Point Count:** Fewer than **3** valid non-zero pairs is rejected (`"Not enough points entered (Minimum 3)"`).
3. **Positivity Constraint:** Any negative value, or any row where one column is `0` while its paired column is non-zero, is rejected (`"Cannot have negative or zero values for power curves"` — for zero-flow startup points, users enter a small positive number such as `0.01`).
4. **Duplicate Independent Variable Check:** Duplicate pressure entries (in Models 2–3) or duplicate flow entries (in Models 1, 4–6) are rejected (`"Duplicate pressure entered"` / `"Same flow value entered twice"`).

### 2.3 Regression Solvers, Horizontal (`n = 0`) Fallback & `R²`
1. **2-Parameter Power Models (Models 2, 3, 4 — $Y = K X^n$):**
   - Solved via **log-linear Ordinary Least Squares (OLS)** on transformed pairs $(u_i, v_i) = (\ln X_i, \ln Y_i)$ for $i = 1 \dots m$:
     $$n = \frac{m \sum u_i v_i - \left(\sum u_i\right)\left(\sum v_i\right)}{m \sum u_i^2 - \left(\sum u_i\right)^2}, \qquad \ln K = \frac{\sum v_i - n \sum u_i}{m}, \qquad K = \exp(\ln K)$$
   - *Numerical Reference Verification:* Inputs `(300 US gpm, 1.33 psi)`, `(400 US gpm, 2.37 psi)`, `(500 US gpm, 3.7 psi)` converted via $1\text{ US gpm} = 0.2271247\text{ m}^3/\text{h}$ and $1\text{ psi} = 0.7030696\text{ m}$ produce `K = 0.00019880`, `n = 2.00318763..69`, `R² = 100.00`.
2. **Quadratic Pump Model (Model 1 — $H = A Q^2 + B Q + C$):**
   - 3-parameter polynomial least-squares fit over basis $\{Q_i^2, Q_i, 1\}$ in canonical `(L/s, m)` units (exact internal linear-system solver: **`UNKNOWN`**, standard normal equations / QR implied).
3. **3-Parameter Shifted Power Models (Models 5 & 6 — $H = K Q^n + C$):**
   - Joint numerical optimization method used internally to solve startup intercept $C$ simultaneously with $(K, n)$: **`UNKNOWN`** (undisclosed in manuals).
   - *Constant-Headloss Manual Entry Rule:* To model a fixed pressure drop independent of flow (e.g., fixed filter/check-valve drop), users bypass `Curve Fit` and enter `Constant = 0`, `Index = 0`, `Intercept = C` directly in `Other Hydraulics`.
4. **Pressure-Compensating Horizontal Straight-Line (`n = 0`) Fallback (Models 2 & 3 ONLY):**
   - For `Outlet flow from pressure` and `Outlet wetted radius from pressure`:
     1. Fit power curve $Y = K X^n$ and evaluate goodness-of-fit $r^2_{\text{power}}$ (`0–100%`).
     2. If $r^2_{\text{power}} < 90\%$, additionally fit a **horizontal straight line** ($n = 0$, constant $Y = K$).
     3. If $r^2_{\text{line}} > 90\%$, select the horizontal line ($n = 0$).
     4. If both $r^2_{\text{power}} \le 90\%$ and $r^2_{\text{line}} \le 90\%$, select whichever model yields the higher $r^2$ and emit a non-blocking low-fit warning (`"This is low, please check your data"`).
   - For Models 1, 4, 5, and 6, no horizontal fallback is tested; if $r^2 < 90\%$, the low-fit warning is displayed directly.
5. **`R²` Metric (`0.00–100.00`%):**
   - Exact closed-form `R²` formula used internally: **`UNKNOWN`** *(Note: standard centered $R^2 = 1 - \sum(y_i - \hat{y}_i)^2 / \sum(y_i - \bar{y})^2$ evaluates to $0\%$ on any horizontal line $\hat{y}_i = \bar{y}$; because Step 4 explicitly tests $r^2_{\text{line}} > 90\%$ on a horizontal line, the internal metric for horizontal fits uses an uncentered or normalized residual ratio rather than mean-centered variance reduction)*.

---

## 3. Component Hydraulics, Pipe Friction, Riser Loss & Operating Envelopes

### 3.1 Pipe Velocity & Hazen-Williams Friction Headloss
1. **Cross-Sectional Flow Velocity:**
   Using catalog `Actual Diameter` $D_{\text{actual}} > 0$ (**internal bore diameter**, never `Nominal Diameter`):
   $$v = \frac{4 Q}{\pi D_{\text{actual}}^2}$$
2. **Hazen-Williams Pipe Friction Loss:**
   Internal hydraulic exponents (confirmed via parallel-pipe equivalence $D_{\text{eq}} = (d^{4.871} \cdot n^{1.852})^{0.2053}$ where $1/4.871 = 0.2053$):
   - Flow exponent $= \mathbf{1.852}$
   - Diameter exponent $= \mathbf{4.871}$
   $$h_f = K_{\text{HW}} \cdot L \cdot \frac{Q^{1.852}}{C^{1.852} \, D_{\text{actual}}^{4.871}}$$
   where $C > 0$ is catalog `Pipe Roughness` and $L$ is pipe length (**3D slope length** $L_{3D} = \sqrt{\Delta X^2 + \Delta Y^2 + \Delta Z^2}$ when terrain elevations are interpolated; 2D plan length when flat). Exact internal floating-point constant literal for $K_{\text{HW}}$ is **`UNKNOWN`** (standard SI constant $\approx 10.674\text{–}10.675$ for $h_f, L, D$ in $\text{m}$ and $Q$ in $\text{m}^3/\text{s}$ matches reference tutorial outputs).
3. **Static Elevation Head Conversion:**
   - Elevations are sampled **at pipe end junctions and point nodes only** (never mid-pipe).
   - Hydrostatic gradient: $1\text{ m elevation} = 1\text{ m head}$ ($0.434\text{ psi per ft}$ of elevation).

### 3.2 Outlet Connector (`Riser`) Equivalent-Length Friction & Static Offset
- Total head difference from lateral pipe connection node to sprinkler nozzle:
  $$\Delta H_{\text{riser}} = h_{\text{above\_ground}} + h_{f,\text{smooth}}\!\left(Q_{\text{outlet}},\, D_{\text{eq}},\, L_{\text{eq}},\, C_{\text{smooth}}(D_{\text{eq}})\right)$$
  where $h_{\text{above\_ground}}$ is signed `Height Above Ground` (`0` flush turf pop-up, `> 0` overhead riser, `< 0` buried), $D_{\text{eq}}$ is `Equiv. Length Diameter`, $L_{\text{eq}}$ is `HL Equiv. Length`, and $C_{\text{smooth}}$ comes from the 15-row smooth-pipe table (calibrated at $1\text{ m/s} = 3.3\text{ ft/s}$):

  | `mm` (`in`) | `13` (½) | `16` (—) | `19` (¾) | `25` (1) | `32` (1¼) | `40` (1½) | `50` (2) | `65` (2½) | `80` (3) | `100` (4) | `125` (5) | `155` (6) | `190` (8) | `225` (9) | `300` (12) |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | **$C$ Value** | `137.2` | `137.8` | `138.8` | `140.0` | `141.2` | `143.0` | `144.4` | `146.0` | `147.2` | `148.0` | `148.6` | `149.0` | `149.3` | `149.5` | `150.0` |

  *(Exact interpolation/clamping rule between rows or outside `[13 mm, 300 mm]` is **`UNKNOWN`** in manuals.)*

### 3.3 Outlet Discharge, Wetted Radius, Single-Head `Intensity` & Allowable Envelopes
1. **Discharge & Radius Equations ($Q$ in `L/h`, $R$ in `m`, $H$ in `m`, $\theta = \text{Arc} \in (0^\circ, 360^\circ]$):**
   - `Fixed` or `Variable` nozzle: $Q(H) = K H^n$ (independent of $\theta$).
   - `Matched` nozzle ($K, n$ stored for $360^\circ$): $Q(H, \theta) = \left(\dfrac{\theta}{360^\circ}\right) K H^n$.
   - `Demand Point`: constant $Q = Q_{\text{DP}}$ independent of $H$ (no nozzle record).
   - Wetted radius: $R(H) = K_r H^{n_r}$.
2. **Single-Outlet Dialog `Intensity` Method:**
   $$\text{Intensity (mm/h)} = \frac{Q\text{ (L/h)}}{\pi \big(R\text{ (m)}\big)^2 \cdot (\theta / 360^\circ)}, \qquad \text{Intensity (in/h)} = \frac{96.25 \cdot Q\text{ (US gpm)}}{\pi \big(R\text{ (ft)}\big)^2 \cdot (\theta / 360^\circ)}$$
   - Editing `Pressure` updates `Flow`, `Radius`, `Intensity`; editing `Flow` inverts $H = (Q_{\text{360-eq}} / K)^{1/n}$ (for $n > 0$) and updates `Radius`, `Intensity`; manually editing `Radius` updates **only `Intensity`** until `Pressure`, `Flow`, or `Arc` changes.
   - Rotating/adjusting a `Variable` wetted-radius arc on canvas by $> 150^\circ$ warns that intensity changed; adjusting a `Fixed` arc on canvas emits a cosmetic-only warning (hydraulics unchanged).
3. **Allowable Flow & Pressure Operating Window:**
   - **Nozzle Outlets ($n > 0$):** Given `Flow Tolerance % Below` ($\tau_-$) and `Above` ($\tau_+$):
     $$Q_{\text{allow,min}} = Q_{\text{nom}}\left(1 - \frac{\tau_-}{100}\right), \qquad Q_{\text{allow,max}} = Q_{\text{nom}}\left(1 + \frac{\tau_+}{100}\right)$$
     $$P_{\text{tol,min}} = P_{\text{nom}}\left(1 - \frac{\tau_-}{100}\right)^{1/n}, \qquad P_{\text{tol,max}} = P_{\text{nom}}\left(1 + \frac{\tau_+}{100}\right)^{1/n}$$
     Effective allowable pressure bounds intersect flow-tolerance bounds with manufacturer nozzle limits $[P_{\text{noz,min}}, P_{\text{noz,max}}]$:
     $$P_{\text{allow,min}} = \max(P_{\text{tol,min}},\, P_{\text{noz,min}}), \qquad P_{\text{allow,max}} = \min(P_{\text{tol,max}},\, P_{\text{noz,max}})$$
   - **Pressure-Compensating Nozzles ($n = 0$):** Flow is constant; allowable pressure window is directly $[P_{\text{noz,min}}, P_{\text{noz,max}}]$.
   - **Demand Points:** `Tolerance % Below / Above` act directly as pressure tolerances: $P_{\text{allow,min}} = P_{\text{nom}}(1 - \tau_{P,-}/100)$, $P_{\text{allow,max}} = P_{\text{nom}}(1 + \tau_{P,+}/100)$.
4. **`Design Summary` `Outlet Variation (%)` Formula (Engine Formula vs. Manual Prose Note):**
   - Across **all four columns** (`Allowable Flow`, `Actual Flow`, `Allowable Pressure`, `Actual Pressure`), the report engine computes variation relative to the **Maximum** value:
     $$\text{Outlet Variation (\%)} = \frac{X_{\max} - X_{\min}}{X_{\max}} \times 100\%$$
   - *(Manual Discrepancy Note: Legacy narrative text in the manual describes variation as `(Max - Min)` divided by *nominal* pressure/flow, whereas every rendered `Design Summary` report screenshot verifies division by $X_{\max}$ to 2 decimal places.)*

### 3.4 Control Valve, Inline Accessory, PRV & Pump Equations
1. **Control Valve & Standard `Misc. Hydraulic` Loss ($H$ in `m`, $Q$ in `m³/h`):**
   $$\Delta H_{\text{loss}}(Q) = K Q^n + C$$
2. **Pressure-Reducing Valve (`Fitting Type = PRV`, Setpoint $P_{\text{set}}$):**
   - Requires inline 2-pipe branch placement (never inside a loop). Intrinsic fully open body loss is $\Delta H_{\text{PRV,min}}(Q) = K Q^n + C$.
   - **Active Regulation ($H_{\text{up}} \ge P_{\text{set}} + K Q^n + C$):** Dissipates excess head and holds downstream head at $P_{\text{set}}$.
   - **Under-Pressurized ($H_{\text{up}} < P_{\text{set}} + K Q^n + C$):**
     - During zone/mainline analysis: emits warning `"Available heads across PRV not enough for proper regulation"` (exact passive fallback pressure during nominal analysis is **`UNKNOWN`**).
     - During open-valve actual pressure recalculation from Water Supply `Head`: emits `"Pressure too low to operate PRV. No adjustments made"` and **leaves pressures throughout that entire zone unadjusted**!
3. **Centrifugal / Booster Pump ($H$ in `m`, $Q$ in `L/s`):**
   $$\Delta H_{\text{pump}}(Q) = A Q^2 + B Q + C$$
   - Inline 2-pipe branch placement only (never in a loop; max 5 pumps in a network containing loops). Parallel pumps must be combined into a single catalog entry with $2Q$ at each head; series pumps may be placed sequentially inline.
   - **Suction Cavitation / Negative Pressure Rule:** Any pipe node with gauge pressure $< 0$ triggers a negative-pressure warning and prints `'-'` in the RHS margin of pipe reports; negative pressures on pump suction lines fed by below-ground wells (negative Water Supply `Head`) must not fall below **`-6 to -7 m` (`-19 to -23 ft`)**.

---

## 4. Velocity Pipe Sizing, Network Analysis, Least-Squares Valve Pressure & Open-Valve Shift

### 4.1 Velocity Pipe Sizing Method (`Computer Sized = true`)
1. **Collinear Pre-Simplification:** Non-permanent 2-pipe straight junctions connecting identical pipes are removed prior to sizing.
2. **Candidate Loading Cap:** Up to the **first 40 enabled catalog pipes** per usage flag (`L` or `Z` for zone pipes per the controlling valve's `Pipe Type`; `M` for mainline pipes) are loaded in default catalog sort order (`[Order], [Pipe Type], [Nominal Diameter], [Allowable Pressure], [Description]`).
3. **Smallest-Diameter Velocity Criterion:** For pipe flow $Q > 0$, selects the smallest eligible pipe satisfying:
   $$v = \frac{4 Q}{\pi D_{\text{actual}}^2} \le v_{\max} \quad \Longleftrightarrow \quad D_{\text{actual}} \ge \sqrt{\frac{4 Q}{\pi v_{\max}}}$$
   (`Maximum zone velocity` default `2.0 m/s` / `6.56 ft/s`; `Maximum mainline velocity` default `1.5 m/s` / `4.92 ft/s`).
   - **Pressure Class Non-Filtering:** `Allowable Pressure` is **not** filtered during velocity sizing; over-pressurized pipes trigger a post-analysis warning.
   - **Tie-Breaking Among Equal/Competing Candidates in Same Usage:** **`UNKNOWN`** (undisclosed in manuals).
   - **Zero-Flow Pipes ($Q = 0$):** Highlighted in **yellow** on canvas with `NO PIPE SELECTED` and reported with sentinel diameter `1 mm` (`0.04 in`).

### 4.2 Branched & Looped Network Solver (`Max. for Velocity = 1000`, `Mainline analysis factor = 0.001`)
- Non-tape outlet demands are fixed at **nominal flow** $Q_{\text{nom},i}$ during sizing and analysis.
- On **branched** networks, pipe flows follow directly from tree summation in 1 pass.
- On **looped** networks (or zones containing pressure-dependent `Tapes`), internal module diagnostics confirm a **sparse-matrix linearized global-gradient / Newton-Raphson network solver** (using connectivity matrix $C$, $C^T$, Jacobian/conductance factors, and permutation vectors — not scalar loop-by-loop Hardy-Cross).
- `Max. for Velocity` (`1000` default) caps solver/sizing iterations; `Mainline analysis factor` (`0.001` default) governs network convergence. Exact mathematical residual norm formula and loop diameter-oscillation damping logic are **`UNKNOWN`**.

### 4.3 Least-Squares Required Downstream Control Valve Pressure
1. **Zones with Outlets / Decomposed Spraylines:**
   Let $\Delta H_{v \to i}$ be the nominal-flow head drop (pipe friction + elevation change + riser loss) from the control valve's downstream port to unregulated outlet $i \in \{1 \dots N\}$. Minimizing $\sum_{i=1}^N \big((H_v - \Delta H_{v \to i}) - P_{\text{target},i}\big)^2$ yields:
   $$H_{v,\text{down,req}} = \frac{1}{N} \sum_{i=1}^N \big(P_{\text{target},i} + \Delta H_{v \to i}\big)$$
   *(Note: Manual prose in one section refers to $P_{\text{target},i}$ as specified nominal outlet pressure $P_{\text{nom},i}$ and in another as midpoint allowable pressure; exact choice when $n \neq 1$ and exact clamping of PRV-regulated sub-branches are **`UNKNOWN`**.)*
2. **Zones with Unregulated `Tapes` *(Milestone 13)*:**
   Target tape inlet pressure is $P_{\text{target,tape}} = \frac{1}{2}\big(P_{\text{inlet,allow,min}} + P_{\text{inlet,allow,max}}\big)$, solved by the same least-squares average across tape inlets.
3. **Zones with Pressure-Regulated `Tapes` *(Milestone 13)*:**
   $$H_{v,\text{down,req}} = \max_{k} \big(\text{Submain Min Pressure} + \Delta H_{v \to k}\big)$$
4. **Zones Mixing Regulated and Unregulated `Tapes`:** $H_{v,\text{down,req}} = \max(H_{v,\text{regulated}},\, H_{v,\text{unregulated}})$.

### 4.4 Sequential Single-Valve Mainline Analysis & Open-Valve Pressure Recalculation
1. Each zone $z \in \{1 \dots N_z\}$ ($N_z \le 36$) runs **alone, one valve at a time** (checking $Q_z \le Q_{\text{WS,max}}$, valve $[Q_{\min}, Q_{\max}]$, and pump $[Q_{\min}, Q_{\max}]$).
2. Shared `Computer Sized` mainline (`M`) pipes are velocity-sized to carry the maximum single-zone flow routed through each mainline segment across all sequential duties.
3. **Open-Valve Recalculation:** Given Water Supply `Head` $H_{\text{WS}}$:
   $$H_{v,\text{up,avail},z} = H_{\text{WS}} + \Delta H_{\text{pumps}}(Q_z) - \Delta H_{\text{mainline}}(Q_z) + (Z_{\text{WS}} - Z_{\text{valve},z})$$
   Assuming control valve $z$ is **fully open (unthrottled)**:
   $$H_{v,\text{down,present},z} = H_{v,\text{up,avail},z} - \Delta H_{\text{valve}}(Q_z)$$
   Actual outlet pressures shift by $H_{v,\text{down,present},z} - H_{v,\text{down,req},z}$ (respecting active PRVs, or aborting zone adjustment if a PRV is under-pressurized). Each outlet's reported **`Actual Flow`** is then evaluated once from $Q_{\text{actual},i} = K_{\text{arc},i} P_{\text{actual},i}^{n_i}$ **without re-iterating pipe friction losses**.

---

## 5. `Standard DEM Method` Terrain Interpolation & `Simplify Contours`

### 5.1 `Simplify Contours` (Douglas-Peucker Algorithm)
- **Algorithm:** Standard recursive **Douglas-Peucker** polyline vertex reduction (`Contour Simplification Tolerance` $\varepsilon = 0.5\text{ m}$ / `1.64042 ft` default; `Simplify Contours` checked by default).
- **Scope & Limits:** Applied to polylines and discretized curves during `File -> Import Contours` and `Tools -> Convert to Elevations`. Import warns at **32,750** segments; legacy `Standard DEM` solver caps at **4,000** contour segments / spot heights (ignoring excess).

### 5.2 `Standard DEM Method` Interpolation Rules
- **Dual Structure (`Max. contours for interpolation` + `D.E.M. Grid size`):**
  - Point hydraulic nodes and pipe junctions are interpolated by direct linear / local triangulation interpolation using up to **`Max. contours for interpolation`** (`20` recommended prose default in `[10, 50]`; `100` in dialog screenshot) nearby contour segments and spot heights, while a rectangular DEM grid (`D.E.M. Grid size = 0` auto or `100`) spanning the **bounding box of all elevation entities** supports DEM surface evaluation (including along multi-emitter `Tapes`).
- **Boundary & Coincidence Rules:**
  1. **Point on Contour / Spot Height:** Exact height of that contour/spot height.
  2. **Coincident / Crossing Elevations:** Arithmetic mean $\frac{1}{2}(Z_1 + Z_2)$ with warning.
  3. **Interior Point:** Linear interpolation across surrounding contours/triangulation.
  4. **Exterior Point (Outside Elevation Extents):** Clamped to nearest contour/spot height elevation (silently when close; with warning when far), or set to **`0.0`** with warning when elevation data is insufficient.
  5. **Caching:** Existing nodes retain cached interpolated elevations on subsequent `Design` runs unless elevation re-interpolation is triggered.
  6. **Undisclosed (`UNKNOWN`) Sub-Details:** Exact spatial selection/weighting kernel over the $K$ nearest contour segments, exact distance cutoff between silent vs. warned exterior clamping, and automatic grid sizing formula when `D.E.M. Grid size = 0`. *(No-elevation import filter sentinels: `-10,000` on CSV/SHP contour import; `-1,000,000 m` / `-3,280,000 ft` internal sentinel.)*

---

## 6. Integral-Emitter `Tape` (Dripline) Methods *(Milestone 13)*

### 6.1 `Iteration` Method (`Flow Calculation Type: Iteration` Checked — Default)
- **Discretization:** Physical emitters at spacing $s_e$ along total 3D polyline length $L$ are grouped into at most **`200` Virtual Emitters** (using exact physical emitters $N = \lfloor L / s_e \rfloor$ whenever $N < 200$).
- **Emitter Discharge:** $q_i\text{ (L/h)} = K_e \cdot (H_i\text{ [m]})^{n_e}$.
- **Wall Friction & Barb Loss:**
  - Catalog `Tape Roughness` ($C$) is **unused** by the `Iteration` solver (retained only as a non-empty UI field).
  - Wall friction between emitters is computed via **Darcy-Weisbach across laminar, transition, and turbulent Reynolds-number regimes** using water kinematic viscosity **$\nu = 1.13\text{ cSt}$ ($1.13 \times 10^{-6}\text{ m}^2/\text{s}$, $60^\circ\text{F}$)** and `Actual Diameter` $D_{\text{actual}}$, combined with emitter-barb protrusion minor loss governed by `Emitter Barb Factor` $K_d \in [0, 2]$ and 3D segment elevation changes.
  - *(Exact transition/turbulent $f(\text{Re})$ correlation, exact algebraic $K_d$ headloss multiplier, and virtual-emitter lumping weights are **`UNKNOWN`**.)*
- **Non-Convergence:** Exceeding tape iteration limits (excessive lateral length) sets lateral flow to **`0`** and logs an iteration-exceeded error.
- **`Nominal SDR` Formula (Used Only in `Show Flow` & `Zone Flow` / Management):**
  $$\text{Nominal SDR (L/h/100m)} = \frac{100}{\text{Spacing (m)}} \times q_{\text{nom}}\text{ (L/h)}, \qquad \text{Nominal SDR (US gph/100ft)} = \frac{100}{\text{Spacing (ft)}} \times q_{\text{nom}}\text{ (US gph)}$$

### 6.2 Legacy Unchecked 4-Factor Empirical Method (`Constant`, `Length Factor`, `Pressure Factor`, `Slope Factor`)
- **Status:** **`UNKNOWN` (undisclosed legacy DOS empirical regression equation)**. Unchecking `Iteration` only swaps field labels in place without converting values, disables uniformity/gradeline outputs, and is prohibited for entering new catalog tapes.

---

## 7. `Irrigated Area` Precipitation, Run Times, `Water Requirements` & `Show Flow`

### 7.1 Net Area, Mean Precipitation Rate & Recommended Run Time
- **Net Polygon Area (Strict Nesting, $\le 91$ Vertices, Max Depth 10 / 20 Inner Areas):**
  $$A_{\text{net}} = A_{\text{outer}} - \sum_{k \in \text{direct inner areas}} A_{\text{inner},k}$$
  Outlets inside an inner Area belong exclusively to that inner Area.
- **Area Flow, Mean Precipitation Rate & Recommended Operating Time:**
  Let $Q_{z \cap A}$ be total nominal flow of outlets/tapes in zone $z$ lying inside $A$, and $Q_A = \sum_z Q_{z \cap A}$:
  $$P_A = \frac{Q_A}{A_{\text{net}}}, \qquad V_{\text{req},A} = \begin{cases} D_{\text{req},A} \times A_{\text{net}} & \text{(Depth mode)} \\ V_{\text{entered},A} & \text{(Volume mode)} \end{cases}, \qquad T_{\text{op},A} = \frac{V_{\text{req},A}}{Q_A} = \frac{D_{\text{req},A}}{P_A}$$
  *(Unit identity: $1\text{ mm} \times 1\text{ m}^2 = 1\text{ L}$; $1\text{ in} \times 1\text{ acre} = 27\,154.2857\text{ US gal}$.)* Every zone contributing to Area $A$ receives the **same** $P_A$ and recommended $T_{\text{op},A}$ (`hours:mins` in `Zone Run Times`, `0–23` h / `0–59` min; `dd:hh:mm` in `Zone Flow Report`).

### 7.2 Multi-Zone `Water Requirements` Report Partitioning
Using each zone's active run time $t_z$ (default `1:00` until set in `Zone Run Times`):
- **Zone Row:** `Flow` $= Q_{z \cap A}$; flow-proportioned **`Contrib. Area`** $A_z = A_{\text{net}} \times \dfrac{Q_{z \cap A}}{Q_A}$; `Vol. Applied` $V_{\text{app},z} = Q_{z \cap A} \cdot t_z$; `Depth Applied` $D_{\text{app},z} = \dfrac{V_{\text{app},z}}{A_z} = P_A \cdot t_z$; `Vol. Required` $V_{\text{req},z} = D_{\text{req},A} \cdot A_z$.
- **Shaded Area Summary Row:** Sums `Flow`, `Contrib. Area` ($= A_{\text{net}}$), `Vol. Applied`, and `Vol. Required`, with `Depth Applied` $= (\sum_z V_{\text{app},z}) / A_{\text{net}}$.

### 7.3 `Reports -> Show Flow` Lasso Method
- Computes 2D polygon area $A_{\text{lasso}}$, enclosed discrete `Outlets` count, total nominal `Flow` $Q_{\text{lasso}}$ (assuming 100% of water from enclosed outlets lands inside $A_{\text{lasso}}$), and `Precipitation rate` $= Q_{\text{lasso}} / A_{\text{lasso}}$.
- **Clipped `Tape` / Connected Lateral Rule:** The lasso boundary **must not cut any single tape/sprayline into more than one section unless it encloses an endpoint** (at most 2 boundary crossings). Enclosed tape flow is $Q_{\text{tape}} = \text{Nominal SDR} \times (L_{\text{enclosed}} / 100)$ *(contribution of partial tapes to `Outlets` integer count is **`UNKNOWN`**)*.

---

## 8. Automated Layout Macros, `Outlet Connector` & All 6 `Snap` Tolerances

### 8.1 `Autohead` Automatic Sprinkler Placement Method (`Hydraulic -> Autohead`)
1. **Spacing Limits Definition — Percentage of Wetted DIAMETER ($2R$):**
   Given representative head wetted radius $R$ (wetted diameter $D = 2R$) and `Autohead Spacing Limits (%)` $[p_{\min}, p_{\max}]$ (default `40%` to `60%`):
   $$S_{\min} = \frac{p_{\min}}{100} \cdot (2R), \qquad S_{\max} = \frac{p_{\max}}{100} \cdot (2R)$$
   - `50%` $= 0.50 \times 2R = \mathbf{1.00\,R}$ (**exact head-to-head spacing**); `40%` $= 0.80\,R$ (windy/closer); `60%` $= 1.20\,R$ (wider).
2. **Boundary-Inward Placement Algorithm:**
   - Places **unconnected `Outlets` (and wetted radii) only** (no pipes; polygon $\le 91$ vertices).
   - **Step 1 (Perimeter Edges):** Divides each polygon edge $L_{\text{edge}}$ into $n \in \mathbb{Z}^+$ equal intervals $S = L_{\text{edge}}/n \in [S_{\min}, S_{\max}]$; if no integer $n$ satisfies the bounds, logs `"Cannot correctly space selected sprinkler along area edge"` and places heads at the closest achievable spacing.
   - **Step 2 (Interior Fill):** Works inward from the perimeter toward the center via an internal edge-splitting and bounded recursion-stack fill (producing irregular center spacing on arbitrary shapes; aborts if polygon exceeds internal edge-split or fill-stack capacity; exact interior point-generation coordinates are **`UNKNOWN`**).
   - **Step 3 (Nozzle / Arc Precipitation-Rate Matching):** Searches enabled nozzles linked to the selected sprinkler body to match the representative head's precipitation rate (`Intensity`) at corner/edge part-circle positions vs. $360^\circ$ interior positions (`Matched` scales arc on 1 nozzle; `Fixed` picks matching fixed-arc nozzle; `Variable` picks smaller-flow nozzles for smaller arcs; logs warning and picks nearest available arc if no match exists).
   - **Orientation:** `Autohead` selects part-circle arcs **without** rotating them; draw an `Irrigated Area` slightly outside the `Autohead` polygon first to auto-orient all perimeter arcs inward.

### 8.2 `Sprayline` Decomposition Macro (`Hydraulic -> Sprayline`)
- **`> 120%` Spacing Check:** Warns (overridable) when `Outlet Spacing` $> 1.20 \times R$ (`120%` of wetted **radius** $R$, equivalent to `60%` of wetted diameter $2R$).
- **`Fixed Spacing` Checked:** Along segment length $L$ with start `Offset` $d_0$, places outlets at $d_k = d_0 + k \cdot S$ ($k = 0, 1, \dots$) while $d_k \le L$, leaving any remainder $L - d_{k_{\max}} > 0$ as a trailing pipe segment to the clicked vertex.
- **`Fixed Spacing` Unchecked (Even Per-Segment Fit):** Places an outlet at **both endpoints** of each clicked segment $L_{\text{seg}}$ (so multi-vertex polylines place a head on every corner vertex) with $N = \text{round}(L_{\text{seg}} / S_{\text{target}}) \ge 1$ equal sub-intervals of spacing $S_{\text{actual}} = L_{\text{seg}} / N$ *(exact half-integer rounding tie-break and non-zero `Offset` interaction when unchecked: **`UNKNOWN`**)*.
- **Immediate Decomposition:** Splits the path at every outlet into discrete point-to-point `Pipe` segments, `Outlet` nodes, and `Wetted Radius` arcs.

### 8.3 `Set Arc Orientation Using Area` (`0.5 * R` Intersection Method)
- **Trigger:** Retroactively aligns existing enclosed outlets when `Set Arc Orientation Using Area` is checked on `Area` creation/edit; **always** aligns newly placed outlets inside any existing closed `Area` regardless of that checkbox (requires `Create Wetted Radii` enabled).
- **Half-Radius Test Circle Geometry:**
  - Intersects circle $\|P - P_0\| = \mathbf{0.5 \cdot R}$ around outlet $P_0$ with the enclosing `Area` polygon edges (using $0.5\,R$ rather than $1.0\,R$ allows corner overspray without miscomputing edge/corner arcs!).
  - If 0 intersections (head is $> 0.5\,R$ inside boundary): remains $360^\circ$ full circle.
  - Otherwise, determines the circular sector lying inside the `Area` polygon, setting **`Start Angle`** $\alpha_{\text{start}} \in [0^\circ, 360^\circ)$ (**CCW from $+X$ East $= 0^\circ$**) and **`Included Angle`** $\Delta\alpha$:
    - `Variable`: updates `Start Angle` and `Arc` ($\Delta\alpha$), keeping $Q$ constant and updating `Intensity`.
    - `Matched`: updates `Start Angle` and `Arc` ($\Delta\alpha$), rescaling $Q = Q_{360} \cdot (\Delta\alpha / 360^\circ)$ to keep `Intensity` constant.
    - `Fixed`: rotates `Start Angle` to orient fixed part-circle sector inward without altering hydraulic `Arc` or $Q$.

### 8.4 `Outlet Connector` (`Tools -> Connect Outlets`) & All 6 `Settings -> Snap` Tolerances
1. **`Outlet Connector` Method:**
   - For each unconnected zone outlet, finds the closest point $Q^*$ on any candidate zone pipe: orthogonal projection onto segment interior (splitting the target pipe at a new 3-pipe junction) when $t \in (0, 1)$, or nearest pipe endpoint/junction when $t \notin (0, 1)$ or within snap tolerance.
   - If $\|P_{\text{outlet}} - Q^*\| > \text{Maximum length of connecting pipe}$ (`500 m` / `1640.42 ft` default), skips the outlet.
   - If the outlet lies very close to the target pipe (within connection tolerance; exact internal cutoff **`UNKNOWN`**), snaps the outlet directly onto the pipe without inserting a stub pipe; otherwise inserts a connecting pipe (copying target pipe attributes when `Match nearest pipe` is checked, or using explicit dialog attributes when unchecked).
2. **Exact Formulas for All 6 `Settings -> Snap` Tolerances:**
   - **Interactive Effective Connection Radius** (`Snap Tolerance` $s_{\text{screen}} = 2\text{ mm}$, `Min Tolerance` $T_{\min} = 0.01\text{ m}$, `Max Tolerance` $T_{\max} = 150\text{ m}$):
     $$d_{\text{snap,world}}(\text{zoom}) = \min\!\Big(T_{\max},\; \max\!\big(T_{\min},\; s_{\text{world}}(\text{zoom})\big)\Big)$$
   - **`Cut Pipe` Crossing & Lateral-End Snapping** (`Cut Pipe Tolerance` $c_{\text{screen}} = 2\text{ mm}$, `Cut Pipe Length Factor` $F_{\text{cut}} = 0.005$):
     - Crossed items/laterals spaced closer on screen than $c_{\text{screen}}$ cannot be distinguished (e.g., laterals `1 mm` apart on screen at `2 mm` tolerance connect only every second lateral).
     - Free lateral ends near a cut pipe of total world length $L_{\text{cut}}$ snap onto the cut pipe within:
       $$d_{\text{cut\_end,world}} = \max\!\Big(F_{\text{cut}} \cdot L_{\text{cut}},\; c_{\text{world}}(\text{zoom})\Big)$$
   - **`Valve Connector Tolerance` (`0.10 m` / `0.328084 ft`):** World-space snap threshold when connecting control valves to mainline pipes/junctions.

---

## 9. `Computer Selection of Fittings` Combinatorial Algorithm

1. **Port Mating Predicate:** Ports $(\text{Code}_1, G_1, J_1, D_1)$ and $(\text{Code}_2, G_2, J_2, D_2)$ mate directly iff $\text{Code}_1 = \text{Code}_2 \land G_1 \neq G_2 \land J_1 = J_2 \land D_1 = D_2$. (Pipes take uniform gender/joint/fitting-code at both ends from `Pipe Fitting Matching Table`; ports with code `NONE` on `Outlets` or `Risers` suppress fitting selection across that interface.)
2. **Deflection Angle Tolerance ($\bar{\tau}$):** For two pipes with `Max. Angle` tolerances $\tau_1, \tau_2$, $\bar{\tau} = \frac{1}{2}(\tau_1 + \tau_2)$. Straight joints require $\theta \le \bar{\tau}$; bent joints require $|\theta - \sum \beta_i| \le \bar{\tau}$.
3. **Strict Search-Tier & Cost-Minimization Hierarchy:**
   - **Group Precedence:** At 3-pipe junctions, `Lateral Take Offs` (`LTO`) is searched **before** `Tees`; at 4-pipe junctions satisfying the $90^\circ$ condition, `Crosses` is searched **before** `Two Tees`.
   - **Single-Item / Assembly Tier Precedence:** Within each connection search, **a single fitting or single Assembly (an Assembly counts as 1 item!) is ALWAYS preferred over multi-fitting chains**, even if a 2- or 3-piece raw fitting combination has lower sum price. Only when no 1-item solution exists does the solver search 2-item, then 3-item chains.
   - **Minimum Cost Within Tier:** Among multiple valid candidates in the same tier, chooses the lowest-cost solution *(which price basis `Wholesale`/`Retail`/`Multiplier` and equal-cost tie-breaker are used internally: **`UNKNOWN`**; at most the first 40 matching couplers in catalog sort order are loaded per connection)*.
4. **Topological Case Rules (`1` to `4` Pipes & Point Nodes):**
   - **1-Pipe End:** Searches `Couplers` for End Cap (`Minor Code = blank`, `Minor Dia = 0`).
   - **2-Pipe Straight ($\theta \le \bar{\tau}$):** Searches `Couplers` for 1, then 2, then **max 3** couplers.
   - **2-Pipe Bent ($\theta > \bar{\tau}$):** First tests **1 bend** (testing both `(Major=D1, Minor=D2)` and `(Major=D2, Minor=D1)` for reducing bends). If none fits, tests **up to 3 equal-diameter elbows** (`Major Dia = Minor Dia` — unequal-diameter multi-elbow chains are forbidden; gender is ignored during angle composition), then resolves up to 3 straight couplers on each of the 4 interfaces (**max $3 + 4 \times 3 = 15$ elements**).
   - **3-Pipe Junction:** (a) Single `LTO`, then `LTO + Couplers` (`Run Dia >= Min Submain Dia`); else (b) `Tees`: largest inter-pipe angle identifies the 2 major-axis candidate pipes (aligning perpendicular to any $\approx 90^\circ$ adjacent angle, else along the **shorter** major-axis pipe); selects Tee diameter across the 4 cases (`all equal -> plain`; `major equal -> reducing/increasing else plain`; `one major = minor -> plain of major`; `all different -> major = max(all), reducing to minor preferred over plain of max`), then resolves $\le 3$ bends and $\le 3$ couplers per leg.
   - **4-Pipe Junction:** Attempts **`Cross`** (`Major = max` of primary opposite axis, `Minor = max` of perpendicular axis; reducing cross preferred over plain cross of overall max) iff $>2$ angles $\approx 90^\circ$ or any 2 adjacent angles $\approx 90^\circ$. Otherwise (or if no Cross exists) decomposes into **`Two Tees`**:
     - *Group 1 (one angle $\approx 180^\circ$):* Both tee major runs align along the average angle of the near-$180^\circ$ pipe pair; inter-tee bridge uses **straight couplers only**.
     - *Group 2 (two opposite angles $\approx 90^\circ$) & Group 3 (general — adjacent pair `A+B` vs. `B+C` closest to `180°` aligns each tee along its pipe):* Flips one tee's connecting port to **Male** (implicit pipe stub), fits **bends** between the two tees, and connects bends to tees via straight couplers.
   - **Point Nodes, Risers & Burial `Depth` Mismatch:** Inline 2-port items (`Valves`, `Pumps`, `Misc. Hydraulic`) match `Inlet` and `Outlet` ports via 2-pipe routines; **if a `Control Valve`'s `Depth` differs from connected pipe `Depth`, vertical riser fittings/elbows are required/selected**; `Outlets` solve `Pipe <-> Riser Inlet` + `Riser Outlet <-> Outlet Inlet` (or `Pipe <-> Outlet Inlet` if no riser); `Scope = Design Only` items omit internal BOM output while **still selecting boundary fittings** joining `Design Only` to `Design + BOM` stages.

---

## 10. Projections, Image Calibration, Digitizer Registration & Plot Layout Math

1. **`SHP` / `CSV` `UTM WGS84 Projection` & Coordinate Span Scaling:**
   - Geographic decimal-degree `(Longitude, Latitude)` imports assume **WGS84** datum exclusively and project onto **Universal Transverse Mercator (UTM)** (`60` zones $\times$ `North`/`South`, meters; exact Transverse Mercator series truncation order is **`UNKNOWN`**; `.SHP`/`.CSV` contour imports stage through an internal background `.DXF` conversion).
   - `User Origin (X0, Y0)` shifts displayed/reported coordinates $(X - X_0, Y - Y_0)$ without modifying stored world coordinates.
   - **Large-Span Thresholds:** Coordinate spans $> \mathbf{12.5\text{ km}}$ engage an internal display scale factor (e.g., `20`); spans $> \mathbf{66\text{ km}}$ (`41 miles`) emit a coordinate-range warning requiring stray-entity deletion followed by `File -> Compress`.
2. **`Modify -> Scale Image` (`Scale` Dialog):**
   - Given 2 clicked points $P_1, P_2$ ($L_{\text{marked}} = \|P_2 - P_1\|$) and user-entered $L_{\text{scaled}}$, multiplies both image width and height uniformly by $S_{\text{img}} = L_{\text{scaled}} / L_{\text{marked}}$ (preserving aspect ratio; exact fixed anchor corner/center during resize is **`UNKNOWN`**).
3. **Optional `Settings -> Digitizer -> Scale` & `Reference` Registration:**
   - `Scale`: Axis-aligned scaling $X = \alpha u,\ Y = \alpha v$ ($\alpha = S_{\text{US}}\text{ ft/in}$ or $S_{\text{metric}}/1000\text{ m/mm}$).
   - `Reference`: Given 2 puck points $T_1, T_2$ ($\Delta T = \|T_2 - T_1\| > 0$), 2 world points $W_1, W_2$ ($\Delta W = \|W_2 - W_1\|$), and `Scale` $S_{\text{entered}}$, checks $|S_{\text{calc}} - S_{\text{entered}}| / S_{\text{entered}} > 5\%$ where $S_{\text{calc}} = \Delta W / \Delta T$. **Even when the user clicks `[Yes]` on a `> 5%` warning, the transform ALWAYS uses $\alpha(S_{\text{entered}})$ (never $S_{\text{calc}}$)** with rotation $\phi = \operatorname{atan2}(\Delta Y, \Delta X) - \operatorname{atan2}(\Delta v, \Delta u)$ *(exact residual anchor between $T_1$ and midpoint is **`UNKNOWN`**)*.
4. **`Plot Layout -> [Calculate]` & `Legend` Row-Overflow Math:**
   - `[Calculate]` computes `Print Scale` from the **current zoomed canvas viewport** ($W_{\text{view}}, H_{\text{view}}$) against the template's `Active Area` / printable `Margins` ($W_{\text{avail}}, H_{\text{avail}}$): $S = \max(W_{\text{view}} / W_{\text{avail}}, H_{\text{view}} / H_{\text{avail}})$ in consistent units *(whether `[Calculate]` snaps to standard architectural ratios or returns exact ratio is **`UNKNOWN`**)*.
   - **Legend Row Pitch (`Between Line Spacing` $p_{\text{space}}\%$, default `50%`):**
     $$\Delta y_{\text{row}} = h_{\text{text}} \cdot \left(1 + \frac{p_{\text{space}}}{100}\right)$$
     Rows populate downward inside the Legend `Fill` rectangle ($y_0 - k \Delta y_{\text{row}} \ge y_{\min,\text{fill}}$); excess rows spill sequentially into same-`Type` Legend frames sorted by ascending integer **`Order = 1, 2, ...`**.

---

## 11. Automatic Labeling & `Pipe Reductions` Placement Methods

1. **`Combine Pipe Labels` Collinear Graph-Merging Algorithm:**
   - Merges connected pipes into one combined label summing `#LENGTH#` / `#LENGTH3D#` / `#ROLLS#` / `#ROLLS3D#` iff: (a) same network domain (`Zone` and `Mainline` merge independently; an inline control valve does not split mainline merging), (b) identical catalog pipe item/diameter, (c) **cumulative deflection angle across the merged chain $<$ `Angle tolerance` (`5°` default)**, and (d) **no pipe-to-pipe branch tee** occurs (`Tapes` and connected spraylines attached to a zone submain do **not** count as branches!).
   - Hydraulic keywords (`#HY_*#`, `#ACTFLOW#`) output **`****`** whenever `Combine Pipe Labels` is checked, and output nominal flow or **`N/A`** before `Design` has run.
2. **Label Alignment, `Check Label Length` (`0.9`) & `Move Tolerance` (`0.01 m`):**
   - Point labels render horizontally (`0°`); linear/multi-segment labels align parallel to the **longest single segment** $L_{\text{max\_seg}}$ (normalized upright for readability; exact flip angle threshold & perpendicular pixel/world offset are **`UNKNOWN`**).
   - When `Check Label Length` is checked, a linear item's label is created iff $W_{\text{label}} \le \text{LengthAllowance} \cdot L_{\text{max\_seg}}$ (`0.9` default).
   - During `Update Labels`, any label manually moved by $\Delta d > \text{MoveTolerance}$ (`0.01 m` / `0.0328 ft`) keeps its custom coordinates; labels within $\Delta d \le \text{MoveTolerance}$ snap to the regenerated default position. Stretching a pipe/tape by moving a connected point item deletes that pipe/tape's label.
   - **Rounding & Arithmetic:** `#KW;step#` rounds to $s \cdot \text{round}(x / s)$; `#<kw>[;step]<op>[<val_or_kw>]#` evaluates `+`, `-`, `*`, `/`, `^`, `|` ($|a-b|$), `%` (modulo).
3. **`Draw -> Pipe Reductions` Placement Method:**
   - Detects junctions (and inline `Valves`/`Pumps`/`Misc. Hydraulic` when `Include hydraulic items` is checked) joining pipes of unequal diameter within the active selection (both larger and smaller pipe must be selected, or `Select All` if none selected).
   - Places symbol on the **smaller-diameter pipe** with triangle base toward the junction and apex pointing down the smaller pipe, at world offset distance from the junction:
     $$L_{\text{sym,world}} = B_{\text{base}} \cdot \frac{S_{\text{sym}}}{5}, \qquad d_{\text{offset}} = k_{\text{space}} \cdot L_{\text{sym,world}}$$
     where $B_{\text{base}}$ is `Base database symbol size`, $S_{\text{sym}}$ is `Symbol Size` (`5` default), and $k_{\text{space}}$ is `Symbol Spacing` (`1` default). Inherits the smaller pipe's catalog color when `Use pipe colours` is checked.

---

## 12. Geometric CAD Algorithms

1. **`Hatch` vs. `Fill` (`Seed` `< 100` Screen-Object Bailout & Island Asymmetry):**
   - `Hatch -> Seed` and `Fill -> Seed` **abort without filling whenever $\ge 100$ objects are currently visible in the screen viewport** (requiring the user to zoom in first).
   - **Island Hole Asymmetry:** `Hatch -> Seed`, `Fill -> Seed`, and `Hatch -> Selection` leave enclosed interior closed objects **unhatched/unfilled** (island holes excluded), whereas **`Fill -> Selection` solid-fills enclosed selected inner objects as well** (union fill).
2. **`Double Line`:** Offsets `Left Offset` and `Right Offset` perpendicular to the directed forward travel vector $\vec{v}_i = P_{i+1} - P_i$ with mitered corners, outputting independently selectable rail lines plus an optional interior solid `Fill`.
3. **`Bezier` & `Spline` Curves:** `Single Bezier` takes **endpoints first, tangent handles second** (`Click 1 = P0`, `Click 2 = P3`, `Click 3 = P1`, `Click 4 = P2`); `Continuous Bezier` constructs a smooth $C^1$ cubic chain through clicked knots (explodable into `Single Bezier` segments; exact internal tangent-knot weight formula **`UNKNOWN`**); `Spline` fits a smooth non-explodable interpolating curve through construction vertices (exact spline basis **`UNKNOWN`**).
4. **`Dimension` Witness-Line `Extension` State Machine:** Projects $\Delta\vec{p}$ onto `Horizontal`, `Vertical`, `Aligned`, or `Angle` axis $\hat{u}$. Witness lines always extend `Above` ($d_{\text{above}}$) past the dimension line: (a) `Proximity Fixed` checked $\rightarrow$ locks dimension line at $d_{\text{off}} + d_{\text{below}}$ from object; (b) `Proximity Fixed` unchecked + `Stretch` checked $\rightarrow$ stretches witness line from clicked dimension line to gap $d_{\text{off}}$ from object; (c) both unchecked $\rightarrow$ ignores $d_{\text{off}}$ and extends witness line fixed `Below` ($d_{\text{below}}$) toward object.

---

## 13. BOM Takeoff, Rounding/Rolls, Assemblies (`Y`/`A`/`X`), Multipliers & Costing

### 13.1 Pipe Length Allowance, Rounding & Rolls Across All 5 BOM Reports
Starting from summed 3D pipe length $L_{3D}$ per catalog pipe:
1. Add `Extra Allowance (%)`: $L_1 = L_{3D} \cdot (1 + \text{Extra\%} / 100)$.
2. Upward `Rounding` ($r > 0$): $L_2 = \lceil L_1 / r \rceil \cdot r$.
3. `Roll / Len` ($R_{\text{roll}} > 0$): converts $L_2$ into rolls/sticks (emitting a table validation warning whenever $R_{\text{roll}}$ is not an integer multiple of $r$).

| BOM Report | `Extra Allowance %` | `Rounding` (Upward) | `Roll / Len` | Report-Specific Rule & Manual Discrepancy Note |
|---|---|---|---|---|
| `B.O.M.` | **Yes** | **Yes** | **Yes** | Unpriced material totals. |
| `Zone / Mainline BOM` | **Yes** *(rounded half-up to integer)* | **NO** | **Yes** | Rounds both extra allowance and total length to nearest whole integer (`< 0.5` down, `>= 0.5` up) without applying `Rounding` increment $r$. |
| `B.O.M. by Supplier` | **Yes** | **Yes** | **Yes** | Page-broken per 4-char `Supplier Cost Code`. |
| `Junction B.O.M.` | **NO** | **NO** | **NO** | Exact unrounded lengths/quantities per node `UID` and `(X, Y)`. |
| `B.O.M. with Costs` | **Yes\*** | **Yes\*** | **Yes\*** | *\*Authoritative Reference Section confirms `Extra Allowance`, `Rounding`, and `Roll/Len` apply; one older tutorial paragraph claims unrounded lengths.* |

### 13.2 Assembly `Usage` Codes (`Y`, `A`, `X`, `N`) & Unit Pricing Formulas
- **Assembly Cost & Reporting:** Header cost dynamically sums $\sum (\text{member qty} \times \text{member price})$; hydraulic solver uses only header hydraulic coefficients. In BOMs: **`Y`** explodes into constituent members; **`A`** prints as 1 assembly row; **`X`** prints as 1 assembly row **plus** an end-of-report constituent breakdown table (controlled by `Select Items to Report -> Exploded Assemblies`).
- **Component Unit Price (`Default pricing type` + `Margin or discount %` $p$):**
  1. `Wholesale`: $P_{\text{unit}} = P_{\text{wholesale}} \times (1 + p / 100)$
  2. `Retail`: $P_{\text{unit}} = P_{\text{retail}} \times (1 - p / 100)$
  3. `Multiplier`: $P_{\text{unit}} = P_{\text{base,supplier}} \times M_A \times \left(\prod_{k \in \{B,C,D\}\text{ enabled}} M_k\right) \times (1 - p / 100)$ *(Note: three manual sections state `Multiplier` applies to `B.O.M. with Costs`, while one overview paragraph states `Retail`/`Wholesale` only).*
- **Labor, Mileage, Installation & Tax (`#LCOST#`, `#MCOST#`, `#ICOST#`, `#TAXR#`):**
  - `#LCOST#` $= \text{Labour (hrs)} \times \text{Labor charge}$; `#MCOST#` $= \text{Mileage} \times \text{Mileage charge}$; `#ICOST#` $=$ `Installation cost` (excl. tax); `#TAXR#` $=$ `Tax rate %`.
  - Built-in `B.O.M. with Costs` sums **component material prices only** (`Total Price`); how `#LCOST#`, `#MCOST#`, `#ICOST#`, and `#TAXR#` combine into grand-total client quotes is report-template-defined (**`UNKNOWN`** in core solver).

---

## 14. Project & Catalog Maintenance Methods

1. **`File -> Repair` 10-Step Integrity & Heal Method** *(operable on active project in memory — non-undoable, persisted only on `File -> Save` — OR on an unopenable disk project when invoked from a clean `File -> New` workspace)*:
   1. Removes hydraulic records missing their paired CAD drawing entity.
   2. Deletes orphan 0-connection junctions.
   3. Fixes/removes hydraulic entities with invalid/insufficient port counts.
   4. Deletes self-looped pipes, zero-length pipes, and duplicate parallel pipes between the same two nodes.
   5. Flags/fixes illegal cross-domain connections (`Mainline` connected directly to `Zone`).
   6. Reconciles drifted `(X, Y)` coordinates between logically connected point entities.
   7. Snaps pipe/lateral endpoints back to their connected node coordinates.
   8. Repairs broken paired-entity links (`Outlet <-> Wetted Radius`, `Entity <-> Automatic Label`).
   9. Purges unused component records from the project's embedded local catalog snapshot.
   10. Refreshes remaining embedded catalog records (and visual entity symbols/colors if `Update Entities from Database` is checked) from the external working catalog, writing all repair actions to `Reports -> View Errors`.
2. **`File -> Compress`:** Sequentially compacts internal `UID` arrays to eliminate deletion/import gaps and resets large-span coordinate display scaling back to `1` once stray far-field CAD entities are removed (`span <= 12.5 km`).
3. **Catalog `File -> Merge`:** Appends non-matching records from read-only `Source` catalog into `Destination` catalog and writes an audit report file *(exact internal duplicate-match key across `Description` and/or `Warehouse Code` and overwrite-vs-skip behavior: **`UNKNOWN`**)*.
4. **Catalog `Tools -> Clean Fields` & `Delete Orphan Nozzles`:** `Clean Fields` (requiring all open catalogs closed first) writes a `~tmp` backup copy, truncates/pads string columns to exact schema character limits (`4`, `12`, `32`, `40` chars), and sanitizes null/invalid floating-point fields. `Delete Orphan Nozzles` deletes all `Nozzles` rows not linked to at least one `Outlet`.
5. **Dual-Trigger Working Catalog Timestamp Synchronization:** Projects store the modification timestamp of their external working catalog. On **`File -> Open`** AND whenever **`Design -> Design`** is invoked on an already-open project, if the working catalog's timestamp is newer (or the Catalog Editor is open), the project updates hydraulic/pricing parameters in its embedded catalog snapshot (color-coding `Change` dropdown items **Black** = active, **Green** = disabled, **Red** = deleted from working catalog), while refreshing canvas visual colors/line-types/symbols **only** when `Settings -> Irrigation Items -> Update Entities from Database` is checked.
