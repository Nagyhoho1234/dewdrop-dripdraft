// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

enum class CatalogGroup {
    Pipes,
    Tapes,  // M13: integral-emitter driplines / tapes (REQ-DOM-050, REQ-CALC-010)
    Valves,
    OtherHydraulics,
    Pumps,
    Outlets,
    Nozzles,
    OutletConnectors,
    LateralTakeOffs,
    Couplers,
    Elbows,
    Tees,
    Crosses,
    Wires,
    Controllers,
    Lights,
    OtherElectrics,
    Miscellaneous
};

enum class ConnectionGender {
    None,
    Male,
    Female
};

struct ConnectionPort {
    std::string matchingCode;  // Up to 4 chars, or "NONE"
    ConnectionGender gender = ConnectionGender::None;
    std::string connectionType;  // e.g. "S", "T", "B", "F"
    double nominalDiameterMm = 0.0;
    UnknownData unknown;

    [[nodiscard]] bool isNone() const noexcept {
        return matchingCode == "NONE";
    }
    [[nodiscard]] bool isEmpty() const noexcept {
        return matchingCode.empty() && nominalDiameterMm == 0.0;
    }

    bool operator==(const ConnectionPort& other) const = default;
};

struct VisualStyle {
    std::string plottingSymbol;
    int symbolSize = 5;  // 1..9 (5 = Base Database Symbol Size)
    ColorRgba plottingColor{0, 0, 0, 255};
    int plottingLineType = 1;  // 1..50
    bool useSymbolColors = false;
    UnknownData unknown;

    bool operator==(const VisualStyle& other) const = default;
};

struct AssemblyMember {
    CatalogGroup group = CatalogGroup::Miscellaneous;
    CatalogItemId itemId;
    double quantity = 1.0;
    std::optional<LengthUnit> pipeLengthUnit;  // Per OQ-13
    UnknownData unknown;

    bool operator==(const AssemblyMember& other) const = default;
};

struct CatalogItemBase {
    CatalogItemId id;
    std::string description;    // Required, max 40 chars
    std::string warehouseCode;  // Optional, max 32 chars
    std::string supplierCode;   // Required, 4 chars
    std::string label;
    std::string usageCode;  // Y/N/blank, pipes: L/Z/M combos, assemblies: Y/A/X/N/blank
    double wholesaleCost = 0.0;
    double retailPrice = 0.0;
    int sortOrder = 10000;
    VisualStyle visual;
    bool isAssembly = false;
    std::vector<AssemblyMember> assemblyMembers;
    UnknownData unknown;

    bool operator==(const CatalogItemBase& other) const = default;
};

enum class PriceBasis {
    PerLength,
    PerRoll
};

struct PipeCatalogItem {
    CatalogItemBase base;
    std::string pipeType;  // <= 4 chars
    double nominalDiameterMm = 0.0;
    double actualDiameterMm = 0.0;  // Must be > 0
    double roughnessC = 0.0;        // Hazen-Williams C, must be > 0
    double allowablePressureM = 0.0;
    PriceBasis priceBasis = PriceBasis::PerLength;  // DEC-12 (legacy default: PerLength)
    UnknownData unknown;

    bool operator==(const PipeCatalogItem& other) const = default;
};

// M13 (REQ-DOM-050, FQHelp §3.8.2 Fig 3-8): integral-emitter dripline/tape.
// Usage code MUST be "L" or blank. Tape assemblies are prohibited.
struct TapeCatalogItem {
    CatalogItemBase base;
    std::string pipeType;             // <= 4 chars (e.g., "LDP")
    double cov = 0.0;                 // Manufacturer COV / CVM fraction (e.g., 0.03)
    double nominalDiameterMm = 0.0;   // Nominal size
    double actualDiameterMm = 0.0;    // Hydraulic internal diameter (> 0)
    double roughnessC = 140.0;        // Hazen-Williams C (> 0)
    double allowablePressureM = 0.0;  // Max working pressure rating
    double defaultInletPressureM = 10.0;
    double minPressureM = 0.0;        // Min recommended operating pressure
    double maxPressureM = 0.0;        // Max recommended operating pressure
    double zonePressureTolAbovePct = 10.0;
    double zonePressureTolBelowPct = 10.0;
    double nominalSdrLphPer100m = 0.0;  // (100 / spacingM) * emitterFlowLh
    bool useIterationMethod = true;     // true = Iteration (K, n, Kd, spacing); false = legacy Tape Factor
    double emitterConstantK = 0.0;      // q (L/h) = K * H(m)^n
    double emitterIndexN = 0.5;
    double emitterBarbFactorKd = 0.0;   // [0.0, 2.0]
    double emitterSpacingM = 0.4;       // > 0
    double legacyConstant = 0.0;
    double legacyLengthFactor = 0.0;
    double legacyPressureFactor = 0.0;
    double legacySlopeFactor = 0.0;
    PriceBasis priceBasis = PriceBasis::PerLength;
    UnknownData unknown;

