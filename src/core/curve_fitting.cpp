// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/number_format.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace irrigation::core {

namespace {

constexpr double kMinRSquaredForOk = 0.90;
constexpr double kMaxFlatFallbackCv = 0.05;
constexpr double kDuplicateXTolerance = 1e-12;
constexpr double kMaxInterceptEpsilon = 1e-9;
constexpr double kZeroThreshold = 1e-30;
constexpr double kSingularPivotThreshold = 1e-12;
constexpr int kInterceptGridSteps = 200;
constexpr int kGoldenSectionIterations = 80;

// Validate points and filter out exact (0, 0) pairs.
// Rejects non-finite values, negative values, single-column zeros (after ignoring (0, 0)),
// duplicate x values, and fewer than 3 valid positive points.
Result<std::vector<DataPoint>> sanitizePoints(const std::vector<DataPoint>& rawPoints,
                                               bool allowShutoffZeroX = false) {
    std::vector<DataPoint> valid;
    valid.reserve(rawPoints.size());

    for (std::size_t i = 0; i < rawPoints.size(); ++i) {
        const DataPoint& p = rawPoints[i];
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            return Result<std::vector<DataPoint>>::failure(
                ErrorCode::InvalidArgument,
                "Curve fitting input contains non-finite value at index " +
                    std::to_string(i) + ".");
        }
        // Ignore exact (0, 0) pairs.
        if (p.x == 0.0 && p.y == 0.0) {
            continue;
        }
        if (p.x < 0.0 || p.y < 0.0) {
            return Result<std::vector<DataPoint>>::failure(
                ErrorCode::InvalidArgument,
                "Curve fitting input contains negative value at index " +
                    std::to_string(i) + ".");
        }
        const bool invalidX = allowShutoffZeroX ? (p.x < 0.0) : (p.x <= 0.0);
        if (invalidX || p.y <= 0.0) {
            return Result<std::vector<DataPoint>>::failure(
                ErrorCode::InvalidArgument,
                "Curve fitting input contains single-column zero at index " +
                    std::to_string(i) + ".");
        }
        valid.push_back(p);
    }

    if (valid.size() < 3) {
        return Result<std::vector<DataPoint>>::failure(
            ErrorCode::InvalidArgument,
            "Curve fitting requires at least 3 valid positive data points (got " +
                std::to_string(valid.size()) + ").");
    }

    // Check duplicate x values.
    std::vector<double> xs;
    xs.reserve(valid.size());
    for (const auto& p : valid) {
        xs.push_back(p.x);
    }
    std::sort(xs.begin(), xs.end());
    for (std::size_t i = 1; i < xs.size(); ++i) {
        if (std::abs(xs[i] - xs[i - 1]) <= kDuplicateXTolerance) {
            return Result<std::vector<DataPoint>>::failure(
                ErrorCode::InvalidArgument,
                "Curve fitting input contains duplicate x values.");
        }
    }

    return Result<std::vector<DataPoint>>::success(std::move(valid));
}

double computeRSquared(const std::vector<DataPoint>& points,
                       const std::vector<double>& yHats,
                       double* outSse = nullptr) {
    const double n = static_cast<double>(points.size());
    double sumY = 0.0;
    for (const auto& p : points) {
        sumY += p.y;
    }
    const double meanY = sumY / n;

    double sst = 0.0;
    double sse = 0.0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const double dt = points[i].y - meanY;
        const double de = points[i].y - yHats[i];
        sst += dt * dt;
        sse += de * de;
    }

    if (outSse != nullptr) {
        *outSse = sse;
    }

    if (sst <= kZeroThreshold) {
        return (sse <= kZeroThreshold) ? 1.0 : 0.0;
    }
    return 1.0 - (sse / sst);
}

struct PowerFit {
    double k = 0.0;
    double n = 0.0;
    double sse = std::numeric_limits<double>::infinity();
    double rSquared = -std::numeric_limits<double>::infinity();
    bool valid = false;
};

