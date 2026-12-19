#include <chrono>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

OutletCatalogItem makeOutletCatalog(const std::string& id,
                                    OutletArcType arcType,
                                    double defaultArcDeg = 360.0) {
    OutletCatalogItem item;
    item.base.id = id;
    item.base.description = "Outlet " + id;
    item.base.supplierCode = "TEST";
    item.arcType = arcType;
    item.defaultArcDeg = defaultArcDeg;
    item.defaultPressureM = 20.0;
    return item;
}

std::vector<Point2D> makeRect(double x0, double y0, double x1, double y1) {
    return {
        Point2D{x0, y0},
        Point2D{x1, y0},
        Point2D{x1, y1},
        Point2D{x0, y1},
    };
}

}  // namespace

TEST_CASE("Douglas-Peucker simplification and 3D pipe length") {
    // Tolerance <= 0 returns copy unchanged.
    const std::vector<Point2D> line{{0, 0}, {5, 0.1}, {10, 0}};
    auto unchanged = simplifyPolylineDouglasPeucker(line, 0.0);
    CHECK_EQ(unchanged.size(), std::size_t{3});

    // Small size <= 2 unchanged.
    const std::vector<Point2D> seg{{0, 0}, {10, 0}};
    auto segOut = simplifyPolylineDouglasPeucker(seg, 1.0);
    CHECK_EQ(segOut.size(), std::size_t{2});

    // Drops near-collinear interior points relative to the split chords, preserves endpoints & peak.
    const std::vector<Point2D> noisy{
        {0, 0}, {1.25, 0.55}, {2.5, 0.95}, {5, 2.0}, {7.5, 1.05}, {8.75, 0.45}, {10, 0}
    };
    auto simplified = simplifyPolylineDouglasPeucker(noisy, 0.5);
    REQUIRE(simplified.size() == 3);
    CHECK_NEAR(simplified[0].x, 0.0, 1e-9);
    CHECK_NEAR(simplified[1].x, 5.0, 1e-9);
    CHECK_NEAR(simplified[1].y, 2.0, 1e-9);
    CHECK_NEAR(simplified[2].x, 10.0, 1e-9);

    // Closed polygon ring preserves closure and corners.
    const std::vector<Point2D> closedRect{
        {0, 0}, {5, 0.05}, {10, 0}, {10, 10}, {5, 9.95}, {0, 10}, {0, 0}
    };
    auto simplifiedClosed = simplifyPolylineDouglasPeucker(closedRect, 0.2);
    REQUIRE(simplifiedClosed.size() == 5);
    CHECK_NEAR(simplifiedClosed.front().x, simplifiedClosed.back().x, 1e-9);
    CHECK_NEAR(simplifiedClosed.front().y, simplifiedClosed.back().y, 1e-9);

    // 3D pipe length: (0,0,0) -> (3,4,12) = sqrt(9+16+144) = 13.
    CHECK_NEAR(computePipe3DLengthM({0, 0}, 0.0, {3, 4}, 12.0), 13.0, 1e-9);
}

TEST_CASE("Flat project defaults to Z=0 without errors") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();

    const auto sample = terrain->sampleElevation(proj, {12.5, -3.7});
    CHECK(sample.elevationM.has_value());
    CHECK_NEAR(*sample.elevationM, 0.0, 1e-12);
    CHECK(sample.isFlatDefault);
    CHECK(!sample.outsideSupportedDomain);
    CHECK(!sample.exactFeatureMatch);

    HydraulicJunctionEntity j1;
    j1.position = {0, 0};
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity j2;
    j2.position = {3, 4};
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    const EntityId pId = proj.addEntity(pipe);

    const auto summary = terrain->interpolateProjectNodeElevations(proj);
    CHECK(summary.isFlatProject);
    CHECK_EQ(summary.interpolatedCount, 2);
    CHECK_EQ(summary.unknownOutsideDomainCount, 0);
    CHECK(summary.diagnostics.empty());

    const auto& j1After = std::get<HydraulicJunctionEntity>(*proj.findEntity(j1Id));
    CHECK(j1After.elevationM.has_value());
    CHECK_NEAR(*j1After.elevationM, 0.0, 1e-12);

    const auto lenRes = terrain->computePipeLength3D(proj, pId);
    REQUIRE(lenRes.ok());
    CHECK_NEAR(*lenRes.value, 5.0, 1e-9);
}

