// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <set>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/project.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

OutletCatalogItem makeOutletItem(const std::string& id,
                                 OutletArcType arcType,
                                 double defaultArcDeg = 360.0,
                                 double defaultPressureM = 20.0,
                                 double defaultFlowLh = 500.0) {
    OutletCatalogItem item;
    item.base.id = id;
    item.base.description = "Test Outlet " + id;
    item.base.supplierCode = "TEST";
    item.arcType = arcType;
    item.defaultArcDeg = defaultArcDeg;
    item.defaultPressureM = defaultPressureM;
    item.defaultFlowLh = defaultFlowLh;
    item.pressureToleranceAbovePct = 10.0;
    item.pressureToleranceBelowPct = 10.0;
    return item;
}

NozzleCatalogItem makeNozzleItem(const std::string& id,
                                 double k,
                                 double n,
                                 double kr,
                                 double nr,
                                 double minP,
                                 double maxP,
                                 double arcDeg = 360.0) {
    NozzleCatalogItem nz;
    nz.base.id = id;
    nz.base.description = "Test Nozzle " + id;
    nz.base.supplierCode = "TEST";
    nz.flowConstant = k;
    nz.flowIndex = n;
    nz.radiusEqA = kr;
    nz.radiusEqB = nr;
    nz.minPressureM = minP;
    nz.maxPressureM = maxP;
    nz.arcDeg = arcDeg;
    return nz;
}

int countEntityType(const Project& project, EntityType type) {
    int count = 0;
    for (const auto& [_, ent] : project.entities) {
        if (getEntityType(ent) == type) {
            ++count;
        }
    }
    return count;
}

int countPipesWithRole(const Project& project, PipeNetworkRole role) {
    int count = 0;
    for (const auto& [_, ent] : project.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            if (p->networkRole == role) {
                ++count;
            }
        }
    }
    return count;
}

int degreeOfNode(const Project& project, EntityId nodeId) {
    int deg = 0;
    for (const auto& [_, ent] : project.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            if (p->startNodeId == nodeId || p->endNodeId == nodeId) {
                ++deg;
            }
        }
    }
    return deg;
}

int wireDegreeOfNode(const Project& project, EntityId nodeId) {
    int deg = 0;
    for (const auto& [_, ent] : project.entities) {
        if (const auto* w = std::get_if<WireEntity>(&ent)) {
            if (w->startNodeId == nodeId || w->endNodeId == nodeId) {
                ++deg;
            }
        }
    }
    return deg;
}

}  // namespace

TEST_CASE("Outlet coupling: DemandPoint is pressure-independent with tolerance check") {
    auto dp = makeOutletItem("DP1", OutletArcType::DemandPoint, 360.0, 20.0, 420.0);

    auto r1 = evaluateOutletFromPressure(dp, nullptr, 20.0, 90.0);
    REQUIRE(r1.ok());
    CHECK_NEAR(r1.value->flowLh, 420.0, 1e-9);
    CHECK_NEAR(r1.value->radiusM, 0.0, 1e-9);
    CHECK_NEAR(r1.value->intensityMmh, 0.0, 1e-9);
    CHECK(!r1.value->pressureOutsideRecommended);

    auto r2 = evaluateOutletFromPressure(dp, nullptr, 25.0, 180.0);
    REQUIRE(r2.ok());
    CHECK_NEAR(r2.value->flowLh, 420.0, 1e-9);
    CHECK(r2.value->pressureOutsideRecommended);
    CHECK(!r2.value->warningMessage.empty());

    auto rf = evaluateOutletFromFlow(dp, nullptr, 600.0, 180.0, 19.5);
    REQUIRE(rf.ok());
    CHECK_NEAR(rf.value->pressureM, 19.5, 1e-9);
    CHECK_NEAR(rf.value->flowLh, 600.0, 1e-9);
    CHECK(!rf.value->pressureOutsideRecommended);
}

TEST_CASE("Outlet coupling: Fixed, Variable, Matched, and PC (n=0) nozzles") {
    auto nz = makeNozzleItem("NZ1", 100.0, 0.5, 2.0, 0.25, 15.0, 30.0);

    // Fixed uses catalog defaultArcDeg and ignores passed arcDeg
    auto fixed = makeOutletItem("O_FIX", OutletArcType::Fixed, 180.0);
    CHECK(!evaluateOutletFromPressure(fixed, nullptr, 20.0, 90.0).ok());
    CHECK(!evaluateOutletFromPressure(fixed, &nz, 0.0, 90.0).ok());

    auto rf = evaluateOutletFromPressure(fixed, &nz, 25.0, 45.0);
    REQUIRE(rf.ok());
    CHECK_NEAR(rf.value->arcDeg, 180.0, 1e-9);
    CHECK_NEAR(rf.value->flowLh, 100.0 * std::sqrt(25.0), 1e-9);
    CHECK_NEAR(rf.value->radiusM, 2.0 * std::pow(25.0, 0.25), 1e-9);
    CHECK_NEAR(rf.value->intensityMmh,
               computeSingleOutletIntensityMmh(rf.value->flowLh, rf.value->radiusM, 180.0),
               1e-9);
    CHECK(!rf.value->pressureOutsideRecommended);

    // Variable clamps arcDeg and warns outside recommended pressure range
    auto var = makeOutletItem("O_VAR", OutletArcType::Variable, 180.0);
    auto rv90 = evaluateOutletFromPressure(var, &nz, 10.0, 90.0);
    auto rv180 = evaluateOutletFromPressure(var, &nz, 10.0, 180.0);
    auto rvClamp = evaluateOutletFromPressure(var, &nz, 20.0, 500.0);
    REQUIRE(rv90.ok() && rv180.ok() && rvClamp.ok());
    CHECK(rv90.value->pressureOutsideRecommended);
    CHECK_NEAR(rv90.value->flowLh, rv180.value->flowLh, 1e-9);
    CHECK_NEAR(rv90.value->intensityMmh, 2.0 * rv180.value->intensityMmh, 1e-9);
    CHECK_NEAR(rvClamp.value->arcDeg, 360.0, 1e-9);

    // Matched scales flow with arc/360 and keeps intensity constant; inverse round-trips
    auto matched = makeOutletItem("O_MAT", OutletArcType::Matched, 360.0);
    auto rm90 = evaluateOutletFromPressure(matched, &nz, 20.0, 90.0);
    auto rm360 = evaluateOutletFromPressure(matched, &nz, 20.0, 360.0);
    REQUIRE(rm90.ok() && rm360.ok());
    CHECK_NEAR(rm90.value->flowLh, 0.25 * rm360.value->flowLh, 1e-9);
    CHECK_NEAR(rm90.value->intensityMmh, rm360.value->intensityMmh, 1e-9);

    auto rmInv = evaluateOutletFromFlow(matched, &nz, rm90.value->flowLh, 90.0, 12.0);
    REQUIRE(rmInv.ok());
    CHECK_NEAR(rmInv.value->pressureM, 20.0, 1e-9);

    // Pressure-compensating nozzle (n = 0, DEC-05)
    auto pcNz = makeNozzleItem("NZ_PC", 360.0, 0.0, 3.0, 0.0, 12.0, 28.0);
    auto rpc1 = evaluateOutletFromPressure(matched, &pcNz, 15.0, 180.0);
    auto rpc2 = evaluateOutletFromPressure(matched, &pcNz, 25.0, 180.0);
    auto rpcLow = evaluateOutletFromPressure(matched, &pcNz, 10.0, 180.0);
    REQUIRE(rpc1.ok() && rpc2.ok() && rpcLow.ok());
    CHECK_NEAR(rpc1.value->flowLh, 180.0, 1e-9);
    CHECK_NEAR(rpc2.value->flowLh, 180.0, 1e-9);
    CHECK(!rpc1.value->pressureOutsideRecommended);
    CHECK(rpcLow.value->pressureOutsideRecommended);

    auto rpcFlow = evaluateOutletFromFlow(matched, &pcNz, 240.0, 180.0, 20.0);
    REQUIRE(rpcFlow.ok());
    CHECK_NEAR(rpcFlow.value->pressureM, 20.0, 1e-9);
    CHECK_NEAR(rpcFlow.value->flowLh, 240.0, 1e-9);
    CHECK(!rpcFlow.value->pressureOutsideRecommended);
}

