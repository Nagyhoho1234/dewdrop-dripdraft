#include "irrigation/contracts/hydraulic_engine.hpp"

#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

Project makeBaseProject() {
    auto proj = Project::createNew(UnitPreset::Metric, DesignSize::Medium);
    proj.designParameters.maxZonePipeVelocityMs = 1.5;
    proj.designParameters.maxMainlinePipeVelocityMs = 1.5;
    proj.designParameters.maxVelocityIterations = 20;
    proj.designParameters.mainlineAnalysisFactor = 0.001;

    auto addPipeCat = [&](const std::string& id, double actualMm, double c,
                          double pressM, double cost, const std::string& usage) {
        PipeCatalogItem p;
        p.base.id = id;
        p.base.description = id;
        p.base.supplierCode = "SUP1";
        p.base.usageCode = usage;
        p.base.wholesaleCost = cost;
        p.base.retailPrice = cost * 2.0;
        p.pipeType = "PVC";
        p.nominalDiameterMm = actualMm;
        p.actualDiameterMm = actualMm;
        p.roughnessC = c;
        p.allowablePressureM = pressM;
        proj.catalog.pipes.push_back(p);
    };

    addPipeCat("PIPE_15_MLZ", 15.0, 140.0, 60.0, 1.0, "MLZ");
    addPipeCat("PIPE_20_MLZ", 20.0, 142.0, 60.0, 1.5, "MLZ");
    addPipeCat("PIPE_25_MLZ", 25.0, 144.0, 60.0, 2.0, "MLZ");
    addPipeCat("PIPE_32_MLZ", 32.0, 146.0, 60.0, 3.0, "MLZ");
    addPipeCat("PIPE_50_MLZ", 50.0, 148.0, 60.0, 5.0, "MLZ");

    ValveCatalogItem v;
    v.base.id = "VALVE_25";
    v.base.description = "25mm Valve";
    v.base.supplierCode = "SUP1";
    v.headlossConstant = 0.2;
    v.headlossIndex = 2.0;
    v.headlossIntercept = 0.1;
    v.minFlowM3h = 0.1;
    v.maxFlowM3h = 20.0;
    proj.catalog.valves.push_back(v);

    NozzleCatalogItem n;
    n.base.id = "NOZ_STD";
    n.base.description = "Std Nozzle";
    n.base.supplierCode = "SUP1";
    n.flowConstant = 100.0;
    n.flowIndex = 0.5;
    n.radiusEqA = 1.0;
    n.radiusEqB = 0.5;
    n.minPressureM = 10.0;
    n.maxPressureM = 35.0;
    proj.catalog.nozzles.push_back(n);

    OutletCatalogItem o;
    o.base.id = "OUT_STD";
    o.base.description = "Std Outlet";
    o.base.supplierCode = "SUP1";
    o.arcType = OutletArcType::Matched;
    o.defaultNozzleId = "NOZ_STD";
    o.linkedNozzleIds = {"NOZ_STD"};
    o.defaultPressureM = 20.0;
    o.defaultArcDeg = 90.0;
    o.flowToleranceAbovePct = 3.2;
    o.flowToleranceBelowPct = 3.2;
    proj.catalog.outlets.push_back(o);

    OutletCatalogItem oDp;
    oDp.base.id = "OUT_DP";
    oDp.base.description = "Demand Point";
    oDp.base.supplierCode = "SUP1";
    oDp.arcType = OutletArcType::DemandPoint;
    oDp.defaultPressureM = 15.0;
    oDp.defaultFlowLh = 500.0;
    oDp.pressureToleranceAbovePct = 10.0;
    oDp.pressureToleranceBelowPct = 10.0;
    proj.catalog.outlets.push_back(oDp);

    NozzleCatalogItem nPc;
    nPc.base.id = "NOZ_PC";
    nPc.base.description = "PC Nozzle";
    nPc.base.supplierCode = "SUP1";
    nPc.flowConstant = 400.0;
    nPc.flowIndex = 0.0;
    nPc.minPressureM = 12.0;
    nPc.maxPressureM = 32.0;
    proj.catalog.nozzles.push_back(nPc);

    OutletCatalogItem oPc;
    oPc.base.id = "OUT_PC";
    oPc.base.description = "PC Outlet";
    oPc.base.supplierCode = "SUP1";
    oPc.arcType = OutletArcType::Fixed;
    oPc.defaultNozzleId = "NOZ_PC";
    oPc.linkedNozzleIds = {"NOZ_PC"};
    oPc.defaultPressureM = 20.0;
    proj.catalog.outlets.push_back(oPc);

    OutletConnectorCatalogItem riser;
    riser.base.id = "RISER_1";
    riser.base.description = "Swing Joint";
    riser.base.supplierCode = "SUP1";
    riser.equivLengthDiameterMm = 15.0;
    riser.hlEquivLengthM = 1.0;
    riser.heightAboveGroundM = 0.2;
    proj.catalog.outletConnectors.push_back(riser);

    OtherHydraulicCatalogItem prv;
    prv.base.id = "PRV_1";
    prv.base.description = "Inline PRV";
    prv.base.supplierCode = "SUP1";
    prv.fittingType = "PRV";
    prv.headlossConstant = 0.1;
    prv.headlossIndex = 2.0;
    prv.headlossIntercept = 0.5;
    proj.catalog.otherHydraulics.push_back(prv);

    return proj;
}

EntityId addPipe(Project& proj, EntityId a, EntityId b,
                 bool computerSized = true, const std::string& catId = "") {
    PipeEntity p;
    p.startNodeId = a;
    p.endNodeId = b;
    p.computerSized = computerSized;
    p.catalogPipeId = catId;
    return proj.addEntity(p);
}

const PipeDesignResult* findPipeResult(const HydraulicDesignReport& rep,
                                       EntityId pipeId) {
    for (const auto& pr : rep.pipeResults) {
        if (pr.pipeId == pipeId) {
            return &pr;
        }
    }
    return nullptr;
}

