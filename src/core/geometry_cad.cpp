// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/number_format.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace irrigation::core {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kEps = 1e-9;
constexpr double kAngleTolDeg = 1e-6;

[[nodiscard]] double degToRad(double deg) noexcept {
    return deg * (kPi / 180.0);
}

[[nodiscard]] double radToDeg(double rad) noexcept {
    return rad * (180.0 / kPi);
}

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

[[nodiscard]] std::string_view trim(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

// Characters that separate the two numbers of a typed pair (X,Y / L,<angle).
// ';' always works; ',' only when it is not the display decimal separator.
[[nodiscard]] std::string_view pairSeparators() noexcept {
    return displayNumberFormat().decimalSeparator == ',' ? std::string_view(";")
                                                         : std::string_view(",;");
}

[[nodiscard]] bool parseStrictDouble(std::string_view raw, double& out) {
    // User-typed numbers: display decimal separator (or '.'), locale-independent.
    const auto v = parseDisplayNumber(trim(raw));
    if (!v.has_value()) {
        return false;
    }
    out = *v;
    return true;
}

[[nodiscard]] bool computeCircumcircle(const Point2D& p1,
                                       const Point2D& p2,
                                       const Point2D& p3,
                                       Point2D& center,
                                       double& radius) noexcept {
    // Work relative to p1: at survey coordinates (~6.5e5, 5.25e6) the absolute-coordinate
    // formula squares ~1e13 values and loses ~1e-3 m of precision.
    const double ax = p2.x - p1.x;
    const double ay = p2.y - p1.y;
    const double bx = p3.x - p1.x;
    const double by = p3.y - p1.y;
    const double d = 2.0 * (ax * by - ay * bx);
    if (std::abs(d) < 1e-12) {
        return false;
    }
    const double asq = ax * ax + ay * ay;
    const double bsq = bx * bx + by * by;
    const double ux = (by * asq - ay * bsq) / d;
    const double uy = (ax * bsq - bx * asq) / d;
    center.x = p1.x + ux;
    center.y = p1.y + uy;
    radius = std::hypot(ux, uy);
    return std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(radius) && radius > 0.0;
}

[[nodiscard]] bool angleOnArc(double angleDeg, double startAngleDeg, double includedAngleDeg) noexcept {
    if (std::abs(includedAngleDeg) >= 360.0 - kAngleTolDeg) {
        return true;
    }
    if (includedAngleDeg >= 0.0) {
        const double delta = normalizeAngleDeg(angleDeg - startAngleDeg);
        return delta <= includedAngleDeg + kAngleTolDeg ||
               delta >= 360.0 - kAngleTolDeg;
    } else {
        const double delta = normalizeAngleDeg(startAngleDeg - angleDeg);
        return delta <= (-includedAngleDeg) + kAngleTolDeg ||
               delta >= 360.0 - kAngleTolDeg;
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

[[nodiscard]] Point2D closestPointOnSegment(const Point2D& p,
                                            const Point2D& a,
                                            const Point2D& b,
                                            double& outT) noexcept {
    const Point2D ab = subPt(b, a);
    const double lenSq = dot(ab, ab);
    if (lenSq <= 1e-18) {
        outT = 0.0;
        return a;
    }
    double t = dot(subPt(p, a), ab) / lenSq;
    t = std::clamp(t, 0.0, 1.0);
    outT = t;
    return addPt(a, scalePt(ab, t));
}

[[nodiscard]] Point2D ellipsePointAt(const Point2D& center,
                                     double rx,
                                     double ry,
                                     double rotDeg,
                                     double paramRad) noexcept {
    const Point2D local{rx * std::cos(paramRad), ry * std::sin(paramRad)};
    return rotateAround(addPt(center, local), center, rotDeg);
}

[[nodiscard]] Point2D closestPointOnEllipse(const Point2D& p,
                                            const Point2D& center,
                                            double rx,
                                            double ry,
                                            double rotDeg) noexcept {
    constexpr int kSamples = 72;
    double bestT = 0.0;
    double bestD = std::numeric_limits<double>::max();
    for (int i = 0; i < kSamples; ++i) {
        const double t = (2.0 * kPi * static_cast<double>(i)) / static_cast<double>(kSamples);
        const Point2D q = ellipsePointAt(center, rx, ry, rotDeg, t);
        const double d = distSq(p, q);
        if (d < bestD) {
            bestD = d;
            bestT = t;
        }
    }
    // Refine locally with golden-section-like shrinking steps.
    double step = (2.0 * kPi) / static_cast<double>(kSamples);
    for (int iter = 0; iter < 18; ++iter) {
        const double tMinus = bestT - step;
        const double tPlus = bestT + step;
        const double dMinus = distSq(p, ellipsePointAt(center, rx, ry, rotDeg, tMinus));
        const double dPlus = distSq(p, ellipsePointAt(center, rx, ry, rotDeg, tPlus));
        if (dMinus < bestD) {
            bestD = dMinus;
            bestT = tMinus;
        } else if (dPlus < bestD) {
            bestD = dPlus;
            bestT = tPlus;
        } else {
            step *= 0.5;
        }
    }
    return ellipsePointAt(center, rx, ry, rotDeg, bestT);
}

struct Seg2D {
    EntityId entityId = kInvalidEntityId;
    Point2D a;
    Point2D b;
};

struct CircleArc2D {
    EntityId entityId = kInvalidEntityId;
    Point2D center;
    double radius = 0.0;
    double startAngleDeg = 0.0;
    double includedAngleDeg = 360.0;
    bool isFullCircle = true;

    [[nodiscard]] bool containsAngle(double angleDeg) const noexcept {
        return isFullCircle || angleOnArc(angleDeg, startAngleDeg, includedAngleDeg);
    }

    [[nodiscard]] Point2D pointAtDeg(double angleDeg) const noexcept {
        const double r = degToRad(angleDeg);
        return {center.x + radius * std::cos(r), center.y + radius * std::sin(r)};
    }
};

struct Ellipse2D {
    EntityId entityId = kInvalidEntityId;
    Point2D center;
    double rx = 0.0;
    double ry = 0.0;
    double rotationDeg = 0.0;
};

struct Center2D {
    EntityId entityId = kInvalidEntityId;
    Point2D point;
};

struct Endpoint2D {
    EntityId entityId = kInvalidEntityId;
    Point2D point;
};

struct SnapScene {
    std::vector<Seg2D> segments;
    std::vector<Endpoint2D> endpoints;
    std::vector<CircleArc2D> circles;
    std::vector<Ellipse2D> ellipses;
    std::vector<Center2D> centers;
    std::vector<Endpoint2D> pointEntities;
};

void addPolylineSegmentsAndEndpoints(SnapScene& scene,
                                    EntityId id,
                                    const std::vector<Point2D>& pts,
                                    bool closed) {
    for (const auto& pt : pts) {
        scene.endpoints.push_back({id, pt});
    }
    if (pts.size() < 2) {
        return;
    }
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        if (distSq(pts[i], pts[i + 1]) > 1e-18) {
            scene.segments.push_back({id, pts[i], pts[i + 1]});
        }
    }
    if (closed && pts.size() >= 3 && distSq(pts.back(), pts.front()) > 1e-18) {
        scene.segments.push_back({id, pts.back(), pts.front()});
    }
}

[[nodiscard]] SnapScene buildSnapScene(const Project& project, const SnapQuery& query) {
    SnapScene scene;
    for (const auto& [id, ent] : project.entities) {
        if (query.excludeEntityId.has_value() && *query.excludeEntityId == id) {
            continue;
        }
        const EntityBase& base = getEntityBase(ent);
        if (query.visibleLayersOnly && !isLayerVisible(project, base.layer)) {
            continue;
        }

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
                    scene.endpoints.push_back({id, e.position});
                    scene.pointEntities.push_back({id, e.position});
                } else if constexpr (std::is_same_v<T, PipeEntity> ||
                                     std::is_same_v<T, WireEntity>) {
                    const auto pA = tryGetNodePosition(project, e.startNodeId);
                    const auto pB = tryGetNodePosition(project, e.endNodeId);
                    if (pA && pB) {
                        scene.endpoints.push_back({id, *pA});
                        scene.endpoints.push_back({id, *pB});
                        if (distSq(*pA, *pB) > 1e-18) {
                            scene.segments.push_back({id, *pA, *pB});
                        }
                    }
                } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                    addPolylineSegmentsAndEndpoints(scene, id, e.vertices, true);
                    if (!e.vertices.empty()) {
                        Point2D c{0.0, 0.0};
                        for (const auto& v : e.vertices) {
                            c = addPt(c, v);
                        }
                        scene.centers.push_back({id, scalePt(c, 1.0 / static_cast<double>(e.vertices.size()))});
                    }
                } else if constexpr (std::is_same_v<T, ContourEntity> ||
                                     std::is_same_v<T, TapeEntity>) {
                    addPolylineSegmentsAndEndpoints(scene, id, e.vertices, false);
                } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                    const Point2D c0 = e.origin;
                    const Point2D c1 = rotateAround({e.origin.x + e.widthM, e.origin.y}, e.origin, e.rotationDeg);
                    const Point2D c2 = rotateAround({e.origin.x + e.widthM, e.origin.y + e.heightM}, e.origin, e.rotationDeg);
                    const Point2D c3 = rotateAround({e.origin.x, e.origin.y + e.heightM}, e.origin, e.rotationDeg);
                    addPolylineSegmentsAndEndpoints(scene, id, {c0, c1, c2, c3}, true);
                    scene.centers.push_back({id, scalePt(addPt(c0, c2), 0.5)});
                } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    switch (e.kind) {
                        case GeometricPrimitiveKind::Point:
                        case GeometricPrimitiveKind::Text:
                        case GeometricPrimitiveKind::Symbol:
                            if (!e.points.empty()) {
                                scene.endpoints.push_back({id, e.points.front()});
                                scene.pointEntities.push_back({id, e.points.front()});
                                if (e.kind == GeometricPrimitiveKind::Symbol) {
                                    scene.centers.push_back({id, e.points.front()});
                                }
                            }
                            break;
                        case GeometricPrimitiveKind::Circle:
                            if (!e.points.empty() && e.radiusA > kEps) {
                                scene.centers.push_back({id, e.points.front()});
                                scene.circles.push_back({id, e.points.front(), e.radiusA, 0.0, 360.0, true});
                            }
                            break;
                        case GeometricPrimitiveKind::Arc:
                            if (!e.points.empty() && e.radiusA > kEps) {
                                CircleArc2D arc{id, e.points.front(), e.radiusA,
                                                e.startAngleDeg, e.includedAngleDeg,
                                                std::abs(e.includedAngleDeg) >= 360.0 - kAngleTolDeg};
                                scene.centers.push_back({id, arc.center});
                                scene.circles.push_back(arc);
                                scene.endpoints.push_back({id, arc.pointAtDeg(arc.startAngleDeg)});
                                scene.endpoints.push_back({id, arc.pointAtDeg(arc.startAngleDeg + arc.includedAngleDeg)});
                            } else {
                                addPolylineSegmentsAndEndpoints(scene, id, e.points, false);
                            }
                            break;
                        case GeometricPrimitiveKind::Ellipse:
                            if (!e.points.empty() && e.radiusA > kEps && e.radiusB > kEps) {
                                scene.centers.push_back({id, e.points.front()});
                                scene.ellipses.push_back({id, e.points.front(), e.radiusA, e.radiusB, e.rotationDeg});
                            }
                            break;
                        case GeometricPrimitiveKind::Rectangle:
                        case GeometricPrimitiveKind::Polygon:
                        case GeometricPrimitiveKind::Hatch:
                        case GeometricPrimitiveKind::Fill:
                            addPolylineSegmentsAndEndpoints(scene, id, e.points, true);
                            if (!e.points.empty()) {
                                Point2D c{0.0, 0.0};
                                for (const auto& pt : e.points) {
                                    c = addPt(c, pt);
                                }
                                scene.centers.push_back({id, scalePt(c, 1.0 / static_cast<double>(e.points.size()))});
                            }
                            break;
                        case GeometricPrimitiveKind::SingleLine:
                        case GeometricPrimitiveKind::DoubleLine:
                        case GeometricPrimitiveKind::Polyline:
                        case GeometricPrimitiveKind::BezierCurve:
                        case GeometricPrimitiveKind::SplineCurve:
                        case GeometricPrimitiveKind::Dimension:
                            addPolylineSegmentsAndEndpoints(scene, id, e.points, e.closed);
                            break;
                    }
                }
            },
            ent);
    }
    return scene;
}

