// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "hydraulic_dialogs.hpp"
#include "number_locale.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include <QAbstractItemView>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

QString areaUnitLabel(irrigation::core::AreaUnit unit) {
    using irrigation::core::AreaUnit;
    switch (unit) {
        case AreaUnit::SquareMeters: return QStringLiteral("m\u00B2");
        case AreaUnit::Hectares: return QStringLiteral("ha");
        case AreaUnit::SquareFeet: return QStringLiteral("ft\u00B2");
        case AreaUnit::Acres: return QStringLiteral("ac");
    }
    return QStringLiteral("m\u00B2");
}

QString precipUnitLabel(irrigation::core::PrecipitationUnit unit) {
    using irrigation::core::PrecipitationUnit;
    switch (unit) {
        case PrecipitationUnit::MillimetersPerHour: return QStringLiteral("mm/h");
        case PrecipitationUnit::InchesPerHour: return QStringLiteral("in/h");
    }
    return QStringLiteral("mm/h");
}

QString entityTypeLabel(irrigation::core::EntityType type) {
    using irrigation::core::EntityType;
    switch (type) {
        case EntityType::WaterSupply: return QStringLiteral("Water Supply");
        case EntityType::Pipe: return QStringLiteral("Pipe");
        case EntityType::Tape: return QStringLiteral("Tape");
        case EntityType::ControlValve: return QStringLiteral("Control Valve");
        case EntityType::Outlet: return QStringLiteral("Outlet");
        case EntityType::Pump: return QStringLiteral("Pump");
        case EntityType::MiscHydraulic: return QStringLiteral("Misc. Hydraulic");
        case EntityType::HydraulicJunction: return QStringLiteral("Hydraulic Junction");
        case EntityType::IrrigationArea: return QStringLiteral("Irrigation Area");
        case EntityType::Contour: return QStringLiteral("Contour");
        case EntityType::SpotHeight: return QStringLiteral("Spot Height");
        case EntityType::Wire: return QStringLiteral("Wire");
        case EntityType::Controller: return QStringLiteral("Controller");
        case EntityType::Light: return QStringLiteral("Light");
        case EntityType::MiscElectrical: return QStringLiteral("Misc. Electrical");
        case EntityType::ElectricalJunction: return QStringLiteral("Electrical Junction");
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometric Primitive");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Unknown");
}

QString pipeRoleLabel(irrigation::core::PipeNetworkRole role) {
    using irrigation::core::PipeNetworkRole;
    switch (role) {
        case PipeNetworkRole::Mainline: return QStringLiteral("Mainline");
        case PipeNetworkRole::Zone: return QStringLiteral("Zone");
        case PipeNetworkRole::Unclassified: return QStringLiteral("Unclassified");
    }
    return QStringLiteral("Unclassified");
}

QString catalogDisplayText(const irrigation::core::CatalogItemBase& base) {
    const QString desc = QString::fromStdString(base.description);
    const QString id = QString::fromStdString(base.id);
    if (desc.isEmpty()) {
        return id;
    }
    if (id.isEmpty()) {
        return desc;
    }
    return QStringLiteral("%1 (%2)").arg(desc, id);
}

void selectComboByData(QComboBox* combo, const QString& data) {
    if (!combo) {
        return;
    }
    const int idx = combo->findData(data);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }
}

void populatePipeCombo(QComboBox* combo,
                       const irrigation::core::CatalogSnapshot& catalog,
                       bool includeComputerSelected,
                       const irrigation::core::CatalogItemId& selectedId) {
    combo->clear();
    if (includeComputerSelected) {
        combo->addItem(QObject::tr("Computer Selected"), QString());
    }
    for (const auto& pipe : catalog.pipes) {
        combo->addItem(catalogDisplayText(pipe.base), QString::fromStdString(pipe.base.id));
    }
    selectComboByData(combo, QString::fromStdString(selectedId));
}

void populateOutletCombo(QComboBox* combo,
                         const irrigation::core::CatalogSnapshot& catalog,
                         const irrigation::core::CatalogItemId& selectedId) {
    combo->clear();
    for (const auto& outlet : catalog.outlets) {
        combo->addItem(catalogDisplayText(outlet.base), QString::fromStdString(outlet.base.id));
    }
    selectComboByData(combo, QString::fromStdString(selectedId));
}

void populateRiserCombo(QComboBox* combo,
                        const irrigation::core::CatalogSnapshot& catalog,
                        const irrigation::core::CatalogItemId& selectedId) {
    combo->clear();
    combo->addItem(QObject::tr("(None)"), QString());
    for (const auto& riser : catalog.outletConnectors) {
        combo->addItem(catalogDisplayText(riser.base), QString::fromStdString(riser.base.id));
    }
    selectComboByData(combo, QString::fromStdString(selectedId));
}

const irrigation::core::OutletCatalogItem* findOutletItem(
    const irrigation::core::CatalogSnapshot& catalog,
    const std::string& id) {
    for (const auto& item : catalog.outlets) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const irrigation::core::NozzleCatalogItem* findNozzleItem(
    const irrigation::core::CatalogSnapshot& catalog,
    const std::string& id) {
    for (const auto& item : catalog.nozzles) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

void fillNozzleComboForOutlet(QComboBox* combo,
                              const irrigation::core::CatalogSnapshot& catalog,
                              const irrigation::core::OutletCatalogItem* outletItem,
                              const irrigation::core::CatalogItemId& preferredNozzleId) {
    QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(QObject::tr("(None)"), QString());

    std::unordered_set<std::string> added;
    if (outletItem && !outletItem->linkedNozzleIds.empty()) {
        for (const auto& nid : outletItem->linkedNozzleIds) {
            if (const auto* nz = findNozzleItem(catalog, nid)) {
                combo->addItem(catalogDisplayText(nz->base), QString::fromStdString(nz->base.id));
                added.insert(nz->base.id);
            }
        }
    }
    if (added.empty()) {
        for (const auto& nz : catalog.nozzles) {
            combo->addItem(catalogDisplayText(nz.base), QString::fromStdString(nz.base.id));
        }
    }

    QString target = QString::fromStdString(preferredNozzleId);
    if (target.isEmpty() && outletItem && !outletItem->defaultNozzleId.empty()) {
        target = QString::fromStdString(outletItem->defaultNozzleId);
    }
    const int idx = combo->findData(target);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    } else if (combo->count() > 1) {
        combo->setCurrentIndex(1);
    }
}

const irrigation::core::CatalogItemBase* findCatalogItemBaseById(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::CatalogItemId& id) {
    if (id.empty()) {
        return nullptr;
    }
    auto search = [&id](const auto& vec) -> const irrigation::core::CatalogItemBase* {
        for (const auto& item : vec) {
            if (item.base.id == id) {
                return &item.base;
            }
        }
        return nullptr;
    };
    if (auto* b = search(catalog.pipes)) return b;
    if (auto* b = search(catalog.tapes)) return b;
    if (auto* b = search(catalog.valves)) return b;
    if (auto* b = search(catalog.otherHydraulics)) return b;
    if (auto* b = search(catalog.pumps)) return b;
    if (auto* b = search(catalog.outlets)) return b;
    if (auto* b = search(catalog.nozzles)) return b;
    if (auto* b = search(catalog.outletConnectors)) return b;
    if (auto* b = search(catalog.lateralTakeOffs)) return b;
    if (auto* b = search(catalog.couplers)) return b;
    if (auto* b = search(catalog.elbows)) return b;
    if (auto* b = search(catalog.tees)) return b;
    if (auto* b = search(catalog.crosses)) return b;
    if (auto* b = search(catalog.wires)) return b;
    if (auto* b = search(catalog.controllers)) return b;
    if (auto* b = search(catalog.lights)) return b;
    if (auto* b = search(catalog.otherElectrics)) return b;
    if (auto* b = search(catalog.miscellaneous)) return b;
    return nullptr;
}

const irrigation::core::CatalogItemBase* findCatalogItemBaseInGroup(
    const irrigation::core::CatalogSnapshot& catalog,
    irrigation::core::CatalogGroup group,
    const irrigation::core::CatalogItemId& id) {
    if (id.empty()) {
        return nullptr;
    }
    auto search = [&id](const auto& vec) -> const irrigation::core::CatalogItemBase* {
        for (const auto& item : vec) {
            if (item.base.id == id) {
                return &item.base;
            }
        }
        return nullptr;
    };
    using irrigation::core::CatalogGroup;
    switch (group) {
        case CatalogGroup::Pipes: return search(catalog.pipes);
        case CatalogGroup::Tapes: return search(catalog.tapes);
        case CatalogGroup::Valves: return search(catalog.valves);
        case CatalogGroup::OtherHydraulics: return search(catalog.otherHydraulics);
        case CatalogGroup::Pumps: return search(catalog.pumps);
        case CatalogGroup::Outlets: return search(catalog.outlets);
        case CatalogGroup::Nozzles: return search(catalog.nozzles);
        case CatalogGroup::OutletConnectors: return search(catalog.outletConnectors);
        case CatalogGroup::LateralTakeOffs: return search(catalog.lateralTakeOffs);
        case CatalogGroup::Couplers: return search(catalog.couplers);
        case CatalogGroup::Elbows: return search(catalog.elbows);
        case CatalogGroup::Tees: return search(catalog.tees);
        case CatalogGroup::Crosses: return search(catalog.crosses);
        case CatalogGroup::Wires: return search(catalog.wires);
        case CatalogGroup::Controllers: return search(catalog.controllers);
        case CatalogGroup::Lights: return search(catalog.lights);
        case CatalogGroup::OtherElectrics: return search(catalog.otherElectrics);
        case CatalogGroup::Miscellaneous: return search(catalog.miscellaneous);
    }
    return nullptr;
}

bool isCatalogUsageActive(const std::string& usageCode) {
    const QString trimmed = QString::fromStdString(usageCode).trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    return trimmed.compare(QStringLiteral("N"), Qt::CaseInsensitive) != 0;
}

}  // namespace

// ============================================================================
// Shared Entity Dialog Helpers
// ============================================================================

bool editUserAttributesDialog(std::string& inOutAttrs,
                              const QString& entityLabel,
                              QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("userAttributesDialog"));
    dlg.setWindowTitle(entityLabel.isEmpty()
                           ? QObject::tr("User Attributes")
                           : QObject::tr("Attributes - %1").arg(entityLabel));
    dlg.resize(440, 280);

    auto* layout = new QVBoxLayout(&dlg);
    auto* label = new QLabel(
        QObject::tr("Enter free-form or XML-tagged user attributes:"), &dlg);
    layout->addWidget(label);

    auto* edit = new QPlainTextEdit(QString::fromStdString(inOutAttrs), &dlg);
    edit->setObjectName(QStringLiteral("userAttributesTextEdit"));
    layout->addWidget(edit, 1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() == QDialog::Accepted) {
        inOutAttrs = edit->toPlainText().toStdString();
        return true;
    }
    return false;
}

void showFittingsDialog(
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings,
    const irrigation::core::CatalogSnapshot* catalog,
    const QString& entityLabel,
    QWidget* parent) {
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("showFittingsDialog"));
    dlg.setWindowTitle(entityLabel.isEmpty()
                           ? QObject::tr("Assigned Fittings")
                           : QObject::tr("Fittings - %1").arg(entityLabel));
    dlg.resize(620, 320);

    auto* layout = new QVBoxLayout(&dlg);
    if (fittings.empty()) {
        auto* hint = new QLabel(
            QObject::tr("No fittings are currently assigned to this entity."), &dlg);
        hint->setObjectName(QStringLiteral("showFittingsEmptyLabel"));
        layout->addWidget(hint);
    }

    auto* table = new QTableWidget(&dlg);
    table->setObjectName(QStringLiteral("showFittingsTable"));
    table->setColumnCount(5);
    table->setHorizontalHeaderLabels({
        QObject::tr("Qty"),
        QObject::tr("Item ID"),
        QObject::tr("Description"),
        QObject::tr("Warehouse Code"),
        QObject::tr("Note")
    });
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    table->setRowCount(static_cast<int>(fittings.size()));

    for (std::size_t i = 0; i < fittings.size(); ++i) {
        const int row = static_cast<int>(i);
        const auto& rec = fittings[i];
        QString desc;
        QString whCode;
        if (catalog) {
            if (const auto* base = findCatalogItemBaseById(*catalog, rec.itemId)) {
                desc = QString::fromStdString(base->description);
                whCode = QString::fromStdString(base->warehouseCode);
            }
        }
        table->setItem(row, 0, new QTableWidgetItem(QString::number(rec.quantity)));
        table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(rec.itemId)));
        table->setItem(row, 2, new QTableWidgetItem(desc));
        table->setItem(row, 3, new QTableWidgetItem(whCode));
        table->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(rec.note)));
    }
    layout->addWidget(table, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    layout->addWidget(buttons);

    dlg.exec();
}

CatalogItemStatus applyCatalogComboStatusColoring(
    QComboBox* combo,
    const irrigation::core::CatalogSnapshot& catalog,
    irrigation::core::CatalogGroup group,
    const irrigation::core::CatalogItemId& currentId) {
    if (!combo || currentId.empty()) {
        return CatalogItemStatus::Active;
    }

    const QString idStr = QString::fromStdString(currentId);
    const auto* itemBase = findCatalogItemBaseInGroup(catalog, group, currentId);
    CatalogItemStatus status = CatalogItemStatus::Missing;
    QColor color(180, 0, 0);  // Bold Red = missing from active catalog
    if (itemBase) {
        if (isCatalogUsageActive(itemBase->usageCode)) {
            status = CatalogItemStatus::Active;
            color = QColor(0, 0, 0);  // Bold Black = active & enabled
        } else {
            status = CatalogItemStatus::Disabled;
            color = QColor(0, 128, 0);  // Bold Green = disabled / blank usage
        }
    }

    int idx = combo->findData(idStr);
    if (idx < 0 && status == CatalogItemStatus::Missing) {
        QSignalBlocker b(combo);
        combo->addItem(QObject::tr("%1 [Missing]").arg(idStr), idStr);
        idx = combo->count() - 1;
        combo->setCurrentIndex(idx);
    }

    if (idx >= 0) {
        QFont boldFont = combo->font();
        boldFont.setBold(true);
        combo->setItemData(idx, QBrush(color), Qt::ForegroundRole);
        combo->setItemData(idx, boldFont, Qt::FontRole);
        combo->setProperty("catalogStatusColor", color.name());
        combo->setProperty("catalogItemStatus", static_cast<int>(status));

        auto syncClosedStyle = [combo]() {
            const int cur = combo->currentIndex();
            const QVariant fg = combo->itemData(cur, Qt::ForegroundRole);
            const QVariant fnt = combo->itemData(cur, Qt::FontRole);
            QPalette pal = combo->palette();
            if (fg.canConvert<QBrush>()) {
                const QColor c = fg.value<QBrush>().color();
                pal.setColor(QPalette::Text, c);
                pal.setColor(QPalette::ButtonText, c);
            } else {
                pal.setColor(QPalette::Text, QPalette().color(QPalette::Text));
                pal.setColor(QPalette::ButtonText, QPalette().color(QPalette::ButtonText));
            }
            combo->setPalette(pal);
            QFont f = fnt.canConvert<QFont>() ? fnt.value<QFont>() : QFont();
            if (!fnt.canConvert<QFont>()) {
                f.setBold(false);
            }
            combo->setFont(f);
        };
        syncClosedStyle();
        QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged),
                         combo, [syncClosedStyle](int) { syncClosedStyle(); });
    }
    return status;
}

