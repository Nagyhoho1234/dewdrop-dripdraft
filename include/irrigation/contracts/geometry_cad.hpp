// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

struct BoundingBox2D {
    Point2D min{0.0, 0.0};
    Point2D max{0.0, 0.0};
    bool valid = false;

    [[nodiscard]] double width() const noexcept { return valid ? (max.x - min.x) : 0.0; }
    [[nodiscard]] double height() const noexcept { return valid ? (max.y - min.y) : 0.0; }
    [[nodiscard]] Point2D center() const noexcept {
        return valid ? Point2D{0.5 * (min.x + max.x), 0.5 * (min.y + max.y)} : Point2D{};
    }
    [[nodiscard]] bool contains(const Point2D& pt, double tol = 0.0) const noexcept {
        return valid && pt.x >= min.x - tol && pt.x <= max.x + tol &&
               pt.y >= min.y - tol && pt.y <= max.y + tol;
    }
    [[nodiscard]] bool intersects(const BoundingBox2D& other) const noexcept {
        return valid && other.valid &&
               min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y;
    }
    void expand(const Point2D& pt) noexcept {
        if (!valid) {
            min = pt;
            max = pt;
            valid = true;
            return;
        }
        if (pt.x < min.x) min.x = pt.x;
        if (pt.y < min.y) min.y = pt.y;
        if (pt.x > max.x) max.x = pt.x;
        if (pt.y > max.y) max.y = pt.y;
    }
    void expand(const BoundingBox2D& other) noexcept {
        if (!other.valid) return;
        expand(other.min);
        expand(other.max);
    }

    bool operator==(const BoundingBox2D& other) const = default;
};

// All 11 geometric snaps (REQ-CMD-004).
enum class SnapMode {
    Midpoint,
    Endpoint,
    Perpendicular,
    Percent,
    Object,
    Intersection,
    Tangent,
    Closest,
    Center,
    Quadrant,
    Parallel
};

enum class DefaultSnapBehavior {
    Connect,
    Place,
    SnapToGrid
};

struct SnapQuery {
    Point2D cursor;
    std::optional<Point2D> referencePoint;  // Prior click for Perpendicular/Tangent/Parallel
    double toleranceM = 0.5;
    std::vector<SnapMode> activeModes;
    double percentValue = 50.0;  // Supports < 0 and > 100 extensions
    bool visibleLayersOnly = true;
    std::optional<EntityId> excludeEntityId;
};

struct SnapResult {
    bool found = false;
    Point2D point{0.0, 0.0};
    SnapMode mode = SnapMode::Endpoint;
    EntityId targetEntityId = kInvalidEntityId;
    double distanceM = 0.0;
};

// Direct keyboard entry (REQ-CMD-002, DEC-18).
enum class DirectEntryKind {
    Invalid,
    Distance,          // "34"
    Polar,             // "34,<90"
    AbsoluteCoords     // "X,Y"
};

struct DirectEntryResult {
    bool ok = false;
    DirectEntryKind kind = DirectEntryKind::Invalid;
    Point2D worldPoint{0.0, 0.0};
    double distanceM = 0.0;
    double angleDeg = 0.0;
    std::string errorMessage;
};

[[nodiscard]] DirectEntryResult parseDirectEntry(
    const std::string& input,
    const Point2D& basePoint,
    double currentAngleDeg,
    const UnitSettings& units,
    bool userOriginEnabled = false,
    const Point2D& userOrigin = {});

[[nodiscard]] std::optional<Point2D> parseCoordinatePair(
    const std::string& text,
    const UnitSettings& units,
    bool userOriginEnabled = false,
    const Point2D& userOrigin = {});

[[nodiscard]] Point2D constrainOrtho(
    const Point2D& anchor,
    const Point2D& cursor,
    double orthoAngleDeg = 0.0);

[[nodiscard]] Point2D snapToGrid(
    const Point2D& cursor,
    double spacingX,
    double spacingY,
    const Point2D& origin = {});

[[nodiscard]] double computeEffectiveSnapToleranceM(
    double paperToleranceMm,
    double worldMetersPerPaperMm,
    double minWorldM,
    double maxWorldM);

// Bounds calculation.
[[nodiscard]] BoundingBox2D computeEntityBounds(const EntityVariant& entity);
[[nodiscard]] BoundingBox2D computeProjectBounds(
    const Project& project,
    bool visibleLayersOnly = true);

// Geometric primitive builders (M3 drafting tools).
[[nodiscard]] GeometricPrimitiveEntity makePointEntity(const Point2D& pt, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeSingleLine(const Point2D& a, const Point2D& b, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeDoubleLine(const Point2D& a, const Point2D& b, double leftOffsetM, double rightOffsetM, bool solidFill = false, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makePolyline(const std::vector<Point2D>& pts, bool closed = false, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeRectangle2Point(const Point2D& cornerA, const Point2D& cornerB, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeRectangle3Point(const Point2D& p1, const Point2D& p2, const Point2D& p3, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeRegularPolygon(const Point2D& center, double radiusM, int sides, double rotationDeg = 0.0, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeCircleCenterRadius(const Point2D& center, double radiusM, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeCircleDiameter(const Point2D& p1, const Point2D& p2, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeCircle3Point(const Point2D& p1, const Point2D& p2, const Point2D& p3, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeEllipse(const Point2D& center, double rxM, double ryM, double rotationDeg = 0.0, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeArcStartMidEnd(const Point2D& start, const Point2D& mid, const Point2D& end, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeArcCenterStartEnd(const Point2D& center, const Point2D& start, const Point2D& end, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeCurve(const std::vector<Point2D>& controlPts, GeometricPrimitiveKind curveKind = GeometricPrimitiveKind::BezierCurve, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeTextEntity(const Point2D& position, const std::string& text, double heightM = 0.5, double rotationDeg = 0.0, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeSymbolEntity(const Point2D& position, const std::string& symbolName, double widthM = 1.0, double heightM = 1.0, double rotationDeg = 0.0, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeDimensionEntity(const std::vector<Point2D>& pts, const std::string& subtype = "linear", const std::string& label = "", double offsetM = 0.0, const std::string& layer = "");
[[nodiscard]] GeometricPrimitiveEntity makeHatchOrFill(const std::vector<Point2D>& boundary, bool isFill, const std::string& pattern = "", const std::string& layer = "");

class ISnapEngine {
public:
    virtual ~ISnapEngine() = default;

    [[nodiscard]] virtual SnapResult findSnap(
        const Project& project,
        const SnapQuery& query) const = 0;
};

[[nodiscard]] std::unique_ptr<ISnapEngine> createSnapEngine();

}  // namespace irrigation::core
