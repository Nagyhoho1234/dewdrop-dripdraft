// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "fittings_bom_dialogs.hpp"
#include "number_locale.hpp"
#include "path_utils.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QRadioButton>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

#include "irrigation/ui/theme_contract.hpp"

namespace irrigation::ui {

namespace {

QString lengthUnitLabel(irrigation::core::LengthUnit unit) {
    return QString::fromStdString(irrigation::core::lengthUnitSymbol(unit));
}

QString entityTypeDisplayName(irrigation::core::EntityType type) {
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
    return QStringLiteral("Entity");
}

QString bomReportKindTitle(irrigation::core::BomReportKind kind) {
    using irrigation::core::BomReportKind;
    switch (kind) {
        case BomReportKind::Bom: return QStringLiteral("BOM");
        case BomReportKind::ZoneMainlineBom: return QStringLiteral("Zone / Mainline BOM");
        case BomReportKind::BomBySupplier: return QStringLiteral("BOM by Supplier");
        case BomReportKind::JunctionBom: return QStringLiteral("Junction BOM");
        case BomReportKind::BomWithCosts: return QStringLiteral("BOM with Costs");
    }
    return QStringLiteral("BOM");
}

QString pricingBasisDisplayName(irrigation::core::PricingType pricing) {
    using irrigation::core::PricingType;
    switch (pricing) {
        case PricingType::Wholesale: return QStringLiteral("Wholesale");
        case PricingType::Retail: return QStringLiteral("Retail");
        case PricingType::Multiplier: return QStringLiteral("Multiplier");
    }
    return QStringLiteral("Wholesale");
}

int genderToIndex(irrigation::core::ConnectionGender gender) {
    using irrigation::core::ConnectionGender;
    switch (gender) {
        case ConnectionGender::Male: return 0;
        case ConnectionGender::Female: return 1;
        case ConnectionGender::None: return 2;
    }
    return 0;
}

irrigation::core::ConnectionGender indexToGender(int index) {
    using irrigation::core::ConnectionGender;
    switch (index) {
        case 1: return ConnectionGender::Female;
        case 2: return ConnectionGender::None;
        default: return ConnectionGender::Male;
    }
}

QSpinBox* makeQuantitySpinBox(int value, QWidget* parent) {
    auto* spin = new QSpinBox(parent);
    spin->setRange(1, 9999);
    spin->setValue(std::clamp(value, 1, 9999));
    return spin;
}

QDoubleSpinBox* makeMultiplierSpinBox(double value, bool enabled, QWidget* parent) {
    auto* spin = new QDoubleSpinBox(parent);
    spin->setRange(0.0001, 9.9999);
    spin->setDecimals(4);
    spin->setSingleStep(0.01);
    spin->setValue(std::clamp(value, 0.0001, 9.9999));
    spin->setEnabled(enabled);
    return spin;
}

void setupFittingsTable(QTableWidget* table) {
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({
        QStringLiteral("Item ID"),
        QStringLiteral("Quantity"),
        QStringLiteral("Note")
    });
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
}

void appendFittingRow(QTableWidget* table,
                      const irrigation::core::SelectedFittingRecord& record) {
    const int row = table->rowCount();
    table->insertRow(row);

    auto* idItem = new QTableWidgetItem(QString::fromStdString(record.itemId));
    table->setItem(row, 0, idItem);

    auto* qtySpin = makeQuantitySpinBox(record.quantity, table);
    table->setCellWidget(row, 1, qtySpin);

    auto* noteItem = new QTableWidgetItem(QString::fromStdString(record.note));
    table->setItem(row, 2, noteItem);
}

void populateFittingsTable(
    QTableWidget* table,
    const std::vector<irrigation::core::SelectedFittingRecord>& records) {
    table->setRowCount(0);
    for (const auto& rec : records) {
        appendFittingRow(table, rec);
    }
}

std::vector<irrigation::core::SelectedFittingRecord> readFittingsTable(
    const QTableWidget* table) {
    std::vector<irrigation::core::SelectedFittingRecord> out;
    if (!table) {
        return out;
    }
    out.reserve(static_cast<std::size_t>(table->rowCount()));
    for (int r = 0; r < table->rowCount(); ++r) {
        const QString itemId = table->item(r, 0)
                                   ? table->item(r, 0)->text().trimmed()
                                   : QString();
        if (itemId.isEmpty()) {
            continue;
        }
        int qty = 1;
        if (const auto* spin = qobject_cast<QSpinBox*>(table->cellWidget(r, 1))) {
            qty = std::max(1, spin->value());
        }
        const QString note = table->item(r, 2)
                                 ? table->item(r, 2)->text()
                                 : QString();
        irrigation::core::SelectedFittingRecord rec;
        rec.itemId = itemId.toStdString();
        rec.quantity = qty;
        rec.note = note.toStdString();
        out.push_back(std::move(rec));
    }
    return out;
}

void syncEditBarFromSelectedRow(const QTableWidget* table,
                                QLineEdit* itemIdEdit,
                                QSpinBox* quantitySpin,
                                QLineEdit* noteEdit) {
    if (!table || !itemIdEdit || !quantitySpin || !noteEdit) {
        return;
    }
    const int row = table->currentRow();
    if (row < 0 || row >= table->rowCount()) {
        return;
    }
    itemIdEdit->setText(table->item(row, 0) ? table->item(row, 0)->text() : QString());
    if (const auto* spin = qobject_cast<QSpinBox*>(table->cellWidget(row, 1))) {
        quantitySpin->setValue(spin->value());
    }
    noteEdit->setText(table->item(row, 2) ? table->item(row, 2)->text() : QString());
}

void applyAddToFittingsTable(QTableWidget* table,
                             QLineEdit* itemIdEdit,
                             QSpinBox* quantitySpin,
                             QLineEdit* noteEdit) {
    if (!table) {
        return;
    }
    irrigation::core::SelectedFittingRecord rec;
    if (itemIdEdit) {
        rec.itemId = itemIdEdit->text().trimmed().toStdString();
    }
    if (quantitySpin) {
        rec.quantity = std::max(1, quantitySpin->value());
    }
    if (noteEdit) {
        rec.note = noteEdit->text().toStdString();
    }
    appendFittingRow(table, rec);
    const int newRow = table->rowCount() - 1;
    table->selectRow(newRow);
    if (rec.itemId.empty()) {
        if (auto* item = table->item(newRow, 0)) {
            table->editItem(item);
        }
    }
}

void applyReplaceOnFittingsTable(QTableWidget* table,
                                 QLineEdit* itemIdEdit,
                                 QSpinBox* quantitySpin,
                                 QLineEdit* noteEdit) {
    if (!table) {
        return;
    }
    const int row = table->currentRow();
    if (row < 0 || row >= table->rowCount()) {
        return;
    }
    const QString editedId = itemIdEdit ? itemIdEdit->text().trimmed() : QString();
    if (!editedId.isEmpty()) {
        if (auto* idItem = table->item(row, 0)) {
            idItem->setText(editedId);
        }
        if (auto* spin = qobject_cast<QSpinBox*>(table->cellWidget(row, 1))) {
            spin->setValue(quantitySpin ? std::max(1, quantitySpin->value()) : 1);
        }
        if (auto* noteItem = table->item(row, 2)) {
            noteItem->setText(noteEdit ? noteEdit->text() : QString());
        }
    } else if (auto* idItem = table->item(row, 0)) {
        table->editItem(idItem);
    }
}

void applyDeleteOnFittingsTable(QTableWidget* table) {
    if (!table) {
        return;
    }
    const int row = table->currentRow();
    if (row >= 0 && row < table->rowCount()) {
        table->removeRow(row);
    }
}

int batchModeToIndex(irrigation::core::BatchFittingFilterMode mode) {
    using irrigation::core::BatchFittingFilterMode;
    switch (mode) {
        case BatchFittingFilterMode::AllFittings: return 0;
        case BatchFittingFilterMode::ExactErrors: return 1;
        case BatchFittingFilterMode::BendAngleRange: return 2;
    }
    return 0;
}

irrigation::core::BatchFittingFilterMode indexToBatchMode(int index) {
    using irrigation::core::BatchFittingFilterMode;
    switch (index) {
        case 1: return BatchFittingFilterMode::ExactErrors;
        case 2: return BatchFittingFilterMode::BendAngleRange;
        default: return BatchFittingFilterMode::AllFittings;
    }
}

}  // namespace

// ============================================================================
// ShowFittingsDialog
// ============================================================================

ShowFittingsDialog::ShowFittingsDialog(
    irrigation::core::EntityId entityId,
    irrigation::core::EntityType entityType,
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings,
    const QString& fittingError,
    QWidget* parent)
    : QDialog(parent),
      entityId_(entityId),
      entityType_(entityType),
      fittingError_(fittingError),
      fittings_(fittings) {
    setObjectName(QStringLiteral("showFittingsDialog"));
    setWindowTitle(tr("Show Fittings - Entity %1").arg(static_cast<qulonglong>(entityId_)));
    resize(620, 440);

    auto* root = new QVBoxLayout(this);

    auto* infoRow = new QHBoxLayout();
    entityUidLabel_ = new QLabel(
        tr("Entity UID: %1").arg(static_cast<qulonglong>(entityId_)), this);
    entityUidLabel_->setObjectName(QStringLiteral("entityUidLabel"));

    entityTypeLabel_ = new QLabel(
        tr("Type: %1").arg(entityTypeDisplayName(entityType_)), this);
    entityTypeLabel_->setObjectName(QStringLiteral("entityTypeLabel"));

    infoRow->addWidget(entityUidLabel_);
    infoRow->addSpacing(16);
    infoRow->addWidget(entityTypeLabel_);
    infoRow->addStretch();
    root->addLayout(infoRow);

    fittingErrorLabel_ = new QLabel(this);
    fittingErrorLabel_->setObjectName(QStringLiteral("fittingErrorLabel"));
    fittingErrorLabel_->setWordWrap(true);
    if (fittingError_.trimmed().isEmpty()) {
        fittingErrorLabel_->setText(tr("Fitting Selection Error: None"));
    } else {
        fittingErrorLabel_->setText(tr("Fitting Selection Error: %1").arg(fittingError_));
        fittingErrorLabel_->setStyleSheet(QStringLiteral("color: #c62828; font-weight: bold;"));
    }
    root->addWidget(fittingErrorLabel_);

    table_ = new QTableWidget(this);
    table_->setObjectName(QStringLiteral("fittingsTable"));
    setupFittingsTable(table_);
    populateFittingsTable(table_, fittings_);
    connect(table_, &QTableWidget::itemSelectionChanged,
            this, &ShowFittingsDialog::onSelectionChanged);
    root->addWidget(table_, 1);

    auto* editRow = new QHBoxLayout();
    itemIdEdit_ = new QLineEdit(this);
    itemIdEdit_->setObjectName(QStringLiteral("fittingItemIdEdit"));
    itemIdEdit_->setPlaceholderText(tr("Item ID"));

    quantitySpin_ = makeQuantitySpinBox(1, this);
    quantitySpin_->setObjectName(QStringLiteral("fittingQuantitySpin"));

    noteEdit_ = new QLineEdit(this);
    noteEdit_->setObjectName(QStringLiteral("fittingNoteEdit"));
    noteEdit_->setPlaceholderText(tr("Note"));

    editRow->addWidget(new QLabel(tr("Item ID:"), this));
    editRow->addWidget(itemIdEdit_, 2);
    editRow->addWidget(new QLabel(tr("Qty:"), this));
    editRow->addWidget(quantitySpin_);
    editRow->addWidget(new QLabel(tr("Note:"), this));
    editRow->addWidget(noteEdit_, 2);
    root->addLayout(editRow);

    auto* actionRow = new QHBoxLayout();
    addButton_ = new QPushButton(tr("Add"), this);
    addButton_->setObjectName(QStringLiteral("addFittingButton"));
    connect(addButton_, &QPushButton::clicked, this, &ShowFittingsDialog::onAddClicked);

    replaceButton_ = new QPushButton(tr("Replace"), this);
    replaceButton_->setObjectName(QStringLiteral("replaceFittingButton"));
    connect(replaceButton_, &QPushButton::clicked, this, &ShowFittingsDialog::onReplaceClicked);

    deleteButton_ = new QPushButton(tr("Delete"), this);
    deleteButton_->setObjectName(QStringLiteral("deleteFittingButton"));
    connect(deleteButton_, &QPushButton::clicked, this, &ShowFittingsDialog::onDeleteClicked);

    actionRow->addWidget(addButton_);
    actionRow->addWidget(replaceButton_);
    actionRow->addWidget(deleteButton_);
    actionRow->addStretch();
    root->addLayout(actionRow);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ShowFittingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void ShowFittingsDialog::setFittings(
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings) {
    fittings_ = fittings;
    populateFittingsTable(table_, fittings_);
}

std::vector<irrigation::core::SelectedFittingRecord> ShowFittingsDialog::fittings() const {
    return readFittingsTable(table_);
}

QString ShowFittingsDialog::fittingError() const {
    return fittingError_;
}

void ShowFittingsDialog::onAddClicked() {
    applyAddToFittingsTable(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void ShowFittingsDialog::onReplaceClicked() {
    applyReplaceOnFittingsTable(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void ShowFittingsDialog::onDeleteClicked() {
    applyDeleteOnFittingsTable(table_);
}

void ShowFittingsDialog::onSelectionChanged() {
    syncEditBarFromSelectedRow(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void ShowFittingsDialog::onAcceptClicked() {
    fittings_ = readFittingsTable(table_);
    accept();
}

// ============================================================================
// BatchChangeFittingsDialog
// ============================================================================

BatchChangeFittingsDialog::BatchChangeFittingsDialog(
    const irrigation::core::BatchFittingFilter& initialFilter,
    const std::vector<irrigation::core::SelectedFittingRecord>& initialFittings,
    QWidget* parent)
    : QDialog(parent),
      filter_(initialFilter),
      replacementFittings_(initialFittings) {
    setObjectName(QStringLiteral("batchChangeFittingsDialog"));
    setWindowTitle(tr("Batch Change Fittings"));
    resize(660, 500);

    auto* root = new QVBoxLayout(this);

    auto* filterGroup = new QGroupBox(tr("Selection Filter"), this);
    auto* form = new QFormLayout(filterGroup);

    modeCombo_ = new QComboBox(filterGroup);
    modeCombo_->setObjectName(QStringLiteral("batchFilterModeCombo"));
    using irrigation::core::BatchFittingFilterMode;
    modeCombo_->addItem(tr("All Fittings"),
                        static_cast<int>(BatchFittingFilterMode::AllFittings));
    modeCombo_->addItem(tr("Exact Errors"),
                        static_cast<int>(BatchFittingFilterMode::ExactErrors));
    modeCombo_->addItem(tr("Bend Angle Range"),
                        static_cast<int>(BatchFittingFilterMode::BendAngleRange));
    connect(modeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BatchChangeFittingsDialog::onModeChanged);

    exactErrorEdit_ = new QLineEdit(filterGroup);
    exactErrorEdit_->setObjectName(QStringLiteral("batchExactErrorEdit"));
    exactErrorEdit_->setPlaceholderText(tr("Substring of fitting error message"));

    auto* angleRow = new QHBoxLayout();
    minAngleSpin_ = new QDoubleSpinBox(filterGroup);
    minAngleSpin_->setObjectName(QStringLiteral("batchMinBendAngleSpin"));
    minAngleSpin_->setRange(0.0, 180.0);
    minAngleSpin_->setDecimals(1);
    minAngleSpin_->setSuffix(QStringLiteral(" \u00B0"));

    maxAngleSpin_ = new QDoubleSpinBox(filterGroup);
    maxAngleSpin_->setObjectName(QStringLiteral("batchMaxBendAngleSpin"));
    maxAngleSpin_->setRange(0.0, 180.0);
    maxAngleSpin_->setDecimals(1);
    maxAngleSpin_->setSuffix(QStringLiteral(" \u00B0"));

    angleRow->addWidget(new QLabel(tr("Min:"), filterGroup));
    angleRow->addWidget(minAngleSpin_);
    angleRow->addSpacing(12);
    angleRow->addWidget(new QLabel(tr("Max:"), filterGroup));
    angleRow->addWidget(maxAngleSpin_);
    angleRow->addStretch();

    form->addRow(tr("Filter Mode:"), modeCombo_);
    form->addRow(tr("Exact Error Substring:"), exactErrorEdit_);
    form->addRow(tr("Bend Angle Range:"), angleRow);
    root->addWidget(filterGroup);

    auto* fittingsGroup = new QGroupBox(tr("Replacement Fittings"), this);
    auto* fittingsLayout = new QVBoxLayout(fittingsGroup);

    table_ = new QTableWidget(fittingsGroup);
    table_->setObjectName(QStringLiteral("batchReplacementFittingsTable"));
    setupFittingsTable(table_);
    connect(table_, &QTableWidget::itemSelectionChanged,
            this, &BatchChangeFittingsDialog::onSelectionChanged);
    fittingsLayout->addWidget(table_, 1);

    auto* editRow = new QHBoxLayout();
    itemIdEdit_ = new QLineEdit(fittingsGroup);
    itemIdEdit_->setObjectName(QStringLiteral("batchFittingItemIdEdit"));
    itemIdEdit_->setPlaceholderText(tr("Item ID"));

    quantitySpin_ = makeQuantitySpinBox(1, fittingsGroup);
    quantitySpin_->setObjectName(QStringLiteral("batchFittingQuantitySpin"));

    noteEdit_ = new QLineEdit(fittingsGroup);
    noteEdit_->setObjectName(QStringLiteral("batchFittingNoteEdit"));
    noteEdit_->setPlaceholderText(tr("Note"));

    editRow->addWidget(new QLabel(tr("Item ID:"), fittingsGroup));
    editRow->addWidget(itemIdEdit_, 2);
    editRow->addWidget(new QLabel(tr("Qty:"), fittingsGroup));
    editRow->addWidget(quantitySpin_);
    editRow->addWidget(new QLabel(tr("Note:"), fittingsGroup));
    editRow->addWidget(noteEdit_, 2);
    fittingsLayout->addLayout(editRow);

    auto* actionRow = new QHBoxLayout();
    addButton_ = new QPushButton(tr("Add"), fittingsGroup);
    addButton_->setObjectName(QStringLiteral("batchAddFittingButton"));
    connect(addButton_, &QPushButton::clicked,
            this, &BatchChangeFittingsDialog::onAddClicked);

    replaceButton_ = new QPushButton(tr("Replace"), fittingsGroup);
    replaceButton_->setObjectName(QStringLiteral("batchReplaceFittingButton"));
    connect(replaceButton_, &QPushButton::clicked,
            this, &BatchChangeFittingsDialog::onReplaceClicked);

    deleteButton_ = new QPushButton(tr("Delete"), fittingsGroup);
    deleteButton_->setObjectName(QStringLiteral("batchDeleteFittingButton"));
    connect(deleteButton_, &QPushButton::clicked,
            this, &BatchChangeFittingsDialog::onDeleteClicked);

    actionRow->addWidget(addButton_);
    actionRow->addWidget(replaceButton_);
    actionRow->addWidget(deleteButton_);
    actionRow->addStretch();
    fittingsLayout->addLayout(actionRow);

    root->addWidget(fittingsGroup, 1);

    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("batchFittingErrorLabel"));
    errorLabel_->setStyleSheet(QStringLiteral("color: #c62828;"));
    errorLabel_->setVisible(false);
    root->addWidget(errorLabel_);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted,
            this, &BatchChangeFittingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    setFilter(filter_);
    setReplacementFittings(replacementFittings_);
}

void BatchChangeFittingsDialog::setFilter(
    const irrigation::core::BatchFittingFilter& filter) {
    filter_ = filter;
    {
        QSignalBlocker blocker(modeCombo_);
        modeCombo_->setCurrentIndex(batchModeToIndex(filter.mode));
    }
    exactErrorEdit_->setText(QString::fromStdString(filter.exactErrorSubstring));
    minAngleSpin_->setValue(std::clamp(filter.minBendAngleDeg, 0.0, 180.0));
    maxAngleSpin_->setValue(std::clamp(filter.maxBendAngleDeg, 0.0, 180.0));
    updateFilterFieldStates();
}

irrigation::core::BatchFittingFilter BatchChangeFittingsDialog::filter() const {
    irrigation::core::BatchFittingFilter out;
    out.mode = indexToBatchMode(modeCombo_->currentIndex());
    out.exactErrorSubstring = exactErrorEdit_->text().trimmed().toStdString();
    out.minBendAngleDeg = minAngleSpin_->value();
    out.maxBendAngleDeg = maxAngleSpin_->value();
    return out;
}

void BatchChangeFittingsDialog::setReplacementFittings(
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings) {
    replacementFittings_ = fittings;
    populateFittingsTable(table_, replacementFittings_);
}

std::vector<irrigation::core::SelectedFittingRecord>
BatchChangeFittingsDialog::replacementFittings() const {
    return readFittingsTable(table_);
}

void BatchChangeFittingsDialog::onModeChanged(int /*index*/) {
    updateFilterFieldStates();
}

void BatchChangeFittingsDialog::updateFilterFieldStates() {
    using irrigation::core::BatchFittingFilterMode;
    const auto mode = indexToBatchMode(modeCombo_->currentIndex());
    exactErrorEdit_->setEnabled(mode == BatchFittingFilterMode::ExactErrors);
    const bool isAngle = (mode == BatchFittingFilterMode::BendAngleRange);
    minAngleSpin_->setEnabled(isAngle);
    maxAngleSpin_->setEnabled(isAngle);
}

void BatchChangeFittingsDialog::onAddClicked() {
    applyAddToFittingsTable(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void BatchChangeFittingsDialog::onReplaceClicked() {
    applyReplaceOnFittingsTable(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void BatchChangeFittingsDialog::onDeleteClicked() {
    applyDeleteOnFittingsTable(table_);
}

void BatchChangeFittingsDialog::onSelectionChanged() {
    syncEditBarFromSelectedRow(table_, itemIdEdit_, quantitySpin_, noteEdit_);
}

void BatchChangeFittingsDialog::onAcceptClicked() {
    const auto candidate = filter();
    if (candidate.mode == irrigation::core::BatchFittingFilterMode::BendAngleRange &&
        candidate.minBendAngleDeg > candidate.maxBendAngleDeg) {
        errorLabel_->setText(tr("Minimum bend angle must not exceed maximum bend angle."));
        errorLabel_->setVisible(true);
        return;
    }
    errorLabel_->setVisible(false);
    filter_ = candidate;
    replacementFittings_ = readFittingsTable(table_);
    accept();
}

// ============================================================================
// PipeFittingMatchDialog
// ============================================================================

namespace {

std::vector<irrigation::core::PipeFittingMatchEntry> defaultPipeFittingMatchEntries() {
    using irrigation::core::ConnectionGender;
    using irrigation::core::PipeFittingMatchEntry;
    return {
        PipeFittingMatchEntry{"ALU", ConnectionGender::Male,   "S", "ALUM", 10.0, 0.0, 1.0, 0.0, {}},
        PipeFittingMatchEntry{"DL1", ConnectionGender::Female, "S", "DL1",  90.0, 0.0, 1.0, 0.0, {}},
        PipeFittingMatchEntry{"DLN", ConnectionGender::Female, "S", "LDP",  90.0, 0.0, 1.0, 0.0, {}},
        PipeFittingMatchEntry{"FCP", ConnectionGender::Male,   "S", "",      0.0, 0.0, 1.0, 0.0, {}},
        PipeFittingMatchEntry{"HDP", ConnectionGender::Male,   "S", "LLDP", 20.0, 0.0, 1.0, 0.0, {}},
    };
}

}  // namespace

PipeFittingMatchDialog::PipeFittingMatchDialog(
    const std::vector<irrigation::core::PipeFittingMatchEntry>& entries,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      entries_(entries) {
    if (entries_.empty()) {
        entries_ = defaultPipeFittingMatchEntries();
    }
    setObjectName(QStringLiteral("pipeFittingMatchDialog"));
    setWindowTitle(tr("Pipe Fitting Matching Table"));
    resize(880, 440);

    const QString dSym = lengthUnitLabel(units_.distance);
    auto* root = new QVBoxLayout(this);

    table_ = new QTableWidget(this);
    table_->setObjectName(QStringLiteral("pipeFittingMatchTable"));
    table_->setColumnCount(8);
    table_->setHorizontalHeaderLabels({
        tr("Pipe Type"),
        tr("Connection Gender"),
        tr("Connection Type"),
        tr("Fitting Type"),
        tr("Max. Angle (\u00B0)"),
        tr("Extra Allow. (%)"),
        tr("Rounding (%1)").arg(dSym),
        tr("Roll/Len (%1)").arg(dSym)
    });
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->verticalHeader()->setVisible(true);
    root->addWidget(table_, 1);

    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("pipeFittingMatchErrorLabel"));
    errorLabel_->setStyleSheet(QStringLiteral("color: #c62828;"));
    errorLabel_->setVisible(false);
    root->addWidget(errorLabel_);

    for (const auto& entry : entries_) {
        appendRow(entry);
    }

    auto* buttonRow = new QHBoxLayout();
    addButton_ = new QPushButton(tr("Insert"), this);
    addButton_->setObjectName(QStringLiteral("addPipeMatchButton"));
    connect(addButton_, &QPushButton::clicked,
            this, &PipeFittingMatchDialog::onAddRowClicked);

    deleteButton_ = new QPushButton(tr("Remove"), this);
    deleteButton_->setObjectName(QStringLiteral("deletePipeMatchButton"));
    connect(deleteButton_, &QPushButton::clicked,
            this, &PipeFittingMatchDialog::onDeleteRowClicked);

    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(deleteButton_);
    buttonRow->addStretch();

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted,
            this, &PipeFittingMatchDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttonRow->addWidget(buttons);
    root->addLayout(buttonRow);
}

void PipeFittingMatchDialog::appendRow(
    const irrigation::core::PipeFittingMatchEntry& entry) {
    const int row = table_->rowCount();
    table_->insertRow(row);

    table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(entry.pipeType)));

    // Stacked in-cell Male/Female radios (neither checked = no gender).
    auto* genderCell = new QWidget(table_);
    genderCell->setObjectName(QStringLiteral("pipeMatchGenderCell"));
    auto* genderLayout = new QVBoxLayout(genderCell);
    genderLayout->setContentsMargins(4, 0, 4, 0);
    genderLayout->setSpacing(0);
    auto* maleRadio = new QRadioButton(tr("Male"), genderCell);
    maleRadio->setObjectName(QStringLiteral("pipeMatchMaleRadio"));
    auto* femaleRadio = new QRadioButton(tr("Female"), genderCell);
    femaleRadio->setObjectName(QStringLiteral("pipeMatchFemaleRadio"));
    genderLayout->addWidget(maleRadio);
    genderLayout->addWidget(femaleRadio);
    maleRadio->setChecked(genderToIndex(entry.gender) == 0);
    femaleRadio->setChecked(genderToIndex(entry.gender) == 1);
    table_->setCellWidget(row, 1, genderCell);
    table_->setRowHeight(row, 48);

    table_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(entry.connectionType)));
    table_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(entry.fittingType)));

    auto* maxAngleSpin = new QDoubleSpinBox(table_);
    maxAngleSpin->setRange(0.0, 180.0);
    maxAngleSpin->setDecimals(1);
    maxAngleSpin->setValue(std::clamp(entry.maxAngleDeg, 0.0, 180.0));
    table_->setCellWidget(row, 4, maxAngleSpin);

    auto* extraSpin = new QDoubleSpinBox(table_);
    extraSpin->setRange(0.0, 1000.0);
    extraSpin->setDecimals(2);
    extraSpin->setValue(std::clamp(entry.extraAllowancePct, 0.0, 1000.0));
    table_->setCellWidget(row, 5, extraSpin);

    auto* roundSpin = new QDoubleSpinBox(table_);
    roundSpin->setRange(0.0, 10000.0);
    roundSpin->setDecimals(3);
    roundSpin->setValue(std::max(0.0, irrigation::core::convertLength(
        entry.roundingM, irrigation::core::LengthUnit::Meter, units_.distance)));
    table_->setCellWidget(row, 6, roundSpin);

    auto* rollSpin = new QDoubleSpinBox(table_);
    rollSpin->setRange(0.0, 100000.0);
    rollSpin->setDecimals(3);
    rollSpin->setValue(std::max(0.0, irrigation::core::convertLength(
        entry.rollLengthM, irrigation::core::LengthUnit::Meter, units_.distance)));
    table_->setCellWidget(row, 7, rollSpin);

    auto checkRollMultiple = [this]() {
        if (!table_ || !errorLabel_) {
            return;
        }
        for (int r = 0; r < table_->rowCount(); ++r) {
            const auto* rSpin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 6));
            const auto* lSpin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 7));
            if (!rSpin || !lSpin) {
                continue;
            }
            const double rounding = rSpin->value();
            const double rollLen = lSpin->value();
            if (rollLen > 1e-9 && rounding > 1e-9) {
                const double rem = std::fmod(rollLen, rounding);
                if (rem > 1e-4 && std::abs(rem - rounding) > 1e-4) {
                    errorLabel_->setStyleSheet(QStringLiteral("color: #c25e00;"));
                    errorLabel_->setText(
                        tr("Warning: Row %1 Roll/Len is not an integer multiple of Rounding.")
                            .arg(r + 1));
                    errorLabel_->setVisible(true);
                    return;
                }
            }
        }
        errorLabel_->setStyleSheet(QStringLiteral("color: #c62828;"));
        errorLabel_->clear();
        errorLabel_->setVisible(false);
    };
    connect(roundSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            table_, [checkRollMultiple](double) { checkRollMultiple(); });
    connect(rollSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            table_, [checkRollMultiple](double) { checkRollMultiple(); });
}

std::vector<irrigation::core::PipeFittingMatchEntry>
PipeFittingMatchDialog::entries() const {
    return entries_;
}

void PipeFittingMatchDialog::onAddRowClicked() {
    appendRow(irrigation::core::PipeFittingMatchEntry{});
    table_->selectRow(table_->rowCount() - 1);
}

void PipeFittingMatchDialog::onDeleteRowClicked() {
    const int row = table_->currentRow();
    if (row >= 0 && row < table_->rowCount()) {
        table_->removeRow(row);
    }
}

void PipeFittingMatchDialog::onAcceptClicked() {
    std::vector<irrigation::core::PipeFittingMatchEntry> parsed;
    parsed.reserve(static_cast<std::size_t>(table_->rowCount()));

    for (int r = 0; r < table_->rowCount(); ++r) {
        QString pipeType = table_->item(r, 0) ? table_->item(r, 0)->text().trimmed() : QString();
        QString connType = table_->item(r, 2) ? table_->item(r, 2)->text().trimmed() : QString();
        QString fitType = table_->item(r, 3) ? table_->item(r, 3)->text().trimmed() : QString();

        if (pipeType.isEmpty() && connType.isEmpty() && fitType.isEmpty()) {
            continue;
        }
        if (pipeType.isEmpty()) {
            errorLabel_->setText(tr("Row %1: Pipe Type is required.").arg(r + 1));
            errorLabel_->setVisible(true);
            return;
        }
        if (pipeType.size() > 4) {
            errorLabel_->setText(
                tr("Row %1: Pipe Type must be at most 4 characters.").arg(r + 1));
            errorLabel_->setVisible(true);
            return;
        }
        if (fitType.size() > 4) {
            errorLabel_->setText(
                tr("Row %1: Fitting Type must be at most 4 characters.").arg(r + 1));
            errorLabel_->setVisible(true);
            return;
        }

        irrigation::core::PipeFittingMatchEntry entry;
        entry.pipeType = pipeType.toStdString();
        if (const auto* genderCell = table_->cellWidget(r, 1)) {
            const auto* male = genderCell->findChild<QRadioButton*>(QStringLiteral("pipeMatchMaleRadio"));
            const auto* female = genderCell->findChild<QRadioButton*>(QStringLiteral("pipeMatchFemaleRadio"));
            entry.gender = indexToGender((male && male->isChecked()) ? 0 : ((female && female->isChecked()) ? 1 : 2));
        }
        entry.connectionType = connType.left(1).toStdString();
        entry.fittingType = fitType.toStdString();
        if (const auto* spin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 4))) {
            entry.maxAngleDeg = spin->value();
        }
        if (const auto* spin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 5))) {
            entry.extraAllowancePct = spin->value();
        }
        if (const auto* spin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 6))) {
            entry.roundingM = irrigation::core::convertLength(
                spin->value(), units_.distance, irrigation::core::LengthUnit::Meter);
        }
        if (const auto* spin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 7))) {
            entry.rollLengthM = irrigation::core::convertLength(
                spin->value(), units_.distance, irrigation::core::LengthUnit::Meter);
        }
        parsed.push_back(std::move(entry));
    }

    errorLabel_->setVisible(false);
    entries_ = std::move(parsed);
    accept();
}