TEST_CASE("AT-01 inline control valve split, role classification, delete block & restore") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 0.67;
    auto wsRes = engine->placeWaterSupply(proj, ws);
    REQUIRE(wsRes.ok());
    const EntityId wsId = wsRes.value->placedId;
    CHECK(std::get<WaterSupplyEntity>(*proj.findEntity(wsId)).name == "Water Supply No 1");

    // Singleton WS rejection
    WaterSupplyEntity ws2;
    ws2.position = {5.0, 5.0};
    CHECK(engine->placeWaterSupply(proj, ws2).error == ErrorCode::LimitExceeded);

    // Continuous pipe from WS (0,0) to (30,0)
    PipeEntity proto;
    proto.catalogPipeId = "PIPE_COMP";
    proto.computerSized = true;
    proto.permanentJunctions = true;
    proto.lineWidth = 2.0;
    auto pipeRes = engine->placePipeSegment(proj, {0.0, 0.0}, {30.0, 0.0}, proto);
    REQUIRE(pipeRes.ok());
    CHECK(pipeRes.value->createdJunctionIds.size() == 1);
    const EntityId rightJId = pipeRes.value->createdJunctionIds[0];

    // Outlet at (30,0) replaces right junction and creates wetted radius arc
    OutletEntity outlet;
    outlet.position = {30.0, 0.0};
    outlet.radiusM = 5.0;
    outlet.arcDeg = 180.0;
    outlet.flowLh = 720.0;  // 0.2 L/s
    auto outRes = engine->placeOutlet(proj, outlet);
    REQUIRE(outRes.ok());
    CHECK(outRes.value->replacedJunctionIds.size() == 1);
    CHECK(outRes.value->replacedJunctionIds[0] == rightJId);
    CHECK(proj.findEntity(rightJId) == nullptr);
    CHECK(countEntityType(proj, EntityType::HydraulicJunction) == 0);
    const EntityId outId = outRes.value->placedId;
    CHECK(std::get<OutletEntity>(*proj.findEntity(outId)).wettedRadius.has_value());

    // Place ControlValve midway at (15,0) -> splits pipe into Mainline + Zone
    ControlValveEntity cv;
    cv.position = {15.0, 0.0};
    cv.downstreamPipeType = ZonePipeType::Z;
    auto cvRes = engine->placeControlValve(proj, cv);
    REQUIRE(cvRes.ok());
    CHECK(cvRes.value->createdPipeIds.size() == 2);
    const EntityId cvId = cvRes.value->placedId;
    CHECK(std::get<ControlValveEntity>(*proj.findEntity(cvId)).zoneName == "Zone no. 1");

    // Verify split preserved pipe metadata
    for (EntityId pid : cvRes.value->createdPipeIds) {
        const auto& p = std::get<PipeEntity>(*proj.findEntity(pid));
        CHECK(p.catalogPipeId == "PIPE_COMP");
        CHECK(p.computerSized == true);
        CHECK(p.permanentJunctions == true);
        CHECK_NEAR(p.lineWidth, 2.0, 1e-9);
    }
    CHECK(countPipesWithRole(proj, PipeNetworkRole::Mainline) == 1);
    CHECK(countPipesWithRole(proj, PipeNetworkRole::Zone) == 1);

    // AT-03d: deleting control valve joining Mainline and Zone blocked
    auto delCv = engine->deleteHydraulicEntity(proj, cvId);
    CHECK(!delCv.ok());
    CHECK(delCv.error == ErrorCode::TopologicalViolation);

    // Deleting outlet restores HydraulicJunction at (30,0)
    auto delOut = engine->deleteHydraulicEntity(proj, outId);
    REQUIRE(delOut.ok());
    CHECK(countEntityType(proj, EntityType::HydraulicJunction) == 1);

    // Find the zone pipe and delete it; non-permanent restored junction cleans up
    EntityId zonePipeId = kInvalidEntityId;
    for (const auto& [id, ent] : proj.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            if (p->networkRole == PipeNetworkRole::Zone) {
                zonePipeId = id;
            }
        }
    }
    REQUIRE(zonePipeId != kInvalidEntityId);
    REQUIRE(engine->deleteHydraulicEntity(proj, zonePipeId).ok());
    CHECK(countEntityType(proj, EntityType::HydraulicJunction) == 0);

    // Now CV only has mainline pipe attached so deletion succeeds and restores a junction
    REQUIRE(engine->deleteHydraulicEntity(proj, cvId).ok());
    CHECK(countEntityType(proj, EntityType::HydraulicJunction) == 1);
}