const OutletHydraulicResult* findOutletResult(const ZoneDesignSummary& z,
                                              EntityId outletId) {
    for (const auto& o : z.outletResults) {
        if (o.outletId == outletId) {
            return &o;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Hydraulic engine: single-outlet branched system (AT-01 style)") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {15.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.runTime = {1, 0};
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {30.0, 0.0};
    out.catalogOutletId = "OUT_STD";
    out.linkedNozzleId = "NOZ_STD";
    out.targetPressureM = 20.0;
    out.arcDeg = 360.0;
    const EntityId outId = proj.addEntity(out);

    const EntityId pMain = addPipe(proj, wsId, cvId);
    const EntityId pZone = addPipe(proj, cvId, outId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto& rep = *res.value;
    CHECK(rep.executed);
    CHECK(rep.converged);
    CHECK(rep.isFlatProject);
    REQUIRE(rep.zones.size() == 1);
    REQUIRE(rep.systemDutyRows.size() == 1);

    const auto& z = rep.zones[0];
    // Q = 100 * sqrt(20) L/h
    const double expectedFlowLh = 100.0 * std::sqrt(20.0);
    CHECK_NEAR(z.totalFlowLh, expectedFlowLh, 1e-4);
    CHECK_NEAR(z.actualVariationPct, 0.0, 1e-9);
    CHECK(!z.mixedLimits);
    CHECK(!z.supplyFlowExceeded);

    const auto* prMain = findPipeResult(rep, pMain);
    const auto* prZone = findPipeResult(rep, pZone);
    REQUIRE(prMain != nullptr);
    REQUIRE(prZone != nullptr);
    CHECK(prMain->role == PipeNetworkRole::Mainline);
    CHECK(prZone->role == PipeNetworkRole::Zone);
    CHECK(!prMain->assignedCatalogPipeId.empty());
    CHECK(!prZone->assignedCatalogPipeId.empty());

    // Exact balance across WS -> CV -> Outlet
    const double expectedValveLoss =
        computeValveHeadlossM(expectedFlowLh / 1000.0, 0.2, 2.0, 0.1);
    CHECK_NEAR(z.valveHeadlossM, expectedValveLoss, 1e-9);
    CHECK_NEAR(z.availableValveUpstreamPressureM,
               30.0 - prMain->hydraulic.headlossM, 1e-6);
    CHECK_NEAR(z.presentValveDownstreamPressureM,
               z.availableValveUpstreamPressureM - expectedValveLoss, 1e-6);
    CHECK_NEAR(z.minActualOutletPressureM,
               z.presentValveDownstreamPressureM - prZone->hydraulic.headlossM, 1e-6);
    CHECK_NEAR(z.requiredValveDownstreamPressureM,
               20.0 + prZone->hydraulic.headlossM, 1e-6);

    // Duty row timing
    CHECK(rep.systemDutyRows[0].dutyNo == 1);
    CHECK(rep.systemDutyRows[0].timeOn == (RunTimeDuration{0, 0}));
    CHECK(rep.systemDutyRows[0].timeOff == (RunTimeDuration{1, 0}));

    // Results written back to project entities
    const auto& pMainEnt = std::get<PipeEntity>(*proj.findEntity(pMain));
    CHECK(pMainEnt.networkRole == PipeNetworkRole::Mainline);
    CHECK(pMainEnt.hydraulicResult.has_value());
}

TEST_CASE("Hydraulic engine: symmetric 4-corner perimeter (AT-02 style)") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {10.0, 1.75};
    ws.headM = 25.0;
    ws.staticHeadM = 25.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {6.75, 1.75};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = ZonePipeType::L;
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity mid;
    mid.position = {3.5, 1.75};
    mid.permanent = true;
    const EntityId midId = proj.addEntity(mid);

    auto makeCorner = [&](double x, double y) {
        OutletEntity o;
        o.position = {x, y};
        o.catalogOutletId = "OUT_STD";
        o.linkedNozzleId = "NOZ_STD";
        o.targetPressureM = 20.0;
        o.arcDeg = 90.0;
        o.riserId = "RISER_1";
        return proj.addEntity(o);
    };
    const EntityId oBL = makeCorner(0.0, 0.0);
    const EntityId oTL = makeCorner(0.0, 3.5);
    const EntityId oTR = makeCorner(3.5, 3.5);
    const EntityId oBR = makeCorner(3.5, 0.0);

    const EntityId pMain = addPipe(proj, wsId, cvId);
    const EntityId pFeed = addPipe(proj, cvId, midId);
    const EntityId pMidTR = addPipe(proj, midId, oTR);
    const EntityId pMidBR = addPipe(proj, midId, oBR);
    const EntityId pTop = addPipe(proj, oTR, oTL);
    const EntityId pBot = addPipe(proj, oBR, oBL);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto& rep = *res.value;
    CHECK(rep.converged);
    REQUIRE(rep.zones.size() == 1);
    const auto& z = rep.zones[0];

    const double qLs = (100.0 * std::sqrt(20.0) * 0.25) / 3600.0;
    CHECK_NEAR(findPipeResult(rep, pMain)->hydraulic.flowLs, 4.0 * qLs, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pFeed)->hydraulic.flowLs, 4.0 * qLs, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pMidTR)->hydraulic.flowLs, 2.0 * qLs, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pMidBR)->hydraulic.flowLs, 2.0 * qLs, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pTop)->hydraulic.flowLs, 1.0 * qLs, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pBot)->hydraulic.flowLs, 1.0 * qLs, 1e-6);

    const double pTR = findOutletResult(z, oTR)->actualPressureM;
    const double pBR = findOutletResult(z, oBR)->actualPressureM;
    const double pTL = findOutletResult(z, oTL)->actualPressureM;
    const double pBL = findOutletResult(z, oBL)->actualPressureM;
    CHECK_NEAR(pTR, pBR, 1e-6);
    CHECK_NEAR(pTL, pBL, 1e-6);
    CHECK(pTR > pTL);
}

