// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/fitting_selection.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "node_topology.hpp"
#include "elevation_resolver.hpp"

namespace irrigation::core {

namespace {

// User-facing number text: classic-locale formatting, then the display decimal separator.
std::string displayNumber(double v, int precision = 6) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss.precision(precision);
    oss << v;
    return localizeDecimalPoint(oss.str());
}

std::string displayPair(double x, double y, int precision = 6) {
    return "(" + displayNumber(x, precision) + std::string(1, displayNumberFormat().listSeparator) +
           " " + displayNumber(y, precision) + ")";
}

constexpr std::size_t kMaxCandidatesPerGroup = 40;
constexpr std::size_t kMaxDistinctFittingsPerJunction = 40;
constexpr int kMaxCouplerChainLength = 3;
constexpr int kMaxElbowsInBend = 3;
constexpr int kMaxBendElements = 15;
constexpr double kDiaTolMm = 1e-6;
constexpr double kCostTieTol = 1e-9;
constexpr double kAngleEps = 1e-6;
constexpr double kFallbackMaxAngleDeg = 5.0;

// ---------- String & classification helpers ----------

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

[[nodiscard]] std::string toLowerAscii(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char c : input) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

[[nodiscard]] bool isEnabledFitting(const CatalogItemBase& base) {
    const std::string usage = toUpperTrimmed(base.usageCode);
    return usage == "Y" || usage == "A" || usage == "X";
}

[[nodiscard]] bool isEndCapCoupler(const CouplerCatalogItem& c) {
    return c.minorPort.isEmpty() || c.minorPort.isNone();
}

[[nodiscard]] bool isFittingCapableEntity(EntityType type) {
    switch (type) {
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

[[nodiscard]] bool isHydraulicNodeEntity(EntityType type) {
    return type == EntityType::WaterSupply || isFittingCapableEntity(type);
}

[[nodiscard]] std::vector<SelectedFittingRecord>* getEntityFittingsMutable(
    EntityVariant& entity) {
    return std::visit(
        [](auto& e) -> std::vector<SelectedFittingRecord>* {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return &e.selectedFittings;
            } else {
                return nullptr;
            }
        },
        entity);
}

[[nodiscard]] const std::vector<SelectedFittingRecord>* getEntityFittingsConst(
    const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> const std::vector<SelectedFittingRecord>* {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return &e.selectedFittings;
            } else {
                return nullptr;
            }
        },
        entity);
}

[[nodiscard]] Point2D getNodePosition(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> Point2D {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.position;
            } else {
                return Point2D{0.0, 0.0};
            }
        },
        entity);
}

[[nodiscard]] std::string formatEntityType(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply: return "WaterSupply";
        case EntityType::ControlValve: return "ControlValve";
        case EntityType::Outlet: return "Outlet";
        case EntityType::Pump: return "Pump";
        case EntityType::MiscHydraulic: return "MiscHydraulic";
        case EntityType::HydraulicJunction: return "HydraulicJunction";
        default: return "Unknown";
    }
}

[[nodiscard]] std::string formatPortShort(const ConnectionPort& p) {
    if (p.isNone()) {
        return "NONE";
    }
    if (p.isEmpty()) {
        return "<empty>";
    }
    std::ostringstream oss;
    oss << displayNumber(p.nominalDiameterMm) << "mm " << p.matchingCode << " ";
    if (p.gender == ConnectionGender::Male) {
        oss << "M";
    } else if (p.gender == ConnectionGender::Female) {
        oss << "F";
    } else {
        oss << "-";
    }
    oss << " " << p.connectionType;
    return oss.str();
}

void addDiagnostic(std::vector<Diagnostic>& diags,
                   DiagnosticSeverity severity,
                   ErrorCode code,
                   std::string ruleId,
                   std::string message,
                   std::optional<EntityId> entityId = std::nullopt,
                   std::optional<Point2D> location = std::nullopt) {
    Diagnostic d;
    d.severity = severity;
    d.code = code;
    d.ruleId = std::move(ruleId);
    d.message = std::move(message);
    d.entityId = entityId;
    d.location = location;
    diags.push_back(std::move(d));
}

// ---------- Port keys & equality ----------

[[nodiscard]] std::int64_t diaKey(double diaMm) {
    return static_cast<std::int64_t>(std::llround(diaMm * 1000.0));
}

struct PortKey {
    std::string matchingCode;
    ConnectionGender gender = ConnectionGender::None;
    std::string connectionType;
    std::int64_t diameterKey = 0;

    bool operator==(const PortKey& other) const = default;
};

struct PortKeyHash {
    std::size_t operator()(const PortKey& k) const noexcept {
        std::size_t h = std::hash<std::string>{}(k.matchingCode);
        h ^= (std::hash<int>{}(static_cast<int>(k.gender)) + 0x9e3779b9 + (h << 6) + (h >> 2));
        h ^= (std::hash<std::string>{}(k.connectionType) + 0x9e3779b9 + (h << 6) + (h >> 2));
        h ^= (std::hash<std::int64_t>{}(k.diameterKey) + 0x9e3779b9 + (h << 6) + (h >> 2));
        return h;
    }
};

[[nodiscard]] PortKey makePortKey(const ConnectionPort& p) {
    return PortKey{p.matchingCode, p.gender, p.connectionType, diaKey(p.nominalDiameterMm)};
}

[[nodiscard]] ConnectionGender oppositeGender(ConnectionGender g) {
    if (g == ConnectionGender::Male) {
        return ConnectionGender::Female;
    }
    if (g == ConnectionGender::Female) {
        return ConnectionGender::Male;
    }
    return ConnectionGender::None;
}

[[nodiscard]] std::optional<PortKey> matingTargetKey(const ConnectionPort& p) {
    if (p.isNone() || p.isEmpty()) {
        return std::nullopt;
    }
    const ConnectionGender opp = oppositeGender(p.gender);
    if (opp == ConnectionGender::None) {
        return std::nullopt;
    }
    return PortKey{p.matchingCode, opp, p.connectionType, diaKey(p.nominalDiameterMm)};
}

[[nodiscard]] bool portsSameSpec(const ConnectionPort& a, const ConnectionPort& b) {
    return a.matchingCode == b.matchingCode &&
           a.connectionType == b.connectionType &&
           a.gender == b.gender &&
           std::abs(a.nominalDiameterMm - b.nominalDiameterMm) <= kDiaTolMm;
}

[[nodiscard]] bool portsSameDiameter(const ConnectionPort& a, const ConnectionPort& b) {
    return std::abs(a.nominalDiameterMm - b.nominalDiameterMm) <= kDiaTolMm;
}

// ---------- Solution accumulator & ranking ----------

struct Solution {
    std::vector<SelectedFittingRecord> records;
    // Unit price of each distinct item (needed to re-cost a truncated list).
    std::vector<std::pair<CatalogItemId, double>> unitPrices;
    // Distinct items that are assemblies (needed to re-count a truncated list).
    std::vector<CatalogItemId> assemblyItems;
    double totalCost = 0.0;
    int totalElements = 0;
    int assemblyCount = 0;

    void addItem(const CatalogItemId& id, double unitPrice, bool isAssembly, int qty = 1) {
        if (qty <= 0) {
            return;
        }
        totalCost += unitPrice * static_cast<double>(qty);
        totalElements += qty;
        if (isAssembly) {
            assemblyCount += qty;
            if (!isAssemblyItem(id)) {
                assemblyItems.push_back(id);
            }
        }
        for (auto& rec : records) {
            if (rec.itemId == id) {
                rec.quantity += qty;
                return;
            }
        }
        SelectedFittingRecord rec;
        rec.itemId = id;
        rec.quantity = qty;
        records.push_back(std::move(rec));
        unitPrices.emplace_back(id, unitPrice);
    }

