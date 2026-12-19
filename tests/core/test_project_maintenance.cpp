#include <filesystem>
#include <string>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project_maintenance.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

void setFileReadOnly(const std::filesystem::path& path, bool ro) {
    std::error_code ec;
    const auto writeBits = std::filesystem::perms::owner_write |
                           std::filesystem::perms::group_write |
                           std::filesystem::perms::others_write;
    std::filesystem::permissions(
        path,
        writeBits,
        ro ? std::filesystem::perm_options::remove : std::filesystem::perm_options::add,
        ec);
}

}  // namespace

TEST_CASE("repairProject restores missing built-in layers and logs diagnostics") {
    Project proj = Project::createNew();
    proj.layers.clear();  // Remove all 16 built-in layers

    auto engine = createProjectMaintenanceEngine();
    const auto res = engine->repairProject(proj);
    CHECK(res.ok());
    CHECK(res.value->layersRestored == 16);
    CHECK(proj.layers.size() == 16);
    CHECK(proj.lastDesignDiagnostics.size() >= 16);
}

TEST_CASE("repairProject heals broken links, drifted endpoints, zero-len, duplicate pipes, and orphans") {
    Project proj = Project::createNew();

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "WS1";
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {10.0, 0.0};
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);

    // Drifted junction near Outlet (0.02m away < 0.05m tolerance)
    OutletEntity out;
    out.position = {20.0, 0.0};
    const EntityId outId = proj.addEntity(out);

    HydraulicJunctionEntity driftedJct;
    driftedJct.position = {20.02, 0.0};
    const EntityId driftedJctId = proj.addEntity(driftedJct);

    // Mainline pipe + duplicate parallel pipe (reversed endpoints)
    PipeEntity pMain1;
    pMain1.startNodeId = wsId;
    pMain1.endNodeId = cvId;
    const EntityId pMain1Id = proj.addEntity(pMain1);

    PipeEntity pMainDup;
    pMainDup.startNodeId = cvId;
    pMainDup.endNodeId = wsId;
    const EntityId pMainDupId = proj.addEntity(pMainDup);

    // Zone pipe ending on drifted junction -> should re-target to outId
    PipeEntity pZone;
    pZone.startNodeId = cvId;
    pZone.endNodeId = driftedJctId;
    const EntityId pZoneId = proj.addEntity(pZone);

    // Broken link pipe
    PipeEntity pBroken;
    pBroken.startNodeId = cvId;
    pBroken.endNodeId = 9999;
    const EntityId pBrokenId = proj.addEntity(pBroken);

    // Zero-length pipe
    PipeEntity pZero;
    pZero.startNodeId = cvId;
    pZero.endNodeId = cvId;
    const EntityId pZeroId = proj.addEntity(pZero);

    // Orphan non-permanent hydraulic & electrical junctions
    HydraulicJunctionEntity orphanHj;
    orphanHj.position = {50.0, 50.0};
    orphanHj.permanent = false;
    const EntityId orphanHjId = proj.addEntity(orphanHj);

    HydraulicJunctionEntity permHj;
    permHj.position = {60.0, 60.0};
    permHj.permanent = true;
    const EntityId permHjId = proj.addEntity(permHj);

    ElectricalJunctionEntity orphanEj;
    orphanEj.position = {70.0, 70.0};
    orphanEj.permanent = false;
    const EntityId orphanEjId = proj.addEntity(orphanEj);

    // Broken wire
    WireEntity brokenWire;
    brokenWire.startNodeId = orphanEjId;
    brokenWire.endNodeId = 8888;
    const EntityId brokenWireId = proj.addEntity(brokenWire);

    auto engine = createProjectMaintenanceEngine();
    RepairOptions opts;
    opts.endpointDriftToleranceM = 0.05;
    const auto res = engine->repairProject(proj, opts);
    CHECK(res.ok());

    CHECK(res.value->brokenLinksHealed == 2);
    CHECK(res.value->driftedEndpointsHealed == 1);
    CHECK(res.value->zeroLengthPipesRemoved == 1);
    CHECK(res.value->duplicatePipesRemoved == 1);
    CHECK(res.value->orphanJunctionsRemoved == 2);
    CHECK(res.value->pipeRolesReclassified >= 1);

    CHECK(proj.findEntity(pBrokenId) == nullptr);
    CHECK(proj.findEntity(brokenWireId) == nullptr);
    CHECK(proj.findEntity(pZeroId) == nullptr);
    CHECK(proj.findEntity(pMainDupId) == nullptr);
    CHECK(proj.findEntity(pMain1Id) != nullptr);
    CHECK(proj.findEntity(driftedJctId) == nullptr);
    CHECK(proj.findEntity(outId) != nullptr);
    CHECK(proj.findEntity(orphanHjId) == nullptr);
    CHECK(proj.findEntity(orphanEjId) == nullptr);
    CHECK(proj.findEntity(permHjId) != nullptr);

    const auto* zonePipe = std::get_if<PipeEntity>(proj.findEntity(pZoneId));
    CHECK(zonePipe != nullptr);
    CHECK(zonePipe->endNodeId == outId);
    CHECK(zonePipe->networkRole == PipeNetworkRole::Zone);

    const auto* mainPipe = std::get_if<PipeEntity>(proj.findEntity(pMain1Id));
    CHECK(mainPipe != nullptr);
    CHECK(mainPipe->networkRole == PipeNetworkRole::Mainline);
}

