# Rendered Reports, Plot Templates, UI Appendices & Diagnostic Messages Specification

## 1. Purpose & Scope

This companion specification completes the product-neutral UI and reference documentation for **the application**, covering:
- **Section 2:** Exact Rendered Report Visual Schemas, Direct-to-File Template Tags & Standalone Report Template Editor
- **Section 3:** Plot Template Coordinate System, Standard Paper Sizes & Dynamic Legend Construction Rules
- **Section 4:** Complete Automatic Label & Plot Template `#KEYWORD#` Reference
- **Section 5:** All 51 Built-In Line Type Identifiers & 256-Color Indexed Palette Architecture
- **Section 6:** Default Multi-Column Sort Orders for All 18 Catalog Groups & Built-In `Query` Tab Presets
- **Section 7:** Modal Screen Message Dialog Anatomy, Fitting Decomposition Rules & Validation Invariants

Companion UI specifications:
- `GUI_LAYOUT_AND_TOOLBARS.md` — Main workspace, Catalog Editor, and Report Viewer window layouts, toolbars, and docked panels.
- `MENUS_AND_COMMANDS.md` — All menu bars, submenus, context menus, command state machines, and shortcuts.
- `DIALOGS_AND_CONTROLS.md` — Field-by-field control specifications for every modal and modeless dialog.
- `METHODS_AND_ALGORITHMS.md` — Complete mathematical formulas, canonical units, step-by-step layout/fitting/DEM/CAD/costing/maintenance algorithms, and `UNKNOWN` boundaries.

---

## 2. Rendered Report Visual Schemas & Report Template Architecture

### 2.1 Standard Report Header Block
Every paginated report rendered in the **Report Viewer Window** prints a top project header block populated from `Settings -> Client`, `Settings -> Company`, `Settings -> Design Details`, and `Settings -> Misc`:
- **Header Fields:** `Client` (`Name`), `Site`, `Designer`, `Job Address`, `Quote Number`, `Date`, `Description`, and **`Notes / Comments`** *(printed automatically at the start of every report whenever populated)*.
- **Costing Multiplier Banner:** Costing reports additionally print active pricing mode (`Wholesale`, `Retail`, or `Multiplier A..D` descriptions) and tax/margin metadata in the report header.

---

### 2.2 `Design Summary` Visual Card Layout
The `Design Summary` report renders one structured bordered summary card per hydraulic zone, followed by a system water-supply & valve-pressure summary block:

```text
+---------------------------------------------------------------------------------------------------+
| Zone Name : Zone no. 1 [bold blue]              Valve Description : 25mm Plastic Globe Valve      |
| Zone Head (D/S) : 30.45 (m)                     Zone Head (U/S) : 33.12 (m)                       |
| Total Zone Flow : 42.60 L/min                   Valve Headloss : 2.67 (m)                         |
+---------------------+---------------------+---------------------+---------------------+-----------+
|                     | Allowable Flow      | Actual Flow         | Allowable Pressure  | Actual    |
|                     | L/min               | L/min               | (m)                 | Pres. (m) |
+---------------------+---------------------+---------------------+---------------------+-----------+
| Minimum Outlet      | 3.95                | 4.12                | 21.00               | 28.40     |
| Maximum Outlet      | 4.65                | 4.78 *** [red]      | 35.00               | 30.15     |
| Outlet Variation (%)| 10.00               | 13.81 *** [red]     | 20.00               | 5.80      |
+---------------------+---------------------+---------------------+---------------------+-----------+
| Outlet Locations (X,Y)    Minimum : 14.25 , 38.60 [blue]        Maximum : 2.10 , 12.00 [blue]     |
+---------------------------------------------------------------------------------------------------+
```

- **Top Shaded Grey Zone Header Band (3 Rows x 2 Columns):**
  - Row 1: `Zone Name : <ZoneName>` (left, value rendered in blue) | `Valve Description : <CatalogValveDescription>` (right).
  - Row 2: `Zone Head (D/S) : <DownstreamHead> (<press_unit>)` (left) | `Zone Head (U/S) : <UpstreamHead> (<press_unit>)` (right).
  - Row 3: `Total Zone Flow : <ZoneFlow> <flow_unit>` (left) | `Valve Headloss : <ValveLoss> (<press_unit>)` (right).
