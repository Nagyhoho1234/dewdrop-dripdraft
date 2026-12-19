// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "design_dialogs.hpp"
#include "number_locale.hpp"
#include "path_utils.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QStatusBar>
#include <QFrame>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

#include "irrigation/ui/theme_contract.hpp"

namespace irrigation::ui {

namespace {

constexpr const char* kSettingsOrg = "IrrigationApp";
constexpr const char* kSettingsApp = "IrrigationApp";
constexpr const char* kDesignParamsGroup = "DesignParametersDefaults";

QString velocityUnitLabel(irrigation::core::VelocityUnit unit) {
    return unit == irrigation::core::VelocityUnit::FeetPerSecond
               ? QStringLiteral("ft/s")
               : QStringLiteral("m/s");
}

QString lengthUnitLabel(irrigation::core::LengthUnit unit) {
    return QString::fromStdString(irrigation::core::lengthUnitSymbol(unit));
}

QString severityLabel(irrigation::core::DiagnosticSeverity severity) {
    using irrigation::core::DiagnosticSeverity;
    switch (severity) {
        case DiagnosticSeverity::Info: return QStringLiteral("Info");
        case DiagnosticSeverity::Warning: return QStringLiteral("Warning");
        case DiagnosticSeverity::Error: return QStringLiteral("Error");
    }
    return QStringLiteral("Info");
}

QColor toQColor(const irrigation::core::ColorRgba& c) {
    return QColor(c.r, c.g, c.b, c.a);
}

irrigation::core::ColorRgba toColorRgba(const QColor& c) {
    return irrigation::core::ColorRgba{
        static_cast<std::uint8_t>(std::clamp(c.red(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.green(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.blue(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.alpha(), 0, 255))
    };
}

QString reportKindTitle(irrigation::core::HydraulicReportKind kind) {
    using irrigation::core::HydraulicReportKind;
    switch (kind) {
        case HydraulicReportKind::DesignSummary: return QStringLiteral("Design Summary");
        case HydraulicReportKind::SystemDuty: return QStringLiteral("System Duty Report");
        case HydraulicReportKind::ZoneFlow: return QStringLiteral("Zone Flow Report");
        case HydraulicReportKind::WaterRequirements: return QStringLiteral("Water Requirements");
        case HydraulicReportKind::ZoneDesignFull: return QStringLiteral("Zone Design Full");
        case HydraulicReportKind::ZoneDesignPipe: return QStringLiteral("Zone Design Pipe Report");
        case HydraulicReportKind::MainlineDesignFull: return QStringLiteral("Mainline Design Full");
        case HydraulicReportKind::MainlineDesignPipe: return QStringLiteral("Mainline Design Pipe Report");
    }
    return QStringLiteral("Design Summary");
}

int pricingTypeToIndex(irrigation::core::PricingType pricingType) {
    using irrigation::core::PricingType;
    switch (pricingType) {
        case PricingType::Wholesale: return 0;
        case PricingType::Retail: return 1;
        case PricingType::Multiplier: return 2;
    }
    return 0;
}

irrigation::core::PricingType indexToPricingType(int index) {
    using irrigation::core::PricingType;
    switch (index) {
        case 1: return PricingType::Retail;
        case 2: return PricingType::Multiplier;
        default: return PricingType::Wholesale;
    }
}

}  // namespace

// ============================================================================
// DesignParametersDialog
// ============================================================================

DesignParametersDialog::DesignParametersDialog(
    const irrigation::core::DesignParameters& params,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      params_(params) {
    setObjectName(QStringLiteral("designParametersDialog"));
    setWindowTitle(tr("Design Parameters"));
    resize(460, 360);

    const QString vSym = velocityUnitLabel(units_.velocity);
    const QString dSym = lengthUnitLabel(units_.distance);

    auto* root = new QVBoxLayout(this);

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setObjectName(QStringLiteral("designParamsTabs"));

    // --- Hydraulic tab ---
    auto* hydraulicTab = new QWidget(tabWidget_);
    hydraulicTab->setObjectName(QStringLiteral("designParamsHydraulicTab"));
    auto* hydForm = new QFormLayout(hydraulicTab);

    maxZoneVelocitySpin_ = new QDoubleSpinBox(hydraulicTab);
    maxZoneVelocitySpin_->setObjectName(QStringLiteral("maxZoneVelocitySpin"));
    maxZoneVelocitySpin_->setRange(0.01, 100.0);
    maxZoneVelocitySpin_->setDecimals(3);
    maxZoneVelocitySpin_->setSingleStep(0.1);
    maxZoneVelocitySpin_->setSuffix(QStringLiteral(" %1").arg(vSym));

    maxMainlineVelocitySpin_ = new QDoubleSpinBox(hydraulicTab);
    maxMainlineVelocitySpin_->setObjectName(QStringLiteral("maxMainlineVelocitySpin"));
    maxMainlineVelocitySpin_->setRange(0.01, 100.0);
    maxMainlineVelocitySpin_->setDecimals(3);
    maxMainlineVelocitySpin_->setSingleStep(0.1);
    maxMainlineVelocitySpin_->setSuffix(QStringLiteral(" %1").arg(vSym));

    maxVelocityIterationsSpin_ = new QSpinBox(hydraulicTab);
    maxVelocityIterationsSpin_->setObjectName(QStringLiteral("maxVelocityIterationsSpin"));
    maxVelocityIterationsSpin_->setRange(1, 1000);

    hydForm->addRow(tr("Max Zone Pipe Velocity:"), maxZoneVelocitySpin_);
    hydForm->addRow(tr("Max Mainline Pipe Velocity:"), maxMainlineVelocitySpin_);
    hydForm->addRow(tr("Max Velocity Iterations:"), maxVelocityIterationsSpin_);
    tabWidget_->addTab(hydraulicTab, tr("Hydraulic"));

    // --- Economic tab ---
    auto* economicTab = new QWidget(tabWidget_);
    economicTab->setObjectName(QStringLiteral("designParamsEconomicTab"));
    auto* econForm = new QFormLayout(economicTab);

    pricingTypeCombo_ = new QComboBox(economicTab);
    pricingTypeCombo_->setObjectName(QStringLiteral("defaultPricingTypeCombo"));
    pricingTypeCombo_->addItem(tr("Wholesale"), static_cast<int>(irrigation::core::PricingType::Wholesale));
    pricingTypeCombo_->addItem(tr("Retail"), static_cast<int>(irrigation::core::PricingType::Retail));
    pricingTypeCombo_->addItem(tr("Multiplier"), static_cast<int>(irrigation::core::PricingType::Multiplier));

    wholesaleMarginSpin_ = new QDoubleSpinBox(economicTab);
    wholesaleMarginSpin_->setObjectName(QStringLiteral("wholesaleMarginSpin"));
    wholesaleMarginSpin_->setRange(-100.0, 1000.0);
    wholesaleMarginSpin_->setDecimals(2);
    wholesaleMarginSpin_->setSuffix(QStringLiteral(" %"));

    retailDiscountSpin_ = new QDoubleSpinBox(economicTab);
    retailDiscountSpin_->setObjectName(QStringLiteral("retailDiscountSpin"));
    retailDiscountSpin_->setRange(-100.0, 100.0);
    retailDiscountSpin_->setDecimals(2);
    retailDiscountSpin_->setSuffix(QStringLiteral(" %"));

    econForm->addRow(tr("Default Pricing Type:"), pricingTypeCombo_);
    econForm->addRow(tr("Wholesale Margin:"), wholesaleMarginSpin_);
    econForm->addRow(tr("Retail Discount:"), retailDiscountSpin_);
    tabWidget_->addTab(economicTab, tr("Economic"));

    // --- Analysis tab ---
    auto* analysisTab = new QWidget(tabWidget_);
    analysisTab->setObjectName(QStringLiteral("designParamsAnalysisTab"));
    auto* anaForm = new QFormLayout(analysisTab);

    mainlineFactorSpin_ = new QDoubleSpinBox(analysisTab);
    mainlineFactorSpin_->setObjectName(QStringLiteral("mainlineAnalysisFactorSpin"));
    mainlineFactorSpin_->setRange(0.000001, 10.0);
    mainlineFactorSpin_->setDecimals(6);
    mainlineFactorSpin_->setSingleStep(0.0001);

    demGridSizeSpin_ = new QDoubleSpinBox(analysisTab);
    demGridSizeSpin_->setObjectName(QStringLiteral("demGridSizeSpin"));
    demGridSizeSpin_->setRange(0.0, 10000.0);
    demGridSizeSpin_->setDecimals(3);
    demGridSizeSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));
    demGridSizeSpin_->setSpecialValueText(tr("Auto (0)"));

    maxContoursSpin_ = new QSpinBox(analysisTab);
    maxContoursSpin_->setObjectName(QStringLiteral("maxContoursSpin"));
    maxContoursSpin_->setRange(1, 10000);

    contourToleranceSpin_ = new QDoubleSpinBox(analysisTab);
    contourToleranceSpin_->setObjectName(QStringLiteral("contourToleranceSpin"));
    contourToleranceSpin_->setRange(0.0, 1000.0);
    contourToleranceSpin_->setDecimals(3);
    contourToleranceSpin_->setSuffix(QStringLiteral(" %1").arg(dSym));

    autoheadMinSpacingSpin_ = new QDoubleSpinBox(analysisTab);
    autoheadMinSpacingSpin_->setObjectName(QStringLiteral("autoheadMinSpacingSpin"));
    autoheadMinSpacingSpin_->setRange(1.0, 200.0);
    autoheadMinSpacingSpin_->setDecimals(1);
    autoheadMinSpacingSpin_->setSuffix(QStringLiteral(" %"));

    autoheadMaxSpacingSpin_ = new QDoubleSpinBox(analysisTab);
    autoheadMaxSpacingSpin_->setObjectName(QStringLiteral("autoheadMaxSpacingSpin"));
    autoheadMaxSpacingSpin_->setRange(1.0, 200.0);
    autoheadMaxSpacingSpin_->setDecimals(1);
    autoheadMaxSpacingSpin_->setSuffix(QStringLiteral(" %"));

    anaForm->addRow(tr("Mainline Analysis Factor:"), mainlineFactorSpin_);
    anaForm->addRow(tr("DEM Grid Size:"), demGridSizeSpin_);
    anaForm->addRow(tr("Max Contours for Interpolation:"), maxContoursSpin_);
    anaForm->addRow(tr("Contour Simplification Tolerance:"), contourToleranceSpin_);
    anaForm->addRow(tr("Autohead Min Spacing:"), autoheadMinSpacingSpin_);
    anaForm->addRow(tr("Autohead Max Spacing:"), autoheadMaxSpacingSpin_);
    tabWidget_->addTab(analysisTab, tr("Analysis"));

    root->addWidget(tabWidget_);

    auto* footerRow = new QHBoxLayout();
    auto* saveDefaultsBtn = new QPushButton(tr("Save as Defaults"), this);
    saveDefaultsBtn->setObjectName(QStringLiteral("saveDesignDefaultsButton"));
    connect(saveDefaultsBtn, &QPushButton::clicked,
            this, &DesignParametersDialog::onSaveDefaultsClicked);

    auto* restoreDefaultsBtn = new QPushButton(tr("Restore Defaults"), this);
    restoreDefaultsBtn->setObjectName(QStringLiteral("restoreDesignDefaultsButton"));
    connect(restoreDefaultsBtn, &QPushButton::clicked,
            this, &DesignParametersDialog::onRestoreDefaultsClicked);

    footerRow->addWidget(saveDefaultsBtn);
    footerRow->addWidget(restoreDefaultsBtn);
    footerRow->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &DesignParametersDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footerRow->addWidget(buttons);

    root->addLayout(footerRow);

    applyParametersToWidgets(params_);
}

irrigation::core::DesignParameters DesignParametersDialog::designParameters() const {
    return params_;
}

irrigation::core::DesignParameters DesignParametersDialog::loadSavedDefaults() {
    irrigation::core::DesignParameters defaults;
    QSettings settings(QString::fromLatin1(kSettingsOrg),
                       QString::fromLatin1(kSettingsApp));
    settings.beginGroup(QString::fromLatin1(kDesignParamsGroup));
    defaults.maxZonePipeVelocityMs =
        settings.value(QStringLiteral("maxZonePipeVelocityMs"),
                       defaults.maxZonePipeVelocityMs).toDouble();
    defaults.maxMainlinePipeVelocityMs =
        settings.value(QStringLiteral("maxMainlinePipeVelocityMs"),
                       defaults.maxMainlinePipeVelocityMs).toDouble();
    defaults.maxVelocityIterations =
        settings.value(QStringLiteral("maxVelocityIterations"),
                       defaults.maxVelocityIterations).toInt();
    defaults.mainlineAnalysisFactor =
        settings.value(QStringLiteral("mainlineAnalysisFactor"),
                       defaults.mainlineAnalysisFactor).toDouble();
    defaults.demGridSizeM =
        settings.value(QStringLiteral("demGridSizeM"),
                       defaults.demGridSizeM).toDouble();
    defaults.maxContoursForInterpolation =
        settings.value(QStringLiteral("maxContoursForInterpolation"),
                       defaults.maxContoursForInterpolation).toInt();
    defaults.contourSimplificationToleranceM =
        settings.value(QStringLiteral("contourSimplificationToleranceM"),
                       defaults.contourSimplificationToleranceM).toDouble();
    defaults.autoheadMinSpacingPct =
        settings.value(QStringLiteral("autoheadMinSpacingPct"),
                       defaults.autoheadMinSpacingPct).toDouble();
    defaults.autoheadMaxSpacingPct =
        settings.value(QStringLiteral("autoheadMaxSpacingPct"),
                       defaults.autoheadMaxSpacingPct).toDouble();
    defaults.defaultPricingType = indexToPricingType(
        settings.value(QStringLiteral("defaultPricingType"),
                       pricingTypeToIndex(defaults.defaultPricingType)).toInt());
    defaults.wholesaleMarginPct =
        settings.value(QStringLiteral("wholesaleMarginPct"),
                       defaults.wholesaleMarginPct).toDouble();
    defaults.retailDiscountPct =
        settings.value(QStringLiteral("retailDiscountPct"),
                       defaults.retailDiscountPct).toDouble();
    settings.endGroup();
    return defaults;
}

void DesignParametersDialog::applyParametersToWidgets(
    const irrigation::core::DesignParameters& params) {
    using irrigation::core::LengthUnit;
    using irrigation::core::VelocityUnit;

    maxZoneVelocitySpin_->setValue(irrigation::core::convertVelocity(
        params.maxZonePipeVelocityMs, VelocityUnit::MetersPerSecond, units_.velocity));
    maxMainlineVelocitySpin_->setValue(irrigation::core::convertVelocity(
        params.maxMainlinePipeVelocityMs, VelocityUnit::MetersPerSecond, units_.velocity));
    maxVelocityIterationsSpin_->setValue(std::clamp(params.maxVelocityIterations, 1, 1000));

    pricingTypeCombo_->setCurrentIndex(pricingTypeToIndex(params.defaultPricingType));
    wholesaleMarginSpin_->setValue(params.wholesaleMarginPct);
    retailDiscountSpin_->setValue(params.retailDiscountPct);

    mainlineFactorSpin_->setValue(params.mainlineAnalysisFactor);
    demGridSizeSpin_->setValue(irrigation::core::convertLength(
        params.demGridSizeM, LengthUnit::Meter, units_.distance));
    maxContoursSpin_->setValue(std::clamp(params.maxContoursForInterpolation, 1, 10000));
    contourToleranceSpin_->setValue(irrigation::core::convertLength(
        params.contourSimplificationToleranceM, LengthUnit::Meter, units_.distance));
    autoheadMinSpacingSpin_->setValue(params.autoheadMinSpacingPct);
    autoheadMaxSpacingSpin_->setValue(params.autoheadMaxSpacingPct);
}

irrigation::core::DesignParameters DesignParametersDialog::readParametersFromWidgets() const {
    using irrigation::core::LengthUnit;
    using irrigation::core::VelocityUnit;

    irrigation::core::DesignParameters out = params_;
    out.maxZonePipeVelocityMs = irrigation::core::convertVelocity(
        maxZoneVelocitySpin_->value(), units_.velocity, VelocityUnit::MetersPerSecond);
    out.maxMainlinePipeVelocityMs = irrigation::core::convertVelocity(
        maxMainlineVelocitySpin_->value(), units_.velocity, VelocityUnit::MetersPerSecond);
    out.maxVelocityIterations = maxVelocityIterationsSpin_->value();

    out.defaultPricingType = indexToPricingType(pricingTypeCombo_->currentIndex());
    out.wholesaleMarginPct = wholesaleMarginSpin_->value();
    out.retailDiscountPct = retailDiscountSpin_->value();

    out.mainlineAnalysisFactor = mainlineFactorSpin_->value();
    out.demGridSizeM = irrigation::core::convertLength(
        demGridSizeSpin_->value(), units_.distance, LengthUnit::Meter);
    out.maxContoursForInterpolation = maxContoursSpin_->value();
    out.contourSimplificationToleranceM = irrigation::core::convertLength(
        contourToleranceSpin_->value(), units_.distance, LengthUnit::Meter);
    out.autoheadMinSpacingPct = autoheadMinSpacingSpin_->value();
    out.autoheadMaxSpacingPct = autoheadMaxSpacingSpin_->value();
    return out;
}

void DesignParametersDialog::onSaveDefaultsClicked() {
    const auto current = readParametersFromWidgets();
    if (current.autoheadMinSpacingPct > current.autoheadMaxSpacingPct) {
        QMessageBox::warning(
            this,
            tr("Invalid Spacing Limits"),
            tr("Autohead Min Spacing must be less than or equal to Max Spacing."));
        return;
    }

    QSettings settings(QString::fromLatin1(kSettingsOrg),
                       QString::fromLatin1(kSettingsApp));
    settings.beginGroup(QString::fromLatin1(kDesignParamsGroup));
    settings.setValue(QStringLiteral("maxZonePipeVelocityMs"), current.maxZonePipeVelocityMs);
    settings.setValue(QStringLiteral("maxMainlinePipeVelocityMs"), current.maxMainlinePipeVelocityMs);
    settings.setValue(QStringLiteral("maxVelocityIterations"), current.maxVelocityIterations);
    settings.setValue(QStringLiteral("mainlineAnalysisFactor"), current.mainlineAnalysisFactor);
    settings.setValue(QStringLiteral("demGridSizeM"), current.demGridSizeM);
    settings.setValue(QStringLiteral("maxContoursForInterpolation"), current.maxContoursForInterpolation);
    settings.setValue(QStringLiteral("contourSimplificationToleranceM"), current.contourSimplificationToleranceM);
    settings.setValue(QStringLiteral("autoheadMinSpacingPct"), current.autoheadMinSpacingPct);
    settings.setValue(QStringLiteral("autoheadMaxSpacingPct"), current.autoheadMaxSpacingPct);
    settings.setValue(QStringLiteral("defaultPricingType"), pricingTypeToIndex(current.defaultPricingType));
    settings.setValue(QStringLiteral("wholesaleMarginPct"), current.wholesaleMarginPct);
    settings.setValue(QStringLiteral("retailDiscountPct"), current.retailDiscountPct);
    settings.endGroup();
    settings.sync();
}

void DesignParametersDialog::onRestoreDefaultsClicked() {
    const irrigation::core::DesignParameters factoryDefaults;
    applyParametersToWidgets(factoryDefaults);
}

void DesignParametersDialog::onAcceptClicked() {
    const auto candidate = readParametersFromWidgets();
    if (candidate.autoheadMinSpacingPct > candidate.autoheadMaxSpacingPct) {
        QMessageBox::warning(
            this,
            tr("Invalid Spacing Limits"),
            tr("Autohead Min Spacing must be less than or equal to Max Spacing."));
        tabWidget_->setCurrentIndex(2);
        autoheadMinSpacingSpin_->setFocus();
        return;
    }
    params_ = candidate;
    accept();
}

// ============================================================================
// ZoneRunTimesDialog
// ============================================================================

ZoneRunTimesDialog::ZoneRunTimesDialog(
    const std::vector<ZoneRunTimeEntry>& entries,
    QWidget* parent)
    : QDialog(parent),
      entries_(entries) {
    setObjectName(QStringLiteral("zoneRunTimesDialog"));
    setWindowTitle(tr("Zone Run Times"));
    resize(420, 320);

    auto* root = new QVBoxLayout(this);

    auto* intro = new QLabel(
        tr("Confirm or adjust zone operating durations (H:MM):"), this);
    intro->setWordWrap(true);
    root->addWidget(intro);

    table_ = new QTableWidget(static_cast<int>(entries_.size()), 2, this);
    table_->setObjectName(QStringLiteral("zoneRunTimesTable"));
    table_->setHorizontalHeaderLabels({tr("Zone Name"), tr("On (H:MM)")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const int row = static_cast<int>(i);
        const auto& entry = entries_[i];
        runTimes_[entry.controlValveId] = entry.runTime;

        auto* nameItem = new QTableWidgetItem(entry.zoneName);
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        table_->setItem(row, 0, nameItem);

        auto* timeItem = new QTableWidgetItem(formatRunTime(entry.runTime));
        timeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        table_->setItem(row, 1, timeItem);
    }

    root->addWidget(table_, 1);

    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("zoneRunTimesErrorLabel"));
    errorLabel_->setStyleSheet(QStringLiteral("color: #DC2828;"));
    errorLabel_->setVisible(false);
    root->addWidget(errorLabel_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ZoneRunTimesDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

std::map<irrigation::core::EntityId, irrigation::core::RunTimeDuration>
ZoneRunTimesDialog::zoneRunTimes() const {
    return runTimes_;
}

bool ZoneRunTimesDialog::parseRunTime(
    const QString& text,
    irrigation::core::RunTimeDuration& outDuration) {
    static const QRegularExpression kPattern(QStringLiteral(R"(^(\d+):([0-5]\d)$)"));
    const QString trimmed = text.trimmed();
    const auto match = kPattern.match(trimmed);
    if (!match.hasMatch()) {
        return false;
    }
    bool okHours = false;
    bool okMinutes = false;
    const int hours = match.captured(1).toInt(&okHours);
    const int minutes = match.captured(2).toInt(&okMinutes);
    if (!okHours || !okMinutes || hours < 0 || minutes < 0 || minutes >= 60) {
        return false;
    }
    outDuration.hours = hours;
    outDuration.minutes = minutes;
    return true;
}

QString ZoneRunTimesDialog::formatRunTime(
    const irrigation::core::RunTimeDuration& duration) {
    const int totalMins = std::max(0, duration.hours * 60 + duration.minutes);
    const int hours = totalMins / 60;
    const int mins = totalMins % 60;
    return QStringLiteral("%1:%2").arg(hours).arg(mins, 2, 10, QLatin1Char('0'));
}

void ZoneRunTimesDialog::onAcceptClicked() {
    std::map<irrigation::core::EntityId, irrigation::core::RunTimeDuration> parsed;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const int row = static_cast<int>(i);
        const auto* item = table_->item(row, 1);
        const QString text = item ? item->text() : QString();
        irrigation::core::RunTimeDuration dur;
        if (!parseRunTime(text, dur)) {
            errorLabel_->setText(
                tr("Invalid run time \"%1\" for zone \"%2\". Use H:MM (e.g. 0:30, 1:15).")
                    .arg(text, entries_[i].zoneName));
            errorLabel_->setVisible(true);
            table_->setCurrentCell(row, 1);
            return;
        }
        parsed[entries_[i].controlValveId] = dur;
    }
    errorLabel_->setVisible(false);
    runTimes_ = std::move(parsed);
    accept();
}

// ============================================================================
// ViewErrorsDialog
// ============================================================================

ViewErrorsDialog::ViewErrorsDialog(
    const std::vector<irrigation::core::Diagnostic>& diagnostics,
    const irrigation::core::UnitSettings& units,
    bool userOriginEnabled,
    const irrigation::core::Point2D& userOrigin,
    QWidget* parent)
    : QDialog(parent),
      diagnostics_(diagnostics),
      units_(units),
      userOriginEnabled_(userOriginEnabled),
      userOrigin_(userOrigin) {
    setObjectName(QStringLiteral("viewErrorsDialog"));
    setWindowTitle(tr("View Errors & Warnings"));
    resize(820, 440);

    auto* root = new QVBoxLayout(this);

    auto* filterRow = new QHBoxLayout();
    filterRow->addWidget(new QLabel(tr("Filter:"), this));
    filterCombo_ = new QComboBox(this);
    filterCombo_->setObjectName(QStringLiteral("severityFilterCombo"));
    filterCombo_->addItem(tr("All"));
    filterCombo_->addItem(tr("Errors"));
    filterCombo_->addItem(tr("Warnings"));
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ViewErrorsDialog::onFilterChanged);
    filterRow->addWidget(filterCombo_);
    filterRow->addStretch();

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("diagnosticsCountLabel"));
    filterRow->addWidget(statusLabel_);
    root->addLayout(filterRow);

    table_ = new QTableWidget(0, 5, this);
    table_->setObjectName(QStringLiteral("diagnosticsTable"));
    table_->setHorizontalHeaderLabels({
        tr("Severity"),
        tr("Rule ID"),
        tr("Entity UID"),
        tr("Location (X, Y)"),
        tr("Message")
    });
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    connect(table_, &QTableWidget::cellDoubleClicked,
            this, &ViewErrorsDialog::onCellDoubleClicked);
    root->addWidget(table_, 1);

    auto* buttonRow = new QHBoxLayout();
    copyButton_ = new QPushButton(tr("Copy"), this);
    copyButton_->setObjectName(QStringLiteral("copyDiagnosticsButton"));
    connect(copyButton_, &QPushButton::clicked, this, &ViewErrorsDialog::onCopyClicked);
    buttonRow->addWidget(copyButton_);
    buttonRow->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttonRow->addWidget(buttons);
    root->addLayout(buttonRow);

    populateTable();
}

void ViewErrorsDialog::setSeverityFilter(int filterIndex) {
    filterCombo_->setCurrentIndex(std::clamp(filterIndex, 0, 2));
}

int ViewErrorsDialog::visibleRowCount() const {
    return table_ ? table_->rowCount() : 0;
}

QString ViewErrorsDialog::formattedText() const {
    QStringList lines;
    lines << QStringLiteral("Severity\tRule ID\tEntity UID\tLocation (X, Y)\tMessage");
    const int rows = table_->rowCount();
    for (int r = 0; r < rows; ++r) {
        QStringList cols;
        for (int c = 0; c < 5; ++c) {
            const auto* item = table_->item(r, c);
            cols << (item ? item->text() : QString());
        }
        lines << cols.join(QLatin1Char('\t'));
    }
    return lines.join(QLatin1Char('\n'));
}

void ViewErrorsDialog::copyToClipboard() const {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(formattedText());
    }
}

void ViewErrorsDialog::populateTable() {
    using irrigation::core::DiagnosticSeverity;
    using irrigation::core::LengthUnit;

    const int filterIdx = filterCombo_->currentIndex();
    visibleIndices_.clear();
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
        const auto sev = diagnostics_[i].severity;
        if (filterIdx == 1 && sev != DiagnosticSeverity::Error) {
            continue;
        }
        if (filterIdx == 2 && sev != DiagnosticSeverity::Warning) {
            continue;
        }
        visibleIndices_.push_back(i);
    }

