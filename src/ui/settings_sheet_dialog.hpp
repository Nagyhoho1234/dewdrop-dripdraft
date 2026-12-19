// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <vector>

#include <QColor>
#include <QDialog>
#include <QString>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/units.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;

namespace irrigation::ui {

enum class SettingsTab {
    Units = 0,
    IrrigationItems,
    IrrigationDesignSpecific,
    DesignDetails,
    Misc,
    Snap,
    GridOrigin,
    Layers,
    Drawing,
    Mouse,
    Names,
    Company,
    Client,
    Labels
};

struct SettingsSheetState {
    // Project-backed fields
    irrigation::core::ProjectMetadata metadata;
    irrigation::core::UnitSettings units =
        irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric);
    irrigation::core::WorkspaceSettings workspace;
    irrigation::core::AutoBackupSettings autoBackup;
    irrigation::core::DesignParameters designParameters;
    irrigation::core::LabelSettings labelSettings =
        irrigation::core::LabelSettings::createDefaults();
    std::vector<irrigation::core::Layer> layers;
    // Output only (filled by SettingsSheetDialog::state()): parallel to `layers`; for each
    // layer, the index it had in the state the dialog was opened with, or -1 for a layer
    // added in the dialog. Lets callers merge/rename by original identity.
    std::vector<int> layerOriginalIndex;

    // UI-level preferences
    bool fullCrosshairs = false;
    QColor cursorColor{0, 0, 0};
    bool circularCursorEnabled = false;
    double circularCursorRadiusM = 10.0;
    QColor rubberbandColor{0, 160, 0};
    QColor backgroundColor{255, 255, 255};
    QColor selectionColor{0, 160, 0};
    double zoomFactor = 2.0;
    bool orthoEnabled = false;
    double orthoAngleDeg = 0.0;

    // Mouse wheel modifier codes: 0 = None (Wheel), 1 = Shift, 2 = Control, 3 = Alt
    int zoomWheelMod = 0;
    bool zoomWheelReverse = false;
    int vScrollWheelMod = 1;
    bool vScrollWheelReverse = false;
    int hScrollWheelMod = 2;
    bool hScrollWheelReverse = false;
    bool showScrollBars = true;
    bool multiselect = false;

    // Auto-naming templates
    std::string zoneNameTemplate = "Zone no. ~";
    int zoneNameStart = 1;
    std::string supplyNameTemplate = "Supply no. ~";
    int supplyNameStart = 1;
    std::string areaNameTemplate = "Area ~";
    int areaNameStart = 1;

    // Irrigation - Design Specific defaults
    double defaultLateralLineWidth = 1.0;
    double defaultMainlineLineWidth = 3.0;
    double defaultZonePipeLineWidth = 2.0;
    double defaultWireLineWidth = 1.0;
    bool createWettedRadii = true;
    bool rotateWettedRadiiIndependently = true;

    // Snap / Running Snaps preferences
    bool showSnapAperture = false;
    bool showSnapPreview = true;
    QColor snapPreviewColor{0, 180, 0};
    bool runningSnapsEnabled = true;
    std::vector<irrigation::core::SnapMode> runningSnapModes = {
        irrigation::core::SnapMode::Endpoint,
        irrigation::core::SnapMode::Midpoint,
        irrigation::core::SnapMode::Intersection,
        irrigation::core::SnapMode::Center
    };
    double percentSnapValue = 50.0;

    // Drawing display toggles
    bool displayHatches = true;
    bool displayFills = true;
    bool displayLineTypes = true;
    bool displayLineWidths = true;

    // Paths
    QString drawingSymbolsPath;
    QString plotLayoutPath;
    QString designsPath;
    QString reportsPath;
    QString catalogPath;

    // Connection / cut pipe tolerances
    double cutPipeToleranceMm = 2.0;
    double cutPipeLengthFactor = 0.005;
    double valveConnectorToleranceM = 0.10;

    // Misc object info flags
    bool debugObjectInfo = false;
    bool hydraulicObjectInfo = true;

    // Default snap behavior for Snap tab
    irrigation::core::DefaultSnapBehavior defaultSnapMode =
        irrigation::core::DefaultSnapBehavior::Connect;
};

// ============================================================================
// RunningSnapsDialog (DIALOGS_AND_CONTROLS.md Â§4.1 tab 6)
// ============================================================================
class RunningSnapsDialog : public QDialog {
    Q_OBJECT

public:
    explicit RunningSnapsDialog(
        bool runningSnapsEnabled,
        const std::vector<irrigation::core::SnapMode>& activeModes,
        double percentValue,
        bool showAperture,
        bool showPreview,
        const QColor& previewColor,
        QWidget* parent = nullptr);
    ~RunningSnapsDialog() override = default;

