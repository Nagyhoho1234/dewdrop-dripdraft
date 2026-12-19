// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <optional>
#include <vector>

#include <QColor>
#include <QDialog>
#include <QString>
#include <QStringList>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/types.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTabWidget;
class QTextBrowser;

namespace irrigation::ui {

// 1. DoubleLineDialog
class DoubleLineDialog : public QDialog {
    Q_OBJECT
public:
    explicit DoubleLineDialog(double leftOffset = 0.25,
                              double rightOffset = 0.25,
                              bool solidFill = false,
                              QWidget* parent = nullptr);
    [[nodiscard]] double leftOffset() const;
    [[nodiscard]] double rightOffset() const;
    [[nodiscard]] bool solidFill() const;
private:
    QDoubleSpinBox* leftOffsetSpin_ = nullptr;
    QDoubleSpinBox* rightOffsetSpin_ = nullptr;
    QCheckBox* solidFillCheck_ = nullptr;
};

// 2. PolygonDialog
class PolygonDialog : public QDialog {
    Q_OBJECT
public:
    explicit PolygonDialog(int sides = 6,
                           bool centerMode = true,
                           bool circumscribe = true,
                           QWidget* parent = nullptr);
    [[nodiscard]] int sides() const;
    [[nodiscard]] bool circumscribe() const;
private:
    QSpinBox* sidesSpin_ = nullptr;
    QRadioButton* circumscribeRadio_ = nullptr;
    QRadioButton* inscribeRadio_ = nullptr;
};

// 3. HatchDialog
class HatchDialog : public QDialog {
    Q_OBJECT
public:
    explicit HatchDialog(const QStringList& layers = {QStringLiteral("DRAWING")},
                         bool boundaryMode = false,
                         QWidget* parent = nullptr);
    [[nodiscard]] QString layer() const;
    [[nodiscard]] QColor color() const;
    [[nodiscard]] int lineType() const;
    [[nodiscard]] double lineWidth() const;
    [[nodiscard]] QString patternName() const;
    [[nodiscard]] double scale() const;
    [[nodiscard]] double angleDeg() const;
    [[nodiscard]] bool showBoundary() const;
private slots:
    void onPickColor();
private:
    void updateColorSwatch();
    QComboBox* layerCombo_ = nullptr;
    QPushButton* colorButton_ = nullptr;
    QColor color_{0, 0, 0};
    QSpinBox* lineTypeSpin_ = nullptr;
    QDoubleSpinBox* lineWidthSpin_ = nullptr;
    QComboBox* patternCombo_ = nullptr;
    QDoubleSpinBox* scaleSpin_ = nullptr;
    QDoubleSpinBox* angleSpin_ = nullptr;
    QCheckBox* showBoundaryCheck_ = nullptr;
};

// 4. DimensionSettingsDialog (2 tabs: Dimension + Dimension Text)
class DimensionSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit DimensionSettingsDialog(const QStringList& layers = {QStringLiteral("DRAWING")},
                                     QWidget* parent = nullptr);
    [[nodiscard]] QString layer() const;
    [[nodiscard]] int modeIndex() const;           // 0=Single, 1=Cumulative, 2=Partitioned
    [[nodiscard]] int directionIndex() const;      // 0=Horizontal, 1=Vertical, 2=Aligned, 3=Angle
    [[nodiscard]] double angleDeg() const;
    [[nodiscard]] double extensionOffset() const;
    [[nodiscard]] double extensionAbove() const;
    [[nodiscard]] double extensionBelow() const;
    [[nodiscard]] QString arrowType() const;
    [[nodiscard]] double arrowSize() const;
    [[nodiscard]] double arrowAngleDeg() const;
    [[nodiscard]] QString textPrefix() const;
    [[nodiscard]] QString textSuffix() const;
    [[nodiscard]] bool textOverwrite() const;
    [[nodiscard]] QString textOverwriteValue() const;
    [[nodiscard]] double textHeight() const;
    [[nodiscard]] double charSpacePct() const;
    [[nodiscard]] double slantAngleDeg() const;

