// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QMainWindow>
#include <QPointer>
#include <QString>
#include <QStringList>

#include "toolbar_customize_dialog.hpp"
#include "settings_sheet_dialog.hpp"

#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/project_maintenance.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QAction;
class QActionGroup;
class QCloseEvent;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QPoint;
class QPushButton;
class QTimer;
class QToolBar;

namespace irrigation::ui {

class BirdsEyeWidget;
class BomReportViewerDialog;
class CatalogEditorWindow;
class LayerBarWidget;
class PlanViewportWidget;
class ReportViewerDialog;
class ShowFlowDialog;
enum class PlanTool;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(
        std::unique_ptr<irrigation::core::IProjectService> service =
            irrigation::core::createProjectService(),
        QWidget* parent = nullptr);
    ~MainWindow() override;

    // Non-modal programmatic API safe for headless automated tests.
    // These methods never invoke blocking QMessageBox::exec() or QFileDialog.
    bool newProjectAction(
        irrigation::core::UnitPreset preset = irrigation::core::UnitPreset::Metric);
    bool openProjectFile(const QString& filePath,
                         const irrigation::core::LoadOptions& options = {});
    bool saveCurrentProject();
    bool saveProjectToFile(const QString& filePath);
    void setThemeMode(irrigation::ui::style::ThemeMode mode);
    CatalogEditorWindow* openCatalogEditor();

    // Milestone 3 non-modal programmatic accessors
    [[nodiscard]] PlanViewportWidget* planViewport() const;
    [[nodiscard]] LayerBarWidget* layerBar() const;
    [[nodiscard]] QAction* undoAction() const;
    [[nodiscard]] QAction* redoAction() const;
    void applySelectionFilter(const irrigation::core::SelectionFilter& filter);
    bool toggleLayerVisibility(const QString& layerName, bool show);
    bool applySavedView(const QString& viewName);

    // Milestone 7 non-modal hydraulic design & reporting API
    bool runHydraulicDesign(const irrigation::core::DesignRunOptions& options = {});
    void clearConnectivityMarks();
    bool applyDesignParameters(const irrigation::core::DesignParameters& params);
    int showZonePressureLimitsAll();
    int showZonePressureLimitsSelected();
    void clearZonePressureLimits();
    [[nodiscard]] std::optional<irrigation::core::GeneratedReport> generateHydraulicReport(
        irrigation::core::HydraulicReportKind kind) const;
    bool exportHydraulicReport(irrigation::core::HydraulicReportKind kind,
                               irrigation::core::ReportExportFormat format,
                               const QString& filePath);
    [[nodiscard]] const std::optional<irrigation::core::HydraulicDesignReport>&
    lastDesignReport() const;

    // UI workflow settings accessors (persisted in Project::persistedUiSettingsJson)
    [[nodiscard]] const irrigation::core::LabelSettings& labelSettings() const;
    [[nodiscard]] const irrigation::core::PlotTemplate& activePlotTemplate() const;
    [[nodiscard]] const irrigation::core::ImportExportSettings& importExportSettings() const;
    [[nodiscard]] const irrigation::core::PressureLimitMarkerSettings&
    pressureMarkerSettings() const;
    [[nodiscard]] const irrigation::core::CostingReportOptions& costingReportOptions() const;
    void setLabelSettings(const irrigation::core::LabelSettings& settings);
    void setActivePlotTemplate(const irrigation::core::PlotTemplate& tpl);
    void setImportExportSettings(const irrigation::core::ImportExportSettings& settings);
    void setPressureMarkerSettings(
        const irrigation::core::PressureLimitMarkerSettings& settings);
    void setCostingReportOptions(const irrigation::core::CostingReportOptions& options);

    // Milestone 8 non-modal fitting selection & BOM reporting API
    bool runFittingSelection(const irrigation::core::FittingSelectionOptions& options = {});
    [[nodiscard]] const std::optional<irrigation::core::FittingSelectionReport>&
    lastFittingReport() const;
    [[nodiscard]] std::optional<irrigation::core::BomReportResult> generateBomReport(
        irrigation::core::BomReportKind kind,
        const irrigation::core::CostingReportOptions& options = {}) const;
    bool exportBomReport(
        irrigation::core::BomReportKind kind,
        irrigation::core::ReportExportFormat format,
        const QString& filePath,
        const irrigation::core::CostingReportOptions& options = {});
    bool setEntityFittings(
        irrigation::core::EntityId entityId,
        const std::vector<irrigation::core::SelectedFittingRecord>& fittings);
    int applyBatchFittingOverride(
        const irrigation::core::BatchFittingFilter& filter,
        const std::vector<irrigation::core::SelectedFittingRecord>& fittings);

