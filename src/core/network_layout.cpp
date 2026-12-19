// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/network_layout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <queue>
#include <set>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/validation.hpp"
#include "irrigation/contracts/number_format.hpp"

namespace irrigation::core {

namespace {

constexpr double kZeroLenTol = 1e-6;
constexpr double kInteriorParamTol = 1e-6;
constexpr double kMinArcDeg = 1e-6;
constexpr double kDefaultAutoheadRadiusM = 3.5;

constexpr std::size_t kMaxWaterSupplyDegree = 1;
constexpr std::size_t kMaxJunctionDegree = 4;
constexpr std::size_t kMaxPumpDegree = 2;
constexpr std::size_t kMaxOnlineMiscDegree = 1;
constexpr std::size_t kMaxInlineMiscDegree = 2;
constexpr std::size_t kMaxElectricalJunctionDegree = 4;

double dist2D(const Point2D& a, const Point2D& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

bool isFinitePoint(const Point2D& p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

double normalizeAngle360(double deg) {
    if (!std::isfinite(deg)) {
        return 0.0;
    }
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    if (r >= 360.0) {
        r = 0.0;
    }
    return r;
}

double clampIncludedArcDeg(double deg) {
    return std::clamp(deg, kMinArcDeg, 360.0);
}

// User-facing number text (warnings/summaries): classic-locale formatting, then
// the display decimal separator.
std::string formatDouble(double v) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << v;
    return localizeDecimalPoint(oss.str());
}

struct SegmentProjection {
    Point2D closest;
    double rawT = 0.0;
    double clampedT = 0.0;
    double distance = std::numeric_limits<double>::infinity();
    bool strictlyInterior = false;
};

SegmentProjection projectOntoSegment(const Point2D& p, const Point2D& a, const Point2D& b) {
    SegmentProjection proj;
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double lenSq = dx * dx + dy * dy;
    if (lenSq <= kZeroLenTol * kZeroLenTol) {
        proj.closest = a;
        proj.rawT = 0.0;
        proj.clampedT = 0.0;
        proj.distance = dist2D(p, a);
        proj.strictlyInterior = false;
        return proj;
    }
    const double tRaw = ((p.x - a.x) * dx + (p.y - a.y) * dy) / lenSq;
    const double tClamped = std::clamp(tRaw, 0.0, 1.0);
    proj.rawT = tRaw;
    proj.clampedT = tClamped;
    proj.closest = Point2D{a.x + tClamped * dx, a.y + tClamped * dy};
    proj.distance = dist2D(p, proj.closest);
    proj.strictlyInterior =
        tRaw > kInteriorParamTol && tRaw < 1.0 - kInteriorParamTol &&
        dist2D(proj.closest, a) > kZeroLenTol && dist2D(proj.closest, b) > kZeroLenTol;
    return proj;
}

double polygonAbsArea(const std::vector<Point2D>& verts) {
    std::vector<Point2D> ring = verts;
    if (ring.size() >= 2 && dist2D(ring.front(), ring.back()) <= kZeroLenTol) {
        ring.pop_back();
    }
    const std::size_t n = ring.size();
    if (n < 3) {
        return 0.0;
    }
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const Point2D& a = ring[i];
        const Point2D& b = ring[(i + 1) % n];
        sum += a.x * b.y - b.x * a.y;
    }
    return 0.5 * std::abs(sum);
}

bool pointInOrOnPolygon(const Point2D& p, const std::vector<Point2D>& verts) {
    std::vector<Point2D> ring = verts;
    if (ring.size() >= 2 && dist2D(ring.front(), ring.back()) <= kZeroLenTol) {
        ring.pop_back();
    }
    const std::size_t n = ring.size();
    if (n < 3) {
        return false;
    }
    // Check boundary first
    for (std::size_t i = 0; i < n; ++i) {
        const auto proj = projectOntoSegment(p, ring[i], ring[(i + 1) % n]);
        if (proj.distance <= 1e-9) {
            return true;
        }
    }
    // Standard ray casting
    bool inside = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const Point2D& pi = ring[i];
        const Point2D& pj = ring[j];
        const bool crossesY = (pi.y > p.y) != (pj.y > p.y);
        if (crossesY) {
            const double xIntersect =
                (pj.x - pi.x) * (p.y - pi.y) / (pj.y - pi.y) + pi.x;
            if (p.x < xIntersect) {
                inside = !inside;
            }
        }
    }
    return inside;
}

bool isHydraulicNodeType(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
        case EntityType::HydraulicJunction:
            return true;
        default:
            return false;
    }
}

bool isPointHydraulicItemType(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
            return true;
        default:
            return false;
    }
}

bool isElectricalNodeType(EntityType type) {
    switch (type) {
        case EntityType::Controller:
        case EntityType::Light:
        case EntityType::MiscElectrical:
        case EntityType::ElectricalJunction:
            return true;
        default:
            return false;
    }
}

std::optional<Point2D> getHydraulicNodePosition(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        entity);
}

bool setHydraulicNodePosition(EntityVariant& entity, const Point2D& pos) {
    return std::visit(
        [&](auto& e) -> bool {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                e.position = pos;
                return true;
            } else {
                return false;
            }
        },
        entity);
}

std::optional<Point2D> getElectricalNodePosition(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        entity);
}

bool setElectricalNodePosition(EntityVariant& entity, const Point2D& pos) {
    return std::visit(
        [&](auto& e) -> bool {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                e.position = pos;
                return true;
            } else {
                return false;
            }
        },
        entity);
}

std::optional<double> getNodeElevation(const EntityVariant& entity) {
    if (const auto* j = std::get_if<HydraulicJunctionEntity>(&entity)) {
        return j->elevationM;
    }
    return std::nullopt;
}

const OtherHydraulicCatalogItem* findOtherHydraulic(const CatalogSnapshot& catalog,
                                                    const CatalogItemId& id) {
    for (const auto& item : catalog.otherHydraulics) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const OutletCatalogItem* findCatalogOutlet(const CatalogSnapshot& catalog,
                                           const CatalogItemId& id) {
    for (const auto& item : catalog.outlets) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const NozzleCatalogItem* findCatalogNozzle(const CatalogSnapshot& catalog,
                                           const CatalogItemId& id) {
    for (const auto& item : catalog.nozzles) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

std::vector<EntityId> incidentPipes(const Project& project, EntityId nodeId) {
    std::vector<EntityId> result;
    for (const auto& [id, ent] : project.entities) {
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            if (pipe->startNodeId == nodeId || pipe->endNodeId == nodeId) {
                result.push_back(id);
            }
        }
    }
    return result;
}

std::vector<EntityId> incidentWires(const Project& project, EntityId nodeId) {
    std::vector<EntityId> result;
    for (const auto& [id, ent] : project.entities) {
        if (const auto* wire = std::get_if<WireEntity>(&ent)) {
            if (wire->startNodeId == nodeId || wire->endNodeId == nodeId) {
                result.push_back(id);
            }
        }
    }
    return result;
}

std::pair<EntityId, EntityId> undirectedEdgeKey(EntityId a, EntityId b) {
    return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
}

std::size_t maxDegreeForMiscHydraulic(const Project& project, const CatalogItemId& catalogId) {
    const auto* item = findOtherHydraulic(project.catalog, catalogId);
    if (item != nullptr && item->outlet.isEmpty()) {
        return kMaxOnlineMiscDegree;
    }
    return kMaxInlineMiscDegree;
}

std::size_t maxAllowedHydraulicDegree(const Project& project, EntityId nodeId) {
    const auto* ent = project.findEntity(nodeId);
    if (ent == nullptr) {
        return 0;
    }
    const EntityType type = getEntityType(*ent);
    switch (type) {
        case EntityType::WaterSupply:
            return kMaxWaterSupplyDegree;
        case EntityType::Pump:
            return kMaxPumpDegree;
        case EntityType::MiscHydraulic: {
            const auto& misc = std::get<MiscHydraulicEntity>(*ent);
            return maxDegreeForMiscHydraulic(project, misc.catalogItemId);
        }
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::HydraulicJunction:
        default:
            return kMaxJunctionDegree;
    }
}

bool hasExistingWaterSupply(const Project& project) {
    for (const auto& [_, ent] : project.entities) {
        if (std::holds_alternative<WaterSupplyEntity>(ent)) {
            return true;
        }
    }
    return false;
}

std::string generateUniqueZoneName(const Project& project) {
    std::unordered_set<std::string> used;
    for (const auto& [_, ent] : project.entities) {
        if (const auto* cv = std::get_if<ControlValveEntity>(&ent)) {
            if (!cv->zoneName.empty()) {
                used.insert(cv->zoneName);
            }
        }
    }
    for (int i = 1;; ++i) {
        std::string candidate = "Zone no. " + std::to_string(i);
        if (!used.contains(candidate)) {
            return candidate;
        }
    }
}

EntityId findClosestHydraulicJunction(const Project& project,
                                      const Point2D& pos,
                                      double tol) {
    EntityId bestId = kInvalidEntityId;
    double bestDist = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto* j = std::get_if<HydraulicJunctionEntity>(&ent);
        if (j == nullptr) {
            continue;
        }
        const double d = dist2D(pos, j->position);
        if (d <= tol && d < bestDist - 1e-12) {
            bestDist = d;
            bestId = id;
        }
    }
    return bestId;
}

EntityId findClosestHydraulicNode(const Project& project,
                                  const Point2D& pos,
                                  double tol) {
    EntityId bestId = kInvalidEntityId;
    double bestDist = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto nodePos = getHydraulicNodePosition(ent);
        if (!nodePos.has_value()) {
            continue;
        }
        const double d = dist2D(pos, *nodePos);
        if (d <= tol && d < bestDist - 1e-12) {
            bestDist = d;
            bestId = id;
        }
    }
    return bestId;
}

struct PipeSplitCandidate {
    EntityId pipeId = kInvalidEntityId;
    SegmentProjection proj;
};

PipeSplitCandidate findClosestInteriorPipe(const Project& project,
                                           const Point2D& pos,
                                           double tol) {
    PipeSplitCandidate best;
    best.proj.distance = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto* pipe = std::get_if<PipeEntity>(&ent);
        if (pipe == nullptr) {
            continue;
        }
        const auto* startEnt = project.findEntity(pipe->startNodeId);
        const auto* endEnt = project.findEntity(pipe->endNodeId);
        if (startEnt == nullptr || endEnt == nullptr) {
            continue;
        }
        const auto pA = getHydraulicNodePosition(*startEnt);
        const auto pB = getHydraulicNodePosition(*endEnt);
        if (!pA.has_value() || !pB.has_value()) {
            continue;
        }
        const auto proj = projectOntoSegment(pos, *pA, *pB);
        if (proj.strictlyInterior && proj.distance <= tol &&
            proj.distance < best.proj.distance - 1e-12) {
            best.pipeId = id;
            best.proj = proj;
        }
    }
    return best;
}

