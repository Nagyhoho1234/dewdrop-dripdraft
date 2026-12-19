// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/terrain_areas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>
#include <queue>
#include <set>
#include <sstream>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/layers.hpp"

namespace irrigation::core {

namespace {

constexpr double kGeomEps = 1e-9;
constexpr double kVertexMergeTol = 1e-6;
constexpr double kSegmentMatchTol = 1e-6;
constexpr double kChainTol = 1e-4;
constexpr double kBoundaryTol = 1e-6;
constexpr double kAngleDedupTolRad = 1e-9;
constexpr double kPi = std::numbers::pi;
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kRadToDeg = 180.0 / std::numbers::pi;

constexpr std::size_t kMaxIrrigationAreas = 50;
constexpr std::size_t kMinAreaVertices = 3;
constexpr std::size_t kMaxAreaVertices = 91;
constexpr std::size_t kMaxEnclosedInnerAreas = 20;
constexpr int kMaxAreaNestingDepth = 10;

bool isFiniteDouble(double v) {
    return std::isfinite(v);
}

bool isFinitePoint(const Point2D& p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

double dist2D(const Point2D& a, const Point2D& b) {
    return std::hypot(b.x - a.x, b.y - a.y);
}

double distSq2D(const Point2D& a, const Point2D& b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    return dx * dx + dy * dy;
}

double normalizeAngleDeg360(double deg) {
    if (!std::isfinite(deg)) {
        return 0.0;
    }
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    if (r >= 360.0) {
        r = 0.0;
    }
    return r;
}

double normalizeAngleRad2Pi(double rad) {
    double r = std::fmod(rad, kTwoPi);
    if (r < 0.0) {
        r += kTwoPi;
    }
    if (r >= kTwoPi) {
        r = 0.0;
    }
    return r;
}

double cross2D(const Point2D& o, const Point2D& a, const Point2D& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

double perpendicularDistance(const Point2D& p, const Point2D& a, const Point2D& b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double len = std::hypot(dx, dy);
    if (len <= kGeomEps) {
        return dist2D(p, a);
    }
    return std::abs(cross2D(a, b, p)) / len;
}

struct SegmentProjection {
    Point2D closest;
    double t = 0.0;
    double distance = std::numeric_limits<double>::infinity();
};

SegmentProjection projectOntoSegment(const Point2D& p, const Point2D& a, const Point2D& b) {
    SegmentProjection proj;
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-18) {
        proj.closest = a;
        proj.t = 0.0;
        proj.distance = dist2D(p, a);
        return proj;
    }
    const double tRaw = ((p.x - a.x) * dx + (p.y - a.y) * dy) / lenSq;
    proj.t = std::clamp(tRaw, 0.0, 1.0);
    proj.closest = Point2D{a.x + proj.t * dx, a.y + proj.t * dy};
    proj.distance = dist2D(p, proj.closest);
    return proj;
}

bool onSegmentClosed(const Point2D& a, const Point2D& b, const Point2D& p, double tol = kGeomEps) {
    return projectOntoSegment(p, a, b).distance <= tol;
}

bool segmentsProperlyCross(const Point2D& a, const Point2D& b,
                           const Point2D& c, const Point2D& d,
                           double eps = kGeomEps) {
    const double o1 = cross2D(a, b, c);
    const double o2 = cross2D(a, b, d);
    const double o3 = cross2D(c, d, a);
    const double o4 = cross2D(c, d, b);

    const double lenAB = std::max(dist2D(a, b), 1.0);
    const double lenCD = std::max(dist2D(c, d), 1.0);
    const double t1 = eps * lenAB;
    const double t2 = eps * lenCD;

    return ((o1 > t1 && o2 < -t1) || (o1 < -t1 && o2 > t1)) &&
           ((o3 > t2 && o4 < -t2) || (o3 < -t2 && o4 > t2));
}

bool segmentsIntersectClosed(const Point2D& a, const Point2D& b,
                             const Point2D& c, const Point2D& d,
                             double tol = kGeomEps) {
    if (segmentsProperlyCross(a, b, c, d, tol)) {
        return true;
    }
    return onSegmentClosed(a, b, c, tol) || onSegmentClosed(a, b, d, tol) ||
           onSegmentClosed(c, d, a, tol) || onSegmentClosed(c, d, b, tol);
}

std::vector<Point2D> simplifyOpenDouglasPeucker(const std::vector<Point2D>& points,
                                                double toleranceM) {
    const std::size_t n = points.size();
    if (n <= 2) {
        return points;
    }

    std::vector<bool> keep(n, false);
    keep[0] = true;
    keep[n - 1] = true;

    std::stack<std::pair<std::size_t, std::size_t>> stack;
    stack.emplace(0, n - 1);

    while (!stack.empty()) {
        const auto [start, end] = stack.top();
        stack.pop();
        if (end <= start + 1) {
            continue;
        }

        double maxDist = -1.0;
        std::size_t maxIdx = start;
        for (std::size_t i = start + 1; i < end; ++i) {
            const double d = perpendicularDistance(points[i], points[start], points[end]);
            if (d > maxDist) {
                maxDist = d;
                maxIdx = i;
            }
        }

        if (maxDist > toleranceM) {
            keep[maxIdx] = true;
            stack.emplace(start, maxIdx);
            stack.emplace(maxIdx, end);
        }
    }

    std::vector<Point2D> out;
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (keep[i]) {
            out.push_back(points[i]);
        }
    }
    return out;
}

std::vector<Point2D> normalizeRing(const std::vector<Point2D>& vertices) {
    std::vector<Point2D> ring = vertices;
    while (ring.size() >= 2 && dist2D(ring.front(), ring.back()) <= kGeomEps) {
        ring.pop_back();
    }
    return ring;
}

double polygonAbsAreaRing(const std::vector<Point2D>& ring) {
    const std::size_t n = ring.size();
    if (n < 3) {
        return 0.0;
    }
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const Point2D& a = ring[i];
        const Point2D& b = ring[(i + 1) % n];
        sum += a.x * b.y - b.x * a.y;
    }
    return 0.5 * std::abs(sum);
}

bool isSimplePolygonRing(const std::vector<Point2D>& ring) {
    const std::size_t n = ring.size();
    if (n < 3) {
        return false;
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (!isFinitePoint(ring[i])) {
            return false;
        }
        if (dist2D(ring[i], ring[(i + 1) % n]) <= kGeomEps) {
            return false;
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const Point2D& a = ring[i];
        const Point2D& b = ring[(i + 1) % n];
        for (std::size_t j = i + 1; j < n; ++j) {
            if (j == i || j == i + 1 || (i == 0 && j == n - 1)) {
                continue;
            }
            const Point2D& c = ring[j];
            const Point2D& d = ring[(j + 1) % n];
            if (segmentsIntersectClosed(a, b, c, d, 1e-8)) {
                return false;
            }
        }
    }
    return polygonAbsAreaRing(ring) > kGeomEps;
}

bool pointOnPolygonBoundary(const Point2D& p, const std::vector<Point2D>& ring, double tol = kBoundaryTol) {
    const std::size_t n = ring.size();
    if (n < 2) {
        return false;
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (projectOntoSegment(p, ring[i], ring[(i + 1) % n]).distance <= tol) {
            return true;
        }
    }
    return false;
}

bool pointStrictlyInsideRing(const Point2D& p, const std::vector<Point2D>& ring, double tol = kBoundaryTol) {
    const std::size_t n = ring.size();
    if (n < 3) {
        return false;
    }
    if (pointOnPolygonBoundary(p, ring, tol)) {
        return false;
    }
    bool inside = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const Point2D& pi = ring[i];
        const Point2D& pj = ring[j];
        const bool crossesY = (pi.y > p.y) != (pj.y > p.y);
        if (crossesY) {
            const double xIntersect = (pj.x - pi.x) * (p.y - pi.y) / (pj.y - pi.y) + pi.x;
            if (p.x < xIntersect) {
                inside = !inside;
            }
        }
    }
    return inside;
}

bool pointInOrOnRing(const Point2D& p, const std::vector<Point2D>& ring, double tol = kBoundaryTol) {
    if (ring.size() < 3) {
        return false;
    }
    if (pointOnPolygonBoundary(p, ring, tol)) {
        return true;
    }
    return pointStrictlyInsideRing(p, ring, tol);
}

enum class PolygonRelation {
    Disjoint,
    AInsideB,
    BInsideA,
    PartialOverlap
};

PolygonRelation classifyPolygonRelation(const std::vector<Point2D>& ringA,
                                        const std::vector<Point2D>& ringB) {
    const std::size_t nA = ringA.size();
    const std::size_t nB = ringB.size();
    if (nA < 3 || nB < 3) {
        return PolygonRelation::Disjoint;
    }

    // Check proper edge crossings first.
    for (std::size_t i = 0; i < nA; ++i) {
        const Point2D& a0 = ringA[i];
        const Point2D& a1 = ringA[(i + 1) % nA];
        for (std::size_t j = 0; j < nB; ++j) {
            const Point2D& b0 = ringB[j];
            const Point2D& b1 = ringB[(j + 1) % nB];
            if (segmentsProperlyCross(a0, a1, b0, b1, 1e-8)) {
                return PolygonRelation::PartialOverlap;
            }
        }
    }

    auto analyzeContainment = [](const std::vector<Point2D>& inner,
                                 const std::vector<Point2D>& outer) {
        int strictlyIn = 0;
        int strictlyOut = 0;
        for (std::size_t i = 0; i < inner.size(); ++i) {
            const Point2D& v = inner[i];
            if (!pointOnPolygonBoundary(v, outer, 1e-6)) {
                if (pointStrictlyInsideRing(v, outer, 1e-6)) {
                    ++strictlyIn;
                } else {
                    ++strictlyOut;
                }
            }
            const Point2D& next = inner[(i + 1) % inner.size()];
            const Point2D mid{0.5 * (v.x + next.x), 0.5 * (v.y + next.y)};
            if (!pointOnPolygonBoundary(mid, outer, 1e-6)) {
                if (pointStrictlyInsideRing(mid, outer, 1e-6)) {
                    ++strictlyIn;
                } else {
                    ++strictlyOut;
                }
            }
        }
        return std::make_pair(strictlyIn, strictlyOut);
    };

    const auto [aInB, aOutB] = analyzeContainment(ringA, ringB);
    const auto [bInA, bOutA] = analyzeContainment(ringB, ringA);

    if ((aInB > 0 && aOutB > 0) || (bInA > 0 && bOutA > 0)) {
        return PolygonRelation::PartialOverlap;
    }

    const double areaA = polygonAbsAreaRing(ringA);
    const double areaB = polygonAbsAreaRing(ringB);

    if (aInB > 0 && aOutB == 0) {
        return PolygonRelation::AInsideB;
    }
    if (bInA > 0 && bOutA == 0) {
        return PolygonRelation::BInsideA;
    }

    // Identical or fully boundary-coincident polygons.
    if (aOutB == 0 && bOutA == 0 && std::abs(areaA - areaB) <= 1e-6) {
        return PolygonRelation::PartialOverlap;
    }

    return PolygonRelation::Disjoint;
}

std::optional<Point2D> getHydraulicNodePosition(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        entity);
}

