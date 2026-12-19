#include <cmath>
#include <string>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

TEST_CASE("Direct keyboard entry parses distance, polar, absolute, US units and user origin") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    const UnitSettings us = UnitSettings::fromPreset(UnitPreset::US);

    // Distance along currentAngleDeg (0 deg)
    auto d1 = parseDirectEntry("34", {1.0, 2.0}, 0.0, metric);
    REQUIRE(d1.ok);
    CHECK(d1.kind == DirectEntryKind::Distance);
    CHECK_NEAR(d1.worldPoint.x, 35.0, 1e-9);
    CHECK_NEAR(d1.worldPoint.y, 2.0, 1e-9);
    CHECK_NEAR(d1.distanceM, 34.0, 1e-9);

    // Polar L,<A
    auto p1 = parseDirectEntry("34,<90", {0.0, 0.0}, 0.0, metric);
    REQUIRE(p1.ok);
    CHECK(p1.kind == DirectEntryKind::Polar);
    CHECK_NEAR(p1.worldPoint.x, 0.0, 1e-9);
    CHECK_NEAR(p1.worldPoint.y, 34.0, 1e-9);
    CHECK_NEAR(p1.angleDeg, 90.0, 1e-9);

    // Polar with whitespace
    auto p2 = parseDirectEntry(" 10 , < 180 ", {5.0, 5.0}, 0.0, metric);
    REQUIRE(p2.ok);
    CHECK_NEAR(p2.worldPoint.x, -5.0, 1e-9);
    CHECK_NEAR(p2.worldPoint.y, 5.0, 1e-9);

    // Absolute 0,0
    auto a1 = parseDirectEntry("0,0", {50.0, 50.0}, 0.0, metric);
    REQUIRE(a1.ok);
    CHECK(a1.kind == DirectEntryKind::AbsoluteCoords);
    CHECK_NEAR(a1.worldPoint.x, 0.0, 1e-9);
    CHECK_NEAR(a1.worldPoint.y, 0.0, 1e-9);

    // US units (ft -> m)
    auto u1 = parseDirectEntry("10", {0.0, 0.0}, 0.0, us);
    REQUIRE(u1.ok);
    CHECK_NEAR(u1.worldPoint.x, 3.048, 1e-9);
    CHECK_NEAR(u1.distanceM, 3.048, 1e-9);

    // US absolute + user origin offset (userOrigin stored in meters)
    auto u2 = parseDirectEntry("10,20", {0.0, 0.0}, 0.0, us, true, {100.0, 200.0});
    REQUIRE(u2.ok);
    CHECK_NEAR(u2.worldPoint.x, 103.048, 1e-9);
    CHECK_NEAR(u2.worldPoint.y, 206.096, 1e-9);

    // Reject malformed inputs cleanly
    CHECK(!parseDirectEntry("", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("   ", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("abc", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("1,2,3", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("10,<abc", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("NaN", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("inf", {0, 0}, 0, metric).ok);
    CHECK(!parseDirectEntry("12 34", {0, 0}, 0, metric).ok);
}

TEST_CASE("parseCoordinatePair accepts comma, semicolon, whitespace and rejects bad strings") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    const UnitSettings us = UnitSettings::fromPreset(UnitPreset::US);

    auto c1 = parseCoordinatePair("12.5, -3.25", metric);
    REQUIRE(c1.has_value());
    CHECK_NEAR(c1->x, 12.5, 1e-9);
    CHECK_NEAR(c1->y, -3.25, 1e-9);

    auto c2 = parseCoordinatePair("4.0;5.5", metric);
    REQUIRE(c2.has_value());
    CHECK_NEAR(c2->x, 4.0, 1e-9);
    CHECK_NEAR(c2->y, 5.5, 1e-9);

    auto c3 = parseCoordinatePair("  10   20  ", us, true, {1.0, 2.0});
    REQUIRE(c3.has_value());
    CHECK_NEAR(c3->x, 1.0 + 3.048, 1e-9);
    CHECK_NEAR(c3->y, 2.0 + 6.096, 1e-9);

    CHECK(!parseCoordinatePair("", metric).has_value());
    CHECK(!parseCoordinatePair("10", metric).has_value());
    CHECK(!parseCoordinatePair("1,2,3", metric).has_value());
    CHECK(!parseCoordinatePair("1 2 3", metric).has_value());
    CHECK(!parseCoordinatePair("nan,0", metric).has_value());
}

TEST_CASE("Ortho constraint, grid snap and snap tolerance clamping") {
    // 0-deg ortho
    auto o1 = constrainOrtho({0.0, 0.0}, {10.0, 2.0}, 0.0);
    CHECK_NEAR(o1.x, 10.0, 1e-9);
    CHECK_NEAR(o1.y, 0.0, 1e-9);

    auto o2 = constrainOrtho({0.0, 0.0}, {1.0, 8.0}, 0.0);
    CHECK_NEAR(o2.x, 0.0, 1e-9);
    CHECK_NEAR(o2.y, 8.0, 1e-9);

    // 45-deg rotated ortho
    auto o3 = constrainOrtho({0.0, 0.0}, {5.0, 5.1}, 45.0);
    CHECK_NEAR(o3.x, o3.y, 1e-9);
    CHECK_NEAR(o3.x, 5.05, 1e-9);

    // Grid snap with non-zero origin
    auto g1 = snapToGrid({2.3, 4.8}, 1.0, 2.0, {0.5, 0.5});
    CHECK_NEAR(g1.x, 2.5, 1e-9);
    CHECK_NEAR(g1.y, 4.5, 1e-9);

    // Tolerance clamp
    CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 0.01, 0.05, 2.0), 0.05, 1e-9);
    CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 0.25, 0.05, 2.0), 0.5, 1e-9);
    CHECK_NEAR(computeEffectiveSnapToleranceM(2.0, 5.0, 0.05, 2.0), 2.0, 1e-9);
}

