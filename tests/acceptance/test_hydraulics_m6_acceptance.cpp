#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kPressureTolM = 0.05;
constexpr double kSymmetryTolM = 0.001;
constexpr double kFlowTolLpm = 0.05;
constexpr double kFlowTolGpm = 0.01;
constexpr double kConservationTolGpm = 1e-4;
constexpr double kConservationTolLs = kConservationTolGpm * kUsGpmToLitersPerSecond;
constexpr double kLhToM3s = 1.0 / 3600000.0;
constexpr double kLhToM3h = 1.0 / 1000.0;
constexpr double kLsToLpm = 60.0;
constexpr double kLsToM3s = 1.0e-3;
constexpr double kLsToGpm = 1.0 / kUsGpmToLitersPerSecond;

[[nodiscard]] std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return s;
}

[[nodiscard]] bool usageContains(const std::string& usageCode, char requiredUsage) {
    if (usageCode == "N" || usageCode == "n") {
        return false;
    }
    const char targetUpper = static_cast<char>(std::toupper(static_cast<unsigned char>(requiredUsage)));
    return std::any_of(usageCode.begin(), usageCode.end(), [targetUpper](char c) {
        return static_cast<char>(std::toupper(static_cast<unsigned char>(c))) == targetUpper;
    });
}

[[nodiscard]] const PipeCatalogItem* findPipeCatalogItem(const CatalogSnapshot& catalog,
                                                         const CatalogItemId& id) {
    for (const auto& p : catalog.pipes) {
        if (p.base.id == id) {
            return &p;
        }
    }
    return nullptr;
}

[[nodiscard]] const ValveCatalogItem* findValveCatalogItem(const CatalogSnapshot& catalog,
                                                           const CatalogItemId& id) {
    for (const auto& v : catalog.valves) {
        if (v.base.id == id) {
            return &v;
        }
    }
    return nullptr;
}

[[nodiscard]] const NozzleCatalogItem* findNozzleCatalogItem(const CatalogSnapshot& catalog,
                                                             const CatalogItemId& id) {
    for (const auto& n : catalog.nozzles) {
        if (n.base.id == id) {
            return &n;
        }
    }
    return nullptr;
}

[[nodiscard]] const OutletCatalogItem* findOutletCatalogItem(const CatalogSnapshot& catalog,
                                                             const CatalogItemId& id) {
    for (const auto& o : catalog.outlets) {
        if (o.base.id == id) {
            return &o;
        }
    }
    return nullptr;
}

[[nodiscard]] const OutletConnectorCatalogItem* findRiserCatalogItem(
    const CatalogSnapshot& catalog,
    const CatalogItemId& id) {
    for (const auto& r : catalog.outletConnectors) {
        if (r.base.id == id) {
            return &r;
        }
    }
    return nullptr;
}

[[nodiscard]] const PipeDesignResult* findPipeResult(const HydraulicDesignReport& report,
                                                     EntityId pipeId) {
    for (const auto& pr : report.pipeResults) {
        if (pr.pipeId == pipeId) {
            return &pr;
        }
    }
    return nullptr;
}

[[nodiscard]] const OutletHydraulicResult* findOutletResult(const ZoneDesignSummary& zone,
                                                            EntityId outletId) {
    for (const auto& o : zone.outletResults) {
        if (o.outletId == outletId) {
            return &o;
        }
    }
    return nullptr;
}

[[nodiscard]] EntityId findPipeConnecting(const Project& project, EntityId nodeA, EntityId nodeB) {
    for (const auto& [id, ent] : project.entities) {
        const auto* pipe = std::get_if<PipeEntity>(&ent);
        if (!pipe) {
            continue;
        }
        const bool forward = (pipe->startNodeId == nodeA && pipe->endNodeId == nodeB);
        const bool reverse = (pipe->startNodeId == nodeB && pipe->endNodeId == nodeA);
        if (forward || reverse) {
            return id;
        }
    }
    return kInvalidEntityId;
}

[[nodiscard]] const PipeCatalogItem* expectedSmallestEnabledPipe(const CatalogSnapshot& catalog,
                                                                 char usage,
                                                                 double flowM3s,
                                                                 double maxVelocityMs) {
    const PipeCatalogItem* best = nullptr;
    for (const auto& p : catalog.pipes) {
        if (!usageContains(p.base.usageCode, usage) || p.actualDiameterMm <= 0.0) {
            continue;
        }
        const double areaM2 = kPi * std::pow(p.actualDiameterMm * 0.0005, 2);
        const double velocityMs = std::fabs(flowM3s) / areaM2;
        if (velocityMs <= maxVelocityMs + 1e-12) {
            if (!best || p.actualDiameterMm < best->actualDiameterMm) {
                best = &p;
            }
        }
    }
    return best;
}

