#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
namespace fs = std::filesystem;

namespace {

constexpr double kTol = 1e-6;
constexpr double kSnapTol = 1e-5;

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("irrigation_m3_acc_" + tag + "_" + std::to_string(stamp));
        fs::create_directories(path_);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    [[nodiscard]] const fs::path& path() const noexcept { return path_; }

private:
    fs::path path_;
};

[[nodiscard]] bool containsId(const std::vector<EntityId>& ids, EntityId target) {
    return std::find(ids.begin(), ids.end(), target) != ids.end();
}

[[nodiscard]] bool hitContainsId(const std::vector<SelectionHit>& hits, EntityId target) {
    return std::any_of(hits.begin(), hits.end(),
                       [target](const SelectionHit& h) { return h.id == target; });
}

[[nodiscard]] const GeometricPrimitiveEntity* asGeom(const Project& project, EntityId id) {
    const auto* ent = project.findEntity(id);
    if (!ent) {
        return nullptr;
    }
    return std::get_if<GeometricPrimitiveEntity>(ent);
}

[[nodiscard]] const Layer* findLayer(const Project& project, const std::string& name) {
    for (const auto& layer : project.layers) {
        if (layer.name == name) {
            return &layer;
        }
    }
    return nullptr;
}

[[nodiscard]] bool pointsNear(const Point2D& a, const Point2D& b, double tol = kTol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol;
}

[[nodiscard]] double segmentLength(const GeometricPrimitiveEntity& g) {
    if (g.points.size() < 2) {
        return 0.0;
    }
    return std::hypot(g.points[1].x - g.points[0].x, g.points[1].y - g.points[0].y);
}

[[nodiscard]] Project makeEmptyMetricProject() {
    return Project::createNew(UnitPreset::Metric, DesignSize::Medium);
}

}  // namespace

// ============================================================================
// AC-M3-SNAP-001: Endpoint, Midpoint, Percent (incl. <0 and >100), Closest, Object
// ============================================================================

TEST_CASE("AC-M3-SNAP-001: Endpoint, Midpoint, Percent (incl. <0 and >100), Closest, Object") {
    auto snapEngine = createSnapEngine();
    REQUIRE(snapEngine != nullptr);

    Project project = makeEmptyMetricProject();
    const EntityId lineId = project.addEntity(
        makeSingleLine({0.0, 0.0}, {10.0, 0.0}, builtInLayerName(BuiltInLayerId::Drawing)));
    const EntityId pointId = project.addEntity(
        makePointEntity({20.0, 15.0}, builtInLayerName(BuiltInLayerId::Drawing)));

    // Endpoint (start and end)
    {
        SnapQuery q;
        q.cursor = {0.15, -0.1};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Endpoint};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Endpoint);
        CHECK_EQ(res.targetEntityId, lineId);
        CHECK_NEAR(res.point.x, 0.0, kSnapTol);
        CHECK_NEAR(res.point.y, 0.0, kSnapTol);

        q.cursor = {9.8, 0.2};
        const auto resEnd = snapEngine->findSnap(project, q);
        REQUIRE(resEnd.found);
        CHECK_EQ(resEnd.mode, SnapMode::Endpoint);
        CHECK_EQ(resEnd.targetEntityId, lineId);
        CHECK_NEAR(resEnd.point.x, 10.0, kSnapTol);
        CHECK_NEAR(resEnd.point.y, 0.0, kSnapTol);
    }

    // Midpoint
    {
        SnapQuery q;
        q.cursor = {5.1, 0.2};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Midpoint};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Midpoint);
        CHECK_EQ(res.targetEntityId, lineId);
        CHECK_NEAR(res.point.x, 5.0, kSnapTol);
        CHECK_NEAR(res.point.y, 0.0, kSnapTol);
    }

    // Percent (interior 25%, negative extension -25%, beyond-end extension 150%)
    {
        SnapQuery q;
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Percent};

        q.percentValue = 25.0;
        q.cursor = {2.6, 0.1};
        const auto r25 = snapEngine->findSnap(project, q);
        REQUIRE(r25.found);
        CHECK_EQ(r25.mode, SnapMode::Percent);
        CHECK_EQ(r25.targetEntityId, lineId);
        CHECK_NEAR(r25.point.x, 2.5, kSnapTol);
        CHECK_NEAR(r25.point.y, 0.0, kSnapTol);

        q.percentValue = -25.0;
        q.cursor = {-2.4, 0.1};
        const auto rNeg = snapEngine->findSnap(project, q);
        REQUIRE(rNeg.found);
        CHECK_EQ(rNeg.mode, SnapMode::Percent);
        CHECK_EQ(rNeg.targetEntityId, lineId);
        CHECK_NEAR(rNeg.point.x, -2.5, kSnapTol);
        CHECK_NEAR(rNeg.point.y, 0.0, kSnapTol);

        q.percentValue = 150.0;
        q.cursor = {14.9, 0.1};
        const auto rOver = snapEngine->findSnap(project, q);
        REQUIRE(rOver.found);
        CHECK_EQ(rOver.mode, SnapMode::Percent);
        CHECK_EQ(rOver.targetEntityId, lineId);
        CHECK_NEAR(rOver.point.x, 15.0, kSnapTol);
        CHECK_NEAR(rOver.point.y, 0.0, kSnapTol);
    }

    // Closest
    {
        SnapQuery q;
        q.cursor = {3.25, 0.4};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Closest};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Closest);
        CHECK_EQ(res.targetEntityId, lineId);
        CHECK_NEAR(res.point.x, 3.25, kSnapTol);
        CHECK_NEAR(res.point.y, 0.0, kSnapTol);
    }

    // Object (standalone point primitive and hydraulic outlet anchor)
    {
        SnapQuery q;
        q.cursor = {20.2, 14.9};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Object};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Object);
        CHECK_EQ(res.targetEntityId, pointId);
        CHECK_NEAR(res.point.x, 20.0, kSnapTol);
        CHECK_NEAR(res.point.y, 15.0, kSnapTol);

        // Excluded entity is skipped
        q.excludeEntityId = pointId;
        const auto resExcluded = snapEngine->findSnap(project, q);
        CHECK(!resExcluded.found);
    }
}

// ============================================================================
// AC-M3-SNAP-002: Center, Quadrant (0/90/180/270 deg), Perpendicular, Tangent
// ============================================================================