const OutletCatalogItem* findCatalogOutlet(const CatalogSnapshot& catalog,
                                           const CatalogItemId& id) {
    for (const auto& item : catalog.outlets) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

// ============================================================================
// Uniform 2D Spatial Grid & Constrained Delaunay Triangulation (CDT)
// ============================================================================

struct TinVertex {
    double x = 0.0;  // Shifted local X for numerical conditioning
    double y = 0.0;  // Shifted local Y for numerical conditioning
    double z = 0.0;
};

struct TinTriangle {
    int v[3]{-1, -1, -1};
};

struct BwTriangle {
    int v[3]{-1, -1, -1};
    int adj[3]{-1, -1, -1};  // Neighbor across edge (v[e], v[(e+1)%3])
    bool alive = true;
};

struct TinEdge {
    int a = -1;
    int b = -1;

    TinEdge() = default;
    TinEdge(int u, int w) : a(std::min(u, w)), b(std::max(u, w)) {}
    bool operator==(const TinEdge& other) const noexcept {
        return a == other.a && b == other.b;
    }
    bool operator<(const TinEdge& other) const noexcept {
        if (a != other.a) {
            return a < other.a;
        }
        return b < other.b;
    }
};

struct TinEdgeHash {
    std::size_t operator()(const TinEdge& e) const noexcept {
        const std::size_t h1 = std::hash<int>{}(e.a);
        const std::size_t h2 = std::hash<int>{}(e.b);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

struct GridCellKey {
    std::int64_t cx = 0;
    std::int64_t cy = 0;
    bool operator==(const GridCellKey& other) const noexcept = default;
};

struct GridCellKeyHash {
    std::size_t operator()(const GridCellKey& k) const noexcept {
        const std::size_t h1 = std::hash<std::int64_t>{}(k.cx);
        const std::size_t h2 = std::hash<std::int64_t>{}(k.cy);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

// Lightweight uniform 2D bucket grid for O(1) amortized bbox/point queries.
struct UniformGridIndex {
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
    double invCellW = 0.0;
    double invCellH = 0.0;
    int cols = 0;
    int rows = 0;
    std::vector<std::vector<int>> buckets;

    void init(double x0, double y0, double x1, double y1, int targetCols, int targetRows) {
        minX = x0;
        minY = y0;
        maxX = x1;
        maxY = y1;
        cols = std::max(1, targetCols);
        rows = std::max(1, targetRows);
        const double spanX = std::max(x1 - x0, 1e-6);
        const double spanY = std::max(y1 - y0, 1e-6);
        invCellW = static_cast<double>(cols) / spanX;
        invCellH = static_cast<double>(rows) / spanY;
        buckets.assign(static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows), {});
    }

    int clampCol(double x) const noexcept {
        const int c = static_cast<int>(std::floor((x - minX) * invCellW));
        return std::clamp(c, 0, cols - 1);
    }

    int clampRow(double y) const noexcept {
        const int r = static_cast<int>(std::floor((y - minY) * invCellH));
        return std::clamp(r, 0, rows - 1);
    }

    bool overlapsBbox(double x0, double y0, double x1, double y1) const noexcept {
        return cols > 0 && rows > 0 &&
               x1 >= minX && x0 <= maxX && y1 >= minY && y0 <= maxY;
    }

    void insertPoint(int id, double x, double y) {
        if (cols <= 0 || rows <= 0) {
            return;
        }
        const int c = clampCol(x);
        const int r = clampRow(y);
        buckets[static_cast<std::size_t>(r) * static_cast<std::size_t>(cols) +
                static_cast<std::size_t>(c)]
            .push_back(id);
    }

    void insertBbox(int id, double x0, double y0, double x1, double y1) {
        if (cols <= 0 || rows <= 0) {
            return;
        }
        const int c0 = clampCol(x0);
        const int c1 = clampCol(x1);
        const int r0 = clampRow(y0);
        const int r1 = clampRow(y1);
        for (int r = r0; r <= r1; ++r) {
            const std::size_t rowOff =
                static_cast<std::size_t>(r) * static_cast<std::size_t>(cols);
            for (int c = c0; c <= c1; ++c) {
                buckets[rowOff + static_cast<std::size_t>(c)].push_back(id);
            }
        }
    }

    const std::vector<int>* bucketAt(double x, double y) const noexcept {
        if (cols <= 0 || rows <= 0) {
            return nullptr;
        }
        if (x < minX - 1e-9 || x > maxX + 1e-9 || y < minY - 1e-9 || y > maxY + 1e-9) {
            return nullptr;
        }
        const int c = clampCol(x);
        const int r = clampRow(y);
        return &buckets[static_cast<std::size_t>(r) * static_cast<std::size_t>(cols) +
                        static_cast<std::size_t>(c)];
    }

    template <typename Fn>
    void visitBbox(double x0, double y0, double x1, double y1, Fn&& fn) const {
        if (!overlapsBbox(x0, y0, x1, y1)) {
            return;
        }
        const int c0 = clampCol(x0);
        const int c1 = clampCol(x1);
        const int r0 = clampRow(y0);
        const int r1 = clampRow(y1);
        for (int r = r0; r <= r1; ++r) {
            const std::size_t rowOff =
                static_cast<std::size_t>(r) * static_cast<std::size_t>(cols);
            for (int c = c0; c <= c1; ++c) {
                for (int id : buckets[rowOff + static_cast<std::size_t>(c)]) {
                    fn(id);
                }
            }
        }
    }
};

double orient2d(const TinVertex& a, const TinVertex& b, const TinVertex& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool inCircleCCW(const TinVertex& a, const TinVertex& b, const TinVertex& c, const TinVertex& p) {
    // Assumes triangle (a, b, c) is oriented CCW (orient2d > 0).
    // Returns true if p is strictly inside the circumcircle of (a, b, c).
    const double ax = a.x - p.x;
    const double ay = a.y - p.y;
    const double bx = b.x - p.x;
    const double by = b.y - p.y;
    const double cx = c.x - p.x;
    const double cy = c.y - p.y;

    const double a2 = ax * ax + ay * ay;
    const double b2 = bx * bx + by * by;
    const double c2 = cx * cx + cy * cy;

    const double det = ax * (by * c2 - b2 * cy)
                     - ay * (bx * c2 - b2 * cx)
                     + a2 * (bx * cy - by * cx);

    const double scale = std::max({a2 * a2, b2 * b2, c2 * c2, 1.0});
    return det > 1e-12 * scale;
}

bool edgesProperlyCrossTin(const TinVertex& a, const TinVertex& b,
                           const TinVertex& c, const TinVertex& d) {
    const double o1 = orient2d(a, b, c);
    const double o2 = orient2d(a, b, d);
    const double o3 = orient2d(c, d, a);
    const double o4 = orient2d(c, d, b);

    const double lenAB = std::max(std::hypot(b.x - a.x, b.y - a.y), 1.0);
    const double lenCD = std::max(std::hypot(d.x - c.x, d.y - c.y), 1.0);
    const double t1 = 1e-10 * lenAB;
    const double t2 = 1e-10 * lenCD;

    return ((o1 > t1 && o2 < -t1) || (o1 < -t1 && o2 > t1)) &&
           ((o3 > t2 && o4 < -t2) || (o3 < -t2 && o4 > t2));
}

int findEdgeSlot(const BwTriangle& tri, int u, int v) noexcept {
    for (int e = 0; e < 3; ++e) {
        const int e0 = tri.v[e];
        const int e1 = tri.v[(e + 1) % 3];
        if ((e0 == u && e1 == v) || (e0 == v && e1 == u)) {
            return e;
        }
    }
    return -1;
}

int oppositeVertexBw(const BwTriangle& tri, int u, int v) noexcept {
    for (int i = 0; i < 3; ++i) {
        if (tri.v[i] != u && tri.v[i] != v) {
            return tri.v[i];
        }
    }
    return -1;
}

// Deterministic terrain geometry fingerprint for TIN caching inside TerrainEngine.
struct TerrainFingerprint {
    std::uint64_t hash = 0;
    std::size_t spotCount = 0;
    std::size_t contourCount = 0;
    std::size_t totalContourVertices = 0;
    std::vector<double> coords;  // Exact (x,y,z) / (heightM, count, x, y...) check

    bool operator==(const TerrainFingerprint& other) const noexcept {
        return hash == other.hash &&
               spotCount == other.spotCount &&
               contourCount == other.contourCount &&
               totalContourVertices == other.totalContourVertices &&
               coords == other.coords;
    }

    static std::uint64_t mixHash(std::uint64_t h, double v) noexcept {
        // Canonicalize -0.0 to +0.0 before bit mixing.
        if (v == 0.0) {
            v = 0.0;
        }
        std::uint64_t bits = 0;
        const char* src = reinterpret_cast<const char*>(&v);
        char* dst = reinterpret_cast<char*>(&bits);
        for (std::size_t i = 0; i < sizeof(bits); ++i) {
            dst[i] = src[i];
        }
        h ^= bits + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    }

    static TerrainFingerprint compute(const Project& project) {
        TerrainFingerprint fp;
        fp.hash = 14695981039346656037ULL;
        for (const auto& [uid, ent] : project.entities) {
            if (const auto* spot = std::get_if<SpotHeightEntity>(&ent)) {
                if (!isFinitePoint(spot->position) || !isFiniteDouble(spot->heightM)) {
                    continue;
                }
                ++fp.spotCount;
                fp.hash ^= static_cast<std::uint64_t>(uid) + 0x9e3779b97f4a7c15ULL +
                           (fp.hash << 6) + (fp.hash >> 2);
                fp.hash = mixHash(fp.hash, 1.0);
                fp.hash = mixHash(fp.hash, spot->position.x);
                fp.hash = mixHash(fp.hash, spot->position.y);
                fp.hash = mixHash(fp.hash, spot->heightM);
                fp.coords.push_back(1.0);
                fp.coords.push_back(spot->position.x);
                fp.coords.push_back(spot->position.y);
                fp.coords.push_back(spot->heightM);
            } else if (const auto* contour = std::get_if<ContourEntity>(&ent)) {
                if (!isFiniteDouble(contour->heightM) || contour->vertices.size() < 2) {
                    continue;
                }
                ++fp.contourCount;
                fp.totalContourVertices += contour->vertices.size();
                fp.hash ^= static_cast<std::uint64_t>(uid) + 0x9e3779b97f4a7c15ULL +
                           (fp.hash << 6) + (fp.hash >> 2);
                fp.hash = mixHash(fp.hash, 2.0);
                fp.hash = mixHash(fp.hash, static_cast<double>(contour->vertices.size()));
                fp.hash = mixHash(fp.hash, contour->heightM);
                fp.coords.push_back(2.0);
                fp.coords.push_back(static_cast<double>(contour->vertices.size()));
                fp.coords.push_back(contour->heightM);
                for (const Point2D& v : contour->vertices) {
                    fp.hash = mixHash(fp.hash, v.x);
                    fp.hash = mixHash(fp.hash, v.y);
                    fp.coords.push_back(v.x);
                    fp.coords.push_back(v.y);
                }
            }
        }
        return fp;
    }
};

class TerrainTin {
public:
    bool hasAnyFeatures = false;
    bool hasValidTriangulation = false;

    static TerrainTin build(const Project& project) {
        TerrainTin tin;

        struct AccumVertex {
            double x = 0.0;
            double y = 0.0;
            double zSum = 0.0;
            int count = 0;
        };
        std::vector<AccumVertex> rawVertices;

        // Spatial hash bucket for O(1) amortized vertex merging within kVertexMergeTol.
        constexpr double kMergeCellSize = 1e-3;  // >> kVertexMergeTol (1e-6)
        std::unordered_map<GridCellKey, std::vector<int>, GridCellKeyHash> mergeGrid;
        auto addOrMergeVertex = [&](const Point2D& pt, double z) -> int {
            if (std::abs(pt.x) < 1e12 && std::abs(pt.y) < 1e12) {
                const std::int64_t cx = static_cast<std::int64_t>(std::floor(pt.x / kMergeCellSize));
                const std::int64_t cy = static_cast<std::int64_t>(std::floor(pt.y / kMergeCellSize));
                for (std::int64_t dy = -1; dy <= 1; ++dy) {
                    for (std::int64_t dx = -1; dx <= 1; ++dx) {
                        auto it = mergeGrid.find(GridCellKey{cx + dx, cy + dy});
                        if (it == mergeGrid.end()) {
                            continue;
                        }
                        for (int idx : it->second) {
                            const auto& rv = rawVertices[static_cast<std::size_t>(idx)];
                            if (std::hypot(rv.x - pt.x, rv.y - pt.y) <= kVertexMergeTol) {
                                auto& mut = rawVertices[static_cast<std::size_t>(idx)];
                                mut.zSum += z;
                                mut.count += 1;
                                return idx;
                            }
                        }
                    }
                }
                const int newIdx = static_cast<int>(rawVertices.size());
                rawVertices.push_back(AccumVertex{pt.x, pt.y, z, 1});
                mergeGrid[GridCellKey{cx, cy}].push_back(newIdx);
                return newIdx;
            }
            for (std::size_t i = 0; i < rawVertices.size(); ++i) {
                if (std::hypot(rawVertices[i].x - pt.x, rawVertices[i].y - pt.y) <= kVertexMergeTol) {
                    rawVertices[i].zSum += z;
                    rawVertices[i].count += 1;
                    return static_cast<int>(i);
                }
            }
            rawVertices.push_back(AccumVertex{pt.x, pt.y, z, 1});
            return static_cast<int>(rawVertices.size() - 1);
        };

        std::vector<std::pair<int, int>> rawConstraints;

        for (const auto& [_, ent] : project.entities) {
            if (const auto* spot = std::get_if<SpotHeightEntity>(&ent)) {
                if (isFinitePoint(spot->position) && isFiniteDouble(spot->heightM)) {
                    tin.hasAnyFeatures = true;
                    addOrMergeVertex(spot->position, spot->heightM);
                }
            } else if (const auto* contour = std::get_if<ContourEntity>(&ent)) {
                if (!isFiniteDouble(contour->heightM) || contour->vertices.size() < 2) {
                    continue;
                }
                int prevIdx = -1;
                for (const Point2D& v : contour->vertices) {
                    if (!isFinitePoint(v)) {
                        prevIdx = -1;
                        continue;
                    }
                    tin.hasAnyFeatures = true;
                    const int idx = addOrMergeVertex(v, contour->heightM);
                    if (prevIdx >= 0 && prevIdx != idx) {
                        rawConstraints.emplace_back(prevIdx, idx);
                    }
                    prevIdx = idx;
                }
            }
        }

        if (!tin.hasAnyFeatures || rawVertices.empty()) {
            return tin;
        }

        tin.worldVertices_.reserve(rawVertices.size());
        double minX = rawVertices[0].x;
        double maxX = minX;
        double minY = rawVertices[0].y;
        double maxY = minY;
        for (const auto& rv : rawVertices) {
            minX = std::min(minX, rv.x);
            maxX = std::max(maxX, rv.x);
            minY = std::min(minY, rv.y);
            maxY = std::max(maxY, rv.y);
            tin.worldVertices_.push_back(Point3D{rv.x, rv.y, rv.zSum / static_cast<double>(rv.count)});
        }

        // Deduplicate raw constraint edges.
        std::set<TinEdge> constraintSet;
        for (const auto& [u, v] : rawConstraints) {
            if (u != v) {
                constraintSet.insert(TinEdge(u, v));
            }
        }

        // Split constraint segments at proper intersections using a spatial grid.
        std::vector<TinEdge> workEdges(constraintSet.begin(), constraintSet.end());
        if (!workEdges.empty()) {
            const int gDim = std::clamp(
                static_cast<int>(std::sqrt(static_cast<double>(workEdges.size()))), 4, 128);
            UniformGridIndex edgeBuildGrid;
            edgeBuildGrid.init(minX - 1.0, minY - 1.0, maxX + 1.0, maxY + 1.0, gDim, gDim);

            auto insertEdgeIntoGrid = [&](int eIdx) {
                const TinEdge& e = workEdges[static_cast<std::size_t>(eIdx)];
                const auto& va = tin.worldVertices_[static_cast<std::size_t>(e.a)];
                const auto& vb = tin.worldVertices_[static_cast<std::size_t>(e.b)];
                edgeBuildGrid.insertBbox(
                    eIdx,
                    std::min(va.x, vb.x) - kVertexMergeTol,
                    std::min(va.y, vb.y) - kVertexMergeTol,
                    std::max(va.x, vb.x) + kVertexMergeTol,
                    std::max(va.y, vb.y) + kVertexMergeTol);
            };
            for (std::size_t i = 0; i < workEdges.size(); ++i) {
                insertEdgeIntoGrid(static_cast<int>(i));
            }

            std::vector<int> candidates;
            std::vector<int> stamp(workEdges.size(), 0);
            int curStamp = 0;
            for (std::size_t i = 0; i < workEdges.size(); ++i) {
                ++curStamp;
                candidates.clear();
                const TinEdge& e1Init = workEdges[i];
                const auto& v1a = tin.worldVertices_[static_cast<std::size_t>(e1Init.a)];
                const auto& v1b = tin.worldVertices_[static_cast<std::size_t>(e1Init.b)];
                edgeBuildGrid.visitBbox(
                    std::min(v1a.x, v1b.x) - kVertexMergeTol,
                    std::min(v1a.y, v1b.y) - kVertexMergeTol,
                    std::max(v1a.x, v1b.x) + kVertexMergeTol,
                    std::max(v1a.y, v1b.y) + kVertexMergeTol,
                    [&](int j) {
                        if (j > static_cast<int>(i) &&
                            static_cast<std::size_t>(j) < stamp.size() &&
                            stamp[static_cast<std::size_t>(j)] != curStamp) {
                            stamp[static_cast<std::size_t>(j)] = curStamp;
                            candidates.push_back(j);
                        }
                    });
                for (int j : candidates) {
                    const TinEdge& e1 = workEdges[i];
                    const TinEdge& e2 = workEdges[static_cast<std::size_t>(j)];
                    if (e1.a == e2.a || e1.a == e2.b || e1.b == e2.a || e1.b == e2.b) {
                        continue;
                    }
                    const Point2D a{tin.worldVertices_[e1.a].x, tin.worldVertices_[e1.a].y};
                    const Point2D b{tin.worldVertices_[e1.b].x, tin.worldVertices_[e1.b].y};
                    const Point2D c{tin.worldVertices_[e2.a].x, tin.worldVertices_[e2.a].y};
                    const Point2D d{tin.worldVertices_[e2.b].x, tin.worldVertices_[e2.b].y};
                    if (std::max(a.x, b.x) < std::min(c.x, d.x) - kVertexMergeTol ||
                        std::max(c.x, d.x) < std::min(a.x, b.x) - kVertexMergeTol ||
                        std::max(a.y, b.y) < std::min(c.y, d.y) - kVertexMergeTol ||
                        std::max(c.y, d.y) < std::min(a.y, b.y) - kVertexMergeTol) {
                        continue;
                    }
                    if (segmentsProperlyCross(a, b, c, d, 1e-8)) {
                        const double dx1 = b.x - a.x;
                        const double dy1 = b.y - a.y;
                        const double dx2 = d.x - c.x;
                        const double dy2 = d.y - c.y;
                        const double denom = dx1 * dy2 - dy1 * dx2;
                        if (std::abs(denom) <= 1e-18) {
                            continue;
                        }
                        const double t1 = ((c.x - a.x) * dy2 - (c.y - a.y) * dx2) / denom;
                        const double t2 = ((c.x - a.x) * dy1 - (c.y - a.y) * dx1) / denom;
                        const Point2D ix{a.x + t1 * dx1, a.y + t1 * dy1};
                        const double z1 = tin.worldVertices_[e1.a].z +
                                          t1 * (tin.worldVertices_[e1.b].z - tin.worldVertices_[e1.a].z);
                        const double z2 = tin.worldVertices_[e2.a].z +
                                          t2 * (tin.worldVertices_[e2.b].z - tin.worldVertices_[e2.a].z);
                        const double zAvg = 0.5 * (z1 + z2);

                        int ixIdx = -1;
                        for (int k : {e1.a, e1.b, e2.a, e2.b}) {
                            if (std::hypot(tin.worldVertices_[k].x - ix.x,
                                           tin.worldVertices_[k].y - ix.y) <= kVertexMergeTol) {
                                ixIdx = k;
                                break;
                            }
                        }
                        if (ixIdx < 0) {
                            ixIdx = addOrMergeVertex(ix, zAvg);
                            if (static_cast<std::size_t>(ixIdx) >= tin.worldVertices_.size()) {
                                tin.worldVertices_.push_back(Point3D{ix.x, ix.y, zAvg});
                            }
                        }
                        const int e1a = e1.a;
                        const int e1b = e1.b;
                        const int e2a = e2.a;
                        const int e2b = e2.b;
                        workEdges[i] = TinEdge(e1a, ixIdx);
                        workEdges[static_cast<std::size_t>(j)] = TinEdge(e2a, ixIdx);
                        if (ixIdx != e1b) {
                            const int ni = static_cast<int>(workEdges.size());
                            workEdges.emplace_back(ixIdx, e1b);
                            stamp.push_back(0);
                            insertEdgeIntoGrid(ni);
                        }
                        if (ixIdx != e2b) {
                            const int ni = static_cast<int>(workEdges.size());
                            workEdges.emplace_back(ixIdx, e2b);
                            stamp.push_back(0);
                            insertEdgeIntoGrid(ni);
                        }
                    }
                }
            }
        }

        // Spatial grid for vertex lookup (used for edge splitting and sample()).
        const int vGridDim = std::clamp(
            static_cast<int>(std::sqrt(static_cast<double>(tin.worldVertices_.size()))), 4, 128);
        tin.vertGrid_.init(minX - 1e-3, minY - 1e-3, maxX + 1e-3, maxY + 1e-3,
                           vGridDim, vGridDim);
        for (std::size_t k = 0; k < tin.worldVertices_.size(); ++k) {
            const auto& vk = tin.worldVertices_[k];
            tin.vertGrid_.insertPoint(static_cast<int>(k), vk.x, vk.y);
        }

        // Split any constraint segment that passes through an existing vertex (via vertGrid_).
        std::set<TinEdge> finalConstraints;
        for (const auto& edge : workEdges) {
            if (edge.a == edge.b) {
                continue;
            }
            const Point2D a{tin.worldVertices_[edge.a].x, tin.worldVertices_[edge.a].y};
            const Point2D b{tin.worldVertices_[edge.b].x, tin.worldVertices_[edge.b].y};
            const double qMinX = std::min(a.x, b.x) - kSegmentMatchTol;
            const double qMaxX = std::max(a.x, b.x) + kSegmentMatchTol;
            const double qMinY = std::min(a.y, b.y) - kSegmentMatchTol;
            const double qMaxY = std::max(a.y, b.y) + kSegmentMatchTol;

            std::vector<std::pair<double, int>> splits;
            splits.emplace_back(0.0, edge.a);
            splits.emplace_back(1.0, edge.b);

            tin.vertGrid_.visitBbox(qMinX, qMinY, qMaxX, qMaxY, [&](int ki) {
                if (ki == edge.a || ki == edge.b) {
                    return;
                }
                const auto& vk = tin.worldVertices_[static_cast<std::size_t>(ki)];
                if (vk.x < qMinX || vk.x > qMaxX || vk.y < qMinY || vk.y > qMaxY) {
                    return;
                }
                const auto proj = projectOntoSegment(Point2D{vk.x, vk.y}, a, b);
                if (proj.distance <= kSegmentMatchTol && proj.t > 1e-8 && proj.t < 1.0 - 1e-8) {
                    splits.emplace_back(proj.t, ki);
                }
            });
            std::sort(splits.begin(), splits.end());
            for (std::size_t s = 0; s + 1 < splits.size(); ++s) {
                if (splits[s].second != splits[s + 1].second) {
                    finalConstraints.insert(TinEdge(splits[s].second, splits[s + 1].second));
                }
            }
        }
        tin.constraintEdges_.assign(finalConstraints.begin(), finalConstraints.end());

        // Build constraint edge spatial grid for O(1) sample() exact-segment match.
        if (!tin.constraintEdges_.empty()) {
            const int eDim = std::clamp(
                static_cast<int>(std::sqrt(static_cast<double>(tin.constraintEdges_.size()))), 4, 128);
            tin.edgeGrid_.init(minX - 1e-3, minY - 1e-3, maxX + 1e-3, maxY + 1e-3, eDim, eDim);
            for (std::size_t i = 0; i < tin.constraintEdges_.size(); ++i) {
                const TinEdge& ce = tin.constraintEdges_[i];
                const auto& va = tin.worldVertices_[static_cast<std::size_t>(ce.a)];
                const auto& vb = tin.worldVertices_[static_cast<std::size_t>(ce.b)];
                tin.edgeGrid_.insertBbox(
                    static_cast<int>(i),
                    std::min(va.x, vb.x) - kSegmentMatchTol,
                    std::min(va.y, vb.y) - kSegmentMatchTol,
                    std::max(va.x, vb.x) + kSegmentMatchTol,
                    std::max(va.y, vb.y) + kSegmentMatchTol);
            }
        }

        // Need >= 3 non-collinear vertices to form a 2D triangulation.
        const std::size_t numReal = tin.worldVertices_.size();
        if (numReal < 3) {
            return tin;
        }

        // Check collinearity by testing perpendicular distance to line through farthest axis pair.
        int idxA = 0;
        int idxB = 0;
        double bestDistSq = -1.0;
        for (std::size_t i = 0; i < numReal; ++i) {
            const Point2D p{tin.worldVertices_[i].x, tin.worldVertices_[i].y};
            const Point2D p0{tin.worldVertices_[0].x, tin.worldVertices_[0].y};
            const double d2 = distSq2D(p0, p);
            if (d2 > bestDistSq) {
                bestDistSq = d2;
                idxA = static_cast<int>(i);
            }
        }
        bestDistSq = -1.0;
        for (std::size_t i = 0; i < numReal; ++i) {
            const Point2D p{tin.worldVertices_[i].x, tin.worldVertices_[i].y};
            const Point2D pA{tin.worldVertices_[idxA].x, tin.worldVertices_[idxA].y};
            const double d2 = distSq2D(pA, p);
            if (d2 > bestDistSq) {
                bestDistSq = d2;
                idxB = static_cast<int>(i);
            }
        }
        bool nonCollinear = false;
        const Point2D pA{tin.worldVertices_[idxA].x, tin.worldVertices_[idxA].y};
        const Point2D pB{tin.worldVertices_[idxB].x, tin.worldVertices_[idxB].y};
        for (std::size_t i = 0; i < numReal; ++i) {
            const Point2D p{tin.worldVertices_[i].x, tin.worldVertices_[i].y};
            if (perpendicularDistance(p, pA, pB) > kGeomEps) {
                nonCollinear = true;
                break;
            }
        }
        if (!nonCollinear) {
            return tin;
        }

        tin.originX_ = 0.5 * (minX + maxX);
        tin.originY_ = 0.5 * (minY + maxY);
        const double dMax = std::max({maxX - minX, maxY - minY, 1.0});

        std::vector<TinVertex> pts;
        pts.reserve(numReal + 3);
        for (const auto& v : tin.worldVertices_) {
            pts.push_back(TinVertex{v.x - tin.originX_, v.y - tin.originY_, v.z});
        }

        // Add super-triangle vertices in CCW order.
        const int s0 = static_cast<int>(numReal);
        const int s1 = static_cast<int>(numReal) + 1;
        const int s2 = static_cast<int>(numReal) + 2;
        pts.push_back(TinVertex{-20.0 * dMax, -10.0 * dMax, 0.0});
        pts.push_back(TinVertex{20.0 * dMax, -10.0 * dMax, 0.0});
        pts.push_back(TinVertex{0.0, 20.0 * dMax, 0.0});

        std::vector<BwTriangle> tris;
        tris.reserve(numReal * 2 + 16);
        tris.push_back(BwTriangle{{s0, s1, s2}, {-1, -1, -1}, true});
        std::vector<int> freeList;
        std::vector<int> vertexTri(pts.size(), -1);
        vertexTri[static_cast<std::size_t>(s0)] = 0;
        vertexTri[static_cast<std::size_t>(s1)] = 0;
        vertexTri[static_cast<std::size_t>(s2)] = 0;

        auto allocTri = [&](int v0, int v1, int v2) -> int {
            int idx = -1;
            if (!freeList.empty()) {
                idx = freeList.back();
                freeList.pop_back();
                tris[static_cast<std::size_t>(idx)] = BwTriangle{{v0, v1, v2}, {-1, -1, -1}, true};
            } else {
                idx = static_cast<int>(tris.size());
                tris.push_back(BwTriangle{{v0, v1, v2}, {-1, -1, -1}, true});
            }
            return idx;
        };

        auto setNeighborAcrossEdge = [&](int targetTri, int u, int v, int newNb) {
            if (targetTri < 0) {
                return;
            }
            const int slot = findEdgeSlot(tris[static_cast<std::size_t>(targetTri)], u, v);
            if (slot >= 0) {
                tris[static_cast<std::size_t>(targetTri)].adj[slot] = newNb;
            }
        };

        // Spatial hint grid for O(1) walking-locate starting triangle.
        constexpr int kHintDim = 64;
        std::vector<int> hintGrid(static_cast<std::size_t>(kHintDim * kHintDim), 0);
        const double hSpanX = std::max(maxX - minX, 1e-6);
        const double hSpanY = std::max(maxY - minY, 1e-6);
        const double hMinX = minX - tin.originX_;
        const double hMinY = minY - tin.originY_;
        auto hintCell = [&](const TinVertex& p) -> std::size_t {
            const int c = std::clamp(
                static_cast<int>(std::floor((p.x - hMinX) / hSpanX * kHintDim)), 0, kHintDim - 1);
            const int r = std::clamp(
                static_cast<int>(std::floor((p.y - hMinY) / hSpanY * kHintDim)), 0, kHintDim - 1);
            return static_cast<std::size_t>(r * kHintDim + c);
        };

        int lastAliveTri = 0;

        auto locateTriangle = [&](const TinVertex& p) -> int {
            int cur = hintGrid[hintCell(p)];
            if (cur < 0 || cur >= static_cast<int>(tris.size()) ||
                !tris[static_cast<std::size_t>(cur)].alive) {
                cur = lastAliveTri;
            }
            if (cur < 0 || cur >= static_cast<int>(tris.size()) ||
                !tris[static_cast<std::size_t>(cur)].alive) {
                for (std::size_t i = 0; i < tris.size(); ++i) {
                    if (tris[i].alive) {
                        cur = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (cur < 0) {
                return -1;
            }
            int prev = -1;
            const std::size_t maxWalk = std::min<std::size_t>(tris.size() + 16, 4096);
            for (std::size_t step = 0; step < maxWalk; ++step) {
                const BwTriangle& t = tris[static_cast<std::size_t>(cur)];
                if (!t.alive) {
                    break;
                }
                int bestEdge = -1;
                double worstO = 0.0;
                for (int e = 0; e < 3; ++e) {
                    const int u = t.v[e];
                    const int w = t.v[(e + 1) % 3];
                    const double o = orient2d(pts[u], pts[w], p);
                    if (o < worstO && t.adj[e] >= 0 && t.adj[e] != prev) {
                        worstO = o;
                        bestEdge = e;
                    }
                }
                if (bestEdge < 0) {
                    // Check if p is strictly inside (not missing due to prev bounce).
                    bool allOk = true;
                    for (int e = 0; e < 3; ++e) {
                        const int u = t.v[e];
                        const int w = t.v[(e + 1) % 3];
                        if (orient2d(pts[u], pts[w], p) < -1e-12 * dMax) {
                            allOk = false;
                            break;
                        }
                    }
                    if (allOk) {
                        return cur;
                    }
                    break;
                }
                prev = cur;
                cur = t.adj[bestEdge];
            }
            // Safe fallback linear scan if walk cycled due to degeneracy.
            for (std::size_t i = 0; i < tris.size(); ++i) {
                const BwTriangle& t = tris[i];
                if (!t.alive) {
                    continue;
                }
                if (orient2d(pts[t.v[0]], pts[t.v[1]], p) >= -1e-12 * dMax &&
                    orient2d(pts[t.v[1]], pts[t.v[2]], p) >= -1e-12 * dMax &&
                    orient2d(pts[t.v[2]], pts[t.v[0]], p) >= -1e-12 * dMax) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };

        // Deterministic shuffled insertion order for O(N log N) expected walk & cavity cost.
        std::vector<int> insertOrder(numReal);
        for (std::size_t i = 0; i < numReal; ++i) {
            insertOrder[i] = static_cast<int>(i);
        }
        std::uint64_t rng = 0x9E3779B97F4A7C15ULL;
        for (std::size_t i = numReal - 1; i > 0; --i) {
            rng ^= rng << 13;
            rng ^= rng >> 7;
            rng ^= rng << 17;
            const std::size_t j = rng % (i + 1);
            std::swap(insertOrder[i], insertOrder[j]);
        }

        // Bowyer-Watson incremental insertion with adjacency cavity BFS.
        std::vector<int> badStamp;
        int curBadStamp = 0;
        std::vector<int> badList;
        std::vector<int> bfsQueue;
        struct BoundaryEdge {
            int u;
            int w;
            int outerNb;
        };
        std::vector<BoundaryEdge> boundary;
        std::unordered_map<int, int> edgeOut;
        std::unordered_map<int, int> edgeIn;

        for (int pIdx : insertOrder) {
            const TinVertex& p = pts[static_cast<std::size_t>(pIdx)];
            const int seed = locateTriangle(p);
            if (seed < 0) {
                continue;
            }

            if (badStamp.size() < tris.size()) {
                badStamp.resize(tris.size(), 0);
            }
            ++curBadStamp;
            badList.clear();
            bfsQueue.clear();
            boundary.clear();

            auto tryMarkBad = [&](int tIdx) {
                if (tIdx < 0 || !tris[static_cast<std::size_t>(tIdx)].alive) {
                    return;
                }
                if (static_cast<std::size_t>(tIdx) >= badStamp.size()) {
                    badStamp.resize(static_cast<std::size_t>(tIdx) + 1, 0);
                }
                if (badStamp[static_cast<std::size_t>(tIdx)] == curBadStamp) {
                    return;
                }
                const BwTriangle& t = tris[static_cast<std::size_t>(tIdx)];
                if (inCircleCCW(pts[t.v[0]], pts[t.v[1]], pts[t.v[2]], p)) {
                    badStamp[static_cast<std::size_t>(tIdx)] = curBadStamp;
                    badList.push_back(tIdx);
                    bfsQueue.push_back(tIdx);
                }
            };

            tryMarkBad(seed);
            if (badList.empty()) {
                for (int e = 0; e < 3; ++e) {
                    tryMarkBad(tris[static_cast<std::size_t>(seed)].adj[e]);
                }
            }
            if (badList.empty()) {
                continue;
            }

            std::size_t qHead = 0;
            while (qHead < bfsQueue.size()) {
                const int tIdx = bfsQueue[qHead++];
                const BwTriangle& t = tris[static_cast<std::size_t>(tIdx)];
                for (int e = 0; e < 3; ++e) {
                    const int nb = t.adj[e];
                    if (nb >= 0 && tris[static_cast<std::size_t>(nb)].alive &&
                        (static_cast<std::size_t>(nb) >= badStamp.size() ||
                         badStamp[static_cast<std::size_t>(nb)] != curBadStamp)) {
                        tryMarkBad(nb);
                    }
                }
            }

            // Extract oriented cavity boundary edges.
            for (int tIdx : badList) {
                const BwTriangle& t = tris[static_cast<std::size_t>(tIdx)];
                for (int e = 0; e < 3; ++e) {
                    const int nb = t.adj[e];
                    const bool nbIsBad =
                        (nb >= 0 && static_cast<std::size_t>(nb) < badStamp.size() &&
                         badStamp[static_cast<std::size_t>(nb)] == curBadStamp);
                    if (!nbIsBad) {
                        boundary.push_back(BoundaryEdge{t.v[e], t.v[(e + 1) % 3], nb});
                    }
                }
            }

            // Verify strict CCW boundary star-shape before mutating triangulation.
            bool validCavity = !boundary.empty();
            for (const auto& be : boundary) {
                if (orient2d(pts[be.u], pts[be.w], p) <= 0.0) {
                    validCavity = false;
                    break;
                }
            }
            if (!validCavity) {
                continue;
            }

            // Delete bad triangles.
            for (int tIdx : badList) {
                tris[static_cast<std::size_t>(tIdx)].alive = false;
                freeList.push_back(tIdx);
            }

            // Re-triangulate cavity and stitch adjacencies in O(|boundary|).
            edgeOut.clear();
            edgeIn.clear();
            int sampleNewTri = -1;
            for (const auto& be : boundary) {
                const int nt = allocTri(be.u, be.w, pIdx);
                sampleNewTri = nt;
                tris[static_cast<std::size_t>(nt)].adj[0] = be.outerNb;
                if (be.outerNb >= 0) {
                    setNeighborAcrossEdge(be.outerNb, be.w, be.u, nt);
                }
                edgeIn[be.u] = nt;   // edge 2 is (pIdx, u)
                edgeOut[be.w] = nt;  // edge 1 is (w, pIdx)
                vertexTri[static_cast<std::size_t>(be.u)] = nt;
                vertexTri[static_cast<std::size_t>(be.w)] = nt;
                vertexTri[static_cast<std::size_t>(pIdx)] = nt;
            }
            for (const auto& be : boundary) {
                const auto itOut = edgeOut.find(be.u);
                const auto itIn = edgeIn.find(be.u);
                if (itOut != edgeOut.end() && itIn != edgeIn.end()) {
                    tris[static_cast<std::size_t>(itOut->second)].adj[1] = itIn->second;
                    tris[static_cast<std::size_t>(itIn->second)].adj[2] = itOut->second;
                }
            }
            if (sampleNewTri >= 0) {
                lastAliveTri = sampleNewTri;
                hintGrid[hintCell(p)] = sampleNewTri;
            }
        }

        // Adjacency-accelerated constraint edge recovery via edge flipping.
        auto findAliveTriForVertex = [&](int v) -> int {
            const int hint = vertexTri[static_cast<std::size_t>(v)];
            if (hint >= 0 && hint < static_cast<int>(tris.size()) &&
                tris[static_cast<std::size_t>(hint)].alive) {
                const BwTriangle& t = tris[static_cast<std::size_t>(hint)];
                if (t.v[0] == v || t.v[1] == v || t.v[2] == v) {
                    return hint;
                }
            }
            for (std::size_t i = 0; i < tris.size(); ++i) {
                if (tris[i].alive &&
                    (tris[i].v[0] == v || tris[i].v[1] == v || tris[i].v[2] == v)) {
                    vertexTri[static_cast<std::size_t>(v)] = static_cast<int>(i);
                    return static_cast<int>(i);
                }
            }
            return -1;
        };

        auto findTrianglesSharingEdge = [&](int a, int b) -> std::pair<int, int> {
            const int start = findAliveTriForVertex(a);
            if (start < 0) {
                return {-1, -1};
            }
            std::vector<int> q;
            std::unordered_set<int> seen;
            q.push_back(start);
            seen.insert(start);
            int t1 = -1;
            int t2 = -1;
            for (std::size_t qi = 0; qi < q.size(); ++qi) {
                const int ti = q[qi];
                const BwTriangle& t = tris[static_cast<std::size_t>(ti)];
                if (!t.alive) {
                    continue;
                }
                if (findEdgeSlot(t, a, b) >= 0) {
                    if (t1 < 0) {
                        t1 = ti;
                    } else {
                        t2 = ti;
                        break;
                    }
                }
                for (int e = 0; e < 3; ++e) {
                    const int nb = t.adj[e];
                    if (nb >= 0 && tris[static_cast<std::size_t>(nb)].alive &&
                        !seen.contains(nb)) {
                        const BwTriangle& nt = tris[static_cast<std::size_t>(nb)];
                        if (nt.v[0] == a || nt.v[1] == a || nt.v[2] == a) {
                            seen.insert(nb);
                            q.push_back(nb);
                        }
                    }
                }
            }
            return {t1, t2};
        };

        auto edgeExists = [&](int a, int b) -> bool {
            return findTrianglesSharingEdge(a, b).first >= 0;
        };

        auto flipEdge = [&](int t1Idx, int t2Idx, int a, int b) -> std::pair<int, int> {
            const BwTriangle old1 = tris[static_cast<std::size_t>(t1Idx)];
            const BwTriangle old2 = tris[static_cast<std::size_t>(t2Idx)];
            const int c = oppositeVertexBw(old1, a, b);
            const int d = oppositeVertexBw(old2, a, b);
            if (c < 0 || d < 0 || c == d) {
                return {-1, -1};
            }
            const auto findNb = [](const BwTriangle& t, int u, int w) -> int {
                const int slot = findEdgeSlot(t, u, w);
                return slot >= 0 ? t.adj[slot] : -1;
            };
            const int nBC = findNb(old1, b, c);
            const int nCA = findNb(old1, c, a);
            const int nAD = findNb(old2, a, d);
            const int nDB = findNb(old2, d, b);

            BwTriangle nt1{{c, d, b}, {-1, -1, -1}, true};
            if (orient2d(pts[nt1.v[0]], pts[nt1.v[1]], pts[nt1.v[2]]) < 0.0) {
                std::swap(nt1.v[1], nt1.v[2]);
            }
            BwTriangle nt2{{d, c, a}, {-1, -1, -1}, true};
            if (orient2d(pts[nt2.v[0]], pts[nt2.v[1]], pts[nt2.v[2]]) < 0.0) {
                std::swap(nt2.v[1], nt2.v[2]);
            }
            tris[static_cast<std::size_t>(t1Idx)] = nt1;
            tris[static_cast<std::size_t>(t2Idx)] = nt2;

            // Wire internal shared edge (c, d) and 4 outer edges.
            setNeighborAcrossEdge(t1Idx, c, d, t2Idx);
            setNeighborAcrossEdge(t2Idx, c, d, t1Idx);
            setNeighborAcrossEdge(t1Idx, b, c, nBC);
            setNeighborAcrossEdge(nBC, b, c, t1Idx);
            setNeighborAcrossEdge(t1Idx, d, b, nDB);
            setNeighborAcrossEdge(nDB, d, b, t1Idx);
            setNeighborAcrossEdge(t2Idx, c, a, nCA);
            setNeighborAcrossEdge(nCA, c, a, t2Idx);
            setNeighborAcrossEdge(t2Idx, a, d, nAD);
            setNeighborAcrossEdge(nAD, a, d, t2Idx);

            vertexTri[static_cast<std::size_t>(c)] = t1Idx;
            vertexTri[static_cast<std::size_t>(d)] = t1Idx;
            vertexTri[static_cast<std::size_t>(b)] = t1Idx;
            vertexTri[static_cast<std::size_t>(a)] = t2Idx;
            return {c, d};
        };

        auto isStrictlyConvexQuad = [&](int a, int b, int c, int d) -> bool {
            const double o1 = orient2d(pts[c], pts[d], pts[a]);
            const double o2 = orient2d(pts[c], pts[d], pts[b]);
            const double o3 = orient2d(pts[a], pts[b], pts[c]);
            const double o4 = orient2d(pts[a], pts[b], pts[d]);
            return ((o1 > 0.0 && o2 < 0.0) || (o1 < 0.0 && o2 > 0.0)) &&
                   ((o3 > 0.0 && o4 < 0.0) || (o3 < 0.0 && o4 > 0.0));
        };

        for (const TinEdge& ce : tin.constraintEdges_) {
            if (edgeExists(ce.a, ce.b)) {
                continue;
            }

            // Walk from ce.a along segment ce.a -> ce.b to collect crossing edges in O(k).
            std::queue<TinEdge> crossing;
            std::unordered_set<TinEdge, TinEdgeHash> seenCrossing;
            const int startTri = findAliveTriForVertex(ce.a);
            if (startTri >= 0) {
                std::vector<int> fanQ;
                std::unordered_set<int> fanSeen;
                fanQ.push_back(startTri);
                fanSeen.insert(startTri);
                int curWalkTri = -1;
                int curCrossU = -1;
                int curCrossW = -1;
                for (std::size_t qi = 0; qi < fanQ.size(); ++qi) {
                    const int ti = fanQ[qi];
                    const BwTriangle& t = tris[static_cast<std::size_t>(ti)];
                    for (int e = 0; e < 3; ++e) {
                        const int u = t.v[e];
                        const int w = t.v[(e + 1) % 3];
                        if (u != ce.a && w != ce.a &&
                            edgesProperlyCrossTin(pts[ce.a], pts[ce.b], pts[u], pts[w])) {
                            curWalkTri = ti;
                            curCrossU = u;
                            curCrossW = w;
                            break;
                        }
                    }
                    if (curWalkTri >= 0) {
                        break;
                    }
                    for (int e = 0; e < 3; ++e) {
                        const int nb = t.adj[e];
                        if (nb >= 0 && tris[static_cast<std::size_t>(nb)].alive &&
                            !fanSeen.contains(nb)) {
                            const BwTriangle& nt = tris[static_cast<std::size_t>(nb)];
                            if (nt.v[0] == ce.a || nt.v[1] == ce.a || nt.v[2] == ce.a) {
                                fanSeen.insert(nb);
                                fanQ.push_back(nb);
                            }
                        }
                    }
                }

                std::unordered_set<int> walkedTris;
                while (curWalkTri >= 0 && !walkedTris.contains(curWalkTri)) {
                    walkedTris.insert(curWalkTri);
                    const TinEdge cand(curCrossU, curCrossW);
                    if (seenCrossing.insert(cand).second) {
                        crossing.push(cand);
                    }
                    const int slot = findEdgeSlot(tris[static_cast<std::size_t>(curWalkTri)],
                                                  curCrossU, curCrossW);
                    if (slot < 0) {
                        break;
                    }
                    const int nextTri = tris[static_cast<std::size_t>(curWalkTri)].adj[slot];
                    if (nextTri < 0 || !tris[static_cast<std::size_t>(nextTri)].alive) {
                        break;
                    }
                    const BwTriangle& nt = tris[static_cast<std::size_t>(nextTri)];
                    if (nt.v[0] == ce.b || nt.v[1] == ce.b || nt.v[2] == ce.b) {
                        break;
                    }
                    curWalkTri = -1;
                    for (int e = 0; e < 3; ++e) {
                        const int u = nt.v[e];
                        const int w = nt.v[(e + 1) % 3];
                        if (TinEdge(u, w) == cand) {
                            continue;
                        }
                        if (edgesProperlyCrossTin(pts[ce.a], pts[ce.b], pts[u], pts[w])) {
                            curWalkTri = nextTri;
                            curCrossU = u;
                            curCrossW = w;
                            break;
                        }
                    }
                }
            }

            std::vector<TinEdge> newlyCreated;
            const std::size_t maxFlipSteps = std::max<std::size_t>(crossing.size() * crossing.size() + 64, 128);
            std::size_t steps = 0;

            while (!crossing.empty() && steps < maxFlipSteps) {
                ++steps;
                const TinEdge e = crossing.front();
                crossing.pop();

                const auto [t1, t2] = findTrianglesSharingEdge(e.a, e.b);
                if (t1 < 0 || t2 < 0) {
                    continue;
                }
                const int c = oppositeVertexBw(tris[static_cast<std::size_t>(t1)], e.a, e.b);
                const int d = oppositeVertexBw(tris[static_cast<std::size_t>(t2)], e.a, e.b);
                if (c < 0 || d < 0 || !isStrictlyConvexQuad(e.a, e.b, c, d)) {
                    crossing.push(e);
                    continue;
                }

                const auto [nc, nd] = flipEdge(t1, t2, e.a, e.b);
                if (nc < 0 || nd < 0) {
                    continue;
                }
                const TinEdge newEdge(nc, nd);
                if (edgesProperlyCrossTin(pts[ce.a], pts[ce.b], pts[nc], pts[nd])) {
                    crossing.push(newEdge);
                } else if (!(newEdge == ce)) {
                    newlyCreated.push_back(newEdge);
                }
            }

            // Restore Delaunay condition on newly created non-constraint edges.
            bool swapped = true;
            int restorePass = 0;
            while (swapped && restorePass < 32) {
                swapped = false;
                ++restorePass;
                for (auto& ne : newlyCreated) {
                    if (finalConstraints.contains(ne)) {
                        continue;
                    }
                    const auto [t1, t2] = findTrianglesSharingEdge(ne.a, ne.b);
                    if (t1 < 0 || t2 < 0) {
                        continue;
                    }
                    const int c = oppositeVertexBw(tris[static_cast<std::size_t>(t1)], ne.a, ne.b);
                    const int d = oppositeVertexBw(tris[static_cast<std::size_t>(t2)], ne.a, ne.b);
                    if (c < 0 || d < 0 || !isStrictlyConvexQuad(ne.a, ne.b, c, d)) {
                        continue;
                    }
                    const auto& bt1 = tris[static_cast<std::size_t>(t1)];
                    if (inCircleCCW(pts[bt1.v[0]], pts[bt1.v[1]], pts[bt1.v[2]], pts[d])) {
                        const auto [nc, nd] = flipEdge(t1, t2, ne.a, ne.b);
                        if (nc >= 0 && nd >= 0) {
                            ne = TinEdge(nc, nd);
                            swapped = true;
                        }
                    }
                }
            }
        }

        // Remove triangles referencing super-triangle vertices or with degenerate area.
        const int nReal = static_cast<int>(numReal);
        for (const auto& t : tris) {
            if (!t.alive) {
                continue;
            }
            if (t.v[0] >= nReal || t.v[1] >= nReal || t.v[2] >= nReal) {
                continue;
            }
            const double area2 = std::abs(orient2d(pts[t.v[0]], pts[t.v[1]], pts[t.v[2]]));
            if (area2 <= 1e-12) {
                continue;
            }
            tin.triangles_.push_back(TinTriangle{{t.v[0], t.v[1], t.v[2]}});
        }

        tin.hasValidTriangulation = !tin.triangles_.empty();
        if (tin.hasValidTriangulation) {
            // Build uniform spatial grid index over triangle bounding boxes for O(1) sample().
            const int tDim = std::clamp(
                static_cast<int>(std::sqrt(static_cast<double>(tin.triangles_.size()))), 4, 128);
            tin.triGrid_.init(minX - 1e-6, minY - 1e-6, maxX + 1e-6, maxY + 1e-6, tDim, tDim);
            for (std::size_t i = 0; i < tin.triangles_.size(); ++i) {
                const auto& t = tin.triangles_[i];
                const auto& v0 = tin.worldVertices_[static_cast<std::size_t>(t.v[0])];
                const auto& v1 = tin.worldVertices_[static_cast<std::size_t>(t.v[1])];
                const auto& v2 = tin.worldVertices_[static_cast<std::size_t>(t.v[2])];
                tin.triGrid_.insertBbox(
                    static_cast<int>(i),
                    std::min({v0.x, v1.x, v2.x}) - 1e-6,
                    std::min({v0.y, v1.y, v2.y}) - 1e-6,
                    std::max({v0.x, v1.x, v2.x}) + 1e-6,
                    std::max({v0.y, v1.y, v2.y}) + 1e-6);
            }
        }
        return tin;
    }

    ElevationSampleResult sample(const Point2D& pt) const {
        if (!isFinitePoint(pt)) {
            return ElevationSampleResult{
                std::nullopt, false, false, true,
                "Point coordinates must be finite."};
        }

        if (!hasAnyFeatures) {
            return ElevationSampleResult{0.0, true, false, false, ""};
        }

        // 1. Exact vertex match via spatial grid (already averaged for coincident features).
        std::optional<double> matchedZ;
        vertGrid_.visitBbox(
            pt.x - kVertexMergeTol, pt.y - kVertexMergeTol,
            pt.x + kVertexMergeTol, pt.y + kVertexMergeTol,
            [&](int idx) {
                if (matchedZ.has_value()) {
                    return;
                }
                const auto& v = worldVertices_[static_cast<std::size_t>(idx)];
                if (std::hypot(pt.x - v.x, pt.y - v.y) <= kVertexMergeTol) {
                    matchedZ = v.z;
                }
            });
        if (matchedZ.has_value()) {
            return ElevationSampleResult{*matchedZ, false, true, false, ""};
        }

        // 2. Exact contour constraint segment match via spatial grid.
        if (!constraintEdges_.empty()) {
            std::optional<double> edgeZ;
            edgeGrid_.visitBbox(
                pt.x - kSegmentMatchTol, pt.y - kSegmentMatchTol,
                pt.x + kSegmentMatchTol, pt.y + kSegmentMatchTol,
                [&](int eIdx) {
                    if (edgeZ.has_value()) {
                        return;
                    }
                    const auto& ce = constraintEdges_[static_cast<std::size_t>(eIdx)];
                    const auto& a = worldVertices_[static_cast<std::size_t>(ce.a)];
                    const auto& b = worldVertices_[static_cast<std::size_t>(ce.b)];
                    const auto proj = projectOntoSegment(pt, Point2D{a.x, a.y}, Point2D{b.x, b.y});
                    if (proj.distance <= kSegmentMatchTol) {
                        edgeZ = a.z + proj.t * (b.z - a.z);
                    }
                });
            if (edgeZ.has_value()) {
                return ElevationSampleResult{*edgeZ, false, true, false, ""};
            }
        }

        // 3. Barycentric interpolation inside valid triangulation domain via spatial grid.
        if (hasValidTriangulation) {
            constexpr double kBaryTol = -1e-9;
            if (const auto* bucket = triGrid_.bucketAt(pt.x, pt.y); bucket != nullptr) {
                for (int tIdx : *bucket) {
                    const auto& t = triangles_[static_cast<std::size_t>(tIdx)];
                    const auto& v0 = worldVertices_[static_cast<std::size_t>(t.v[0])];
                    const auto& v1 = worldVertices_[static_cast<std::size_t>(t.v[1])];
                    const auto& v2 = worldVertices_[static_cast<std::size_t>(t.v[2])];

                    const double denom = (v1.y - v2.y) * (v0.x - v2.x) + (v2.x - v1.x) * (v0.y - v2.y);
                    if (std::abs(denom) <= 1e-18) {
                        continue;
                    }
                    const double l0 = ((v1.y - v2.y) * (pt.x - v2.x) + (v2.x - v1.x) * (pt.y - v2.y)) / denom;
                    const double l1 = ((v2.y - v0.y) * (pt.x - v2.x) + (v0.x - v2.x) * (pt.y - v2.y)) / denom;
                    const double l2 = 1.0 - l0 - l1;

                    if (l0 >= kBaryTol && l1 >= kBaryTol && l2 >= kBaryTol) {
                        const double z = l0 * v0.z + l1 * v1.z + l2 * v2.z;
                        return ElevationSampleResult{z, false, false, false, ""};
                    }
                }
            }
        }

        // 4. Outside supported domain: NEVER silently clamp (DEC-08).
        return ElevationSampleResult{
            std::nullopt, false, false, true,
            "Point is outside the supported elevation triangulation domain."};
    }

private:
    double originX_ = 0.0;
    double originY_ = 0.0;
    std::vector<Point3D> worldVertices_;
    std::vector<TinEdge> constraintEdges_;
    std::vector<TinTriangle> triangles_;
    UniformGridIndex vertGrid_;
    UniformGridIndex edgeGrid_;
    UniformGridIndex triGrid_;
};

// ============================================================================
// Geometry extraction for convertGeometryToElevations
// ============================================================================

std::vector<Point2D> extractPolylineFromPrimitive(const GeometricPrimitiveEntity& geom) {
    switch (geom.kind) {
        case GeometricPrimitiveKind::SingleLine:
        case GeometricPrimitiveKind::Polyline: {
            if (geom.points.size() < 2) {
                return {};
            }
            std::vector<Point2D> pts = geom.points;
            if (geom.closed && pts.size() >= 3 && dist2D(pts.front(), pts.back()) > kGeomEps) {
                pts.push_back(pts.front());
            }
            return pts;
        }
        case GeometricPrimitiveKind::Polygon: {
            if (geom.points.size() < 3) {
                return {};
            }
            std::vector<Point2D> pts = geom.points;
            if (dist2D(pts.front(), pts.back()) > kGeomEps) {
                pts.push_back(pts.front());
            }
            return pts;
        }
        case GeometricPrimitiveKind::Rectangle: {
            if (geom.points.size() == 2) {
                const Point2D& p0 = geom.points[0];
                const Point2D& p1 = geom.points[1];
                return {p0, Point2D{p1.x, p0.y}, p1, Point2D{p0.x, p1.y}, p0};
            }
            if (geom.points.size() >= 3) {
                std::vector<Point2D> pts = geom.points;
                if (dist2D(pts.front(), pts.back()) > kGeomEps) {
                    pts.push_back(pts.front());
                }
                return pts;
            }
            return {};
        }
        default:
            return {};
    }
}

std::vector<std::vector<Point2D>> chainConnectedPolylines(
    const std::vector<std::vector<Point2D>>& input) {
    std::vector<std::vector<Point2D>> chains;
    std::vector<bool> used(input.size(), false);

    for (std::size_t i = 0; i < input.size(); ++i) {
        if (used[i] || input[i].size() < 2) {
            continue;
        }
        used[i] = true;
        std::vector<Point2D> chain = input[i];

        bool merged = true;
        while (merged) {
            merged = false;
            // Don't extend an already-closed loop.
            if (chain.size() >= 4 && dist2D(chain.front(), chain.back()) <= kChainTol) {
                break;
            }
            for (std::size_t j = 0; j < input.size(); ++j) {
                if (used[j] || input[j].size() < 2) {
                    continue;
                }
                const auto& seg = input[j];
                // Skip closed loops when chaining open segments.
                if (seg.size() >= 4 && dist2D(seg.front(), seg.back()) <= kChainTol) {
                    continue;
                }

                if (dist2D(chain.back(), seg.front()) <= kChainTol) {
                    chain.insert(chain.end(), seg.begin() + 1, seg.end());
                    used[j] = true;
                    merged = true;
                    break;
                }
                if (dist2D(chain.back(), seg.back()) <= kChainTol) {
                    for (std::size_t k = seg.size() - 1; k > 0; --k) {
                        chain.push_back(seg[k - 1]);
                    }
                    used[j] = true;
                    merged = true;
                    break;
                }
                if (dist2D(chain.front(), seg.back()) <= kChainTol) {
                    chain.insert(chain.begin(), seg.begin(), seg.end() - 1);
                    used[j] = true;
                    merged = true;
                    break;
                }
                if (dist2D(chain.front(), seg.front()) <= kChainTol) {
                    std::vector<Point2D> rev;
                    rev.reserve(seg.size() - 1 + chain.size());
                    for (std::size_t k = seg.size(); k > 1; --k) {
                        rev.push_back(seg[k - 1]);
                    }
                    rev.insert(rev.end(), chain.begin(), chain.end());
                    chain = std::move(rev);
                    used[j] = true;
                    merged = true;
                    break;
                }
            }
        }
        chains.push_back(std::move(chain));
    }

    return chains;
}

// ============================================================================
// Terrain Engine implementation
// ============================================================================

class TerrainEngine final : public ITerrainEngine {
public:
    Result<EntityId> addContour(Project& project,
                                const ContourEntity& contour,
                                double simplificationToleranceM) const override {
        if (contour.vertices.size() < 2) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Contour must contain at least 2 vertices.");
        }
        if (!isFiniteDouble(contour.heightM)) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Contour height must be finite.");
        }
        for (const auto& pt : contour.vertices) {
            if (!isFinitePoint(pt)) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Contour vertices must have finite coordinates.");
            }
        }
        if (!isFiniteDouble(simplificationToleranceM) || simplificationToleranceM < 0.0) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Simplification tolerance must be finite and >= 0.");
        }

        ContourEntity entity = contour;
        entity.base.uid = kInvalidEntityId;
        if (entity.base.layer.empty()) {
            entity.base.layer = builtInLayerName(BuiltInLayerId::Elevations);
        }
        if (simplificationToleranceM > 0.0) {
            entity.vertices = simplifyPolylineDouglasPeucker(entity.vertices, simplificationToleranceM);
        }

        const EntityId id = project.addEntity(std::move(entity));
        return Result<EntityId>::success(id);
    }

    Result<EntityId> addSpotHeight(Project& project,
                                   const SpotHeightEntity& spotHeight) const override {
        if (!isFinitePoint(spotHeight.position) || !isFiniteDouble(spotHeight.heightM)) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Spot height position and elevation must be finite.");
        }

        SpotHeightEntity entity = spotHeight;
        entity.base.uid = kInvalidEntityId;
        if (entity.base.layer.empty()) {
            entity.base.layer = builtInLayerName(BuiltInLayerId::Elevations);
        }

        const EntityId id = project.addEntity(std::move(entity));
        return Result<EntityId>::success(id);
    }

    Result<ConvertToElevationsResult> convertGeometryToElevations(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const ConvertToElevationsParams& params) const override {
        if (!isFiniteDouble(params.simplificationToleranceM) || params.simplificationToleranceM < 0.0) {
            return Result<ConvertToElevationsResult>::failure(
                ErrorCode::InvalidArgument,
                "Simplification tolerance must be finite and >= 0.");
        }
        if (!isFiniteDouble(params.defaultHeightM)) {
            return Result<ConvertToElevationsResult>::failure(
                ErrorCode::InvalidArgument,
                "Default elevation height must be finite.");
        }
        if (params.maxSolverSegments <= 0) {
            return Result<ConvertToElevationsResult>::failure(
                ErrorCode::InvalidArgument,
                "maxSolverSegments must be > 0.");
        }

        ConvertToElevationsResult res;
        std::unordered_set<EntityId> seen;
        std::vector<EntityId> toRemove;
        std::vector<std::vector<Point2D>> rawPolylines;

        const std::string elevLayer = builtInLayerName(BuiltInLayerId::Elevations);

        for (EntityId id : geomIds) {
            if (!seen.insert(id).second) {
                continue;
            }
            const auto* ent = project.findEntity(id);
            if (ent == nullptr) {
                continue;
            }
            const auto* geom = std::get_if<GeometricPrimitiveEntity>(ent);
            if (geom == nullptr) {
                continue;
            }

            if (geom->kind == GeometricPrimitiveKind::Point ||
                geom->kind == GeometricPrimitiveKind::Symbol) {
                if (!geom->points.empty() && isFinitePoint(geom->points[0])) {
                    SpotHeightEntity spot;
                    spot.base.layer = elevLayer;
                    spot.position = geom->points[0];
                    spot.heightM = params.defaultHeightM;
                    const EntityId spotId = project.addEntity(std::move(spot));
                    res.createdSpotHeightIds.push_back(spotId);
                    toRemove.push_back(id);
                }
                continue;
            }

            auto poly = extractPolylineFromPrimitive(*geom);
            if (poly.size() >= 2) {
                bool allFinite = true;
                for (const auto& pt : poly) {
                    if (!isFinitePoint(pt)) {
                        allFinite = false;
                        break;
                    }
                }
                if (allFinite) {
                    rawPolylines.push_back(std::move(poly));
                    toRemove.push_back(id);
                }
            }
        }

        const auto chains = chainConnectedPolylines(rawPolylines);
        for (const auto& chain : chains) {
            if (chain.size() < 2) {
                continue;
            }
            res.originalSegmentCount += static_cast<int>(chain.size() - 1);

            auto simplified = (params.simplificationToleranceM > 0.0)
                                  ? simplifyPolylineDouglasPeucker(chain, params.simplificationToleranceM)
                                  : chain;
            if (simplified.size() < 2) {
                continue;
            }
            res.simplifiedSegmentCount += static_cast<int>(simplified.size() - 1);

            ContourEntity contour;
            contour.base.layer = elevLayer;
            contour.vertices = std::move(simplified);
            contour.heightM = params.defaultHeightM;
            const EntityId contourId = project.addEntity(std::move(contour));
            res.createdContourIds.push_back(contourId);
        }

        if (params.replaceSourceGeometry) {
            for (EntityId id : toRemove) {
                project.entities.erase(id);
            }
        }

        if (res.simplifiedSegmentCount > params.maxSolverSegments) {
            res.exceededSegmentCapWarning = true;
            std::ostringstream oss;
            oss << "Converted contour segment count (" << res.simplifiedSegmentCount
                << ") exceeds solver segment cap (" << params.maxSolverSegments << ").";
            res.warningMessage = oss.str();
        }

        return Result<ConvertToElevationsResult>::success(std::move(res));
    }

    ElevationSampleResult sampleElevation(const Project& project,
                                          const Point2D& pt) const override {
        const auto tin = getOrBuildTin(project);
        return tin->sample(pt);
    }

    NodeElevationUpdateSummary interpolateProjectNodeElevations(Project& project) const override {
        NodeElevationUpdateSummary summary;
        const auto tin = getOrBuildTin(project);

        if (!tin->hasAnyFeatures) {
            summary.isFlatProject = true;
            for (auto& [_, ent] : project.entities) {
                if (auto* junction = std::get_if<HydraulicJunctionEntity>(&ent)) {
                    junction->elevationM = 0.0;
                    ++summary.interpolatedCount;
                }
            }
            return summary;
        }

        for (auto& [id, ent] : project.entities) {
            if (auto* junction = std::get_if<HydraulicJunctionEntity>(&ent)) {
                const auto sample = tin->sample(junction->position);
                junction->elevationM = sample.elevationM;
                if (sample.outsideSupportedDomain) {
                    ++summary.unknownOutsideDomainCount;
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = ErrorCode::ValidationFailed;
                    d.ruleId = "REQ-CALC-003";
                    d.message = sample.warningMessage.empty()
                                    ? "Junction is outside the supported elevation triangulation domain."
                                    : sample.warningMessage;
                    d.entityId = id;
                    d.location = junction->position;
                    summary.diagnostics.push_back(std::move(d));
                } else {
                    ++summary.interpolatedCount;
                }
            } else {
                const EntityType type = getEntityType(ent);
                if (type == EntityType::WaterSupply ||
                    type == EntityType::ControlValve ||
                    type == EntityType::Outlet ||
                    type == EntityType::Pump ||
                    type == EntityType::MiscHydraulic) {
                    const auto posOpt = getHydraulicNodePosition(ent);
                    if (posOpt.has_value()) {
                        const auto sample = tin->sample(*posOpt);
                        if (sample.outsideSupportedDomain) {
                            Diagnostic d;
                            d.severity = DiagnosticSeverity::Warning;
                            d.code = ErrorCode::ValidationFailed;
                            d.ruleId = "REQ-CALC-003";
                            d.message = sample.warningMessage.empty()
                                            ? "Hydraulic node is outside the supported elevation triangulation domain."
                                            : sample.warningMessage;
                            d.entityId = id;
                            d.location = *posOpt;
                            summary.diagnostics.push_back(std::move(d));
                        }
                    }
                }
            }
        }

        return summary;
    }

    Result<double> computePipeLength3D(const Project& project,
                                       EntityId pipeId) const override {
        const auto* ent = project.findEntity(pipeId);
        if (ent == nullptr) {
            return Result<double>::failure(
                ErrorCode::NotFound,
                "Pipe entity ID " + std::to_string(pipeId) + " not found.");
        }
        const auto* pipe = std::get_if<PipeEntity>(ent);
        if (pipe == nullptr) {
            return Result<double>::failure(
                ErrorCode::InvalidArgument,
                "Entity ID " + std::to_string(pipeId) + " is not a pipe.");
        }

        const auto* startEnt = project.findEntity(pipe->startNodeId);
        const auto* endEnt = project.findEntity(pipe->endNodeId);
        if (startEnt == nullptr || endEnt == nullptr) {
            return Result<double>::failure(
                ErrorCode::NotFound,
                "Pipe endpoint node not found.");
        }

        const auto pA = getHydraulicNodePosition(*startEnt);
        const auto pB = getHydraulicNodePosition(*endEnt);
        if (!pA.has_value() || !pB.has_value()) {
            return Result<double>::failure(
                ErrorCode::InvalidArgument,
                "Pipe endpoint is not a valid hydraulic node.");
        }

        std::shared_ptr<const TerrainTin> cachedTin;
        auto resolveZ = [&](EntityId nodeId, const EntityVariant& nodeEnt, const Point2D& pos) -> Result<double> {
            if (const auto* j = std::get_if<HydraulicJunctionEntity>(&nodeEnt)) {
                if (j->elevationM.has_value()) {
                    return Result<double>::success(*j->elevationM);
                }
            }
            if (!cachedTin) {
                cachedTin = getOrBuildTin(project);
            }
            const auto sample = cachedTin->sample(pos);
            if (sample.elevationM.has_value()) {
                return Result<double>::success(*sample.elevationM);
            }
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::ValidationFailed;
            d.ruleId = "REQ-CALC-003";
            d.message = sample.warningMessage.empty()
                            ? "Pipe endpoint elevation is outside the supported triangulation domain."
                            : sample.warningMessage;
            d.entityId = nodeId;
            d.location = pos;
            return Result<double>::failure(
                ErrorCode::ValidationFailed,
                "Pipe endpoint elevation is unknown (outside supported triangulation domain).",
                {d});
        };

        const auto zA = resolveZ(pipe->startNodeId, *startEnt, *pA);
        if (!zA.ok()) {
            return zA;
        }
        const auto zB = resolveZ(pipe->endNodeId, *endEnt, *pB);
        if (!zB.ok()) {
            return zB;
        }

        return Result<double>::success(computePipe3DLengthM(*pA, *zA.value, *pB, *zB.value));
    }

private:
    std::shared_ptr<const TerrainTin> getOrBuildTin(const Project& project) const {
        const TerrainFingerprint fp = TerrainFingerprint::compute(project);
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            if (cachedTin_ && cachedFingerprint_ == fp) {
                return cachedTin_;
            }
        }
        auto built = std::make_shared<TerrainTin>(TerrainTin::build(project));
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            cachedFingerprint_ = fp;
            cachedTin_ = built;
        }
        return built;
    }

    mutable std::mutex cacheMutex_;
    mutable TerrainFingerprint cachedFingerprint_;
    mutable std::shared_ptr<const TerrainTin> cachedTin_;
};

// ============================================================================
// Irrigation Area helpers (nesting, zone membership, 0.5R arc alignment)
// ============================================================================

struct AreaRecord {
    EntityId id = kInvalidEntityId;
    const IrrigationAreaEntity* entity = nullptr;
    std::vector<Point2D> ring;
    double grossAreaM2 = 0.0;
    bool simple = false;
};

struct AreaHierarchy {
    std::vector<AreaRecord> areas;
    std::unordered_map<EntityId, std::size_t> idToIndex;
    std::vector<std::optional<std::size_t>> directParent;
    std::vector<std::vector<std::size_t>> directChildren;
    std::vector<int> depth;
    std::vector<std::size_t> totalDescendantCount;
    std::vector<std::pair<std::size_t, std::size_t>> partialOverlaps;

    static AreaHierarchy build(const Project& project) {
        AreaHierarchy h;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* area = std::get_if<IrrigationAreaEntity>(&ent)) {
                AreaRecord rec;
                rec.id = id;
                rec.entity = area;
                rec.ring = normalizeRing(area->vertices);
                rec.grossAreaM2 = polygonAbsAreaRing(rec.ring);
                rec.simple = (rec.ring.size() >= kMinAreaVertices &&
                              rec.ring.size() <= kMaxAreaVertices &&
                              isSimplePolygonRing(rec.ring));
                h.idToIndex[id] = h.areas.size();
                h.areas.push_back(std::move(rec));
            }
        }

        const std::size_t n = h.areas.size();
        h.directParent.assign(n, std::nullopt);
        h.directChildren.assign(n, {});
        h.depth.assign(n, 0);
        h.totalDescendantCount.assign(n, 0);

        std::vector<std::vector<std::size_t>> ancestors(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (!h.areas[i].simple) {
                continue;
            }
            for (std::size_t j = i + 1; j < n; ++j) {
                if (!h.areas[j].simple) {
                    continue;
                }
                const auto rel = classifyPolygonRelation(h.areas[i].ring, h.areas[j].ring);
                if (rel == PolygonRelation::PartialOverlap) {
                    h.partialOverlaps.emplace_back(i, j);
                } else if (rel == PolygonRelation::AInsideB) {
                    ancestors[i].push_back(j);
                } else if (rel == PolygonRelation::BInsideA) {
                    ancestors[j].push_back(i);
                }
            }
        }

        // Direct parent is the smallest enclosing ancestor.
        for (std::size_t i = 0; i < n; ++i) {
            if (ancestors[i].empty()) {
                continue;
            }
            std::size_t bestParent = ancestors[i][0];
            double bestArea = h.areas[bestParent].grossAreaM2;
            for (std::size_t k = 1; k < ancestors[i].size(); ++k) {
                const std::size_t cand = ancestors[i][k];
                if (h.areas[cand].grossAreaM2 < bestArea) {
                    bestArea = h.areas[cand].grossAreaM2;
                    bestParent = cand;
                }
            }
            h.directParent[i] = bestParent;
            h.directChildren[bestParent].push_back(i);
            for (std::size_t anc : ancestors[i]) {
                h.totalDescendantCount[anc] += 1;
            }
        }

        // Compute 1-based nesting depth safely (10 concentric areas = depth 10 valid, 11 = exceeded).
        for (std::size_t i = 0; i < n; ++i) {
            int d = 1;
            std::optional<std::size_t> cur = h.directParent[i];
            std::size_t guard = 0;
            while (cur.has_value() && guard < n) {
                ++d;
                ++guard;
                cur = h.directParent[*cur];
            }
            h.depth[i] = d;
        }

        return h;
    }

    EntityId findInnermostEnclosingArea(const Point2D& pt) const {
        EntityId bestId = kInvalidEntityId;
        double bestArea = std::numeric_limits<double>::infinity();
        for (const auto& rec : areas) {
            if (!rec.simple) {
                continue;
            }
            if (pointInOrOnRing(pt, rec.ring, kBoundaryTol) && rec.grossAreaM2 < bestArea) {
                bestArea = rec.grossAreaM2;
                bestId = rec.id;
            }
        }
        return bestId;
    }
};

