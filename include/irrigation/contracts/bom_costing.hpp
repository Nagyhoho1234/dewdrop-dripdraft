// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class BomReportKind {
    Bom,
    ZoneMainlineBom,
    BomBySupplier,
    JunctionBom,
    BomWithCosts
};

struct CostingReportOptions {
    bool includePipes = true;
    bool includeValves = true;
    bool includeOtherHydraulics = true;
    bool includePumps = true;
    bool includeOutlets = true;
    bool includeNozzles = true;
    bool includeOutletConnectors = true;
    bool includeFittings = true;
    bool includeElectrical = true;
    bool includeMiscellaneous = true;
    bool expandUsageXAssemblies = true;
    bool includeFittingSelectionErrors = true;  // "Fittings Selection Errors" checkbox

    bool operator==(const CostingReportOptions& other) const = default;
};

// Pipe takeoff & roll-pricing calculation per REQ-CALC-007 and DEC-12.
struct PipeTakeoffCalculation {
    CatalogItemId pipeId;
    std::string pipeType;
    double rawLength3dM = 0.0;
    double extraAllowancePct = 0.0;
    double lengthWithAllowanceM = 0.0;
    double roundingStepM = 0.0;
    double roundedLengthM = 0.0;
    double zoneRoundedLengthM = 0.0;
    double rollLengthM = 0.0;
    int wholeRolls = 0;
    PriceBasis priceBasis = PriceBasis::PerLength;
    double unitPrice = 0.0;
    double extendedCost = 0.0;
    // Zone / Mainline BOM variant (no Rounding step; displayed length rounded
    // half-up to an integer). Rolls use the same real length as wholeRolls.
    int zoneWholeRolls = 0;
    double zoneExtendedCost = 0.0;
    // Per-roll price but no Roll/Len (D-R2-3): costed as exactly 1 roll, flagged.
    bool rollLengthMissing = false;
    // Non-empty when the line cannot be priced faithfully (see rollLengthMissing).
    std::string warning;

    bool operator==(const PipeTakeoffCalculation& other) const = default;
};

struct BomLineItem {
    CatalogGroup group = CatalogGroup::Miscellaneous;
    CatalogItemId itemId;
    std::string description;
    std::string warehouseCode;
    std::string supplierCode;
    std::string usageCode;
    double quantity = 0.0;
    std::string unitLabel;
    int rolls = 0;
    // True when this per-roll pipe has no roll length: rolls == 1 is an assumption.
    bool rollLengthMissing = false;
    double unitPrice = 0.0;
    double extendedPrice = 0.0;

    bool operator==(const BomLineItem& other) const = default;
};

struct BomReportResult {
    BomReportKind kind = BomReportKind::Bom;
    PricingType activePricingBasis = PricingType::Wholesale;
    std::string pricingBasisLabel;
    std::vector<BomLineItem> items;
    std::vector<JunctionFittingError> fittingErrors;
    double grandTotalCost = 0.0;
    GeneratedReport report;

    bool operator==(const BomReportResult& other) const = default;
};

// Computes pipe takeoff length, rounding, whole rolls, and cost under DEC-12:
//   1. Apply extraAllowancePct -> L1
//   2. Apply roundingStepM (ceiling) -> L2 (and nearest-integer zoneRoundedLengthM)
//   3. If rollLengthM > 0: wholeRolls = ceil(L2 / rollLengthM)
//      - PriceBasis::PerLength -> wholeRolls * rollLengthM * unitPrice
//      - PriceBasis::PerRoll   -> wholeRolls * unitPrice
//   4. Else: L2 * unitPrice
[[nodiscard]] PipeTakeoffCalculation computePipeTakeoff(
    const PipeCatalogItem& pipeItem,
    double rawLength3dM,
    const PipeFittingMatchEntry* matchRule,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers);

// Pure Qt-independent BOM & Costing report engine (REQ-CALC-007, DEC-11, DEC-12).
class IBomCostingEngine {
public:
    virtual ~IBomCostingEngine() = default;

    [[nodiscard]] virtual Result<BomReportResult> generateBomReport(
        BomReportKind kind,
        const Project& project,
        const CostingReportOptions& options = {},
        const FittingSelectionReport* fittingReport = nullptr) const = 0;
};

[[nodiscard]] std::unique_ptr<IBomCostingEngine> createBomCostingEngine();

}  // namespace irrigation::core
