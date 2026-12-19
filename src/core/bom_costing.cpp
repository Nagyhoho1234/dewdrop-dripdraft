// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/bom_costing.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

namespace {
// Decimal-safe rounding: a quotient within 1e-9 (relative) of an integer is
// treated as that integer, so 7084.000000000001 does not ceil to 7085.
[[nodiscard]] double ceilTolerant(double q) {
    return std::ceil(q - 1e-9 * std::max(1.0, std::fabs(q)));
}
[[nodiscard]] double roundHalfUpTolerant(double q) {
    return std::floor(q + 0.5 + 1e-9 * std::max(1.0, std::fabs(q)));
}
}  // namespace

PipeTakeoffCalculation computePipeTakeoff(
    const PipeCatalogItem& pipeItem,
    double rawLength3dM,
    const PipeFittingMatchEntry* matchRule,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers) {
    PipeTakeoffCalculation out;
    out.pipeId = pipeItem.base.id;
    out.pipeType = pipeItem.pipeType;
    out.rawLength3dM = (rawLength3dM > 0.0) ? rawLength3dM : 0.0;
    out.priceBasis = pipeItem.priceBasis;
    out.unitPrice = computeEffectiveCatalogUnitPrice(pipeItem.base, params, suppliers);
    out.extraAllowancePct = matchRule ? matchRule->extraAllowancePct : 0.0;
    out.roundingStepM = matchRule ? matchRule->roundingM : 0.0;
    out.rollLengthM = matchRule ? matchRule->rollLengthM : 0.0;

    const double l1 = out.rawLength3dM * (1.0 + out.extraAllowancePct / 100.0);
    out.lengthWithAllowanceM = l1;

    const double l2 = (out.roundingStepM > 0.0 && out.rawLength3dM > 0.0)
                          ? ceilTolerant(l1 / out.roundingStepM) * out.roundingStepM
                          : l1;
    out.roundedLengthM = l2;
    out.zoneRoundedLengthM = roundHalfUpTolerant(l1);

    const bool perRoll = (pipeItem.priceBasis == PriceBasis::PerRoll);
    // D-R2-2: rolls are the tolerant ceil of the REAL length incl. allowance (not
    // of the rounded display length), for the normal and the Zone/Mainline BOM.
    const auto priceFor = [&](double length, int& rollsOut, double& costOut) {
        if (out.rollLengthM > 0.0 && out.rawLength3dM > 0.0) {
            rollsOut = static_cast<int>(ceilTolerant(l1 / out.rollLengthM));
            costOut = perRoll ? static_cast<double>(rollsOut) * out.unitPrice
                              : static_cast<double>(rollsOut) * out.rollLengthM * out.unitPrice;
        } else if (perRoll && out.rawLength3dM > 0.0) {
            // D-R2-3: per-roll price but unknown roll length -> exactly 1 roll.
            rollsOut = 1;
            costOut = out.unitPrice;
        } else {
            rollsOut = 0;
            costOut = perRoll ? 0.0 : length * out.unitPrice;
        }
    };
    priceFor(l2, out.wholeRolls, out.extendedCost);
    priceFor(out.zoneRoundedLengthM, out.zoneWholeRolls, out.zoneExtendedCost);
    if (perRoll && !(out.rollLengthM > 0.0) && out.rawLength3dM > 0.0) {
        out.rollLengthMissing = true;
        out.warning = "Pipe '" + out.pipeId +
                      "' is priced per roll but its Pipe/Fitting Match entry has no Roll/Len; "
                      "it is costed as 1 roll.";
    }

    return out;
}

namespace {

constexpr std::size_t kMaxCostedUniqueItems = 2000;

[[nodiscard]] std::string toUpperTrimmed(const std::string& input) {
    const auto isWs = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto first = std::find_if_not(input.begin(), input.end(), isWs);
    if (first == input.end()) {
        return {};
    }
    const auto last = std::find_if_not(input.rbegin(), input.rend(), isWs).base();
    std::string out;
    out.reserve(static_cast<std::size_t>(std::distance(first, last)));
    for (auto it = first; it != last; ++it) {
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(*it))));
    }
    return out;
}

[[nodiscard]] std::string pricingBasisLabelFor(PricingType type) {
    switch (type) {
        case PricingType::Wholesale: return "Wholesale";
        case PricingType::Retail: return "Retail";
        case PricingType::Multiplier: return "Multiplier";
    }
    return "Wholesale";
}

[[nodiscard]] std::string catalogGroupLabel(CatalogGroup g) {
    switch (g) {
        case CatalogGroup::Pipes: return "Pipes";
        case CatalogGroup::Tapes: return "Tapes";
        case CatalogGroup::Valves: return "Valves";
        case CatalogGroup::OtherHydraulics: return "Other Hydraulics";
        case CatalogGroup::Pumps: return "Pumps";
        case CatalogGroup::Outlets: return "Outlets";
        case CatalogGroup::Nozzles: return "Nozzles";
        case CatalogGroup::OutletConnectors: return "Outlet Connectors";
        case CatalogGroup::LateralTakeOffs: return "Lateral Take Offs";
        case CatalogGroup::Couplers: return "Couplers";
        case CatalogGroup::Elbows: return "Elbows";
        case CatalogGroup::Tees: return "Tees";
        case CatalogGroup::Crosses: return "Crosses";
        case CatalogGroup::Wires: return "Wires";
        case CatalogGroup::Controllers: return "Controllers";
        case CatalogGroup::Lights: return "Lights";
        case CatalogGroup::OtherElectrics: return "Other Electrics";
        case CatalogGroup::Miscellaneous: return "Miscellaneous";
    }
    return "Miscellaneous";
}

[[nodiscard]] std::string entityTypeLabel(EntityType t) {
    switch (t) {
        case EntityType::WaterSupply: return "WaterSupply";
        case EntityType::Pipe: return "Pipe";
        case EntityType::Tape: return "Tape";
        case EntityType::ControlValve: return "ControlValve";
        case EntityType::Outlet: return "Outlet";
        case EntityType::Pump: return "Pump";
        case EntityType::MiscHydraulic: return "MiscHydraulic";
        case EntityType::HydraulicJunction: return "HydraulicJunction";
        default: return "Entity";
    }
}

[[nodiscard]] bool isGroupIncluded(CatalogGroup g, const CostingReportOptions& opts) {
    switch (g) {
        case CatalogGroup::Pipes:
        case CatalogGroup::Tapes:
            return opts.includePipes;
        case CatalogGroup::Valves: return opts.includeValves;
        case CatalogGroup::OtherHydraulics: return opts.includeOtherHydraulics;
        case CatalogGroup::Pumps: return opts.includePumps;
        case CatalogGroup::Outlets: return opts.includeOutlets;
        case CatalogGroup::Nozzles: return opts.includeNozzles;
        case CatalogGroup::OutletConnectors: return opts.includeOutletConnectors;
        case CatalogGroup::LateralTakeOffs:
        case CatalogGroup::Couplers:
        case CatalogGroup::Elbows:
        case CatalogGroup::Tees:
        case CatalogGroup::Crosses:
            return opts.includeFittings;
        case CatalogGroup::Wires:
        case CatalogGroup::Controllers:
        case CatalogGroup::Lights:
        case CatalogGroup::OtherElectrics:
            return opts.includeElectrical;
        case CatalogGroup::Miscellaneous:
            return opts.includeMiscellaneous;
    }
    return true;
}

