// D-R2-1: one shared node elevation resolver; user-set junction elevations are
// always respected, any other junction elevation is only a run cache.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "../../src/core/elevation_resolver.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

// Planar terrain z = a + b*x on [-5, 25] x [-5, 25] from four spot heights. A TIN
// reproduces a plane exactly, so expected samples are a + b*x by hand.
std::vector<EntityId> addPlaneTerrain(Project& proj, double a, double b) {
    std::vector<EntityId> ids;
    for (const Point2D& p : {Point2D{-5.0, -5.0}, Point2D{-5.0, 25.0},
                             Point2D{25.0, -5.0}, Point2D{25.0, 25.0}}) {
        SpotHeightEntity s;
        s.position = p;
        s.heightM = a + b * p.x;
        ids.push_back(proj.addEntity(s));
    }
    return ids;
}

Project makeCatalogProject() {
    auto proj = Project::createNew(UnitPreset::Metric, DesignSize::Medium);
    proj.designParameters.maxZonePipeVelocityMs = 1.5;
    proj.designParameters.maxMainlinePipeVelocityMs = 1.5;
    proj.designParameters.maxVelocityIterations = 20;
    auto addPipeCat = [&](const std::string& id, double mm) {
        PipeCatalogItem p;
        p.base.id = id;
        p.base.description = id;
        p.base.supplierCode = "SUP1";
        p.base.usageCode = "MLZ";
        p.base.wholesaleCost = 1.0;
        p.base.retailPrice = 2.0;
        p.pipeType = "PVC_" + id;  // distinct types: no strip across catalog sizes
        p.nominalDiameterMm = mm;
        p.actualDiameterMm = mm;
        p.roughnessC = 140.0;
        p.allowablePressureM = 100.0;
        proj.catalog.pipes.push_back(p);
    };
    addPipeCat("P20", 20.0);
    addPipeCat("P25", 25.0);
    addPipeCat("P32", 32.0);
    addPipeCat("P50", 50.0);

    ValveCatalogItem v;
    v.base.id = "VALVE";
    v.base.description = "Valve";
    v.base.supplierCode = "SUP1";
    v.headlossConstant = 0.2;
    v.headlossIndex = 2.0;
    v.headlossIntercept = 0.1;
    v.minFlowM3h = 0.1;
    v.maxFlowM3h = 20.0;
    proj.catalog.valves.push_back(v);

    OutletCatalogItem oDp;
    oDp.base.id = "OUT_DP";
    oDp.base.description = "Demand Point";
    oDp.base.supplierCode = "SUP1";
    oDp.arcType = OutletArcType::DemandPoint;
    oDp.defaultPressureM = 15.0;
    oDp.defaultFlowLh = 360.0;
    oDp.pressureToleranceAbovePct = 50.0;
    oDp.pressureToleranceBelowPct = 50.0;
    proj.catalog.outlets.push_back(oDp);
    return proj;
}

EntityId addFixedPipe(Project& proj, EntityId a, EntityId b, const std::string& cat) {
    PipeEntity p;
    p.startNodeId = a;
    p.endNodeId = b;
    p.computerSized = false;
    p.catalogPipeId = cat;
    return proj.addEntity(p);
}

EntityId addDemandOutlet(Project& proj, Point2D pos) {
    OutletEntity out;
    out.position = pos;
    out.catalogOutletId = "OUT_DP";
    out.targetPressureM = 15.0;
    out.flowLh = 360.0;
    return proj.addEntity(out);
}

const PipeDesignResult* findPipe(const HydraulicDesignReport& rep, EntityId id) {
    for (const auto& pr : rep.pipeResults) {
        if (pr.pipeId == id) {
            return &pr;
        }
    }
    return nullptr;
}

double bomQuantity(const BomReportResult& bom, const std::string& itemId) {
    double q = 0.0;
    for (const auto& line : bom.items) {
        if (line.itemId == itemId) {
            q += line.quantity;
        }
    }
    return q;
}

