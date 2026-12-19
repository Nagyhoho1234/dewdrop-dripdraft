// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <QMainWindow>
#include <QString>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QAction;
class QActionGroup;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDialog;
class QDockWidget;
class QDoubleSpinBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTabWidget;
class QTableWidget;
class QToolBar;

namespace irrigation::ui {

class CurveFitPanel;

class CatalogEditorWindow : public QMainWindow {
    Q_OBJECT

public:
    enum class Section {
        Pipes,
        Tapes,
        Valves,
        OtherHydraulics,
        Pumps,
        Outlets,
        Nozzles,
        OutletConnectors,
        LateralTakeOffs,
        Couplers,
        Elbows,
        Tees,
        Crosses,
        Wires,
        Controllers,
        Lights,
        OtherElectrics,
        Miscellaneous,
        PipeFittingMatches,
        SupplierMultipliers
    };

    explicit CatalogEditorWindow(
        std::unique_ptr<irrigation::core::ICatalogSession> session =
            irrigation::core::createCatalogSession(),
        QWidget* parent = nullptr);
    ~CatalogEditorWindow() override;

    // When true (default, persisted in QSettings) deleting an item asks for confirmation.
    void setWarnBeforeDelete(bool warn) { warnBeforeDelete_ = warn; }
    [[nodiscard]] bool warnBeforeDelete() const { return warnBeforeDelete_; }

    // Synchronized preferences
    void setUnitPreset(irrigation::core::UnitPreset preset);
    [[nodiscard]] irrigation::core::UnitPreset unitPreset() const;
    void setThemeMode(irrigation::ui::style::ThemeMode mode);
    [[nodiscard]] irrigation::ui::style::ThemeMode themeMode() const;

    // Non-modal programmatic API safe for headless Qt6::Test.
    // Never invokes blocking QMessageBox::exec() or QFileDialog.
    bool newCatalog();
    bool seedReferenceCatalog();
    bool openCatalogFile(const QString& filePath);
    bool saveCatalog();
    bool saveCatalogCopyAs(const QString& filePath);
    bool mergeCatalogFile(const QString& filePath);
    bool undoAction();
    bool redoAction();
    bool runCurveFit(irrigation::core::CurveFitKind kind,
                     const std::vector<irrigation::core::DataPoint>& points,
                     irrigation::core::CurveFitResult* outResult = nullptr);

    [[nodiscard]] const irrigation::core::ICatalogSession& catalogSession() const;
    [[nodiscard]] QString lastError() const;
    [[nodiscard]] irrigation::core::ErrorCode lastErrorCode() const;
    [[nodiscard]] CurveFitPanel* curveFitPanel() const;
    [[nodiscard]] QDockWidget* curveFitDock() const;

signals:
    void errorOccurred(irrigation::core::ErrorCode code, const QString& message);
    void catalogChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    // File menu
    void onNewTriggered();
    void onOpenTriggered();
    void onSaveTriggered();
    void onSaveCopyAsTriggered();
    void onMergeTriggered();
    void onSeedReferenceTriggered();
    void onRecentFileTriggered();

    // Edit menu
    void onUndoTriggered();
    void onRedoTriggered();
    void onUndoRecordTriggered();
    void onTextCutTriggered();
    void onTextCopyTriggered();
    void onTextPasteTriggered();
    void onAddItemTriggered();
    void onEditItemTriggered();
    void onDeleteItemTriggered();
    void onCopyComponentTriggered();
    void onPasteComponentTriggered();
    void onCopyPasteComponentTriggered();
    void onFindTriggered();
    void onFindReplaceTriggered();
    void onFindNextTriggered();
    void onFindPreviousTriggered();

    // View menu
    void onViewCurveFitToggled(bool visible);
    void onViewStatusBarToggled(bool visible);

    // Component menu (Assembly & Nozzle ops)
    void onNewAssemblyTriggered();
    void onEditAssemblyTriggered();
    void onAddToAssemblyTriggered();
    void onRemoveFromAssemblyTriggered();
    void onFinishAssemblyTriggered();
    void onEditNozzlesTriggered();
    void onAddNozzlesTriggered();
    void onRemoveNozzlesTriggered();

