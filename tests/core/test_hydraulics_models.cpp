#include "irrigation/contracts/hydraulics_models.hpp"

#include <cmath>
#include <numbers>
#include <vector>

#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

PipeCatalogItem makePipe(const std::string& id,
                         double actualDiamMm,
                         double roughnessC,
                         double allowablePressM,
                         double wholesaleCost,
                         double retailPrice,
                         int sortOrder,
                         const std::string& supplierCode = "SUP1",
                         const std::string& usageCode = "MLZ") {
    PipeCatalogItem p;
    p.base.id = id;
    p.base.description = id;
    p.base.supplierCode = supplierCode;
    p.base.usageCode = usageCode;
    p.base.wholesaleCost = wholesaleCost;
    p.base.retailPrice = retailPrice;
    p.base.sortOrder = sortOrder;
    p.pipeType = "PVC";
    p.nominalDiameterMm = actualDiamMm;
    p.actualDiameterMm = actualDiamMm;
    p.roughnessC = roughnessC;
    p.allowablePressureM = allowablePressM;
    return p;
}

}  // namespace

TEST_CASE("Hydraulics models: pipe velocity equation and edge cases") {
    const double q = 0.001;  // 1 L/s = 0.001 m^3/s
    const double dMm = 25.0;
    const double dM = dMm * 1e-3;
    const double expectedV = 4.0 * q / (std::numbers::pi * dM * dM);

    CHECK_NEAR(computePipeVelocityMs(q, dMm), expectedV, 1e-9);
    CHECK_NEAR(computePipeVelocityMs(-q, dMm), expectedV, 1e-9);
    CHECK_NEAR(computePipeVelocityMs(0.0, dMm), 0.0, 1e-12);
    CHECK_NEAR(computePipeVelocityMs(q, 0.0), 0.0, 1e-12);
    CHECK_NEAR(computePipeVelocityMs(q, -10.0), 0.0, 1e-12);
}

TEST_CASE("Hydraulics models: DEC-02 standard SI Hazen-Williams headloss") {
    const double q = 0.001;   // 1 L/s
    const double L = 100.0;   // m
    const double dMm = 25.0;  // mm
    const double C = 140.0;
    const double dM = 0.025;
    const double expected =
        10.674 * L * std::pow(q, 1.852) * std::pow(C, -1.852) *
        std::pow(dM, -4.8704);

    CHECK_NEAR(computeHazenWilliamsHeadlossM(q, L, dMm, C), expected, 1e-9);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(-q, L, dMm, C), expected, 1e-9);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(0.0, L, dMm, C), 0.0, 1e-12);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(q, 0.0, dMm, C), 0.0, 1e-12);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(q, L, 0.0, C), 0.0, 1e-12);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(q, L, dMm, 0.0), 0.0, 1e-12);
    CHECK_NEAR(computeHazenWilliamsHeadlossM(q, -5.0, dMm, C), 0.0, 1e-12);
}

TEST_CASE("Hydraulics models: DEC-06 smooth-pipe roughness C table and clamping") {
    // Verbatim 15-row FQHelp Appendix C §6.4 table (REF-VER-04)
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(5.0), 137.2, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(13.0), 137.2, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(16.0), 137.8, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(19.0), 138.8, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(25.0), 140.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(32.0), 141.2, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(40.0), 143.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(50.0), 144.4, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(65.0), 146.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(80.0), 147.2, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(100.0), 148.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(125.0), 148.6, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(155.0), 149.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(190.0), 149.3, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(225.0), 149.5, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(300.0), 150.0, 1e-9);
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(500.0), 150.0, 1e-9);

    // Midpoint linear interpolation between 19 (138.8) and 25 (140.0) -> 139.4
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(22.0), 139.4, 1e-9);
    // Midpoint between 100 (148.0) and 125 (148.6) -> 148.3
    CHECK_NEAR(interpolateSmoothPipeRoughnessC(112.5), 148.3, 1e-9);
}