// Start / end Z cells of a pipe in the Zone Design (pipe) report.
bool reportPipeZ(const GeneratedReport& rep, EntityId pipeId, std::string& zStart,
                 std::string& zEnd) {
    for (const auto& sec : rep.sections) {
        std::size_t idCol = sec.columns.size(), zsCol = idCol, zeCol = idCol;
        for (std::size_t c = 0; c < sec.columns.size(); ++c) {
            if (sec.columns[c].key == "pipe_id") idCol = c;
            if (sec.columns[c].key == "start_z") zsCol = c;
            if (sec.columns[c].key == "end_z") zeCol = c;
        }
        if (idCol == sec.columns.size() || zsCol == idCol || zeCol == idCol) {
            continue;
        }
        for (const auto& row : sec.rows) {
            if (row.cells.size() > zeCol && row.cells[idCol] == std::to_string(pipeId)) {
                zStart = row.cells[zsCol];
                zEnd = row.cells[zeCol];
                return true;
            }
        }
    }
    return false;
}

const HydraulicJunctionEntity& junctionOf(const Project& proj, EntityId id) {
    return std::get<HydraulicJunctionEntity>(*proj.findEntity(id));
}

}  // namespace

TEST_CASE("Junction elevation API: user-set flag set, cleared and required with a value") {
    HydraulicJunctionEntity j;
    CHECK(!j.elevationUserSet);
    CHECK(!hasUserJunctionElevation(j));
    j.elevationM = 50.0;  // a run cache, not hand-entered
    CHECK(!hasUserJunctionElevation(j));
    setUserJunctionElevation(j, 7.25);
    CHECK(j.elevationUserSet);
    REQUIRE(j.elevationM.has_value());
    CHECK_NEAR(*j.elevationM, 7.25, 0.0);
    CHECK(hasUserJunctionElevation(j));
    clearUserJunctionElevation(j);
    CHECK(!j.elevationUserSet);
    CHECK(!j.elevationM.has_value());
    // A flag without a value is not a usable user elevation.
    j.elevationUserSet = true;
    CHECK(!hasUserJunctionElevation(j));
}

TEST_CASE("Elevation resolver: flat project ignores a stale cache, keeps user-set values") {
    auto proj = makeCatalogProject();
    HydraulicJunctionEntity stale;
    stale.position = {10.0, 0.0};
    stale.elevationM = 50.0;  // cache of an earlier design on deleted terrain
    const EntityId staleId = proj.addEntity(stale);
    HydraulicJunctionEntity user;
    user.position = {12.0, 0.0};
    setUserJunctionElevation(user, 7.25);
    const EntityId userId = proj.addEntity(user);
    const EntityId outId = addDemandOutlet(proj, {15.0, 0.0});

    const NodeElevationResolver r(proj);
    CHECK(!r.usesTerrain());
    CHECK_NEAR(r.resolve(staleId), 0.0, 0.0);
    CHECK(!r.resolveDetailed(staleId).userSet);
    CHECK_NEAR(r.resolve(userId), 7.25, 0.0);
    CHECK(r.resolveDetailed(userId).userSet);
    CHECK_NEAR(r.resolve(outId), 0.0, 0.0);
    CHECK_NEAR(r.resolve(9999), 0.0, 0.0);  // unknown id
}

TEST_CASE("Elevation resolver: terrain run samples the TIN for every non-user node") {
    auto proj = makeCatalogProject();
    addPlaneTerrain(proj, 0.0, 1.0);  // z = x
    HydraulicJunctionEntity stale;
    stale.position = {10.0, 0.0};
    stale.elevationM = 50.0;
    const EntityId staleId = proj.addEntity(stale);
    HydraulicJunctionEntity user;
    user.position = {12.0, 0.0};
    setUserJunctionElevation(user, 3.0);
    const EntityId userId = proj.addEntity(user);
    const EntityId outId = addDemandOutlet(proj, {15.0, 4.0});
    HydraulicJunctionEntity far;
    far.position = {100.0, 0.0};  // outside the TIN
    far.elevationM = 9.0;
    const EntityId farId = proj.addEntity(far);

    const NodeElevationResolver r(proj);
    CHECK(r.usesTerrain());
    CHECK_NEAR(r.resolve(staleId), 10.0, 1e-9);
    CHECK(r.resolveDetailed(staleId).fromTerrain);
    CHECK_NEAR(r.resolve(userId), 3.0, 0.0);
    CHECK_NEAR(r.resolve(outId), 15.0, 1e-9);
    CHECK(r.resolveDetailed(farId).outsideTerrainDomain);
    CHECK_NEAR(r.resolve(farId), 0.0, 0.0);

    // Interpolation off = flat run: only the user-set value survives.
    const NodeElevationResolver flat(proj, /*interpolateFromTerrain=*/false);
    CHECK(!flat.usesTerrain());
    CHECK_NEAR(flat.resolve(staleId), 0.0, 0.0);
    CHECK_NEAR(flat.resolve(outId), 0.0, 0.0);
    CHECK_NEAR(flat.resolve(userId), 3.0, 0.0);
}