// ============================================================================
// SupplierMultipliersDialog
// ============================================================================

SupplierMultipliersDialog::SupplierMultipliersDialog(
    const std::vector<irrigation::core::SupplierMultiplierEntry>& entries,
    QWidget* parent)
    : QDialog(parent),
      entries_(entries) {
    setObjectName(QStringLiteral("supplierMultipliersDialog"));
    setWindowTitle(tr("Supplier Code Multipliers"));
    resize(980, 480);

    auto* root = new QVBoxLayout(this);

    auto* topRow = new QHBoxLayout();
    topRow->addWidget(
        new QLabel(tr("Configure supplier discount/markup multipliers (up to 260 rows):"), this));
    topRow->addStretch();
    countLabel_ = new QLabel(this);
    countLabel_->setObjectName(QStringLiteral("supplierCountLabel"));
    topRow->addWidget(countLabel_);
    root->addLayout(topRow);

    table_ = new QTableWidget(this);
    table_->setObjectName(QStringLiteral("supplierMultipliersTable"));
    table_->setColumnCount(10);
    table_->setHorizontalHeaderLabels({
        tr("Description"),
        tr("Code"),
        tr("Base Price"),
        tr("Mult A"),
        tr("Use B"),
        tr("Mult B"),
        tr("Use C"),
        tr("Mult C"),
        tr("Use D"),
        tr("Mult D")
    });
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int col = 1; col < 10; ++col) {
        table_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    }
    table_->verticalHeader()->setVisible(true);
    connect(table_, &QTableWidget::itemChanged,
            this, &SupplierMultipliersDialog::onTableItemChanged);
    root->addWidget(table_, 1);

    const std::size_t limit = std::min<std::size_t>(
        entries_.size(), static_cast<std::size_t>(kMaxSupplierMultipliers));
    for (std::size_t i = 0; i < limit; ++i) {
        appendRow(entries_[i]);
    }
    updateRowCountUi();

    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("supplierMultipliersErrorLabel"));
    errorLabel_->setStyleSheet(QStringLiteral("color: #c62828;"));
    errorLabel_->setVisible(false);
    root->addWidget(errorLabel_);

    auto* buttonRow = new QHBoxLayout();
    addButton_ = new QPushButton(tr("Insert"), this);
    addButton_->setObjectName(QStringLiteral("addSupplierButton"));
    connect(addButton_, &QPushButton::clicked,
            this, &SupplierMultipliersDialog::onAddRowClicked);

    deleteButton_ = new QPushButton(tr("Remove"), this);
    deleteButton_->setObjectName(QStringLiteral("deleteSupplierButton"));
    connect(deleteButton_, &QPushButton::clicked,
            this, &SupplierMultipliersDialog::onDeleteRowClicked);

    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(deleteButton_);
    buttonRow->addStretch();

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted,
            this, &SupplierMultipliersDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttonRow->addWidget(buttons);
    root->addLayout(buttonRow);
}