    [[nodiscard]] bool runningSnapsEnabled() const;
    [[nodiscard]] std::vector<irrigation::core::SnapMode> activeSnapModes() const;
    [[nodiscard]] double percentSnapValue() const;
    [[nodiscard]] bool showAperture() const;
    [[nodiscard]] bool showPreview() const;
    [[nodiscard]] QColor previewColor() const;

private slots:
    void onEnableAllClicked();
    void onPickPreviewColor();

private:
    void updateColorButton(QPushButton* button, const QColor& color);

    QCheckBox* endPtCheck_ = nullptr;
    QCheckBox* objectCheck_ = nullptr;
    QCheckBox* midpointCheck_ = nullptr;
    QCheckBox* intersectionCheck_ = nullptr;
    QCheckBox* percentCheck_ = nullptr;
    QDoubleSpinBox* percentSpin_ = nullptr;
    QCheckBox* perpendicularCheck_ = nullptr;
    QCheckBox* tangentCheck_ = nullptr;
    QCheckBox* centerCheck_ = nullptr;
    QCheckBox* quadrantCheck_ = nullptr;

    QCheckBox* masterEnabledCheck_ = nullptr;
    QCheckBox* showApertureCheck_ = nullptr;
    QCheckBox* showPreviewCheck_ = nullptr;
    QPushButton* previewColorButton_ = nullptr;
    QColor previewColor_{0, 180, 0};
};

// ============================================================================
// SettingsSheetDialog (DIALOGS_AND_CONTROLS.md Â§4.1)
// Unified 14-tab Settings Property Sheet.
// ============================================================================
class SettingsSheetDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsSheetDialog(
        const SettingsSheetState& initialState,
        SettingsTab initialTab = SettingsTab::Units,
        QWidget* parent = nullptr);
    ~SettingsSheetDialog() override = default;

    void openTab(SettingsTab tab);
    [[nodiscard]] SettingsTab currentTab() const;
    [[nodiscard]] SettingsSheetState state() const;
    [[nodiscard]] QPushButton* saveAsDefaultsButton() const;

    static void loadSavedUiPreferences(SettingsSheetState& state);
    // Persists the UI-level preferences to the same QSettings group that
    // loadSavedUiPreferences() reads ("SettingsSheetUiDefaults").
    static void saveUiPreferences(const SettingsSheetState& state);
    static bool isSystemScopedTab(SettingsTab tab) noexcept;

private slots:
    void onTabChanged(int index);
    void onMetricPresetClicked();
    void onUsPresetClicked();
    void onOpenRunningSnaps();
    void onAddLayerRow();
    void onRemoveLayerRow();
    void onMouseWheelConfigChanged();
    void onSaveAsDefaultsClicked();
    void onRestoreDefaultsClicked();
    void onHelpClicked();
    void onAcceptClicked();

