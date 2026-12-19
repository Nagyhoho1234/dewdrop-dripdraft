// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace irrigation::ui {

class PlanViewportWidget;

// ============================================================================
// LabelSettingsDialog (REQ-PERS-007, REQ-CMD-012)
// Configures automatic plan label rules and update tolerances.
// ============================================================================
class LabelSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit LabelSettingsDialog(
        const irrigation::core::LabelSettings& settings =
            irrigation::core::LabelSettings::createDefaults(),
        const irrigation::core::UnitSettings& units =
            irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric),
        QWidget* parent = nullptr);
    ~LabelSettingsDialog() override = default;

    void setLabelSettings(const irrigation::core::LabelSettings& settings);
    [[nodiscard]] irrigation::core::LabelSettings labelSettings() const;

private slots:
    void onRestoreDefaultsClicked();
    void onAddRuleClicked();
    void onRemoveRuleClicked();
    void onAcceptClicked();

private:
    void populateRulesTable(const std::vector<irrigation::core::LabelRule>& rules);
    void appendRuleRow(const irrigation::core::LabelRule& rule);
    [[nodiscard]] std::vector<irrigation::core::LabelRule> readRulesFromTable() const;

    irrigation::core::UnitSettings units_;
    irrigation::core::LabelSettings settings_;

    QTableWidget* rulesTable_ = nullptr;
    QPushButton* addRuleButton_ = nullptr;
    QPushButton* removeRuleButton_ = nullptr;
    QCheckBox* combinePipeLabelsCheck_ = nullptr;
    QDoubleSpinBox* angleToleranceSpin_ = nullptr;
    QCheckBox* checkLabelLengthCheck_ = nullptr;
    QDoubleSpinBox* moveToleranceSpin_ = nullptr;
    QPushButton* restoreDefaultsButton_ = nullptr;
};

// ============================================================================
// PlotTemplateEditorDialog (REQ-CMD-022)
// Edits plot template paper settings, active area, legend spec, and fills.
// ============================================================================
class PlotTemplateEditorDialog : public QDialog {
    Q_OBJECT

public:
    explicit PlotTemplateEditorDialog(
        const irrigation::core::PlotTemplate& tpl = {},
        QWidget* parent = nullptr);
    ~PlotTemplateEditorDialog() override = default;

    void setPlotTemplate(const irrigation::core::PlotTemplate& tpl);
    [[nodiscard]] irrigation::core::PlotTemplate plotTemplate() const;
    [[nodiscard]] bool moveFillsToBackRequested() const;

signals:
    void moveFillsToBackTriggered();

private slots:
    void onMoveFillsToBackClicked();
    void onSaveTemplateClicked();
    void onLoadTemplateClicked();
    void onAcceptClicked();

private:
    void applyTemplateToWidgets(const irrigation::core::PlotTemplate& tpl);
    [[nodiscard]] irrigation::core::PlotTemplate readTemplateFromWidgets() const;

    irrigation::core::PlotTemplate template_;
    std::unique_ptr<irrigation::core::IPlotLayoutEngine> layoutEngine_;
    bool moveFillsToBackRequested_ = false;

    QLineEdit* nameEdit_ = nullptr;
    QComboBox* paperSizeCombo_ = nullptr;
    QComboBox* orientationCombo_ = nullptr;
    QDoubleSpinBox* activeXSpin_ = nullptr;
    QDoubleSpinBox* activeYSpin_ = nullptr;
    QDoubleSpinBox* activeWSpin_ = nullptr;
    QDoubleSpinBox* activeHSpin_ = nullptr;

    QComboBox* legendKindCombo_ = nullptr;
    QComboBox* legendOrderCombo_ = nullptr;
    QDoubleSpinBox* legendSpacingSpin_ = nullptr;
    QLineEdit* legendTitleEdit_ = nullptr;

    QCheckBox* keepFillsCheck_ = nullptr;
    QPushButton* moveFillsBackButton_ = nullptr;
    QPushButton* saveTemplateButton_ = nullptr;
    QPushButton* loadTemplateButton_ = nullptr;
};

