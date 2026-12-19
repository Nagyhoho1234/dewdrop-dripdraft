#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

TEST_CASE("CurveFit outlet flow exact power recovery and ignore (0,0)") {
    auto fitter = createCurveFitter();
    const double trueK = 123.45;
    const double trueN = 0.512;

    std::vector<DataPoint> pts;
    pts.push_back({0.0, 0.0});  // ignored
    for (double h : {10.0, 15.0, 20.0, 25.0, 35.0}) {
        pts.push_back({h, trueK * std::pow(h, trueN)});
    }
    pts.push_back({0.0, 0.0});  // ignored

    auto res = fitter->fitOutletFlow(pts);
    REQUIRE(res.ok());
    CHECK(res.value->kind == CurveFitKind::OutletFlow);
    CHECK(res.value->validPointCount == 5);
    CHECK(!res.value->usedConstantFallback);
    CHECK(!res.value->lowRSquaredWarning);
    CHECK_NEAR(res.value->coeffA, trueK, 1e-6);
    CHECK_NEAR(res.value->coeffB, trueN, 1e-6);
    CHECK_NEAR(res.value->coeffC, 0.0, 1e-12);
    CHECK_NEAR(res.value->rSquared, 1.0, 1e-9);
}

TEST_CASE("CurveFit outlet flow constant PC n=0 and fallback") {
    auto fitter = createCurveFitter();

    // Exact constant PC data: SST == 0 -> r^2 = 1.0, n = 0.
    std::vector<DataPoint> exactConst = {
        {10.0, 4.0}, {15.0, 4.0}, {25.0, 4.0}, {35.0, 4.0}
    };
    auto resConst = fitter->fitOutletFlow(exactConst);
    REQUIRE(resConst.ok());
    CHECK_NEAR(resConst.value->coeffA, 4.0, 1e-6);
    CHECK_NEAR(resConst.value->coeffB, 0.0, 1e-6);
    CHECK_NEAR(resConst.value->rSquared, 1.0, 1e-9);
    CHECK(!resConst.value->lowRSquaredWarning);

    // D-R2-4: strongly scattered data (flows 1, 100, 1, 1: CV ~ 170 % >> 5 %) is NOT a
    // pressure-compensating emitter: no flat fallback, power fit + low-R^2 warning.
    std::vector<DataPoint> badPower = {
        {1.0, 1.0}, {2.0, 100.0}, {3.0, 1.0}, {4.0, 1.0}
    };
    auto resFallback = fitter->fitOutletFlow(badPower);
    REQUIRE(resFallback.ok());
    CHECK(!resFallback.value->usedConstantFallback);
    CHECK(resFallback.value->lowRSquaredWarning);
    CHECK(!resFallback.value->warningMessage.empty());

    // Probe case from the review: flows 1.0, 1.5, 1.2, 1.9 at 10..25 m (population
    // CV = 0.3391/1.4 = 24 %) must not be turned into a constant.
    // ln-ln slope by hand: Sxy/Sxx = 0.2595/0.4694 = 0.553 (> 0.3).
    std::vector<DataPoint> rising = {
        {10.0, 1.0}, {15.0, 1.5}, {20.0, 1.2}, {25.0, 1.9}
    };
    auto resRising = fitter->fitOutletFlow(rising);
    REQUIRE(resRising.ok());
    CHECK(!resRising.value->usedConstantFallback);
    CHECK(resRising.value->coeffB > 0.3);

    // CV exactly around the 5 % limit: flows 9, 10, 11 -> pop. sd = 0.8165, CV = 8.2 % -> power.
    // flows 9.8, 10, 10.2 -> sd = 0.1633, CV = 1.6 % and a poor power fit -> flat allowed.
    std::vector<DataPoint> cv8 = {{10.0, 11.0}, {20.0, 9.0}, {30.0, 10.0}};
    auto resCv8 = fitter->fitOutletFlow(cv8);
    REQUIRE(resCv8.ok());
    CHECK(!resCv8.value->usedConstantFallback);
    std::vector<DataPoint> cv1 = {{10.0, 10.2}, {20.0, 9.8}, {30.0, 10.0}};
    auto resCv1 = fitter->fitOutletFlow(cv1);
    REQUIRE(resCv1.ok());
    CHECK(resCv1.value->usedConstantFallback);
    CHECK_NEAR(resCv1.value->coeffA, 10.0, 1e-9);

    // Noisy flat data (a pressure-compensating emitter): the power fit has low centred R^2,
    // but the horizontal line (n = 0) must be selected with the uncentred metric.
    // mean = 50/5 = 10.0; sum((y-10)^2) = 0.04+0.04+0.01+0.01+0 = 0.10;
    // sum(y^2) = 104.04+96.04+102.01+98.01+100 = 500.10; R^2_line = 1 - 0.10/500.10.
    std::vector<DataPoint> noisyFlat = {
        {10.0, 10.2}, {15.0, 9.8}, {20.0, 10.1}, {25.0, 9.9}, {30.0, 10.0}
    };
    auto resNoisy = fitter->fitOutletFlow(noisyFlat);
    REQUIRE(resNoisy.ok());
    CHECK(resNoisy.value->usedConstantFallback);
    CHECK_NEAR(resNoisy.value->coeffA, 10.0, 1e-9);
    CHECK_NEAR(resNoisy.value->coeffB, 0.0, 1e-12);
    CHECK_NEAR(resNoisy.value->rSquared, 1.0 - 0.10 / 500.10, 1e-9);
    CHECK(!resNoisy.value->lowRSquaredWarning);

    // Genuinely scattered data: both fits poor -> warning is still emitted.
    std::vector<DataPoint> scattered = {
        {1.0, 1.0}, {2.0, 100.0}, {3.0, 1.0}, {4.0, 1.0}
    };
    auto resScattered = fitter->fitOutletRadius(scattered);
    REQUIRE(resScattered.ok());
    CHECK(resScattered.value->lowRSquaredWarning);
    CHECK(!resScattered.value->warningMessage.empty());
}

