// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/hydraulic_engine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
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

#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "elevation_resolver.hpp"

namespace irrigation::core {

namespace {

constexpr std::size_t kMaxControlValves = 36;
constexpr std::size_t kMaxPipesPerMainline = 200;
constexpr std::size_t kMaxPipesPerZone = 200;
constexpr std::size_t kMaxJunctionsPerMainline = 400;
constexpr std::size_t kMaxJunctionsPerZone = 400;
constexpr std::size_t kMaxPumpsInLoopedNetwork = 5;
constexpr std::size_t kMaxEnabledPipesPerUsage = 40;

constexpr double kZeroFlowTolM3s = 1e-12;
constexpr double kCollinearTolDeg = 1e-2;
constexpr double kPi = 3.14159265358979323846;
constexpr double kLimitsMatchTol = 1e-4;
constexpr double kPressureCheckTol = 1e-6;
constexpr double kLhToM3s = 1.0 / 3600000.0;
constexpr double kM3sToLs = 1000.0;
constexpr double kM3sToM3h = 3600.0;
constexpr double kLhToM3h = 1.0 / 1000.0;
constexpr double kLhToLs = 1.0 / 3600.0;

void addDiag(std::vector<Diagnostic>& out,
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

std::string formatCoord(const Point2D& p) {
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

bool usageContains(const std::string& usageCode, char targetUpper) {
    const char upperTarget =
        static_cast<char>(std::toupper(static_cast<unsigned char>(targetUpper)));
    for (unsigned char ch : usageCode) {
        if (static_cast<char>(std::toupper(ch)) == upperTarget) {
            return true;
        }
    }
    return false;
}

bool isHydraulicNodeType(EntityType t) {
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

Point2D getHydraulicNodePos(const EntityVariant& ent) {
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
        ent);
}

RunTimeDuration addDurations(const RunTimeDuration& a, const RunTimeDuration& b) {
    int totalMinutes = (a.hours * 60 + a.minutes) + (b.hours * 60 + b.minutes);
    if (totalMinutes < 0) {
        totalMinutes = 0;
    }
    return RunTimeDuration{totalMinutes / 60, totalMinutes % 60};
}

double computeHazenWilliamsResistance(double lengthM,
                                      double actualDiameterMm,
                                      double roughnessC) {
    if (lengthM <= 0.0 || actualDiameterMm <= 0.0 || roughnessC <= 0.0) {
        return 0.0;
    }
    const double dM = actualDiameterMm * 1e-3;
    return 10.674 * lengthM * std::pow(roughnessC, -1.852) *
           std::pow(dM, -4.8704);
}

double signedHazenWilliamsLoss(double flowM3s, double resistance) {
    if (flowM3s == 0.0 || resistance <= 0.0) {
        return 0.0;
    }
    const double absQ = std::abs(flowM3s);
    const double mag = resistance * std::pow(absQ, 1.852);
    return flowM3s > 0.0 ? mag : -mag;
}

double hazenWilliamsDeriv(double flowM3s, double resistance) {
    if (resistance <= 0.0) {
        return 1e-9;
    }
    const double absQ = std::max(std::abs(flowM3s), 1e-12);
    return std::max(1.852 * resistance * std::pow(absQ, 0.852), 1e-9);
}

// Solves A * x = b for dense square matrix A (row-major) via Gaussian
// elimination with partial pivoting. Returns false if singular.
bool solveLinearSystem(std::vector<double> a,
                       std::vector<double> b,
                       std::vector<double>& x) {
    const std::size_t n = b.size();
    x.assign(n, 0.0);
    if (n == 0) {
        return true;
    }
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(a[col * n + col]);
        for (std::size_t r = col + 1; r < n; ++r) {
            const double val = std::abs(a[r * n + col]);
            if (val > maxAbs) {
                maxAbs = val;
                pivotRow = r;
            }
        }
        if (maxAbs < 1e-18 || !std::isfinite(maxAbs)) {
            return false;
        }
        if (pivotRow != col) {
            for (std::size_t c = col; c < n; ++c) {
                std::swap(a[col * n + c], a[pivotRow * n + c]);
            }
            std::swap(b[col], b[pivotRow]);
        }
        const double diag = a[col * n + col];
        for (std::size_t r = col + 1; r < n; ++r) {
            const double factor = a[r * n + col] / diag;
            a[r * n + col] = 0.0;
            for (std::size_t c = col + 1; c < n; ++c) {
                a[r * n + c] -= factor * a[col * n + c];
            }
            b[r] -= factor * b[col];
        }
    }
    for (std::size_t i = n; i-- > 0;) {
        double sum = b[i];
        for (std::size_t c = i + 1; c < n; ++c) {
            sum -= a[i * n + c] * x[c];
        }
        const double diag = a[i * n + i];
        if (std::abs(diag) < 1e-18) {
            return false;
        }
        x[i] = sum / diag;
    }
    return true;
}

struct CatalogLookup {
    std::unordered_map<CatalogItemId, const PipeCatalogItem*> pipes;
    std::unordered_map<CatalogItemId, const ValveCatalogItem*> valves;
    std::unordered_map<CatalogItemId, const OtherHydraulicCatalogItem*> otherHyd;
    std::unordered_map<CatalogItemId, const PumpCatalogItem*> pumps;
    std::unordered_map<CatalogItemId, const OutletCatalogItem*> outlets;
    std::unordered_map<CatalogItemId, const NozzleCatalogItem*> nozzles;
    std::unordered_map<CatalogItemId, const OutletConnectorCatalogItem*> risers;

    std::vector<PipeCatalogItem> poolM;
    std::vector<PipeCatalogItem> poolL;
    std::vector<PipeCatalogItem> poolZ;
};

CatalogLookup buildCatalogLookup(const CatalogSnapshot& catalog,
                                 std::vector<Diagnostic>& diags) {
    CatalogLookup lk;
    for (const auto& p : catalog.pipes) {
        lk.pipes[p.base.id] = &p;
    }
    for (const auto& v : catalog.valves) {
        lk.valves[v.base.id] = &v;
    }
    for (const auto& o : catalog.otherHydraulics) {
        lk.otherHyd[o.base.id] = &o;
    }
    for (const auto& p : catalog.pumps) {
        lk.pumps[p.base.id] = &p;
    }
    for (const auto& o : catalog.outlets) {
        lk.outlets[o.base.id] = &o;
    }
    for (const auto& n : catalog.nozzles) {
        lk.nozzles[n.base.id] = &n;
    }
    for (const auto& r : catalog.outletConnectors) {
        lk.risers[r.base.id] = &r;
    }

    auto collectPool = [&](char code, const char* label,
                           std::vector<PipeCatalogItem>& out) {
        // Unusable items (no bore / roughness) must not consume one of the 40 slots.
        std::vector<PipeCatalogItem> all;
        for (const auto& p : catalog.pipes) {
            if (usageContains(p.base.usageCode, code) &&
                std::isfinite(p.actualDiameterMm) && p.actualDiameterMm > 0.0 &&
                std::isfinite(p.roughnessC) && p.roughnessC > 0.0) {
                all.push_back(p);
            }
        }
        // METHODS_AND_ALGORITHMS.md §4.1 #2 default catalog sort order:
        // [Order], [Pipe Type], [Nominal Diameter], [Allowable Pressure],
        // [Description] (stable id as the final deterministic tie-break).
        std::stable_sort(all.begin(), all.end(),
                         [](const PipeCatalogItem& a, const PipeCatalogItem& b) {
                             if (a.base.sortOrder != b.base.sortOrder) {
                                 return a.base.sortOrder < b.base.sortOrder;
                             }
                             if (a.pipeType != b.pipeType) {
                                 return a.pipeType < b.pipeType;
                             }
                             if (a.nominalDiameterMm != b.nominalDiameterMm) {
                                 return a.nominalDiameterMm < b.nominalDiameterMm;
                             }
                             if (a.allowablePressureM != b.allowablePressureM) {
                                 return a.allowablePressureM < b.allowablePressureM;
                             }
                             if (a.base.description != b.base.description) {
                                 return a.base.description < b.base.description;
                             }
                             return a.base.id < b.base.id;
                         });
        if (all.size() > kMaxEnabledPipesPerUsage) {
            addDiag(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                    "REQ-LIM-PIPE-POOL",
                    std::string("Usage group '") + label +
                        "' has more than 40 enabled pipes; using first 40 sorted items.");
            all.resize(kMaxEnabledPipesPerUsage);
        }
        out = std::move(all);
    };

    collectPool('M', "M", lk.poolM);
    collectPool('L', "L", lk.poolL);
    collectPool('Z', "Z", lk.poolZ);
    return lk;
}

const std::vector<PipeCatalogItem>& poolForUsage(const CatalogLookup& lk, char code) {
    if (code == 'M') {
        return lk.poolM;
    }
    if (code == 'L') {
        return lk.poolL;
    }
    return lk.poolZ;
}

struct NodeInfo {
    EntityId id = kInvalidEntityId;
    EntityType type = EntityType::HydraulicJunction;
    Point2D pos;
    double elevationM = 0.0;
    bool permanent = true;
};

struct RawAdjEdge {
    EntityId pipeId = kInvalidEntityId;
    EntityId neighborId = kInvalidEntityId;
};

struct SegmentRef {
    EntityId pipeId = kInvalidEntityId;
    EntityId nodeStart = kInvalidEntityId;  // in WorkingEdge A->B direction
    EntityId nodeEnd = kInvalidEntityId;
    bool forwardRelativeToEntity = true;  // true if entity.startNodeId == nodeStart
    double length2dM = 0.0;
    double length3dM = 0.0;
};

struct WorkingEdge {
    EntityId nodeA = kInvalidEntityId;
    EntityId nodeB = kInvalidEntityId;
    std::vector<SegmentRef> segments;
    CatalogItemId catalogPipeId;
    bool computerSized = true;
    double totalLength2dM = 0.0;
    double totalLength3dM = 0.0;

    // Solver state
    double flowM3s = 0.0;  // positive means nodeA -> nodeB
    CatalogItemId assignedCatalogPipeId;
    double assignedDiameterMm = 0.0;
    double assignedRoughnessC = 0.0;
    double assignedAllowablePressureM = 0.0;
    bool zeroFlowSentinel = false;
    bool exceedsMaxVelocity = false;
    bool noCandidate = false;  // computer-sized but no catalog pipe for its usage
};

struct WorkingSubgraph {
    EntityId rootNodeId = kInvalidEntityId;
    std::vector<EntityId> nodes;
    std::unordered_map<EntityId, std::size_t> nodeToIdx;
    std::vector<WorkingEdge> edges;
    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> adj;  // (neighborIdx, edgeIdx)
};

struct SubgraphLoopInfo {
    bool hasLoops = false;
    std::vector<bool> nodeInLoop;  // true if node has >= 2 incident non-bridge edges
    std::vector<bool> edgeInLoop;  // true if edge is not a bridge
};

// Tarjan bridge-finding algorithm on a working or raw graph.
SubgraphLoopInfo analyzeLoops(std::size_t numNodes,
                              const std::vector<std::pair<std::size_t, std::size_t>>& edges) {
    SubgraphLoopInfo info;
    info.nodeInLoop.assign(numNodes, false);
    info.edgeInLoop.assign(edges.size(), false);
    if (numNodes == 0 || edges.empty()) {
        return info;
    }

    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> adj(numNodes);
    for (std::size_t eIdx = 0; eIdx < edges.size(); ++eIdx) {
        const auto [u, v] = edges[eIdx];
        adj[u].push_back({v, eIdx});
        adj[v].push_back({u, eIdx});
    }

    std::vector<int> tin(numNodes, -1);
    std::vector<int> low(numNodes, -1);
    int timer = 0;

    auto dfs = [&](auto& self, std::size_t u, std::size_t parentEdge) -> void {
        tin[u] = low[u] = timer++;
        for (const auto& [v, eIdx] : adj[u]) {
            if (eIdx == parentEdge) {
                continue;
            }
            if (tin[v] != -1) {
                low[u] = std::min(low[u], tin[v]);
                info.edgeInLoop[eIdx] = true;
            } else {
                self(self, v, eIdx);
                low[u] = std::min(low[u], low[v]);
                if (low[v] <= tin[u]) {
                    info.edgeInLoop[eIdx] = true;
                }
            }
        }
    };

    const std::size_t kNoEdge = std::numeric_limits<std::size_t>::max();
    for (std::size_t i = 0; i < numNodes; ++i) {
        if (tin[i] == -1) {
            dfs(dfs, i, kNoEdge);
        }
    }

    std::vector<int> nonBridgeDeg(numNodes, 0);
    for (std::size_t eIdx = 0; eIdx < edges.size(); ++eIdx) {
        if (info.edgeInLoop[eIdx]) {
            info.hasLoops = true;
            ++nonBridgeDeg[edges[eIdx].first];
            ++nonBridgeDeg[edges[eIdx].second];
        }
    }
    for (std::size_t i = 0; i < numNodes; ++i) {
        if (nonBridgeDeg[i] >= 2) {
            info.nodeInLoop[i] = true;
        }
    }
    return info;
}

double segmentDeflectionDeg(const Point2D& u, const Point2D& v, const Point2D& w) {
    const double dx1 = v.x - u.x;
    const double dy1 = v.y - u.y;
    const double dx2 = w.x - v.x;
    const double dy2 = w.y - v.y;
    const double len1 = std::hypot(dx1, dy1);
    const double len2 = std::hypot(dx2, dy2);
    if (len1 <= 1e-12 || len2 <= 1e-12) {
        return 0.0;
    }
    const double dot = std::clamp((dx1 * dx2 + dy1 * dy2) / (len1 * len2), -1.0, 1.0);
    return std::acos(dot) * 180.0 / kPi;
}

void rebuildWorkingAdjacency(WorkingSubgraph& g) {
    g.nodeToIdx.clear();
    for (std::size_t i = 0; i < g.nodes.size(); ++i) {
        g.nodeToIdx[g.nodes[i]] = i;
    }
    g.adj.assign(g.nodes.size(), {});
    for (std::size_t eIdx = 0; eIdx < g.edges.size(); ++eIdx) {
        const auto uIt = g.nodeToIdx.find(g.edges[eIdx].nodeA);
        const auto vIt = g.nodeToIdx.find(g.edges[eIdx].nodeB);
        if (uIt == g.nodeToIdx.end() || vIt == g.nodeToIdx.end()) {
            continue;
        }
        g.adj[uIt->second].push_back({vIt->second, eIdx});
        g.adj[vIt->second].push_back({uIt->second, eIdx});
    }
}

void reverseWorkingEdge(WorkingEdge& e) {
    std::swap(e.nodeA, e.nodeB);
    std::reverse(e.segments.begin(), e.segments.end());
    for (auto& seg : e.segments) {
        std::swap(seg.nodeStart, seg.nodeEnd);
        seg.forwardRelativeToEntity = !seg.forwardRelativeToEntity;
    }
}

bool hasParallelEdge(const WorkingSubgraph& g, EntityId u, EntityId v,
                     std::size_t skip1, std::size_t skip2) {
    for (std::size_t i = 0; i < g.edges.size(); ++i) {
        if (i == skip1 || i == skip2) {
            continue;
        }
        const auto& e = g.edges[i];
        if ((e.nodeA == u && e.nodeB == v) || (e.nodeA == v && e.nodeB == u)) {
            return true;
        }
    }
    return false;
}

// Removes non-permanent collinear 2-pipe HydraulicJunction nodes in the
// working graph copy only (never mutates user entities). Nodes in
// protectedNodes (e.g. tape inlets, which carry demand but are not graph
// edges) are never removed.
void stripCollinearJunctions(WorkingSubgraph& g,
                             const std::unordered_map<EntityId, NodeInfo>& nodeInfos,
                             const std::unordered_set<EntityId>& protectedNodes) {
    bool changed = true;
    while (changed) {
        changed = false;
        rebuildWorkingAdjacency(g);
        for (std::size_t i = 0; i < g.nodes.size(); ++i) {
            const EntityId vId = g.nodes[i];
            if (vId == g.rootNodeId) {
                continue;
            }
            const auto infoIt = nodeInfos.find(vId);
            if (infoIt == nodeInfos.end()) {
                continue;
            }
            const NodeInfo& info = infoIt->second;
            if (info.type != EntityType::HydraulicJunction || info.permanent ||
                protectedNodes.contains(vId)) {
                continue;
            }
            if (g.adj[i].size() != 2) {
                continue;
            }
            const std::size_t e1Idx = g.adj[i][0].second;
            const std::size_t e2Idx = g.adj[i][1].second;
            if (e1Idx == e2Idx) {
                continue;
            }
            const EntityId uId = g.nodes[g.adj[i][0].first];
            const EntityId wId = g.nodes[g.adj[i][1].first];
            if (uId == wId) {
                continue;
            }

            WorkingEdge& e1 = g.edges[e1Idx];
            WorkingEdge& e2 = g.edges[e2Idx];
            if (e1.computerSized != e2.computerSized) {
                continue;
            }
            if (!e1.computerSized && e1.catalogPipeId != e2.catalogPipeId) {
                continue;
            }
            if (hasParallelEdge(g, uId, wId, e1Idx, e2Idx)) {
                continue;
            }

            const double deflDeg = segmentDeflectionDeg(
                nodeInfos.at(uId).pos, info.pos, nodeInfos.at(wId).pos);
            if (deflDeg > kCollinearTolDeg) {
                continue;
            }

            // Orient e1 as u -> v and e2 as v -> w.
            if (e1.nodeB != vId) {
                reverseWorkingEdge(e1);
            }
            if (e2.nodeA != vId) {
                reverseWorkingEdge(e2);
            }

            WorkingEdge merged;
            merged.nodeA = uId;
            merged.nodeB = wId;
            merged.computerSized = e1.computerSized;
            merged.catalogPipeId = e1.catalogPipeId;
            merged.totalLength2dM = e1.totalLength2dM + e2.totalLength2dM;
            merged.totalLength3dM = e1.totalLength3dM + e2.totalLength3dM;
            merged.segments.reserve(e1.segments.size() + e2.segments.size());
            merged.segments.insert(merged.segments.end(),
                                   e1.segments.begin(), e1.segments.end());
            merged.segments.insert(merged.segments.end(),
                                   e2.segments.begin(), e2.segments.end());

            // Remove e1, e2 (higher index first) and node i, push merged edge.
            const std::size_t hi = std::max(e1Idx, e2Idx);
            const std::size_t lo = std::min(e1Idx, e2Idx);
            g.edges.erase(g.edges.begin() + static_cast<std::ptrdiff_t>(hi));
            g.edges.erase(g.edges.begin() + static_cast<std::ptrdiff_t>(lo));
            g.edges.push_back(std::move(merged));
            g.nodes.erase(g.nodes.begin() + static_cast<std::ptrdiff_t>(i));
            changed = true;
            break;
        }
    }
    rebuildWorkingAdjacency(g);
}

WorkingSubgraph buildWorkingSubgraph(
    EntityId rootId,
    const std::vector<EntityId>& nodeIds,
    const std::vector<EntityId>& pipeIds,
    const Project& project,
    const std::unordered_map<EntityId, NodeInfo>& nodeInfos,
    const CatalogLookup& lk,
    const std::unordered_set<EntityId>& protectedNodes) {
    WorkingSubgraph g;
    g.rootNodeId = rootId;
    g.nodes = nodeIds;
    std::sort(g.nodes.begin(), g.nodes.end());
    g.nodes.erase(std::unique(g.nodes.begin(), g.nodes.end()), g.nodes.end());

    std::vector<EntityId> sortedPipes = pipeIds;
    std::sort(sortedPipes.begin(), sortedPipes.end());
    sortedPipes.erase(std::unique(sortedPipes.begin(), sortedPipes.end()),
                      sortedPipes.end());

    for (EntityId pid : sortedPipes) {
        const auto* ent = project.findEntity(pid);
        if (ent == nullptr) {
            continue;
        }
        const auto* pipe = std::get_if<PipeEntity>(ent);
        if (pipe == nullptr) {
            continue;
        }
        const auto& infoA = nodeInfos.at(pipe->startNodeId);
        const auto& infoB = nodeInfos.at(pipe->endNodeId);
        const double len2d = std::hypot(infoB.pos.x - infoA.pos.x,
                                        infoB.pos.y - infoA.pos.y);
        const double len3d = computePipe3DLengthM(
            infoA.pos, infoA.elevationM, infoB.pos, infoB.elevationM);

        WorkingEdge e;
        e.nodeA = pipe->startNodeId;
        e.nodeB = pipe->endNodeId;
        e.catalogPipeId = pipe->catalogPipeId;
        e.computerSized = pipe->computerSized;
        e.totalLength2dM = len2d;
        e.totalLength3dM = len3d;
        e.segments.push_back(SegmentRef{
            pid, pipe->startNodeId, pipe->endNodeId, true, len2d, len3d});

        if (!pipe->computerSized) {
            const auto catIt = lk.pipes.find(pipe->catalogPipeId);
            if (catIt != lk.pipes.end()) {
                e.assignedCatalogPipeId = catIt->second->base.id;
                e.assignedDiameterMm = catIt->second->actualDiameterMm;
                e.assignedRoughnessC = catIt->second->roughnessC;
                e.assignedAllowablePressureM = catIt->second->allowablePressureM;
            }
        }
        g.edges.push_back(std::move(e));
    }

    rebuildWorkingAdjacency(g);
    stripCollinearJunctions(g, nodeInfos, protectedNodes);
    return g;
}

// Solves pipe flows on WorkingSubgraph given demands at each node (m^3/s).
// Positive flow means edge.nodeA -> edge.nodeB.
// Exact DFS accumulation for trees; damped simultaneous Newton-Raphson on
// fundamental cycle basis for arbitrary looped networks.
struct FlowSolveResult {
    bool converged = true;
    int iterations = 0;
    double maxResidualM = 0.0;
};

FlowSolveResult solveNetworkFlows(
    WorkingSubgraph& g,
    const std::unordered_map<EntityId, double>& nodeDemandM3s,
    double analysisFactor) {
    FlowSolveResult res;
    const std::size_t V = g.nodes.size();
    const std::size_t E = g.edges.size();
    for (auto& e : g.edges) {
        e.flowM3s = 0.0;
    }
    if (V == 0 || E == 0) {
        return res;
    }

    const auto rootIt = g.nodeToIdx.find(g.rootNodeId);
    if (rootIt == g.nodeToIdx.end()) {
        res.converged = false;
        return res;
    }
    const std::size_t rootIdx = rootIt->second;

    double totalDemand = 0.0;
    std::vector<double> demand(V, 0.0);
    for (std::size_t i = 0; i < V; ++i) {
        const auto dIt = nodeDemandM3s.find(g.nodes[i]);
        if (dIt != nodeDemandM3s.end()) {
            demand[i] = dIt->second;
            if (i != rootIdx) {
                totalDemand += std::abs(dIt->second);
            }
        }
    }
    if (totalDemand <= kZeroFlowTolM3s) {
        res.converged = true;
        res.iterations = 1;
        return res;
    }

    // BFS spanning tree rooted at rootIdx.
    constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();
    std::vector<bool> visited(V, false);
    std::vector<std::size_t> parent(V, kNone);
    std::vector<std::size_t> parentEdge(V, kNone);
    std::vector<int> depth(V, 0);
    std::vector<bool> isTreeEdge(E, false);
    std::vector<std::size_t> order;
    order.reserve(V);

    std::queue<std::size_t> q;
    visited[rootIdx] = true;
    q.push(rootIdx);
    while (!q.empty()) {
        const std::size_t u = q.front();
        q.pop();
        order.push_back(u);
        for (const auto& [v, eIdx] : g.adj[u]) {
            if (!visited[v]) {
                visited[v] = true;
                parent[v] = u;
                parentEdge[v] = eIdx;
                depth[v] = depth[u] + 1;
                isTreeEdge[eIdx] = true;
                q.push(v);
            }
        }
    }

    // Accumulate tree flows bottom-up.
    std::vector<double> subtreeDemand = demand;
    for (std::size_t k = order.size(); k-- > 0;) {
        const std::size_t v = order[k];
        if (v == rootIdx || parent[v] == kNone) {
            continue;
        }
        const std::size_t p = parent[v];
        const std::size_t eIdx = parentEdge[v];
        const double f = subtreeDemand[v];
        // Flow from parent p -> child v has magnitude f.
        if (g.edges[eIdx].nodeA == g.nodes[p]) {
            g.edges[eIdx].flowM3s = f;
        } else {
            g.edges[eIdx].flowM3s = -f;
        }
        subtreeDemand[p] += f;
    }

    // Identify chords (non-tree edges) belonging to the reachable component.
    std::vector<std::size_t> chords;
    for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
        if (!isTreeEdge[eIdx]) {
            const std::size_t u = g.nodeToIdx.at(g.edges[eIdx].nodeA);
            const std::size_t v = g.nodeToIdx.at(g.edges[eIdx].nodeB);
            if (visited[u] && visited[v]) {
                chords.push_back(eIdx);
            }
        }
    }

    if (chords.empty()) {
        // Pure tree: exact solution in 1 pass.
        res.converged = true;
        res.iterations = 1;
        return res;
    }

    // Build fundamental cycle basis (each cycle entry is (edgeIdx, sign)).
    struct CycleEntry {
        std::size_t edgeIdx;
        double sign;  // +1 if traversed nodeA -> nodeB
    };
    const std::size_t M = chords.size();
    std::vector<std::vector<CycleEntry>> cycles(M);

    for (std::size_t k = 0; k < M; ++k) {
        const std::size_t cIdx = chords[k];
        cycles[k].push_back({cIdx, 1.0});  // traverse chord nodeA -> nodeB

        // Walk tree path from chord.nodeB back to chord.nodeA.
        std::size_t a = g.nodeToIdx.at(g.edges[cIdx].nodeB);
        std::size_t b = g.nodeToIdx.at(g.edges[cIdx].nodeA);

        std::vector<CycleEntry> upFromA;
        std::vector<CycleEntry> upFromB;

        while (depth[a] > depth[b]) {
            const std::size_t eIdx = parentEdge[a];
            const std::size_t p = parent[a];
            // Moving a -> p
            const double s = (g.edges[eIdx].nodeA == g.nodes[a]) ? 1.0 : -1.0;
            upFromA.push_back({eIdx, s});
            a = p;
        }
        while (depth[b] > depth[a]) {
            const std::size_t eIdx = parentEdge[b];
            const std::size_t p = parent[b];
            // Moving p -> b (we reverse later)
            const double s = (g.edges[eIdx].nodeA == g.nodes[p]) ? 1.0 : -1.0;
            upFromB.push_back({eIdx, s});
            b = p;
        }
        while (a != b) {
            {
                const std::size_t eIdx = parentEdge[a];
                const std::size_t p = parent[a];
                const double s = (g.edges[eIdx].nodeA == g.nodes[a]) ? 1.0 : -1.0;
                upFromA.push_back({eIdx, s});
                a = p;
            }
            {
                const std::size_t eIdx = parentEdge[b];
                const std::size_t p = parent[b];
                const double s = (g.edges[eIdx].nodeA == g.nodes[p]) ? 1.0 : -1.0;
                upFromB.push_back({eIdx, s});
                b = p;
            }
        }
        for (const auto& ce : upFromA) {
            cycles[k].push_back(ce);
        }
        for (std::size_t i = upFromB.size(); i-- > 0;) {
            cycles[k].push_back(upFromB[i]);
        }
    }

    // Precompute Hazen-Williams resistance per edge.
    std::vector<double> R(E, 0.0);
    for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
        const auto& e = g.edges[eIdx];
        R[eIdx] = computeHazenWilliamsResistance(
            e.totalLength3dM, e.assignedDiameterMm, e.assignedRoughnessC);
    }

