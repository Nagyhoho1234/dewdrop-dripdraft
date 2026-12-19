// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "cad_dialogs.hpp"
#include "number_locale.hpp"
#include "hydraulic_dialogs.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <variant>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/network_layout.hpp"

namespace irrigation::ui {

namespace {

QColor toQColor(const irrigation::core::ColorRgba& c) {
    return QColor(c.r, c.g, c.b, c.a);
}

irrigation::core::ColorRgba toColorRgba(const QColor& c) {
    return irrigation::core::ColorRgba{
        static_cast<std::uint8_t>(c.red()),
        static_cast<std::uint8_t>(c.green()),
        static_cast<std::uint8_t>(c.blue()),
        static_cast<std::uint8_t>(c.alpha())
    };
}

QString entityTypeName(irrigation::core::EntityType t) {
    using irrigation::core::EntityType;
    switch (t) {
        case EntityType::WaterSupply: return QStringLiteral("Water Supply");
        case EntityType::Pipe: return QStringLiteral("Pipe");
        case EntityType::Tape: return QStringLiteral("Tape");
        case EntityType::ControlValve: return QStringLiteral("Control Valve");
        case EntityType::Outlet: return QStringLiteral("Outlet");
        case EntityType::Pump: return QStringLiteral("Pump");
        case EntityType::MiscHydraulic: return QStringLiteral("Misc Hydraulic");
        case EntityType::HydraulicJunction: return QStringLiteral("Hydraulic Junction");
        case EntityType::IrrigationArea: return QStringLiteral("Irrigation Area");
        case EntityType::Contour: return QStringLiteral("Contour");
        case EntityType::SpotHeight: return QStringLiteral("Spot Height");
        case EntityType::Wire: return QStringLiteral("Wire");
        case EntityType::Controller: return QStringLiteral("Controller");
        case EntityType::Light: return QStringLiteral("Light");
        case EntityType::MiscElectrical: return QStringLiteral("Misc Electrical");
        case EntityType::ElectricalJunction: return QStringLiteral("Electrical Junction");
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometric Primitive");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Unknown");
}

QString geomKindName(irrigation::core::GeometricPrimitiveKind k) {
    using irrigation::core::GeometricPrimitiveKind;
    switch (k) {
        case GeometricPrimitiveKind::Point: return QStringLiteral("Point");
        case GeometricPrimitiveKind::SingleLine: return QStringLiteral("Single Line");
        case GeometricPrimitiveKind::DoubleLine: return QStringLiteral("Double Line");
        case GeometricPrimitiveKind::Polyline: return QStringLiteral("Polyline");
        case GeometricPrimitiveKind::Rectangle: return QStringLiteral("Rectangle");
        case GeometricPrimitiveKind::Polygon: return QStringLiteral("Polygon");
        case GeometricPrimitiveKind::Circle: return QStringLiteral("Circle");
        case GeometricPrimitiveKind::Ellipse: return QStringLiteral("Ellipse");
        case GeometricPrimitiveKind::BezierCurve: return QStringLiteral("Bezier Curve");
        case GeometricPrimitiveKind::SplineCurve: return QStringLiteral("Spline Curve");
        case GeometricPrimitiveKind::Arc: return QStringLiteral("Arc");
        case GeometricPrimitiveKind::Hatch: return QStringLiteral("Hatch");
        case GeometricPrimitiveKind::Fill: return QStringLiteral("Fill");
        case GeometricPrimitiveKind::Text: return QStringLiteral("Text");
        case GeometricPrimitiveKind::Symbol: return QStringLiteral("Symbol");
        case GeometricPrimitiveKind::Dimension: return QStringLiteral("Dimension");
    }
    return QStringLiteral("Unknown");
}

}  // namespace

// ============================================================================
// GotoCoordsDialog
// ============================================================================

GotoCoordsDialog::GotoCoordsDialog(const irrigation::core::UnitSettings& units,
                                   bool userOriginEnabled,
                                   const irrigation::core::Point2D& userOrigin,
                                   QWidget* parent)
    : QDialog(parent),
      units_(units),
      userOriginEnabled_(userOriginEnabled),
      userOrigin_(userOrigin) {
    setObjectName(QStringLiteral("gotoCoordsDialog"));
    setWindowTitle(tr("Go to Coordinates"));
    resize(340, 170);

    const QString unitSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    xEdit_ = new QLineEdit(this);
    xEdit_->setObjectName(QStringLiteral("gotoXEdit"));
    xEdit_->setPlaceholderText(tr("X or paste \"X%1 Y\"").arg(listSeparator()));
    connect(xEdit_, &QLineEdit::textEdited, this, &GotoCoordsDialog::onXTextEdited);

    yEdit_ = new QLineEdit(this);
    yEdit_->setObjectName(QStringLiteral("gotoYEdit"));
    yEdit_->setPlaceholderText(tr("Y coordinate"));

    form->addRow(tr("X (%1):").arg(unitSym), xEdit_);
    form->addRow(tr("Y (%1):").arg(unitSym), yEdit_);

    errorLabel_ = new QLineEdit(this);
    errorLabel_->setReadOnly(true);
    errorLabel_->setFrame(false);
    errorLabel_->hide();

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &GotoCoordsDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    root->addLayout(form);
    root->addWidget(errorLabel_);
    root->addWidget(buttons);
}

std::optional<irrigation::core::Point2D> GotoCoordsDialog::targetPoint() const {
    return targetPoint_;
}

void GotoCoordsDialog::onXTextEdited(const QString& text) {
    if (!text.contains(QLatin1Char(',')) && !text.contains(QLatin1Char(';')) && !text.trimmed().contains(QLatin1Char(' ')) &&
        !text.contains(QLatin1Char('\t'))) {
        return;
    }
    const auto parsed = irrigation::core::parseCoordinatePair(
        text.toStdString(), units_, userOriginEnabled_, userOrigin_);
    if (!parsed.has_value()) {
        return;
    }
    const double dispX = irrigation::core::convertLength(
        parsed->x - (userOriginEnabled_ ? userOrigin_.x : 0.0),
        irrigation::core::LengthUnit::Meter,
        units_.distance);
    const double dispY = irrigation::core::convertLength(
        parsed->y - (userOriginEnabled_ ? userOrigin_.y : 0.0),
        irrigation::core::LengthUnit::Meter,
        units_.distance);
    QSignalBlocker bx(xEdit_);
    QSignalBlocker by(yEdit_);
    // Written back in the core display format (ASCII '-', display decimal
    // separator) so the text always re-parses; QLocale may emit U+2212 (sv, fi).
    const auto displayText = [](double v) {
        return QString::fromStdString(irrigation::core::localizeDecimalPoint(
            QString::number(v, 'g', 10).toStdString()));
    };
    xEdit_->setText(displayText(dispX));
    yEdit_->setText(displayText(dispY));
}

void GotoCoordsDialog::onAcceptClicked() {
    const QString xText = xEdit_->text().trimmed();
    const QString yText = yEdit_->text().trimmed();

    std::optional<irrigation::core::Point2D> parsed;
    if (yText.isEmpty()) {
        parsed = irrigation::core::parseCoordinatePair(
            xText.toStdString(), units_, userOriginEnabled_, userOrigin_);
    } else {
        const QString combined = QStringLiteral("%1%2 %3").arg(xText, QString(listSeparator()), yText);
        parsed = irrigation::core::parseCoordinatePair(
            combined.toStdString(), units_, userOriginEnabled_, userOrigin_);
    }

    if (!parsed.has_value()) {
        errorLabel_->setText(tr("Enter valid X%1 Y coordinates.").arg(listSeparator()));
        errorLabel_->show();
        return;
    }

    targetPoint_ = parsed;
    accept();
}

// ============================================================================
// SelectionFilterDialog
// ============================================================================

SelectionFilterDialog::SelectionFilterDialog(
    const irrigation::core::Project& project,
    const irrigation::core::SelectionFilter& initialFilter,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("selectionFilterDialog"));
    setWindowTitle(tr("Selection Filter"));
    resize(380, 220);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    layerCombo_ = new QComboBox(this);
    layerCombo_->addItem(tr("(Any Layer)"), QString());
    for (const auto& l : project.layers) {
        const QString name = QString::fromStdString(l.name);
        layerCombo_->addItem(name, name);
    }