void intersectSegSeg(const Seg2D& s1, const Seg2D& s2, std::vector<std::pair<EntityId, Point2D>>& out) {
    const Point2D r = subPt(s1.b, s1.a);
    const Point2D s = subPt(s2.b, s2.a);
    const double denom = r.x * s.y - r.y * s.x;
    if (std::abs(denom) < 1e-12) {
        return;
    }
    const Point2D qp = subPt(s2.a, s1.a);
    const double t = (qp.x * s.y - qp.y * s.x) / denom;
    const double u = (qp.x * r.y - qp.y * r.x) / denom;
    if (t >= -1e-7 && t <= 1.0 + 1e-7 && u >= -1e-7 && u <= 1.0 + 1e-7) {
        out.emplace_back(s1.entityId, addPt(s1.a, scalePt(r, std::clamp(t, 0.0, 1.0))));
    }
}

void intersectSegCircle(const Seg2D& seg, const CircleArc2D& c, std::vector<std::pair<EntityId, Point2D>>& out) {
    const Point2D d = subPt(seg.b, seg.a);
    const Point2D f = subPt(seg.a, c.center);
    const double a = dot(d, d);
    if (a <= 1e-18) {
        return;
    }
    const double b = 2.0 * dot(f, d);
    const double k = dot(f, f) - c.radius * c.radius;
    double disc = b * b - 4.0 * a * k;
    if (disc < -1e-9) {
        return;
    }
    disc = std::max(0.0, disc);
    const double sqrtDisc = std::sqrt(disc);
    const double ts[2] = {(-b - sqrtDisc) / (2.0 * a), (-b + sqrtDisc) / (2.0 * a)};
    const int count = (disc < 1e-12) ? 1 : 2;
    for (int i = 0; i < count; ++i) {
        const double t = ts[i];
        if (t >= -1e-7 && t <= 1.0 + 1e-7) {
            const Point2D pt = addPt(seg.a, scalePt(d, std::clamp(t, 0.0, 1.0)));
            const double ang = normalizeAngleDeg(radToDeg(std::atan2(pt.y - c.center.y, pt.x - c.center.x)));
            if (c.containsAngle(ang)) {
                out.emplace_back(c.entityId, pt);
            }
        }
    }
}

