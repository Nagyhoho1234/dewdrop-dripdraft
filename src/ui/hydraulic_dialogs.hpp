// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <string>
#include <vector>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/units.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace irrigation::ui {

enum class CatalogItemStatus {
    Active,
    Disabled,
    Missing
};

// Opens a clean multi-line dialog editing userAttributes.
// Returns true if accepted (and updates inOutAttrs).
bool editUserAttributesDialog(std::string& inOutAttrs,
                              const QString& entityLabel,
                              QWidget* parent = nullptr);

// Opens a read-only dialog displaying selectedFittings with catalog lookup.
void showFittingsDialog(
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings,
    const irrigation::core::CatalogSnapshot* catalog,
    const QString& entityLabel,
    QWidget* parent = nullptr);

// Applies DIALOGS_AND_CONTROLS.md §1 status color coding to currentId in combo:
//   Bold Black = active & enabled (usageCode non-empty and not "N")
//   Bold Green = present in catalog but disabled/blank usageCode
//   Bold Red   = missing from active catalog
CatalogItemStatus applyCatalogComboStatusColoring(
    QComboBox* combo,
    const irrigation::core::CatalogSnapshot& catalog,
    irrigation::core::CatalogGroup group,
    const irrigation::core::CatalogItemId& currentId);

class WaterSupplyDialog : public QDialog {
    Q_OBJECT

public:
    explicit WaterSupplyDialog(
        const irrigation::core::UnitSettings& units,
        const irrigation::core::WaterSupplyEntity& initial = {},
        QWidget* parent = nullptr);
    ~WaterSupplyDialog() override = default;

    [[nodiscard]] irrigation::core::WaterSupplyEntity waterSupplyEntity() const;

private slots:
    void onAcceptClicked();
    void onAttributesClicked();

private:
    irrigation::core::UnitSettings units_;
    irrigation::core::WaterSupplyEntity entity_;
    std::string userAttributes_;

    QLineEdit* nameEdit_ = nullptr;
    QDoubleSpinBox* headSpin_ = nullptr;
    QDoubleSpinBox* staticHeadSpin_ = nullptr;
    QDoubleSpinBox* maxFlowSpin_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class ControlValveDialog : public QDialog {
    Q_OBJECT

public:
    explicit ControlValveDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::ControlValveEntity& initial = {},
        QWidget* parent = nullptr);
    ~ControlValveDialog() override = default;

    [[nodiscard]] irrigation::core::ControlValveEntity controlValveEntity() const;

private slots:
    void onAcceptClicked();
    void onAttributesClicked();
    void onShowFittingsClicked();

private:
    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::ControlValveEntity entity_;
    std::string userAttributes_;

    QComboBox* valveCombo_ = nullptr;
    QLineEdit* zoneNameEdit_ = nullptr;
    QComboBox* pipeTypeCombo_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QPushButton* showFittingsButton_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class OutletDialog : public QDialog {
    Q_OBJECT

public:
    explicit OutletDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::OutletEntity& initial = {},
        QWidget* parent = nullptr);
    ~OutletDialog() override = default;

    [[nodiscard]] irrigation::core::OutletEntity outletEntity() const;

    // Non-modal inspection helpers for UI tests
    [[nodiscard]] double pressureM() const;
    [[nodiscard]] double flowLh() const;
    [[nodiscard]] double radiusM() const;
    [[nodiscard]] double intensityMmh() const;
    [[nodiscard]] bool isWarningVisible() const;

private slots:
    void onOutletChanged(int index);
    void onNozzleChanged(int index);
    void onPressureChanged(double value);
    void onFlowChanged(double value);
    void onArcChanged(double value);
    void onAcceptClicked();
    void onAttributesClicked();
    void onShowFittingsClicked();

private:
    void repopulateNozzles(const irrigation::core::OutletCatalogItem* outletItem,
                           const irrigation::core::CatalogItemId& preferredNozzleId);
    const irrigation::core::OutletCatalogItem* currentOutletItem() const;
    const irrigation::core::NozzleCatalogItem* currentNozzleItem() const;
    void applyCouplingState(const irrigation::core::OutletCouplingState& state,
                            bool updatePressure,
                            bool updateFlow);
    void setWarningBanner(bool visible, const QString& text);
    void recomputeFromPressure();
    void recomputeFromFlow();

    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::UnitSettings units_;
    irrigation::core::OutletEntity entity_;
    std::string userAttributes_;
    bool updatingCoupling_ = false;
    double lastRadiusM_ = 0.0;
    double lastIntensityMmh_ = 0.0;

