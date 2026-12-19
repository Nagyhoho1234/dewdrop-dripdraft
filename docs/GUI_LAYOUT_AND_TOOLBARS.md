# Graphical User Interface Layout, Toolbars & Docked Panels Specification

## 1. Purpose & Scope

This document defines the complete visual layout, window docking architecture, top button toolbars, left vertical button toolbars, right-side vertical toolbars and docked panels, central canvas visual states, floating navigator windows, and bottom status-bar panels across all windows of **the application**:
1. **Main Design Workspace Window** (Section 2)
2. **Component Catalog Editor Window** (Section 3)
3. **Report Viewer Window** (Section 4)

Companion UI documents:
- `MENUS_AND_COMMANDS.md` — Full menu-bar hierarchy, submenus, right-click context menus, command state machines, and keyboard/mouse shortcuts.
- `DIALOGS_AND_CONTROLS.md` — Exhaustive field-by-field and control-by-control specification of all modal and modeless dialogs.
- `REPORTS_TEMPLATES_AND_UI_APPENDICES.md` — Rendered report card layouts, standalone Report Template Editor, Plot Template & Legend authoring rules, 51 line types, 18 catalog sort orders, 256-color palettes, label/plot keywords, and Screen Message dialog anatomy.
- `METHODS_AND_ALGORITHMS.md` — Complete mathematical equations, canonical storage units, step-by-step layout/fitting/DEM/CAD/maintenance algorithms, tolerance formulas, and `UNKNOWN` boundaries for every method invoked by the UI.

---

## 2. Main Design Workspace Window

### 2.1 Overall Spatial Architecture

The Main Design Workspace Window uses a desktop CAD docking frame divided into five primary regions around the central 2D plan viewport:

```text
+------------------------------------------------------------------------------------------------------+
| [App Icon] <ProjectName> - The Application                                            [_] [Max] [X]  |
+------------------------------------------------------------------------------------------------------+
| File | Edit | View | Draw | Hydraulic | Electrical | Settings | Modify | Tools | Design | Reports ...|
+------------------------------------------------------------------------------------------------------+
| [|| File Toolbar ] [|| Electric Toolbar ] [|| Hydraulic Toolbar            ] [|| Tool Toolbar ]      |
+----+----+-----------------------------------------------------------------------------+----+---------+
| || | || |                                                                           ^ | || | Layer   |
| Z  | M  |                                                                           | | D  | Bar     |
| o  | o  |                                                                           | | r  | [Pin][X]|
| o  | d  |                     CENTRAL 2D PLAN CANVAS                                | | a  +---------+
| m  | i  |                                                                           | | w  | Name|E|P|
|    | f  |          +------------------------+                                       S | i  | ...     |
| T  | y  |          | Birds Eye          [X] |   (Optional Floating Thumbnail)       c | n  |         |
| b  |    |          |  +------------------+  |                                       r | g  +---------+
| r  | T  |          |  |   [Red Box]      |  |                                       o |    | Layer   |
+----+ b  |          |  +------------------+  |                                       l | T  | Props   |
| || | r  |          +------------------------+                                       l | b  +---------+
| S  |    |                                                                           | | r  | [+][-]  |
| e  |    |                                                                           v |    +---------+
| l  |    |<========================= Horizontal Scrollbar ============================>|    |Lyr|Grp|V|
+----+----+-----------------------------------------------------------------------------+----+---------+
| Prompt / Direct Entry / Flow Check | x,y = -10.16m, 230.1m | d = 230.32m a = 92.53° | Info|Snap|Fltr |
+------------------------------------------------------------------------------------------------------+
```

- **REQ-GUI-001 (Single-Instance Window & Title Bar):** Only one instance of the Main Design Workspace Window may run at a time. The window title bar displays the application icon on the left, the active project name (`Untitled` before first save, or the saved project filename), and standard OS window `Minimize`, `Maximize/Restore`, and `Close [X]` buttons on the right.
- **REQ-GUI-002 (Docking Toolbar Standards):**
  - The application provides **11 built-in button toolbars**: `File`, `Electric`, `Hydraulic`, `Tool`, `Design`, `Dimension`, `Snap`, `Zoom`, `Select`, `Modify`, and `Drawing`, plus user-created custom toolbars.
  - Every docked toolbar displays a drag grip (`||` on horizontal bars, `=` on vertical bars). Left-clicking anywhere on a toolbar background/grip (outside a button) and dragging undocks the toolbar into a **floating palette window** (resizable by dragging its window border) or docks it along the **Top**, **Left**, **Right**, or **Bottom** frame edges.
  - Right-clicking anywhere on any toolbar or button opens the **Toolbar Customize** dialog (`View -> Toolbars`).
  - Toolbar visual presentation is governed globally by three flags in `View -> Toolbars`:
    - `Show ToolTips`: displays hover tooltips when the cursor pauses over a button.
    - `Cool Look`: renders flat modern button chrome (border highlights on hover/active state) instead of raised 3D bevels.
    - `Large Buttons`: scales toolbar icons between standard (`16x16` px icon / `24x24` px button) and large (`24x24` px icon / `32x32` px button) sizes.
  - Toolbar visibility, docking edge, row/column order, style flags, and custom button assignments persist across sessions in local user configuration storage.

---

### 2.2 Top Window Zone: Menu Bar & Top Horizontal Button Toolbars

#### 2.2.1 Main Menu Bar Strip
Immediately below the title bar sits a single-row horizontal menu bar containing **14 top-level drop-down menus** in the exact left-to-right order:

`File` | `Edit` | `View` | `Draw` | `Hydraulic` | `Electrical` | `Settings` | `Modify` | `Tools` | `Design` | `Reports` | `Plot Template` | `User Tools` | `Help`

*(Every menu item, mnemonic, accelerator, and state rule is specified in `MENUS_AND_COMMANDS.md`.)*

#### 2.2.2 Default Top Docked Button Toolbars
By default, four horizontal toolbars are docked side-by-side in a single top toolbar row directly beneath the Menu Bar (with three additional toolbars—`Design`, `Dimension`, and `Snap`—available to dock at the top via `View -> Toolbars`).

##### A. `File` Toolbar (Default: Top Row, Far Left)
| Order | Button Label / Tooltip | Icon Visual Description | Shortcut | Button Type & State Behavior | Mapped Menu Command |
|---:|---|---|---|---|---|
| 1 | `New` | Blank white page with dog-eared top-right corner | `Ctrl+N` | Immediate action | `File -> New` |
| 2 | `Open` | Open yellow file folder with green outward arrow | `Ctrl+O` | Opens file dialog | `File -> Open...` |
| 3 | `Save` | Blue 3.5" floppy disk | `Ctrl+S` | Immediate action (or Save As if `Untitled`) | `File -> Save` |
| — | *(Separator)* | Vertical divider line | — | — | — |
| 4 | `Cut` | Pair of scissors | `Ctrl+X` | Disabled on plan canvas (enabled in text/OLE contexts) | `Edit -> Cut` |
| 5 | `Copy` | Two overlapping white pages | `Ctrl+C` | Disabled on plan canvas (enabled in text/report contexts) | `Edit -> Copy` |
| 6 | `Paste` | Yellow clipboard holding a document sheet | `Ctrl+V` | Modal 2-click placement tool (enabled when clipboard holds pasteable content) | `Edit -> Paste` |
| — | *(Separator)* | Vertical divider line | — | — | — |
| 7 | `Print` | Desktop sheet-fed printer | `Ctrl+P` | Opens Print dialog | `File -> Print...` |
| 8 | `Help Topics` | Blue circle with white `?` question mark | `F1` | Opens online help window | `Help -> Help Topics` |
| 9 | `Support / Documentation Help` *(optional)* | Green circle with white `?` question mark | — | Opens supplementary help/forum documentation | `Help` menu actions |
| 10 | `Web / Online Portal` *(optional)* | Blue/green Earth globe icon | — | Opens online documentation portal | `Help` menu actions |

##### B. `Electric` Toolbar (Default: Top Row, Second from Left)
*(Note: Electrical tools place entities on the `ELECTRICAL` layer strictly for CAD drafting, legends, labeling, and BOM/costing takeoff; they trigger zero electrical calculations.)*