    auto computeResiduals = [&](const std::vector<double>& flows,
                                std::vector<double>& r) -> double {
        r.assign(M, 0.0);
        double maxAbs = 0.0;
        for (std::size_t k = 0; k < M; ++k) {
            double sum = 0.0;
            for (const auto& ce : cycles[k]) {
                sum += ce.sign * signedHazenWilliamsLoss(flows[ce.edgeIdx], R[ce.edgeIdx]);
            }
            r[k] = sum;
            maxAbs = std::max(maxAbs, std::abs(sum));
        }
        return maxAbs;
    };

    auto residualNorm2 = [](const std::vector<double>& r) -> double {
        double s = 0.0;
        for (double v : r) {
            s += v * v;
        }
        return s;
    };

    std::vector<double> flows(E, 0.0);
    for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
        flows[eIdx] = g.edges[eIdx].flowM3s;
    }

    const double effectiveTol = std::min(std::max(analysisFactor, 1e-9), 1e-7);
    const int kMaxNewtonIters = 100;
    std::vector<double> r;
    std::vector<double> rTrial;
    std::vector<double> trialFlows(E, 0.0);
    std::vector<double> J(M * M, 0.0);
    std::vector<double> rhs(M, 0.0);
    std::vector<double> delta(M, 0.0);