TEST_CASE("AC-M3-SNAP-002: Center, Quadrant (0/90/180/270 deg), Perpendicular, Tangent") {
    auto snapEngine = createSnapEngine();
    REQUIRE(snapEngine != nullptr);

    Project project = makeEmptyMetricProject();
    const std::string layer = builtInLayerName(BuiltInLayerId::Drawing);
    const EntityId circleId = project.addEntity(makeCircleCenterRadius({2.0, -1.0}, 3.0, layer));
    const EntityId lineId = project.addEntity(makeSingleLine({0.0, 10.0}, {12.0, 10.0}, layer));
    const EntityId tangentCircleId = project.addEntity(makeCircleCenterRadius({0.0, -20.0}, 3.0, layer));

    // Center
    {
        SnapQuery q;
        q.cursor = {2.15, -0.85};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Center};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Center);
        CHECK_EQ(res.targetEntityId, circleId);
        CHECK_NEAR(res.point.x, 2.0, kSnapTol);
        CHECK_NEAR(res.point.y, -1.0, kSnapTol);
    }

    // Quadrants (0, 90, 180, 270 deg)
    {
        const struct {
            Point2D cursor;
            Point2D expected;
        } cases[] = {
            {{5.1, -0.9}, {5.0, -1.0}},   // 0 deg
            {{1.9, 2.1}, {2.0, 2.0}},     // 90 deg
            {{-1.1, -1.05}, {-1.0, -1.0}}, // 180 deg
            {{2.05, -4.1}, {2.0, -4.0}},  // 270 deg
        };

        for (const auto& tc : cases) {
            SnapQuery q;
            q.cursor = tc.cursor;
            q.toleranceM = 0.5;
            q.activeModes = {SnapMode::Quadrant};
            const auto res = snapEngine->findSnap(project, q);
            REQUIRE(res.found);
            CHECK_EQ(res.mode, SnapMode::Quadrant);
            CHECK_EQ(res.targetEntityId, circleId);
            CHECK_NEAR(res.point.x, tc.expected.x, kSnapTol);
            CHECK_NEAR(res.point.y, tc.expected.y, kSnapTol);
        }
    }

    // Perpendicular
    {
        SnapQuery q;
        q.referencePoint = Point2D{4.5, 16.0};
        q.cursor = {4.6, 10.1};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Perpendicular};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Perpendicular);
        CHECK_EQ(res.targetEntityId, lineId);
        CHECK_NEAR(res.point.x, 4.5, kSnapTol);
        CHECK_NEAR(res.point.y, 10.0, kSnapTol);
    }

    // Tangent (3-4-5 right triangle: ref at (5, -20), center (0, -20), r = 3)
    // Exact tangent points: (1.8, -17.6) and (1.8, -22.4)
    {
        SnapQuery q;
        q.referencePoint = Point2D{5.0, -20.0};
        q.cursor = {1.85, -17.55};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Tangent};
        const auto resTop = snapEngine->findSnap(project, q);
        REQUIRE(resTop.found);
        CHECK_EQ(resTop.mode, SnapMode::Tangent);
        CHECK_EQ(resTop.targetEntityId, tangentCircleId);
        CHECK_NEAR(resTop.point.x, 1.8, kSnapTol);
        CHECK_NEAR(resTop.point.y, -17.6, kSnapTol);

        q.cursor = {1.85, -22.45};
        const auto resBot = snapEngine->findSnap(project, q);
        REQUIRE(resBot.found);
        CHECK_EQ(resBot.mode, SnapMode::Tangent);
        CHECK_EQ(resBot.targetEntityId, tangentCircleId);
        CHECK_NEAR(resBot.point.x, 1.8, kSnapTol);
        CHECK_NEAR(resBot.point.y, -22.4, kSnapTol);
    }
}

// ============================================================================
// AC-M3-SNAP-003: Intersection (segment-segment & segment-circle) and Parallel
// ============================================================================

TEST_CASE("AC-M3-SNAP-003: Intersection (segment-segment & segment-circle) and Parallel") {
    auto snapEngine = createSnapEngine();
    REQUIRE(snapEngine != nullptr);

    Project project = makeEmptyMetricProject();
    const std::string layer = builtInLayerName(BuiltInLayerId::Drawing);

    // Segment-segment intersection at (5, 5)
    project.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 10.0}, layer));
    project.addEntity(makeSingleLine({0.0, 10.0}, {10.0, 0.0}, layer));

    // Segment-circle intersection (circle center (30, 0) r=5, line y=3 -> (26,3) & (34,3))
    project.addEntity(makeCircleCenterRadius({30.0, 0.0}, 5.0, layer));
    project.addEntity(makeSingleLine({20.0, 3.0}, {40.0, 3.0}, layer));

    // Reference segment for Parallel snap (horizontal along y=-10)
    project.addEntity(makeSingleLine({0.0, -10.0}, {10.0, -10.0}, layer));
    // Sloped segment for Parallel snap (direction 3:4 -> unit (0.6, 0.8))
    project.addEntity(makeSingleLine({50.0, 0.0}, {56.0, 8.0}, layer));

    // Segment-segment
    {
        SnapQuery q;
        q.cursor = {5.1, 4.9};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Intersection};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Intersection);
        CHECK_NEAR(res.point.x, 5.0, kSnapTol);
        CHECK_NEAR(res.point.y, 5.0, kSnapTol);
    }

    // Segment-circle (both intersections)
    {
        SnapQuery q;
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Intersection};

        q.cursor = {34.1, 2.9};
        const auto rRight = snapEngine->findSnap(project, q);
        REQUIRE(rRight.found);
        CHECK_EQ(rRight.mode, SnapMode::Intersection);
        CHECK_NEAR(rRight.point.x, 34.0, kSnapTol);
        CHECK_NEAR(rRight.point.y, 3.0, kSnapTol);

        q.cursor = {25.9, 3.1};
        const auto rLeft = snapEngine->findSnap(project, q);
        REQUIRE(rLeft.found);
        CHECK_EQ(rLeft.mode, SnapMode::Intersection);
        CHECK_NEAR(rLeft.point.x, 26.0, kSnapTol);
        CHECK_NEAR(rLeft.point.y, 3.0, kSnapTol);
    }

    // Parallel (horizontal)
    {
        SnapQuery q;
        q.referencePoint = Point2D{2.0, -5.0};
        q.cursor = {7.0, -4.85};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Parallel};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Parallel);
        CHECK_NEAR(res.point.x, 7.0, kSnapTol);
        CHECK_NEAR(res.point.y, -5.0, kSnapTol);
    }

    // Parallel (sloped 3:4 segment, direction unit (0.6, 0.8))
    {
        SnapQuery q;
        q.referencePoint = Point2D{60.0, 0.0};
        q.cursor = {63.0, 4.1};  // slight offset off the parallel line through (60,0)
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Parallel};
        const auto res = snapEngine->findSnap(project, q);
        REQUIRE(res.found);
        CHECK_EQ(res.mode, SnapMode::Parallel);
        // Dot((3.0, 4.1), (0.6, 0.8)) = 1.8 + 3.28 = 5.08
        CHECK_NEAR(res.point.x, 60.0 + 5.08 * 0.6, kSnapTol);
        CHECK_NEAR(res.point.y, 0.0 + 5.08 * 0.8, kSnapTol);
    }
}

// ============================================================================
// AC-M3-ENTRY-001: Direct Entry, User Origin, Ortho, Grid, Snap Tol, Goto Coords
// ============================================================================