TEST_CASE("Hydraulic engine: closed 1-loop and 2-loop networks converge symmetrically") {
    // 1-loop square fed at (0,0), outlet at opposite corner (10,10)
    {
        auto proj = makeBaseProject();
        WaterSupplyEntity ws;
        ws.position = {-5.0, 0.0};
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 5.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.position = {0.0, 0.0};
        cv.catalogValveId = "VALVE_25";
        cv.zoneName = "Loop1";
        cv.downstreamPipeType = ZonePipeType::Z;
        const EntityId cvId = proj.addEntity(cv);

        HydraulicJunctionEntity jA, jB;
        jA.position = {10.0, 0.0};
        jA.permanent = true;
        jB.position = {0.0, 10.0};
        jB.permanent = true;
        const EntityId jAId = proj.addEntity(jA);
        const EntityId jBId = proj.addEntity(jB);

        OutletEntity out;
        out.position = {10.0, 10.0};
        out.catalogOutletId = "OUT_DP";
        out.targetPressureM = 15.0;
        out.flowLh = 3600.0;  // 1 L/s
        const EntityId outId = proj.addEntity(out);

        addPipe(proj, wsId, cvId, false, "PIPE_25_MLZ");
        const EntityId p1 = addPipe(proj, cvId, jAId, false, "PIPE_25_MLZ");
        const EntityId p2 = addPipe(proj, jAId, outId, false, "PIPE_25_MLZ");
        const EntityId p3 = addPipe(proj, cvId, jBId, false, "PIPE_25_MLZ");
        const EntityId p4 = addPipe(proj, jBId, outId, false, "PIPE_25_MLZ");

        const auto engine = createHydraulicDesignEngine();
        const auto res = engine->runDesign(proj);
        REQUIRE(res.ok());
        CHECK(res.value->converged);
        // Exact 50/50 split by symmetry: 0.5 L/s each branch.
        CHECK_NEAR(findPipeResult(*res.value, p1)->hydraulic.flowLs, 0.5, 1e-6);
        CHECK_NEAR(findPipeResult(*res.value, p2)->hydraulic.flowLs, 0.5, 1e-6);
        CHECK_NEAR(findPipeResult(*res.value, p3)->hydraulic.flowLs, 0.5, 1e-6);
        CHECK_NEAR(findPipeResult(*res.value, p4)->hydraulic.flowLs, 0.5, 1e-6);
        // Loop head closure: h1 + h2 == h3 + h4
        const double hTop = findPipeResult(*res.value, p1)->hydraulic.headlossM +
                            findPipeResult(*res.value, p2)->hydraulic.headlossM;
        const double hBot = findPipeResult(*res.value, p3)->hydraulic.headlossM +
                            findPipeResult(*res.value, p4)->hydraulic.headlossM;
        CHECK_NEAR(hTop, hBot, 1e-6);
    }

    // 2-loop ladder grid: CV -> (10,0) -> (20,0) with top & bottom rails and mid rung
    // Exact symmetry => zero flow on middle rung (sentinel flagged).
    {
        auto proj = makeBaseProject();
        WaterSupplyEntity ws;
        ws.position = {-5.0, 0.0};
        ws.headM = 30.0;
        ws.staticHeadM = 30.0;
        ws.maxFlowLs = 5.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.position = {0.0, 0.0};
        cv.catalogValveId = "VALVE_25";
        cv.zoneName = "Loop2";
        const EntityId cvId = proj.addEntity(cv);

        auto addJ = [&](double x, double y) {
            HydraulicJunctionEntity j;
            j.position = {x, y};
            j.permanent = true;
            return proj.addEntity(j);
        };
        const EntityId jT1 = addJ(0.0, 10.0);
        const EntityId jT2 = addJ(10.0, 10.0);
        const EntityId jB1 = addJ(10.0, 0.0);
        const EntityId jB2 = addJ(20.0, 0.0);

        OutletEntity out;
        out.position = {20.0, 10.0};
        out.catalogOutletId = "OUT_DP";
        out.targetPressureM = 15.0;
        out.flowLh = 3600.0;  // 1 L/s
        const EntityId outId = proj.addEntity(out);

        addPipe(proj, wsId, cvId, false, "PIPE_25_MLZ");
        const EntityId pT0 = addPipe(proj, cvId, jT1, false, "PIPE_25_MLZ");
        const EntityId pT1 = addPipe(proj, jT1, jT2, false, "PIPE_25_MLZ");
        const EntityId pT2 = addPipe(proj, jT2, outId, false, "PIPE_25_MLZ");
        const EntityId pB0 = addPipe(proj, cvId, jB1, false, "PIPE_25_MLZ");
        const EntityId pB1 = addPipe(proj, jB1, jB2, false, "PIPE_25_MLZ");
        const EntityId pB2 = addPipe(proj, jB2, outId, false, "PIPE_25_MLZ");
        const EntityId pRung = addPipe(proj, jT2, jB1, false, "PIPE_25_MLZ");

        const auto engine = createHydraulicDesignEngine();
        const auto res = engine->runDesign(proj);
        REQUIRE(res.ok());
        CHECK(res.value->converged);
        // Check nodal conservation at jT2 and jB1 and exact loop closure.
        const double qT0 = findPipeResult(*res.value, pT0)->hydraulic.flowLs;
        const double qT1 = findPipeResult(*res.value, pT1)->hydraulic.flowLs;
        const double qT2 = findPipeResult(*res.value, pT2)->hydraulic.flowLs;
        const double qB0 = findPipeResult(*res.value, pB0)->hydraulic.flowLs;
        const double qB1 = findPipeResult(*res.value, pB1)->hydraulic.flowLs;
        const double qB2 = findPipeResult(*res.value, pB2)->hydraulic.flowLs;
        const double qR = findPipeResult(*res.value, pRung)->hydraulic.flowLs;
        CHECK_NEAR(qT0 + qB0, 1.0, 1e-6);
        CHECK_NEAR(qT2 + qB2, 1.0, 1e-6);
        CHECK_NEAR(qT0, qT1, 1e-6);
        CHECK_NEAR(qB1, qB2, 1e-6);
        CHECK(std::abs(std::abs(qT1 - qT2) - qR) < 1e-5);
        CHECK(std::abs(std::abs(qB0 - qB1) - qR) < 1e-5);
    }
}

TEST_CASE("Hydraulic engine: DEC-07 forced non-convergence when maxVelocityIterations=1") {
    auto proj = makeBaseProject();
    proj.designParameters.maxVelocityIterations = 1;
    proj.designParameters.maxZonePipeVelocityMs = 1.5;

    WaterSupplyEntity ws;
    ws.position = {-5.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {0.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "LoopNC";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jA, jB;
    jA.position = {10.0, 0.0};
    jA.permanent = true;
    jB.position = {0.0, 10.0};
    jB.permanent = true;
    const EntityId jAId = proj.addEntity(jA);
    const EntityId jBId = proj.addEntity(jB);

    OutletEntity out;
    out.position = {10.0, 10.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 7200.0;  // 2 L/s -> forces upsizing from initial 15mm pipe!
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, jAId);
    addPipe(proj, jAId, outId);
    addPipe(proj, cvId, jBId);
    addPipe(proj, jBId, outId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    CHECK(!res.value->converged);
    CHECK(!res.value->zones[0].converged);
}

TEST_CASE("Hydraulic engine: multi-zone sequential mainline sizing and duty rows") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 35.0;
    ws.staticHeadM = 35.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    HydraulicJunctionEntity tee;
    tee.position = {10.0, 0.0};
    tee.permanent = true;
    const EntityId teeId = proj.addEntity(tee);

    ControlValveEntity cv1, cv2;
    cv1.position = {10.0, 5.0};
    cv1.catalogValveId = "VALVE_25";
    cv1.zoneName = "Zone A";
    cv1.runTime = {0, 45};
    cv2.position = {20.0, 0.0};
    cv2.catalogValveId = "VALVE_25";
    cv2.zoneName = "Zone B";
    cv2.runTime = {1, 30};
    const EntityId cv1Id = proj.addEntity(cv1);
    const EntityId cv2Id = proj.addEntity(cv2);

    OutletEntity o1, o2;
    o1.position = {10.0, 15.0};
    o1.catalogOutletId = "OUT_DP";
    o1.targetPressureM = 15.0;
    o1.flowLh = 1800.0;  // 0.5 L/s
    o2.position = {30.0, 0.0};
    o2.catalogOutletId = "OUT_DP";
    o2.targetPressureM = 15.0;
    o2.flowLh = 3600.0;  // 1.0 L/s
    const EntityId o1Id = proj.addEntity(o1);
    const EntityId o2Id = proj.addEntity(o2);

    const EntityId pShared = addPipe(proj, wsId, teeId);
    const EntityId pMain1 = addPipe(proj, teeId, cv1Id);
    const EntityId pMain2 = addPipe(proj, teeId, cv2Id);
    addPipe(proj, cv1Id, o1Id);
    addPipe(proj, cv2Id, o2Id);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto& rep = *res.value;
    CHECK(rep.converged);
    REQUIRE(rep.zones.size() == 2);
    REQUIRE(rep.systemDutyRows.size() == 2);

    // Sequential: shared mainline sees max(0.5, 1.0) = 1.0 L/s, NOT 1.5 L/s!
    CHECK_NEAR(findPipeResult(rep, pShared)->hydraulic.flowLs, 1.0, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pMain1)->hydraulic.flowLs, 0.5, 1e-6);
    CHECK_NEAR(findPipeResult(rep, pMain2)->hydraulic.flowLs, 1.0, 1e-6);

    CHECK(rep.systemDutyRows[0].timeOn == (RunTimeDuration{0, 0}));
    CHECK(rep.systemDutyRows[0].timeOff == (RunTimeDuration{0, 45}));
    CHECK(rep.systemDutyRows[1].timeOn == (RunTimeDuration{0, 45}));
    CHECK(rep.systemDutyRows[1].timeOff == (RunTimeDuration{2, 15}));
}

TEST_CASE("Hydraulic engine: zero-flow sentinel pipe flagged cleanly") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jDead;
    jDead.position = {5.0, 5.0};
    jDead.permanent = true;
    const EntityId jDeadId = proj.addEntity(jDead);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 1800.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, outId);
    const EntityId pDead = addPipe(proj, cvId, jDeadId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto* prDead = findPipeResult(*res.value, pDead);
    REQUIRE(prDead != nullptr);
    CHECK(prDead->zeroFlowSentinel);
    CHECK(prDead->assignedCatalogPipeId.empty());
    CHECK_NEAR(prDead->hydraulic.flowLs, 0.0, 1e-12);
    CHECK(res.value->zeroFlowPipeIds.size() == 1);
}