    QComboBox* outletCombo_ = nullptr;
    QComboBox* nozzleCombo_ = nullptr;
    QComboBox* riserCombo_ = nullptr;
    QDoubleSpinBox* pressureSpin_ = nullptr;
    QDoubleSpinBox* flowSpin_ = nullptr;
    QDoubleSpinBox* arcSpin_ = nullptr;
    QDoubleSpinBox* startAngleSpin_ = nullptr;
    QLineEdit* radiusEdit_ = nullptr;
    QLineEdit* intensityEdit_ = nullptr;
    QLabel* warningBanner_ = nullptr;
    QPushButton* showFittingsButton_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class PipeDialog : public QDialog {
    Q_OBJECT

public:
    explicit PipeDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::PipeEntity& initial = {},
        QWidget* parent = nullptr);
    ~PipeDialog() override = default;

    [[nodiscard]] irrigation::core::PipeEntity pipeEntity() const;

private slots:
    void onComputerSizedToggled(bool checked);
    void onAcceptClicked();
    void onAttributesClicked();

private:
    irrigation::core::PipeEntity entity_;
    std::string userAttributes_;

    QComboBox* pipeCombo_ = nullptr;
    QCheckBox* computerSizedCheck_ = nullptr;
    QCheckBox* permanentJunctionsCheck_ = nullptr;
    QDoubleSpinBox* lineWidthSpin_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class TapeDialog : public QDialog {
    Q_OBJECT

public:
    explicit TapeDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::TapeEntity& initial = {},
        QWidget* parent = nullptr);
    ~TapeDialog() override = default;

    [[nodiscard]] irrigation::core::TapeEntity tapeEntity() const;
    [[nodiscard]] double nominalSdrLphPer100m() const;

private slots:
    void onTapeChanged(int index);
    void onInletPressureChanged(double value);
    void onRegulatedToggled(bool checked);
    void onAcceptClicked();

private:
    const irrigation::core::TapeCatalogItem* currentTapeItem() const;
    void updateNominalSdrDisplay();

    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::UnitSettings units_;
    irrigation::core::TapeEntity entity_;
    double lastNominalSdr_ = 0.0;

    QComboBox* tapeCombo_ = nullptr;
    QLabel* nominalSdrLabel_ = nullptr;
    QDoubleSpinBox* inletPressureSpin_ = nullptr;
    QCheckBox* regulatedCheck_ = nullptr;
    QDoubleSpinBox* submainMinPressureSpin_ = nullptr;
    QCheckBox* useIterationCheck_ = nullptr;
};

class SpraylineDialog : public QDialog {
    Q_OBJECT

public:
    explicit SpraylineDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::SpraylineParams& initial = {},
        QWidget* parent = nullptr);
    ~SpraylineDialog() override = default;

    [[nodiscard]] irrigation::core::SpraylineParams spraylineParams() const;

private slots:
    void onOutletChanged(int index);
    void onAcceptClicked();

private:
    void repopulateNozzles(const irrigation::core::CatalogItemId& preferredNozzleId);

    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::UnitSettings units_;
    irrigation::core::SpraylineParams params_;

    QComboBox* pipeCombo_ = nullptr;
    QComboBox* outletCombo_ = nullptr;
    QComboBox* nozzleCombo_ = nullptr;
    QComboBox* riserCombo_ = nullptr;
    QDoubleSpinBox* pressureSpin_ = nullptr;
    QDoubleSpinBox* arcSpin_ = nullptr;
    QDoubleSpinBox* spacingSpin_ = nullptr;
    QDoubleSpinBox* offsetSpin_ = nullptr;
    QCheckBox* fixedSpacingCheck_ = nullptr;
};

