# IrrigationApp Design System (Milestones 1–10)

This document defines the visual language, design tokens, iconography, stylesheet rules, and temporary neutral branding for **IrrigationApp** Milestones 1 through 10. It serves as the authoritative specification for `resources/branding/`, `resources/icons/`, `resources/themes/`, and `src/ui/style/`.

---

## 1. Design Principles

1. **Engineering Precision:** Crisp `1 px` hairline dividers, strict `4 px` layout grid, clear visual hierarchy, and unambiguous alignment suitable for technical CAD/hydraulic work.
2. **Low Visual Fatigue:** Cool, desaturated slate neutrals avoid harsh pure white (`#FFFFFF` shell chrome) and pure black (`#000000`) so drafting sessions remain comfortable over long periods.
3. **Restrained Accent Discipline:** A single hydraulic steel-teal accent (`#1F6F8B` light / `#4FA3C2` dark) is reserved for active tool states, primary actions, focus rings, and hydraulic highlights — never used decoratively.
4. **Vector-First & HiDPI Ready:** All UI icons, emblems, and wordmarks are clean, scalable SVGs rendered through `Qt6::Svg` / `Qt6::SvgWidgets`. No raster screenshots or commercial artwork are used.
5. **Neutral Temporary Identity:** All assets use the temporary working name **"IrrigationApp"** until final product naming is decided.

---

## 2. Color Tokens

Single source of truth mirrored in `src/ui/style/style_tokens.hpp`, `resources/themes/light.qss`, and `resources/themes/dark.qss`.

### 2.1 Surfaces & Borders

| Token | Role | Light Hex | Dark Hex |
|---|---|---|---|
| `windowBg` | Main window shell / workspace backdrop | `#F3F5F7` | `#1B2026` |
| `surface` | Dialogs, menus, primary panels | `#FFFFFF` | `#222830` |
| `surfaceElevated` | Menu bar, toolbars, cards, buttons | `#F8FAFC` | `#272E37` |
| `surfaceSunken` | Status bar, scrollbar tracks, recessed wells | `#EBEEF2` | `#161A20` |
| `surfaceHover` | Neutral hover state background | `#E6ECF2` | `#303945` |
| `surfacePressed` | Neutral pressed state background | `#D8E2EC` | `#3A4554` |
| `surfaceChecked` | Active/checked tool button tint | `#DCECF2` | `#203946` |
| `borderSubtle` | Hairline separators, card outlines | `#E1E6EC` | `#2C343F` |
| `border` | Standard control & panel borders | `#CFD7E0` | `#394350` |
| `borderStrong` | Emphasis borders, push button edges | `#AEB9C6` | `#4E5B6B` |

### 2.2 Text & Selection

| Token | Role | Light Hex | Dark Hex |
|---|---|---|---|
| `textPrimary` | Primary labels, active items, titles | `#1E2833` | `#E2E8EF` |
| `textSecondary` | Supporting copy, status bar readouts | `#4D5C6B` | `#A8B4C2` |
| `textMuted` | Hints, footnotes, placeholder text | `#6E7D8C` | `#7E8C9C` |
| `textDisabled` | Disabled controls and stub menus | `#98A4B0` | `#5C6775` |
| `selectionBg` | Active selection & menu hover highlight | `#CCE3EC` | `#26495A` |
| `selectionText` | Text rendered over `selectionBg` | `#132632` | `#EDF4F8` |

### 2.3 Accent & Semantic Colors

| Token | Role | Light Hex | Light Tint | Dark Hex | Dark Tint |
|---|---|---|---|---|---|
| `accent` | Primary actions, focus, hydraulic accent | `#1F6F8B` | `#E4F0F5` | `#4FA3C2` | `#1F3946` |
| `accentHover` | Primary hover state | `#185A72` | — | `#64B4D1` | — |
| `accentPressed` | Primary pressed state | `#12475B` | — | `#3C8CA9` | — |
| `accentText` | Text on solid `accent` button fill | `#FFFFFF` | — | `#0F1A22` | — |
| `success` | Validated / OK state | `#2E7D5B` | `#E6F3ED` | `#4EA882` | `#1E342B` |
| `warning` | Non-fatal diagnostic / caution | `#B36B16` | `#FBF1E3` | `#DCA04A` | `#3B2E1B` |
| `error` | Validation error / destructive alert | `#B83B3B` | `#FBEAEA` | `#DE6B6B` | `#3C2224` |
| `info` | Informational notice | `#2B6CB0` | `#E8F1FA` | `#5FA0E0` | `#1E2F42` |

### 2.4 CAD Canvas Placeholder & Drafting Grid

| Token | Role | Light Hex | Dark Hex |
|---|---|---|---|
| `canvasBg` | `QWidget#canvasPlaceholder` background | `#F7F9FB` | `#171C22` |
| `canvasGridMinor` | Minor drafting grid lines (subtle) | `#E4EAF0` | `#222933` |
| `canvasGridMajor` | Major drafting grid lines | `#D2DCE6` | `#2E3744` |