private:
    QWidget* buildUnitsTab();
    QWidget* buildIrrigationItemsTab();
    QWidget* buildIrrigationDesignSpecificTab();
    QWidget* buildDesignDetailsTab();
    QWidget* buildMiscTab();
    QWidget* buildSnapTab();
    QWidget* buildGridOriginTab();
    QWidget* buildLayersTab();
    QWidget* buildDrawingTab();
    QWidget* buildMouseTab();
    QWidget* buildNamesTab();
    QWidget* buildCompanyTab();
    QWidget* buildClientTab();
    QWidget* buildLabelsTab();

    void applyStateToWidgets(const SettingsSheetState& state);
    [[nodiscard]] SettingsSheetState readStateFromWidgets() const;
    [[nodiscard]] bool validateMouseBindings(QString& outError) const;
    void updateSaveAsDefaultsState();
    void populateLayersTable(const std::vector<irrigation::core::Layer>& layers);
    void populateLabelsTable(const irrigation::core::LabelSettings& labelSettings);
    void browseDirectoryInto(QLineEdit* target, const QString& title);
    void browseFileInto(QLineEdit* target, const QString& title, const QString& filter);
    void bindColorButton(QPushButton* button, QColor* storage, const QString& dialogTitle);
    void updateColorSwatch(QPushButton* button, const QColor& color);

    SettingsSheetState state_;

    QTabWidget* tabWidget_ = nullptr;
    QPushButton* restoreDefaultsButton_ = nullptr;
    QPushButton* saveAsDefaultsButton_ = nullptr;
    bool companyDirty_ = false;
    QPushButton* okButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* helpButton_ = nullptr;

    // 1. Units tab
    QComboBox* outletFlowUnitCombo_ = nullptr;
    QComboBox* flowUnitCombo_ = nullptr;
    QComboBox* pressureUnitCombo_ = nullptr;
    QComboBox* volumeUnitCombo_ = nullptr;
    QComboBox* distanceUnitCombo_ = nullptr;
    QComboBox* elevationUnitCombo_ = nullptr;
    QComboBox* angleUnitCombo_ = nullptr;
    QComboBox* importCadUnitCombo_ = nullptr;
    QComboBox* flowPerLenUnitCombo_ = nullptr;
    QComboBox* velocityUnitCombo_ = nullptr;
    QComboBox* areaUnitCombo_ = nullptr;
    QComboBox* diameterUnitCombo_ = nullptr;
    QComboBox* depthUnitCombo_ = nullptr;
    QComboBox* precipUnitCombo_ = nullptr;
    QComboBox* paperUnitCombo_ = nullptr;
    QSpinBox* decimalPlacesSpin_ = nullptr;

    // 2. Irrigation Items tab (system-scoped)
    QDoubleSpinBox* autoheadMinPctSpin_ = nullptr;
    QDoubleSpinBox* autoheadMaxPctSpin_ = nullptr;
    QCheckBox* simplifyContoursCheck_ = nullptr;
    QDoubleSpinBox* contourTolSpin_ = nullptr;
    QLineEdit* dbSymbolsPathEdit_ = nullptr;

    // 3. Irrigation - Design Specific tab
    QLineEdit* catalogPathEdit_ = nullptr;
    QCheckBox* createWettedRadiiCheck_ = nullptr;
    QCheckBox* rotateWettedRadiiCheck_ = nullptr;
    QDoubleSpinBox* lateralLineWidthSpin_ = nullptr;
    QDoubleSpinBox* mainlineLineWidthSpin_ = nullptr;
    QDoubleSpinBox* zonePipeLineWidthSpin_ = nullptr;
    QDoubleSpinBox* wireLineWidthSpin_ = nullptr;

    // 4. Design Details tab
    QLineEdit* ddSiteTitleEdit_ = nullptr;
    QLineEdit* ddDateEdit_ = nullptr;
    QLineEdit* ddDescriptionEdit_ = nullptr;
    QPlainTextEdit* ddNotesEdit_ = nullptr;
    QLineEdit* ddRepNameEdit_ = nullptr;
    QLineEdit* ddRepCompanyEdit_ = nullptr;
    QLineEdit* ddJobAddressEdit_ = nullptr;
    QLineEdit* ddQuoteNumberEdit_ = nullptr;
    QLineEdit* ddApprovalDateEdit_ = nullptr;
    QLineEdit* ddStartDateEdit_ = nullptr;
    QLineEdit* ddEndDateEdit_ = nullptr;
    QDoubleSpinBox* ddLaborHoursSpin_ = nullptr;
    QDoubleSpinBox* ddMileageSpin_ = nullptr;

    // 5. Misc tab
    QLineEdit* miscSignatoryEdit_ = nullptr;
    QLineEdit* miscSignatoryTitleEdit_ = nullptr;
    QLineEdit* miscDesignerEdit_ = nullptr;
    QRadioButton* designSizeSmallRadio_ = nullptr;
    QRadioButton* designSizeMediumRadio_ = nullptr;
    QRadioButton* designSizeLargeRadio_ = nullptr;
    QDoubleSpinBox* baseSymbolSizeSpin_ = nullptr;
    QCheckBox* debugObjectInfoCheck_ = nullptr;
    QCheckBox* hydraulicObjectInfoCheck_ = nullptr;
    QCheckBox* autoBackupEnabledCheck_ = nullptr;
    QSpinBox* autoBackupIntervalSpin_ = nullptr;
    QSpinBox* autoBackupRetentionSpin_ = nullptr;
    QLineEdit* autoBackupDirEdit_ = nullptr;

    // 6. Snap tab (system-scoped)
    QRadioButton* snapConnectRadio_ = nullptr;
    QRadioButton* snapPlaceRadio_ = nullptr;
    QRadioButton* snapGridRadio_ = nullptr;
    QPushButton* runningSnapsButton_ = nullptr;
    QLabel* runningSnapsSummaryLabel_ = nullptr;
    QDoubleSpinBox* snapToleranceMmSpin_ = nullptr;
    QDoubleSpinBox* minSnapToleranceMSpin_ = nullptr;
    QDoubleSpinBox* maxSnapToleranceMSpin_ = nullptr;
    QDoubleSpinBox* cutPipeToleranceMmSpin_ = nullptr;
    QDoubleSpinBox* cutPipeLengthFactorSpin_ = nullptr;
    QDoubleSpinBox* valveConnectorTolMSpin_ = nullptr;

    // Running snaps sub-dialog state
    bool runningSnapsEnabled_ = true;
    std::vector<irrigation::core::SnapMode> runningSnapModes_;
    double percentSnapValue_ = 50.0;
    bool showSnapAperture_ = false;
    bool showSnapPreview_ = true;
    QColor snapPreviewColor_{0, 180, 0};

    // 7. Grid/Origin tab
    QCheckBox* displayGridCheck_ = nullptr;
    QDoubleSpinBox* gridSpacingXSpin_ = nullptr;
    QDoubleSpinBox* gridSpacingYSpin_ = nullptr;
    QDoubleSpinBox* gridOriginXSpin_ = nullptr;
    QDoubleSpinBox* gridOriginYSpin_ = nullptr;
    QCheckBox* userOriginEnabledCheck_ = nullptr;
    QDoubleSpinBox* userOriginXSpin_ = nullptr;
    QDoubleSpinBox* userOriginYSpin_ = nullptr;

    // 8. Layers tab
    QTableWidget* layersTable_ = nullptr;
    std::vector<irrigation::core::Layer> originalLayers_;
    QPushButton* addLayerButton_ = nullptr;
    QPushButton* removeLayerButton_ = nullptr;

    // 9. Drawing tab (system-scoped)
    QCheckBox* displayHatchesCheck_ = nullptr;
    QCheckBox* displayFillsCheck_ = nullptr;
    QCheckBox* displayLineTypesCheck_ = nullptr;
    QCheckBox* displayLineWidthsCheck_ = nullptr;
    QRadioButton* fullCrosshairsRadio_ = nullptr;
    QRadioButton* smallCrossRadio_ = nullptr;
    QPushButton* cursorColorButton_ = nullptr;
    QCheckBox* circularCursorCheck_ = nullptr;
    QDoubleSpinBox* circularCursorRadiusSpin_ = nullptr;
    QCheckBox* orthoEnabledCheck_ = nullptr;
    QDoubleSpinBox* orthoAngleSpin_ = nullptr;
    QPushButton* rubberbandColorButton_ = nullptr;
    QPushButton* backgroundColorButton_ = nullptr;
    QPushButton* selectionColorButton_ = nullptr;
    QDoubleSpinBox* zoomFactorSpin_ = nullptr;
    QLineEdit* plotLayoutPathEdit_ = nullptr;
    QLineEdit* designsPathEdit_ = nullptr;
    QLineEdit* reportsPathEdit_ = nullptr;

    QColor cursorColor_{0, 0, 0};
    QColor rubberbandColor_{0, 160, 0};
    QColor backgroundColor_{255, 255, 255};
    QColor selectionColor_{0, 160, 0};

    // 10. Mouse tab
    QComboBox* zoomWheelModCombo_ = nullptr;
    QCheckBox* zoomWheelReverseCheck_ = nullptr;
    QComboBox* vScrollWheelModCombo_ = nullptr;
    QCheckBox* vScrollWheelReverseCheck_ = nullptr;
    QComboBox* hScrollWheelModCombo_ = nullptr;
    QCheckBox* hScrollWheelReverseCheck_ = nullptr;
    QCheckBox* showScrollBarsCheck_ = nullptr;
    QCheckBox* multiselectCheck_ = nullptr;
    QLabel* mouseErrorLabel_ = nullptr;

    // 11. Names tab
    QLineEdit* zoneTemplateEdit_ = nullptr;
    QSpinBox* zoneStartSpin_ = nullptr;
    QLineEdit* supplyTemplateEdit_ = nullptr;
    QSpinBox* supplyStartSpin_ = nullptr;
    QLineEdit* areaTemplateEdit_ = nullptr;
    QSpinBox* areaStartSpin_ = nullptr;

    // 12. Company tab
    QLineEdit* companyNameEdit_ = nullptr;
    QPlainTextEdit* companyAddressEdit_ = nullptr;
    QLineEdit* companyPhoneEdit_ = nullptr;
    QLineEdit* companyFaxEdit_ = nullptr;
    QLineEdit* companyBranchEdit_ = nullptr;

    // 13. Client tab
    QLineEdit* clientNameEdit_ = nullptr;
    QLineEdit* clientContactEdit_ = nullptr;
    QPlainTextEdit* clientAddressEdit_ = nullptr;
    QLineEdit* clientPhoneEdit_ = nullptr;
    QLineEdit* clientFaxEdit_ = nullptr;

    // 14. Labels tab
    QTableWidget* labelsTable_ = nullptr;
    QCheckBox* combinePipeLabelsCheck_ = nullptr;
    QDoubleSpinBox* combineAngleTolSpin_ = nullptr;
    QCheckBox* checkLabelLengthCheck_ = nullptr;
    QDoubleSpinBox* moveToleranceSpin_ = nullptr;
};

}  // namespace irrigation::ui