TEST_CASE("TIN interpolation on tilted plane, feature averaging, constraint ridge, and DEC-08 out-of-domain") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();

    // Tilted plane z = 2*x + 3*y + 5.
    auto addSpot = [&](double x, double y, double z) {
        SpotHeightEntity s;
        s.position = {x, y};
        s.heightM = z;
        auto r = terrain->addSpotHeight(proj, s);
        REQUIRE(r.ok());
        const auto& stored = std::get<SpotHeightEntity>(*proj.findEntity(*r.value));
        CHECK_EQ(stored.base.layer, builtInLayerName(BuiltInLayerId::Elevations));
        return *r.value;
    };

    addSpot(0, 0, 5.0);
    addSpot(10, 0, 25.0);
    addSpot(10, 10, 55.0);
    addSpot(0, 10, 35.0);

    // Interior point (3, 4): expected z = 6 + 12 + 5 = 23.0.
    const auto inside = terrain->sampleElevation(proj, {3.0, 4.0});
    REQUIRE(inside.elevationM.has_value());
    CHECK_NEAR(*inside.elevationM, 23.0, 1e-6);
    CHECK(!inside.isFlatDefault);
    CHECK(!inside.outsideSupportedDomain);
    CHECK(!inside.exactFeatureMatch);

    // Outside convex hull -> DEC-08: std::nullopt + warning (NEVER clamp!).
    const auto outside = terrain->sampleElevation(proj, {15.0, 5.0});
    CHECK(!outside.elevationM.has_value());
    CHECK(outside.outsideSupportedDomain);
    CHECK(!outside.isFlatDefault);
    CHECK(!outside.warningMessage.empty());

    // Coincident spot heights averaged on exact match.
    addSpot(0, 0, 15.0);  // average with 5.0 -> 10.0
    const auto avgMatch = terrain->sampleElevation(proj, {0.0, 0.0});
    REQUIRE(avgMatch.elevationM.has_value());
    CHECK(avgMatch.exactFeatureMatch);
    CHECK_NEAR(*avgMatch.elevationM, 10.0, 1e-6);

    // Ridge contour constraint edge recovery test.
    auto ridgeProj = Project::createNew(UnitPreset::Metric);
    SpotHeightEntity sLeft;
    sLeft.position = {5.0, 0.0};
    sLeft.heightM = 0.0;
    REQUIRE(terrain->addSpotHeight(ridgeProj, sLeft).ok());

    SpotHeightEntity sRight;
    sRight.position = {5.0, 10.0};
    sRight.heightM = 0.0;
    REQUIRE(terrain->addSpotHeight(ridgeProj, sRight).ok());

    // Elongated diamond where unconstrained Delaunay prefers vertical edge (5,0)-(5,10),
    // but ridge contour forces horizontal edge (0,5)-(10,5) at height 10.
    ContourEntity ridge;
    ridge.vertices = {{0.0, 5.0}, {10.0, 5.0}};
    ridge.heightM = 10.0;
    REQUIRE(terrain->addContour(ridgeProj, ridge).ok());

    // Along the contour segment: exact 10.0.
    const auto onRidge = terrain->sampleElevation(ridgeProj, {5.0, 5.0});
    REQUIRE(onRidge.elevationM.has_value());
    CHECK(onRidge.exactFeatureMatch);
    CHECK_NEAR(*onRidge.elevationM, 10.0, 1e-6);

    // Slightly off ridge at (5, 2.5): triangle is (0,5,10)-(5,0,0)-(10,5,10) -> midpoint is 5.0!
    // (If unconstrained edge (5,0)-(5,10) had been used, z would be 0.0!)
    const auto offRidge = terrain->sampleElevation(ridgeProj, {5.0, 2.5});
    REQUIRE(offRidge.elevationM.has_value());
    CHECK_NEAR(*offRidge.elevationM, 5.0, 1e-6);

    // Check degenerate collinear domain: point on segment interpolates, off segment is unknown.
    auto colProj = Project::createNew(UnitPreset::Metric);
    ContourEntity c1;
    c1.vertices = {{0, 0}, {10, 0}};
    c1.heightM = 4.0;
    REQUIRE(terrain->addContour(colProj, c1).ok());

    const auto onCol = terrain->sampleElevation(colProj, {5.0, 0.0});
    REQUIRE(onCol.elevationM.has_value());
    CHECK(onCol.exactFeatureMatch);
    CHECK_NEAR(*onCol.elevationM, 4.0, 1e-6);

    const auto offCol = terrain->sampleElevation(colProj, {5.0, 1.0});
    CHECK(!offCol.elevationM.has_value());
    CHECK(offCol.outsideSupportedDomain);
}