std::pair<EntityId, EntityId> splitPipeAtNode(Project& project,
                                              EntityId pipeId,
                                              EntityId splitNodeId) {
    const PipeEntity original = std::get<PipeEntity>(*project.findEntity(pipeId));
    project.entities.erase(pipeId);

    PipeEntity p1 = original;
    p1.base.uid = kInvalidEntityId;
    p1.startNodeId = original.startNodeId;
    p1.endNodeId = splitNodeId;
    p1.hydraulicResult.reset();

    PipeEntity p2 = original;
    p2.base.uid = kInvalidEntityId;
    p2.startNodeId = splitNodeId;
    p2.endNodeId = original.endNodeId;
    p2.hydraulicResult.reset();

    const EntityId id1 = project.addEntity(std::move(p1));
    const EntityId id2 = project.addEntity(std::move(p2));
    return {id1, id2};
}

EntityId findClosestElectricalJunction(const Project& project,
                                       const Point2D& pos,
                                       double tol) {
    EntityId bestId = kInvalidEntityId;
    double bestDist = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto* j = std::get_if<ElectricalJunctionEntity>(&ent);
        if (j == nullptr) {
            continue;
        }
        const double d = dist2D(pos, j->position);
        if (d <= tol && d < bestDist - 1e-12) {
            bestDist = d;
            bestId = id;
        }
    }
    return bestId;
}

EntityId findClosestElectricalNode(const Project& project,
                                   const Point2D& pos,
                                   double tol) {
    EntityId bestId = kInvalidEntityId;
    double bestDist = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto nodePos = getElectricalNodePosition(ent);
        if (!nodePos.has_value()) {
            continue;
        }
        const double d = dist2D(pos, *nodePos);
        if (d <= tol && d < bestDist - 1e-12) {
            bestDist = d;
            bestId = id;
        }
    }
    return bestId;
}

PipeSplitCandidate findClosestInteriorWire(const Project& project,
                                           const Point2D& pos,
                                           double tol) {
    PipeSplitCandidate best;
    best.proj.distance = tol + 1e-12;
    for (const auto& [id, ent] : project.entities) {
        const auto* wire = std::get_if<WireEntity>(&ent);
        if (wire == nullptr) {
            continue;
        }
        const auto* startEnt = project.findEntity(wire->startNodeId);
        const auto* endEnt = project.findEntity(wire->endNodeId);
        if (startEnt == nullptr || endEnt == nullptr) {
            continue;
        }
        const auto pA = getElectricalNodePosition(*startEnt);
        const auto pB = getElectricalNodePosition(*endEnt);
        if (!pA.has_value() || !pB.has_value()) {
            continue;
        }
        const auto proj = projectOntoSegment(pos, *pA, *pB);
        if (proj.strictlyInterior && proj.distance <= tol &&
            proj.distance < best.proj.distance - 1e-12) {
            best.pipeId = id;
            best.proj = proj;
        }
    }
    return best;
}

std::pair<EntityId, EntityId> splitWireAtNode(Project& project,
                                              EntityId wireId,
                                              EntityId splitNodeId) {
    const WireEntity original = std::get<WireEntity>(*project.findEntity(wireId));
    project.entities.erase(wireId);

    WireEntity w1 = original;
    w1.base.uid = kInvalidEntityId;
    w1.startNodeId = original.startNodeId;
    w1.endNodeId = splitNodeId;

    WireEntity w2 = original;
    w2.base.uid = kInvalidEntityId;
    w2.startNodeId = splitNodeId;
    w2.endNodeId = original.endNodeId;

    const EntityId id1 = project.addEntity(std::move(w1));
    const EntityId id2 = project.addEntity(std::move(w2));
    return {id1, id2};
}

double resolveEffectiveArcDeg(const OutletCatalogItem& outletItem, double arcDeg) {
    if (outletItem.arcType == OutletArcType::Fixed) {
        const double def = outletItem.defaultArcDeg > 0.0 ? outletItem.defaultArcDeg : 360.0;
        return clampIncludedArcDeg(def);
    }
    return clampIncludedArcDeg(arcDeg);
}

void checkDemandPressureWindow(const OutletCatalogItem& outletItem,
                               double pressureM,
                               OutletCouplingState& state) {
    if (outletItem.defaultPressureM > 0.0) {
        const double minP =
            outletItem.defaultPressureM * (1.0 - outletItem.pressureToleranceBelowPct / 100.0);
        const double maxP =
            outletItem.defaultPressureM * (1.0 + outletItem.pressureToleranceAbovePct / 100.0);
        if (pressureM < minP - 1e-9 || pressureM > maxP + 1e-9) {
            state.pressureOutsideRecommended = true;
            state.warningMessage = "Operating pressure " + formatDouble(pressureM) +
                                   " m is outside demand point tolerance [" +
                                   formatDouble(minP) + ", " + formatDouble(maxP) + "] m.";
        }
    }
}

void checkNozzlePressureWindow(const NozzleCatalogItem& nozzle,
                               double pressureM,
                               OutletCouplingState& state) {
    if (nozzle.maxPressureM > 0.0 &&
        (pressureM < nozzle.minPressureM - 1e-9 || pressureM > nozzle.maxPressureM + 1e-9)) {
        state.pressureOutsideRecommended = true;
        state.warningMessage = "Operating pressure " + formatDouble(pressureM) +
                               " m is outside nozzle recommended range [" +
                               formatDouble(nozzle.minPressureM) + ", " +
                               formatDouble(nozzle.maxPressureM) + "] m.";
    }
}

double computeNozzleRadius(const NozzleCatalogItem& nozzle, double pressureM) {
    if (pressureM <= 0.0 || !std::isfinite(nozzle.radiusEqA)) {
        return 0.0;
    }
    const double r = (nozzle.radiusEqB == 0.0)
                         ? nozzle.radiusEqA
                         : (nozzle.radiusEqA * std::pow(pressureM, nozzle.radiusEqB));
    return (std::isfinite(r) && r > 0.0) ? r : 0.0;
}

