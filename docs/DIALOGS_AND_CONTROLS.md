# Dialogs, Property Sheets & Controls Specification

## 1. Purpose & Control Conventions

This document specifies the exact window titles, tabs, group boxes, fields, control widget types, default values, dynamic enable/disable rules, and footer buttons for every modal and modeless dialog in **the application**:
- **Section 2:** Hydraulic & Electrical Entity Placement / Change Dialogs (`[Show Fittings]` & `User Attributes`)
- **Section 3:** Geometric Drawing, Dimension, Text, Symbol, Plot Layout & Post-Placement Change Dialogs
- **Section 4:** Unified 14-Tab `Settings` Property Sheet, `Running Snaps`, 5-Tab `Import/Export Settings`, `Toolbar Customize` & Navigation/Digitizer Sub-Dialogs
- **Section 5:** Selection Filter, Batch Modification (`Match / Change`), Transform, `Scale Image`, `Legend` & `User Tools` Dialogs
- **Section 6:** `Design Parameters`, `Zone Run Times`, `Pipe Fitting Matching Table` & `Reports` Configuration Dialogs
- **Section 7:** File Import (`SHP`/`CSV`/Contours), Image Import/Change, `PDF Export`, `Image Export` & `Print` Dialogs
- **Section 8:** Component Catalog Editor Item, Assembly, Quantity, Merge, Find/Replace, Options & Hygiene Dialogs

*(For rendered report card schemas, standalone Report Template Editor, Plot Template & Legend geometry rules, all 51 line types, all 18 catalog sort orders, 256-color palettes, label/plot keywords, and Screen Message dialog anatomy, see `REPORTS_TEMPLATES_AND_UI_APPENDICES.md`. For complete mathematical formulas, step-by-step algorithms, tolerances, and `UNKNOWN` boundaries of every calculation and layout method referenced by these dialogs, see `METHODS_AND_ALGORITHMS.md`.)*

### Common Dialog Rules
- **Catalog Status Color Coding in `Change` Dropdowns:** When editing an existing hydraulic/electrical entity via `Modify -> Change`, its catalog item name renders in:
  - **Bold Black** — present in active catalog and enabled (`Usage` active).
  - **Bold Green** — present in active catalog but currently disabled (`Usage = N` / blank).
  - **Bold Red** — missing from active external catalog (loaded from embedded project snapshot).
- **Initial-Letter Keyboard Jump:** Pressing any letter key inside an open catalog item dropdown jumps immediately to the first component description starting with that letter.
- **Coordinate Pair Paste (`Ctrl+V`):** Copying a space-separated `"X Y"` coordinate string (e.g., from `Object Information`, excluding `"P1"`) and pressing `Ctrl+V` inside an `X` box automatically populates both the `X` and `Y` boxes.
- **Per-Project Dialog State Retention:** Hydraulic, electrical, and drawing placement dialogs remember the last entered values and selected catalog items within each saved project.

---

## 2. Hydraulic & Electrical Entity Dialogs

### 2.1 `Water Supply` Dialog (`Hydraulic -> Water Supply` / `Change`)
- **`Drawing Properties` Group Box:**
  - `Layer`: Dropdown (default `<DEFAULT>` $\rightarrow$ `MISC_HYDRAULIC`).
  - `Color`: Radio pair — `(•) [Color Swatch Picker]` (default magenta) vs. `( ) By layer`.
  - `Symbol name`: Dropdown of loaded symbols (default `Water Supply`).
  - `Symbol size`: Dropdown `1..10` (default `5`).
- **`Water Supply Properties` Group Box:**
  - `Name`: Text box (auto-populated from `Settings -> Names`, e.g., `Supply no. 001` / `Supply no. 1`).
  - `Head`: Numeric text box + pressure unit suffix (`psi` / `m`, default `0`; mandatory non-zero working head for design; negative allowed for well water depth below ground).
  - `Static Head`: Numeric text box + pressure unit suffix (default `0`; informational for reports only).
  - `Flow`: Numeric text box + flow unit suffix (`US gpm` / `L/min`, default `0`; mandatory maximum available supply flow).
  - `Orientation`: Numeric text box + `°` suffix (default `0`).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Fittings]` (disabled), `[Attributes]`.

### 2.2 `Pump` Dialog (`Hydraulic -> Pump` / `Change`)
- **`Drawing Properties` Group Box:** `Layer` dropdown (`<DEFAULT>` $\rightarrow$ `MISC_HYDRAULIC`). *(Color & symbol locked to catalog.)*
- **`Pump` Group Box:**
  - `Item`: Full-width dropdown of enabled catalog `Pumps`.
  - `Orientation`: Numeric text box + `°` (default `0`).
  - `Pressure`: Read-only/disabled numeric box + pressure unit suffix (always greyed out on Pumps).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]`, `[Attributes]`.

### 2.3 `Control Valve` & `Zone Name` Dialogs (`Hydraulic -> Control Valve` / `Change`)
- **`Drawing Properties` Group Box:** `Layer` dropdown (`<DEFAULT>` $\rightarrow$ `CONTROL_VALVES`).
- **`Control Valve Properties` Group Box:**
  - `Item`: Dropdown of enabled catalog `Valves`.
  - `Zone Name`: Single-line text box *(shown and editable in `Modify -> Change`; prompted via follow-up `Zone Name` popup on initial placement unless `<Shift>` is held)*.
  - `Depth`: Numeric text box + depth unit suffix (`in` / `mm`, default `0`).
  - `Orientation`: Numeric text box + `°` (default `0`).
  - `Pipe Type`: Dropdown (`L` or `Z`; governs which catalog pipe usage code is eligible when velocity-sizing downstream zone pipes).
  - `Scope`: Dropdown (`Design + BOM` [default], `Design Only`, `BOM Only`).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]`, `[Attributes]`.
- **Follow-up `Zone Name` Prompt (on canvas placement click unless `<Shift>` held):**
  - `Zone Name`: Single-line text box pre-filled with next auto-numbered name from `Settings -> Names` (default pattern `Zone no. ~~~`; must be unique across all control valves, max 36), `[OK]`, `[Cancel]`.

### 2.4 `Pipe` Dialog (`Hydraulic -> Pipe` / `Change`)
- **`Drawing Properties` Group Box:**
  - `Layer`: Dropdown (`<DEFAULT>` $\rightarrow$ `PIPES` or `ZONE_PIPES`/`MAINLINE_PIPES`).
  - `Line width`: Graphical thickness preview dropdown (`<BY LAYER>` or `1..15`, initialized from `Settings -> Irrigation - Design Specific`).
- **`Pipe Properties` Group Box:**
  - `Item`: Dropdown listing `Computer Selected` at top followed by enabled catalog `Pipes`.
  - `Computer Sized`: Checkbox (auto-checked and locked grey when `Item = Computer Selected`; editable checkbox when a specific catalog pipe is chosen — if checked, `Design` overwrites size; if unchecked, size is fixed for analysis).
  - `Permanent Junctions`: Checkbox (default unchecked; when checked, marks start/end junctions permanent so collinear simplification will not delete them).
  - `Depth`: Numeric text box + depth unit suffix (`in` / `mm`, default `0`).
  - `Scope`: Dropdown (`Design + BOM` [default], `Design Only`, `BOM Only`).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]` *(disabled during initial placement; enabled in `Change` after `Computer Selection of Fittings`)*, `[Attributes]`.

### 2.5 `Sprayline` Macro Dialog & `Sprayline Options` Sub-Dialog (`Hydraulic -> Sprayline`)
- **`Pipe Properties` Group Box:** `Pipe` dropdown (default `Computer Selected`), `Computer Sized` checkbox, `Permanent Junctions` checkbox.
- **`Sprinkler` Field:** Full-width dropdown of enabled non-Demand-Point catalog `Outlets`.
- **`Nozzle Properties` Group Box:**
  - `Nozzle`: Dropdown of nozzles linked to selected `Sprinkler`.
  - `Pressure`: Editable numeric box + pressure unit (initialized to outlet `Default Pressure`; pressing `<Enter>` recalculates `Flow`, `Radius`, `Intensity`).
  - `Radius`: Editable numeric box + distance unit (manual edit updates `Intensity` until `Pressure`/`Flow`/`Arc` changes).
  - `Flow`: Editable numeric box + flow unit (pressing `<Enter>` back-calculates `Pressure`, `Radius`, `Intensity`).
  - `Intensity`: **Read-only (disabled grey)** numeric box + intensity unit (`in/h` or `mm/h`), displaying $I = \frac{Q}{\pi R^2 (\theta / 360)}$.
  - `Arc`: Numeric box + `°` (**disabled grey** when outlet `Arc Type = Fixed`; editable `0–360` when `Variable` or `Matched`).
- **`Riser` Field:** Dropdown listing `No Component Selected` plus enabled catalog `Outlet Connections`.
- **`Sprayline Properties` Group Box:**
  - `Outlet Spacing`: Numeric box + distance unit (triggers overridable warning if `> 1.2 * Radius`).
  - `Offset`: Numeric box + distance unit (default `0`; distance from start vertex to first head).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Options]`, `[Fittings]` (disabled), `[Attributes]`.
- **`[Options]` Sub-Dialog:**
  - `Drawing Properties`: `Layer` dropdown (`<DEFAULT>`), `Line Width` dropdown.
  - `Outlet Properties`: `Orientation` (`°`).
  - `Fixed Spacing`: Checkbox (default checked = exact `Outlet Spacing`; unchecked = places heads at start and end of segment and spaces intermediate heads equally).

### 2.5b `Tape` (Dripline) Dialog (`Hydraulic -> Tape` / `Change` — Milestone 13 / Optional Scope)
- **`Drawing Properties` Group Box:** `Layer` dropdown (`<DEFAULT>` $\rightarrow$ `SPRAYLINES` / `PIPES`), `Line Width` dropdown (default `2`).
- **`Tape Properties` Group Box:**
  - `Tape`: Full-width dropdown of enabled (`Usage = L`) catalog `Tapes`.
  - `Polyline`: Checkbox (enables multi-segment polyline dripline placement terminated via `Right-click -> Done`).
  - `Depth`: Numeric box + depth unit (`in` / `mm`, default `0`).
  - `Inlet Pressure`: Numeric box + pressure unit (initialized from catalog `Default Inlet Pressure`).
  - `Regulated`: Checkbox (models inlet PRV/spaghetti-tube regulator; toggles enablement of `Submain Min Pressure`).
  - `Submain Min Pressure`: Numeric box + pressure unit (**disabled grey** when `Regulated` is unchecked; editable minimum upstream submain pressure when `Regulated` is checked — all regulated tapes in the same zone must share the exact same `Submain Min Pressure` and must be `<` zone valve pressure).
  - `Nominal SDR`: **Read-only (disabled grey)** numeric box + flow-per-length unit (`US gpm/100ft` or `L/h/100m`).
  - `Scope`: Dropdown (`Design + BOM` [default], `Design Only`, `BOM Only`).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]` (disabled during placement), `[Attributes]`.

