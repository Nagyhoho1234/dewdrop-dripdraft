// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "line_types.hpp"
#include "number_locale.hpp"
#include "settings_sheet_dialog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <set>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTabWidget>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

constexpr const char* kSettingsOrg = "IrrigationApp";
constexpr const char* kSettingsApp = "IrrigationApp";
constexpr const char* kUiPrefsGroup = "SettingsSheetUiDefaults";

constexpr int kLayerOrigIndexRole = Qt::UserRole + 1;

// Line-width cell editor: 2 decimals so values such as 0.25 / 0.35 survive editing.
class LineWidthDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&,
                          const QModelIndex&) const override {
        auto* sb = new QDoubleSpinBox(parent);
        sb->setDecimals(2);
        sb->setRange(0.01, 100.0);
        sb->setSingleStep(0.05);
        return sb;
    }
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        if (auto* sb = qobject_cast<QDoubleSpinBox*>(editor)) {
            sb->setValue(index.data(Qt::EditRole).toDouble());
        }
    }
    void setModelData(QWidget* editor, QAbstractItemModel* model,
                      const QModelIndex& index) const override {
        if (auto* sb = qobject_cast<QDoubleSpinBox*>(editor)) {
            sb->interpretText();
            const double nv = sb->value();
            // Don't touch untouched cells: opening+closing must not round 0.125 -> 0.13.
            if (std::abs(nv - index.data(Qt::EditRole).toDouble()) >= 0.005) {
                model->setData(index, nv, Qt::EditRole);
            }
        }
    }
};

QString entityTypeDisplayName(irrigation::core::EntityType type) {
    using irrigation::core::EntityType;
    switch (type) {
        case EntityType::WaterSupply: return QStringLiteral("Water Supply");
        case EntityType::Pipe: return QStringLiteral("Pipe");
        case EntityType::Tape: return QStringLiteral("Tape");
        case EntityType::ControlValve: return QStringLiteral("Control Valve");
        case EntityType::Outlet: return QStringLiteral("Outlet");
        case EntityType::Pump: return QStringLiteral("Pump");
        case EntityType::MiscHydraulic: return QStringLiteral("Misc. Hydraulic");
        case EntityType::HydraulicJunction: return QStringLiteral("Hydraulic Junction");
        case EntityType::IrrigationArea: return QStringLiteral("Irrigation Area");
        case EntityType::Contour: return QStringLiteral("Contour");
        case EntityType::SpotHeight: return QStringLiteral("Spot Height");
        case EntityType::Wire: return QStringLiteral("Wire");
        case EntityType::Controller: return QStringLiteral("Controller");
        case EntityType::Light: return QStringLiteral("Light");
        case EntityType::MiscElectrical: return QStringLiteral("Misc. Electrical");
        case EntityType::ElectricalJunction: return QStringLiteral("Electrical Junction");
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometric");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Entity");
}

QColor toQColor(const irrigation::core::ColorRgba& c) {
    return QColor(c.r, c.g, c.b, c.a);
}

irrigation::core::ColorRgba toColorRgba(const QColor& c) {
    return irrigation::core::ColorRgba{
        static_cast<std::uint8_t>(std::clamp(c.red(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.green(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.blue(), 0, 255)),
        static_cast<std::uint8_t>(std::clamp(c.alpha(), 0, 255))
    };
}

void setComboByData(QComboBox* combo, int value) {
    if (!combo) {
        return;
    }
    const int idx = combo->findData(value);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }
}

void populateWheelModCombo(QComboBox* combo) {
    combo->addItem(QStringLiteral("Mouse Wheel"), 0);
    combo->addItem(QStringLiteral("Shift + Mouse Wheel"), 1);
    combo->addItem(QStringLiteral("Control + Mouse Wheel"), 2);
    combo->addItem(QStringLiteral("Alt + Mouse Wheel"), 3);
}

bool containsSnapMode(const std::vector<irrigation::core::SnapMode>& modes,
                      irrigation::core::SnapMode target) {
    return std::find(modes.begin(), modes.end(), target) != modes.end();
}

QString serializeSnapModes(const std::vector<irrigation::core::SnapMode>& modes) {
    QStringList parts;
    for (const auto m : modes) {
        parts.push_back(QString::number(static_cast<int>(m)));
    }
    return parts.join(QLatin1Char(','));
}

std::vector<irrigation::core::SnapMode> deserializeSnapModes(const QString& text) {
    std::vector<irrigation::core::SnapMode> modes;
    if (text.trimmed().isEmpty()) {
        return modes;
    }
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        bool ok = false;
        const int v = p.trimmed().toInt(&ok);
        if (ok && v >= static_cast<int>(irrigation::core::SnapMode::Midpoint) &&
            v <= static_cast<int>(irrigation::core::SnapMode::Parallel)) {
            modes.push_back(static_cast<irrigation::core::SnapMode>(v));
        }
    }
    return modes;
}

QString summarizeRunningSnaps(bool enabled,
                              const std::vector<irrigation::core::SnapMode>& modes) {
    if (!enabled) {
        return QStringLiteral("Running Snaps: Off");
    }
    return QStringLiteral("Running Snaps: On (%1 active mode(s))")
        .arg(static_cast<qulonglong>(modes.size()));
}

QWidget* wrapInScrollArea(QWidget* content, QWidget* parent) {
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

QHBoxLayout* makePathRow(QLineEdit* edit,
                         QWidget* parent,
                         const QString& buttonObjectName,
                         std::function<void()> onBrowse) {
    auto* row = new QHBoxLayout();
    row->addWidget(edit, 1);
    auto* btn = new QPushButton(QStringLiteral("..."), parent);
    btn->setObjectName(buttonObjectName);
    btn->setFixedWidth(34);
    QObject::connect(btn, &QPushButton::clicked, parent, std::move(onBrowse));
    row->addWidget(btn);
    return row;
}

}  // namespace

// ============================================================================
// RunningSnapsDialog
// ============================================================================

RunningSnapsDialog::RunningSnapsDialog(
    bool runningSnapsEnabled,
    const std::vector<irrigation::core::SnapMode>& activeModes,
    double percentValue,
    bool showAperture,
    bool showPreview,
    const QColor& previewColor,
    QWidget* parent)
    : QDialog(parent),
      previewColor_(previewColor.isValid() ? previewColor : QColor(0, 180, 0)) {
    setObjectName(QStringLiteral("runningSnapsDialog"));
    setWindowTitle(tr("Running Snaps"));
    resize(420, 340);

    auto* root = new QVBoxLayout(this);

    auto* typesGroup = new QGroupBox(tr("Type of Snap"), this);
    auto* typesGrid = new QGridLayout(typesGroup);

    using irrigation::core::SnapMode;
    endPtCheck_ = new QCheckBox(tr("End Pt"), typesGroup);
    endPtCheck_->setObjectName(QStringLiteral("rsEndPtCheck"));
    endPtCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Endpoint));

    objectCheck_ = new QCheckBox(tr("Object"), typesGroup);
    objectCheck_->setObjectName(QStringLiteral("rsObjectCheck"));
    objectCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Object));

    midpointCheck_ = new QCheckBox(tr("Midpoint"), typesGroup);
    midpointCheck_->setObjectName(QStringLiteral("rsMidpointCheck"));
    midpointCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Midpoint));

    intersectionCheck_ = new QCheckBox(tr("Intersection"), typesGroup);
    intersectionCheck_->setObjectName(QStringLiteral("rsIntersectionCheck"));
    intersectionCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Intersection));

    percentCheck_ = new QCheckBox(tr("Percentage:"), typesGroup);
    percentCheck_->setObjectName(QStringLiteral("rsPercentCheck"));
    percentCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Percent));

    percentSpin_ = new QDoubleSpinBox(typesGroup);
    percentSpin_->setObjectName(QStringLiteral("rsPercentSpin"));
    percentSpin_->setRange(-500.0, 500.0);
    percentSpin_->setDecimals(1);
    percentSpin_->setSuffix(QStringLiteral(" %"));
    percentSpin_->setValue(percentValue);
    percentSpin_->setEnabled(percentCheck_->isChecked());
    connect(percentCheck_, &QCheckBox::toggled, percentSpin_, &QWidget::setEnabled);

    perpendicularCheck_ = new QCheckBox(tr("Perpendicular"), typesGroup);
    perpendicularCheck_->setObjectName(QStringLiteral("rsPerpendicularCheck"));
    perpendicularCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Perpendicular));

    tangentCheck_ = new QCheckBox(tr("Tangent"), typesGroup);
    tangentCheck_->setObjectName(QStringLiteral("rsTangentCheck"));
    tangentCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Tangent));

    centerCheck_ = new QCheckBox(tr("Center"), typesGroup);
    centerCheck_->setObjectName(QStringLiteral("rsCenterCheck"));
    centerCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Center));

    quadrantCheck_ = new QCheckBox(tr("Quadrant"), typesGroup);
    quadrantCheck_->setObjectName(QStringLiteral("rsQuadrantCheck"));
    quadrantCheck_->setChecked(containsSnapMode(activeModes, SnapMode::Quadrant));

    typesGrid->addWidget(endPtCheck_, 0, 0);
    typesGrid->addWidget(perpendicularCheck_, 0, 1);
    typesGrid->addWidget(objectCheck_, 1, 0);
    typesGrid->addWidget(tangentCheck_, 1, 1);
    typesGrid->addWidget(midpointCheck_, 2, 0);
    typesGrid->addWidget(centerCheck_, 2, 1);
    typesGrid->addWidget(intersectionCheck_, 3, 0);
    typesGrid->addWidget(quadrantCheck_, 3, 1);

    auto* pctRow = new QHBoxLayout();
    pctRow->addWidget(percentCheck_);
    pctRow->addWidget(percentSpin_);
    typesGrid->addLayout(pctRow, 4, 0, 1, 2);
    root->addWidget(typesGroup);

    auto* optsGroup = new QGroupBox(tr("Options"), this);
    auto* optsLayout = new QFormLayout(optsGroup);

    masterEnabledCheck_ = new QCheckBox(tr("RN Snaps On"), optsGroup);
    masterEnabledCheck_->setObjectName(QStringLiteral("rsMasterEnabledCheck"));
    masterEnabledCheck_->setChecked(runningSnapsEnabled);

    showApertureCheck_ = new QCheckBox(tr("Show Aperture"), optsGroup);
    showApertureCheck_->setObjectName(QStringLiteral("rsShowApertureCheck"));
    showApertureCheck_->setChecked(showAperture);

    showPreviewCheck_ = new QCheckBox(tr("Show Preview"), optsGroup);
    showPreviewCheck_->setObjectName(QStringLiteral("rsShowPreviewCheck"));
    showPreviewCheck_->setChecked(showPreview);

    previewColorButton_ = new QPushButton(optsGroup);
    previewColorButton_->setObjectName(QStringLiteral("rsPreviewColorButton"));
    updateColorButton(previewColorButton_, previewColor_);
    connect(previewColorButton_, &QPushButton::clicked,
            this, &RunningSnapsDialog::onPickPreviewColor);

    optsLayout->addRow(QString(), masterEnabledCheck_);
    optsLayout->addRow(QString(), showApertureCheck_);
    optsLayout->addRow(showPreviewCheck_, previewColorButton_);
    root->addWidget(optsGroup);

    auto* footer = new QHBoxLayout();
    auto* enableAllBtn = new QPushButton(tr("Enable All Snaps"), this);
    enableAllBtn->setObjectName(QStringLiteral("rsEnableAllButton"));
    connect(enableAllBtn, &QPushButton::clicked,
            this, &RunningSnapsDialog::onEnableAllClicked);
    footer->addWidget(enableAllBtn);
    footer->addStretch();

    auto* cancelBtn = new QPushButton(tr("Cancel"), this);
    cancelBtn->setObjectName(QStringLiteral("rsCancelButton"));
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto* okBtn = new QPushButton(tr("OK"), this);
    okBtn->setObjectName(QStringLiteral("rsOkButton"));
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);

    footer->addWidget(cancelBtn);
    footer->addWidget(okBtn);
    root->addLayout(footer);
}

bool RunningSnapsDialog::runningSnapsEnabled() const {
    return masterEnabledCheck_ && masterEnabledCheck_->isChecked();
}

std::vector<irrigation::core::SnapMode> RunningSnapsDialog::activeSnapModes() const {
    using irrigation::core::SnapMode;
    std::vector<SnapMode> modes;
    if (endPtCheck_ && endPtCheck_->isChecked()) modes.push_back(SnapMode::Endpoint);
    if (objectCheck_ && objectCheck_->isChecked()) modes.push_back(SnapMode::Object);
    if (midpointCheck_ && midpointCheck_->isChecked()) modes.push_back(SnapMode::Midpoint);
    if (intersectionCheck_ && intersectionCheck_->isChecked()) modes.push_back(SnapMode::Intersection);
    if (percentCheck_ && percentCheck_->isChecked()) modes.push_back(SnapMode::Percent);
    if (perpendicularCheck_ && perpendicularCheck_->isChecked()) modes.push_back(SnapMode::Perpendicular);
    if (tangentCheck_ && tangentCheck_->isChecked()) modes.push_back(SnapMode::Tangent);
    if (centerCheck_ && centerCheck_->isChecked()) modes.push_back(SnapMode::Center);
    if (quadrantCheck_ && quadrantCheck_->isChecked()) modes.push_back(SnapMode::Quadrant);
    return modes;
}

double RunningSnapsDialog::percentSnapValue() const {
    return percentSpin_ ? percentSpin_->value() : 50.0;
}

bool RunningSnapsDialog::showAperture() const {
    return showApertureCheck_ && showApertureCheck_->isChecked();
}

bool RunningSnapsDialog::showPreview() const {
    return showPreviewCheck_ && showPreviewCheck_->isChecked();
}

QColor RunningSnapsDialog::previewColor() const {
    return previewColor_;
}

void RunningSnapsDialog::onEnableAllClicked() {
    endPtCheck_->setChecked(true);
    objectCheck_->setChecked(true);
    midpointCheck_->setChecked(true);
    intersectionCheck_->setChecked(true);
    percentCheck_->setChecked(true);
    perpendicularCheck_->setChecked(true);
    tangentCheck_->setChecked(true);
    centerCheck_->setChecked(true);
    quadrantCheck_->setChecked(true);
    masterEnabledCheck_->setChecked(true);
}

void RunningSnapsDialog::onPickPreviewColor() {
    const QColor chosen = QColorDialog::getColor(
        previewColor_, this, tr("Select Snap Preview Color"));
    if (chosen.isValid()) {
        previewColor_ = chosen;
        updateColorButton(previewColorButton_, previewColor_);
    }
}

