// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <vector>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/project_maintenance.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

class QButtonGroup;
class QCheckBox;
class QFontComboBox;
class QListWidget;
class QRadioButton;
class QTabWidget;
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace irrigation::ui {

// ============================================================================
// ImportExportSettingsDialog (REQ-PERS-006)
// Configures vector/GIS/CSV import units, contour mode, UTM projection,
// default layer, and attribute field mappings.
// ============================================================================
class ImportExportSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ImportExportSettingsDialog(
        const irrigation::core::ImportExportSettings& settings = {},
        QWidget* parent = nullptr);
    ~ImportExportSettingsDialog() override = default;

    void setSettings(const irrigation::core::ImportExportSettings& settings);
    [[nodiscard]] irrigation::core::ImportExportSettings settings() const;

private slots:
    void onGeographicToggled(bool checked);

private:
    irrigation::core::ImportExportSettings baseSettings_;

    QComboBox* sourceUnitCombo_ = nullptr;
    QCheckBox* importAsContoursCheck_ = nullptr;
    QCheckBox* geographicLatLonCheck_ = nullptr;
    QSpinBox* utmZoneSpin_ = nullptr;
    QLineEdit* defaultLayerEdit_ = nullptr;
    QLineEdit* elevFieldEdit_ = nullptr;
    QLineEdit* layerFieldEdit_ = nullptr;
    QLineEdit* labelFieldEdit_ = nullptr;
    QCheckBox* csvGroupedByIdCheck_ = nullptr;

    // DWG Settings tab
    QTabWidget* tabs_ = nullptr;
    QButtonGroup* importUnitGroup_ = nullptr;
    QButtonGroup* exportUnitGroup_ = nullptr;
    QButtonGroup* xrefGroup_ = nullptr;
    QButtonGroup* symbolGroup_ = nullptr;
    QCheckBox* importIgnoreFontCheck_ = nullptr;
    QCheckBox* exportIgnoreFontCheck_ = nullptr;
    QCheckBox* importPaperSpaceCheck_ = nullptr;
    QFontComboBox* importFontCombo_ = nullptr;
    QFontComboBox* exportFontCombo_ = nullptr;
    QComboBox* exportVersionCombo_ = nullptr;
    // Font mapping tabs
    QListWidget* importMapList_ = nullptr;
    QListWidget* exportMapList_ = nullptr;
    // Color tabs
    QRadioButton* importColorDefaultRadio_ = nullptr;
    QRadioButton* importColorCustomRadio_ = nullptr;
    QComboBox* importColorMapCombo_ = nullptr;
    QTableWidget* importColorTable_ = nullptr;
    QCheckBox* importLinewidthCheck_ = nullptr;
    QCheckBox* importSingleColorCheck_ = nullptr;
    QSpinBox* importSingleColorSpin_ = nullptr;
    QRadioButton* exportColorDefaultRadio_ = nullptr;
    QRadioButton* exportColorCustomRadio_ = nullptr;
    QComboBox* exportColorMapCombo_ = nullptr;
    QTableWidget* exportColorTable_ = nullptr;
    QRadioButton* exportColorOnlyRadio_ = nullptr;
    QRadioButton* exportLinewidthOnlyRadio_ = nullptr;

    QWidget* buildDwgSettingsTab();
    QWidget* buildFontMapTab(bool isImport);
    QWidget* buildColorTab(bool isImport);
};

// ============================================================================
// ScaleImageDialog (REQ-PERS-006, DEC-14)
// Two-point calibration dialog showing live distance and scale factor preview.
// ============================================================================
class ScaleImageDialog : public QDialog {
    Q_OBJECT

public:
    explicit ScaleImageDialog(
        const irrigation::core::UnitSettings& units =
            irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric),
        const irrigation::core::Point2D& point1M = {0.0, 0.0},
        const irrigation::core::Point2D& point2M = {10.0, 0.0},
        QWidget* parent = nullptr);
    ~ScaleImageDialog() override = default;

    [[nodiscard]] irrigation::core::Point2D point1() const;
    [[nodiscard]] irrigation::core::Point2D point2() const;
    [[nodiscard]] double targetDistanceM() const;
    [[nodiscard]] double currentDistanceM() const;
    [[nodiscard]] double scaleFactor() const;

private slots:
    void updatePreview();

private:
    irrigation::core::UnitSettings units_;

    QDoubleSpinBox* p1XSpin_ = nullptr;
    QDoubleSpinBox* p1YSpin_ = nullptr;
    QDoubleSpinBox* p2XSpin_ = nullptr;
    QDoubleSpinBox* p2YSpin_ = nullptr;
    QDoubleSpinBox* targetDistanceSpin_ = nullptr;
    QLabel* currentDistanceLabel_ = nullptr;
    QLabel* scaleFactorLabel_ = nullptr;
    QDialogButtonBox* buttonBox_ = nullptr;
};

// ============================================================================
// RepairSummaryDialog (REQ-PERS-005)
// Displays counts for each repair category plus diagnostic table and [Copy].
// ============================================================================
class RepairSummaryDialog : public QDialog {
    Q_OBJECT

public:
    explicit RepairSummaryDialog(
        const irrigation::core::RepairReport& report,
        const irrigation::core::UnitSettings& units =
            irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric),
        QWidget* parent = nullptr);
    ~RepairSummaryDialog() override = default;

    [[nodiscard]] QString formattedSummaryText() const;

private slots:
    void onCopyClicked();

private:
    QString summaryText_;
    QTableWidget* diagnosticsTable_ = nullptr;
    QPushButton* copyButton_ = nullptr;
};

// ============================================================================
// UserToolsDialog
// Editable table of external user tools persisted via QSettings ("UserTools").
// ============================================================================
class UserToolsDialog : public QDialog {
    Q_OBJECT

public:
    explicit UserToolsDialog(
        const std::vector<irrigation::core::UserToolEntry>& tools = loadSavedTools(),
        QWidget* parent = nullptr);
    ~UserToolsDialog() override = default;

    [[nodiscard]] std::vector<irrigation::core::UserToolEntry> tools() const;

    [[nodiscard]] static std::vector<irrigation::core::UserToolEntry> loadSavedTools();
    static void saveTools(const std::vector<irrigation::core::UserToolEntry>& tools);

private slots:
    void onAddClicked();
    void onDeleteClicked();
    void onBrowseClicked();

private:
    void appendRow(const irrigation::core::UserToolEntry& entry);

    QTableWidget* toolsTable_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QPushButton* browseButton_ = nullptr;
};

}  // namespace irrigation::ui