[[nodiscard]] std::string formatFixed(double value, int decimals = 2) {
    // User-facing: uses the display (system) decimal separator.
    return formatDisplayFixed(value, decimals);
}

[[nodiscard]] std::string formatCurrency(double value) {
    return formatFixed(value, 2);
}

[[nodiscard]] std::string buildUnitsSummary(const UnitSettings& units) {
    return std::string("Preset: ") + unitPresetLabel(units.preset) +
           " | Distance: " + lengthUnitSymbol(units.distance) +
           " | Diameter: " + lengthUnitSymbol(units.diameter) +
           " | Pressure: " + pressureUnitSymbol(units.pressure) +
           " | Flow: " + flowUnitSymbol(units.flow);
}

[[nodiscard]] Point2D getNodePos(const EntityVariant& ent) {
    return std::visit(
        [](const auto& e) -> Point2D {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity> ||
                          std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                return e.position;
            } else {
                return Point2D{0.0, 0.0};
            }
        },
        ent);
}

[[nodiscard]] bool hasTerrainData(const Project& project) {
    for (const auto& [_, ent] : project.entities) {
        if (std::holds_alternative<ContourEntity>(ent) ||
            std::holds_alternative<SpotHeightEntity>(ent)) {
            return true;
        }
    }
    return false;
}

class BomElevationResolver {
public:
    explicit BomElevationResolver(const Project& project)
        : project_(project), hasTerrain_(hasTerrainData(project)) {}

    double resolve(EntityId nodeId) {
        if (auto it = cache_.find(nodeId); it != cache_.end()) {
            return it->second;
        }
        const EntityVariant* ent = project_.findEntity(nodeId);
        if (ent == nullptr) {
            return 0.0;
        }
        double elev = 0.0;
        if (const auto* j = std::get_if<HydraulicJunctionEntity>(ent)) {
            if (j->elevationM.has_value()) {
                elev = *j->elevationM;
                cache_.emplace(nodeId, elev);
                return elev;
            }
        }
        if (hasTerrain_) {
            const Point2D pos = getNodePos(*ent);
            if (!terrain_) {
                terrain_ = createTerrainEngine();
            }
            const ElevationSampleResult sample =
                terrain_->sampleElevation(project_, pos);
            if (!sample.outsideSupportedDomain && sample.elevationM.has_value()) {
                elev = *sample.elevationM;
            }
        }
        cache_.emplace(nodeId, elev);
        return elev;
    }

private:
    const Project& project_;
    bool hasTerrain_ = false;
    std::unique_ptr<ITerrainEngine> terrain_;
    std::unordered_map<EntityId, double> cache_;
};

[[nodiscard]] Point2D applyDisplayOrigin(const Point2D& pt, const WorkspaceSettings& ws) {
    if (ws.userOriginEnabled) {
        return Point2D{pt.x - ws.userOrigin.x, pt.y - ws.userOrigin.y};
    }
    return pt;
}

[[nodiscard]] bool isHydraulicNode(EntityType t) {
    switch (t) {
        case EntityType::WaterSupply:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
        case EntityType::HydraulicJunction:
            return true;
        default:
            return false;
    }
}

struct ItemKey {
    CatalogGroup group = CatalogGroup::Miscellaneous;
    CatalogItemId id;

    bool operator==(const ItemKey& other) const = default;
    bool operator<(const ItemKey& other) const {
        if (group != other.group) {
            return static_cast<int>(group) < static_cast<int>(other.group);
        }
        return id < other.id;
    }
};