class AutoheadDialog : public QDialog {
    Q_OBJECT

public:
    explicit AutoheadDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::AutoheadParams& initial = {},
        QWidget* parent = nullptr);
    ~AutoheadDialog() override = default;

    [[nodiscard]] irrigation::core::AutoheadParams autoheadParams() const;

private slots:
    void onOutletChanged(int index);
    void onAcceptClicked();

private:
    void repopulateNozzles(const irrigation::core::CatalogItemId& preferredNozzleId);

    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::UnitSettings units_;
    irrigation::core::AutoheadParams params_;

    QComboBox* outletCombo_ = nullptr;
    QComboBox* nozzleCombo_ = nullptr;
    QComboBox* riserCombo_ = nullptr;
    QDoubleSpinBox* pressureSpin_ = nullptr;
    QDoubleSpinBox* minOverlapSpin_ = nullptr;
    QDoubleSpinBox* maxOverlapSpin_ = nullptr;
};

class ConnectOutletsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ConnectOutletsDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::ConnectOutletsParams& initial = {},
        QWidget* parent = nullptr);
    ~ConnectOutletsDialog() override = default;

    [[nodiscard]] irrigation::core::ConnectOutletsParams connectOutletsParams() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    irrigation::core::ConnectOutletsParams params_;

    QDoubleSpinBox* maxLengthSpin_ = nullptr;
    QCheckBox* matchNearestCheck_ = nullptr;
    QComboBox* fallbackPipeCombo_ = nullptr;
    QCheckBox* computerSizedCheck_ = nullptr;
    QCheckBox* permanentJunctionsCheck_ = nullptr;
    QDoubleSpinBox* depthSpin_ = nullptr;
};

class MiscSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit MiscSettingsDialog(
        const irrigation::core::Project& project,
        QWidget* parent = nullptr);
    ~MiscSettingsDialog() override = default;

    [[nodiscard]] irrigation::core::DesignSize designSize() const;
    [[nodiscard]] double baseDatabaseSymbolSizeM() const;
    [[nodiscard]] bool updateExistingSymbols() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    irrigation::core::DesignSize designSize_ = irrigation::core::DesignSize::Medium;
    double baseSymbolSizeM_ = 0.5;
    bool updateExisting_ = false;

    QComboBox* designSizeCombo_ = nullptr;
    QDoubleSpinBox* symbolSizeSpin_ = nullptr;
    QCheckBox* updateSymbolsCheck_ = nullptr;
};

class ObjectInfoDialog : public QDialog {
    Q_OBJECT

public:
    explicit ObjectInfoDialog(
        const irrigation::core::ObjectInfoSummary& summary,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~ObjectInfoDialog() override = default;
};

class PumpDialog : public QDialog {
    Q_OBJECT

public:
    explicit PumpDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::PumpEntity& initial = {},
        QWidget* parent = nullptr);
    ~PumpDialog() override = default;

    [[nodiscard]] irrigation::core::PumpEntity pumpEntity() const;

private slots:
    void onAcceptClicked();
    void onAttributesClicked();
    void onShowFittingsClicked();

private:
    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::PumpEntity entity_;
    std::string userAttributes_;

    QComboBox* pumpCombo_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QPushButton* showFittingsButton_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class MiscHydraulicDialog : public QDialog {
    Q_OBJECT

public:
    explicit MiscHydraulicDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::UnitSettings& units,
        const irrigation::core::MiscHydraulicEntity& initial = {},
        QWidget* parent = nullptr);
    ~MiscHydraulicDialog() override = default;

    [[nodiscard]] irrigation::core::MiscHydraulicEntity miscHydraulicEntity() const;

private slots:
    void onCatalogItemChanged(int index);
    void onPrvModeToggled(bool checked);
    void onAcceptClicked();
    void onAttributesClicked();
    void onShowFittingsClicked();

private:
    irrigation::core::CatalogSnapshot catalog_;
    irrigation::core::UnitSettings units_;
    irrigation::core::MiscHydraulicEntity entity_;
    std::string userAttributes_;