void intersectCircleCircle(const CircleArc2D& c1, const CircleArc2D& c2, std::vector<std::pair<EntityId, Point2D>>& out) {
    const double d = dist(c1.center, c2.center);
    if (d < 1e-12 || d > c1.radius + c2.radius + 1e-7 || d < std::abs(c1.radius - c2.radius) - 1e-7) {
        return;
    }
    const double a = (c1.radius * c1.radius - c2.radius * c2.radius + d * d) / (2.0 * d);
    double hSq = c1.radius * c1.radius - a * a;
    if (hSq < -1e-9) {
        return;
    }
    hSq = std::max(0.0, hSq);
    const double h = std::sqrt(hSq);
    const Point2D ux = scalePt(subPt(c2.center, c1.center), 1.0 / d);
    const Point2D uy{-ux.y, ux.x};
    const Point2D p0 = addPt(c1.center, scalePt(ux, a));
    const Point2D pts[2] = {addPt(p0, scalePt(uy, h)), subPt(p0, scalePt(uy, h))};
    const int count = (h < 1e-9) ? 1 : 2;
    for (int i = 0; i < count; ++i) {
        const double ang1 = normalizeAngleDeg(radToDeg(std::atan2(pts[i].y - c1.center.y, pts[i].x - c1.center.x)));
        const double ang2 = normalizeAngleDeg(radToDeg(std::atan2(pts[i].y - c2.center.y, pts[i].x - c2.center.x)));
        if (c1.containsAngle(ang1) && c2.containsAngle(ang2)) {
            out.emplace_back(c1.entityId, pts[i]);
        }
    }
}

