# Original Documentation Coverage Audit (`SPEC_COVERAGE.md`)

**Audit Role:** Audit Agent A (Original Documentation Coverage) — Independent READ-ONLY Release Audit  
**Audit Date:** 2026-12-19  
**Scope:**
- **Implementation docs:** `C:\IrrigationApp\docs\{SPEC,ROADMAP,ACCEPTANCE_TESTS,DECISIONS,OPEN_QUESTIONS,ARCHITECTURE,PROGRESS}.md` (`PROGRESS.md` used strictly as an index, NOT as proof of completion)
- **Original reference docs:**
  - `C:\IrriCad_RE\extracted\FQHelp\full_text.md` (30,298 lines — *IRRICAD FastQuote User Guide*, 2013)
  - `C:\IrriCad_RE\extracted\IRRICAD_Standalone_Tutorials\full_text.md` (6,114 lines — Basic Start: §1.1.4 *Very Basic Design*, §1.1.5 *Placement Aids*, §1.1.6 *A Simple Turf Design*, §1.1.7–1.1.8 layout/area basics referenced in Basic Start, and §1.1.9 import list)
- **Strict boundary:** No Link tutorials, ReleaseNotes, full IrricadHelp manual, or orchard tutorial features were added unless explicitly referenced in `SPEC.md`.

---

## 1. Executive Summary & Coverage Counts

Every inventoried command, workflow step, calculation, report, catalog behavior, label/plot rule, limit, validation rule, and file operation from the audited reference sections is mapped to **exactly one** disposition:
- **`REQ-*`**: Covered by a normative requirement in [`SPEC.md`](../SPEC.md) (with any minor under-specification/divergence noted in the Remarks column).
- **`DEC-*` / `REQ-EXCL-*`**: Explicitly excluded or deferred by [`DECISIONS.md`](../DECISIONS.md) and/or `SPEC.md` Section 8.
- **`MISSING_IN_SPEC`**: Present in `FQHelp/full_text.md` or the audited Basic / Simple-Turf sections of `IRRICAD_Standalone_Tutorials/full_text.md` and **absent or materially omitted** from `SPEC.md`.

### Summary Totals (Computed Directly from Tables in Section 3)

| Section | Domain | Mapped to `REQ-*` | Excluded / Deferred (`DEC-*` / `REQ-EXCL-*`) | `MISSING_IN_SPEC` | Total Items |
|---|---|---:|---:|---:|---:|
| 3.1 | File Menu, Persistence & I/O | 14 | 2 | 6 | 22 |
| 3.2 | Edit, View, Selection, Modify & Tools | 29 | 2 | 5 | 36 |
| 3.3 | Draw, Hydraulic, Elevation & Electrical | 26 | 1 | 3 | 30 |
| 3.4 | Settings, Workspace & Placement Aids | 13 | 3 | 7 | 23 |
| 3.5 | Design, Fitting Selection & Validation | 14 | 1 | 5 | 20 |
| 3.6 | Reports, Costing & Plotting | 14 | 2 | 6 | 22 |
| 3.7 | Component Catalog Editor (`Irribase`) & Schema | 18 | 2 | 5 | 25 |
| 3.8 | Calculations, Equations, Tables & Limits | 15 | 1 | 3 | 19 |
| 3.9 | Basic & Simple-Turf Tutorials | 12 | 3 | 1 | 16 |
| 3.10 | Label & Plot Template Keywords | 4 | 2 | 3 | 9 |
| **Total** | **All Audited Domains** | **159** | **19** | **44** | **222** |

> **Key Release-Audit Takeaway:**
> - **Core design workflow coverage is strong:** 159/222 (**71.6%**) mapped to `REQ-*`, 19/222 (**8.6%**) explicitly excluded/deferred via `DEC-*`/`REQ-EXCL-*`, and 44/222 (**19.8%**) flagged `MISSING_IN_SPEC` (mostly secondary UI/UX options, legacy CAD formats, catalog editor utilities, report-viewer/print-setup features, and 4 Standalone Pro hydraulic tabular reports).
> - **No silent scope drift on core exclusions:** All 18 baseline open questions are closed in `DECISIONS.md`, and all 6 provisional `UNVERIFIED_AGAINST_REFERENCE` items (`DEC-02`, `DEC-03`, `DEC-04`, `DEC-06`, `DEC-07` defaults, `DEC-09`) are confirmed genuinely unspecified or conflicting in `FQHelp`.
> - **Critical audit spotlight items** (Section 2) highlight: **Binary `.dwg`**, **label arithmetic `#KEYWORD+[number]#`**, **nozzle assemblies**, **integral-emitter driplines/tapes**, **smooth-pipe `C` table & hydraulic notes**, **OLE / WinTab / serial plotters**, **`BOM with Costs` multiplier contradiction**, and **numeric discrepancies** (`Warehouse Code`/`Label` lengths, `Symbol Size` `1–10` vs `1–9`, `AT-02` `11.4` vs `11.5 ft` & `12.8%` vs `11.99%`).

---

## 2. Special-Focus Audit Findings & Exact Reference Citations

### 2.1 Binary `.dwg` Support
- **Reference evidence:**
  - `FQHelp/full_text.md` §2.4.1.1 (line 2635–2638): *"Plans that have been created in other CAD packages can be exported as a file type that FastQuote can read (up to Autocad 2007/2009). FastQuote is able to import DXF, VCD, DWG, GCD, SHP, MIF or CSV files."*
  - `FQHelp/full_text.md` §5.3.5 (line 14046): `.dwg (AutoCAD)` import.
  - `FQHelp/full_text.md` §5.3.8 (line 14293): `.dwg (AutoCAD)` export.
  - `IRRICAD_Standalone_Tutorials/full_text.md` §1.1.9 (line 1632): `.dwg Autocad drawing files – Use File|Import`.
- **SPEC / DECISIONS status:** **`SPEC.md` `REQ-PERS-006` explicitly includes `DWG` for both import and export** (no exclusion in `DECISIONS.md`).
- **Notable index note (`PROGRESS.md` §14):** `PROGRESS.md` notes that native binary `.dwg` read/write returns `ErrorCode::NotImplemented` recommending DXF conversion. **Because `REQ-PERS-006` still promises `DWG` without a `DEC-*` exclusion, either `DECISIONS.md`/`SPEC.md` needs an explicit waiver/amendment OR a DWG converter must be integrated before claiming full `REQ-PERS-006` compliance.**

### 2.2 Arithmetic Label Expressions (`#KEYWORD+[number]#`)
- **Reference search result:** Full regex scan across both `FQHelp/full_text.md` (30,298 lines) and `IRRICAD_Standalone_Tutorials/full_text.md` (6,114 lines) for `#\w+[+-][\d\.]+#` / `#[A-Z_]+[-+\*/]` returned **0 matches**.
  - `FQHelp/full_text.md` §2.7.11.5 (lines 6170–6185) documents **only rounding** (`#KEYWORD;0.1#`, `#ROLLS#`, `#ROLLS3D#`).
  - `FQHelp/full_text.md` Appendix I §6.10.1 (lines 25614–25700) lists `#LENGTH;0.5#` and `#ROLLS;1#`, with **no arithmetic label expressions**.
- **SPEC / DECISIONS status:** Explicitly deferred in **`DEC-13`** and **`SPEC.md` `REQ-PERS-007`**. No omission relative to `FQHelp` or Basic/Simple-Turf tutorials.

### 2.3 Nozzle Assemblies
- **Reference evidence:**
  - `FQHelp/full_text.md` §3.7.3.1 (lines 8358–8360):
    > *"An assembly can be created in all component groups except the pipe, tape and wire groups. Components for the assembly can be selected from any component group."*
  - **Therefore, `FQHelp` DOES permit Nozzle assemblies** (unlike `Pipes`, `Tapes`, and `Wires`).
  - Note also outlet assembly invariants in `FQHelp`: line 12059 (*"Outlet assemblies must contain an outlet"*), line 26560 (*"An outlet assembly can only contain one outlet."*), line 27766–27767 (*"An outlet assembly cannot be used in an outlet assembly"*), line 28491 (*"Two or more different outlets have been selected in an outlet assembly"*).
- **SPEC / DECISIONS status:** Explicitly disallowed for MVP by **`DEC-13`** and **`SPEC.md` `REQ-DOM-013`** (*"except `Pipes`, `Wires`, and `Nozzles`"*). Properly governed as a deliberate product decision.

### 2.4 Integral-Emitter Landscape Driplines / Tapes
- **Reference evidence:**
  - `FQHelp/full_text.md` §2.4.11 (lines 4161–4260): Tapes/driplines with embedded wall emitters, `Zone Pressure Tolerance`, `Regulated` / `Submain Min Pressure`, `Iteration` vs `Tape Factor`, no computer sizing, no telescoping/junctions, `Polyline` mode.
  - `FQHelp/full_text.md` §3.8.2 (lines 8579–8690): `Tapes` catalog group (`Usage = L`, `COV`, `Nominal/Actual Diameter`, `Tape Roughness`, `Allowable/Default Inlet/Min/Max Pressure`, `Tolerance %`, `Nominal SDR`, `Emitter Barb Factor (Kd)`, `Emitter Constant/Index/Spacing`).
  - `FQHelp/full_text.md` §6.12.3 `DES 499` (line 27403: *"Tapes must not be connected directly to control valves"*), `DES 557` (line 27471: *"Iterations exceeded - tape probably too long"*).
- **SPEC / DECISIONS status:** Explicitly excluded from MVP by **`DEC-01`** and **`SPEC.md` `REQ-EXCL-001`**.

### 2.5 Smooth-Pipe Roughness Table Values & Hazen-Williams / PRV / Intensity / Least-Squares Notes

#### (a) Exact Smooth-Pipe Hazen-Williams `C` Table (`FQHelp/full_text.md` Appendix C §6.4, lines 24742–24798)
> *"The Hazen-Williams C values listed below apply to hydraulically smooth pipes with flow velocities of 3.3ft/s (1m/s). Do not use these values for tapes or driplines with built-in emitters."*

| Pipe Diameter (in) | Pipe Diameter (mm) | `C` Value |
|---|---|---:|
| `½` | `13` | `137.2` |
| `-` | `16` | `137.8` |
| `¾` | `19` | `138.8` |
| `1` | `25` | `140.0` |
| `1¼` | `32` | `141.2` |
| `1½` | `40` | `143.0` |
| `2` | `50` | `144.4` |
| `2½` | `65` | `146.0` |
| `3` | `80` | `147.2` |
| `4` | `100` | `148.0` |
| `5` | `125` | `148.6` |
| `6` | `155` | `149.0` |
| `8` | `190` | `149.3` |
| `9` | `225` | `149.5` |
| `12` | `300` | `150.0` |

- **Gap flagged in `SPEC.md`:** `SPEC.md` `REQ-CALC-002` item 8 and `DEC-06` cite only the two endpoints (`13 mm -> 137.2` to `300 mm -> 150.0`) without reproducing the 13 intermediate table rows above (`MISSING_IN_SPEC` for the full reference table; tracked under `REF-VER-04`).

