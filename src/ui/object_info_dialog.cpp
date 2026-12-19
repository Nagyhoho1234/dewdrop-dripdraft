// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "object_info_dialog.hpp"
#include "number_locale.hpp"

#include <cmath>
#include <type_traits>
#include <variant>
#include <vector>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QStringList>
#include <QVBoxLayout>

#include "irrigation/contracts/network_layout.hpp"

namespace irrigation::ui {

namespace {

// Pressure limits may be +/-infinity ("no limit"); never print "inf".
QString fmtLimit(double v) {
    return std::isfinite(v) ? formatNumber(v, 3) : QStringLiteral("\u2014");
}

QString entityTypeName(irrigation::core::EntityType type) {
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
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometric Primitive");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Unknown");
}

QString fmtPt(const irrigation::core::Point2D& p) {
    return QStringLiteral("(%1) m").arg(formatPair(p.x, p.y, 3));
}

QString roleName(irrigation::core::PipeNetworkRole role) {
    using irrigation::core::PipeNetworkRole;
    switch (role) {
        case PipeNetworkRole::Mainline: return QStringLiteral("Mainline");
        case PipeNetworkRole::Zone: return QStringLiteral("Zone");
        case PipeNetworkRole::Unclassified: return QStringLiteral("Unclassified");
    }
    return QStringLiteral("Unclassified");
}

QStringList findConnectedPipeIds(const irrigation::core::Project& project,
                                 irrigation::core::EntityId nodeId) {
    QStringList connected;
    for (const auto& [id, ent] : project.entities) {
        if (const auto* pipe = std::get_if<irrigation::core::PipeEntity>(&ent)) {
            if (pipe->startNodeId == nodeId || pipe->endNodeId == nodeId) {
                connected.push_back(QStringLiteral("Pipe #%1").arg(static_cast<qulonglong>(id)));
            }
        } else if (const auto* tape = std::get_if<irrigation::core::TapeEntity>(&ent)) {
            if (tape->startNodeId == nodeId) {
                connected.push_back(QStringLiteral("Tape #%1").arg(static_cast<qulonglong>(id)));
            }
        } else if (const auto* wire = std::get_if<irrigation::core::WireEntity>(&ent)) {
            if (wire->startNodeId == nodeId || wire->endNodeId == nodeId) {
                connected.push_back(QStringLiteral("Wire #%1").arg(static_cast<qulonglong>(id)));
            }
        }
    }
    return connected;
}

}  // namespace

EntityObjectInfoDialog::EntityObjectInfoDialog(
    const irrigation::core::Project& project,
    irrigation::core::EntityId entityId,
    const irrigation::core::HydraulicDesignReport* designReport,
    bool showHydraulicInfo,
    bool showDebugInfo,
    QWidget* parent)
    : QDialog(parent),
      project_(project),
      entityId_(entityId),
      designReport_(designReport) {
    setObjectName(QStringLiteral("objectInfoDialog"));
    setWindowTitle(tr("Object Info - UID %1").arg(static_cast<qulonglong>(entityId_)));
    resize(540, 420);

    auto* root = new QVBoxLayout(this);

    textEdit_ = new QPlainTextEdit(this);
    textEdit_->setObjectName(QStringLiteral("objectInfoText"));
    textEdit_->setReadOnly(true);
    textEdit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    root->addWidget(textEdit_, 1);

    auto* optionsRow = new QHBoxLayout();
    hydraulicCheck_ = new QCheckBox(tr("Hydraulic Object Info"), this);
    hydraulicCheck_->setObjectName(QStringLiteral("objectInfoHydraulicCheck"));
    hydraulicCheck_->setChecked(showHydraulicInfo);
    connect(hydraulicCheck_, &QCheckBox::toggled, this, &EntityObjectInfoDialog::rebuildText);

    debugCheck_ = new QCheckBox(tr("Debug Object Info"), this);
    debugCheck_->setObjectName(QStringLiteral("objectInfoDebugCheck"));
    debugCheck_->setChecked(showDebugInfo);
    connect(debugCheck_, &QCheckBox::toggled, this, &EntityObjectInfoDialog::rebuildText);

    optionsRow->addWidget(hydraulicCheck_);
    optionsRow->addWidget(debugCheck_);
    optionsRow->addStretch();
    root->addLayout(optionsRow);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    rebuildText();
}

QString EntityObjectInfoDialog::summaryText() const {
    return textEdit_ ? textEdit_->toPlainText() : QString();
}

bool EntityObjectInfoDialog::hydraulicInfoEnabled() const {
    return hydraulicCheck_ && hydraulicCheck_->isChecked();
}