void RunningSnapsDialog::updateColorButton(QPushButton* button, const QColor& color) {
    if (!button) {
        return;
    }
    button->setText(color.name(QColor::HexRgb).toUpper());
    const int lum = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    const QString fg = lum > 140 ? QStringLiteral("#111111") : QStringLiteral("#FFFFFF");
    button->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; padding: 3px 8px;")
            .arg(color.name(QColor::HexRgb), fg));
}

// ============================================================================
// SettingsSheetDialog
// ============================================================================

SettingsSheetDialog::SettingsSheetDialog(
    const SettingsSheetState& initialState,
    SettingsTab initialTab,
    QWidget* parent)
    : QDialog(parent),
      state_(initialState),
      runningSnapsEnabled_(initialState.runningSnapsEnabled),
      runningSnapModes_(initialState.runningSnapModes),
      percentSnapValue_(initialState.percentSnapValue),
      showSnapAperture_(initialState.showSnapAperture),
      showSnapPreview_(initialState.showSnapPreview),
      snapPreviewColor_(initialState.snapPreviewColor),
      cursorColor_(initialState.cursorColor),
      rubberbandColor_(initialState.rubberbandColor),
      backgroundColor_(initialState.backgroundColor),
      selectionColor_(initialState.selectionColor) {
    setObjectName(QStringLiteral("settingsSheetDialog"));
    setWindowTitle(tr("Settings"));
    resize(780, 560);

    auto* root = new QVBoxLayout(this);

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setObjectName(QStringLiteral("settingsTabWidget"));
    tabWidget_->setUsesScrollButtons(true);

    // Exact spec order (14 tabs):
    tabWidget_->addTab(wrapInScrollArea(buildUnitsTab(), tabWidget_), tr("Units"));
    tabWidget_->addTab(wrapInScrollArea(buildIrrigationItemsTab(), tabWidget_), tr("Irrigation Items"));
    tabWidget_->addTab(wrapInScrollArea(buildIrrigationDesignSpecificTab(), tabWidget_), tr("Irrigation - Design Specific"));
    tabWidget_->addTab(wrapInScrollArea(buildDesignDetailsTab(), tabWidget_), tr("Design Details"));
    tabWidget_->addTab(wrapInScrollArea(buildMiscTab(), tabWidget_), tr("Misc"));
    tabWidget_->addTab(wrapInScrollArea(buildSnapTab(), tabWidget_), tr("Snap"));
    tabWidget_->addTab(wrapInScrollArea(buildGridOriginTab(), tabWidget_), tr("Grid/Origin"));
    tabWidget_->addTab(buildLayersTab(), tr("Layers"));
    tabWidget_->addTab(wrapInScrollArea(buildDrawingTab(), tabWidget_), tr("Drawing"));
    tabWidget_->addTab(wrapInScrollArea(buildMouseTab(), tabWidget_), tr("Mouse"));
    tabWidget_->addTab(wrapInScrollArea(buildNamesTab(), tabWidget_), tr("Names"));
    tabWidget_->addTab(wrapInScrollArea(buildCompanyTab(), tabWidget_), tr("Company"));
    tabWidget_->addTab(wrapInScrollArea(buildClientTab(), tabWidget_), tr("Client"));
    tabWidget_->addTab(buildLabelsTab(), tr("Labels"));

    connect(tabWidget_, &QTabWidget::currentChanged,
            this, &SettingsSheetDialog::onTabChanged);
    root->addWidget(tabWidget_, 1);

    // Footer bar across all 14 tabs
    auto* footer = new QHBoxLayout();
    restoreDefaultsButton_ = new QPushButton(tr("Restore Defaults"), this);
    restoreDefaultsButton_->setObjectName(QStringLiteral("settingsRestoreDefaultsButton"));
    connect(restoreDefaultsButton_, &QPushButton::clicked,
            this, &SettingsSheetDialog::onRestoreDefaultsClicked);

    saveAsDefaultsButton_ = new QPushButton(tr("Save As Defaults"), this);
    saveAsDefaultsButton_->setObjectName(QStringLiteral("settingsSaveAsDefaultsButton"));
    connect(saveAsDefaultsButton_, &QPushButton::clicked,
            this, &SettingsSheetDialog::onSaveAsDefaultsClicked);

    okButton_ = new QPushButton(tr("OK"), this);
    okButton_->setObjectName(QStringLiteral("settingsOkButton"));
    okButton_->setDefault(true);
    connect(okButton_, &QPushButton::clicked,
            this, &SettingsSheetDialog::onAcceptClicked);

    cancelButton_ = new QPushButton(tr("Cancel"), this);
    cancelButton_->setObjectName(QStringLiteral("settingsCancelButton"));
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);

    helpButton_ = new QPushButton(tr("Help"), this);
    helpButton_->setObjectName(QStringLiteral("settingsHelpButton"));
    connect(helpButton_, &QPushButton::clicked,
            this, &SettingsSheetDialog::onHelpClicked);

    footer->addWidget(restoreDefaultsButton_);
    footer->addWidget(saveAsDefaultsButton_);
    footer->addStretch();
    footer->addWidget(okButton_);
    footer->addWidget(cancelButton_);
    footer->addWidget(helpButton_);
    root->addLayout(footer);

    if (auto* companyPage = tabWidget_->widget(static_cast<int>(SettingsTab::Company))) {
        for (auto* edit : companyPage->findChildren<QLineEdit*>()) {
            connect(edit, &QLineEdit::textEdited, this, [this]() {
                companyDirty_ = true;
                updateSaveAsDefaultsState();
            });
        }
    }
    applyStateToWidgets(state_);
    openTab(initialTab);
    updateSaveAsDefaultsState();
}

void SettingsSheetDialog::openTab(SettingsTab tab) {
    if (!tabWidget_) {
        return;
    }
    const int idx = std::clamp(static_cast<int>(tab), 0, tabWidget_->count() - 1);
    tabWidget_->setCurrentIndex(idx);
    updateSaveAsDefaultsState();
}

SettingsTab SettingsSheetDialog::currentTab() const {
    if (!tabWidget_) {
        return SettingsTab::Units;
    }
    return static_cast<SettingsTab>(std::clamp(tabWidget_->currentIndex(), 0, 13));
}

SettingsSheetState SettingsSheetDialog::state() const {
    return state_;
}

QPushButton* SettingsSheetDialog::saveAsDefaultsButton() const {
    return saveAsDefaultsButton_;
}

bool SettingsSheetDialog::isSystemScopedTab(SettingsTab tab) noexcept {
    return tab == SettingsTab::IrrigationItems ||
           tab == SettingsTab::Drawing ||
           tab == SettingsTab::Snap;
}

