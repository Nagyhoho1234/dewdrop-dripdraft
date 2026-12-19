// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

// Pure Qt-independent hydraulic component equations and pipe-sizing helpers.
// Provisional numerical hypotheses marked UNVERIFIED_AGAINST_REFERENCE are
// isolated here per docs/DECISIONS.md and must NOT be exposed as user-facing
// compatibility settings.

// Fluid velocity (m/s) for volumetric flow (m^3/s) and internal diameter (mm).
[[nodiscard]] double computePipeVelocityMs(
    double flowM3s,
    double actualDiameterMm);

// Standard SI Hazen-Williams friction headloss magnitude (m):
//   h_f = 10.674 * L * |Q|^1.852 * C^-1.852 * d^-4.8704
// where L and d are in meters, Q is in m^3/s, and C > 0.
// Hypothesis per DEC-02 / REF-VER-01 (UNVERIFIED_AGAINST_REFERENCE).
[[nodiscard]] double computeHazenWilliamsHeadlossM(
    double flowM3s,
    double lengthM,
    double actualDiameterMm,
    double roughnessC);

// Linearly interpolated smooth-pipe Hazen-Williams roughness C from the
// documented table (13 mm -> 137.2 up to 300 mm -> 150.0, clamped at ends).
// Hypothesis per DEC-06 / REF-VER-04 (UNVERIFIED_AGAINST_REFERENCE).
[[nodiscard]] double interpolateSmoothPipeRoughnessC(
    double equivDiameterMm);

// Outlet connector (riser) total head change (m) from lateral node to nozzle:
//   dH_riser = h_f_equiv(Q, hlEquivLengthM, equivLengthDiameterMm, C_smooth)
//              + heightAboveGroundM
// Hypothesis per DEC-06 / REF-VER-04 (UNVERIFIED_AGAINST_REFERENCE).
[[nodiscard]] double computeRiserHeadChangeM(
    double flowM3s,
    const OutletConnectorCatalogItem& riser);

// Control valve / misc hydraulic headloss (m) for flow (m^3/h):
//   H_loss = K * |Q|^n + C
[[nodiscard]] double computeValveHeadlossM(
    double flowM3h,
    double k,
    double n,
    double interceptC);

// Pump head gain (m) for flow (L/s):
//   H_pump = A * Q^2 + B * Q + C
[[nodiscard]] double computePumpHeadGainM(
    double flowLs,
    const PumpCatalogItem& pump);

// Inline PRV evaluation result per FQHelp §2.4.9 & §6.12.3 DES 602 (lines 27594-27600):
// When upstreamHeadM >= setPressureM + minLossM, regulates downstreamHeadM = setPressureM.
// When upstreamHeadM < setPressureM + minLossM, emits DES 602 warning and leaves
// pressure unadjusted (downstreamHeadM = upstreamHeadM, headlossM = 0.0).
struct PrvEvaluation {
    double downstreamHeadM = 0.0;
    double headlossM = 0.0;
    bool passiveFullyOpen = false;
    bool warning = false;
    std::string warningMessage;

    bool operator==(const PrvEvaluation& other) const = default;
};

[[nodiscard]] PrvEvaluation evaluateInlinePrv(
    double upstreamHeadM,
    double setPressureM,
    double flowM3h,
    const OtherHydraulicCatalogItem& prvItem);

// Outlet pressure/flow variation percentage per IRRICAD Standalone Tutorials
// Fig 4-2 (page_0016_fig_01.png), Fig 4-10 (page_0023_fig_01.png), and lines
// 2017-2019 / 2191-2193:
//   variationPct = (maxValue - minValue) / maxValue * 100.0
// Returns 0.0 for non-finite inputs, maxValue <= 0.0, or maxValue < minValue.
[[nodiscard]] double computeOutletVariationPct(
    double minValue,
    double maxValue);

// Per-outlet allowable operating pressure envelope (DEC-05).
// - DemandPoint: nominal * (1 - tolBelow/100) .. nominal * (1 + tolAbove/100)
// - Pressure-compensating nozzle (n == 0): catalog [minPressureM, maxPressureM];
//   a limit <= 0 is unspecified (min -> 0, max -> +infinity, i.e. no ceiling)
// - Power-law nozzle (n > 0): nominal * (1 - flowTolBelow/100)^(1/n) ..
//                             nominal * (1 + flowTolAbove/100)^(1/n)
struct OutletAllowableWindow {
    double nominalPressureM = 0.0;
    double minAllowablePressureM = 0.0;
    double maxAllowablePressureM = 0.0;
    bool isPressureCompensating = false;
    bool isDemandPoint = false;
    bool valid = false;

