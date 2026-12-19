// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <QColor>
#include <QDialog>
#include <QString>

#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QMenuBar;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QTextBrowser;

namespace irrigation::ui {

// ============================================================================
// DesignParametersDialog (REQ-CMD-020)
// Three tabs: Hydraulic, Economic, Analysis.
// No unverified compatibility toggles are exposed.
// ============================================================================
class DesignParametersDialog : public QDialog {
    Q_OBJECT

public:
    explicit DesignParametersDialog(
        const irrigation::core::DesignParameters& params,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~DesignParametersDialog() override = default;

    [[nodiscard]] irrigation::core::DesignParameters designParameters() const;

    static irrigation::core::DesignParameters loadSavedDefaults();

private slots:
    void onSaveDefaultsClicked();
    void onRestoreDefaultsClicked();
    void onAcceptClicked();

private:
    void applyParametersToWidgets(const irrigation::core::DesignParameters& params);
    [[nodiscard]] irrigation::core::DesignParameters readParametersFromWidgets() const;

    irrigation::core::UnitSettings units_;
    irrigation::core::DesignParameters params_;

    QTabWidget* tabWidget_ = nullptr;

    // Hydraulic tab
    QDoubleSpinBox* maxZoneVelocitySpin_ = nullptr;
    QDoubleSpinBox* maxMainlineVelocitySpin_ = nullptr;
    QSpinBox* maxVelocityIterationsSpin_ = nullptr;

    // Economic tab
    QComboBox* pricingTypeCombo_ = nullptr;
    QDoubleSpinBox* wholesaleMarginSpin_ = nullptr;
    QDoubleSpinBox* retailDiscountSpin_ = nullptr;

    // Analysis tab
    QDoubleSpinBox* mainlineFactorSpin_ = nullptr;
    QDoubleSpinBox* demGridSizeSpin_ = nullptr;
    QSpinBox* maxContoursSpin_ = nullptr;
    QDoubleSpinBox* contourToleranceSpin_ = nullptr;
    QDoubleSpinBox* autoheadMinSpacingSpin_ = nullptr;
    QDoubleSpinBox* autoheadMaxSpacingSpin_ = nullptr;
};

// ============================================================================
// ZoneRunTimesDialog (REQ-CMD-020, REQ-WF-001 Step 5c)
// ============================================================================
struct ZoneRunTimeEntry {
    irrigation::core::EntityId controlValveId = irrigation::core::kInvalidEntityId;
    QString zoneName;
    irrigation::core::RunTimeDuration runTime;
};

class ZoneRunTimesDialog : public QDialog {
    Q_OBJECT

public:
    explicit ZoneRunTimesDialog(
        const std::vector<ZoneRunTimeEntry>& entries,
        QWidget* parent = nullptr);
    ~ZoneRunTimesDialog() override = default;

    [[nodiscard]] std::map<irrigation::core::EntityId, irrigation::core::RunTimeDuration>
    zoneRunTimes() const;

    [[nodiscard]] static bool parseRunTime(
        const QString& text,
        irrigation::core::RunTimeDuration& outDuration);
    [[nodiscard]] static QString formatRunTime(
        const irrigation::core::RunTimeDuration& duration);

private slots:
    void onAcceptClicked();

private:
    std::vector<ZoneRunTimeEntry> entries_;
    std::map<irrigation::core::EntityId, irrigation::core::RunTimeDuration> runTimes_;

    QTableWidget* table_ = nullptr;
    QLabel* errorLabel_ = nullptr;
};

// ============================================================================
// ViewErrorsDialog (REQ-CMD-021)
// ============================================================================
class ViewErrorsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ViewErrorsDialog(
        const std::vector<irrigation::core::Diagnostic>& diagnostics,
        const irrigation::core::UnitSettings& units,
        bool userOriginEnabled = false,
        const irrigation::core::Point2D& userOrigin = {},
        QWidget* parent = nullptr);
    ~ViewErrorsDialog() override = default;

    void setSeverityFilter(int filterIndex);
    [[nodiscard]] int visibleRowCount() const;
    [[nodiscard]] QString formattedText() const;
    void copyToClipboard() const;

signals:
    void navigateToLocation(const irrigation::core::Point2D& worldPoint);

private slots:
    void onFilterChanged(int index);
    void onCopyClicked();
    void onCellDoubleClicked(int row, int column);

private:
    void populateTable();

    std::vector<irrigation::core::Diagnostic> diagnostics_;
    std::vector<std::size_t> visibleIndices_;
    irrigation::core::UnitSettings units_;
    bool userOriginEnabled_ = false;
    irrigation::core::Point2D userOrigin_{0.0, 0.0};