struct ItemKeyHash {
    std::size_t operator()(const ItemKey& k) const noexcept {
        const std::size_t h1 = std::hash<int>{}(static_cast<int>(k.group));
        const std::size_t h2 = std::hash<std::string>{}(k.id);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

struct CatalogIndex {
    std::unordered_map<ItemKey, const CatalogItemBase*, ItemKeyHash> bases;
    std::unordered_map<CatalogItemId, const PipeCatalogItem*> pipes;
    std::unordered_map<CatalogItemId, const TapeCatalogItem*> tapes;
    std::unordered_map<std::string, const PipeFittingMatchEntry*> matchByPipeType;

    template <typename VecT>
    void indexGroup(CatalogGroup group, const VecT& vec) {
        for (const auto& item : vec) {
            bases[ItemKey{group, item.base.id}] = &item.base;
        }
    }

    explicit CatalogIndex(const CatalogSnapshot& cat) {
        indexGroup(CatalogGroup::Pipes, cat.pipes);
        indexGroup(CatalogGroup::Tapes, cat.tapes);
        indexGroup(CatalogGroup::Valves, cat.valves);
        indexGroup(CatalogGroup::OtherHydraulics, cat.otherHydraulics);
        indexGroup(CatalogGroup::Pumps, cat.pumps);
        indexGroup(CatalogGroup::Outlets, cat.outlets);
        indexGroup(CatalogGroup::Nozzles, cat.nozzles);
        indexGroup(CatalogGroup::OutletConnectors, cat.outletConnectors);
        indexGroup(CatalogGroup::LateralTakeOffs, cat.lateralTakeOffs);
        indexGroup(CatalogGroup::Couplers, cat.couplers);
        indexGroup(CatalogGroup::Elbows, cat.elbows);
        indexGroup(CatalogGroup::Tees, cat.tees);
        indexGroup(CatalogGroup::Crosses, cat.crosses);
        indexGroup(CatalogGroup::Wires, cat.wires);
        indexGroup(CatalogGroup::Controllers, cat.controllers);
        indexGroup(CatalogGroup::Lights, cat.lights);
        indexGroup(CatalogGroup::OtherElectrics, cat.otherElectrics);
        indexGroup(CatalogGroup::Miscellaneous, cat.miscellaneous);

        for (const auto& p : cat.pipes) {
            pipes[p.base.id] = &p;
        }
        for (const auto& t : cat.tapes) {
            tapes[t.base.id] = &t;
        }
        for (const auto& m : cat.pipeFittingMatches) {
            matchByPipeType[m.pipeType] = &m;
        }
    }

    [[nodiscard]] const CatalogItemBase* findBase(CatalogGroup g,
                                                  const CatalogItemId& id) const {
        if (auto it = bases.find(ItemKey{g, id}); it != bases.end()) {
            return it->second;
        }
        return nullptr;
    }

    [[nodiscard]] const PipeCatalogItem* findPipe(const CatalogItemId& id) const {
        if (auto it = pipes.find(id); it != pipes.end()) {
            return it->second;
        }
        return nullptr;
    }

    [[nodiscard]] const TapeCatalogItem* findTape(const CatalogItemId& id) const {
        if (auto it = tapes.find(id); it != tapes.end()) {
            return it->second;
        }
        return nullptr;
    }

    [[nodiscard]] const PipeFittingMatchEntry* findMatchRule(
        const std::string& pipeType) const {
        if (auto it = matchByPipeType.find(pipeType); it != matchByPipeType.end()) {
            return it->second;
        }
        return nullptr;
    }

    [[nodiscard]] std::optional<CatalogGroup> findGroupForFittingId(
        const CatalogItemId& id) const {
        static constexpr CatalogGroup kSearchOrder[] = {
            CatalogGroup::Couplers,
            CatalogGroup::Elbows,
            CatalogGroup::Tees,
            CatalogGroup::Crosses,
            CatalogGroup::LateralTakeOffs,
            CatalogGroup::Miscellaneous,
            CatalogGroup::OutletConnectors,
            CatalogGroup::OtherHydraulics,
            CatalogGroup::Valves,
            CatalogGroup::Pumps,
            CatalogGroup::Outlets,
            CatalogGroup::Nozzles,
            CatalogGroup::Pipes,
            CatalogGroup::Tapes,
            CatalogGroup::Wires,
            CatalogGroup::Controllers,
            CatalogGroup::Lights,
            CatalogGroup::OtherElectrics,
        };
        for (CatalogGroup g : kSearchOrder) {
            if (bases.find(ItemKey{g, id}) != bases.end()) {
                return g;
            }
        }
        return std::nullopt;
    }
};

void addDiagnostic(std::vector<Diagnostic>& diags,
                   DiagnosticSeverity severity,
                   ErrorCode code,
                   std::string ruleId,
                   std::string message) {
    Diagnostic d;
    d.severity = severity;
    d.code = code;
    d.ruleId = std::move(ruleId);
    d.message = std::move(message);
    diags.push_back(std::move(d));
}

constexpr int kMaxAssemblyDepth = 32;
constexpr double kMaxAssemblyQuantityCap = 1e15;

[[nodiscard]] bool shouldExpandAssembly(const CatalogItemBase& base) {
    if (!base.isAssembly || base.assemblyMembers.empty()) {
        return false;
    }
    const std::string usage = toUpperTrimmed(base.usageCode);
    // FQHelp Â§3.7.3.1 (lines 8367-8380) & docs/SPEC.md:69:
    // - "Y": enabled; EXPLODE into constituent parts in BOM reports.
    // - "A": enabled; list as a SINGLE assembly line item (do NOT explode).
    // - "X": enabled; list as a SINGLE assembly line item in the main BOM AND
    //        (when opts.expandUsageXAssemblies is true) append a trailing
    //        "Usage X Assembly Breakdown" section listing its constituent parts.
    // - "N" or blank: disabled (do not expand or include).
    return usage == "Y";
}

[[nodiscard]] bool isDisabledAssembly(const CatalogItemBase& base) {
    if (!base.isAssembly) {
        return false;
    }
    const std::string usage = toUpperTrimmed(base.usageCode);
    return usage == "N" || usage.empty();
}

[[nodiscard]] bool isUsageXAssembly(const CatalogItemBase& base) {
    return base.isAssembly && toUpperTrimmed(base.usageCode) == "X";
}

using AssemblyMemoCache =
    std::unordered_map<ItemKey, std::map<ItemKey, double>, ItemKeyHash>;

// Memoized DAG expansion for Usage "Y" assemblies. Returns false if a cycle,
// depth limit, or numeric overflow prevented caching this subgraph cleanly.
bool expandAssemblyLeaves(const CatalogIndex& idx,
                          const ItemKey& key,
                          const CatalogItemBase& base,
                          int depth,
                          AssemblyMemoCache& memo,
                          std::unordered_set<ItemKey, ItemKeyHash>& activeStack,
                          std::vector<Diagnostic>& diags,
                          std::map<ItemKey, double>& outLeaves) {
    if (auto it = memo.find(key); it != memo.end()) {
        outLeaves = it->second;
        return true;
    }
    if (activeStack.contains(key)) {
        addDiagnostic(diags, DiagnosticSeverity::Warning,
                      ErrorCode::TopologicalViolation, "REQ-DOM-013",
                      "Cyclic assembly reference detected for item '" + key.id +
                          "'; halting expansion.");
        return false;
    }
    if (depth >= kMaxAssemblyDepth) {
        addDiagnostic(diags, DiagnosticSeverity::Warning,
                      ErrorCode::LimitExceeded, "REQ-DOM-013",
                      "Assembly nesting depth exceeded maximum (" +
                          std::to_string(kMaxAssemblyDepth) + ") for item '" +
                          key.id + "'; halting expansion.");
        return false;
    }

    activeStack.insert(key);
    std::map<ItemKey, double> localLeaves;
    bool cacheable = true;

    for (const auto& member : base.assemblyMembers) {
        if (member.itemId.empty() || !std::isfinite(member.quantity) ||
            member.quantity <= 0.0) {
            continue;
        }
        double memberQty = member.quantity;
        if (member.group == CatalogGroup::Pipes && member.pipeLengthUnit.has_value()) {
            memberQty = convertLength(member.quantity, *member.pipeLengthUnit,
                                      LengthUnit::Meter);
        }
        const ItemKey mKey{member.group, member.itemId};
        const CatalogItemBase* mBase = idx.findBase(member.group, member.itemId);
        if (mBase == nullptr) {
            addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::NotFound,
                          "REQ-CALC-007",
                          "Catalog item '" + member.itemId +
                              "' referenced in assembly '" + key.id +
                              "' was not found.");
            cacheable = false;
            continue;
        }
        if (isDisabledAssembly(*mBase)) {
            continue;
        }
        if (shouldExpandAssembly(*mBase)) {
            std::map<ItemKey, double> childLeaves;
            if (!expandAssemblyLeaves(idx, mKey, *mBase, depth + 1, memo,
                                      activeStack, diags, childLeaves)) {
                cacheable = false;
            }
            for (const auto& [leafKey, leafUnitQty] : childLeaves) {
                const double scaled = memberQty * leafUnitQty;
                if (!std::isfinite(scaled) || scaled > kMaxAssemblyQuantityCap) {
                    addDiagnostic(diags, DiagnosticSeverity::Warning,
                                  ErrorCode::LimitExceeded, "REQ-DOM-013",
                                  "Assembly quantity overflow detected while expanding '" +
                                      key.id + "'; clamping component '" + leafKey.id + "'.");
                    localLeaves[leafKey] = kMaxAssemblyQuantityCap;
                    cacheable = false;
                } else {
                    double& dst = localLeaves[leafKey];
                    const double next = dst + scaled;
                    if (!std::isfinite(next) || next > kMaxAssemblyQuantityCap) {
                        addDiagnostic(diags, DiagnosticSeverity::Warning,
                                      ErrorCode::LimitExceeded, "REQ-DOM-013",
                                      "Assembly quantity overflow detected while expanding '" +
                                          key.id + "'; clamping component '" + leafKey.id + "'.");
                        dst = kMaxAssemblyQuantityCap;
                        cacheable = false;
                    } else {
                        dst = next;
                    }
                }
            }
        } else {
            double& dst = localLeaves[mKey];
            const double next = dst + memberQty;
            if (!std::isfinite(next) || next > kMaxAssemblyQuantityCap) {
                dst = kMaxAssemblyQuantityCap;
                cacheable = false;
            } else {
                dst = next;
            }
        }
    }

    activeStack.erase(key);
    if (cacheable) {
        memo.emplace(key, localLeaves);
    }
    outLeaves = std::move(localLeaves);
    return cacheable;
}

void accumulateCatalogQuantity(const CatalogIndex& idx,
                               CatalogGroup group,
                               const CatalogItemId& id,
                               double qty,
                               const CostingReportOptions& opts,
                               std::map<ItemKey, double>& accum,
                               std::map<ItemKey, double>* usageXAccum,
                               AssemblyMemoCache& memo,
                               std::unordered_set<ItemKey, ItemKeyHash>& activeStack,
                               std::vector<Diagnostic>& diags) {
    if (id.empty() || !std::isfinite(qty) || qty <= 0.0) {
        return;
    }
    const ItemKey key{group, id};
    const CatalogItemBase* base = idx.findBase(group, id);
    if (base == nullptr) {
        addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::NotFound,
                      "REQ-CALC-007",
                      "Catalog item '" + id + "' referenced in project was not found.");
        return;
    }