### 2.6 `Outlet` Dialog (`Hydraulic -> Outlet` / `Autohead` / `Change`)
- **`Drawing Properties` Group Box:** `Layer` dropdown (`<DEFAULT>` $\rightarrow$ `OUTLETS`).
- *(Legacy `VIH Name` text box: permanently disabled/greyed out).*
- **`Sprinkler` Dropdown:** Selects enabled catalog `Outlet` (or `Demand Point`).
- **Dynamic Middle Group Box (switches by selected item's `Arc Type`):**
  - *When `Fixed`, `Variable`, or `Matched` Sprinkler selected (`Nozzle Properties`):* `Nozzle` dropdown, `Pressure`, `Flow`, `Arc` (greyed if `Fixed`), `Radius`, and read-only `Intensity` (same live `<Enter>` coupling as Section 2.5).
  - *When `Demand Point` selected (`Demand Point Properties`):* `Pressure` numeric box, `Flow` numeric box, `Symbol` single-character text box (drawn inside the demand-point marker).
- **`Riser` Dropdown:** `No Component Selected` or enabled catalog `Outlet Connection`.
- **`Orientation`:** Numeric box + `°` (default `0`).
- **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]`, `[Attributes]`.

### 2.7 `Irrigated Area` Dialog (`Hydraulic -> Area` / `Change`)
- **`Drawing Properties` Group Box:** `Layer` (`<DEFAULT>` $\rightarrow$ `IRRIGATION_AREAS`), `Color` swatch / `By layer`, `Line Type` dropdown, `Line Width` dropdown.
- **`Area Properties` Group Box:**
  - `Name`: Text box (auto-populated from `Settings -> Names`, default pattern `Area no. ~~~`, e.g., `Area no. 001` / `Area no. 1`).
  - `Set Arc Orientation Using Area`: Checkbox (when checked, immediately aligns enclosed part-circle sprinkler arcs to area boundary).
  - `Max. Intensity`: Numeric box + precipitation unit (`in/h` or `mm/h`).
  - `Required Quantity of Water`: Radio selector in exact top-to-bottom order **`( ) Specify by volume`** (`US gal` / `L` / `m³`) vs. **`(•) Specify by depth`** (`in` / `mm`) + numeric value box.
- **Footer Buttons:** `[OK]`, `[Cancel]`.

### 2.8 `Hydraulic Junction` & `Misc. Hydraulic` Dialogs
- **`Hydraulic Junction` Dialog:**
  - `Drawing Properties`: `Layer` (`<DEFAULT>` $\rightarrow$ `JUNCTIONS`), `Color` swatch / `By layer`, `Symbol Name` (default `Junction`), `Symbol Size` (`1–10`, default `2`, or `3` for permanent).
  - `Junction Properties`: `Permanent` checkbox, `Orientation` (`0°`).
  - **Footer Buttons (3 buttons only — NO `[Attributes]` button):** `[OK]`, `[Cancel]`, `[Show Fittings]`.
- **`Misc. Hydraulic` Dialog:**
  - `Drawing Properties`: `Layer` (`<DEFAULT>` $\rightarrow$ `MISC_HYDRAULIC`).
  - `Item`: Dropdown of enabled catalog `Other Hydraulics`.
  - `Orientation`: Numeric box (`0°`).
  - `Pressure`: Numeric box + pressure unit (**enabled ONLY when selected item has `Fitting Type = PRV`**; disabled/greyed for all other items).
  - **Footer Buttons:** `[OK]`, `[Cancel]`, `[Show Fittings]`, `[Attributes]`.

### 2.9 `[Show Fittings]` Expansion Dialog & Catalog Picker (`Modify -> Change -> [Show Fittings]`)
- Expands/opens from `Control Valve`, `Outlet`, `Junction`, `Pump`, `Misc. Hydraulic`, or `Pipe` `Change` dialogs after `Computer Selection of Fittings` has run:
  - **Assigned Fittings & Errors Table:** Left grey row-selector margin column | `Quantity` (editable integer for non-hydraulic fitting rows) | `Description` | `Warehouse Code` / exact 2-line unsolved connection error diagnostic strings.
  - **Invariants & Limits:**
    - The primary hydraulic entity row itself is displayed in the table for context; attempting to delete or replace that primary hydraulic row is blocked (`"Can only edit fittings (non-hydraulic items)"`).
    - Adding more than **40 unique fitting items** to a single node is capped with a warning (`"Too many fittings added - only the first 40 kept"`).
    - **`[Show Fittings] -> [Add]` is the sole UI entry point** for manually attaching `Miscellaneous` catalog items (e.g., valve boxes, concrete thrust blocks, solvent cement, gel wire connectors) to a project's BOM and Costing reports.
  - **Action Buttons:**
    - `[Add]` — Opens modal tabbed **Catalog Component Picker** (all 18 catalog group tabs; single-clicking a row's left grey margin box immediately adds the item, or click description + `[Select]`; bottom list previews added items; `[Close]` returns).
    - `[Replace]` — Highlights row via left grey margin square and replaces it via the tabbed Catalog Component Picker.
    - `[Delete]` — Requires clicking the **left grey row-selector square** to highlight the entire fitting row first, then deletes that row.
    - `[Hide Fittings]` — Collapses fitting section and returns to parent `Change` dialog.

### 2.10 `Electrical` Entity Dialogs (`Light`, `Electrical Wiring`, `Controller`, `Misc Electrical`, `Electrical Junction`)
- **`Light`, `Controller`, `Misc Electrical` Dialogs:**
  - `Drawing Properties`: `Layer` (`<DEFAULT>` $\rightarrow$ `ELECTRICAL`).
  - `Item`: Catalog item dropdown (`Lights`, `Controllers`, or `Other Electrics`), `Orientation` (`0°`).
  - **Footer Buttons (4 buttons):** `[OK]`, `[Cancel]`, `[Fittings]` *(permanently disabled)*, `[Attributes]`.
- **`Electrical Wiring` Dialog (`Electrical -> Wire`):**
  - `Drawing Properties`: `Layer` (`<DEFAULT>` $\rightarrow$ `ELECTRICAL`), `Line Width` dropdown (`<BYLAYER>` or `1..15`).
  - `Item`: Catalog `Wires` dropdown.
  - **Footer Buttons (4 buttons):** `[OK]`, `[Cancel]`, `[Fittings]` *(permanently disabled)*, `[Attributes]`.
- **`Electrical Junction` Dialog (`Electrical -> Junction`):**
  - Same controls as `Hydraulic Junction` (`Permanent` checkbox present as no-op); **3 footer buttons only**: `[OK]`, `[Cancel]`, `[Fittings]` *(disabled; no `[Attributes]` button)*.

### 2.11 `User Attributes` Modal Dialog (`[Attributes]` Button)
- **Window Title:** `User Attributes`
- **Controls:**
  - Multi-line plain/XML-tagged text edit area with both vertical and horizontal scrollbars.
  - Supports 3 automatic-label extraction patterns: `#USER#` (entire text), `#USERn#` (1-based line `n`, e.g., `#USER2#`), and `#USER<TAG>#` (substring inside `<TAG>...</TAG>`, where `TAG` contains any characters except `<`, `>`, `#`); also exposed to report templates via the `UserData` report field.
- **Footer Buttons:** `[OK]`, `[Cancel]`.

---

## 3. Geometric Drawing, Dimension, Text, Symbol, Plot Layout & Change Dialogs

1. **`Double Line` Dialog:** `Left Offset` (distance), `Right Offset` (distance), `Solid Fill` checkbox, `[OK]`, `[Cancel]`.
2. **`Polygon` Dialog:** `Number of Sides` (integer $\ge 3$), `Circumscribe` / `Inscribe` radio buttons (`Center` mode only), `[OK]`, `[Cancel]`.
3. **`Hatch` Dialog:**
   - `Drawing Properties`: `Layer`, `Color` swatch / `By layer`, `Line Type`, `Line Width`.
   - `Hatch Properties`: `Name` (hatch pattern dropdown), `Scale` (numeric box), **`Auto Scale` checkbox** (auto-computes hatch density for target extent), `Angle` (`0–360°`), `Show Boundary` checkbox (`Boundary` mode only).
   - **Right-Hand Graphical Preview Pane:** Live vector preview of selected hatch pattern at configured angle/scale with **`[-]`** (zoom out) and **`[+]`** (zoom in) preview scale buttons.
   - Footer: `[OK]`, `[Cancel]`.
4. **`Dimension Settings` 2-Tab Dialog** *(opened automatically as Step 1 of `Linear`, `Angular`, `Radial`, `Diameter`, and `Ordinate`)*:
   - **Footer Buttons:** `[OK]`, `[Cancel]`, **`[Help]`**.
   - **Tab 1 (`Dimension`):**
     - `Drawing Properties`: `Layer` (`DRAWING`), `Color` swatch / `By layer`, `Line Type`, `Line Width`.
     - `Mode` radio group: `Single`, `Cumulative`, `Partitioned`.
     - `Line Direction` radio group: `Horizontal`, `Vertical`, `Aligned`, `Angle` (+ numeric angle `°` box).
     - `Extension` group box (`Offset`, `Above`, `Below`, `Stretch` checkbox, `Proximity Fixed` checkbox) — **3-tier precedence rule**:
       1. `Proximity Fixed` checked $\rightarrow$ locks dimension line at exact `Offset` from measured object (ignoring `Stretch`), extending witness lines `Above` and `Below` the dimension line.
       2. `Proximity Fixed` unchecked + `Stretch` checked $\rightarrow$ stretches witness lines from clicked dimension line to within `Offset` of object (ignoring `Below`).
       3. Both unchecked $\rightarrow$ ignores `Offset` and draws witness lines using `Above` and `Below` only.
     - `Arrow` group box: `Type` dropdown (`Arrow`, `Circle`, `Slash`, etc.), `Size`, `Angle`, `Flip` checkbox, `Flip Dist Left`, `Flip Dist Right`.
   - **Tab 2 (`Dimension Text`):**
     - `Tolerance` group box: `Type` dropdown with exact 4 options — **`None`**, **`Stacked`** (`57.19m` with stacked `+Upper / -Lower`), **`Fixed`** (`57.19m±Lower`), **`Limits`** (stacked max/min values) — plus `Lower` and `Upper` numeric boxes.
     - `Vector Settings` group box: `Char Space` (`20 %` default), `Slant Angle` (`-45°..45°`), `Mono Space` checkbox, `Fill Text` checkbox.
     - `Text Modifiers`: **`[ ] Prefix` checkbox** + prefix text box, **`[ ] Suffix` checkbox** + suffix text box, **`[ ] Overwrite` checkbox** + custom override string box, `Scale` numeric multiplier *(multiplies the displayed numeric measurement value, e.g., `106.14m` at `Scale = 3` displays `318.43m`)*.
     - `Placement`: `Centered` checkbox (when unchecked, cursor slides text interactively along dimension line before final click); `Location` radio pair — `(•) Inline` + **inline gap/offset numeric box** vs. `( ) Above line` + **above-line offset numeric box**; `Orientation` radio pair (`Horizontal` vs `Aligned`).
     - `Font`: `Font` dropdown (`*` / `TT` marks TrueType; **global single-font rule:** changing dimension `Font` updates the font of **all** dimensions across the project), `Height` (world units), `Aspect Ratio`, `Bold`/`Italic`/`Underline` checkboxes, `Line Spacing %`.
