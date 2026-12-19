// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "curve_fit_panel.hpp"
#include "number_locale.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <QAbstractItemView>
#include <QColor>
#include <QComboBox>
#include <QFont>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMetaType>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QRectF>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

namespace irrigation::ui {

namespace {

using irrigation::core::CurveFitKind;
using irrigation::core::DataPoint;
using irrigation::core::ErrorCode;
using irrigation::core::FlowUnit;
using irrigation::core::LengthUnit;
using irrigation::core::PressureUnit;
using irrigation::core::UnitPreset;
using irrigation::ui::style::ThemeMode;

constexpr int kDefaultDataRows = 10;
constexpr int kCurveSampleCount = 80;

double evaluateCurveSi(const irrigation::core::CurveFitResult& result, double xSi) {
    switch (result.kind) {
        case CurveFitKind::OutletFlow:
        case CurveFitKind::OutletRadius:
        case CurveFitKind::ValveHeadlossPower:
            if (xSi <= 0.0) {
                return 0.0;
            }
            return result.coeffA * std::pow(xSi, result.coeffB);
        case CurveFitKind::ValveHeadlossWithIntercept:
            if (xSi <= 0.0) {
                return result.coeffC;
            }
            return result.coeffA * std::pow(xSi, result.coeffB) + result.coeffC;
        case CurveFitKind::PumpHeadFlow:
            return result.coeffA * xSi * xSi + result.coeffB * xSi + result.coeffC;
    }
    return 0.0;
}

QString formatCoeffValue(double v, int sigDigits = 6) {
    return numberLocale().toString(v, 'g', sigDigits);
}

QString formatTick(double v) {
    const double av = std::abs(v);
    if (av == 0.0) {
        return QStringLiteral("0");
    }
    if (av >= 1000.0 || av < 0.01) {
        return numberLocale().toString(v, 'g', 3);
    }
    if (av >= 10.0) {
        return formatNumber(v, 1);
    }
    return formatNumber(v, 2);
}

void computeNiceRange(double minVal, double maxVal, double& outMin, double& outMax) {
    if (!std::isfinite(minVal) || !std::isfinite(maxVal)) {
        outMin = 0.0;
        outMax = 1.0;
        return;
    }
    if (maxVal <= minVal) {
        const double pad = std::max(1.0, std::abs(minVal) * 0.15);
        outMin = std::min(0.0, minVal - pad);
        outMax = maxVal + pad;
        return;
    }
    const double span = maxVal - minVal;
    const double pad = span * 0.08;
    outMin = (minVal >= 0.0 && minVal - pad < 0.0) ? 0.0 : (minVal - pad);
    outMax = maxVal + pad;
}

void populateFlowUnits(QComboBox* combo, FlowUnit defaultUnit) {
    QSignalBlocker blocker(combo);
    combo->clear();
    const std::pair<FlowUnit, const char*> kFlowUnits[] = {
        {FlowUnit::LitersPerSecond, "L/s"},
        {FlowUnit::LitersPerMinute, "L/min"},
        {FlowUnit::LitersPerHour, "L/h"},
        {FlowUnit::CubicMetersPerHour, "m\u00B3/h"},
        {FlowUnit::UsGpm, "US gpm"},
        {FlowUnit::UsGph, "US gph"},
        {FlowUnit::ImperialGpm, "Imp gpm"},
        {FlowUnit::ImperialGph, "Imp gph"},
    };
    for (const auto& [unit, label] : kFlowUnits) {
        combo->addItem(QString::fromUtf8(label), static_cast<int>(unit));
    }
    const int idx = combo->findData(static_cast<int>(defaultUnit));
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void populateRadiusUnits(QComboBox* combo, LengthUnit defaultUnit) {
    QSignalBlocker blocker(combo);
    combo->clear();
    const std::pair<LengthUnit, const char*> kRadiusUnits[] = {
        {LengthUnit::Meter, "m"},
        {LengthUnit::Millimeter, "mm"},
        {LengthUnit::Foot, "ft"},
        {LengthUnit::Inch, "in"},
    };
    for (const auto& [unit, label] : kRadiusUnits) {
        combo->addItem(QString::fromUtf8(label), static_cast<int>(unit));
    }
    const int idx = combo->findData(static_cast<int>(defaultUnit));
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void populatePressureUnits(QComboBox* combo, PressureUnit defaultUnit) {
    QSignalBlocker blocker(combo);
    combo->clear();
    const std::pair<PressureUnit, const char*> kPressureUnits[] = {
        {PressureUnit::MeterHead, "m"},
        {PressureUnit::FootHead, "ft"},
        {PressureUnit::KPa, "kPa"},
        {PressureUnit::KgPerCm2, "kg/cm\u00B2"},
        {PressureUnit::Psi, "psi"},
        {PressureUnit::Atm, "atm"},
        {PressureUnit::Bar, "bar"},
    };
    for (const auto& [unit, label] : kPressureUnits) {
        combo->addItem(QString::fromUtf8(label), static_cast<int>(unit));
    }
    const int idx = combo->findData(static_cast<int>(defaultUnit));
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void setReadOnlyCell(QTableWidget* table,
                     int row,
                     int col,
                     const QString& text,
                     Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter,
                     const std::optional<QColor>& fgColor = std::nullopt,
                     bool bold = false) {
    auto* item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    item->setTextAlignment(align);
    if (fgColor.has_value()) {
        item->setForeground(*fgColor);
    }
    if (bold) {
        QFont f = item->font();
        f.setBold(true);
        item->setFont(f);
    }
    table->setItem(row, col, item);
}

}  // namespace

// ---------- CurveFitPlotWidget ----------

CurveFitPlotWidget::CurveFitPlotWidget(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("curveFitPlotWidget"));
    setMinimumSize(240, 165);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    themeMode_ = irrigation::ui::style::currentTheme();
}

void CurveFitPlotWidget::setPlotData(const std::vector<std::pair<double, double>>& rawPoints,
                                     const std::vector<std::pair<double, double>>& curvePoints,
                                     const QString& xAxisLabel,
                                     const QString& yAxisLabel) {
    rawPoints_ = rawPoints;
    curvePoints_ = curvePoints;
    xAxisLabel_ = xAxisLabel;
    yAxisLabel_ = yAxisLabel;
    update();
}

void CurveFitPlotWidget::clearPlot() {
    rawPoints_.clear();
    curvePoints_.clear();
    update();
}

void CurveFitPlotWidget::setThemeMode(ThemeMode mode) {
    themeMode_ = mode;
    update();
}

void CurveFitPlotWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = (themeMode_ == ThemeMode::Dark);
    const QColor bgColor = dark ? QColor(0x1E, 0x24, 0x2C) : QColor(0xFF, 0xFF, 0xFF);
    const QColor plotBgColor = dark ? QColor(0x25, 0x2C, 0x36) : QColor(0xFA, 0xFC, 0xFF);
    const QColor borderColor = dark ? QColor(0x47, 0x55, 0x69) : QColor(0xCB, 0xD5, 0xE1);
    const QColor gridColor = dark ? QColor(0x3B, 0x47, 0x58) : QColor(0xCB, 0xD5, 0xE1);
    const QColor textColor = dark ? QColor(0xE2, 0xE8, 0xF0) : QColor(0x1E, 0x29, 0x3B);
    const QColor mutedColor = dark ? QColor(0x94, 0xA3, 0xB8) : QColor(0x64, 0x74, 0x8B);
    const QColor markerColor = dark ? QColor(0xF8, 0xFA, 0xFC) : QColor(0x00, 0x00, 0x00);
    const QColor curveColor = dark ? QColor(0xEF, 0x44, 0x44) : QColor(0xDC, 0x26, 0x26);

    p.fillRect(rect(), bgColor);
    p.setPen(QPen(borderColor, 1.0));
    p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));