| Order | Button Label / Tooltip | Icon Visual Description | Button Type & State Behavior | Mapped Menu Command |
|---:|---|---|---|---|
| 1 | `Light` | Illuminated glass lightbulb with yellow base | Latched placement tool (opens `Light` dialog first, then click-to-place) | `Electrical -> Light` |
| 2 | `Wire` | Diagonal insulated multi-core cable end | Latched chained-line tool (opens `Wire` dialog first, then click vertices; `Right-click -> Restart` ends run) | `Electrical -> Wire` |
| 3 | `Controller` | Wall-mount irrigation controller box with red station indicator dots | Latched placement tool (dialog first, then click-to-place) | `Electrical -> Controller` |
| 4 | `Misc. Electrical` | Black power adapter block with cord and 2-prong yellow plug | Latched placement tool (dialog first, then click-to-place) | `Electrical -> Misc. Electrical` |
| 5 | `Junction (Electrical)` | Grey circular multi-port electrical junction hub | Latched placement tool (dialog first, then click-to-place) | `Electrical -> Junction` |

##### C. `Hydraulic` Toolbar (Default: Top Row, Third from Left)
*(Note: If geometric objects are currently selected when a hydraulic toolbar button is clicked, the tool prompts to convert the selected geometric objects into that hydraulic entity type instead of entering freehand placement.)*

| Order | Button Label / Tooltip | Icon Visual Description | Button Type & State Behavior | Mapped Menu Command |
|---:|---|---|---|---|
| 1 | `Water Supply` | Blue double-ring circle enclosing bold `W` | Latched placement tool (**click canvas location first**, then opens `Water Supply` dialog; singleton max 1 per project) | `Hydraulic -> Water Supply` |
| 2 | `Pump` | Blue centrifugal volute pump casing with discharge flange | Latched placement tool (opens `Pump` dialog first, then click inline on pipe) | `Hydraulic -> Pump` |
| 3 | `Control Valve` | Teal globe valve body with vertical stem and red T-handle | Latched placement tool (opens `Control Valve` dialog first, then click location/pipe $\rightarrow$ opens `Zone Name` dialog unless `<Shift>` held) | `Hydraulic -> Control Valve` |
| 4 | `Pipe` | Diagonal green flanged pipe section | Latched chained-line tool (opens `Pipe` dialog first, then click chained vertices; `Right-click -> Restart` ends chain) | `Hydraulic -> Pipe` |
| 5 | `Sprayline` | Diagonal green pipe section emitting blue upward water spray jets | Latched chained-line macro (opens `Sprayline` dialog first, then click vertices; decomposes immediately into discrete `Pipes` and `Outlets`) | `Hydraulic -> Sprayline` |
| 6 | `Tape` *(Dripline — Milestone 13 / optional scope)* | Diagonal green pipe with blue water droplet | Latched multi-segment polyline tool (opens `Tape` dialog first, then click vertices; `Right-click -> Done` finishes run) | `Hydraulic -> Tape` |
| 7 | `Area` | Green closed irregular polygon boundary outline | Latched polygon tool (**draw closed boundary first** via `Right-click -> Close`, then opens `Area` dialog) | `Hydraulic -> Area` |
| 8 | `Autohead` | Green L-shaped turf polygon containing three red/white sprinkler coverage circles | Latched polygon macro (opens `Outlet` dialog first to pick head/nozzle/riser, then draw closed lasso polygon to auto-populate heads) | `Hydraulic -> Autohead` |
| 9 | `Junction` | Green 3-way pipe Tee fitting | Latched placement tool (opens `Junction` dialog first, then click pipe intersection) | `Hydraulic -> Junction` |
| 10 | `Outlet` | Green pop-up sprinkler body with nozzle stem | Latched placement tool (opens `Outlet` dialog first, then click points/pipe ends to place/connect) | `Hydraulic -> Outlet` |
| 11 | `Misc. Hydraulic` | Green inline flanged valve/regulator body | Latched placement tool (opens `Misc. Hydraulic` dialog first, then click inline on pipe) | `Hydraulic -> Misc. Hydraulic` |

##### D. `Tool` Toolbar (Default: Top Row, Fourth from Left — 3 Default Buttons)
By default, the docked `Tool` toolbar displays **3 buttons** (`Create Labels`, `Update Labels`, `Insert OLE`); the remaining 5 `Tools`-menu commands (`Create Wetted Radii`, `Create Symbol`, `Convert to Elevations`, `Connect Outlets`, and `Object Info`) belong to the `Tool` customization category and can be added to any toolbar via `View -> Toolbars -> Commands`:

| Order | Button Label / Tooltip | Icon Visual Description | Default Visibility | Button Type & State Behavior | Mapped Menu Command |
|---:|---|---|---|---|---|
| 1 | `Create Labels` | White rectangular label frame reading `50 mm` | **Docked by default** | Action / modal click tool (labels selected items if selection exists; otherwise latches to click individual items) | `Tools -> Create Labels` |
| 2 | `Update Labels` | Two linked label boxes (`18` $\rightarrow$ `19`) with curved update arrow | **Docked by default** | Immediate action (regenerates all existing automatic labels in project) | `Tools -> Update Labels` |
| 3 | `Insert OLE` *(optional legacy)* | Framed embedded document window icon | **Docked by default** | Modal 2-corner rectangle placement (enabled when clipboard holds embeddable data; displays Page 1 only) | `Tools -> Insert OLE` |
| 4 | `Create Wetted Radii` | Green sprinkler arc sector | Optional (`Tool` category) | Latched click tool (click outlets missing wetted radii to generate arcs) | `Tools -> Create Wetted Radii` |
| 5 | `Create Symbol` | Custom symbol block icon | Optional (`Tool` category) | Modal dialog action (requires $\ge 1$ selected entity) | `Tools -> Create Symbol` |
| 6 | `Convert to Elevations` | Blue line converting to brown `22` contour line | Optional (`Tool` category) | Action on selection or latched click tool (opens full `Contour` or `Spot Height` dialog) | `Tools -> Convert to Elevations` |
| 7 | `Object Info` | Information `i` inspector badge | Optional (`Tool` category) | Opens read-only geometric/hydraulic `Object Information` dialog for selected object | `Tools -> Object Info` |
| 8 | `Connect Outlets` | Green sprinkler head joining diagonal blue pipe | Optional (`Tool` category) | Opens `Outlet Connector` dialog (auto-connects unconnected outlets within max distance) | `Tools -> Connect Outlets` |

##### E. Optional Toggleable Top Toolbars (`Design`, `Dimension`, `Snap`)
Hidden by default and toggleable via `View -> Toolbars`, containing buttons mapped 1-to-1 to their respective menus:
- **`Design` Toolbar (5 buttons):** `Design Parameters` (sliders/gear icon), `Design` (hydraulic solver gears), `Clear Connectivity Marks` (erase red cross-circle marker), `Computer Selection of Fittings` (pipe fitting assembly icon), `Pipe Fitting Matching Table` (pipe-to-fitting matrix icon).
- **`Dimension` Toolbar (7 buttons):** `Linear` (`Draw -> Dimension -> Linear`), `Angular` (`Draw -> Dimension -> Angular`), `Radial` (`Draw -> Dimension -> Radial`), `Diameter` (`Draw -> Dimension -> Diameter`), `Ordinate` (`Draw -> Dimension -> Ordinate`), `Leader` (`Draw -> Dimension -> Leader`), `Datum` (`Draw -> Dimension -> Datum`). *(Note: There are no separate `Dimension Settings` or `Leader / Datum Settings` buttons; clicking any of the 5 standard dimension buttons automatically opens the `Dimension Settings` dialog first, and clicking `Leader` or `Datum` automatically opens the `Leader / Datum Settings` dialog first.)*
- **`Snap` Toolbar (13 buttons):** One-shot snap buttons (`Place`, `Midpoint`, `Endpoint`, `Perpendicular`, `Percent`, `Object`, `Intersection`, `Tangent`, `Closest`, `Center`, `Quadrant`, `Parallel`) plus `Running Snaps` dialog launcher.

---

### 2.3 Left Window Zone: Dual-Column Vertical Button Toolbars

Along the left frame edge of the Main Design Workspace Window (to the left of the central plan canvas), **two vertical button columns** are docked side-by-side:
1. **Left Outer Vertical Column:** `Zoom` Toolbar (top half) stacked above `Select` Toolbar (bottom half).
2. **Left Inner Vertical Column:** `Modify` Toolbar (full height).