5. **`Leader / Datum Settings` Dialog** *(opened automatically as Step 1 of `Leader` and `Datum`)*:
   - `Drawing Properties` (`Layer`, `Color`, `Line Type`, `Line Width`), `Vector Settings` (`Char Space`, `Slant Angle`, `Mono Space`, `Fill Text`).
   - Multi-line `Text` edit box (`<Ctrl>+<Enter>` inserts line breaks).
   - **`Datum Dimension` 4-Radio Group:** **`(•) X and Y`** (two stacked lines `X <val>` / `Y <val>`), **`( ) X`**, **`( ) Y`**, **`( ) None`** *(when `None` is selected, `Datum` stamps the custom `Text` string instead of coordinates)*.
   - `Offset` (text gap from shoulder), `Shoulder` length, `Arrow` (`Type`, `Size`, `Angle`), `Font` settings, `[OK]`, `[Cancel]`, `[Help]`.
6. **`Symbol` Dialog & `Unload Symbols` Sub-Dialog (`Draw -> Symbol`):**
   - `Drawing Properties`: `Layer` (`DRAWING_SYMBOLS`), `Color` swatch / `By layer`, `Use Placement Color` checkbox.
   - `Symbol`: `Name` dropdown of loaded symbol definitions + **right-hand graphical vector preview pane** rendering the selected symbol; `[Load]` button (symbol file browser); `[Unload]` button (opens modal multi-select **`Unload Symbols` picker** listing unused loaded symbols — max 256 unloaded at once; symbols with $\ge 1$ placed canvas instance cannot be unloaded).
   - `Size & Angle`: `Width`, `Height`, `Orientation` (`0°` locked during initial placement; editable later via `Change` or `Rotate`), `Dynamically Size` checkbox, `Maintain Shape` checkbox.
   - Footer: `[OK]`, `[Cancel]`.
7. **`Text` Dialog (`Draw -> Text` / `Change`):**
   - `Drawing Properties`: `Layer` (`TEXT`), `Color` swatch / `By layer`, `Line Type`, `Line Width`.
   - `Vector Text Settings`: `Char Space` (`20 %`), `Slant Angle` (`0 °`), `Mono Space` checkbox, `Fill Text` checkbox.
   - Multi-line scrollable text editor + **`Keywords:`** full-width dropdown directly beneath (inserts `#KEYWORD#` plot-template / project tokens).
   - `Object Properties`: `Font` dropdown, `Height` (world units), `Orientation` (`0°` locked during initial placement; editable in `Change`), `Aspect Ratio` (`1`), `Justify` (`Left`, `Center`, `Right`), `Style` (`Bold`, `Italic`, `Underline`), `Line Spacing` (`150 %`).
   - **4 Footer Buttons:** `[OK]`, `[Cancel]`, **`[Load Text File]`**, **`[Paste]`**.
8. **`Plot Layout` Dialog (`Draw -> Plot Layout`):**
   - `Paper`: `Paper Size` dropdown, `Orientation` (`Portrait` / `Landscape`), **interactive graphical sheet & active-area preview diagram**, **4 separate `Margins` numeric boxes** (`Left`, `Right`, `Top`, `Bottom`; `0` = printer hardware minimum).
   - `Scale & Template`: `Print Scale` (`1 : X` metric or `1" = X ft` US) + `[Calculate]` button (computes scale from current viewport zoom), `Drawing Template` file dropdown.
   - `Options`: `Template Text` overflow radio group (`Word wrap`, `Truncate`, `Overwrite`), `Keep Fills` checkbox (retains white title-block/legend masking fills — must be unchecked when printing with `All Colors to Black` or `Direct Plot`).
   - Footer Buttons: `[Printer]`, `[Save As Defaults]`, `[OK]` *(immediately wipes `PLOT_TEMPLATE` layer and generates layout at scale)*, `[Cancel]`, `[Help]`.
9. **`Pipe Reduction Symbols` Dialog (`Draw -> Pipe Reductions`):**
   - **Exact Window Title:** `Pipe Reduction Symbols`
   - `Drawing Properties`: `Layer` (`ANNOTATIONS`), `Color` swatch / `By layer` radio pair.
   - `Symbol`: `Symbol Name` dropdown (default `PipeReduction`), `Symbol Size` (`5`), `Symbol Spacing` (default **`1`**, symbol-length multiplier from junction).
   - `Options` (all **4 checkboxes checked `[✓]` by default**): `Mainline items`, `Zone items`, `Include hydraulic items`, `Use pipe colours`.
   - Footer: `[OK]`, `[Cancel]`.
10. **`Contour` & `Spot Height` Dialogs (`Draw -> Contour`, `Spot Height`, `Tools -> Convert to Elevations`):**
    - `Drawing Properties`: `Layer` (`ELEVATIONS`), `Color` swatch / `By layer` (+ `Line Type`, `Line Width` on `Contour`).
    - `Elevation`: `Height` numeric elevation box + elevation unit suffix (remembers previous height).
    - Footer: `[OK]`, `[Cancel]`.
11. **Post-Placement Geometric `Change` Dialogs (`Modify -> Change`):**
    - `Rectangle` `Change`: `Drawing Properties` + `Origin (X, Y)`, `Width`, `Height`, `Orientation` (`°`).
    - `Wetted Radius` `Change` (when `Rotate Wetted Radii Independently` is enabled): `Drawing Properties` + `Center (X, Y)` (read-only), `Radius`, `Start Angle` (`°`), `Included Angle` (`°`).
    - `Line` / `Arc` / `Circle` / `Polyline` `Change`: `Drawing Properties` + geometric vertex/center/radius/angle fields.

---

## 4. Unified 14-Tab `Settings` Property Sheet & Companion Settings Dialogs

### 4.1 Unified `Settings` Dialog Chrome & Dual `[Restore Defaults]` Semantics
- **Tab Strip:** 3-row tab header containing 14 tabs:
  `Units` | `Irrigation Items` | `Irrigation - Design Specific` | `Design Details` | `Misc` | `Snap` | `Grid/Origin` | `Layers` | `Drawing` | `Mouse` | `Names` | `Company` | `Client` | `Labels`
- **Footer Button Bar (5 buttons across all 14 tabs):** `[Restore Defaults]`, `[Save As Defaults]`, `[OK]`, `[Cancel]`, `[Help]`.
  - **Dual `[Restore Defaults]` Rule:** On **project-scoped** tabs, `[Restore Defaults]` reloads the user's saved default values from local user configuration; on **system-scoped** tabs, `[Restore Defaults]` restores **hardwired factory defaults**.
  - **Per-Tab Button Enablement Exceptions:**
    - `Client` tab & `Design Details` tab: `[Save As Defaults]` is **disabled (greyed out)**; `[Restore Defaults]` is enabled.
    - `Company` tab: `[Save As Defaults]` is disabled until a field is modified, then enables to save global company/branch defaults.
    - `Units` tab: **BOTH `[Restore Defaults]` AND `[Save As Defaults]` are disabled (greyed out)** — unit resets use `[Metric]` and `[US]` inside `Reset To Defaults`, and active units persist globally on application exit.
    - `Irrigation Items`, `Drawing`, `Snap` tabs (system-scoped): `[Save As Defaults]` is disabled; changes persist globally on `[OK]`.

#### Tab-by-Tab Control Specification
1. **`Units` Tab:**
   - `Select Units` 2-column group box with **15 dropdowns** and exact `[Metric]` vs. `[US]` preset mappings:

     | Field Label | `[Metric]` Preset | `[US]` Preset | Additional Options |
     |---|---|---|---|
     | `Outlet Flow` | `L/h` *(or `L/min`)* | `US gph` | `L/s`, `US gpm`, `Imp gph`, `Imp gpm` |
     | `System/Zone Flow` *(spelled `Sytem/Zone Flow` in legacy UI)* | `L/min` *(or `m³/h`)* | `US gpm` | `L/s`, `L/h`, `Imp gpm` |
     | `Pressure` | `m` *(or `kPa`)* | `psi` | `bar`, `kg/cm²`, `atm`, `ft` |
     | `Volume` | `m³` *(or `L`)* | `US gal` | `Imp gal`, `ML` |
     | `Distance` | `m` | `ft` | `mm`, `cm`, `in`, `yd` |
     | `Elevation` | `m` | `ft` | `mm`, `in` |
     | `Angle` | `°` | `°` | `rad`, `grad` |
     | `Importing` | `m` | `ft` | `mm`, `in` *(no `cm` here; `cm` is in `DWG Settings`)* |
     | `Flow/Len` | `L/h/100m` | `US gpm/100ft` | `L/min/100m` |
     | `Velocity` | `m/s` | `ft/s` | — |
     | `Area` | `ha` *(or `m²`)* | `acres` | `ft²` |
     | `Diameter` | `mm` | `in` | `m`, `ft` |
     | `Depth` | `mm` *(or `m`)* | `in` | `ft` |
     | `Intensity` | `mm/h` | `in/h` | — |
     | `Paper` | `mm` | `in` | `cm` |

   - `Number Decimal Places`: Integer edit box (default `2`).
   - `Reset To Defaults` group box: `[Metric]` button and `[US]` button.