### 2.5 SVG Icon Palette

| Role | Light Hex | Dark Hex | Usage |
|---|---|---|---|
| Primary Stroke | `#26323F` | `#D5DCE4` | Structural outlines, geometry, frames |
| Hydraulic Accent Stroke | `#1F6F8B` | `#56A8C7` | Water/flow highlights, active symbols, key ticks |
| Accent Tint Fill Opacity | `0.14` | `0.18` | Subtle `fill-opacity` inside closed shapes (Qt SVG Tiny compatible) |

### 2.6 Tooltips

| Token | Light Hex | Dark Hex |
|---|---|---|
| `tooltipBg` | `#1E2833` | `#11151A` |
| `tooltipText` | `#F3F5F7` | `#E2E8EF` |

---

## 3. Spacing, Corner Radius & Typography

### 3.1 Spacing Scale (`4 px` base grid)

| Step | Value | Typical Usage |
|---|---|---|
| `space-0.5` | `2 px` | Menu item vertical gaps, scrollbar handle inset |
| `space-1` | `4 px` | Toolbar button spacing, compact icon-to-text gap |
| `space-2` | `8 px` | Status bar padding, compact control padding |
| `space-3` | `12 px` | Dialog section spacing, info card internal padding |
| `space-4` | `16 px` | Panel margins, standard section rhythm |
| `space-6` | `24 px` | Dialog outer margins, splash content padding |
| `space-8` | `32 px` | Splash horizontal margins |

### 3.2 Corner Radius Scale

| Step | Value | Typical Usage |
|---|---|---|
| `radius-xs` | `2–3 px` | Menu items, small indicators |
| `radius-sm` | `4 px` | Push buttons, tool buttons, menus, tooltips, scrollbar thumbs |
| `radius-md` | `6 px` | Info cards (`QFrame#surfaceCard`), elevated panels |
| `radius-lg` | `10–14 px` | Outer app icon badge (`app-icon.svg` at 44–64 px viewBox) |

### 3.3 Typography Scale

- **UI Sans Stack:** `"Segoe UI", "Inter", system-ui, sans-serif`
- **Monospace Stack (coordinates, units, versions, telemetry):** `"Cascadia Mono", "Consolas", monospace`

| Role | Size | Weight | Font Family |
|---|---|---|---|
| Status bar / Caption / Muted | `11 px` | Regular (400) | UI Sans (or Monospace for numeric readouts) |
| Default Body / Menus / Buttons | `12 px` | Regular (400) / Medium (500) | UI Sans |
| Section Header / Version Line | `12–13 px` | DemiBold (600) | UI Sans |
| Dialog Title | `15 px` | DemiBold (600) | UI Sans |
| Branding Wordmark | `22 px` | SemiBold (600) + Regular (400) | Vector SVG (`wordmark-*.svg`) |

---

## 4. Iconography Specification

- **Canvas / ViewBox:** `24×24` integer grid (`live area 2..22 px` for balanced padding).
- **Stroke Weight:** `1.75 px` uniform stroke width.
- **Line Geometry:** `stroke-linecap="round"`, `stroke-linejoin="round"`, `fill="none"` (closed accents use `fill="{accent}"` with subtle `fill-opacity`).
- **Standard Render Sizes:**
  - `16×16 px` — Menus, status bar indicators, inline badges.
  - `20×20 px` — Standard desktop toolbar actions.
  - `24×24 px` — Large toolbars, future CAD tool palettes, native viewBox.
- **Qt SVG Tiny Compatibility:** Icons use explicit hex presentation attributes (no CSS `<style>`, no `currentColor`, no `<filter>`). Separate theme-tuned SVG files exist under `light/` and `dark/`.

---

## 5. Control State Rules

All interactive widgets follow consistent visual feedback across Light and Dark themes:

| State | Visual Rule |
|---|---|
| **Default** | Neutral surface (`transparent` for tool buttons, `surface` / `surfaceElevated` for push buttons), crisp `1 px` hairline border (`transparent` on resting tool buttons). |
| **Hover** | Subtle background shift to `surfaceHover` (`#E6ECF2` / `#303945`) and visible `1 px` `border`. Primary buttons darken (light) or brighten (dark) to `accentHover`. |
| **Pressed** | Deeper step to `surfacePressed` (`#D8E2EC` / `#3A4554`) and stronger border (`borderStrong`). Primary buttons shift to `accentPressed`. |
| **Checked / Active** | Tinted `surfaceChecked` background (`#DCECF2` / `#203946`) with `1 px` solid `accent` border and high-contrast text. Hovering shifts to `selectionBg`. |
| **Focused** | Crisp `1 px` solid `accent` border ring; native dotted outline disabled to keep clean CAD alignment. |
| **Disabled** | Foreground drops to `textDisabled` (`#98A4B0` / `#5C6775`); borders soften to `borderSubtle` or `transparent`; primary buttons desaturate cleanly. |