TEST_CASE("AC-M3-ENTRY-001: Direct entry, User Origin, Ortho, Grid, tolerance clamp, Goto Coords") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    const UnitSettings us = UnitSettings::fromPreset(UnitPreset::US);
    const double ft34InM = convertLength(34.0, LengthUnit::Foot, LengthUnit::Meter);

    // Metric direct entry
    {
        const auto rDist = parseDirectEntry("34", {1.0, 2.0}, 0.0, metric);
        REQUIRE(rDist.ok);
        CHECK_EQ(rDist.kind, DirectEntryKind::Distance);
        CHECK_NEAR(rDist.distanceM, 34.0, kTol);
        CHECK_NEAR(rDist.worldPoint.x, 35.0, kTol);
        CHECK_NEAR(rDist.worldPoint.y, 2.0, kTol);

        const auto rPolar = parseDirectEntry("34,<90", {1.0, 2.0}, 0.0, metric);
        REQUIRE(rPolar.ok);
        CHECK_EQ(rPolar.kind, DirectEntryKind::Polar);
        CHECK_NEAR(rPolar.distanceM, 34.0, kTol);
        CHECK_NEAR(rPolar.angleDeg, 90.0, kTol);
        CHECK_NEAR(rPolar.worldPoint.x, 1.0, kTol);
        CHECK_NEAR(rPolar.worldPoint.y, 36.0, kTol);

        const auto rAbs = parseDirectEntry("0,0", {1.0, 2.0}, 0.0, metric);
        REQUIRE(rAbs.ok);
        CHECK_EQ(rAbs.kind, DirectEntryKind::AbsoluteCoords);
        CHECK_NEAR(rAbs.worldPoint.x, 0.0, kTol);
        CHECK_NEAR(rAbs.worldPoint.y, 0.0, kTol);
    }

    // US units direct entry (converts feet to canonical meters)
    {
        const auto rDist = parseDirectEntry("34", {1.0, 2.0}, 0.0, us);
        REQUIRE(rDist.ok);
        CHECK_EQ(rDist.kind, DirectEntryKind::Distance);
        CHECK_NEAR(rDist.distanceM, ft34InM, kTol);
        CHECK_NEAR(rDist.worldPoint.x, 1.0 + ft34InM, kTol);
        CHECK_NEAR(rDist.worldPoint.y, 2.0, kTol);

        const auto rPolar = parseDirectEntry("34,<90", {1.0, 2.0}, 0.0, us);
        REQUIRE(rPolar.ok);
        CHECK_EQ(rPolar.kind, DirectEntryKind::Polar);
        CHECK_NEAR(rPolar.distanceM, ft34InM, kTol);
        CHECK_NEAR(rPolar.angleDeg, 90.0, kTol);
        CHECK_NEAR(rPolar.worldPoint.x, 1.0, kTol);
        CHECK_NEAR(rPolar.worldPoint.y, 2.0 + ft34InM, kTol);

        const auto rAbs = parseDirectEntry("0,0", {5.0, 5.0}, 0.0, us);
        REQUIRE(rAbs.ok);
        CHECK_EQ(rAbs.kind, DirectEntryKind::AbsoluteCoords);
        CHECK_NEAR(rAbs.worldPoint.x, 0.0, kTol);
        CHECK_NEAR(rAbs.worldPoint.y, 0.0, kTol);
    }

    // User Origin offset
    {
        const Point2D origin{10.0, 20.0};
        const auto rZero = parseDirectEntry("0,0", {0.0, 0.0}, 0.0, metric, true, origin);
        REQUIRE(rZero.ok);
        CHECK_EQ(rZero.kind, DirectEntryKind::AbsoluteCoords);
        CHECK_NEAR(rZero.worldPoint.x, 10.0, kTol);
        CHECK_NEAR(rZero.worldPoint.y, 20.0, kTol);

        const auto rUsOffset = parseDirectEntry("10,20", {0.0, 0.0}, 0.0, us, true, origin);
        REQUIRE(rUsOffset.ok);
        CHECK_NEAR(rUsOffset.worldPoint.x,
                   10.0 + convertLength(10.0, LengthUnit::Foot, LengthUnit::Meter), kTol);
        CHECK_NEAR(rUsOffset.worldPoint.y,
                   20.0 + convertLength(20.0, LengthUnit::Foot, LengthUnit::Meter), kTol);
    }

    // Invalid entry rejected cleanly
    {
        CHECK(!parseDirectEntry("", {0.0, 0.0}, 0.0, metric).ok);
        CHECK(!parseDirectEntry("not_a_number", {0.0, 0.0}, 0.0, metric).ok);
        CHECK(!parseDirectEntry("34,<bad", {0.0, 0.0}, 0.0, metric).ok);
    }

    // Goto Coords dual-field coordinate pair paste (DEC-18)
    {
        const auto pMetric = parseCoordinatePair("12.5, 34.25", metric);
        REQUIRE(pMetric.has_value());
        CHECK_NEAR(pMetric->x, 12.5, kTol);
        CHECK_NEAR(pMetric->y, 34.25, kTol);

        const auto pUsOrigin = parseCoordinatePair("10,20", us, true, {1.0, 2.0});
        REQUIRE(pUsOrigin.has_value());
        CHECK_NEAR(pUsOrigin->x,
                   1.0 + convertLength(10.0, LengthUnit::Foot, LengthUnit::Meter), kTol);
        CHECK_NEAR(pUsOrigin->y,
                   2.0 + convertLength(20.0, LengthUnit::Foot, LengthUnit::Meter), kTol);

        CHECK(!parseCoordinatePair("12.5", metric).has_value());
        CHECK(!parseCoordinatePair("foo, bar", metric).has_value());
    }

    // Ortho constraint (0 deg and rotated 45 deg)
    {
        const Point2D h = constrainOrtho({1.0, 2.0}, {6.0, 3.0}, 0.0);
        CHECK_NEAR(h.x, 6.0, kTol);
        CHECK_NEAR(h.y, 2.0, kTol);

        const Point2D v = constrainOrtho({1.0, 2.0}, {2.0, 8.0}, 0.0);
        CHECK_NEAR(v.x, 1.0, kTol);
        CHECK_NEAR(v.y, 8.0, kTol);

        const Point2D rot = constrainOrtho({0.0, 0.0}, {10.0, 9.0}, 45.0);
        CHECK_NEAR(rot.x, 9.5, kTol);
        CHECK_NEAR(rot.y, 9.5, kTol);
    }

    // Snap-to-Grid (default origin and offset origin)
    {
        const Point2D g1 = snapToGrid({1.3, 2.7}, 0.5, 0.5);
        CHECK_NEAR(g1.x, 1.5, kTol);
        CHECK_NEAR(g1.y, 2.5, kTol);

        const Point2D g2 = snapToGrid({1.4, 2.4}, 1.0, 1.0, {0.2, 0.2});
        CHECK_NEAR(g2.x, 1.2, kTol);
        CHECK_NEAR(g2.y, 2.2, kTol);
    }

    // Effective snap tolerance clamping
    {
        CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 0.25, 0.05, 2.0), 0.5, kTol);
        CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 0.01, 0.05, 2.0), 0.05, kTol);
        CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 5.0, 0.05, 2.0), 2.0, kTol);
    }
}

