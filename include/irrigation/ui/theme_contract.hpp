// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>

#include <QDialog>
#include <QIcon>
#include <QPalette>
#include <QSplashScreen>
#include <QString>
#include <QStringList>

class QApplication;
class QWidget;

namespace irrigation::ui::style {

enum class ThemeMode {
    Light,
    Dark
};

enum class IconId {
    FileNew,
    FileOpen,
    FileSave,
    FileSaveAs,
    FileExit,
    SettingsUnits,
    ThemeLight,
    ThemeDark,
    HelpAbout,
    WaterSupply,
    Pipe,
    ControlValve,
    OutletSprinkler,
    Pump,
    HydraulicJunction,
    IrrigationArea,
    RunDesign,
    FittingSelection,
    Reports,
    Layers,
    ZoomAll,
    Pan,
    CatalogEditor,
    CurveFit,
    Undo,
    Redo,
    Merge,
    Copy,
    Paste,
    SelectObject,
    DrawLine,
    DrawPolyline,
    DrawRectangle,
    DrawCircle,
    DrawArc,
    DrawText,
    ZoomIn,
    ZoomOut,
    ZoomWindow,
    GridToggle,
    OrthoToggle,
    DeleteItem,
    MoveItem,
    MiscHydraulic,
    Sprayline,
    Autohead,
    ElectricalWire,
    WettedRadii,
    DrawContour,
    DrawSpotHeight,
    ShowFlowLasso,
    ConvertElevations,
    DesignParameters,
    ClearConnectivityMarks,
    ViewErrors,
    PressureLimits,
    ReportExport,
    ReportPrint,
    PipeMatchingTable,
    ShowFittings,
    SupplierMultipliers,
    BomReport,
    CreateLabels,
    PipeReductions,
    PlotLayout,
    ExportPdf,
    ExportImage,
    ImportVector,
    ExportVector,
    ImportImage,
    ScaleImage,
    RepairProject,
    // Expanded GUI icon set (GUI_LAYOUT_AND_TOOLBARS.md)
    Cut,
    HelpTopics,
    ElectricalLight,
    ElectricalController,
    MiscElectrical,
    ElectricalJunction,
    Tape,
    UpdateLabels,
    CreateSymbol,
    ConnectOutlets,
    Redraw,
    ZoomPrevious,
    ZoomSelected,
    DynamicPan,
    GotoCoords,
    BirdsEye,
    SelectWindow,
    SelectCrossing,
    SelectLasso,
    SelectLast,
    SelectAdjoining,
    SelectConnected,
    SelectScreen,
    SelectAll,
    InvertSelection,
    ClearSelection,
    SelectionFilter,
    ChangeItem,
    ChangeType,
    DeleteType,
    MovePoint,
    CopyLinear,
    CopyRadial,
    CopyArray,
    CopyMultiple,
    CopyMirror,
    CopyOffset,
    RotateItem,
    ExplodeItem,
    ResizeItem,
    BreakItem,
    TrimItem,
    ExtendItem,
    MoveToFront,
    MoveToBack,
    DrawPoint,
    DrawDoubleLine,
    DrawContinuousLine,
    DrawPolygon,
    DrawEllipse,
    DrawCurve,
    DrawSpline,
    DrawHatch,
    DrawFill,
    DrawSymbol,
    DrawDimension,
    LayerShow,
    LayerPrint,
    LayerGroup,
    SavedView,
    FindItem,
    SqlQuery,
    WindowCascade,
    WindowTile,
    CleanFields,
    DeleteOrphanNozzles,
    AssemblyNew,
    AssemblyEdit,
    NozzleEdit
};

// Safely initializes embedded Qt resources (idempotent).
void initStyleResources();

// Theme state & application helpers.
ThemeMode currentTheme();
void applyTheme(QApplication& app, ThemeMode mode);
QString loadStyleSheet(ThemeMode mode);
QPalette buildPalette(ThemeMode mode);

// Icon & branding helpers backed by Qt resources (:/icons/..., :/branding/...).
QIcon appIcon();
QIcon loadIcon(IconId id, ThemeMode mode);
QIcon loadIcon(IconId id);
QIcon loadIconByName(const QString& name, ThemeMode mode);
QString iconResourcePath(IconId id, ThemeMode mode);
QString brandingResourcePath(const QString& assetName);
QStringList registeredIconNames();

// Lightweight splash screen (must not introduce artificial startup delay).
std::unique_ptr<QSplashScreen> createSplashScreen(ThemeMode mode = currentTheme());

// Professional About dialog displaying neutral working branding & attribution.
std::unique_ptr<QDialog> createAboutDialog(QWidget* parent = nullptr,
                                           ThemeMode mode = currentTheme());

}  // namespace irrigation::ui::style