// Audit scenario (FINAL_REVIEW R2-1): design on terrain (junctions cached at 50 m),
// delete the terrain, re-run: engine, BOM, reports, labeling and fitting selection
// agree on flat elevations; the user-set junction survives both run types.
//
//   WS(0,0) -P50- CV(5,0) -P25- J1(10,0) -P20- J2(15,0) -P20- OUT(20,0)
//                 CV(5,0) -P32- JU(5,10) -P32- OUT2(5,20)        JU user-set 2 m
TEST_CASE("Elevation resolver: terrain design, delete terrain, re-run - all modules agree") {
    auto proj = makeCatalogProject();
    const std::vector<EntityId> terrainIds = addPlaneTerrain(proj, 50.0, 0.0);  // z = 50

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 60.0;
    ws.staticHeadM = 60.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);
    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);
    HydraulicJunctionEntity j1;
    j1.position = {10.0, 0.0};
    j1.permanent = true;
    const EntityId j1Id = proj.addEntity(j1);
    HydraulicJunctionEntity j2;
    j2.position = {15.0, 0.0};
    j2.permanent = false;
    const EntityId j2Id = proj.addEntity(j2);
    HydraulicJunctionEntity ju;
    ju.position = {5.0, 10.0};
    ju.permanent = true;
    setUserJunctionElevation(ju, 2.0);
    const EntityId juId = proj.addEntity(ju);
    const EntityId outId = addDemandOutlet(proj, {20.0, 0.0});
    const EntityId out2Id = addDemandOutlet(proj, {5.0, 20.0});

    addFixedPipe(proj, wsId, cvId, "P50");
    const EntityId pCvJ1 = addFixedPipe(proj, cvId, j1Id, "P25");
    const EntityId pJ1J2 = addFixedPipe(proj, j1Id, j2Id, "P20");
    const EntityId pJ2Out = addFixedPipe(proj, j2Id, outId, "P20");
    const EntityId pCvJu = addFixedPipe(proj, cvId, juId, "P32");
    const EntityId pJuOut2 = addFixedPipe(proj, juId, out2Id, "P32");

    const auto engine = createHydraulicDesignEngine();

    // --- Run 1: terrain (z = 50 everywhere except the user-set JU = 2).
    const auto run1 = engine->runDesign(proj);
    REQUIRE(run1.ok());
    CHECK(!run1.value->isFlatProject);
    REQUIRE(junctionOf(proj, j1Id).elevationM.has_value());
    CHECK_NEAR(*junctionOf(proj, j1Id).elevationM, 50.0, 1e-9);  // cache written
    CHECK(!junctionOf(proj, j1Id).elevationUserSet);
    CHECK(junctionOf(proj, juId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, juId).elevationM, 2.0, 0.0);  // survives terrain run
    {
        const auto* pr = findPipe(*run1.value, pCvJu);
        REQUIRE(pr != nullptr);
        // CV at 50 m, JU at 2 m: 3D = sqrt(10^2 + 48^2) = sqrt(2404).
        CHECK_NEAR(pr->hydraulic.length3dM, std::sqrt(2404.0), 1e-9);
        const auto* lat = findPipe(*run1.value, pJ1J2);
        REQUIRE(lat != nullptr);
        CHECK_NEAR(lat->hydraulic.length3dM, 5.0, 1e-9);
    }

    // --- Delete the terrain and re-run: flat run.
    for (EntityId id : terrainIds) {
        proj.entities.erase(id);
    }
    const auto run2 = engine->runDesign(proj);
    REQUIRE(run2.ok());
    const HydraulicDesignReport& rep = *run2.value;
    CHECK(rep.isFlatProject);
    // Engine: flat run resets the non-user cache to 0 and keeps JU.
    REQUIRE(junctionOf(proj, j1Id).elevationM.has_value());
    CHECK_NEAR(*junctionOf(proj, j1Id).elevationM, 0.0, 0.0);
    CHECK_NEAR(*junctionOf(proj, j2Id).elevationM, 0.0, 0.0);
    CHECK(junctionOf(proj, juId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, juId).elevationM, 2.0, 0.0);  // survives flat run
    for (EntityId pid : {pCvJ1, pJ1J2, pJ2Out}) {
        const auto* pr = findPipe(rep, pid);
        REQUIRE(pr != nullptr);
        CHECK_NEAR(pr->hydraulic.elevationChangeM, 0.0, 1e-12);
    }
    {
        const auto* pr = findPipe(rep, pCvJu);
        REQUIRE(pr != nullptr);
        CHECK_NEAR(pr->hydraulic.length3dM, std::sqrt(104.0), 1e-9);  // dz = 2
        CHECK_NEAR(std::abs(pr->hydraulic.elevationChangeM), 2.0, 1e-9);
    }

    // Consumers must not depend on the engine's reset: plant a stale cache again
    // (e.g. a legacy file) and check every module still resolves 0 for J1 / J2.
    std::get<HydraulicJunctionEntity>(*proj.findEntityMutable(j1Id)).elevationM = 50.0;
    std::get<HydraulicJunctionEntity>(*proj.findEntityMutable(j2Id)).elevationM = 50.0;

    // BOM 3D lengths: the 10 m lateral stays 10 m; JU branch = 2 * sqrt(104).
    const auto bom = createBomCostingEngine()->generateBomReport(BomReportKind::Bom, proj);
    REQUIRE(bom.ok());
    CHECK_NEAR(bomQuantity(*bom.value, "P20"), 10.0, 1e-9);
    CHECK_NEAR(bomQuantity(*bom.value, "P25"), 5.0, 1e-9);
    CHECK_NEAR(bomQuantity(*bom.value, "P32"), 2.0 * std::sqrt(104.0), 1e-9);

    // Reports: start / end Z of the pipes.
    const auto reports = createHydraulicReportGenerator();
    const GeneratedReport zr =
        reports->generateReport(HydraulicReportKind::ZoneDesignPipe, proj, rep);
    std::string zs;
    std::string ze;
    REQUIRE(reportPipeZ(zr, pJ1J2, zs, ze));
    CHECK_EQ(zs, std::string("0.00"));
    CHECK_EQ(ze, std::string("0.00"));
    REQUIRE(reportPipeZ(zr, pJuOut2, zs, ze));
    CHECK_EQ(zs, std::string("2.00"));
    CHECK_EQ(ze, std::string("0.00"));

    // Labeling: junction elevation and pipe 3D length.
    CHECK_EQ(evaluateEntityLabelTemplate("#ELEV;0.01#", proj, j1Id), std::string("0.00"));
    CHECK_EQ(evaluateEntityLabelTemplate("#ELEV;0.01#", proj, juId), std::string("2.00"));

    // Fitting selection strips non-permanent J2: merged J1 -> OUT pipe is 10 m in 3D.
    auto fsProj = proj;
    FittingSelectionOptions fo;
    const auto fs = createFittingSelectionEngine()->selectFittings(fsProj, fo);
    REQUIRE(fs.ok());
    CHECK_EQ(fs.value->collinearJunctionsStripped, 1);
    const PipeEntity* merged = nullptr;
    for (const auto& [id, ent] : fsProj.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            if ((p->startNodeId == j1Id && p->endNodeId == outId) ||
                (p->startNodeId == outId && p->endNodeId == j1Id)) {
                merged = p;
            }
        }
    }
    REQUIRE(merged != nullptr);
    REQUIRE(merged->hydraulicResult.has_value());
    CHECK_NEAR(merged->hydraulicResult->length3dM, 10.0, 1e-9);
}

