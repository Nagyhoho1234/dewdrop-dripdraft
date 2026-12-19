// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "elevation_resolver.hpp"

#include <optional>
#include <type_traits>
#include <variant>

namespace irrigation::core {

namespace {

std::optional<Point2D> hydraulicNodePosition(const EntityVariant& ent) {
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

// One process-wide terrain engine so every consumer shares its fingerprinted
// TIN cache (sampleElevation is thread-safe and rebuilds when terrain changes).
std::shared_ptr<const ITerrainEngine> sharedTerrainEngine() {
    static const std::shared_ptr<const ITerrainEngine> engine{createTerrainEngine()};
    return engine;
}

}  // namespace

bool projectHasTerrainData(const Project& project) {
    for (const auto& [_, ent] : project.entities) {
        if (std::holds_alternative<ContourEntity>(ent) ||
            std::holds_alternative<SpotHeightEntity>(ent)) {
            return true;
        }
    }
    return false;
}

NodeElevationResolver::NodeElevationResolver(const Project& project,
                                             bool interpolateFromTerrain)
    : project_(project),
      useTerrain_(interpolateFromTerrain && projectHasTerrainData(project)) {}

const ResolvedNodeElevation& NodeElevationResolver::resolveDetailed(EntityId nodeId) const {
    if (auto it = cache_.find(nodeId); it != cache_.end()) {
        return it->second;
    }
    ResolvedNodeElevation r;
    const EntityVariant* ent = project_.findEntity(nodeId);
    if (ent != nullptr) {
        const auto* junction = std::get_if<HydraulicJunctionEntity>(ent);
        const std::optional<Point2D> pos = hydraulicNodePosition(*ent);
        if (junction != nullptr && hasUserJunctionElevation(*junction)) {
            r.elevationM = *junction->elevationM;
            r.userSet = true;
        } else if (useTerrain_ && pos.has_value()) {
            if (!terrain_) {
                terrain_ = sharedTerrainEngine();
            }
            const ElevationSampleResult sample = terrain_->sampleElevation(project_, *pos);
            if (sample.outsideSupportedDomain) {
                r.outsideTerrainDomain = true;
                r.warningMessage = sample.warningMessage;
            } else if (sample.elevationM.has_value()) {
                r.elevationM = *sample.elevationM;
                r.fromTerrain = true;
            }
        }
    }
    return cache_.emplace(nodeId, std::move(r)).first->second;
}

double NodeElevationResolver::resolve(EntityId nodeId) const {
    return resolveDetailed(nodeId).elevationM;
}

}  // namespace irrigation::core
