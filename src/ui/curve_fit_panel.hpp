// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <QString>
#include <QWidget>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QComboBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace irrigation::ui {

class CurveFitPlotWidget : public QWidget {
    Q_OBJECT

public:
    explicit CurveFitPlotWidget(QWidget* parent = nullptr);
    ~CurveFitPlotWidget() override = default;

    void setPlotData(const std::vector<std::pair<double, double>>& rawPoints,
                     const std::vector<std::pair<double, double>>& curvePoints,
                     const QString& xAxisLabel,
                     const QString& yAxisLabel);
    void clearPlot();
    void setThemeMode(irrigation::ui::style::ThemeMode mode);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::vector<std::pair<double, double>> rawPoints_;
    std::vector<std::pair<double, double>> curvePoints_;
    QString xAxisLabel_;
    QString yAxisLabel_;
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;
};

class CurveFitPanel : public QWidget {
    Q_OBJECT

public:
    enum class CurveFitModel {
        OutletFlow = 0,
        OutletRadius = 1,
        ValveLoss = 2,
        ValveLossWithIntercept = 3,
        MiscLoss = 4,
        PumpHead = 5
    };

    explicit CurveFitPanel(
        std::unique_ptr<irrigation::core::ICurveFitter> fitter =
            irrigation::core::createCurveFitter(),
        QWidget* parent = nullptr);
    ~CurveFitPanel() override = default;

    void setCurveFitter(std::unique_ptr<irrigation::core::ICurveFitter> fitter);
    void setModel(CurveFitModel model);
    void setCurveKind(irrigation::core::CurveFitKind kind);
    [[nodiscard]] CurveFitModel currentModel() const;
    [[nodiscard]] irrigation::core::CurveFitKind currentCurveKind() const;

    void setUnitPreset(irrigation::core::UnitPreset preset);
    void setThemeMode(irrigation::ui::style::ThemeMode mode);

    void setCurrentCoefficients(irrigation::core::CurveFitKind kind,
                                const std::vector<std::pair<QString, double>>& coeffs);
    void clearCurrentCoefficients();

    void setDataPoints(const std::vector<irrigation::core::DataPoint>& points);
    [[nodiscard]] std::vector<irrigation::core::DataPoint> dataPoints() const;

    // Drops the last calculated fit (and disables [=>]) without touching the data points.
    void clearFitResult() { clearCalculatedDisplay(); }

    bool runFit();
    [[nodiscard]] std::optional<irrigation::core::CurveFitResult> lastResult() const;
    [[nodiscard]] QString lastError() const;
    [[nodiscard]] irrigation::core::ErrorCode lastErrorCode() const;

signals:
    void transferRequested(irrigation::core::CurveFitKind kind,
                           const irrigation::core::CurveFitResult& result);
    void fitCalculated(const irrigation::core::CurveFitResult& result);
    void errorOccurred(irrigation::core::ErrorCode code, const QString& message);

private slots:
    void onModelChanged(int index);
    void onUnitChanged(int index);
    void onFitClicked();
    void onTransferClicked();
    void onDataItemChanged();

private:
    void buildUi();
    void populateUnitCombosForModel();
    void updateModelMetadata();
    void updateTableHeaders();
    void updateThemeStyles();
    void clearCalculatedDisplay();
    void showCalculatedResult(const irrigation::core::CurveFitResult& result,
                              const std::vector<std::pair<double, double>>& displayRawPoints);
    void setError(irrigation::core::ErrorCode code, const QString& message);
    void clearError();
    void ensureMinRows(int minRows);
    bool readDisplayPoints(std::vector<std::pair<double, double>>& outDisplayPoints,
                           std::vector<irrigation::core::DataPoint>& outSiPoints,
                           QString& outError) const;

    [[nodiscard]] bool modelUsesRadiusY() const;
    [[nodiscard]] bool modelUsesPressureX() const;
    [[nodiscard]] QString xAxisTitleWithUnit() const;
    [[nodiscard]] QString yAxisTitleWithUnit() const;
    [[nodiscard]] double displayXToSi(double val) const;
    [[nodiscard]] double displayYToSi(double val) const;
    [[nodiscard]] double siYToDisplay(double val) const;
    [[nodiscard]] irrigation::core::CurveFitKind modelToKind(CurveFitModel model) const;

    std::unique_ptr<irrigation::core::ICurveFitter> fitter_;
    irrigation::core::UnitPreset unitPreset_ = irrigation::core::UnitPreset::Metric;
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;

    QComboBox* modelCombo_ = nullptr;
    QGroupBox* equationGroup_ = nullptr;
    QLabel* equationLabel_ = nullptr;
    QLabel* varUnitLabel_ = nullptr;
    QComboBox* varUnitCombo_ = nullptr;
    QLabel* pressureUnitLabel_ = nullptr;
    QComboBox* pressureUnitCombo_ = nullptr;
    QTableWidget* dataTable_ = nullptr;
    QPushButton* fitButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QTableWidget* calculatedTable_ = nullptr;
    QPushButton* transferButton_ = nullptr;
    QTableWidget* currentTable_ = nullptr;
    CurveFitPlotWidget* plotWidget_ = nullptr;

    std::optional<irrigation::core::CurveFitResult> lastResult_;
    std::vector<std::pair<double, double>> lastDisplayPoints_;
    QString lastError_;
    irrigation::core::ErrorCode lastErrorCode_ = irrigation::core::ErrorCode::Ok;
    bool updating_ = false;
};

}  // namespace irrigation::ui