    entityTypeCombo_ = new QComboBox(this);
    entityTypeCombo_->addItem(tr("(Any Entity Type)"), -1);
    const std::vector<irrigation::core::EntityType> allTypes = {
        irrigation::core::EntityType::WaterSupply,
        irrigation::core::EntityType::Pipe,
        irrigation::core::EntityType::Tape,
        irrigation::core::EntityType::ControlValve,
        irrigation::core::EntityType::Outlet,
        irrigation::core::EntityType::Pump,
        irrigation::core::EntityType::MiscHydraulic,
        irrigation::core::EntityType::HydraulicJunction,
        irrigation::core::EntityType::IrrigationArea,
        irrigation::core::EntityType::Contour,
        irrigation::core::EntityType::SpotHeight,
        irrigation::core::EntityType::Wire,
        irrigation::core::EntityType::Controller,
        irrigation::core::EntityType::Light,
        irrigation::core::EntityType::MiscElectrical,
        irrigation::core::EntityType::ElectricalJunction,
        irrigation::core::EntityType::GeometricPrimitive,
        irrigation::core::EntityType::RasterImage
    };
    for (const auto t : allTypes) {
        entityTypeCombo_->addItem(entityTypeName(t), static_cast<int>(t));
    }

    geomKindCombo_ = new QComboBox(this);
    geomKindCombo_->addItem(tr("(Any Geometry Kind)"), -1);
    const std::vector<irrigation::core::GeometricPrimitiveKind> allKinds = {
        irrigation::core::GeometricPrimitiveKind::Point,
        irrigation::core::GeometricPrimitiveKind::SingleLine,
        irrigation::core::GeometricPrimitiveKind::DoubleLine,
        irrigation::core::GeometricPrimitiveKind::Polyline,
        irrigation::core::GeometricPrimitiveKind::Rectangle,
        irrigation::core::GeometricPrimitiveKind::Polygon,
        irrigation::core::GeometricPrimitiveKind::Circle,
        irrigation::core::GeometricPrimitiveKind::Ellipse,
        irrigation::core::GeometricPrimitiveKind::BezierCurve,
        irrigation::core::GeometricPrimitiveKind::SplineCurve,
        irrigation::core::GeometricPrimitiveKind::Arc,
        irrigation::core::GeometricPrimitiveKind::Hatch,
        irrigation::core::GeometricPrimitiveKind::Fill,
        irrigation::core::GeometricPrimitiveKind::Text,
        irrigation::core::GeometricPrimitiveKind::Symbol,
        irrigation::core::GeometricPrimitiveKind::Dimension
    };
    for (const auto k : allKinds) {
        geomKindCombo_->addItem(geomKindName(k), static_cast<int>(k));
    }

    groupCombo_ = new QComboBox(this);
    groupCombo_->addItem(tr("(Any Group)"), -1);
    groupCombo_->addItem(tr("Drawing"), static_cast<int>(irrigation::core::EntityGroupFilter::Drawing));
    groupCombo_->addItem(tr("Hydraulic"), static_cast<int>(irrigation::core::EntityGroupFilter::Hydraulic));
    groupCombo_->addItem(tr("Electrical"), static_cast<int>(irrigation::core::EntityGroupFilter::Electrical));

    form->addRow(tr("Layer:"), layerCombo_);
    form->addRow(tr("Entity Type:"), entityTypeCombo_);
    form->addRow(tr("Geometric Kind:"), geomKindCombo_);
    form->addRow(tr("Group:"), groupCombo_);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* clearBtn = buttons->addButton(tr("Clear"), QDialogButtonBox::ResetRole);
    connect(clearBtn, &QPushButton::clicked, this, &SelectionFilterDialog::onClearClicked);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    root->addLayout(form);
    root->addWidget(buttons);

    setFilter(initialFilter);
}

void SelectionFilterDialog::setFilter(const irrigation::core::SelectionFilter& filter) {
    if (filter.layerName.has_value()) {
        const int idx = layerCombo_->findData(QString::fromStdString(*filter.layerName));
        layerCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        layerCombo_->setCurrentIndex(0);
    }

    if (filter.entityType.has_value()) {
        const int idx = entityTypeCombo_->findData(static_cast<int>(*filter.entityType));
        entityTypeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        entityTypeCombo_->setCurrentIndex(0);
    }

    if (filter.geometricKind.has_value()) {
        const int idx = geomKindCombo_->findData(static_cast<int>(*filter.geometricKind));
        geomKindCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        geomKindCombo_->setCurrentIndex(0);
    }

    if (filter.group.has_value()) {
        const int idx = groupCombo_->findData(static_cast<int>(*filter.group));
        groupCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        groupCombo_->setCurrentIndex(0);
    }
}

irrigation::core::SelectionFilter SelectionFilterDialog::filter() const {
    irrigation::core::SelectionFilter f;
    const QString layer = layerCombo_->currentData().toString();
    if (!layer.isEmpty()) {
        f.layerName = layer.toStdString();
    }
    const int et = entityTypeCombo_->currentData().toInt();
    if (et >= 0) {
        f.entityType = static_cast<irrigation::core::EntityType>(et);
    }
    const int gk = geomKindCombo_->currentData().toInt();
    if (gk >= 0) {
        f.geometricKind = static_cast<irrigation::core::GeometricPrimitiveKind>(gk);
    }
    const int grp = groupCombo_->currentData().toInt();
    if (grp >= 0) {
        f.group = static_cast<irrigation::core::EntityGroupFilter>(grp);
    }
    return f;
}

void SelectionFilterDialog::onClearClicked() {
    layerCombo_->setCurrentIndex(0);
    entityTypeCombo_->setCurrentIndex(0);
    geomKindCombo_->setCurrentIndex(0);
    groupCombo_->setCurrentIndex(0);
}

// ============================================================================
// EntityPropertiesDialog
// ============================================================================

