// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/validation.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "irrigation/contracts/number_format.hpp"

namespace irrigation::core {

namespace {

constexpr double kCoordTolerance = 1e-6;
constexpr double kAreaTolerance = 1e-9;
constexpr double kMinMultiplier = 0.0001;
constexpr double kMaxMultiplier = 9.9999;

constexpr std::size_t kMaxWaterSupplies = 1;
constexpr std::size_t kMaxPipesOnWaterSupply = 1;
constexpr std::size_t kMaxConnectionsPerJunction = 4;
constexpr std::size_t kMaxControlValves = 36;
constexpr std::size_t kMaxPipesPerMainline = 200;
constexpr std::size_t kMaxPipesPerZone = 200;
constexpr std::size_t kMaxJunctionsPerMainline = 400;
constexpr std::size_t kMaxJunctionsPerZone = 400;
constexpr std::size_t kMaxPumpsInLoopedNetwork = 5;
constexpr std::size_t kMaxIrrigationAreas = 50;
constexpr std::size_t kMinAreaVertices = 3;
constexpr std::size_t kMaxAreaVertices = 91;
constexpr std::size_t kMaxSupplierMultipliers = 260;
constexpr std::size_t kMaxDescriptionLen = 40;
constexpr std::size_t kMaxWarehouseLen = 32;
constexpr std::size_t kRequiredSupplierCodeLen = 4;
constexpr std::size_t kMaxEnabledPipesPerUsage = 40;

void addDiagnostic(std::vector<Diagnostic>& out,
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
    out.push_back(std::move(d));
}

bool isWhitespaceOnly(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isspace(c) != 0;
    });
}

bool isHydraulicNodeType(EntityType type) {
    switch (type) {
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

bool isPointHydraulicItemType(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
            return true;
        default:
            return false;
    }
}

std::optional<Point2D> getEntityPosition(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity> ||
                          std::is_same_v<T, SpotHeightEntity> ||
                          std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        entity);
}

bool pointsCoincident(const Point2D& a, const Point2D& b) {
    return std::abs(a.x - b.x) <= kCoordTolerance &&
           std::abs(a.y - b.y) <= kCoordTolerance;
}

std::string formatPoint(const Point2D& p) {
    // Display decimal separator; ';' separates the pair when the decimal is ','.
    std::ostringstream xs;
    xs.imbue(std::locale::classic());
    xs << p.x;
    std::ostringstream ys;
    ys.imbue(std::locale::classic());
    ys << p.y;
    return "(" + localizeDecimalPoint(xs.str()) + displayNumberFormat().listSeparator + " " +
           localizeDecimalPoint(ys.str()) + ")";
}

std::pair<EntityId, EntityId> undirectedEdgeKey(EntityId a, EntityId b) {
    return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
}

bool assemblyForbiddenOnGroup(CatalogGroup group) {
    // M12 (reopened DEC-13): Nozzle assemblies are permitted with cycle detection.
    // M13 (REQ-DOM-050, FQHelp §3.8.2): Tape assemblies are forbidden along with Pipes and Wires.
    return group == CatalogGroup::Pipes ||
           group == CatalogGroup::Tapes ||
           group == CatalogGroup::Wires;
}

const char* catalogGroupLabel(CatalogGroup group) {
    switch (group) {
        case CatalogGroup::Pipes: return "pipes";
        case CatalogGroup::Tapes: return "tapes";
        case CatalogGroup::Valves: return "valves";
        case CatalogGroup::OtherHydraulics: return "other_hydraulics";
        case CatalogGroup::Pumps: return "pumps";
        case CatalogGroup::Outlets: return "outlets";
        case CatalogGroup::Nozzles: return "nozzles";
        case CatalogGroup::OutletConnectors: return "outlet_connectors";
        case CatalogGroup::LateralTakeOffs: return "lateral_take_offs";
        case CatalogGroup::Couplers: return "couplers";
        case CatalogGroup::Elbows: return "elbows";
        case CatalogGroup::Tees: return "tees";
        case CatalogGroup::Crosses: return "crosses";
        case CatalogGroup::Wires: return "wires";
        case CatalogGroup::Controllers: return "controllers";
        case CatalogGroup::Lights: return "lights";
        case CatalogGroup::OtherElectrics: return "other_electrics";
        case CatalogGroup::Miscellaneous: return "miscellaneous";
    }
    return "unknown";
}

struct CatalogItemKey {
    CatalogGroup group;
    CatalogItemId id;

    bool operator==(const CatalogItemKey& other) const = default;
};

struct CatalogItemKeyHash {
    std::size_t operator()(const CatalogItemKey& k) const noexcept {
        std::size_t h1 = std::hash<int>{}(static_cast<int>(k.group));
        std::size_t h2 = std::hash<std::string>{}(k.id);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

struct CatalogItemRef {
    CatalogGroup group;
    const CatalogItemBase* base = nullptr;
};

// Look up catalog maps for validation
const OtherHydraulicCatalogItem* findOtherHydraulic(const CatalogSnapshot& catalog,
                                                    const CatalogItemId& id) {
    for (const auto& item : catalog.otherHydraulics) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

bool pipeExistsInCatalog(const CatalogSnapshot& catalog, const CatalogItemId& id) {
    for (const auto& item : catalog.pipes) {
        if (item.base.id == id) {
            return true;
        }
    }
    return false;
}

bool isEnabledUsageCode(const std::string& usageCode) {
    if (usageCode.empty()) {
        return false;
    }
    return usageCode != "N" && usageCode != "n";
}

void validateBaseItem(const CatalogItemBase& base,
                      CatalogGroup group,
                      std::vector<Diagnostic>& diags) {
    const std::string label =
        std::string(catalogGroupLabel(group)) + "[" +
        (base.id.empty() ? "<empty>" : base.id) + "]";

    if (base.id.empty()) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-010", label + ": catalog item ID is required.");
    }

    if (base.description.empty() || isWhitespaceOnly(base.description)) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011", label + ": description is required.");
    } else if (base.description.size() > kMaxDescriptionLen) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011",
                      label + ": description exceeds maximum length of 40 characters.");
    }

    if (base.warehouseCode.size() > kMaxWarehouseLen) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011",
                      label + ": warehouse code exceeds maximum length of 32 characters.");
    }

    if (base.supplierCode.size() != kRequiredSupplierCodeLen) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011",
                      label + ": supplier code must be exactly 4 characters.");
    }

    if (!std::isfinite(base.wholesaleCost) || base.wholesaleCost < 0.0) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011",
                      label + ": wholesale cost must be finite and >= 0.");
    }

    if (!std::isfinite(base.retailPrice) || base.retailPrice < 0.0) {
        addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                      "REQ-DOM-011",
                      label + ": retail price must be finite and >= 0.");
    }

    if (base.isAssembly) {
        if (assemblyForbiddenOnGroup(group)) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                          "REQ-DOM-013",
                          label + ": assemblies are forbidden in catalog group '" +
                              catalogGroupLabel(group) + "'.");
        }
        if (base.assemblyMembers.empty()) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                          "REQ-DOM-013",
                          label + ": assembly must contain at least one member item.");
        }
        for (const auto& member : base.assemblyMembers) {
            if (!std::isfinite(member.quantity) || member.quantity <= 0.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-013",
                              label + ": assembly member '" + member.itemId +
                                  "' quantity must be > 0.");
            }
        }
    }
}

