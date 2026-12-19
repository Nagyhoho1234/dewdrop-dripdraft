#include "test_harness.hpp"

#include <cmath>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/validation.hpp"

using namespace irrigation::core;

namespace {

TapeCatalogItem makeEurodripTape(double kd = 0.5) {
    TapeCatalogItem t;
    t.base.id = "tape_eurodrip_16";
    t.base.description = "Eurodrip 1.7l/h at 0.4m spacing";
    t.base.warehouseCode = "euro1.7";
    t.base.supplierCode = "SP12";
    t.base.usageCode = "L";
    t.base.wholesaleCost = 0.35;
    t.base.retailPrice = 0.60;
    t.pipeType = "LDP";
    t.cov = 0.0;
    t.nominalDiameterMm = 16.0;
    t.actualDiameterMm = 13.8;
    t.roughnessC = 140.0;
    t.allowablePressureM = 85.0;
    t.defaultInletPressureM = 10.0;
    t.minPressureM = 5.0;
    t.maxPressureM = 45.0;
    t.zonePressureTolAbovePct = 10.0;
    t.zonePressureTolBelowPct = 10.0;
    t.nominalSdrLphPer100m = 425.0;
    t.useIterationMethod = true;
    t.emitterConstantK = 0.469;
    t.emitterIndexN = 0.56;
    t.emitterBarbFactorKd = kd;
    t.emitterSpacingM = 0.4;
    return t;
}

}  // namespace

TEST_CASE("M13 Tape: Nominal SDR calculation") {
    CHECK_NEAR(computeTapeNominalSdrLphPer100m(1.7, 0.4), 425.0, 1e-6);
    CHECK_NEAR(computeTapeNominalSdrLphPer100m(0.0, 0.4), 0.0, 1e-12);
    CHECK_NEAR(computeTapeNominalSdrLphPer100m(1.7, 0.0), 0.0, 1e-12);
}

TEST_CASE("M13 Tape: Emitter-by-emitter solver monotonicity, Kd barb loss, slope, and DES-557") {
    const std::vector<Point3D> flat50 = {{0.0, 0.0, 0.0}, {30.0, 0.0, 0.0}, {30.0, 20.0, 0.0}};
    const auto sKd0 = solveTapeLateralIteration(makeEurodripTape(0.0), 10.0, flat50, 200);
    const auto sKd2 = solveTapeLateralIteration(makeEurodripTape(2.0), 10.0, flat50, 200);
    REQUIRE(sKd0.result.converged);
    REQUIRE(sKd2.result.converged);
    CHECK_EQ(sKd0.result.emitterCount, 125);
    CHECK_NEAR(sKd0.result.totalLength2dM, 50.0, 1e-6);
    CHECK(sKd0.result.totalFlowLs > 0.0);
    // Higher barb loss Kd strictly reduces tail pressure and total flow.
    CHECK(sKd2.result.minEmitterPressureM < sKd0.result.minEmitterPressureM);
    CHECK(sKd2.result.totalFlowLs < sKd0.result.totalFlowLs);
    // Higher inlet pressure strictly increases total flow.
    const auto sHighP = solveTapeLateralIteration(makeEurodripTape(0.5), 15.0, flat50, 200);
    REQUIRE(sHighP.result.converged);
    CHECK(sHighP.result.totalFlowLs > sKd0.result.totalFlowLs);

    // Uphill lateral reduces tail pressure vs flat lateral; downhill increases it.
    const std::vector<Point3D> uphill = {{0.0, 0.0, 0.0}, {40.0, 0.0, 3.0}};
    const std::vector<Point3D> flat40 = {{0.0, 0.0, 0.0}, {40.0, 0.0, 0.0}};
    const auto sUp = solveTapeLateralIteration(makeEurodripTape(0.5), 10.0, uphill, 200);
    const auto sFl = solveTapeLateralIteration(makeEurodripTape(0.5), 10.0, flat40, 200);
    REQUIRE(sUp.result.converged);
    REQUIRE(sFl.result.converged);
    CHECK(sUp.result.minEmitterPressureM < sFl.result.minEmitterPressureM);

    // DES 557 non-convergence sets flow = 0 and emits warning.
    const auto sFail = solveTapeLateralIteration(makeEurodripTape(0.5), 10.0, flat50, 0);
    CHECK(!sFail.result.converged);
    CHECK_NEAR(sFail.result.totalFlowLs, 0.0, 1e-12);
    CHECK(sFail.warning);
    CHECK(sFail.warningMessage.find("DES 557") != std::string::npos);

    // Inlet tolerance warning fires when inlet pressure falls outside +/-10% of default 10 m.
    const auto sLowIn = solveTapeLateralIteration(makeEurodripTape(0.5), 8.0, flat40, 200);
    REQUIRE(sLowIn.result.converged);
    CHECK(sLowIn.result.inletOutOfTolerance);
    CHECK(sLowIn.warning);
}