TEST_CASE("CurveFit outlet radius exact recovery") {
    auto fitter = createCurveFitter();
    const double trueK = 2.75;
    const double trueN = 0.28;

    std::vector<DataPoint> pts;
    for (double h : {12.0, 18.0, 24.0, 30.0, 40.0}) {
        pts.push_back({h, trueK * std::pow(h, trueN)});
    }
    auto res = fitter->fitOutletRadius(pts);
    REQUIRE(res.ok());
    CHECK(res.value->kind == CurveFitKind::OutletRadius);
    CHECK_NEAR(res.value->coeffA, trueK, 1e-6);
    CHECK_NEAR(res.value->coeffB, trueN, 1e-6);
    CHECK_NEAR(res.value->coeffC, 0.0, 1e-12);
    CHECK_NEAR(res.value->rSquared, 1.0, 1e-9);
    CHECK(!res.value->lowRSquaredWarning);
}

TEST_CASE("CurveFit headloss power and intercept C=0 and C>0") {
    auto fitter = createCurveFitter();

    // Pure power law without intercept.
    const double k1 = 0.085;
    const double n1 = 1.92;
    std::vector<DataPoint> powerPts;
    for (double q : {1.0, 2.5, 4.0, 6.0, 9.0}) {
        powerPts.push_back({q, k1 * std::pow(q, n1)});
    }
    auto resNoInt = fitter->fitHeadloss(powerPts, false);
    REQUIRE(resNoInt.ok());
    CHECK(resNoInt.value->kind == CurveFitKind::ValveHeadlossPower);
    CHECK_NEAR(resNoInt.value->coeffA, k1, 1e-6);
    CHECK_NEAR(resNoInt.value->coeffB, n1, 1e-6);
    CHECK_NEAR(resNoInt.value->coeffC, 0.0, 1e-12);
    CHECK_NEAR(resNoInt.value->rSquared, 1.0, 1e-9);

    // Analytical C = 0 dataset with includeIntercept == true.
    auto resIntZero = fitter->fitHeadloss(powerPts, true);
    REQUIRE(resIntZero.ok());
    CHECK(resIntZero.value->kind == CurveFitKind::ValveHeadlossWithIntercept);
    CHECK_NEAR(resIntZero.value->coeffA, k1, 1e-6);
    CHECK_NEAR(resIntZero.value->coeffB, n1, 1e-6);
    CHECK_NEAR(resIntZero.value->coeffC, 0.0, 1e-6);
    CHECK_NEAR(resIntZero.value->rSquared, 1.0, 1e-9);

    // Analytical C > 0 dataset with includeIntercept == true.
    const double k2 = 0.06;
    const double n2 = 1.85;
    const double c2 = 0.75;
    std::vector<DataPoint> intPts;
    for (double q : {0.5, 1.5, 3.0, 5.0, 8.0, 12.0}) {
        intPts.push_back({q, k2 * std::pow(q, n2) + c2});
    }
    auto resIntPos = fitter->fitHeadloss(intPts, true);
    REQUIRE(resIntPos.ok());
    CHECK(resIntPos.value->kind == CurveFitKind::ValveHeadlossWithIntercept);
    CHECK_NEAR(resIntPos.value->coeffA, k2, 1e-6);
    CHECK_NEAR(resIntPos.value->coeffB, n2, 1e-6);
    CHECK_NEAR(resIntPos.value->coeffC, c2, 1e-6);
    CHECK_NEAR(resIntPos.value->rSquared, 1.0, 1e-9);
    CHECK(!resIntPos.value->lowRSquaredWarning);
}