void SupplierMultipliersDialog::appendRow(
    const irrigation::core::SupplierMultiplierEntry& entry) {
    if (table_->rowCount() >= kMaxSupplierMultipliers) {
        return;
    }
    populating_ = true;
    const int row = table_->rowCount();
    table_->insertRow(row);

    table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(entry.description)));
    table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(entry.supplierCode)));

    // Stacked in-cell Wholesale/Retail radio buttons (DIALOGS_AND_CONTROLS 6.4 #3).
    auto* baseCell = new QWidget(table_);
    baseCell->setObjectName(QStringLiteral("supplierBasePriceCell"));
    auto* baseLayout = new QVBoxLayout(baseCell);
    baseLayout->setContentsMargins(4, 0, 4, 0);
    baseLayout->setSpacing(0);
    auto* wholesaleRadio = new QRadioButton(tr("Wholesale"), baseCell);
    wholesaleRadio->setObjectName(QStringLiteral("supplierBaseWholesaleRadio"));
    auto* retailRadio = new QRadioButton(tr("Retail"), baseCell);
    retailRadio->setObjectName(QStringLiteral("supplierBaseRetailRadio"));
    baseLayout->addWidget(wholesaleRadio);
    baseLayout->addWidget(retailRadio);
    if (entry.basePrice == irrigation::core::BasePriceType::Retail) {
        retailRadio->setChecked(true);
    } else {
        wholesaleRadio->setChecked(true);
    }
    table_->setCellWidget(row, 2, baseCell);
    table_->setRowHeight(row, 48);

    table_->setCellWidget(row, 3, makeMultiplierSpinBox(entry.multiplierA, true, table_));

    auto makeCheckItem = [](bool checked) {
        auto* item = new QTableWidgetItem();
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        return item;
    };

    table_->setItem(row, 4, makeCheckItem(entry.multiplierBEnabled));
    table_->setCellWidget(
        row, 5, makeMultiplierSpinBox(entry.multiplierB, entry.multiplierBEnabled, table_));

    table_->setItem(row, 6, makeCheckItem(entry.multiplierCEnabled));
    table_->setCellWidget(
        row, 7, makeMultiplierSpinBox(entry.multiplierC, entry.multiplierCEnabled, table_));

    table_->setItem(row, 8, makeCheckItem(entry.multiplierDEnabled));
    table_->setCellWidget(
        row, 9, makeMultiplierSpinBox(entry.multiplierD, entry.multiplierDEnabled, table_));

    populating_ = false;
}