// ============================================================================
// AC-M3-RECT-001: 2-Point Rectangle creation & resize to AT-02 dimensions
// ============================================================================

TEST_CASE("AC-M3-RECT-001: 2-Point Rectangle AT-02 dimensions (11.4 ft x 11.4 ft and 3.5 m x 3.5 m)") {
    auto editor = createGeometryEditor();
    REQUIRE(editor != nullptr);

    // Metric: 3.5 m x 3.5 m
    {
        Project project = Project::createNew(UnitPreset::Metric);
        const EntityId rectId = project.addEntity(
            makeRectangle2Point({1.0, 2.0}, {11.0, 8.0},
                                builtInLayerName(BuiltInLayerId::Drawing)));
        const auto before = computeEntityBounds(*project.findEntity(rectId));
        REQUIRE(before.valid);
        CHECK_NEAR(before.width(), 10.0, kTol);
        CHECK_NEAR(before.height(), 6.0, kTol);

        RectangleResizeParams params;
        params.lowerLeft = Point2D{0.0, 0.0};
        params.widthM = 3.5;
        params.heightM = 3.5;
        const Status st = editor->resizeRectangle(project, rectId, params);
        REQUIRE(st.ok());

        const auto after = computeEntityBounds(*project.findEntity(rectId));
        REQUIRE(after.valid);
        CHECK_NEAR(after.min.x, 0.0, kTol);
        CHECK_NEAR(after.min.y, 0.0, kTol);
        CHECK_NEAR(after.max.x, 3.5, kTol);
        CHECK_NEAR(after.max.y, 3.5, kTol);
        CHECK_NEAR(after.width(), 3.5, kTol);
        CHECK_NEAR(after.height(), 3.5, kTol);
    }

    // US: 11.4 ft x 11.4 ft converted to canonical meters
    {
        const double sideM = convertLength(11.4, LengthUnit::Foot, LengthUnit::Meter);
        Project project = Project::createNew(UnitPreset::US);
        const EntityId rectId = project.addEntity(
            makeRectangle2Point({0.0, 0.0}, {5.0, 5.0},
                                builtInLayerName(BuiltInLayerId::Drawing)));

        RectangleResizeParams params;
        params.lowerLeft = Point2D{0.0, 0.0};
        params.widthM = sideM;
        params.heightM = sideM;
        const Status st = editor->resizeRectangle(project, rectId, params);
        REQUIRE(st.ok());

        const auto after = computeEntityBounds(*project.findEntity(rectId));
        REQUIRE(after.valid);
        CHECK_NEAR(after.min.x, 0.0, kTol);
        CHECK_NEAR(after.min.y, 0.0, kTol);
        CHECK_NEAR(after.width(), sideM, kTol);
        CHECK_NEAR(after.height(), sideM, kTol);
        CHECK_NEAR(convertLength(after.width(), LengthUnit::Meter, LengthUnit::Foot), 11.4, kTol);
        CHECK_NEAR(convertLength(after.height(), LengthUnit::Meter, LengthUnit::Foot), 11.4, kTol);
    }
}

// ============================================================================
// AC-M3-COPY-001: 360° radial non-overlap + linear, array, mirror, offset
// ============================================================================

TEST_CASE("AC-M3-COPY-001: Radial 360 deg copy suppresses overlap; linear, array, mirror, offset") {
    auto editor = createGeometryEditor();
    REQUIRE(editor != nullptr);
    const std::string layer = builtInLayerName(BuiltInLayerId::Drawing);

    // Radial 360 deg: 4 copies -> 3 new entities, 4 total at 0/90/180/270 deg
    {
        Project project = makeEmptyMetricProject();
        const EntityId ptId = project.addEntity(makePointEntity({5.0, 0.0}, layer));
        const auto res = editor->copyRadial(project, {ptId}, {0.0, 0.0}, 360.0, 4);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->size(), static_cast<std::size_t>(3));
        CHECK_EQ(project.entities.size(), static_cast<std::size_t>(4));

        std::vector<Point2D> pts;
        for (const auto& [id, ent] : project.entities) {
            (void)id;
            const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent);
            REQUIRE(g != nullptr && g->points.size() == 1);
            pts.push_back(g->points[0]);
        }
        const Point2D expected[4] = {{5.0, 0.0}, {0.0, 5.0}, {-5.0, 0.0}, {0.0, -5.0}};
        for (const auto& exp : expected) {
            const bool found = std::any_of(
                pts.begin(), pts.end(),
                [&exp](const Point2D& p) { return pointsNear(p, exp, 1e-5); });
            CHECK(found);
        }
    }

    // Linear copy
    {
        Project project = makeEmptyMetricProject();
        const EntityId ptId = project.addEntity(makePointEntity({1.0, 2.0}, layer));
        const auto res = editor->copyLinear(project, {ptId}, {3.0, -1.0}, 3);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->size(), static_cast<std::size_t>(3));
        CHECK_EQ(project.entities.size(), static_cast<std::size_t>(4));

        for (int i = 0; i < 3; ++i) {
            const auto* g = asGeom(project, (*res.value)[static_cast<std::size_t>(i)]);
            REQUIRE(g != nullptr && g->points.size() == 1);
            CHECK_NEAR(g->points[0].x, 1.0 + (i + 1) * 3.0, kTol);
            CHECK_NEAR(g->points[0].y, 2.0 + (i + 1) * -1.0, kTol);
        }
    }

    // Array copy (3 cols x 2 rows = 6 total, 5 new)
    {
        Project project = makeEmptyMetricProject();
        const EntityId ptId = project.addEntity(makePointEntity({0.0, 0.0}, layer));
        const auto res = editor->copyArray(project, {ptId}, 3, 2, 2.0, 4.0);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->size(), static_cast<std::size_t>(5));
        CHECK_EQ(project.entities.size(), static_cast<std::size_t>(6));

        for (int c = 0; c < 3; ++c) {
            for (int r = 0; r < 2; ++r) {
                const Point2D expected{c * 2.0, r * 4.0};
                bool found = false;
                for (const auto& [id, ent] : project.entities) {
                    (void)id;
                    const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent);
                    if (g && g->points.size() == 1 && pointsNear(g->points[0], expected)) {
                        found = true;
                    }
                }
                CHECK(found);
            }
        }
    }

    // Mirror copy (keepOriginal = true and false)
    {
        Project project = makeEmptyMetricProject();
        const EntityId ptId = project.addEntity(makePointEntity({3.0, 4.0}, layer));
        const auto kept = editor->copyMirror(project, {ptId}, {0.0, 0.0}, {0.0, 10.0}, true);
        REQUIRE(kept.ok());
        CHECK_EQ(kept.value->size(), static_cast<std::size_t>(1));
        CHECK_EQ(project.entities.size(), static_cast<std::size_t>(2));
        const auto* mirrored = asGeom(project, (*kept.value)[0]);
        REQUIRE(mirrored != nullptr && mirrored->points.size() == 1);
        CHECK_NEAR(mirrored->points[0].x, -3.0, kTol);
        CHECK_NEAR(mirrored->points[0].y, 4.0, kTol);

        Project projMove = makeEmptyMetricProject();
        const EntityId pt2 = projMove.addEntity(makePointEntity({3.0, 4.0}, layer));
        const auto moved = editor->copyMirror(projMove, {pt2}, {0.0, 0.0}, {0.0, 10.0}, false);
        REQUIRE(moved.ok());
        CHECK_EQ(moved.value->size(), static_cast<std::size_t>(1));
        CHECK_EQ(projMove.entities.size(), static_cast<std::size_t>(1));
        const auto* movedEnt = asGeom(projMove, (*moved.value)[0]);
        REQUIRE(movedEnt != nullptr && movedEnt->points.size() == 1);
        CHECK_NEAR(movedEnt->points[0].x, -3.0, kTol);
        CHECK_NEAR(movedEnt->points[0].y, 4.0, kTol);
    }

    // Offset copy (left and right of horizontal segment)
    {
        Project project = makeEmptyMetricProject();
        const EntityId lineId = project.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}, layer));
        const auto leftRes = editor->copyOffset(project, lineId, 2.0, true);
        REQUIRE(leftRes.ok());
        REQUIRE(leftRes.value->size() == 1);
        const auto* leftLine = asGeom(project, (*leftRes.value)[0]);
        REQUIRE(leftLine != nullptr && leftLine->points.size() == 2);
        CHECK_NEAR(leftLine->points[0].x, 0.0, kTol);
        CHECK_NEAR(leftLine->points[0].y, 2.0, kTol);
        CHECK_NEAR(leftLine->points[1].x, 10.0, kTol);
        CHECK_NEAR(leftLine->points[1].y, 2.0, kTol);

        const auto rightRes = editor->copyOffset(project, lineId, 2.0, false);
        REQUIRE(rightRes.ok());
        REQUIRE(rightRes.value->size() == 1);
        const auto* rightLine = asGeom(project, (*rightRes.value)[0]);
        REQUIRE(rightLine != nullptr && rightLine->points.size() == 2);
        CHECK_NEAR(rightLine->points[0].x, 0.0, kTol);
        CHECK_NEAR(rightLine->points[0].y, -2.0, kTol);
        CHECK_NEAR(rightLine->points[1].x, 10.0, kTol);
        CHECK_NEAR(rightLine->points[1].y, -2.0, kTol);
    }
}

