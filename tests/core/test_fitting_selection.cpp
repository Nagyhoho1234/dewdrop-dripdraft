#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

[[nodiscard]] Project makeBaseProject() {
    Project proj = Project::createNew(UnitPreset::Metric);
    auto mgr = createCatalogManager();
    proj.catalog = mgr->createReferenceTestCatalog();
    return proj;
}

[[nodiscard]] EntityId addJunction(Project& proj, double x, double y, bool permanent = false) {
    HydraulicJunctionEntity j;
    j.position = {x, y};
    j.permanent = permanent;
    return proj.addEntity(std::move(j));
}

EntityId addPipe(Project& proj,
                 EntityId a,
                 EntityId b,
                 const CatalogItemId& pipeId,
                 bool computerSized = false,
                 PipeNetworkRole role = PipeNetworkRole::Zone) {
    PipeEntity p;
    p.startNodeId = a;
    p.endNodeId = b;
    p.catalogPipeId = pipeId;
    p.computerSized = computerSized;
    p.networkRole = role;
    return proj.addEntity(std::move(p));
}

[[nodiscard]] const JunctionFittingAssignment* findAssignment(
    const FittingSelectionReport& rep,
    EntityId nodeId) {
    for (const auto& a : rep.assignments) {
        if (a.nodeId == nodeId) {
            return &a;
        }
    }
    return nullptr;
}

[[nodiscard]] int countFitting(const std::vector<SelectedFittingRecord>& list,
                               const CatalogItemId& id) {
    int total = 0;
    for (const auto& r : list) {
        if (r.itemId == id) {
            total += r.quantity;
        }
    }
    return total;
}

[[nodiscard]] bool hasRuleDiagnostic(const FittingSelectionReport& rep,
                                     const std::string& ruleId) {
    for (const auto& d : rep.diagnostics) {
        if (d.ruleId == ruleId) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Enriched Reference Test Catalog remains valid with Female LDP match gender") {
    auto mgr = createCatalogManager();
    auto validator = createProjectValidator();
    auto cat = mgr->createReferenceTestCatalog();

    auto rep = validator->validateCatalog(cat);
    CHECK(rep.isValid());

    bool foundLdp = false;
    for (const auto& m : cat.pipeFittingMatches) {
        if (m.pipeType == "LDP") {
            foundLdp = true;
            CHECK(m.gender == ConnectionGender::Female);
        }
    }
    CHECK(foundLdp);
}

TEST_CASE("FittingSelection REQ-VAL-010 blocks unsized computer-sized pipes") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0);
    const EntityId j2 = addJunction(proj, 5.0, 0.0);
    addPipe(proj, j1, j2, "", /*computerSized=*/true);

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    CHECK(!res.ok());
    CHECK_EQ(res.error, ErrorCode::ValidationFailed);
    CHECK(res.message.find("Design") != std::string::npos);
}

TEST_CASE("FittingSelection strips non-permanent collinear junctions and preserves permanent") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jMidAuto = addJunction(proj, 5.0, 0.0, false);
    const EntityId jMidPerm = addJunction(proj, 10.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 15.0, 0.0, true);
    addPipe(proj, j1, jMidAuto, "PIPE-PVC-Z-20");
    addPipe(proj, jMidAuto, jMidPerm, "PIPE-PVC-Z-20");
    addPipe(proj, jMidPerm, j2, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->collinearJunctionsStripped, 1);
    CHECK(proj.findEntity(jMidAuto) == nullptr);
    CHECK(proj.findEntity(jMidPerm) != nullptr);
    CHECK(findAssignment(*res.value, jMidAuto) == nullptr);
    CHECK(findAssignment(*res.value, jMidPerm) != nullptr);
}

TEST_CASE("FittingSelection 1-pipe free end selects compatible End Cap") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 5.0, 0.0, true);
    addPipe(proj, j1, j2, "PIPE-LDP-L-15");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->junctionsUnsolved, 0);

    const auto* a1 = findAssignment(*res.value, j1);
    REQUIRE(a1 != nullptr);
    CHECK(a1->solved);
    CHECK_EQ(countFitting(a1->fittings, "CAP-LDP-15"), 1);
}