    // Disabled assembly (usage "N" or blank): exclude completely.
    if (isDisabledAssembly(*base)) {
        return;
    }

    // Usage "Y": explode using memoized DAG cache with depth limit & cycle guard.
    if (shouldExpandAssembly(*base)) {
        std::map<ItemKey, double> leaves;
        (void)expandAssemblyLeaves(idx, key, *base, 0, memo, activeStack, diags, leaves);
        for (const auto& [leafKey, leafUnitQty] : leaves) {
            const double scaled = qty * leafUnitQty;
            if (!std::isfinite(scaled) || scaled <= 0.0) {
                continue;
            }
            const CatalogItemBase* leafBase = idx.findBase(leafKey.group, leafKey.id);
            if (leafBase != nullptr && isUsageXAssembly(*leafBase) &&
                usageXAccum != nullptr && opts.expandUsageXAssemblies) {
                (*usageXAccum)[leafKey] += scaled;
            }
            if (!isGroupIncluded(leafKey.group, opts)) {
                continue;
            }
            accum[leafKey] += scaled;
        }
        return;
    }

    // Usage "X": single line item in main BOM + record for trailing breakdown section.
    if (!isGroupIncluded(group, opts)) {
        return;
    }
    if (isUsageXAssembly(*base) && usageXAccum != nullptr && opts.expandUsageXAssemblies) {
        (*usageXAccum)[key] += qty;
    }
    accum[key] += qty;
}

[[nodiscard]] double computePipeEntityLength3d(const Project& project,
                                               const PipeEntity& pipe,
                                               BomElevationResolver& elevResolver) {
    const EntityVariant* startEnt = project.findEntity(pipe.startNodeId);
    const EntityVariant* endEnt = project.findEntity(pipe.endNodeId);
    if (startEnt == nullptr || endEnt == nullptr) {
        return pipe.hydraulicResult.has_value() ? pipe.hydraulicResult->length3dM : 0.0;
    }
    return computePipe3DLengthM(getNodePos(*startEnt), elevResolver.resolve(pipe.startNodeId),
                                getNodePos(*endEnt), elevResolver.resolve(pipe.endNodeId));
}

[[nodiscard]] double computeWireEntityLength2d(const Project& project,
                                               const WireEntity& wire) {
    const EntityVariant* startEnt = project.findEntity(wire.startNodeId);
    const EntityVariant* endEnt = project.findEntity(wire.endNodeId);
    if (startEnt == nullptr || endEnt == nullptr) {
        return 0.0;
    }
    const Point2D a = getNodePos(*startEnt);
    const Point2D b = getNodePos(*endEnt);
    return std::hypot(b.x - a.x, b.y - a.y);
}

void accumulateEntityIntoBucket(const Project& project,
                                const CatalogIndex& idx,
                                const EntityVariant& ent,
                                const CostingReportOptions& opts,
                                BomElevationResolver& elevResolver,
                                std::map<ItemKey, double>& accum,
                                std::map<ItemKey, double>* usageXAccum,
                                AssemblyMemoCache& memo,
                                std::vector<Diagnostic>& diags) {
    std::unordered_set<ItemKey, ItemKeyHash> activeStack;
    auto addFittings = [&](const std::vector<SelectedFittingRecord>& fittings) {
        for (const auto& rec : fittings) {
            if (rec.quantity <= 0) {
                continue;
            }
            const auto grp = idx.findGroupForFittingId(rec.itemId);
            if (!grp.has_value()) {
                addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::NotFound,
                              "REQ-CALC-007",
                              "Selected fitting '" + rec.itemId + "' not found in catalog.");
                continue;
            }
            accumulateCatalogQuantity(idx, *grp, rec.itemId,
                                      static_cast<double>(rec.quantity), opts, accum,
                                      usageXAccum, memo, activeStack, diags);
        }
    };

    std::visit(
        [&](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, PipeEntity>) {
                const double len3d = computePipeEntityLength3d(project, e, elevResolver);
                accumulateCatalogQuantity(idx, CatalogGroup::Pipes, e.catalogPipeId,
                                          len3d, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
            } else if constexpr (std::is_same_v<T, TapeEntity>) {
                double len3d = 0.0;
                if (e.hydraulicResult.has_value() && e.hydraulicResult->totalLength3dM > 0.0) {
                    len3d = e.hydraulicResult->totalLength3dM;
                } else {
                    for (std::size_t i = 1; i < e.vertices.size(); ++i) {
                        len3d += std::hypot(e.vertices[i].x - e.vertices[i - 1].x,
                                            e.vertices[i].y - e.vertices[i - 1].y);
                    }
                }
                accumulateCatalogQuantity(idx, CatalogGroup::Tapes, e.catalogTapeId,
                                          len3d, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::Valves, e.catalogValveId,
                                          1.0, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, OutletEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::Outlets, e.catalogOutletId,
                                          1.0, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
                if (!e.linkedNozzleId.empty()) {
                    accumulateCatalogQuantity(idx, CatalogGroup::Nozzles,
                                              e.linkedNozzleId, 1.0, opts, accum,
                                              usageXAccum, memo, activeStack, diags);
                }
                if (!e.riserId.empty()) {
                    accumulateCatalogQuantity(idx, CatalogGroup::OutletConnectors,
                                              e.riserId, 1.0, opts, accum,
                                              usageXAccum, memo, activeStack, diags);
                }
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, PumpEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::Pumps, e.catalogPumpId,
                                          1.0, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::OtherHydraulics,
                                          e.catalogItemId, 1.0, opts, accum,
                                          usageXAccum, memo, activeStack, diags);
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                addFittings(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, WireEntity>) {
                const double len2d = computeWireEntityLength2d(project, e);
                accumulateCatalogQuantity(idx, CatalogGroup::Wires, e.catalogWireId,
                                          len2d, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
            } else if constexpr (std::is_same_v<T, ControllerEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::Controllers,
                                          e.catalogControllerId, 1.0, opts, accum,
                                          usageXAccum, memo, activeStack, diags);
            } else if constexpr (std::is_same_v<T, LightEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::Lights, e.catalogLightId,
                                          1.0, opts, accum, usageXAccum, memo,
                                          activeStack, diags);
            } else if constexpr (std::is_same_v<T, MiscElectricalEntity>) {
                accumulateCatalogQuantity(idx, CatalogGroup::OtherElectrics,
                                          e.catalogItemId, 1.0, opts, accum,
                                          usageXAccum, memo, activeStack, diags);
            }
        },
        ent);
}