struct ZoneMembership {
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    std::vector<EntityId> outletIds;
};

std::vector<ZoneMembership> collectZoneMemberships(const Project& project) {
    struct AdjEdge {
        EntityId pipeId = kInvalidEntityId;
        EntityId neighborId = kInvalidEntityId;
    };

    std::unordered_map<EntityId, std::vector<AdjEdge>> adj;
    std::vector<EntityId> waterSupplies;
    std::vector<EntityId> controlValves;

    for (const auto& [id, ent] : project.entities) {
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            adj[pipe->startNodeId].push_back(AdjEdge{id, pipe->endNodeId});
            adj[pipe->endNodeId].push_back(AdjEdge{id, pipe->startNodeId});
        } else if (std::holds_alternative<WaterSupplyEntity>(ent)) {
            waterSupplies.push_back(id);
        } else if (std::holds_alternative<ControlValveEntity>(ent)) {
            controlValves.push_back(id);
        }
    }

    auto isControlValve = [&](EntityId nid) {
        const auto* e = project.findEntity(nid);
        return e != nullptr && std::holds_alternative<ControlValveEntity>(*e);
    };
    auto isWaterSupply = [&](EntityId nid) {
        const auto* e = project.findEntity(nid);
        return e != nullptr && std::holds_alternative<WaterSupplyEntity>(*e);
    };

    // Identify mainline pipes (reachable from WaterSupply without crossing a ControlValve).
    std::unordered_set<EntityId> mainlinePipes;
    if (!waterSupplies.empty()) {
        std::unordered_set<EntityId> visited;
        std::queue<EntityId> q;
        for (EntityId wsId : waterSupplies) {
            if (visited.insert(wsId).second) {
                q.push(wsId);
            }
        }
        while (!q.empty()) {
            const EntityId u = q.front();
            q.pop();
            auto it = adj.find(u);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                mainlinePipes.insert(edge.pipeId);
                if (!isControlValve(edge.neighborId) && visited.insert(edge.neighborId).second) {
                    q.push(edge.neighborId);
                }
            }
        }
    }

    // Collect downstream outlets per ControlValve.
    std::vector<ZoneMembership> zones;
    zones.reserve(controlValves.size());

    for (EntityId cvId : controlValves) {
        const auto& cv = std::get<ControlValveEntity>(*project.findEntity(cvId));
        ZoneMembership zm;
        zm.controlValveId = cvId;
        zm.zoneName = cv.zoneName;

        std::unordered_set<EntityId> visited;
        std::queue<EntityId> q;
        visited.insert(cvId);

        auto startIt = adj.find(cvId);
        if (startIt != adj.end()) {
            for (const auto& edge : startIt->second) {
                if (mainlinePipes.contains(edge.pipeId)) {
                    continue;
                }
                if (const auto* pEnt = project.findEntity(edge.pipeId)) {
                    if (std::get<PipeEntity>(*pEnt).networkRole == PipeNetworkRole::Mainline) {
                        continue;
                    }
                }
                if (!isControlValve(edge.neighborId) && !isWaterSupply(edge.neighborId) &&
                    visited.insert(edge.neighborId).second) {
                    q.push(edge.neighborId);
                }
            }
        }

        while (!q.empty()) {
            const EntityId u = q.front();
            q.pop();
            if (const auto* uEnt = project.findEntity(u)) {
                if (std::holds_alternative<OutletEntity>(*uEnt)) {
                    zm.outletIds.push_back(u);
                }
            }
            auto it = adj.find(u);
            if (it == adj.end()) {
                continue;
            }
            for (const auto& edge : it->second) {
                if (mainlinePipes.contains(edge.pipeId)) {
                    continue;
                }
                if (const auto* pEnt = project.findEntity(edge.pipeId)) {
                    if (std::get<PipeEntity>(*pEnt).networkRole == PipeNetworkRole::Mainline) {
                        continue;
                    }
                }
                if (!isControlValve(edge.neighborId) && !isWaterSupply(edge.neighborId) &&
                    visited.insert(edge.neighborId).second) {
                    q.push(edge.neighborId);
                }
            }
        }

        std::sort(zm.outletIds.begin(), zm.outletIds.end());
        zones.push_back(std::move(zm));
    }

    return zones;
}

