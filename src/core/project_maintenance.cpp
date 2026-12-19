// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/project_maintenance.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/persistence.hpp"

namespace irrigation::core {

namespace {

constexpr double kZeroLengthTolM = 1e-6;
constexpr double kSpanInfoThresholdM = 12500.0;
constexpr double kSpanWarnThresholdM = 66000.0;

double computeProjectSpanM(const Project& project) {
    BoundingBox2D box;
    for (const auto& [id, ent] : project.entities) {
        (void)id;
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                              std::is_same_v<T, ControlValveEntity> ||
                              std::is_same_v<T, OutletEntity> ||
                              std::is_same_v<T, PumpEntity> ||
                              std::is_same_v<T, MiscHydraulicEntity> ||
                              std::is_same_v<T, HydraulicJunctionEntity> ||
                              std::is_same_v<T, SpotHeightEntity> ||
                              std::is_same_v<T, ControllerEntity> ||
                              std::is_same_v<T, LightEntity> ||
                              std::is_same_v<T, MiscElectricalEntity> ||
                              std::is_same_v<T, ElectricalJunctionEntity>) {
                    box.expand(e.position);
                } else if constexpr (std::is_same_v<T, IrrigationAreaEntity> ||
                                     std::is_same_v<T, ContourEntity> ||
                                     std::is_same_v<T, TapeEntity>) {
                    for (const auto& pt : e.vertices) {
                        box.expand(pt);
                    }
                } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    for (const auto& pt : e.points) {
                        box.expand(pt);
                    }
                } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                    box.expand(e.origin);
                    box.expand(Point2D{e.origin.x + e.widthM, e.origin.y + e.heightM});
                }
            },
            ent);
    }
    if (!box.valid) {
        return 0.0;
    }
    return std::max(box.max.x - box.min.x, box.max.y - box.min.y);
}

void appendSpanDiagnostics(const Project& project, std::vector<Diagnostic>& diags) {
    const double spanM = computeProjectSpanM(project);
    if (spanM > kSpanWarnThresholdM) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::LimitExceeded;
        d.ruleId = "REPAIR-SPAN-66KM";
        d.message = "Project coordinate span exceeds 66 km (" +
                    std::to_string(static_cast<long long>(std::llround(spanM))) +
                    " m); precision and projection distortion risk.";
        diags.push_back(std::move(d));
    } else if (spanM > kSpanInfoThresholdM) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Info;
        d.code = ErrorCode::Ok;
        d.ruleId = "REPAIR-SPAN-12KM";
        d.message = "Project coordinate span exceeds 12.5 km (" +
                    std::to_string(static_cast<long long>(std::llround(spanM))) +
                    " m); consider verifying projection units.";
        diags.push_back(std::move(d));
    }
}

bool isHydraulicNodeType(EntityType t) noexcept {
    switch (t) {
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

bool isElectricalNodeType(EntityType t) noexcept {
    switch (t) {
        case EntityType::Controller:
        case EntityType::Light:
        case EntityType::MiscElectrical:
        case EntityType::ElectricalJunction:
            return true;
        default:
            return false;
    }
}

std::optional<Point2D> getHydraulicNodePosition(const EntityVariant& ent) {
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
        ent);
}

int hydraulicNodeMergePriority(const EntityVariant& ent) {
    return std::visit(
        [](const auto& e) -> int {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                return 5;
            } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                return 4;
            } else if constexpr (std::is_same_v<T, OutletEntity> ||
                                 std::is_same_v<T, PumpEntity> ||
                                 std::is_same_v<T, MiscHydraulicEntity>) {
                return 3;
            } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.permanent ? 2 : 1;
            } else {
                return 0;
            }
        },
        ent);
}

std::string toUpperAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::toupper(ch)));
    }
    return out;
}