// ============================================================================
// AC-M3-SEL-001: SelectionFilter AND predicates + all selection modes
// ============================================================================

TEST_CASE("AC-M3-SEL-001: SelectionFilter AND predicates and hitTest/Window/Crossing/Lasso/Adjoining/All/Invert") {
    auto sel = createSelectionEngine();
    REQUIRE(sel != nullptr);

    Project project = makeEmptyMetricProject();
    const std::string drawLayer = builtInLayerName(BuiltInLayerId::Drawing);
    const std::string hiddenLayer = builtInLayerName(BuiltInLayerId::Temporary);
    const ColorRgba red{255, 0, 0, 255};
    const ColorRgba blue{0, 0, 255, 255};

    // Connected chain for adjoining test + window/crossing/lasso
    auto seg1 = makeSingleLine({0.0, 0.0}, {4.0, 0.0}, drawLayer);
    seg1.color = red;
    seg1.lineType = 2;
    seg1.lineWidth = 3.0;
    const EntityId seg1Id = project.addEntity(seg1);

    auto seg2 = makeSingleLine({4.0, 0.0}, {4.0, 4.0}, drawLayer);
    seg2.color = blue;
    seg2.lineType = 1;
    seg2.lineWidth = 1.0;
    const EntityId seg2Id = project.addEntity(seg2);

    // Line crossing window [1..5, -1..3] but not fully inside it
    auto crossLine = makeSingleLine({2.0, -5.0}, {2.0, 5.0}, drawLayer);
    crossLine.color = red;
    crossLine.lineType = 2;
    crossLine.lineWidth = 3.0;
    const EntityId crossLineId = project.addEntity(crossLine);

    // Entity on a hidden layer
    Layer* tmpLayer = nullptr;
    for (auto& l : project.layers) {
        if (l.name == hiddenLayer) {
            tmpLayer = &l;
        }
    }
    REQUIRE(tmpLayer != nullptr);
    tmpLayer->show = false;
    auto hiddenLine = makeSingleLine({1.0, 1.0}, {2.0, 1.0}, hiddenLayer);
    const EntityId hiddenId = project.addEntity(hiddenLine);

    // Hydraulic entity
    OutletEntity outlet;
    outlet.base.layer = builtInLayerName(BuiltInLayerId::Outlets);
    outlet.position = {20.0, 20.0};
    const EntityId outletId = project.addEntity(outlet);

    // Electrical entity
    LightEntity light;
    light.base.layer = builtInLayerName(BuiltInLayerId::Electrical);
    light.position = {25.0, 20.0};
    const EntityId lightId = project.addEntity(light);

    // SelectionFilter AND predicates
    {
        SelectionFilter f;
        f.layerName = drawLayer;
        f.color = red;
        f.lineType = 2;
        f.lineWidth = 3.0;
        f.entityType = EntityType::GeometricPrimitive;
        f.geometricKind = GeometricPrimitiveKind::SingleLine;
        f.group = EntityGroupFilter::Drawing;
        CHECK(f.isActive());

        const auto matched = sel->selectAll(project, f, true);
        CHECK_EQ(matched.size(), static_cast<std::size_t>(2));
        CHECK(containsId(matched, seg1Id));
        CHECK(containsId(matched, crossLineId));
        CHECK(!containsId(matched, seg2Id));
        CHECK(!containsId(matched, outletId));
        CHECK(!containsId(matched, lightId));

        // Breaking one AND clause excludes everything
        f.lineType = 99;
        CHECK(sel->selectAll(project, f, true).empty());

        SelectionFilter hydFilter;
        hydFilter.group = EntityGroupFilter::Hydraulic;
        const auto hyd = sel->selectAll(project, hydFilter, true);
        CHECK_EQ(hyd.size(), static_cast<std::size_t>(1));
        CHECK(containsId(hyd, outletId));

        SelectionFilter elecFilter;
        elecFilter.group = EntityGroupFilter::Electrical;
        const auto elec = sel->selectAll(project, elecFilter, true);
        CHECK_EQ(elec.size(), static_cast<std::size_t>(1));
        CHECK(containsId(elec, lightId));
    }

    // hitTest
    {
        const auto hits = sel->hitTest(project, {2.0, 0.05}, 0.25);
        CHECK(hitContainsId(hits, seg1Id));
        CHECK(hitContainsId(hits, crossLineId));
        CHECK(!hitContainsId(hits, outletId));
    }

    // Strict Window vs Crossing on box [-1..5, -1..5]
    {
        BoundingBox2D box;
        box.expand(Point2D{-1.0, -1.0});
        box.expand(Point2D{5.0, 5.0});

        const auto win = sel->selectWindow(project, box, {}, true);
        CHECK(containsId(win, seg1Id));
        CHECK(containsId(win, seg2Id));
        CHECK(!containsId(win, crossLineId));
        CHECK(!containsId(win, hiddenId));

        const auto cross = sel->selectCrossing(project, box, {}, true);
        CHECK(containsId(cross, seg1Id));
        CHECK(containsId(cross, seg2Id));
        CHECK(containsId(cross, crossLineId));
        CHECK(!containsId(cross, hiddenId));

        // visibleLayersOnly = false picks up hidden entity
        const auto winAll = sel->selectWindow(project, box, {}, false);
        CHECK(containsId(winAll, hiddenId));
    }

    // Lasso polygon enclosing outlet at (20, 20) only
    {
        const std::vector<Point2D> lasso = {
            {18.0, 18.0}, {22.0, 18.0}, {22.0, 22.0}, {18.0, 22.0}
        };
        const auto inside = sel->selectLasso(project, lasso, {}, true);
        CHECK_EQ(inside.size(), static_cast<std::size_t>(1));
        CHECK(containsId(inside, outletId));
    }

    // Adjoining chain: seg1 meets seg2 at (4, 0)
    {
        const auto chain = sel->selectAdjoining(project, seg1Id, 1e-4);
        CHECK(containsId(chain, seg1Id));
        CHECK(containsId(chain, seg2Id));
        CHECK(!containsId(chain, outletId));
    }

    // Invert selection
    {
        const auto allVisible = sel->selectAll(project, {}, true);
        const auto inv = sel->invertSelection(project, {seg1Id, seg2Id}, {}, true);
        CHECK_EQ(inv.size() + 2, allVisible.size());
        CHECK(!containsId(inv, seg1Id));
        CHECK(!containsId(inv, seg2Id));
        CHECK(containsId(inv, crossLineId));
        CHECK(containsId(inv, outletId));
        CHECK(containsId(inv, lightId));
    }
}