EntityPropertiesDialog::EntityPropertiesDialog(
    irrigation::core::IProjectService* projectService,
    irrigation::core::EntityId entityId,
    QWidget* parent)
    : QDialog(parent),
      projectService_(projectService),
      geometryEditor_(irrigation::core::createGeometryEditor()),
      entityId_(entityId) {
    setObjectName(QStringLiteral("entityPropertiesDialog"));
    setWindowTitle(tr("Entity Properties"));
    resize(480, 440);

    auto* root = new QVBoxLayout(this);

    const auto* projPtr = projectService_ ? &projectService_->currentProject() : nullptr;
    const auto* ent = projPtr ? projPtr->findEntity(entityId_) : nullptr;
    if (!ent || !projPtr) {
        root->addWidget(new QLabel(tr("Entity not found."), this));
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        root->addWidget(buttons);
        return;
    }

    units_ = projPtr->units;
    const auto& cat = projPtr->catalog;
    entityType_ = irrigation::core::getEntityType(*ent);
    const auto& base = irrigation::core::getEntityBase(*ent);

    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    const QString pSym = QString::fromStdString(
        irrigation::core::pressureUnitSymbol(units_.pressure));
    const QString fSym = QString::fromStdString(
        irrigation::core::flowUnitSymbol(units_.flow));
    const QString prSym = (units_.precipitation == irrigation::core::PrecipitationUnit::InchesPerHour)
                              ? QStringLiteral("in/h")
                              : QStringLiteral("mm/h");

    auto toDistDisp = [this](double m) {
        return irrigation::core::convertLength(m, irrigation::core::LengthUnit::Meter, units_.distance);
    };
    auto toPressDisp = [this](double m) {
        return irrigation::core::convertPressure(m, irrigation::core::PressureUnit::MeterHead, units_.pressure);
    };
    auto toFlowDispLs = [this](double ls) {
        return irrigation::core::convertFlow(ls, irrigation::core::FlowUnit::LitersPerSecond, units_.flow);
    };
    auto toFlowDispLh = [this](double lh) {
        return irrigation::core::convertFlow(lh, irrigation::core::FlowUnit::LitersPerHour, units_.flow);
    };
    auto toPrecipDisp = [this](double mmh) {
        return irrigation::core::convertPrecipitation(
            mmh, irrigation::core::PrecipitationUnit::MillimetersPerHour, units_.precipitation);
    };

    auto makeSpin = [](double minVal, double maxVal, double val, int dec, const QString& suffix,
                       const QString& objName, QWidget* p) {
        auto* s = new QDoubleSpinBox(p);
        s->setObjectName(objName);
        s->setRange(minVal, maxVal);
        s->setDecimals(dec);
        if (!suffix.isEmpty()) {
            s->setSuffix(QStringLiteral(" %1").arg(suffix));
        }
        s->setValue(val);
        return s;
    };

    auto fillCatalog = [](QComboBox* combo, const auto& items, const std::string& selectedId,
                          bool includeNone = true) {
        if (includeNone) {
            combo->addItem(QObject::tr("(None)"), QString());
        }
        for (const auto& item : items) {
            const QString desc = QString::fromStdString(item.base.description);
            const QString id = QString::fromStdString(item.base.id);
            const QString label = desc.isEmpty() ? id : QStringLiteral("%1 (%2)").arg(desc, id);
            combo->addItem(label, id);
        }
        const int idx = combo->findData(QString::fromStdString(selectedId));
        if (idx >= 0) {
            combo->setCurrentIndex(idx);
        }
    };

    auto addSelectedFittingsSection =
        [&](const std::vector<irrigation::core::SelectedFittingRecord>& fittings) {
            auto* fitBox = new QGroupBox(tr("Selected Fittings (Read-Only)"), this);
            auto* fitLayout = new QVBoxLayout(fitBox);
            selectedFittingsTable_ = new QTableWidget(fitBox);
            selectedFittingsTable_->setObjectName(QStringLiteral("entitySelectedFittingsTable"));
            selectedFittingsTable_->setColumnCount(3);
            selectedFittingsTable_->setHorizontalHeaderLabels({tr("Item ID"), tr("Qty"), tr("Note")});
            selectedFittingsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
            selectedFittingsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
            selectedFittingsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
            selectedFittingsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
            selectedFittingsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
            selectedFittingsTable_->setMaximumHeight(130);
            selectedFittingsTable_->setRowCount(static_cast<int>(fittings.size()));
            for (std::size_t i = 0; i < fittings.size(); ++i) {
                const int row = static_cast<int>(i);
                selectedFittingsTable_->setItem(
                    row, 0, new QTableWidgetItem(QString::fromStdString(fittings[i].itemId)));
                selectedFittingsTable_->setItem(
                    row, 1, new QTableWidgetItem(QString::number(fittings[i].quantity)));
                selectedFittingsTable_->setItem(
                    row, 2, new QTableWidgetItem(QString::fromStdString(fittings[i].note)));
            }
            fitLayout->addWidget(selectedFittingsTable_);
            auto* showFitBtn = new QPushButton(tr("Show Fittings"), fitBox);
            showFitBtn->setObjectName(QStringLiteral("entityShowFittingsButton"));
            const QString typeLbl = entityTypeName(entityType_);
            connect(showFitBtn, &QPushButton::clicked, this, [this, fittings, typeLbl]() {
                const auto* catPtr = projectService_
                                         ? &projectService_->currentProject().catalog
                                         : nullptr;
                showFittingsDialog(fittings, catPtr, typeLbl, this);
            });
            fitLayout->addWidget(showFitBtn, 0, Qt::AlignRight);
            root->addWidget(fitBox);
        };

    auto* metaForm = new QFormLayout();
    metaForm->addRow(tr("Entity UID:"), new QLabel(QString::number(static_cast<qulonglong>(entityId_)), this));
    metaForm->addRow(tr("Type:"), new QLabel(entityTypeName(entityType_), this));

    layerCombo_ = new QComboBox(this);
    layerCombo_->setObjectName(QStringLiteral("entityLayerCombo"));
    for (const auto& l : projPtr->layers) {
        const QString name = QString::fromStdString(l.name);
        layerCombo_->addItem(name, name);
    }
    const int layerIdx = layerCombo_->findData(QString::fromStdString(base.layer));
    if (layerIdx >= 0) {
        layerCombo_->setCurrentIndex(layerIdx);
    }
    metaForm->addRow(tr("Layer:"), layerCombo_);

    userAttrsFull_ = base.userAttributes;
    userAttrsLineEdited_ = false;
    auto* attrsRow = new QHBoxLayout();
    userAttrsEdit_ = new QLineEdit(QString::fromStdString(base.userAttributes), this);
    userAttrsEdit_->setObjectName(QStringLiteral("entityUserAttrsEdit"));
    connect(userAttrsEdit_, &QLineEdit::textEdited, this, [this](const QString& text) {
        userAttrsFull_ = text.toStdString();
        userAttrsLineEdited_ = true;
    });
    attributesBtn_ = new QPushButton(tr("Attributes"), this);
    attributesBtn_->setObjectName(QStringLiteral("entityAttributesButton"));
    connect(attributesBtn_, &QPushButton::clicked, this, [this]() {
        if (editUserAttributesDialog(userAttrsFull_, entityTypeName(entityType_), this)) {
            QSignalBlocker b(userAttrsEdit_);
            userAttrsEdit_->setText(QString::fromStdString(userAttrsFull_));
            userAttrsLineEdited_ = false;
        }
    });
    attrsRow->addWidget(userAttrsEdit_, 1);
    attrsRow->addWidget(attributesBtn_);
    metaForm->addRow(tr("User Attributes:"), attrsRow);

    root->addLayout(metaForm);

    if (const auto* ws = std::get_if<irrigation::core::WaterSupplyEntity>(ent)) {
        auto* box = new QGroupBox(tr("Water Supply Properties"), this);
        auto* form = new QFormLayout(box);
        nameEdit_ = new QLineEdit(QString::fromStdString(ws->name), box);
        nameEdit_->setObjectName(QStringLiteral("entityWsNameEdit"));
        doubleSpin1_ = makeSpin(0.0, 1e6, toPressDisp(ws->headM), 2, pSym, QStringLiteral("entityWsHeadSpin"), box);
        doubleSpin2_ = makeSpin(0.0, 1e6, toPressDisp(ws->staticHeadM), 2, pSym, QStringLiteral("entityWsStaticHeadSpin"), box);
        doubleSpin3_ = makeSpin(0.0, 1e7, toFlowDispLs(ws->maxFlowLs), 2, fSym, QStringLiteral("entityWsMaxFlowSpin"), box);
        doubleSpin4_ = makeSpin(-360.0, 360.0, ws->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Name:"), nameEdit_);
        form->addRow(tr("Dynamic Head:"), doubleSpin1_);
        form->addRow(tr("Static Head:"), doubleSpin2_);
        form->addRow(tr("Max Flow:"), doubleSpin3_);
        form->addRow(tr("Orientation:"), doubleSpin4_);
        root->addWidget(box);
    } else if (const auto* pipe = std::get_if<irrigation::core::PipeEntity>(ent)) {
        auto* box = new QGroupBox(tr("Pipe Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityPipeCatalogCombo"));
        catalogCombo_->addItem(tr("Computer Selected"), QString());
        fillCatalog(catalogCombo_, cat.pipes, pipe->catalogPipeId, false);
        if (!pipe->catalogPipeId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Pipes,
                pipe->catalogPipeId);
        }
        flagCheck1_ = new QCheckBox(tr("Computer sized"), box);
        flagCheck1_->setChecked(pipe->computerSized);
        flagCheck2_ = new QCheckBox(tr("Permanent junctions"), box);
        flagCheck2_->setChecked(pipe->permanentJunctions);
        lineWidthSpin_ = makeSpin(0.1, 20.0, pipe->lineWidth, 2, QString(), QStringLiteral("entityPipeLineWidthSpin"), box);
        form->addRow(tr("Catalog Pipe:"), catalogCombo_);
        form->addRow(QString(), flagCheck1_);
        form->addRow(QString(), flagCheck2_);
        form->addRow(tr("Line Width:"), lineWidthSpin_);
        if (pipe->hydraulicResult.has_value()) {
            const auto& hr = *pipe->hydraulicResult;
            auto* resLbl = new QLabel(
                QStringLiteral("Q=%1 %2, V=%3 m/s, HL=%4 %5")
                    .arg(formatNumber(toFlowDispLs(hr.flowLs), 2))
                    .arg(fSym)
                    .arg(formatNumber(hr.velocityMs, 2))
                    .arg(formatNumber(toPressDisp(hr.headlossM), 2))
                    .arg(pSym),
                box);
            resLbl->setWordWrap(true);
            form->addRow(tr("Hydraulic Result:"), resLbl);
        }
        root->addWidget(box);
    } else if (const auto* tape = std::get_if<irrigation::core::TapeEntity>(ent)) {
        auto* box = new QGroupBox(tr("Tape Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityTapeCatalogCombo"));
        fillCatalog(catalogCombo_, cat.tapes, tape->catalogTapeId, true);
        if (!tape->catalogTapeId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Tapes,
                tape->catalogTapeId);
        }
        doubleSpin1_ = makeSpin(0.0, 1e6, toPressDisp(tape->inletPressureM), 2, pSym, QStringLiteral("entityTapeInletPressureSpin"), box);
        flagCheck1_ = new QCheckBox(tr("Regulated (inlet PRV)"), box);
        flagCheck1_->setChecked(tape->regulated);
        doubleSpin2_ = makeSpin(0.0, 1e6, toPressDisp(tape->submainMinPressureM), 2, pSym, QStringLiteral("entityTapeSubmainMinSpin"), box);
        doubleSpin2_->setEnabled(tape->regulated);
        connect(flagCheck1_, &QCheckBox::toggled, doubleSpin2_, &QWidget::setEnabled);
        flagCheck2_ = new QCheckBox(tr("Use iteration method"), box);
        flagCheck2_->setChecked(tape->useIterationMethod);
        form->addRow(tr("Catalog Tape:"), catalogCombo_);
        form->addRow(tr("Inlet Pressure:"), doubleSpin1_);
        form->addRow(QString(), flagCheck1_);
        form->addRow(tr("Submain Min Pressure:"), doubleSpin2_);
        form->addRow(QString(), flagCheck2_);
        root->addWidget(box);
        addSelectedFittingsSection(tape->selectedFittings);
    } else if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(ent)) {
        auto* box = new QGroupBox(tr("Control Valve Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityValveCatalogCombo"));
        fillCatalog(catalogCombo_, cat.valves, cv->catalogValveId, true);
        if (!cv->catalogValveId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Valves,
                cv->catalogValveId);
        }
        nameEdit_ = new QLineEdit(QString::fromStdString(cv->zoneName), box);
        nameEdit_->setObjectName(QStringLiteral("entityValveZoneNameEdit"));
        modeCombo_ = new QComboBox(box);
        modeCombo_->addItem(tr("Zone (Z)"), static_cast<int>(irrigation::core::ZonePipeType::Z));
        modeCombo_->addItem(tr("Lateral (L)"), static_cast<int>(irrigation::core::ZonePipeType::L));
        const int ptIdx = modeCombo_->findData(static_cast<int>(cv->downstreamPipeType));
        if (ptIdx >= 0) modeCombo_->setCurrentIndex(ptIdx);
        doubleSpin1_ = makeSpin(-360.0, 360.0, cv->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Valve:"), catalogCombo_);
        form->addRow(tr("Zone Name:"), nameEdit_);
        form->addRow(tr("Downstream Pipe Type:"), modeCombo_);
        form->addRow(tr("Orientation:"), doubleSpin1_);
        root->addWidget(box);
        addSelectedFittingsSection(cv->selectedFittings);
    } else if (const auto* out = std::get_if<irrigation::core::OutletEntity>(ent)) {
        auto* box = new QGroupBox(tr("Outlet Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityOutletCatalogCombo"));
        fillCatalog(catalogCombo_, cat.outlets, out->catalogOutletId, true);
        if (!out->catalogOutletId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Outlets,
                out->catalogOutletId);
        }
        secondaryCatalogCombo_ = new QComboBox(box);
        secondaryCatalogCombo_->setObjectName(QStringLiteral("entityOutletNozzleCombo"));
        fillCatalog(secondaryCatalogCombo_, cat.nozzles, out->linkedNozzleId, true);
        if (!out->linkedNozzleId.empty()) {
            applyCatalogComboStatusColoring(
                secondaryCatalogCombo_, cat, irrigation::core::CatalogGroup::Nozzles,
                out->linkedNozzleId);
        }
        tertiaryCatalogCombo_ = new QComboBox(box);
        tertiaryCatalogCombo_->setObjectName(QStringLiteral("entityOutletRiserCombo"));
        fillCatalog(tertiaryCatalogCombo_, cat.outletConnectors, out->riserId, true);
        if (!out->riserId.empty()) {
            applyCatalogComboStatusColoring(
                tertiaryCatalogCombo_, cat, irrigation::core::CatalogGroup::OutletConnectors,
                out->riserId);
        }
        doubleSpin1_ = makeSpin(0.0, 1e6, toPressDisp(out->targetPressureM), 2, pSym, QStringLiteral("entityOutletPressureSpin"), box);
        doubleSpin2_ = makeSpin(0.0, 1e7, toFlowDispLh(out->flowLh), 5, fSym, QStringLiteral("entityOutletFlowSpin"), box);
        doubleSpin3_ = makeSpin(1.0, 360.0, out->arcDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOutletArcSpin"), box);
        doubleSpin4_ = makeSpin(-360.0, 360.0, out->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        auto* roRadius = new QLineEdit(QStringLiteral("%1 %2").arg(formatNumber(toDistDisp(out->radiusM), 2)).arg(dSym), box);
        roRadius->setReadOnly(true);
        auto* roInt = new QLineEdit(QStringLiteral("%1 %2").arg(formatNumber(toPrecipDisp(out->intensityMmh), 2)).arg(prSym), box);
        roInt->setReadOnly(true);
        form->addRow(tr("Catalog Outlet:"), catalogCombo_);
        form->addRow(tr("Nozzle:"), secondaryCatalogCombo_);
        form->addRow(tr("Riser:"), tertiaryCatalogCombo_);
        form->addRow(tr("Target Pressure:"), doubleSpin1_);
        form->addRow(tr("Flow:"), doubleSpin2_);
        form->addRow(tr("Arc:"), doubleSpin3_);
        form->addRow(tr("Radius (Read-Only):"), roRadius);
        form->addRow(tr("Intensity (Read-Only):"), roInt);
        form->addRow(tr("Orientation:"), doubleSpin4_);
        root->addWidget(box);
        addSelectedFittingsSection(out->selectedFittings);
    } else if (const auto* pump = std::get_if<irrigation::core::PumpEntity>(ent)) {
        auto* box = new QGroupBox(tr("Pump Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityPumpCatalogCombo"));
        fillCatalog(catalogCombo_, cat.pumps, pump->catalogPumpId, true);
        if (!pump->catalogPumpId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Pumps,
                pump->catalogPumpId);
        }
        doubleSpin1_ = makeSpin(-360.0, 360.0, pump->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Pump:"), catalogCombo_);
        form->addRow(tr("Orientation:"), doubleSpin1_);
        root->addWidget(box);
        addSelectedFittingsSection(pump->selectedFittings);
    } else if (const auto* mh = std::get_if<irrigation::core::MiscHydraulicEntity>(ent)) {
        auto* box = new QGroupBox(tr("Misc. Hydraulic Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityMiscHydCatalogCombo"));
        fillCatalog(catalogCombo_, cat.otherHydraulics, mh->catalogItemId, true);
        if (!mh->catalogItemId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::OtherHydraulics,
                mh->catalogItemId);
        }
        flagCheck1_ = new QCheckBox(tr("PRV target downstream pressure"), box);
        flagCheck1_->setObjectName(QStringLiteral("entityMiscHydPrvCheck"));
        flagCheck1_->setChecked(mh->targetDownstreamPressureM.has_value());
        doubleSpin1_ = makeSpin(0.0, 1e6, toPressDisp(mh->targetDownstreamPressureM.value_or(20.0)), 2, pSym, QStringLiteral("entityMiscHydPrvSpin"), box);
        doubleSpin1_->setEnabled(mh->targetDownstreamPressureM.has_value());
        connect(flagCheck1_, &QCheckBox::toggled, doubleSpin1_, &QWidget::setEnabled);
        doubleSpin2_ = makeSpin(-360.0, 360.0, mh->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Item:"), catalogCombo_);
        form->addRow(QString(), flagCheck1_);
        form->addRow(tr("Target Pressure:"), doubleSpin1_);
        form->addRow(tr("Orientation:"), doubleSpin2_);
        root->addWidget(box);
        addSelectedFittingsSection(mh->selectedFittings);
    } else if (const auto* hj = std::get_if<irrigation::core::HydraulicJunctionEntity>(ent)) {
        auto* box = new QGroupBox(tr("Hydraulic Junction Properties"), this);
        auto* form = new QFormLayout(box);
        // D-R2-1: checked = hand-entered elevation (always respected); unchecked =
        // automatic (terrain-sampled or 0 on each design run).
        const bool userElevation = irrigation::core::hasUserJunctionElevation(*hj);
        flagCheck1_ = new QCheckBox(tr("Override elevation"), box);
        flagCheck1_->setObjectName(QStringLiteral("entityHjElevationOverrideCheck"));
        flagCheck1_->setToolTip(tr("Unchecked: the elevation is taken from the terrain "
                                   "(or 0 without terrain) on every design run."));
        flagCheck1_->setChecked(userElevation);
        // Automatic: show the resolved value (terrain or 0), never the run cache.
        const auto hjInfo = irrigation::core::createNetworkLayoutEngine()->computeObjectInfo(
            *projPtr, {entityId_});
        doubleSpin1_ = makeSpin(-1e5, 1e5, toDistDisp(hjInfo.elevationM.value_or(0.0)), 3, dSym, QStringLiteral("entityHjElevationSpin"), box);
        doubleSpin1_->setEnabled(userElevation);
        connect(flagCheck1_, &QCheckBox::toggled, doubleSpin1_, &QWidget::setEnabled);
        flagCheck2_ = new QCheckBox(tr("Permanent junction"), box);
        flagCheck2_->setChecked(hj->permanent);
        doubleSpin2_ = makeSpin(-360.0, 360.0, hj->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(QString(), flagCheck1_);
        form->addRow(tr("Elevation:"), doubleSpin1_);
        form->addRow(QString(), flagCheck2_);
        form->addRow(tr("Orientation:"), doubleSpin2_);
        root->addWidget(box);
        addSelectedFittingsSection(hj->selectedFittings);
    } else if (const auto* area = std::get_if<irrigation::core::IrrigationAreaEntity>(ent)) {
        auto* box = new QGroupBox(tr("Irrigation Area Properties"), this);
        auto* form = new QFormLayout(box);
        nameEdit_ = new QLineEdit(QString::fromStdString(area->name), box);
        nameEdit_->setObjectName(QStringLiteral("entityAreaNameEdit"));
        doubleSpin1_ = makeSpin(0.0, 1e5, toPrecipDisp(area->maxIntensityMmh), 2, prSym, QStringLiteral("entityAreaMaxIntSpin"), box);
        modeCombo_ = new QComboBox(box);
        modeCombo_->addItem(tr("Depth"), static_cast<int>(irrigation::core::WaterRequirementMode::Depth));
        modeCombo_->addItem(tr("Volume"), static_cast<int>(irrigation::core::WaterRequirementMode::Volume));
        modeCombo_->setCurrentIndex(modeCombo_->findData(static_cast<int>(area->requirementMode)));
        doubleSpin2_ = makeSpin(0.0, 1e9, area->requiredWaterValue, 3, QString(), QStringLiteral("entityAreaReqWaterSpin"), box);
        flagCheck1_ = new QCheckBox(tr("Set arc orientation using area"), box);
        flagCheck1_->setChecked(area->setArcOrientationUsingArea);
        lineWidthSpin_ = makeSpin(0.1, 20.0, area->lineWidth, 2, QString(), QStringLiteral("entityAreaLineWidthSpin"), box);
        form->addRow(tr("Name:"), nameEdit_);
        form->addRow(tr("Max Intensity:"), doubleSpin1_);
        form->addRow(tr("Requirement Mode:"), modeCombo_);
        form->addRow(tr("Required Water Value (SI):"), doubleSpin2_);
        form->addRow(QString(), flagCheck1_);
        form->addRow(tr("Line Width:"), lineWidthSpin_);
        root->addWidget(box);
    } else if (const auto* contour = std::get_if<irrigation::core::ContourEntity>(ent)) {
        auto* box = new QGroupBox(tr("Contour Properties"), this);
        auto* form = new QFormLayout(box);
        doubleSpin1_ = makeSpin(-1e5, 1e5, toDistDisp(contour->heightM), 3, dSym, QStringLiteral("entityContourHeightSpin"), box);
        form->addRow(tr("Height:"), doubleSpin1_);
        form->addRow(tr("Vertices:"), new QLabel(QString::number(static_cast<qulonglong>(contour->vertices.size())), box));
        root->addWidget(box);
    } else if (const auto* spot = std::get_if<irrigation::core::SpotHeightEntity>(ent)) {
        auto* box = new QGroupBox(tr("Spot Height Properties"), this);
        auto* form = new QFormLayout(box);
        doubleSpin1_ = makeSpin(-1e7, 1e7, toDistDisp(spot->position.x), 3, dSym, QStringLiteral("entitySpotXSpin"), box);
        doubleSpin2_ = makeSpin(-1e7, 1e7, toDistDisp(spot->position.y), 3, dSym, QStringLiteral("entitySpotYSpin"), box);
        doubleSpin3_ = makeSpin(-1e5, 1e5, toDistDisp(spot->heightM), 3, dSym, QStringLiteral("entitySpotHeightSpin"), box);
        form->addRow(tr("X:"), doubleSpin1_);
        form->addRow(tr("Y:"), doubleSpin2_);
        form->addRow(tr("Height:"), doubleSpin3_);
        root->addWidget(box);
    } else if (const auto* wire = std::get_if<irrigation::core::WireEntity>(ent)) {
        auto* box = new QGroupBox(tr("Wire Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityWireCatalogCombo"));
        fillCatalog(catalogCombo_, cat.wires, wire->catalogWireId, true);
        if (!wire->catalogWireId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Wires,
                wire->catalogWireId);
        }
        form->addRow(tr("Catalog Wire:"), catalogCombo_);
        form->addRow(tr("Start Node UID:"), new QLabel(QString::number(static_cast<qulonglong>(wire->startNodeId)), box));
        form->addRow(tr("End Node UID:"), new QLabel(QString::number(static_cast<qulonglong>(wire->endNodeId)), box));
        root->addWidget(box);
    } else if (const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(ent)) {
        auto* box = new QGroupBox(tr("Controller Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityControllerCatalogCombo"));
        fillCatalog(catalogCombo_, cat.controllers, ctrl->catalogControllerId, true);
        if (!ctrl->catalogControllerId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Controllers,
                ctrl->catalogControllerId);
        }
        nameEdit_ = new QLineEdit(QString::fromStdString(ctrl->name), box);
        nameEdit_->setObjectName(QStringLiteral("entityControllerNameEdit"));
        doubleSpin1_ = makeSpin(-360.0, 360.0, ctrl->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Controller:"), catalogCombo_);
        form->addRow(tr("Name:"), nameEdit_);
        form->addRow(tr("Orientation:"), doubleSpin1_);
        root->addWidget(box);
    } else if (const auto* light = std::get_if<irrigation::core::LightEntity>(ent)) {
        auto* box = new QGroupBox(tr("Light Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityLightCatalogCombo"));
        fillCatalog(catalogCombo_, cat.lights, light->catalogLightId, true);
        if (!light->catalogLightId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::Lights,
                light->catalogLightId);
        }
        doubleSpin1_ = makeSpin(-360.0, 360.0, light->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Light:"), catalogCombo_);
        form->addRow(tr("Orientation:"), doubleSpin1_);
        root->addWidget(box);
    } else if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(ent)) {
        auto* box = new QGroupBox(tr("Misc. Electrical Properties"), this);
        auto* form = new QFormLayout(box);
        catalogCombo_ = new QComboBox(box);
        catalogCombo_->setObjectName(QStringLiteral("entityMiscElecCatalogCombo"));
        fillCatalog(catalogCombo_, cat.otherElectrics, me->catalogItemId, true);
        if (!me->catalogItemId.empty()) {
            applyCatalogComboStatusColoring(
                catalogCombo_, cat, irrigation::core::CatalogGroup::OtherElectrics,
                me->catalogItemId);
        }
        doubleSpin1_ = makeSpin(-360.0, 360.0, me->orientationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityOrientationSpin"), box);
        form->addRow(tr("Catalog Item:"), catalogCombo_);
        form->addRow(tr("Orientation:"), doubleSpin1_);
        root->addWidget(box);
    } else if (const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(ent)) {
        auto* box = new QGroupBox(tr("Electrical Junction Properties"), this);
        auto* form = new QFormLayout(box);
        flagCheck1_ = new QCheckBox(tr("Permanent junction"), box);
        flagCheck1_->setChecked(ej->permanent);
        form->addRow(QString(), flagCheck1_);
        root->addWidget(box);
    } else if (const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(ent)) {
        auto* box = new QGroupBox(tr("Raster Image Properties"), this);
        auto* form = new QFormLayout(box);
        auto* pathLbl = new QLabel(QString::fromStdString(raster->filePath), box);
        pathLbl->setWordWrap(true);
        doubleSpin1_ = makeSpin(-1e7, 1e7, toDistDisp(raster->origin.x), 3, dSym, QStringLiteral("entityRasterOriginXSpin"), box);
        doubleSpin2_ = makeSpin(-1e7, 1e7, toDistDisp(raster->origin.y), 3, dSym, QStringLiteral("entityRasterOriginYSpin"), box);
        doubleSpin3_ = makeSpin(0.001, 1e7, toDistDisp(raster->widthM), 3, dSym, QStringLiteral("entityRasterWidthSpin"), box);
        doubleSpin4_ = makeSpin(0.001, 1e7, toDistDisp(raster->heightM), 3, dSym, QStringLiteral("entityRasterHeightSpin"), box);
        doubleSpin5_ = makeSpin(-360.0, 360.0, raster->rotationDeg, 1, QStringLiteral("\u00B0"), QStringLiteral("entityRasterRotationSpin"), box);
        flagCheck1_ = new QCheckBox(tr("Flip horizontal"), box);
        flagCheck1_->setChecked(raster->flipHorizontal);
        flagCheck2_ = new QCheckBox(tr("Flip vertical"), box);
        flagCheck2_->setChecked(raster->flipVertical);
        flagCheck3_ = new QCheckBox(tr("Show border"), box);
        flagCheck3_->setChecked(raster->showBorder);
        flagCheck4_ = new QCheckBox(tr("Show image"), box);
        flagCheck4_->setChecked(raster->showImage);
        form->addRow(tr("File Path:"), pathLbl);
        form->addRow(tr("Origin X:"), doubleSpin1_);
        form->addRow(tr("Origin Y:"), doubleSpin2_);
        form->addRow(tr("Width:"), doubleSpin3_);
        form->addRow(tr("Height:"), doubleSpin4_);
        form->addRow(tr("Rotation:"), doubleSpin5_);
        form->addRow(QString(), flagCheck1_);
        form->addRow(QString(), flagCheck2_);
        form->addRow(QString(), flagCheck3_);
        form->addRow(QString(), flagCheck4_);
        root->addWidget(box);
    } else if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent)) {
        isGeometric_ = true;
        auto* geomForm = new QFormLayout();
        geomForm->addRow(tr("Geometry Kind:"), new QLabel(geomKindName(prim->kind), this));

        selectedColor_ = prim->color;
        colorBtn_ = new QPushButton(this);
        connect(colorBtn_, &QPushButton::clicked, this, &EntityPropertiesDialog::onColorButtonClicked);
        updateColorSwatch();
        geomForm->addRow(tr("Color:"), colorBtn_);

        lineWidthSpin_ = makeSpin(0.1, 20.0, prim->lineWidth, 2, QString(), QStringLiteral("entityGeomLineWidthSpin"), this);
        geomForm->addRow(tr("Line Width:"), lineWidthSpin_);

        zOrderSpin_ = new QSpinBox(this);
        zOrderSpin_->setRange(-100000, 100000);
        zOrderSpin_->setValue(prim->zOrder);
        geomForm->addRow(tr("Z-Order:"), zOrderSpin_);
        root->addLayout(geomForm);

        if (prim->kind == irrigation::core::GeometricPrimitiveKind::Rectangle) {
            isRectangle_ = true;
            const auto bounds = irrigation::core::computeEntityBounds(*ent);
            if (bounds.valid) {
                rectOrigMin_ = bounds.min;
                rectOrigWidthM_ = bounds.width();
                rectOrigHeightM_ = bounds.height();
            }
            {
                // A rectangle stored with rotated corners cannot be described by
                // lower-left + width + height; editing those would flatten it to its
                // bounding box, so such rectangles are shown read-only.
                const auto& pts = prim->points;
                const double scale = std::max({1.0, bounds.valid ? bounds.width() : 0.0,
                                               bounds.valid ? bounds.height() : 0.0});
                const double tol = 1e-9 * scale;
                for (std::size_t i = 0; i < pts.size(); ++i) {
                    const auto& a = pts[i];
                    const auto& b = pts[(i + 1) % pts.size()];
                    if (std::abs(a.x - b.x) > tol && std::abs(a.y - b.y) > tol) {
                        rectRotated_ = true;
                        break;
                    }
                }
            }
            auto* rectBox = new QGroupBox(tr("Rectangle Dimensions (%1)").arg(dSym), this);
            auto* rectForm = new QFormLayout(rectBox);

            rectLowerLeftXSpin_ = makeSpin(-1e7, 1e7, toDistDisp(bounds.valid ? bounds.min.x : 0.0), 3, dSym, QStringLiteral("entityRectXSpin"), rectBox);
            rectLowerLeftYSpin_ = makeSpin(-1e7, 1e7, toDistDisp(bounds.valid ? bounds.min.y : 0.0), 3, dSym, QStringLiteral("entityRectYSpin"), rectBox);
            rectWidthSpin_ = makeSpin(0.001, 1e7, toDistDisp(bounds.valid ? std::max(0.001, bounds.width()) : 1.0), 3, dSym, QStringLiteral("entityRectWidthSpin"), rectBox);
            rectHeightSpin_ = makeSpin(0.001, 1e7, toDistDisp(bounds.valid ? std::max(0.001, bounds.height()) : 1.0), 3, dSym, QStringLiteral("entityRectHeightSpin"), rectBox);

            rectForm->addRow(tr("Lower-Left X:"), rectLowerLeftXSpin_);
            rectForm->addRow(tr("Lower-Left Y:"), rectLowerLeftYSpin_);
            rectForm->addRow(tr("Width:"), rectWidthSpin_);
            rectForm->addRow(tr("Height:"), rectHeightSpin_);
            if (rectRotated_) {
                rectBox->setEnabled(false);
                rectBox->setToolTip(tr("This rectangle is rotated; its dimensions cannot be "
                                       "edited here without changing its shape."));
            }
            root->addWidget(rectBox);
        } else if (prim->kind == irrigation::core::GeometricPrimitiveKind::Text) {
            isText_ = true;
            auto* textBox = new QGroupBox(tr("Text Properties"), this);
            auto* textForm = new QFormLayout(textBox);

            textContentEdit_ = new QLineEdit(QString::fromStdString(prim->text), textBox);
            textContentEdit_->setObjectName(QStringLiteral("entityTextContentEdit"));
            textHeightSpin_ = makeSpin(0.01, 5000.0, toDistDisp(prim->textHeightM), 3, dSym, QStringLiteral("entityTextHeightSpin"), textBox);
            textRotationSpin_ = makeSpin(-360.0, 360.0, prim->rotationDeg, 2, QStringLiteral("\u00B0"), QStringLiteral("entityTextRotationSpin"), textBox);

            textForm->addRow(tr("Text:"), textContentEdit_);
            textForm->addRow(tr("Height:"), textHeightSpin_);
            textForm->addRow(tr("Rotation:"), textRotationSpin_);
            root->addWidget(textBox);
        }
    }

    for (const auto* sp : findChildren<QDoubleSpinBox*>()) {
        initialSpinValues_[sp] = sp->value();
    }

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &EntityPropertiesDialog::onAcceptClicked);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addStretch(1);
    root->addWidget(buttons);
}

