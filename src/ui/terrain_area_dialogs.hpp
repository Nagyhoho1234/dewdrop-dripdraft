// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <QDialog>
#include <QString>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/units.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace irrigation::ui {

class ContourDialog : public QDialog {
    Q_OBJECT

public:
    explicit ContourDialog(
        const irrigation::core::UnitSettings& units,
        double initialHeightM = 0.0,
        double initialToleranceM = 0.0,
        QWidget* parent = nullptr);
    ~ContourDialog() override = default;

    [[nodiscard]] double heightM() const;
    [[nodiscard]] double simplificationToleranceM() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    double heightM_ = 0.0;
    double simplificationToleranceM_ = 0.0;

    QDoubleSpinBox* heightSpin_ = nullptr;
    QDoubleSpinBox* toleranceSpin_ = nullptr;
};

class SpotHeightDialog : public QDialog {
    Q_OBJECT

public:
    explicit SpotHeightDialog(
        const irrigation::core::UnitSettings& units,
        double initialHeightM = 0.0,
        QWidget* parent = nullptr);
    ~SpotHeightDialog() override = default;

    [[nodiscard]] double heightM() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    double heightM_ = 0.0;

    QDoubleSpinBox* heightSpin_ = nullptr;
};

class ConvertToElevationsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ConvertToElevationsDialog(
        const irrigation::core::UnitSettings& units,
        const irrigation::core::ConvertToElevationsParams& initial = {},
        QWidget* parent = nullptr);
    ~ConvertToElevationsDialog() override = default;

    [[nodiscard]] irrigation::core::ConvertToElevationsParams params() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    irrigation::core::ConvertToElevationsParams params_;

    QDoubleSpinBox* toleranceSpin_ = nullptr;
    QDoubleSpinBox* defaultHeightSpin_ = nullptr;
    QCheckBox* replaceSourceCheck_ = nullptr;
};

class IrrigationAreaDialog : public QDialog {
    Q_OBJECT

public:
    explicit IrrigationAreaDialog(
        const irrigation::core::UnitSettings& units,
        const irrigation::core::IrrigationAreaEntity& initial = {},
        QWidget* parent = nullptr);
    ~IrrigationAreaDialog() override = default;

    [[nodiscard]] irrigation::core::IrrigationAreaEntity irrigationAreaEntity() const;

private slots:
    void onRequirementModeChanged(int index);
    void onAcceptClicked();

private:
    void updateRequiredValueSuffix();

    irrigation::core::UnitSettings units_;
    irrigation::core::IrrigationAreaEntity entity_;

    QLineEdit* nameEdit_ = nullptr;
    QCheckBox* arcOrientationCheck_ = nullptr;
    QDoubleSpinBox* maxIntensitySpin_ = nullptr;
    QComboBox* requirementModeCombo_ = nullptr;
    QLabel* requiredWaterLabel_ = nullptr;
    QDoubleSpinBox* requiredWaterSpin_ = nullptr;
};

class ShowFlowDialog : public QDialog {
    Q_OBJECT

public:
    explicit ShowFlowDialog(
        const irrigation::core::ShowFlowSummary& summary,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~ShowFlowDialog() override = default;

    [[nodiscard]] QString formattedSummaryText() const;
    void copyToClipboard() const;

private slots:
    void onCopyClicked();

private:
    QString formattedText_;
    QPushButton* copyButton_ = nullptr;
    QLabel* copiedHintLabel_ = nullptr;
};

}  // namespace irrigation::ui
