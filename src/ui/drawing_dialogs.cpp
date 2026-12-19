// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "drawing_dialogs.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

void styleColorButton(QPushButton* btn, const QColor& color) {
    if (!btn) {
        return;
    }
    btn->setText(color.name(QColor::HexRgb).toUpper());
    const int lum = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    const QString fg = lum > 140 ? QStringLiteral("#111111") : QStringLiteral("#FFFFFF");
    btn->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; padding: 3px 8px;")
            .arg(color.name(QColor::HexRgb), fg));
}

QDialogButtonBox* makeOkCancel(QDialog* parent) {
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, parent);
    QObject::connect(buttons, &QDialogButtonBox::accepted, parent, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, parent, &QDialog::reject);
    return buttons;
}

}  // namespace

// ============================================================================
// 1. DoubleLineDialog
// ============================================================================

DoubleLineDialog::DoubleLineDialog(double leftOffset,
                                   double rightOffset,
                                   bool solidFill,
                                   QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("doubleLineDialog"));
    setWindowTitle(tr("Double Line"));
    resize(300, 170);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    leftOffsetSpin_ = new QDoubleSpinBox(this);
    leftOffsetSpin_->setRange(0.0, 1000.0);
    leftOffsetSpin_->setDecimals(3);
    leftOffsetSpin_->setValue(leftOffset);

    rightOffsetSpin_ = new QDoubleSpinBox(this);
    rightOffsetSpin_->setRange(0.0, 1000.0);
    rightOffsetSpin_->setDecimals(3);
    rightOffsetSpin_->setValue(rightOffset);

    solidFillCheck_ = new QCheckBox(tr("Solid Fill"), this);
    solidFillCheck_->setChecked(solidFill);

    form->addRow(tr("Left Offset:"), leftOffsetSpin_);
    form->addRow(tr("Right Offset:"), rightOffsetSpin_);
    form->addRow(QString(), solidFillCheck_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}

double DoubleLineDialog::leftOffset() const { return leftOffsetSpin_->value(); }
double DoubleLineDialog::rightOffset() const { return rightOffsetSpin_->value(); }
bool DoubleLineDialog::solidFill() const { return solidFillCheck_->isChecked(); }

// ============================================================================
// 2. PolygonDialog
// ============================================================================

PolygonDialog::PolygonDialog(int sides,
                             bool centerMode,
                             bool circumscribe,
                             QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("polygonDialog"));
    setWindowTitle(tr("Polygon"));
    resize(300, 170);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    sidesSpin_ = new QSpinBox(this);
    sidesSpin_->setRange(3, 256);
    sidesSpin_->setValue(sides < 3 ? 3 : sides);
    form->addRow(tr("Number of Sides:"), sidesSpin_);
    root->addLayout(form);

    auto* modeGroup = new QGroupBox(tr("Radius Alignment"), this);
    auto* modeLayout = new QHBoxLayout(modeGroup);
    circumscribeRadio_ = new QRadioButton(tr("Circumscribe"), modeGroup);
    inscribeRadio_ = new QRadioButton(tr("Inscribe"), modeGroup);
    circumscribeRadio_->setChecked(circumscribe);
    inscribeRadio_->setChecked(!circumscribe);
    modeGroup->setEnabled(centerMode);
    modeLayout->addWidget(circumscribeRadio_);
    modeLayout->addWidget(inscribeRadio_);
    root->addWidget(modeGroup);
    root->addWidget(makeOkCancel(this));
}

int PolygonDialog::sides() const { return sidesSpin_->value(); }
bool PolygonDialog::circumscribe() const { return circumscribeRadio_->isChecked(); }

// ============================================================================
// 3. HatchDialog
// ============================================================================

HatchDialog::HatchDialog(const QStringList& layers,
                         bool boundaryMode,
                         QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("hatchDialog"));
    setWindowTitle(tr("Hatch"));
    resize(360, 310);

    auto* root = new QVBoxLayout(this);

    auto* drawGroup = new QGroupBox(tr("Drawing Properties"), this);
    auto* drawForm = new QFormLayout(drawGroup);
    layerCombo_ = new QComboBox(drawGroup);
    layerCombo_->addItems(layers);
    colorButton_ = new QPushButton(drawGroup);
    styleColorButton(colorButton_, color_);
    connect(colorButton_, &QPushButton::clicked, this, &HatchDialog::onPickColor);
    lineTypeSpin_ = new QSpinBox(drawGroup);
    lineTypeSpin_->setRange(1, 50);
    lineWidthSpin_ = new QDoubleSpinBox(drawGroup);
    lineWidthSpin_->setRange(0.1, 15.0);
    lineWidthSpin_->setDecimals(1);
    lineWidthSpin_->setValue(1.0);
    drawForm->addRow(tr("Layer:"), layerCombo_);
    drawForm->addRow(tr("Color:"), colorButton_);
    drawForm->addRow(tr("Line Type:"), lineTypeSpin_);
    drawForm->addRow(tr("Line Width:"), lineWidthSpin_);
    root->addWidget(drawGroup);

    auto* patGroup = new QGroupBox(tr("Hatch Pattern"), this);
    auto* patForm = new QFormLayout(patGroup);
    patternCombo_ = new QComboBox(patGroup);
    patternCombo_->addItems({
        QStringLiteral("ANSI31"), QStringLiteral("ANSI32"),
        QStringLiteral("ANSI37"), QStringLiteral("SOLID"),
        QStringLiteral("GRASS"), QStringLiteral("GRAVEL"),
        QStringLiteral("SAND"), QStringLiteral("BRICK")
    });
    scaleSpin_ = new QDoubleSpinBox(patGroup);
    scaleSpin_->setRange(0.01, 1000.0);
    scaleSpin_->setDecimals(2);
    scaleSpin_->setValue(1.0);
    angleSpin_ = new QDoubleSpinBox(patGroup);
    angleSpin_->setRange(0.0, 360.0);
    angleSpin_->setDecimals(1);
    angleSpin_->setSuffix(QStringLiteral("\u00B0"));
    showBoundaryCheck_ = new QCheckBox(tr("Show Boundary"), patGroup);
    showBoundaryCheck_->setChecked(boundaryMode);
    showBoundaryCheck_->setEnabled(boundaryMode);
    patForm->addRow(tr("Name:"), patternCombo_);
    patForm->addRow(tr("Scale:"), scaleSpin_);
    patForm->addRow(tr("Angle:"), angleSpin_);
    patForm->addRow(QString(), showBoundaryCheck_);
    root->addWidget(patGroup);
    root->addWidget(makeOkCancel(this));
}

void HatchDialog::onPickColor() {
    const QColor c = QColorDialog::getColor(color_, this, tr("Select Hatch Color"));
    if (c.isValid()) {
        color_ = c;
        updateColorSwatch();
    }
}