### Key QSS Hooks for UI Shell

- `QWidget#canvasPlaceholder` — styled CAD canvas placeholder surface (`canvasBg`, `1 px` `border`).
- `QPushButton[primary="true"]` — primary accent action button (e.g., About dialog `Close` button).
- `QLabel[role="secondary"]`, `QLabel[role="muted"]`, `QLabel[role="mono"]` — semantic typography roles.
- `QFrame#horizontalDivider`, `QFrame#verticalDivider` — `1 px` structural hairlines.
- `QFrame#surfaceCard` — subtle recessed/elevated attribution or summary card.

### 5.1 Milestone 2 Widget Styling Tokens (Catalog Editor & Curve Fit)

All Milestone 2 data-editing controls in `resources/themes/light.qss` and `resources/themes/dark.qss` derive strictly from Section 2 tokens:

| Control | Surface (L / D) | Alternate / Hover (L / D) | Border / Grid (L / D) | Active / Selected / Focus (L / D) | Typography |
|---|---|---|---|---|---|
| `QTableView`, `QTableWidget` | `surface` (`#FFFFFF` / `#222830`) | Alt: `surfaceElevated`; Item hover: `surfaceHover` | Outer: `border`; Gridline: `borderSubtle` | Selection: `selectionBg` / `selectionText`; Inactive: `surfaceChecked`; Focus: `accent` | `12 px`, `padding: 3px 6px` |
| `QHeaderView::section`, `QTableCornerButton::section` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | Hover: `surfaceHover`; Pressed: `surfacePressed` | Vertical: `borderSubtle`; Bottom: `border` | Text: `textSecondary` (hover: `textPrimary`) | `11 px` DemiBold (600) |
| `QListWidget`, `QTreeWidget` | `surface` (`#FFFFFF` / `#222830`) | Alt: `surfaceElevated`; Item/branch hover: `surfaceHover` | Outer: `border` | Selection: `selectionBg` / `selectionText`; Inactive: `surfaceChecked`; Focus: `accent` | `12 px`, `padding: 4px 6px`, `3 px` radius |
| `QLineEdit`, `QSpinBox`, `QDoubleSpinBox` | Light: `surface`; Dark: `surfaceSunken` (`#161A20`) | Hover border: `borderStrong`; Read-only: `surfaceElevated` / `windowBg` | `border` (`#CFD7E0` / `#394350`) | Focus border: `accent` | `12 px`, `min-height: 22px`, `4 px` radius |
| `QComboBox` + popup view | Light: `surface`; Dark: `surfaceElevated` (popup: `surface`) | Hover: `surfaceElevated` / `surfaceHover` | `border` (hover: `borderStrong`) | Focus/Open border: `accent`; Popup sel: `accentTint` / `selectionBg` | `12 px`, `min-height: 22px`, `4 px` radius |
| `QCheckBox::indicator` (`14×14`, `3 px` radius) | Unchecked: `surface` (L) / `surfaceSunken` (D) | Hover border: `accent`; Hover bg: `surfaceElevated` / `surfaceChecked` | Unchecked: `borderStrong` | Checked: `accent` solid (`accentHover` on hover); Indeterminate: `surfaceChecked` + `accent` | `12 px`, `spacing: 6px` |
| `QTabWidget::pane` & `QTabBar::tab` | Pane & active tab: `surface`; Inactive tab: `surfaceSunken` | Hover inactive: `surfaceHover` | `border` (`top: -1px` pane seam) | Active tab: `2 px` top `accent` indicator, `selectionText` | `12 px` (active: DemiBold 600) |
| `QGroupBox` & `::title` | `transparent` | — | `border`, `6 px` radius | Disabled: `borderSubtle` / `textDisabled` | Title: `11 px` DemiBold `textSecondary` |
| `QSplitter::handle` (`4 px` hit target) | `borderSubtle` (`#E1E6EC` / `#2C343F`) | Hover: `selectionBg` | Edges: `border` | Hover edge: `accent` | — |

### 5.2 Milestone 3 Widget Styling Tokens (Viewport, Docks, CAD Toolbar & Status Badges)

All Milestone 3 CAD workspace shell controls in `resources/themes/light.qss` and `resources/themes/dark.qss` derive strictly from Section 2 tokens:

| Selector | Surface (L / D) | Hover / Pressed (L / D) | Border (L / D) | Active / Checked (L / D) | Typography & Spacing |
|---|---|---|---|---|---|
| `QDockWidget` | `surface` (`#FFFFFF` / `#222830`) | — | `border` (`#CFD7E0` / `#394350`) | — | `12 px` UI Sans |
| `QDockWidget::title` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | Title buttons hover: `surfaceHover`; pressed: `surfacePressed` | Bottom: `border` | — | `11 px` DemiBold (600), `padding: 5px 8px` |
| `QToolBar#cadToolBar` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | Tool buttons: `surfaceHover` / `surfacePressed` | Right & Bottom: `border` | Checked: `surfaceChecked` + `1 px` `accent` (hover: `selectionBg` + `accentHover`) | `padding: 4px 3px`, `spacing: 2px` |
| `QWidget#planViewport` | `canvasBg` (`#F7F9FB` / `#171C22`) | — | `border` (L) / `borderSubtle` (D) | — | Text fallback: `textSecondary` |
| `QLabel#statusCoordLabel` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | — | `border` (`#CFD7E0` / `#394350`), `3 px` radius | — | `11 px` Monospace, `textPrimary`, `padding: 1px 7px` |
| `QLabel#statusSnapLabel` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | — | `border` (`#CFD7E0` / `#394350`), `3 px` radius | — | `11 px` Monospace, `textSecondary`, `padding: 1px 7px` |
| `QLabel#statusFilterLabel` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | — | `border` (`#CFD7E0` / `#394350`), `3 px` radius | `[active="true"]`: `surfaceChecked` bg, `accent` border, `accentPressed` (L) / `selectionText` (D) | `11 px` UI Sans (`600` when active), `padding: 1px 7px` |

### 5.3 Milestone 4 Widget Styling Tokens (Hydraulic Toolbar & Flow Telemetry Badge)

All Milestone 4 hydraulic network toolbar and zone-flow status controls in `resources/themes/light.qss` and `resources/themes/dark.qss` derive strictly from Section 2 tokens:

| Selector | Surface (L / D) | Hover / Pressed (L / D) | Border (L / D) | Active / Exceeded State (L / D) | Typography & Spacing |
|---|---|---|---|---|---|
| `QToolBar#hydraulicToolBar` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | Tool buttons: `surfaceHover` / `surfacePressed` | Right & Bottom: `border` | Checked: `surfaceChecked` + `1 px` `accent` (hover: `selectionBg` + `accentHover`) | `padding: 4px 3px`, `spacing: 2px` |
| `QLabel#statusFlowLabel` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | — | `border` (`#CFD7E0` / `#394350`), `3 px` radius | Normal: `textSecondary` foreground | `11 px` Monospace, `padding: 1px 7px`, `margin: 2px` |
| `QLabel#statusFlowLabel[exceeded="true"]` | Error tint (`#FBEAEA` / `#3C2224`) | — | Error (`#B83B3B` / `#DE6B6B`), `3 px` radius | Foreground: Error (`#B83B3B` / `#DE6B6B`) | `11 px` Monospace, DemiBold (`600`) |

### 5.4 Milestone 7 Widget Styling Tokens (Report Viewer, Diagnostics Table & Toolbar/Dialog Polish)

All Milestone 7 design-analysis, diagnostics, and report-viewer styles in `resources/themes/light.qss` and `resources/themes/dark.qss` derive strictly from Section 2 tokens:

| Selector | Surface (L / D) | Alternate / Focus (L / D) | Border (L / D) | Selection / Severity (L / D) | Typography & Spacing |
|---|---|---|---|---|---|
| `QTextBrowser#reportBrowser` | `surface` (`#FFFFFF` / `#222830`) | Focus border: `accent` (`#1F6F8B` / `#4FA3C2`) | `border` (`#CFD7E0` / `#394350`), `4 px` radius | `selectionBg` / `selectionText` | `12 px` UI Sans, `padding: 10px 12px` |
| `QTextBrowser`, `QTextEdit`, `QPlainTextEdit` | `surface` (L) / `surfaceSunken` (D) | Focus border: `accent`; Disabled: `windowBg` / `textDisabled` | `border`, `4 px` radius | `selectionBg` / `selectionText` | `12 px` UI Sans (`11 px` Mono for `QPlainTextEdit`), `padding: 6px 8px` |
| `QTableWidget#diagnosticsTable`, `QTableView#diagnosticsTable`, `QTableWidget#designErrorsTable` | `surface` (`#FFFFFF` / `#222830`) | Alt: `surfaceElevated` (`#F8FAFC` / `#272E37`) | Outer: `border`; Grid: `borderSubtle` | `selectionBg` / `selectionText` | `12 px`, cell `padding: 4px 8px`; Header `11 px` DemiBold |
| `QToolBar#reportToolBar`, `QToolBar#designToolBar` | `surfaceElevated` (`#F8FAFC` / `#272E37`) | — | Bottom: `border` | Separator: `border` | `padding: 3px 6px`, button `padding: 4px 7px` |
| `QScrollArea` | `transparent` | — | `borderSubtle` (`#E1E6EC` / `#2C343F`), `4 px` radius | — | Clean recessed container |
| `QDialog QLabel[severity="error"|"warning"|"ok"]` | Semantic tint (`#FBEAEA` / `#FBF1E3` / `#E6F3ED` light; `#3C2224` / `#3B2E1B` / `#1E342B` dark) | — | Semantic stroke (`error` / `warning` / `success`), `3 px` radius | Semantic foreground | `11 px` DemiBold (`600`), `padding: 2px 6px` |