TEST_CASE("CurveFit pump quadratic exact recovery") {
    auto fitter = createCurveFitter();
    const double trueA = -0.15;
    const double trueB = 0.80;
    const double trueC = 42.5;

    std::vector<DataPoint> pts;
    for (double q : {2.0, 5.0, 8.0, 11.0, 14.0}) {
        pts.push_back({q, trueA * q * q + trueB * q + trueC});
    }
    auto res = fitter->fitPumpCurve(pts);
    REQUIRE(res.ok());
    CHECK(res.value->kind == CurveFitKind::PumpHeadFlow);
    CHECK_NEAR(res.value->coeffA, trueA, 1e-6);
    CHECK_NEAR(res.value->coeffB, trueB, 1e-6);
    CHECK_NEAR(res.value->coeffC, trueC, 1e-6);
    CHECK_NEAR(res.value->rSquared, 1.0, 1e-9);
    CHECK(!res.value->lowRSquaredWarning);
}

TEST_CASE("CurveFit rejects invalid inputs") {
    auto fitter = createCurveFitter();

    // < 3 valid points after ignoring (0, 0).
    CHECK(fitter->fitOutletFlow({{0.0, 0.0}, {1.0, 2.0}, {2.0, 3.0}}).error ==
          ErrorCode::InvalidArgument);
    // Negative value.
    CHECK(fitter->fitOutletRadius({{-1.0, 2.0}, {2.0, 3.0}, {3.0, 4.0}}).error ==
          ErrorCode::InvalidArgument);
    CHECK(fitter->fitHeadloss({{1.0, -2.0}, {2.0, 3.0}, {3.0, 4.0}}, false).error ==
          ErrorCode::InvalidArgument);
    // Single-column zero.
    CHECK(fitter->fitOutletFlow({{0.0, 5.0}, {2.0, 6.0}, {3.0, 7.0}}).error ==
          ErrorCode::InvalidArgument);
    CHECK(fitter->fitPumpCurve({{1.0, 0.0}, {2.0, 6.0}, {3.0, 7.0}}).error ==
          ErrorCode::InvalidArgument);
    // Duplicate x values.
    CHECK(fitter->fitHeadloss({{2.0, 1.0}, {2.0, 3.0}, {4.0, 5.0}}, true).error ==
          ErrorCode::InvalidArgument);
    // Non-finite values.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(fitter->fitOutletFlow({{nan, 1.0}, {2.0, 3.0}, {3.0, 4.0}}).error ==
          ErrorCode::InvalidArgument);
    CHECK(fitter->fitPumpCurve({{1.0, inf}, {2.0, 3.0}, {3.0, 4.0}}).error ==
          ErrorCode::InvalidArgument);
}