void HatchDialog::updateColorSwatch() { styleColorButton(colorButton_, color_); }
QString HatchDialog::layer() const { return layerCombo_->currentText(); }
QColor HatchDialog::color() const { return color_; }
int HatchDialog::lineType() const { return lineTypeSpin_->value(); }
double HatchDialog::lineWidth() const { return lineWidthSpin_->value(); }
QString HatchDialog::patternName() const { return patternCombo_->currentText(); }
double HatchDialog::scale() const { return scaleSpin_->value(); }
double HatchDialog::angleDeg() const { return angleSpin_->value(); }
bool HatchDialog::showBoundary() const { return showBoundaryCheck_->isChecked(); }

// ============================================================================
// 4. DimensionSettingsDialog
// ============================================================================

DimensionSettingsDialog::DimensionSettingsDialog(const QStringList& layers,
                                                 QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("dimensionSettingsDialog"));
    setWindowTitle(tr("Dimension Settings"));
    resize(480, 440);

    auto* root = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);

    // Tab 1: Dimension
    auto* dimTab = new QWidget(tabs);
    auto* dimLayout = new QVBoxLayout(dimTab);

    auto* layerRow = new QFormLayout();
    layerCombo_ = new QComboBox(dimTab);
    layerCombo_->addItems(layers);
    layerRow->addRow(tr("Layer:"), layerCombo_);
    dimLayout->addLayout(layerRow);

    auto* modeGroup = new QGroupBox(tr("Mode"), dimTab);
    auto* modeRow = new QHBoxLayout(modeGroup);
    modeSingleRadio_ = new QRadioButton(tr("Single"), modeGroup);
    modeCumulativeRadio_ = new QRadioButton(tr("Cumulative"), modeGroup);
    modePartitionedRadio_ = new QRadioButton(tr("Partitioned"), modeGroup);
    modeSingleRadio_->setChecked(true);
    modeRow->addWidget(modeSingleRadio_);
    modeRow->addWidget(modeCumulativeRadio_);
    modeRow->addWidget(modePartitionedRadio_);
    dimLayout->addWidget(modeGroup);

    auto* dirGroup = new QGroupBox(tr("Line Direction"), dimTab);
    auto* dirRow = new QHBoxLayout(dirGroup);
    dirHorizRadio_ = new QRadioButton(tr("Horizontal"), dirGroup);
    dirVertRadio_ = new QRadioButton(tr("Vertical"), dirGroup);
    dirAlignedRadio_ = new QRadioButton(tr("Aligned"), dirGroup);
    dirAngleRadio_ = new QRadioButton(tr("Angle"), dirGroup);
    dirAlignedRadio_->setChecked(true);
    dirAngleSpin_ = new QDoubleSpinBox(dirGroup);
    dirAngleSpin_->setRange(-180.0, 180.0);
    dirAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    dirAngleSpin_->setEnabled(false);
    connect(dirAngleRadio_, &QRadioButton::toggled, dirAngleSpin_, &QWidget::setEnabled);
    dirRow->addWidget(dirHorizRadio_);
    dirRow->addWidget(dirVertRadio_);
    dirRow->addWidget(dirAlignedRadio_);
    dirRow->addWidget(dirAngleRadio_);
    dirRow->addWidget(dirAngleSpin_);
    dimLayout->addWidget(dirGroup);

    auto* extGroup = new QGroupBox(tr("Extension"), dimTab);
    auto* extForm = new QFormLayout(extGroup);
    extOffsetSpin_ = new QDoubleSpinBox(extGroup);
    extOffsetSpin_->setValue(0.15);
    extAboveSpin_ = new QDoubleSpinBox(extGroup);
    extAboveSpin_->setValue(0.2);
    extBelowSpin_ = new QDoubleSpinBox(extGroup);
    extBelowSpin_->setValue(0.0);
    extStretchCheck_ = new QCheckBox(tr("Stretch"), extGroup);
    extProximityCheck_ = new QCheckBox(tr("Proximity Fixed"), extGroup);
    extForm->addRow(tr("Offset:"), extOffsetSpin_);
    extForm->addRow(tr("Above:"), extAboveSpin_);
    extForm->addRow(tr("Below:"), extBelowSpin_);
    extForm->addRow(extStretchCheck_, extProximityCheck_);
    dimLayout->addWidget(extGroup);

    auto* arrowGroup = new QGroupBox(tr("Arrow"), dimTab);
    auto* arrowForm = new QFormLayout(arrowGroup);
    arrowTypeCombo_ = new QComboBox(arrowGroup);
    arrowTypeCombo_->addItems({QStringLiteral("Arrow"), QStringLiteral("Circle"), QStringLiteral("Slash")});
    arrowSizeSpin_ = new QDoubleSpinBox(arrowGroup);
    arrowSizeSpin_->setValue(0.35);
    arrowAngleSpin_ = new QDoubleSpinBox(arrowGroup);
    arrowAngleSpin_->setRange(1.0, 89.0);
    arrowAngleSpin_->setValue(20.0);
    arrowAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    arrowFlipCheck_ = new QCheckBox(tr("Flip"), arrowGroup);
    arrowFlipLeftSpin_ = new QDoubleSpinBox(arrowGroup);
    arrowFlipRightSpin_ = new QDoubleSpinBox(arrowGroup);
    arrowForm->addRow(tr("Type:"), arrowTypeCombo_);
    arrowForm->addRow(tr("Size:"), arrowSizeSpin_);
    arrowForm->addRow(tr("Angle:"), arrowAngleSpin_);
    arrowForm->addRow(QString(), arrowFlipCheck_);
    arrowForm->addRow(tr("Flip Dist Left:"), arrowFlipLeftSpin_);
    arrowForm->addRow(tr("Flip Dist Right:"), arrowFlipRightSpin_);
    dimLayout->addWidget(arrowGroup);
    tabs->addTab(dimTab, tr("Dimension"));

    // Tab 2: Dimension Text
    auto* textTab = new QWidget(tabs);
    auto* textForm = new QFormLayout(textTab);

    tolTypeCombo_ = new QComboBox(textTab);
    tolTypeCombo_->addItems({QStringLiteral("None"), QStringLiteral("Stacked"), QStringLiteral("Fixed"), QStringLiteral("Min-Max")});
    tolLowerSpin_ = new QDoubleSpinBox(textTab);
    tolUpperSpin_ = new QDoubleSpinBox(textTab);
    charSpaceSpin_ = new QDoubleSpinBox(textTab);
    charSpaceSpin_->setRange(0.0, 200.0);
    charSpaceSpin_->setValue(20.0);
    charSpaceSpin_->setSuffix(QStringLiteral(" %"));
    slantAngleSpin_ = new QDoubleSpinBox(textTab);
    slantAngleSpin_->setRange(-45.0, 45.0);
    slantAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    monoSpaceCheck_ = new QCheckBox(tr("Mono Space"), textTab);
    fillTextCheck_ = new QCheckBox(tr("Fill Text"), textTab);
    prefixEdit_ = new QLineEdit(textTab);
    suffixEdit_ = new QLineEdit(textTab);
    overwriteCheck_ = new QCheckBox(tr("Overwrite"), textTab);
    overwriteEdit_ = new QLineEdit(textTab);
    overwriteEdit_->setEnabled(false);
    connect(overwriteCheck_, &QCheckBox::toggled, overwriteEdit_, &QWidget::setEnabled);
    textScaleSpin_ = new QDoubleSpinBox(textTab);
    textScaleSpin_->setRange(0.01, 100.0);
    textScaleSpin_->setValue(1.0);
    centeredCheck_ = new QCheckBox(tr("Centered"), textTab);
    centeredCheck_->setChecked(true);
    locationCombo_ = new QComboBox(textTab);
    locationCombo_->addItems({QStringLiteral("Above"), QStringLiteral("In Line")});
    orientationCombo_ = new QComboBox(textTab);
    orientationCombo_->addItems({QStringLiteral("Aligned"), QStringLiteral("Horizontal")});
    fontCombo_ = new QComboBox(textTab);
    fontCombo_->addItems(QFontDatabase::families());
    textHeightSpin_ = new QDoubleSpinBox(textTab);
    textHeightSpin_->setRange(0.01, 100.0);
    textHeightSpin_->setValue(0.35);
    aspectRatioSpin_ = new QDoubleSpinBox(textTab);
    aspectRatioSpin_->setRange(0.1, 10.0);
    aspectRatioSpin_->setValue(1.0);
    boldCheck_ = new QCheckBox(tr("Bold"), textTab);
    italicCheck_ = new QCheckBox(tr("Italic"), textTab);
    underlineCheck_ = new QCheckBox(tr("Underline"), textTab);
    lineSpacingSpin_ = new QDoubleSpinBox(textTab);
    lineSpacingSpin_->setRange(0.0, 500.0);
    lineSpacingSpin_->setValue(100.0);
    lineSpacingSpin_->setSuffix(QStringLiteral(" %"));

    textForm->addRow(tr("Tolerance Type:"), tolTypeCombo_);
    auto* tolRow = new QHBoxLayout();
    tolRow->addWidget(tolLowerSpin_);
    tolRow->addWidget(tolUpperSpin_);
    textForm->addRow(tr("Tolerance Range:"), tolRow);
    textForm->addRow(tr("Char Space:"), charSpaceSpin_);
    textForm->addRow(tr("Slant Angle:"), slantAngleSpin_);
    textForm->addRow(monoSpaceCheck_, fillTextCheck_);
    textForm->addRow(tr("Prefix:"), prefixEdit_);
    textForm->addRow(tr("Suffix:"), suffixEdit_);
    textForm->addRow(overwriteCheck_, overwriteEdit_);
    textForm->addRow(tr("Scale:"), textScaleSpin_);
    textForm->addRow(QString(), centeredCheck_);
    textForm->addRow(tr("Location:"), locationCombo_);
    textForm->addRow(tr("Orientation:"), orientationCombo_);
    textForm->addRow(tr("Font:"), fontCombo_);
    textForm->addRow(tr("Height:"), textHeightSpin_);
    textForm->addRow(tr("Aspect Ratio:"), aspectRatioSpin_);
    auto* styleRow = new QHBoxLayout();
    styleRow->addWidget(boldCheck_);
    styleRow->addWidget(italicCheck_);
    styleRow->addWidget(underlineCheck_);
    textForm->addRow(tr("Style:"), styleRow);
    textForm->addRow(tr("Line Spacing:"), lineSpacingSpin_);
    tabs->addTab(textTab, tr("Dimension Text"));

    root->addWidget(tabs, 1);
    root->addWidget(makeOkCancel(this));
}