TEST_CASE("Geometric primitive builders produce exact geometry") {
    auto cd = makeCircleDiameter({0.0, 0.0}, {10.0, 0.0});
    REQUIRE(cd.points.size() == 1);
    CHECK_NEAR(cd.points[0].x, 5.0, 1e-9);
    CHECK_NEAR(cd.points[0].y, 0.0, 1e-9);
    CHECK_NEAR(cd.radiusA, 5.0, 1e-9);

    auto c3 = makeCircle3Point({0.0, 5.0}, {5.0, 0.0}, {-5.0, 0.0});
    REQUIRE(c3.points.size() == 1);
    CHECK_NEAR(c3.points[0].x, 0.0, 1e-9);
    CHECK_NEAR(c3.points[0].y, 0.0, 1e-9);
    CHECK_NEAR(c3.radiusA, 5.0, 1e-9);

    auto poly = makeRegularPolygon({0.0, 0.0}, 10.0, 4, 0.0);
    REQUIRE(poly.points.size() == 4);
    CHECK_NEAR(poly.points[0].x, 10.0, 1e-9);
    CHECK_NEAR(poly.points[0].y, 0.0, 1e-9);
    CHECK_NEAR(poly.points[1].x, 0.0, 1e-9);
    CHECK_NEAR(poly.points[1].y, 10.0, 1e-9);

    auto rect3 = makeRectangle3Point({0.0, 0.0}, {4.0, 0.0}, {4.0, 3.0});
    REQUIRE(rect3.points.size() == 4);
    CHECK_NEAR(rect3.points[2].x, 4.0, 1e-9);
    CHECK_NEAR(rect3.points[2].y, 3.0, 1e-9);
    CHECK_NEAR(rect3.points[3].x, 0.0, 1e-9);
    CHECK_NEAR(rect3.points[3].y, 3.0, 1e-9);

    auto arcSME = makeArcStartMidEnd({5.0, 0.0}, {0.0, 5.0}, {-5.0, 0.0});
    REQUIRE(arcSME.points.size() == 1);
    CHECK_NEAR(arcSME.points[0].x, 0.0, 1e-9);
    CHECK_NEAR(arcSME.points[0].y, 0.0, 1e-9);
    CHECK_NEAR(arcSME.radiusA, 5.0, 1e-9);
    CHECK_NEAR(arcSME.startAngleDeg, 0.0, 1e-9);
    CHECK_NEAR(arcSME.includedAngleDeg, 180.0, 1e-9);

    auto arcCSE = makeArcCenterStartEnd({0.0, 0.0}, {0.0, 4.0}, {-4.0, 0.0});
    REQUIRE(arcCSE.points.size() == 1);
    CHECK_NEAR(arcCSE.radiusA, 4.0, 1e-9);
    CHECK_NEAR(arcCSE.startAngleDeg, 90.0, 1e-9);
    CHECK_NEAR(arcCSE.includedAngleDeg, 90.0, 1e-9);
}