std::optional<std::pair<double, double>> computeBestInsideArcDeg(
    const Point2D& center,
    double radiusM,
    const std::vector<Point2D>& ring) {
    if (radiusM <= kGeomEps || ring.size() < 3) {
        return std::nullopt;
    }

    std::vector<double> angles;
    const double rSq = radiusM * radiusM;
    const std::size_t n = ring.size();

    for (std::size_t i = 0; i < n; ++i) {
        const Point2D& p0 = ring[i];
        const Point2D& p1 = ring[(i + 1) % n];

        const double fx = p0.x - center.x;
        const double fy = p0.y - center.y;
        const double dx = p1.x - p0.x;
        const double dy = p1.y - p0.y;

        const double a = dx * dx + dy * dy;
        if (a <= 1e-18) {
            continue;
        }
        const double b = 2.0 * (fx * dx + fy * dy);
        const double c = fx * fx + fy * fy - rSq;
        const double disc = b * b - 4.0 * a * c;
        if (disc < -1e-10 * a) {
            continue;
        }
        const double sqrtDisc = std::sqrt(std::max(0.0, disc));
        const double t1 = (-b - sqrtDisc) / (2.0 * a);
        const double t2 = (-b + sqrtDisc) / (2.0 * a);

        auto recordIfValid = [&](double t) {
            if (t >= -1e-9 && t <= 1.0 + 1e-9) {
                const double tc = std::clamp(t, 0.0, 1.0);
                const double ix = p0.x + tc * dx;
                const double iy = p0.y + tc * dy;
                angles.push_back(normalizeAngleRad2Pi(std::atan2(iy - center.y, ix - center.x)));
            }
        };

        recordIfValid(t1);
        if (sqrtDisc > 1e-9 * std::sqrt(a)) {
            recordIfValid(t2);
        }
    }

    std::sort(angles.begin(), angles.end());

    std::vector<double> uniqueAngles;
    for (double a : angles) {
        if (uniqueAngles.empty() || std::abs(a - uniqueAngles.back()) > kAngleDedupTolRad) {
            uniqueAngles.push_back(a);
        }
    }
    if (uniqueAngles.size() >= 2 &&
        (kTwoPi - (uniqueAngles.back() - uniqueAngles.front())) <= kAngleDedupTolRad) {
        uniqueAngles.pop_back();
    }

    // If fewer than 2 intersection points, test whether full circle lies inside.
    if (uniqueAngles.size() < 2) {
        const Point2D samplePt{center.x + radiusM, center.y};
        if (pointInOrOnRing(samplePt, ring, 1e-6)) {
            return std::make_pair(0.0, 360.0);
        }
        return std::nullopt;
    }

    const std::size_t m = uniqueAngles.size();
    std::vector<bool> inside(m, false);
    std::vector<double> span(m, 0.0);

    for (std::size_t i = 0; i < m; ++i) {
        const double a0 = uniqueAngles[i];
        const double a1 = (i + 1 < m) ? uniqueAngles[i + 1] : (uniqueAngles[0] + kTwoPi);
        span[i] = a1 - a0;
        const double mid = 0.5 * (a0 + a1);
        const Point2D midPt{center.x + radiusM * std::cos(mid), center.y + radiusM * std::sin(mid)};
        inside[i] = pointInOrOnRing(midPt, ring, 1e-6);
    }

    bool allInside = true;
    bool anyInside = false;
    for (bool flag : inside) {
        if (flag) {
            anyInside = true;
        } else {
            allInside = false;
        }
    }

    if (!anyInside) {
        return std::nullopt;
    }
    if (allInside) {
        return std::make_pair(0.0, 360.0);
    }

    // Find an outside interval to start scanning contiguous inside runs without wrap issues.
    std::size_t startOutside = 0;
    for (std::size_t i = 0; i < m; ++i) {
        if (!inside[i]) {
            startOutside = i;
            break;
        }
    }

    double bestStartRad = 0.0;
    double bestSpanRad = 0.0;
    bool inRun = false;
    double curStartRad = 0.0;
    double curSpanRad = 0.0;

    for (std::size_t step = 1; step <= m; ++step) {
        const std::size_t idx = (startOutside + step) % m;
        if (inside[idx]) {
            if (!inRun) {
                inRun = true;
                curStartRad = uniqueAngles[idx];
                curSpanRad = span[idx];
            } else {
                curSpanRad += span[idx];
            }
            if (curSpanRad > bestSpanRad) {
                bestSpanRad = curSpanRad;
                bestStartRad = curStartRad;
            }
        } else {
            inRun = false;
        }
    }

    if (bestSpanRad <= 1e-9) {
        return std::nullopt;
    }

    const double startDeg = normalizeAngleDeg360(bestStartRad * kRadToDeg);
    const double includedDeg = std::clamp(bestSpanRad * kRadToDeg, 1e-6, 360.0);
    return std::make_pair(startDeg, includedDeg);
}