class SnapEngine final : public ISnapEngine {
public:
    SnapResult findSnap(const Project& project, const SnapQuery& query) const override {
        SnapResult best;
        if (query.activeModes.empty() || query.toleranceM < 0.0) {
            return best;
        }

        const SnapScene scene = buildSnapScene(project, query);
        const auto consider = [&](const Point2D& pt, SnapMode mode, EntityId id) {
            const double d = dist(query.cursor, pt);
            if (d <= query.toleranceM + 1e-12 && (!best.found || d < best.distanceM - 1e-12)) {
                best.found = true;
                best.point = pt;
                best.mode = mode;
                best.targetEntityId = id;
                best.distanceM = d;
            }
        };

        std::vector<std::pair<EntityId, Point2D>> intersections;
        bool intersectionsComputed = false;

        for (SnapMode mode : query.activeModes) {
            switch (mode) {
                case SnapMode::Endpoint:
                    for (const auto& ep : scene.endpoints) {
                        consider(ep.point, mode, ep.entityId);
                    }
                    break;

                case SnapMode::Midpoint:
                    for (const auto& seg : scene.segments) {
                        consider(scalePt(addPt(seg.a, seg.b), 0.5), mode, seg.entityId);
                    }
                    break;

                case SnapMode::Percent: {
                    const double t = query.percentValue / 100.0;
                    for (const auto& seg : scene.segments) {
                        const Point2D d = subPt(seg.b, seg.a);
                        consider(addPt(seg.a, scalePt(d, t)), mode, seg.entityId);
                        consider(subPt(seg.b, scalePt(d, t)), mode, seg.entityId);
                    }
                    break;
                }

                case SnapMode::Closest:
                case SnapMode::Object:
                    for (const auto& ep : scene.pointEntities) {
                        consider(ep.point, mode, ep.entityId);
                    }
                    for (const auto& seg : scene.segments) {
                        double t = 0.0;
                        consider(closestPointOnSegment(query.cursor, seg.a, seg.b, t), mode, seg.entityId);
                    }
                    for (const auto& c : scene.circles) {
                        const double d = dist(query.cursor, c.center);
                        if (d > kEps) {
                            const double ang = normalizeAngleDeg(radToDeg(std::atan2(
                                query.cursor.y - c.center.y, query.cursor.x - c.center.x)));
                            if (c.containsAngle(ang)) {
                                consider(c.pointAtDeg(ang), mode, c.entityId);
                            } else {
                                consider(c.pointAtDeg(c.startAngleDeg), mode, c.entityId);
                                consider(c.pointAtDeg(c.startAngleDeg + c.includedAngleDeg), mode, c.entityId);
                            }
                        } else if (c.isFullCircle) {
                            consider(c.pointAtDeg(0.0), mode, c.entityId);
                        } else {
                            consider(c.pointAtDeg(c.startAngleDeg), mode, c.entityId);
                            consider(c.pointAtDeg(c.startAngleDeg + c.includedAngleDeg), mode, c.entityId);
                        }
                    }
                    for (const auto& el : scene.ellipses) {
                        consider(closestPointOnEllipse(query.cursor, el.center, el.rx, el.ry, el.rotationDeg),
                                 mode, el.entityId);
                    }
                    break;

                case SnapMode::Center:
                    for (const auto& c : scene.centers) {
                        consider(c.point, mode, c.entityId);
                    }
                    break;

                case SnapMode::Quadrant:
                    for (const auto& c : scene.circles) {
                        for (double qDeg : {0.0, 90.0, 180.0, 270.0}) {
                            if (c.containsAngle(qDeg)) {
                                consider(c.pointAtDeg(qDeg), mode, c.entityId);
                            }
                        }
                    }
                    for (const auto& el : scene.ellipses) {
                        for (double qDeg : {0.0, 90.0, 180.0, 270.0}) {
                            consider(ellipsePointAt(el.center, el.rx, el.ry, el.rotationDeg, degToRad(qDeg)),
                                     mode, el.entityId);
                        }
                    }
                    break;

                case SnapMode::Perpendicular:
                    if (!query.referencePoint.has_value()) {
                        break;
                    }
                    {
                        const Point2D ref = *query.referencePoint;
                        for (const auto& seg : scene.segments) {
                            const Point2D ab = subPt(seg.b, seg.a);
                            const double lenSq = dot(ab, ab);
                            if (lenSq <= 1e-18) {
                                continue;
                            }
                            const double t = dot(subPt(ref, seg.a), ab) / lenSq;
                            if (t >= -1e-6 && t <= 1.0 + 1e-6) {
                                consider(addPt(seg.a, scalePt(ab, std::clamp(t, 0.0, 1.0))), mode, seg.entityId);
                            }
                        }
                        for (const auto& c : scene.circles) {
                            const double d = dist(ref, c.center);
                            if (d <= kEps) {
                                continue;
                            }
                            const double ang1 = normalizeAngleDeg(radToDeg(std::atan2(
                                ref.y - c.center.y, ref.x - c.center.x)));
                            const double ang2 = normalizeAngleDeg(ang1 + 180.0);
                            if (c.containsAngle(ang1)) {
                                consider(c.pointAtDeg(ang1), mode, c.entityId);
                            }
                            if (c.containsAngle(ang2)) {
                                consider(c.pointAtDeg(ang2), mode, c.entityId);
                            }
                        }
                    }
                    break;

                case SnapMode::Tangent:
                    if (!query.referencePoint.has_value()) {
                        break;
                    }
                    {
                        const Point2D ref = *query.referencePoint;
                        for (const auto& c : scene.circles) {
                            const double d = dist(ref, c.center);
                            if (d <= c.radius + kEps) {
                                continue;
                            }
                            const double baseAng = std::atan2(ref.y - c.center.y, ref.x - c.center.x);
                            const double alpha = std::acos(std::clamp(c.radius / d, -1.0, 1.0));
                            const double deg1 = normalizeAngleDeg(radToDeg(baseAng + alpha));
                            const double deg2 = normalizeAngleDeg(radToDeg(baseAng - alpha));
                            if (c.containsAngle(deg1)) {
                                consider(c.pointAtDeg(deg1), mode, c.entityId);
                            }
                            if (c.containsAngle(deg2)) {
                                consider(c.pointAtDeg(deg2), mode, c.entityId);
                            }
                        }
                    }
                    break;

                case SnapMode::Intersection:
                    if (!intersectionsComputed) {
                        intersectionsComputed = true;
                        for (std::size_t i = 0; i < scene.segments.size(); ++i) {
                            for (std::size_t j = i + 1; j < scene.segments.size(); ++j) {
                                intersectSegSeg(scene.segments[i], scene.segments[j], intersections);
                            }
                            for (const auto& c : scene.circles) {
                                intersectSegCircle(scene.segments[i], c, intersections);
                            }
                        }
                        for (std::size_t i = 0; i < scene.circles.size(); ++i) {
                            for (std::size_t j = i + 1; j < scene.circles.size(); ++j) {
                                intersectCircleCircle(scene.circles[i], scene.circles[j], intersections);
                            }
                        }
                    }
                    for (const auto& [id, pt] : intersections) {
                        consider(pt, mode, id);
                    }
                    break;

                case SnapMode::Parallel:
                    if (!query.referencePoint.has_value()) {
                        break;
                    }
                    {
                        const Point2D ref = *query.referencePoint;
                        for (const auto& seg : scene.segments) {
                            const Point2D ab = subPt(seg.b, seg.a);
                            const double len = std::sqrt(dot(ab, ab));
                            if (len <= kEps) {
                                continue;
                            }
                            const Point2D u = scalePt(ab, 1.0 / len);
                            const double proj = dot(subPt(query.cursor, ref), u);
                            if (std::abs(proj) <= kEps) {
                                continue;
                            }
                            consider(addPt(ref, scalePt(u, proj)), mode, seg.entityId);
                        }
                    }
                    break;
            }
        }

        return best;
    }
};

}  // namespace