TEST_CASE("repairProjectFile repairs unopened file and rejects read-only file") {
    const auto dir = std::filesystem::temp_directory_path() / "irr_repair_file_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const auto filePath = dir / "broken.irrproj";

    Project proj = Project::createNew();
    HydraulicJunctionEntity orphan;
    orphan.position = {1.0, 2.0};
    proj.addEntity(orphan);

    auto repo = createProjectRepository();
    CHECK(repo->saveToFile(proj, filePath).ok());

    auto engine = createProjectMaintenanceEngine();

    // Read-only guard
    setFileReadOnly(filePath, true);
    const auto roRes = engine->repairProjectFile(filePath);
    CHECK(!roRes.ok());
    CHECK(roRes.error == ErrorCode::ReadOnlyFile);
    setFileReadOnly(filePath, false);

    // Repair unopened file
    const auto repRes = engine->repairProjectFile(filePath);
    CHECK(repRes.ok());
    CHECK(repRes.value->orphanJunctionsRemoved == 1);

    const auto reloaded = repo->loadFromFile(filePath);
    CHECK(reloaded.ok());
    CHECK(reloaded.value->entities.empty());

    std::filesystem::remove_all(dir, ec);
}

TEST_CASE("compressProject compacts UIDs to 1..N and remaps pipes, wires, AUTO_LABEL TARGET=, and diagnostics") {
    Project proj = Project::createNew();
    proj.nextEntityUid = 100;

    WaterSupplyEntity ws;
    ws.base.uid = 10;
    ws.position = {0.0, 0.0};
    proj.entities[10] = ws;

    OutletEntity out;
    out.base.uid = 50;
    out.position = {5.0, 0.0};
    proj.entities[50] = out;

    PipeEntity pipe;
    pipe.base.uid = 200;
    pipe.startNodeId = 10;
    pipe.endNodeId = 50;
    proj.entities[200] = pipe;

    ControllerEntity ctrl;
    ctrl.base.uid = 300;
    proj.entities[300] = ctrl;

    LightEntity light;
    light.base.uid = 350;
    proj.entities[350] = light;

    WireEntity wire;
    wire.base.uid = 400;
    wire.startNodeId = 300;
    wire.endNodeId = 350;
    proj.entities[400] = wire;

    GeometricPrimitiveEntity label;
    label.base.uid = 500;
    label.kind = GeometricPrimitiveKind::Text;
    label.styleName = "AUTO_LABEL";
    label.base.userAttributes = "AUTO_LABEL;TARGET=200,50;ORIG=2.500000,0.000000";
    proj.entities[500] = label;

    Diagnostic diag;
    diag.entityId = 200;
    diag.message = "Sample diagnostic";
    proj.lastDesignDiagnostics.push_back(diag);

    auto engine = createProjectMaintenanceEngine();
    const auto res = engine->compressProject(proj);
    CHECK(res.ok());
    CHECK(res.value->entitiesCompacted == 7);
    CHECK(res.value->previousNextUid == 100);
    CHECK(res.value->newNextUid == 8);
    CHECK(proj.nextEntityUid == 8);

    // Expected mapping: 10->1, 50->2, 200->3, 300->4, 350->5, 400->6, 500->7
    CHECK(res.value->uidMap.at(10) == 1);
    CHECK(res.value->uidMap.at(50) == 2);
    CHECK(res.value->uidMap.at(200) == 3);
    CHECK(res.value->uidMap.at(300) == 4);
    CHECK(res.value->uidMap.at(350) == 5);
    CHECK(res.value->uidMap.at(400) == 6);
    CHECK(res.value->uidMap.at(500) == 7);

    const auto* cPipe = std::get_if<PipeEntity>(proj.findEntity(3));
    CHECK(cPipe != nullptr);
    CHECK(cPipe->base.uid == 3);
    CHECK(cPipe->startNodeId == 1);
    CHECK(cPipe->endNodeId == 2);

    const auto* cWire = std::get_if<WireEntity>(proj.findEntity(6));
    CHECK(cWire != nullptr);
    CHECK(cWire->startNodeId == 4);
    CHECK(cWire->endNodeId == 5);

    const auto* cLabel = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(7));
    CHECK(cLabel != nullptr);
    CHECK(cLabel->base.userAttributes == "AUTO_LABEL;TARGET=3,2;ORIG=2.500000,0.000000");

    CHECK(proj.lastDesignDiagnostics.front().entityId.value() == 3);
}