bool alignOutletWithRing(Project& project,
                         EntityId outletId,
                         const std::vector<Point2D>& ring) {
    auto* ent = project.findEntityMutable(outletId);
    if (ent == nullptr) {
        return false;
    }
    auto* outlet = std::get_if<OutletEntity>(ent);
    if (outlet == nullptr) {
        return false;
    }
    if (!outlet->wettedRadius.has_value()) {
        return false;
    }

    const auto* oItem = findCatalogOutlet(project.catalog, outlet->catalogOutletId);
    if (oItem == nullptr) {
        return false;
    }
    if (oItem->arcType != OutletArcType::Variable &&
        oItem->arcType != OutletArcType::Matched &&
        oItem->arcType != OutletArcType::Fixed) {
        return false;
    }

    const double throwRadiusM = (outlet->radiusM > 0.0)
                                    ? outlet->radiusM
                                    : outlet->wettedRadius->radiusM;
    const double testRadiusM = 0.5 * throwRadiusM;
    if (testRadiusM <= kGeomEps) {
        return false;
    }

    const auto arcOpt = computeBestInsideArcDeg(outlet->position, testRadiusM, ring);
    if (!arcOpt.has_value()) {
        return false;
    }

    const auto [newStartDeg, newIncludedDeg] = *arcOpt;
    const double oldArcDeg = (outlet->arcDeg > 0.0) ? outlet->arcDeg : 360.0;

    if (oItem->arcType == OutletArcType::Fixed) {
        // METHODS_AND_ALGORITHMS.md §8.3: Fixed-arc outlets keep their fixed
        // arcDeg and flowLh unchanged, rotating only to center on the inward bisector.
        // Full-circle (360 deg) fixed outlets are rotationally invariant.
        const double fixedArcDeg =
            (outlet->arcDeg > 0.0) ? outlet->arcDeg : oItem->defaultArcDeg;
        if (fixedArcDeg >= 360.0 - 1e-6) {
            return false;
        }
        const double bisectorDeg =
            normalizeAngleDeg360(newStartDeg + 0.5 * newIncludedDeg);
        const double fixedStartDeg =
            normalizeAngleDeg360(bisectorDeg - 0.5 * fixedArcDeg);
        outlet->wettedRadius->startAngleDeg = fixedStartDeg;
        outlet->orientationDeg = fixedStartDeg;
        return true;
    }

    outlet->wettedRadius->startAngleDeg = newStartDeg;
    outlet->wettedRadius->includedAngleDeg = newIncludedDeg;
    outlet->arcDeg = newIncludedDeg;
    outlet->orientationDeg = newStartDeg;

    if (oItem->arcType == OutletArcType::Matched) {
        outlet->flowLh = outlet->flowLh * (newIncludedDeg / oldArcDeg);
    }

    if (throwRadiusM > 0.0 && outlet->flowLh > 0.0) {
        const double sectorAreaM2 = kPi * throwRadiusM * throwRadiusM * (newIncludedDeg / 360.0);
        if (sectorAreaM2 > kGeomEps) {
            outlet->intensityMmh = outlet->flowLh / sectorAreaM2;
        }
    }

    return true;
}

