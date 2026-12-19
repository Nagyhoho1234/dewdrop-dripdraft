# Authoritative Engineering & Product Decisions

This document records the authoritative product-owner and engineering decisions resolving every question (`OQ-01` through `OQ-18`) previously tracked in [`OPEN_QUESTIONS.md`](OPEN_QUESTIONS.md).

> **Governance Rules**
> - All 18 questions are **CLOSED**. Do not reopen resolved product-scope decisions during later milestones.
> - **`UNVERIFIED_AGAINST_REFERENCE`** marks a provisional numerical or behavioral implementation hypothesis — NOT an open product question.
>   - Implement these behaviors behind focused internal interfaces with numerical regression tests.
>   - Do **not** expose them as user-facing compatibility settings or toggles.
>   - Do **not** block development while awaiting external reference verification.
> - Future reference-output checks are tracked independently in Section 3 (`REF-VER-01`–`REF-VER-06`).

---

## 1. Decision Summary Matrix

| Decision | Open Question | Status | Verification Tag | Impacted Milestones | Summary |
|---|---|---|---|---|---|
| [`DEC-01`](#dec-01-oq-01) | `OQ-01` | CLOSED | Product Decision | M4, M6, M8 | Exclude integral-emitter tapes/driplines from MVP |
| [`DEC-02`](#dec-02-oq-02) | `OQ-02` | CLOSED | `UNVERIFIED_AGAINST_REFERENCE` | M6 | Standard SI Hazen-Williams + 3D pipe length |
| [`DEC-03`](#dec-03-oq-03) | `OQ-03` | CLOSED | `UNVERIFIED_AGAINST_REFERENCE` | M2, M4 | Outlet intensity = flow / wetted sector area |
| [`DEC-04`](#dec-04-oq-04) | `OQ-04` | CLOSED | `UNVERIFIED_AGAINST_REFERENCE` | M6 | Unweighted least squares over unregulated outlets; exclude PRV branches |
| [`DEC-05`](#dec-05-oq-05) | `OQ-05` | CLOSED | Product Decision | M6, M7 | PC (`n = 0`) catalog limits, per-outlet validation, `"mixed limits"`, worst normalized deviation |
| [`DEC-06`](#dec-06-oq-06) | `OQ-06` | CLOSED | `UNVERIFIED_AGAINST_REFERENCE` | M6 | Interpolate smooth-pipe roughness `C` from documented table |
| [`DEC-07`](#dec-07-oq-07) | `OQ-07` | CLOSED | `FIXED_TO_DOC_TABLE` (tie-break `NOT_VERIFIED`) | M6 | `2.0 m/s` zone, `1.5 m/s` mainline, `1000` iter (`REF-VER-05`); explicit non-convergence; cost/pressure/ID tie-breaking |
| [`DEC-08`](#dec-08-oq-08) | `OQ-08` | CLOSED | Product Decision | M5, M6 | Flat elevations first; later constrained Delaunay/TIN; unknown + warning outside domain |
| [`DEC-09`](#dec-09-oq-09) | `OQ-09` | CLOSED | `DOCUMENT_VERIFIED` | M6 | Under-pressurized PRV follows `FQHelp` §6.12.3 `DES 602` (unadjusted zone pressures + warning) |
| [`DEC-10`](#dec-10-oq-10) | `OQ-10` | CLOSED | Product Decision | M5, M7 | Partition shared `Contrib. Area` proportionally by zone flow |
| [`DEC-11`](#dec-11-oq-11) | `OQ-11` | CLOSED | Product Decision | M8 | Support `Wholesale`, `Retail`, and `Multiplier` pricing; display active basis |
| [`DEC-12`](#dec-12-oq-12) | `OQ-12` | CLOSED | Product Decision | M2, M8 | Explicit `price_basis` (`per_length`/`per_roll`, legacy default `per_length`); whole-roll charging |
| [`DEC-13`](#dec-13-oq-13) | `OQ-13` | CLOSED | Product Decision | M1, M2, M8, M9, M10 | JSON projects, SQLite catalogs with migrations, SI internal units, structured ports, no nozzle assemblies, defer label math, referenced binaries |
| [`DEC-14`](#dec-14-oq-14) | `OQ-14` | CLOSED | Product Decision | M3, M9, M10 | Defer OLE embedding, WinTab digitizers, and serial pen plotters |
| [`DEC-15`](#dec-15-oq-15) | `OQ-15` | CLOSED | Product Decision | M2, M3, M4 | Multi-step Undo/Redo for editing |
| [`DEC-16`](#dec-16-oq-16) | `OQ-16` | CLOSED | Product Decision | M2 | Link default nozzles by stable unique catalog ID |
| [`DEC-17`](#dec-17-oq-17) | `OQ-17` | CLOSED | Product Decision | M2, M8 | Cross `Major` ports = opposite primary axis; `Minor` ports = opposite perpendicular axis |
| [`DEC-18`](#dec-18-oq-18) | `OQ-18` | CLOSED | Product Decision | M3, M4 | Keyboard coordinate entry for hydraulic & geometric placement; defer general conversion; singleton WS conversion only |
| [`DEC-19`](#dec-19) | — | CLOSED | Product Decision | All UI, M7, M9 | User-facing numbers use the OS decimal separator (Win/Linux/macOS); machine formats stay `.` |
| [`DEC-20`](#dec-20) | — | CLOSED | Product Decision | M9, M11 | Label templates are project data: `.` and `,` both accepted as decimal; only output is localized |
| [`DEC-21`](#dec-21) | — | CLOSED | Product Decision | M5, M6, M7, M8, M9 | Junction "user-set elevation" flag; otherwise elevation is a cache; one shared resolver |
| [`DEC-22`](#dec-22) | — | CLOSED | Product Decision | M8 | Rolls = tolerant ceil(real length incl. allowance / roll length) |
| [`DEC-23`](#dec-23) | — | CLOSED | Product Decision | M8 | Per-roll pipe without roll length: 1 roll, visible row marker, warning |
| [`DEC-24`](#dec-24) | — | CLOSED | Product Decision | M2, M6 | PC dripper constant-flow (`n = 0`) fallback only when flow CV ≤ 5 % |

---

## 2. Decision Records

### <a id="dec-01-oq-01"></a>DEC-01 (`OQ-01`): Integral-Emitter Landscape Driplines / Tapes
- **Status:** REOPENED — Scheduled as **Milestone 13** (see release audit remediation; NOT satisfied by discrete emitters).
- **Decision:** Reopen from v1.0 MVP exclusion. Integral-emitter landscape driplines/tapes are now tracked explicitly under Milestone 13 (`REQ-DOM-050` / `REQ-CALC-010`) grounded in `FQHelp` §2.4.11 & §3.8.2 (`Iteration` emitter barb factor $K_d$, emitter constant/index/spacing, `Nominal SDR`, `Regulated` submain differential, non-computer-sized, no telescoping/junctions, polyline bends). Do not fake parity using discrete emitters.

### <a id="dec-02-oq-02"></a>DEC-02 (`OQ-02`): Standard SI Hazen-Williams & 3D Pipe Friction Length
- **Status:** CLOSED
- **Verification Tag:** `UNVERIFIED_AGAINST_REFERENCE` (provisional implementation hypothesis)
- **Decision:** Compute pipe friction headloss using standard SI Hazen-Williams ($h_f = 10.674 \cdot L \cdot Q^{1.852} \cdot C^{-1.852} \cdot d^{-4.8704}$ with $Q$ in $\text{m}^3/\text{s}$ and $L, d, h_f$ in $\text{m}$) over 3D hydraulic pipe length $L_{3D}$ (which reduces identically to $L_{2D}$ on flat plans). Implement behind a focused internal friction-loss interface with numerical regression tests; do not expose as a user-facing setting.

### <a id="dec-03-oq-03"></a>DEC-03 (`OQ-03`): Single-Outlet Intensity Formula
- **Status:** CLOSED
- **Verification Tag:** `UNVERIFIED_AGAINST_REFERENCE` (provisional implementation hypothesis)
- **Decision:** Compute single-outlet application intensity as outlet discharge divided by wetted sector area: $I = Q / (\pi R^2 \cdot \theta / 360)$, converted to the active display precipitation unit (`mm/h` or `in/h`) at the UI boundary. Implement behind a focused helper with regression tests (`Matched` constant across arc changes, `Variable` inverse-$\theta$ scaling); do not expose as a user-facing setting.

### <a id="dec-04-oq-04"></a>DEC-04 (`OQ-04`): Least-Squares Required Downstream Control Valve Pressure
- **Status:** CLOSED
- **Verification Tag:** `UNVERIFIED_AGAINST_REFERENCE` (provisional implementation hypothesis)
- **Decision:** Compute required downstream control valve pressure using unweighted least squares over unregulated downstream outlets $U$ (excluding PRV-regulated branches):
  $$H_{\text{req,valve,DS}} = \frac{1}{|U|} \sum_{i \in U} \left(H_{\text{nom},i} + \Delta H_{\text{valve} \to i}\right)$$
  Implement behind a focused internal solver helper with numerical regression tests; do not expose as a user-facing setting.

### <a id="dec-05-oq-05"></a>DEC-05 (`OQ-05`): Pressure-Compensating (`n = 0`) and Mixed Outlets
- **Status:** CLOSED (Product Decision — modified from recommended default)
- **Decision:**
  - When a nozzle has flow exponent $n = 0$ (pressure-compensating), use the catalog `[Minimum Pressure, Maximum Pressure]` as its allowable operating pressure interval; flow remains pressure-independent within that interval.
  - Validate every outlet against its own allowable limits.
  - Do **not** substitute a primary outlet's nominal pressure for the whole zone.
  - If a common zone-level pressure envelope is not meaningful across heterogeneous outlets, report `"mixed limits"`.
  - Report the worst normalized deviation relative to each outlet's own target or allowable range.
  - Nominal flow editing may remain available; editing nominal flow changes demand, not pressure responsiveness.

### <a id="dec-06-oq-06"></a>DEC-06 (`OQ-06`): Smooth-Pipe Roughness `C` for Outlet Connectors (Risers)
- **Status:** CLOSED
- **Verification Tag:** `UNVERIFIED_AGAINST_REFERENCE` (provisional implementation hypothesis)
- **Decision:** Interpolate Hazen-Williams roughness $C$ from the documented smooth-pipe reference table by `Equiv. Length Diameter` (`13 mm -> 137.2` up to `300 mm -> 150.0`), clamping at table endpoints. Implement behind a focused helper with regression tests; do not expose as a user-facing setting.

### <a id="dec-07-oq-07"></a>DEC-07 (`OQ-07`): Pipe-Sizing Defaults, Non-Convergence & Deterministic Tie-Breaking
- **Status:** CLOSED (Modified from recommended default)
- **Verification Tag:** `FIXED_TO_DOC_TABLE` for defaults (`FQHelp` Fig 5-117 / Fig 5-119; tracked under `REF-VER-05`); tie-breaking remains `NOT_VERIFIED` against original reference outputs.
- **Decision:**
  - Implemented defaults match `FQHelp` Fig 5-117 / Fig 5-119: `maxZonePipeVelocityMs = 2.0 m/s`, `maxMainlinePipeVelocityMs = 1.5 m/s`, `maxVelocityIterations = 1000`, and `mainlineAnalysisFactor = 0.001` (`REF-VER-05`). *(Documentation discrepancy: `FQHelp` Fig 5-119 screenshot shows `D.E.M. Grid Size = 100` and `Max. contours for interpolation = 100`, whereas `FQHelp` text p. 555 specifies `0` auto and `20` — implemented defaults retain `0.0` and `20`, keeping `REF-VER-05` tracking intact.)*
  - Failure to converge MUST return an explicit non-converged result (never silently accept an unconverged state).
  - For hydraulically equivalent eligible pipe candidates, rank deterministically by:
    1. Lowest cost under the active pricing basis.
    2. Lowest sufficient allowable-pressure class.
    3. Stable catalog ID (lexicographical).
  - Catalog display/sort order MUST NOT affect engineering selection.

### <a id="dec-08-oq-08"></a>DEC-08 (`OQ-08`): Terrain Elevation & DEM Interpolation
- **Status:** CLOSED (Product Decision — modified from recommended default)
- **Decision:**
  - Implement flat-project elevations first so terrain modeling does not block initial hydraulic milestones.
  - Later implement constrained Delaunay / TIN interpolation respecting contour segments as constraints.
  - Interpolate linearly inside the supported triangulation domain.
  - Outside the supported domain, return **unknown elevation** (`std::nullopt`) with an explicit warning; do **not** silently clamp to the nearest elevation.

### <a id="dec-09-oq-09"></a>DEC-09 (`OQ-09`): Under-Pressurized PRV Behavior (`DES 602`)
- **Status:** CLOSED (Amended — `DOCUMENT_VERIFIED`)
- **Verification Tag:** `DOCUMENT_VERIFIED` (`FQHelp` §2.4.9 lines 4088–4095 & §6.12.3 `DES 602` lines 27594–27600)
- **Decision:** Explicit `FQHelp` `DES 602` documentation supersedes the earlier provisional passive-loss hypothesis:
  - When `upstreamHeadM >= setPressureM + minLossM` (including exact threshold and zero flow where `minLossM = headlossIntercept`), the PRV regulates downstream pressure to `setPressureM`.
  - When `upstreamHeadM < setPressureM + minLossM`, the PRV emits `DES 602: Pressure too low to operate PRV. No adjustments made.` and pressures **throughout the zone** are left unadjusted (`downstreamHeadM = upstreamHeadM`, `headlossM = 0.0`).

### <a id="dec-10-oq-10"></a>DEC-10 (`OQ-10`): Multi-Zone Contributing Area Partitioning
- **Status:** CLOSED (Product Decision)
- **Decision:** Partition shared `Contrib. Area` proportionally by zone flow within the shared `Irrigation Area` ($\text{Area}_A \times Q_{z,A} / Q_A$).

### <a id="dec-11-oq-11"></a>DEC-11 (`OQ-11`): Pricing Modes in `BOM with Costs`
- **Status:** CLOSED (Product Decision)
- **Decision:** Support `Wholesale`, `Retail`, and `Multiplier` pricing consistently in `BOM with Costs`, and display the active pricing basis explicitly in the report header.

### <a id="dec-12-oq-12"></a>DEC-12 (`OQ-12`): Roll Pricing Basis (`price_basis`)
- **Status:** CLOSED (Product Decision — modified from recommended default)
- **Decision:**
  - Add an explicit catalog `price_basis` field on pipe items supporting `per_length` and `per_roll`.
  - For legacy records with an unknown or omitted basis, default to `per_length`.
  - Apply `Extra Allowance %` and required length `Rounding` first.
  - Calculate whole rolls/sticks ($\lceil L_2 / R_{\text{roll}} \rceil$), then charge: `roll_count × roll_length × per_length_price` (when `price_basis == per_length`; when `price_basis == per_roll`, charge `roll_count × per_roll_price`).

### <a id="dec-13-oq-13"></a>DEC-13 (`OQ-13`): Storage Formats, Internal Units, Connection Codes & Scope
- **Status:** CLOSED (Product Decision — refined from recommended default)
- **Decision:**
  - Use versioned deterministic JSON (`.irrproj`) for project files.
  - Use SQLite (`.irrcat`) with stable IDs and schema migrations for component catalogs.
  - Use SI units internally across domain, catalog, and solver engines; convert only at UI and import/export boundaries.
  - Store connection codes as structured attributes (`matching_code`, `gender`, `connection_type`, `nominal_diameter_mm`).
  - Nozzle assemblies: **REOPENED — Scheduled as Milestone 12** (`FQHelp` §3.7.3.1 permits assemblies in all groups except pipe, tape, and wire). Support stable catalog IDs, recursive cycle prevention, BOM (`Y`/`A`/`X`), pricing, hydraulic resolution, and save/load.
  - Arithmetic label expressions (`#KEYWORD+[number]#` / `#KEYWORD-[number]#`): **REOPENED — Scheduled as Milestone 11**. Implement documented keyword + numeric offset grammar (with optional `;step` rounding), unit awareness, missing-keyword handling, and deterministic formatting.
  - Keep large binary resources (e.g., raster images) as separate referenced files rather than embedding raw bytes in project JSON.
  - **Binary DWG Support (Amended Release Blocker):** Native binary `.dwg` import and export are **required** release deliverables under `REQ-PERS-006` (implemented using GNU LibreDWG via vcpkg, reporting unsupported entity types individually as warnings; DXF-only recommendations are not acceptable).

### <a id="dec-14-oq-14"></a>DEC-14 (`OQ-14`): Legacy Hardware & OS Integrations (`WONT_FIX_LEGACY`)
- **Status:** **`WONT_FIX_LEGACY`** (Permanent Non-Blocking Exclusion)
- **Decision:** OLE container embedding, WinTab digitizer tablets, and direct serial pen plotters are permanently excluded as **`WONT_FIX_LEGACY`** and do not block release. Modern clipboard, OS printing, PDF/raster/CAD (including binary DWG) export, and raster underlay calibration remain required.

### <a id="dec-15-oq-15"></a>DEC-15 (`OQ-15`): Multi-Step Undo/Redo
- **Status:** CLOSED (Product Decision)
- **Decision:** Implement command-pattern multi-step `Undo`/`Redo` for canvas editing (and catalog editing in M2), subsuming single-level `Undelete`.

### <a id="dec-16-oq-16"></a>DEC-16 (`OQ-16`): Default Nozzle Linking by Unique Catalog ID
- **Status:** CLOSED (Product Decision)
- **Decision:** Reference linked and default nozzles by stable unique catalog ID (`CatalogItemId`), never by a truncated 10-character description prefix. Display full descriptions in the UI.

### <a id="dec-17-oq-17"></a>DEC-17 (`OQ-17`): Reducing Cross Port Topology
- **Status:** CLOSED (Product Decision)
- **Decision:** A `Cross` item's `Major` ports form the opposite collinear primary through-axis `(port 1, port 3)`, and its `Minor` ports form the opposite collinear perpendicular cross-axis `(port 2, port 4)`.

### <a id="dec-18-oq-18"></a>DEC-18 (`OQ-18`): Coordinate Entry & Geometric-to-Hydraulic Conversion
- **Status:** CLOSED (Product Decision — modified from recommended default)
- **Decision:**
  - Allow precise keyboard coordinate entry for both hydraulic and geometric point placement.
  - Defer general geometric-to-hydraulic conversion until basic creation workflows work.
  - Later permit conversion of one selected `Point`, `Symbol`, or `Circle` into the singleton `Water Supply` only when no `Water Supply` already exists.

### <a id="dec-19"></a>DEC-19: System Decimal Separator for User-Facing Numbers (2026-12-19)
- **Status:** CLOSED (Product Decision)
- **Decision:** Every number shown to or typed by the user follows the operating-system decimal separator on Windows, Linux and macOS (`QLocale::system()` at start-up → core `DisplayNumberFormat`). When the decimal separator is `,`, the list/pair separator is `;` (e.g. coordinate entry `650123,5; 5250000,25`). Parsing accepts the display separator and `.`. Machine formats stay `.`: project JSON, catalogs, DXF/MIF/SHP/DWG, report XML, QSettings, templates. If the OS separator is neither `.` nor `,`, the classic `.` format is used.
- **Implementation:** `include/irrigation/contracts/number_format.hpp`, `src/ui/number_locale.hpp`, `setlocale(LC_NUMERIC, "C")` in `main`.

### <a id="dec-20"></a>DEC-20: Label Templates Are Locale-Independent Project Data (2026-12-19)
- **Status:** CLOSED (Product Decision)
- **Decision:** Template operands, the `;step` rounding argument and numeric `USER`/`DEPTH` tag values accept both `.` and `,` as decimal separator on every machine (unambiguous: `;` separates the step, `,` is not otherwise used in the grammar). Only the rendered label text is localized (DEC-19).

### <a id="dec-21"></a>DEC-21: Junction Elevation — User-Set Flag and Shared Resolver (2026-12-19)
- **Status:** CLOSED (Product Decision)
- **Decision:** Junction-type nodes carry a persisted `elevation_user_set` flag (legacy files: `false`). A hand-entered elevation (Entity Properties "Override elevation", explicit API) sets it and is always respected. Without the flag `elevationM` is only a cache: terrain runs re-sample it from the TIN, flat runs reset it to `0`. The hydraulic engine, BOM, reports, fitting selection, labeling, terrain tools and CAD export all resolve elevations through one `NodeElevationResolver` (user-set → TIN sample → `0`, unknown + warning outside the TIN domain per DEC-08).

### <a id="dec-22"></a>DEC-22: Whole-Roll Count (2026-12-19)
- **Status:** CLOSED (Product Decision) — refines DEC-12
- **Decision:** Rolls = `ceil(length including allowance / roll length)` with a small tolerance against floating-point noise, for both the normal and the Zone/Mainline BOM (100.4 m on 100 m rolls → 2 rolls; 0.4 m → 1 roll). The displayed length may remain rounded.

### <a id="dec-23"></a>DEC-23: Per-Roll Pipe Without Roll Length (2026-12-19)
- **Status:** CLOSED (Product Decision) — refines DEC-12
- **Decision:** A `per_roll` priced pipe whose catalog roll length is missing or zero is costed as 1 roll per BOM line, the row shows "roll length missing", and the BOM carries warning `BOM-ROLL-LEN-MISSING`.

### <a id="dec-24"></a>DEC-24: Pressure-Compensating Flat-Curve Fallback (2026-12-19)
- **Status:** CLOSED (Product Decision) — refines DEC-05
- **Decision:** The curve fitter falls back to constant flow (`n = 0`) only when the population coefficient of variation of the measured flows is ≤ 5 %; otherwise it performs the power fit and reports the existing low-R² warning when the fit is poor.

---

## 3. Reference-Output Verification Blockers (`REF-VER-01` – `REF-VER-06`)

> **Governance Update (Post-Stage A Audit):** `REF-VER-01`–`REF-VER-06` are **RELEASE VERIFICATION BLOCKERS**, NOT non-blocking notes. No item may be marked `VERIFIED` merely because a formula is standard, code looks reasonable, unit tests match the implementation, or no crash occurs. Items without original reference software outputs remain strictly **`NOT_VERIFIED`** with manual worksheets in [`docs/audit/REF_VER_WORKSHEET.md`](audit/REF_VER_WORKSHEET.md).

| Task ID | Decision | Hypothesis Under Verification | Audit Status | Target Interface / Module |
|---|---|---|---|---|
| `REF-VER-01` | `DEC-02` | Exact Hazen-Williams prefactor/exponents and 2D vs. 3D friction length | `NOT_VERIFIED` | M6 `computeHazenWilliamsHeadlossM` |
| `REF-VER-02` | `DEC-03` | Single-outlet `Intensity` denominator (sector area vs. head-to-head square) and rounding | `NOT_VERIFIED` | M2/M4 `computeSingleOutletIntensityMmh` |
| `REF-VER-03` | `DEC-04` | Least-squares required downstream valve pressure objective for mixed nominal pressures & PRV branches | `REF-VER-03` (`NOT_VERIFIED`, qualitative match in `FQHelp` §6.7.5) | M6 `computeRequiredValvePressureLs` |
| `REF-VER-04` | `DEC-06` | Reference smooth-pipe Hazen-Williams `C` values — **corrected to verbatim 15-row `FQHelp` Appendix C table** | `FIXED_TO_DOC_TABLE` (riser runtime parity `NOT_VERIFIED`) | M6 `interpolateSmoothPipeRoughnessC` |
| `REF-VER-05` | `DEC-07` | Factory defaults — **corrected to `FQHelp` Fig 5-117/5-119 (`2.0 m/s` zone, `1.5 m/s` mainline, `1000` iters, `0.001` factor)** | `FIXED_TO_DOC_TABLE` | M6 `DesignParameters` defaults |
| `REF-VER-06` | `DEC-09` | Under-pressurized inline PRV (`FQHelp` §2.4.9 & §6.12.3 `DES 602` lines 27594–27600) | `DOCUMENT_VERIFIED` | M6 `evaluateInlinePrv`, `hydraulic_engine.cpp` |

### Resolved Discrepancy: Outlet Pressure / Flow Variation (%) (`REF-VAR-01`)
- **Status:** `DOCUMENT_VERIFIED` (implemented in `computeOutletVariationPct` / `hydraulic_engine.cpp`).
- **Evidence:** `IRRICAD_Standalone_Tutorials` §1.1.4.5 Fig 4-2 (`page_0016_fig_01.png`: `(55.07 − 44.77) / 55.07 × 100 = 18.70%`, `(469.93 − 425.17) / 469.93 × 100 = 9.52%`), §1.1.6.5 Fig 4-10 (`page_0023_fig_01.png`: `(30.27 − 26.64) / 30.27 × 100 = 11.99%`), and text lines 2017–2019 & 2191–2193.
- **Rule:** `variationPct = (Max - Min) / Max × 100.0`; returns `0.0` for uniform zero, negative max, `min > max`, or non-finite values.

---

## 4. Triage Decisions for the 44 `MISSING_IN_SPEC` Items (2026-12-19)

- **`DEC-19` (Modernized Field Limits — `REQ-DOM-011`):** Retain `Warehouse Code` ≤ 32 chars (vs legacy 12), uncapped `Label` (vs legacy 12), and `Symbol Size` `1–10` (vs legacy `1–9` typo in spec).
- **`DEC-20` (Legacy & Obsolete Formats — `REQ-EXCL-010`):** Exclude `.vcd`, `.gcd`, `~Convert-Model.vcd`, `.amp`, `.frc`, FastQuote `v7.x–v10.5x` `.des` downgrade export, and `Queries.irq` (obsolete Windows/DOS/Jet formats replaced by `.irrproj`, `.irrcat`, DXF/DWG/SHP/MIF/CSV/XYZ, PDF/image). Defer `.kml`/`.kmz` post-v1.
- **`DEC-21` (Legacy Text-Mode Report Tooling — `REQ-EXCL-011`):** Exclude `ReportEditor.exe`/`#Sort#`, v4 fixed-width page-length/border text reports, `Edit|Jump`, and separate `File|Reports Print Setup` (superseded by Qt `ReportViewerDialog` + 6 export formats + OS print dialog).
- **`DEC-22` (Legacy MDI & Win32 Chrome — `REQ-EXCL-012`):** Exclude MDI `Window` Cascade/Tile/Arrange, `Cool Look` toolbar customizer, `Show Scroll Bars`, `Info Delay Time`, Catalog `Tools|Options` Jet/codepage toggles & `View|Status Bar`, and legacy `Import Image` checkboxes (`Show Preview`, `Save Current Path`, `Lock Aspect Ratio`).
- **`DEC-23` (Deferred Pro/Specialty & Reference-Only Items — `REQ-EXCL-013`):** Defer `Zone|Cut Pipe` + cut-pipe/valve-connector tolerances, `Settings|Names` `~` template syntax, custom running-snap aperture/preview color dialog, `#SCOPE#` & 12 redundant legacy plot aliases, vector-font slant/mono/fill/aspect controls, and printed engineering handbook tables (galvanised rising columns, aquifer drawdown exponents).