[[nodiscard]] bool hasAnyConnectivityDiagnostic(const std::vector<Diagnostic>& diags) {
    for (const auto& d : diags) {
        if (d.severity == DiagnosticSeverity::Info) {
            continue;
        }
        const std::string lower = toLowerAscii(d.message + " " + d.ruleId);
        if (lower.find("connect") != std::string::npos ||
            lower.find("unconnect") != std::string::npos ||
            lower.find("orphan") != std::string::npos) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool hasDiagnosticContaining(const std::vector<Diagnostic>& diags,
                                           const std::string& needleLower,
                                           std::optional<DiagnosticSeverity> minSeverity = std::nullopt) {
    for (const auto& d : diags) {
        if (minSeverity.has_value()) {
            if (*minSeverity == DiagnosticSeverity::Warning &&
                d.severity == DiagnosticSeverity::Info) {
                continue;
            }
            if (*minSeverity == DiagnosticSeverity::Error &&
                d.severity != DiagnosticSeverity::Error) {
                continue;
            }
        }
        if (toLowerAscii(d.message).find(needleLower) != std::string::npos) {
            return true;
        }
    }
    return false;
}

EntityId addPipe(Project& project,
                 EntityId startId,
                 EntityId endId,
                 PipeNetworkRole role,
                 const CatalogItemId& catalogPipeId = "",
                 bool computerSized = true) {
    PipeEntity p;
    p.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    p.startNodeId = startId;
    p.endNodeId = endId;
    p.catalogPipeId = catalogPipeId;
    p.computerSized = computerSized;
    p.networkRole = role;
    return project.addEntity(p);
}

void verifyAt01ForPreset(UnitPreset preset) {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    At01Result at01 = makeAt01SingleOutletProject(preset);
    Project& project = at01.project;

    const auto* ws = std::get_if<WaterSupplyEntity>(project.findEntity(at01.waterSupplyId));
    const auto* cv = std::get_if<ControlValveEntity>(project.findEntity(at01.controlValveId));
    const auto* out = std::get_if<OutletEntity>(project.findEntity(at01.outletId));
    REQUIRE(ws && cv && out);

    const auto* valveCat = findValveCatalogItem(project.catalog, cv->catalogValveId);
    const auto* outletCat = findOutletCatalogItem(project.catalog, out->catalogOutletId);
    const auto* nozzleCat = findNozzleCatalogItem(project.catalog, out->linkedNozzleId);
    REQUIRE(valveCat && outletCat && nozzleCat);

    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = false;
    opts.applyResultsToProject = true;
    opts.interpolateElevations = true;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{at01.controlValveId, {1, 0}}};

    const auto res = engine->runDesign(project, opts);
    REQUIRE(res.ok());
    const HydraulicDesignReport& report = *res.value;

    CHECK(report.executed);
    CHECK(report.converged);
    CHECK(!report.abortedDueToUnconnectedOutlets);
    CHECK(!report.abortedDueToValidation);
    CHECK(report.isFlatProject);
    CHECK(report.unconnectedOutletIds.empty());
    CHECK(!hasAnyConnectivityDiagnostic(report.diagnostics));

    REQUIRE(report.zones.size() == 1);
    const ZoneDesignSummary& zone = report.zones[0];
    CHECK_EQ(zone.controlValveId, at01.controlValveId);
    CHECK_EQ(zone.zoneName, std::string("Zone no. 1"));
    CHECK_EQ(zone.pipeType, ZonePipeType::Z);
    CHECK_EQ(zone.runTime.hours, 1);
    CHECK_EQ(zone.runTime.minutes, 0);
    CHECK_EQ(zone.connectedOutletCount, 1);
    CHECK_EQ(zone.unconnectedOutletCount, 0);
    CHECK(zone.converged);
    CHECK(!zone.supplyFlowExceeded);
    CHECK(!zone.supplyPressureInsufficient);

    // Nominal flow Q_nom = K * H_nom^n
    const double hNom = out->targetPressureM;
    const double qNomLh = nozzleCat->flowConstant * std::pow(hNom, nozzleCat->flowIndex);
    const double qNomM3h = qNomLh * kLhToM3h;
    const double qNomM3s = qNomLh * kLhToM3s;
    const double qNomLs = qNomLh / 3600.0;
    const double qNomLpm = qNomLs * kLsToLpm;
    const double qNomGpm = qNomLs * kLsToGpm;

    CHECK_NEAR(zone.totalFlowLs * kLsToLpm, qNomLpm, kFlowTolLpm);
    CHECK_NEAR(zone.totalFlowLs * kLsToGpm, qNomGpm, kFlowTolGpm);
    CHECK_NEAR(zone.totalFlowLh, qNomLh, kFlowTolLpm * 60.0);

    // Velocity pipe sizing: smallest enabled 'M' for mainline, 'Z' for zone.
    const PipeCatalogItem* expMain = expectedSmallestEnabledPipe(
        project.catalog, 'M', qNomM3s, project.designParameters.maxMainlinePipeVelocityMs);
    const PipeCatalogItem* expZone = expectedSmallestEnabledPipe(
        project.catalog, 'Z', qNomM3s, project.designParameters.maxZonePipeVelocityMs);
    REQUIRE(expMain && expZone);

    const PipeDesignResult* mainRes = findPipeResult(report, at01.mainlinePipeId);
    const PipeDesignResult* zoneRes = findPipeResult(report, at01.zonePipeId);
    REQUIRE(mainRes && zoneRes);
    CHECK_EQ(mainRes->role, PipeNetworkRole::Mainline);
    CHECK_EQ(zoneRes->role, PipeNetworkRole::Zone);
    CHECK_EQ(mainRes->assignedCatalogPipeId, expMain->base.id);
    CHECK_EQ(zoneRes->assignedCatalogPipeId, expZone->base.id);
    CHECK(mainRes->computerSized);
    CHECK(zoneRes->computerSized);
    CHECK(!mainRes->exceedsMaxVelocity);
    CHECK(!zoneRes->exceedsMaxVelocity);

    // Allowable outlet pressure envelope & variation (REF-VAR-01: (Max - Min) / Max * 100)
    // Standalone Tutorials Fig 4-2 / Fig 4-10, lines 2017-2019 & 2191-2193.
    const double expMinAllow = hNom * std::pow(1.0 - outletCat->flowToleranceBelowPct / 100.0,
                                               1.0 / nozzleCat->flowIndex);
    const double expMaxAllow = hNom * std::pow(1.0 + outletCat->flowToleranceAbovePct / 100.0,
                                               1.0 / nozzleCat->flowIndex);
    const double expAllowVarPct = (expMaxAllow - expMinAllow) / expMaxAllow * 100.0;
    CHECK_NEAR(zone.minAllowableOutletPressureM, expMinAllow, kPressureTolM);
    CHECK_NEAR(zone.maxAllowableOutletPressureM, expMaxAllow, kPressureTolM);
    CHECK_NEAR(zone.allowableVariationPct, expAllowVarPct, 0.05);
    CHECK_NEAR(zone.allowableVariationPct, 14.11, 0.2);

    // Actual outlet pressure variation == 0.0% (exact single outlet)
    CHECK_NEAR(zone.actualVariationPct, 0.0, 1e-6);

    // Valve headloss & pressure balance
    const double expValveLoss = computeValveHeadlossM(
        qNomM3h, valveCat->headlossConstant, valveCat->headlossIndex, valveCat->headlossIntercept);
    CHECK_NEAR(zone.valveHeadlossM, expValveLoss, kPressureTolM);

    const double dHMain = mainRes->hydraulic.headlossM;
    const double dHZone = zoneRes->hydraulic.headlossM;
    const double expPresentValveDs = ws->headM - dHMain - expValveLoss;
    CHECK_NEAR(zone.presentValveDownstreamPressureM, expPresentValveDs, kPressureTolM);

    const double expPresentOutlet = zone.presentValveDownstreamPressureM - dHZone;
    CHECK_NEAR(zone.minActualOutletPressureM, zone.maxActualOutletPressureM, 1e-6);
    CHECK_NEAR(zone.minActualOutletPressureM, expPresentOutlet, kPressureTolM);
    CHECK_NEAR(zone.maxActualOutletPressureM, expPresentOutlet, kPressureTolM);

    const double expReqValveDs = hNom + dHZone;
    CHECK_NEAR(zone.requiredValveDownstreamPressureM, expReqValveDs, kPressureTolM);

    // System Duty Report row
    REQUIRE(report.systemDutyRows.size() == 1);
    const SystemDutyRow& duty = report.systemDutyRows[0];
    CHECK_EQ(duty.dutyNo, 1);
    CHECK_EQ(duty.controlValveId, at01.controlValveId);
    CHECK_EQ(duty.zoneName, std::string("Zone no. 1"));
    CHECK_EQ(duty.timeOn.hours, 0);
    CHECK_EQ(duty.timeOn.minutes, 0);
    CHECK_EQ(duty.timeOff.hours, 1);
    CHECK_EQ(duty.timeOff.minutes, 0);
    CHECK_NEAR(duty.flowLs * kLsToLpm, qNomLpm, kFlowTolLpm);
    CHECK_NEAR(duty.flowLs * kLsToGpm, qNomGpm, kFlowTolGpm);
    CHECK_NEAR(duty.requiredPressureM, hNom + dHZone + expValveLoss + dHMain, kPressureTolM);

    // Persistence round-trip (JSON & file) preserves sizing, flags, run time, and hydraulic results.
    const auto tempPath = std::filesystem::temp_directory_path() /
                          (preset == UnitPreset::US ? "irrigation_m6_at01_us.irrproj"
                                                    : "irrigation_m6_at01_metric.irrproj");
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);

    const Status saveSt = repo->saveToFile(project, tempPath);
    REQUIRE(saveSt.ok());

    const auto loadedRes = repo->loadFromFile(tempPath);
    std::filesystem::remove(tempPath, ec);
    REQUIRE(loadedRes.ok());
    const Project& loaded = *loadedRes.value;

    const auto* loadedMain = std::get_if<PipeEntity>(loaded.findEntity(at01.mainlinePipeId));
    const auto* loadedZone = std::get_if<PipeEntity>(loaded.findEntity(at01.zonePipeId));
    const auto* loadedCv = std::get_if<ControlValveEntity>(loaded.findEntity(at01.controlValveId));
    const auto* origMain = std::get_if<PipeEntity>(project.findEntity(at01.mainlinePipeId));
    const auto* origZone = std::get_if<PipeEntity>(project.findEntity(at01.zonePipeId));
    REQUIRE(loadedMain && loadedZone && loadedCv && origMain && origZone);

    CHECK_EQ(loadedMain->catalogPipeId, expMain->base.id);
    CHECK_EQ(loadedZone->catalogPipeId, expZone->base.id);
    CHECK(loadedMain->computerSized);
    CHECK(loadedZone->computerSized);
    CHECK_EQ(loadedCv->runTime.hours, 1);
    CHECK_EQ(loadedCv->runTime.minutes, 0);

    REQUIRE(loadedMain->hydraulicResult.has_value());
    REQUIRE(loadedZone->hydraulicResult.has_value());
    REQUIRE(origMain->hydraulicResult.has_value());
    REQUIRE(origZone->hydraulicResult.has_value());
    CHECK_NEAR(loadedMain->hydraulicResult->flowLs, origMain->hydraulicResult->flowLs, 1e-6);
    CHECK_NEAR(loadedMain->hydraulicResult->headlossM, origMain->hydraulicResult->headlossM, 1e-6);
    CHECK_NEAR(loadedZone->hydraulicResult->flowLs, origZone->hydraulicResult->flowLs, 1e-6);
    CHECK_NEAR(loadedZone->hydraulicResult->headlossM, origZone->hydraulicResult->headlossM, 1e-6);
    CHECK_NEAR(loadedZone->hydraulicResult->velocityMs, origZone->hydraulicResult->velocityMs, 1e-6);
}

