// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "match_change_dialog.hpp"

#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace irrigation::ui {

QString MatchChangeDialog::entityTypeLabel(irrigation::core::EntityType entityType) {
    using irrigation::core::EntityType;
    switch (entityType) {
        case EntityType::WaterSupply: return QStringLiteral("Water Supply");
        case EntityType::Pipe: return QStringLiteral("Pipe");
        case EntityType::Tape: return QStringLiteral("Tape");
        case EntityType::ControlValve: return QStringLiteral("Control Valve");
        case EntityType::Outlet: return QStringLiteral("Outlet");
        case EntityType::Pump: return QStringLiteral("Pump");
        case EntityType::MiscHydraulic: return QStringLiteral("Misc. Hydraulic");
        case EntityType::HydraulicJunction: return QStringLiteral("Junction");
        case EntityType::IrrigationArea: return QStringLiteral("Area");
        case EntityType::Contour: return QStringLiteral("Contour");
        case EntityType::SpotHeight: return QStringLiteral("Spot Height");
        case EntityType::Wire: return QStringLiteral("Wire");
        case EntityType::Controller: return QStringLiteral("Controller");
        case EntityType::Light: return QStringLiteral("Light");
        case EntityType::MiscElectrical: return QStringLiteral("Misc. Electrical");
        case EntityType::ElectricalJunction: return QStringLiteral("Electrical Junction");
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometric");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Entity");
}

QStringList MatchChangeDialog::fieldsForEntityType(irrigation::core::EntityType entityType) {
    using irrigation::core::EntityType;
    switch (entityType) {
        case EntityType::Pipe:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Line Width"),
                QStringLiteral("Pipe"),
                QStringLiteral("Computer Sized"),
                QStringLiteral("Object Scope")
            };
        case EntityType::Outlet:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Sprinkler"),
                QStringLiteral("Nozzle"),
                QStringLiteral("Pressure"),
                QStringLiteral("Flow"),
                QStringLiteral("Arc"),
                QStringLiteral("Radius"),
                QStringLiteral("Riser"),
                QStringLiteral("Orientation"),
                QStringLiteral("All Fittings"),
                QStringLiteral("Exact Errors"),
                QStringLiteral("Object Scope")
            };
        case EntityType::ControlValve:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
        case EntityType::HydraulicJunction:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Pressure"),
                QStringLiteral("Orientation"),
                QStringLiteral("All Fittings"),
                QStringLiteral("Exact Errors"),
                QStringLiteral("Object Scope")
            };
        case EntityType::WaterSupply:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Pressure"),
                QStringLiteral("Flow"),
                QStringLiteral("Orientation"),
                QStringLiteral("Object Scope")
            };
        case EntityType::Wire:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Line Width"),
                QStringLiteral("Object Scope")
            };
        case EntityType::Controller:
        case EntityType::Light:
        case EntityType::MiscElectrical:
        case EntityType::ElectricalJunction:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Orientation"),
                QStringLiteral("Object Scope")
            };
        case EntityType::IrrigationArea:
        case EntityType::Contour:
        case EntityType::SpotHeight:
        case EntityType::GeometricPrimitive:
        case EntityType::RasterImage:
        case EntityType::Tape:
        default:
            return {
                QStringLiteral("Type"),
                QStringLiteral("Layer"),
                QStringLiteral("Line Width"),
                QStringLiteral("Object Scope")
            };
    }
}