void detectAssemblyCyclesAndOutletRules(
    const std::unordered_map<CatalogItemKey, CatalogItemRef, CatalogItemKeyHash>& allItems,
    std::vector<Diagnostic>& diags) {
    // 0 = unvisited, 1 = visiting (on DFS stack), 2 = visited
    std::unordered_map<CatalogItemKey, int, CatalogItemKeyHash> state;
    std::unordered_set<CatalogItemKey, CatalogItemKeyHash> reportedCycle;

    auto dfs = [&](auto&& self, const CatalogItemKey& key) -> void {
        auto it = allItems.find(key);
        if (it == allItems.end() || !it->second.base->isAssembly) {
            state[key] = 2;
            return;
        }
        state[key] = 1;
        for (const auto& member : it->second.base->assemblyMembers) {
            CatalogItemKey next{member.group, member.itemId};
            const int nextState = state.contains(next) ? state[next] : 0;
            if (nextState == 1) {
                if (reportedCycle.insert(key).second) {
                    addDiagnostic(
                        diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                        "REQ-DOM-013",
                        std::string(catalogGroupLabel(key.group)) + "[" + key.id +
                            "]: assembly contains a cyclic reference involving '" +
                            member.itemId + "'.");
                }
            } else if (nextState == 0) {
                self(self, next);
            }
        }
        state[key] = 2;
    };

    for (const auto& [key, ref] : allItems) {
        if (ref.base->isAssembly && (!state.contains(key) || state[key] == 0)) {
            dfs(dfs, key);
        }
    }

    // Outlet assembly rules:
    // - May contain at most one Outlet item
    // - Cannot nest another Outlet assembly
    for (const auto& [key, ref] : allItems) {
        if (key.group != CatalogGroup::Outlets || !ref.base->isAssembly) {
            continue;
        }
        int outletCount = 0;
        bool nestsOutletAssembly = false;

        // Guard against cycles during recursive counting
        std::unordered_set<CatalogItemKey, CatalogItemKeyHash> active;
        auto inspect = [&](auto&& self, const CatalogItemBase& asmBase) -> void {
            for (const auto& member : asmBase.assemblyMembers) {
                CatalogItemKey mKey{member.group, member.itemId};
                if (member.group == CatalogGroup::Outlets) {
                    auto mIt = allItems.find(mKey);
                    if (mIt != allItems.end() && mIt->second.base->isAssembly) {
                        nestsOutletAssembly = true;
                        continue;
                    }
                    // Each outlet member contributes quantity (ceil/int count or >= 1)
                    if (member.quantity > 1.0 + 1e-9) {
                        // Bounded cast: ceil() of a huge/non-finite quantity is UB for int.
                        constexpr double kMaxCount = 1.0e6;
                        const double q = std::ceil(member.quantity);
                        const int add = (std::isfinite(q) && q < kMaxCount)
                                            ? static_cast<int>(q)
                                            : static_cast<int>(kMaxCount);
                        outletCount = std::min(outletCount + add, 1000000000);
                    } else {
                        outletCount += 1;
                    }
                } else {
                    auto mIt = allItems.find(mKey);
                    if (mIt != allItems.end() && mIt->second.base->isAssembly) {
                        if (active.insert(mKey).second) {
                            self(self, *mIt->second.base);
                            active.erase(mKey);
                        }
                    }
                }
            }
        };

        active.insert(key);
        inspect(inspect, *ref.base);

        if (nestsOutletAssembly) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                          "REQ-DOM-013",
                          "outlets[" + key.id +
                              "]: outlet assembly cannot nest another outlet assembly.");
        }
        if (outletCount > 1) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                          "REQ-DOM-013",
                          "outlets[" + key.id +
                              "]: outlet assembly may contain at most one outlet member.");
        }
    }
}