class NetworkLayoutEngine final : public INetworkLayoutEngine {
public:
    Result<NetworkPlacementResult> placeWaterSupply(
        Project& project,
        const WaterSupplyEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Water supply position must be finite.");
        }
        if (hasExistingWaterSupply(project)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::LimitExceeded,
                "Only one water supply is allowed per project.");
        }

        WaterSupplyEntity ws = entity;
        ws.base.uid = kInvalidEntityId;
        if (ws.name.empty() && opts.autoNumberName) {
            ws.name = "Water Supply No 1";
        }
        return placeHydraulicPointCommon(project, ws, ws.position, kMaxWaterSupplyDegree, opts);
    }

    Result<NetworkPlacementResult> placeControlValve(
        Project& project,
        const ControlValveEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Control valve position must be finite.");
        }

        ControlValveEntity cv = entity;
        cv.base.uid = kInvalidEntityId;
        if (cv.zoneName.empty() && opts.autoNumberName) {
            cv.zoneName = generateUniqueZoneName(project);
        }
        return placeHydraulicPointCommon(project, cv, cv.position, kMaxJunctionDegree, opts);
    }

    Result<NetworkPlacementResult> placeOutlet(
        Project& project,
        const OutletEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Outlet position must be finite.");
        }

        OutletEntity outlet = entity;
        outlet.base.uid = kInvalidEntityId;

        if ((outlet.flowLh <= 0.0 || outlet.radiusM <= 0.0 || outlet.intensityMmh <= 0.0) &&
            outlet.targetPressureM > 0.0 && !outlet.catalogOutletId.empty()) {
            const auto* oItem = findCatalogOutlet(project.catalog, outlet.catalogOutletId);
            if (oItem != nullptr) {
                const CatalogItemId nzId = !outlet.linkedNozzleId.empty()
                                               ? outlet.linkedNozzleId
                                               : oItem->defaultNozzleId;
                const auto* nItem =
                    nzId.empty() ? nullptr : findCatalogNozzle(project.catalog, nzId);
                const auto eval = evaluateOutletFromPressure(
                    *oItem, nItem, outlet.targetPressureM, outlet.arcDeg);
                if (eval.ok()) {
                    if (outlet.flowLh <= 0.0) {
                        outlet.flowLh = eval.value->flowLh;
                    }
                    if (outlet.radiusM <= 0.0) {
                        outlet.radiusM = eval.value->radiusM;
                    }
                    if (outlet.intensityMmh <= 0.0) {
                        outlet.intensityMmh = eval.value->intensityMmh;
                    }
                }
            }
        }

        if (opts.autoCreateWettedRadius && !outlet.wettedRadius.has_value()) {
            WettedRadiusArc arc;
            arc.radiusM = outlet.radiusM > 0.0 ? outlet.radiusM : 0.0;
            arc.startAngleDeg = normalizeAngle360(outlet.orientationDeg);
            arc.includedAngleDeg = clampIncludedArcDeg(
                outlet.arcDeg > 0.0 ? outlet.arcDeg : 360.0);
            outlet.wettedRadius = arc;
        }

        auto placedRes = placeHydraulicPointCommon(
            project, outlet, outlet.position, kMaxJunctionDegree, opts);
        if (placedRes.ok()) {
            const auto* placedEnt = project.findEntity(placedRes.value->placedId);
            const auto* placedOutlet =
                placedEnt != nullptr ? std::get_if<OutletEntity>(placedEnt) : nullptr;
            if (placedOutlet != nullptr && placedOutlet->wettedRadius.has_value()) {
                const bool hasArea = std::any_of(
                    project.entities.begin(), project.entities.end(),
                    [](const auto& kv) {
                        return std::holds_alternative<IrrigationAreaEntity>(kv.second);
                    });
                if (hasArea) {
                    createIrrigationAreaEngine()->alignSingleOutletToEnclosingArea(
                        project, placedRes.value->placedId);
                }
            }
        }
        return placedRes;
    }

    Result<NetworkPlacementResult> placePump(
        Project& project,
        const PumpEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Pump position must be finite.");
        }

        PumpEntity pump = entity;
        pump.base.uid = kInvalidEntityId;
        return placeHydraulicPointCommon(project, pump, pump.position, kMaxPumpDegree, opts);
    }

    Result<NetworkPlacementResult> placeMiscHydraulic(
        Project& project,
        const MiscHydraulicEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Misc hydraulic position must be finite.");
        }

        MiscHydraulicEntity misc = entity;
        misc.base.uid = kInvalidEntityId;
        const std::size_t maxDeg = maxDegreeForMiscHydraulic(project, misc.catalogItemId);
        return placeHydraulicPointCommon(project, misc, misc.position, maxDeg, opts);
    }

    Result<NetworkPlacementResult> placeHydraulicJunction(
        Project& project,
        const HydraulicJunctionEntity& entity,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(entity.position)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Hydraulic junction position must be finite.");
        }

        HydraulicJunctionEntity junction = entity;
        junction.base.uid = kInvalidEntityId;
        Point2D pos = junction.position;

        NetworkPlacementResult result;
        if (opts.snapBehavior == DefaultSnapBehavior::SnapToGrid) {
            pos = snapToGrid(pos, project.workspace.gridSpacingX, project.workspace.gridSpacingY,
                             project.workspace.gridOrigin);
            junction.position = pos;
        } else if (opts.snapBehavior == DefaultSnapBehavior::Connect) {
            const EntityId existingJ =
                findClosestHydraulicJunction(project, pos, opts.snapToleranceM);
            if (existingJ != kInvalidEntityId) {
                result.placedId = existingJ;
                return Result<NetworkPlacementResult>::success(std::move(result));
            }
            const auto pipeCand = findClosestInteriorPipe(project, pos, opts.snapToleranceM);
            if (pipeCand.pipeId != kInvalidEntityId) {
                junction.position = pipeCand.proj.closest;
                const EntityId newId = project.addEntity(std::move(junction));
                const auto [p1, p2] = splitPipeAtNode(project, pipeCand.pipeId, newId);
                result.placedId = newId;
                result.createdPipeIds = {p1, p2};
                reclassifyPipeRoles(project);
                return Result<NetworkPlacementResult>::success(std::move(result));
            }
        }

        result.placedId = project.addEntity(std::move(junction));
        reclassifyPipeRoles(project);
        return Result<NetworkPlacementResult>::success(std::move(result));
    }

    Result<NetworkPlacementResult> placePipeSegment(
        Project& project,
        const Point2D& startPt,
        const Point2D& endPt,
        const PipeEntity& prototype,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(startPt) || !isFinitePoint(endPt)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Pipe endpoints must be finite.");
        }

        Point2D pStart = startPt;
        Point2D pEnd = endPt;
        if (opts.snapBehavior == DefaultSnapBehavior::SnapToGrid) {
            pStart = snapToGrid(pStart, project.workspace.gridSpacingX,
                                project.workspace.gridSpacingY, project.workspace.gridOrigin);
            pEnd = snapToGrid(pEnd, project.workspace.gridSpacingX,
                              project.workspace.gridSpacingY, project.workspace.gridOrigin);
        }

        if (dist2D(pStart, pEnd) < kZeroLenTol) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Pipe segment length must be > 0.");
        }

        // Backup for atomic rollback on validation/degree failure.
        const auto savedEntities = project.entities;
        const EntityId savedNextUid = project.nextEntityUid;

        auto rollback = [&]() {
            project.entities = savedEntities;
            project.nextEntityUid = savedNextUid;
        };

        NetworkPlacementResult result;

        auto resolveEndpoint = [&](const Point2D& pt) -> Result<EntityId> {
            if (opts.snapBehavior == DefaultSnapBehavior::Connect) {
                const EntityId snapNode =
                    findClosestHydraulicNode(project, pt, opts.snapToleranceM);
                if (snapNode != kInvalidEntityId) {
                    const std::size_t deg = incidentPipes(project, snapNode).size();
                    const std::size_t maxDeg = maxAllowedHydraulicDegree(project, snapNode);
                    if (deg + 1 > maxDeg) {
                        const auto* ent = project.findEntity(snapNode);
                        const EntityType t = getEntityType(*ent);
                        const ErrorCode code =
                            (t == EntityType::Pump || t == EntityType::MiscHydraulic)
                                ? ErrorCode::TopologicalViolation
                                : ErrorCode::LimitExceeded;
                        return Result<EntityId>::failure(
                            code,
                            "Hydraulic node exceeds maximum pipe connections (" +
                                std::to_string(maxDeg) + ").");
                    }
                    return Result<EntityId>::success(snapNode);
                }

                const auto pipeCand = findClosestInteriorPipe(project, pt, opts.snapToleranceM);
                if (pipeCand.pipeId != kInvalidEntityId) {
                    HydraulicJunctionEntity j;
                    j.position = pipeCand.proj.closest;
                    j.permanent = prototype.permanentJunctions;
                    const EntityId jId = project.addEntity(std::move(j));
                    const auto [p1, p2] = splitPipeAtNode(project, pipeCand.pipeId, jId);
                    result.createdJunctionIds.push_back(jId);
                    result.createdPipeIds.push_back(p1);
                    result.createdPipeIds.push_back(p2);
                    return Result<EntityId>::success(jId);
                }
            }

            HydraulicJunctionEntity j;
            j.position = pt;
            j.permanent = prototype.permanentJunctions;
            const EntityId jId = project.addEntity(std::move(j));
            result.createdJunctionIds.push_back(jId);
            return Result<EntityId>::success(jId);
        };

        auto startRes = resolveEndpoint(pStart);
        if (!startRes.ok()) {
            rollback();
            return Result<NetworkPlacementResult>::failure(startRes.error, startRes.message);
        }

        auto endRes = resolveEndpoint(pEnd);
        if (!endRes.ok()) {
            rollback();
            return Result<NetworkPlacementResult>::failure(endRes.error, endRes.message);
        }

        const auto validator = createProjectValidator();
        const Status canAdd = validator->canAddPipe(project, *startRes.value, *endRes.value);
        if (!canAdd.ok()) {
            rollback();
            return Result<NetworkPlacementResult>::failure(canAdd.error, canAdd.message,
                                                             canAdd.diagnostics);
        }

        PipeEntity pipe = prototype;
        pipe.base.uid = kInvalidEntityId;
        pipe.startNodeId = *startRes.value;
        pipe.endNodeId = *endRes.value;
        pipe.hydraulicResult.reset();

        result.placedId = project.addEntity(std::move(pipe));
        reclassifyPipeRoles(project);
        return Result<NetworkPlacementResult>::success(std::move(result));
    }

    Status moveHydraulicEntity(Project& project,
                               EntityId id,
                               const Point2D& delta) const override {
        if (!isFinitePoint(delta)) {
            return Status::failure(ErrorCode::InvalidArgument, "Move delta must be finite.");
        }

        auto* ent = project.findEntityMutable(id);
        if (ent == nullptr) {
            return Status::failure(ErrorCode::NotFound,
                                   "Entity ID " + std::to_string(id) + " not found.");
        }

        if (auto* pipe = std::get_if<PipeEntity>(ent)) {
            const EntityId startId = pipe->startNodeId;
            const EntityId endId = pipe->endNodeId;
            auto shiftNode = [&](EntityId nid) -> bool {
                auto* nEnt = project.findEntityMutable(nid);
                if (nEnt == nullptr) {
                    return false;
                }
                const auto cur = getHydraulicNodePosition(*nEnt);
                if (!cur.has_value()) {
                    return false;
                }
                return setHydraulicNodePosition(
                    *nEnt, Point2D{cur->x + delta.x, cur->y + delta.y});
            };
            if (!shiftNode(startId)) {
                return Status::failure(ErrorCode::NotFound,
                                       "Pipe start node not found or invalid.");
            }
            if (endId != startId && !shiftNode(endId)) {
                return Status::failure(ErrorCode::NotFound,
                                       "Pipe end node not found or invalid.");
            }
            return Status::success();
        }

        const auto cur = getHydraulicNodePosition(*ent);
        if (!cur.has_value()) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Entity is not a hydraulic node or pipe.");
        }
        setHydraulicNodePosition(*ent, Point2D{cur->x + delta.x, cur->y + delta.y});
        return Status::success();
    }

    Status deleteHydraulicEntity(Project& project, EntityId id) const override {
        const auto validator = createProjectValidator();
        const Status canDel = validator->canDeleteEntity(project, id);
        if (!canDel.ok()) {
            return canDel;
        }

        const auto* ent = project.findEntity(id);
        if (ent == nullptr) {
            return Status::failure(ErrorCode::NotFound,
                                   "Entity ID " + std::to_string(id) + " not found.");
        }

        const EntityType type = getEntityType(*ent);
        if (isPointHydraulicItemType(type)) {
            const auto attached = incidentPipes(project, id);
            const auto pos = getHydraulicNodePosition(*ent);
            if (!attached.empty() && pos.has_value()) {
                HydraulicJunctionEntity restored;
                restored.position = *pos;
                restored.permanent = false;
                const EntityId jId = project.addEntity(std::move(restored));
                for (EntityId pipeId : attached) {
                    if (auto* pEnt = project.findEntityMutable(pipeId)) {
                        auto& pipe = std::get<PipeEntity>(*pEnt);
                        if (pipe.startNodeId == id) {
                            pipe.startNodeId = jId;
                        }
                        if (pipe.endNodeId == id) {
                            pipe.endNodeId = jId;
                        }
                    }
                }
            }
            project.entities.erase(id);
            reclassifyPipeRoles(project);
            return Status::success();
        }

        if (type == EntityType::HydraulicJunction) {
            const auto attached = incidentPipes(project, id);
            if (!attached.empty()) {
                return Status::failure(
                    ErrorCode::TopologicalViolation,
                    "Cannot delete hydraulic junction while pipes are attached.");
            }
            project.entities.erase(id);
            reclassifyPipeRoles(project);
            return Status::success();
        }

        if (type == EntityType::Pipe) {
            const auto& pipe = std::get<PipeEntity>(*ent);
            const EntityId endpoints[2] = {pipe.startNodeId, pipe.endNodeId};
            project.entities.erase(id);

            for (int i = 0; i < 2; ++i) {
                const EntityId ep = endpoints[i];
                if (i == 1 && ep == endpoints[0]) {
                    continue;
                }
                const auto* epEnt = project.findEntity(ep);
                if (epEnt == nullptr) {
                    continue;
                }
                if (const auto* j = std::get_if<HydraulicJunctionEntity>(epEnt)) {
                    if (!j->permanent && incidentPipes(project, ep).empty()) {
                        project.entities.erase(ep);
                    }
                }
            }
            reclassifyPipeRoles(project);
            return Status::success();
        }

        return Status::failure(ErrorCode::InvalidArgument,
                               "Entity is not a hydraulic entity.");
    }

    void reclassifyPipeRoles(Project& project) const override {
        // Reset all pipes to Unclassified and build node -> (pipeId, neighborId) map.
        struct AdjEdge {
            EntityId pipeId;
            EntityId neighborId;
        };
        std::unordered_map<EntityId, std::vector<AdjEdge>> adj;
        std::vector<EntityId> waterSupplies;
        std::vector<EntityId> controlValves;

        for (auto& [id, ent] : project.entities) {
            if (auto* pipe = std::get_if<PipeEntity>(&ent)) {
                pipe->networkRole = PipeNetworkRole::Unclassified;
                adj[pipe->startNodeId].push_back(AdjEdge{id, pipe->endNodeId});
                adj[pipe->endNodeId].push_back(AdjEdge{id, pipe->startNodeId});
            } else if (std::holds_alternative<WaterSupplyEntity>(ent)) {
                waterSupplies.push_back(id);
            } else if (std::holds_alternative<ControlValveEntity>(ent)) {
                controlValves.push_back(id);
            }
        }

        auto isControlValve = [&](EntityId nid) {
            const auto* e = project.findEntity(nid);
            return e != nullptr && std::holds_alternative<ControlValveEntity>(*e);
        };
        auto isWaterSupply = [&](EntityId nid) {
            const auto* e = project.findEntity(nid);
            return e != nullptr && std::holds_alternative<WaterSupplyEntity>(*e);
        };

        // 1. BFS from WaterSupply stopping at ControlValves -> Mainline.
        std::unordered_set<EntityId> mainVisited;
        std::queue<EntityId> q;
        for (EntityId wsId : waterSupplies) {
            if (mainVisited.insert(wsId).second) {
                q.push(wsId);
            }
        }
        while (!q.empty()) {
            const EntityId u = q.front();
            q.pop();
            auto it = adj.find(u);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                auto* pEnt = project.findEntityMutable(edge.pipeId);
                if (pEnt != nullptr) {
                    std::get<PipeEntity>(*pEnt).networkRole = PipeNetworkRole::Mainline;
                }
                if (!isControlValve(edge.neighborId) &&
                    mainVisited.insert(edge.neighborId).second) {
                    q.push(edge.neighborId);
                }
            }
        }

        // 2. BFS from ControlValves into non-Mainline pipes -> Zone.
        std::unordered_set<EntityId> zoneVisited;
        std::queue<EntityId> zq;
        for (EntityId cvId : controlValves) {
            auto it = adj.find(cvId);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                auto* pEnt = project.findEntityMutable(edge.pipeId);
                if (pEnt == nullptr) {
                    continue;
                }
                auto& pipe = std::get<PipeEntity>(*pEnt);
                if (pipe.networkRole == PipeNetworkRole::Mainline) {
                    continue;
                }
                pipe.networkRole = PipeNetworkRole::Zone;
                if (!isControlValve(edge.neighborId) && !isWaterSupply(edge.neighborId) &&
                    zoneVisited.insert(edge.neighborId).second) {
                    zq.push(edge.neighborId);
                }
            }
        }
        while (!zq.empty()) {
            const EntityId u = zq.front();
            zq.pop();
            auto it = adj.find(u);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                auto* pEnt = project.findEntityMutable(edge.pipeId);
                if (pEnt == nullptr) {
                    continue;
                }
                auto& pipe = std::get<PipeEntity>(*pEnt);
                if (pipe.networkRole == PipeNetworkRole::Mainline) {
                    continue;
                }
                pipe.networkRole = PipeNetworkRole::Zone;
                if (!isControlValve(edge.neighborId) && !isWaterSupply(edge.neighborId) &&
                    zoneVisited.insert(edge.neighborId).second) {
                    zq.push(edge.neighborId);
                }
            }
        }
    }

    std::vector<EntityId> selectConnected(const Project& project,
                                          EntityId seedId) const override {
        const auto* seedEnt = project.findEntity(seedId);
        if (seedEnt == nullptr) {
            return {};
        }

        struct AdjEdge {
            EntityId pipeId;
            EntityId neighborId;
        };
        std::unordered_map<EntityId, std::vector<AdjEdge>> adj;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                adj[pipe->startNodeId].push_back(AdjEdge{id, pipe->endNodeId});
                adj[pipe->endNodeId].push_back(AdjEdge{id, pipe->startNodeId});
            }
        }

        std::set<EntityId> resultSet;
        std::unordered_set<EntityId> visitedNodes;
        std::queue<EntityId> q;

        const EntityType seedType = getEntityType(*seedEnt);
        if (seedType == EntityType::Pipe) {
            const auto& pipe = std::get<PipeEntity>(*seedEnt);
            resultSet.insert(seedId);
            if (project.findEntity(pipe.startNodeId) != nullptr &&
                visitedNodes.insert(pipe.startNodeId).second) {
                q.push(pipe.startNodeId);
            }
            if (project.findEntity(pipe.endNodeId) != nullptr &&
                visitedNodes.insert(pipe.endNodeId).second) {
                q.push(pipe.endNodeId);
            }
        } else if (isHydraulicNodeType(seedType)) {
            visitedNodes.insert(seedId);
            q.push(seedId);
        } else {
            return {};
        }

        while (!q.empty()) {
            const EntityId u = q.front();
            q.pop();
            resultSet.insert(u);
            auto it = adj.find(u);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                resultSet.insert(edge.pipeId);
                if (project.findEntity(edge.neighborId) != nullptr &&
                    visitedNodes.insert(edge.neighborId).second) {
                    q.push(edge.neighborId);
                }
            }
        }

        return std::vector<EntityId>(resultSet.begin(), resultSet.end());
    }

    LiveFlowSummary computeLiveFlow(
        const Project& project,
        std::optional<EntityId> componentSeedId) const override {
        LiveFlowSummary summary;

        EntityId wsId = kInvalidEntityId;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* ws = std::get_if<WaterSupplyEntity>(&ent)) {
                summary.hasWaterSupply = true;
                summary.supplyMaxFlowLs = ws->maxFlowLs;
                wsId = id;
                break;
            }
        }

        const EntityId seed =
            componentSeedId.has_value() ? *componentSeedId : wsId;
        if (seed == kInvalidEntityId) {
            return summary;
        }

        const auto connected = selectConnected(project, seed);
        for (EntityId id : connected) {
            const auto* ent = project.findEntity(id);
            if (ent == nullptr) {
                continue;
            }
            if (const auto* outlet = std::get_if<OutletEntity>(ent)) {
                summary.connectedZoneFlowLs += outlet->flowLh / 3600.0;
                ++summary.connectedOutletCount;
            }
        }

        summary.exceedsSupply = summary.hasWaterSupply &&
                                summary.supplyMaxFlowLs > 0.0 &&
                                summary.connectedZoneFlowLs > summary.supplyMaxFlowLs + 1e-12;
        return summary;
    }

    ObjectInfoSummary computeObjectInfo(
        const Project& project,
        const std::vector<EntityId>& selection) const override {
        ObjectInfoSummary summary;
        std::unordered_set<EntityId> seen;
        std::vector<EntityId> validIds;
        for (EntityId id : selection) {
            if (id != kInvalidEntityId && project.findEntity(id) != nullptr &&
                seen.insert(id).second) {
                validIds.push_back(id);
            }
        }

        summary.selectedCount = validIds.size();
        if (validIds.empty()) {
            return summary;
        }

        if (validIds.size() == 1) {
            const EntityId singleId = validIds.front();
            const auto* ent = project.findEntity(singleId);
            summary.uid = singleId;
            summary.type = getEntityType(*ent);
            if (isHydraulicNodeType(summary.type)) {
                summary.connectionCount =
                    static_cast<int>(incidentPipes(project, singleId).size());
                summary.elevationM = getNodeElevation(*ent);
            } else if (isElectricalNodeType(summary.type)) {
                summary.connectionCount =
                    static_cast<int>(incidentWires(project, singleId).size());
            } else if (const auto* pipe = std::get_if<PipeEntity>(ent)) {
                summary.pipeRole = pipe->networkRole;
            }
        }

        for (EntityId id : validIds) {
            const auto* ent = project.findEntity(id);
            if (const auto* pipe = std::get_if<PipeEntity>(ent)) {
                double len2d = 0.0;
                double len3d = 0.0;
                const auto* sEnt = project.findEntity(pipe->startNodeId);
                const auto* eEnt = project.findEntity(pipe->endNodeId);
                if (sEnt != nullptr && eEnt != nullptr) {
                    const auto pA = getHydraulicNodePosition(*sEnt);
                    const auto pB = getHydraulicNodePosition(*eEnt);
                    if (pA.has_value() && pB.has_value()) {
                        len2d = dist2D(*pA, *pB);
                        const auto zA = getNodeElevation(*sEnt);
                        const auto zB = getNodeElevation(*eEnt);
                        const double dz =
                            (zA.has_value() && zB.has_value()) ? (*zB - *zA) : 0.0;
                        len3d = std::hypot(len2d, dz);
                    }
                }
                if (pipe->hydraulicResult.has_value()) {
                    if (pipe->hydraulicResult->length2dM > 0.0) {
                        len2d = pipe->hydraulicResult->length2dM;
                    }
                    if (pipe->hydraulicResult->length3dM > 0.0) {
                        len3d = pipe->hydraulicResult->length3dM;
                    }
                }
                summary.cumulativeLength2dM += len2d;
                summary.cumulativeLength3dM += len3d;
            } else if (const auto* wire = std::get_if<WireEntity>(ent)) {
                const auto* sEnt = project.findEntity(wire->startNodeId);
                const auto* eEnt = project.findEntity(wire->endNodeId);
                if (sEnt != nullptr && eEnt != nullptr) {
                    const auto pA = getElectricalNodePosition(*sEnt);
                    const auto pB = getElectricalNodePosition(*eEnt);
                    if (pA.has_value() && pB.has_value()) {
                        const double len2d = dist2D(*pA, *pB);
                        summary.cumulativeLength2dM += len2d;
                        summary.cumulativeLength3dM += len2d;
                    }
                }
            } else if (const auto* area = std::get_if<IrrigationAreaEntity>(ent)) {
                summary.cumulativeAreaM2 += polygonAbsArea(area->vertices);
            } else if (const auto* outlet = std::get_if<OutletEntity>(ent)) {
                summary.cumulativeNominalFlowLs += outlet->flowLh / 3600.0;
            }
        }

        return summary;
    }

    Status updateBaseDatabaseSymbolSize(Project& project,
                                        double newBaseSizeM,
                                        bool updateExistingSymbols) const override {
        if (!std::isfinite(newBaseSizeM) || newBaseSizeM <= 0.0) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Base database symbol size must be > 0.");
        }

        project.workspace.baseDatabaseSymbolSizeM = newBaseSizeM;
        if (updateExistingSymbols) {
            for (auto& [_, ent] : project.entities) {
                if (auto* ws = std::get_if<WaterSupplyEntity>(&ent)) {
                    ws->symbolSize = std::clamp(ws->symbolSize, 1, 10);
                } else if (auto* j = std::get_if<HydraulicJunctionEntity>(&ent)) {
                    j->symbolSize = std::clamp(j->symbolSize, 1, 10);
                }
            }
        }
        return Status::success();
    }

    Status updateOutletWettedArc(Project& project,
                                 EntityId outletId,
                                 double startAngleDeg,
                                 double includedAngleDeg) const override {
        if (!std::isfinite(startAngleDeg) || !std::isfinite(includedAngleDeg)) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Wetted arc angles must be finite.");
        }

        auto* ent = project.findEntityMutable(outletId);
        if (ent == nullptr) {
            return Status::failure(ErrorCode::NotFound,
                                   "Outlet entity ID " + std::to_string(outletId) +
                                       " not found.");
        }
        auto* outlet = std::get_if<OutletEntity>(ent);
        if (outlet == nullptr) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Entity is not an outlet.");
        }

        const double normStart = normalizeAngle360(startAngleDeg);
        const double clampedIncluded = clampIncludedArcDeg(includedAngleDeg);
        const double oldArc = outlet->arcDeg > 0.0 ? outlet->arcDeg : 360.0;

        outlet->arcDeg = clampedIncluded;
        outlet->orientationDeg = normStart;

        if (!outlet->wettedRadius.has_value()) {
            WettedRadiusArc arc;
            arc.radiusM = outlet->radiusM;
            arc.startAngleDeg = normStart;
            arc.includedAngleDeg = clampedIncluded;
            outlet->wettedRadius = arc;
        } else {
            outlet->wettedRadius->startAngleDeg = normStart;
            outlet->wettedRadius->includedAngleDeg = clampedIncluded;
        }

        const auto* oItem = findCatalogOutlet(project.catalog, outlet->catalogOutletId);
        if (oItem != nullptr && oItem->arcType == OutletArcType::Matched) {
            outlet->flowLh *= (clampedIncluded / oldArc);
        }

        if (outlet->radiusM > 0.0 && outlet->flowLh > 0.0) {
            outlet->intensityMmh = computeSingleOutletIntensityMmh(
                outlet->flowLh, outlet->radiusM, clampedIncluded);
        }

        return Status::success();
    }

    Result<SpraylineResult> placeSprayline(
        Project& project,
        const SpraylineParams& params) const override {
        if (!isFinitePoint(params.start) || !isFinitePoint(params.end) ||
            !std::isfinite(params.outletSpacingM) || !std::isfinite(params.offsetM)) {
            return Result<SpraylineResult>::failure(
                ErrorCode::InvalidArgument, "Sprayline parameters must be finite.");
        }
        if (params.outletSpacingM <= 0.0) {
            return Result<SpraylineResult>::failure(
                ErrorCode::InvalidArgument, "Sprayline outlet spacing must be > 0.");
        }
        if (params.offsetM < 0.0) {
            return Result<SpraylineResult>::failure(
                ErrorCode::InvalidArgument, "Sprayline offset must be >= 0.");
        }

        const double totalLen = dist2D(params.start, params.end);
        if (totalLen <= params.offsetM + kZeroLenTol) {
            return Result<SpraylineResult>::failure(
                ErrorCode::InvalidArgument,
                "Sprayline length must be greater than offset.");
        }

        // Compute outlet evaluation from catalog if available.
        double flowLh = 0.0;
        double radiusM = 0.0;
        double intensityMmh = 0.0;
        double effArcDeg = clampIncludedArcDeg(params.arcDeg > 0.0 ? params.arcDeg : 360.0);

        const auto* oItem = findCatalogOutlet(project.catalog, params.catalogOutletId);
        if (oItem != nullptr) {
            const CatalogItemId nzId = !params.linkedNozzleId.empty()
                                           ? params.linkedNozzleId
                                           : oItem->defaultNozzleId;
            const auto* nItem =
                nzId.empty() ? nullptr : findCatalogNozzle(project.catalog, nzId);
            const auto eval = evaluateOutletFromPressure(
                *oItem, nItem, params.targetPressureM, params.arcDeg);
            if (eval.ok()) {
                flowLh = eval.value->flowLh;
                radiusM = eval.value->radiusM;
                intensityMmh = eval.value->intensityMmh;
                effArcDeg = eval.value->arcDeg;
            }
        }

        const double ux = (params.end.x - params.start.x) / totalLen;
        const double uy = (params.end.y - params.start.y) / totalLen;

        std::vector<Point2D> points;
        double actualSpacing = params.outletSpacingM;

        if (params.fixedSpacing) {
            for (double d = params.offsetM; d <= totalLen + 1e-6; d += params.outletSpacingM) {
                points.push_back(
                    Point2D{params.start.x + d * ux, params.start.y + d * uy});
            }
        } else {
            const double remaining = totalLen - params.offsetM;
            const int k = std::max(
                1, static_cast<int>(std::llround(remaining / params.outletSpacingM)));
            actualSpacing = remaining / static_cast<double>(k);
            for (int i = 0; i <= k; ++i) {
                const double d = params.offsetM + static_cast<double>(i) * actualSpacing;
                points.push_back(
                    Point2D{params.start.x + d * ux, params.start.y + d * uy});
            }
        }

        if (points.empty()) {
            return Result<SpraylineResult>::failure(
                ErrorCode::InvalidArgument, "Sprayline produced zero outlets.");
        }

        SpraylineResult result;
        result.actualSpacingM = actualSpacing;

        for (const Point2D& pt : points) {
            OutletEntity outlet;
            outlet.position = pt;
            outlet.catalogOutletId = params.catalogOutletId;
            outlet.linkedNozzleId = params.linkedNozzleId;
            outlet.riserId = params.riserId;
            outlet.targetPressureM = params.targetPressureM;
            outlet.flowLh = flowLh;
            outlet.arcDeg = effArcDeg;
            outlet.radiusM = radiusM;
            outlet.intensityMmh = intensityMmh;

            auto placed = placeOutlet(project, outlet, params.placement);
            if (!placed.ok()) {
                return Result<SpraylineResult>::failure(placed.error, placed.message,
                                                        placed.diagnostics);
            }
            result.outletIds.push_back(placed.value->placedId);
        }

        PlacementOptions pipeOpts = params.placement;
        pipeOpts.snapBehavior = DefaultSnapBehavior::Connect;
        pipeOpts.snapToleranceM = std::max(params.placement.snapToleranceM, 1e-3);

        PipeEntity proto;
        proto.catalogPipeId = params.catalogPipeId;
        proto.computerSized = params.computerSized;
        proto.permanentJunctions = params.permanentJunctions;
        proto.lineWidth = params.pipeLineWidth;

        // Pipe path: outlets plus leading (start -> first outlet) and trailing
        // (last outlet -> clicked end) pieces when the outlets don't reach them (ง8.2).
        std::vector<Point2D> pipePath;
        pipePath.reserve(points.size() + 2);
        if (dist2D(params.start, points.front()) > kZeroLenTol) {
            pipePath.push_back(params.start);
        }
        pipePath.insert(pipePath.end(), points.begin(), points.end());
        if (dist2D(points.back(), params.end) > kZeroLenTol) {
            pipePath.push_back(params.end);
        }

        for (std::size_t i = 0; i + 1 < pipePath.size(); ++i) {
            auto seg = placePipeSegment(project, pipePath[i], pipePath[i + 1], proto, pipeOpts);
            if (!seg.ok()) {
                return Result<SpraylineResult>::failure(seg.error, seg.message,
                                                        seg.diagnostics);
            }
            result.pipeIds.push_back(seg.value->placedId);
        }

        if (radiusM > 0.0 && actualSpacing > 1.2 * radiusM + 1e-9) {
            result.spacingExceeds120PctRadiusWarning = true;
            result.warningMessage =
                "Sprayline outlet spacing (" + formatDouble(actualSpacing) +
                " m) exceeds 120% of outlet wetted radius (" +
                formatDouble(1.2 * radiusM) + " m).";
        }

        return Result<SpraylineResult>::success(std::move(result));
    }

    Result<AutoheadResult> placeAutohead(
        Project& project,
        const AutoheadParams& params) const override {
        if (params.polygon.size() < 3) {
            return Result<AutoheadResult>::failure(
                ErrorCode::InvalidArgument,
                "Autohead polygon must contain at least 3 vertices.");
        }

        for (const auto& pt : params.polygon) {
            if (!isFinitePoint(pt) || std::abs(pt.x) > 1e9 || std::abs(pt.y) > 1e9) {
                return Result<AutoheadResult>::failure(
                    ErrorCode::InvalidArgument,
                    "Autohead polygon vertices must be finite and within +/-1e9 m.");
            }
        }
        if (!std::isfinite(params.minOverlapPct) || !std::isfinite(params.maxOverlapPct)) {
            return Result<AutoheadResult>::failure(
                ErrorCode::InvalidArgument, "Autohead spacing limits must be finite.");
        }

        // Clean ring (remove duplicate closing vertex and zero-length consecutive points).
        std::vector<Point2D> ring;
        ring.reserve(params.polygon.size());
        for (const auto& pt : params.polygon) {
            if (ring.empty() || std::hypot(pt.x - ring.back().x, pt.y - ring.back().y) > 1e-6) {
                ring.push_back(pt);
            }
        }
        if (ring.size() > 1 &&
            std::hypot(ring.front().x - ring.back().x, ring.front().y - ring.back().y) <= 1e-6) {
            ring.pop_back();
        }
        if (ring.size() < 3) {
            return Result<AutoheadResult>::failure(
                ErrorCode::InvalidArgument,
                "Autohead polygon must contain at least 3 distinct vertices.");
        }

        double radiusM = kDefaultAutoheadRadiusM;
        double baseFlowLh = 0.0;
        double baseArcDeg = 360.0;
        double baseIntensityMmh = 0.0;
        OutletArcType arcType = OutletArcType::Fixed;

        const auto* oItem = findCatalogOutlet(project.catalog, params.catalogOutletId);
        if (oItem != nullptr) {
            arcType = oItem->arcType;
            const CatalogItemId nzId = !params.linkedNozzleId.empty()
                                           ? params.linkedNozzleId
                                           : oItem->defaultNozzleId;
            const auto* nItem =
                nzId.empty() ? nullptr : findCatalogNozzle(project.catalog, nzId);
            const auto eval = evaluateOutletFromPressure(
                *oItem, nItem, params.targetPressureM, oItem->defaultArcDeg);
            if (eval.ok()) {
                if (eval.value->radiusM > 0.0) {
                    radiusM = eval.value->radiusM;
                }
                baseFlowLh = eval.value->flowLh;
                baseArcDeg = (eval.value->arcDeg > 0.0) ? eval.value->arcDeg : 360.0;
                baseIntensityMmh = eval.value->intensityMmh;
            }
        }

        // METHODS_AND_ALGORITHMS.md ยง8.1: Autohead Spacing Limits (%) are
        // percentages of wetted DIAMETER (2 * R), where 50% = 1.00 * R (head-to-head).
        const double rawMin = std::min(params.minOverlapPct, params.maxOverlapPct);
        const double rawMax = std::max(params.minOverlapPct, params.maxOverlapPct);
        const double minPct = std::clamp(rawMin, 1.0, 100.0);
        const double maxPct = std::clamp(rawMax, minPct, 100.0);
        const double sMin = std::max(0.1 * radiusM, (minPct / 100.0) * (2.0 * radiusM));
        const double sMax = std::max(sMin, (maxPct / 100.0) * (2.0 * radiusM));
        const double sTarget = 0.5 * (sMin + sMax);

        // Compute signed area to identify CCW vs CW winding for inward normals.
        double signedArea2 = 0.0;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const Point2D& a = ring[i];
            const Point2D& b = ring[(i + 1) % ring.size()];
            signedArea2 += (a.x * b.y - b.x * a.y);
        }
        const double windingSign = (signedArea2 >= 0.0) ? 1.0 : -1.0;

        auto normAngle360 = [](double deg) -> double {
            double a = std::fmod(deg, 360.0);
            if (a < 0.0) a += 360.0;
            return a;
        };

        struct AutoheadCandidate {
            Point2D pos;
            double startDeg = 0.0;
            double interiorArcDeg = 360.0;
        };

        std::vector<AutoheadCandidate> candidates;
        AutoheadResult result;
        result.chosenSpacingM = sTarget;

        constexpr double kPi = 3.14159265358979323846;
        constexpr double kRadToDeg = 180.0 / kPi;

        const std::size_t rn = ring.size();
        // 1. Perimeter-first placement: vertices + equal-interval edge division in [sMin, sMax].
        for (std::size_t i = 0; i < rn; ++i) {
            const Point2D& prev = ring[(i + rn - 1) % rn];
            const Point2D& cur = ring[i];
            const Point2D& next = ring[(i + 1) % rn];

            // Vertex interior arc and orientation.
            const double dx1 = prev.x - cur.x;
            const double dy1 = prev.y - cur.y;
            const double dx2 = next.x - cur.x;
            const double dy2 = next.y - cur.y;
            const double ang1 = normAngle360(std::atan2(dy1, dx1) * kRadToDeg);
            const double ang2 = normAngle360(std::atan2(dy2, dx2) * kRadToDeg);
            double sweepDeg = (windingSign >= 0.0) ? normAngle360(ang1 - ang2)
                                                   : normAngle360(ang2 - ang1);
            if (sweepDeg < 1.0) sweepDeg = 360.0;
            const double startDeg = (windingSign >= 0.0) ? ang2 : ang1;
            candidates.push_back(AutoheadCandidate{cur, startDeg, sweepDeg});

            // Edge division between cur and next.
            const double ex = next.x - cur.x;
            const double ey = next.y - cur.y;
            const double edgeLen = std::hypot(ex, ey);
            if (edgeLen <= 1e-6) {
                continue;
            }
            const int nLo = std::max(1, static_cast<int>(std::ceil(edgeLen / sMax - 1e-9)));
            const int nHiRaw = static_cast<int>(std::floor(edgeLen / sMin + 1e-9));
            int bestN = 1;
            if (nHiRaw >= 1 && nLo <= nHiRaw) {
                double bestDiff = std::numeric_limits<double>::infinity();
                for (int n = nLo; n <= nHiRaw; ++n) {
                    const double sp = edgeLen / static_cast<double>(n);
                    const double diff = std::abs(sp - sTarget);
                    if (diff < bestDiff) {
                        bestDiff = diff;
                        bestN = n;
                    }
                }
            } else {
                // Infeasible: pick the integer n whose spacing is closest to [sMin, sMax].
                auto gap = [&](int n) {
                    const double sp = edgeLen / static_cast<double>(n);
                    return sp < sMin ? sMin - sp : (sp > sMax ? sp - sMax : 0.0);
                };
                const int nA = std::max(1, nHiRaw);
                const int nB = nLo;
                bestN = (gap(nA) <= gap(nB)) ? nA : nB;
                result.warnings.push_back(
                    "Cannot correctly space selected sprinkler along area edge " +
                    std::to_string(i + 1) + " (length " + formatDouble(edgeLen) +
                    " m; limits [" + formatDouble(sMin) + ", " + formatDouble(sMax) +
                    "] m); using " + std::to_string(bestN) + " interval(s) at " +
                    formatDouble(edgeLen / static_cast<double>(bestN)) + " m.");
            }

            // Inward direction for edge outlets runs from edge tangent (next-cur) into polygon.
            const double edgeStartDeg =
                normAngle360(std::atan2(ey, ex) * kRadToDeg +
                             ((windingSign >= 0.0) ? 0.0 : -180.0));
            for (int k = 1; k < bestN; ++k) {
                const double t = static_cast<double>(k) / static_cast<double>(bestN);
                candidates.push_back(AutoheadCandidate{
                    Point2D{cur.x + t * ex, cur.y + t * ey}, edgeStartDeg, 180.0});
            }
        }

        // 2. Interior grid fill (skipping points within 0.5 * sMin of existing placed heads).
        double minX = ring[0].x;
        double maxX = ring[0].x;
        double minY = ring[0].y;
        double maxY = ring[0].y;
        for (const auto& pt : ring) {
            minX = std::min(minX, pt.x);
            maxX = std::max(maxX, pt.x);
            minY = std::min(minY, pt.y);
            maxY = std::max(maxY, pt.y);
        }
        const double minClearance = 0.5 * sMin;
        const double gridCells = ((maxX - minX) / sTarget + 1.0) * ((maxY - minY) / sTarget + 1.0);
        if (!(gridCells <= 4.0e6)) {
            return Result<AutoheadResult>::failure(
                ErrorCode::LimitExceeded,
                "Autohead interior fill would exceed the grid capacity; reduce the area or "
                "increase the head radius.");
        }
        auto edgeDistance = [&](const Point2D& pt) {
            double d = std::numeric_limits<double>::infinity();
            for (std::size_t i = 0; i < rn; ++i) {
                d = std::min(d, projectOntoSegment(pt, ring[i], ring[(i + 1) % rn]).distance);
            }
            return d;
        };
        for (double y = minY; y <= maxY + 1e-9; y += sTarget) {
            for (double x = minX; x <= maxX + 1e-9; x += sTarget) {
                const Point2D pt{x, y};
                if (!pointInOrOnPolygon(pt, ring)) {
                    continue;
                }
                // Interior heads keep 0.5*sMin clearance from every edge (ง8.1).
                if (edgeDistance(pt) < minClearance - 1e-9) {
                    continue;
                }
                bool tooClose = false;
                for (const auto& existing : candidates) {
                    if (std::hypot(pt.x - existing.pos.x, pt.y - existing.pos.y) <
                        minClearance - 1e-9) {
                        tooClose = true;
                        break;
                    }
                }
                if (!tooClose) {
                    candidates.push_back(AutoheadCandidate{pt, 0.0, 360.0});
                }
            }
        }

        // 3. Place outlets with precipitation-rate-matched arc and flow.
        PlacementOptions placeOpts;
        placeOpts.snapBehavior = DefaultSnapBehavior::Place;
        placeOpts.autoCreateWettedRadius = params.autoCreateWettedRadius;
        placeOpts.autoNumberName = true;

        const double fullCircleFlowLh =
            (baseArcDeg > 1e-6) ? (baseFlowLh * (360.0 / baseArcDeg)) : baseFlowLh;

        for (const auto& cand : candidates) {
            double outArcDeg = baseArcDeg;
            double outFlowLh = baseFlowLh;
            double outOrientDeg = cand.startDeg;

            if (arcType == OutletArcType::Variable) {
                outArcDeg = std::clamp(cand.interiorArcDeg, 1.0, 360.0);
                outFlowLh = fullCircleFlowLh * (outArcDeg / 360.0);
            } else if (arcType == OutletArcType::Matched) {
                // Snap to nearest standard matched arc (90/180/270/360) for precipitation matching.
                double matched = 360.0;
                double bestDiff = std::numeric_limits<double>::infinity();
                for (double stdArc : {90.0, 180.0, 270.0, 360.0}) {
                    const double d = std::abs(stdArc - cand.interiorArcDeg);
                    if (d < bestDiff) {
                        bestDiff = d;
                        matched = stdArc;
                    }
                }
                outArcDeg = matched;
                outFlowLh = fullCircleFlowLh * (outArcDeg / 360.0);
                const double bisector = normAngle360(cand.startDeg + 0.5 * cand.interiorArcDeg);
                outOrientDeg = normAngle360(bisector - 0.5 * outArcDeg);
            } else {
                // Fixed arc: preserve catalog arcDeg and flowLh, center on inward bisector.
                const double bisector = normAngle360(cand.startDeg + 0.5 * cand.interiorArcDeg);
                outOrientDeg = normAngle360(bisector - 0.5 * outArcDeg);
            }

            const double sectorAreaM2 =
                kPi * radiusM * radiusM * (std::max(1.0, outArcDeg) / 360.0);
            const double outIntensity =
                (sectorAreaM2 > 1e-9 && outFlowLh > 0.0) ? (outFlowLh / sectorAreaM2)
                                                         : baseIntensityMmh;

            OutletEntity outlet;
            outlet.position = cand.pos;
            outlet.catalogOutletId = params.catalogOutletId;
            outlet.linkedNozzleId = params.linkedNozzleId;
            outlet.riserId = params.riserId;
            outlet.targetPressureM = params.targetPressureM;
            outlet.flowLh = outFlowLh;
            outlet.arcDeg = outArcDeg;
            outlet.orientationDeg = outOrientDeg;
            outlet.radiusM = radiusM;
            outlet.intensityMmh = outIntensity;

            auto placed = placeOutlet(project, outlet, placeOpts);
            if (!placed.ok()) {
                return Result<AutoheadResult>::failure(placed.error, placed.message,
                                                       placed.diagnostics);
            }
            result.outletIds.push_back(placed.value->placedId);
        }

        result.summary = "Placed " + std::to_string(result.outletIds.size()) +
                         " outlets at " + formatDouble(sTarget) + " m target spacing (" +
                         formatDouble(sMin) + "-" + formatDouble(sMax) + " m limits).";
        return Result<AutoheadResult>::success(std::move(result));
    }

    Result<ConnectOutletsResult> connectUnconnectedOutlets(
        Project& project,
        const ConnectOutletsParams& params) const override {
        std::vector<EntityId> unconnectedOutlets;
        for (const auto& [id, ent] : project.entities) {
            if (std::holds_alternative<OutletEntity>(ent) &&
                incidentPipes(project, id).empty()) {
                unconnectedOutlets.push_back(id);
            }
        }

        ConnectOutletsResult result;
        for (EntityId outId : unconnectedOutlets) {
            const auto* outEnt = project.findEntity(outId);
            if (outEnt == nullptr) {
                continue;
            }
            const Point2D outPos = std::get<OutletEntity>(*outEnt).position;

            EntityId bestPipeId = kInvalidEntityId;
            SegmentProjection bestProj;
            for (const auto& [id, ent] : project.entities) {
                const auto* pipe = std::get_if<PipeEntity>(&ent);
                if (pipe == nullptr) {
                    continue;
                }
                const auto* sEnt = project.findEntity(pipe->startNodeId);
                const auto* eEnt = project.findEntity(pipe->endNodeId);
                if (sEnt == nullptr || eEnt == nullptr) {
                    continue;
                }
                const auto pA = getHydraulicNodePosition(*sEnt);
                const auto pB = getHydraulicNodePosition(*eEnt);
                if (!pA.has_value() || !pB.has_value()) {
                    continue;
                }
                const auto proj = projectOntoSegment(outPos, *pA, *pB);
                if (proj.distance < bestProj.distance - 1e-12) {
                    bestProj = proj;
                    bestPipeId = id;
                }
            }

            if (bestPipeId == kInvalidEntityId) {
                ++result.skippedOutOfRangeCount;
                continue;
            }

            bool directSnapFailed = false;
            if (bestProj.distance <= params.snapToleranceM) {
                bool snapped = false;
                if (bestProj.strictlyInterior) {
                    setHydraulicNodePosition(*project.findEntityMutable(outId),
                                             bestProj.closest);
                    const auto [p1, p2] = splitPipeAtNode(project, bestPipeId, outId);
                    result.createdPipeIds.push_back(p1);
                    result.createdPipeIds.push_back(p2);
                    snapped = true;
                } else {
                    const auto& bestPipe =
                        std::get<PipeEntity>(*project.findEntity(bestPipeId));
                    const EntityId targetNode =
                        (bestProj.clampedT <= 0.5) ? bestPipe.startNodeId
                                                   : bestPipe.endNodeId;
                    const auto* targetEnt = project.findEntity(targetNode);
                    if (targetEnt != nullptr &&
                        std::holds_alternative<HydraulicJunctionEntity>(*targetEnt)) {
                        const auto& j = std::get<HydraulicJunctionEntity>(*targetEnt);
                        const auto attached = incidentPipes(project, targetNode);
                        if (attached.size() <= kMaxJunctionDegree) {
                            setHydraulicNodePosition(*project.findEntityMutable(outId),
                                                     j.position);
                            for (EntityId pid : attached) {
                                auto& p =
                                    std::get<PipeEntity>(*project.findEntityMutable(pid));
                                if (p.startNodeId == targetNode) {
                                    p.startNodeId = outId;
                                }
                                if (p.endNodeId == targetNode) {
                                    p.endNodeId = outId;
                                }
                            }
                            project.entities.erase(targetNode);
                            snapped = true;
                        }
                    }
                }
                if (snapped) {
                    ++result.snappedDirectlyCount;
                    reclassifyPipeRoles(project);
                    continue;
                }
                // Pipe end is a non-junction node (or a full junction): cannot merge,
                // so connect with a short stub pipe instead of skipping the outlet.
                directSnapFailed = true;
            }

            if (bestProj.distance <= params.maxConnectingPipeLengthM) {
                const auto& bestPipe =
                    std::get<PipeEntity>(*project.findEntity(bestPipeId));
                PipeEntity proto;
                proto.catalogPipeId =
                    params.matchNearestPipe ? bestPipe.catalogPipeId : params.fallbackPipeId;
                proto.computerSized =
                    params.matchNearestPipe ? bestPipe.computerSized : params.computerSized;
                proto.permanentJunctions =
                    params.matchNearestPipe ? bestPipe.permanentJunctions : params.permanentJunctions;
                proto.lineWidth = bestPipe.lineWidth;
                if (!params.matchNearestPipe && params.depthM > 0.0) {
                    std::ostringstream doss;
                    doss.imbue(std::locale::classic());
                    doss << "DEPTH=" << params.depthM;
                    proto.base.userAttributes = doss.str();
                }

                PlacementOptions pipeOpts;
                pipeOpts.snapBehavior = DefaultSnapBehavior::Connect;
                // Stub endpoints sit within snap tolerance of each other; shrink the snap so
                // they attach to their own nodes instead of collapsing into one.
                pipeOpts.snapToleranceM =
                    directSnapFailed ? std::min(params.snapToleranceM, 1e-6) : params.snapToleranceM;
                pipeOpts.autoCreateWettedRadius = false;
                pipeOpts.autoNumberName = false;

                auto seg = placePipeSegment(project, outPos, bestProj.closest, proto, pipeOpts);
                if (seg.ok()) {
                    ++result.connectedCount;
                    result.createdPipeIds.push_back(seg.value->placedId);
                    for (EntityId splitId : seg.value->createdPipeIds) {
                        result.createdPipeIds.push_back(splitId);
                    }
                } else {
                    ++result.skippedOutOfRangeCount;
                }
                continue;
            }

            ++result.skippedOutOfRangeCount;
        }

        return Result<ConnectOutletsResult>::success(std::move(result));
    }

    Result<EntityId> convertGeometryToWaterSupply(
        Project& project,
        EntityId geomEntityId,
        const WaterSupplyEntity& prototype) const override {
        if (hasExistingWaterSupply(project)) {
            return Result<EntityId>::failure(
                ErrorCode::LimitExceeded,
                "Cannot convert to water supply: a water supply already exists (DEC-18).");
        }

        const auto* ent = project.findEntity(geomEntityId);
        if (ent == nullptr) {
            return Result<EntityId>::failure(
                ErrorCode::NotFound,
                "Geometry entity ID " + std::to_string(geomEntityId) + " not found.");
        }

        const auto* geom = std::get_if<GeometricPrimitiveEntity>(ent);
        if (geom == nullptr) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Entity is not a geometric primitive.");
        }

        if (geom->kind != GeometricPrimitiveKind::Point &&
            geom->kind != GeometricPrimitiveKind::Symbol &&
            geom->kind != GeometricPrimitiveKind::Circle) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Only Point, Symbol, or Circle geometry can be converted to Water Supply.");
        }

        if (geom->points.empty()) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Geometric primitive has no position point.");
        }

        const EntityVariant savedGeom = *ent;
        WaterSupplyEntity ws = prototype;
        ws.position = geom->points[0];
        ws.base.uid = kInvalidEntityId;

        project.entities.erase(geomEntityId);

        PlacementOptions opts;
        opts.snapBehavior = DefaultSnapBehavior::Connect;
        opts.autoNumberName = true;
        auto placed = placeWaterSupply(project, ws, opts);
        if (!placed.ok()) {
            project.entities.insert_or_assign(geomEntityId, savedGeom);
            return Result<EntityId>::failure(placed.error, placed.message,
                                             placed.diagnostics);
        }
        return Result<EntityId>::success(placed.value->placedId);
    }

    Result<NetworkPlacementResult> placeElectricalNode(
        Project& project,
        const EntityVariant& nodeEntity,
        const PlacementOptions& opts) const override {
        const EntityType type = getEntityType(nodeEntity);
        if (!isElectricalNodeType(type)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument,
                "Entity is not an electrical node type.");
        }

        EntityVariant node = nodeEntity;
        getEntityBaseMutable(node).uid = kInvalidEntityId;
        auto posOpt = getElectricalNodePosition(node);
        if (!posOpt.has_value() || !isFinitePoint(*posOpt)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument,
                "Electrical node position must be finite.");
        }
        Point2D pos = *posOpt;

        NetworkPlacementResult result;
        if (opts.snapBehavior == DefaultSnapBehavior::SnapToGrid) {
            pos = snapToGrid(pos, project.workspace.gridSpacingX, project.workspace.gridSpacingY,
                             project.workspace.gridOrigin);
            setElectricalNodePosition(node, pos);
            result.placedId = project.addEntity(std::move(node));
            return Result<NetworkPlacementResult>::success(std::move(result));
        }

        if (opts.snapBehavior == DefaultSnapBehavior::Connect) {
            if (type != EntityType::ElectricalJunction) {
                const EntityId jId =
                    findClosestElectricalJunction(project, pos, opts.snapToleranceM);
                if (jId != kInvalidEntityId) {
                    const Point2D jPos =
                        std::get<ElectricalJunctionEntity>(*project.findEntity(jId)).position;
                    const auto attached = incidentWires(project, jId);
                    setElectricalNodePosition(node, jPos);
                    const EntityId newId = project.addEntity(std::move(node));
                    for (EntityId wid : attached) {
                        auto& w = std::get<WireEntity>(*project.findEntityMutable(wid));
                        if (w.startNodeId == jId) {
                            w.startNodeId = newId;
                        }
                        if (w.endNodeId == jId) {
                            w.endNodeId = newId;
                        }
                    }
                    project.entities.erase(jId);
                    result.placedId = newId;
                    result.replacedJunctionIds.push_back(jId);
                    return Result<NetworkPlacementResult>::success(std::move(result));
                }
            } else {
                const EntityId existingJ =
                    findClosestElectricalJunction(project, pos, opts.snapToleranceM);
                if (existingJ != kInvalidEntityId) {
                    result.placedId = existingJ;
                    return Result<NetworkPlacementResult>::success(std::move(result));
                }
            }

            const auto wireCand = findClosestInteriorWire(project, pos, opts.snapToleranceM);
            if (wireCand.pipeId != kInvalidEntityId) {
                setElectricalNodePosition(node, wireCand.proj.closest);
                const EntityId newId = project.addEntity(std::move(node));
                const auto [w1, w2] = splitWireAtNode(project, wireCand.pipeId, newId);
                result.placedId = newId;
                result.createdPipeIds = {w1, w2};
                return Result<NetworkPlacementResult>::success(std::move(result));
            }
        }

        result.placedId = project.addEntity(std::move(node));
        return Result<NetworkPlacementResult>::success(std::move(result));
    }

    Result<NetworkPlacementResult> placeWireSegment(
        Project& project,
        const Point2D& startPt,
        const Point2D& endPt,
        const CatalogItemId& catalogWireId,
        const PlacementOptions& opts) const override {
        if (!isFinitePoint(startPt) || !isFinitePoint(endPt)) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Wire endpoints must be finite.");
        }

        Point2D pStart = startPt;
        Point2D pEnd = endPt;
        if (opts.snapBehavior == DefaultSnapBehavior::SnapToGrid) {
            pStart = snapToGrid(pStart, project.workspace.gridSpacingX,
                                project.workspace.gridSpacingY, project.workspace.gridOrigin);
            pEnd = snapToGrid(pEnd, project.workspace.gridSpacingX,
                              project.workspace.gridSpacingY, project.workspace.gridOrigin);
        }

        if (dist2D(pStart, pEnd) < kZeroLenTol) {
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::InvalidArgument, "Wire segment length must be > 0.");
        }

        const auto savedEntities = project.entities;
        const EntityId savedNextUid = project.nextEntityUid;
        auto rollback = [&]() {
            project.entities = savedEntities;
            project.nextEntityUid = savedNextUid;
        };

        NetworkPlacementResult result;

        auto resolveEndpoint = [&](const Point2D& pt) -> Result<EntityId> {
            if (opts.snapBehavior == DefaultSnapBehavior::Connect) {
                const EntityId snapNode =
                    findClosestElectricalNode(project, pt, opts.snapToleranceM);
                if (snapNode != kInvalidEntityId) {
                    const auto* ent = project.findEntity(snapNode);
                    if (std::holds_alternative<ElectricalJunctionEntity>(*ent)) {
                        const std::size_t deg = incidentWires(project, snapNode).size();
                        if (deg + 1 > kMaxElectricalJunctionDegree) {
                            return Result<EntityId>::failure(
                                ErrorCode::LimitExceeded,
                                "Electrical junction exceeds maximum of 4 wire connections.");
                        }
                    }
                    return Result<EntityId>::success(snapNode);
                }

                const auto wireCand = findClosestInteriorWire(project, pt, opts.snapToleranceM);
                if (wireCand.pipeId != kInvalidEntityId) {
                    ElectricalJunctionEntity j;
                    j.position = wireCand.proj.closest;
                    const EntityId jId = project.addEntity(std::move(j));
                    const auto [w1, w2] = splitWireAtNode(project, wireCand.pipeId, jId);
                    result.createdJunctionIds.push_back(jId);
                    result.createdPipeIds.push_back(w1);
                    result.createdPipeIds.push_back(w2);
                    return Result<EntityId>::success(jId);
                }
            }

            ElectricalJunctionEntity j;
            j.position = pt;
            const EntityId jId = project.addEntity(std::move(j));
            result.createdJunctionIds.push_back(jId);
            return Result<EntityId>::success(jId);
        };

        auto startRes = resolveEndpoint(pStart);
        if (!startRes.ok()) {
            rollback();
            return Result<NetworkPlacementResult>::failure(startRes.error, startRes.message);
        }

        auto endRes = resolveEndpoint(pEnd);
        if (!endRes.ok()) {
            rollback();
            return Result<NetworkPlacementResult>::failure(endRes.error, endRes.message);
        }

        if (*startRes.value == *endRes.value) {
            rollback();
            return Result<NetworkPlacementResult>::failure(
                ErrorCode::TopologicalViolation, "Self-loop wire is not allowed.");
        }

        const auto newKey = undirectedEdgeKey(*startRes.value, *endRes.value);
        for (const auto& [_, ent] : project.entities) {
            if (const auto* w = std::get_if<WireEntity>(&ent)) {
                if (undirectedEdgeKey(w->startNodeId, w->endNodeId) == newKey) {
                    rollback();
                    return Result<NetworkPlacementResult>::failure(
                        ErrorCode::TopologicalViolation,
                        "Duplicate parallel wire already exists between these nodes.");
                }
            }
        }

        WireEntity wire;
        wire.startNodeId = *startRes.value;
        wire.endNodeId = *endRes.value;
        wire.catalogWireId = catalogWireId;
        result.placedId = project.addEntity(std::move(wire));
        return Result<NetworkPlacementResult>::success(std::move(result));
    }