#### (b) Hazen-Williams Formula & Rising-Column / Hydrostatic Constants
- **Exact prefactor `10.674`:** **NOT present** in `FQHelp/full_text.md` or `IRRICAD_Standalone_Tutorials/full_text.md`. `DEC-02` (`UNVERIFIED_AGAINST_REFERENCE` / `REF-VER-01`) is confirmed justified.
- **Hydrostatic head-to-pressure conversion:** `FQHelp/full_text.md` §2.4.6.2 (lines 3957, 3960): *"0.434 psi (1m)"* — matches `SPEC.md` `REQ-CALC-002` item 7.
- **Galvanised rising column table (100 m / 328 ft)** (`FQHelp/full_text.md` §2.9.1.3, lines 6902–6915):
  - `8"`: `K = 0.0001479`, `n = 1.834`
  - `6"`: `K = 0.00049076`, `n = 1.84`
  - `5"`: `K = 0.001254`, `n = 1.810`
  - `4"`: `K = 0.003307`, `n = 1.852`
  - `3"`: `K = 0.01174`, `n = 1.855`
  - `2½"`: `K = 0.02448`, `n = 1.874`
- **Core component equations** (`FQHelp/full_text.md` Appendix H §6.9, lines 25572–25610):
  - Pumps: `H = AQ² + BQ + C` (`H` in m, `Q` in L/s)
  - Outlet Flow: `Q = K Hⁿ` (`Q` in L/h, `H` in m)
  - Outlet Radius: `R = K Hⁿ` (`R` in m, `H` in m)
  - Valves: `H = K Qⁿ + C` (`H` in m, `Q` in m³/h)
  - **Exact match** with `SPEC.md` `REQ-CALC-002`.

#### (c) PRV Behavior Notes
- `FQHelp/full_text.md` §2.4.9 (lines 4088–4105): threshold pressure required to regulate; must be placed in branched sections, never loops or 3-pipe junctions.
- `FQHelp/full_text.md` §6.12.3 `DES 495` (line 27379): *"Available heads across PRV not enough for proper regulation"*.
- `FQHelp/full_text.md` §6.12.3 `DES 496` (line 27386): *"DO NOT use PRVs in loops or with multiple water supplies"*.
- `FQHelp/full_text.md` §6.12.3 `DES 558` (line 27479) & `DES 559` (line 27494): PRV headloss too high / too low.
- **`FQHelp/full_text.md` §6.12.3 `DES 602` (lines 27595–27600):**
  > *"Pressure too low to operate PRV. No adjustments made. The water supply pressure is not high enough to maintain at least one PRV in the zone at a pressure sufficient to operate correctly. ... When this problem occurs, the pressures throughout the zone are not adjusted."*
- **Notable divergence:** `DEC-09` models an under-pressurized PRV passively/fully open (subtracting losses, clamped `≤ P_set`, with warning), whereas `DES 602` states FastQuote leaves zone pressures unadjusted. Because `DEC-09` is properly tagged `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-06`), this confirms the tag is necessary and accurate.

#### (d) Single-Outlet `Intensity` Notes
- `FQHelp/full_text.md` §5.7.10.1 (lines 19506–19508): *"Flow rate divided by area of application for a single sprinkler; used as a simple measure of precipitation rate."* Exact denominator (sector area vs full circle vs head-to-head square) is NOT specified. `DEC-03` (`UNVERIFIED_AGAINST_REFERENCE` / `REF-VER-02`) is confirmed justified.
- `FQHelp/full_text.md` §6.12.3 `INPT 7` (lines 27874–27876): warning when editing a variable nozzle's arc changes angle by **`> 150°`** (`MISSING_IN_SPEC`).

#### (e) Least-Squares Required Downstream Control Valve Pressure Notes
- `FQHelp/full_text.md` Appendix F §6.7.5 (lines 25200–25203):
  > *"The required pressures at the downstream side of the control valve is determined using least squares, i.e. the pressure is set so the sum of the squares of the pressure difference between average and the allowable pressure at each outlet is minimized."*
- Exact mathematical formulation for mixed nominal pressures and PRV-regulated branches is not given in `FQHelp`; `DEC-04` (`UNVERIFIED_AGAINST_REFERENCE` / `REF-VER-03`) is confirmed justified.

#### (f) Deliberate Divergence & Internal Contradiction Checks
- **Out-of-bounds elevation interpolation (`DEC-08`):** `FQHelp` Appendix F §6.7.1 (lines 25140–25148) clamps outside nodes to the closest contour/spot height (with warning if far). `DEC-08` **deliberately** overrides this to return unknown elevation (`std::nullopt`) with warning and NO silent clamping.
- **`BOM with Costs` vs `Supplier Code Multipliers` (`DEC-11`):** `FQHelp` §5.13.5 (lines 23678–23683) contradicts itself:
  > *"If Multiplier is used ... the multiplier used is reported at the start of each Costing report. **Multipliers do not affect the BOM with Costs report.**"*
  whereas §5.13.5.9 (lines 23998–24002) says `Default Pricing Type` adjusts `BOM with Costs`. `DEC-11` cleanly resolves this in favor of supporting all 3 pricing modes consistently and printing the active pricing basis in the header.
- **Velocity defaults (`DEC-07`):** `1.5 m/s` and `20` iterations are NOT stated in `FQHelp` or Basic/Simple-Turf tutorials; `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-05`) is confirmed justified.
- **Field-length / range discrepancies between `FQHelp` and `SPEC.md`:**
  - `Warehouse Code`: `FQHelp` §3.6.1 (line 7871) says **max 12 characters**; `SPEC.md` `REQ-DOM-011` allows **max 32 characters**.
  - `Label` (catalog field): `FQHelp` §2.7.11.2 (line 6141) says **max 12 characters**; `SPEC.md` `REQ-DOM-011` specifies no length cap.
  - `Symbol Size`: `FQHelp` §2.7.6 (line 5280) says **`1–10`** (`5` = base); `SPEC.md` `REQ-DOM-011` says **`1–9`** (`0–9` on Water Supply `REQ-DOM-030`).
- **Two-source Basic/Simple-Turf tutorial numerical variations** (reconciled in `ACCEPTANCE_TESTS.md`):
  - `FQHelp` §4.2.1.2 (lines 10469–10506): `Lawn Pop-Up Sprinkler`, `16/9` nozzle, `42 psi (30 m)`, `10 gpm (40 lpm)`, allowable pressure variation **`15.2%`**, actual **`0%`**.
  - `Standalone Tutorials` §1.1.4.2 (line 848): `Big Impact Drive Sprinkler`, `4.9mm` nozzle.
  - `FQHelp` §4.2.2.1–4.2.2.3 (lines 10590–10675): `11.4 ft (3.5 m)` square, `Pipe width = 2`, `Base Database Symbol Size = 1.5 ft (0.5 m)`, allowable **`12.8%`**, actual **`0.1%`**.
  - `Standalone Tutorials` §1.1.6.1–1.1.6.5 (lines 1165–1250): `11.5 ft (3.5 m)` square, `Zone Pipes Line Width = 2` / `Mainline Pipe Line Width = 3`, `Base Database Symbol Size = 1.6 ft (0.5 m)`, allowable **`11.99%`**.

### 2.6 OLE Embedding, WinTab Digitizers & Serial Pen Plotters
- **OLE embedding:** `FQHelp` §2.7.10 (lines 6014–6080), §5.4.2 `Edit|Paste`, §5.4.3 `Edit|Open OLE Item`, §5.11.6 `Tools|Insert OLE`, §5.3.9.1 `OLE Resolution`. **Explicitly deferred** in **`DEC-14`** and **`REQ-EXCL-009`**.
- **WinTab digitizers:** `FQHelp` §1.3.1 (line 1850), §1.3.2.1 (line 1900), §2.4.1.4, §5.9.18 `Settings|Digitizer` (`Tablet Mode`, `Scale`, `Reference`, `DIG 1–3`, 5% scale-check warning). **Explicitly deferred** in **`DEC-14`** and **`REQ-EXCL-009`**.
- **Serial pen plotters (`File|Direct Plot`):** `FQHelp` §5.3.15 (lines 15144–15426: `Plotter Settings`, `Pen Map`, `HP-GL/2` language, `Plot to File *.prn`, hardware flow control, vector font substitution). **Explicitly deferred** in **`DEC-14`** and **`REQ-EXCL-009`**.

---

## 3. Complete Mapped Inventory

### 3.1 File Menu, Persistence & I/O (`22` items)