    const QString dSym = lengthUnitLabel(units_.distance);
    const int prec = std::clamp(units_.statusBarPrecision, 0, 6);

    table_->setRowCount(static_cast<int>(visibleIndices_.size()));
    for (std::size_t r = 0; r < visibleIndices_.size(); ++r) {
        const int row = static_cast<int>(r);
        const auto& diag = diagnostics_[visibleIndices_[r]];

        auto* sevItem = new QTableWidgetItem(severityLabel(diag.severity));
        if (diag.severity == DiagnosticSeverity::Error) {
            sevItem->setForeground(QColor(QStringLiteral("#DC2828")));
        } else if (diag.severity == DiagnosticSeverity::Warning) {
            sevItem->setForeground(QColor(QStringLiteral("#B45309")));
        }
        table_->setItem(row, 0, sevItem);
        table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(diag.ruleId)));

        const QString uidText = diag.entityId.has_value()
                                    ? QString::number(static_cast<qulonglong>(*diag.entityId))
                                    : QStringLiteral("-");
        table_->setItem(row, 2, new QTableWidgetItem(uidText));

        QString locText = QStringLiteral("-");
        if (diag.location.has_value()) {
            const double rawX = userOriginEnabled_
                                    ? (diag.location->x - userOrigin_.x)
                                    : diag.location->x;
            const double rawY = userOriginEnabled_
                                    ? (diag.location->y - userOrigin_.y)
                                    : diag.location->y;
            const double dx = irrigation::core::convertLength(
                rawX, LengthUnit::Meter, units_.distance);
            const double dy = irrigation::core::convertLength(
                rawY, LengthUnit::Meter, units_.distance);
            locText = QStringLiteral("(%1, %2) %3")
                          .arg(formatNumber(dx, prec))
                          .arg(formatNumber(dy, prec))
                          .arg(dSym);
        }
        table_->setItem(row, 3, new QTableWidgetItem(locText));
        table_->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(diag.message)));
    }

    statusLabel_->setText(
        tr("%1 item(s)").arg(static_cast<qulonglong>(visibleIndices_.size())));
}