- **Middle 4-Column Performance Matrix:**
  - Columns: `Allowable Flow <unit>` | `Actual Flow <unit>` | `Allowable Pressure (<unit>)` | `Actual Pressure (<unit>)`.
  - Rows:
    1. `Minimum Outlet`: catalog minimum allowable flow/pressure vs. lowest actual outlet flow/pressure in the zone.
    2. `Maximum Outlet`: catalog maximum allowable flow/pressure vs. highest actual outlet flow/pressure in the zone.
    3. `Outlet Variation (%)`: allowable percentage variation vs. actual percentage variation across the zone, defined as:
       $$\text{Outlet Variation (\%)} = \frac{\text{Max} - \text{Min}}{\text{Max}} \times 100\%$$
  - **Red `***` Out-of-Range Flag:** Whenever any `Actual Flow`, `Actual Pressure`, or `Outlet Variation (%)` value falls outside its corresponding `Allowable` bounds, **the application** appends bold red **`***`** immediately to the right of the violating numeric value.
- **Bottom Coordinate Band (`Outlet Locations (X,Y)`):**
  - Displays `Minimum : <X , Y>` and `Maximum : <X , Y>` (rendered in blue coordinates) identifying the exact plan positions of the minimum-pressure and maximum-pressure outlets in that zone.
- **Lower Water Supply & Open-Valve Section:**
  - Reports the configured `Water Supply` working head alongside the **required** valve upstream pressures and the resulting open-valve minimum/maximum outlet pressures across all zones when regulated by the Water Supply `Head`.

---

### 2.3 `Water Requirements`, `Zone Flow`, `System Duty`, Pipe & `B.O.M.` Schemas

1. **`Water Requirements` Report:**
   - **7 Columns:** `Zone/Area Name` | `Flow <unit>` | `Area <unit>` | `Depth Applied (<unit>)` | `Depth Required (<unit>)` | `Vol. Applied <unit>` | `Vol. Required <unit>`.
   - **Grouping:** Lists contributing zone rows followed by a **shaded grey summary row** per `Irrigated Area`.
2. **`Zone Flow Report`:**
   - **Top Cycle Banner:** `Cycle Time is 1 day    Times are per cycle`
   - **6 Columns:** `Zone Name` | `Number of Outlets` | `Flow <unit>` | **`Operating Time dd:hh:mm`** *(formatted strictly as `days : hours : minutes`, e.g., `0:  0: 26`)* | `Precipitation Rate (<unit>)` | `Max. Precipitation Rate (<unit>)`.
3. **`System Duty Report` & Hydraulic Pipe Reports:**
   - `System Duty Report`: Lists each sequential single-zone operating duty (`Zone Name`, `Flow`, `Required Water Supply Head`, `Available Head`, `Excess / Deficit Head`, and pump operating duty point when a `Pump` is installed).
   - `Zone Pipe` / `Mainline Pipe` Hydraulic Tables: Report pipe description, nominal/actual diameter, length, flow, velocity, friction headloss, elevation change, and start/end pressures. **Any pipe experiencing negative pressure (`< 0`) is flagged with a `'-'` sign in the right-hand margin column.**
4. **`B.O.M.` & Costing Reports (`B.O.M.`, `Zone/Mainline BOM`, `B.O.M. by Supplier`, `Junction B.O.M.`, `B.O.M. with Costs`):**
   - Filtered live by the 10 checkboxes in `Reports -> Costing Reports Options` (`Select Items to Report`).
   - Standard `B.O.M.` columns: `Length/Number (<unit>)` | `Description` *(plus `Warehouse Code`, `Supplier Code`, `Unit Price`, `Extended Cost`, and `Multiplier A..D` columns on extended/costing templates)*.
   - **Exact 2-Line Unsolved Fitting Selection Error Format** *(included when `Fittings Selection Errors` is checked in `Select Items to Report`)*:
     - **Line 1:** `Problem selecting suitable <FittingCategory>   X: <X_coord>  Y: <Y_coord>`
     - **Line 2:** Prints the **existing connected component port tuples** at that node:
       - `Couplers`: `<MajorCode> <Gender> <Joint> <MajorDia>   <MinorCode> <Gender> <Joint> <MinorDia>`
       - `Bends`: `<MajorCode> <Gender> <Joint> <MajorDia>   <MinorCode> <Gender> <Joint> <BendAngle> <MinorDia>`
       - `Tees`: `<MajorAxisCode> <Gender> <Joint> <MajorDia>   <MinorAxisCode> <Gender> <Joint> .00 <MinorDia>`
       - `4-pipe junction`: Prints one of the 12 standard topological diagnostic messages (e.g., mismatched pipe materials, incompatible crossing angles, no valid cross or two-tee combination found).