TEST_CASE("Hydraulics models: riser head change combines friction and height") {
    OutletConnectorCatalogItem riser;
    riser.equivLengthDiameterMm = 20.0;
    riser.hlEquivLengthM = 1.5;
    riser.heightAboveGroundM = 0.3;

    const double q = 0.0002;  // 0.2 L/s
    const double expectedHf = computeHazenWilliamsHeadlossM(q, 1.5, 20.0, 139.0);
    CHECK_NEAR(computeRiserHeadChangeM(q, riser), expectedHf + 0.3, 1e-9);
}

TEST_CASE("Hydraulics models: valve headloss and pump head gain equations") {
    CHECK_NEAR(computeValveHeadlossM(0.0, 0.5, 1.9, 0.0), 0.0, 1e-12);
    CHECK_NEAR(computeValveHeadlossM(0.0, 0.5, 1.9, 0.25), 0.0, 1e-12);  // FH-RT-09: zero flow incurs no headloss
    CHECK_NEAR(computeValveHeadlossM(2.0, 0.5, 2.0, 0.1), 2.1, 1e-9);
    CHECK_NEAR(computeValveHeadlossM(-2.0, 0.5, 2.0, 0.1), 2.1, 1e-9);

    PumpCatalogItem pump;
    pump.curveA = -0.5;
    pump.curveB = 1.0;
    pump.curveC = 25.0;
    CHECK_NEAR(computePumpHeadGainM(0.0, pump), 25.0, 1e-9);
    CHECK_NEAR(computePumpHeadGainM(2.0, pump), 25.0, 1e-9);
    CHECK_NEAR(computePumpHeadGainM(4.0, pump), 21.0, 1e-9);
}

TEST_CASE("Hydraulics models: DEC-09/DES-602 inline PRV regulation, exact threshold, zero flow, and unadjusted fallback") {
    OtherHydraulicCatalogItem prv;
    prv.fittingType = "PRV";
    prv.headlossConstant = 0.2;
    prv.headlossIndex = 2.0;
    prv.headlossIntercept = 0.5;

    // Flow = 2 m^3/h -> minLoss = 0.2 * 4 + 0.5 = 1.3 m.
    // Sufficient upstream: 30 >= 20 + 1.3 -> regulated to 20 m.
    const auto active = evaluateInlinePrv(30.0, 20.0, 2.0, prv);
    CHECK(!active.passiveFullyOpen);
    CHECK(!active.warning);
    CHECK_NEAR(active.downstreamHeadM, 20.0, 1e-9);
    CHECK_NEAR(active.headlossM, 10.0, 1e-9);

    // Exact threshold: 21.3 == 20 + 1.3 -> regulates cleanly, no warning.
    const auto exact = evaluateInlinePrv(21.3, 20.0, 2.0, prv);
    CHECK(!exact.passiveFullyOpen);
    CHECK(!exact.warning);
    CHECK_NEAR(exact.downstreamHeadM, 20.0, 1e-9);
    CHECK_NEAR(exact.headlossM, 1.3, 1e-9);

    // Insufficient upstream: DES 602 leaves pressure unadjusted (20.5 m, headloss 0.0) with warning.
    const auto low1 = evaluateInlinePrv(20.5, 20.0, 2.0, prv);
    CHECK(low1.passiveFullyOpen);
    CHECK(low1.warning);
    CHECK(low1.warningMessage.find("DES 602") != std::string::npos);
    CHECK_NEAR(low1.downstreamHeadM, 20.5, 1e-9);
    CHECK_NEAR(low1.headlossM, 0.0, 1e-9);

    // Just below threshold: 21.0 < 21.3 -> DES 602 unadjusted (21.0 m).
    const auto low2 = evaluateInlinePrv(21.0, 20.0, 2.0, prv);
    CHECK(low2.passiveFullyOpen);
    CHECK(low2.warning);
    CHECK_NEAR(low2.downstreamHeadM, 21.0, 1e-9);

    // Zero flow: minLoss = intercept = 0.5 m.
    const auto zeroOk = evaluateInlinePrv(20.5, 20.0, 0.0, prv);
    CHECK(!zeroOk.warning);
    CHECK_NEAR(zeroOk.downstreamHeadM, 20.0, 1e-9);
    const auto zeroLow = evaluateInlinePrv(20.49, 20.0, 0.0, prv);
    CHECK(zeroLow.warning);
    CHECK_NEAR(zeroLow.downstreamHeadM, 20.49, 1e-9);
}