TEST_CASE("AT-02 steps 1-9 layout: symbol scaling, wetted arcs, midpoint T-split & live flow") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    auto gardenOutlet = makeOutletItem("GARDEN", OutletArcType::Matched, 90.0, 20.0);
    auto gardenNozzle = makeNozzleItem("NZ10", 160.0, 0.5, 2.5, 0.1, 12.0, 30.0);
    proj.catalog.outlets.push_back(gardenOutlet);
    proj.catalog.nozzles.push_back(gardenNozzle);

    // Water supply at (10.0, 1.75)
    WaterSupplyEntity ws;
    ws.position = {10.0, 1.75};
    ws.headM = 21.0;
    ws.staticHeadM = 21.0;
    ws.maxFlowLs = 40.0 / 60.0;  // 40 L/min
    auto wsRes = engine->placeWaterSupply(proj, ws);
    REQUIRE(wsRes.ok());

    // Update base database symbol size
    REQUIRE(engine->updateBaseDatabaseSymbolSize(proj, 0.5, true).ok());
    CHECK_NEAR(proj.workspace.baseDatabaseSymbolSizeM, 0.5, 1e-9);
    const int wsSym = std::get<WaterSupplyEntity>(*proj.findEntity(wsRes.value->placedId)).symbolSize;
    CHECK(wsSym >= 1 && wsSym <= 10);

    auto eval = evaluateOutletFromPressure(gardenOutlet, &gardenNozzle, 20.0, 90.0);
    REQUIRE(eval.ok());
    const double qLh = eval.value->flowLh;

    auto placeCorner = [&](Point2D pt, double startAngle) -> EntityId {
        OutletEntity o;
        o.position = pt;
        o.catalogOutletId = "GARDEN";
        o.linkedNozzleId = "NZ10";
        o.targetPressureM = 20.0;
        o.flowLh = qLh;
        o.arcDeg = 90.0;
        o.radiusM = eval.value->radiusM;
        auto res = engine->placeOutlet(proj, o);
        REQUIRE(res.ok());
        REQUIRE(engine->updateOutletWettedArc(proj, res.value->placedId, startAngle, 90.0).ok());
        return res.value->placedId;
    };

    const EntityId oBL = placeCorner({0.0, 0.0}, 0.0);
    const EntityId oTL = placeCorner({0.0, 3.5}, 270.0);
    const EntityId oTR = placeCorner({3.5, 3.5}, 180.0);
    const EntityId oBR = placeCorner({3.5, 0.0}, 90.0);
    (void)oBL;
    (void)oTL;

    PipeEntity pipeProto;
    pipeProto.computerSized = true;
    pipeProto.lineWidth = 2.0;
    REQUIRE(engine->placePipeSegment(proj, {0.0, 3.5}, {3.5, 3.5}, pipeProto).ok());
    REQUIRE(engine->placePipeSegment(proj, {3.5, 3.5}, {3.5, 0.0}, pipeProto).ok());
    REQUIRE(engine->placePipeSegment(proj, {3.5, 0.0}, {0.0, 0.0}, pipeProto).ok());

    // Branch from WS (10.0, 1.75) to midpoint (3.5, 1.75) of (O_TR, O_BR)
    auto branch = engine->placePipeSegment(proj, {10.0, 1.75}, {3.5, 1.75}, pipeProto);
    REQUIRE(branch.ok());
    CHECK(branch.value->createdJunctionIds.size() == 1);
    CHECK(branch.value->createdPipeIds.size() == 2);
    const EntityId midJId = branch.value->createdJunctionIds[0];
    CHECK(degreeOfNode(proj, midJId) == 3);

    // Check equal split lengths (1.75 m each)
    for (EntityId pid : branch.value->createdPipeIds) {
        const auto info = engine->computeObjectInfo(proj, {pid});
        CHECK_NEAR(info.cumulativeLength2dM, 1.75, 1e-3);
    }
    (void)oTR;
    (void)oBR;

    // Live flow check before valve
    auto live = engine->computeLiveFlow(proj);
    CHECK(live.hasWaterSupply);
    CHECK(live.connectedOutletCount == 4);
    CHECK_NEAR(live.connectedZoneFlowLs, (4.0 * qLh) / 3600.0, 1e-9);
    CHECK(!live.exceedsSupply);

    // Place control valve on supply branch at (6.75, 1.75)
    ControlValveEntity cv;
    cv.position = {6.75, 1.75};
    cv.downstreamPipeType = ZonePipeType::L;
    auto cvRes = engine->placeControlValve(proj, cv);
    REQUIRE(cvRes.ok());
    CHECK(countPipesWithRole(proj, PipeNetworkRole::Mainline) == 1);
    CHECK(countPipesWithRole(proj, PipeNetworkRole::Zone) == 5);

    // Verify selectConnected includes all 7 nodes + 6 pipes = 13 entities
    const auto conn = engine->selectConnected(proj, wsRes.value->placedId);
    CHECK(conn.size() == 13);

    // Lower supply max flow -> exceedsSupply becomes true
    std::get<WaterSupplyEntity>(*proj.findEntityMutable(wsRes.value->placedId)).maxFlowLs =
        0.01;
    auto liveOver = engine->computeLiveFlow(proj);
    CHECK(liveOver.exceedsSupply);
}

TEST_CASE("Pipe limits, degree caps, rollback, rubberband move & object info") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    // Zero-length rejection
    PipeEntity proto;
    CHECK(engine->placePipeSegment(proj, {1.0, 1.0}, {1.0, 1.0}, proto).error ==
          ErrorCode::InvalidArgument);

    // Create hub junction with 4 pipes (allowed) and reject 5th
    REQUIRE(engine->placePipeSegment(proj, {0.0, 0.0}, {10.0, 0.0}, proto).ok());
    REQUIRE(engine->placePipeSegment(proj, {0.0, 0.0}, {-10.0, 0.0}, proto).ok());
    REQUIRE(engine->placePipeSegment(proj, {0.0, 0.0}, {0.0, 10.0}, proto).ok());
    auto p4 = engine->placePipeSegment(proj, {0.0, 0.0}, {0.0, -10.0}, proto);
    REQUIRE(p4.ok());

    const std::size_t countBeforeFail = proj.entities.size();
    auto p5 = engine->placePipeSegment(proj, {0.0, 0.0}, {5.0, 5.0}, proto);
    CHECK(!p5.ok());
    CHECK(proj.entities.size() == countBeforeFail);  // atomic rollback

    // Duplicate parallel pipe rejected
    auto dup = engine->placePipeSegment(proj, {0.0, 0.0}, {10.0, 0.0}, proto);
    CHECK(!dup.ok());
    CHECK(proj.entities.size() == countBeforeFail);

    // Pump max degree = 2
    PumpEntity pump;
    pump.position = {20.0, 0.0};
    auto pumpRes = engine->placePump(proj, pump);
    REQUIRE(pumpRes.ok());
    REQUIRE(engine->placePipeSegment(proj, {20.0, 0.0}, {25.0, 0.0}, proto).ok());
    REQUIRE(engine->placePipeSegment(proj, {20.0, 0.0}, {15.0, 0.0}, proto).ok());
    CHECK(!engine->placePipeSegment(proj, {20.0, 0.0}, {20.0, 5.0}, proto).ok());

    // Rubberband move on pipe shifts both endpoints
    REQUIRE(engine->moveHydraulicEntity(proj, p4.value->placedId, {2.0, 3.0}).ok());
    const auto& movedPipe = std::get<PipeEntity>(*proj.findEntity(p4.value->placedId));
    const auto& startJ = std::get<HydraulicJunctionEntity>(*proj.findEntity(movedPipe.startNodeId));
    const auto& endJ = std::get<HydraulicJunctionEntity>(*proj.findEntity(movedPipe.endNodeId));
    CHECK_NEAR(startJ.position.x, 2.0, 1e-9);
    CHECK_NEAR(startJ.position.y, 3.0, 1e-9);
    CHECK_NEAR(endJ.position.x, 2.0, 1e-9);
    CHECK_NEAR(endJ.position.y, -7.0, 1e-9);

    // ObjectInfo aggregates length, area, flow, elevation
    HydraulicJunctionEntity ej;
    ej.position = {50.0, 0.0};
    setUserJunctionElevation(ej, 4.0);  // hand-entered (D-R2-1); a bare cache reads as 0
    auto ejRes = engine->placeHydraulicJunction(proj, ej);
    REQUIRE(ejRes.ok());
    const auto ejInfo = engine->computeObjectInfo(proj, {ejRes.value->placedId});
    CHECK(ejInfo.elevationM.has_value());
    CHECK_NEAR(*ejInfo.elevationM, 4.0, 1e-9);
    CHECK(ejInfo.elevationUserSet);

    IrrigationAreaEntity area;
    area.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 5.0}, {0.0, 5.0}};
    const EntityId areaId = proj.addEntity(area);

    OutletEntity o;
    o.position = {60.0, 0.0};
    o.flowLh = 360.0;
    auto oRes = engine->placeOutlet(proj, o);
    REQUIRE(oRes.ok());

    const auto multiInfo =
        engine->computeObjectInfo(proj, {p4.value->placedId, areaId, oRes.value->placedId});
    CHECK(multiInfo.selectedCount == 3);
    CHECK_NEAR(multiInfo.cumulativeLength2dM, 10.0, 1e-9);
    CHECK_NEAR(multiInfo.cumulativeAreaM2, 50.0, 1e-9);
    CHECK_NEAR(multiInfo.cumulativeNominalFlowLs, 0.1, 1e-9);
}