TEST_CASE("Hydraulic engine: PRV regulated vs passive under-pressurized (DEC-09)") {
    auto runPrvCase = [](double supplyHeadM, double setP) {
        auto proj = makeBaseProject();
        WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.headM = supplyHeadM;
        ws.staticHeadM = supplyHeadM;
        ws.maxFlowLs = 5.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.position = {5.0, 0.0};
        cv.catalogValveId = "VALVE_25";
        cv.zoneName = "ZPRV";
        const EntityId cvId = proj.addEntity(cv);

        MiscHydraulicEntity prv;
        prv.position = {10.0, 0.0};
        prv.catalogItemId = "PRV_1";
        prv.targetDownstreamPressureM = setP;
        const EntityId prvId = proj.addEntity(prv);

        OutletEntity out;
        out.position = {15.0, 0.0};
        out.catalogOutletId = "OUT_DP";
        out.targetPressureM = 12.0;
        out.flowLh = 1000.0;  // 1 m^3/h
        const EntityId outId = proj.addEntity(out);

        addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
        addPipe(proj, cvId, prvId, false, "PIPE_50_MLZ");
        addPipe(proj, prvId, outId, false, "PIPE_50_MLZ");

        const auto engine = createHydraulicDesignEngine();
        return engine->runDesign(proj);
    };

    // High supply pressure: PRV actively regulates to 12.0 m.
    const auto reg = runPrvCase(40.0, 12.0);
    REQUIRE(reg.ok());
    CHECK(reg.value->zones[0].outletResults[0].downstreamOfPrv);
    CHECK_NEAR(reg.value->zones[0].outletResults[0].actualPressureM, 12.0, 0.05);

    // Low supply pressure: FQHelp DES 602 leaves zone pressures unadjusted with warning.
    const auto pass = runPrvCase(11.0, 12.0);
    REQUIRE(pass.ok());
    const double valveDs = pass.value->zones[0].presentValveDownstreamPressureM;
    CHECK_NEAR(pass.value->zones[0].outletResults[0].actualPressureM, valveDs, 0.1);
    bool sawDes602 = false;
    for (const auto& d : pass.value->diagnostics) {
        if (d.ruleId == "DES-602" && d.severity == DiagnosticSeverity::Warning) {
            sawDes602 = true;
        }
    }
    CHECK(sawDes602);
}

TEST_CASE("Hydraulic engine: DES-602 leaves second PRV branch unadjusted when first PRV lacks pressure") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 18.0;
    ws.staticHeadM = 18.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "ZDES602";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity j;
    j.position = {8.0, 0.0};
    const EntityId jId = proj.addEntity(j);

    // Branch A PRV set to 22.0 m (insufficient upstream -> triggers DES 602).
    MiscHydraulicEntity prvA;
    prvA.position = {12.0, 4.0};
    prvA.catalogItemId = "PRV_1";
    prvA.targetDownstreamPressureM = 22.0;
    const EntityId prvAId = proj.addEntity(prvA);

    OutletEntity outA;
    outA.position = {16.0, 4.0};
    outA.catalogOutletId = "OUT_DP";
    outA.targetPressureM = 15.0;
    outA.flowLh = 500.0;
    const EntityId outAId = proj.addEntity(outA);

    // Branch B PRV set to 10.0 m (would regulate alone, but MUST remain unadjusted under DES 602).
    MiscHydraulicEntity prvB;
    prvB.position = {12.0, -4.0};
    prvB.catalogItemId = "PRV_1";
    prvB.targetDownstreamPressureM = 10.0;
    const EntityId prvBId = proj.addEntity(prvB);

    OutletEntity outB;
    outB.position = {16.0, -4.0};
    outB.catalogOutletId = "OUT_DP";
    outB.targetPressureM = 10.0;
    outB.flowLh = 500.0;
    const EntityId outBId = proj.addEntity(outB);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, jId, false, "PIPE_50_MLZ");
    addPipe(proj, jId, prvAId, false, "PIPE_50_MLZ");
    addPipe(proj, prvAId, outAId, false, "PIPE_50_MLZ");
    addPipe(proj, jId, prvBId, false, "PIPE_50_MLZ");
    addPipe(proj, prvBId, outBId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto& z = res.value->zones[0];
    bool sawDes602 = false;
    for (const auto& d : res.value->diagnostics) {
        if (d.ruleId == "DES-602" && d.severity == DiagnosticSeverity::Warning) {
            sawDes602 = true;
        }
    }
    CHECK(sawDes602);
    // Branch B must stay near valve downstream pressure (~17 m), NOT clamped down to 10.0 m!
    for (const auto& o : z.outletResults) {
        if (o.outletId == outBId) {
            CHECK(o.actualPressureM > 14.0);
        }
    }
}

TEST_CASE("Hydraulic engine: mixed PC and DemandPoint outlets report 'mixed limits' (DEC-05)") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Mixed";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity oPc;
    oPc.position = {10.0, 0.0};
    oPc.catalogOutletId = "OUT_PC";
    oPc.linkedNozzleId = "NOZ_PC";
    oPc.targetPressureM = 20.0;
    oPc.flowLh = 550.0;  // custom nominal demand preserved for PC nozzle
    const EntityId oPcId = proj.addEntity(oPc);

    OutletEntity oDp;
    oDp.position = {15.0, 0.0};
    oDp.catalogOutletId = "OUT_DP";
    oDp.targetPressureM = 15.0;
    oDp.flowLh = 500.0;
    const EntityId oDpId = proj.addEntity(oDp);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, oPcId);
    addPipe(proj, oPcId, oDpId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto& z = res.value->zones[0];
    CHECK(z.mixedLimits);
    CHECK(z.limitsDisplayText == "mixed limits");
    CHECK_NEAR(z.totalFlowLh, 1050.0, 1e-6);
    CHECK(findOutletResult(z, oPcId)->isPressureCompensating);
    CHECK(findOutletResult(z, oDpId)->isDemandPoint);
}