TEST_CASE("Hydraulics models: REF-VAR-01 computeOutletVariationPct matches tutorial evidence and edge cases") {
    // Tutorial Fig 4-2 (page_0016_fig_01.png): (55.07 - 44.77) / 55.07 * 100 = 18.70%
    CHECK_NEAR(computeOutletVariationPct(44.77, 55.07), 18.703468, 0.005);
    // Tutorial Fig 4-2 flow: (469.93 - 425.17) / 469.93 * 100 = 9.52%
    CHECK_NEAR(computeOutletVariationPct(425.17, 469.93), 9.524823, 0.005);
    // Tutorial Fig 4-10 (page_0023_fig_01.png): (30.27 - 26.64) / 30.27 * 100 = 11.99%
    CHECK_NEAR(computeOutletVariationPct(26.64, 30.27), 11.992071, 0.005);
    // Uniform positive -> 0%
    CHECK_NEAR(computeOutletVariationPct(20.0, 20.0), 0.0, 1e-12);
    // Uniform zero -> 0% (no divide-by-zero / NaN)
    const double zeroVar = computeOutletVariationPct(0.0, 0.0);
    CHECK(std::isfinite(zeroVar));
    CHECK_NEAR(zeroVar, 0.0, 1e-12);
    // Invalid / negative / reversed / non-finite -> 0%
    CHECK_NEAR(computeOutletVariationPct(-5.0, -1.0), 0.0, 1e-12);
    CHECK_NEAR(computeOutletVariationPct(25.0, 20.0), 0.0, 1e-12);
    CHECK_NEAR(computeOutletVariationPct(std::numeric_limits<double>::quiet_NaN(), 20.0), 0.0, 1e-12);
    CHECK_NEAR(computeOutletVariationPct(10.0, std::numeric_limits<double>::infinity()), 0.0, 1e-12);
    CHECK_NEAR(computeOutletVariationPct(-std::numeric_limits<double>::infinity(), 20.0), 0.0, 1e-12);
}

TEST_CASE("Hydraulics models: DEC-05 allowable windows and normalized deviation") {
    // 1. DemandPoint
    {
        OutletEntity out;
        out.targetPressureM = 20.0;
        OutletCatalogItem oc;
        oc.arcType = OutletArcType::DemandPoint;
        oc.pressureToleranceBelowPct = 10.0;
        oc.pressureToleranceAbovePct = 15.0;

        const auto w = computeOutletAllowableWindow(out, oc, nullptr);
        CHECK(w.valid);
        CHECK(w.isDemandPoint);
        CHECK(!w.isPressureCompensating);
        CHECK_NEAR(w.minAllowablePressureM, 18.0, 1e-9);
        CHECK_NEAR(w.maxAllowablePressureM, 23.0, 1e-9);

        CHECK_NEAR(computeOutletNormalizedDeviation(20.0, w), 0.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(19.0, w), 0.5, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(18.0, w), 1.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(23.0, w), 1.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(16.0, w), 2.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(26.0, w), 2.0, 1e-9);
    }

    // 2. Power-law nozzle (n = 0.5)
    {
        OutletEntity out;
        out.targetPressureM = 25.0;
        OutletCatalogItem oc;
        oc.arcType = OutletArcType::Variable;
        oc.flowToleranceBelowPct = 4.0;
        oc.flowToleranceAbovePct = 4.0;
        NozzleCatalogItem nc;
        nc.flowIndex = 0.5;

        const auto w = computeOutletAllowableWindow(out, oc, &nc);
        CHECK(w.valid);
        CHECK(!w.isPressureCompensating);
        CHECK(!w.isDemandPoint);
        CHECK_NEAR(w.minAllowablePressureM, 25.0 * 0.96 * 0.96, 1e-9);
        CHECK_NEAR(w.maxAllowablePressureM, 25.0 * 1.04 * 1.04, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(25.0, w), 0.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(w.minAllowablePressureM, w), 1.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(w.maxAllowablePressureM, w), 1.0, 1e-9);
        CHECK(computeOutletNormalizedDeviation(w.maxAllowablePressureM + 1.0, w) > 1.0);
    }

    // 3. Pressure-compensating nozzle (n == 0) with nominal outside [min, max]
    {
        OutletEntity out;
        out.targetPressureM = 5.0;  // intentionally outside [10, 30]
        OutletCatalogItem oc;
        oc.arcType = OutletArcType::Fixed;
        NozzleCatalogItem nc;
        nc.flowIndex = 0.0;
        nc.minPressureM = 10.0;
        nc.maxPressureM = 30.0;

        const auto w = computeOutletAllowableWindow(out, oc, &nc);
        CHECK(w.valid);
        CHECK(w.isPressureCompensating);
        CHECK_NEAR(w.minAllowablePressureM, 10.0, 1e-9);
        CHECK_NEAR(w.maxAllowablePressureM, 30.0, 1e-9);

        // Falls back to midpoint (20) normalized by half-span (10).
        CHECK_NEAR(computeOutletNormalizedDeviation(20.0, w), 0.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(15.0, w), 0.5, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(10.0, w), 1.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(30.0, w), 1.0, 1e-9);
        CHECK_NEAR(computeOutletNormalizedDeviation(35.0, w), 1.5, 1e-9);
    }

    // 4. Invalid missing nozzle for nozzle-based outlet
    {
        OutletEntity out;
        out.targetPressureM = 20.0;
        OutletCatalogItem oc;
        oc.arcType = OutletArcType::Fixed;
        const auto w = computeOutletAllowableWindow(out, oc, nullptr);
        CHECK(!w.valid);
    }
}

