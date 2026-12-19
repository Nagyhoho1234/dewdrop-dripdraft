// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/hydraulics_models.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace irrigation::core {

namespace {

struct RoughnessPoint {
    double diameterMm;
    double roughnessC;
};

// Verbatim smooth-pipe Hazen-Williams roughness table from FQHelp Appendix C §6.4
// (lines 24742–24796; DEC-06 / REF-VER-04).
constexpr std::array<RoughnessPoint, 15> kSmoothPipeRoughnessTable{{
    {13.0, 137.2},
    {16.0, 137.8},
    {19.0, 138.8},
    {25.0, 140.0},
    {32.0, 141.2},
    {40.0, 143.0},
    {50.0, 144.4},
    {65.0, 146.0},
    {80.0, 147.2},
    {100.0, 148.0},
    {125.0, 148.6},
    {155.0, 149.0},
    {190.0, 149.3},
    {225.0, 149.5},
    {300.0, 150.0},
}};

constexpr double kDiamMatchTolMm = 1e-6;
constexpr double kPriceTieTol = 1e-9;
constexpr double kPressureTieTolM = 1e-9;
constexpr double kVelocityTolMs = 1e-12;

const SupplierMultiplierEntry* findSupplier(
    const std::vector<SupplierMultiplierEntry>& suppliers,
    const std::string& supplierCode) {
    for (const auto& sup : suppliers) {
        if (sup.supplierCode == supplierCode) {
            return &sup;
        }
    }
    return nullptr;
}

}  // namespace

double computePipeVelocityMs(double flowM3s, double actualDiameterMm) {
    if (!std::isfinite(flowM3s) || !std::isfinite(actualDiameterMm) ||
        actualDiameterMm <= 0.0) {
        return 0.0;
    }
    const double diameterM = actualDiameterMm * 1e-3;
    const double areaM2 = 0.25 * std::numbers::pi * diameterM * diameterM;
    if (areaM2 <= 0.0) {
        return 0.0;
    }
    return std::abs(flowM3s) / areaM2;
}

double computeHazenWilliamsHeadlossM(
    double flowM3s,
    double lengthM,
    double actualDiameterMm,
    double roughnessC) {
    if (!std::isfinite(flowM3s) || !std::isfinite(lengthM) ||
        !std::isfinite(actualDiameterMm) || !std::isfinite(roughnessC)) {
        return 0.0;
    }
    if (flowM3s == 0.0 || lengthM <= 0.0 || actualDiameterMm <= 0.0 ||
        roughnessC <= 0.0) {
        return 0.0;
    }
    const double diameterM = actualDiameterMm * 1e-3;
    const double absQ = std::abs(flowM3s);
    return 10.674 * lengthM * std::pow(absQ, 1.852) *
           std::pow(roughnessC, -1.852) * std::pow(diameterM, -4.8704);
}

double interpolateSmoothPipeRoughnessC(double equivDiameterMm) {
    if (!std::isfinite(equivDiameterMm) ||
        equivDiameterMm <= kSmoothPipeRoughnessTable.front().diameterMm) {
        return kSmoothPipeRoughnessTable.front().roughnessC;
    }
    if (equivDiameterMm >= kSmoothPipeRoughnessTable.back().diameterMm) {
        return kSmoothPipeRoughnessTable.back().roughnessC;
    }
    for (std::size_t i = 0; i + 1 < kSmoothPipeRoughnessTable.size(); ++i) {
        const auto& lo = kSmoothPipeRoughnessTable[i];
        const auto& hi = kSmoothPipeRoughnessTable[i + 1];
        if (equivDiameterMm >= lo.diameterMm && equivDiameterMm <= hi.diameterMm) {
            const double t =
                (equivDiameterMm - lo.diameterMm) / (hi.diameterMm - lo.diameterMm);
            return lo.roughnessC + t * (hi.roughnessC - lo.roughnessC);
        }
    }
    return kSmoothPipeRoughnessTable.back().roughnessC;
}

double computeRiserHeadChangeM(
    double flowM3s,
    const OutletConnectorCatalogItem& riser) {
    const double cSmooth = interpolateSmoothPipeRoughnessC(riser.equivLengthDiameterMm);
    const double hf = computeHazenWilliamsHeadlossM(
        flowM3s, riser.hlEquivLengthM, riser.equivLengthDiameterMm, cSmooth);
    return hf + riser.heightAboveGroundM;
}

