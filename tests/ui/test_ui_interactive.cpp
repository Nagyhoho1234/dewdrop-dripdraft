#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>

#include "birds_eye_widget.hpp"
#include "cad_dialogs.hpp"
#include "catalog_editor_window.hpp"
#include "design_dialogs.hpp"
#include "hydraulic_dialogs.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/ui/theme_contract.hpp"
#include "layer_manager_dialog.hpp"
#include "main_window.hpp"
#include "number_locale.hpp"
#include "plan_viewport_widget.hpp"
#include "plot_dialogs.hpp"
#include "raster_codec.hpp"

namespace {
// Switches UI number display/input to Hungarian (decimal ',', list ';') and restores
// the previous default QLocale and core display format on scope exit.
class HungarianNumberGuard {
public:
    HungarianNumberGuard()
        : previousLocale_(QLocale()), previousFormat_(irrigation::core::displayNumberFormat()) {
        irrigation::ui::setNumberLocaleForTesting(QLocale(QLocale::Hungarian));
    }
    ~HungarianNumberGuard() {
        QLocale::setDefault(previousLocale_);
        irrigation::core::setDisplayNumberFormat(previousFormat_);
    }
    HungarianNumberGuard(const HungarianNumberGuard&) = delete;
    HungarianNumberGuard& operator=(const HungarianNumberGuard&) = delete;

private:
    QLocale previousLocale_;
    irrigation::core::DisplayNumberFormat previousFormat_;
};
}  // namespace