    bool operator==(const OutletAllowableWindow& other) const = default;
};

[[nodiscard]] OutletAllowableWindow computeOutletAllowableWindow(
    const OutletEntity& outlet,
    const OutletCatalogItem& outletCat,
    const NozzleCatalogItem* nozzleCat);

// Worst-case normalized deviation relative to an outlet's own target/allowable
// interval (DEC-05):
// - 0.0 at nominalPressureM
// - [0.0, 1.0) strictly inside [minAllowable, maxAllowable]
// - 1.0 exactly on minAllowable or maxAllowable
// - > 1.0 outside [minAllowable, maxAllowable]
// For PC nozzles (n == 0) where nominal lies outside [min, max], falls back
// to distance from the interval midpoint normalized by half-span.
[[nodiscard]] double computeOutletNormalizedDeviation(
    double actualPressureM,
    const OutletAllowableWindow& window);

// Unregulated downstream outlet observation for least-squares valve pressure.
struct UnregulatedOutletDrop {
    EntityId outletId = kInvalidEntityId;
    double nominalPressureM = 0.0;
    double headDropFromValveM = 0.0;

    bool operator==(const UnregulatedOutletDrop& other) const = default;
};

// Required downstream control valve pressure (m) via unweighted least squares
// over unregulated downstream outlets (excluding PRV-regulated branches):
//   H_req,valve,DS = (1 / |U|) * sum_{i in U}(H_nom,i + dH_valve->i)
// Returns std::nullopt if unregulatedOutlets is empty.
// Hypothesis per DEC-04 / REF-VER-03 (UNVERIFIED_AGAINST_REFERENCE).
[[nodiscard]] std::optional<double> computeRequiredValvePressureLs(
    const std::vector<UnregulatedOutletDrop>& unregulatedOutlets);

// Effective catalog unit price under the active pricing basis (DEC-11):
// - Wholesale: wholesaleCost * (1 + wholesaleMarginPct / 100)
// - Retail:    retailPrice * (1 - retailDiscountPct / 100)
// - Multiplier: supplier base price * product(enabled mult A..D) *
//               (1 - retailDiscountPct / 100)
[[nodiscard]] double computeEffectiveCatalogUnitPrice(
    const CatalogItemBase& item,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers);

// Deterministic velocity-based pipe selection result (DEC-07).
// Among hydraulically equivalent eligible candidates with v <= maxVelocityMs
// (smallest sufficient actual internal diameter), ranks deterministically by:
//   1. Lowest effective unit price under the active pricing basis.
//   2. Lowest sufficient allowable-pressure class (>= requiredWorkingPressureM
//      when > 0; otherwise lowest allowablePressureM).
//   3. Stable lexicographical CatalogItemId.
// Catalog sortOrder MUST NOT affect selection.
struct PipeSelectionResult {
    bool found = false;
    bool exceedsMaxVelocity = false;
    CatalogItemId pipeId;
    double velocityMs = 0.0;
    double effectiveUnitPrice = 0.0;
    double allowablePressureM = 0.0;
    std::string diagnosticMessage;

    bool operator==(const PipeSelectionResult& other) const = default;
};

[[nodiscard]] PipeSelectionResult selectPipeByVelocity(
    double flowM3s,
    double maxVelocityMs,
    double requiredWorkingPressureM,
    const std::vector<PipeCatalogItem>& eligibleCandidates,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers);

// M13 (REQ-DOM-050, REQ-CALC-010): Nominal Specific Discharge Rate (L/h per 100 m):
//   Nominal SDR = (100.0 / spacingM) * emitterFlowLh
[[nodiscard]] double computeTapeNominalSdrLphPer100m(
    double emitterFlowLh,
    double spacingM);

// M13 (REQ-CALC-010): Emitter-by-emitter variable-flow tape/dripline solver result.
struct TapeLateralSolution {
    TapeHydraulicResult result;
    bool warning = false;
    std::string warningMessage;

    bool operator==(const TapeLateralSolution& other) const = default;
};

[[nodiscard]] TapeLateralSolution solveTapeLateralIteration(
    const TapeCatalogItem& tapeCat,
    double inletHeadM,
    const std::vector<Point3D>& vertices3d,
    int maxIterations = 200);

}  // namespace irrigation::core