// Geometric helpers for IrrigationArea polygon validation
double cross2d(const Point2D& o, const Point2D& a, const Point2D& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

bool pointOnSegment(const Point2D& p, const Point2D& a, const Point2D& b) {
    return std::min(a.x, b.x) - 1e-9 <= p.x && p.x <= std::max(a.x, b.x) + 1e-9 &&
           std::min(a.y, b.y) - 1e-9 <= p.y && p.y <= std::max(a.y, b.y) + 1e-9;
}

bool segmentsIntersect(const Point2D& a, const Point2D& b,
                       const Point2D& c, const Point2D& d) {
    const double d1 = cross2d(a, b, c);
    const double d2 = cross2d(a, b, d);
    const double d3 = cross2d(c, d, a);
    const double d4 = cross2d(c, d, b);

    if (((d1 > 1e-9 && d2 < -1e-9) || (d1 < -1e-9 && d2 > 1e-9)) &&
        ((d3 > 1e-9 && d4 < -1e-9) || (d3 < -1e-9 && d4 > 1e-9))) {
        return true;
    }

    if (std::abs(d1) <= 1e-9 && pointOnSegment(c, a, b)) return true;
    if (std::abs(d2) <= 1e-9 && pointOnSegment(d, a, b)) return true;
    if (std::abs(d3) <= 1e-9 && pointOnSegment(a, c, d)) return true;
    if (std::abs(d4) <= 1e-9 && pointOnSegment(b, c, d)) return true;

    return false;
}

bool polygonIsSelfIntersecting(const std::vector<Point2D>& verts) {
    std::vector<Point2D> ring = verts;
    if (ring.size() >= 2 && pointsCoincident(ring.front(), ring.back())) {
        ring.pop_back();
    }
    const std::size_t n = ring.size();
    if (n < 3) {
        return false;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const Point2D& a = ring[i];
        const Point2D& b = ring[(i + 1) % n];
        for (std::size_t j = i + 1; j < n; ++j) {
            // Skip adjacent edges (including wrap-around edge n-1 and 0)
            if (j == i + 1 || (i == 0 && j == n - 1)) {
                continue;
            }
            const Point2D& c = ring[j];
            const Point2D& d = ring[(j + 1) % n];
            if (segmentsIntersect(a, b, c, d)) {
                return true;
            }
        }
    }
    return false;
}

double polygonAbsArea(const std::vector<Point2D>& verts) {
    std::vector<Point2D> ring = verts;
    if (ring.size() >= 2 && pointsCoincident(ring.front(), ring.back())) {
        ring.pop_back();
    }
    const std::size_t n = ring.size();
    if (n < 3) {
        return 0.0;
    }
    // Shoelace relative to ring[0]: at survey coordinates (~1e6, 5e6) the absolute form
    // cancels ~1e12-sized terms and a collinear ring no longer sums to ~0.
    const Point2D& o = ring[0];
    double sum = 0.0;
    for (std::size_t i = 1; i + 1 < n; ++i) {
        sum += cross2d(o, ring[i], ring[i + 1]);
    }
    return 0.5 * std::abs(sum);
}

// Hydraulic graph representation built once per validation call
struct PipeEdge {
    EntityId pipeId = kInvalidEntityId;
    EntityId u = kInvalidEntityId;
    EntityId v = kInvalidEntityId;
    PipeNetworkRole explicitRole = PipeNetworkRole::Unclassified;
};

struct HydraulicGraph {
    std::unordered_map<EntityId, EntityType> nodeTypes;
    std::unordered_map<EntityId, std::vector<std::size_t>> adj;  // node -> edge indices
    std::vector<PipeEdge> edges;
    std::vector<EntityId> waterSupplies;
    std::vector<EntityId> controlValves;
    std::vector<EntityId> outlets;
    std::vector<EntityId> pumps;
    std::vector<EntityId> miscHydraulics;

    // Connected components of G \ V_valves
    // compId[node] for every non-valve hydraulic node
    std::unordered_map<EntityId, int> compId;
    std::vector<bool> compHasWaterSupply;
    std::vector<std::set<EntityId>> compValves;
    std::vector<std::size_t> compOutletCount;
    std::vector<std::size_t> compNodeCount;
    std::vector<std::size_t> compJunctionCount;
    std::vector<std::size_t> compPipeCount;

    static EntityId otherEndpoint(const PipeEdge& e, EntityId node) {
        return e.u == node ? e.v : e.u;
    }

    void build(const Project& project) {
        for (const auto& [id, ent] : project.entities) {
            const EntityType type = getEntityType(ent);
            if (isHydraulicNodeType(type)) {
                nodeTypes[id] = type;
                adj[id];  // ensure entry exists
                switch (type) {
                    case EntityType::WaterSupply: waterSupplies.push_back(id); break;
                    case EntityType::ControlValve: controlValves.push_back(id); break;
                    case EntityType::Outlet: outlets.push_back(id); break;
                    case EntityType::Pump: pumps.push_back(id); break;
                    case EntityType::MiscHydraulic: miscHydraulics.push_back(id); break;
                    default: break;
                }
            }
        }

        for (const auto& [id, ent] : project.entities) {
            if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                const bool uValid = nodeTypes.contains(pipe->startNodeId);
                const bool vValid = nodeTypes.contains(pipe->endNodeId);
                if (uValid && vValid && pipe->startNodeId != pipe->endNodeId) {
                    const std::size_t edgeIdx = edges.size();
                    edges.push_back(PipeEdge{id, pipe->startNodeId, pipe->endNodeId,
                                             pipe->networkRole});
                    adj[pipe->startNodeId].push_back(edgeIdx);
                    adj[pipe->endNodeId].push_back(edgeIdx);
                }
            }
        }

        // Compute connected components of G \ V_valves
        int nextComp = 0;
        for (const auto& [id, type] : nodeTypes) {
            if (type == EntityType::ControlValve || compId.contains(id)) {
                continue;
            }
            const int cid = nextComp++;
            compHasWaterSupply.push_back(false);
            compValves.emplace_back();
            compOutletCount.push_back(0);
            compNodeCount.push_back(0);
            compJunctionCount.push_back(0);
            compPipeCount.push_back(0);

            std::queue<EntityId> q;
            q.push(id);
            compId[id] = cid;

            while (!q.empty()) {
                const EntityId cur = q.front();
                q.pop();
                const EntityType curType = nodeTypes[cur];
                ++compNodeCount[static_cast<std::size_t>(cid)];
                if (curType == EntityType::WaterSupply) {
                    compHasWaterSupply[static_cast<std::size_t>(cid)] = true;
                } else if (curType == EntityType::Outlet) {
                    ++compOutletCount[static_cast<std::size_t>(cid)];
                } else if (curType == EntityType::HydraulicJunction) {
                    ++compJunctionCount[static_cast<std::size_t>(cid)];
                }

                for (std::size_t edgeIdx : adj[cur]) {
                    const EntityId nxt = otherEndpoint(edges[edgeIdx], cur);
                    if (nodeTypes[nxt] == EntityType::ControlValve) {
                        compValves[static_cast<std::size_t>(cid)].insert(nxt);
                        continue;
                    }
                    if (!compId.contains(nxt)) {
                        compId[nxt] = cid;
                        q.push(nxt);
                    }
                }
            }
        }

        // Count pipes belonging to each component (internal + incident to its valves)
        for (const auto& e : edges) {
            const bool uValve = nodeTypes[e.u] == EntityType::ControlValve;
            const bool vValve = nodeTypes[e.v] == EntityType::ControlValve;
            if (!uValve && !vValve) {
                const int cid = compId[e.u];
                ++compPipeCount[static_cast<std::size_t>(cid)];
            } else if (!uValve && vValve) {
                const int cid = compId[e.u];
                ++compPipeCount[static_cast<std::size_t>(cid)];
            } else if (uValve && !vValve) {
                const int cid = compId[e.v];
                ++compPipeCount[static_cast<std::size_t>(cid)];
            }
        }
    }

    // Tarjan's bridge-finding algorithm on full hydraulic graph
    void findNodesInLoops(std::unordered_set<EntityId>& nodesInLoops,
                          bool& hasAnyLoop) const {
        nodesInLoops.clear();
        hasAnyLoop = false;

        std::unordered_map<EntityId, int> disc;
        std::unordered_map<EntityId, int> low;
        std::vector<bool> isBridge(edges.size(), true);
        int timer = 0;

        auto dfs = [&](auto&& self, EntityId u, std::size_t parentEdge) -> void {
            disc[u] = low[u] = ++timer;
            auto it = adj.find(u);
            if (it == adj.end()) {
                return;
            }
            for (std::size_t edgeIdx : it->second) {
                if (edgeIdx == parentEdge) {
                    continue;
                }
                const EntityId v = otherEndpoint(edges[edgeIdx], u);
                if (!disc.contains(v)) {
                    self(self, v, edgeIdx);
                    low[u] = std::min(low[u], low[v]);
                    if (low[v] <= disc[u]) {
                        isBridge[edgeIdx] = false;
                    }
                } else {
                    low[u] = std::min(low[u], disc[v]);
                    isBridge[edgeIdx] = false;
                }
            }
        };

        const std::size_t noEdge = static_cast<std::size_t>(-1);
        for (const auto& [nodeId, _] : nodeTypes) {
            if (!disc.contains(nodeId)) {
                dfs(dfs, nodeId, noEdge);
            }
        }

        for (std::size_t i = 0; i < edges.size(); ++i) {
            if (!isBridge[i]) {
                hasAnyLoop = true;
                nodesInLoops.insert(edges[i].u);
                nodesInLoops.insert(edges[i].v);
            }
        }
    }
};

std::size_t maxAllowedDegree(const Project& project, EntityId nodeId, EntityType type) {
    switch (type) {
        case EntityType::WaterSupply:
            return kMaxPipesOnWaterSupply;
        case EntityType::Pump:
            return 2;
        case EntityType::MiscHydraulic: {
            if (const auto* ent = project.findEntity(nodeId)) {
                if (const auto* misc = std::get_if<MiscHydraulicEntity>(ent)) {
                    const auto* item = findOtherHydraulic(project.catalog,
                                                          misc->catalogItemId);
                    if (item != nullptr && item->outlet.isEmpty()) {
                        return 1;  // 1-port online item
                    }
                }
            }
            return 2;  // 2-port inline item
        }
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::HydraulicJunction:
        default:
            return kMaxConnectionsPerJunction;
    }
}

class ProjectValidator final : public IProjectValidator {
public:
    ValidationReport validateProject(const Project& project) const override {
        ValidationReport report;

        auto catReport = validateCatalog(project.catalog);
        report.diagnostics.insert(report.diagnostics.end(),
                                  catReport.diagnostics.begin(),
                                  catReport.diagnostics.end());

        auto topoReport = validateNetworkTopology(project);
        report.diagnostics.insert(report.diagnostics.end(),
                                  topoReport.diagnostics.begin(),
                                  topoReport.diagnostics.end());

        validateIrrigationAreas(project, report.diagnostics);
        return report;
    }