| # | Source Reference | Feature / Command / Operation | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.3.1 (p. 330) | `File\|New` | `REQ-WF-001` | Clean workspace + catalog/unit/size setup |
| 2 | `FQHelp` §5.3.2 (p. 330) | `File\|Open...` + read-only guard | `REQ-PERS-001`, `REQ-PERS-003` | Versioned JSON `.irrproj` |
| 3 | `FQHelp` §5.3.3–5.3.4 (p. 331–332) | `File\|Save`, `File\|Save As...` | `REQ-PERS-001` | Deterministic sorted-key JSON + embedded snapshot |
| 4 | `FQHelp` §2.2.3, §2.10.1 (p. 19, 136) | Automatic backup & crash recovery | `REQ-PERS-004` | Periodic interval, 1–365 day purge, backup-session guard |
| 5 | `FQHelp` §5.3.5 (line 14040) | `File\|Import...` (`DXF`, `DWG`, `SHP`, `MIF`, `CSV/TXT/XYZ`) | `REQ-PERS-006` | Note: `.dwg` impl gap in `PROGRESS.md` §14 |
| 6 | `FQHelp` §2.4.1.1 (lines 2638–2652), §5.3.5 (lines 14048–14050) | Import/Export `.vcd`, `.gcd`, & `~Convert-Model.vcd` viewport handling | `MISSING_IN_SPEC` | Legacy Visual CADD / Generic CADD formats absent from `REQ-PERS-006` |
| 7 | `Standalone Tut.` §1.1.9 (lines 1635, 1690) | Import `.kml`/`.kmz` (incl. contours) and `.amp` metafile | `MISSING_IN_SPEC` | Listed in Standalone Tutorials §1.1.9; omitted from `REQ-PERS-006` |
| 8 | `FQHelp` §5.3.6 (line 14070) | `File\|Import Contours` (`DXF`, `CSV`, `SHP`, Z-vertex check, `-10,000`/`0` warning) | `REQ-PERS-006` | Multi-layer contour selection |
| 9 | `FQHelp` §5.3.7 (lines 14115–14285) | `File\|Import Image` (`BMP`, `JPG`, `TIF`, `WMF`, `PCX`, `PNG`, relative path, flip, rotate, border/display) | `REQ-PERS-006` | External referenced files per `DEC-13` (no embedding) |
| 10 | `FQHelp` §5.3.7.1–5.3.7.3 (lines 14155–14240) | `Import Image` options: `Show Preview`, `Save Current Path`, `Lock Aspect Ratio`, placement corner flip rule | `MISSING_IN_SPEC` | Dialog UX/placement details omitted from `REQ-PERS-006` |
| 11 | `FQHelp` §5.3.8 (line 14287) | `File\|Export...` (`DXF`, `DWG`, `SHP`, `WMF`) | `REQ-PERS-006` | Note: `.dwg` impl gap in `PROGRESS.md` §14 |
| 12 | `FQHelp` §5.3.8 (lines 14298–14306) | Export to older FastQuote versions (`v7.x`, `v9.x`, `v9.5x`, `v10.x`, `v10.5x`) | `MISSING_IN_SPEC` | Legacy `.des` version downgrade export not in `REQ-PERS-006` |
| 13 | `FQHelp` §5.3.9 (lines 14330–14530) | `File\|Export PDF File` (compression, font embedding, metadata, watermark, open/permissions passwords) | `REQ-CMD-022`, `REQ-PERS-006` | Note: `Layer Export` excluded (`REQ-EXCL-009`); `OLE Resolution` deferred (`DEC-14`); max 63-char watermark & `Open PDF on Save` under-specified |
| 14 | `FQHelp` §5.3.10 (lines 14531–14780) | `File\|Export Image File` (`BMP`, `JPG`, `TIFF`, `PNG`, `EMF`, `WMF`, scale/fit/view) | `REQ-CMD-022`, `REQ-PERS-006` | Format bit-depths, CMYK JPEG, CCITT/PackBits TIFF, DPI, presets under-specified |
| 15 | `FQHelp` §5.3.11 (lines 14782–14812) | `File\|Repair` (broken links, orphan junctions, duplicate/zero-length pipes, coord drift, `View Errors`) | `REQ-PERS-005` | Open or unopened project |
| 16 | `FQHelp` §5.3.12 (lines 14813–14827) | `File\|Compress` (entity UID compaction) | `REQ-PERS-005` | Removes ID table gaps |
| 17 | `FQHelp` §5.3.13 (lines 14828–15030) | `File\|Convert` (v2 `.dbs`, `.dgt`, `.blk`, `.lay`) | `REQ-EXCL-009` | Legacy DOS binary file converters excluded |
| 18 | `FQHelp` §5.3.14 (lines 15031–15143) | `File\|Print...` (presets, scale modes, `Selection Only`, `All Colors to Black`, `File Stamp`, `Watermark`) | `REQ-CMD-022` | `Print to File (*.prn)`, `LW 0 Has Width`, `Base Line Width`, `Rotation Angle` under-specified |
| 19 | `FQHelp` §5.3.15 (lines 15144–15426) | `File\|Direct Plot` (serial pen plotters, HP-GL/2, pen map) | `DEC-14` | Deferred legacy hardware integration (`REQ-EXCL-009`) |
| 20 | `FQHelp` §5.3.16 (lines 15427–15455) | `File\|Reports Print Setup` (dedicated report printer, paper size, tray, orientation) | `MISSING_IN_SPEC` | Absent from `REQ-CMD-021` / `REQ-CMD-022` |
| 21 | `FQHelp` §5.3.17 (line 15456) | `File\|Recent File List` (MRU) | `MISSING_IN_SPEC` | Absent from `SPEC.md` |
| 22 | `FQHelp` §5.3.18 (line 15463) | `File\|Exit` + unsaved changes prompt | `REQ-WF-001` | Standard exit command (with `DEC-14` note for OLE/dongle absent) |

### 3.2 Edit, View, Selection, Modify & Tools (`36` items)

| # | Source Reference | Feature / Command / Operation | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.4.1 (p. 366) | `Edit\|Undelete` | `REQ-CMD-011` | Subsumed by multi-step `Undo`/`Redo` (`DEC-15`) |
| 2 | `FQHelp` §5.4.2–5.4.3, §5.11.6 (lines 6014, 15565, 23008) | `Edit\|Paste` (OLE), `Edit\|Open OLE Item`, `Tools\|Insert OLE` | `DEC-14` | OLE embedding explicitly deferred (`REQ-EXCL-009`) |
| 3 | `FQHelp` §5.5.1–5.5.11 (p. 369–375) | `View\|Redraw`, `Zoom All/In/Out/Previous/Window/Selected`, `Pan`, `Dynamic Pan`, `Goto Coords`, `Bird's Eye View` | `REQ-CMD-001` | `<Esc>` cancels redraw; `<Ctrl>+G` paste |
| 4 | `FQHelp` §5.5.12 (p. 376) | `View\|Toolbars` (toggle & customize toolbars, `New`/`Reset`/`Delete` toolbar, `Cool Look`) | `MISSING_IN_SPEC` | Toolbar customization absent from `REQ-CMD-001` |
| 5 | `FQHelp` §5.5.13 (p. 377–379) | `View\|Status Bar` (`Info Panel`, `Snap Panel`, `Selection Filter Panel`, live flow check) | `REQ-CMD-005` | `<Ctrl>+<Shift>+I/C/S/F` |
| 6 | `FQHelp` §5.5.14 (p. 379–383) | `View\|Layer Bar` (`Layers`, `Groups`, `Views` tabs) | `REQ-DOM-004` | Synced named Layer Groups & Views |
| 7 | `FQHelp` §5.5.15 (p. 384) | `View\|Wetted Radii` toggle | `REQ-DOM-033` | Visibility toggle for `OUTLET_WETTED_RADII` |
| 8 | `FQHelp` §5.1.1–5.1.10 (p. 313–325) | Right-click context menus (`Done`, `Restart`, `Snaps`, `Zooms`, `Default Name`, `Object Info`, `Undo Vertex`, `Modify`, `Close`, `Layers`) | `REQ-CMD-001` | `Default Name` tilde syntax flagged in §3.4 |
| 9 | `FQHelp` §5.1.3.1–5.1.3.12 (p. 316–322) | One-shot `Place` + 11 geometric snaps (`Midpoint`, `Endpoint`, `Perpendicular`, `Percent`, `Object`, `Intersection`, `Tangent`, `Closest`, `Center`, `Quadrant`, `Parallel`) | `REQ-CMD-004` | `Percent` supports `<0` and `>100` |
| 10 | `FQHelp` §5.2 (p. 326–328) | Keyboard shortcuts (`<F9>`, `<Ctrl>`, `<Alt>`, `<Shift>`, double-`<Esc>`) | `REQ-CMD-001`, `REQ-CMD-002`, `REQ-CMD-003`, `REQ-CMD-004`, `REQ-CMD-010` | Relative origin, ortho invert, running snap bypass |
| 11 | `FQHelp` §5.10.1–5.10.3 (p. 519–520) | `Modify\|Select Object`, `Clear Selection`, `Invert Selection` | `REQ-CMD-010` | Single/Multi select + `<Ctrl>` disambiguation |
| 12 | `FQHelp` §5.10.4 (p. 520–521) | `Modify\|Selection Filter` | `REQ-CMD-010` | Layer/Color/LineType/LineWidth/EntityType/Group |
| 13 | `FQHelp` §5.10.5.1–5.10.5.8 (p. 522–525) | `Select Window`, `Crossing`, `Lasso`, `Last Object`, `Adjoining`, `Connected`, `Screen`, `All` | `REQ-CMD-010` | All 8 selection modes mapped |
| 14 | `FQHelp` §5.10.6 (p. 526) | `Modify\|Delete` | `REQ-CMD-011` | Plus valve deletion guard (`REQ-VAL-001`) |
| 15 | `FQHelp` §5.10.7 (p. 526–527) | `Modify\|Delete Type` | `REQ-CMD-011` | Match/Change property predicate dialog |
| 16 | `FQHelp` §5.10.8 (p. 527) | `Modify\|Change` (incl. double-click) | `REQ-CMD-011` | Multi-select hides catalog component/size selectors |
| 17 | `FQHelp` §5.10.8.1 (lines 22180–22220) | `[Show Fittings]` manual override (`Add`, `Replace`, `Delete`, `Quantity`) | `REQ-CMD-011`, `REQ-WF-001` | Re-running automatic selection overwrites manual edits |
| 18 | `FQHelp` §5.10.9 (lines 22221–22265) | `Modify\|Change Type` (incl. `All Fittings`, `Exact Errors`, `Bend Angle Range`) | `REQ-CMD-011` | Batch fitting override predicates |
| 19 | `FQHelp` §5.10.10 (lines 22266–22300) | `Modify\|Move` (topology-preserving rubberband move) | `REQ-CMD-011` | Single hydraulic node stretches attached pipes |
| 20 | `FQHelp` §5.10.11 (lines 22301–22335) | `Modify\|Move Point` (geometric only) | `REQ-CMD-011` | Disallowed on hydraulic pipe endpoints |
| 21 | `FQHelp` §5.10.12.1–5.10.12.6 (lines 22336–22560) | `Modify\|Copy` (`Linear`, `Radial` 360° rule, `Array`, `Multiple`, `Mirror`, `Offset`, `<Shift>` repeat) | `REQ-CMD-011` | `INPT 9`: only `Multiple` allows connected hydraulics |
| 22 | `FQHelp` §5.10.13 (p. 539) | `Modify\|Rotate` | `REQ-CMD-011` | Pivots point hydraulic symbols / wetted radius |
| 23 | `FQHelp` §5.10.14–5.10.16, §5.10.19–5.10.20 (p. 540–544) | `Explode`, `Resize`, `Break`, `Trim`, `Extend` (geometric only) | `REQ-CMD-011` | Explicitly disallowed on hydraulic entities |
| 24 | `FQHelp` §5.10.17 (p. 542) | `Modify\|Scale Image` (2-point calibration) | `REQ-CMD-011` | Known-distance image calibration |
| 25 | `FQHelp` §5.10.18 (p. 543) | `Modify\|Z-Order` (`Move to Front`/`Back`) | `REQ-CMD-011` | Drawing stacking order |
| 26 | `FQHelp` §5.11.1 (lines 22848–22870) | `Tools\|Create Wetted Radii` | `REQ-CMD-012` | Generates missing wetted-radius arcs |
| 27 | `FQHelp` §5.11.2 (lines 22871–22905) | `Tools\|Create Symbol` (`Drawing` vs `Database` 100×100 in frame, max 32-char name, `Replace Original`) | `REQ-CMD-012` | Note: `Replace Original` loses hydraulic meaning (warned) |
| 28 | `FQHelp` §5.11.3 (lines 22906–22940) | `Tools\|Convert to Elevations` (chains segments to Contours, points/symbols to Spot Heights) | `REQ-CMD-012` | Preserves height input |
| 29 | `FQHelp` §5.11.4–5.11.5 (lines 22941–22995) | `Tools\|Create Labels`, `Tools\|Update Labels` | `REQ-CMD-012` | Linked dynamic `#KEYWORD#` labels |
| 30 | `FQHelp` §2.7.11.1 (lines 6115–6120) | Parent-item move deletes label on connected line item | `MISSING_IN_SPEC` | Label lifecycle edge rule absent from `REQ-CMD-012` |
| 31 | `FQHelp` §5.11.7 (lines 23039–23080) | `Tools\|Connect Outlets` (`Match nearest pipe`, max length) | `REQ-CMD-012` | Direct snap if within tolerance |
| 32 | `FQHelp` §2.4.3.1 (p. 46) | General geometric-to-hydraulic conversion (lines→pipes, symbols→outlets, closed→area) | `REQ-CMD-012` | Deferred until core creation works per `DEC-18`; singleton WS conversion permitted only when no WS exists |
| 33 | `FQHelp` §5.15 (lines 24328–24360) | `User Tools\|Customize` external program launcher | `MISSING_IN_SPEC` | Mentioned in `ROADMAP.md` M10, absent from `SPEC.md` |
| 34 | `FQHelp` §5.16.1–5.16.5 (lines 24361–24420) | `Help\|Release Notes`, `Help Topics`, `Web`, `Support Forum`, `About` | `MISSING_IN_SPEC` | Standard application Help menu not enumerated in `SPEC.md` |
| 35 | `FQHelp` §5.7.10.1 (line 19530) & §5.7.11.1 (line 19628) | `Change` dialog catalog link status colors (bold black = enabled, bold green = disabled, bold red = missing) | `MISSING_IN_SPEC` | Useful diagnostics UX absent from `REQ-CMD-011` |
| 36 | `FQHelp` §5.9.5.4–5.9.5.5 (p. 476–477) | `FastQuote` legacy Help/WinHelp/HTML Help viewer switching | `REQ-EXCL-009` | Legacy WinHelp format out of scope (mapped as deferred legacy) |