#### 2.3.1 Left Outer Column — Upper Stack: `Zoom` Vertical Toolbar
| Order (Top $\rightarrow$ Bottom) | Button Label / Tooltip | Icon Visual Description | Shortcut | Behavior | Mapped Menu Command |
|---:|---|---|---|---|---|
| 1 | `Zoom In` | Magnifying glass with blue `+` sign | `PgUp` | Immediate center zoom-in by `1 / Zoom Factor` | `View -> Zoom In` |
| 2 | `Zoom Out` | Magnifying glass with blue `-` sign | `PgDn` | Immediate center zoom-out by `Zoom Factor` | `View -> Zoom Out` |
| 3 | `Redraw` | Magnifying glass enclosing bold blue `R` | `F5` | Immediate canvas repaint (`Esc` aborts) | `View -> Redraw` |
| 4 | `Zoom All` | Magnifying glass with 4 outward blue cardinal triangles | — | Fits all entities on visible (`Show`) layers | `View -> Zoom All` |
| 5 | `Zoom Previous` | Magnifying glass with counter-clockwise curved blue arrow | — | Toggles previous viewport extent | `View -> Zoom Previous` |
| 6 | `Zoom Window` | Magnifying glass over dashed selection rectangle | — | Latched 2-click tool (click corner 1, move, click corner 2; no drag) | `View -> Zoom Window` |
| 7 | `Zoom Selected` | Magnifying glass over red-bordered highlighted rectangle | — | Zooms to bounding box of current selection | `View -> Zoom Selected` |
| 8 | `Pan` | Magnifying glass with double-headed horizontal arrow (`<->`) | — | Latched 1-click re-centering tool | `View -> Pan` |
| 9 | `Dynamic Pan` | Magnifying glass with 4-way pan arrows | Middle-drag | Latched left-button click-and-drag pan mode | `View -> Dynamic Pan` |
| 10 | `Goto Coords` | Magnifying glass enclosing blue `xy` | `Ctrl+G` | Opens `Goto Coords` `(X, Y)` modal dialog | `View -> Goto Coords` |
| 11 | `Birds Eye View` | Magnifying glass enclosing a human eye icon | — | Toggle button (opens/closes floating `Bird's Eye View` window) | `View -> Birds Eye View` |

#### 2.3.2 Left Outer Column — Lower Stack: `Select` Vertical Toolbar (10 Default Buttons)
By default, the docked `Select` vertical toolbar displays **10 buttons** top-to-bottom (`Select Connected` and `Selection Filter` are available in the `Select` toolbar customization category, or via `Modify` menu / Status Bar panels):

| Order (Top $\rightarrow$ Bottom) | Button Label / Tooltip | Icon Visual Description | Shortcut | Behavior | Mapped Menu Command |
|---:|---|---|---|---|---|
| 1 | `Select Object` | White pointer arrow inside grey frame | `Esc, Esc` | Default latched pointer tool (depressed when active; left-button press-and-drag enters `Window` select; holding `<Ctrl>` with any selection tool deselects matching objects) | `Modify -> Select Object` |
| 2 | `Select Window` | Solid-border rectangle enclosing geometric shapes | — | Latched 2-click rectangle tool (selects items strictly inside) | `Modify -> Select -> Window` |
| 3 | `Select Crossing` | Dashed-border rectangle intersecting geometric shapes | — | Latched 2-click rectangle tool (selects items inside or crossing border) | `Modify -> Select -> Crossing` |
| 4 | `Select Lasso` | Freeform multi-vertex closed polygon loop around shapes | — | Latched multi-click polygon selection (`Right-click -> Close` or crossing last segment over first corner) | `Modify -> Select -> Lasso` |
| 5 | `Select Last Object` | Pointer arrow highlighting most recent entity | — | Immediate action (selects last created entity) | `Modify -> Select -> Last Object` |
| 6 | `Select Adjoining` | Chained line segments sharing endpoints | — | Immediate/click action (selects contiguous endpoint-sharing geometry) | `Modify -> Select -> Adjoining` |
| 7 | `Select Screen` | Monitor frame enclosing shapes | — | Immediate action (selects all visible entities totally or partially inside current viewport) | `Modify -> Select -> Screen` |
| 8 | `Select All` | Cluster of all highlighted shapes | — | Immediate action (selects all entities on visible layers matching filter) | `Modify -> Select -> All` |
| 9 | `Invert Selection` | Split black/white pointer arrow | — | Immediate action (flips selected vs unselected items on visible layers) | `Modify -> Invert Selection` |
| 10 | `Clear Selection` | White pointer arrow overlaid with red `X` | `Ctrl+Shift+A` | Immediate action (deselects all items) | `Modify -> Clear Selection` |
| *(Opt)* | `Select Connected` | Connected pipe-and-node network icon | `Ctrl+Shift+C` | Optional toolbar button (also on `Status Bar -> Info` right-click & `Modify -> Select -> Connected`) | `Modify -> Select -> Connected` |
| *(Opt)* | `Selection Filter` | Funnel / filter dialog icon | `Ctrl+Shift+F` (toggle) | Optional toolbar button (opens `Selection Filter` criteria dialog) | `Modify -> Selection Filter` |

#### 2.3.3 Left Inner Column: `Modify` Vertical Toolbar (21 Default Buttons)
*(Note: For `Move`, `Move Point`, `Copy`, `Rotate`, and `Resize`, pre-selecting objects before clicking the button executes the operation **once** and exits to `Select Object`; clicking the button with nothing selected latches the tool in a single-object repeat loop until `<Esc>`.)*

| Order (Top $\rightarrow$ Bottom) | Button Label / Tooltip | Icon Visual Description | Behavior | Mapped Menu Command |
|---:|---|---|---|---|
| 1 | `Change` | Single green chameleon icon | Opens property dialog for selected object(s) (if heterogeneous types are selected, opens `Drawing Properties` then `Change / Match` dialog; double-click in `Select Object` also invokes `Change`) | `Modify -> Change` |
| 2 | `Change Type` | Two overlapping green chameleons | Requires current selection $\rightarrow$ click template object $\rightarrow$ edit dialog $\rightarrow$ `Match / Change` dialog | `Modify -> Change Type` |
| 3 | `Delete` | Bold red `X` | Deletes current selection (with confirmation prompt) or latches to click item | `Modify -> Delete` |
| 4 | `Delete Type` | Red `X` overlaid on two green chameleons | Requires current selection $\rightarrow$ click template object $\rightarrow$ `Delete <Type>` Match dialog | `Modify -> Delete Type` |
| 5 | `Move` | Dashed square with diagonal arrow to solid square | Topology-preserving move (stretches connected pipes; **1-click** direct placement when moving a single point hydraulic symbol; 2-click base-to-destination vector otherwise) | `Modify -> Move` |
| 6 | `Move Point` | Single vertex square dragged along diagonal red-tipped arrow | Vertex drag (requires $\le 1$ geometric/area item; disallowed on pipe ends) | `Modify -> Move Point` |
| 7 | `Linear Copy` | Diagonal line of 3 repeated squares | Opens `Copy` (`Number of copies`) dialog $\rightarrow$ 2-click offset vector (`<Shift>` repeats without dialog) | `Modify -> Copy -> Linear` |
| 8 | `Radial Copy` | Circular ring of 6 dots around center | Opens `Copy` (`Number of copies`, `Span angle`) dialog $\rightarrow$ **1-click** array center point (selection stays at start of span while bounding boxes radiate dynamically around cursor) | `Modify -> Copy -> Radial` |
| 9 | `Array Copy` | `2 x 2` rectangular grid of 4 squares | Opens `Copy` (`Number of copies` = extra cols, `Number of rows` = total rows) dialog $\rightarrow$ 3-click origin + column-offset + row-offset vectors | `Modify -> Copy -> Array` |
| 10 | `Multiple Copy` | Cluster of 3 freely positioned squares | Pick base point $\rightarrow$ click arbitrarily many destination points (`<Esc>` or `Right-click -> Restart` ends; valid for connected hydraulics) | `Modify -> Copy -> Multiple` |
| 11 | `Mirror Copy` | Two triangles reflected across vertical axis line | 2-click reflection axis line | `Modify -> Copy -> Mirror` |
| 12 | `Offset Copy` | Two parallel concentric curves/lines | Opens `Copy` (`Offset Distance`, `Fixed Offset`) dialog $\rightarrow$ click target & side (single geometric object only) | `Modify -> Copy -> Offset` |
| 13 | `Rotate` | Curved rotation arrow pivoting vertical bar to horizontal | **1-click** rotation angle when rotating a single point hydraulic object (auto-pivots around symbol center); 2-click pivot + rotation angle otherwise | `Modify -> Rotate` |
| 14 | `Explode` | Black spherical bomb with yellow fuse spark | Immediate action on selection or click (geometric composites, dimensions, symbols, hatches, fills, and Plot Template legends) | `Modify -> Explode` |
| 15 | `Resize` | Small inner square expanding via arrow to outer square | Opens `Resize` (`Scale`, `Reference Point`: `Center` / `Bottom Left Corner` / `Specify Coordinates`) dialog (geometric objects only) | `Modify -> Resize` |
| 16 | `Scale Image` | Framed green landscape image with corner scale indicator | Click raster image $\rightarrow$ click 2 points of known distance $\rightarrow$ opens `Scale` (`Marked length`, `Scaled length`, `Scale`) dialog | `Modify -> Scale Image` |
| 17 | `Break` | Solid horizontal bar split by central gap | Click geometric object $\rightarrow$ click 1st and 2nd break points (geometric only) | `Modify -> Break` |
| 18 | `Move To Front` | Filled front square overlapping hollow back square | Immediate action on selection (`Z-Order` front) | `Modify -> Z-Order -> Move To Front` |
| 19 | `Move To Back` | Hollow front square overlapping filled back square | Immediate action on selection (`Z-Order` back; fills cannot move behind hydraulic items) | `Modify -> Z-Order -> Move To Back` |
| 20 | `Trim` | Three horizontal lines meeting a vertical cutting bar | **Pre-select line(s) to trim first** $\rightarrow$ click `Trim` $\rightarrow$ click cutting boundary object $\rightarrow$ click the **side of the line to retain** | `Modify -> Trim` |
| 21 | `Extend` | Three horizontal lines extending to meet a vertical boundary bar | **Pre-select line(s) to extend first** $\rightarrow$ click `Extend` $\rightarrow$ click target boundary object (extends immediately) | `Modify -> Extend` |