TEST_CASE("Hydraulic engine: 3D elevation difference and collinear junction stripping") {
    auto proj = makeBaseProject();
    // Add flat terrain contour at 0 and spot heights for a slope (0,0)->0m, (20,0)->10m.
    SpotHeightEntity s1, s2, s3;
    s1.position = {-5.0, -5.0};
    s1.heightM = 0.0;
    s2.position = {-5.0, 5.0};
    s2.heightM = 0.0;
    s3.position = {25.0, 0.0};
    s3.heightM = 10.0;
    proj.addEntity(s1);
    proj.addEntity(s2);
    proj.addEntity(s3);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Slope";
    const EntityId cvId = proj.addEntity(cv);

    // Non-permanent collinear junction in middle of zone pipe.
    HydraulicJunctionEntity jCol;
    jCol.position = {10.0, 0.0};
    jCol.permanent = false;
    const EntityId jColId = proj.addEntity(jCol);

    OutletEntity out;
    out.position = {15.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    const EntityId p1 = addPipe(proj, cvId, jColId, false, "PIPE_50_MLZ");
    const EntityId p2 = addPipe(proj, jColId, outId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.interpolateElevations = true;
    opts.applyResultsToProject = false;
    const auto res = engine->runDesign(proj, opts);
    REQUIRE(res.ok());
    CHECK(!res.value->isFlatProject);

    const auto* pr1 = findPipeResult(*res.value, p1);
    const auto* pr2 = findPipeResult(*res.value, p2);
    REQUIRE(pr1 != nullptr);
    REQUIRE(pr2 != nullptr);
    CHECK(pr1->hydraulic.length3dM > pr1->hydraulic.length2dM);
    CHECK(pr1->hydraulic.elevationChangeM > 0.0);
    CHECK(pr2->hydraulic.elevationChangeM > 0.0);
    CHECK_NEAR(pr1->hydraulic.endPressureM, pr2->hydraulic.startPressureM, 1e-6);
    // Permanent junction elevation was NOT mutated when applyResultsToProject = false.
    CHECK(!std::get<HydraulicJunctionEntity>(*proj.findEntity(jColId)).elevationM.has_value());
}

TEST_CASE("Hydraulic engine: AT-03a unconnected outlet pause and continue") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity oConn;
    oConn.position = {10.0, 0.0};
    oConn.catalogOutletId = "OUT_DP";
    oConn.targetPressureM = 15.0;
    oConn.flowLh = 500.0;
    const EntityId oConnId = proj.addEntity(oConn);

    OutletEntity oUnconn;
    oUnconn.position = {50.0, 60.0};
    oUnconn.catalogOutletId = "OUT_DP";
    oUnconn.targetPressureM = 15.0;
    oUnconn.flowLh = 500.0;
    const EntityId oUnconnId = proj.addEntity(oUnconn);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, oConnId);

    const auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = false;
    const auto paused = engine->runDesign(proj, opts);
    REQUIRE(paused.ok());
    CHECK(!paused.value->executed);
    CHECK(paused.value->abortedDueToUnconnectedOutlets);
    REQUIRE(paused.value->unconnectedOutletIds.size() == 1);
    CHECK(paused.value->unconnectedOutletIds[0] == oUnconnId);

    opts.continueWithUnconnectedOutlets = true;
    const auto cont = engine->runDesign(proj, opts);
    REQUIRE(cont.ok());
    CHECK(cont.value->executed);
    CHECK_NEAR(cont.value->zones[0].totalFlowLh, 500.0, 1e-6);
}

TEST_CASE("Hydraulic engine: diagnostic coordinates use the display decimal separator") {
    struct FormatGuard {
        DisplayNumberFormat saved = displayNumberFormat();
        FormatGuard() { setDisplayNumberFormat(makeDisplayNumberFormat(',')); }
        ~FormatGuard() { setDisplayNumberFormat(saved); }
    } guard;

    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);
    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);
    OutletEntity oConn;
    oConn.position = {10.0, 0.0};
    oConn.catalogOutletId = "OUT_DP";
    oConn.targetPressureM = 15.0;
    oConn.flowLh = 500.0;
    const EntityId oConnId = proj.addEntity(oConn);
    OutletEntity oUnconn;
    oUnconn.position = {50.5, 60.25};
    oUnconn.catalogOutletId = "OUT_DP";
    oUnconn.targetPressureM = 15.0;
    oUnconn.flowLh = 500.0;
    proj.addEntity(oUnconn);
    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, oConnId);

    const auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = true;
    const auto res = engine->runDesign(proj, opts);
    REQUIRE(res.ok());
    bool found = false;
    for (const auto& d : res.value->diagnostics) {
        if (d.message.find("(50,5; 60,25)") != std::string::npos) found = true;
        CHECK(d.message.find("50.5") == std::string::npos);
    }
    CHECK(found);
}

TEST_CASE("Hydraulic engine: AT-03b unconnected control valve blocks design") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {12.0, 34.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Orphan";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {20.0, 34.0};
    out.catalogOutletId = "OUT_DP";
    const EntityId outId = proj.addEntity(out);
    addPipe(proj, cvId, outId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    CHECK(!res.ok());
    bool foundErr = false;
    for (const auto& d : res.diagnostics) {
        if (d.ruleId == "AT-03b" && d.severity == DiagnosticSeverity::Error &&
            d.location.has_value()) {
            CHECK_NEAR(d.location->x, 12.0, 1e-9);
            CHECK_NEAR(d.location->y, 34.0, 1e-9);
            foundErr = true;
        }
    }
    CHECK(foundErr);
}

TEST_CASE("Hydraulic engine: AT-03c direct outlet to supply blocks design") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    const EntityId wsId = proj.addEntity(ws);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    const EntityId outId = proj.addEntity(out);
    addPipe(proj, wsId, outId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    CHECK(!res.ok());
    bool foundErr = false;
    for (const auto& d : res.diagnostics) {
        if (d.ruleId == "AT-03c" && d.severity == DiagnosticSeverity::Error) {
            foundErr = true;
        }
    }
    CHECK(foundErr);
}

TEST_CASE("Hydraulic engine: AT-03e water supply flow exceeded warning") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 0.1;  // way below 1 L/s
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Heavy";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 3600.0;  // 1 L/s
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, outId);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    CHECK(res.value->zones[0].supplyFlowExceeded);
    bool foundWarn = false;
    for (const auto& d : res.value->diagnostics) {
        if (d.ruleId == "AT-03e" && d.severity == DiagnosticSeverity::Warning) {
            foundWarn = true;
        }
    }
    CHECK(foundWarn);
}

TEST_CASE("Hydraulic engine: suction cavitation warning below -6.0 m (§3.4 #3)") {
    auto proj = makeBaseProject();
    // Place non-collinear spot heights covering a slope from z=0 (x=0) to z=10 (x=10)
    // so water supply head 2 m yields -8 m (< -6 m cavitation threshold) at x=10.
    SpotHeightEntity s0; s0.position = {0.0, -5.0}; s0.heightM = 0.0;
    SpotHeightEntity s1; s1.position = {0.0, 5.0};  s1.heightM = 0.0;
    SpotHeightEntity s2; s2.position = {10.0, -5.0}; s2.heightM = 10.0;
    SpotHeightEntity s3; s3.position = {10.0, 5.0};  s3.heightM = 10.0;
    proj.addEntity(s0);
    proj.addEntity(s1);
    proj.addEntity(s2);
    proj.addEntity(s3);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 2.0;
    ws.staticHeadM = 2.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "HighLift";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, outId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.interpolateElevations = true;
    const auto res = engine->runDesign(proj, opts);
    REQUIRE(res.ok());
    bool sawCavitation = false;
    for (const auto& d : res.value->diagnostics) {
        if (d.ruleId == "REQ-HYD-CAVITATION" && d.severity == DiagnosticSeverity::Warning) {
            sawCavitation = true;
        }
    }
    CHECK(sawCavitation);
}