double computeValveHeadlossM(
    double flowM3h,
    double k,
    double n,
    double interceptC) {
    if (!std::isfinite(flowM3h) || !std::isfinite(k) || !std::isfinite(n) ||
        !std::isfinite(interceptC)) {
        return 0.0;
    }
    const double absQ = std::abs(flowM3h);
    if (absQ == 0.0) {
        return 0.0;
    }
    return k * std::pow(absQ, n) + interceptC;
}

double computePumpHeadGainM(
    double flowLs,
    const PumpCatalogItem& pump) {
    if (!std::isfinite(flowLs)) {
        return 0.0;
    }
    return pump.curveA * flowLs * flowLs + pump.curveB * flowLs + pump.curveC;
}

PrvEvaluation evaluateInlinePrv(
    double upstreamHeadM,
    double setPressureM,
    double flowM3h,
    const OtherHydraulicCatalogItem& prvItem) {
    PrvEvaluation eval;
    // At zero flow, computeValveHeadlossM returns 0.0, but an inline PRV still
    // requires its minimum static pressure differential (headlossIntercept) to
    // regulate (REF-VER-06 / FQHelp §6.12.3 DES 602).
    const double absQ = std::abs(flowM3h);
    const double minLossM =
        (absQ == 0.0)
            ? (std::isfinite(prvItem.headlossIntercept)
                   ? std::max(0.0, prvItem.headlossIntercept)
                   : 0.0)
            : computeValveHeadlossM(
                  flowM3h,
                  prvItem.headlossConstant,
                  prvItem.headlossIndex,
                  prvItem.headlossIntercept);

    if (upstreamHeadM >= setPressureM + minLossM) {
        eval.downstreamHeadM = setPressureM;
        eval.headlossM = upstreamHeadM - setPressureM;
        eval.passiveFullyOpen = false;
        eval.warning = false;
    } else {
        // FQHelp §6.12.3 DES 602 (lines 27594-27600):
        // "Pressure too low to operate PRV. No adjustments made. ...
        // When this problem occurs, the pressures throughout the zone are not adjusted."
        eval.downstreamHeadM = upstreamHeadM;
        eval.headlossM = 0.0;
        eval.passiveFullyOpen = true;
        eval.warning = true;
        eval.warningMessage =
            "DES 602: Pressure too low to operate PRV. No adjustments made.";
    }
    return eval;
}

double computeOutletVariationPct(double minValue, double maxValue) {
    if (!std::isfinite(minValue) || !std::isfinite(maxValue) ||
        maxValue <= 0.0 || maxValue < minValue) {
        return 0.0;
    }
    return (maxValue - minValue) / maxValue * 100.0;
}

