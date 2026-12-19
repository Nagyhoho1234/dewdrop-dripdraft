// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/cad_editing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <queue>
#include <string_view>
#include <unordered_set>

#include "irrigation/contracts/validation.hpp"

namespace irrigation::core {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kEps = 1e-9;
constexpr double kAngleTolDeg = 1e-6;
constexpr double kLineWidthTol = 1e-6;

[[nodiscard]] double degToRad(double deg) noexcept { return deg * (kPi / 180.0); }
[[nodiscard]] double radToDeg(double rad) noexcept { return rad * (180.0 / kPi); }

[[nodiscard]] double normalizeAngleDeg(double deg) noexcept {
    double a = std::fmod(deg, 360.0);
    if (a < 0.0) {
        a += 360.0;
    }
    if (std::abs(a - 360.0) < 1e-12) {
        a = 0.0;
    }
    return a;
}

[[nodiscard]] double distSq(const Point2D& a, const Point2D& b) noexcept {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    return dx * dx + dy * dy;
}

[[nodiscard]] double dist(const Point2D& a, const Point2D& b) noexcept {
    return std::sqrt(distSq(a, b));
}

[[nodiscard]] double dot(const Point2D& a, const Point2D& b) noexcept {
    return a.x * b.x + a.y * b.y;
}

[[nodiscard]] double cross(const Point2D& a, const Point2D& b) noexcept {
    return a.x * b.y - a.y * b.x;
}

[[nodiscard]] Point2D addPt(const Point2D& a, const Point2D& b) noexcept {
    return {a.x + b.x, a.y + b.y};
}

[[nodiscard]] Point2D subPt(const Point2D& a, const Point2D& b) noexcept {
    return {a.x - b.x, a.y - b.y};
}

[[nodiscard]] Point2D scalePt(const Point2D& p, double s) noexcept {
    return {p.x * s, p.y * s};
}

[[nodiscard]] Point2D rotateAround(const Point2D& pt, const Point2D& pivot, double angleDeg) noexcept {
    const double r = degToRad(angleDeg);
    const double c = std::cos(r);
    const double s = std::sin(r);
    const double dx = pt.x - pivot.x;
    const double dy = pt.y - pivot.y;
    return {pivot.x + dx * c - dy * s, pivot.y + dx * s + dy * c};
}

[[nodiscard]] Point2D mirrorPoint(const Point2D& p, const Point2D& axisA, const Point2D& unitDir) noexcept {
    const Point2D v = subPt(p, axisA);
    const double proj = dot(v, unitDir);
    const Point2D foot = addPt(axisA, scalePt(unitDir, proj));
    return subPt(scalePt(foot, 2.0), p);
}

[[nodiscard]] bool angleOnArc(double angleDeg, double startAngleDeg, double includedAngleDeg) noexcept {
    if (std::abs(includedAngleDeg) >= 360.0 - kAngleTolDeg) {
        return true;
    }
    if (includedAngleDeg >= 0.0) {
        const double delta = normalizeAngleDeg(angleDeg - startAngleDeg);
        return delta <= includedAngleDeg + kAngleTolDeg || delta >= 360.0 - kAngleTolDeg;
    }
    const double delta = normalizeAngleDeg(startAngleDeg - angleDeg);
    return delta <= (-includedAngleDeg) + kAngleTolDeg || delta >= 360.0 - kAngleTolDeg;
}

[[nodiscard]] bool isDrawingType(EntityType t) noexcept {
    return t == EntityType::GeometricPrimitive || t == EntityType::RasterImage;
}

[[nodiscard]] bool isHydraulicType(EntityType t) noexcept {
    switch (t) {
        case EntityType::WaterSupply:
        case EntityType::Pipe:
        case EntityType::Tape:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
        case EntityType::HydraulicJunction:
        case EntityType::IrrigationArea:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] bool isElectricalType(EntityType t) noexcept {
    switch (t) {
        case EntityType::Wire:
        case EntityType::Controller:
        case EntityType::Light:
        case EntityType::MiscElectrical:
        case EntityType::ElectricalJunction:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] bool isLayerVisible(const Project& project, const std::string& layerName) {
    if (layerName.empty()) {
        return true;
    }
    for (const auto& layer : project.layers) {
        if (layer.name == layerName) {
            return layer.show;
        }
    }
    return true;
}

[[nodiscard]] std::optional<Point2D> tryGetNodePosition(const Project& project, EntityId id) {
    const EntityVariant* ent = project.findEntity(id);
    if (!ent) {
        return std::nullopt;
    }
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
        *ent);
}

[[nodiscard]] BoundingBox2D normalizeBox(const BoundingBox2D& box) noexcept {
    BoundingBox2D out;
    out.min.x = std::min(box.min.x, box.max.x);
    out.max.x = std::max(box.min.x, box.max.x);
    out.min.y = std::min(box.min.y, box.max.y);
    out.max.y = std::max(box.min.y, box.max.y);
    out.valid = true;
    return out;
}

[[nodiscard]] BoundingBox2D entityBoundsInProject(const Project& project, const EntityVariant& ent) {
    if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
        BoundingBox2D b;
        if (auto pA = tryGetNodePosition(project, pipe->startNodeId)) b.expand(*pA);
        if (auto pB = tryGetNodePosition(project, pipe->endNodeId)) b.expand(*pB);
        return b;
    }
    if (const auto* wire = std::get_if<WireEntity>(&ent)) {
        BoundingBox2D b;
        if (auto pA = tryGetNodePosition(project, wire->startNodeId)) b.expand(*pA);
        if (auto pB = tryGetNodePosition(project, wire->endNodeId)) b.expand(*pB);
        return b;
    }
    return computeEntityBounds(ent);
}

[[nodiscard]] Point2D closestPointOnSeg(const Point2D& p, const Point2D& a, const Point2D& b, double& outT) noexcept {
    const Point2D ab = subPt(b, a);
    const double lenSq = dot(ab, ab);
    if (lenSq <= 1e-18) {
        outT = 0.0;
        return a;
    }
    outT = std::clamp(dot(subPt(p, a), ab) / lenSq, 0.0, 1.0);
    return addPt(a, scalePt(ab, outT));
}

[[nodiscard]] double pointToSegDist(const Point2D& p, const Point2D& a, const Point2D& b) noexcept {
    double t = 0.0;
    return dist(p, closestPointOnSeg(p, a, b, t));
}

[[nodiscard]] bool onSegment(const Point2D& p, const Point2D& a, const Point2D& b) noexcept {
    return p.x >= std::min(a.x, b.x) - kEps && p.x <= std::max(a.x, b.x) + kEps &&
           p.y >= std::min(a.y, b.y) - kEps && p.y <= std::max(a.y, b.y) + kEps;
}

[[nodiscard]] bool segmentsIntersect(const Point2D& a, const Point2D& b, const Point2D& c, const Point2D& d) noexcept {
    const double d1 = cross(subPt(d, c), subPt(a, c));
    const double d2 = cross(subPt(d, c), subPt(b, c));
    const double d3 = cross(subPt(b, a), subPt(c, a));
    const double d4 = cross(subPt(b, a), subPt(d, a));

    if (((d1 > kEps && d2 < -kEps) || (d1 < -kEps && d2 > kEps)) &&
        ((d3 > kEps && d4 < -kEps) || (d3 < -kEps && d4 > kEps))) {
        return true;
    }
    if (std::abs(d1) <= kEps && onSegment(a, c, d)) return true;
    if (std::abs(d2) <= kEps && onSegment(b, c, d)) return true;
    if (std::abs(d3) <= kEps && onSegment(c, a, b)) return true;
    if (std::abs(d4) <= kEps && onSegment(d, a, b)) return true;
    return false;
}

[[nodiscard]] bool pointInPolygon(const Point2D& p, const std::vector<Point2D>& poly) noexcept {
    if (poly.size() < 3) {
        return false;
    }
    bool inside = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Point2D& pi = poly[i];
        const Point2D& pj = poly[j];
        if (pointToSegDist(p, pj, pi) <= kEps) {
            return true;
        }
        const bool intersects = ((pi.y > p.y) != (pj.y > p.y)) &&
                                (p.x < (pj.x - pi.x) * (p.y - pi.y) / (pj.y - pi.y) + pi.x);
        if (intersects) {
            inside = !inside;
        }
    }
    return inside;
}

struct SegPair {
    Point2D a;
    Point2D b;
};

struct CircleArcGeom {
    Point2D center;
    double radius = 0.0;
    double startAngleDeg = 0.0;
    double includedAngleDeg = 360.0;
    bool isFullCircle = true;

    [[nodiscard]] bool containsAngle(double angDeg) const noexcept {
        return isFullCircle || angleOnArc(angDeg, startAngleDeg, includedAngleDeg);
    }

    [[nodiscard]] Point2D pointAtDeg(double angDeg) const noexcept {
        const double r = degToRad(angDeg);
        return {center.x + radius * std::cos(r), center.y + radius * std::sin(r)};
    }
};

struct EntityGeometry {
    std::vector<SegPair> segments;
    std::vector<Point2D> points;
    std::vector<Point2D> endpoints;
    std::optional<CircleArcGeom> circleArc;
    bool isFilledPolygon = false;
    std::vector<Point2D> fillPoly;
};

void addPolyEdges(EntityGeometry& g, const std::vector<Point2D>& pts, bool closed) {
    for (const auto& pt : pts) {
        g.points.push_back(pt);
    }
    if (!pts.empty()) {
        if (closed) {
            for (const auto& pt : pts) g.endpoints.push_back(pt);
        } else {
            g.endpoints.push_back(pts.front());
            if (pts.size() > 1) g.endpoints.push_back(pts.back());
        }
    }
    if (pts.size() < 2) {
        return;
    }
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        g.segments.push_back({pts[i], pts[i + 1]});
    }
    if (closed && pts.size() >= 3) {
        g.segments.push_back({pts.back(), pts.front()});
    }
}

