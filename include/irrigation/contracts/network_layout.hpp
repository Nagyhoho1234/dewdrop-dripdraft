// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

// Outlet interactive hydraulic coupling (REQ-CALC-002, DEC-03, DEC-05).
struct OutletCouplingState {
    double pressureM = 0.0;
    double flowLh = 0.0;
    double arcDeg = 360.0;
    double radiusM = 0.0;
    double intensityMmh = 0.0;
    bool pressureOutsideRecommended = false;
    std::string warningMessage;
};

[[nodiscard]] Result<OutletCouplingState> evaluateOutletFromPressure(
    const OutletCatalogItem& outletItem,
    const NozzleCatalogItem* nozzle,
    double pressureM,
    double arcDeg);

[[nodiscard]] Result<OutletCouplingState> evaluateOutletFromFlow(
    const OutletCatalogItem& outletItem,
    const NozzleCatalogItem* nozzle,
    double flowLh,
    double arcDeg,
    double currentPressureM);

struct PlacementOptions {
    DefaultSnapBehavior snapBehavior = DefaultSnapBehavior::Connect;
    double snapToleranceM = 0.25;
    bool autoCreateWettedRadius = true;
    bool autoNumberName = true;
};

struct NetworkPlacementResult {
    EntityId placedId = kInvalidEntityId;
    std::vector<EntityId> createdPipeIds;
    std::vector<EntityId> createdJunctionIds;
    std::vector<EntityId> replacedJunctionIds;
    std::vector<Diagnostic> diagnostics;
};

struct LiveFlowSummary {
    bool hasWaterSupply = false;
    double supplyMaxFlowLs = 0.0;
    double connectedZoneFlowLs = 0.0;
    bool exceedsSupply = false;
    std::size_t connectedOutletCount = 0;
};

struct ObjectInfoSummary {
    EntityId uid = kInvalidEntityId;
    EntityType type = EntityType::GeometricPrimitive;
    int connectionCount = 0;
    std::size_t selectedCount = 0;
    double cumulativeLength2dM = 0.0;
    double cumulativeLength3dM = 0.0;
    // Single hydraulic node: its resolved elevation (D-R2-1 shared resolver: user-set,
    // else terrain sample, else 0) and whether it is a hand-entered junction value.
    std::optional<double> elevationM;
    bool elevationUserSet = false;
    double cumulativeAreaM2 = 0.0;
    double cumulativeNominalFlowLs = 0.0;
    PipeNetworkRole pipeRole = PipeNetworkRole::Unclassified;
};

struct SpraylineParams {
    Point2D start;
    Point2D end;
    CatalogItemId catalogPipeId;
    bool computerSized = true;
    bool permanentJunctions = false;
    double pipeLineWidth = 1.0;
    CatalogItemId catalogOutletId;
    CatalogItemId linkedNozzleId;
    CatalogItemId riserId;
    double targetPressureM = 20.0;
    double arcDeg = 360.0;
    double outletSpacingM = 3.0;
    double offsetM = 0.0;
    bool fixedSpacing = true;
    PlacementOptions placement;
};

struct SpraylineResult {
    std::vector<EntityId> outletIds;
    std::vector<EntityId> pipeIds;
    double actualSpacingM = 0.0;
    bool spacingExceeds120PctRadiusWarning = false;
    std::string warningMessage;
};

struct AutoheadParams {
    std::vector<Point2D> polygon;
    CatalogItemId catalogOutletId;
    CatalogItemId linkedNozzleId;
    CatalogItemId riserId;
    double targetPressureM = 20.0;
    double minOverlapPct = 40.0;
    double maxOverlapPct = 60.0;
    bool autoCreateWettedRadius = true;
};

struct AutoheadResult {
    std::vector<EntityId> outletIds;
    double chosenSpacingM = 0.0;
    std::string summary;
    std::vector<std::string> warnings;
};