MatchChangeDialog::MatchChangeDialog(
    Mode mode,
    irrigation::core::EntityType entityType,
    QWidget* parent)
    : QDialog(parent),
      mode_(mode) {
    setObjectName(QStringLiteral("matchChangeDialog"));
    const QString typeName = entityTypeLabel(entityType);
    setWindowTitle(mode_ == Mode::ChangeType
                       ? tr("Change Type - %1").arg(typeName)
                       : tr("Delete Type - %1").arg(typeName));
    resize(mode_ == Mode::ChangeType ? 420 : 340, 460);

    auto* root = new QVBoxLayout(this);

    auto* info = new QLabel(
        mode_ == Mode::ChangeType
            ? tr("Select fields to match against existing entities and fields to update:")
            : tr("Select fields to match for deleting entities:"),
        this);
    info->setWordWrap(true);
    root->addWidget(info);

    const QStringList fields = fieldsForEntityType(entityType);
    const int cols = (mode_ == Mode::ChangeType) ? 3 : 2;
    table_ = new QTableWidget(fields.size(), cols, this);
    table_->setObjectName(QStringLiteral("matchChangeTable"));
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    if (mode_ == Mode::ChangeType) {
        table_->setHorizontalHeaderLabels({tr("Field"), tr("Match"), tr("Change")});
        table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    } else {
        table_->setHorizontalHeaderLabels({tr("Field"), tr("Match")});
        table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    }

    for (int i = 0; i < fields.size(); ++i) {
        const QString& fieldName = fields[i];
        const bool isTypeRow = (fieldName == QStringLiteral("Type"));

        auto* labelItem = new QTableWidgetItem(fieldName);
        labelItem->setFlags(labelItem->flags() & ~Qt::ItemIsEditable);
        table_->setItem(i, 0, labelItem);

        auto* matchItem = new QTableWidgetItem();
        if (isTypeRow) {
            // Match on Type is always locked on per spec
            matchItem->setFlags(Qt::ItemIsUserCheckable);
            matchItem->setCheckState(Qt::Checked);
        } else {
            matchItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
            matchItem->setCheckState(Qt::Unchecked);
        }
        table_->setItem(i, 1, matchItem);

        if (mode_ == Mode::ChangeType) {
            auto* changeItem = new QTableWidgetItem();
            if (isTypeRow) {
                changeItem->setFlags(Qt::NoItemFlags);
                changeItem->setCheckState(Qt::Unchecked);
            } else {
                changeItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
                changeItem->setCheckState(Qt::Unchecked);
            }
            table_->setItem(i, 2, changeItem);
        }
    }

    root->addWidget(table_, 1);

    auto* bendGroup = new QGroupBox(tr("Bend Angle Range"), this);
    auto* bendRow = new QHBoxLayout(bendGroup);

    bendMinSpin_ = new QDoubleSpinBox(bendGroup);
    bendMinSpin_->setObjectName(QStringLiteral("matchBendAngleMinSpin"));
    bendMinSpin_->setRange(0.0, 180.0);
    bendMinSpin_->setDecimals(1);
    bendMinSpin_->setSuffix(QStringLiteral("\u00B0"));
    bendMinSpin_->setValue(0.0);

    bendMaxSpin_ = new QDoubleSpinBox(bendGroup);
    bendMaxSpin_->setObjectName(QStringLiteral("matchBendAngleMaxSpin"));
    bendMaxSpin_->setRange(0.0, 180.0);
    bendMaxSpin_->setDecimals(1);
    bendMaxSpin_->setSuffix(QStringLiteral("\u00B0"));
    bendMaxSpin_->setValue(180.0);

    bendRow->addWidget(new QLabel(tr("Min:"), bendGroup));
    bendRow->addWidget(bendMinSpin_);
    bendRow->addSpacing(12);
    bendRow->addWidget(new QLabel(tr("Max:"), bendGroup));
    bendRow->addWidget(bendMaxSpin_);
    root->addWidget(bendGroup);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &MatchChangeDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    matchedFields_.insert(QStringLiteral("Type"));
}

MatchChangeDialog::Mode MatchChangeDialog::mode() const noexcept {
    return mode_;
}

std::set<QString> MatchChangeDialog::matchedFields() const {
    return matchedFields_;
}

std::set<QString> MatchChangeDialog::changedFields() const {
    return changedFields_;
}

QStringList MatchChangeDialog::matchedFieldList() const {
    return QStringList(matchedFields_.begin(), matchedFields_.end());
}

QStringList MatchChangeDialog::changedFieldList() const {
    return QStringList(changedFields_.begin(), changedFields_.end());
}

double MatchChangeDialog::bendAngleMinDeg() const {
    return bendMinSpin_ ? bendMinSpin_->value() : 0.0;
}

double MatchChangeDialog::bendAngleMaxDeg() const {
    return bendMaxSpin_ ? bendMaxSpin_->value() : 180.0;
}

void MatchChangeDialog::onAcceptClicked() {
    if (bendMinSpin_->value() > bendMaxSpin_->value()) {
        QMessageBox::warning(
            this,
            tr("Invalid Bend Angle Range"),
            tr("Minimum bend angle must be less than or equal to maximum bend angle."));
        return;
    }

    matchedFields_.clear();
    changedFields_.clear();

    const int rows = table_->rowCount();
    for (int r = 0; r < rows; ++r) {
        const auto* fieldItem = table_->item(r, 0);
        if (!fieldItem) {
            continue;
        }
        const QString field = fieldItem->text();
        if (const auto* matchItem = table_->item(r, 1)) {
            if (matchItem->checkState() == Qt::Checked) {
                matchedFields_.insert(field);
            }
        }
        if (mode_ == Mode::ChangeType) {
            if (const auto* changeItem = table_->item(r, 2)) {
                if (changeItem->checkState() == Qt::Checked) {
                    changedFields_.insert(field);
                }
            }
        }
    }

    // Type is always locked on for matching
    matchedFields_.insert(QStringLiteral("Type"));
    accept();
}

}  // namespace irrigation::ui