RunTimeDuration minutesToRunTimeDuration(double minutes) {
    RunTimeDuration rt;
    if (!std::isfinite(minutes) || minutes <= 0.0) {
        return rt;
    }
    const long long totalMinutes = std::llround(minutes);
    rt.hours = static_cast<int>(totalMinutes / 60);
    rt.minutes = static_cast<int>(totalMinutes % 60);
    return rt;
}

// ============================================================================
// Irrigation Area Engine implementation
// ============================================================================

class IrrigationAreaEngine final : public IIrrigationAreaEngine {
public:
    Result<EntityId> addIrrigationArea(Project& project,
                                       const IrrigationAreaEntity& area,
                                       bool alignEnclosedOutlets) const override {
        std::size_t existingCount = 0;
        for (const auto& [_, ent] : project.entities) {
            if (std::holds_alternative<IrrigationAreaEntity>(ent)) {
                ++existingCount;
            }
        }
        if (existingCount >= kMaxIrrigationAreas) {
            return Result<EntityId>::failure(
                ErrorCode::LimitExceeded,
                "Maximum of 50 irrigation areas per project exceeded (REQ-LIM-001).");
        }

        const std::vector<Point2D> ring = normalizeRing(area.vertices);
        if (ring.size() > kMaxAreaVertices) {
            return Result<EntityId>::failure(
                ErrorCode::LimitExceeded,
                "Irrigation area exceeds maximum of 91 vertices (REQ-LIM-001).");
        }
        if (ring.size() < kMinAreaVertices) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Irrigation area must have at least 3 vertices (REQ-DOM-037).");
        }
        for (const auto& pt : ring) {
            if (!isFinitePoint(pt)) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Irrigation area vertices must be finite.");
            }
        }
        if (!isSimplePolygonRing(ring)) {
            return Result<EntityId>::failure(
                ErrorCode::ValidationFailed,
                "Irrigation area polygon must be non-self-intersecting with non-zero area.");
        }

        IrrigationAreaEntity entity = area;
        entity.base.uid = kInvalidEntityId;
        entity.vertices = ring;
        if (entity.base.layer.empty()) {
            entity.base.layer = builtInLayerName(BuiltInLayerId::IrrigationAreas);
        }
        if (entity.name.empty()) {
            entity.name = "Irrigation Area No " + std::to_string(existingCount + 1);
        }

        const EntityId newId = project.addEntity(std::move(entity));
        if (alignEnclosedOutlets && area.setArcOrientationUsingArea) {
            alignOutletsInArea(project, newId);
        }
        return Result<EntityId>::success(newId);
    }

    ValidationReport validateIrrigationAreas(const Project& project) const override {
        ValidationReport report;
        const AreaHierarchy h = AreaHierarchy::build(project);

        if (h.areas.size() > kMaxIrrigationAreas) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Error;
            d.code = ErrorCode::LimitExceeded;
            d.ruleId = "REQ-LIM-001";
            d.message = "Maximum of 50 irrigation areas per project exceeded.";
            report.diagnostics.push_back(std::move(d));
        }

        for (std::size_t i = 0; i < h.areas.size(); ++i) {
            const auto& rec = h.areas[i];
            if (rec.ring.size() > kMaxAreaVertices) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::LimitExceeded;
                d.ruleId = "REQ-LIM-001";
                d.message = "Irrigation area '" + rec.entity->name + "' exceeds maximum of 91 vertices.";
                d.entityId = rec.id;
                report.diagnostics.push_back(std::move(d));
            } else if (rec.ring.size() < kMinAreaVertices) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::ValidationFailed;
                d.ruleId = "REQ-DOM-037";
                d.message = "Irrigation area '" + rec.entity->name + "' has fewer than 3 vertices.";
                d.entityId = rec.id;
                report.diagnostics.push_back(std::move(d));
            } else if (!rec.simple) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::ValidationFailed;
                d.ruleId = "REQ-VAL-007";
                d.message = "Irrigation area '" + rec.entity->name +
                            "' is self-intersecting or has zero area.";
                d.entityId = rec.id;
                report.diagnostics.push_back(std::move(d));
            }

            if (h.depth[i] > kMaxAreaNestingDepth) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::LimitExceeded;
                d.ruleId = "REQ-LIM-001";
                d.message = "Irrigation area '" + rec.entity->name +
                            "' exceeds maximum nesting depth of 10.";
                d.entityId = rec.id;
                report.diagnostics.push_back(std::move(d));
            }

            if (h.totalDescendantCount[i] > kMaxEnclosedInnerAreas) {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Error;
                d.code = ErrorCode::LimitExceeded;
                d.ruleId = "REQ-LIM-001";
                d.message = "Irrigation area '" + rec.entity->name +
                            "' encloses more than 20 inner irrigation areas.";
                d.entityId = rec.id;
                report.diagnostics.push_back(std::move(d));
            }
        }

        for (const auto& [i, j] : h.partialOverlaps) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Error;
            d.code = ErrorCode::ValidationFailed;
            d.ruleId = "REQ-VAL-007";
            d.message = "Irrigation areas '" + h.areas[i].entity->name + "' and '" +
                        h.areas[j].entity->name + "' partially overlap (strict nesting only).";
            d.entityId = h.areas[i].id;
            report.diagnostics.push_back(std::move(d));
        }

        // Check REQ-VAL-007: no single zone may span across an irrigation area boundary.
        if (!h.areas.empty()) {
            const auto zones = collectZoneMemberships(project);
            for (const auto& zone : zones) {
                if (zone.outletIds.empty()) {
                    continue;
                }
                std::optional<EntityId> commonAreaId;
                bool spansBoundary = false;
                for (EntityId outId : zone.outletIds) {
                    const auto* outEnt = project.findEntity(outId);
                    if (outEnt == nullptr) {
                        continue;
                    }
                    const Point2D pos = std::get<OutletEntity>(*outEnt).position;
                    const EntityId areaId = h.findInnermostEnclosingArea(pos);
                    if (!commonAreaId.has_value()) {
                        commonAreaId = areaId;
                    } else if (*commonAreaId != areaId) {
                        spansBoundary = true;
                        break;
                    }
                }
                if (spansBoundary) {
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Error;
                    d.code = ErrorCode::ValidationFailed;
                    d.ruleId = "REQ-VAL-007";
                    d.message = "Zone '" + zone.zoneName +
                                "' spans across an irrigation area boundary.";
                    d.entityId = zone.controlValveId;
                    if (const auto* cvEnt = project.findEntity(zone.controlValveId)) {
                        d.location = std::get<ControlValveEntity>(*cvEnt).position;
                    }
                    report.diagnostics.push_back(std::move(d));
                }
            }
        }

        return report;
    }

    double computePolygonAreaM2(const std::vector<Point2D>& vertices) const override {
        return polygonAbsAreaRing(normalizeRing(vertices));
    }

    double computeNetAreaM2(const Project& project, EntityId areaId) const override {
        const AreaHierarchy h = AreaHierarchy::build(project);
        const auto it = h.idToIndex.find(areaId);
        if (it == h.idToIndex.end()) {
            return 0.0;
        }
        const std::size_t idx = it->second;
        double net = h.areas[idx].grossAreaM2;
        for (std::size_t childIdx : h.directChildren[idx]) {
            net -= h.areas[childIdx].grossAreaM2;
        }
        return std::max(0.0, net);
    }

    ArcAlignmentResult alignOutletsInArea(Project& project, EntityId areaId) const override {
        ArcAlignmentResult result;
        const AreaHierarchy h = AreaHierarchy::build(project);
        const auto it = h.idToIndex.find(areaId);
        if (it == h.idToIndex.end()) {
            return result;
        }
        const auto& rec = h.areas[it->second];
        if (!rec.simple) {
            return result;
        }

        std::vector<EntityId> targetOutlets;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* outlet = std::get_if<OutletEntity>(&ent)) {
                if (h.findInnermostEnclosingArea(outlet->position) == areaId) {
                    targetOutlets.push_back(id);
                }
            }
        }

        for (EntityId outId : targetOutlets) {
            if (alignOutletWithRing(project, outId, rec.ring)) {
                ++result.outletsAligned;
                result.alignedOutletIds.push_back(outId);
            }
        }
        return result;
    }

    bool alignSingleOutletToEnclosingArea(Project& project, EntityId outletId) const override {
        const auto* ent = project.findEntity(outletId);
        if (ent == nullptr) {
            return false;
        }
        const auto* outlet = std::get_if<OutletEntity>(ent);
        if (outlet == nullptr) {
            return false;
        }

        const AreaHierarchy h = AreaHierarchy::build(project);
        const EntityId areaId = h.findInnermostEnclosingArea(outlet->position);
        if (areaId == kInvalidEntityId) {
            return false;
        }
        const auto it = h.idToIndex.find(areaId);
        if (it == h.idToIndex.end()) {
            return false;
        }
        return alignOutletWithRing(project, outletId, h.areas[it->second].ring);
    }

    Result<AreaWaterSummary> computeAreaWaterSummary(const Project& project,
                                                     EntityId areaId) const override {
        const AreaHierarchy h = AreaHierarchy::build(project);
        const auto it = h.idToIndex.find(areaId);
        if (it == h.idToIndex.end()) {
            return Result<AreaWaterSummary>::failure(
                ErrorCode::NotFound,
                "Irrigation area ID " + std::to_string(areaId) + " not found.");
        }

        const std::size_t idx = it->second;
        const auto& rec = h.areas[idx];
        const IrrigationAreaEntity& area = *rec.entity;

        AreaWaterSummary summary;
        summary.areaId = areaId;
        summary.areaName = area.name;
        summary.grossAreaM2 = rec.grossAreaM2;

        double net = rec.grossAreaM2;
        for (std::size_t childIdx : h.directChildren[idx]) {
            net -= h.areas[childIdx].grossAreaM2;
        }
        summary.netAreaM2 = std::max(0.0, net);

        // Assign outlets to their innermost enclosing area.
        std::unordered_map<EntityId, double> outletFlowInArea;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* outlet = std::get_if<OutletEntity>(&ent)) {
                if (h.findInnermostEnclosingArea(outlet->position) == areaId) {
                    ++summary.enclosedOutletCount;
                    summary.totalFlowLh += outlet->flowLh;
                    outletFlowInArea[id] = outlet->flowLh;
                }
            }
        }

        // 1 L/h over 1 m^2 = 1 mm/h.
        summary.precipitationRateMmh = (summary.netAreaM2 > 1e-12)
                                           ? (summary.totalFlowLh / summary.netAreaM2)
                                           : 0.0;

        summary.exceedsMaxIntensity =
            (area.maxIntensityMmh > 0.0 &&
             summary.precipitationRateMmh > area.maxIntensityMmh + 1e-12);

        if (summary.exceedsMaxIntensity) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::ValidationFailed;
            d.ruleId = "REQ-CALC-005";
            std::ostringstream oss;
            oss << "Irrigation area '" << area.name << "' precipitation rate ("
                << summary.precipitationRateMmh << " mm/h) exceeds Max. Intensity ("
                << area.maxIntensityMmh << " mm/h).";
            d.message = oss.str();
            d.entityId = areaId;
            summary.diagnostics.push_back(std::move(d));
        }

        if (area.requirementMode == WaterRequirementMode::Depth) {
            summary.requiredDepthM = area.requiredWaterValue;
            summary.requiredVolumeM3 = summary.requiredDepthM * summary.netAreaM2;
        } else {
            summary.requiredVolumeM3 = area.requiredWaterValue;
            summary.requiredDepthM = (summary.netAreaM2 > 1e-12)
                                         ? (summary.requiredVolumeM3 / summary.netAreaM2)
                                         : 0.0;
        }

        summary.recommendedRunTimeMinutes =
            (summary.totalFlowLh > 1e-12)
                ? (summary.requiredVolumeM3 * 1000.0 / summary.totalFlowLh) * 60.0
                : 0.0;
        summary.recommendedRunTime = minutesToRunTimeDuration(summary.recommendedRunTimeMinutes);

        // Flow-proportional zone allocations (DEC-10).
        const auto zones = collectZoneMemberships(project);
        for (const auto& zone : zones) {
            double zoneFlowInAreaLh = 0.0;
            bool hasOutletInArea = false;
            for (EntityId outId : zone.outletIds) {
                const auto fIt = outletFlowInArea.find(outId);
                if (fIt != outletFlowInArea.end()) {
                    hasOutletInArea = true;
                    zoneFlowInAreaLh += fIt->second;
                }
            }
            if (!hasOutletInArea) {
                continue;
            }
            const double fraction = (summary.totalFlowLh > 1e-12)
                                        ? (zoneFlowInAreaLh / summary.totalFlowLh)
                                        : 0.0;
            ZoneAreaAllocation alloc;
            alloc.controlValveId = zone.controlValveId;
            alloc.zoneName = zone.zoneName;
            alloc.zoneFlowLh = zoneFlowInAreaLh;
            alloc.contributingAreaM2 = summary.netAreaM2 * fraction;
            alloc.appliedDepthM = summary.requiredDepthM;
            alloc.appliedVolumeM3 = summary.requiredVolumeM3 * fraction;
            alloc.recommendedRunTime = summary.recommendedRunTime;
            summary.zoneAllocations.push_back(std::move(alloc));
        }

        return Result<AreaWaterSummary>::success(std::move(summary));
    }

    std::vector<AreaWaterSummary> computeAllAreaSummaries(const Project& project) const override {
        std::vector<AreaWaterSummary> summaries;
        for (const auto& [id, ent] : project.entities) {
            if (std::holds_alternative<IrrigationAreaEntity>(ent)) {
                auto res = computeAreaWaterSummary(project, id);
                if (res.ok()) {
                    summaries.push_back(std::move(*res.value));
                }
            }
        }
        return summaries;
    }

    Status applyRecommendedRunTimes(Project& project) const override {
        const auto summaries = computeAllAreaSummaries(project);
        for (const auto& summary : summaries) {
            for (const auto& alloc : summary.zoneAllocations) {
                if (auto* ent = project.findEntityMutable(alloc.controlValveId)) {
                    if (auto* cv = std::get_if<ControlValveEntity>(ent)) {
                        cv->runTime = alloc.recommendedRunTime;
                    }
                }
            }
        }
        return Status::success();
    }

    ShowFlowSummary computeShowFlowLasso(const Project& project,
                                         const std::vector<Point2D>& lassoPolygon) const override {
        ShowFlowSummary summary;
        const std::vector<Point2D> ring = normalizeRing(lassoPolygon);
        summary.planAreaM2 = polygonAbsAreaRing(ring);
        if (ring.size() < 3) {
            return summary;
        }

        for (const auto& [_, ent] : project.entities) {
            if (const auto* outlet = std::get_if<OutletEntity>(&ent)) {
                if (pointInOrOnRing(outlet->position, ring, kBoundaryTol)) {
                    ++summary.outletCount;
                    summary.totalNominalFlowLh += outlet->flowLh;
                }
            } else if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
                if (tape->vertices.size() < 2) {
                    continue;
                }
                const TapeCatalogItem* tCat = nullptr;
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tape->catalogTapeId) {
                        tCat = &tc;
                        break;
                    }
                }
                if (tCat == nullptr) {
                    continue;
                }
                double sdr = tCat->nominalSdrLphPer100m;
                if (sdr <= 0.0 && tCat->emitterConstantK > 0.0 && tCat->emitterSpacingM > 0.0) {
                    const double pNom = tape->inletPressureM > 0.0
                                            ? tape->inletPressureM
                                            : tCat->defaultInletPressureM;
                    if (pNom > 0.0) {
                        const double qEmitLh =
                            tCat->emitterConstantK * std::pow(pNom, tCat->emitterIndexN);
                        sdr = computeTapeNominalSdrLphPer100m(qEmitLh, tCat->emitterSpacingM);
                    }
                }
                if (sdr <= 0.0) {
                    continue;
                }
                // METHODS_AND_ALGORITHMS.md §7.3: exact segment-vs-ring clipping for
                // partial tape flow and <= 2-crossing rule.
                double lenInside2d = 0.0;
                int boundaryCrossings = 0;
                const std::size_t rn = ring.size();
                for (std::size_t i = 1; i < tape->vertices.size(); ++i) {
                    const Point2D& a = tape->vertices[i - 1];
                    const Point2D& b = tape->vertices[i];
                    const double dx = b.x - a.x;
                    const double dy = b.y - a.y;
                    const double segLen = std::hypot(dx, dy);
                    if (segLen <= 1e-12) {
                        continue;
                    }
                    std::vector<double> ts;
                    ts.push_back(0.0);
                    ts.push_back(1.0);
                    for (std::size_t e = 0; e < rn; ++e) {
                        const Point2D& c = ring[e];
                        const Point2D& d = ring[(e + 1) % rn];
                        const double ex = d.x - c.x;
                        const double ey = d.y - c.y;
                        const double denom = dx * ey - dy * ex;
                        if (std::abs(denom) <= 1e-12) {
                            continue;
                        }
                        const double acx = c.x - a.x;
                        const double acy = c.y - a.y;
                        const double t = (acx * ey - acy * ex) / denom;
                        const double u = (acx * dy - acy * dx) / denom;
                        if (t > 1e-9 && t < 1.0 - 1e-9 && u >= -1e-9 && u <= 1.0 + 1e-9) {
                            ts.push_back(t);
                        }
                    }
                    std::sort(ts.begin(), ts.end());
                    std::vector<double> uniq;
                    for (double t : ts) {
                        if (uniq.empty() || t - uniq.back() > 1e-7) {
                            uniq.push_back(t);
                        }
                    }
                    // Count distinct interior crossings on this segment.
                    if (uniq.size() > 2) {
                        boundaryCrossings += static_cast<int>(uniq.size() - 2);
                    }
                    for (std::size_t k = 1; k < uniq.size(); ++k) {
                        const double tMid = 0.5 * (uniq[k - 1] + uniq[k]);
                        const Point2D mid{a.x + tMid * dx, a.y + tMid * dy};
                        if (pointInOrOnRing(mid, ring, kBoundaryTol)) {
                            lenInside2d += (uniq[k] - uniq[k - 1]) * segLen;
                        }
                    }
                }
                if (boundaryCrossings > 2) {
                    ++summary.skippedMultiCrossingTapeCount;
                    Diagnostic diag;
                    diag.severity = DiagnosticSeverity::Warning;
                    diag.code = ErrorCode::ValidationFailed;
                    diag.ruleId = "SHOWFLOW-TAPE-CROSSINGS";
                    diag.entityId = tape->base.uid;
                    diag.message =
                        "Tape crosses the Show Flow lasso more than twice (" +
                        std::to_string(boundaryCrossings) +
                        " crossings) and was excluded from flow total.";
                    summary.diagnostics.push_back(std::move(diag));
                    continue;
                }
                if (lenInside2d > 0.0) {
                    ++summary.tapeCount;
                    ++summary.outletCount;
                    summary.totalNominalFlowLh += (lenInside2d / 100.0) * sdr;
                }
            }
        }

        summary.totalNominalFlowLs = summary.totalNominalFlowLh / 3600.0;
        summary.meanPrecipitationRateMmh = (summary.planAreaM2 > 1e-12)
                                               ? (summary.totalNominalFlowLh / summary.planAreaM2)
                                               : 0.0;
        return summary;
    }
};

}  // namespace