    // Query menu
    void onQueryExecuteTriggered();
    void onQuerySaveTriggered();
    void onQueryDeleteTriggered();
    void onQueryReloadTriggered();

    // Window menu
    void onWindowCascadeTriggered();
    void onWindowTileTriggered();
    void onWindowArrangeIconsTriggered();

    // Settings / Tools menu
    void onUnitsMetricTriggered();
    void onUnitsUsTriggered();
    void onCurveFitTriggered();
    void onCleanFieldsTriggered();
    void onDeleteOrphanNozzlesTriggered();
    void onBulkPriceUpdateTriggered();
    void onSqlQueryTriggered();
    void onToolsOptionsTriggered();
    void onToolsCustomizeTriggered();

    // Help menu
    void onHelpContentsTriggered();
    void onHelpAboutTriggered();

    // Navigation & editing
    void onSectionChanged(int row);
    void onGroupTabChanged(int index);
    void onFilterTextChanged(const QString& text);
    void onQuickSearchChanged(const QString& text);
    void onTableSelectionChanged();
    void onApplyChangesClicked();
    bool applyInspectorChanges(Section section, std::size_t idx);
    bool resolvePendingInspectorEdits();
    bool selectItemByCatalogIndex(std::size_t catalogIdx);
    void trackInspectorEdits(QWidget* root);
    void onNavFirstClicked();
    void onNavPrevClicked();
    void onNavNextClicked();
    void onNavLastClicked();
    void onNavRecordSubmitted();
    void onSubPaneQueryPresetChanged(int index);
    void onSubPaneAssemblyCellChanged(int row, int column);
    void onCurveFitTransferRequested(irrigation::core::CurveFitKind kind,
                                     const irrigation::core::CurveFitResult& result);
    void onIsAssemblyToggled(bool checked);
    void onAssemblyAddMemberClicked();
    void onAssemblyRemoveMemberClicked();
    void onAssemblyRecalcPriceClicked();
    void onAssemblyTableCellChanged(int row, int column);
    void onOutletAddLinkedNozzleClicked();
    void onOutletRemoveLinkedNozzleClicked();

private:
    struct PortEditorWidgets {
        QGroupBox* box = nullptr;
        QLineEdit* matchingCodeEdit = nullptr;
        QComboBox* genderCombo = nullptr;
        QLineEdit* connTypeEdit = nullptr;
        QLabel* nomDiamLabel = nullptr;
        QDoubleSpinBox* nomDiamSpin = nullptr;
    };

    void createActions();
    void createMenus();
    void createToolBar();
    void createCentralLayout();
    QWidget* createRecordNavBar(QWidget* parent);
    QTabWidget* createSubPane(QWidget* parent);
    void createCurveFitDock();
    void createInspectorWidgets(QWidget* parent);
    void createPortEditorGroup(PortEditorWidgets& w,
                               const QString& title,
                               const QString& prefix,
                               QWidget* parent);
    void createStatusBar();
    void refreshIcons();
    void refreshAll();
    void refreshSectionList();
    void refreshGroupTabs();
    void refreshTable();
    void refreshRecordNavigator();
    void refreshSubPane();
    void refreshInspector();
    void refreshInspectorUnitLabels();
    void refreshNozzleCombo();
    void refreshAssemblyEditor();
    void refreshConnectionPortEditors();
    void refreshOutletLinkedNozzlesList(const irrigation::core::OutletCatalogItem& outlet);
    void refreshStatusBar();
    void refreshActionStates();
    void refreshRecentFilesMenu();
    void addRecentFile(const QString& filePath);
    void loadSavedQueries();
    void saveSavedQueries() const;
    void populateQueryPresetCombo();
    void executeSubPaneQuery();
    void syncCurveFitPanel();
    void updateWindowMenu();
    void populateCommonFields(const irrigation::core::CatalogItemBase& base);
    void readCommonFields(irrigation::core::CatalogItemBase& base) const;
    void populatePortWidgets(PortEditorWidgets& w,
                             const irrigation::core::ConnectionPort& port) const;
    void readPortWidgets(const PortEditorWidgets& w,
                         irrigation::core::ConnectionPort& port) const;
    void setInspectorEnabled(bool enabled);
    void applyFittedCurveToSelected(const irrigation::core::CurveFitResult& result);