TEST_CASE("Wetted arc update rescales Matched flow and normalizes angles") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    auto matched = makeOutletItem("MAT", OutletArcType::Matched, 360.0, 20.0);
    proj.catalog.outlets.push_back(matched);

    OutletEntity o;
    o.position = {0.0, 0.0};
    o.catalogOutletId = "MAT";
    o.flowLh = 400.0;
    o.arcDeg = 360.0;
    o.radiusM = 4.0;
    auto res = engine->placeOutlet(proj, o);
    REQUIRE(res.ok());

    REQUIRE(engine->updateOutletWettedArc(proj, res.value->placedId, -90.0, 90.0).ok());
    const auto& updated = std::get<OutletEntity>(*proj.findEntity(res.value->placedId));
    CHECK_NEAR(updated.arcDeg, 90.0, 1e-9);
    CHECK_NEAR(updated.orientationDeg, 270.0, 1e-9);
    CHECK_NEAR(updated.flowLh, 100.0, 1e-9);
    REQUIRE(updated.wettedRadius.has_value());
    CHECK_NEAR(updated.wettedRadius->startAngleDeg, 270.0, 1e-9);
    CHECK_NEAR(updated.wettedRadius->includedAngleDeg, 90.0, 1e-9);
}

TEST_CASE("Sprayline macro: fixed, even-fit, and >120% radius warning") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    auto outletItem = makeOutletItem("SP_O", OutletArcType::Fixed, 360.0, 20.0);
    auto nzItem = makeNozzleItem("SP_N", 100.0, 0.5, 2.0, 0.0, 10.0, 30.0);  // R = 2.0 m
    proj.catalog.outlets.push_back(outletItem);
    proj.catalog.nozzles.push_back(nzItem);

    // Fixed spacing: 0..10 step 3 offset 1 -> positions 1, 4, 7, 10 (4 outlets, 3 pipes)
    SpraylineParams fixedP;
    fixedP.start = {0.0, 0.0};
    fixedP.end = {10.0, 0.0};
    fixedP.catalogOutletId = "SP_O";
    fixedP.linkedNozzleId = "SP_N";
    fixedP.outletSpacingM = 3.0;
    fixedP.offsetM = 1.0;
    fixedP.fixedSpacing = true;
    auto rFixed = engine->placeSprayline(proj, fixedP);
    REQUIRE(rFixed.ok());
    CHECK(rFixed.value->outletIds.size() == 4);
    // WP5: leading 0->1 piece (offset) + 1->4, 4->7, 7->10 = 4 pipes.
    CHECK(rFixed.value->pipeIds.size() == 4);
    CHECK_NEAR(rFixed.value->actualSpacingM, 3.0, 1e-9);
    CHECK(rFixed.value->spacingExceeds120PctRadiusWarning);  // 3.0 > 1.2 * 2.0 = 2.4

    // Even-fit spacing: 0..10 with offset 0, target spacing 2.4 -> k=4, actual=2.5
    auto proj2 = Project::createNew(UnitPreset::Metric);
    proj2.catalog = proj.catalog;
    SpraylineParams fitP = fixedP;
    fitP.offsetM = 0.0;
    fitP.outletSpacingM = 2.4;
    fitP.fixedSpacing = false;
    auto rFit = engine->placeSprayline(proj2, fitP);
    REQUIRE(rFit.ok());
    CHECK(rFit.value->outletIds.size() == 5);
    CHECK(rFit.value->pipeIds.size() == 4);
    CHECK_NEAR(rFit.value->actualSpacingM, 2.5, 1e-9);
    CHECK(rFit.value->spacingExceeds120PctRadiusWarning);

    // Invalid params rejected
    SpraylineParams bad = fixedP;
    bad.offsetM = 12.0;
    CHECK(!engine->placeSprayline(proj2, bad).ok());
}

TEST_CASE("Autohead macro: overlap spacing & polygon containment") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    auto outletItem = makeOutletItem("AH_O", OutletArcType::Fixed, 360.0, 20.0);
    auto nzItem = makeNozzleItem("AH_N", 100.0, 0.5, 4.0, 0.0, 10.0, 30.0);  // R = 4.0 m
    proj.catalog.outlets.push_back(outletItem);
    proj.catalog.nozzles.push_back(nzItem);

    AutoheadParams p;
    p.polygon = {{0.0, 0.0}, {8.0, 0.0}, {8.0, 8.0}, {0.0, 8.0}};
    p.catalogOutletId = "AH_O";
    p.linkedNozzleId = "AH_N";
    p.minOverlapPct = 40.0;
    p.maxOverlapPct = 60.0;  // mid = 50% -> spacing = 1.0 * R = 4.0 m

    auto res = engine->placeAutohead(proj, p);
    REQUIRE(res.ok());
    CHECK_NEAR(res.value->chosenSpacingM, 4.0, 1e-9);
    CHECK(res.value->outletIds.size() == 9);  // 3x3 grid at 0, 4, 8
}

TEST_CASE("ConnectUnconnectedOutlets: snap, stub pipe, and out-of-range skip") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    PipeEntity proto;
    proto.catalogPipeId = "MAIN_P";
    REQUIRE(engine->placePipeSegment(proj, {0.0, 0.0}, {20.0, 0.0}, proto).ok());

    PlacementOptions placeOnly;
    placeOnly.snapBehavior = DefaultSnapBehavior::Place;

    // 1. Within snap tolerance -> snaps directly
    OutletEntity oSnap;
    oSnap.position = {5.0, 0.1};
    REQUIRE(engine->placeOutlet(proj, oSnap, placeOnly).ok());

    // 2. Within maxConnectingPipeLengthM -> adds connecting stub pipe
    OutletEntity oStub;
    oStub.position = {12.0, 3.0};
    REQUIRE(engine->placeOutlet(proj, oStub, placeOnly).ok());

    // 3. Out of range -> skipped
    OutletEntity oFar;
    oFar.position = {15.0, 12.0};
    REQUIRE(engine->placeOutlet(proj, oFar, placeOnly).ok());

    ConnectOutletsParams params;
    params.maxConnectingPipeLengthM = 5.0;
    params.snapToleranceM = 0.25;
    params.matchNearestPipe = true;

    auto res = engine->connectUnconnectedOutlets(proj, params);
    REQUIRE(res.ok());
    CHECK(res.value->snappedDirectlyCount == 1);
    CHECK(res.value->connectedCount == 1);
    CHECK(res.value->skippedOutOfRangeCount == 1);
}