### 3.3 Draw, Hydraulic, Elevation & Electrical (`30` items)

| # | Source Reference | Feature / Entity / Command | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.6.1 (p. 385) | `Draw\|Point` | `REQ-DOM-041` | Primitive |
| 2 | `FQHelp` §5.6.2.1–5.6.2.3 (p. 386–388) | `Draw\|Line` (`Single`, `Double` w/ offsets & fill, `Continuous`) | `REQ-DOM-041` | Primitive |
| 3 | `FQHelp` §5.6.3 (p. 389) | `Draw\|Polyline` | `REQ-DOM-041` | Primitive |
| 4 | `FQHelp` §5.6.4.1–5.6.4.2 (p. 389–391) | `Draw\|Rectangle` (`2 Point`, `3 Point`) | `REQ-DOM-041` | Primitive |
| 5 | `FQHelp` §5.6.5.1–5.6.5.4 (p. 392–394) | `Draw\|Polygon` (`Center`, `Side`, `Irregular`) | `REQ-DOM-041` | Primitive |
| 6 | `FQHelp` §5.6.6.1–5.6.6.4 (p. 394–397) | `Draw\|Circle` (`3 Point`, `Diameter`, `Center Radius`, `Ellipse`) | `REQ-DOM-041` | Primitive |
| 7 | `FQHelp` §5.6.7.1–5.6.7.3 (p. 398–400) | `Draw\|Curve` (`Single Bezier`, `Continuous Bezier`, `Spline`) | `REQ-DOM-041` | Primitive |
| 8 | `FQHelp` §5.6.8.1–5.6.8.3 (p. 400–402) | `Draw\|Arc` (`Start Mid End`, `Center Start End`, `Elliptical`) | `REQ-DOM-041` | Primitive |
| 9 | `FQHelp` §5.6.9–5.6.10 (p. 403–408) | `Draw\|Hatch`, `Draw\|Fill` (`Selection`, `Boundary`, `Seed` <100 objects) | `REQ-DOM-041`, `REQ-LIM-001` | Seed fails at ≥100 screen objects |
| 10 | `FQHelp` §5.6.11 (p. 408–424) | `Draw\|Dimension` (`Linear`, `Angular`, `Radial`, `Diameter`, `Ordinate`, `Leader`, `Datum`) | `REQ-DOM-041` | Full `Dimension`/`Text`/`Leader`/`Datum` tab options (Single/Partitioned/Aligned/Angle) under-specified |
| 11 | `FQHelp` §5.6.12 (p. 424–427) | `Draw\|Symbol` (`Maintain Shape`, `Dynamically Size`, `Use Placement Color`, `Load`/`Unload`) | `REQ-DOM-041` | `Load`/`Unload` symbol library command omitted in `REQ-DOM-041` |
| 12 | `FQHelp` §5.6.13 (p. 427–429) | `Draw\|Text` (`[Load ASCII]`, `[Paste]`, font/height/orientation/justify/spacing) | `REQ-DOM-041` | TrueType vs vector font flags under-specified (see §3.4) |
| 13 | `FQHelp` §5.6.14 (p. 430–431) | `Draw\|Plot Layout` | `REQ-CMD-022`, `REQ-DOM-041` | Places template at paper size/orientation/scale |
| 14 | `FQHelp` §5.6.15 (p. 432–433) | `Draw\|Pipe Reductions` | `REQ-DOM-041` | Reduction markers on `ANNOTATIONS` |
| 15 | `FQHelp` §5.6.16–5.6.17 (p. 434–436) | `Draw\|Contour`, `Draw\|Spot Height` | `REQ-DOM-039` | Default `ELEVATIONS` layer |
| 16 | `FQHelp` §5.7.1 (p. 437–438) | `Hydraulic\|Water Supply` | `REQ-DOM-030` | Singleton; `Head`, `Static Head`, `Flow`; `0.1` gravity note |
| 17 | `FQHelp` §5.7.2 (p. 439–440) | `Hydraulic\|Pump` | `REQ-DOM-034` | Inline 2-port; branched only (`REQ-VAL-004`/`005`) |
| 18 | `FQHelp` §5.7.3 (p. 441–442) | `Hydraulic\|Control Valve` | `REQ-DOM-032` | Partitions Mainline/Zone; `Pipe Type` `L`/`Z`; `<Shift>` skip dialog |
| 19 | `FQHelp` §5.7.4 (p. 443–444) | `Hydraulic\|Pipe` | `REQ-DOM-031` | `Computer Sized` / `Permanent Junctions` |
| 20 | `Standalone Tut.` §1.1.7.3–1.1.7.4 (lines 1383, 1465) | `Zone\|Cut Pipe` (auto-connects to crossed pipes/outlets) | `MISSING_IN_SPEC` | Absent from `REQ-DOM-031` & `REQ-CMD-004` (`Cut Pipe Tolerance` too) |
| 21 | `FQHelp` §5.7.5 (p. 445–447) | `Hydraulic\|Sprayline` (transient macro) | `REQ-DOM-038` | Persistent "connected sprayline" excluded (`REQ-EXCL-002`) |
| 22 | `FQHelp` §5.7.6 (p. 448–449) | `Hydraulic\|Tape` (integral-emitter dripline) | `DEC-01` | Explicitly excluded (`REQ-EXCL-001`) |
| 23 | `FQHelp` §5.7.7 (p. 450–451) | `Hydraulic\|Area` (`Irrigation Area`, 3–91 vertices) | `REQ-DOM-037` | Dual purpose: arc alignment & water requirements |
| 24 | `FQHelp` §5.7.8 (p. 452) | `Hydraulic\|Autohead` (macro) | `REQ-DOM-038` | `40%–60%` default overlap limits |
| 25 | `FQHelp` §5.7.9 (p. 453) | `Hydraulic\|Junction` (`Permanent` flag) | `REQ-DOM-036` | Hidden when connected to point hydraulic item |
| 26 | `FQHelp` §5.7.10 (p. 454–457) | `Hydraulic\|Outlet` (`Fixed`/`Variable`/`Matched`/`Demand Point`, `Riser`, `Wetted Radius`) | `REQ-DOM-033` | Single-char `Demand Point Symbol` |
| 27 | `FQHelp` §5.7.11 (lines 19540–19630) | `Hydraulic\|Misc. Hydraulic` (incl. `PRV` pressure field) | `REQ-DOM-035` | `PRV` field editable only when `Fitting Type = PRV` |
| 28 | `FQHelp` §5.8.1–5.8.5 (p. 460–467) | `Electrical\|Light`, `Wire`, `Controller`, `Misc. Electrical`, `Junction` | `REQ-DOM-040` | BOM/costing takeoff only; zero electrical analysis (`REQ-EXCL-009`) |
| 29 | `FQHelp` §5.9.5.4 (p. 476) & §2.7.11.2 | `Plot Template\|Scope` attribute (`Design+BOM`, `Design Only`, `BOM Only`) | `MISSING_IN_SPEC` | Implied by `#SCOPE#` keyword (Appendix I line 25692) but absent from entity schemas |
| 30 | `FQHelp` §2.5.1 (line 4496) | `Autohead` warnings (`Cannot correctly space selected sprinkler along area edge`, `Required nozzle arc not found for selected sprinkler`) | `MISSING_IN_SPEC` | Warning conditions not stated in `REQ-DOM-038` / `REQ-VAL-009` |

### 3.4 Settings, Workspace & Placement Aids (`23` items)