DirectEntryResult parseDirectEntry(const std::string& input,
                                   const Point2D& basePoint,
                                   double currentAngleDeg,
                                   const UnitSettings& units,
                                   bool userOriginEnabled,
                                   const Point2D& userOrigin) {
    DirectEntryResult result;
    const std::string_view s = trim(input);
    if (s.empty()) {
        result.errorMessage = "Empty direct entry input.";
        return result;
    }

    const std::size_t commaPos = s.find_first_of(pairSeparators());
    if (commaPos != std::string_view::npos) {
        if (s.find_first_of(pairSeparators(), commaPos + 1) != std::string_view::npos) {
            result.errorMessage = "Too many separators in direct entry input.";
            return result;
        }
        const std::string_view lhs = trim(s.substr(0, commaPos));
        const std::string_view rhs = trim(s.substr(commaPos + 1));

        if (!rhs.empty() && rhs.front() == '<') {
            double lenUser = 0.0;
            double angDeg = 0.0;
            if (!parseStrictDouble(lhs, lenUser) || !parseStrictDouble(rhs.substr(1), angDeg)) {
                result.errorMessage = std::string("Invalid polar direct entry format (expected L") +
                                      displayNumberFormat().listSeparator + "<angle).";
                return result;
            }
            const double distM = convertLength(lenUser, units.distance, LengthUnit::Meter);
            const double rad = degToRad(angDeg);
            result.ok = true;
            result.kind = DirectEntryKind::Polar;
            result.distanceM = distM;
            result.angleDeg = angDeg;
            result.worldPoint = {basePoint.x + distM * std::cos(rad),
                                 basePoint.y + distM * std::sin(rad)};
            return result;
        }

        double xUser = 0.0;
        double yUser = 0.0;
        if (!parseStrictDouble(lhs, xUser) || !parseStrictDouble(rhs, yUser)) {
            result.errorMessage = std::string("Invalid coordinate entry format (expected X") +
                                  displayNumberFormat().listSeparator + "Y).";
            return result;
        }
        double xm = convertLength(xUser, units.distance, LengthUnit::Meter);
        double ym = convertLength(yUser, units.distance, LengthUnit::Meter);
        if (userOriginEnabled) {
            xm += userOrigin.x;
            ym += userOrigin.y;
        }
        result.ok = true;
        result.kind = DirectEntryKind::AbsoluteCoords;
        result.worldPoint = {xm, ym};
        result.distanceM = dist(basePoint, result.worldPoint);
        result.angleDeg = radToDeg(std::atan2(ym - basePoint.y, xm - basePoint.x));
        return result;
    }

    double lenUser = 0.0;
    if (!parseStrictDouble(s, lenUser)) {
        const char ls = displayNumberFormat().listSeparator;
        result.errorMessage = std::string("Invalid distance entry (expected L, L") + ls +
                              "<angle, or X" + ls + "Y).";
        return result;
    }
    const double distM = convertLength(lenUser, units.distance, LengthUnit::Meter);
    const double rad = degToRad(currentAngleDeg);
    result.ok = true;
    result.kind = DirectEntryKind::Distance;
    result.distanceM = distM;
    result.angleDeg = currentAngleDeg;
    result.worldPoint = {basePoint.x + distM * std::cos(rad),
                         basePoint.y + distM * std::sin(rad)};
    return result;
}