OutletAllowableWindow computeOutletAllowableWindow(
    const OutletEntity& outlet,
    const OutletCatalogItem& outletCat,
    const NozzleCatalogItem* nozzleCat) {
    OutletAllowableWindow window;
    const double nominal =
        outlet.targetPressureM > 0.0 ? outlet.targetPressureM : outletCat.defaultPressureM;
    window.nominalPressureM = nominal;

    if (outletCat.arcType == OutletArcType::DemandPoint) {
        window.isDemandPoint = true;
        const double lowFactor =
            std::max(0.0, 1.0 - outletCat.pressureToleranceBelowPct / 100.0);
        const double highFactor =
            std::max(0.0, 1.0 + outletCat.pressureToleranceAbovePct / 100.0);
        window.minAllowablePressureM = nominal * lowFactor;
        window.maxAllowablePressureM = nominal * highFactor;
        window.valid = std::isfinite(nominal) && nominal > 0.0 &&
                       std::isfinite(window.minAllowablePressureM) &&
                       std::isfinite(window.maxAllowablePressureM) &&
                       window.minAllowablePressureM <= window.maxAllowablePressureM;
        return window;
    }

    if (nozzleCat == nullptr) {
        window.valid = false;
        return window;
    }

    if (std::abs(nozzleCat->flowIndex) == 0.0) {
        window.isPressureCompensating = true;
        // Catalog limits <= 0 mean "unspecified" (same convention as the n > 0
        // branch): no lower floor beyond 0 m and no upper ceiling, instead of a
        // degenerate [0, 0] window that flags every operating outlet.
        window.minAllowablePressureM =
            nozzleCat->minPressureM > 0.0 ? nozzleCat->minPressureM : 0.0;
        window.maxAllowablePressureM = nozzleCat->maxPressureM > 0.0
                                           ? nozzleCat->maxPressureM
                                           : std::numeric_limits<double>::infinity();
        window.valid = std::isfinite(window.minAllowablePressureM) &&
                       !std::isnan(window.maxAllowablePressureM) &&
                       window.minAllowablePressureM <= window.maxAllowablePressureM;
        return window;
    }

    if (nozzleCat->flowIndex > 0.0) {
        const double invN = 1.0 / nozzleCat->flowIndex;
        const double lowBase =
            std::max(0.0, 1.0 - outletCat.flowToleranceBelowPct / 100.0);
        const double highBase =
            std::max(0.0, 1.0 + outletCat.flowToleranceAbovePct / 100.0);
        double minAllow = nominal * std::pow(lowBase, invN);
        double maxAllow = nominal * std::pow(highBase, invN);
        // METHODS_AND_ALGORITHMS.md §3.3 #3: intersect flow-tolerance bounds
        // with manufacturer nozzle operating-pressure limits when specified.
        if (nozzleCat->minPressureM > 0.0) {
            minAllow = std::max(minAllow, nozzleCat->minPressureM);
        }
        if (nozzleCat->maxPressureM > 0.0) {
            maxAllow = std::min(maxAllow, nozzleCat->maxPressureM);
        }
        window.minAllowablePressureM = minAllow;
        window.maxAllowablePressureM = maxAllow;
        window.valid = std::isfinite(nominal) && nominal > 0.0 &&
                       std::isfinite(window.minAllowablePressureM) &&
                       std::isfinite(window.maxAllowablePressureM) &&
                       window.minAllowablePressureM <= window.maxAllowablePressureM;
        return window;
    }

    window.valid = false;
    return window;
}

double computeOutletNormalizedDeviation(
    double actualPressureM,
    const OutletAllowableWindow& window) {
    if (!window.valid || !std::isfinite(actualPressureM)) {
        return 0.0;
    }

    const double minP = window.minAllowablePressureM;
    const double maxP = window.maxAllowablePressureM;
    const double fullSpan = maxP - minP;

    if (fullSpan <= 0.0) {
        return std::abs(actualPressureM - minP) / std::max(std::abs(minP), 1.0);
    }

    const bool nominalInside =
        std::isfinite(window.nominalPressureM) &&
        window.nominalPressureM >= minP &&
        window.nominalPressureM <= maxP;

    const double center = (window.isPressureCompensating && !nominalInside)
                              ? 0.5 * (minP + maxP)
                              : (nominalInside ? window.nominalPressureM
                                               : 0.5 * (minP + maxP));

    if (actualPressureM == center) {
        return 0.0;
    }

    if (actualPressureM < center) {
        const double lowerSpan = center - minP;
        if (lowerSpan > 0.0) {
            return (center - actualPressureM) / lowerSpan;
        }
        return 1.0 + (minP - actualPressureM) / fullSpan;
    }

    const double upperSpan = maxP - center;
    if (upperSpan > 0.0) {
        return (actualPressureM - center) / upperSpan;
    }
    return 1.0 + (actualPressureM - maxP) / fullSpan;
}

std::optional<double> computeRequiredValvePressureLs(
    const std::vector<UnregulatedOutletDrop>& unregulatedOutlets) {
    if (unregulatedOutlets.empty()) {
        return std::nullopt;
    }
    double sum = 0.0;
    for (const auto& obs : unregulatedOutlets) {
        sum += obs.nominalPressureM + obs.headDropFromValveM;
    }
    return sum / static_cast<double>(unregulatedOutlets.size());
}

double computeEffectiveCatalogUnitPrice(
    const CatalogItemBase& item,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers) {
    switch (params.defaultPricingType) {
        case PricingType::Wholesale:
            return item.wholesaleCost * (1.0 + params.wholesaleMarginPct / 100.0);
        case PricingType::Retail:
            return item.retailPrice * (1.0 - params.retailDiscountPct / 100.0);
        case PricingType::Multiplier: {
            const SupplierMultiplierEntry* sup =
                findSupplier(suppliers, item.supplierCode);
            if (sup == nullptr) {
                return item.wholesaleCost;
            }
            double price = (sup->basePrice == BasePriceType::Wholesale)
                               ? item.wholesaleCost
                               : item.retailPrice;
            price *= sup->multiplierA;
            if (sup->multiplierBEnabled) {
                price *= sup->multiplierB;
            }
            if (sup->multiplierCEnabled) {
                price *= sup->multiplierC;
            }
            if (sup->multiplierDEnabled) {
                price *= sup->multiplierD;
            }
            if (sup->basePrice == BasePriceType::Retail) {
                price *= (1.0 - params.retailDiscountPct / 100.0);
            }
            return price;
        }
    }
    return item.wholesaleCost;
}

