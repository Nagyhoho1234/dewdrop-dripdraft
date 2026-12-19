// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <string>

#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

CatalogItemBase makeBase(const std::string& id,
                         const std::string& desc = "Item",
                         const std::string& supplier = "SUP1") {
    CatalogItemBase b;
    b.id = id;
    b.description = desc;
    b.supplierCode = supplier;
    b.usageCode = "Y";
    b.wholesaleCost = 10.0;
    b.retailPrice = 15.0;
    return b;
}

PipeCatalogItem makePipeItem(const std::string& id,
                             const std::string& usage = "M",
                             double actualMm = 25.0,
                             double roughnessC = 140.0) {
    PipeCatalogItem p;
    p.base = makeBase(id, "Pipe " + id);
    p.base.usageCode = usage;
    p.pipeType = "PVC";
    p.nominalDiameterMm = 25.0;
    p.actualDiameterMm = actualMm;
    p.roughnessC = roughnessC;
    p.allowablePressureM = 100.0;
    return p;
}

bool hasRule(const ValidationReport& r,
             const std::string& ruleId,
             DiagnosticSeverity sev) {
    for (const auto& d : r.diagnostics) {
        if (d.ruleId == ruleId && d.severity == sev) {
            return true;
        }
    }
    return false;
}

Project makeValidSingleZoneProject() {
    Project p = Project::createNew(UnitPreset::Metric);
    p.catalog.pipes.push_back(makePipeItem("p_main", "M", 32.0, 150.0));
    p.catalog.pipes.push_back(makePipeItem("p_zone", "Z", 20.0, 140.0));

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "WS1";
    const EntityId wsId = p.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {10.0, 0.0};
    cv.zoneName = "Zone 1";
    const EntityId cvId = p.addEntity(cv);

    OutletEntity out;
    out.position = {20.0, 0.0};
    const EntityId outId = p.addEntity(out);

    PipeEntity mainPipe;
    mainPipe.startNodeId = wsId;
    mainPipe.endNodeId = cvId;
    mainPipe.catalogPipeId = "p_main";
    p.addEntity(mainPipe);

    PipeEntity zonePipe;
    zonePipe.startNodeId = cvId;
    zonePipe.endNodeId = outId;
    zonePipe.catalogPipeId = "p_zone";
    p.addEntity(zonePipe);

    return p;
}

}  // namespace

TEST_CASE("Validator accepts valid single-zone project") {
    auto validator = createProjectValidator();
    Project p = makeValidSingleZoneProject();
    const auto report = validator->validateProject(p);
    CHECK(report.isValid());
    CHECK(!report.hasWarnings());
}

TEST_CASE("Validator enforces REQ-LIM-001 water supply and pipe count limits") {
    auto validator = createProjectValidator();

    // Two water supplies
    {
        Project p = makeValidSingleZoneProject();
        WaterSupplyEntity ws2;
        ws2.position = {50.0, 50.0};
        ws2.name = "WS2";
        p.addEntity(ws2);
        const auto r = validator->validateNetworkTopology(p);
        CHECK(r.hasErrors());
        CHECK(hasRule(r, "REQ-LIM-001", DiagnosticSeverity::Error));
    }

    // Two pipes directly on WaterSupply
    {
        Project p = makeValidSingleZoneProject();
        HydraulicJunctionEntity j2;
        j2.position = {0.0, 10.0};
        const EntityId j2Id = p.addEntity(j2);
        CHECK(!validator->canAddPipe(p, 1, j2Id).ok());

        PipeEntity extra;
        extra.startNodeId = 1;
        extra.endNodeId = j2Id;
        p.addEntity(extra);
        const auto r = validator->validateNetworkTopology(p);
        CHECK(hasRule(r, "REQ-LIM-001", DiagnosticSeverity::Error));
    }

    // 5th connection on a junction blocked
    {
        Project p = Project::createNew();
        HydraulicJunctionEntity center;
        center.position = {0.0, 0.0};
        const EntityId cId = p.addEntity(center);
        for (int i = 0; i < 4; ++i) {
            HydraulicJunctionEntity leaf;
            leaf.position = {static_cast<double>(i + 1) * 5.0, 0.0};
            const EntityId lId = p.addEntity(leaf);
            CHECK(validator->canAddPipe(p, cId, lId).ok());
            PipeEntity pipe;
            pipe.startNodeId = cId;
            pipe.endNodeId = lId;
            p.addEntity(pipe);
        }
        HydraulicJunctionEntity leaf5;
        leaf5.position = {0.0, 5.0};
        const EntityId l5Id = p.addEntity(leaf5);
        CHECK(validator->canAddPipe(p, cId, l5Id).error == ErrorCode::LimitExceeded);
        PipeEntity pipe5;
        pipe5.startNodeId = cId;
        pipe5.endNodeId = l5Id;
        p.addEntity(pipe5);
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }

    // 37 control valves exceeds 36 limit
    {
        Project p = Project::createNew();
        for (int i = 0; i < 37; ++i) {
            ControlValveEntity cv;
            cv.position = {static_cast<double>(i) * 2.0, 0.0};
            cv.zoneName = "Z" + std::to_string(i + 1);
            p.addEntity(cv);
        }
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }
}