---

## 6. Icon Registry Mapping

Every `irrigation::ui::style::IconId` enumerator maps 1-to-1 to paired Light and Dark SVG resources embedded under Qt resource prefix `/` (`irrigation_design_assets`).

| `IconId` | Registry Name | Light Resource Path | Dark Resource Path | Origin |
|---|---|---|---|---|
| `IconId::FileNew` | `file-new` | `:/icons/light/file-new.svg` | `:/icons/dark/file-new.svg` | Original MIT geometric |
| `IconId::FileOpen` | `file-open` | `:/icons/light/file-open.svg` | `:/icons/dark/file-open.svg` | Original MIT geometric |
| `IconId::FileSave` | `file-save` | `:/icons/light/file-save.svg` | `:/icons/dark/file-save.svg` | Original MIT geometric |
| `IconId::FileSaveAs` | `file-save-as` | `:/icons/light/file-save-as.svg` | `:/icons/dark/file-save-as.svg` | Original MIT geometric |
| `IconId::FileExit` | `file-exit` | `:/icons/light/file-exit.svg` | `:/icons/dark/file-exit.svg` | Original MIT geometric |
| `IconId::SettingsUnits` | `settings-units` | `:/icons/light/settings-units.svg` | `:/icons/dark/settings-units.svg` | Original MIT geometric |
| `IconId::ThemeLight` | `theme-light` | `:/icons/light/theme-light.svg` | `:/icons/dark/theme-light.svg` | Original MIT geometric |
| `IconId::ThemeDark` | `theme-dark` | `:/icons/light/theme-dark.svg` | `:/icons/dark/theme-dark.svg` | Original MIT geometric |
| `IconId::HelpAbout` | `help-about` | `:/icons/light/help-about.svg` | `:/icons/dark/help-about.svg` | Original MIT geometric |
| `IconId::WaterSupply` | `water-supply` | `:/icons/light/water-supply.svg` | `:/icons/dark/water-supply.svg` | Original Irrigation CAD |
| `IconId::Pipe` | `pipe` | `:/icons/light/pipe.svg` | `:/icons/dark/pipe.svg` | Original Irrigation CAD |
| `IconId::ControlValve` | `control-valve` | `:/icons/light/control-valve.svg` | `:/icons/dark/control-valve.svg` | Original Irrigation CAD |
| `IconId::OutletSprinkler` | `outlet-sprinkler` | `:/icons/light/outlet-sprinkler.svg` | `:/icons/dark/outlet-sprinkler.svg` | Original Irrigation CAD |
| `IconId::Pump` | `pump` | `:/icons/light/pump.svg` | `:/icons/dark/pump.svg` | Original Irrigation CAD |
| `IconId::HydraulicJunction` | `hydraulic-junction` | `:/icons/light/hydraulic-junction.svg` | `:/icons/dark/hydraulic-junction.svg` | Original Irrigation CAD |
| `IconId::IrrigationArea` | `irrigation-area` | `:/icons/light/irrigation-area.svg` | `:/icons/dark/irrigation-area.svg` | Original Irrigation CAD |
| `IconId::RunDesign` | `run-design` | `:/icons/light/run-design.svg` | `:/icons/dark/run-design.svg` | Original Irrigation CAD |
| `IconId::FittingSelection` | `fitting-selection` | `:/icons/light/fitting-selection.svg` | `:/icons/dark/fitting-selection.svg` | Original Irrigation CAD |
| `IconId::Reports` | `reports` | `:/icons/light/reports.svg` | `:/icons/dark/reports.svg` | Original MIT geometric |
| `IconId::Layers` | `layers` | `:/icons/light/layers.svg` | `:/icons/dark/layers.svg` | Original MIT geometric |
| `IconId::ZoomAll` | `zoom-all` | `:/icons/light/zoom-all.svg` | `:/icons/dark/zoom-all.svg` | Original MIT geometric |
| `IconId::Pan` | `pan` | `:/icons/light/pan.svg` | `:/icons/dark/pan.svg` | Original MIT geometric |
| `IconId::CatalogEditor` | `catalog-editor` | `:/icons/light/catalog-editor.svg` | `:/icons/dark/catalog-editor.svg` | Original Irrigation CAD |
| `IconId::CurveFit` | `curve-fit` | `:/icons/light/curve-fit.svg` | `:/icons/dark/curve-fit.svg` | Original Irrigation CAD |
| `IconId::Undo` | `undo` | `:/icons/light/undo.svg` | `:/icons/dark/undo.svg` | Original MIT geometric |
| `IconId::Redo` | `redo` | `:/icons/light/redo.svg` | `:/icons/dark/redo.svg` | Original MIT geometric |
| `IconId::Merge` | `merge` | `:/icons/light/merge.svg` | `:/icons/dark/merge.svg` | Original MIT geometric |
| `IconId::Copy` | `copy` | `:/icons/light/copy.svg` | `:/icons/dark/copy.svg` | Original MIT geometric |
| `IconId::Paste` | `paste` | `:/icons/light/paste.svg` | `:/icons/dark/paste.svg` | Original MIT geometric |
| `IconId::SelectObject` | `select-object` | `:/icons/light/select-object.svg` | `:/icons/dark/select-object.svg` | Original MIT geometric |
| `IconId::DrawLine` | `draw-line` | `:/icons/light/draw-line.svg` | `:/icons/dark/draw-line.svg` | Original MIT geometric |
| `IconId::DrawPolyline` | `draw-polyline` | `:/icons/light/draw-polyline.svg` | `:/icons/dark/draw-polyline.svg` | Original MIT geometric |
| `IconId::DrawRectangle` | `draw-rectangle` | `:/icons/light/draw-rectangle.svg` | `:/icons/dark/draw-rectangle.svg` | Original MIT geometric |
| `IconId::DrawCircle` | `draw-circle` | `:/icons/light/draw-circle.svg` | `:/icons/dark/draw-circle.svg` | Original MIT geometric |
| `IconId::DrawArc` | `draw-arc` | `:/icons/light/draw-arc.svg` | `:/icons/dark/draw-arc.svg` | Original MIT geometric |
| `IconId::DrawText` | `draw-text` | `:/icons/light/draw-text.svg` | `:/icons/dark/draw-text.svg` | Original MIT geometric |
| `IconId::ZoomIn` | `zoom-in` | `:/icons/light/zoom-in.svg` | `:/icons/dark/zoom-in.svg` | Original MIT geometric |
| `IconId::ZoomOut` | `zoom-out` | `:/icons/light/zoom-out.svg` | `:/icons/dark/zoom-out.svg` | Original MIT geometric |
| `IconId::ZoomWindow` | `zoom-window` | `:/icons/light/zoom-window.svg` | `:/icons/dark/zoom-window.svg` | Original MIT geometric |
| `IconId::GridToggle` | `grid-toggle` | `:/icons/light/grid-toggle.svg` | `:/icons/dark/grid-toggle.svg` | Original MIT geometric |
| `IconId::OrthoToggle` | `ortho-toggle` | `:/icons/light/ortho-toggle.svg` | `:/icons/dark/ortho-toggle.svg` | Original MIT geometric |
| `IconId::DeleteItem` | `delete-item` | `:/icons/light/delete-item.svg` | `:/icons/dark/delete-item.svg` | Original MIT geometric |
| `IconId::MoveItem` | `move-item` | `:/icons/light/move-item.svg` | `:/icons/dark/move-item.svg` | Original MIT geometric |
| `IconId::MiscHydraulic` | `misc-hydraulic` | `:/icons/light/misc-hydraulic.svg` | `:/icons/dark/misc-hydraulic.svg` | Original Irrigation CAD |
| `IconId::Sprayline` | `sprayline` | `:/icons/light/sprayline.svg` | `:/icons/dark/sprayline.svg` | Original Irrigation CAD |
| `IconId::Autohead` | `autohead` | `:/icons/light/autohead.svg` | `:/icons/dark/autohead.svg` | Original Irrigation CAD |
| `IconId::ElectricalWire` | `electrical-wire` | `:/icons/light/electrical-wire.svg` | `:/icons/dark/electrical-wire.svg` | Original Irrigation CAD |
| `IconId::WettedRadii` | `wetted-radii` | `:/icons/light/wetted-radii.svg` | `:/icons/dark/wetted-radii.svg` | Original Irrigation CAD |
| `IconId::DrawContour` | `draw-contour` | `:/icons/light/draw-contour.svg` | `:/icons/dark/draw-contour.svg` | Original Irrigation CAD |
| `IconId::DrawSpotHeight` | `draw-spot-height` | `:/icons/light/draw-spot-height.svg` | `:/icons/dark/draw-spot-height.svg` | Original Irrigation CAD |
| `IconId::ShowFlowLasso` | `show-flow-lasso` | `:/icons/light/show-flow-lasso.svg` | `:/icons/dark/show-flow-lasso.svg` | Original Irrigation CAD |
| `IconId::ConvertElevations` | `convert-elevations` | `:/icons/light/convert-elevations.svg` | `:/icons/dark/convert-elevations.svg` | Original Irrigation CAD |
| `IconId::DesignParameters` | `design-parameters` | `:/icons/light/design-parameters.svg` | `:/icons/dark/design-parameters.svg` | Original Irrigation CAD |
| `IconId::ClearConnectivityMarks` | `clear-connectivity-marks` | `:/icons/light/clear-connectivity-marks.svg` | `:/icons/dark/clear-connectivity-marks.svg` | Original Irrigation CAD |
| `IconId::ViewErrors` | `view-errors` | `:/icons/light/view-errors.svg` | `:/icons/dark/view-errors.svg` | Original Irrigation CAD |
| `IconId::PressureLimits` | `pressure-limits` | `:/icons/light/pressure-limits.svg` | `:/icons/dark/pressure-limits.svg` | Original Irrigation CAD |
| `IconId::ReportExport` | `report-export` | `:/icons/light/report-export.svg` | `:/icons/dark/report-export.svg` | Original MIT geometric |
| `IconId::ReportPrint` | `report-print` | `:/icons/light/report-print.svg` | `:/icons/dark/report-print.svg` | Original MIT geometric |
| `IconId::PipeMatchingTable` | `pipe-matching-table` | `:/icons/light/pipe-matching-table.svg` | `:/icons/dark/pipe-matching-table.svg` | Original Irrigation CAD |
| `IconId::ShowFittings` | `show-fittings` | `:/icons/light/show-fittings.svg` | `:/icons/dark/show-fittings.svg` | Original Irrigation CAD |
| `IconId::SupplierMultipliers` | `supplier-multipliers` | `:/icons/light/supplier-multipliers.svg` | `:/icons/dark/supplier-multipliers.svg` | Original Irrigation CAD |
| `IconId::BomReport` | `bom-report` | `:/icons/light/bom-report.svg` | `:/icons/dark/bom-report.svg` | Original MIT geometric |
| `IconId::CreateLabels` | `create-labels` | `:/icons/light/create-labels.svg` | `:/icons/dark/create-labels.svg` | Original MIT geometric |
| `IconId::PipeReductions` | `pipe-reductions` | `:/icons/light/pipe-reductions.svg` | `:/icons/dark/pipe-reductions.svg` | Original Irrigation CAD |
| `IconId::PlotLayout` | `plot-layout` | `:/icons/light/plot-layout.svg` | `:/icons/dark/plot-layout.svg` | Original MIT geometric |
| `IconId::ExportPdf` | `export-pdf` | `:/icons/light/export-pdf.svg` | `:/icons/dark/export-pdf.svg` | Original MIT geometric |
| `IconId::ExportImage` | `export-image` | `:/icons/light/export-image.svg` | `:/icons/dark/export-image.svg` | Original MIT geometric |
| `IconId::ImportVector` | `import-vector` | `:/icons/light/import-vector.svg` | `:/icons/dark/import-vector.svg` | Original MIT geometric |
| `IconId::ExportVector` | `export-vector` | `:/icons/light/export-vector.svg` | `:/icons/dark/export-vector.svg` | Original MIT geometric |
| `IconId::ImportImage` | `import-image` | `:/icons/light/import-image.svg` | `:/icons/dark/import-image.svg` | Original MIT geometric |
| `IconId::ScaleImage` | `scale-image` | `:/icons/light/scale-image.svg` | `:/icons/dark/scale-image.svg` | Original MIT geometric |
| `IconId::RepairProject` | `repair-project` | `:/icons/light/repair-project.svg` | `:/icons/dark/repair-project.svg` | Original MIT geometric |