std::string trimAscii(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() &&
           std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

std::optional<EntityId> parseEntityIdStrict(std::string_view sv) {
    const std::string t = trimAscii(sv);
    if (t.empty()) {
        return std::nullopt;
    }
    std::uint64_t val = 0;
    for (char ch : t) {
        if (ch < '0' || ch > '9') {
            return std::nullopt;
        }
        if (val > (kMaxEntityId - 9) / 10) {
            return std::nullopt;  // would exceed the valid uid range (and never wraps)
        }
        val = val * 10 + static_cast<std::uint64_t>(ch - '0');
    }
    return val;
}

struct LabelRewrite {
    bool isAutoLabel = false;
    int targetsBefore = 0;  // parseable TARGET ids found
    int targetsAfter = 0;   // ids left after rewriting
};

// Rewrites the TARGET= ids of an "AUTO_LABEL;TARGET=a,b;ORIG=x,y" attribute string.
// `mapper` returns the new id for an old one, or nullopt to drop that target.
LabelRewrite rewriteAutoLabelTargets(
    std::string& attrs,
    const std::function<std::optional<EntityId>(EntityId)>& mapper) {
    LabelRewrite result;
    if (attrs.empty()) {
        return result;
    }
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= attrs.size()) {
        const std::size_t semi = attrs.find(';', start);
        if (semi == std::string::npos) {
            parts.push_back(attrs.substr(start));
            break;
        }
        parts.push_back(attrs.substr(start, semi - start));
        start = semi + 1;
    }
    if (parts.empty() || toUpperAscii(trimAscii(parts[0])) != "AUTO_LABEL") {
        return result;
    }
    result.isAutoLabel = true;

    bool changed = false;
    for (std::size_t i = 1; i < parts.size(); ++i) {
        const std::size_t eq = parts[i].find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = toUpperAscii(trimAscii(parts[i].substr(0, eq)));
        if (key != "TARGET") {
            continue;
        }
        const std::string val = parts[i].substr(eq + 1);
        std::vector<std::string> kept;
        std::size_t pos = 0;
        while (pos <= val.size()) {
            const std::size_t comma = val.find(',', pos);
            const std::string tok = (comma == std::string::npos)
                                        ? val.substr(pos)
                                        : val.substr(pos, comma - pos);
            if (const auto parsed = parseEntityIdStrict(tok); parsed.has_value()) {
                ++result.targetsBefore;
                if (const auto mapped = mapper(*parsed); mapped.has_value()) {
                    ++result.targetsAfter;
                    kept.push_back(std::to_string(*mapped));
                    if (*mapped != *parsed) {
                        changed = true;
                    }
                } else {
                    changed = true;  // target dropped
                }
            } else {
                kept.push_back(tok);
            }
            if (comma == std::string::npos) {
                break;
            }
            pos = comma + 1;
        }
        std::string joined;
        for (std::size_t k = 0; k < kept.size(); ++k) {
            if (k > 0) {
                joined += ',';
            }
            joined += kept[k];
        }
        parts[i] = parts[i].substr(0, eq + 1) + joined;
    }

    if (changed) {
        std::string out;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                out += ';';
            }
            out += parts[i];
        }
        attrs = std::move(out);
    }
    return result;
}

bool isAutoLabelPrimitive(const EntityVariant& ent) {
    const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent);
    return geo != nullptr && geo->styleName == "AUTO_LABEL";
}

// Drops label targets for which `exists` is false; returns the ids of labels that
// had targets and now have none (orphans; the caller erases them).
std::vector<EntityId> pruneLabelTargets(
    Project& project, const std::function<bool(EntityId)>& exists) {
    std::vector<EntityId> orphans;
    for (auto& [id, ent] : project.entities) {
        EntityBase& base = getEntityBaseMutable(ent);
        const auto r = rewriteAutoLabelTargets(
            base.userAttributes, [&](EntityId t) -> std::optional<EntityId> {
                if (exists(t)) {
                    return t;
                }
                return std::nullopt;
            });
        if (r.isAutoLabel && r.targetsBefore > 0 && r.targetsAfter == 0 &&
            isAutoLabelPrimitive(ent)) {
            orphans.push_back(id);
        }
    }
    return orphans;
}