class TestUiInteractive : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        irrigation::ui::style::initStyleResources();
    }

    void aboutDialogAndSplashExec() {
        irrigation::ui::MainWindow window;
        auto splash = irrigation::ui::style::createSplashScreen();
        QVERIFY(splash != nullptr);
        splash->show();
        QApplication::processEvents();
        splash->close();

        auto about = irrigation::ui::style::createAboutDialog(&window, window.themeMode());
        QVERIFY(about != nullptr);
        QTimer::singleShot(50, about.get(), &QDialog::accept);
        QCOMPARE(about->exec(), static_cast<int>(QDialog::Accepted));
    }

    void mouseClickDraftingAndSelectionAndUndoRedo() {
        irrigation::ui::MainWindow window;
        window.resize(1024, 768);
        window.show();
        QApplication::processEvents();

        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(800, 600);
        QApplication::processEvents();

        // Real mouse clicks in Point drawing mode
        vp->setActiveTool(irrigation::ui::PlanTool::Point);
        QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, QPoint(200, 200));
        QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, QPoint(300, 250));
        QVERIFY(window.projectService().currentProject().entities.size() >= 2);

        // Select All / Invert / Clear / Select Last / Select Screen actions
        auto* actSelectAll = window.findChild<QAction*>(QStringLiteral("actionEditSelectAll"));
        auto* actInvert = window.findChild<QAction*>(QStringLiteral("actionEditInvertSelection"));
        auto* actClear = window.findChild<QAction*>(QStringLiteral("actionEditClearSelection"));
        auto* actLast = window.findChild<QAction*>(QStringLiteral("actionEditSelectLast"));
        auto* actScreen = window.findChild<QAction*>(QStringLiteral("actionEditSelectScreen"));
        QVERIFY(actSelectAll && actInvert && actClear && actLast && actScreen);

        actSelectAll->trigger();
        QVERIFY(vp->selectedEntityIds().size() >= 2);
        actInvert->trigger();
        QVERIFY(vp->selectedEntityIds().empty());
        actScreen->trigger();
        QVERIFY(vp->selectedEntityIds().size() >= 2);
        actLast->trigger();
        QCOMPARE(vp->selectedEntityIds().size(), std::size_t{1});
        actClear->trigger();
        QVERIFY(vp->selectedEntityIds().empty());

        // Interactive Delete key & Undelete / Undo / Redo
        actLast->trigger();
        const std::size_t beforeDel = window.projectService().currentProject().entities.size();
        QTest::keyClick(vp, Qt::Key_Delete);
        QApplication::processEvents();
        QCOMPARE(window.projectService().currentProject().entities.size(), beforeDel - 1);
        window.undoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), beforeDel);
        window.redoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), beforeDel - 1);
        window.undoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), beforeDel);

        // Running snaps menu toggles
        auto* snapsMenu = window.findChild<QMenu*>(QStringLiteral("menuRunningSnaps"));
        QVERIFY(snapsMenu != nullptr);
        QVERIFY(snapsMenu->actions().size() == 11);
        snapsMenu->actions()[4]->trigger();  // toggle Perpendicular
        QApplication::processEvents();

        // Wheel zoom event on canvas
        const double zoomBefore = vp->pixelsPerMeter();
        QWheelEvent wheelIn(
            QPointF(400, 300),
            vp->mapToGlobal(QPointF(400, 300)),
            QPoint(0, 0),
            QPoint(0, 120),
            Qt::NoButton,
            Qt::NoModifier,
            Qt::NoScrollPhase,
            false);
        QApplication::sendEvent(vp, &wheelIn);
        QVERIFY(vp->pixelsPerMeter() != zoomBefore);
    }

    void modifyActionsMoveRotateCopyExplodeWithUndo() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);

        // Create a closed 2-point rectangle
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {4.0, 3.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rectId});

        // Drive Move modal input dialog automatically
        auto* actMove = window.findChild<QAction*>(QStringLiteral("actionModifyMove"));
        QVERIFY(actMove != nullptr);
        QTimer::singleShot(40, &window, []() {
            if (auto* dlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
                dlg->setTextValue(QStringLiteral("2.0,1.0"));
                dlg->accept();
            }
        });
        actMove->trigger();
        const auto& entsAfterMove = window.projectService().currentProject().entities;
        const auto moveIt = entsAfterMove.find(rectId);
        QVERIFY(moveIt != entsAfterMove.end());
        const auto* movedRect = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&moveIt->second);
        QVERIFY(movedRect != nullptr);
        QVERIFY(std::abs(movedRect->points[0].x - 2.0) < 1e-6);

        // Drive Explode (replaces 1 rectangle with 4 line segments)
        auto* actExplode = window.findChild<QAction*>(QStringLiteral("actionModifyExplode"));
        QVERIFY(actExplode != nullptr);
        vp->selectEntities({rectId});
        actExplode->trigger();
        QVERIFY(window.projectService().currentProject().entities.size() >= 4);

        // Undo restores rectangle cleanly
        window.undoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{1});
    }

    void hungarianLocaleMoveCopyPromptsAndStatusText() {
        HungarianNumberGuard guard;
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {4.0, 3.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rectId});

        // Move prompt: default text uses ',' decimals and ';' pair separator; typed "2,5;1" applies.
        QString moveDefault;
        QString moveLabel;
        auto* actMove = window.findChild<QAction*>(QStringLiteral("actionModifyMove"));
        QVERIFY(actMove != nullptr);
        QTimer::singleShot(40, &window, [&]() {
            if (auto* dlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
                moveDefault = dlg->textValue();
                moveLabel = dlg->labelText();
                dlg->setTextValue(QStringLiteral("2,5;1"));
                dlg->accept();
            }
        });
        actMove->trigger();
        QCOMPARE(moveDefault, QStringLiteral("1,0;0,0"));
        QVERIFY(moveLabel.contains(QStringLiteral("X;Y")));
        const auto* moved = std::get_if<irrigation::core::GeometricPrimitiveEntity>(
            window.projectService().currentProject().findEntity(rectId));
        QVERIFY(moved != nullptr);
        QVERIFY(std::abs(moved->points[0].x - 2.5) < 1e-6);
        QVERIFY(std::abs(moved->points[0].y - 1.0) < 1e-6);

        // Multiple Copy prompt default.
        QString copyDefault;
        auto* actCopy = window.findChild<QAction*>(QStringLiteral("actionModifyCopyMultiple"));
        QVERIFY(actCopy != nullptr);
        vp->selectEntities({rectId});
        QTimer::singleShot(40, &window, [&]() {
            if (auto* dlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
                copyDefault = dlg->textValue();
                dlg->reject();
            }
        });
        actCopy->trigger();
        QCOMPARE(copyDefault, QStringLiteral("2,0;0,0"));

        // Status bar cursor readout uses the decimal comma.
        emit vp->cursorWorldChanged(1.5, 2.25, 3.5, 45.0);
        auto* coords = window.findChild<QLabel*>(QStringLiteral("statusCoordsLabel"));
        QVERIFY(coords != nullptr);
        // Spec format "x,y = <X><unit> , <Y><unit>" (2 decimals by default);
        // the separator between the numbers is ';' with decimal commas.
        QCOMPARE(coords->text(), QStringLiteral("x,y = 1,50m ; 2,25m"));
    }

    void hungarianLocaleDimensionPairsStatusAndSavedViews() {
        HungarianNumberGuard guard;
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        vp->setRunningSnaps({});
        auto lastDimension = [&](const std::string& subtype) {
            std::string text;
            irrigation::core::EntityId best = 0;
            for (const auto& [id, ent] : window.projectService().currentProject().entities) {
                if (const auto* g = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                    if (g->kind == irrigation::core::GeometricPrimitiveKind::Dimension &&
                        g->styleName == subtype && id > best) {
                        best = id;
                        text = g->text;
                    }
                }
            }
            return QString::fromUtf8(text);
        };

        // Ordinate dimension text (stored): pair separated by ';'.
        vp->setActiveTool(irrigation::ui::PlanTool::DimensionOrdinate);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0;0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("1,5;2")));
        QCOMPARE(lastDimension("ordinate"), QStringLiteral("(1,50 m; 2,00 m)"));

        // XY datum text.
        irrigation::ui::PlanViewportWidget::LeaderDatumStyle datum;
        datum.datumMode = irrigation::ui::PlanViewportWidget::LeaderDatumStyle::DatumMode::XY;
        vp->setLeaderDatumStyle(datum);
        vp->setActiveTool(irrigation::ui::PlanTool::DimensionDatum);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("3;4")));
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(vp, &enter);
        QCOMPARE(lastDimension("datum"), QStringLiteral("(3,00 m; 4,00 m)"));

        // F9 status message.
        vp->setActiveTool(irrigation::ui::PlanTool::Select);
        QSignalSpy status(vp, &irrigation::ui::PlanViewportWidget::statusMessage);
        QKeyEvent f9(QEvent::KeyPress, Qt::Key_F9, Qt::NoModifier);
        QApplication::sendEvent(vp, &f9);
        QVERIFY(!status.isEmpty());
        const QString msg = status.last().at(0).toString();
        QVERIFY2(msg.contains(QRegularExpression(QStringLiteral("\\(-?\\d+,\\d\\d; -?\\d+,\\d\\d\\)"))),
                 qPrintable(msg));

        // Layer Manager saved-view list.
        QVERIFY(const_cast<irrigation::core::IProjectService&>(window.projectService())
                    .applyMutation("Add view", [](irrigation::core::Project& p) {
                        irrigation::core::SavedView v;
                        v.name = "V1";
                        v.minCorner = {1.5, -2.0};
                        v.maxCorner = {30.0, 40.5};
                        p.savedViews.push_back(v);
                        return irrigation::core::Status::success();
                    })
                    .ok());
        irrigation::core::BoundingBox2D none;
        irrigation::ui::LayerManagerDialog dlg(
            const_cast<irrigation::core::IProjectService*>(&window.projectService()), none);
        auto* list = dlg.findChild<QListWidget*>(QStringLiteral("savedViewsList"));
        QVERIFY(list != nullptr);
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("V1  (1,5; -2,0) - (30,0; 40,5)"));
    }

    void moveVertexPromptUsesProjectUnit() {
        irrigation::ui::MainWindow window;
        QVERIFY(window.newProjectAction(irrigation::core::UnitPreset::US));
        auto* vp = window.planViewport();
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {4.0, 3.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rectId});
        QString vertexLabel;
        QTimer responder;
        auto* act = window.findChild<QAction*>(QStringLiteral("actionModifyMovePoint"));
        QVERIFY(act != nullptr);
        // Accept the vertex-index prompt, record and cancel the X;Y prompt.
        QObject::connect(&responder, &QTimer::timeout, &window, [&]() {
            auto* dlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            if (dlg->inputMode() == QInputDialog::TextInput) {
                vertexLabel = dlg->labelText();
                dlg->reject();
            } else {
                dlg->accept();
            }
        });
        responder.start(20);
        act->trigger();
        responder.stop();
        QVERIFY(!vertexLabel.isEmpty());
        QVERIFY2(vertexLabel.contains(QStringLiteral("(ft)")), qPrintable(vertexLabel));
        QVERIFY2(!vertexLabel.contains(QStringLiteral("(m)")), qPrintable(vertexLabel));
    }

    void rasterImportTiffPcxWmfAndExportAllSixFormats() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        const QString rasterDir = QString::fromUtf8(IRRIGATION_TESTDATA_DIR) + QStringLiteral("/rasters");
        for (const QString& fname : {QStringLiteral("sample.tif"),
                                     QStringLiteral("sample.pcx")
#ifdef _WIN32
                                     , QStringLiteral("sample.wmf")
#endif
                                     }) {
            const QString full = rasterDir + QLatin1Char('/') + fname;
            QVERIFY2(QFileInfo::exists(full), qPrintable(full));
            const QImage img = irrigation::ui::loadRasterImageFile(full);
            QVERIFY2(!img.isNull(), qPrintable(QStringLiteral("Failed to decode ") + fname));
            QCOMPARE(img.width(), 16);
            QCOMPARE(img.height(), 16);
        }

        // Export plan image to ALL 6 formats (PNG, BMP, JPG, TIFF, WMF, EMF)
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->resize(320, 240);
        (void)vp->commitRectangle2Point({0.0, 0.0}, {10.0, 8.0});

        irrigation::core::PrintExportOptions opts;
        opts.paperSize = irrigation::core::PaperSize::A4;
        opts.orientation = irrigation::core::PageOrientation::Landscape;
        opts.dpi = 72;

        const std::vector<std::pair<irrigation::core::RasterImageFormat, QString>> fmts = {
            {irrigation::core::RasterImageFormat::Png, QStringLiteral("out.png")},
            {irrigation::core::RasterImageFormat::Bmp, QStringLiteral("out.bmp")},
            {irrigation::core::RasterImageFormat::Jpg, QStringLiteral("out.jpg")},
            {irrigation::core::RasterImageFormat::Tiff, QStringLiteral("out.tif")},
            {irrigation::core::RasterImageFormat::Wmf, QStringLiteral("out.wmf")},
#ifdef _WIN32
            {irrigation::core::RasterImageFormat::Emf, QStringLiteral("out.emf")},
#endif
        };
        for (const auto& [fmt, name] : fmts) {
            const QString path = tempDir.filePath(name);
            QString err;
            QVERIFY2(irrigation::ui::exportPlanToImage(*vp, path, fmt, opts, nullptr, &err),
                     qPrintable(name + QStringLiteral(": ") + err));
            QVERIFY2(QFileInfo(path).size() > 100, qPrintable(name));
        }

        // Re-load our exported TIFF (and WMF/EMF on Windows) through loadRasterImageFile
        QVERIFY(!irrigation::ui::loadRasterImageFile(tempDir.filePath(QStringLiteral("out.tif"))).isNull());