---

### 2.4 Direct-to-File Report Keywords & Standalone Report Template Editor
- **Direct-to-File Export Tags:** If a report template's options string contains `#CSV#`, `#TSV#`, `#TXT#`, or `#XML#`, invoking that report from `Reports -> Design / Costing Reports` bypasses the Report Viewer Window and prompts/saves directly to the corresponding structured text/XML file.
- **`#Sort#` Internal Menu Tag:** Report templates stored in `Reports Path` populate the `Design / Costing Reports` submenu dynamically (up to 100 templates) using each template's internal `Report Name` with any trailing `#Sort#` tag stripped from the visible menu label.
- **Standalone Report Template Editor Utility *(optional companion authoring tool)*:**
  - Opens report layout template files from `Reports Path` (`File -> Report Parameters` sets internal `Report Name`, orientation, margins, and `#Sort#`/`#CSV#` option tags).
  - Visual band canvas (`Report Header`, `Page Header`, `Group Header`, `Detail`, `Group Footer`, `Page Footer`, `Report Footer`): **left-double-clicking** a field opens its data/expression properties (including `UserData` for entity `User Attributes`); **right-double-clicking** a field opens its font/alignment style dialog.

---

## 3. Plot Template & Dynamic Legend Authoring Specification

### 3.1 Paper Coordinate System & Standard Sheet Sizes
Plot templates are authored on an empty workspace with `Settings -> Units -> Distance` set to **`in`** (US) or **`mm`** (Metric) at **1:1 paper scale**, with `(0, 0)` at the **bottom-left corner** of the physical sheet:

| Standard Sheet | US / Imperial Size (`in`) | Metric ISO Sheet | Metric Size (`mm`) |
|---|---|---|---|
| `A` (Letter) | `8.5 x 11.0` | `A4` | `210 x 297` |
| `B` (Tabloid) | `11.0 x 17.0` | `A3` | `297 x 420` |
| `C` | `17.0 x 22.0` | `A2` | `420 x 594` |
| `D` | `22.0 x 34.0` | `A1` | `594 x 841` |
| `E` | `34.0 x 44.0` | `A0` | `841 x 1189` |

### 3.2 Dynamic Legend Construction & Editing Rules (`Plot Template -> Make Legend`)
1. **Required Placeholder Primitives Before Calling `Make Legend`:**
   - **`Pipe` Legend** *(lists pipes, wires, and spraylines/tapes used in the project)*: Select (a) a background `Fill` rectangle (typically white), (b) one placeholder `Line` segment (sets sample line length and X-offset), and (c) one placeholder `Text` string (e.g., `#TEXT#`, sets font, height, and description X-offset).
   - **`Symbol` Legend** *(lists outlets, control valves, pumps, Misc. Hydraulic, water supplies, and electrical symbols)*: Select (a) a background `Fill` rectangle, (b) one placeholder `Symbol` (`PlaceHolder` from the database symbols folder), and (c) one placeholder `Text` string.
   - **`Combined` Legend** *(lists both linear and point components in a single legend frame)*: Select (a) a background `Fill` rectangle, (b) one placeholder `Text` string, **AND BOTH** (c) a placeholder `Line` and (d) a placeholder `PlaceHolder` `Symbol` **stacked such that the start endpoint of the placeholder line sits exactly at the center of the placeholder symbol**.
   - *(Extraneous selected primitives are ignored with an informational warning; missing required placeholders block legend creation.)*
2. **Overflow Ordering (`Order = 1, 2, ...`):** Placing two legend blocks of the same `Type` with `Order = 1` and `Order = 2` automatically spills excess legend rows that do not fit inside frame `1` into frame `2`.
3. **Editing an Existing Legend:** `Modify -> Change Type` ignores text inside packaged legend blocks. To edit an existing legend inside a loaded template, run **`Modify -> Explode`** on the legend, modify its primitives, re-select the constituent items via `Select -> Window`, and run `Plot Template -> Make Legend`.
4. **Masking Fills & `PLOT_TEMPLATE` Layer Wipe:**
   - `Plot Template -> Move Fills to Back` requires selecting **both the masking fill(s) AND all title-block lines/text underneath** via `Select -> Window`.
   - Executing `Draw -> Plot Layout` **deletes EVERY entity currently residing on the `PLOT_TEMPLATE` layer** before generating the new sheet layout.
   - When printing with `All Colors to Black` checked (or via `Direct Plot`), **uncheck `Keep Fills`** in `Plot Layout` so white masking fills do not print as solid black rectangles.