    void mergeFrom(const Solution& other) {
        totalCost += other.totalCost;
        totalElements += other.totalElements;
        assemblyCount += other.assemblyCount;
        for (const auto& id : other.assemblyItems) {
            if (!isAssemblyItem(id)) {
                assemblyItems.push_back(id);
            }
        }
        for (const auto& rec : other.records) {
            bool merged = false;
            for (auto& dst : records) {
                if (dst.itemId == rec.itemId) {
                    dst.quantity += rec.quantity;
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                records.push_back(rec);
                unitPrices.emplace_back(rec.itemId, other.unitPriceOf(rec.itemId));
            }
        }
    }

    [[nodiscard]] bool isAssemblyItem(const CatalogItemId& id) const {
        return std::find(assemblyItems.begin(), assemblyItems.end(), id) != assemblyItems.end();
    }

    [[nodiscard]] double unitPriceOf(const CatalogItemId& id) const {
        for (const auto& [pid, price] : unitPrices) {
            if (pid == id) {
                return price;
            }
        }
        return 0.0;
    }

    // Keeps only the first maxRecords distinct items and re-costs the solution so
    // totalCost, totalElements and assemblyCount match the records actually retained.
    void truncate(std::size_t maxRecords) {
        if (records.size() <= maxRecords) {
            return;
        }
        records.resize(maxRecords);
        totalCost = 0.0;
        totalElements = 0;
        assemblyCount = 0;
        for (const auto& rec : records) {
            totalCost += unitPriceOf(rec.itemId) * static_cast<double>(rec.quantity);
            totalElements += rec.quantity;
            if (isAssemblyItem(rec.itemId)) {
                assemblyCount += rec.quantity;
            }
        }
    }

    void canonicalize() {
        std::sort(records.begin(), records.end(),
                  [](const SelectedFittingRecord& a, const SelectedFittingRecord& b) {
                      return a.itemId < b.itemId;
                  });
    }
};

[[nodiscard]] bool isBetterSolution(const Solution& a, const Solution& b) {
    if (std::abs(a.totalCost - b.totalCost) > kCostTieTol) {
        return a.totalCost < b.totalCost;
    }
    if (a.assemblyCount != b.assemblyCount) {
        return a.assemblyCount > b.assemblyCount;
    }
    if (a.totalElements != b.totalElements) {
        return a.totalElements < b.totalElements;
    }
    Solution ca = a;
    Solution cb = b;
    ca.canonicalize();
    cb.canonicalize();
    const std::size_t n = std::min(ca.records.size(), cb.records.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (ca.records[i].itemId != cb.records[i].itemId) {
            return ca.records[i].itemId < cb.records[i].itemId;
        }
        if (ca.records[i].quantity != cb.records[i].quantity) {
            return ca.records[i].quantity < cb.records[i].quantity;
        }
    }
    return ca.records.size() < cb.records.size();
}

void updateBest(std::optional<Solution>& best, const Solution& candidate) {
    if (!best.has_value() || isBetterSolution(candidate, *best)) {
        best = candidate;
    }
}

// ---------- Geometry helpers ----------

[[nodiscard]] double normalizeAngleDeg360(double deg) {
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    return r;
}

[[nodiscard]] double angleBetweenUnitVectorsDeg(double x1, double y1, double x2, double y2) {
    const double dot = std::clamp(x1 * x2 + y1 * y2, -1.0, 1.0);
    return std::acos(dot) * (180.0 / std::numbers::pi);
}

[[nodiscard]] double ccwDeltaDeg(double fromDeg, double toDeg) {
    return normalizeAngleDeg360(toDeg - fromDeg);
}

struct IncidentEdge {
    EntityId pipeId = kInvalidEntityId;
    EntityId otherNodeId = kInvalidEntityId;
    double dirX = 1.0;
    double dirY = 0.0;
    double angleDeg = 0.0;  // [0, 360) CCW from +X
    double length2dM = 0.0;
    ConnectionPort port;
    std::string pipeType;
    double nominalDiameterMm = 0.0;
    double maxAngleDeg = kFallbackMaxAngleDeg;
};

[[nodiscard]] double edgeDeflectionDeg(const IncidentEdge& a, const IncidentEdge& b) {
    // 0 deg = straight continuation (opposite outgoing vectors, 180 deg apart)
    // 180 deg = folded back on itself (same outgoing vector, 0 deg apart)
    const double inter = angleBetweenUnitVectorsDeg(a.dirX, a.dirY, b.dirX, b.dirY);
    return 180.0 - inter;
}

// ---------- Fitting catalog cache ----------

template <typename ItemT>
struct PricedItem {
    const ItemT* item = nullptr;
    double unitPrice = 0.0;
    bool isAssembly = false;
};

struct CouplerEdge {
    const PricedItem<CouplerCatalogItem>* priced = nullptr;
    ConnectionPort enterPort;
    ConnectionPort exitPort;
};

struct FittingCatalogIndex {
    std::unordered_map<CatalogItemId, const PipeCatalogItem*> pipes;
    std::unordered_map<CatalogItemId, const ValveCatalogItem*> valves;
    std::unordered_map<CatalogItemId, const PumpCatalogItem*> pumps;
    std::unordered_map<CatalogItemId, const OtherHydraulicCatalogItem*> otherHyd;
    std::unordered_map<CatalogItemId, const OutletCatalogItem*> outlets;
    std::unordered_map<CatalogItemId, const OutletConnectorCatalogItem*> risers;
    std::unordered_map<std::string, const PipeFittingMatchEntry*> matchByPipeType;

    std::vector<PricedItem<CouplerCatalogItem>> couplers;
    std::vector<PricedItem<CouplerCatalogItem>> endCaps;
    std::vector<PricedItem<ElbowCatalogItem>> elbows;
    std::vector<PricedItem<ElbowCatalogItem>> equalDiaElbows;
    std::vector<PricedItem<TeeCatalogItem>> tees;
    std::vector<PricedItem<CrossCatalogItem>> crosses;
    std::vector<PricedItem<LateralTakeOffCatalogItem>> ltos;

    // Adjacency index for fast straight coupler/adapter chain lookup.
    // Key = mating target PortKey needed to enter the coupler edge.
    std::unordered_map<PortKey, std::vector<CouplerEdge>, PortKeyHash> couplerByEnterKey;

    // Equal-diameter elbow groups keyed by (matchingCode, connectionType, diaKey).
    std::unordered_map<std::string, std::vector<const PricedItem<ElbowCatalogItem>*>>
        equalElbowsByGroup;
};

template <typename ItemT>
void collectEnabledGroup(const std::vector<ItemT>& source,
                         const char* groupName,
                         const DesignParameters& params,
                         const std::vector<SupplierMultiplierEntry>& suppliers,
                         std::vector<PricedItem<ItemT>>& dest,
                         std::vector<Diagnostic>& diags) {
    std::size_t enabledTotal = 0;
    for (const auto& item : source) {
        if (!isEnabledFitting(item.base)) {
            continue;
        }
        ++enabledTotal;
        if (dest.size() < kMaxCandidatesPerGroup) {
            PricedItem<ItemT> p;
            p.item = &item;
            p.unitPrice = computeEffectiveCatalogUnitPrice(item.base, params, suppliers);
            p.isAssembly = item.base.isAssembly;
            dest.push_back(p);
        }
    }
    if (enabledTotal > kMaxCandidatesPerGroup) {
        std::ostringstream oss;
        oss << "Catalog group '" << groupName << "' has " << enabledTotal
            << " enabled fittings; evaluating only the first "
            << kMaxCandidatesPerGroup << " candidates (REQ-LIM-001).";
        addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                      "REQ-LIM-001", oss.str());
    }
}

[[nodiscard]] FittingCatalogIndex buildCatalogIndex(const Project& project,
                                                    std::vector<Diagnostic>& diags) {
    FittingCatalogIndex idx;
    const CatalogSnapshot& cat = project.catalog;

    for (const auto& p : cat.pipes) {
        idx.pipes[p.base.id] = &p;
    }
    for (const auto& v : cat.valves) {
        idx.valves[v.base.id] = &v;
    }
    for (const auto& p : cat.pumps) {
        idx.pumps[p.base.id] = &p;
    }
    for (const auto& oh : cat.otherHydraulics) {
        idx.otherHyd[oh.base.id] = &oh;
    }
    for (const auto& o : cat.outlets) {
        idx.outlets[o.base.id] = &o;
    }
    for (const auto& r : cat.outletConnectors) {
        idx.risers[r.base.id] = &r;
    }
    for (const auto& m : cat.pipeFittingMatches) {
        idx.matchByPipeType[m.pipeType] = &m;
    }

    std::vector<PricedItem<CouplerCatalogItem>> allCouplers;
    collectEnabledGroup(cat.couplers, "Couplers", project.designParameters,
                        cat.supplierMultipliers, allCouplers, diags);
    idx.couplers.reserve(allCouplers.size());
    idx.endCaps.reserve(allCouplers.size());
    for (const auto& c : allCouplers) {
        if (isEndCapCoupler(*c.item)) {
            idx.endCaps.push_back(c);
        } else {
            idx.couplers.push_back(c);
        }
    }

    // Build bidirectional adjacency after idx.couplers has final addresses.
    for (const auto& c : idx.couplers) {
        if (!c.item->majorPort.isEmpty() && !c.item->majorPort.isNone() &&
            !c.item->minorPort.isEmpty() && !c.item->minorPort.isNone()) {
            idx.couplerByEnterKey[makePortKey(c.item->majorPort)].push_back(
                CouplerEdge{&c, c.item->majorPort, c.item->minorPort});
            if (!portsSameSpec(c.item->majorPort, c.item->minorPort)) {
                idx.couplerByEnterKey[makePortKey(c.item->minorPort)].push_back(
                    CouplerEdge{&c, c.item->minorPort, c.item->majorPort});
            }
        }
    }

    collectEnabledGroup(cat.elbows, "Elbows", project.designParameters,
                        cat.supplierMultipliers, idx.elbows, diags);
    for (const auto& e : idx.elbows) {
        if (!e.item->majorPort.isEmpty() && !e.item->majorPort.isNone() &&
            !e.item->minorPort.isEmpty() && !e.item->minorPort.isNone() &&
            portsSameDiameter(e.item->majorPort, e.item->minorPort) &&
            e.item->majorPort.matchingCode == e.item->minorPort.matchingCode &&
            e.item->majorPort.connectionType == e.item->minorPort.connectionType) {
            idx.equalDiaElbows.push_back(e);
        }
    }
    for (const auto& e : idx.equalDiaElbows) {
        const std::string gKey =
            e.item->majorPort.matchingCode + "|" +
            e.item->majorPort.connectionType + "|" +
            std::to_string(diaKey(e.item->majorPort.nominalDiameterMm));
        idx.equalElbowsByGroup[gKey].push_back(&e);
    }

    collectEnabledGroup(cat.tees, "Tees", project.designParameters,
                        cat.supplierMultipliers, idx.tees, diags);
    collectEnabledGroup(cat.crosses, "Crosses", project.designParameters,
                        cat.supplierMultipliers, idx.crosses, diags);
    collectEnabledGroup(cat.lateralTakeOffs, "LateralTakeOffs", project.designParameters,
                        cat.supplierMultipliers, idx.ltos, diags);

    return idx;
}

[[nodiscard]] bool derivePipePort(const PipeCatalogItem& pipeCat,
                                  const FittingCatalogIndex& idx,
                                  ConnectionPort& outPort,
                                  double& outMaxAngleDeg) {
    auto it = idx.matchByPipeType.find(pipeCat.pipeType);
    if (it != idx.matchByPipeType.end()) {
        const PipeFittingMatchEntry& entry = *it->second;
        outPort.matchingCode = entry.fittingType;
        outPort.gender = entry.gender;
        outPort.connectionType = entry.connectionType;
        outPort.nominalDiameterMm = pipeCat.nominalDiameterMm;
        outMaxAngleDeg = entry.maxAngleDeg;
        return true;
    }
    // Fallback per spec: matchingCode = pipeType, Male, "S", nominalDiameterMm.
    outPort.matchingCode = pipeCat.pipeType;
    outPort.gender = ConnectionGender::Male;
    outPort.connectionType = "S";
    outPort.nominalDiameterMm = pipeCat.nominalDiameterMm;
    outMaxAngleDeg = kFallbackMaxAngleDeg;
    return false;
}

// ---------- Coupler / adapter chain solver (0..maxLen items) ----------