    bool findNextMatch(const QString& needle,
                       int fieldIndex,
                       int scopeIndex,
                       bool caseSensitive,
                       QString* outStatus = nullptr,
                       bool forward = true);
    bool replaceCurrentMatch(const QString& needle,
                             const QString& replacement,
                             int fieldIndex,
                             bool caseSensitive,
                             QString* outStatus = nullptr);
    int replaceAllMatches(const QString& needle,
                          const QString& replacement,
                          int fieldIndex,
                          int scopeIndex,
                          bool caseSensitive,
                          QString* outStatus = nullptr);

    bool maybeSave();
    void setError(irrigation::core::ErrorCode code, const QString& message);
    void clearError();
    void showInteractiveError(const QString& title, const QString& fallbackMessage);

    [[nodiscard]] Section currentSection() const;
    [[nodiscard]] std::optional<std::size_t> selectedItemIndex() const;
    [[nodiscard]] std::size_t totalItemCount() const;
    [[nodiscard]] std::size_t sectionItemCount(Section section) const;
    [[nodiscard]] bool isComponentGroupSection(Section section) const;
    [[nodiscard]] irrigation::core::CatalogGroup sectionToGroup(Section section) const;

    // Unit conversion helpers (UI <-> canonical SI storage)
    [[nodiscard]] double mmToDisplayDiam(double mm) const;
    [[nodiscard]] double displayDiamToMm(double val) const;
    [[nodiscard]] double mToDisplayLen(double m) const;
    [[nodiscard]] double displayLenToM(double val) const;
    [[nodiscard]] double mHeadToDisplayPressure(double mHead) const;
    [[nodiscard]] double displayPressureToMHead(double val) const;
    [[nodiscard]] double m3hToDisplayFlow(double m3h) const;
    [[nodiscard]] double displayFlowToM3h(double val) const;
    [[nodiscard]] double lhToDisplayFlow(double lh) const;
    [[nodiscard]] double displayFlowToLh(double val) const;

    std::unique_ptr<irrigation::core::ICatalogSession> session_;
    std::unique_ptr<irrigation::core::ICatalogManager> manager_;

    irrigation::core::UnitPreset unitPreset_ = irrigation::core::UnitPreset::Metric;
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;

    // Clipboard for component copy/paste
    std::optional<irrigation::core::CatalogGroup> clipboardGroup_;
    irrigation::core::CatalogItemId clipboardItemId_;

    // Menus & toolbar (8 exact top-level menus per MENUS_AND_COMMANDS.md §4)
    QToolBar* toolBar_ = nullptr;
    QToolBar* queryToolBar_ = nullptr;
    QComboBox* quickSearchCombo_ = nullptr;
    QMenu* fileMenu_ = nullptr;
    QMenu* editMenu_ = nullptr;
    QMenu* viewMenu_ = nullptr;
    QMenu* componentMenu_ = nullptr;
    QMenu* queryMenu_ = nullptr;
    QMenu* windowMenu_ = nullptr;
    QMenu* toolsMenu_ = nullptr;
    QMenu* unitsMenu_ = nullptr;
    QMenu* helpMenu_ = nullptr;

    // File actions
    QAction* newAction_ = nullptr;
    QAction* openAction_ = nullptr;
    QAction* closeAction_ = nullptr;
    QAction* saveAction_ = nullptr;
    QAction* saveCopyAsAction_ = nullptr;
    QAction* mergeAction_ = nullptr;
    QAction* seedRefAction_ = nullptr;
    std::array<QAction*, 4> recentFileActions_{};
    QAction* exitAction_ = nullptr;

    // Edit actions
    QAction* undoAction_ = nullptr;
    QAction* redoAction_ = nullptr;
    QAction* undoRecordAction_ = nullptr;
    QAction* textCutAction_ = nullptr;
    QAction* textCopyAction_ = nullptr;
    QAction* textPasteAction_ = nullptr;
    QAction* copyAction_ = nullptr;
    QAction* pasteAction_ = nullptr;
    QAction* copyPasteAction_ = nullptr;
    QAction* findAction_ = nullptr;
    QAction* findReplaceAction_ = nullptr;
    QAction* findNextAction_ = nullptr;
    QAction* findPrevAction_ = nullptr;

