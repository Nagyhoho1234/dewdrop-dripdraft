#include "test_harness.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"

using namespace irrigation::core;

namespace {

std::filesystem::path refVerJsonPath() {
    return std::filesystem::path(IRRIGATION_TESTDATA_DIR) / "ref_ver" / "ref_ver_cases.json";
}

}  // namespace

TEST_CASE("REF-VER-01..06 & REF-VAR-01: Verification cases exist and core equations match stored analytical bounds") {
    // Ensure stored verification cases file is present and non-empty.
    const auto jsonPath = refVerJsonPath();
    REQUIRE(std::filesystem::exists(jsonPath));
    {
        std::ifstream ifs(jsonPath);
        std::ostringstream oss;
        oss << ifs.rdbuf();
        const std::string content = oss.str();
        CHECK(content.find("REF-VER-01") != std::string::npos);
        CHECK(content.find("REF-VER-04") != std::string::npos);
        CHECK(content.find("REF-VER-05") != std::string::npos);
        CHECK(content.find("REF-VER-06") != std::string::npos);
        CHECK(content.find("REF-VAR-01") != std::string::npos);
        CHECK(content.find("NOT_VERIFIED") != std::string::npos);
    }

    // REF-VER-01 (DEC-02): SI Hazen-Williams & 3D length (status: NOT_VERIFIED vs ref software).
    const double hf1 = computeHazenWilliamsHeadlossM(0.0005, 10.0, 25.0, 140.0);
    const double hf2 = computeHazenWilliamsHeadlossM(0.002, 50.0, 40.0, 143.0);
    const double hf0 = computeHazenWilliamsHeadlossM(0.0, 25.0, 25.0, 140.0);
    CHECK_NEAR(hf1, 0.553176, 0.002);
    CHECK_NEAR(hf2, 3.512768, 0.005);
    CHECK_NEAR(hf0, 0.0, 1e-12);
    CHECK_NEAR(std::hypot(8.0, 6.0), 10.0, 1e-9);

    // REF-VER-02 (DEC-03): Single-outlet intensity = Q / wetted sector area.
    const double intFull = computeSingleOutletIntensityMmh(1000.0, 5.0, 360.0);
    const double intQuarter = computeSingleOutletIntensityMmh(250.0, 5.0, 90.0);
    const double intZeroR = computeSingleOutletIntensityMmh(250.0, 0.0, 90.0);
    CHECK_NEAR(intFull, 12.732395, 0.05);
    CHECK_NEAR(intQuarter, 12.732395, 0.05);
    CHECK_NEAR(intZeroR, 0.0, 1e-12);

    // REF-VER-03 (DEC-04): Unweighted least-squares downstream valve pressure.
    const std::vector<UnregulatedOutletDrop> one = {{1, 20.0, 2.5}};
    const std::vector<UnregulatedOutletDrop> three = {
        {1, 20.0, 1.0}, {2, 20.0, 2.0}, {3, 20.0, 3.0}};
    const auto req1 = computeRequiredValvePressureLs(one);
    const auto req3 = computeRequiredValvePressureLs(three);
    const auto reqEmpty = computeRequiredValvePressureLs({});
    REQUIRE(req1.has_value());
    REQUIRE(req3.has_value());
    CHECK(!reqEmpty.has_value());
    CHECK_NEAR(*req1, 22.5, 0.01);
    CHECK_NEAR(*req3, 22.0, 0.01);

    // REF-VER-04 (DEC-06): Verbatim 15-row FQHelp Appendix C §6.4 smooth-pipe roughness table.
    const std::vector<std::pair<double, double>> kTable = {
        {13.0, 137.2}, {16.0, 137.8}, {19.0, 138.8}, {25.0, 140.0}, {32.0, 141.2},
        {40.0, 143.0}, {50.0, 144.4}, {65.0, 146.0}, {80.0, 147.2}, {100.0, 148.0},
        {125.0, 148.6}, {155.0, 149.0}, {190.0, 149.3}, {225.0, 149.5}, {300.0, 150.0},
    };
    for (const auto& [d, expectedC] : kTable) {
        CHECK_NEAR(interpolateSmoothPipeRoughnessC(d), expectedC, 0.01);
    }
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(10.0), 137.2, 0.01);   // clamped low
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(22.0), 139.4, 0.01);   // midpoint 19..25
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(400.0), 150.0, 0.01);  // clamped high

    // REF-VER-05 (DEC-07): Defaults match FQHelp Fig 5-117 & Fig 5-119.
    const DesignParameters dp;
    CHECK_NEAR(dp.maxZonePipeVelocityMs, 2.0, 1e-9);
    CHECK_NEAR(dp.maxMainlinePipeVelocityMs, 1.5, 1e-9);
    CHECK_EQ(dp.maxVelocityIterations, 1000);
    CHECK_NEAR(dp.mainlineAnalysisFactor, 0.001, 1e-9);

    // Deterministic tie-breaking independent of catalog display order.
    PipeCatalogItem pA;
    pA.base.id = "PIPE-B";
    pA.base.wholesaleCost = 5.0;
    pA.base.retailPrice = 10.0;
    pA.actualDiameterMm = 25.0;
    pA.roughnessC = 140.0;
    pA.allowablePressureM = 60.0;
    pA.base.sortOrder = 1;

    PipeCatalogItem pB = pA;
    pB.base.id = "PIPE-A";
    pB.base.sortOrder = 99;

    const auto sel1 = selectPipeByVelocity(0.0005, 2.0, 40.0, {pA, pB}, dp, {});
    const auto sel2 = selectPipeByVelocity(0.0005, 2.0, 40.0, {pB, pA}, dp, {});
    CHECK(sel1.found);
    CHECK_EQ(sel1.pipeId, sel2.pipeId);
    CHECK_EQ(sel1.pipeId, std::string("PIPE-A"));

    // REF-VER-06 (DEC-09 / FQHelp §6.12.3 DES 602): Under-pressurized PRV leaves pressure unadjusted with warning.
    OtherHydraulicCatalogItem prv;
    prv.base.id = "PRV-1";
    prv.fittingType = "PRV";
    prv.headlossConstant = 0.02;
    prv.headlossIndex = 2.0;
    prv.headlossIntercept = 0.5;

    const auto reg = evaluateInlinePrv(40.0, 25.0, 5.0, prv);
    CHECK(!reg.passiveFullyOpen);
    CHECK(!reg.warning);
    CHECK_NEAR(reg.downstreamHeadM, 25.0, 0.01);

    const auto exact = evaluateInlinePrv(26.0, 25.0, 5.0, prv);  // threshold = 25 + (0.02*25 + 0.5)
    CHECK(!exact.passiveFullyOpen);
    CHECK(!exact.warning);
    CHECK_NEAR(exact.downstreamHeadM, 25.0, 0.01);

    const auto under = evaluateInlinePrv(20.0, 25.0, 5.0, prv);
    CHECK(under.passiveFullyOpen);
    CHECK(under.warning);
    CHECK(under.warningMessage.find("DES 602") != std::string::npos);
    CHECK_NEAR(under.downstreamHeadM, 20.0, 0.01);  // unadjusted
    CHECK_NEAR(under.headlossM, 0.0, 0.01);

    // REF-VAR-01 (DOCUMENT_VERIFIED): Tutorial Fig 4-2 / Fig 4-10 compute (Max - Min) / Max * 100.
    CHECK_NEAR(computeOutletVariationPct(44.77, 55.07), 18.703468, 0.005);
    CHECK_NEAR(computeOutletVariationPct(26.64, 30.27), 11.992071, 0.005);
    CHECK_NEAR(computeOutletVariationPct(0.0, 0.0), 0.0, 1e-12);
    CHECK(std::isfinite(computeOutletVariationPct(0.0, 0.0)));
}