TEST_CASE("interpolateProjectNodeElevations and computePipeLength3D handle out-of-domain nodes") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();

    SpotHeightEntity s1; s1.position = {0, 0}; s1.heightM = 0.0;
    SpotHeightEntity s2; s2.position = {10, 0}; s2.heightM = 0.0;
    SpotHeightEntity s3; s3.position = {0, 10}; s3.heightM = 10.0;
    REQUIRE(terrain->addSpotHeight(proj, s1).ok());
    REQUIRE(terrain->addSpotHeight(proj, s2).ok());
    REQUIRE(terrain->addSpotHeight(proj, s3).ok());

    HydraulicJunctionEntity jIn;
    jIn.position = {2, 2};
    const EntityId jInId = proj.addEntity(jIn);

    HydraulicJunctionEntity jOut;
    jOut.position = {20, 20};
    jOut.elevationM = 99.0;  // Must be cleared to std::nullopt!
    const EntityId jOutId = proj.addEntity(jOut);

    OutletEntity outOutside;
    outOutside.position = {30, 30};
    const EntityId outId = proj.addEntity(outOutside);

    PipeEntity slopedPipe;
    slopedPipe.startNodeId = jInId;
    slopedPipe.endNodeId = proj.addEntity(HydraulicJunctionEntity{.position = {2, 6}});
    const EntityId pSlopedId = proj.addEntity(slopedPipe);

    PipeEntity badPipe;
    badPipe.startNodeId = jInId;
    badPipe.endNodeId = jOutId;
    const EntityId pBadId = proj.addEntity(badPipe);

    const auto summary = terrain->interpolateProjectNodeElevations(proj);
    CHECK(!summary.isFlatProject);
    CHECK_EQ(summary.interpolatedCount, 2);
    CHECK_EQ(summary.unknownOutsideDomainCount, 1);

    const auto& jInAfter = std::get<HydraulicJunctionEntity>(*proj.findEntity(jInId));
    REQUIRE(jInAfter.elevationM.has_value());
    CHECK_NEAR(*jInAfter.elevationM, 2.0, 1e-6);

    const auto& jOutAfter = std::get<HydraulicJunctionEntity>(*proj.findEntity(jOutId));
    CHECK(!jOutAfter.elevationM.has_value());

    bool sawJOutWarn = false;
    bool sawOutletWarn = false;
    for (const auto& d : summary.diagnostics) {
        if (d.severity == DiagnosticSeverity::Warning && d.entityId == jOutId) {
            sawJOutWarn = true;
            CHECK(d.location.has_value());
        }
        if (d.severity == DiagnosticSeverity::Warning && d.entityId == outId) {
            sawOutletWarn = true;
            CHECK(d.location.has_value());
        }
    }
    CHECK(sawJOutWarn);
    CHECK(sawOutletWarn);

    // Pipe (2,2,2) -> (2,6,6): dx=0, dy=4, dz=4 -> sqrt(32).
    const auto lenSloped = terrain->computePipeLength3D(proj, pSlopedId);
    REQUIRE(lenSloped.ok());
    CHECK_NEAR(*lenSloped.value, std::sqrt(32.0), 1e-6);

    // Pipe with outside-domain endpoint returns ValidationFailed.
    const auto lenBad = terrain->computePipeLength3D(proj, pBadId);
    CHECK(!lenBad.ok());
    CHECK_EQ(lenBad.error, ErrorCode::ValidationFailed);
}

TEST_CASE("convertGeometryToElevations auto-chains lines, simplifies, and flags >4000 segments") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();

    // Two connected segments provided in reversed order plus a point marker.
    GeometricPrimitiveEntity l1;
    l1.kind = GeometricPrimitiveKind::SingleLine;
    l1.points = {{0, 0}, {5, 0.05}};
    const EntityId l1Id = proj.addEntity(l1);

    GeometricPrimitiveEntity l2;
    l2.kind = GeometricPrimitiveKind::SingleLine;
    l2.points = {{10, 0}, {5, 0.05}};  // Shared endpoint within 1e-4 (reversed).
    const EntityId l2Id = proj.addEntity(l2);

    GeometricPrimitiveEntity pt;
    pt.kind = GeometricPrimitiveKind::Point;
    pt.points = {{3, 4}};
    const EntityId ptId = proj.addEntity(pt);

    ConvertToElevationsParams params;
    params.simplificationToleranceM = 0.2;
    params.defaultHeightM = 12.5;
    params.replaceSourceGeometry = true;

    const auto conv = terrain->convertGeometryToElevations(proj, {l1Id, l2Id, ptId}, params);
    REQUIRE(conv.ok());
    CHECK_EQ(conv.value->createdContourIds.size(), std::size_t{1});
    CHECK_EQ(conv.value->createdSpotHeightIds.size(), std::size_t{1});
    CHECK_EQ(conv.value->originalSegmentCount, 2);
    CHECK_EQ(conv.value->simplifiedSegmentCount, 1);
    CHECK(!conv.value->exceededSegmentCapWarning);
    CHECK(proj.findEntity(l1Id) == nullptr);
    CHECK(proj.findEntity(l2Id) == nullptr);
    CHECK(proj.findEntity(ptId) == nullptr);

    const auto& spot = std::get<SpotHeightEntity>(*proj.findEntity(conv.value->createdSpotHeightIds[0]));
    CHECK_NEAR(spot.heightM, 12.5, 1e-9);
    CHECK_EQ(spot.base.layer, builtInLayerName(BuiltInLayerId::Elevations));

    // > 4000 segment cap warning.
    GeometricPrimitiveEntity hugePoly;
    hugePoly.kind = GeometricPrimitiveKind::Polyline;
    for (int i = 0; i <= 4005; ++i) {
        const double angle = static_cast<double>(i) * 0.05;
        hugePoly.points.push_back({static_cast<double>(i), std::sin(angle) * 2.0});
    }
    const EntityId hugeId = proj.addEntity(hugePoly);

    ConvertToElevationsParams capParams;
    capParams.simplificationToleranceM = 0.0;
    capParams.maxSolverSegments = 4000;
    capParams.replaceSourceGeometry = false;

    const auto capRes = terrain->convertGeometryToElevations(proj, {hugeId}, capParams);
    REQUIRE(capRes.ok());
    CHECK(capRes.value->exceededSegmentCapWarning);
    CHECK(!capRes.value->warningMessage.empty());
    CHECK_EQ(capRes.value->simplifiedSegmentCount, 4005);
    CHECK(proj.findEntity(hugeId) != nullptr);  // replaceSourceGeometry == false
}