[[nodiscard]] EntityGeometry extractEntityGeometry(const Project& project, const EntityVariant& ent) {
    EntityGeometry g;
    std::visit(
        [&](const auto& e) {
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
                g.points.push_back(e.position);
                g.endpoints.push_back(e.position);
            } else if constexpr (std::is_same_v<T, PipeEntity> ||
                                 std::is_same_v<T, WireEntity>) {
                const auto pA = tryGetNodePosition(project, e.startNodeId);
                const auto pB = tryGetNodePosition(project, e.endNodeId);
                if (pA && pB) {
                    g.points = {*pA, *pB};
                    g.endpoints = {*pA, *pB};
                    g.segments.push_back({*pA, *pB});
                }
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                addPolyEdges(g, e.vertices, true);
                g.isFilledPolygon = e.vertices.size() >= 3;
                g.fillPoly = e.vertices;
            } else if constexpr (std::is_same_v<T, ContourEntity> ||
                                 std::is_same_v<T, TapeEntity>) {
                addPolyEdges(g, e.vertices, false);
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                const Point2D c0 = e.origin;
                const Point2D c1 = rotateAround({e.origin.x + e.widthM, e.origin.y}, e.origin, e.rotationDeg);
                const Point2D c2 = rotateAround({e.origin.x + e.widthM, e.origin.y + e.heightM}, e.origin, e.rotationDeg);
                const Point2D c3 = rotateAround({e.origin.x, e.origin.y + e.heightM}, e.origin, e.rotationDeg);
                addPolyEdges(g, {c0, c1, c2, c3}, true);
                g.isFilledPolygon = true;
                g.fillPoly = {c0, c1, c2, c3};
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                switch (e.kind) {
                    case GeometricPrimitiveKind::Point:
                    case GeometricPrimitiveKind::Text:
                    case GeometricPrimitiveKind::Symbol:
                        if (!e.points.empty()) {
                            g.points.push_back(e.points.front());
                            g.endpoints.push_back(e.points.front());
                        }
                        break;
                    case GeometricPrimitiveKind::Circle:
                        if (!e.points.empty() && e.radiusA > kEps) {
                            g.circleArc = CircleArcGeom{e.points.front(), e.radiusA, 0.0, 360.0, true};
                            for (double a : {0.0, 90.0, 180.0, 270.0}) {
                                g.points.push_back(g.circleArc->pointAtDeg(a));
                            }
                        }
                        break;
                    case GeometricPrimitiveKind::Arc:
                        if (!e.points.empty() && e.radiusA > kEps) {
                            CircleArcGeom arc{e.points.front(), e.radiusA, e.startAngleDeg, e.includedAngleDeg,
                                              std::abs(e.includedAngleDeg) >= 360.0 - kAngleTolDeg};
                            g.circleArc = arc;
                            const Point2D sPt = arc.pointAtDeg(arc.startAngleDeg);
                            const Point2D ePt = arc.pointAtDeg(arc.startAngleDeg + arc.includedAngleDeg);
                            g.endpoints = {sPt, ePt};
                            g.points = {sPt, ePt};
                            for (double a : {0.0, 90.0, 180.0, 270.0}) {
                                if (arc.containsAngle(a)) {
                                    g.points.push_back(arc.pointAtDeg(a));
                                }
                            }
                        } else {
                            addPolyEdges(g, e.points, false);
                        }
                        break;
                    case GeometricPrimitiveKind::Ellipse:
                        if (!e.points.empty() && e.radiusA > kEps && e.radiusB > kEps) {
                            constexpr int kSegs = 48;
                            std::vector<Point2D> pts;
                            pts.reserve(kSegs);
                            for (int i = 0; i < kSegs; ++i) {
                                const double t = (2.0 * kPi * static_cast<double>(i)) / static_cast<double>(kSegs);
                                const Point2D local{e.radiusA * std::cos(t), e.radiusB * std::sin(t)};
                                pts.push_back(rotateAround(addPt(e.points.front(), local), e.points.front(), e.rotationDeg));
                            }
                            addPolyEdges(g, pts, true);
                        }
                        break;
                    case GeometricPrimitiveKind::Rectangle:
                    case GeometricPrimitiveKind::Polygon:
                    case GeometricPrimitiveKind::Hatch:
                    case GeometricPrimitiveKind::Fill:
                        addPolyEdges(g, e.points, true);
                        if (e.kind == GeometricPrimitiveKind::Fill && e.points.size() >= 3) {
                            g.isFilledPolygon = true;
                            g.fillPoly = e.points;
                        }
                        break;
                    default:
                        addPolyEdges(g, e.points, e.closed);
                        break;
                }
            }
        },
        ent);
    return g;
}

[[nodiscard]] double pointToCircleArcDist(const Point2D& p, const CircleArcGeom& c) noexcept {
    const double d = dist(p, c.center);
    if (c.isFullCircle) {
        return std::abs(d - c.radius);
    }
    if (d > kEps) {
        const double ang = normalizeAngleDeg(radToDeg(std::atan2(p.y - c.center.y, p.x - c.center.x)));
        if (c.containsAngle(ang)) {
            return std::abs(d - c.radius);
        }
    }
    return std::min(dist(p, c.pointAtDeg(c.startAngleDeg)),
                    dist(p, c.pointAtDeg(c.startAngleDeg + c.includedAngleDeg)));
}

[[nodiscard]] double pointToEntityDist(const Project& project, const EntityVariant& ent, const Point2D& p) {
    const EntityGeometry g = extractEntityGeometry(project, ent);
    double best = std::numeric_limits<double>::max();
    if (g.isFilledPolygon && pointInPolygon(p, g.fillPoly)) {
        return 0.0;
    }
    for (const auto& pt : g.points) {
        best = std::min(best, dist(p, pt));
    }
    for (const auto& seg : g.segments) {
        best = std::min(best, pointToSegDist(p, seg.a, seg.b));
    }
    if (g.circleArc.has_value()) {
        best = std::min(best, pointToCircleArcDist(p, *g.circleArc));
    }
    return best;
}

[[nodiscard]] std::vector<Point2D> intersectSegWithCircleArc(const Point2D& a,
                                                           const Point2D& b,
                                                           const CircleArcGeom& c) {
    std::vector<Point2D> out;
    const Point2D d = subPt(b, a);
    const Point2D f = subPt(a, c.center);
    const double A = dot(d, d);
    if (A <= 1e-18) {
        return out;
    }
    const double B = 2.0 * dot(f, d);
    const double C = dot(f, f) - c.radius * c.radius;
    double disc = B * B - 4.0 * A * C;
    if (disc < -1e-9) {
        return out;
    }
    disc = std::max(0.0, disc);
    const double sqrtD = std::sqrt(disc);
    const double ts[2] = {(-B - sqrtD) / (2.0 * A), (-B + sqrtD) / (2.0 * A)};
    const int n = (disc < 1e-12) ? 1 : 2;
    for (int i = 0; i < n; ++i) {
        if (ts[i] >= -1e-7 && ts[i] <= 1.0 + 1e-7) {
            const Point2D pt = addPt(a, scalePt(d, std::clamp(ts[i], 0.0, 1.0)));
            const double ang = normalizeAngleDeg(radToDeg(std::atan2(pt.y - c.center.y, pt.x - c.center.x)));
            if (c.containsAngle(ang)) {
                out.push_back(pt);
            }
        }
    }
    return out;
}

[[nodiscard]] std::optional<Point2D> intersectLineLine(const Point2D& a1,
                                                       const Point2D& a2,
                                                       const Point2D& b1,
                                                       const Point2D& b2) noexcept {
    const Point2D r = subPt(a2, a1);
    const Point2D s = subPt(b2, b1);
    const double denom = cross(r, s);
    if (std::abs(denom) < 1e-12) {
        return std::nullopt;
    }
    const double t = cross(subPt(b1, a1), s) / denom;
    return addPt(a1, scalePt(r, t));
}

[[nodiscard]] std::optional<Point2D> intersectSegSegPt(const Point2D& a1,
                                                       const Point2D& a2,
                                                       const Point2D& b1,
                                                       const Point2D& b2) noexcept {
    const Point2D r = subPt(a2, a1);
    const Point2D s = subPt(b2, b1);
    const double denom = cross(r, s);
    if (std::abs(denom) < 1e-12) {
        return std::nullopt;
    }
    const Point2D qp = subPt(b1, a1);
    const double t = cross(qp, s) / denom;
    const double u = cross(qp, r) / denom;
    if (t >= -1e-7 && t <= 1.0 + 1e-7 && u >= -1e-7 && u <= 1.0 + 1e-7) {
        return addPt(a1, scalePt(r, std::clamp(t, 0.0, 1.0)));
    }
    return std::nullopt;
}