    QComboBox* filterCombo_ = nullptr;
    QTableWidget* table_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
};

// ============================================================================
// ReportSettingsDialog (REQ-CMD-021)
// ============================================================================
class ReportSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ReportSettingsDialog(
        const irrigation::core::PressureLimitMarkerSettings& initialSettings,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~ReportSettingsDialog() override = default;

    [[nodiscard]] irrigation::core::PressureLimitMarkerSettings settings() const;

private slots:
    void onPickMinColor();
    void onPickMaxColor();
    void onPickBackgroundColor();
    void onAcceptClicked();

private:
    void updateColorButton(QPushButton* button, const QColor& color);

    irrigation::core::UnitSettings units_;
    irrigation::core::PressureLimitMarkerSettings settings_;

    QCheckBox* showBorderCheck_ = nullptr;
    QCheckBox* fillBackgroundCheck_ = nullptr;
    QPushButton* minColorButton_ = nullptr;
    QPushButton* maxColorButton_ = nullptr;
    QPushButton* bgColorButton_ = nullptr;
    QLineEdit* targetLayerEdit_ = nullptr;
    QDoubleSpinBox* offsetWorldSpin_ = nullptr;
    QSpinBox* printerPageLengthSpin_ = nullptr;
    QComboBox* borderTypeCombo_ = nullptr;
    QCheckBox* minPressureCheck_ = nullptr;
    QCheckBox* maxPressureCheck_ = nullptr;
    QComboBox* symbolSizeCombo_ = nullptr;

    QColor minColor_;
    QColor maxColor_;
    QColor bgColor_;
};

// ============================================================================
// ReportViewerDialog (REQ-CMD-021)
// ============================================================================
class ReportViewerDialog : public QDialog {
    Q_OBJECT

public:
    explicit ReportViewerDialog(
        const irrigation::core::Project& project,
        const irrigation::core::HydraulicDesignReport& designReport,
        irrigation::core::HydraulicReportKind initialKind =
            irrigation::core::HydraulicReportKind::DesignSummary,
        const irrigation::core::IHydraulicReportGenerator* generator = nullptr,
        QWidget* parent = nullptr);
    ~ReportViewerDialog() override = default;

    // Non-modal programmatic helpers
    void setReportKind(irrigation::core::HydraulicReportKind kind);
    [[nodiscard]] irrigation::core::HydraulicReportKind reportKind() const;
    [[nodiscard]] bool exportToFile(
        irrigation::core::ReportExportFormat format,
        const QString& filePath) const;
    [[nodiscard]] QString currentHtml() const;
    [[nodiscard]] QString currentPlainText() const;
    [[nodiscard]] const irrigation::core::GeneratedReport& currentReport() const;
    [[nodiscard]] QString lastError() const;

private slots:
    void onKindComboChanged(int index);
    void onPrintClicked();
    void onPreviewClicked();
    void onPreviewModeToggled(bool checked);
    void onJumpPageClicked();
    void onSetFontClicked();
    void onCopyClicked();
    void onSaveAsClicked();
    void updateFooterStatus();

private:
    void rebuildReport();
    [[nodiscard]] int totalRecordCount() const;
    [[nodiscard]] int totalPageCount() const;
    [[nodiscard]] static irrigation::core::ReportExportFormat formatFromFileName(
        const QString& filePath);

    irrigation::core::Project project_;
    irrigation::core::HydraulicDesignReport designReport_;
    std::unique_ptr<irrigation::core::IHydraulicReportGenerator> ownedGenerator_;
    const irrigation::core::IHydraulicReportGenerator* generator_ = nullptr;

    irrigation::core::HydraulicReportKind currentKind_ =
        irrigation::core::HydraulicReportKind::DesignSummary;
    irrigation::core::GeneratedReport currentReport_;
    QString currentHtml_;
    QString currentPlainText_;
    mutable QString lastError_;
    int currentPage_ = 1;

    QMenuBar* menuBar_ = nullptr;
    QAction* previewAction_ = nullptr;
    QComboBox* kindCombo_ = nullptr;
    QTextBrowser* reportBrowser_ = nullptr;
    QPushButton* printButton_ = nullptr;
    QPushButton* previewButton_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* saveAsButton_ = nullptr;
    QLabel* pageStatusLabel_ = nullptr;
    QLabel* lastPageStatusLabel_ = nullptr;
    QLabel* recordsStatusLabel_ = nullptr;
};

}  // namespace irrigation::ui
