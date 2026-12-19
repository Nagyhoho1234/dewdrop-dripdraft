// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "plot_dialogs.hpp"
#include "path_utils.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <cstdint>

#include <QColor>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMarginsF>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizeF>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include "plan_viewport_widget.hpp"
#include "raster_codec.hpp"

namespace irrigation::ui {

namespace {

using irrigation::core::EntityType;
using irrigation::core::LegendKind;
using irrigation::core::LegendOrder;
using irrigation::core::LengthUnit;
using irrigation::core::PageOrientation;
using irrigation::core::PaperSize;
using irrigation::core::RasterImageFormat;

struct EntityTypeEntry {
    EntityType type;
    const char* label;
};

constexpr EntityTypeEntry kLabelEntityTypes[] = {
    {EntityType::Pipe, "Pipe"},
    {EntityType::Outlet, "Outlet"},
    {EntityType::ControlValve, "Control Valve"},
    {EntityType::WaterSupply, "Water Supply"},
    {EntityType::Pump, "Pump"},
    {EntityType::MiscHydraulic, "Misc. Hydraulic"},
    {EntityType::HydraulicJunction, "Hydraulic Junction"},
    {EntityType::IrrigationArea, "Irrigation Area"},
    {EntityType::Contour, "Contour"},
    {EntityType::SpotHeight, "Spot Height"},
    {EntityType::Wire, "Wire"},
    {EntityType::Controller, "Controller"},
    {EntityType::Light, "Light"},
    {EntityType::MiscElectrical, "Misc. Electrical"},
    {EntityType::ElectricalJunction, "Electrical Junction"},
};

void populatePaperSizeCombo(QComboBox* combo) {
    combo->addItem(QStringLiteral("A4"), static_cast<int>(PaperSize::A4));
    combo->addItem(QStringLiteral("A3"), static_cast<int>(PaperSize::A3));
    combo->addItem(QStringLiteral("A2"), static_cast<int>(PaperSize::A2));
    combo->addItem(QStringLiteral("A1"), static_cast<int>(PaperSize::A1));
    combo->addItem(QStringLiteral("Letter"), static_cast<int>(PaperSize::Letter));
    combo->addItem(QStringLiteral("Legal"), static_cast<int>(PaperSize::Legal));
    combo->addItem(QStringLiteral("Tabloid"), static_cast<int>(PaperSize::Tabloid));
    combo->addItem(QStringLiteral("Arch D"), static_cast<int>(PaperSize::ArchD));
}

void populateOrientationCombo(QComboBox* combo) {
    combo->addItem(QStringLiteral("Portrait"), static_cast<int>(PageOrientation::Portrait));
    combo->addItem(QStringLiteral("Landscape"), static_cast<int>(PageOrientation::Landscape));
}

void selectComboData(QComboBox* combo, int value) {
    const int idx = combo->findData(value);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }
}

QPageSize toQPageSize(PaperSize size) {
    switch (size) {
        case PaperSize::A4: return QPageSize(QPageSize::A4);
        case PaperSize::A3: return QPageSize(QPageSize::A3);
        case PaperSize::A2: return QPageSize(QPageSize::A2);
        case PaperSize::A1: return QPageSize(QPageSize::A1);
        case PaperSize::Letter: return QPageSize(QPageSize::Letter);
        case PaperSize::Legal: return QPageSize(QPageSize::Legal);
        case PaperSize::Tabloid: return QPageSize(QPageSize::Tabloid);
        case PaperSize::ArchD:
            // Standard Arch D sheet in portrait (24 x 36 in = 609.6 x 914.4 mm).
            return QPageSize(QSizeF(609.6, 914.4), QPageSize::Millimeter, QStringLiteral("Arch D"));
    }
    return QPageSize(QPageSize::A3);
}

QPageLayout::Orientation toQOrientation(PageOrientation orientation) {
    return (orientation == PageOrientation::Portrait)
               ? QPageLayout::Portrait
               : QPageLayout::Landscape;
}

const char* rasterFormatName(RasterImageFormat format) {
    switch (format) {
        case RasterImageFormat::Png: return "PNG";
        case RasterImageFormat::Bmp: return "BMP";
        case RasterImageFormat::Jpg: return "JPG";
        case RasterImageFormat::Tiff: return "TIFF";
        case RasterImageFormat::Wmf: return "WMF";
        case RasterImageFormat::Emf: return "EMF";
    }
    return "PNG";
}

bool ensureParentDirectory(const QString& filePath, QString* errorOut) {
    const QFileInfo fi(filePath);
    const QDir dir = fi.absoluteDir();
    if (dir.exists()) {
        return true;
    }
    if (!dir.mkpath(QStringLiteral("."))) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unable to create destination directory: %1")
                            .arg(dir.absolutePath());
        }
        return false;
    }
    return true;
}

QCheckBox* createCenteredCheckBox(bool checked, QWidget* parent, QWidget** outContainer) {
    auto* container = new QWidget(parent);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setAlignment(Qt::AlignCenter);
    auto* cb = new QCheckBox(container);
    cb->setChecked(checked);
    layout->addWidget(cb);
    if (outContainer) {
        *outContainer = container;
    }
    return cb;
}

QCheckBox* findCellCheckBox(QTableWidget* table, int row, int col) {
    if (QWidget* w = table->cellWidget(row, col)) {
        return w->findChild<QCheckBox*>();
    }
    return nullptr;
}

}  // namespace

// ============================================================================
// LabelSettingsDialog
// ============================================================================