[[nodiscard]] bool circleArcCrossesBox(const CircleArcGeom& c, const BoundingBox2D& box) noexcept {
    if (c.isFullCircle) {
        const Point2D closest{
            std::clamp(c.center.x, box.min.x, box.max.x),
            std::clamp(c.center.y, box.min.y, box.max.y)};
        if (dist(closest, c.center) > c.radius + kEps) {
            return false;
        }
        // Check that box is not strictly inside the circle with no edge intersection.
        const double d0 = dist(c.center, {box.min.x, box.min.y});
        const double d1 = dist(c.center, {box.max.x, box.min.y});
        const double d2 = dist(c.center, {box.max.x, box.max.y});
        const double d3 = dist(c.center, {box.min.x, box.max.y});
        const double maxCornerDist = std::max({d0, d1, d2, d3});
        // A box lying strictly inside a larger circle (even around its centre) is not crossed.
        return maxCornerDist >= c.radius - kEps;
    }
    const Point2D corners[4] = {
        {box.min.x, box.min.y},
        {box.max.x, box.min.y},
        {box.max.x, box.max.y},
        {box.min.x, box.max.y}};
    if (box.contains(c.pointAtDeg(c.startAngleDeg)) ||
        box.contains(c.pointAtDeg(c.startAngleDeg + c.includedAngleDeg))) {
        return true;
    }
    for (double a : {0.0, 90.0, 180.0, 270.0}) {
        if (c.containsAngle(a) && box.contains(c.pointAtDeg(a))) {
            return true;
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (!intersectSegWithCircleArc(corners[i], corners[(i + 1) % 4], c).empty()) {
            return true;
        }
    }
    return false;
}

class SelectionEngine final : public ISelectionEngine {
public:
    std::vector<SelectionHit> hitTest(const Project& project,
                                      const Point2D& point,
                                      double toleranceM,
                                      const SelectionFilter& filter,
                                      bool visibleLayersOnly) const override {
        std::vector<SelectionHit> hits;
        for (const auto& [id, ent] : project.entities) {
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            const double d = pointToEntityDist(project, ent, point);
            if (d <= toleranceM + 1e-12) {
                hits.push_back({id, d});
            }
        }
        std::sort(hits.begin(), hits.end(), [](const SelectionHit& a, const SelectionHit& b) {
            if (std::abs(a.distanceM - b.distanceM) > 1e-12) {
                return a.distanceM < b.distanceM;
            }
            return a.id < b.id;
        });
        return hits;
    }

    std::vector<EntityId> selectWindow(const Project& project,
                                       const BoundingBox2D& rawBox,
                                       const SelectionFilter& filter,
                                       bool visibleLayersOnly) const override {
        const BoundingBox2D box = normalizeBox(rawBox);
        std::vector<EntityId> result;
        for (const auto& [id, ent] : project.entities) {
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            const BoundingBox2D b = entityBoundsInProject(project, ent);
            if (b.valid && box.contains(b.min) && box.contains(b.max)) {
                result.push_back(id);
            }
        }
        return result;
    }

    std::vector<EntityId> selectCrossing(const Project& project,
                                         const BoundingBox2D& rawBox,
                                         const SelectionFilter& filter,
                                         bool visibleLayersOnly) const override {
        const BoundingBox2D box = normalizeBox(rawBox);
        const Point2D corners[4] = {
            {box.min.x, box.min.y},
            {box.max.x, box.min.y},
            {box.max.x, box.max.y},
            {box.min.x, box.max.y}};

        std::vector<EntityId> result;
        for (const auto& [id, ent] : project.entities) {
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            const EntityGeometry g = extractEntityGeometry(project, ent);
            bool hit = false;
            for (const auto& pt : g.points) {
                if (box.contains(pt)) {
                    hit = true;
                    break;
                }
            }
            if (!hit) {
                for (const auto& seg : g.segments) {
                    if (box.contains(seg.a) || box.contains(seg.b)) {
                        hit = true;
                        break;
                    }
                    for (int i = 0; i < 4; ++i) {
                        if (segmentsIntersect(seg.a, seg.b, corners[i], corners[(i + 1) % 4])) {
                            hit = true;
                            break;
                        }
                    }
                    if (hit) break;
                }
            }
            if (!hit && g.circleArc.has_value()) {
                hit = circleArcCrossesBox(*g.circleArc, box);
            }
            if (!hit && g.isFilledPolygon) {
                for (const auto& c : corners) {
                    if (pointInPolygon(c, g.fillPoly)) {
                        hit = true;
                        break;
                    }
                }
            }
            if (hit) {
                result.push_back(id);
            }
        }
        return result;
    }

    std::vector<EntityId> selectLasso(const Project& project,
                                      const std::vector<Point2D>& polygon,
                                      const SelectionFilter& filter,
                                      bool visibleLayersOnly) const override {
        if (polygon.size() < 3) {
            return {};
        }
        std::vector<EntityId> result;
        for (const auto& [id, ent] : project.entities) {
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            const EntityGeometry g = extractEntityGeometry(project, ent);
            bool hit = false;
            for (const auto& pt : g.points) {
                if (pointInPolygon(pt, polygon)) {
                    hit = true;
                    break;
                }
            }
            if (!hit) {
                for (const auto& seg : g.segments) {
                    for (std::size_t i = 0; i < polygon.size(); ++i) {
                        if (segmentsIntersect(seg.a, seg.b, polygon[i], polygon[(i + 1) % polygon.size()])) {
                            hit = true;
                            break;
                        }
                    }
                    if (hit) break;
                }
            }
            if (!hit && g.circleArc.has_value()) {
                // Crossing selection: the lasso must touch the curve itself. A circle that merely
                // encloses the lasso (centre inside) is not selected; one entirely inside it
                // is already caught by its circumference sample points above.
                for (std::size_t i = 0; i < polygon.size(); ++i) {
                    if (!intersectSegWithCircleArc(polygon[i], polygon[(i + 1) % polygon.size()], *g.circleArc).empty()) {
                        hit = true;
                        break;
                    }
                }
            }
            if (hit) {
                result.push_back(id);
            }
        }
        return result;
    }

    std::vector<EntityId> selectAdjoining(const Project& project,
                                          EntityId seedId,
                                          double toleranceM,
                                          const SelectionFilter& filter) const override {
        const EntityVariant* seedEnt = project.findEntity(seedId);
        if (!seedEnt) {
            return {};
        }
        if (filter.isActive() && !filter.matches(*seedEnt)) {
            return {};
        }

        // Precompute endpoints for eligible entities.
        struct NodeEntry {
            EntityId id;
            std::vector<Point2D> endpoints;
        };
        std::vector<NodeEntry> entries;
        std::unordered_set<EntityId> visited;
        std::queue<EntityId> q;

        for (const auto& [id, ent] : project.entities) {
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            EntityGeometry g = extractEntityGeometry(project, ent);
            if (!g.endpoints.empty()) {
                entries.push_back({id, std::move(g.endpoints)});
            }
        }

        auto findEndpoints = [&](EntityId id) -> const std::vector<Point2D>* {
            for (const auto& ne : entries) {
                if (ne.id == id) return &ne.endpoints;
            }
            return nullptr;
        };

        visited.insert(seedId);
        q.push(seedId);

        while (!q.empty()) {
            const EntityId cur = q.front();
            q.pop();
            const auto* curPts = findEndpoints(cur);
            if (!curPts) {
                continue;
            }
            for (const auto& ne : entries) {
                if (visited.count(ne.id) > 0) {
                    continue;
                }
                bool shares = false;
                for (const auto& a : *curPts) {
                    for (const auto& b : ne.endpoints) {
                        if (dist(a, b) <= toleranceM + 1e-12) {
                            shares = true;
                            break;
                        }
                    }
                    if (shares) break;
                }
                if (shares) {
                    visited.insert(ne.id);
                    q.push(ne.id);
                }
            }
        }

        std::vector<EntityId> out(visited.begin(), visited.end());
        std::sort(out.begin(), out.end());
        return out;
    }

    std::vector<EntityId> selectAll(const Project& project,
                                    const SelectionFilter& filter,
                                    bool visibleLayersOnly) const override {
        std::vector<EntityId> out;
        for (const auto& [id, ent] : project.entities) {
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            out.push_back(id);
        }
        return out;
    }

    std::vector<EntityId> invertSelection(const Project& project,
                                          const std::vector<EntityId>& current,
                                          const SelectionFilter& filter,
                                          bool visibleLayersOnly) const override {
        std::unordered_set<EntityId> curSet(current.begin(), current.end());
        std::vector<EntityId> out;
        for (const auto& [id, ent] : project.entities) {
            if (curSet.count(id) > 0) {
                continue;
            }
            if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
                continue;
            }
            if (filter.isActive() && !filter.matches(ent)) {
                continue;
            }
            out.push_back(id);
        }
        return out;
    }
};

// ---------------- GeometryEditor helpers ----------------

std::vector<EntityId> deduplicateIds(const std::vector<EntityId>& ids) {
    std::unordered_set<EntityId> seen;
    std::vector<EntityId> out;
    out.reserve(ids.size());
    for (EntityId id : ids) {
        if (seen.insert(id).second) {
            out.push_back(id);
        }
    }
    return out;
}

Status rejectIfAnyHydraulic(const Project& project, const std::vector<EntityId>& ids, const char* opName,
                            bool allowTape = false) {
    // REQ-CMD-011: copies must not reuse connected hydraulic objects. A tape is "connected"
    // while its startNodeId refers to an existing node; a copy would stay attached to the
    // original node while its geometry moved away. Free (unattached) tapes may be copied.
    for (EntityId id : ids) {
        const EntityVariant* ent = project.findEntity(id);
        if (!ent) {
            return Status::failure(ErrorCode::NotFound, "Entity not found: " + std::to_string(id));
        }
        const EntityType t = getEntityType(*ent);
        if (allowTape && t == EntityType::Tape) {
            const auto& tape = std::get<TapeEntity>(*ent);
            if (tape.startNodeId != kInvalidEntityId && project.findEntity(tape.startNodeId)) {
                return Status::failure(ErrorCode::ValidationFailed,
                                       std::string(opName) +
                                           " is not permitted on a tape connected to a hydraulic node.");
            }
            continue;
        }
        if (isHydraulicType(t)) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   std::string(opName) + " is not permitted on hydraulic entities.");
        }
    }
    return Status::success();
}

void translateEntityInPlace(EntityVariant& ent, const Point2D& delta) {
    std::visit(
        [&](auto& e) {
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
                e.position.x += delta.x;
                e.position.y += delta.y;
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity> ||
                                 std::is_same_v<T, ContourEntity> ||
                                 std::is_same_v<T, TapeEntity>) {
                for (auto& v : e.vertices) {
                    v.x += delta.x;
                    v.y += delta.y;
                }
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                for (auto& pt : e.points) {
                    pt.x += delta.x;
                    pt.y += delta.y;
                }
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                e.origin.x += delta.x;
                e.origin.y += delta.y;
            }
        },
        ent);
}

void rotateEntityInPlace(EntityVariant& ent, const Point2D& pivot, double angleDeg) {
    std::visit(
        [&](auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity> ||
                          std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity>) {
                e.position = rotateAround(e.position, pivot, angleDeg);
                e.orientationDeg = normalizeAngleDeg(e.orientationDeg + angleDeg);
            } else if constexpr (std::is_same_v<T, OutletEntity>) {
                e.position = rotateAround(e.position, pivot, angleDeg);
                e.orientationDeg = normalizeAngleDeg(e.orientationDeg + angleDeg);
                if (e.wettedRadius.has_value()) {
                    e.wettedRadius->startAngleDeg = normalizeAngleDeg(e.wettedRadius->startAngleDeg + angleDeg);
                }
            } else if constexpr (std::is_same_v<T, SpotHeightEntity> ||
                                 std::is_same_v<T, ElectricalJunctionEntity>) {
                e.position = rotateAround(e.position, pivot, angleDeg);
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity> ||
                                 std::is_same_v<T, ContourEntity> ||
                                 std::is_same_v<T, TapeEntity>) {
                for (auto& v : e.vertices) {
                    v = rotateAround(v, pivot, angleDeg);
                }
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                for (auto& pt : e.points) {
                    pt = rotateAround(pt, pivot, angleDeg);
                }
                if (e.kind == GeometricPrimitiveKind::Arc) {
                    e.startAngleDeg = normalizeAngleDeg(e.startAngleDeg + angleDeg);
                } else if (e.kind == GeometricPrimitiveKind::Ellipse ||
                           e.kind == GeometricPrimitiveKind::Text ||
                           e.kind == GeometricPrimitiveKind::Symbol ||
                           e.kind == GeometricPrimitiveKind::Polygon) {
                    e.rotationDeg = normalizeAngleDeg(e.rotationDeg + angleDeg);
                }
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                e.origin = rotateAround(e.origin, pivot, angleDeg);
                e.rotationDeg = normalizeAngleDeg(e.rotationDeg + angleDeg);
            }
        },
        ent);
}