[[nodiscard]] PipeTakeoffCalculation computeTapeTakeoff(
    const TapeCatalogItem& tapeItem,
    double rawLength3dM,
    const PipeFittingMatchEntry* matchRule,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers) {
    PipeCatalogItem asPipe;
    asPipe.base = tapeItem.base;
    asPipe.pipeType = tapeItem.pipeType;
    asPipe.nominalDiameterMm = tapeItem.nominalDiameterMm;
    asPipe.actualDiameterMm = tapeItem.actualDiameterMm;
    asPipe.roughnessC = tapeItem.roughnessC;
    asPipe.allowablePressureM = tapeItem.allowablePressureM;
    asPipe.priceBasis = tapeItem.priceBasis;
    return computePipeTakeoff(asPipe, rawLength3dM, matchRule, params, suppliers);
}

[[nodiscard]] std::vector<BomLineItem> buildBomLines(
    const std::map<ItemKey, double>& accum,
    const CatalogIndex& idx,
    const Project& project,
    bool useZoneRoundedPipeLength,
    double& outGrandTotal,
    std::vector<Diagnostic>* diags = nullptr) {
    std::vector<BomLineItem> items;
    items.reserve(accum.size());
    outGrandTotal = 0.0;

    for (const auto& [key, rawQty] : accum) {
        const CatalogItemBase* base = idx.findBase(key.group, key.id);
        if (base == nullptr) {
            continue;
        }
        BomLineItem line;
        line.group = key.group;
        line.itemId = key.id;
        line.description = base->description;
        line.warehouseCode = base->warehouseCode;
        line.supplierCode = base->supplierCode;
        line.usageCode = base->usageCode;

        if (key.group == CatalogGroup::Pipes) {
            const PipeCatalogItem* pipeCat = idx.findPipe(key.id);
            const PipeFittingMatchEntry* matchRule =
                pipeCat ? idx.findMatchRule(pipeCat->pipeType) : nullptr;
            if (pipeCat != nullptr) {
                const PipeTakeoffCalculation calc = computePipeTakeoff(
                    *pipeCat, rawQty, matchRule, project.designParameters,
                    project.catalog.supplierMultipliers);
                line.quantity = useZoneRoundedPipeLength ? calc.zoneRoundedLengthM
                                                         : calc.roundedLengthM;
                line.unitLabel = "m";
                line.rolls = useZoneRoundedPipeLength ? calc.zoneWholeRolls : calc.wholeRolls;
                line.rollLengthMissing = calc.rollLengthMissing;
                line.unitPrice = calc.unitPrice;
                line.extendedPrice =
                    useZoneRoundedPipeLength ? calc.zoneExtendedCost : calc.extendedCost;
                if (diags != nullptr && !calc.warning.empty()) {
                    addDiagnostic(*diags, DiagnosticSeverity::Warning,
                                  ErrorCode::InvalidArgument, "BOM-ROLL-LEN-MISSING",
                                  calc.warning);
                }
            } else {
                line.quantity = rawQty;
                line.unitLabel = "m";
            }
        } else if (key.group == CatalogGroup::Tapes) {
            const TapeCatalogItem* tapeCat = idx.findTape(key.id);
            const PipeFittingMatchEntry* matchRule =
                tapeCat ? idx.findMatchRule(tapeCat->pipeType) : nullptr;
            if (tapeCat != nullptr) {
                const PipeTakeoffCalculation calc = computeTapeTakeoff(
                    *tapeCat, rawQty, matchRule, project.designParameters,
                    project.catalog.supplierMultipliers);
                line.quantity = useZoneRoundedPipeLength ? calc.zoneRoundedLengthM
                                                         : calc.roundedLengthM;
                line.unitLabel = "m";
                line.rolls = useZoneRoundedPipeLength ? calc.zoneWholeRolls : calc.wholeRolls;
                line.rollLengthMissing = calc.rollLengthMissing;
                line.unitPrice = calc.unitPrice;
                line.extendedPrice =
                    useZoneRoundedPipeLength ? calc.zoneExtendedCost : calc.extendedCost;
                if (diags != nullptr && !calc.warning.empty()) {
                    addDiagnostic(*diags, DiagnosticSeverity::Warning,
                                  ErrorCode::InvalidArgument, "BOM-ROLL-LEN-MISSING",
                                  calc.warning);
                }
            } else {
                line.quantity = rawQty;
                line.unitLabel = "m";
                line.unitPrice = computeEffectiveCatalogUnitPrice(
                    *base, project.designParameters, project.catalog.supplierMultipliers);
                line.extendedPrice = line.quantity * line.unitPrice;
            }
        } else if (key.group == CatalogGroup::Wires) {
            line.quantity = rawQty;
            line.unitLabel = "m";
            line.unitPrice = computeEffectiveCatalogUnitPrice(
                *base, project.designParameters, project.catalog.supplierMultipliers);
            line.extendedPrice = line.quantity * line.unitPrice;
        } else {
            line.quantity = rawQty;
            line.unitLabel = "ea";
            line.unitPrice = computeEffectiveCatalogUnitPrice(
                *base, project.designParameters, project.catalog.supplierMultipliers);
            line.extendedPrice = line.quantity * line.unitPrice;
        }

        outGrandTotal += line.extendedPrice;
        items.push_back(std::move(line));
    }

    return items;
}

[[nodiscard]] std::string formatRollsCell(const BomLineItem& item) {
    if (item.rolls <= 0) {
        return "-";
    }
    std::string s = std::to_string(item.rolls);
    if (item.rollLengthMissing) {
        s += " (roll length missing)";
    }
    return s;
}

[[nodiscard]] std::string formatBomQuantity(const BomLineItem& item,
                                            const UnitSettings& units,
                                            std::string& outUnitSymbol) {
    if (item.unitLabel == "m") {
        outUnitSymbol = lengthUnitSymbol(units.distance);
        return formatFixed(convertLength(item.quantity, LengthUnit::Meter, units.distance),
                           2);
    }
    outUnitSymbol = item.unitLabel;
    return formatFixed(item.quantity, 0);
}

void appendFittingErrorsSection(const std::vector<JunctionFittingError>& errors,
                                const Project& project,
                                GeneratedReport& report) {
    if (errors.empty()) {
        return;
    }
    const std::string distSym = lengthUnitSymbol(project.units.distance);
    ReportSection sec;
    sec.title = "Fitting Selection Errors";
    sec.metadata.push_back({"Error Count", std::to_string(errors.size())});
    sec.columns = {
        {"uid", "Node UID", true},
        {"type", "Node Type", false},
        {"pos", "Position (" + distSym + ")", false},
        {"reason", "Reason", false},
    };
    for (const auto& err : errors) {
        const Point2D disp = applyDisplayOrigin(err.position, project.workspace);
        const double x = convertLength(disp.x, LengthUnit::Meter, project.units.distance);
        const double y = convertLength(disp.y, LengthUnit::Meter, project.units.distance);
        ReportRow row;
        row.cells = {
            std::to_string(err.nodeId),
            entityTypeLabel(err.nodeType),
            "(" + formatFixed(x, 2) + displayNumberFormat().listSeparator + " " +
                formatFixed(y, 2) + ")",
            err.reason,
        };
        sec.rows.push_back(std::move(row));
        // Two-line unsolved fitting diagnostic: location line, then the cause/port detail line.
        sec.notes.push_back("Problem selecting suitable fitting   X: " + formatFixed(x, 2) +
                            "  Y: " + formatFixed(y, 2));
        sec.notes.push_back("Node #" + std::to_string(err.nodeId) + " (" +
                            entityTypeLabel(err.nodeType) + "): " + err.reason);
    }
    report.sections.push_back(std::move(sec));
}