    constexpr double kMarginLeft = 52.0;
    constexpr double kMarginRight = 14.0;
    constexpr double kMarginTop = 12.0;
    constexpr double kMarginBottom = 36.0;

    const QRectF plotRect(kMarginLeft,
                          kMarginTop,
                          std::max(40.0, width() - kMarginLeft - kMarginRight),
                          std::max(40.0, height() - kMarginTop - kMarginBottom));

    p.fillRect(plotRect, plotBgColor);

    QFont axisFont = p.font();
    axisFont.setPointSizeF(std::max(7.5, axisFont.pointSizeF() - 1.0));
    p.setFont(axisFont);

    if (rawPoints_.empty() && curvePoints_.empty()) {
        p.setPen(QPen(borderColor, 1.0));
        p.drawRect(plotRect);
        p.setPen(mutedColor);
        p.drawText(plotRect, Qt::AlignCenter, tr("Enter points and click Fit Curve"));
    } else {
        double minX = std::numeric_limits<double>::infinity();
        double maxX = -std::numeric_limits<double>::infinity();
        double minY = std::numeric_limits<double>::infinity();
        double maxY = -std::numeric_limits<double>::infinity();

        auto includePts = [&](const std::vector<std::pair<double, double>>& pts) {
            for (const auto& [x, y] : pts) {
                if (!std::isfinite(x) || !std::isfinite(y)) {
                    continue;
                }
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        };
        includePts(rawPoints_);
        includePts(curvePoints_);

        double x0 = 0.0;
        double x1 = 1.0;
        double y0 = 0.0;
        double y1 = 1.0;
        computeNiceRange(minX, maxX, x0, x1);
        computeNiceRange(minY, maxY, y0, y1);

        auto toScreen = [&](double x, double y) -> QPointF {
            const double tx = (x - x0) / std::max(1e-12, x1 - x0);
            const double ty = (y - y0) / std::max(1e-12, y1 - y0);
            return QPointF(plotRect.left() + tx * plotRect.width(),
                           plotRect.bottom() - ty * plotRect.height());
        };

        // Dashed gridlines & tick labels
        constexpr int kTicks = 4;
        QPen gridPen(gridColor, 1.0, Qt::DashLine);
        for (int i = 0; i <= kTicks; ++i) {
            const double frac = static_cast<double>(i) / kTicks;
            const double xv = x0 + frac * (x1 - x0);
            const double sx = plotRect.left() + frac * plotRect.width();
            const double yv = y0 + frac * (y1 - y0);
            const double sy = plotRect.bottom() - frac * plotRect.height();

            if (i > 0 && i < kTicks) {
                p.setPen(gridPen);
                p.drawLine(QPointF(sx, plotRect.top()), QPointF(sx, plotRect.bottom()));
                p.drawLine(QPointF(plotRect.left(), sy), QPointF(plotRect.right(), sy));
            }

            p.setPen(textColor);
            p.drawText(QRectF(sx - 24.0, plotRect.bottom() + 2.0, 48.0, 14.0),
                       Qt::AlignHCenter | Qt::AlignTop, formatTick(xv));
            p.drawText(QRectF(plotRect.left() - 36.0, sy - 7.0, 32.0, 14.0),
                       Qt::AlignRight | Qt::AlignVCenter, formatTick(yv));
        }

        // Plot border
        p.setPen(QPen(textColor, 1.0));
        p.drawRect(plotRect);

        // Clip curves/markers to plot rectangle
        p.save();
        p.setClipRect(plotRect.adjusted(-1.0, -1.0, 1.0, 1.0));

        // Solid red fitted curve
        if (curvePoints_.size() >= 2) {
            QPainterPath path;
            bool started = false;
            for (const auto& [x, y] : curvePoints_) {
                if (!std::isfinite(x) || !std::isfinite(y)) {
                    started = false;
                    continue;
                }
                const QPointF pt = toScreen(x, y);
                if (!started) {
                    path.moveTo(pt);
                    started = true;
                } else {
                    path.lineTo(pt);
                }
            }
            p.setPen(QPen(curveColor, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }

        // Black 'x' empirical data markers
        p.setPen(QPen(markerColor, 1.6, Qt::SolidLine, Qt::RoundCap));
        constexpr double kHalf = 3.5;
        for (const auto& [x, y] : rawPoints_) {
            if (!std::isfinite(x) || !std::isfinite(y)) {
                continue;
            }
            const QPointF pt = toScreen(x, y);
            p.drawLine(QPointF(pt.x() - kHalf, pt.y() - kHalf),
                       QPointF(pt.x() + kHalf, pt.y() + kHalf));
            p.drawLine(QPointF(pt.x() - kHalf, pt.y() + kHalf),
                       QPointF(pt.x() + kHalf, pt.y() - kHalf));
        }

        p.restore();
    }

    // Axis titles
    QFont labelFont = p.font();
    labelFont.setBold(true);
    p.setFont(labelFont);
    p.setPen(textColor);
    if (!xAxisLabel_.isEmpty()) {
        p.drawText(QRectF(plotRect.left(), height() - 18.0, plotRect.width(), 16.0),
                   Qt::AlignCenter, xAxisLabel_);
    }
    if (!yAxisLabel_.isEmpty()) {
        p.save();
        p.translate(12.0, plotRect.center().y());
        p.rotate(-90.0);
        p.drawText(QRectF(-plotRect.height() / 2.0, -7.0, plotRect.height(), 15.0),
                   Qt::AlignCenter, yAxisLabel_);
        p.restore();
    }
}

// ---------- CurveFitPanel ----------

CurveFitPanel::CurveFitPanel(std::unique_ptr<irrigation::core::ICurveFitter> fitter,
                             QWidget* parent)
    : QWidget(parent),
      fitter_(fitter ? std::move(fitter) : irrigation::core::createCurveFitter()),
      themeMode_(irrigation::ui::style::currentTheme()) {
    qRegisterMetaType<irrigation::core::ErrorCode>("irrigation::core::ErrorCode");
    qRegisterMetaType<irrigation::core::CurveFitResult>("irrigation::core::CurveFitResult");

    setObjectName(QStringLiteral("curveFitPanel"));
    setMinimumWidth(290);

    buildUi();
    populateUnitCombosForModel();
    updateModelMetadata();
    updateThemeStyles();
    clearCalculatedDisplay();
}

void CurveFitPanel::buildUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    // 1. Regression target dropdown (6 models per GUI_LAYOUT_AND_TOOLBARS.md §3.4)
    modelCombo_ = new QComboBox(this);
    modelCombo_->setObjectName(QStringLiteral("curveFitModelCombo"));
    modelCombo_->addItem(tr("Pump head from flow"),
                         static_cast<int>(CurveFitModel::PumpHead));
    modelCombo_->addItem(tr("Outlet flow from pressure"),
                         static_cast<int>(CurveFitModel::OutletFlow));
    modelCombo_->addItem(tr("Outlet wetted radius from pressure"),
                         static_cast<int>(CurveFitModel::OutletRadius));
    modelCombo_->addItem(tr("Valve pressure loss from flow"),
                         static_cast<int>(CurveFitModel::ValveLoss));
    modelCombo_->addItem(tr("Valve pressure loss from flow, with intercept"),
                         static_cast<int>(CurveFitModel::ValveLossWithIntercept));
    modelCombo_->addItem(tr("Miscellaneous pressure loss from flow"),
                         static_cast<int>(CurveFitModel::MiscLoss));
    mainLayout->addWidget(modelCombo_);

    // 2. Large-font Equation group box
    equationGroup_ = new QGroupBox(tr("Equation"), this);
    equationGroup_->setObjectName(QStringLiteral("curveFitEquationGroup"));
    auto* eqLayout = new QVBoxLayout(equationGroup_);
    eqLayout->setContentsMargins(8, 4, 8, 6);
    equationLabel_ = new QLabel(equationGroup_);
    equationLabel_->setObjectName(QStringLiteral("curveFitEquationLabel"));
    equationLabel_->setAlignment(Qt::AlignCenter);
    QFont eqFont = equationLabel_->font();
    eqFont.setPointSizeF(std::max(12.0, eqFont.pointSizeF() + 4.0));
    eqFont.setBold(true);
    equationLabel_->setFont(eqFont);
    eqLayout->addWidget(equationLabel_);
    mainLayout->addWidget(equationGroup_);

    // 3. Side-by-side unit dropdowns
    auto* unitRow = new QHBoxLayout();
    unitRow->setSpacing(6);

    varUnitLabel_ = new QLabel(tr("Flow:"), this);
    varUnitCombo_ = new QComboBox(this);
    varUnitCombo_->setObjectName(QStringLiteral("curveFitVarUnitCombo"));

    pressureUnitLabel_ = new QLabel(tr("Pressure:"), this);
    pressureUnitCombo_ = new QComboBox(this);
    pressureUnitCombo_->setObjectName(QStringLiteral("curveFitPressureUnitCombo"));

    unitRow->addWidget(varUnitLabel_);
    unitRow->addWidget(varUnitCombo_, 1);
    unitRow->addWidget(pressureUnitLabel_);
    unitRow->addWidget(pressureUnitCombo_, 1);
    mainLayout->addLayout(unitRow);

    // 4. 3-column empirical data entry grid (# | Var1 | Var2), 10+ editable rows
    dataTable_ = new QTableWidget(0, 3, this);
    dataTable_->setObjectName(QStringLiteral("curveFitDataTable"));
    dataTable_->verticalHeader()->setVisible(false);
    dataTable_->verticalHeader()->setDefaultSectionSize(21);
    dataTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    dataTable_->setColumnWidth(0, 30);
    dataTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    dataTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    dataTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    dataTable_->setAlternatingRowColors(true);
    dataTable_->setMinimumHeight(140);
    dataTable_->setMaximumHeight(230);
    ensureMinRows(kDefaultDataRows);
    mainLayout->addWidget(dataTable_);

    // 5. Full-width [Fit Curve] button
    fitButton_ = new QPushButton(tr("Fit Curve"), this);
    fitButton_->setObjectName(QStringLiteral("curveFitRunButton"));
    fitButton_->setProperty("primary", true);
    mainLayout->addWidget(fitButton_);

    // Compact status / warning line
    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("curveFitStatusLabel"));
    statusLabel_->setProperty("role", QStringLiteral("muted"));
    statusLabel_->setWordWrap(true);
    mainLayout->addWidget(statusLabel_);

    // 6. Side-by-side strip: Calculated | [ => ] | Current
    auto* compareRow = new QHBoxLayout();
    compareRow->setSpacing(4);

    auto* calcCol = new QVBoxLayout();
    calcCol->setSpacing(2);
    auto* calcLabel = new QLabel(tr("Calculated:"), this);
    QFont smallBold = calcLabel->font();
    smallBold.setBold(true);
    calcLabel->setFont(smallBold);
    calculatedTable_ = new QTableWidget(4, 2, this);
    calculatedTable_->setObjectName(QStringLiteral("curveFitCalculatedTable"));
    calculatedTable_->horizontalHeader()->setVisible(false);
    calculatedTable_->verticalHeader()->setVisible(false);
    calculatedTable_->verticalHeader()->setDefaultSectionSize(20);
    calculatedTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    calculatedTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    calculatedTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    calculatedTable_->setSelectionMode(QAbstractItemView::NoSelection);
    calculatedTable_->setFixedHeight(84);
    calcCol->addWidget(calcLabel);
    calcCol->addWidget(calculatedTable_);

    auto* transferCol = new QVBoxLayout();
    transferCol->addSpacing(18);
    transferButton_ = new QPushButton(QStringLiteral("=>"), this);
    transferButton_->setObjectName(QStringLiteral("curveFitTransferButton"));
    transferButton_->setToolTip(
        tr("Apply calculated coefficients to selected catalog item"));
    transferButton_->setFixedSize(36, 30);
    transferButton_->setEnabled(false);
    transferButton_->setStyleSheet(
        QStringLiteral("QPushButton {"
                       "  background-color: #16A34A;"
                       "  color: #FFFFFF;"
                       "  font-weight: bold;"
                       "  border: 1px solid #15803D;"
                       "  border-radius: 4px;"
                       "}"
                       "QPushButton:hover { background-color: #15803D; }"
                       "QPushButton:disabled {"
                       "  background-color: #94A3B8;"
                       "  border-color: #94A3B8;"
                       "  color: #E2E8F0;"
                       "}"));
    transferCol->addWidget(transferButton_);
    transferCol->addStretch(1);

    auto* curCol = new QVBoxLayout();
    curCol->setSpacing(2);
    auto* curLabel = new QLabel(tr("Current:"), this);
    curLabel->setFont(smallBold);
    currentTable_ = new QTableWidget(4, 2, this);
    currentTable_->setObjectName(QStringLiteral("curveFitCurrentTable"));
    currentTable_->horizontalHeader()->setVisible(false);
    currentTable_->verticalHeader()->setVisible(false);
    currentTable_->verticalHeader()->setDefaultSectionSize(20);
    currentTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    currentTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    currentTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    currentTable_->setSelectionMode(QAbstractItemView::NoSelection);
    currentTable_->setFixedHeight(84);
    curCol->addWidget(curLabel);
    curCol->addWidget(currentTable_);

    compareRow->addLayout(calcCol, 1);
    compareRow->addLayout(transferCol, 0);
    compareRow->addLayout(curCol, 1);
    mainLayout->addLayout(compareRow);

    // 7. Embedded 2D plot
    plotWidget_ = new CurveFitPlotWidget(this);
    mainLayout->addWidget(plotWidget_, 1);

    // Connections
    connect(modelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CurveFitPanel::onModelChanged);
    connect(varUnitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CurveFitPanel::onUnitChanged);
    connect(pressureUnitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CurveFitPanel::onUnitChanged);
    connect(fitButton_, &QPushButton::clicked, this, &CurveFitPanel::onFitClicked);
    connect(transferButton_, &QPushButton::clicked, this, &CurveFitPanel::onTransferClicked);
    connect(dataTable_, &QTableWidget::itemChanged, this, &CurveFitPanel::onDataItemChanged);
}

void CurveFitPanel::setCurveFitter(std::unique_ptr<irrigation::core::ICurveFitter> fitter) {
    fitter_ = fitter ? std::move(fitter) : irrigation::core::createCurveFitter();
}

void CurveFitPanel::setModel(CurveFitModel model) {
    const int idx = modelCombo_->findData(static_cast<int>(model));
    if (idx < 0) {
        return;
    }
    if (modelCombo_->currentIndex() == idx) {
        return;
    }
    {
        QSignalBlocker blocker(modelCombo_);
        modelCombo_->setCurrentIndex(idx);
    }
    populateUnitCombosForModel();
    updateModelMetadata();
    clearCalculatedDisplay();
    clearError();
}

void CurveFitPanel::setCurveKind(CurveFitKind kind) {
    switch (kind) {
        case CurveFitKind::OutletFlow:
            setModel(CurveFitModel::OutletFlow);
            break;
        case CurveFitKind::OutletRadius:
            setModel(CurveFitModel::OutletRadius);
            break;
        case CurveFitKind::ValveHeadlossPower:
            setModel(CurveFitModel::ValveLoss);
            break;
        case CurveFitKind::ValveHeadlossWithIntercept:
            if (currentModel() != CurveFitModel::MiscLoss) {
                setModel(CurveFitModel::ValveLossWithIntercept);
            }
            break;
        case CurveFitKind::PumpHeadFlow:
            setModel(CurveFitModel::PumpHead);
            break;
    }
}

CurveFitPanel::CurveFitModel CurveFitPanel::currentModel() const {
    const QVariant d = modelCombo_->currentData();
    return d.isValid() ? static_cast<CurveFitModel>(d.toInt()) : CurveFitModel::OutletFlow;
}

CurveFitKind CurveFitPanel::currentCurveKind() const {
    return modelToKind(currentModel());
}

CurveFitKind CurveFitPanel::modelToKind(CurveFitModel model) const {
    switch (model) {
        case CurveFitModel::OutletFlow:
            return CurveFitKind::OutletFlow;
        case CurveFitModel::OutletRadius:
            return CurveFitKind::OutletRadius;
        case CurveFitModel::ValveLoss:
            return CurveFitKind::ValveHeadlossPower;
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
            return CurveFitKind::ValveHeadlossWithIntercept;
        case CurveFitModel::PumpHead:
            return CurveFitKind::PumpHeadFlow;
    }
    return CurveFitKind::OutletFlow;
}

bool CurveFitPanel::modelUsesRadiusY() const {
    return currentModel() == CurveFitModel::OutletRadius;
}

bool CurveFitPanel::modelUsesPressureX() const {
    const CurveFitModel m = currentModel();
    return m == CurveFitModel::OutletFlow || m == CurveFitModel::OutletRadius;
}

void CurveFitPanel::populateUnitCombosForModel() {
    const bool isUs = (unitPreset_ == UnitPreset::US);
    if (modelUsesRadiusY()) {
        varUnitLabel_->setText(tr("Radius:"));
        populateRadiusUnits(varUnitCombo_, isUs ? LengthUnit::Foot : LengthUnit::Meter);
    } else {
        varUnitLabel_->setText(tr("Flow:"));
        const FlowUnit defaultFlow =
            isUs ? FlowUnit::UsGpm
                 : (currentModel() == CurveFitModel::OutletFlow
                        ? FlowUnit::LitersPerHour
                        : FlowUnit::CubicMetersPerHour);
        populateFlowUnits(varUnitCombo_, defaultFlow);
    }
    pressureUnitLabel_->setText(tr("Pressure:"));
    populatePressureUnits(pressureUnitCombo_,
                          isUs ? PressureUnit::Psi : PressureUnit::MeterHead);
}

QString CurveFitPanel::xAxisTitleWithUnit() const {
    const QString varUnit = varUnitCombo_->currentText();
    const QString pUnit = pressureUnitCombo_->currentText();
    if (modelUsesPressureX()) {
        return tr("Pressure (%1)").arg(pUnit);
    }
    return tr("Flow (%1)").arg(varUnit);
}

QString CurveFitPanel::yAxisTitleWithUnit() const {
    const QString varUnit = varUnitCombo_->currentText();
    const QString pUnit = pressureUnitCombo_->currentText();
    switch (currentModel()) {
        case CurveFitModel::OutletFlow:
            return tr("Flow (%1)").arg(varUnit);
        case CurveFitModel::OutletRadius:
            return tr("Radius (%1)").arg(varUnit);
        case CurveFitModel::ValveLoss:
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
            return tr("Pressure Loss (%1)").arg(pUnit);
        case CurveFitModel::PumpHead:
            return tr("Head (%1)").arg(pUnit);
    }
    return QString();
}

void CurveFitPanel::updateModelMetadata() {
    switch (currentModel()) {
        case CurveFitModel::OutletFlow:
            equationLabel_->setText(QStringLiteral("Q = K\u00B7H\u207F"));
            break;
        case CurveFitModel::OutletRadius:
            equationLabel_->setText(QStringLiteral("R = K\u00B7H\u207F"));
            break;
        case CurveFitModel::ValveLoss:
            equationLabel_->setText(QStringLiteral("H = K\u00B7Q\u207F"));
            break;
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
            equationLabel_->setText(QStringLiteral("H = K\u00B7Q\u207F + C"));
            break;
        case CurveFitModel::PumpHead:
            equationLabel_->setText(QStringLiteral("H = A\u00B7Q\u00B2 + B\u00B7Q + C"));
            break;
    }
    updateTableHeaders();
}

void CurveFitPanel::updateTableHeaders() {
    dataTable_->setHorizontalHeaderLabels({
        QStringLiteral("#"),
        xAxisTitleWithUnit(),
        yAxisTitleWithUnit(),
    });
}

void CurveFitPanel::setUnitPreset(UnitPreset preset) {
    if (unitPreset_ == preset) {
        return;
    }
    unitPreset_ = preset;
    populateUnitCombosForModel();
    updateTableHeaders();
    clearCalculatedDisplay();
}

void CurveFitPanel::setThemeMode(ThemeMode mode) {
    themeMode_ = mode;
    updateThemeStyles();
    if (plotWidget_) {
        plotWidget_->setThemeMode(mode);
    }
}

void CurveFitPanel::updateThemeStyles() {
    // Re-color current table values (bold blue, theme-appropriate contrast)
    const QColor blueColor =
        (themeMode_ == ThemeMode::Dark) ? QColor(0x60, 0xA5, 0xFA) : QColor(0x1D, 0x4E, 0xD8);
    for (int r = 0; r < currentTable_->rowCount(); ++r) {
        if (QTableWidgetItem* valItem = currentTable_->item(r, 1)) {
            valItem->setForeground(blueColor);
            QFont f = valItem->font();
            f.setBold(true);
            valItem->setFont(f);
        }
    }
}

void CurveFitPanel::ensureMinRows(int minRows) {
    const int target = std::max(kDefaultDataRows, minRows);
    updating_ = true;
    while (dataTable_->rowCount() < target) {
        const int r = dataTable_->rowCount();
        dataTable_->insertRow(r);
        auto* idxItem = new QTableWidgetItem(QString::number(r + 1));
        idxItem->setFlags(idxItem->flags() & ~Qt::ItemIsEditable);
        idxItem->setTextAlignment(Qt::AlignCenter);
        dataTable_->setItem(r, 0, idxItem);
        dataTable_->setItem(r, 1, new QTableWidgetItem());
        dataTable_->setItem(r, 2, new QTableWidgetItem());
    }
    updating_ = false;
}

void CurveFitPanel::setCurrentCoefficients(
    CurveFitKind /*kind*/,
    const std::vector<std::pair<QString, double>>& coeffs) {
    const QColor blueColor =
        (themeMode_ == ThemeMode::Dark) ? QColor(0x60, 0xA5, 0xFA) : QColor(0x1D, 0x4E, 0xD8);
    currentTable_->clearContents();
    const int rows = std::max(3, static_cast<int>(coeffs.size()));
    currentTable_->setRowCount(rows);
    for (int r = 0; r < static_cast<int>(coeffs.size()); ++r) {
        const auto& [name, val] = coeffs[static_cast<std::size_t>(r)];
        setReadOnlyCell(currentTable_, r, 0, name, Qt::AlignLeft | Qt::AlignVCenter);
        setReadOnlyCell(currentTable_, r, 1, formatCoeffValue(val),
                        Qt::AlignRight | Qt::AlignVCenter, blueColor, true);
    }
}

void CurveFitPanel::clearCurrentCoefficients() {
    currentTable_->clearContents();
    currentTable_->setRowCount(3);
}

void CurveFitPanel::setDataPoints(const std::vector<DataPoint>& points) {
    updating_ = true;
    dataTable_->setRowCount(0);
    updating_ = false;
    ensureMinRows(static_cast<int>(points.size()));

    updating_ = true;
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        const auto& pt = points[static_cast<std::size_t>(i)];
        dataTable_->item(i, 1)->setText(numberLocale().toString(pt.x, 'g', 12));
        dataTable_->item(i, 2)->setText(numberLocale().toString(pt.y, 'g', 12));
    }
    updating_ = false;

