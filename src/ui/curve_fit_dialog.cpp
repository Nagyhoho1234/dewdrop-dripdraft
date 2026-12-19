// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "curve_fit_dialog.hpp"
#include "number_locale.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMetaType>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

namespace irrigation::ui {

namespace {

using irrigation::core::CurveFitKind;
using irrigation::core::DataPoint;

constexpr int kDefaultInitialRows = 3;

QString formatSig(double value, int precision = 6) {
    return numberLocale().toString(value, 'g', precision);
}

QString formatErrorMessage(const irrigation::core::Result<irrigation::core::CurveFitResult>& res,
                           const QString& fallback) {
    if (!res.message.empty()) {
        return QString::fromStdString(res.message);
    }
    return fallback;
}

}  // namespace

CurveFitDialog::CurveFitDialog(std::unique_ptr<irrigation::core::ICurveFitter> fitter,
                               QWidget* parent)
    : QDialog(parent),
      fitter_(fitter ? std::move(fitter) : irrigation::core::createCurveFitter()) {
    qRegisterMetaType<irrigation::core::ErrorCode>("irrigation::core::ErrorCode");
    qRegisterMetaType<irrigation::core::CurveFitResult>("irrigation::core::CurveFitResult");

    setObjectName(QStringLiteral("curveFitDialog"));
    setWindowTitle(tr("Curve Fit Tool"));
    resize(560, 560);
    setMinimumSize(460, 440);

    buildUi();
    updateKindMetadata();
    clearResultDisplay();
}

void CurveFitDialog::buildUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Curve kind selector row
    auto* kindRow = new QHBoxLayout();
    kindRow->setSpacing(8);

    auto* kindLabel = new QLabel(tr("Curve Model:"), this);
    curveKindCombo_ = new QComboBox(this);
    curveKindCombo_->setObjectName(QStringLiteral("curveKindCombo"));
    curveKindCombo_->addItem(tr("Outlet Flow  (Q = K * H^n)"),
                             static_cast<int>(CurveFitKind::OutletFlow));
    curveKindCombo_->addItem(tr("Outlet Radius  (R = K * H^n)"),
                             static_cast<int>(CurveFitKind::OutletRadius));
    curveKindCombo_->addItem(tr("Valve Headloss Power  (H = K * Q^n)"),
                             static_cast<int>(CurveFitKind::ValveHeadlossPower));
    curveKindCombo_->addItem(tr("Valve Headloss w/ Intercept  (H = K * Q^n + C)"),
                             static_cast<int>(CurveFitKind::ValveHeadlossWithIntercept));
    curveKindCombo_->addItem(tr("Pump Head-Flow  (H = A * Q^2 + B * Q + C)"),
                             static_cast<int>(CurveFitKind::PumpHeadFlow));

    kindRow->addWidget(kindLabel);
    kindRow->addWidget(curveKindCombo_, 1);
    mainLayout->addLayout(kindRow);

    equationHintLabel_ = new QLabel(this);
    equationHintLabel_->setObjectName(QStringLiteral("curveEquationHint"));
    equationHintLabel_->setProperty("role", QStringLiteral("muted"));
    equationHintLabel_->setWordWrap(true);
    mainLayout->addWidget(equationHintLabel_);

    // Editable (X, Y) data table
    pointsTable_ = new QTableWidget(0, 2, this);
    pointsTable_->setObjectName(QStringLiteral("curvePointsTable"));
    pointsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    pointsTable_->verticalHeader()->setDefaultSectionSize(24);
    pointsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    pointsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    pointsTable_->setAlternatingRowColors(true);
    mainLayout->addWidget(pointsTable_, 1);

    for (int i = 0; i < kDefaultInitialRows; ++i) {
        appendEmptyRow();
    }

    // Table toolbar buttons
    auto* tableButtonsLayout = new QHBoxLayout();
    tableButtonsLayout->setSpacing(8);

    addRowButton_ = new QPushButton(tr("Add Row"), this);
    addRowButton_->setObjectName(QStringLiteral("curveAddRowButton"));
    removeRowButton_ = new QPushButton(tr("Remove Row"), this);
    removeRowButton_->setObjectName(QStringLiteral("curveRemoveRowButton"));
    clearButton_ = new QPushButton(tr("Clear"), this);
    clearButton_->setObjectName(QStringLiteral("curveClearButton"));
    calculateButton_ = new QPushButton(tr("Calculate Fit"), this);
    calculateButton_->setObjectName(QStringLiteral("curveCalculateButton"));

