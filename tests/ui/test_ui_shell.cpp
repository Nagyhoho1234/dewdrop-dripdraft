#include <filesystem>
#include <vector>

#include <QApplication>
#include <QDialog>
#include <QIcon>
#include <QSplashScreen>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include "catalog_editor_window.hpp"
#include "curve_fit_dialog.hpp"
#include "design_dialogs.hpp"
#include "fittings_bom_dialogs.hpp"
#include "import_repair_dialogs.hpp"
#include "plot_dialogs.hpp"
#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/project_maintenance.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/ui/theme_contract.hpp"
#include "main_window.hpp"
#include "plan_viewport_widget.hpp"

namespace {

struct ReadOnlyCleanup {
    std::filesystem::path path;
    ~ReadOnlyCleanup() {
        if (!path.empty() && std::filesystem::exists(path)) {
            std::error_code ec;
            std::filesystem::permissions(
                path,
                std::filesystem::perms::owner_write | std::filesystem::perms::owner_read,
                std::filesystem::perm_options::add, ec);
            std::filesystem::remove(path, ec);
        }
    }
};

}  // namespace

class TestUiShell : public QObject {
    Q_OBJECT

private slots:
    void initialShellState() {
        irrigation::ui::MainWindow window;
        QVERIFY(window.windowTitle().contains("Untitled"));
        QVERIFY(window.windowTitle().contains("Dewdrop DripDraft"));
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{0});
        QCOMPARE(window.projectService().sessionState().unitPreset,
                 irrigation::core::UnitPreset::Metric);
    }

    void newSaveAsOpenRoundTrip() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString filePath = tempDir.filePath("shell_roundtrip.irrproj");

        irrigation::ui::MainWindow window;
        QVERIFY(window.newProjectAction(irrigation::core::UnitPreset::US));
        QCOMPARE(window.projectService().sessionState().unitPreset,
                 irrigation::core::UnitPreset::US);

        QVERIFY(window.saveProjectToFile(filePath));
        QVERIFY(QFileInfo::exists(filePath));
        QVERIFY(window.windowTitle().contains("shell_roundtrip.irrproj"));

        QVERIFY(window.newProjectAction(irrigation::core::UnitPreset::Metric));
        QCOMPARE(window.projectService().sessionState().unitPreset,
                 irrigation::core::UnitPreset::Metric);

        QVERIFY(window.openProjectFile(filePath));
        QCOMPARE(window.projectService().sessionState().unitPreset,
                 irrigation::core::UnitPreset::US);
        QVERIFY(window.windowTitle().contains("shell_roundtrip.irrproj"));
        QVERIFY(!window.projectService().sessionState().dirty);
    }

    void readOnlyOpenReturnsStructuredError() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString filePath = tempDir.filePath("readonly_shell.irrproj");
        const std::filesystem::path stdPath(filePath.toStdWString());
        ReadOnlyCleanup cleanup{stdPath};

        irrigation::ui::MainWindow window;
        QVERIFY(window.saveProjectToFile(filePath));

        std::error_code ec;
        std::filesystem::permissions(stdPath,
                                     std::filesystem::perms::owner_write |
                                         std::filesystem::perms::group_write |
                                         std::filesystem::perms::others_write,
                                     std::filesystem::perm_options::remove, ec);
        QVERIFY(!ec);

        QVERIFY(!window.openProjectFile(filePath));
        QCOMPARE(window.lastErrorCode(), irrigation::core::ErrorCode::ReadOnlyFile);
        QVERIFY(!window.lastError().isEmpty());
    }

    void themeAssetsAndDialogsWork() {
        namespace st = irrigation::ui::style;
        st::initStyleResources();

        QApplication* app = qobject_cast<QApplication*>(QCoreApplication::instance());
        QVERIFY(app != nullptr);

        st::applyTheme(*app, st::ThemeMode::Light);
        QCOMPARE(st::currentTheme(), st::ThemeMode::Light);
        QVERIFY(!st::loadStyleSheet(st::ThemeMode::Light).isEmpty());

        st::applyTheme(*app, st::ThemeMode::Dark);
        QCOMPARE(st::currentTheme(), st::ThemeMode::Dark);
        QVERIFY(!st::loadStyleSheet(st::ThemeMode::Dark).isEmpty());

        const QIcon applicationIcon = st::appIcon();
        QVERIFY(!applicationIcon.isNull());
        QVERIFY(!applicationIcon.pixmap(16, 16).isNull());
        QVERIFY(!applicationIcon.pixmap(32, 32).isNull());
        QVERIFY(!applicationIcon.pixmap(64, 64).isNull());
        QVERIFY(!applicationIcon.pixmap(256, 256).isNull());
        QCOMPARE(st::registeredIconNames().size(), 141);

        const std::vector<st::IconId> allIcons = {
            st::IconId::FileNew,           st::IconId::FileOpen,
            st::IconId::FileSave,          st::IconId::FileSaveAs,
            st::IconId::FileExit,          st::IconId::SettingsUnits,
            st::IconId::ThemeLight,        st::IconId::ThemeDark,
            st::IconId::HelpAbout,         st::IconId::WaterSupply,
            st::IconId::Pipe,              st::IconId::ControlValve,
            st::IconId::OutletSprinkler,   st::IconId::Pump,
            st::IconId::HydraulicJunction, st::IconId::IrrigationArea,
            st::IconId::RunDesign,         st::IconId::FittingSelection,
            st::IconId::Reports,           st::IconId::Layers,
            st::IconId::ZoomAll,           st::IconId::Pan,
            st::IconId::CatalogEditor,     st::IconId::CurveFit,
            st::IconId::Undo,              st::IconId::Redo,
            st::IconId::Merge,             st::IconId::Copy,
            st::IconId::Paste,             st::IconId::SelectObject,
            st::IconId::DrawLine,          st::IconId::DrawPolyline,
            st::IconId::DrawRectangle,     st::IconId::DrawCircle,
            st::IconId::DrawArc,           st::IconId::DrawText,
            st::IconId::ZoomIn,            st::IconId::ZoomOut,
            st::IconId::ZoomWindow,        st::IconId::GridToggle,
            st::IconId::OrthoToggle,       st::IconId::DeleteItem,
            st::IconId::MoveItem,          st::IconId::MiscHydraulic,
            st::IconId::Sprayline,         st::IconId::Autohead,
            st::IconId::ElectricalWire,    st::IconId::WettedRadii,
            st::IconId::DrawContour,       st::IconId::DrawSpotHeight,
            st::IconId::ShowFlowLasso,     st::IconId::ConvertElevations,
            st::IconId::DesignParameters,  st::IconId::ClearConnectivityMarks,
            st::IconId::ViewErrors,        st::IconId::PressureLimits,
            st::IconId::ReportExport,      st::IconId::ReportPrint,
            st::IconId::PipeMatchingTable, st::IconId::ShowFittings,
            st::IconId::SupplierMultipliers, st::IconId::BomReport,
            st::IconId::CreateLabels,      st::IconId::PipeReductions,
            st::IconId::PlotLayout,        st::IconId::ExportPdf,
            st::IconId::ExportImage,       st::IconId::ImportVector,
            st::IconId::ExportVector,      st::IconId::ImportImage,
            st::IconId::ScaleImage,        st::IconId::RepairProject,
            st::IconId::Cut,               st::IconId::HelpTopics,
            st::IconId::ElectricalLight,   st::IconId::ElectricalController,
            st::IconId::MiscElectrical,    st::IconId::ElectricalJunction,
            st::IconId::Tape,              st::IconId::UpdateLabels,
            st::IconId::CreateSymbol,      st::IconId::ConnectOutlets,
            st::IconId::Redraw,            st::IconId::ZoomPrevious,
            st::IconId::ZoomSelected,      st::IconId::DynamicPan,
            st::IconId::GotoCoords,        st::IconId::BirdsEye,
            st::IconId::SelectWindow,      st::IconId::SelectCrossing,
            st::IconId::SelectLasso,       st::IconId::SelectLast,
            st::IconId::SelectAdjoining,   st::IconId::SelectConnected,
            st::IconId::SelectScreen,      st::IconId::SelectAll,
            st::IconId::InvertSelection,   st::IconId::ClearSelection,
            st::IconId::SelectionFilter,   st::IconId::ChangeItem,
            st::IconId::ChangeType,        st::IconId::DeleteType,
            st::IconId::MovePoint,         st::IconId::CopyLinear,
            st::IconId::CopyRadial,        st::IconId::CopyArray,
            st::IconId::CopyMultiple,      st::IconId::CopyMirror,
            st::IconId::CopyOffset,        st::IconId::RotateItem,
            st::IconId::ExplodeItem,       st::IconId::ResizeItem,
            st::IconId::BreakItem,         st::IconId::TrimItem,
            st::IconId::ExtendItem,        st::IconId::MoveToFront,
            st::IconId::MoveToBack,        st::IconId::DrawPoint,
            st::IconId::DrawDoubleLine,    st::IconId::DrawContinuousLine,
            st::IconId::DrawPolygon,       st::IconId::DrawEllipse,
            st::IconId::DrawCurve,         st::IconId::DrawSpline,
            st::IconId::DrawHatch,         st::IconId::DrawFill,
            st::IconId::DrawSymbol,        st::IconId::DrawDimension,
            st::IconId::LayerShow,         st::IconId::LayerPrint,
            st::IconId::LayerGroup,        st::IconId::SavedView,
            st::IconId::FindItem,          st::IconId::SqlQuery,
            st::IconId::WindowCascade,     st::IconId::WindowTile,
            st::IconId::CleanFields,       st::IconId::DeleteOrphanNozzles,
            st::IconId::AssemblyNew,       st::IconId::AssemblyEdit,
            st::IconId::NozzleEdit
        };

        for (const auto mode : {st::ThemeMode::Light, st::ThemeMode::Dark}) {
            for (const auto id : allIcons) {
                const QString resPath = st::iconResourcePath(id, mode);
                QVERIFY2(!resPath.isEmpty(), "Empty icon resource path");
                QVERIFY2(QFile::exists(resPath), qPrintable("Missing resource: " + resPath));
                const QIcon icon = st::loadIcon(id, mode);
                QVERIFY2(!icon.isNull(), qPrintable("Null icon for: " + resPath));
                QVERIFY2(!icon.pixmap(24, 24).isNull(),
                         qPrintable("Null 24x24 pixmap for: " + resPath));
            }
        }

        auto splash = st::createSplashScreen(st::ThemeMode::Light);
        QVERIFY(splash != nullptr);
        QVERIFY(!splash->pixmap().isNull());

        irrigation::ui::MainWindow window;
        window.setThemeMode(st::ThemeMode::Dark);
        QCOMPARE(window.themeMode(), st::ThemeMode::Dark);
        window.setThemeMode(st::ThemeMode::Light);
        QCOMPARE(window.themeMode(), st::ThemeMode::Light);

        auto about = st::createAboutDialog(&window, st::ThemeMode::Light);
        QVERIFY(about != nullptr);
        QVERIFY(about->windowTitle().contains("Dewdrop DripDraft"));
    }

    void catalogEditorAndCurveFitWorkflow() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString catPath = tempDir.filePath("reference.irrcat");

        irrigation::ui::MainWindow mainWindow;
        auto* editor = mainWindow.openCatalogEditor();
        QVERIFY(editor != nullptr);
        QCOMPARE(mainWindow.catalogEditorWindow(), editor);

        QVERIFY(editor->seedReferenceCatalog());
        QVERIFY(!editor->catalogSession().currentCatalog().pipes.empty());
        QVERIFY(editor->catalogSession().validate().isValid());
        QVERIFY(editor->catalogSession().canUndo());

        // Undo & Redo
        QVERIFY(editor->undoAction());
        QVERIFY(editor->catalogSession().currentCatalog().pipes.empty());
        QVERIFY(editor->catalogSession().canRedo());
        QVERIFY(editor->redoAction());
        QVERIFY(!editor->catalogSession().currentCatalog().pipes.empty());

        // SQLite .irrcat round-trip via CatalogEditorWindow
        QVERIFY(editor->saveCatalogCopyAs(catPath));
        QVERIFY(QFileInfo::exists(catPath));
        QVERIFY(editor->newCatalog());
        QVERIFY(editor->catalogSession().currentCatalog().pipes.empty());
        QVERIFY(editor->openCatalogFile(catPath));
        QVERIFY(!editor->catalogSession().currentCatalog().pipes.empty());

        // Programmatic CurveFit check (Q = 10 * H^0.5)
        irrigation::core::CurveFitResult fitRes;
        const std::vector<irrigation::core::DataPoint> pts = {
            {10.0, 10.0 * std::sqrt(10.0)},
            {20.0, 10.0 * std::sqrt(20.0)},
            {30.0, 10.0 * std::sqrt(30.0)},
            {40.0, 10.0 * std::sqrt(40.0)},
        };
        QVERIFY(editor->runCurveFit(irrigation::core::CurveFitKind::OutletFlow, pts, &fitRes));
        QVERIFY(std::abs(fitRes.coeffA - 10.0) < 1e-6);
        QVERIFY(std::abs(fitRes.coeffB - 0.5) < 1e-6);
        QVERIFY(fitRes.rSquared > 0.999999);

        // CurveFitDialog standalone check
        irrigation::ui::CurveFitDialog dlg(irrigation::core::createCurveFitter(), editor);
        dlg.setCurveKind(irrigation::core::CurveFitKind::OutletFlow);
        dlg.setDataPoints(pts);
        QVERIFY(dlg.calculateFit());
        QVERIFY(dlg.lastResult().has_value());
        QVERIFY(std::abs(dlg.lastResult()->coeffB - 0.5) < 1e-6);

        // Theme sync from MainWindow
        mainWindow.setThemeMode(irrigation::ui::style::ThemeMode::Dark);
        QCOMPARE(mainWindow.themeMode(), irrigation::ui::style::ThemeMode::Dark);
        mainWindow.setThemeMode(irrigation::ui::style::ThemeMode::Light);
        editor->close();
    }

    void planViewportCadDraftingAndPersistenceWorkflow() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString projPath = tempDir.filePath("m3_site_plan.irrproj");

        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        // Draw 2-Point Rectangle and resize to exact AT-02 Metric dimensions (3.5 m x 3.5 m)
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {10.0, 6.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rectId});
        QVERIFY(vp->resizeSelectedRectangle(3.5, 3.5, irrigation::core::Point2D{0.0, 0.0}));
        {
            const auto* ent = window.projectService().currentProject().findEntity(rectId);
            QVERIFY(ent != nullptr);
            const auto bounds = irrigation::core::computeEntityBounds(*ent);
            QVERIFY(std::abs(bounds.width() - 3.5) < 1e-6);
            QVERIFY(std::abs(bounds.height() - 3.5) < 1e-6);
        }

        // Direct keyboard entry places a SingleLine segment from (0,0) to (10,0)
        vp->setActiveTool(irrigation::ui::PlanTool::SingleLine);
        QVERIFY(vp->submitDirectEntry("0,0"));
        QVERIFY(vp->submitDirectEntry("10,<0"));
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{2});

        // Undo & Redo via MainWindow actions
        QVERIFY(window.undoAction() != nullptr && window.undoAction()->isEnabled());
        window.undoAction()->trigger();
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{1});
        QVERIFY(window.redoAction() != nullptr && window.redoAction()->isEnabled());
        window.redoAction()->trigger();
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{2});

        // Selection filter restricts to Rectangles
        irrigation::core::SelectionFilter filter;
        filter.geometricKind = irrigation::core::GeometricPrimitiveKind::Rectangle;
        window.applySelectionFilter(filter);
        QCOMPARE(vp->selectedEntityIds().size(), std::size_t{1});
        QCOMPARE(vp->selectedEntityIds().front(), rectId);

        // Grid, Ortho, Zoom controls
        vp->setGridEnabled(true);
        QVERIFY(vp->isGridEnabled());
        vp->setOrthoEnabled(true);
        QVERIFY(vp->isOrthoEnabled());
        vp->zoomAll();
        const auto viewAll = vp->currentViewBounds();
        QVERIFY(viewAll.valid);
        vp->zoomIn();
        vp->zoomPrevious();

        // Layer visibility toggle
        QVERIFY(window.toggleLayerVisibility("DRAWING", false));
        QVERIFY(window.toggleLayerVisibility("DRAWING", true));

        // Save and reload multi-layer site plan
        QVERIFY(window.saveProjectToFile(projPath));
        QVERIFY(window.newProjectAction(irrigation::core::UnitPreset::Metric));
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{0});
        QVERIFY(window.openProjectFile(projPath));
        QCOMPARE(window.projectService().sessionState().entityCount, std::size_t{2});
    }

    void hydraulicLayoutAt01AndAt03dInViewport() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        // Seed Reference Test Catalog into project via Undoable mutation
        auto catMgr = irrigation::core::createCatalogManager();
        const auto refCat = catMgr->createReferenceTestCatalog();
        auto& svc = const_cast<irrigation::core::IProjectService&>(window.projectService());
        QVERIFY(svc.applyMutation("Seed catalog", [&](irrigation::core::Project& p) {
            p.catalog = refCat;
            return irrigation::core::Status::success();
        }).ok());

        // AT-01 via PlanViewportWidget non-modal API
        irrigation::core::WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.name = "Water Supply No 1";
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 40.0 / 60.0;
        QVERIFY(vp->placeWaterSupply(ws));

        irrigation::core::PipeEntity pipeProto;
        pipeProto.computerSized = true;
        const auto pipeId = vp->placePipeSegment({0.0, 0.0}, {30.0, 0.0}, pipeProto);
        QVERIFY(pipeId != irrigation::core::kInvalidEntityId);

        irrigation::core::OutletEntity out;
        out.position = {30.0, 0.0};
        out.catalogOutletId = "OUT-LAWN-POPUP";
        out.linkedNozzleId = "NZ-16-9";
        out.targetPressureM = 21.0;
        out.arcDeg = 360.0;
        const auto outId = vp->placeOutlet(out);
        QVERIFY(outId != irrigation::core::kInvalidEntityId);

        irrigation::core::ControlValveEntity cv;
        cv.position = {15.0, 0.0};
        cv.catalogValveId = "VALVE-20";
        cv.downstreamPipeType = irrigation::core::ZonePipeType::Z;
        QVERIFY(vp->placeControlValve(cv));

        // Live flow updated automatically
        const auto live = vp->liveFlowSummary();
        QVERIFY(live.hasWaterSupply);
        QCOMPARE(live.connectedOutletCount, std::size_t{1});
        QVERIFY(live.connectedZoneFlowLs > 0.0);
        QVERIFY(!live.exceedsSupply);

        // Wetted Radii toggle
        vp->setShowWettedRadii(false);
        QVERIFY(!vp->showWettedRadii());
        vp->setShowWettedRadii(true);
        QVERIFY(vp->showWettedRadii());

        // AT-03d: deleting Control Valve joining Mainline & Zone pipes is blocked
        irrigation::core::EntityId cvId = irrigation::core::kInvalidEntityId;
        for (const auto& [id, ent] : window.projectService().currentProject().entities) {
            if (std::holds_alternative<irrigation::core::ControlValveEntity>(ent)) {
                cvId = id;
                break;
            }
        }
        QVERIFY(cvId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({cvId});
        QVERIFY(!vp->deleteSelectedEntities());
        QVERIFY(!vp->lastLayoutError().isEmpty());
    }

    void terrainAreasAndShowFlowInViewport() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        // Add tilted terrain spots defining Z = x + y
        irrigation::core::SpotHeightEntity s1; s1.position = {0.0, 0.0}; s1.heightM = 0.0;
        irrigation::core::SpotHeightEntity s2; s2.position = {10.0, 0.0}; s2.heightM = 10.0;
        irrigation::core::SpotHeightEntity s3; s3.position = {0.0, 10.0}; s3.heightM = 10.0;
        irrigation::core::SpotHeightEntity s4; s4.position = {10.0, 10.0}; s4.heightM = 20.0;
        QVERIFY(vp->addSpotHeight(s1) != irrigation::core::kInvalidEntityId);
        QVERIFY(vp->addSpotHeight(s2) != irrigation::core::kInvalidEntityId);
        QVERIFY(vp->addSpotHeight(s3) != irrigation::core::kInvalidEntityId);
        QVERIFY(vp->addSpotHeight(s4) != irrigation::core::kInvalidEntityId);

        irrigation::core::ContourEntity c;
        c.vertices = {{0.0, 5.0}, {10.0, 5.0}};
        c.heightM = 10.0;
        QVERIFY(vp->addContour(c) != irrigation::core::kInvalidEntityId);

        // Place an Irrigation Area and an outlet inside it
        irrigation::core::IrrigationAreaEntity area;
        area.name = "Turf M5";
        area.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}};
        area.requirementMode = irrigation::core::WaterRequirementMode::Depth;
        area.requiredWaterValue = 0.007;
        QVERIFY(vp->addIrrigationArea(area) != irrigation::core::kInvalidEntityId);

        irrigation::core::OutletEntity out;
        out.position = {5.0, 5.0};
        out.flowLh = 1500.0;
        out.radiusM = 3.5;
        QVERIFY(vp->placeOutlet(out) != irrigation::core::kInvalidEntityId);

        const auto flow = vp->evaluateShowFlowLasso({{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}});
        QCOMPARE(flow.outletCount, 1);
        QVERIFY(std::abs(flow.planAreaM2 - 100.0) < 1e-6);
        QVERIFY(std::abs(flow.meanPrecipitationRateMmh - 15.0) < 1e-6);

        const auto elevSummary = vp->interpolateElevations();
        QVERIFY(!elevSummary.isFlatProject);
    }

    void designWorkflowReportsAndMarkersInViewport() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        // Seed Reference Test Catalog
        auto catMgr = irrigation::core::createCatalogManager();
        const auto refCat = catMgr->createReferenceTestCatalog();
        auto& svc = const_cast<irrigation::core::IProjectService&>(window.projectService());
        QVERIFY(svc.applyMutation("Seed catalog", [&](irrigation::core::Project& p) {
            p.catalog = refCat;
            return irrigation::core::Status::success();
        }).ok());

        // Verify REF-VER-05 defaults (FQHelp Fig 5-117/5-119) before applying overrides
        auto params = window.projectService().currentProject().designParameters;
        QCOMPARE(params.maxZonePipeVelocityMs, 2.0);
        QCOMPARE(params.maxMainlinePipeVelocityMs, 1.5);
        QCOMPARE(params.maxVelocityIterations, 1000);
        QCOMPARE(params.mainlineAnalysisFactor, 0.001);
        params.maxZonePipeVelocityMs = 1.5;
        params.maxMainlinePipeVelocityMs = 1.5;
        params.maxVelocityIterations = 20;
        QVERIFY(window.applyDesignParameters(params));

        // Build AT-01 via PlanViewportWidget
        irrigation::core::WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.name = "Water Supply 1";
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 40.0 / 60.0;
        QVERIFY(vp->placeWaterSupply(ws));

        irrigation::core::PipeEntity pipeProto;
        pipeProto.computerSized = true;
        QVERIFY(vp->placePipeSegment({0.0, 0.0}, {30.0, 0.0}, pipeProto) !=
                irrigation::core::kInvalidEntityId);

        irrigation::core::OutletEntity out;
        out.position = {30.0, 0.0};
        out.catalogOutletId = "OUT-LAWN-POPUP";
        out.linkedNozzleId = "NZ-16-9";
        out.targetPressureM = 21.0;
        out.arcDeg = 360.0;
        QVERIFY(vp->placeOutlet(out) != irrigation::core::kInvalidEntityId);

        irrigation::core::ControlValveEntity cv;
        cv.position = {15.0, 0.0};
        cv.catalogValveId = "VALVE-20";
        cv.downstreamPipeType = irrigation::core::ZonePipeType::Z;
        cv.zoneName = "Zone no. 1";
        cv.runTime = {1, 0};
        QVERIFY(vp->placeControlValve(cv));

        // AT-03a: unconnected outlet triggers mark & abort when continueWithUnconnectedOutlets=false
        irrigation::core::OutletEntity orphan;
        orphan.position = {5.0, 5.0};
        orphan.catalogOutletId = "OUT-LAWN-POPUP";
        orphan.linkedNozzleId = "NZ-16-9";
        orphan.targetPressureM = 21.0;
        orphan.arcDeg = 360.0;
        const auto orphanId = vp->placeOutlet(orphan);
        QVERIFY(orphanId != irrigation::core::kInvalidEntityId);

        irrigation::core::DesignRunOptions abortOpts;
        abortOpts.continueWithUnconnectedOutlets = false;
        QVERIFY(!window.runHydraulicDesign(abortOpts));
        QVERIFY(window.lastDesignReport().has_value());
        QVERIFY(window.lastDesignReport()->abortedDueToUnconnectedOutlets);
        QVERIFY(!vp->connectivityMarks().empty());

        // Clear connectivity marks
        window.clearConnectivityMarks();
        QVERIFY(vp->connectivityMarks().empty());

        // Continue with unconnected outlet excluded
        irrigation::core::DesignRunOptions contOpts;
        contOpts.continueWithUnconnectedOutlets = true;
        QVERIFY(window.runHydraulicDesign(contOpts));
        QVERIFY(window.lastDesignReport().has_value());
        QVERIFY(window.lastDesignReport()->executed);
        QCOMPARE(window.lastDesignReport()->zones.size(), std::size_t{1});

        // Zone pressure limit markers (all, selected, clear)
        QVERIFY(window.showZonePressureLimitsAll() >= 2);
        QVERIFY(!vp->pressureLimitMarkers().empty());
        const auto cvId = window.lastDesignReport()->zones.front().controlValveId;
        vp->selectEntities({cvId});
        QVERIFY(window.showZonePressureLimitsSelected() >= 2);
        window.clearZonePressureLimits();
        QVERIFY(vp->pressureLimitMarkers().empty());

        // Generate all 4 reports and export DesignSummary to all 6 formats
        for (const auto kind : {irrigation::core::HydraulicReportKind::DesignSummary,
                                irrigation::core::HydraulicReportKind::SystemDuty,
                                irrigation::core::HydraulicReportKind::ZoneFlow,
                                irrigation::core::HydraulicReportKind::WaterRequirements}) {
            const auto rep = window.generateHydraulicReport(kind);
            QVERIFY(rep.has_value());
            QVERIFY(!rep->sections.empty());
        }

        const std::vector<std::pair<irrigation::core::ReportExportFormat, QString>> exports = {
            {irrigation::core::ReportExportFormat::Txt, "summary.txt"},
            {irrigation::core::ReportExportFormat::Html, "summary.htm"},
            {irrigation::core::ReportExportFormat::Rtf, "summary.rtf"},
            {irrigation::core::ReportExportFormat::Csv, "summary.csv"},
            {irrigation::core::ReportExportFormat::Tsv, "summary.tsv"},
            {irrigation::core::ReportExportFormat::Xml, "summary.xml"},
        };
        for (const auto& [fmt, fname] : exports) {
            const QString outPath = tempDir.filePath(fname);
            QVERIFY(window.exportHydraulicReport(
                irrigation::core::HydraulicReportKind::DesignSummary, fmt, outPath));
            QVERIFY(QFileInfo(outPath).size() > 0);
        }

        // Non-modal instantiation of all 5 Milestone 7 dialogs
        irrigation::ui::DesignParametersDialog dpDlg(
            window.projectService().currentProject().designParameters,
            window.projectService().currentProject().units, &window);
        QVERIFY(dpDlg.designParameters().maxVelocityIterations == 20);
        QCOMPARE(dpDlg.designParameters().maxZonePipeVelocityMs, 1.5);
        QCOMPARE(dpDlg.designParameters().maxMainlinePipeVelocityMs, 1.5);
        QCOMPARE(dpDlg.designParameters().mainlineAnalysisFactor, 0.001);

        irrigation::ui::ZoneRunTimesDialog rtDlg(
            {{cvId, QStringLiteral("Zone no. 1"), {1, 0}}}, &window);
        irrigation::core::RunTimeDuration parsed;
        QVERIFY(irrigation::ui::ZoneRunTimesDialog::parseRunTime(QStringLiteral("1:30"), parsed));
        QCOMPARE(parsed.hours, 1);
        QCOMPARE(parsed.minutes, 30);

        irrigation::ui::ViewErrorsDialog errDlg(
            window.lastDesignReport()->diagnostics,
            window.projectService().currentProject().units, false, {}, &window);
        QVERIFY(errDlg.visibleRowCount() >= 1);

        irrigation::ui::ReportSettingsDialog rsDlg(
            vp->pressureLimitMarkerSettings(),
            window.projectService().currentProject().units, &window);
        QCOMPARE(rsDlg.settings().targetLayer, vp->pressureLimitMarkerSettings().targetLayer);

        irrigation::ui::ReportViewerDialog rvDlg(
            window.projectService().currentProject(),
            *window.lastDesignReport(),
            irrigation::core::HydraulicReportKind::DesignSummary,
            nullptr, &window);
        QVERIFY(!rvDlg.currentHtml().isEmpty());
        rvDlg.setReportKind(irrigation::core::HydraulicReportKind::SystemDuty);
        QCOMPARE(rvDlg.reportKind(), irrigation::core::HydraulicReportKind::SystemDuty);
        QVERIFY(rvDlg.currentPlainText().contains(QStringLiteral("Zone no. 1")));
    }

    void fittingSelectionAndBomReportsInViewport() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        auto catMgr = irrigation::core::createCatalogManager();
        const auto refCat = catMgr->createReferenceTestCatalog();
        auto& svc = const_cast<irrigation::core::IProjectService&>(window.projectService());
        QVERIFY(svc.applyMutation("Seed catalog", [&](irrigation::core::Project& p) {
            p.catalog = refCat;
            return irrigation::core::Status::success();
        }).ok());

        // Minimal AT-01 layout
        irrigation::core::WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.name = "WS 1";
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 40.0 / 60.0;
        QVERIFY(vp->placeWaterSupply(ws));

        irrigation::core::PipeEntity pipeProto;
        pipeProto.computerSized = true;
        QVERIFY(vp->placePipeSegment({0.0, 0.0}, {30.0, 0.0}, pipeProto) !=
                irrigation::core::kInvalidEntityId);

        irrigation::core::OutletEntity out;
        out.position = {30.0, 0.0};
        out.catalogOutletId = "OUT-LAWN-POPUP";
        out.linkedNozzleId = "NZ-16-9";
        out.targetPressureM = 21.0;
        out.arcDeg = 360.0;
        const auto outId = vp->placeOutlet(out);
        QVERIFY(outId != irrigation::core::kInvalidEntityId);

        irrigation::core::ControlValveEntity cv;
        cv.position = {15.0, 0.0};
        cv.catalogValveId = "VALVE-20";
        cv.downstreamPipeType = irrigation::core::ZonePipeType::Z;
        cv.zoneName = "Zone no. 1";
        cv.runTime = {1, 0};
        QVERIFY(vp->placeControlValve(cv));

        // Run hydraulic design first (REQ-VAL-010 prerequisite)
        QVERIFY(window.runHydraulicDesign());

        // Run fitting selection
        QVERIFY(window.runFittingSelection());
        QVERIFY(window.lastFittingReport().has_value());
        QVERIFY(window.lastFittingReport()->executed);

        // Manual [Show Fittings] override
        irrigation::core::SelectedFittingRecord rec;
        rec.itemId = "CPL-PVC-20";
        rec.quantity = 2;
        rec.note = "manual test";
        QVERIFY(window.setEntityFittings(outId, {rec}));

        // Generate all 5 BOM reports
        for (const auto kind : {irrigation::core::BomReportKind::Bom,
                                irrigation::core::BomReportKind::ZoneMainlineBom,
                                irrigation::core::BomReportKind::BomBySupplier,
                                irrigation::core::BomReportKind::JunctionBom,
                                irrigation::core::BomReportKind::BomWithCosts}) {
            const auto bom = window.generateBomReport(kind);
            QVERIFY(bom.has_value());
            QVERIFY(!bom->report.sections.empty());
        }

        // Export BomWithCosts to all 6 formats
        const std::vector<std::pair<irrigation::core::ReportExportFormat, QString>> exports = {
            {irrigation::core::ReportExportFormat::Txt, "bom.txt"},
            {irrigation::core::ReportExportFormat::Html, "bom.htm"},
            {irrigation::core::ReportExportFormat::Rtf, "bom.rtf"},
            {irrigation::core::ReportExportFormat::Csv, "bom.csv"},
            {irrigation::core::ReportExportFormat::Tsv, "bom.tsv"},
            {irrigation::core::ReportExportFormat::Xml, "bom.xml"},
        };
        for (const auto& [fmt, fname] : exports) {
            const QString outPath = tempDir.filePath(fname);
            QVERIFY(window.exportBomReport(
                irrigation::core::BomReportKind::BomWithCosts, fmt, outPath));
            QVERIFY(QFileInfo(outPath).size() > 0);
        }

        // Non-modal instantiation of all 6 Milestone 8 dialogs
        irrigation::ui::ShowFittingsDialog sfDlg(
            outId, irrigation::core::EntityType::Outlet, {rec}, {}, &window);
        QCOMPARE(sfDlg.fittings().size(), std::size_t{1});

        irrigation::ui::BatchChangeFittingsDialog bcDlg({}, {rec}, &window);
        QCOMPARE(bcDlg.replacementFittings().size(), std::size_t{1});

        irrigation::ui::PipeFittingMatchDialog pfmDlg(
            window.projectService().currentProject().catalog.pipeFittingMatches,
            window.projectService().currentProject().units, &window);
        QVERIFY(!pfmDlg.entries().empty());

        irrigation::ui::SupplierMultipliersDialog smDlg(
            window.projectService().currentProject().catalog.supplierMultipliers, &window);
        QVERIFY(!smDlg.entries().empty());

        irrigation::core::CostingReportOptions costOpts;
        irrigation::ui::CostingReportOptionsDialog coDlg(costOpts, &window);
        QVERIFY(coDlg.options().expandUsageXAssemblies);

        irrigation::ui::BomReportViewerDialog brvDlg(
            window.projectService().currentProject(),
            irrigation::core::BomReportKind::Bom,
            costOpts,
            &(*window.lastFittingReport()),
            nullptr, nullptr, &window);
        QVERIFY(!brvDlg.currentHtml().isEmpty());
        brvDlg.setBomKind(irrigation::core::BomReportKind::BomWithCosts);
        QCOMPARE(brvDlg.bomKind(), irrigation::core::BomReportKind::BomWithCosts);
        QVERIFY(brvDlg.currentResult().has_value());
    }

    void labelingPlotLayoutAndPdfPngExportInViewport() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        auto catMgr = irrigation::core::createCatalogManager();
        const auto refCat = catMgr->createReferenceTestCatalog();
        auto& svc = const_cast<irrigation::core::IProjectService&>(window.projectService());
        QVERIFY(svc.applyMutation("Seed catalog", [&](irrigation::core::Project& p) {
            p.catalog = refCat;
            p.metadata.projectName = "M9 Turf Plan";
            p.metadata.designDetails.title = "Plot Export Test";
            p.metadata.client.name = "Client A";
            p.metadata.company.name = "Company B";
            return irrigation::core::Status::success();
        }).ok());

        // Minimal AT-01-like layout with a 25 mm -> 15 mm diameter transition for pipe reduction
        irrigation::core::WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.name = "WS 1";
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 2.0;
        QVERIFY(vp->placeWaterSupply(ws));

        irrigation::core::PipeEntity pipeProto;
        pipeProto.computerSized = false;
        pipeProto.catalogPipeId = "PIPE-PVC-M-25";
        QVERIFY(vp->placePipeSegment({0.0, 0.0}, {10.0, 0.0}, pipeProto) !=
                irrigation::core::kInvalidEntityId);

        irrigation::core::PipeEntity smallProto;
        smallProto.computerSized = false;
        smallProto.catalogPipeId = "PIPE-PVC-Z-15";
        QVERIFY(vp->placePipeSegment({10.0, 0.0}, {20.0, 0.0}, smallProto) !=
                irrigation::core::kInvalidEntityId);

        irrigation::core::OutletEntity out;
        out.position = {20.0, 0.0};
        out.catalogOutletId = "OUT-LAWN-POPUP";
        out.linkedNozzleId = "NZ-16-9";
        out.targetPressureM = 21.0;
        out.arcDeg = 360.0;
        QVERIFY(vp->placeOutlet(out) != irrigation::core::kInvalidEntityId);

        // Auto labels create & update
        const auto labelSettings = irrigation::core::LabelSettings::createDefaults();
        const auto created = window.createAutoLabels(labelSettings);
        QVERIFY(created.has_value());
        QVERIFY(created->labelsCreated > 0);
        const auto updated = window.updateAutoLabels(labelSettings);
        QVERIFY(updated.has_value());
        QVERIFY(updated->labelsUpdated > 0);

        // Pipe reductions
        const auto reds = window.createPipeReductions();
        QVERIFY(reds.has_value());
        QCOMPARE(reds->reductionsCreated, 1);

        // Plot layout
        auto plotEngine = irrigation::core::createPlotLayoutEngine();
        const auto tpl = plotEngine->createDefaultTemplate(
            irrigation::core::PaperSize::A3,
            irrigation::core::PageOrientation::Landscape);
        irrigation::core::PlotContext ctx;
        ctx.projectFileName = "m9_test.irrproj";
        ctx.printScaleDenominator = 100.0;
        ctx.currentDateIso = "2026-12-19";
        const auto layout = window.placePlotLayout(tpl, ctx, {-5.0, -5.0});
        QVERIFY(layout.has_value());
        QVERIFY(window.lastPlotLayout().has_value());
        QVERIFY(!layout->pipeLegendEntries.empty());

        // Export PDF and PNG at specified scale
        irrigation::core::PrintExportOptions exportOpts;
        exportOpts.paperSize = irrigation::core::PaperSize::A3;
        exportOpts.orientation = irrigation::core::PageOrientation::Landscape;
        exportOpts.fitToPage = false;
        exportOpts.printScaleDenominator = 100.0;
        exportOpts.dpi = 150;
        exportOpts.pdfTitle = "M9 Plan";
        exportOpts.watermarkText = "DRAFT";
        exportOpts.includeFileStamp = true;
        exportOpts.fileStampText = "m9_test.irrproj";

        const QString pdfPath = tempDir.filePath("at02_plan.pdf");
        QVERIFY(window.exportPdfFile(pdfPath, exportOpts));
        QFile pdfFile(pdfPath);
        QVERIFY(pdfFile.open(QIODevice::ReadOnly));
        const QByteArray pdfHead = pdfFile.read(16);
        QVERIFY(pdfFile.size() > 100);
        QVERIFY(pdfHead.startsWith("%PDF-"));
        pdfFile.close();

        const QString pngPath = tempDir.filePath("at02_plan.png");
        QVERIFY(window.exportImageFile(
            pngPath, irrigation::core::RasterImageFormat::Png, exportOpts));
        QFile pngFile(pngPath);
        QVERIFY(pngFile.open(QIODevice::ReadOnly));
        const QByteArray pngHead = pngFile.read(8);
        QVERIFY(pngFile.size() > 100);
        QCOMPARE(pngHead, QByteArray("\x89PNG\r\n\x1a\n", 8));
        pngFile.close();

        // Non-modal instantiation of all 4 Milestone 9 dialogs
        irrigation::ui::LabelSettingsDialog lsDlg(
            labelSettings, window.projectService().currentProject().units, &window);
        QVERIFY(!lsDlg.labelSettings().rules.empty());

        irrigation::ui::PlotTemplateEditorDialog pteDlg(tpl, &window);
        QCOMPARE(pteDlg.plotTemplate().paperSize, irrigation::core::PaperSize::A3);

        irrigation::ui::PlotLayoutDialog plDlg(
            tpl, vp->currentViewBounds(), window.projectService().currentProject().units,
            {0.0, 0.0}, 100.0, &window);
        QVERIFY(plDlg.printScaleDenominator() > 0.0);

        irrigation::ui::PrintExportDialog peDlg(
            irrigation::ui::PrintExportDialog::Mode::ExportPdf,
            exportOpts, irrigation::core::RasterImageFormat::Png, &window);
        QCOMPARE(peDlg.options().dpi, 150);
    }

    void importExportRasterScaleRepairAndCompressInViewport() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);

        // Create a real tiny 4x4 PNG image on disk
        const QString imgPath = tempDir.filePath("site_plan.png");
        QImage img(4, 4, QImage::Format_ARGB32);
        img.fill(Qt::darkGreen);
        QVERIFY(img.save(imgPath, "PNG"));

        // Save empty project first so relative path import works
        const QString projPath = tempDir.filePath("m10_project.irrproj");
        QVERIFY(window.saveProjectToFile(projPath));

        // Add geometry line & export/re-import DXF
        vp->commitRectangle2Point({0.0, 0.0}, {10.0, 5.0});
        const QString dxfPath = tempDir.filePath("site.dxf");
        irrigation::core::VectorExportOptions expOpts;
        expOpts.format = irrigation::core::VectorFileFormat::Dxf;
        expOpts.targetUnit = irrigation::core::LengthUnit::Meter;
        QVERIFY(window.exportVectorFile(dxfPath, expOpts));
        QVERIFY(QFileInfo(dxfPath).size() > 0);

        irrigation::core::ImportExportSettings impOpts;
        impOpts.sourceUnit = irrigation::core::LengthUnit::Meter;
        const auto impRes = window.importVectorFile(dxfPath, impOpts);
        QVERIFY(impRes.has_value());
        QVERIFY(impRes->entitiesImported >= 1);

        // Import referenced external PNG (DEC-13: embedded == false)
        irrigation::core::RasterImportOptions rOpts;
        rOpts.origin = {0.0, 0.0};
        rOpts.widthM = 10.0;
        rOpts.heightM = 10.0;
        rOpts.relativePath = true;
        rOpts.projectFilePath = std::filesystem::path(projPath.toStdWString());
        const auto imgId = window.importRasterImage(imgPath, rOpts);
        QVERIFY(imgId != irrigation::core::kInvalidEntityId);

        // Verify 2-point calibration within +/-0.01%
        const auto scaleRes =
            window.scaleRasterImageByTwoPoints(imgId, {0.0, 0.0}, {4.0, 0.0}, 20.0);
        QVERIFY(scaleRes.has_value());
        QVERIFY(std::abs(scaleRes->newWidthM - 50.0) <= 0.005);
        QVERIFY(std::abs(scaleRes->newHeightM - 50.0) <= 0.005);

        // Repair in-memory & compress UIDs
        auto& svc = const_cast<irrigation::core::IProjectService&>(window.projectService());
        QVERIFY(svc.applyMutation("Inject orphan junction", [](irrigation::core::Project& p) {
            irrigation::core::HydraulicJunctionEntity orphan;
            orphan.base.layer = irrigation::core::defaultLayerForEntityType(
                irrigation::core::EntityType::HydraulicJunction);
            orphan.position = {99.0, 99.0};
            orphan.permanent = false;
            p.addEntity(orphan);
            return irrigation::core::Status::success();
        }).ok());

        const auto repRes = window.repairCurrentProject();
        QVERIFY(repRes.has_value());
        QVERIFY(repRes->orphanJunctionsRemoved >= 1);

        QVERIFY(window.saveCurrentProject());
        const auto diskRep = window.repairProjectFileOnDisk(projPath);
        QVERIFY(diskRep.has_value());

        const auto compRes = window.compressCurrentProject();
        QVERIFY(compRes.has_value());
        QVERIFY(compRes->entitiesCompacted >= 1);

        // Non-modal instantiation of all 4 Milestone 10 dialogs
        irrigation::ui::ImportExportSettingsDialog ieDlg(impOpts, &window);
        QCOMPARE(ieDlg.settings().sourceUnit, irrigation::core::LengthUnit::Meter);

        irrigation::ui::ScaleImageDialog siDlg(
            window.projectService().currentProject().units, {0.0, 0.0}, {10.0, 0.0}, &window);
        QVERIFY(siDlg.currentDistanceM() > 0.0);

        irrigation::ui::RepairSummaryDialog rsDlg(
            *repRes, window.projectService().currentProject().units, &window);
        QVERIFY(!rsDlg.formattedSummaryText().isEmpty());

        irrigation::ui::UserToolsDialog utDlg({}, &window);
        QVERIFY(utDlg.tools().empty());
    }
};

QTEST_MAIN(TestUiShell)
#include "test_ui_shell.moc"