TEST_CASE("0.5R corner, edge, interior arc alignment on 3.5x3.5 square, Matched rescaling, and auto-align on placeOutlet") {
    auto proj = Project::createNew(UnitPreset::Metric);
    proj.catalog.outlets.push_back(makeOutletCatalog("VAR", OutletArcType::Variable, 360.0));
    proj.catalog.outlets.push_back(makeOutletCatalog("MAT", OutletArcType::Matched, 360.0));
    proj.catalog.outlets.push_back(makeOutletCatalog("FIX", OutletArcType::Fixed, 180.0));
    proj.catalog.outlets.push_back(makeOutletCatalog("DEM", OutletArcType::DemandPoint, 360.0));

    auto areaEngine = createIrrigationAreaEngine();
    auto layoutEngine = createNetworkLayoutEngine();

    auto addTestOutlet = [&](const std::string& catId, Point2D pos, double flowLh, double radiusM) {
        OutletEntity o;
        o.position = pos;
        o.catalogOutletId = catId;
        o.flowLh = flowLh;
        o.radiusM = radiusM;
        o.arcDeg = 360.0;
        WettedRadiusArc arc;
        arc.radiusM = radiusM;
        arc.startAngleDeg = 0.0;
        arc.includedAngleDeg = 360.0;
        o.wettedRadius = arc;
        return proj.addEntity(o);
    };

    // Place outlets BEFORE creating the area (retroactive alignment test).
    const EntityId cBL = addTestOutlet("VAR", {0.0, 0.0}, 400.0, 3.5);
    const EntityId cBR = addTestOutlet("VAR", {3.5, 0.0}, 400.0, 3.5);
    const EntityId cTR = addTestOutlet("MAT", {3.5, 3.5}, 800.0, 3.5);  // Matched -> rescaled to 200 L/h!
    const EntityId cTL = addTestOutlet("VAR", {0.0, 3.5}, 400.0, 3.5);
    const EntityId eBot = addTestOutlet("MAT", {1.75, 0.0}, 600.0, 3.5);  // Edge -> 180 deg, 300 L/h!
    const EntityId eLeft = addTestOutlet("VAR", {0.0, 1.75}, 400.0, 3.5);
    const EntityId mid = addTestOutlet("VAR", {1.75, 1.75}, 400.0, 3.5);
    const EntityId fixedOut = addTestOutlet("FIX", {0.0, 0.0}, 400.0, 3.5);
    const EntityId demOut = addTestOutlet("DEM", {0.0, 0.0}, 500.0, 3.5);

    IrrigationAreaEntity area;
    area.name = "Lawn";
    area.vertices = makeRect(0.0, 0.0, 3.5, 3.5);
    area.setArcOrientationUsingArea = true;
    const auto areaRes = areaEngine->addIrrigationArea(proj, area, true);
    REQUIRE(areaRes.ok());

    auto checkArc = [&](EntityId id, double expStart, double expInc, double expFlow) {
        const auto& o = std::get<OutletEntity>(*proj.findEntity(id));
        REQUIRE(o.wettedRadius.has_value());
        CHECK_NEAR(o.wettedRadius->startAngleDeg, expStart, 1e-4);
        CHECK_NEAR(o.wettedRadius->includedAngleDeg, expInc, 1e-4);
        CHECK_NEAR(o.arcDeg, expInc, 1e-4);
        CHECK_NEAR(o.flowLh, expFlow, 1e-4);
    };

    checkArc(cBL, 0.0, 90.0, 400.0);
    checkArc(cBR, 90.0, 90.0, 400.0);
    checkArc(cTR, 180.0, 90.0, 200.0);   // 800 * 90 / 360 = 200
    checkArc(cTL, 270.0, 90.0, 400.0);
    checkArc(eBot, 0.0, 180.0, 300.0);  // 600 * 180 / 360 = 300
    checkArc(eLeft, 270.0, 180.0, 400.0);
    checkArc(mid, 0.0, 360.0, 400.0);

    // Fixed & DemandPoint remain untouched.
    checkArc(fixedOut, 0.0, 360.0, 400.0);
    checkArc(demOut, 0.0, 360.0, 500.0);

    // Automatic alignment on newly placed outlet via INetworkLayoutEngine::placeOutlet.
    OutletEntity newTopEdge;
    newTopEdge.position = {1.75, 3.5};
    newTopEdge.catalogOutletId = "MAT";
    newTopEdge.flowLh = 1000.0;
    newTopEdge.radiusM = 3.5;
    newTopEdge.arcDeg = 360.0;
    PlacementOptions opts;
    opts.snapBehavior = DefaultSnapBehavior::Place;
    opts.autoCreateWettedRadius = true;

    const auto placed = layoutEngine->placeOutlet(proj, newTopEdge, opts);
    REQUIRE(placed.ok());
    checkArc(placed.value->placedId, 180.0, 180.0, 500.0);
}