    // View actions
    QAction* curveFitAction_ = nullptr;
    QAction* statusBarToggleAction_ = nullptr;

    // Component actions
    QAction* addItemAction_ = nullptr;
    QAction* editItemAction_ = nullptr;
    QAction* deleteItemAction_ = nullptr;
    QAction* newAssemblyAction_ = nullptr;
    QAction* editAssemblyAction_ = nullptr;
    QAction* addToAssemblyAction_ = nullptr;
    QAction* removeFromAssemblyAction_ = nullptr;
    QAction* finishAssemblyAction_ = nullptr;
    QAction* editNozzlesAction_ = nullptr;
    QAction* addNozzlesAction_ = nullptr;
    QAction* removeNozzlesAction_ = nullptr;

    // Query actions
    QAction* queryExecuteAction_ = nullptr;
    QAction* querySaveAction_ = nullptr;
    QAction* queryDeleteAction_ = nullptr;
    QAction* queryReloadAction_ = nullptr;

    // Window actions
    QAction* windowCascadeAction_ = nullptr;
    QAction* windowTileAction_ = nullptr;
    QAction* windowArrangeIconsAction_ = nullptr;
    QAction* windowSelfAction_ = nullptr;

    // Tools actions
    QAction* cleanFieldsAction_ = nullptr;
    QAction* deleteOrphanNozzlesAction_ = nullptr;
    QActionGroup* unitsActionGroup_ = nullptr;
    QAction* unitsMetricAction_ = nullptr;
    QAction* unitsUsAction_ = nullptr;
    QAction* optionsAction_ = nullptr;
    QAction* customizeAction_ = nullptr;
    QAction* sqlQueryAction_ = nullptr;
    QAction* bulkPriceUpdateAction_ = nullptr;

    // Help actions
    QAction* helpContentsAction_ = nullptr;
    QAction* helpAboutAction_ = nullptr;

    // Reusable auxiliary dialogs
    QDialog* findReplaceDialog_ = nullptr;
    QDialog* sqlQueryDialog_ = nullptr;

    // Docked Curve Fit panel
    QDockWidget* curveFitDock_ = nullptr;
    CurveFitPanel* curveFitPanel_ = nullptr;

    // Multi-pane layout
    QSplitter* splitter_ = nullptr;
    QSplitter* verticalSplitter_ = nullptr;
    QListWidget* groupList_ = nullptr;
    QTabBar* groupTabs_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QTableWidget* itemTable_ = nullptr;

    // Bottom record navigator bar
    QWidget* recordNavBar_ = nullptr;
    QPushButton* navFirstBtn_ = nullptr;
    QPushButton* navPrevBtn_ = nullptr;
    QLineEdit* navRecordEdit_ = nullptr;
    QLabel* navCountLabel_ = nullptr;
    QPushButton* navNextBtn_ = nullptr;
    QPushButton* navLastBtn_ = nullptr;

    // Lower sub-pane (Assembly Items + Query)
    QTabWidget* subPaneTabs_ = nullptr;
    QTableWidget* subPaneAssemblyTable_ = nullptr;
    QPushButton* subPaneAsmAddBtn_ = nullptr;
    QPushButton* subPaneAsmRemoveBtn_ = nullptr;
    QPushButton* subPaneAsmRecalcBtn_ = nullptr;
    QComboBox* subPaneQueryPresetCombo_ = nullptr;
    QPlainTextEdit* subPaneQueryEdit_ = nullptr;
    QPushButton* subPaneQueryExecBtn_ = nullptr;
    QLabel* subPaneQueryStatusLabel_ = nullptr;
    QTableWidget* subPaneQueryResultsTable_ = nullptr;