    // Seed the dialog from the current dimension style (an unknown layer
    // name leaves the layer selection unchanged).
    void setLayer(const QString& layer);
    void setModeIndex(int index);
    void setDirectionIndex(int index);
    void setAngleDeg(double deg);
    void setExtensionOffset(double value);
    void setExtensionAbove(double value);
    void setExtensionBelow(double value);
    void setArrowType(const QString& type);
    void setArrowSize(double value);
    void setArrowAngleDeg(double deg);
    void setTextPrefix(const QString& text);
    void setTextSuffix(const QString& text);
    void setTextOverwrite(bool overwrite);
    void setTextOverwriteValue(const QString& text);
    void setTextHeight(double value);
    void setCharSpacePct(double pct);
    void setSlantAngleDeg(double deg);
private:
    QComboBox* layerCombo_ = nullptr;
    QRadioButton* modeSingleRadio_ = nullptr;
    QRadioButton* modeCumulativeRadio_ = nullptr;
    QRadioButton* modePartitionedRadio_ = nullptr;
    QRadioButton* dirHorizRadio_ = nullptr;
    QRadioButton* dirVertRadio_ = nullptr;
    QRadioButton* dirAlignedRadio_ = nullptr;
    QRadioButton* dirAngleRadio_ = nullptr;
    QDoubleSpinBox* dirAngleSpin_ = nullptr;
    QDoubleSpinBox* extOffsetSpin_ = nullptr;
    QDoubleSpinBox* extAboveSpin_ = nullptr;
    QDoubleSpinBox* extBelowSpin_ = nullptr;
    QCheckBox* extStretchCheck_ = nullptr;
    QCheckBox* extProximityCheck_ = nullptr;
    QComboBox* arrowTypeCombo_ = nullptr;
    QDoubleSpinBox* arrowSizeSpin_ = nullptr;
    QDoubleSpinBox* arrowAngleSpin_ = nullptr;
    QCheckBox* arrowFlipCheck_ = nullptr;
    QDoubleSpinBox* arrowFlipLeftSpin_ = nullptr;
    QDoubleSpinBox* arrowFlipRightSpin_ = nullptr;

    QComboBox* tolTypeCombo_ = nullptr;
    QDoubleSpinBox* tolLowerSpin_ = nullptr;
    QDoubleSpinBox* tolUpperSpin_ = nullptr;
    QDoubleSpinBox* charSpaceSpin_ = nullptr;
    QDoubleSpinBox* slantAngleSpin_ = nullptr;
    QCheckBox* monoSpaceCheck_ = nullptr;
    QCheckBox* fillTextCheck_ = nullptr;
    QLineEdit* prefixEdit_ = nullptr;
    QLineEdit* suffixEdit_ = nullptr;
    QCheckBox* overwriteCheck_ = nullptr;
    QLineEdit* overwriteEdit_ = nullptr;
    QDoubleSpinBox* textScaleSpin_ = nullptr;
    QCheckBox* centeredCheck_ = nullptr;
    QComboBox* locationCombo_ = nullptr;
    QComboBox* orientationCombo_ = nullptr;
    QComboBox* fontCombo_ = nullptr;
    QDoubleSpinBox* textHeightSpin_ = nullptr;
    QDoubleSpinBox* aspectRatioSpin_ = nullptr;
    QCheckBox* boldCheck_ = nullptr;
    QCheckBox* italicCheck_ = nullptr;
    QCheckBox* underlineCheck_ = nullptr;
    QDoubleSpinBox* lineSpacingSpin_ = nullptr;
};

// 5. LeaderDatumSettingsDialog
class LeaderDatumSettingsDialog : public QDialog {
    Q_OBJECT
public:
    enum class DatumMode { X, Y, XY };
    explicit LeaderDatumSettingsDialog(QWidget* parent = nullptr);
    [[nodiscard]] DatumMode datumMode() const;
    [[nodiscard]] QString text() const;
    [[nodiscard]] double offset() const;
    [[nodiscard]] double shoulderLength() const;
    [[nodiscard]] QString arrowType() const;
    [[nodiscard]] double arrowSize() const;
    [[nodiscard]] double arrowAngleDeg() const;

    // Seed the dialog from the current leader / datum style.
    void setDatumMode(DatumMode mode);
    void setText(const QString& text);
    void setOffset(double value);
    void setShoulderLength(double value);
    void setArrowType(const QString& type);
    void setArrowSize(double value);
    void setArrowAngleDeg(double deg);
private:
    QRadioButton* modeXRadio_ = nullptr;
    QRadioButton* modeYRadio_ = nullptr;
    QRadioButton* modeXYRadio_ = nullptr;
    QPlainTextEdit* textEdit_ = nullptr;
    QDoubleSpinBox* offsetSpin_ = nullptr;
    QDoubleSpinBox* shoulderSpin_ = nullptr;
    QComboBox* arrowTypeCombo_ = nullptr;
    QDoubleSpinBox* arrowSizeSpin_ = nullptr;
    QDoubleSpinBox* arrowAngleSpin_ = nullptr;
};