2. **`Irrigation Items` Tab *(System-scoped)*:**
   - `Autohead Spacing Limits (%)` group: `Min` (`40`), `Max` (`60`).
   - `Flow Check` group: `Enabled` checkbox (**default unchecked `[ ]`**) + `Max` fallback flow numeric box (**default `5000 m³/h` / `22014.2 US gpm`**).
   - `Contours` group: `Simplify Contours` checkbox (default checked `[✓]`), `Contour Simplification Tolerance` (`0.5 m` / `1.64042 ft`).
   - `Database Symbols Path` group: Folder path text box + `[...]` browse button; `Update Entities From Database` checkbox (default checked `[✓]`).
   - `Lines` style table (`Item` | `Color` radio+swatch | `By Layer` radio | `Line Type` | `Line Width`):
     - `Areas`: Color = cyan, Solid, Width `1`
     - `Wetted Radius`: Color / By Layer / **`(•) By Nozzle`** (3rd radio button below Color, selected by default), Solid, Width `1`
     - `Contours`: Color = orange, Solid, Width `1`
     - `Computer Sized`: Color = magenta, Solid, Width `1`
   - `Symbols` style table (`Item` | `Color` | `By Layer` | `Symbol Name` | `Symbol Size 1..10`):
     - `Spot Heights`: Color = orange, By Layer radio — **NO `Symbol Name` dropdown and NO `Symbol Size` dropdown** (`Spot Heights` always render as `+`).
     - `Water Supplies`: Color = magenta, `Water Supply`, Size `5` *(applies to newly placed items only)*.
     - `Junctions`: Color = black, `Junction`, Size `2` *(applies to newly placed items only)*.
     - `Perm Junctions`: Color = magenta, `Junction`, Size `3` *(applies to newly placed items only)*.
3. **`Irrigation - Design Specific` Tab *(Project-scoped)*:**
   - `Component Database` group: File path text box + `[...]` browse button.
   - `Spraylines` (Wetted Radii) group: `Create Wetted Radii` checkbox (default **checked `[✓]`**), `Create Sprayline Outlets` checkbox (default **unchecked `[ ]`**), `Rotate Wetted Radii Independently` checkbox (default **checked `[✓]`**).
   - `Lines` group: Default `Line Width` preview dropdowns (`<BY LAYER>` or `1..15`) for `Laterals` (`1`), `Mainline Pipes` (`3`), `Zone Pipes` (`2`), `Wires` (`1`), followed by static caption: `(Color and Line Type specified in component database)`.
4. **`Design Details` Tab *(Project-scoped; `[Save As Defaults]` disabled)*:**
   - `Headings` group box: `Site` (single-line), `Date` (single-line, auto-initialized on creation), **`Description` (multi-line text area)**, **`Notes / Comments` (multi-line text area — printed automatically at the start of every report)**.
   - `Miscellaneous` group box: `Rep name` (left) | `Rep code` (right); **`Job address` (multi-line text area spanning full width)**; bottom 2-column grid:
     - Left column: `Quote number`, `Acceptance date`, `Commencement date`, `Completion date`.
     - Right column: `Labour` (`0` + **`hrs`** suffix), `Mileage` (`0` + **`mile` / `km`** suffix), `Installation cost` (`0`, no unit suffix).
5. **`Misc` Tab:**
   - `Misc Company` group: `Signitary` *(Signatory)*, `Signitary title`, `Labor charge` (`0`), `Mileage charge` (`0`), `Tax rate` (`0`).
   - `Designer` group: `Designer` text box.
   - `Design Size` group: Radio buttons `(•) Small` ($\le 100\text{ m} / 330\text{ ft}$, `Base database symbol size = 1 m`), `( ) Medium` ($\le 500\text{ m} / 1640\text{ ft}$, `2 m`), `( ) Large` ($> 500\text{ m} / 1640\text{ ft}$, `5 m`); editable `Base database symbol size` numeric box + distance unit (`m`/`ft`); `[✓] Update database symbols` checkbox.
   - `Miscellaneous` group: `[ ] Debug Object Info`, `[ ] Hydraulic Object Info`, *(optional legacy `Cad Error Checking`)*, `Supplementary character set` dropdown (`Western`), `[✓] Automatic backup every` + `15` `minutes`, `Remove backup files older than` + `7` `days` (`1..365`), `Backup Folder` path + `[...]` browse button *(writes reserved `~<ProjectName>~Backup` files)*.
6. **`Snap` Tab & `[Running Snaps]` Sub-Dialog *(System-scoped)*:**
   - `Default Snap Mode` group: `(•) Connect` *(connects both hydraulic/electrical AND geometric drawing objects within snap tolerance)*, `( ) Place`, `( ) Snap To Grid`.
   - `Running Snaps` group: Centered `[Running Snaps]` button $\rightarrow$ opens modal **`Running Snaps` Dialog**:
     - `Type of Snap` group (2-column checkboxes): `End Pt`, `Object`, `Midpoint`, `Intersection` (left); `Perpendicular`, `Tangent`, `Center`, `Quadrant` (right); bottom row `[ ] Percentage:` + numeric box (`50.0` `%`, **disabled/greyed out whenever `Percentage:` is unchecked**).
     - `[ ] RN Snaps On` (left), `[ ] Show Aperture` (right — **remains visible around crosshairs even when `RN Snaps On` is unchecked**).
     - Preview group: `[ ] Show Preview` + `Color:` 256-color palette index dropdown (default **`10` bright green** — **temporarily recolors the snapped target entity on screen** when within snap range).
     - Footer buttons: `[Enable All Snaps]`, `[Cancel]`, `[OK]`.
   - `Tolerances` group box: `Snap Tolerance` (`2.0 mm` / `0.0787402 in`), `Min Tolerance` (`0.01 m` / `0.0328084 ft`), `Max Tolerance` (`150.0 m` / `492.126 ft`), `Cut Pipe Tolerance` (`2.0 mm` / `0.0787402 in`), `Cut Pipe Length Factor` (`0.005`), `Valve Connector Tolerance` (`0.10 m` / `0.328084 ft`).
7. **`Grid/Origin` Tab *(Project-scoped — 4 Group Boxes)*:**
   - `Grid Visibility` group: `[ ] Display grid` checkbox *(turning this off hides grid dots without disabling `Snap To Grid`)*.
   - `Grid Spacing` group: `X` (`10 m` / `32.8084 ft`), `Y` (`10 m` / `32.8084 ft`).
   - `Grid Origin` group: `X` (`0`), `Y` (`0`) *(supports `Ctrl+V` `"X Y"` pair paste)*.
   - `User Origin` group: `X` (`0`), `Y` (`0`) on left; `[ ] Enable user origin` checkbox on right.
8. **`Layers` Tab *(Project-scoped)*:**
   - `Current Layers` group: 2x2 dropdown grid — `Drawing` (`<DEFAULT>`), `Elevation` (`<DEFAULT>`), `Hydraulic` (`<DEFAULT>`), `Electrical` (`<DEFAULT>`).
   - **Icon-Header Layer Table:**
     - **7 Columns:** Data-indicator icon (grey = empty, green = has entities) | `Name` (blue = built-in, black = user) | **Eye icon** (`Show` checkbox; **`TEMPORARY` defaults unchecked**, all others checked) | **Printer icon** (`Print` checkbox; all default checked) | **Color-wheel icon** (color swatch dropdown: `ANNOTATIONS` dark grey, `TEMPORARY` light grey, `ELEVATIONS` orange, `IRRIGATION_AREAS` cyan, `PLOT_TEMPLATE` red, others black) | **Dashed-lines icon** (`0 (SOLID)` default) | **Line-width bars icon** (`1` default).
     - **Bottom Add/Delete Strip:** `[Layer Name Edit Box]` + **`[Add]`** button (green sheets + `+`) + **`[Delete]`** button (sheets + red `X`).
9. **`Drawing` Tab *(System-scoped)*:**
   - `Geometric Items` group: `Current Color` (`(•) [Black Swatch]` selected by default vs. `( ) By Layer`), `Current Line Type` (**solid line** selected by default, or `<BYLAYER>` / 50 patterns), `Current Line Width` (**`1`** selected by default, or `<BYLAYER>` / `0..15`). *(All colors use a 256-color indexed palette; see `REPORTS_TEMPLATES_AND_UI_APPENDICES.md`.)*
   - `Display` group (affecting **both screen redraw AND printing**): `[✓] Hatches` (unchecked = hidden), `[✓] Fills` (unchecked = hidden), `[✓] Line Types` (unchecked = renders & prints all lines as **`SOLID`**), `[✓] Line Widths` (unchecked = renders & prints all lines at width **`1`**).
   - `Cursor` group: `( ) Cross Hairs` vs. `(•) Small Cross` (default), `Color` swatch (default **black**); nested `Circular Cursor` group: `[ ] Display Circle`, `Radius` (`10 m` / `32.8084 ft` + active distance unit label).
   - `Ortho` group: `[ ] Ortho Mode`, `Angle` (`0 °`).
   - `Miscellaneous` group: `Rubberband color` (green), `Background color` (white — **never printed**), `Selection color` (green), `Zoom Factor` (`2`, range `(1, 10)`), folder path pickers (`[...]`) for `Drawing Symbols Path`, `Plot Layout Path`, `Designs Path`, and **`Reports Path`** *(changing `Reports Path` immediately rebuilds the `Reports -> Design / Costing Reports` submenu on `[OK]`)*.
10. **`Mouse` Tab:**
    - `Mouse` group box:
      - `Zoom`: Dropdown (`Mouse Wheel`), `[ ] Reverse`, `Factor` (`1.5`, range `(1, 10)`). *(Default unreversed: wheel forward = **Zoom Out**, wheel backward = **Zoom In**.)*
      - `Vertical Scroll`: Dropdown (`Shift + Mouse Wheel`), `[ ] Reverse`. *(Default: forward = **Up**, backward = **Down**.)*
      - `Horizontal Scroll`: Dropdown (`Control + Mouse Wheel`), `[ ] Reverse`. *(Default: forward = **Left**, backward = **Right**; duplicate wheel assignments across the 3 rows are rejected.)*
      - `[✓] Show Scroll Bars`, `[✓] Multiselect`.
11. **`Names` Tab *(Project-scoped)*:**
    - 3 stacked group boxes (`Zones`, `Water Supplies`, `Areas`):
      - `Zones`: `Zone name` = **`Zone no. ~~~`**, `Number from` = `1`
      - `Water Supplies`: `Supply name` = **`Supply no. ~~~`**, `Number from` = `1`
      - `Areas`: `Area name` = **`Area no. ~~~`**, `Number from` = `1`
    - Bottom static caption: **`Use ~ for automatic numbering (^ for sub-numbering)`** *(each `~` pads digits, e.g., `~~~` $\rightarrow$ `001` or `1`; deleting an entity does **not** decrement or reuse monotonic counters unless `Number from` is manually reset)*.
12. **`Company` Tab:**
    - **`Company` Group Box:** `Short Name`, `Formal Name`, `Legal Name`, `Address` (multi-line), `Phone` (left) | `Fax` (right).
    - **`Branch` Group Box:** `Name`, `Code`, `City`, `Phone` (left) | `Fax` (right), **`After Hours`** (left), `Contact` (full width).
