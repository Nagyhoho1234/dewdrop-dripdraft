# Menu Bar, Submenus, Context Menus & Command Behavior Specification

## 1. Purpose & Conventions

This document provides an exhaustive, item-by-item specification of every top-level menu, cascading submenu, right-click context menu, status-bar popup menu, and keyboard/mouse shortcut in **the application**:
- **Section 2:** Main Design Workspace Window — 14 Top-Level Menus (`File` through `Help`)
- **Section 3:** Canvas, Panel & Toolbar Right-Click Context Menus
- **Section 4:** Component Catalog Editor Window — 8 Top-Level Menus (`File` through `Help`)
- **Section 5:** Report Viewer Window — 2 Top-Level Menus (`File`, `Edit`)
- **Section 6:** Master Keyboard & Mouse Shortcut Reference

*(For complete mathematical equations, canonical units, step-by-step algorithms, tolerances, and `UNKNOWN` boundaries of every calculation, layout, fitting, projection, labeling, and maintenance method invoked by these commands, see `METHODS_AND_ALGORITHMS.md`.)*

**Notation:**
- Underlined menu mnemonics (`Alt` accelerator letters) are denoted by `&` preceding the underlined character (e.g., `Save &As...` $\rightarrow$ `A` is underlined).
- `---` denotes a horizontal visual separator line inside a drop-down menu.
- `▸` denotes a cascading submenu.
- Items marked **`[EXCLUDED FROM MVP]`** or **`[OPTIONAL LEGACY]`** document baseline menu slots that are excluded or optional per `SPEC.md` Section 8 and `OPEN_QUESTIONS.md`.

---

## 2. Main Design Workspace — Top Menu Bar (14 Menus)

Top-level horizontal menu strip order:
`&File` | `&Edit` | `&View` | `&Draw` | `&Hydraulic` | `E&lectrical` | `&Settings` | `&Modify` | `&Tools` | `Desi&gn` | `&Reports` | `&Plot Template` | `&User Tools` | `&Help`

---

### 2.1 `File` Menu

| Order | Menu Item (`&Mnemonic`) | Shortcut | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&New` | `Ctrl+N` | Always enabled | Prompts to save unsaved changes if current project is dirty; resets workspace to a clean blank project titled `Untitled` initialized from saved user defaults. |
| 2 | `&Open...` | `Ctrl+O` | Always enabled | Prompts to save dirty changes; opens `Open` file dialog; validates Read-Only status; loads project geometry, settings, hydraulic state, and syncs embedded catalog against working catalog timestamp. |
| 3 | `&Save` | `Ctrl+S` | Always enabled | If project has a filename, overwrites saved project package immediately; if `Untitled`, delegates to `Save As...`. |
| 4 | `Save &As...` | — | Always enabled | Opens `Save As` file dialog; writes complete project package under new filename and updates window title. *(Disallows saving under the reserved auto-backup filename pattern `~<ProjectName>~Backup` / `<project>~~backup`.)* |
| — | `---` | — | — | — |
| 5 | `&Import...` | — | Always enabled | Opens `Import` file dialog supporting `DXF` (default), `DWG`, `SHP`, `MIF`, and `CSV`/`TXT`/`XYZ`; applies `Settings -> Units -> Importing` scale factor and DWG font/color import maps (for `SHP`, opens `SHP Import Options`; for `CSV`, opens 9-format `CSV Import Options`). |
| 6 | `I&mport Contours` | — | Always enabled | Opens `Import Contours` file dialog (`DXF`, `CSV`, `SHP`); scans file layers/attributes $\rightarrow$ opens `Contour Layer Selection` / elevation-field dialog (max 256 layers at once) $\rightarrow$ converts 3D lines/polylines (with Douglas-Peucker simplification if enabled) into `Contour` objects and 3D points/symbols into `Spot Height` objects on `ELEVATIONS`. |
| 7 | `Import Ima&ge` | — | Always enabled | Opens extended `Select Image file` dialog (`BMP`, `JPEG`/`JPG`, `TIFF`, `WMF`, `PCX`, `PNG` — note early overview prose also mentions `GIF`, though file filter lists the 6 formats above) with `Preview of image` pane, `Recent folders`, `Show Preview`, `Save Current Path`, and `[Settings]` (`Image Settings`: `Embed Image`, `Lock Aspect Ratio`, `Show Image as Grayscale`) $\rightarrow$ user clicks **bottom-left corner** then **top-right corner** on canvas (or types diagonal length in Status Bar; reversed click order flips image). |
| 8 | `&Export...` | — | Always enabled | Opens `Export` file dialog exporting visible/all plan entities to `DXF` (default), `DWG` (applying `Import/Export Settings` version, base export unit, font, and color maps), `SHP`, or `WMF`. *(Embedded OLE items are not exported.)* |
| 9 | `Export PDF &File` | — | Always enabled | Opens modal `PDF Export` dialog (`Page Size`, `[Margins...]`, `Compression`, `OLE Resolution`, `Font Embedding`, `Scale`/`Fit to Paper`/`Current View`, interactive live preview pane, `[Properties]`, `[Security]`, `[Center]`, `[Save PDF]`) $\rightarrow$ writes PDF and optionally opens it on save. |
| 10 | `Export &Image File` | — | Always enabled | Opens unified modal `Image Export` dialog (`Image Type`: `BMP`, `JPEG`, `TIFF`, `PNG`, `EMF`, `WMF`; `Width`, `Height`, `DPI`, color depth, compression, scale mode, live preview pane, `[Save Image]`) $\rightarrow$ renders raster/metafile. |
| — | `---` | — | — | — |
| 11 | `&Repair` | — | Always enabled | Non-undoable integrity audit & heal: operates on the open project (or prompts to pick an unopened project file when invoked on a clean `Untitled` workspace). Fixes orphan junctions, duplicate/zero-length pipes, drifted endpoints, and invalid zone/mainline links; purges unused embedded catalog records; logs report to `View Errors`. Requires `File -> Save` to persist. |
| 12 | `Compress` | — | Always enabled | Re-indexes and compacts internal entity `UID` tables after heavy deletions or CAD imports. |
| 13 | `&Convert` `▸` | — | `[EXCLUDED FROM MVP]` | Legacy format migration submenu (`Convert Database`, `Convert Designs`, `Convert Symbols`, `Convert Plot Layouts`) — excluded per `REQ-EXCL-009`. |
| — | `---` | — | — | — |
| 14 | `&Print...` | `Ctrl+P` | Always enabled | Opens modal `Print` dialog (pre-configured automatically if a `Plot Layout` exists on canvas) with printer setup, margins, presets, scale mode, rotation, `[Center]`, and `[File Stamp]` / watermark sub-dialog. |
| 15 | `&Direct Plot` | — | `[OPTIONAL LEGACY]` | Opens serial/HP-GL pen-plotter dialog (`Plotter Settings`, `Pen Map`, `Language`) — see `OQ-14`. |
| 16 | `Reports Print Set&up...` | — | Always enabled | Opens dedicated printer/paper/orientation setup dialog used exclusively by the Report Viewer. |
| — | `---` | — | — | — |
| 17 | `&1 .. &8 <Recent Files>` | — | Populated dynamically | Up to 8 Most Recently Used project paths (abbreviated in menu; full path shown in Status Bar on hover). Clicking opens that project. |
| — | `---` | — | — | — |
| 18 | `E&xit` | `Alt+F4` | Always enabled | Prompts to save dirty changes (`[Yes]` / `[No]` / `[Cancel]`), persists global unit/toolbar preferences, and closes the application. |

---

### 2.2 `Edit` Menu

| Order | Menu Item (`&Mnemonic`) | Shortcut | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&Undelete` *(or `&Undo`)* | `Ctrl+Z` | Enabled after a deletion (or undoable action; see `OQ-15`) | Restores the most recently deleted entity or selection batch to its original layer, coordinates, and hydraulic connections. *(Baseline restricts this to single-level deletion recovery; multi-step Undo/Redo recommended in `OQ-15`.)* |
| 2 | `&Redo` | — | Disabled in baseline (`OQ-15`) | Re-applies undone command if multi-step Undo/Redo is enabled. |
| — | `---` | — | — | — |
| 3 | `Cu&t` | `Ctrl+X` | Disabled on plan canvas | Active only inside editable text/OLE contexts. |
| 4 | `&Copy` | `Ctrl+C` | Disabled on plan canvas | Active only inside editable text/report contexts (canvas entity duplication uses `Modify -> Copy`). |
| 5 | `&Paste` | `Ctrl+V` | Enabled when clipboard contains embeddable content (`[OPTIONAL LEGACY]` OLE) | Inserts a single embedded clipboard object (from application clipboard or file copied in OS file manager) via 2 corner clicks (bottom-left, top-right; no drag). **OLE Behavioral Rules:** renders **Page 1 only** of multi-page copied reports; displays only an empty bounding rectangle in Print/PDF Preview (renders full content in final Print/PDF); excluded from `DXF`/`DWG` export; selectable only by clicking its white bounding rectangle. |
| — | `---` | — | — | — |
| 6 | `&Open OLE Item` | `Ctrl+I` | Enabled when 1 OLE item is selected (`[OPTIONAL LEGACY]`) | Launches external host editor for the selected embedded object. |

---

### 2.3 `View` Menu