---

## 4. Complete Automatic Label & Plot Template `#KEYWORD#` Reference

### 4.1 Entity Automatic Label Keywords (`Settings -> Labels -> [Text]`)
- **Numeric Precision Rounding Modifier (`#KEYWORD;step#`):** Supported on `#LENGTH#`, `#LENGTH3D#`, `#ROLLS#`, `#ROLLS3D#`, and `#AREA#` (e.g., `#LENGTH;0.5#` rounds to nearest `0.5`, `#LENGTH;0.01#` to nearest `0.01`, `#ROLLS;1#` to nearest whole roll).
- **7-Operator Label Arithmetic Expressions (`#<keyword>[;step]<op>[<number_or_keyword>]#`):** Supports inline arithmetic combining any numeric keyword with a constant or another keyword using `+` (addition), `-` (subtraction), `*` (multiplication), `/` (division), `^` (exponentiation), `|` (absolute difference $|a - b|$), or `%` (modulo remainder), e.g., `#LENGTH;0.001+[10]#`.
- **Pre-Design vs. Post-Design & `Combine Pipe Labels` Rules:**
  - Before `Design` has been run, flow keywords display **nominal flow**, while solved pressure and velocity keywords display **`N/A`**.
  - When `Combine Pipe Labels` is checked, hydraulic result keywords (`#HY_*#`, `#ACTFLOW#`) cannot aggregate across merged pipe segments and display **`****`**. Zone submains (zone pipes feeding spraylines/tapes) label each pipe size once; Mainline pipes combine only when bend deflection $<$ `Angle tolerance` (`5°`) and **no branches** come off the pipe segments.

| Keyword | Applicable Entities | Exact Verbatim Resolved Value & Per-Entity Semantics |
|---|---|---|
| `#DEPTH#` / `#DEPTHUNIT#` | Pipes, Tapes, Control Valves | Burial `Depth` of object / Active `Depth` unit (`Settings -> Units`) |
| `#DESC#` | All catalog items | Full catalog `Description` field (40 chars max) |
| `#LABEL#` | Primary catalog item | Short catalog `Label` field (**12 chars max**) |
| `#DIA1#` | Catalog items | First diameter field from catalog (`Nominal` for pipes/tapes, `Inlet` for valves/pumps/risers, `Major` for fittings, `Size 1` for misc) |
| `#DIA2#` | Catalog items | Second diameter field from catalog (`Actual ID` for pipes/tapes, `Outlet` for valves/pumps/risers, `Minor` for fittings, `Size 2` for misc) |
| `#DIAUNIT#` | All items | Active `Diameter` unit (`mm`, `in`, etc.) |
| `#ELEV#` / `#ELEVUNIT#` | Point items & Contours only | Ground `Elevation` of item / Active `Elevation` unit |
| `#HY_ELVCHG#` / `#HY_ELVPCHG#` | Pipes, Tapes | Elevation change across segment in `Elevation` units / in `Pressure` units |
| `#HY_FLOW#` / `#ACTFLOW#` | Zone items, Control Valves, Mainline Outlets | Operating / actual design flow rate |
| `#HY_HL#` | Zone items, Mainline Outlets, **Outlets** | Headloss (**displays `Outlet Connection` / Riser friction loss when used on `Outlets`**) |
| `#HY_PRESS#` | Zone items, **Control Valves** | Solved gauge pressure (**displays required upstream pressure when used on `Control Valves`**) |
| `#HY_PABS#` | Zone items, **Control Valves** | Absolute hydraulic head (`gauge pressure + elevation`; **required upstream absolute pressure on `Control Valves`**) |
| `#HY_MAX_F#` / `#HY_MIN_F#` | Mainline / multi-duty items | Maximum / minimum flow across all sequential system duties |
| `#HY_MAX_HL#` / `#HY_MIN_HL#` | Mainline / multi-duty items | Maximum / minimum headloss across all sequential system duties |
| `#HY_MAX_P#` / `#HY_MIN_P#` | Mainline / multi-duty items | Maximum / minimum gauge pressure across all sequential system duties |
| `#HY_MAX_PABS#` / `#HY_MIN_PABS#` | Mainline / multi-duty items | Maximum / minimum absolute pressure (`gauge + elevation`) across all sequential system duties |
| `#HY_MAX_V#` / `#HY_MIN_V#` | Mainline / multi-duty items | Maximum / minimum flow velocity across all sequential system duties |
| `#VELUNIT#` / `#PRESSUNIT#` | Hydraulic items | Active `Velocity` unit / Active `Pressure` unit |
| `#LENGTH#` / `#LENGTH3D#` | Pipes, Tapes, Wires only | 2D plan length / 3D slope-adjusted length |
| `#LENUNIT#` | Linear items | Active `Distance` (length) unit |
| `#ROLLS#` / `#ROLLS3D#` | Pipes, Tapes, Wires | 2D / 3D length divided by `Roll/Len` from `Pipe Fitting Matching Table` |
| `#NAME#` | Control Valve, Water Supply, Area, Mainline Outlet | Assigned entity `Name` (e.g., `Zone no. 001`) |
| `#OUTSPACE#` | Spraylines *(and excluded connected spraylines)* | Configured `Outlet Spacing` |
| `#AREA#` | Irrigated Areas & closed geometric polygons | Enclosed polygon area in active `Area` units |
| `#SCOPE#` | Hydraulic items | Object `Scope` (`Design + BOM`, `Design Only`, or `BOM Only`) |
| `#TYPE#` | Pipes and Tapes only | 4-character `Pipe Type` code |
| `#UID#` | All canvas items | Internal unique entity `UID` |
| `#USER#` / `#USERn#` / `#USER<tag>#` | Items with `User Attributes` | Entire `User Attributes` string / 1-based line `n` / XML-tagged `<tag>...</tag>` value *(excluding `<`, `>`, `#` in `tag`)* |