    clearCalculatedDisplay();
    clearError();
}

std::vector<DataPoint> CurveFitPanel::dataPoints() const {
    std::vector<DataPoint> pts;
    for (int r = 0; r < dataTable_->rowCount(); ++r) {
        const auto* xItem = dataTable_->item(r, 1);
        const auto* yItem = dataTable_->item(r, 2);
        const QString xStr = xItem ? xItem->text().trimmed() : QString();
        const QString yStr = yItem ? yItem->text().trimmed() : QString();
        if (xStr.isEmpty() && yStr.isEmpty()) {
            continue;
        }
        const auto xParsed = parseNumber(xStr);
        const auto yParsed = parseNumber(yStr);
        const bool xOk = xParsed.has_value();
        const bool yOk = yParsed.has_value();
        const double xVal = xParsed.value_or(0.0);
        const double yVal = yParsed.value_or(0.0);
        if (xOk && yOk) {
            if (xVal == 0.0 && yVal == 0.0) {
                continue;
            }
            pts.push_back(DataPoint{xVal, yVal});
        }
    }
    return pts;
}

double CurveFitPanel::displayXToSi(double val) const {
    if (modelUsesPressureX()) {
        const auto pUnit = static_cast<PressureUnit>(pressureUnitCombo_->currentData().toInt());
        return irrigation::core::convertPressure(val, pUnit, PressureUnit::MeterHead);
    }
    const auto fUnit = static_cast<FlowUnit>(varUnitCombo_->currentData().toInt());
    // Pump curves are H = A*Q^2 + B*Q + C with Q in L/s (METHODS §2; engine
    // computePumpHeadGainM). Every other flow-on-X model (valve loss) is m3/h.
    const FlowUnit siFlow = (currentModel() == CurveFitModel::PumpHead)
                                ? FlowUnit::LitersPerSecond
                                : FlowUnit::CubicMetersPerHour;
    return irrigation::core::convertFlow(val, fUnit, siFlow);
}