void mirrorEntityInPlace(EntityVariant& ent, const Point2D& axisA, const Point2D& unitDir, double axisAngleDeg) {
    std::visit(
        [&](auto& e) {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, SpotHeightEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                e.position = mirrorPoint(e.position, axisA, unitDir);
            } else if constexpr (std::is_same_v<T, ControllerEntity> ||
                                 std::is_same_v<T, LightEntity> ||
                                 std::is_same_v<T, MiscElectricalEntity>) {
                e.position = mirrorPoint(e.position, axisA, unitDir);
                e.orientationDeg = normalizeAngleDeg(2.0 * axisAngleDeg - e.orientationDeg);
            } else if constexpr (std::is_same_v<T, ContourEntity> ||
                                 std::is_same_v<T, TapeEntity>) {
                for (auto& v : e.vertices) {
                    v = mirrorPoint(v, axisA, unitDir);
                }
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                if (e.kind == GeometricPrimitiveKind::Arc && !e.points.empty() && e.radiusA > kEps) {
                    const double sRad = degToRad(e.startAngleDeg);
                    const Point2D startPt{e.points.front().x + e.radiusA * std::cos(sRad),
                                          e.points.front().y + e.radiusA * std::sin(sRad)};
                    const Point2D newCenter = mirrorPoint(e.points.front(), axisA, unitDir);
                    const Point2D newStart = mirrorPoint(startPt, axisA, unitDir);
                    e.points.front() = newCenter;
                    e.startAngleDeg = normalizeAngleDeg(radToDeg(std::atan2(newStart.y - newCenter.y,
                                                                             newStart.x - newCenter.x)));
                    e.includedAngleDeg = -e.includedAngleDeg;
                } else {
                    for (auto& pt : e.points) {
                        pt = mirrorPoint(pt, axisA, unitDir);
                    }
                    if (e.kind == GeometricPrimitiveKind::Ellipse ||
                        e.kind == GeometricPrimitiveKind::Text ||
                        e.kind == GeometricPrimitiveKind::Symbol ||
                        e.kind == GeometricPrimitiveKind::Polygon) {
                        e.rotationDeg = normalizeAngleDeg(2.0 * axisAngleDeg - e.rotationDeg);
                    }
                }
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                // The rectangle spans origin + [0,w] x [0,h] in a frame rotated by rotationDeg.
                // Mirroring maps the local x axis to angle (2a - rot) and reverses the local y
                // axis, so the mirrored rectangle's lower-left corner is the image of the
                // ORIGINAL TOP-LEFT corner (origin + h * local-y), not of the original origin.
                const double rotRad = degToRad(e.rotationDeg);
                const Point2D topLeft{e.origin.x - e.heightM * std::sin(rotRad),
                                      e.origin.y + e.heightM * std::cos(rotRad)};
                e.origin = mirrorPoint(topLeft, axisA, unitDir);
                e.rotationDeg = normalizeAngleDeg(2.0 * axisAngleDeg - e.rotationDeg);
                e.flipVertical = !e.flipVertical;
            }
        },
        ent);
}

// Entities a topology-preserving Move/Rotate transforms: a pipe or wire moves its end
// nodes, a tape moves itself and its feed node, anything else moves itself.
Status collectRigidTransformSet(const Project& project,
                                const std::vector<EntityId>& ids,
                                std::unordered_set<EntityId>& out) {
    for (EntityId id : ids) {
        const EntityVariant* ent = project.findEntity(id);
        if (!ent) {
            return Status::failure(ErrorCode::NotFound, "Entity not found: " + std::to_string(id));
        }
        if (const auto* pipe = std::get_if<PipeEntity>(ent)) {
            out.insert(pipe->startNodeId);
            out.insert(pipe->endNodeId);
        } else if (const auto* wire = std::get_if<WireEntity>(ent)) {
            out.insert(wire->startNodeId);
            out.insert(wire->endNodeId);
        } else if (const auto* tape = std::get_if<TapeEntity>(ent)) {
            out.insert(id);
            if (tape->startNodeId != kInvalidEntityId) {
                out.insert(tape->startNodeId);
            }
        } else {
            out.insert(id);
        }
    }
    return Status::success();
}

// Tapes that are not transformed themselves but start at a transformed node: their first
// vertex is the inlet and must follow the node (the rest of the tape stays put).
std::vector<EntityId> tapesFollowingNodes(const Project& project,
                                          const std::unordered_set<EntityId>& transformed) {
    std::vector<EntityId> out;
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* tape = std::get_if<TapeEntity>(&ent)) {
            if (!transformed.contains(uid) && transformed.contains(tape->startNodeId)) {
                out.push_back(uid);
            }
        }
    }
    return out;
}

// Pipes with exactly one transformed end node are stretched; their auto-labels are
// removed (MENUS_AND_COMMANDS / GUI spec).
void removeAutoLabelsOfStretchedPipes(Project& project,
                                      const std::unordered_set<EntityId>& transformed) {
    std::unordered_set<EntityId> stretchedPipes;
    for (const auto& [uid, ent] : project.entities) {
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            const bool startMoves = transformed.contains(pipe->startNodeId);
            const bool endMoves = transformed.contains(pipe->endNodeId);
            if (startMoves != endMoves) {
                stretchedPipes.insert(uid);
            }
        }
    }
    if (stretchedPipes.empty()) {
        return;
    }
    std::vector<EntityId> labelsToRemove;
    constexpr std::string_view kPrefix = "AUTO_LABEL;TARGET=";
    for (const auto& [uid, ent] : project.entities) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent);
        if (!geo || geo->kind != GeometricPrimitiveKind::Text || geo->styleName != "AUTO_LABEL") {
            continue;
        }
        const std::string& attrs = geo->base.userAttributes;
        if (attrs.rfind(kPrefix, 0) != 0) {
            continue;
        }
        const std::size_t startPos = kPrefix.size();
        const std::size_t endPos = attrs.find(';', startPos);
        const std::string idList = attrs.substr(
            startPos, endPos == std::string::npos ? std::string::npos : (endPos - startPos));
        std::size_t pos = 0;
        bool matchesStretched = false;
        while (pos < idList.size()) {
            const std::size_t comma = idList.find(',', pos);
            const std::string tok =
                idList.substr(pos, comma == std::string::npos ? std::string::npos : (comma - pos));
            if (!tok.empty()) {
                char* endPtr = nullptr;
                const unsigned long long parsed = std::strtoull(tok.c_str(), &endPtr, 10);
                if (endPtr != tok.c_str() && *endPtr == '\0' &&
                    stretchedPipes.contains(static_cast<EntityId>(parsed))) {
                    matchesStretched = true;
                    break;
                }
            }
            if (comma == std::string::npos) {
                break;
            }
            pos = comma + 1;
        }
        if (matchesStretched) {
            labelsToRemove.push_back(uid);
        }
    }
    for (EntityId labelId : labelsToRemove) {
        project.entities.erase(labelId);
    }
}

[[nodiscard]] bool matchesChangeSpec(const GeometricPrimitiveEntity& e, const ChangeTypeMatchSpec& m) {
    if (m.layerName.has_value() && e.base.layer != *m.layerName) return false;
    if (m.color.has_value() && e.color != *m.color) return false;
    if (m.lineType.has_value() && e.lineType != *m.lineType) return false;
    if (m.lineWidth.has_value() && std::abs(e.lineWidth - *m.lineWidth) > kLineWidthTol) return false;
    if (m.geometricKind.has_value() && e.kind != *m.geometricKind) return false;
    return true;
}

class GeometryEditor final : public IGeometryEditor {
public:
    GeometryEditor() : validator_(createProjectValidator()) {}

    Status deleteEntities(Project& project, const std::vector<EntityId>& ids) const override {
        const auto unique = deduplicateIds(ids);
        for (EntityId id : unique) {
            auto st = validator_->canDeleteEntity(project, id);
            if (!st.ok()) {
                return st;
            }
        }
        for (EntityId id : unique) {
            project.entities.erase(id);
        }
        return Status::success();
    }

    Status moveEntities(Project& project, const std::vector<EntityId>& ids, const Point2D& delta) const override {
        const auto unique = deduplicateIds(ids);
        std::unordered_set<EntityId> toMove;
        if (auto st = collectRigidTransformSet(project, unique, toMove); !st.ok()) {
            return st;
        }
        const auto followingTapes = tapesFollowingNodes(project, toMove);
        removeAutoLabelsOfStretchedPipes(project, toMove);

        for (EntityId id : toMove) {
            if (EntityVariant* ent = project.findEntityMutable(id)) {
                translateEntityInPlace(*ent, delta);
            }
        }
        for (EntityId tid : followingTapes) {
            if (auto* tape = std::get_if<TapeEntity>(project.findEntityMutable(tid))) {
                if (!tape->vertices.empty()) {
                    tape->vertices.front().x += delta.x;
                    tape->vertices.front().y += delta.y;
                }
            }
        }
        return Status::success();
    }

    Status moveVertex(Project& project,
                      EntityId id,
                      std::size_t vertexIndex,
                      const Point2D& newPosition) const override {
        EntityVariant* ent = project.findEntityMutable(id);
        if (!ent) {
            return Status::failure(ErrorCode::NotFound, "Entity not found.");
        }
        if (auto* geo = std::get_if<GeometricPrimitiveEntity>(ent)) {
            if (vertexIndex >= geo->points.size()) {
                return Status::failure(ErrorCode::InvalidArgument, "Vertex index out of range.");
            }
            geo->points[vertexIndex] = newPosition;
            return Status::success();
        }
        if (auto* c = std::get_if<ContourEntity>(ent)) {
            if (vertexIndex >= c->vertices.size()) {
                return Status::failure(ErrorCode::InvalidArgument, "Vertex index out of range.");
            }
            c->vertices[vertexIndex] = newPosition;
            return Status::success();
        }
        if (auto* a = std::get_if<IrrigationAreaEntity>(ent)) {
            if (vertexIndex >= a->vertices.size()) {
                return Status::failure(ErrorCode::InvalidArgument, "Vertex index out of range.");
            }
            a->vertices[vertexIndex] = newPosition;
            return Status::success();
        }
        if (auto* t = std::get_if<TapeEntity>(ent)) {
            if (vertexIndex >= t->vertices.size()) {
                return Status::failure(ErrorCode::InvalidArgument, "Vertex index out of range.");
            }
            if (vertexIndex == 0 && tryGetNodePosition(project, t->startNodeId).has_value()) {
                // The first vertex is the inlet on the feed node: like Move, drag the node
                // (stretching its pipes, carrying every tape fed there) instead of detaching.
                const Point2D delta{newPosition.x - t->vertices.front().x,
                                    newPosition.y - t->vertices.front().y};
                return moveEntities(project, {t->startNodeId}, delta);
            }
            t->vertices[vertexIndex] = newPosition;
            return Status::success();
        }
        return Status::failure(ErrorCode::ValidationFailed,
                               "moveVertex is not permitted on this entity type (e.g. hydraulic pipe/wire endpoints).");
    }