TEST_CASE("Validator catches AT-03a, AT-03b, AT-03c, and AT-03d") {
    auto validator = createProjectValidator();

    // AT-03a: Unconnected outlet -> Warning with exact location
    {
        Project p = makeValidSingleZoneProject();
        OutletEntity orphan;
        orphan.position = {33.5, 44.25};
        p.addEntity(orphan);
        const auto r = validator->validateNetworkTopology(p);
        CHECK(r.isValid());  // Warning does not block
        CHECK(r.hasWarnings());
        bool found = false;
        for (const auto& d : r.diagnostics) {
            if (d.ruleId == "AT-03a" && d.severity == DiagnosticSeverity::Warning &&
                d.location.has_value() && std::abs(d.location->x - 33.5) < 1e-9 &&
                std::abs(d.location->y - 44.25) < 1e-9) {
                found = true;
            }
        }
        CHECK(found);
    }

    // AT-03b: Unconnected control valve -> Error with exact location
    {
        Project p = makeValidSingleZoneProject();
        ControlValveEntity cv;
        cv.position = {12.0, 34.0};
        cv.zoneName = "Orphan Valve";
        p.addEntity(cv);
        const auto r = validator->validateNetworkTopology(p);
        CHECK(!r.isValid());
        bool found = false;
        for (const auto& d : r.diagnostics) {
            if (d.ruleId == "AT-03b" && d.severity == DiagnosticSeverity::Error &&
                d.location.has_value() && std::abs(d.location->x - 12.0) < 1e-9 &&
                std::abs(d.location->y - 34.0) < 1e-9) {
                found = true;
            }
        }
        CHECK(found);
    }

    // AT-03c: Direct outlet-to-supply without intervening ControlValve
    {
        Project p = Project::createNew();
        WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        const EntityId wsId = p.addEntity(ws);
        OutletEntity out;
        out.position = {5.0, 0.0};
        const EntityId outId = p.addEntity(out);
        PipeEntity pipe;
        pipe.startNodeId = wsId;
        pipe.endNodeId = outId;
        p.addEntity(pipe);
        const auto r = validator->validateNetworkTopology(p);
        CHECK(hasRule(r, "REQ-VAL-002", DiagnosticSeverity::Error));
    }

    // AT-03d: Block deleting ControlValve connecting mainline and zone pipes
    {
        Project p = makeValidSingleZoneProject();
        const auto st = validator->canDeleteEntity(p, 2);  // ControlValve UID 2
        CHECK(!st.ok());
        CHECK(st.error == ErrorCode::TopologicalViolation);
        // Deleting outlet is allowed
        CHECK(validator->canDeleteEntity(p, 3).ok());
    }
}