void verifyAt02ForPresetAndPipeType(UnitPreset preset, ZonePipeType zonePipeType) {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(preset, zonePipeType);
    Project& project = at02.project;

    const auto* outTR = std::get_if<OutletEntity>(project.findEntity(at02.outletTR));
    REQUIRE(outTR != nullptr);
    const auto* nozzleCat = findNozzleCatalogItem(project.catalog, outTR->linkedNozzleId);
    const auto* riserCat = findRiserCatalogItem(project.catalog, outTR->riserId);
    REQUIRE(nozzleCat && riserCat);

    const double qLh = nozzleCat->flowConstant * std::pow(outTR->targetPressureM, nozzleCat->flowIndex);
    const double qLs = qLh / 3600.0;
    const double qM3s = qLs * kLsToM3s;

    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = false;
    opts.applyResultsToProject = true;
    opts.interpolateElevations = true;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{at02.controlValveId, {1, 0}}};

    const auto res = engine->runDesign(project, opts);
    REQUIRE(res.ok());
    const HydraulicDesignReport& report = *res.value;

    CHECK(report.executed);
    CHECK(report.converged);
    CHECK(!report.abortedDueToUnconnectedOutlets);
    CHECK(!report.abortedDueToValidation);
    CHECK(!hasAnyConnectivityDiagnostic(report.diagnostics));

    REQUIRE(report.zones.size() == 1);
    const ZoneDesignSummary& zone = report.zones[0];
    CHECK_EQ(zone.pipeType, zonePipeType);
    CHECK_EQ(zone.connectedOutletCount, 4);
    CHECK_EQ(zone.unconnectedOutletCount, 0);
    CHECK(zone.converged);
    CHECK(!zone.supplyFlowExceeded);
    CHECK_NEAR(zone.totalFlowLs, 4.0 * qLs, kConservationTolLs * 10.0);

    // Locate all 6 segments
    const EntityId topPipeId = findPipeConnecting(project, at02.outletTL, at02.outletTR);
    const EntityId bottomPipeId = findPipeConnecting(project, at02.outletBL, at02.outletBR);
    const EntityId upperRightId = findPipeConnecting(project, at02.midpointJunctionId, at02.outletTR);
    const EntityId lowerRightId = findPipeConnecting(project, at02.midpointJunctionId, at02.outletBR);
    REQUIRE(topPipeId != kInvalidEntityId);
    REQUIRE(bottomPipeId != kInvalidEntityId);
    REQUIRE(upperRightId != kInvalidEntityId);
    REQUIRE(lowerRightId != kInvalidEntityId);

    const PipeDesignResult* topRes = findPipeResult(report, topPipeId);
    const PipeDesignResult* bottomRes = findPipeResult(report, bottomPipeId);
    const PipeDesignResult* urRes = findPipeResult(report, upperRightId);
    const PipeDesignResult* lrRes = findPipeResult(report, lowerRightId);
    const PipeDesignResult* feedRes = findPipeResult(report, at02.zoneFeedPipeId);
    const PipeDesignResult* mainRes = findPipeResult(report, at02.mainlinePipeId);
    REQUIRE(topRes && bottomRes && urRes && lrRes && feedRes && mainRes);

    // Exact flow conservation across all 6 segments (+/- 1e-4 gpm equivalent)
    CHECK_NEAR(std::fabs(topRes->hydraulic.flowLs), 1.0 * qLs, kConservationTolLs);
    CHECK_NEAR(std::fabs(bottomRes->hydraulic.flowLs), 1.0 * qLs, kConservationTolLs);
    CHECK_NEAR(std::fabs(urRes->hydraulic.flowLs), 2.0 * qLs, kConservationTolLs);
    CHECK_NEAR(std::fabs(lrRes->hydraulic.flowLs), 2.0 * qLs, kConservationTolLs);
    CHECK_NEAR(std::fabs(feedRes->hydraulic.flowLs), 4.0 * qLs, kConservationTolLs);
    CHECK_NEAR(std::fabs(mainRes->hydraulic.flowLs), 4.0 * qLs, kConservationTolLs);

    // Pipe sizing usage: 'M' for mainline; 'L' for AT-02 and 'Z' for AT-02b across all 5 zone segments.
    const char expectedZoneUsage = (zonePipeType == ZonePipeType::L) ? 'L' : 'Z';
    const PipeCatalogItem* mainCat = findPipeCatalogItem(project.catalog, mainRes->assignedCatalogPipeId);
    REQUIRE(mainCat != nullptr);
    CHECK(usageContains(mainCat->base.usageCode, 'M'));

    for (const PipeDesignResult* zPipe : {topRes, bottomRes, urRes, lrRes, feedRes}) {
        CHECK_EQ(zPipe->role, PipeNetworkRole::Zone);
        const PipeCatalogItem* zCat = findPipeCatalogItem(project.catalog, zPipe->assignedCatalogPipeId);
        REQUIRE(zCat != nullptr);
        CHECK(usageContains(zCat->base.usageCode, expectedZoneUsage));
        CHECK(!zPipe->exceedsMaxVelocity);
    }

    // Hydraulic symmetry across the horizontal centerline
    const OutletHydraulicResult* resTR = findOutletResult(zone, at02.outletTR);
    const OutletHydraulicResult* resBR = findOutletResult(zone, at02.outletBR);
    const OutletHydraulicResult* resTL = findOutletResult(zone, at02.outletTL);
    const OutletHydraulicResult* resBL = findOutletResult(zone, at02.outletBL);
    REQUIRE(resTR && resBR && resTL && resBL);

    CHECK_NEAR(resTR->actualPressureM, resBR->actualPressureM, kSymmetryTolM);
    CHECK_NEAR(resTR->actualPressureM, zone.maxActualOutletPressureM, kSymmetryTolM);
    CHECK_NEAR(resBR->actualPressureM, zone.maxActualOutletPressureM, kSymmetryTolM);
    CHECK_NEAR(resTL->actualPressureM, resBL->actualPressureM, kSymmetryTolM);
    CHECK_NEAR(resTL->actualPressureM, zone.minActualOutletPressureM, kSymmetryTolM);
    CHECK_NEAR(resBL->actualPressureM, zone.minActualOutletPressureM, kSymmetryTolM);
    CHECK(zone.maxActualOutletPressureM > zone.minActualOutletPressureM);
    CHECK_NEAR(zone.maxActualOutletPressureM - zone.minActualOutletPressureM,
               topRes->hydraulic.headlossM,
               0.005);

    // Riser friction loss over HL Equiv. Length included at all 4 outlets
    const double expRiserHead = computeRiserHeadChangeM(qM3s, *riserCat);
    CHECK(expRiserHead > 0.0);
    for (const OutletHydraulicResult* oRes : {resTR, resBR, resTL, resBL}) {
        CHECK(oRes->riserHeadChangeM > 0.0);
        CHECK_NEAR(oRes->riserHeadChangeM, expRiserHead, 1e-4);
        CHECK(oRes->requiredDropFromValveM > oRes->riserHeadChangeM);
    }

    // Allowable and actual outlet pressure variation bands (ACCEPTANCE_TESTS.md Section 3.4)
    CHECK_NEAR(zone.allowableVariationPct, 12.8, 0.9);
    CHECK(zone.actualVariationPct >= 0.01);
    CHECK(zone.actualVariationPct <= 0.50);
    CHECK(zone.actualVariationPct < zone.allowableVariationPct);
}

}  // namespace