| # | Source Reference | Setting / Aid | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.9.1 (p. 469–470) | `Settings\|Client` (name, short name, address, home/work phone, fax, 3-char code) | `REQ-PERS-001`, `REQ-PERS-007` | Mapped to `#CLNT#`..`#CLCO#` |
| 2 | `FQHelp` §5.9.2 (p. 470–471) | `Settings\|Company` & Branch details | `REQ-PERS-001`, `REQ-PERS-007` | Mapped to `#CONA#`..`#BRCT#` |
| 3 | `FQHelp` §5.9.3 (p. 471–472) | `Settings\|Cursor` (`Circular Cursor`) | `REQ-CMD-003` | Auto-disabled when `Snap to Grid` active |
| 4 | `FQHelp` §5.9.4 (p. 472–474) | `Settings\|Design Details` (`Headings` + `Miscellaneous`: dates, rep, labor, mileage, tax, signatory) | `MISSING_IN_SPEC` | Keywords `#EDATE#`..`#SIGTL#` exist in `REQ-PERS-007`, but dialog fields themselves are omitted in `REQ-DOM`/`REQ-CMD` |
| 5 | `FQHelp` §5.9.5 (p. 474–478) | `Settings\|Drawing Items` (`Ortho Mode`/`Angle`, `Geometric Properties`, `Colors`, `Display`, paths) | `REQ-CMD-003` | `Drawing Symbols Path` & `Plot Layout Path` not explicitly in `SPEC.md` |
| 6 | `FQHelp` §5.9.6 (p. 478–479) | `Settings\|Grid / Origin` (`X/Y Spacing`, `Origin`, `Display Grid Points`, `User Origin`) | `REQ-DOM-001`, `REQ-CMD-003` | `Enable User Origin` keeps world coords for round-trip |
| 7 | `FQHelp` §5.9.7 (lines 20400–20630) | `Settings\|Import/Export Settings` (`DWG Settings`, `Font Import/Export`, `Color Mapping`, line-width mapping) | `REQ-PERS-006` | `All Colors to:` and pre-AutoCAD 2000 color-to-width details under-specified |
| 8 | `FQHelp` §5.9.8 (p. 487–488) | `Settings\|Irrigation – Design Specific` (working catalog, pipe line widths, `Create Wetted Radii`) | `REQ-WF-001`, `REQ-DOM-033` | Working catalog sync (`REQ-PERS-002`) |
| 9 | `FQHelp` §5.9.9 (p. 488–491) | `Settings\|Irrigation Items` (`Autohead Spacing Limits %`, `Simplify Contours`, `Contour Simplification Tolerance`, `Database Symbols Path`, `Update Entities from Database`) | `REQ-DOM-038`, `REQ-CALC-003`, `REQ-PERS-002` | `0.5 m` DP tolerance, `40%–60%` overlap |
| 10 | `FQHelp` §5.9.10.1 (lines 20850–20905) | `Settings\|Labels` (`Check Label Length`, `Length Allowance` 90%, `Move Tolerance`, `Combine Pipe Labels` `****` hydraulic note) | `MISSING_IN_SPEC` | Only briefly referenced in `ROADMAP.md` M9; missing from `SPEC.md` |
| 11 | `FQHelp` §5.9.10.1 (lines 20885–20892) | `Settings\|Labels`: `Use Crop Width` / `Crop Width` (irrigation block entities) | `REQ-EXCL-003` | Block-entity feature excluded |
| 12 | `FQHelp` §5.9.10.3 (lines 20975–21020) | `Settings\|Labels -> Text Dialog` (`Slant Angle` ±45°, `Mono Space`, `Fill Text`, `Aspect Ratio`, TrueType `Bold/Italic/Underline`) | `MISSING_IN_SPEC` | Label typography controls omitted from `SPEC.md` |
| 13 | `FQHelp` §5.9.11 (p. 498–500) | `Settings\|Layers` (`Current Layers` per group + 16 built-in layers + `Layer Manager`) | `REQ-DOM-003`, `REQ-DOM-004` | Built-in layers non-deletable |
| 14 | `FQHelp` §5.9.12 (p. 501–503) | `Settings\|Miscellaneous` (`Design Size`, `Base Database Symbol Size`, `Update Database Symbols`, `Designer`, backup folder) | `REQ-WF-001`, `REQ-DOM-011`, `REQ-PERS-004` | Small/Medium/Large symbol scaling |
| 15 | `FQHelp` §5.9.13 (lines 21455–21480) | `Settings\|Mouse` (wheel zoom/scroll/reverse/factor, `Multi Select`) | `REQ-CMD-001`, `REQ-CMD-010` | `1 < Zoom Factor < 10` |
| 16 | `FQHelp` §5.9.13 (line 21465) | `Settings\|Mouse`: `Show Scroll Bars` toggle | `MISSING_IN_SPEC` | Absent from `REQ-CMD-001` |
| 17 | `FQHelp` §5.9.14 (line 21483) | `Settings\|Moving Grid` ("Not available in this version") | `REQ-EXCL-009` | Explicitly excluded |
| 18 | `FQHelp` §5.9.15 (lines 21490–21520) | `Settings\|Names` tilde (`~`) numbering template (`Green ~~~`, `Number From`) + `Right-click\|Default Name` | `MISSING_IN_SPEC` | Only "auto-numbered default" appears in `SPEC.md` |
| 19 | `FQHelp` §5.9.16.1 (lines 21580–21600) | `Settings\|Snap` (`Connect`, `Place`, `Snap to Grid`, `Snap/Min/Max Tolerance`) | `REQ-CMD-004` | Screen tolerance clamped to world min/max |
| 20 | `FQHelp` §5.9.16.2 (lines 21635–21665) | `Running Snaps`: `Show Aperture`, `Show Preview` highlight color | `MISSING_IN_SPEC` | Aperture/preview options absent from `REQ-CMD-004` |
| 21 | `FQHelp` §5.9.16.3 (lines 21675–21695) | `Cut Pipe Tolerance`, `Cut Pipe Length Factor`, `Valve Connector Tolerance` | `MISSING_IN_SPEC` | Absent from `REQ-CMD-004` |
| 22 | `FQHelp` §5.9.17 (lines 21698–21713) | `Settings\|Units` (`[US]`/`[Metric]`, per-quantity units, status decimal places, sync w/ Catalog Editor) | `REQ-DOM-002` | SI internally per `DEC-13` |
| 23 | `FQHelp` §5.9.18 (lines 21714–21810) | `Settings\|Digitizer` (`Tablet Mode`, `Scale`, `Reference`, WinTab32, 5% warning) | `DEC-14` | Deferred legacy hardware (`REQ-EXCL-009`) |

### 3.5 Design, Fitting Selection & Validation (`20` items)

| # | Source Reference | Feature / Rule / Message | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.12.1.1–5.12.1.2 (lines 22270–22340) | `Design Parameters` (`Hydraulic`: max zone/mainline velocity; `Economic`: pricing type, margin/discount) | `REQ-CMD-020`, `REQ-CALC-007` | `[Save as Defaults]`/`[Restore Defaults]` |
| 2 | `FQHelp` §5.12.1.3 (lines 22345–22380) | `Analysis Parameters`: `Max for Velocity`, `Mainline Analysis Factor` (`0.001`), `DEM Grid Size`, `Max Contours` (`10–50`, default `20`) | `REQ-CALC-003`, `REQ-CALC-004` | Provisional `1.5 m/s` / `20` iter (`DEC-07`) |
| 3 | `FQHelp` §5.12.1.3 (lines 22360–22370) | `Analysis Parameters`: `Info Delay Time` (ms warning popup timeout; `0` suppresses) | `MISSING_IN_SPEC` | Absent from `REQ-CMD-020` |
| 4 | `FQHelp` §5.12.2, §2.6.1 (lines 4797–4860, 23231–23260) | `Design\|Design` pipeline (outlet check, valve check, run times, elevation, zone sizing/analysis, valve check, sequential mainline, open-valve pressures) | `REQ-WF-001`, `REQ-CMD-020`, `REQ-CALC-004` | Single-pass sequential model |
| 5 | `FQHelp` §5.12.2.1 (line 23250) | `Zone Run Times` modal dialog (`Zone Name`, `On` `hours:mins`) | `REQ-WF-001`, `REQ-CMD-020` | Auto-populated from Areas; `0:0` otherwise |
| 6 | `FQHelp` §5.12.3 (line 23265) | `Design\|Clear Connectivity Marks` | `REQ-CMD-020` | Removes red crossed-circle markers |
| 7 | `FQHelp` §5.12.4 (line 23275) | `Design\|Computer Selection of Fittings` | `REQ-CMD-020`, `REQ-CALC-006` | Strips non-permanent collinear 2-pipe junctions |
| 8 | `FQHelp` §5.12.5 (lines 23294–23400) | `Design\|Pipe Fitting Matching Table` (8 columns) | `REQ-DOM-014`, `REQ-CMD-020` | Deflection angle, allowance, rounding, roll/len |
| 9 | `FQHelp` §6.8.1–6.8.3 (lines 24397–24594) | 1/2/3/4-pipe fitting rules (end caps, 3-coupler chain, 3-equal-elbow chain ≤15 elements, LTO precedence, tee axis/diameter, Cross vs Two-Tees Groups 1–3) | `REQ-CALC-006`, `DEC-17` | Lowest-cost selection; `Cross` major/minor opposite axes |
| 10 | `FQHelp` §6.8.5 (line 25530) | Average `Angle Tolerance` when pipe types differ | `REQ-CALC-006` | Covered |
| 11 | `FQHelp` §6.8.6 (lines 25548–25570) | Valve-under-head special fitting limitation (no vertical bend at end-of-pipe or corner) | `MISSING_IN_SPEC` | Exception noted in `REQ-VAL-003`, but fitting limitation warning absent from `REQ-CALC-006` |
| 12 | `FQHelp` §6.7.2 (lines 24302–24323) | Zero-flow pipe yellow flagging + `NO PIPE SELECTED` + `0.04" (1 mm)` sentinel | `REQ-CALC-004` | Covered |
| 13 | `FQHelp` §6.7.3 (line 24324) | Depth assumption (pipes & valves coplanar underground in X,Y plane) | `MISSING_IN_SPEC` | Not stated in `REQ-CALC-006` (use assemblies/overrides for above-ground) |
| 14 | `FQHelp` §6.12.3 `DES 494–496, 498, 560–566, 600–602` | Core hydraulic validation errors/warnings (≤5 pumps in loops, PRV/pump loop ban, negative pressure, `Pmax < Pmin`, zero-flow, missing enabled pipes, insufficient contours) | `REQ-LIM-001`, `REQ-VAL-004`, `REQ-VAL-005`, `REQ-VAL-008`, `REQ-VAL-009` | Note `DES 498` suction-side allowance (`6–7 m` negative pressure acceptable) absent |
| 15 | `FQHelp` §6.12.3 `DES 551–556, 562–563, 565, 603–604` | LP solver, tape iteration (`DES 557`), and multi-supply (`DES 604`) errors | `REQ-EXCL-001`, `REQ-EXCL-004`, `REQ-EXCL-005`, `REQ-EXCL-007` | Excluded features |
| 16 | `FQHelp` §6.12.3 `INPT 3` (line 27862) | Nozzle pressure out-of-range warning during input | `REQ-VAL-009` | User may override/cancel |
| 17 | `FQHelp` §6.12.3 `INPT 7` (lines 27874–27876) | Warning when editing variable nozzle wetted arc changes angle `> 150°` | `MISSING_IN_SPEC` | Absent from `REQ-VAL-009` |
| 18 | `FQHelp` §6.12.3 `INPT 8` (lines 27877–27882) | Warning that changing Fixed nozzle wetted arc is cosmetic only | `MISSING_IN_SPEC` | Absent from `REQ-DOM-033` / `REQ-VAL-009` |
| 19 | `FQHelp` §6.12.3 `INPT 9` (line 27886) | Linear/Radial/Array copy rejected on connected hydraulic objects | `REQ-CMD-011` | `Multiple Copy` required |
| 20 | `FQHelp` §2.4.1.1, §2.10.4 | Mainline/Zone separation, valve-delete block, no direct outlet-to-supply, ≤36 zones, ≤4 connections, unique zone names | `REQ-VAL-001`, `REQ-VAL-002`, `REQ-VAL-003`, `REQ-VAL-006`, `REQ-LIM-001` | Core topological invariants |

### 3.6 Reports, Costing & Plotting (`22` items)