std::vector<Point2D> simplifyPolylineDouglasPeucker(
    const std::vector<Point2D>& points,
    double toleranceM) {
    if (!isFiniteDouble(toleranceM) || toleranceM <= 0.0 || points.size() <= 2) {
        return points;
    }

    // Preserve closed polygon rings by splitting at the vertex farthest from the start point.
    if (points.size() >= 4 && dist2D(points.front(), points.back()) <= kGeomEps) {
        std::size_t farIdx = 0;
        double maxDistSq = -1.0;
        for (std::size_t i = 1; i + 1 < points.size(); ++i) {
            const double d2 = distSq2D(points.front(), points[i]);
            if (d2 > maxDistSq) {
                maxDistSq = d2;
                farIdx = i;
            }
        }
        if (farIdx > 0 && farIdx + 1 < points.size()) {
            const std::vector<Point2D> firstHalf(points.begin(), points.begin() + static_cast<std::ptrdiff_t>(farIdx + 1));
            const std::vector<Point2D> secondHalf(points.begin() + static_cast<std::ptrdiff_t>(farIdx), points.end());
            auto s1 = simplifyOpenDouglasPeucker(firstHalf, toleranceM);
            auto s2 = simplifyOpenDouglasPeucker(secondHalf, toleranceM);
            if (!s2.empty()) {
                s1.insert(s1.end(), s2.begin() + 1, s2.end());
            }
            return s1;
        }
    }

    return simplifyOpenDouglasPeucker(points, toleranceM);
}

double computePipe3DLengthM(const Point2D& a, double zA, const Point2D& b, double zB) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double dz = zB - zA;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::unique_ptr<ITerrainEngine> createTerrainEngine() {
    return std::make_unique<TerrainEngine>();
}

std::unique_ptr<IIrrigationAreaEngine> createIrrigationAreaEngine() {
    return std::make_unique<IrrigationAreaEngine>();
}

}  // namespace irrigation::core