[[nodiscard]] std::optional<Solution> findBestCouplerChain(
    const FittingCatalogIndex& idx,
    const ConnectionPort& fromPort,
    const ConnectionPort& toPort,
    int maxLen = kMaxCouplerChainLength) {
    if (fromPort.isNone() || toPort.isNone()) {
        return Solution{};
    }
    if (fromPort.isEmpty() || toPort.isEmpty()) {
        return std::nullopt;
    }
    if (portsCanMate(fromPort, toPort)) {
        return Solution{};
    }
    if (maxLen <= 0) {
        return std::nullopt;
    }

    std::optional<Solution> best;

    const auto enterKey1 = matingTargetKey(fromPort);
    if (!enterKey1.has_value()) {
        return std::nullopt;
    }
    auto it1 = idx.couplerByEnterKey.find(*enterKey1);
    if (it1 == idx.couplerByEnterKey.end()) {
        return std::nullopt;
    }

    const PortKey fromKey = makePortKey(fromPort);

    for (const CouplerEdge& e1 : it1->second) {
        // Depth 1
        if (portsCanMate(e1.exitPort, toPort)) {
            Solution s;
            s.addItem(e1.priced->item->base.id, e1.priced->unitPrice,
                      e1.priced->isAssembly, 1);
            updateBest(best, s);
            continue;
        }
        if (maxLen < 2) {
            continue;
        }
        const PortKey exit1Key = makePortKey(e1.exitPort);
        if (exit1Key == fromKey) {
            continue;
        }
        const auto enterKey2 = matingTargetKey(e1.exitPort);
        if (!enterKey2.has_value()) {
            continue;
        }
        auto it2 = idx.couplerByEnterKey.find(*enterKey2);
        if (it2 == idx.couplerByEnterKey.end()) {
            continue;
        }
        // Depth 2
        for (const CouplerEdge& e2 : it2->second) {
            if (best.has_value() &&
                e1.priced->unitPrice + e2.priced->unitPrice > best->totalCost + kCostTieTol) {
                continue;
            }
            if (portsCanMate(e2.exitPort, toPort)) {
                Solution s;
                s.addItem(e1.priced->item->base.id, e1.priced->unitPrice,
                          e1.priced->isAssembly, 1);
                s.addItem(e2.priced->item->base.id, e2.priced->unitPrice,
                          e2.priced->isAssembly, 1);
                updateBest(best, s);
                continue;
            }
            if (maxLen < 3) {
                continue;
            }
            const PortKey exit2Key = makePortKey(e2.exitPort);
            if (exit2Key == fromKey || exit2Key == exit1Key) {
                continue;
            }
            const auto enterKey3 = matingTargetKey(e2.exitPort);
            if (!enterKey3.has_value()) {
                continue;
            }
            auto it3 = idx.couplerByEnterKey.find(*enterKey3);
            if (it3 == idx.couplerByEnterKey.end()) {
                continue;
            }
            // Depth 3
            for (const CouplerEdge& e3 : it3->second) {
                if (best.has_value() &&
                    e1.priced->unitPrice + e2.priced->unitPrice + e3.priced->unitPrice >
                        best->totalCost + kCostTieTol) {
                    continue;
                }
                if (portsCanMate(e3.exitPort, toPort)) {
                    Solution s;
                    s.addItem(e1.priced->item->base.id, e1.priced->unitPrice,
                              e1.priced->isAssembly, 1);
                    s.addItem(e2.priced->item->base.id, e2.priced->unitPrice,
                              e2.priced->isAssembly, 1);
                    s.addItem(e3.priced->item->base.id, e3.priced->unitPrice,
                              e3.priced->isAssembly, 1);
                    updateBest(best, s);
                }
            }
        }
    }

    return best;
}

// ---------- Bend solver (single elbow, else up to 3 equal-dia elbows) ----------

[[nodiscard]] std::optional<Solution> findBestBendSolution(
    const FittingCatalogIndex& idx,
    const ConnectionPort& p0,
    const ConnectionPort& p1,
    double targetAngleDeg,
    double angleTolDeg,
    int maxTotalElements = kMaxBendElements) {
    if (p0.isNone() || p1.isNone()) {
        return Solution{};
    }

    // Priority 1: Single plain or reducing elbow within bendAngleDeg +/- angleTolDeg
    std::optional<Solution> bestSingle;
    for (const auto& e : idx.elbows) {
        if (std::abs(e.item->bendAngleDeg - targetAngleDeg) > angleTolDeg + kAngleEps) {
            continue;
        }
        auto tryOrientation = [&](const ConnectionPort& ea, const ConnectionPort& eb) {
            auto c0 = findBestCouplerChain(idx, p0, ea, kMaxCouplerChainLength);
            if (!c0.has_value()) {
                return;
            }
            auto c1 = findBestCouplerChain(idx, p1, eb, kMaxCouplerChainLength);
            if (!c1.has_value()) {
                return;
            }
            Solution s;
            s.addItem(e.item->base.id, e.unitPrice, e.isAssembly, 1);
            s.mergeFrom(*c0);
            s.mergeFrom(*c1);
            if (s.totalElements <= maxTotalElements) {
                updateBest(bestSingle, s);
            }
        };
        tryOrientation(e.item->majorPort, e.item->minorPort);
        if (!portsSameSpec(e.item->majorPort, e.item->minorPort)) {
            tryOrientation(e.item->minorPort, e.item->majorPort);
        }
    }
    if (bestSingle.has_value()) {
        return bestSingle;
    }

    // Priority 2: Up to 3 equal-diameter elbows (ignoring gender during angle composition)
    // + straight coupler/reducer chains on outer ports (<= maxTotalElements).
    std::optional<Solution> bestMulti;
    for (const auto& [gKey, grp] : idx.equalElbowsByGroup) {
        (void)gKey;
        const std::size_t m = grp.size();

        // Precompute outer coupler chain from p0 and p1 to each elbow's port(s).
        struct OuterChain {
            std::optional<Solution> toMajor;
            std::optional<Solution> toMinor;
        };
        std::vector<OuterChain> fromP0(m);
        std::vector<OuterChain> fromP1(m);
        for (std::size_t i = 0; i < m; ++i) {
            const auto& elb = *grp[i]->item;
            fromP0[i].toMajor =
                findBestCouplerChain(idx, p0, elb.majorPort, kMaxCouplerChainLength);
            fromP0[i].toMinor = portsSameSpec(elb.majorPort, elb.minorPort)
                                    ? fromP0[i].toMajor
                                    : findBestCouplerChain(idx, p0, elb.minorPort,
                                                           kMaxCouplerChainLength);
            fromP1[i].toMajor =
                findBestCouplerChain(idx, p1, elb.majorPort, kMaxCouplerChainLength);
            fromP1[i].toMinor = portsSameSpec(elb.majorPort, elb.minorPort)
                                    ? fromP1[i].toMajor
                                    : findBestCouplerChain(idx, p1, elb.minorPort,
                                                           kMaxCouplerChainLength);
        }

        auto bestOuter = [](const OuterChain& oc) -> const std::optional<Solution>& {
            if (oc.toMajor.has_value() && oc.toMinor.has_value()) {
                return isBetterSolution(*oc.toMajor, *oc.toMinor) ? oc.toMajor : oc.toMinor;
            }
            return oc.toMajor.has_value() ? oc.toMajor : oc.toMinor;
        };

        // 2 equal-diameter elbows
        for (std::size_t i = 0; i < m; ++i) {
            const auto& c0 = bestOuter(fromP0[i]);
            if (!c0.has_value()) {
                continue;
            }
            for (std::size_t j = 0; j < m; ++j) {
                const auto& c1 = bestOuter(fromP1[j]);
                if (!c1.has_value()) {
                    continue;
                }
                const double sumAngle =
                    grp[i]->item->bendAngleDeg + grp[j]->item->bendAngleDeg;
                if (std::abs(sumAngle - targetAngleDeg) > angleTolDeg + kAngleEps) {
                    continue;
                }
                Solution s;
                s.addItem(grp[i]->item->base.id, grp[i]->unitPrice, grp[i]->isAssembly, 1);
                s.addItem(grp[j]->item->base.id, grp[j]->unitPrice, grp[j]->isAssembly, 1);
                s.mergeFrom(*c0);
                s.mergeFrom(*c1);
                if (s.totalElements <= maxTotalElements) {
                    updateBest(bestMulti, s);
                }
            }
        }

        // 3 equal-diameter elbows
        if constexpr (kMaxElbowsInBend >= 3) {
            for (std::size_t i = 0; i < m; ++i) {
                const auto& c0 = bestOuter(fromP0[i]);
                if (!c0.has_value()) {
                    continue;
                }
                for (std::size_t k = 0; k < m; ++k) {
                    const auto& c1 = bestOuter(fromP1[k]);
                    if (!c1.has_value()) {
                        continue;
                    }
                    const double baseAngle =
                        grp[i]->item->bendAngleDeg + grp[k]->item->bendAngleDeg;
                    const double baseCost =
                        grp[i]->unitPrice + grp[k]->unitPrice + c0->totalCost + c1->totalCost;
                    if (bestMulti.has_value() &&
                        baseCost > bestMulti->totalCost + kCostTieTol) {
                        continue;
                    }
                    for (std::size_t j = 0; j < m; ++j) {
                        const double sumAngle = baseAngle + grp[j]->item->bendAngleDeg;
                        if (std::abs(sumAngle - targetAngleDeg) > angleTolDeg + kAngleEps) {
                            continue;
                        }
                        Solution s;
                        s.addItem(grp[i]->item->base.id, grp[i]->unitPrice,
                                  grp[i]->isAssembly, 1);
                        s.addItem(grp[j]->item->base.id, grp[j]->unitPrice,
                                  grp[j]->isAssembly, 1);
                        s.addItem(grp[k]->item->base.id, grp[k]->unitPrice,
                                  grp[k]->isAssembly, 1);
                        s.mergeFrom(*c0);
                        s.mergeFrom(*c1);
                        if (s.totalElements <= maxTotalElements) {
                            updateBest(bestMulti, s);
                        }
                    }
                }
            }
        }
    }

    return bestMulti;
}

// ---------- Collinear junction stripping ----------

