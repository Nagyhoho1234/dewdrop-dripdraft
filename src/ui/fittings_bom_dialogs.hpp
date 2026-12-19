// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;
class QTextBrowser;

namespace irrigation::ui {

// ============================================================================
// ShowFittingsDialog (REQ-CMD-011, REQ-CALC-006)
// Single entity [Show Fittings] editor displaying entity UID/type, any fitting
// selection error for that entity, and an editable list of SelectedFittingRecord.
// ============================================================================
class ShowFittingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ShowFittingsDialog(
        irrigation::core::EntityId entityId,
        irrigation::core::EntityType entityType,
        const std::vector<irrigation::core::SelectedFittingRecord>& fittings,
        const QString& fittingError = {},
        QWidget* parent = nullptr);
    ~ShowFittingsDialog() override = default;

    void setFittings(const std::vector<irrigation::core::SelectedFittingRecord>& fittings);
    [[nodiscard]] std::vector<irrigation::core::SelectedFittingRecord> fittings() const;
    [[nodiscard]] QString fittingError() const;

private slots:
    void onAddClicked();
    void onReplaceClicked();
    void onDeleteClicked();
    void onSelectionChanged();
    void onAcceptClicked();

private:
    irrigation::core::EntityId entityId_ = irrigation::core::kInvalidEntityId;
    irrigation::core::EntityType entityType_ = irrigation::core::EntityType::HydraulicJunction;
    QString fittingError_;
    std::vector<irrigation::core::SelectedFittingRecord> fittings_;

    QLabel* entityUidLabel_ = nullptr;
    QLabel* entityTypeLabel_ = nullptr;
    QLabel* fittingErrorLabel_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLineEdit* itemIdEdit_ = nullptr;
    QSpinBox* quantitySpin_ = nullptr;
    QLineEdit* noteEdit_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* replaceButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
};

// ============================================================================
// BatchChangeFittingsDialog (REQ-CMD-011, REQ-CALC-006)
// Batch override dialog supporting All Fittings, Exact Errors, and Bend Angle Range.
// ============================================================================
class BatchChangeFittingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit BatchChangeFittingsDialog(
        const irrigation::core::BatchFittingFilter& initialFilter = {},
        const std::vector<irrigation::core::SelectedFittingRecord>& initialFittings = {},
        QWidget* parent = nullptr);
    ~BatchChangeFittingsDialog() override = default;

    void setFilter(const irrigation::core::BatchFittingFilter& filter);
    [[nodiscard]] irrigation::core::BatchFittingFilter filter() const;

    void setReplacementFittings(
        const std::vector<irrigation::core::SelectedFittingRecord>& fittings);
    [[nodiscard]] std::vector<irrigation::core::SelectedFittingRecord>
    replacementFittings() const;

private slots:
    void onModeChanged(int index);
    void onAddClicked();
    void onReplaceClicked();
    void onDeleteClicked();
    void onSelectionChanged();
    void onAcceptClicked();

private:
    void updateFilterFieldStates();

    irrigation::core::BatchFittingFilter filter_;
    std::vector<irrigation::core::SelectedFittingRecord> replacementFittings_;

    QComboBox* modeCombo_ = nullptr;
    QLineEdit* exactErrorEdit_ = nullptr;
    QDoubleSpinBox* minAngleSpin_ = nullptr;
    QDoubleSpinBox* maxAngleSpin_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLineEdit* itemIdEdit_ = nullptr;
    QSpinBox* quantitySpin_ = nullptr;
    QLineEdit* noteEdit_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* replaceButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QLabel* errorLabel_ = nullptr;
};

// ============================================================================
// PipeFittingMatchDialog (REQ-DOM-014, REQ-CMD-020)
// Editable table for Project::catalog.pipeFittingMatches.
// ============================================================================
class PipeFittingMatchDialog : public QDialog {
    Q_OBJECT

public:
    explicit PipeFittingMatchDialog(
        const std::vector<irrigation::core::PipeFittingMatchEntry>& entries,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~PipeFittingMatchDialog() override = default;

    [[nodiscard]] std::vector<irrigation::core::PipeFittingMatchEntry> entries() const;

private slots:
    void onAddRowClicked();
    void onDeleteRowClicked();
    void onAcceptClicked();

private:
    void appendRow(const irrigation::core::PipeFittingMatchEntry& entry);

    irrigation::core::UnitSettings units_;
    std::vector<irrigation::core::PipeFittingMatchEntry> entries_;

    QTableWidget* table_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QLabel* errorLabel_ = nullptr;
};

// ============================================================================
// SupplierMultipliersDialog (REQ-DOM-015, REQ-CMD-021, REQ-LIM-001)
// Editable table for Project::catalog.supplierMultipliers (up to 260 rows).
// ============================================================================
class SupplierMultipliersDialog : public QDialog {
    Q_OBJECT

public:
    static constexpr int kMaxSupplierMultipliers = 260;

    explicit SupplierMultipliersDialog(
        const std::vector<irrigation::core::SupplierMultiplierEntry>& entries,
        QWidget* parent = nullptr);
    ~SupplierMultipliersDialog() override = default;