TEST_CASE("computeEntityBounds and computeProjectBounds cover all entity types") {
    Project p = Project::createNew();

    // Circle
    auto circleId = p.addEntity(makeCircleCenterRadius({10.0, 20.0}, 3.0));
    auto cb = computeEntityBounds(*p.findEntity(circleId));
    REQUIRE(cb.valid);
    CHECK_NEAR(cb.min.x, 7.0, 1e-9);
    CHECK_NEAR(cb.min.y, 17.0, 1e-9);
    CHECK_NEAR(cb.max.x, 13.0, 1e-9);
    CHECK_NEAR(cb.max.y, 23.0, 1e-9);

    // Ellipse (unrotated)
    auto elId = p.addEntity(makeEllipse({0.0, 0.0}, 5.0, 2.0, 0.0));
    auto eb = computeEntityBounds(*p.findEntity(elId));
    REQUIRE(eb.valid);
    CHECK_NEAR(eb.min.x, -5.0, 1e-9);
    CHECK_NEAR(eb.max.y, 2.0, 1e-9);

    // Arc (0..180 deg)
    auto arcId = p.addEntity(makeArcCenterStartEnd({0.0, 0.0}, {4.0, 0.0}, {-4.0, 0.0}));
    auto ab = computeEntityBounds(*p.findEntity(arcId));
    REQUIRE(ab.valid);
    CHECK_NEAR(ab.min.x, -4.0, 1e-9);
    CHECK_NEAR(ab.min.y, 0.0, 1e-9);
    CHECK_NEAR(ab.max.x, 4.0, 1e-9);
    CHECK_NEAR(ab.max.y, 4.0, 1e-9);

    // Pipe endpoints resolved in project bounds
    HydraulicJunctionEntity j1; j1.position = {-20.0, 0.0};
    HydraulicJunctionEntity j2; j2.position = {30.0, 15.0};
    EntityId j1Id = p.addEntity(j1);
    EntityId j2Id = p.addEntity(j2);
    PipeEntity pipe; pipe.startNodeId = j1Id; pipe.endNodeId = j2Id;
    p.addEntity(pipe);

    // Raster image on hidden layer
    RasterImageEntity img;
    img.base.layer = "HIDDEN_TEST";
    img.origin = {100.0, 100.0};
    img.widthM = 10.0;
    img.heightM = 5.0;
    p.layers.push_back({"HIDDEN_TEST", false, false, false, {0, 0, 0, 255}, 1, 1.0, {}});
    p.addEntity(img);

    auto visBounds = computeProjectBounds(p, true);
    REQUIRE(visBounds.valid);
    CHECK_NEAR(visBounds.min.x, -20.0, 1e-9);
    CHECK_NEAR(visBounds.max.x, 30.0, 1e-9);

    auto allBounds = computeProjectBounds(p, false);
    REQUIRE(allBounds.valid);
    CHECK_NEAR(allBounds.max.x, 110.0, 1e-9);
    CHECK_NEAR(allBounds.max.y, 105.0, 1e-9);
}