TEST_CASE("DEC-18 convertGeometryToWaterSupply singleton enforcement") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    const EntityId lineId = proj.addEntity(makeSingleLine({0.0, 0.0}, {5.0, 0.0}));
    const EntityId ptId = proj.addEntity(makePointEntity({2.0, 3.0}));
    const EntityId circleId = proj.addEntity(makeCircleCenterRadius({8.0, 9.0}, 1.0));

    WaterSupplyEntity proto;
    proto.headM = 25.0;
    proto.maxFlowLs = 1.0;

    // Line rejected
    CHECK(!engine->convertGeometryToWaterSupply(proj, lineId, proto).ok());

    // Point succeeds and removes source geometry
    auto wsId = engine->convertGeometryToWaterSupply(proj, ptId, proto);
    REQUIRE(wsId.ok());
    CHECK(proj.findEntity(ptId) == nullptr);
    const auto& ws = std::get<WaterSupplyEntity>(*proj.findEntity(*wsId.value));
    CHECK_NEAR(ws.position.x, 2.0, 1e-9);
    CHECK_NEAR(ws.position.y, 3.0, 1e-9);

    // Second conversion (even valid Circle) rejected because WaterSupply already exists
    CHECK(engine->convertGeometryToWaterSupply(proj, circleId, proto).error ==
          ErrorCode::LimitExceeded);
    CHECK(proj.findEntity(circleId) != nullptr);
}

TEST_CASE("Electrical placement: junction replacement, wire split, and 4-wire cap") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    // Wire from (0,0) to (10,0) creates 2 ElectricalJunctions
    auto w1 = engine->placeWireSegment(proj, {0.0, 0.0}, {10.0, 0.0}, "W14");
    REQUIRE(w1.ok());
    CHECK(w1.value->createdJunctionIds.size() == 2);
    const EntityId j0 = w1.value->createdJunctionIds[0];

    // Controller at (0,0) replaces ElectricalJunction j0
    ControllerEntity ctrl;
    ctrl.position = {0.0, 0.0};
    ctrl.name = "Ctrl 1";
    auto cRes = engine->placeElectricalNode(proj, ctrl);
    REQUIRE(cRes.ok());
    CHECK(cRes.value->replacedJunctionIds.size() == 1);
    CHECK(cRes.value->replacedJunctionIds[0] == j0);
    CHECK(proj.findEntity(j0) == nullptr);

    // Light midway at (5,0) splits wire into 2
    LightEntity light;
    light.position = {5.0, 0.0};
    auto lRes = engine->placeElectricalNode(proj, light);
    REQUIRE(lRes.ok());
    CHECK(lRes.value->createdPipeIds.size() == 2);

    // ElectricalJunction at (20,0) capped at 4 wires
    auto ew1 = engine->placeWireSegment(proj, {20.0, 0.0}, {25.0, 0.0}, "W14");
    REQUIRE(ew1.ok());
    const EntityId hubJ = ew1.value->createdJunctionIds[0];
    REQUIRE(engine->placeWireSegment(proj, {20.0, 0.0}, {15.0, 0.0}, "W14").ok());
    REQUIRE(engine->placeWireSegment(proj, {20.0, 0.0}, {20.0, 5.0}, "W14").ok());
    REQUIRE(engine->placeWireSegment(proj, {20.0, 0.0}, {20.0, -5.0}, "W14").ok());
    CHECK(wireDegreeOfNode(proj, hubJ) == 4);
    CHECK(engine->placeWireSegment(proj, {20.0, 0.0}, {22.0, 2.0}, "W14").error ==
          ErrorCode::LimitExceeded);
}

TEST_CASE("updateBaseDatabaseSymbolSize clamps symbolSize to [1, 10] (FH-P2-19)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    WaterSupplyEntity wsLow;
    wsLow.position = {0.0, 0.0};
    wsLow.symbolSize = 0;
    const EntityId wsLowId = proj.addEntity(wsLow);

    WaterSupplyEntity wsTen;
    wsTen.position = {5.0, 0.0};
    wsTen.symbolSize = 10;
    const EntityId wsTenId = proj.addEntity(wsTen);

    WaterSupplyEntity wsHigh;
    wsHigh.position = {10.0, 0.0};
    wsHigh.symbolSize = 15;
    const EntityId wsHighId = proj.addEntity(wsHigh);

    HydraulicJunctionEntity jLow;
    jLow.position = {0.0, 5.0};
    jLow.symbolSize = -2;
    const EntityId jLowId = proj.addEntity(jLow);

    HydraulicJunctionEntity jTen;
    jTen.position = {5.0, 5.0};
    jTen.symbolSize = 10;
    const EntityId jTenId = proj.addEntity(jTen);

    HydraulicJunctionEntity jHigh;
    jHigh.position = {10.0, 5.0};
    jHigh.symbolSize = 25;
    const EntityId jHighId = proj.addEntity(jHigh);

    REQUIRE(engine->updateBaseDatabaseSymbolSize(proj, 0.8, true).ok());
    CHECK_EQ(std::get<WaterSupplyEntity>(*proj.findEntity(wsLowId)).symbolSize, 1);
    CHECK_EQ(std::get<WaterSupplyEntity>(*proj.findEntity(wsTenId)).symbolSize, 10);
    CHECK_EQ(std::get<WaterSupplyEntity>(*proj.findEntity(wsHighId)).symbolSize, 10);
    CHECK_EQ(std::get<HydraulicJunctionEntity>(*proj.findEntity(jLowId)).symbolSize, 1);
    CHECK_EQ(std::get<HydraulicJunctionEntity>(*proj.findEntity(jTenId)).symbolSize, 10);
    CHECK_EQ(std::get<HydraulicJunctionEntity>(*proj.findEntity(jHighId)).symbolSize, 10);
}

TEST_CASE("ConnectOutletsParams defaults to 500 m and propagates permanentJunctions and depthM") {
    ConnectOutletsParams defaults;
    CHECK_NEAR(defaults.maxConnectingPipeLengthM, 500.0, 1e-9);
    CHECK(!defaults.permanentJunctions);
    CHECK_NEAR(defaults.depthM, 0.0, 1e-9);

    auto engine = createNetworkLayoutEngine();
    Project proj = Project::createNew(UnitPreset::Metric);
    PipeCatalogItem pCat;
    pCat.base.id = "P1";
    pCat.pipeType = "PVC";
    pCat.actualDiameterMm = 20.0;
    pCat.roughnessC = 140.0;
    pCat.allowablePressureM = 60.0;
    proj.catalog.pipes.push_back(pCat);

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {10.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);
    const EntityId j2Id = proj.addEntity(j2);
    PipeEntity mainPipe;
    mainPipe.startNodeId = j1Id;
    mainPipe.endNodeId = j2Id;
    mainPipe.catalogPipeId = "P1";
    mainPipe.permanentJunctions = false;
    proj.addEntity(mainPipe);

    OutletEntity out;
    out.position = {5.0, 2.0};
    proj.addEntity(out);

    ConnectOutletsParams params;
    params.matchNearestPipe = false;
    params.fallbackPipeId = "P1";
    params.permanentJunctions = true;
    params.depthM = 0.6;
    const auto res = engine->connectUnconnectedOutlets(proj, params);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->connectedCount, 1);
    REQUIRE(!res.value->createdPipeIds.empty());
    const auto* createdPipe = std::get_if<PipeEntity>(proj.findEntity(res.value->createdPipeIds.front()));
    REQUIRE(createdPipe != nullptr);
    CHECK(createdPipe->permanentJunctions);
    CHECK(createdPipe->base.userAttributes.find("DEPTH=0.6") != std::string::npos);
}