#ifdef _WIN32
        QVERIFY(!irrigation::ui::loadRasterImageFile(tempDir.filePath(QStringLiteral("out.wmf"))).isNull());
        QVERIFY(!irrigation::ui::loadRasterImageFile(tempDir.filePath(QStringLiteral("out.emf"))).isNull());
#endif
    }

    void seedCatalogActionAndFourNewTabularReportsAndClipboardCopy() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);

        // Wire check: Tools -> Seed Reference Catalog into Project populates project.catalog
        auto* actSeed = window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"));
        QVERIFY(actSeed != nullptr);
        actSeed->trigger();
        QVERIFY(!window.projectService().currentProject().catalog.pipes.empty());

        // Build minimal connected AT-01 network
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

        // Check standalone Design -> Check Outlet Connectivity action exists and runs
        auto* actCheckConn = window.findChild<QAction*>(QStringLiteral("actionDesignCheckConnectivity"));
        QVERIFY(actCheckConn != nullptr);
        actCheckConn->trigger();

        // Run hydraulic design & verify all 4 new tabular reports generate rows
        QVERIFY(window.runHydraulicDesign({}));
        QVERIFY(window.lastDesignReport().has_value());
        for (const auto kind : {
                 irrigation::core::HydraulicReportKind::ZoneDesignFull,
                 irrigation::core::HydraulicReportKind::ZoneDesignPipe,
                 irrigation::core::HydraulicReportKind::MainlineDesignFull,
                 irrigation::core::HydraulicReportKind::MainlineDesignPipe}) {
            const auto rep = window.generateHydraulicReport(kind);
            QVERIFY(rep.has_value());
            QVERIFY(!rep->sections.empty());
            QVERIFY(!rep->sections.front().rows.empty());
        }

        // Verify ReportViewerDialog renders and Copy puts text onto clipboard
        irrigation::ui::ReportViewerDialog rvDlg(
            window.projectService().currentProject(),
            *window.lastDesignReport(),
            irrigation::core::HydraulicReportKind::ZoneDesignFull,
            nullptr, &window);
        QVERIFY(!rvDlg.currentPlainText().isEmpty());
        auto* copyBtn = rvDlg.findChild<QPushButton*>(QStringLiteral("reportCopyButton"));
        QVERIFY(copyBtn != nullptr);
        QApplication::clipboard()->clear();
        copyBtn->click();
        QVERIFY(!QApplication::clipboard()->text().isEmpty());

        // Verify auto-backup & recent files menu exist
        QVERIFY(window.findChild<QMenu*>(QStringLiteral("menuFileRecent")) != nullptr);
        QVERIFY(QMetaObject::invokeMethod(&window, "onAutoBackupTimeout", Qt::DirectConnection));
    }

    void layerManagerAndCatalogEditorInteractiveOps() {
        irrigation::ui::MainWindow window;
        auto* catWin = window.openCatalogEditor();
        QVERIFY(catWin != nullptr);
        QVERIFY(catWin->seedReferenceCatalog());
        auto catCopy = catWin->catalogSession().currentCatalog();
        QVERIFY(!catCopy.pipes.empty());
        catCopy.pipes.front().base.description += "   ";
        catCopy.pipes.front().base.warehouseCode += "  ";
        irrigation::core::NozzleCatalogItem orphanNozzle;
        orphanNozzle.base.id = "NZ-ORPHAN-TEST";
        orphanNozzle.base.description = "Orphan Test Nozzle";
        orphanNozzle.base.supplierCode = "GENR";
        catCopy.nozzles.push_back(orphanNozzle);

        auto catMgr = irrigation::core::createCatalogManager();
        const auto cleanRep = catMgr->cleanFields(catCopy);
        QVERIFY(cleanRep.itemsModified >= 1);
        QVERIFY(!catCopy.pipes.front().base.description.empty() &&
                catCopy.pipes.front().base.description.back() != ' ');
        const auto orphan = catMgr->deleteOrphanNozzles(catCopy);
        QCOMPARE(orphan.removedCount, 1);
        const bool stillPresent = std::any_of(
            catCopy.nozzles.begin(), catCopy.nozzles.end(),
            [](const auto& nz) { return nz.base.id == "NZ-ORPHAN-TEST"; });
        QVERIFY(!stillPresent);
        QTimer::singleShot(40, catWin, []() {
            if (auto* msg = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* discardBtn = msg->button(QMessageBox::Discard)) {
                    discardBtn->click();
                } else {
                    msg->reject();
                }
            }
        });
        catWin->close();

        // Non-empty project with invalid DesignParameters spacing warning check
        auto proj = window.projectService().currentProject();
        irrigation::ui::DesignParametersDialog dpDlg(proj.designParameters, proj.units, &window);
        QVERIFY(dpDlg.designParameters().maxVelocityIterations == 1000);

        // LayerManagerDialog open/close check
        irrigation::ui::LayerManagerDialog lmDlg(
            const_cast<irrigation::core::IProjectService*>(&window.projectService()),
            window.planViewport()->currentViewBounds(),
            &window);
        QTimer::singleShot(40, &lmDlg, &QDialog::reject);
        QCOMPARE(lmDlg.exec(), static_cast<int>(QDialog::Rejected));
    }

    void tapePlacementWithUndoRedo() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);

        auto* actSeed = window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"));
        QVERIFY(actSeed != nullptr);
        actSeed->trigger();
        QVERIFY(!window.projectService().currentProject().catalog.tapes.empty());

        irrigation::core::TapeEntity tape;
        tape.catalogTapeId = "tape_eurodrip_16";
        tape.inletPressureM = 10.0;
        tape.vertices = {{0.0, 0.0}, {15.0, 0.0}, {15.0, 10.0}};
        const auto id = vp->placeTape(tape);
        QVERIFY(id != irrigation::core::kInvalidEntityId);
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{1});

        window.undoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{0});
        window.redoAction()->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{1});
    }

    void rasterRejectsMaliciousTiffAndPcxHeaders() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto writeU16LE = [](QByteArray& buf, int off, std::uint16_t v) {
            buf[off] = static_cast<char>(v & 0xFF);
            buf[off + 1] = static_cast<char>((v >> 8) & 0xFF);
        };
        auto writeU32LE = [](QByteArray& buf, int off, std::uint32_t v) {
            buf[off] = static_cast<char>(v & 0xFF);
            buf[off + 1] = static_cast<char>((v >> 8) & 0xFF);
            buf[off + 2] = static_cast<char>((v >> 16) & 0xFF);
            buf[off + 3] = static_cast<char>((v >> 24) & 0xFF);
        };
        auto makeCraftedTiff = [&](std::uint32_t w, std::uint32_t h, std::uint16_t comp) {
            // 8-byte header + 2-byte count (7 entries) + 7*12=84 bytes + 4-byte next IFD + 12 bytes pad = 110 bytes
            QByteArray buf(110, '\0');
            buf[0] = 'I';
            buf[1] = 'I';
            writeU16LE(buf, 2, 42);
            writeU32LE(buf, 4, 8);
            writeU16LE(buf, 8, 7);
            auto emitEntry = [&](int idx, std::uint16_t tag, std::uint16_t type,
                                 std::uint32_t count, std::uint32_t val) {
                const int o = 10 + idx * 12;
                writeU16LE(buf, o, tag);
                writeU16LE(buf, o + 2, type);
                writeU32LE(buf, o + 4, count);
                writeU32LE(buf, o + 8, val);
            };
            emitEntry(0, 256, 4, 1, w);     // ImageWidth
            emitEntry(1, 257, 4, 1, h);     // ImageLength
            emitEntry(2, 259, 3, 1, comp);  // Compression
            emitEntry(3, 262, 3, 1, 2);     // Photometric = RGB
            emitEntry(4, 273, 4, 1, 100);   // StripOffsets
            emitEntry(5, 277, 3, 1, 4);     // SamplesPerPixel = 4
            emitEntry(6, 279, 4, 1, 10);    // StripByteCounts (tiny)
            return buf;
        };

        const struct {
            QString name;
            QByteArray data;
        } cases[] = {
            {QStringLiteral("bomb_16k_uncomp.tif"), makeCraftedTiff(16000, 16000, 1)},
            {QStringLiteral("bomb_65k_uncomp.tif"), makeCraftedTiff(65535, 65535, 1)},
            {QStringLiteral("bomb_over64m_uncomp.tif"), makeCraftedTiff(16000, 4001, 1)},
            {QStringLiteral("bomb_16k_packbits.tif"), makeCraftedTiff(16000, 16000, 32773)},
            {QStringLiteral("bomb_65k.pcx"), [&]() {
                 QByteArray buf(129, '\0');
                 buf[0] = 0x0A;
                 buf[1] = 5;
                 buf[2] = 1;  // RLE
                 buf[3] = 8;  // 8 bpp
                 writeU16LE(buf, 8, 65534);
                 writeU16LE(buf, 10, 65534);
                 buf[65] = 1;  // planes
                 writeU16LE(buf, 66, 65535);
                 buf[128] = 0x00;
                 return buf;
             }()},
            {QStringLiteral("bomb_16k.pcx"), [&]() {
                 QByteArray buf(129, '\0');
                 buf[0] = 0x0A;
                 buf[1] = 5;
                 buf[2] = 1;
                 buf[3] = 8;
                 writeU16LE(buf, 8, 15999);
                 writeU16LE(buf, 10, 15999);
                 buf[65] = 3;
                 writeU16LE(buf, 66, 16000);
                 buf[128] = 0x00;
                 return buf;
             }()},
        };

        for (const auto& tc : cases) {
            const QString path = tempDir.filePath(tc.name);
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QCOMPARE(f.write(tc.data), static_cast<qint64>(tc.data.size()));
            f.close();

            QElapsedTimer timer;
            timer.start();
            const QImage img = irrigation::ui::loadRasterImageFile(path);
            const qint64 elapsedMs = timer.elapsed();
            QVERIFY2(img.isNull(), qPrintable(tc.name + QStringLiteral(" should fail cleanly")));
            QVERIFY2(elapsedMs < 50,
                     qPrintable(QStringLiteral("%1 took %2 ms").arg(tc.name).arg(elapsedMs)));
        }
    }

    void catalogEditorTapesSectionCrudAndPersistence() {
        irrigation::ui::MainWindow window;
        auto* catWin = window.openCatalogEditor();
        QVERIFY(catWin != nullptr);
        QVERIFY(catWin->seedReferenceCatalog());

        auto* groupList = catWin->findChild<QListWidget*>(QStringLiteral("catalogGroupList"));
        auto* table = catWin->findChild<QTableWidget*>(QStringLiteral("catalogItemTable"));
        auto* applyBtn = catWin->findChild<QPushButton*>(QStringLiteral("catalogApplyChangesButton"));
        auto* descEdit = catWin->findChild<QLineEdit*>(QStringLiteral("inspectorDescriptionEdit"));
        auto* pipeTypeEdit = catWin->findChild<QLineEdit*>(QStringLiteral("inspectorTapeTypeEdit"));
        auto* spacingSpin = catWin->findChild<QDoubleSpinBox*>(QStringLiteral("inspectorTapeEmitterSpacingSpin"));
        auto* priceBasisCombo = catWin->findChild<QComboBox*>(QStringLiteral("inspectorTapePriceBasisCombo"));
        QVERIFY(groupList && table && applyBtn && descEdit && pipeTypeEdit && spacingSpin && priceBasisCombo);

        int tapeRow = -1;
        for (int i = 0; i < groupList->count(); ++i) {
            const int secVal = groupList->item(i)->data(Qt::UserRole).toInt();
            if (secVal == static_cast<int>(irrigation::ui::CatalogEditorWindow::Section::Tapes)) {
                tapeRow = i;
                break;
            }
        }
        QVERIFY(tapeRow >= 0);
        groupList->setCurrentRow(tapeRow);
        QApplication::processEvents();

        int euroRow = -1;
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 0) &&
                table->item(r, 0)->text() == QStringLiteral("tape_eurodrip_16")) {
                euroRow = r;
                break;
            }
        }
        QVERIFY(euroRow >= 0);
        table->selectRow(euroRow);
        QApplication::processEvents();

        const QString updatedDesc = QStringLiteral("Eurodrip 16mm Updated");
        descEdit->setText(updatedDesc);
        spacingSpin->setValue(0.35);
        priceBasisCombo->setCurrentIndex(
            priceBasisCombo->findData(static_cast<int>(irrigation::core::PriceBasis::PerRoll)));
        applyBtn->click();
        QApplication::processEvents();

        const auto& tapes = catWin->catalogSession().currentCatalog().tapes;
        const auto it = std::find_if(tapes.begin(), tapes.end(), [](const auto& t) {
            return t.base.id == "tape_eurodrip_16";
        });
        QVERIFY(it != tapes.end());
        QCOMPARE(QString::fromStdString(it->base.description), updatedDesc);
        QVERIFY(std::abs(it->emitterSpacingM - 0.35) < 1e-6);
        QCOMPARE(it->priceBasis, irrigation::core::PriceBasis::PerRoll);

        QTimer::singleShot(40, catWin, []() {
            if (auto* msg = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* discardBtn = msg->button(QMessageBox::Discard)) {
                    discardBtn->click();
                } else {
                    msg->reject();
                }
            }
        });
        catWin->close();
    }

    void tapeDialogSdrRegulatedAndEntityConfig() {
        irrigation::ui::MainWindow window;
        auto* actSeed = window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"));
        QVERIFY(actSeed != nullptr);
        actSeed->trigger();
        const auto& proj = window.projectService().currentProject();
        QVERIFY(!proj.catalog.tapes.empty());

        irrigation::ui::TapeDialog dlg(proj.catalog, proj.units, {}, &window);
        auto* combo = dlg.findChild<QComboBox*>(QStringLiteral("tapeCatalogCombo"));
        auto* sdrLabel = dlg.findChild<QLabel*>(QStringLiteral("tapeNominalSdrLabel"));
        auto* inletSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("tapeInletPressureSpin"));
        auto* regCheck = dlg.findChild<QCheckBox*>(QStringLiteral("tapeRegulatedCheck"));
        auto* submainSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("tapeSubmainMinPressureSpin"));
        auto* iterCheck = dlg.findChild<QCheckBox*>(QStringLiteral("tapeUseIterationCheck"));
        QVERIFY(combo && sdrLabel && inletSpin && regCheck && submainSpin && iterCheck);

        const int euroIdx = combo->findData(QStringLiteral("tape_eurodrip_16"));
        QVERIFY(euroIdx >= 0);
        combo->setCurrentIndex(euroIdx);
        QVERIFY(!sdrLabel->text().isEmpty());
        QVERIFY(dlg.nominalSdrLphPer100m() > 0.0);
        const double sdrAtInitial = dlg.nominalSdrLphPer100m();

        // Submain Min Pressure toggles with Regulated checkbox
        regCheck->setChecked(false);
        QVERIFY(!submainSpin->isEnabled());
        regCheck->setChecked(true);
        QVERIFY(submainSpin->isEnabled());

        // Changing inlet pressure updates live SDR readout
        inletSpin->setValue(inletSpin->value() + 5.0);
        QVERIFY(std::abs(dlg.nominalSdrLphPer100m() - sdrAtInitial) > 1e-3);

        submainSpin->setValue(12.5);
        iterCheck->setChecked(false);
        QTimer::singleShot(30, &dlg, [&dlg]() {
            if (auto* bb = dlg.findChild<QDialogButtonBox*>()) {
                if (auto* okBtn = bb->button(QDialogButtonBox::Ok)) {
                    okBtn->click();
                    return;
                }
            }
            QMetaObject::invokeMethod(&dlg, "onAcceptClicked", Qt::DirectConnection);
        });
        QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));

        const auto tape = dlg.tapeEntity();
        QCOMPARE(QString::fromStdString(tape.catalogTapeId), QStringLiteral("tape_eurodrip_16"));
        QVERIFY(tape.regulated);
        QVERIFY(std::abs(tape.submainMinPressureM - 12.5) < 1e-3);
        QVERIFY(!tape.useIterationMethod);
    }

    void selectionFilterDialogIncludesTape() {
        irrigation::ui::MainWindow window;
        const auto& proj = window.projectService().currentProject();
        irrigation::core::SelectionFilter initial;
        initial.entityType = irrigation::core::EntityType::Tape;
        irrigation::ui::SelectionFilterDialog dlg(proj, initial, &window);
        QCOMPARE(dlg.filter().entityType, std::optional<irrigation::core::EntityType>(
                                              irrigation::core::EntityType::Tape));
    }

    void pumpMiscHydraulicAndElectricalDialogs() {
        auto catSession = irrigation::core::createCatalogSession();
        QVERIFY(catSession->seedReferenceCatalog().ok());
        auto cat = catSession->currentCatalog();
        if (cat.pumps.empty()) {
            irrigation::core::PumpCatalogItem p;
            p.base.id = "pump_test_1";
            p.base.description = "Test Pump 1";
            cat.pumps.push_back(p);
        }
        if (cat.otherHydraulics.empty()) {
            irrigation::core::OtherHydraulicCatalogItem mh;
            mh.base.id = "prv_test_1";
            mh.base.description = "Test PRV 1";
            mh.fittingType = "PRV";
            cat.otherHydraulics.push_back(mh);
        }
        if (cat.controllers.empty()) {
            irrigation::core::ControllerCatalogItem c;
            c.base.id = "ctrl_test_1";
            c.base.description = "Test Controller 1";
            c.stationCount = 12;
            cat.controllers.push_back(c);
        }

        // PumpDialog
        {
            irrigation::ui::PumpDialog dlg(cat);
            auto* combo = dlg.findChild<QComboBox*>(QStringLiteral("pumpCatalogCombo"));
            auto* orient = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("pumpOrientationSpin"));
            QVERIFY(combo && orient);
            const int idx = combo->findData(QString::fromStdString(cat.pumps.front().base.id));
            QVERIFY(idx >= 0);
            combo->setCurrentIndex(idx);
            orient->setValue(45.0);
            QTimer::singleShot(20, &dlg, [&dlg]() {
                if (auto* bb = dlg.findChild<QDialogButtonBox*>()) {
                    bb->button(QDialogButtonBox::Ok)->click();
                }
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto pump = dlg.pumpEntity();
            QCOMPARE(pump.catalogPumpId, cat.pumps.front().base.id);
            QVERIFY(std::abs(pump.orientationDeg - 45.0) < 1e-6);
        }

        // MiscHydraulicDialog (PRV target pressure in PSI -> stored as MeterHead)
        {
            auto units = irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::US);
            irrigation::ui::MiscHydraulicDialog dlg(cat, units);
            auto* prvCheck = dlg.findChild<QCheckBox*>(QStringLiteral("miscHydPrvModeCheck"));
            auto* pressSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("miscHydTargetPressureSpin"));
            auto* orient = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("miscHydOrientationSpin"));
            QVERIFY(prvCheck && pressSpin && orient);
            prvCheck->setChecked(true);
            pressSpin->setValue(30.0);  // 30 psi
            orient->setValue(90.0);
            QTimer::singleShot(20, &dlg, [&dlg]() {
                if (auto* bb = dlg.findChild<QDialogButtonBox*>()) {
                    bb->button(QDialogButtonBox::Ok)->click();
                }
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto mh = dlg.miscHydraulicEntity();
            QVERIFY(mh.targetDownstreamPressureM.has_value());
            const double expectedM = irrigation::core::convertPressure(
                30.0, irrigation::core::PressureUnit::Psi, irrigation::core::PressureUnit::MeterHead);
            QVERIFY(std::abs(*mh.targetDownstreamPressureM - expectedM) < 0.05);
            QVERIFY(std::abs(mh.orientationDeg - 90.0) < 1e-6);
        }

        // ElectricalEntityDialog (Controller & ElectricalJunction)
        {
            irrigation::ui::ElectricalEntityDialog dlg(cat, irrigation::core::ControllerEntity{});
            auto* nameEdit = dlg.findChild<QLineEdit*>(QStringLiteral("elecNameEdit"));
            auto* orient = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("elecOrientationSpin"));
            QVERIFY(nameEdit && orient);
            nameEdit->setText(QStringLiteral("ZoneCtrl-A"));
            orient->setValue(180.0);
            QTimer::singleShot(20, &dlg, [&dlg]() {
                if (auto* bb = dlg.findChild<QDialogButtonBox*>()) {
                    bb->button(QDialogButtonBox::Ok)->click();
                }
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto elecEnt = dlg.electricalEntity();
            const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&elecEnt);
            QVERIFY(ctrl != nullptr);
            QCOMPARE(QString::fromStdString(ctrl->name), QStringLiteral("ZoneCtrl-A"));
            QVERIFY(std::abs(ctrl->orientationDeg - 180.0) < 1e-6);
        }
        {
            irrigation::core::ElectricalJunctionEntity init;
            init.permanent = false;
            irrigation::ui::ElectricalEntityDialog dlg(cat, init);
            auto* permCheck = dlg.findChild<QCheckBox*>(QStringLiteral("elecPermanentCheck"));
            QVERIFY(permCheck);
            permCheck->setChecked(true);
            QTimer::singleShot(20, &dlg, [&dlg]() {
                if (auto* bb = dlg.findChild<QDialogButtonBox*>()) {
                    bb->button(QDialogButtonBox::Ok)->click();
                }
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto elecEnt = dlg.electricalEntity();
            const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&elecEnt);
            QVERIFY(ej != nullptr && ej->permanent);
        }
    }

    void entityPropertiesDialogAllTypesUnitsAndSelectedFittings() {
        auto svc = irrigation::core::createProjectService();
        QVERIFY(svc->newProject(irrigation::core::UnitPreset::US).ok());

        irrigation::core::EntityId pumpId = irrigation::core::kInvalidEntityId;
        irrigation::core::EntityId mhId = irrigation::core::kInvalidEntityId;
        irrigation::core::EntityId rectId = irrigation::core::kInvalidEntityId;
        QVERIFY(svc->applyMutation("Add Entities", [&](irrigation::core::Project& p) {
            irrigation::core::PumpEntity pump;
            pump.orientationDeg = 15.0;
            pump.selectedFittings.push_back({"fit_elbow_90", 2, "Discharge elbow", {}});
            pumpId = p.addEntity(pump);

            irrigation::core::MiscHydraulicEntity mh;
            mh.targetDownstreamPressureM = 20.0;
            mhId = p.addEntity(mh);

            irrigation::core::GeometricPrimitiveEntity rect;
            rect.kind = irrigation::core::GeometricPrimitiveKind::Rectangle;
            rect.closed = true;
            rect.points = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 5.0}, {0.0, 5.0}};
            rectId = p.addEntity(rect);
            return irrigation::core::Status::success();
        }).ok());

        // PumpEntity: verify read-only selectedFittings table and orientation edit
        {
            irrigation::ui::EntityPropertiesDialog dlg(svc.get(), pumpId);
            auto* fitTable = dlg.findChild<QTableWidget*>(QStringLiteral("entitySelectedFittingsTable"));
            auto* orientSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("entityOrientationSpin"));
            QVERIFY(fitTable && orientSpin);
            QCOMPARE(fitTable->rowCount(), 1);
            QCOMPARE(fitTable->editTriggers(), QAbstractItemView::NoEditTriggers);
            QCOMPARE(fitTable->item(0, 0)->text(), QStringLiteral("fit_elbow_90"));
            QCOMPARE(fitTable->item(0, 1)->text(), QStringLiteral("2"));
            orientSpin->setValue(60.0);
            QTimer::singleShot(20, &dlg, [&dlg]() {
                dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            QVERIFY(dlg.wasApplied());
            const auto* updatedPump = std::get_if<irrigation::core::PumpEntity>(svc->currentProject().findEntity(pumpId));
            QVERIFY(updatedPump != nullptr);
            QVERIFY(std::abs(updatedPump->orientationDeg - 60.0) < 1e-6);
            QCOMPARE(updatedPump->selectedFittings.size(), std::size_t{1});
        }

        // MiscHydraulicEntity: verify PSI unit conversion to MeterHead
        {
            irrigation::ui::EntityPropertiesDialog dlg(svc.get(), mhId);
            auto* prvSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("entityMiscHydPrvSpin"));
            QVERIFY(prvSpin);
            prvSpin->setValue(40.0);  // 40 psi
            QTimer::singleShot(20, &dlg, [&dlg]() {
                dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto* updatedMh = std::get_if<irrigation::core::MiscHydraulicEntity>(svc->currentProject().findEntity(mhId));
            QVERIFY(updatedMh && updatedMh->targetDownstreamPressureM.has_value());
            const double expectedM = irrigation::core::convertPressure(
                40.0, irrigation::core::PressureUnit::Psi, irrigation::core::PressureUnit::MeterHead);
            QVERIFY(std::abs(*updatedMh->targetDownstreamPressureM - expectedM) < 0.05);
        }

        // Rectangle in US Feet -> converts back to meters
        {
            irrigation::ui::EntityPropertiesDialog dlg(svc.get(), rectId);
            auto* wSpin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("entityRectWidthSpin"));
            QVERIFY(wSpin);
            const double expectedFt = irrigation::core::convertLength(
                10.0, irrigation::core::LengthUnit::Meter, irrigation::core::LengthUnit::Foot);
            QVERIFY(std::abs(wSpin->value() - expectedFt) < 0.05);
            wSpin->setValue(20.0);  // 20 ft
            QTimer::singleShot(20, &dlg, [&dlg]() {
                dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            const auto b = irrigation::core::computeEntityBounds(*svc->currentProject().findEntity(rectId));
            const double expectedM = irrigation::core::convertLength(
                20.0, irrigation::core::LengthUnit::Foot, irrigation::core::LengthUnit::Meter);
            QVERIFY(std::abs(b.width() - expectedM) < 0.05);
        }
    }

    void settingsDialogsDesignDetailsUnitsWorkspaceAutoBackup() {
        irrigation::ui::MainWindow window;

        // DesignDetailsDialog via menu action
        auto* ddAct = window.findChild<QAction*>(QStringLiteral("actionSettingsProjectDetails"));
        QVERIFY(ddAct != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<irrigation::ui::DesignDetailsDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QLineEdit*>(QStringLiteral("ddProjectNameEdit"))->setText(QStringLiteral("Oak Park"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddStartDateEdit"))->setText(QStringLiteral("2026-03-01"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddEndDateEdit"))->setText(QStringLiteral("2026-04-15"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddApprovalDateEdit"))->setText(QStringLiteral("2026-02-20"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddRepCompanyEdit"))->setText(QStringLiteral("Acme Reps"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddRepNameEdit"))->setText(QStringLiteral("Jane Doe"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddSignatureNameEdit"))->setText(QStringLiteral("John Sig"));
            dlg->findChild<QLineEdit*>(QStringLiteral("ddSignatureTitleEdit"))->setText(QStringLiteral("PE"));
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("ddLaborHoursSpin"))->setValue(42.5);
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("ddMileageSpin"))->setValue(128.75);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        ddAct->trigger();
        const auto& meta = window.projectService().currentProject().metadata;
        QCOMPARE(QString::fromStdString(meta.projectName), QStringLiteral("Oak Park"));
        QCOMPARE(QString::fromStdString(meta.designDetails.startDateIso), QStringLiteral("2026-03-01"));
        QCOMPARE(QString::fromStdString(meta.designDetails.endDateIso), QStringLiteral("2026-04-15"));
        QCOMPARE(QString::fromStdString(meta.designDetails.approvalDateIso), QStringLiteral("2026-02-20"));
        QCOMPARE(QString::fromStdString(meta.designDetails.representativeCompany), QStringLiteral("Acme Reps"));
        QCOMPARE(QString::fromStdString(meta.designDetails.representativeName), QStringLiteral("Jane Doe"));
        QCOMPARE(QString::fromStdString(meta.designDetails.signatureName), QStringLiteral("John Sig"));
        QCOMPARE(QString::fromStdString(meta.designDetails.signatureTitle), QStringLiteral("PE"));
        QVERIFY(std::abs(meta.designDetails.laborHours - 42.5) < 1e-6);
        QVERIFY(std::abs(meta.designDetails.mileage - 128.75) < 1e-6);

        // UnitSettingsDialog
        auto* unitAct = window.findChild<QAction*>(QStringLiteral("actionSettingsUnits"));
        QVERIFY(unitAct != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<irrigation::ui::UnitSettingsDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* precSpin = dlg->findChild<QSpinBox*>(QStringLiteral("unitPrecisionSpin"));
            precSpin->setValue(4);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        unitAct->trigger();
        QCOMPARE(window.projectService().currentProject().units.statusBarPrecision, 4);

        // WorkspaceSettingsDialog
        auto* wsAct = window.findChild<QAction*>(QStringLiteral("actionSettingsWorkspace"));
        QVERIFY(wsAct != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<irrigation::ui::WorkspaceSettingsDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("wsGridSpacingXSpin"))->setValue(2.5);
            dlg->findChild<QCheckBox*>(QStringLiteral("wsDisplayGridPointsCheck"))->setChecked(true);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        wsAct->trigger();
        QVERIFY(std::abs(window.projectService().currentProject().workspace.gridSpacingX - 2.5) < 1e-6);
        QVERIFY(window.projectService().currentProject().workspace.displayGridPoints);

        // AutoBackupSettingsDialog
        auto* abAct = window.findChild<QAction*>(QStringLiteral("actionSettingsAutoBackup"));
        QVERIFY(abAct != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<irrigation::ui::AutoBackupSettingsDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QSpinBox*>(QStringLiteral("abIntervalSpin"))->setValue(15);
            dlg->findChild<QSpinBox*>(QStringLiteral("abRetentionSpin"))->setValue(14);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        abAct->trigger();
        QCOMPARE(window.projectService().currentProject().autoBackup.intervalMinutes, 15);
        QCOMPARE(window.projectService().currentProject().autoBackup.retentionDays, 14);
    }

    void persistedUiSettingsJsonRoundTripViaMainWindow() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString projPath = tempDir.filePath(QStringLiteral("ui_settings_rt.irrproj"));

        irrigation::core::LabelSettings ls = irrigation::core::LabelSettings::createDefaults();
        ls.combinePipeLabels = false;
        ls.moveToleranceM = 1.75;

        irrigation::core::PlotTemplate pt;
        pt.name = "Custom A2 Sheet";
        pt.paperSize = irrigation::core::PaperSize::A2;
        pt.orientation = irrigation::core::PageOrientation::Portrait;
        pt.keepFills = false;

        irrigation::core::ImportExportSettings ie;
        ie.sourceUnit = irrigation::core::LengthUnit::Foot;
        ie.defaultLayer = "SITE_IMPORT";
        ie.forcedUtmZone = 17;
        ie.isGeographicLatLon = true;

        irrigation::core::PressureLimitMarkerSettings pm;
        pm.showBorder = false;
        pm.offsetWorldM = 1.25;
        pm.targetLayer = "CUSTOM_LABELS";

        irrigation::core::CostingReportOptions co;
        co.includeElectrical = false;
        co.expandUsageXAssemblies = false;

        {
            irrigation::ui::MainWindow writer;
            writer.setLabelSettings(ls);
            writer.setActivePlotTemplate(pt);
            writer.setImportExportSettings(ie);
            writer.setPressureMarkerSettings(pm);
            writer.setCostingReportOptions(co);
            QVERIFY(writer.saveProjectToFile(projPath));
        }

        irrigation::ui::MainWindow reader;
        QVERIFY(reader.openProjectFile(projPath));
        QCOMPARE(reader.labelSettings().combinePipeLabels, false);
        QVERIFY(std::abs(reader.labelSettings().moveToleranceM - 1.75) < 1e-6);
        QCOMPARE(QString::fromStdString(reader.activePlotTemplate().name), QStringLiteral("Custom A2 Sheet"));
        QCOMPARE(reader.activePlotTemplate().paperSize, irrigation::core::PaperSize::A2);
        QCOMPARE(reader.activePlotTemplate().keepFills, false);
        QCOMPARE(reader.importExportSettings().sourceUnit, irrigation::core::LengthUnit::Foot);
        QCOMPARE(QString::fromStdString(reader.importExportSettings().defaultLayer), QStringLiteral("SITE_IMPORT"));
        QCOMPARE(reader.importExportSettings().forcedUtmZone, 17);
        QCOMPARE(reader.pressureMarkerSettings().showBorder, false);
        QVERIFY(std::abs(reader.pressureMarkerSettings().offsetWorldM - 1.25) < 1e-6);
        QCOMPARE(reader.costingReportOptions().includeElectrical, false);
        QCOMPARE(reader.costingReportOptions().expandUsageXAssemblies, false);
    }

    void undoRedoInvalidatesLastDesignReport() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);

        // Seed reference catalog and build minimal connected AT-01 network
        auto* actSeed = window.findChild<QAction*>(QStringLiteral("actionToolsSeedCatalog"));
        QVERIFY(actSeed != nullptr);
        actSeed->trigger();
        QVERIFY(!window.projectService().currentProject().catalog.pipes.empty());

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

        // Run hydraulic design on valid connected network
        QVERIFY(window.runHydraulicDesign({}));
        QVERIFY(window.lastDesignReport().has_value());

        // Add an entity (creates undo step), run design again
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {2.0, 2.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        QVERIFY(window.runHydraulicDesign({}));
        QVERIFY(window.lastDesignReport().has_value());

        // Undo invalidates stale report and enables Redo
        QVERIFY(window.undoAction()->isEnabled());
        window.undoAction()->trigger();
        QVERIFY(!window.lastDesignReport().has_value());
        QVERIFY(window.redoAction()->isEnabled());

        // Redo keeps hydraulic report invalidated until re-run (applyMutation clears redo stack)
        window.redoAction()->trigger();
        QVERIFY(!window.lastDesignReport().has_value());
        QVERIFY(window.runHydraulicDesign({}));
        QVERIFY(window.lastDesignReport().has_value());
    }

    void atomicTiffAndWmfExportOverwritesWithoutTempFiles() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QImage red(16, 16, QImage::Format_ARGB32);
        red.fill(Qt::red);
        QImage blue(24, 12, QImage::Format_ARGB32);
        blue.fill(Qt::blue);

        const QString tifPath = tempDir.filePath(QStringLiteral("atomic.tif"));
        const QString wmfPath = tempDir.filePath(QStringLiteral("atomic.wmf"));
        QString err;

        QVERIFY2(irrigation::ui::saveRasterImageFile(red, irrigation::core::RasterImageFormat::Tiff, tifPath, &err),
                 qPrintable(err));
        QVERIFY2(irrigation::ui::saveRasterImageFile(blue, irrigation::core::RasterImageFormat::Tiff, tifPath, &err),
                 qPrintable(err));
        const QImage loadedTif = irrigation::ui::loadRasterImageFile(tifPath);
        QVERIFY(!loadedTif.isNull());
        QCOMPARE(loadedTif.width(), 24);
        QCOMPARE(loadedTif.height(), 12);
        QCOMPARE(loadedTif.pixelColor(4, 4).blue(), 255);
        QCOMPARE(loadedTif.pixelColor(4, 4).red(), 0);

        QVERIFY2(irrigation::ui::saveRasterImageFile(red, irrigation::core::RasterImageFormat::Wmf, wmfPath, &err),
                 qPrintable(err));
        QVERIFY2(irrigation::ui::saveRasterImageFile(blue, irrigation::core::RasterImageFormat::Wmf, wmfPath, &err),
                 qPrintable(err));
#ifdef _WIN32
        QVERIFY(!irrigation::ui::loadRasterImageFile(wmfPath).isNull());
#endif

        const QStringList leftovers = QDir(tempDir.path()).entryList({QStringLiteral("*.tmp")}, QDir::Files);
        QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QLatin1Char(','))));
    }

    void modifyDialogsRotateCopyArrayCopyOffsetDeleteType() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);

        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {4.0, 2.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        vp->selectEntities({rectId});

        // Rotate via dialog
        auto* actRotate = window.findChild<QAction*>(QStringLiteral("actionModifyRotate"));
        QVERIFY(actRotate != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("rotatePivotXSpin"))->setValue(0.0);
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("rotatePivotYSpin"))->setValue(0.0);
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("rotateAngleSpin"))->setValue(90.0);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        actRotate->trigger();
        const auto bRot = irrigation::core::computeEntityBounds(
            *window.projectService().currentProject().findEntity(rectId));
        QVERIFY(std::abs(bRot.width() - 2.0) < 1e-4);
        QVERIFY(std::abs(bRot.height() - 4.0) < 1e-4);

        // CopyArray via dialog (2 cols x 2 rows = 3 new copies -> total 4)
        auto* actArray = window.findChild<QAction*>(QStringLiteral("actionModifyCopyArray"));
        QVERIFY(actArray != nullptr);
        vp->selectEntities({rectId});
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QSpinBox*>(QStringLiteral("arrayColsSpin"))->setValue(2);
            dlg->findChild<QSpinBox*>(QStringLiteral("arrayRowsSpin"))->setValue(2);
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("arrayDxSpin"))->setValue(5.0);
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("arrayDySpin"))->setValue(6.0);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        actArray->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{4});

        // CopyOffset via dialog
        auto* actOffset = window.findChild<QAction*>(QStringLiteral("actionModifyCopyOffset"));
        QVERIFY(actOffset != nullptr);
        vp->selectEntities({rectId});
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            dlg->findChild<QDoubleSpinBox*>(QStringLiteral("offsetDistSpin"))->setValue(0.5);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        actOffset->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{5});

        // DeleteType via dialog (select all, delete Rectangle geometry kind -> 0 left)
        QVERIFY(vp->selectAllVisible());
        auto* actDelType = window.findChild<QAction*>(QStringLiteral("actionModifyDeleteType"));
        QVERIFY(actDelType != nullptr);
        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* kindCombo = dlg->findChild<QComboBox*>(QStringLiteral("deleteTypeKindCombo"));
            const int idx = kindCombo->findData(
                static_cast<int>(irrigation::core::GeometricPrimitiveKind::Rectangle));
            kindCombo->setCurrentIndex(idx);
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        actDelType->trigger();
        QCOMPARE(window.projectService().currentProject().entities.size(), std::size_t{0});
    }
};

QTEST_MAIN(TestUiInteractive)
#include "test_ui_interactive.moc"
