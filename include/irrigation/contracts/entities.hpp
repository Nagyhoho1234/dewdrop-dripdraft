// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class EntityType {
    WaterSupply,
    Pipe,
    Tape,  // M13: integral-emitter dripline/tape lateral (REQ-DOM-050)
    ControlValve,
    Outlet,
    Pump,
    MiscHydraulic,
    HydraulicJunction,
    IrrigationArea,
    Contour,
    SpotHeight,
    Wire,
    Controller,
    Light,
    MiscElectrical,
    ElectricalJunction,
    GeometricPrimitive,
    RasterImage
};

enum class PipeNetworkRole {
    Unclassified,
    Mainline,
    Zone
};

enum class ZonePipeType {
    L,
    Z
};

enum class WaterRequirementMode {
    Depth,
    Volume
};

enum class GeometricPrimitiveKind {
    Point,
    SingleLine,
    DoubleLine,
    Polyline,
    Rectangle,
    Polygon,
    Circle,
    Ellipse,
    BezierCurve,
    SplineCurve,
    Arc,
    Hatch,
    Fill,
    Text,
    Symbol,
    Dimension
};

struct SelectedFittingRecord {
    CatalogItemId itemId;
    int quantity = 1;
    std::string note;
    UnknownData unknown;

    bool operator==(const SelectedFittingRecord& other) const = default;
};

struct PipeHydraulicResult {
    double flowLs = 0.0;
    double velocityMs = 0.0;
    double headlossM = 0.0;
    double startPressureM = 0.0;
    double endPressureM = 0.0;
    double elevationChangeM = 0.0;
    double length2dM = 0.0;
    double length3dM = 0.0;
    UnknownData unknown;

    bool operator==(const PipeHydraulicResult& other) const = default;
};

struct EntityBase {
    EntityId uid = kInvalidEntityId;
    std::string layer;
    std::string userAttributes;
    UnknownData unknown;

    bool operator==(const EntityBase& other) const = default;
};

struct WettedRadiusArc {
    double radiusM = 0.0;
    double startAngleDeg = 0.0;     // CCW from +X axis
    double includedAngleDeg = 360.0;
    UnknownData unknown;

    bool operator==(const WettedRadiusArc& other) const = default;
};

struct WaterSupplyEntity {
    EntityBase base;
    Point2D position;
    std::string name;
    double headM = 0.0;
    double staticHeadM = 0.0;
    double maxFlowLs = 0.0;
    std::string symbolName;
    int symbolSize = 5;
    ColorRgba color{0, 0, 255, 255};
    double orientationDeg = 0.0;

    bool operator==(const WaterSupplyEntity& other) const = default;
};

struct PipeEntity {
    EntityBase base;
    EntityId startNodeId = kInvalidEntityId;
    EntityId endNodeId = kInvalidEntityId;
    CatalogItemId catalogPipeId;
    bool computerSized = true;
    bool permanentJunctions = false;
    double lineWidth = 1.0;
    PipeNetworkRole networkRole = PipeNetworkRole::Unclassified;
    std::optional<PipeHydraulicResult> hydraulicResult;

    bool operator==(const PipeEntity& other) const = default;
};

struct ControlValveEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogValveId;
    std::string zoneName;
    ZonePipeType downstreamPipeType = ZonePipeType::Z;
    RunTimeDuration runTime;
    double orientationDeg = 0.0;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const ControlValveEntity& other) const = default;
};

struct OutletEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogOutletId;
    CatalogItemId linkedNozzleId;
    double targetPressureM = 0.0;
    double flowLh = 0.0;
    double arcDeg = 360.0;
    double radiusM = 0.0;
    double intensityMmh = 0.0;
    std::string demandPointSymbol;
    CatalogItemId riserId;
    double orientationDeg = 0.0;
    std::optional<WettedRadiusArc> wettedRadius;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const OutletEntity& other) const = default;
};

struct PumpEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogPumpId;
    double orientationDeg = 0.0;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const PumpEntity& other) const = default;
};

struct MiscHydraulicEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogItemId;
    std::optional<double> targetDownstreamPressureM;  // PRV only
    double orientationDeg = 0.0;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const MiscHydraulicEntity& other) const = default;
};

struct HydraulicJunctionEntity {
    EntityBase base;
    Point2D position;
    // D-R2-1: with elevationUserSet the elevation was entered by hand and every
    // module respects it. Otherwise elevationM is only a cache of the last design
    // run (terrain-sampled, or 0 on a flat run) and is never read as truth: use
    // the shared node elevation resolver instead.
    std::optional<double> elevationM;
    bool elevationUserSet = false;
    bool permanent = false;
    std::string symbolName;
    int symbolSize = 5;
    ColorRgba color{0, 0, 0, 255};
    double orientationDeg = 0.0;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const HydraulicJunctionEntity& other) const = default;
};

struct IrrigationAreaEntity {
    EntityBase base;
    std::string name;
    std::vector<Point2D> vertices;  // 3..91 vertices
    bool setArcOrientationUsingArea = false;
    double maxIntensityMmh = 0.0;
    WaterRequirementMode requirementMode = WaterRequirementMode::Depth;
    double requiredWaterValue = 0.0;  // Depth (m) or Volume (m^3)
    ColorRgba color{0, 160, 0, 255};
    int lineType = 1;
    double lineWidth = 1.0;

    bool operator==(const IrrigationAreaEntity& other) const = default;
};

struct ContourEntity {
    EntityBase base;
    std::vector<Point2D> vertices;
    double heightM = 0.0;