    tableButtonsLayout->addWidget(addRowButton_);
    tableButtonsLayout->addWidget(removeRowButton_);
    tableButtonsLayout->addWidget(clearButton_);
    tableButtonsLayout->addStretch(1);
    tableButtonsLayout->addWidget(calculateButton_);
    mainLayout->addLayout(tableButtonsLayout);

    // Results card
    auto* resultsCard = new QFrame(this);
    resultsCard->setObjectName(QStringLiteral("surfaceCard"));
    auto* resultsLayout = new QVBoxLayout(resultsCard);
    resultsLayout->setContentsMargins(12, 12, 12, 12);
    resultsLayout->setSpacing(8);

    auto* resultsHeaderLayout = new QHBoxLayout();
    auto* resultsTitle = new QLabel(tr("Fit Results"), resultsCard);
    QFont titleFont = resultsTitle->font();
    titleFont.setWeight(QFont::DemiBold);
    resultsTitle->setFont(titleFont);

    fallbackBadgeLabel_ = new QLabel(tr("Constant Fallback (n = 0)"), resultsCard);
    fallbackBadgeLabel_->setObjectName(QStringLiteral("curveFallbackBadge"));
    fallbackBadgeLabel_->setStyleSheet(
        QStringLiteral("QLabel { padding: 2px 8px; border-radius: 4px; "
                       "background-color: #E8F1FA; color: #2B6CB0; "
                       "border: 1px solid #2B6CB0; font-size: 11px; }"));
    fallbackBadgeLabel_->setVisible(false);

    resultsHeaderLayout->addWidget(resultsTitle);
    resultsHeaderLayout->addStretch(1);
    resultsHeaderLayout->addWidget(fallbackBadgeLabel_);
    resultsLayout->addLayout(resultsHeaderLayout);

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(6);

    coeffANameLabel_ = new QLabel(tr("K (coeffA):"), resultsCard);
    coeffBNameLabel_ = new QLabel(tr("n (coeffB):"), resultsCard);
    coeffCNameLabel_ = new QLabel(tr("C (coeffC):"), resultsCard);
    auto* rSqNameLabel = new QLabel(tr("R\u00B2:"), resultsCard);

    coeffAValueLabel_ = new QLabel(QStringLiteral("—"), resultsCard);
    coeffAValueLabel_->setObjectName(QStringLiteral("curveCoeffAValue"));
    coeffAValueLabel_->setProperty("role", QStringLiteral("mono"));

    coeffBValueLabel_ = new QLabel(QStringLiteral("—"), resultsCard);
    coeffBValueLabel_->setObjectName(QStringLiteral("curveCoeffBValue"));
    coeffBValueLabel_->setProperty("role", QStringLiteral("mono"));

    coeffCValueLabel_ = new QLabel(QStringLiteral("—"), resultsCard);
    coeffCValueLabel_->setObjectName(QStringLiteral("curveCoeffCValue"));
    coeffCValueLabel_->setProperty("role", QStringLiteral("mono"));

    rSquaredValueLabel_ = new QLabel(QStringLiteral("—"), resultsCard);
    rSquaredValueLabel_->setObjectName(QStringLiteral("curveRSquaredValue"));
    rSquaredValueLabel_->setProperty("role", QStringLiteral("mono"));

    grid->addWidget(coeffANameLabel_, 0, 0);
    grid->addWidget(coeffAValueLabel_, 0, 1);
    grid->addWidget(coeffBNameLabel_, 0, 2);
    grid->addWidget(coeffBValueLabel_, 0, 3);
    grid->addWidget(coeffCNameLabel_, 1, 0);
    grid->addWidget(coeffCValueLabel_, 1, 1);
    grid->addWidget(rSqNameLabel, 1, 2);
    grid->addWidget(rSquaredValueLabel_, 1, 3);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    resultsLayout->addLayout(grid);

    warningLabel_ = new QLabel(resultsCard);
    warningLabel_->setObjectName(QStringLiteral("curveWarningLabel"));
    warningLabel_->setWordWrap(true);
    warningLabel_->setStyleSheet(
        QStringLiteral("QLabel { padding: 4px 8px; border-radius: 4px; "
                       "background-color: #FBF1E3; color: #B36B16; "
                       "border: 1px solid #B36B16; font-size: 11px; }"));
    warningLabel_->setVisible(false);
    resultsLayout->addWidget(warningLabel_);