std::optional<Point2D> parseCoordinatePair(const std::string& text,
                                           const UnitSettings& units,
                                           bool userOriginEnabled,
                                           const Point2D& userOrigin) {
    const std::string_view s = trim(text);
    if (s.empty()) {
        return std::nullopt;
    }

    double xUser = 0.0;
    double yUser = 0.0;

    const std::size_t sepPos = s.find_first_of(pairSeparators());
    if (sepPos != std::string_view::npos) {
        if (s.find_first_of(pairSeparators(), sepPos + 1) != std::string_view::npos) {
            return std::nullopt;
        }
        if (!parseStrictDouble(s.substr(0, sepPos), xUser) ||
            !parseStrictDouble(s.substr(sepPos + 1), yUser)) {
            return std::nullopt;
        }
    } else {
        std::istringstream iss{std::string(s)};
        std::string tokX;
        std::string tokY;
        std::string extra;
        if (!(iss >> tokX >> tokY) || (iss >> extra)) {
            return std::nullopt;
        }
        if (!parseStrictDouble(tokX, xUser) || !parseStrictDouble(tokY, yUser)) {
            return std::nullopt;
        }
    }

    double xm = convertLength(xUser, units.distance, LengthUnit::Meter);
    double ym = convertLength(yUser, units.distance, LengthUnit::Meter);
    if (userOriginEnabled) {
        xm += userOrigin.x;
        ym += userOrigin.y;
    }
    return Point2D{xm, ym};
}

Point2D constrainOrtho(const Point2D& anchor, const Point2D& cursor, double orthoAngleDeg) {
    const double rad = degToRad(orthoAngleDeg);
    const Point2D u{std::cos(rad), std::sin(rad)};
    const Point2D v{-std::sin(rad), std::cos(rad)};
    const Point2D d = subPt(cursor, anchor);
    const double du = dot(d, u);
    const double dv = dot(d, v);
    if (std::abs(du) >= std::abs(dv)) {
        return addPt(anchor, scalePt(u, du));
    }
    return addPt(anchor, scalePt(v, dv));
}

Point2D snapToGrid(const Point2D& cursor, double spacingX, double spacingY, const Point2D& origin) {
    const double x = (spacingX > 0.0)
                         ? origin.x + std::round((cursor.x - origin.x) / spacingX) * spacingX
                         : cursor.x;
    const double y = (spacingY > 0.0)
                         ? origin.y + std::round((cursor.y - origin.y) / spacingY) * spacingY
                         : cursor.y;
    return {x, y};
}

double computeEffectiveSnapToleranceM(double paperToleranceMm,
                                      double worldMetersPerPaperMm,
                                      double minWorldM,
                                      double maxWorldM) {
    const double raw = paperToleranceMm * worldMetersPerPaperMm;
    if (raw < minWorldM) {
        return minWorldM;
    }
    if (raw > maxWorldM) {
        return maxWorldM;
    }
    return raw;
}

