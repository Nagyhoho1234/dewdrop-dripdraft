// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include <QDialog>
#include <QString>

#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project_service.hpp"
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

class GotoCoordsDialog : public QDialog {
    Q_OBJECT

public:
    explicit GotoCoordsDialog(const irrigation::core::UnitSettings& units,
                              bool userOriginEnabled = false,
                              const irrigation::core::Point2D& userOrigin = {},
                              QWidget* parent = nullptr);
    ~GotoCoordsDialog() override = default;

    [[nodiscard]] std::optional<irrigation::core::Point2D> targetPoint() const;

private slots:
    void onXTextEdited(const QString& text);
    void onAcceptClicked();

private:
    irrigation::core::UnitSettings units_;
    bool userOriginEnabled_ = false;
    irrigation::core::Point2D userOrigin_;
    QLineEdit* xEdit_ = nullptr;
    QLineEdit* yEdit_ = nullptr;
    QLineEdit* errorLabel_ = nullptr;
    std::optional<irrigation::core::Point2D> targetPoint_;
};

class SelectionFilterDialog : public QDialog {
    Q_OBJECT

public:
    explicit SelectionFilterDialog(const irrigation::core::Project& project,
                                   const irrigation::core::SelectionFilter& initialFilter,
                                   QWidget* parent = nullptr);
    ~SelectionFilterDialog() override = default;

    [[nodiscard]] irrigation::core::SelectionFilter filter() const;
    void setFilter(const irrigation::core::SelectionFilter& filter);

private slots:
    void onClearClicked();

private:
    QComboBox* layerCombo_ = nullptr;
    QComboBox* entityTypeCombo_ = nullptr;
    QComboBox* geomKindCombo_ = nullptr;
    QComboBox* groupCombo_ = nullptr;
};

class EntityPropertiesDialog : public QDialog {
    Q_OBJECT

public:
    explicit EntityPropertiesDialog(irrigation::core::IProjectService* projectService,
                                    irrigation::core::EntityId entityId,
                                    QWidget* parent = nullptr);
    ~EntityPropertiesDialog() override = default;

    [[nodiscard]] bool wasApplied() const;

private slots:
    void onColorButtonClicked();
    void onAcceptClicked();

private:
    void updateColorSwatch();

    irrigation::core::IProjectService* projectService_ = nullptr;
    std::unique_ptr<irrigation::core::IGeometryEditor> geometryEditor_;
    irrigation::core::EntityId entityId_ = irrigation::core::kInvalidEntityId;
    irrigation::core::UnitSettings units_;
    irrigation::core::EntityType entityType_ = irrigation::core::EntityType::GeometricPrimitive;
    bool isGeometric_ = false;
    bool isRectangle_ = false;
    // Values of every QDoubleSpinBox as built from the entity. On OK only controls whose
    // value differs from this are written back, so display rounding never leaks into
    // the model (e.g. 1.6 L/h shown as 0.03 L/min must not become 1.8 L/h).
    std::map<const QDoubleSpinBox*, double> initialSpinValues_;
    [[nodiscard]] bool spinChanged(const QDoubleSpinBox* sp) const;
    bool rectRotated_ = false;
    irrigation::core::Point2D rectOrigMin_{0.0, 0.0};
    double rectOrigWidthM_ = 0.0;
    double rectOrigHeightM_ = 0.0;
    bool isText_ = false;
    bool applied_ = false;

    QComboBox* layerCombo_ = nullptr;
    QLineEdit* userAttrsEdit_ = nullptr;
    QPushButton* attributesBtn_ = nullptr;
    std::string userAttrsFull_;
    bool userAttrsLineEdited_ = false;
    QPushButton* colorBtn_ = nullptr;
    irrigation::core::ColorRgba selectedColor_{0, 0, 0, 255};
    QDoubleSpinBox* lineWidthSpin_ = nullptr;
    QSpinBox* zOrderSpin_ = nullptr;

    // Generic type-specific controls (only those relevant to entityType_ are instantiated)
    QComboBox* catalogCombo_ = nullptr;
    QComboBox* secondaryCatalogCombo_ = nullptr;
    QComboBox* tertiaryCatalogCombo_ = nullptr;
    QComboBox* modeCombo_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QCheckBox* flagCheck1_ = nullptr;
    QCheckBox* flagCheck2_ = nullptr;
    QCheckBox* flagCheck3_ = nullptr;
    QCheckBox* flagCheck4_ = nullptr;
    QDoubleSpinBox* doubleSpin1_ = nullptr;
    QDoubleSpinBox* doubleSpin2_ = nullptr;
    QDoubleSpinBox* doubleSpin3_ = nullptr;
    QDoubleSpinBox* doubleSpin4_ = nullptr;
    QDoubleSpinBox* doubleSpin5_ = nullptr;
    QDoubleSpinBox* doubleSpin6_ = nullptr;
    QTableWidget* selectedFittingsTable_ = nullptr;

    // Rectangle fields
    QDoubleSpinBox* rectLowerLeftXSpin_ = nullptr;
    QDoubleSpinBox* rectLowerLeftYSpin_ = nullptr;
    QDoubleSpinBox* rectWidthSpin_ = nullptr;
    QDoubleSpinBox* rectHeightSpin_ = nullptr;

    // Text fields
    QLineEdit* textContentEdit_ = nullptr;
    QDoubleSpinBox* textHeightSpin_ = nullptr;
    QDoubleSpinBox* textRotationSpin_ = nullptr;
};

}  // namespace irrigation::ui
