// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/ui/theme_contract.hpp"

#include <array>

#include <QFile>

namespace irrigation::ui::style {

namespace {

struct IconEntry {
    IconId id;
    const char* name;
};

constexpr std::array<IconEntry, 141> kIconRegistry{{
    {IconId::FileNew, "file-new"},
    {IconId::FileOpen, "file-open"},
    {IconId::FileSave, "file-save"},
    {IconId::FileSaveAs, "file-save-as"},
    {IconId::FileExit, "file-exit"},
    {IconId::SettingsUnits, "settings-units"},
    {IconId::ThemeLight, "theme-light"},
    {IconId::ThemeDark, "theme-dark"},
    {IconId::HelpAbout, "help-about"},
    {IconId::WaterSupply, "water-supply"},
    {IconId::Pipe, "pipe"},
    {IconId::ControlValve, "control-valve"},
    {IconId::OutletSprinkler, "outlet-sprinkler"},
    {IconId::Pump, "pump"},
    {IconId::HydraulicJunction, "hydraulic-junction"},
    {IconId::IrrigationArea, "irrigation-area"},
    {IconId::RunDesign, "run-design"},
    {IconId::FittingSelection, "fitting-selection"},
    {IconId::Reports, "reports"},
    {IconId::Layers, "layers"},
    {IconId::ZoomAll, "zoom-all"},
    {IconId::Pan, "pan"},
    {IconId::CatalogEditor, "catalog-editor"},
    {IconId::CurveFit, "curve-fit"},
    {IconId::Undo, "undo"},
    {IconId::Redo, "redo"},
    {IconId::Merge, "merge"},
    {IconId::Copy, "copy"},
    {IconId::Paste, "paste"},
    {IconId::SelectObject, "select-object"},
    {IconId::DrawLine, "draw-line"},
    {IconId::DrawPolyline, "draw-polyline"},
    {IconId::DrawRectangle, "draw-rectangle"},
    {IconId::DrawCircle, "draw-circle"},
    {IconId::DrawArc, "draw-arc"},
    {IconId::DrawText, "draw-text"},
    {IconId::ZoomIn, "zoom-in"},
    {IconId::ZoomOut, "zoom-out"},
    {IconId::ZoomWindow, "zoom-window"},
    {IconId::GridToggle, "grid-toggle"},
    {IconId::OrthoToggle, "ortho-toggle"},
    {IconId::DeleteItem, "delete-item"},
    {IconId::MoveItem, "move-item"},
    {IconId::MiscHydraulic, "misc-hydraulic"},
    {IconId::Sprayline, "sprayline"},
    {IconId::Autohead, "autohead"},
    {IconId::ElectricalWire, "electrical-wire"},
    {IconId::WettedRadii, "wetted-radii"},
    {IconId::DrawContour, "draw-contour"},
    {IconId::DrawSpotHeight, "draw-spot-height"},
    {IconId::ShowFlowLasso, "show-flow-lasso"},
    {IconId::ConvertElevations, "convert-elevations"},
    {IconId::DesignParameters, "design-parameters"},
    {IconId::ClearConnectivityMarks, "clear-connectivity-marks"},
    {IconId::ViewErrors, "view-errors"},
    {IconId::PressureLimits, "pressure-limits"},
    {IconId::ReportExport, "report-export"},
    {IconId::ReportPrint, "report-print"},
    {IconId::PipeMatchingTable, "pipe-matching-table"},
    {IconId::ShowFittings, "show-fittings"},
    {IconId::SupplierMultipliers, "supplier-multipliers"},
    {IconId::BomReport, "bom-report"},
    {IconId::CreateLabels, "create-labels"},
    {IconId::PipeReductions, "pipe-reductions"},
    {IconId::PlotLayout, "plot-layout"},
    {IconId::ExportPdf, "export-pdf"},
    {IconId::ExportImage, "export-image"},
    {IconId::ImportVector, "import-vector"},
    {IconId::ExportVector, "export-vector"},
    {IconId::ImportImage, "import-image"},
    {IconId::ScaleImage, "scale-image"},
    {IconId::RepairProject, "repair-project"},
    {IconId::Cut, "cut"},
    {IconId::HelpTopics, "help-topics"},
    {IconId::ElectricalLight, "electrical-light"},
    {IconId::ElectricalController, "electrical-controller"},
    {IconId::MiscElectrical, "misc-electrical"},
    {IconId::ElectricalJunction, "electrical-junction"},
    {IconId::Tape, "tape"},
    {IconId::UpdateLabels, "update-labels"},
    {IconId::CreateSymbol, "create-symbol"},
    {IconId::ConnectOutlets, "connect-outlets"},
    {IconId::Redraw, "redraw"},
    {IconId::ZoomPrevious, "zoom-previous"},
    {IconId::ZoomSelected, "zoom-selected"},
    {IconId::DynamicPan, "dynamic-pan"},
    {IconId::GotoCoords, "goto-coords"},
    {IconId::BirdsEye, "birds-eye"},
    {IconId::SelectWindow, "select-window"},
    {IconId::SelectCrossing, "select-crossing"},
    {IconId::SelectLasso, "select-lasso"},
    {IconId::SelectLast, "select-last"},
    {IconId::SelectAdjoining, "select-adjoining"},
    {IconId::SelectConnected, "select-connected"},
    {IconId::SelectScreen, "select-screen"},
    {IconId::SelectAll, "select-all"},
    {IconId::InvertSelection, "invert-selection"},
    {IconId::ClearSelection, "clear-selection"},
    {IconId::SelectionFilter, "selection-filter"},
    {IconId::ChangeItem, "change-item"},
    {IconId::ChangeType, "change-type"},
    {IconId::DeleteType, "delete-type"},
    {IconId::MovePoint, "move-point"},
    {IconId::CopyLinear, "copy-linear"},
    {IconId::CopyRadial, "copy-radial"},
    {IconId::CopyArray, "copy-array"},
    {IconId::CopyMultiple, "copy-multiple"},
    {IconId::CopyMirror, "copy-mirror"},
    {IconId::CopyOffset, "copy-offset"},
    {IconId::RotateItem, "rotate-item"},
    {IconId::ExplodeItem, "explode-item"},
    {IconId::ResizeItem, "resize-item"},
    {IconId::BreakItem, "break-item"},
    {IconId::TrimItem, "trim-item"},
    {IconId::ExtendItem, "extend-item"},
    {IconId::MoveToFront, "move-to-front"},
    {IconId::MoveToBack, "move-to-back"},
    {IconId::DrawPoint, "draw-point"},
    {IconId::DrawDoubleLine, "draw-double-line"},
    {IconId::DrawContinuousLine, "draw-continuous-line"},
    {IconId::DrawPolygon, "draw-polygon"},
    {IconId::DrawEllipse, "draw-ellipse"},
    {IconId::DrawCurve, "draw-curve"},
    {IconId::DrawSpline, "draw-spline"},
    {IconId::DrawHatch, "draw-hatch"},
    {IconId::DrawFill, "draw-fill"},
    {IconId::DrawSymbol, "draw-symbol"},
    {IconId::DrawDimension, "draw-dimension"},
    {IconId::LayerShow, "layer-show"},
    {IconId::LayerPrint, "layer-print"},
    {IconId::LayerGroup, "layer-group"},
    {IconId::SavedView, "saved-view"},
    {IconId::FindItem, "find-item"},
    {IconId::SqlQuery, "sql-query"},
    {IconId::WindowCascade, "window-cascade"},
    {IconId::WindowTile, "window-tile"},
    {IconId::CleanFields, "clean-fields"},
    {IconId::DeleteOrphanNozzles, "delete-orphan-nozzles"},
    {IconId::AssemblyNew, "assembly-new"},
    {IconId::AssemblyEdit, "assembly-edit"},
    {IconId::NozzleEdit, "nozzle-edit"},
}};

QString themeFolderName(ThemeMode mode) {
    return (mode == ThemeMode::Dark) ? QStringLiteral("dark") : QStringLiteral("light");
}

QString iconNameForId(IconId id) {
    for (const auto& entry : kIconRegistry) {
        if (entry.id == id) {
            return QString::fromLatin1(entry.name);
        }
    }
    return {};
}

bool isKnownIconName(const QString& name) {
    for (const auto& entry : kIconRegistry) {
        if (name == QLatin1StringView(entry.name)) {
            return true;
        }
    }
    return false;
}

}  // namespace

QIcon appIcon() {
    initStyleResources();
    const QString path = brandingResourcePath(QStringLiteral("app-icon.svg"));
    if (!QFile::exists(path)) {
        return QIcon();
    }
    return QIcon(path);
}

QIcon loadIcon(IconId id, ThemeMode mode) {
    initStyleResources();
    const QString path = iconResourcePath(id, mode);
    if (path.isEmpty() || !QFile::exists(path)) {
        return QIcon();
    }
    return QIcon(path);
}

QIcon loadIcon(IconId id) {
    return loadIcon(id, currentTheme());
}

QIcon loadIconByName(const QString& name, ThemeMode mode) {
    initStyleResources();
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || !isKnownIconName(trimmed)) {
        return QIcon();
    }
    const QString path =
        QStringLiteral(":/icons/%1/%2.svg").arg(themeFolderName(mode), trimmed);
    if (!QFile::exists(path)) {
        return QIcon();
    }
    return QIcon(path);
}

QString iconResourcePath(IconId id, ThemeMode mode) {
    const QString name = iconNameForId(id);
    if (name.isEmpty()) {
        return {};
    }
    return QStringLiteral(":/icons/%1/%2.svg").arg(themeFolderName(mode), name);
}

QString brandingResourcePath(const QString& assetName) {
    return QStringLiteral(":/branding/%1").arg(assetName);
}

QStringList registeredIconNames() {
    QStringList names;
    names.reserve(static_cast<qsizetype>(kIconRegistry.size()));
    for (const auto& entry : kIconRegistry) {
        names.append(QString::fromLatin1(entry.name));
    }
    return names;
}

}  // namespace irrigation::ui::style