void appendUsageXBreakdownSection(const std::map<ItemKey, double>& usageXAccum,
                                    const CatalogIndex& idx,
                                    const Project& project,
                                    const CostingReportOptions& options,
                                    AssemblyMemoCache& memo,
                                    GeneratedReport& report) {
    if (!options.expandUsageXAssemblies || usageXAccum.empty()) {
        return;
    }
    ReportSection sec;
    sec.title = "Usage X Assembly Breakdown";
    sec.metadata.push_back({"Usage X Assemblies", std::to_string(usageXAccum.size())});
    sec.columns = {
        {"asm_id", "Assembly ID", false},
        {"group", "Group", false},
        {"id", "Item ID", false},
        {"desc", "Description", false},
        {"qty", "Qty / Length", true},
        {"unit", "Unit", false},
    };

    std::unordered_set<ItemKey, ItemKeyHash> activeStack;
    for (const auto& [xKey, xQty] : usageXAccum) {
        const CatalogItemBase* xBase = idx.findBase(xKey.group, xKey.id);
        if (xBase == nullptr || !xBase->isAssembly || !std::isfinite(xQty) || xQty <= 0.0) {
            continue;
        }
        std::map<ItemKey, double> leaves;
        (void)expandAssemblyLeaves(idx, xKey, *xBase, 0, memo, activeStack,
                                   report.diagnostics, leaves);
        for (const auto& [leafKey, leafUnitQty] : leaves) {
            if (!isGroupIncluded(leafKey.group, options)) {
                continue;
            }
            const CatalogItemBase* leafBase = idx.findBase(leafKey.group, leafKey.id);
            const std::string desc = leafBase ? leafBase->description : leafKey.id;
            const double scaledQty = xQty * leafUnitQty;
            std::string unitSym = "ea";
            std::string qtyStr;
            if (leafKey.group == CatalogGroup::Pipes ||
                leafKey.group == CatalogGroup::Tapes ||
                leafKey.group == CatalogGroup::Wires) {
                unitSym = lengthUnitSymbol(project.units.distance);
                qtyStr = formatFixed(
                    convertLength(scaledQty, LengthUnit::Meter, project.units.distance), 2);
            } else {
                qtyStr = formatFixed(scaledQty, 0);
            }
            ReportRow row;
            row.cells = {
                xKey.id,
                catalogGroupLabel(leafKey.group),
                leafKey.id,
                desc,
                qtyStr,
                unitSym,
            };
            sec.rows.push_back(std::move(row));
        }
    }

    if (!sec.rows.empty()) {
        report.sections.push_back(std::move(sec));
    }
}

void classifyEntitiesByZone(const Project& project,
                            std::unordered_map<EntityId, std::string>& entityToSection,
                            std::vector<std::string>& orderedSectionNames) {
    // Collect Control Valves ordered by zoneName then UID.
    std::vector<std::pair<EntityId, std::string>> valves;
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* cv = std::get_if<ControlValveEntity>(&ent)) {
            const std::string label =
                cv->zoneName.empty() ? ("Zone #" + std::to_string(uid)) : cv->zoneName;
            valves.push_back({uid, label});
        }
    }
    std::sort(valves.begin(), valves.end(),
              [](const auto& a, const auto& b) {
                  if (a.second != b.second) {
                      return a.second < b.second;
                  }
                  return a.first < b.first;
              });

    // Build node -> incident pipes adjacency.
    std::unordered_map<EntityId, std::vector<std::pair<EntityId, EntityId>>> adj;
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            adj[pipe->startNodeId].push_back({uid, pipe->endNodeId});
            if (pipe->endNodeId != pipe->startNodeId) {
                adj[pipe->endNodeId].push_back({uid, pipe->startNodeId});
            }
        }
    }

    orderedSectionNames.push_back("Mainline");

    // Assign mainline pipes first.
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            if (pipe->networkRole == PipeNetworkRole::Mainline) {
                entityToSection[uid] = "Mainline";
            }
        }
    }

    // BFS downstream from each Control Valve through non-Mainline pipes.
    for (const auto& [valveId, zoneLabel] : valves) {
        const std::string secName = "Zone: " + zoneLabel;
        orderedSectionNames.push_back(secName);
        entityToSection[valveId] = secName;

        std::queue<EntityId> q;
        std::unordered_set<EntityId> visited;
        q.push(valveId);
        visited.insert(valveId);

        while (!q.empty()) {
            const EntityId curr = q.front();
            q.pop();
            auto itAdj = adj.find(curr);
            if (itAdj == adj.end()) {
                continue;
            }
            for (const auto& [pipeId, nextNodeId] : itAdj->second) {
                const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pipeId));
                if (pipe == nullptr || pipe->networkRole == PipeNetworkRole::Mainline) {
                    continue;
                }
                if (!entityToSection.contains(pipeId)) {
                    entityToSection[pipeId] = secName;
                }
                if (visited.contains(nextNodeId)) {
                    continue;
                }
                const EntityVariant* nextEnt = project.findEntity(nextNodeId);
                if (nextEnt == nullptr) {
                    continue;
                }
                const EntityType nextType = getEntityType(*nextEnt);
                if (nextType == EntityType::ControlValve ||
                    nextType == EntityType::WaterSupply) {
                    continue;
                }
                visited.insert(nextNodeId);
                if (!entityToSection.contains(nextNodeId)) {
                    entityToSection[nextNodeId] = secName;
                }
                q.push(nextNodeId);
            }
        }
    }

    // Assign every TapeEntity to its startNodeId's parent valve zone (M13).
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
            if (auto it = entityToSection.find(tape->startNodeId);
                it != entityToSection.end()) {
                entityToSection[uid] = it->second;
            }
        }
    }

    // Remaining entities fall into Mainline.
    for (const auto& [uid, ent] : project.entities) {
        if (!entityToSection.contains(uid)) {
            entityToSection[uid] = "Mainline";
        }
    }
}

// ---------- Engine implementation ----------