| # | Source Reference | Report / Column / Feature | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §5.13.1.1 (lines 23435–23475) | Report viewer (`Print`, `Preview`, `Copy`, `Save` `.rtf`/`.htm`/`.txt`) | `REQ-CMD-021` | Plus `#CSV#`, `#TSV#`, `#TXT#`, `#XML#` export tags |
| 2 | `FQHelp` §5.13.1.1 (lines 23462–23475) | Report viewer `Edit\|Jump` (to page) and `.frc` native format | `MISSING_IN_SPEC` | Omitted from `REQ-CMD-021` |
| 3 | `FQHelp` §5.13.1.2 (line 23480) | Report default printer (`File\|Reports Print Setup`) | `MISSING_IN_SPEC` | Also logged in §3.1 #20; single consolidated note here for clarity on report-viewer tie-in |
| 4 | `FQHelp` §5.13.1.3 (lines 23495–23555) | `ReportEditor.exe` standalone template customization & `#Sort#` menu-name suffix | `MISSING_IN_SPEC` | 100-template limit in `REQ-LIM-001` only |
| 5 | `FQHelp` §5.13.2.1 (lines 23560–23580) | `Report Settings -> Text Reports` (`Printer Page Length`, `Report Border Type`, fixed-width `Edit\|Set Font`) | `MISSING_IN_SPEC` | Legacy v4 text report options absent from `REQ-CMD-021` |
| 6 | `FQHelp` §5.13.2.2 (lines 23582–23610) | `Report Settings -> Min / Max Pressure Indicators` (font, bg, layer, position, symbol size) | `REQ-CMD-021` | Controls `Show Zone Pressure Limits` |
| 7 | `FQHelp` §5.13.3 (lines 23612–23650) | `Reports\|Show Flow` lasso (`Area`, `Outlets`, `Flow`, `Precipitation rate`, `[Copy]`) | `REQ-CMD-021` | Interactive polygon check |
| 8 | `FQHelp` §5.13.4 (lines 23652–23666) | `Reports\|View Errors` | `REQ-CMD-021` | Session error/warning log |
| 9 | `FQHelp` §5.13.5.1 (lines 23728–23780) | `Water Requirements` (6 columns + Area summary) | `REQ-CMD-021`, `DEC-10` | Proportional `Contrib. Area` partitioning |
| 10 | `FQHelp` §5.13.5.2 (lines 23781–23830) | `Zone Flow Report` (3 + 3 conditional columns) | `REQ-CMD-021` | Tape `Nominal SDR` note excluded (`DEC-01`) |
| 11 | `FQHelp` §5.13.5.3 (lines 23831–23880) | `Design Summary` (9 columns + required valve pressure summary) | `REQ-CMD-021`, `DEC-05` | `"mixed limits"` & worst deviation added by `DEC-05` |
| 12 | `FQHelp` §5.13.5.4 (lines 23881–23905) | `System Duty Report` (6 columns) | `REQ-CMD-021` | Single sequential duty per valve |
| 13 | `Standalone Tut.` §1.1.4.5 (lines 906–910) | `Zone Design Full` & `Zone Design Pipe Report` (length, head diff, velocity, pipe size, flow, start/end pressure & elevation) | `MISSING_IN_SPEC` | Absent from `REQ-CMD-021`'s 9 standard reports |
| 14 | `Standalone Tut.` §1.1.6.8 (lines 1265–1268) | `Mainline Design Full` & `Mainline Design Pipe Report` | `MISSING_IN_SPEC` | Absent from `REQ-CMD-021`'s 9 standard reports |
| 15 | `FQHelp` §5.13.5.5–5.13.5.8 (lines 23906–23980) | `BOM`, `Zone / Mainline BOM` (half-up integer rounding), `BOM by Supplier` (page-broken), `Junction BOM` (unrounded) | `REQ-CMD-021`, `REQ-CALC-007` | All 4 BOMs + fitting errors mapped |
| 16 | `FQHelp` §5.13.5.9 (lines 23981–24020) | `BOM with Costs` (pricing modes, `price_basis` roll charging) | `REQ-CMD-021`, `REQ-CALC-007`, `DEC-11`, `DEC-12` | Resolves `FQHelp` §5.13.5 internal multiplier contradiction |
| 17 | `FQHelp` §5.13.6 (lines 24022–24058) | `Show Zone Pressure Limits` (`All Valves`, `Selected Valves`, `Clear Markers`) | `REQ-CMD-021` | Markers independently movable/deletable (`MISSING_IN_SPEC` note: UI move/delete independence not explicitly stated) |
| 18 | `FQHelp` §5.13.7 (line 24059) | `Reports\|Miscellaneous Costs` ("Not available in this version") | `REQ-EXCL-009` | Explicitly excluded |
| 19 | `FQHelp` §5.13.8 (lines 24072–24140) | `Reports\|Supplier Code Multipliers` (up to 260 codes, `A–D` in `[0.0001, 9.9999]`, `A` mandatory) | `REQ-DOM-015`, `REQ-CMD-021` | Base price `Wholesale` or `Retail` |
| 20 | `FQHelp` §5.13.9 (lines 24141–24170) | `Reports\|Costing Reports Options` (group filters + `Usage X` assembly breakdown) | `REQ-CMD-021` | Filter BOM output by component group |
| 21 | `FQHelp` §5.14.1–5.14.5 (lines 24171–24327) | `Plot Template` menu (`Edit Template`, `Make Active Area`, `Make Legend`, `Move Fills to Back`, `Save Template`) | `REQ-CMD-022` | `Pipe`/`Symbol`/`Combined` legends |
| 22 | `FQHelp` §5.3.9.2 (line 14473) | PDF `Layer Export` ("Not used in FastQuote") | `REQ-EXCL-009` | Explicitly excluded |

### 3.7 Component Catalog Editor (`Irribase`) & Schema (`25` items)

| # | Source Reference | Feature / Group / Field | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §3.3.1–3.3.5 (p. 149–151) | Catalog `File\|New`, `Open`, `Close`, `Save Copy As`, `Merge` (`[Description + Warehouse Code]`) | `REQ-CMD-023`, `REQ-DOM-010` | SQLite `.irrcat` per `DEC-13` (not MS Access `.mdb`) |
| 2 | `FQHelp` §3.3.6 (line 7520) | Catalog Editor `Recent File List` | `MISSING_IN_SPEC` | Absent from `REQ-CMD-023` |
| 3 | `FQHelp` §3.4.1–3.4.3 (lines 7550–7580) | Catalog `Edit\|Undo`, `Redo`, `Undo Record` | `REQ-CMD-023`, `DEC-15` | Multi-step Undo/Redo subsumes `Undo Record` |
| 4 | `FQHelp` §3.4.4–3.4.7 (p. 153) | Catalog `Cut`/`Copy`/`Paste`, `Copy/Paste Component` (clones nozzles/assemblies, `~` suffix) | `REQ-CMD-023` | Covered |
| 5 | `FQHelp` §3.4.8–3.4.11 (p. 154–155) | Catalog `Find`, `Replace`, `Find Next`, `Find Previous` | `REQ-CMD-023` | `Find Next/Previous` implied |
| 6 | `FQHelp` §3.5.1 (lines 7713–7860) | `View\|Curve Fit` (5 fit modes, unit pickers, `≥3` points, `r² < 0.90` fallback & warning) | `REQ-CMD-023`, `REQ-CALC-001` | Exact match |
| 7 | `FQHelp` §3.5.2 (line 7861) | Catalog `View\|Status Bar` | `MISSING_IN_SPEC` | Minor UI toggle absent from `REQ-CMD-023` |
| 8 | `FQHelp` §3.6.1–3.6.11 (lines 7862–8020) | `Component` menu (`Add`/`Edit`/`Delete Item`, `New`/`Edit`/`Add`/`Remove`/`Finish Assembly`, `Edit`/`Add`/`Remove Nozzles`) | `REQ-CMD-023`, `REQ-DOM-013` | `Nozzles` assemblies excluded (`DEC-13`) |
| 9 | `FQHelp` §3.7.1 (lines 8021–8200) | Common properties (`Description` ≤40, `Warehouse Code`, `Supplier Code` 4-char, `Label`, `Usage`, `Wholesale`, `Retail`, `Order`, visuals) | `REQ-DOM-011` | Discrepancies: `Warehouse Code` 12 vs 32 chars; `Label` 12 vs uncapped; `Symbol Size` 1–10 vs 1–9 |
| 10 | `FQHelp` §3.7.2 (p. 169–172) | Connection tuple (`Matching Code`, `Gender`, `Connection Type`), 50 line types, database symbols | `REQ-DOM-011`, `REQ-DOM-012` | Structured port attributes per `DEC-13` |
| 11 | `FQHelp` §3.7.3 (lines 8338–8500) | Assemblies (`Y`/`A`/`X`/`N`, nesting, no cycles, auto-costing, outer-port fitting check, outlet ≤1 outlet) | `REQ-DOM-013` | `Nozzles` assemblies allowed in `FQHelp` but excluded by `DEC-13` |
| 12 | `FQHelp` §3.8.1 (lines 8505–8578) | `Pipes` group (`L`/`Z`/`M`, `Actual/Nominal Dia`, `Roughness`, `Allowable Pressure`) | `REQ-DOM-016`, `DEC-12` | Adds explicit `price_basis` (`per_length`/`per_roll`) |
| 13 | `FQHelp` §3.8.2 (lines 8579–8720) | `Tapes` group | `DEC-01` | Excluded (`REQ-EXCL-001`) |
| 14 | `FQHelp` §3.8.3–3.8.4 (p. 181–184) | `Valves` & `Other Hydraulics` (incl. `PRV`, 1-port online) | `REQ-DOM-017`, `REQ-DOM-018` | Covered |
| 15 | `FQHelp` §3.8.5–3.8.9 (p. 184–191) | Fitting groups (`LTOs`, `Couplers`/End Caps, `Elbows`, `Tees`, `Crosses`) | `REQ-DOM-023`, `DEC-17` | `Cross` opposite axes clarified |
| 16 | `FQHelp` §3.8.10 (p. 191–192) | `Pumps` group (`A, B, C`, min/max flow) | `REQ-DOM-019` | Covered |
| 17 | `FQHelp` §3.8.11 (lines 9164–9353) | `Outlets` & `Demand Points` | `REQ-DOM-020`, `DEC-16` | Default nozzle linked by stable ID (not 10-char prefix) |
| 18 | `FQHelp` §3.8.12 (lines 9354–9473) | `Nozzles` group (`COV`, `Kr`, `nr`, `Arc`, `K`, `n`, `Min/Max P`) | `REQ-DOM-021` | `360°` required for `Matched` |
| 19 | `FQHelp` §3.8.13 (lines 9474–9560) | `Outlet Connections` / Risers (`Height Above Ground`, `Equiv. Length Dia`, `HL Equiv. Length`) | `REQ-DOM-022` | Covered |
| 20 | `FQHelp` §3.8.14–3.8.18 (p. 201–206) | `Wires`, `Controllers`, `Lights`, `Other Electrics`, `Miscellaneous` | `REQ-DOM-024` | Non-analytical takeoff groups |
| 21 | `FQHelp` §3.9.1–3.9.4 (lines 9724–9790) | `Query` menu (`Execute`, `Save`, `Delete`, `Reload` — `Queries.irq`) | `MISSING_IN_SPEC` | `REQ-CMD-023` mentions SQL/bulk `Query` price updates only; no saved-query manager (`Queries.irq`) |
| 22 | `FQHelp` §3.10.1–3.10.4 (lines 9791–9822) | `Window` menu (`Cascade`, `Tile`, `Arrange Icons`, `Open Databases List`) | `MISSING_IN_SPEC` | Multi-document MDI layout commands omitted |
| 23 | `FQHelp` §3.11.1–3.11.3 (lines 9823–9870) | Catalog `Tools\|Clean Fields`, `Delete Orphan Nozzles`, `Units` | `REQ-CMD-023` | Covered |
| 24 | `FQHelp` §3.11.4–3.11.6 (lines 9871–9990) | Catalog `Tools\|Options` (warning toggles, auto-open, `Show Query tab`, `Auto SELECT`, `Supplementary Character set`), `Customize`, `Language` | `MISSING_IN_SPEC` | Absent from `REQ-CMD-023` |
| 25 | `FQHelp` §2.10.3.4 (line 7144) | `Skeleton.mdb` template DB & MS Access direct edit | `REQ-EXCL-009` | Replaced by SQLite schema migrations (`DEC-13`); no MS Access/Jet dependency |

### 3.8 Calculations, Equations, Tables & Limits (`19` items)