---

### 2.4 Right Window Zone: Right Vertical `Drawing` Toolbar & Docked `Layer Bar`

Along the right side of the Main Design Workspace Window (to the right of the canvas vertical scrollbar), **two vertical UI components** are docked side-by-side:
1. **Right Inner Vertical Column:** `Drawing` Button Toolbar (docked immediately between the canvas vertical scrollbar and the `Layer Bar`; may also be dragged to the left or top dock).
2. **Right Outer Docked Panel:** `Layer Bar` (`Ctrl+L`, dockable/floatable 3-tab layer, group, and view manager).

#### 2.4.1 Right Inner Column: `Drawing` Vertical Toolbar (30 Default Buttons)
All geometric tools inherit active `Layer` (default `DRAWING`), `Current Color` (default black), `Current Line Type` (default solid), and `Current Line Width` (default `1`) from `Settings -> Drawing`, and accept keyboard direct coordinate/distance/angle entry in the status bar. *(Note: `Double Line` is available via `Draw -> Line -> Double` or toolbar customization, and is not among the 30 default docked buttons; also note that the 3 `Curve` buttons `#14–16` sit above the 3 `Arc` buttons `#17–19`, matching the `Draw` menu order.)*

| Order (Top $\rightarrow$ Bottom) | Button Label / Tooltip | Icon Visual Description | Interaction Pattern | Mapped Menu Command |
|---:|---|---|---|---|
| 1 | `Point` | Small blue/black `+` point cross | Click canvas (or type `X,Y`) for each point | `Draw -> Point` |
| 2 | `Single Line` | Diagonal line segment with 2 endpoint dots | Click start point, click end point (repeats for new independent segments) | `Draw -> Line -> Single` |
| 3 | `Polyline` | Orthogonal stepped polyline with vertex nodes | Click chained polyline vertices (`Done`/`Close`/double-click/`Undo Vertex`/`Esc`) | `Draw -> Polyline` |
| 4 | `Continuous Line` | Multi-segment connected zig-zag line | Click start point, click chained vertices (`Done`/`Close`/double-click/`Esc`) | `Draw -> Line -> Continuous` |
| 5 | `2 Point Rectangle` | Axis-aligned rectangle with 2 opposite corner dots | Click corner 1, click opposite corner 2 (or type diagonal/coords) | `Draw -> Rectangle -> 2 Point` |
| 6 | `3 Point Rectangle` | Rotated rectangle with 3 control dots | Click base start, click base end (sets angle/length), click perpendicular width | `Draw -> Rectangle -> 3 Point` |
| 7 | `Center Polygon` | Regular hexagon with center dot and vertex dot | Opens `Polygon` (`Sides`, `Circumscribe`/`Inscribe`) dialog $\rightarrow$ click center, click radius | `Draw -> Polygon -> Center` |
| 8 | `Side Polygon` | Regular hexagon with 2 base-edge dots | Opens `Polygon` (`Sides`) dialog $\rightarrow$ click edge start, edge end, and side-flip point | `Draw -> Polygon -> Side` |
| 9 | `Irregular Polygon` | Closed asymmetric multi-vertex polygon | Click vertices ($\ge 3$); `Right-click -> Done` or double-click auto-closes polygon | `Draw -> Polygon -> Irregular` |
| 10 | `3 Point Circle` | Circle with 3 perimeter dots | Click 3 points on circumference | `Draw -> Circle -> 3 Point` |
| 11 | `Diameter Circle` | Circle with 2 opposite diameter dots | Click 2 opposite diameter endpoints | `Draw -> Circle -> Diameter` |
| 12 | `Center Radius Circle` | Circle with center dot and perimeter dot | Click center, click radius (or type radius / `(d)/2`) | `Draw -> Circle -> Center Radius` |
| 13 | `Ellipse` | Tilted oval outline | Click major axis start & end, then click perpendicular minor-axis point | `Draw -> Circle -> Ellipse` |
| 14 | `Single Bezier` | Smooth `S`-shaped cubic Bezier curve | Click start point, end point, control handle 1, control handle 2 | `Draw -> Curve -> Single Bezier` |
| 15 | `Continuous Bezier` | Multi-lobe continuous Bezier wave | Chained Bezier segments (`Right-click -> Done` / `Close` / double-click / `Undo Vertex`) | `Draw -> Curve -> Continuous Bezier` |
| 16 | `Spline` | Smooth curve passing through sample nodes | Click interpolating points (`Right-click -> Done` / `Close` / double-click) | `Draw -> Curve -> Spline` |
| 17 | `Start Mid End Arc` | Circular arc with start, midpoint, and end dots | Click start point, mid-arc point, and end point | `Draw -> Arc -> Start Mid End` |
| 18 | `Center Start End Arc` | Circular arc with center dot and sector rays | Click center, click start point (sets radius), click end ray angle | `Draw -> Arc -> Center Start End` |
| 19 | `Elliptical Arc` | Partial elliptical arc segment | Define parent ellipse (3 clicks), then click start-angle ray and end-angle ray | `Draw -> Arc -> Elliptical` |
| 20 | `Hatch Selection` | Diagonal-hatched square | Requires selected closed object(s) $\rightarrow$ opens `Hatch` (`Name`, `Scale`, `Auto Scale`, `Angle`) dialog | `Draw -> Hatch -> Selection` |
| 21 | `Hatch Boundary` | Diagonal-hatched polygon with vertex nodes | Opens `Hatch` (`Show Boundary`) dialog $\rightarrow$ click boundary vertices (`Done`/`Close`) | `Draw -> Hatch -> Boundary` |
| 22 | `Hatch Seed` | Diagonal-hatched region with interior seed dot | Opens `Hatch` dialog $\rightarrow$ click inside closed region (leaves islands unhatched; requires $<100$ screen objects) | `Draw -> Hatch -> Seed` |
| 23 | `Fill Selection` | Solid shaded square | Immediate solid fill of selected closed object(s) (fills enclosed selected islands) | `Draw -> Fill -> Selection` |
| 24 | `Fill Boundary` | Solid shaded polygon with vertex nodes | Click boundary vertices (`Done`/`Close`) to create solid fill | `Draw -> Fill -> Boundary` |
| 25 | `Fill Seed` | Solid shaded region with interior seed dot | Click inside closed region to flood-fill (leaves islands unfilled; requires $<100$ screen objects) | `Draw -> Fill -> Seed` |
| 26 | `Symbol` | Green deciduous tree icon | Opens `Symbol` dialog (`[Load]`/`[Unload]`, size/rotation, preview pane) $\rightarrow$ click placement point(s) | `Draw -> Symbol` |
| 27 | `Text` | Bold black serif capital `A` | Opens `Text` dialog $\rightarrow$ click baseline anchor point on canvas | `Draw -> Text` |
| 28 | `Contour` | Brown curved elevation contour lines labeled `22` | Click multi-segment contour vertices $\rightarrow$ `Right-click -> Done` $\rightarrow$ opens `Contour` (`Height`) dialog | `Draw -> Contour` |
| 29 | `Spot Height` | Red `+` marker with `10` elevation subscript | Click point on canvas $\rightarrow$ opens `Spot Height` (`Height`) dialog | `Draw -> Spot Height` |
| 30 | `Plot Layout` | Framed drawing sheet with title block & plan inset | Opens `Plot Layout` dialog $\rightarrow$ clicking `[OK]` **immediately wipes all existing items on `PLOT_TEMPLATE`**, generates the scaled sheet & legends, and updates viewport zoom (no canvas click; reposition afterward via `Modify -> Move`) | `Draw -> Plot Layout` |
| *(Opt)* | `Double Line` | Two parallel diagonal line segments | Optional toolbar button (`Drawing` category): opens `Double Line` (`Left/Right Offset`, `Solid Fill`) dialog $\rightarrow$ chained clicks (`Done`/`Close`/double-click/`Esc`) | `Draw -> Line -> Double` |