    // Milestone 9 non-modal labeling, plot layout & export API
    [[nodiscard]] std::optional<irrigation::core::LabelGenerationResult> createAutoLabels(
        const irrigation::core::LabelSettings& settings);
    [[nodiscard]] std::optional<irrigation::core::LabelGenerationResult> updateAutoLabels(
        const irrigation::core::LabelSettings& settings);
    [[nodiscard]] std::optional<irrigation::core::PipeReductionResult> createPipeReductions();
    [[nodiscard]] std::optional<irrigation::core::PlotLayoutInstance> placePlotLayout(
        const irrigation::core::PlotTemplate& tpl,
        const irrigation::core::PlotContext& ctx,
        const irrigation::core::Point2D& origin);
    bool exportPdfFile(
        const QString& filePath,
        const irrigation::core::PrintExportOptions& options = {});
    bool exportImageFile(
        const QString& filePath,
        irrigation::core::RasterImageFormat format,
        const irrigation::core::PrintExportOptions& options = {});
    [[nodiscard]] const std::optional<irrigation::core::PlotLayoutInstance>&
    lastPlotLayout() const;

    // Milestone 10 non-modal import/export, image calibration, repair & conversion API
    [[nodiscard]] std::optional<irrigation::core::VectorImportResult> importVectorFile(
        const QString& filePath,
        const irrigation::core::ImportExportSettings& settings = {});
    bool exportVectorFile(
        const QString& filePath,
        const irrigation::core::VectorExportOptions& options = {});
    irrigation::core::EntityId importRasterImage(
        const QString& imagePath,
        const irrigation::core::RasterImportOptions& options = {});
    [[nodiscard]] std::optional<irrigation::core::ImageScaleResult> scaleRasterImageByTwoPoints(
        irrigation::core::EntityId imageId,
        const irrigation::core::Point2D& p1,
        const irrigation::core::Point2D& p2,
        double targetDistanceM);
    [[nodiscard]] std::optional<irrigation::core::RepairReport> repairCurrentProject(
        const irrigation::core::RepairOptions& options = {});
    [[nodiscard]] std::optional<irrigation::core::RepairReport> repairProjectFileOnDisk(
        const QString& filePath,
        const irrigation::core::RepairOptions& options = {});
    [[nodiscard]] std::optional<irrigation::core::CompressReport> compressCurrentProject();
    [[nodiscard]] std::optional<irrigation::core::GeometryConversionResult>
    convertSelectedLinesToPipes(
        const irrigation::core::GeometryConversionOptions& options = {});
    [[nodiscard]] std::optional<irrigation::core::GeometryConversionResult>
    convertSelectedSymbolsToOutlets(
        const irrigation::core::GeometryConversionOptions& options = {});

    [[nodiscard]] QString lastError() const;
    [[nodiscard]] irrigation::core::ErrorCode lastErrorCode() const;
    [[nodiscard]] const irrigation::core::IProjectService& projectService() const;
    [[nodiscard]] irrigation::ui::style::ThemeMode themeMode() const;
    [[nodiscard]] CatalogEditorWindow* catalogEditorWindow() const;

    // Recent-files list (QSettings "RecentFiles"), most recent first.
    [[nodiscard]] static QStringList recentFiles();
    // Opens a project from the recent list after asking to save unsaved
    // changes (Cancel keeps the current project). Returns true if opened.
    bool openRecentProject(const QString& filePath);

    // Asks whether the image of raster `imageId` may be loaded when it lies
    // outside the project folder (e.g. it was declined when the project was
    // opened). Returns true when the image is trusted afterwards. Modal.
    bool requestRasterImageApproval(irrigation::core::EntityId imageId);

signals:
    void errorOccurred(irrigation::core::ErrorCode code, const QString& message);
    void sessionStateChanged();
    void designCompleted(bool success);
    void fittingSelectionCompleted(bool success);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    // File & app
    void onNewTriggered();
    void onOpenTriggered();
    void onSaveTriggered();
    void onSaveAsTriggered();
    void onUnitPresetTriggered(bool checked);
    void onThemeTriggered(bool checked);
    void onOpenCatalogEditorTriggered();
    void onAboutTriggered();
    void onAutoBackupTimeout();