void ViewErrorsDialog::onFilterChanged(int /*index*/) {
    populateTable();
}

void ViewErrorsDialog::onCopyClicked() {
    copyToClipboard();
}

void ViewErrorsDialog::onCellDoubleClicked(int row, int /*column*/) {
    if (row < 0 || static_cast<std::size_t>(row) >= visibleIndices_.size()) {
        return;
    }
    const auto& diag = diagnostics_[visibleIndices_[static_cast<std::size_t>(row)]];
    if (diag.location.has_value()) {
        emit navigateToLocation(*diag.location);
    }
}

// ============================================================================
// ReportSettingsDialog
// ============================================================================

ReportSettingsDialog::ReportSettingsDialog(
    const irrigation::core::PressureLimitMarkerSettings& initialSettings,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent),
      units_(units),
      settings_(initialSettings),
      minColor_(toQColor(initialSettings.minMarkerColor)),
      maxColor_(toQColor(initialSettings.maxMarkerColor)),
      bgColor_(toQColor(initialSettings.backgroundColor)) {
    setObjectName(QStringLiteral("reportSettingsDialog"));
    setWindowTitle(tr("Report Settings"));
    resize(420, 420);

    auto* root = new QVBoxLayout(this);

    auto* textGroup = new QGroupBox(tr("Text Reports"), this);
    auto* textForm = new QFormLayout(textGroup);
    printerPageLengthSpin_ = new QSpinBox(textGroup);
    printerPageLengthSpin_->setObjectName(QStringLiteral("reportPrinterPageLengthSpin"));
    printerPageLengthSpin_->setRange(10, 200);
    printerPageLengthSpin_->setValue(std::clamp(settings_.printerPageLength, 10, 200));

    borderTypeCombo_ = new QComboBox(textGroup);
    borderTypeCombo_->setObjectName(QStringLiteral("reportBorderTypeCombo"));
    borderTypeCombo_->addItems({QStringLiteral("IBM"), QStringLiteral("ASCII"), QStringLiteral("None")});
    {
        const int idx = borderTypeCombo_->findText(QString::fromStdString(settings_.borderType));
        borderTypeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    textForm->addRow(tr("Printer page length:"), printerPageLengthSpin_);
    textForm->addRow(tr("Reports border type:"), borderTypeCombo_);
    root->addWidget(textGroup);

    auto* indGroup = new QGroupBox(tr("Min / Max Pressure Indicators"), this);
    auto* form = new QFormLayout(indGroup);

    minPressureCheck_ = new QCheckBox(tr("Min pressure"), indGroup);
    minPressureCheck_->setObjectName(QStringLiteral("reportMinPressureCheck"));
    minPressureCheck_->setChecked(settings_.showMinPressure);

    maxPressureCheck_ = new QCheckBox(tr("Max pressure"), indGroup);
    maxPressureCheck_->setObjectName(QStringLiteral("reportMaxPressureCheck"));
    maxPressureCheck_->setChecked(settings_.showMaxPressure);

    symbolSizeCombo_ = new QComboBox(indGroup);
    symbolSizeCombo_->setObjectName(QStringLiteral("reportSymbolSizeCombo"));
    for (int sz = 1; sz <= 10; ++sz) {
        symbolSizeCombo_->addItem(QString::number(sz), sz);
    }
    {
        const int szIdx = symbolSizeCombo_->findData(std::clamp(settings_.symbolSize, 1, 10));
        symbolSizeCombo_->setCurrentIndex(szIdx >= 0 ? szIdx : 5);
    }

    showBorderCheck_ = new QCheckBox(tr("Show Marker Border"), indGroup);
    showBorderCheck_->setObjectName(QStringLiteral("showBorderCheck"));
    showBorderCheck_->setChecked(settings_.showBorder);

    fillBackgroundCheck_ = new QCheckBox(tr("Fill Marker Background"), indGroup);
    fillBackgroundCheck_->setObjectName(QStringLiteral("fillBackgroundCheck"));
    fillBackgroundCheck_->setChecked(settings_.fillBackground);

    minColorButton_ = new QPushButton(indGroup);
    minColorButton_->setObjectName(QStringLiteral("minMarkerColorButton"));
    updateColorButton(minColorButton_, minColor_);
    connect(minColorButton_, &QPushButton::clicked,
            this, &ReportSettingsDialog::onPickMinColor);

    maxColorButton_ = new QPushButton(indGroup);
    maxColorButton_->setObjectName(QStringLiteral("maxMarkerColorButton"));
    updateColorButton(maxColorButton_, maxColor_);
    connect(maxColorButton_, &QPushButton::clicked,
            this, &ReportSettingsDialog::onPickMaxColor);

    bgColorButton_ = new QPushButton(indGroup);
    bgColorButton_->setObjectName(QStringLiteral("backgroundColorButton"));
    updateColorButton(bgColorButton_, bgColor_);
    connect(bgColorButton_, &QPushButton::clicked,
            this, &ReportSettingsDialog::onPickBackgroundColor);

    targetLayerEdit_ = new QLineEdit(QString::fromStdString(settings_.targetLayer), indGroup);
    targetLayerEdit_->setObjectName(QStringLiteral("targetLayerEdit"));

    offsetWorldSpin_ = new QDoubleSpinBox(indGroup);
    offsetWorldSpin_->setObjectName(QStringLiteral("offsetWorldSpin"));
    offsetWorldSpin_->setRange(0.0, 100.0);
    offsetWorldSpin_->setDecimals(3);
    offsetWorldSpin_->setSingleStep(0.1);
    offsetWorldSpin_->setSuffix(QStringLiteral(" %1").arg(lengthUnitLabel(units_.distance)));
    offsetWorldSpin_->setValue(irrigation::core::convertLength(
        settings_.offsetWorldM, irrigation::core::LengthUnit::Meter, units_.distance));

    form->addRow(minPressureCheck_, maxPressureCheck_);
    form->addRow(tr("Symbol size:"), symbolSizeCombo_);
    form->addRow(QString(), showBorderCheck_);
    form->addRow(QString(), fillBackgroundCheck_);
    form->addRow(tr("Min Pressure Color:"), minColorButton_);
    form->addRow(tr("Max Pressure Color:"), maxColorButton_);
    form->addRow(tr("Background Color:"), bgColorButton_);
    form->addRow(tr("Target Layer:"), targetLayerEdit_);
    form->addRow(tr("Marker Offset:"), offsetWorldSpin_);
    root->addWidget(indGroup);

    auto* footer = new QHBoxLayout();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ReportSettingsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto* restoreBtn = new QPushButton(tr("Restore Defaults"), this);
    restoreBtn->setObjectName(QStringLiteral("reportSettingsRestoreDefaultsButton"));
    auto* saveBtn = new QPushButton(tr("Save Defaults"), this);
    saveBtn->setObjectName(QStringLiteral("reportSettingsSaveDefaultsButton"));
    footer->addWidget(buttons);
    footer->addStretch();
    footer->addWidget(restoreBtn);
    footer->addWidget(saveBtn);
    root->addLayout(footer);

    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        s.beginGroup(QStringLiteral("ReportSettingsDefaults"));
        s.setValue(QStringLiteral("printerPageLength"), printerPageLengthSpin_->value());
        s.setValue(QStringLiteral("borderType"), borderTypeCombo_->currentText());
        s.setValue(QStringLiteral("showMinPressure"), minPressureCheck_->isChecked());
        s.setValue(QStringLiteral("showMaxPressure"), maxPressureCheck_->isChecked());
        s.setValue(QStringLiteral("symbolSize"), symbolSizeCombo_->currentData().toInt());
        s.setValue(QStringLiteral("showBorder"), showBorderCheck_->isChecked());
        s.setValue(QStringLiteral("fillBackground"), fillBackgroundCheck_->isChecked());
        s.endGroup();
    });
    connect(restoreBtn, &QPushButton::clicked, this, [this]() {
        QSettings s(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        s.beginGroup(QStringLiteral("ReportSettingsDefaults"));
        printerPageLengthSpin_->setValue(s.value(QStringLiteral("printerPageLength"), 58).toInt());
        const QString bt = s.value(QStringLiteral("borderType"), QStringLiteral("IBM")).toString();
        const int btIdx = borderTypeCombo_->findText(bt);
        borderTypeCombo_->setCurrentIndex(btIdx >= 0 ? btIdx : 0);
        minPressureCheck_->setChecked(s.value(QStringLiteral("showMinPressure"), true).toBool());
        maxPressureCheck_->setChecked(s.value(QStringLiteral("showMaxPressure"), true).toBool());
        const int sz = std::clamp(s.value(QStringLiteral("symbolSize"), 6).toInt(), 1, 10);
        const int szIdx = symbolSizeCombo_->findData(sz);
        symbolSizeCombo_->setCurrentIndex(szIdx >= 0 ? szIdx : 5);
        showBorderCheck_->setChecked(s.value(QStringLiteral("showBorder"), true).toBool());
        fillBackgroundCheck_->setChecked(s.value(QStringLiteral("fillBackground"), true).toBool());
        s.endGroup();
    });
}