TEST_CASE("Water requirements 28 min run time, volume mode, nested subtraction, max intensity, and DEC-10 contrib area") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();

    // Outer 10x10 (100 m^2) with nested inner 5x4 (20 m^2) and grandchild 2x2 (4 m^2).
    // Net area of outer = 100 - 20 = 80 m^2 (grandchild must NOT be double-subtracted!).
    IrrigationAreaEntity outer;
    outer.name = "Outer";
    outer.vertices = makeRect(0, 0, 10, 10);
    outer.requirementMode = WaterRequirementMode::Depth;
    outer.requiredWaterValue = 0.007;  // 7 mm
    outer.maxIntensityMmh = 14.0;      // Will be exceeded by 15 mm/h!
    const auto outerRes = areaEngine->addIrrigationArea(proj, outer, false);
    REQUIRE(outerRes.ok());

    IrrigationAreaEntity inner;
    inner.name = "Inner";
    inner.vertices = makeRect(2, 2, 7, 6);
    inner.requirementMode = WaterRequirementMode::Volume;
    inner.requiredWaterValue = 0.7;  // 0.7 m^3 over net 16 m^2
    const auto innerRes = areaEngine->addIrrigationArea(proj, inner, false);
    REQUIRE(innerRes.ok());

    IrrigationAreaEntity grand;
    grand.name = "Grandchild";
    grand.vertices = makeRect(3, 3, 5, 5);
    const auto grandRes = areaEngine->addIrrigationArea(proj, grand, false);
    REQUIRE(grandRes.ok());

    CHECK_NEAR(areaEngine->computeNetAreaM2(proj, *outerRes.value), 80.0, 1e-6);
    CHECK_NEAR(areaEngine->computeNetAreaM2(proj, *innerRes.value), 16.0, 1e-6);
    CHECK_NEAR(areaEngine->computeNetAreaM2(proj, *grandRes.value), 4.0, 1e-6);

    // Separate clean 10x10 square for exact 28 min check & DEC-10 two-zone split.
    IrrigationAreaEntity lawn;
    lawn.name = "Lawn100";
    lawn.vertices = makeRect(20, 0, 30, 10);  // 100 m^2
    lawn.requirementMode = WaterRequirementMode::Depth;
    lawn.requiredWaterValue = 0.007;          // 7 mm -> 0.7 m^3 = 700 L
    lawn.maxIntensityMmh = 12.0;              // 15 mm/h > 12 mm/h -> exceeds!
    const auto lawnRes = areaEngine->addIrrigationArea(proj, lawn, false);
    REQUIRE(lawnRes.ok());

    // Two zones inside Lawn100: Zone 1 (500 L/h), Zone 2 (1000 L/h) -> Total 1500 L/h.
    // Precip = 15 mm/h, Run time = 700 / 1500 * 60 = 28.0 min exact!
    // DEC-10 Contrib. Area: Zone 1 = 100 * 500/1500 = 33.3333 m^2, Zone 2 = 66.6667 m^2.
    ControlValveEntity cv1; cv1.zoneName = "Z1"; cv1.position = {19, 2};
    ControlValveEntity cv2; cv2.zoneName = "Z2"; cv2.position = {19, 8};
    const EntityId cv1Id = proj.addEntity(cv1);
    const EntityId cv2Id = proj.addEntity(cv2);

    OutletEntity o1; o1.position = {22, 2}; o1.flowLh = 500.0;
    OutletEntity o2; o2.position = {22, 8}; o2.flowLh = 1000.0;
    const EntityId o1Id = proj.addEntity(o1);
    const EntityId o2Id = proj.addEntity(o2);

    PipeEntity p1; p1.startNodeId = cv1Id; p1.endNodeId = o1Id;
    PipeEntity p2; p2.startNodeId = cv2Id; p2.endNodeId = o2Id;
    proj.addEntity(p1);
    proj.addEntity(p2);

    // Also place an outlet inside outer's grandchild — must NOT count toward outer's flow!
    OutletEntity oGrand; oGrand.position = {4, 4}; oGrand.flowLh = 9999.0;
    proj.addEntity(oGrand);

    const auto outerSum = areaEngine->computeAreaWaterSummary(proj, *outerRes.value);
    REQUIRE(outerSum.ok());
    CHECK_EQ(outerSum.value->enclosedOutletCount, 0);
    CHECK_NEAR(outerSum.value->totalFlowLh, 0.0, 1e-6);

    const auto lawnSum = areaEngine->computeAreaWaterSummary(proj, *lawnRes.value);
    REQUIRE(lawnSum.ok());
    CHECK_NEAR(lawnSum.value->netAreaM2, 100.0, 1e-6);
    CHECK_EQ(lawnSum.value->enclosedOutletCount, 2);
    CHECK_NEAR(lawnSum.value->totalFlowLh, 1500.0, 1e-6);
    CHECK_NEAR(lawnSum.value->precipitationRateMmh, 15.0, 1e-6);
    CHECK(lawnSum.value->exceedsMaxIntensity);
    CHECK_NEAR(lawnSum.value->requiredDepthM, 0.007, 1e-9);
    CHECK_NEAR(lawnSum.value->requiredVolumeM3, 0.7, 1e-9);
    CHECK_NEAR(lawnSum.value->recommendedRunTimeMinutes, 28.0, 1e-6);
    CHECK_EQ(lawnSum.value->recommendedRunTime.hours, 0);
    CHECK_EQ(lawnSum.value->recommendedRunTime.minutes, 28);

    REQUIRE(lawnSum.value->zoneAllocations.size() == 2);
    const auto& alloc1 = lawnSum.value->zoneAllocations[0];
    const auto& alloc2 = lawnSum.value->zoneAllocations[1];
    CHECK_NEAR(alloc1.contributingAreaM2, 100.0 * 500.0 / 1500.0, 1e-5);
    CHECK_NEAR(alloc2.contributingAreaM2, 100.0 * 1000.0 / 1500.0, 1e-5);
    CHECK_NEAR(alloc1.appliedVolumeM3, 0.7 * 500.0 / 1500.0, 1e-6);
    CHECK_NEAR(alloc2.appliedVolumeM3, 0.7 * 1000.0 / 1500.0, 1e-6);

    const auto applySt = areaEngine->applyRecommendedRunTimes(proj);
    CHECK(applySt.ok());
    const auto& cv1After = std::get<ControlValveEntity>(*proj.findEntity(cv1Id));
    const auto& cv2After = std::get<ControlValveEntity>(*proj.findEntity(cv2Id));
    CHECK_EQ(cv1After.runTime.minutes, 28);
    CHECK_EQ(cv2After.runTime.minutes, 28);

    // Volume mode check on Inner area.
    const auto innerSum = areaEngine->computeAreaWaterSummary(proj, *innerRes.value);
    REQUIRE(innerSum.ok());
    CHECK_NEAR(innerSum.value->requiredVolumeM3, 0.7, 1e-9);
    CHECK_NEAR(innerSum.value->requiredDepthM, 0.7 / 16.0, 1e-9);
}