void SupplierMultipliersDialog::updateRowCountUi() {
    const int count = table_ ? table_->rowCount() : 0;
    if (countLabel_) {
        countLabel_->setText(tr("%1 / %2").arg(count).arg(kMaxSupplierMultipliers));
    }
    if (addButton_) {
        addButton_->setEnabled(count < kMaxSupplierMultipliers);
    }
}

std::vector<irrigation::core::SupplierMultiplierEntry>
SupplierMultipliersDialog::entries() const {
    return entries_;
}

void SupplierMultipliersDialog::onAddRowClicked() {
    if (table_->rowCount() >= kMaxSupplierMultipliers) {
        return;
    }
    appendRow(irrigation::core::SupplierMultiplierEntry{});
    table_->selectRow(table_->rowCount() - 1);
    updateRowCountUi();
}

void SupplierMultipliersDialog::onDeleteRowClicked() {
    const int row = table_->currentRow();
    if (row >= 0 && row < table_->rowCount()) {
        table_->removeRow(row);
        updateRowCountUi();
    }
}

void SupplierMultipliersDialog::onTableItemChanged(QTableWidgetItem* item) {
    if (populating_ || !item) {
        return;
    }
    const int col = item->column();
    if (col == 4 || col == 6 || col == 8) {
        const bool enabled = (item->checkState() == Qt::Checked);
        if (auto* spin = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(item->row(), col + 1))) {
            spin->setEnabled(enabled);
        }
    }
}

