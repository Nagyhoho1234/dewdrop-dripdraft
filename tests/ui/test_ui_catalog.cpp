// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <cmath>
#include <vector>

#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>

#include "catalog_editor_window.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/ui/theme_contract.hpp"

namespace {

using irrigation::core::CatalogGroup;
using irrigation::core::CatalogSnapshot;
using irrigation::core::ConnectionGender;
using irrigation::core::ErrorCode;
using irrigation::core::Status;
using irrigation::core::UnitPreset;
using irrigation::ui::CatalogEditorWindow;

void selectSection(CatalogEditorWindow& win, CatalogEditorWindow::Section sec) {
    auto* list = win.findChild<QListWidget*>(QStringLiteral("catalogGroupList"));
    QVERIFY(list != nullptr);
    list->setCurrentRow(static_cast<int>(sec));
    QApplication::processEvents();
}

void triggerAction(CatalogEditorWindow& win, const QString& objName) {
    auto* act = win.findChild<QAction*>(objName);
    QVERIFY2(act != nullptr, qPrintable(QStringLiteral("Missing action: %1").arg(objName)));
    act->trigger();
    QApplication::processEvents();
}

void clickButton(QWidget& root, const QString& objName) {
    auto* btn = root.findChild<QPushButton*>(objName);
    QVERIFY2(btn != nullptr, qPrintable(QStringLiteral("Missing button: %1").arg(objName)));
    btn->click();
    QApplication::processEvents();
}

}  // namespace