TEST_CASE("M13 Tape: Validator enforces no tape assemblies, Kd in [0,2], usage L/blank, and DES-499") {
    auto validator = createProjectValidator();
    Project proj = Project::createNew();
    proj.catalog.tapes.push_back(makeEurodripTape(0.5));
    CHECK(validator->validateCatalog(proj.catalog).isValid());

    // Forbidden tape assembly.
    CatalogSnapshot asmCat = proj.catalog;
    asmCat.tapes.front().base.isAssembly = true;
    asmCat.tapes.front().base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "m1", 1.0, std::nullopt, {}});
    CHECK(validator->validateCatalog(asmCat).hasErrors());

    // Out-of-range barb factor Kd > 2.0.
    CatalogSnapshot badKd = proj.catalog;
    badKd.tapes.front().emitterBarbFactorKd = 2.5;
    CHECK(validator->validateCatalog(badKd).hasErrors());

    // DES 499: Tape connected directly to ControlValveEntity is rejected.
    ControlValveEntity cv;
    cv.position = {0.0, 0.0};
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);
    TapeEntity badTape;
    badTape.startNodeId = cvId;
    badTape.catalogTapeId = "tape_eurodrip_16";
    badTape.vertices = {{0.0, 0.0}, {20.0, 0.0}};
    proj.addEntity(badTape);
    const auto rep = validator->validateProject(proj);
    bool sawDes499 = false;
    for (const auto& d : rep.diagnostics) {
        if (d.ruleId == "DES-499") {
            sawDes499 = true;
        }
    }
    CHECK(sawDes499);
}

TEST_CASE("M13 Tape: Uphill (+2%, +5%) and downhill (-3%) sloped lateral hydraulics") {
    const TapeCatalogItem cat = makeEurodripTape(0.5);
    constexpr double kInletP = 10.0;
    constexpr double kLen = 40.0;

    const std::vector<Point3D> flat = {{0.0, 0.0, 0.0}, {kLen, 0.0, 0.0}};
    const std::vector<Point3D> up2  = {{0.0, 0.0, 0.0}, {kLen, 0.0, kLen * 0.02}};  // +0.8 m
    const std::vector<Point3D> up5  = {{0.0, 0.0, 0.0}, {kLen, 0.0, kLen * 0.05}};  // +2.0 m
    const std::vector<Point3D> dn3  = {{0.0, 0.0, 0.0}, {kLen, 0.0, -kLen * 0.03}}; // -1.2 m

    const auto sFlat = solveTapeLateralIteration(cat, kInletP, flat, 200);
    const auto sUp2  = solveTapeLateralIteration(cat, kInletP, up2, 200);
    const auto sUp5  = solveTapeLateralIteration(cat, kInletP, up5, 200);
    const auto sDn3  = solveTapeLateralIteration(cat, kInletP, dn3, 200);
    REQUIRE(sFlat.result.converged && sUp2.result.converged &&
            sUp5.result.converged && sDn3.result.converged);

    // Independent energy-balance check: H_tail approx H_inlet - dz - h_f (h_f > 0).
    // For uphill +2% (+0.8 m), pressure variation must substantially exceed flat!
    CHECK(sUp2.result.minEmitterPressureM < kInletP - 0.8);
    CHECK(sUp5.result.minEmitterPressureM < kInletP - 2.0);
    CHECK(sUp5.result.minEmitterPressureM < sUp2.result.minEmitterPressureM);
    CHECK(sUp2.result.minEmitterPressureM < sFlat.result.minEmitterPressureM);
    CHECK(sUp2.result.pressureVariationPct > sFlat.result.pressureVariationPct + 5.0);
    CHECK(sUp5.result.pressureVariationPct > 20.0);

    // For downhill -3% (-1.2 m), elevation gain lifts tail pressure above flat tail pressure.
    CHECK(sDn3.result.maxEmitterPressureM > sFlat.result.maxEmitterPressureM);
    CHECK(sDn3.result.totalFlowLs > sFlat.result.totalFlowLs);
    CHECK(sUp5.result.totalFlowLs < sFlat.result.totalFlowLs);
}