double CurveFitPanel::displayYToSi(double val) const {
    switch (currentModel()) {
        case CurveFitModel::OutletFlow: {
            const auto fUnit = static_cast<FlowUnit>(varUnitCombo_->currentData().toInt());
            return irrigation::core::convertFlow(val, fUnit, FlowUnit::LitersPerHour);
        }
        case CurveFitModel::OutletRadius: {
            const auto lUnit = static_cast<LengthUnit>(varUnitCombo_->currentData().toInt());
            return irrigation::core::convertLength(val, lUnit, LengthUnit::Meter);
        }
        case CurveFitModel::ValveLoss:
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
        case CurveFitModel::PumpHead: {
            const auto pUnit =
                static_cast<PressureUnit>(pressureUnitCombo_->currentData().toInt());
            return irrigation::core::convertPressure(val, pUnit, PressureUnit::MeterHead);
        }
    }
    return val;
}

double CurveFitPanel::siYToDisplay(double val) const {
    switch (currentModel()) {
        case CurveFitModel::OutletFlow: {
            const auto fUnit = static_cast<FlowUnit>(varUnitCombo_->currentData().toInt());
            return irrigation::core::convertFlow(val, FlowUnit::LitersPerHour, fUnit);
        }
        case CurveFitModel::OutletRadius: {
            const auto lUnit = static_cast<LengthUnit>(varUnitCombo_->currentData().toInt());
            return irrigation::core::convertLength(val, LengthUnit::Meter, lUnit);
        }
        case CurveFitModel::ValveLoss:
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
        case CurveFitModel::PumpHead: {
            const auto pUnit =
                static_cast<PressureUnit>(pressureUnitCombo_->currentData().toInt());
            return irrigation::core::convertPressure(val, PressureUnit::MeterHead, pUnit);
        }
    }
    return val;
}