    // Edit
    void onUndoTriggered();
    void onRedoTriggered();
    void onDeleteTriggered();
    void onUndeleteTriggered();
    void onSelectAllTriggered();
    void onSelectConnectedTriggered();
    void onInvertSelectionTriggered();
    void onClearSelectionTriggered();
    void onSelectionFilterTriggered();
    void onPropertiesTriggered();
    void onBringToFrontTriggered();
    void onSendToBackTriggered();

    // View
    void onZoomAllTriggered();
    void onZoomInTriggered();
    void onZoomOutTriggered();
    void onZoomWindowTriggered();
    void onZoomSelectedTriggered();
    void onZoomPreviousTriggered();
    void onPanToolTriggered();
    void onGotoCoordsTriggered();
    void onGridToggled(bool checked);
    void onOrthoToggled(bool checked);
    void onCircularCursorToggled(bool checked);
    void onWettedRadiiToggled(bool checked);
    void onCycleSnapBehaviorTriggered();

    // Hydraulic & Electrical / Tools / Reports / Settings
    void onHydraulicToolTriggered();
    void onSpraylineTriggered();
    void onAutoheadTriggered();
    void onConnectOutletsTriggered();
    void onConvertToWaterSupplyTriggered();
    void onMiscSettingsTriggered();
    void onDesignDetailsTriggered();
    void onUnitSettingsTriggered();
    void onWorkspaceSettingsTriggered();
    void onAutoBackupSettingsTriggered();
    void onObjectInfoTriggered();
    void onLiveFlowChanged(const irrigation::core::LiveFlowSummary& summary);

    // Terrain elevations & irrigation areas (M5)
    void onContourToolTriggered();
    void onSpotHeightToolTriggered();
    void onIrrigationAreaToolTriggered();
    void onConvertToElevationsTriggered();
    void onShowFlowTriggered();
    void onShowFlowComputed(const irrigation::core::ShowFlowSummary& summary);

    // Design workflow, diagnostics & reports (M7)
    void onRunDesignTriggered();
    void onDesignParametersTriggered();
    void onClearConnectivityMarksTriggered();
    void onViewErrorsTriggered();
    void onReportActionTriggered();
    void onShowPressureLimitsAllTriggered();
    void onShowPressureLimitsSelectedTriggered();
    void onClearPressureLimitsTriggered();
    void onReportSettingsTriggered();

    // Fitting selection, overrides & BOM reports (M8)
    void onRunFittingSelectionTriggered();
    void onPipeFittingTableTriggered();
    void onShowFittingsTriggered();
    void onBatchChangeFittingsTriggered();
    void onBomReportActionTriggered();
    void onSupplierMultipliersTriggered();
    void onCostingReportOptionsTriggered();

    // Labeling, plot templates & print/export output (M9)
    void onPrintTriggered();
    void onExportPdfTriggered();
    void onExportImageTriggered();
    void onPipeReductionsTriggered();
    void onPlotLayoutTriggered();
    void onCreateLabelsTriggered();
    void onUpdateLabelsTriggered();
    void onPlotTemplateEditorTriggered();
    void onLabelSettingsTriggered();

    // Import/export, image calibration, repair & user tools (M10)
    void onImportVectorTriggered();
    void onImportContoursTriggered();
    void onImportImageTriggered();
    void onExportVectorTriggered();
    void onRepairProjectTriggered();
    void onCompressProjectTriggered();
    void onScaleImageTriggered();
    void onConvertLinesToPipesTriggered();
    void onConvertSymbolsToOutletsTriggered();
    void onImportExportSettingsTriggered();
    void onCustomizeUserToolsTriggered();
    void onLaunchUserToolTriggered();

    // Draw / tool sync
    void onDrawToolTriggered();
    void onViewportToolChanged(PlanTool tool);
    void onCursorWorldChanged(double xM, double yM, double relDistM, double relAngleDeg);
    void onCursorElevationChanged(std::optional<double> zM);
    void onDirectEntryReturnPressed();
    void onProjectMutated();
    void onOpenLayerManagerTriggered();
    void onEntityPropertiesRequested(irrigation::core::EntityId id);