TEST_CASE("M13 Tape: Legacy Tape Factor method honors useIterationMethod=false with FQHelp §3.8.2 warning") {
    // 1. Custom legacy coefficients.
    TapeCatalogItem leg = makeEurodripTape(0.5);
    leg.useIterationMethod = false;
    leg.legacyConstant = 10.0;
    leg.legacyLengthFactor = 2.0;    // 50 m * 2 = 100
    leg.legacyPressureFactor = 5.0;  // 10 m * 5 = 50
    leg.legacySlopeFactor = 100.0;   // +0.02 slope * 100 = 2
    const std::vector<Point3D> verts = {{0.0, 0.0, 0.0}, {50.0, 0.0, 1.0}};
    const auto sLeg = solveTapeLateralIteration(leg, 10.0, verts, 200);
    REQUIRE(sLeg.result.converged);
    CHECK(sLeg.warning);
    CHECK(sLeg.warningMessage.find("FQHelp") != std::string::npos);
    CHECK_NEAR(sLeg.result.totalFlowLs * 3600.0, 162.0, 1e-6);

    // 2. All-zero legacy coefficients safely fall back to nominalSdrLphPer100m.
    TapeCatalogItem zeroLeg = makeEurodripTape(0.5);
    zeroLeg.useIterationMethod = false;
    zeroLeg.nominalSdrLphPer100m = 425.0;
    const auto sFallback = solveTapeLateralIteration(zeroLeg, 10.0, {{0.0, 0.0, 0.0}, {40.0, 0.0, 0.0}}, 200);
    REQUIRE(sFallback.result.converged);
    CHECK(sFallback.warning);
    CHECK(sFallback.warningMessage.find("FQHelp") != std::string::npos);
    // 40 m / 100 m * 425 L/h = 170 L/h
    CHECK_NEAR(sFallback.result.totalFlowLs * 3600.0, 170.0, 1e-6);
}

TEST_CASE("M13 Tape: Strict convergence enforces <= 1e-4 m (no silent 0.05 m residual pass)") {
    const std::vector<Point3D> flat50 = {{0.0, 0.0, 0.0}, {50.0, 0.0, 0.0}};
    // With only 8 bisection steps over [0, 11], resolution is ~11/256 ~= 0.043 m (> 1e-4 m).
    // Previously the silent 0.05 m override falsely marked this converged = true!
    const auto sStrict = solveTapeLateralIteration(makeEurodripTape(0.5), 10.0, flat50, 8);
    CHECK(!sStrict.result.converged);
    CHECK_NEAR(sStrict.result.totalFlowLs, 0.0, 1e-12);
    CHECK(sStrict.warning);
    CHECK(sStrict.warningMessage.find("DES 557") != std::string::npos);
}