void SettingsSheetDialog::loadSavedUiPreferences(SettingsSheetState& state) {
    QSettings s(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    s.beginGroup(QString::fromLatin1(kUiPrefsGroup));

    state.fullCrosshairs = s.value(QStringLiteral("fullCrosshairs"), state.fullCrosshairs).toBool();
    if (s.contains(QStringLiteral("cursorColor"))) {
        const QColor c(s.value(QStringLiteral("cursorColor")).toString());
        if (c.isValid()) state.cursorColor = c;
    }
    state.circularCursorEnabled = s.value(QStringLiteral("circularCursorEnabled"), state.circularCursorEnabled).toBool();
    state.circularCursorRadiusM = s.value(QStringLiteral("circularCursorRadiusM"), state.circularCursorRadiusM).toDouble();
    if (s.contains(QStringLiteral("rubberbandColor"))) {
        const QColor c(s.value(QStringLiteral("rubberbandColor")).toString());
        if (c.isValid()) state.rubberbandColor = c;
    }
    if (s.contains(QStringLiteral("backgroundColor"))) {
        const QColor c(s.value(QStringLiteral("backgroundColor")).toString());
        if (c.isValid()) state.backgroundColor = c;
    }
    if (s.contains(QStringLiteral("selectionColor"))) {
        const QColor c(s.value(QStringLiteral("selectionColor")).toString());
        if (c.isValid()) state.selectionColor = c;
    }
    state.zoomFactor = s.value(QStringLiteral("zoomFactor"), state.zoomFactor).toDouble();
    state.orthoEnabled = s.value(QStringLiteral("orthoEnabled"), state.orthoEnabled).toBool();
    state.orthoAngleDeg = s.value(QStringLiteral("orthoAngleDeg"), state.orthoAngleDeg).toDouble();

    state.zoomWheelMod = s.value(QStringLiteral("zoomWheelMod"), state.zoomWheelMod).toInt();
    state.zoomWheelReverse = s.value(QStringLiteral("zoomWheelReverse"), state.zoomWheelReverse).toBool();
    state.vScrollWheelMod = s.value(QStringLiteral("vScrollWheelMod"), state.vScrollWheelMod).toInt();
    state.vScrollWheelReverse = s.value(QStringLiteral("vScrollWheelReverse"), state.vScrollWheelReverse).toBool();
    state.hScrollWheelMod = s.value(QStringLiteral("hScrollWheelMod"), state.hScrollWheelMod).toInt();
    state.hScrollWheelReverse = s.value(QStringLiteral("hScrollWheelReverse"), state.hScrollWheelReverse).toBool();
    state.showScrollBars = s.value(QStringLiteral("showScrollBars"), state.showScrollBars).toBool();
    state.multiselect = s.value(QStringLiteral("multiselect"), state.multiselect).toBool();

    state.zoneNameTemplate = s.value(QStringLiteral("zoneNameTemplate"), QString::fromStdString(state.zoneNameTemplate)).toString().toStdString();
    state.zoneNameStart = s.value(QStringLiteral("zoneNameStart"), state.zoneNameStart).toInt();
    state.supplyNameTemplate = s.value(QStringLiteral("supplyNameTemplate"), QString::fromStdString(state.supplyNameTemplate)).toString().toStdString();
    state.supplyNameStart = s.value(QStringLiteral("supplyNameStart"), state.supplyNameStart).toInt();
    state.areaNameTemplate = s.value(QStringLiteral("areaNameTemplate"), QString::fromStdString(state.areaNameTemplate)).toString().toStdString();
    state.areaNameStart = s.value(QStringLiteral("areaNameStart"), state.areaNameStart).toInt();

    state.defaultLateralLineWidth = s.value(QStringLiteral("defaultLateralLineWidth"), state.defaultLateralLineWidth).toDouble();
    state.defaultMainlineLineWidth = s.value(QStringLiteral("defaultMainlineLineWidth"), state.defaultMainlineLineWidth).toDouble();
    state.defaultZonePipeLineWidth = s.value(QStringLiteral("defaultZonePipeLineWidth"), state.defaultZonePipeLineWidth).toDouble();
    state.defaultWireLineWidth = s.value(QStringLiteral("defaultWireLineWidth"), state.defaultWireLineWidth).toDouble();
    state.createWettedRadii = s.value(QStringLiteral("createWettedRadii"), state.createWettedRadii).toBool();
    state.rotateWettedRadiiIndependently = s.value(QStringLiteral("rotateWettedRadiiIndependently"), state.rotateWettedRadiiIndependently).toBool();

    state.showSnapAperture = s.value(QStringLiteral("showSnapAperture"), state.showSnapAperture).toBool();
    state.showSnapPreview = s.value(QStringLiteral("showSnapPreview"), state.showSnapPreview).toBool();
    if (s.contains(QStringLiteral("snapPreviewColor"))) {
        const QColor c(s.value(QStringLiteral("snapPreviewColor")).toString());
        if (c.isValid()) state.snapPreviewColor = c;
    }
    state.runningSnapsEnabled = s.value(QStringLiteral("runningSnapsEnabled"), state.runningSnapsEnabled).toBool();
    if (s.contains(QStringLiteral("runningSnapModes"))) {
        state.runningSnapModes = deserializeSnapModes(s.value(QStringLiteral("runningSnapModes")).toString());
    }
    state.percentSnapValue = s.value(QStringLiteral("percentSnapValue"), state.percentSnapValue).toDouble();

    state.displayHatches = s.value(QStringLiteral("displayHatches"), state.displayHatches).toBool();
    state.displayFills = s.value(QStringLiteral("displayFills"), state.displayFills).toBool();
    state.displayLineTypes = s.value(QStringLiteral("displayLineTypes"), state.displayLineTypes).toBool();
    state.displayLineWidths = s.value(QStringLiteral("displayLineWidths"), state.displayLineWidths).toBool();

    state.drawingSymbolsPath = s.value(QStringLiteral("drawingSymbolsPath"), state.drawingSymbolsPath).toString();
    state.plotLayoutPath = s.value(QStringLiteral("plotLayoutPath"), state.plotLayoutPath).toString();
    state.designsPath = s.value(QStringLiteral("designsPath"), state.designsPath).toString();
    state.reportsPath = s.value(QStringLiteral("reportsPath"), state.reportsPath).toString();
    state.catalogPath = s.value(QStringLiteral("catalogPath"), state.catalogPath).toString();

    state.cutPipeToleranceMm = s.value(QStringLiteral("cutPipeToleranceMm"), state.cutPipeToleranceMm).toDouble();
    state.cutPipeLengthFactor = s.value(QStringLiteral("cutPipeLengthFactor"), state.cutPipeLengthFactor).toDouble();
    state.valveConnectorToleranceM = s.value(QStringLiteral("valveConnectorToleranceM"), state.valveConnectorToleranceM).toDouble();

    state.debugObjectInfo = s.value(QStringLiteral("debugObjectInfo"), state.debugObjectInfo).toBool();
    state.hydraulicObjectInfo = s.value(QStringLiteral("hydraulicObjectInfo"), state.hydraulicObjectInfo).toBool();

    s.endGroup();
}

// ============================================================================
// Tab Builders
// ============================================================================

QWidget* SettingsSheetDialog::buildUnitsTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsUnitsTab"));
    auto* layout = new QVBoxLayout(page);

    auto* unitsGroup = new QGroupBox(tr("Select Units"), page);
    auto* grid = new QGridLayout(unitsGroup);

    using namespace irrigation::core;

    outletFlowUnitCombo_ = new QComboBox(unitsGroup);
    outletFlowUnitCombo_->addItem(QStringLiteral("L/h"), static_cast<int>(FlowUnit::LitersPerHour));
    outletFlowUnitCombo_->addItem(QStringLiteral("L/min"), static_cast<int>(FlowUnit::LitersPerMinute));
    outletFlowUnitCombo_->addItem(QStringLiteral("US gph"), static_cast<int>(FlowUnit::UsGph));
    outletFlowUnitCombo_->addItem(QStringLiteral("US gpm"), static_cast<int>(FlowUnit::UsGpm));

    flowUnitCombo_ = new QComboBox(unitsGroup);
    flowUnitCombo_->setObjectName(QStringLiteral("settingsFlowUnitCombo"));
    flowUnitCombo_->addItem(QStringLiteral("L/min"), static_cast<int>(FlowUnit::LitersPerMinute));
    flowUnitCombo_->addItem(QStringLiteral("L/s"), static_cast<int>(FlowUnit::LitersPerSecond));
    flowUnitCombo_->addItem(QStringLiteral("m\u00B3/h"), static_cast<int>(FlowUnit::CubicMetersPerHour));
    flowUnitCombo_->addItem(QStringLiteral("US gpm"), static_cast<int>(FlowUnit::UsGpm));

    pressureUnitCombo_ = new QComboBox(unitsGroup);
    pressureUnitCombo_->setObjectName(QStringLiteral("settingsPressureUnitCombo"));
    pressureUnitCombo_->addItem(QStringLiteral("m"), static_cast<int>(PressureUnit::MeterHead));
    pressureUnitCombo_->addItem(QStringLiteral("kPa"), static_cast<int>(PressureUnit::KPa));
    pressureUnitCombo_->addItem(QStringLiteral("bar"), static_cast<int>(PressureUnit::Bar));
    pressureUnitCombo_->addItem(QStringLiteral("psi"), static_cast<int>(PressureUnit::Psi));
    pressureUnitCombo_->addItem(QStringLiteral("ft"), static_cast<int>(PressureUnit::FootHead));

    volumeUnitCombo_ = new QComboBox(unitsGroup);
    volumeUnitCombo_->setObjectName(QStringLiteral("settingsVolumeUnitCombo"));
    volumeUnitCombo_->addItem(QStringLiteral("m\u00B3"), static_cast<int>(VolumeUnit::CubicMeters));
    volumeUnitCombo_->addItem(QStringLiteral("L"), static_cast<int>(VolumeUnit::Liters));
    volumeUnitCombo_->addItem(QStringLiteral("US gal"), static_cast<int>(VolumeUnit::UsGallons));
    volumeUnitCombo_->addItem(QStringLiteral("ft\u00B3"), static_cast<int>(VolumeUnit::CubicFeet));
    volumeUnitCombo_->addItem(QStringLiteral("ac-ft"), static_cast<int>(VolumeUnit::AcreFeet));

    distanceUnitCombo_ = new QComboBox(unitsGroup);
    distanceUnitCombo_->setObjectName(QStringLiteral("settingsDistanceUnitCombo"));
    distanceUnitCombo_->addItem(QStringLiteral("m"), static_cast<int>(LengthUnit::Meter));
    distanceUnitCombo_->addItem(QStringLiteral("ft"), static_cast<int>(LengthUnit::Foot));

    elevationUnitCombo_ = new QComboBox(unitsGroup);
    elevationUnitCombo_->addItem(QStringLiteral("m"), static_cast<int>(LengthUnit::Meter));
    elevationUnitCombo_->addItem(QStringLiteral("ft"), static_cast<int>(LengthUnit::Foot));

    angleUnitCombo_ = new QComboBox(unitsGroup);
    angleUnitCombo_->addItem(QStringLiteral("\u00B0"));
    angleUnitCombo_->setEnabled(false);

    importCadUnitCombo_ = new QComboBox(unitsGroup);
    importCadUnitCombo_->setObjectName(QStringLiteral("settingsImportCadUnitCombo"));
    importCadUnitCombo_->addItem(QStringLiteral("m"), static_cast<int>(LengthUnit::Meter));
    importCadUnitCombo_->addItem(QStringLiteral("mm"), static_cast<int>(LengthUnit::Millimeter));
    importCadUnitCombo_->addItem(QStringLiteral("cm"), static_cast<int>(LengthUnit::Centimeter));
    importCadUnitCombo_->addItem(QStringLiteral("ft"), static_cast<int>(LengthUnit::Foot));
    importCadUnitCombo_->addItem(QStringLiteral("in"), static_cast<int>(LengthUnit::Inch));

    flowPerLenUnitCombo_ = new QComboBox(unitsGroup);
    flowPerLenUnitCombo_->addItem(QStringLiteral("L/h/100m"), 0);
    flowPerLenUnitCombo_->addItem(QStringLiteral("US gpm/100ft"), 1);

    velocityUnitCombo_ = new QComboBox(unitsGroup);
    velocityUnitCombo_->setObjectName(QStringLiteral("settingsVelocityUnitCombo"));
    velocityUnitCombo_->addItem(QStringLiteral("m/s"), static_cast<int>(VelocityUnit::MetersPerSecond));
    velocityUnitCombo_->addItem(QStringLiteral("ft/s"), static_cast<int>(VelocityUnit::FeetPerSecond));

    areaUnitCombo_ = new QComboBox(unitsGroup);
    areaUnitCombo_->setObjectName(QStringLiteral("settingsAreaUnitCombo"));
    areaUnitCombo_->addItem(QStringLiteral("m\u00B2"), static_cast<int>(AreaUnit::SquareMeters));
    areaUnitCombo_->addItem(QStringLiteral("ha"), static_cast<int>(AreaUnit::Hectares));
    areaUnitCombo_->addItem(QStringLiteral("ft\u00B2"), static_cast<int>(AreaUnit::SquareFeet));
    areaUnitCombo_->addItem(QStringLiteral("acres"), static_cast<int>(AreaUnit::Acres));

    diameterUnitCombo_ = new QComboBox(unitsGroup);
    diameterUnitCombo_->setObjectName(QStringLiteral("settingsDiameterUnitCombo"));
    diameterUnitCombo_->addItem(QStringLiteral("mm"), static_cast<int>(LengthUnit::Millimeter));
    diameterUnitCombo_->addItem(QStringLiteral("in"), static_cast<int>(LengthUnit::Inch));

    depthUnitCombo_ = new QComboBox(unitsGroup);
    depthUnitCombo_->addItem(QStringLiteral("mm"), static_cast<int>(LengthUnit::Millimeter));
    depthUnitCombo_->addItem(QStringLiteral("in"), static_cast<int>(LengthUnit::Inch));

    precipUnitCombo_ = new QComboBox(unitsGroup);
    precipUnitCombo_->setObjectName(QStringLiteral("settingsPrecipUnitCombo"));
    precipUnitCombo_->addItem(QStringLiteral("mm/h"), static_cast<int>(PrecipitationUnit::MillimetersPerHour));
    precipUnitCombo_->addItem(QStringLiteral("in/h"), static_cast<int>(PrecipitationUnit::InchesPerHour));

    paperUnitCombo_ = new QComboBox(unitsGroup);
    paperUnitCombo_->setObjectName(QStringLiteral("settingsPaperUnitCombo"));
    paperUnitCombo_->addItem(QStringLiteral("mm"), static_cast<int>(PaperUnit::Millimeter));
    paperUnitCombo_->addItem(QStringLiteral("in"), static_cast<int>(PaperUnit::Inch));

    // Left column
    grid->addWidget(new QLabel(tr("Outlet Flow:"), unitsGroup), 0, 0);
    grid->addWidget(outletFlowUnitCombo_, 0, 1);
    grid->addWidget(new QLabel(tr("System/Zone Flow:"), unitsGroup), 1, 0);
    grid->addWidget(flowUnitCombo_, 1, 1);
    grid->addWidget(new QLabel(tr("Pressure:"), unitsGroup), 2, 0);
    grid->addWidget(pressureUnitCombo_, 2, 1);
    grid->addWidget(new QLabel(tr("Volume:"), unitsGroup), 3, 0);
    grid->addWidget(volumeUnitCombo_, 3, 1);
    grid->addWidget(new QLabel(tr("Distance:"), unitsGroup), 4, 0);
    grid->addWidget(distanceUnitCombo_, 4, 1);
    grid->addWidget(new QLabel(tr("Elevation:"), unitsGroup), 5, 0);
    grid->addWidget(elevationUnitCombo_, 5, 1);
    grid->addWidget(new QLabel(tr("Angle:"), unitsGroup), 6, 0);
    grid->addWidget(angleUnitCombo_, 6, 1);
    grid->addWidget(new QLabel(tr("Importing:"), unitsGroup), 7, 0);
    grid->addWidget(importCadUnitCombo_, 7, 1);

    // Right column
    grid->addWidget(new QLabel(tr("Flow/Len:"), unitsGroup), 0, 2);
    grid->addWidget(flowPerLenUnitCombo_, 0, 3);
    grid->addWidget(new QLabel(tr("Velocity:"), unitsGroup), 1, 2);
    grid->addWidget(velocityUnitCombo_, 1, 3);
    grid->addWidget(new QLabel(tr("Area:"), unitsGroup), 2, 2);
    grid->addWidget(areaUnitCombo_, 2, 3);
    grid->addWidget(new QLabel(tr("Diameter:"), unitsGroup), 3, 2);
    grid->addWidget(diameterUnitCombo_, 3, 3);
    grid->addWidget(new QLabel(tr("Depth:"), unitsGroup), 4, 2);
    grid->addWidget(depthUnitCombo_, 4, 3);
    grid->addWidget(new QLabel(tr("Intensity:"), unitsGroup), 5, 2);
    grid->addWidget(precipUnitCombo_, 5, 3);
    grid->addWidget(new QLabel(tr("Paper:"), unitsGroup), 6, 2);
    grid->addWidget(paperUnitCombo_, 6, 3);

    decimalPlacesSpin_ = new QSpinBox(unitsGroup);
    decimalPlacesSpin_->setObjectName(QStringLiteral("settingsDecimalPlacesSpin"));
    decimalPlacesSpin_->setRange(0, 6);
    grid->addWidget(new QLabel(tr("Number Decimal Places:"), unitsGroup), 7, 2);
    grid->addWidget(decimalPlacesSpin_, 7, 3);
    layout->addWidget(unitsGroup);

    auto* presetGroup = new QGroupBox(tr("Reset To Defaults"), page);
    auto* presetRow = new QHBoxLayout(presetGroup);
    auto* metricBtn = new QPushButton(tr("Metric"), presetGroup);
    metricBtn->setObjectName(QStringLiteral("settingsMetricPresetButton"));
    connect(metricBtn, &QPushButton::clicked, this, &SettingsSheetDialog::onMetricPresetClicked);
    auto* usBtn = new QPushButton(tr("US"), presetGroup);
    usBtn->setObjectName(QStringLiteral("settingsUsPresetButton"));
    connect(usBtn, &QPushButton::clicked, this, &SettingsSheetDialog::onUsPresetClicked);
    presetRow->addWidget(metricBtn);
    presetRow->addWidget(usBtn);
    presetRow->addStretch();
    layout->addWidget(presetGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildIrrigationItemsTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsIrrigationItemsTab"));
    auto* layout = new QVBoxLayout(page);

    auto* autoheadGroup = new QGroupBox(tr("Autohead Spacing Limits (%)"), page);
    auto* ahForm = new QFormLayout(autoheadGroup);
    autoheadMinPctSpin_ = new QDoubleSpinBox(autoheadGroup);
    autoheadMinPctSpin_->setRange(1.0, 200.0);
    autoheadMinPctSpin_->setSuffix(QStringLiteral(" %"));
    autoheadMaxPctSpin_ = new QDoubleSpinBox(autoheadGroup);
    autoheadMaxPctSpin_->setRange(1.0, 200.0);
    autoheadMaxPctSpin_->setSuffix(QStringLiteral(" %"));
    ahForm->addRow(tr("Min:"), autoheadMinPctSpin_);
    ahForm->addRow(tr("Max:"), autoheadMaxPctSpin_);
    layout->addWidget(autoheadGroup);

    auto* contourGroup = new QGroupBox(tr("Contours"), page);
    auto* contourForm = new QFormLayout(contourGroup);
    simplifyContoursCheck_ = new QCheckBox(tr("Simplify Contours"), contourGroup);
    simplifyContoursCheck_->setChecked(true);
    contourTolSpin_ = new QDoubleSpinBox(contourGroup);
    contourTolSpin_->setRange(0.0, 100.0);
    contourTolSpin_->setDecimals(3);
    contourTolSpin_->setSuffix(QStringLiteral(" m"));
    contourForm->addRow(QString(), simplifyContoursCheck_);
    contourForm->addRow(tr("Contour Simplification Tolerance:"), contourTolSpin_);
    layout->addWidget(contourGroup);

    auto* symGroup = new QGroupBox(tr("Database Symbols"), page);
    auto* symForm = new QFormLayout(symGroup);
    dbSymbolsPathEdit_ = new QLineEdit(symGroup);
    symForm->addRow(
        tr("Database Symbols Path:"),
        makePathRow(dbSymbolsPathEdit_, symGroup, QStringLiteral("browseDbSymbolsButton"), [this]() {
            browseDirectoryInto(dbSymbolsPathEdit_, tr("Select Database Symbols Folder"));
        }));
    layout->addWidget(symGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildIrrigationDesignSpecificTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsIrrigationDesignSpecificTab"));
    auto* layout = new QVBoxLayout(page);

    auto* dbGroup = new QGroupBox(tr("Component Database"), page);
    auto* dbForm = new QFormLayout(dbGroup);
    catalogPathEdit_ = new QLineEdit(dbGroup);
    catalogPathEdit_->setObjectName(QStringLiteral("settingsCatalogPathEdit"));
    dbForm->addRow(
        tr("Catalog Path:"),
        makePathRow(catalogPathEdit_, dbGroup, QStringLiteral("browseCatalogPathButton"), [this]() {
            browseFileInto(catalogPathEdit_, tr("Select Component Catalog"),
                           tr("Catalog Files (*.json *.db *.sqlite);;All Files (*.*)"));
        }));
    layout->addWidget(dbGroup);

    auto* sprayGroup = new QGroupBox(tr("Spraylines / Wetted Radii"), page);
    auto* sprayLayout = new QVBoxLayout(sprayGroup);
    createWettedRadiiCheck_ = new QCheckBox(tr("Create Wetted Radii"), sprayGroup);
    createWettedRadiiCheck_->setObjectName(QStringLiteral("settingsCreateWettedRadiiCheck"));
    rotateWettedRadiiCheck_ = new QCheckBox(tr("Rotate Wetted Radii Independently"), sprayGroup);
    rotateWettedRadiiCheck_->setObjectName(QStringLiteral("settingsRotateWettedRadiiCheck"));
    sprayLayout->addWidget(createWettedRadiiCheck_);
    sprayLayout->addWidget(rotateWettedRadiiCheck_);
    layout->addWidget(sprayGroup);

    auto* linesGroup = new QGroupBox(tr("Default Line Widths"), page);
    auto* linesForm = new QFormLayout(linesGroup);
    lateralLineWidthSpin_ = new QDoubleSpinBox(linesGroup);
    lateralLineWidthSpin_->setRange(0.1, 15.0);
    lateralLineWidthSpin_->setDecimals(1);
    mainlineLineWidthSpin_ = new QDoubleSpinBox(linesGroup);
    mainlineLineWidthSpin_->setRange(0.1, 15.0);
    mainlineLineWidthSpin_->setDecimals(1);
    zonePipeLineWidthSpin_ = new QDoubleSpinBox(linesGroup);
    zonePipeLineWidthSpin_->setRange(0.1, 15.0);
    zonePipeLineWidthSpin_->setDecimals(1);
    wireLineWidthSpin_ = new QDoubleSpinBox(linesGroup);
    wireLineWidthSpin_->setRange(0.1, 15.0);
    wireLineWidthSpin_->setDecimals(1);
    linesForm->addRow(tr("Laterals:"), lateralLineWidthSpin_);
    linesForm->addRow(tr("Mainline Pipes:"), mainlineLineWidthSpin_);
    linesForm->addRow(tr("Zone Pipes:"), zonePipeLineWidthSpin_);
    linesForm->addRow(tr("Wires:"), wireLineWidthSpin_);
    layout->addWidget(linesGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildDesignDetailsTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsDesignDetailsTab"));
    auto* layout = new QVBoxLayout(page);

    auto* headGroup = new QGroupBox(tr("Headings"), page);
    auto* headForm = new QFormLayout(headGroup);
    ddSiteTitleEdit_ = new QLineEdit(headGroup);
    ddDateEdit_ = new QLineEdit(headGroup);
    ddDescriptionEdit_ = new QLineEdit(headGroup);
    ddNotesEdit_ = new QPlainTextEdit(headGroup);
    ddNotesEdit_->setMaximumHeight(80);
    headForm->addRow(tr("Site / Title:"), ddSiteTitleEdit_);
    headForm->addRow(tr("Date:"), ddDateEdit_);
    headForm->addRow(tr("Description:"), ddDescriptionEdit_);
    headForm->addRow(tr("Notes / Comments:"), ddNotesEdit_);
    layout->addWidget(headGroup);

    auto* miscGroup = new QGroupBox(tr("Miscellaneous"), page);
    auto* miscForm = new QFormLayout(miscGroup);
    ddRepNameEdit_ = new QLineEdit(miscGroup);
    ddRepCompanyEdit_ = new QLineEdit(miscGroup);
    ddJobAddressEdit_ = new QLineEdit(miscGroup);
    ddQuoteNumberEdit_ = new QLineEdit(miscGroup);
    ddApprovalDateEdit_ = new QLineEdit(miscGroup);
    ddStartDateEdit_ = new QLineEdit(miscGroup);
    ddEndDateEdit_ = new QLineEdit(miscGroup);
    ddLaborHoursSpin_ = new QDoubleSpinBox(miscGroup);
    ddLaborHoursSpin_->setRange(0.0, 100000.0);
    ddLaborHoursSpin_->setDecimals(2);
    ddMileageSpin_ = new QDoubleSpinBox(miscGroup);
    ddMileageSpin_->setRange(0.0, 1000000.0);
    ddMileageSpin_->setDecimals(2);
    miscForm->addRow(tr("Rep Name:"), ddRepNameEdit_);
    miscForm->addRow(tr("Rep Company:"), ddRepCompanyEdit_);
    miscForm->addRow(tr("Job Address:"), ddJobAddressEdit_);
    miscForm->addRow(tr("Quote Number:"), ddQuoteNumberEdit_);
    miscForm->addRow(tr("Acceptance Date:"), ddApprovalDateEdit_);
    miscForm->addRow(tr("Commencement Date:"), ddStartDateEdit_);
    miscForm->addRow(tr("Completion Date:"), ddEndDateEdit_);
    miscForm->addRow(tr("Labor (hours):"), ddLaborHoursSpin_);
    miscForm->addRow(tr("Mileage:"), ddMileageSpin_);
    layout->addWidget(miscGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildMiscTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsMiscTab"));
    auto* layout = new QVBoxLayout(page);

    auto* sigGroup = new QGroupBox(tr("Signatory & Designer"), page);
    auto* sigForm = new QFormLayout(sigGroup);
    miscSignatoryEdit_ = new QLineEdit(sigGroup);
    miscSignatoryTitleEdit_ = new QLineEdit(sigGroup);
    miscDesignerEdit_ = new QLineEdit(sigGroup);
    sigForm->addRow(tr("Signatory:"), miscSignatoryEdit_);
    sigForm->addRow(tr("Signatory Title:"), miscSignatoryTitleEdit_);
    sigForm->addRow(tr("Designer:"), miscDesignerEdit_);
    layout->addWidget(sigGroup);

    auto* sizeGroup = new QGroupBox(tr("Design Size"), page);
    auto* sizeLayout = new QFormLayout(sizeGroup);
    auto* radioRow = new QHBoxLayout();
    designSizeSmallRadio_ = new QRadioButton(tr("Small (\u2264 100 m)"), sizeGroup);
    designSizeMediumRadio_ = new QRadioButton(tr("Medium (\u2264 500 m)"), sizeGroup);
    designSizeLargeRadio_ = new QRadioButton(tr("Large (> 500 m)"), sizeGroup);
    radioRow->addWidget(designSizeSmallRadio_);
    radioRow->addWidget(designSizeMediumRadio_);
    radioRow->addWidget(designSizeLargeRadio_);
    baseSymbolSizeSpin_ = new QDoubleSpinBox(sizeGroup);
    baseSymbolSizeSpin_->setRange(0.01, 100.0);
    baseSymbolSizeSpin_->setDecimals(3);
    baseSymbolSizeSpin_->setSuffix(QStringLiteral(" m"));
    sizeLayout->addRow(tr("Project Extent:"), radioRow);
    sizeLayout->addRow(tr("Base Database Symbol Size:"), baseSymbolSizeSpin_);
    layout->addWidget(sizeGroup);

    auto* miscGroup = new QGroupBox(tr("Miscellaneous & Auto Backup"), page);
    auto* miscForm = new QFormLayout(miscGroup);
    debugObjectInfoCheck_ = new QCheckBox(tr("Debug Object Info"), miscGroup);
    hydraulicObjectInfoCheck_ = new QCheckBox(tr("Hydraulic Object Info"), miscGroup);
    autoBackupEnabledCheck_ = new QCheckBox(tr("Enable Automatic Backup"), miscGroup);
    autoBackupIntervalSpin_ = new QSpinBox(miscGroup);
    autoBackupIntervalSpin_->setRange(1, 240);
    autoBackupIntervalSpin_->setSuffix(QStringLiteral(" min"));
    autoBackupRetentionSpin_ = new QSpinBox(miscGroup);
    autoBackupRetentionSpin_->setRange(1, 365);
    autoBackupRetentionSpin_->setSuffix(QStringLiteral(" days"));
    autoBackupDirEdit_ = new QLineEdit(miscGroup);

    miscForm->addRow(QString(), debugObjectInfoCheck_);
    miscForm->addRow(QString(), hydraulicObjectInfoCheck_);
    miscForm->addRow(QString(), autoBackupEnabledCheck_);
    miscForm->addRow(tr("Backup Interval:"), autoBackupIntervalSpin_);
    miscForm->addRow(tr("Remove Backups Older Than:"), autoBackupRetentionSpin_);
    miscForm->addRow(
        tr("Backup Folder:"),
        makePathRow(autoBackupDirEdit_, miscGroup, QStringLiteral("browseBackupDirButton"), [this]() {
            browseDirectoryInto(autoBackupDirEdit_, tr("Select Backup Folder"));
        }));
    layout->addWidget(miscGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildSnapTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsSnapTab"));
    auto* layout = new QVBoxLayout(page);

    auto* modeGroup = new QGroupBox(tr("Default Snap Mode"), page);
    auto* modeRow = new QHBoxLayout(modeGroup);
    snapConnectRadio_ = new QRadioButton(tr("Connect"), modeGroup);
    snapPlaceRadio_ = new QRadioButton(tr("Place"), modeGroup);
    snapGridRadio_ = new QRadioButton(tr("Snap To Grid"), modeGroup);
    modeRow->addWidget(snapConnectRadio_);
    modeRow->addWidget(snapPlaceRadio_);
    modeRow->addWidget(snapGridRadio_);
    modeRow->addStretch();
    layout->addWidget(modeGroup);

    auto* rsGroup = new QGroupBox(tr("Running Snaps"), page);
    auto* rsRow = new QHBoxLayout(rsGroup);
    runningSnapsSummaryLabel_ = new QLabel(rsGroup);
    runningSnapsSummaryLabel_->setObjectName(QStringLiteral("runningSnapsSummaryLabel"));
    runningSnapsButton_ = new QPushButton(tr("Running Snaps"), rsGroup);
    runningSnapsButton_->setObjectName(QStringLiteral("openRunningSnapsButton"));
    connect(runningSnapsButton_, &QPushButton::clicked,
            this, &SettingsSheetDialog::onOpenRunningSnaps);
    rsRow->addWidget(runningSnapsSummaryLabel_, 1);
    rsRow->addWidget(runningSnapsButton_);
    layout->addWidget(rsGroup);

    auto* tolGroup = new QGroupBox(tr("Tolerances"), page);
    auto* tolForm = new QFormLayout(tolGroup);
    snapToleranceMmSpin_ = new QDoubleSpinBox(tolGroup);
    snapToleranceMmSpin_->setRange(0.1, 50.0);
    snapToleranceMmSpin_->setDecimals(2);
    snapToleranceMmSpin_->setSuffix(QStringLiteral(" mm"));

    minSnapToleranceMSpin_ = new QDoubleSpinBox(tolGroup);
    minSnapToleranceMSpin_->setRange(0.001, 100.0);
    minSnapToleranceMSpin_->setDecimals(3);
    minSnapToleranceMSpin_->setSuffix(QStringLiteral(" m"));

    maxSnapToleranceMSpin_ = new QDoubleSpinBox(tolGroup);
    maxSnapToleranceMSpin_->setRange(0.01, 1000.0);
    maxSnapToleranceMSpin_->setDecimals(3);
    maxSnapToleranceMSpin_->setSuffix(QStringLiteral(" m"));

    cutPipeToleranceMmSpin_ = new QDoubleSpinBox(tolGroup);
    cutPipeToleranceMmSpin_->setRange(0.1, 50.0);
    cutPipeToleranceMmSpin_->setDecimals(2);
    cutPipeToleranceMmSpin_->setSuffix(QStringLiteral(" mm"));

    cutPipeLengthFactorSpin_ = new QDoubleSpinBox(tolGroup);
    cutPipeLengthFactorSpin_->setRange(0.0001, 1.0);
    cutPipeLengthFactorSpin_->setDecimals(4);

    valveConnectorTolMSpin_ = new QDoubleSpinBox(tolGroup);
    valveConnectorTolMSpin_->setRange(0.001, 50.0);
    valveConnectorTolMSpin_->setDecimals(3);
    valveConnectorTolMSpin_->setSuffix(QStringLiteral(" m"));

    tolForm->addRow(tr("Snap Tolerance:"), snapToleranceMmSpin_);
    tolForm->addRow(tr("Min Tolerance:"), minSnapToleranceMSpin_);
    tolForm->addRow(tr("Max Tolerance:"), maxSnapToleranceMSpin_);
    tolForm->addRow(tr("Cut Pipe Tolerance:"), cutPipeToleranceMmSpin_);
    tolForm->addRow(tr("Cut Pipe Length Factor:"), cutPipeLengthFactorSpin_);
    tolForm->addRow(tr("Valve Connector Tolerance:"), valveConnectorTolMSpin_);
    layout->addWidget(tolGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildGridOriginTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsGridOriginTab"));
    auto* layout = new QVBoxLayout(page);

    auto makeSpin = [](QWidget* parent, double lo, double hi) {
        auto* s = new QDoubleSpinBox(parent);
        s->setRange(lo, hi);
        s->setDecimals(3);
        return s;
    };
    auto* visGroup = new QGroupBox(tr("Grid Visibility"), page);
    visGroup->setObjectName(QStringLiteral("settingsGridVisibilityGroup"));
    auto* visForm = new QFormLayout(visGroup);
    displayGridCheck_ = new QCheckBox(tr("Display grid"), visGroup);
    visForm->addRow(QString(), displayGridCheck_);
    layout->addWidget(visGroup);

    auto* spacingGroup = new QGroupBox(tr("Grid Spacing"), page);
    spacingGroup->setObjectName(QStringLiteral("settingsGridSpacingGroup"));
    auto* spacingForm = new QFormLayout(spacingGroup);
    gridSpacingXSpin_ = makeSpin(spacingGroup, 0.01, 10000.0);
    gridSpacingYSpin_ = makeSpin(spacingGroup, 0.01, 10000.0);
    spacingForm->addRow(tr("X (m):"), gridSpacingXSpin_);
    spacingForm->addRow(tr("Y (m):"), gridSpacingYSpin_);
    layout->addWidget(spacingGroup);

    auto* gridOriginGroup = new QGroupBox(tr("Grid Origin"), page);
    gridOriginGroup->setObjectName(QStringLiteral("settingsGridOriginGroup"));
    auto* gridOriginForm = new QFormLayout(gridOriginGroup);
    gridOriginXSpin_ = makeSpin(gridOriginGroup, -1e7, 1e7);
    gridOriginYSpin_ = makeSpin(gridOriginGroup, -1e7, 1e7);
    gridOriginForm->addRow(tr("X (m):"), gridOriginXSpin_);
    gridOriginForm->addRow(tr("Y (m):"), gridOriginYSpin_);
    layout->addWidget(gridOriginGroup);

    auto* originGroup = new QGroupBox(tr("User Origin"), page);
    auto* originForm = new QFormLayout(originGroup);
    userOriginEnabledCheck_ = new QCheckBox(tr("Enable User Origin"), originGroup);
    userOriginXSpin_ = new QDoubleSpinBox(originGroup);
    userOriginXSpin_->setRange(-1e7, 1e7);
    userOriginXSpin_->setDecimals(3);
    userOriginYSpin_ = new QDoubleSpinBox(originGroup);
    userOriginYSpin_->setRange(-1e7, 1e7);
    userOriginYSpin_->setDecimals(3);
    originForm->addRow(QString(), userOriginEnabledCheck_);
    originForm->addRow(tr("X (m):"), userOriginXSpin_);
    originForm->addRow(tr("Y (m):"), userOriginYSpin_);
    layout->addWidget(originGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildLayersTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsLayersTab"));
    auto* layout = new QVBoxLayout(page);

    layersTable_ = new QTableWidget(0, 6, page);
    layersTable_->setObjectName(QStringLiteral("settingsLayersTable"));
    layersTable_->setHorizontalHeaderLabels({
        tr("Name"), tr("Show"), tr("Print"), tr("Color"), tr("Line Type"), tr("Line Width")
    });
    layersTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    layersTable_->verticalHeader()->setVisible(false);
    layersTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    layersTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    layersTable_->setItemDelegateForColumn(5, new LineWidthDelegate(layersTable_));
    layout->addWidget(layersTable_, 1);

    auto* btnRow = new QHBoxLayout();
    addLayerButton_ = new QPushButton(tr("New"), page);
    connect(addLayerButton_, &QPushButton::clicked, this, &SettingsSheetDialog::onAddLayerRow);
    removeLayerButton_ = new QPushButton(tr("Remove"), page);
    connect(removeLayerButton_, &QPushButton::clicked, this, &SettingsSheetDialog::onRemoveLayerRow);
    btnRow->addWidget(addLayerButton_);
    btnRow->addWidget(removeLayerButton_);
    btnRow->addStretch();
    layout->addLayout(btnRow);

    return page;
}

QWidget* SettingsSheetDialog::buildDrawingTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsDrawingTab"));
    auto* layout = new QVBoxLayout(page);

    auto* displayGroup = new QGroupBox(tr("Display"), page);
    auto* dispRow = new QHBoxLayout(displayGroup);
    displayHatchesCheck_ = new QCheckBox(tr("Hatches"), displayGroup);
    displayFillsCheck_ = new QCheckBox(tr("Fills"), displayGroup);
    displayLineTypesCheck_ = new QCheckBox(tr("Line Types"), displayGroup);
    displayLineWidthsCheck_ = new QCheckBox(tr("Line Widths"), displayGroup);
    dispRow->addWidget(displayHatchesCheck_);
    dispRow->addWidget(displayFillsCheck_);
    dispRow->addWidget(displayLineTypesCheck_);
    dispRow->addWidget(displayLineWidthsCheck_);
    dispRow->addStretch();
    layout->addWidget(displayGroup);

    auto* cursorGroup = new QGroupBox(tr("Cursor"), page);
    auto* curForm = new QFormLayout(cursorGroup);
    auto* styleRow = new QHBoxLayout();
    fullCrosshairsRadio_ = new QRadioButton(tr("Cross Hairs"), cursorGroup);
    smallCrossRadio_ = new QRadioButton(tr("Small Cross"), cursorGroup);
    styleRow->addWidget(fullCrosshairsRadio_);
    styleRow->addWidget(smallCrossRadio_);
    styleRow->addStretch();
    cursorColorButton_ = new QPushButton(cursorGroup);
    bindColorButton(cursorColorButton_, &cursorColor_, tr("Select Cursor Color"));
    circularCursorCheck_ = new QCheckBox(tr("Display Circular Cursor"), cursorGroup);
    circularCursorRadiusSpin_ = new QDoubleSpinBox(cursorGroup);
    circularCursorRadiusSpin_->setRange(0.1, 10000.0);
    circularCursorRadiusSpin_->setDecimals(2);
    circularCursorRadiusSpin_->setSuffix(QStringLiteral(" m"));
    curForm->addRow(tr("Style:"), styleRow);
    curForm->addRow(tr("Color:"), cursorColorButton_);
    curForm->addRow(circularCursorCheck_, circularCursorRadiusSpin_);
    layout->addWidget(cursorGroup);

    auto* orthoGroup = new QGroupBox(tr("Ortho"), page);
    auto* orthoForm = new QFormLayout(orthoGroup);
    orthoEnabledCheck_ = new QCheckBox(tr("Ortho Mode"), orthoGroup);
    orthoAngleSpin_ = new QDoubleSpinBox(orthoGroup);
    orthoAngleSpin_->setRange(-180.0, 180.0);
    orthoAngleSpin_->setDecimals(1);
    orthoAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    orthoForm->addRow(orthoEnabledCheck_, orthoAngleSpin_);
    layout->addWidget(orthoGroup);

    auto* miscGroup = new QGroupBox(tr("Miscellaneous"), page);
    auto* miscForm = new QFormLayout(miscGroup);
    rubberbandColorButton_ = new QPushButton(miscGroup);
    bindColorButton(rubberbandColorButton_, &rubberbandColor_, tr("Select Rubberband Color"));
    backgroundColorButton_ = new QPushButton(miscGroup);
    bindColorButton(backgroundColorButton_, &backgroundColor_, tr("Select Background Color"));
    selectionColorButton_ = new QPushButton(miscGroup);
    bindColorButton(selectionColorButton_, &selectionColor_, tr("Select Selection Color"));
    zoomFactorSpin_ = new QDoubleSpinBox(miscGroup);
    zoomFactorSpin_->setRange(1.05, 10.0);
    zoomFactorSpin_->setDecimals(2);
    zoomFactorSpin_->setSingleStep(0.1);
    plotLayoutPathEdit_ = new QLineEdit(miscGroup);
    designsPathEdit_ = new QLineEdit(miscGroup);
    reportsPathEdit_ = new QLineEdit(miscGroup);

    miscForm->addRow(tr("Rubberband Color:"), rubberbandColorButton_);
    miscForm->addRow(tr("Background Color:"), backgroundColorButton_);
    miscForm->addRow(tr("Selection Color:"), selectionColorButton_);
    miscForm->addRow(tr("Zoom Factor:"), zoomFactorSpin_);
    miscForm->addRow(
        tr("Plot Layout Path:"),
        makePathRow(plotLayoutPathEdit_, miscGroup, QStringLiteral("browsePlotPathButton"), [this]() {
            browseDirectoryInto(plotLayoutPathEdit_, tr("Select Plot Layout Folder"));
        }));
    miscForm->addRow(
        tr("Designs Path:"),
        makePathRow(designsPathEdit_, miscGroup, QStringLiteral("browseDesignsPathButton"), [this]() {
            browseDirectoryInto(designsPathEdit_, tr("Select Designs Folder"));
        }));
    miscForm->addRow(
        tr("Reports Path:"),
        makePathRow(reportsPathEdit_, miscGroup, QStringLiteral("browseReportsPathButton"), [this]() {
            browseDirectoryInto(reportsPathEdit_, tr("Select Reports Folder"));
        }));
    layout->addWidget(miscGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildMouseTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsMouseTab"));
    auto* layout = new QVBoxLayout(page);

    auto* wheelGroup = new QGroupBox(tr("Mouse Wheel Bindings"), page);
    auto* grid = new QGridLayout(wheelGroup);

    zoomWheelModCombo_ = new QComboBox(wheelGroup);
    zoomWheelModCombo_->setObjectName(QStringLiteral("settingsZoomWheelModCombo"));
    populateWheelModCombo(zoomWheelModCombo_);
    zoomWheelReverseCheck_ = new QCheckBox(tr("Reverse"), wheelGroup);
    connect(zoomWheelModCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsSheetDialog::onMouseWheelConfigChanged);

    vScrollWheelModCombo_ = new QComboBox(wheelGroup);
    vScrollWheelModCombo_->setObjectName(QStringLiteral("settingsVScrollWheelModCombo"));
    populateWheelModCombo(vScrollWheelModCombo_);
    vScrollWheelReverseCheck_ = new QCheckBox(tr("Reverse"), wheelGroup);
    connect(vScrollWheelModCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsSheetDialog::onMouseWheelConfigChanged);

    hScrollWheelModCombo_ = new QComboBox(wheelGroup);
    hScrollWheelModCombo_->setObjectName(QStringLiteral("settingsHScrollWheelModCombo"));
    populateWheelModCombo(hScrollWheelModCombo_);
    hScrollWheelReverseCheck_ = new QCheckBox(tr("Reverse"), wheelGroup);
    connect(hScrollWheelModCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsSheetDialog::onMouseWheelConfigChanged);

    grid->addWidget(new QLabel(tr("Zoom:"), wheelGroup), 0, 0);
    grid->addWidget(zoomWheelModCombo_, 0, 1);
    grid->addWidget(zoomWheelReverseCheck_, 0, 2);

    grid->addWidget(new QLabel(tr("Vertical Scroll:"), wheelGroup), 1, 0);
    grid->addWidget(vScrollWheelModCombo_, 1, 1);
    grid->addWidget(vScrollWheelReverseCheck_, 1, 2);

    grid->addWidget(new QLabel(tr("Horizontal Scroll:"), wheelGroup), 2, 0);
    grid->addWidget(hScrollWheelModCombo_, 2, 1);
    grid->addWidget(hScrollWheelReverseCheck_, 2, 2);
    layout->addWidget(wheelGroup);

    mouseErrorLabel_ = new QLabel(page);
    mouseErrorLabel_->setObjectName(QStringLiteral("settingsMouseErrorLabel"));
    mouseErrorLabel_->setStyleSheet(QStringLiteral("color: #DC2828; font-weight: bold;"));
    mouseErrorLabel_->setWordWrap(true);
    mouseErrorLabel_->setVisible(false);
    layout->addWidget(mouseErrorLabel_);

    auto* optsGroup = new QGroupBox(tr("Interface Options"), page);
    auto* optsLayout = new QVBoxLayout(optsGroup);
    showScrollBarsCheck_ = new QCheckBox(tr("Show Scroll Bars"), optsGroup);
    multiselectCheck_ = new QCheckBox(tr("Multiselect"), optsGroup);
    optsLayout->addWidget(showScrollBarsCheck_);
    optsLayout->addWidget(multiselectCheck_);
    layout->addWidget(optsGroup);
    layout->addStretch();

    return page;
}

QWidget* SettingsSheetDialog::buildNamesTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsNamesTab"));
    auto* layout = new QVBoxLayout(page);

    auto* group = new QGroupBox(tr("Auto-Numbering Templates (~ = counter placeholder)"), page);
    auto* grid = new QGridLayout(group);
    grid->addWidget(new QLabel(tr("Entity"), group), 0, 0);
    grid->addWidget(new QLabel(tr("Prefix / Pattern"), group), 0, 1);
    grid->addWidget(new QLabel(tr("Number From"), group), 0, 2);

    zoneTemplateEdit_ = new QLineEdit(group);
    zoneStartSpin_ = new QSpinBox(group);
    zoneStartSpin_->setRange(0, 999999);
    grid->addWidget(new QLabel(tr("Zones:"), group), 1, 0);
    grid->addWidget(zoneTemplateEdit_, 1, 1);
    grid->addWidget(zoneStartSpin_, 1, 2);

    supplyTemplateEdit_ = new QLineEdit(group);
    supplyStartSpin_ = new QSpinBox(group);
    supplyStartSpin_->setRange(0, 999999);
    grid->addWidget(new QLabel(tr("Water Supplies:"), group), 2, 0);
    grid->addWidget(supplyTemplateEdit_, 2, 1);
    grid->addWidget(supplyStartSpin_, 2, 2);

    areaTemplateEdit_ = new QLineEdit(group);
    areaStartSpin_ = new QSpinBox(group);
    areaStartSpin_->setRange(0, 999999);
    grid->addWidget(new QLabel(tr("Areas:"), group), 3, 0);
    grid->addWidget(areaTemplateEdit_, 3, 1);
    grid->addWidget(areaStartSpin_, 3, 2);

    layout->addWidget(group);
    auto* hint = new QLabel(tr("Use ~ for automatic numbering (^ for sub-numbering)"), page);
    hint->setObjectName(QStringLiteral("settingsNamesHint"));
    layout->addWidget(hint);
    layout->addStretch();
    return page;
}

QWidget* SettingsSheetDialog::buildCompanyTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsCompanyTab"));
    auto* layout = new QVBoxLayout(page);

    auto* group = new QGroupBox(tr("Company & Branch"), page);
    auto* form = new QFormLayout(group);
    companyNameEdit_ = new QLineEdit(group);
    companyAddressEdit_ = new QPlainTextEdit(group);
    companyAddressEdit_->setMaximumHeight(90);
    companyPhoneEdit_ = new QLineEdit(group);
    companyFaxEdit_ = new QLineEdit(group);
    companyBranchEdit_ = new QLineEdit(group);

    form->addRow(tr("Company Name:"), companyNameEdit_);
    form->addRow(tr("Address:"), companyAddressEdit_);
    form->addRow(tr("Phone:"), companyPhoneEdit_);
    form->addRow(tr("Fax:"), companyFaxEdit_);
    form->addRow(tr("Branch:"), companyBranchEdit_);
    layout->addWidget(group);
    layout->addStretch();
    return page;
}

QWidget* SettingsSheetDialog::buildClientTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsClientTab"));
    auto* layout = new QVBoxLayout(page);

    auto* group = new QGroupBox(tr("Client Details"), page);
    auto* form = new QFormLayout(group);
    clientNameEdit_ = new QLineEdit(group);
    clientContactEdit_ = new QLineEdit(group);
    clientAddressEdit_ = new QPlainTextEdit(group);
    clientAddressEdit_->setMaximumHeight(90);
    clientPhoneEdit_ = new QLineEdit(group);
    clientFaxEdit_ = new QLineEdit(group);

    form->addRow(tr("Name:"), clientNameEdit_);
    form->addRow(tr("Contact:"), clientContactEdit_);
    form->addRow(tr("Address:"), clientAddressEdit_);
    form->addRow(tr("Phone:"), clientPhoneEdit_);
    form->addRow(tr("Fax:"), clientFaxEdit_);
    layout->addWidget(group);
    layout->addStretch();
    return page;
}

QWidget* SettingsSheetDialog::buildLabelsTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsLabelsTab"));
    auto* layout = new QVBoxLayout(page);

    labelsTable_ = new QTableWidget(0, 5, page);
    labelsTable_->setObjectName(QStringLiteral("settingsLabelsTable"));
    labelsTable_->setHorizontalHeaderLabels({
        tr("Entity"), tr("Enable"), tr("Template"), tr("Layer"), tr("Height (m)")
    });
    labelsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    labelsTable_->verticalHeader()->setVisible(false);
    layout->addWidget(labelsTable_, 1);

    auto* optsGroup = new QGroupBox(tr("Label Options"), page);
    auto* optsForm = new QFormLayout(optsGroup);
    combinePipeLabelsCheck_ = new QCheckBox(tr("Combine Pipe Labels"), optsGroup);
    combineAngleTolSpin_ = new QDoubleSpinBox(optsGroup);
    combineAngleTolSpin_->setRange(0.0, 90.0);
    combineAngleTolSpin_->setDecimals(1);
    combineAngleTolSpin_->setSuffix(QStringLiteral("\u00B0"));
    checkLabelLengthCheck_ = new QCheckBox(tr("Check Label Length"), optsGroup);
    moveToleranceSpin_ = new QDoubleSpinBox(optsGroup);
    moveToleranceSpin_->setRange(0.0, 100.0);
    moveToleranceSpin_->setDecimals(3);
    moveToleranceSpin_->setSuffix(QStringLiteral(" m"));
    optsForm->addRow(combinePipeLabelsCheck_, combineAngleTolSpin_);
    optsForm->addRow(QString(), checkLabelLengthCheck_);
    optsForm->addRow(tr("Move Tolerance:"), moveToleranceSpin_);
    layout->addWidget(optsGroup);

    return page;
}

// ============================================================================
// State <-> Widgets
// ============================================================================

void SettingsSheetDialog::applyStateToWidgets(const SettingsSheetState& s) {
    // 1. Units
    setComboByData(outletFlowUnitCombo_, static_cast<int>(s.units.flow));
    setComboByData(flowUnitCombo_, static_cast<int>(s.units.flow));
    setComboByData(pressureUnitCombo_, static_cast<int>(s.units.pressure));
    setComboByData(volumeUnitCombo_, static_cast<int>(s.units.volume));
    setComboByData(distanceUnitCombo_, static_cast<int>(s.units.distance));
    setComboByData(elevationUnitCombo_, static_cast<int>(s.units.distance));
    setComboByData(importCadUnitCombo_, static_cast<int>(s.units.importedCadBase));
    flowPerLenUnitCombo_->setCurrentIndex(
        s.units.preset == irrigation::core::UnitPreset::US ? 1 : 0);
    setComboByData(velocityUnitCombo_, static_cast<int>(s.units.velocity));
    setComboByData(areaUnitCombo_, static_cast<int>(s.units.area));
    setComboByData(diameterUnitCombo_, static_cast<int>(s.units.diameter));
    setComboByData(depthUnitCombo_, static_cast<int>(s.units.diameter));
    setComboByData(precipUnitCombo_, static_cast<int>(s.units.precipitation));
    setComboByData(paperUnitCombo_, static_cast<int>(s.units.paper));
    decimalPlacesSpin_->setValue(std::clamp(s.units.statusBarPrecision, 0, 6));

    // 2. Irrigation Items
    autoheadMinPctSpin_->setValue(s.designParameters.autoheadMinSpacingPct);
    autoheadMaxPctSpin_->setValue(s.designParameters.autoheadMaxSpacingPct);
    simplifyContoursCheck_->setChecked(s.designParameters.contourSimplificationToleranceM > 0.0);
    contourTolSpin_->setValue(s.designParameters.contourSimplificationToleranceM);
    dbSymbolsPathEdit_->setText(s.drawingSymbolsPath);

    // 3. Irrigation - Design Specific
    catalogPathEdit_->setText(s.catalogPath);
    createWettedRadiiCheck_->setChecked(s.createWettedRadii);
    rotateWettedRadiiCheck_->setChecked(s.rotateWettedRadiiIndependently);
    lateralLineWidthSpin_->setValue(s.defaultLateralLineWidth);
    mainlineLineWidthSpin_->setValue(s.defaultMainlineLineWidth);
    zonePipeLineWidthSpin_->setValue(s.defaultZonePipeLineWidth);
    wireLineWidthSpin_->setValue(s.defaultWireLineWidth);

    // 4. Design Details
    ddSiteTitleEdit_->setText(QString::fromStdString(s.metadata.designDetails.title));
    ddDateEdit_->setText(QString::fromStdString(s.metadata.designDetails.designDateIso));
    ddDescriptionEdit_->setText(QString::fromStdString(s.metadata.designDetails.description));
    ddNotesEdit_->setPlainText(QString::fromStdString(s.metadata.designDetails.notes));
    ddRepNameEdit_->setText(QString::fromStdString(s.metadata.designDetails.representativeName));
    ddRepCompanyEdit_->setText(QString::fromStdString(s.metadata.designDetails.representativeCompany));
    ddJobAddressEdit_->setText(QString::fromStdString(s.metadata.designDetails.jobAddress));
    ddQuoteNumberEdit_->setText(QString::fromStdString(s.metadata.designDetails.quoteNumber));
    ddApprovalDateEdit_->setText(QString::fromStdString(s.metadata.designDetails.approvalDateIso));
    ddStartDateEdit_->setText(QString::fromStdString(s.metadata.designDetails.startDateIso));
    ddEndDateEdit_->setText(QString::fromStdString(s.metadata.designDetails.endDateIso));
    ddLaborHoursSpin_->setValue(s.metadata.designDetails.laborHours);
    ddMileageSpin_->setValue(s.metadata.designDetails.mileage);

    // 5. Misc
    miscSignatoryEdit_->setText(QString::fromStdString(s.metadata.designDetails.signatureName));
    miscSignatoryTitleEdit_->setText(QString::fromStdString(s.metadata.designDetails.signatureTitle));
    miscDesignerEdit_->setText(QString::fromStdString(s.metadata.designDetails.designer));
    designSizeSmallRadio_->setChecked(s.metadata.designSize == irrigation::core::DesignSize::Small);
    designSizeMediumRadio_->setChecked(s.metadata.designSize == irrigation::core::DesignSize::Medium);
    designSizeLargeRadio_->setChecked(s.metadata.designSize == irrigation::core::DesignSize::Large);
    baseSymbolSizeSpin_->setValue(s.workspace.baseDatabaseSymbolSizeM);
    debugObjectInfoCheck_->setChecked(s.debugObjectInfo);
    hydraulicObjectInfoCheck_->setChecked(s.hydraulicObjectInfo);
    autoBackupEnabledCheck_->setChecked(s.autoBackup.enabled);
    autoBackupIntervalSpin_->setValue(std::clamp(s.autoBackup.intervalMinutes, 1, 240));
    autoBackupRetentionSpin_->setValue(std::clamp(s.autoBackup.retentionDays, 1, 365));
    autoBackupDirEdit_->setText(QString::fromStdString(s.autoBackup.backupDirectory));

    // 6. Snap
    snapConnectRadio_->setChecked(s.defaultSnapMode == irrigation::core::DefaultSnapBehavior::Connect);
    snapPlaceRadio_->setChecked(s.defaultSnapMode == irrigation::core::DefaultSnapBehavior::Place);
    snapGridRadio_->setChecked(s.defaultSnapMode == irrigation::core::DefaultSnapBehavior::SnapToGrid);
    runningSnapsEnabled_ = s.runningSnapsEnabled;
    runningSnapModes_ = s.runningSnapModes;
    percentSnapValue_ = s.percentSnapValue;
    showSnapAperture_ = s.showSnapAperture;
    showSnapPreview_ = s.showSnapPreview;
    snapPreviewColor_ = s.snapPreviewColor;
    runningSnapsSummaryLabel_->setText(summarizeRunningSnaps(runningSnapsEnabled_, runningSnapModes_));
    snapToleranceMmSpin_->setValue(s.workspace.snapTolerancePaperMm);
    minSnapToleranceMSpin_->setValue(s.workspace.minSnapToleranceM);
    maxSnapToleranceMSpin_->setValue(s.workspace.maxSnapToleranceM);
    cutPipeToleranceMmSpin_->setValue(s.cutPipeToleranceMm);
    cutPipeLengthFactorSpin_->setValue(s.cutPipeLengthFactor);
    valveConnectorTolMSpin_->setValue(s.valveConnectorToleranceM);

    // 7. Grid/Origin
    displayGridCheck_->setChecked(s.workspace.displayGridPoints);
    gridSpacingXSpin_->setValue(s.workspace.gridSpacingX);
    gridSpacingYSpin_->setValue(s.workspace.gridSpacingY);
    gridOriginXSpin_->setValue(s.workspace.gridOrigin.x);
    gridOriginYSpin_->setValue(s.workspace.gridOrigin.y);
    userOriginEnabledCheck_->setChecked(s.workspace.userOriginEnabled);
    userOriginXSpin_->setValue(s.workspace.userOrigin.x);
    userOriginYSpin_->setValue(s.workspace.userOrigin.y);

    // 8. Layers
    populateLayersTable(s.layers);

    // 9. Drawing
    displayHatchesCheck_->setChecked(s.displayHatches);
    displayFillsCheck_->setChecked(s.displayFills);
    displayLineTypesCheck_->setChecked(s.displayLineTypes);
    displayLineWidthsCheck_->setChecked(s.displayLineWidths);
    fullCrosshairsRadio_->setChecked(s.fullCrosshairs);
    smallCrossRadio_->setChecked(!s.fullCrosshairs);
    cursorColor_ = s.cursorColor;
    updateColorSwatch(cursorColorButton_, cursorColor_);
    circularCursorCheck_->setChecked(s.circularCursorEnabled);
    circularCursorRadiusSpin_->setValue(s.circularCursorRadiusM);
    orthoEnabledCheck_->setChecked(s.orthoEnabled);
    orthoAngleSpin_->setValue(s.orthoAngleDeg);
    rubberbandColor_ = s.rubberbandColor;
    backgroundColor_ = s.backgroundColor;
    selectionColor_ = s.selectionColor;
    updateColorSwatch(rubberbandColorButton_, rubberbandColor_);
    updateColorSwatch(backgroundColorButton_, backgroundColor_);
    updateColorSwatch(selectionColorButton_, selectionColor_);
    zoomFactorSpin_->setValue(std::clamp(s.zoomFactor, 1.05, 10.0));
    plotLayoutPathEdit_->setText(s.plotLayoutPath);
    designsPathEdit_->setText(s.designsPath);
    reportsPathEdit_->setText(s.reportsPath);

    // 10. Mouse
    {
        QSignalBlocker b1(zoomWheelModCombo_);
        QSignalBlocker b2(vScrollWheelModCombo_);
        QSignalBlocker b3(hScrollWheelModCombo_);
        setComboByData(zoomWheelModCombo_, s.zoomWheelMod);
        setComboByData(vScrollWheelModCombo_, s.vScrollWheelMod);
        setComboByData(hScrollWheelModCombo_, s.hScrollWheelMod);
    }
    zoomWheelReverseCheck_->setChecked(s.zoomWheelReverse);
    vScrollWheelReverseCheck_->setChecked(s.vScrollWheelReverse);
    hScrollWheelReverseCheck_->setChecked(s.hScrollWheelReverse);
    showScrollBarsCheck_->setChecked(s.showScrollBars);
    multiselectCheck_->setChecked(s.multiselect);
    onMouseWheelConfigChanged();

    // 11. Names
    zoneTemplateEdit_->setText(QString::fromStdString(s.zoneNameTemplate));
    zoneStartSpin_->setValue(s.zoneNameStart);
    supplyTemplateEdit_->setText(QString::fromStdString(s.supplyNameTemplate));
    supplyStartSpin_->setValue(s.supplyNameStart);
    areaTemplateEdit_->setText(QString::fromStdString(s.areaNameTemplate));
    areaStartSpin_->setValue(s.areaNameStart);

    // 12. Company
    companyNameEdit_->setText(QString::fromStdString(s.metadata.company.name));
    companyAddressEdit_->setPlainText(QString::fromStdString(s.metadata.company.address));
    companyPhoneEdit_->setText(QString::fromStdString(s.metadata.company.phone));
    companyFaxEdit_->setText(QString::fromStdString(s.metadata.company.fax));
    companyBranchEdit_->setText(QString::fromStdString(s.metadata.company.branch));

    // 13. Client
    clientNameEdit_->setText(QString::fromStdString(s.metadata.client.name));
    clientContactEdit_->setText(QString::fromStdString(s.metadata.client.contact));
    clientAddressEdit_->setPlainText(QString::fromStdString(s.metadata.client.address));
    clientPhoneEdit_->setText(QString::fromStdString(s.metadata.client.phone));
    clientFaxEdit_->setText(QString::fromStdString(s.metadata.client.fax));

    // 14. Labels
    populateLabelsTable(s.labelSettings);
    combinePipeLabelsCheck_->setChecked(s.labelSettings.combinePipeLabels);
    combineAngleTolSpin_->setValue(s.labelSettings.combineAngleToleranceDeg);
    checkLabelLengthCheck_->setChecked(s.labelSettings.checkLabelLength);
    moveToleranceSpin_->setValue(s.labelSettings.moveToleranceM);
}

SettingsSheetState SettingsSheetDialog::readStateFromWidgets() const {
    using namespace irrigation::core;
    SettingsSheetState out = state_;

    // 1. Units
    out.units.flow = static_cast<FlowUnit>(flowUnitCombo_->currentData().toInt());
    out.units.pressure = static_cast<PressureUnit>(pressureUnitCombo_->currentData().toInt());
    out.units.volume = static_cast<VolumeUnit>(volumeUnitCombo_->currentData().toInt());
    out.units.distance = static_cast<LengthUnit>(distanceUnitCombo_->currentData().toInt());
    out.units.importedCadBase = static_cast<LengthUnit>(importCadUnitCombo_->currentData().toInt());
    out.units.velocity = static_cast<VelocityUnit>(velocityUnitCombo_->currentData().toInt());
    out.units.area = static_cast<AreaUnit>(areaUnitCombo_->currentData().toInt());
    out.units.diameter = static_cast<LengthUnit>(diameterUnitCombo_->currentData().toInt());
    out.units.precipitation = static_cast<PrecipitationUnit>(precipUnitCombo_->currentData().toInt());
    out.units.paper = static_cast<PaperUnit>(paperUnitCombo_->currentData().toInt());
    out.units.statusBarPrecision = decimalPlacesSpin_->value();
    out.units.preset = (out.units.distance == LengthUnit::Foot)
                           ? UnitPreset::US
                           : UnitPreset::Metric;

    // 2. Irrigation Items
    out.designParameters.autoheadMinSpacingPct = autoheadMinPctSpin_->value();
    out.designParameters.autoheadMaxSpacingPct = autoheadMaxPctSpin_->value();
    out.designParameters.contourSimplificationToleranceM =
        simplifyContoursCheck_->isChecked() ? contourTolSpin_->value() : 0.0;
    out.drawingSymbolsPath = dbSymbolsPathEdit_->text().trimmed();

    // 3. Irrigation - Design Specific
    out.catalogPath = catalogPathEdit_->text().trimmed();
    out.createWettedRadii = createWettedRadiiCheck_->isChecked();
    out.workspace.createWettedRadii = out.createWettedRadii;
    out.rotateWettedRadiiIndependently = rotateWettedRadiiCheck_->isChecked();
    out.defaultLateralLineWidth = lateralLineWidthSpin_->value();
    out.defaultMainlineLineWidth = mainlineLineWidthSpin_->value();
    out.defaultZonePipeLineWidth = zonePipeLineWidthSpin_->value();
    out.defaultWireLineWidth = wireLineWidthSpin_->value();
    out.workspace.defaultPipeLineWidth = out.defaultZonePipeLineWidth;

    // 4. Design Details
    out.metadata.designDetails.title = ddSiteTitleEdit_->text().toStdString();
    out.metadata.designDetails.designDateIso = ddDateEdit_->text().toStdString();
    out.metadata.designDetails.description = ddDescriptionEdit_->text().toStdString();
    out.metadata.designDetails.notes = ddNotesEdit_->toPlainText().toStdString();
    out.metadata.designDetails.representativeName = ddRepNameEdit_->text().toStdString();
    out.metadata.designDetails.representativeCompany = ddRepCompanyEdit_->text().toStdString();
    out.metadata.designDetails.jobAddress = ddJobAddressEdit_->text().toStdString();
    out.metadata.designDetails.quoteNumber = ddQuoteNumberEdit_->text().toStdString();
    out.metadata.designDetails.approvalDateIso = ddApprovalDateEdit_->text().toStdString();
    out.metadata.designDetails.startDateIso = ddStartDateEdit_->text().toStdString();
    out.metadata.designDetails.endDateIso = ddEndDateEdit_->text().toStdString();
    out.metadata.designDetails.laborHours = ddLaborHoursSpin_->value();
    out.metadata.designDetails.mileage = ddMileageSpin_->value();

    // 5. Misc
    out.metadata.designDetails.signatureName = miscSignatoryEdit_->text().toStdString();
    out.metadata.designDetails.signatureTitle = miscSignatoryTitleEdit_->text().toStdString();
    out.metadata.designDetails.designer = miscDesignerEdit_->text().toStdString();
    if (designSizeSmallRadio_->isChecked()) out.metadata.designSize = DesignSize::Small;
    else if (designSizeLargeRadio_->isChecked()) out.metadata.designSize = DesignSize::Large;
    else out.metadata.designSize = DesignSize::Medium;
    out.workspace.baseDatabaseSymbolSizeM = baseSymbolSizeSpin_->value();
    out.debugObjectInfo = debugObjectInfoCheck_->isChecked();
    out.hydraulicObjectInfo = hydraulicObjectInfoCheck_->isChecked();
    out.autoBackup.enabled = autoBackupEnabledCheck_->isChecked();
    out.autoBackup.intervalMinutes = autoBackupIntervalSpin_->value();
    out.autoBackup.retentionDays = autoBackupRetentionSpin_->value();
    out.autoBackup.backupDirectory = autoBackupDirEdit_->text().trimmed().toStdString();

    // 6. Snap
    if (snapPlaceRadio_->isChecked()) out.defaultSnapMode = DefaultSnapBehavior::Place;
    else if (snapGridRadio_->isChecked()) out.defaultSnapMode = DefaultSnapBehavior::SnapToGrid;
    else out.defaultSnapMode = DefaultSnapBehavior::Connect;
    out.runningSnapsEnabled = runningSnapsEnabled_;
    out.runningSnapModes = runningSnapModes_;
    out.percentSnapValue = percentSnapValue_;
    out.showSnapAperture = showSnapAperture_;
    out.showSnapPreview = showSnapPreview_;
    out.snapPreviewColor = snapPreviewColor_;
    out.workspace.snapTolerancePaperMm = snapToleranceMmSpin_->value();
    out.workspace.minSnapToleranceM = minSnapToleranceMSpin_->value();
    out.workspace.maxSnapToleranceM = maxSnapToleranceMSpin_->value();
    out.cutPipeToleranceMm = cutPipeToleranceMmSpin_->value();
    out.cutPipeLengthFactor = cutPipeLengthFactorSpin_->value();
    out.valveConnectorToleranceM = valveConnectorTolMSpin_->value();

    // 7. Grid/Origin
    out.workspace.displayGridPoints = displayGridCheck_->isChecked();
    out.workspace.gridSpacingX = gridSpacingXSpin_->value();
    out.workspace.gridSpacingY = gridSpacingYSpin_->value();
    out.workspace.gridOrigin = {gridOriginXSpin_->value(), gridOriginYSpin_->value()};
    out.workspace.userOriginEnabled = userOriginEnabledCheck_->isChecked();
    out.workspace.userOrigin = {userOriginXSpin_->value(), userOriginYSpin_->value()};

    // 8. Layers: start from the ORIGINAL Layer object (keeps `unknown`, alpha, ...) and
    // overwrite only the fields the table can edit.
    out.layers.clear();
    out.layerOriginalIndex.clear();
    const int layerRows = layersTable_->rowCount();
    for (int r = 0; r < layerRows; ++r) {
        Layer layer;
        int origIdx = -1;
        if (const auto* item = layersTable_->item(r, 0)) {
            const QVariant ov = item->data(kLayerOrigIndexRole);
            if (ov.isValid()) {
                const int i = ov.toInt();
                if (i >= 0 && i < static_cast<int>(originalLayers_.size())) {
                    origIdx = i;
                    layer = originalLayers_[static_cast<std::size_t>(i)];
                }
            }
            layer.name = item->text().trimmed().toStdString();
            layer.isBuiltIn = item->data(Qt::UserRole).toBool();
        }
        if (layer.name.empty()) {
            continue;
        }
        if (const auto* item = layersTable_->item(r, 1)) {
            layer.show = (item->checkState() == Qt::Checked);
        }
        if (const auto* item = layersTable_->item(r, 2)) {
            layer.print = (item->checkState() == Qt::Checked);
        }
        if (const auto* item = layersTable_->item(r, 3)) {
            const QColor c(item->text());
            if (c.isValid()) {
                // Only the RGB part is editable; keep the stored alpha.
                const auto nc = toColorRgba(c);
                layer.color.r = nc.r;
                layer.color.g = nc.g;
                layer.color.b = nc.b;
                if (origIdx < 0) layer.color.a = nc.a;
            }
        }
        if (const auto* combo = qobject_cast<QComboBox*>(layersTable_->cellWidget(r, 4))) {
            // A line type unknown to the combo falls back to index 0 on load; keep the
            // original value unless the user actually picked something else.
            if (!(origIdx >= 0 && combo->currentIndex() == combo->property("initialIndex").toInt() &&
                  combo->findData(layer.lineType) < 0)) {
                layer.lineType = std::max(1, combo->currentData().toInt());
            }
        } else if (const auto* item = layersTable_->item(r, 4)) {
            layer.lineType = std::max(1, item->text().toInt());
        }
        if (const auto* item = layersTable_->item(r, 5)) {
            const QVariant wv = item->data(Qt::EditRole);
            bool ok = false;
            const double w = wv.toDouble(&ok);
            if (ok && std::isfinite(w) && w > 0.0) {
                layer.lineWidth = w;
            }
        }
        out.layers.push_back(std::move(layer));
        out.layerOriginalIndex.push_back(origIdx);
    }

    // 9. Drawing
    out.displayHatches = displayHatchesCheck_->isChecked();
    out.displayFills = displayFillsCheck_->isChecked();
    out.displayLineTypes = displayLineTypesCheck_->isChecked();
    out.displayLineWidths = displayLineWidthsCheck_->isChecked();
    out.fullCrosshairs = fullCrosshairsRadio_->isChecked();
    out.cursorColor = cursorColor_;
    out.circularCursorEnabled = circularCursorCheck_->isChecked();
    out.circularCursorRadiusM = circularCursorRadiusSpin_->value();
    out.orthoEnabled = orthoEnabledCheck_->isChecked();
    out.orthoAngleDeg = orthoAngleSpin_->value();
    out.workspace.orthoAngleDeg = out.orthoAngleDeg;
    out.rubberbandColor = rubberbandColor_;
    out.backgroundColor = backgroundColor_;
    out.selectionColor = selectionColor_;
    out.zoomFactor = zoomFactorSpin_->value();
    out.plotLayoutPath = plotLayoutPathEdit_->text().trimmed();
    out.designsPath = designsPathEdit_->text().trimmed();
    out.reportsPath = reportsPathEdit_->text().trimmed();

    // 10. Mouse
    out.zoomWheelMod = zoomWheelModCombo_->currentData().toInt();
    out.zoomWheelReverse = zoomWheelReverseCheck_->isChecked();
    out.vScrollWheelMod = vScrollWheelModCombo_->currentData().toInt();
    out.vScrollWheelReverse = vScrollWheelReverseCheck_->isChecked();
    out.hScrollWheelMod = hScrollWheelModCombo_->currentData().toInt();
    out.hScrollWheelReverse = hScrollWheelReverseCheck_->isChecked();
    out.showScrollBars = showScrollBarsCheck_->isChecked();
    out.multiselect = multiselectCheck_->isChecked();

    // 11. Names
    out.zoneNameTemplate = zoneTemplateEdit_->text().toStdString();
    out.zoneNameStart = zoneStartSpin_->value();
    out.supplyNameTemplate = supplyTemplateEdit_->text().toStdString();
    out.supplyNameStart = supplyStartSpin_->value();
    out.areaNameTemplate = areaTemplateEdit_->text().toStdString();
    out.areaNameStart = areaStartSpin_->value();

    // 12. Company
    out.metadata.company.name = companyNameEdit_->text().toStdString();
    out.metadata.company.address = companyAddressEdit_->toPlainText().toStdString();
    out.metadata.company.phone = companyPhoneEdit_->text().toStdString();
    out.metadata.company.fax = companyFaxEdit_->text().toStdString();
    out.metadata.company.branch = companyBranchEdit_->text().toStdString();

    // 13. Client
    out.metadata.client.name = clientNameEdit_->text().toStdString();
    out.metadata.client.contact = clientContactEdit_->text().toStdString();
    out.metadata.client.address = clientAddressEdit_->toPlainText().toStdString();
    out.metadata.client.phone = clientPhoneEdit_->text().toStdString();
    out.metadata.client.fax = clientFaxEdit_->text().toStdString();

    // 14. Labels
    out.labelSettings.rules.clear();
    const int labelRows = labelsTable_->rowCount();
    for (int r = 0; r < labelRows; ++r) {
        LabelRule rule;
        if (const auto* item = labelsTable_->item(r, 0)) {
            rule.targetType = static_cast<EntityType>(item->data(Qt::UserRole).toInt());
        }
        if (const auto* item = labelsTable_->item(r, 1)) {
            rule.enabled = (item->checkState() == Qt::Checked);
        }
        if (const auto* item = labelsTable_->item(r, 2)) {
            rule.templateText = item->text().toStdString();
        }
        if (const auto* item = labelsTable_->item(r, 3)) {
            rule.layer = item->text().trimmed().toStdString();
        }
        if (const auto* item = labelsTable_->item(r, 4)) {
            // The cell shows 2 decimals; keep the stored value exact (0.125) unless the
            // user changed the displayed text.
            const QVariant orig = item->data(Qt::UserRole);
            if (orig.isValid() && item->text() == formatNumber(orig.toDouble(), 2)) {
                rule.textHeightM = orig.toDouble();
            } else {
                rule.textHeightM = std::max(0.01, parseNumber(item->text()).value_or(0.0));
            }
        }
        out.labelSettings.rules.push_back(std::move(rule));
    }
    out.labelSettings.combinePipeLabels = combinePipeLabelsCheck_->isChecked();
    out.labelSettings.combineAngleToleranceDeg = combineAngleTolSpin_->value();
    out.labelSettings.checkLabelLength = checkLabelLengthCheck_->isChecked();
    out.labelSettings.moveToleranceM = moveToleranceSpin_->value();

    return out;
}

bool SettingsSheetDialog::validateMouseBindings(QString& outError) const {
    const int z = zoomWheelModCombo_->currentData().toInt();
    const int v = vScrollWheelModCombo_->currentData().toInt();
    const int h = hScrollWheelModCombo_->currentData().toInt();
    if (z == v || z == h || v == h) {
        outError = tr("Duplicate mouse wheel modifier binding detected. "
                      "Zoom, Vertical Scroll, and Horizontal Scroll must each use a distinct modifier.");
        return false;
    }
    outError.clear();
    return true;
}

void SettingsSheetDialog::updateSaveAsDefaultsState() {
    if (!saveAsDefaultsButton_) {
        return;
    }
    const SettingsTab tab = currentTab();
    // DIALOGS_AND_CONTROLS.md 4.1: Client/Design Details/system-scoped tabs disable Save As Defaults;
    // Units disables both buttons; Company enables Save As Defaults only after a field is modified.
    bool saveEnabled = true;
    QString tip = tr("Save current settings as defaults for new projects.");
    if (isSystemScopedTab(tab)) {
        saveEnabled = false;
        tip = tr("System-scoped tabs persist directly on OK.");
    } else if (tab == SettingsTab::Client || tab == SettingsTab::DesignDetails) {
        saveEnabled = false;
        tip = tr("Project-specific values cannot be saved as defaults.");
    } else if (tab == SettingsTab::Units) {
        saveEnabled = false;
        tip = tr("Use Reset To Defaults (Metric / US); units persist globally on exit.");
    } else if (tab == SettingsTab::Company) {
        saveEnabled = companyDirty_;
        if (!saveEnabled) tip = tr("Modify a company field to enable.");
    }
    saveAsDefaultsButton_->setEnabled(saveEnabled);
    saveAsDefaultsButton_->setToolTip(tip);
    if (restoreDefaultsButton_) {
        restoreDefaultsButton_->setEnabled(tab != SettingsTab::Units);
    }
}
namespace {
QComboBox* makeLineTypeCombo(int id, QWidget* parent) {
    auto* combo = new QComboBox(parent);
    const QStringList& names = irrigation::ui::builtInLineTypeNames();
    for (int i = 0; i < names.size(); ++i) combo->addItem(names.at(i), i + 1);
    const int idx = combo->findData(id);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
    combo->setProperty("initialIndex", combo->currentIndex());
    return combo;
}
}  // namespace

void SettingsSheetDialog::populateLayersTable(const std::vector<irrigation::core::Layer>& layers) {
    originalLayers_ = layers;
    layersTable_->setRowCount(static_cast<int>(layers.size()));
    for (std::size_t i = 0; i < layers.size(); ++i) {
        const int r = static_cast<int>(i);
        const auto& l = layers[i];
        auto* nameItem = new QTableWidgetItem(QString::fromStdString(l.name));
        nameItem->setData(Qt::UserRole, l.isBuiltIn);
        nameItem->setData(kLayerOrigIndexRole, r);
        if (l.isBuiltIn) {
            nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
            nameItem->setForeground(QColor(0, 80, 180));
        }
        auto* showItem = new QTableWidgetItem();
        showItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        showItem->setCheckState(l.show ? Qt::Checked : Qt::Unchecked);

        auto* printItem = new QTableWidgetItem();
        printItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        printItem->setCheckState(l.print ? Qt::Checked : Qt::Unchecked);

        auto* colorItem = new QTableWidgetItem(toQColor(l.color).name(QColor::HexRgb).toUpper());
        auto* ltItem = new QTableWidgetItem();
        auto* lwItem = new QTableWidgetItem();
        lwItem->setData(Qt::EditRole, l.lineWidth);

        layersTable_->setItem(r, 0, nameItem);
        layersTable_->setItem(r, 1, showItem);
        layersTable_->setItem(r, 2, printItem);
        layersTable_->setItem(r, 3, colorItem);
        delete ltItem;
        layersTable_->setCellWidget(r, 4, makeLineTypeCombo(l.lineType, layersTable_));
        layersTable_->setItem(r, 5, lwItem);
    }
}

void SettingsSheetDialog::populateLabelsTable(const irrigation::core::LabelSettings& labelSettings) {
    labelsTable_->setRowCount(static_cast<int>(labelSettings.rules.size()));
    for (std::size_t i = 0; i < labelSettings.rules.size(); ++i) {
        const int r = static_cast<int>(i);
        const auto& rule = labelSettings.rules[i];

        auto* typeItem = new QTableWidgetItem(entityTypeDisplayName(rule.targetType));
        typeItem->setData(Qt::UserRole, static_cast<int>(rule.targetType));
        typeItem->setFlags(typeItem->flags() & ~Qt::ItemIsEditable);

        auto* enItem = new QTableWidgetItem();
        enItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        enItem->setCheckState(rule.enabled ? Qt::Checked : Qt::Unchecked);

        auto* tplItem = new QTableWidgetItem(QString::fromStdString(rule.templateText));
        auto* layerItem = new QTableWidgetItem(QString::fromStdString(rule.layer));
        auto* htItem = new QTableWidgetItem(formatNumber(rule.textHeightM, 2));
        htItem->setData(Qt::UserRole, rule.textHeightM);

        labelsTable_->setItem(r, 0, typeItem);
        labelsTable_->setItem(r, 1, enItem);
        labelsTable_->setItem(r, 2, tplItem);
        labelsTable_->setItem(r, 3, layerItem);
        labelsTable_->setItem(r, 4, htItem);
    }
}

void SettingsSheetDialog::browseDirectoryInto(QLineEdit* target, const QString& title) {
    if (!target) {
        return;
    }
    const QString dir = QFileDialog::getExistingDirectory(this, title, target->text());
    if (!dir.isEmpty()) {
        target->setText(dir);
    }
}

void SettingsSheetDialog::browseFileInto(QLineEdit* target,
                                         const QString& title,
                                         const QString& filter) {
    if (!target) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, title, target->text(), filter);
    if (!path.isEmpty()) {
        target->setText(path);
    }
}

void SettingsSheetDialog::bindColorButton(QPushButton* button,
                                          QColor* storage,
                                          const QString& dialogTitle) {
    connect(button, &QPushButton::clicked, this, [this, button, storage, dialogTitle]() {
        const QColor chosen = QColorDialog::getColor(*storage, this, dialogTitle);
        if (chosen.isValid()) {
            *storage = chosen;
            updateColorSwatch(button, chosen);
        }
    });
}

void SettingsSheetDialog::updateColorSwatch(QPushButton* button, const QColor& color) {
    if (!button) {
        return;
    }
    button->setText(color.name(QColor::HexRgb).toUpper());
    const int lum = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    const QString fg = lum > 140 ? QStringLiteral("#111111") : QStringLiteral("#FFFFFF");
    button->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; padding: 3px 10px;")
            .arg(color.name(QColor::HexRgb), fg));
}

// ============================================================================
// Slots
// ============================================================================

void SettingsSheetDialog::onTabChanged(int /*index*/) {
    updateSaveAsDefaultsState();
}

void SettingsSheetDialog::onMetricPresetClicked() {
    SettingsSheetState s = readStateFromWidgets();
    s.units = irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::Metric);
    applyStateToWidgets(s);
}