BoundingBox2D computeEntityBounds(const EntityVariant& entity) {
    BoundingBox2D box;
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
                box.expand(e.position);
            } else if constexpr (std::is_same_v<T, PipeEntity> ||
                                 std::is_same_v<T, WireEntity>) {
                // Node positions require Project lookup (handled in computeProjectBounds).
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity> ||
                                 std::is_same_v<T, ContourEntity> ||
                                 std::is_same_v<T, TapeEntity>) {
                for (const auto& v : e.vertices) {
                    box.expand(v);
                }
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                box.expand(e.origin);
                box.expand(rotateAround({e.origin.x + e.widthM, e.origin.y}, e.origin, e.rotationDeg));
                box.expand(rotateAround({e.origin.x + e.widthM, e.origin.y + e.heightM}, e.origin, e.rotationDeg));
                box.expand(rotateAround({e.origin.x, e.origin.y + e.heightM}, e.origin, e.rotationDeg));
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                switch (e.kind) {
                    case GeometricPrimitiveKind::Circle:
                        if (!e.points.empty()) {
                            const Point2D& c = e.points.front();
                            const double r = std::abs(e.radiusA);
                            box.expand(Point2D{c.x - r, c.y - r});
                            box.expand(Point2D{c.x + r, c.y + r});
                        }
                        break;
                    case GeometricPrimitiveKind::Ellipse:
                        if (!e.points.empty()) {
                            const Point2D& c = e.points.front();
                            const double rad = degToRad(e.rotationDeg);
                            const double rx = std::abs(e.radiusA);
                            const double ry = std::abs(e.radiusB);
                            const double hw = std::hypot(rx * std::cos(rad), ry * std::sin(rad));
                            const double hh = std::hypot(rx * std::sin(rad), ry * std::cos(rad));
                            box.expand(Point2D{c.x - hw, c.y - hh});
                            box.expand(Point2D{c.x + hw, c.y + hh});
                        }
                        break;
                    case GeometricPrimitiveKind::Arc:
                        if (!e.points.empty() && e.radiusA > 0.0) {
                            const Point2D& c = e.points.front();
                            const double r = e.radiusA;
                            const double sRad = degToRad(e.startAngleDeg);
                            const double eRad = degToRad(e.startAngleDeg + e.includedAngleDeg);
                            box.expand(Point2D{c.x + r * std::cos(sRad), c.y + r * std::sin(sRad)});
                            box.expand(Point2D{c.x + r * std::cos(eRad), c.y + r * std::sin(eRad)});
                            for (double qDeg : {0.0, 90.0, 180.0, 270.0}) {
                                if (angleOnArc(qDeg, e.startAngleDeg, e.includedAngleDeg)) {
                                    const double qRad = degToRad(qDeg);
                                    box.expand(Point2D{c.x + r * std::cos(qRad), c.y + r * std::sin(qRad)});
                                }
                            }
                        } else {
                            for (const auto& pt : e.points) {
                                box.expand(pt);
                            }
                        }
                        break;
                    case GeometricPrimitiveKind::DoubleLine:
                        if (e.points.size() >= 2) {
                            const Point2D d = subPt(e.points[1], e.points[0]);
                            const double len = std::sqrt(dot(d, d));
                            if (len > kEps) {
                                const Point2D n{-d.y / len, d.x / len};
                                box.expand(addPt(e.points[0], scalePt(n, e.radiusA)));
                                box.expand(subPt(e.points[0], scalePt(n, e.radiusB)));
                                box.expand(addPt(e.points[1], scalePt(n, e.radiusA)));
                                box.expand(subPt(e.points[1], scalePt(n, e.radiusB)));
                            }
                        }
                        for (const auto& pt : e.points) {
                            box.expand(pt);
                        }
                        break;
                    case GeometricPrimitiveKind::Symbol:
                        if (!e.points.empty()) {
                            const Point2D& c = e.points.front();
                            const double hw = 0.5 * std::abs(e.radiusA);
                            const double hh = 0.5 * std::abs(e.radiusB);
                            if (hw > 0.0 || hh > 0.0) {
                                box.expand(rotateAround({c.x - hw, c.y - hh}, c, e.rotationDeg));
                                box.expand(rotateAround({c.x + hw, c.y - hh}, c, e.rotationDeg));
                                box.expand(rotateAround({c.x + hw, c.y + hh}, c, e.rotationDeg));
                                box.expand(rotateAround({c.x - hw, c.y + hh}, c, e.rotationDeg));
                            } else {
                                box.expand(c);
                            }
                        }
                        break;
                    case GeometricPrimitiveKind::Text:
                        if (!e.points.empty()) {
                            const Point2D& p = e.points.front();
                            const double h = std::max(0.0, e.textHeightM);
                            const double w = static_cast<double>(e.text.size()) * 0.6 * h;
                            box.expand(p);
                            if (w > 0.0 || h > 0.0) {
                                box.expand(rotateAround({p.x + w, p.y}, p, e.rotationDeg));
                                box.expand(rotateAround({p.x + w, p.y + h}, p, e.rotationDeg));
                                box.expand(rotateAround({p.x, p.y + h}, p, e.rotationDeg));
                            }
                        }
                        break;
                    default:
                        for (const auto& pt : e.points) {
                            box.expand(pt);
                        }
                        break;
                }
            }
        },
        entity);
    return box;
}

BoundingBox2D computeProjectBounds(const Project& project, bool visibleLayersOnly) {
    BoundingBox2D bounds;
    for (const auto& [_, ent] : project.entities) {
        if (visibleLayersOnly && !isLayerVisible(project, getEntityBase(ent).layer)) {
            continue;
        }
        if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
            if (auto pA = tryGetNodePosition(project, pipe->startNodeId)) {
                bounds.expand(*pA);
            }
            if (auto pB = tryGetNodePosition(project, pipe->endNodeId)) {
                bounds.expand(*pB);
            }
        } else if (const auto* wire = std::get_if<WireEntity>(&ent)) {
            if (auto pA = tryGetNodePosition(project, wire->startNodeId)) {
                bounds.expand(*pA);
            }
            if (auto pB = tryGetNodePosition(project, wire->endNodeId)) {
                bounds.expand(*pB);
            }
        } else {
            bounds.expand(computeEntityBounds(ent));
        }
    }
    return bounds;
}