*(Note: `#NOZDESC#`, `#NOZLABEL#`, `#OUTDESC#`, `#OUTLABEL#`, `#RISDESC#`, `#RISLABEL#` apply only to excluded connected spraylines, and `#FLUSHID#` / `#IRRAREA#` / `#NUMROWS#` apply only to excluded agricultural block entities.)*

---

### 4.2 Plot Template Title-Block Keywords (`Draw -> Text` / `Plot Layout`)

| Keyword(s) | Source Tab (`Settings`) | Exact Verbatim Substituted Text |
|---|---|---|
| `#FLAG#`, `#CONA#` | `Company` | Company **Formal Name** |
| `#COSN#` | `Company` | Company **Short Name** |
| `#COLN#` | `Company` | Company **Legal (Full) Name** |
| `#COAD#` / `#COPH#` / `#COFA#` | `Company` | Company `Address` / `Phone` / `Fax` *(legacy `#COA1#..#COA3#` redundant)* |
| `#BRNM#` / `#BRCO#` / `#BRCI#` | `Company` (`Branch`) | Branch `Name` / `Code` / `City` |
| `#BRPH#` / `#BRFX#` / `#BRAP#` / `#BRCT#` | `Company` (`Branch`) | Branch `Phone` / `Fax` / `After Hours` / `Contact` |
| `#CLNT#`, `#CLNA#` | `Client` | Client `Name` |
| `#CLSN#` / `#CLCO#` | `Client` | Client `Short Name` / Client `Code` (3 chars max) |
| `#CLAD#` / `#CLHP#` / `#CLPH#` / `#CLFA#` | `Client` | Client `Address` / `Home Phone` / `Work Phone` / `Fax` |
| `#TITL#` / `#DDES#` / `#NOTE#` | `Design Details` (`Headings`) | `Site` (design title) / `Description` / `Notes / Comments` *(legacy `#NOT1#..#NOT5#` redundant)* |
| `#DATE#`, `#XDTE#` | `Design Details` (`Headings`) | Project `Date` (created when project is started) |
| `#CDAT#` / `#LDAT#` | System Clock | Current date in OS **short** date format / OS **long** date format |
| `#REPNM#` / `#REPCO#` | `Design Details` (`Misc`) | `Rep name` / `Rep code` |
| `#JOAD#` / `#QNUM#` | `Design Details` (`Misc`) | `Job address` *(legacy `#JOA1#..#JOA3#` redundant)* / `Quote number` |
| `#ADATE#` / `#SDATE#` / `#EDATE#` | `Design Details` (`Misc`) | `Acceptance date` / `Commencement (Start) date` / `Completion (End) date` |
| `#LHRS#` / `#MILE#` / `#ICOST#` | `Design Details` (`Misc`) | `Labour` hours / `Mileage` / `Installation cost` |
| `#DESG#`, `#DESR#` | `Misc` | `Designer` |
| `#SIGNT#` / `#SIGTL#` | `Misc` | `Signitary` (Signatory) / `Signitary title` |
| `#LCOST#` / `#MCOST#` / `#TAXR#` | `Misc` & `Design Details` | Labor Cost / Mileage Cost / `Tax rate` |
| `#SCLE#` | `Plot Layout` | **Plan scale number only** (e.g., `200` or `150`) |
| `#SCAL#` | `Plot Layout` | **Full US / Metric scale string** (e.g., `1:200` or `1"=150'`) |
| `#NUMB#` | Project File | Saved project design filename *(legacy `#DNUM#` redundant)* |