class TestUiCatalog : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        irrigation::ui::style::initStyleResources();
    }

    void assemblyMemberEditorAddRemoveRecalcAndGuards() {
        auto customSession = irrigation::core::createCatalogSession();
        const Status st = customSession->applyMutation(
            "Seed assembly test items", [](CatalogSnapshot& cat) {
                irrigation::core::PipeCatalogItem p;
                p.base.id = "PIPE-T1";
                p.base.description = "Test Pipe";
                p.base.supplierCode = "SUP1";
                p.actualDiameterMm = 25.0;
                p.nominalDiameterMm = 25.0;
                p.roughnessC = 140.0;
                cat.pipes.push_back(p);

                irrigation::core::TapeCatalogItem t;
                t.base.id = "TAPE-T1";
                t.base.description = "Test Tape";
                t.base.supplierCode = "SUP1";
                t.base.usageCode = "L";
                t.actualDiameterMm = 14.0;
                t.roughnessC = 140.0;
                cat.tapes.push_back(t);

                irrigation::core::WireCatalogItem w;
                w.base.id = "WIR-T1";
                w.base.description = "Test Wire";
                w.base.supplierCode = "SUP1";
                cat.wires.push_back(w);

                irrigation::core::NozzleCatalogItem n;
                n.base.id = "NOZ-T1";
                n.base.description = "Child Nozzle";
                n.base.supplierCode = "SUP1";
                n.base.wholesaleCost = 3.5;
                n.base.retailPrice = 7.0;
                cat.nozzles.push_back(n);

                irrigation::core::ValveCatalogItem v1;
                v1.base.id = "VLV-A";
                v1.base.description = "Assembly Valve A";
                v1.base.supplierCode = "SUP1";
                v1.base.isAssembly = true;
                cat.valves.push_back(v1);

                irrigation::core::ValveCatalogItem v2;
                v2.base.id = "VLV-B";
                v2.base.description = "Assembly Valve B";
                v2.base.supplierCode = "SUP1";
                v2.base.isAssembly = true;
                cat.valves.push_back(v2);

                return Status::success();
            });
        QVERIFY(st.ok());

        CatalogEditorWindow editor(std::move(customSession));
        editor.show();
        QApplication::processEvents();

        selectSection(editor, CatalogEditorWindow::Section::Valves);
        auto* table = editor.findChild<QTableWidget*>(QStringLiteral("catalogItemTable"));
        QVERIFY(table != nullptr);
        table->selectRow(0);  // VLV-A
        QApplication::processEvents();

        auto* asmBox = editor.findChild<QGroupBox*>(QStringLiteral("inspectorAssemblyGroupBox"));
        QVERIFY(asmBox != nullptr);
        QVERIFY(asmBox->isVisible());

        // 1. Add Nozzle member (qty 2.0) and verify Pipes/Tapes/Wires are excluded from selector
        bool disallowedAbsent = false;
        QTimer::singleShot(30, &editor, [&]() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* grpCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberGroupCombo"));
            auto* itemCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberItemCombo"));
            auto* qtySpin = dlg->findChild<QDoubleSpinBox*>(QStringLiteral("assemblyMemberQtySpin"));
            auto* buttons = dlg->findChild<QDialogButtonBox*>();
            if (!grpCombo || !itemCombo || !qtySpin || !buttons) {
                dlg->reject();
                return;
            }
            const bool hasPipes = grpCombo->findData(static_cast<int>(CatalogGroup::Pipes)) >= 0;
            const bool hasTapes = grpCombo->findData(static_cast<int>(CatalogGroup::Tapes)) >= 0;
            const bool hasWires = grpCombo->findData(static_cast<int>(CatalogGroup::Wires)) >= 0;
            disallowedAbsent = !hasPipes && !hasTapes && !hasWires;

            grpCombo->setCurrentIndex(grpCombo->findData(static_cast<int>(CatalogGroup::Nozzles)));
            QApplication::processEvents();
            itemCombo->setCurrentIndex(itemCombo->findData(QStringLiteral("NOZ-T1")));
            qtySpin->setValue(2.0);
            if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
                okBtn->click();
            } else {
                dlg->accept();
            }
        });
        clickButton(editor, QStringLiteral("inspectorAssemblyAddButton"));
        QVERIFY(disallowedAbsent);
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{1});

        // 2. Recalculate Price
        clickButton(editor, QStringLiteral("inspectorAssemblyRecalcButton"));
        QVERIFY(std::abs(editor.catalogSession().currentCatalog().valves[0].base.wholesaleCost - 7.0) < 1e-6);
        QVERIFY(std::abs(editor.catalogSession().currentCatalog().valves[0].base.retailPrice - 14.0) < 1e-6);

        // 3. Direct self-cycle rejection: VLV-A -> VLV-A
        QTimer::singleShot(30, &editor, [&]() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* grpCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberGroupCombo"));
            auto* itemCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberItemCombo"));
            auto* buttons = dlg->findChild<QDialogButtonBox*>();
            if (!grpCombo || !itemCombo || !buttons) {
                dlg->reject();
                return;
            }
            grpCombo->setCurrentIndex(grpCombo->findData(static_cast<int>(CatalogGroup::Valves)));
            QApplication::processEvents();
            itemCombo->setCurrentIndex(itemCombo->findData(QStringLiteral("VLV-A")));
            if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
                okBtn->click();
            } else {
                dlg->accept();
            }
        });
        clickButton(editor, QStringLiteral("inspectorAssemblyAddButton"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::TopologicalViolation);
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{1});

        // 4. Indirect cycle rejection: VLV-A -> VLV-B, then VLV-B -> VLV-A must fail
        QTimer::singleShot(30, &editor, [&]() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* grpCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberGroupCombo"));
            auto* itemCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberItemCombo"));
            auto* buttons = dlg->findChild<QDialogButtonBox*>();
            if (!grpCombo || !itemCombo || !buttons) {
                dlg->reject();
                return;
            }
            grpCombo->setCurrentIndex(grpCombo->findData(static_cast<int>(CatalogGroup::Valves)));
            QApplication::processEvents();
            itemCombo->setCurrentIndex(itemCombo->findData(QStringLiteral("VLV-B")));
            if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
                okBtn->click();
            } else {
                dlg->accept();
            }
        });
        clickButton(editor, QStringLiteral("inspectorAssemblyAddButton"));
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{2});

        table->selectRow(1);  // VLV-B
        QApplication::processEvents();
        QTimer::singleShot(30, &editor, [&]() {
            auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto* grpCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberGroupCombo"));
            auto* itemCombo = dlg->findChild<QComboBox*>(QStringLiteral("assemblyMemberItemCombo"));
            auto* buttons = dlg->findChild<QDialogButtonBox*>();
            if (!grpCombo || !itemCombo || !buttons) {
                dlg->reject();
                return;
            }
            grpCombo->setCurrentIndex(grpCombo->findData(static_cast<int>(CatalogGroup::Valves)));
            QApplication::processEvents();
            itemCombo->setCurrentIndex(itemCombo->findData(QStringLiteral("VLV-A")));
            if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
                okBtn->click();
            } else {
                dlg->accept();
            }
        });
        clickButton(editor, QStringLiteral("inspectorAssemblyAddButton"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::TopologicalViolation);
        QCOMPARE(editor.catalogSession().currentCatalog().valves[1].base.assemblyMembers.size(),
                 std::size_t{0});

        // 5. Remove member from VLV-A + Undo/Redo
        table->selectRow(0);
        QApplication::processEvents();
        auto* asmTable = editor.findChild<QTableWidget*>(QStringLiteral("inspectorAssemblyTable"));
        QVERIFY(asmTable != nullptr);
        QCOMPARE(asmTable->rowCount(), 2);
        asmTable->selectRow(0);
        QApplication::processEvents();
        clickButton(editor, QStringLiteral("inspectorAssemblyRemoveButton"));
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{1});
        QVERIFY(editor.undoAction());
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{2});
        QVERIFY(editor.redoAction());
        QCOMPARE(editor.catalogSession().currentCatalog().valves[0].base.assemblyMembers.size(),
                 std::size_t{1});
    }

    void editableConnectionPortsAllTenGroupsInclCross() {
        CatalogEditorWindow editor;
        QVERIFY(editor.seedReferenceCatalog());
        editor.show();
        QApplication::processEvents();

        auto* portsBox = editor.findChild<QGroupBox*>(QStringLiteral("inspectorPortsGroupBox"));
        auto* p1Box = editor.findChild<QGroupBox*>(QStringLiteral("inspectorPort1Box"));
        auto* p2Box = editor.findChild<QGroupBox*>(QStringLiteral("inspectorPort2Box"));
        QVERIFY(portsBox && p1Box && p2Box);

        const std::vector<CatalogEditorWindow::Section> portSections = {
            CatalogEditorWindow::Section::Valves,
            CatalogEditorWindow::Section::OtherHydraulics,
            CatalogEditorWindow::Section::Pumps,
            CatalogEditorWindow::Section::Outlets,
            CatalogEditorWindow::Section::OutletConnectors,
            CatalogEditorWindow::Section::LateralTakeOffs,
            CatalogEditorWindow::Section::Couplers,
            CatalogEditorWindow::Section::Elbows,
            CatalogEditorWindow::Section::Tees,
            CatalogEditorWindow::Section::Crosses,
        };

        auto* table = editor.findChild<QTableWidget*>(QStringLiteral("catalogItemTable"));
        QVERIFY(table != nullptr);

        for (auto sec : portSections) {
            selectSection(editor, sec);
            if (table->rowCount() == 0) {
                triggerAction(editor, QStringLiteral("catalogActionAddItem"));
            }
            QVERIFY(table->rowCount() > 0);
            table->selectRow(0);
            QApplication::processEvents();
            QVERIFY2(portsBox->isVisible(),
                     qPrintable(QStringLiteral("Ports editor hidden for section %1")
                                    .arg(static_cast<int>(sec))));
        }

        // Edit Cross Major/Minor ports (DEC-17) and verify persistence + Undo/Redo
        selectSection(editor, CatalogEditorWindow::Section::Crosses);
        table->selectRow(0);
        QApplication::processEvents();
        QVERIFY(p2Box->isVisible());
        const double origCrossMajorDiam =
            editor.catalogSession().currentCatalog().crosses[0].majorPort.nominalDiameterMm;

        auto* p1Code = editor.findChild<QLineEdit*>(QStringLiteral("inspectorPort1CodeEdit"));
        auto* p1Gender = editor.findChild<QComboBox*>(QStringLiteral("inspectorPort1GenderCombo"));
        auto* p1Type = editor.findChild<QLineEdit*>(QStringLiteral("inspectorPort1TypeEdit"));
        auto* p1Diam = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorPort1NomDiamSpin"));
        auto* p2Code = editor.findChild<QLineEdit*>(QStringLiteral("inspectorPort2CodeEdit"));
        auto* p2Gender = editor.findChild<QComboBox*>(QStringLiteral("inspectorPort2GenderCombo"));
        auto* p2Type = editor.findChild<QLineEdit*>(QStringLiteral("inspectorPort2TypeEdit"));
        auto* p2Diam = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorPort2NomDiamSpin"));
        QVERIFY(p1Code && p1Gender && p1Type && p1Diam && p2Code && p2Gender && p2Type && p2Diam);

        p1Code->setText(QStringLiteral("PVC"));
        p1Gender->setCurrentIndex(p1Gender->findData(static_cast<int>(ConnectionGender::Female)));
        p1Type->setText(QStringLiteral("S"));
        p1Diam->setValue(50.0);

        p2Code->setText(QStringLiteral("HDPE"));
        p2Gender->setCurrentIndex(p2Gender->findData(static_cast<int>(ConnectionGender::Male)));
        p2Type->setText(QStringLiteral("T"));
        p2Diam->setValue(32.0);

        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));

        const auto& cross = editor.catalogSession().currentCatalog().crosses[0];
        QCOMPARE(QString::fromStdString(cross.majorPort.matchingCode), QStringLiteral("PVC"));
        QCOMPARE(cross.majorPort.gender, ConnectionGender::Female);
        QCOMPARE(QString::fromStdString(cross.majorPort.connectionType), QStringLiteral("S"));
        QVERIFY(std::abs(cross.majorPort.nominalDiameterMm - 50.0) < 1e-6);

        QCOMPARE(QString::fromStdString(cross.minorPort.matchingCode), QStringLiteral("HDPE"));
        QCOMPARE(cross.minorPort.gender, ConnectionGender::Male);
        QCOMPARE(QString::fromStdString(cross.minorPort.connectionType), QStringLiteral("T"));
        QVERIFY(std::abs(cross.minorPort.nominalDiameterMm - 32.0) < 1e-6);

        QVERIFY(editor.undoAction());
        QVERIFY(std::abs(
                    editor.catalogSession().currentCatalog().crosses[0].majorPort.nominalDiameterMm -
                    origCrossMajorDiam) < 1e-6);
        QVERIFY(editor.redoAction());
        QVERIFY(std::abs(editor.catalogSession().currentCatalog().crosses[0].majorPort.nominalDiameterMm - 50.0) < 1e-6);
    }

    void outletLinkedNozzlesAndTolerances() {
        auto session = irrigation::core::createCatalogSession();
        QVERIFY(session->applyMutation("Seed outlet+nozzles", [](CatalogSnapshot& cat) {
            irrigation::core::NozzleCatalogItem n1;
            n1.base.id = "NOZ-1";
            n1.base.description = "Nozzle One";
            n1.base.supplierCode = "SUP1";
            cat.nozzles.push_back(n1);

            irrigation::core::NozzleCatalogItem n2;
            n2.base.id = "NOZ-2";
            n2.base.description = "Nozzle Two";
            n2.base.supplierCode = "SUP1";
            cat.nozzles.push_back(n2);

            irrigation::core::OutletCatalogItem out;
            out.base.id = "OUT-1";
            out.base.description = "Outlet One";
            out.base.supplierCode = "SUP1";
            cat.outlets.push_back(out);
            return Status::success();
        }).ok());

        CatalogEditorWindow editor(std::move(session));
        editor.show();
        QApplication::processEvents();

        selectSection(editor, CatalogEditorWindow::Section::Outlets);
        auto* flowAbove = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorOutletFlowTolAboveSpin"));
        auto* flowBelow = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorOutletFlowTolBelowSpin"));
        auto* pressAbove = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorOutletPressTolAboveSpin"));
        auto* pressBelow = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorOutletPressTolBelowSpin"));
        auto* linkCombo = editor.findChild<QComboBox*>(QStringLiteral("inspectorOutletLinkNozzleCombo"));
        auto* linkList = editor.findChild<QListWidget*>(QStringLiteral("inspectorOutletLinkedNozzlesList"));
        QVERIFY(flowAbove && flowBelow && pressAbove && pressBelow && linkCombo && linkList);

        flowAbove->setValue(12.5);
        flowBelow->setValue(8.0);
        pressAbove->setValue(15.0);
        pressBelow->setValue(10.0);

        linkCombo->setCurrentIndex(linkCombo->findData(QStringLiteral("NOZ-1")));
        clickButton(editor, QStringLiteral("inspectorOutletAddLinkedNozzleButton"));
        clickButton(editor, QStringLiteral("inspectorOutletAddLinkedNozzleButton"));  // no duplicate
        linkCombo->setCurrentIndex(linkCombo->findData(QStringLiteral("NOZ-2")));
        clickButton(editor, QStringLiteral("inspectorOutletAddLinkedNozzleButton"));
        QCOMPARE(linkList->count(), 2);

        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));

        const auto& saved = editor.catalogSession().currentCatalog().outlets[0];
        QVERIFY(std::abs(saved.flowToleranceAbovePct - 12.5) < 1e-6);
        QVERIFY(std::abs(saved.flowToleranceBelowPct - 8.0) < 1e-6);
        QVERIFY(std::abs(saved.pressureToleranceAbovePct - 15.0) < 1e-6);
        QVERIFY(std::abs(saved.pressureToleranceBelowPct - 10.0) < 1e-6);
        QCOMPARE(saved.linkedNozzleIds.size(), std::size_t{2});
        QCOMPARE(QString::fromStdString(saved.linkedNozzleIds[0]), QStringLiteral("NOZ-1"));
        QCOMPARE(QString::fromStdString(saved.linkedNozzleIds[1]), QStringLiteral("NOZ-2"));

        // Unlink NOZ-1 and apply
        linkList->setCurrentRow(0);
        clickButton(editor, QStringLiteral("inspectorOutletRemoveLinkedNozzleButton"));
        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));
        QCOMPARE(editor.catalogSession().currentCatalog().outlets[0].linkedNozzleIds.size(),
                 std::size_t{1});

        // Undo restores NOZ-1 link
        QVERIFY(editor.undoAction());
        QCOMPARE(editor.catalogSession().currentCatalog().outlets[0].linkedNozzleIds.size(),
                 std::size_t{2});
    }

    void editFindReplaceWithUndoRedo() {
        auto session = irrigation::core::createCatalogSession();
        QVERIFY(session->applyMutation("Seed find/replace items", [](CatalogSnapshot& cat) {
            irrigation::core::PipeCatalogItem p1;
            p1.base.id = "P-1";
            p1.base.description = "LegacyBrand PVC 25";
            p1.base.supplierCode = "SUP1";
            p1.actualDiameterMm = 25.0;
            p1.roughnessC = 140.0;
            cat.pipes.push_back(p1);

            irrigation::core::ValveCatalogItem v1;
            v1.base.id = "V-1";
            v1.base.description = "LegacyBrand Valve 50";
            v1.base.supplierCode = "SUP1";
            cat.valves.push_back(v1);
            return Status::success();
        }).ok());

        CatalogEditorWindow editor(std::move(session));
        editor.show();
        QApplication::processEvents();

        triggerAction(editor, QStringLiteral("catalogActionFindReplace"));
        auto* dlg = editor.findChild<QDialog*>(QStringLiteral("catalogFindReplaceDialog"));
        QVERIFY(dlg != nullptr && dlg->isVisible());

        auto* findEdit = dlg->findChild<QLineEdit*>(QStringLiteral("findReplaceFindEdit"));
        auto* replaceEdit = dlg->findChild<QLineEdit*>(QStringLiteral("findReplaceReplaceEdit"));
        auto* scopeCombo = dlg->findChild<QComboBox*>(QStringLiteral("findReplaceScopeCombo"));
        QVERIFY(findEdit && replaceEdit && scopeCombo);

        findEdit->setText(QStringLiteral("LegacyBrand"));
        replaceEdit->setText(QStringLiteral("ModernBrand"));
        scopeCombo->setCurrentIndex(1);  // All Component Groups

        clickButton(*dlg, QStringLiteral("findReplaceFindNextButton"));
        clickButton(*dlg, QStringLiteral("findReplaceReplaceAllButton"));

        QCOMPARE(QString::fromStdString(editor.catalogSession().currentCatalog().pipes[0].base.description),
                 QStringLiteral("ModernBrand PVC 25"));
        QCOMPARE(QString::fromStdString(editor.catalogSession().currentCatalog().valves[0].base.description),
                 QStringLiteral("ModernBrand Valve 50"));

        // Single Undo reverts entire Replace All
        QVERIFY(editor.undoAction());
        QCOMPARE(QString::fromStdString(editor.catalogSession().currentCatalog().pipes[0].base.description),
                 QStringLiteral("LegacyBrand PVC 25"));
        QCOMPARE(QString::fromStdString(editor.catalogSession().currentCatalog().valves[0].base.description),
                 QStringLiteral("LegacyBrand Valve 50"));

        QVERIFY(editor.redoAction());
        QCOMPARE(QString::fromStdString(editor.catalogSession().currentCatalog().pipes[0].base.description),
                 QStringLiteral("ModernBrand PVC 25"));
        dlg->hide();
    }

    void settingsUnitsMetricUsRoundTrip() {
        auto session = irrigation::core::createCatalogSession();
        QVERIFY(session->applyMutation("Seed unit test pipe", [](CatalogSnapshot& cat) {
            irrigation::core::PipeCatalogItem p;
            p.base.id = "P-UNIT";
            p.base.description = "Unit Pipe";
            p.base.supplierCode = "SUP1";
            p.nominalDiameterMm = 25.0;
            p.actualDiameterMm = 21.4;
            p.roughnessC = 140.0;
            p.allowablePressureM = 16.0;
            cat.pipes.push_back(p);
            return Status::success();
        }).ok());

        CatalogEditorWindow editor(std::move(session));
        editor.show();
        QApplication::processEvents();

        auto* nomSpin = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorPipeNomDiamSpin"));
        auto* descEdit = editor.findChild<QLineEdit*>(QStringLiteral("inspectorDescriptionEdit"));
        auto* actMetric = editor.findChild<QAction*>(QStringLiteral("catalogActionUnitsMetric"));
        auto* actUs = editor.findChild<QAction*>(QStringLiteral("catalogActionUnitsUs"));
        QVERIFY(nomSpin && descEdit && actMetric && actUs);

        QVERIFY(actMetric->isChecked());
        QVERIFY(std::abs(nomSpin->value() - 25.0) < 1e-6);

        // Toggle to US via Settings -> Units -> US
        actUs->trigger();
        QApplication::processEvents();
        QCOMPARE(editor.unitPreset(), UnitPreset::US);
        QVERIFY(actUs->isChecked());
        QVERIFY(std::abs(nomSpin->value() - (25.0 / 25.4)) < 1e-3);

        // Apply description edit in US mode without touching diameter -> exact SI preserved!
        descEdit->setText(QStringLiteral("Unit Pipe Edited"));
        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));
        QCOMPARE(editor.catalogSession().currentCatalog().pipes[0].nominalDiameterMm, 25.0);
        QCOMPARE(editor.catalogSession().currentCatalog().pipes[0].actualDiameterMm, 21.4);
        QCOMPARE(editor.catalogSession().currentCatalog().pipes[0].allowablePressureM, 16.0);

        // Toggle back to Metric
        actMetric->trigger();
        QApplication::processEvents();
        QCOMPARE(editor.unitPreset(), UnitPreset::Metric);
        QVERIFY(actMetric->isChecked());
        QVERIFY(std::abs(nomSpin->value() - 25.0) < 1e-6);
    }

    void toolsSqlQueryValidAndRejectsWriteStacked() {
        auto session = irrigation::core::createCatalogSession();
        QVERIFY(session->applyMutation("Seed SQL test pipes", [](CatalogSnapshot& cat) {
            for (double d : {16.0, 25.0, 50.0}) {
                irrigation::core::PipeCatalogItem p;
                p.base.id = QStringLiteral("P-%1").arg(static_cast<int>(d)).toStdString();
                p.base.description = "Sample Pipe";
                p.base.supplierCode = "SUP1";
                p.nominalDiameterMm = d;
                p.actualDiameterMm = d - 2.0;
                p.roughnessC = 140.0;
                cat.pipes.push_back(p);
            }
            return Status::success();
        }).ok());

        CatalogEditorWindow editor(std::move(session));
        editor.show();
        QApplication::processEvents();

        triggerAction(editor, QStringLiteral("catalogActionSqlQuery"));
        auto* dlg = editor.findChild<QDialog*>(QStringLiteral("catalogSqlQueryDialog"));
        QVERIFY(dlg != nullptr && dlg->isVisible());

        auto* edit = dlg->findChild<QPlainTextEdit*>(QStringLiteral("sqlQueryEdit"));
        auto* table = dlg->findChild<QTableWidget*>(QStringLiteral("sqlQueryResultsTable"));
        auto* status = dlg->findChild<QLabel*>(QStringLiteral("sqlQueryStatusLabel"));
        QVERIFY(edit && table && status);

        // Valid SELECT with WHERE / ORDER BY DESC / LIMIT
        edit->setPlainText(
            QStringLiteral("SELECT id, nominal_diameter_mm FROM pipes "
                           "WHERE nominal_diameter_mm >= 20 "
                           "ORDER BY nominal_diameter_mm DESC LIMIT 2"));
        clickButton(*dlg, QStringLiteral("sqlQueryExecuteButton"));
        QCOMPARE(table->columnCount(), 2);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("P-50"));
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("P-25"));
        QVERIFY(!status->text().startsWith(QStringLiteral("Error:")));

        // Case-insensitive LIKE query
        edit->setPlainText(
            QStringLiteral("select id from catalog_items where description like '%sample%'"));
        clickButton(*dlg, QStringLiteral("sqlQueryExecuteButton"));
        QCOMPARE(table->rowCount(), 3);

        // Reject forbidden DDL/DML and stacked queries
        const QStringList badQueries = {
            QStringLiteral("DROP TABLE pipes"),
            QStringLiteral("DELETE FROM pipes WHERE id = 'P-16'"),
            QStringLiteral("UPDATE pipes SET roughness_c = 1"),
            QStringLiteral("INSERT INTO pipes (id) VALUES ('BAD')"),
            QStringLiteral("PRAGMA table_info(pipes)"),
            QStringLiteral("SELECT * FROM pipes; DROP TABLE pipes"),
        };
        for (const QString& q : badQueries) {
            edit->setPlainText(q);
            clickButton(*dlg, QStringLiteral("sqlQueryExecuteButton"));
            QVERIFY2(status->text().startsWith(QStringLiteral("Error:")),
                     qPrintable(QStringLiteral("Query was NOT rejected: %1").arg(q)));
            QCOMPARE(table->rowCount(), 0);
        }
        dlg->hide();
    }

    void connHeightRangeDeleteGuardAndDuplicateKeys() {
        auto session = irrigation::core::createCatalogSession();
        QVERIFY(session->applyMutation("Seed guard test items", [](CatalogSnapshot& cat) {
            irrigation::core::OutletConnectorCatalogItem oc;
            oc.base.id = "OCN-1";
            oc.base.description = "Subsurface Connector";
            oc.base.supplierCode = "SUP1";
            cat.outletConnectors.push_back(oc);

            irrigation::core::NozzleCatalogItem noz;
            noz.base.id = "NOZ-REF";
            noz.base.description = "Referenced Nozzle";
            noz.base.supplierCode = "SUP1";
            cat.nozzles.push_back(noz);

            irrigation::core::OutletCatalogItem out;
            out.base.id = "OUT-REF";
            out.base.description = "Referencing Outlet";
            out.base.supplierCode = "SUP1";
            out.linkedNozzleIds.push_back("NOZ-REF");
            cat.outlets.push_back(out);

            irrigation::core::MiscellaneousCatalogItem child;
            child.base.id = "MSC-CHILD";
            child.base.description = "Child Part";
            child.base.supplierCode = "SUP1";
            cat.miscellaneous.push_back(child);

            irrigation::core::ValveCatalogItem parent;
            parent.base.id = "VLV-PARENT";
            parent.base.description = "Parent Assembly";
            parent.base.supplierCode = "SUP1";
            parent.base.isAssembly = true;
            parent.base.assemblyMembers.push_back(
                irrigation::core::AssemblyMember{CatalogGroup::Miscellaneous, "MSC-CHILD", 1.0});
            cat.valves.push_back(parent);

            irrigation::core::PipeCatalogItem pipe;
            pipe.base.id = "P-PVC";
            pipe.base.description = "PVC Pipe";
            pipe.base.supplierCode = "SUP1";
            pipe.pipeType = "PVC";
            pipe.actualDiameterMm = 25.0;
            pipe.roughnessC = 140.0;
            cat.pipes.push_back(pipe);

            irrigation::core::PipeFittingMatchEntry pfm;
            pfm.pipeType = "PVC";
            pfm.connectionType = "S";
            pfm.fittingType = "PVC";
            cat.pipeFittingMatches.push_back(pfm);

            irrigation::core::SupplierMultiplierEntry sup;
            sup.supplierCode = "SUP1";
            sup.description = "Primary Supplier";
            sup.multiplierA = 1.0;
            cat.supplierMultipliers.push_back(sup);
            return Status::success();
        }).ok());

        CatalogEditorWindow editor(std::move(session));
        editor.show();
        QApplication::processEvents();

        // 1. connHeightSpin_ range widened to -100.0 .. 100.0 (Metric)
        selectSection(editor, CatalogEditorWindow::Section::OutletConnectors);
        auto* heightSpin = editor.findChild<QDoubleSpinBox*>(QStringLiteral("inspectorConnHeightSpin"));
        QVERIFY(heightSpin != nullptr);
        QCOMPARE(heightSpin->minimum(), -100.0);
        QCOMPARE(heightSpin->maximum(), 100.0);
        heightSpin->setValue(-2.5);
        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));
        QVERIFY(std::abs(editor.catalogSession().currentCatalog().outletConnectors[0].heightAboveGroundM + 2.5) < 1e-6);

        // 2. Delete guard: nozzle referenced by outlet linkedNozzleIds
        auto* table = editor.findChild<QTableWidget*>(QStringLiteral("catalogItemTable"));
        QVERIFY(table != nullptr);
        selectSection(editor, CatalogEditorWindow::Section::Nozzles);
        table->selectRow(0);
        QApplication::processEvents();
        triggerAction(editor, QStringLiteral("catalogActionDeleteItem"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::ValidationFailed);
        QCOMPARE(editor.catalogSession().currentCatalog().nozzles.size(), std::size_t{1});

        // 3. Delete guard: item referenced by assembly member
        selectSection(editor, CatalogEditorWindow::Section::Miscellaneous);
        table->selectRow(0);
        QApplication::processEvents();
        triggerAction(editor, QStringLiteral("catalogActionDeleteItem"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::ValidationFailed);
        QCOMPARE(editor.catalogSession().currentCatalog().miscellaneous.size(), std::size_t{1});

        // 4. Delete guard: last pipe fitting match for referenced pipeType
        selectSection(editor, CatalogEditorWindow::Section::PipeFittingMatches);
        table->selectRow(0);
        QApplication::processEvents();
        triggerAction(editor, QStringLiteral("catalogActionDeleteItem"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::ValidationFailed);
        QCOMPARE(editor.catalogSession().currentCatalog().pipeFittingMatches.size(), std::size_t{1});

        // 5. Duplicate PipeFittingMatchEntry key rejected
        triggerAction(editor, QStringLiteral("catalogActionAddItem"));
        QCOMPARE(editor.catalogSession().currentCatalog().pipeFittingMatches.size(), std::size_t{2});
        QVERIFY(editor.catalogSession().currentCatalog().pipeFittingMatches[1].pipeType != "PVC");
        auto* pfmEdit = editor.findChild<QLineEdit*>(QStringLiteral("inspectorPfmPipeTypeEdit"));
        QVERIFY(pfmEdit != nullptr);
        pfmEdit->setText(QStringLiteral("PVC"));
        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::ValidationFailed);
        QVERIFY(editor.catalogSession().currentCatalog().pipeFittingMatches[1].pipeType != "PVC");

        // 6. Duplicate SupplierMultiplierEntry key rejected
        selectSection(editor, CatalogEditorWindow::Section::SupplierMultipliers);
        triggerAction(editor, QStringLiteral("catalogActionAddItem"));
        QCOMPARE(editor.catalogSession().currentCatalog().supplierMultipliers.size(), std::size_t{2});
        QVERIFY(editor.catalogSession().currentCatalog().supplierMultipliers[1].supplierCode != "SUP1");
        auto* supEdit = editor.findChild<QLineEdit*>(QStringLiteral("inspectorSupCodeEdit"));
        QVERIFY(supEdit != nullptr);
        supEdit->setText(QStringLiteral("SUP1"));
        clickButton(editor, QStringLiteral("catalogApplyChangesButton"));
        QCOMPARE(editor.lastErrorCode(), ErrorCode::ValidationFailed);
        QVERIFY(editor.catalogSession().currentCatalog().supplierMultipliers[1].supplierCode != "SUP1");
    }
};

QTEST_MAIN(TestUiCatalog)
#include "test_ui_catalog.moc"