// ============================================================================
// WaterSupplyDialog
// ============================================================================

WaterSupplyDialog::WaterSupplyDialog(
    const irrigation::core::UnitSettings& units,
    const irrigation::core::WaterSupplyEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      entity_(initial),
      userAttributes_(initial.base.userAttributes) {
    setObjectName(QStringLiteral("waterSupplyDialog"));
    setWindowTitle(tr("Water Supply"));
    resize(380, 230);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));
    const QString fSym = QString::fromStdString(
        irrigation::core::flowUnitSymbol(units_.flow));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    nameEdit_ = new QLineEdit(QString::fromStdString(entity_.name), this);
    nameEdit_->setObjectName(QStringLiteral("wsNameEdit"));
    if (nameEdit_->text().isEmpty()) {
        nameEdit_->setText(tr("WS1"));
    }

    headSpin_ = new QDoubleSpinBox(this);
    headSpin_->setObjectName(QStringLiteral("wsHeadSpin"));
    headSpin_->setRange(0.0, 100000.0);
    headSpin_->setDecimals(2);
    headSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    headSpin_->setValue(irrigation::core::convertPressure(
        entity_.headM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    staticHeadSpin_ = new QDoubleSpinBox(this);
    staticHeadSpin_->setObjectName(QStringLiteral("wsStaticHeadSpin"));
    staticHeadSpin_->setRange(0.0, 100000.0);
    staticHeadSpin_->setDecimals(2);
    staticHeadSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    staticHeadSpin_->setValue(irrigation::core::convertPressure(
        entity_.staticHeadM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    maxFlowSpin_ = new QDoubleSpinBox(this);
    maxFlowSpin_->setObjectName(QStringLiteral("wsMaxFlowSpin"));
    maxFlowSpin_->setRange(0.0, 1000000.0);
    maxFlowSpin_->setDecimals(2);
    maxFlowSpin_->setSuffix(QStringLiteral(" %1").arg(fSym));
    maxFlowSpin_->setValue(irrigation::core::convertFlow(
        entity_.maxFlowLs, irrigation::core::FlowUnit::LitersPerSecond, units_.flow));

    form->addRow(tr("Name:"), nameEdit_);
    form->addRow(tr("Dynamic Head:"), headSpin_);
    form->addRow(tr("Static Head:"), staticHeadSpin_);
    form->addRow(tr("Max Flow:"), maxFlowSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("wsAttributesButton"));
    connect(attributesButton_, &QPushButton::clicked, this, &WaterSupplyDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &WaterSupplyDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::WaterSupplyEntity WaterSupplyDialog::waterSupplyEntity() const {
    return entity_;
}

void WaterSupplyDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Water Supply"), this);
}

void WaterSupplyDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.name = nameEdit_->text().trimmed().toStdString();
    entity_.headM = irrigation::core::convertPressure(
        headSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    entity_.staticHeadM = irrigation::core::convertPressure(
        staticHeadSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    entity_.maxFlowLs = irrigation::core::convertFlow(
        maxFlowSpin_->value(), units_.flow, irrigation::core::FlowUnit::LitersPerSecond);
    accept();
}

// ============================================================================
// ControlValveDialog
// ============================================================================

ControlValveDialog::ControlValveDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::ControlValveEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      entity_(initial),
      userAttributes_(initial.base.userAttributes) {
    setObjectName(QStringLiteral("controlValveDialog"));
    setWindowTitle(tr("Control Valve"));
    resize(420, 230);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    valveCombo_ = new QComboBox(this);
    valveCombo_->setObjectName(QStringLiteral("cvValveCombo"));
    for (const auto& valve : catalog_.valves) {
        valveCombo_->addItem(catalogDisplayText(valve.base),
                             QString::fromStdString(valve.base.id));
    }
    selectComboByData(valveCombo_, QString::fromStdString(entity_.catalogValveId));
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.catalogValveId.empty()) {
        applyCatalogComboStatusColoring(
            valveCombo_, catalog_, irrigation::core::CatalogGroup::Valves,
            entity_.catalogValveId);
    }

    zoneNameEdit_ = new QLineEdit(QString::fromStdString(entity_.zoneName), this);
    zoneNameEdit_->setObjectName(QStringLiteral("cvZoneNameEdit"));

    pipeTypeCombo_ = new QComboBox(this);
    pipeTypeCombo_->setObjectName(QStringLiteral("cvPipeTypeCombo"));
    pipeTypeCombo_->addItem(tr("Zone (Z)"), static_cast<int>(irrigation::core::ZonePipeType::Z));
    pipeTypeCombo_->addItem(tr("Lateral (L)"), static_cast<int>(irrigation::core::ZonePipeType::L));
    const int ptIdx = pipeTypeCombo_->findData(static_cast<int>(entity_.downstreamPipeType));
    if (ptIdx >= 0) {
        pipeTypeCombo_->setCurrentIndex(ptIdx);
    }

    orientationSpin_ = new QDoubleSpinBox(this);
    orientationSpin_->setObjectName(QStringLiteral("cvOrientationSpin"));
    orientationSpin_->setRange(-360.0, 360.0);
    orientationSpin_->setDecimals(1);
    orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
    orientationSpin_->setValue(entity_.orientationDeg);

    form->addRow(tr("Catalog Valve:"), valveCombo_);
    form->addRow(tr("Zone Name:"), zoneNameEdit_);
    form->addRow(tr("Downstream Pipe Type:"), pipeTypeCombo_);
    form->addRow(tr("Orientation:"), orientationSpin_);
    root->addLayout(form);

    const bool isEditMode = (entity_.base.uid != irrigation::core::kInvalidEntityId) ||
                            !entity_.selectedFittings.empty();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    showFittingsButton_ = buttons->addButton(tr("Show Fittings"), QDialogButtonBox::ActionRole);
    showFittingsButton_->setObjectName(QStringLiteral("cvShowFittingsButton"));
    showFittingsButton_->setEnabled(isEditMode);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("cvAttributesButton"));
    connect(showFittingsButton_, &QPushButton::clicked, this, &ControlValveDialog::onShowFittingsClicked);
    connect(attributesButton_, &QPushButton::clicked, this, &ControlValveDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &ControlValveDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::ControlValveEntity ControlValveDialog::controlValveEntity() const {
    return entity_;
}

void ControlValveDialog::onShowFittingsClicked() {
    showFittingsDialog(entity_.selectedFittings, &catalog_, tr("Control Valve"), this);
}

void ControlValveDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Control Valve"), this);
}

void ControlValveDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.catalogValveId = valveCombo_->currentData().toString().toStdString();
    entity_.zoneName = zoneNameEdit_->text().trimmed().toStdString();
    entity_.downstreamPipeType =
        static_cast<irrigation::core::ZonePipeType>(pipeTypeCombo_->currentData().toInt());
    entity_.orientationDeg = orientationSpin_->value();
    accept();
}

// ============================================================================
// OutletDialog
// ============================================================================

OutletDialog::OutletDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::OutletEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      units_(units),
      entity_(initial),
      userAttributes_(initial.base.userAttributes),
      lastRadiusM_(initial.radiusM),
      lastIntensityMmh_(initial.intensityMmh) {
    setObjectName(QStringLiteral("outletDialog"));
    setWindowTitle(tr("Outlet"));
    resize(460, 380);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));
    const QString fSym = QString::fromStdString(
        irrigation::core::flowUnitSymbol(units_.flow));
    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    const QString prSym = precipUnitLabel(units_.precipitation);

    auto* root = new QVBoxLayout(this);

    warningBanner_ = new QLabel(this);
    warningBanner_->setObjectName(QStringLiteral("outletWarningBanner"));
    warningBanner_->setWordWrap(true);
    warningBanner_->setStyleSheet(QStringLiteral(
        "QLabel#outletWarningBanner {"
        "  background-color: #FBF1E3;"
        "  color: #8A4F0A;"
        "  border: 1px solid #DCA04A;"
        "  border-radius: 4px;"
        "  padding: 6px 8px;"
        "}"));
    warningBanner_->setVisible(false);
    root->addWidget(warningBanner_);

    auto* form = new QFormLayout();

    outletCombo_ = new QComboBox(this);
    outletCombo_->setObjectName(QStringLiteral("outletCatalogCombo"));
    populateOutletCombo(outletCombo_, catalog_, entity_.catalogOutletId);
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.catalogOutletId.empty()) {
        applyCatalogComboStatusColoring(
            outletCombo_, catalog_, irrigation::core::CatalogGroup::Outlets,
            entity_.catalogOutletId);
    }

    nozzleCombo_ = new QComboBox(this);
    nozzleCombo_->setObjectName(QStringLiteral("outletNozzleCombo"));
    repopulateNozzles(currentOutletItem(), entity_.linkedNozzleId);
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.linkedNozzleId.empty()) {
        applyCatalogComboStatusColoring(
            nozzleCombo_, catalog_, irrigation::core::CatalogGroup::Nozzles,
            entity_.linkedNozzleId);
    }

    riserCombo_ = new QComboBox(this);
    riserCombo_->setObjectName(QStringLiteral("outletRiserCombo"));
    populateRiserCombo(riserCombo_, catalog_, entity_.riserId);
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.riserId.empty()) {
        applyCatalogComboStatusColoring(
            riserCombo_, catalog_, irrigation::core::CatalogGroup::OutletConnectors,
            entity_.riserId);
    }

    const double initPressureM = (entity_.targetPressureM > 0.0)
                                     ? entity_.targetPressureM
                                     : (currentOutletItem() ? currentOutletItem()->defaultPressureM : 20.0);
    const double initArc = (entity_.arcDeg > 0.0)
                               ? entity_.arcDeg
                               : (currentOutletItem() ? currentOutletItem()->defaultArcDeg : 360.0);
    const double initStartAngle = entity_.wettedRadius.has_value()
                                      ? entity_.wettedRadius->startAngleDeg
                                      : entity_.orientationDeg;

    pressureSpin_ = new QDoubleSpinBox(this);
    pressureSpin_->setObjectName(QStringLiteral("outletPressureSpin"));
    pressureSpin_->setRange(0.0, 10000.0);
    pressureSpin_->setDecimals(2);
    pressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    pressureSpin_->setValue(irrigation::core::convertPressure(
        initPressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    flowSpin_ = new QDoubleSpinBox(this);
    flowSpin_->setObjectName(QStringLiteral("outletFlowSpin"));
    flowSpin_->setRange(0.0, 1000000.0);
    flowSpin_->setDecimals(2);
    flowSpin_->setSuffix(QStringLiteral(" %1").arg(fSym));
    flowSpin_->setValue(irrigation::core::convertFlow(
        entity_.flowLh, irrigation::core::FlowUnit::LitersPerHour, units_.flow));

    arcSpin_ = new QDoubleSpinBox(this);
    arcSpin_->setObjectName(QStringLiteral("outletArcSpin"));
    arcSpin_->setRange(1.0, 360.0);
    arcSpin_->setDecimals(1);
    arcSpin_->setSuffix(QStringLiteral("\u00B0"));
    arcSpin_->setValue(initArc);

    startAngleSpin_ = new QDoubleSpinBox(this);
    startAngleSpin_->setObjectName(QStringLiteral("outletStartAngleSpin"));
    startAngleSpin_->setRange(-360.0, 360.0);
    startAngleSpin_->setDecimals(1);
    startAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    startAngleSpin_->setValue(initStartAngle);

    radiusEdit_ = new QLineEdit(this);
    radiusEdit_->setObjectName(QStringLiteral("outletRadiusReadOnly"));
    radiusEdit_->setReadOnly(true);
    radiusEdit_->setText(QStringLiteral("%1 %2")
                             .arg(formatNumber(irrigation::core::convertLength(
                                      lastRadiusM_, irrigation::core::LengthUnit::Meter, units_.distance), 2))
                             .arg(dSym));

    intensityEdit_ = new QLineEdit(this);
    intensityEdit_->setObjectName(QStringLiteral("outletIntensityReadOnly"));
    intensityEdit_->setReadOnly(true);
    intensityEdit_->setText(QStringLiteral("%1 %2")
                                .arg(formatNumber(irrigation::core::convertPrecipitation(
                                         lastIntensityMmh_,
                                         irrigation::core::PrecipitationUnit::MillimetersPerHour,
                                         units_.precipitation), 2))
                                .arg(prSym));

    form->addRow(tr("Catalog Outlet:"), outletCombo_);
    form->addRow(tr("Nozzle:"), nozzleCombo_);
    form->addRow(tr("Riser / Connector:"), riserCombo_);
    form->addRow(tr("Pressure:"), pressureSpin_);
    form->addRow(tr("Flow:"), flowSpin_);
    form->addRow(tr("Radius:"), radiusEdit_);
    form->addRow(tr("Intensity:"), intensityEdit_);
    form->addRow(tr("Arc:"), arcSpin_);
    form->addRow(tr("Start Angle:"), startAngleSpin_);
    root->addLayout(form);

    const bool isEditMode = (entity_.base.uid != irrigation::core::kInvalidEntityId) ||
                            !entity_.selectedFittings.empty();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    showFittingsButton_ = buttons->addButton(tr("Show Fittings"), QDialogButtonBox::ActionRole);
    showFittingsButton_->setObjectName(QStringLiteral("outletShowFittingsButton"));
    showFittingsButton_->setEnabled(isEditMode);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("outletAttributesButton"));
    connect(showFittingsButton_, &QPushButton::clicked, this, &OutletDialog::onShowFittingsClicked);
    connect(attributesButton_, &QPushButton::clicked, this, &OutletDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &OutletDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(outletCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &OutletDialog::onOutletChanged);
    connect(nozzleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &OutletDialog::onNozzleChanged);
    connect(pressureSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &OutletDialog::onPressureChanged);
    connect(flowSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &OutletDialog::onFlowChanged);
    connect(arcSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &OutletDialog::onArcChanged);

    recomputeFromPressure();
}

irrigation::core::OutletEntity OutletDialog::outletEntity() const {
    return entity_;
}

double OutletDialog::pressureM() const {
    return irrigation::core::convertPressure(
        pressureSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
}

double OutletDialog::flowLh() const {
    return irrigation::core::convertFlow(
        flowSpin_->value(), units_.flow, irrigation::core::FlowUnit::LitersPerHour);
}

double OutletDialog::radiusM() const {
    return lastRadiusM_;
}

double OutletDialog::intensityMmh() const {
    return lastIntensityMmh_;
}

bool OutletDialog::isWarningVisible() const {
    return warningBanner_ && warningBanner_->isVisible();
}

const irrigation::core::OutletCatalogItem* OutletDialog::currentOutletItem() const {
    return findOutletItem(catalog_, outletCombo_->currentData().toString().toStdString());
}

const irrigation::core::NozzleCatalogItem* OutletDialog::currentNozzleItem() const {
    const std::string id = nozzleCombo_->currentData().toString().toStdString();
    if (id.empty()) {
        return nullptr;
    }
    return findNozzleItem(catalog_, id);
}

void OutletDialog::repopulateNozzles(const irrigation::core::OutletCatalogItem* outletItem,
                                     const irrigation::core::CatalogItemId& preferredNozzleId) {
    fillNozzleComboForOutlet(nozzleCombo_, catalog_, outletItem, preferredNozzleId);
}

void OutletDialog::setWarningBanner(bool visible, const QString& text) {
    if (!warningBanner_) {
        return;
    }
    warningBanner_->setText(text);
    warningBanner_->setVisible(visible);
}

void OutletDialog::applyCouplingState(const irrigation::core::OutletCouplingState& state,
                                      bool updatePressure,
                                      bool updateFlow) {
    updatingCoupling_ = true;

    if (updatePressure) {
        QSignalBlocker b(pressureSpin_);
        pressureSpin_->setValue(irrigation::core::convertPressure(
            state.pressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));
    }
    if (updateFlow) {
        QSignalBlocker b(flowSpin_);
        flowSpin_->setValue(irrigation::core::convertFlow(
            state.flowLh, irrigation::core::FlowUnit::LitersPerHour, units_.flow));
    }

    lastRadiusM_ = state.radiusM;
    lastIntensityMmh_ = state.intensityMmh;

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    const QString prSym = precipUnitLabel(units_.precipitation);
    radiusEdit_->setText(QStringLiteral("%1 %2")
                             .arg(formatNumber(irrigation::core::convertLength(
                                      lastRadiusM_, irrigation::core::LengthUnit::Meter, units_.distance), 2))
                             .arg(dSym));
    intensityEdit_->setText(QStringLiteral("%1 %2")
                                .arg(formatNumber(irrigation::core::convertPrecipitation(
                                         lastIntensityMmh_,
                                         irrigation::core::PrecipitationUnit::MillimetersPerHour,
                                         units_.precipitation), 2))
                                .arg(prSym));

    if (state.pressureOutsideRecommended) {
        const QString msg = state.warningMessage.empty()
                                ? tr("Pressure is outside the recommended range for this outlet/nozzle.")
                                : QString::fromStdString(state.warningMessage);
        setWarningBanner(true, msg);
    } else {
        setWarningBanner(false, QString());
    }

    updatingCoupling_ = false;
}

void OutletDialog::recomputeFromPressure() {
    if (updatingCoupling_) {
        return;
    }
    const auto* outletItem = currentOutletItem();
    if (!outletItem) {
        setWarningBanner(false, QString());
        return;
    }
    const auto* nozzle = currentNozzleItem();
    const double pM = pressureM();
    const double arc = arcSpin_->value();
    const auto res = irrigation::core::evaluateOutletFromPressure(*outletItem, nozzle, pM, arc);
    if (!res.ok()) {
        setWarningBanner(true, QString::fromStdString(res.message));
        return;
    }
    applyCouplingState(*res.value, false, true);
}

void OutletDialog::recomputeFromFlow() {
    if (updatingCoupling_) {
        return;
    }
    const auto* outletItem = currentOutletItem();
    if (!outletItem) {
        setWarningBanner(false, QString());
        return;
    }
    const auto* nozzle = currentNozzleItem();
    const double qLh = flowLh();
    const double arc = arcSpin_->value();
    const double curPM = pressureM();
    const auto res = irrigation::core::evaluateOutletFromFlow(*outletItem, nozzle, qLh, arc, curPM);
    if (!res.ok()) {
        setWarningBanner(true, QString::fromStdString(res.message));
        return;
    }
    applyCouplingState(*res.value, true, false);
}

void OutletDialog::onOutletChanged(int /*index*/) {
    const auto* outletItem = currentOutletItem();
    repopulateNozzles(outletItem, {});
    if (outletItem && outletItem->defaultPressureM > 0.0) {
        QSignalBlocker bp(pressureSpin_);
        pressureSpin_->setValue(irrigation::core::convertPressure(
            outletItem->defaultPressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));
    }
    if (outletItem && outletItem->defaultArcDeg > 0.0) {
        QSignalBlocker ba(arcSpin_);
        arcSpin_->setValue(outletItem->defaultArcDeg);
    }
    recomputeFromPressure();
}

void OutletDialog::onNozzleChanged(int /*index*/) {
    recomputeFromPressure();
}

void OutletDialog::onPressureChanged(double /*value*/) {
    recomputeFromPressure();
}

void OutletDialog::onFlowChanged(double /*value*/) {
    recomputeFromFlow();
}

void OutletDialog::onArcChanged(double /*value*/) {
    recomputeFromPressure();
}

void OutletDialog::onShowFittingsClicked() {
    showFittingsDialog(entity_.selectedFittings, &catalog_, tr("Outlet"), this);
}

void OutletDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Outlet"), this);
}

void OutletDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.catalogOutletId = outletCombo_->currentData().toString().toStdString();
    entity_.linkedNozzleId = nozzleCombo_->currentData().toString().toStdString();
    entity_.riserId = riserCombo_->currentData().toString().toStdString();
    entity_.targetPressureM = pressureM();
    entity_.flowLh = flowLh();
    entity_.arcDeg = arcSpin_->value();
    entity_.radiusM = lastRadiusM_;
    entity_.intensityMmh = lastIntensityMmh_;
    entity_.orientationDeg = startAngleSpin_->value();
    if (entity_.radiusM > 0.0) {
        irrigation::core::WettedRadiusArc arc;
        arc.radiusM = entity_.radiusM;
        arc.startAngleDeg = startAngleSpin_->value();
        arc.includedAngleDeg = entity_.arcDeg;
        entity_.wettedRadius = arc;
    }
    accept();
}