void SettingsSheetDialog::onUsPresetClicked() {
    SettingsSheetState s = readStateFromWidgets();
    s.units = irrigation::core::UnitSettings::fromPreset(irrigation::core::UnitPreset::US);
    applyStateToWidgets(s);
}

void SettingsSheetDialog::onOpenRunningSnaps() {
    RunningSnapsDialog dlg(
        runningSnapsEnabled_,
        runningSnapModes_,
        percentSnapValue_,
        showSnapAperture_,
        showSnapPreview_,
        snapPreviewColor_,
        this);
    if (dlg.exec() == QDialog::Accepted) {
        runningSnapsEnabled_ = dlg.runningSnapsEnabled();
        runningSnapModes_ = dlg.activeSnapModes();
        percentSnapValue_ = dlg.percentSnapValue();
        showSnapAperture_ = dlg.showAperture();
        showSnapPreview_ = dlg.showPreview();
        snapPreviewColor_ = dlg.previewColor();
        runningSnapsSummaryLabel_->setText(
            summarizeRunningSnaps(runningSnapsEnabled_, runningSnapModes_));
    }
}

void SettingsSheetDialog::onAddLayerRow() {
    const int r = layersTable_->rowCount();
    layersTable_->insertRow(r);
    auto* nameItem = new QTableWidgetItem(QStringLiteral("LAYER_%1").arg(r + 1));
    nameItem->setData(Qt::UserRole, false);
    auto* showItem = new QTableWidgetItem();
    showItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    showItem->setCheckState(Qt::Checked);
    auto* printItem = new QTableWidgetItem();
    printItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    printItem->setCheckState(Qt::Checked);
    layersTable_->setItem(r, 0, nameItem);
    layersTable_->setItem(r, 1, showItem);
    layersTable_->setItem(r, 2, printItem);
    layersTable_->setItem(r, 3, new QTableWidgetItem(QStringLiteral("#000000")));
    layersTable_->setCellWidget(r, 4, makeLineTypeCombo(1, layersTable_));
    auto* newLw = new QTableWidgetItem();
    newLw->setData(Qt::EditRole, 1.0);
    layersTable_->setItem(r, 5, newLw);
    layersTable_->setCurrentCell(r, 0);
}