irrigation::core::PressureLimitMarkerSettings ReportSettingsDialog::settings() const {
    return settings_;
}

void ReportSettingsDialog::updateColorButton(QPushButton* button, const QColor& color) {
    button->setText(color.name(QColor::HexArgb).toUpper());
    const int luminance = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    const QString textColor = luminance > 140 ? QStringLiteral("#111111")
                                              : QStringLiteral("#FFFFFF");
    button->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; padding: 4px 10px;")
            .arg(color.name(QColor::HexRgb), textColor));
}

void ReportSettingsDialog::onPickMinColor() {
    const QColor chosen = QColorDialog::getColor(
        minColor_, this, tr("Select Min Pressure Marker Color"));
    if (chosen.isValid()) {
        minColor_ = chosen;
        updateColorButton(minColorButton_, minColor_);
    }
}

void ReportSettingsDialog::onPickMaxColor() {
    const QColor chosen = QColorDialog::getColor(
        maxColor_, this, tr("Select Max Pressure Marker Color"));
    if (chosen.isValid()) {
        maxColor_ = chosen;
        updateColorButton(maxColorButton_, maxColor_);
    }
}

void ReportSettingsDialog::onPickBackgroundColor() {
    const QColor chosen = QColorDialog::getColor(
        bgColor_, this, tr("Select Marker Background Color"),
        QColorDialog::ShowAlphaChannel);
    if (chosen.isValid()) {
        bgColor_ = chosen;
        updateColorButton(bgColorButton_, bgColor_);
    }
}