    [[nodiscard]] std::vector<irrigation::core::SupplierMultiplierEntry> entries() const;

private slots:
    void onAddRowClicked();
    void onDeleteRowClicked();
    void onTableItemChanged(QTableWidgetItem* item);
    void onAcceptClicked();

private:
    void appendRow(const irrigation::core::SupplierMultiplierEntry& entry);
    void updateRowCountUi();

    bool populating_ = false;
    std::vector<irrigation::core::SupplierMultiplierEntry> entries_;

    QTableWidget* table_ = nullptr;
    QLabel* countLabel_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QLabel* errorLabel_ = nullptr;
};

// ============================================================================
// CostingReportOptionsDialog (REQ-CMD-021, REQ-CALC-007)
// Checkboxes for all 10 component group inclusions + Usage X assembly expansion.
// ============================================================================
class CostingReportOptionsDialog : public QDialog {
    Q_OBJECT

public:
    explicit CostingReportOptionsDialog(
        const irrigation::core::CostingReportOptions& options,
        QWidget* parent = nullptr);
    ~CostingReportOptionsDialog() override = default;

    [[nodiscard]] irrigation::core::CostingReportOptions options() const;

private slots:
    void onAcceptClicked();

private:
    void applyOptionsToWidgets(const irrigation::core::CostingReportOptions& options);

    irrigation::core::CostingReportOptions options_;

    QCheckBox* includePipesCheck_ = nullptr;
    QCheckBox* includeValvesCheck_ = nullptr;
    QCheckBox* includeOutletsCheck_ = nullptr;
    QCheckBox* includeNozzlesCheck_ = nullptr;
    QCheckBox* includeOutletConnectorsCheck_ = nullptr;
    QCheckBox* includeFittingsCheck_ = nullptr;
    QCheckBox* includeElectricalCheck_ = nullptr;
    QCheckBox* includeMiscellaneousCheck_ = nullptr;
    QCheckBox* includeFittingErrorsCheck_ = nullptr;
    QCheckBox* expandUsageXCheck_ = nullptr;
};

// ============================================================================
// BomReportViewerDialog (REQ-CMD-021, REQ-CALC-007)
// Viewer for all 5 BomReportKind values with HTML preview, pricing basis header,
// grand total label for BomWithCosts, Print, Preview, Copy, and Save As.
// ============================================================================
class BomReportViewerDialog : public QDialog {
    Q_OBJECT

public:
    explicit BomReportViewerDialog(
        const irrigation::core::Project& project,
        irrigation::core::BomReportKind initialKind = irrigation::core::BomReportKind::Bom,
        const irrigation::core::CostingReportOptions& costingOptions = {},
        const irrigation::core::FittingSelectionReport* fittingReport = nullptr,
        const irrigation::core::IBomCostingEngine* bomEngine = nullptr,
        const irrigation::core::IHydraulicReportGenerator* reportGenerator = nullptr,
        QWidget* parent = nullptr);
    ~BomReportViewerDialog() override = default;

    // Non-modal programmatic helpers
    void setBomKind(irrigation::core::BomReportKind kind);
    [[nodiscard]] irrigation::core::BomReportKind bomKind() const;
    [[nodiscard]] bool exportToFile(
        irrigation::core::ReportExportFormat format,
        const QString& filePath) const;
    [[nodiscard]] QString currentHtml() const;
    [[nodiscard]] QString currentPlainText() const;
    [[nodiscard]] const std::optional<irrigation::core::BomReportResult>& currentResult() const;
    [[nodiscard]] QString lastError() const;

private slots:
    void onKindComboChanged(int index);
    void onPrintClicked();
    void onPreviewClicked();
    void onCopyClicked();
    void onSaveAsClicked();

private:
    void rebuildReport();
    [[nodiscard]] static irrigation::core::ReportExportFormat formatFromFileName(
        const QString& filePath);

    irrigation::core::Project project_;
    irrigation::core::CostingReportOptions costingOptions_;
    std::optional<irrigation::core::FittingSelectionReport> fittingReport_;

    std::unique_ptr<irrigation::core::IBomCostingEngine> ownedBomEngine_;
    const irrigation::core::IBomCostingEngine* bomEngine_ = nullptr;
    std::unique_ptr<irrigation::core::IHydraulicReportGenerator> ownedReportGenerator_;
    const irrigation::core::IHydraulicReportGenerator* reportGenerator_ = nullptr;

    irrigation::core::BomReportKind currentKind_ = irrigation::core::BomReportKind::Bom;
    std::optional<irrigation::core::BomReportResult> currentResult_;
    QString currentHtml_;
    QString currentPlainText_;
    mutable QString lastError_;

    QComboBox* kindCombo_ = nullptr;
    QLabel* pricingBasisLabel_ = nullptr;
    QLabel* grandTotalLabel_ = nullptr;
    QTextBrowser* reportBrowser_ = nullptr;
    QPushButton* printButton_ = nullptr;
    QPushButton* previewButton_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* saveAsButton_ = nullptr;
};

}  // namespace irrigation::ui