---

## 5. Built-In Line Types (All 51 Identifiers) & 256-Color Palettes

### 5.1 Complete List of 51 Built-In Line Types
Every `Line Type` dropdown (`Layer Bar`, `Settings -> Layers`, `Settings -> Drawing`, `Settings -> Irrigation Items`, Catalog `Pipes`/`Tapes`/`Wires`, and geometric `Change` dialogs) provides **51 built-in styles** — index `0 (SOLID)` plus **50 named 8-character dash/utility line patterns** *(note: `TYPE___5` and `TYPE___7` do not exist)*:

| Group | Exact 8-Character Line Type Identifiers |
|---|---|
| Default Solid (2) | `0 (SOLID)`, `SOLID` |
| Standard CAD Patterns (10) | `BORDER`, `CENTER`, `DASHDOT`, `DASHED`, `DASHED48`, `DIVIDE`, `DOTS`, `HIDDEN`, `PHANTOM`, `TIE_LINE` |
| Scaled Border / Center / Dots (9) | `BORDR_X1`, `BORDR_X2`, `BORDR_X3`, `CL____X1`, `CL____X2`, `CL____X3`, `DOTS__X1`, `DOTS__X2`, `DOTS__X3` |
| Numbered Generic Styles (6) | `TYPE___1`, `TYPE___2`, `TYPE___3`, `TYPE___4`, **`TYPE___6`**, **`TYPE___8`** *(`5` & `7` absent)* |
| Roads & Ditches (6) | `DIRT__RD`, `GRAVELRD`, `PAVED_RD`, `DITS__X1`, `DITS__X2`, `DITS__X3` |
| Fence & Property Lines (6) | `FL____X1`, `FL____X2`, `FL____X3`, `PL____X1`, `PL____X2`, `PL____X3` |
| Water, Sanitary, Gas & HVAC Utilities (12) | `WATER_X1`, `WATER_X2`, `WATER_X3`, `COLD___W`, `HOT____W`, `RETURN_W`, `SAN___X1`, `SAN___X2`, `SAN___X3`, `GAS___X1`, `GAS___X2`, `GAS___X3`, `VENT____` *(50 named + `0 (SOLID)` = 51 total)* |

### 5.2 256-Color Indexed Palette System (`.pal`) & Palette Index `254` Convention
- Entity, layer, symbol, cursor, and snap-preview colors store an integer index (`0..255`) into an active **256-color palette file** (`*.pal`):
  1. **Default VGA Palette** (standard 16 base colors in indices `0..15` — e.g., `0` Black, `9` Blue, `10` Bright Green, `11` Cyan, `12` Red, `14` Yellow, `15` White — plus 240 extended RGB swatches).
  2. **Alternative CAD Windows / CAD DOS Palettes** (remap indices `0..255` to match external CAD color tables).
- **Single-Color Catalog Symbol Authoring Convention (`Color 254`):** Primitives inside custom single-color database symbols are drawn in **palette index `254`** (second-to-last palette slot) with `Use symbol color(s)` left unchecked so the symbol dynamically adopts its catalog `Plotting Color` on screen and maps `Color 254 -> DWG Color 0 (BYBLOCK)` during `DXF`/`DWG` export.
- Switching the active palette file retroactively updates screen rendering of color indices across designs without altering stored entity color indices.

---

## 6. Catalog Default Sort Orders (All 18 Groups) & Built-In `Query` Presets

### 6.1 Exact Default Multi-Column Sort Order for All 18 Catalog Component Groups
Every component group table in the Component Catalog Editor (and every catalog dropdown in the Main Workspace) sorts ascending by internal `[Order]` (`Order Number`) first, followed by the exact group-specific column hierarchy below:

| # | Catalog Component Tab | Exact Default Multi-Column Ascending Sort Key (after `[Order]`) |
|---:|---|---|
| 1 | `Pipes` | `[Pipe Type]` $\rightarrow$ `[Nominal Diameter]` $\rightarrow$ `[Allowable Pressure]` $\rightarrow$ `[Description]` |
| 2 | `Tapes` *(Milestone 13)* | `[Description]` $\rightarrow$ `[Nominal Diameter]` |
| 3 | `Valves` | `[Inlet Connection Type]` $\rightarrow$ `[Outlet Connection Type]` $\rightarrow$ `[Inlet Diameter]` $\rightarrow$ `[Outlet Diameter]` $\rightarrow$ `[Description]` |
| 4 | `Other Hydraulics` | `[Inlet Connection Type]` $\rightarrow$ `[Outlet Connection Type]` $\rightarrow$ `[Inlet Diameter]` $\rightarrow$ `[Outlet Diameter]` $\rightarrow$ `[Description]` |
| 5 | `Lateral Take Offs` | `[Major Pipe Type]` $\rightarrow$ `[Minor Connection Type]` $\rightarrow$ `[Minimum Submain Diameter]` $\rightarrow$ `[Lateral Diameter]` $\rightarrow$ `[Description]` |
| 6 | `Couplers` | `[Major Connection Type]` $\rightarrow$ `[Minor Connection Type]` $\rightarrow$ `[Major Diameter]` $\rightarrow$ `[Minor Diameter]` $\rightarrow$ `[Description]` |
| 7 | `Elbows / Bends` | `[Major Connection Type]` $\rightarrow$ `[Minor Connection Type]` $\rightarrow$ `[Major Diameter]` $\rightarrow$ **`[Bend Angle]`** $\rightarrow$ `[Minor Diameter]` $\rightarrow$ `[Description]` |
| 8 | `Tees` | `[Major Connection Type]` $\rightarrow$ `[Minor Connection Type]` $\rightarrow$ `[Major Diameter]` $\rightarrow$ `[Minor Diameter]` $\rightarrow$ `[Description]` |
| 9 | `Crosses` | `[Major Connection Type]` $\rightarrow$ `[Minor Connection Type]` $\rightarrow$ `[Major Diameter]` $\rightarrow$ `[Minor Diameter]` $\rightarrow$ `[Description]` |
| 10 | `Pumps` | `[Inlet Connection Type]` $\rightarrow$ `[Outlet Connection Type]` $\rightarrow$ `[Inlet Diameter]` $\rightarrow$ `[Outlet Diameter]` $\rightarrow$ `[Description]` |
| 11 | `Outlets` | `[Description]` $\rightarrow$ `[Inlet Connection Type]` $\rightarrow$ `[Inlet Diameter]` |
| 12 | `Nozzles` | `[Description]` $\rightarrow$ `[Arc]` $\rightarrow$ `[Constant]` |
| 13 | `Outlet Connections` | `[Inlet Connection Type]` $\rightarrow$ `[Outlet Connection Type]` $\rightarrow$ `[Inlet Diameter]` $\rightarrow$ `[Outlet Diameter]` $\rightarrow$ `[Description]` |
| 14 | `Wires` | `[Description]` $\rightarrow$ `[Nominal Diameter]` |
| 15 | `Controllers` | `[Description]` $\rightarrow$ `[Number of Stations]` |
| 16 | `Lights` | `[Description]` $\rightarrow$ `[Rating]` |
| 17 | `Other Electrics` | `[Description]` $\rightarrow$ `[Rating]` |
| 18 | `Miscellaneous` | `[Description]` $\rightarrow$ `[Size / Diameter 1]` $\rightarrow$ `[Size / Diameter 2]` |

### 6.2 Built-In `Query` Tab Presets (Catalog Editor)
When `Tools -> Options -> Show Query tab` is enabled, the `Query name:` dropdown provides 15 built-in SQL query templates (customizable and extendable via `Save Query` / `Delete Query` / `Reload Query`):
1. **Bulk Supplier Price Updates (4 presets):** Increase/adjust `Retail Price` by percentage across all tables, `Retail Price` for a specific `Supplier Cost Code`, `Wholesale Price` across all tables, or `Wholesale Price` for a specific `Supplier Cost Code`.
2. **Supplier Code & Usage Maintenance (3 presets):** Replace a `Supplier Cost Code` across component tables; enable/disable `Usage` flags by `Supplier Cost Code` or `Pipe Type`.
3. **Catalog QA & Hygiene Audits (5 presets):** Find components with blank or over-length `Warehouse Code`, zero/missing `Wholesale` or `Retail` prices, duplicate `[Description + Warehouse Code]` candidates, unused fitting codes, or zero Hazen-Williams roughness / zero pipe ID.
4. **Hydraulic Coefficient Inspection (3 presets):** List `Valves` / `Other Hydraulics` headloss coefficients (`K, n, C`), `Nozzles` flow/radius equations (`K, n`), and `Pumps` quadratic curve coefficients (`A, B, C`).