bool CurveFitPanel::readDisplayPoints(std::vector<std::pair<double, double>>& outDisplayPoints,
                                      std::vector<DataPoint>& outSiPoints,
                                      QString& outError) const {
    outDisplayPoints.clear();
    outSiPoints.clear();

    for (int r = 0; r < dataTable_->rowCount(); ++r) {
        const auto* xItem = dataTable_->item(r, 1);
        const auto* yItem = dataTable_->item(r, 2);
        const QString xText = xItem ? xItem->text().trimmed() : QString();
        const QString yText = yItem ? yItem->text().trimmed() : QString();

        if (xText.isEmpty() && yText.isEmpty()) {
            continue;
        }
        if (xText.isEmpty() || yText.isEmpty()) {
            outError = tr("Row %1 is incomplete. Enter both values.").arg(r + 1);
            return false;
        }
        const auto xParsed = parseNumber(xText);
        const auto yParsed = parseNumber(yText);
        const bool xOk = xParsed.has_value();
        const bool yOk = yParsed.has_value();
        const double xVal = xParsed.value_or(0.0);
        const double yVal = yParsed.value_or(0.0);
        if (!xOk || !yOk) {
            outError = tr("Row %1 contains a non-numeric value.").arg(r + 1);
            return false;
        }
        if (xVal == 0.0 && yVal == 0.0) {
            continue;  // Ignore (0, 0) rows per §3.4
        }
        outDisplayPoints.emplace_back(xVal, yVal);
        outSiPoints.push_back(DataPoint{displayXToSi(xVal), displayYToSi(yVal)});
    }
    return true;
}