int stripCollinearJunctions(Project& project) {
    int stripped = 0;
    bool progress = true;
    // D-R2-1: one shared resolver for the whole strip (its constructor scans the
    // project). Stripping only erases pipes / junctions and never moves a node, so
    // elevations resolved earlier stay valid.
    const NodeElevationResolver elevations(project);

    while (progress) {
        progress = false;

        // Build pipe incidence map.
        std::unordered_map<EntityId, std::vector<EntityId>> nodePipes;
        for (const auto& [uid, ent] : project.entities) {
            if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                nodePipes[pipe->startNodeId].push_back(uid);
                if (pipe->endNodeId != pipe->startNodeId) {
                    nodePipes[pipe->endNodeId].push_back(uid);
                }
            }
        }

        // Index pipes & match rules quickly.
        std::unordered_map<CatalogItemId, const PipeCatalogItem*> pipeCats;
        for (const auto& pc : project.catalog.pipes) {
            pipeCats[pc.base.id] = &pc;
        }
        std::unordered_map<std::string, const PipeFittingMatchEntry*> matchRules;
        for (const auto& m : project.catalog.pipeFittingMatches) {
            matchRules[m.pipeType] = &m;
        }

        // Nodes referenced by non-pipe entities (tape inlets, wires) must survive:
        // deleting them would leave dangling references.
        std::unordered_set<EntityId> referencedNodes;
        for (const auto& [uid, ent] : project.entities) {
            (void)uid;
            if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
                referencedNodes.insert(tape->startNodeId);
            } else if (const auto* wire = std::get_if<WireEntity>(&ent)) {
                referencedNodes.insert(wire->startNodeId);
                referencedNodes.insert(wire->endNodeId);
            }
        }

        auto hasDuplicatePipe = [&](EntityId a, EntityId b, EntityId ignore1,
                                    EntityId ignore2) {
            for (const auto& [uid, ent] : project.entities) {
                if (uid == ignore1 || uid == ignore2) {
                    continue;
                }
                if (const auto* p = std::get_if<PipeEntity>(&ent)) {
                    if ((p->startNodeId == a && p->endNodeId == b) ||
                        (p->startNodeId == b && p->endNodeId == a)) {
                        return true;
                    }
                }
            }
            return false;
        };

        for (const auto& [jId, ent] : project.entities) {
            const auto* junc = std::get_if<HydraulicJunctionEntity>(&ent);
            if (junc == nullptr || junc->permanent || referencedNodes.contains(jId)) {
                continue;
            }
            auto itAdj = nodePipes.find(jId);
            if (itAdj == nodePipes.end() || itAdj->second.size() != 2) {
                continue;
            }

            const EntityId pAId = itAdj->second[0];
            const EntityId pBId = itAdj->second[1];
            if (pAId == pBId) {
                continue;
            }
            const auto* pA = std::get_if<PipeEntity>(project.findEntity(pAId));
            const auto* pB = std::get_if<PipeEntity>(project.findEntity(pBId));
            if (pA == nullptr || pB == nullptr) {
                continue;
            }
            if (pA->networkRole != pB->networkRole) {
                continue;
            }
            const auto catAIt = pipeCats.find(pA->catalogPipeId);
            const auto catBIt = pipeCats.find(pB->catalogPipeId);
            if (catAIt == pipeCats.end() || catBIt == pipeCats.end()) {
                continue;
            }
            const PipeCatalogItem& catA = *catAIt->second;
            const PipeCatalogItem& catB = *catBIt->second;
            if (catA.pipeType != catB.pipeType ||
                std::abs(catA.nominalDiameterMm - catB.nominalDiameterMm) > kDiaTolMm) {
                continue;
            }

            const EntityId otherA =
                (pA->startNodeId == jId) ? pA->endNodeId : pA->startNodeId;
            const EntityId otherB =
                (pB->startNodeId == jId) ? pB->endNodeId : pB->startNodeId;
            if (otherA == otherB || otherA == jId || otherB == jId) {
                continue;
            }
            if (hasDuplicatePipe(otherA, otherB, pAId, pBId)) {
                continue;
            }

            const EntityVariant* entA = project.findEntity(otherA);
            const EntityVariant* entB = project.findEntity(otherB);
            if (entA == nullptr || entB == nullptr) {
                continue;
            }
            const Point2D posA = getNodePosition(*entA);
            const Point2D posB = getNodePosition(*entB);
            const double dxA = posA.x - junc->position.x;
            const double dyA = posA.y - junc->position.y;
            const double dxB = posB.x - junc->position.x;
            const double dyB = posB.y - junc->position.y;
            const double lenA = std::hypot(dxA, dyA);
            const double lenB = std::hypot(dxB, dyB);
            if (lenA <= 1e-9 || lenB <= 1e-9) {
                continue;
            }

            double maxAngleDeg = kFallbackMaxAngleDeg;
            if (auto mIt = matchRules.find(catA.pipeType); mIt != matchRules.end()) {
                maxAngleDeg = mIt->second->maxAngleDeg;
            }
            const double interDeg =
                angleBetweenUnitVectorsDeg(dxA / lenA, dyA / lenA, dxB / lenB, dyB / lenB);
            const double deflectionDeg = 180.0 - interDeg;
            if (deflectionDeg > maxAngleDeg + kAngleEps) {
                continue;
            }

            // Merge pipeB into pipeA, keeping pipeA's start/end orientation toward otherA/otherB.
            auto* mutA = std::get_if<PipeEntity>(project.findEntityMutable(pAId));
            if (mutA != nullptr) {
                if (mutA->startNodeId == jId) {
                    mutA->startNodeId = otherB;
                } else {
                    mutA->endNodeId = otherB;
                }
                if (mutA->hydraulicResult.has_value()) {
                    const double dx = posB.x - posA.x;
                    const double dy = posB.y - posA.y;
                    const double dz =
                        elevations.resolve(otherB) - elevations.resolve(otherA);
                    mutA->hydraulicResult->length2dM = std::hypot(dx, dy);
                    mutA->hydraulicResult->length3dM = std::sqrt(dx * dx + dy * dy + dz * dz);
                }
            }
            // Copy first: jId is a binding into the map node erased below.
            const EntityId strippedId = jId;
            project.entities.erase(pBId);
            project.entities.erase(strippedId);
            // Labels follow the merge: pipeB's become pipeA's; the junction's are dropped
            // (a label left without targets is removed).
            topology::remapLabelTarget(project, pBId, pAId);
            topology::remapLabelTarget(project, strippedId, std::nullopt);
            ++stripped;
            progress = true;
            break;
        }
    }

    return stripped;
}

// ---------- Per-node fitting solvers ----------

struct SolveOutcome {
    bool solved = false;
    Solution solution;
    std::optional<double> bendAngleDeg;
    std::string errorMessage;
};

[[nodiscard]] SolveOutcome solveEndCap(const FittingCatalogIndex& idx,
                                       const IncidentEdge& edge) {
    SolveOutcome out;
    if (edge.port.isNone()) {
        out.solved = true;
        return out;
    }

    std::optional<Solution> best;
    for (const auto& cap : idx.endCaps) {
        if (cap.item->majorPort.isEmpty() || cap.item->majorPort.isNone()) {
            continue;
        }
        auto chain =
            findBestCouplerChain(idx, edge.port, cap.item->majorPort,
                                 kMaxCouplerChainLength - 1);
        if (!chain.has_value()) {
            continue;
        }
        Solution s;
        s.addItem(cap.item->base.id, cap.unitPrice, cap.isAssembly, 1);
        s.mergeFrom(*chain);
        updateBest(best, s);
    }

    if (best.has_value()) {
        out.solved = true;
        out.solution = std::move(*best);
    } else {
        out.errorMessage =
            "No compatible End Cap found for pipe port " + formatPortShort(edge.port) + ".";
    }
    return out;
}

[[nodiscard]] SolveOutcome solveStraightPair(const FittingCatalogIndex& idx,
                                             const ConnectionPort& p0,
                                             const ConnectionPort& p1,
                                             const std::string& contextLabel) {
    SolveOutcome out;
    if (p0.isNone() || p1.isNone()) {
        out.solved = true;
        return out;
    }
    auto chain = findBestCouplerChain(idx, p0, p1, kMaxCouplerChainLength);
    if (chain.has_value()) {
        out.solved = true;
        out.solution = std::move(*chain);
    } else {
        out.errorMessage = "No compatible coupler/adapter chain (<= 3) found for " +
                           contextLabel + ": " + formatPortShort(p0) + " <-> " +
                           formatPortShort(p1) + ".";
    }
    return out;
}

struct InlinePorts {
    bool foundCatalog = false;
    ConnectionPort inlet;
    ConnectionPort outlet;
    std::string label;
};

[[nodiscard]] InlinePorts lookupInlinePorts(const FittingCatalogIndex& idx,
                                            const EntityVariant& entity) {
    InlinePorts r;
    if (const auto* v = std::get_if<ControlValveEntity>(&entity)) {
        r.label = "ControlValve " + v->catalogValveId;
        if (auto it = idx.valves.find(v->catalogValveId); it != idx.valves.end()) {
            r.foundCatalog = true;
            r.inlet = it->second->inlet;
            r.outlet = it->second->outlet;
        }
    } else if (const auto* p = std::get_if<PumpEntity>(&entity)) {
        r.label = "Pump " + p->catalogPumpId;
        if (auto it = idx.pumps.find(p->catalogPumpId); it != idx.pumps.end()) {
            r.foundCatalog = true;
            r.inlet = it->second->inlet;
            r.outlet = it->second->outlet;
        }
    } else if (const auto* mh = std::get_if<MiscHydraulicEntity>(&entity)) {
        r.label = "MiscHydraulic " + mh->catalogItemId;
        if (auto it = idx.otherHyd.find(mh->catalogItemId); it != idx.otherHyd.end()) {
            r.foundCatalog = true;
            r.inlet = it->second->inlet;
            r.outlet = it->second->outlet;
        }
    }
    return r;
}