    // Phase 2B / 14-menu / 11-toolbar / 6-panel status bar slots
    void onRedrawTriggered();
    void onDynamicPanTriggered();
    void onTileWindowsTriggered();
    void onHelpTopicsTriggered();
    void onReportsPrintSetupTriggered();
    void onOpenRunningSnapsDialogTriggered();
    void onCycleInfoPanelTriggered();
    void onToggleSelectionFilterTriggered();
    void onModifyChangeTypeTriggered();
    void onDoubleLineTriggered();
    void onPolygonCenterTriggered();
    void onPolygonSideTriggered();
    void onHatchSelectionTriggered();
    void onHatchBoundaryTriggered();
    void onHatchSeedTriggered();
    void onFillSelectionTriggered();
    void onFillBoundaryTriggered();
    void onFillSeedTriggered();
    void onDimensionSettingsTriggered();
    void onLeaderDatumSettingsTriggered();
    void onSymbolToolTriggered();
    void onCreateSymbolTriggered();
    void onCreateWettedRadiiTriggered();
    void onLinearCopyTriggered();
    void onRadialCopyTriggered();
    void onMultipleCopyTriggered();
    void onResizeDialogTriggered();
    void onEditPlotTemplateFileTriggered();
    void onMakeActiveAreaTriggered();
    void onMakeLegendTriggered();
    void onMoveFillsToBackTriggered();
    void onSavePlotTemplateFileTriggered();
    void onSelectEntitiesOnLayer(const QString& layerName);
    void onMoveSelectionToLayer(const QString& layerName);
    void onUpdateSavedView(const QString& viewName);
    void handleCanvasContextCommand(const QString& commandId);

private:
    void createActions();
    void createMenus();
    void createToolBars();
    void createDocks();
    void createStatusBar();
    void rebuildUserToolsMenu();
    void refreshIcons();
    void refreshSessionUi();
    void refreshUndoRedoActions();
    void refreshStatusBadges();
    void refreshInfoPanelButton();
    void refreshLiveFlowLabel(const irrigation::core::LiveFlowSummary& summary);
    void syncAutoBackupTimer();
    void resetUiSettingsToDefaults();
    void openSettingsSheet(SettingsTab tab);
    [[nodiscard]] SettingsSheetState buildSettingsSheetState() const;
    void applySettingsSheetState(const SettingsSheetState& state);
    void loadSettingsSheetUiPreferences();
    void saveSettingsSheetUiPreferences() const;
    void registerBuiltInToolbar(QToolBar* tb,
                                const QString& objectName,
                                const QString& title,
                                bool defaultVisible);
    void openToolbarCustomizeDialog();
    void applyToolbarAppearance(const ToolbarAppearanceOptions& options);
    void loadToolbarPreferences();
    void saveToolbarPreferences() const;
    void cycleInfoPanelMode();
    void showInfoPanelMenu(const QPoint& globalPos);
    void showSnapPanelMenu(const QPoint& globalPos);
    void showFilterPanelMenu(const QPoint& globalPos);
    [[nodiscard]] QString computeInfoPanelModeText(int mode, bool includeLabel) const;
    [[nodiscard]] QString computeFilterTooltip() const;
    [[nodiscard]] QString serializeUiSettingsJson() const;
    void restoreUiSettingsJson(const std::string& jsonText);
    void syncPersistedUiSettingsToProject();
    bool commitUiSettingsChange(const QString& undoLabel);
    void adoptProjectUiSettings();
    void onProjectContentChanged();
    void captureHydraulicSnapshot();
    void invalidateHydraulicResults();
    void resetSessionStateForNewProject();
    void addRecentFile(const QString& filePath);
    // Prompts for untrusted raster paths the user has not declined yet in
    // this project session; declined paths are remembered.
    void confirmUntrustedRasterPaths();
    // Shows the "Load External Images?" prompt; true when the user approved.
    bool askToLoadExternalImages(const QStringList& paths);
    [[nodiscard]] QString sessionDisplayName() const;
    [[nodiscard]] QString lengthUnitSymbolText() const;
    bool maybeSave();
    void setError(irrigation::core::ErrorCode code, const QString& message);
    void clearError();
    void showInteractiveError(const QString& title, const QString& fallbackMessage);

    struct HydraulicStateSnapshot;

