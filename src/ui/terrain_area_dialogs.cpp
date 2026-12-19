// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "terrain_area_dialogs.hpp"
#include "number_locale.hpp"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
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

QString volumeUnitLabel(irrigation::core::VolumeUnit unit) {
    using irrigation::core::VolumeUnit;
    switch (unit) {
        case VolumeUnit::CubicMeters: return QStringLiteral("m\u00B3");
        case VolumeUnit::Liters: return QStringLiteral("L");
        case VolumeUnit::UsGallons: return QStringLiteral("US gal");
        case VolumeUnit::CubicFeet: return QStringLiteral("ft\u00B3");
        case VolumeUnit::AcreFeet: return QStringLiteral("ac-ft");
    }
    return QStringLiteral("m\u00B3");
}

QString precipitationUnitLabel(irrigation::core::PrecipitationUnit unit) {
    using irrigation::core::PrecipitationUnit;
    switch (unit) {
        case PrecipitationUnit::MillimetersPerHour: return QStringLiteral("mm/h");
        case PrecipitationUnit::InchesPerHour: return QStringLiteral("in/h");
    }
    return QStringLiteral("mm/h");
}

QString lengthUnitLabel(irrigation::core::LengthUnit unit) {
    return QString::fromStdString(irrigation::core::lengthUnitSymbol(unit));
}

QString flowUnitLabel(irrigation::core::FlowUnit unit) {
    return QString::fromStdString(irrigation::core::flowUnitSymbol(unit));
}

}  // namespace

// ============================================================================
// ContourDialog
// ============================================================================