TEST_CASE("Hydraulic engine: regulated vs unregulated vs mixed tape valve pressure (§4.3)") {
    auto proj = makeBaseProject();
    TapeCatalogItem tCat;
    tCat.base.id = "TAPE_16";
    tCat.base.description = "Tape 16";
    tCat.base.supplierCode = "T1";
    tCat.base.usageCode = "L";
    tCat.pipeType = "LDP";
    tCat.nominalDiameterMm = 16.0;
    tCat.actualDiameterMm = 13.8;
    tCat.roughnessC = 140.0;
    tCat.allowablePressureM = 80.0;
    tCat.defaultInletPressureM = 10.0;
    tCat.minPressureM = 8.0;
    tCat.maxPressureM = 16.0;  // midpoint = 12.0 m
    tCat.useIterationMethod = true;
    tCat.emitterConstantK = 0.469;
    tCat.emitterIndexN = 0.56;
    tCat.emitterSpacingM = 0.4;
    proj.catalog.tapes.push_back(tCat);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 35.0;
    ws.staticHeadM = 35.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "MixedTape";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jUnreg;
    jUnreg.position = {6.0, 0.0};
    const EntityId jUnregId = proj.addEntity(jUnreg);

    HydraulicJunctionEntity jReg;
    jReg.position = {7.0, 0.0};
    const EntityId jRegId = proj.addEntity(jReg);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, jUnregId, false, "PIPE_50_MLZ");
    addPipe(proj, jUnregId, jRegId, false, "PIPE_50_MLZ");

    // Unregulated tape: targets midpoint (8+16)/2 = 12 m
    TapeEntity tUnreg;
    tUnreg.startNodeId = jUnregId;
    tUnreg.catalogTapeId = "TAPE_16";
    tUnreg.regulated = false;
    tUnreg.vertices = {{6.0, 0.0}, {16.0, 0.0}};
    proj.addEntity(tUnreg);

    // Regulated tape: enforces minimum submain floor of 20.0 m (higher than 12 m)
    TapeEntity tReg;
    tReg.startNodeId = jRegId;
    tReg.catalogTapeId = "TAPE_16";
    tReg.regulated = true;
    tReg.submainMinPressureM = 20.0;
    tReg.vertices = {{7.0, 0.0}, {17.0, 0.0}};
    proj.addEntity(tReg);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    REQUIRE(res.value->zones.size() == 1);
    // Regulated tape needs inlet setting + minimum differential at its submain node:
    // 10 m (catalog default inlet) + 20 m = 30 m, plus a negligible (<1e-3 m) friction
    // drop over 2 m of 50 mm pipe. This dominates the unregulated 12 m midpoint target.
    CHECK_NEAR(res.value->zones[0].requiredValveDownstreamPressureM, 30.0, 1e-3);
}