TEST_CASE("Irrigation area validation limits, partial overlap, nesting depth, and zone boundary crossing") {
    auto areaEngine = createIrrigationAreaEngine();

    // < 3 vertices rejected.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity a;
        a.vertices = {{0, 0}, {5, 0}};
        const auto r = areaEngine->addIrrigationArea(proj, a, false);
        CHECK(!r.ok());
        CHECK_EQ(r.error, ErrorCode::InvalidArgument);
    }

    // 92 vertices rejected with LimitExceeded.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity a;
        for (int i = 0; i < 92; ++i) {
            const double ang = 2.0 * std::numbers::pi * static_cast<double>(i) / 92.0;
            a.vertices.push_back({10.0 * std::cos(ang), 10.0 * std::sin(ang)});
        }
        const auto r = areaEngine->addIrrigationArea(proj, a, false);
        CHECK(!r.ok());
        CHECK_EQ(r.error, ErrorCode::LimitExceeded);
    }

    // Self-intersecting bowtie rejected.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity a;
        a.vertices = {{0, 0}, {10, 10}, {10, 0}, {0, 10}};
        const auto r = areaEngine->addIrrigationArea(proj, a, false);
        CHECK(!r.ok());
        CHECK_EQ(r.error, ErrorCode::ValidationFailed);
    }

    // 50 areas allowed, 51st rejected.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        for (int i = 0; i < 50; ++i) {
            IrrigationAreaEntity a;
            const double x0 = static_cast<double>(i) * 5.0;
            a.vertices = makeRect(x0, 0.0, x0 + 2.0, 2.0);
            REQUIRE(areaEngine->addIrrigationArea(proj, a, false).ok());
        }
        IrrigationAreaEntity extra;
        extra.vertices = makeRect(500.0, 0.0, 502.0, 2.0);
        const auto r = areaEngine->addIrrigationArea(proj, extra, false);
        CHECK(!r.ok());
        CHECK_EQ(r.error, ErrorCode::LimitExceeded);
    }

    // Partial overlap flagged.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity a; a.name = "A"; a.vertices = makeRect(0, 0, 10, 10);
        IrrigationAreaEntity b; b.name = "B"; b.vertices = makeRect(5, 5, 15, 15);
        REQUIRE(areaEngine->addIrrigationArea(proj, a, false).ok());
        REQUIRE(areaEngine->addIrrigationArea(proj, b, false).ok());
        const auto report = areaEngine->validateIrrigationAreas(proj);
        CHECK(report.hasErrors());
    }

    // Nesting depth > 10 flagged.
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        for (int d = 0; d <= 11; ++d) {
            IrrigationAreaEntity a;
            const double pad = static_cast<double>(d);
            a.vertices = makeRect(pad, pad, 100.0 - pad, 100.0 - pad);
            REQUIRE(areaEngine->addIrrigationArea(proj, a, false).ok());
        }
        const auto report = areaEngine->validateIrrigationAreas(proj);
        CHECK(report.hasErrors());
    }

    // > 20 enclosed inner areas inside one outer area flagged (REQ-LIM-001).
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity outer;
        outer.name = "BigOuter";
        outer.vertices = makeRect(0.0, 0.0, 100.0, 100.0);
        REQUIRE(areaEngine->addIrrigationArea(proj, outer, false).ok());
        for (int i = 0; i < 21; ++i) {
            IrrigationAreaEntity inner;
            const double x0 = 2.0 + static_cast<double>(i) * 4.0;
            inner.vertices = makeRect(x0, 10.0, x0 + 2.0, 12.0);
            REQUIRE(areaEngine->addIrrigationArea(proj, inner, false).ok());
        }
        const auto report = areaEngine->validateIrrigationAreas(proj);
        CHECK(report.hasErrors());
    }

    // Zone spanning across area boundary flagged (REQ-VAL-007).
    {
        auto proj = Project::createNew(UnitPreset::Metric);
        IrrigationAreaEntity a; a.name = "ZoneArea"; a.vertices = makeRect(0, 0, 10, 10);
        REQUIRE(areaEngine->addIrrigationArea(proj, a, false).ok());

        ControlValveEntity cv; cv.zoneName = "CrossZone"; cv.position = {0, -2};
        const EntityId cvId = proj.addEntity(cv);
        OutletEntity oIn; oIn.position = {5, 5}; oIn.flowLh = 300.0;
        OutletEntity oOut; oOut.position = {15, 5}; oOut.flowLh = 300.0;
        const EntityId oInId = proj.addEntity(oIn);
        const EntityId oOutId = proj.addEntity(oOut);

        PipeEntity p1; p1.startNodeId = cvId; p1.endNodeId = oInId;
        PipeEntity p2; p2.startNodeId = oInId; p2.endNodeId = oOutId;
        proj.addEntity(p1);
        proj.addEntity(p2);

        const auto report = areaEngine->validateIrrigationAreas(proj);
        CHECK(report.hasErrors());
        bool sawSpanError = false;
        for (const auto& d : report.diagnostics) {
            if (d.ruleId == "REQ-VAL-007" && d.entityId == cvId) {
                sawSpanError = true;
            }
        }
        CHECK(sawSpanError);
    }
}