// ============================================================================
// AC-M6-AT01: Very Basic Single-Outlet System (Metric & US + persistence)
// ============================================================================
TEST_CASE("AC-M6-AT01: Single-outlet sizing, hydraulics, duty row, and persistence (Metric & US)") {
    verifyAt01ForPreset(UnitPreset::Metric);
    verifyAt01ForPreset(UnitPreset::US);
}

// ============================================================================
// AC-M6-AT02: Simple Four-Corner Turf System (L and Z, Metric & US)
// ============================================================================
TEST_CASE("AC-M6-AT02: Four-corner turf flow conservation, sizing, symmetry, and riser loss (L & Z)") {
    verifyAt02ForPresetAndPipeType(UnitPreset::Metric, ZonePipeType::L);
    verifyAt02ForPresetAndPipeType(UnitPreset::Metric, ZonePipeType::Z);
    verifyAt02ForPresetAndPipeType(UnitPreset::US, ZonePipeType::L);
    verifyAt02ForPresetAndPipeType(UnitPreset::US, ZonePipeType::Z);
}

// ============================================================================
// AC-M6-AT03: Connectivity & Validation Guardrails (AT-03a/b/c/e)
// ============================================================================
TEST_CASE("AC-M6-AT03a: Unconnected 5th outlet abort vs continue-and-exclude") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    // 1. Default (continueWithUnconnectedOutlets == false): report unconnected outlet and abort.
    {
        At03aResult at03a = makeAt03aUnconnectedOutletProject(UnitPreset::US);
        DesignRunOptions opts;
        opts.continueWithUnconnectedOutlets = false;
        opts.zoneRunTimesOverride =
            std::map<EntityId, RunTimeDuration>{{at03a.base.controlValveId, {1, 0}}};

        const auto res = engine->runDesign(at03a.base.project, opts);
        REQUIRE(res.ok());
        const HydraulicDesignReport& report = *res.value;
        CHECK(report.abortedDueToUnconnectedOutlets);
        const bool containsExtra =
            std::find(report.unconnectedOutletIds.begin(),
                      report.unconnectedOutletIds.end(),
                      at03a.unconnectedOutletId) != report.unconnectedOutletIds.end();
        CHECK(containsExtra);
        CHECK(hasDiagnosticContaining(report.diagnostics, "unconnect", DiagnosticSeverity::Warning));
    }

    // 2. continueWithUnconnectedOutlets == true: finish and exclude 5th outlet so totalFlowLh == 4q.
    {
        At03aResult at03a = makeAt03aUnconnectedOutletProject(UnitPreset::US);
        const auto* outTR = std::get_if<OutletEntity>(at03a.base.project.findEntity(at03a.base.outletTR));
        REQUIRE(outTR != nullptr);
        const auto* nozzleCat = findNozzleCatalogItem(at03a.base.project.catalog, outTR->linkedNozzleId);
        REQUIRE(nozzleCat != nullptr);
        const double qLh = nozzleCat->flowConstant * std::pow(outTR->targetPressureM, nozzleCat->flowIndex);

        DesignRunOptions opts;
        opts.continueWithUnconnectedOutlets = true;
        opts.zoneRunTimesOverride =
            std::map<EntityId, RunTimeDuration>{{at03a.base.controlValveId, {1, 0}}};

        const auto res = engine->runDesign(at03a.base.project, opts);
        REQUIRE(res.ok());
        const HydraulicDesignReport& report = *res.value;
        CHECK(report.executed);
        CHECK(!report.abortedDueToUnconnectedOutlets);
        REQUIRE(report.zones.size() == 1);
        const ZoneDesignSummary& zone = report.zones[0];
        CHECK_EQ(zone.connectedOutletCount, 4);
        CHECK_NEAR(zone.totalFlowLh, 4.0 * qLh, 0.5);
    }
}

TEST_CASE("AC-M6-AT03b: Deleted mainline pipe blocks design and reports valve coordinates") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At03bResult at03b = makeAt03bUnconnectedValveProject(UnitPreset::Metric);
    const auto* cv = std::get_if<ControlValveEntity>(at03b.base.project.findEntity(at03b.base.controlValveId));
    REQUIRE(cv != nullptr);

    const auto res = engine->runDesign(at03b.base.project);
    CHECK(!res.ok());
    CHECK(res.error == ErrorCode::ValidationFailed || res.error == ErrorCode::TopologicalViolation);

    bool reportedValveCoords = false;
    for (const auto& d : res.diagnostics) {
        if (d.location.has_value() &&
            std::fabs(d.location->x - cv->position.x) <= 0.01 &&
            std::fabs(d.location->y - cv->position.y) <= 0.01) {
            reportedValveCoords = true;
            break;
        }
        if (d.message.find("15") != std::string::npos &&
            d.message.find("0") != std::string::npos) {
            reportedValveCoords = true;
            break;
        }
    }
    CHECK(reportedValveCoords);
}

TEST_CASE("AC-M6-AT03c: Direct outlet-to-WS connection without Control Valve is rejected") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At03cResult at03c = makeAt03cDirectOutletToSupplyProject(UnitPreset::US);
    const auto res = engine->runDesign(at03c.project);
    CHECK(!res.ok());
    CHECK(res.error == ErrorCode::ValidationFailed || res.error == ErrorCode::TopologicalViolation);

    const bool mentionsValve =
        hasDiagnosticContaining(res.diagnostics, "control valve") ||
        toLowerAscii(res.message).find("control valve") != std::string::npos;
    CHECK(mentionsValve);
}

TEST_CASE("AC-M6-AT03e: Water supply flow exceeded emits warning and sets flag") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::US, ZonePipeType::L);
    auto* ws = std::get_if<WaterSupplyEntity>(at02.project.findEntityMutable(at02.waterSupplyId));
    REQUIRE(ws != nullptr);
    ws->maxFlowLs = 1.0 * kUsGpmToLitersPerSecond;  // 1.0 gpm < 4q

    DesignRunOptions opts;
    opts.zoneRunTimesOverride =
        std::map<EntityId, RunTimeDuration>{{at02.controlValveId, {1, 0}}};

    const auto res = engine->runDesign(at02.project, opts);
    REQUIRE(res.ok());
    const HydraulicDesignReport& report = *res.value;
    CHECK(report.executed);
    REQUIRE(report.zones.size() == 1);
    CHECK(report.zones[0].supplyFlowExceeded);
    CHECK(hasDiagnosticContaining(report.diagnostics,
                                  "water supply flow exceeded",
                                  DiagnosticSeverity::Warning));
}