// ============================================================================
// AC-M3-EDIT-001: Hydraulic guards, geometric edits, zOrder, Change/DeleteType
// ============================================================================

TEST_CASE("AC-M3-EDIT-001: Edit ops reject hydraulics, succeed on geometry, zOrder, Change/DeleteType") {
    auto editor = createGeometryEditor();
    REQUIRE(editor != nullptr);
    const std::string layer = builtInLayerName(BuiltInLayerId::Drawing);

    Project project = makeEmptyMetricProject();

    // Hydraulic entity must be rejected by geometric-only editing operations
    OutletEntity outlet;
    outlet.base.layer = builtInLayerName(BuiltInLayerId::Outlets);
    outlet.position = {10.0, 10.0};
    const EntityId outletId = project.addEntity(outlet);
    const EntityId cutLineId = project.addEntity(makeSingleLine({5.0, 0.0}, {5.0, 10.0}, layer));

    CHECK(!editor->explodeEntity(project, outletId).ok());
    CHECK(!editor->breakSegment(project, outletId, {10.0, 10.0}).ok());
    CHECK(!editor->trimSegment(project, outletId, cutLineId, {9.0, 10.0}).ok());
    CHECK(!editor->extendSegment(project, outletId, cutLineId, true).ok());
    CHECK(!editor->resizeEntity(project, outletId, 2.0, 2.0, {0.0, 0.0}).ok());
    CHECK(!editor->moveVertex(project, outletId, 0, {12.0, 12.0}).ok());

    // Explode rectangle into 4 SingleLine entities
    {
        const EntityId rectId = project.addEntity(makeRectangle2Point({0.0, 0.0}, {4.0, 3.0}, layer));
        const auto exploded = editor->explodeEntity(project, rectId);
        REQUIRE(exploded.ok());
        CHECK_EQ(exploded.value->size(), static_cast<std::size_t>(4));
        CHECK(project.findEntity(rectId) == nullptr);
        double perimeter = 0.0;
        for (EntityId id : *exploded.value) {
            const auto* g = asGeom(project, id);
            REQUIRE(g != nullptr);
            CHECK_EQ(g->kind, GeometricPrimitiveKind::SingleLine);
            perimeter += segmentLength(*g);
        }
        CHECK_NEAR(perimeter, 14.0, kTol);
    }

    // Break segment at (4, 0)
    {
        const EntityId segId = project.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}, layer));
        const auto broken = editor->breakSegment(project, segId, {4.0, 0.0});
        REQUIRE(broken.ok());
        CHECK_EQ(broken.value->size(), static_cast<std::size_t>(2));
        double totalLen = 0.0;
        for (EntityId id : *broken.value) {
            const auto* g = asGeom(project, id);
            REQUIRE(g != nullptr);
            totalLen += segmentLength(*g);
        }
        CHECK_NEAR(totalLen, 10.0, kTol);
    }

    // Trim segment against cutting edge x = 6
    {
        const EntityId targetId = project.addEntity(makeSingleLine({0.0, 5.0}, {10.0, 5.0}, layer));
        const EntityId knifeId = project.addEntity(makeSingleLine({6.0, 0.0}, {6.0, 10.0}, layer));
        REQUIRE(editor->trimSegment(project, targetId, knifeId, {2.0, 5.0}).ok());
        const auto* g = asGeom(project, targetId);
        REQUIRE(g != nullptr);
        CHECK_NEAR(segmentLength(*g), 6.0, kTol);
    }

    // Extend segment to boundary x = 8
    {
        const EntityId targetId = project.addEntity(makeSingleLine({0.0, 7.0}, {4.0, 7.0}, layer));
        const EntityId boundId = project.addEntity(makeSingleLine({8.0, 0.0}, {8.0, 10.0}, layer));
        REQUIRE(editor->extendSegment(project, targetId, boundId, true).ok());
        const auto* g = asGeom(project, targetId);
        REQUIRE(g != nullptr);
        CHECK_NEAR(segmentLength(*g), 8.0, kTol);
    }

    // Resize & MoveVertex on valid geometry
    {
        const EntityId segId = project.addEntity(makeSingleLine({0.0, 20.0}, {4.0, 20.0}, layer));
        REQUIRE(editor->resizeEntity(project, segId, 2.0, 1.0, {0.0, 20.0}).ok());
        const auto* resized = asGeom(project, segId);
        REQUIRE(resized != nullptr);
        CHECK_NEAR(resized->points[1].x, 8.0, kTol);

        REQUIRE(editor->moveVertex(project, segId, 1, {9.0, 21.0}).ok());
        const auto* moved = asGeom(project, segId);
        REQUIRE(moved != nullptr);
        CHECK_NEAR(moved->points[1].x, 9.0, kTol);
        CHECK_NEAR(moved->points[1].y, 21.0, kTol);
    }

    // BringToFront / SendToBack update zOrder
    {
        const EntityId a = project.addEntity(makePointEntity({30.0, 0.0}, layer));
        const EntityId b = project.addEntity(makePointEntity({31.0, 0.0}, layer));
        REQUIRE(editor->bringToFront(project, {a}).ok());
        CHECK(asGeom(project, a)->zOrder > asGeom(project, b)->zOrder);

        REQUIRE(editor->sendToBack(project, {a}).ok());
        CHECK(asGeom(project, a)->zOrder < asGeom(project, b)->zOrder);
    }

    // ChangeType & DeleteType apply match predicates accurately
    {
        const ColorRgba green{0, 180, 0, 255};
        const ColorRgba magenta{200, 0, 200, 255};

        auto l1 = makeSingleLine({40.0, 0.0}, {42.0, 0.0}, layer);
        l1.color = green;
        l1.lineType = 3;
        l1.lineWidth = 2.0;
        const EntityId l1Id = project.addEntity(l1);

        auto l2 = makeSingleLine({40.0, 1.0}, {42.0, 1.0}, layer);
        l2.color = green;
        l2.lineType = 1;
        l2.lineWidth = 1.0;
        const EntityId l2Id = project.addEntity(l2);

        ChangeTypeMatchSpec match;
        match.color = green;
        match.lineType = 3;
        match.geometricKind = GeometricPrimitiveKind::SingleLine;

        ChangeTypeApplySpec apply;
        apply.color = magenta;
        apply.lineWidth = 4.0;

        const auto changed = editor->changeType(project, {l1Id, l2Id}, match, apply);
        REQUIRE(changed.ok());
        CHECK_EQ(*changed.value, 1);
        CHECK_EQ(asGeom(project, l1Id)->color, magenta);
        CHECK_NEAR(asGeom(project, l1Id)->lineWidth, 4.0, kTol);
        CHECK_EQ(asGeom(project, l2Id)->color, green);

        ChangeTypeMatchSpec delMatch;
        delMatch.color = magenta;
        const auto deleted = editor->deleteType(project, {l1Id, l2Id}, delMatch);
        REQUIRE(deleted.ok());
        CHECK_EQ(*deleted.value, 1);
        CHECK(project.findEntity(l1Id) == nullptr);
        CHECK(project.findEntity(l2Id) != nullptr);
    }
}