13. **`Client` Tab *(`[Save As Defaults]` disabled)*:**
    - **`Client` Group Box:** `Name`, `Short Name`, `Address` (multi-line), `Home Phone` (left) | `Work Phone` (right), `Fax` (left) | `Code` (right, max 3 chars).
14. **`Labels` Tab, `<Category> Label` (`[Text]`) Sub-Dialog & `[Background]` Sub-Dialog:**
    - **Per-Category Rows** (all in-scope checkboxes default **unchecked `[ ]`**):
      - Linear categories (default `Position` = **`IN LINE`**): `Zone Pipes`, `Mainline Pipes`, `Contour Lines`, `Wires`, **`Tapes`** *(Milestone 13)*, `Spraylines` *(legacy)*, *(plus excluded `Irri. Blocks`)*.
      - Point categories (default `Position` = **`BELOW`**, also offering `ABOVE`, `LEFT`, `RIGHT`): `Control Valves`, `Outlets`, `Junctions`, `Spot Heights`, `Misc. Hydraulic`, `Electrical`.
      - Columns per row: `[ ] Enable` | `[Text]` button | `[Background]` button | `Layer` dropdown (`<DEFAULT>`) | `Position` dropdown.
    - **`Label Options` Group Box:** `[✓] Combine Pipe Labels` + `Angle tolerance (°)` (`5`) *(note: hydraulic keywords display `****` when combined!)*, `[✓] Check Label Length` + `Length allowance` (`0.9` — evaluated against longest single segment on multi-segment items), *(excluded `[ ] Crop width 3 ft`)*, `Move tolerance` (`0.01 m` / `0.03 ft`).
    - **`<Category> Label` Sub-Dialog (opened by `[Text]`, e.g., `Control Valve Label`):**
      - `Drawing Properties` (top-left): `Layer` (disabled), `Color` (`(•) [Swatch]` vs `( ) By layer`), `Line Type` (disabled), `Line Width` (disabled).
      - `Vector Text Settings` (top-right): `Char Space` (`20 %`), `Slant Angle` (`0 °`, `-45°..45°`), `[ ] Mono Space`, `[ ] Fill Text`.
      - Multi-line template edit box (rendered over configured `[Background]` fill color) + **`Keywords:`** full-width dropdown (`<KEYWORD> - <Description>`, including `ACTFLOW - Actual design flow`; supports rounding syntax `#KEYWORD;0.1#`).
      - `Object Properties` (bottom): `Font` dropdown (`Arial`), `Height` (`1 m` world units), `Orientation` (`0 °`), `Aspect Ratio` (`1`), `Justify` radios (`Left`, **`(•) Center`**, `Right`), `Style` checkboxes (`Bold`, `Italic`, `Underline`), `Line Spacing` (`150 %`).
      - **4 Footer Buttons:** `[OK]`, `[Cancel]`, **`[Load Text File]`**, **`[Paste]`**.
    - **`[Background]` Sub-Dialog:** Independent **background fill enable/disable checkbox**, fill `Color` swatch, **border enable/disable checkbox**, border `Color` swatch, border `Line Width`.

### 4.2 `Import/Export Settings` 5-Tab Dialog (`Settings -> Import/Export Settings`)
Contains **5 distinct tabs**: `DWG Settings` | `DWG Font Import` | `DWG Font Export` | `Color Import` | `Color Export`
1. **Tab 1 — `DWG Settings` (Two Side-by-Side Outer Group Boxes):**
   - **Left Group Box (`Import Settings`):**
     - `Base Import Unit:` 5 radio buttons — `Inch`, `Feet`, `Millimeter`, **`Centimeter`**, `(•) Meter`.
     - `XRef conversion:` 2 radio buttons — `( ) Keep as DWG`, `(•) Convert to native CAD`.
     - `Symbol Conversion:` 2 radio buttons — **`(•) Scale Placement`**, **`( ) Scale Symbol`**.
     - `[✓] Ignore font map (keep CAD font names)` checkbox.
     - `Default Import Font:` font dropdown (`Arial`).
     - **`[ ] Import DWG Layout/Paper Space`** checkbox.
   - **Right Group Box (`Export Settings`):**
     - `Base Export Unit:` **independent** 5 radio buttons (`Inch`, `Feet`, `Millimeter`, `Centimeter`, `Meter`).
     - `Export to CAD version:` dropdown listing **7 versions** (`R12`, `R13`, `R14`, `R2000/2002`, `R2004/2006`, `R2007/2009`, `R2010/2012`).
     - Separate Export `[✓] Ignore font map` checkbox.
     - `Default Export Font:` font dropdown.
2. **Tab 2 — `DWG Font Import` (`Import CAD Font Mapping` Group Box):**
   - **3 List Boxes:** Source CAD font list (left) $\rightarrow$ Application font list (middle, showing TrueType `TT` / Vector icons) $\rightarrow$ **`[-->]`** (add mapping) & **`[<--]`** (remove mapping) buttons $\rightarrow$ `Map:` paired list (right, e.g., `TXT-->Arial`; 1-to-1 source constraint).
   - **Custom Source Font Controls (below left list):** Font-name text box + **`[Remove]`** + **`[Add]`** buttons.
3. **Tab 3 — `DWG Font Export` (`Export CAD Font Mapping` Group Box):**
   - **3 List Boxes:** Application font list (left) $\rightarrow$ Target CAD font list (middle) $\rightarrow$ `[-->]` & `[<--]` $\rightarrow$ `Map:` paired list (right, e.g., `Arial-->TXT`), plus custom target font text box + `[Remove]` + `[Add]` below the target font list.
4. **Tab 4 — `Color Import`:**
   - Top: `(•) Use Default Mapping` vs. `( ) Use Custom Map` radios + `Map:` preset dropdown (`Default`, `One to One`, `CAD Windows`).
   - `Map Options` **4-column** scrollable grid (`0..255`): `DWG Color:` | `App Color:` (swatch + name) | `Edit Color:` | `Linewidth:`.
   - Bottom checkboxes inside `Map Options`: **`[ ] Use linewidth mapping`** and **`[ ] Import DWG to a single color:`** + color index box (`0`) + live swatch.
   - Footer buttons: **`[Delete Map]`, `[Save Map]`, `[New Map]`, `[Cancel]`, `[OK]`** *(plus `[Reset]` for restoring map defaults)*.
5. **Tab 5 — `Color Export`:**
   - Top: `(•) Use Default Mapping` vs. `( ) Use Custom Map` radios + `Map:` dropdown *(preserving catalog symbol colors on `DXF`/`DWG` export requires `Use Custom Map` $\rightarrow$ `CAD Windows`)*.
   - `Map Options` **3-column** scrollable grid (`0..255`): `App Color:` (colored index bars) | `DWG Color:` | `App Linewidth:` (`0.0`).
   - Bottom **radio pair** inside `Map Options`: **`(•) Use color to color conversion only`** vs. **`( ) Use linewidth to color conversion only`**.
   - Footer buttons: `[Delete Map]`, `[Save Map]`, `[New Map]`, `[Cancel]`, `[OK]`.

### 4.3 `Toolbar Customize`, Navigation, Snap & Optional `Digitizer` Sub-Dialogs
1. **`Customize` 2-Tab Dialog (`View -> Toolbars` / Toolbar Right-Click):**
   - **Tab 1 (`Toolbars`):** Checklist of all built-in + custom toolbars, `[Reset]`, `[Reset All]`, `[New...]` (prompts for `Toolbar name`), `[Rename...]`, `[Delete]`; style checkboxes `[✓] Show ToolTips`, `[✓] Cool Look`, `[ ] Large Buttons`; `[Close]`.
   - **Tab 2 (`Commands`):** Left `Categories` list (`File`, `Electric`, `Hydraulic`, `Tool`, `Design`, `Dimension`, `Snap`, `Zoom`, `Select`, `Modify`, `Drawing`) + right `Buttons` icon grid / command list (drag-and-drop buttons onto or off any visible toolbar).
2. **`Goto Coordinates` Dialog (`View -> Goto Coords` / `Ctrl+G`):** `X` numeric box, `Y` numeric box (remembers last coordinates; supports `Ctrl+V` `"X Y"` pair paste), `[OK]`, `[Cancel]`.
3. **`Percent` One-Shot Snap Dialog (`Right-click -> Snaps -> Percent`):** `Percent` numeric edit box (`0–100`% interior; `<0` or `>100`% exterior line extension), `[OK]`, `[Cancel]`.
4. **`Show Layer` Picker Dialog (`Right-click -> Layers -> Show Layer` / `Ctrl+Shift+L`):** List of currently hidden (`Show = false`) layers to re-enable, `[OK]`, `[Cancel]`.
5. **Optional Legacy `Digitizer` Dialogs (`Settings -> Digitizer` — `[OPTIONAL LEGACY]`):**
   - `Scale` Dialog: Single `Scale` ratio numeric box (`field distance / paper distance`, e.g., `200` for `1:200` or `15` for `1"=15'`), `[OK]`, `[Cancel]`.
   - `Reference` Dialog (opened after clicking 2 puck points on paper plan): `X1`, `Y1`, `X2`, `Y2` world coordinate boxes + `Scale` box, `[OK]`, `[Cancel]` *(rejects identical points; pops up `[Yes]/[No]` confirmation if calculated scale vs. entered `Scale` differs by $> 5\%$, using entered `Scale` on `[Yes]`)*.

---

## 5. Selection, Batch Modification, Transform, Legend & User Tools Dialogs

1. **`Selection Filter` Dialog (`Modify -> Selection Filter`):**
   - **`Drawing Properties` Group Box:** `Layer` dropdown (`<ALL>`), **`Color` radio pair** — `( ) [Color Swatch]` vs. **`(•) All`** *(NOT a dropdown)*, `Line type` dropdown (`<ALL>`), `Line width` dropdown (`<ALL>`).
   - **`Filter Properties` Group Box:** `Type` entity-class dropdown (`<ALL>`), `Group` dropdown (`<ALL>`, `Drawing`, `Hydraulic`, `Electrical`), `[✓] Filter` active checkbox.
   - **3 Footer Buttons:** **`[OK]`, `[Cancel]`, `[Reset]`**.