class ProjectMaintenanceEngine final : public IProjectMaintenanceEngine {
public:
    Result<RepairReport> repairProject(
        Project& project,
        const RepairOptions& options) const override {
        RepairReport report;

        // 1. Restore missing built-in layers (16 built-in layers).
        {
            std::unordered_set<std::string> existingLayers;
            for (const auto& l : project.layers) {
                existingLayers.insert(l.name);
            }
            for (const auto& builtIn : createBuiltInLayers()) {
                if (!existingLayers.contains(builtIn.name)) {
                    project.layers.push_back(builtIn);
                    existingLayers.insert(builtIn.name);
                    ++report.layersRestored;
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Info;
                    d.code = ErrorCode::Ok;
                    d.ruleId = "REPAIR-LAYER";
                    d.message = "Restored missing built-in layer: " + builtIn.name;
                    report.diagnostics.push_back(std::move(d));
                }
            }
        }

        // 2. Heal broken links (pipes & wires referencing missing or wrong-type nodes).
        if (options.healBrokenLinks) {
            std::vector<EntityId> toErase;
            for (const auto& [id, ent] : project.entities) {
                if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                    const auto* sEnt = project.findEntity(pipe->startNodeId);
                    const auto* eEnt = project.findEntity(pipe->endNodeId);
                    const bool validStart = sEnt != nullptr && isHydraulicNodeType(getEntityType(*sEnt));
                    const bool validEnd = eEnt != nullptr && isHydraulicNodeType(getEntityType(*eEnt));
                    if (!validStart || !validEnd) {
                        toErase.push_back(id);
                        ++report.brokenLinksHealed;
                        Diagnostic d;
                        d.severity = DiagnosticSeverity::Warning;
                        d.code = ErrorCode::TopologicalViolation;
                        d.ruleId = "REPAIR-BROKEN-LINK";
                        d.message = "Removed pipe with broken node reference (UID " +
                                    std::to_string(id) + ").";
                        d.entityId = id;
                        report.diagnostics.push_back(std::move(d));
                    }
                } else if (const auto* wire = std::get_if<WireEntity>(&ent)) {
                    const auto* sEnt = project.findEntity(wire->startNodeId);
                    const auto* eEnt = project.findEntity(wire->endNodeId);
                    const bool validStart = sEnt != nullptr && isElectricalNodeType(getEntityType(*sEnt));
                    const bool validEnd = eEnt != nullptr && isElectricalNodeType(getEntityType(*eEnt));
                    if (!validStart || !validEnd) {
                        toErase.push_back(id);
                        ++report.brokenLinksHealed;
                        Diagnostic d;
                        d.severity = DiagnosticSeverity::Warning;
                        d.code = ErrorCode::TopologicalViolation;
                        d.ruleId = "REPAIR-BROKEN-LINK";
                        d.message = "Removed wire with broken node reference (UID " +
                                    std::to_string(id) + ").";
                        d.entityId = id;
                        report.diagnostics.push_back(std::move(d));
                    }
                }
            }
            for (EntityId id : toErase) {
                project.entities.erase(id);
            }
        }