// ============================================================================
// AC-M3-UNDO-001: IProjectService multi-step Undo/Redo (DEC-15), dirty, Undelete
// ============================================================================

TEST_CASE("AC-M3-UNDO-001: IProjectService Undo/Redo clears redo on branch, tracks dirty, Undelete") {
    auto service = createProjectService();
    REQUIRE(service != nullptr);

    REQUIRE(service->newProject(UnitPreset::Metric, DesignSize::Medium).ok());
    CHECK(!service->sessionState().dirty);
    CHECK(!service->canUndo());
    CHECK(!service->canRedo());

    EntityId firstId = kInvalidEntityId;
    EntityId secondId = kInvalidEntityId;
    EntityId branchId = kInvalidEntityId;

    // Step 1: add point A
    REQUIRE(service->applyMutation("Add Point A", [&](Project& p) {
        firstId = p.addEntity(makePointEntity({1.0, 2.0}));
        return Status::success();
    }).ok());
    CHECK(service->sessionState().dirty);
    CHECK(service->canUndo());
    CHECK(!service->canRedo());
    CHECK_EQ(service->undoLabel(), std::string("Add Point A"));

    // Step 2: add point B
    REQUIRE(service->applyMutation("Add Point B", [&](Project& p) {
        secondId = p.addEntity(makePointEntity({3.0, 4.0}));
        return Status::success();
    }).ok());
    CHECK_EQ(service->currentProject().entities.size(), static_cast<std::size_t>(2));

    // Undo Step 2
    REQUIRE(service->undo().ok());
    CHECK_EQ(service->currentProject().entities.size(), static_cast<std::size_t>(1));
    CHECK(service->currentProject().findEntity(firstId) != nullptr);
    CHECK(service->currentProject().findEntity(secondId) == nullptr);
    CHECK(service->canRedo());
    CHECK_EQ(service->redoLabel(), std::string("Add Point B"));

    // Redo Step 2
    REQUIRE(service->redo().ok());
    CHECK_EQ(service->currentProject().entities.size(), static_cast<std::size_t>(2));
    CHECK(service->currentProject().findEntity(secondId) != nullptr);
    CHECK(!service->canRedo());

    // Undo Step 2 then branch -> redo stack cleared
    REQUIRE(service->undo().ok());
    REQUIRE(service->canRedo());
    REQUIRE(service->applyMutation("Add Point C", [&](Project& p) {
        branchId = p.addEntity(makePointEntity({5.0, 6.0}));
        return Status::success();
    }).ok());
    CHECK(!service->canRedo());
    CHECK_EQ(service->currentProject().entities.size(), static_cast<std::size_t>(2));
    CHECK(service->currentProject().findEntity(branchId) != nullptr);

    // Delete Point C and restore via Undelete
    auto editor = createGeometryEditor();
    REQUIRE(editor != nullptr);
    REQUIRE(service->applyMutation("Delete Point C", [&](Project& p) {
        return editor->deleteEntities(p, {branchId});
    }).ok());
    CHECK(service->currentProject().findEntity(branchId) == nullptr);

    REQUIRE(service->undelete().ok());
    CHECK(service->currentProject().findEntity(branchId) != nullptr);
    CHECK(service->sessionState().dirty);

    // Failed mutation leaves state intact
    const std::size_t countBeforeFail = service->currentProject().entities.size();
    const Status failSt = service->applyMutation("Failing Op", [](Project& p) {
        p.addEntity(makePointEntity({99.0, 99.0}));
        return Status::failure(ErrorCode::ValidationFailed, "boom");
    });
    CHECK(!failSt.ok());
    CHECK_EQ(service->currentProject().entities.size(), countBeforeFail);
}

// ============================================================================
// AC-M3-LAYER-001: Multi-layer site plan, Layer Groups, Saved Views, .irrproj RT
// ============================================================================