    bool converged = false;
    int iter = 0;
    double maxRes = computeResiduals(flows, r);

    for (; iter < kMaxNewtonIters; ++iter) {
        double maxEdgeLoss = 1.0;
        for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
            maxEdgeLoss = std::max(
                maxEdgeLoss, std::abs(signedHazenWilliamsLoss(flows[eIdx], R[eIdx])));
        }
        const double headTol = std::min(1e-6, effectiveTol * maxEdgeLoss);
        if (maxRes <= headTol) {
            converged = true;
            break;
        }

        std::vector<double> deriv(E, 1e-9);
        for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
            deriv[eIdx] = hazenWilliamsDeriv(flows[eIdx], R[eIdx]);
        }

        std::fill(J.begin(), J.end(), 0.0);
        for (std::size_t k = 0; k < M; ++k) {
            rhs[k] = -r[k];
            for (const auto& ceK : cycles[k]) {
                // Accumulate symmetric Jacobian via edge-to-cycle dot product.
                for (std::size_t j = k; j < M; ++j) {
                    for (const auto& ceJ : cycles[j]) {
                        if (ceJ.edgeIdx == ceK.edgeIdx) {
                            const double val =
                                ceK.sign * ceJ.sign * deriv[ceK.edgeIdx];
                            J[k * M + j] += val;
                            if (j != k) {
                                J[j * M + k] += val;
                            }
                        }
                    }
                }
            }
            J[k * M + k] += 1e-12;
        }

        if (!solveLinearSystem(J, rhs, delta)) {
            break;
        }

        const double curNorm = residualNorm2(r);
        double alpha = 1.0;
        bool accepted = false;
        double maxDeltaQ = 0.0;

        for (int ls = 0; ls < 30; ++ls) {
            trialFlows = flows;
            maxDeltaQ = 0.0;
            for (std::size_t k = 0; k < M; ++k) {
                const double step = alpha * delta[k];
                for (const auto& ce : cycles[k]) {
                    const double dq = ce.sign * step;
                    trialFlows[ce.edgeIdx] += dq;
                    maxDeltaQ = std::max(maxDeltaQ, std::abs(dq));
                }
            }
            const double trialMaxRes = computeResiduals(trialFlows, rTrial);
            const double trialNorm = residualNorm2(rTrial);
            if (std::isfinite(trialNorm) && trialNorm < curNorm) {
                flows.swap(trialFlows);
                r.swap(rTrial);
                maxRes = trialMaxRes;
                accepted = true;
                break;
            }
            alpha *= 0.5;
        }

        if (!accepted) {
            // Check if already essentially converged at step limit.
            if (maxRes <= std::max(1e-5, analysisFactor * maxEdgeLoss)) {
                converged = true;
            }
            break;
        }

        const double flowTol = std::min(1e-9, effectiveTol * std::max(totalDemand, 1e-6));
        if (maxRes <= headTol && maxDeltaQ <= flowTol) {
            converged = true;
            ++iter;
            break;
        }
    }

    for (std::size_t eIdx = 0; eIdx < E; ++eIdx) {
        g.edges[eIdx].flowM3s = flows[eIdx];
    }

    res.converged = converged;
    res.iterations = std::max(1, iter);
    res.maxResidualM = maxRes;
    return res;
}

const PipeCatalogItem* findSmallestEligibleCandidate(
    const std::vector<PipeCatalogItem>& pool,
    const DesignParameters& params,
    const std::vector<SupplierMultiplierEntry>& suppliers) {
    const PipeCatalogItem* best = nullptr;
    double bestDiam = std::numeric_limits<double>::infinity();
    double bestPrice = std::numeric_limits<double>::infinity();
    double bestPress = std::numeric_limits<double>::infinity();
    for (const auto& p : pool) {
        if (p.actualDiameterMm <= 0.0 || p.roughnessC <= 0.0) {
            continue;
        }
        const double price =
            computeEffectiveCatalogUnitPrice(p.base, params, suppliers);
        bool better = false;
        if (best == nullptr) {
            better = true;
        } else if (std::abs(p.actualDiameterMm - bestDiam) > 1e-6) {
            better = p.actualDiameterMm < bestDiam;
        } else if (std::abs(price - bestPrice) > 1e-9) {
            better = price < bestPrice;
        } else if (std::abs(p.allowablePressureM - bestPress) > 1e-9) {
            better = p.allowablePressureM < bestPress;
        } else {
            better = p.base.id < best->base.id;
        }
        if (better) {
            best = &p;
            bestDiam = p.actualDiameterMm;
            bestPrice = price;
            bestPress = p.allowablePressureM;
        }
    }
    return best;
}

const PipeCatalogItem* findLargestEligibleCandidate(
    const std::vector<PipeCatalogItem>& pool) {
    const PipeCatalogItem* best = nullptr;
    for (const auto& p : pool) {
        if (p.actualDiameterMm <= 0.0 || p.roughnessC <= 0.0) {
            continue;
        }
        if (best == nullptr ||
            p.actualDiameterMm > best->actualDiameterMm + 1e-6 ||
            (std::abs(p.actualDiameterMm - best->actualDiameterMm) <= 1e-6 &&
             p.base.id < best->base.id)) {
            best = &p;
        }
    }
    return best;
}

// Computes node pressures starting from startPressureM at g.rootNodeId.
// Uses solved flows on g. Handles inline pumps, misc hydraulic losses, and
// optional PRV regulation (if enablePrvRegulation is true).
struct PropagationResult {
    std::unordered_map<EntityId, double> nodePressureM;
    std::unordered_map<EntityId, bool> downstreamOfPrv;
    bool prvInsufficient = false;
};

PropagationResult propagatePressures(
    const WorkingSubgraph& g,
    double startPressureM,
    bool enablePrvRegulation,
    const Project& project,
    const std::unordered_map<EntityId, NodeInfo>& nodeInfos,
    const CatalogLookup& lk,
    std::vector<Diagnostic>& diags,
    bool emitWarnings) {
    PropagationResult out;
    if (g.nodes.empty()) {
        return out;
    }
    const auto rootIt = g.nodeToIdx.find(g.rootNodeId);
    if (rootIt == g.nodeToIdx.end()) {
        return out;
    }

    const std::size_t V = g.nodes.size();
    std::vector<bool> visited(V, false);
    std::queue<std::size_t> q;

    const std::size_t rootIdx = rootIt->second;
    visited[rootIdx] = true;
    out.nodePressureM[g.rootNodeId] = startPressureM;
    out.downstreamOfPrv[g.rootNodeId] = false;
    q.push(rootIdx);

    while (!q.empty()) {
        const std::size_t uIdx = q.front();
        q.pop();
        const EntityId uId = g.nodes[uIdx];
        const double uPress = out.nodePressureM[uId];
        const bool uAfterPrv = out.downstreamOfPrv[uId];
        const double uElev = nodeInfos.at(uId).elevationM;

        for (const auto& [vIdx, eIdx] : g.adj[uIdx]) {
            if (visited[vIdx]) {
                continue;
            }
            visited[vIdx] = true;

            const EntityId vId = g.nodes[vIdx];
            const WorkingEdge& e = g.edges[eIdx];
            const double vElev = nodeInfos.at(vId).elevationM;

            // Signed flow in direction u -> v.
            const double qUV = (e.nodeA == uId) ? e.flowM3s : -e.flowM3s;
            const double R = computeHazenWilliamsResistance(
                e.totalLength3dM, e.assignedDiameterMm, e.assignedRoughnessC);
            const double hfUV = signedHazenWilliamsLoss(qUV, R);

            double vPress = uPress - hfUV - (vElev - uElev);
            bool vAfterPrv = uAfterPrv;

            const auto* ent = project.findEntity(vId);
            if (ent != nullptr) {
                if (const auto* pumpEnt = std::get_if<PumpEntity>(ent)) {
                    const auto pIt = lk.pumps.find(pumpEnt->catalogPumpId);
                    if (pIt != lk.pumps.end()) {
                        const PumpCatalogItem& pCat = *pIt->second;
                        const double flowLs = std::abs(qUV) * kM3sToLs;
                        const double flowM3h = std::abs(qUV) * kM3sToM3h;
                        if (emitWarnings && pCat.maxFlowM3h > 0.0 &&
                            (flowM3h < pCat.minFlowM3h - 1e-6 ||
                             flowM3h > pCat.maxFlowM3h + 1e-6)) {
                            addDiag(diags, DiagnosticSeverity::Warning,
                                    ErrorCode::ValidationFailed, "REQ-PUMP-FLOW-RANGE",
                                    "Pump flow is outside catalog [min, max] range.",
                                    vId, pumpEnt->position);
                        }
                        vPress += computePumpHeadGainM(flowLs, pCat);
                    }
                } else if (const auto* miscEnt = std::get_if<MiscHydraulicEntity>(ent)) {
                    const auto mIt = lk.otherHyd.find(miscEnt->catalogItemId);
                    if (mIt != lk.otherHyd.end()) {
                        const OtherHydraulicCatalogItem& mCat = *mIt->second;
                        const double flowM3h = std::abs(qUV) * kM3sToM3h;
                        if (mCat.fittingType == "PRV") {
                            vAfterPrv = true;
                            if (enablePrvRegulation) {
                                const double setP =
                                    miscEnt->targetDownstreamPressureM.value_or(0.0);
                                const PrvEvaluation prv =
                                    evaluateInlinePrv(vPress, setP, flowM3h, mCat);
                                vPress = prv.downstreamHeadM;
                                if (prv.warning) {
                                    out.prvInsufficient = true;
                                    if (emitWarnings) {
                                        addDiag(diags, DiagnosticSeverity::Warning,
                                                ErrorCode::ValidationFailed, "DES-602",
                                                prv.warningMessage, vId, miscEnt->position);
                                    }
                                }
                            }
                        } else {
                            vPress -= computeValveHeadlossM(
                                flowM3h, mCat.headlossConstant,
                                mCat.headlossIndex, mCat.headlossIntercept);
                        }
                    }
                }
            }

            out.nodePressureM[vId] = vPress;
            out.downstreamOfPrv[vId] = vAfterPrv;
            q.push(vIdx);
        }
    }
    return out;
}