TEST_CASE("Hydraulics models: DEC-04 least-squares required valve pressure") {
    CHECK(!computeRequiredValvePressureLs({}).has_value());

    std::vector<UnregulatedOutletDrop> obs{
        {1, 20.0, 1.0},
        {2, 22.0, 3.0},
        {3, 24.0, 2.0},
    };
    const auto req = computeRequiredValvePressureLs(obs);
    REQUIRE(req.has_value());
    CHECK_NEAR(*req, (21.0 + 25.0 + 26.0) / 3.0, 1e-9);
}

TEST_CASE("Hydraulics models: DEC-11 effective catalog unit pricing") {
    CatalogItemBase item;
    item.supplierCode = "ACME";
    item.wholesaleCost = 10.0;
    item.retailPrice = 20.0;

    SupplierMultiplierEntry sup;
    sup.supplierCode = "ACME";
    sup.basePrice = BasePriceType::Retail;
    sup.multiplierA = 0.8;
    sup.multiplierB = 0.5;
    sup.multiplierBEnabled = true;
    sup.multiplierC = 0.9;
    sup.multiplierCEnabled = false;  // disabled!
    sup.multiplierD = 1.25;
    sup.multiplierDEnabled = true;

    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;
    params.wholesaleMarginPct = 25.0;
    params.retailDiscountPct = 10.0;
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(item, params, {sup}), 12.5, 1e-9);

    params.defaultPricingType = PricingType::Retail;
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(item, params, {sup}), 18.0, 1e-9);

    params.defaultPricingType = PricingType::Multiplier;
    // Retail base: 20 * 0.8 * 0.5 * 1.25 * 0.9 = 9.0
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(item, params, {sup}), 9.0, 1e-9);

    // FH-P3-04: Wholesale base must NOT apply retailDiscountPct.
    sup.basePrice = BasePriceType::Wholesale;
    // 10 * 0.8 * 0.5 * 1.25 = 5.0 (no * 0.9 retail discount)
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(item, params, {sup}), 5.0, 1e-9);
    sup.basePrice = BasePriceType::Retail;

    // Missing supplier falls back to wholesaleCost.
    item.supplierCode = "MISS";
    CHECK_NEAR(computeEffectiveCatalogUnitPrice(item, params, {sup}), 10.0, 1e-9);
}