void SupplierMultipliersDialog::onAcceptClicked() {
    std::vector<irrigation::core::SupplierMultiplierEntry> parsed;
    const int rowLimit = std::min(table_->rowCount(), kMaxSupplierMultipliers);
    parsed.reserve(static_cast<std::size_t>(rowLimit));

    for (int r = 0; r < rowLimit; ++r) {
        const QString desc = table_->item(r, 0) ? table_->item(r, 0)->text().trimmed() : QString();
        const QString code = table_->item(r, 1) ? table_->item(r, 1)->text().trimmed() : QString();
        if (desc.isEmpty() && code.isEmpty()) {
            continue;
        }
        if (code.size() > 4) {
            errorLabel_->setText(
                tr("Row %1: Supplier Code must be at most 4 characters.").arg(r + 1));
            errorLabel_->setVisible(true);
            return;
        }

        irrigation::core::SupplierMultiplierEntry entry;
        entry.description = desc.toStdString();
        entry.supplierCode = code.toStdString();
        if (const auto* baseCell = table_->cellWidget(r, 2)) {
            const auto* retailRadio = baseCell->findChild<QRadioButton*>(
                QStringLiteral("supplierBaseRetailRadio"));
            entry.basePrice = (retailRadio && retailRadio->isChecked())
                                  ? irrigation::core::BasePriceType::Retail
                                  : irrigation::core::BasePriceType::Wholesale;
        }
        if (const auto* spinA = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 3))) {
            entry.multiplierA = spinA->value();
        }
        entry.multiplierBEnabled =
            table_->item(r, 4) && table_->item(r, 4)->checkState() == Qt::Checked;
        if (const auto* spinB = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 5))) {
            entry.multiplierB = spinB->value();
        }
        entry.multiplierCEnabled =
            table_->item(r, 6) && table_->item(r, 6)->checkState() == Qt::Checked;
        if (const auto* spinC = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 7))) {
            entry.multiplierC = spinC->value();
        }
        entry.multiplierDEnabled =
            table_->item(r, 8) && table_->item(r, 8)->checkState() == Qt::Checked;
        if (const auto* spinD = qobject_cast<QDoubleSpinBox*>(table_->cellWidget(r, 9))) {
            entry.multiplierD = spinD->value();
        }
        parsed.push_back(std::move(entry));
    }

    errorLabel_->setVisible(false);
    entries_ = std::move(parsed);
    accept();
}