TEST_CASE("Show Flow lasso summary") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();

    OutletEntity o1; o1.position = {2, 2}; o1.flowLh = 900.0;
    OutletEntity o2; o2.position = {8, 8}; o2.flowLh = 900.0;
    OutletEntity oOut; oOut.position = {15, 5}; oOut.flowLh = 1200.0;
    proj.addEntity(o1);
    proj.addEntity(o2);
    proj.addEntity(oOut);

    const auto lasso = makeRect(0, 0, 10, 10);  // 100 m^2
    const auto summary = areaEngine->computeShowFlowLasso(proj, lasso);
    CHECK_NEAR(summary.planAreaM2, 100.0, 1e-6);
    CHECK_EQ(summary.outletCount, 2);
    CHECK_NEAR(summary.totalNominalFlowLh, 1800.0, 1e-6);
    CHECK_NEAR(summary.totalNominalFlowLs, 0.5, 1e-9);
    CHECK_NEAR(summary.meanPrecipitationRateMmh, 18.0, 1e-6);
}

TEST_CASE("FH-P1-08 4000-contour (12000-point) TIN build, cache reuse, and spatial sample benchmark") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();

    // Build 4,000 non-overlapping 3-vertex contours (12,000 total vertices) on plane z = 0.05*x + 0.02*y.
    constexpr int kRows = 50;
    constexpr int kCols = 80;  // 50 * 80 = 4,000 contours
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            const double x0 = static_cast<double>(c) * 10.0;
            const double y0 = static_cast<double>(r) * 10.0;
            ContourEntity ce;
            ce.vertices = {
                {x0, y0},
                {x0 + 4.0, y0 + 0.5},
                {x0 + 8.0, y0},
            };
            ce.heightM = 0.05 * (x0 + 4.0) + 0.02 * y0;
            proj.addEntity(std::move(ce));
        }
    }

    const auto tStart = std::chrono::steady_clock::now();
    const auto firstSample = terrain->sampleElevation(proj, {405.0, 245.0});
    const auto tBuild = std::chrono::steady_clock::now();

    REQUIRE(firstSample.elevationM.has_value());
    CHECK(!firstSample.outsideSupportedDomain);
    const double expectedZ = 0.05 * 405.0 + 0.02 * 245.0;
    CHECK_NEAR(*firstSample.elevationM, expectedZ, 0.5);

    // Out-of-domain point MUST return nullopt + warning.
    const auto oob = terrain->sampleElevation(proj, {-50.0, -50.0});
    CHECK(!oob.elevationM.has_value());
    CHECK(oob.outsideSupportedDomain);

    // 1,000 repeated samples must reuse the cached TIN.
    for (int i = 0; i < 1000; ++i) {
        const double px = 50.0 + static_cast<double>(i % 500) * 1.1;
        const double py = 50.0 + static_cast<double>((i * 7) % 350) * 1.1;
        const auto s = terrain->sampleElevation(proj, {px, py});
        REQUIRE(s.elevationM.has_value());
    }
    const auto tEnd = std::chrono::steady_clock::now();

    const auto buildMs = std::chrono::duration_cast<std::chrono::milliseconds>(tBuild - tStart).count();
    const auto totalMs = std::chrono::duration_cast<std::chrono::milliseconds>(tEnd - tStart).count();
    // Must be dramatically faster than the original 20.1 s baseline (guard generous for Debug builds).
    CHECK(buildMs < 15000);
    CHECK(totalMs < 15000);
}