| Order | Menu Item (`&Mnemonic`) | Shortcut | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&Redraw` | `F5` | Always enabled | Clears temporary screen artifacts and repaints all visible entities in draw order (`Esc` aborts mid-redraw on large plans). |
| — | `---` | — | — | — |
| 2 | `Zoom &All` | — | Always enabled | Computes bounding extents of all entities on currently visible (`Show = true`) layers and fits them inside the viewport. |
| 3 | `Zoom &In` | `PgUp` | Always enabled | Zooms in about viewport center by `1 / Zoom Factor` (`Settings -> Drawing`). |
| 4 | `Zoom &Out` | `PgDn` | Always enabled | Zooms out about viewport center by `Zoom Factor`. |
| 5 | `Zoom &Previous` | — | Enabled after $\ge 1$ zoom/pan change | Restores prior viewport center and scale (toggles back and forth). |
| 6 | `Zoom &Window` | — | Always enabled | Latches 2-click zoom mode: left-click corner 1, move cursor (rubberband box), left-click corner 2 (do not hold/drag mouse button). |
| 7 | `Zoom Selected` | — | Enabled when $\ge 1$ entity is selected | Fits viewport tightly around the bounding box of all currently selected entities. |
| — | `---` | — | — | — |
| 8 | `Pa&n` | — | Always enabled | Latches 1-click pan mode: click any canvas point to re-center the viewport on that point. |
| 9 | `&Dynamic Pan` | Middle-drag | Always enabled | Latches continuous left-click-and-drag hand panning mode (`Esc` or selecting another tool exits; middle-mouse drag performs dynamic pan transiently at any time). |
| 10 | `&Goto Coords` | `Ctrl+G` | Always enabled | Opens `Goto Coords` dialog (`X`, `Y` fields; retains last visited coordinates; supports pasting `"X Y"` pair into both boxes via `Ctrl+V`). Pressing `<Enter>` centers viewport and snaps cursor crosshairs to `(X, Y)`. |
| 11 | `&Birds Eye View` | — | Checkmark toggle | Opens or closes the floating `Bird's Eye View` overview window. |
| — | `---` | — | — | — |
| 12 | `ToolBars` | — | Always enabled | Opens the 2-tab `Customize` toolbars dialog (`Toolbars` tab + `Commands` tab; also accessible by right-clicking any toolbar). |
| 13 | `✓ &Status Bar` | — | Checkmark toggle (default: On) | Shows or hides the bottom 6-compartment `Status Bar`. |
| 14 | `&Tile Windows` | — | Always enabled | Arranges workspace sub-windows without overlap. |
| 15 | `Layer Bar` | `Ctrl+L` | Checkmark toggle (default: On) | Shows or hides the right-side dockable 3-tab `Layer Bar` (`Layers`, `Groups`, `Views`). |
| — | `---` | — | — | — |
| 16 | `Wetted &Radii` | — | Checkmark toggle | Quickly toggles `Show` visibility of the `OUTLET_WETTED_RADII` layer on and off *(does not toggle `SL_WETTED_RADII` in split-layer templates)*. |

---

### 2.4 `Draw` Menu (Exact Item & Separator Structure + 10 Cascading Submenus)

All geometric placement commands support `Right-click` drawing context options (`Done`, `Restart`, `Snaps`, `Running Snaps`, `Zooms`, `Default Name` [disabled], `Undo Vertex`, `Close`, `Stop`), status-bar direct coordinate/distance/angle entry (`X,Y`, `L`, `L,<A`), `Ortho Mode`, `Grid`, and `Circular Cursor`:

1. **`Poi&nt`** — Click (or type `X,Y`) repeatedly to place point entities on `DRAWING`.
2. **`&Line` `▸`**
   - `&Single` — 2-click independent line segments.
   - `&Double` — Opens `Double Line` dialog (`Left Offset`, `Right Offset`, `Solid Fill`) $\rightarrow$ click chained vertices $\rightarrow$ `Done`, `Close`, **double-click**, or `Esc` (creates independently selectable parallel lines).
   - `&Continuous` — Multi-vertex chained line segments (`Done`, `Close`, **double-click**, or `Esc` ends chain).
3. **`&Polyline`** — Multi-vertex connected polyline object (`Done`, `Close`, **double-click**, `Undo Vertex`, `Esc`).
4. **`&Rectangle` `▸`**
   - `&2 Point` — Click corner 1, click opposite orthogonal corner 2 (or type diagonal length / coordinates).
   - `&3 Point` — Click base start, click base end (defines length & rotation angle), click 3rd point for perpendicular height.
5. **`Pol&ygon` `▸`**
   - `&Center` — Opens `Polygon` dialog (`Number of Sides`, `Circumscribe` vs `Inscribe` radio buttons) $\rightarrow$ click center point, click radius/orientation point.
   - `&Side` — Opens `Polygon` dialog (`Number of Sides`) $\rightarrow$ click edge vertex 1, click edge vertex 2, click side of edge to place polygon.
   - `&Irregular` — Click $\ge 3$ vertices; `Right-click -> Done` or **double-click** automatically closes final edge to start vertex.
6. **`&Circle` `▸`**
   - `&3 Point` — Click 3 non-collinear perimeter points.
   - `&Diameter` — Click 2 opposite diameter endpoints.
   - `&Center Radius` — Click center point, click perimeter point (or type numeric radius or `(diameter)/2`).
   - `&Ellipse` — Click major-axis start and end points, then click minor-axis half-width point.
7. **`Cur&ve` `▸`**
   - `&Single Bezier` — Click start point, end point, tangent control point 1, tangent control point 2.
   - `&Continuous Bezier` — Chained Bezier segments (`Undo Vertex`, `Done`, `Close`, **double-click**, `Esc`).
   - `&Spline` — Click interpolating pass-through points (`Done`, `Close`, **double-click**, `Esc`).
8. **`&Arc` `▸`**
   - `&Start Mid End` — Click arc start, point on arc, and arc end.
   - `&Center Start End` — Click arc center, start point (sets radius & start angle), and end-angle ray point (drawn counter-clockwise).
   - `&Elliptical` — Define parent ellipse (3 clicks), then click start-angle ray and end-angle ray from center.
9. `---`
10. **`&Hatch` `▸`** *(requires `Settings -> Drawing -> Display -> Hatches` checked)*
    - `&Selection` — Requires $\ge 1$ selected closed boundary $\rightarrow$ opens `Hatch` dialog (`Name`, `Scale`, `Auto Scale`, `Angle`, graphical preview pane) $\rightarrow$ hatches interior leaving enclosed selected islands unhatched.
    - `&Boundary` — Opens `Hatch` dialog (`Name`, `Scale`, `Auto Scale`, `Angle`, `Show Boundary`) $\rightarrow$ click polygon vertices (`Done`/`Close`).
    - `&Seed` — Opens `Hatch` dialog $\rightarrow$ click interior seed point inside visible closed region (leaves islands unhatched; fails if $\ge 100$ objects are currently visible on screen).
11. **`&Fill` `▸`** *(requires `Settings -> Drawing -> Display -> Fills` checked)*
    - `&Selection` — Immediately solid-fills selected closed boundaries in `Current Color` (enclosed selected islands **are** filled).
    - `&Boundary` — Click polygon vertices (`Done`/`Close`) to create solid-color polygon fill.
    - `&Seed` — Click interior seed point inside closed boundary (islands left unfilled; fails if $\ge 100$ objects on screen).
12. **`&Dimension` `▸`** *(7 items — no standalone Settings items; invoking items 1–5 automatically opens the 2-tab `Dimension Settings` dialog first, and invoking items 6–7 automatically opens the `Leader / Datum Settings` dialog first)*
    - `&Linear` — Opens `Dimension Settings` $\rightarrow$ in `Single` mode, either **1-click directly on any line, pipe, or rectangle edge** to dimension its full length OR click witness origin 1 and witness origin 2, then click dimension-line offset position (if `Centered` is unchecked, slide text along line and click again). In `Cumulative` or `Partitioned` mode, click sequential points (`Partitioned` automatically aligns all chained segments collinearly along the first dimension line); terminate via `Done`, `Restart`, or **double-click**.
    - `&Angular` — Opens `Dimension Settings` $\rightarrow$ either click an arc directly OR click vertex $\rightarrow$ point on ray 1 $\rightarrow$ point on ray 2 $\rightarrow$ **move cursor inside or outside the sector to choose interior angle vs. exterior reflex angle** (`360° - θ`) and click placement radius (dimension text is always horizontal).
    - `&Radial` — Opens `Dimension Settings` $\rightarrow$ click circle/arc perimeter $\rightarrow$ click dimension text/leader position.
    - `Dia&meter` — Opens `Dimension Settings` $\rightarrow$ click circle/arc perimeter $\rightarrow$ click opposite/leader position.
    - `&Ordinate` — Opens `Dimension Settings` $\rightarrow$ (1) click base datum origin $\rightarrow$ (2) draw reference line **at `90°` to the measurement axis** $\rightarrow$ (3) click text position to place `0.00` datum label $\rightarrow$ (4) click subsequent target feature points and text offset locations (`Done`/`Esc` finishes).
    - `Lea&der` — Opens `Leader / Datum Settings` (use `<Ctrl>+<Enter>` for multi-line text) $\rightarrow$ click arrow tip point $\rightarrow$ click one or more leader polyline vertices $\rightarrow$ `Right-click -> Done` $\rightarrow$ move cursor **left or right of last vertex** to orient horizontal `Shoulder` and click to place text (`Esc` cancels).
    - `Da&tum` — Opens `Leader / Datum Settings` (`Datum Dimension`: `X and Y`, `X`, `Y`, or `None` [uses custom `Text` instead of coordinates]) $\rightarrow$ uses the **exact same multi-point arrow polyline + `Right-click -> Done` + left/right `Shoulder` click sequence as `Leader`**, measuring `(X, Y)` at the 1st click (arrow tip).