bool CurveFitPanel::runFit() {
    std::vector<std::pair<double, double>> displayPts;
    std::vector<DataPoint> siPts;
    QString parseErr;
    if (!readDisplayPoints(displayPts, siPts, parseErr)) {
        clearCalculatedDisplay();
        setError(ErrorCode::InvalidArgument, parseErr);
        return false;
    }
    if (siPts.empty()) {
        clearCalculatedDisplay();
        setError(ErrorCode::InvalidArgument,
                 tr("Enter at least 3 data points and click Fit Curve."));
        return false;
    }

    irrigation::core::Result<irrigation::core::CurveFitResult> res;
    switch (currentModel()) {
        case CurveFitModel::OutletFlow:
            res = fitter_->fitOutletFlow(siPts);
            break;
        case CurveFitModel::OutletRadius:
            res = fitter_->fitOutletRadius(siPts);
            break;
        case CurveFitModel::ValveLoss:
            res = fitter_->fitHeadloss(siPts, false);
            break;
        case CurveFitModel::ValveLossWithIntercept:
        case CurveFitModel::MiscLoss:
            res = fitter_->fitHeadloss(siPts, true);
            break;
        case CurveFitModel::PumpHead:
            res = fitter_->fitPumpCurve(siPts);
            break;
    }

    if (!res.ok()) {
        clearCalculatedDisplay();
        const QString msg = res.message.empty()
                                ? tr("Curve fit calculation failed.")
                                : QString::fromStdString(res.message);
        setError(res.error, msg);
        return false;
    }

    clearError();
    showCalculatedResult(*res.value, displayPts);
    emit fitCalculated(*res.value);
    return true;
}