[[nodiscard]] SolveOutcome solveInlineComponent(const FittingCatalogIndex& idx,
                                                const EntityVariant& entity,
                                                const std::vector<IncidentEdge>& edges) {
    SolveOutcome out;
    const InlinePorts ports = lookupInlinePorts(idx, entity);
    if (!ports.foundCatalog) {
        out.errorMessage = "Catalog definition not found for " + ports.label + ".";
        return out;
    }

    const bool hasInlet = !ports.inlet.isEmpty();
    const bool hasOutlet = !ports.outlet.isEmpty();

    if (edges.size() == 1) {
        std::optional<Solution> best;
        if (hasInlet) {
            auto s = solveStraightPair(idx, edges[0].port, ports.inlet,
                                       ports.label + " inlet");
            if (s.solved) {
                updateBest(best, s.solution);
            }
        }
        if (hasOutlet) {
            auto s = solveStraightPair(idx, edges[0].port, ports.outlet,
                                       ports.label + " outlet");
            if (s.solved) {
                updateBest(best, s.solution);
            }
        }
        if (best.has_value()) {
            out.solved = true;
            out.solution = std::move(*best);
        } else {
            out.errorMessage = "No compatible adapter chain found between pipe " +
                               formatPortShort(edges[0].port) + " and " + ports.label + ".";
        }
        return out;
    }

    if (edges.size() == 2) {
        if (!hasInlet || !hasOutlet) {
            out.errorMessage =
                ports.label + " is a 1-port online item and cannot mate 2 pipes.";
            return out;
        }
        std::optional<Solution> best;
        auto tryOrientation = [&](const IncidentEdge& eIn, const IncidentEdge& eOut) {
            auto sIn = findBestCouplerChain(idx, eIn.port, ports.inlet,
                                            kMaxCouplerChainLength);
            if (!sIn.has_value()) {
                return;
            }
            auto sOut = findBestCouplerChain(idx, eOut.port, ports.outlet,
                                             kMaxCouplerChainLength);
            if (!sOut.has_value()) {
                return;
            }
            Solution combined;
            combined.mergeFrom(*sIn);
            combined.mergeFrom(*sOut);
            updateBest(best, combined);
        };
        tryOrientation(edges[0], edges[1]);
        tryOrientation(edges[1], edges[0]);

        if (best.has_value()) {
            out.solved = true;
            out.solution = std::move(*best);
        } else {
            out.errorMessage =
                "No compatible inlet/outlet adapter chain found for " + ports.label +
                " connecting pipes " + formatPortShort(edges[0].port) + " and " +
                formatPortShort(edges[1].port) + ".";
        }
        return out;
    }

    out.errorMessage =
        ports.label + " supports at most 2 connected pipes (got " +
        std::to_string(edges.size()) + ").";
    return out;
}

// Helper for 3-way branch (either 3 pipes, or 2 pipes + inline outlet/riser branch).
struct BranchLeg {
    ConnectionPort port;
    std::string pipeType;
    double nominalDiameterMm = 0.0;
    double maxAngleDeg = kFallbackMaxAngleDeg;
    double length2dM = 0.0;
    double dirX = 0.0;
    double dirY = 0.0;
    double angleDeg = 0.0;
    bool isOutletBranch = false;
};

[[nodiscard]] BranchLeg legFromEdge(const IncidentEdge& e) {
    BranchLeg b;
    b.port = e.port;
    b.pipeType = e.pipeType;
    b.nominalDiameterMm = e.nominalDiameterMm;
    b.maxAngleDeg = e.maxAngleDeg;
    b.length2dM = e.length2dM;
    b.dirX = e.dirX;
    b.dirY = e.dirY;
    b.angleDeg = e.angleDeg;
    b.isOutletBranch = false;
    return b;
}

[[nodiscard]] double legDeflectionDeg(const BranchLeg& a, const BranchLeg& b) {
    const double inter = angleBetweenUnitVectorsDeg(a.dirX, a.dirY, b.dirX, b.dirY);
    return 180.0 - inter;
}

[[nodiscard]] std::optional<Solution> solveLtoForTriple(
    const FittingCatalogIndex& idx,
    const BranchLeg& r1,
    const BranchLeg& r2,
    const BranchLeg& branch) {
    if (r1.pipeType.empty() || r1.pipeType != r2.pipeType) {
        return std::nullopt;
    }
    const double runTol = 0.5 * (r1.maxAngleDeg + r2.maxAngleDeg);
    if (legDeflectionDeg(r1, r2) > runTol + kAngleEps) {
        return std::nullopt;
    }
    const double minRunDia = std::min(r1.nominalDiameterMm, r2.nominalDiameterMm);

    // If run pipes differ in diameter, a straight coupler/reducer chain is also needed.
    Solution runExtra;
    if (!portsSameDiameter(r1.port, r2.port)) {
        auto runChain =
            findBestCouplerChain(idx, r1.port, r2.port, kMaxCouplerChainLength);
        if (!runChain.has_value()) {
            return std::nullopt;
        }
        runExtra = std::move(*runChain);
    }

    std::optional<Solution> best;
    for (const auto& lto : idx.ltos) {
        if (lto.item->majorPipeType != r1.pipeType) {
            continue;
        }
        if (minRunDia + kDiaTolMm < lto.item->minSubmainDiameterMm) {
            continue;
        }
        Solution s;
        s.addItem(lto.item->base.id, lto.unitPrice, lto.isAssembly, 1);
        s.mergeFrom(runExtra);
        if (!branch.port.isNone()) {
            auto branchChain = findBestCouplerChain(idx, branch.port, lto.item->minorPort,
                                                    kMaxCouplerChainLength);
            if (!branchChain.has_value()) {
                continue;
            }
            s.mergeFrom(*branchChain);
        }
        updateBest(best, s);
    }
    return best;
}

[[nodiscard]] int teeDiameterRuleTier(const TeeCatalogItem& tee,
                                      double dRun1,
                                      double dRun2,
                                      double dBranch) {
    const double tMaj = tee.majorPort.nominalDiameterMm;
    const double tMin = tee.minorPort.nominalDiameterMm;
    const bool isPlain = std::abs(tMaj - tMin) <= kDiaTolMm;
    const bool runEqual = std::abs(dRun1 - dRun2) <= kDiaTolMm;
    const double dMajMax = std::max(dRun1, dRun2);

    // (a) all equal -> plain tee of that size
    if (runEqual && std::abs(dRun1 - dBranch) <= kDiaTolMm) {
        if (isPlain && std::abs(tMaj - dRun1) <= kDiaTolMm) {
            return 0;
        }
        return 2;
    }
    // (b) major equal, minor different -> reducing tee else plain tee of major size
    if (runEqual && std::abs(dRun1 - dBranch) > kDiaTolMm) {
        if (std::abs(tMaj - dRun1) <= kDiaTolMm && std::abs(tMin - dBranch) <= kDiaTolMm) {
            return 0;
        }
        if (isPlain && std::abs(tMaj - dRun1) <= kDiaTolMm) {
            return 1;
        }
        return 2;
    }
    // (c) one major == minor -> plain tee of major (larger) size
    if (std::abs(dRun1 - dBranch) <= kDiaTolMm || std::abs(dRun2 - dBranch) <= kDiaTolMm) {
        if (isPlain && std::abs(tMaj - dMajMax) <= kDiaTolMm) {
            return 0;
        }
        return 2;
    }
    // (d) all different -> largest diameter reducing/plain tee
    if (std::abs(tMaj - dMajMax) <= kDiaTolMm && std::abs(tMin - dBranch) <= kDiaTolMm) {
        return 0;
    }
    if (isPlain && std::abs(tMaj - dMajMax) <= kDiaTolMm) {
        return 1;
    }
    return 2;
}

[[nodiscard]] std::optional<Solution> solveTeeLeg(const FittingCatalogIndex& idx,
                                                  const ConnectionPort& legPort,
                                                  const ConnectionPort& teePort,
                                                  double expectedAngleDeg,
                                                  double tolDeg) {
    if (legPort.isNone()) {
        return Solution{};
    }
    if (expectedAngleDeg <= tolDeg + kAngleEps) {
        return findBestCouplerChain(idx, legPort, teePort, kMaxCouplerChainLength);
    }
    return findBestBendSolution(idx, legPort, teePort, expectedAngleDeg, tolDeg,
                                kMaxBendElements);
}

[[nodiscard]] std::optional<Solution> solveTeeForTriple(
    const FittingCatalogIndex& idx,
    const BranchLeg& r1,
    const BranchLeg& r2,
    const BranchLeg& branch) {
    const double runTol = 0.5 * (r1.maxAngleDeg + r2.maxAngleDeg);
    const double runDefl = legDeflectionDeg(r1, r2);

    // Branch angle error relative to ideal 90 deg perpendicular to run axis.
    double branchBendDeg = 0.0;
    if (!branch.isOutletBranch) {
        const double ang1 =
            angleBetweenUnitVectorsDeg(r1.dirX, r1.dirY, branch.dirX, branch.dirY);
        const double ang2 =
            angleBetweenUnitVectorsDeg(r2.dirX, r2.dirY, branch.dirX, branch.dirY);
        const double dev1 = std::abs(ang1 - 90.0);
        const double dev2 = std::abs(ang2 - 90.0);
        const double branchTol = std::max(branch.maxAngleDeg, runTol);
        const double maxDev = std::max(dev1, dev2);
        if (maxDev > branchTol + kAngleEps) {
            branchBendDeg = maxDev;
        }
    }

    int bestTier = 99;
    std::optional<Solution> best;

    for (const auto& t : idx.tees) {
        const int tier = teeDiameterRuleTier(*t.item, r1.nominalDiameterMm,
                                             r2.nominalDiameterMm,
                                             branch.nominalDiameterMm);
        if (tier > bestTier) {
            continue;
        }
        auto sR1 = findBestCouplerChain(idx, r1.port, t.item->majorPort,
                                        kMaxCouplerChainLength);
        if (!sR1.has_value()) {
            continue;
        }
        // Apply any run deflection bend to r2 (only if run is misaligned beyond tolerance).
        auto sR2 = solveTeeLeg(idx, r2.port, t.item->majorPort, runDefl, runTol);
        if (!sR2.has_value()) {
            continue;
        }
        auto sBr = solveTeeLeg(idx, branch.port, t.item->minorPort, branchBendDeg,
                               branch.maxAngleDeg);
        if (!sBr.has_value()) {
            continue;
        }

        Solution combined;
        combined.addItem(t.item->base.id, t.unitPrice, t.isAssembly, 1);
        combined.mergeFrom(*sR1);
        combined.mergeFrom(*sR2);
        combined.mergeFrom(*sBr);

        if (tier < bestTier) {
            bestTier = tier;
            best = std::move(combined);
        } else {
            updateBest(best, combined);
        }
    }
    return best;
}