TEST_CASE("FittingSelection 2-port straight coupler and reducer chain") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jMid = addJunction(proj, 4.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 8.0, 0.0, true);
    addPipe(proj, j1, jMid, "PIPE-PVC-Z-20");
    addPipe(proj, jMid, j2, "PIPE-PVC-Z-15");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());

    const auto* aMid = findAssignment(*res.value, jMid);
    REQUIRE(aMid != nullptr);
    CHECK(aMid->solved);
    CHECK_NEAR(*aMid->bendAngleDeg, 0.0, 1e-6);
    CHECK_EQ(countFitting(aMid->fittings, "RED-PVC-20-15"), 1);

    // Verify 3-fitting coupler chain when no single reducer exists.
    Project proj3 = makeBaseProject();
    proj3.catalog.couplers.clear();
    auto addCpl = [&](const char* id, ConnectionPort a, ConnectionPort b, double cost) {
        CouplerCatalogItem c;
        c.base.id = id;
        c.base.description = id;
        c.base.supplierCode = "REF1";
        c.base.usageCode = "Y";
        c.base.wholesaleCost = cost;
        c.majorPort = std::move(a);
        c.minorPort = std::move(b);
        proj3.catalog.couplers.push_back(std::move(c));
    };
    addCpl("CH-1", {"PVC", ConnectionGender::Female, "S", 25.0},
           {"TMP", ConnectionGender::Male, "T", 25.0}, 1.0);
    addCpl("CH-2", {"TMP", ConnectionGender::Female, "T", 25.0},
           {"TMP", ConnectionGender::Male, "T", 15.0}, 1.0);
    addCpl("CH-3", {"TMP", ConnectionGender::Female, "T", 15.0},
           {"PVC", ConnectionGender::Female, "S", 15.0}, 1.0);

    const EntityId c1 = addJunction(proj3, 0.0, 0.0, true);
    const EntityId cMid = addJunction(proj3, 3.0, 0.0, true);
    const EntityId c2 = addJunction(proj3, 6.0, 0.0, true);
    addPipe(proj3, c1, cMid, "PIPE-PVC-Z-25");
    addPipe(proj3, cMid, c2, "PIPE-PVC-Z-15");

    auto res3 = engine->selectFittings(proj3);
    REQUIRE(res3.ok());
    const auto* aChain = findAssignment(*res3.value, cMid);
    REQUIRE(aChain != nullptr);
    CHECK(aChain->solved);
    CHECK_EQ(countFitting(aChain->fittings, "CH-1"), 1);
    CHECK_EQ(countFitting(aChain->fittings, "CH-2"), 1);
    CHECK_EQ(countFitting(aChain->fittings, "CH-3"), 1);
}

TEST_CASE("FittingSelection 2-port 90 deg bend selects single elbow or 2x45 equal-dia fallback") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jCorner = addJunction(proj, 5.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 5.0, 5.0, true);
    addPipe(proj, j1, jCorner, "PIPE-PVC-Z-20");
    addPipe(proj, jCorner, j2, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());

    const auto* aCorner = findAssignment(*res.value, jCorner);
    REQUIRE(aCorner != nullptr);
    CHECK(aCorner->solved);
    CHECK_NEAR(*aCorner->bendAngleDeg, 90.0, 1e-6);
    CHECK_EQ(countFitting(aCorner->fittings, "ELB-PVC-20"), 1);

    // Remove 90 deg elbows and provide only 45 deg equal-diameter elbows -> 2x45 deg!
    proj.catalog.elbows.clear();
    ElbowCatalogItem e45;
    e45.base.id = "ELB-PVC-20-45";
    e45.base.description = "20 mm PVC 45 Elbow";
    e45.base.supplierCode = "REF1";
    e45.base.usageCode = "Y";
    e45.base.wholesaleCost = 0.50;
    e45.majorPort = {"PVC", ConnectionGender::Female, "S", 20.0};
    e45.minorPort = {"PVC", ConnectionGender::Female, "S", 20.0};
    e45.bendAngleDeg = 45.0;
    proj.catalog.elbows.push_back(e45);

    auto res45 = engine->selectFittings(proj);
    REQUIRE(res45.ok());
    const auto* aCorner45 = findAssignment(*res45.value, jCorner);
    REQUIRE(aCorner45 != nullptr);
    CHECK(aCorner45->solved);
    CHECK_EQ(countFitting(aCorner45->fittings, "ELB-PVC-20-45"), 2);
}