QString DimensionSettingsDialog::layer() const { return layerCombo_->currentText(); }
int DimensionSettingsDialog::modeIndex() const {
    if (modeCumulativeRadio_->isChecked()) return 1;
    if (modePartitionedRadio_->isChecked()) return 2;
    return 0;
}
int DimensionSettingsDialog::directionIndex() const {
    if (dirVertRadio_->isChecked()) return 1;
    if (dirAlignedRadio_->isChecked()) return 2;
    if (dirAngleRadio_->isChecked()) return 3;
    return 0;
}
double DimensionSettingsDialog::angleDeg() const { return dirAngleSpin_->value(); }
double DimensionSettingsDialog::extensionOffset() const { return extOffsetSpin_->value(); }
double DimensionSettingsDialog::extensionAbove() const { return extAboveSpin_->value(); }
double DimensionSettingsDialog::extensionBelow() const { return extBelowSpin_->value(); }
QString DimensionSettingsDialog::arrowType() const { return arrowTypeCombo_->currentText(); }
double DimensionSettingsDialog::arrowSize() const { return arrowSizeSpin_->value(); }
double DimensionSettingsDialog::arrowAngleDeg() const { return arrowAngleSpin_->value(); }
QString DimensionSettingsDialog::textPrefix() const { return prefixEdit_->text(); }
QString DimensionSettingsDialog::textSuffix() const { return suffixEdit_->text(); }
bool DimensionSettingsDialog::textOverwrite() const { return overwriteCheck_->isChecked(); }
QString DimensionSettingsDialog::textOverwriteValue() const { return overwriteEdit_->text(); }
double DimensionSettingsDialog::textHeight() const { return textHeightSpin_->value(); }
double DimensionSettingsDialog::charSpacePct() const { return charSpaceSpin_->value(); }
double DimensionSettingsDialog::slantAngleDeg() const { return slantAngleSpin_->value(); }

namespace {
void selectComboText(QComboBox* combo, const QString& text) {
    const int idx = combo->findText(text);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }
}
}  // namespace

void DimensionSettingsDialog::setLayer(const QString& layer) { selectComboText(layerCombo_, layer); }
void DimensionSettingsDialog::setModeIndex(int index) {
    (index == 1 ? modeCumulativeRadio_ : index == 2 ? modePartitionedRadio_ : modeSingleRadio_)
        ->setChecked(true);
}
void DimensionSettingsDialog::setDirectionIndex(int index) {
    QRadioButton* radio = dirAlignedRadio_;
    switch (index) {
        case 0: radio = dirHorizRadio_; break;
        case 1: radio = dirVertRadio_; break;
        case 3: radio = dirAngleRadio_; break;
        default: break;
    }
    radio->setChecked(true);
}
void DimensionSettingsDialog::setAngleDeg(double deg) { dirAngleSpin_->setValue(deg); }
void DimensionSettingsDialog::setExtensionOffset(double value) { extOffsetSpin_->setValue(value); }
void DimensionSettingsDialog::setExtensionAbove(double value) { extAboveSpin_->setValue(value); }
void DimensionSettingsDialog::setExtensionBelow(double value) { extBelowSpin_->setValue(value); }
void DimensionSettingsDialog::setArrowType(const QString& type) { selectComboText(arrowTypeCombo_, type); }
void DimensionSettingsDialog::setArrowSize(double value) { arrowSizeSpin_->setValue(value); }
void DimensionSettingsDialog::setArrowAngleDeg(double deg) { arrowAngleSpin_->setValue(deg); }
void DimensionSettingsDialog::setTextPrefix(const QString& text) { prefixEdit_->setText(text); }
void DimensionSettingsDialog::setTextSuffix(const QString& text) { suffixEdit_->setText(text); }
void DimensionSettingsDialog::setTextOverwrite(bool overwrite) { overwriteCheck_->setChecked(overwrite); }
void DimensionSettingsDialog::setTextOverwriteValue(const QString& text) { overwriteEdit_->setText(text); }
void DimensionSettingsDialog::setTextHeight(double value) { textHeightSpin_->setValue(value); }
void DimensionSettingsDialog::setCharSpacePct(double pct) { charSpaceSpin_->setValue(pct); }
void DimensionSettingsDialog::setSlantAngleDeg(double deg) { slantAngleSpin_->setValue(deg); }