    bool operator==(const TapeCatalogItem& other) const = default;
};

struct ValveCatalogItem {
    CatalogItemBase base;
    ConnectionPort inlet;
    ConnectionPort outlet;
    double headlossConstant = 0.0;   // K
    double headlossIndex = 0.0;      // n
    double headlossIntercept = 0.0;  // C
    double minFlowM3h = 0.0;
    double maxFlowM3h = 0.0;
    UnknownData unknown;

    bool operator==(const ValveCatalogItem& other) const = default;
};

struct OtherHydraulicCatalogItem {
    CatalogItemBase base;
    ConnectionPort inlet;
    ConnectionPort outlet;  // Empty for 1-port online items
    double headlossConstant = 0.0;
    double headlossIndex = 0.0;
    double headlossIntercept = 0.0;
    std::string fittingType;  // "PRV" or ""
    double minFlowM3h = 0.0;
    double maxFlowM3h = 0.0;
    UnknownData unknown;

    bool operator==(const OtherHydraulicCatalogItem& other) const = default;
};

struct PumpCatalogItem {
    CatalogItemBase base;
    ConnectionPort inlet;
    ConnectionPort outlet;
    double curveA = 0.0;
    double curveB = 0.0;
    double curveC = 0.0;
    double minFlowM3h = 0.0;
    double maxFlowM3h = 0.0;
    UnknownData unknown;

    bool operator==(const PumpCatalogItem& other) const = default;
};

enum class OutletArcType {
    Fixed,
    Variable,
    Matched,
    DemandPoint
};

struct OutletCatalogItem {
    CatalogItemBase base;
    ConnectionPort inlet;
    OutletArcType arcType = OutletArcType::Fixed;
    std::vector<CatalogItemId> linkedNozzleIds;
    CatalogItemId defaultNozzleId;  // Per OQ-16: unique catalog ID
    double defaultPressureM = 0.0;
    double defaultFlowLh = 0.0;  // DemandPoint only
    double defaultArcDeg = 360.0;
    double flowToleranceAbovePct = 0.0;
    double flowToleranceBelowPct = 0.0;
    double pressureToleranceAbovePct = 0.0;
    double pressureToleranceBelowPct = 0.0;
    UnknownData unknown;

    bool operator==(const OutletCatalogItem& other) const = default;
};

struct NozzleCatalogItem {
    CatalogItemBase base;
    double cov = 0.0;
    double radiusEqA = 0.0;
    double radiusEqB = 0.0;
    double arcDeg = 360.0;
    double flowConstant = 0.0;  // K
    double flowIndex = 0.0;     // n
    double minPressureM = 0.0;
    double maxPressureM = 0.0;
    UnknownData unknown;

    bool operator==(const NozzleCatalogItem& other) const = default;
};

struct OutletConnectorCatalogItem {
    CatalogItemBase base;
    ConnectionPort inlet;
    ConnectionPort outlet;
    double heightAboveGroundM = 0.0;
    double equivLengthDiameterMm = 0.0;
    double hlEquivLengthM = 0.0;
    UnknownData unknown;

    bool operator==(const OutletConnectorCatalogItem& other) const = default;
};

struct LateralTakeOffCatalogItem {
    CatalogItemBase base;
    std::string majorPipeType;
    ConnectionPort minorPort;
    double minSubmainDiameterMm = 0.0;
    double lateralDiameterMm = 0.0;
    UnknownData unknown;

    bool operator==(const LateralTakeOffCatalogItem& other) const = default;
};

struct CouplerCatalogItem {
    CatalogItemBase base;
    ConnectionPort majorPort;
    ConnectionPort minorPort;  // Empty for End Caps
    UnknownData unknown;

    bool operator==(const CouplerCatalogItem& other) const = default;
};

struct ElbowCatalogItem {
    CatalogItemBase base;
    ConnectionPort majorPort;
    ConnectionPort minorPort;
    double bendAngleDeg = 90.0;
    UnknownData unknown;

    bool operator==(const ElbowCatalogItem& other) const = default;
};