TEST_CASE("CurveFit low R^2 warning for poorly fitting data") {
    auto fitter = createCurveFitter();
    std::vector<DataPoint> scattered = {
        {1.0, 10.0}, {2.0, 2.0}, {3.0, 15.0}, {4.0, 1.5}, {5.0, 11.0}
    };
    auto r1 = fitter->fitHeadloss(scattered, false);
    REQUIRE(r1.ok());
    CHECK(r1.value->rSquared < 0.90);
    CHECK(r1.value->lowRSquaredWarning);
    CHECK(!r1.value->warningMessage.empty());

    auto r2 = fitter->fitPumpCurve(scattered);
    REQUIRE(r2.ok());
    CHECK(r2.value->rSquared < 0.90);
    CHECK(r2.value->lowRSquaredWarning);
    CHECK(!r2.value->warningMessage.empty());
}

TEST_CASE("DEC-03 single-outlet intensity regression") {
    const double flowLh = 240.0;
    const double radiusM = 3.5;

    const double i360 = computeSingleOutletIntensityMmh(flowLh, radiusM, 360.0);
    const double i180 = computeSingleOutletIntensityMmh(flowLh, radiusM, 180.0);
    const double i90 = computeSingleOutletIntensityMmh(flowLh, radiusM, 90.0);

    const double expectedFull = flowLh / (std::numbers::pi * radiusM * radiusM);
    CHECK_NEAR(i360, expectedFull, 1e-9);
    // Variable outlet: halving arc doubles intensity.
    CHECK_NEAR(i180, 2.0 * i360, 1e-9);
    CHECK_NEAR(i90, 4.0 * i360, 1e-9);
    // Matched outlet: flow scales proportionally with arc so intensity is constant.
    CHECK_NEAR(computeSingleOutletIntensityMmh(flowLh * 0.25, radiusM, 90.0),
               i360, 1e-9);
    // Guard invalid inputs.
    CHECK_NEAR(computeSingleOutletIntensityMmh(0.0, radiusM, 90.0), 0.0, 1e-12);
    CHECK_NEAR(computeSingleOutletIntensityMmh(flowLh, -1.0, 90.0), 0.0, 1e-12);
    CHECK_NEAR(computeSingleOutletIntensityMmh(flowLh, radiusM, 0.0), 0.0, 1e-12);
}

TEST_CASE("CurveFit low-R^2 warning text uses the display decimal separator") {
    const DisplayNumberFormat saved = displayNumberFormat();
    setDisplayNumberFormat(makeDisplayNumberFormat(','));
    auto fitter = createCurveFitter();
    std::vector<DataPoint> scattered = {{1.0, 1.0}, {2.0, 100.0}, {3.0, 1.0}, {4.0, 1.0}};
    auto res = fitter->fitOutletRadius(scattered);
    setDisplayNumberFormat(saved);
    REQUIRE(res.ok());
    REQUIRE(res.value->lowRSquaredWarning);
    const std::string& msg = res.value->warningMessage;
    CHECK(msg.find("< 0,90)") != std::string::npos);
    CHECK(msg.find('.') == std::string::npos || msg.find("Verify input data points.") != std::string::npos);
    CHECK(msg.find("0.9") == std::string::npos);
}