// ============================================================================
// CostingReportOptionsDialog
// ============================================================================

CostingReportOptionsDialog::CostingReportOptionsDialog(
    const irrigation::core::CostingReportOptions& options,
    QWidget* parent)
    : QDialog(parent),
      options_(options) {
    setObjectName(QStringLiteral("costingReportOptionsDialog"));
    setWindowTitle(tr("Select Items to Report"));
    resize(380, 360);

    auto* root = new QVBoxLayout(this);

    // Exactly 10 checkboxes (DIALOGS_AND_CONTROLS 6.4 item 4).
    auto makeCheck = [this, root](const QString& text, const QString& objectName) {
        auto* cb = new QCheckBox(text, this);
        cb->setObjectName(objectName);
        root->addWidget(cb);
        return cb;
    };
    includePipesCheck_ = makeCheck(tr("Pipes"), QStringLiteral("includePipesCheck"));
    includeOutletsCheck_ = makeCheck(tr("Sprinklers"), QStringLiteral("includeOutletsCheck"));
    includeNozzlesCheck_ = makeCheck(tr("Nozzles"), QStringLiteral("includeNozzlesCheck"));
    includeValvesCheck_ = makeCheck(tr("Control Valves, Misc. Hydraulic"), QStringLiteral("includeValvesCheck"));
    includeOutletConnectorsCheck_ = makeCheck(tr("Outlet Connectors"), QStringLiteral("includeOutletConnectorsCheck"));
    includeFittingsCheck_ = makeCheck(tr("Fittings"), QStringLiteral("includeFittingsCheck"));
    includeElectricalCheck_ = makeCheck(tr("Electrical Items"), QStringLiteral("includeElectricalCheck"));
    includeMiscellaneousCheck_ = makeCheck(tr("Miscellaneous Items"), QStringLiteral("includeMiscellaneousCheck"));
    includeFittingErrorsCheck_ = makeCheck(tr("Fittings Selection Errors"), QStringLiteral("includeFittingErrorsCheck"));
    expandUsageXCheck_ = makeCheck(tr("Exploded Assemblies"), QStringLiteral("expandUsageXCheck"));

    root->addStretch();

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted,
            this, &CostingReportOptionsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    applyOptionsToWidgets(options_);
}