TEST_CASE("Elevation resolver: a hand-entered elevation stays through terrain runs") {
    auto proj = makeCatalogProject();
    addPlaneTerrain(proj, 0.0, 1.0);  // z = x
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 60.0;
    ws.staticHeadM = 60.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);
    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VALVE";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);
    HydraulicJunctionEntity j;
    j.position = {10.0, 0.0};
    j.permanent = true;
    setUserJunctionElevation(j, 4.0);  // terrain says 10
    const EntityId jId = proj.addEntity(j);
    const EntityId outId = addDemandOutlet(proj, {15.0, 0.0});
    addFixedPipe(proj, wsId, cvId, "P50");
    const EntityId p1 = addFixedPipe(proj, cvId, jId, "P25");
    const EntityId p2 = addFixedPipe(proj, jId, outId, "P25");

    const auto res = createHydraulicDesignEngine()->runDesign(proj);
    REQUIRE(res.ok());
    // CV z = 5 (terrain), J z = 4 (user), OUT z = 15 (terrain).
    const auto* pr1 = findPipe(*res.value, p1);
    const auto* pr2 = findPipe(*res.value, p2);
    REQUIRE(pr1 != nullptr);
    REQUIRE(pr2 != nullptr);
    CHECK_NEAR(pr1->hydraulic.length3dM, std::sqrt(25.0 + 1.0), 1e-9);
    CHECK_NEAR(pr2->hydraulic.length3dM, std::sqrt(25.0 + 121.0), 1e-9);
    CHECK(junctionOf(proj, jId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, jId).elevationM, 4.0, 0.0);

    // BOM agrees with the engine.
    const auto bom = createBomCostingEngine()->generateBomReport(BomReportKind::Bom, proj);
    REQUIRE(bom.ok());
    CHECK_NEAR(bomQuantity(*bom.value, "P25"), std::sqrt(26.0) + std::sqrt(146.0), 1e-9);
}