    std::unique_ptr<irrigation::core::IProjectService> service_;
    // Hydraulic-relevant project state at the time the design / fitting
    // results were produced; any later difference invalidates them.
    std::unique_ptr<HydraulicStateSnapshot> hydraulicSnapshot_;
    bool suppressHydraulicInvalidation_ = false;
    // persistedUiSettingsJson as last written to / read from the project and
    // the serialisation of the in-memory settings at that point.
    std::string syncedProjectUiJson_;
    std::string syncedUiSettingsJson_;
    bool adoptingProjectUiSettings_ = false;
    std::unique_ptr<irrigation::core::IHydraulicDesignEngine> designEngine_;
    std::unique_ptr<irrigation::core::IHydraulicReportGenerator> reportGenerator_;
    std::unique_ptr<irrigation::core::IFittingSelectionEngine> fittingEngine_;
    std::unique_ptr<irrigation::core::IBomCostingEngine> bomEngine_;
    std::unique_ptr<irrigation::core::ILabelingEngine> labelingEngine_;
    std::unique_ptr<irrigation::core::IPlotLayoutEngine> plotLayoutEngine_;
    std::unique_ptr<irrigation::core::ICadImportExportEngine> cadImportExportEngine_;
    std::unique_ptr<irrigation::core::IProjectMaintenanceEngine> maintenanceEngine_;
    std::optional<irrigation::core::HydraulicDesignReport> lastDesignReport_;
    std::optional<irrigation::core::FittingSelectionReport> lastFittingReport_;
    std::optional<irrigation::core::PlotLayoutInstance> lastPlotLayout_;
    // Raster paths the user declined to load in the current project session.
    QStringList declinedRasterPaths_;
    irrigation::core::ImportExportSettings importExportSettings_;
    irrigation::core::LabelSettings labelSettings_ =
        irrigation::core::LabelSettings::createDefaults();
    irrigation::core::PlotTemplate activePlotTemplate_;
    irrigation::core::PressureLimitMarkerSettings pressureMarkerSettings_;
    irrigation::core::CostingReportOptions costingReportOptions_;
    PlanViewportWidget* planViewport_ = nullptr;
    LayerBarWidget* layerBar_ = nullptr;
    BirdsEyeWidget* birdsEye_ = nullptr;
    QDockWidget* layerBarDock_ = nullptr;
    QDockWidget* birdsEyeDock_ = nullptr;
    CatalogEditorWindow* catalogEditorWindow_ = nullptr;
    QPointer<ShowFlowDialog> showFlowDialog_;
    QPointer<ReportViewerDialog> reportViewerDialog_;
    QPointer<BomReportViewerDialog> bomReportViewerDialog_;
    // 11 built-in docked toolbars (GUI_LAYOUT_AND_TOOLBARS.md §2.1-2.4)
    QToolBar* toolbarFile_ = nullptr;
    QToolBar* toolbarElectric_ = nullptr;
    QToolBar* toolbarHydraulic_ = nullptr;
    QToolBar* toolbarTool_ = nullptr;
    QToolBar* toolbarDesign_ = nullptr;
    QToolBar* toolbarDimension_ = nullptr;
    QToolBar* toolbarSnap_ = nullptr;
    QToolBar* toolbarZoom_ = nullptr;
    QToolBar* toolbarSelect_ = nullptr;
    QToolBar* toolbarModify_ = nullptr;
    QToolBar* toolbarDrawing_ = nullptr;
    std::vector<ToolbarEntryInfo> toolbarEntries_;
    ToolbarAppearanceOptions toolbarAppearance_;
    QTimer* autoBackupTimer_ = nullptr;

    // Exact 14 Top-Level Menus (MENUS_AND_COMMANDS.md §2)
    QMenu* fileMenu_ = nullptr;
    QMenu* editMenu_ = nullptr;
    QMenu* viewMenu_ = nullptr;
    QMenu* drawMenu_ = nullptr;
    QMenu* hydraulicMenu_ = nullptr;
    QMenu* electricalMenu_ = nullptr;
    QMenu* settingsMenu_ = nullptr;
    QMenu* modifyMenu_ = nullptr;
    QMenu* toolsMenu_ = nullptr;
    QMenu* designMenu_ = nullptr;
    QMenu* reportsMenu_ = nullptr;
    QMenu* plotTemplateMenu_ = nullptr;
    QMenu* userToolsMenu_ = nullptr;
    QMenu* helpMenu_ = nullptr;