namespace {

void addTestTapeCatalog(Project& proj) {
    TapeCatalogItem tCat;
    tCat.base.id = "TAPE_16";
    tCat.base.description = "Tape 16";
    tCat.base.supplierCode = "T1";
    tCat.base.usageCode = "L";
    tCat.pipeType = "LDP";
    tCat.nominalDiameterMm = 16.0;
    tCat.actualDiameterMm = 13.8;
    tCat.roughnessC = 140.0;
    tCat.allowablePressureM = 80.0;
    tCat.defaultInletPressureM = 10.0;
    tCat.minPressureM = 8.0;
    tCat.maxPressureM = 16.0;
    tCat.useIterationMethod = true;
    tCat.emitterConstantK = 0.469;
    tCat.emitterIndexN = 0.56;
    tCat.emitterSpacingM = 0.4;
    proj.catalog.tapes.push_back(tCat);
}

bool hasDiag(const std::vector<Diagnostic>& diags, const std::string& ruleId,
             std::optional<EntityId> entityId = std::nullopt) {
    for (const auto& d : diags) {
        if (d.ruleId == ruleId && (!entityId.has_value() || d.entityId == entityId)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Hydraulic engine: tape on non-permanent collinear junction keeps its submain flow") {
    auto proj = makeBaseProject();
    addTestTapeCatalog(proj);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 40.0;
    ws.staticHeadM = 40.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "TapeJ";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jT;  // non-permanent, collinear between cv and outlet
    jT.position = {10.0, 0.0};
    const EntityId jTId = proj.addEntity(jT);

    OutletEntity out;
    out.position = {15.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 3600.0;  // 1 L/s
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    const EntityId p1 = addPipe(proj, cvId, jTId, false, "PIPE_25_MLZ");
    const EntityId p2 = addPipe(proj, jTId, outId, false, "PIPE_25_MLZ");

    TapeEntity tape;
    tape.startNodeId = jTId;
    tape.catalogTapeId = "TAPE_16";
    tape.vertices = {{10.0, 0.0}, {10.0, 20.0}};
    const EntityId tapeId = proj.addEntity(tape);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    REQUIRE(res.value->zones.size() == 1);
    const auto& zone = res.value->zones[0];
    const double tapeFlowLs = zone.totalFlowLs - 1.0;
    CHECK(tapeFlowLs > 1e-3);  // 50 emitters x ~1.7 L/h

    const auto* pr1 = findPipeResult(*res.value, p1);
    const auto* pr2 = findPipeResult(*res.value, p2);
    REQUIRE(pr1 != nullptr);
    REQUIRE(pr2 != nullptr);
    // Upstream pipe carries outlet + tape; downstream pipe carries only the outlet.
    CHECK_NEAR(pr1->hydraulic.flowLs, 1.0 + tapeFlowLs, 1e-9);
    CHECK_NEAR(pr2->hydraulic.flowLs, 1.0, 1e-9);

    // The tape is solved at the actual pressure of its feed junction.
    const auto* tapeEnt = std::get_if<TapeEntity>(proj.findEntity(tapeId));
    REQUIRE(tapeEnt != nullptr);
    REQUIRE(tapeEnt->hydraulicResult.has_value());
    CHECK_NEAR(tapeEnt->hydraulicResult->inletPressureActualM,
               pr1->hydraulic.endPressureM, 1e-6);
    CHECK(tapeEnt->hydraulicResult->inletPressureActualM <
          zone.presentValveDownstreamPressureM - 0.1);
}

TEST_CASE("Hydraulic engine: regulated tape is solved at its inlet setting, never above it") {
    auto proj = makeBaseProject();
    addTestTapeCatalog(proj);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 15.0;  // submain ~14.9 m: above 10 m setting, below 10 + 20 m requirement
    ws.staticHeadM = 15.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "RegTape";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jR;
    jR.position = {6.0, 0.0};
    jR.permanent = true;
    const EntityId jRId = proj.addEntity(jR);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, jRId, false, "PIPE_50_MLZ");

    TapeEntity tReg;
    tReg.startNodeId = jRId;
    tReg.catalogTapeId = "TAPE_16";
    tReg.regulated = true;
    tReg.inletPressureM = 10.0;
    tReg.submainMinPressureM = 20.0;
    tReg.vertices = {{6.0, 0.0}, {16.0, 0.0}};
    const EntityId tapeId = proj.addEntity(tReg);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    REQUIRE(res.value->zones.size() == 1);
    CHECK(res.value->zones[0].presentValveDownstreamPressureM > 14.0);
    CHECK(res.value->zones[0].presentValveDownstreamPressureM < 15.0);
    // Required valve pressure = 10 m setting + 20 m differential (+ negligible drop).
    CHECK_NEAR(res.value->zones[0].requiredValveDownstreamPressureM, 30.0, 1e-3);

    const auto* tapeEnt = std::get_if<TapeEntity>(proj.findEntity(tapeId));
    REQUIRE(tapeEnt != nullptr);
    REQUIRE(tapeEnt->hydraulicResult.has_value());
    CHECK_NEAR(tapeEnt->hydraulicResult->inletPressureActualM, 10.0, 1e-9);
    CHECK(hasDiag(res.value->diagnostics, "REQ-CALC-010", tapeId));
}

TEST_CASE("Hydraulic engine: stale junction elevation ignored on a flat project") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Flat";
    const EntityId cvId = proj.addEntity(cv);

    // Elevation cached by an earlier design on terrain that has since been deleted.
    HydraulicJunctionEntity j;
    j.position = {10.0, 0.0};
    j.permanent = true;
    j.elevationM = 50.0;
    const EntityId jId = proj.addEntity(j);

    OutletEntity out;
    out.position = {15.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    const EntityId p1 = addPipe(proj, cvId, jId, false, "PIPE_50_MLZ");
    const EntityId p2 = addPipe(proj, jId, outId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    CHECK(res.value->isFlatProject);
    for (EntityId pid : {p1, p2}) {
        const auto* pr = findPipeResult(*res.value, pid);
        REQUIRE(pr != nullptr);
        CHECK_NEAR(pr->hydraulic.elevationChangeM, 0.0, 1e-12);
        CHECK_NEAR(pr->hydraulic.length3dM, 5.0, 1e-12);
        CHECK(!pr->hasNegativePressure);
    }
    CHECK(!hasDiag(res.value->diagnostics, "REQ-NEG-PRESS"));
}

TEST_CASE("Hydraulic engine: terrain run re-samples junctions instead of mixing stale cache") {
    auto proj = makeBaseProject();
    // Flat terrain plane z = 0 covering [-5, 25] x [-5, 5].
    for (const Point2D& p : {Point2D{-5.0, -5.0}, Point2D{-5.0, 5.0},
                             Point2D{25.0, -5.0}, Point2D{25.0, 5.0}}) {
        SpotHeightEntity s;
        s.position = p;
        s.heightM = 0.0;
        proj.addEntity(s);
    }
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Terrain";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity j;
    j.position = {10.0, 0.0};
    j.permanent = true;
    j.elevationM = 50.0;  // stale: the terrain was edited to z = 0 afterwards
    const EntityId jId = proj.addEntity(j);

    OutletEntity out;
    out.position = {15.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    const EntityId p1 = addPipe(proj, cvId, jId, false, "PIPE_50_MLZ");
    addPipe(proj, jId, outId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    CHECK(!res.value->isFlatProject);
    const auto* pr1 = findPipeResult(*res.value, p1);
    REQUIRE(pr1 != nullptr);
    CHECK_NEAR(pr1->hydraulic.elevationChangeM, 0.0, 1e-9);
    const auto& jAfter = std::get<HydraulicJunctionEntity>(*proj.findEntity(jId));
    REQUIRE(jAfter.elevationM.has_value());
    CHECK_NEAR(*jAfter.elevationM, 0.0, 1e-9);
}

TEST_CASE("Hydraulic engine: interpolateElevations=false keeps tapes flat too") {
    auto proj = makeBaseProject();
    addTestTapeCatalog(proj);
    // Sloped terrain z = x over [-5, 25] x [-5, 5].
    for (const Point2D& p : {Point2D{-5.0, -5.0}, Point2D{-5.0, 5.0},
                             Point2D{25.0, -5.0}, Point2D{25.0, 5.0}}) {
        SpotHeightEntity s;
        s.position = p;
        s.heightM = p.x;
        proj.addEntity(s);
    }
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "NoInterp";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity j;
    j.position = {6.0, 0.0};
    j.permanent = true;
    const EntityId jId = proj.addEntity(j);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, jId, false, "PIPE_50_MLZ");

    TapeEntity tape;
    tape.startNodeId = jId;
    tape.catalogTapeId = "TAPE_16";
    tape.vertices = {{6.0, 0.0}, {16.0, 0.0}};
    const EntityId tapeId = proj.addEntity(tape);

    const auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.interpolateElevations = false;
    const auto res = engine->runDesign(proj, opts);
    REQUIRE(res.ok());
    const auto* tapeEnt = std::get_if<TapeEntity>(proj.findEntity(tapeId));
    REQUIRE(tapeEnt != nullptr);
    REQUIRE(tapeEnt->hydraulicResult.has_value());
    // Nodes are flat (z = 0), so the tape must be flat as well: 3D length == 10 m
    // (on the z = x terrain it would be 10 * sqrt(2) = 14.142 m).
    CHECK_NEAR(tapeEnt->hydraulicResult->totalLength3dM, 10.0, 1e-9);
}

TEST_CASE("Hydraulic engine: no catalog pipe for the zone usage fails the run (hard error)") {
    auto proj = makeBaseProject();
    for (auto& p : proj.catalog.pipes) {
        p.base.usageCode = "M";  // nothing usable for 'Z' zone pipes
    }
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "NoPool";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    const EntityId pz = addPipe(proj, cvId, outId, true, "PIPE_20_MLZ");  // stale size

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    // An unsizable pipe must not be analysed as a frictionless pipe: the run fails.
    REQUIRE(!res.ok());
    CHECK(res.error == ErrorCode::ValidationFailed);
    CHECK(!res.message.empty());
    bool sawError = false;
    for (const auto& d : res.diagnostics) {
        if (d.ruleId == "REQ-PIPE-NO-CANDIDATE" && d.severity == DiagnosticSeverity::Error &&
            d.entityId == pz) {
            sawError = true;
        }
    }
    CHECK(sawError);
    // Nothing is applied by a failed run.
    const auto& pipeAfter = std::get<PipeEntity>(*proj.findEntity(pz));
    CHECK(!pipeAfter.hydraulicResult.has_value());
}

TEST_CASE("Hydraulic engine: no catalog pipe for mainline usage fails the run (hard error)") {
    auto proj = makeBaseProject();
    for (auto& p : proj.catalog.pipes) {
        p.base.usageCode = "Z";  // nothing usable for 'M' mainline pipes
    }
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "NoMainPool";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    const EntityId pm = addPipe(proj, wsId, cvId, true);
    addPipe(proj, cvId, outId, true);

    const auto res = createHydraulicDesignEngine()->runDesign(proj);
    REQUIRE(!res.ok());
    CHECK(res.error == ErrorCode::ValidationFailed);
    bool sawError = false;
    for (const auto& d : res.diagnostics) {
        if (d.ruleId == "REQ-PIPE-NO-CANDIDATE" && d.severity == DiagnosticSeverity::Error &&
            d.entityId == pm) {
            sawError = true;
        }
    }
    CHECK(sawError);
}

TEST_CASE("Hydraulic engine: 40-pipe candidate cap filters invalid items and sorts per §4.1") {
    auto proj = makeBaseProject();
    proj.catalog.pipes.clear();
    auto addCat = [&](const std::string& id, const std::string& type, double diamMm) {
        PipeCatalogItem p;
        p.base.id = id;
        p.base.description = id;
        p.base.supplierCode = "SUP1";
        p.base.usageCode = "MLZ";
        p.base.wholesaleCost = diamMm;
        p.pipeType = type;
        p.nominalDiameterMm = diamMm;
        p.actualDiameterMm = diamMm;
        p.roughnessC = 140.0;
        p.allowablePressureM = 60.0;
        proj.catalog.pipes.push_back(p);
    };
    // Two invalid items whose ids sort first.
    addCat("AAA_BAD1", "PVC", 0.0);
    addCat("AAA_BAD2", "PVC", 0.0);
    // 40 valid small PVC pipes (10..49 mm).
    for (int i = 0; i < 40; ++i) {
        const std::string id = std::string("P") + (i < 10 ? "0" : "") + std::to_string(i);
        addCat(id, "PVC", 10.0 + i);
    }
    // One large ABS pipe whose id sorts last but whose Pipe Type sorts first.
    addCat("ZZ_BIG", "ABS", 100.0);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 60.0;
    ws.staticHeadM = 60.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Big";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 18000.0;  // 5 L/s needs D >= sqrt(4Q/(pi*1.5)) = 65.1 mm
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "ZZ_BIG");
    const EntityId pz = addPipe(proj, cvId, outId, true);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto* pr = findPipeResult(*res.value, pz);
    REQUIRE(pr != nullptr);
    CHECK(pr->assignedCatalogPipeId == "ZZ_BIG");
    CHECK(!pr->exceedsMaxVelocity);
    CHECK(!hasDiag(res.value->diagnostics, "REQ-VEL-MAX", pz));
}

TEST_CASE("Hydraulic engine: zero-flow computer-sized pipe drops its stale catalog size") {
    auto proj = makeBaseProject();
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);

    HydraulicJunctionEntity jDead;
    jDead.position = {5.0, 5.0};
    jDead.permanent = true;
    const EntityId jDeadId = proj.addEntity(jDead);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 1800.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId);
    addPipe(proj, cvId, outId);
    const EntityId pDead = addPipe(proj, cvId, jDeadId, true, "PIPE_32_MLZ");  // from older run

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto* prDead = findPipeResult(*res.value, pDead);
    REQUIRE(prDead != nullptr);
    CHECK(prDead->zeroFlowSentinel);
    // NO PIPE SELECTED: the entity must not keep the size from the earlier run.
    CHECK(std::get<PipeEntity>(*proj.findEntity(pDead)).catalogPipeId.empty());
}

TEST_CASE("Hydraulic engine: mainline allowable-pressure check covers every zone duty") {
    auto proj = makeBaseProject();
    PipeCatalogItem lowP;
    lowP.base.id = "PIPE_50_LOWP";
    lowP.base.description = "50mm low pressure class";
    lowP.base.supplierCode = "SUP1";
    lowP.base.usageCode = "MLZ";
    lowP.pipeType = "PVC";
    lowP.nominalDiameterMm = 50.0;
    lowP.actualDiameterMm = 50.0;
    lowP.roughnessC = 148.0;
    lowP.allowablePressureM = 49.0;
    proj.catalog.pipes.push_back(lowP);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 50.0;
    ws.staticHeadM = 50.0;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    HydraulicJunctionEntity j;
    j.position = {10.0, 0.0};
    j.permanent = true;
    const EntityId jId = proj.addEntity(j);

    ControlValveEntity cvA;
    cvA.position = {15.0, 0.0};
    cvA.catalogValveId = "VALVE_25";
    cvA.zoneName = "A";
    const EntityId cvAId = proj.addEntity(cvA);

    ControlValveEntity cvB;
    cvB.position = {10.0, 5.0};
    cvB.catalogValveId = "VALVE_25";
    cvB.zoneName = "B";
    const EntityId cvBId = proj.addEntity(cvB);

    OutletEntity outA;
    outA.position = {20.0, 0.0};
    outA.catalogOutletId = "OUT_DP";
    outA.targetPressureM = 15.0;
    outA.flowLh = 3600.0;  // 1 L/s
    const EntityId outAId = proj.addEntity(outA);

    OutletEntity outB;
    outB.position = {10.0, 10.0};
    outB.catalogOutletId = "OUT_DP";
    outB.targetPressureM = 15.0;
    outB.flowLh = 360.0;  // 0.1 L/s
    const EntityId outBId = proj.addEntity(outB);

    // 10 m of 25 mm (C=144): drop 1.895 m at 1 L/s (zone A), 0.027 m at 0.1 L/s (zone B).
    addPipe(proj, wsId, jId, false, "PIPE_25_MLZ");
    const EntityId pJA = addPipe(proj, jId, cvAId, false, "PIPE_50_LOWP");
    addPipe(proj, jId, cvBId, false, "PIPE_50_LOWP");
    addPipe(proj, cvAId, outAId, false, "PIPE_50_MLZ");
    addPipe(proj, cvBId, outBId, false, "PIPE_50_MLZ");

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    REQUIRE(res.ok());
    const auto* prJA = findPipeResult(*res.value, pJA);
    REQUIRE(prJA != nullptr);
    // Zone A (peak flow on J->A) leaves ~48.1 m on this pipe (< 49 m), but during
    // zone B's duty the idle pipe J->A sits at ~49.97 m (> 49 m allowable).
    CHECK(prJA->exceedsAllowablePressure);
    CHECK(hasDiag(res.value->diagnostics, "REQ-PIPE-MAX-PRESS", pJA));
}

TEST_CASE("Hydraulic engine: DES-499 tape on control valve aborts the design") {
    auto proj = makeBaseProject();
    addTestTapeCatalog(proj);
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE_25";
    cv.zoneName = "Des499";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {10.0, 0.0};
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
    addPipe(proj, cvId, outId, false, "PIPE_50_MLZ");

    TapeEntity bad;
    bad.startNodeId = cvId;
    bad.catalogTapeId = "TAPE_16";
    bad.vertices = {{5.0, 0.0}, {5.0, 10.0}};
    proj.addEntity(bad);

    const auto engine = createHydraulicDesignEngine();
    const auto res = engine->runDesign(proj);
    CHECK(!res.ok());
    CHECK(hasDiag(res.diagnostics, "DES-499"));
}

TEST_CASE("Hydraulic engine: cavitation boundary at exactly -6.0 m vs below (§3.4 #3)") {
    auto runAtHead = [](double headM) {
        auto proj = makeBaseProject();
        ValveCatalogItem v0;
        v0.base.id = "VALVE_0";
        v0.base.description = "Lossless valve";
        v0.base.supplierCode = "SUP1";
        v0.headlossConstant = 0.0;
        v0.headlossIndex = 2.0;
        v0.headlossIntercept = 0.0;
        proj.catalog.valves.push_back(v0);

        WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        ws.headM = headM;
        ws.staticHeadM = headM;
        ws.maxFlowLs = 5.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.position = {5.0, 0.0};
        cv.catalogValveId = "VALVE_0";
        cv.zoneName = "Suction";
        const EntityId cvId = proj.addEntity(cv);

        OutletEntity out;
        out.position = {10.0, 0.0};
        out.catalogOutletId = "OUT_DP";
        out.targetPressureM = 15.0;
        out.flowLh = 3.6;  // friction over 2 x 5 m of 50 mm pipe = 1.7e-7 m
        const EntityId outId = proj.addEntity(out);

        addPipe(proj, wsId, cvId, false, "PIPE_50_MLZ");
        addPipe(proj, cvId, outId, false, "PIPE_50_MLZ");

        const auto engine = createHydraulicDesignEngine();
        return engine->runDesign(proj);
    };

    const auto atLimit = runAtHead(-6.0);
    REQUIRE(atLimit.ok());
    CHECK(hasDiag(atLimit.value->diagnostics, "REQ-NEG-PRESS"));
    CHECK(!hasDiag(atLimit.value->diagnostics, "REQ-HYD-CAVITATION"));

    const auto below = runAtHead(-6.01);
    REQUIRE(below.ok());
    CHECK(hasDiag(below.value->diagnostics, "REQ-HYD-CAVITATION"));
}