TEST_CASE("Autohead macro: non-inverted % of 2R spacing, edge warnings, and Variable arc matching (§8.1)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    auto outletItem = makeOutletItem("AH_VAR", OutletArcType::Variable, 360.0, 20.0);
    auto nzItem = makeNozzleItem("AH_NZ", 400.0, 0.5, 5.0, 0.0, 10.0, 30.0);  // R = 5.0 m, 2R = 10.0 m
    proj.catalog.outlets.push_back(outletItem);
    proj.catalog.nozzles.push_back(nzItem);

    // 40%-45% of 2R (= 10 m) -> [4.0, 4.5] m, target = 4.25 m (< 1.0*R = 5.0 m).
    // (Old inverted formula gave > 1.0*R!)
    AutoheadParams p;
    p.polygon = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}};
    p.catalogOutletId = "AH_VAR";
    p.linkedNozzleId = "AH_NZ";
    p.minOverlapPct = 40.0;
    p.maxOverlapPct = 45.0;

    auto res = engine->placeAutohead(proj, p);
    REQUIRE(res.ok());
    CHECK_NEAR(res.value->chosenSpacingM, 4.25, 1e-9);
    CHECK(res.value->chosenSpacingM < 5.0);
    // 10 m cannot be evenly divided into [4.0, 4.5] m (n=2 -> 5.0 m, n=3 -> 3.33 m), so warnings fire.
    CHECK(!res.value->warnings.empty());

    // Corners must get ~90 deg arc and quarter flow relative to 360 deg interior heads.
    bool sawCorner90 = false;
    bool sawEdge180 = false;
    bool sawInterior360 = false;
    for (EntityId id : res.value->outletIds) {
        const auto* out = std::get_if<OutletEntity>(proj.findEntity(id));
        REQUIRE(out != nullptr);
        if (std::abs(out->arcDeg - 90.0) < 1.0) sawCorner90 = true;
        if (std::abs(out->arcDeg - 180.0) < 1.0) sawEdge180 = true;
        if (std::abs(out->arcDeg - 360.0) < 1.0) sawInterior360 = true;
    }
    CHECK(sawCorner90);
    CHECK(sawEdge180);
    CHECK(sawInterior360);
}

// ---- WP5 regression tests (hand-computed coordinates) ----

namespace {
std::optional<Point2D> getHydraulicNodePosition(const EntityVariant& e) {
    if (const auto* o = std::get_if<OutletEntity>(&e)) return o->position;
    if (const auto* j = std::get_if<HydraulicJunctionEntity>(&e)) return j->position;
    if (const auto* v = std::get_if<ControlValveEntity>(&e)) return v->position;
    if (const auto* w = std::get_if<WaterSupplyEntity>(&e)) return w->position;
    return std::nullopt;
}
double wp5PipeLength(const Project& proj, EntityId id) {
    const auto& pipe = std::get<PipeEntity>(*proj.findEntity(id));
    const auto a = getHydraulicNodePosition(*proj.findEntity(pipe.startNodeId));
    const auto b = getHydraulicNodePosition(*proj.findEntity(pipe.endNodeId));
    return std::hypot(a->x - b->x, a->y - b->y);
}
}  // namespace

TEST_CASE("WP5 Sprayline fixed spacing keeps trailing piece to the clicked end (0..10 step 3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    SpraylineParams p;
    p.start = {0.0, 0.0};
    p.end = {10.0, 0.0};
    p.outletSpacingM = 3.0;
    p.offsetM = 0.0;
    p.fixedSpacing = true;
    auto r = engine->placeSprayline(proj, p);
    REQUIRE(r.ok());
    // Outlets at 0, 3, 6, 9; pipes 0-3, 3-6, 6-9 and trailing 9-10.
    CHECK(r.value->outletIds.size() == 4);
    REQUIRE(r.value->pipeIds.size() == 4);
    double total = 0.0;
    for (EntityId id : r.value->pipeIds) total += wp5PipeLength(proj, id);
    CHECK_NEAR(total, 10.0, 1e-9);
    CHECK_NEAR(wp5PipeLength(proj, r.value->pipeIds.back()), 1.0, 1e-9);
}

TEST_CASE("WP5 Sprayline offset adds a leading pipe piece (0..10 step 3 offset 1)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    SpraylineParams p;
    p.start = {0.0, 0.0};
    p.end = {10.0, 0.0};
    p.outletSpacingM = 3.0;
    p.offsetM = 1.0;
    p.fixedSpacing = true;
    auto r = engine->placeSprayline(proj, p);
    REQUIRE(r.ok());
    REQUIRE(r.value->pipeIds.size() == 4);
    double total = 0.0;
    for (EntityId id : r.value->pipeIds) total += wp5PipeLength(proj, id);
    CHECK_NEAR(total, 10.0, 1e-9);
    CHECK_NEAR(wp5PipeLength(proj, r.value->pipeIds.front()), 1.0, 1e-9);
}

TEST_CASE("WP5 Autohead 12x12 R=3.5: interior heads keep 0.5*sMin clearance from edges and heads") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    proj.catalog.outlets.push_back(makeOutletItem("W5_O", OutletArcType::Fixed, 360.0, 20.0));
    proj.catalog.nozzles.push_back(makeNozzleItem("W5_N", 100.0, 0.5, 3.5, 0.0, 10.0, 30.0));  // R = 3.5
    AutoheadParams p;
    p.polygon = {{0.0, 0.0}, {12.0, 0.0}, {12.0, 12.0}, {0.0, 12.0}};
    p.catalogOutletId = "W5_O";
    p.linkedNozzleId = "W5_N";
    auto res = engine->placeAutohead(proj, p);
    REQUIRE(res.ok());
    // sMin = 0.4*7 = 2.8, clearance 1.4. Perimeter: 4 corners + 2 per 12 m edge = 12 heads.
    std::vector<Point2D> pts;
    int onBoundary = 0;
    for (EntityId id : res.value->outletIds) {
        const auto pos = getHydraulicNodePosition(*proj.findEntity(id));
        REQUIRE(pos.has_value());
        pts.push_back(*pos);
        const bool onB = std::abs(pos->x) < 1e-9 || std::abs(pos->y) < 1e-9 ||
                         std::abs(pos->x - 12.0) < 1e-9 || std::abs(pos->y - 12.0) < 1e-9;
        if (onB) {
            ++onBoundary;
        } else {
            const double edgeDist =
                std::min(std::min(pos->x, pos->y), std::min(12.0 - pos->x, 12.0 - pos->y));
            CHECK(edgeDist >= 1.4 - 1e-9);
        }
    }
    CHECK(onBoundary == 12);
    for (std::size_t i = 0; i < pts.size(); ++i) {
        for (std::size_t j = i + 1; j < pts.size(); ++j) {
            CHECK(std::hypot(pts[i].x - pts[j].x, pts[i].y - pts[j].y) >= 1.4 - 1e-9);
        }
    }
    // Grid point (3.5, 3.5) is interior and clear of all perimeter heads.
    bool saw = false;
    for (const auto& q : pts) saw = saw || (std::abs(q.x - 3.5) < 1e-9 && std::abs(q.y - 3.5) < 1e-9);
    CHECK(saw);
}