    QComboBox* itemCombo_ = nullptr;
    QLabel* fittingTypeLabel_ = nullptr;
    QCheckBox* prvModeCheck_ = nullptr;
    QDoubleSpinBox* targetPressureSpin_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QPushButton* showFittingsButton_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class HydraulicJunctionDialog : public QDialog {
    Q_OBJECT

public:
    explicit HydraulicJunctionDialog(
        const irrigation::core::HydraulicJunctionEntity& initial = {},
        const irrigation::core::CatalogSnapshot* catalog = nullptr,
        QWidget* parent = nullptr);
    ~HydraulicJunctionDialog() override = default;

    [[nodiscard]] irrigation::core::HydraulicJunctionEntity hydraulicJunctionEntity() const;

private slots:
    void onAcceptClicked();
    void onAttributesClicked();
    void onShowFittingsClicked();

private:
    irrigation::core::HydraulicJunctionEntity entity_;
    irrigation::core::CatalogSnapshot catalog_;
    bool hasCatalog_ = false;
    std::string userAttributes_;

    QLineEdit* symbolNameEdit_ = nullptr;
    QSpinBox* symbolSizeSpin_ = nullptr;
    QCheckBox* permanentCheck_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QPushButton* showFittingsButton_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class ElectricalEntityDialog : public QDialog {
    Q_OBJECT

public:
    explicit ElectricalEntityDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const irrigation::core::EntityVariant& initial,
        QWidget* parent = nullptr);
    ~ElectricalEntityDialog() override = default;

    [[nodiscard]] irrigation::core::EntityVariant electricalEntity() const;

private slots:
    void onAcceptClicked();
    void onAttributesClicked();

private:
    irrigation::core::EntityVariant entity_;
    std::string userAttributes_;

    QComboBox* catalogCombo_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QCheckBox* permanentCheck_ = nullptr;
    QPushButton* attributesButton_ = nullptr;
};

class DesignDetailsDialog : public QDialog {
    Q_OBJECT

public:
    explicit DesignDetailsDialog(
        const irrigation::core::ProjectMetadata& initial,
        QWidget* parent = nullptr);
    ~DesignDetailsDialog() override = default;

    [[nodiscard]] irrigation::core::ProjectMetadata metadata() const;

private slots:
    void onAcceptClicked();

private:
    irrigation::core::ProjectMetadata metadata_;

    QLineEdit* projectNameEdit_ = nullptr;
    // DesignDetails
    QLineEdit* titleEdit_ = nullptr;
    QLineEdit* descriptionEdit_ = nullptr;
    QLineEdit* designerEdit_ = nullptr;
    QLineEdit* designDateEdit_ = nullptr;
    QLineEdit* startDateEdit_ = nullptr;
    QLineEdit* endDateEdit_ = nullptr;
    QLineEdit* approvalDateEdit_ = nullptr;
    QLineEdit* repCompanyEdit_ = nullptr;
    QLineEdit* repNameEdit_ = nullptr;
    QLineEdit* signatureNameEdit_ = nullptr;
    QLineEdit* signatureTitleEdit_ = nullptr;
    QLineEdit* quoteNumberEdit_ = nullptr;
    QLineEdit* jobAddressEdit_ = nullptr;
    QDoubleSpinBox* laborHoursSpin_ = nullptr;
    QDoubleSpinBox* mileageSpin_ = nullptr;
    QPlainTextEdit* notesEdit_ = nullptr;
    // ClientDetails
    QLineEdit* clientNameEdit_ = nullptr;
    QLineEdit* clientAddressEdit_ = nullptr;
    QLineEdit* clientPhoneEdit_ = nullptr;
    QLineEdit* clientFaxEdit_ = nullptr;
    QLineEdit* clientContactEdit_ = nullptr;
    // CompanyDetails
    QLineEdit* companyNameEdit_ = nullptr;
    QLineEdit* companyAddressEdit_ = nullptr;
    QLineEdit* companyPhoneEdit_ = nullptr;
    QLineEdit* companyFaxEdit_ = nullptr;
    QLineEdit* companyBranchEdit_ = nullptr;
};

class UnitSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit UnitSettingsDialog(
        const irrigation::core::UnitSettings& initial,
        QWidget* parent = nullptr);
    ~UnitSettingsDialog() override = default;

