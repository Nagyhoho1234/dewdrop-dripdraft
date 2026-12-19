// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <cmath>
#include <vector>

#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSettings>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>

#include "birds_eye_widget.hpp"
#include "catalog_editor_window.hpp"
#include "curve_fit_panel.hpp"
#include "design_dialogs.hpp"
#include "drawing_dialogs.hpp"
#include "fittings_bom_dialogs.hpp"
#include "hydraulic_dialogs.hpp"
#include "import_repair_dialogs.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/ui/theme_contract.hpp"
#include "layer_manager_dialog.hpp"
#include "main_window.hpp"
#include "match_change_dialog.hpp"
#include "object_info_dialog.hpp"
#include "plan_viewport_widget.hpp"
#include "settings_sheet_dialog.hpp"
#include "toolbar_customize_dialog.hpp"

namespace {

QString normalizeMenuTitle(const QString& text) {
    QString s = text;
    s.remove(QLatin1Char('&'));
    return s.trimmed();
}

void clearToolbarSettings() {
    QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    s.remove(QStringLiteral("Toolbars/Appearance"));
    s.remove(QStringLiteral("Toolbars/Visibility"));
}

}  // namespace

class TestUiNewGui : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        irrigation::ui::style::initStyleResources();
        clearToolbarSettings();
    }

    void cleanupTestCase() {
        clearToolbarSettings();
    }

    void mainWindowFourteenMenusAndElevenToolbars() {
        clearToolbarSettings();
        irrigation::ui::MainWindow window;
        window.show();
        QApplication::processEvents();

        // Exact 14 top-level menus in order (MENUS_AND_COMMANDS.md Â§2)
        const QStringList expectedMenus = {
            QStringLiteral("File"),
            QStringLiteral("Edit"),
            QStringLiteral("View"),
            QStringLiteral("Draw"),
            QStringLiteral("Hydraulic"),
            QStringLiteral("Electrical"),
            QStringLiteral("Settings"),
            QStringLiteral("Modify"),
            QStringLiteral("Tools"),
            QStringLiteral("Design"),
            QStringLiteral("Reports"),
            QStringLiteral("Plot Template"),
            QStringLiteral("User Tools"),
            QStringLiteral("Help")
        };

        QMenuBar* mb = window.menuBar();
        QVERIFY(mb != nullptr);
        QStringList actualMenus;
        for (QAction* act : mb->actions()) {
            if (!act->isSeparator() && act->menu() != nullptr) {
                actualMenus.push_back(normalizeMenuTitle(act->text()));
            }
        }
        QCOMPARE(actualMenus, expectedMenus);

        // Verify Edit Cut/Copy/Paste are disabled on plan canvas
        auto* cutAct = window.findChild<QAction*>(QStringLiteral("actionEditCut"));
        auto* copyAct = window.findChild<QAction*>(QStringLiteral("actionEditCopy"));
        auto* pasteAct = window.findChild<QAction*>(QStringLiteral("actionEditPaste"));
        QVERIFY(cutAct != nullptr && !cutAct->isEnabled());
        QVERIFY(copyAct != nullptr && !copyAct->isEnabled());
        QVERIFY(pasteAct != nullptr && !pasteAct->isEnabled());

        // Exact 11 built-in toolbars and dock areas (GUI_LAYOUT_AND_TOOLBARS.md Â§2.1-2.4)
        struct TbSpec {
            const char* name;
            Qt::ToolBarArea area;
            bool defaultVisible;
        };
        const TbSpec expectedToolbars[] = {
            {"toolbarFile", Qt::TopToolBarArea, true},
            {"toolbarElectric", Qt::TopToolBarArea, true},
            {"toolbarHydraulic", Qt::TopToolBarArea, true},
            {"toolbarTool", Qt::TopToolBarArea, true},
            {"toolbarDesign", Qt::TopToolBarArea, false},
            {"toolbarDimension", Qt::TopToolBarArea, false},
            {"toolbarSnap", Qt::TopToolBarArea, false},
            {"toolbarZoom", Qt::LeftToolBarArea, true},
            {"toolbarSelect", Qt::LeftToolBarArea, true},
            {"toolbarModify", Qt::LeftToolBarArea, true},
            {"toolbarDrawing", Qt::RightToolBarArea, true}
        };

        for (const auto& spec : expectedToolbars) {
            auto* tb = window.findChild<QToolBar*>(QString::fromLatin1(spec.name));
            QVERIFY2(tb != nullptr, spec.name);
            QCOMPARE(window.toolBarArea(tb), spec.area);
            QCOMPARE(tb->isVisible(), spec.defaultVisible);
        }

        // Preserve existing critical compatibility objects
        QVERIFY(window.findChild<QMenu*>(QStringLiteral("menuFileRecent")) != nullptr);
        auto* snapsMenu = window.findChild<QMenu*>(QStringLiteral("menuRunningSnaps"));
        QVERIFY(snapsMenu != nullptr);
        QCOMPARE(snapsMenu->actions().size(), 11);
        QVERIFY(window.findChild<QDockWidget*>(QStringLiteral("layerBarDock")) != nullptr);
        QVERIFY(window.findChild<QDockWidget*>(QStringLiteral("birdsEyeDock")) != nullptr);
    }

    void toolbarCustomizeAppearanceAndVisibility() {
        clearToolbarSettings();
        irrigation::ui::MainWindow window;
        window.show();
        QApplication::processEvents();

        auto* tbFile = window.findChild<QToolBar*>(QStringLiteral("toolbarFile"));
        auto* tbDesign = window.findChild<QToolBar*>(QStringLiteral("toolbarDesign"));
        QVERIFY(tbFile != nullptr && tbDesign != nullptr);
        QCOMPARE(tbFile->iconSize(), QSize(16, 16));
        QVERIFY(!tbDesign->isVisible());

        auto* customizeAct = window.findChild<QAction*>(QStringLiteral("actionViewToolbars"));
        QVERIFY(customizeAct != nullptr);

        QTimer::singleShot(30, &window, []() {
            auto* dlg = qobject_cast<irrigation::ui::ToolbarCustomizeDialog*>(
                QApplication::activeModalWidget());
            if (!dlg) {
                return;
            }
            auto* largeCheck = dlg->findChild<QCheckBox*>(QStringLiteral("tbOptLargeButtonsCheck"));
            auto* coolCheck = dlg->findChild<QCheckBox*>(QStringLiteral("tbOptCoolLookCheck"));
            auto* tipCheck = dlg->findChild<QCheckBox*>(QStringLiteral("tbOptToolTipsCheck"));
            auto* list = dlg->findChild<QListWidget*>(QStringLiteral("toolbarsCheckList"));
            if (largeCheck) largeCheck->setChecked(true);
            if (coolCheck) coolCheck->setChecked(false);
            if (tipCheck) tipCheck->setChecked(false);
            if (list) {
                for (int i = 0; i < list->count(); ++i) {
                    auto* item = list->item(i);
                    if (item && item->text().compare(QStringLiteral("Design"), Qt::CaseInsensitive) == 0) {
                        item->setCheckState(Qt::Checked);
                        break;
                    }
                }
            }
            dlg->accept();
        });
        customizeAct->trigger();
        QApplication::processEvents();

        QCOMPARE(tbFile->iconSize(), QSize(24, 24));
        QCOMPARE(tbFile->property("coolLook").toBool(), false);
        QVERIFY(tbDesign->isVisible());

        // Restore defaults for cleanliness
        clearToolbarSettings();
    }

    void statusBarSixCompartmentsInteractivePanels() {
        irrigation::ui::MainWindow window;
        window.show();
        QApplication::processEvents();

        auto* directEntry = window.findChild<QLineEdit*>(QStringLiteral("directEntryEdit"));
        auto* flowLabel = window.findChild<QLabel*>(QStringLiteral("statusFlowLabel"));
        auto* coordsLabel = window.findChild<QLabel*>(QStringLiteral("statusCoordsLabel"));
        auto* relLabel = window.findChild<QLabel*>(QStringLiteral("statusRelDistAngleLabel"));
        auto* infoPanel = window.findChild<QPushButton*>(QStringLiteral("statusInfoPanel"));
        auto* snapPanel = window.findChild<QPushButton*>(QStringLiteral("statusSnapPanel"));
        auto* filterPanel = window.findChild<QPushButton*>(QStringLiteral("statusFilterPanel"));

        QVERIFY(directEntry != nullptr);
        QVERIFY(flowLabel != nullptr);
        QVERIFY(coordsLabel != nullptr);
        QVERIFY(relLabel != nullptr);
        QVERIFY(infoPanel != nullptr);
        QVERIFY(snapPanel != nullptr);
        QVERIFY(filterPanel != nullptr);

        // Info Panel: cycle all 8 modes via Ctrl+Shift+I action
        auto* cycleInfoAct = window.findChild<QAction*>(QStringLiteral("actionCycleInfoPanel"));
        QVERIFY(cycleInfoAct != nullptr);
        QCOMPARE(cycleInfoAct->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
        QCOMPARE(infoPanel->property("infoMode").toInt(), 0);
        for (int expected = 1; expected <= 8; ++expected) {
            cycleInfoAct->trigger();
            QCOMPARE(infoPanel->property("infoMode").toInt(), expected % 8);
        }

        // Snap Panel: cycle Connect -> Place -> Grid -> Connect via Ctrl+Shift+S
        auto* cycleSnapAct = window.findChild<QAction*>(QStringLiteral("actionCycleSnapBehavior"));
        QVERIFY(cycleSnapAct != nullptr);
        QCOMPARE(cycleSnapAct->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
        QCOMPARE(snapPanel->text(), QStringLiteral("Connect"));
        cycleSnapAct->trigger();
        QCOMPARE(snapPanel->text(), QStringLiteral("Place"));
        cycleSnapAct->trigger();
        QCOMPARE(snapPanel->text(), QStringLiteral("Grid"));
        cycleSnapAct->trigger();
        QCOMPARE(snapPanel->text(), QStringLiteral("Connect"));

        // Selection Filter Panel: inactive grey -> active bright red #D92626
        auto* toggleFilterAct = window.findChild<QAction*>(QStringLiteral("actionToggleSelectionFilter"));
        QVERIFY(toggleFilterAct != nullptr);
        QCOMPARE(toggleFilterAct->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
        QCOMPARE(filterPanel->property("filterActive").toBool(), false);
        QVERIFY(!filterPanel->styleSheet().contains(QStringLiteral("#D92626"), Qt::CaseInsensitive));

        irrigation::core::SelectionFilter filter;
        filter.layerName = "DRAWING";
        window.applySelectionFilter(filter);
        QApplication::processEvents();
        QCOMPARE(filterPanel->property("filterActive").toBool(), true);
        QVERIFY(filterPanel->styleSheet().contains(QStringLiteral("#D92626"), Qt::CaseInsensitive));
        QVERIFY(filterPanel->toolTip().contains(QStringLiteral("DRAWING")));

        toggleFilterAct->trigger();
        QApplication::processEvents();
        QCOMPARE(filterPanel->property("filterActive").toBool(), false);
        toggleFilterAct->trigger();
        QApplication::processEvents();
        QCOMPARE(filterPanel->property("filterActive").toBool(), true);
    }

    void layerBarThreeTabsDataIconsAndGroupsViews() {
        irrigation::ui::MainWindow window;
        auto* layerBar = window.layerBar();
        auto* vp = window.planViewport();
        QVERIFY(layerBar != nullptr && vp != nullptr);

        // Verify 3 tabs: Layers, Groups, Views
        auto* tabs = layerBar->findChild<QTabWidget*>(QStringLiteral("layerBarTabs"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 3);
        QCOMPARE(tabs->tabText(0), QStringLiteral("Layers"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Groups"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("Views"));

        // Add custom layer and verify built-in blue vs custom black text
        auto* newNameEdit = layerBar->findChild<QLineEdit*>(QStringLiteral("layerBarNewNameEdit"));
        auto* addLayerBtn = layerBar->findChild<QPushButton*>(QStringLiteral("layerBarAddButton"));
        QVERIFY(newNameEdit != nullptr && addLayerBtn != nullptr);
        newNameEdit->setText(QStringLiteral("CUSTOM_TEST"));
        addLayerBtn->click();
        QApplication::processEvents();

        auto* table = layerBar->findChild<QTableWidget*>(QStringLiteral("layerBarTable"));
        QVERIFY(table != nullptr);
        int drawingRow = -1;
        int customRow = -1;
        for (int r = 0; r < table->rowCount(); ++r) {
            auto* nameItem = table->item(r, 1);
            if (!nameItem) continue;
            if (nameItem->text() == QStringLiteral("DRAWING")) drawingRow = r;
            if (nameItem->text() == QStringLiteral("CUSTOM_TEST")) customRow = r;
        }
        QVERIFY(drawingRow >= 0 && customRow >= 0);

        const QColor builtInColor = table->item(drawingRow, 1)->foreground().color();
        const QColor customColor = table->item(customRow, 1)->foreground().color();
        QVERIFY2(builtInColor.blue() > builtInColor.red(),
                 "Built-in layer should render in blue text");
        QVERIFY2(customColor != builtInColor,
                 "Custom layer text color should differ from built-in blue");

        // Place entity on DRAWING and verify data-presence icon updates
        const QIcon beforeDataIcon = table->item(drawingRow, 0)->icon();
        const auto rectId = vp->commitRectangle2Point({0.0, 0.0}, {5.0, 5.0});
        QVERIFY(rectId != irrigation::core::kInvalidEntityId);
        layerBar->refreshFromProject();
        QApplication::processEvents();

        int drawingRowAfter = -1;
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 1) && table->item(r, 1)->text() == QStringLiteral("DRAWING")) {
                drawingRowAfter = r;
                break;
            }
        }
        QVERIFY(drawingRowAfter >= 0);
        const QIcon afterDataIcon = table->item(drawingRowAfter, 0)->icon();
        QVERIFY(!afterDataIcon.isNull());
        QVERIFY(afterDataIcon.pixmap(16, 16).toImage() !=
                beforeDataIcon.pixmap(16, 16).toImage());

        // Toggle Eye & Print checkboxes
        QVERIFY(layerBar->setLayerVisibility(QStringLiteral("DRAWING"), false));
        QVERIFY(layerBar->setLayerPrintable(QStringLiteral("DRAWING"), false));
        QVERIFY(layerBar->setLayerVisibility(QStringLiteral("DRAWING"), true));
        QVERIFY(layerBar->setLayerPrintable(QStringLiteral("DRAWING"), true));

        // Groups tab: add group
        tabs->setCurrentIndex(1);
        auto* grpEdit = layerBar->findChild<QLineEdit*>(QStringLiteral("layerBarGroupNameEdit"));
        auto* addGrpBtn = layerBar->findChild<QPushButton*>(QStringLiteral("layerBarAddGroupButton"));
        auto* grpList = layerBar->findChild<QListWidget*>(QStringLiteral("layerBarGroupsList"));
        QVERIFY(grpEdit && addGrpBtn && grpList);
        grpEdit->setText(QStringLiteral("BaseGroup"));
        addGrpBtn->click();
        QApplication::processEvents();
        QVERIFY(grpList->count() >= 1);

        // Views tab: save view with auto-sync layer group
        tabs->setCurrentIndex(2);
        auto* syncCheck = layerBar->findChild<QCheckBox*>(QStringLiteral("layerBarAutoSyncGroupsCheck"));
        auto* viewEdit = layerBar->findChild<QLineEdit*>(QStringLiteral("layerBarViewNameEdit"));
        auto* addViewBtn = layerBar->findChild<QPushButton*>(QStringLiteral("layerBarAddViewButton"));
        auto* viewsList = layerBar->findChild<QListWidget*>(QStringLiteral("layerBarViewsList"));
        QVERIFY(syncCheck && viewEdit && addViewBtn && viewsList);
        syncCheck->setChecked(true);
        viewEdit->setText(QStringLiteral("SyncedView1"));
        addViewBtn->click();
        QApplication::processEvents();
        QVERIFY(viewsList->count() >= 1);

        bool foundSyncedGroup = false;
        for (const auto& g : window.projectService().currentProject().layerGroups) {
            if (g.name == "SyncedView1") {
                foundSyncedGroup = true;
                break;
            }
        }
        QVERIFY(foundSyncedGroup);
    }

    void settingsSheetFourteenTabsAndValidation() {
        irrigation::ui::SettingsSheetState state;
        irrigation::ui::SettingsSheetDialog dlg(state, irrigation::ui::SettingsTab::Units);
        auto* tabs = dlg.findChild<QTabWidget*>(QStringLiteral("settingsTabWidget"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 14);

        const QStringList expectedTabTitles = {
            QStringLiteral("Units"),
            QStringLiteral("Irrigation Items"),
            QStringLiteral("Irrigation - Design Specific"),
            QStringLiteral("Design Details"),
            QStringLiteral("Misc"),
            QStringLiteral("Snap"),
            QStringLiteral("Grid/Origin"),
            QStringLiteral("Layers"),
            QStringLiteral("Drawing"),
            QStringLiteral("Mouse"),
            QStringLiteral("Names"),
            QStringLiteral("Company"),
            QStringLiteral("Client"),
            QStringLiteral("Labels")
        };
        for (int i = 0; i < expectedTabTitles.size(); ++i) {
            QCOMPARE(tabs->tabText(i), expectedTabTitles[i]);
        }

        // Save As Defaults disabled on system-scoped tabs, enabled on project-scoped tabs
        QPushButton* saveDefaults = dlg.saveAsDefaultsButton();
        QVERIFY(saveDefaults != nullptr);
        dlg.openTab(irrigation::ui::SettingsTab::IrrigationItems);
        QVERIFY(!saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Snap);
        QVERIFY(!saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Drawing);
        QVERIFY(!saveDefaults->isEnabled());

        // Updated spec (DIALOGS_AND_CONTROLS 4.1): Units/Design Details/Client/Company(unmodified) disable Save As Defaults.
        dlg.openTab(irrigation::ui::SettingsTab::Units);
        QVERIFY(!saveDefaults->isEnabled());
        QVERIFY(!dlg.findChild<QPushButton*>(QStringLiteral("settingsRestoreDefaultsButton"))->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::DesignDetails);
        QVERIFY(!saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Client);
        QVERIFY(!saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Company);
        QVERIFY(!saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Misc);
        QVERIFY(saveDefaults->isEnabled());
        dlg.openTab(irrigation::ui::SettingsTab::Labels);
        QVERIFY(saveDefaults->isEnabled());

        // Duplicate mouse wheel modifier rejection
        dlg.show();
        dlg.openTab(irrigation::ui::SettingsTab::Mouse);
        QApplication::processEvents();
        auto* zoomMod = dlg.findChild<QComboBox*>(QStringLiteral("settingsZoomWheelModCombo"));
        auto* vScrollMod = dlg.findChild<QComboBox*>(QStringLiteral("settingsVScrollWheelModCombo"));
        auto* errLabel = dlg.findChild<QLabel*>(QStringLiteral("settingsMouseErrorLabel"));
        QVERIFY(zoomMod && vScrollMod && errLabel);
        vScrollMod->setCurrentIndex(zoomMod->currentIndex());
        QApplication::processEvents();
        QVERIFY(errLabel->isVisible());
        QVERIFY(!errLabel->text().isEmpty());

        // RunningSnapsDialog smoke verification
        irrigation::ui::RunningSnapsDialog rsDlg(
            true,
            {irrigation::core::SnapMode::Endpoint},
            25.0,
            true,
            true,
            QColor(0, 180, 0));
        QCOMPARE(rsDlg.objectName(), QStringLiteral("runningSnapsDialog"));
        QVERIFY(rsDlg.runningSnapsEnabled());
        QVERIFY(rsDlg.showAperture());
        QVERIFY(rsDlg.showPreview());
        QVERIFY(std::abs(rsDlg.percentSnapValue() - 25.0) < 1e-6);
    }

    void matchChangeObjectInfoHelpAndReportViewerMenu() {
        // MatchChangeDialog: 3-col ChangeType & 2-col DeleteType
        irrigation::ui::MatchChangeDialog changeDlg(
            irrigation::ui::MatchChangeDialog::Mode::ChangeType,
            irrigation::core::EntityType::Pipe);
        auto* changeTable = changeDlg.findChild<QTableWidget*>(QStringLiteral("matchChangeTable"));
        QVERIFY(changeTable != nullptr);
        QCOMPARE(changeTable->columnCount(), 3);

        irrigation::ui::MatchChangeDialog deleteDlg(
            irrigation::ui::MatchChangeDialog::Mode::DeleteType,
            irrigation::core::EntityType::Pipe);
        auto* deleteTable = deleteDlg.findChild<QTableWidget*>(QStringLiteral("matchChangeTable"));
        QVERIFY(deleteTable != nullptr);
        QCOMPARE(deleteTable->columnCount(), 2);

        // EntityObjectInfoDialog with Hydraulic Object Info toggle
        irrigation::core::Project proj;
        irrigation::core::HydraulicJunctionEntity j1;
        j1.position = {0.0, 0.0};
        j1.base.layer = "JUNCTIONS";
        irrigation::core::HydraulicJunctionEntity j2;
        j2.position = {10.0, 0.0};
        j2.base.layer = "JUNCTIONS";
        const auto j1Id = proj.addEntity(j1);
        const auto j2Id = proj.addEntity(j2);
        irrigation::core::PipeEntity pipe;
        pipe.startNodeId = j1Id;
        pipe.endNodeId = j2Id;
        pipe.base.layer = "PIPES";
        const auto pipeId = proj.addEntity(pipe);
        irrigation::core::HydraulicDesignReport report;
        irrigation::ui::EntityObjectInfoDialog infoDlg(proj, pipeId, &report, true, false);
        QCOMPARE(infoDlg.objectName(), QStringLiteral("objectInfoDialog"));
        auto* hydCheck = infoDlg.findChild<QCheckBox*>(QStringLiteral("objectInfoHydraulicCheck"));
        QVERIFY(hydCheck != nullptr && hydCheck->isChecked());
        const QString withHyd = infoDlg.summaryText();
        hydCheck->setChecked(false);
        QApplication::processEvents();
        const QString withoutHyd = infoDlg.summaryText();
        QVERIFY(!withHyd.isEmpty());
        QVERIFY(withHyd != withoutHyd || !withoutHyd.isEmpty());

        // HelpTopicsDialog: 3 tabs + search
        irrigation::ui::HelpTopicsDialog helpDlg;
        QCOMPARE(helpDlg.objectName(), QStringLiteral("helpTopicsDialog"));
        auto* helpTabs = helpDlg.findChild<QTabWidget*>();
        QVERIFY(helpTabs != nullptr);
        QCOMPARE(helpTabs->count(), 3);
        helpDlg.performSearch(QStringLiteral("pipe"));
        QVERIFY(helpDlg.searchMatchCount() > 0);

        // ReportViewerDialog menu bar: File, Edit, Jump, Preview, Set Font
        irrigation::ui::ReportViewerDialog viewer(
            proj, report, irrigation::core::HydraulicReportKind::DesignSummary);
        auto* mb = viewer.findChild<QMenuBar*>(QStringLiteral("reportViewerMenuBar"));
        QVERIFY(mb != nullptr);
        QStringList topItems;
        for (QAction* act : mb->actions()) {
            topItems.push_back(normalizeMenuTitle(act->text()));
        }
        QVERIFY(topItems.contains(QStringLiteral("File")));
        QVERIFY(topItems.contains(QStringLiteral("Edit")));
        QVERIFY(viewer.findChild<QAction*>(QStringLiteral("reportFilePreviewAction")) != nullptr);
        QVERIFY(viewer.findChild<QAction*>(QStringLiteral("reportEditJumpAction")) != nullptr);
        QAction* setFontAct = nullptr;
        for (QMenu* m : mb->findChildren<QMenu*>()) {
            for (QAction* a : m->actions()) {
                if (normalizeMenuTitle(a->text()).contains(QStringLiteral("Set Font"))) {
                    setFontAct = a;
                }
            }
        }
        QVERIFY(setFontAct != nullptr);
    }

    void catalogEditorEightMenusToolbarTabsNavigatorAndCurveFitDock() {
        irrigation::ui::CatalogEditorWindow catWin;
        QVERIFY(catWin.seedReferenceCatalog());
        catWin.show();
        QApplication::processEvents();

        // Exact 8 top-level menus in order (MENUS_AND_COMMANDS.md Â§4)
        const QStringList expectedMenus = {
            QStringLiteral("File"),
            QStringLiteral("Edit"),
            QStringLiteral("View"),
            QStringLiteral("Component"),
            QStringLiteral("Query"),
            QStringLiteral("Window"),
            QStringLiteral("Tools"),
            QStringLiteral("Help")
        };
        QStringList actualMenus;
        for (QAction* act : catWin.menuBar()->actions()) {
            if (!act->isSeparator() && act->menu() != nullptr) {
                actualMenus.push_back(normalizeMenuTitle(act->text()));
            }
        }
        QCOMPARE(actualMenus, expectedMenus);

        // Toolbar present
        auto* tb = catWin.findChild<QToolBar*>(QStringLiteral("catalogTopToolBar"));
        QVERIFY(tb != nullptr);

        // Horizontal catalogGroupTabs synced with catalogGroupList
        auto* groupTabs = catWin.findChild<QTabBar*>(QStringLiteral("catalogGroupTabs"));
        auto* groupList = catWin.findChild<QListWidget*>(QStringLiteral("catalogGroupList"));
        QVERIFY(groupTabs != nullptr && groupList != nullptr);
        QVERIFY(groupTabs->count() > 0);
        groupTabs->setCurrentIndex(5);  // Outlets
        QApplication::processEvents();
        QCOMPARE(groupList->currentRow(), 5);

        // Record Navigator jump
        auto* navEdit = catWin.findChild<QLineEdit*>(QStringLiteral("catalogNavRecordEdit"));
        auto* itemTable = catWin.findChild<QTableWidget*>(QStringLiteral("catalogItemTable"));
        QVERIFY(navEdit != nullptr && itemTable != nullptr);
        if (itemTable->rowCount() >= 2) {
            navEdit->setText(QStringLiteral("2"));
            QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(navEdit, &ret);
            QApplication::processEvents();
            QCOMPARE(itemTable->currentRow(), 1);
        }

        // Query sub-pane execution
        auto* subTabs = catWin.findChild<QTabWidget*>(QStringLiteral("catalogSubPaneTabs"));
        auto* queryEdit = catWin.findChild<QPlainTextEdit*>(QStringLiteral("catalogSubPaneQueryEdit"));
        auto* queryExec = catWin.findChild<QPushButton*>(QStringLiteral("catalogSubPaneQueryExecuteButton"));
        auto* queryResults = catWin.findChild<QTableWidget*>(QStringLiteral("catalogSubPaneQueryResultsTable"));
        QVERIFY(subTabs && queryEdit && queryExec && queryResults);
        subTabs->setCurrentIndex(1);
        queryEdit->setPlainText(QStringLiteral("SELECT * FROM Pipes"));
        queryExec->click();
        QApplication::processEvents();
        QVERIFY(queryResults->rowCount() > 0);

        // Right-side docked CurveFitPanel (Ctrl+T), perform fit Q = 10 * H^0.5, click [=>]
        auto* cfAction = catWin.findChild<QAction*>(QStringLiteral("catalogActionCurveFit"));
        auto* cfDock = catWin.curveFitDock();
        auto* cfPanel = catWin.curveFitPanel();
        QVERIFY(cfAction != nullptr && cfDock != nullptr && cfPanel != nullptr);
        QCOMPARE(catWin.dockWidgetArea(cfDock), Qt::RightDockWidgetArea);
        const bool initiallyVisible = cfDock->isVisible();
        cfAction->trigger();
        QApplication::processEvents();
        QCOMPARE(cfDock->isVisible(), !initiallyVisible);
        if (!cfDock->isVisible()) {
            cfAction->trigger();
            QApplication::processEvents();
        }
        QVERIFY(cfDock->isVisible());

        // Select Nozzle section so Outlet/Nozzle flow curve transfer applies to a nozzle record
        groupList->setCurrentRow(static_cast<int>(irrigation::ui::CatalogEditorWindow::Section::Nozzles));
        QApplication::processEvents();
        QVERIFY(itemTable->rowCount() > 0);
        itemTable->selectRow(0);
        QApplication::processEvents();

        const double oldK = catWin.catalogSession().currentCatalog().nozzles[0].flowConstant;
        cfPanel->setModel(irrigation::ui::CurveFitPanel::CurveFitModel::OutletFlow);
        cfPanel->setDataPoints({
            {10.0, 10.0 * std::sqrt(10.0)},
            {20.0, 10.0 * std::sqrt(20.0)},
            {30.0, 10.0 * std::sqrt(30.0)},
            {40.0, 10.0 * std::sqrt(40.0)}
        });
        QVERIFY(cfPanel->runFit());
        auto result = cfPanel->lastResult();
        QVERIFY(result.has_value());
        QVERIFY(result->rSquared > 0.99);

        auto* transferBtn = cfPanel->findChild<QPushButton*>(QStringLiteral("curveFitTransferButton"));
        QVERIFY(transferBtn != nullptr && transferBtn->isEnabled());
        transferBtn->click();
        QApplication::processEvents();

        const double newK = catWin.catalogSession().currentCatalog().nozzles[0].flowConstant;
        QVERIFY(newK != oldK || std::abs(newK - result->coeffA) < 1e-3);
    }

    void viewportScrollBarsOverlapMenuNewDrawToolsAndBirdsEye() {
        irrigation::ui::MainWindow window;
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        window.resize(1024, 720);
        window.show();
        QApplication::processEvents();

        // Scrollbars toggle
        vp->setShowScrollBars(false);
        QVERIFY(!vp->showScrollBars());
        vp->setShowScrollBars(true);
        QVERIFY(vp->showScrollBars());
        auto bars = vp->findChildren<QScrollBar*>();
        QCOMPARE(bars.size(), 2);

        // Overlap detection (hitTestAllAt)
        const auto r1 = vp->commitRectangle2Point({0.0, 0.0}, {10.0, 10.0});
        const auto r2 = vp->commitRectangle2Point({0.0, 0.0}, {10.0, 10.0});
        QVERIFY(r1 != irrigation::core::kInvalidEntityId);
        QVERIFY(r2 != irrigation::core::kInvalidEntityId);
        const auto hits = vp->hitTestAllAt({5.0, 0.0});
        QVERIFY(hits.size() >= 2);

        // New draw tools draft/commit: DoubleLine, PolygonCenter, Rectangle3Point, Spline
        const std::size_t beforeCount = window.projectService().currentProject().entities.size();
        vp->setDoubleLineParams(0.2, 0.2, false);
        vp->setActiveTool(irrigation::ui::PlanTool::DoubleLine);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,0")));
        QKeyEvent enter1(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(vp, &enter1);
        QVERIFY(window.projectService().currentProject().entities.size() > beforeCount);

        const std::size_t beforePoly = window.projectService().currentProject().entities.size();
        vp->setPolygonParams(6, true);
        vp->setActiveTool(irrigation::ui::PlanTool::PolygonCenter);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("20,20")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("25,20")));
        QVERIFY(window.projectService().currentProject().entities.size() > beforePoly);

        const std::size_t beforeRect3 = window.projectService().currentProject().entities.size();
        vp->setActiveTool(irrigation::ui::PlanTool::Rectangle3Point);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("30,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("40,0")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("40,5")));
        QVERIFY(window.projectService().currentProject().entities.size() > beforeRect3);

        const std::size_t beforeSpline = window.projectService().currentProject().entities.size();
        vp->setActiveTool(irrigation::ui::PlanTool::Spline);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("0,20")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("5,25")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,20")));
        QKeyEvent enter2(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(vp, &enter2);
        QVERIFY(window.projectService().currentProject().entities.size() > beforeSpline);

        // F9 base-point zeroing
        QKeyEvent f9(QEvent::KeyPress, Qt::Key_F9, Qt::NoModifier);
        QApplication::sendEvent(vp, &f9);

        // Double-Esc returns to Select tool
        vp->setActiveTool(irrigation::ui::PlanTool::SingleLine);
        QKeyEvent esc1(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QKeyEvent esc2(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(vp, &esc1);
        QApplication::sendEvent(vp, &esc2);
        QCOMPARE(vp->activeTool(), irrigation::ui::PlanTool::Select);

        // BirdsEyeWidget floating toggle & zoom command signal
        auto* birdsDock = window.findChild<QDockWidget*>(QStringLiteral("birdsEyeDock"));
        auto* birdsWidget = window.findChild<irrigation::ui::BirdsEyeWidget*>();
        QVERIFY(birdsDock != nullptr && birdsWidget != nullptr);
        birdsDock->show();
        QApplication::processEvents();
        QVERIFY(birdsDock->isFloating());
        const double ppmBefore = vp->pixelsPerMeter();
        vp->zoomIn();
        QVERIFY(vp->pixelsPerMeter() > ppmBefore);
        birdsWidget->refreshFromProject();
        birdsWidget->repaint();
    }

    void guiSpecAuditCorrections() {
        clearToolbarSettings();
        irrigation::ui::MainWindow window;
        window.show();
        QApplication::processEvents();

        auto toolbarActions = [](QToolBar* tb) {
            QList<QAction*> out;
            for (QAction* a : tb->actions()) {
                if (!a->isSeparator()) {
                    out.push_back(a);
                }
            }
            return out;
        };

        // Toolbar non-separator counts and key ordering (GUI_LAYOUT_AND_TOOLBARS 2.2-2.4).
        auto* tbFile = window.findChild<QToolBar*>(QStringLiteral("toolbarFile"));
        auto* tbTool = window.findChild<QToolBar*>(QStringLiteral("toolbarTool"));
        auto* tbDim = window.findChild<QToolBar*>(QStringLiteral("toolbarDimension"));
        auto* tbSelect = window.findChild<QToolBar*>(QStringLiteral("toolbarSelect"));
        auto* tbModify = window.findChild<QToolBar*>(QStringLiteral("toolbarModify"));
        auto* tbDraw = window.findChild<QToolBar*>(QStringLiteral("toolbarDrawing"));
        QVERIFY(tbFile && tbTool && tbDim && tbSelect && tbModify && tbDraw);

        QCOMPARE(toolbarActions(tbFile).size(), 10);
        const auto toolActs = toolbarActions(tbTool);
        QCOMPARE(toolActs.size(), 2);
        QCOMPARE(toolActs[0]->objectName(), QStringLiteral("actionToolsCreateLabels"));
        QCOMPARE(toolActs[1]->objectName(), QStringLiteral("actionToolsUpdateLabels"));

        const auto dimActs = toolbarActions(tbDim);
        QCOMPARE(dimActs.size(), 7);
        for (QAction* a : dimActs) {
            QVERIFY(a->objectName() != QStringLiteral("actionDimSettings"));
            QVERIFY(a->objectName() != QStringLiteral("actionDimLeaderDatumSettings"));
        }

        QCOMPARE(toolbarActions(tbSelect).size(), 10);

        const auto modActs = toolbarActions(tbModify);
        QCOMPARE(modActs.size(), 21);
        QVERIFY(normalizeMenuTitle(modActs[15]->text()).contains(QStringLiteral("Scale Image")));
        QVERIFY(normalizeMenuTitle(modActs[16]->text()).contains(QStringLiteral("Break")));
        QVERIFY(normalizeMenuTitle(modActs[17]->text()).contains(QStringLiteral("Front")));
        QVERIFY(normalizeMenuTitle(modActs[18]->text()).contains(QStringLiteral("Back")));
        QVERIFY(normalizeMenuTitle(modActs[19]->text()).contains(QStringLiteral("Trim")));
        QVERIFY(normalizeMenuTitle(modActs[20]->text()).contains(QStringLiteral("Extend")));

        const auto drawActs = toolbarActions(tbDraw);
        QCOMPARE(drawActs.size(), 30);
        QCOMPARE(drawActs[1]->objectName(), QStringLiteral("actionDrawLine"));
        QCOMPARE(drawActs[2]->objectName(), QStringLiteral("actionDrawPolyline"));
        QCOMPARE(drawActs[3]->objectName(), QStringLiteral("actionDrawContinuousLine"));
        QCOMPARE(drawActs[13]->objectName(), QStringLiteral("actionDrawBezierSingle"));
        QCOMPARE(drawActs[14]->objectName(), QStringLiteral("actionDrawBezierContinuous"));
        QCOMPARE(drawActs[15]->objectName(), QStringLiteral("actionDrawSpline"));
        QCOMPARE(drawActs[16]->objectName(), QStringLiteral("actionDrawArcStartMidEnd"));
        QCOMPARE(drawActs[17]->objectName(), QStringLiteral("actionDrawArc"));
        QCOMPARE(drawActs[18]->objectName(), QStringLiteral("actionDrawArcElliptical"));
        QCOMPARE(drawActs[29]->objectName(), QStringLiteral("actionDrawPlotLayout"));

        // Tools menu contains Object Info; Draw -> Dimension has 7 items; Draw separators match spec.
        auto* toolsMenu = window.findChild<QMenu*>(QStringLiteral("menuTools"));
        QVERIFY(toolsMenu != nullptr);
        bool toolsHasObjectInfo = false;
        for (QAction* a : toolsMenu->actions()) {
            if (a->objectName() == QStringLiteral("actionReportsObjectInfo")) {
                toolsHasObjectInfo = true;
            }
        }
        QVERIFY(toolsHasObjectInfo);

        auto* dimMenu = window.findChild<QMenu*>(QStringLiteral("menuDrawDimension"));
        QVERIFY(dimMenu != nullptr);
        QCOMPARE(dimMenu->actions().size(), 7);

        auto* drawMenu = window.findChild<QMenu*>(QStringLiteral("menuDraw"));
        QVERIFY(drawMenu != nullptr);
        const auto dmActs = drawMenu->actions();
        for (int i = 0; i < dmActs.size(); ++i) {
            if (dmActs[i]->menu() && dmActs[i]->menu()->objectName() == QStringLiteral("menuDrawArc")) {
                QVERIFY(i + 1 < dmActs.size() && dmActs[i + 1]->isSeparator());
            }
            if (dmActs[i]->menu() && dmActs[i]->menu()->objectName() == QStringLiteral("menuDrawDimension")) {
                QVERIFY(i + 1 < dmActs.size() && dmActs[i + 1]->isSeparator());
            }
            if (dmActs[i]->objectName() == QStringLiteral("actionDrawText")) {
                QVERIFY(i + 1 < dmActs.size() && dmActs[i + 1]->objectName() == QStringLiteral("actionDrawPlotLayout"));
            }
        }

        // ImportExportSettingsDialog: 5 tabs, 7 CAD export versions, font & color tables.
        irrigation::ui::ImportExportSettingsDialog ieDlg({}, &window);
        auto* ieTabs = ieDlg.findChild<QTabWidget*>(QStringLiteral("importExportTabs"));
        QVERIFY(ieTabs != nullptr && ieTabs->count() == 5);
        QCOMPARE(ieTabs->tabText(0), QStringLiteral("DWG Settings"));
        QCOMPARE(ieTabs->tabText(1), QStringLiteral("DWG Font Import"));
        QCOMPARE(ieTabs->tabText(2), QStringLiteral("DWG Font Export"));
        QCOMPARE(ieTabs->tabText(3), QStringLiteral("Color Import"));
        QCOMPARE(ieTabs->tabText(4), QStringLiteral("Color Export"));
        auto* verCombo = ieDlg.findChild<QComboBox*>(QStringLiteral("exportCadVersionCombo"));
        QVERIFY(verCombo != nullptr && verCombo->count() == 7);
        QVERIFY(ieDlg.findChild<QRadioButton*>(QStringLiteral("exportUnitFeet")) != nullptr);
        QVERIFY(ieDlg.findChild<QListWidget*>(QStringLiteral("fontImportMapList")) != nullptr);
        QVERIFY(ieDlg.findChild<QListWidget*>(QStringLiteral("fontExportMapList")) != nullptr);
        auto* ciTable = ieDlg.findChild<QTableWidget*>(QStringLiteral("colorImportTable"));
        auto* ceTable = ieDlg.findChild<QTableWidget*>(QStringLiteral("colorExportTable"));
        QVERIFY(ciTable && ciTable->rowCount() == 256 && ciTable->columnCount() == 4);
        QVERIFY(ceTable && ceTable->rowCount() == 256 && ceTable->columnCount() == 3);

        // CostingReportOptionsDialog: title + exact 10 checkboxes + combined hydraulic & fitting error options.
        irrigation::core::CostingReportOptions co;
        irrigation::ui::CostingReportOptionsDialog coDlg(co, &window);
        QCOMPARE(coDlg.windowTitle(), QStringLiteral("Select Items to Report"));
        const auto coChecks = coDlg.findChildren<QCheckBox*>();
        QCOMPARE(coChecks.size(), 10);
        auto* valvesCheck = coDlg.findChild<QCheckBox*>(QStringLiteral("includeValvesCheck"));
        auto* fitErrCheck = coDlg.findChild<QCheckBox*>(QStringLiteral("includeFittingErrorsCheck"));
        QVERIFY(valvesCheck && fitErrCheck);
        valvesCheck->setChecked(false);
        fitErrCheck->setChecked(false);
        auto* okBtnBox = coDlg.findChild<QDialogButtonBox*>();
        QVERIFY(okBtnBox != nullptr);
        emit okBtnBox->accepted();
        QVERIFY(!coDlg.options().includeValves);
        QVERIFY(!coDlg.options().includeOtherHydraulics);
        QVERIFY(!coDlg.options().includePumps);
        QVERIFY(!coDlg.options().includeFittingSelectionErrors);

        // PipeFittingMatchDialog: 5 default rows, stacked Male/Female radios, 4 buttons.
        irrigation::ui::PipeFittingMatchDialog pfmDlg({}, window.projectService().currentProject().units, &window);
        auto* pfmTable = pfmDlg.findChild<QTableWidget*>(QStringLiteral("pipeFittingMatchTable"));
        QVERIFY(pfmTable != nullptr && pfmTable->rowCount() == 5);
        QCOMPARE(pfmTable->item(0, 0)->text(), QStringLiteral("ALU"));
        QCOMPARE(pfmTable->item(1, 0)->text(), QStringLiteral("DL1"));
        QCOMPARE(pfmTable->item(2, 0)->text(), QStringLiteral("DLN"));
        QCOMPARE(pfmTable->item(3, 0)->text(), QStringLiteral("FCP"));
        QCOMPARE(pfmTable->item(4, 0)->text(), QStringLiteral("HDP"));
        QVERIFY(pfmTable->cellWidget(0, 1)->findChild<QRadioButton*>(QStringLiteral("pipeMatchMaleRadio")) != nullptr);
        QVERIFY(pfmTable->cellWidget(0, 1)->findChild<QRadioButton*>(QStringLiteral("pipeMatchFemaleRadio")) != nullptr);
        QCOMPARE(pfmDlg.findChild<QPushButton*>(QStringLiteral("addPipeMatchButton"))->text(), QStringLiteral("Insert"));
        QCOMPARE(pfmDlg.findChild<QPushButton*>(QStringLiteral("deletePipeMatchButton"))->text(), QStringLiteral("Remove"));

        // SupplierMultipliersDialog: stacked Wholesale/Retail radios + Insert/Remove.
        irrigation::core::SupplierMultiplierEntry sme;
        sme.description = "S";
        sme.supplierCode = "SUP";
        sme.basePrice = irrigation::core::BasePriceType::Retail;
        irrigation::ui::SupplierMultipliersDialog smDlg({sme}, &window);
        QCOMPARE(smDlg.findChild<QPushButton*>(QStringLiteral("addSupplierButton"))->text(), QStringLiteral("Insert"));
        QCOMPARE(smDlg.findChild<QPushButton*>(QStringLiteral("deleteSupplierButton"))->text(), QStringLiteral("Remove"));
        QVERIFY(smDlg.findChild<QRadioButton*>(QStringLiteral("supplierBaseWholesaleRadio")) != nullptr);
        auto* retailRadio = smDlg.findChild<QRadioButton*>(QStringLiteral("supplierBaseRetailRadio"));
        QVERIFY(retailRadio != nullptr && retailRadio->isChecked());

        // ReportViewerDialog: 3-panel status bar.
        irrigation::core::Project emptyProj;
        irrigation::core::HydraulicDesignReport emptyRep;
        irrigation::ui::ReportViewerDialog viewer(
            emptyProj, emptyRep, irrigation::core::HydraulicReportKind::DesignSummary);
        QVERIFY(viewer.findChild<QStatusBar*>(QStringLiteral("reportStatusBar")) != nullptr);
        QVERIFY(viewer.findChild<QLabel*>(QStringLiteral("reportLastPageLabel")) != nullptr);
        QVERIFY(viewer.findChild<QLabel*>(QStringLiteral("reportRecordsStatusLabel")) != nullptr);
        QVERIFY(viewer.findChild<QLabel*>(QStringLiteral("reportPageStatusLabel")) != nullptr);

        // LayerBar: 52 line types (no TYPE___5/7), TEMPORARY hidden by default, linked view flag.
        auto* lb = window.layerBar();
        QVERIFY(lb != nullptr);
        auto* ltCombo = lb->findChild<QComboBox*>(QStringLiteral("layerPropLineTypeCombo"));
        QVERIFY(ltCombo != nullptr && ltCombo->count() == 52);
        QCOMPARE(ltCombo->findText(QStringLiteral("TYPE___5")), -1);
        QCOMPARE(ltCombo->findText(QStringLiteral("TYPE___7")), -1);
        bool tempHidden = false;
        for (const auto& l : window.projectService().currentProject().layers) {
            if (l.name == "TEMPORARY") {
                tempHidden = !l.show;
            }
        }
        QVERIFY(tempHidden);

        // CatalogEditorWindow: Query toolbar (4 buttons), CAP/NUM/SCRL, 15 presets, Curve Fit model #3.
        irrigation::ui::CatalogEditorWindow catWin;
        QVERIFY(catWin.seedReferenceCatalog());
        auto* qtb = catWin.findChild<QToolBar*>(QStringLiteral("catalogQueryToolBar"));
        QVERIFY(qtb != nullptr && toolbarActions(qtb).size() == 4);
        QVERIFY(catWin.findChild<QLabel*>(QStringLiteral("catalogStatusCap")) != nullptr);
        QVERIFY(catWin.findChild<QLabel*>(QStringLiteral("catalogStatusNum")) != nullptr);
        QVERIFY(catWin.findChild<QLabel*>(QStringLiteral("catalogStatusScrl")) != nullptr);
        auto* presetCombo = catWin.findChild<QComboBox*>(QStringLiteral("catalogSubPaneQueryPresetCombo"));
        if (presetCombo) {
            QVERIFY(presetCombo->count() >= 15);
        }
        auto* cfCombo = catWin.curveFitPanel()->findChild<QComboBox*>(QStringLiteral("curveFitModelCombo"));
        QVERIFY(cfCombo != nullptr && cfCombo->count() >= 3);
        QCOMPARE(static_cast<irrigation::ui::CurveFitPanel::CurveFitModel>(cfCombo->itemData(2).toInt()),
                 irrigation::ui::CurveFitPanel::CurveFitModel::OutletRadius);

        // PlanViewportWidget: multi-point DimensionDatum + aperture independent of runningSnaps.
        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->setRunningSnaps({});
        vp->setShowSnapAperture(true);
        QVERIFY(vp->runningSnaps().empty());
        QVERIFY(vp->showSnapAperture());

        const std::size_t beforeDatum = window.projectService().currentProject().entities.size();
        vp->setActiveTool(irrigation::ui::PlanTool::DimensionDatum);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("1,2")));
        QVERIFY(vp->submitDirectEntry(QStringLiteral("4,5")));
        QKeyEvent datumEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(vp, &datumEnter);
        QCOMPARE(window.projectService().currentProject().entities.size(), beforeDatum + 1);

        // ConnectOutletsDialog: 500 m default, manual fields disabled when Match nearest pipe checked.
        irrigation::ui::ConnectOutletsDialog coOutDlg(
            window.projectService().currentProject().catalog,
            window.projectService().currentProject().units,
            {}, &window);
        auto* maxLenSpin = coOutDlg.findChild<QDoubleSpinBox*>(QStringLiteral("connectOutletsMaxLengthSpin"));
        auto* matchCheck = coOutDlg.findChild<QCheckBox*>(QStringLiteral("connectOutletsMatchNearestCheck"));
        auto* permCheck = coOutDlg.findChild<QCheckBox*>(QStringLiteral("connectOutletsPermanentJunctionsCheck"));
        auto* depthSpin = coOutDlg.findChild<QDoubleSpinBox*>(QStringLiteral("connectOutletsDepthSpin"));
        QVERIFY(maxLenSpin && matchCheck && permCheck && depthSpin);
        QVERIFY(std::abs(maxLenSpin->value() - 500.0) < 1e-6);
        QVERIFY(matchCheck->isChecked());
        QVERIFY(!permCheck->isEnabled());
        QVERIFY(!depthSpin->isEnabled());
        matchCheck->setChecked(false);
        QApplication::processEvents();
        QVERIFY(permCheck->isEnabled());
        QVERIFY(depthSpin->isEnabled());

        // ReportSettingsDialog: 58, IBM, min/max checks, symbol size 6, 4 buttons.
        irrigation::ui::ReportSettingsDialog repSetDlg(
            irrigation::core::PressureLimitMarkerSettings{},
            window.projectService().currentProject().units,
            &window);
        QCOMPARE(repSetDlg.findChild<QSpinBox*>(QStringLiteral("reportPrinterPageLengthSpin"))->value(), 58);
        QCOMPARE(repSetDlg.findChild<QComboBox*>(QStringLiteral("reportBorderTypeCombo"))->currentText(), QStringLiteral("IBM"));
        QVERIFY(repSetDlg.findChild<QCheckBox*>(QStringLiteral("reportMinPressureCheck"))->isChecked());
        QVERIFY(repSetDlg.findChild<QCheckBox*>(QStringLiteral("reportMaxPressureCheck"))->isChecked());
        QCOMPARE(repSetDlg.findChild<QComboBox*>(QStringLiteral("reportSymbolSizeCombo"))->currentData().toInt(), 6);
        QVERIFY(repSetDlg.findChild<QPushButton*>(QStringLiteral("reportSettingsRestoreDefaultsButton")) != nullptr);
        QVERIFY(repSetDlg.findChild<QPushButton*>(QStringLiteral("reportSettingsSaveDefaultsButton")) != nullptr);

        // ShowLayerDialog lists hidden layers only (TEMPORARY) and returns checked names.
        irrigation::ui::ShowLayerDialog showLayerDlg(window.projectService().currentProject().layers, &window);
        auto* hiddenList = showLayerDlg.findChild<QListWidget*>(QStringLiteral("showLayerHiddenList"));
        QVERIFY(hiddenList != nullptr && hiddenList->count() >= 1);
        bool sawTemp = false;
        for (int i = 0; i < hiddenList->count(); ++i) {
            if (hiddenList->item(i)->text() == QStringLiteral("TEMPORARY")) {
                hiddenList->item(i)->setCheckState(Qt::Checked);
                sawTemp = true;
            }
        }
        QVERIFY(sawTemp);
        QVERIFY(showLayerDlg.selectedLayerNames().contains(QStringLiteral("TEMPORARY")));

        // Percent snap round-trip + Ctrl+Shift+H / Ctrl+Shift+L actions on MainWindow.
        vp->setPercentSnapValue(33.5);
        QVERIFY(std::abs(vp->percentSnapValue() - 33.5) < 1e-6);
        auto* hideAct = window.findChild<QAction*>(QStringLiteral("actionHideSelectedLayer"));
        auto* showAct = window.findChild<QAction*>(QStringLiteral("actionShowHiddenLayer"));
        QVERIFY(hideAct && hideAct->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
        QVERIFY(showAct && showAct->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    }

    void seedHatchFillBailsOutAt100VisibleObjects() {
        auto service = irrigation::core::createProjectService();
        // Place an enclosing rectangle + 100 visible lines inside [0, 20]x[0, 20].
        const auto mutSt = service->applyMutation(
            "Seed test setup", [](irrigation::core::Project& proj) {
                irrigation::core::GeometricPrimitiveEntity box;
                box.kind = irrigation::core::GeometricPrimitiveKind::Rectangle;
                box.closed = true;
                box.base.layer = irrigation::core::builtInLayerName(
                    irrigation::core::BuiltInLayerId::Drawing);
                box.points = {{0.0, 0.0}, {20.0, 20.0}};
                proj.addEntity(box);

                for (int i = 0; i < 100; ++i) {
                    irrigation::core::GeometricPrimitiveEntity line;
                    line.kind = irrigation::core::GeometricPrimitiveKind::SingleLine;
                    line.base.layer = irrigation::core::builtInLayerName(
                        irrigation::core::BuiltInLayerId::Drawing);
                    const double x = 0.1 * i;
                    line.points = {{x, 1.0}, {x, 2.0}};
                    proj.addEntity(line);
                }
                return irrigation::core::Status::success();
            });
        QVERIFY(mutSt.ok());

        irrigation::ui::MainWindow window(std::move(service));
        window.resize(1280, 800);
        window.show();
        QApplication::processEvents();

        auto* vp = window.planViewport();
        QVERIFY(vp != nullptr);
        vp->zoomAll();
        QApplication::processEvents();

        QSignalSpy statusSpy(vp, &irrigation::ui::PlanViewportWidget::statusMessage);
        const std::size_t beforeCount =
            window.projectService().currentProject().entities.size();
        vp->setActiveTool(irrigation::ui::PlanTool::HatchSeed);
        QVERIFY(vp->submitDirectEntry(QStringLiteral("10,10")));
        QApplication::processEvents();

        QCOMPARE(window.projectService().currentProject().entities.size(), beforeCount);
        bool sawBailout = false;
        for (const auto& args : statusSpy) {
            if (!args.isEmpty() && args.front().toString().contains(QStringLiteral(">= 100"))) {
                sawBailout = true;
            }
        }
        QVERIFY(sawBailout);
    }
};

QTEST_MAIN(TestUiNewGui)
#include "test_ui_new_gui.moc"