13. `---`
14. **`&Symbol`** — Opens `Symbol` dialog (`Layer` default `DRAWING_SYMBOLS`, `Name` + graphical symbol preview pane, `[Load]`, `[Unload]`, `Width`, `Height`, `Orientation` [locked at `0°` on initial placement unless rotated later], `Dynamically Size`, `Maintain Shape`, `Use Placement Color`) $\rightarrow$ click canvas placement point (and 2nd corner if `Dynamically Size` is checked).
15. **`&Text`** — Opens `Text` dialog (`Layer` default `TEXT`, font, height, justification, Vector Text settings, multi-line text box, `Keywords:` dropdown, `[Load Text File]`, `[Paste]`) $\rightarrow$ click baseline anchor point on canvas (`Orientation` locked at `0°` on initial placement; rotatable afterward via `Modify -> Change` or `Rotate`).
16. **`Plot La&yout`** — Opens `Plot Layout` dialog (`Paper Size`, `Orientation`, sheet preview diagram, 4 `Margins` `Left/Right/Top/Bottom`, `Print Scale` + `[Calculate]`, `Drawing Template`, `Template Text` wrap/truncate/overwrite, `Keep Fills`, `[Printer]`). **Clicking `[OK]` immediately deletes EVERY item currently on the `PLOT_TEMPLATE` layer**, generates the scaled sheet frame at origin/extents, substitutes `#KEYWORDS#`, populates `Pipe`/`Symbol`/`Combined` legends on `PLOT_TEMPLATE`, and updates viewport zoom — **there is NO canvas placement click** (reposition afterward with `Modify -> Move`; uncheck `Keep Fills` if printing with `All Colors to Black` or `Direct Plot`).
17. **`&Pipe Reductions`** — Opens `Pipe Reduction Symbols` dialog (`Layer` default `ANNOTATIONS`, `Color`/`By layer`, `Symbol Name` default `PipeReduction`, `Symbol Size` `5`, `Symbol Spacing` default `1`, `Mainline items`, `Zone items`, `Include hydraulic items`, `Use pipe colours` — all 4 checked by default) $\rightarrow$ automatically places transition markers on the smaller pipe adjacent to every diameter-change junction (scoped to current selection if $\ge 2$ pipes selected, else entire project).
18. `---`
19. **`&Contour`** — Click multi-segment contour polyline vertices $\rightarrow$ `Right-click -> Done` $\rightarrow$ opens `Contour` dialog (`Layer` default `ELEVATIONS`, `Color`, `Line Type`, `Line Width`, `Height`). Snapping to an existing contour pre-populates its `Height`.
20. **`Sp&ot Height`** — Click point on canvas $\rightarrow$ opens `Spot Height` dialog (`Layer` default `ELEVATIONS`, `Color`, `Height`).

---

### 2.5 `Hydraulic` Menu

> **Geometric Conversion Pre-Check (applies to items 1–5, 7, 10, 11):** If compatible geometric entities are currently selected on the canvas when the menu item is invoked, **the application** displays a confirmation prompt (`"Do you wish to convert selected items to <type>?"` / `"Create Area from selected items?"`) and converts/copies them in batch instead of entering interactive mouse placement.

| Order | Menu Item (`&Mnemonic`) | Dialog Timing | Default Layer | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&Water Supply` | **Click FIRST, Dialog SECOND** | `MISC_HYDRAULIC` | Left-click canvas location $\rightarrow$ opens `Water Supply` dialog (`Name`, `Head`, `Static Head`, `Flow`, symbol/color/orientation). **Singleton limit:** rejects placement if 1 Water Supply already exists. Enables live status-bar flow check (`f= / m=`). |
| 2 | `P&ump` | **Dialog FIRST, Click SECOND** | `MISC_HYDRAULIC` | Opens `Pump` dialog (`Item`, `Orientation`) $\rightarrow$ click inline on a pipe (splits pipe and connects 2 ports; never at a 3-pipe tee or inside a loop). |
| 3 | `Control &Valve` | **Dialog FIRST, Click SECOND, Zone Name THIRD** | `CONTROL_VALVES` | Opens `Control Valve` dialog (`Item`, `Zone Name`, `Depth`, `Orientation`, `Scope`, downstream `Pipe Type` `L` or `Z`) $\rightarrow$ click pipe/endpoint $\rightarrow$ opens `Zone Name` prompt pre-filled with next auto-numbered name (`Zone no. ~~~`; holding `<Shift>` during click suppresses the Name prompt on `Control Valves`, `Water Supplies`, `Areas`, and mainline-connected `Outlets`/`Spraylines`). Partitions upstream `Mainline` from downstream `Zone`. |
| 4 | `&Pipe` | **Dialog FIRST, Chained Clicks SECOND** | `PIPES` | Opens `Pipe` dialog (`Item` default `Computer Selected`, `Computer Sized` checkbox, `Permanent Junctions` checkbox, `Line Width`) $\rightarrow$ click start point and chained vertices (rubberbanding; auto-connects within snap tolerance when `Default Snap Mode = Connect`, inserting `Hydraulic Junctions` at bends/free ends). `Right-click -> Restart` ends current pipe run while keeping tool active for a new run; `Esc` exits tool. |
| 5 | `&Sprayline` | **Dialog FIRST, Chained Clicks SECOND** | `PIPES` / `OUTLETS` / `OUTLET_WETTED_RADII` | Opens `Sprayline` dialog (Pipe, Sprinkler, Nozzle, Riser, `Outlet Spacing`, `Offset`, `[Options]` $\rightarrow$ `Fixed Spacing`) $\rightarrow$ warns (overridable) if `Outlet Spacing > 120% * Radius` $\rightarrow$ click chained segment vertices $\rightarrow$ `Right-click -> Restart`. **Immediately decomposes** into individual `Pipe` segments, discrete `Outlet` entities, and `Wetted Radius` arcs (auto-orienting arcs inward if inside an `Irrigation Area`). |
| 6 | `&Tape` *(Dripline — Milestone 13 / excluded in v1.0 MVP)* | **Dialog FIRST, Multi-Vertex Clicks SECOND** | `SPRAYLINES` | Opens `Tape` dialog (`Tape` item, `Depth`, `Inlet Pressure`, `Regulated`, `Submain Min Pressure`, read-only `Nominal SDR`, `Scope`) $\rightarrow$ click start point on submain pipe and optional bend vertices $\rightarrow$ **`Right-click -> Done`** finishes lateral (non-computer-sized, no junctions or telescoping allowed; also supports converting `Line`, `Polyline`, `Bezier`, or `Spline` primitives). |
| 7 | `&Area` | **Closed Polygon FIRST, Dialog SECOND** | `IRRIGATION_AREAS` | Click polygon boundary vertices ($\le 91$ points) enclosing irrigated turf/bed $\rightarrow$ `Right-click -> Close` (or `Done` to leave open temporarily) $\rightarrow$ opens `Area` dialog (`Name`, `Set Arc Orientation Using Area`, `Max. Intensity`, `Required Quantity of Water` in `Depth` or `Volume`). |
| 8 | `Auto&head` | **Outlet Dialog FIRST, Closed Polygon SECOND** | `OUTLETS` / `OUTLET_WETTED_RADII` | Opens `Outlet` dialog to choose representative sprinkler, nozzle, pressure, and riser $\rightarrow$ click closed boundary vertices (`Right-click -> Close`) $\rightarrow$ auto-populates heads from perimeter inward matching precipitation rate within `Autohead Spacing Limits %` (`40%–60%` default). Tool remains latched to fill additional polygons until another tool is chosen. |
| 9 | `&Junction` | **Dialog FIRST, Click SECOND** | `JUNCTIONS` | Opens `Hydraulic Junction` dialog (`Permanent`, symbol, size, color) $\rightarrow$ click on pipe/intersection to insert explicit permanent/non-permanent junction ($\le 4$ connections). |
| 10 | `&Outlet` | **Dialog FIRST, Repeated Clicks SECOND** | `OUTLETS` | Opens `Outlet` dialog (Sprinkler or Demand Point, Nozzle with live `Pressure`/`Flow`/`Radius`/`Intensity` coupling, `Arc`, `Riser`, `Orientation`) $\rightarrow$ left-click repeatedly on pipe ends, inline pipes, or free points to place/connect outlets (auto-orienting part-circle wetted arcs if inside an `Irrigation Area`). |
| 11 | `&Misc. Hydraulic` | **Dialog FIRST, Click SECOND** | `MISC_HYDRAULIC` | Opens `Misc. Hydraulic` dialog (`Item`, `Orientation`, and `Pressure` enabled **only** when `Item` is a `PRV`) $\rightarrow$ click inline on a pipe ($\le 2$ connections; PRVs disallowed inside loops). |

---

### 2.6 `Electrical` Menu

*(All 5 commands place items on `ELECTRICAL` for drawing, labeling, legends, and BOM/costing takeoff only; zero electrical analysis is performed. All support geometric conversion if compatible primitives are pre-selected.)*

| Order | Menu Item (`&Mnemonic`) | Dialog Timing | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&Light` | Dialog FIRST, Repeated Clicks SECOND | Opens `Light` dialog (`Layer`, catalog `Item`, `Orientation`, `[Attributes]`) $\rightarrow$ click to place/connect to `Wire`. |
| 2 | `&Wire` | Dialog FIRST, Chained Clicks SECOND | Opens `Wire` dialog (`Layer`, `Line Width` `1–15`, catalog `Item`, `[Attributes]`) $\rightarrow$ click chained wire vertices (`Right-click -> Restart` ends run). |
| 3 | `&Controller` | Dialog FIRST, Click SECOND | Opens `Controller` dialog (`Layer`, catalog `Item`, `Orientation`, `[Attributes]`) $\rightarrow$ click to place/connect. |
| 4 | `&Misc. Electrical` | Dialog FIRST, Click SECOND | Opens `Misc. Electrical` dialog (`Layer`, catalog `Item`, `Orientation`) $\rightarrow$ click to place/connect. |
| 5 | `&Junction` | Dialog FIRST, Click SECOND | Opens `Electrical Junction` dialog (`Layer`, `Color`, `Symbol`, `Size`, `Permanent` [no-op], `Orientation`) $\rightarrow$ click to join 2–4 wires. |