    bool operator==(const ContourEntity& other) const = default;
};

struct SpotHeightEntity {
    EntityBase base;
    Point2D position;
    double heightM = 0.0;

    bool operator==(const SpotHeightEntity& other) const = default;
};

struct WireEntity {
    EntityBase base;
    EntityId startNodeId = kInvalidEntityId;
    EntityId endNodeId = kInvalidEntityId;
    CatalogItemId catalogWireId;

    bool operator==(const WireEntity& other) const = default;
};

struct ControllerEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogControllerId;
    std::string name;
    double orientationDeg = 0.0;

    bool operator==(const ControllerEntity& other) const = default;
};

struct LightEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogLightId;
    double orientationDeg = 0.0;

    bool operator==(const LightEntity& other) const = default;
};

struct MiscElectricalEntity {
    EntityBase base;
    Point2D position;
    CatalogItemId catalogItemId;
    double orientationDeg = 0.0;

    bool operator==(const MiscElectricalEntity& other) const = default;
};

struct ElectricalJunctionEntity {
    EntityBase base;
    Point2D position;
    bool permanent = false;

    bool operator==(const ElectricalJunctionEntity& other) const = default;
};

struct GeometricPrimitiveEntity {
    EntityBase base;
    GeometricPrimitiveKind kind = GeometricPrimitiveKind::Polyline;
    std::vector<Point2D> points;
    bool closed = false;
    std::string text;
    double rotationDeg = 0.0;
    ColorRgba color{0, 0, 0, 255};
    int lineType = 1;
    double lineWidth = 1.0;
    double radiusA = 0.0;           // circle radius, ellipse rx, arc radius, or double-line left offset
    double radiusB = 0.0;           // ellipse ry, double-line right offset, or dimension offset
    double startAngleDeg = 0.0;     // arc start angle CCW from +X
    double includedAngleDeg = 360.0; // arc sweep angle
    bool filled = false;
    std::string styleName;          // hatch pattern, symbol name, font, or dimension subtype
    double textHeightM = 0.25;
    int zOrder = 0;

    bool operator==(const GeometricPrimitiveEntity& other) const = default;
};

struct RasterImageEntity {
    EntityBase base;
    std::string filePath;
    bool embedded = false;
    bool relativePath = false;
    Point2D origin;
    double widthM = 0.0;
    double heightM = 0.0;
    double rotationDeg = 0.0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    bool showBorder = true;
    bool showImage = true;

    bool operator==(const RasterImageEntity& other) const = default;
};

// M13 (REQ-DOM-050, REQ-CALC-010): hydraulic solution for an integral-emitter
// tape/dripline lateral.
struct TapeHydraulicResult {
    double totalLength2dM = 0.0;
    double totalLength3dM = 0.0;
    int emitterCount = 0;
    double totalFlowLs = 0.0;
    double inletPressureActualM = 0.0;
    double minEmitterPressureM = 0.0;
    double maxEmitterPressureM = 0.0;
    double minEmitterFlowLh = 0.0;
    double maxEmitterFlowLh = 0.0;
    double pressureVariationPct = 0.0;  // (Max - Min) / Max * 100
    bool converged = true;
    int iterationsUsed = 0;
    bool inletOutOfTolerance = false;

    bool operator==(const TapeHydraulicResult& other) const = default;
};

struct TapeEntity {
    EntityBase base;
    EntityId startNodeId = kInvalidEntityId;  // Submain node feeding the tape inlet
    std::vector<Point2D> vertices;            // >= 2 points (optional polyline bends)
    CatalogItemId catalogTapeId;
    double inletPressureM = 10.0;
    bool regulated = false;                   // Inlet PRV/spaghetti regulation enabled
    double submainMinPressureM = 0.0;         // Min differential pressure above inlet when regulated
    bool useIterationMethod = true;
    std::optional<TapeHydraulicResult> hydraulicResult;
    std::vector<SelectedFittingRecord> selectedFittings;

    bool operator==(const TapeEntity& other) const = default;
};

using EntityVariant = std::variant<
    WaterSupplyEntity,
    PipeEntity,
    TapeEntity,
    ControlValveEntity,
    OutletEntity,
    PumpEntity,
    MiscHydraulicEntity,
    HydraulicJunctionEntity,
    IrrigationAreaEntity,
    ContourEntity,
    SpotHeightEntity,
    WireEntity,
    ControllerEntity,
    LightEntity,
    MiscElectricalEntity,
    ElectricalJunctionEntity,
    GeometricPrimitiveEntity,
    RasterImageEntity>;

[[nodiscard]] EntityId getEntityId(const EntityVariant& entity);
[[nodiscard]] EntityType getEntityType(const EntityVariant& entity);
[[nodiscard]] const EntityBase& getEntityBase(const EntityVariant& entity);
[[nodiscard]] EntityBase& getEntityBaseMutable(EntityVariant& entity);
[[nodiscard]] std::string defaultLayerForEntityType(EntityType type);

// D-R2-1 junction elevation API. A hand-entered elevation is always respected by
// the hydraulic engine, BOM, reports, fitting selection and labeling.
void setUserJunctionElevation(HydraulicJunctionEntity& junction, double elevationM);
// Back to automatic elevation (terrain-sampled on terrain runs, 0 on flat runs).
// The cached value is dropped; the next design run fills it again.
void clearUserJunctionElevation(HydraulicJunctionEntity& junction);
// True when the junction carries a hand-entered elevation (flag set and a value).
[[nodiscard]] bool hasUserJunctionElevation(const HydraulicJunctionEntity& junction);

}  // namespace irrigation::core