bool EntityObjectInfoDialog::debugInfoEnabled() const {
    return debugCheck_ && debugCheck_->isChecked();
}

void EntityObjectInfoDialog::rebuildText() {
    if (!textEdit_) {
        return;
    }

    const auto* entity = project_.findEntity(entityId_);
    if (!entity) {
        textEdit_->setPlainText(
            tr("Entity UID %1 was not found in the active project.")
                .arg(static_cast<qulonglong>(entityId_)));
        return;
    }

    using namespace irrigation::core;
    const EntityType type = getEntityType(*entity);
    const EntityBase& base = getEntityBase(*entity);

    QStringList lines;
    lines << QStringLiteral("UID:         %1").arg(static_cast<qulonglong>(base.uid));
    lines << QStringLiteral("Type:        %1").arg(entityTypeName(type));
    lines << QStringLiteral("Layer:       %1").arg(QString::fromStdString(base.layer));

    std::visit([&](const auto& e) {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
            lines << QStringLiteral("Name:        %1").arg(QString::fromStdString(e.name));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Head:        %1 m").arg(formatNumber(e.headM, 3));
            lines << QStringLiteral("Static Head: %1 m").arg(formatNumber(e.staticHeadM, 3));
            lines << QStringLiteral("Max Flow:    %1 L/s").arg(formatNumber(e.maxFlowLs, 3));
            lines << QStringLiteral("Orientation: %1\u00B0").arg(formatNumber(e.orientationDeg, 1));
        } else if constexpr (std::is_same_v<T, PipeEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogPipeId));
            lines << QStringLiteral("Start Node:  %1").arg(static_cast<qulonglong>(e.startNodeId));
            lines << QStringLiteral("End Node:    %1").arg(static_cast<qulonglong>(e.endNodeId));
            lines << QStringLiteral("Role:        %1").arg(roleName(e.networkRole));
            lines << QStringLiteral("Auto-Sized:  %1").arg(e.computerSized ? QStringLiteral("Yes") : QStringLiteral("No"));
            lines << QStringLiteral("Line Width:  %1").arg(formatNumber(e.lineWidth, 1));
        } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
            lines << QStringLiteral("Zone Name:   %1").arg(QString::fromStdString(e.zoneName));
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogValveId));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Pipe Type:   %1").arg(e.downstreamPipeType == ZonePipeType::L ? QStringLiteral("L") : QStringLiteral("Z"));
            lines << QStringLiteral("Run Time:    %1:%2").arg(e.runTime.hours).arg(e.runTime.minutes, 2, 10, QLatin1Char('0'));
            lines << QStringLiteral("Orientation: %1\u00B0").arg(formatNumber(e.orientationDeg, 1));
        } else if constexpr (std::is_same_v<T, OutletEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogOutletId));
            lines << QStringLiteral("Nozzle ID:   %1").arg(QString::fromStdString(e.linkedNozzleId));
            lines << QStringLiteral("Riser ID:    %1").arg(QString::fromStdString(e.riserId));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Pressure:    %1 m").arg(formatNumber(e.targetPressureM, 3));
            lines << QStringLiteral("Flow:        %1 L/h").arg(formatNumber(e.flowLh, 2));
            lines << QStringLiteral("Arc:         %1\u00B0").arg(formatNumber(e.arcDeg, 1));
            lines << QStringLiteral("Radius:      %1 m").arg(formatNumber(e.radiusM, 3));
            lines << QStringLiteral("Intensity:   %1 mm/h").arg(formatNumber(e.intensityMmh, 2));
            lines << QStringLiteral("Orientation: %1\u00B0").arg(formatNumber(e.orientationDeg, 1));
        } else if constexpr (std::is_same_v<T, PumpEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogPumpId));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Orientation: %1\u00B0").arg(formatNumber(e.orientationDeg, 1));
        } else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogItemId));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            if (e.targetDownstreamPressureM.has_value()) {
                lines << QStringLiteral("PRV Set Pt:  %1 m").arg(formatNumber(*e.targetDownstreamPressureM, 3));
            }
            lines << QStringLiteral("Orientation: %1\u00B0").arg(formatNumber(e.orientationDeg, 1));
        } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Permanent:   %1").arg(e.permanent ? QStringLiteral("Yes") : QStringLiteral("No"));
            // D-R2-1: the resolved elevation (user-set, else terrain, else 0);
            // a non-user value stored on the junction is only a run cache.
            const auto info = irrigation::core::createNetworkLayoutEngine()->computeObjectInfo(
                project_, {entityId_});
            if (info.elevationM.has_value()) {
                lines << QStringLiteral("Elevation:   %1 m %2")
                             .arg(formatNumber(*info.elevationM, 3),
                                  info.elevationUserSet ? QStringLiteral("(user-set)")
                                                        : QStringLiteral("(auto)"));
            }
        } else if constexpr (std::is_same_v<T, TapeEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogTapeId));
            lines << QStringLiteral("Start Node:  %1").arg(static_cast<qulonglong>(e.startNodeId));
            lines << QStringLiteral("Vertices:    %1").arg(static_cast<qulonglong>(e.vertices.size()));
            lines << QStringLiteral("Inlet P:     %1 m").arg(formatNumber(e.inletPressureM, 3));
            lines << QStringLiteral("Regulated:   %1").arg(e.regulated ? QStringLiteral("Yes") : QStringLiteral("No"));
        } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
            lines << QStringLiteral("Name:        %1").arg(QString::fromStdString(e.name));
            lines << QStringLiteral("Vertices:    %1").arg(static_cast<qulonglong>(e.vertices.size()));
            lines << QStringLiteral("Max Inten.:  %1 mm/h").arg(formatNumber(e.maxIntensityMmh, 2));
            lines << QStringLiteral("Req. Value:  %1").arg(formatNumber(e.requiredWaterValue, 3));
        } else if constexpr (std::is_same_v<T, ContourEntity>) {
            lines << QStringLiteral("Height:      %1 m").arg(formatNumber(e.heightM, 3));
            lines << QStringLiteral("Vertices:    %1").arg(static_cast<qulonglong>(e.vertices.size()));
        } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Height:      %1 m").arg(formatNumber(e.heightM, 3));
        } else if constexpr (std::is_same_v<T, WireEntity>) {
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogWireId));
            lines << QStringLiteral("Start Node:  %1").arg(static_cast<qulonglong>(e.startNodeId));
            lines << QStringLiteral("End Node:    %1").arg(static_cast<qulonglong>(e.endNodeId));
        } else if constexpr (std::is_same_v<T, ControllerEntity>) {
            lines << QStringLiteral("Name:        %1").arg(QString::fromStdString(e.name));
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogControllerId));
        } else if constexpr (std::is_same_v<T, LightEntity>) {
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogLightId));
        } else if constexpr (std::is_same_v<T, MiscElectricalEntity>) {
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
            lines << QStringLiteral("Catalog ID:  %1").arg(QString::fromStdString(e.catalogItemId));
        } else if constexpr (std::is_same_v<T, ElectricalJunctionEntity>) {
            lines << QStringLiteral("Position:    %1").arg(fmtPt(e.position));
        } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
            lines << QStringLiteral("Vertices:    %1").arg(static_cast<qulonglong>(e.points.size()));
            if (!e.points.empty()) {
                lines << QStringLiteral("Anchor:      %1").arg(fmtPt(e.points.front()));
            }
            lines << QStringLiteral("Closed:      %1").arg(e.closed ? QStringLiteral("Yes") : QStringLiteral("No"));
            lines << QStringLiteral("Line Width:  %1").arg(formatNumber(e.lineWidth, 1));
            if (!e.text.empty()) {
                lines << QStringLiteral("Text:        %1").arg(QString::fromStdString(e.text));
            }
            if (!e.styleName.empty()) {
                lines << QStringLiteral("Style:       %1").arg(QString::fromStdString(e.styleName));
            }
        } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
            lines << QStringLiteral("Origin:      %1").arg(fmtPt(e.origin));
            lines << QStringLiteral("Size:        %1 x %2 m").arg(formatNumber(e.widthM, 3)).arg(formatNumber(e.heightM, 3));
            lines << QStringLiteral("Path:        %1").arg(QString::fromStdString(e.filePath));
        }
    }, *entity);

    // Connections
    if (type != EntityType::Pipe && type != EntityType::Wire &&
        type != EntityType::GeometricPrimitive && type != EntityType::RasterImage &&
        type != EntityType::Contour && type != EntityType::SpotHeight &&
        type != EntityType::IrrigationArea) {
        const QStringList conns = findConnectedPipeIds(project_, entityId_);
        lines << QStringLiteral("Connections: %1")
                     .arg(conns.isEmpty() ? QStringLiteral("None") : conns.join(QStringLiteral(", ")));
    }

    if (!base.userAttributes.empty()) {
        lines << QStringLiteral("Attributes:  %1").arg(QString::fromStdString(base.userAttributes));
    }

    // Hydraulic Object Info section
    if (hydraulicCheck_->isChecked()) {
        lines << QString();
        lines << QStringLiteral("--- Hydraulic Object Info ---");
        bool wroteHyd = false;

        if (const auto* pipe = std::get_if<PipeEntity>(entity)) {
            const PipeHydraulicResult* hr = nullptr;
            if (designReport_) {
                for (const auto& pr : designReport_->pipeResults) {
                    if (pr.pipeId == pipe->base.uid) {
                        hr = &pr.hydraulic;
                        break;
                    }
                }
            }
            if (!hr && pipe->hydraulicResult.has_value()) {
                hr = &(*pipe->hydraulicResult);
            }
            if (hr) {
                wroteHyd = true;
                lines << QStringLiteral("Flow:           %1 L/s").arg(formatNumber(hr->flowLs, 4));
                lines << QStringLiteral("Velocity:       %1 m/s").arg(formatNumber(hr->velocityMs, 3));
                lines << QStringLiteral("Headloss:       %1 m").arg(formatNumber(hr->headlossM, 4));
                lines << QStringLiteral("Start Pressure: %1 m").arg(formatNumber(hr->startPressureM, 3));
                lines << QStringLiteral("End Pressure:   %1 m").arg(formatNumber(hr->endPressureM, 3));
                lines << QStringLiteral("Elev Change:    %1 m").arg(formatNumber(hr->elevationChangeM, 3));
                lines << QStringLiteral("Length (2D/3D): %1 / %2 m")
                             .arg(formatNumber(hr->length2dM, 3))
                             .arg(formatNumber(hr->length3dM, 3));
            }
        } else if (designReport_ && std::holds_alternative<OutletEntity>(*entity)) {
            for (const auto& z : designReport_->zones) {
                for (const auto& o : z.outletResults) {
                    if (o.outletId == entityId_) {
                        wroteHyd = true;
                        lines << QStringLiteral("Zone:            %1").arg(QString::fromStdString(o.zoneName));
                        lines << QStringLiteral("Connected:       %1").arg(o.connected ? QStringLiteral("Yes") : QStringLiteral("No"));
                        lines << QStringLiteral("Actual Pressure: %1 m").arg(formatNumber(o.actualPressureM, 3));
                        lines << QStringLiteral("Nominal Flow:    %1 L/h").arg(formatNumber(o.nominalFlowLh, 2));
                        lines << QStringLiteral("Drop From Valve: %1 m").arg(formatNumber(o.requiredDropFromValveM, 3));
                        lines << QStringLiteral("Allowable Range: %1 .. %2 m")
                                     .arg(fmtLimit(o.minAllowablePressureM))
                                     .arg(fmtLimit(o.maxAllowablePressureM));
                        break;
                    }
                }
                if (wroteHyd) break;
            }
        } else if (designReport_ && std::holds_alternative<ControlValveEntity>(*entity)) {
            for (const auto& z : designReport_->zones) {
                if (z.controlValveId == entityId_) {
                    wroteHyd = true;
                    lines << QStringLiteral("Zone:             %1").arg(QString::fromStdString(z.zoneName));
                    lines << QStringLiteral("Total Flow:       %1 L/s").arg(formatNumber(z.totalFlowLs, 4));
                    lines << QStringLiteral("Valve Headloss:   %1 m").arg(formatNumber(z.valveHeadlossM, 3));
                    lines << QStringLiteral("Req. Downstream:  %1 m").arg(formatNumber(z.requiredValveDownstreamPressureM, 3));
                    lines << QStringLiteral("Req. Upstream:    %1 m").arg(formatNumber(z.requiredValveUpstreamPressureM, 3));
                    lines << QStringLiteral("Avail. Upstream:  %1 m").arg(formatNumber(z.availableValveUpstreamPressureM, 3));
                    lines << QStringLiteral("Min/Max Outlet P: %1 / %2 m")
                                 .arg(formatNumber(z.minActualOutletPressureM, 3))
                                 .arg(formatNumber(z.maxActualOutletPressureM, 3));
                    break;
                }
            }
        }

        if (!wroteHyd) {
            lines << QStringLiteral("No hydraulic solution data available for this entity.");
        }
    }

    // Debug Object Info section
    if (debugCheck_->isChecked()) {
        lines << QString();
        lines << QStringLiteral("--- Debug Object Info ---");
        lines << QStringLiteral("EntityType Enum: %1").arg(static_cast<int>(type));
        lines << QStringLiteral("Variant Index:   %1").arg(static_cast<qulonglong>(entity->index()));
        lines << QStringLiteral("Unknown Data:    %1")
                     .arg(base.unknown.empty() ? QStringLiteral("<empty>")
                                               : QString::fromStdString(base.unknown.extraJson));
        lines << QStringLiteral("Project Entities:%1").arg(static_cast<qulonglong>(project_.entities.size()));
    }

    textEdit_->setPlainText(lines.join(QLatin1Char('\n')));
}

}  // namespace irrigation::ui