TEST_CASE("repairProject preserves non-permanent HydraulicJunction feeding a TapeEntity (FH-P1-01)") {
    Project proj = Project::createNew();

    // Non-permanent hydraulic junction referenced ONLY by a TapeEntity
    HydraulicJunctionEntity tapeFeedJct;
    tapeFeedJct.position = {10.0, 5.0};
    tapeFeedJct.permanent = false;
    const EntityId tapeFeedJctId = proj.addEntity(tapeFeedJct);

    TapeEntity tape;
    tape.startNodeId = tapeFeedJctId;
    tape.vertices = {{10.0, 5.0}, {30.0, 5.0}};
    tape.catalogTapeId = "TAPE-16";
    const EntityId tapeId = proj.addEntity(tape);

    // Genuinely orphaned non-permanent hydraulic junction
    HydraulicJunctionEntity orphanJct;
    orphanJct.position = {50.0, 50.0};
    orphanJct.permanent = false;
    const EntityId orphanJctId = proj.addEntity(orphanJct);

    auto engine = createProjectMaintenanceEngine();
    RepairOptions opts;
    opts.removeOrphanJunctions = true;
    const auto res = engine->repairProject(proj, opts);
    REQUIRE(res.ok());

    CHECK(res.value->orphanJunctionsRemoved == 1);
    CHECK(proj.findEntity(tapeFeedJctId) != nullptr);
    CHECK(proj.findEntity(tapeId) != nullptr);
    CHECK(proj.findEntity(orphanJctId) == nullptr);
}