    // Inspector widgets
    QLabel* inspectorTitleLabel_ = nullptr;
    QGroupBox* commonGroupBox_ = nullptr;
    QLineEdit* idEdit_ = nullptr;
    QLineEdit* descriptionEdit_ = nullptr;
    QLineEdit* warehouseCodeEdit_ = nullptr;
    QLineEdit* supplierCodeEdit_ = nullptr;
    QLineEdit* labelEdit_ = nullptr;
    QLineEdit* usageCodeEdit_ = nullptr;
    QDoubleSpinBox* wholesaleSpin_ = nullptr;
    QDoubleSpinBox* retailSpin_ = nullptr;
    QSpinBox* sortOrderSpin_ = nullptr;
    QCheckBox* isAssemblyCheck_ = nullptr;

    QStackedWidget* specificStack_ = nullptr;

    // Pipe specific
    QLineEdit* pipeTypeEdit_ = nullptr;
    QComboBox* pipePriceBasisCombo_ = nullptr;
    QLabel* pipeNomDiamLabel_ = nullptr;
    QDoubleSpinBox* pipeNomDiamSpin_ = nullptr;
    QLabel* pipeActDiamLabel_ = nullptr;
    QDoubleSpinBox* pipeActDiamSpin_ = nullptr;
    QDoubleSpinBox* pipeRoughnessSpin_ = nullptr;
    QLabel* pipeAllowPressureLabel_ = nullptr;
    QDoubleSpinBox* pipeAllowPressureSpin_ = nullptr;

    // Tape specific (M13 / FQHelp Fig 3-8)
    QLineEdit* tapeTypeEdit_ = nullptr;
    QComboBox* tapePriceBasisCombo_ = nullptr;
    QDoubleSpinBox* tapeCovSpin_ = nullptr;
    QLabel* tapeNomDiamLabel_ = nullptr;
    QDoubleSpinBox* tapeNomDiamSpin_ = nullptr;
    QLabel* tapeActDiamLabel_ = nullptr;
    QDoubleSpinBox* tapeActDiamSpin_ = nullptr;
    QDoubleSpinBox* tapeRoughnessSpin_ = nullptr;
    QLabel* tapeAllowPressureLabel_ = nullptr;
    QDoubleSpinBox* tapeAllowPressureSpin_ = nullptr;
    QLabel* tapeDefaultInletPLabel_ = nullptr;
    QDoubleSpinBox* tapeDefaultInletPSpin_ = nullptr;
    QLabel* tapeMinPLabel_ = nullptr;
    QDoubleSpinBox* tapeMinPSpin_ = nullptr;
    QLabel* tapeMaxPLabel_ = nullptr;
    QDoubleSpinBox* tapeMaxPSpin_ = nullptr;
    QDoubleSpinBox* tapeZoneTolAboveSpin_ = nullptr;
    QDoubleSpinBox* tapeZoneTolBelowSpin_ = nullptr;
    QDoubleSpinBox* tapeNominalSdrSpin_ = nullptr;
    QCheckBox* tapeUseIterationCheck_ = nullptr;
    QDoubleSpinBox* tapeEmitterKSpin_ = nullptr;
    QDoubleSpinBox* tapeEmitterNSpin_ = nullptr;
    QDoubleSpinBox* tapeEmitterKdSpin_ = nullptr;
    QLabel* tapeEmitterSpacingLabel_ = nullptr;
    QDoubleSpinBox* tapeEmitterSpacingSpin_ = nullptr;
    QDoubleSpinBox* tapeLegacyConstSpin_ = nullptr;
    QDoubleSpinBox* tapeLegacyLenSpin_ = nullptr;
    QDoubleSpinBox* tapeLegacyPressSpin_ = nullptr;
    QDoubleSpinBox* tapeLegacySlopeSpin_ = nullptr;

    // Valve specific
    QDoubleSpinBox* valveKSpin_ = nullptr;
    QDoubleSpinBox* valveNSpin_ = nullptr;
    QDoubleSpinBox* valveCSpin_ = nullptr;
    QLabel* valveMinFlowLabel_ = nullptr;
    QDoubleSpinBox* valveMinFlowSpin_ = nullptr;
    QLabel* valveMaxFlowLabel_ = nullptr;
    QDoubleSpinBox* valveMaxFlowSpin_ = nullptr;