private:
    Result<NetworkPlacementResult> placeHydraulicPointCommon(
        Project& project,
        EntityVariant entity,
        const Point2D& pos,
        std::size_t maxDegree,
        const PlacementOptions& opts) const {
        NetworkPlacementResult result;
        Point2D targetPos = pos;

        if (opts.snapBehavior == DefaultSnapBehavior::SnapToGrid) {
            targetPos = snapToGrid(targetPos, project.workspace.gridSpacingX,
                                   project.workspace.gridSpacingY,
                                   project.workspace.gridOrigin);
            setHydraulicNodePosition(entity, targetPos);
            result.placedId = project.addEntity(std::move(entity));
            reclassifyPipeRoles(project);
            return Result<NetworkPlacementResult>::success(std::move(result));
        }

        if (opts.snapBehavior == DefaultSnapBehavior::Connect) {
            const EntityId jId =
                findClosestHydraulicJunction(project, targetPos, opts.snapToleranceM);
            if (jId != kInvalidEntityId) {
                const auto attached = incidentPipes(project, jId);
                if (attached.size() > maxDegree) {
                    const EntityType t = getEntityType(entity);
                    const ErrorCode code = (t == EntityType::WaterSupply)
                                               ? ErrorCode::LimitExceeded
                                               : ErrorCode::TopologicalViolation;
                    return Result<NetworkPlacementResult>::failure(
                        code,
                        "Cannot replace junction with " + std::to_string(attached.size()) +
                            " pipes; entity supports at most " +
                            std::to_string(maxDegree) + ".");
                }
                const Point2D jPos =
                    std::get<HydraulicJunctionEntity>(*project.findEntity(jId)).position;
                setHydraulicNodePosition(entity, jPos);
                const EntityId newId = project.addEntity(std::move(entity));
                for (EntityId pipeId : attached) {
                    auto& pipe = std::get<PipeEntity>(*project.findEntityMutable(pipeId));
                    if (pipe.startNodeId == jId) {
                        pipe.startNodeId = newId;
                    }
                    if (pipe.endNodeId == jId) {
                        pipe.endNodeId = newId;
                    }
                }
                project.entities.erase(jId);
                result.placedId = newId;
                result.replacedJunctionIds.push_back(jId);
                reclassifyPipeRoles(project);
                return Result<NetworkPlacementResult>::success(std::move(result));
            }

            const auto pipeCand =
                findClosestInteriorPipe(project, targetPos, opts.snapToleranceM);
            if (pipeCand.pipeId != kInvalidEntityId) {
                if (maxDegree < 2) {
                    const EntityType t = getEntityType(entity);
                    const ErrorCode code = (t == EntityType::WaterSupply)
                                               ? ErrorCode::LimitExceeded
                                               : ErrorCode::TopologicalViolation;
                    return Result<NetworkPlacementResult>::failure(
                        code,
                        "Cannot split pipe with an entity limited to " +
                            std::to_string(maxDegree) + " connection(s).");
                }
                setHydraulicNodePosition(entity, pipeCand.proj.closest);
                const EntityId newId = project.addEntity(std::move(entity));
                const auto [p1, p2] = splitPipeAtNode(project, pipeCand.pipeId, newId);
                result.placedId = newId;
                result.createdPipeIds = {p1, p2};
                reclassifyPipeRoles(project);
                return Result<NetworkPlacementResult>::success(std::move(result));
            }
        }

        result.placedId = project.addEntity(std::move(entity));
        reclassifyPipeRoles(project);
        return Result<NetworkPlacementResult>::success(std::move(result));
    }
};

}  // namespace