2. **`Match / Change` Dialog (`Modify -> Change Type` & 2-column `Delete <Type>` for `Modify -> Delete Type`):**
   - **Window Title:** `<EntityType>` (e.g., `Sprayline`, `Control Valve`) or `Delete <EntityType>` (e.g., `Delete Pipe`).
   - **3-Column Checkbox Grid:** `Field` | `Match` | `Change` (`Field` | `Match` on `Delete <Type>`).
   - **Dynamic Rows & Per-Cell Lock/Shading Rules:**
     - `Type`: `Match` **locked checked `[✓]` (shaded grey)**; `Change` cell blank/disabled.
     - Common/entity rows: `Layer`, `Color`, `Line Type`, `Line Width`, `Pipe`, `Computer Sized`, **`Depth`**, **`Zone Name`**, `Sprinkler`, `Nozzle`, `Pressure`, **`Flow`** (`Match` **disabled/shaded grey**, `Change` enabled), **`Symbol`** (both `Match` and `Change` shaded grey on non-Demand-Point sprinklers), `Arc`, `Radius`, `Riser`, `Orientation`, `Spacing`, `Offset`, **`All Fittings`** (`Change` disabled/shaded unless `[Show Fittings]` was edited), **`Exact Errors`** (`Change` disabled/shaded), `Object Scope`, **`User Attributes`**.
   - **Below Grid (when fittings/bends apply):** `Bend Angle Range` `[min]` `[max]` `°`.
   - **Footer Buttons:** `[Cancel]`, `[OK]`.
3. **`Copy` Dialogs (all 4 modal dialogs titled literally `Copy`):**
   - `Linear` (`Modify -> Copy -> Linear`): `Number of copies` (`1`), `[OK]`, `[Cancel]`.
   - `Radial` (`Modify -> Copy -> Radial`): `Number of copies` (`4`), `Span angle` (`360` `°`), `[OK]`, `[Cancel]`.
   - `Array` (`Modify -> Copy -> Array`): `Number of copies` (`10` — additional columns, yielding `Copies + 1` total columns), `Number of rows` (`6` — total rows including row 1), `[OK]`, `[Cancel]`.
   - `Offset` (`Modify -> Copy -> Offset`): `Number of copies` (**disabled/greyed out `1`**), `Offset Distance` (`50 ft` / `10 m`), **`[✓] Fixed Offset`** checkbox, `[OK]`, `[Cancel]`.
4. **`Resize` Dialog (`Modify -> Resize`):**
   - `Scale`: Numeric multiplier edit box (default `1.5`).
   - **`Reference Point` 3-Radio Group Box:** **`(•) Center`** (default — bounding center of selection), **`( ) Bottom Left Corner`**, **`( ) Specify Coordinates`** (enables `X` and `Y` coordinate edit boxes).
   - Footer Buttons: `[OK]`, `[Cancel]`.
5. **`Scale` Dialog (`Modify -> Scale Image` / `Right-click -> Modify -> Adjust Image`):**
   - **Window Title:** `Scale`
   - `Marked length:` Read-only/shaded numeric box + distance unit (world distance measured between the 2 clicked reference points).
   - `Scaled length:` Editable numeric box + distance unit (known true world distance, initialized to `Marked length`).
   - `Scale:` Read-only/shaded live ratio `Scaled length / Marked length` (initialized to `1.0000`).
   - Footer Buttons: `[OK]`, `[Cancel]`.
6. **`Create Symbol` Dialog (`Tools -> Create Symbol`):** `Name` ($\le 32$ chars), `Symbol Type` radios (`Drawing` vs `Database` [`100 x 100 in` normalized coordinate frame]), folder path + `[Browse]`, `[ ] Replace Original with Symbol` *(blocked with warning if selection includes hydraulic items)*, `[OK]`, `[Cancel]`.
7. **`Outlet Connector` Dialog (`Tools -> Connect Outlets`):**
   - **Exact Window Title:** `Outlet Connector`
   - `[✓] Match nearest pipe` checkbox (default checked).
   - `Maximum length of connecting pipe`: Numeric box + distance unit (**default `500 m` / `1640.42 ft`**).
   - *Enabled when `Match nearest pipe` is unchecked:*
     - `Drawing Properties`: `Layer` (`<DEFAULT>`), `Line width` (`2`).
     - `Pipe Properties`: `Item` (`Computer Selected`), `[✓] Computer Sized`, **`[ ] Permanent Junctions`**, **`Depth`** (`0` + depth unit).
   - Footer Buttons: `[OK]`, `[Cancel]`.
8. **`Object Information` Dialog (`Tools -> Object Info` / `Right-click -> Object Info`):**
   - Read-only multi-line property & vertex table (`UID`, `Handle`, `Type`, `Layer`, `Color`, `Line Type`, `Line Width`, `P1/P2...` coordinates, lengths/areas, connection UIDs, and—when `Hydraulic Object Info` is enabled after `Design`—start/end pressure, dynamic headloss, elevation change, inflow, outflow, velocity).
   - Footer Buttons: **`[Copy]`** (copies formatted text to clipboard), **`[Close]`**.
9. **`Legend` Dialog (`Plot Template -> Make Legend`):**
   - **Window Title:** `Legend`
   - `Type`: Dropdown (`Pipe` [default], `Symbol`, `Combined`).
   - `Order`: Integer box (default `1`; controls overflow sequence `1 -> 2 -> ...` across multiple legend frames of the same `Type`).
   - `Between Line Spacing`: Percentage numeric box + `%` (default `50 %`).
   - Footer Buttons: `[OK]`, `[Cancel]`.
10. **`Customize` Dialog (`User Tools -> Customize...`):**
    - **Exact Window Title:** `Customize`
    - Left/Top: `Menu Contents` list box.
    - Right-Side Vertical Button Column: **`[OK]`, `[Cancel]`, `[Help]`**, spacer, **`[Add]`, `[Remove]`, `[Move Up]`, `[Move Down]`**.
    - Bottom Fields: `Menu Text:`, `Command:` + **`[...]`** file browse button, `Arguments:`, `Initial Directory:` + **`[...]`** folder browse button.

---

## 6. Design, Fitting & Report Configuration Dialogs

### 6.1 `Design Parameters` 3-Tab Dialog (`Design -> Design Parameters`)
Footer buttons: `[Restore Defaults]`, `[Save As Defaults]`, `[OK]`, `[Cancel]`, `[Help]`.
- **Tab 1 (`Hydraulic Parameters`):**
  - `Maximum zone velocity`: Numeric box + velocity unit (default `2.0 m/s` / `6.56 ft/s`).
  - `Maximum mainline velocity`: Numeric box + velocity unit (default `1.5 m/s` / `4.92 ft/s`).
- **Tab 2 (`Economic Parameters`):**
  - `Costs` group box:
    - `Default pricing type`: Dropdown (`Wholesale`, `Retail` [default], `Multiplier`).
    - `Margin or discount (%)`: Numeric box (default `0`; added as `+margin %` when `Wholesale`, subtracted as `-discount %` when `Retail` or `Multiplier`).
- **Tab 3 (`Analysis Parameters`):**
  - `Iterations` group: `Max. for Velocity` integer box (default `1000`).
  - `Miscellaneous` group: `Info delay time` integer box + `ms` (`2500` default; `0` suppresses transient info/warning popups during `Design` while still logging them to `View Errors`).
  - `Convergence Ratios` group: `Mainline analysis factor` (`0.001` default).
  - `D.E.M. Options` group: `(•) Standard DEM Method` radio (selected; grid spans contours extent), `D.E.M. Grid size` (`0` auto or `100`), `Max. contours for interpolation` (`20` recommended default, range `10–100`).

### 6.2 `Zone Run Times` Modal Dialog (`Design -> Design`)
- Header text: `Run Times (hours:mins)` — *"Run times calculated automatically using irrigation areas otherwise enter times manually."*
- 3-column grid: `[Row # 1..N]` (read-only) | `Zone Name` (read-only) | `On` (editable `H : M` duration cell, initialized from `Irrigation Area` calculation or `0 : 0`).
- Footer buttons: `[OK]` (proceeds into pipe sizing & hydraulic analysis), `[Cancel]` (aborts `Design`).

### 6.3 `Pipe Fitting Matching Table` Dialog (`Design -> Pipe Fitting Matching Table`)
- **9-Column Grid (Row-Selector + 8 Data Columns):**
  1. Left numbered row-selector margin (`1..N`)
  2. `Pipe Type` ($\le 4$ chars)
  3. `Connection Gender` (**in-cell stacked radio buttons: `(•) Male` / `( ) Female`**)
  4. `Connection Type` (1 char, e.g., `S`, `T`, `R`, `C`)
  5. `Fitting Type` ($\le 4$ chars; may be blank when direct pipe-to-pipe joints require no separate catalog fitting code)
  6. `Max. Angle (°)` (numeric, `0.000–90.000`)
  7. `Extra Allow. (%)` (numeric percentage)
  8. `Rounding (<dist_unit>)` (e.g., `Rounding (m)` / `Rounding (ft)`)
  9. `Roll/Len (<dist_unit>)` (e.g., `Roll/Len (m)` / `Roll/Len (ft)` — **validation warning** emitted if `Roll/Len > 0` is not an integer multiple of `Rounding`)
- **Built-In Default Rows:**
  - `1`: `ALU` | `Male` | `S` | `ALUM` | `10.000` | `0` | `1.0 m` (`3.2808 ft`) | `0.0`
  - `2`: `DL1` | `Female` | `S` | `DL1` | `90.000` | `0` | `1.0 m` (`3.2808 ft`) | `0.0`
  - `3`: `DLN` | `Female` | `S` | `LDP` | `90.000` | `0` | `1.0 m` (`3.2808 ft`) | `0.0`
  - `4`: `FCP` | `Male` | `S` | *(blank)* | `0.0` | `0` | `1.0 m` (`3.2808 ft`) | `0.0`
  - `5`: `HDP` | `Male` | `S` | `LLDP` | `20.000` | `0` | `1.0 m` (`3.2808 ft`) | `0.0`
- **Footer Buttons (4 buttons only):** `[Insert]`, `[Remove]`, `[OK]`, `[Cancel]`.

### 6.4 `Reports` Configuration Dialogs
1. **`Reports Settings` Dialog (`Reports -> Report Settings`):**
   - `Text Reports` group box: `Printer page length` (integer lines/page, **default `58`**), `Reports border type` dropdown (**default `IBM`**).
   - `Min / Max Pressure Indicators` group box:
     - `Min pressure`: **`[✓]`** (default checked) | `[Text]` | `[Background]` | `Layer` (`<DEFAULT>`) | `Position` (**`RIGHT`** default).
     - `Max pressure`: **`[✓]`** (default checked) | `[Text]` | `[Background]` | `Layer` (`<DEFAULT>`) | `Position` (**`RIGHT`** default).
     - `Symbol size`: **Dropdown combo box `1..10`** (**default `6`**).
   - **4 Footer Buttons:** **`[OK]`, `[Cancel]`, `[Restore Defaults]`, `[Save Defaults]`**.