    statusLabel_ = new QLabel(resultsCard);
    statusLabel_->setObjectName(QStringLiteral("curveStatusLabel"));
    statusLabel_->setProperty("role", QStringLiteral("muted"));
    statusLabel_->setWordWrap(true);
    resultsLayout->addWidget(statusLabel_);

    mainLayout->addWidget(resultsCard);

    // Divider + Dialog buttons
    auto* divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("horizontalDivider"));
    divider->setFrameShape(QFrame::HLine);
    mainLayout->addWidget(divider);

    auto* footerLayout = new QHBoxLayout();
    footerLayout->setSpacing(8);
    footerLayout->addStretch(1);

    cancelButton_ = new QPushButton(tr("Cancel"), this);
    cancelButton_->setObjectName(QStringLiteral("curveCancelButton"));
    applyButton_ = new QPushButton(tr("Apply"), this);
    applyButton_->setObjectName(QStringLiteral("curveApplyButton"));
    applyButton_->setProperty("primary", true);
    applyButton_->setEnabled(false);

    footerLayout->addWidget(cancelButton_);
    footerLayout->addWidget(applyButton_);
    mainLayout->addLayout(footerLayout);

    // Connections
    connect(curveKindCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CurveFitDialog::onCurveKindChanged);
    connect(addRowButton_, &QPushButton::clicked, this, &CurveFitDialog::onAddRowClicked);
    connect(removeRowButton_, &QPushButton::clicked, this, &CurveFitDialog::onRemoveRowClicked);
    connect(clearButton_, &QPushButton::clicked, this, &CurveFitDialog::onClearClicked);
    connect(calculateButton_, &QPushButton::clicked, this, &CurveFitDialog::onCalculateClicked);
    connect(pointsTable_, &QTableWidget::itemChanged, this, &CurveFitDialog::onTableItemChanged);
    connect(applyButton_, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
}

void CurveFitDialog::updateKindMetadata() {
    switch (curveKind()) {
        case CurveFitKind::OutletFlow:
            pointsTable_->setHorizontalHeaderLabels(
                {tr("Pressure H (m)"), tr("Flow Q (L/h)")});
            equationHintLabel_->setText(
                tr("Power-law outlet discharge: Q = K \u00B7 H\u207F (constant fallback n = 0 when R\u00B2 < 0.90)."));
            coeffANameLabel_->setText(tr("K (coeffA):"));
            coeffBNameLabel_->setText(tr("n (coeffB):"));
            coeffCNameLabel_->setText(tr("C (unused):"));
            break;
        case CurveFitKind::OutletRadius:
            pointsTable_->setHorizontalHeaderLabels(
                {tr("Pressure H (m)"), tr("Radius R (m)")});
            equationHintLabel_->setText(
                tr("Power-law throw radius: R = K \u00B7 H\u207F (constant fallback n = 0 when R\u00B2 < 0.90)."));
            coeffANameLabel_->setText(tr("K_r (coeffA):"));
            coeffBNameLabel_->setText(tr("n_r (coeffB):"));
            coeffCNameLabel_->setText(tr("C (unused):"));
            break;
        case CurveFitKind::ValveHeadlossPower:
            pointsTable_->setHorizontalHeaderLabels(
                {tr("Flow Q (m\u00B3/h)"), tr("Headloss H (m)")});
            equationHintLabel_->setText(
                tr("Power-law headloss without intercept: H = K \u00B7 Q\u207F."));
            coeffANameLabel_->setText(tr("K (coeffA):"));
            coeffBNameLabel_->setText(tr("n (coeffB):"));
            coeffCNameLabel_->setText(tr("C (unused):"));
            break;
        case CurveFitKind::ValveHeadlossWithIntercept:
            pointsTable_->setHorizontalHeaderLabels(
                {tr("Flow Q (m\u00B3/h)"), tr("Headloss H (m)")});
            equationHintLabel_->setText(
                tr("Power-law headloss with intercept: H = K \u00B7 Q\u207F + C."));
            coeffANameLabel_->setText(tr("K (coeffA):"));
            coeffBNameLabel_->setText(tr("n (coeffB):"));
            coeffCNameLabel_->setText(tr("C (coeffC):"));
            break;
        case CurveFitKind::PumpHeadFlow:
            pointsTable_->setHorizontalHeaderLabels(
                {tr("Flow Q (m\u00B3/h)"), tr("Head H (m)")});
            equationHintLabel_->setText(
                tr("Quadratic pump curve: H = A \u00B7 Q\u00B2 + B \u00B7 Q + C."));
            coeffANameLabel_->setText(tr("A (coeffA):"));
            coeffBNameLabel_->setText(tr("B (coeffB):"));
            coeffCNameLabel_->setText(tr("C (coeffC):"));
            break;
    }
}