// OLS in log-log space for (y - intercept) = K * x^n, evaluated in original y-space.
PowerFit fitPowerWithFixedIntercept(const std::vector<DataPoint>& points,
                                    double intercept) {
    PowerFit out;
    const std::size_t count = points.size();
    const double nd = static_cast<double>(count);

    double sumLx = 0.0;
    double sumLy = 0.0;
    std::vector<double> lxs(count);
    std::vector<double> lys(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double yShifted = points[i].y - intercept;
        if (!(yShifted > 0.0) || !std::isfinite(yShifted)) {
            return out;
        }
        lxs[i] = std::log(points[i].x);
        lys[i] = std::log(yShifted);
        sumLx += lxs[i];
        sumLy += lys[i];
    }

    const double meanLx = sumLx / nd;
    const double meanLy = sumLy / nd;

    double sxx = 0.0;
    double sxy = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        const double dx = lxs[i] - meanLx;
        const double dy = lys[i] - meanLy;
        sxx += dx * dx;
        sxy += dx * dy;
    }

    if (!(sxx > kZeroThreshold) || !std::isfinite(sxx) || !std::isfinite(sxy)) {
        return out;
    }

    const double m = sxy / sxx;
    const double b = meanLy - m * meanLx;
    const double k = std::exp(b);
    if (!std::isfinite(m) || !std::isfinite(k)) {
        return out;
    }

    std::vector<double> yHats(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double pred = k * std::pow(points[i].x, m) + intercept;
        if (!std::isfinite(pred)) {
            return out;
        }
        yHats[i] = pred;
    }

    double sse = 0.0;
    const double r2 = computeRSquared(points, yHats, &sse);
    if (!std::isfinite(sse) || !std::isfinite(r2)) {
        return out;
    }

    out.k = k;
    out.n = m;
    out.sse = sse;
    out.rSquared = r2;
    out.valid = true;
    return out;
}

std::string buildLowRSquaredWarning(const char* curveLabel, double rSquared) {
    // User-facing text: numbers use the display decimal separator.
    return std::string(curveLabel) + " fit has low R^2 (" + formatDisplaySignificant(rSquared, 3) +
           " < " + formatDisplayFixed(kMinRSquaredForOk, 2) + "). Verify input data points.";
}

void maybeSetLowRSquaredWarning(CurveFitResult& res, const char* curveLabel) {
    if (res.rSquared < kMinRSquaredForOk) {
        res.lowRSquaredWarning = true;
        res.warningMessage = buildLowRSquaredWarning(curveLabel, res.rSquared);
    }
}

Result<CurveFitResult> fitOutletPowerWithFallback(const std::vector<DataPoint>& rawPoints,
                                                  CurveFitKind kind,
                                                  const char* label) {
    auto sanitized = sanitizePoints(rawPoints);
    if (!sanitized.ok()) {
        return Result<CurveFitResult>::failure(sanitized.error, sanitized.message);
    }
    const auto& points = *sanitized.value;

    // Exact constant dataset (SST ~= 0) directly uses horizontal constant fallback (n = 0).
    double sumYAll = 0.0;
    for (const auto& p : points) {
        sumYAll += p.y;
    }
    const double meanYAll = sumYAll / static_cast<double>(points.size());
    double sstAll = 0.0;
    for (const auto& p : points) {
        const double d = p.y - meanYAll;
        sstAll += d * d;
    }
    if (sstAll <= kZeroThreshold) {
        CurveFitResult constRes;
        constRes.kind = kind;
        constRes.coeffA = meanYAll;
        constRes.coeffB = 0.0;
        constRes.coeffC = 0.0;
        constRes.rSquared = 1.0;
        constRes.usedConstantFallback = true;
        constRes.validPointCount = static_cast<int>(points.size());
        return Result<CurveFitResult>::success(std::move(constRes));
    }

    const PowerFit pf = fitPowerWithFixedIntercept(points, 0.0);
    if (!pf.valid) {
        return Result<CurveFitResult>::failure(
            ErrorCode::InvalidArgument,
            std::string("Unable to fit power curve for ") + label + ".");
    }

    CurveFitResult res;
    res.kind = kind;
    res.coeffA = pf.k;
    res.coeffB = pf.n;
    res.coeffC = 0.0;
    res.rSquared = pf.rSquared;
    res.usedConstantFallback = false;
    res.validPointCount = static_cast<int>(points.size());

    if (pf.rSquared < kMinRSquaredForOk) {
        double sumY = 0.0;
        for (const auto& p : points) {
            sumY += p.y;
        }
        const double meanY = sumY / static_cast<double>(points.size());
        // The centred R^2 of a horizontal line is identically 0, so the line could never beat
        // the 90% bar. Per METHODS 2.3 item 5 the horizontal fit uses an uncentred metric:
        // R^2_line = 1 - sum((y - Ybar)^2) / sum(y^2).
        double sseLine = 0.0;
        double sumSq = 0.0;
        for (const auto& p : points) {
            const double d = p.y - meanY;
            sseLine += d * d;
            sumSq += p.y * p.y;
        }
        const double constR2 = (sumSq > kZeroThreshold) ? 1.0 - sseLine / sumSq : 0.0;

        // D-R2-4: a flat (n = 0) result is only legitimate for a pressure-compensating
        // emitter, i.e. when the flows are constant within 5 % (population CV).
        double varSum = 0.0;
        for (const auto& p : points) {
            const double d = p.y - meanY;
            varSum += d * d;
        }
        const double cv = (meanY != 0.0)
                              ? std::sqrt(varSum / static_cast<double>(points.size())) / std::fabs(meanY)
                              : std::numeric_limits<double>::infinity();
        const bool flatEnough = cv <= kMaxFlatFallbackCv;
        if (flatEnough && (constR2 > kMinRSquaredForOk || constR2 > pf.rSquared)) {
            res.coeffA = meanY;
            res.coeffB = 0.0;
            res.coeffC = 0.0;
            res.rSquared = constR2;
            res.usedConstantFallback = true;
        }
    }

    maybeSetLowRSquaredWarning(res, label);
    return Result<CurveFitResult>::success(std::move(res));
}