Total: **72 `IconId` entries × 2 themes = 144 icon SVGs** (+ 3 branding SVGs = **147 total SVGs**).

---

## 7. Temporary Neutral Branding

Working name: **`IrrigationApp`** (neutral placeholder pending final branding).

| Asset | Resource Path | Dimensions | Description |
|---|---|---|---|
| App Icon | `:/branding/app-icon.svg` | `64×64` viewBox | Rounded-square dark slate badge with subtle CAD grid, hydraulic tee network nodes, and steel-teal geometric droplet. Contains no text. |
| Light Wordmark | `:/branding/wordmark-light.svg` | `268×56` viewBox | Emblem + `"IrrigationApp"` wordmark + `"HYDRAULIC CAD WORKSPACE"` descriptor styled for light backgrounds. |
| Dark Wordmark | `:/branding/wordmark-dark.svg` | `268×56` viewBox | Emblem + `"IrrigationApp"` wordmark + `"HYDRAULIC CAD WORKSPACE"` descriptor styled for dark backgrounds. |

---

## 8. Splash Screen Specification

Implemented in `src/ui/style/splash_screen.cpp` via `createSplashScreen(ThemeMode)`:

- **Dimensions:** `480×260 px` logical, rendered HiDPI-aware using the active screen's `devicePixelRatio`.
- **Visual Composition:**
  - `surface` background with a `1 px` `border` outer frame and `3 px` top `accent` rule.
  - Subtle faded architectural grid motif on the right edge (`borderSubtle`).
  - Vector wordmark (`wordmark-light.svg` or `wordmark-dark.svg`) rendered directly via `QSvgRenderer`.
  - Thin horizontal divider with short `accent` highlight bar.
  - Version string: `"Version 1.0.0  ·  Irrigation CAD & Hydraulic Design"` (`12 px` DemiBold).
  - Descriptor: `"Cross-Platform Hydraulic Irrigation Engineering Shell"` (`11 px`).
  - Footer status: `"Starting workspace..."` (`11 px` Monospace, `textMuted`).