PipeSelectionResult selectPipeByVelocity(
    double flowM3s,
    double maxVelocityMs,
    double requiredWorkingPressureM,
    const std::vector<PipeCatalogItem>& eligibleCandidates,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers) {
    PipeSelectionResult result;

    if (eligibleCandidates.empty()) {
        result.diagnosticMessage = "No eligible pipe candidates available.";
        return result;
    }

    struct CandidateEval {
        const PipeCatalogItem* item = nullptr;
        double velocityMs = 0.0;
        double effectiveUnitPrice = 0.0;
    };

    std::vector<CandidateEval> valid;
    valid.reserve(eligibleCandidates.size());
    for (const auto& pipe : eligibleCandidates) {
        if (!std::isfinite(pipe.actualDiameterMm) || pipe.actualDiameterMm <= 0.0 ||
            !std::isfinite(pipe.roughnessC) || pipe.roughnessC <= 0.0) {
            continue;
        }
        CandidateEval ev;
        ev.item = &pipe;
        ev.velocityMs = computePipeVelocityMs(flowM3s, pipe.actualDiameterMm);
        valid.push_back(ev);
    }

    if (valid.empty()) {
        result.diagnosticMessage =
            "No eligible pipe candidates have positive diameter and roughness.";
        return result;
    }

    std::vector<CandidateEval> withinVelocity;
    double minVelocity = std::numeric_limits<double>::infinity();
    for (const auto& ev : valid) {
        minVelocity = std::min(minVelocity, ev.velocityMs);
        if (ev.velocityMs <= maxVelocityMs + kVelocityTolMs) {
            withinVelocity.push_back(ev);
        }
    }

    if (withinVelocity.empty()) {
        result.found = false;
        result.exceedsMaxVelocity = true;
        result.velocityMs = minVelocity;
        result.diagnosticMessage =
            "Max velocity criteria exceeded: no eligible pipe satisfies "
            "the maximum velocity limit.";
        return result;
    }

    double minDiamMm = std::numeric_limits<double>::infinity();
    for (const auto& ev : withinVelocity) {
        minDiamMm = std::min(minDiamMm, ev.item->actualDiameterMm);
    }

    std::vector<CandidateEval> tied;
    for (auto ev : withinVelocity) {
        if (std::abs(ev.item->actualDiameterMm - minDiamMm) <= kDiamMatchTolMm) {
            ev.effectiveUnitPrice =
                computeEffectiveCatalogUnitPrice(ev.item->base, params, suppliers);
            tied.push_back(ev);
        }
    }

    auto isBetter = [requiredWorkingPressureM](const CandidateEval& a,
                                               const CandidateEval& b) {
        // 1. Lowest effective unit price.
        if (std::abs(a.effectiveUnitPrice - b.effectiveUnitPrice) > kPriceTieTol) {
            return a.effectiveUnitPrice < b.effectiveUnitPrice;
        }
        // 2. Lowest sufficient allowable-pressure class.
        const double pa = a.item->allowablePressureM;
        const double pb = b.item->allowablePressureM;
        if (requiredWorkingPressureM > 0.0) {
            const bool aSufficient = pa + kPressureTieTolM >= requiredWorkingPressureM;
            const bool bSufficient = pb + kPressureTieTolM >= requiredWorkingPressureM;
            if (aSufficient != bSufficient) {
                return aSufficient;
            }
        }
        if (std::abs(pa - pb) > kPressureTieTolM) {
            return pa < pb;
        }
        // 3. Stable lexicographical CatalogItemId.
        return a.item->base.id < b.item->base.id;
    };

    const auto bestIt = std::min_element(tied.begin(), tied.end(), isBetter);
    result.found = true;
    result.exceedsMaxVelocity = false;
    result.pipeId = bestIt->item->base.id;
    result.velocityMs = bestIt->velocityMs;
    result.effectiveUnitPrice = bestIt->effectiveUnitPrice;
    result.allowablePressureM = bestIt->item->allowablePressureM;
    return result;
}