---

### 2.7 `Settings` Menu

Selecting items `1–6` and `8–13`, `15–17` opens the unified modal 14-tab **`Settings` Property Sheet** directly focused on the corresponding tab (details of every control on every tab are in `DIALOGS_AND_CONTROLS.md` Section 5):

| Order | Menu Item (`&Mnemonic`) | Target Dialog / Tab | Scope (`[Restore Defaults]` / `[Save As Defaults]` State) |
|---:|---|---|---|
| 1 | `Clien&t` | `Settings` $\rightarrow$ `Client` tab | Project-specific (`[Save As Defaults]` **disabled**; `[Restore Defaults]` enabled) |
| 2 | `C&ompany` | `Settings` $\rightarrow$ `Company` tab | Global / Project (`[Save As Defaults]` disabled until modified; saves company & branch defaults) |
| 3 | `&Cursor` | `Settings` $\rightarrow$ `Drawing` tab (`Cursor` & `Circular Cursor` group) | System-wide (`[Save As Defaults]` disabled; `[Restore Defaults]` restores factory defaults) |
| 4 | `Design Det&ails` | `Settings` $\rightarrow$ `Design Details` tab (`Headings` & `Miscellaneous`) | Project-specific (`[Save As Defaults]` **disabled**; `Notes / Comments` prints at start of every report) |
| 5 | `&Drawing Items` | `Settings` $\rightarrow$ `Drawing` tab | System-wide (`[Save As Defaults]` disabled; changing `Reports Path` **immediately rebuilds** `Reports -> Design / Costing Reports` submenu) |
| 6 | `&Grid / Origin` | `Settings` $\rightarrow$ `Grid/Origin` tab *(spelled `Grid / Orign` in legacy menu)* | Project-specific (`[Save As Defaults]` enabled; turning off `Display grid` does not disable `Snap to Grid`) |
| 7 | `Import/E&xport Settings` | Dedicated **5-tab** `Import/Export Settings` dialog (`DWG Settings`, `DWG Font Import`, `DWG Font Export`, `Color Import`, `Color Export`) | System-wide |
| 8 | `I&rrigation - Design Specific` | `Settings` $\rightarrow$ `Irrigation - Design Specific` tab (active catalog path, wetted radii creation, pipe/wire line widths) | Project-specific (`[Save As Defaults]` sets default catalog & line widths for new projects) |
| 9 | `&Irrigation Items` | `Settings` $\rightarrow$ `Irrigation Items` tab (Autohead `40–60%`, `Flow Check`, contour simplification, symbol path, default hydraulic line/symbol styles) | System-wide (`[Save As Defaults]` disabled) |
| 10 | `La&bels` | `Settings` $\rightarrow$ `Labels` tab (per-entity enable incl. `Tapes`, `[Text]` $\rightarrow$ `<Category> Label`, `[Background]`, layer, position, pipe label combining/length rules) | Project-specific (`[Save As Defaults]` enabled) |
| 11 | `&Layers` | `Settings` $\rightarrow$ `Layers` tab (`Current Layers` group overrides + icon-header layer table with `[Add]`/`[Delete]`) | Project-specific (`[Save As Defaults]` enabled) |
| 12 | `Misc&ellaneous` | `Settings` $\rightarrow$ `Misc` tab (signatory, labor/mileage/tax rates, designer, `Design Size` / `Base Database Symbol Size`, auto-backup) | Mixed Project / System (`[Save As Defaults]` enabled) |
| 13 | `&Mouse` | `Settings` $\rightarrow$ `Mouse` tab (wheel zoom/scroll bindings, zoom factor, scrollbars, `Multiselect`) | System-wide (`[Save As Defaults]` enabled) |
| 14 | `&Moving Grid` `▸` | Disabled / greyed out in menu | **`[EXCLUDED FROM MVP]`** (*"Not available in this version"*, `REQ-EXCL-009`) |
| 15 | `&Names` | `Settings` $\rightarrow$ `Names` tab (auto-numbering templates `Zone no. ~~~`, `Supply no. ~~~`, `Area no. ~~~`, `^` sub-numbering, monotonic `Number from` counters) | Project-specific (`[Save As Defaults]` enabled) |
| 16 | `&Snap` | `Settings` $\rightarrow$ `Snap` tab (`Connect`/`Place`/`Snap to Grid`, `[Running Snaps]` launcher, 6 snap/connection tolerances) | System-wide (`[Save As Defaults]` disabled) |
| 17 | `&Units` | `Settings` $\rightarrow$ `Units` tab (15 physical quantity unit dropdowns, decimal places, `[Metric]` and `[US]` preset buttons) | Project & Global Catalog sync (**both** `[Restore Defaults]` and `[Save As Defaults]` **disabled**; units active on exit persist globally) |
| — | `---` | — | — |
| 18 | `&Digitizer` `▸` | Cascading submenu: `Tablet Mode` (check toggle + middle puck button; appends `Zoom`/`Draw`/`Modify`/`Settings` to right-click menus), `Scale` (ratio dialog), `Reference` (2-puck-point `X1,Y1,X2,Y2,Scale` registration with `>5%` scale-mismatch `[Yes]/[No]` warning) | **`[OPTIONAL LEGACY]`** WinTab physical digitizer puck support (`OQ-14`) |

---

### 2.8 `Modify` Menu (and `Select`, `Copy`, `Z-Order` Submenus)

> **Pre-Selection vs. Latched Loop Rule (`Move`, `Move Point`, `Copy`, `Rotate`, `Resize`):** If $\ge 1$ entity is pre-selected before invoking the command, the operation executes **once** on the selection and returns immediately to `Select Object`. If nothing is selected when invoking the command, the tool remains **latched** in a single-object click-and-modify loop until `<Esc>` or another tool is chosen.