2. **`Show Flow` Result Dialog (`Reports -> Show Flow`):** Read-only fields for `Area`, `Outlets`, `Flow`, `Precipitation rate`, plus `[Copy]` and `[Close]` buttons.
3. **`Supplier Code Multipliers` Dialog (`Reports -> Supplier Code Multipliers`):**
   - Top row (`Multipliers Enabled`): **`[✓] A` (locked checked/disabled)**, `[ ] B`, `[ ] C`, `[ ] D`.
   - Grid (left numbered row-selector `1..260` + 7 data columns): `Description` | `Supplier Code` (4 chars) | `Base Price` (**in-cell stacked radio buttons `( ) Wholesale` / `(•) Retail`**, default `Retail`) | `Multiplier A` (`1`) | `Multiplier B` (`1`) | `Multiplier C` (`1`) | `Multiplier D` (`1`) (`0.0001–9.9999`).
   - Footer Buttons: `[Insert]`, `[Remove]`, `[OK]`, `[Cancel]`.
4. **`Select Items to Report` Dialog (`Reports -> Costing Reports Options`):**
   - **Exact Window Title:** `Select Items to Report`
   - **Exact 10 Checkboxes (all checked `[✓]` by default):**
     1. `Pipes`
     2. `Sprinklers` *(independent of Nozzles)*
     3. `Nozzles` *(independent of Sprinklers)*
     4. `Control Valves, Misc. Hydraulic` *(combined checkbox covering Valves, Pumps, and Other Hydraulics)*
     5. `Outlet Connectors`
     6. `Fittings`
     7. `Electrical Items`
     8. `Miscellaneous Items`
     9. **`Fittings Selection Errors`** *(toggles unsolved junction error listings in BOM/Costing reports)*
     10. `Exploded Assemblies` *(expands constituent items of `Usage = X` assemblies)*
   - **Footer Buttons:** `[OK]`, `[Cancel]`.

---

## 7. File Import, Export, PDF, Image & Print Dialogs

1. **`SHP Import Options`, `CSV Import Options` & `Contour Layer Selection` Dialogs:**
   - **`SHP Import Options` Dialog:**
     - `SHP File Info` read-only 6-row summary (`Shape Type`, `Number of Entities`, `Min X / Min Y`, `Max X / Max Y`, `Min Z / Max Z`, `Projection`).
     - 4-column attribute table (`[ ]` checkbox | `FIELDNAME` | `TYPE` | `LEN` | `DP`) — checked fields import as stacked text labels.
     - `[ ] Import text only` checkbox, `Layer field name:` text box (or `Elevation field` dropdown in `Import Contours`), **`[ ] UTM WGS84 Projection`** checkbox (converts decimal Lat/Lon degrees to meters), `[OK]`, `[Cancel]`.
   - **`CSV Import Options` Dialog:**
     - `Field order:` dropdown offering **9 exact column layouts**:
       1. `X, Y, Z`
       2. `Y, X, Z` *(Northing, Easting, Elevation)*
       3. `ID, X, Y, Z`
       4. `ID, Y, X, Z`
       5. `X, Y, Z, Description`
       6. `Y, X, Z, Description`
       7. `ID, X, Y, Z, Description`
       8. `ID, Y, X, Z, Description`
       9. `X, Y` *(2D plan points/polylines)*
     - `Delimiter` selector (`Comma`, `Tab`, `Space`), `[ ] Import as polylines` checkbox (chains sequential rows sharing `ID`; mandatory for contour lines), `[ ] First row contains column headers`, `[OK]`, `[Cancel]`.
   - **`Contour Layer Selection` Dialog (`File -> Import Contours` on `DXF`):** Multi-select checklist of source CAD layers (max **256** selected at once), `[Select All]`, `[Clear All]`, `[OK]`, `[Cancel]`.
2. **Image Import & Modification Dialogs (3 Distinct Dialogs):**
   - **Extended `Select Image file` Browser (`File -> Import Image`):** Standard file browser (`BMP, JPEG, TIFF, WMF, PCX, PNG`) extended with `Recent folders` dropdown, right-side **`Preview of image`** thumbnail box, `[✓] Show Preview` checkbox, `[ ] Save Current Path` checkbox, and **`[Settings]`** button.
   - **Pre-Import `Image Settings` Dialog (via `[Settings]`):** `[ ] Embed Image`, `[✓] Lock Aspect Ratio`, **`[ ] Show Image as Grayscale`**, `[OK]`, `[Cancel]`, **`[Help]`**.
   - **Post-Placement `Change Image` Dialog (`Modify -> Change` on placed image):**
     - `Drawing Properties` (`Layer`, `Color`, `Line Type`, `Line Width`).
     - `Image`: `Path` text box + **`[...]`** relink button, `[ ] Embed Image`, `[ ] Use relative path` *(blocked on unsaved `Untitled` project)*, `Width` & `Height` boxes, `[✓] Lock Aspect Ratio`, `Rotation` (`°`), `[ ] Flip Horizontal`, `[ ] Flip Vertical`, **`[ ] Grayscale`**, `[✓] Display Border` *(locked checked whenever `Display Image` is unchecked)*, `[✓] Display Image`, `[OK]`, `[Cancel]`.
3. **`PDF Export` Dialog (+ `[Margins...]`, `[Properties...]`, `[Security...]` Sub-Dialogs):**
   - **Exact Window Title:** `PDF Export`
   - Controls: `Page Size` dropdown + `[Edit...]` (`Custom Paper Sizes` sub-dialog), **`[Margins...]`** button (`Left`, `Right`, `Top`, `Bottom`), `[✓] Use Compression`, `OLE Resolution` (DPI), `Font Embedding` (`ALL` / `None`), `Presets` dropdown (`[Add]`, `[Modify]`, `[Delete]`), `Print Scale` + **`[Select a Scale...]`**, Mode radios (`Fit to Paper`, `Current View`, `Scale`), `Units` (`English` / `Metric`), `Portrait` / `Landscape`, **interactive right-hand page preview pane** (draggable origin when `Always Center on Page` is unchecked), `[ ] Selection Only`, `[ ] All Colors to Black`, `[✓] Always Center on Page`, `[✓] Open PDF File on Save`, `[ ] LW 0 Has Width`, `Base Line Width`, `[Center]`, `[Properties...]`, `[Security...]`, **`[Save PDF]`**, `[Cancel]`.
   - `[Properties...]`: `Title`, `Subject`, `Author`, `Keywords`, `[ ] Use Watermark`, `Watermark Text` ($\le 63$ chars), `Text Density %` slider.
   - `[Security...]`: `[ ] Password required to open`, `Document Open Password`, `Permissions Password`, `[ ] No Printing Allowed`, `[ ] No editing/annotation allowed`, `[ ] No copying to clipboard allowed`.
4. **Unified `Image Export` Dialog (`File -> Export Image File`):**
   - **Exact Window Title:** `Image Export`
   - **`Image Type` Dropdown:** `BMP`, `JPEG`, `TIFF`, `PNG`, `EMF`, `WMF`.
   - Dimensions & Quality: `Width` & `Height` + unit (`pixels`, `in`, `mm`, `cm`), `Resolution` (DPI), `Image Mode` (color depth / grayscale), `Compression` level.
   - Scale & Framing: `Output Scale`, `Origin (X, Y)`, Mode radios (`Fit to Paper`, `Current View`, `Scale`), `Presets`, **interactive live preview pane**, `[Center]`, **`[Save Image]`**, `[Cancel]`.
5. **`Print` Dialog (+ `[Margins...]`, `[Select a Scale...]`, `[File Stamp]` & Companion Print Dialogs):**
   - **`Print` Dialog (`File -> Print...`):** `Printer` dropdown + **`[Printer Properties]`**, **`[Margins...]`** (`Left/Right/Top/Bottom` + `[Printer Default]`), read-only **`Printable Area`** dimension readout, `Paper Size` + `[Edit...]` (`Custom Paper Sizes`), `Paper Unit`, `Presets`, `Print Scale` + **`[Select a Scale...]`** (preset standard architectural/engineering & metric ratios), `Origin (X, Y)`, Mode radios (`Fit to Paper`, `Current View`, `Scale`), `Portrait`/`Landscape`, `Copies`, `Rotation Angle` (`0°`, `90°`, `180°`, `270°`, custom), **interactive draggable Print Preview pane**, `[ ] Selection Only`, `[ ] All Colors to Black`, `[✓] Always Center on Page`, `[ ] Print to File`, `[ ] Line Width 0 has Width`, `Base Line Width`, `[Center]`, `[File Stamp]`, `[Print]`, `[Cancel]`.
   - **`Print Stamping` (`[File Stamp]`) Sub-Dialog:** `[ ] Add Stamp`, Font & Point Size picker, **Date Format radio buttons** (`MM/DD/YY`, `DD/MM/YY`, `YY/MM/DD`, `None`), **Corner Location 4-radio group** (`Top Left`, `Top Right`, `Bottom Left`, `Bottom Right`), `[ ] Use Watermark`, `Watermark Text`, `Density %` slider, `[OK]`, `[Cancel]`.
   - **`Print Setup` (`File -> Reports Print Setup...`):** Standard printer, paper size, source tray, and orientation dialog dedicated exclusively to the Report Viewer.
   - **Optional Legacy `Direct Plot` 4-Tab Dialog (`File -> Direct Plot` — `[OPTIONAL LEGACY]`):** Tabs for `Plotter` (COM/LPT port, baud/handshake), `Page` (sheet dimensions, scale, origin), `Pen Map` (color-to-carousel pen number & speed), and `Language` (`HP-GL`, `HP-GL/2`, `DM/PL`).

---

## 8. Component Catalog Editor Modal Dialogs

### 8.1 Add / Edit Component Dialogs (`Component -> Add Item` / `Edit Item` — All 18 Tabs)
Common structure and exact per-tab variations across the 18 catalog component dialogs:
- **Header Fields (all 18 tabs):** Read-only `<Group> Number`, `<Group> Description` [max 40 chars], `Warehouse Code` [max 32 chars], `Supplier Cost Code` [4-char dropdown], `Wholesale Price` & `Retail Price` *(labeled with **`per meter` / `per foot`** unit suffix on `Pipes`, `Tapes`, and `Wires`; disabled/auto-summed on Assemblies)*.
- **`Usage` Field:**
  - Present on **17 tabs** — **COMPLETELY ABSENT on `Edit Nozzle`** (nozzles have no independent `Usage`; availability is governed by parent `Outlet` links).
  - Static inline hint text beside `Usage`: `L, Z, M` (`Lateral / Zone / Mainline / Flushing` on `Pipes`), `L` (`Lateral` on `Tapes`), `Y = selectable` on standard component tabs.
  - On **Assemblies**, `Usage` accepts **`Y`** (enabled; exploded into individual constituent components in all BOM/Costing reports), **`A`** (enabled; listed as a single assembly line item without constituent breakdown), **`X`** (enabled; listed as a single assembly line item in the main report body **plus** a constituent breakdown table at the end of the report when `Select Items to Report -> Exploded Assemblies` is checked), or **`N`/blank** (disabled).