TEST_CASE("Hydraulics models: DEC-07 deterministic tie-breaking and sort-order invariance") {
    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;
    params.wholesaleMarginPct = 0.0;

    // 1. Velocity limit exceeded
    {
        auto small = makePipe("P_SMALL", 10.0, 140.0, 60.0, 1.0, 2.0, 1);
        const auto res = selectPipeByVelocity(0.01, 1.5, 40.0, {small}, params, {});
        CHECK(!res.found);
        CHECK(res.exceedsMaxVelocity);
        CHECK(!res.diagnosticMessage.empty());
    }

    // 2. Smallest sufficient diameter wins regardless of price or sortOrder.
    {
        auto p20 = makePipe("P20", 20.0, 140.0, 60.0, 100.0, 200.0, 999);
        auto p25 = makePipe("P25", 25.0, 140.0, 60.0, 1.0, 2.0, 1);
        auto p10 = makePipe("P10", 10.0, 140.0, 60.0, 0.5, 1.0, 0);
        // q = 0.0004 m^3/s: v(10mm) = 5.09 m/s, v(20mm) = 1.27 m/s <= 1.5 m/s
        const auto res =
            selectPipeByVelocity(0.0004, 1.5, 40.0, {p25, p10, p20}, params, {});
        CHECK(res.found);
        CHECK(res.pipeId == "P20");
    }

    // 3. Same diameter: lowest price wins, ignoring sortOrder.
    {
        auto pExpensive = makePipe("A_EXP", 25.0, 140.0, 60.0, 5.0, 10.0, 1);
        auto pCheap = makePipe("Z_CHEAP", 25.0, 140.0, 60.0, 4.0, 8.0, 99);
        const auto res1 =
            selectPipeByVelocity(0.0005, 1.5, 40.0, {pExpensive, pCheap}, params, {});
        const auto res2 =
            selectPipeByVelocity(0.0005, 1.5, 40.0, {pCheap, pExpensive}, params, {});
        CHECK(res1.found);
        CHECK(res1.pipeId == "Z_CHEAP");
        CHECK(res1 == res2);
    }

    // 4. Same diameter & price: lowest sufficient allowable pressure wins.
    {
        auto pLowInsuff = makePipe("P_LOW", 25.0, 140.0, 30.0, 5.0, 10.0, 1);
        auto pSuffMin = makePipe("P_SUFF1", 25.0, 140.0, 50.0, 5.0, 10.0, 50);
        auto pSuffHigh = makePipe("P_SUFF2", 25.0, 140.0, 90.0, 5.0, 10.0, 2);
        const auto res = selectPipeByVelocity(
            0.0005, 1.5, 40.0, {pSuffHigh, pLowInsuff, pSuffMin}, params, {});
        CHECK(res.found);
        CHECK(res.pipeId == "P_SUFF1");
    }

    // 5. Same diameter, price, pressure: lexicographical ID wins, ignoring sortOrder.
    {
        auto pB = makePipe("PIPE_B", 25.0, 140.0, 60.0, 5.0, 10.0, 1);
        auto pA = makePipe("PIPE_A", 25.0, 140.0, 60.0, 5.0, 10.0, 999);
        const auto res1 =
            selectPipeByVelocity(0.0005, 1.5, 40.0, {pB, pA}, params, {});
        const auto res2 =
            selectPipeByVelocity(0.0005, 1.5, 40.0, {pA, pB}, params, {});
        CHECK(res1.found);
        CHECK(res1.pipeId == "PIPE_A");
        CHECK(res1 == res2);
    }
}