class HydraulicDesignEngine final : public IHydraulicDesignEngine {
public:
    Result<HydraulicDesignReport> runDesign(
        Project& project,
        const DesignRunOptions& options) const override {
        HydraulicDesignReport report;
        std::vector<Diagnostic>& diags = report.diagnostics;

        // Validate design solver parameters before inspecting entities (DEC-07).
        if (project.designParameters.maxVelocityIterations <= 0) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::InvalidArgument,
                    "DEC-07", "maxVelocityIterations must be greater than zero.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::InvalidArgument,
                "maxVelocityIterations must be greater than zero.", diags);
        }
        if (project.designParameters.maxZonePipeVelocityMs <= 0.0) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::InvalidArgument,
                    "DEC-07", "maxZonePipeVelocityMs must be greater than zero.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::InvalidArgument,
                "maxZonePipeVelocityMs must be greater than zero.", diags);
        }
        if (project.designParameters.maxMainlinePipeVelocityMs <= 0.0) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::InvalidArgument,
                    "DEC-07", "maxMainlinePipeVelocityMs must be greater than zero.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::InvalidArgument,
                "maxMainlinePipeVelocityMs must be greater than zero.", diags);
        }
        if (project.designParameters.mainlineAnalysisFactor <= 0.0) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::InvalidArgument,
                    "DEC-07", "mainlineAnalysisFactor must be greater than zero.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::InvalidArgument,
                "mainlineAnalysisFactor must be greater than zero.", diags);
        }

        // Build catalog lookup & check pipe pool caps.
        const CatalogLookup lk = buildCatalogLookup(project.catalog, diags);

        // Gather hydraulic nodes and pipes.
        std::unordered_map<EntityId, NodeInfo> nodeInfos;
        std::vector<EntityId> waterSupplyIds;
        std::vector<EntityId> controlValveIds;
        std::vector<EntityId> outletIds;
        std::vector<EntityId> pumpIds;
        std::vector<EntityId> pipeIds;
        std::unordered_map<EntityId, std::vector<RawAdjEdge>> rawAdj;

        bool hasTerrainEntities = false;
        // Tape inlet nodes carry demand without being pipe-graph edges, so they
        // must survive collinear-junction stripping.
        std::unordered_set<EntityId> tapeInletNodes;
        for (const auto& [uid, ent] : project.entities) {
            const EntityType type = getEntityType(ent);
            if (type == EntityType::Contour || type == EntityType::SpotHeight) {
                hasTerrainEntities = true;
            }
            if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
                tapeInletNodes.insert(tape->startNodeId);
            }
            if (isHydraulicNodeType(type)) {
                NodeInfo info;
                info.id = uid;
                info.type = type;
                info.pos = getHydraulicNodePos(ent);
                // Filled from the shared NodeElevationResolver below (D-R2-1).
                info.elevationM = 0.0;
                if (const auto* j = std::get_if<HydraulicJunctionEntity>(&ent)) {
                    info.permanent = j->permanent;
                } else {
                    info.permanent = true;
                }
                nodeInfos[uid] = info;
                if (type == EntityType::WaterSupply) {
                    waterSupplyIds.push_back(uid);
                } else if (type == EntityType::ControlValve) {
                    controlValveIds.push_back(uid);
                } else if (type == EntityType::Outlet) {
                    outletIds.push_back(uid);
                } else if (type == EntityType::Pump) {
                    pumpIds.push_back(uid);
                }
            } else if (type == EntityType::Pipe) {
                pipeIds.push_back(uid);
            }
        }

        std::sort(waterSupplyIds.begin(), waterSupplyIds.end());
        std::sort(controlValveIds.begin(), controlValveIds.end());
        std::sort(outletIds.begin(), outletIds.end());
        std::sort(pumpIds.begin(), pumpIds.end());
        std::sort(pipeIds.begin(), pipeIds.end());

        report.isFlatProject = !hasTerrainEntities;
        // D-R2-1 / DEC-08: one elevation source per run, shared with BOM, reports,
        // fitting selection and labeling. User-set junction elevations are always
        // respected; every other node is terrain-sampled (terrain run) or 0 (flat).
        const NodeElevationResolver elevations(project, options.interpolateElevations);
        const bool useTerrainElevations = elevations.usesTerrain();

        // Water supply count check.
        if (waterSupplyIds.empty()) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                    "REQ-LIM-001", "Project must contain exactly one Water Supply.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::ValidationFailed,
                "Project must contain exactly one Water Supply.", diags);
        }
        if (waterSupplyIds.size() > 1) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                    "REQ-LIM-001", "Only one Water Supply is allowed per project.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::LimitExceeded,
                "Only one Water Supply is allowed per project.", diags);
        }
        const EntityId wsId = waterSupplyIds.front();
        const auto& wsEntity = std::get<WaterSupplyEntity>(*project.findEntity(wsId));

        // Control valve count limit.
        if (controlValveIds.size() > kMaxControlValves) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                    "REQ-LIM-001", "Maximum number of zones (36) exceeded.");
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::LimitExceeded,
                "Maximum number of zones (36) exceeded.", diags);
        }

        // Build adjacency list and validate pipe endpoints & fixed-size catalog pipes.
        bool hardValidationError = false;
        for (EntityId pid : pipeIds) {
            const auto& pipe = std::get<PipeEntity>(*project.findEntity(pid));
            if (nodeInfos.find(pipe.startNodeId) == nodeInfos.end() ||
                nodeInfos.find(pipe.endNodeId) == nodeInfos.end() ||
                pipe.startNodeId == pipe.endNodeId) {
                addDiag(diags, DiagnosticSeverity::Error,
                        ErrorCode::TopologicalViolation, "REQ-VAL-PIPE-ENDPOINTS",
                        "Pipe has missing or invalid hydraulic endpoints.", pid);
                hardValidationError = true;
                continue;
            }
            if (!pipe.computerSized) {
                const auto pIt = lk.pipes.find(pipe.catalogPipeId);
                if (pIt == lk.pipes.end() ||
                    pIt->second->actualDiameterMm <= 0.0 ||
                    pIt->second->roughnessC <= 0.0) {
                    addDiag(diags, DiagnosticSeverity::Error,
                            ErrorCode::ValidationFailed, "REQ-VAL-PIPE-CATALOG",
                            "Fixed-size pipe references missing or invalid catalog "
                            "pipe (actualDiameterMm and roughnessC must be > 0).",
                            pid);
                    hardValidationError = true;
                }
            }
            rawAdj[pipe.startNodeId].push_back({pid, pipe.endNodeId});
            rawAdj[pipe.endNodeId].push_back({pid, pipe.startNodeId});
        }

        // Check Water Supply degree <= 1.
        if (rawAdj[wsId].size() > 1) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                    "REQ-LIM-001",
                    "Water Supply must terminate a single branch (max 1 pipe).",
                    wsId, wsEntity.position);
            hardValidationError = true;
        }

        // Check unique non-empty zone names across Control Valves.
        std::unordered_set<std::string> seenZoneNames;
        for (EntityId cvId : controlValveIds) {
            const auto& cv = std::get<ControlValveEntity>(*project.findEntity(cvId));
            if (cv.zoneName.empty()) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::ValidationFailed,
                        "REQ-VAL-ZONE-NAME",
                        "Control Valve must have a non-empty zone name.",
                        cvId, cv.position);
                hardValidationError = true;
            } else if (!seenZoneNames.insert(cv.zoneName).second) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::DuplicateId,
                        "REQ-VAL-ZONE-NAME",
                        "Duplicate zone name '" + cv.zoneName + "'.",
                        cvId, cv.position);
                hardValidationError = true;
            }
        }

        // Mainline BFS from Water Supply stopping at Control Valves.
        std::unordered_set<EntityId> mainlineNodes;
        std::unordered_set<EntityId> reachedValves;
        std::unordered_set<EntityId> directOutlets;
        {
            std::queue<EntityId> q;
            mainlineNodes.insert(wsId);
            q.push(wsId);
            while (!q.empty()) {
                const EntityId u = q.front();
                q.pop();
                const auto aIt = rawAdj.find(u);
                if (aIt == rawAdj.end()) {
                    continue;
                }
                for (const auto& edge : aIt->second) {
                    const EntityId v = edge.neighborId;
                    const EntityType vt = nodeInfos.at(v).type;
                    if (vt == EntityType::ControlValve) {
                        reachedValves.insert(v);
                        continue;  // stop at Control Valve boundary
                    }
                    if (vt == EntityType::Outlet) {
                        directOutlets.insert(v);
                    }
                    if (mainlineNodes.insert(v).second) {
                        q.push(v);
                    }
                }
            }
        }

        // AT-03c: Direct Outlet-to-Water-Supply path without intervening Control Valve.
        for (EntityId oid : directOutlets) {
            const auto& info = nodeInfos.at(oid);
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::TopologicalViolation,
                    "AT-03c",
                    "Outlet connects directly to Water Supply without an intervening "
                    "Control Valve at " + formatCoord(info.pos) + ".",
                    oid, info.pos);
            hardValidationError = true;
        }

        // AT-03b: Unconnected Control Valves.
        for (EntityId cvId : controlValveIds) {
            if (reachedValves.find(cvId) == reachedValves.end()) {
                const auto& info = nodeInfos.at(cvId);
                addDiag(diags, DiagnosticSeverity::Error,
                        ErrorCode::TopologicalViolation, "AT-03b",
                        "Control Valve is not connected to Water Supply at " +
                            formatCoord(info.pos) + ".",
                        cvId, info.pos);
                hardValidationError = true;
            }
        }

        if (hardValidationError) {
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::TopologicalViolation,
                "Hydraulic design aborted due to validation/topology errors.", diags);
        }

        // Classify mainline pipes.
        std::vector<EntityId> mainlinePipeIds;
        for (EntityId pid : pipeIds) {
            const auto& pipe = std::get<PipeEntity>(*project.findEntity(pid));
            const bool aMain = mainlineNodes.count(pipe.startNodeId) > 0;
            const bool bMain = mainlineNodes.count(pipe.endNodeId) > 0;
            const bool aCv = nodeInfos.at(pipe.startNodeId).type == EntityType::ControlValve;
            const bool bCv = nodeInfos.at(pipe.endNodeId).type == EntityType::ControlValve;
            if ((aMain && bMain) || (aMain && bCv) || (bMain && aCv)) {
                mainlinePipeIds.push_back(pid);
            }
        }

        // Partition zone subgraphs downstream of each Control Valve.
        struct ZoneTopology {
            EntityId cvId = kInvalidEntityId;
            std::vector<EntityId> nodes;      // includes cvId
            std::vector<EntityId> pipeIds;
            std::vector<EntityId> outletIds;
        };
        std::vector<ZoneTopology> zoneTopologies;
        std::unordered_set<EntityId> allConnectedOutlets;

        std::vector<EntityId> sortedCvs = controlValveIds;
        std::sort(sortedCvs.begin(), sortedCvs.end(), [&](EntityId a, EntityId b) {
            const auto& cva = std::get<ControlValveEntity>(*project.findEntity(a));
            const auto& cvb = std::get<ControlValveEntity>(*project.findEntity(b));
            if (cva.zoneName != cvb.zoneName) {
                return cva.zoneName < cvb.zoneName;
            }
            return a < b;
        });

        std::unordered_set<EntityId> mainlinePipeSet(mainlinePipeIds.begin(),
                                                     mainlinePipeIds.end());

        for (EntityId cvId : sortedCvs) {
            ZoneTopology zt;
            zt.cvId = cvId;
            std::unordered_set<EntityId> visited;
            std::unordered_set<EntityId> zonePipeSet;
            std::queue<EntityId> q;
            visited.insert(cvId);
            q.push(cvId);

            bool multipleValvesInZone = false;
            while (!q.empty()) {
                const EntityId u = q.front();
                q.pop();
                const auto aIt = rawAdj.find(u);
                if (aIt == rawAdj.end()) {
                    continue;
                }
                for (const auto& edge : aIt->second) {
                    if (mainlinePipeSet.count(edge.pipeId) > 0) {
                        continue;
                    }
                    const EntityId v = edge.neighborId;
                    if (mainlineNodes.count(v) > 0) {
                        continue;
                    }
                    const EntityType vt = nodeInfos.at(v).type;
                    if (vt == EntityType::ControlValve && v != cvId) {
                        multipleValvesInZone = true;
                        zonePipeSet.insert(edge.pipeId);
                        continue;
                    }
                    zonePipeSet.insert(edge.pipeId);
                    if (visited.insert(v).second) {
                        if (vt == EntityType::Outlet) {
                            zt.outletIds.push_back(v);
                            allConnectedOutlets.insert(v);
                        }
                        q.push(v);
                    }
                }
            }

            if (multipleValvesInZone) {
                const auto& cv = std::get<ControlValveEntity>(*project.findEntity(cvId));
                addDiag(diags, DiagnosticSeverity::Error,
                        ErrorCode::TopologicalViolation, "REQ-LIM-001",
                        "More than one Control Valve connected to zone '" +
                            cv.zoneName + "'.",
                        cvId, cv.position);
                hardValidationError = true;
            }

            bool hasZoneTapes = false;
            for (const auto& [tid, tent] : project.entities) {
                const auto* tape = std::get_if<TapeEntity>(&tent);
                if (tape != nullptr && tape->startNodeId != cvId &&
                    visited.contains(tape->startNodeId)) {
                    hasZoneTapes = true;
                    break;
                }
            }
            if (zt.outletIds.empty() && !hasZoneTapes) {
                const auto& cv = std::get<ControlValveEntity>(*project.findEntity(cvId));
                addDiag(diags, DiagnosticSeverity::Error,
                        ErrorCode::ValidationFailed, "REQ-VAL-EMPTY-ZONE",
                        "Zone '" + cv.zoneName + "' has no connected outlets.",
                        cvId, cv.position);
                hardValidationError = true;
            }

            zt.nodes.assign(visited.begin(), visited.end());
            std::sort(zt.nodes.begin(), zt.nodes.end());
            zt.pipeIds.assign(zonePipeSet.begin(), zonePipeSet.end());
            std::sort(zt.pipeIds.begin(), zt.pipeIds.end());
            std::sort(zt.outletIds.begin(), zt.outletIds.end());

            // Check zone pipe/junction limits.
            std::size_t zoneJunctionCount = 0;
            for (EntityId nid : zt.nodes) {
                if (nodeInfos.at(nid).type == EntityType::HydraulicJunction) {
                    ++zoneJunctionCount;
                }
            }
            if (zt.pipeIds.size() > kMaxPipesPerZone) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                        "REQ-LIM-001",
                        "Zone exceeds maximum of 200 pipes.", cvId);
                hardValidationError = true;
            }
            if (zoneJunctionCount > kMaxJunctionsPerZone) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                        "REQ-LIM-001",
                        "Zone exceeds maximum of 400 junctions.", cvId);
                hardValidationError = true;
            }

            zoneTopologies.push_back(std::move(zt));
        }

        // Check mainline pipe/junction limits.
        {
            std::size_t mainJunctionCount = 0;
            for (EntityId nid : mainlineNodes) {
                if (nodeInfos.at(nid).type == EntityType::HydraulicJunction) {
                    ++mainJunctionCount;
                }
            }
            if (mainlinePipeIds.size() > kMaxPipesPerMainline) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                        "REQ-LIM-001", "Mainline exceeds maximum of 200 pipes.");
                hardValidationError = true;
            }
            if (mainJunctionCount > kMaxJunctionsPerMainline) {
                addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                        "REQ-LIM-001", "Mainline exceeds maximum of 400 junctions.");
                hardValidationError = true;
            }
        }

        // Check loop constraints (no pumps/PRVs inside loops; <= 5 pumps if any loop).
        bool anyLoopInProject = false;
        auto checkSubgraphLoops = [&](const std::vector<EntityId>& subNodes,
                                      const std::vector<EntityId>& subPipes,
                                      const char* label) {
            std::unordered_map<EntityId, std::size_t> n2i;
            for (std::size_t i = 0; i < subNodes.size(); ++i) {
                n2i[subNodes[i]] = i;
            }
            std::vector<std::pair<std::size_t, std::size_t>> edgePairs;
            edgePairs.reserve(subPipes.size());
            for (EntityId pid : subPipes) {
                const auto& pipe = std::get<PipeEntity>(*project.findEntity(pid));
                const auto aIt = n2i.find(pipe.startNodeId);
                const auto bIt = n2i.find(pipe.endNodeId);
                if (aIt != n2i.end() && bIt != n2i.end()) {
                    edgePairs.push_back({aIt->second, bIt->second});
                }
            }
            const SubgraphLoopInfo loopInfo = analyzeLoops(subNodes.size(), edgePairs);
            if (!loopInfo.hasLoops) {
                return;
            }
            anyLoopInProject = true;
            for (std::size_t i = 0; i < subNodes.size(); ++i) {
                if (!loopInfo.nodeInLoop[i]) {
                    continue;
                }
                const EntityId nid = subNodes[i];
                const auto* ent = project.findEntity(nid);
                if (ent == nullptr) {
                    continue;
                }
                if (const auto* pump = std::get_if<PumpEntity>(ent)) {
                    addDiag(diags, DiagnosticSeverity::Error,
                            ErrorCode::TopologicalViolation, "REQ-VAL-LOOP-PUMP",
                            std::string("Pump cannot be located inside a loop (") +
                                label + ").",
                            nid, pump->position);
                    hardValidationError = true;
                } else if (const auto* misc = std::get_if<MiscHydraulicEntity>(ent)) {
                    const auto mIt = lk.otherHyd.find(misc->catalogItemId);
                    if (mIt != lk.otherHyd.end() && mIt->second->fittingType == "PRV") {
                        addDiag(diags, DiagnosticSeverity::Error,
                                ErrorCode::TopologicalViolation, "REQ-VAL-LOOP-PRV",
                                std::string("PRV cannot be located inside a loop (") +
                                    label + ").",
                                nid, misc->position);
                        hardValidationError = true;
                    }
                }
            }
        };

        std::vector<EntityId> mainNodeVec(mainlineNodes.begin(), mainlineNodes.end());
        for (EntityId cvId : reachedValves) {
            mainNodeVec.push_back(cvId);
        }
        std::sort(mainNodeVec.begin(), mainNodeVec.end());
        mainNodeVec.erase(std::unique(mainNodeVec.begin(), mainNodeVec.end()),
                          mainNodeVec.end());
        checkSubgraphLoops(mainNodeVec, mainlinePipeIds, "mainline");
        for (const auto& zt : zoneTopologies) {
            checkSubgraphLoops(zt.nodes, zt.pipeIds, "zone");
        }
        if (anyLoopInProject && pumpIds.size() > kMaxPumpsInLoopedNetwork) {
            addDiag(diags, DiagnosticSeverity::Error, ErrorCode::LimitExceeded,
                    "REQ-LIM-001",
                    "Maximum of 5 pumps allowed in networks containing loops.");
            hardValidationError = true;
        }

        // DES 499: tapes must not be connected directly to control valves. This is
        // an Error, so it blocks the run like every other topology error.
        for (const auto& [tid, tent] : project.entities) {
            const auto* tape = std::get_if<TapeEntity>(&tent);
            if (tape == nullptr) {
                continue;
            }
            const auto nIt = nodeInfos.find(tape->startNodeId);
            if (nIt != nodeInfos.end() && nIt->second.type == EntityType::ControlValve) {
                addDiag(diags, DiagnosticSeverity::Error,
                        ErrorCode::TopologicalViolation, "DES-499",
                        "DES 499: Tapes must not be connected directly to control valves.",
                        tid, nIt->second.pos);
                hardValidationError = true;
            }
        }

        // Validate nozzles used by connected outlets.
        for (EntityId oid : allConnectedOutlets) {
            const auto& outEnt = std::get<OutletEntity>(*project.findEntity(oid));
            if (!outEnt.linkedNozzleId.empty()) {
                const auto nIt = lk.nozzles.find(outEnt.linkedNozzleId);
                // maxPressureM <= 0 means "no upper limit" (unspecified).
                if (nIt != lk.nozzles.end() && nIt->second->maxPressureM > 0.0 &&
                    nIt->second->minPressureM > nIt->second->maxPressureM) {
                    addDiag(diags, DiagnosticSeverity::Error,
                            ErrorCode::ValidationFailed, "REQ-VAL-NOZZLE",
                            "Nozzle catalog item has minPressureM > maxPressureM.",
                            oid, outEnt.position);
                    hardValidationError = true;
                }
            }
        }

        if (hardValidationError) {
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::TopologicalViolation,
                "Hydraulic design aborted due to validation/topology errors.", diags);
        }

        // AT-03a: Unconnected outlets check.
        for (EntityId oid : outletIds) {
            if (allConnectedOutlets.find(oid) == allConnectedOutlets.end()) {
                report.unconnectedOutletIds.push_back(oid);
                const auto& info = nodeInfos.at(oid);
                addDiag(diags, DiagnosticSeverity::Warning, ErrorCode::ValidationFailed,
                        "AT-03a",
                        "Unconnected outlet at " + formatCoord(info.pos) + ".",
                        oid, info.pos);
            }
        }
        if (!report.unconnectedOutletIds.empty() &&
            !options.continueWithUnconnectedOutlets) {
            report.abortedDueToUnconnectedOutlets = true;
            report.executed = false;
            return Result<HydraulicDesignReport>::success(std::move(report), diags);
        }

        // Shared terrain engine instance (reuses cached TIN across node & tape sampling).
        const auto terrain = createTerrainEngine();

        // Node elevations (D-R2-1, DEC-08) from the shared resolver. A junction
        // elevation that is not user-set is only a cache: refreshed here from the
        // terrain (terrain run) or reset to 0 (flat run); user-set ones are kept.
        for (auto& [nid, info] : nodeInfos) {
            const ResolvedNodeElevation& resolved = elevations.resolveDetailed(nid);
            info.elevationM = resolved.elevationM;
            if (resolved.outsideTerrainDomain) {
                addDiag(diags, DiagnosticSeverity::Warning,
                        ErrorCode::ValidationFailed, "DEC-08",
                        resolved.warningMessage.empty()
                            ? "Node elevation is outside supported terrain domain "
                              "at " + formatCoord(info.pos) + "."
                            : resolved.warningMessage,
                        nid, info.pos);
            }
            if (options.applyResultsToProject && !resolved.userSet &&
                info.type == EntityType::HydraulicJunction) {
                auto* entMut = project.findEntityMutable(nid);
                if (entMut != nullptr) {
                    auto& junction = std::get<HydraulicJunctionEntity>(*entMut);
                    junction.elevationUserSet = false;
                    if (resolved.outsideTerrainDomain) {
                        junction.elevationM.reset();  // unknown (DEC-08)
                    } else {
                        junction.elevationM = resolved.elevationM;
                    }
                }
            }
        }

        // Working pipe results & zero-flow tracking.
        std::map<EntityId, PipeDesignResult> pipeResultMap;
        std::set<EntityId> globalZeroFlowSet;
        const int maxVelocityIters = project.designParameters.maxVelocityIterations;
        const double supplyWorkingPressM =
            std::max(wsEntity.headM, wsEntity.staticHeadM);

        // Helper to sample true 3D elevation at every TapeEntity vertex (REQ-CALC-003).
        auto sampleTapeVertices3d = [&](const TapeEntity& tapeEnt,
                                        EntityId tapeId,
                                        double baseZ,
                                        bool emitWarnings) -> std::vector<Point3D> {
            std::vector<Point3D> verts3d;
            verts3d.reserve(tapeEnt.vertices.size());
            if (!useTerrainElevations) {
                for (const auto& vp : tapeEnt.vertices) {
                    verts3d.push_back(Point3D{vp.x, vp.y, baseZ});
                }
                return verts3d;
            }
            // The tape inlet sits on its start node: a user-set node elevation
            // (D-R2-1) overrides the terrain at the first vertex.
            const bool inletUserSet = elevations.resolveDetailed(tapeEnt.startNodeId).userSet;
            for (std::size_t vi = 0; vi < tapeEnt.vertices.size(); ++vi) {
                const auto& vp = tapeEnt.vertices[vi];
                if (vi == 0 && inletUserSet) {
                    verts3d.push_back(Point3D{vp.x, vp.y, baseZ});
                    continue;
                }
                const ElevationSampleResult sample = terrain->sampleElevation(project, vp);
                if (sample.elevationM.has_value()) {
                    verts3d.push_back(Point3D{vp.x, vp.y, *sample.elevationM});
                } else {
                    if (emitWarnings && sample.outsideSupportedDomain) {
                        addDiag(diags, DiagnosticSeverity::Warning,
                                ErrorCode::ValidationFailed, "REQ-CALC-003",
                                sample.warningMessage.empty()
                                    ? "Tape vertex elevation is outside supported terrain domain."
                                    : sample.warningMessage,
                                tapeId, vp);
                    }
                    verts3d.push_back(Point3D{vp.x, vp.y, baseZ});
                }
            }
            return verts3d;
        };

        // Per-zone computed state.
        struct ZoneState {
            ZoneTopology topo;
            WorkingSubgraph graph;
            ZoneDesignSummary summary;
            std::unordered_map<EntityId, double> outletNominalFlowLh;
            std::unordered_map<EntityId, double> outletNominalPressM;
            std::unordered_map<EntityId, double> outletRiserHeadM;
            std::unordered_map<EntityId, OutletAllowableWindow> outletWindows;
            std::unordered_map<EntityId, bool> outletAfterPrv;
            std::unordered_map<EntityId, double> outletRequiredDropM;
        };
        std::vector<ZoneState> zoneStates;
        zoneStates.reserve(zoneTopologies.size());
        // Computer-sized pipes with no usable catalog candidate (hard error).
        std::size_t noCandidatePipeCount = 0;

        // Step 1: Zone sizing & required valve pressure.
        for (const auto& zt : zoneTopologies) {
            ZoneState zs;
            zs.topo = zt;
            const auto& cv = std::get<ControlValveEntity>(*project.findEntity(zt.cvId));
            zs.summary.controlValveId = cv.base.uid;
            zs.summary.zoneName = cv.zoneName;
            zs.summary.pipeType = cv.downstreamPipeType;
            zs.summary.runTime = cv.runTime;
            if (options.zoneRunTimesOverride.has_value()) {
                const auto rtIt = options.zoneRunTimesOverride->find(cv.base.uid);
                if (rtIt != options.zoneRunTimesOverride->end()) {
                    zs.summary.runTime = rtIt->second;
                }
            }
            zs.summary.connectedOutletCount = static_cast<int>(zt.outletIds.size());
            zs.summary.unconnectedOutletCount =
                static_cast<int>(report.unconnectedOutletIds.size());

            // Compute outlet nominal demands.
            std::unordered_map<EntityId, double> demandM3s;
            double totalFlowLh = 0.0;
            for (EntityId oid : zt.outletIds) {
                const auto& outEnt = std::get<OutletEntity>(*project.findEntity(oid));
                const auto ocIt = lk.outlets.find(outEnt.catalogOutletId);
                const OutletCatalogItem* oCat =
                    ocIt != lk.outlets.end() ? ocIt->second : nullptr;
                const NozzleCatalogItem* nCat = nullptr;
                if (!outEnt.linkedNozzleId.empty()) {
                    const auto ncIt = lk.nozzles.find(outEnt.linkedNozzleId);
                    if (ncIt != lk.nozzles.end()) {
                        nCat = ncIt->second;
                    }
                }

                const double nomP =
                    outEnt.targetPressureM > 0.0
                        ? outEnt.targetPressureM
                        : (oCat != nullptr ? oCat->defaultPressureM : 0.0);
                double nomFlowLh = outEnt.flowLh;

                if (oCat != nullptr) {
                    if (oCat->arcType == OutletArcType::DemandPoint) {
                        nomFlowLh = outEnt.flowLh > 0.0 ? outEnt.flowLh
                                                        : oCat->defaultFlowLh;
                    } else if (nCat != nullptr && std::abs(nCat->flowIndex) == 0.0) {
                        // PC nozzle (DEC-05): preserve user-set nominal flow if > 0.
                        if (nomFlowLh <= 0.0) {
                            const auto eval = evaluateOutletFromPressure(
                                *oCat, nCat, nomP, outEnt.arcDeg);
                            if (eval.ok()) {
                                nomFlowLh = eval.value->flowLh;
                            }
                        }
                    } else if (nCat != nullptr && nomP > 0.0) {
                        const auto eval = evaluateOutletFromPressure(
                            *oCat, nCat, nomP, outEnt.arcDeg);
                        if (eval.ok()) {
                            nomFlowLh = eval.value->flowLh;
                        }
                    }
                    zs.outletWindows[oid] =
                        computeOutletAllowableWindow(outEnt, *oCat, nCat);
                }

                double riserHeadM = 0.0;
                if (!outEnt.riserId.empty()) {
                    const auto rIt = lk.risers.find(outEnt.riserId);
                    if (rIt != lk.risers.end()) {
                        riserHeadM = computeRiserHeadChangeM(
                            nomFlowLh * kLhToM3s, *rIt->second);
                    }
                }

                zs.outletNominalPressM[oid] = nomP;
                zs.outletNominalFlowLh[oid] = nomFlowLh;
                zs.outletRiserHeadM[oid] = riserHeadM;
                demandM3s[oid] = nomFlowLh * kLhToM3s;
                totalFlowLh += nomFlowLh;
            }

            // M13 (REQ-DOM-050, REQ-CALC-010): Attach integral-emitter tape laterals
            // connected to nodes inside this zone (submain demand + regulation).
            std::vector<EntityId> zoneTapeIds;
            for (const auto& [tid, tent] : project.entities) {
                const auto* tapeEnt = std::get_if<TapeEntity>(&tent);
                if (tapeEnt == nullptr) {
                    continue;
                }
                if (tapeEnt->startNodeId == cv.base.uid) {
                    continue;  // DES 499: rejected during validation above.
                }
                if (std::find(zt.nodes.begin(), zt.nodes.end(), tapeEnt->startNodeId) == zt.nodes.end()) {
                    continue;
                }
                const TapeCatalogItem* tCat = nullptr;
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tapeEnt->catalogTapeId) {
                        tCat = &tc;
                        break;
                    }
                }
                if (tCat == nullptr || tapeEnt->vertices.size() < 2) {
                    continue;
                }
                zoneTapeIds.push_back(tid);
                const double baseZ = nodeInfos.count(tapeEnt->startNodeId)
                                         ? nodeInfos.at(tapeEnt->startNodeId).elevationM
                                         : 0.0;
                const std::vector<Point3D> verts3d =
                    sampleTapeVertices3d(*tapeEnt, tid, baseZ, /*emitWarnings=*/true);
                TapeCatalogItem effCat = *tCat;
                effCat.useIterationMethod =
                    tapeEnt->useIterationMethod && tCat->useIterationMethod;
                const double targetInletP = tapeEnt->inletPressureM > 0.0
                                                ? tapeEnt->inletPressureM
                                                : tCat->defaultInletPressureM;
                const auto nomSol = solveTapeLateralIteration(
                    effCat, targetInletP, verts3d, 200);
                if (nomSol.result.converged) {
                    const double qLh = nomSol.result.totalFlowLs * 3600.0;
                    demandM3s[tapeEnt->startNodeId] += nomSol.result.totalFlowLs / kM3sToLs;
                    totalFlowLh += qLh;
                }
                // METHODS_AND_ALGORITHMS.md §4.3:
                // - Unregulated tapes target the allowable inlet pressure midpoint when set.
                // - Regulated tapes require the inlet setting plus the minimum regulator
                //   differential (TapeEntity::submainMinPressureM) at the start node; the
                //   same requirement is checked in Step 3.
                const double unregMidP =
                    (tCat->minPressureM > 0.0 && tCat->maxPressureM > tCat->minPressureM)
                        ? 0.5 * (tCat->minPressureM + tCat->maxPressureM)
                        : targetInletP;
                const double reqSubmainP =
                    tapeEnt->regulated
                        ? targetInletP + std::max(0.0, tapeEnt->submainMinPressureM)
                        : unregMidP;
                zs.outletNominalPressM[tid] = reqSubmainP;
                zs.outletNominalFlowLh[tid] = nomSol.result.totalFlowLs * 3600.0;
            }
            zs.summary.totalFlowLh = totalFlowLh;
            zs.summary.totalFlowLs = totalFlowLh * kLhToLs;

            // Build working subgraph (with non-permanent collinear stripping).
            zs.graph = buildWorkingSubgraph(
                cv.base.uid, zt.nodes, zt.pipeIds, project, nodeInfos, lk,
                tapeInletNodes);

            const char usageChar =
                (cv.downstreamPipeType == ZonePipeType::L) ? 'L' : 'Z';
            const std::vector<PipeCatalogItem>& zonePool = poolForUsage(lk, usageChar);

            // Detect loops in working graph.
            std::vector<std::pair<std::size_t, std::size_t>> wEdges;
            for (const auto& e : zs.graph.edges) {
                wEdges.push_back({zs.graph.nodeToIdx.at(e.nodeA),
                                  zs.graph.nodeToIdx.at(e.nodeB)});
            }
            const bool isLooped = analyzeLoops(zs.graph.nodes.size(), wEdges).hasLoops;

            // Initialize computer-sized edges with smallest eligible candidate.
            const PipeCatalogItem* smallestInit =
                findSmallestEligibleCandidate(zonePool, project.designParameters,
                                              project.catalog.supplierMultipliers);
            const PipeCatalogItem* largestFallback =
                findLargestEligibleCandidate(zonePool);
            for (auto& e : zs.graph.edges) {
                if (e.computerSized && smallestInit != nullptr) {
                    e.assignedCatalogPipeId = smallestInit->base.id;
                    e.assignedDiameterMm = smallestInit->actualDiameterMm;
                    e.assignedRoughnessC = smallestInit->roughnessC;
                    e.assignedAllowablePressureM = smallestInit->allowablePressureM;
                } else if (e.computerSized) {
                    e.noCandidate = true;
                    for (const auto& seg : e.segments) {
                        ++noCandidatePipeCount;
                        addDiag(diags, DiagnosticSeverity::Error,
                                ErrorCode::ValidationFailed, "REQ-PIPE-NO-CANDIDATE",
                                std::string("No usable catalog pipe with usage '") +
                                    usageChar + "' is available to size zone pipe "
                                    "(zone '" + cv.zoneName + "'); pipe left unsized.",
                                seg.pipeId);
                    }
                }
            }

            // Outer velocity-sizing loop.
            bool zoneConverged = true;
            int outerIters = 0;
            for (int iter = 0; iter < maxVelocityIters; ++iter) {
                ++outerIters;
                const FlowSolveResult fs = solveNetworkFlows(
                    zs.graph, demandM3s,
                    project.designParameters.mainlineAnalysisFactor);

                bool anyPipeChanged = false;
                for (auto& e : zs.graph.edges) {
                    if (!e.computerSized) {
                        e.zeroFlowSentinel = (std::abs(e.flowM3s) <= kZeroFlowTolM3s);
                        continue;
                    }
                    if (std::abs(e.flowM3s) <= kZeroFlowTolM3s) {
                        if (!e.zeroFlowSentinel) {
                            e.zeroFlowSentinel = true;
                        }
                        e.exceedsMaxVelocity = false;
                        continue;
                    }
                    e.zeroFlowSentinel = false;
                    const PipeSelectionResult sel = selectPipeByVelocity(
                        e.flowM3s,
                        project.designParameters.maxZonePipeVelocityMs,
                        supplyWorkingPressM,
                        zonePool,
                        project.designParameters,
                        project.catalog.supplierMultipliers);
                    if (sel.found) {
                        e.exceedsMaxVelocity = false;
                        if (sel.pipeId != e.assignedCatalogPipeId) {
                            e.assignedCatalogPipeId = sel.pipeId;
                            const auto& pc = *lk.pipes.at(sel.pipeId);
                            e.assignedDiameterMm = pc.actualDiameterMm;
                            e.assignedRoughnessC = pc.roughnessC;
                            e.assignedAllowablePressureM = pc.allowablePressureM;
                            anyPipeChanged = true;
                        }
                    } else if (sel.exceedsMaxVelocity) {
                        e.exceedsMaxVelocity = true;
                        if (largestFallback != nullptr &&
                            largestFallback->base.id != e.assignedCatalogPipeId) {
                            e.assignedCatalogPipeId = largestFallback->base.id;
                            e.assignedDiameterMm = largestFallback->actualDiameterMm;
                            e.assignedRoughnessC = largestFallback->roughnessC;
                            e.assignedAllowablePressureM =
                                largestFallback->allowablePressureM;
                            anyPipeChanged = true;
                        }
                    } else {
                        e.exceedsMaxVelocity = false;
                    }
                }

                // On a pure tree, flows do not depend on diameters so sizing on
                // iteration 0 is already an exact fixed point.
                if (!isLooped) {
                    zoneConverged = fs.converged;
                    break;
                }
                if (!anyPipeChanged) {
                    zoneConverged = fs.converged;
                    break;
                }
                if (iter == maxVelocityIters - 1) {
                    zoneConverged = false;
                }
            }

            if (!zoneConverged) {
                report.converged = false;
                addDiag(diags, DiagnosticSeverity::Warning,
                        ErrorCode::ValidationFailed, "DEC-07",
                        "Zone '" + cv.zoneName +
                            "' hydraulic velocity sizing did not converge within " +
                            std::to_string(maxVelocityIters) + " iterations.",
                        cv.base.uid, cv.position);
            }

            // Emit warnings for max velocity exceeded on zone pipes.
            for (const auto& e : zs.graph.edges) {
                if (e.exceedsMaxVelocity) {
                    for (const auto& seg : e.segments) {
                        addDiag(diags, DiagnosticSeverity::Warning,
                                ErrorCode::LimitExceeded, "REQ-VEL-MAX",
                                "Max velocity criteria exceeded on zone pipe.",
                                seg.pipeId);
                    }
                }
            }

            zs.summary.converged = zoneConverged;
            zs.summary.iterationsUsed = outerIters;
            report.totalIterations += outerIters;

            // Compute relative head drops from downstream side of valve (P=0).
            const PropagationResult relProp = propagatePressures(
                zs.graph, 0.0, false, project, nodeInfos, lk, diags, false);

            std::vector<UnregulatedOutletDrop> unregulated;
            std::vector<UnregulatedOutletDrop> allObs;
            std::optional<double> maxRegulatedTapeReqM;
            for (EntityId oid : zt.outletIds) {
                const double relP = relProp.nodePressureM.count(oid)
                                        ? relProp.nodePressureM.at(oid)
                                        : 0.0;
                const bool afterPrv = relProp.downstreamOfPrv.count(oid)
                                          ? relProp.downstreamOfPrv.at(oid)
                                          : false;
                const double dropM = -relP + zs.outletRiserHeadM[oid];
                zs.outletAfterPrv[oid] = afterPrv;
                zs.outletRequiredDropM[oid] = dropM;
                const UnregulatedOutletDrop obs{oid, zs.outletNominalPressM[oid], dropM};
                allObs.push_back(obs);
                if (!afterPrv) {
                    unregulated.push_back(obs);
                }
            }
            for (EntityId tid : zoneTapeIds) {
                const auto* tapeEnt = std::get_if<TapeEntity>(project.findEntity(tid));
                if (tapeEnt == nullptr) continue;
                const double relP = relProp.nodePressureM.count(tapeEnt->startNodeId)
                                        ? relProp.nodePressureM.at(tapeEnt->startNodeId)
                                        : 0.0;
                const bool afterPrv = relProp.downstreamOfPrv.count(tapeEnt->startNodeId)
                                          ? relProp.downstreamOfPrv.at(tapeEnt->startNodeId)
                                          : false;
                const double dropM = -relP;
                const UnregulatedOutletDrop obs{tid, zs.outletNominalPressM[tid], dropM};
                allObs.push_back(obs);
                if (tapeEnt->regulated) {
                    // Regulated tapes define a minimum valve downstream head floor,
                    // not a least-squares target (METHODS_AND_ALGORITHMS.md §4.3 #3-4).
                    const double reqHead = zs.outletNominalPressM[tid] + dropM;
                    if (!maxRegulatedTapeReqM.has_value() || reqHead > *maxRegulatedTapeReqM) {
                        maxRegulatedTapeReqM = reqHead;
                    }
                } else if (!afterPrv) {
                    unregulated.push_back(obs);
                }
            }

            const std::optional<double> reqLs =
                computeRequiredValvePressureLs(unregulated);
            if (reqLs.has_value() && maxRegulatedTapeReqM.has_value()) {
                zs.summary.requiredValveDownstreamPressureM =
                    std::max(*reqLs, *maxRegulatedTapeReqM);
            } else if (maxRegulatedTapeReqM.has_value()) {
                zs.summary.requiredValveDownstreamPressureM = *maxRegulatedTapeReqM;
            } else if (reqLs.has_value()) {
                zs.summary.requiredValveDownstreamPressureM = *reqLs;
            } else {
                const std::optional<double> fallback =
                    computeRequiredValvePressureLs(allObs);
                zs.summary.requiredValveDownstreamPressureM = fallback.value_or(0.0);
            }

            // Control valve headloss & flow range check.
            const double zoneFlowM3h = zs.summary.totalFlowLh * kLhToM3h;
            const auto vIt = lk.valves.find(cv.catalogValveId);
            if (vIt != lk.valves.end()) {
                const ValveCatalogItem& vCat = *vIt->second;
                if (vCat.maxFlowM3h > 0.0 &&
                    (zoneFlowM3h < vCat.minFlowM3h - 1e-6 ||
                     zoneFlowM3h > vCat.maxFlowM3h + 1e-6)) {
                    zs.summary.valveFlowOutOfRange = true;
                    addDiag(diags, DiagnosticSeverity::Warning,
                            ErrorCode::ValidationFailed, "REQ-VALVE-FLOW-RANGE",
                            "Control valve flow for zone '" + cv.zoneName +
                                "' is outside catalog [min, max] range.",
                            cv.base.uid, cv.position);
                }
                zs.summary.valveHeadlossM = computeValveHeadlossM(
                    zoneFlowM3h, vCat.headlossConstant,
                    vCat.headlossIndex, vCat.headlossIntercept);
            }
            zs.summary.requiredValveUpstreamPressureM =
                zs.summary.requiredValveDownstreamPressureM + zs.summary.valveHeadlossM;

            zoneStates.push_back(std::move(zs));
        }

        // Step 2: Sequential single-valve mainline sizing & analysis.
        WorkingSubgraph mainGraph = buildWorkingSubgraph(
            wsId, mainNodeVec, mainlinePipeIds, project, nodeInfos, lk,
            tapeInletNodes);
        const std::vector<PipeCatalogItem>& mainPool = poolForUsage(lk, 'M');
        std::vector<std::pair<std::size_t, std::size_t>> mEdges;
        for (const auto& e : mainGraph.edges) {
            mEdges.push_back({mainGraph.nodeToIdx.at(e.nodeA),
                              mainGraph.nodeToIdx.at(e.nodeB)});
        }
        const bool mainLooped =
            analyzeLoops(mainGraph.nodes.size(), mEdges).hasLoops;

        const PipeCatalogItem* mainSmallestInit = findSmallestEligibleCandidate(
            mainPool, project.designParameters, project.catalog.supplierMultipliers);
        const PipeCatalogItem* mainLargestFallback =
            findLargestEligibleCandidate(mainPool);
        for (auto& e : mainGraph.edges) {
            if (e.computerSized && mainSmallestInit != nullptr) {
                e.assignedCatalogPipeId = mainSmallestInit->base.id;
                e.assignedDiameterMm = mainSmallestInit->actualDiameterMm;
                e.assignedRoughnessC = mainSmallestInit->roughnessC;
                e.assignedAllowablePressureM = mainSmallestInit->allowablePressureM;
            } else if (e.computerSized) {
                e.noCandidate = true;
                for (const auto& seg : e.segments) {
                    ++noCandidatePipeCount;
                    addDiag(diags, DiagnosticSeverity::Error,
                            ErrorCode::ValidationFailed, "REQ-PIPE-NO-CANDIDATE",
                            "No usable catalog pipe with usage 'M' is available to "
                            "size mainline pipe; pipe left unsized.",
                            seg.pipeId);
                }
            }
        }

        // An unsizable pipe has no diameter: analysing it as frictionless would
        // report a falsely valid design, so the run fails (nothing is applied).
        if (noCandidatePipeCount > 0) {
            report.abortedDueToValidation = true;
            return Result<HydraulicDesignReport>::failure(
                ErrorCode::ValidationFailed,
                "Design stopped: no usable catalog pipe is available to size " +
                    std::to_string(noCandidatePipeCount) +
                    " computer-sized pipe(s); check the pipe catalog usage codes.",
                diags);
        }

        const std::size_t numMainEdges = mainGraph.edges.size();
        std::vector<double> maxMainEdgeFlow(numMainEdges, 0.0);
        std::vector<std::size_t> maxMainEdgeZoneIdx(numMainEdges, 0);
        std::vector<double> maxMainEdgeSignedFlow(numMainEdges, 0.0);
        std::vector<std::vector<double>> zoneMainEdgeFlows(
            zoneStates.size(), std::vector<double>(numMainEdges, 0.0));

        bool mainConverged = true;
        int mainOuterIters = 0;
        for (int iter = 0; iter < maxVelocityIters; ++iter) {
            ++mainOuterIters;
            std::fill(maxMainEdgeFlow.begin(), maxMainEdgeFlow.end(), 0.0);
            std::fill(maxMainEdgeSignedFlow.begin(), maxMainEdgeSignedFlow.end(), 0.0);

            bool allSolvesConverged = true;
            for (std::size_t zi = 0; zi < zoneStates.size(); ++zi) {
                std::unordered_map<EntityId, double> mainDemand;
                mainDemand[zoneStates[zi].topo.cvId] =
                    zoneStates[zi].summary.totalFlowLs / kM3sToLs;
                const FlowSolveResult fs = solveNetworkFlows(
                    mainGraph, mainDemand,
                    project.designParameters.mainlineAnalysisFactor);
                if (!fs.converged) {
                    allSolvesConverged = false;
                }
                for (std::size_t eIdx = 0; eIdx < numMainEdges; ++eIdx) {
                    const double q = mainGraph.edges[eIdx].flowM3s;
                    zoneMainEdgeFlows[zi][eIdx] = q;
                    if (std::abs(q) > maxMainEdgeFlow[eIdx]) {
                        maxMainEdgeFlow[eIdx] = std::abs(q);
                        maxMainEdgeSignedFlow[eIdx] = q;
                        maxMainEdgeZoneIdx[eIdx] = zi;
                    }
                }
            }

            bool anyPipeChanged = false;
            for (std::size_t eIdx = 0; eIdx < numMainEdges; ++eIdx) {
                auto& e = mainGraph.edges[eIdx];
                const double peakFlow = maxMainEdgeFlow[eIdx];
                if (!e.computerSized) {
                    e.zeroFlowSentinel = (peakFlow <= kZeroFlowTolM3s);
                    continue;
                }
                if (peakFlow <= kZeroFlowTolM3s) {
                    e.zeroFlowSentinel = true;
                    e.exceedsMaxVelocity = false;
                    continue;
                }
                e.zeroFlowSentinel = false;
                const PipeSelectionResult sel = selectPipeByVelocity(
                    peakFlow,
                    project.designParameters.maxMainlinePipeVelocityMs,
                    supplyWorkingPressM,
                    mainPool,
                    project.designParameters,
                    project.catalog.supplierMultipliers);
                if (sel.found) {
                    e.exceedsMaxVelocity = false;
                    if (sel.pipeId != e.assignedCatalogPipeId) {
                        e.assignedCatalogPipeId = sel.pipeId;
                        const auto& pc = *lk.pipes.at(sel.pipeId);
                        e.assignedDiameterMm = pc.actualDiameterMm;
                        e.assignedRoughnessC = pc.roughnessC;
                        e.assignedAllowablePressureM = pc.allowablePressureM;
                        anyPipeChanged = true;
                    }
                } else if (sel.exceedsMaxVelocity) {
                    e.exceedsMaxVelocity = true;
                    if (mainLargestFallback != nullptr &&
                        mainLargestFallback->base.id != e.assignedCatalogPipeId) {
                        e.assignedCatalogPipeId = mainLargestFallback->base.id;
                        e.assignedDiameterMm = mainLargestFallback->actualDiameterMm;
                        e.assignedRoughnessC = mainLargestFallback->roughnessC;
                        e.assignedAllowablePressureM =
                            mainLargestFallback->allowablePressureM;
                        anyPipeChanged = true;
                    }
                }
            }

            if (!mainLooped) {
                mainConverged = allSolvesConverged;
                break;
            }
            if (!anyPipeChanged) {
                mainConverged = allSolvesConverged;
                break;
            }
            if (iter == maxVelocityIters - 1) {
                mainConverged = false;
            }
        }

        if (!mainConverged) {
            report.converged = false;
            addDiag(diags, DiagnosticSeverity::Warning, ErrorCode::ValidationFailed,
                    "DEC-07",
                    "Mainline hydraulic velocity sizing did not converge within " +
                        std::to_string(maxVelocityIters) + " iterations.",
                    wsId, wsEntity.position);
        }
        report.totalIterations += mainOuterIters;

        for (const auto& e : mainGraph.edges) {
            if (e.exceedsMaxVelocity) {
                for (const auto& seg : e.segments) {
                    addDiag(diags, DiagnosticSeverity::Warning,
                            ErrorCode::LimitExceeded, "REQ-VEL-MAX",
                            "Max velocity criteria exceeded on mainline pipe.",
                            seg.pipeId);
                }
            }
        }

        // Propagate mainline pressures for each zone sequentially.
        std::vector<std::unordered_map<EntityId, double>> zoneMainNodePress(
            zoneStates.size());
        for (std::size_t zi = 0; zi < zoneStates.size(); ++zi) {
            ZoneState& zs = zoneStates[zi];
            for (std::size_t eIdx = 0; eIdx < numMainEdges; ++eIdx) {
                mainGraph.edges[eIdx].flowM3s = zoneMainEdgeFlows[zi][eIdx];
            }

            if (wsEntity.maxFlowLs > 0.0 &&
                zs.summary.totalFlowLs > wsEntity.maxFlowLs + 1e-6) {
                zs.summary.supplyFlowExceeded = true;
                addDiag(diags, DiagnosticSeverity::Warning, ErrorCode::LimitExceeded,
                        "AT-03e",
                        "Water supply flow exceeded for zone '" + zs.summary.zoneName +
                            "'.",
                        wsId, wsEntity.position);
            }

            // Relative drop (no PRV regulation) for required supply pressure.
            const PropagationResult relMain = propagatePressures(
                mainGraph, 0.0, false, project, nodeInfos, lk, diags, false);
            const double relAtCv = relMain.nodePressureM.count(zs.topo.cvId)
                                       ? relMain.nodePressureM.at(zs.topo.cvId)
                                       : 0.0;
            const double mainDropToCv = -relAtCv;
            zs.summary.requiredSupplyPressureM =
                zs.summary.requiredValveUpstreamPressureM + mainDropToCv;

            // Forward propagation from Water Supply Head (with PRV regulation).
            const PropagationResult actMain = propagatePressures(
                mainGraph, wsEntity.headM, true, project, nodeInfos, lk, diags, true);
            zoneMainNodePress[zi] = actMain.nodePressureM;

            zs.summary.availableValveUpstreamPressureM =
                actMain.nodePressureM.count(zs.topo.cvId)
                    ? actMain.nodePressureM.at(zs.topo.cvId)
                    : 0.0;
            zs.summary.presentValveDownstreamPressureM =
                zs.summary.availableValveUpstreamPressureM - zs.summary.valveHeadlossM;

            if (zs.summary.presentValveDownstreamPressureM <
                zs.summary.requiredValveDownstreamPressureM - kPressureCheckTol) {
                zs.summary.supplyPressureInsufficient = true;
                addDiag(diags, DiagnosticSeverity::Warning,
                        ErrorCode::ValidationFailed, "REQ-SUPPLY-PRESS",
                        "Water supply pressure insufficient for zone '" +
                            zs.summary.zoneName + "'.",
                        zs.topo.cvId, nodeInfos.at(zs.topo.cvId).pos);
            }
        }

        // Pressures (m) at the start/end of every original segment of a working
        // edge (in edge A->B order) for a given edge flow and node pressure map.
        struct SegmentPressures {
            double startM = 0.0;
            double endM = 0.0;
            double headlossM = 0.0;
        };
        auto computeSegmentPressures =
            [&](const WorkingEdge& e,
                double flowM3s,
                const std::unordered_map<EntityId, double>& nodePress) {
                std::vector<SegmentPressures> out;
                out.reserve(e.segments.size());
                const double R = e.zeroFlowSentinel
                                     ? 0.0
                                     : computeHazenWilliamsResistance(
                                           e.totalLength3dM,
                                           e.assignedDiameterMm,
                                           e.assignedRoughnessC);
                const double totalHf = signedHazenWilliamsLoss(flowM3s, R);
                const double pA = nodePress.count(e.nodeA) ? nodePress.at(e.nodeA) : 0.0;
                const double zA = nodeInfos.at(e.nodeA).elevationM;
                const double hglA = pA + zA;
                double cumLen = 0.0;
                for (const auto& seg : e.segments) {
                    const double fracStart =
                        e.totalLength3dM > 0.0 ? cumLen / e.totalLength3dM : 0.0;
                    const double segHf =
                        e.totalLength3dM > 0.0
                            ? totalHf * (seg.length3dM / e.totalLength3dM)
                            : 0.0;
                    cumLen += seg.length3dM;
                    const double fracEnd =
                        e.totalLength3dM > 0.0 ? cumLen / e.totalLength3dM : 1.0;
                    const double zS = nodeInfos.at(seg.nodeStart).elevationM;
                    const double zE = nodeInfos.at(seg.nodeEnd).elevationM;
                    out.push_back(SegmentPressures{(hglA - totalHf * fracStart) - zS,
                                                   (hglA - totalHf * fracEnd) - zE,
                                                   segHf});
                }
                return out;
            };

        // Helper to record original pipe segment results from a solved WorkingEdge.
        // When pressureEnvelope is given (mainline: min/max pressure per segment
        // over every sequential zone duty), the negative / allowable pressure
        // checks use that envelope instead of the reported duty only.
        auto recordWorkingEdgeSegments =
            [&](const WorkingEdge& e,
                PipeNetworkRole role,
                const std::unordered_map<EntityId, double>& nodePress,
                const std::vector<std::pair<double, double>>* pressureEnvelope = nullptr) {
                const double velMs = e.zeroFlowSentinel
                                         ? 0.0
                                         : computePipeVelocityMs(
                                               e.flowM3s, e.assignedDiameterMm);
                const std::vector<SegmentPressures> segPress =
                    computeSegmentPressures(e, e.flowM3s, nodePress);

                for (std::size_t si = 0; si < e.segments.size(); ++si) {
                    const SegmentRef& seg = e.segments[si];
                    const double pS = segPress[si].startM;
                    const double pE = segPress[si].endM;
                    const double segHf = segPress[si].headlossM;
                    const double zS = nodeInfos.at(seg.nodeStart).elevationM;
                    const double zE = nodeInfos.at(seg.nodeEnd).elevationM;

                    PipeDesignResult pr;
                    pr.pipeId = seg.pipeId;
                    pr.role = role;
                    pr.computerSized = e.computerSized;
                    pr.zeroFlowSentinel = e.zeroFlowSentinel;
                    pr.exceedsMaxVelocity = e.exceedsMaxVelocity;
                    if (e.computerSized) {
                        // Zero-flow (NO PIPE SELECTED) and unsizable pipes carry no
                        // catalog size; never fall back to the entity's stale one.
                        if (!e.zeroFlowSentinel && !e.noCandidate) {
                            pr.assignedCatalogPipeId = e.assignedCatalogPipeId;
                        }
                    } else {
                        pr.assignedCatalogPipeId =
                            e.assignedCatalogPipeId.empty()
                                ? e.catalogPipeId
                                : e.assignedCatalogPipeId;
                    }

                    const double startP = seg.forwardRelativeToEntity ? pS : pE;
                    const double endP = seg.forwardRelativeToEntity ? pE : pS;
                    const double elevChg =
                        seg.forwardRelativeToEntity ? (zE - zS) : (zS - zE);

                    pr.hydraulic.flowLs = std::abs(e.flowM3s) * kM3sToLs;
                    pr.hydraulic.velocityMs = velMs;
                    pr.hydraulic.headlossM = std::abs(segHf);
                    pr.hydraulic.startPressureM = startP;
                    pr.hydraulic.endPressureM = endP;
                    pr.hydraulic.elevationChangeM = elevChg;
                    pr.hydraulic.length2dM = seg.length2dM;
                    pr.hydraulic.length3dM = seg.length3dM;

                    double minPipeP = std::min(startP, endP);
                    double maxPipeP = std::max(startP, endP);
                    if (pressureEnvelope != nullptr && si < pressureEnvelope->size()) {
                        minPipeP = std::min(minPipeP, (*pressureEnvelope)[si].first);
                        maxPipeP = std::max(maxPipeP, (*pressureEnvelope)[si].second);
                    }
                    pr.hasNegativePressure = minPipeP < -kPressureCheckTol;
                    pr.exceedsAllowablePressure =
                        (e.assignedAllowablePressureM > 0.0 &&
                         maxPipeP > e.assignedAllowablePressureM + kPressureCheckTol);

                    if (e.zeroFlowSentinel) {
                        globalZeroFlowSet.insert(seg.pipeId);
                    }
                    if (pr.hasNegativePressure) {
                        addDiag(diags, DiagnosticSeverity::Warning,
                                ErrorCode::ValidationFailed, "REQ-NEG-PRESS",
                                "Negative pressure detected on pipe.", seg.pipeId);
                        // METHODS_AND_ALGORITHMS.md §3.4 #3: warn when suction lift
                        // drops below -6.0 m (atmospheric cavitation limit).
                        if (minPipeP < -6.0 - kPressureCheckTol) {
                            addDiag(diags, DiagnosticSeverity::Warning,
                                    ErrorCode::LimitExceeded, "REQ-HYD-CAVITATION",
                                    "Pipe suction pressure drops below -6.0 m "
                                    "(pump cavitation risk).",
                                    seg.pipeId);
                        }
                    }
                    if (pr.exceedsAllowablePressure) {
                        addDiag(diags, DiagnosticSeverity::Warning,
                                ErrorCode::LimitExceeded, "REQ-PIPE-MAX-PRESS",
                                "Pipe pressure exceeds catalog allowable pressure.",
                                seg.pipeId);
                    }
                    pipeResultMap[seg.pipeId] = std::move(pr);
                }
            };

        // Record mainline pipe results using peak sequential flow; pressure checks
        // cover every sequential zone duty (a low-flow duty leaves idle mainline
        // branches at higher pressure, a high-flow duty elsewhere at lower).
        for (std::size_t eIdx = 0; eIdx < numMainEdges; ++eIdx) {
            WorkingEdge& e = mainGraph.edges[eIdx];
            std::vector<std::pair<double, double>> envelope(
                e.segments.size(),
                {std::numeric_limits<double>::infinity(),
                 -std::numeric_limits<double>::infinity()});
            for (std::size_t zi = 0; zi < zoneStates.size(); ++zi) {
                const std::vector<SegmentPressures> duty = computeSegmentPressures(
                    e, zoneMainEdgeFlows[zi][eIdx], zoneMainNodePress[zi]);
                for (std::size_t si = 0; si < duty.size(); ++si) {
                    envelope[si].first = std::min(
                        {envelope[si].first, duty[si].startM, duty[si].endM});
                    envelope[si].second = std::max(
                        {envelope[si].second, duty[si].startM, duty[si].endM});
                }
            }
            e.flowM3s = maxMainEdgeSignedFlow[eIdx];
            const std::size_t peakZi = maxMainEdgeZoneIdx[eIdx];
            static const std::unordered_map<EntityId, double> kEmptyPress;
            const auto& pressMap =
                peakZi < zoneMainNodePress.size() ? zoneMainNodePress[peakZi] : kEmptyPress;
            recordWorkingEdgeSegments(e, PipeNetworkRole::Mainline, pressMap, &envelope);
        }

        // Step 3: Open-valve forward propagation per zone.
        for (auto& zs : zoneStates) {
            PropagationResult actProp = propagatePressures(
                zs.graph, zs.summary.presentValveDownstreamPressureM,
                true, project, nodeInfos, lk, diags, true);
            if (actProp.prvInsufficient) {
                // FQHelp DES 602 (lines 27594-27600): when any PRV in the zone
                // lacks sufficient pressure to operate, leave pressures throughout
                // the zone unadjusted (preserving the DES 602 warning emitted above).
                actProp = propagatePressures(
                    zs.graph, zs.summary.presentValveDownstreamPressureM,
                    false, project, nodeInfos, lk, diags, false);
                actProp.prvInsufficient = true;
            }

            for (const auto& e : zs.graph.edges) {
                recordWorkingEdgeSegments(
                    e, PipeNetworkRole::Zone, actProp.nodePressureM);
                if (e.zeroFlowSentinel) {
                    for (const auto& seg : e.segments) {
                        zs.summary.zeroFlowPipeIds.push_back(seg.pipeId);
                    }
                }
            }
            std::sort(zs.summary.zeroFlowPipeIds.begin(),
                      zs.summary.zeroFlowPipeIds.end());

            double minAct = std::numeric_limits<double>::infinity();
            double maxAct = -std::numeric_limits<double>::infinity();
            double worstDev = 0.0;
            bool mixedLimits = false;
            bool haveRef = false;
            OutletAllowableWindow refWin;

            for (EntityId oid : zs.topo.outletIds) {
                const auto& outEnt = std::get<OutletEntity>(*project.findEntity(oid));
                const double nodeP = actProp.nodePressureM.count(oid)
                                         ? actProp.nodePressureM.at(oid)
                                         : 0.0;
                const double actualP = nodeP - zs.outletRiserHeadM[oid];
                const OutletAllowableWindow win = zs.outletWindows.count(oid)
                                                      ? zs.outletWindows.at(oid)
                                                      : OutletAllowableWindow{};
                const double dev = computeOutletNormalizedDeviation(actualP, win);
                const bool within =
                    win.valid &&
                    actualP >= win.minAllowablePressureM - kPressureCheckTol &&
                    actualP <= win.maxAllowablePressureM + kPressureCheckTol;

                OutletHydraulicResult ores;
                ores.outletId = oid;
                ores.controlValveId = zs.topo.cvId;
                ores.zoneName = zs.summary.zoneName;
                ores.connected = true;
                ores.downstreamOfPrv = actProp.downstreamOfPrv.count(oid)
                                           ? actProp.downstreamOfPrv.at(oid)
                                           : false;
                ores.nominalPressureM = zs.outletNominalPressM[oid];
                ores.nominalFlowLh = zs.outletNominalFlowLh[oid];
                ores.riserHeadChangeM = zs.outletRiserHeadM[oid];
                ores.requiredDropFromValveM = zs.outletRequiredDropM[oid];
                ores.actualPressureM = actualP;
                ores.minAllowablePressureM = win.minAllowablePressureM;
                ores.maxAllowablePressureM = win.maxAllowablePressureM;
                ores.normalizedDeviation = dev;
                ores.isPressureCompensating = win.isPressureCompensating;
                ores.isDemandPoint = win.isDemandPoint;
                ores.withinAllowableWindow = within;

                if (!within) {
                    addDiag(diags, DiagnosticSeverity::Warning,
                            ErrorCode::ValidationFailed, "DEC-05",
                            "Outlet operating pressure is outside its allowable "
                            "operating window at " + formatCoord(outEnt.position) + ".",
                            oid, outEnt.position);
                }

                minAct = std::min(minAct, actualP);
                maxAct = std::max(maxAct, actualP);
                worstDev = std::max(worstDev, dev);

                if (!haveRef) {
                    refWin = win;
                    haveRef = true;
                } else {
                    if (std::abs(win.nominalPressureM - refWin.nominalPressureM) >
                            kLimitsMatchTol ||
                        std::abs(win.minAllowablePressureM -
                                 refWin.minAllowablePressureM) > kLimitsMatchTol ||
                        std::abs(win.maxAllowablePressureM -
                                 refWin.maxAllowablePressureM) > kLimitsMatchTol ||
                        win.isPressureCompensating != refWin.isPressureCompensating ||
                        win.isDemandPoint != refWin.isDemandPoint) {
                        mixedLimits = true;
                    }
                }

                zs.summary.outletResults.push_back(std::move(ores));
            }

            if (haveRef) {
                zs.summary.minActualOutletPressureM = minAct;
                zs.summary.maxActualOutletPressureM = maxAct;
                zs.summary.worstNormalizedDeviation = worstDev;
                zs.summary.mixedLimits = mixedLimits;
                if (mixedLimits) {
                    zs.summary.limitsDisplayText = "mixed limits";
                    zs.summary.minAllowableOutletPressureM = 0.0;
                    zs.summary.maxAllowableOutletPressureM = 0.0;
                    zs.summary.allowableVariationPct = 0.0;
                    zs.summary.actualVariationPct = 0.0;
                } else {
                    zs.summary.minAllowableOutletPressureM =
                        refWin.minAllowablePressureM;
                    zs.summary.maxAllowableOutletPressureM =
                        refWin.maxAllowablePressureM;
                    // REF-VAR-01: IRRICAD Standalone Tutorials Fig 4-2 / Fig 4-10
                    // and lines 2017-2019 / 2191-2193: (Max - Min) / Max * 100.
                    zs.summary.allowableVariationPct = computeOutletVariationPct(
                        refWin.minAllowablePressureM,
                        refWin.maxAllowablePressureM);
                    zs.summary.actualVariationPct =
                        computeOutletVariationPct(minAct, maxAct);
                }
            }

            // M13 (REQ-CALC-010): Solve every TapeEntity attached to this zone at
            // the actual submain pressure (with optional inlet regulation) and
            // persist TapeHydraulicResult + include emitter envelope in zone stats.
            double tapeMinAct = minAct;
            double tapeMaxAct = maxAct;
            double tapeMinAllow = std::numeric_limits<double>::infinity();
            double tapeMaxAllow = -std::numeric_limits<double>::infinity();
            bool sawTape = false;
            bool sawConvergedTape = false;
            for (auto& [tid, tent] : project.entities) {
                auto* tapeEnt = std::get_if<TapeEntity>(&tent);
                if (tapeEnt == nullptr) {
                    continue;
                }
                // DES 499: Skip/abort solving tapes connected directly to a ControlValve.
                if (tapeEnt->startNodeId == zs.topo.cvId) {
                    tapeEnt->hydraulicResult.reset();
                    continue;
                }
                if (const EntityVariant* startEnt = project.findEntity(tapeEnt->startNodeId);
                    startEnt != nullptr &&
                    std::holds_alternative<ControlValveEntity>(*startEnt)) {
                    tapeEnt->hydraulicResult.reset();
                    continue;
                }
                if (std::find(zs.topo.nodes.begin(), zs.topo.nodes.end(), tapeEnt->startNodeId) ==
                    zs.topo.nodes.end()) {
                    continue;
                }
                const TapeCatalogItem* tCat = nullptr;
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tapeEnt->catalogTapeId) {
                        tCat = &tc;
                        break;
                    }
                }
                if (tCat == nullptr || tapeEnt->vertices.size() < 2) {
                    continue;
                }
                sawTape = true;
                const double submainP = actProp.nodePressureM.count(tapeEnt->startNodeId)
                                            ? actProp.nodePressureM.at(tapeEnt->startNodeId)
                                            : zs.summary.presentValveDownstreamPressureM;
                const double targetInletP = tapeEnt->inletPressureM > 0.0
                                                ? tapeEnt->inletPressureM
                                                : tCat->defaultInletPressureM;
                double effectiveInletP = submainP;
                if (tapeEnt->regulated) {
                    // The inlet regulator can only reduce pressure: the tape sees its
                    // setting, or the submain pressure when that is lower.
                    effectiveInletP = std::min(submainP, targetInletP);
                    const double reqSub = targetInletP + std::max(0.0, tapeEnt->submainMinPressureM);
                    if (submainP < reqSub - 1e-6) {
                        addDiag(diags, DiagnosticSeverity::Warning,
                                ErrorCode::ValidationFailed, "REQ-CALC-010",
                                "Submain pressure is below regulated tape minimum requirement (" +
                                    formatDisplayFixed(reqSub, 2) + " m).",
                                tid, tapeEnt->vertices.front());
                    }
                }
                const double baseZ = nodeInfos.count(tapeEnt->startNodeId)
                                         ? nodeInfos.at(tapeEnt->startNodeId).elevationM
                                         : 0.0;
                const std::vector<Point3D> verts3d =
                    sampleTapeVertices3d(*tapeEnt, tid, baseZ, /*emitWarnings=*/false);
                TapeCatalogItem effCat = *tCat;
                effCat.useIterationMethod =
                    tapeEnt->useIterationMethod && tCat->useIterationMethod;
                const auto sol = solveTapeLateralIteration(
                    effCat, effectiveInletP, verts3d, 200);
                tapeEnt->hydraulicResult = sol.result;
                if (sol.warning) {
                    const bool isLegacyWarn =
                        !effCat.useIterationMethod && sol.result.converged;
                    addDiag(diags, DiagnosticSeverity::Warning,
                            ErrorCode::ValidationFailed,
                            sol.result.converged
                                ? (isLegacyWarn ? "FQHelp-3.8.2" : "REQ-CALC-010")
                                : "DES-557",
                            sol.warningMessage, tid, tapeEnt->vertices.front());
                }
                if (sol.result.converged) {
                    sawConvergedTape = true;
                    tapeMinAct = std::min(tapeMinAct, sol.result.minEmitterPressureM);
                    tapeMaxAct = std::max(tapeMaxAct, sol.result.maxEmitterPressureM);
                }
                const double lowTol = targetInletP *
                                      std::max(0.0, 1.0 - tCat->zonePressureTolBelowPct / 100.0);
                const double highTol = targetInletP *
                                       (1.0 + tCat->zonePressureTolAbovePct / 100.0);
                tapeMinAllow = std::min(tapeMinAllow, lowTol);
                tapeMaxAllow = std::max(tapeMaxAllow, highTol);
            }
            if (sawTape && !haveRef &&
                std::isfinite(tapeMinAllow) && std::isfinite(tapeMaxAllow) &&
                tapeMaxAllow >= tapeMinAllow) {
                zs.summary.minAllowableOutletPressureM = tapeMinAllow;
                zs.summary.maxAllowableOutletPressureM = tapeMaxAllow;
                zs.summary.allowableVariationPct =
                    computeOutletVariationPct(tapeMinAllow, tapeMaxAllow);
            }
            if (sawConvergedTape && std::isfinite(tapeMinAct) && std::isfinite(tapeMaxAct) &&
                tapeMaxAct >= tapeMinAct) {
                zs.summary.minActualOutletPressureM = tapeMinAct;
                zs.summary.maxActualOutletPressureM = tapeMaxAct;
                // Do NOT overwrite actualVariationPct silently if mixedLimits == true.
                if (!zs.summary.mixedLimits) {
                    zs.summary.actualVariationPct =
                        computeOutletVariationPct(tapeMinAct, tapeMaxAct);
                }
            }
        }

        // Build final report.
        report.executed = true;
        report.zeroFlowPipeIds.assign(globalZeroFlowSet.begin(),
                                      globalZeroFlowSet.end());

        RunTimeDuration cursor{0, 0};
        for (std::size_t zi = 0; zi < zoneStates.size(); ++zi) {
            const ZoneDesignSummary& z = zoneStates[zi].summary;
            SystemDutyRow row;
            row.dutyNo = static_cast<int>(zi + 1);
            row.controlValveId = z.controlValveId;
            row.zoneName = z.zoneName;
            row.timeOn = cursor;
            cursor = addDurations(cursor, z.runTime);
            row.timeOff = cursor;
            row.flowLs = z.totalFlowLs;
            row.requiredPressureM = z.requiredSupplyPressureM;
            row.availablePressureM = wsEntity.headM;
            report.systemDutyRows.push_back(std::move(row));
            report.zones.push_back(zoneStates[zi].summary);
        }

        for (auto& [pid, pr] : pipeResultMap) {
            report.pipeResults.push_back(pr);
        }

        // Apply results back to project when requested.
        if (options.applyResultsToProject) {
            for (const auto& pr : report.pipeResults) {
                auto* entMut = project.findEntityMutable(pr.pipeId);
                if (entMut == nullptr) {
                    continue;
                }
                auto* pipeMut = std::get_if<PipeEntity>(entMut);
                if (pipeMut == nullptr) {
                    continue;
                }
                pipeMut->networkRole = pr.role;
                if (pr.computerSized) {
                    // Empty for zero-flow (NO PIPE SELECTED) or unsizable pipes:
                    // the entity must not keep a size from an earlier run.
                    pipeMut->catalogPipeId = pr.assignedCatalogPipeId;
                }
                pipeMut->hydraulicResult = pr.hydraulic;
            }
            project.lastDesignDiagnostics = report.diagnostics;
        }

        return Result<HydraulicDesignReport>::success(std::move(report), diags);
    }
};

}  // namespace

std::unique_ptr<IHydraulicDesignEngine> createHydraulicDesignEngine() {
    return std::make_unique<HydraulicDesignEngine>();
}

}  // namespace irrigation::core