TEST_CASE("FittingSelection 3-pipe LTO-over-Tee precedence and inline outlet with riser") {
    Project proj = makeBaseProject();
    // Run: 20 mm PVC from (0,0) through inline outlet (5,0) to (10,0) with riser OC-SWING-15.
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 10.0, 0.0, true);
    OutletEntity out;
    out.position = {5.0, 0.0};
    out.catalogOutletId = "OUT-GARDEN-SPRAY";
    out.riserId = "OC-SWING-15";
    const EntityId outId = proj.addEntity(std::move(out));
    addPipe(proj, j1, outId, "PIPE-PVC-Z-20");
    addPipe(proj, outId, j2, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());

    const auto* aOut = findAssignment(*res.value, outId);
    REQUIRE(aOut != nullptr);
    CHECK(aOut->solved);
    // Must prefer LTO-PVC-15 over TEE-PVC-20 even though Tee is cheaper (0.85 < 1.15)!
    CHECK_EQ(countFitting(aOut->fittings, "LTO-PVC-15"), 1);
    CHECK_EQ(countFitting(aOut->fittings, "TEE-PVC-20"), 0);
    // Riser itself must NOT be duplicated in selectedFittings.
    CHECK_EQ(countFitting(aOut->fittings, "OC-SWING-15"), 0);

    // Without LTOs, falls back to Tee.
    proj.catalog.lateralTakeOffs.clear();
    auto resTee = engine->selectFittings(proj);
    REQUIRE(resTee.ok());
    const auto* aOutTee = findAssignment(*resTee.value, outId);
    REQUIRE(aOutTee != nullptr);
    CHECK(aOutTee->solved);
    CHECK_EQ(countFitting(aOutTee->fittings, "TEE-PVC-20"), 1);
}