| # | Source Reference | Calculation / Table / Limit | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §3.5.1 (lines 7815–7835) | Power-law / quadratic curve fitting + `r² < 0.90` PC horizontal fallback | `REQ-CALC-001` | Exact match |
| 2 | `FQHelp` Appendix H §6.9 (lines 25572–25610) | Component equations (`Pumps`, `Outlet Flow`, `Outlet Radius`, `Valves`) | `REQ-CALC-002` | Internal SI units (`DEC-13`) |
| 3 | `FQHelp` §3.8.11 (lines 9285–9305) | `Matched` vs `Variable` vs `Fixed` arc flow scaling & inverse `H ↔ Q` coupling | `REQ-CALC-002`, `DEC-05` | PC `n = 0` catalog pressure bounds |
| 4 | `FQHelp` §5.7.10.1 (line 19506) | Single-outlet `Intensity` dialog calculation | `REQ-CALC-002`, `DEC-03` | `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-02`) |
| 5 | `FQHelp` §2.4.6.2 (lines 3957–3960) | Hydrostatic head conversion `0.434 psi/ft (1 m/m)` | `REQ-CALC-002` | Exact match |
| 6 | `FQHelp` Appendix C §6.4 (lines 24742–24798) | Full 15-row smooth-pipe Hazen-Williams `C` table (`13–300 mm` → `137.2–150.0`) | `MISSING_IN_SPEC` | `SPEC.md` `REQ-CALC-002` / `DEC-06` cite endpoints only; 13 intermediate rows omitted (`REF-VER-04`) |
| 7 | `FQHelp` §2.9.1.3 (lines 6902–6915) | Galvanised rising column `K, n` table (100 m, `2.5"–8"`) | `MISSING_IN_SPEC` | Reference hydraulic lookup table not documented in `SPEC.md` |
| 8 | `FQHelp` §2.9.1.3 (line 6875) | Alluvial/rock aquifer drawdown exponent guidance (`n = 1.5`, `1.7`, `1.0`) | `MISSING_IN_SPEC` | Modeling guidance (optional reference note) |
| 9 | `FQHelp` Appendix H / §6.7 | Pipe friction formula (SI Hazen-Williams prefactor `10.674` + 3D length) | `REQ-CALC-002`, `DEC-02` | `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-01`); prefactor not in `FQHelp` |
| 10 | `FQHelp` §2.4.9, `DES 495/496/602` | Inline PRV regulation & under-pressurized behavior | `REQ-CALC-002`, `DEC-09` | `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-06`); note `DES 602` says "No adjustments made" |
| 11 | `FQHelp` Appendix F §6.7.5 (line 25200) | Least-squares required downstream control valve pressure | `REQ-CALC-004`, `DEC-04` | `UNVERIFIED_AGAINST_REFERENCE` (`REF-VER-03`) |
| 12 | `FQHelp` Appendix F §6.7.1 (line 25140) | Node elevation interpolation & 3D length | `REQ-CALC-003`, `DEC-08` | `DEC-08` intentionally changes outside-domain clamping → unknown + warning |
| 13 | `FQHelp` Appendix F §6.7.4–6.7.7 | Velocity pipe sizing, non-linear looped network solver, open-valve pressure recalc | `REQ-CALC-004`, `DEC-07` | Provisional `1.5 m/s` / `20` iter (`REF-VER-05`) |
| 14 | `FQHelp` §2.4.10, §2.4.15, §2.5.1, §2.5.3 | Irrigation Area net area, run time, `0.5 R` boundary alignment, `Sprayline` non-fixed spacing (`>120%` warning) | `REQ-CALC-005`, `DEC-10` | Proportional `Contrib. Area` |
| 15 | `FQHelp` §5.12.1.2, §5.12.5, §5.13.5 | BOM pipe takeoff (`Extra Allowance %`, `Rounding`, `Roll/Len`, half-up Zone/Mainline BOM) & pricing formulas | `REQ-CALC-007`, `DEC-11`, `DEC-12` | Explicit `price_basis` roll charging |
| 16 | `FQHelp` Appendix A §6.2 (lines 24636–24683) | 16 single-supply/sequential limits (`1` supply, `4` conn, `36` zones, `200` pipes, `400` junc, `40` pipes/fittings, `4000` contours, `50`/`20` areas, `2000` cost items) | `REQ-LIM-001` | All matched; `32,750` import cap also in `Standalone Tut.` line 1705 |
| 17 | `FQHelp` Appendix A §6.2 (lines 24667–24675) | Multi-flow limits (`108` system duties, `10` system flows/zone, `36` total system flows, `1` on/off per supply) | `REQ-EXCL-005` | Sequential single-valve model only |
| 18 | `FQHelp` Appendix D §6.5 (lines 24803–25049) | Default database sort order for all component groups (`[Order]` + secondary keys) | `REQ-DOM-011`, `REQ-DOM-016` | Display only; must not affect pipe sizing (`DEC-07`); `Tapes` excluded (`DEC-01`) |
| 19 | `FQHelp` §2.9.1.1–2.9.1.2 (p. 132) | Parallel pumps (single entry `2Q`) & series pumps (inline or `2H`) | `REQ-CALC-002` | Documented in item 6 note |

### 3.9 Basic & Simple-Turf Tutorials (`16` items)