void CurveFitPanel::clearCalculatedDisplay() {
    lastResult_.reset();
    lastDisplayPoints_.clear();
    calculatedTable_->clearContents();
    calculatedTable_->setRowCount(4);
    transferButton_->setEnabled(false);
    if (plotWidget_) {
        plotWidget_->setPlotData({}, {}, xAxisTitleWithUnit(), yAxisTitleWithUnit());
    }
}

void CurveFitPanel::showCalculatedResult(
    const irrigation::core::CurveFitResult& result,
    const std::vector<std::pair<double, double>>& displayRawPoints) {
    lastResult_ = result;
    lastDisplayPoints_ = displayRawPoints;

    calculatedTable_->clearContents();
    std::vector<std::pair<QString, QString>> rows;
    switch (result.kind) {
        case CurveFitKind::OutletFlow:
        case CurveFitKind::OutletRadius:
        case CurveFitKind::ValveHeadlossPower:
            rows.emplace_back(QStringLiteral("K"), formatCoeffValue(result.coeffA));
            rows.emplace_back(QStringLiteral("n"), formatCoeffValue(result.coeffB));
            break;
        case CurveFitKind::ValveHeadlossWithIntercept:
            rows.emplace_back(QStringLiteral("K"), formatCoeffValue(result.coeffA));
            rows.emplace_back(QStringLiteral("n"), formatCoeffValue(result.coeffB));
            rows.emplace_back(QStringLiteral("C"), formatCoeffValue(result.coeffC));
            break;
        case CurveFitKind::PumpHeadFlow:
            rows.emplace_back(QStringLiteral("A"), formatCoeffValue(result.coeffA));
            rows.emplace_back(QStringLiteral("B"), formatCoeffValue(result.coeffB));
            rows.emplace_back(QStringLiteral("C"), formatCoeffValue(result.coeffC));
            break;
    }
    const double rSqPct = std::clamp(result.rSquared * 100.0, 0.0, 100.0);
    rows.emplace_back(QStringLiteral("R\u00B2"),
                      QStringLiteral("%1%").arg(formatNumber(rSqPct, 2)));

    calculatedTable_->setRowCount(static_cast<int>(rows.size()));
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        const auto& [name, val] = rows[static_cast<std::size_t>(r)];
        setReadOnlyCell(calculatedTable_, r, 0, name, Qt::AlignLeft | Qt::AlignVCenter);
        setReadOnlyCell(calculatedTable_, r, 1, val, Qt::AlignRight | Qt::AlignVCenter);
    }

    QString statusMsg = tr("Fit computed (%1 pts, R\u00B2 = %2%).")
                            .arg(result.validPointCount)
                            .arg(formatNumber(rSqPct, 2));
    if (result.usedConstantFallback) {
        statusMsg += tr(" [Constant fallback n=0]");
    } else if (result.lowRSquaredWarning) {
        statusMsg += tr(" [Low R\u00B2]");
    }
    statusLabel_->setText(statusMsg);
    transferButton_->setEnabled(true);

    // Generate smooth fitted curve in display units across entered X range
    std::vector<std::pair<double, double>> curvePts;
    if (!displayRawPoints.empty()) {
        double minX = displayRawPoints[0].first;
        double maxX = displayRawPoints[0].first;
        for (const auto& [x, y] : displayRawPoints) {
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
        }
        if (maxX > minX) {
            curvePts.reserve(kCurveSampleCount + 1);
            for (int i = 0; i <= kCurveSampleCount; ++i) {
                const double xDisp =
                    minX + (maxX - minX) * (static_cast<double>(i) / kCurveSampleCount);
                const double ySi = evaluateCurveSi(result, displayXToSi(xDisp));
                curvePts.emplace_back(xDisp, siYToDisplay(ySi));
            }
        }
    }
    plotWidget_->setPlotData(displayRawPoints, curvePts,
                             xAxisTitleWithUnit(), yAxisTitleWithUnit());
}