// ============================================================================
// AC-M6-AT04a: DEC-05 — Pressure-compensating (n = 0) & mixed-outlet zones
// ============================================================================
TEST_CASE("AC-M6-AT04a: PC nozzle (n=0) limits/independence and mixed-outlet validation") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    // 1. Pure window & normalized deviation checks for PC (n = 0) nozzle.
    NozzleCatalogItem pcNozzle;
    pcNozzle.base.id = "nozzle_pc_120";
    pcNozzle.base.description = "PC Drip 120 L/h";
    pcNozzle.base.supplierCode = "REFN";
    pcNozzle.base.usageCode = "Y";
    pcNozzle.flowConstant = 120.0;
    pcNozzle.flowIndex = 0.0;
    pcNozzle.minPressureM = 15.0;
    pcNozzle.maxPressureM = 35.0;

    OutletCatalogItem pcOutletCat;
    pcOutletCat.base.id = "outlet_pc_body";
    pcOutletCat.base.description = "PC Emitter Body";
    pcOutletCat.base.supplierCode = "REFN";
    pcOutletCat.base.usageCode = "Y";
    pcOutletCat.inlet = {"THD", ConnectionGender::Female, "T", 15.0};
    pcOutletCat.arcType = OutletArcType::Fixed;
    pcOutletCat.linkedNozzleIds = {pcNozzle.base.id};
    pcOutletCat.defaultNozzleId = pcNozzle.base.id;
    pcOutletCat.defaultPressureM = 25.0;
    pcOutletCat.flowToleranceAbovePct = 5.0;
    pcOutletCat.flowToleranceBelowPct = 5.0;

    OutletEntity pcOutlet;
    pcOutlet.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    pcOutlet.catalogOutletId = pcOutletCat.base.id;
    pcOutlet.linkedNozzleId = pcNozzle.base.id;
    pcOutlet.targetPressureM = 25.0;
    pcOutlet.flowLh = 120.0;

    const OutletAllowableWindow pcWin =
        computeOutletAllowableWindow(pcOutlet, pcOutletCat, &pcNozzle);
    CHECK(pcWin.valid);
    CHECK(pcWin.isPressureCompensating);
    CHECK(!pcWin.isDemandPoint);
    CHECK_NEAR(pcWin.minAllowablePressureM, 15.0, 1e-6);
    CHECK_NEAR(pcWin.maxAllowablePressureM, 35.0, 1e-6);

    CHECK_NEAR(computeOutletNormalizedDeviation(25.0, pcWin), 0.0, 1e-9);
    CHECK(computeOutletNormalizedDeviation(20.0, pcWin) < 1.0);
    CHECK_NEAR(computeOutletNormalizedDeviation(15.0, pcWin), 1.0, 1e-9);
    CHECK_NEAR(computeOutletNormalizedDeviation(35.0, pcWin), 1.0, 1e-9);
    CHECK(computeOutletNormalizedDeviation(10.0, pcWin) > 1.0);
    CHECK(computeOutletNormalizedDeviation(40.0, pcWin) > 1.0);

    // Fallback to midpoint/half-span when nominal lies outside [min, max] for PC nozzle.
    OutletAllowableWindow pcOffNom = pcWin;
    pcOffNom.nominalPressureM = 10.0;
    CHECK_NEAR(computeOutletNormalizedDeviation(25.0, pcOffNom), 0.0, 1e-9);
    CHECK_NEAR(computeOutletNormalizedDeviation(15.0, pcOffNom), 1.0, 1e-9);
    CHECK_NEAR(computeOutletNormalizedDeviation(35.0, pcOffNom), 1.0, 1e-9);

    // 2. Full network: PC nozzle flow stays constant across different supply pressures,
    //    and editing nominal flow updates demand without introducing pressure sensitivity.
    auto buildPcProject = [&](double wsHeadM, double nominalFlowLh) {
        Project p = makeEmptyProject(UnitPreset::Metric);
        p.catalog = makeReferenceTestCatalog();
        p.catalog.nozzles.push_back(pcNozzle);
        p.catalog.outlets.push_back(pcOutletCat);

        WaterSupplyEntity ws;
        ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
        ws.position = {0.0, 0.0};
        ws.name = "Water Supply";
        ws.headM = wsHeadM;
        ws.staticHeadM = wsHeadM;
        ws.maxFlowLs = 2.0;
        const EntityId wsId = p.addEntity(ws);

        ControlValveEntity cv;
        cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv.position = {10.0, 0.0};
        cv.catalogValveId = "valve_20mm";
        cv.zoneName = "Zone no. 1";
        cv.downstreamPipeType = ZonePipeType::Z;
        cv.runTime = {1, 0};
        const EntityId cvId = p.addEntity(cv);

        OutletEntity out = pcOutlet;
        out.position = {20.0, 0.0};
        out.flowLh = nominalFlowLh;
        const EntityId outId = p.addEntity(out);

        addPipe(p, wsId, cvId, PipeNetworkRole::Mainline);
        addPipe(p, cvId, outId, PipeNetworkRole::Zone);
        return std::pair{std::move(p), outId};
    };

    auto [pLow, outLowId] = buildPcProject(20.0, 120.0);
    auto [pHigh, outHighId] = buildPcProject(32.0, 120.0);
    auto [pEditedLow, outEdLowId] = buildPcProject(20.0, 180.0);
    auto [pEditedHigh, outEdHighId] = buildPcProject(32.0, 180.0);
    (void)outEdLowId;
    (void)outEdHighId;

    const auto rLow = engine->runDesign(pLow);
    const auto rHigh = engine->runDesign(pHigh);
    const auto rEdLow = engine->runDesign(pEditedLow);
    const auto rEdHigh = engine->runDesign(pEditedHigh);
    REQUIRE(rLow.ok() && rHigh.ok() && rEdLow.ok() && rEdHigh.ok());
    REQUIRE(rLow.value->zones.size() == 1 && rHigh.value->zones.size() == 1);
    REQUIRE(rEdLow.value->zones.size() == 1 && rEdHigh.value->zones.size() == 1);

    CHECK_NEAR(rLow.value->zones[0].totalFlowLh, 120.0, 1e-3);
    CHECK_NEAR(rHigh.value->zones[0].totalFlowLh, 120.0, 1e-3);
    CHECK_NEAR(rEdLow.value->zones[0].totalFlowLh, 180.0, 1e-3);
    CHECK_NEAR(rEdHigh.value->zones[0].totalFlowLh, 180.0, 1e-3);

    const auto* pcLowRes = findOutletResult(rLow.value->zones[0], outLowId);
    const auto* pcHighRes = findOutletResult(rHigh.value->zones[0], outHighId);
    REQUIRE(pcLowRes && pcHighRes);
    CHECK(pcLowRes->isPressureCompensating);
    CHECK_NEAR(pcLowRes->minAllowablePressureM, 15.0, 1e-6);
    CHECK_NEAR(pcLowRes->maxAllowablePressureM, 35.0, 1e-6);
    CHECK(pcHighRes->actualPressureM > pcLowRes->actualPressureM);

    // 3. Mixed-outlet zone: heterogeneous nominal pressures / tolerances.
    Project mixed = makeEmptyProject(UnitPreset::Metric);
    mixed.catalog = makeReferenceTestCatalog();

    WaterSupplyEntity ws;
    ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 35.0;
    ws.staticHeadM = 35.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = mixed.addEntity(ws);

    ControlValveEntity cv;
    cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "valve_25mm";
    cv.zoneName = "Zone Mixed";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.runTime = {1, 0};
    const EntityId cvId = mixed.addEntity(cv);

    HydraulicJunctionEntity junc;
    junc.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    junc.position = {10.0, 0.0};
    junc.permanent = true;
    const EntityId jId = mixed.addEntity(junc);

    OutletEntity outA;
    outA.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outA.position = {15.0, 5.0};
    outA.catalogOutletId = "outlet_lawn_popup";
    outA.linkedNozzleId = "nozzle_16_9";
    outA.targetPressureM = 20.0;
    outA.flowLh = 50.0 * std::sqrt(20.0);
    const EntityId outAId = mixed.addEntity(outA);

    OutletEntity outB;
    outB.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outB.position = {15.0, -5.0};
    outB.catalogOutletId = "outlet_big_impact";
    outB.linkedNozzleId = "nozzle_4_9mm";
    outB.targetPressureM = 30.0;
    outB.flowLh = 95.0 * std::sqrt(30.0);
    const EntityId outBId = mixed.addEntity(outB);

    addPipe(mixed, wsId, cvId, PipeNetworkRole::Mainline);
    addPipe(mixed, cvId, jId, PipeNetworkRole::Zone);
    addPipe(mixed, jId, outAId, PipeNetworkRole::Zone);
    addPipe(mixed, jId, outBId, PipeNetworkRole::Zone);

    const auto mixedRes = engine->runDesign(mixed);
    REQUIRE(mixedRes.ok());
    REQUIRE(mixedRes.value->zones.size() == 1);
    const ZoneDesignSummary& mz = mixedRes.value->zones[0];

    CHECK(mz.mixedLimits);
    CHECK_EQ(mz.limitsDisplayText, std::string("mixed limits"));

    const auto* resA = findOutletResult(mz, outAId);
    const auto* resB = findOutletResult(mz, outBId);
    REQUIRE(resA && resB);

    CHECK_NEAR(resA->nominalPressureM, 20.0, 1e-6);
    CHECK_NEAR(resB->nominalPressureM, 30.0, 1e-6);
    CHECK_NEAR(resA->minAllowablePressureM, 20.0 * std::pow(1.0 - 0.038, 2.0), kPressureTolM);
    CHECK_NEAR(resA->maxAllowablePressureM, 20.0 * std::pow(1.0 + 0.038, 2.0), kPressureTolM);
    CHECK_NEAR(resB->minAllowablePressureM, 30.0 * std::pow(1.0 - 0.05, 2.0), kPressureTolM);
    CHECK_NEAR(resB->maxAllowablePressureM, 30.0 * std::pow(1.0 + 0.05, 2.0), kPressureTolM);

    const double expWorstDev = std::max(resA->normalizedDeviation, resB->normalizedDeviation);
    CHECK_NEAR(mz.worstNormalizedDeviation, expWorstDev, 1e-6);
}