    QMenu* designReportsMenu_ = nullptr;
    QMenu* pressureLimitsMenu_ = nullptr;
    QMenu* unitsMenu_ = nullptr;
    QMenu* themeMenu_ = nullptr;
    QMenu* runningSnapsMenu_ = nullptr;

    // File actions
    QAction* newAction_ = nullptr;
    QAction* openAction_ = nullptr;
    QAction* saveAction_ = nullptr;
    QAction* saveAsAction_ = nullptr;
    QAction* printAction_ = nullptr;
    QAction* reportsPrintSetupAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QAction* exportImageAction_ = nullptr;
    QAction* exitAction_ = nullptr;

    // Edit actions
    QAction* undoAction_ = nullptr;
    QAction* redoAction_ = nullptr;
    QAction* cutAction_ = nullptr;
    QAction* copyAction_ = nullptr;
    QAction* pasteAction_ = nullptr;
    QAction* deleteAction_ = nullptr;
    QAction* undeleteAction_ = nullptr;
    QAction* selectAllAction_ = nullptr;
    QAction* selectWindowAction_ = nullptr;
    QAction* selectCrossingAction_ = nullptr;
    QAction* selectLassoAction_ = nullptr;
    QAction* selectLastAction_ = nullptr;
    QAction* selectAdjoiningAction_ = nullptr;
    QAction* selectConnectedAction_ = nullptr;
    QAction* selectScreenAction_ = nullptr;
    QAction* invertSelectionAction_ = nullptr;
    QAction* clearSelectionAction_ = nullptr;
    QAction* selectionFilterAction_ = nullptr;
    QAction* toggleSelectionFilterAction_ = nullptr;
    QAction* propertiesAction_ = nullptr;
    QAction* bringToFrontAction_ = nullptr;
    QAction* sendToBackAction_ = nullptr;

    // Modify actions
    QAction* modifyChangeTypeAction_ = nullptr;
    QAction* modifyDeleteTypeAction_ = nullptr;
    QAction* modifyMoveAction_ = nullptr;
    QAction* modifyMovePointAction_ = nullptr;
    QAction* modifyCopyLinearAction_ = nullptr;
    QAction* modifyCopyRadialAction_ = nullptr;
    QAction* modifyCopyArrayAction_ = nullptr;
    QAction* modifyCopyMultipleAction_ = nullptr;
    QAction* modifyCopyMirrorAction_ = nullptr;
    QAction* modifyCopyOffsetAction_ = nullptr;
    QAction* modifyRotateAction_ = nullptr;
    QAction* modifyExplodeAction_ = nullptr;
    QAction* modifyResizeAction_ = nullptr;
    QAction* modifyBreakAction_ = nullptr;
    QAction* modifyTrimAction_ = nullptr;
    QAction* modifyExtendAction_ = nullptr;

    // View actions
    QAction* redrawAction_ = nullptr;
    QAction* zoomAllAction_ = nullptr;
    QAction* zoomInAction_ = nullptr;
    QAction* zoomOutAction_ = nullptr;
    QAction* zoomWindowAction_ = nullptr;
    QAction* zoomSelectedAction_ = nullptr;
    QAction* zoomPreviousAction_ = nullptr;
    QAction* panAction_ = nullptr;
    QAction* dynamicPanAction_ = nullptr;
    QAction* gotoCoordsAction_ = nullptr;
    QAction* toolbarsCustomizeAction_ = nullptr;
    QAction* statusBarToggleAction_ = nullptr;
    QAction* tileWindowsAction_ = nullptr;
    QAction* gridToggleAction_ = nullptr;
    QAction* orthoToggleAction_ = nullptr;
    QAction* circularCursorAction_ = nullptr;
    QAction* wettedRadiiAction_ = nullptr;
    QAction* cycleSnapBehaviorAction_ = nullptr;
    QAction* cycleInfoPanelAction_ = nullptr;
    QAction* runningSnapsDialogAction_ = nullptr;

    // Hydraulic & Electrical actions
    QAction* placeWaterSupplyAction_ = nullptr;
    QAction* placePipeAction_ = nullptr;
    QAction* placeControlValveAction_ = nullptr;
    QAction* placeOutletAction_ = nullptr;
    QAction* placePumpAction_ = nullptr;
    QAction* placeMiscHydraulicAction_ = nullptr;
    QAction* placeHydraulicJunctionAction_ = nullptr;
    QAction* placeTapeAction_ = nullptr;
    QAction* spraylineAction_ = nullptr;
    QAction* autoheadAction_ = nullptr;
    QAction* placeWireAction_ = nullptr;
    QAction* placeControllerAction_ = nullptr;
    QAction* placeLightAction_ = nullptr;
    QAction* placeMiscElectricalAction_ = nullptr;
    QAction* placeElectricalJunctionAction_ = nullptr;