TEST_CASE("repairProject and compressProject emit 12.5 km info and 66 km warning span diagnostics (§10 #1, §14 #2)") {
    auto engine = createProjectMaintenanceEngine();

    // 15 km span -> REPAIR-SPAN-12KM info
    Project p15 = Project::createNew();
    HydraulicJunctionEntity a1; a1.position = {0.0, 0.0}; a1.permanent = true;
    HydraulicJunctionEntity b1; b1.position = {15000.0, 0.0}; b1.permanent = true;
    p15.addEntity(a1);
    p15.addEntity(b1);
    const auto r15 = engine->repairProject(p15);
    REQUIRE(r15.ok());
    bool saw12k = false;
    for (const auto& d : r15.value->diagnostics) {
        if (d.ruleId == "REPAIR-SPAN-12KM" && d.severity == DiagnosticSeverity::Info) {
            saw12k = true;
        }
    }
    CHECK(saw12k);

    // 70 km span -> REPAIR-SPAN-66KM warning in both repairProject and compressProject
    Project p70 = Project::createNew();
    HydraulicJunctionEntity a2; a2.position = {0.0, 0.0}; a2.permanent = true;
    HydraulicJunctionEntity b2; b2.position = {70000.0, 0.0}; b2.permanent = true;
    p70.addEntity(a2);
    p70.addEntity(b2);
    const auto r70 = engine->repairProject(p70);
    REQUIRE(r70.ok());
    bool saw66kRepair = false;
    for (const auto& d : r70.value->diagnostics) {
        if (d.ruleId == "REPAIR-SPAN-66KM" && d.severity == DiagnosticSeverity::Warning) {
            saw66kRepair = true;
        }
    }
    CHECK(saw66kRepair);

    const auto c70 = engine->compressProject(p70);
    REQUIRE(c70.ok());
    bool saw66kCompress = false;
    for (const auto& d : c70.diagnostics) {
        if (d.ruleId == "REPAIR-SPAN-66KM" && d.severity == DiagnosticSeverity::Warning) {
            saw66kCompress = true;
        }
    }
    CHECK(saw66kCompress);
}

// ======================= WP3 regression tests =======================

namespace {

EntityId addLabel(Project& p, const std::string& targets) {
    GeometricPrimitiveEntity lbl;
    lbl.kind = GeometricPrimitiveKind::Text;
    lbl.styleName = "AUTO_LABEL";
    lbl.text = "L";
    lbl.points = {{0.0, 0.0}};
    lbl.base.userAttributes = "AUTO_LABEL;TARGET=" + targets + ";ORIG=0.000000,0.000000";
    return p.addEntity(lbl);
}

std::string attrsOf(const Project& p, EntityId id) {
    const auto* e = p.findEntity(id);
    REQUIRE(e != nullptr);
    return std::get<GeometricPrimitiveEntity>(*e).base.userAttributes;
}

}  // namespace

