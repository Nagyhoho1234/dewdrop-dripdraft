// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

// Sentinel diameter assigned to zero-flow pipes (0.04 in / 1 mm) per SPEC 5.4.
inline constexpr double kZeroFlowSentinelDiameterMm = 1.0;

// Options for headless hydraulic design execution.
struct DesignRunOptions {
    bool continueWithUnconnectedOutlets = false;
    bool applyResultsToProject = true;
    bool interpolateElevations = true;
    std::optional<std::map<EntityId, RunTimeDuration>> zoneRunTimesOverride;
};

struct OutletHydraulicResult {
    EntityId outletId = kInvalidEntityId;
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    bool connected = false;
    bool downstreamOfPrv = false;
    double nominalPressureM = 0.0;
    double nominalFlowLh = 0.0;
    double riserHeadChangeM = 0.0;
    double requiredDropFromValveM = 0.0;
    double actualPressureM = 0.0;
    double minAllowablePressureM = 0.0;
    double maxAllowablePressureM = 0.0;
    double normalizedDeviation = 0.0;
    bool isPressureCompensating = false;
    bool isDemandPoint = false;
    bool withinAllowableWindow = true;

    bool operator==(const OutletHydraulicResult& other) const = default;
};

struct ZoneDesignSummary {
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    ZonePipeType pipeType = ZonePipeType::Z;
    RunTimeDuration runTime;
    int connectedOutletCount = 0;
    int unconnectedOutletCount = 0;
    double totalFlowLh = 0.0;
    double totalFlowLs = 0.0;
    double valveHeadlossM = 0.0;
    double requiredValveDownstreamPressureM = 0.0;
    double requiredValveUpstreamPressureM = 0.0;
    double requiredSupplyPressureM = 0.0;
    double availableValveUpstreamPressureM = 0.0;
    double presentValveDownstreamPressureM = 0.0;
    double minActualOutletPressureM = 0.0;
    double maxActualOutletPressureM = 0.0;
    double minAllowableOutletPressureM = 0.0;
    double maxAllowableOutletPressureM = 0.0;
    bool mixedLimits = false;
    std::string limitsDisplayText;  // "mixed limits" when heterogeneous (DEC-05)
    double allowableVariationPct = 0.0;
    double actualVariationPct = 0.0;
    double worstNormalizedDeviation = 0.0;
    bool valveFlowOutOfRange = false;
    bool supplyFlowExceeded = false;
    bool supplyPressureInsufficient = false;
    bool converged = true;
    int iterationsUsed = 0;
    std::vector<OutletHydraulicResult> outletResults;
    std::vector<EntityId> zeroFlowPipeIds;

    bool operator==(const ZoneDesignSummary& other) const = default;
};

struct SystemDutyRow {
    int dutyNo = 0;
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    RunTimeDuration timeOn;
    RunTimeDuration timeOff;
    double flowLs = 0.0;
    double requiredPressureM = 0.0;
    double availablePressureM = 0.0;

    bool operator==(const SystemDutyRow& other) const = default;
};

struct PipeDesignResult {
    EntityId pipeId = kInvalidEntityId;
    PipeNetworkRole role = PipeNetworkRole::Unclassified;
    CatalogItemId assignedCatalogPipeId;
    bool computerSized = true;
    bool zeroFlowSentinel = false;
    bool exceedsMaxVelocity = false;
    bool exceedsAllowablePressure = false;
    bool hasNegativePressure = false;
    PipeHydraulicResult hydraulic;

    bool operator==(const PipeDesignResult& other) const = default;
};

struct HydraulicDesignReport {
    bool executed = false;
    bool converged = true;
    bool abortedDueToUnconnectedOutlets = false;
    bool abortedDueToValidation = false;
    bool isFlatProject = true;
    int totalIterations = 0;
    std::vector<EntityId> unconnectedOutletIds;
    std::vector<EntityId> zeroFlowPipeIds;
    std::vector<ZoneDesignSummary> zones;
    std::vector<SystemDutyRow> systemDutyRows;
    std::vector<PipeDesignResult> pipeResults;
    std::vector<Diagnostic> diagnostics;

    bool operator==(const HydraulicDesignReport& other) const = default;
};

// Pure Qt-independent velocity pipe sizing & nominal-flow hydraulic analysis
// engine (REQ-CALC-004, DEC-02, DEC-04, DEC-05, DEC-06, DEC-07, DEC-08, DEC-09).
class IHydraulicDesignEngine {
public:
    virtual ~IHydraulicDesignEngine() = default;

    [[nodiscard]] virtual Result<HydraulicDesignReport> runDesign(
        Project& project,
        const DesignRunOptions& options = {}) const = 0;
};

[[nodiscard]] std::unique_ptr<IHydraulicDesignEngine> createHydraulicDesignEngine();

}  // namespace irrigation::core