// ---------------------------------------------------------------------------
// R2b: the remaining consumers (Tools -> interpolate, 3D length query, Object
// Info, CAD export) go through the same resolution rules.
// ---------------------------------------------------------------------------

TEST_CASE("Interpolate node elevations keeps user-set junctions, resets the stale cache") {
    auto proj = makeCatalogProject();
    HydraulicJunctionEntity stale;
    stale.position = {10.0, 0.0};
    stale.elevationM = 50.0;  // cache of a design on terrain that was deleted since
    const EntityId staleId = proj.addEntity(stale);
    HydraulicJunctionEntity user;
    user.position = {12.0, 0.0};
    setUserJunctionElevation(user, 7.25);
    const EntityId userId = proj.addEntity(user);
    HydraulicJunctionEntity flagOnly;  // flag without a value: not a user elevation
    flagOnly.position = {14.0, 0.0};
    flagOnly.elevationUserSet = true;
    const EntityId flagOnlyId = proj.addEntity(flagOnly);

    const auto terrain = createTerrainEngine();
    // Flat project.
    const auto flat = terrain->interpolateProjectNodeElevations(proj);
    CHECK(flat.isFlatProject);
    CHECK_EQ(flat.interpolatedCount, 2);
    CHECK_EQ(flat.userSetKeptCount, 1);
    REQUIRE(junctionOf(proj, staleId).elevationM.has_value());
    CHECK_NEAR(*junctionOf(proj, staleId).elevationM, 0.0, 0.0);
    CHECK(!junctionOf(proj, staleId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, flagOnlyId).elevationM, 0.0, 0.0);
    CHECK(!junctionOf(proj, flagOnlyId).elevationUserSet);
    CHECK(junctionOf(proj, userId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, userId).elevationM, 7.25, 0.0);

    // Terrain project (z = x): others sampled, user-set untouched.
    std::get<HydraulicJunctionEntity>(*proj.findEntityMutable(staleId)).elevationM = 50.0;
    addPlaneTerrain(proj, 0.0, 1.0);
    const auto onTerrain = terrain->interpolateProjectNodeElevations(proj);
    CHECK(!onTerrain.isFlatProject);
    CHECK_EQ(onTerrain.interpolatedCount, 2);
    CHECK_EQ(onTerrain.userSetKeptCount, 1);
    CHECK_NEAR(*junctionOf(proj, staleId).elevationM, 10.0, 1e-9);
    CHECK(!junctionOf(proj, staleId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, flagOnlyId).elevationM, 14.0, 1e-9);
    CHECK(junctionOf(proj, userId).elevationUserSet);
    CHECK_NEAR(*junctionOf(proj, userId).elevationM, 7.25, 0.0);
    // The tool agrees with the shared resolver.
    const NodeElevationResolver r(proj);
    CHECK_NEAR(r.resolve(staleId), *junctionOf(proj, staleId).elevationM, 0.0);
    CHECK_NEAR(r.resolve(userId), 7.25, 0.0);
}