TEST_CASE("WP5 Autohead infeasible edges warn and use closest achievable spacing") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    proj.catalog.outlets.push_back(makeOutletItem("W5_O", OutletArcType::Fixed, 360.0, 20.0));
    proj.catalog.nozzles.push_back(makeNozzleItem("W5_N", 100.0, 0.5, 3.5, 0.0, 10.0, 30.0));  // [2.8, 4.2]
    AutoheadParams p;
    // 5 x 10 rectangle: 10 m edges feasible (n=3 -> 3.33); 5 m edges infeasible (n=1 -> 5, n=2 -> 2.5).
    p.polygon = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 5.0}, {0.0, 5.0}};
    p.catalogOutletId = "W5_O";
    p.linkedNozzleId = "W5_N";
    auto res = engine->placeAutohead(proj, p);
    REQUIRE(res.ok());
    CHECK(res.value->warnings.size() == 2);
    bool midRight = false;
    bool midLeft = false;
    for (EntityId id : res.value->outletIds) {
        const auto pos = getHydraulicNodePosition(*proj.findEntity(id));
        midRight = midRight || (std::abs(pos->x - 10.0) < 1e-9 && std::abs(pos->y - 2.5) < 1e-9);
        midLeft = midLeft || (std::abs(pos->x) < 1e-9 && std::abs(pos->y - 2.5) < 1e-9);
    }
    CHECK(midRight);  // 2.5 m spacing (closest to sMin 2.8), not 5 m
    CHECK(midLeft);

    // A 1 m edge is infeasible too (must warn).
    auto proj2 = Project::createNew(UnitPreset::Metric);
    proj2.catalog = proj.catalog;
    AutoheadParams q = p;
    q.polygon = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 1.0}, {0.0, 1.0}};
    auto res2 = engine->placeAutohead(proj2, q);
    REQUIRE(res2.ok());
    CHECK(res2.value->warnings.size() == 2);
}

TEST_CASE("WP5 Autohead rejects non-finite polygon vertices") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    AutoheadParams p;
    const double inf = std::numeric_limits<double>::infinity();
    p.polygon = {{0.0, 0.0}, {inf, 0.0}, {10.0, 10.0}};
    CHECK(!engine->placeAutohead(proj, p).ok());
    p.polygon = {{0.0, 0.0}, {std::numeric_limits<double>::quiet_NaN(), 0.0}, {10.0, 10.0}};
    CHECK(!engine->placeAutohead(proj, p).ok());
    p.polygon = {{0.0, 0.0}, {1e300, 0.0}, {1e300, 1e300}};
    CHECK(!engine->placeAutohead(proj, p).ok());
}

TEST_CASE("WP5 ConnectOutlets connects an outlet near a non-junction pipe end") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    PlacementOptions placeOnly;
    placeOnly.snapBehavior = DefaultSnapBehavior::Place;
    OutletEntity end;
    end.position = {10.0, 0.0};
    auto endRes = engine->placeOutlet(proj, end, placeOnly);
    REQUIRE(endRes.ok());
    PipeEntity proto;
    proto.catalogPipeId = "MAIN_P";
    PlacementOptions connect;
    connect.snapBehavior = DefaultSnapBehavior::Connect;
    REQUIRE(engine->placePipeSegment(proj, {0.0, 0.0}, {10.0, 0.0}, proto, connect).ok());

    OutletEntity near;
    near.position = {10.1, 0.0};
    auto nearRes = engine->placeOutlet(proj, near, placeOnly);
    REQUIRE(nearRes.ok());

    ConnectOutletsParams params;
    params.snapToleranceM = 0.25;
    auto res = engine->connectUnconnectedOutlets(proj, params);
    REQUIRE(res.ok());
    CHECK(res.value->skippedOutOfRangeCount == 0);
    CHECK(res.value->connectedCount == 1);
    REQUIRE(res.value->createdPipeIds.size() == 1);
    CHECK_NEAR(wp5PipeLength(proj, res.value->createdPipeIds[0]), 0.1, 1e-9);
}

// ---------------------------------------------------------------------------
// R1 (2026-12-19 final review): sprayline residuals and tape feed junctions.
// ---------------------------------------------------------------------------
namespace {

bool r1NoSelfLoops(const Project& proj) {
    for (const auto& [_, ent] : proj.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            if (p->startNodeId == p->endNodeId) {
                return false;
            }
        }
    }
    return true;
}

EntityId r1JunctionAt(const Project& proj, double x, double y) {
    for (const auto& [id, ent] : proj.entities) {
        if (const auto* j = std::get_if<HydraulicJunctionEntity>(&ent)) {
            if (std::hypot(j->position.x - x, j->position.y - y) < 1e-9) {
                return id;
            }
        }
    }
    return kInvalidEntityId;
}

EntityId r1AddTape(Project& proj, EntityId feed, const Point2D& a, const Point2D& b) {
    TapeEntity tape;
    tape.startNodeId = feed;
    tape.vertices = {a, b};
    return proj.addEntity(std::move(tape));
}

EntityId r1AddLabel(Project& proj, EntityId target) {
    GeometricPrimitiveEntity label;
    label.kind = GeometricPrimitiveKind::Text;
    label.styleName = "AUTO_LABEL";
    label.text = "L";
    label.points = {{0.0, 0.0}};
    label.base.userAttributes =
        "AUTO_LABEL;TARGET=" + std::to_string(target) + ";ORIG=0.000000,0.000000";
    return proj.addEntity(std::move(label));
}

std::string r1LabelAttrs(const Project& proj, EntityId labelId) {
    const auto* ent = proj.findEntity(labelId);
    return ent == nullptr ? std::string{} : getEntityBase(*ent).userAttributes;
}

// Pipe (0,0)-(10,0) with non-permanent end junctions; returns the junction at (10,0).
EntityId r1PipeWithEndJunction(Project& proj, INetworkLayoutEngine& engine) {
    PipeEntity proto;
    proto.catalogPipeId = "MAIN_P";
    proto.permanentJunctions = false;
    REQUIRE(engine.placePipeSegment(proj, {0.0, 0.0}, {10.0, 0.0}, proto).ok());
    const EntityId j = r1JunctionAt(proj, 10.0, 0.0);
    REQUIRE(j != kInvalidEntityId);
    return j;
}

}  // namespace

TEST_CASE("R1 Sprayline trailing residual shorter than snap tolerance is not a self-loop") {
    // 0..9.2 step 3: outlets at 0, 3, 6, 9; the 0.2 m residual < 0.25 m snap tolerance.
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    SpraylineParams p;
    p.start = {0.0, 0.0};
    p.end = {9.2, 0.0};
    p.outletSpacingM = 3.0;
    p.offsetM = 0.0;
    p.fixedSpacing = true;
    auto r = engine->placeSprayline(proj, p);
    REQUIRE(r.ok());
    CHECK(r.value->outletIds.size() == 4);
    REQUIRE(r.value->pipeIds.size() == 3);
    double total = 0.0;
    for (EntityId id : r.value->pipeIds) total += wp5PipeLength(proj, id);
    CHECK_NEAR(total, 9.0, 1e-9);
    CHECK(r1NoSelfLoops(proj));
}