- **Startup Policy:** **Zero artificial delay** — no sleep, no timer, no blocking event loop. Caller invokes `splash->finish(&window)` immediately after `window.show()`.

---

## 9. About Dialog Specification

Implemented in `src/ui/style/about_dialog.cpp` via `createAboutDialog(QWidget*, ThemeMode)`:

- **Dimensions:** Fixed `460×360 px`, modal, window icon set to `appIcon()`.
- **Layout:**
  - Vector wordmark (`QSvgWidget`, `268×56 px`).
  - Version & heading (`"Version 1.0.0 · Irrigation CAD & Hydraulic Design"`).
  - `1 px` horizontal divider (`QFrame#horizontalDivider`).
  - Concise architecture blurb describing the pure C++20 core, `.irrproj` persistence, and Qt 6 desktop shell.
  - Attribution card (`QFrame#surfaceCard`) showing runtime stack (`C++20 · Qt 6.8.3 Widgets & SVG · CMake`), distributed application license (**GNU GPL v3.0**, `LICENSE` / `THIRD_PARTY_NOTICES`), and SVG asset license reference (`resources/icons/LICENSE.md`).
  - Footer row with `"Temporary working name — IrrigationApp"` muted caption and primary `Close` button.

---

## 10. License & Provenance Summary

The distributed IrrigationApp application as a whole is licensed under **GNU General Public License v3.0 (`GPL-3.0-or-later`)**; see [`LICENSE`](../LICENSE) and [`THIRD_PARTY_NOTICES`](../THIRD_PARTY_NOTICES). Full SVG asset license text is recorded in [`resources/icons/LICENSE.md`](../resources/icons/LICENSE.md).