TEST_CASE("AC-M3-LAYER-001: User layers, Layer Groups, synced Saved Views, and lossless M3 round-trip") {
    auto editor = createGeometryEditor();
    auto repo = createProjectRepository();
    REQUIRE(editor != nullptr && repo != nullptr);

    Project project = makeEmptyMetricProject();

    // Built-in layer cannot be deleted or renamed
    const std::string builtInDraw = builtInLayerName(BuiltInLayerId::Drawing);
    CHECK(!editor->deleteUserLayer(project, builtInDraw).ok());
    CHECK(!editor->renameUserLayer(project, builtInDraw, "MyDrawing").ok());

    // Add user layers
    Layer siteLayer;
    siteLayer.name = "SiteBoundary";
    siteLayer.show = true;
    siteLayer.print = true;
    siteLayer.color = {120, 60, 0, 255};
    siteLayer.lineType = 2;
    siteLayer.lineWidth = 2.5;
    REQUIRE(editor->addUserLayer(project, siteLayer).ok());
    CHECK(!editor->addUserLayer(project, siteLayer).ok());  // duplicate rejected

    Layer tempUserLayer;
    tempUserLayer.name = "ScratchNotes";
    REQUIRE(editor->addUserLayer(project, tempUserLayer).ok());

    // Rename empty layer & verify non-empty user layer cannot be deleted
    REQUIRE(editor->renameUserLayer(project, "ScratchNotes", "SurveyNotes").ok());
    CHECK(findLayer(project, "ScratchNotes") == nullptr);
    CHECK(findLayer(project, "SurveyNotes") != nullptr);

    // Populate SiteBoundary with entity -> delete must fail
    const EntityId rectId = project.addEntity(makeRectangle2Point({0.0, 0.0}, {20.0, 12.0}, "SiteBoundary"));
    CHECK(!editor->deleteUserLayer(project, "SiteBoundary").ok());

    // Empty SurveyNotes can be deleted
    REQUIRE(editor->deleteUserLayer(project, "SurveyNotes").ok());
    CHECK(findLayer(project, "SurveyNotes") == nullptr);

    // Save & apply LayerGroup
    LayerGroup group;
    group.name = "BasePlanOnly";
    group.visibleLayers = {"SiteBoundary", builtInDraw};
    REQUIRE(editor->saveLayerGroup(project, group).ok());
    REQUIRE(editor->applyLayerGroup(project, "BasePlanOnly").ok());
    REQUIRE(findLayer(project, "SiteBoundary") != nullptr);
    CHECK(findLayer(project, "SiteBoundary")->show);
    REQUIRE(findLayer(project, builtInLayerName(BuiltInLayerId::Outlets)) != nullptr);
    CHECK(!findLayer(project, builtInLayerName(BuiltInLayerId::Outlets))->show);

    // Save & apply SavedView synced to LayerGroup
    SavedView view;
    view.name = "SiteOverview";
    view.minCorner = {-2.0, -2.0};
    view.maxCorner = {25.0, 16.0};
    view.syncedLayerGroup = "BasePlanOnly";
    REQUIRE(editor->saveView(project, view).ok());
    // Flip Outlets visible, then applySavedView should sync LayerGroup back
    Layer outletsLayer = *findLayer(project, builtInLayerName(BuiltInLayerId::Outlets));
    outletsLayer.show = true;
    REQUIRE(editor->setLayerProperties(project, outletsLayer).ok());
    const auto appliedView = editor->applySavedView(project, "SiteOverview");
    REQUIRE(appliedView.ok());
    CHECK_EQ(appliedView.value->name, std::string("SiteOverview"));
    CHECK(!findLayer(project, builtInLayerName(BuiltInLayerId::Outlets))->show);

    // Add every M3 geometric primitive kind with full attributes
    project.addEntity(makePointEntity({1.0, 1.0}, "SiteBoundary"));
    project.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}, builtInDraw));
    project.addEntity(makeDoubleLine({0.0, 2.0}, {10.0, 2.0}, 0.2, 0.3, true, builtInDraw));
    project.addEntity(makePolyline({{0.0, 4.0}, {3.0, 5.0}, {6.0, 4.0}}, false, builtInDraw));
    project.addEntity(makeRectangle3Point({0.0, 6.0}, {4.0, 6.0}, {4.0, 9.0}, builtInDraw));
    project.addEntity(makeRegularPolygon({12.0, 5.0}, 2.0, 6, 15.0, builtInDraw));
    project.addEntity(makeCircleCenterRadius({15.0, 5.0}, 1.5, builtInDraw));
    project.addEntity(makeCircleDiameter({17.0, 5.0}, {19.0, 5.0}, builtInDraw));
    project.addEntity(makeCircle3Point({0.0, 12.0}, {1.0, 13.0}, {2.0, 12.0}, builtInDraw));
    project.addEntity(makeEllipse({5.0, 12.0}, 2.0, 1.0, 30.0, builtInDraw));
    project.addEntity(makeArcStartMidEnd({8.0, 12.0}, {9.0, 13.0}, {10.0, 12.0}, builtInDraw));
    project.addEntity(makeArcCenterStartEnd({12.0, 12.0}, {13.0, 12.0}, {12.0, 13.0}, builtInDraw));
    project.addEntity(makeCurve({{0.0, 15.0}, {2.0, 17.0}, {4.0, 15.0}, {6.0, 17.0}},
                                GeometricPrimitiveKind::BezierCurve, builtInDraw));
    project.addEntity(makeCurve({{8.0, 15.0}, {10.0, 17.0}, {12.0, 15.0}},
                                GeometricPrimitiveKind::SplineCurve, builtInDraw));
    project.addEntity(makeTextEntity({1.0, 18.0}, "Turf Zone A", 0.75, 10.0,
                                     builtInLayerName(BuiltInLayerId::Text)));
    project.addEntity(makeSymbolEntity({5.0, 18.0}, "NorthArrow", 1.2, 1.8, 45.0,
                                       builtInLayerName(BuiltInLayerId::DrawingSymbols)));
    project.addEntity(makeDimensionEntity({{0.0, 0.0}, {20.0, 0.0}}, "linear", "20.0 m", -1.0,
                                          builtInLayerName(BuiltInLayerId::Annotations)));
    project.addEntity(makeHatchOrFill({{0.0, 0.0}, {3.0, 0.0}, {3.0, 3.0}, {0.0, 3.0}},
                                      false, "ANSI31", builtInDraw));
    project.addEntity(makeHatchOrFill({{4.0, 0.0}, {7.0, 0.0}, {7.0, 3.0}, {4.0, 3.0}},
                                      true, "SOLID", builtInDraw));

    // Set non-default zOrder and styling on the SiteBoundary rectangle
    if (auto* rect = std::get_if<GeometricPrimitiveEntity>(project.findEntityMutable(rectId))) {
        rect->color = {10, 120, 200, 255};
        rect->lineType = 4;
        rect->lineWidth = 2.25;
        rect->zOrder = 7;
    }

    // Round-trip via .irrproj file on disk
    ScopedTempDir dir("layer_rt");
    const fs::path filePath = dir.path() / "m3_site_plan.irrproj";
    REQUIRE(repo->saveToFile(project, filePath).ok());

    const auto loaded = repo->loadFromFile(filePath);
    REQUIRE(loaded.ok());
    CHECK_EQ(*loaded.value, project);
    CHECK_EQ(loaded.value->layers.size(), project.layers.size());
    CHECK_EQ(loaded.value->layerGroups.size(), static_cast<std::size_t>(1));
    CHECK_EQ(loaded.value->savedViews.size(), static_cast<std::size_t>(1));
    CHECK_EQ(loaded.value->entities.size(), project.entities.size());
}