        // 3. Heal endpoint coordinate drift (merge near-coincident hydraulic nodes safely).
        if (options.healEndpointDrift && options.endpointDriftToleranceM > 0.0) {
            std::vector<EntityId> nodeIds;
            for (const auto& [id, ent] : project.entities) {
                if (isHydraulicNodeType(getEntityType(ent))) {
                    nodeIds.push_back(id);
                }
            }

            std::unordered_set<EntityId> removedNodes;
            std::unordered_map<EntityId, EntityId> remap;
            auto resolveSurvivor = [&](EntityId id) {
                for (auto it = remap.find(id); it != remap.end(); it = remap.find(id)) {
                    id = it->second;
                }
                return id;
            };

            for (std::size_t i = 0; i < nodeIds.size(); ++i) {
                const EntityId idA = nodeIds[i];
                if (removedNodes.contains(idA)) {
                    continue;
                }
                const auto* entA = project.findEntity(idA);
                if (entA == nullptr) {
                    continue;
                }
                const auto posA = getHydraulicNodePosition(*entA);
                if (!posA.has_value()) {
                    continue;
                }
                for (std::size_t j = i + 1; j < nodeIds.size(); ++j) {
                    const EntityId idB = nodeIds[j];
                    if (removedNodes.contains(idB)) {
                        continue;
                    }
                    const auto* entB = project.findEntity(idB);
                    if (entB == nullptr) {
                        continue;
                    }
                    const auto posB = getHydraulicNodePosition(*entB);
                    if (!posB.has_value()) {
                        continue;
                    }
                    const double dist = std::hypot(posB->x - posA->x, posB->y - posA->y);
                    if (dist > options.endpointDriftToleranceM) {
                        continue;
                    }

                    const bool isJctA = std::holds_alternative<HydraulicJunctionEntity>(*entA);
                    const bool isJctB = std::holds_alternative<HydraulicJunctionEntity>(*entB);
                    if (!isJctA && !isJctB) {
                        // Do not silently delete distinct non-junction fixtures.
                        continue;
                    }

                    const int prioA = hydraulicNodeMergePriority(*entA);
                    const int prioB = hydraulicNodeMergePriority(*entB);
                    EntityId survivor = idA;
                    EntityId victim = idB;
                    Point2D survivorPos = *posA;
                    if (prioB > prioA || (prioB == prioA && idB < idA)) {
                        survivor = idB;
                        victim = idA;
                        survivorPos = *posB;
                    }

                    remap[victim] = survivor;
                    removedNodes.insert(victim);
                    ++report.driftedEndpointsHealed;

                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = ErrorCode::TopologicalViolation;
                    d.ruleId = "REPAIR-DRIFT";
                    d.message = "Merged drifted hydraulic node UID " + std::to_string(victim) +
                                " into UID " + std::to_string(survivor) + ".";
                    d.entityId = victim;
                    d.location = survivorPos;
                    report.diagnostics.push_back(std::move(d));

                    if (victim == idA) {
                        break;
                    }
                }
            }

            if (!remap.empty()) {
                for (auto& [id, ent] : project.entities) {
                    (void)id;
                    if (auto* pipe = std::get_if<PipeEntity>(&ent)) {
                        pipe->startNodeId = resolveSurvivor(pipe->startNodeId);
                        pipe->endNodeId = resolveSurvivor(pipe->endNodeId);
                    } else if (auto* tape = std::get_if<TapeEntity>(&ent)) {
                        tape->startNodeId = resolveSurvivor(tape->startNodeId);
                    }
                    rewriteAutoLabelTargets(
                        getEntityBaseMutable(ent).userAttributes,
                        [&](EntityId t) -> std::optional<EntityId> {
                            return resolveSurvivor(t);
                        });
                }
                for (EntityId victim : removedNodes) {
                    project.entities.erase(victim);
                }
            }
        }

        // 4. Remove zero-length pipes.
        if (options.removeZeroLengthPipes) {
            std::vector<EntityId> toErase;
            for (const auto& [id, ent] : project.entities) {
                const auto* pipe = std::get_if<PipeEntity>(&ent);
                if (pipe == nullptr) {
                    continue;
                }
                bool zeroLen = (pipe->startNodeId == pipe->endNodeId);
                if (!zeroLen) {
                    const auto* sEnt = project.findEntity(pipe->startNodeId);
                    const auto* eEnt = project.findEntity(pipe->endNodeId);
                    if (sEnt != nullptr && eEnt != nullptr) {
                        const auto p1 = getHydraulicNodePosition(*sEnt);
                        const auto p2 = getHydraulicNodePosition(*eEnt);
                        if (p1.has_value() && p2.has_value()) {
                            zeroLen = std::hypot(p2->x - p1->x, p2->y - p1->y) < kZeroLengthTolM;
                        }
                    }
                }
                if (zeroLen) {
                    toErase.push_back(id);
                    ++report.zeroLengthPipesRemoved;
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = ErrorCode::TopologicalViolation;
                    d.ruleId = "REPAIR-ZERO-LEN";
                    d.message = "Removed zero-length pipe (UID " + std::to_string(id) + ").";
                    d.entityId = id;
                    report.diagnostics.push_back(std::move(d));
                }
            }
            for (EntityId id : toErase) {
                project.entities.erase(id);
            }
        }