    Status resizeRectangle(Project& project,
                           EntityId rectId,
                           const RectangleResizeParams& params) const override {
        if (!std::isfinite(params.widthM) || !std::isfinite(params.heightM) ||
            params.widthM <= 0.0 || params.heightM <= 0.0) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Rectangle width and height must be positive finite numbers.");
        }
        EntityVariant* ent = project.findEntityMutable(rectId);
        if (!ent) {
            return Status::failure(ErrorCode::NotFound, "Rectangle entity not found.");
        }
        auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
        if (!geo || geo->kind != GeometricPrimitiveKind::Rectangle) {
            return Status::failure(ErrorCode::InvalidArgument, "Entity is not a Rectangle primitive.");
        }
        Point2D ll{0.0, 0.0};
        if (params.lowerLeft.has_value()) {
            ll = *params.lowerLeft;
        } else if (!geo->points.empty()) {
            const BoundingBox2D b = computeEntityBounds(*ent);
            if (b.valid) {
                ll = b.min;
            }
        }
        geo->points = {
            ll,
            {ll.x + params.widthM, ll.y},
            {ll.x + params.widthM, ll.y + params.heightM},
            {ll.x, ll.y + params.heightM}};
        geo->closed = true;
        return Status::success();
    }

    Status resizeEntity(Project& project,
                        EntityId id,
                        double scaleX,
                        double scaleY,
                        const Point2D& anchor) const override {
        if (!std::isfinite(scaleX) || !std::isfinite(scaleY) ||
            std::abs(scaleX) < kEps || std::abs(scaleY) < kEps) {
            return Status::failure(ErrorCode::InvalidArgument, "Scale factors must be non-zero finite values.");
        }
        EntityVariant* ent = project.findEntityMutable(id);
        if (!ent) {
            return Status::failure(ErrorCode::NotFound, "Entity not found.");
        }
        if (isHydraulicType(getEntityType(*ent))) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Resize is not permitted on hydraulic entities.");
        }
        auto scalePtAround = [&](Point2D& p) {
            p.x = anchor.x + (p.x - anchor.x) * scaleX;
            p.y = anchor.y + (p.y - anchor.y) * scaleY;
        };
        std::visit(
            [&](auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    for (auto& pt : e.points) scalePtAround(pt);
                    const double absX = std::abs(scaleX);
                    const double absY = std::abs(scaleY);
                    // A negative factor reflects about the anchor: angular quantities change.
                    const bool flipX = scaleX < 0.0;
                    const bool flipY = scaleY < 0.0;
                    if (flipX || flipY) {
                        const double sx = flipX ? -1.0 : 1.0;
                        const double sy = flipY ? -1.0 : 1.0;
                        if (e.kind == GeometricPrimitiveKind::Arc) {
                            const double sRad = degToRad(e.startAngleDeg);
                            e.startAngleDeg = normalizeAngleDeg(
                                radToDeg(std::atan2(sy * std::sin(sRad), sx * std::cos(sRad))));
                            if (flipX != flipY) {
                                e.includedAngleDeg = -e.includedAngleDeg;
                            }
                        } else if (e.kind == GeometricPrimitiveKind::Ellipse ||
                                   e.kind == GeometricPrimitiveKind::Text ||
                                   e.kind == GeometricPrimitiveKind::Symbol) {
                            const double rRad = degToRad(e.rotationDeg);
                            e.rotationDeg = normalizeAngleDeg(
                                radToDeg(std::atan2(sy * std::sin(rRad), sx * std::cos(rRad))));
                        }
                    }
                    if (e.kind == GeometricPrimitiveKind::Circle || e.kind == GeometricPrimitiveKind::Arc) {
                        e.radiusA *= (std::abs(absX - absY) < kEps ? absX : 0.5 * (absX + absY));
                    } else if (e.kind == GeometricPrimitiveKind::Ellipse ||
                               e.kind == GeometricPrimitiveKind::Symbol) {
                        e.radiusA *= absX;
                        e.radiusB *= absY;
                    } else if (e.kind == GeometricPrimitiveKind::DoubleLine) {
                        e.radiusA *= absY;
                        e.radiusB *= absY;
                    } else if (e.kind == GeometricPrimitiveKind::Text) {
                        e.textHeightM *= absY;
                    }
                } else if constexpr (std::is_same_v<T, ContourEntity>) {
                    for (auto& v : e.vertices) scalePtAround(v);
                } else if constexpr (std::is_same_v<T, SpotHeightEntity> ||
                                     std::is_same_v<T, ControllerEntity> ||
                                     std::is_same_v<T, LightEntity> ||
                                     std::is_same_v<T, MiscElectricalEntity> ||
                                     std::is_same_v<T, ElectricalJunctionEntity>) {
                    scalePtAround(e.position);
                } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                    scalePtAround(e.origin);
                    e.widthM *= std::abs(scaleX);
                    e.heightM *= std::abs(scaleY);
                }
            },
            *ent);
        return Status::success();
    }

    Status rotateEntities(Project& project,
                          const std::vector<EntityId>& ids,
                          const Point2D& pivot,
                          double angleDeg) const override {
        // Same topology rules as Move: a rotated tape carries its feed node, and tapes fed
        // by a rotated node keep their inlet vertex on it.
        const auto unique = deduplicateIds(ids);
        std::unordered_set<EntityId> toRotate;
        if (auto st = collectRigidTransformSet(project, unique, toRotate); !st.ok()) {
            return st;
        }
        const auto followingTapes = tapesFollowingNodes(project, toRotate);
        removeAutoLabelsOfStretchedPipes(project, toRotate);

        for (EntityId id : toRotate) {
            if (EntityVariant* ent = project.findEntityMutable(id)) {
                rotateEntityInPlace(*ent, pivot, angleDeg);
            }
        }
        for (EntityId tid : followingTapes) {
            if (auto* tape = std::get_if<TapeEntity>(project.findEntityMutable(tid))) {
                if (!tape->vertices.empty()) {
                    tape->vertices.front() = rotateAround(tape->vertices.front(), pivot, angleDeg);
                }
            }
        }
        return Status::success();
    }

    Result<std::vector<EntityId>> copyLinear(Project& project,
                                             const std::vector<EntityId>& ids,
                                             const Point2D& step,
                                             int copies) const override {
        if (copies < 1) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "copies must be >= 1.");
        }
        const auto unique = deduplicateIds(ids);
        if (unique.empty()) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "No source entities.");
        }
        if (auto st = rejectIfAnyHydraulic(project, unique, "copyLinear", /*allowTape=*/true); !st.ok()) {
            return Result<std::vector<EntityId>>::failure(st.error, st.message);
        }
        std::vector<EntityVariant> sources;
        sources.reserve(unique.size());
        for (EntityId id : unique) {
            sources.push_back(*project.findEntity(id));
        }
        std::vector<EntityId> created;
        created.reserve(sources.size() * static_cast<std::size_t>(copies));
        for (int c = 1; c <= copies; ++c) {
            const Point2D delta{step.x * static_cast<double>(c), step.y * static_cast<double>(c)};
            for (const auto& src : sources) {
                EntityVariant clone = src;
                getEntityBaseMutable(clone).uid = kInvalidEntityId;
                translateEntityInPlace(clone, delta);
                created.push_back(project.addEntity(std::move(clone)));
            }
        }
        return Result<std::vector<EntityId>>::success(std::move(created));
    }

    Result<std::vector<EntityId>> copyRadial(Project& project,
                                             const std::vector<EntityId>& ids,
                                             const Point2D& center,
                                             double spanAngleDeg,
                                             int copies) const override {
        if (copies < 1) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "copies must be >= 1.");
        }
        const auto unique = deduplicateIds(ids);
        if (unique.empty()) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "No source entities.");
        }
        if (auto st = rejectIfAnyHydraulic(project, unique, "copyRadial", /*allowTape=*/true); !st.ok()) {
            return Result<std::vector<EntityId>>::failure(st.error, st.message);
        }
        std::vector<EntityVariant> sources;
        sources.reserve(unique.size());
        for (EntityId id : unique) {
            sources.push_back(*project.findEntity(id));
        }

        const double absSpan = std::abs(spanAngleDeg);
        const double mod360 = std::fmod(absSpan, 360.0);
        const bool isFullCircle = (absSpan > 1e-9) &&
                                  (mod360 < kAngleTolDeg || std::abs(mod360 - 360.0) < kAngleTolDeg);
        const double stepDeg = spanAngleDeg / static_cast<double>(copies);
        const int numAdditional = isFullCircle ? (copies - 1) : copies;

        std::vector<EntityId> created;
        created.reserve(sources.size() * static_cast<std::size_t>(std::max(0, numAdditional)));
        for (int c = 1; c <= numAdditional; ++c) {
            const double ang = stepDeg * static_cast<double>(c);
            for (const auto& src : sources) {
                EntityVariant clone = src;
                getEntityBaseMutable(clone).uid = kInvalidEntityId;
                rotateEntityInPlace(clone, center, ang);
                created.push_back(project.addEntity(std::move(clone)));
            }
        }
        return Result<std::vector<EntityId>>::success(std::move(created));
    }

    Result<std::vector<EntityId>> copyArray(Project& project,
                                            const std::vector<EntityId>& ids,
                                            int cols,
                                            int rows,
                                            double dx,
                                            double dy) const override {
        if (cols < 1 || rows < 1) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "cols and rows must be >= 1.");
        }
        const auto unique = deduplicateIds(ids);
        if (unique.empty()) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "No source entities.");
        }
        if (auto st = rejectIfAnyHydraulic(project, unique, "copyArray", /*allowTape=*/true); !st.ok()) {
            return Result<std::vector<EntityId>>::failure(st.error, st.message);
        }
        std::vector<EntityVariant> sources;
        sources.reserve(unique.size());
        for (EntityId id : unique) {
            sources.push_back(*project.findEntity(id));
        }
        std::vector<EntityId> created;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                if (r == 0 && c == 0) {
                    continue;
                }
                const Point2D delta{dx * static_cast<double>(c), dy * static_cast<double>(r)};
                for (const auto& src : sources) {
                    EntityVariant clone = src;
                    getEntityBaseMutable(clone).uid = kInvalidEntityId;
                    translateEntityInPlace(clone, delta);
                    created.push_back(project.addEntity(std::move(clone)));
                }
            }
        }
        return Result<std::vector<EntityId>>::success(std::move(created));
    }

    Result<std::vector<EntityId>> copyMirror(Project& project,
                                             const std::vector<EntityId>& ids,
                                             const Point2D& axisA,
                                             const Point2D& axisB,
                                             bool keepOriginal) const override {
        const Point2D axisVec = subPt(axisB, axisA);
        const double axisLen = std::sqrt(dot(axisVec, axisVec));
        if (axisLen < kEps) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "Mirror axis is degenerate.");
        }
        const auto unique = deduplicateIds(ids);
        if (unique.empty()) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "No source entities.");
        }
        if (auto st = rejectIfAnyHydraulic(project, unique, "copyMirror", /*allowTape=*/true); !st.ok()) {
            return Result<std::vector<EntityId>>::failure(st.error, st.message);
        }
        const Point2D unitDir = scalePt(axisVec, 1.0 / axisLen);
        const double axisAngleDeg = radToDeg(std::atan2(unitDir.y, unitDir.x));

        std::vector<EntityId> resultIds;
        resultIds.reserve(unique.size());
        if (keepOriginal) {
            std::vector<EntityVariant> sources;
            sources.reserve(unique.size());
            for (EntityId id : unique) {
                sources.push_back(*project.findEntity(id));
            }
            for (const auto& src : sources) {
                EntityVariant clone = src;
                getEntityBaseMutable(clone).uid = kInvalidEntityId;
                mirrorEntityInPlace(clone, axisA, unitDir, axisAngleDeg);
                resultIds.push_back(project.addEntity(std::move(clone)));
            }
        } else {
            for (EntityId id : unique) {
                EntityVariant* ent = project.findEntityMutable(id);
                mirrorEntityInPlace(*ent, axisA, unitDir, axisAngleDeg);
                resultIds.push_back(id);
            }
        }
        return Result<std::vector<EntityId>>::success(std::move(resultIds));
    }

    Result<std::vector<EntityId>> copyOffset(Project& project,
                                             EntityId id,
                                             double distanceM,
                                             bool leftSide) const override {
        if (std::abs(distanceM) < kEps) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "Offset distance must be non-zero.");
        }
        const EntityVariant* ent = project.findEntity(id);
        if (!ent) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::NotFound, "Entity not found.");
        }
        if (isHydraulicType(getEntityType(*ent))) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::ValidationFailed,
                                                           "copyOffset is not permitted on hydraulic entities.");
        }
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
        if (!geo) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                           "copyOffset supports geometric primitives only.");
        }
        const double signedDist = leftSide ? distanceM : -distanceM;
        GeometricPrimitiveEntity copy = *geo;
        copy.base.uid = kInvalidEntityId;

        if (geo->kind == GeometricPrimitiveKind::Circle || geo->kind == GeometricPrimitiveKind::Arc) {
            copy.radiusA = geo->radiusA + signedDist;
            if (copy.radiusA <= kEps) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Offset radius must remain positive.");
            }
        } else if (geo->kind == GeometricPrimitiveKind::Ellipse) {
            copy.radiusA = geo->radiusA + signedDist;
            copy.radiusB = geo->radiusB + signedDist;
            if (copy.radiusA <= kEps || copy.radiusB <= kEps) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Offset ellipse radii must remain positive.");
            }
        } else if ((geo->kind == GeometricPrimitiveKind::SingleLine ||
                    geo->kind == GeometricPrimitiveKind::DoubleLine ||
                    geo->kind == GeometricPrimitiveKind::Polyline ||
                    geo->kind == GeometricPrimitiveKind::Rectangle ||
                    geo->kind == GeometricPrimitiveKind::Polygon) &&
                   geo->points.size() >= 2) {
            const bool isClosed = geo->closed || geo->kind == GeometricPrimitiveKind::Rectangle ||
                                  geo->kind == GeometricPrimitiveKind::Polygon;
            const std::size_t n = geo->points.size();
            const std::size_t segCount = isClosed ? n : (n - 1);
            std::vector<SegPair> offSegs;
            offSegs.reserve(segCount);
            for (std::size_t i = 0; i < segCount; ++i) {
                const Point2D& a = geo->points[i];
                const Point2D& b = geo->points[(i + 1) % n];
                const Point2D d = subPt(b, a);
                const double len = std::sqrt(dot(d, d));
                if (len <= kEps) {
                    continue;
                }
                const Point2D normal{-d.y / len, d.x / len};
                const Point2D shift = scalePt(normal, signedDist);
                offSegs.push_back({addPt(a, shift), addPt(b, shift)});
            }
            if (offSegs.empty()) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "Degenerate geometry for offset.");
            }
            std::vector<Point2D> newPts;
            if (!isClosed) {
                newPts.push_back(offSegs.front().a);
                for (std::size_t i = 0; i + 1 < offSegs.size(); ++i) {
                    if (auto ipt = intersectLineLine(offSegs[i].a, offSegs[i].b,
                                                     offSegs[i + 1].a, offSegs[i + 1].b)) {
                        newPts.push_back(*ipt);
                    } else {
                        newPts.push_back(scalePt(addPt(offSegs[i].b, offSegs[i + 1].a), 0.5));
                    }
                }
                newPts.push_back(offSegs.back().b);
            } else {
                const std::size_t m = offSegs.size();
                for (std::size_t i = 0; i < m; ++i) {
                    const SegPair& prev = offSegs[(i + m - 1) % m];
                    const SegPair& curr = offSegs[i];
                    if (auto ipt = intersectLineLine(prev.a, prev.b, curr.a, curr.b)) {
                        newPts.push_back(*ipt);
                    } else {
                        newPts.push_back(scalePt(addPt(prev.b, curr.a), 0.5));
                    }
                }
            }
            copy.points = std::move(newPts);
        } else {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                           "Entity kind does not support copyOffset.");
        }

        const EntityId newId = project.addEntity(std::move(copy));
        return Result<std::vector<EntityId>>::success({newId});
    }

    Result<std::vector<EntityId>> explodeEntity(Project& project, EntityId id) const override {
        const EntityVariant* ent = project.findEntity(id);
        if (!ent) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::NotFound, "Entity not found.");
        }
        if (isHydraulicType(getEntityType(*ent))) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::ValidationFailed,
                                                           "Explode is not permitted on hydraulic entities.");
        }
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
        if (!geo) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "Entity cannot be exploded.");
        }
        if (geo->kind == GeometricPrimitiveKind::Dimension) {
            if (geo->points.empty()) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Dimension entity has no points.");
            }
            const GeometricPrimitiveEntity tmpl = *geo;
            project.entities.erase(id);
            std::vector<EntityId> created;
            for (std::size_t i = 1; i < tmpl.points.size(); ++i) {
                GeometricPrimitiveEntity seg;
                seg.base.layer = tmpl.base.layer;
                seg.base.userAttributes = tmpl.base.userAttributes;
                seg.kind = GeometricPrimitiveKind::SingleLine;
                seg.points = {tmpl.points[i - 1], tmpl.points[i]};
                seg.color = tmpl.color;
                seg.lineType = tmpl.lineType;
                seg.lineWidth = tmpl.lineWidth;
                seg.zOrder = tmpl.zOrder;
                created.push_back(project.addEntity(std::move(seg)));
            }
            if (!tmpl.text.empty()) {
                const Point2D txtPos = (tmpl.points.size() >= 2)
                                           ? Point2D{0.5 * (tmpl.points.front().x + tmpl.points.back().x),
                                                     0.5 * (tmpl.points.front().y + tmpl.points.back().y)}
                                           : tmpl.points.front();
                GeometricPrimitiveEntity txt;
                txt.base.layer = tmpl.base.layer;
                txt.base.userAttributes = tmpl.base.userAttributes;
                txt.kind = GeometricPrimitiveKind::Text;
                txt.points = {txtPos};
                txt.text = tmpl.text;
                txt.textHeightM = tmpl.textHeightM;
                txt.color = tmpl.color;
                txt.zOrder = tmpl.zOrder;
                created.push_back(project.addEntity(std::move(txt)));
            }
            return Result<std::vector<EntityId>>::success(std::move(created));
        }
        if (geo->kind == GeometricPrimitiveKind::Symbol) {
            if (geo->points.empty()) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Symbol entity has no insertion point.");
            }
            const GeometricPrimitiveEntity tmpl = *geo;
            const Point2D c = tmpl.points[0];
            const double rx = (tmpl.radiusA > 1e-6) ? tmpl.radiusA : 0.5;
            const double ry = (tmpl.radiusB > 1e-6) ? tmpl.radiusB : rx;
            const Point2D corners[4] = {
                {c.x - rx, c.y - ry},
                {c.x + rx, c.y - ry},
                {c.x + rx, c.y + ry},
                {c.x - rx, c.y + ry},
            };
            project.entities.erase(id);
            std::vector<EntityId> created;
            created.reserve(4);
            for (int i = 0; i < 4; ++i) {
                GeometricPrimitiveEntity seg;
                seg.base.layer = tmpl.base.layer;
                seg.base.userAttributes = tmpl.base.userAttributes;
                seg.kind = GeometricPrimitiveKind::SingleLine;
                seg.points = {corners[i], corners[(i + 1) % 4]};
                seg.color = tmpl.color;
                seg.lineType = tmpl.lineType;
                seg.lineWidth = tmpl.lineWidth;
                seg.zOrder = tmpl.zOrder;
                created.push_back(project.addEntity(std::move(seg)));
            }
            return Result<std::vector<EntityId>>::success(std::move(created));
        }
        if (geo->kind != GeometricPrimitiveKind::Rectangle &&
            geo->kind != GeometricPrimitiveKind::Polygon &&
            geo->kind != GeometricPrimitiveKind::Polyline &&
            geo->kind != GeometricPrimitiveKind::DoubleLine &&
            geo->kind != GeometricPrimitiveKind::Hatch &&
            geo->kind != GeometricPrimitiveKind::Fill) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                           "Entity kind cannot be exploded.");
        }
        if (geo->points.size() < 2) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                           "Entity has fewer than 2 points.");
        }

        const GeometricPrimitiveEntity tmpl = *geo;
        const bool isClosed = tmpl.closed ||
                              tmpl.kind == GeometricPrimitiveKind::Rectangle ||
                              tmpl.kind == GeometricPrimitiveKind::Polygon ||
                              tmpl.kind == GeometricPrimitiveKind::Hatch ||
                              tmpl.kind == GeometricPrimitiveKind::Fill;
        const std::size_t n = tmpl.points.size();
        const std::size_t segCount = (isClosed && n >= 3) ? n : (n - 1);

        project.entities.erase(id);
        std::vector<EntityId> created;
        created.reserve(segCount);
        for (std::size_t i = 0; i < segCount; ++i) {
            GeometricPrimitiveEntity seg;
            seg.base.layer = tmpl.base.layer;
            seg.base.userAttributes = tmpl.base.userAttributes;
            seg.kind = GeometricPrimitiveKind::SingleLine;
            seg.points = {tmpl.points[i], tmpl.points[(i + 1) % n]};
            seg.color = tmpl.color;
            seg.lineType = tmpl.lineType;
            seg.lineWidth = tmpl.lineWidth;
            seg.zOrder = tmpl.zOrder;
            created.push_back(project.addEntity(std::move(seg)));
        }
        return Result<std::vector<EntityId>>::success(std::move(created));
    }

    Result<std::vector<EntityId>> breakSegment(Project& project,
                                               EntityId id,
                                               const Point2D& breakPoint) const override {
        const EntityVariant* ent = project.findEntity(id);
        if (!ent) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::NotFound, "Entity not found.");
        }
        if (isHydraulicType(getEntityType(*ent))) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::ValidationFailed,
                                                           "Break is not permitted on hydraulic entities.");
        }
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
        if (!geo) {
            return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument, "Entity cannot be broken.");
        }

        if (geo->kind == GeometricPrimitiveKind::SingleLine && geo->points.size() >= 2) {
            double t = 0.0;
            const Point2D p = closestPointOnSeg(breakPoint, geo->points[0], geo->points[1], t);
            if (t <= 1e-6 || t >= 1.0 - 1e-6) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Break point must lie strictly inside the segment.");
            }
            GeometricPrimitiveEntity part1 = *geo;
            GeometricPrimitiveEntity part2 = *geo;
            part1.base.uid = kInvalidEntityId;
            part2.base.uid = kInvalidEntityId;
            part1.points = {geo->points[0], p};
            part2.points = {p, geo->points[1]};
            project.entities.erase(id);
            const EntityId id1 = project.addEntity(std::move(part1));
            const EntityId id2 = project.addEntity(std::move(part2));
            return Result<std::vector<EntityId>>::success({id1, id2});
        }

        if (geo->kind == GeometricPrimitiveKind::Polyline && geo->points.size() >= 2) {
            const GeometricPrimitiveEntity orig = *geo;
            const std::size_t n = orig.points.size();
            const std::size_t segCount = (orig.closed && n >= 3) ? n : (n - 1);
            std::size_t bestSeg = 0;
            double bestDist = std::numeric_limits<double>::max();
            double bestT = 0.0;
            Point2D bestPt{};
            for (std::size_t i = 0; i < segCount; ++i) {
                double t = 0.0;
                const Point2D q = closestPointOnSeg(breakPoint, orig.points[i], orig.points[(i + 1) % n], t);
                const double d = dist(breakPoint, q);
                if (d < bestDist) {
                    bestDist = d;
                    bestSeg = i;
                    bestT = t;
                    bestPt = q;
                }
            }

            if (orig.closed && n >= 3) {
                std::vector<Point2D> opened;
                opened.reserve(n + 1);
                opened.push_back(bestPt);
                for (std::size_t k = 1; k <= n; ++k) {
                    opened.push_back(orig.points[(bestSeg + k) % n]);
                }
                opened.push_back(bestPt);
                GeometricPrimitiveEntity result = orig;
                result.base.uid = kInvalidEntityId;
                result.closed = false;
                result.points = std::move(opened);
                project.entities.erase(id);
                const EntityId newId = project.addEntity(std::move(result));
                return Result<std::vector<EntityId>>::success({newId});
            }

            if ((bestSeg == 0 && bestT <= 1e-6) || (bestSeg == segCount - 1 && bestT >= 1.0 - 1e-6)) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Break point must lie inside the polyline.");
            }
            std::vector<Point2D> pts1;
            std::vector<Point2D> pts2;
            for (std::size_t i = 0; i <= bestSeg; ++i) {
                pts1.push_back(orig.points[i]);
            }
            if (bestT > 1e-6 && dist(pts1.back(), bestPt) > kEps) {
                pts1.push_back(bestPt);
            }
            if (bestT < 1.0 - 1e-6 && dist(bestPt, orig.points[bestSeg + 1]) > kEps) {
                pts2.push_back(bestPt);
            }
            for (std::size_t i = bestSeg + 1; i < n; ++i) {
                pts2.push_back(orig.points[i]);
            }
            if (pts1.size() < 2 || pts2.size() < 2) {
                return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                               "Break point does not split polyline into two segments.");
            }
            GeometricPrimitiveEntity part1 = orig;
            GeometricPrimitiveEntity part2 = orig;
            part1.base.uid = kInvalidEntityId;
            part2.base.uid = kInvalidEntityId;
            part1.points = std::move(pts1);
            part2.points = std::move(pts2);
            project.entities.erase(id);
            const EntityId id1 = project.addEntity(std::move(part1));
            const EntityId id2 = project.addEntity(std::move(part2));
            return Result<std::vector<EntityId>>::success({id1, id2});
        }

        return Result<std::vector<EntityId>>::failure(ErrorCode::InvalidArgument,
                                                       "breakSegment supports SingleLine and Polyline only.");
    }

    Status trimSegment(Project& project,
                       EntityId targetId,
                       EntityId cuttingEdgeId,
                       const Point2D& keepSideHint) const override {
        EntityVariant* targetEnt = project.findEntityMutable(targetId);
        const EntityVariant* cutterEnt = project.findEntity(cuttingEdgeId);
        if (!targetEnt || !cutterEnt) {
            return Status::failure(ErrorCode::NotFound, "Target or cutting edge entity not found.");
        }
        if (isHydraulicType(getEntityType(*targetEnt))) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Trim is not permitted on hydraulic entities.");
        }
        auto* target = std::get_if<GeometricPrimitiveEntity>(targetEnt);
        if (!target || target->kind != GeometricPrimitiveKind::SingleLine || target->points.size() < 2) {
            return Status::failure(ErrorCode::InvalidArgument, "Target must be a SingleLine geometric primitive.");
        }

        const Point2D a = target->points[0];
        const Point2D b = target->points[1];
        const EntityGeometry cutterGeom = extractEntityGeometry(project, *cutterEnt);

        std::vector<Point2D> cuts;
        for (const auto& seg : cutterGeom.segments) {
            if (auto ipt = intersectSegSegPt(a, b, seg.a, seg.b)) {
                cuts.push_back(*ipt);
            }
        }
        if (cutterGeom.circleArc.has_value()) {
            auto circlePts = intersectSegWithCircleArc(a, b, *cutterGeom.circleArc);
            cuts.insert(cuts.end(), circlePts.begin(), circlePts.end());
        }
        if (cuts.empty()) {
            return Status::failure(ErrorCode::ValidationFailed, "No intersection found between target and cutting edge.");
        }

        // Choose intersection closest to keepSideHint.
        Point2D bestCut = cuts.front();
        double bestDist = dist(keepSideHint, bestCut);
        for (std::size_t i = 1; i < cuts.size(); ++i) {
            const double d = dist(keepSideHint, cuts[i]);
            if (d < bestDist) {
                bestDist = d;
                bestCut = cuts[i];
            }
        }

        const Point2D dir = subPt(b, a);
        const double side = dot(subPt(keepSideHint, bestCut), dir);
        if (side < 0.0) {
            target->points[1] = bestCut;
        } else {
            target->points[0] = bestCut;
        }
        return Status::success();
    }

    Status extendSegment(Project& project,
                         EntityId targetId,
                         EntityId boundaryId,
                         bool extendEnd) const override {
        EntityVariant* targetEnt = project.findEntityMutable(targetId);
        const EntityVariant* boundEnt = project.findEntity(boundaryId);
        if (!targetEnt || !boundEnt) {
            return Status::failure(ErrorCode::NotFound, "Target or boundary entity not found.");
        }
        if (isHydraulicType(getEntityType(*targetEnt))) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Extend is not permitted on hydraulic entities.");
        }
        auto* target = std::get_if<GeometricPrimitiveEntity>(targetEnt);
        if (!target || target->kind != GeometricPrimitiveKind::SingleLine || target->points.size() < 2) {
            return Status::failure(ErrorCode::InvalidArgument, "Target must be a SingleLine geometric primitive.");
        }

        const Point2D start = extendEnd ? target->points[1] : target->points[0];
        const Point2D other = extendEnd ? target->points[0] : target->points[1];
        const Point2D rawDir = subPt(start, other);
        const double len = std::sqrt(dot(rawDir, rawDir));
        if (len <= kEps) {
            return Status::failure(ErrorCode::InvalidArgument, "Target segment has zero length.");
        }
        const Point2D dir = scalePt(rawDir, 1.0 / len);

        const EntityGeometry boundGeom = extractEntityGeometry(project, *boundEnt);
        bool found = false;
        double bestS = std::numeric_limits<double>::max();
        Point2D bestPt{};

        // Intersect ray start + s * dir (s > kEps) with finite segments.
        for (const auto& seg : boundGeom.segments) {
            const Point2D segDir = subPt(seg.b, seg.a);
            const double denom = cross(dir, segDir);
            if (std::abs(denom) < 1e-12) {
                continue;
            }
            const Point2D qp = subPt(seg.a, start);
            const double s = cross(qp, segDir) / denom;
            const double u = cross(qp, dir) / denom;
            if (s > 1e-7 && u >= -1e-7 && u <= 1.0 + 1e-7 && s < bestS) {
                bestS = s;
                bestPt = addPt(start, scalePt(dir, s));
                found = true;
            }
        }
        // Intersect ray with circle/arc.
        if (boundGeom.circleArc.has_value()) {
            const CircleArcGeom& c = *boundGeom.circleArc;
            const Point2D f = subPt(start, c.center);
            const double B = 2.0 * dot(f, dir);
            const double C = dot(f, f) - c.radius * c.radius;
            double disc = B * B - 4.0 * C;
            if (disc >= -1e-9) {
                disc = std::max(0.0, disc);
                const double sqrtD = std::sqrt(disc);
                for (double s : {(-B - sqrtD) * 0.5, (-B + sqrtD) * 0.5}) {
                    if (s > 1e-7 && s < bestS) {
                        const Point2D pt = addPt(start, scalePt(dir, s));
                        const double ang = normalizeAngleDeg(radToDeg(std::atan2(pt.y - c.center.y, pt.x - c.center.x)));
                        if (c.containsAngle(ang)) {
                            bestS = s;
                            bestPt = pt;
                            found = true;
                        }
                    }
                }
            }
        }

        if (!found) {
            return Status::failure(ErrorCode::ValidationFailed, "No boundary intersection found for extend.");
        }
        if (extendEnd) {
            target->points[1] = bestPt;
        } else {
            target->points[0] = bestPt;
        }
        return Status::success();
    }

    Status bringToFront(Project& project, const std::vector<EntityId>& ids) const override {
        int maxZ = 0;
        bool any = false;
        for (const auto& [_, ent] : project.entities) {
            if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent)) {
                if (!any || geo->zOrder > maxZ) {
                    maxZ = geo->zOrder;
                    any = true;
                }
            }
        }
        for (EntityId id : deduplicateIds(ids)) {
            if (EntityVariant* ent = project.findEntityMutable(id)) {
                if (auto* geo = std::get_if<GeometricPrimitiveEntity>(ent)) {
                    geo->zOrder = ++maxZ;
                }
            }
        }
        return Status::success();
    }

    Status sendToBack(Project& project, const std::vector<EntityId>& ids) const override {
        int minZ = 0;
        bool any = false;
        for (const auto& [_, ent] : project.entities) {
            if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent)) {
                if (!any || geo->zOrder < minZ) {
                    minZ = geo->zOrder;
                    any = true;
                }
            }
        }
        const auto unique = deduplicateIds(ids);
        for (auto it = unique.rbegin(); it != unique.rend(); ++it) {
            if (EntityVariant* ent = project.findEntityMutable(*it)) {
                if (auto* geo = std::get_if<GeometricPrimitiveEntity>(ent)) {
                    geo->zOrder = --minZ;
                }
            }
        }
        return Status::success();
    }

    Result<int> changeType(Project& project,
                           const std::vector<EntityId>& candidates,
                           const ChangeTypeMatchSpec& match,
                           const ChangeTypeApplySpec& apply) const override {
        int count = 0;
        for (EntityId id : deduplicateIds(candidates)) {
            EntityVariant* ent = project.findEntityMutable(id);
            if (!ent) continue;
            auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
            if (!geo || !matchesChangeSpec(*geo, match)) continue;
            if (apply.layerName.has_value()) geo->base.layer = *apply.layerName;
            if (apply.color.has_value()) geo->color = *apply.color;
            if (apply.lineType.has_value()) geo->lineType = *apply.lineType;
            if (apply.lineWidth.has_value()) geo->lineWidth = *apply.lineWidth;
            ++count;
        }
        return Result<int>::success(count);
    }

    Result<int> deleteType(Project& project,
                           const std::vector<EntityId>& candidates,
                           const ChangeTypeMatchSpec& match) const override {
        std::vector<EntityId> toErase;
        for (EntityId id : deduplicateIds(candidates)) {
            const EntityVariant* ent = project.findEntity(id);
            if (!ent) continue;
            const auto* geo = std::get_if<GeometricPrimitiveEntity>(ent);
            if (geo && matchesChangeSpec(*geo, match)) {
                toErase.push_back(id);
            }
        }
        for (EntityId id : toErase) {
            project.entities.erase(id);
        }
        return Result<int>::success(static_cast<int>(toErase.size()));
    }

    // ---------- Layers, LayerGroups & SavedViews ----------

    Status addUserLayer(Project& project, const Layer& layer) const override {
        if (layer.name.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Layer name cannot be empty.");
        }
        if (isBuiltInLayerName(layer.name)) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Cannot add user layer with built-in name: " + layer.name);
        }
        for (const auto& existing : project.layers) {
            if (existing.name == layer.name) {
                return Status::failure(ErrorCode::ValidationFailed,
                                       "Layer already exists: " + layer.name);
            }
        }
        Layer copy = layer;
        copy.isBuiltIn = false;
        project.layers.push_back(std::move(copy));
        return Status::success();
    }

    Status renameUserLayer(Project& project,
                           const std::string& oldName,
                           const std::string& newName) const override {
        if (newName.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "New layer name cannot be empty.");
        }
        if (isBuiltInLayerName(oldName)) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Built-in layer cannot be renamed: " + oldName);
        }
        if (isBuiltInLayerName(newName)) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Cannot rename layer to built-in name: " + newName);
        }
        auto it = std::find_if(project.layers.begin(), project.layers.end(),
                               [&](const Layer& l) { return l.name == oldName; });
        if (it == project.layers.end()) {
            return Status::failure(ErrorCode::NotFound, "Layer not found: " + oldName);
        }
        if (it->isBuiltIn) {
            return Status::failure(ErrorCode::ValidationFailed,
                                   "Built-in layer cannot be renamed: " + oldName);
        }
        if (oldName == newName) {
            return Status::success();
        }
        for (const auto& existing : project.layers) {
            if (existing.name == newName) {
                return Status::failure(ErrorCode::ValidationFailed,
                                       "Layer already exists: " + newName);
            }
        }
        it->name = newName;
        for (auto& [_, ent] : project.entities) {
            EntityBase& base = getEntityBaseMutable(ent);
            if (base.layer == oldName) {
                base.layer = newName;
            }
        }
        for (auto& group : project.layerGroups) {
            for (auto& ln : group.visibleLayers) {
                if (ln == oldName) ln = newName;
            }
        }
        auto updateOverride = [&](std::optional<std::string>& ov) {
            if (ov.has_value() && *ov == oldName) *ov = newName;
        };
        updateOverride(project.currentLayerOverrides.drawing);
        updateOverride(project.currentLayerOverrides.hydraulic);
        updateOverride(project.currentLayerOverrides.electrical);
        updateOverride(project.currentLayerOverrides.elevation);
        return Status::success();
    }

    Status deleteUserLayer(Project& project, const std::string& name) const override {
        auto st = validator_->canDeleteLayer(project, name);
        if (!st.ok()) {
            return st;
        }
        auto it = std::find_if(project.layers.begin(), project.layers.end(),
                               [&](const Layer& l) { return l.name == name; });
        if (it == project.layers.end()) {
            return Status::failure(ErrorCode::NotFound, "Layer not found: " + name);
        }
        project.layers.erase(it);
        for (auto& group : project.layerGroups) {
            group.visibleLayers.erase(
                std::remove(group.visibleLayers.begin(), group.visibleLayers.end(), name),
                group.visibleLayers.end());
        }
        return Status::success();
    }

    Status setLayerProperties(Project& project, const Layer& layer) const override {
        auto it = std::find_if(project.layers.begin(), project.layers.end(),
                               [&](const Layer& l) { return l.name == layer.name; });
        if (it == project.layers.end()) {
            return Status::failure(ErrorCode::NotFound, "Layer not found: " + layer.name);
        }
        it->show = layer.show;
        it->print = layer.print;
        it->color = layer.color;
        it->lineType = layer.lineType;
        it->lineWidth = layer.lineWidth;
        return Status::success();
    }

    Status saveLayerGroup(Project& project, const LayerGroup& group) const override {
        if (group.name.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "LayerGroup name cannot be empty.");
        }
        if (group.isGlobalDefault) {
            for (auto& g : project.layerGroups) {
                g.isGlobalDefault = false;
            }
        }
        auto it = std::find_if(project.layerGroups.begin(), project.layerGroups.end(),
                               [&](const LayerGroup& g) { return g.name == group.name; });
        if (it != project.layerGroups.end()) {
            *it = group;
        } else {
            project.layerGroups.push_back(group);
        }
        return Status::success();
    }

    Status applyLayerGroup(Project& project, const std::string& groupName) const override {
        auto it = std::find_if(project.layerGroups.begin(), project.layerGroups.end(),
                               [&](const LayerGroup& g) { return g.name == groupName; });
        if (it == project.layerGroups.end()) {
            return Status::failure(ErrorCode::NotFound, "LayerGroup not found: " + groupName);
        }
        std::unordered_set<std::string> visible(it->visibleLayers.begin(), it->visibleLayers.end());
        for (auto& layer : project.layers) {
            layer.show = (visible.count(layer.name) > 0);
        }
        return Status::success();
    }

    Status saveView(Project& project, const SavedView& view) const override {
        if (view.name.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "SavedView name cannot be empty.");
        }
        auto it = std::find_if(project.savedViews.begin(), project.savedViews.end(),
                               [&](const SavedView& v) { return v.name == view.name; });
        if (it != project.savedViews.end()) {
            *it = view;
        } else {
            project.savedViews.push_back(view);
        }
        return Status::success();
    }

    Result<SavedView> applySavedView(Project& project, const std::string& viewName) const override {
        auto it = std::find_if(project.savedViews.begin(), project.savedViews.end(),
                               [&](const SavedView& v) { return v.name == viewName; });
        if (it == project.savedViews.end()) {
            return Result<SavedView>::failure(ErrorCode::NotFound, "SavedView not found: " + viewName);
        }
        const SavedView view = *it;
        std::string targetGroup;
        if (view.syncedLayerGroup.has_value() && !view.syncedLayerGroup->empty()) {
            targetGroup = *view.syncedLayerGroup;
        } else {
            targetGroup = view.name;
        }
        auto gIt = std::find_if(project.layerGroups.begin(), project.layerGroups.end(),
                                [&](const LayerGroup& g) { return g.name == targetGroup; });
        if (gIt != project.layerGroups.end()) {
            (void)applyLayerGroup(project, targetGroup);
        }
        return Result<SavedView>::success(view);
    }