    // OtherHydraulics specific
    QLineEdit* otherHydFittingTypeEdit_ = nullptr;
    QDoubleSpinBox* otherHydKSpin_ = nullptr;
    QDoubleSpinBox* otherHydNSpin_ = nullptr;
    QDoubleSpinBox* otherHydCSpin_ = nullptr;
    QLabel* otherHydMinFlowLabel_ = nullptr;
    QDoubleSpinBox* otherHydMinFlowSpin_ = nullptr;
    QLabel* otherHydMaxFlowLabel_ = nullptr;
    QDoubleSpinBox* otherHydMaxFlowSpin_ = nullptr;

    // Pump specific
    QDoubleSpinBox* pumpASpin_ = nullptr;
    QDoubleSpinBox* pumpBSpin_ = nullptr;
    QDoubleSpinBox* pumpCSpin_ = nullptr;
    QLabel* pumpMinFlowLabel_ = nullptr;
    QDoubleSpinBox* pumpMinFlowSpin_ = nullptr;
    QLabel* pumpMaxFlowLabel_ = nullptr;
    QDoubleSpinBox* pumpMaxFlowSpin_ = nullptr;

    // Outlet specific
    QComboBox* outletArcTypeCombo_ = nullptr;
    QComboBox* outletDefaultNozzleCombo_ = nullptr;
    QLabel* outletDefaultPressureLabel_ = nullptr;
    QDoubleSpinBox* outletDefaultPressureSpin_ = nullptr;
    QLabel* outletDefaultFlowLabel_ = nullptr;
    QDoubleSpinBox* outletDefaultFlowSpin_ = nullptr;
    QDoubleSpinBox* outletDefaultArcSpin_ = nullptr;
    QDoubleSpinBox* outletFlowTolAboveSpin_ = nullptr;
    QDoubleSpinBox* outletFlowTolBelowSpin_ = nullptr;
    QDoubleSpinBox* outletPressTolAboveSpin_ = nullptr;
    QDoubleSpinBox* outletPressTolBelowSpin_ = nullptr;
    QListWidget* outletLinkedNozzlesList_ = nullptr;
    QComboBox* outletLinkNozzleCombo_ = nullptr;
    QPushButton* outletAddLinkedNozzleBtn_ = nullptr;
    QPushButton* outletRemoveLinkedNozzleBtn_ = nullptr;

    // Nozzle specific
    QDoubleSpinBox* nozzleKSpin_ = nullptr;
    QDoubleSpinBox* nozzleNSpin_ = nullptr;
    QDoubleSpinBox* nozzleCovSpin_ = nullptr;
    QDoubleSpinBox* nozzleRadiusASpin_ = nullptr;
    QDoubleSpinBox* nozzleRadiusBSpin_ = nullptr;
    QDoubleSpinBox* nozzleArcSpin_ = nullptr;
    QLabel* nozzleMinPLabel_ = nullptr;
    QDoubleSpinBox* nozzleMinPSpin_ = nullptr;
    QLabel* nozzleMaxPLabel_ = nullptr;
    QDoubleSpinBox* nozzleMaxPSpin_ = nullptr;

    // OutletConnector specific
    QLabel* connHeightLabel_ = nullptr;
    QDoubleSpinBox* connHeightSpin_ = nullptr;
    QLabel* connEquivDiamLabel_ = nullptr;
    QDoubleSpinBox* connEquivDiamSpin_ = nullptr;
    QLabel* connHlEquivLenLabel_ = nullptr;
    QDoubleSpinBox* connHlEquivLenSpin_ = nullptr;

    // LateralTakeOff specific
    QLineEdit* ltoMajorPipeTypeEdit_ = nullptr;
    QLabel* ltoMinSubmainDiamLabel_ = nullptr;
    QDoubleSpinBox* ltoMinSubmainDiamSpin_ = nullptr;
    QLabel* ltoLateralDiamLabel_ = nullptr;
    QDoubleSpinBox* ltoLateralDiamSpin_ = nullptr;

    // Port summary (Couplers, Tees, Crosses)
    QLabel* portSummaryLabel_ = nullptr;

    // Elbow specific
    QDoubleSpinBox* elbowAngleSpin_ = nullptr;

    // Wire specific
    QLineEdit* wireTypeEdit_ = nullptr;
    QDoubleSpinBox* wireSizeSpin_ = nullptr;
    QDoubleSpinBox* wireResistanceSpin_ = nullptr;
    QDoubleSpinBox* wireVoltageSpin_ = nullptr;