        // 5. Remove duplicate parallel pipes (keep lowest UID).
        if (options.removeDuplicatePipes) {
            std::set<std::pair<EntityId, EntityId>> seenPairs;
            std::vector<EntityId> toErase;
            for (const auto& [id, ent] : project.entities) {
                const auto* pipe = std::get_if<PipeEntity>(&ent);
                if (pipe == nullptr) {
                    continue;
                }
                const auto key = std::make_pair(
                    std::min(pipe->startNodeId, pipe->endNodeId),
                    std::max(pipe->startNodeId, pipe->endNodeId));
                if (!seenPairs.insert(key).second) {
                    toErase.push_back(id);
                    ++report.duplicatePipesRemoved;
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = ErrorCode::TopologicalViolation;
                    d.ruleId = "REPAIR-DUP-PIPE";
                    d.message = "Removed duplicate parallel pipe (UID " + std::to_string(id) + ").";
                    d.entityId = id;
                    report.diagnostics.push_back(std::move(d));
                }
            }
            for (EntityId id : toErase) {
                project.entities.erase(id);
            }
        }

        // 6. Remove orphan non-permanent HydraulicJunction & ElectricalJunction nodes.
        if (options.removeOrphanJunctions) {
            std::unordered_set<EntityId> usedHydraulicNodes;
            std::unordered_set<EntityId> usedElectricalNodes;
            for (const auto& [id, ent] : project.entities) {
                (void)id;
                std::visit(
                    [&](const auto& e) {
                        using T = std::decay_t<decltype(e)>;
                        if constexpr (std::is_same_v<T, PipeEntity>) {
                            usedHydraulicNodes.insert(e.startNodeId);
                            usedHydraulicNodes.insert(e.endNodeId);
                        } else if constexpr (std::is_same_v<T, TapeEntity>) {
                            usedHydraulicNodes.insert(e.startNodeId);
                        } else if constexpr (std::is_same_v<T, WireEntity>) {
                            usedElectricalNodes.insert(e.startNodeId);
                            usedElectricalNodes.insert(e.endNodeId);
                        } else if constexpr (
                            std::is_same_v<T, WaterSupplyEntity> ||
                            std::is_same_v<T, ControlValveEntity> ||
                            std::is_same_v<T, OutletEntity> ||
                            std::is_same_v<T, PumpEntity> ||
                            std::is_same_v<T, MiscHydraulicEntity> ||
                            std::is_same_v<T, HydraulicJunctionEntity> ||
                            std::is_same_v<T, IrrigationAreaEntity> ||
                            std::is_same_v<T, ContourEntity> ||
                            std::is_same_v<T, SpotHeightEntity> ||
                            std::is_same_v<T, ControllerEntity> ||
                            std::is_same_v<T, LightEntity> ||
                            std::is_same_v<T, MiscElectricalEntity> ||
                            std::is_same_v<T, ElectricalJunctionEntity> ||
                            std::is_same_v<T, GeometricPrimitiveEntity> ||
                            std::is_same_v<T, RasterImageEntity>) {
                            // No node references held by this entity type.
                        } else {
                            static_assert(!std::is_same_v<T, T>,
                                          "Unhandled EntityVariant type in orphan junction scan");
                        }
                    },
                    ent);
            }

            std::vector<EntityId> toErase;
            for (const auto& [id, ent] : project.entities) {
                if (const auto* hj = std::get_if<HydraulicJunctionEntity>(&ent)) {
                    if (!hj->permanent && !usedHydraulicNodes.contains(id)) {
                        toErase.push_back(id);
                        ++report.orphanJunctionsRemoved;
                        Diagnostic d;
                        d.severity = DiagnosticSeverity::Info;
                        d.code = ErrorCode::Ok;
                        d.ruleId = "REPAIR-ORPHAN";
                        d.message = "Removed orphan hydraulic junction (UID " +
                                    std::to_string(id) + ").";
                        d.entityId = id;
                        d.location = hj->position;
                        report.diagnostics.push_back(std::move(d));
                    }
                } else if (const auto* ej = std::get_if<ElectricalJunctionEntity>(&ent)) {
                    if (!ej->permanent && !usedElectricalNodes.contains(id)) {
                        toErase.push_back(id);
                        ++report.orphanJunctionsRemoved;
                        Diagnostic d;
                        d.severity = DiagnosticSeverity::Info;
                        d.code = ErrorCode::Ok;
                        d.ruleId = "REPAIR-ORPHAN";
                        d.message = "Removed orphan electrical junction (UID " +
                                    std::to_string(id) + ").";
                        d.entityId = id;
                        d.location = ej->position;
                        report.diagnostics.push_back(std::move(d));
                    }
                }
            }
            for (EntityId id : toErase) {
                project.entities.erase(id);
            }
        }

