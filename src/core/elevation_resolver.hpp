// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <string>
#include <unordered_map>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

// True when the project holds elevation features (contours or spot heights).
[[nodiscard]] bool projectHasTerrainData(const Project& project);

struct ResolvedNodeElevation {
    double elevationM = 0.0;
    bool userSet = false;               // hand-entered junction elevation (D-R2-1)
    bool fromTerrain = false;           // sampled from the current TIN
    bool outsideTerrainDomain = false;  // terrain run, node outside the TIN -> 0 m
    std::string warningMessage;         // TIN message for outsideTerrainDomain
};

// The ONE node elevation source shared by the hydraulic engine, BOM, reports,
// fitting selection and labeling (D-R2-1, DEC-08):
//   1. a junction with a user-set elevation -> that elevation, always;
//   2. terrain run (project has contours / spot heights and interpolation is on)
//      -> sampled from the current TIN (0 m with a warning outside its domain);
//   3. flat run -> 0 m.
// A junction elevation that is not user-set is a cache of the last design run
// and is never read here, so a stale cache cannot leak into any module.
class NodeElevationResolver {
public:
    explicit NodeElevationResolver(const Project& project,
                                   bool interpolateFromTerrain = true);

    // True on a terrain run, false on a flat run.
    [[nodiscard]] bool usesTerrain() const noexcept { return useTerrain_; }

    // Unknown ids and non-node entities resolve to 0 m.
    [[nodiscard]] const ResolvedNodeElevation& resolveDetailed(EntityId nodeId) const;
    [[nodiscard]] double resolve(EntityId nodeId) const;

private:
    const Project& project_;
    bool useTerrain_ = false;
    mutable std::shared_ptr<const ITerrainEngine> terrain_;
    mutable std::unordered_map<EntityId, ResolvedNodeElevation> cache_;
};

}  // namespace irrigation::core