irrigation::core::CostingReportOptions CostingReportOptionsDialog::options() const {
    return options_;
}

void CostingReportOptionsDialog::applyOptionsToWidgets(
    const irrigation::core::CostingReportOptions& options) {
    includePipesCheck_->setChecked(options.includePipes);
    includeOutletsCheck_->setChecked(options.includeOutlets);
    includeNozzlesCheck_->setChecked(options.includeNozzles);
    // Combined checkbox covers valves, pumps and other hydraulics.
    includeValvesCheck_->setChecked(options.includeValves || options.includeOtherHydraulics || options.includePumps);
    includeOutletConnectorsCheck_->setChecked(options.includeOutletConnectors);
    includeFittingsCheck_->setChecked(options.includeFittings);
    includeElectricalCheck_->setChecked(options.includeElectrical);
    includeMiscellaneousCheck_->setChecked(options.includeMiscellaneous);
    includeFittingErrorsCheck_->setChecked(options.includeFittingSelectionErrors);
    expandUsageXCheck_->setChecked(options.expandUsageXAssemblies);
}

void CostingReportOptionsDialog::onAcceptClicked() {
    options_.includePipes = includePipesCheck_->isChecked();
    options_.includeOutlets = includeOutletsCheck_->isChecked();
    options_.includeNozzles = includeNozzlesCheck_->isChecked();
    const bool hyd = includeValvesCheck_->isChecked();
    options_.includeValves = hyd;
    options_.includeOtherHydraulics = hyd;
    options_.includePumps = hyd;
    options_.includeOutletConnectors = includeOutletConnectorsCheck_->isChecked();
    options_.includeFittings = includeFittingsCheck_->isChecked();
    options_.includeElectrical = includeElectricalCheck_->isChecked();
    options_.includeMiscellaneous = includeMiscellaneousCheck_->isChecked();
    options_.includeFittingSelectionErrors = includeFittingErrorsCheck_->isChecked();
    options_.expandUsageXAssemblies = expandUsageXCheck_->isChecked();
    accept();
}
// ============================================================================
// BomReportViewerDialog
// ============================================================================

BomReportViewerDialog::BomReportViewerDialog(
    const irrigation::core::Project& project,
    irrigation::core::BomReportKind initialKind,
    const irrigation::core::CostingReportOptions& costingOptions,
    const irrigation::core::FittingSelectionReport* fittingReport,
    const irrigation::core::IBomCostingEngine* bomEngine,
    const irrigation::core::IHydraulicReportGenerator* reportGenerator,
    QWidget* parent)
    : QDialog(parent),
      project_(project),
      costingOptions_(costingOptions),
      currentKind_(initialKind) {
    if (fittingReport) {
        fittingReport_ = *fittingReport;
    }
    if (bomEngine) {
        bomEngine_ = bomEngine;
    } else {
        ownedBomEngine_ = irrigation::core::createBomCostingEngine();
        bomEngine_ = ownedBomEngine_.get();
    }
    if (reportGenerator) {
        reportGenerator_ = reportGenerator;
    } else {
        ownedReportGenerator_ = irrigation::core::createHydraulicReportGenerator();
        reportGenerator_ = ownedReportGenerator_.get();
    }

    setObjectName(QStringLiteral("bomReportViewerDialog"));
    setWindowTitle(tr("BOM & Costing Reports"));
    resize(920, 640);

    auto* root = new QVBoxLayout(this);

    auto* topRow = new QHBoxLayout();
    topRow->addWidget(new QLabel(tr("Report:"), this));

    kindCombo_ = new QComboBox(this);
    kindCombo_->setObjectName(QStringLiteral("bomReportKindCombo"));
    using irrigation::core::BomReportKind;
    kindCombo_->addItem(bomReportKindTitle(BomReportKind::Bom),
                        static_cast<int>(BomReportKind::Bom));
    kindCombo_->addItem(bomReportKindTitle(BomReportKind::ZoneMainlineBom),
                        static_cast<int>(BomReportKind::ZoneMainlineBom));
    kindCombo_->addItem(bomReportKindTitle(BomReportKind::BomBySupplier),
                        static_cast<int>(BomReportKind::BomBySupplier));
    kindCombo_->addItem(bomReportKindTitle(BomReportKind::JunctionBom),
                        static_cast<int>(BomReportKind::JunctionBom));
    kindCombo_->addItem(bomReportKindTitle(BomReportKind::BomWithCosts),
                        static_cast<int>(BomReportKind::BomWithCosts));
    const int initialIdx = kindCombo_->findData(static_cast<int>(initialKind));
    kindCombo_->setCurrentIndex(initialIdx >= 0 ? initialIdx : 0);
    connect(kindCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BomReportViewerDialog::onKindComboChanged);
    topRow->addWidget(kindCombo_);

    topRow->addSpacing(16);
    pricingBasisLabel_ = new QLabel(this);
    pricingBasisLabel_->setObjectName(QStringLiteral("pricingBasisLabel"));
    topRow->addWidget(pricingBasisLabel_);

    topRow->addStretch();

    grandTotalLabel_ = new QLabel(this);
    grandTotalLabel_->setObjectName(QStringLiteral("grandTotalLabel"));
    grandTotalLabel_->setStyleSheet(QStringLiteral("font-weight: bold;"));
    topRow->addWidget(grandTotalLabel_);
    root->addLayout(topRow);

    reportBrowser_ = new QTextBrowser(this);
    reportBrowser_->setObjectName(QStringLiteral("reportBrowser"));
    reportBrowser_->setOpenExternalLinks(false);
    root->addWidget(reportBrowser_, 1);

    auto* buttonRow = new QHBoxLayout();
    printButton_ = new QPushButton(tr("Print"), this);
    printButton_->setObjectName(QStringLiteral("bomPrintButton"));
    printButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::ReportPrint));
    connect(printButton_, &QPushButton::clicked, this, &BomReportViewerDialog::onPrintClicked);

    previewButton_ = new QPushButton(tr("Preview"), this);
    previewButton_->setObjectName(QStringLiteral("bomPreviewButton"));
    connect(previewButton_, &QPushButton::clicked,
            this, &BomReportViewerDialog::onPreviewClicked);

    copyButton_ = new QPushButton(tr("Copy"), this);
    copyButton_->setObjectName(QStringLiteral("bomCopyButton"));
    copyButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::Copy));
    connect(copyButton_, &QPushButton::clicked, this, &BomReportViewerDialog::onCopyClicked);

    saveAsButton_ = new QPushButton(tr("Save As..."), this);
    saveAsButton_->setObjectName(QStringLiteral("bomSaveAsButton"));
    saveAsButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::ReportExport));
    connect(saveAsButton_, &QPushButton::clicked,
            this, &BomReportViewerDialog::onSaveAsClicked);

    buttonRow->addWidget(printButton_);
    buttonRow->addWidget(previewButton_);
    buttonRow->addWidget(copyButton_);
    buttonRow->addWidget(saveAsButton_);
    buttonRow->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttonRow->addWidget(buttons);
    root->addLayout(buttonRow);

    rebuildReport();
}

void BomReportViewerDialog::setBomKind(irrigation::core::BomReportKind kind) {
    currentKind_ = kind;
    if (kindCombo_) {
        const int idx = kindCombo_->findData(static_cast<int>(kind));
        if (idx >= 0) {
            QSignalBlocker b(kindCombo_);
            kindCombo_->setCurrentIndex(idx);
        }
    }
    rebuildReport();
}