void CurveFitDialog::clearResultDisplay() {
    lastResult_.reset();
    coeffAValueLabel_->setText(QStringLiteral("—"));
    coeffBValueLabel_->setText(QStringLiteral("—"));
    coeffCValueLabel_->setText(QStringLiteral("—"));
    rSquaredValueLabel_->setText(QStringLiteral("—"));
    fallbackBadgeLabel_->setVisible(false);
    warningLabel_->setVisible(false);
    warningLabel_->clear();
    applyButton_->setEnabled(false);
}

void CurveFitDialog::showResult(const irrigation::core::CurveFitResult& result) {
    lastResult_ = result;
    coeffAValueLabel_->setText(formatSig(result.coeffA));
    coeffBValueLabel_->setText(formatSig(result.coeffB));
    coeffCValueLabel_->setText(formatSig(result.coeffC));
    rSquaredValueLabel_->setText(formatNumber(result.rSquared, 4));

    fallbackBadgeLabel_->setVisible(result.usedConstantFallback);

    const bool showWarning = result.lowRSquaredWarning || !result.warningMessage.empty();
    if (showWarning) {
        QString msg = QString::fromStdString(result.warningMessage);
        if (msg.isEmpty()) {
            msg = tr("Low R\u00B2 (%1): fit quality is below recommended threshold.")
                      .arg(formatNumber(result.rSquared, 4));
        }
        warningLabel_->setText(msg);
        warningLabel_->setVisible(true);
    } else {
        warningLabel_->clear();
        warningLabel_->setVisible(false);
    }

    statusLabel_->setText(tr("Fit computed from %1 valid point(s).")
                              .arg(result.validPointCount));
    applyButton_->setEnabled(true);
}

void CurveFitDialog::setError(irrigation::core::ErrorCode code, const QString& message) {
    lastErrorCode_ = code;
    lastError_ = message;
    statusLabel_->setText(message);
    emit errorOccurred(code, message);
}

void CurveFitDialog::clearError() {
    lastErrorCode_ = irrigation::core::ErrorCode::Ok;
    lastError_.clear();
}

void CurveFitDialog::appendEmptyRow() {
    const int row = pointsTable_->rowCount();
    updatingTable_ = true;
    pointsTable_->insertRow(row);
    pointsTable_->setItem(row, 0, new QTableWidgetItem());
    pointsTable_->setItem(row, 1, new QTableWidgetItem());
    updatingTable_ = false;
}

bool CurveFitDialog::readPointsFromTable(std::vector<DataPoint>& outPoints,
                                         QString& outError) const {
    outPoints.clear();
    const int rows = pointsTable_->rowCount();
    for (int r = 0; r < rows; ++r) {
        const QTableWidgetItem* xItem = pointsTable_->item(r, 0);
        const QTableWidgetItem* yItem = pointsTable_->item(r, 1);
        const QString xText = xItem ? xItem->text().trimmed() : QString();
        const QString yText = yItem ? yItem->text().trimmed() : QString();

        if (xText.isEmpty() && yText.isEmpty()) {
            continue;
        }
        if (xText.isEmpty() || yText.isEmpty()) {
            outError = tr("Row %1 is incomplete. Enter both X and Y values.").arg(r + 1);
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

        outPoints.push_back(DataPoint{xVal, yVal});
    }
    return true;
}

void CurveFitDialog::setCurveKind(CurveFitKind kind) {
    const int idx = curveKindCombo_->findData(static_cast<int>(kind));
    if (idx < 0) {
        return;
    }
    if (curveKindCombo_->currentIndex() == idx) {
        updateKindMetadata();
        return;
    }
    {
        QSignalBlocker blocker(curveKindCombo_);
        curveKindCombo_->setCurrentIndex(idx);
    }
    updateKindMetadata();
    clearResultDisplay();
    clearError();
    statusLabel_->setText(tr("Enter data pairs and click Calculate Fit."));
}

CurveFitKind CurveFitDialog::curveKind() const {
    const QVariant kindData = curveKindCombo_->currentData();
    if (!kindData.isValid()) {
        return CurveFitKind::OutletFlow;
    }
    return static_cast<CurveFitKind>(kindData.toInt());
}

void CurveFitDialog::setDataPoints(const std::vector<DataPoint>& points) {
    updatingTable_ = true;
    pointsTable_->setRowCount(0);
    pointsTable_->setRowCount(static_cast<int>(points.size()));
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        const auto& pt = points[static_cast<std::size_t>(i)];
        pointsTable_->setItem(i, 0, new QTableWidgetItem(numberLocale().toString(pt.x, 'g', 12)));
        pointsTable_->setItem(i, 1, new QTableWidgetItem(numberLocale().toString(pt.y, 'g', 12)));
    }
    updatingTable_ = false;
    clearResultDisplay();
    clearError();
    statusLabel_->setText(tr("%1 data point(s) loaded. Click Calculate Fit.")
                              .arg(points.size()));
}