GeometricPrimitiveEntity makePointEntity(const Point2D& pt, const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Point;
    e.points = {pt};
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeSingleLine(const Point2D& a, const Point2D& b, const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::SingleLine;
    e.points = {a, b};
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeDoubleLine(const Point2D& a,
                                        const Point2D& b,
                                        double leftOffsetM,
                                        double rightOffsetM,
                                        bool solidFill,
                                        const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::DoubleLine;
    e.points = {a, b};
    e.radiusA = leftOffsetM;
    e.radiusB = rightOffsetM;
    e.filled = solidFill;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makePolyline(const std::vector<Point2D>& pts, bool closed, const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Polyline;
    e.points = pts;
    e.closed = closed;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeRectangle2Point(const Point2D& cornerA,
                                             const Point2D& cornerB,
                                             const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Rectangle;
    e.closed = true;
    e.points = {cornerA, {cornerB.x, cornerA.y}, cornerB, {cornerA.x, cornerB.y}};
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeRectangle3Point(const Point2D& p1,
                                             const Point2D& p2,
                                             const Point2D& p3,
                                             const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Rectangle;
    e.closed = true;
    e.base.layer = layer;

    const Point2D v = subPt(p2, p1);
    const double len = std::sqrt(dot(v, v));
    if (len > kEps) {
        const Point2D n{-v.y / len, v.x / len};
        const double h = dot(subPt(p3, p1), n);
        e.points = {p1, p2, addPt(p2, scalePt(n, h)), addPt(p1, scalePt(n, h))};
    } else {
        e.points = {p1, p2, p3};
    }
    return e;
}

GeometricPrimitiveEntity makeRegularPolygon(const Point2D& center,
                                            double radiusM,
                                            int sides,
                                            double rotationDeg,
                                            const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Polygon;
    e.closed = true;
    e.radiusA = radiusM;
    e.rotationDeg = rotationDeg;
    e.base.layer = layer;

    const int n = std::max(3, sides);
    e.points.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double ang = degToRad(rotationDeg + (360.0 * static_cast<double>(i)) / static_cast<double>(n));
        e.points.push_back({center.x + radiusM * std::cos(ang),
                            center.y + radiusM * std::sin(ang)});
    }
    return e;
}

GeometricPrimitiveEntity makeCircleCenterRadius(const Point2D& center,
                                                double radiusM,
                                                const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Circle;
    e.closed = true;
    e.points = {center};
    e.radiusA = radiusM;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeCircleDiameter(const Point2D& p1,
                                            const Point2D& p2,
                                            const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Circle;
    e.closed = true;
    e.points = {{0.5 * (p1.x + p2.x), 0.5 * (p1.y + p2.y)}};
    e.radiusA = 0.5 * dist(p1, p2);
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeCircle3Point(const Point2D& p1,
                                          const Point2D& p2,
                                          const Point2D& p3,
                                          const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Circle;
    e.closed = true;
    e.base.layer = layer;

    Point2D center;
    double radius = 0.0;
    if (computeCircumcircle(p1, p2, p3, center, radius)) {
        e.points = {center};
        e.radiusA = radius;
    } else {
        e.points = {p1, p2, p3};
        e.radiusA = 0.0;
    }
    return e;
}

GeometricPrimitiveEntity makeEllipse(const Point2D& center,
                                     double rxM,
                                     double ryM,
                                     double rotationDeg,
                                     const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Ellipse;
    e.closed = true;
    e.points = {center};
    e.radiusA = rxM;
    e.radiusB = ryM;
    e.rotationDeg = rotationDeg;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeArcStartMidEnd(const Point2D& start,
                                            const Point2D& mid,
                                            const Point2D& end,
                                            const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Arc;
    e.base.layer = layer;

    Point2D center;
    double radius = 0.0;
    if (computeCircumcircle(start, mid, end, center, radius)) {
        const double aStart = normalizeAngleDeg(radToDeg(std::atan2(start.y - center.y, start.x - center.x)));
        const double aMid = normalizeAngleDeg(radToDeg(std::atan2(mid.y - center.y, mid.x - center.x)));
        const double aEnd = normalizeAngleDeg(radToDeg(std::atan2(end.y - center.y, end.x - center.x)));
        const double sweepMid = normalizeAngleDeg(aMid - aStart);
        const double sweepEnd = normalizeAngleDeg(aEnd - aStart);
        e.points = {center};
        e.radiusA = radius;
        e.startAngleDeg = aStart;
        e.includedAngleDeg = (sweepMid <= sweepEnd) ? sweepEnd : (sweepEnd - 360.0);
    } else {
        e.points = {start, mid, end};
        e.radiusA = 0.0;
    }
    return e;
}

GeometricPrimitiveEntity makeArcCenterStartEnd(const Point2D& center,
                                               const Point2D& start,
                                               const Point2D& end,
                                               const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Arc;
    e.base.layer = layer;
    e.points = {center};
    e.radiusA = dist(center, start);
    const double aStart = normalizeAngleDeg(radToDeg(std::atan2(start.y - center.y, start.x - center.x)));
    const double aEnd = normalizeAngleDeg(radToDeg(std::atan2(end.y - center.y, end.x - center.x)));
    double sweep = normalizeAngleDeg(aEnd - aStart);
    if (sweep < kEps) {
        sweep = 360.0;
    }
    e.startAngleDeg = aStart;
    e.includedAngleDeg = sweep;
    return e;
}

GeometricPrimitiveEntity makeCurve(const std::vector<Point2D>& controlPts,
                                   GeometricPrimitiveKind curveKind,
                                   const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = curveKind;
    e.points = controlPts;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeTextEntity(const Point2D& position,
                                        const std::string& text,
                                        double heightM,
                                        double rotationDeg,
                                        const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Text;
    e.points = {position};
    e.text = text;
    e.textHeightM = heightM;
    e.rotationDeg = rotationDeg;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeSymbolEntity(const Point2D& position,
                                          const std::string& symbolName,
                                          double widthM,
                                          double heightM,
                                          double rotationDeg,
                                          const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Symbol;
    e.points = {position};
    e.styleName = symbolName;
    e.radiusA = widthM;
    e.radiusB = heightM;
    e.rotationDeg = rotationDeg;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeDimensionEntity(const std::vector<Point2D>& pts,
                                             const std::string& subtype,
                                             const std::string& label,
                                             double offsetM,
                                             const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = GeometricPrimitiveKind::Dimension;
    e.points = pts;
    e.styleName = subtype;
    e.text = label;
    e.radiusB = offsetM;
    e.base.layer = layer;
    return e;
}

GeometricPrimitiveEntity makeHatchOrFill(const std::vector<Point2D>& boundary,
                                         bool isFill,
                                         const std::string& pattern,
                                         const std::string& layer) {
    GeometricPrimitiveEntity e;
    e.kind = isFill ? GeometricPrimitiveKind::Fill : GeometricPrimitiveKind::Hatch;
    e.points = boundary;
    e.closed = true;
    e.filled = isFill;
    e.styleName = pattern;
    e.base.layer = layer;
    return e;
}

std::unique_ptr<ISnapEngine> createSnapEngine() {
    return std::make_unique<SnapEngine>();
}

}  // namespace irrigation::core