#### 2.4.2 Right Outer Docked Panel: `Layer Bar` (`Ctrl+L`)
- **REQ-GUI-010 (Layer Bar Frame & Docking):**
  - Toggled via `View -> Layer Bar`, `Right-click -> Layers -> Layer Bar`, or `Ctrl+L`.
  - Docked by default along the far-right vertical edge of the main window (`~280–330 px` default width, horizontally resizable splitter); can be undocked into a floating tool window.
  - Header bar displays title `Layer Bar` on the left and `[Pin / Auto-Hide]` pushpin + `[Close X]` buttons on the right.
  - Bottom tab strip switches among three tabs:
    1. **`[Layers]`** (green stacked-layers icon)
    2. **`[Groups]`** (blue stacked-layers icon)
    3. **`[Views]`** (magnifying glass icon)

- **REQ-GUI-011 (`Layer Bar` — `Layers` Tab Layout & Behavior):**
  1. **Upper Layer Grid** (scrollable table):
     - **Column 1 (Data Indicator Icon, unlabelled narrow margin):**
       - Grey stacked-sheets icon = layer is currently **empty** (`0` entities).
       - Green stacked-sheets icon = layer **contains $\ge 1$ entity**.
     - **Column 2 (`Name`):**
       - Built-in system layers render in **blue** text; user-created custom layers render in **black** text.
       - Single-clicking an already-selected layer's `Name` cell enters **in-place rename mode** (`Enter` commits, `Esc` cancels; built-in system layers cannot be deleted).
     - **Column 3 (Eye Icon Header — `Show` / Visibility):**
       - Per-row checkbox controlling screen visibility (and prerequisite for printing).
       - Clicking the **Eye column header icon** toggles all rows in the column at once; multi-selecting rows (Shift/Ctrl+click) and pressing `<Space>` toggles all highlighted rows.
     - **Column 4 (Printer Icon Header — `Print`):**
       - Per-row checkbox controlling whether visible entities on that layer output during `Print`, `Export PDF`, and `Plot`; clicking the **Printer column header icon** toggles the entire column.
  2. **Middle `Layer Properties` Group Box** (titled dynamically with the currently highlighted layer name, e.g., `PLOT_TEMPLATE`; when no layer row is highlighted, displays literal title `Layer Properties` with all three dropdowns disabled/greyed out):
     - `Color`: Wide color-swatch dropdown button displaying the layer's active 256-color palette fill color.
     - `Line type`: Graphical line-pattern preview dropdown (51 built-in line styles: `0 (SOLID)` plus 50 patterned styles).
     - `Line width`: Graphical line-thickness preview dropdown displaying numeric weight centered inside the stroke preview (`0`, `1`, `2`, ..., `15`).
  3. **Built-In System Layers & Default Visual States:**
     - Standard 15 built-in system layers (rendered in blue text, all `Line Type = 0 (SOLID)`, `Line Width = 1`, `Print = Checked`):
       - `ANNOTATIONS`: `Show = Checked`, Color = **dark grey**
       - `TEMPORARY`: **`Show = UNCHECKED (hidden by default)`**, Color = **light grey**
       - `TEXT`, `DRAWING_SYMBOLS`, `DRAWING`, `OUTLETS`, `CONTROL_VALVES`, `PIPES`, `JUNCTIONS`, `MISC_HYDRAULIC`, `ELECTRICAL`, `OUTLET_WETTED_RADII`: `Show = Checked`, Color = **black**
       - `ELEVATIONS`: `Show = Checked`, Color = **orange**
       - `IRRIGATION_AREAS`: `Show = Checked`, Color = **cyan**
       - `PLOT_TEMPLATE`: `Show = Checked`, Color = **red**
     - *(Schema Variant Note: In workspace templates that split zone vs. mainline/sprayline layers, `PIPES` and `JUNCTIONS` split into `ZONE_PIPES`, `MAINLINE_PIPES`, `ZONE_JUNCTIONS`, `MAINLINE_JUNCTIONS`, plus `SPRAYLINE_OUTLETS` and `SL_WETTED_RADII` — 19 built-in layers total. Note that `View -> Wetted Radii` toggles `OUTLET_WETTED_RADII` specifically.)*
  4. **Bottom Layer Add/Delete Strip:**
     - Single-line text edit box (pre-filled/editable layer name) on the left.
     - `[Add Layer]` icon button (green stacked-sheets with orange `+` badge): creates a new user layer with the typed name.
     - `[Delete Layer]` icon button (stacked-sheets overlaid with red `X`; also triggered by `<Delete>` or `<Backspace>` on selected user layer): deletes the selected user layer if empty (blocks with error message if layer contains entities or is a built-in layer).
  5. **`Layers` Tab Right-Click Context Menu (exact item wording & separators):**
     - `Delete Layers`
     - `---` *(separator)*
     - `Select Layer Entities` (highlights all canvas entities residing on the clicked layer)
     - `Move Selection To Layer` (reassigns all currently selected canvas entities onto the clicked layer)