// 6. SymbolDialog
class SymbolDialog : public QDialog {
    Q_OBJECT
public:
    explicit SymbolDialog(const QStringList& layers = {QStringLiteral("DRAWING_SYMBOLS")},
                          const QStringList& loadedSymbols = {},
                          int selectedSymbolUsageCount = 0,
                          QWidget* parent = nullptr);
    [[nodiscard]] QString layer() const;
    [[nodiscard]] bool usePlacementColor() const;
    [[nodiscard]] QString symbolName() const;
    [[nodiscard]] double width() const;
    [[nodiscard]] double height() const;
    [[nodiscard]] double orientationDeg() const;
    [[nodiscard]] bool dynamicSize() const;
    [[nodiscard]] bool maintainShape() const;
private slots:
    void onLoadClicked();
    void onUnloadClicked();
private:
    QComboBox* layerCombo_ = nullptr;
    QCheckBox* usePlacementColorCheck_ = nullptr;
    QComboBox* nameCombo_ = nullptr;
    QPushButton* unloadButton_ = nullptr;
    QDoubleSpinBox* widthSpin_ = nullptr;
    QDoubleSpinBox* heightSpin_ = nullptr;
    QDoubleSpinBox* orientationSpin_ = nullptr;
    QCheckBox* dynamicSizeCheck_ = nullptr;
    QCheckBox* maintainShapeCheck_ = nullptr;
    int selectedSymbolUsageCount_ = 0;
};

// 7. CreateSymbolDialog
class CreateSymbolDialog : public QDialog {
    Q_OBJECT
public:
    explicit CreateSymbolDialog(const QString& defaultFolder = {},
                                QWidget* parent = nullptr);
    [[nodiscard]] QString symbolName() const;
    [[nodiscard]] bool isDatabaseSymbol() const;
    [[nodiscard]] QString folderPath() const;
    [[nodiscard]] bool replaceOriginal() const;
private slots:
    void onBrowseClicked();
    void onAcceptClicked();
private:
    QLineEdit* nameEdit_ = nullptr;
    QRadioButton* drawingRadio_ = nullptr;
    QRadioButton* databaseRadio_ = nullptr;
    QLineEdit* folderEdit_ = nullptr;
    QCheckBox* replaceOriginalCheck_ = nullptr;
};

// 8. PipeReductionsDialog
class PipeReductionsDialog : public QDialog {
    Q_OBJECT
public:
    explicit PipeReductionsDialog(const QStringList& layers = {QStringLiteral("ANNOTATIONS")},
                                  QWidget* parent = nullptr);
    [[nodiscard]] QString layer() const;
    [[nodiscard]] QString symbolName() const;
    [[nodiscard]] int symbolSize() const;
    [[nodiscard]] double symbolSpacing() const;
    [[nodiscard]] bool mainlineItems() const;
    [[nodiscard]] bool zoneItems() const;
    [[nodiscard]] bool includeHydraulics() const;
    [[nodiscard]] bool usePipeColors() const;
private:
    QComboBox* layerCombo_ = nullptr;
    QLineEdit* symbolNameEdit_ = nullptr;
    QSpinBox* symbolSizeSpin_ = nullptr;
    QDoubleSpinBox* symbolSpacingSpin_ = nullptr;
    QCheckBox* mainlineCheck_ = nullptr;
    QCheckBox* zoneCheck_ = nullptr;
    QCheckBox* includeHydraulicsCheck_ = nullptr;
    QCheckBox* usePipeColorsCheck_ = nullptr;
};

// 9. LinearCopyDialog
class LinearCopyDialog : public QDialog {
    Q_OBJECT
public:
    explicit LinearCopyDialog(int defaultCopies = 1, QWidget* parent = nullptr);
    [[nodiscard]] int copies() const;
private:
    QSpinBox* copiesSpin_ = nullptr;
};

// 10. RadialCopyDialog
class RadialCopyDialog : public QDialog {
    Q_OBJECT
public:
    explicit RadialCopyDialog(int defaultCopies = 4,
                              double defaultSpanAngleDeg = 360.0,
                              QWidget* parent = nullptr);
    [[nodiscard]] int copies() const;
    [[nodiscard]] double spanAngleDeg() const;
    // Shows editable "Center X / Center Y" rows (model metres) pre-filled with `centerM`.
    // Without this call the dialog has no centre and center() is nullopt.
    void setCenter(const irrigation::core::Point2D& centerM);
    [[nodiscard]] std::optional<irrigation::core::Point2D> center() const;
private:
    QSpinBox* copiesSpin_ = nullptr;
    QDoubleSpinBox* spanAngleSpin_ = nullptr;
    QDoubleSpinBox* centerXSpin_ = nullptr;
    QDoubleSpinBox* centerYSpin_ = nullptr;
    QFormLayout* form_ = nullptr;
};