void chooseMajorAxisForThreePipes(const std::array<BranchLeg, 3>& legs,
                                  int& outR1,
                                  int& outR2,
                                  int& outB) {
    // Pairs: (0,1)->2, (0,2)->1, (1,2)->0
    const std::array<std::array<int, 3>, 3> triples = {{{0, 1, 2}, {0, 2, 1}, {1, 2, 0}}};

    // Rule: align major axis perpendicular to a 90 deg branch if one adjacent angle is ~90 deg.
    double bestScore = -1.0;
    double bestLen = std::numeric_limits<double>::infinity();
    int chosen = 0;

    for (int t = 0; t < 3; ++t) {
        const int i = triples[t][0];
        const int j = triples[t][1];
        const int b = triples[t][2];
        const double runAngle = angleBetweenUnitVectorsDeg(
            legs[i].dirX, legs[i].dirY, legs[j].dirX, legs[j].dirY);
        const double adj1 = angleBetweenUnitVectorsDeg(
            legs[i].dirX, legs[i].dirY, legs[b].dirX, legs[b].dirY);
        const double adj2 = angleBetweenUnitVectorsDeg(
            legs[j].dirX, legs[j].dirY, legs[b].dirX, legs[b].dirY);
        const double tol =
            std::max({legs[i].maxAngleDeg, legs[j].maxAngleDeg, legs[b].maxAngleDeg, 5.0});
        const bool isBranchPerp =
            (std::abs(adj1 - 90.0) <= tol + kAngleEps) ||
            (std::abs(adj2 - 90.0) <= tol + kAngleEps);

        // Score prioritizes largest inter-pipe angle, then perpendicular branch alignment,
        // then shorter run pipe on ties.
        const double score = runAngle + (isBranchPerp ? 10.0 : 0.0);
        const double minRunLen = std::min(legs[i].length2dM, legs[j].length2dM);

        if (score > bestScore + 1e-6 ||
            (std::abs(score - bestScore) <= 1e-6 && minRunLen < bestLen - 1e-9)) {
            bestScore = score;
            bestLen = minRunLen;
            chosen = t;
        }
    }

    outR1 = triples[chosen][0];
    outR2 = triples[chosen][1];
    outB = triples[chosen][2];
}

[[nodiscard]] SolveOutcome solveThreeWay(const FittingCatalogIndex& idx,
                                         const std::array<BranchLeg, 3>& legs,
                                         bool branchFixedAtIndex2) {
    SolveOutcome out;

    // Precedence 1: LateralTakeOffs
    std::optional<Solution> bestLto;
    if (branchFixedAtIndex2) {
        bestLto = solveLtoForTriple(idx, legs[0], legs[1], legs[2]);
    } else {
        const std::array<std::array<int, 3>, 3> triples = {
            {{0, 1, 2}, {0, 2, 1}, {1, 2, 0}}};
        for (const auto& tr : triples) {
            auto cand = solveLtoForTriple(idx, legs[tr[0]], legs[tr[1]], legs[tr[2]]);
            if (cand.has_value()) {
                updateBest(bestLto, *cand);
            }
        }
    }

    if (bestLto.has_value()) {
        out.solved = true;
        out.solution = std::move(*bestLto);
        return out;
    }

    // Precedence 2: Tees
    int r1 = 0;
    int r2 = 1;
    int b = 2;
    if (!branchFixedAtIndex2) {
        chooseMajorAxisForThreePipes(legs, r1, r2, b);
    }

    const double runDefl = legDeflectionDeg(legs[r1], legs[r2]);
    if (runDefl > 0.5 * (legs[r1].maxAngleDeg + legs[r2].maxAngleDeg)) {
        out.bendAngleDeg = runDefl;
    }

    auto bestTee = solveTeeForTriple(idx, legs[r1], legs[r2], legs[b]);
    if (!bestTee.has_value() && !branchFixedAtIndex2) {
        // Fallback: try other permutations if primary axis had no compatible tee.
        const std::array<std::array<int, 3>, 3> triples = {
            {{0, 1, 2}, {0, 2, 1}, {1, 2, 0}}};
        for (const auto& tr : triples) {
            if (tr[0] == r1 && tr[1] == r2 && tr[2] == b) {
                continue;
            }
            auto cand = solveTeeForTriple(idx, legs[tr[0]], legs[tr[1]], legs[tr[2]]);
            if (cand.has_value()) {
                updateBest(bestTee, *cand);
            }
        }
    }

    if (bestTee.has_value()) {
        out.solved = true;
        out.solution = std::move(*bestTee);
        return out;
    }

    out.errorMessage = "No compatible Lateral Take Off or Tee found for 3-way junction (" +
                       formatPortShort(legs[0].port) + ", " +
                       formatPortShort(legs[1].port) + ", " +
                       formatPortShort(legs[2].port) + ").";
    return out;
}

[[nodiscard]] SolveOutcome solveOutletNode(const FittingCatalogIndex& idx,
                                           const OutletEntity& outlet,
                                           const std::vector<IncidentEdge>& edges) {
    SolveOutcome out;
    auto itOutlet = idx.outlets.find(outlet.catalogOutletId);
    if (itOutlet == idx.outlets.end()) {
        out.errorMessage =
            "Outlet catalog item not found: " + outlet.catalogOutletId + ".";
        return out;
    }
    const OutletCatalogItem& outletCat = *itOutlet->second;

    const OutletConnectorCatalogItem* riserCat = nullptr;
    if (!outlet.riserId.empty()) {
        auto itRiser = idx.risers.find(outlet.riserId);
        if (itRiser == idx.risers.end()) {
            out.errorMessage =
                "Riser catalog item not found: " + outlet.riserId + ".";
            return out;
        }
        riserCat = itRiser->second;
    }

    // Riser outlet -> Outlet inlet adapters (riser itself is counted from outlet.riserId in BOM).
    Solution riserToOutletSol;
    ConnectionPort branchPort = outletCat.inlet;
    if (riserCat != nullptr) {
        branchPort = riserCat->inlet;
        if (!riserCat->outlet.isNone() && !outletCat.inlet.isNone()) {
            auto r2o = findBestCouplerChain(idx, riserCat->outlet, outletCat.inlet,
                                            kMaxCouplerChainLength);
            if (!r2o.has_value()) {
                out.errorMessage =
                    "No compatible adapter chain found between riser outlet " +
                    formatPortShort(riserCat->outlet) + " and outlet inlet " +
                    formatPortShort(outletCat.inlet) + ".";
                return out;
            }
            riserToOutletSol = std::move(*r2o);
        }
    }

    if (edges.size() == 1) {
        if (branchPort.isNone()) {
            out.solved = true;
            out.solution = std::move(riserToOutletSol);
            return out;
        }
        auto p2b = solveStraightPair(idx, edges[0].port, branchPort,
                                     riserCat != nullptr ? "pipe to riser inlet"
                                                         : "pipe to outlet inlet");
        if (!p2b.solved) {
            return p2b;
        }
        out.solved = true;
        out.solution = std::move(riserToOutletSol);
        out.solution.mergeFrom(p2b.solution);
        return out;
    }

    if (edges.size() == 2) {
        // Inline pass-through outlet.
        if (branchPort.isNone()) {
            // Fall back to 2-pipe HydraulicJunction rules when outlet port is NONE.
            const double defl = edgeDeflectionDeg(edges[0], edges[1]);
            const double tol = 0.5 * (edges[0].maxAngleDeg + edges[1].maxAngleDeg);
            out.bendAngleDeg = defl;
            if (defl <= tol + kAngleEps) {
                auto s = solveStraightPair(idx, edges[0].port, edges[1].port,
                                           "inline outlet straight pass-through");
                if (s.solved) {
                    s.solution.mergeFrom(riserToOutletSol);
                    s.bendAngleDeg = defl;
                }
                return s;
            }
            auto bend =
                findBestBendSolution(idx, edges[0].port, edges[1].port, defl, tol);
            if (bend.has_value()) {
                out.solved = true;
                out.solution = std::move(riserToOutletSol);
                out.solution.mergeFrom(*bend);
            } else {
                out.errorMessage =
                    "No compatible elbow/bend found for inline outlet.";
            }
            return out;
        }

        // Solve as 3-way branch (2 pipes + outlet/riser branch).
        std::array<BranchLeg, 3> legs;
        legs[0] = legFromEdge(edges[0]);
        legs[1] = legFromEdge(edges[1]);
        legs[2].port = branchPort;
        legs[2].nominalDiameterMm = branchPort.nominalDiameterMm;
        legs[2].maxAngleDeg = 0.5 * (edges[0].maxAngleDeg + edges[1].maxAngleDeg);
        legs[2].isOutletBranch = true;

        auto res = solveThreeWay(idx, legs, /*branchFixedAtIndex2=*/true);
        if (res.solved) {
            res.solution.mergeFrom(riserToOutletSol);
        }
        return res;
    }

    if (edges.size() == 3) {
        std::array<BranchLeg, 3> legs = {
            legFromEdge(edges[0]), legFromEdge(edges[1]), legFromEdge(edges[2])};
        return solveThreeWay(idx, legs, false);
    }

    out.errorMessage = "Outlet has unsupported pipe degree (" +
                       std::to_string(edges.size()) + ").";
    return out;
}