TEST_CASE("R1 Sprayline leading offset shorter than snap tolerance is not a self-loop") {
    // Offset 0.2 on 0..9.2 step 3: outlets at 0.2, 3.2, 6.2, 9.2; leading 0.2 m piece skipped.
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    SpraylineParams p;
    p.start = {0.0, 0.0};
    p.end = {9.2, 0.0};
    p.outletSpacingM = 3.0;
    p.offsetM = 0.2;
    p.fixedSpacing = true;
    auto r = engine->placeSprayline(proj, p);
    REQUIRE(r.ok());
    REQUIRE(r.value->outletIds.size() == 4);
    REQUIRE(r.value->pipeIds.size() == 3);
    double total = 0.0;
    for (EntityId id : r.value->pipeIds) total += wp5PipeLength(proj, id);
    CHECK_NEAR(total, 9.0, 1e-9);
    const auto first = getHydraulicNodePosition(*proj.findEntity(r.value->outletIds.front()));
    REQUIRE(first.has_value());
    CHECK_NEAR(first->x, 0.2, 1e-9);
    CHECK(r1NoSelfLoops(proj));
}

TEST_CASE("R1 Placing a point item on a tape feed junction re-feeds the tape and label") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    const EntityId j = r1PipeWithEndJunction(proj, *engine);
    const EntityId tapeId = r1AddTape(proj, j, {10.0, 0.0}, {10.0, 5.0});
    const EntityId labelId = r1AddLabel(proj, j);

    OutletEntity o;
    o.position = {10.05, 0.0};
    auto placed = engine->placeOutlet(proj, o);  // default Connect, 0.25 m
    REQUIRE(placed.ok());
    const EntityId oid = placed.value->placedId;
    CHECK(proj.findEntity(j) == nullptr);
    CHECK(degreeOfNode(proj, oid) == 1);
    const auto& tape = std::get<TapeEntity>(*proj.findEntity(tapeId));
    CHECK(tape.startNodeId == oid);
    CHECK(r1LabelAttrs(proj, labelId) ==
          "AUTO_LABEL;TARGET=" + std::to_string(oid) + ";ORIG=0.000000,0.000000");
}

TEST_CASE("R1 Connect Outlets snap-merge into a tape feed junction re-feeds the tape") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    const EntityId j = r1PipeWithEndJunction(proj, *engine);
    const EntityId tapeId = r1AddTape(proj, j, {10.0, 0.0}, {10.0, 5.0});

    PlacementOptions placeOnly;
    placeOnly.snapBehavior = DefaultSnapBehavior::Place;
    OutletEntity o;
    o.position = {10.1, 0.0};
    auto placed = engine->placeOutlet(proj, o, placeOnly);
    REQUIRE(placed.ok());
    const EntityId oid = placed.value->placedId;

    ConnectOutletsParams params;
    params.snapToleranceM = 0.25;
    auto res = engine->connectUnconnectedOutlets(proj, params);
    REQUIRE(res.ok());
    CHECK(res.value->snappedDirectlyCount == 1);
    CHECK(proj.findEntity(j) == nullptr);
    const auto& tape = std::get<TapeEntity>(*proj.findEntity(tapeId));
    CHECK(tape.startNodeId == oid);
    CHECK(proj.findEntity(tape.startNodeId) != nullptr);
}

TEST_CASE("R1 Deleting a point item that feeds a tape restores a junction for the tape") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();

    // (a) Outlet on a pipe end, tape fed from the outlet.
    {
        const EntityId j = r1PipeWithEndJunction(proj, *engine);
        OutletEntity o;
        o.position = {10.0, 0.0};
        auto placed = engine->placeOutlet(proj, o);
        REQUIRE(placed.ok());
        CHECK(proj.findEntity(j) == nullptr);
        const EntityId oid = placed.value->placedId;
        const EntityId tapeId = r1AddTape(proj, oid, {10.0, 0.0}, {10.0, 5.0});
        REQUIRE(engine->deleteHydraulicEntity(proj, oid).ok());
        const EntityId restored = r1JunctionAt(proj, 10.0, 0.0);
        REQUIRE(restored != kInvalidEntityId);
        CHECK(degreeOfNode(proj, restored) == 1);
        CHECK(std::get<TapeEntity>(*proj.findEntity(tapeId)).startNodeId == restored);
    }

    // (b) Free-standing valve feeding a tape (no pipes): the tape still needs a node.
    {
        PlacementOptions placeOnly;
        placeOnly.snapBehavior = DefaultSnapBehavior::Place;
        ControlValveEntity cv;
        cv.position = {30.0, 30.0};
        auto placed = engine->placeControlValve(proj, cv, placeOnly);
        REQUIRE(placed.ok());
        const EntityId cvId = placed.value->placedId;
        const EntityId tapeId = r1AddTape(proj, cvId, {30.0, 30.0}, {30.0, 40.0});
        REQUIRE(engine->deleteHydraulicEntity(proj, cvId).ok());
        CHECK(proj.findEntity(cvId) == nullptr);
        const EntityId restored = r1JunctionAt(proj, 30.0, 30.0);
        REQUIRE(restored != kInvalidEntityId);
        CHECK(std::get<TapeEntity>(*proj.findEntity(tapeId)).startNodeId == restored);
    }
}

TEST_CASE("R1 Deleting a pipe keeps a non-permanent end junction that feeds a tape") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    const EntityId j = r1PipeWithEndJunction(proj, *engine);
    const EntityId jFree = r1JunctionAt(proj, 0.0, 0.0);
    REQUIRE(jFree != kInvalidEntityId);
    const EntityId tapeId = r1AddTape(proj, j, {10.0, 0.0}, {10.0, 5.0});
    EntityId pipeId = kInvalidEntityId;
    for (const auto& [id, ent] : proj.entities) {
        if (std::holds_alternative<PipeEntity>(ent)) pipeId = id;
    }
    REQUIRE(engine->deleteHydraulicEntity(proj, pipeId).ok());
    CHECK(proj.findEntity(jFree) == nullptr);  // unreferenced: still cleaned up
    CHECK(proj.findEntity(j) != nullptr);      // tape feed: kept
    CHECK(std::get<TapeEntity>(*proj.findEntity(tapeId)).startNodeId == j);
}

TEST_CASE("R1 Layout warnings separate two numbers with the display list separator") {
    setDisplayNumberFormat(makeDisplayNumberFormat(','));
    auto proj = Project::createNew(UnitPreset::Metric);
    auto engine = createNetworkLayoutEngine();
    proj.catalog.outlets.push_back(makeOutletItem("R1_O", OutletArcType::Fixed, 360.0, 20.0));
    proj.catalog.nozzles.push_back(makeNozzleItem("R1_N", 100.0, 0.5, 3.5, 0.0, 10.5, 30.5));
    const auto* o = &proj.catalog.outlets.back();
    const auto* n = &proj.catalog.nozzles.back();
    // Nozzle window [10.5; 30.5] m, pressure 40 m is outside it.
    auto st = evaluateOutletFromPressure(*o, n, 40.0, 360.0);
    // Demand point window [18; 22] m at 30 m.
    auto dp = makeOutletItem("R1_D", OutletArcType::DemandPoint, 360.0, 20.0);
    auto st2 = evaluateOutletFromPressure(dp, nullptr, 30.0, 360.0);
    setDisplayNumberFormat(makeDisplayNumberFormat('.'));
    REQUIRE(st.ok());
    REQUIRE(st2.ok());
    CHECK(st.value->warningMessage.find("[10,5; 30,5] m") != std::string::npos);
    CHECK(st2.value->warningMessage.find("[18; 22] m") != std::string::npos);
}