TEST_CASE("FittingSelection 4-pipe DEC-17 reducing Cross vs Two-Tees fallback") {
    // Orthogonal 4-pipe cross: primary axis (X) 25 mm, perpendicular axis (Y) 20 mm.
    Project proj = makeBaseProject();
    const EntityId center = addJunction(proj, 0.0, 0.0, true);
    const EntityId e = addJunction(proj, 5.0, 0.0, true);
    const EntityId n = addJunction(proj, 0.0, 5.0, true);
    const EntityId w = addJunction(proj, -5.0, 0.0, true);
    const EntityId s = addJunction(proj, 0.0, -5.0, true);
    addPipe(proj, center, e, "PIPE-PVC-Z-25");
    addPipe(proj, center, w, "PIPE-PVC-Z-25");
    addPipe(proj, center, n, "PIPE-PVC-Z-20");
    addPipe(proj, center, s, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    const auto* aCenter = findAssignment(*res.value, center);
    REQUIRE(aCenter != nullptr);
    CHECK(aCenter->solved);
    CHECK_EQ(countFitting(aCenter->fittings, "CRS-PVC-25-20"), 1);

    // Remove crosses -> must fall back to Two Tees with inter-tee nipple.
    proj.catalog.crosses.clear();
    auto resTwoTees = engine->selectFittings(proj);
    REQUIRE(resTwoTees.ok());
    const auto* aFallback = findAssignment(*resTwoTees.value, center);
    REQUIRE(aFallback != nullptr);
    CHECK(aFallback->solved);
    CHECK(countFitting(aFallback->fittings, "TEE-PVC-25-20") +
              countFitting(aFallback->fittings, "TEE-PVC-20") +
              countFitting(aFallback->fittings, "TEE-PVC-25") >=
          2);

    // Non-orthogonal skewed 4-pipe (45/135/45/135) must NOT pick Cross even when Cross exists.
    Project projSkew = makeBaseProject();
    const EntityId sc = addJunction(projSkew, 0.0, 0.0, true);
    const EntityId s0 = addJunction(projSkew, 5.0, 0.0, true);
    const EntityId s1 = addJunction(projSkew, 5.0, 5.0, true);   // 45 deg
    const EntityId s2 = addJunction(projSkew, -5.0, 0.0, true);  // 180 deg
    const EntityId s3 = addJunction(projSkew, -5.0, -5.0, true); // 225 deg
    addPipe(projSkew, sc, s0, "PIPE-PVC-Z-20");
    addPipe(projSkew, sc, s1, "PIPE-PVC-Z-20");
    addPipe(projSkew, sc, s2, "PIPE-PVC-Z-20");
    addPipe(projSkew, sc, s3, "PIPE-PVC-Z-20");

    auto resSkew = engine->selectFittings(projSkew);
    REQUIRE(resSkew.ok());
    const auto* aSkew = findAssignment(*resSkew.value, sc);
    REQUIRE(aSkew != nullptr);
    CHECK(aSkew->solved);
    CHECK_EQ(countFitting(aSkew->fittings, "CRS-PVC-25-20"), 0);
    CHECK_EQ(countFitting(aSkew->fittings, "TEE-PVC-20"), 2);
}

TEST_CASE("FittingSelection NONE port suppression requires no fittings") {
    Project proj = makeBaseProject();
    OutletCatalogItem noneOut;
    noneOut.base.id = "OUT-NONE";
    noneOut.base.description = "No-Fitting Outlet";
    noneOut.base.supplierCode = "REF1";
    noneOut.base.usageCode = "Y";
    noneOut.inlet = {"NONE", ConnectionGender::None, "", 0.0};
    noneOut.arcType = OutletArcType::DemandPoint;
    noneOut.defaultPressureM = 20.0;
    noneOut.defaultFlowLh = 100.0;
    proj.catalog.outlets.push_back(noneOut);

    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    OutletEntity out;
    out.position = {4.0, 0.0};
    out.catalogOutletId = "OUT-NONE";
    const EntityId outId = proj.addEntity(std::move(out));
    addPipe(proj, j1, outId, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    const auto* aOut = findAssignment(*res.value, outId);
    REQUIRE(aOut != nullptr);
    CHECK(aOut->solved);
    CHECK(aOut->fittings.empty());
}

TEST_CASE("FittingSelection cheapest combination and Assembly tie preference") {
    Project proj = makeBaseProject();
    proj.catalog.couplers.clear();

    auto addCpl = [&](const char* id, double cost, bool isAsm) {
        CouplerCatalogItem c;
        c.base.id = id;
        c.base.description = id;
        c.base.supplierCode = "REF1";
        c.base.usageCode = "Y";
        c.base.wholesaleCost = cost;
        c.base.isAssembly = isAsm;
        c.majorPort = {"PVC", ConnectionGender::Female, "S", 20.0};
        c.minorPort = {"PVC", ConnectionGender::Female, "S", 15.0};
        proj.catalog.couplers.push_back(std::move(c));
    };

    // Expensive single vs cheaper assembly tie
    addCpl("CPL-EXP", 2.00, false);
    addCpl("CPL-PLAIN", 1.00, false);
    addCpl("CPL-ASM", 1.00, true);

    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jMid = addJunction(proj, 3.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 6.0, 0.0, true);
    addPipe(proj, j1, jMid, "PIPE-PVC-Z-20");
    addPipe(proj, jMid, j2, "PIPE-PVC-Z-15");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    const auto* aMid = findAssignment(*res.value, jMid);
    REQUIRE(aMid != nullptr);
    CHECK(aMid->solved);
    CHECK_EQ(countFitting(aMid->fittings, "CPL-ASM"), 1);
    CHECK_NEAR(aMid->totalUnitCost, 1.00, 1e-9);
}

TEST_CASE("FittingSelection unsolved junction records (X,Y) and REQ-LIM-001 40-candidate cap") {
    Project proj = makeBaseProject();
    proj.catalog.couplers.clear();
    // Add 45 enabled couplers to trigger REQ-LIM-001 warning.
    for (int i = 0; i < 45; ++i) {
        CouplerCatalogItem c;
        c.base.id = "CPL-LIM-" + std::to_string(i);
        c.base.description = c.base.id;
        c.base.supplierCode = "REF1";
        c.base.usageCode = "Y";
        c.base.wholesaleCost = 1.0 + i * 0.1;
        c.majorPort = {"PVC", ConnectionGender::Female, "S", 50.0};
        c.minorPort = {"PVC", ConnectionGender::Female, "S", 50.0};
        proj.catalog.couplers.push_back(std::move(c));
    }

    const EntityId j1 = addJunction(proj, 12.5, 34.25, true);
    const EntityId j2 = addJunction(proj, 18.0, 34.25, true);
    addPipe(proj, j1, j2, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    CHECK(hasRuleDiagnostic(*res.value, "REQ-LIM-001"));
    CHECK(res.value->junctionsUnsolved == 2);
    REQUIRE(res.value->errors.size() == 2);
    CHECK_EQ(res.value->errors[0].nodeId, j1);
    CHECK_NEAR(res.value->errors[0].position.x, 12.5, 1e-9);
    CHECK_NEAR(res.value->errors[0].position.y, 34.25, 1e-9);
    CHECK(!res.value->errors[0].reason.empty());
}

TEST_CASE("FittingSelection manual setEntityFittings, re-run overwrite, and batch overrides") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jBend = addJunction(proj, 5.0, 0.0, true);
    const EntityId j2 = addJunction(proj, 5.0, 5.0, true);
    addPipe(proj, j1, jBend, "PIPE-PVC-Z-20");
    addPipe(proj, jBend, j2, "PIPE-PVC-Z-20");

    auto engine = createFittingSelectionEngine();
    auto res1 = engine->selectFittings(proj);
    REQUIRE(res1.ok());

    // Manual override validation & set
    CHECK(engine->setEntityFittings(proj, 999999, {{"CPL-PVC-20", 1}}).error ==
          ErrorCode::NotFound);
    CHECK(engine->setEntityFittings(proj, jBend, {{"CPL-PVC-20", 0}}).error ==
          ErrorCode::InvalidArgument);
    REQUIRE(engine->setEntityFittings(proj, jBend, {{"CPL-PVC-20", 2}}).ok());
    const auto* bendEnt = std::get_if<HydraulicJunctionEntity>(proj.findEntity(jBend));
    REQUIRE(bendEnt != nullptr);
    CHECK_EQ(countFitting(bendEnt->selectedFittings, "CPL-PVC-20"), 2);

    // Re-running automatic selection overwrites manual edit.
    auto res2 = engine->selectFittings(proj);
    REQUIRE(res2.ok());
    bendEnt = std::get_if<HydraulicJunctionEntity>(proj.findEntity(jBend));
    CHECK_EQ(countFitting(bendEnt->selectedFittings, "CPL-PVC-20"), 0);
    CHECK_EQ(countFitting(bendEnt->selectedFittings, "ELB-PVC-20"), 1);

    // Batch override: BendAngleRange [85, 95]
    BatchFittingFilter bendFilter;
    bendFilter.mode = BatchFittingFilterMode::BendAngleRange;
    bendFilter.minBendAngleDeg = 85.0;
    bendFilter.maxBendAngleDeg = 95.0;
    auto modBend =
        engine->applyBatchFittingOverride(proj, bendFilter, {{"ELB-PVC-20-ALT", 1}},
                                          &(*res2.value));
    REQUIRE(modBend.ok());
    CHECK_EQ(*modBend.value, 1);
    CHECK_EQ(countFitting(
                 std::get_if<HydraulicJunctionEntity>(proj.findEntity(jBend))->selectedFittings,
                 "ELB-PVC-20-ALT"),
             1);

    // Batch override: AllFittings
    BatchFittingFilter allFilter;
    allFilter.mode = BatchFittingFilterMode::AllFittings;
    auto modAll = engine->applyBatchFittingOverride(proj, allFilter, {{"CAP-PVC-20", 1}},
                                                    &(*res2.value));
    REQUIRE(modAll.ok());
    CHECK_EQ(*modAll.value, 3);

    // Batch override: ExactErrors (case-insensitive substring)
    FittingSelectionReport fakeReport;
    fakeReport.errors.push_back(
        {j1, EntityType::HydraulicJunction, {0.0, 0.0}, "Missing 20mm END CAP"});
    BatchFittingFilter errFilter;
    errFilter.mode = BatchFittingFilterMode::ExactErrors;
    errFilter.exactErrorSubstring = "end cap";
    auto modErr =
        engine->applyBatchFittingOverride(proj, errFilter, {{"CAP-PVC-15", 1}},
                                          &fakeReport);
    REQUIRE(modErr.ok());
    CHECK_EQ(*modErr.value, 1);
    CHECK_EQ(countFitting(
                 std::get_if<HydraulicJunctionEntity>(proj.findEntity(j1))->selectedFittings,
                 "CAP-PVC-15"),
             1);
}

TEST_CASE("FittingSelection never strips a non-permanent junction that feeds a tape") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jTape = addJunction(proj, 5.0, 0.0, false);
    const EntityId j2 = addJunction(proj, 10.0, 0.0, true);
    addPipe(proj, j1, jTape, "PIPE-PVC-Z-20");
    addPipe(proj, jTape, j2, "PIPE-PVC-Z-20");

    TapeEntity tape;
    tape.startNodeId = jTape;
    tape.vertices = {{5.0, 0.0}, {5.0, 20.0}};
    const EntityId tapeId = proj.addEntity(std::move(tape));

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->collinearJunctionsStripped, 0);
    CHECK(proj.findEntity(jTape) != nullptr);
    const auto* tapeAfter = std::get_if<TapeEntity>(proj.findEntity(tapeId));
    REQUIRE(tapeAfter != nullptr);
    CHECK(proj.findEntity(tapeAfter->startNodeId) != nullptr);
}