- All 282 icon SVGs (`141` `IconId`s × `2` themes) and 3 branding SVGs (**285 total SVGs**) are original vector works authored for **IrrigationApp** under the **MIT License** (compatible with GPL-3.0).
- Standard command icons follow the open-source Lucide/Feather geometric grid convention (`24×24`, `1.75 px` rounded stroke) without copying third-party files verbatim.
- Hydraulic/irrigation icons are 100% original engineering schematics.
- No assets are copied, traced, recolored, or derived from any commercial product. No raster screenshots are used as UI assets.

---

## 11. New GUI Layout Integration (`2026-12-19`)

The desktop workspace implements [`GUI_LAYOUT_AND_TOOLBARS.md`](GUI_LAYOUT_AND_TOOLBARS.md), [`MENUS_AND_COMMANDS.md`](MENUS_AND_COMMANDS.md), and [`DIALOGS_AND_CONTROLS.md`](DIALOGS_AND_CONTROLS.md):

- **Main Window:** 14 top-level menus (`File`..`Help`), 11 docked toolbars (`toolbarFile`, `toolbarElectric`, `toolbarHydraulic`, `toolbarTool` visible top; `toolbarDesign`, `toolbarDimension`, `toolbarSnap` optional top; `toolbarZoom` + `toolbarSelect` left outer; `toolbarModify` left inner; `toolbarDrawing` right inner), `ToolbarCustomizeDialog` (`16×16` vs `24×24` `Large Buttons`, `Cool Look`, `Show ToolTips`), right outer 3-tab `Layer Bar` (`Ctrl+L`), floating `Bird's Eye View`, and 6-compartment interactive Status Bar (`Info Panel` `Ctrl+Shift+I`, `Snap Panel` `Ctrl+Shift+S`, `Selection Filter` grey/red `Ctrl+Shift+F`).
- **Unified Settings & Dialogs:** 14-tab `SettingsSheetDialog` (+ `RunningSnapsDialog`), `MatchChangeDialog`, `EntityObjectInfoDialog`, `HelpTopicsDialog` (`F1`), modular drawing/copy/resize/attribute dialogs, and `ReportViewerDialog` menu bar (`File`/`Edit`).
- **Catalog Editor & Docked Curve Fit:** 8 top-level menus, 4-group toolbar, horizontal component tab bar, Record Navigator, lower `Assembly Items` / `Query` sub-pane, and right-side docked `CurveFitPanel` (`Ctrl+T`) with 6 regression models, dynamic equation box, unit conversion, and live `QPainter` chart.