// ============================================================================
// PipeDialog
// ============================================================================

PipeDialog::PipeDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::PipeEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      entity_(initial),
      userAttributes_(initial.base.userAttributes) {
    setObjectName(QStringLiteral("pipeDialog"));
    setWindowTitle(tr("Pipe"));
    resize(400, 220);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    pipeCombo_ = new QComboBox(this);
    pipeCombo_->setObjectName(QStringLiteral("pipeCatalogCombo"));
    populatePipeCombo(pipeCombo_, catalog, true, entity_.catalogPipeId);
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.catalogPipeId.empty()) {
        applyCatalogComboStatusColoring(
            pipeCombo_, catalog, irrigation::core::CatalogGroup::Pipes,
            entity_.catalogPipeId);
    }

    computerSizedCheck_ = new QCheckBox(tr("Computer Sized"), this);
    computerSizedCheck_->setObjectName(QStringLiteral("pipeComputerSizedCheck"));
    computerSizedCheck_->setChecked(entity_.computerSized);

    permanentJunctionsCheck_ = new QCheckBox(tr("Permanent Junctions"), this);
    permanentJunctionsCheck_->setObjectName(QStringLiteral("pipePermanentJunctionsCheck"));
    permanentJunctionsCheck_->setChecked(entity_.permanentJunctions);

    lineWidthSpin_ = new QDoubleSpinBox(this);
    lineWidthSpin_->setObjectName(QStringLiteral("pipeLineWidthSpin"));
    lineWidthSpin_->setRange(0.5, 10.0);
    lineWidthSpin_->setDecimals(1);
    lineWidthSpin_->setSingleStep(0.5);
    lineWidthSpin_->setValue(entity_.lineWidth > 0.0 ? entity_.lineWidth : 1.0);

    form->addRow(tr("Catalog Pipe:"), pipeCombo_);
    form->addRow(QString(), computerSizedCheck_);
    form->addRow(QString(), permanentJunctionsCheck_);
    form->addRow(tr("Line Width:"), lineWidthSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("pipeAttributesButton"));
    connect(attributesButton_, &QPushButton::clicked, this, &PipeDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &PipeDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(computerSizedCheck_, &QCheckBox::toggled,
            this, &PipeDialog::onComputerSizedToggled);
    onComputerSizedToggled(computerSizedCheck_->isChecked());
}

irrigation::core::PipeEntity PipeDialog::pipeEntity() const {
    return entity_;
}

void PipeDialog::onComputerSizedToggled(bool checked) {
    if (checked && pipeCombo_->currentIndex() == 0) {
        return;
    }
    Q_UNUSED(checked);
}

void PipeDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Pipe"), this);
}

void PipeDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.catalogPipeId = pipeCombo_->currentData().toString().toStdString();
    entity_.computerSized = computerSizedCheck_->isChecked();
    entity_.permanentJunctions = permanentJunctionsCheck_->isChecked();
    entity_.lineWidth = lineWidthSpin_->value();
    accept();
}

// ============================================================================
// TapeDialog (M13: integral-emitter dripline / tape)
// ============================================================================