TEST_CASE("ISnapEngine implements all 11 geometric snaps accurately") {
    Project p = Project::createNew();
    auto snapper = createSnapEngine();

    // Horizontal line (0,0) -> (10,0)
    const EntityId hLine = p.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}));
    // Vertical line (5,-5) -> (5,5)
    const EntityId vLine = p.addEntity(makeSingleLine({5.0, -5.0}, {5.0, 5.0}));
    // Circle at (20, 0), radius 5
    const EntityId circle = p.addEntity(makeCircleCenterRadius({20.0, 0.0}, 5.0));
    // Hidden layer line at (100,0)->(110,0)
    p.layers.push_back({"HIDDEN_SNAP", false, false, false, {0, 0, 0, 255}, 1, 1.0, {}});
    p.addEntity(makeSingleLine({100.0, 0.0}, {110.0, 0.0}, "HIDDEN_SNAP"));

    // 1. Endpoint
    {
        SnapQuery q;
        q.cursor = {9.8, 0.1};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Endpoint};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.mode == SnapMode::Endpoint);
        CHECK(r.targetEntityId == hLine);
        CHECK_NEAR(r.point.x, 10.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 2. Midpoint
    {
        SnapQuery q;
        q.cursor = {5.1, 0.2};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Midpoint};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.mode == SnapMode::Midpoint);
        CHECK_NEAR(r.point.x, 5.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 3. Percent (interior 25% and extension >100% / <0%)
    {
        SnapQuery q;
        q.cursor = {2.4, 0.1};
        q.toleranceM = 0.5;
        q.percentValue = 25.0;
        q.activeModes = {SnapMode::Percent};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK_NEAR(r.point.x, 2.5, 1e-9);

        q.cursor = {12.1, 0.0};
        q.percentValue = 120.0;
        auto rExt = snapper->findSnap(p, q);
        REQUIRE(rExt.found);
        CHECK_NEAR(rExt.point.x, 12.0, 1e-9);

        q.cursor = {-1.9, 0.0};
        q.percentValue = -20.0;
        auto rNeg = snapper->findSnap(p, q);
        REQUIRE(rNeg.found);
        CHECK_NEAR(rNeg.point.x, -2.0, 1e-9);
    }

    // 4. Closest
    {
        SnapQuery q;
        q.cursor = {3.2, 0.3};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Closest};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.mode == SnapMode::Closest);
        CHECK_NEAR(r.point.x, 3.2, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 5. Object (on circle boundary)
    {
        SnapQuery q;
        q.cursor = {20.0, 5.2};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Object};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.targetEntityId == circle);
        CHECK_NEAR(r.point.x, 20.0, 1e-9);
        CHECK_NEAR(r.point.y, 5.0, 1e-9);
    }

    // 6. Center
    {
        SnapQuery q;
        q.cursor = {20.2, -0.1};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Center};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.targetEntityId == circle);
        CHECK_NEAR(r.point.x, 20.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 7. Quadrant
    {
        SnapQuery q;
        q.cursor = {24.8, 0.2};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Quadrant};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK_NEAR(r.point.x, 25.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 8. Perpendicular
    {
        SnapQuery q;
        q.cursor = {3.0, 0.2};
        q.referencePoint = Point2D{3.0, 7.0};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Perpendicular};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.targetEntityId == hLine);
        CHECK_NEAR(r.point.x, 3.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 9. Tangent (ref at (10, 0), circle at (20, 0) r=5 -> d=10, cos(alpha)=0.5 -> alpha=60 deg)
    {
        SnapQuery q;
        q.cursor = {17.5, 4.3};
        q.referencePoint = Point2D{10.0, 0.0};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Tangent};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.targetEntityId == circle);
        CHECK_NEAR(r.point.x, 17.5, 1e-6);
        CHECK_NEAR(r.point.y, 5.0 * std::sqrt(3.0) * 0.5, 1e-6);
    }

    // 10. Intersection (seg-seg at (5,0))
    {
        SnapQuery q;
        q.cursor = {5.1, -0.1};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Intersection};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.mode == SnapMode::Intersection);
        CHECK_NEAR(r.point.x, 5.0, 1e-9);
        CHECK_NEAR(r.point.y, 0.0, 1e-9);
    }

    // 11. Parallel (ref at (2, 10), cursor near line parallel to hLine through (2,10))
    {
        SnapQuery q;
        q.cursor = {8.0, 10.15};
        q.referencePoint = Point2D{2.0, 10.0};
        q.toleranceM = 0.5;
        q.activeModes = {SnapMode::Parallel};
        auto r = snapper->findSnap(p, q);
        REQUIRE(r.found);
        CHECK(r.mode == SnapMode::Parallel);
        CHECK_NEAR(r.point.x, 8.0, 1e-9);
        CHECK_NEAR(r.point.y, 10.0, 1e-9);
    }

    // Respect visibleLayersOnly and excludeEntityId
    {
        SnapQuery q;
        q.cursor = {100.0, 0.0};
        q.toleranceM = 0.5;
        q.visibleLayersOnly = true;
        q.activeModes = {SnapMode::Endpoint};
        CHECK(!snapper->findSnap(p, q).found);

        q.visibleLayersOnly = false;
        CHECK(snapper->findSnap(p, q).found);

        SnapQuery qEx;
        qEx.cursor = {5.0, 5.0};
        qEx.toleranceM = 0.5;
        qEx.excludeEntityId = vLine;
        qEx.activeModes = {SnapMode::Endpoint};
        CHECK(!snapper->findSnap(p, qEx).found);
    }
}