TEST_CASE("computePipeLength3D resolves ends like the resolver, never the stale cache") {
    auto proj = makeCatalogProject();
    HydraulicJunctionEntity a;
    a.position = {0.0, 0.0};
    a.elevationM = 50.0;  // stale cache
    const EntityId aId = proj.addEntity(a);
    HydraulicJunctionEntity b;
    b.position = {3.0, 4.0};
    const EntityId bId = proj.addEntity(b);
    HydraulicJunctionEntity u;
    u.position = {3.0, 4.0};
    setUserJunctionElevation(u, 12.0);
    const EntityId uId = proj.addEntity(u);
    PipeEntity pab;
    pab.startNodeId = aId;
    pab.endNodeId = bId;
    const EntityId pabId = proj.addEntity(pab);
    PipeEntity pau;
    pau.startNodeId = aId;
    pau.endNodeId = uId;
    const EntityId pauId = proj.addEntity(pau);

    const auto terrain = createTerrainEngine();
    // Flat: stale 50 m is ignored -> 0 m; the user-set 12 m counts.
    const auto lab = terrain->computePipeLength3D(proj, pabId);
    REQUIRE(lab.ok());
    CHECK_NEAR(*lab.value, 5.0, 1e-9);
    const auto lau = terrain->computePipeLength3D(proj, pauId);
    REQUIRE(lau.ok());
    CHECK_NEAR(*lau.value, 13.0, 1e-9);

    // Terrain z = 10 + x: A samples 10 (not 50), B samples 13, U stays 12.
    addPlaneTerrain(proj, 10.0, 1.0);
    const auto tab = terrain->computePipeLength3D(proj, pabId);
    REQUIRE(tab.ok());
    CHECK_NEAR(*tab.value, std::sqrt(25.0 + 9.0), 1e-9);
    const auto tau = terrain->computePipeLength3D(proj, pauId);
    REQUIRE(tau.ok());
    CHECK_NEAR(*tau.value, std::sqrt(25.0 + 4.0), 1e-9);
}

TEST_CASE("Object Info reports the resolved node elevation and whether it is user-set") {
    auto proj = makeCatalogProject();
    HydraulicJunctionEntity stale;
    stale.position = {0.0, 0.0};
    stale.elevationM = 50.0;
    const EntityId staleId = proj.addEntity(stale);
    HydraulicJunctionEntity user;
    user.position = {3.0, 4.0};
    setUserJunctionElevation(user, 12.0);
    const EntityId userId = proj.addEntity(user);
    PipeEntity p;
    p.startNodeId = staleId;
    p.endNodeId = userId;
    const EntityId pId = proj.addEntity(p);

    const auto layout = createNetworkLayoutEngine();
    const auto si = layout->computeObjectInfo(proj, {staleId});
    REQUIRE(si.elevationM.has_value());
    CHECK_NEAR(*si.elevationM, 0.0, 0.0);
    CHECK(!si.elevationUserSet);
    const auto ui = layout->computeObjectInfo(proj, {userId});
    REQUIRE(ui.elevationM.has_value());
    CHECK_NEAR(*ui.elevationM, 12.0, 0.0);
    CHECK(ui.elevationUserSet);
    const auto pi = layout->computeObjectInfo(proj, {pId});
    CHECK_NEAR(pi.cumulativeLength3dM, 13.0, 1e-9);  // dz = 12 - 0, not 12 - 50

    // On terrain (z = x) any hydraulic node shows its sampled elevation.
    addPlaneTerrain(proj, 0.0, 1.0);
    const EntityId outId = addDemandOutlet(proj, {7.0, 1.0});
    const auto oi = layout->computeObjectInfo(proj, {outId});
    REQUIRE(oi.elevationM.has_value());
    CHECK_NEAR(*oi.elevationM, 7.0, 1e-9);
    CHECK(!oi.elevationUserSet);
}