---

## 7. Modal Screen Message Dialog Anatomy & Domain Validation Rules

### 7.1 Screen Message Dialog Layout
All warning, error, confirmation, and diagnostic messages in **the application** use a standardized modal dialog layout:

```text
+-------------------------------------------------------------------+
| The Application                                               [X] |
+-------------------------------------------------------------------+
|  /!\    <SEVERITY> - <SUBSYSTEM_ID>   (<InternalModule>)          |
| / ! \                                                             |
| -----   <Primary human-readable diagnostic message text,          |
|          including zone/entity name or (X, Y) coordinates>        |
|                                                                   |
|         [Optional: I/O Status - <OS/file status code & text>]     |
|                                                                   |
|                     [   OK   ]    (or [ Yes ] [ No ])             |
+-------------------------------------------------------------------+
```

- **Severity Tiers & `Info delay time` Behavior:**
  - `INFORMATION` & non-blocking `WARNING` messages displayed during `Design -> Design` auto-dismiss after `Design Parameters -> Analysis Parameters -> Info delay time` (`2500 ms` default); setting `Info delay time = 0` suppresses popup interruption while still recording every message in `Reports -> View Errors`.
  - Blocking `ERROR` dialogs and interactive `[Yes]` / `[No]` decision prompts always wait for explicit user input.

### 7.2 Additional Algorithmic & Validation Rules Surfaced via UI / Reports
1. **4-Pipe Junction `Two Tees` Fitting Decomposition (`Computer Selection of Fittings`):**
   - If no single 4-way `Cross` fitting is cheaper/valid, the fitting solver tests decomposing the 4-pipe node into **two `Tees`**:
     - **Group 1 (one pair of opposite pipes within tolerance of `180°`):** Aligns both tee major runs along the **average angle** of the two near-collinear pipes and joins the two tees directly with **straight couplers only** (no male pipe-stub flip, no bends).
     - **Group 2 (opposite pipe pairs near `90°`) & Group 3 (general angles — selects adjacent pair `A+B` vs. `B+C` closest to `180°`, aligning each tee along its respective pipe):** Flips one tee's inter-tee port gender to **Male** (modeling a short connecting pipe stub), **selects an Elbow/Bend between the two tees** to absorb the angular deflection, and selects straight couplers to join the bend to the tees.
2. **Bidirectional 2-Pipe Reducing-Bend Search:** At a 2-pipe diameter-change corner, the solver tests both `(Major = D1, Minor = D2)` and `(Major = D2, Minor = D1)` in `Elbows / Bends` and selects the lower-cost compatible combination.
3. **Valve-Under-Head Fitting Scope:** Automatic fitting selection resolves inline straight-pipe valve-under-head placements, whereas pipe-end or corner valve-under-head placements omit the verticalizing bend automatically (resolved via a catalog Assembly or manual `[Show Fittings] -> [Add]`).
4. **Coincident Elevation Averaging:** Where two elevation contours or spot heights cross or coincide at the exact same `(X, Y)` location, terrain interpolation uses the **arithmetic mean** of the two heights and logs a warning.
5. **Dripline / `Tape` Zone Validation Invariants *(Milestone 13)*:**
   - **No Direct Valve Connection:** Tapes **must not** connect directly to a `Control Valve`; at least one `Zone Pipe` segment is mandatory between any `Control Valve` and any `Tape` lateral.
   - **No Branches or Mid-Run Junctions:** Tapes cannot have tee branches, diameter telescoping, or mid-run hydraulic junctions.
   - **Regulated Tape Pressure Consistency:** In any zone containing pressure-regulated tapes, the zone valve downstream pressure must exceed `Submain Min Pressure`, and **every regulated tape in the same zone must specify the exact same `Submain Min Pressure`**.
6. **`Show Flow` Lasso Cut Constraint:** When using `Reports -> Show Flow`, the drawn lasso polygon **must not cut any single sprayline or tape into more than one section** unless it encloses an endpoint of that lateral.
7. **Catalog Supplier Multiplier Validation:** When `Default pricing type = Multiplier`, any component referencing a `Supplier Cost Code` absent from `Reports -> Supplier Code Multipliers` emits an invalid-supplier-code warning in `View Errors`.