    // Draw actions
    QActionGroup* toolActionGroup_ = nullptr;
    QAction* selectToolAction_ = nullptr;
    QAction* drawPointAction_ = nullptr;
    QAction* drawLineAction_ = nullptr;
    QAction* drawDoubleLineAction_ = nullptr;
    QAction* drawContinuousLineAction_ = nullptr;
    QAction* drawPolylineAction_ = nullptr;
    QAction* drawRectangleAction_ = nullptr;
    QAction* drawRectangle3PointAction_ = nullptr;
    QAction* drawPolygonCenterAction_ = nullptr;
    QAction* drawPolygonSideAction_ = nullptr;
    QAction* drawPolygonIrregularAction_ = nullptr;
    QAction* drawCircle3PointAction_ = nullptr;
    QAction* drawCircleDiameterAction_ = nullptr;
    QAction* drawCircleAction_ = nullptr;
    QAction* drawEllipseAction_ = nullptr;
    QAction* drawBezierSingleAction_ = nullptr;
    QAction* drawBezierContinuousAction_ = nullptr;
    QAction* drawSplineAction_ = nullptr;
    QAction* drawArcStartMidEndAction_ = nullptr;
    QAction* drawArcAction_ = nullptr;
    QAction* drawArcEllipticalAction_ = nullptr;
    QAction* drawHatchSelectionAction_ = nullptr;
    QAction* drawHatchBoundaryAction_ = nullptr;
    QAction* drawHatchSeedAction_ = nullptr;
    QAction* drawFillSelectionAction_ = nullptr;
    QAction* drawFillBoundaryAction_ = nullptr;
    QAction* drawFillSeedAction_ = nullptr;
    QAction* dimSettingsAction_ = nullptr;
    QAction* leaderDatumSettingsAction_ = nullptr;
    QAction* dimLinearAction_ = nullptr;
    QAction* dimAngularAction_ = nullptr;
    QAction* dimRadialAction_ = nullptr;
    QAction* dimDiameterAction_ = nullptr;
    QAction* dimOrdinateAction_ = nullptr;
    QAction* dimLeaderAction_ = nullptr;
    QAction* dimDatumAction_ = nullptr;
    QAction* drawSymbolAction_ = nullptr;
    QAction* drawTextAction_ = nullptr;
    QAction* drawContourAction_ = nullptr;
    QAction* drawSpotHeightAction_ = nullptr;
    QAction* drawIrrigationAreaAction_ = nullptr;
    QAction* showFlowAction_ = nullptr;

    // One-shot snap toolbar actions
    std::vector<QAction*> oneShotSnapActions_;
    std::vector<QAction*> runningSnapMenuActions_;

    // Plot Template menu actions
    QAction* plotTemplateEditAction_ = nullptr;
    QAction* plotTemplateMakeActiveAreaAction_ = nullptr;
    QAction* plotTemplateMakeLegendAction_ = nullptr;
    QAction* plotTemplateMoveFillsToBackAction_ = nullptr;
    QAction* plotTemplateSaveAction_ = nullptr;

    // Extra Tools actions
    QAction* createWettedRadiiAction_ = nullptr;
    QAction* createSymbolAction_ = nullptr;
    QAction* checkConnectivityAction_ = nullptr;
    QAction* syncCatalogAction_ = nullptr;
    QAction* seedCatalogAction_ = nullptr;
    QAction* helpTopicsAction_ = nullptr;
    QAction* supportHelpAction_ = nullptr;
    QAction* webPortalAction_ = nullptr;

    // Settings / Tools / Reports / Help actions
    QAction* layerManagerAction_ = nullptr;
    QAction* hideSelectedLayerAction_ = nullptr;
    QAction* showHiddenLayerAction_ = nullptr;
    QAction* designDetailsAction_ = nullptr;
    QAction* unitSettingsAction_ = nullptr;
    QAction* workspaceSettingsAction_ = nullptr;
    QAction* autoBackupSettingsAction_ = nullptr;
    QAction* miscSettingsAction_ = nullptr;
    QAction* connectOutletsAction_ = nullptr;
    QAction* convertToWaterSupplyAction_ = nullptr;
    QAction* convertElevationsAction_ = nullptr;
    QAction* objectInfoAction_ = nullptr;