Result<OutletCouplingState> evaluateOutletFromPressure(
    const OutletCatalogItem& outletItem,
    const NozzleCatalogItem* nozzle,
    double pressureM,
    double arcDeg) {
    if (!std::isfinite(pressureM)) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Pressure must be finite.");
    }

    OutletCouplingState state;
    if (outletItem.arcType == OutletArcType::DemandPoint) {
        state.pressureM = pressureM;
        state.flowLh = outletItem.defaultFlowLh;
        state.arcDeg = 360.0;
        state.radiusM = 0.0;
        state.intensityMmh = 0.0;
        checkDemandPressureWindow(outletItem, pressureM, state);
        return Result<OutletCouplingState>::success(std::move(state));
    }

    if (nozzle == nullptr) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Nozzle is required for nozzle-based outlet.");
    }
    if (pressureM <= 0.0) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Pressure must be > 0.");
    }
    if (outletItem.arcType != OutletArcType::Fixed && !std::isfinite(arcDeg)) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Arc angle must be finite.");
    }

    const double effectiveArc = resolveEffectiveArcDeg(outletItem, arcDeg);
    const double arcFactor =
        (outletItem.arcType == OutletArcType::Matched) ? (effectiveArc / 360.0) : 1.0;

    state.pressureM = pressureM;
    state.arcDeg = effectiveArc;
    if (nozzle->flowIndex == 0.0) {
        state.flowLh = nozzle->flowConstant * arcFactor;
    } else {
        state.flowLh =
            nozzle->flowConstant * std::pow(pressureM, nozzle->flowIndex) * arcFactor;
    }
    state.radiusM = computeNozzleRadius(*nozzle, pressureM);
    state.intensityMmh =
        computeSingleOutletIntensityMmh(state.flowLh, state.radiusM, effectiveArc);
    checkNozzlePressureWindow(*nozzle, pressureM, state);
    return Result<OutletCouplingState>::success(std::move(state));
}