TEST_CASE("M13 Tape: Validator warns on mid-tape junction and telescoping") {
    auto validator = createProjectValidator();
    Project proj = Project::createNew();
    proj.catalog.tapes.push_back(makeEurodripTape(0.5));  // actualDiameterMm = 13.8

    PipeCatalogItem smallPipe;
    smallPipe.base.id = "PIPE-SMALL-10";
    smallPipe.base.description = "Small 10mm pipe";
    smallPipe.base.supplierCode = "SP12";
    smallPipe.base.usageCode = "L";
    smallPipe.pipeType = "LDP";
    smallPipe.nominalDiameterMm = 10.0;
    smallPipe.actualDiameterMm = 10.0;  // Smaller than 13.8 mm tape!
    smallPipe.roughnessC = 140.0;
    proj.catalog.pipes.push_back(smallPipe);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    const EntityId wsId = proj.addEntity(ws);
    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);
    HydraulicJunctionEntity jStart;
    jStart.position = {10.0, 0.0};
    const EntityId jStartId = proj.addEntity(jStart);

    PipeEntity p1; p1.startNodeId = wsId; p1.endNodeId = cvId; p1.catalogPipeId = "PIPE-SMALL-10";
    PipeEntity p2; p2.startNodeId = cvId; p2.endNodeId = jStartId; p2.catalogPipeId = "PIPE-SMALL-10";
    proj.addEntity(p1);
    proj.addEntity(p2);

    // Mid-tape junction sitting at (10.0, 15.0) strictly inside tape segment (10,0)->(10,30).
    HydraulicJunctionEntity jMid;
    jMid.position = {10.0, 15.0};
    proj.addEntity(jMid);

    TapeEntity tape;
    tape.startNodeId = jStartId;
    tape.catalogTapeId = "tape_eurodrip_16";
    tape.vertices = {{10.0, 0.0}, {10.0, 30.0}};
    proj.addEntity(tape);

    const auto rep = validator->validateProject(proj);
    bool sawMidWarn = false;
    bool sawTeleWarn = false;
    for (const auto& d : rep.diagnostics) {
        if (d.severity == DiagnosticSeverity::Warning &&
            d.message.find("Mid-tape junction") != std::string::npos) {
            sawMidWarn = true;
        }
        if (d.severity == DiagnosticSeverity::Warning &&
            d.message.find("Telescoping") != std::string::npos) {
            sawTeleWarn = true;
        }
    }
    CHECK(sawMidWarn);
    CHECK(sawTeleWarn);
}

TEST_CASE("M13 Tape: Iteration uses Darcy-Weisbach independent of roughnessC and groups >200 emitters (§6.1)") {
    const std::vector<Point3D> flat50 = {{0.0, 0.0, 0.0}, {50.0, 0.0, 0.0}};
    TapeCatalogItem tC100 = makeEurodripTape(0.5);
    tC100.roughnessC = 100.0;
    TapeCatalogItem tC150 = makeEurodripTape(0.5);
    tC150.roughnessC = 150.0;

    const auto s100 = solveTapeLateralIteration(tC100, 10.0, flat50, 200);
    const auto s150 = solveTapeLateralIteration(tC150, 10.0, flat50, 200);
    REQUIRE(s100.result.converged && s150.result.converged);
    // Darcy-Weisbach smooth-pipe formula ignores catalog roughnessC.
    CHECK_NEAR(s100.result.totalFlowLs, s150.result.totalFlowLs, 1e-12);
    CHECK_NEAR(s100.result.minEmitterPressureM, s150.result.minEmitterPressureM, 1e-12);

    // >200 physical emitters (200 m at 0.2 m spacing = 1000 physical emitters) grouped into <=200 virtual stations.
    TapeCatalogItem dense = makeEurodripTape(0.5);
    dense.emitterSpacingM = 0.2;
    const std::vector<Point3D> longRun = {{0.0, 0.0, 0.0}, {200.0, 0.0, 0.0}};
    const auto sDense = solveTapeLateralIteration(dense, 12.0, longRun, 200);
    REQUIRE(sDense.result.converged);
    CHECK_EQ(sDense.result.emitterCount, 1000);
    CHECK(sDense.result.totalFlowLs > 0.0);
    CHECK(sDense.result.minEmitterPressureM < 12.0);
    CHECK(sDense.result.maxEmitterPressureM <= 12.0 + 1e-3);
}