// ============================================================================
// 5. LeaderDatumSettingsDialog
// ============================================================================

LeaderDatumSettingsDialog::LeaderDatumSettingsDialog(QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("leaderDatumSettingsDialog"));
    setWindowTitle(tr("Leader / Datum Settings"));
    resize(380, 340);

    auto* root = new QVBoxLayout(this);

    auto* modeGroup = new QGroupBox(tr("Datum Dimension"), this);
    auto* modeRow = new QHBoxLayout(modeGroup);
    modeXRadio_ = new QRadioButton(tr("X"), modeGroup);
    modeYRadio_ = new QRadioButton(tr("Y"), modeGroup);
    modeXYRadio_ = new QRadioButton(tr("XY"), modeGroup);
    modeXYRadio_->setChecked(true);
    modeRow->addWidget(modeXRadio_);
    modeRow->addWidget(modeYRadio_);
    modeRow->addWidget(modeXYRadio_);
    root->addWidget(modeGroup);

    auto* form = new QFormLayout();
    textEdit_ = new QPlainTextEdit(this);
    textEdit_->setMaximumHeight(80);
    offsetSpin_ = new QDoubleSpinBox(this);
    offsetSpin_->setValue(0.2);
    shoulderSpin_ = new QDoubleSpinBox(this);
    shoulderSpin_->setValue(0.5);
    arrowTypeCombo_ = new QComboBox(this);
    arrowTypeCombo_->addItems({QStringLiteral("Arrow"), QStringLiteral("Circle"), QStringLiteral("Slash")});
    arrowSizeSpin_ = new QDoubleSpinBox(this);
    arrowSizeSpin_->setValue(0.35);
    arrowAngleSpin_ = new QDoubleSpinBox(this);
    arrowAngleSpin_->setRange(1.0, 89.0);
    arrowAngleSpin_->setValue(20.0);
    arrowAngleSpin_->setSuffix(QStringLiteral("\u00B0"));

    form->addRow(tr("Text:"), textEdit_);
    form->addRow(tr("Offset:"), offsetSpin_);
    form->addRow(tr("Shoulder Length:"), shoulderSpin_);
    form->addRow(tr("Arrow Type:"), arrowTypeCombo_);
    form->addRow(tr("Arrow Size:"), arrowSizeSpin_);
    form->addRow(tr("Arrow Angle:"), arrowAngleSpin_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}

LeaderDatumSettingsDialog::DatumMode LeaderDatumSettingsDialog::datumMode() const {
    if (modeXRadio_->isChecked()) return DatumMode::X;
    if (modeYRadio_->isChecked()) return DatumMode::Y;
    return DatumMode::XY;
}
QString LeaderDatumSettingsDialog::text() const { return textEdit_->toPlainText(); }
double LeaderDatumSettingsDialog::offset() const { return offsetSpin_->value(); }
double LeaderDatumSettingsDialog::shoulderLength() const { return shoulderSpin_->value(); }
QString LeaderDatumSettingsDialog::arrowType() const { return arrowTypeCombo_->currentText(); }
double LeaderDatumSettingsDialog::arrowSize() const { return arrowSizeSpin_->value(); }
double LeaderDatumSettingsDialog::arrowAngleDeg() const { return arrowAngleSpin_->value(); }

void LeaderDatumSettingsDialog::setDatumMode(DatumMode mode) {
    (mode == DatumMode::X ? modeXRadio_ : mode == DatumMode::Y ? modeYRadio_ : modeXYRadio_)
        ->setChecked(true);
}
void LeaderDatumSettingsDialog::setText(const QString& text) { textEdit_->setPlainText(text); }
void LeaderDatumSettingsDialog::setOffset(double value) { offsetSpin_->setValue(value); }
void LeaderDatumSettingsDialog::setShoulderLength(double value) { shoulderSpin_->setValue(value); }
void LeaderDatumSettingsDialog::setArrowType(const QString& type) { selectComboText(arrowTypeCombo_, type); }
void LeaderDatumSettingsDialog::setArrowSize(double value) { arrowSizeSpin_->setValue(value); }
void LeaderDatumSettingsDialog::setArrowAngleDeg(double deg) { arrowAngleSpin_->setValue(deg); }

// ============================================================================
// 6. SymbolDialog
// ============================================================================