- **`Label` Field (max **12 characters**) & `Plotting` Block Presence:**
  - **ABSENT on 6 tabs:** `Lateral Take Offs`, `Couplers`, `Elbows / Bends`, `Tees`, `Crosses`, and `Miscellaneous` have **neither** a `Label` field **nor** any `Plotting` controls.
  - **Line `Plotting` Block (`Pipes`, `Tapes`, `Wires`):** `Label` (max 12 chars), `Plotting Color` 256-color swatch picker, `Plotting Line Type` dropdown (51 styles).
  - **Symbol `Plotting` Block (`Valves`, `Other Hydraulics`, `Pumps`, `Outlets`, `Nozzles`, `Outlet Connections`, `Controllers`, `Lights`, `Other Electrics`):** `Label` (max 12 chars; absent on `Nozzles`), `Plotting Symbol` dropdown + `[Browse]`, **`Symbol Size` numeric text box** (`0..10`), and `[ ] Use symbol color(s)` checkbox (**disabled/greyed out on `Outlets`, `Nozzles` [`Plotting Symbol = Blank`, `Symbol Size = 0`], and `Outlet Connections`**; enabled on `Valves`, `Other Hydraulics`, `Pumps`, `Controllers`, `Lights`, `Other Electrics`).
- **Connection Type Triplet Control Widget (all hydraulic connection ports):**
  - Labeled **`Inlet Connection Type` / `Outlet Connection Type`** (or **`Major Connection Type` / `Minor Connection Type`**) and rendered as **3 side-by-side controls**: **`[4-char Code Text Box]` + `[Gender Dropdown: M / F]` + `[1-char Joint Text Box]`**.
- **Footer Buttons:** **`[Save]`** and **`[Cancel]`** *(except `New Assembly`, which uses **`[Continue]`** and **`[Cancel]`**)*.

| Catalog Tab | Exact Group-Specific Dialog Controls |
|---|---|
| `Pipes` | `Pipe Type` (4-char text/dropdown), `Nominal Diameter`, `Actual Diameter` (`> 0`), `Pipe Roughness` (Hazen-Williams $C > 0$), `Allowable Pressure`, `Usage` (`L`, `Z`, `M`, `LM`, `LZ`, `ZM`, `LZM`, blank; static hint `Lateral / Zone / Mainline`), `Label` ($\le 12$ chars), `Plotting Color`, `Plotting Line Type`, prices `per meter`/`per foot`. |
| `Tapes` *(Milestone 13)* | `Usage` (`L` or blank; hint `Lateral`), `Pipe Type`, `COV`, `Nominal Diameter`, `Actual Diameter`, `Tape Roughness` (`C > 0`), `Allowable Pressure`, `Default Inlet Pressure`, `Minimum Pressure`, `Maximum Pressure`, `Zone Pressure Tolerance % above`, `Zone Pressure Tolerance % below`, `Nominal Specific Discharge Rate`, `Flow Calculation Type`: `[✓] Iteration` checkbox (checked $\rightarrow$ `Emitter Constant`, `Emitter Index`, `Emitter Barb Factor`, `Spacing`; unchecked $\rightarrow$ re-labels to `Constant`, `Length Factor`, `Pressure Factor`, `Slope Factor` without converting numbers), `Label`, `Plotting Color`, `Plotting Line Type`, prices `per meter`/`per foot`. |
| `Valves` | `Inlet Connection Type` (`[4-char] [M/F] [1-char]`), `Outlet Connection Type`, `Inlet Diameter`, `Outlet Diameter`, Headloss `Constant`, `Index`, `Intercept`, `Minimum Flow`, `Maximum Flow`, `Label`, Symbol `Plotting` (`Use symbol color(s)` enabled). |
| `Other Hydraulics` | Same as `Valves` + **`Fitting Type` plain text box** (`PRV` or blank — **not** a dropdown). *(1-port online items use blank `Outlet Connection Type` and `Outlet Diameter = 0`.)* |
| `Lateral Take Offs` | `Major Pipe Type` (4-char), `Minor Connection Type` (`[4-char] [M/F] [1-char]`), `Min Submain Diameter`, `Lateral Diameter`. *(No `Label`, no `Plotting`.)* |
| `Couplers` | `Major Connection Type`, `Minor Connection Type` (blank for End Caps), `Major Diameter`, `Minor Diameter` (`0` for End Caps). *(No `Label`, no `Plotting`.)* |
| `Elbows / Bends` | `Major Connection Type`, `Minor Connection Type`, `Major Diameter`, `Bend Angle` (`°`), `Minor Diameter`. *(No `Label`, no `Plotting`.)* |
| `Tees` | `Major Connection Type` (straight run), `Minor Connection Type` (90° branch), `Major Diameter` (run), `Minor Diameter` (branch). *(No `Label`, no `Plotting`.)* |
| `Crosses` | `Major Connection Type`, `Minor Connection Type`, `Major Diameter`, `Minor Diameter`. *(No `Label`, no `Plotting`.)* |
| `Pumps` | `Inlet Connection Type`, `Outlet Connection Type`, `Inlet Diameter`, `Outlet Diameter`, `H/Q Curve Factor A`, `Factor B`, `Factor C`, `Minimum Flow`, `Maximum Flow`, `Label`, Symbol `Plotting`. |
| `Outlets` | `Inlet Connection Type` (supports `NONE`), `Inlet Diameter`, `Arc Type` dropdown (`Fixed`, `Variable`, `Matched`, `Demand Point`), `Default Nozzle` (disabled when `Demand Point`), `Default Pressure`, `Default Watering Arc` *(re-labeled `Default Flow` when `Demand Point`)*, `Flow Tolerance % Above` *(re-labeled `Pressure Tolerance % Above` when `Demand Point`)*, `Flow Tolerance % Below` *(re-labeled `Pressure Tolerance % Below` when `Demand Point`)*, `Label`, Symbol `Plotting` (`Use symbol color(s)` **disabled**). |
| `Nozzles` | **NO `Usage` field!** `Arc` (`0–360°`), `Minimum Pressure`, **`COV`** (placed beside `Minimum Pressure`), `Maximum Pressure`; **`Radius Equation` (`R = KHⁿ`)**: `Constant (K)` & `Index (n)`; **`Flow Equation` (`Q = KHⁿ`)**: `Constant (K)` & `Index (n)`; `PlottingColor` swatch (drives `By Nozzle` wetted-radius arc color!), `Plotting Symbol` (`Blank`), `Symbol Size` (`0`), disabled `Use symbol color(s)`. |
| `Outlet Connections` | `Inlet Connection Type`, `Outlet Connection Type` (supports `NONE`), `Inlet Diameter`, `Outlet Diameter`, `Height Above Ground` (signed), `Equiv. Length Diameter`, `HL Equiv. Length`, `Label`, Symbol `Plotting` (`Use symbol color(s)` **disabled**). |
| `Wires` | `Wire Type` (**up to 4 letters**, e.g., `CONT`, `POWR`), `Nominal Size`, `Resistance` (**unit `ohm/100m`** / `ohm/1000ft`), `Voltage Rating`, `Label`, `Plotting Color`, `Plotting Line Type`, prices `per meter`/`per foot`. |
| `Controllers` | `Number of Stations` (integer), `Label`, Symbol `Plotting`. |
| `Lights` | `Rating` (W), `Nominal Voltage` (V), `Volt tolerance % Above`, `Volt tolerance % Below`, `Label`, Symbol `Plotting`. |
| `Other Electrics` | `Rating` (W), `Voltage` (V), `Label`, Symbol `Plotting`. |
| `Miscellaneous` | `Size / Diameter 1`, `Size / Diameter 2`. *(No `Label`, no `Plotting`.)* |

### 8.2 Assembly, Merge, Search, Options & Hygiene Dialogs (Catalog Editor)
1. **`New Assembly` & `Quantity` Modal Dialogs (`Component -> New Assembly` / `Add to Assembly`):**
   - `New Assembly`: Same fields as the active tab's `Add <Item>` dialog (pre-populated from highlighted template row; `Wholesale Price` and `Retail Price` disabled/read-only `0.00`; `Usage` supports `Y`, `A`, `X`, `N`), with footer buttons **`[Continue]`** and **`[Cancel]`**.
   - `Quantity` Popup (triggered when adding a constituent item or double-clicking a row in `Assembly Items`): Numeric `Quantity` integer/decimal box (default `1`), `[OK]`, `[Cancel]`.
2. **`Merge Databases` Dialog (`File -> Merge...`):** `Source Database` path + `[Browse]` (read-only), `Destination Database` path + `[Browse]` (modified), `[Merge]`, `[Cancel]`.
3. **`Find` & `Replace` Dialogs (`Edit -> Find` / `Replace`, Scoped to Active Grid Column):**
   - `Find`: `Find what:` text box, `[ ] Match Case`, `Direction` radios (`Up` / `Down`), `[Find Next]`, `[Cancel]`.
   - `Replace`: `Find what:`, `Replace with:`, `[ ] Match Case`, `[Find Next]`, `[Replace]`, `[Replace All]`, `[Cancel]`.
4. **`Options` Dialog (`Tools -> Options...` — All 9 Controls):**
   - `Warnings and Errors` group box:
     1. `[✓] Warn before deleting a component`
     2. `[✓] Show errors in internal structure when noticed`
     3. `[✓] Warn when leaving an assembly unfinished`
   - `Application` group box:
     4. `[✓] Open database on startup`
     5. `(•) Default database` radio + `[...]` file path picker
     6. `( ) Last database used` radio
     7. `[ ] Show Query tab` checkbox *(toggles visibility of `Query` tab, `Query` lower sheet, `Query` menu, and `Query` toolbar)*
     8. `[✓] Confirm bulk query execution`
   - Footer Buttons (9): `[OK]`, `[Cancel]`.
5. **`Clean Fields` Dialog (`Tools -> Clean Fields`):** Requires all open MDI catalogs closed first; catalog file picker (`[...]`), automatic `.bak` backup notice, live progress bar, **`[Clean]`** button, `[Close]`.
6. **`Customize` (2-Tab) & `Language` Dialogs (`Tools -> Customize...`, `Tools -> Language...`):**
   - `Customize`: `Toolbars` tab (`Standard`, `Find`, `Component`, `Query` checklist, `[Reset]`, `Show ToolTips`, `Cool Look`, `Large Buttons`) and `Commands` tab.
   - `Language`: Dropdown selector of installed UI localization packs, `[OK]`, `[Cancel]`.