[[nodiscard]] SolveOutcome solveTwoPipeJunction(const FittingCatalogIndex& idx,
                                                const IncidentEdge& e0,
                                                const IncidentEdge& e1) {
    SolveOutcome out;
    const double defl = edgeDeflectionDeg(e0, e1);
    const double tol = 0.5 * (e0.maxAngleDeg + e1.maxAngleDeg);
    out.bendAngleDeg = defl;

    if (e0.port.isNone() || e1.port.isNone()) {
        out.solved = true;
        return out;
    }

    if (defl <= tol + kAngleEps) {
        auto s = solveStraightPair(idx, e0.port, e1.port, "straight 2-pipe junction");
        s.bendAngleDeg = defl;
        return s;
    }

    auto bend = findBestBendSolution(idx, e0.port, e1.port, defl, tol, kMaxBendElements);
    if (bend.has_value()) {
        out.solved = true;
        out.solution = std::move(*bend);
        return out;
    }

    std::ostringstream oss;
    oss << "No compatible elbow/bend found for " << displayNumber(defl)
        << " deg deflection between " << formatPortShort(e0.port) << " and "
        << formatPortShort(e1.port) << ".";
    out.errorMessage = oss.str();
    return out;
}

[[nodiscard]] SolveOutcome solveFourPipeJunction(const FittingCatalogIndex& idx,
                                                 const std::vector<IncidentEdge>& edges) {
    SolveOutcome out;
    // edges are already sorted CCW by angleDeg: 0, 1, 2, 3.
    const std::array<double, 4> adj = {
        ccwDeltaDeg(edges[0].angleDeg, edges[1].angleDeg),
        ccwDeltaDeg(edges[1].angleDeg, edges[2].angleDeg),
        ccwDeltaDeg(edges[2].angleDeg, edges[3].angleDeg),
        ccwDeltaDeg(edges[3].angleDeg, edges[0].angleDeg),
    };
    const double avgMaxAngle =
        0.25 * (edges[0].maxAngleDeg + edges[1].maxAngleDeg +
                edges[2].maxAngleDeg + edges[3].maxAngleDeg);
    const double crossTol = std::max(avgMaxAngle, 5.0);

    auto isNear90 = [crossTol](double a) {
        return std::abs(a - 90.0) <= crossTol + kAngleEps;
    };

    int near90Count = 0;
    for (double a : adj) {
        if (isNear90(a)) {
            ++near90Count;
        }
    }
    const bool anyTwoAdjacentNear90 =
        (isNear90(adj[0]) && isNear90(adj[1])) ||
        (isNear90(adj[1]) && isNear90(adj[2])) ||
        (isNear90(adj[2]) && isNear90(adj[3])) ||
        (isNear90(adj[3]) && isNear90(adj[0]));

    const bool preferCross = (near90Count > 2) || anyTwoAdjacentNear90;

    // 1. Prefer Cross (DEC-17): majorPort forms opposite primary axis (0,2);
    //    minorPort forms opposite perpendicular axis (1,3).
    if (preferCross) {
        std::optional<Solution> bestCross;
        for (const auto& cr : idx.crosses) {
            auto tryAxes = [&](const ConnectionPort& p02, const ConnectionPort& p13) {
                auto s0 = findBestCouplerChain(idx, edges[0].port, p02,
                                               kMaxCouplerChainLength);
                if (!s0.has_value()) {
                    return;
                }
                auto s2 = findBestCouplerChain(idx, edges[2].port, p02,
                                               kMaxCouplerChainLength);
                if (!s2.has_value()) {
                    return;
                }
                auto s1 = findBestCouplerChain(idx, edges[1].port, p13,
                                               kMaxCouplerChainLength);
                if (!s1.has_value()) {
                    return;
                }
                auto s3 = findBestCouplerChain(idx, edges[3].port, p13,
                                               kMaxCouplerChainLength);
                if (!s3.has_value()) {
                    return;
                }
                Solution combined;
                combined.addItem(cr.item->base.id, cr.unitPrice, cr.isAssembly, 1);
                combined.mergeFrom(*s0);
                combined.mergeFrom(*s1);
                combined.mergeFrom(*s2);
                combined.mergeFrom(*s3);
                updateBest(bestCross, combined);
            };
            tryAxes(cr.item->majorPort, cr.item->minorPort);
            if (!portsSameSpec(cr.item->majorPort, cr.item->minorPort)) {
                tryAxes(cr.item->minorPort, cr.item->majorPort);
            }
        }
        if (bestCross.has_value()) {
            out.solved = true;
            out.solution = std::move(*bestCross);
            return out;
        }
    }

    // 2. Fallback: Two Tees (Groups 1-3) with male-to-female inter-tee nipple connection.
    struct TwoTeePartition {
        int a1, a2, b1, b2;
        int groupPriority;
        double angleErr;
    };
    std::vector<TwoTeePartition> partitions;
    auto pushPart = [&](int a1, int a2, int b1, int b2) {
        const double angA = angleBetweenUnitVectorsDeg(
            edges[a1].dirX, edges[a1].dirY, edges[a2].dirX, edges[a2].dirY);
        const double angB = angleBetweenUnitVectorsDeg(
            edges[b1].dirX, edges[b1].dirY, edges[b2].dirX, edges[b2].dirY);
        int group = 3;
        double err = std::abs((angA + angB) - 360.0);
        if (std::abs(angA - 180.0) <= crossTol + kAngleEps ||
            std::abs(angB - 180.0) <= crossTol + kAngleEps) {
            group = 1;
            err = std::min(std::abs(angA - 180.0), std::abs(angB - 180.0));
        } else if (std::abs(angA - 90.0) <= crossTol + kAngleEps &&
                   std::abs(angB - 90.0) <= crossTol + kAngleEps) {
            group = 2;
            err = std::abs(angA - 90.0) + std::abs(angB - 90.0);
        }
        partitions.push_back({a1, a2, b1, b2, group, err});
    };
    pushPart(0, 2, 1, 3);
    pushPart(0, 1, 2, 3);
    pushPart(0, 3, 1, 2);
    std::sort(partitions.begin(), partitions.end(),
              [](const TwoTeePartition& x, const TwoTeePartition& y) {
                  if (x.groupPriority != y.groupPriority) {
                      return x.groupPriority < y.groupPriority;
                  }
                  return x.angleErr < y.angleErr;
              });

    std::optional<Solution> bestTwoTees;
    for (const auto& part : partitions) {
        for (const auto& t1 : idx.tees) {
            auto sA1 = findBestCouplerChain(idx, edges[part.a1].port,
                                            t1.item->majorPort, kMaxCouplerChainLength);
            if (!sA1.has_value()) {
                continue;
            }
            auto sA2 = findBestCouplerChain(idx, edges[part.a2].port,
                                            t1.item->majorPort, kMaxCouplerChainLength);
            if (!sA2.has_value()) {
                continue;
            }
            for (const auto& t2 : idx.tees) {
                auto sB1 = findBestCouplerChain(idx, edges[part.b1].port,
                                                t2.item->majorPort,
                                                kMaxCouplerChainLength);
                if (!sB1.has_value()) {
                    continue;
                }
                auto sB2 = findBestCouplerChain(idx, edges[part.b2].port,
                                                t2.item->majorPort,
                                                kMaxCouplerChainLength);
                if (!sB2.has_value()) {
                    continue;
                }
                auto inter = findBestCouplerChain(idx, t1.item->minorPort,
                                                  t2.item->minorPort,
                                                  kMaxCouplerChainLength);
                if (!inter.has_value()) {
                    continue;
                }
                Solution combined;
                combined.addItem(t1.item->base.id, t1.unitPrice, t1.isAssembly, 1);
                combined.addItem(t2.item->base.id, t2.unitPrice, t2.isAssembly, 1);
                combined.mergeFrom(*inter);
                combined.mergeFrom(*sA1);
                combined.mergeFrom(*sA2);
                combined.mergeFrom(*sB1);
                combined.mergeFrom(*sB2);
                updateBest(bestTwoTees, combined);
            }
        }
        if (bestTwoTees.has_value()) {
            break;
        }
    }

    if (bestTwoTees.has_value()) {
        out.solved = true;
        out.solution = std::move(*bestTwoTees);
        return out;
    }

    out.errorMessage = "No compatible Cross or Two-Tee combination found for 4-pipe junction.";
    return out;
}

// ---------- Engine implementation ----------

class FittingSelectionEngine final : public IFittingSelectionEngine {
public:
    Result<FittingSelectionReport> selectFittings(
        Project& project,
        const FittingSelectionOptions& options) const override {
        // Prerequisite REQ-VAL-010: all computer-sized pipes must be sized first.
        for (const auto& [uid, ent] : project.entities) {
            if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                if (pipe->computerSized && pipe->catalogPipeId.empty()) {
                    (void)uid;
                    return Result<FittingSelectionReport>::failure(
                        ErrorCode::ValidationFailed,
                        "All computer-sized pipes must be sized by Design before selecting fittings.");
                }
            }
        }

        // Work on a local copy if applyResultsToProject == false so caller's project is untouched.
        Project scratchCopy;
        Project* workProj = &project;
        if (!options.applyResultsToProject) {
            scratchCopy = project;
            workProj = &scratchCopy;
        }

        FittingSelectionReport report;
        report.executed = true;

        // Strip non-permanent collinear 2-pipe HydraulicJunctions if requested.
        if (options.stripNonPermanentCollinearJunctions) {
            report.collinearJunctionsStripped = stripCollinearJunctions(*workProj);
        }

        const FittingCatalogIndex idx = buildCatalogIndex(*workProj, report.diagnostics);