// Golden-section minimization of SSE(C) over [lo, hi].
PowerFit goldenSectionSearchIntercept(const std::vector<DataPoint>& points,
                                      double lo,
                                      double hi,
                                      double& outBestC) {
    static const double kInvPhi = (std::sqrt(5.0) - 1.0) / 2.0;

    auto eval = [&](double c) -> PowerFit {
        return fitPowerWithFixedIntercept(points, c);
    };

    double a = lo;
    double b = hi;
    double c = b - kInvPhi * (b - a);
    double d = a + kInvPhi * (b - a);
    PowerFit fc = eval(c);
    PowerFit fd = eval(d);

    auto sseOf = [](const PowerFit& pf) -> double {
        return pf.valid ? pf.sse : std::numeric_limits<double>::infinity();
    };

    for (int iter = 0; iter < kGoldenSectionIterations; ++iter) {
        if (sseOf(fc) <= sseOf(fd)) {
            b = d;
            d = c;
            fd = fc;
            c = b - kInvPhi * (b - a);
            fc = eval(c);
        } else {
            a = c;
            c = d;
            fc = fd;
            d = a + kInvPhi * (b - a);
            fd = eval(d);
        }
    }

    const double mid = 0.5 * (a + b);
    PowerFit fmid = eval(mid);

    // Pick best among endpoints, interior probes, and midpoint.
    outBestC = mid;
    PowerFit best = fmid;
    auto consider = [&](double candC, const PowerFit& candFit) {
        if (candFit.valid && (!best.valid || candFit.sse < best.sse)) {
            best = candFit;
            outBestC = candC;
        }
    };
    consider(lo, eval(lo));
    consider(c, fc);
    consider(d, fd);
    consider(hi, eval(hi));
    return best;
}