TEST_CASE("Validator detects empty zones, duplicate zone names, and two valves per zone") {
    auto validator = createProjectValidator();

    // Empty zone (connected to WS, 0 downstream outlets)
    {
        Project p = Project::createNew();
        WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        const EntityId wsId = p.addEntity(ws);
        ControlValveEntity cv;
        cv.position = {5.0, 0.0};
        cv.zoneName = "EmptyZone";
        const EntityId cvId = p.addEntity(cv);
        PipeEntity pipe;
        pipe.startNodeId = wsId;
        pipe.endNodeId = cvId;
        p.addEntity(pipe);
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-VAL-006",
                      DiagnosticSeverity::Error));
    }

    // Duplicate zone names
    {
        Project p = makeValidSingleZoneProject();
        ControlValveEntity cv2;
        cv2.position = {10.0, 10.0};
        cv2.zoneName = "Zone 1";
        p.addEntity(cv2);
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-VAL-006",
                      DiagnosticSeverity::Error));
    }

    // Two valves connected to the same zone
    {
        Project p = makeValidSingleZoneProject();
        ControlValveEntity cv2;
        cv2.position = {20.0, 10.0};
        cv2.zoneName = "Zone 2";
        const EntityId cv2Id = p.addEntity(cv2);
        PipeEntity p2;
        p2.startNodeId = 3;  // outlet in Zone 1
        p2.endNodeId = cv2Id;
        p.addEntity(p2);
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }
}

