// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/types.hpp"

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace irrigation::ui {

class CurveFitDialog : public QDialog {
    Q_OBJECT

public:
    explicit CurveFitDialog(
        std::unique_ptr<irrigation::core::ICurveFitter> fitter =
            irrigation::core::createCurveFitter(),
        QWidget* parent = nullptr);
    ~CurveFitDialog() override = default;

    // Non-modal programmatic API safe for headless automated tests.
    // Never invokes blocking QMessageBox::exec() or QFileDialog.
    void setCurveKind(irrigation::core::CurveFitKind kind);
    [[nodiscard]] irrigation::core::CurveFitKind curveKind() const;

    void setDataPoints(const std::vector<irrigation::core::DataPoint>& points);
    [[nodiscard]] std::vector<irrigation::core::DataPoint> dataPoints() const;

    bool calculateFit();

    [[nodiscard]] std::optional<irrigation::core::CurveFitResult> lastResult() const;
    [[nodiscard]] QString lastError() const;
    [[nodiscard]] irrigation::core::ErrorCode lastErrorCode() const;

signals:
    void fitCalculated(const irrigation::core::CurveFitResult& result);
    void errorOccurred(irrigation::core::ErrorCode code, const QString& message);

private slots:
    void onCurveKindChanged(int index);
    void onAddRowClicked();
    void onRemoveRowClicked();
    void onClearClicked();
    void onCalculateClicked();
    void onTableItemChanged();

private:
    void buildUi();
    void updateKindMetadata();
    void clearResultDisplay();
    void showResult(const irrigation::core::CurveFitResult& result);
    void setError(irrigation::core::ErrorCode code, const QString& message);
    void clearError();
    bool readPointsFromTable(std::vector<irrigation::core::DataPoint>& outPoints,
                             QString& outError) const;
    void appendEmptyRow();

    std::unique_ptr<irrigation::core::ICurveFitter> fitter_;

    QComboBox* curveKindCombo_ = nullptr;
    QLabel* equationHintLabel_ = nullptr;
    QTableWidget* pointsTable_ = nullptr;
    QPushButton* addRowButton_ = nullptr;
    QPushButton* removeRowButton_ = nullptr;
    QPushButton* clearButton_ = nullptr;
    QPushButton* calculateButton_ = nullptr;

    QLabel* coeffANameLabel_ = nullptr;
    QLabel* coeffBNameLabel_ = nullptr;
    QLabel* coeffCNameLabel_ = nullptr;
    QLabel* coeffAValueLabel_ = nullptr;
    QLabel* coeffBValueLabel_ = nullptr;
    QLabel* coeffCValueLabel_ = nullptr;
    QLabel* rSquaredValueLabel_ = nullptr;
    QLabel* fallbackBadgeLabel_ = nullptr;
    QLabel* warningLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    QPushButton* applyButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;

    std::optional<irrigation::core::CurveFitResult> lastResult_;
    QString lastError_;
    irrigation::core::ErrorCode lastErrorCode_ = irrigation::core::ErrorCode::Ok;
    bool updatingTable_ = false;
};

}  // namespace irrigation::ui