// 11. ArrayCopyDialog
class ArrayCopyDialog : public QDialog {
    Q_OBJECT
public:
    explicit ArrayCopyDialog(int defaultColumns = 2,
                             int defaultRows = 2,
                             QWidget* parent = nullptr);
    [[nodiscard]] int columns() const;
    [[nodiscard]] int rows() const;
private:
    QSpinBox* columnsSpin_ = nullptr;
    QSpinBox* rowsSpin_ = nullptr;
};

// 12. OffsetCopyDialog
class OffsetCopyDialog : public QDialog {
    Q_OBJECT
public:
    explicit OffsetCopyDialog(bool fixedDistance = true,
                              double distance = 1.0,
                              QWidget* parent = nullptr);
    [[nodiscard]] bool fixedDistance() const;
    [[nodiscard]] double distance() const;
private:
    QCheckBox* fixedDistanceCheck_ = nullptr;
    QDoubleSpinBox* distanceSpin_ = nullptr;
};

// 13. ResizeDialog
class ResizeDialog : public QDialog {
    Q_OBJECT
public:
    explicit ResizeDialog(double scaleFactor = 1.0,
                          bool specifyCoordinates = false,
                          double anchorX = 0.0,
                          double anchorY = 0.0,
                          QWidget* parent = nullptr);
    [[nodiscard]] double scaleFactor() const;
    [[nodiscard]] bool specifyCoordinates() const;
    [[nodiscard]] double anchorX() const;
    [[nodiscard]] double anchorY() const;
private:
    QDoubleSpinBox* scaleSpin_ = nullptr;
    QCheckBox* specifyCoordsCheck_ = nullptr;
    QDoubleSpinBox* anchorXSpin_ = nullptr;
    QDoubleSpinBox* anchorYSpin_ = nullptr;
};

// 14. ConnectionPropertiesDialog
class ConnectionPropertiesDialog : public QDialog {
    Q_OBJECT
public:
    explicit ConnectionPropertiesDialog(
        const irrigation::core::CatalogSnapshot& catalog,
        const QStringList& layers = {QStringLiteral("PIPES")},
        double defaultMaxLength = 2.0,
        QWidget* parent = nullptr);
    [[nodiscard]] bool matchNearestPipe() const;
    [[nodiscard]] double maxLength() const;
    [[nodiscard]] irrigation::core::CatalogItemId pipeId() const;
    [[nodiscard]] QString layer() const;
    [[nodiscard]] double lineWidth() const;
    [[nodiscard]] bool computerSized() const;
private:
    void updateExplicitEnabled(bool matchNearest);
    QCheckBox* matchNearestCheck_ = nullptr;
    QDoubleSpinBox* maxLengthSpin_ = nullptr;
    QComboBox* pipeCombo_ = nullptr;
    QComboBox* layerCombo_ = nullptr;
    QDoubleSpinBox* lineWidthSpin_ = nullptr;
    QCheckBox* computerSizedCheck_ = nullptr;
};

// 15. UserAttributesDialog
class UserAttributesDialog : public QDialog {
    Q_OBJECT
public:
    explicit UserAttributesDialog(const QString& initialAttributes = {},
                                  QWidget* parent = nullptr);
    [[nodiscard]] QString attributes() const;
private:
    QPlainTextEdit* textEdit_ = nullptr;
};

// 16. HelpTopicsDialog (objectName="helpTopicsDialog")
class HelpTopicsDialog : public QDialog {
    Q_OBJECT
public:
    explicit HelpTopicsDialog(QWidget* parent = nullptr);
    [[nodiscard]] int searchMatchCount() const;
    void performSearch(const QString& query);
private slots:
    void onTopicSelected(int row);
    void onIndexItemActivated();
    void onSearchClicked();
    void onSearchResultSelected(int row);
private:
    struct HelpTopic {
        QString title;
        QString keywords;
        QString htmlBody;
    };
    void showTopic(int index);

    std::vector<HelpTopic> topics_;
    QTabWidget* tabWidget_ = nullptr;
    QListWidget* contentsList_ = nullptr;
    QLineEdit* indexFilterEdit_ = nullptr;
    QListWidget* indexList_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QPushButton* searchButton_ = nullptr;
    QListWidget* searchResultsList_ = nullptr;
    QTextBrowser* viewer_ = nullptr;
};

}  // namespace irrigation::ui