// ============================================================================
// AC-M6-AT04b: DEC-07 — Defaults, non-convergence & deterministic tie-breaking
// ============================================================================
TEST_CASE("AC-M6-AT04b: DesignParameters defaults, deterministic pipe tie-breaking, and non-convergence") {
    // 1. Factory defaults aligned to FQHelp Fig 5-117 / Fig 5-119 (REF-VER-05)
    const DesignParameters defaults;
    CHECK_NEAR(defaults.maxZonePipeVelocityMs, 2.0, 1e-9);
    CHECK_NEAR(defaults.maxMainlinePipeVelocityMs, 1.5, 1e-9);
    CHECK_EQ(defaults.maxVelocityIterations, 1000);
    CHECK_NEAR(defaults.mainlineAnalysisFactor, 0.001, 1e-12);

    // 2. Effective unit price across Wholesale, Retail, and Multiplier (DEC-11)
    SupplierMultiplierEntry sup;
    sup.supplierCode = "SUPM";
    sup.description = "Multiplier Supplier";
    sup.basePrice = BasePriceType::Retail;
    sup.multiplierA = 0.8;
    sup.multiplierB = 0.5;
    sup.multiplierBEnabled = true;
    sup.multiplierC = 0.1;
    sup.multiplierCEnabled = false;
    sup.multiplierD = 0.1;
    sup.multiplierDEnabled = false;

    auto makeCandidate = [](const std::string& id,
                            double actualMm,
                            double allowableM,
                            double wholesale,
                            double retail,
                            int sortOrder,
                            const std::string& supCode = "SUPM") {
        PipeCatalogItem p;
        p.base.id = id;
        p.base.description = id;
        p.base.supplierCode = supCode;
        p.base.usageCode = "Z";
        p.base.wholesaleCost = wholesale;
        p.base.retailPrice = retail;
        p.base.sortOrder = sortOrder;
        p.pipeType = "PVC";
        p.nominalDiameterMm = 20.0;
        p.actualDiameterMm = actualMm;
        p.roughnessC = 145.0;
        p.allowablePressureM = allowableM;
        return p;
    };

    const std::vector<SupplierMultiplierEntry> suppliers{sup};

    DesignParameters wsParams;
    wsParams.defaultPricingType = PricingType::Wholesale;
    wsParams.wholesaleMarginPct = 25.0;

    DesignParameters retParams;
    retParams.defaultPricingType = PricingType::Retail;
    retParams.retailDiscountPct = 10.0;

    DesignParameters mulParams;
    mulParams.defaultPricingType = PricingType::Multiplier;
    mulParams.retailDiscountPct = 20.0;

    const PipeCatalogItem pPriceA = makeCandidate("pipe_cost_a", 21.4, 100.0, 1.00, 10.00, 900);
    const PipeCatalogItem pPriceB = makeCandidate("pipe_cost_b", 21.4, 100.0, 1.10, 4.00, 1);

    CHECK_NEAR(computeEffectiveCatalogUnitPrice(pPriceA.base, wsParams, suppliers), 1.25, 1e-9);
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(pPriceB.base, retParams, suppliers), 3.60, 1e-9);
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(pPriceA.base, mulParams, suppliers),
               10.00 * 0.8 * 0.5 * 0.8,
               1e-9);

    // Tier 1: lowest effective price wins regardless of sortOrder / input order.
    const double testFlowM3s = 0.0002;  // v ~ 0.556 m/s in 21.4 mm pipe
    for (const auto& order : std::vector<std::vector<PipeCatalogItem>>{
             {pPriceA, pPriceB}, {pPriceB, pPriceA}}) {
        const auto selWs = selectPipeByVelocity(testFlowM3s, 1.5, 40.0, order, wsParams, suppliers);
        CHECK(selWs.found);
        CHECK_EQ(selWs.pipeId, std::string("pipe_cost_a"));

        const auto selRet = selectPipeByVelocity(testFlowM3s, 1.5, 40.0, order, retParams, suppliers);
        CHECK(selRet.found);
        CHECK_EQ(selRet.pipeId, std::string("pipe_cost_b"));

        const auto selMul = selectPipeByVelocity(testFlowM3s, 1.5, 40.0, order, mulParams, suppliers);
        CHECK(selMul.found);
        CHECK_EQ(selMul.pipeId, std::string("pipe_cost_b"));
    }

    // Tier 2: equal effective price -> lowest sufficient allowable pressure class (>= 50 m).
    const PipeCatalogItem pClassLow = makeCandidate("pipe_c_40", 21.4, 40.0, 2.0, 2.0, 1);
    const PipeCatalogItem pClassMid = makeCandidate("pipe_c_60", 21.4, 60.0, 2.0, 2.0, 500);
    const PipeCatalogItem pClassHigh = makeCandidate("pipe_c_100", 21.4, 100.0, 2.0, 2.0, 10);
    const auto selClass = selectPipeByVelocity(
        testFlowM3s, 1.5, 50.0, {pClassHigh, pClassLow, pClassMid}, wsParams, suppliers);
    CHECK(selClass.found);
    CHECK_EQ(selClass.pipeId, std::string("pipe_c_60"));

    // Tier 3: equal effective price & equal allowable pressure -> lexicographical CatalogItemId.
    const PipeCatalogItem pIdZ = makeCandidate("pipe_z", 21.4, 80.0, 2.0, 2.0, 1);
    const PipeCatalogItem pIdM = makeCandidate("pipe_m", 21.4, 80.0, 2.0, 2.0, 5);
    const PipeCatalogItem pIdA = makeCandidate("pipe_a", 21.4, 80.0, 2.0, 2.0, 999);
    for (const auto& order : std::vector<std::vector<PipeCatalogItem>>{
             {pIdZ, pIdM, pIdA}, {pIdM, pIdA, pIdZ}, {pIdA, pIdZ, pIdM}}) {
        const auto selId = selectPipeByVelocity(testFlowM3s, 1.5, 50.0, order, wsParams, suppliers);
        CHECK(selId.found);
        CHECK_EQ(selId.pipeId, std::string("pipe_a"));
    }

    // 3. Explicit non-convergence / failure when iteration cap cannot be satisfied.
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);
    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    at02.project.designParameters.maxVelocityIterations = 0;
    const auto nonConvRes = engine->runDesign(at02.project);
    const bool rejectedOrNonConverged =
        !nonConvRes.ok() || (nonConvRes.value.has_value() && !nonConvRes.value->converged);
    CHECK(rejectedOrNonConverged);
}

