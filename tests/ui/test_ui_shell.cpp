#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <vector>

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QSplashScreen>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QtTest>

#include "catalog_editor_window.hpp"
#include "curve_fit_dialog.hpp"
#include "design_dialogs.hpp"
#include "fittings_bom_dialogs.hpp"
#include "import_repair_dialogs.hpp"
#include "plot_dialogs.hpp"
#include "drawing_dialogs.hpp"
#include "layer_manager_dialog.hpp"
#include "settings_sheet_dialog.hpp"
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

// Answers modal dialogs (QMessageBox / QDialog::exec) opened by the code under
// test. The handler returns true once it has dealt with the widget.
class ModalResponder : public QObject {
public:
    explicit ModalResponder(std::function<bool(QWidget*)> handler)
        : handler_(std::move(handler)) {
        connect(&timer_, &QTimer::timeout, this, [this]() {
            if (QWidget* w = QApplication::activeModalWidget()) {
                if (w != last_ && handler_(w)) {
                    last_ = w;
                    ++handled;
                }
            } else {
                last_ = nullptr;
            }
        });
        timer_.start(10);
    }
    int handled = 0;

private:
    std::function<bool(QWidget*)> handler_;
    QTimer timer_;
    QWidget* last_ = nullptr;
};

bool clickMessageBoxButton(QWidget* w, QMessageBox::StandardButton which) {
    auto* box = qobject_cast<QMessageBox*>(w);
    if (!box || !box->button(which)) {
        return false;
    }
    box->button(which)->click();
    return true;
}

// Restores a QSettings key the test may overwrite (tests share the real
// application settings store).
struct SettingsKeyRestorer {
    QString key;
    QVariant value;
    bool existed = false;
    explicit SettingsKeyRestorer(QString k) : key(std::move(k)) {
        QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        existed = s.contains(key);
        value = s.value(key);
    }
    ~SettingsKeyRestorer() {
        QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        if (existed) {
            s.setValue(key, value);
        } else {
            s.remove(key);
        }
    }
};

// Project service that throws from open / save (simulates a core bug,
// std::bad_alloc or a filesystem exception).
class ThrowingProjectService : public irrigation::core::IProjectService {
public:
    ThrowingProjectService() : inner_(irrigation::core::createProjectService()) {}
    bool throwOnValidate = false;

    irrigation::core::Status newProject(irrigation::core::UnitPreset p,
                                        irrigation::core::DesignSize s) override {
        return inner_->newProject(p, s);
    }
    irrigation::core::Status openProject(const std::filesystem::path&,
                                         const irrigation::core::LoadOptions&) override {
        throw std::runtime_error("simulated open failure");
    }
    irrigation::core::Status saveProject(const irrigation::core::SaveOptions&) override {
        throw std::runtime_error("simulated save failure");
    }
    irrigation::core::Status saveProjectAs(const std::filesystem::path&,
                                           const irrigation::core::SaveOptions&) override {
        throw std::filesystem::filesystem_error(
            "simulated save failure", std::make_error_code(std::errc::io_error));
    }
    irrigation::core::Status setUnitPreset(irrigation::core::UnitPreset p) override {
        return inner_->setUnitPreset(p);
    }
    irrigation::core::ValidationReport validateCurrentProject() const override {
        if (throwOnValidate) {
            throw std::runtime_error("simulated validate failure");
        }
        return inner_->validateCurrentProject();
    }
    irrigation::core::Result<irrigation::core::BackupResult> triggerAutoBackup() const override {
        return inner_->triggerAutoBackup();
    }
    const irrigation::core::Project& currentProject() const override {
        return inner_->currentProject();
    }
    irrigation::core::ProjectSessionState sessionState() const override {
        return inner_->sessionState();
    }
    void markDirty() override { inner_->markDirty(); }
    irrigation::core::Status applyMutation(
        const std::string& label,
        const std::function<irrigation::core::Status(irrigation::core::Project&)>& m) override {
        return inner_->applyMutation(label, m);
    }
    bool canUndo() const override { return inner_->canUndo(); }
    bool canRedo() const override { return inner_->canRedo(); }
    irrigation::core::Status undo() override { return inner_->undo(); }
    irrigation::core::Status redo() override { return inner_->redo(); }
    irrigation::core::Status undelete() override { return inner_->undelete(); }
    std::string undoLabel() const override { return inner_->undoLabel(); }
    std::string redoLabel() const override { return inner_->redoLabel(); }

private:
    std::unique_ptr<irrigation::core::IProjectService> inner_;
};

irrigation::core::IProjectService& mutableService(irrigation::ui::MainWindow& w) {
    return const_cast<irrigation::core::IProjectService&>(w.projectService());
}