bool solveLinear3x3(std::array<std::array<double, 3>, 3> a,
                    std::array<double, 3> b,
                    std::array<double, 3>& outX) {
    for (int col = 0; col < 3; ++col) {
        int pivotRow = col;
        double maxAbs = std::abs(a[col][col]);
        for (int row = col + 1; row < 3; ++row) {
            const double val = std::abs(a[row][col]);
            if (val > maxAbs) {
                maxAbs = val;
                pivotRow = row;
            }
        }
        if (!(maxAbs > kSingularPivotThreshold) || !std::isfinite(maxAbs)) {
            return false;
        }
        if (pivotRow != col) {
            std::swap(a[col], a[pivotRow]);
            std::swap(b[col], b[pivotRow]);
        }

        const double pivot = a[col][col];
        for (int row = col + 1; row < 3; ++row) {
            const double factor = a[row][col] / pivot;
            a[row][col] = 0.0;
            for (int k = col + 1; k < 3; ++k) {
                a[row][k] -= factor * a[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    for (int row = 2; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < 3; ++k) {
            sum -= a[row][k] * outX[k];
        }
        outX[row] = sum / a[row][row];
        if (!std::isfinite(outX[row])) {
            return false;
        }
    }
    return true;
}

class CurveFitter final : public ICurveFitter {
public:
    Result<CurveFitResult> fitOutletFlow(
        const std::vector<DataPoint>& points) const override {
        return fitOutletPowerWithFallback(points, CurveFitKind::OutletFlow,
                                          "Outlet flow");
    }

    Result<CurveFitResult> fitOutletRadius(
        const std::vector<DataPoint>& points) const override {
        return fitOutletPowerWithFallback(points, CurveFitKind::OutletRadius,
                                          "Outlet radius");
    }

    Result<CurveFitResult> fitHeadloss(
        const std::vector<DataPoint>& rawPoints,
        bool includeIntercept) const override {
        auto sanitized = sanitizePoints(rawPoints);
        if (!sanitized.ok()) {
            return Result<CurveFitResult>::failure(sanitized.error, sanitized.message);
        }
        const auto& points = *sanitized.value;

        if (!includeIntercept) {
            const PowerFit pf = fitPowerWithFixedIntercept(points, 0.0);
            if (!pf.valid) {
                return Result<CurveFitResult>::failure(
                    ErrorCode::InvalidArgument,
                    "Unable to fit power headloss curve.");
            }
            CurveFitResult res;
            res.kind = CurveFitKind::ValveHeadlossPower;
            res.coeffA = pf.k;
            res.coeffB = pf.n;
            res.coeffC = 0.0;
            res.rSquared = pf.rSquared;
            res.validPointCount = static_cast<int>(points.size());
            maybeSetLowRSquaredWarning(res, "Headloss");
            return Result<CurveFitResult>::success(std::move(res));
        }

        // H = K * Q^n + C, with C in [0, min(H_i) - 1e-9).
        double minY = points.front().y;
        for (const auto& p : points) {
            minY = std::min(minY, p.y);
        }
        const double maxC = std::max(0.0, minY - kMaxInterceptEpsilon);

        double bestC = 0.0;
        PowerFit bestFit = fitPowerWithFixedIntercept(points, 0.0);

        if (maxC > 0.0) {
            // Coarse grid scan across [0, maxC].
            double gridBestC = 0.0;
            int gridBestIdx = 0;
            double gridBestSse = bestFit.valid ? bestFit.sse
                                               : std::numeric_limits<double>::infinity();
            const double step = maxC / static_cast<double>(kInterceptGridSteps);
            for (int i = 1; i <= kInterceptGridSteps; ++i) {
                const double candC = (i == kInterceptGridSteps)
                                         ? maxC * (1.0 - 1e-12)
                                         : step * static_cast<double>(i);
                if (candC >= minY) {
                    continue;
                }
                const PowerFit pf = fitPowerWithFixedIntercept(points, candC);
                if (pf.valid && pf.sse < gridBestSse) {
                    gridBestSse = pf.sse;
                    gridBestC = candC;
                    gridBestIdx = i;
                    bestFit = pf;
                    bestC = candC;
                }
            }

            // Golden-section search around the best grid bracket.
            const int loIdx = std::max(0, gridBestIdx - 1);
            const int hiIdx = std::min(kInterceptGridSteps, gridBestIdx + 1);
            const double bracketLo = step * static_cast<double>(loIdx);
            const double bracketHi =
                (hiIdx == kInterceptGridSteps) ? maxC : step * static_cast<double>(hiIdx);

            double refinedC = gridBestC;
            const PowerFit refined =
                goldenSectionSearchIntercept(points, bracketLo, bracketHi, refinedC);
            if (refined.valid && (!bestFit.valid || refined.sse < bestFit.sse)) {
                bestFit = refined;
                bestC = refinedC;
            }

            // Also polish around C = 0 so analytical C = 0 and small C > 0 datasets
            // converge tightly.
            double zeroPolishC = 0.0;
            const PowerFit zeroPolish =
                goldenSectionSearchIntercept(points, 0.0, step, zeroPolishC);
            if (zeroPolish.valid && (!bestFit.valid || zeroPolish.sse < bestFit.sse)) {
                bestFit = zeroPolish;
                bestC = zeroPolishC;
            }
        }

        if (!bestFit.valid) {
            return Result<CurveFitResult>::failure(
                ErrorCode::InvalidArgument,
                "Unable to fit headloss curve with intercept.");
        }

        CurveFitResult res;
        res.kind = CurveFitKind::ValveHeadlossWithIntercept;
        res.coeffA = bestFit.k;
        res.coeffB = bestFit.n;
        res.coeffC = bestC;
        res.rSquared = bestFit.rSquared;
        res.validPointCount = static_cast<int>(points.size());
        maybeSetLowRSquaredWarning(res, "Headloss with intercept");
        return Result<CurveFitResult>::success(std::move(res));
    }

    Result<CurveFitResult> fitPumpCurve(
        const std::vector<DataPoint>& rawPoints) const override {
        auto sanitized = sanitizePoints(rawPoints, /*allowShutoffZeroX=*/true);
        if (!sanitized.ok()) {
            return Result<CurveFitResult>::failure(sanitized.error, sanitized.message);
        }
        const auto& points = *sanitized.value;

        // Scale x by max(x) for numerical conditioning of normal equations.
        double scale = 0.0;
        for (const auto& p : points) {
            scale = std::max(scale, std::abs(p.x));
        }
        if (!(scale > 0.0) || !std::isfinite(scale)) {
            return Result<CurveFitResult>::failure(
                ErrorCode::InvalidArgument,
                "Pump curve fitting requires positive finite flow values.");
        }

        double s0 = 0.0;
        double s1 = 0.0;
        double s2 = 0.0;
        double s3 = 0.0;
        double s4 = 0.0;
        double t0 = 0.0;
        double t1 = 0.0;
        double t2 = 0.0;

        for (const auto& p : points) {
            const double u = p.x / scale;
            const double u2 = u * u;
            const double u3 = u2 * u;
            const double u4 = u2 * u2;
            s0 += 1.0;
            s1 += u;
            s2 += u2;
            s3 += u3;
            s4 += u4;
            t0 += p.y;
            t1 += u * p.y;
            t2 += u2 * p.y;
        }

        const std::array<std::array<double, 3>, 3> mat = {{
            {s4, s3, s2},
            {s3, s2, s1},
            {s2, s1, s0},
        }};
        const std::array<double, 3> rhs = {t2, t1, t0};
        std::array<double, 3> coeffs{};

        if (!solveLinear3x3(mat, rhs, coeffs)) {
            return Result<CurveFitResult>::failure(
                ErrorCode::InvalidArgument,
                "Pump curve normal equations matrix is singular.");
        }

        const double coeffA = coeffs[0] / (scale * scale);
        const double coeffB = coeffs[1] / scale;
        const double coeffC = coeffs[2];
        if (!std::isfinite(coeffA) || !std::isfinite(coeffB) || !std::isfinite(coeffC)) {
            return Result<CurveFitResult>::failure(
                ErrorCode::InvalidArgument,
                "Pump curve fit produced non-finite coefficients.");
        }

        std::vector<double> yHats(points.size());
        for (std::size_t i = 0; i < points.size(); ++i) {
            const double q = points[i].x;
            yHats[i] = coeffA * q * q + coeffB * q + coeffC;
        }

        CurveFitResult res;
        res.kind = CurveFitKind::PumpHeadFlow;
        res.coeffA = coeffA;
        res.coeffB = coeffB;
        res.coeffC = coeffC;
        res.rSquared = computeRSquared(points, yHats);
        res.validPointCount = static_cast<int>(points.size());
        maybeSetLowRSquaredWarning(res, "Pump head-flow");
        return Result<CurveFitResult>::success(std::move(res));
    }
};

}  // namespace

std::unique_ptr<ICurveFitter> createCurveFitter() {
    return std::make_unique<CurveFitter>();
}

double computeSingleOutletIntensityMmh(double flowLh, double radiusM, double arcDeg) {
    if (!std::isfinite(flowLh) || !std::isfinite(radiusM) || !std::isfinite(arcDeg) ||
        flowLh <= 0.0 || radiusM <= 0.0 || arcDeg <= 0.0) {
        return 0.0;
    }
    const double areaM2 = std::numbers::pi * radiusM * radiusM * (arcDeg / 360.0);
    return flowLh / areaM2;
}

}  // namespace irrigation::core