| Order | Menu Item (`&Mnemonic`) | Shortcut | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `Select O&bject` | `Esc, Esc` | Always enabled | Default pointer mode. Single-click selects entity (in `Single Select` mode, replaces selection unless `<Shift>` held; clicking empty space clears selection; in `Multiselect` mode, adds to selection and clicking an already-selected entity deselects it). **Holding left mouse button and dragging enters `Window` selection** in both Single Select and Multiselect modes. `<Ctrl>`+click opens overlapping-entity disambiguation menu. Double-click opens `Change` dialog. |
| 2 | `&Clear Selection` | `Ctrl+Shift+A` | Always enabled | Deselects all currently highlighted entities. |
| 3 | `&Invert Selection` | — | Always enabled | Deselects currently selected entities and selects all unselected entities on visible layers (respecting `Selection Filter` if active). |
| 4 | `Selection &Filter` | `Ctrl+Shift+F` (toggle) | Always enabled | Opens modal `Selection Filter` dialog (`Drawing Properties`: `Layer`, `Color` swatch/`All` radios, `Line type`, `Line width`; `Filter Properties`: `Type`, `Group`, `Filter` checkbox; `[OK]`, `[Cancel]`, `[Reset]`). |
| 5 | `&Select` `▸` | — | Cascading submenu *(holding `<Ctrl>` while executing any selection tool **deselects** matching objects)* | • `&Window` — 2-click rectangle; selects items **strictly enclosed**.<br>• `&Crossing` — 2-click rectangle; selects items **enclosed or intersected**.<br>• `&Lasso` — Multi-click polygon (`Right-click -> Close` or crossing last segment over first corner); selects enclosed items.<br>• `L&ast Object` — Selects most recently created single entity.<br>• `Ad&joining` — Selects chained geometric items sharing endpoints.<br>• `C&onnected` (`Ctrl+Shift+C`) — Given 1 selected hydraulic item, selects its entire connected hydraulic network.<br>• `&Screen` — Selects all visible items **totally or partially** within current viewport.<br>• `&All` — Selects all items on visible (`Show`) layers across entire project. |
| — | `---` | — | — | — |
| 6 | `&Delete` | `Del` | Always enabled | If selection exists, prompts confirmation and deletes selected items (blocking if deleting a `Control Valve` between connected mainline and zone pipes; replacing deleted point hydraulic items on pipes with `Hydraulic Junctions`; automatically deleting associated automatic labels). If no selection, latches click-to-delete mode. |
| 7 | `Delete T&ype` | — | Requires $\ge 1$ selected item | User clicks one representative template entity $\rightarrow$ opens `Delete <Type>` table listing `Match` checkboxes (`Type`, `Layer`, `Line Width`, `Pipe`/`Sprinkler`, `Computer Sized`, `Depth`, `All Fittings`, `Exact Errors`, `Object Scope`, etc.) $\rightarrow$ deletes all matching items in the current selection and reports count in Status Bar. |
| 8 | `&Change` | Double-click | Always enabled | Opens property dialog for selected entity (or latches to click an entity). If multiple entities of the **same** type are selected, opens common-property dialog (hiding catalog item/size dropdowns on multi-selected hydraulics). If multiple entities of **different** types are selected, opens `Drawing Properties` and then automatically presents the `Change / Match` dialog with modified fields pre-checked. Includes `[Show Fittings]` button on pipes, junctions, valves, and outlets. |
| 9 | `Change Typ&e` | — | Requires $\ge 1$ selected item | User clicks one representative template entity $\rightarrow$ edits target properties (and/or `[Show Fittings]`) in entity dialog $\rightarrow$ clicks `[OK]` $\rightarrow$ opens 2-column `Match / Change` matrix dialog (+ `Bend Angle Range`) $\rightarrow$ applies checked `Change` fields to all currently selected entities satisfying checked `Match` fields; reports modified count in Status Bar. *(Ignores text inside unexploded Plot Template legends.)* |
| 10 | `&Move` | — | Always enabled | When moving a **single point hydraulic object**, omits base-point click (**1-click** direct placement tracking symbol center). Otherwise: click base reference point $\rightarrow$ move cursor (ghost preview + rubberband attached pipes) $\rightarrow$ click destination point. Stretches attached unselected pipes/tapes while preserving topological connectivity *(note: stretching an attached labeled pipe/tape automatically deletes that linear item's automatic label, whereas moving a labeled object directly moves its label with it)*. |
| 11 | `Mo&ve Point` | — | Requires $\le 1$ selected geometric/area item | Click single vertex handle on line, polyline, polygon, curve, or `Irrigation Area` and click new vertex position. **Rejected on hydraulic pipe endpoints** (must use `Move`). |
| 12 | `C&opy` `▸` | — | Cascading submenu (`<Shift>`+click on 2nd+ copy repeats without dialog; all 4 dialogs titled `Copy`) | • `&Linear` — Opens `Copy` (`Number of copies`) $\rightarrow$ click base point and offset point. *(Geometric or unconnected hydraulic items only.)*<br>• `&Radial` — Opens `Copy` (`Number of copies` default `4`, `Span angle` default `360°`) $\rightarrow$ **1-click ONLY** at array center point (original selection stays at start of span while bounding boxes radiate dynamically around cursor; `360°` suppresses overlapping final duplicate). *(Geometric/unconnected only.)*<br>• `&Array` — Opens `Copy` (`Number of copies` = additional columns excluding original [default `10` $\rightarrow$ `11` total cols], `Number of rows` = total rows including row 1 [default `6`]) $\rightarrow$ **3 clicks**: (1) common origin, (2) column-offset vector end (places first row and tethers 2nd rubberband back to Click 1), (3) row-offset vector end. *(Geometric/unconnected only.)*<br>• `&Multiple` — Click base point, then click arbitrarily many target locations (`<Esc>` or `Right-click -> Restart` exits). **Permitted on connected hydraulic subgraphs.**<br>• `M&irror` — Click 2 points defining mirror reflection axis.<br>• `&Offset` — Opens `Copy` (disabled `Number of copies = 1`, `Offset Distance`, `[✓] Fixed Offset`) $\rightarrow$ click single geometric curve/line/polyline and click offset side. *(Disallowed on connected hydraulics.)* |
| 13 | `&Rotate` | — | Always enabled | When rotating a **single point hydraulic object**, omits pivot click (**1-click** target rotation angle about symbol center). Otherwise: click pivot point $\rightarrow$ move mouse (live `a =` angle in Status Bar) $\rightarrow$ click target rotation angle. |
| 14 | `E&xplode` | — | Geometric composites & legends only | Breaks polylines/rectangles/polygons into single lines, continuous Beziers into single Beziers, symbols into primitives, dimensions into lines/fills/text, hatches into lines, **fills** into boundary lines, and **Plot Template legends** into editable primitives. **Blocked on hydraulic objects.** |
| 15 | `Resi&ze` | — | Geometric objects only | Opens `Resize` dialog (`Scale` multiplier default `1.5`, `Reference Point` 3-radio group: `Center` [default], `Bottom Left Corner`, `Specify Coordinates` [`X`, `Y`]) $\rightarrow$ scales selected geometric items immediately on `[OK]` (no canvas anchor click). **Blocked on hydraulic objects.** |
| 16 | `&Scale Image` | — | Requires 1 raster image | Click target imported raster image $\rightarrow$ click reference point 1 and reference point 2 on a feature of known world length $\rightarrow$ opens modal `Scale` dialog (read-only `Marked length`, editable `Scaled length`, live read-only `Scale` ratio) $\rightarrow$ rescales image proportionally. |
| 17 | `Brea&k` | — | Single geometric object only | Click target line/circle/arc/polyline $\rightarrow$ click break point 1 and break point 2 to remove segment between them (clicking same point twice splits into two abutting entities). **Blocked on hydraulic objects.** |
| 18 | `&Z-Order` `▸` | — | Cascading submenu | • `Move To &Front` — Brings selected entities to top of draw stack.<br>• `Move To &Back` — Sends selected entities behind overlapping geometry *(note: `Fills` cannot be moved behind hydraulic items)*. |
| 19 | `&Trim` | — | Requires pre-selected geometric line(s)/arc(s) | **(1) Pre-select line(s) to trim FIRST** $\rightarrow$ (2) invoke `Modify -> Trim` $\rightarrow$ (3) click target cutting boundary object $\rightarrow$ (4) move cursor across boundary (live preview) and **click the side of the line to RETAIN**. |
| 20 | `Exte&nd` | — | Requires pre-selected geometric line(s) | **(1) Pre-select line(s) to extend FIRST** $\rightarrow$ (2) invoke `Modify -> Extend` $\rightarrow$ (3) click target boundary object (extends immediately to boundary or its projection). |

---

### 2.9 `Tools` Menu

| Order | Menu Item (`&Mnemonic`) | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `Create &Wetted Radii` | Always enabled | Latches click tool: click any `Outlet` lacking a wetted-radius arc to generate its `Wetted Radius` on `OUTLET_WETTED_RADII`. |
| 2 | `Create Sym&bol` | Requires $\ge 1$ selected entity | Opens `Create Symbol` dialog (`Symbol Name` $\le 32$ chars, `Drawing` vs `Database` [`100 x 100 in` frame] radio button, target folder `[Browse]`, `Replace Original with Symbol` checkbox — **blocks replacement** with warning if selection contains hydraulic items; blocks overwriting an in-use symbol; auto-loads newly created symbol into `Draw -> Symbol`). |
| 3 | `Convert to &Elevations` | Always enabled | If selection exists, converts batch to same height; otherwise latches click tool. Converts lines/polylines/curves (auto-chaining contiguous segments) to `Contours` via full `Contour` dialog and points/symbols to `Spot Heights` (`+`) via `Spot Height` dialog. Rejects unsupported geometry types or already-converted elevation objects. |
| 4 | `Create &Labels` | Always enabled | Generates `#KEYWORD#` labels per `Settings -> Labels` for all currently selected entities whose entity-type checkbox is enabled in `Settings -> Labels` (or, if nothing is selected, latches to click individual items). |
| 5 | `Update Labels` | Always enabled | Immediately rebuilds all existing automatic labels across the project using current `Settings -> Labels` templates and latest hydraulic design results (preserving custom positions of labels moved farther than `Move Tolerance`). |
| — | `---` | — | — |
| 6 | `&Insert OLE` | Enabled when clipboard has data (`[OPTIONAL LEGACY]`) | Like `Edit -> Paste` except remains latched to place multiple instances via 2-click rectangles (`OQ-14`; Page 1 only). |
| 7 | `Object &Info` | Requires 1 selected entity (or latches click) | Opens read-only `Object Information` inspector dialog showing UID, handle, layer, style, coordinates/lengths, connection IDs, and—when `Hydraulic Object Info` is enabled after `Design`—start/end pressures, dynamic headloss, elevation change, inflow, outflow, and velocity (`[Copy]` copies text to clipboard). |
| 8 | `&Connect Outlets` | Always enabled | Opens `Outlet Connector` dialog (`Match nearest pipe` checkbox [default checked], `Maximum length of connecting pipe` [default `500 m` / `1640.42 ft`], plus explicit `Drawing Properties` & `Pipe Properties` including `Permanent Junctions` and `Depth` when `Match nearest pipe` is unchecked) $\rightarrow$ automatically inserts connecting pipe stubs from unconnected outlets perpendicular/shortest-path to nearest compatible pipe, or snaps directly onto pipe if within snap tolerance (popping up `[Yes]/[No]` warning if Water Supply max flow is exceeded). |

---

### 2.10 `Design` Menu

| Order | Menu Item (`&Mnemonic`) | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `Design &Parameters` | Always enabled | Opens modal 3-tab `Design Parameters` dialog (`Hydraulic Parameters`, `Economic Parameters`, `Analysis Parameters`) with `[Restore Defaults]`, `[Save As Defaults]`, `[OK]`, `[Cancel]`, `[Help]`. |
| — | `---` | — | — |
| 2 | `&Design` | Requires 1 Water Supply & $1..36$ Control Valves | Executes the automated 7-stage hydraulic pipeline (`SPEC.md` `REQ-WF-001`): (1) checks outlet connections (prompting Cancel vs Continue if unconnected outlets found, marking them with red crossed circles), (2) checks valve connections to Water Supply (terminating on error or $>36$ valves), (3) computes Area run times and pauses for modal **`Zone Run Times`** confirmation (`Zone Name`, `On` `hours:mins`), (4) removes redundant junctions, interpolates node elevations, velocity-sizes `Computer Sized` zone pipes (`L`/`Z`), and solves zone hydraulics & least-squares required downstream valve pressures, (5) analyzes control valve losses and flow ranges, (6) velocity-sizes `Computer Sized` mainline (`M`) pipes and analyzes sequential single-valve mainline duties & pumps, (7) recalculates actual open-valve outlet pressures from Water Supply `Head`, updates pipe colors on canvas, and prompts `View Errors?` if warnings occurred. |
| 3 | `Clear Connectivity Marks` | Always enabled | Removes all red crossed-circle connectivity diagnostic symbols from the canvas. |
| — | `---` | — | — |
| 4 | `Computer Selection of &Fittings` | Requires all `Computer Sized` pipes to have been sized by `Design` | Removes non-permanent collinear 2-pipe junctions, traverses every hydraulic junction/valve/outlet (flashing junction numbers in Status Bar), selects minimum-cost compatible catalog fittings/assemblies (`REQ-CALC-006`), overwrites any prior manual `[Show Fittings]` edits, and writes unsolved connection diagnostics with `(X, Y)` coordinates to BOM/Costing reports and `[Show Fittings]`. |
| 5 | `Pipe Fitting Matching &Table` | Always enabled | Opens modal `Pipe Fitting Matching Table` grid dialog (`Pipe Type`, `Connection Gender`, `Connection Type`, `Fitting Type`, `Maximum Angle`, `Extra Allowance`, `Rounding`, `Roll / Len`, `[Insert]`, `[Remove]`). |

---

### 2.11 `Reports` Menu (and `Design / Costing Reports` & `Show Zone Pressure Limits` Submenus)

| Order | Menu Item (`&Mnemonic`) | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `Report Settings` | Always enabled | Opens `Reports Settings` dialog (`Text Reports` page length & border type; `Min / Max Pressure Indicators` enable checkboxes, `[Text]`, `[Background]`, `Layer`, `Position`, and gauge `Symbol Size`). |
| 2 | `Show Flow` | Always enabled | Latches polygon lasso mode: user clicks vertices around any canvas region (`Right-click -> Close`; lasso **must not cut a sprayline or tape into more than one section unless it includes an end**) $\rightarrow$ pops up modal `Show Flow` summary (`Area`, `Outlets` count, cumulative nominal `Flow`, mean `Precipitation rate`) with `[Copy]` and `[Close]`. |
| 3 | `View Errors` | Always enabled | Opens Report Viewer listing all warnings and errors recorded during the last `Design` or `Repair` run. |
| 4 | `Design / Costing Reports` `▸` | Dynamically populated from `Reports Path` ($\le 100$ max; `#Sort#` stripped from display names; `#CSV#`/`#TSV#`/`#TXT#`/`#XML#` templates save directly to file) | Cascading submenu opening the **Report Viewer Window** for:<br>1. `Water Requirements` *(requires `Irrigation Areas` + `Design`)*<br>2. `Zone Flow Report` *(requires `Design`)*<br>3. `Design Summary` *(requires `Design`)*<br>4. `System Duty Report` *(requires `Design`)*<br>5. `B.O.M.` *(requires `Design`; includes fittings after `Computer Selection of Fittings`)*<br>6. `Zone/Mainline BOM`<br>7. `B.O.M. by Supplier`<br>8. `Junction B.O.M.`<br>9. `B.O.M. with Costs` *(plus pipe/zone hydraulic tables as configured in `Reports Path`)* |
| 5 | `Show Zone Pressure Limits` `▸` | Requires completed `Design` | Cascading submenu:<br>• `All Valves` — Places dark-blue Min and dark-red Max outlet pressure gauge symbols and grey callout boxes (with auto-tethering black leader lines when moved) on canvas for every zone.<br>• `Selected Valves` — Places min/max pressure markers only for currently selected control valve(s).<br>• `Clear Markers` — Deletes all min/max zone pressure markers and labels from canvas. |
| 6 | `Miscellaneous Costs` | Disabled / unavailable | **`[EXCLUDED FROM MVP]`** (*"Not available in this version"*, `REQ-EXCL-009`). |
| 7 | `Supplier Code Multipliers` | Always enabled | Opens modal `Supplier Code Multipliers` table dialog (`Multipliers Enabled A..D` checkboxes [with `A` locked checked], `Description`, `Supplier Code` [4 chars], `Base Price` [stacked in-cell `Wholesale`/`Retail` radios], `Multiplier A..D`, `[Insert]`, `[Remove]`). |
| 8 | `Costing Reports Options` | Always enabled | Opens modal **`Select Items to Report`** checklist dialog with 10 checkboxes (`Pipes`, `Sprinklers`, `Nozzles`, `Control Valves, Misc. Hydraulic`, `Outlet Connectors`, `Fittings`, `Electrical Items`, `Miscellaneous Items`, `Fittings Selection Errors`, `Exploded Assemblies`) filtering subsequent BOM/Costing reports. |

---

### 2.12 `Plot Template` Menu

Used on a clean workspace (`Distance = in` or `mm`, 1:1 paper units with `(0,0)` at bottom-left of paper) to author or modify reusable plot-sheet templates consumed by `Draw -> Plot Layout`:

| Order | Menu Item (`&Mnemonic`) | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1 | `&Edit Template` | Clean workspace recommended | Opens file browser in `Plot Layout Path` $\rightarrow$ loads existing plot template onto canvas as editable primitives, fills, `#KEYWORD#` text items, active-area box, and legend blocks. *(Note: To modify an existing legend block inside a loaded template, first run `Modify -> Explode` on the legend, edit its primitives, then re-select and run `Make Legend`.)* |
| 2 | `Make &Active Area` | Requires $\ge 1$ selected entity | Defines the printable paper-minus-margins viewport rectangle (rendered as a dashed yellow rectangle) from the bounding extents of the current selection. |
| 3 | `Make &Legend` | Requires selected white `Fill` rectangle + placeholder `#TEXT#` + placeholder line and/or symbol | Opens `Legend` dialog (`Type`: `Pipe` [default — pipes, wires, spraylines], `Symbol` [outlets, valves, pumps, Misc. Hydraulic, electrical], or `Combined` [requires **both** placeholder line AND placeholder `PlaceHolder` symbol stacked with line start at symbol center]; `Order`: `1, 2, ...` overflow sequence; `Between Line Spacing %`, default `50%`) and packages selection into a dynamic legend block (ignoring extraneous selected objects with a warning). |
| 4 | `&Move Fills to Back` | Requires selecting **both** fill(s) **AND** all obscured drawing/text items underneath | Reorders Z-stack so background/masking template fills sit behind title-block text and lines. |
| 5 | `&Save Template` | Requires all template objects selected | Prompts for template name and saves template file into `Plot Layout Path` (auto-creating a default Active Area from selection extents if none was explicitly defined; blocks overwriting a template currently instantiated in the open design). |

---

### 2.13 `User Tools` Menu

| Order | Menu Item (`&Mnemonic`) | Precondition / State | Exact Command Behavior & Interaction Sequence |
|---:|---|---|---|---|
| 1..N | `<Custom External Tools>` | Dynamically populated | Launches configured external executable (e.g., Component Catalog Editor, Report Template Editor, system calculator) with optional arguments and working directory. |
| — | `---` *(when tools exist)* | — | — |
| Last | `&Customize...` | Always enabled | Opens modal **`Customize`** dialog (`Menu Contents` list; right-hand buttons `[OK]`, `[Cancel]`, `[Help]`, `[Add]`, `[Remove]`, `[Move Up]`, `[Move Down]`; bottom fields `Menu Text:`, `Command:` + `[...]`, `Arguments:`, `Initial Directory:` + `[...]`). |

---

### 2.14 `Help` Menu

| Order | Menu Item (`&Mnemonic`) | Shortcut | Behavior |
|---:|---|---|---|
| 1 | `&Release Notes` *(optional)* | — | Opens local release notes document. |
| 2 | `&Help Topics` | `F1` | Opens searchable offline User & Reference Help viewer (`Contents`, `Index`, `Search`). |
| 3 | `&About...` | — | Displays modal `About` dialog showing application version and build metadata. *(Legacy hardware-key serial numbers and vendor web/forum links from the baseline 5-item Help menu are omitted in the product-neutral application.)* |

---

## 3. Right-Click Context Menus

### 3.1 Canvas Right-Click Menu — `Hydraulic Placement Mode` (9 Items)
Active whenever any `Hydraulic` or `Electrical` placement tool is latched:
1. `Done` *(completes `Area` or `Tape` boundary; greyed out when N/A)*
2. `Restart` *(terminates active `Pipe` / `Sprayline` / `Wire` chain and starts a new chain)*
3. `Snaps` `▸` *(12-item one-shot snap submenu — see Section 3.4)*
4. `Running Snaps` *(opens `Running Snaps` modal dialog)*
5. `Zooms` `▸` *(viewport submenu — see Section 3.5)*
6. `Default Name` *(enabled when placing `Control Valve`, `Water Supply`, `Area`, or mainline-connected `Outlet`/`Sprayline`; overrides auto-name prefix `~~~` for current tool session only)*
7. `Undo Vertex` *(removes last placed vertex on multi-point boundaries)*
8. `Close` *(closes `Area` or `Autohead` polygon with $\ge 3$ non-self-intersecting vertices)*
9. `Stop` *(terminates current active multi-step command; greyed out when inactive)*

### 3.2 Canvas Right-Click Menu — `Drawing Placement Mode` (9 Items)
Active whenever any `Draw` geometric/elevation tool is latched:
- Displays the **exact same 9 menu rows** as Section 3.1 (`Done`, `Restart`, `Snaps ▸`, `Running Snaps`, `Zooms ▸`, `Default Name`, `Undo Vertex`, `Close`, `Stop`), with **`Default Name` permanently greyed out (disabled)**.
- *(Digitizer Note: Whenever optional legacy `Settings -> Digitizer -> Tablet Mode` is active, all right-click context menus additionally append `Zoom`, `Draw`, `Modify`, and `Settings` cascading submenus so puck users can switch commands without clicking screen toolbars.)*

### 3.3 Canvas Right-Click Menu — `Selection / Idle Mode`
Active whenever `Select Object` (default mode) or a selection tool is active:
1. `Select Object`
2. `Clear Selection` (`Ctrl+Shift+A`)
3. `Invert Selection`
4. `Selection Filter`
5. `Select` `▸` (`Window`, `Crossing`, `Lasso`, `Last Object`, `Adjoining`, `Connected`, `Screen`, `All`)
6. `---`
7. `Layers` `▸`
   - `Hide <SelectedEntityLayer>` (`Ctrl+Shift+H` — dynamically names the layer of the selected entity, e.g., `Hide DRAWING`; disabled unless items on 1 layer are selected)
   - `Show Layer` (`Ctrl+Shift+L` — opens modal `Show Layer` picker listing hidden layers to unhide)
   - `---`
   - `✓ Layer Bar` (`Ctrl+L`)
8. `---`
9. `Object Info` *(opens `Object Information` inspection dialog showing UID, layer, coordinates, connections, and—after `Design`—start/end pressures, dynamic headloss, elevation change, inflow, outflow, velocity)*
10. `Close` *(disabled unless an unclosed polygon/polyline is active)*
11. `Restart` *(disabled in idle selection mode)*
12. `---`
13. `Modify` `▸` (`Delete`, `Delete Type`, `Change`, `Change Type`, `Move`, `Move Point`, `Copy ▸`, `Rotate`, `Explode`, `Resize`, `Break`, **`Adjust Image`**, `Z-Order ▸`, `Trim`, `Extend`)
14. `---`
15. `Zooms` `▸` *(see Section 3.5)*

### 3.4 `Snaps` Cascading Context Submenu (12 One-Shot Snaps)
Active for the **next single mouse click only** (then reverts to `Default Snap Mode`):
1. `Place` *(hydraulic/elevation tools only: suppresses hydraulic auto-connection for the next click while `Default Snap Mode = Connect`)*
2. `Midpoint` *(midpoint of line segment or arc perimeter)*
3. `Endpoint` *(nearest endpoint of line/arc/pipe/segment)*
4. `Perpendicular` *(if clicked for 2nd point: snaps perpendicular foot on target; if invoked before 1st point: constrains rubberband perpendicular to target)*
5. `Percent` *(prompts for percentage `p` along clicked line/arc; `0` = clicked end, `100` = far end, `<0` or `>100` = extension)*
6. `Object` *(nearest point anywhere on target entity geometry)*
7. `Intersection` *(exact intersection of two overlapping objects nearest click)*
8. `Tangent` *(snap for 2nd point or pre-1st-point tangent constraint on circle/arc/ellipse/curve)*
9. `Closest` *(nearest defining vertex/control point)*
10. `Center` *(center of circle/arc or centroid of closed polygon)*
11. `Quadrant` *(cardinal `0°`, `90°`, `180°`, `270°` point on circle/arc/ellipse)*
12. `Parallel` *(invoked after placing 1st point of a line: constrains rubberband parallel to clicked reference line)*

### 3.5 `Zooms` Cascading Context Submenu (Canvas & `Bird's Eye View`)
1. `Redraw`
2. `---`
3. `Zoom All`
4. `Zoom In`
5. `Zoom Out`
6. `Zoom Previous`
7. `Zoom Window`
8. `Zoom Selected`
9. `---`
10. `Pan`
11. `Dynamic Pan`

---

## 4. Component Catalog Editor — Top Menu Bar (8 Menus)

Top-level horizontal menu strip order:
`&File` | `&Edit` | `&View` | `&Component` | `&Query` | `&Window` | `&Tools` | `&Help`

### 4.1 `File` Menu (Catalog Editor)
1. `&New` (`Ctrl+N`) — Creates blank catalog file in default catalog folder and prompts reminder to populate `Pipe Fitting Matching Table` and `Supplier Code Multipliers` first.
2. `&Open...` (`Ctrl+O`) — Opens an existing component catalog file in a new MDI child window (multiple catalogs may be open simultaneously).
3. `&Close` — Closes active catalog child window (prompts `[Yes]` save / `[No]` discard / `[Cancel]`).
4. `&Save Copy As...` (`Ctrl+S`) — Saves copy of active catalog to a new filename.
5. `&Merge...` (`Ctrl+M`) — Opens `Merge Databases` dialog (`Source` catalog [read-only], `Destination` catalog [modified], `[Merge]`); appends non-duplicate `[Description + Warehouse Code]` records and writes merge log report.
6. `---`
7. `&1 .. &4 <Recent Catalogs>` — Reopens recent catalog (full path previewed in Status Bar).
8. `---`
9. `E&xit` — Prompts to save modified catalogs and exits Catalog Editor.

### 4.2 `Edit` Menu (Catalog Editor)
1. `&Undo` (`Ctrl+Z`) — Undoes last field or record edit.
2. `&Redo` (`Ctrl+R`) — Redoes last undone edit.
3. `Undo &Record` — Reverts all modified fields on the currently edited row back to their pre-edit state.
4. `---`
5. `Cu&t` (`Ctrl+X`), `&Copy` (`Ctrl+C`), `&Paste` (`Ctrl+V`) — Cell text clipboard operations.
6. `---`
7. `Copy Component` (`Ctrl+Shift+C`) — Copies 1 or more full component rows (selected via left grey margin boxes), including all child assembly items or linked nozzles.
8. `Paste Component` (`Ctrl+Shift+V`) — Pastes copied component record(s) into the target catalog (auto-routing to their native component group tab regardless of currently viewed tab, and appending `~` to `Description` on collision).
9. `---`
10. `&Find...` (`Ctrl+F`) — Searches current column of active tab (`Find what`, `Match Case`, `Up`/`Down`, `[Find Next]`).
11. `&Replace...` (`Ctrl+H`) — Searches and replaces within current column of active tab (`Find what`, `Replace with`, `Match Case`, `[Find Next]`, `[Replace]`, `[Replace All]`).
12. `&Find next` (`F3`) — Jumps to next match.
13. `&Find previous` (`Shift+F3`) — Jumps to previous match.

### 4.3 `View` Menu (Catalog Editor)
1. `✓ &Curve Fit` (`Ctrl+T`) — Toggles visibility of the right-side docked `Curve Fit` panel.
2. `✓ &Status Bar` — Toggles visibility of the bottom Catalog Editor status bar.

### 4.4 `Component` Menu (Catalog Editor)
1. `&Add Item` (`Shift+Enter`) — Opens modal `Add <Component>` dialog for active tab.
2. `&Edit Item` (`Enter`) — Opens modal `Edit <Component>` dialog for highlighted row *(note: grid cells can also be edited directly inline without opening this dialog)*.
3. `&Delete Item` (`Delete` / `Backspace`) — Deletes highlighted component(s); warns and removes member reference if component belongs to any Assembly.
4. `---`
5. `&New Assembly` — Opens modal `New Assembly` header dialog (**`[Continue]`** and `[Cancel]` buttons; `Wholesale Price` and `Retail Price` disabled/auto-summed) copying template attributes from highlighted row without auto-adding that row as a member (**disabled on `Pipes`, `Tapes`, and `Wires`**). Clicking **`[Continue]`** enters multi-tab assembly-picking mode.
6. `E&dit Assembly` — Enters multi-tab assembly-member edit mode for the highlighted Assembly, displaying its current members in the lower `Assembly Items` sheet (double-clicking a row in `Assembly Items` opens a quantity edit prompt to change its `Quantity`).
7. `Add &to Assembly` — While in assembly-picking mode, clicking `Add to Assembly` (or single-clicking a row's left grey margin box, or double-clicking a row's `Description` on any component tab) pops up a modal **`Quantity`** dialog and appends that item + quantity to `Assembly Items` (rejecting self-reference cycles and $>1$ outlet in an Outlet assembly).
8. `&Remove From Assembly` — Removes highlighted constituent row from lower `Assembly Items` sheet.
9. `&Finish Assembly` — Validates ($\ge 1$ member), exits assembly-picking mode, and commits the Assembly with summed constituent wholesale/retail prices.
10. `---`
11. `Edit &Nozzles` — **Toggle command** (`Outlets` tab only, non-Demand-Point): first click enters nozzle-linking mode for the highlighted `Outlet` (displaying linked nozzles in lower `Assembly Items` sheet); **clicking `Edit Nozzles` a second time exits nozzle-linking mode**.
12. `Add No&zzles` — While `Edit Nozzles` mode is active, switches to the `Nozzles` tab (if not already there) and links highlighted `Nozzles` record(s) directly to the active `Outlet` (no modal sub-dialog).
13. `Re&move Nozzles` — Unlinks highlighted nozzle from the active `Outlet` in the lower `Assembly Items` sheet.

### 4.5 `Query` Menu (Catalog Editor)
*(Visible only when `Tools -> Options -> Show Query tab` is checked)*
1. `&Execute Query` (`F5`) — Executes the SQL `SELECT` or `UPDATE` query in the lower `Query` editor against the active catalog (displaying editable `SELECT` result rows in the upper grid).
2. `&Save Query` — Saves current SQL text under a user-specified name in the `Query name:` preset dropdown list.
3. `&Delete Query` — Removes selected saved query from the preset list.
4. `&Reload Query` — Discards unsaved SQL edits and reloads the saved query definition.

### 4.6 `Window` Menu (Catalog Editor)
1. `&Cascade` — Overlaps open MDI catalog windows diagonally.
2. `&Tile` — Tiles open MDI catalog windows **horizontally top-to-bottom (stacked one below the other)** so full multi-column component grids remain visible for cross-catalog viewing and `Copy/Paste Component`.
3. `&Arrange Icons` — Tidies minimized MDI child icons.
4. `---`
5. `1..N <Open Catalog List>` — Switches active focus among currently open catalogs.

### 4.7 `Tools` Menu (Catalog Editor)
1. `&Clean Fields` — Requires closing open catalogs first; creates backup copy and normalizes string field lengths and numeric floating-point fields across a selected catalog file.
2. `&Delete Orphan Nozzles` — Scans active catalog and deletes any `Nozzles` records not linked to at least one `Outlet`.
3. `&Units...` — Opens shared `Units` configuration dialog (synchronized with Main Design Workspace).
4. `&Options...` — Opens 2-section Catalog Editor Options dialog:
   - *Warnings and Errors:* `Warn before deleting a component`, `Show errors in internal structure when noticed` (recommended checked).
   - *Application:* `Open database on startup` (`Default database` vs `Last database`), `Show Query tab` checkbox.
5. `C&ustomize...` — Opens 2-tab toolbar customization dialog (`Toolbars`, `Commands`) for the Catalog Editor toolbar.
6. `&Language...` — Selects UI display language.

### 4.8 `Help` Menu (Catalog Editor)
1. `&Contents` (`F1`) — Opens Catalog Editor Help topics.
2. `&About...` — Displays Catalog Editor version metadata.

---

## 5. Report Viewer Window — Top Menu Bar (2 Menus)

### 5.1 `File` Menu (Report Viewer)
1. `&Save...` — Exports rendered report to disk as `Rich Text Format (*.rtf)`, `HTML Format (*.htm)`, or `Text Format (*.txt)`.
2. `&Print...` — Prints report via standard OS print dialog (using default printer from `File -> Reports Print Setup...`).
3. `✓ Pre&view` — Toggles full-page scaled preview fit vs. scrollable reading zoom.
4. `---`
5. `E&xit` — Closes the Report Viewer window and returns to the Main Design Workspace.

### 5.2 `Edit` Menu (Report Viewer)
1. `&Jump...` — Prompts for 1-based page number and scrolls directly to that page.
2. `&Copy` — Prompts to copy either current page or entire report (RTF + tabular text) to system clipboard.
3. `Set &Font...` — Selects fixed-width monospace font for plain-text style reports.

---

## 6. Master Keyboard & Mouse Shortcut Reference

| Shortcut / Gesture | Context | Action |
|---|---|---|
| `F1` | Any window / dialog | Open context-sensitive Help Topics |
| `F3` / `Shift+F3` | Catalog Editor | Find Next / Find Previous in active column |
| `F5` | Main Canvas / Catalog `Query` tab | `View -> Redraw` (Main Canvas) / `Query -> Execute Query` (Catalog Editor) |
| `F9` | `Select Object` or `Draw` tool | Zero relative distance (`d = 0`) and angle (`a =`) on Status Bar at cursor |
| `Esc` (once) | Main Canvas | Abort long redraw; finish `Double Line`/`Continuous Line`/`Curve`/`Multiple Copy`; cancel `Leader`/`Datum` or in-place layer rename |
| `Esc, Esc` (twice rapidly) | Main Canvas | Clear current selection and return to default `Select Object` pointer mode |
| `PgUp` / `PgDn` | Main Canvas | `View -> Zoom In` / `View -> Zoom Out` |
| `Del` / `Backspace` | Main Canvas / Layer Bar / Catalog | Delete selected canvas entities, user layer/group/view, or catalog component |
| `Space` | Layer Bar (`Layers` tab) | Toggle `Show`/`Print` checkboxes across highlighted layer rows |
| `Enter` | Direct Entry / Dialogs / Layer Bar / Catalog | Execute typed `L` / `L,<A` / `X,Y`; recalculate coupled `Outlet` nozzle fields; activate Layer Group/View; `Edit Item` in Catalog |
| `Ctrl+Enter` | `Leader / Datum Settings` text box | Insert line break inside multi-line Leader / Datum callout text |
| `Shift+Enter` | Catalog Editor | `Component -> Add Item` |
| `<Letter Key>` | Any Catalog Component Dropdown | Jump immediately to first component description starting with typed letter |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | Main Window & Catalog Editor | `New` / `Open` / `Save` (`Save Copy As` in Catalog Editor) |
| `Ctrl+P` | Main Window | `File -> Print...` |
| `Ctrl+Z` | Main Window / Catalog Editor | `Edit -> Undelete` (Main Window) / `Edit -> Undo` (Catalog Editor) |
| `Ctrl+R` | Catalog Editor | `Edit -> Redo` |
| `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | Dialogs / Text / Coordinates / Catalog | Cut / Copy / Paste (`Ctrl+V` in `X` coordinate box splits `"X Y"` pair from `Object Info` across both `X` and `Y` boxes) |
| `Ctrl+I` | Main Window (`[OPTIONAL LEGACY]`) | `Edit -> Open OLE Item` |
| `Ctrl+F` / `Ctrl+H` | Catalog Editor | `Find` / `Replace` in active column |
| `Ctrl+M` | Catalog Editor | `File -> Merge...` |
| `Ctrl+T` | Catalog Editor | Toggle right-side `Curve Fit` docked panel |
| `Ctrl+G` | Main Window | `View -> Goto Coords` |
| `Ctrl+L` | Main Window | Toggle right-side `Layer Bar` docked panel |
| `Ctrl+Shift+A` | Main Window | `Modify -> Clear Selection` |
| `Ctrl+Shift+H` | Main Window | `Right-click -> Layers -> Hide <SelectedEntityLayer>` |
| `Ctrl+Shift+L` | Main Window | `Right-click -> Layers -> Show Layer` (opens hidden-layer unhide picker) |
| `Ctrl+Shift+I` | Main Window | Cycle Status Bar `Info Panel` metric |
| `Ctrl+Shift+C` | Main Window / Catalog Editor | `Select Connected` hydraulic network (Main Window) / `Copy Component` (Catalog Editor) |
| `Ctrl+Shift+V` | Catalog Editor | `Paste Component` |
| `Ctrl+Shift+S` | Main Window | Cycle Status Bar `Snap Panel` (`Connect` $\rightarrow$ `Place` $\rightarrow$ `Grid`) |
| `Ctrl+Shift+F` | Main Window | Toggle Status Bar `Selection Filter` active state |
| `Ctrl` (held during point placement) | Main Canvas | Temporarily invert `Ortho Mode` (engages Ortho if off; disengages if on) |
| `Ctrl` (held during any `Select` tool) | Main Canvas (`Window`/`Crossing`/`Lasso`/etc.) | **Deselect** matching entities while keeping rest of selection intact |
| `Alt` (held during point placement) | Main Canvas | Temporarily suspend active `Running Snaps` |
| `Ctrl` + Left-Click | `Select Object` mode | Open overlapping-entity disambiguation popup list at cursor (single-click popup row selects entity) |
| Left-Button Press & Drag | `Select Object` mode | Enter transient `Window-select` rectangle mode (works in both Single Select and Multiselect) |
| `Shift` + Left-Click | `Select Object` (`Single Select` mode) | Add/toggle entity in current selection |
| `Shift` + Left-Click | Placing `Control Valve`, `Water Supply`, `Area`, or Mainline `Outlet`/`Sprayline` | Auto-accept default auto-numbered Name without showing popup Name dialog |
| `Shift` + Left-Click | 2nd+ placement in any `Copy` tool | Repeat previous copy parameters without reopening Copy dialog |
| Double Left-Click | `Select Object` mode / Multi-Point Draw tools | Open `Modify -> Change` dialog (`Select Object`); finish `Double Line`, `Continuous Line`, `Polyline`, `Irregular Polygon`, `Continuous Bezier`, `Spline`, or `Linear Dimension` |
| Middle Mouse Drag | Main Canvas | Transient `Dynamic Pan` |
| Mouse Wheel / `Shift+Wheel` / `Ctrl+Wheel` | Main Canvas | Default (`Reverse` unchecked): Forward rotation = **Zoom Out** / **Scroll Up** / **Scroll Left**; Backward rotation = **Zoom In** / **Scroll Down** / **Scroll Right** (`Settings -> Mouse`) |