TEST_CASE("M13 Show Flow lasso includes TapeEntity Nominal SDR flow") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();

    TapeCatalogItem tCat;
    tCat.base.id = "tape_sdr_test";
    tCat.base.description = "SDR Tape";
    tCat.base.supplierCode = "TEST";
    tCat.nominalSdrLphPer100m = 425.0;
    tCat.emitterConstantK = 0.469;
    tCat.emitterIndexN = 0.56;
    tCat.emitterSpacingM = 0.4;
    proj.catalog.tapes.push_back(tCat);

    TapeEntity tape;
    tape.catalogTapeId = "tape_sdr_test";
    tape.vertices = {{2.0, 2.0}, {2.0, 52.0}};  // 50 m inside 100x100 lasso
    proj.addEntity(tape);

    const auto summary = areaEngine->computeShowFlowLasso(proj, makeRect(0.0, 0.0, 100.0, 100.0));
    CHECK_EQ(summary.outletCount, 1);
    // 50 m / 100 m * 425 L/h = 212.5 L/h
    CHECK_NEAR(summary.totalNominalFlowLh, 212.5, 1e-6);
}

TEST_CASE("Show Flow lasso clips partial tape segments and skips >2-crossing tapes (§7.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();

    TapeCatalogItem tCat;
    tCat.base.id = "tape_clip";
    tCat.base.description = "Clip Tape";
    tCat.base.supplierCode = "TEST";
    tCat.nominalSdrLphPer100m = 100.0;  // 1 L/h per meter for simple exact verification
    proj.catalog.tapes.push_back(tCat);

    // Single segment from x=-20 to x=80 crossing a [0, 50]x[0, 50] box: exact inside length = 50 m.
    TapeEntity partial;
    partial.catalogTapeId = "tape_clip";
    partial.vertices = {{-20.0, 25.0}, {80.0, 25.0}};
    proj.addEntity(partial);

    const auto s1 = areaEngine->computeShowFlowLasso(proj, makeRect(0.0, 0.0, 50.0, 50.0));
    CHECK_EQ(s1.tapeCount, 1);
    CHECK_EQ(s1.skippedMultiCrossingTapeCount, 0);
    CHECK_NEAR(s1.totalNominalFlowLh, 50.0, 1e-6);

    // Multi-crossing zig-zag tape crossing lasso boundary 4 times (> 2) must be skipped with warning.
    TapeEntity zigzag;
    zigzag.catalogTapeId = "tape_clip";
    zigzag.vertices = {{-10.0, 10.0}, {60.0, 15.0}, {-10.0, 20.0}, {60.0, 25.0}};
    proj.addEntity(zigzag);

    const auto s2 = areaEngine->computeShowFlowLasso(proj, makeRect(0.0, 0.0, 50.0, 50.0));
    CHECK_EQ(s2.tapeCount, 1);
    CHECK_EQ(s2.skippedMultiCrossingTapeCount, 1);
    CHECK_NEAR(s2.totalNominalFlowLh, 50.0, 1e-6);
    CHECK(!s2.diagnostics.empty());
    CHECK(s2.diagnostics.front().ruleId == "SHOWFLOW-TAPE-CROSSINGS");
}

TEST_CASE("Fixed-arc outlet rotates inward while preserving arcDeg and flowLh (§8.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();

    OutletCatalogItem oCat;
    oCat.base.id = "OUT_FIX90";
    oCat.base.description = "Fixed 90";
    oCat.arcType = OutletArcType::Fixed;
    oCat.defaultArcDeg = 90.0;
    proj.catalog.outlets.push_back(oCat);

    IrrigationAreaEntity area;
    area.name = "CornerTest";
    area.vertices = makeRect(0.0, 0.0, 20.0, 20.0);
    const auto areaRes = areaEngine->addIrrigationArea(proj, area, false);
    REQUIRE(areaRes.ok());

    OutletEntity out;
    out.position = {0.0, 0.0};  // SW corner: inward bisector is 45 deg -> fixed 90 starts at 0 deg
    out.catalogOutletId = "OUT_FIX90";
    out.arcDeg = 90.0;
    out.flowLh = 200.0;
    out.radiusM = 5.0;
    out.orientationDeg = 180.0;  // initially facing wrong way
    WettedRadiusArc wr;
    wr.radiusM = 5.0;
    wr.startAngleDeg = 180.0;
    wr.includedAngleDeg = 90.0;
    out.wettedRadius = wr;
    const EntityId outId = proj.addEntity(out);

    CHECK(areaEngine->alignSingleOutletToEnclosingArea(proj, outId));
    const auto* after = std::get_if<OutletEntity>(proj.findEntity(outId));
    REQUIRE(after != nullptr);
    CHECK_NEAR(after->arcDeg, 90.0, 1e-6);
    CHECK_NEAR(after->flowLh, 200.0, 1e-6);
    CHECK_NEAR(after->orientationDeg, 0.0, 1.0);
}