double computeTapeNominalSdrLphPer100m(
    double emitterFlowLh,
    double spacingM) {
    if (!std::isfinite(emitterFlowLh) || !std::isfinite(spacingM) ||
        emitterFlowLh <= 0.0 || spacingM <= 0.0) {
        return 0.0;
    }
    return (100.0 / spacingM) * emitterFlowLh;
}

TapeLateralSolution solveTapeLateralIteration(
    const TapeCatalogItem& tapeCat,
    double inletHeadM,
    const std::vector<Point3D>& vertices3d,
    int maxIterations) {
    TapeLateralSolution sol;
    TapeHydraulicResult& r = sol.result;
    r.inletPressureActualM = inletHeadM;

    if (vertices3d.size() < 2) {
        r.converged = false;
        sol.warning = true;
        sol.warningMessage = "Tape lateral requires at least 2 vertices.";
        return sol;
    }

    // Compute cumulative 2D/3D polyline arc lengths.
    std::vector<double> cum3d;
    cum3d.reserve(vertices3d.size());
    cum3d.push_back(0.0);
    double total2d = 0.0;
    double total3d = 0.0;
    double minZ = vertices3d.front().z;
    double maxZ = vertices3d.front().z;
    for (std::size_t i = 1; i < vertices3d.size(); ++i) {
        const double dx = vertices3d[i].x - vertices3d[i - 1].x;
        const double dy = vertices3d[i].y - vertices3d[i - 1].y;
        const double dz = vertices3d[i].z - vertices3d[i - 1].z;
        const double d2 = std::hypot(dx, dy);
        const double d3 = std::hypot(d2, dz);
        total2d += d2;
        total3d += d3;
        cum3d.push_back(total3d);
        minZ = std::min(minZ, vertices3d[i].z);
        maxZ = std::max(maxZ, vertices3d[i].z);
    }
    r.totalLength2dM = total2d;
    r.totalLength3dM = total3d;

    if (total3d <= 1e-6 || !std::isfinite(inletHeadM) || inletHeadM <= 0.0 ||
        tapeCat.actualDiameterMm <= 0.0 || tapeCat.emitterSpacingM <= 0.0 ||
        tapeCat.emitterConstantK <= 0.0 || tapeCat.emitterIndexN < 0.0) {
        r.converged = false;
        r.totalFlowLs = 0.0;
        sol.warning = true;
        sol.warningMessage = "DES 557: Iterations exceeded - tape probably too long - flow set to 0";
        return sol;
    }

    if (maxIterations <= 0) {
        r.converged = false;
        r.totalFlowLs = 0.0;
        sol.warning = true;
        sol.warningMessage = "DES 557: Iterations exceeded - tape probably too long - flow set to 0";
        return sol;
    }

    const int nEmit = std::max(1, static_cast<int>(std::floor(total3d / tapeCat.emitterSpacingM + 1e-9)));
    r.emitterCount = nEmit;

    // Legacy Tape Factor method (FQHelp §3.8.2): honor useIterationMethod == false
    // and emit an explicit warning recommending upgrading to the Iteration method.
    if (!tapeCat.useIterationMethod) {
        const double dzTotal = vertices3d.back().z - vertices3d.front().z;
        const double slope = (total2d > 1e-6) ? (dzTotal / total2d) : 0.0;
        const bool hasLegacyCoeffs =
            (std::abs(tapeCat.legacyConstant) > 1e-12) ||
            (std::abs(tapeCat.legacyLengthFactor) > 1e-12) ||
            (std::abs(tapeCat.legacyPressureFactor) > 1e-12) ||
            (std::abs(tapeCat.legacySlopeFactor) > 1e-12);
        double qLh = 0.0;
        if (hasLegacyCoeffs) {
            qLh = tapeCat.legacyConstant +
                  tapeCat.legacyLengthFactor * total2d +
                  tapeCat.legacyPressureFactor * inletHeadM +
                  tapeCat.legacySlopeFactor * slope;
            if (!std::isfinite(qLh) || qLh < 0.0) {
                qLh = 0.0;
            }
        } else {
            double sdr = tapeCat.nominalSdrLphPer100m;
            if (sdr <= 0.0) {
                const double qEmitNominal =
                    tapeCat.emitterConstantK * std::pow(inletHeadM, tapeCat.emitterIndexN);
                sdr = computeTapeNominalSdrLphPer100m(qEmitNominal, tapeCat.emitterSpacingM);
            }
            qLh = (total2d / 100.0) * std::max(0.0, sdr);
        }
        r.converged = true;
        r.iterationsUsed = 1;
        r.totalFlowLs = qLh / 3600.0;
        r.minEmitterPressureM = inletHeadM;
        r.maxEmitterPressureM = inletHeadM;
        r.minEmitterFlowLh = (nEmit > 0) ? (qLh / static_cast<double>(nEmit)) : 0.0;
        r.maxEmitterFlowLh = r.minEmitterFlowLh;
        r.pressureVariationPct = 0.0;
        sol.warning = true;
        sol.warningMessage =
            "Legacy Tape Factor method used (FQHelp §3.8.2); upgrade to the "
            "Iteration method for accurate emitter-by-emitter hydraulics.";
        return sol;
    }

    auto zAtDist = [&](double s) -> double {
        if (s <= 0.0) return vertices3d.front().z;
        if (s >= total3d) return vertices3d.back().z;
        for (std::size_t i = 1; i < cum3d.size(); ++i) {
            if (s <= cum3d[i]) {
                const double span = cum3d[i] - cum3d[i - 1];
                const double t = (span > 1e-12) ? (s - cum3d[i - 1]) / span : 0.0;
                return vertices3d[i - 1].z + t * (vertices3d[i].z - vertices3d[i - 1].z);
            }
        }
        return vertices3d.back().z;
    };

    // METHODS_AND_ALGORITHMS.md §6.1: group physical emitters into at most 200
    // Virtual Emitters and use Darcy-Weisbach wall friction across laminar,
    // transition, and turbulent regimes at kinematic viscosity nu = 1.13 cSt
    // (catalog roughnessC is intentionally unused in the Iteration method).
    constexpr int kMaxVirtualEmitters = 200;
    const int nStations = std::min(nEmit, kMaxVirtualEmitters);
    const double emittersPerStation =
        static_cast<double>(nEmit) / static_cast<double>(nStations);
    const double stationSpacing3d =
        (nEmit <= kMaxVirtualEmitters)
            ? tapeCat.emitterSpacingM
            : (total3d / static_cast<double>(nStations));

    std::vector<double> stationS(static_cast<std::size_t>(nStations + 1), 0.0);
    std::vector<double> stationZ(static_cast<std::size_t>(nStations + 1), vertices3d.front().z);
    for (int i = 1; i <= nStations; ++i) {
        const double s = std::min(total3d, static_cast<double>(i) * stationSpacing3d);
        stationS[static_cast<std::size_t>(i)] = s;
        stationZ[static_cast<std::size_t>(i)] = zAtDist(s);
    }

    const double diamM = tapeCat.actualDiameterMm * 1e-3;
    const double kd = std::clamp(tapeCat.emitterBarbFactorKd, 0.0, 2.0);
    constexpr double kG = 9.80665;
    constexpr double kNuWaterM2s = 1.13e-6;  // 1.13 cSt at ~15 C
    constexpr double kLhToM3s = 1.0 / 3600000.0;

    auto darcyFrictionFactor = [](double re) -> double {
        if (re <= 1e-12) {
            return 0.0;
        }
        if (re <= 2000.0) {
            return 64.0 / re;
        }
        auto fSmoothTurb = [](double reVal) -> double {
            const double denom = std::log10(5.74 / std::pow(reVal, 0.9));
            return (denom != 0.0) ? (0.25 / (denom * denom)) : 0.02;
        };
        if (re >= 4000.0) {
            return fSmoothTurb(re);
        }
        // Continuous linear transition blend between laminar (Re=2000) and turbulent (Re=4000).
        const double t = (re - 2000.0) / 2000.0;
        const double fLamEnd = 64.0 / 2000.0;
        const double fTurbStart = fSmoothTurb(4000.0);
        return (1.0 - t) * fLamEnd + t * fTurbStart;
    };

    struct ShootOut {
        double inletH = 0.0;
        double totalQ_m3s = 0.0;
        double minP = 0.0;
        double maxP = 0.0;
        double minQ_lh = 0.0;
        double maxQ_lh = 0.0;
    };

    auto shoot = [&](double tailH) -> ShootOut {
        ShootOut out;
        out.minP = std::numeric_limits<double>::infinity();
        out.maxP = -std::numeric_limits<double>::infinity();
        out.minQ_lh = std::numeric_limits<double>::infinity();
        out.maxQ_lh = -std::numeric_limits<double>::infinity();

        double h = std::max(0.0, tailH);
        double qCumM3s = 0.0;
        for (int i = nStations; i >= 1; --i) {
            const double qLh = (h > 0.0)
                                   ? tapeCat.emitterConstantK * std::pow(h, tapeCat.emitterIndexN)
                                   : 0.0;
            out.minP = std::min(out.minP, h);
            out.maxP = std::max(out.maxP, h);
            out.minQ_lh = std::min(out.minQ_lh, qLh);
            out.maxQ_lh = std::max(out.maxQ_lh, qLh);

            qCumM3s += emittersPerStation * qLh * kLhToM3s;
            const double segLen = stationS[static_cast<std::size_t>(i)] -
                                  stationS[static_cast<std::size_t>(i - 1)];
            const double dz = stationZ[static_cast<std::size_t>(i)] -
                              stationZ[static_cast<std::size_t>(i - 1)];
            const double v = computePipeVelocityMs(qCumM3s, tapeCat.actualDiameterMm);
            const double velHead = (v * v) / (2.0 * kG);
            double hf = 0.0;
            if (qCumM3s > 0.0 && segLen > 0.0 && diamM > 0.0) {
                const double re = (v * diamM) / kNuWaterM2s;
                const double f = darcyFrictionFactor(re);
                hf = f * (segLen / diamM) * velHead;
            }
            const double hBarb = (kd > 0.0) ? (kd * emittersPerStation * velHead) : 0.0;
            h = h + hf + hBarb + dz;
        }
        out.inletH = h;
        out.totalQ_m3s = qCumM3s;
        return out;
    };

    // Monotone bisection on tail-end pressure H_tail.
    double lo = 0.0;
    const double elevSpan = std::max(0.0, maxZ - minZ);
    double hi = std::max(inletHeadM + elevSpan + 1.0, 1.0);
    // Ensure upper bracket exceeds target inlet head.
    for (int expand = 0; expand < 16 && shoot(hi).inletH < inletHeadM; ++expand) {
        hi *= 2.0;
    }

    ShootOut best = shoot(lo);
    bool converged = false;
    int iters = 0;
    if (best.inletH <= inletHeadM) {
        for (int iter = 1; iter <= maxIterations; ++iter) {
            iters = iter;
            const double mid = 0.5 * (lo + hi);
            best = shoot(mid);
            if (std::abs(best.inletH - inletHeadM) <= 1e-4) {
                converged = true;
                break;
            }
            if (best.inletH < inletHeadM) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
    }

    r.iterationsUsed = iters;
    if (!converged) {
        r.converged = false;
        r.totalFlowLs = 0.0;
        sol.warning = true;
        sol.warningMessage =
            "DES 557: Iterations exceeded - tape probably too long - flow set to 0";
        return sol;
    }

    r.converged = true;
    r.totalFlowLs = best.totalQ_m3s * 1000.0;
    r.minEmitterPressureM = std::isfinite(best.minP) ? best.minP : 0.0;
    r.maxEmitterPressureM = std::isfinite(best.maxP) ? best.maxP : 0.0;
    r.minEmitterFlowLh = std::isfinite(best.minQ_lh) ? best.minQ_lh : 0.0;
    r.maxEmitterFlowLh = std::isfinite(best.maxQ_lh) ? best.maxQ_lh : 0.0;
    // Stations below atmospheric (e.g. a crest above the inlet head) do not
    // discharge; floor the minimum at 0 m so the variation never exceeds 100 %.
    r.pressureVariationPct = computeOutletVariationPct(
        std::max(0.0, r.minEmitterPressureM), r.maxEmitterPressureM);

    const double lowTol = tapeCat.defaultInletPressureM *
                          std::max(0.0, 1.0 - tapeCat.zonePressureTolBelowPct / 100.0);
    const double highTol = tapeCat.defaultInletPressureM *
                           (1.0 + tapeCat.zonePressureTolAbovePct / 100.0);
    if (tapeCat.defaultInletPressureM > 0.0 &&
        (inletHeadM < lowTol - 1e-6 || inletHeadM > highTol + 1e-6)) {
        r.inletOutOfTolerance = true;
        sol.warning = true;
        sol.warningMessage = "Tape inlet pressure is outside Zone Pressure Tolerance envelope.";
    }
    return sol;
}

}  // namespace irrigation::core