        // Track hydraulic nodes that feed one or more TapeEntity inlets (M13).
        std::unordered_set<EntityId> nodesWithTapes;
        for (const auto& [tapeId, ent] : workProj->entities) {
            (void)tapeId;
            if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
                nodesWithTapes.insert(tape->startNodeId);
            }
        }

        // Build node -> incident edges map.
        std::map<EntityId, std::vector<IncidentEdge>> nodeEdges;
        for (const auto& [pipeId, ent] : workProj->entities) {
            const auto* pipe = std::get_if<PipeEntity>(&ent);
            if (pipe == nullptr) {
                continue;
            }
            const EntityVariant* startEnt = workProj->findEntity(pipe->startNodeId);
            const EntityVariant* endEnt = workProj->findEntity(pipe->endNodeId);
            if (startEnt == nullptr || endEnt == nullptr) {
                continue;
            }
            const Point2D pStart = getNodePosition(*startEnt);
            const Point2D pEnd = getNodePosition(*endEnt);
            const double dx = pEnd.x - pStart.x;
            const double dy = pEnd.y - pStart.y;
            const double len = std::hypot(dx, dy);

            ConnectionPort pipePort;
            std::string pipeType;
            double nomDia = 0.0;
            double maxAngle = kFallbackMaxAngleDeg;

            if (auto pIt = idx.pipes.find(pipe->catalogPipeId); pIt != idx.pipes.end()) {
                pipeType = pIt->second->pipeType;
                nomDia = pIt->second->nominalDiameterMm;
                (void)derivePipePort(*pIt->second, idx, pipePort, maxAngle);
            }

            const double ux = (len > 1e-12) ? (dx / len) : 1.0;
            const double uy = (len > 1e-12) ? (dy / len) : 0.0;

            IncidentEdge eStart;
            eStart.pipeId = pipeId;
            eStart.otherNodeId = pipe->endNodeId;
            eStart.dirX = ux;
            eStart.dirY = uy;
            eStart.angleDeg =
                normalizeAngleDeg360(std::atan2(uy, ux) * (180.0 / std::numbers::pi));
            eStart.length2dM = len;
            eStart.port = pipePort;
            eStart.pipeType = pipeType;
            eStart.nominalDiameterMm = nomDia;
            eStart.maxAngleDeg = maxAngle;
            nodeEdges[pipe->startNodeId].push_back(eStart);

            if (pipe->endNodeId != pipe->startNodeId) {
                IncidentEdge eEnd = eStart;
                eEnd.otherNodeId = pipe->startNodeId;
                eEnd.dirX = -ux;
                eEnd.dirY = -uy;
                eEnd.angleDeg = normalizeAngleDeg360(eStart.angleDeg + 180.0);
                nodeEdges[pipe->endNodeId].push_back(std::move(eEnd));
            }
        }

        // Solve every hydraulic node in deterministic UID order.
        for (auto& [nodeId, ent] : workProj->entities) {
            const EntityType nodeType = getEntityType(ent);
            if (!isHydraulicNodeEntity(nodeType)) {
                continue;
            }

            auto edgeIt = nodeEdges.find(nodeId);
            if (edgeIt == nodeEdges.end() || edgeIt->second.empty()) {
                continue;  // 0 pipes: skip.
            }

            // WaterSupply has no catalog port or selectedFittings field: skip gracefully.
            if (nodeType == EntityType::WaterSupply) {
                continue;
            }

            std::vector<IncidentEdge>& edges = edgeIt->second;
            std::sort(edges.begin(), edges.end(),
                      [](const IncidentEdge& a, const IncidentEdge& b) {
                          if (std::abs(a.angleDeg - b.angleDeg) > 1e-9) {
                              return a.angleDeg < b.angleDeg;
                          }
                          return a.pipeId < b.pipeId;
                      });

            const Point2D pos = getNodePosition(ent);
            SolveOutcome outcome;

            if (edges.size() > 4) {
                outcome.errorMessage =
                    "Junction exceeds maximum supported degree of 4 (got " +
                    std::to_string(edges.size()) + ").";
            } else if (nodeType == EntityType::Outlet) {
                outcome = solveOutletNode(idx, std::get<OutletEntity>(ent), edges);
            } else if (nodeType == EntityType::ControlValve ||
                       nodeType == EntityType::Pump ||
                       nodeType == EntityType::MiscHydraulic) {
                outcome = solveInlineComponent(idx, ent, edges);
            } else {
                // HydraulicJunction
                if (edges.size() == 1) {
                    if (nodesWithTapes.contains(nodeId)) {
                        // Submain node feeding one or more TapeEntity laterals is NOT a free dead-end cap.
                        outcome.solved = true;
                    } else {
                        outcome = solveEndCap(idx, edges[0]);
                    }
                } else if (edges.size() == 2) {
                    outcome = solveTwoPipeJunction(idx, edges[0], edges[1]);
                } else if (edges.size() == 3) {
                    std::array<BranchLeg, 3> legs = {
                        legFromEdge(edges[0]), legFromEdge(edges[1]), legFromEdge(edges[2])};
                    outcome = solveThreeWay(idx, legs, false);
                } else {
                    outcome = solveFourPipeJunction(idx, edges);
                }
            }

            JunctionFittingAssignment assignment;
            assignment.nodeId = nodeId;
            assignment.nodeType = nodeType;
            assignment.position = pos;
            assignment.pipeDegree = static_cast<int>(edges.size());
            assignment.bendAngleDeg = outcome.bendAngleDeg;
            assignment.solved = outcome.solved;

            if (outcome.solved) {
                outcome.solution.canonicalize();
                if (outcome.solution.records.size() > kMaxDistinctFittingsPerJunction) {
                    outcome.solution.truncate(kMaxDistinctFittingsPerJunction);
                    const std::string capMsg =
                        "Junction exceeds limit of 40 distinct fittings (REQ-LIM-001); "
                        "excess fittings truncated.";
                    JunctionFittingError err{nodeId, nodeType, pos, capMsg};
                    report.errors.push_back(err);
                    addDiagnostic(report.diagnostics, DiagnosticSeverity::Warning,
                                  ErrorCode::LimitExceeded, "REQ-LIM-001", capMsg, nodeId,
                                  pos);
                }
                assignment.fittings = std::move(outcome.solution.records);
                assignment.totalUnitCost = outcome.solution.totalCost;
                ++report.junctionsSolved;
            } else {
                assignment.errorMessage = outcome.errorMessage;
                JunctionFittingError err;
                err.nodeId = nodeId;
                err.nodeType = nodeType;
                err.position = pos;
                err.reason = outcome.errorMessage;
                report.errors.push_back(std::move(err));

                std::ostringstream doss;
                doss << formatEntityType(nodeType) << " #" << nodeId << " at "
                     << displayPair(pos.x, pos.y) << ": " << outcome.errorMessage;
                addDiagnostic(report.diagnostics, DiagnosticSeverity::Warning,
                              ErrorCode::ValidationFailed, "REQ-CALC-006", doss.str(),
                              nodeId, pos);
                ++report.junctionsUnsolved;
            }

            if (options.applyResultsToProject) {
                if (auto* targetFittings = getEntityFittingsMutable(ent)) {
                    *targetFittings = assignment.fittings;
                }
            }

            report.assignments.push_back(std::move(assignment));
            ++report.junctionsProcessed;
        }

        return Result<FittingSelectionReport>::success(std::move(report));
    }

    Result<int> applyBatchFittingOverride(
        Project& project,
        const BatchFittingFilter& filter,
        const std::vector<SelectedFittingRecord>& replacementFittings,
        const FittingSelectionReport* lastReport) const override {
        for (const auto& rec : replacementFittings) {
            if (rec.quantity <= 0) {
                return Result<int>::failure(
                    ErrorCode::InvalidArgument,
                    "Replacement fitting quantities must be greater than zero.");
            }
        }

        std::unordered_set<EntityId> reportedNodes;
        std::unordered_map<EntityId, std::vector<std::string>> nodeErrorsLower;
        std::unordered_map<EntityId, std::optional<double>> nodeBendAngles;

        if (lastReport != nullptr) {
            for (const auto& a : lastReport->assignments) {
                reportedNodes.insert(a.nodeId);
                nodeBendAngles[a.nodeId] = a.bendAngleDeg;
                if (!a.errorMessage.empty()) {
                    nodeErrorsLower[a.nodeId].push_back(toLowerAscii(a.errorMessage));
                }
            }
            for (const auto& e : lastReport->errors) {
                reportedNodes.insert(e.nodeId);
                nodeErrorsLower[e.nodeId].push_back(toLowerAscii(e.reason));
            }
        }

        const std::string needleLower = toLowerAscii(filter.exactErrorSubstring);
        int modifiedCount = 0;

        for (auto& [uid, ent] : project.entities) {
            auto* fittings = getEntityFittingsMutable(ent);
            if (fittings == nullptr) {
                continue;
            }

            bool match = false;
            switch (filter.mode) {
                case BatchFittingFilterMode::AllFittings:
                    match = !fittings->empty() || reportedNodes.contains(uid);
                    break;
                case BatchFittingFilterMode::ExactErrors: {
                    auto itErr = nodeErrorsLower.find(uid);
                    if (itErr != nodeErrorsLower.end() && !itErr->second.empty()) {
                        if (needleLower.empty()) {
                            match = true;
                        } else {
                            for (const auto& msg : itErr->second) {
                                if (msg.find(needleLower) != std::string::npos) {
                                    match = true;
                                    break;
                                }
                            }
                        }
                    }
                    break;
                }
                case BatchFittingFilterMode::BendAngleRange: {
                    auto itAng = nodeBendAngles.find(uid);
                    if (itAng != nodeBendAngles.end() && itAng->second.has_value()) {
                        const double ang = *itAng->second;
                        if (ang >= filter.minBendAngleDeg - kAngleEps &&
                            ang <= filter.maxBendAngleDeg + kAngleEps) {
                            match = true;
                        }
                    }
                    break;
                }
            }

            if (match) {
                *fittings = replacementFittings;
                ++modifiedCount;
            }
        }

        return Result<int>::success(modifiedCount);
    }

    Status setEntityFittings(
        Project& project,
        EntityId entityId,
        const std::vector<SelectedFittingRecord>& fittings) const override {
        EntityVariant* ent = project.findEntityMutable(entityId);
        if (ent == nullptr) {
            return Status::failure(
                ErrorCode::NotFound,
                "Entity not found for manual fitting override.");
        }
        auto* target = getEntityFittingsMutable(*ent);
        if (target == nullptr) {
            return Status::failure(
                ErrorCode::InvalidArgument,
                "Entity type does not support selected fittings.");
        }
        for (const auto& rec : fittings) {
            if (rec.quantity <= 0) {
                return Status::failure(
                    ErrorCode::InvalidArgument,
                    "Fitting quantity must be greater than zero.");
            }
        }
        *target = fittings;
        return Status::success();
    }
};

}  // namespace

std::unique_ptr<IFittingSelectionEngine> createFittingSelectionEngine() {
    return std::make_unique<FittingSelectionEngine>();
}

}  // namespace irrigation::core