- **REQ-GUI-012 (`Layer Bar` — `Groups` Tab Layout & Behavior):**
  1. **Upper `Layer Group Name` List Pane:**
     - Lists named layer-visibility presets, each prefixed with either:
       - Unlinked blue stacked-sheets icon (no matching named View), or
       - Linked blue stacked-sheets-with-magnifying-glass icon (automatically linked to a `View` sharing the exact same name).
     - **Activating a group:** Double-clicking a group row (or pressing `<Enter>`) immediately applies its visibility set across the project (and activates any linked View's zoom/pan extent if triggered from Views).
  2. **Middle Group Action Bar** (directly beneath Upper List):
     - Group name text edit box on the left, followed by 4 icon buttons left-to-right:
       1. `[Add Group]` (blue sheets with `+`): saves a new named layer group.
       2. `[Delete Group]` (blue sheets with red `X`; also `<Delete>`/`<Backspace>`): deletes highlighted group.
       3. `[Save Groups]` (floppy disk over blue sheets): writes current layer groups to user defaults so all new projects inherit them automatically.
       4. `[Restore Defaults]` (folder/green arrow into sheets): imports saved default layer groups into the current project.
  3. **Lower `Visible Layers In Group` List Pane:**
     - Lists all layers visible in the highlighted group, each prefixed with the grey (empty) or green (has data) data-indicator icon.
  4. **Bottom Layer-Membership Bar:**
     - Layer dropdown combo box (listing project layers) + `[Add Layer to Group]` button (green sheets with `+`) + `[Remove Layer from Group]` button (sheets with red `X`; also `<Delete>`/`<Backspace>` in lower list).
  5. **`Groups` Tab Right-Click Context Menu (exact item wording & separators):**
     - `Activate Group`
     - `Delete Group`
     - `---` *(separator)*
     - `Goto View` (enabled when linked to a same-named View; switches `Layer Bar` focus to the `Views` tab)
     - `---` *(separator)*
     - `Save Groups`
     - `Restore Defaults`

- **REQ-GUI-013 (`Layer Bar` — `Views` Tab Layout & Behavior):**
  1. **Upper `View Name` List Pane:**
     - Lists saved named viewport extents (zoom scale + pan center), each prefixed with either:
       - Unlinked magnifying-glass icon (no matching named Layer Group), or
       - Linked magnifying-glass-over-blue-sheets icon (automatically linked to a `Layer Group` sharing the exact same name).
     - Double-clicking a view (or pressing `<Enter>`) jumps the canvas viewport immediately to that saved extent; if a `Layer Group` shares the exact same name, that Layer Group's layer visibilities are activated simultaneously.
  2. **Bottom Controls:**
     - `Auto sync layer groups` checkbox: when checked, creating a new View automatically creates a matching Layer Group capturing the currently visible layers.
     - View name text edit box + `[Add View]` icon button (magnifying glass with orange `+`, capturing current canvas viewport) + `[Delete View]` icon button (magnifying glass with red `X`; also `<Delete>`/`<Backspace>`).
  3. **`Views` Tab Right-Click Context Menu:** `Activate View`, `Update View` (overwrites saved extent with current viewport), `Delete View`, `Goto Group` (switches `Layer Bar` to the linked `Groups` tab entry).

---

### 2.5 Central Plan Canvas, Cursors & Floating Windows

- **REQ-GUI-020 (Canvas Rendering, Scrollbars & Visual States):**
  - Configurable `Background color` (default white — **screen display only; never printed or exported to PDF/plotter**), `Rubberband color` (default green), and `Selection color` (default green), backed by a **256-color indexed palette** (`Settings -> Drawing`).
  - Optional horizontal and vertical scrollbars along the bottom and right edges of the canvas (`Settings -> Mouse -> Show Scroll Bars`). Hovering the pointer directly over a scrollbar makes the mouse wheel scroll that axis regardless of modifier keys.
  - **Cursor Modes (`Settings -> Drawing` & `Settings -> Snap`):**
    1. `Small Cross` (default) or full-viewport `Cross Hairs` in configured cursor color (default black).
    2. `Circular Cursor` (optional): concentric world-unit locator circle of configured `Radius` (default `10 m` / `32.8084 ft`) rendered dynamically around the crosshairs (auto-hidden when `Snap to Grid` is active).
    3. `Snap Aperture` (optional, `Running Snaps -> Show Aperture`): screen-space circle around crosshairs showing active `Snap Tolerance` radius; **remains visible around the crosshairs even when `RN Snaps On` is unchecked**.
    4. `Running Snap Preview` (optional, `Running Snaps -> Show Preview`): when hovering within snap tolerance of a candidate geometric/hydraulic entity, **temporarily recolors/highlights the snapped target object itself in the configured preview `Color` (default palette color `10` bright green)** and displays the active snap-type glyph badge beside the cursor.
    5. `Digitizer Tablet Box` (when optional legacy `Tablet Mode` is active): small square around cursor indicating toolbar/menu clicks are disabled on the puck.
  - **Canvas Diagnostic Overlays:**
    - **Hydraulic Junction Squares:** Black square (size `2` default; magenta size `3` when `Permanent`) shown at pipe-to-pipe vertices and unconnected pipe ends; **automatically hidden** when a point hydraulic entity is properly connected.
    - **Unconnected Entity Markers:** Red circle with diagonal red cross (`X`) placed over unconnected outlets/valves during connectivity checks (cleared via `Design -> Clear Connectivity Marks`).
    - **Zero-Flow Unsized Pipes:** Highlighted in **yellow** with on-plan text `NO PIPE SELECTED` after `Design` when flow $Q = 0$.
    - **Zone Pressure Limit Markers (`Reports -> Show Zone Pressure Limits`):** **Dark-blue** pressure-gauge symbol at the zone's minimum-pressure outlet and **dark-red (maroon)** pressure-gauge symbol at the zone's maximum-pressure outlet, paired with grey filled `Min: <val> <unit>` and `Max: <val> <unit>` callout boxes; moving a callout box away from its gauge marker automatically draws a **black leader line** tethering the callout back to its outlet/gauge marker.
    - **Overlapping-Object Disambiguation Popup (`<Ctrl>` + Left-Click in `Select Object` mode):** Displays a compact floating popup menu at the click point naming every entity within tolerance (e.g., `Pipe`, `Pipe`, `Junction`, `SYMBOL`); hovering rows previews the highlighted object on canvas, and **single-clicking** a popup row selects that entity and dismisses the menu (the user can then double-click or invoke `Modify -> Change` to edit it).

- **REQ-GUI-021 (Floating `Bird's Eye View` Window):**
  - Toggled via `View -> Birds Eye View` or the `[Birds Eye View]` button on the left `Zoom` toolbar.
  - Resizable floating utility window (`Birds Eye` title bar with `[?]` and `[X]` buttons) rendering a full-extents miniature overview of the entire plan with a **red rectangle** indicating the main canvas's current zoomed viewport.
  - Mouse interactions inside `Bird's Eye View`:
    - **Left-click a point:** Re-centers the main canvas at that world point at the current zoom factor.
    - **Left-drag inside red box:** Pans the red viewport box continuously in real time.
    - **Left-drag starting outside red box:** Draws a new red zoom-window rectangle and updates the main canvas on mouse-up.
    - **Right-click anywhere:** Opens the `Zooms` context popup menu (`Redraw`, `Zoom All`, `Zoom In`, `Zoom Out`, `Zoom Previous`, `Zoom Window`, `Zoom Selected`, `Pan`, `Dynamic Pan`).

---

### 2.6 Bottom Window Zone: Multi-Panel `Status Bar`

Toggled via `View -> Status Bar` (checked by default), running across the full bottom width of the Main Design Workspace Window and divided left-to-right into **six functional compartments**:

```text
+------------------------------------------+------------------------+-----------------------+------------+---------+--------+
| 1. Prompt / Direct Input / Flow Check    | 2. Cursor Coordinates  | 3. Relative Dist/Ang  | 4. Info    | 5. Snap | 6.Fltr |
| Object: Select Object  [or f=3.2 m=10.0] | x,y = -10.16m , 230.1m | d = 230.32m a = 92.53°| None / ... | Connect | [Grey] |
+------------------------------------------+------------------------+-----------------------+------------+---------+--------+
```

1. **Compartment 1 — Command Prompt, Direct Keyboard Entry & Live Flow Check (Far Left, flexible width):**
   - Displays active tool name and step prompt (e.g., `Object: Select Object`, `Enter next point`), design/interpolation progress counters, and batch `Change Type`/`Delete Type` modified-item counts.
   - Echoes typed keyboard direct-entry strings (`34`, `34,<90`, `0,0`) prior to pressing `<Enter>`.
   - During hydraulic pipe/outlet connection (when a `Water Supply` exists or `Settings -> Irrigation Items -> Flow Check` is enabled), displays live cumulative connected zone flow vs. maximum flow: `f=<current_flow> m=<max_supply_flow>`. If connecting an outlet causes cumulative zone flow to exceed the Water Supply `Flow` (or `Flow Check Max`), a modal `[Yes]` / `[No]` confirmation dialog immediately pops up: `"This value is above the recommended maximum. Zone Flow (<current>) > Water Supply Flow (<max>). Continue?"` (`[Yes]` keeps the connection; `[No]` aborts the last connection).
2. **Compartment 2 — Live Cursor Coordinates:**
   - Displays `x,y = <X><unit> , <Y><unit>` formatted to `Number Decimal Places` (`Settings -> Units`), offset by `User Origin` when `Enable User Origin` is active.
3. **Compartment 3 — Relative Distance & Angle:**
   - Displays `d = <distance><unit>   a = <angle>°` measured from the last placed vertex (or from the `<F9>` zeroed reference point when in `Select Object` or `Drawing` mode).
4. **Compartment 4 — Interactive `Info Panel` (`Ctrl+Shift+I`):**
   - Displays a selected metric for the current selection (shows `None` when nothing is selected).
   - **Left-clicking** the panel (or pressing `Ctrl+Shift+I`) cycles sequentially through the 8 display modes.
   - **Right-clicking** the panel opens a popup menu showing **live computed values for all 8 metrics simultaneously** (with a radio bullet `•` next to the active mode) plus a command action below a separator:
     1. `UID : Handle (<UID> : <CADHandle>)`
     2. `Connections (<ID1> : <ID2> : <ID3> : <ID4>)` (`0` for unused ports up to 4)
     3. `Count (<selected_item_count>)`
     4. `Length (<cumulative_length>)`
     5. `Elevation : Depth (<elev> : <depth>)`
     6. `Area (<cumulative_area>)`
     7. `Flow (<cumulative_nominal_flow>)`
     8. `Z Coord` (interpolated terrain elevation at live cursor position once elevations have been interpolated)
     - `---` *(separator)*
     - `Select Connected` (`Ctrl+Shift+C` — highlights all hydraulic entities connected to the selected hydraulic item)
5. **Compartment 5 — Interactive `Snap Panel` (`Ctrl+Shift+S`):**
   - Displays active default hydraulic snap mode: **`Connect`**, **`Place`**, or **`Grid`**.
   - **Left-clicking** (or `Ctrl+Shift+S`) cycles `Connect -> Place -> Grid -> Connect`.
   - **Right-clicking** opens a **5-item popup menu** (radio bullet `•` on active mode):
     - `• Connect`
     - `Place`
     - `Grid`
     - `---` *(separator)*
     - `Snap Settings` (opens `Settings -> Snap` tab)
     - `Grid Settings` (opens `Settings -> Grid/Origin` tab)
6. **Compartment 6 — Interactive `Selection Filter Panel` (`Ctrl+Shift+F`, Far Right):**
   - Visual background indicator: **standard grey** when Selection Filter is inactive; **bright red** when Selection Filter is active.
   - **Hover Tooltip (when active):** Summarizes all 6 active filter predicates (e.g., `Layer: TEMPORARY, Color: RGB(0,128,0), Line Type: -2 [All], Line Width: -2 [All], Type: <All>, Group: <All>`).
   - **Left-clicking** (or `Ctrl+Shift+F`) toggles the filter active/inactive.
   - **Right-clicking** opens a **3-item popup menu** (radio bullet `•` on active state):
     - `• On`
     - `Off`
     - `---` *(separator)*
     - `Filter Settings` (opens `Selection Filter` modal dialog)

---

## 3. Component Catalog Editor Window

The Component Catalog Editor is a standalone Multi-Document Interface (MDI) desktop window (launchable independently or via `User Tools`) for authoring component catalogs, fitting hydraulic curves, managing assemblies/nozzles, merging catalogs, and running bulk price updates.

### 3.1 Spatial Layout of the Catalog Editor Window

```text
+------------------------------------------------------------------------------------------------------+
| [Icon] Component Catalog Editor - [<CatalogPath>]                                     [_] [Max] [X]  |
+------------------------------------------------------------------------------------------------------+
| File | Edit | View | Component | Query | Window | Tools | Help                         [_][Restore][X]|
+------------------------------------------------------------------------------------------------------+
| [New][Open][SaveCopy][Merge]|[Cut][Copy][Paste]|[CopyComp][PasteComp]|[?] || [Find][Prev][Next][Boxv]|
| [Add][Edit][Del] | [NewAsm][EditAsm][+Asm][-Asm][FinAsm] | [EditNoz][+Noz][-Noz] || [ExecQ][SavQ]... |
+---------------------------------------------------------------------------+--------------------------+
| [Pipes][Tapes][Valves][Other Hyd][LTOs][Couplers][Elbows][Tees][Crosses]..| Curve Fit       [Pin][X] |
+---------------------------------------------------------------------------+ [Model Dropdown       v] |
|   | Description          | Warehouse Code | Supplier | Usage | ...      ^ | +-Equation-------------+ |
| > | 20mm PVC Class 12    | PVC20-12       | SUP1     | Z     | ...      | | |      H = KQ^n        | |
|   | 25mm PVC Class 12    | PVC25-12       | SUP1     | ZM    | ...      | | +----------------------+ |
|   | ...                  |                |          |       |          v | | Flow [gpm v] Pres[psi v] |
| [|<][<] Record [ 1     ] [>][>|]                         [< Horizontal >] | | # | Flow | Pres Loss | |
+---------------------------------------------------------------------------+ | 1 | 500  | 3.7       | |
|                     === Horizontal Splitter Bar ===                       | | 2 | 400  | 2.37      | |
+---------------------------------------------------------------------------+ | 3 | 300  | 1.33      | |
|   [Constituent assembly members & quantities  OR  SQL Query Editor]       | | [     Fit Curve    ] | |
|                                                                           | | Calc:  [=>] Current: | |
| [<][>] \ Assembly Items /\ Query /                       [< Horizontal >] | | K, n, R²    K, n     | |
+---------------------------------------------------------------------------+ | [ 2D Fitted Plot   ] | |
| Ready / Full path of catalog                             | CAP | NUM |SCRL| +----------------------+ |
+---------------------------------------------------------------------------+--------------------------+
```

### 3.2 Top Menu Bar & Top Button Toolbars (Catalog Editor)

#### 3.2.1 Menu Bar
8 top-level menus left-to-right: `File` | `Edit` | `View` | `Component` | `Query` | `Window` | `Tools` | `Help` *(note: the `Query` menu and `Query` toolbar are shown only when `Tools -> Options -> Show Query tab` is checked; see `MENUS_AND_COMMANDS.md` Section 4)*.

#### 3.2.2 Top Docked Button Toolbars (4 Dockable Toolbars)
Customizable via `Tools -> Customize` (`Toolbars` and `Commands` tabs):

1. **Toolbar 1 — `Standard` (File, Text Clipboard, Component Clipboard & Help — 10 Buttons):**
   - `[New]` (`Ctrl+N`, blank page): creates blank catalog (`File -> New`).
   - `[Open]` (`Ctrl+O`, open yellow folder): opens existing catalog in MDI child window (`File -> Open`).
   - `[Save Copy As]` (`Ctrl+S`, **double overlapping blue floppy disks**): saves copy of active catalog under new filename (`File -> Save Copy As`).
   - `[Merge]` (`Ctrl+M`, database cylinder with green merge arrows): opens Source $\rightarrow$ Destination catalog merge dialog (`File -> Merge`).
   - *(Separator)*
   - `[Cut]` (`Ctrl+X`, scissors), `[Copy]` (`Ctrl+C`, two white sheets), `[Paste]` (`Ctrl+V`, yellow clipboard): inline grid cell / SQL editor text clipboard actions.
   - *(Separator)*
   - `[Copy Component]` (`Ctrl+Shift+C`, **two overlapping blue 3D cubes**): copies entire highlighted component record(s) (along with linked nozzles or assembly constituent rows) to component clipboard (`Edit -> Copy Component`).
   - `[Paste Component]` (`Ctrl+Shift+V`, **yellow clipboard with blue 3D cube badge**): pastes copied component record(s) into matching tab of target catalog (`Edit -> Paste Component`).
   - *(Separator)*
   - `[Help / About]` (`F1`, blue `?` circle).
2. **Toolbar 2 — `Find` Bar (4 Controls):**
   - `[Find]` (`Ctrl+F`, binoculars): opens column-scoped `Find` dialog for active grid column (`Edit -> Find`).
   - `[Find Previous]` (`Shift+F3`, binoculars with orange left arrow).
   - `[Find Next]` (`F3`, binoculars with green right arrow).
   - `[Quick Search Combo Box]` (wide editable dropdown text box directly on the toolbar).
3. **Toolbar 3 — `Component` Bar (Item, Assembly & Nozzle Operations — 11 Buttons):**
   - `[Add Item]` (`Shift+Enter`, blue 3D cube with green `+` badge): opens modal `Add <Item>` dialog for active tab (`Component -> Add Item`).
   - `[Edit Item]` (`Enter`, blue 3D cube with pencil badge): opens modal `Edit <Item>` dialog for current row (`Component -> Edit Item`).
   - `[Delete Item]` (`Delete`/`Backspace`, blue 3D cube with red `-` badge): deletes selected item(s) with assembly-membership protection (`Component -> Delete Item`).
   - *(Separator)*
   - `[New Assembly]` (grey gear): opens `New Assembly` dialog (`[Continue]`/`[Cancel]`) using highlighted row as field template (enabled on all assembly-capable tabs; disabled on `Pipes`, `Tapes`, and `Wires`).
   - `[Edit Assembly]` (grey gear with pencil badge): enters assembly-member edit mode for highlighted assembly.
   - `[Add to Assembly]` (grey gear with green `+` badge): prompts for quantity and adds highlighted catalog item into active assembly.
   - `[Remove From Assembly]` (grey gear with red `-` badge): removes highlighted member from lower `Assembly Items` table.
   - `[Finish Assembly]` (grey gear with green right-arrow badge): commits assembly creation/editing and recalculates summed wholesale/retail prices.
   - *(Separator)*
   - `[Edit Nozzles]` (blue nozzle cone): **toggles** nozzle-linking mode on/off for highlighted `Outlet` (`Outlets` tab only; clicking a second time exits nozzle-linking mode).
   - `[Add Nozzles]` (blue nozzle cone with green `+` badge): switches to `Nozzles` tab / links selected nozzle(s) to the active `Outlet`.
   - `[Remove Nozzles]` (blue nozzle cone with red `-` badge): unlinks nozzle from the active `Outlet`.
4. **Toolbar 4 — `Query` Toolbar (4 Buttons — Auto-Hidden When `Show Query tab` Is Off):**
   - `[Execute Query]` (`F5`, **data table overlaid with yellow lightning bolt**): executes the SQL statement in the lower `Query` editor (`Query -> Execute Query`).
   - `[Save Query]` (**data table overlaid with blue floppy disk**): saves current SQL statement under the `Query name:` preset (`Query -> Save Query`).
   - `[Delete Query]` (**data table overlaid with red `-` circle badge**): deletes the currently selected saved query preset (`Query -> Delete Query`).
   - `[Reload Query]` (**data table overlaid with green circular refresh arrows**): discards unsaved edits in the SQL editor and reloads the saved query text (`Query -> Reload Query`).

### 3.3 Center MDI Catalog Workspace (Single-Row Tabs, Dual-Mode Upper Grid, Lower Sheet Tabs & Status Bar)
- **Single-Row Component Group Tab Bar:** Across the top of each open MDI catalog child window sits a **single horizontal scrollable tab strip** containing the 18 component tabs (`Pipes`, `Tapes` *[optional Milestone 13 dripline tab; excluded in v1.0 MVP]*, `Valves`, `Other Hydraulics`, `Lateral Take Offs`, `Couplers`, `Elbows / Bends`, `Tees`, `Crosses`, `Pumps`, `Outlets`, `Outlet Connections`, `Wires`, `Controllers`, `Lights`, `Other Electrics`, `Miscellaneous`, `Nozzles`), plus an optional trailing 19th **`Query`** tab when `Tools -> Options -> Show Query tab` is checked.
  - When the **`Query`** tab is selected, a `Query name:` full-width preset dropdown appears directly beneath the tab strip listing 15 built-in / user-saved SQL presets, the **upper data grid switches to display the live tabular result set of any executed `SELECT` query** (editable directly in-grid — including a bottom `*` new-row insertion row — whenever the `SELECT` targets a single base table), and the navigator bar label changes from `Record` to **`Query [ <RowNumber> ]`**.
- **Upper Component Data Grid (Dual Inline + Modal Editing):**
  - Displays all records in the selected component group sorted by the group's multi-column default sort key.
  - **Direct Inline Cell Editing & Row-Buffered Auto-Commit:** Clicking directly inside any editable cell edits its value inline (supporting `Cut`/`Copy`/`Paste`, column-scoped `Find`/`Replace`, live `Curve Fit [ => ]` coefficient writes, and `Edit -> Undo Record` / `Ctrl+Z` before leaving the row; moving focus to another row commits changes immediately to the catalog file). Pressing `<Enter>` or clicking `[Edit Item]` opens the structured modal `Edit <Item>` dialog for the row.
  - **Left Row-Selector Margin:** Grey box to the left of each row; `>` arrow marks the active cursor row, pencil glyph marks an inline-modified uncommitted row; clicking the grey box highlights the entire row (supports Shift/Ctrl multi-row selection for `Copy Component` or batch delete, and Excel-style bottom-right corner drag-fill on `Usage` cells).
  - **Bottom Record Navigator Bar:** `[|< First]` `[< Prev]` `Record [ <LineNumberEditBox> ]` (or `Query [ <LineNumberEditBox> ]` on `Query` tab) `[Next >]` `[Last >|]` — typing a 1-based line number jumps immediately to that row (clamping to the last row if exceeding row count).
- **Lower Split Sub-Pane with Bottom-Left Sheet Tabs:**
  - Switched via an **Excel-style bottom-left sheet tab bar** (`[<][>] \ Assembly Items /\ Query /`) aligned beside the lower horizontal scrollbar:
    - `Assembly Items` sheet: displays constituent components (`Component Type`, `Description`, `Warehouse Code`, `Quantity`) whenever an Assembly (or an `Outlet` during `Edit Nozzles` mode) is highlighted in the upper grid; double-clicking a constituent row edits its `Quantity`; remains blank for non-assembly items and on `Pipes`/`Tapes`/`Wires`.
    - `Query` sheet (visible when `Show Query tab` is checked): multi-line SQL statement editor showing the active query text for `Execute Query` / `Save Query` / `Reload Query`.
- **MDI Tiling & Bottom Status Bar:**
  - `Window -> Tile` arranges open catalog MDI child windows **horizontally top-to-bottom** (stacked one below the other so wide multi-column component grids remain fully readable across the screen width).
  - The bottom Window Status Bar displays `Ready` (or active catalog path / command hint) on the left and three recessed keyboard lock indicator boxes on the far right: **`CAP`**, **`NUM`**, and **`SCRL`**.

### 3.4 Right-Side Docked Panel: `Curve Fit` Utility (`Ctrl+T`)
- **REQ-GUI-030 (Curve Fit Docked Panel Layout & Controls):**
  - Docked along the **right-hand edge** of the Component Catalog Editor window (~310 px wide); toggled via `View -> Curve Fit`, `Ctrl+T`, or its top-right `[X]` close button.
  - Top-to-bottom vertical layout:
    1. **Header Bar:** Title `Curve Fit` on the left + **`[Pin / Auto-Hide]` pushpin button** and **`[X]` close button** on the right.
    2. **Regression Target Dropdown:** Full-width combo box listing the **6 regression models in exact top-to-bottom order**:
       1. `Pump head from flow` ($H = A Q^2 + B Q + C$)
       2. `Outlet flow from pressure` ($Q = K H^n$)
       3. `Outlet wetted radius from pressure` ($R = K H^n$)
       4. `Valve pressure loss from flow` ($H = K Q^n$)
       5. `Valve pressure loss from flow, with intercept` ($H = K Q^n + C$)
       6. `Miscellaneous pressure loss from flow` ($H = K Q^n + C$)
    3. **`Equation` Group Box:** Centered large-font formula display updating dynamically to show the algebraic form of the selected model (e.g., `H = KQⁿ` or `H = AQ² + BQ + C`).
    4. **Unit Selector Row:** Two side-by-side labeled dropdowns matching the model's independent and dependent variables:
       - `Flow` unit dropdown (`L/s`, `L/min`, `L/h`, `m³/h`, `US gpm`, `US gph`, `Imp gpm`, `Imp gph`) and/or `Radius` unit dropdown (`m`, `mm`, `ft`, `in`).
       - `Pressure` unit dropdown (`m`, `ft`, `kPa`, `kg/cm²`, `psi`, `atm`, `bar`).
    5. **Empirical Data Entry Grid:** 3-column table (`[Row # 1..10+]` | `<Var 1 Header>` | `<Var 2 Header>`) where users type $\ge 3$ positive manufacturer data pairs (rows with `0, 0` are ignored).
    6. **`[Fit Curve]` Full-Width Command Button:** Executes regression, validates inputs, and populates the `Calculated:` table and 2D plot below.
    7. **Side-by-Side Coefficient Comparison & Transfer Strip:**
       - **Left Table (`Calculated:`):** Read-only 2-column grid showing newly fitted coefficients (`K`, `n`, `[C]` or `A`, `B`, `C`) and goodness-of-fit **`R²`** (`0.00–100.00`%).
       - **Center `[ => ]` Transfer Button (green right-pointing arrow):** Copies the `Calculated:` coefficients directly into the active component record currently selected in the left-hand Catalog Grid (updating `Current:` immediately).
       - **Right Table (`Current:`):** Read-only 2-column grid (rendered in bold blue text) showing the coefficients currently stored on the highlighted catalog record for instant visual comparison.
    8. **Bottom 2D Fitted Curve Plot:** Embedded Cartesian chart with labeled axes in the selected units (e.g., `Flow (US gpm)` on X-axis vs. `Pressure Loss (psi)` on Y-axis), dashed gridlines, black `x` markers at entered empirical data points, and a solid red curve plotting the fitted equation across the entered range.

---

## 4. Report Viewer Window

When any report is invoked from `Reports -> Design/Costing Reports -> <Report>` or `Reports -> View Errors` (unless the report template specifies direct-to-file `#CSV#`, `#TSV#`, `#TXT#`, or `#XML#` export), **the application** opens a dedicated **Report Viewer Window**:
- **Generation Progress Feedback:** While paginating large reports, displays live `Pages` and `Records Processed` counters.
- **Top Menu Bar:** Two menus:
  - `File`: `Save...` (`.rtf`, `.htm`, `.txt`), `Print...`, `✓ Preview` (full-page scaled view toggle), `Exit`.
  - `Edit`: `Jump...` (go to page number), `Copy` (copies current page or entire report as formatted RTF/text to clipboard), `Set Font...` (fixed-width font selector for plain-text report styles).
- **Central Document Canvas:** Scrollable paginated WYSIWYG report surface with vertical/horizontal scrollbars, standard keyboard navigation (`Page Up`, `Page Down`, `Home`, `End`, arrow keys), green/grey shaded section headers, red `***` out-of-range hydraulic warning flags, and blue `(X, Y)` outlet coordinate fields *(exact visual report schemas are specified in `REPORTS_TEMPLATES_AND_UI_APPENDICES.md`)*.
- **Permanent 3-Panel Bottom Status Bar:** Across the bottom frame edge of the Report Viewer Window (below the horizontal scrollbar) sit three permanent recessed status compartments left-to-right:
  1. **Left Panel:** `Last Page: <N>` (total paginated page count, e.g., `Last Page: 1`)
  2. **Center Panel:** `Record Count: <M>` (total detail records formatted into the report, e.g., `Record Count: 172`)
  3. **Right Panel:** `Current Page: <P>` (1-based index of currently visible page, e.g., `Current Page: 1`)