TEST_CASE("R1 FittingSelection strip remaps labels of the merged pipe and drops the junction's") {
    Project proj = makeBaseProject();
    const EntityId j1 = addJunction(proj, 0.0, 0.0, true);
    const EntityId jMid = addJunction(proj, 5.0, 0.0, false);
    const EntityId j2 = addJunction(proj, 10.0, 0.0, true);
    const EntityId pA = addPipe(proj, j1, jMid, "PIPE-PVC-Z-20");
    const EntityId pB = addPipe(proj, jMid, j2, "PIPE-PVC-Z-20");

    auto addLabel = [&](const std::string& targets) {
        GeometricPrimitiveEntity lbl;
        lbl.kind = GeometricPrimitiveKind::Text;
        lbl.styleName = "AUTO_LABEL";
        lbl.points = {{0.0, 1.0}};
        lbl.text = "x";
        lbl.base.userAttributes = "AUTO_LABEL;TARGET=" + targets + ";ORIG=0.0,1.0";
        return proj.addEntity(std::move(lbl));
    };
    const EntityId lblA = addLabel(std::to_string(pA));
    const EntityId lblB = addLabel(std::to_string(pB));
    const EntityId lblJ = addLabel(std::to_string(jMid));
    const EntityId lblJ1 = addLabel(std::to_string(jMid) + "," + std::to_string(j1));

    auto engine = createFittingSelectionEngine();
    auto res = engine->selectFittings(proj);
    REQUIRE(res.ok());
    REQUIRE(res.value->collinearJunctionsStripped == 1);
    CHECK(proj.findEntity(jMid) == nullptr);

    // Exactly one of pA / pB survives as the merged pipe j1 - j2.
    const EntityId survivor = proj.findEntity(pA) != nullptr ? pA : pB;
    REQUIRE(proj.findEntity(survivor) != nullptr);
    CHECK((proj.findEntity(pA) == nullptr) != (proj.findEntity(pB) == nullptr));
    const std::string expected =
        "AUTO_LABEL;TARGET=" + std::to_string(survivor) + ";ORIG=0.0,1.0";
    REQUIRE(proj.findEntity(lblA) != nullptr);
    REQUIRE(proj.findEntity(lblB) != nullptr);
    CHECK_EQ(getEntityBase(*proj.findEntity(lblA)).userAttributes, expected);
    CHECK_EQ(getEntityBase(*proj.findEntity(lblB)).userAttributes, expected);
    // A label whose only target was the stripped junction is removed; a mixed label keeps the rest.
    CHECK(proj.findEntity(lblJ) == nullptr);
    REQUIRE(proj.findEntity(lblJ1) != nullptr);
    CHECK_EQ(getEntityBase(*proj.findEntity(lblJ1)).userAttributes,
             "AUTO_LABEL;TARGET=" + std::to_string(j1) + ";ORIG=0.0,1.0");
}