TEST_CASE("M13 Tape: hand-computed Darcy-Weisbach friction and barb loss for a single emitter (§6.1)") {
    // Pressure-compensating emitter (n = 0) => q = K independent of pressure, so the
    // inlet-to-emitter head difference is exactly the segment friction + barb loss.
    // nu = 1.13e-6 m^2/s, g = 9.80665 m/s^2 (hand-computed values below).
    TapeCatalogItem lam = makeEurodripTape(0.0);
    lam.emitterIndexN = 0.0;
    lam.emitterConstantK = 3.6;        // 3.6 L/h = 1e-6 m^3/s
    lam.actualDiameterMm = 4.0;        // v = 0.0795775 m/s, Re = 281.69 (laminar)
    lam.emitterSpacingM = 10.0;        // one emitter at the tail of a 10 m tape
    const std::vector<Point3D> run10 = {{0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}};
    const auto sLam = solveTapeLateralIteration(lam, 5.0, run10, 200);
    REQUIRE(sLam.result.converged);
    CHECK_EQ(sLam.result.emitterCount, 1);
    CHECK_NEAR(sLam.result.totalFlowLs, 1e-3, 1e-12);
    // f = 64/Re = 0.2272; hf = f * (L/D) * v^2/(2g) = 0.1833909 m
    CHECK_NEAR(sLam.result.inletPressureActualM - sLam.result.minEmitterPressureM,
               0.1833909, 2e-4);

    TapeCatalogItem turb = makeEurodripTape(0.5);
    turb.emitterIndexN = 0.0;
    turb.emitterConstantK = 1800.0;    // 0.5 L/s
    turb.actualDiameterMm = 16.0;      // v = 2.48680 m/s, Re = 35211 (turbulent)
    turb.emitterSpacingM = 1.0;
    const std::vector<Point3D> run1 = {{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}};
    const auto sTurb = solveTapeLateralIteration(turb, 5.0, run1, 200);
    REQUIRE(sTurb.result.converged);
    CHECK_EQ(sTurb.result.emitterCount, 1);
    // Swamee-Jain smooth pipe: f = 0.25 / log10(5.74 / Re^0.9)^2 = 0.0225031
    // hf = 0.4434581 m; barb = Kd * v^2/(2g) = 0.5 * 0.3153041 = 0.1576521 m
    CHECK_NEAR(sTurb.result.inletPressureActualM - sTurb.result.minEmitterPressureM,
               0.4434581 + 0.1576521, 2e-4);
}

TEST_CASE("M13 Tape: tape rising above its inlet head never reports > 100% pressure variation") {
    // Hump 5 m high in the middle of a 20 m tape fed at only 3 m inlet head: the
    // stations near the crest are below atmospheric (no discharge).
    TapeCatalogItem t = makeEurodripTape(0.0);
    const std::vector<Point3D> hump = {{0.0, 0.0, 0.0}, {10.0, 0.0, 5.0}, {20.0, 0.0, 0.0}};
    const auto sol = solveTapeLateralIteration(t, 3.0, hump, 200);
    REQUIRE(sol.result.converged);
    CHECK(sol.result.minEmitterPressureM < 0.0);
    // (Max - Min) / Max with the non-discharging minimum floored at 0 => exactly 100 %.
    CHECK(sol.result.pressureVariationPct <= 100.0 + 1e-9);
    CHECK_NEAR(sol.result.pressureVariationPct, 100.0, 1e-9);
}