TEST_CASE("GeometricPrimitiveEntity new M3 fields round-trip through JSON persistence") {
    Project p = Project::createNew();
    auto arc = makeArcCenterStartEnd({1.0, 2.0}, {4.0, 2.0}, {1.0, 5.0}, "DRAWING");
    arc.radiusB = 1.25;
    arc.filled = true;
    arc.styleName = "ANSI31";
    arc.textHeightM = 0.75;
    arc.zOrder = 42;
    const EntityId id = p.addEntity(arc);

    auto repo = createProjectRepository();
    auto jsonRes = repo->serializeToJson(p);
    REQUIRE(jsonRes.ok());

    auto loadRes = repo->deserializeFromJson(*jsonRes.value);
    REQUIRE(loadRes.ok());

    const auto* loaded = std::get_if<GeometricPrimitiveEntity>(loadRes.value->findEntity(id));
    REQUIRE(loaded != nullptr);
    CHECK_NEAR(loaded->radiusA, 3.0, 1e-9);
    CHECK_NEAR(loaded->radiusB, 1.25, 1e-9);
    CHECK_NEAR(loaded->startAngleDeg, 0.0, 1e-9);
    CHECK_NEAR(loaded->includedAngleDeg, 90.0, 1e-9);
    CHECK(loaded->filled == true);
    CHECK_EQ(loaded->styleName, std::string("ANSI31"));
    CHECK_NEAR(loaded->textHeightM, 0.75, 1e-9);
    CHECK_EQ(loaded->zOrder, 42);
    CHECK(loaded->base.unknown.extraJson.empty());

    // Legacy JSON omitting new M3 fields loads defaults cleanly.
    const std::string legacyJson = R"({
        "schema_version": 1,
        "next_entity_uid": 2,
        "entities": [
            {
                "type": "geometric_primitive",
                "uid": 1,
                "layer": "DRAWING",
                "user_attributes": "",
                "kind": "single_line",
                "points": [{"x": 0.0, "y": 0.0}, {"x": 5.0, "y": 0.0}],
                "closed": false,
                "text": "",
                "rotation_deg": 0.0,
                "color": {"r": 0, "g": 0, "b": 0, "a": 255},
                "line_type": 1,
                "line_width": 1.0
            }
        ]
    })";
    auto legacyRes = repo->deserializeFromJson(legacyJson);
    REQUIRE(legacyRes.ok());
    const auto* legacyEnt = std::get_if<GeometricPrimitiveEntity>(legacyRes.value->findEntity(1));
    REQUIRE(legacyEnt != nullptr);
    CHECK_NEAR(legacyEnt->radiusA, 0.0, 1e-9);
    CHECK_NEAR(legacyEnt->includedAngleDeg, 360.0, 1e-9);
    CHECK(legacyEnt->filled == false);
    CHECK_NEAR(legacyEnt->textHeightM, 0.25, 1e-9);
    CHECK_EQ(legacyEnt->zOrder, 0);
}

TEST_CASE("WP7: circumcircle keeps sub-millimetre precision at survey coordinates") {
    // Circle centre (650000, 5250000), R = 0.25 m; all points exactly representable.
    const double cx = 650000.0;
    const double cy = 5250000.0;
    auto c3 = makeCircle3Point({cx + 0.25, cy}, {cx, cy + 0.25}, {cx - 0.25, cy});
    REQUIRE(c3.points.size() == 1);
    CHECK_NEAR(c3.points[0].x, cx, 1e-9);
    CHECK_NEAR(c3.points[0].y, cy, 1e-9);
    CHECK_NEAR(c3.radiusA, 0.25, 1e-9);

    // Arc through the same three points (start, mid, end): counter-clockwise 180 deg.
    auto arc = makeArcStartMidEnd({cx + 0.25, cy}, {cx, cy + 0.25}, {cx - 0.25, cy});
    REQUIRE(arc.points.size() == 1);
    CHECK_NEAR(arc.points[0].x, cx, 1e-9);
    CHECK_NEAR(arc.points[0].y, cy, 1e-9);
    CHECK_NEAR(arc.radiusA, 0.25, 1e-9);
    CHECK_NEAR(arc.includedAngleDeg, 180.0, 1e-6);
}

TEST_CASE("WP7: number parsing is strict and accepts explicit plus / exponent forms") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    auto c = parseCoordinatePair("+1.5, -2e1", metric);
    REQUIRE(c.has_value());
    CHECK_NEAR(c->x, 1.5, 1e-12);
    CHECK_NEAR(c->y, -20.0, 1e-12);
    auto d = parseCoordinatePair(".5;5.", metric);
    REQUIRE(d.has_value());
    CHECK_NEAR(d->x, 0.5, 1e-12);
    CHECK_NEAR(d->y, 5.0, 1e-12);
    CHECK(!parseCoordinatePair("+-1,2", metric).has_value());
    CHECK(!parseCoordinatePair("0x10,2", metric).has_value());
    CHECK(!parseCoordinatePair("1e999,2", metric).has_value());
    CHECK(!parseCoordinatePair("1.5abc,2", metric).has_value());
}