struct TeeCatalogItem {
    CatalogItemBase base;
    ConnectionPort majorPort;
    ConnectionPort minorPort;
    UnknownData unknown;

    bool operator==(const TeeCatalogItem& other) const = default;
};

struct CrossCatalogItem {
    CatalogItemBase base;
    ConnectionPort majorPort;  // Collinear primary axis (OQ-17)
    ConnectionPort minorPort;  // Collinear perpendicular axis (OQ-17)
    UnknownData unknown;

    bool operator==(const CrossCatalogItem& other) const = default;
};

struct WireCatalogItem {
    CatalogItemBase base;
    std::string wireType;  // <= 3 chars
    double nominalSize = 0.0;
    double resistance = 0.0;
    double voltageRating = 0.0;
    UnknownData unknown;

    bool operator==(const WireCatalogItem& other) const = default;
};

struct ControllerCatalogItem {
    CatalogItemBase base;
    int stationCount = 0;
    UnknownData unknown;

    bool operator==(const ControllerCatalogItem& other) const = default;
};

struct LightCatalogItem {
    CatalogItemBase base;
    double ratingW = 0.0;
    double nominalVoltageV = 0.0;
    double voltToleranceAbovePct = 0.0;
    double voltToleranceBelowPct = 0.0;
    UnknownData unknown;

    bool operator==(const LightCatalogItem& other) const = default;
};

struct OtherElectricCatalogItem {
    CatalogItemBase base;
    double ratingW = 0.0;
    double voltageV = 0.0;
    UnknownData unknown;

    bool operator==(const OtherElectricCatalogItem& other) const = default;
};

struct MiscellaneousCatalogItem {
    CatalogItemBase base;
    double size1Mm = 0.0;
    double size2Mm = 0.0;
    UnknownData unknown;

    bool operator==(const MiscellaneousCatalogItem& other) const = default;
};

struct PipeFittingMatchEntry {
    std::string pipeType;  // <= 4 chars
    ConnectionGender gender = ConnectionGender::Male;
    std::string connectionType;  // 1-char joint code
    std::string fittingType;     // <= 4 chars
    double maxAngleDeg = 0.0;
    double extraAllowancePct = 0.0;
    double roundingM = 0.0;
    double rollLengthM = 0.0;
    UnknownData unknown;

    bool operator==(const PipeFittingMatchEntry& other) const = default;
};

enum class BasePriceType {
    Wholesale,
    Retail
};

struct SupplierMultiplierEntry {
    std::string description;
    std::string supplierCode;  // 4 chars
    BasePriceType basePrice = BasePriceType::Wholesale;
    double multiplierA = 1.0;  // Always enabled
    double multiplierB = 1.0;
    bool multiplierBEnabled = false;
    double multiplierC = 1.0;
    bool multiplierCEnabled = false;
    double multiplierD = 1.0;
    bool multiplierDEnabled = false;
    UnknownData unknown;

    bool operator==(const SupplierMultiplierEntry& other) const = default;
};

struct CatalogSnapshot {
    std::string workingCatalogPath;
    std::string workingCatalogTimestampIso;

    std::vector<PipeCatalogItem> pipes;
    std::vector<TapeCatalogItem> tapes;
    std::vector<ValveCatalogItem> valves;
    std::vector<OtherHydraulicCatalogItem> otherHydraulics;
    std::vector<PumpCatalogItem> pumps;
    std::vector<OutletCatalogItem> outlets;
    std::vector<NozzleCatalogItem> nozzles;
    std::vector<OutletConnectorCatalogItem> outletConnectors;
    std::vector<LateralTakeOffCatalogItem> lateralTakeOffs;
    std::vector<CouplerCatalogItem> couplers;
    std::vector<ElbowCatalogItem> elbows;
    std::vector<TeeCatalogItem> tees;
    std::vector<CrossCatalogItem> crosses;
    std::vector<WireCatalogItem> wires;
    std::vector<ControllerCatalogItem> controllers;
    std::vector<LightCatalogItem> lights;
    std::vector<OtherElectricCatalogItem> otherElectrics;
    std::vector<MiscellaneousCatalogItem> miscellaneous;

    std::vector<PipeFittingMatchEntry> pipeFittingMatches;
    std::vector<SupplierMultiplierEntry> supplierMultipliers;

    std::vector<std::string> unknownItemsJson;
    UnknownData unknown;

    bool operator==(const CatalogSnapshot& other) const = default;
};

[[nodiscard]] bool portsCanMate(const ConnectionPort& a, const ConnectionPort& b);

}  // namespace irrigation::core