private:
    std::unique_ptr<IProjectValidator> validator_;
};

}  // namespace

bool SelectionFilter::matches(const EntityVariant& entity) const {
    const EntityType type = getEntityType(entity);
    const EntityBase& base = getEntityBase(entity);

    if (layerName.has_value() && base.layer != *layerName) {
        return false;
    }
    if (entityType.has_value() && type != *entityType) {
        return false;
    }
    if (group.has_value()) {
        switch (*group) {
            case EntityGroupFilter::Drawing:
                if (!isDrawingType(type)) return false;
                break;
            case EntityGroupFilter::Hydraulic:
                if (!isHydraulicType(type)) return false;
                break;
            case EntityGroupFilter::Electrical:
                if (!isElectricalType(type)) return false;
                break;
        }
    }
    if (geometricKind.has_value()) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(&entity);
        if (!geo || geo->kind != *geometricKind) {
            return false;
        }
    }
    if (color.has_value()) {
        std::optional<ColorRgba> entityColor;
        if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(&entity)) {
            entityColor = geo->color;
        } else if (const auto* area = std::get_if<IrrigationAreaEntity>(&entity)) {
            entityColor = area->color;
        } else if (const auto* ws = std::get_if<WaterSupplyEntity>(&entity)) {
            entityColor = ws->color;
        } else if (const auto* hj = std::get_if<HydraulicJunctionEntity>(&entity)) {
            entityColor = hj->color;
        }
        if (!entityColor.has_value() || *entityColor != *color) {
            return false;
        }
    }
    if (lineType.has_value()) {
        std::optional<int> entityLineType;
        if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(&entity)) {
            entityLineType = geo->lineType;
        } else if (const auto* area = std::get_if<IrrigationAreaEntity>(&entity)) {
            entityLineType = area->lineType;
        }
        if (!entityLineType.has_value() || *entityLineType != *lineType) {
            return false;
        }
    }
    if (lineWidth.has_value()) {
        std::optional<double> entityLineWidth;
        if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(&entity)) {
            entityLineWidth = geo->lineWidth;
        } else if (const auto* area = std::get_if<IrrigationAreaEntity>(&entity)) {
            entityLineWidth = area->lineWidth;
        } else if (const auto* pipe = std::get_if<PipeEntity>(&entity)) {
            entityLineWidth = pipe->lineWidth;
        }
        if (!entityLineWidth.has_value() || std::abs(*entityLineWidth - *lineWidth) > kLineWidthTol) {
            return false;
        }
    }
    return true;
}

std::unique_ptr<ISelectionEngine> createSelectionEngine() {
    return std::make_unique<SelectionEngine>();
}

std::unique_ptr<IGeometryEditor> createGeometryEditor() {
    return std::make_unique<GeometryEditor>();
}

}  // namespace irrigation::core