bool writeSolidPng(const QString& path, const QColor& color) {
    QImage img(32, 32, QImage::Format_ARGB32);
    img.fill(color);
    return img.save(path, "PNG");
}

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

    // ---------------------------------------------------------------------
    // WP8 data-loss / safety regressions
    // ---------------------------------------------------------------------

    void saveDoesNotLeaveHiddenUndoEntry() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        irrigation::ui::MainWindow window;
        QVERIFY(!window.projectService().canUndo());
        QVERIFY(window.saveProjectToFile(tempDir.filePath(QStringLiteral("hidden_undo.irrproj"))));
        QVERIFY(!window.projectService().sessionState().dirty);
        // Saving must not push an "Update Persisted UI Settings" step.
        QVERIFY2(!window.projectService().canUndo(),
                 window.projectService().undoLabel().c_str());
    }

    void perProjectSettingsChangeMarksDirtyAndIsUndoable() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString path = tempDir.filePath(QStringLiteral("settings_dirty.irrproj"));
        irrigation::ui::MainWindow window;
        QVERIFY(window.saveProjectToFile(path));
        QVERIFY(!window.projectService().sessionState().dirty);

        const bool originalCombine = window.labelSettings().combinePipeLabels;
        irrigation::core::LabelSettings ls = window.labelSettings();
        ls.combinePipeLabels = !originalCombine;
        window.setLabelSettings(ls);
        QVERIFY(window.projectService().sessionState().dirty);
        QCOMPARE(QString::fromStdString(window.projectService().undoLabel()),
                 QStringLiteral("Change Label Settings"));

        // Undo restores the in-memory settings and the clean state.
        window.undoAction()->trigger();
        QCOMPARE(window.labelSettings().combinePipeLabels, originalCombine);
        QVERIFY(!window.projectService().sessionState().dirty);
        window.redoAction()->trigger();
        QCOMPARE(window.labelSettings().combinePipeLabels, !originalCombine);

        // Each per-project setting marks the project dirty.
        QVERIFY(window.saveCurrentProject());
        QVERIFY(!window.projectService().sessionState().dirty);
        auto co = window.costingReportOptions();
        co.includePumps = !co.includePumps;
        window.setCostingReportOptions(co);
        QVERIFY(window.projectService().sessionState().dirty);
        QVERIFY(window.saveCurrentProject());
        auto ie = window.importExportSettings();
        ie.defaultLayer = "WP8_LAYER";
        window.setImportExportSettings(ie);
        QVERIFY(window.projectService().sessionState().dirty);
        QVERIFY(window.saveCurrentProject());
        QVERIFY(!window.projectService().sessionState().dirty);

        irrigation::ui::MainWindow reader;
        QVERIFY(reader.openProjectFile(path));
        QCOMPARE(reader.labelSettings().combinePipeLabels, !originalCombine);
        QCOMPARE(QString::fromStdString(reader.importExportSettings().defaultLayer),
                 QStringLiteral("WP8_LAYER"));
        QVERIFY(!reader.projectService().sessionState().dirty);
        QVERIFY(!reader.projectService().canUndo());
    }

    void closeAsksDirtyCatalogEditorFirst() {
        irrigation::ui::MainWindow window;
        window.show();
        auto* editor = window.openCatalogEditor();
        QVERIFY(editor != nullptr);
        QVERIFY(editor->seedReferenceCatalog());
        QVERIFY(editor->catalogSession().isDirty());

        {
            ModalResponder cancel([](QWidget* w) {
                return clickMessageBoxButton(w, QMessageBox::Cancel);
            });
            QVERIFY(!window.close());
            QCOMPARE(cancel.handled, 1);
            QVERIFY(window.isVisible());
            QVERIFY(editor->isVisible());
        }
        {
            ModalResponder discard([](QWidget* w) {
                return clickMessageBoxButton(w, QMessageBox::Discard);
            });
            QVERIFY(window.close());
            QCOMPARE(discard.handled, 1);
        }
    }

    void newAndOpenResetViewportState() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString path = tempDir.filePath(QStringLiteral("reset_state.irrproj"));
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(window.saveProjectToFile(path));

        auto armViewport = [&]() {
            const auto rect = vp->commitRectangle2Point({0.0, 0.0}, {2.0, 2.0});
            QVERIFY(rect != irrigation::core::kInvalidEntityId);
            vp->selectEntities({rect});
            vp->setActiveTool(irrigation::ui::PlanTool::Polyline);
            QVERIFY(vp->submitDirectEntry(QStringLiteral("5,5")));
            QVERIFY(vp->submitDirectEntry(QStringLiteral("8,5")));
            vp->setConnectivityMarks({{1.0, 1.0}});
        };
        auto verifyReset = [&]() {
            QCOMPARE(vp->activeTool(), irrigation::ui::PlanTool::Select);
            QVERIFY(vp->selectedEntityIds().empty());
            QVERIFY(vp->connectivityMarks().empty());
            // A pending draft must not be committed into the new project.
            const auto before = window.projectService().currentProject().entities.size();
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(vp, &enter);
            QCOMPARE(window.projectService().currentProject().entities.size(), before);
        };

        armViewport();
        QVERIFY(window.newProjectAction());
        verifyReset();

        armViewport();
        QVERIFY(window.openProjectFile(path));
        verifyReset();
    }

    void placeTapeValidatesPrototype() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        const auto rect = vp->commitRectangle2Point({0.0, 0.0}, {2.0, 2.0});
        QVERIFY(rect != irrigation::core::kInvalidEntityId);

        irrigation::core::TapeEntity tape;
        tape.vertices = {{0.0, 10.0}, {10.0, 10.0}};
        tape.catalogTapeId = "NOT-IN-CATALOG";
        QCOMPARE(vp->placeTape(tape), irrigation::core::kInvalidEntityId);

        // A stale uid in the prototype must never overwrite an existing entity.
        tape.catalogTapeId.clear();
        tape.base.uid = rect;
        tape.startNodeId = 999999;  // node of another project
        const auto id = vp->placeTape(tape);
        QVERIFY(id != irrigation::core::kInvalidEntityId);
        QVERIFY(id != rect);
        const auto& proj = window.projectService().currentProject();
        QVERIFY(std::holds_alternative<irrigation::core::GeometricPrimitiveEntity>(
            *proj.findEntity(rect)));
        const auto* placed = std::get_if<irrigation::core::TapeEntity>(proj.findEntity(id));
        QVERIFY(placed != nullptr);
        QCOMPARE(placed->startNodeId, irrigation::core::kInvalidEntityId);
    }

    void exceptionsFromCoreBecomeErrors() {
        irrigation::ui::MainWindow window(std::make_unique<ThrowingProjectService>());
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QVERIFY(!window.openProjectFile(tempDir.filePath(QStringLiteral("x.irrproj"))));
        QVERIFY2(window.lastError().contains(QStringLiteral("simulated open failure")),
                 qPrintable(window.lastError()));
        QVERIFY(!window.saveProjectToFile(tempDir.filePath(QStringLiteral("y.irrproj"))));
        QVERIFY2(window.lastError().contains(QStringLiteral("simulated save failure")),
                 qPrintable(window.lastError()));

        // A throwing mutator (from any widget) is rolled back, not fatal.
        auto* vp = window.planViewport();
        QVERIFY(vp->commitRectangle2Point({0.0, 0.0}, {1.0, 1.0}) !=
                irrigation::core::kInvalidEntityId);
        const irrigation::core::Project before = window.projectService().currentProject();
        const auto undoBefore = window.projectService().undoLabel();
        const auto st = mutableService(window).applyMutation(
            "Explode", [](irrigation::core::Project& p) -> irrigation::core::Status {
                p.entities.clear();
                throw std::runtime_error("boom");
            });
        QVERIFY(!st.ok());
        QVERIFY(QString::fromStdString(st.message).contains(QStringLiteral("boom")));
        QVERIFY(window.projectService().currentProject() == before);
        QCOMPARE(window.projectService().undoLabel(), undoBefore);
    }

    void openRecentAsksToSaveFirst() {
        SettingsKeyRestorer restore(QStringLiteral("RecentFiles"));
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString other = tempDir.filePath(QStringLiteral("recent_other.irrproj"));
        {
            irrigation::ui::MainWindow writer;
            QVERIFY(writer.saveProjectToFile(other));
        }
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp->commitRectangle2Point({0.0, 0.0}, {1.0, 1.0}) !=
                irrigation::core::kInvalidEntityId);
        QVERIFY(window.projectService().sessionState().dirty);

        {
            ModalResponder cancel([](QWidget* w) {
                return clickMessageBoxButton(w, QMessageBox::Cancel);
            });
            QVERIFY(!window.openRecentProject(other));
            QCOMPARE(cancel.handled, 1);
            QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{1});
        }
        {
            ModalResponder discard([](QWidget* w) {
                return clickMessageBoxButton(w, QMessageBox::Discard);
            });
            QVERIFY(window.openRecentProject(other));
            QVERIFY(window.projectService().currentProject().entities.empty());
        }
        // Successful opens are recorded, most recent first.
        const QStringList recent = irrigation::ui::MainWindow::recentFiles();
        QVERIFY(!recent.isEmpty());
        QCOMPARE(QFileInfo(recent.front()).fileName(), QStringLiteral("recent_other.irrproj"));
    }

    void settingsSheetMergesLayersAndRenamesThroughCore() {
        const QStringList uiKeys = {
            QStringLiteral("fullCrosshairs"), QStringLiteral("showSnapAperture"),
            QStringLiteral("showSnapPreview"), QStringLiteral("showScrollBars"),
            QStringLiteral("multiselect"), QStringLiteral("zoomFactor"),
            QStringLiteral("hydraulicObjectInfo"), QStringLiteral("debugObjectInfo")};
        std::vector<std::unique_ptr<SettingsKeyRestorer>> restorers;
        for (const auto& k : uiKeys) {
            restorers.push_back(std::make_unique<SettingsKeyRestorer>(
                QStringLiteral("SettingsSheetUiDefaults/") + k));
        }

        irrigation::ui::MainWindow window;
        auto& svc = mutableService(window);
        QVERIFY(svc.applyMutation("Add layer", [](irrigation::core::Project& p) {
            irrigation::core::Layer l;
            l.name = "USER_A";
            l.lineWidth = 0.25;
            l.color = {10, 20, 30, 128};
            l.unknown.extraJson = R"({"vendorKey":"keep"})";
            p.layers.push_back(l);
            return irrigation::core::Status::success();
        }).ok());
        auto* vp = window.planViewport();
        const auto rect = vp->commitRectangle2Point({0.0, 0.0}, {1.0, 1.0});
        QVERIFY(svc.applyMutation("Move to layer", [rect](irrigation::core::Project& p) {
            irrigation::core::getEntityBaseMutable(*p.findEntityMutable(rect)).layer = "USER_A";
            return irrigation::core::Status::success();
        }).ok());

        bool edited = false;
        ModalResponder respond([&](QWidget* w) {
            auto* dlg = qobject_cast<irrigation::ui::SettingsSheetDialog*>(w);
            if (!dlg) return false;
            auto* table = dlg->findChild<QTableWidget*>(QStringLiteral("settingsLayersTable"));
            if (table) {
                for (int r = 0; r < table->rowCount(); ++r) {
                    if (table->item(r, 0) && table->item(r, 0)->text() == QStringLiteral("USER_A")) {
                        table->item(r, 0)->setText(QStringLiteral("USER_B"));
                        edited = true;
                    }
                }
            }
            auto* ok = dlg->findChild<QPushButton*>(QStringLiteral("settingsOkButton"));
            if (!ok) return false;
            ok->click();
            return true;
        });
        auto* act = window.findChild<QAction*>(QStringLiteral("actionSettingsClient"));
        QVERIFY(act != nullptr);
        act->trigger();
        QVERIFY(edited);

        const auto& proj = window.projectService().currentProject();
        const irrigation::core::Layer* layerB = nullptr;
        for (const auto& l : proj.layers) {
            QVERIFY(l.name != "USER_A");
            if (l.name == "USER_B") layerB = &l;
        }
        QVERIFY(layerB != nullptr);
        QCOMPARE(layerB->lineWidth, 0.25);
        QCOMPARE(int(layerB->color.a), 128);
        QCOMPARE(layerB->unknown.extraJson, std::string(R"({"vendorKey":"keep"})"));
        QCOMPARE(irrigation::core::getEntityBase(*proj.findEntity(rect)).layer,
                 std::string("USER_B"));

        // UI preferences are written where the Settings sheet reads them.
        QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        QVERIFY(s.contains(QStringLiteral("SettingsSheetUiDefaults/zoomFactor")));
    }

    void radialCopyRotatesAboutSelectionCentre() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        const auto rect = vp->commitRectangle2Point({9.0, -1.0}, {11.0, 1.0});
        QVERIFY(rect != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rect});

        std::optional<irrigation::core::Point2D> dialogCentre;
        ModalResponder respond([&](QWidget* w) {
            if (auto* dlg = qobject_cast<irrigation::ui::RadialCopyDialog*>(w)) {
                dialogCentre = dlg->center();
                dlg->accept();
                return true;
            }
            return false;
        });
        window.findChild<QAction*>(QStringLiteral("actionModifyCopyRadial"))->trigger();
        QCOMPARE(respond.handled, 1);
        QVERIFY(dialogCentre.has_value());
        QVERIFY(std::abs(dialogCentre->x - 10.0) < 1e-9 && std::abs(dialogCentre->y) < 1e-9);

        // Every copy is a rotation of the square about (10,0): its centre stays there.
        const auto& proj = window.projectService().currentProject();
        QVERIFY(proj.entities.size() > 1);
        for (const auto& [id, ent] : proj.entities) {
            const auto b = irrigation::ui::PlanViewportWidget::entityWorldBounds(proj, ent);
            QVERIFY(b.valid);
            QVERIFY2(std::abs(b.center().x - 10.0) < 1e-6 && std::abs(b.center().y) < 1e-6,
                     qPrintable(QStringLiteral("copy %1 centre %2,%3")
                                    .arg(static_cast<qulonglong>(id))
                                    .arg(b.center().x)
                                    .arg(b.center().y)));
        }
    }

    void hydraulicResultsInvalidatedByNetworkEdits() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"))->trigger();

        irrigation::core::WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 1.0;
        QVERIFY(vp->placeWaterSupply(ws));
        irrigation::core::PipeEntity pipeProto;
        pipeProto.computerSized = true;
        QVERIFY(vp->placePipeSegment({0.0, 0.0}, {20.0, 0.0}, pipeProto) !=
                irrigation::core::kInvalidEntityId);
        irrigation::core::OutletEntity out;
        out.position = {20.0, 0.0};
        out.catalogOutletId = "OUT-LAWN-POPUP";
        out.linkedNozzleId = "NZ-16-9";
        out.targetPressureM = 21.0;
        out.arcDeg = 360.0;
        QVERIFY(vp->placeOutlet(out) != irrigation::core::kInvalidEntityId);
        irrigation::core::ControlValveEntity cv;
        cv.position = {10.0, 0.0};
        cv.catalogValveId = "VLV-20-EL";
        cv.downstreamPipeType = irrigation::core::ZonePipeType::Z;
        cv.zoneName = "Zone 1";
        cv.runTime = {1, 0};
        QVERIFY(vp->placeControlValve(cv));

        QVERIFY(window.runHydraulicDesign({}));
        QVERIFY(window.lastDesignReport().has_value());

        // Non-hydraulic edits keep the results.
        QVERIFY(vp->commitRectangle2Point({50.0, 50.0}, {52.0, 52.0}) !=
                irrigation::core::kInvalidEntityId);
        auto ls = window.labelSettings();
        ls.moveToleranceM += 1.0;
        window.setLabelSettings(ls);
        QVERIFY(window.lastDesignReport().has_value());

        // Editing the network makes them stale.
        irrigation::core::OutletEntity out2 = out;
        out2.position = {20.0, 5.0};
        QVERIFY(vp->placeOutlet(out2) != irrigation::core::kInvalidEntityId);
        QVERIFY(!window.lastDesignReport().has_value());
        QVERIFY(vp->zeroFlowPipeIds().empty());
    }

    void rasterOutsideProjectFolderIsNotLoaded() {
        QTemporaryDir projectDir;
        QTemporaryDir otherDir;
        QVERIFY(projectDir.isValid() && otherDir.isValid());
        const QString insidePng = projectDir.filePath(QStringLiteral("inside.png"));
        const QString outsidePng = otherDir.filePath(QStringLiteral("outside.png"));
        QVERIFY(writeSolidPng(insidePng, Qt::blue));
        QVERIFY(writeSolidPng(outsidePng, Qt::red));

        irrigation::ui::MainWindow window;
        QVERIFY(window.saveProjectToFile(projectDir.filePath(QStringLiteral("raster.irrproj"))));
        // TEST-NET-1 address: never contacted because the path stays untrusted.
        const QString unc = QStringLiteral("\\\\192.0.2.1\\share\\leak.png");
        QVERIFY(mutableService(window).applyMutation("Add rasters", [&](irrigation::core::Project& p) {
            auto add = [&](const QString& path, irrigation::core::Point2D origin, double rot) {
                irrigation::core::RasterImageEntity r;
                r.filePath = path.toUtf8().toStdString();
                r.origin = origin;
                r.widthM = 10.0;
                r.heightM = 4.0;
                r.rotationDeg = rot;
                p.addEntity(r);
            };
            add(outsidePng, {0.0, 0.0}, 0.0);
            add(unc, {0.0, 20.0}, 0.0);
            // Inside the project folder, rotated 90 deg about its origin as
            // core does: footprint x in [36,40], y in [0,10].
            add(insidePng, {40.0, 0.0}, 90.0);
            return irrigation::core::Status::success();
        }).ok());

        auto* vp = window.planViewport();
        const QStringList untrusted = vp->untrustedRasterPaths();
        QCOMPARE(untrusted.size(), 2);
        QVERIFY(untrusted.contains(QDir::cleanPath(outsidePng)));
        QVERIFY(std::any_of(untrusted.begin(), untrusted.end(), [](const QString& p) {
            return p.startsWith(QStringLiteral("//192.0.2.1/"));
        }));
        QVERIFY(vp->isRasterPathTrusted(QDir::cleanPath(insidePng)));

        window.resize(900, 700);
        window.show();
        vp->setGridEnabled(false);
        irrigation::core::BoundingBox2D view;
        view.expand(irrigation::core::Point2D{-5.0, -5.0});
        view.expand(irrigation::core::Point2D{45.0, 30.0});
        vp->zoomToBounds(view, 0.0);
        QApplication::processEvents();

        auto colourAt = [&](irrigation::core::Point2D world) {
            const QImage img = vp->grab().toImage();
            const QPointF px = vp->worldToScreen(world);
            return img.pixelColor(static_cast<int>(px.x()), static_cast<int>(px.y()));
        };
        QVERIFY(colourAt({5.0, 2.5}) != QColor(Qt::red));
        // Rotated about its origin: the image covers (38, 5).
        QCOMPARE(colourAt({38.0, 5.0}), QColor(Qt::blue));

        vp->approveRasterPaths({outsidePng});
        QCOMPARE(colourAt({5.0, 2.5}), QColor(Qt::red));
        QVERIFY(!vp->untrustedRasterPaths().contains(QDir::cleanPath(outsidePng)));

        // A new project forgets approvals.
        QVERIFY(window.newProjectAction());
        QVERIFY(!vp->isRasterPathTrusted(QDir::cleanPath(outsidePng)));
    }

    void saveAsToAnotherFolderKeepsRastersVisible() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir rootDir(root.path());
        QVERIFY(rootDir.mkpath(QStringLiteral("a")));
        QVERIFY(rootDir.mkpath(QStringLiteral("b")));
        QVERIFY(rootDir.mkpath(QStringLiteral("c")));
        const QString dirA = rootDir.filePath(QStringLiteral("a"));
        const QString dirB = rootDir.filePath(QStringLiteral("b"));
        const QString dirC = rootDir.filePath(QStringLiteral("c"));
        const QString besideA = QDir(dirA).filePath(QStringLiteral("site.png"));
        const QString elsewhere = QDir(dirC).filePath(QStringLiteral("other.png"));
        QVERIFY(writeSolidPng(besideA, Qt::blue));
        QVERIFY(writeSolidPng(elsewhere, Qt::green));

        irrigation::ui::MainWindow window;
        QVERIFY(window.saveProjectToFile(QDir(dirA).filePath(QStringLiteral("p.irrproj"))));
        QVERIFY(mutableService(window).applyMutation("Add rasters", [&](irrigation::core::Project& p) {
            for (const QString& path : {besideA, elsewhere}) {
                irrigation::core::RasterImageEntity r;
                r.filePath = path.toUtf8().toStdString();
                r.widthM = 10.0;
                r.heightM = 10.0;
                p.addEntity(r);
            }
            return irrigation::core::Status::success();
        }).ok());
        auto* vp = window.planViewport();
        QVERIFY(vp->isRasterPathTrusted(QDir::cleanPath(besideA)));
        QCOMPARE(vp->untrustedRasterPaths(), QStringList{QDir::cleanPath(elsewhere)});

        // Save As into another folder: the image that was visible (next to
        // the old project) stays visible; the never-approved one stays hidden.
        QVERIFY(window.saveProjectToFile(QDir(dirB).filePath(QStringLiteral("p2.irrproj"))));
        QVERIFY(vp->isRasterPathTrusted(QDir::cleanPath(besideA)));
        QCOMPARE(vp->untrustedRasterPaths(), QStringList{QDir::cleanPath(elsewhere)});

        // Opening another project must not inherit trust from the folder of
        // the project open before it.
        {
            irrigation::ui::MainWindow writer;
            QVERIFY(mutableService(writer).applyMutation("Add raster", [&](irrigation::core::Project& p) {
                irrigation::core::RasterImageEntity r;
                r.filePath = besideA.toUtf8().toStdString();
                r.widthM = 10.0;
                r.heightM = 10.0;
                p.addEntity(r);
                return irrigation::core::Status::success();
            }).ok());
            QVERIFY(writer.saveProjectToFile(QDir(dirC).filePath(QStringLiteral("q.irrproj"))));
        }
        irrigation::ui::MainWindow reader;
        QVERIFY(reader.saveProjectToFile(QDir(dirA).filePath(QStringLiteral("r.irrproj"))));
        QVERIFY(reader.openProjectFile(QDir(dirC).filePath(QStringLiteral("q.irrproj"))));
        QCOMPARE(reader.planViewport()->untrustedRasterPaths(),
                 QStringList{QDir::cleanPath(besideA)});
    }

    void rasterDeclinedAtOpenCanBeApprovedLater() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir rootDir(root.path());
        QVERIFY(rootDir.mkpath(QStringLiteral("proj")));
        const QString outside = rootDir.filePath(QStringLiteral("outside.png"));
        QVERIFY(writeSolidPng(outside, Qt::red));
        const QString projPath = rootDir.filePath(QStringLiteral("proj/p.irrproj"));
        {
            irrigation::ui::MainWindow writer;
            QVERIFY(mutableService(writer).applyMutation("Add raster", [&](irrigation::core::Project& p) {
                irrigation::core::RasterImageEntity r;
                r.filePath = outside.toUtf8().toStdString();
                r.widthM = 10.0;
                r.heightM = 10.0;
                p.addEntity(r);
                return irrigation::core::Status::success();
            }).ok());
            QVERIFY(writer.saveProjectToFile(projPath));
        }
        irrigation::ui::MainWindow window;
        QVERIFY(window.openProjectFile(projPath));
        auto* vp = window.planViewport();
        QCOMPARE(vp->untrustedRasterPaths(), QStringList{QDir::cleanPath(outside)});
        irrigation::core::EntityId rasterId = irrigation::core::kInvalidEntityId;
        for (const auto& [id, ent] : window.projectService().currentProject().entities) {
            if (std::holds_alternative<irrigation::core::RasterImageEntity>(ent)) rasterId = id;
        }
        QVERIFY(rasterId != irrigation::core::kInvalidEntityId);

        {
            ModalResponder no([](QWidget* w) { return clickMessageBoxButton(w, QMessageBox::No); });
            QVERIFY(!window.requestRasterImageApproval(rasterId));
            QCOMPARE(no.handled, 1);
        }
        QVERIFY(!vp->isRasterPathTrusted(QDir::cleanPath(outside)));
        {
            ModalResponder yes([](QWidget* w) { return clickMessageBoxButton(w, QMessageBox::Yes); });
            QVERIFY(window.requestRasterImageApproval(rasterId));
            QCOMPARE(yes.handled, 1);
        }
        QVERIFY(vp->isRasterPathTrusted(QDir::cleanPath(outside)));
        QVERIFY(vp->untrustedRasterPaths().isEmpty());
        // Already trusted: no prompt.
        QVERIFY(window.requestRasterImageApproval(rasterId));
    }

    void dimensionSettingsDialogSeedsAndConsumesAllFields() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(mutableService(window).applyMutation("Add layer", [](irrigation::core::Project& p) {
            irrigation::core::Layer l;
            l.name = "DIMS";
            p.layers.push_back(l);
            return irrigation::core::Status::success();
        }).ok());
        irrigation::ui::PlanViewportWidget::DimensionStyle style;
        style.layer = QStringLiteral("DIMS");
        style.modeIndex = 2;
        style.directionIndex = 3;
        style.angleDeg = 30.5;
        style.extensionOffset = 0.4;
        style.extensionAbove = 0.6;
        style.extensionBelow = 0.1;
        style.arrowType = QStringLiteral("Slash");
        style.arrowSize = 0.5;
        style.arrowAngleDeg = 35.0;
        style.textPrefix = QStringLiteral("L=");
        style.textSuffix = QStringLiteral(" approx");
        style.textOverwrite = true;
        style.textOverwriteValue = QStringLiteral("TBD");
        style.textHeight = 0.8;
        style.charSpacePct = 45.0;
        style.slantAngleDeg = -12.0;
        vp->setDimensionStyle(style);

        auto* act = window.findChild<QAction*>(QStringLiteral("actionDimSettings"));
        QVERIFY(act != nullptr);
        // Reopen + OK without touching anything keeps every field.
        bool seeded = false;
        {
            ModalResponder ok([&](QWidget* w) {
                auto* dlg = qobject_cast<irrigation::ui::DimensionSettingsDialog*>(w);
                if (!dlg) return false;
                seeded = dlg->layer() == QStringLiteral("DIMS") && dlg->modeIndex() == 2 &&
                         dlg->directionIndex() == 3 && dlg->angleDeg() == 30.5 &&
                         dlg->extensionOffset() == 0.4 && dlg->extensionAbove() == 0.6 &&
                         dlg->extensionBelow() == 0.1 && dlg->arrowType() == QStringLiteral("Slash") &&
                         dlg->arrowSize() == 0.5 && dlg->arrowAngleDeg() == 35.0 &&
                         dlg->textPrefix() == QStringLiteral("L=") &&
                         dlg->textSuffix() == QStringLiteral(" approx") && dlg->textOverwrite() &&
                         dlg->textOverwriteValue() == QStringLiteral("TBD") &&
                         dlg->textHeight() == 0.8 && dlg->charSpacePct() == 45.0 &&
                         dlg->slantAngleDeg() == -12.0;
                dlg->accept();
                return true;
            });
            act->trigger();
            QCOMPARE(ok.handled, 1);
        }
        QVERIFY(seeded);
        QVERIFY(vp->dimensionStyle() == style);

        // Every edited field reaches the viewport style.
        {
            ModalResponder edit([&](QWidget* w) {
                auto* dlg = qobject_cast<irrigation::ui::DimensionSettingsDialog*>(w);
                if (!dlg) return false;
                dlg->setModeIndex(1);
                dlg->setDirectionIndex(0);
                dlg->setAngleDeg(-45.0);
                dlg->setExtensionOffset(0.25);
                dlg->setExtensionAbove(0.3);
                dlg->setExtensionBelow(0.05);
                dlg->setArrowType(QStringLiteral("Circle"));
                dlg->setArrowSize(0.2);
                dlg->setArrowAngleDeg(15.0);
                dlg->setTextPrefix(QStringLiteral("D "));
                dlg->setTextSuffix(QString());
                dlg->setTextOverwrite(false);
                dlg->setTextOverwriteValue(QString());
                dlg->setTextHeight(1.25);
                dlg->setCharSpacePct(10.0);
                dlg->setSlantAngleDeg(5.0);
                dlg->accept();
                return true;
            });
            act->trigger();
            QCOMPARE(edit.handled, 1);
        }
        const auto& s = vp->dimensionStyle();
        QCOMPARE(s.layer, QStringLiteral("DIMS"));
        QCOMPARE(s.modeIndex, 1);
        QCOMPARE(s.directionIndex, 0);
        QCOMPARE(s.angleDeg, -45.0);
        QCOMPARE(s.extensionOffset, 0.25);
        QCOMPARE(s.extensionAbove, 0.3);
        QCOMPARE(s.extensionBelow, 0.05);
        QCOMPARE(s.arrowType, QStringLiteral("Circle"));
        QCOMPARE(s.arrowSize, 0.2);
        QCOMPARE(s.arrowAngleDeg, 15.0);
        QCOMPARE(s.textPrefix, QStringLiteral("D "));
        QCOMPARE(s.textSuffix, QString());
        QCOMPARE(s.textOverwrite, false);
        QCOMPARE(s.textHeight, 1.25);
        QCOMPARE(s.charSpacePct, 10.0);
        QCOMPARE(s.slantAngleDeg, 5.0);

        // The text height is stored on newly drawn dimensions.
        vp->setRunningSnaps({});
        vp->setActiveTool(irrigation::ui::PlanTool::DimensionLinear);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,5")));
        const irrigation::core::GeometricPrimitiveEntity* dim = nullptr;
        for (const auto& [id, ent] : window.projectService().currentProject().entities) {
            if (const auto* g = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                if (g->kind == irrigation::core::GeometricPrimitiveKind::Dimension) dim = g;
            }
        }
        QVERIFY(dim != nullptr);
        QCOMPARE(dim->textHeightM, 1.25);
        QCOMPARE(dim->base.layer, std::string("DIMS"));
    }

    void leaderDatumSettingsDialogSeedsAndConsumesAllFields() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        irrigation::ui::PlanViewportWidget::LeaderDatumStyle style;
        style.datumMode = irrigation::ui::PlanViewportWidget::LeaderDatumStyle::DatumMode::Y;
        style.leaderText = QStringLiteral("Valve box");
        style.offset = 0.45;
        style.shoulderLength = 1.5;
        style.arrowType = QStringLiteral("Circle");
        style.arrowSize = 0.6;
        style.arrowAngleDeg = 40.0;
        vp->setLeaderDatumStyle(style);

        auto* act = window.findChild<QAction*>(QStringLiteral("actionDimLeaderDatumSettings"));
        QVERIFY(act != nullptr);
        bool seeded = false;
        {
            ModalResponder ok([&](QWidget* w) {
                auto* dlg = qobject_cast<irrigation::ui::LeaderDatumSettingsDialog*>(w);
                if (!dlg) return false;
                seeded = dlg->datumMode() == irrigation::ui::LeaderDatumSettingsDialog::DatumMode::Y &&
                         dlg->text() == QStringLiteral("Valve box") && dlg->offset() == 0.45 &&
                         dlg->shoulderLength() == 1.5 && dlg->arrowType() == QStringLiteral("Circle") &&
                         dlg->arrowSize() == 0.6 && dlg->arrowAngleDeg() == 40.0;
                dlg->accept();
                return true;
            });
            act->trigger();
            QCOMPARE(ok.handled, 1);
        }
        QVERIFY(seeded);
        QVERIFY(vp->leaderDatumStyle() == style);

        {
            ModalResponder edit([&](QWidget* w) {
                auto* dlg = qobject_cast<irrigation::ui::LeaderDatumSettingsDialog*>(w);
                if (!dlg) return false;
                dlg->setDatumMode(irrigation::ui::LeaderDatumSettingsDialog::DatumMode::X);
                dlg->setText(QStringLiteral("  Tap  "));
                dlg->setOffset(0.3);
                dlg->setShoulderLength(0.75);
                dlg->setArrowType(QStringLiteral("Slash"));
                dlg->setArrowSize(0.15);
                dlg->setArrowAngleDeg(25.0);
                dlg->accept();
                return true;
            });
            act->trigger();
            QCOMPARE(edit.handled, 1);
        }
        const auto& s = vp->leaderDatumStyle();
        QVERIFY(s.datumMode == irrigation::ui::PlanViewportWidget::LeaderDatumStyle::DatumMode::X);
        QCOMPARE(s.leaderText, QStringLiteral("Tap"));
        QCOMPARE(s.offset, 0.3);
        QCOMPARE(s.shoulderLength, 0.75);
        QCOMPARE(s.arrowType, QStringLiteral("Slash"));
        QCOMPARE(s.arrowSize, 0.15);
        QCOMPARE(s.arrowAngleDeg, 25.0);
    }

    void layerManagerSavesLiveViewAfterRestore() {
        irrigation::ui::MainWindow window;
        window.resize(900, 700);
        auto* vp = window.planViewport();
        irrigation::core::BoundingBox2D farAway;
        farAway.expand(irrigation::core::Point2D{1000.0, 1000.0});
        farAway.expand(irrigation::core::Point2D{1100.0, 1080.0});
        irrigation::core::BoundingBox2D home;
        home.expand(irrigation::core::Point2D{0.0, 0.0});
        home.expand(irrigation::core::Point2D{50.0, 40.0});
        vp->zoomToBounds(home, 0.0);
        const auto openedAt = vp->currentViewBounds();
        QVERIFY(openedAt.valid);

        auto* act = window.findChild<QAction*>(QStringLiteral("actionSettingsLayerManager"));
        QVERIFY(act != nullptr);
        bool saved = false;
        irrigation::core::BoundingBox2D liveView;
        ModalResponder respond([&](QWidget* w) {
            auto* dlg = qobject_cast<irrigation::ui::LayerManagerDialog*>(w);
            if (!dlg) return false;
            // The view changes while the dialog is open (as "Restore View" does).
            vp->zoomToBounds(farAway, 0.0);
            liveView = vp->currentViewBounds();
            QLineEdit* nameEdit = nullptr;
            for (auto* e : dlg->findChildren<QLineEdit*>()) {
                if (e->placeholderText() == QStringLiteral("Saved view name")) nameEdit = e;
            }
            QPushButton* saveBtn = nullptr;
            for (auto* b : dlg->findChildren<QPushButton*>()) {
                if (b->text() == QStringLiteral("Save Current View")) saveBtn = b;
            }
            if (!nameEdit || !saveBtn) {
                dlg->reject();
                return true;
            }
            nameEdit->setText(QStringLiteral("Far"));
            saveBtn->click();
            saved = true;
            dlg->accept();
            return true;
        });
        act->trigger();
        QVERIFY(saved);
        const auto& views = window.projectService().currentProject().savedViews;
        QCOMPARE(views.size(), std::size_t{1});
        QCOMPARE(views.front().minCorner.x, liveView.min.x);
        QCOMPARE(views.front().minCorner.y, liveView.min.y);
        QCOMPARE(views.front().maxCorner.x, liveView.max.x);
        QCOMPARE(views.front().maxCorner.y, liveView.max.y);
        // Independent check: the stored view lies around the far-away box,
        // nowhere near the view the dialog was opened with.
        QVERIFY(views.front().minCorner.x > 900.0);
        QVERIFY(views.front().maxCorner.y > 1000.0);
    }

    void settingsSheetLayerSwapAndRenameOntoDeletedName() {
        const QStringList uiKeys = {
            QStringLiteral("fullCrosshairs"), QStringLiteral("showSnapAperture"),
            QStringLiteral("showSnapPreview"), QStringLiteral("showScrollBars"),
            QStringLiteral("multiselect"), QStringLiteral("zoomFactor"),
            QStringLiteral("hydraulicObjectInfo"), QStringLiteral("debugObjectInfo")};
        std::vector<std::unique_ptr<SettingsKeyRestorer>> restorers;
        for (const auto& k : uiKeys) {
            restorers.push_back(std::make_unique<SettingsKeyRestorer>(
                QStringLiteral("SettingsSheetUiDefaults/") + k));
        }

        irrigation::ui::MainWindow window;
        auto& svc = mutableService(window);
        QVERIFY(svc.applyMutation("Add layers", [](irrigation::core::Project& p) {
            for (const auto& [name, width] : {std::pair<std::string, double>{"USER_A", 0.25},
                                              std::pair<std::string, double>{"USER_B", 0.75},
                                              std::pair<std::string, double>{"USER_C", 1.5}}) {
                irrigation::core::Layer l;
                l.name = name;
                l.lineWidth = width;
                p.layers.push_back(l);
            }
            return irrigation::core::Status::success();
        }).ok());
        auto* vp = window.planViewport();
        const auto onA = vp->commitRectangle2Point({0.0, 0.0}, {1.0, 1.0});
        const auto onB = vp->commitRectangle2Point({2.0, 0.0}, {3.0, 1.0});
        QVERIFY(svc.applyMutation("Assign layers", [&](irrigation::core::Project& p) {
            irrigation::core::getEntityBaseMutable(*p.findEntityMutable(onA)).layer = "USER_A";
            irrigation::core::getEntityBaseMutable(*p.findEntityMutable(onB)).layer = "USER_B";
            return irrigation::core::Status::success();
        }).ok());

        auto editLayers = [&](const std::function<void(QTableWidget*)>& edit) {
            ModalResponder respond([&](QWidget* w) {
                auto* dlg = qobject_cast<irrigation::ui::SettingsSheetDialog*>(w);
                if (!dlg) return false;
                if (auto* table = dlg->findChild<QTableWidget*>(QStringLiteral("settingsLayersTable"))) {
                    edit(table);
                }
                auto* ok = dlg->findChild<QPushButton*>(QStringLiteral("settingsOkButton"));
                if (!ok) return false;
                ok->click();
                return true;
            });
            window.findChild<QAction*>(QStringLiteral("actionSettingsClient"))->trigger();
        };
        auto rowOf = [](QTableWidget* table, const QString& name) {
            for (int r = 0; r < table->rowCount(); ++r) {
                if (table->item(r, 0) && table->item(r, 0)->text() == name) return r;
            }
            return -1;
        };
        auto layerWidth = [&](const std::string& name) {
            for (const auto& l : window.projectService().currentProject().layers) {
                if (l.name == name) return l.lineWidth;
            }
            return -1.0;
        };
        auto layerOf = [&](irrigation::core::EntityId id) {
            return irrigation::core::getEntityBase(
                       *window.projectService().currentProject().findEntity(id)).layer;
        };

        // 1. Swap A <-> B in one OK.
        editLayers([&](QTableWidget* table) {
            const int a = rowOf(table, QStringLiteral("USER_A"));
            const int b = rowOf(table, QStringLiteral("USER_B"));
            if (a < 0 || b < 0) return;
            table->item(a, 0)->setText(QStringLiteral("USER_B"));
            table->item(b, 0)->setText(QStringLiteral("USER_A"));
        });
        QVERIFY2(window.lastError().isEmpty(), qPrintable(window.lastError()));
        QCOMPARE(layerWidth("USER_B"), 0.25);
        QCOMPARE(layerWidth("USER_A"), 0.75);
        QCOMPARE(layerOf(onA), std::string("USER_B"));
        QCOMPARE(layerOf(onB), std::string("USER_A"));

        // 2. Delete the (empty) USER_C row and rename USER_A onto "USER_C".
        editLayers([&](QTableWidget* table) {
            const int c = rowOf(table, QStringLiteral("USER_C"));
            if (c < 0) return;
            table->removeRow(c);
            const int a = rowOf(table, QStringLiteral("USER_A"));
            if (a < 0) return;
            table->item(a, 0)->setText(QStringLiteral("USER_C"));
        });
        QVERIFY2(window.lastError().isEmpty(), qPrintable(window.lastError()));
        QCOMPARE(layerWidth("USER_C"), 0.75);
        QCOMPARE(layerWidth("USER_A"), -1.0);
        QCOMPARE(layerOf(onB), std::string("USER_C"));
        for (const auto& l : window.projectService().currentProject().layers) {
            QVERIFY2(l.name.rfind("~rename~", 0) != 0, l.name.c_str());
        }
    }

    void deletingTapeFeedJunctionNeedsTheTapeInTheSelection() {
        for (const bool junctionFirst : {true, false}) {
            irrigation::ui::MainWindow window;
            auto* vp = window.planViewport();
            irrigation::core::EntityId junction = irrigation::core::kInvalidEntityId;
            irrigation::core::EntityId tapeId = irrigation::core::kInvalidEntityId;
            QVERIFY(mutableService(window).applyMutation("Add tape", [&](irrigation::core::Project& p) {
                irrigation::core::HydraulicJunctionEntity j;
                j.position = {0.0, 0.0};
                junction = p.addEntity(j);
                irrigation::core::TapeEntity t;
                t.startNodeId = junction;
                t.vertices = {{0.0, 0.0}, {20.0, 0.0}};
                tapeId = p.addEntity(t);
                return irrigation::core::Status::success();
            }).ok());
            const auto& proj = window.projectService().currentProject();

            // The junction alone: refused, nothing deleted, tape still fed.
            vp->selectEntities({junction});
            QVERIFY(!vp->deleteSelectedEntities());
            QVERIFY(proj.findEntity(junction) != nullptr);
            QVERIFY(proj.findEntity(tapeId) != nullptr);
            QVERIFY2(vp->lastLayoutError().contains(QStringLiteral("feeds tape")),
                     qPrintable(vp->lastLayoutError()));

            // Junction and tape together (either order): both go.
            vp->selectEntities(junctionFirst
                                   ? std::vector<irrigation::core::EntityId>{junction, tapeId}
                                   : std::vector<irrigation::core::EntityId>{tapeId, junction});
            QVERIFY2(vp->deleteSelectedEntities(), qPrintable(vp->lastLayoutError()));
            QVERIFY(proj.findEntity(junction) == nullptr);
            QVERIFY(proj.findEntity(tapeId) == nullptr);
        }
    }

    void validationExceptionIsReportedAsError() {
        auto inner = std::make_unique<ThrowingProjectService>();
        auto* raw = inner.get();
        irrigation::ui::MainWindow window(std::move(inner));
        raw->throwOnValidate = true;
        const auto report = window.projectService().validateCurrentProject();
        QVERIFY(report.hasErrors());
        QCOMPARE(report.diagnostics.size(), std::size_t{1});
        QVERIFY2(report.diagnostics.front().message.find("simulated validate failure") !=
                     std::string::npos,
                 report.diagnostics.front().message.c_str());
    }

    void dimensionLabelsUseProjectUnitsAndSettings() {
        irrigation::ui::MainWindow window;
        QVERIFY(window.newProjectAction(irrigation::core::UnitPreset::US));
        auto* vp = window.planViewport();
        vp->setRunningSnaps({});
        auto lastDimensionText = [&]() {
            std::string text;
            irrigation::core::EntityId best = 0;
            for (const auto& [id, ent] : window.projectService().currentProject().entities) {
                if (const auto* g = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                    if (g->kind == irrigation::core::GeometricPrimitiveKind::Dimension && id > best) {
                        best = id;
                        text = g->text;
                    }
                }
            }
            return QString::fromUtf8(text);
        };
        vp->setActiveTool(irrigation::ui::PlanTool::DimensionLinear);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,5")));
        QVERIFY2(lastDimensionText().startsWith(QStringLiteral("10.00 ")),
                 qPrintable(lastDimensionText()));

        irrigation::ui::PlanViewportWidget::DimensionStyle style;
        style.textPrefix = QStringLiteral("L=");
        vp->setDimensionStyle(style);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,20")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("5,20")));
        QVERIFY2(lastDimensionText().startsWith(QStringLiteral("L=20.00 ")),
                 qPrintable(lastDimensionText()));
    }

    void doubleClickDoesNotDuplicateAndEscapeCancelsBoxSelect() {
        irrigation::ui::MainWindow window;
        window.resize(900, 700);
        window.show();
        QApplication::processEvents();
        auto* vp = window.planViewport();
        vp->setRunningSnaps({});
        vp->setActiveTool(irrigation::ui::PlanTool::Point);
        const QPointF pos(200.0, 200.0);
        const auto before = window.projectService().currentProject().entities.size();
        auto send = [&](QEvent::Type t, Qt::MouseButtons buttons) {
            QMouseEvent ev(t, pos, vp->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
            QApplication::sendEvent(vp, &ev);
        };
        send(QEvent::MouseButtonPress, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, Qt::NoButton);
        send(QEvent::MouseButtonDblClick, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, Qt::NoButton);
        QCOMPARE(window.projectService().currentProject().entities.size(), before + 1);

        // Escape during a box drag cancels it: nothing gets selected.
        vp->setActiveTool(irrigation::ui::PlanTool::Select);
        vp->clearSelection();
        const QPointF a = pos + QPointF(-40.0, -40.0);
        const QPointF b = pos + QPointF(40.0, 40.0);
        QMouseEvent press(QEvent::MouseButtonPress, a, vp->mapToGlobal(a), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(vp, &press);
        QMouseEvent move(QEvent::MouseMove, b, vp->mapToGlobal(b), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(vp, &move);
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(vp, &esc);
        QMouseEvent release(QEvent::MouseButtonRelease, b, vp->mapToGlobal(b), Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(vp, &release);
        QVERIFY(vp->selectedEntityIds().empty());
    }

    void zoomSelectedHandlesPipes() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"))->trigger();
        irrigation::core::PipeEntity proto;
        const auto pipe = vp->placePipeSegment({500.0, 500.0}, {530.0, 500.0}, proto);
        QVERIFY(pipe != irrigation::core::kInvalidEntityId);
        irrigation::core::BoundingBox2D far;
        far.expand(irrigation::core::Point2D{-100.0, -100.0});
        far.expand(irrigation::core::Point2D{-90.0, -90.0});
        vp->zoomToBounds(far);
        vp->selectEntities({pipe});
        const auto sel = vp->selectionWorldBounds();
        QVERIFY(sel.valid);
        QCOMPARE(sel.min.x, 500.0);
        QCOMPARE(sel.max.x, 530.0);
        vp->zoomSelected();
        const auto view = vp->currentViewBounds();
        QVERIFY(view.contains({500.0, 500.0}) && view.contains({530.0, 500.0}));
    }
};

QTEST_MAIN(TestUiShell)
#include "test_ui_shell.moc"