bool EntityPropertiesDialog::spinChanged(const QDoubleSpinBox* sp) const {
    if (!sp) {
        return false;
    }
    const auto it = initialSpinValues_.find(sp);
    return it == initialSpinValues_.end() || it->second != sp->value();
}

bool EntityPropertiesDialog::wasApplied() const {
    return applied_;
}

void EntityPropertiesDialog::updateColorSwatch() {
    if (!colorBtn_) {
        return;
    }
    const QColor qc = toQColor(selectedColor_);
    colorBtn_->setText(qc.name().toUpper());
    colorBtn_->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2;")
            .arg(qc.name(),
                 ((qc.red() * 299 + qc.green() * 587 + qc.blue() * 114) / 1000 < 128)
                     ? QStringLiteral("#FFFFFF")
                     : QStringLiteral("#000000")));
}

void EntityPropertiesDialog::onColorButtonClicked() {
    const QColor chosen = QColorDialog::getColor(toQColor(selectedColor_), this, tr("Entity Color"));
    if (!chosen.isValid()) {
        return;
    }
    selectedColor_ = toColorRgba(chosen);
    updateColorSwatch();
}

void EntityPropertiesDialog::onAcceptClicked() {
    if (!projectService_) {
        reject();
        return;
    }

    auto fromDistDisp = [this](double v) {
        return irrigation::core::convertLength(v, units_.distance, irrigation::core::LengthUnit::Meter);
    };
    auto fromPressDisp = [this](double v) {
        return irrigation::core::convertPressure(v, units_.pressure, irrigation::core::PressureUnit::MeterHead);
    };
    auto fromFlowDispLs = [this](double v) {
        return irrigation::core::convertFlow(v, units_.flow, irrigation::core::FlowUnit::LitersPerSecond);
    };
    auto fromFlowDispLh = [this](double v) {
        return irrigation::core::convertFlow(v, units_.flow, irrigation::core::FlowUnit::LitersPerHour);
    };
    auto fromPrecipDisp = [this](double v) {
        return irrigation::core::convertPrecipitation(
            v, units_.precipitation, irrigation::core::PrecipitationUnit::MillimetersPerHour);
    };

    auto chg = [this](const QDoubleSpinBox* sp) { return spinChanged(sp); };

    const std::string newLayer = layerCombo_->currentData().toString().toStdString();
    const std::string newAttrs = userAttrsLineEdited_ && userAttrsEdit_
                                     ? userAttrsEdit_->text().toStdString()
                                     : userAttrsFull_;
    const auto status = projectService_->applyMutation(
        "Edit Entity Properties",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            auto* ent = proj.findEntityMutable(entityId_);
            if (!ent) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::NotFound, "Entity not found.");
            }
            auto& base = irrigation::core::getEntityBaseMutable(*ent);
            if (!newLayer.empty()) {
                base.layer = newLayer;
            }
            base.userAttributes = newAttrs;

            if (auto* ws = std::get_if<irrigation::core::WaterSupplyEntity>(ent)) {
                ws->name = nameEdit_->text().trimmed().toStdString();
                if (chg(doubleSpin1_)) ws->headM = fromPressDisp(doubleSpin1_->value());
                if (chg(doubleSpin2_)) ws->staticHeadM = fromPressDisp(doubleSpin2_->value());
                if (chg(doubleSpin3_)) ws->maxFlowLs = fromFlowDispLs(doubleSpin3_->value());
                if (chg(doubleSpin4_)) ws->orientationDeg = doubleSpin4_->value();
            } else if (auto* pipe = std::get_if<irrigation::core::PipeEntity>(ent)) {
                pipe->catalogPipeId = catalogCombo_->currentData().toString().toStdString();
                pipe->computerSized = flagCheck1_->isChecked();
                pipe->permanentJunctions = flagCheck2_->isChecked();
                if (chg(lineWidthSpin_)) pipe->lineWidth = lineWidthSpin_->value();
            } else if (auto* tape = std::get_if<irrigation::core::TapeEntity>(ent)) {
                tape->catalogTapeId = catalogCombo_->currentData().toString().toStdString();
                if (chg(doubleSpin1_)) tape->inletPressureM = fromPressDisp(doubleSpin1_->value());
                tape->regulated = flagCheck1_->isChecked();
                if (!tape->regulated) {
                    tape->submainMinPressureM = 0.0;
                } else if (chg(doubleSpin2_)) {
                    tape->submainMinPressureM = fromPressDisp(doubleSpin2_->value());
                }
                tape->useIterationMethod = flagCheck2_->isChecked();
            } else if (auto* cv = std::get_if<irrigation::core::ControlValveEntity>(ent)) {
                cv->catalogValveId = catalogCombo_->currentData().toString().toStdString();
                cv->zoneName = nameEdit_->text().trimmed().toStdString();
                cv->downstreamPipeType = static_cast<irrigation::core::ZonePipeType>(
                    modeCombo_->currentData().toInt());
                if (chg(doubleSpin1_)) cv->orientationDeg = doubleSpin1_->value();
            } else if (auto* out = std::get_if<irrigation::core::OutletEntity>(ent)) {
                out->catalogOutletId = catalogCombo_->currentData().toString().toStdString();
                out->linkedNozzleId = secondaryCatalogCombo_->currentData().toString().toStdString();
                out->riserId = tertiaryCatalogCombo_->currentData().toString().toStdString();
                if (chg(doubleSpin1_)) out->targetPressureM = fromPressDisp(doubleSpin1_->value());
                if (chg(doubleSpin2_)) out->flowLh = fromFlowDispLh(doubleSpin2_->value());
                if (chg(doubleSpin3_)) out->arcDeg = doubleSpin3_->value();
                if (chg(doubleSpin4_)) out->orientationDeg = doubleSpin4_->value();
            } else if (auto* pump = std::get_if<irrigation::core::PumpEntity>(ent)) {
                pump->catalogPumpId = catalogCombo_->currentData().toString().toStdString();
                if (chg(doubleSpin1_)) pump->orientationDeg = doubleSpin1_->value();
            } else if (auto* mh = std::get_if<irrigation::core::MiscHydraulicEntity>(ent)) {
                mh->catalogItemId = catalogCombo_->currentData().toString().toStdString();
                if (flagCheck1_->isChecked()) {
                    if (chg(doubleSpin1_) || !mh->targetDownstreamPressureM.has_value()) {
                        mh->targetDownstreamPressureM = fromPressDisp(doubleSpin1_->value());
                    }
                } else {
                    mh->targetDownstreamPressureM.reset();
                }
                if (chg(doubleSpin2_)) mh->orientationDeg = doubleSpin2_->value();
            } else if (auto* hj = std::get_if<irrigation::core::HydraulicJunctionEntity>(ent)) {
                if (flagCheck1_->isChecked()) {
                    if (chg(doubleSpin1_) || !irrigation::core::hasUserJunctionElevation(*hj)) {
                        irrigation::core::setUserJunctionElevation(
                            *hj, fromDistDisp(doubleSpin1_->value()));
                    }
                } else if (hj->elevationUserSet) {
                    irrigation::core::clearUserJunctionElevation(*hj);  // back to automatic
                }
                hj->permanent = flagCheck2_->isChecked();
                if (chg(doubleSpin2_)) hj->orientationDeg = doubleSpin2_->value();
            } else if (auto* area = std::get_if<irrigation::core::IrrigationAreaEntity>(ent)) {
                area->name = nameEdit_->text().trimmed().toStdString();
                if (chg(doubleSpin1_)) area->maxIntensityMmh = fromPrecipDisp(doubleSpin1_->value());
                area->requirementMode = static_cast<irrigation::core::WaterRequirementMode>(
                    modeCombo_->currentData().toInt());
                if (chg(doubleSpin2_)) area->requiredWaterValue = doubleSpin2_->value();
                area->setArcOrientationUsingArea = flagCheck1_->isChecked();
                if (chg(lineWidthSpin_)) area->lineWidth = lineWidthSpin_->value();
            } else if (auto* contour = std::get_if<irrigation::core::ContourEntity>(ent)) {
                if (chg(doubleSpin1_)) contour->heightM = fromDistDisp(doubleSpin1_->value());
            } else if (auto* spot = std::get_if<irrigation::core::SpotHeightEntity>(ent)) {
                if (chg(doubleSpin1_)) spot->position.x = fromDistDisp(doubleSpin1_->value());
                if (chg(doubleSpin2_)) spot->position.y = fromDistDisp(doubleSpin2_->value());
                if (chg(doubleSpin3_)) spot->heightM = fromDistDisp(doubleSpin3_->value());
            } else if (auto* wire = std::get_if<irrigation::core::WireEntity>(ent)) {
                wire->catalogWireId = catalogCombo_->currentData().toString().toStdString();
            } else if (auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(ent)) {
                ctrl->catalogControllerId = catalogCombo_->currentData().toString().toStdString();
                ctrl->name = nameEdit_->text().trimmed().toStdString();
                if (chg(doubleSpin1_)) ctrl->orientationDeg = doubleSpin1_->value();
            } else if (auto* light = std::get_if<irrigation::core::LightEntity>(ent)) {
                light->catalogLightId = catalogCombo_->currentData().toString().toStdString();
                if (chg(doubleSpin1_)) light->orientationDeg = doubleSpin1_->value();
            } else if (auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(ent)) {
                me->catalogItemId = catalogCombo_->currentData().toString().toStdString();
                if (chg(doubleSpin1_)) me->orientationDeg = doubleSpin1_->value();
            } else if (auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(ent)) {
                ej->permanent = flagCheck1_->isChecked();
            } else if (auto* raster = std::get_if<irrigation::core::RasterImageEntity>(ent)) {
                if (chg(doubleSpin1_)) raster->origin.x = fromDistDisp(doubleSpin1_->value());
                if (chg(doubleSpin2_)) raster->origin.y = fromDistDisp(doubleSpin2_->value());
                if (chg(doubleSpin3_)) raster->widthM = fromDistDisp(doubleSpin3_->value());
                if (chg(doubleSpin4_)) raster->heightM = fromDistDisp(doubleSpin4_->value());
                if (chg(doubleSpin5_)) raster->rotationDeg = doubleSpin5_->value();
                raster->flipHorizontal = flagCheck1_->isChecked();
                raster->flipVertical = flagCheck2_->isChecked();
                raster->showBorder = flagCheck3_->isChecked();
                raster->showImage = flagCheck4_->isChecked();
            } else if (isGeometric_) {
                auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent);
                if (prim) {
                    prim->color = selectedColor_;
                    if (chg(lineWidthSpin_)) prim->lineWidth = lineWidthSpin_->value();
                    prim->zOrder = zOrderSpin_->value();
                    if (isText_) {
                        prim->text = textContentEdit_->text().toStdString();
                        if (chg(textHeightSpin_)) prim->textHeightM = fromDistDisp(textHeightSpin_->value());
                        if (chg(textRotationSpin_)) prim->rotationDeg = textRotationSpin_->value();
                    }
                }
            }
            if (isRectangle_ && geometryEditor_ && !rectRotated_ &&
                (chg(rectLowerLeftXSpin_) || chg(rectLowerLeftYSpin_) ||
                 chg(rectWidthSpin_) || chg(rectHeightSpin_))) {
                // Untouched components keep their exact stored value, not the rounded display.
                irrigation::core::RectangleResizeParams params;
                params.lowerLeft = irrigation::core::Point2D{
                    chg(rectLowerLeftXSpin_) ? fromDistDisp(rectLowerLeftXSpin_->value())
                                             : rectOrigMin_.x,
                    chg(rectLowerLeftYSpin_) ? fromDistDisp(rectLowerLeftYSpin_->value())
                                             : rectOrigMin_.y
                };
                params.widthM = chg(rectWidthSpin_) ? fromDistDisp(rectWidthSpin_->value())
                                                    : rectOrigWidthM_;
                params.heightM = chg(rectHeightSpin_) ? fromDistDisp(rectHeightSpin_->value())
                                                      : rectOrigHeightM_;
                return geometryEditor_->resizeRectangle(proj, entityId_, params);
            }
            return irrigation::core::Status::success();
        });

    if (!status.ok()) {
        QMessageBox::warning(this, tr("Properties Error"),
                             status.message.empty()
                                 ? tr("Failed to update entity properties.")
                                 : QString::fromStdString(status.message));
        return;
    }

    applied_ = true;
    accept();
}

}  // namespace irrigation::ui