TapeDialog::TapeDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::TapeEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      units_(units),
      entity_(initial) {
    setObjectName(QStringLiteral("tapeDialog"));
    setWindowTitle(tr("Tape (Dripline)"));
    resize(420, 290);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    tapeCombo_ = new QComboBox(this);
    tapeCombo_->setObjectName(QStringLiteral("tapeCatalogCombo"));
    for (const auto& tape : catalog_.tapes) {
        tapeCombo_->addItem(catalogDisplayText(tape.base),
                            QString::fromStdString(tape.base.id));
    }
    if (!entity_.catalogTapeId.empty()) {
        selectComboByData(tapeCombo_, QString::fromStdString(entity_.catalogTapeId));
    }

    nominalSdrLabel_ = new QLabel(this);
    nominalSdrLabel_->setObjectName(QStringLiteral("tapeNominalSdrLabel"));
    nominalSdrLabel_->setProperty("role", QStringLiteral("mono"));

    const auto* initialItem = currentTapeItem();
    const double initialInletM =
        entity_.inletPressureM > 0.0
            ? entity_.inletPressureM
            : (initialItem && initialItem->defaultInletPressureM > 0.0
                   ? initialItem->defaultInletPressureM
                   : 10.0);

    inletPressureSpin_ = new QDoubleSpinBox(this);
    inletPressureSpin_->setObjectName(QStringLiteral("tapeInletPressureSpin"));
    inletPressureSpin_->setRange(0.0, 10000.0);
    inletPressureSpin_->setDecimals(2);
    inletPressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    inletPressureSpin_->setValue(irrigation::core::convertPressure(
        initialInletM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    regulatedCheck_ = new QCheckBox(tr("Regulated (inlet PRV / spaghetti)"), this);
    regulatedCheck_->setObjectName(QStringLiteral("tapeRegulatedCheck"));
    regulatedCheck_->setChecked(entity_.regulated);

    submainMinPressureSpin_ = new QDoubleSpinBox(this);
    submainMinPressureSpin_->setObjectName(QStringLiteral("tapeSubmainMinPressureSpin"));
    submainMinPressureSpin_->setRange(0.0, 10000.0);
    submainMinPressureSpin_->setDecimals(2);
    submainMinPressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    submainMinPressureSpin_->setValue(irrigation::core::convertPressure(
        entity_.submainMinPressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));
    submainMinPressureSpin_->setEnabled(entity_.regulated);

    useIterationCheck_ = new QCheckBox(tr("Use Iteration Method (K, n, Kd, spacing)"), this);
    useIterationCheck_->setObjectName(QStringLiteral("tapeUseIterationCheck"));
    useIterationCheck_->setChecked(
        (!entity_.catalogTapeId.empty() || !initialItem)
            ? entity_.useIterationMethod
            : initialItem->useIterationMethod);

    auto* hintLabel = new QLabel(
        tr("Placement: click 2 or more polyline vertices on the plan.\n"
           "Press Enter or right-click to finish, Esc to cancel."),
        this);
    hintLabel->setWordWrap(true);
    hintLabel->setProperty("role", QStringLiteral("muted"));

    form->addRow(tr("Catalog Tape:"), tapeCombo_);
    form->addRow(tr("Nominal SDR:"), nominalSdrLabel_);
    form->addRow(tr("Inlet Pressure:"), inletPressureSpin_);
    form->addRow(QString(), regulatedCheck_);
    form->addRow(tr("Submain Min Pressure:"), submainMinPressureSpin_);
    form->addRow(QString(), useIterationCheck_);
    root->addLayout(form);
    root->addWidget(hintLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &TapeDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(tapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TapeDialog::onTapeChanged);
    connect(inletPressureSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &TapeDialog::onInletPressureChanged);
    connect(regulatedCheck_, &QCheckBox::toggled,
            this, &TapeDialog::onRegulatedToggled);

    updateNominalSdrDisplay();
}

irrigation::core::TapeEntity TapeDialog::tapeEntity() const {
    return entity_;
}

double TapeDialog::nominalSdrLphPer100m() const {
    return lastNominalSdr_;
}

const irrigation::core::TapeCatalogItem* TapeDialog::currentTapeItem() const {
    const std::string id = tapeCombo_->currentData().toString().toStdString();
    for (const auto& t : catalog_.tapes) {
        if (t.base.id == id) {
            return &t;
        }
    }
    return nullptr;
}

void TapeDialog::updateNominalSdrDisplay() {
    const auto* item = currentTapeItem();
    if (!item) {
        lastNominalSdr_ = 0.0;
        nominalSdrLabel_->setText(QStringLiteral("—"));
        return;
    }
    const double inletM = irrigation::core::convertPressure(
        inletPressureSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    double sdr = item->nominalSdrLphPer100m;
    if (item->emitterConstantK > 0.0 && item->emitterSpacingM > 0.0 && inletM > 0.0) {
        const double qEmitterLh = item->emitterConstantK * std::pow(inletM, item->emitterIndexN);
        sdr = (100.0 / item->emitterSpacingM) * qEmitterLh;
    }
    lastNominalSdr_ = sdr;
    nominalSdrLabel_->setText(tr("%1 L/h/100m").arg(formatNumber(sdr, 1)));
}

void TapeDialog::onTapeChanged(int /*index*/) {
    if (const auto* item = currentTapeItem()) {
        if (item->defaultInletPressureM > 0.0) {
            QSignalBlocker bi(inletPressureSpin_);
            inletPressureSpin_->setValue(irrigation::core::convertPressure(
                item->defaultInletPressureM,
                irrigation::core::PressureUnit::MeterHead,
                units_.pressure));
        }
        useIterationCheck_->setChecked(item->useIterationMethod);
    }
    updateNominalSdrDisplay();
}

void TapeDialog::onInletPressureChanged(double /*value*/) {
    updateNominalSdrDisplay();
}

void TapeDialog::onRegulatedToggled(bool checked) {
    submainMinPressureSpin_->setEnabled(checked);
}

void TapeDialog::onAcceptClicked() {
    entity_.catalogTapeId = tapeCombo_->currentData().toString().toStdString();
    entity_.inletPressureM = irrigation::core::convertPressure(
        inletPressureSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    entity_.regulated = regulatedCheck_->isChecked();
    entity_.submainMinPressureM = entity_.regulated
        ? irrigation::core::convertPressure(
              submainMinPressureSpin_->value(),
              units_.pressure,
              irrigation::core::PressureUnit::MeterHead)
        : 0.0;
    entity_.useIterationMethod = useIterationCheck_->isChecked();
    accept();
}

// ============================================================================
// SpraylineDialog
// ============================================================================

SpraylineDialog::SpraylineDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::SpraylineParams& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      units_(units),
      params_(initial) {
    setObjectName(QStringLiteral("spraylineDialog"));
    setWindowTitle(tr("Sprayline"));
    resize(400, 340);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));
    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    pipeCombo_ = new QComboBox(this);
    pipeCombo_->setObjectName(QStringLiteral("spraylinePipeCombo"));
    populatePipeCombo(pipeCombo_, catalog_, true, params_.catalogPipeId);

    outletCombo_ = new QComboBox(this);
    outletCombo_->setObjectName(QStringLiteral("spraylineOutletCombo"));
    populateOutletCombo(outletCombo_, catalog_, params_.catalogOutletId);

    nozzleCombo_ = new QComboBox(this);
    nozzleCombo_->setObjectName(QStringLiteral("spraylineNozzleCombo"));
    repopulateNozzles(params_.linkedNozzleId);

    riserCombo_ = new QComboBox(this);
    riserCombo_->setObjectName(QStringLiteral("spraylineRiserCombo"));
    populateRiserCombo(riserCombo_, catalog_, params_.riserId);

    pressureSpin_ = new QDoubleSpinBox(this);
    pressureSpin_->setObjectName(QStringLiteral("spraylinePressureSpin"));
    pressureSpin_->setRange(0.0, 10000.0);
    pressureSpin_->setDecimals(2);
    pressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    pressureSpin_->setValue(irrigation::core::convertPressure(
        params_.targetPressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    arcSpin_ = new QDoubleSpinBox(this);
    arcSpin_->setObjectName(QStringLiteral("spraylineArcSpin"));
    arcSpin_->setRange(1.0, 360.0);
    arcSpin_->setDecimals(1);
    arcSpin_->setSuffix(QStringLiteral("\u00B0"));
    arcSpin_->setValue(params_.arcDeg);

    spacingSpin_ = new QDoubleSpinBox(this);
    spacingSpin_->setObjectName(QStringLiteral("spraylineSpacingSpin"));
    spacingSpin_->setRange(0.01, 1000.0);
    spacingSpin_->setDecimals(2);
    spacingSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    spacingSpin_->setValue(irrigation::core::convertLength(
        params_.outletSpacingM, irrigation::core::LengthUnit::Meter, units_.distance));

    offsetSpin_ = new QDoubleSpinBox(this);
    offsetSpin_->setObjectName(QStringLiteral("spraylineOffsetSpin"));
    offsetSpin_->setRange(0.0, 1000.0);
    offsetSpin_->setDecimals(2);
    offsetSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    offsetSpin_->setValue(irrigation::core::convertLength(
        params_.offsetM, irrigation::core::LengthUnit::Meter, units_.distance));

    fixedSpacingCheck_ = new QCheckBox(tr("Fixed Spacing"), this);
    fixedSpacingCheck_->setObjectName(QStringLiteral("spraylineFixedSpacingCheck"));
    fixedSpacingCheck_->setChecked(params_.fixedSpacing);

    form->addRow(tr("Pipe:"), pipeCombo_);
    form->addRow(tr("Outlet:"), outletCombo_);
    form->addRow(tr("Nozzle:"), nozzleCombo_);
    form->addRow(tr("Riser:"), riserCombo_);
    form->addRow(tr("Pressure:"), pressureSpin_);
    form->addRow(tr("Arc:"), arcSpin_);
    form->addRow(tr("Outlet Spacing:"), spacingSpin_);
    form->addRow(tr("Offset:"), offsetSpin_);
    form->addRow(QString(), fixedSpacingCheck_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SpraylineDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(outletCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &SpraylineDialog::onOutletChanged);
}

irrigation::core::SpraylineParams SpraylineDialog::spraylineParams() const {
    return params_;
}

void SpraylineDialog::repopulateNozzles(const irrigation::core::CatalogItemId& preferredNozzleId) {
    const auto* outletItem =
        findOutletItem(catalog_, outletCombo_->currentData().toString().toStdString());
    fillNozzleComboForOutlet(nozzleCombo_, catalog_, outletItem, preferredNozzleId);
}

void SpraylineDialog::onOutletChanged(int /*index*/) {
    repopulateNozzles({});
}

void SpraylineDialog::onAcceptClicked() {
    params_.catalogPipeId = pipeCombo_->currentData().toString().toStdString();
    params_.catalogOutletId = outletCombo_->currentData().toString().toStdString();
    params_.linkedNozzleId = nozzleCombo_->currentData().toString().toStdString();
    params_.riserId = riserCombo_->currentData().toString().toStdString();
    params_.targetPressureM = irrigation::core::convertPressure(
        pressureSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    params_.arcDeg = arcSpin_->value();
    params_.outletSpacingM = irrigation::core::convertLength(
        spacingSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    params_.offsetM = irrigation::core::convertLength(
        offsetSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    params_.fixedSpacing = fixedSpacingCheck_->isChecked();
    accept();
}

// ============================================================================
// AutoheadDialog
// ============================================================================

AutoheadDialog::AutoheadDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::AutoheadParams& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      units_(units),
      params_(initial) {
    setObjectName(QStringLiteral("autoheadDialog"));
    setWindowTitle(tr("Autohead Layout"));
    resize(380, 270);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    outletCombo_ = new QComboBox(this);
    outletCombo_->setObjectName(QStringLiteral("autoheadOutletCombo"));
    populateOutletCombo(outletCombo_, catalog_, params_.catalogOutletId);

    nozzleCombo_ = new QComboBox(this);
    nozzleCombo_->setObjectName(QStringLiteral("autoheadNozzleCombo"));
    repopulateNozzles(params_.linkedNozzleId);

    riserCombo_ = new QComboBox(this);
    riserCombo_->setObjectName(QStringLiteral("autoheadRiserCombo"));
    populateRiserCombo(riserCombo_, catalog_, params_.riserId);

    pressureSpin_ = new QDoubleSpinBox(this);
    pressureSpin_->setObjectName(QStringLiteral("autoheadPressureSpin"));
    pressureSpin_->setRange(0.0, 10000.0);
    pressureSpin_->setDecimals(2);
    pressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    pressureSpin_->setValue(irrigation::core::convertPressure(
        params_.targetPressureM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    minOverlapSpin_ = new QDoubleSpinBox(this);
    minOverlapSpin_->setObjectName(QStringLiteral("autoheadMinOverlapSpin"));
    minOverlapSpin_->setRange(0.0, 100.0);
    minOverlapSpin_->setDecimals(1);
    minOverlapSpin_->setSuffix(QStringLiteral(" %"));
    minOverlapSpin_->setValue(params_.minOverlapPct);

    maxOverlapSpin_ = new QDoubleSpinBox(this);
    maxOverlapSpin_->setObjectName(QStringLiteral("autoheadMaxOverlapSpin"));
    maxOverlapSpin_->setRange(0.0, 100.0);
    maxOverlapSpin_->setDecimals(1);
    maxOverlapSpin_->setSuffix(QStringLiteral(" %"));
    maxOverlapSpin_->setValue(params_.maxOverlapPct);

    form->addRow(tr("Outlet:"), outletCombo_);
    form->addRow(tr("Nozzle:"), nozzleCombo_);
    form->addRow(tr("Riser:"), riserCombo_);
    form->addRow(tr("Pressure:"), pressureSpin_);
    form->addRow(tr("Min Overlap:"), minOverlapSpin_);
    form->addRow(tr("Max Overlap:"), maxOverlapSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &AutoheadDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(outletCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &AutoheadDialog::onOutletChanged);
}

irrigation::core::AutoheadParams AutoheadDialog::autoheadParams() const {
    return params_;
}

void AutoheadDialog::repopulateNozzles(const irrigation::core::CatalogItemId& preferredNozzleId) {
    const auto* outletItem =
        findOutletItem(catalog_, outletCombo_->currentData().toString().toStdString());
    fillNozzleComboForOutlet(nozzleCombo_, catalog_, outletItem, preferredNozzleId);
}

void AutoheadDialog::onOutletChanged(int /*index*/) {
    repopulateNozzles({});
}

void AutoheadDialog::onAcceptClicked() {
    params_.catalogOutletId = outletCombo_->currentData().toString().toStdString();
    params_.linkedNozzleId = nozzleCombo_->currentData().toString().toStdString();
    params_.riserId = riserCombo_->currentData().toString().toStdString();
    params_.targetPressureM = irrigation::core::convertPressure(
        pressureSpin_->value(), units_.pressure, irrigation::core::PressureUnit::MeterHead);
    params_.minOverlapPct = minOverlapSpin_->value();
    params_.maxOverlapPct = maxOverlapSpin_->value();
    accept();
}

// ============================================================================
// ConnectOutletsDialog
// ============================================================================

ConnectOutletsDialog::ConnectOutletsDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::ConnectOutletsParams& initial,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      params_(initial) {
    setObjectName(QStringLiteral("connectOutletsDialog"));
    setWindowTitle(tr("Connect Outlets"));
    resize(380, 210);

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    maxLengthSpin_ = new QDoubleSpinBox(this);
    maxLengthSpin_->setObjectName(QStringLiteral("connectOutletsMaxLengthSpin"));
    maxLengthSpin_->setRange(0.01, 10000.0);
    maxLengthSpin_->setDecimals(2);
    maxLengthSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    maxLengthSpin_->setValue(irrigation::core::convertLength(
        params_.maxConnectingPipeLengthM, irrigation::core::LengthUnit::Meter, units_.distance));

    matchNearestCheck_ = new QCheckBox(tr("Match nearest pipe"), this);
    matchNearestCheck_->setObjectName(QStringLiteral("connectOutletsMatchNearestCheck"));
    matchNearestCheck_->setChecked(params_.matchNearestPipe);

    fallbackPipeCombo_ = new QComboBox(this);
    fallbackPipeCombo_->setObjectName(QStringLiteral("connectOutletsFallbackPipeCombo"));
    populatePipeCombo(fallbackPipeCombo_, catalog, true, params_.fallbackPipeId);

    computerSizedCheck_ = new QCheckBox(tr("Computer Sized"), this);
    computerSizedCheck_->setObjectName(QStringLiteral("connectOutletsComputerSizedCheck"));
    computerSizedCheck_->setChecked(params_.computerSized);

    permanentJunctionsCheck_ = new QCheckBox(tr("Permanent Junctions"), this);
    permanentJunctionsCheck_->setObjectName(QStringLiteral("connectOutletsPermanentJunctionsCheck"));
    permanentJunctionsCheck_->setChecked(params_.permanentJunctions);

    depthSpin_ = new QDoubleSpinBox(this);
    depthSpin_->setObjectName(QStringLiteral("connectOutletsDepthSpin"));
    depthSpin_->setRange(0.0, 100.0);
    depthSpin_->setDecimals(3);
    depthSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    depthSpin_->setValue(irrigation::core::convertLength(
        params_.depthM, irrigation::core::LengthUnit::Meter, units_.distance));

    form->addRow(tr("Max Connecting Pipe Length:"), maxLengthSpin_);
    form->addRow(QString(), matchNearestCheck_);
    form->addRow(tr("Fallback Pipe:"), fallbackPipeCombo_);
    form->addRow(QString(), computerSizedCheck_);
    form->addRow(QString(), permanentJunctionsCheck_);
    form->addRow(tr("Depth:"), depthSpin_);
    root->addLayout(form);

    auto updateManualFields = [this](bool matchNearest) {
        const bool manual = !matchNearest;
        fallbackPipeCombo_->setEnabled(manual);
        computerSizedCheck_->setEnabled(manual);
        permanentJunctionsCheck_->setEnabled(manual);
        depthSpin_->setEnabled(manual);
    };
    connect(matchNearestCheck_, &QCheckBox::toggled, this, updateManualFields);
    updateManualFields(matchNearestCheck_->isChecked());

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConnectOutletsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::ConnectOutletsParams ConnectOutletsDialog::connectOutletsParams() const {
    return params_;
}

void ConnectOutletsDialog::onAcceptClicked() {
    params_.maxConnectingPipeLengthM = irrigation::core::convertLength(
        maxLengthSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    params_.matchNearestPipe = matchNearestCheck_->isChecked();
    params_.fallbackPipeId = fallbackPipeCombo_->currentData().toString().toStdString();
    params_.computerSized = computerSizedCheck_->isChecked();
    params_.permanentJunctions = permanentJunctionsCheck_->isChecked();
    params_.depthM = irrigation::core::convertLength(
        depthSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    accept();
}

// ============================================================================
// MiscSettingsDialog
// ============================================================================

MiscSettingsDialog::MiscSettingsDialog(
    const irrigation::core::Project& project,
    QWidget* parent)
    : QDialog(parent),
      units_(project.units),
      designSize_(project.metadata.designSize),
      baseSymbolSizeM_(project.workspace.baseDatabaseSymbolSizeM) {
    setObjectName(QStringLiteral("miscSettingsDialog"));
    setWindowTitle(tr("Miscellaneous Settings"));
    resize(380, 190);

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    designSizeCombo_ = new QComboBox(this);
    designSizeCombo_->setObjectName(QStringLiteral("miscDesignSizeCombo"));
    designSizeCombo_->addItem(tr("Small (\u2264 100 m)"),
                              static_cast<int>(irrigation::core::DesignSize::Small));
    designSizeCombo_->addItem(tr("Medium (\u2264 500 m)"),
                              static_cast<int>(irrigation::core::DesignSize::Medium));
    designSizeCombo_->addItem(tr("Large (> 500 m)"),
                              static_cast<int>(irrigation::core::DesignSize::Large));
    const int dsIdx = designSizeCombo_->findData(static_cast<int>(designSize_));
    if (dsIdx >= 0) {
        designSizeCombo_->setCurrentIndex(dsIdx);
    }

    symbolSizeSpin_ = new QDoubleSpinBox(this);
    symbolSizeSpin_->setObjectName(QStringLiteral("miscBaseSymbolSizeSpin"));
    symbolSizeSpin_->setRange(0.01, 100.0);
    symbolSizeSpin_->setDecimals(3);
    symbolSizeSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    symbolSizeSpin_->setValue(irrigation::core::convertLength(
        baseSymbolSizeM_, irrigation::core::LengthUnit::Meter, units_.distance));

    updateSymbolsCheck_ = new QCheckBox(tr("Update existing database symbols"), this);
    updateSymbolsCheck_->setObjectName(QStringLiteral("miscUpdateSymbolsCheck"));
    updateSymbolsCheck_->setChecked(false);

    form->addRow(tr("Design Size:"), designSizeCombo_);
    form->addRow(tr("Base Database Symbol Size:"), symbolSizeSpin_);
    form->addRow(QString(), updateSymbolsCheck_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &MiscSettingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::DesignSize MiscSettingsDialog::designSize() const {
    return designSize_;
}

double MiscSettingsDialog::baseDatabaseSymbolSizeM() const {
    return baseSymbolSizeM_;
}

bool MiscSettingsDialog::updateExistingSymbols() const {
    return updateExisting_;
}

void MiscSettingsDialog::onAcceptClicked() {
    designSize_ = static_cast<irrigation::core::DesignSize>(
        designSizeCombo_->currentData().toInt());
    baseSymbolSizeM_ = irrigation::core::convertLength(
        symbolSizeSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    updateExisting_ = updateSymbolsCheck_->isChecked();
    accept();
}

// ============================================================================
// ObjectInfoDialog
// ============================================================================

ObjectInfoDialog::ObjectInfoDialog(
    const irrigation::core::ObjectInfoSummary& summary,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("objectInfoDialog"));
    setWindowTitle(tr("Object Info"));
    resize(380, 320);

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units.distance));
    const QString aSym = areaUnitLabel(units.area);
    const QString fSym = QString::fromStdString(
        irrigation::core::flowUnitSymbol(units.flow));

    const double len2d = irrigation::core::convertLength(
        summary.cumulativeLength2dM, irrigation::core::LengthUnit::Meter, units.distance);
    const double len3d = irrigation::core::convertLength(
        summary.cumulativeLength3dM, irrigation::core::LengthUnit::Meter, units.distance);
    const double area = irrigation::core::convertArea(
        summary.cumulativeAreaM2, irrigation::core::AreaUnit::SquareMeters, units.area);
    const double flow = irrigation::core::convertFlow(
        summary.cumulativeNominalFlowLs, irrigation::core::FlowUnit::LitersPerSecond, units.flow);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto makeVal = [this](const QString& text, const QString& objName) {
        auto* lbl = new QLabel(text, this);
        lbl->setObjectName(objName);
        lbl->setProperty("role", QStringLiteral("mono"));
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return lbl;
    };

    const QString uidStr = summary.uid == irrigation::core::kInvalidEntityId
                               ? tr("(none)")
                               : QString::number(static_cast<qulonglong>(summary.uid));
    const QString elevStr = summary.elevationM.has_value()
                                ? QStringLiteral("%1 %2")
                                      .arg(formatNumber(irrigation::core::convertLength(
                                               *summary.elevationM,
                                               irrigation::core::LengthUnit::Meter,
                                               units.distance), 2))
                                      .arg(dSym) +
                                      (summary.elevationUserSet ? tr(" (user-set)")
                                                                : tr(" (auto)"))
                                : tr("N/A");

    form->addRow(tr("UID:"), makeVal(uidStr, QStringLiteral("objInfoUid")));
    form->addRow(tr("Type:"), makeVal(entityTypeLabel(summary.type), QStringLiteral("objInfoType")));
    form->addRow(tr("Connections:"),
                 makeVal(QString::number(summary.connectionCount), QStringLiteral("objInfoConnections")));
    form->addRow(tr("Selected Count:"),
                 makeVal(QString::number(static_cast<qulonglong>(summary.selectedCount)),
                         QStringLiteral("objInfoSelectedCount")));
    form->addRow(tr("Cumulative Length (2D):"),
                 makeVal(QStringLiteral("%1 %2").arg(formatNumber(len2d, 2)).arg(dSym),
                         QStringLiteral("objInfoLength2d")));
    form->addRow(tr("Cumulative Length (3D):"),
                 makeVal(QStringLiteral("%1 %2").arg(formatNumber(len3d, 2)).arg(dSym),
                         QStringLiteral("objInfoLength3d")));
    form->addRow(tr("Elevation:"), makeVal(elevStr, QStringLiteral("objInfoElevation")));
    form->addRow(tr("Cumulative Area:"),
                 makeVal(QStringLiteral("%1 %2").arg(formatNumber(area, 2)).arg(aSym),
                         QStringLiteral("objInfoArea")));
    form->addRow(tr("Nominal Flow:"),
                 makeVal(QStringLiteral("%1 %2").arg(formatNumber(flow, 2)).arg(fSym),
                         QStringLiteral("objInfoFlow")));
    form->addRow(tr("Pipe Role:"),
                 makeVal(pipeRoleLabel(summary.pipeRole), QStringLiteral("objInfoPipeRole")));

    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    root->addWidget(buttons);
}

// ============================================================================
// PumpDialog
// ============================================================================

PumpDialog::PumpDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::PumpEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      entity_(initial),
      userAttributes_(initial.base.userAttributes) {
    setObjectName(QStringLiteral("pumpDialog"));
    setWindowTitle(tr("Pump"));
    resize(420, 180);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    pumpCombo_ = new QComboBox(this);
    pumpCombo_->setObjectName(QStringLiteral("pumpCatalogCombo"));
    pumpCombo_->addItem(tr("(None)"), QString());
    for (const auto& p : catalog_.pumps) {
        pumpCombo_->addItem(catalogDisplayText(p.base), QString::fromStdString(p.base.id));
    }
    selectComboByData(pumpCombo_, QString::fromStdString(entity_.catalogPumpId));
    if (pumpCombo_->currentIndex() == 0 && entity_.catalogPumpId.empty() && !catalog_.pumps.empty()) {
        pumpCombo_->setCurrentIndex(1);
    }
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.catalogPumpId.empty()) {
        applyCatalogComboStatusColoring(
            pumpCombo_, catalog_, irrigation::core::CatalogGroup::Pumps,
            entity_.catalogPumpId);
    }

    orientationSpin_ = new QDoubleSpinBox(this);
    orientationSpin_->setObjectName(QStringLiteral("pumpOrientationSpin"));
    orientationSpin_->setRange(-360.0, 360.0);
    orientationSpin_->setDecimals(1);
    orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
    orientationSpin_->setValue(entity_.orientationDeg);

    form->addRow(tr("Catalog Pump:"), pumpCombo_);
    form->addRow(tr("Orientation:"), orientationSpin_);
    root->addLayout(form);

    const bool isEditMode = (entity_.base.uid != irrigation::core::kInvalidEntityId) ||
                            !entity_.selectedFittings.empty();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    showFittingsButton_ = buttons->addButton(tr("Show Fittings"), QDialogButtonBox::ActionRole);
    showFittingsButton_->setObjectName(QStringLiteral("pumpShowFittingsButton"));
    showFittingsButton_->setEnabled(isEditMode);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("pumpAttributesButton"));
    connect(showFittingsButton_, &QPushButton::clicked, this, &PumpDialog::onShowFittingsClicked);
    connect(attributesButton_, &QPushButton::clicked, this, &PumpDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &PumpDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::PumpEntity PumpDialog::pumpEntity() const {
    return entity_;
}

void PumpDialog::onShowFittingsClicked() {
    showFittingsDialog(entity_.selectedFittings, &catalog_, tr("Pump"), this);
}

void PumpDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Pump"), this);
}

void PumpDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.catalogPumpId = pumpCombo_->currentData().toString().toStdString();
    entity_.orientationDeg = orientationSpin_->value();
    accept();
}

// ============================================================================
// MiscHydraulicDialog
// ============================================================================

MiscHydraulicDialog::MiscHydraulicDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::MiscHydraulicEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      catalog_(catalog),
      units_(units),
      entity_(initial),
      userAttributes_(initial.base.userAttributes) {
    setObjectName(QStringLiteral("miscHydraulicDialog"));
    setWindowTitle(tr("Misc. Hydraulic Component"));
    resize(450, 250);

    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    itemCombo_ = new QComboBox(this);
    itemCombo_->setObjectName(QStringLiteral("miscHydCatalogCombo"));
    itemCombo_->addItem(tr("(None)"), QString());
    for (const auto& mh : catalog_.otherHydraulics) {
        itemCombo_->addItem(catalogDisplayText(mh.base), QString::fromStdString(mh.base.id));
    }
    selectComboByData(itemCombo_, QString::fromStdString(entity_.catalogItemId));
    if (itemCombo_->currentIndex() == 0 && entity_.catalogItemId.empty() &&
        !catalog_.otherHydraulics.empty()) {
        itemCombo_->setCurrentIndex(1);
    }
    if (entity_.base.uid != irrigation::core::kInvalidEntityId &&
        !entity_.catalogItemId.empty()) {
        applyCatalogComboStatusColoring(
            itemCombo_, catalog_, irrigation::core::CatalogGroup::OtherHydraulics,
            entity_.catalogItemId);
    }

    fittingTypeLabel_ = new QLabel(tr("Standard"), this);
    fittingTypeLabel_->setObjectName(QStringLiteral("miscHydFittingTypeLabel"));

    prvModeCheck_ = new QCheckBox(tr("Enable PRV target downstream pressure"), this);
    prvModeCheck_->setObjectName(QStringLiteral("miscHydPrvModeCheck"));

    targetPressureSpin_ = new QDoubleSpinBox(this);
    targetPressureSpin_->setObjectName(QStringLiteral("miscHydTargetPressureSpin"));
    targetPressureSpin_->setRange(0.0, 100000.0);
    targetPressureSpin_->setDecimals(2);
    targetPressureSpin_->setSuffix(QStringLiteral(" %1").arg(pSym));
    const double initPrvM = entity_.targetDownstreamPressureM.value_or(20.0);
    targetPressureSpin_->setValue(irrigation::core::convertPressure(
        initPrvM, irrigation::core::PressureUnit::MeterHead, units_.pressure));

    orientationSpin_ = new QDoubleSpinBox(this);
    orientationSpin_->setObjectName(QStringLiteral("miscHydOrientationSpin"));
    orientationSpin_->setRange(-360.0, 360.0);
    orientationSpin_->setDecimals(1);
    orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
    orientationSpin_->setValue(entity_.orientationDeg);

    form->addRow(tr("Catalog Item:"), itemCombo_);
    form->addRow(tr("Fitting Type:"), fittingTypeLabel_);
    form->addRow(QString(), prvModeCheck_);
    form->addRow(tr("PRV Target Pressure:"), targetPressureSpin_);
    form->addRow(tr("Orientation:"), orientationSpin_);
    root->addLayout(form);

    const bool isEditMode = (entity_.base.uid != irrigation::core::kInvalidEntityId) ||
                            !entity_.selectedFittings.empty();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    showFittingsButton_ = buttons->addButton(tr("Show Fittings"), QDialogButtonBox::ActionRole);
    showFittingsButton_->setObjectName(QStringLiteral("miscHydShowFittingsButton"));
    showFittingsButton_->setEnabled(isEditMode);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("miscHydAttributesButton"));
    connect(showFittingsButton_, &QPushButton::clicked, this, &MiscHydraulicDialog::onShowFittingsClicked);
    connect(attributesButton_, &QPushButton::clicked, this, &MiscHydraulicDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &MiscHydraulicDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(itemCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MiscHydraulicDialog::onCatalogItemChanged);
    connect(prvModeCheck_, &QCheckBox::toggled,
            this, &MiscHydraulicDialog::onPrvModeToggled);

    const bool initialPrv = entity_.targetDownstreamPressureM.has_value();
    onCatalogItemChanged(itemCombo_->currentIndex());
    if (initialPrv) {
        prvModeCheck_->setChecked(true);
    }
    targetPressureSpin_->setEnabled(prvModeCheck_->isChecked());
}

irrigation::core::MiscHydraulicEntity MiscHydraulicDialog::miscHydraulicEntity() const {
    return entity_;
}

void MiscHydraulicDialog::onCatalogItemChanged(int /*index*/) {
    const std::string id = itemCombo_->currentData().toString().toStdString();
    QString fType = tr("Standard");
    bool isPrv = false;
    for (const auto& mh : catalog_.otherHydraulics) {
        if (mh.base.id == id) {
            if (!mh.fittingType.empty()) {
                fType = QString::fromStdString(mh.fittingType);
                isPrv = (QString::fromStdString(mh.fittingType).compare(
                             QStringLiteral("PRV"), Qt::CaseInsensitive) == 0);
            }
            break;
        }
    }
    fittingTypeLabel_->setText(fType);
    prvModeCheck_->setChecked(isPrv);
    targetPressureSpin_->setEnabled(isPrv);
}

void MiscHydraulicDialog::onPrvModeToggled(bool checked) {
    targetPressureSpin_->setEnabled(checked);
}

void MiscHydraulicDialog::onShowFittingsClicked() {
    showFittingsDialog(entity_.selectedFittings, &catalog_, tr("Misc. Hydraulic"), this);
}

void MiscHydraulicDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Misc. Hydraulic"), this);
}

void MiscHydraulicDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.catalogItemId = itemCombo_->currentData().toString().toStdString();
    if (prvModeCheck_->isChecked()) {
        entity_.targetDownstreamPressureM = irrigation::core::convertPressure(
            targetPressureSpin_->value(),
            units_.pressure,
            irrigation::core::PressureUnit::MeterHead);
    } else {
        entity_.targetDownstreamPressureM.reset();
    }
    entity_.orientationDeg = orientationSpin_->value();
    accept();
}

// ============================================================================
// HydraulicJunctionDialog
// ============================================================================

HydraulicJunctionDialog::HydraulicJunctionDialog(
    const irrigation::core::HydraulicJunctionEntity& initial,
    const irrigation::core::CatalogSnapshot* catalog,
    QWidget* parent)
    : QDialog(parent),
      entity_(initial),
      hasCatalog_(catalog != nullptr),
      userAttributes_(initial.base.userAttributes) {
    if (catalog) {
        catalog_ = *catalog;
    }
    setObjectName(QStringLiteral("hydraulicJunctionDialog"));
    setWindowTitle(tr("Hydraulic Junction"));
    resize(420, 210);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    symbolNameEdit_ = new QLineEdit(QString::fromStdString(entity_.symbolName), this);
    symbolNameEdit_->setObjectName(QStringLiteral("hjSymbolNameEdit"));
    if (symbolNameEdit_->text().isEmpty()) {
        symbolNameEdit_->setText(QStringLiteral("Junction"));
    }

    symbolSizeSpin_ = new QSpinBox(this);
    symbolSizeSpin_->setObjectName(QStringLiteral("hjSymbolSizeSpin"));
    symbolSizeSpin_->setRange(0, 9);
    symbolSizeSpin_->setValue(std::clamp(entity_.symbolSize, 0, 9));

    permanentCheck_ = new QCheckBox(tr("Permanent junction"), this);
    permanentCheck_->setObjectName(QStringLiteral("hjPermanentCheck"));
    permanentCheck_->setChecked(entity_.permanent);

    orientationSpin_ = new QDoubleSpinBox(this);
    orientationSpin_->setObjectName(QStringLiteral("hjOrientationSpin"));
    orientationSpin_->setRange(-360.0, 360.0);
    orientationSpin_->setDecimals(1);
    orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
    orientationSpin_->setValue(entity_.orientationDeg);

    form->addRow(tr("Symbol Name:"), symbolNameEdit_);
    form->addRow(tr("Symbol Size:"), symbolSizeSpin_);
    form->addRow(QString(), permanentCheck_);
    form->addRow(tr("Orientation:"), orientationSpin_);
    root->addLayout(form);

    const bool isEditMode = (entity_.base.uid != irrigation::core::kInvalidEntityId) ||
                            !entity_.selectedFittings.empty();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    showFittingsButton_ = buttons->addButton(tr("Show Fittings"), QDialogButtonBox::ActionRole);
    showFittingsButton_->setObjectName(QStringLiteral("hjShowFittingsButton"));
    showFittingsButton_->setEnabled(isEditMode);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("hjAttributesButton"));
    connect(showFittingsButton_, &QPushButton::clicked, this, &HydraulicJunctionDialog::onShowFittingsClicked);
    connect(attributesButton_, &QPushButton::clicked, this, &HydraulicJunctionDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &HydraulicJunctionDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::HydraulicJunctionEntity HydraulicJunctionDialog::hydraulicJunctionEntity() const {
    return entity_;
}

void HydraulicJunctionDialog::onShowFittingsClicked() {
    showFittingsDialog(entity_.selectedFittings,
                       hasCatalog_ ? &catalog_ : nullptr,
                       tr("Hydraulic Junction"),
                       this);
}

void HydraulicJunctionDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, tr("Hydraulic Junction"), this);
}

void HydraulicJunctionDialog::onAcceptClicked() {
    entity_.base.userAttributes = userAttributes_;
    entity_.symbolName = symbolNameEdit_->text().trimmed().toStdString();
    entity_.symbolSize = symbolSizeSpin_->value();
    entity_.permanent = permanentCheck_->isChecked();
    entity_.orientationDeg = orientationSpin_->value();
    accept();
}

// ============================================================================
// ElectricalEntityDialog
// ============================================================================

ElectricalEntityDialog::ElectricalEntityDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const irrigation::core::EntityVariant& initial,
    QWidget* parent)
    : QDialog(parent),
      entity_(initial),
      userAttributes_(irrigation::core::getEntityBase(initial).userAttributes) {
    setObjectName(QStringLiteral("electricalEntityDialog"));
    const auto et = irrigation::core::getEntityType(entity_);
    setWindowTitle(entityTypeLabel(et));
    resize(420, 210);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    if (auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&entity_)) {
        catalogCombo_ = new QComboBox(this);
        catalogCombo_->setObjectName(QStringLiteral("elecCatalogCombo"));
        catalogCombo_->addItem(tr("(None)"), QString());
        for (const auto& c : catalog.controllers) {
            catalogCombo_->addItem(catalogDisplayText(c.base), QString::fromStdString(c.base.id));
        }
        selectComboByData(catalogCombo_, QString::fromStdString(ctrl->catalogControllerId));
        if (catalogCombo_->currentIndex() == 0 && ctrl->catalogControllerId.empty() &&
            !catalog.controllers.empty()) {
            catalogCombo_->setCurrentIndex(1);
        }

        nameEdit_ = new QLineEdit(QString::fromStdString(ctrl->name), this);
        nameEdit_->setObjectName(QStringLiteral("elecNameEdit"));

        orientationSpin_ = new QDoubleSpinBox(this);
        orientationSpin_->setObjectName(QStringLiteral("elecOrientationSpin"));
        orientationSpin_->setRange(-360.0, 360.0);
        orientationSpin_->setDecimals(1);
        orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
        orientationSpin_->setValue(ctrl->orientationDeg);

        form->addRow(tr("Catalog Controller:"), catalogCombo_);
        form->addRow(tr("Name:"), nameEdit_);
        form->addRow(tr("Orientation:"), orientationSpin_);
    } else if (auto* light = std::get_if<irrigation::core::LightEntity>(&entity_)) {
        catalogCombo_ = new QComboBox(this);
        catalogCombo_->setObjectName(QStringLiteral("elecCatalogCombo"));
        catalogCombo_->addItem(tr("(None)"), QString());
        for (const auto& l : catalog.lights) {
            catalogCombo_->addItem(catalogDisplayText(l.base), QString::fromStdString(l.base.id));
        }
        selectComboByData(catalogCombo_, QString::fromStdString(light->catalogLightId));
        if (catalogCombo_->currentIndex() == 0 && light->catalogLightId.empty() &&
            !catalog.lights.empty()) {
            catalogCombo_->setCurrentIndex(1);
        }

        orientationSpin_ = new QDoubleSpinBox(this);
        orientationSpin_->setObjectName(QStringLiteral("elecOrientationSpin"));
        orientationSpin_->setRange(-360.0, 360.0);
        orientationSpin_->setDecimals(1);
        orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
        orientationSpin_->setValue(light->orientationDeg);

        form->addRow(tr("Catalog Light:"), catalogCombo_);
        form->addRow(tr("Orientation:"), orientationSpin_);
    } else if (auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&entity_)) {
        catalogCombo_ = new QComboBox(this);
        catalogCombo_->setObjectName(QStringLiteral("elecCatalogCombo"));
        catalogCombo_->addItem(tr("(None)"), QString());
        for (const auto& item : catalog.otherElectrics) {
            catalogCombo_->addItem(catalogDisplayText(item.base), QString::fromStdString(item.base.id));
        }
        selectComboByData(catalogCombo_, QString::fromStdString(me->catalogItemId));
        if (catalogCombo_->currentIndex() == 0 && me->catalogItemId.empty() &&
            !catalog.otherElectrics.empty()) {
            catalogCombo_->setCurrentIndex(1);
        }

        orientationSpin_ = new QDoubleSpinBox(this);
        orientationSpin_->setObjectName(QStringLiteral("elecOrientationSpin"));
        orientationSpin_->setRange(-360.0, 360.0);
        orientationSpin_->setDecimals(1);
        orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
        orientationSpin_->setValue(me->orientationDeg);

        form->addRow(tr("Catalog Item:"), catalogCombo_);
        form->addRow(tr("Orientation:"), orientationSpin_);
    } else if (auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&entity_)) {
        permanentCheck_ = new QCheckBox(tr("Permanent junction"), this);
        permanentCheck_->setObjectName(QStringLiteral("elecPermanentCheck"));
        permanentCheck_->setChecked(ej->permanent);
        form->addRow(QString(), permanentCheck_);
    } else if (auto* wire = std::get_if<irrigation::core::WireEntity>(&entity_)) {
        catalogCombo_ = new QComboBox(this);
        catalogCombo_->setObjectName(QStringLiteral("elecCatalogCombo"));
        catalogCombo_->addItem(tr("(None)"), QString());
        for (const auto& w : catalog.wires) {
            catalogCombo_->addItem(catalogDisplayText(w.base), QString::fromStdString(w.base.id));
        }
        selectComboByData(catalogCombo_, QString::fromStdString(wire->catalogWireId));
        if (catalogCombo_->currentIndex() == 0 && wire->catalogWireId.empty() &&
            !catalog.wires.empty()) {
            catalogCombo_->setCurrentIndex(1);
        }
        form->addRow(tr("Catalog Wire:"), catalogCombo_);
    }

    if (catalogCombo_) {
        const auto& base = irrigation::core::getEntityBase(entity_);
        if (base.uid != irrigation::core::kInvalidEntityId) {
            if (const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&entity_)) {
                if (!ctrl->catalogControllerId.empty()) {
                    applyCatalogComboStatusColoring(
                        catalogCombo_, catalog, irrigation::core::CatalogGroup::Controllers,
                        ctrl->catalogControllerId);
                }
            } else if (const auto* light = std::get_if<irrigation::core::LightEntity>(&entity_)) {
                if (!light->catalogLightId.empty()) {
                    applyCatalogComboStatusColoring(
                        catalogCombo_, catalog, irrigation::core::CatalogGroup::Lights,
                        light->catalogLightId);
                }
            } else if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&entity_)) {
                if (!me->catalogItemId.empty()) {
                    applyCatalogComboStatusColoring(
                        catalogCombo_, catalog, irrigation::core::CatalogGroup::OtherElectrics,
                        me->catalogItemId);
                }
            } else if (const auto* wire = std::get_if<irrigation::core::WireEntity>(&entity_)) {
                if (!wire->catalogWireId.empty()) {
                    applyCatalogComboStatusColoring(
                        catalogCombo_, catalog, irrigation::core::CatalogGroup::Wires,
                        wire->catalogWireId);
                }
            }
        }
    }

    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    attributesButton_ = buttons->addButton(tr("Attributes"), QDialogButtonBox::ActionRole);
    attributesButton_->setObjectName(QStringLiteral("elecAttributesButton"));
    connect(attributesButton_, &QPushButton::clicked, this, &ElectricalEntityDialog::onAttributesClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &ElectricalEntityDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::EntityVariant ElectricalEntityDialog::electricalEntity() const {
    return entity_;
}

void ElectricalEntityDialog::onAttributesClicked() {
    editUserAttributesDialog(userAttributes_, windowTitle(), this);
}

void ElectricalEntityDialog::onAcceptClicked() {
    irrigation::core::getEntityBaseMutable(entity_).userAttributes = userAttributes_;
    if (auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&entity_)) {
        if (catalogCombo_) ctrl->catalogControllerId = catalogCombo_->currentData().toString().toStdString();
        if (nameEdit_) ctrl->name = nameEdit_->text().trimmed().toStdString();
        if (orientationSpin_) ctrl->orientationDeg = orientationSpin_->value();
    } else if (auto* light = std::get_if<irrigation::core::LightEntity>(&entity_)) {
        if (catalogCombo_) light->catalogLightId = catalogCombo_->currentData().toString().toStdString();
        if (orientationSpin_) light->orientationDeg = orientationSpin_->value();
    } else if (auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&entity_)) {
        if (catalogCombo_) me->catalogItemId = catalogCombo_->currentData().toString().toStdString();
        if (orientationSpin_) me->orientationDeg = orientationSpin_->value();
    } else if (auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&entity_)) {
        if (permanentCheck_) ej->permanent = permanentCheck_->isChecked();
    } else if (auto* wire = std::get_if<irrigation::core::WireEntity>(&entity_)) {
        if (catalogCombo_) wire->catalogWireId = catalogCombo_->currentData().toString().toStdString();
    }
    accept();
}

// ============================================================================
// DesignDetailsDialog
// ============================================================================

DesignDetailsDialog::DesignDetailsDialog(
    const irrigation::core::ProjectMetadata& initial,
    QWidget* parent)
    : QDialog(parent),
      metadata_(initial) {
    setObjectName(QStringLiteral("designDetailsDialog"));
    setWindowTitle(tr("Project Details"));
    resize(560, 520);

    auto* root = new QVBoxLayout(this);

    auto* topForm = new QFormLayout();
    projectNameEdit_ = new QLineEdit(QString::fromStdString(metadata_.projectName), this);
    projectNameEdit_->setObjectName(QStringLiteral("ddProjectNameEdit"));
    topForm->addRow(tr("Project Name:"), projectNameEdit_);
    root->addLayout(topForm);

    auto* tabs = new QTabWidget(this);

    // Design tab
    auto* designTab = new QWidget(tabs);
    auto* dForm = new QFormLayout(designTab);
    auto makeEdit = [](const std::string& val, const QString& objName, QWidget* p) {
        auto* e = new QLineEdit(QString::fromStdString(val), p);
        e->setObjectName(objName);
        return e;
    };
    const auto& dd = metadata_.designDetails;
    titleEdit_ = makeEdit(dd.title, QStringLiteral("ddTitleEdit"), designTab);
    descriptionEdit_ = makeEdit(dd.description, QStringLiteral("ddDescriptionEdit"), designTab);
    designerEdit_ = makeEdit(dd.designer, QStringLiteral("ddDesignerEdit"), designTab);
    designDateEdit_ = makeEdit(dd.designDateIso, QStringLiteral("ddDesignDateEdit"), designTab);
    designDateEdit_->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    startDateEdit_ = makeEdit(dd.startDateIso, QStringLiteral("ddStartDateEdit"), designTab);
    startDateEdit_->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    endDateEdit_ = makeEdit(dd.endDateIso, QStringLiteral("ddEndDateEdit"), designTab);
    endDateEdit_->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    approvalDateEdit_ = makeEdit(dd.approvalDateIso, QStringLiteral("ddApprovalDateEdit"), designTab);
    approvalDateEdit_->setPlaceholderText(QStringLiteral("YYYY-MM-DD"));
    repCompanyEdit_ = makeEdit(dd.representativeCompany, QStringLiteral("ddRepCompanyEdit"), designTab);
    repNameEdit_ = makeEdit(dd.representativeName, QStringLiteral("ddRepNameEdit"), designTab);
    signatureNameEdit_ = makeEdit(dd.signatureName, QStringLiteral("ddSignatureNameEdit"), designTab);
    signatureTitleEdit_ = makeEdit(dd.signatureTitle, QStringLiteral("ddSignatureTitleEdit"), designTab);
    quoteNumberEdit_ = makeEdit(dd.quoteNumber, QStringLiteral("ddQuoteNumberEdit"), designTab);
    jobAddressEdit_ = makeEdit(dd.jobAddress, QStringLiteral("ddJobAddressEdit"), designTab);

    laborHoursSpin_ = new QDoubleSpinBox(designTab);
    laborHoursSpin_->setObjectName(QStringLiteral("ddLaborHoursSpin"));
    laborHoursSpin_->setRange(0.0, 1e6);
    laborHoursSpin_->setDecimals(2);
    laborHoursSpin_->setValue(dd.laborHours);

    mileageSpin_ = new QDoubleSpinBox(designTab);
    mileageSpin_->setObjectName(QStringLiteral("ddMileageSpin"));
    mileageSpin_->setRange(0.0, 1e6);
    mileageSpin_->setDecimals(2);
    mileageSpin_->setValue(dd.mileage);

    notesEdit_ = new QPlainTextEdit(QString::fromStdString(dd.notes), designTab);
    notesEdit_->setObjectName(QStringLiteral("ddNotesEdit"));
    notesEdit_->setMaximumHeight(80);

    dForm->addRow(tr("Title:"), titleEdit_);
    dForm->addRow(tr("Description:"), descriptionEdit_);
    dForm->addRow(tr("Designer:"), designerEdit_);
    dForm->addRow(tr("Design Date (ISO):"), designDateEdit_);
    dForm->addRow(tr("Start Date (ISO):"), startDateEdit_);
    dForm->addRow(tr("End Date (ISO):"), endDateEdit_);
    dForm->addRow(tr("Approval Date (ISO):"), approvalDateEdit_);
    dForm->addRow(tr("Representative Co.:"), repCompanyEdit_);
    dForm->addRow(tr("Representative Name:"), repNameEdit_);
    dForm->addRow(tr("Signature Name:"), signatureNameEdit_);
    dForm->addRow(tr("Signature Title:"), signatureTitleEdit_);
    dForm->addRow(tr("Quote Number:"), quoteNumberEdit_);
    dForm->addRow(tr("Job Address:"), jobAddressEdit_);
    dForm->addRow(tr("Labor Hours:"), laborHoursSpin_);
    dForm->addRow(tr("Mileage:"), mileageSpin_);
    dForm->addRow(tr("Notes:"), notesEdit_);
    tabs->addTab(designTab, tr("Design"));

    // Client tab
    auto* clientTab = new QWidget(tabs);
    auto* cForm = new QFormLayout(clientTab);
    const auto& cl = metadata_.client;
    clientNameEdit_ = makeEdit(cl.name, QStringLiteral("ddClientNameEdit"), clientTab);
    clientAddressEdit_ = makeEdit(cl.address, QStringLiteral("ddClientAddressEdit"), clientTab);
    clientPhoneEdit_ = makeEdit(cl.phone, QStringLiteral("ddClientPhoneEdit"), clientTab);
    clientFaxEdit_ = makeEdit(cl.fax, QStringLiteral("ddClientFaxEdit"), clientTab);
    clientContactEdit_ = makeEdit(cl.contact, QStringLiteral("ddClientContactEdit"), clientTab);
    cForm->addRow(tr("Name:"), clientNameEdit_);
    cForm->addRow(tr("Address:"), clientAddressEdit_);
    cForm->addRow(tr("Phone:"), clientPhoneEdit_);
    cForm->addRow(tr("Fax:"), clientFaxEdit_);
    cForm->addRow(tr("Contact:"), clientContactEdit_);
    tabs->addTab(clientTab, tr("Client"));

    // Company tab
    auto* companyTab = new QWidget(tabs);
    auto* coForm = new QFormLayout(companyTab);
    const auto& co = metadata_.company;
    companyNameEdit_ = makeEdit(co.name, QStringLiteral("ddCompanyNameEdit"), companyTab);
    companyAddressEdit_ = makeEdit(co.address, QStringLiteral("ddCompanyAddressEdit"), companyTab);
    companyPhoneEdit_ = makeEdit(co.phone, QStringLiteral("ddCompanyPhoneEdit"), companyTab);
    companyFaxEdit_ = makeEdit(co.fax, QStringLiteral("ddCompanyFaxEdit"), companyTab);
    companyBranchEdit_ = makeEdit(co.branch, QStringLiteral("ddCompanyBranchEdit"), companyTab);
    coForm->addRow(tr("Name:"), companyNameEdit_);
    coForm->addRow(tr("Address:"), companyAddressEdit_);
    coForm->addRow(tr("Phone:"), companyPhoneEdit_);
    coForm->addRow(tr("Fax:"), companyFaxEdit_);
    coForm->addRow(tr("Branch:"), companyBranchEdit_);
    tabs->addTab(companyTab, tr("Company"));

    root->addWidget(tabs, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &DesignDetailsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::ProjectMetadata DesignDetailsDialog::metadata() const {
    return metadata_;
}

void DesignDetailsDialog::onAcceptClicked() {
    const QString pn = projectNameEdit_->text().trimmed();
    if (!pn.isEmpty()) {
        metadata_.projectName = pn.toStdString();
    }
    auto& dd = metadata_.designDetails;
    dd.title = titleEdit_->text().trimmed().toStdString();
    dd.description = descriptionEdit_->text().trimmed().toStdString();
    dd.designer = designerEdit_->text().trimmed().toStdString();
    dd.designDateIso = designDateEdit_->text().trimmed().toStdString();
    dd.startDateIso = startDateEdit_->text().trimmed().toStdString();
    dd.endDateIso = endDateEdit_->text().trimmed().toStdString();
    dd.approvalDateIso = approvalDateEdit_->text().trimmed().toStdString();
    dd.representativeCompany = repCompanyEdit_->text().trimmed().toStdString();
    dd.representativeName = repNameEdit_->text().trimmed().toStdString();
    dd.signatureName = signatureNameEdit_->text().trimmed().toStdString();
    dd.signatureTitle = signatureTitleEdit_->text().trimmed().toStdString();
    dd.quoteNumber = quoteNumberEdit_->text().trimmed().toStdString();
    dd.jobAddress = jobAddressEdit_->text().trimmed().toStdString();
    dd.laborHours = laborHoursSpin_->value();
    dd.mileage = mileageSpin_->value();
    dd.notes = notesEdit_->toPlainText().toStdString();

    metadata_.client.name = clientNameEdit_->text().trimmed().toStdString();
    metadata_.client.address = clientAddressEdit_->text().trimmed().toStdString();
    metadata_.client.phone = clientPhoneEdit_->text().trimmed().toStdString();
    metadata_.client.fax = clientFaxEdit_->text().trimmed().toStdString();
    metadata_.client.contact = clientContactEdit_->text().trimmed().toStdString();

    metadata_.company.name = companyNameEdit_->text().trimmed().toStdString();
    metadata_.company.address = companyAddressEdit_->text().trimmed().toStdString();
    metadata_.company.phone = companyPhoneEdit_->text().trimmed().toStdString();
    metadata_.company.fax = companyFaxEdit_->text().trimmed().toStdString();
    metadata_.company.branch = companyBranchEdit_->text().trimmed().toStdString();
    accept();
}

// ============================================================================
// UnitSettingsDialog
// ============================================================================

UnitSettingsDialog::UnitSettingsDialog(
    const irrigation::core::UnitSettings& initial,
    QWidget* parent)
    : QDialog(parent),
      settings_(initial) {
    setObjectName(QStringLiteral("unitSettingsDialog"));
    setWindowTitle(tr("Units & Precision"));
    resize(420, 420);

    using namespace irrigation::core;
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto* presetRow = new QHBoxLayout();
    presetCombo_ = new QComboBox(this);
    presetCombo_->setObjectName(QStringLiteral("unitPresetCombo"));
    presetCombo_->addItem(tr("Metric"), static_cast<int>(UnitPreset::Metric));
    presetCombo_->addItem(tr("US"), static_cast<int>(UnitPreset::US));
    auto* applyPresetBtn = new QPushButton(tr("Apply Preset"), this);
    applyPresetBtn->setObjectName(QStringLiteral("unitApplyPresetButton"));
    connect(applyPresetBtn, &QPushButton::clicked,
            this, &UnitSettingsDialog::onApplyPresetClicked);
    presetRow->addWidget(presetCombo_, 1);
    presetRow->addWidget(applyPresetBtn);
    form->addRow(tr("Preset:"), presetRow);

    auto makeLengthCombo = [&](const QString& objName) {
        auto* c = new QComboBox(this);
        c->setObjectName(objName);
        c->addItem(tr("Meters (m)"), static_cast<int>(LengthUnit::Meter));
        c->addItem(tr("Centimeters (cm)"), static_cast<int>(LengthUnit::Centimeter));
        c->addItem(tr("Millimeters (mm)"), static_cast<int>(LengthUnit::Millimeter));
        c->addItem(tr("Feet (ft)"), static_cast<int>(LengthUnit::Foot));
        c->addItem(tr("Inches (in)"), static_cast<int>(LengthUnit::Inch));
        return c;
    };

    distanceCombo_ = makeLengthCombo(QStringLiteral("unitDistanceCombo"));
    diameterCombo_ = makeLengthCombo(QStringLiteral("unitDiameterCombo"));
    importedCadBaseCombo_ = makeLengthCombo(QStringLiteral("unitCadBaseCombo"));

    pressureCombo_ = new QComboBox(this);
    pressureCombo_->setObjectName(QStringLiteral("unitPressureCombo"));
    pressureCombo_->addItem(tr("Meters head (m)"), static_cast<int>(PressureUnit::MeterHead));
    pressureCombo_->addItem(tr("Feet head (ft)"), static_cast<int>(PressureUnit::FootHead));
    pressureCombo_->addItem(tr("kPa"), static_cast<int>(PressureUnit::KPa));
    pressureCombo_->addItem(tr("kg/cm\u00B2"), static_cast<int>(PressureUnit::KgPerCm2));
    pressureCombo_->addItem(tr("psi"), static_cast<int>(PressureUnit::Psi));
    pressureCombo_->addItem(tr("atm"), static_cast<int>(PressureUnit::Atm));
    pressureCombo_->addItem(tr("bar"), static_cast<int>(PressureUnit::Bar));

    flowCombo_ = new QComboBox(this);
    flowCombo_->setObjectName(QStringLiteral("unitFlowCombo"));
    flowCombo_->addItem(tr("L/s"), static_cast<int>(FlowUnit::LitersPerSecond));
    flowCombo_->addItem(tr("L/min"), static_cast<int>(FlowUnit::LitersPerMinute));
    flowCombo_->addItem(tr("L/h"), static_cast<int>(FlowUnit::LitersPerHour));
    flowCombo_->addItem(tr("m\u00B3/h"), static_cast<int>(FlowUnit::CubicMetersPerHour));
    flowCombo_->addItem(tr("US gpm"), static_cast<int>(FlowUnit::UsGpm));
    flowCombo_->addItem(tr("US gph"), static_cast<int>(FlowUnit::UsGph));
    flowCombo_->addItem(tr("Imp gpm"), static_cast<int>(FlowUnit::ImperialGpm));
    flowCombo_->addItem(tr("Imp gph"), static_cast<int>(FlowUnit::ImperialGph));

    velocityCombo_ = new QComboBox(this);
    velocityCombo_->setObjectName(QStringLiteral("unitVelocityCombo"));
    velocityCombo_->addItem(tr("m/s"), static_cast<int>(VelocityUnit::MetersPerSecond));
    velocityCombo_->addItem(tr("ft/s"), static_cast<int>(VelocityUnit::FeetPerSecond));

    areaCombo_ = new QComboBox(this);
    areaCombo_->setObjectName(QStringLiteral("unitAreaCombo"));
    areaCombo_->addItem(tr("m\u00B2"), static_cast<int>(AreaUnit::SquareMeters));
    areaCombo_->addItem(tr("ha"), static_cast<int>(AreaUnit::Hectares));
    areaCombo_->addItem(tr("ft\u00B2"), static_cast<int>(AreaUnit::SquareFeet));
    areaCombo_->addItem(tr("ac"), static_cast<int>(AreaUnit::Acres));

    volumeCombo_ = new QComboBox(this);
    volumeCombo_->setObjectName(QStringLiteral("unitVolumeCombo"));
    volumeCombo_->addItem(tr("m\u00B3"), static_cast<int>(VolumeUnit::CubicMeters));
    volumeCombo_->addItem(tr("L"), static_cast<int>(VolumeUnit::Liters));
    volumeCombo_->addItem(tr("US gal"), static_cast<int>(VolumeUnit::UsGallons));
    volumeCombo_->addItem(tr("ft\u00B3"), static_cast<int>(VolumeUnit::CubicFeet));
    volumeCombo_->addItem(tr("ac-ft"), static_cast<int>(VolumeUnit::AcreFeet));

    precipitationCombo_ = new QComboBox(this);
    precipitationCombo_->setObjectName(QStringLiteral("unitPrecipCombo"));
    precipitationCombo_->addItem(tr("mm/h"), static_cast<int>(PrecipitationUnit::MillimetersPerHour));
    precipitationCombo_->addItem(tr("in/h"), static_cast<int>(PrecipitationUnit::InchesPerHour));

    paperCombo_ = new QComboBox(this);
    paperCombo_->setObjectName(QStringLiteral("unitPaperCombo"));
    paperCombo_->addItem(tr("mm"), static_cast<int>(PaperUnit::Millimeter));
    paperCombo_->addItem(tr("in"), static_cast<int>(PaperUnit::Inch));

    precisionSpin_ = new QSpinBox(this);
    precisionSpin_->setObjectName(QStringLiteral("unitPrecisionSpin"));
    precisionSpin_->setRange(0, 6);

    form->addRow(tr("Distance:"), distanceCombo_);
    form->addRow(tr("Diameter:"), diameterCombo_);
    form->addRow(tr("Pressure:"), pressureCombo_);
    form->addRow(tr("Flow:"), flowCombo_);
    form->addRow(tr("Velocity:"), velocityCombo_);
    form->addRow(tr("Area:"), areaCombo_);
    form->addRow(tr("Volume:"), volumeCombo_);
    form->addRow(tr("Precipitation:"), precipitationCombo_);
    form->addRow(tr("Paper:"), paperCombo_);
    form->addRow(tr("Imported CAD Base:"), importedCadBaseCombo_);
    form->addRow(tr("Status Bar Precision:"), precisionSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &UnitSettingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    loadIntoWidgets(settings_);
}

void UnitSettingsDialog::loadIntoWidgets(const irrigation::core::UnitSettings& s) {
    auto selectInt = [](QComboBox* c, int val) {
        int idx = c->findData(val);
        if (idx < 0) {
            // A stored value this combo cannot normally offer: keep it selectable so
            // OK never silently rewrites it to another unit.
            c->addItem(tr("Other (%1)").arg(val), val);
            idx = c->count() - 1;
        }
        c->setCurrentIndex(idx);
    };
    selectInt(presetCombo_, static_cast<int>(s.preset));
    selectInt(distanceCombo_, static_cast<int>(s.distance));
    selectInt(diameterCombo_, static_cast<int>(s.diameter));
    selectInt(pressureCombo_, static_cast<int>(s.pressure));
    selectInt(flowCombo_, static_cast<int>(s.flow));
    selectInt(velocityCombo_, static_cast<int>(s.velocity));
    selectInt(areaCombo_, static_cast<int>(s.area));
    selectInt(volumeCombo_, static_cast<int>(s.volume));
    selectInt(precipitationCombo_, static_cast<int>(s.precipitation));
    selectInt(paperCombo_, static_cast<int>(s.paper));
    selectInt(importedCadBaseCombo_, static_cast<int>(s.importedCadBase));
    precisionSpin_->setValue(s.statusBarPrecision);
}

irrigation::core::UnitSettings UnitSettingsDialog::unitSettings() const {
    return settings_;
}

void UnitSettingsDialog::onApplyPresetClicked() {
    const auto preset = static_cast<irrigation::core::UnitPreset>(
        presetCombo_->currentData().toInt());
    auto presetSettings = irrigation::core::UnitSettings::fromPreset(preset);
    presetSettings.unknown = settings_.unknown;
    loadIntoWidgets(presetSettings);
}

void UnitSettingsDialog::onAcceptClicked() {
    using namespace irrigation::core;
    settings_.preset = static_cast<UnitPreset>(presetCombo_->currentData().toInt());
    settings_.distance = static_cast<LengthUnit>(distanceCombo_->currentData().toInt());
    settings_.diameter = static_cast<LengthUnit>(diameterCombo_->currentData().toInt());
    settings_.pressure = static_cast<PressureUnit>(pressureCombo_->currentData().toInt());
    settings_.flow = static_cast<FlowUnit>(flowCombo_->currentData().toInt());
    settings_.velocity = static_cast<VelocityUnit>(velocityCombo_->currentData().toInt());
    settings_.area = static_cast<AreaUnit>(areaCombo_->currentData().toInt());
    settings_.volume = static_cast<VolumeUnit>(volumeCombo_->currentData().toInt());
    settings_.precipitation = static_cast<PrecipitationUnit>(precipitationCombo_->currentData().toInt());
    settings_.paper = static_cast<PaperUnit>(paperCombo_->currentData().toInt());
    settings_.importedCadBase = static_cast<LengthUnit>(importedCadBaseCombo_->currentData().toInt());
    settings_.statusBarPrecision = precisionSpin_->value();
    accept();
}

// ============================================================================
// WorkspaceSettingsDialog
// ============================================================================

WorkspaceSettingsDialog::WorkspaceSettingsDialog(
    const irrigation::core::WorkspaceSettings& initial,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent),
      settings_(initial),
      units_(units) {
    setObjectName(QStringLiteral("workspaceSettingsDialog"));
    setWindowTitle(tr("Workspace, Grid & Snaps"));
    resize(440, 440);

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    const QString dSuffix = QStringLiteral(" %1").arg(dSym);

    auto toDisp = [this](double vM) {
        return irrigation::core::convertLength(
            vM, irrigation::core::LengthUnit::Meter, units_.distance);
    };

    auto makeDistSpin = [&](const QString& objName, double minM, double maxM, double valM, int dec = 3) {
        auto* s = new QDoubleSpinBox(this);
        s->setObjectName(objName);
        s->setRange(toDisp(minM), toDisp(maxM));
        s->setDecimals(dec);
        s->setSuffix(dSuffix);
        s->setValue(toDisp(valM));
        return s;
    };

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    userOriginEnabledCheck_ = new QCheckBox(tr("Enable custom user origin"), this);
    userOriginEnabledCheck_->setObjectName(QStringLiteral("wsUserOriginEnabledCheck"));
    userOriginEnabledCheck_->setChecked(settings_.userOriginEnabled);

    userOriginXSpin_ = makeDistSpin(QStringLiteral("wsUserOriginXSpin"), -1e7, 1e7, settings_.userOrigin.x);
    userOriginYSpin_ = makeDistSpin(QStringLiteral("wsUserOriginYSpin"), -1e7, 1e7, settings_.userOrigin.y);
    baseSymbolSizeSpin_ = makeDistSpin(QStringLiteral("wsBaseSymbolSizeSpin"), 0.01, 100.0, settings_.baseDatabaseSymbolSizeM);

    defaultPipeLineWidthSpin_ = new QDoubleSpinBox(this);
    defaultPipeLineWidthSpin_->setObjectName(QStringLiteral("wsDefaultPipeLineWidthSpin"));
    defaultPipeLineWidthSpin_->setRange(0.25, 20.0);
    defaultPipeLineWidthSpin_->setDecimals(2);
    defaultPipeLineWidthSpin_->setValue(settings_.defaultPipeLineWidth);

    createWettedRadiiCheck_ = new QCheckBox(tr("Create wetted radii for new outlets"), this);
    createWettedRadiiCheck_->setObjectName(QStringLiteral("wsCreateWettedRadiiCheck"));
    createWettedRadiiCheck_->setChecked(settings_.createWettedRadii);

    gridSpacingXSpin_ = makeDistSpin(QStringLiteral("wsGridSpacingXSpin"), 0.01, 10000.0, settings_.gridSpacingX);
    gridSpacingYSpin_ = makeDistSpin(QStringLiteral("wsGridSpacingYSpin"), 0.01, 10000.0, settings_.gridSpacingY);
    gridOriginXSpin_ = makeDistSpin(QStringLiteral("wsGridOriginXSpin"), -1e7, 1e7, settings_.gridOrigin.x);
    gridOriginYSpin_ = makeDistSpin(QStringLiteral("wsGridOriginYSpin"), -1e7, 1e7, settings_.gridOrigin.y);

    displayGridPointsCheck_ = new QCheckBox(tr("Display grid points"), this);
    displayGridPointsCheck_->setObjectName(QStringLiteral("wsDisplayGridPointsCheck"));
    displayGridPointsCheck_->setChecked(settings_.displayGridPoints);

    orthoAngleSpin_ = new QDoubleSpinBox(this);
    orthoAngleSpin_->setObjectName(QStringLiteral("wsOrthoAngleSpin"));
    orthoAngleSpin_->setRange(-180.0, 180.0);
    orthoAngleSpin_->setDecimals(1);
    orthoAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    orthoAngleSpin_->setValue(settings_.orthoAngleDeg);

    snapTolerancePaperMmSpin_ = new QDoubleSpinBox(this);
    snapTolerancePaperMmSpin_->setObjectName(QStringLiteral("wsSnapPaperMmSpin"));
    snapTolerancePaperMmSpin_->setRange(0.1, 50.0);
    snapTolerancePaperMmSpin_->setDecimals(2);
    snapTolerancePaperMmSpin_->setSuffix(QStringLiteral(" mm"));
    snapTolerancePaperMmSpin_->setValue(settings_.snapTolerancePaperMm);

    minSnapToleranceSpin_ = makeDistSpin(QStringLiteral("wsMinSnapSpin"), 0.001, 100.0, settings_.minSnapToleranceM);
    maxSnapToleranceSpin_ = makeDistSpin(QStringLiteral("wsMaxSnapSpin"), 0.01, 1000.0, settings_.maxSnapToleranceM);

    form->addRow(QString(), userOriginEnabledCheck_);
    form->addRow(tr("User Origin X:"), userOriginXSpin_);
    form->addRow(tr("User Origin Y:"), userOriginYSpin_);
    form->addRow(tr("Base Symbol Size:"), baseSymbolSizeSpin_);
    form->addRow(tr("Default Pipe Line Width:"), defaultPipeLineWidthSpin_);
    form->addRow(QString(), createWettedRadiiCheck_);
    form->addRow(tr("Grid Spacing X:"), gridSpacingXSpin_);
    form->addRow(tr("Grid Spacing Y:"), gridSpacingYSpin_);
    form->addRow(tr("Grid Origin X:"), gridOriginXSpin_);
    form->addRow(tr("Grid Origin Y:"), gridOriginYSpin_);
    form->addRow(QString(), displayGridPointsCheck_);
    form->addRow(tr("Ortho Angle:"), orthoAngleSpin_);
    form->addRow(tr("Snap Tolerance (paper):"), snapTolerancePaperMmSpin_);
    form->addRow(tr("Min Snap Tolerance:"), minSnapToleranceSpin_);
    form->addRow(tr("Max Snap Tolerance:"), maxSnapToleranceSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &WorkspaceSettingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(userOriginEnabledCheck_, &QCheckBox::toggled,
            this, &WorkspaceSettingsDialog::onUserOriginToggled);
    onUserOriginToggled(settings_.userOriginEnabled);
}

irrigation::core::WorkspaceSettings WorkspaceSettingsDialog::workspaceSettings() const {
    return settings_;
}

void WorkspaceSettingsDialog::onUserOriginToggled(bool checked) {
    userOriginXSpin_->setEnabled(checked);
    userOriginYSpin_->setEnabled(checked);
}

void WorkspaceSettingsDialog::onAcceptClicked() {
    auto toM = [this](double vDisp) {
        return irrigation::core::convertLength(
            vDisp, units_.distance, irrigation::core::LengthUnit::Meter);
    };
    settings_.userOriginEnabled = userOriginEnabledCheck_->isChecked();
    settings_.userOrigin = {toM(userOriginXSpin_->value()), toM(userOriginYSpin_->value())};
    settings_.baseDatabaseSymbolSizeM = toM(baseSymbolSizeSpin_->value());
    settings_.defaultPipeLineWidth = defaultPipeLineWidthSpin_->value();
    settings_.createWettedRadii = createWettedRadiiCheck_->isChecked();
    settings_.gridSpacingX = toM(gridSpacingXSpin_->value());
    settings_.gridSpacingY = toM(gridSpacingYSpin_->value());
    settings_.gridOrigin = {toM(gridOriginXSpin_->value()), toM(gridOriginYSpin_->value())};
    settings_.displayGridPoints = displayGridPointsCheck_->isChecked();
    settings_.orthoAngleDeg = orthoAngleSpin_->value();
    settings_.snapTolerancePaperMm = snapTolerancePaperMmSpin_->value();
    settings_.minSnapToleranceM = toM(minSnapToleranceSpin_->value());
    settings_.maxSnapToleranceM = std::max(settings_.minSnapToleranceM,
                                           toM(maxSnapToleranceSpin_->value()));
    accept();
}

// ============================================================================
// AutoBackupSettingsDialog
// ============================================================================

AutoBackupSettingsDialog::AutoBackupSettingsDialog(
    const irrigation::core::AutoBackupSettings& initial,
    QWidget* parent)
    : QDialog(parent),
      settings_(initial) {
    setObjectName(QStringLiteral("autoBackupSettingsDialog"));
    setWindowTitle(tr("Auto-Backup Settings"));
    resize(440, 200);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    enabledCheck_ = new QCheckBox(tr("Enable automatic backups"), this);
    enabledCheck_->setObjectName(QStringLiteral("abEnabledCheck"));
    enabledCheck_->setChecked(settings_.enabled);

    intervalMinutesSpin_ = new QSpinBox(this);
    intervalMinutesSpin_->setObjectName(QStringLiteral("abIntervalSpin"));
    intervalMinutesSpin_->setRange(1, 1440);
    intervalMinutesSpin_->setSuffix(tr(" min"));
    intervalMinutesSpin_->setValue(std::clamp(settings_.intervalMinutes, 1, 1440));

    auto* dirRow = new QHBoxLayout();
    directoryEdit_ = new QLineEdit(QString::fromStdString(settings_.backupDirectory), this);
    directoryEdit_->setObjectName(QStringLiteral("abDirectoryEdit"));
    directoryEdit_->setPlaceholderText(tr("(Default next to project file)"));
    browseButton_ = new QPushButton(tr("Browse..."), this);
    browseButton_->setObjectName(QStringLiteral("abBrowseButton"));
    connect(browseButton_, &QPushButton::clicked,
            this, &AutoBackupSettingsDialog::onBrowseClicked);
    dirRow->addWidget(directoryEdit_, 1);
    dirRow->addWidget(browseButton_);

    retentionDaysSpin_ = new QSpinBox(this);
    retentionDaysSpin_->setObjectName(QStringLiteral("abRetentionSpin"));
    retentionDaysSpin_->setRange(1, 365);
    retentionDaysSpin_->setSuffix(tr(" days"));
    retentionDaysSpin_->setValue(std::clamp(settings_.retentionDays, 1, 365));

    form->addRow(QString(), enabledCheck_);
    form->addRow(tr("Backup Interval:"), intervalMinutesSpin_);
    form->addRow(tr("Backup Directory:"), dirRow);
    form->addRow(tr("Retention Period:"), retentionDaysSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &AutoBackupSettingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(enabledCheck_, &QCheckBox::toggled,
            this, &AutoBackupSettingsDialog::onEnabledToggled);
    onEnabledToggled(settings_.enabled);
}

irrigation::core::AutoBackupSettings AutoBackupSettingsDialog::autoBackupSettings() const {
    return settings_;
}

void AutoBackupSettingsDialog::onEnabledToggled(bool checked) {
    intervalMinutesSpin_->setEnabled(checked);
    directoryEdit_->setEnabled(checked);
    browseButton_->setEnabled(checked);
    retentionDaysSpin_->setEnabled(checked);
}

void AutoBackupSettingsDialog::onBrowseClicked() {
    const QString dir = QFileDialog::getExistingDirectory(
        this,
        tr("Select Auto-Backup Directory"),
        directoryEdit_->text());
    if (!dir.isEmpty()) {
        directoryEdit_->setText(dir);
    }
}

void AutoBackupSettingsDialog::onAcceptClicked() {
    settings_.enabled = enabledCheck_->isChecked();
    settings_.intervalMinutes = intervalMinutesSpin_->value();
    settings_.backupDirectory = directoryEdit_->text().trimmed().toStdString();
    settings_.retentionDays = retentionDaysSpin_->value();
    accept();
}

}  // namespace irrigation::ui
