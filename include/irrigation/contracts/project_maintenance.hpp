// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

struct RepairOptions {
    double endpointDriftToleranceM = 0.05;
    bool removeOrphanJunctions = true;
    bool removeDuplicatePipes = true;
    bool removeZeroLengthPipes = true;
    bool healBrokenLinks = true;
    bool healEndpointDrift = true;
    bool logToProjectDiagnostics = true;

    bool operator==(const RepairOptions& other) const = default;
};

struct RepairReport {
    int brokenLinksHealed = 0;
    int zeroLengthPipesRemoved = 0;
    int duplicatePipesRemoved = 0;
    int orphanJunctionsRemoved = 0;
    int driftedEndpointsHealed = 0;
    int layersRestored = 0;
    int pipeRolesReclassified = 0;
    int orphanLabelsRemoved = 0;
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] int totalFixes() const noexcept {
        return brokenLinksHealed + zeroLengthPipesRemoved + duplicatePipesRemoved +
               orphanJunctionsRemoved + driftedEndpointsHealed + layersRestored +
               orphanLabelsRemoved;
    }

    bool operator==(const RepairReport& other) const = default;
};

struct CompressReport {
    int entitiesCompacted = 0;
    EntityId previousNextUid = 1;
    EntityId newNextUid = 1;
    std::map<EntityId, EntityId> uidMap;

    bool operator==(const CompressReport& other) const = default;
};

struct UserToolEntry {
    std::string name;
    std::string executablePath;
    std::string arguments;
    std::string workingDirectory;

    bool operator==(const UserToolEntry& other) const = default;
};

// Pure Qt-independent project integrity repair & UID compaction engine
// (REQ-PERS-005).
class IProjectMaintenanceEngine {
public:
    virtual ~IProjectMaintenanceEngine() = default;

    [[nodiscard]] virtual Result<RepairReport> repairProject(
        Project& project,
        const RepairOptions& options = RepairOptions()) const = 0;

    [[nodiscard]] virtual Result<RepairReport> repairProjectFile(
        const std::filesystem::path& filePath,
        const RepairOptions& options = RepairOptions()) const = 0;

    [[nodiscard]] virtual Result<CompressReport> compressProject(
        Project& project) const = 0;
};

[[nodiscard]] std::unique_ptr<IProjectMaintenanceEngine> createProjectMaintenanceEngine();

}  // namespace irrigation::core