class BomCostingEngine final : public IBomCostingEngine {
public:
    Result<BomReportResult> generateBomReport(
        BomReportKind kind,
        const Project& project,
        const CostingReportOptions& options,
        const FittingSelectionReport* fittingReport) const override {
        auto res = buildBomReport(kind, project, options, fittingReport);
        if (res.ok() && displayNumberFormat().decimalSeparator != '.') {
            // Machine-readable twin for the XML export: same report built with '.'.
            const ScopedDisplayNumberFormat machine('.');
            auto twin = buildBomReport(kind, project, options, fittingReport);
            if (twin.ok()) {
                auto& rep = res.value->report;
                rep.hasMachineForm = true;
                rep.machineSections = std::move(twin.value->report.sections);
                rep.machineDiagnostics = std::move(twin.value->report.diagnostics);
            }
        }
        return res;
    }

private:
    Result<BomReportResult> buildBomReport(
        BomReportKind kind,
        const Project& project,
        const CostingReportOptions& options,
        const FittingSelectionReport* fittingReport) const {
        const CatalogIndex idx(project.catalog);

        BomReportResult result;
        result.kind = kind;
        result.activePricingBasis = project.designParameters.defaultPricingType;
        result.pricingBasisLabel = pricingBasisLabelFor(result.activePricingBasis);
        if (fittingReport != nullptr) {
            result.fittingErrors = fittingReport->errors;
        }
        result.report.projectName = project.metadata.projectName;
        result.report.activeUnitsSummary = buildUnitsSummary(project.units);

        // Accumulate total unique items across the entire project.
        std::map<ItemKey, double> totalAccum;
        std::map<ItemKey, double> usageXAccum;
        AssemblyMemoCache memo;
        BomElevationResolver elevResolver(project);
        for (const auto& [uid, ent] : project.entities) {
            (void)uid;
            accumulateEntityIntoBucket(project, idx, ent, options, elevResolver,
                                       totalAccum, &usageXAccum, memo,
                                       result.report.diagnostics);
        }

        // REQ-LIM-001: 2,000 unique catalog items cap.
        if (totalAccum.size() > kMaxCostedUniqueItems) {
            return Result<BomReportResult>::failure(
                ErrorCode::LimitExceeded, "Design too big to cost");
        }

        const bool useZoneRounding = (kind == BomReportKind::ZoneMainlineBom);
        result.items = buildBomLines(totalAccum, idx, project, useZoneRounding,
                                     result.grandTotalCost, &result.report.diagnostics);

        switch (kind) {
            case BomReportKind::Bom: {
                result.report.title = "Bill of Materials";
                ReportSection sec;
                sec.title = "Total Quantities";
                sec.metadata.push_back({"Unique Items", std::to_string(result.items.size())});
                sec.columns = {
                    {"group", "Group", false},
                    {"id", "Item ID", false},
                    {"desc", "Description", false},
                    {"wh", "Warehouse Code", false},
                    {"sup", "Supplier", false},
                    {"qty", "Qty / Length", true},
                    {"unit", "Unit", false},
                    {"rolls", "Rolls", true},
                };
                for (const auto& item : result.items) {
                    std::string unitSym;
                    const std::string qtyStr =
                        formatBomQuantity(item, project.units, unitSym);
                    ReportRow row;
                    row.cells = {
                        catalogGroupLabel(item.group),
                        item.itemId,
                        item.description,
                        item.warehouseCode,
                        item.supplierCode,
                        qtyStr,
                        unitSym,
                        formatRollsCell(item),
                    };
                    sec.rows.push_back(std::move(row));
                }
                result.report.sections.push_back(std::move(sec));
                break;
            }

            case BomReportKind::ZoneMainlineBom: {
                result.report.title = "Zone / Mainline BOM";
                std::unordered_map<EntityId, std::string> entityToSec;
                std::vector<std::string> orderedSections;
                classifyEntitiesByZone(project, entityToSec, orderedSections);

                std::map<std::string, std::map<ItemKey, double>> secAccum;
                for (const auto& [uid, ent] : project.entities) {
                    const std::string& secName = entityToSec[uid];
                    accumulateEntityIntoBucket(project, idx, ent, options, elevResolver,
                                               secAccum[secName], nullptr, memo,
                                               result.report.diagnostics);
                }

                for (const auto& secName : orderedSections) {
                    auto it = secAccum.find(secName);
                    if (it == secAccum.end() || it->second.empty()) {
                        continue;
                    }
                    double secTotal = 0.0;
                    const auto secItems =
                        buildBomLines(it->second, idx, project,
                                      /*useZoneRoundedPipeLength=*/true, secTotal,
                                      &result.report.diagnostics);
                    ReportSection sec;
                    sec.title = secName;
                    sec.metadata.push_back(
                        {"Unique Items", std::to_string(secItems.size())});
                    sec.columns = {
                        {"group", "Group", false},
                        {"id", "Item ID", false},
                        {"desc", "Description", false},
                        {"wh", "Warehouse Code", false},
                        {"qty", "Qty / Length", true},
                        {"unit", "Unit", false},
                        {"rolls", "Rolls", true},
                    };
                    for (const auto& item : secItems) {
                        std::string unitSym;
                        const std::string qtyStr =
                            formatBomQuantity(item, project.units, unitSym);
                        ReportRow row;
                        row.cells = {
                            catalogGroupLabel(item.group),
                            item.itemId,
                            item.description,
                            item.warehouseCode,
                            qtyStr,
                            unitSym,
                            formatRollsCell(item),
                        };
                        sec.rows.push_back(std::move(row));
                    }
                    result.report.sections.push_back(std::move(sec));
                }
                break;
            }

            case BomReportKind::BomBySupplier: {
                result.report.title = "BOM by Supplier";
                std::map<std::string, std::vector<const BomLineItem*>> bySupplier;
                for (const auto& item : result.items) {
                    const std::string key =
                        item.supplierCode.empty() ? "(No Supplier)" : item.supplierCode;
                    bySupplier[key].push_back(&item);
                }
                for (const auto& [supCode, list] : bySupplier) {
                    ReportSection sec;
                    sec.title = "Supplier: " + supCode;
                    sec.metadata.push_back({"Supplier Code", supCode});
                    sec.metadata.push_back({"Item Count", std::to_string(list.size())});
                    sec.columns = {
                        {"group", "Group", false},
                        {"id", "Item ID", false},
                        {"desc", "Description", false},
                        {"wh", "Warehouse Code", false},
                        {"qty", "Qty / Length", true},
                        {"unit", "Unit", false},
                        {"rolls", "Rolls", true},
                    };
                    for (const auto* item : list) {
                        std::string unitSym;
                        const std::string qtyStr =
                            formatBomQuantity(*item, project.units, unitSym);
                        ReportRow row;
                        row.cells = {
                            catalogGroupLabel(item->group),
                            item->itemId,
                            item->description,
                            item->warehouseCode,
                            qtyStr,
                            unitSym,
                            item->rolls > 0 ? std::to_string(item->rolls) : "-",
                        };
                        sec.rows.push_back(std::move(row));
                    }
                    result.report.sections.push_back(std::move(sec));
                }
                break;
            }

            case BomReportKind::JunctionBom: {
                result.report.title = "Junction BOM";
                const std::string distSym = lengthUnitSymbol(project.units.distance);

                // Collect unrounded pipe lengths incident to each node.
                std::unordered_map<EntityId, std::vector<EntityId>> nodePipes;
                for (const auto& [pipeId, ent] : project.entities) {
                    if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                        nodePipes[pipe->startNodeId].push_back(pipeId);
                        if (pipe->endNodeId != pipe->startNodeId) {
                            nodePipes[pipe->endNodeId].push_back(pipeId);
                        }
                    }
                }

                for (const auto& [nodeId, ent] : project.entities) {
                    const EntityType nt = getEntityType(ent);
                    if (!isHydraulicNode(nt)) {
                        continue;
                    }
                    std::map<ItemKey, double> nodeAccum;
                    std::unordered_set<ItemKey, ItemKeyHash> activeStack;

                    // Add unrounded connected pipe lengths if pipes are included.
                    if (auto pIt = nodePipes.find(nodeId); pIt != nodePipes.end()) {
                        for (EntityId pipeId : pIt->second) {
                            const auto* pipe =
                                std::get_if<PipeEntity>(project.findEntity(pipeId));
                            if (pipe == nullptr) {
                                continue;
                            }
                            const double rawLen3d =
                                computePipeEntityLength3d(project, *pipe, elevResolver);
                            accumulateCatalogQuantity(idx, CatalogGroup::Pipes,
                                                      pipe->catalogPipeId, rawLen3d,
                                                      options, nodeAccum, nullptr, memo,
                                                      activeStack,
                                                      result.report.diagnostics);
                        }
                    }

                    // Add node component & selected fittings.
                    accumulateEntityIntoBucket(project, idx, ent, options, elevResolver,
                                               nodeAccum, nullptr, memo,
                                               result.report.diagnostics);

                    if (nodeAccum.empty()) {
                        continue;
                    }

                    const Point2D disp =
                        applyDisplayOrigin(getNodePos(ent), project.workspace);
                    const double dispX =
                        convertLength(disp.x, LengthUnit::Meter, project.units.distance);
                    const double dispY =
                        convertLength(disp.y, LengthUnit::Meter, project.units.distance);

                    ReportSection sec;
                    sec.title = entityTypeLabel(nt) + " #" + std::to_string(nodeId);
                    sec.metadata.push_back({"UID", std::to_string(nodeId)});
                    sec.metadata.push_back({"Type", entityTypeLabel(nt)});
                    sec.metadata.push_back(
                        {"X (" + distSym + ")", formatFixed(dispX, 2)});
                    sec.metadata.push_back(
                        {"Y (" + distSym + ")", formatFixed(dispY, 2)});
                    sec.columns = {
                        {"group", "Group", false},
                        {"id", "Item ID", false},
                        {"desc", "Description", false},
                        {"qty", "Unrounded Qty / Length", true},
                        {"unit", "Unit", false},
                    };

                    for (const auto& [key, qty] : nodeAccum) {
                        const CatalogItemBase* base = idx.findBase(key.group, key.id);
                        const std::string desc = base ? base->description : key.id;
                        std::string unitSym = "ea";
                        std::string qtyStr;
                        if (key.group == CatalogGroup::Pipes ||
                            key.group == CatalogGroup::Tapes ||
                            key.group == CatalogGroup::Wires) {
                            unitSym = distSym;
                            qtyStr = formatFixed(
                                convertLength(qty, LengthUnit::Meter,
                                              project.units.distance),
                                3);
                        } else {
                            qtyStr = formatFixed(qty, 0);
                        }
                        ReportRow row;
                        row.cells = {
                            catalogGroupLabel(key.group),
                            key.id,
                            desc,
                            qtyStr,
                            unitSym,
                        };
                        sec.rows.push_back(std::move(row));
                    }
                    result.report.sections.push_back(std::move(sec));
                }
                break;
            }

            case BomReportKind::BomWithCosts: {
                result.report.title = "BOM with Costs";
                ReportSection sec;
                sec.title = "Costed Bill of Materials";
                sec.metadata.push_back({"Pricing Basis", result.pricingBasisLabel});
                sec.metadata.push_back(
                    {"Grand Total", formatCurrency(result.grandTotalCost)});
                sec.metadata.push_back(
                    {"Unique Items", std::to_string(result.items.size())});
                sec.columns = {
                    {"group", "Group", false},
                    {"id", "Item ID", false},
                    {"desc", "Description", false},
                    {"wh", "Warehouse Code", false},
                    {"sup", "Supplier", false},
                    {"qty", "Qty / Length", true},
                    {"unit", "Unit", false},
                    {"rolls", "Rolls", true},
                    {"unitPrice", "Unit Price", true},
                    {"extPrice", "Extended Price", true},
                };
                for (const auto& item : result.items) {
                    std::string unitSym;
                    const std::string qtyStr =
                        formatBomQuantity(item, project.units, unitSym);
                    ReportRow row;
                    row.cells = {
                        catalogGroupLabel(item.group),
                        item.itemId,
                        item.description,
                        item.warehouseCode,
                        item.supplierCode,
                        qtyStr,
                        unitSym,
                        formatRollsCell(item),
                        formatCurrency(item.unitPrice),
                        formatCurrency(item.extendedPrice),
                    };
                    sec.rows.push_back(std::move(row));
                }
                ReportRow totalRow;
                totalRow.cells = {"", "", "GRAND TOTAL", "", "", "", "", "", "",
                                  formatCurrency(result.grandTotalCost)};
                sec.rows.push_back(std::move(totalRow));
                result.report.sections.push_back(std::move(sec));
                break;
            }
        }