LabelSettingsDialog::LabelSettingsDialog(
    const irrigation::core::LabelSettings& settings,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      settings_(settings) {
    setObjectName(QStringLiteral("labelSettingsDialog"));
    setWindowTitle(tr("Label Settings"));
    resize(820, 480);

    auto* mainLayout = new QVBoxLayout(this);

    auto* rulesGroup = new QGroupBox(tr("Automatic Label Rules"), this);
    auto* rulesLayout = new QVBoxLayout(rulesGroup);

    rulesTable_ = new QTableWidget(0, 7, rulesGroup);
    rulesTable_->setObjectName(QStringLiteral("labelRulesTable"));
    rulesTable_->setHorizontalHeaderLabels({
        tr("Target Type"),
        tr("Enabled"),
        tr("Template Text"),
        tr("Layer"),
        tr("Text Height (%1)").arg(
            QString::fromStdString(irrigation::core::lengthUnitSymbol(units_.distance))),
        tr("Bg Fill"),
        tr("Border")
    });
    rulesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    rulesTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    rulesTable_->horizontalHeader()->setStretchLastSection(false);
    rulesTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    rulesTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    rulesLayout->addWidget(rulesTable_);

    auto* ruleBtnRow = new QHBoxLayout();
    addRuleButton_ = new QPushButton(tr("Add Rule"), rulesGroup);
    addRuleButton_->setObjectName(QStringLiteral("addLabelRuleButton"));
    removeRuleButton_ = new QPushButton(tr("Remove Rule"), rulesGroup);
    removeRuleButton_->setObjectName(QStringLiteral("removeLabelRuleButton"));
    ruleBtnRow->addWidget(addRuleButton_);
    ruleBtnRow->addWidget(removeRuleButton_);
    ruleBtnRow->addStretch();
    rulesLayout->addLayout(ruleBtnRow);

    mainLayout->addWidget(rulesGroup, 1);

    auto* optsGroup = new QGroupBox(tr("Label Placement & Update Options"), this);
    auto* optsForm = new QFormLayout(optsGroup);

    combinePipeLabelsCheck_ = new QCheckBox(tr("Combine identical collinear pipe labels"), optsGroup);
    combinePipeLabelsCheck_->setObjectName(QStringLiteral("combinePipeLabelsCheck"));
    optsForm->addRow(QString(), combinePipeLabelsCheck_);

    angleToleranceSpin_ = new QDoubleSpinBox(optsGroup);
    angleToleranceSpin_->setObjectName(QStringLiteral("labelAngleToleranceSpin"));
    angleToleranceSpin_->setRange(0.0, 90.0);
    angleToleranceSpin_->setDecimals(2);
    angleToleranceSpin_->setSuffix(QStringLiteral(" deg"));
    optsForm->addRow(tr("Angle Tolerance:"), angleToleranceSpin_);

    checkLabelLengthCheck_ = new QCheckBox(tr("Check label length against pipe segment"), optsGroup);
    checkLabelLengthCheck_->setObjectName(QStringLiteral("checkLabelLengthCheck"));
    optsForm->addRow(QString(), checkLabelLengthCheck_);

    const QString distSuffix =
        QStringLiteral(" %1").arg(
            QString::fromStdString(irrigation::core::lengthUnitSymbol(units_.distance)));
    moveToleranceSpin_ = new QDoubleSpinBox(optsGroup);
    moveToleranceSpin_->setObjectName(QStringLiteral("labelMoveToleranceSpin"));
    moveToleranceSpin_->setRange(0.0, 10000.0);
    moveToleranceSpin_->setDecimals(3);
    moveToleranceSpin_->setSuffix(distSuffix);
    optsForm->addRow(tr("Move Tolerance:"), moveToleranceSpin_);

    mainLayout->addWidget(optsGroup);

    auto* buttonRow = new QHBoxLayout();
    restoreDefaultsButton_ = new QPushButton(tr("Restore Defaults"), this);
    restoreDefaultsButton_->setObjectName(QStringLiteral("restoreLabelDefaultsButton"));
    buttonRow->addWidget(restoreDefaultsButton_);
    buttonRow->addStretch();

    auto* buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttonRow->addWidget(buttonBox);
    mainLayout->addLayout(buttonRow);

    connect(addRuleButton_, &QPushButton::clicked,
            this, &LabelSettingsDialog::onAddRuleClicked);
    connect(removeRuleButton_, &QPushButton::clicked,
            this, &LabelSettingsDialog::onRemoveRuleClicked);
    connect(restoreDefaultsButton_, &QPushButton::clicked,
            this, &LabelSettingsDialog::onRestoreDefaultsClicked);
    connect(buttonBox, &QDialogButtonBox::accepted,
            this, &LabelSettingsDialog::onAcceptClicked);
    connect(buttonBox, &QDialogButtonBox::rejected,
            this, &QDialog::reject);

    setLabelSettings(settings_);
}

void LabelSettingsDialog::setLabelSettings(const irrigation::core::LabelSettings& settings) {
    settings_ = settings;
    populateRulesTable(settings_.rules);
    combinePipeLabelsCheck_->setChecked(settings_.combinePipeLabels);
    angleToleranceSpin_->setValue(settings_.combineAngleToleranceDeg);
    checkLabelLengthCheck_->setChecked(settings_.checkLabelLength);
    const double moveDisplay = irrigation::core::convertLength(
        settings_.moveToleranceM, LengthUnit::Meter, units_.distance);
    moveToleranceSpin_->setValue(moveDisplay);
}

irrigation::core::LabelSettings LabelSettingsDialog::labelSettings() const {
    return settings_;
}

void LabelSettingsDialog::populateRulesTable(
    const std::vector<irrigation::core::LabelRule>& rules) {
    rulesTable_->setRowCount(0);
    for (const auto& rule : rules) {
        appendRuleRow(rule);
    }
}

void LabelSettingsDialog::appendRuleRow(const irrigation::core::LabelRule& rule) {
    const int row = rulesTable_->rowCount();
    rulesTable_->insertRow(row);

    auto* typeCombo = new QComboBox(rulesTable_);
    for (const auto& entry : kLabelEntityTypes) {
        typeCombo->addItem(QString::fromLatin1(entry.label), static_cast<int>(entry.type));
    }
    selectComboData(typeCombo, static_cast<int>(rule.targetType));
    rulesTable_->setCellWidget(row, 0, typeCombo);

    QWidget* enabledWrap = nullptr;
    createCenteredCheckBox(rule.enabled, rulesTable_, &enabledWrap);
    rulesTable_->setCellWidget(row, 1, enabledWrap);

    auto* tplItem = new QTableWidgetItem(QString::fromStdString(rule.templateText));
    // The rule's colour travels with its row (not its index) so removing/adding rows
    // cannot hand one rule's colour to another.
    tplItem->setData(Qt::UserRole,
                     QColor(rule.color.r, rule.color.g, rule.color.b, rule.color.a));
    rulesTable_->setItem(row, 2, tplItem);

    auto* layerItem = new QTableWidgetItem(QString::fromStdString(rule.layer));
    rulesTable_->setItem(row, 3, layerItem);

    auto* heightSpin = new QDoubleSpinBox(rulesTable_);
    heightSpin->setRange(0.001, 100.0);
    heightSpin->setDecimals(3);
    const double hDisplay = irrigation::core::convertLength(
        rule.textHeightM, LengthUnit::Meter, units_.distance);
    heightSpin->setValue(std::max(0.001, hDisplay));
    heightSpin->setProperty("initialDisplayValue", heightSpin->value());
    heightSpin->setProperty("initialHeightM", rule.textHeightM);
    rulesTable_->setCellWidget(row, 4, heightSpin);

    QWidget* bgWrap = nullptr;
    createCenteredCheckBox(rule.backgroundFill, rulesTable_, &bgWrap);
    rulesTable_->setCellWidget(row, 5, bgWrap);

    QWidget* borderWrap = nullptr;
    createCenteredCheckBox(rule.border, rulesTable_, &borderWrap);
    rulesTable_->setCellWidget(row, 6, borderWrap);
}

std::vector<irrigation::core::LabelRule> LabelSettingsDialog::readRulesFromTable() const {
    std::vector<irrigation::core::LabelRule> rules;
    const int rows = rulesTable_->rowCount();
    rules.reserve(static_cast<std::size_t>(rows));

    for (int r = 0; r < rows; ++r) {
        irrigation::core::LabelRule rule;
        if (auto* typeCombo = qobject_cast<QComboBox*>(rulesTable_->cellWidget(r, 0))) {
            rule.targetType = static_cast<EntityType>(typeCombo->currentData().toInt());
        }
        if (auto* enCheck = findCellCheckBox(rulesTable_, r, 1)) {
            rule.enabled = enCheck->isChecked();
        }
        if (auto* tplItem = rulesTable_->item(r, 2)) {
            rule.templateText = tplItem->text().toStdString();
        }
        if (auto* layerItem = rulesTable_->item(r, 3)) {
            rule.layer = layerItem->text().toStdString();
        }
        if (auto* heightSpin = qobject_cast<QDoubleSpinBox*>(rulesTable_->cellWidget(r, 4))) {
            const QVariant init = heightSpin->property("initialDisplayValue");
            if (init.isValid() && init.toDouble() == heightSpin->value()) {
                // Untouched: keep the exact stored height (spin shows 3 decimals only).
                rule.textHeightM = heightSpin->property("initialHeightM").toDouble();
            } else {
                rule.textHeightM = irrigation::core::convertLength(
                    heightSpin->value(), units_.distance, LengthUnit::Meter);
            }
        }
        if (auto* bgCheck = findCellCheckBox(rulesTable_, r, 5)) {
            rule.backgroundFill = bgCheck->isChecked();
        }
        if (auto* brdCheck = findCellCheckBox(rulesTable_, r, 6)) {
            rule.border = brdCheck->isChecked();
        }
        if (const auto* tplItem = rulesTable_->item(r, 2)) {
            const QVariant cv = tplItem->data(Qt::UserRole);
            if (cv.canConvert<QColor>()) {
                const QColor c = cv.value<QColor>();
                if (c.isValid()) {
                    rule.color = irrigation::core::ColorRgba{
                        static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
                        static_cast<std::uint8_t>(c.blue()), static_cast<std::uint8_t>(c.alpha())};
                }
            }
        }
        rules.push_back(std::move(rule));
    }
    return rules;
}

void LabelSettingsDialog::onRestoreDefaultsClicked() {
    setLabelSettings(irrigation::core::LabelSettings::createDefaults());
}

void LabelSettingsDialog::onAddRuleClicked() {
    irrigation::core::LabelRule rule;
    rule.targetType = EntityType::Pipe;
    rule.enabled = true;
    rule.templateText = "#LABEL# #DIA1##DIAUNIT#";
    rule.layer = "ANNOTATIONS";
    rule.textHeightM = 0.25;
    appendRuleRow(rule);
}

void LabelSettingsDialog::onRemoveRuleClicked() {
    const int row = rulesTable_->currentRow();
    if (row >= 0) {
        rulesTable_->removeRow(row);
    }
}

void LabelSettingsDialog::onAcceptClicked() {
    settings_.rules = readRulesFromTable();
    settings_.combinePipeLabels = combinePipeLabelsCheck_->isChecked();
    settings_.combineAngleToleranceDeg = angleToleranceSpin_->value();
    settings_.checkLabelLength = checkLabelLengthCheck_->isChecked();
    settings_.moveToleranceM = irrigation::core::convertLength(
        moveToleranceSpin_->value(), units_.distance, LengthUnit::Meter);
    accept();
}

// ============================================================================
// PlotTemplateEditorDialog
// ============================================================================

PlotTemplateEditorDialog::PlotTemplateEditorDialog(
    const irrigation::core::PlotTemplate& tpl,
    QWidget* parent)
    : QDialog(parent),
      template_(tpl),
      layoutEngine_(irrigation::core::createPlotLayoutEngine()) {
    setObjectName(QStringLiteral("plotTemplateEditorDialog"));
    setWindowTitle(tr("Plot Template Editor"));
    resize(540, 480);

    auto* mainLayout = new QVBoxLayout(this);

    auto* pageGroup = new QGroupBox(tr("Template & Page"), this);
    auto* pageForm = new QFormLayout(pageGroup);

    nameEdit_ = new QLineEdit(pageGroup);
    nameEdit_->setObjectName(QStringLiteral("plotTemplateNameEdit"));
    pageForm->addRow(tr("Template Name:"), nameEdit_);

    paperSizeCombo_ = new QComboBox(pageGroup);
    paperSizeCombo_->setObjectName(QStringLiteral("plotTemplatePaperSizeCombo"));
    populatePaperSizeCombo(paperSizeCombo_);
    pageForm->addRow(tr("Paper Size:"), paperSizeCombo_);

    orientationCombo_ = new QComboBox(pageGroup);
    orientationCombo_->setObjectName(QStringLiteral("plotTemplateOrientationCombo"));
    populateOrientationCombo(orientationCombo_);
    pageForm->addRow(tr("Orientation:"), orientationCombo_);

    mainLayout->addWidget(pageGroup);

    auto* activeGroup = new QGroupBox(tr("Active Drawing Area (mm)"), this);
    auto* activeForm = new QFormLayout(activeGroup);

    auto makeMmSpin = [&](const QString& objName) {
        auto* s = new QDoubleSpinBox(activeGroup);
        s->setObjectName(objName);
        s->setRange(0.0, 2000.0);
        s->setDecimals(1);
        s->setSuffix(QStringLiteral(" mm"));
        return s;
    };

    activeXSpin_ = makeMmSpin(QStringLiteral("plotActiveAreaXSpin"));
    activeYSpin_ = makeMmSpin(QStringLiteral("plotActiveAreaYSpin"));
    activeWSpin_ = makeMmSpin(QStringLiteral("plotActiveAreaWSpin"));
    activeHSpin_ = makeMmSpin(QStringLiteral("plotActiveAreaHSpin"));

    auto* xyRow = new QHBoxLayout();
    xyRow->addWidget(new QLabel(tr("X:"), activeGroup));
    xyRow->addWidget(activeXSpin_);
    xyRow->addWidget(new QLabel(tr("Y:"), activeGroup));
    xyRow->addWidget(activeYSpin_);
    activeForm->addRow(tr("Origin:"), xyRow);

    auto* whRow = new QHBoxLayout();
    whRow->addWidget(new QLabel(tr("W:"), activeGroup));
    whRow->addWidget(activeWSpin_);
    whRow->addWidget(new QLabel(tr("H:"), activeGroup));
    whRow->addWidget(activeHSpin_);
    activeForm->addRow(tr("Size:"), whRow);

    mainLayout->addWidget(activeGroup);

    auto* legendGroup = new QGroupBox(tr("Legend Settings"), this);
    auto* legendForm = new QFormLayout(legendGroup);

    legendTitleEdit_ = new QLineEdit(legendGroup);
    legendTitleEdit_->setObjectName(QStringLiteral("plotLegendTitleEdit"));
    legendForm->addRow(tr("Legend Title:"), legendTitleEdit_);

    legendKindCombo_ = new QComboBox(legendGroup);
    legendKindCombo_->setObjectName(QStringLiteral("plotLegendKindCombo"));
    legendKindCombo_->addItem(tr("Pipe"), static_cast<int>(LegendKind::Pipe));
    legendKindCombo_->addItem(tr("Symbol"), static_cast<int>(LegendKind::Symbol));
    legendKindCombo_->addItem(tr("Combined"), static_cast<int>(LegendKind::Combined));
    legendForm->addRow(tr("Legend Kind:"), legendKindCombo_);

    legendOrderCombo_ = new QComboBox(legendGroup);
    legendOrderCombo_->setObjectName(QStringLiteral("plotLegendOrderCombo"));
    legendOrderCombo_->addItem(tr("Catalog Sort Order"),
                               static_cast<int>(LegendOrder::CatalogSortOrder));
    legendOrderCombo_->addItem(tr("Alphabetical"),
                               static_cast<int>(LegendOrder::Alphabetical));
    legendOrderCombo_->addItem(tr("Diameter Ascending"),
                               static_cast<int>(LegendOrder::DiameterAscending));
    legendForm->addRow(tr("Legend Order:"), legendOrderCombo_);

    legendSpacingSpin_ = new QDoubleSpinBox(legendGroup);
    legendSpacingSpin_->setObjectName(QStringLiteral("plotLegendSpacingSpin"));
    legendSpacingSpin_->setRange(50.0, 400.0);
    legendSpacingSpin_->setDecimals(1);
    legendSpacingSpin_->setSuffix(QStringLiteral(" %"));
    legendForm->addRow(tr("Line Spacing:"), legendSpacingSpin_);

    mainLayout->addWidget(legendGroup);

    auto* fillsGroup = new QGroupBox(tr("Masking Fills"), this);
    auto* fillsRow = new QHBoxLayout(fillsGroup);
    keepFillsCheck_ = new QCheckBox(tr("Keep Fills"), fillsGroup);
    keepFillsCheck_->setObjectName(QStringLiteral("plotKeepFillsCheck"));
    moveFillsBackButton_ = new QPushButton(tr("Move Fills to Back"), fillsGroup);
    moveFillsBackButton_->setObjectName(QStringLiteral("plotMoveFillsBackButton"));
    fillsRow->addWidget(keepFillsCheck_);
    fillsRow->addStretch();
    fillsRow->addWidget(moveFillsBackButton_);
    mainLayout->addWidget(fillsGroup);

    auto* ioRow = new QHBoxLayout();
    saveTemplateButton_ = new QPushButton(tr("Save Template..."), this);
    saveTemplateButton_->setObjectName(QStringLiteral("plotSaveTemplateButton"));
    loadTemplateButton_ = new QPushButton(tr("Load Template..."), this);
    loadTemplateButton_->setObjectName(QStringLiteral("plotLoadTemplateButton"));
    ioRow->addWidget(saveTemplateButton_);
    ioRow->addWidget(loadTemplateButton_);
    ioRow->addStretch();

    auto* buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    ioRow->addWidget(buttonBox);
    mainLayout->addLayout(ioRow);

    connect(moveFillsBackButton_, &QPushButton::clicked,
            this, &PlotTemplateEditorDialog::onMoveFillsToBackClicked);
    connect(saveTemplateButton_, &QPushButton::clicked,
            this, &PlotTemplateEditorDialog::onSaveTemplateClicked);
    connect(loadTemplateButton_, &QPushButton::clicked,
            this, &PlotTemplateEditorDialog::onLoadTemplateClicked);
    connect(buttonBox, &QDialogButtonBox::accepted,
            this, &PlotTemplateEditorDialog::onAcceptClicked);
    connect(buttonBox, &QDialogButtonBox::rejected,
            this, &QDialog::reject);

    applyTemplateToWidgets(template_);
}

void PlotTemplateEditorDialog::setPlotTemplate(const irrigation::core::PlotTemplate& tpl) {
    template_ = tpl;
    applyTemplateToWidgets(template_);
}

irrigation::core::PlotTemplate PlotTemplateEditorDialog::plotTemplate() const {
    return template_;
}

bool PlotTemplateEditorDialog::moveFillsToBackRequested() const {
    return moveFillsToBackRequested_;
}

void PlotTemplateEditorDialog::applyTemplateToWidgets(const irrigation::core::PlotTemplate& tpl) {
    nameEdit_->setText(QString::fromStdString(tpl.name));
    selectComboData(paperSizeCombo_, static_cast<int>(tpl.paperSize));
    selectComboData(orientationCombo_, static_cast<int>(tpl.orientation));

    activeXSpin_->setValue(tpl.activeAreaMm.xMm);
    activeYSpin_->setValue(tpl.activeAreaMm.yMm);
    activeWSpin_->setValue(tpl.activeAreaMm.widthMm);
    activeHSpin_->setValue(tpl.activeAreaMm.heightMm);

    irrigation::core::LegendSpec leg;
    if (!tpl.legends.empty()) {
        leg = tpl.legends.front();
    }
    legendTitleEdit_->setText(QString::fromStdString(leg.title));
    selectComboData(legendKindCombo_, static_cast<int>(leg.kind));
    selectComboData(legendOrderCombo_, static_cast<int>(leg.order));
    legendSpacingSpin_->setValue(leg.betweenLineSpacingPct > 0.0
                                     ? leg.betweenLineSpacingPct
                                     : 120.0);
    keepFillsCheck_->setChecked(tpl.keepFills);
}

irrigation::core::PlotTemplate PlotTemplateEditorDialog::readTemplateFromWidgets() const {
    irrigation::core::PlotTemplate tpl = template_;
    tpl.name = nameEdit_->text().trimmed().toStdString();
    tpl.paperSize = static_cast<PaperSize>(paperSizeCombo_->currentData().toInt());
    tpl.orientation = static_cast<PageOrientation>(orientationCombo_->currentData().toInt());
    tpl.activeAreaMm.xMm = activeXSpin_->value();
    tpl.activeAreaMm.yMm = activeYSpin_->value();
    tpl.activeAreaMm.widthMm = activeWSpin_->value();
    tpl.activeAreaMm.heightMm = activeHSpin_->value();
    tpl.keepFills = keepFillsCheck_->isChecked();

    irrigation::core::LegendSpec leg;
    if (!tpl.legends.empty()) {
        leg = tpl.legends.front();
    }
    leg.title = legendTitleEdit_->text().toStdString();
    leg.kind = static_cast<LegendKind>(legendKindCombo_->currentData().toInt());
    leg.order = static_cast<LegendOrder>(legendOrderCombo_->currentData().toInt());
    leg.betweenLineSpacingPct = legendSpacingSpin_->value();
    if (tpl.legends.empty()) {
        tpl.legends.push_back(leg);
    } else {
        tpl.legends.front() = leg;
    }
    return tpl;
}

void PlotTemplateEditorDialog::onMoveFillsToBackClicked() {
    moveFillsToBackRequested_ = true;
    emit moveFillsToBackTriggered();
}

void PlotTemplateEditorDialog::onSaveTemplateClicked() {
    if (!layoutEngine_) {
        QMessageBox::warning(this, tr("Save Template"), tr("Plot layout engine is unavailable."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Save Plot Template"),
        QStringLiteral("%1.irrplot").arg(nameEdit_->text().trimmed()),
        tr("Plot Templates (*.irrplot *.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    const auto tpl = readTemplateFromWidgets();
    const auto st = layoutEngine_->saveTemplateToFile(tpl, irrigation::ui::toFileSystemPath(path));
    if (!st.ok()) {
        QMessageBox::warning(
            this,
            tr("Save Template Error"),
            st.message.empty() ? tr("Failed to save plot template.")
                               : QString::fromStdString(st.message));
        return;
    }
    template_ = tpl;
}

void PlotTemplateEditorDialog::onLoadTemplateClicked() {
    if (!layoutEngine_) {
        QMessageBox::warning(this, tr("Load Template"), tr("Plot layout engine is unavailable."));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Load Plot Template"),
        QString(),
        tr("Plot Templates (*.irrplot *.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    const auto res = layoutEngine_->loadTemplateFromFile(irrigation::ui::toFileSystemPath(path));
    if (!res.ok() || !res.value.has_value()) {
        QMessageBox::warning(
            this,
            tr("Load Template Error"),
            res.message.empty() ? tr("Failed to load plot template.")
                                : QString::fromStdString(res.message));
        return;
    }
    setPlotTemplate(*res.value);
}

void PlotTemplateEditorDialog::onAcceptClicked() {
    template_ = readTemplateFromWidgets();
    accept();
}

// ============================================================================
// PlotLayoutDialog
// ============================================================================

PlotLayoutDialog::PlotLayoutDialog(
    const irrigation::core::PlotTemplate& activeTemplate,
    const irrigation::core::BoundingBox2D& worldBounds,
    const irrigation::core::UnitSettings& units,
    const irrigation::core::Point2D& defaultOrigin,
    double initialScaleDenominator,
    QWidget* parent)
    : QDialog(parent),
      template_(activeTemplate),
      worldBounds_(worldBounds),
      units_(units) {
    setObjectName(QStringLiteral("plotLayoutDialog"));
    setWindowTitle(tr("Place Plot Layout"));
    resize(420, 260);

    auto* mainLayout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    paperSizeCombo_ = new QComboBox(this);
    paperSizeCombo_->setObjectName(QStringLiteral("plotLayoutPaperSizeCombo"));
    populatePaperSizeCombo(paperSizeCombo_);
    selectComboData(paperSizeCombo_, static_cast<int>(template_.paperSize));
    form->addRow(tr("Paper Size:"), paperSizeCombo_);

    orientationCombo_ = new QComboBox(this);
    orientationCombo_->setObjectName(QStringLiteral("plotLayoutOrientationCombo"));
    populateOrientationCombo(orientationCombo_);
    selectComboData(orientationCombo_, static_cast<int>(template_.orientation));
    form->addRow(tr("Orientation:"), orientationCombo_);

    auto* scaleRow = new QHBoxLayout();
    scaleSpin_ = new QDoubleSpinBox(this);
    scaleSpin_->setObjectName(QStringLiteral("plotLayoutScaleSpin"));
    scaleSpin_->setRange(1.0, 1000000.0);
    scaleSpin_->setDecimals(1);
    scaleSpin_->setPrefix(QStringLiteral("1 : "));
    scaleSpin_->setValue(initialScaleDenominator > 0.0 ? initialScaleDenominator : 100.0);
    calculateScaleButton_ = new QPushButton(tr("Calculate"), this);
    calculateScaleButton_->setObjectName(QStringLiteral("plotLayoutCalculateScaleButton"));
    scaleRow->addWidget(scaleSpin_, 1);
    scaleRow->addWidget(calculateScaleButton_);
    form->addRow(tr("Print Scale:"), scaleRow);

    const QString unitSym = QStringLiteral(" %1").arg(
        QString::fromStdString(irrigation::core::lengthUnitSymbol(units_.distance)));

    originXSpin_ = new QDoubleSpinBox(this);
    originXSpin_->setObjectName(QStringLiteral("plotLayoutOriginXSpin"));
    originXSpin_->setRange(-1e7, 1e7);
    originXSpin_->setDecimals(3);
    originXSpin_->setSuffix(unitSym);
    originXSpin_->setValue(irrigation::core::convertLength(
        defaultOrigin.x, LengthUnit::Meter, units_.distance));
    form->addRow(tr("Origin X:"), originXSpin_);

    originYSpin_ = new QDoubleSpinBox(this);
    originYSpin_->setObjectName(QStringLiteral("plotLayoutOriginYSpin"));
    originYSpin_->setRange(-1e7, 1e7);
    originYSpin_->setDecimals(3);
    originYSpin_->setSuffix(unitSym);
    originYSpin_->setValue(irrigation::core::convertLength(
        defaultOrigin.y, LengthUnit::Meter, units_.distance));
    form->addRow(tr("Origin Y:"), originYSpin_);

    mainLayout->addLayout(form);
    mainLayout->addStretch();

    auto* buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttonBox);

    connect(calculateScaleButton_, &QPushButton::clicked,
            this, &PlotLayoutDialog::onCalculateScaleClicked);
    connect(buttonBox, &QDialogButtonBox::accepted,
            this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected,
            this, &QDialog::reject);
}

PaperSize PlotLayoutDialog::paperSize() const {
    return static_cast<PaperSize>(paperSizeCombo_->currentData().toInt());
}

PageOrientation PlotLayoutDialog::orientation() const {
    return static_cast<PageOrientation>(orientationCombo_->currentData().toInt());
}

double PlotLayoutDialog::printScaleDenominator() const {
    return scaleSpin_->value();
}

irrigation::core::Point2D PlotLayoutDialog::origin() const {
    return irrigation::core::Point2D{
        irrigation::core::convertLength(originXSpin_->value(), units_.distance, LengthUnit::Meter),
        irrigation::core::convertLength(originYSpin_->value(), units_.distance, LengthUnit::Meter)
    };
}

void PlotLayoutDialog::onCalculateScaleClicked() {
    irrigation::core::PlotRectMm areaMm = template_.activeAreaMm;
    if (areaMm.widthMm <= 0.0 || areaMm.heightMm <= 0.0) {
        const auto dims = irrigation::core::paperDimensionsMm(paperSize(), orientation());
        const double pw = dims.widthMm > 0.0 ? dims.widthMm : 420.0;
        const double ph = dims.heightMm > 0.0 ? dims.heightMm : 297.0;
        areaMm = {10.0, 10.0, std::max(10.0, pw - 20.0), std::max(10.0, ph - 20.0)};
    }
    const double fitScale = irrigation::core::calculateFitScaleDenominator(worldBounds_, areaMm);
    if (std::isfinite(fitScale) && fitScale > 0.0) {
        scaleSpin_->setValue(fitScale);
    }
}

// ============================================================================
// PrintExportDialog
// ============================================================================

PrintExportDialog::PrintExportDialog(
    Mode mode,
    const irrigation::core::PrintExportOptions& initialOptions,
    RasterImageFormat initialImageFormat,
    QWidget* parent)
    : QDialog(parent),
      mode_(mode) {
    setObjectName(QStringLiteral("printExportDialog"));
    switch (mode_) {
        case Mode::Print:
            setWindowTitle(tr("Print Plan"));
            break;
        case Mode::ExportPdf:
            setWindowTitle(tr("Export PDF File"));
            break;
        case Mode::ExportImage:
            setWindowTitle(tr("Export Image File"));
            break;
    }
    resize(480, 520);

    auto* mainLayout = new QVBoxLayout(this);

    auto* pageGroup = new QGroupBox(tr("Page & Scale"), this);
    auto* pageForm = new QFormLayout(pageGroup);

    paperSizeCombo_ = new QComboBox(pageGroup);
    paperSizeCombo_->setObjectName(QStringLiteral("printPaperSizeCombo"));
    populatePaperSizeCombo(paperSizeCombo_);
    pageForm->addRow(tr("Paper Size:"), paperSizeCombo_);

    orientationCombo_ = new QComboBox(pageGroup);
    orientationCombo_->setObjectName(QStringLiteral("printOrientationCombo"));
    populateOrientationCombo(orientationCombo_);
    pageForm->addRow(tr("Orientation:"), orientationCombo_);

    imageFormatCombo_ = new QComboBox(pageGroup);
    imageFormatCombo_->setObjectName(QStringLiteral("exportImageFormatCombo"));
    imageFormatCombo_->addItem(QStringLiteral("PNG"), static_cast<int>(RasterImageFormat::Png));
    imageFormatCombo_->addItem(QStringLiteral("BMP"), static_cast<int>(RasterImageFormat::Bmp));
    imageFormatCombo_->addItem(QStringLiteral("JPG"), static_cast<int>(RasterImageFormat::Jpg));
    imageFormatCombo_->addItem(QStringLiteral("TIFF"), static_cast<int>(RasterImageFormat::Tiff));
    imageFormatCombo_->addItem(QStringLiteral("WMF"), static_cast<int>(RasterImageFormat::Wmf));
    imageFormatCombo_->addItem(QStringLiteral("EMF"), static_cast<int>(RasterImageFormat::Emf));
    selectComboData(imageFormatCombo_, static_cast<int>(initialImageFormat));
    if (mode_ == Mode::ExportImage) {
        pageForm->addRow(tr("Image Format:"), imageFormatCombo_);
    } else {
        imageFormatCombo_->setVisible(false);
    }

    fitToPageCheck_ = new QCheckBox(tr("Fit to Page"), pageGroup);
    fitToPageCheck_->setObjectName(QStringLiteral("printFitToPageCheck"));
    pageForm->addRow(QString(), fitToPageCheck_);

    printScaleSpin_ = new QDoubleSpinBox(pageGroup);
    printScaleSpin_->setObjectName(QStringLiteral("printScaleSpin"));
    printScaleSpin_->setRange(1.0, 1000000.0);
    printScaleSpin_->setDecimals(1);
    printScaleSpin_->setPrefix(QStringLiteral("1 : "));
    pageForm->addRow(tr("Print Scale:"), printScaleSpin_);

    dpiSpin_ = new QSpinBox(pageGroup);
    dpiSpin_->setObjectName(QStringLiteral("printDpiSpin"));
    dpiSpin_->setRange(72, 1200);
    dpiSpin_->setSuffix(QStringLiteral(" DPI"));
    pageForm->addRow(tr("Resolution:"), dpiSpin_);

    mainLayout->addWidget(pageGroup);

    auto* optGroup = new QGroupBox(tr("Output Options"), this);
    auto* optForm = new QFormLayout(optGroup);

    selectionOnlyCheck_ = new QCheckBox(tr("Selection Only"), optGroup);
    selectionOnlyCheck_->setObjectName(QStringLiteral("printSelectionOnlyCheck"));
    optForm->addRow(QString(), selectionOnlyCheck_);

    allColorsBlackCheck_ = new QCheckBox(tr("All Colors to Black"), optGroup);
    allColorsBlackCheck_->setObjectName(QStringLiteral("printAllColorsBlackCheck"));
    optForm->addRow(QString(), allColorsBlackCheck_);

    fileStampCheck_ = new QCheckBox(tr("Include File Stamp"), optGroup);
    fileStampCheck_->setObjectName(QStringLiteral("printFileStampCheck"));
    optForm->addRow(QString(), fileStampCheck_);

    fileStampTextEdit_ = new QLineEdit(optGroup);
    fileStampTextEdit_->setObjectName(QStringLiteral("printFileStampTextEdit"));
    fileStampTextEdit_->setPlaceholderText(tr("Optional custom stamp text"));
    optForm->addRow(tr("Stamp Text:"), fileStampTextEdit_);

    watermarkEdit_ = new QLineEdit(optGroup);
    watermarkEdit_->setObjectName(QStringLiteral("printWatermarkEdit"));
    watermarkEdit_->setPlaceholderText(tr("Optional diagonal watermark (e.g. DRAFT)"));
    optForm->addRow(tr("Watermark:"), watermarkEdit_);

    mainLayout->addWidget(optGroup);

    auto* pdfGroup = new QGroupBox(tr("PDF Metadata"), this);
    auto* pdfForm = new QFormLayout(pdfGroup);

    pdfTitleEdit_ = new QLineEdit(pdfGroup);
    pdfTitleEdit_->setObjectName(QStringLiteral("pdfTitleEdit"));
    pdfForm->addRow(tr("Title:"), pdfTitleEdit_);

    pdfAuthorEdit_ = new QLineEdit(pdfGroup);
    pdfAuthorEdit_->setObjectName(QStringLiteral("pdfAuthorEdit"));
    pdfForm->addRow(tr("Author:"), pdfAuthorEdit_);

    pdfSubjectEdit_ = new QLineEdit(pdfGroup);
    pdfSubjectEdit_->setObjectName(QStringLiteral("pdfSubjectEdit"));
    pdfForm->addRow(tr("Subject:"), pdfSubjectEdit_);

    mainLayout->addWidget(pdfGroup);

    auto* buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttonBox);

    connect(fitToPageCheck_, &QCheckBox::toggled,
            this, &PrintExportDialog::onFitToPageToggled);
    connect(fileStampCheck_, &QCheckBox::toggled,
            this, &PrintExportDialog::onFileStampToggled);
    connect(buttonBox, &QDialogButtonBox::accepted,
            this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected,
            this, &QDialog::reject);

    setOptions(initialOptions);
}

void PrintExportDialog::setOptions(const irrigation::core::PrintExportOptions& options) {
    selectComboData(paperSizeCombo_, static_cast<int>(options.paperSize));
    selectComboData(orientationCombo_, static_cast<int>(options.orientation));
    fitToPageCheck_->setChecked(options.fitToPage);
    printScaleSpin_->setValue(options.printScaleDenominator > 0.0
                                  ? options.printScaleDenominator
                                  : 100.0);
    selectionOnlyCheck_->setChecked(options.selectionOnly);
    allColorsBlackCheck_->setChecked(options.allColorsToBlack);
    fileStampCheck_->setChecked(options.includeFileStamp);
    fileStampTextEdit_->setText(QString::fromStdString(options.fileStampText));
    watermarkEdit_->setText(QString::fromStdString(options.watermarkText));
    dpiSpin_->setValue(std::clamp(options.dpi, 72, 1200));
    pdfTitleEdit_->setText(QString::fromStdString(options.pdfTitle));
    pdfAuthorEdit_->setText(QString::fromStdString(options.pdfAuthor));
    pdfSubjectEdit_->setText(QString::fromStdString(options.pdfSubject));

    onFitToPageToggled(fitToPageCheck_->isChecked());
    onFileStampToggled(fileStampCheck_->isChecked());
}

irrigation::core::PrintExportOptions PrintExportDialog::options() const {
    irrigation::core::PrintExportOptions opts;
    opts.paperSize = static_cast<PaperSize>(paperSizeCombo_->currentData().toInt());
    opts.orientation = static_cast<PageOrientation>(orientationCombo_->currentData().toInt());
    opts.fitToPage = fitToPageCheck_->isChecked();
    opts.printScaleDenominator = printScaleSpin_->value();
    opts.selectionOnly = selectionOnlyCheck_->isChecked();
    opts.allColorsToBlack = allColorsBlackCheck_->isChecked();
    opts.includeFileStamp = fileStampCheck_->isChecked();
    opts.fileStampText = fileStampTextEdit_->text().toStdString();
    opts.watermarkText = watermarkEdit_->text().toStdString();
    opts.dpi = dpiSpin_->value();
    opts.pdfTitle = pdfTitleEdit_->text().toStdString();
    opts.pdfAuthor = pdfAuthorEdit_->text().toStdString();
    opts.pdfSubject = pdfSubjectEdit_->text().toStdString();
    return opts;
}

RasterImageFormat PrintExportDialog::imageFormat() const {
    return static_cast<RasterImageFormat>(imageFormatCombo_->currentData().toInt());
}

void PrintExportDialog::onFitToPageToggled(bool checked) {
    printScaleSpin_->setEnabled(!checked);
}

void PrintExportDialog::onFileStampToggled(bool checked) {
    fileStampTextEdit_->setEnabled(checked);
}

// ============================================================================
// PDF & Image Export Helpers
// ============================================================================

bool exportPlanToPdf(
    const PlanViewportWidget& viewport,
    const QString& filePath,
    const irrigation::core::PrintExportOptions& options,
    const irrigation::core::PlotLayoutInstance* plotLayout,
    QString* errorOut) {
    if (filePath.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("PDF export path is empty.");
        }
        return false;
    }
    if (!ensureParentDirectory(filePath, errorOut)) {
        return false;
    }

    const PaperSize size = plotLayout ? plotLayout->paperSize : options.paperSize;
    const PageOrientation orient = plotLayout ? plotLayout->orientation : options.orientation;
    const int dpi = std::clamp(options.dpi > 0 ? options.dpi : 150, 72, 1200);

    QPdfWriter writer(filePath);
    writer.setResolution(dpi);
    const QPageLayout pageLayout(toQPageSize(size), toQOrientation(orient), QMarginsF(0, 0, 0, 0));
    writer.setPageLayout(pageLayout);
    if (!options.pdfTitle.empty()) {
        writer.setTitle(QString::fromStdString(options.pdfTitle));
    }
    writer.setCreator(options.pdfAuthor.empty()
                          ? QStringLiteral("IrrigationApp")
                          : QString::fromStdString(options.pdfAuthor));

    QPainter painter(&writer);
    if (!painter.isActive()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open PDF writer for '%1'.").arg(filePath);
        }
        return false;
    }

    const int w = writer.width();
    const int h = writer.height();
    if (w <= 0 || h <= 0) {
        painter.end();
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid PDF page dimensions.");
        }
        return false;
    }

    const irrigation::core::BoundingBox2D emptyBounds;
    viewport.renderPlanToPainter(painter, QRectF(0.0, 0.0, w, h), emptyBounds, options, plotLayout);
    painter.end();

    QFile check(filePath);
    if (!check.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to verify exported PDF '%1'.").arg(filePath);
        }
        return false;
    }
    const QByteArray header = check.read(5);
    check.close();
    if (header != "%PDF-") {
        if (errorOut) {
            *errorOut = QStringLiteral("Exported PDF '%1' does not have a valid %PDF- header.")
                            .arg(filePath);
        }
        return false;
    }

    return true;
}

bool exportPlanToImage(
    const PlanViewportWidget& viewport,
    const QString& filePath,
    RasterImageFormat format,
    const irrigation::core::PrintExportOptions& options,
    const irrigation::core::PlotLayoutInstance* plotLayout,
    QString* errorOut) {
    if (filePath.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Image export path is empty.");
        }
        return false;
    }
    if (!ensureParentDirectory(filePath, errorOut)) {
        return false;
    }

    const PaperSize size = plotLayout ? plotLayout->paperSize : options.paperSize;
    const PageOrientation orient = plotLayout ? plotLayout->orientation : options.orientation;
    const auto dims = irrigation::core::paperDimensionsMm(size, orient);
    const double pwMm = dims.widthMm > 1e-3 ? dims.widthMm : 420.0;
    const double phMm = dims.heightMm > 1e-3 ? dims.heightMm : 297.0;
    const int dpi = std::clamp(options.dpi > 0 ? options.dpi : 150, 72, 600);

    const int widthPx = std::clamp(
        static_cast<int>(std::llround(pwMm / 25.4 * dpi)), 100, 8192);
    const int heightPx = std::clamp(
        static_cast<int>(std::llround(phMm / 25.4 * dpi)), 100, 8192);

    QImage image(widthPx, heightPx, QImage::Format_ARGB32);
    if (image.isNull()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to allocate raster image buffer.");
        }
        return false;
    }
    const int dpm = static_cast<int>(std::llround(dpi / 0.0254));
    image.setDotsPerMeterX(dpm);
    image.setDotsPerMeterY(dpm);
    image.fill(Qt::white);

    QPainter painter(&image);
    if (!painter.isActive()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to initialize painter for image export.");
        }
        return false;
    }
    const irrigation::core::BoundingBox2D emptyBounds;
    viewport.renderPlanToPainter(
        painter, QRectF(0.0, 0.0, widthPx, heightPx), emptyBounds, options, plotLayout);
    painter.end();

    const char* fmt = rasterFormatName(format);
    QString saveErr;
    if (!saveRasterImageFile(image, format, filePath, &saveErr)) {
        if (errorOut) {
            *errorOut = saveErr.isEmpty()
                            ? QStringLiteral("Failed to save %1 image to '%2'.")
                                  .arg(QString::fromLatin1(fmt), filePath)
                            : saveErr;
        }
        return false;
    }

    return true;
}

}  // namespace irrigation::ui