TEST_CASE("WP3: compressProject drops stale label targets, deletes orphan labels and clears dangling refs") {
    Project proj = Project::createNew();
    WaterSupplyEntity ws;
    ws.position = {0, 0};
    const EntityId wsId = proj.addEntity(ws);           // 1
    HydraulicJunctionEntity j;
    j.position = {5, 0};
    const EntityId jId = proj.addEntity(j);             // 2
    PipeEntity pipe;
    pipe.startNodeId = wsId;
    pipe.endNodeId = jId;
    const EntityId pipeId = proj.addEntity(pipe);       // 3
    const EntityId orphanLabel = addLabel(proj, std::to_string(pipeId));       // 4
    const EntityId mixedLabel = addLabel(proj, std::to_string(pipeId) + "," + std::to_string(jId));  // 5
    PipeEntity dangling;
    dangling.startNodeId = jId;
    dangling.endNodeId = 99;                            // never existed
    const EntityId danglingId = proj.addEntity(dangling);  // 6

    Diagnostic dg;
    dg.entityId = pipeId;                               // will be deleted
    Diagnostic dg2;
    dg2.entityId = danglingId;
    proj.lastDesignDiagnostics = {dg, dg2};

    proj.entities.erase(pipeId);                        // gap -> label 4 now targets nothing

    auto engine = createProjectMaintenanceEngine();
    const auto res = engine->compressProject(proj);
    REQUIRE(res.ok());

    // orphan label (only target deleted) is gone; the other entities are renumbered 1..4
    CHECK(proj.entities.size() == 4u);
    CHECK(res.value->uidMap.count(orphanLabel) == 0u);
    const EntityId newMixed = res.value->uidMap.at(mixedLabel);
    const EntityId newJ = res.value->uidMap.at(jId);
    CHECK(attrsOf(proj, newMixed) ==
          "AUTO_LABEL;TARGET=" + std::to_string(newJ) + ";ORIG=0.000000,0.000000");

    const auto* dp = std::get_if<PipeEntity>(proj.findEntity(res.value->uidMap.at(danglingId)));
    REQUIRE(dp != nullptr);
    CHECK_EQ(dp->startNodeId, newJ);
    CHECK_EQ(dp->endNodeId, kInvalidEntityId);  // must not alias another entity

    REQUIRE(proj.lastDesignDiagnostics.size() == 2u);
    CHECK(!proj.lastDesignDiagnostics[0].entityId.has_value());
    CHECK(proj.lastDesignDiagnostics[1].entityId.has_value());
    CHECK_EQ(*proj.lastDesignDiagnostics[1].entityId, res.value->uidMap.at(danglingId));
    CHECK_EQ(proj.nextEntityUid, EntityId{5});
}

TEST_CASE("WP3: repair endpoint-drift merge remaps tape start nodes and label targets") {
    Project proj = Project::createNew();
    OutletEntity out;
    out.position = {20.0, 0.0};
    const EntityId outId = proj.addEntity(out);
    HydraulicJunctionEntity drifted;
    drifted.position = {20.02, 0.0};
    const EntityId driftedId = proj.addEntity(drifted);
    TapeEntity tape;
    tape.startNodeId = driftedId;
    tape.vertices = {{20.02, 0.0}, {30.0, 0.0}};
    const EntityId tapeId = proj.addEntity(tape);
    const EntityId lbl = addLabel(proj, std::to_string(driftedId));

    auto engine = createProjectMaintenanceEngine();
    const auto res = engine->repairProject(proj);
    REQUIRE(res.ok());
    CHECK(res.value->driftedEndpointsHealed == 1);
    CHECK(proj.findEntity(driftedId) == nullptr);
    const auto* t = std::get_if<TapeEntity>(proj.findEntity(tapeId));
    REQUIRE(t != nullptr);
    CHECK_EQ(t->startNodeId, outId);
    CHECK(attrsOf(proj, lbl) ==
          "AUTO_LABEL;TARGET=" + std::to_string(outId) + ";ORIG=0.000000,0.000000");
}

TEST_CASE("WP3: repair removes orphan labels and prunes dangling label targets (§14.1 step 8)") {
    Project proj = Project::createNew();
    WaterSupplyEntity ws;
    ws.position = {0, 0};
    const EntityId wsId = proj.addEntity(ws);
    const EntityId orphan = addLabel(proj, "77");
    const EntityId partial = addLabel(proj, "77," + std::to_string(wsId));
    const EntityId healthy = addLabel(proj, std::to_string(wsId));

    auto engine = createProjectMaintenanceEngine();
    const auto res = engine->repairProject(proj);
    REQUIRE(res.ok());
    CHECK(res.value->orphanLabelsRemoved == 1);
    CHECK(proj.findEntity(orphan) == nullptr);
    CHECK(attrsOf(proj, partial) ==
          "AUTO_LABEL;TARGET=" + std::to_string(wsId) + ";ORIG=0.000000,0.000000");
    CHECK(attrsOf(proj, healthy) ==
          "AUTO_LABEL;TARGET=" + std::to_string(wsId) + ";ORIG=0.000000,0.000000");
}