std::vector<DataPoint> CurveFitDialog::dataPoints() const {
    std::vector<DataPoint> points;
    QString unusedError;
    (void)readPointsFromTable(points, unusedError);
    return points;
}

bool CurveFitDialog::calculateFit() {
    std::vector<DataPoint> points;
    QString parseError;
    if (!readPointsFromTable(points, parseError)) {
        clearResultDisplay();
        setError(irrigation::core::ErrorCode::InvalidArgument, parseError);
        return false;
    }

    if (points.empty()) {
        clearResultDisplay();
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Enter at least one (X, Y) data point before calculating a fit."));
        return false;
    }

    irrigation::core::Result<irrigation::core::CurveFitResult> res;
    switch (curveKind()) {
        case CurveFitKind::OutletFlow:
            res = fitter_->fitOutletFlow(points);
            break;
        case CurveFitKind::OutletRadius:
            res = fitter_->fitOutletRadius(points);
            break;
        case CurveFitKind::ValveHeadlossPower:
            res = fitter_->fitHeadloss(points, false);
            break;
        case CurveFitKind::ValveHeadlossWithIntercept:
            res = fitter_->fitHeadloss(points, true);
            break;
        case CurveFitKind::PumpHeadFlow:
            res = fitter_->fitPumpCurve(points);
            break;
    }

    if (!res.ok()) {
        clearResultDisplay();
        setError(res.error, formatErrorMessage(res, tr("Curve fit calculation failed.")));
        return false;
    }

    clearError();
    showResult(*res.value);
    emit fitCalculated(*res.value);
    return true;
}

std::optional<irrigation::core::CurveFitResult> CurveFitDialog::lastResult() const {
    return lastResult_;
}

QString CurveFitDialog::lastError() const {
    return lastError_;
}

irrigation::core::ErrorCode CurveFitDialog::lastErrorCode() const {
    return lastErrorCode_;
}

void CurveFitDialog::onCurveKindChanged(int /*index*/) {
    updateKindMetadata();
    clearResultDisplay();
    clearError();
    statusLabel_->setText(tr("Enter data pairs and click Calculate Fit."));
}

void CurveFitDialog::onAddRowClicked() {
    appendEmptyRow();
    const int lastRow = pointsTable_->rowCount() - 1;
    pointsTable_->setCurrentCell(lastRow, 0);
}

void CurveFitDialog::onRemoveRowClicked() {
    const int row = pointsTable_->currentRow();
    if (row >= 0 && row < pointsTable_->rowCount()) {
        pointsTable_->removeRow(row);
        clearResultDisplay();
    }
}

void CurveFitDialog::onClearClicked() {
    updatingTable_ = true;
    pointsTable_->setRowCount(0);
    updatingTable_ = false;
    clearResultDisplay();
    clearError();
    statusLabel_->setText(tr("Data table cleared."));
}

void CurveFitDialog::onCalculateClicked() {
    (void)calculateFit();
}

void CurveFitDialog::onTableItemChanged() {
    if (updatingTable_) {
        return;
    }
    clearResultDisplay();
}

}  // namespace irrigation::ui