        // Append Usage X Assembly Breakdown section before fitting errors (FQHelp Â§3.7.3.1).
        appendUsageXBreakdownSection(usageXAccum, idx, project, options, memo,
                                     result.report);

        // Attach fitting selection errors (if any) to every report.
        if (options.includeFittingSelectionErrors) {
            appendFittingErrorsSection(result.fittingErrors, project, result.report);
        }

        // Standard project header block appended to the first section when populated
        // (matching hydraulic_reports.cpp and REPORTS_TEMPLATES_AND_UI_APPENDICES.md).
        if (!result.report.sections.empty()) {
            const auto& md = project.metadata;
            const auto& dd = md.designDetails;
            const std::pair<const char*, const std::string*> headerFields[] = {
                {"Client", &md.client.name},
                {"Site", &dd.title},
                {"Designer", &dd.designer},
                {"Job Address", &dd.jobAddress},
                {"Quote Number", &dd.quoteNumber},
                {"Date", &dd.designDateIso},
                {"Description", &dd.description},
                {"Notes / Comments", &dd.notes},
            };
            for (const auto& [label, value] : headerFields) {
                if (!value->empty()) {
                    result.report.sections.front().metadata.emplace_back(label, *value);
                }
            }
        }

        // Entities are accumulated into several buckets (total, per zone, per
        // junction), so the same warning can be raised repeatedly: dedupe.
        {
            auto& dg = result.report.diagnostics;
            std::vector<Diagnostic> unique;
            for (auto& d : dg) {
                const bool seen = std::any_of(
                    unique.begin(), unique.end(), [&](const Diagnostic& u) {
                        return u.severity == d.severity && u.code == d.code &&
                               u.ruleId == d.ruleId && u.message == d.message;
                    });
                if (!seen) {
                    unique.push_back(std::move(d));
                }
            }
            dg = std::move(unique);
        }
        return Result<BomReportResult>::success(std::move(result));
    }
};

}  // namespace

std::unique_ptr<IBomCostingEngine> createBomCostingEngine() {
    return std::make_unique<BomCostingEngine>();
}

}  // namespace irrigation::core