struct ConnectOutletsParams {
    double maxConnectingPipeLengthM = 500.0;  // spec default: 500 m / 1640.42 ft
    bool matchNearestPipe = true;
    CatalogItemId fallbackPipeId;
    bool computerSized = true;
    double snapToleranceM = 0.25;
    bool permanentJunctions = false;
    double depthM = 0.0;
};

struct ConnectOutletsResult {
    int connectedCount = 0;
    int snappedDirectlyCount = 0;
    int skippedOutOfRangeCount = 0;
    std::vector<EntityId> createdPipeIds;
};

class INetworkLayoutEngine {
public:
    virtual ~INetworkLayoutEngine() = default;

    // Hydraulic point placement with snap connection, inline pipe splitting,
    // and junction auto-hide/replacement.
    virtual Result<NetworkPlacementResult> placeWaterSupply(
        Project& project,
        const WaterSupplyEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placeControlValve(
        Project& project,
        const ControlValveEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placeOutlet(
        Project& project,
        const OutletEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placePump(
        Project& project,
        const PumpEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placeMiscHydraulic(
        Project& project,
        const MiscHydraulicEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placeHydraulicJunction(
        Project& project,
        const HydraulicJunctionEntity& entity,
        const PlacementOptions& opts = {}) const = 0;

    // Pipe segment placement with endpoint snap/junction creation and
    // interior pipe splitting (e.g., Midpoint T-junctions in AT-02).
    virtual Result<NetworkPlacementResult> placePipeSegment(
        Project& project,
        const Point2D& startPt,
        const Point2D& endPt,
        const PipeEntity& prototype,
        const PlacementOptions& opts = {}) const = 0;

    // Topology-preserving rubberband move & delete (AT-03d guard + junction restore).
    virtual Status moveHydraulicEntity(
        Project& project,
        EntityId id,
        const Point2D& delta) const = 0;

    virtual Status deleteHydraulicEntity(
        Project& project,
        EntityId id) const = 0;

    // Graph role classification & connectivity queries.
    virtual void reclassifyPipeRoles(Project& project) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectConnected(
        const Project& project,
        EntityId seedId) const = 0;

    [[nodiscard]] virtual LiveFlowSummary computeLiveFlow(
        const Project& project,
        std::optional<EntityId> componentSeedId = std::nullopt) const = 0;

    [[nodiscard]] virtual ObjectInfoSummary computeObjectInfo(
        const Project& project,
        const std::vector<EntityId>& selection) const = 0;

    // Symbol scaling & wetted-arc editing.
    virtual Status updateBaseDatabaseSymbolSize(
        Project& project,
        double newBaseSizeM,
        bool updateExistingSymbols) const = 0;

    virtual Status updateOutletWettedArc(
        Project& project,
        EntityId outletId,
        double startAngleDeg,
        double includedAngleDeg) const = 0;

    // Transient layout macros & utilities.
    virtual Result<SpraylineResult> placeSprayline(
        Project& project,
        const SpraylineParams& params) const = 0;

    virtual Result<AutoheadResult> placeAutohead(
        Project& project,
        const AutoheadParams& params) const = 0;

    virtual Result<ConnectOutletsResult> connectUnconnectedOutlets(
        Project& project,
        const ConnectOutletsParams& params) const = 0;

    // DEC-18: singleton Water Supply conversion only when no supply exists.
    virtual Result<EntityId> convertGeometryToWaterSupply(
        Project& project,
        EntityId geomEntityId,
        const WaterSupplyEntity& prototype) const = 0;

    // Non-analytical electrical placement (drawing & BOM takeoff).
    virtual Result<NetworkPlacementResult> placeElectricalNode(
        Project& project,
        const EntityVariant& nodeEntity,
        const PlacementOptions& opts = {}) const = 0;

    virtual Result<NetworkPlacementResult> placeWireSegment(
        Project& project,
        const Point2D& startPt,
        const Point2D& endPt,
        const CatalogItemId& catalogWireId,
        const PlacementOptions& opts = {}) const = 0;
};

[[nodiscard]] std::unique_ptr<INetworkLayoutEngine> createNetworkLayoutEngine();

}  // namespace irrigation::core