    [[nodiscard]] irrigation::core::UnitSettings unitSettings() const;

private slots:
    void onApplyPresetClicked();
    void onAcceptClicked();

private:
    void loadIntoWidgets(const irrigation::core::UnitSettings& settings);

    irrigation::core::UnitSettings settings_;

    QComboBox* presetCombo_ = nullptr;
    QComboBox* distanceCombo_ = nullptr;
    QComboBox* diameterCombo_ = nullptr;
    QComboBox* pressureCombo_ = nullptr;
    QComboBox* flowCombo_ = nullptr;
    QComboBox* velocityCombo_ = nullptr;
    QComboBox* areaCombo_ = nullptr;
    QComboBox* volumeCombo_ = nullptr;
    QComboBox* precipitationCombo_ = nullptr;
    QComboBox* paperCombo_ = nullptr;
    QComboBox* importedCadBaseCombo_ = nullptr;
    QSpinBox* precisionSpin_ = nullptr;
};

class WorkspaceSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit WorkspaceSettingsDialog(
        const irrigation::core::WorkspaceSettings& initial,
        const irrigation::core::UnitSettings& units,
        QWidget* parent = nullptr);
    ~WorkspaceSettingsDialog() override = default;

    [[nodiscard]] irrigation::core::WorkspaceSettings workspaceSettings() const;

private slots:
    void onUserOriginToggled(bool checked);
    void onAcceptClicked();

private:
    irrigation::core::WorkspaceSettings settings_;
    irrigation::core::UnitSettings units_;

    QCheckBox* userOriginEnabledCheck_ = nullptr;
    QDoubleSpinBox* userOriginXSpin_ = nullptr;
    QDoubleSpinBox* userOriginYSpin_ = nullptr;
    QDoubleSpinBox* baseSymbolSizeSpin_ = nullptr;
    QDoubleSpinBox* defaultPipeLineWidthSpin_ = nullptr;
    QCheckBox* createWettedRadiiCheck_ = nullptr;
    QDoubleSpinBox* gridSpacingXSpin_ = nullptr;
    QDoubleSpinBox* gridSpacingYSpin_ = nullptr;
    QDoubleSpinBox* gridOriginXSpin_ = nullptr;
    QDoubleSpinBox* gridOriginYSpin_ = nullptr;
    QCheckBox* displayGridPointsCheck_ = nullptr;
    QDoubleSpinBox* orthoAngleSpin_ = nullptr;
    QDoubleSpinBox* snapTolerancePaperMmSpin_ = nullptr;
    QDoubleSpinBox* minSnapToleranceSpin_ = nullptr;
    QDoubleSpinBox* maxSnapToleranceSpin_ = nullptr;
};

class AutoBackupSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit AutoBackupSettingsDialog(
        const irrigation::core::AutoBackupSettings& initial,
        QWidget* parent = nullptr);
    ~AutoBackupSettingsDialog() override = default;

    [[nodiscard]] irrigation::core::AutoBackupSettings autoBackupSettings() const;

private slots:
    void onEnabledToggled(bool checked);
    void onBrowseClicked();
    void onAcceptClicked();

private:
    irrigation::core::AutoBackupSettings settings_;

    QCheckBox* enabledCheck_ = nullptr;
    QSpinBox* intervalMinutesSpin_ = nullptr;
    QLineEdit* directoryEdit_ = nullptr;
    QPushButton* browseButton_ = nullptr;
    QSpinBox* retentionDaysSpin_ = nullptr;
};

}  // namespace irrigation::ui