// ============================================================================
// AC-M6-HYP: Numerical regression tests for UNVERIFIED_AGAINST_REFERENCE
// hypotheses (DEC-02, DEC-04, DEC-06, DEC-09 / REF-VER-01, 03, 04, 06).
// ============================================================================
TEST_CASE("AC-M6-HYP: DEC-02/REF-VER-01 Hazen-Williams equation and 3D length scaling") {
    const double qM3s = 0.0005;
    const double dMm = 25.0;
    const double c = 145.0;
    const double len1 = 10.0;
    const double expected =
        10.674 * len1 * std::pow(qM3s, 1.852) * std::pow(c, -1.852) *
        std::pow(dMm * 0.001, -4.8704);

    CHECK_NEAR(computeHazenWilliamsHeadlossM(qM3s, len1, dMm, c), expected, 1e-9);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(-qM3s, len1, dMm, c), expected, 1e-9);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(0.0, len1, dMm, c), 0.0, 1e-12);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(qM3s, 0.0, dMm, c), 0.0, 1e-12);

    // Linear 3D length scaling: flat 2D == 3D, sloped 3D (dx=3, dy=4, dz=12 => L3D=13 vs L2D=5).
    const double l2d = computePipe3DLengthM({0.0, 0.0}, 0.0, {3.0, 4.0}, 0.0);
    const double l3d = computePipe3DLengthM({0.0, 0.0}, 0.0, {3.0, 4.0}, 12.0);
    CHECK_NEAR(l2d, 5.0, 1e-9);
    CHECK_NEAR(l3d, 13.0, 1e-9);
    const double hf2d = computeHazenWilliamsHeadlossM(qM3s, l2d, dMm, c);
    const double hf3d = computeHazenWilliamsHeadlossM(qM3s, l3d, dMm, c);
    CHECK_NEAR(hf3d / hf2d, 13.0 / 5.0, 1e-9);
}

TEST_CASE("AC-M6-HYP: DEC-04/REF-VER-03 Least-squares valve pressure and PRV branch exclusion") {
    // Pure helper regression checks.
    CHECK(!computeRequiredValvePressureLs({}).has_value());

    const auto single = computeRequiredValvePressureLs({{1, 20.0, 1.5}});
    REQUIRE(single.has_value());
    CHECK_NEAR(*single, 21.5, 1e-9);

    const auto multi = computeRequiredValvePressureLs(
        {{1, 20.0, 1.0}, {2, 22.0, 2.0}, {3, 18.0, 3.0}});
    REQUIRE(multi.has_value());
    CHECK_NEAR(*multi, (21.0 + 24.0 + 21.0) / 3.0, 1e-9);

    // Network test: inline PRV branch MUST be excluded from required downstream valve pressure.
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    Project p = makeEmptyProject(UnitPreset::Metric);
    p.catalog = makeReferenceTestCatalog();

    OtherHydraulicCatalogItem prvCat;
    prvCat.base.id = "prv_test_20";
    prvCat.base.description = "Inline PRV 20mm";
    prvCat.base.supplierCode = "REFV";
    prvCat.base.usageCode = "Y";
    prvCat.inlet = {"THD", ConnectionGender::Female, "T", 20.0};
    prvCat.outlet = {"THD", ConnectionGender::Female, "T", 20.0};
    prvCat.headlossConstant = 0.20;
    prvCat.headlossIndex = 1.85;
    prvCat.headlossIntercept = 0.05;
    prvCat.fittingType = "PRV";
    prvCat.minFlowM3h = 0.05;
    prvCat.maxFlowM3h = 5.0;
    p.catalog.otherHydraulics.push_back(prvCat);

    WaterSupplyEntity ws;
    ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 35.0;
    ws.staticHeadM = 35.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = p.addEntity(ws);

    ControlValveEntity cv;
    cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "valve_25mm";
    cv.zoneName = "Zone PRV";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.runTime = {1, 0};
    const EntityId cvId = p.addEntity(cv);

    HydraulicJunctionEntity j;
    j.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    j.position = {10.0, 0.0};
    j.permanent = true;
    const EntityId jId = p.addEntity(j);

    // Unregulated outlet A: H_nom = 20.0 m
    OutletEntity outA;
    outA.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outA.position = {15.0, 5.0};
    outA.catalogOutletId = "outlet_lawn_popup";
    outA.linkedNozzleId = "nozzle_16_9";
    outA.targetPressureM = 20.0;
    outA.flowLh = 50.0 * std::sqrt(20.0);
    const EntityId outAId = p.addEntity(outA);

    // PRV-regulated branch B: H_nom = 30.0 m (behind PRV set to 18.0 m)
    MiscHydraulicEntity prv;
    prv.base.layer = defaultLayerForEntityType(EntityType::MiscHydraulic);
    prv.position = {15.0, -5.0};
    prv.catalogItemId = prvCat.base.id;
    prv.targetDownstreamPressureM = 18.0;
    const EntityId prvId = p.addEntity(prv);

    OutletEntity outB;
    outB.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outB.position = {20.0, -5.0};
    outB.catalogOutletId = "outlet_big_impact";
    outB.linkedNozzleId = "nozzle_4_9mm";
    outB.targetPressureM = 30.0;
    outB.flowLh = 95.0 * std::sqrt(30.0);
    const EntityId outBId = p.addEntity(outB);

    addPipe(p, wsId, cvId, PipeNetworkRole::Mainline);
    addPipe(p, cvId, jId, PipeNetworkRole::Zone);
    addPipe(p, jId, outAId, PipeNetworkRole::Zone);
    addPipe(p, jId, prvId, PipeNetworkRole::Zone);
    addPipe(p, prvId, outBId, PipeNetworkRole::Zone);

    const auto res = engine->runDesign(p);
    REQUIRE(res.ok());
    REQUIRE(res.value->zones.size() == 1);
    const ZoneDesignSummary& zone = res.value->zones[0];

    const auto* resA = findOutletResult(zone, outAId);
    const auto* resB = findOutletResult(zone, outBId);
    REQUIRE(resA && resB);
    CHECK(!resA->downstreamOfPrv);
    CHECK(resB->downstreamOfPrv);

    // Required DS valve pressure must be determined ONLY by unregulated outlet A.
    CHECK_NEAR(zone.requiredValveDownstreamPressureM,
               resA->nominalPressureM + resA->requiredDropFromValveM,
               kPressureTolM);
}

TEST_CASE("AC-M6-HYP: DEC-06/REF-VER-04 Smooth-pipe roughness C interpolation and riser head change") {
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(5.0), 137.2, 1e-6);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(13.0), 137.2, 1e-6);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(300.0), 150.0, 1e-6);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(500.0), 150.0, 1e-6);

    const double c15 = interpolateSmoothPipeRoughnessC(15.0);
    const double c25 = interpolateSmoothPipeRoughnessC(25.0);
    const double c50 = interpolateSmoothPipeRoughnessC(50.0);
    const double c150 = interpolateSmoothPipeRoughnessC(150.0);
    CHECK(c15 >= 137.2 && c15 <= 150.0);
    CHECK(c25 >= c15);
    CHECK(c50 >= c25);
    CHECK(c150 >= c50 && c150 <= 150.0);

    OutletConnectorCatalogItem riser;
    riser.base.id = "riser_hyp_test";
    riser.heightAboveGroundM = 0.75;
    riser.equivLengthDiameterMm = 15.0;
    riser.hlEquivLengthM = 1.5;

    CHECK_NEAR(computeRiserHeadChangeM(0.0, riser), 0.75, 1e-9);

    const double qM3s = 0.0001;
    const double expHf = computeHazenWilliamsHeadlossM(qM3s, 1.5, 15.0, c15);
    CHECK_NEAR(computeRiserHeadChangeM(qM3s, riser), expHf + 0.75, 1e-9);
}