void ReportSettingsDialog::onAcceptClicked() {
    settings_.printerPageLength = printerPageLengthSpin_->value();
    settings_.borderType = borderTypeCombo_->currentText().toStdString();
    settings_.showMinPressure = minPressureCheck_->isChecked();
    settings_.showMaxPressure = maxPressureCheck_->isChecked();
    settings_.symbolSize = std::clamp(symbolSizeCombo_->currentData().toInt(), 1, 10);
    settings_.showBorder = showBorderCheck_->isChecked();
    settings_.fillBackground = fillBackgroundCheck_->isChecked();
    settings_.minMarkerColor = toColorRgba(minColor_);
    settings_.maxMarkerColor = toColorRgba(maxColor_);
    settings_.backgroundColor = toColorRgba(bgColor_);
    settings_.targetLayer = targetLayerEdit_->text().trimmed().toStdString();
    settings_.offsetWorldM = irrigation::core::convertLength(
        offsetWorldSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
    accept();
}

// ============================================================================
// ReportViewerDialog
// ============================================================================

ReportViewerDialog::ReportViewerDialog(
    const irrigation::core::Project& project,
    const irrigation::core::HydraulicDesignReport& designReport,
    irrigation::core::HydraulicReportKind initialKind,
    const irrigation::core::IHydraulicReportGenerator* generator,
    QWidget* parent)
    : QDialog(parent),
      project_(project),
      designReport_(designReport),
      currentKind_(initialKind) {
    if (generator) {
        generator_ = generator;
    } else {
        ownedGenerator_ = irrigation::core::createHydraulicReportGenerator();
        generator_ = ownedGenerator_.get();
    }

    setObjectName(QStringLiteral("reportViewerDialog"));
    setWindowTitle(tr("Hydraulic Reports"));
    resize(900, 620);

    auto* root = new QVBoxLayout(this);

    // Embedded menu bar per MENUS_AND_COMMANDS.md Â§5
    menuBar_ = new QMenuBar(this);
    menuBar_->setObjectName(QStringLiteral("reportViewerMenuBar"));

    auto* fileMenu = menuBar_->addMenu(tr("&File"));
    auto* saveAction = fileMenu->addAction(tr("&Save..."));
    saveAction->setObjectName(QStringLiteral("reportFileSaveAction"));
    connect(saveAction, &QAction::triggered, this, &ReportViewerDialog::onSaveAsClicked);

    auto* printAction = fileMenu->addAction(tr("&Print..."));
    printAction->setObjectName(QStringLiteral("reportFilePrintAction"));
    connect(printAction, &QAction::triggered, this, &ReportViewerDialog::onPrintClicked);

    previewAction_ = fileMenu->addAction(tr("Pre&view"));
    previewAction_->setObjectName(QStringLiteral("reportFilePreviewAction"));
    previewAction_->setCheckable(true);
    previewAction_->setChecked(false);
    connect(previewAction_, &QAction::toggled, this, &ReportViewerDialog::onPreviewModeToggled);

    fileMenu->addSeparator();
    auto* exitAction = fileMenu->addAction(tr("E&xit"));
    exitAction->setObjectName(QStringLiteral("reportFileExitAction"));
    connect(exitAction, &QAction::triggered, this, &QDialog::reject);

    auto* editMenu = menuBar_->addMenu(tr("&Edit"));
    auto* jumpAction = editMenu->addAction(tr("&Jump..."));
    jumpAction->setObjectName(QStringLiteral("reportEditJumpAction"));
    connect(jumpAction, &QAction::triggered, this, &ReportViewerDialog::onJumpPageClicked);

    auto* copyAction = editMenu->addAction(tr("&Copy"));
    copyAction->setObjectName(QStringLiteral("reportEditCopyAction"));
    connect(copyAction, &QAction::triggered, this, &ReportViewerDialog::onCopyClicked);

    auto* fontAction = editMenu->addAction(tr("Set &Font..."));
    fontAction->setObjectName(QStringLiteral("reportEditSetFontAction"));
    connect(fontAction, &QAction::triggered, this, &ReportViewerDialog::onSetFontClicked);

    root->setMenuBar(menuBar_);

    auto* topRow = new QHBoxLayout();
    topRow->addWidget(new QLabel(tr("Report:"), this));

    kindCombo_ = new QComboBox(this);
    kindCombo_->setObjectName(QStringLiteral("reportKindCombo"));
    using irrigation::core::HydraulicReportKind;
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::DesignSummary),
                        static_cast<int>(HydraulicReportKind::DesignSummary));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::SystemDuty),
                        static_cast<int>(HydraulicReportKind::SystemDuty));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::ZoneFlow),
                        static_cast<int>(HydraulicReportKind::ZoneFlow));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::WaterRequirements),
                        static_cast<int>(HydraulicReportKind::WaterRequirements));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::ZoneDesignFull),
                        static_cast<int>(HydraulicReportKind::ZoneDesignFull));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::ZoneDesignPipe),
                        static_cast<int>(HydraulicReportKind::ZoneDesignPipe));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::MainlineDesignFull),
                        static_cast<int>(HydraulicReportKind::MainlineDesignFull));
    kindCombo_->addItem(reportKindTitle(HydraulicReportKind::MainlineDesignPipe),
                        static_cast<int>(HydraulicReportKind::MainlineDesignPipe));
    const int initialIdx = kindCombo_->findData(static_cast<int>(initialKind));
    kindCombo_->setCurrentIndex(initialIdx >= 0 ? initialIdx : 0);
    connect(kindCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ReportViewerDialog::onKindComboChanged);
    topRow->addWidget(kindCombo_);
    topRow->addStretch();
    root->addLayout(topRow);

    reportBrowser_ = new QTextBrowser(this);
    reportBrowser_->setObjectName(QStringLiteral("reportBrowser"));
    reportBrowser_->setOpenExternalLinks(false);
    if (auto* vbar = reportBrowser_->verticalScrollBar()) {
        connect(vbar, &QScrollBar::valueChanged, this, [this](int /*value*/) {
            updateFooterStatus();
        });
    }
    root->addWidget(reportBrowser_, 1);

    auto* buttonRow = new QHBoxLayout();
    printButton_ = new QPushButton(tr("Print"), this);
    printButton_->setObjectName(QStringLiteral("reportPrintButton"));
    printButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::ReportPrint));
    connect(printButton_, &QPushButton::clicked, this, &ReportViewerDialog::onPrintClicked);

    previewButton_ = new QPushButton(tr("Preview"), this);
    previewButton_->setObjectName(QStringLiteral("reportPreviewButton"));
    connect(previewButton_, &QPushButton::clicked, this, &ReportViewerDialog::onPreviewClicked);

    copyButton_ = new QPushButton(tr("Copy"), this);
    copyButton_->setObjectName(QStringLiteral("reportCopyButton"));
    copyButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::Copy));
    connect(copyButton_, &QPushButton::clicked, this, &ReportViewerDialog::onCopyClicked);

    saveAsButton_ = new QPushButton(tr("Save As..."), this);
    saveAsButton_->setObjectName(QStringLiteral("reportSaveAsButton"));
    saveAsButton_->setIcon(
        irrigation::ui::style::loadIcon(irrigation::ui::style::IconId::ReportExport));
    connect(saveAsButton_, &QPushButton::clicked, this, &ReportViewerDialog::onSaveAsClicked);

    buttonRow->addWidget(printButton_);
    buttonRow->addWidget(previewButton_);
    buttonRow->addWidget(copyButton_);
    buttonRow->addWidget(saveAsButton_);
    buttonRow->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttonRow->addWidget(buttons);
    root->addLayout(buttonRow);

    // Permanent 3-panel status bar: Last Page | Record Count | Current Page.
    auto* statusBar = new QStatusBar(this);
    statusBar->setObjectName(QStringLiteral("reportStatusBar"));
    statusBar->setSizeGripEnabled(false);
    lastPageStatusLabel_ = new QLabel(tr("Last Page: 1"), statusBar);
    lastPageStatusLabel_->setObjectName(QStringLiteral("reportLastPageLabel"));
    recordsStatusLabel_ = new QLabel(tr("Record Count: 0"), statusBar);
    recordsStatusLabel_->setObjectName(QStringLiteral("reportRecordsStatusLabel"));
    pageStatusLabel_ = new QLabel(tr("Current Page: 1"), statusBar);
    pageStatusLabel_->setObjectName(QStringLiteral("reportPageStatusLabel"));
    for (auto* l : {lastPageStatusLabel_, recordsStatusLabel_, pageStatusLabel_}) {
        l->setFrameShape(QFrame::StyledPanel);
        l->setMinimumWidth(120);
        statusBar->addPermanentWidget(l, 1);
    }
    root->addWidget(statusBar);

    rebuildReport();
}