        // 7. Reclassify pipe roles and count changes.
        {
            std::unordered_map<EntityId, PipeNetworkRole> previousRoles;
            for (const auto& [id, ent] : project.entities) {
                if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                    previousRoles[id] = pipe->networkRole;
                }
            }
            createNetworkLayoutEngine()->reclassifyPipeRoles(project);
            for (const auto& [id, ent] : project.entities) {
                if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                    if (const auto it = previousRoles.find(id);
                        it != previousRoles.end() && it->second != pipe->networkRole) {
                        ++report.pipeRolesReclassified;
                    }
                }
            }
        }

        // 7a. Repair broken paired-entity links (§14.1 step 8): Entity <-> Automatic Label.
        // Drop label targets that no longer exist; erase labels left without any target.
        {
            const auto orphans = pruneLabelTargets(
                project, [&](EntityId t) { return project.findEntity(t) != nullptr; });
            for (EntityId id : orphans) {
                project.entities.erase(id);
                ++report.orphanLabelsRemoved;
                Diagnostic d;
                d.severity = DiagnosticSeverity::Warning;
                d.code = ErrorCode::TopologicalViolation;
                d.ruleId = "REPAIR-ORPHAN-LABEL";
                d.message = "Removed automatic label whose target entities no longer exist (UID " +
                            std::to_string(id) + ").";
                report.diagnostics.push_back(std::move(d));
            }
        }

        // 7b. Coordinate span diagnostics (METHODS_AND_ALGORITHMS.md §10 #1 & §14 #2).
        appendSpanDiagnostics(project, report.diagnostics);

        // 8. Log diagnostics to project.
        if (options.logToProjectDiagnostics) {
            project.lastDesignDiagnostics.insert(
                project.lastDesignDiagnostics.end(),
                report.diagnostics.begin(),
                report.diagnostics.end());
        }

        return Result<RepairReport>::success(report, report.diagnostics);
    }

    Result<RepairReport> repairProjectFile(
        const std::filesystem::path& filePath,
        const RepairOptions& options) const override {
        auto repo = createProjectRepository();
        LoadOptions loadOpts;
        loadOpts.validateOnLoad = false;
        loadOpts.allowReadOnlyOpen = false;

        auto loadRes = repo->loadFromFile(filePath, loadOpts);
        if (!loadRes.ok()) {
            return Result<RepairReport>::failure(
                loadRes.error, loadRes.message, loadRes.diagnostics);
        }

        Project project = std::move(*loadRes.value);
        auto repairRes = repairProject(project, options);
        if (!repairRes.ok()) {
            return repairRes;
        }

        const Status saveSt = repo->saveToFile(project, filePath);
        if (!saveSt.ok()) {
            return Result<RepairReport>::failure(
                saveSt.error, saveSt.message, saveSt.diagnostics);
        }
        return repairRes;
    }

    Result<CompressReport> compressProject(Project& project) const override {
        CompressReport report;
        report.previousNextUid = project.nextEntityUid;

        // Labels whose targets no longer exist must not survive compaction: their stale ids
        // could otherwise alias a different entity after renumbering.
        std::vector<EntityId> deleted;
        {
            const auto orphans = pruneLabelTargets(
                project, [&](EntityId t) { return project.findEntity(t) != nullptr; });
            for (EntityId id : orphans) {
                project.entities.erase(id);
                deleted.push_back(id);
            }
        }

        // std::map orders existing EntityIds in ascending order.
        EntityId nextId = 1;
        for (const auto& [oldId, ent] : project.entities) {
            (void)ent;
            report.uidMap[oldId] = nextId++;
        }

        // Unmapped (dangling) references become "no reference" instead of keeping a stale id.
        auto remap = [&](EntityId oldId) -> EntityId {
            if (oldId == kInvalidEntityId) {
                return kInvalidEntityId;
            }
            if (const auto it = report.uidMap.find(oldId); it != report.uidMap.end()) {
                return it->second;
            }
            return kInvalidEntityId;
        };

        std::map<EntityId, EntityVariant> compacted;
        for (auto& [oldId, ent] : project.entities) {
            const EntityId newId = report.uidMap[oldId];
            EntityBase& base = getEntityBaseMutable(ent);
            base.uid = newId;
            rewriteAutoLabelTargets(
                base.userAttributes, [&](EntityId t) -> std::optional<EntityId> {
                    const EntityId m = remap(t);
                    return m == kInvalidEntityId ? std::nullopt : std::optional<EntityId>(m);
                });

            if (auto* pipe = std::get_if<PipeEntity>(&ent)) {
                pipe->startNodeId = remap(pipe->startNodeId);
                pipe->endNodeId = remap(pipe->endNodeId);
            } else if (auto* tape = std::get_if<TapeEntity>(&ent)) {
                tape->startNodeId = remap(tape->startNodeId);
            } else if (auto* wire = std::get_if<WireEntity>(&ent)) {
                wire->startNodeId = remap(wire->startNodeId);
                wire->endNodeId = remap(wire->endNodeId);
            }
            compacted.emplace(newId, std::move(ent));
        }

        project.entities = std::move(compacted);
        for (auto& diag : project.lastDesignDiagnostics) {
            if (diag.entityId.has_value()) {
                const EntityId m = remap(*diag.entityId);
                if (m == kInvalidEntityId) {
                    diag.entityId.reset();  // refers to a deleted entity
                } else {
                    *diag.entityId = m;
                }
            }
        }

        project.nextEntityUid = nextId;
        report.entitiesCompacted = static_cast<int>(project.entities.size());
        report.newNextUid = nextId;
        std::vector<Diagnostic> spanDiags;
        for (EntityId id : deleted) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::TopologicalViolation;
            d.ruleId = "COMPRESS-ORPHAN-LABEL";
            d.message = "Removed automatic label whose target entities no longer exist (old UID " +
                        std::to_string(id) + ").";
            spanDiags.push_back(std::move(d));
        }
        appendSpanDiagnostics(project, spanDiags);
        return Result<CompressReport>::success(std::move(report), std::move(spanDiags));
    }
};

}  // namespace

std::unique_ptr<IProjectMaintenanceEngine> createProjectMaintenanceEngine() {
    return std::make_unique<ProjectMaintenanceEngine>();
}

}  // namespace irrigation::core