TEST_CASE("Hydraulics models: FH-RT-09 zero-flow valve headloss and PRV static intercept") {
    CHECK_NEAR(computeValveHeadlossM(0.0, 0.4, 1.85, 0.75), 0.0, 1e-12);
    CHECK_NEAR(computeValveHeadlossM(-0.0, 0.4, 1.85, 1.25), 0.0, 1e-12);

    // PRV preserves static headlossIntercept minimum differential at zero flow (DES 602).
    OtherHydraulicCatalogItem prv;
    prv.fittingType = "PRV";
    prv.headlossConstant = 0.4;
    prv.headlossIndex = 1.85;
    prv.headlossIntercept = 0.5;
    const auto zReg = evaluateInlinePrv(20.5, 20.0, 0.0, prv);
    CHECK(!zReg.warning);
    CHECK_NEAR(zReg.downstreamHeadM, 20.0, 1e-9);
    const auto zPass = evaluateInlinePrv(20.49, 20.0, 0.0, prv);
    CHECK(zPass.warning);
    CHECK_NEAR(zPass.downstreamHeadM, 20.49, 1e-9);

    // Negative intercept clamps to 0.0 at zero flow.
    prv.headlossIntercept = -0.3;
    const auto zNeg = evaluateInlinePrv(20.0, 20.0, 0.0, prv);
    CHECK(!zNeg.warning);
    CHECK_NEAR(zNeg.downstreamHeadM, 20.0, 1e-9);
}

TEST_CASE("Hydraulics models: power-law nozzle envelope intersects manufacturer limits (§3.3 #3)") {
    OutletEntity out;
    out.targetPressureM = 25.0;
    OutletCatalogItem oc;
    oc.arcType = OutletArcType::Variable;
    oc.flowToleranceBelowPct = 10.0;  // pTolMin = 25 * 0.9^2 = 20.25
    oc.flowToleranceAbovePct = 10.0;  // pTolMax = 25 * 1.1^2 = 30.25
    NozzleCatalogItem nc;
    nc.flowIndex = 0.5;
    nc.minPressureM = 22.0;  // tighter than 20.25
    nc.maxPressureM = 28.0;  // tighter than 30.25

    const auto w = computeOutletAllowableWindow(out, oc, &nc);
    CHECK(w.valid);
    CHECK_NEAR(w.minAllowablePressureM, 22.0, 1e-9);
    CHECK_NEAR(w.maxAllowablePressureM, 28.0, 1e-9);

    // Disjoint manufacturer window vs tolerance window produces invalid envelope.
    nc.minPressureM = 35.0;
    nc.maxPressureM = 40.0;
    const auto wDisjoint = computeOutletAllowableWindow(out, oc, &nc);
    CHECK(!wDisjoint.valid);
}

TEST_CASE("Hydraulics models: PC nozzle with unspecified (0/0) limits is not a [0,0] window") {
    OutletEntity out;
    out.targetPressureM = 20.0;
    OutletCatalogItem oc;
    oc.arcType = OutletArcType::Fixed;
    NozzleCatalogItem nc;
    nc.flowIndex = 0.0;
    nc.minPressureM = 0.0;  // unspecified
    nc.maxPressureM = 0.0;  // unspecified

    const auto w = computeOutletAllowableWindow(out, oc, &nc);
    CHECK(w.valid);
    CHECK(w.isPressureCompensating);
    // No manufacturer limits => no lower floor beyond 0 m and no upper ceiling.
    CHECK_NEAR(w.minAllowablePressureM, 0.0, 1e-12);
    CHECK(w.maxAllowablePressureM > 1e12);
    // A 20 m operating pressure is inside the window (deviation < 1).
    CHECK(computeOutletNormalizedDeviation(20.0, w) < 1.0);
    CHECK(computeOutletNormalizedDeviation(35.0, w) < 1.0);

    // Only a lower limit specified: upper side unbounded, lower side enforced.
    nc.minPressureM = 10.0;
    const auto wMinOnly = computeOutletAllowableWindow(out, oc, &nc);
    CHECK(wMinOnly.valid);
    CHECK_NEAR(wMinOnly.minAllowablePressureM, 10.0, 1e-12);
    CHECK(wMinOnly.maxAllowablePressureM > 1e12);
    CHECK(computeOutletNormalizedDeviation(5.0, wMinOnly) > 1.0);

    // Only an upper limit specified.
    nc.minPressureM = 0.0;
    nc.maxPressureM = 30.0;
    const auto wMaxOnly = computeOutletAllowableWindow(out, oc, &nc);
    CHECK(wMaxOnly.valid);
    CHECK_NEAR(wMaxOnly.minAllowablePressureM, 0.0, 1e-12);
    CHECK_NEAR(wMaxOnly.maxAllowablePressureM, 30.0, 1e-12);
}