ContourDialog::ContourDialog(
    const irrigation::core::UnitSettings& units,
    double initialHeightM,
    double initialToleranceM,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      heightM_(initialHeightM),
      simplificationToleranceM_(initialToleranceM) {
    setObjectName(QStringLiteral("contourDialog"));
    setWindowTitle(tr("Draw Contour"));
    resize(340, 150);

    const QString dSym = lengthUnitLabel(units_.distance);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    heightSpin_ = new QDoubleSpinBox(this);
    heightSpin_->setObjectName(QStringLiteral("contourHeightSpin"));
    heightSpin_->setRange(-100000.0, 100000.0);
    heightSpin_->setDecimals(3);
    heightSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    heightSpin_->setValue(irrigation::core::convertLength(
        initialHeightM, irrigation::core::LengthUnit::Meter, units_.distance));

    toleranceSpin_ = new QDoubleSpinBox(this);
    toleranceSpin_->setObjectName(QStringLiteral("contourToleranceSpin"));
    toleranceSpin_->setRange(0.0, 1000.0);
    toleranceSpin_->setDecimals(3);
    toleranceSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    toleranceSpin_->setValue(irrigation::core::convertLength(
        initialToleranceM, irrigation::core::LengthUnit::Meter, units_.distance));

    form->addRow(tr("Elevation Height:"), heightSpin_);
    form->addRow(tr("Simplification Tolerance:"), toleranceSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ContourDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

double ContourDialog::heightM() const {
    return heightM_;
}

double ContourDialog::simplificationToleranceM() const {
    return simplificationToleranceM_;
}

void ContourDialog::onAcceptClicked() {
    heightM_ = irrigation::core::convertLength(
        heightSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    simplificationToleranceM_ = irrigation::core::convertLength(
        toleranceSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    accept();
}

// ============================================================================
// SpotHeightDialog
// ============================================================================

SpotHeightDialog::SpotHeightDialog(
    const irrigation::core::UnitSettings& units,
    double initialHeightM,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      heightM_(initialHeightM) {
    setObjectName(QStringLiteral("spotHeightDialog"));
    setWindowTitle(tr("Draw Spot Height"));
    resize(320, 120);

    const QString dSym = lengthUnitLabel(units_.distance);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    heightSpin_ = new QDoubleSpinBox(this);
    heightSpin_->setObjectName(QStringLiteral("spotHeightSpin"));
    heightSpin_->setRange(-100000.0, 100000.0);
    heightSpin_->setDecimals(3);
    heightSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    heightSpin_->setValue(irrigation::core::convertLength(
        initialHeightM, irrigation::core::LengthUnit::Meter, units_.distance));

    form->addRow(tr("Elevation Height:"), heightSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SpotHeightDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

double SpotHeightDialog::heightM() const {
    return heightM_;
}

void SpotHeightDialog::onAcceptClicked() {
    heightM_ = irrigation::core::convertLength(
        heightSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    accept();
}

// ============================================================================
// ConvertToElevationsDialog
// ============================================================================

ConvertToElevationsDialog::ConvertToElevationsDialog(
    const irrigation::core::UnitSettings& units,
    const irrigation::core::ConvertToElevationsParams& initial,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      params_(initial) {
    setObjectName(QStringLiteral("convertToElevationsDialog"));
    setWindowTitle(tr("Convert to Elevations"));
    resize(380, 190);

    const QString dSym = lengthUnitLabel(units_.distance);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    toleranceSpin_ = new QDoubleSpinBox(this);
    toleranceSpin_->setObjectName(QStringLiteral("convertElevToleranceSpin"));
    toleranceSpin_->setRange(0.0, 1000.0);
    toleranceSpin_->setDecimals(3);
    toleranceSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    toleranceSpin_->setValue(irrigation::core::convertLength(
        params_.simplificationToleranceM, irrigation::core::LengthUnit::Meter, units_.distance));

    defaultHeightSpin_ = new QDoubleSpinBox(this);
    defaultHeightSpin_->setObjectName(QStringLiteral("convertElevDefaultHeightSpin"));
    defaultHeightSpin_->setRange(-100000.0, 100000.0);
    defaultHeightSpin_->setDecimals(3);
    defaultHeightSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    defaultHeightSpin_->setValue(irrigation::core::convertLength(
        params_.defaultHeightM, irrigation::core::LengthUnit::Meter, units_.distance));

    replaceSourceCheck_ = new QCheckBox(tr("Replace source geometry"), this);
    replaceSourceCheck_->setObjectName(QStringLiteral("convertElevReplaceSourceCheck"));
    replaceSourceCheck_->setChecked(params_.replaceSourceGeometry);

    form->addRow(tr("Simplification Tolerance:"), toleranceSpin_);
    form->addRow(tr("Default Height:"), defaultHeightSpin_);
    form->addRow(QString(), replaceSourceCheck_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConvertToElevationsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

irrigation::core::ConvertToElevationsParams ConvertToElevationsDialog::params() const {
    return params_;
}

void ConvertToElevationsDialog::onAcceptClicked() {
    params_.simplificationToleranceM = irrigation::core::convertLength(
        toleranceSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    params_.defaultHeightM = irrigation::core::convertLength(
        defaultHeightSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    params_.replaceSourceGeometry = replaceSourceCheck_->isChecked();
    accept();
}

// ============================================================================
// IrrigationAreaDialog
// ============================================================================

IrrigationAreaDialog::IrrigationAreaDialog(
    const irrigation::core::UnitSettings& units,
    const irrigation::core::IrrigationAreaEntity& initial,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      entity_(initial) {
    setObjectName(QStringLiteral("irrigationAreaDialog"));
    setWindowTitle(tr("Irrigation Area"));
    resize(400, 260);

    const QString prSym = precipitationUnitLabel(units_.precipitation);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setObjectName(QStringLiteral("areaNameEdit"));
    nameEdit_->setText(QString::fromStdString(entity_.name));

    arcOrientationCheck_ = new QCheckBox(tr("Set Arc Orientation Using Area"), this);
    arcOrientationCheck_->setObjectName(QStringLiteral("areaArcOrientationCheck"));
    arcOrientationCheck_->setChecked(entity_.setArcOrientationUsingArea);

    maxIntensitySpin_ = new QDoubleSpinBox(this);
    maxIntensitySpin_->setObjectName(QStringLiteral("areaMaxIntensitySpin"));
    maxIntensitySpin_->setRange(0.0, 10000.0);
    maxIntensitySpin_->setDecimals(2);
    maxIntensitySpin_->setSuffix(QStringLiteral(" %1").arg(prSym));
    maxIntensitySpin_->setValue(irrigation::core::convertPrecipitation(
        entity_.maxIntensityMmh,
        irrigation::core::PrecipitationUnit::MillimetersPerHour,
        units_.precipitation));

    requirementModeCombo_ = new QComboBox(this);
    requirementModeCombo_->setObjectName(QStringLiteral("areaRequirementModeCombo"));
    requirementModeCombo_->addItem(tr("Depth"),
                                   static_cast<int>(irrigation::core::WaterRequirementMode::Depth));
    requirementModeCombo_->addItem(tr("Volume"),
                                   static_cast<int>(irrigation::core::WaterRequirementMode::Volume));
    const int modeIdx = entity_.requirementMode == irrigation::core::WaterRequirementMode::Volume
                            ? 1
                            : 0;
    requirementModeCombo_->setCurrentIndex(modeIdx);

    requiredWaterLabel_ = new QLabel(this);
    requiredWaterSpin_ = new QDoubleSpinBox(this);
    requiredWaterSpin_->setObjectName(QStringLiteral("areaRequiredWaterSpin"));
    requiredWaterSpin_->setRange(0.0, 100000000.0);
    requiredWaterSpin_->setDecimals(4);

    if (entity_.requirementMode == irrigation::core::WaterRequirementMode::Volume) {
        requiredWaterSpin_->setValue(irrigation::core::convertVolume(
            entity_.requiredWaterValue,
            irrigation::core::VolumeUnit::CubicMeters,
            units_.volume));
    } else {
        requiredWaterSpin_->setValue(irrigation::core::convertLength(
            entity_.requiredWaterValue,
            irrigation::core::LengthUnit::Meter,
            units_.distance));
    }
    updateRequiredValueSuffix();

    form->addRow(tr("Name:"), nameEdit_);
    form->addRow(QString(), arcOrientationCheck_);
    form->addRow(tr("Max Intensity:"), maxIntensitySpin_);
    form->addRow(tr("Requirement Mode:"), requirementModeCombo_);
    form->addRow(requiredWaterLabel_, requiredWaterSpin_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &IrrigationAreaDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(requirementModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &IrrigationAreaDialog::onRequirementModeChanged);
}

irrigation::core::IrrigationAreaEntity IrrigationAreaDialog::irrigationAreaEntity() const {
    return entity_;
}

void IrrigationAreaDialog::updateRequiredValueSuffix() {
    const auto mode = static_cast<irrigation::core::WaterRequirementMode>(
        requirementModeCombo_->currentData().toInt());
    if (mode == irrigation::core::WaterRequirementMode::Volume) {
        requiredWaterLabel_->setText(tr("Required Volume:"));
        requiredWaterSpin_->setSuffix(QStringLiteral(" %1").arg(volumeUnitLabel(units_.volume)));
    } else {
        requiredWaterLabel_->setText(tr("Required Depth:"));
        requiredWaterSpin_->setSuffix(QStringLiteral(" %1").arg(lengthUnitLabel(units_.distance)));
    }
}

void IrrigationAreaDialog::onRequirementModeChanged(int /*index*/) {
    updateRequiredValueSuffix();
}

void IrrigationAreaDialog::onAcceptClicked() {
    entity_.name = nameEdit_->text().trimmed().toStdString();
    entity_.setArcOrientationUsingArea = arcOrientationCheck_->isChecked();
    entity_.maxIntensityMmh = irrigation::core::convertPrecipitation(
        maxIntensitySpin_->value(),
        units_.precipitation,
        irrigation::core::PrecipitationUnit::MillimetersPerHour);
    entity_.requirementMode = static_cast<irrigation::core::WaterRequirementMode>(
        requirementModeCombo_->currentData().toInt());
    if (entity_.requirementMode == irrigation::core::WaterRequirementMode::Volume) {
        entity_.requiredWaterValue = irrigation::core::convertVolume(
            requiredWaterSpin_->value(),
            units_.volume,
            irrigation::core::VolumeUnit::CubicMeters);
    } else {
        entity_.requiredWaterValue = irrigation::core::convertLength(
            requiredWaterSpin_->value(),
            units_.distance,
            irrigation::core::LengthUnit::Meter);
    }
    accept();
}

// ============================================================================
// ShowFlowDialog
// ============================================================================

ShowFlowDialog::ShowFlowDialog(
    const irrigation::core::ShowFlowSummary& summary,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("showFlowDialog"));
    setWindowTitle(tr("Show Flow"));
    resize(380, 220);

    const QString aSym = areaUnitLabel(units.area);
    const QString fSym = flowUnitLabel(units.flow);
    const QString prSym = precipitationUnitLabel(units.precipitation);

    const double planArea = irrigation::core::convertArea(
        summary.planAreaM2, irrigation::core::AreaUnit::SquareMeters, units.area);
    const double totalFlow = irrigation::core::convertFlow(
        summary.totalNominalFlowLs, irrigation::core::FlowUnit::LitersPerSecond, units.flow);
    const double meanPrecip = irrigation::core::convertPrecipitation(
        summary.meanPrecipitationRateMmh,
        irrigation::core::PrecipitationUnit::MillimetersPerHour,
        units.precipitation);

    const QString areaText = QStringLiteral("%1 %2").arg(formatNumber(planArea, 2)).arg(aSym);
    const QString outletText = QString::number(summary.outletCount);
    const QString flowText = QStringLiteral("%1 %2").arg(formatNumber(totalFlow, 2)).arg(fSym);
    const QString precipText = QStringLiteral("%1 %2").arg(formatNumber(meanPrecip, 2)).arg(prSym);

    formattedText_ = QStringLiteral(
                         "Show Flow Summary\n"
                         "Plan Area: %1\n"
                         "Outlet Count: %2\n"
                         "Total Nominal Flow: %3\n"
                         "Mean Precipitation Rate: %4")
                         .arg(areaText, outletText, flowText, precipText);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto makeVal = [this](const QString& text, const QString& objName) {
        auto* lbl = new QLabel(text, this);
        lbl->setObjectName(objName);
        lbl->setProperty("role", QStringLiteral("mono"));
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return lbl;
    };

    form->addRow(tr("Plan Area:"), makeVal(areaText, QStringLiteral("showFlowPlanArea")));
    form->addRow(tr("Outlet Count:"), makeVal(outletText, QStringLiteral("showFlowOutletCount")));
    form->addRow(tr("Total Nominal Flow:"), makeVal(flowText, QStringLiteral("showFlowTotalFlow")));
    form->addRow(tr("Mean Precipitation Rate:"),
                 makeVal(precipText, QStringLiteral("showFlowMeanPrecip")));
    root->addLayout(form);

    copiedHintLabel_ = new QLabel(QString(), this);
    copiedHintLabel_->setObjectName(QStringLiteral("showFlowCopiedHint"));
    copiedHintLabel_->setVisible(false);
    root->addWidget(copiedHintLabel_);

    auto* buttonRow = new QHBoxLayout();
    copyButton_ = new QPushButton(tr("Copy"), this);
    copyButton_->setObjectName(QStringLiteral("showFlowCopyButton"));
    connect(copyButton_, &QPushButton::clicked, this, &ShowFlowDialog::onCopyClicked);
    buttonRow->addWidget(copyButton_);
    buttonRow->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    buttonRow->addWidget(buttons);

    root->addLayout(buttonRow);
}

QString ShowFlowDialog::formattedSummaryText() const {
    return formattedText_;
}

void ShowFlowDialog::copyToClipboard() const {
    if (QClipboard* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(formattedText_);
    }
}

void ShowFlowDialog::onCopyClicked() {
    copyToClipboard();
    if (copiedHintLabel_) {
        copiedHintLabel_->setText(tr("Copied to clipboard."));
        copiedHintLabel_->setVisible(true);
    }
}

}  // namespace irrigation::ui