SymbolDialog::SymbolDialog(const QStringList& layers,
                           const QStringList& loadedSymbols,
                           int selectedSymbolUsageCount,
                           QWidget* parent)
    : QDialog(parent),
      selectedSymbolUsageCount_(selectedSymbolUsageCount) {
    setObjectName(QStringLiteral("symbolDialog"));
    setWindowTitle(tr("Symbol"));
    resize(380, 290);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    layerCombo_ = new QComboBox(this);
    layerCombo_->addItems(layers);
    usePlacementColorCheck_ = new QCheckBox(tr("Use Placement Color"), this);
    nameCombo_ = new QComboBox(this);
    nameCombo_->addItems(loadedSymbols);

    auto* nameRow = new QHBoxLayout();
    nameRow->addWidget(nameCombo_, 1);
    auto* loadBtn = new QPushButton(tr("Load..."), this);
    connect(loadBtn, &QPushButton::clicked, this, &SymbolDialog::onLoadClicked);
    unloadButton_ = new QPushButton(tr("Unload"), this);
    unloadButton_->setEnabled(selectedSymbolUsageCount_ == 0 && nameCombo_->count() > 0);
    connect(unloadButton_, &QPushButton::clicked, this, &SymbolDialog::onUnloadClicked);
    nameRow->addWidget(loadBtn);
    nameRow->addWidget(unloadButton_);

    widthSpin_ = new QDoubleSpinBox(this);
    widthSpin_->setRange(0.01, 10000.0);
    widthSpin_->setValue(1.0);
    heightSpin_ = new QDoubleSpinBox(this);
    heightSpin_->setRange(0.01, 10000.0);
    heightSpin_->setValue(1.0);
    orientationSpin_ = new QDoubleSpinBox(this);
    orientationSpin_->setRange(-360.0, 360.0);
    orientationSpin_->setSuffix(QStringLiteral("\u00B0"));
    dynamicSizeCheck_ = new QCheckBox(tr("Dynamically Size"), this);
    maintainShapeCheck_ = new QCheckBox(tr("Maintain Shape"), this);
    maintainShapeCheck_->setChecked(true);

    form->addRow(tr("Layer:"), layerCombo_);
    form->addRow(QString(), usePlacementColorCheck_);
    form->addRow(tr("Name:"), nameRow);
    form->addRow(tr("Width:"), widthSpin_);
    form->addRow(tr("Height:"), heightSpin_);
    form->addRow(tr("Orientation:"), orientationSpin_);
    form->addRow(dynamicSizeCheck_, maintainShapeCheck_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}

void SymbolDialog::onLoadClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load Symbol"), {}, tr("Symbol Files (*.sym *.dxf *.json);;All Files (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    const QString baseName = QFileInfo(path).completeBaseName();
    if (nameCombo_->findText(baseName) < 0) {
        nameCombo_->addItem(baseName);
    }
    nameCombo_->setCurrentText(baseName);
    unloadButton_->setEnabled(selectedSymbolUsageCount_ == 0 && nameCombo_->count() > 0);
}

void SymbolDialog::onUnloadClicked() {
    const int idx = nameCombo_->currentIndex();
    if (idx >= 0 && selectedSymbolUsageCount_ == 0) {
        nameCombo_->removeItem(idx);
    }
    unloadButton_->setEnabled(selectedSymbolUsageCount_ == 0 && nameCombo_->count() > 0);
}

QString SymbolDialog::layer() const { return layerCombo_->currentText(); }
bool SymbolDialog::usePlacementColor() const { return usePlacementColorCheck_->isChecked(); }
QString SymbolDialog::symbolName() const { return nameCombo_->currentText(); }
double SymbolDialog::width() const { return widthSpin_->value(); }
double SymbolDialog::height() const { return heightSpin_->value(); }
double SymbolDialog::orientationDeg() const { return orientationSpin_->value(); }
bool SymbolDialog::dynamicSize() const { return dynamicSizeCheck_->isChecked(); }
bool SymbolDialog::maintainShape() const { return maintainShapeCheck_->isChecked(); }

// ============================================================================
// 7. CreateSymbolDialog
// ============================================================================

CreateSymbolDialog::CreateSymbolDialog(const QString& defaultFolder,
                                       QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("createSymbolDialog"));
    setWindowTitle(tr("Create Symbol"));
    resize(400, 220);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setMaxLength(32);

    auto* typeRow = new QHBoxLayout();
    drawingRadio_ = new QRadioButton(tr("Drawing"), this);
    databaseRadio_ = new QRadioButton(tr("Database"), this);
    drawingRadio_->setChecked(true);
    typeRow->addWidget(drawingRadio_);
    typeRow->addWidget(databaseRadio_);

    folderEdit_ = new QLineEdit(defaultFolder, this);
    auto* browseBtn = new QPushButton(tr("Browse..."), this);
    connect(browseBtn, &QPushButton::clicked, this, &CreateSymbolDialog::onBrowseClicked);
    auto* folderRow = new QHBoxLayout();
    folderRow->addWidget(folderEdit_, 1);
    folderRow->addWidget(browseBtn);

    replaceOriginalCheck_ = new QCheckBox(tr("Replace Original with Symbol"), this);

    form->addRow(tr("Name (max 32):"), nameEdit_);
    form->addRow(tr("Type:"), typeRow);
    form->addRow(tr("Folder:"), folderRow);
    form->addRow(QString(), replaceOriginalCheck_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &CreateSymbolDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void CreateSymbolDialog::onBrowseClicked() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select Symbol Folder"), folderEdit_->text());
    if (!dir.isEmpty()) {
        folderEdit_->setText(dir);
    }
}

void CreateSymbolDialog::onAcceptClicked() {
    if (nameEdit_->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Create Symbol"), tr("Please enter a symbol name."));
        return;
    }
    accept();
}

QString CreateSymbolDialog::symbolName() const { return nameEdit_->text().trimmed(); }
bool CreateSymbolDialog::isDatabaseSymbol() const { return databaseRadio_->isChecked(); }
QString CreateSymbolDialog::folderPath() const { return folderEdit_->text().trimmed(); }
bool CreateSymbolDialog::replaceOriginal() const { return replaceOriginalCheck_->isChecked(); }

// ============================================================================
// 8. PipeReductionsDialog
// ============================================================================

PipeReductionsDialog::PipeReductionsDialog(const QStringList& layers,
                                           QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("pipeReductionsDialog"));
    setWindowTitle(tr("Pipe Reductions"));
    resize(340, 290);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    layerCombo_ = new QComboBox(this);
    layerCombo_->addItems(layers);
    symbolNameEdit_ = new QLineEdit(QStringLiteral("PipeReduction"), this);
    symbolSizeSpin_ = new QSpinBox(this);
    symbolSizeSpin_->setRange(1, 20);
    symbolSizeSpin_->setValue(5);
    symbolSpacingSpin_ = new QDoubleSpinBox(this);
    symbolSpacingSpin_->setRange(0.1, 20.0);
    symbolSpacingSpin_->setDecimals(2);
    symbolSpacingSpin_->setValue(1.5);
    mainlineCheck_ = new QCheckBox(tr("Mainline items"), this);
    mainlineCheck_->setChecked(true);
    zoneCheck_ = new QCheckBox(tr("Zone items"), this);
    zoneCheck_->setChecked(true);
    includeHydraulicsCheck_ = new QCheckBox(tr("Include hydraulic items"), this);
    usePipeColorsCheck_ = new QCheckBox(tr("Use pipe colors"), this);
    usePipeColorsCheck_->setChecked(true);

    form->addRow(tr("Layer:"), layerCombo_);
    form->addRow(tr("Symbol Name:"), symbolNameEdit_);
    form->addRow(tr("Symbol Size:"), symbolSizeSpin_);
    form->addRow(tr("Symbol Spacing:"), symbolSpacingSpin_);
    form->addRow(QString(), mainlineCheck_);
    form->addRow(QString(), zoneCheck_);
    form->addRow(QString(), includeHydraulicsCheck_);
    form->addRow(QString(), usePipeColorsCheck_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}

QString PipeReductionsDialog::layer() const { return layerCombo_->currentText(); }
QString PipeReductionsDialog::symbolName() const { return symbolNameEdit_->text().trimmed(); }
int PipeReductionsDialog::symbolSize() const { return symbolSizeSpin_->value(); }
double PipeReductionsDialog::symbolSpacing() const { return symbolSpacingSpin_->value(); }
bool PipeReductionsDialog::mainlineItems() const { return mainlineCheck_->isChecked(); }
bool PipeReductionsDialog::zoneItems() const { return zoneCheck_->isChecked(); }
bool PipeReductionsDialog::includeHydraulics() const { return includeHydraulicsCheck_->isChecked(); }
bool PipeReductionsDialog::usePipeColors() const { return usePipeColorsCheck_->isChecked(); }

// ============================================================================
// 9. LinearCopyDialog
// ============================================================================

LinearCopyDialog::LinearCopyDialog(int defaultCopies, QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("linearCopyDialog"));
    setWindowTitle(tr("Linear Copy"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    copiesSpin_ = new QSpinBox(this);
    copiesSpin_->setRange(1, 10000);
    copiesSpin_->setValue(defaultCopies < 1 ? 1 : defaultCopies);
    form->addRow(tr("Number of Copies:"), copiesSpin_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}
int LinearCopyDialog::copies() const { return copiesSpin_->value(); }

// ============================================================================
// 10. RadialCopyDialog
// ============================================================================

RadialCopyDialog::RadialCopyDialog(int defaultCopies,
                                   double defaultSpanAngleDeg,
                                   QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("radialCopyDialog"));
    setWindowTitle(tr("Radial Copy"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    copiesSpin_ = new QSpinBox(this);
    copiesSpin_->setRange(1, 10000);
    copiesSpin_->setValue(defaultCopies < 1 ? 1 : defaultCopies);
    spanAngleSpin_ = new QDoubleSpinBox(this);
    spanAngleSpin_->setRange(-3600.0, 3600.0);
    spanAngleSpin_->setDecimals(1);
    spanAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
    spanAngleSpin_->setValue(defaultSpanAngleDeg);
    form->addRow(tr("Number of Copies:"), copiesSpin_);
    form->addRow(tr("Span Angle:"), spanAngleSpin_);
    form_ = form;
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}
int RadialCopyDialog::copies() const { return copiesSpin_->value(); }
double RadialCopyDialog::spanAngleDeg() const { return spanAngleSpin_->value(); }
void RadialCopyDialog::setCenter(const irrigation::core::Point2D& centerM) {
    if (!centerXSpin_) {
        centerXSpin_ = new QDoubleSpinBox(this);
        centerXSpin_->setObjectName(QStringLiteral("radialCenterXSpin"));
        centerYSpin_ = new QDoubleSpinBox(this);
        centerYSpin_->setObjectName(QStringLiteral("radialCenterYSpin"));
        for (auto* sp : {centerXSpin_, centerYSpin_}) {
            sp->setRange(-1e9, 1e9);
            sp->setDecimals(4);
            sp->setSuffix(QStringLiteral(" m"));
        }
        form_->addRow(tr("Center X:"), centerXSpin_);
        form_->addRow(tr("Center Y:"), centerYSpin_);
    }
    centerXSpin_->setValue(centerM.x);
    centerYSpin_->setValue(centerM.y);
}
std::optional<irrigation::core::Point2D> RadialCopyDialog::center() const {
    if (!centerXSpin_) {
        return std::nullopt;
    }
    return irrigation::core::Point2D{centerXSpin_->value(), centerYSpin_->value()};
}

// ============================================================================
// 11. ArrayCopyDialog
// ============================================================================

ArrayCopyDialog::ArrayCopyDialog(int defaultColumns,
                                 int defaultRows,
                                 QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("arrayCopyDialog"));
    setWindowTitle(tr("Array Copy"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    columnsSpin_ = new QSpinBox(this);
    columnsSpin_->setRange(1, 1000);
    columnsSpin_->setValue(defaultColumns < 1 ? 1 : defaultColumns);
    rowsSpin_ = new QSpinBox(this);
    rowsSpin_->setRange(1, 1000);
    rowsSpin_->setValue(defaultRows < 1 ? 1 : defaultRows);
    form->addRow(tr("Columns:"), columnsSpin_);
    form->addRow(tr("Rows:"), rowsSpin_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}
int ArrayCopyDialog::columns() const { return columnsSpin_->value(); }
int ArrayCopyDialog::rows() const { return rowsSpin_->value(); }

// ============================================================================
// 12. OffsetCopyDialog
// ============================================================================

OffsetCopyDialog::OffsetCopyDialog(bool fixedDistance,
                                   double distance,
                                   QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("offsetCopyDialog"));
    setWindowTitle(tr("Offset Copy"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    fixedDistanceCheck_ = new QCheckBox(tr("Fixed Distance"), this);
    fixedDistanceCheck_->setChecked(fixedDistance);
    distanceSpin_ = new QDoubleSpinBox(this);
    distanceSpin_->setRange(0.001, 100000.0);
    distanceSpin_->setDecimals(3);
    distanceSpin_->setValue(distance > 0.0 ? distance : 1.0);
    distanceSpin_->setEnabled(fixedDistance);
    connect(fixedDistanceCheck_, &QCheckBox::toggled, distanceSpin_, &QWidget::setEnabled);
    form->addRow(QString(), fixedDistanceCheck_);
    form->addRow(tr("Offset Distance:"), distanceSpin_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}
bool OffsetCopyDialog::fixedDistance() const { return fixedDistanceCheck_->isChecked(); }
double OffsetCopyDialog::distance() const { return distanceSpin_->value(); }

// ============================================================================
// 13. ResizeDialog
// ============================================================================

ResizeDialog::ResizeDialog(double scaleFactor,
                           bool specifyCoordinates,
                           double anchorX,
                           double anchorY,
                           QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("resizeDialog"));
    setWindowTitle(tr("Resize"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    scaleSpin_ = new QDoubleSpinBox(this);
    scaleSpin_->setRange(0.0001, 10000.0);
    scaleSpin_->setDecimals(4);
    scaleSpin_->setValue(scaleFactor > 0.0 ? scaleFactor : 1.0);

    specifyCoordsCheck_ = new QCheckBox(tr("Specify Coordinates"), this);
    specifyCoordsCheck_->setChecked(specifyCoordinates);

    anchorXSpin_ = new QDoubleSpinBox(this);
    anchorXSpin_->setRange(-1e7, 1e7);
    anchorXSpin_->setDecimals(3);
    anchorXSpin_->setSuffix(QStringLiteral(" m"));  // values are model metres
    anchorXSpin_->setValue(anchorX);
    anchorXSpin_->setEnabled(specifyCoordinates);

    anchorYSpin_ = new QDoubleSpinBox(this);
    anchorYSpin_->setRange(-1e7, 1e7);
    anchorYSpin_->setDecimals(3);
    anchorYSpin_->setSuffix(QStringLiteral(" m"));
    anchorYSpin_->setValue(anchorY);
    anchorYSpin_->setEnabled(specifyCoordinates);

    connect(specifyCoordsCheck_, &QCheckBox::toggled, anchorXSpin_, &QWidget::setEnabled);
    connect(specifyCoordsCheck_, &QCheckBox::toggled, anchorYSpin_, &QWidget::setEnabled);

    form->addRow(tr("Scale Factor:"), scaleSpin_);
    form->addRow(QString(), specifyCoordsCheck_);
    form->addRow(tr("Anchor X:"), anchorXSpin_);
    form->addRow(tr("Anchor Y:"), anchorYSpin_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));
}
double ResizeDialog::scaleFactor() const { return scaleSpin_->value(); }
bool ResizeDialog::specifyCoordinates() const { return specifyCoordsCheck_->isChecked(); }
double ResizeDialog::anchorX() const { return anchorXSpin_->value(); }
double ResizeDialog::anchorY() const { return anchorYSpin_->value(); }

// ============================================================================
// 14. ConnectionPropertiesDialog
// ============================================================================

ConnectionPropertiesDialog::ConnectionPropertiesDialog(
    const irrigation::core::CatalogSnapshot& catalog,
    const QStringList& layers,
    double defaultMaxLength,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("connectionPropertiesDialog"));
    setWindowTitle(tr("Connection Properties"));
    resize(380, 250);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    matchNearestCheck_ = new QCheckBox(tr("Match nearest pipe"), this);
    matchNearestCheck_->setChecked(true);
    connect(matchNearestCheck_, &QCheckBox::toggled,
            this, &ConnectionPropertiesDialog::updateExplicitEnabled);

    maxLengthSpin_ = new QDoubleSpinBox(this);
    maxLengthSpin_->setRange(0.01, 1000.0);
    maxLengthSpin_->setDecimals(3);
    maxLengthSpin_->setValue(defaultMaxLength > 0.0 ? defaultMaxLength : 2.0);

    pipeCombo_ = new QComboBox(this);
    pipeCombo_->addItem(tr("Computer Selected"), QString());
    for (const auto& p : catalog.pipes) {
        pipeCombo_->addItem(QString::fromStdString(p.base.description),
                            QString::fromStdString(p.base.id));
    }

    layerCombo_ = new QComboBox(this);
    layerCombo_->addItems(layers);

    lineWidthSpin_ = new QDoubleSpinBox(this);
    lineWidthSpin_->setRange(0.1, 15.0);
    lineWidthSpin_->setDecimals(1);
    lineWidthSpin_->setValue(1.0);

    computerSizedCheck_ = new QCheckBox(tr("Computer Sized"), this);
    computerSizedCheck_->setChecked(true);

    form->addRow(QString(), matchNearestCheck_);
    form->addRow(tr("Max Connecting Length:"), maxLengthSpin_);
    form->addRow(tr("Pipe:"), pipeCombo_);
    form->addRow(tr("Layer:"), layerCombo_);
    form->addRow(tr("Line Width:"), lineWidthSpin_);
    form->addRow(QString(), computerSizedCheck_);
    root->addLayout(form);
    root->addWidget(makeOkCancel(this));

    updateExplicitEnabled(true);
}

void ConnectionPropertiesDialog::updateExplicitEnabled(bool matchNearest) {
    const bool enableExplicit = !matchNearest;
    pipeCombo_->setEnabled(enableExplicit);
    layerCombo_->setEnabled(enableExplicit);
    lineWidthSpin_->setEnabled(enableExplicit);
    computerSizedCheck_->setEnabled(enableExplicit);
}

bool ConnectionPropertiesDialog::matchNearestPipe() const { return matchNearestCheck_->isChecked(); }
double ConnectionPropertiesDialog::maxLength() const { return maxLengthSpin_->value(); }
irrigation::core::CatalogItemId ConnectionPropertiesDialog::pipeId() const {
    return pipeCombo_->currentData().toString().toStdString();
}
QString ConnectionPropertiesDialog::layer() const { return layerCombo_->currentText(); }
double ConnectionPropertiesDialog::lineWidth() const { return lineWidthSpin_->value(); }
bool ConnectionPropertiesDialog::computerSized() const { return computerSizedCheck_->isChecked(); }

// ============================================================================
// 15. UserAttributesDialog
// ============================================================================

UserAttributesDialog::UserAttributesDialog(const QString& initialAttributes,
                                           QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("userAttributesDialog"));
    setWindowTitle(tr("User Attributes"));
    resize(420, 260);

    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(tr("Custom / XML-tagged entity attributes:"), this));
    textEdit_ = new QPlainTextEdit(this);
    textEdit_->setObjectName(QStringLiteral("userAttributesEdit"));
    textEdit_->setPlainText(initialAttributes);
    root->addWidget(textEdit_, 1);
    root->addWidget(makeOkCancel(this));
}

QString UserAttributesDialog::attributes() const {
    return textEdit_ ? textEdit_->toPlainText() : QString();
}

// ============================================================================
// 16. HelpTopicsDialog
// ============================================================================

HelpTopicsDialog::HelpTopicsDialog(QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("helpTopicsDialog"));
    setWindowTitle(tr("Help Topics"));
    resize(780, 520);

    topics_ = {
        {
            tr("Getting Started"),
            QStringLiteral("overview workspace new open save project layers"),
            tr("<h2>Getting Started</h2>"
               "<p>Use <b>File &rarr; New</b> (Ctrl+N) to start a blank irrigation plan, "
               "or <b>File &rarr; Open</b> (Ctrl+O) to open an existing project. "
               "Organize drafting and hydraulic objects using the docked <b>Layer Bar</b> (Ctrl+L).</p>")
        },
        {
            tr("Menus & Commands"),
            QStringLiteral("file edit view draw hydraulic electrical settings modify tools design reports plot help"),
            tr("<h2>Menus &amp; Commands</h2>"
               "<p>The main menu bar provides 14 top-level menus: File, Edit, View, Draw, "
               "Hydraulic, Electrical, Settings, Modify, Tools, Design, Reports, "
               "Plot Template, User Tools, and Help.</p>"
               "<p>Use <b>Settings</b> to open the unified 14-tab configuration sheet covering "
               "Units, Snap, Grid/Origin, Layers, Drawing, Mouse, Names, Company, Client, and Labels.</p>")
        },
        {
            tr("Toolbars & Customization"),
            QStringLiteral("toolbars customize tooltips cool look large buttons dock floating"),
            tr("<h2>Toolbars &amp; Customization</h2>"
               "<p>Built-in toolbars include File, Electric, Hydraulic, Tool, Design, Dimension, "
               "Snap, Zoom, Select, Modify, and Drawing. Right-click any toolbar or choose "
               "<b>View &rarr; ToolBars</b> to toggle visibility, switch between standard and "
               "large buttons, enable tooltips, or reset layout.</p>")
        },
        {
            tr("Keyboard Shortcuts"),
            QStringLiteral("shortcuts keys f1 f5 f9 esc ctrl+g ctrl+l ctrl+s ctrl+z pgup pgdn"),
            tr("<h2>Keyboard Shortcuts</h2>"
               "<ul>"
               "<li><b>F1</b>: Open Help Topics</li>"
               "<li><b>F5</b>: Redraw canvas</li>"
               "<li><b>PgUp / PgDn</b>: Zoom In / Zoom Out</li>"
               "<li><b>Ctrl+G</b>: Goto Coordinates</li>"
               "<li><b>Ctrl+L</b>: Toggle Layer Bar</li>"
               "<li><b>Ctrl+Shift+A</b>: Clear Selection</li>"
               "<li><b>Ctrl+Shift+C</b>: Select Connected Hydraulic Network</li>"
               "<li><b>Ctrl+Shift+F</b>: Toggle Selection Filter</li>"
               "<li><b>Ctrl+Shift+S</b>: Cycle Default Snap Mode</li>"
               "<li><b>Esc, Esc</b>: Return to Select Object mode</li>"
               "</ul>")
        },
        {
            tr("Hydraulic Design Workflow"),
            QStringLiteral("hydraulics water supply control valve pipe outlet sprayline design sizing pressure velocity"),
            tr("<h2>Hydraulic Design Workflow</h2>"
               "<ol>"
               "<li>Place a single <b>Water Supply</b> with working head and maximum available flow.</li>"
               "<li>Draw mainline pipes, place <b>Control Valves</b> to define zones, and route zone pipes.</li>"
               "<li>Place <b>Outlets</b> (or use Sprayline / Autohead macros) and connect them to zone pipes.</li>"
               "<li>Run <b>Design &rarr; Design</b> to size velocity-limited pipes and compute pressures.</li>"
               "<li>Run <b>Design &rarr; Computer Selection of Fittings</b> to match fittings and assemblies.</li>"
               "<li>Open <b>Reports</b> to inspect summaries, duty tables, BOM, and costing reports.</li>"
               "</ol>")
        },
        {
            tr("Troubleshooting"),
            QStringLiteral("error warning unconnected zero flow negative pressure velocity repair"),
            tr("<h2>Troubleshooting</h2>"
               "<ul>"
               "<li><b>Unconnected Outlets:</b> Use <b>Tools &rarr; Connect Outlets</b> or verify snap tolerance in Settings &rarr; Snap.</li>"
               "<li><b>Zero-Flow Pipes:</b> Check that downstream outlets are connected and enabled.</li>"
               "<li><b>High Velocity / Pressure Drop:</b> Review Design Parameters velocity limits or upsize fixed pipes.</li>"
               "<li><b>Project Integrity:</b> Run <b>File &rarr; Repair</b> to audit and fix orphan junctions or zero-length segments.</li>"
               "</ul>")
        }
    };

    auto* root = new QVBoxLayout(this);
    auto* split = new QHBoxLayout();

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setMinimumWidth(240);
    tabWidget_->setMaximumWidth(280);

    // Tab 1: Contents
    contentsList_ = new QListWidget(tabWidget_);
    contentsList_->setObjectName(QStringLiteral("helpContentsList"));
    for (const auto& t : topics_) {
        contentsList_->addItem(t.title);
    }
    connect(contentsList_, &QListWidget::currentRowChanged,
            this, &HelpTopicsDialog::onTopicSelected);
    tabWidget_->addTab(contentsList_, tr("Contents"));

    // Tab 2: Index
    auto* indexTab = new QWidget(tabWidget_);
    auto* indexLayout = new QVBoxLayout(indexTab);
    indexFilterEdit_ = new QLineEdit(indexTab);
    indexFilterEdit_->setPlaceholderText(tr("Type keyword..."));
    indexList_ = new QListWidget(indexTab);
    indexList_->setObjectName(QStringLiteral("helpIndexList"));
    for (const auto& t : topics_) {
        indexList_->addItem(t.title);
    }
    connect(indexFilterEdit_, &QLineEdit::textChanged, this, [this](const QString& filter) {
        const QString f = filter.trimmed().toLower();
        for (int i = 0; i < indexList_->count(); ++i) {
            auto* item = indexList_->item(i);
            const bool match = f.isEmpty() ||
                               item->text().toLower().contains(f) ||
                               topics_[static_cast<std::size_t>(i)].keywords.toLower().contains(f);
            item->setHidden(!match);
        }
    });
    connect(indexList_, &QListWidget::itemActivated,
            this, &HelpTopicsDialog::onIndexItemActivated);
    connect(indexList_, &QListWidget::itemClicked,
            this, &HelpTopicsDialog::onIndexItemActivated);
    indexLayout->addWidget(indexFilterEdit_);
    indexLayout->addWidget(indexList_, 1);
    tabWidget_->addTab(indexTab, tr("Index"));

    // Tab 3: Search
    auto* searchTab = new QWidget(tabWidget_);
    auto* searchLayout = new QVBoxLayout(searchTab);
    auto* searchRow = new QHBoxLayout();
    searchEdit_ = new QLineEdit(searchTab);
    searchEdit_->setObjectName(QStringLiteral("helpSearchEdit"));
    searchEdit_->setPlaceholderText(tr("Search help..."));
    searchButton_ = new QPushButton(tr("Find"), searchTab);
    searchButton_->setObjectName(QStringLiteral("helpSearchButton"));
    connect(searchButton_, &QPushButton::clicked, this, &HelpTopicsDialog::onSearchClicked);
    connect(searchEdit_, &QLineEdit::returnPressed, this, &HelpTopicsDialog::onSearchClicked);
    searchRow->addWidget(searchEdit_, 1);
    searchRow->addWidget(searchButton_);
    searchResultsList_ = new QListWidget(searchTab);
    searchResultsList_->setObjectName(QStringLiteral("helpSearchResultsList"));
    connect(searchResultsList_, &QListWidget::currentRowChanged,
            this, &HelpTopicsDialog::onSearchResultSelected);
    searchLayout->addLayout(searchRow);
    searchLayout->addWidget(searchResultsList_, 1);
    tabWidget_->addTab(searchTab, tr("Search"));

    viewer_ = new QTextBrowser(this);
    viewer_->setObjectName(QStringLiteral("helpTopicBrowser"));
    viewer_->setOpenExternalLinks(false);

    split->addWidget(tabWidget_);
    split->addWidget(viewer_, 1);
    root->addLayout(split, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    if (!topics_.empty()) {
        contentsList_->setCurrentRow(0);
        showTopic(0);
    }
}

int HelpTopicsDialog::searchMatchCount() const {
    return searchResultsList_ ? searchResultsList_->count() : 0;
}

void HelpTopicsDialog::performSearch(const QString& query) {
    searchEdit_->setText(query);
    onSearchClicked();
}

void HelpTopicsDialog::onTopicSelected(int row) {
    showTopic(row);
}

void HelpTopicsDialog::onIndexItemActivated() {
    const int row = indexList_->currentRow();
    showTopic(row);
}

void HelpTopicsDialog::onSearchClicked() {
    const QString q = searchEdit_->text().trimmed().toLower();
    searchResultsList_->clear();
    for (std::size_t i = 0; i < topics_.size(); ++i) {
        const auto& t = topics_[i];
        if (q.isEmpty() ||
            t.title.toLower().contains(q) ||
            t.keywords.toLower().contains(q) ||
            t.htmlBody.toLower().contains(q)) {
            auto* item = new QListWidgetItem(t.title, searchResultsList_);
            item->setData(Qt::UserRole, static_cast<int>(i));
        }
    }
    if (searchResultsList_->count() > 0) {
        searchResultsList_->setCurrentRow(0);
    }
}

void HelpTopicsDialog::onSearchResultSelected(int row) {
    if (row < 0 || !searchResultsList_) {
        return;
    }
    const auto* item = searchResultsList_->item(row);
    if (item) {
        showTopic(item->data(Qt::UserRole).toInt());
    }
}

void HelpTopicsDialog::showTopic(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= topics_.size()) {
        return;
    }
    viewer_->setHtml(topics_[static_cast<std::size_t>(index)].htmlBody);
}

}  // namespace irrigation::ui