void ReportViewerDialog::setReportKind(irrigation::core::HydraulicReportKind kind) {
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

irrigation::core::HydraulicReportKind ReportViewerDialog::reportKind() const {
    return currentKind_;
}

bool ReportViewerDialog::exportToFile(
    irrigation::core::ReportExportFormat format,
    const QString& filePath) const {
    if (!generator_) {
        lastError_ = tr("Report generator is unavailable.");
        return false;
    }
    if (filePath.trimmed().isEmpty()) {
        lastError_ = tr("No output file path specified.");
        return false;
    }
    const auto status = generator_->exportReportToFile(
        currentReport_, format, toFileSystemPath(filePath));
    if (!status.ok()) {
        lastError_ = status.message.empty()
                         ? tr("Failed to export report.")
                         : QString::fromStdString(status.message);
        return false;
    }
    lastError_.clear();
    return true;
}

QString ReportViewerDialog::currentHtml() const {
    return currentHtml_;
}

QString ReportViewerDialog::currentPlainText() const {
    return currentPlainText_;
}

const irrigation::core::GeneratedReport& ReportViewerDialog::currentReport() const {
    return currentReport_;
}

QString ReportViewerDialog::lastError() const {
    return lastError_;
}

void ReportViewerDialog::rebuildReport() {
    if (!generator_) {
        currentReport_ = {};
        currentHtml_.clear();
        currentPlainText_.clear();
        if (reportBrowser_) {
            reportBrowser_->clear();
        }
        return;
    }
    currentReport_ = generator_->generateReport(currentKind_, project_, designReport_);
    currentHtml_ = QString::fromStdString(
        generator_->formatReport(currentReport_, irrigation::core::ReportExportFormat::Html));
    currentPlainText_ = QString::fromStdString(
        generator_->formatReport(currentReport_, irrigation::core::ReportExportFormat::Txt));

    if (reportBrowser_) {
        reportBrowser_->setHtml(currentHtml_);
    }
    currentPage_ = 1;
    updateFooterStatus();
    setWindowTitle(tr("Hydraulic Reports - %1").arg(reportKindTitle(currentKind_)));
}

int ReportViewerDialog::totalRecordCount() const {
    int count = 0;
    for (const auto& section : currentReport_.sections) {
        count += static_cast<int>(section.rows.size());
    }
    return count;
}

int ReportViewerDialog::totalPageCount() const {
    if (!reportBrowser_ || !reportBrowser_->document()) {
        return 1;
    }
    return std::max(1, reportBrowser_->document()->pageCount());
}

void ReportViewerDialog::updateFooterStatus() {
    const int pages = totalPageCount();
    int page = currentPage_;
    if (reportBrowser_ && reportBrowser_->verticalScrollBar()) {
        const auto* vbar = reportBrowser_->verticalScrollBar();
        if (vbar->maximum() > 0 && pages > 1) {
            const double frac = static_cast<double>(vbar->value()) /
                                static_cast<double>(vbar->maximum());
            page = 1 + static_cast<int>(std::round(frac * static_cast<double>(pages - 1)));
        } else {
            page = 1;
        }
    }
    currentPage_ = std::clamp(page, 1, pages);
    if (pageStatusLabel_) {
        pageStatusLabel_->setText(tr("Current Page: %1").arg(currentPage_));
    }
    if (lastPageStatusLabel_) {
        lastPageStatusLabel_->setText(tr("Last Page: %1").arg(pages));
    }
    if (recordsStatusLabel_) {
        recordsStatusLabel_->setText(tr("Record Count: %1").arg(totalRecordCount()));
    }
}

void ReportViewerDialog::onPreviewModeToggled(bool checked) {
    if (!reportBrowser_) {
        return;
    }
    if (checked) {
        reportBrowser_->setLineWrapMode(QTextEdit::FixedColumnWidth);
        reportBrowser_->setLineWrapColumnOrWidth(96);
        reportBrowser_->zoomOut(1);
    } else {
        reportBrowser_->setLineWrapMode(QTextEdit::WidgetWidth);
        reportBrowser_->zoomIn(1);
    }
    updateFooterStatus();
}

void ReportViewerDialog::onJumpPageClicked() {
    const int pages = totalPageCount();
    bool ok = false;
    const int target = QInputDialog::getInt(
        this,
        tr("Jump to Page"),
        tr("Page number (1 - %1):").arg(pages),
        currentPage_,
        1,
        pages,
        1,
        &ok);
    if (!ok) {
        return;
    }
    currentPage_ = target;
    if (reportBrowser_ && reportBrowser_->verticalScrollBar() && pages > 1) {
        auto* vbar = reportBrowser_->verticalScrollBar();
        const double frac = static_cast<double>(target - 1) / static_cast<double>(pages - 1);
        vbar->setValue(static_cast<int>(std::round(frac * static_cast<double>(vbar->maximum()))));
    }
    updateFooterStatus();
}

void ReportViewerDialog::onSetFontClicked() {
    if (!reportBrowser_) {
        return;
    }
    bool ok = false;
    const QFont initial = reportBrowser_->font().family().isEmpty()
                              ? QFontDatabase::systemFont(QFontDatabase::FixedFont)
                              : reportBrowser_->font();
    const QFont chosen = QFontDialog::getFont(
        &ok,
        initial,
        this,
        tr("Select Report Font"),
        QFontDialog::MonospacedFonts);
    if (ok) {
        reportBrowser_->setFont(chosen);
        updateFooterStatus();
    }
}

irrigation::core::ReportExportFormat ReportViewerDialog::formatFromFileName(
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

void ReportViewerDialog::onKindComboChanged(int index) {
    if (index < 0 || !kindCombo_) {
        return;
    }
    currentKind_ = static_cast<irrigation::core::HydraulicReportKind>(
        kindCombo_->itemData(index).toInt());
    rebuildReport();
}

void ReportViewerDialog::onPrintClicked() {
    if (!reportBrowser_) {
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, this);
    dialog.setWindowTitle(tr("Print Report"));
    if (dialog.exec() == QDialog::Accepted) {
        reportBrowser_->document()->print(&printer);
    }
}

void ReportViewerDialog::onPreviewClicked() {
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

void ReportViewerDialog::onCopyClicked() {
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

void ReportViewerDialog::onSaveAsClicked() {
    const QString filter = tr(
        "HTML Files (*.htm *.html);;"
        "Rich Text Files (*.rtf);;"
        "Text Files (*.txt);;"
        "CSV Files (*.csv);;"
        "TSV Files (*.tsv);;"
        "XML Files (*.xml)");
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Save Report As"),
        reportKindTitle(currentKind_) + QStringLiteral(".htm"),
        filter);
    if (filePath.isEmpty()) {
        return;
    }
    const auto format = formatFromFileName(filePath);
    if (!exportToFile(format, filePath)) {
        QMessageBox::warning(this, tr("Export Report Error"), lastError_);
    }
}

}  // namespace irrigation::ui