| # | Source Reference | Tutorial Step / Workflow | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` §4.2.1.1, `Standalone Tut.` §1.1.4.1 | `New`, load `Tutorial.mdb`, `[US]`/`[Metric]`, `Medium` Design Size | `REQ-WF-001`, `AT-01` | Mapped |
| 2 | `FQHelp` §4.2.1.2, `Standalone Tut.` §1.1.4.2 | Place `Water Supply` (`42 psi / 30 m`, `10 gpm / 40 lpm`) + `Computer Selected` pipe + `Outlet` (`16/9` or `4.9 mm`) + `3/4" (20 mm)` CV midway (`Zone no. 1`, `Z`) | `REQ-WF-001`, `AT-01` | Junction square auto-hides on connect |
| 3 | `Standalone Tut.` §1.1.4.3 (line 855) | Explicit `Design\|Check Outlet Connectivity` command (standalone pre-check) | `MISSING_IN_SPEC` | Integrated into `Design\|Design` in `SPEC.md` (`REQ-WF-001` 5a); standalone menu command absent |
| 4 | `FQHelp` §4.2.1.3 (line 10490) | `Design\|Design` → `Zone Run Times = 1:0` → `Design Summary` (`15.2%` allow, `0%` actual) | `REQ-WF-001`, `AT-01` | Mapped |
| 5 | `Standalone Tut.` §1.1.4.4, §1.1.4.7 | `Zone Design\|LP Design`, `Mainline Design\|LP Design` | `REQ-EXCL-007` | LP pipe sizing excluded |
| 6 | `Standalone Tut.` §1.1.4.6 (line 915) | `Assign All Zones to One System Flow` (Management) | `REQ-EXCL-005` | Multi-valve system flows excluded |
| 7 | `Standalone Tut.` §1.1.4.9 (line 930) | `Zone Design Configuration` + `Detailed Analysis` | `REQ-EXCL-006` | Iterative field-flow analysis excluded |
| 8 | `FQHelp` §4.2.2.1, `Standalone Tut.` §1.1.6.1 | `Pipe width = 2` (Standalone: `Zone = 2`, `Mainline = 3`), `2-Point Rectangle` resized to `11.4 ft` (`11.5 ft`) / `3.5 m` + `Zoom All` | `REQ-WF-001`, `AT-02` | Reconciled in `ACCEPTANCE_TESTS.md` |
| 9 | `FQHelp` §4.2.2.2, `Standalone Tut.` §1.1.6.2 | `Water Supply` (`30 psi / 21 m`, `10 gpm / 40 lpm`), `Base Database Symbol Size = 1.5 ft (1.6 ft) / 0.5 m` | `REQ-WF-001`, `AT-02` | Reconciled in `ACCEPTANCE_TESTS.md` |
| 10 | `FQHelp` §4.2.2.2, `Standalone Tut.` §1.1.6.2 | 4× `Garden Spray Sprinkler` / `10 Garden Nozzle`, `28 psi (20 m)`, `90°`, `Flexible Swing Joint` riser, manual arc `0°/270°/180°/90°` | `REQ-WF-001`, `AT-02` | Mapped |
| 11 | `FQHelp` §4.2.2.2, `Standalone Tut.` §1.1.6.2 | Perimeter pipe chain w/ live status flow (`f=... m=...`), `Midpoint` snap branch, `1" (25 mm)` CV (`Pipe Type = L` or `Z`) | `REQ-WF-001`, `AT-02` | Mapped |
| 12 | `FQHelp` §4.2.2.3 (line 10665) | `Design Summary` (`12.8%` / `11.99%` allow, `0.1%` actual) | `REQ-WF-001`, `AT-02` | Both variants covered by `12.8% ± 0.9%` in `AT-02` |
| 13 | `Standalone Tut.` §1.1.5 (lines 955–1125) | Placement aids (`Circular Cursor`, `Direct Entry`, `Connect`/`Place`/`Grid`, `Ortho`, `Running Snaps`) | `REQ-CMD-002`, `REQ-CMD-003`, `REQ-CMD-004` | `DEC-18` extends direct entry to hydraulic points |
| 14 | `Standalone Tut.` §1.1.7.2–1.1.7.4 (lines 1280–1520) | `Sprayline` fixed vs even spacing + `Autohead` in irregular area (`48×32 ft` / `15×10 m` L-shape) | `REQ-DOM-038`, `REQ-CALC-005` | Covered (`Zone\|Cut Pipe` flagged separately in §3.3 #20) |
| 15 | `Standalone Tut.` §1.1.8 (lines 1525–1620) | `Area` water requirements (`Max Intensity = 0.2 in/h [5 mm/h]`, `Depth = 0.08 in [2 mm]`), `Zone Flow Report` (`26 min`), `Water Requirements` | `REQ-CALC-005`, `REQ-CMD-021` | Covered |
| 16 | `Standalone Tut.` §1.1.9.1 (lines 1650–1688) | Far-outlier cleanup (`Select Window` + `Invert Selection` + `Delete`) & `User Origin` copy-paste workflow | `REQ-DOM-001`, `REQ-CMD-001`, `REQ-CMD-010` | Covered |

### 3.10 Label & Plot Template Keywords (`9` items/groups)

| # | Source Reference | Keyword(s) | Mapping | Remarks |
|---|---|---|---|---|
| 1 | `FQHelp` Appendix I §6.10.1 (lines 25614–25700) | 37 general plan label keywords (`#DEPTH#`..`#VELUNIT#`) + `#USER#`, `#USERn#`, `#USER<tag>#` | `REQ-PERS-007` | All 37 + 3 user keywords mapped |
| 2 | `FQHelp` §2.7.11.5 (line 6170), Appendix I (lines 25672, 25690) | Rounding modifiers (`#LENGTH;0.5#`, `#ROLLS;1#`, `#KEYWORD;step#`) | `REQ-PERS-007` | Covered |
| 3 | *(absent from `FQHelp` & Basic/Simple-Turf)* | Arithmetic label expressions (`#KEYWORD+[number]#`) | `DEC-13` | Explicitly deferred (`REQ-PERS-007`); verified 0 hits in source texts |
| 4 | `FQHelp` Appendix I §6.10.1 (lines 25629, 25675–25683) | `#FLUSHID#`, `#OUTSPACE#`, `#NOZDESC#`, `#NOZLABEL#`, `#OUTDESC#`, `#OUTLABEL#`, `#RISDESC#`, `#RISLABEL#` | `REQ-EXCL-002`, `REQ-EXCL-003` | Connected spraylines / block manifolds excluded |
| 5 | `FQHelp` Appendix I §6.10.1 (line 25692) | `#SCOPE#` (`Design + BOM`, `Design Only`, `BOM Only`) | `MISSING_IN_SPEC` | Absent from `REQ-PERS-007` |
| 6 | `FQHelp` §2.7.11.3 (line 6160) | Hydraulic label `****` fallback when `Combine Pipe Labels` is enabled | `MISSING_IN_SPEC` | Behavior not documented in `REQ-PERS-007` |
| 7 | `FQHelp` Appendix I §6.10.2 (lines 25701–25764) | 43 active plot template keywords (`#FLAG#`..`#BRCT#`) | `REQ-PERS-007` | All 43 active keywords mapped |
| 8 | `FQHelp` Appendix I §6.10.2 (lines 25765–25790) | 12 redundant plot keywords (`#COA1–3#`, `#NOT1–5#`, `#DNUM#`, `#JOA1–3#`) | `MISSING_IN_SPEC` | Legacy compatibility aliases omitted from `REQ-PERS-007` |
| 9 | `FQHelp` Appendix I §6.10.2 (line 25701) | Plot keyword `#SCLE#`/`#SCAL#`, `#NUMB#`, `#CDAT#`/`#LDAT#` (Windows short/long date) | `REQ-PERS-007` | Note `File\|Print` `File Stamp` shares date format |

---

## 4. Prioritized `MISSING_IN_SPEC` Action List

Grouped by release impact for the Lead:

### High Priority (Contract / Behavior / Format Gaps)
1. **Binary `.dwg` Reconciliation** (`SPEC.md` `REQ-PERS-006` vs `PROGRESS.md` §14): `REQ-PERS-006` promises `DWG` import/export without a `DEC-*` exclusion, while `PROGRESS.md` states `.dwg` returns `NotImplemented`. Either amend `DECISIONS.md`/`SPEC.md` or add a DWG library.
2. **Full 15-Row Smooth-Pipe Hazen-Williams `C` Table** (`FQHelp` Appendix C §6.4, lines 24742–24798): Embed all 15 rows (`13–300 mm`) into `SPEC.md` `REQ-CALC-002` (not just the endpoints).
3. **`Zone Design Full`, `Zone Design Pipe Report`, `Mainline Design Full`, `Mainline Design Pipe Report`** (`Standalone Tutorials` §1.1.4.5, §1.1.6.8): 4 core tabular hydraulic reports (length, head diff, velocity, pipe size, flow, start/end pressure & elevation) are absent from `REQ-CMD-021`.
4. **`Zone\|Cut Pipe` + `Cut Pipe Tolerance` / `Cut Pipe Length Factor` / `Valve Connector Tolerance`** (`Standalone Tutorials` §1.1.7.3–1.1.7.4; `FQHelp` §5.9.16.3).
5. **Field-Length / Range Reconciliations**: `Warehouse Code` (`12` vs `32`), `Label` (`12` vs uncapped), `Symbol Size` (`1–10` vs `1–9`).

### Medium Priority (Missing Secondary Workflows & Validation Rules)
6. **Legacy Vector/GIS Formats**: `.vcd`, `.gcd`, `~Convert-Model.vcd` viewport handling, `.kml`/`.kmz`, `.amp`, and legacy FastQuote version export (`v7.x–v10.5x`).
7. **Dedicated Report Printing & Formatting**: `File\|Reports Print Setup`, `Report Settings -> Text Reports` (`Printer Page Length`, `Border Type`, fixed-width font), `ReportEditor.exe` / `#Sort#`, `Edit\|Jump`, `.frc`.
8. **Design Details Miscellaneous Dialog Fields**: Explicitly specify the UI fields backing `#EDATE#`, `#SDATE#`, `#ADATE#`, `#REPCO#`, `#REPNM#`, `#LHRS#`, `#MILE#`, `#ICOST#`, `#LCOST#`, `#MCOST#`, `#TAXR#`, `#SIGNT#`, `#SIGTL#`.
9. **Label Lifecycle & Layout Rules**: `Check Label Length` / `Length Allowance` (90%), `Move Tolerance`, parent-move line-label deletion, `****` hydraulic placeholder with `Combine Pipe Labels`, `Slant Angle`/`Mono Space`/`Fill Text`/`Aspect Ratio`, `#SCOPE#`, and 12 redundant plot keywords.
10. **Hydraulic / Input Warning Rules**: `INPT 7` (`>150°` variable arc change), `INPT 8` (Fixed arc cosmetic warning), `Autohead` spacing/arc warnings, `Change` dialog catalog link colors (bold black/green/red), valve-under-head corner/end fitting note, coplanar junction depth note, `DES 498` pump-suction allowance (`6–7 m`).
11. **Standalone `Design\|Check Outlet Connectivity`** menu command (currently folded into `Design\|Design`).

### Low Priority (Minor UX & Legacy Settings)
12. `Settings\|Names` tilde (`~`) numbering template & `Right-click\|Default Name`.
13. `Running Snaps`: `Show Aperture` & `Show Preview` color; `Settings\|Mouse`: `Show Scroll Bars`.
14. `Analysis Parameters`: `Info Delay Time` (ms); `Import Image`: `Show Preview`, `Save Current Path`, `Lock Aspect Ratio`.
15. `File\|Recent File List` (main app & Catalog Editor), `View\|Toolbars` customization, `User Tools\|Customize`, `Help` menu items.
16. Catalog Editor: saved `Queries.irq` manager, `Window` MDI layout, `Tools\|Options` toggles, `Tools\|Language`, `View\|Status Bar`.
17. Galvanised rising-column `K, n` reference table (§2.9.1.3) & aquifer drawdown exponent guidance.
18. `Show Zone Pressure Limits` independent marker move/delete note; `Scope` entity attribute (`Design+BOM` / `Design Only` / `BOM Only`).


---

## 5. Complete Triage Disposition of All 44 `MISSING_IN_SPEC` Items (2026-12-19)

| Group | Count | Items | Disposition | Implementation Work |
|---|---:|---|---|---|
| **Added to `SPEC.md` (Implemented / In Progress)** | **8** | Full 15-row Appendix C `C` table (§3.8 #6); `Zone Design Full` & `Zone Design Pipe Report` (§3.6 #13); `Mainline Design Full` & `Mainline Design Pipe Report` (§3.6 #14); `Design\|Check Outlet Connectivity` (§3.9 #3); `Settings\|Design Details -> Misc` (§3.4 #4 — contract/UI remediation tracked); `File\|Recent File List` (§3.1 #21); `User Tools\|Customize` (§3.2 #33); `Help` menu (§3.2 #34 — `About` implemented) | `REQ-CALC-002`, `REQ-CMD-021`, `REQ-CMD-020`, `REQ-PERS-001`/`007`, `REQ-CMD-006`, `REQ-CMD-024` | Tracked in `hydraulic_reports.cpp`, `plotting.cpp`, `persistence.cpp`, `main_window.cpp`, `hydraulics_models.cpp` |
| **Added to `SPEC.md` (Targeted P2 Notes)** | **9** | Label lifecycle/length/move/`****` (§3.2 #30, §3.4 #10, §3.10 #6); `INPT 7` `>150°` & `INPT 8` cosmetic fixed arc (§3.5 #17–18); `Autohead` spacing/arc warnings (§3.3 #30); valve-under-head corner/coplanar depth notes (§3.5 #11, #13); `Change` dialog catalog link colors (§3.2 #35) | `REQ-PERS-007`, `REQ-VAL-009`, `REQ-CALC-006`, `REQ-CMD-011` | Minor UI/warning refinements tracked as non-blocking P2 enhancements |
| **Excluded — Legacy/Obsolete Formats (`DEC-20`)** | **5** | `.vcd`/`.gcd`/`~Convert-Model.vcd` (§3.1 #6), `.kml`/`.kmz` & `.amp` (§3.1 #7), FastQuote `v7.x–v10.5x` export (§3.1 #12), `.frc` (§3.6 #2), `Queries.irq` (§3.7 #21) | `REQ-EXCL-010` | None (excluded) |
| **Excluded — Legacy Text Report Tooling (`DEC-21`)** | **4** | `File\|Reports Print Setup` (§3.1 #20, §3.6 #3 — two rows in §3 covering the same setting), `ReportEditor.exe`/`#Sort#` (§3.6 #4), `Text Reports` v4 fixed-width options (§3.6 #5) | `REQ-EXCL-011` | None (superseded by Qt `ReportViewerDialog` + OS print) |
| **Excluded — Legacy MDI / Win32 Chrome (`DEC-22`)** | **8** | `Import Image` legacy checkboxes (§3.1 #10), `View\|Toolbars` `Cool Look` (§3.2 #4), `Show Scroll Bars` (§3.4 #16), `Info Delay Time` (§3.5 #3), Catalog Editor `Recent File List` (§3.7 #2 / `MIS-34`, reclassified from `DEC-20` — editor MRU UX, not a legacy file format), Catalog `View\|Status Bar` (§3.7 #7), MDI `Window` layout (§3.7 #22), Catalog `Tools\|Options` (§3.7 #24) | `REQ-EXCL-012` | None (excluded) |
| **Deferred / Reference-Only (`DEC-23`)** | **10** | `Zone\|Cut Pipe` + tolerances (§3.3 #20, §3.4 #21), `Settings\|Names` `~` syntax (§3.4 #18), `Running Snaps` aperture/preview colors (§3.4 #20), `Plot Template\|Scope` & `#SCOPE#` (§3.3 #29, §3.10 #5), 12 legacy plot aliases (§3.10 #8), vector-font slant/mono/fill/aspect (§3.4 #12), galvanised rising column & aquifer drawdown tables (§3.8 #7–8) | `REQ-EXCL-013` | None (deferred/reference-only) |
| **Total Triaged** | **44** | All 44 pure `MISSING_IN_SPEC` rows accounted for 1-to-1 (`8 + 9 + 5 + 4 + 8 + 10 = 44`) | `17` added to `SPEC.md` (`8` impl/in-progress + `9` P2), `27` excluded/deferred with rationale | Zero silently dropped |

> **Accounting Note (`DOC-F16`):** In addition to the 44 pure `MISSING_IN_SPEC` rows above (which match the Summary Totals table in §1), row **§3.6 #17** (`Show Zone Pressure Limits`) is mapped to `REQ-CMD-021` with a minor `MISSING_IN_SPEC` remark note (independent marker move/delete behavior), bringing the count of §3 table rows *mentioning* `MISSING_IN_SPEC` in either column to 45. Row **§3.7 #2** (`Catalog Editor Recent File List`, `MIS-34`) has been reclassified from `DEC-20` to `DEC-22` because it is an editor MRU UX item rather than a legacy file format.