Result<OutletCouplingState> evaluateOutletFromFlow(
    const OutletCatalogItem& outletItem,
    const NozzleCatalogItem* nozzle,
    double flowLh,
    double arcDeg,
    double currentPressureM) {
    if (!std::isfinite(flowLh) || flowLh < 0.0 || !std::isfinite(currentPressureM)) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Flow and current pressure must be finite and flow >= 0.");
    }

    OutletCouplingState state;
    if (outletItem.arcType == OutletArcType::DemandPoint) {
        state.pressureM = currentPressureM;
        state.flowLh = flowLh;
        state.arcDeg = 360.0;
        state.radiusM = 0.0;
        state.intensityMmh = 0.0;
        checkDemandPressureWindow(outletItem, currentPressureM, state);
        return Result<OutletCouplingState>::success(std::move(state));
    }

    if (nozzle == nullptr) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Nozzle is required for nozzle-based outlet.");
    }
    if (outletItem.arcType != OutletArcType::Fixed && !std::isfinite(arcDeg)) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Arc angle must be finite.");
    }

    const double effectiveArc = resolveEffectiveArcDeg(outletItem, arcDeg);
    if (nozzle->flowIndex == 0.0) {
        // PC nozzle (DEC-05): editing nominal flow updates demand without altering pressure.
        state.pressureM = currentPressureM;
        state.flowLh = flowLh;
        state.arcDeg = effectiveArc;
        if (currentPressureM > 0.0) {
            state.radiusM = computeNozzleRadius(*nozzle, currentPressureM);
            state.intensityMmh =
                computeSingleOutletIntensityMmh(flowLh, state.radiusM, effectiveArc);
            checkNozzlePressureWindow(*nozzle, currentPressureM, state);
        }
        return Result<OutletCouplingState>::success(std::move(state));
    }

    if (flowLh <= 0.0 || nozzle->flowConstant <= 0.0) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument,
            "Flow and nozzle flow constant must be > 0 to invert pressure.");
    }

    const double flow360 = (outletItem.arcType == OutletArcType::Matched)
                               ? (flowLh * (360.0 / effectiveArc))
                               : flowLh;
    const double pressureM =
        std::pow(flow360 / nozzle->flowConstant, 1.0 / nozzle->flowIndex);
    if (!std::isfinite(pressureM) || pressureM <= 0.0) {
        return Result<OutletCouplingState>::failure(
            ErrorCode::InvalidArgument, "Inverted pressure is not finite and positive.");
    }
    return evaluateOutletFromPressure(outletItem, nozzle, pressureM, effectiveArc);
}

std::unique_ptr<INetworkLayoutEngine> createNetworkLayoutEngine() {
    return std::make_unique<NetworkLayoutEngine>();
}

}  // namespace irrigation::core