void CurveFitPanel::setError(ErrorCode code, const QString& message) {
    lastErrorCode_ = code;
    lastError_ = message;
    statusLabel_->setText(message);
    emit errorOccurred(code, message);
}

void CurveFitPanel::clearError() {
    lastErrorCode_ = ErrorCode::Ok;
    lastError_.clear();
    statusLabel_->clear();
}

std::optional<irrigation::core::CurveFitResult> CurveFitPanel::lastResult() const {
    return lastResult_;
}

QString CurveFitPanel::lastError() const {
    return lastError_;
}

ErrorCode CurveFitPanel::lastErrorCode() const {
    return lastErrorCode_;
}

void CurveFitPanel::onModelChanged(int /*index*/) {
    populateUnitCombosForModel();
    updateModelMetadata();
    clearCalculatedDisplay();
    clearError();
}

void CurveFitPanel::onUnitChanged(int /*index*/) {
    updateTableHeaders();
    if (lastResult_.has_value()) {
        plotWidget_->setPlotData({}, {}, xAxisTitleWithUnit(), yAxisTitleWithUnit());
        clearCalculatedDisplay();
    } else {
        plotWidget_->setPlotData({}, {}, xAxisTitleWithUnit(), yAxisTitleWithUnit());
    }
}

void CurveFitPanel::onFitClicked() {
    (void)runFit();
}

void CurveFitPanel::onTransferClicked() {
    if (!lastResult_.has_value()) {
        return;
    }
    emit transferRequested(lastResult_->kind, *lastResult_);
}

void CurveFitPanel::onDataItemChanged() {
    if (updating_) {
        return;
    }
    clearCalculatedDisplay();
}

}  // namespace irrigation::ui