TEST_CASE("Validator enforces valve-under-head exception, self-loops, and parallel pipes") {
    auto validator = createProjectValidator();

    // Valve-under-head: coincident CV + Outlet, CV connected to WS and single Outlet
    {
        Project p = Project::createNew();
        WaterSupplyEntity ws;
        ws.position = {0.0, 0.0};
        const EntityId wsId = p.addEntity(ws);
        ControlValveEntity cv;
        cv.position = {10.0, 0.0};
        cv.zoneName = "VUH";
        const EntityId cvId = p.addEntity(cv);
        OutletEntity out;
        out.position = {10.0, 0.0};
        const EntityId outId = p.addEntity(out);
        PipeEntity p1;
        p1.startNodeId = wsId;
        p1.endNodeId = cvId;
        p.addEntity(p1);
        PipeEntity p2;
        p2.startNodeId = cvId;
        p2.endNodeId = outId;
        p.addEntity(p2);
        CHECK(validator->validateNetworkTopology(p).isValid());
    }

    // Coincident outlets rejected
    {
        Project p = makeValidSingleZoneProject();
        OutletEntity dup;
        dup.position = {20.0, 0.0};
        p.addEntity(dup);
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-VAL-003",
                      DiagnosticSeverity::Error));
    }

    // Self-loop and duplicate parallel pipe
    {
        Project p = makeValidSingleZoneProject();
        CHECK(!validator->canAddPipe(p, 1, 1).ok());
        CHECK(!validator->canAddPipe(p, 1, 2).ok());
        CHECK(!validator->canAddPipe(p, 2, 1).ok());

        PipeEntity selfLoop;
        selfLoop.startNodeId = 1;
        selfLoop.endNodeId = 1;
        p.addEntity(selfLoop);

        PipeEntity dupPipe;
        dupPipe.startNodeId = 2;
        dupPipe.endNodeId = 1;
        p.addEntity(dupPipe);

        PipeEntity badNode;
        badNode.startNodeId = 999;
        badNode.endNodeId = 1;
        p.addEntity(badNode);

        PipeEntity badCat;
        badCat.startNodeId = 3;
        badCat.endNodeId = 998;
        badCat.catalogPipeId = "missing_pipe";
        p.addEntity(badCat);

        const auto r = validator->validateNetworkTopology(p);
        CHECK(hasRule(r, "REQ-VAL-003", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-DOM-010", DiagnosticSeverity::Error));
    }
}

TEST_CASE("Validator checks pump/misc port counts and loop exclusions") {
    auto validator = createProjectValidator();

    // Pump with 3 pipes rejected
    {
        Project p = Project::createNew();
        PumpEntity pump;
        pump.position = {0.0, 0.0};
        const EntityId pumpId = p.addEntity(pump);
        for (int i = 0; i < 3; ++i) {
            HydraulicJunctionEntity j;
            j.position = {static_cast<double>(i + 1) * 5.0, 0.0};
            const EntityId jId = p.addEntity(j);
            if (i == 2) {
                CHECK(!validator->canAddPipe(p, pumpId, jId).ok());
            }
            PipeEntity pipe;
            pipe.startNodeId = pumpId;
            pipe.endNodeId = jId;
            p.addEntity(pipe);
        }
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-VAL-004",
                      DiagnosticSeverity::Error));
    }

    // 1-port online MiscHydraulic allows at most 1 pipe
    {
        Project p = Project::createNew();
        OtherHydraulicCatalogItem airValve;
        airValve.base = makeBase("av1", "Air Release");
        airValve.inlet = {"NPT", ConnectionGender::Male, "T", 25.0, {}};
        // outlet empty -> 1-port online
        p.catalog.otherHydraulics.push_back(airValve);

        MiscHydraulicEntity m;
        m.position = {0.0, 0.0};
        m.catalogItemId = "av1";
        const EntityId mId = p.addEntity(m);

        HydraulicJunctionEntity j1;
        j1.position = {5.0, 0.0};
        const EntityId j1Id = p.addEntity(j1);
        HydraulicJunctionEntity j2;
        j2.position = {-5.0, 0.0};
        const EntityId j2Id = p.addEntity(j2);

        CHECK(validator->canAddPipe(p, mId, j1Id).ok());
        PipeEntity p1;
        p1.startNodeId = mId;
        p1.endNodeId = j1Id;
        p.addEntity(p1);
        CHECK(!validator->canAddPipe(p, mId, j2Id).ok());
    }

    // Pump and PRV inside a closed loop rejected
    {
        Project p = Project::createNew();
        OtherHydraulicCatalogItem prv;
        prv.base = makeBase("prv1", "PRV 25mm");
        prv.fittingType = "PRV";
        prv.inlet = {"NPT", ConnectionGender::Female, "T", 25.0, {}};
        prv.outlet = {"NPT", ConnectionGender::Female, "T", 25.0, {}};
        p.catalog.otherHydraulics.push_back(prv);

        PumpEntity pump;
        pump.position = {0.0, 0.0};
        const EntityId pumpId = p.addEntity(pump);

        MiscHydraulicEntity prvEnt;
        prvEnt.position = {10.0, 0.0};
        prvEnt.catalogItemId = "prv1";
        const EntityId prvId = p.addEntity(prvEnt);

        HydraulicJunctionEntity j;
        j.position = {5.0, 10.0};
        const EntityId jId = p.addEntity(j);

        PipeEntity e1; e1.startNodeId = pumpId; e1.endNodeId = prvId; p.addEntity(e1);
        PipeEntity e2; e2.startNodeId = prvId; e2.endNodeId = jId; p.addEntity(e2);
        PipeEntity e3; e3.startNodeId = jId; e3.endNodeId = pumpId; p.addEntity(e3);

        const auto r = validator->validateNetworkTopology(p);
        CHECK(hasRule(r, "REQ-VAL-005", DiagnosticSeverity::Error));
    }

    // > 5 pumps in a network containing a loop rejected
    {
        Project p = Project::createNew();
        HydraulicJunctionEntity a; a.position = {0.0, 0.0};
        HydraulicJunctionEntity b; b.position = {5.0, 0.0};
        HydraulicJunctionEntity c; c.position = {2.5, 5.0};
        const EntityId aId = p.addEntity(a);
        const EntityId bId = p.addEntity(b);
        const EntityId cId = p.addEntity(c);
        PipeEntity e1; e1.startNodeId = aId; e1.endNodeId = bId; p.addEntity(e1);
        PipeEntity e2; e2.startNodeId = bId; e2.endNodeId = cId; p.addEntity(e2);
        PipeEntity e3; e3.startNodeId = cId; e3.endNodeId = aId; p.addEntity(e3);
        for (int i = 0; i < 6; ++i) {
            PumpEntity pump;
            pump.position = {20.0 + static_cast<double>(i) * 3.0, 0.0};
            p.addEntity(pump);
        }
        CHECK(hasRule(validator->validateNetworkTopology(p), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }
}

TEST_CASE("Validator checks irrigation areas and layer deletion guards") {
    auto validator = createProjectValidator();

    // Valid rectangle area passes
    {
        Project p = Project::createNew();
        IrrigationAreaEntity area;
        area.name = "Turf";
        area.vertices = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
        p.addEntity(area);
        CHECK(validator->validateProject(p).isValid());
    }

    // Bowtie self-intersecting polygon rejected
    {
        Project p = Project::createNew();
        IrrigationAreaEntity area;
        area.name = "Bowtie";
        area.vertices = {{0, 0}, {10, 10}, {10, 0}, {0, 10}};
        p.addEntity(area);
        CHECK(hasRule(validator->validateProject(p), "REQ-VAL-007",
                      DiagnosticSeverity::Error));
    }

    // 92 vertices rejected
    {
        Project p = Project::createNew();
        IrrigationAreaEntity area;
        area.name = "TooMany";
        for (int i = 0; i < 92; ++i) {
            const double ang = 6.283185307179586 * i / 92.0;
            area.vertices.push_back({std::cos(ang) * 10.0, std::sin(ang) * 10.0});
        }
        p.addEntity(area);
        CHECK(hasRule(validator->validateProject(p), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }

    // Layer deletion guards (REQ-DOM-004)
    {
        Project p = Project::createNew();
        Layer emptyUser;
        emptyUser.name = "USER_EMPTY";
        p.layers.push_back(emptyUser);

        Layer usedUser;
        usedUser.name = "USER_USED";
        p.layers.push_back(usedUser);

        SpotHeightEntity sh;
        sh.base.layer = "USER_USED";
        sh.position = {1.0, 2.0};
        p.addEntity(sh);

        CHECK(!validator->canDeleteLayer(p, "PIPES").ok());
        CHECK(!validator->canDeleteLayer(p, "USER_USED").ok());
        CHECK(validator->canDeleteLayer(p, "USER_EMPTY").ok());
        CHECK(validator->canDeleteLayer(p, "NO_SUCH_LAYER").error == ErrorCode::NotFound);
    }
}

TEST_CASE("Validator checks catalog field constraints, multipliers, and assembly rules") {
    auto validator = createProjectValidator();

    // Bad supplier multiplier count and out-of-range factor
    {
        CatalogSnapshot cat;
        SupplierMultiplierEntry bad;
        bad.supplierCode = "S1";  // not 4 chars
        bad.multiplierA = 0.00001;
        bad.multiplierB = 10.5;
        cat.supplierMultipliers.push_back(bad);
        const auto r = validator->validateCatalog(cat);
        CHECK(hasRule(r, "REQ-DOM-015", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-LIM-001", DiagnosticSeverity::Error));

        CatalogSnapshot tooMany;
        for (int i = 0; i < 261; ++i) {
            SupplierMultiplierEntry e;
            e.supplierCode = "A000";
            e.multiplierA = 1.0;
            tooMany.supplierMultipliers.push_back(e);
        }
        CHECK(hasRule(validator->validateCatalog(tooMany), "REQ-LIM-001",
                      DiagnosticSeverity::Error));
    }

    // Bad pipe, nozzle, matched outlet, demand point, description/warehouse/costs
    {
        CatalogSnapshot cat;
        auto badPipe = makePipeItem("p1", "M", 0.0, -5.0);
        badPipe.base.description = std::string(41, 'X');
        badPipe.base.warehouseCode = std::string(33, 'W');
        badPipe.base.wholesaleCost = -1.0;
        badPipe.base.retailPrice = -2.0;
        badPipe.base.isAssembly = true;  // forbidden on Pipes
        cat.pipes.push_back(badPipe);

        NozzleCatalogItem badNz;
        badNz.base = makeBase("nz1", "Bad Nozzle");
        badNz.minPressureM = 30.0;
        badNz.maxPressureM = 20.0;
        badNz.arcDeg = 180.0;
        cat.nozzles.push_back(badNz);

        OutletCatalogItem matched;
        matched.base = makeBase("o1", "Matched");
        matched.arcType = OutletArcType::Matched;
        matched.linkedNozzleIds = {"nz1"};
        cat.outlets.push_back(matched);

        OutletCatalogItem demand;
        demand.base = makeBase("o2", "Demand");
        demand.arcType = OutletArcType::DemandPoint;
        demand.linkedNozzleIds = {"nz1"};
        cat.outlets.push_back(demand);

        const auto r = validator->validateCatalog(cat);
        CHECK(hasRule(r, "REQ-VAL-008", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-DOM-011", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-DOM-013", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-DOM-020", DiagnosticSeverity::Error));
        CHECK(hasRule(r, "REQ-DOM-021", DiagnosticSeverity::Error));
    }

    // Assembly cycle detection & outlet assembly rules
    {
        CatalogSnapshot cat;
        CouplerCatalogItem a;
        a.base = makeBase("asmA", "Asm A");
        a.base.isAssembly = true;
        a.base.assemblyMembers.push_back({CatalogGroup::Couplers, "asmB", 1.0, std::nullopt, {}});
        CouplerCatalogItem b;
        b.base = makeBase("asmB", "Asm B");
        b.base.isAssembly = true;
        b.base.assemblyMembers.push_back({CatalogGroup::Couplers, "asmA", 1.0, std::nullopt, {}});
        cat.couplers.push_back(a);
        cat.couplers.push_back(b);

        OutletCatalogItem oPlain;
        oPlain.base = makeBase("oPlain", "Plain Outlet");
        OutletCatalogItem oNested;
        oNested.base = makeBase("oNested", "Nested Outlet Asm");
        oNested.base.isAssembly = true;
        oNested.base.assemblyMembers.push_back({CatalogGroup::Outlets, "oPlain", 1.0, std::nullopt, {}});
        OutletCatalogItem oOuter;
        oOuter.base = makeBase("oOuter", "Outer Outlet Asm");
        oOuter.base.isAssembly = true;
        oOuter.base.assemblyMembers.push_back({CatalogGroup::Outlets, "oNested", 1.0, std::nullopt, {}});
        oOuter.base.assemblyMembers.push_back({CatalogGroup::Outlets, "oPlain", 2.0, std::nullopt, {}});
        cat.outlets.push_back(oPlain);
        cat.outlets.push_back(oNested);
        cat.outlets.push_back(oOuter);

        const auto r = validator->validateCatalog(cat);
        int asmErrors = 0;
        for (const auto& d : r.diagnostics) {
            if (d.ruleId == "REQ-DOM-013" && d.severity == DiagnosticSeverity::Error) {
                ++asmErrors;
            }
        }
        CHECK(asmErrors >= 3);  // cycle + nested outlet assembly + >1 outlet member
    }
}

TEST_CASE("Validator 4c enforces consistent Submain Min Pressure across regulated tapes in one zone (REQ-DOM-050)") {
    auto validator = createProjectValidator();

    auto makeBaseProj = []() {
        Project proj = Project::createNew(UnitPreset::Metric);
        PipeCatalogItem pCat;
        pCat.base.id = "P-TEST";
        pCat.pipeType = "PVC";
        pCat.actualDiameterMm = 20.0;
        pCat.roughnessC = 140.0;
        pCat.allowablePressureM = 60.0;
        proj.catalog.pipes.push_back(pCat);

        TapeCatalogItem tCat;
        tCat.base.id = "T-TEST";
        tCat.base.description = "Regulated Tape";
        tCat.actualDiameterMm = 16.0;
        tCat.emitterConstantK = 1.0;
        tCat.emitterSpacingM = 0.5;
        tCat.minPressureM = 5.0;
        tCat.maxPressureM = 15.0;
        tCat.emitterIndexN = 0.0;
        proj.catalog.tapes.push_back(tCat);

        ValveCatalogItem vCat;
        vCat.base.id = "V-TEST";
        vCat.inlet = {"PVC", ConnectionGender::Female, "S", 20.0, {}};
        vCat.outlet = {"PVC", ConnectionGender::Female, "S", 20.0, {}};
        proj.catalog.valves.push_back(vCat);
        return proj;
    };

    auto countReqDom050 = [&](const Project& proj) {
        const auto r = validator->validateProject(proj);
        int count = 0;
        for (const auto& d : r.diagnostics) {
            if (d.ruleId == "REQ-DOM-050" && d.severity == DiagnosticSeverity::Error &&
                d.message.find("different Submain Min Pressure") != std::string::npos) {
                ++count;
            }
        }
        return count;
    };

    // Case 1: two regulated tapes in the same zone with different submainMinPressureM -> error.
    {
        Project proj = makeBaseProj();
        HydraulicJunctionEntity j1;
        j1.position = {0.0, 0.0};
        HydraulicJunctionEntity j2;
        j2.position = {10.0, 0.0};
        const EntityId j1Id = proj.addEntity(j1);
        const EntityId j2Id = proj.addEntity(j2);

        PipeEntity pipe;
        pipe.startNodeId = j1Id;
        pipe.endNodeId = j2Id;
        pipe.catalogPipeId = "P-TEST";
        proj.addEntity(pipe);

        TapeEntity t1;
        t1.startNodeId = j1Id;
        t1.catalogTapeId = "T-TEST";
        t1.vertices = {{0.0, 0.0}, {0.0, 20.0}};
        t1.regulated = true;
        t1.submainMinPressureM = 8.0;
        proj.addEntity(t1);

        TapeEntity t2;
        t2.startNodeId = j2Id;
        t2.catalogTapeId = "T-TEST";
        t2.vertices = {{10.0, 0.0}, {10.0, 20.0}};
        t2.regulated = true;
        t2.submainMinPressureM = 12.0;
        proj.addEntity(t2);

        CHECK(countReqDom050(proj) == 1);
    }

    // Case 2: matching submainMinPressureM in the same zone -> no 4c error.
    {
        Project proj = makeBaseProj();
        HydraulicJunctionEntity j1;
        j1.position = {0.0, 0.0};
        HydraulicJunctionEntity j2;
        j2.position = {10.0, 0.0};
        const EntityId j1Id = proj.addEntity(j1);
        const EntityId j2Id = proj.addEntity(j2);

        PipeEntity pipe;
        pipe.startNodeId = j1Id;
        pipe.endNodeId = j2Id;
        pipe.catalogPipeId = "P-TEST";
        proj.addEntity(pipe);

        TapeEntity t1;
        t1.startNodeId = j1Id;
        t1.catalogTapeId = "T-TEST";
        t1.vertices = {{0.0, 0.0}, {0.0, 20.0}};
        t1.regulated = true;
        t1.submainMinPressureM = 10.0;
        proj.addEntity(t1);

        TapeEntity t2;
        t2.startNodeId = j2Id;
        t2.catalogTapeId = "T-TEST";
        t2.vertices = {{10.0, 0.0}, {10.0, 20.0}};
        t2.regulated = true;
        t2.submainMinPressureM = 10.0;
        proj.addEntity(t2);

        CHECK(countReqDom050(proj) == 0);
    }

    // Case 3: separated by a ControlValve -> different zones -> allowed.
    {
        Project proj = makeBaseProj();
        HydraulicJunctionEntity j1;
        j1.position = {0.0, 0.0};
        ControlValveEntity cv;
        cv.position = {5.0, 0.0};
        cv.catalogValveId = "V-TEST";
        cv.zoneName = "Z1";
        HydraulicJunctionEntity j2;
        j2.position = {10.0, 0.0};
        const EntityId j1Id = proj.addEntity(j1);
        const EntityId cvId = proj.addEntity(cv);
        const EntityId j2Id = proj.addEntity(j2);

        PipeEntity p1;
        p1.startNodeId = j1Id;
        p1.endNodeId = cvId;
        p1.catalogPipeId = "P-TEST";
        proj.addEntity(p1);

        PipeEntity p2;
        p2.startNodeId = cvId;
        p2.endNodeId = j2Id;
        p2.catalogPipeId = "P-TEST";
        proj.addEntity(p2);

        TapeEntity t1;
        t1.startNodeId = j1Id;
        t1.catalogTapeId = "T-TEST";
        t1.vertices = {{0.0, 0.0}, {0.0, 20.0}};
        t1.regulated = true;
        t1.submainMinPressureM = 8.0;
        proj.addEntity(t1);

        TapeEntity t2;
        t2.startNodeId = j2Id;
        t2.catalogTapeId = "T-TEST";
        t2.vertices = {{10.0, 0.0}, {10.0, 20.0}};
        t2.regulated = true;
        t2.submainMinPressureM = 12.0;
        proj.addEntity(t2);

        CHECK(countReqDom050(proj) == 0);
    }
}

TEST_CASE("WP7: zero-area irrigation polygon is detected at survey coordinates") {
    auto validator = createProjectValidator();
    // Collinear vertices P0, P0 + d, P0 + 2d with 2^-10 granularity coordinates around
    // (650000, 5250000): the absolute shoelace sum cancels 3e12-sized terms and leaves ~1e-4.
    const double x0 = 650000.0 + 3.0 / 1024.0;
    const double y0 = 5250000.0 + 1.0 / 1024.0;
    const double dx = 10.0 + 5.0 / 1024.0;
    const double dy = 20.0 + 7.0 / 1024.0;
    Project p = Project::createNew();
    IrrigationAreaEntity area;
    area.name = "Sliver";
    area.vertices = {{x0, y0}, {x0 + dx, y0 + dy}, {x0 + 2.0 * dx, y0 + 2.0 * dy}};
    p.addEntity(area);
    CHECK(hasRule(validator->validateProject(p), "REQ-VAL-007", DiagnosticSeverity::Error));

    // A genuine 10 x 10 m square at the same location stays valid.
    Project q = Project::createNew();
    IrrigationAreaEntity sq;
    sq.name = "Square";
    sq.vertices = {{x0, y0}, {x0 + 10.0, y0}, {x0 + 10.0, y0 + 10.0}, {x0, y0 + 10.0}};
    q.addEntity(sq);
    CHECK(validator->validateProject(q).isValid());
}

TEST_CASE("WP7: outlet assembly member quantity of 1e300 does not overflow the outlet count") {
    auto validator = createProjectValidator();
    CatalogSnapshot cat;
    OutletCatalogItem oPlain;
    oPlain.base = makeBase("oPlain", "Plain Outlet");
    OutletCatalogItem oAsm;
    oAsm.base = makeBase("oAsm", "Huge Outlet Asm");
    oAsm.base.isAssembly = true;
    oAsm.base.assemblyMembers.push_back({CatalogGroup::Outlets, "oPlain", 1.0e300, std::nullopt, {}});
    cat.outlets.push_back(oPlain);
    cat.outlets.push_back(oAsm);
    const auto r = validator->validateCatalog(cat);
    bool found = false;
    for (const auto& d : r.diagnostics) {
        if (d.ruleId == "REQ-DOM-013" && d.severity == DiagnosticSeverity::Error) found = true;
    }
    CHECK(found);  // far more than one outlet member
}

TEST_CASE("WP7: nozzle/tape maxPressureM <= 0 means no upper limit (no min>max error)") {
    auto validator = createProjectValidator();
    auto errorsFor = [&](double minP, double maxP) {
        CatalogSnapshot cat;
        NozzleCatalogItem nz;
        nz.base = makeBase("nz1", "Nozzle");
        nz.minPressureM = minP;
        nz.maxPressureM = maxP;
        nz.arcDeg = 180.0;
        cat.nozzles.push_back(nz);
        int n = 0;
        for (const auto& d : validator->validateCatalog(cat).diagnostics) {
            if (d.ruleId == "REQ-VAL-008" && d.severity == DiagnosticSeverity::Error &&
                d.message.find("min_pressure_m must be <= max_pressure_m") != std::string::npos) ++n;
        }
        return n;
    };
    CHECK_EQ(errorsFor(5.0, 0.0), 0);   // unset max = unlimited
    CHECK_EQ(errorsFor(0.0, 0.0), 0);
    CHECK_EQ(errorsFor(30.0, 20.0), 1); // real inversion still rejected
    CHECK_EQ(errorsFor(5.0, 20.0), 0);
}