    ValidationReport validateCatalog(const CatalogSnapshot& catalog) const override {
        ValidationReport report;
        auto& diags = report.diagnostics;

        // Supplier multipliers table checks
        if (catalog.supplierMultipliers.size() > kMaxSupplierMultipliers) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "Supplier code multipliers count exceeds maximum of 260.");
        }
        for (const auto& entry : catalog.supplierMultipliers) {
            if (entry.supplierCode.size() != kRequiredSupplierCodeLen) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-015",
                              "Supplier multiplier code '" + entry.supplierCode +
                                  "' must be exactly 4 characters.");
            }
            auto checkMult = [&](double val, const char* name) {
                if (!std::isfinite(val) || val < kMinMultiplier || val > kMaxMultiplier) {
                    addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                                  "REQ-LIM-001",
                                  "Supplier '" + entry.supplierCode + "' " + name +
                                      " must be within [0.0001, 9.9999].");
                }
            };
            checkMult(entry.multiplierA, "Multiplier A");
            checkMult(entry.multiplierB, "Multiplier B");
            checkMult(entry.multiplierC, "Multiplier C");
            checkMult(entry.multiplierD, "Multiplier D");
        }

        // Pipe fitting match table checks
        for (const auto& pfm : catalog.pipeFittingMatches) {
            if (pfm.pipeType.size() > 4) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-014",
                              "Pipe fitting match pipe_type '" + pfm.pipeType +
                                  "' exceeds 4 characters.");
            }
            if (pfm.fittingType.size() > 4) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-014",
                              "Pipe fitting match fitting_type '" + pfm.fittingType +
                                  "' exceeds 4 characters.");
            }
        }

        // Collect all items for assembly cycle / outlet checks
        std::unordered_map<CatalogItemKey, CatalogItemRef, CatalogItemKeyHash> allItems;
        auto registerItem = [&](CatalogGroup group, const CatalogItemBase& base) {
            validateBaseItem(base, group, diags);
            if (!base.id.empty()) {
                allItems.insert_or_assign(CatalogItemKey{group, base.id},
                                          CatalogItemRef{group, &base});
            }
        };

        // Pipes
        std::size_t enabledM = 0;
        std::size_t enabledL = 0;
        std::size_t enabledZ = 0;
        for (const auto& item : catalog.pipes) {
            registerItem(CatalogGroup::Pipes, item.base);
            if (item.pipeType.size() > 4) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-016",
                              "pipes[" + item.base.id + "]: pipe_type exceeds 4 characters.");
            }
            if (!std::isfinite(item.actualDiameterMm) || item.actualDiameterMm <= 0.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-008",
                              "pipes[" + item.base.id +
                                  "]: actual_diameter_mm must be > 0.");
            }
            if (!std::isfinite(item.roughnessC) || item.roughnessC <= 0.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-008",
                              "pipes[" + item.base.id + "]: roughness_c must be > 0.");
            }
            if (item.base.usageCode.find('M') != std::string::npos ||
                item.base.usageCode.find('m') != std::string::npos) {
                ++enabledM;
            }
            if (item.base.usageCode.find('L') != std::string::npos ||
                item.base.usageCode.find('l') != std::string::npos) {
                ++enabledL;
            }
            if (item.base.usageCode.find('Z') != std::string::npos ||
                item.base.usageCode.find('z') != std::string::npos) {
                ++enabledZ;
            }
        }
        if (enabledM > kMaxEnabledPipesPerUsage) {
            addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "More than 40 enabled mainline ('M') catalog pipes defined.");
        }
        if (enabledL > kMaxEnabledPipesPerUsage) {
            addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "More than 40 enabled lateral ('L') catalog pipes defined.");
        }
        if (enabledZ > kMaxEnabledPipesPerUsage) {
            addDiagnostic(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "More than 40 enabled zone ('Z') catalog pipes defined.");
        }

        // Valves
        for (const auto& item : catalog.valves) {
            registerItem(CatalogGroup::Valves, item.base);
        }

        // Other hydraulics
        for (const auto& item : catalog.otherHydraulics) {
            registerItem(CatalogGroup::OtherHydraulics, item.base);
            if (item.outlet.matchingCode.empty() &&
                std::abs(item.outlet.nominalDiameterMm) > 1e-9) {
                addDiagnostic(
                    diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                    "REQ-DOM-018",
                    "other_hydraulics[" + item.base.id +
                        "]: 1-port online item with empty outlet code must have 0 outlet diameter.");
            }
        }

        // Pumps
        for (const auto& item : catalog.pumps) {
            registerItem(CatalogGroup::Pumps, item.base);
        }

        // Tapes (M13: REQ-DOM-050, FQHelp §3.8.2)
        std::unordered_map<CatalogItemId, const TapeCatalogItem*> tapeMap;
        for (const auto& item : catalog.tapes) {
            registerItem(CatalogGroup::Tapes, item.base);
            if (!item.base.usageCode.empty() && item.base.usageCode != "L" &&
                item.base.usageCode != "l") {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-050",
                              "tapes[" + item.base.id +
                                  "]: usage code must be 'L' or blank.");
            }
            if (!std::isfinite(item.actualDiameterMm) || item.actualDiameterMm <= 0.0 ||
                !std::isfinite(item.roughnessC) || item.roughnessC <= 0.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-008",
                              "tapes[" + item.base.id +
                                  "]: actual diameter and roughness C must be > 0.");
            }
            if (!std::isfinite(item.minPressureM) || !std::isfinite(item.maxPressureM) ||
                (item.maxPressureM > 0.0 && item.minPressureM > item.maxPressureM)) {
                // maxPressureM <= 0 means "no upper limit" (engine treats it as +infinity).
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-008",
                              "tapes[" + item.base.id +
                                  "]: min_pressure_m must be <= max_pressure_m.");
            }
            if (!std::isfinite(item.emitterBarbFactorKd) ||
                item.emitterBarbFactorKd < 0.0 || item.emitterBarbFactorKd > 2.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-050",
                              "tapes[" + item.base.id +
                                  "]: emitter barb factor Kd must be in [0, 2].");
            }
            if (!std::isfinite(item.emitterSpacingM) || item.emitterSpacingM <= 0.0 ||
                !std::isfinite(item.emitterConstantK) || item.emitterConstantK <= 0.0 ||
                !std::isfinite(item.emitterIndexN) || item.emitterIndexN < 0.0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-050",
                              "tapes[" + item.base.id +
                                  "]: emitter spacing and K must be > 0 and n >= 0.");
            }
            if (!item.base.id.empty()) {
                tapeMap[item.base.id] = &item;
            }
        }

        // Build nozzle lookup map before validating outlets
        std::unordered_map<CatalogItemId, const NozzleCatalogItem*> nozzleMap;
        for (const auto& item : catalog.nozzles) {
            registerItem(CatalogGroup::Nozzles, item.base);
            if (!std::isfinite(item.minPressureM) || !std::isfinite(item.maxPressureM) ||
                (item.maxPressureM > 0.0 && item.minPressureM > item.maxPressureM)) {
                // maxPressureM <= 0 means "no upper limit" (engine treats it as +infinity).
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-008",
                              "nozzles[" + item.base.id +
                                  "]: min_pressure_m must be <= max_pressure_m.");
            }
            if (!item.base.id.empty()) {
                nozzleMap[item.base.id] = &item;
            }
        }

        // Outlets
        for (const auto& item : catalog.outlets) {
            registerItem(CatalogGroup::Outlets, item.base);
            if (item.arcType == OutletArcType::DemandPoint) {
                if (!item.linkedNozzleIds.empty()) {
                    addDiagnostic(diags, DiagnosticSeverity::Error,
                                  ErrorCode::ValidationFailed, "REQ-DOM-020",
                                  "outlets[" + item.base.id +
                                      "]: demand point outlet must not link any nozzles.");
                }
            } else if (item.arcType == OutletArcType::Matched) {
                for (const auto& nzId : item.linkedNozzleIds) {
                    auto it = nozzleMap.find(nzId);
                    if (it != nozzleMap.end() &&
                        std::abs(it->second->arcDeg - 360.0) > 1e-6) {
                        addDiagnostic(
                            diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                            "REQ-DOM-021",
                            "outlets[" + item.base.id +
                                "]: linked nozzle '" + nzId +
                                "' on matched outlet must have arc_deg == 360.");
                    }
                }
            }
        }

        // Remaining catalog groups
        for (const auto& item : catalog.outletConnectors) {
            registerItem(CatalogGroup::OutletConnectors, item.base);
        }
        for (const auto& item : catalog.lateralTakeOffs) {
            registerItem(CatalogGroup::LateralTakeOffs, item.base);
        }
        for (const auto& item : catalog.couplers) {
            registerItem(CatalogGroup::Couplers, item.base);
        }
        for (const auto& item : catalog.elbows) {
            registerItem(CatalogGroup::Elbows, item.base);
        }
        for (const auto& item : catalog.tees) {
            registerItem(CatalogGroup::Tees, item.base);
        }
        for (const auto& item : catalog.crosses) {
            registerItem(CatalogGroup::Crosses, item.base);
        }
        for (const auto& item : catalog.wires) {
            registerItem(CatalogGroup::Wires, item.base);
            if (item.wireType.size() > 3) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-024",
                              "wires[" + item.base.id + "]: wire_type exceeds 3 characters.");
            }
        }
        for (const auto& item : catalog.controllers) {
            registerItem(CatalogGroup::Controllers, item.base);
        }
        for (const auto& item : catalog.lights) {
            registerItem(CatalogGroup::Lights, item.base);
        }
        for (const auto& item : catalog.otherElectrics) {
            registerItem(CatalogGroup::OtherElectrics, item.base);
        }
        for (const auto& item : catalog.miscellaneous) {
            registerItem(CatalogGroup::Miscellaneous, item.base);
        }

        // Assembly graph cycle detection and outlet assembly nesting rules
        detectAssemblyCyclesAndOutletRules(allItems, diags);

        return report;
    }

    ValidationReport validateNetworkTopology(const Project& project) const override {
        ValidationReport report;
        auto& diags = report.diagnostics;

        HydraulicGraph graph;
        graph.build(project);

        // 1. Water supply limit (<= 1)
        if (graph.waterSupplies.size() > kMaxWaterSupplies) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "Only one water supply allowed per project.",
                          graph.waterSupplies[1],
                          getEntityPosition(*project.findEntity(graph.waterSupplies[1])));
        }

        // 2. Control valve limit (<= 36)
        if (graph.controlValves.size() > kMaxControlValves) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "Maximum number of control valves (36) exceeded.",
                          graph.controlValves[kMaxControlValves],
                          getEntityPosition(
                              *project.findEntity(graph.controlValves[kMaxControlValves])));
        }

        // 3. Unique non-empty zone names (REQ-VAL-006)
        std::unordered_set<std::string> seenZoneNames;
        for (EntityId cvId : graph.controlValves) {
            const auto* cv = std::get_if<ControlValveEntity>(project.findEntity(cvId));
            if (cv == nullptr) {
                continue;
            }
            if (cv->zoneName.empty() || isWhitespaceOnly(cv->zoneName)) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-006",
                              "Control valve zone name must be non-empty.",
                              cvId, cv->position);
            } else if (!seenZoneNames.insert(cv->zoneName).second) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-006",
                              "Duplicate control valve zone name: '" + cv->zoneName + "'.",
                              cvId, cv->position);
            }
        }

        // 4. Pipe referential integrity, self-loops, duplicate parallel pipes
        std::set<std::pair<EntityId, EntityId>> seenEdges;
        for (const auto& [id, ent] : project.entities) {
            const auto* pipe = std::get_if<PipeEntity>(&ent);
            if (pipe == nullptr) {
                continue;
            }
            const bool startOk = graph.nodeTypes.contains(pipe->startNodeId);
            const bool endOk = graph.nodeTypes.contains(pipe->endNodeId);
            if (!startOk) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-003",
                              "Pipe references missing or non-hydraulic start node ID " +
                                  std::to_string(pipe->startNodeId) + ".",
                              id);
            }
            if (!endOk) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-003",
                              "Pipe references missing or non-hydraulic end node ID " +
                                  std::to_string(pipe->endNodeId) + ".",
                              id);
            }
            if (startOk && endOk) {
                if (pipe->startNodeId == pipe->endNodeId) {
                    addDiagnostic(diags, DiagnosticSeverity::Error,
                                  ErrorCode::TopologicalViolation, "REQ-VAL-003",
                                  "Self-loop pipe is not allowed.",
                                  id, getEntityPosition(*project.findEntity(pipe->startNodeId)));
                } else {
                    auto key = undirectedEdgeKey(pipe->startNodeId, pipe->endNodeId);
                    if (!seenEdges.insert(key).second) {
                        addDiagnostic(diags, DiagnosticSeverity::Error,
                                      ErrorCode::TopologicalViolation, "REQ-VAL-003",
                                      "Duplicate parallel pipe between nodes " +
                                          std::to_string(key.first) + " and " +
                                          std::to_string(key.second) + ".",
                                      id);
                    }
                }
            }
            if (!pipe->catalogPipeId.empty() &&
                !pipeExistsInCatalog(project.catalog, pipe->catalogPipeId)) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::NotFound,
                              "REQ-DOM-010",
                              "Pipe references unknown catalog pipe ID '" +
                                  pipe->catalogPipeId + "'.",
                              id);
            }
        }

        // 4b. M13 Tape / Dripline validation (REQ-DOM-050, DES 499, mid-tape junction, telescoping)
        auto distPtToSeg = [](const Point2D& p, const Point2D& a, const Point2D& b, double& outT) {
            const double dx = b.x - a.x;
            const double dy = b.y - a.y;
            const double lenSq = dx * dx + dy * dy;
            if (lenSq <= 1e-18) {
                outT = 0.0;
                return std::hypot(p.x - a.x, p.y - a.y);
            }
            outT = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / lenSq, 0.0, 1.0);
            return std::hypot(p.x - (a.x + outT * dx), p.y - (a.y + outT * dy));
        };
        for (const auto& [id, ent] : project.entities) {
            const auto* tape = std::get_if<TapeEntity>(&ent);
            if (tape == nullptr) {
                continue;
            }
            if (tape->vertices.size() < 2) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-050",
                              "Tape lateral must contain at least 2 vertices.",
                              id);
            }
            const EntityVariant* startEnt = project.findEntity(tape->startNodeId);
            if (startEnt == nullptr) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-DOM-050",
                              "Tape lateral references missing start node ID " +
                                  std::to_string(tape->startNodeId) + ".",
                              id);
            } else if (std::holds_alternative<ControlValveEntity>(*startEnt)) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "DES-499",
                              "DES 499: Tapes must not be connected directly to control valves.",
                              id, getEntityPosition(*startEnt));
            }
            const TapeCatalogItem* matchedTapeCat = nullptr;
            if (!tape->catalogTapeId.empty()) {
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tape->catalogTapeId) {
                        matchedTapeCat = &tc;
                        break;
                    }
                }
                if (matchedTapeCat == nullptr) {
                    addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::NotFound,
                                  "REQ-DOM-050",
                                  "Tape references unknown catalog tape ID '" +
                                      tape->catalogTapeId + "'.",
                                  id);
                }
            }
            // Mid-tape junction warning: warn if any HydraulicJunction lies strictly on
            // an interior vertex or segment of this tape lateral.
            if (tape->vertices.size() >= 2) {
                for (const auto& [jid, jent] : project.entities) {
                    const auto* junc = std::get_if<HydraulicJunctionEntity>(&jent);
                    if (junc == nullptr || jid == tape->startNodeId) {
                        continue;
                    }
                    if (pointsCoincident(junc->position, tape->vertices.front()) ||
                        pointsCoincident(junc->position, tape->vertices.back())) {
                        continue;
                    }
                    bool onInterior = false;
                    for (std::size_t vi = 1; vi + 1 < tape->vertices.size(); ++vi) {
                        if (pointsCoincident(junc->position, tape->vertices[vi])) {
                            onInterior = true;
                            break;
                        }
                    }
                    if (!onInterior) {
                        for (std::size_t si = 1; si < tape->vertices.size(); ++si) {
                            double tParam = 0.0;
                            const double d = distPtToSeg(
                                junc->position, tape->vertices[si - 1],
                                tape->vertices[si], tParam);
                            if (d <= 1e-4 && tParam > 1e-6 && tParam < 1.0 - 1e-6) {
                                onInterior = true;
                                break;
                            }
                        }
                    }
                    if (onInterior) {
                        addDiagnostic(diags, DiagnosticSeverity::Warning,
                                      ErrorCode::ValidationFailed, "REQ-DOM-050",
                                      "Mid-tape junction detected on tape lateral #" +
                                          std::to_string(id) + " at junction #" +
                                          std::to_string(jid) + ".",
                                      id, junc->position);
                    }
                }
            }
            // Telescoping warning: warn if tape internal diameter exceeds connected submain pipe.
            if (matchedTapeCat != nullptr && matchedTapeCat->actualDiameterMm > 0.0) {
                if (auto adjIt = graph.adj.find(tape->startNodeId); adjIt != graph.adj.end()) {
                    for (std::size_t edgeIdx : adjIt->second) {
                        const EntityId pipeId = graph.edges[edgeIdx].pipeId;
                        const auto* pipeEnt =
                            std::get_if<PipeEntity>(project.findEntity(pipeId));
                        if (pipeEnt == nullptr || pipeEnt->catalogPipeId.empty()) {
                            continue;
                        }
                        for (const auto& pc : project.catalog.pipes) {
                            if (pc.base.id == pipeEnt->catalogPipeId &&
                                pc.actualDiameterMm > 0.0 &&
                                matchedTapeCat->actualDiameterMm > pc.actualDiameterMm + 1e-6) {
                                addDiagnostic(diags, DiagnosticSeverity::Warning,
                                              ErrorCode::ValidationFailed, "REQ-DOM-050",
                                              "Telescoping warning: tape '" +
                                                  matchedTapeCat->base.id +
                                                  "' diameter exceeds connected submain pipe '" +
                                                  pc.base.id + "'.",
                                              id,
                                              startEnt ? getEntityPosition(*startEnt)
                                                       : std::nullopt);
                                break;
                            }
                        }
                    }
                }
            }
        }

        // 4c. Regulated tapes in the same zone must share one Submain Min Pressure.
        // A zone is the pipe-connected node set reachable from the tape's start node
        // without crossing a control valve.
        {
            struct RegTape { EntityId id; EntityId startNode; double minP; };
            std::vector<RegTape> regTapes;
            for (const auto& [id, ent] : project.entities) {
                const auto* tape = std::get_if<TapeEntity>(&ent);
                if (tape != nullptr && tape->regulated) {
                    regTapes.push_back({id, tape->startNodeId, tape->submainMinPressureM});
                }
            }
            std::unordered_set<EntityId> reported;
            for (std::size_t i = 0; i < regTapes.size(); ++i) {
                std::unordered_set<EntityId> seen{regTapes[i].startNode};
                std::vector<EntityId> stack{regTapes[i].startNode};
                while (!stack.empty()) {
                    const EntityId n = stack.back();
                    stack.pop_back();
                    auto it = graph.adj.find(n);
                    if (it == graph.adj.end()) {
                        continue;
                    }
                    for (std::size_t ei : it->second) {
                        const auto& e = graph.edges[ei];
                        const EntityId other = (e.u == n) ? e.v : e.u;
                        auto tIt = graph.nodeTypes.find(other);
                        if (tIt != graph.nodeTypes.end() && tIt->second == EntityType::ControlValve) {
                            continue;
                        }
                        if (seen.insert(other).second) {
                            stack.push_back(other);
                        }
                    }
                }
                for (std::size_t j = i + 1; j < regTapes.size(); ++j) {
                    if (seen.count(regTapes[j].startNode) == 0 ||
                        std::abs(regTapes[i].minP - regTapes[j].minP) <= 1e-6) {
                        continue;
                    }
                    if (reported.insert(regTapes[j].id).second) {
                        addDiagnostic(diags, DiagnosticSeverity::Error,
                                      ErrorCode::ValidationFailed, "REQ-DOM-050",
                                      "Regulated tapes #" + std::to_string(regTapes[i].id) +
                                          " and #" + std::to_string(regTapes[j].id) +
                                          " in the same zone specify different Submain Min Pressure values.",
                                      regTapes[j].id);
                    }
                }
            }
        }

        // 5. Degree / port constraints per node
        for (const auto& [nodeId, type] : graph.nodeTypes) {
            const std::size_t deg = graph.adj[nodeId].size();
            const std::optional<Point2D> pos = getEntityPosition(*project.findEntity(nodeId));

            if (type == EntityType::WaterSupply && deg > kMaxPipesOnWaterSupply) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Water supply may have at most 1 pipe connected directly.",
                              nodeId, pos);
                continue;
            }
            if (deg > kMaxConnectionsPerJunction) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Junction exceeds maximum of 4 pipe connections.",
                              nodeId, pos);
                continue;
            }
            if (type == EntityType::Pump && deg > 2) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-004",
                              "Pump may connect to at most 2 pipes (inline 2-port).",
                              nodeId, pos);
            } else if (type == EntityType::MiscHydraulic) {
                const auto* misc =
                    std::get_if<MiscHydraulicEntity>(project.findEntity(nodeId));
                const auto* item =
                    misc ? findOtherHydraulic(project.catalog, misc->catalogItemId) : nullptr;
                if (item != nullptr && item->outlet.isEmpty()) {
                    if (deg > 1) {
                        addDiagnostic(
                            diags, DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                            "REQ-VAL-004",
                            "1-port online miscellaneous hydraulic item may have at most 1 pipe connection.",
                            nodeId, pos);
                    }
                } else if (deg > 2) {
                    addDiagnostic(
                        diags, DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                        "REQ-VAL-004",
                        "Inline miscellaneous hydraulic item may connect to at most 2 pipes.",
                        nodeId, pos);
                }
            }
        }

        // 6. Coincident point hydraulic items (REQ-VAL-003 with valve-under-head exception)
        std::vector<std::pair<EntityId, Point2D>> pointItems;
        for (const auto& [id, type] : graph.nodeTypes) {
            if (!isPointHydraulicItemType(type)) {
                continue;
            }
            if (auto pos = getEntityPosition(*project.findEntity(id))) {
                pointItems.emplace_back(id, *pos);
            }
        }
        std::vector<std::vector<EntityId>> coincidentGroups;
        std::vector<bool> grouped(pointItems.size(), false);
        for (std::size_t i = 0; i < pointItems.size(); ++i) {
            if (grouped[i]) {
                continue;
            }
            std::vector<EntityId> grp;
            grp.push_back(pointItems[i].first);
            grouped[i] = true;
            for (std::size_t j = i + 1; j < pointItems.size(); ++j) {
                if (!grouped[j] && pointsCoincident(pointItems[i].second,
                                                    pointItems[j].second)) {
                    grp.push_back(pointItems[j].first);
                    grouped[j] = true;
                }
            }
            if (grp.size() > 1) {
                coincidentGroups.push_back(std::move(grp));
            }
        }

        for (const auto& grp : coincidentGroups) {
            const auto pos = getEntityPosition(*project.findEntity(grp.front()));
            bool isValveUnderHead = false;
            if (grp.size() == 2) {
                EntityId cvId = kInvalidEntityId;
                EntityId outId = kInvalidEntityId;
                for (EntityId id : grp) {
                    const EntityType t = graph.nodeTypes[id];
                    if (t == EntityType::ControlValve) cvId = id;
                    else if (t == EntityType::Outlet) outId = id;
                }
                if (cvId != kInvalidEntityId && outId != kInvalidEntityId) {
                    // Check valve-under-head constraints:
                    // CV connected to at most 1 mainline pipe and directly to the single
                    // Outlet (or unconnected pair) with no downstream zone pipes.
                    bool directlyLinked = false;
                    for (std::size_t edgeIdx : graph.adj[cvId]) {
                        if (HydraulicGraph::otherEndpoint(graph.edges[edgeIdx], cvId) == outId) {
                            directlyLinked = true;
                            break;
                        }
                    }
                    const std::size_t cvDeg = graph.adj[cvId].size();
                    const std::size_t outDeg = graph.adj[outId].size();
                    if (directlyLinked && cvDeg <= 2 && outDeg == 1) {
                        isValveUnderHead = true;
                    } else if (!directlyLinked && cvDeg <= 1 && outDeg == 0) {
                        isValveUnderHead = true;
                    }
                }
            }
            if (!isValveUnderHead) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-003",
                              "Coincident point hydraulic items at " +
                                  (pos ? formatPoint(*pos) : std::string("(?, ?)")) + ".",
                              grp.front(), pos);
            }
        }

        // 7. Mainline / zone / valve / outlet connectivity rules
        const std::size_t numComps = graph.compHasWaterSupply.size();
        for (std::size_t cid = 0; cid < numComps; ++cid) {
            if (graph.compHasWaterSupply[cid]) {
                // Mainline component limits
                if (graph.compPipeCount[cid] > kMaxPipesPerMainline) {
                    addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                                  "REQ-LIM-001",
                                  "Mainline pipe count exceeds maximum of 200.");
                }
                if (graph.compNodeCount[cid] > kMaxJunctionsPerMainline ||
                    graph.compJunctionCount[cid] > kMaxJunctionsPerMainline) {
                    addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                                  "REQ-LIM-001",
                                  "Mainline junction count exceeds maximum of 400.");
                }
                // Direct outlet-to-supply check (REQ-VAL-002 / AT-03c)
                if (graph.compOutletCount[cid] > 0) {
                    for (EntityId outId : graph.outlets) {
                        auto it = graph.compId.find(outId);
                        if (it != graph.compId.end() &&
                            static_cast<std::size_t>(it->second) == cid) {
                            const auto pos = getEntityPosition(*project.findEntity(outId));
                            addDiagnostic(
                                diags, DiagnosticSeverity::Error,
                                ErrorCode::TopologicalViolation, "REQ-VAL-002",
                                "Outlet connects directly to water supply without an intervening control valve (AT-03c) at " +
                                    (pos ? formatPoint(*pos) : std::string("(?, ?)")) + ".",
                                outId, pos);
                        }
                    }
                }
            } else if (graph.compValves[cid].size() > 1) {
                // More than one control valve connected to the same zone (REQ-LIM-001)
                const EntityId firstValve = *graph.compValves[cid].begin();
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "More than one control valve connected to a single zone.",
                              firstValve,
                              getEntityPosition(*project.findEntity(firstValve)));
            }
        }

        // Unconnected outlets (AT-03a: Warning so user can cancel or continue)
        for (EntityId outId : graph.outlets) {
            auto it = graph.compId.find(outId);
            if (it == graph.compId.end()) {
                continue;
            }
            const std::size_t cid = static_cast<std::size_t>(it->second);
            if (!graph.compHasWaterSupply[cid] && graph.compValves[cid].empty()) {
                const auto pos = getEntityPosition(*project.findEntity(outId));
                addDiagnostic(
                    diags, DiagnosticSeverity::Warning, ErrorCode::TopologicalViolation,
                    "AT-03a",
                    "Unconnected outlet at " +
                        (pos ? formatPoint(*pos) : std::string("(?, ?)")) + ".",
                    outId, pos);
            }
        }

        // Control valve connectivity to water supply (AT-03b), zone limits & non-empty zones (REQ-VAL-006)
        for (EntityId cvId : graph.controlValves) {
            bool connectedToSupply = false;
            std::size_t zoneOutlets = 0;
            std::size_t zoneTapes = 0;
            std::size_t zonePipes = 0;
            std::size_t zoneNodes = 0;
            std::set<int> zoneComps;

            for (std::size_t edgeIdx : graph.adj[cvId]) {
                const EntityId nxt = HydraulicGraph::otherEndpoint(graph.edges[edgeIdx], cvId);
                if (graph.nodeTypes[nxt] == EntityType::ControlValve) {
                    continue;
                }
                const int nxtCid = graph.compId[nxt];
                if (graph.compHasWaterSupply[static_cast<std::size_t>(nxtCid)]) {
                    connectedToSupply = true;
                } else {
                    zoneComps.insert(nxtCid);
                }
            }

            for (int zcid : zoneComps) {
                const std::size_t idx = static_cast<std::size_t>(zcid);
                zoneOutlets += graph.compOutletCount[idx];
                zonePipes += graph.compPipeCount[idx];
                zoneNodes += graph.compNodeCount[idx];
            }

            for (const auto& [entId, ent] : project.entities) {
                const auto* tape = std::get_if<TapeEntity>(&ent);
                if (tape == nullptr) {
                    continue;
                }
                auto compIt = graph.compId.find(tape->startNodeId);
                if (compIt != graph.compId.end() && zoneComps.contains(compIt->second)) {
                    ++zoneTapes;
                }
            }

            const auto pos = getEntityPosition(*project.findEntity(cvId));
            if (!connectedToSupply) {
                addDiagnostic(
                    diags, DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                    "AT-03b",
                    "Control valve is not connected to the water supply at " +
                        (pos ? formatPoint(*pos) : std::string("(?, ?)")) + ".",
                    cvId, pos);
            } else if (zoneOutlets == 0 && zoneTapes == 0) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-006",
                              "No outlets entered for control valve zone at " +
                                  (pos ? formatPoint(*pos) : std::string("(?, ?)")) + ".",
                              cvId, pos);
            }

            if (zonePipes > kMaxPipesPerZone) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Zone pipe count exceeds maximum of 200.",
                              cvId, pos);
            }
            if (zoneNodes > kMaxJunctionsPerZone) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Zone junction count exceeds maximum of 400.",
                              cvId, pos);
            }
        }

        // 8. Loop detection for Pumps and PRVs (REQ-VAL-005 & REQ-LIM-001)
        std::unordered_set<EntityId> nodesInLoops;
        bool hasAnyLoop = false;
        graph.findNodesInLoops(nodesInLoops, hasAnyLoop);

        if (hasAnyLoop && graph.pumps.size() > kMaxPumpsInLoopedNetwork) {
            addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                          "REQ-LIM-001",
                          "More than 5 pumps are not allowed in a network containing loops.");
        }

        for (EntityId pumpId : graph.pumps) {
            if (nodesInLoops.contains(pumpId)) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-005",
                              "Pump must not sit inside a closed pipe loop.",
                              pumpId, getEntityPosition(*project.findEntity(pumpId)));
            }
        }

        for (EntityId miscId : graph.miscHydraulics) {
            const auto* misc =
                std::get_if<MiscHydraulicEntity>(project.findEntity(miscId));
            if (misc == nullptr) {
                continue;
            }
            const auto* item = findOtherHydraulic(project.catalog, misc->catalogItemId);
            if (item != nullptr && item->fittingType == "PRV" &&
                nodesInLoops.contains(miscId)) {
                addDiagnostic(diags, DiagnosticSeverity::Error,
                              ErrorCode::TopologicalViolation, "REQ-VAL-005",
                              "PRV must not sit inside a closed pipe loop.",
                              miscId, misc->position);
            }
        }

        return report;
    }

    Status canDeleteEntity(const Project& project, EntityId entityId) const override {
        const auto* ent = project.findEntity(entityId);
        if (ent == nullptr) {
            return Status::failure(ErrorCode::NotFound,
                                   "Entity ID " + std::to_string(entityId) + " not found.");
        }

        if (const auto* cv = std::get_if<ControlValveEntity>(ent)) {
            HydraulicGraph graph;
            graph.build(project);

            bool hasMainlinePipe = false;
            bool hasZonePipe = false;
            auto adjIt = graph.adj.find(entityId);
            if (adjIt != graph.adj.end()) {
                for (std::size_t edgeIdx : adjIt->second) {
                    const PipeEdge& e = graph.edges[edgeIdx];
                    if (e.explicitRole == PipeNetworkRole::Mainline) {
                        hasMainlinePipe = true;
                    } else if (e.explicitRole == PipeNetworkRole::Zone) {
                        hasZonePipe = true;
                    }
                    const EntityId nxt = HydraulicGraph::otherEndpoint(e, entityId);
                    if (graph.nodeTypes[nxt] != EntityType::ControlValve) {
                        const int nxtCid = graph.compId[nxt];
                        if (graph.compHasWaterSupply[static_cast<std::size_t>(nxtCid)]) {
                            hasMainlinePipe = true;
                        } else {
                            hasZonePipe = true;
                        }
                    }
                }
            }

            if (hasMainlinePipe && hasZonePipe) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::TopologicalViolation;
                d.ruleId = "REQ-VAL-001";
                d.message =
                    "Cannot delete control valve joining a mainline pipe and a zone pipe (AT-03d). Delete one adjacent pipe first.";
                d.entityId = entityId;
                d.location = cv->position;
                return Status::failure(ErrorCode::TopologicalViolation, d.message, {d});
            }
        }

        return Status::success();
    }

    Status canDeleteLayer(const Project& project,
                          const std::string& layerName) const override {
        if (isBuiltInLayerName(layerName)) {
            Diagnostic d{DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                         "REQ-DOM-004",
                         "Built-in layer '" + layerName + "' cannot be deleted.",
                         std::nullopt, std::nullopt};
            return Status::failure(ErrorCode::ValidationFailed, d.message, {d});
        }

        bool found = false;
        for (const auto& layer : project.layers) {
            if (layer.name == layerName) {
                found = true;
                if (layer.isBuiltIn) {
                    Diagnostic d{DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                                 "REQ-DOM-004",
                                 "Built-in layer '" + layerName + "' cannot be deleted.",
                                 std::nullopt, std::nullopt};
                    return Status::failure(ErrorCode::ValidationFailed, d.message, {d});
                }
                break;
            }
        }

        for (const auto& [_, ent] : project.entities) {
            if (getEntityBase(ent).layer == layerName) {
                Diagnostic d{DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                             "REQ-DOM-004",
                             "Cannot delete non-empty layer '" + layerName + "'.",
                             std::nullopt, std::nullopt};
                return Status::failure(ErrorCode::ValidationFailed, d.message, {d});
            }
        }

        if (!found) {
            return Status::failure(ErrorCode::NotFound,
                                   "Layer '" + layerName + "' not found.");
        }

        return Status::success();
    }

    Status canAddPipe(const Project& project,
                      EntityId startNodeId,
                      EntityId endNodeId) const override {
        if (startNodeId == kInvalidEntityId || endNodeId == kInvalidEntityId) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Pipe endpoints must be valid entity IDs.");
        }
        if (startNodeId == endNodeId) {
            Diagnostic d{DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                         "REQ-VAL-003", "Self-loop pipe is not allowed.",
                         startNodeId, std::nullopt};
            return Status::failure(ErrorCode::TopologicalViolation, d.message, {d});
        }

        const auto* startEnt = project.findEntity(startNodeId);
        const auto* endEnt = project.findEntity(endNodeId);
        if (startEnt == nullptr || endEnt == nullptr) {
            return Status::failure(ErrorCode::NotFound,
                                   "One or both pipe endpoint nodes do not exist.");
        }

        const EntityType startType = getEntityType(*startEnt);
        const EntityType endType = getEntityType(*endEnt);
        if (!isHydraulicNodeType(startType) || !isHydraulicNodeType(endType)) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Pipe endpoints must be hydraulic node entities.");
        }

        std::size_t startDeg = 0;
        std::size_t endDeg = 0;
        const auto newKey = undirectedEdgeKey(startNodeId, endNodeId);

        for (const auto& [_, ent] : project.entities) {
            const auto* pipe = std::get_if<PipeEntity>(&ent);
            if (pipe == nullptr) {
                continue;
            }
            if (undirectedEdgeKey(pipe->startNodeId, pipe->endNodeId) == newKey) {
                Diagnostic d{DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                             "REQ-VAL-003",
                             "Duplicate parallel pipe already exists between these nodes.",
                             std::nullopt, std::nullopt};
                return Status::failure(ErrorCode::TopologicalViolation, d.message, {d});
            }
            if (pipe->startNodeId == startNodeId || pipe->endNodeId == startNodeId) {
                ++startDeg;
            }
            if (pipe->startNodeId == endNodeId || pipe->endNodeId == endNodeId) {
                ++endDeg;
            }
        }

        const std::size_t startMax = maxAllowedDegree(project, startNodeId, startType);
        if (startDeg + 1 > startMax) {
            const ErrorCode code =
                (startType == EntityType::Pump || startType == EntityType::MiscHydraulic)
                    ? ErrorCode::TopologicalViolation
                    : ErrorCode::LimitExceeded;
            const std::string rule =
                (startType == EntityType::Pump || startType == EntityType::MiscHydraulic)
                    ? "REQ-VAL-004"
                    : "REQ-LIM-001";
            Diagnostic d{DiagnosticSeverity::Error, code, rule,
                         "Start node exceeds maximum allowed pipe connections (" +
                             std::to_string(startMax) + ").",
                         startNodeId, getEntityPosition(*startEnt)};
            return Status::failure(code, d.message, {d});
        }

        const std::size_t endMax = maxAllowedDegree(project, endNodeId, endType);
        if (endDeg + 1 > endMax) {
            const ErrorCode code =
                (endType == EntityType::Pump || endType == EntityType::MiscHydraulic)
                    ? ErrorCode::TopologicalViolation
                    : ErrorCode::LimitExceeded;
            const std::string rule =
                (endType == EntityType::Pump || endType == EntityType::MiscHydraulic)
                    ? "REQ-VAL-004"
                    : "REQ-LIM-001";
            Diagnostic d{DiagnosticSeverity::Error, code, rule,
                         "End node exceeds maximum allowed pipe connections (" +
                             std::to_string(endMax) + ").",
                         endNodeId, getEntityPosition(*endEnt)};
            return Status::failure(code, d.message, {d});
        }

        return Status::success();
    }