namespace {

std::string readWholeFile(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

// Z (group 30) of the DXF POINT whose X (group 10) equals `x`.
std::optional<double> dxfPointZ(const std::string& dxf, double x) {
    std::istringstream in(dxf);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    for (std::size_t i = 0; i + 1 < lines.size(); ++i) {
        if (lines[i] != "0" || lines[i + 1] != "POINT") {
            continue;
        }
        std::optional<double> px;
        for (std::size_t k = i + 2; k + 1 < lines.size() && lines[k] != "0"; k += 2) {
            if (lines[k] == "10") {
                px = std::stod(lines[k + 1]);
            } else if (lines[k] == "30" && px.has_value() && std::abs(*px - x) < 1e-9) {
                return std::stod(lines[k + 1]);
            }
        }
    }
    return std::nullopt;
}

// Z column of the CSV row labelled `label`.
std::optional<double> csvRowZ(const std::string& csv, const std::string& label) {
    std::istringstream in(csv);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto lastComma = line.rfind(',');
        if (lastComma == std::string::npos || line.substr(lastComma + 1) != label) {
            continue;
        }
        const auto c1 = line.find(',');
        const auto c2 = line.find(',', c1 + 1);
        return std::stod(line.substr(c2 + 1, lastComma - c2 - 1));
    }
    return std::nullopt;
}

}  // namespace

TEST_CASE("CAD export writes the resolved junction Z, not the stale cache") {
    auto proj = makeCatalogProject();
    HydraulicJunctionEntity stale;
    stale.position = {10.0, 0.0};
    stale.elevationM = 50.0;
    const EntityId staleId = proj.addEntity(stale);
    HydraulicJunctionEntity user;
    user.position = {12.0, 0.0};
    setUserJunctionElevation(user, 7.25);
    const EntityId userId = proj.addEntity(user);

    const auto dir = std::filesystem::temp_directory_path() / "irrigation_r2b_export";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const auto cad = createCadImportExportEngine();

    auto exportBoth = [&](const std::string& tag) {
        VectorExportOptions dxfOpts;
        dxfOpts.format = VectorFileFormat::Dxf;
        const auto dxfPath = dir / ("r2b_" + tag + ".dxf");
        REQUIRE(cad->exportVectorFile(proj, dxfPath, dxfOpts).ok());
        VectorExportOptions csvOpts;
        csvOpts.format = VectorFileFormat::Csv;
        const auto csvPath = dir / ("r2b_" + tag + ".csv");
        REQUIRE(cad->exportVectorFile(proj, csvPath, csvOpts).ok());
        return std::make_pair(readWholeFile(dxfPath), readWholeFile(csvPath));
    };

    // Flat: stale junction -> 0, user-set -> 7.25.
    {
        const auto [dxf, csv] = exportBoth("flat");
        const auto zStale = dxfPointZ(dxf, 10.0);
        const auto zUser = dxfPointZ(dxf, 12.0);
        REQUIRE(zStale.has_value());
        REQUIRE(zUser.has_value());
        CHECK_NEAR(*zStale, 0.0, 1e-9);
        CHECK_NEAR(*zUser, 7.25, 1e-9);
        const auto cStale = csvRowZ(csv, "JCT_" + std::to_string(staleId));
        const auto cUser = csvRowZ(csv, "JCT_" + std::to_string(userId));
        REQUIRE(cStale.has_value());
        REQUIRE(cUser.has_value());
        CHECK_NEAR(*cStale, 0.0, 1e-9);
        CHECK_NEAR(*cUser, 7.25, 1e-9);
    }
    // Terrain z = x: stale junction -> 10 (TIN), user-set still 7.25.
    addPlaneTerrain(proj, 0.0, 1.0);
    {
        const auto [dxf, csv] = exportBoth("terrain");
        const auto zStale = dxfPointZ(dxf, 10.0);
        REQUIRE(zStale.has_value());
        CHECK_NEAR(*zStale, 10.0, 1e-6);
        const auto zUser = dxfPointZ(dxf, 12.0);
        REQUIRE(zUser.has_value());
        CHECK_NEAR(*zUser, 7.25, 1e-9);
        const auto cStale = csvRowZ(csv, "JCT_" + std::to_string(staleId));
        REQUIRE(cStale.has_value());
        CHECK_NEAR(*cStale, 10.0, 1e-6);
    }
    std::filesystem::remove_all(dir, ec);
}