irrigation::core::BomReportKind BomReportViewerDialog::bomKind() const {
    return currentKind_;
}

bool BomReportViewerDialog::exportToFile(
    irrigation::core::ReportExportFormat format,
    const QString& filePath) const {
    if (!reportGenerator_) {
        lastError_ = tr("Report generator is unavailable.");
        return false;
    }
    if (!currentResult_.has_value()) {
        if (lastError_.isEmpty()) {
            lastError_ = tr("No BOM report is available to export.");
        }
        return false;
    }
    if (filePath.trimmed().isEmpty()) {
        lastError_ = tr("No output file path specified.");
        return false;
    }
    const auto status = reportGenerator_->exportReportToFile(
        currentResult_->report, format, toFileSystemPath(filePath));
    if (!status.ok()) {
        lastError_ = status.message.empty()
                         ? tr("Failed to export BOM report.")
                         : QString::fromStdString(status.message);
        return false;
    }
    lastError_.clear();
    return true;
}

QString BomReportViewerDialog::currentHtml() const {
    return currentHtml_;
}

QString BomReportViewerDialog::currentPlainText() const {
    return currentPlainText_;
}

const std::optional<irrigation::core::BomReportResult>&
BomReportViewerDialog::currentResult() const {
    return currentResult_;
}

QString BomReportViewerDialog::lastError() const {
    return lastError_;
}

void BomReportViewerDialog::rebuildReport() {
    currentResult_.reset();
    currentHtml_.clear();
    currentPlainText_.clear();

    const QString fallbackBasis =
        pricingBasisDisplayName(project_.designParameters.defaultPricingType);

    if (!bomEngine_ || !reportGenerator_) {
        lastError_ = tr("BOM costing or report engine is unavailable.");
        pricingBasisLabel_->setText(tr("Pricing Basis: %1").arg(fallbackBasis));
        grandTotalLabel_->setVisible(false);
        if (reportBrowser_) {
            reportBrowser_->setPlainText(lastError_);
        }
        return;
    }

    const irrigation::core::FittingSelectionReport* fitPtr =
        fittingReport_.has_value() ? &(*fittingReport_) : nullptr;
    const auto res = bomEngine_->generateBomReport(
        currentKind_, project_, costingOptions_, fitPtr);

    if (!res.ok() || !res.value.has_value()) {
        lastError_ = res.message.empty()
                         ? tr("Failed to generate BOM report.")
                         : QString::fromStdString(res.message);
        pricingBasisLabel_->setText(tr("Pricing Basis: %1").arg(fallbackBasis));
        grandTotalLabel_->setVisible(false);
        if (reportBrowser_) {
            reportBrowser_->setPlainText(lastError_);
        }
        setWindowTitle(tr("BOM & Costing Reports - %1").arg(bomReportKindTitle(currentKind_)));
        return;
    }

    lastError_.clear();
    currentResult_ = *res.value;

    const QString basisText = currentResult_->pricingBasisLabel.empty()
                                  ? pricingBasisDisplayName(currentResult_->activePricingBasis)
                                  : QString::fromStdString(currentResult_->pricingBasisLabel);
    pricingBasisLabel_->setText(tr("Pricing Basis: %1").arg(basisText));

    const bool showTotal = (currentKind_ == irrigation::core::BomReportKind::BomWithCosts);
    grandTotalLabel_->setVisible(showTotal);
    if (showTotal) {
        grandTotalLabel_->setText(
            tr("Grand Total: %1").arg(formatNumber(currentResult_->grandTotalCost, 2)));
    } else {
        grandTotalLabel_->clear();
    }

    currentHtml_ = QString::fromStdString(reportGenerator_->formatReport(
        currentResult_->report, irrigation::core::ReportExportFormat::Html));
    currentPlainText_ = QString::fromStdString(reportGenerator_->formatReport(
        currentResult_->report, irrigation::core::ReportExportFormat::Txt));

    if (reportBrowser_) {
        reportBrowser_->setHtml(currentHtml_);
    }
    setWindowTitle(tr("BOM & Costing Reports - %1").arg(bomReportKindTitle(currentKind_)));
}

irrigation::core::ReportExportFormat BomReportViewerDialog::formatFromFileName(
    const QString& filePath) {
    using irrigation::core::ReportExportFormat;
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    if (suffix == QStringLiteral("htm") || suffix == QStringLiteral("html")) {
        return ReportExportFormat::Html;
    }
    if (suffix == QStringLiteral("rtf")) {
        return ReportExportFormat::Rtf;
    }
    if (suffix == QStringLiteral("csv")) {
        return ReportExportFormat::Csv;
    }
    if (suffix == QStringLiteral("tsv")) {
        return ReportExportFormat::Tsv;
    }
    if (suffix == QStringLiteral("xml")) {
        return ReportExportFormat::Xml;
    }
    return ReportExportFormat::Txt;
}

void BomReportViewerDialog::onKindComboChanged(int index) {
    if (index < 0 || !kindCombo_) {
        return;
    }
    currentKind_ = static_cast<irrigation::core::BomReportKind>(
        kindCombo_->itemData(index).toInt());
    rebuildReport();
}

void BomReportViewerDialog::onPrintClicked() {
    if (!reportBrowser_) {
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, this);
    dialog.setWindowTitle(tr("Print BOM Report"));
    if (dialog.exec() == QDialog::Accepted) {
        reportBrowser_->document()->print(&printer);
    }
}

void BomReportViewerDialog::onPreviewClicked() {
    if (!reportBrowser_) {
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    QPrintPreviewDialog preview(&printer, this);
    preview.setWindowTitle(tr("Print Preview"));
    connect(&preview, &QPrintPreviewDialog::paintRequested,
            this, [this](QPrinter* targetPrinter) {
                if (reportBrowser_ && targetPrinter) {
                    reportBrowser_->document()->print(targetPrinter);
                }
            });
    preview.exec();
}

void BomReportViewerDialog::onCopyClicked() {
    auto* cb = QGuiApplication::clipboard();
    if (!cb) {
        return;
    }
    auto* mime = new QMimeData();
    mime->setText(currentPlainText_);
    if (!currentHtml_.isEmpty()) {
        mime->setHtml(currentHtml_);
    }
    cb->setMimeData(mime);
}

void BomReportViewerDialog::onSaveAsClicked() {
    const QString filter = tr(
        "HTML Files (*.htm *.html);;"
        "Rich Text Files (*.rtf);;"
        "Text Files (*.txt);;"
        "CSV Files (*.csv);;"
        "TSV Files (*.tsv);;"
        "XML Files (*.xml)");
    // Report titles can contain '/' (and other characters illegal in file names).
    QString suggestedName = bomReportKindTitle(currentKind_);
    for (const QChar bad : {QLatin1Char('/'), QLatin1Char('\\'), QLatin1Char(':'), QLatin1Char('*'),
                            QLatin1Char('?'), QLatin1Char('"'), QLatin1Char('<'), QLatin1Char('>'),
                            QLatin1Char('|')}) {
        suggestedName.replace(bad, QLatin1Char('_'));
    }
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Save BOM Report As"),
        suggestedName + QStringLiteral(".htm"),
        filter);
    if (filePath.isEmpty()) {
        return;
    }
    const auto format = formatFromFileName(filePath);
    if (!exportToFile(format, filePath)) {
        QMessageBox::warning(this, tr("Export BOM Report Error"), lastError_);
    }
}

}  // namespace irrigation::ui