    // Controller specific
    QSpinBox* controllerStationsSpin_ = nullptr;

    // Light specific
    QDoubleSpinBox* lightRatingWSpin_ = nullptr;
    QDoubleSpinBox* lightVoltageVSpin_ = nullptr;
    QDoubleSpinBox* lightVoltTolAboveSpin_ = nullptr;
    QDoubleSpinBox* lightVoltTolBelowSpin_ = nullptr;

    // OtherElectric specific
    QDoubleSpinBox* otherElecRatingWSpin_ = nullptr;
    QDoubleSpinBox* otherElecVoltageVSpin_ = nullptr;

    // Miscellaneous specific
    QLabel* miscSize1Label_ = nullptr;
    QDoubleSpinBox* miscSize1Spin_ = nullptr;
    QLabel* miscSize2Label_ = nullptr;
    QDoubleSpinBox* miscSize2Spin_ = nullptr;

    // PipeFittingMatch specific
    QLineEdit* pfmPipeTypeEdit_ = nullptr;
    QComboBox* pfmGenderCombo_ = nullptr;
    QLineEdit* pfmConnTypeEdit_ = nullptr;
    QLineEdit* pfmFittingTypeEdit_ = nullptr;
    QDoubleSpinBox* pfmMaxAngleSpin_ = nullptr;
    QDoubleSpinBox* pfmExtraPctSpin_ = nullptr;
    QLabel* pfmRoundingLabel_ = nullptr;
    QDoubleSpinBox* pfmRoundingSpin_ = nullptr;
    QLabel* pfmRollLenLabel_ = nullptr;
    QDoubleSpinBox* pfmRollLenSpin_ = nullptr;

    // SupplierMultiplier specific
    QLineEdit* supCodeEdit_ = nullptr;
    QLineEdit* supDescEdit_ = nullptr;
    QComboBox* supBasePriceCombo_ = nullptr;
    QDoubleSpinBox* supMultASpin_ = nullptr;
    QCheckBox* supMultBCheck_ = nullptr;
    QDoubleSpinBox* supMultBSpin_ = nullptr;
    QCheckBox* supMultCCheck_ = nullptr;
    QDoubleSpinBox* supMultCSpin_ = nullptr;
    QCheckBox* supMultDCheck_ = nullptr;
    QDoubleSpinBox* supMultDSpin_ = nullptr;

    // Assembly member editor
    QGroupBox* assemblyGroupBox_ = nullptr;
    QTableWidget* assemblyTable_ = nullptr;
    QPushButton* assemblyAddBtn_ = nullptr;
    QPushButton* assemblyRemoveBtn_ = nullptr;
    QPushButton* assemblyRecalcBtn_ = nullptr;

    // Editable connection ports (all 10 port-bearing groups)
    QGroupBox* connectionPortsBox_ = nullptr;
    PortEditorWidgets port1_;
    PortEditorWidgets port2_;

    QPushButton* applyChangesButton_ = nullptr;

    // Status bar permanent widgets
    QLabel* fileStatusLabel_ = nullptr;
    QLabel* unitsStatusLabel_ = nullptr;
    QLabel* itemCountStatusLabel_ = nullptr;

    // Runtime state
    QString lastError_;
    irrigation::core::ErrorCode lastErrorCode_ = irrigation::core::ErrorCode::Ok;
    bool refreshing_ = false;

    // Find state for F3 / Shift+F3
    QString lastFindText_;
    int lastFindFieldIndex_ = 0;
    int lastFindScopeIndex_ = 0;
    bool lastFindCaseSensitive_ = false;

    // Saved queries & catalog editor options (QSettings-backed)
    std::vector<std::pair<QString, QString>> savedQueries_;
    bool warnBeforeDelete_ = true;
    bool inspectorDirty_ = false;
    QString appliedFilterText_;
    bool inspectorLoading_ = false;
    std::optional<std::size_t> inspectedIndex_;
    Section inspectedSection_ = Section::Pipes;
    bool showInternalErrors_ = true;
    bool showQueryTab_ = true;
};

}  // namespace irrigation::ui