private:
    static void validateIrrigationAreas(const Project& project,
                                        std::vector<Diagnostic>& diags) {
        std::size_t areaCount = 0;
        for (const auto& [id, ent] : project.entities) {
            const auto* area = std::get_if<IrrigationAreaEntity>(&ent);
            if (area == nullptr) {
                continue;
            }
            ++areaCount;
            if (areaCount == kMaxIrrigationAreas + 1) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Maximum number of irrigation areas (50) exceeded.", id);
            }

            if (area->vertices.size() < kMinAreaVertices) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-007",
                              "Irrigation area '" + area->name +
                                  "' must have at least 3 vertices.",
                              id);
                continue;
            }
            if (area->vertices.size() > kMaxAreaVertices) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                              "REQ-LIM-001",
                              "Irrigation area '" + area->name +
                                  "' exceeds maximum of 91 vertices.",
                              id);
                continue;
            }
            if (polygonIsSelfIntersecting(area->vertices)) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-007",
                              "Irrigation area '" + area->name +
                                  "' polygon is self-intersecting.",
                              id);
            } else if (polygonAbsArea(area->vertices) < kAreaTolerance) {
                addDiagnostic(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                              "REQ-VAL-007",
                              "Irrigation area '" + area->name +
                                  "' polygon has zero area.",
                              id);
            }
        }
    }
};

}  // namespace

std::unique_ptr<IProjectValidator> createProjectValidator() {
    return std::make_unique<ProjectValidator>();
}

}  // namespace irrigation::core