TEST_CASE("AC-M6-HYP: DEC-09/REF-VER-06 Inline PRV regulating vs DES-602 unadjusted under-pressurized") {
    OtherHydraulicCatalogItem prv;
    prv.base.id = "prv_hyp";
    prv.fittingType = "PRV";
    prv.headlossConstant = 0.4;
    prv.headlossIndex = 1.85;
    prv.headlossIntercept = 0.1;

    const double flowM3h = 2.0;
    const double expLoss = computeValveHeadlossM(flowM3h, 0.4, 1.85, 0.1);
    const double setP = 20.0;

    // 1. Sufficient upstream pressure: actively regulates to setPressureM with no warning.
    const PrvEvaluation reg = evaluateInlinePrv(30.0, setP, flowM3h, prv);
    CHECK(!reg.passiveFullyOpen);
    CHECK(!reg.warning);
    CHECK_NEAR(reg.downstreamHeadM, setP, 1e-9);
    CHECK_NEAR(reg.headlossM, 30.0 - setP, 1e-9);

    // 2. Exact threshold pressure (setP + expLoss): regulates cleanly with no warning.
    const double exactUp = setP + expLoss;
    const PrvEvaluation exact = evaluateInlinePrv(exactUp, setP, flowM3h, prv);
    CHECK(!exact.passiveFullyOpen);
    CHECK(!exact.warning);
    CHECK_NEAR(exact.downstreamHeadM, setP, 1e-9);
    CHECK_NEAR(exact.headlossM, expLoss, 1e-9);

    // 3. Insufficient upstream pressure: DES 602 leaves pressure unadjusted with warning.
    const double lowUp = 18.0;
    const PrvEvaluation pass = evaluateInlinePrv(lowUp, setP, flowM3h, prv);
    CHECK(pass.passiveFullyOpen);
    CHECK(pass.warning);
    CHECK(pass.warningMessage.find("DES 602") != std::string::npos);
    CHECK_NEAR(pass.headlossM, 0.0, 1e-9);
    CHECK_NEAR(pass.downstreamHeadM, lowUp, 1e-9);

    // 4. Marginal upstream pressure (above setP, below setP + loss): still DES 602 unadjusted.
    const double marginalUp = setP + expLoss * 0.5;
    const PrvEvaluation marg = evaluateInlinePrv(marginalUp, setP, flowM3h, prv);
    CHECK(marg.passiveFullyOpen);
    CHECK(marg.warning);
    CHECK_NEAR(marg.headlossM, 0.0, 1e-9);
    CHECK_NEAR(marg.downstreamHeadM, marginalUp, 1e-9);

    // 5. Zero flow: threshold is setP + intercept (0.1).
    const PrvEvaluation zOk = evaluateInlinePrv(setP + 0.1, setP, 0.0, prv);
    CHECK(!zOk.warning);
    CHECK_NEAR(zOk.downstreamHeadM, setP, 1e-9);
    const PrvEvaluation zLow = evaluateInlinePrv(setP + 0.05, setP, 0.0, prv);
    CHECK(zLow.warning);
    CHECK_NEAR(zLow.downstreamHeadM, setP + 0.05, 1e-9);
}

// ============================================================================
// P4: AT-01 split-vs-presplit hydraulic equivalence
// ============================================================================
TEST_CASE("AC-M6-AT01-SPLIT: Split pipe at collinear midpoint yields identical hydraulics to single pipe") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At01Result baseAt01 = makeAt01SingleOutletProject(UnitPreset::Metric);
    At01Result splitAt01 = makeAt01SingleOutletProject(UnitPreset::Metric);

    // Split the zone pipe of splitAt01 at its exact midpoint via a non-permanent junction.
    Project& sp = splitAt01.project;
    const auto* cv = std::get_if<ControlValveEntity>(sp.findEntity(splitAt01.controlValveId));
    const auto* out = std::get_if<OutletEntity>(sp.findEntity(splitAt01.outletId));
    REQUIRE(cv && out);

    HydraulicJunctionEntity mid;
    mid.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    mid.position = {0.5 * (cv->position.x + out->position.x),
                    0.5 * (cv->position.y + out->position.y)};
    mid.permanent = false;
    const EntityId midId = sp.addEntity(mid);

    sp.entities.erase(splitAt01.zonePipeId);
    addPipe(sp, splitAt01.controlValveId, midId, PipeNetworkRole::Zone);
    addPipe(sp, midId, splitAt01.outletId, PipeNetworkRole::Zone);

    DesignRunOptions opts;
    opts.applyResultsToProject = true;
    const auto rBase = engine->runDesign(baseAt01.project, opts);
    const auto rSplit = engine->runDesign(splitAt01.project, opts);
    REQUIRE(rBase.ok() && rSplit.ok());
    REQUIRE(rBase.value->zones.size() == 1 && rSplit.value->zones.size() == 1);

    const auto& zB = rBase.value->zones[0];
    const auto& zS = rSplit.value->zones[0];
    CHECK_NEAR(zS.totalFlowLs, zB.totalFlowLs, 1e-6);
    CHECK_NEAR(zS.presentValveDownstreamPressureM, zB.presentValveDownstreamPressureM, 1e-4);
    CHECK_NEAR(zS.requiredValveDownstreamPressureM, zB.requiredValveDownstreamPressureM, 1e-4);
    CHECK_NEAR(zS.minActualOutletPressureM, zB.minActualOutletPressureM, 1e-4);
    CHECK_NEAR(zS.maxActualOutletPressureM, zB.maxActualOutletPressureM, 1e-4);
    CHECK_NEAR(zS.valveHeadlossM, zB.valveHeadlossM, 1e-4);
}

// ============================================================================
// P4: AT-02b L -> Z re-run test
// ============================================================================
TEST_CASE("AC-M6-AT02b-RERUN: Switching designed L zone to Z and re-running Design selects Z pipes") {
    auto engine = createHydraulicDesignEngine();
    REQUIRE(engine != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& proj = at02.project;

    // 1. Initial design run with ZonePipeType::L.
    DesignRunOptions opts;
    opts.applyResultsToProject = true;
    const auto rL = engine->runDesign(proj, opts);
    REQUIRE(rL.ok());
    REQUIRE(rL.value->zones.size() == 1);
    CHECK_EQ(rL.value->zones[0].pipeType, ZonePipeType::L);
    for (const auto& pr : rL.value->pipeResults) {
        if (pr.role == PipeNetworkRole::Zone) {
            const auto* pc = findPipeCatalogItem(proj.catalog, pr.assignedCatalogPipeId);
            REQUIRE(pc != nullptr);
            CHECK(usageContains(pc->base.usageCode, 'L'));
        }
    }

    // 2. Switch ControlValve downstreamPipeType from L -> Z and re-run Design.
    auto* cvMut = std::get_if<ControlValveEntity>(proj.findEntityMutable(at02.controlValveId));
    REQUIRE(cvMut != nullptr);
    cvMut->downstreamPipeType = ZonePipeType::Z;

    const auto rZ = engine->runDesign(proj, opts);
    REQUIRE(rZ.ok());
    REQUIRE(rZ.value->zones.size() == 1);
    CHECK_EQ(rZ.value->zones[0].pipeType, ZonePipeType::Z);
    for (const auto& pr : rZ.value->pipeResults) {
        if (pr.role == PipeNetworkRole::Zone) {
            const auto* pc = findPipeCatalogItem(proj.catalog, pr.assignedCatalogPipeId);
            REQUIRE(pc != nullptr);
            CHECK(usageContains(pc->base.usageCode, 'Z'));
        }
    }
}