void SettingsSheetDialog::onRemoveLayerRow() {
    const int r = layersTable_->currentRow();
    if (r < 0) {
        return;
    }
    const auto* nameItem = layersTable_->item(r, 0);
    if (nameItem && nameItem->data(Qt::UserRole).toBool()) {
        QMessageBox::information(
            this, tr("Cannot Remove Layer"), tr("Built-in system layers cannot be removed."));
        return;
    }
    layersTable_->removeRow(r);
}

void SettingsSheetDialog::onMouseWheelConfigChanged() {
    QString err;
    if (!validateMouseBindings(err)) {
        mouseErrorLabel_->setText(err);
        mouseErrorLabel_->setVisible(true);
    } else {
        mouseErrorLabel_->clear();
        mouseErrorLabel_->setVisible(false);
    }
}

void SettingsSheetDialog::saveUiPreferences(const SettingsSheetState& cur) {
    QSettings s(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    s.beginGroup(QString::fromLatin1(kUiPrefsGroup));
    s.setValue(QStringLiteral("fullCrosshairs"), cur.fullCrosshairs);
    s.setValue(QStringLiteral("cursorColor"), cur.cursorColor.name(QColor::HexArgb));
    s.setValue(QStringLiteral("circularCursorEnabled"), cur.circularCursorEnabled);
    s.setValue(QStringLiteral("circularCursorRadiusM"), cur.circularCursorRadiusM);
    s.setValue(QStringLiteral("rubberbandColor"), cur.rubberbandColor.name(QColor::HexArgb));
    s.setValue(QStringLiteral("backgroundColor"), cur.backgroundColor.name(QColor::HexArgb));
    s.setValue(QStringLiteral("selectionColor"), cur.selectionColor.name(QColor::HexArgb));
    s.setValue(QStringLiteral("zoomFactor"), cur.zoomFactor);
    s.setValue(QStringLiteral("orthoEnabled"), cur.orthoEnabled);
    s.setValue(QStringLiteral("orthoAngleDeg"), cur.orthoAngleDeg);

    s.setValue(QStringLiteral("zoomWheelMod"), cur.zoomWheelMod);
    s.setValue(QStringLiteral("zoomWheelReverse"), cur.zoomWheelReverse);
    s.setValue(QStringLiteral("vScrollWheelMod"), cur.vScrollWheelMod);
    s.setValue(QStringLiteral("vScrollWheelReverse"), cur.vScrollWheelReverse);
    s.setValue(QStringLiteral("hScrollWheelMod"), cur.hScrollWheelMod);
    s.setValue(QStringLiteral("hScrollWheelReverse"), cur.hScrollWheelReverse);
    s.setValue(QStringLiteral("showScrollBars"), cur.showScrollBars);
    s.setValue(QStringLiteral("multiselect"), cur.multiselect);

    s.setValue(QStringLiteral("zoneNameTemplate"), QString::fromStdString(cur.zoneNameTemplate));
    s.setValue(QStringLiteral("zoneNameStart"), cur.zoneNameStart);
    s.setValue(QStringLiteral("supplyNameTemplate"), QString::fromStdString(cur.supplyNameTemplate));
    s.setValue(QStringLiteral("supplyNameStart"), cur.supplyNameStart);
    s.setValue(QStringLiteral("areaNameTemplate"), QString::fromStdString(cur.areaNameTemplate));
    s.setValue(QStringLiteral("areaNameStart"), cur.areaNameStart);

    s.setValue(QStringLiteral("defaultLateralLineWidth"), cur.defaultLateralLineWidth);
    s.setValue(QStringLiteral("defaultMainlineLineWidth"), cur.defaultMainlineLineWidth);
    s.setValue(QStringLiteral("defaultZonePipeLineWidth"), cur.defaultZonePipeLineWidth);
    s.setValue(QStringLiteral("defaultWireLineWidth"), cur.defaultWireLineWidth);
    s.setValue(QStringLiteral("createWettedRadii"), cur.createWettedRadii);
    s.setValue(QStringLiteral("rotateWettedRadiiIndependently"), cur.rotateWettedRadiiIndependently);

    s.setValue(QStringLiteral("showSnapAperture"), cur.showSnapAperture);
    s.setValue(QStringLiteral("showSnapPreview"), cur.showSnapPreview);
    s.setValue(QStringLiteral("snapPreviewColor"), cur.snapPreviewColor.name(QColor::HexArgb));
    s.setValue(QStringLiteral("runningSnapsEnabled"), cur.runningSnapsEnabled);
    s.setValue(QStringLiteral("runningSnapModes"), serializeSnapModes(cur.runningSnapModes));
    s.setValue(QStringLiteral("percentSnapValue"), cur.percentSnapValue);

    s.setValue(QStringLiteral("displayHatches"), cur.displayHatches);
    s.setValue(QStringLiteral("displayFills"), cur.displayFills);
    s.setValue(QStringLiteral("displayLineTypes"), cur.displayLineTypes);
    s.setValue(QStringLiteral("displayLineWidths"), cur.displayLineWidths);

    s.setValue(QStringLiteral("drawingSymbolsPath"), cur.drawingSymbolsPath);
    s.setValue(QStringLiteral("plotLayoutPath"), cur.plotLayoutPath);
    s.setValue(QStringLiteral("designsPath"), cur.designsPath);
    s.setValue(QStringLiteral("reportsPath"), cur.reportsPath);
    s.setValue(QStringLiteral("catalogPath"), cur.catalogPath);

    s.setValue(QStringLiteral("cutPipeToleranceMm"), cur.cutPipeToleranceMm);
    s.setValue(QStringLiteral("cutPipeLengthFactor"), cur.cutPipeLengthFactor);
    s.setValue(QStringLiteral("valveConnectorToleranceM"), cur.valveConnectorToleranceM);

    s.setValue(QStringLiteral("debugObjectInfo"), cur.debugObjectInfo);
    s.setValue(QStringLiteral("hydraulicObjectInfo"), cur.hydraulicObjectInfo);
    s.endGroup();
    s.sync();
}

void SettingsSheetDialog::onSaveAsDefaultsClicked() {
    QString err;
    if (!validateMouseBindings(err)) {
        openTab(SettingsTab::Mouse);
        QMessageBox::warning(this, tr("Invalid Mouse Bindings"), err);
        return;
    }

    saveUiPreferences(readStateFromWidgets());
}

void SettingsSheetDialog::onRestoreDefaultsClicked() {
    SettingsSheetState defaults;
    defaults.layers = state_.layers;
    defaults.metadata.projectName = state_.metadata.projectName;
    applyStateToWidgets(defaults);
}

void SettingsSheetDialog::onHelpClicked() {
    QMessageBox::information(
        this,
        tr("Settings Help"),
        tr("Configure project and system settings across the 14 tabs.\n"
           "System-scoped tabs (Irrigation Items, Snap, Drawing) apply on OK "
           "and have 'Save As Defaults' disabled.\n"
           "Mouse wheel modifiers for Zoom, Vertical Scroll, and Horizontal Scroll "
           "must each be unique."));
}

void SettingsSheetDialog::onAcceptClicked() {
    QString err;
    if (!validateMouseBindings(err)) {
        openTab(SettingsTab::Mouse);
        QMessageBox::warning(this, tr("Invalid Mouse Bindings"), err);
        return;
    }

    const SettingsSheetState candidate = readStateFromWidgets();
    if (candidate.designParameters.autoheadMinSpacingPct >
        candidate.designParameters.autoheadMaxSpacingPct) {
        openTab(SettingsTab::IrrigationItems);
        QMessageBox::warning(
            this,
            tr("Invalid Autohead Limits"),
            tr("Autohead Min spacing must be less than or equal to Max spacing."));
        return;
    }

    state_ = candidate;
    accept();
}

}  // namespace irrigation::ui
