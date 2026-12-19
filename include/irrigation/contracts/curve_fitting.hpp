// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class CurveFitKind {
    OutletFlow,               // Q = K * H^n  (constant fallback n = 0 when r^2 < 0.90)
    OutletRadius,             // R = K_r * H^n_r (constant fallback n_r = 0 when r^2 < 0.90)
    ValveHeadlossPower,       // H = K * Q^n
    ValveHeadlossWithIntercept,  // H = K * Q^n + C
    PumpHeadFlow              // H = A * Q^2 + B * Q + C
};

struct DataPoint {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const DataPoint& other) const = default;
};

struct CurveFitResult {
    CurveFitKind kind = CurveFitKind::OutletFlow;
    // For power curves: coeffA = K, coeffB = n, coeffC = C (0 when unused).
    // For pump quadratic: coeffA = A, coeffB = B, coeffC = C.
    double coeffA = 0.0;
    double coeffB = 0.0;
    double coeffC = 0.0;
    double rSquared = 0.0;
    bool usedConstantFallback = false;
    bool lowRSquaredWarning = false;
    std::string warningMessage;
    int validPointCount = 0;

    bool operator==(const CurveFitResult& other) const = default;
};

class ICurveFitter {
public:
    virtual ~ICurveFitter() = default;

    [[nodiscard]] virtual Result<CurveFitResult> fitOutletFlow(
        const std::vector<DataPoint>& points) const = 0;

    [[nodiscard]] virtual Result<CurveFitResult> fitOutletRadius(
        const std::vector<DataPoint>& points) const = 0;

    [[nodiscard]] virtual Result<CurveFitResult> fitHeadloss(
        const std::vector<DataPoint>& points,
        bool includeIntercept) const = 0;

    [[nodiscard]] virtual Result<CurveFitResult> fitPumpCurve(
        const std::vector<DataPoint>& points) const = 0;
};

[[nodiscard]] std::unique_ptr<ICurveFitter> createCurveFitter();

// Single-outlet application intensity (mm/h) from SI inputs (L/h, m, deg).
// Hypothesis per DEC-03 / REF-VER-02 (UNVERIFIED_AGAINST_REFERENCE):
// I = Q / (pi * R^2 * (theta / 360)).
// Do not expose as a user-facing compatibility setting.
[[nodiscard]] double computeSingleOutletIntensityMmh(
    double flowLh,
    double radiusM,
    double arcDeg);

}  // namespace irrigation::core