// ============================================================================
// PlotLayoutDialog (REQ-CMD-022)
// Configures paper size, orientation, scale (with [Calculate]), and origin.
// ============================================================================
class PlotLayoutDialog : public QDialog {
    Q_OBJECT

public:
    explicit PlotLayoutDialog(
        const irrigation::core::PlotTemplate& activeTemplate,
        const irrigation::core::BoundingBox2D& worldBounds,
        const irrigation::core::UnitSettings& units =
            irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric),
        const irrigation::core::Point2D& defaultOrigin = {},
        double initialScaleDenominator = 100.0,
        QWidget* parent = nullptr);
    ~PlotLayoutDialog() override = default;

    [[nodiscard]] irrigation::core::PaperSize paperSize() const;
    [[nodiscard]] irrigation::core::PageOrientation orientation() const;
    [[nodiscard]] double printScaleDenominator() const;
    [[nodiscard]] irrigation::core::Point2D origin() const;

private slots:
    void onCalculateScaleClicked();

private:
    irrigation::core::PlotTemplate template_;
    irrigation::core::BoundingBox2D worldBounds_;
    irrigation::core::UnitSettings units_;

    QComboBox* paperSizeCombo_ = nullptr;
    QComboBox* orientationCombo_ = nullptr;
    QDoubleSpinBox* scaleSpin_ = nullptr;
    QPushButton* calculateScaleButton_ = nullptr;
    QDoubleSpinBox* originXSpin_ = nullptr;
    QDoubleSpinBox* originYSpin_ = nullptr;
};

// ============================================================================
// PrintExportDialog (REQ-CMD-022)
// Shared options dialog for Print, Export PDF, and Export Image.
// ============================================================================
class PrintExportDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        Print,
        ExportPdf,
        ExportImage
    };

    explicit PrintExportDialog(
        Mode mode = Mode::ExportPdf,
        const irrigation::core::PrintExportOptions& initialOptions = {},
        irrigation::core::RasterImageFormat initialImageFormat =
            irrigation::core::RasterImageFormat::Png,
        QWidget* parent = nullptr);
    ~PrintExportDialog() override = default;

    void setOptions(const irrigation::core::PrintExportOptions& options);
    [[nodiscard]] irrigation::core::PrintExportOptions options() const;
    [[nodiscard]] irrigation::core::RasterImageFormat imageFormat() const;

private slots:
    void onFitToPageToggled(bool checked);
    void onFileStampToggled(bool checked);

private:
    Mode mode_ = Mode::ExportPdf;

    QComboBox* paperSizeCombo_ = nullptr;
    QComboBox* orientationCombo_ = nullptr;
    QComboBox* imageFormatCombo_ = nullptr;
    QCheckBox* fitToPageCheck_ = nullptr;
    QDoubleSpinBox* printScaleSpin_ = nullptr;
    QCheckBox* selectionOnlyCheck_ = nullptr;
    QCheckBox* allColorsBlackCheck_ = nullptr;
    QCheckBox* fileStampCheck_ = nullptr;
    QLineEdit* fileStampTextEdit_ = nullptr;
    QLineEdit* watermarkEdit_ = nullptr;
    QSpinBox* dpiSpin_ = nullptr;
    QLineEdit* pdfTitleEdit_ = nullptr;
    QLineEdit* pdfAuthorEdit_ = nullptr;
    QLineEdit* pdfSubjectEdit_ = nullptr;
};

// ============================================================================
// Non-modal PDF & Raster Image Export Helpers (REQ-CMD-022)
// Safe to call headlessly (e.g. under QT_QPA_PLATFORM=offscreen).
// ============================================================================
[[nodiscard]] bool exportPlanToPdf(
    const PlanViewportWidget& viewport,
    const QString& filePath,
    const irrigation::core::PrintExportOptions& options,
    const irrigation::core::PlotLayoutInstance* plotLayout = nullptr,
    QString* errorOut = nullptr);

[[nodiscard]] bool exportPlanToImage(
    const PlanViewportWidget& viewport,
    const QString& filePath,
    irrigation::core::RasterImageFormat format,
    const irrigation::core::PrintExportOptions& options,
    const irrigation::core::PlotLayoutInstance* plotLayout = nullptr,
    QString* errorOut = nullptr);

}  // namespace irrigation::ui