    // Design & Reports actions (M7)
    QAction* runDesignAction_ = nullptr;
    QAction* designParamsAction_ = nullptr;
    QAction* clearConnectivityMarksAction_ = nullptr;
    QAction* reportDesignSummaryAction_ = nullptr;
    QAction* reportSystemDutyAction_ = nullptr;
    QAction* reportZoneFlowAction_ = nullptr;
    QAction* reportWaterRequirementsAction_ = nullptr;
    QAction* viewErrorsAction_ = nullptr;
    QAction* pressureLimitsAllAction_ = nullptr;
    QAction* pressureLimitsSelectedAction_ = nullptr;
    QAction* pressureLimitsClearAction_ = nullptr;
    QAction* reportSettingsAction_ = nullptr;

    // Fitting Selection, Overrides & BOM Reports actions (M8)
    QAction* fittingSelectionAction_ = nullptr;
    QAction* pipeFittingTableAction_ = nullptr;
    QAction* showFittingsAction_ = nullptr;
    QAction* batchChangeFittingsAction_ = nullptr;
    QAction* reportBomAction_ = nullptr;
    QAction* reportZoneMainlineBomAction_ = nullptr;
    QAction* reportBomBySupplierAction_ = nullptr;
    QAction* reportJunctionBomAction_ = nullptr;
    QAction* reportBomWithCostsAction_ = nullptr;
    QAction* supplierMultipliersAction_ = nullptr;
    QAction* costingReportOptionsAction_ = nullptr;

    // Labeling, plot templates & output actions (M9)
    QAction* pipeReductionsAction_ = nullptr;
    QAction* plotLayoutAction_ = nullptr;
    QAction* createLabelsAction_ = nullptr;
    QAction* updateLabelsAction_ = nullptr;
    QAction* plotTemplateEditorAction_ = nullptr;
    QAction* labelSettingsAction_ = nullptr;

    // Import/export, image calibration, repair & user tools actions (M10)
    QAction* importVectorAction_ = nullptr;
    QAction* importContoursAction_ = nullptr;
    QAction* importImageAction_ = nullptr;
    QAction* exportVectorAction_ = nullptr;
    QAction* repairProjectAction_ = nullptr;
    QAction* compressProjectAction_ = nullptr;
    QAction* scaleImageAction_ = nullptr;
    QAction* convertLinesToPipesAction_ = nullptr;
    QAction* convertSymbolsToOutletsAction_ = nullptr;
    QAction* importExportSettingsAction_ = nullptr;
    QAction* customizeUserToolsAction_ = nullptr;
    std::vector<irrigation::core::UserToolEntry> userTools_;

    QActionGroup* unitPresetGroup_ = nullptr;
    QAction* unitMetricAction_ = nullptr;
    QAction* unitUsAction_ = nullptr;

    QActionGroup* themeGroup_ = nullptr;
    QAction* themeLightAction_ = nullptr;
    QAction* themeDarkAction_ = nullptr;

    QAction* aboutAction_ = nullptr;
    QAction* catalogEditorAction_ = nullptr;

    // 6-compartment interactive Status Bar widgets (GUI_LAYOUT_AND_TOOLBARS.md §2.6)
    QLineEdit* directEntryEdit_ = nullptr;
    QLabel* flowStatusLabel_ = nullptr;
    QLabel* coordsStatusLabel_ = nullptr;
    QLabel* relDistAngleStatusLabel_ = nullptr;
    QPushButton* infoStatusPanel_ = nullptr;
    QPushButton* snapStatusPanel_ = nullptr;
    QPushButton* filterStatusPanel_ = nullptr;

    // Info panel & SettingsSheet UI state
    int infoPanelMode_ = 0;  // 0..7
    std::optional<double> lastCursorElevationM_;
    SettingsSheetState uiPrefs_;
    bool birdsEyeShownOnce_ = false;
    bool customToolBarInitialized_ = false;

    // Runtime state
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;
    QString lastError_;
    irrigation::core::ErrorCode lastErrorCode_ = irrigation::core::ErrorCode::Ok;
};

}  // namespace irrigation::ui
