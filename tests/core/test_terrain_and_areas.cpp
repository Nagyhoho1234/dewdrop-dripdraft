#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <utility>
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
    {
        // Explicit 180 deg fixed arc matching the FIX catalog item (WP2: no reliance on
        // the entity's default 360 deg arc).
        auto& fo = std::get<OutletEntity>(*proj.findEntityMutable(fixedOut));
        fo.arcDeg = 180.0;
        fo.wettedRadius->includedAngleDeg = 180.0;
    }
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

    // Fixed 180 deg head at the SW corner: inside sector [0, 90], bisector 45 deg ->
    // start = 45 - 180/2 = -45 = 315 deg; arc and flow unchanged (§8.3).
    checkArc(fixedOut, 315.0, 180.0, 400.0);
    // DemandPoint remains untouched.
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

// ---------------------------------------------------------------------------
// WP2-1: TIN must not silently drop input vertices (robust predicates).
// Each case uses a non-planar terrain where every probed vertex carries its own
// z (alternating 0 / 1), so a vertex that is missing from the triangulation is
// visible from 1 mm away: the sample would interpolate its neighbours instead.
// ---------------------------------------------------------------------------

namespace {

struct ProbeVertex {
    Point2D position;
    Point2D probe;  // point a few um..1 mm from `position`, inside the hull
    double z = 0.0;
};

int countVerticesNotHonoured(const ITerrainEngine& terrain,
                             const Project& proj,
                             const std::vector<ProbeVertex>& probes,
                             double tol) {
    int missing = 0;
    for (const auto& pv : probes) {
        const auto s = terrain.sampleElevation(proj, pv.probe);
        if (!s.elevationM.has_value() || std::fabs(*s.elevationM - pv.z) > tol) {
            ++missing;
        }
    }
    return missing;
}

void addSpotHeightAt(Project& proj, double x, double y, double z) {
    SpotHeightEntity s;
    s.position = {x, y};
    s.heightM = z;
    proj.addEntity(std::move(s));
}

// 1000 m x 1000 m site: four corners + centre, plus a road survey of spot heights
// every 2 m along the y = 0 hull edge (499 collinear hull points).
std::vector<ProbeVertex> buildSquareWithRoadSurvey(Project& proj, double ox, double oy) {
    addSpotHeightAt(proj, ox + 0.0, oy + 0.0, 0.0);
    addSpotHeightAt(proj, ox + 1000.0, oy + 0.0, 0.0);
    addSpotHeightAt(proj, ox + 1000.0, oy + 1000.0, 0.0);
    addSpotHeightAt(proj, ox + 0.0, oy + 1000.0, 0.0);
    addSpotHeightAt(proj, ox + 500.0, oy + 500.0, 0.0);
    std::vector<ProbeVertex> probes;
    for (int i = 1; i <= 499; ++i) {
        const double x = ox + 2.0 * static_cast<double>(i);
        const double z = (i % 2 == 0) ? 0.0 : 1.0;
        addSpotHeightAt(proj, x, oy, z);
        probes.push_back(ProbeVertex{{x, oy}, {x, oy + 1e-3}, z});
    }
    return probes;
}

// L x L site with a ring of `n` spot heights (radius r) around an off-grid centre.
std::vector<ProbeVertex> buildSiteWithRing(Project& proj, double ox, double oy,
                                           double siteL, double r, int n) {
    addSpotHeightAt(proj, ox + 0.0, oy + 0.0, 0.0);
    addSpotHeightAt(proj, ox + siteL, oy + 0.0, 0.0);
    addSpotHeightAt(proj, ox + siteL, oy + siteL, 0.0);
    addSpotHeightAt(proj, ox + 0.0, oy + siteL, 0.0);
    const double cx = ox + siteL / 2.0 + 0.123;
    const double cy = oy + siteL / 2.0 + 0.456;
    std::vector<ProbeVertex> probes;
    for (int k = 0; k < n; ++k) {
        const double ang = 2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(n);
        const double c = std::cos(ang);
        const double s = std::sin(ang);
        const double z = (k % 2 == 0) ? 0.0 : 1.0;
        addSpotHeightAt(proj, cx + r * c, cy + r * s, z);
        // Probe 10 um radially inward: the ring's ear triangles are only
        // s^2 / (8 r) = 0.475 mm deep, so the probe stays in a triangle incident to vertex k.
        probes.push_back(ProbeVertex{{cx + r * c, cy + r * s},
                                     {cx + (r - 1e-5) * c, cy + (r - 1e-5) * s}, z});
    }
    return probes;
}

}  // namespace

TEST_CASE("WP2 TIN keeps every spot height of a 2 m road survey on a 1 km site (local and georeferenced)") {
    auto terrain = createTerrainEngine();
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        auto proj = Project::createNew(UnitPreset::Metric);
        const auto probes = buildSquareWithRoadSurvey(proj, origin.x, origin.y);
        // Weight of the far apex 1 mm inside a 2 m base triangle is < 1e-5; 0.01 is generous.
        CHECK_EQ(countVerticesNotHonoured(*terrain, proj, probes, 0.01), 0);
    }
}

TEST_CASE("WP2 TIN keeps every vertex of a 720-vertex r=50 m ring on a 3 km site (local and georeferenced)") {
    auto terrain = createTerrainEngine();
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        auto proj = Project::createNew(UnitPreset::Metric);
        const auto probes = buildSiteWithRing(proj, origin.x, origin.y, 3000.0, 50.0, 720);
        // Barycentric weight of vertex k at the probe >= 1 - 0.01 / 0.475 ~ 0.98.
        CHECK_EQ(countVerticesNotHonoured(*terrain, proj, probes, 0.05), 0);
    }
}

TEST_CASE("WP2 contour crossing on an existing spot height averages all coincident elevations") {
    // METHODS §5.2 rule 2: coincident / crossing elevations -> arithmetic mean.
    // Spot (5,5) z=100, contour y=5 z=10 and contour x=5 z=20 all meet at (5,5):
    // expected (100 + 10 + 20) / 3.
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();
    addSpotHeightAt(proj, 5.0, 5.0, 100.0);
    ContourEntity h;
    h.vertices = {{0.0, 5.0}, {10.0, 5.0}};
    h.heightM = 10.0;
    REQUIRE(terrain->addContour(proj, h).ok());
    ContourEntity v;
    v.vertices = {{5.0, 0.0}, {5.0, 10.0}};
    v.heightM = 20.0;
    REQUIRE(terrain->addContour(proj, v).ok());

    const auto s = terrain->sampleElevation(proj, {5.0, 5.0});
    REQUIRE(s.elevationM.has_value());
    CHECK(s.exactFeatureMatch);
    CHECK_NEAR(*s.elevationM, 130.0 / 3.0, 1e-9);
}

TEST_CASE("WP2 Fixed part-circle head well inside an area keeps its orientation (§8.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();
    proj.catalog.outlets.push_back(makeOutletCatalog("FIX90", OutletArcType::Fixed, 90.0));

    IrrigationAreaEntity area;
    area.vertices = makeRect(0.0, 0.0, 20.0, 20.0);
    REQUIRE(areaEngine->addIrrigationArea(proj, area, false).ok());

    // Head at the centre: 0.5 R = 2.5 m circle never reaches the boundary -> unchanged.
    OutletEntity out;
    out.position = {10.0, 10.0};
    out.catalogOutletId = "FIX90";
    out.arcDeg = 90.0;
    out.flowLh = 200.0;
    out.radiusM = 5.0;
    out.orientationDeg = 0.0;
    WettedRadiusArc wr;
    wr.radiusM = 5.0;
    wr.startAngleDeg = 0.0;  // facing 45 deg (NE)
    wr.includedAngleDeg = 90.0;
    out.wettedRadius = wr;
    const EntityId outId = proj.addEntity(out);

    areaEngine->alignSingleOutletToEnclosingArea(proj, outId);
    const auto& after = std::get<OutletEntity>(*proj.findEntity(outId));
    REQUIRE(after.wettedRadius.has_value());
    CHECK_NEAR(after.wettedRadius->startAngleDeg, 0.0, 1e-9);
    CHECK_NEAR(after.wettedRadius->includedAngleDeg, 90.0, 1e-9);
    CHECK_NEAR(after.orientationDeg, 0.0, 1e-9);
    CHECK_NEAR(after.arcDeg, 90.0, 1e-9);
    CHECK_NEAR(after.flowLh, 200.0, 1e-9);
}

TEST_CASE("WP2 Fixed head uses the catalog fixed arc, not the entity's default 360 (§8.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();
    proj.catalog.outlets.push_back(makeOutletCatalog("FIX90", OutletArcType::Fixed, 90.0));

    IrrigationAreaEntity area;
    area.vertices = makeRect(0.0, 0.0, 20.0, 20.0);
    REQUIRE(areaEngine->addIrrigationArea(proj, area, false).ok());

    OutletEntity out;  // arcDeg left at the entity default (360)
    out.position = {0.0, 0.0};
    out.catalogOutletId = "FIX90";
    out.flowLh = 200.0;
    out.radiusM = 5.0;
    out.orientationDeg = 180.0;
    WettedRadiusArc wr;
    wr.radiusM = 5.0;
    wr.startAngleDeg = 180.0;
    wr.includedAngleDeg = 90.0;
    out.wettedRadius = wr;
    const EntityId outId = proj.addEntity(out);

    // SW corner: inside sector is [0, 90] deg, bisector 45 -> fixed 90 deg arc starts at 0.
    CHECK(areaEngine->alignSingleOutletToEnclosingArea(proj, outId));
    const auto& after = std::get<OutletEntity>(*proj.findEntity(outId));
    REQUIRE(after.wettedRadius.has_value());
    CHECK_NEAR(after.wettedRadius->startAngleDeg, 0.0, 1e-6);
    CHECK_NEAR(after.orientationDeg, 0.0, 1e-6);
    CHECK_NEAR(after.flowLh, 200.0, 1e-9);
}

TEST_CASE("WP2 recommended run time above 23:59 is capped with a warning") {
    // 10 x 10 m area, 100 mm depth -> 10 m^3 = 10000 L at 300 L/h -> 2000 min (33 h 20 min).
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();
    IrrigationAreaEntity area;
    area.name = "Slow";
    area.vertices = makeRect(0.0, 0.0, 10.0, 10.0);
    area.requirementMode = WaterRequirementMode::Depth;
    area.requiredWaterValue = 0.1;
    const auto areaRes = areaEngine->addIrrigationArea(proj, area, false);
    REQUIRE(areaRes.ok());

    ControlValveEntity cv;
    cv.zoneName = "Z";
    cv.position = {-1.0, 5.0};
    const EntityId cvId = proj.addEntity(cv);
    OutletEntity o;
    o.position = {5.0, 5.0};
    o.flowLh = 300.0;
    const EntityId oId = proj.addEntity(o);
    PipeEntity p;
    p.startNodeId = cvId;
    p.endNodeId = oId;
    proj.addEntity(p);

    const auto sum = areaEngine->computeAreaWaterSummary(proj, *areaRes.value);
    REQUIRE(sum.ok());
    CHECK_NEAR(sum.value->recommendedRunTimeMinutes, 2000.0, 1e-6);
    CHECK_EQ(sum.value->recommendedRunTime.hours, 23);
    CHECK_EQ(sum.value->recommendedRunTime.minutes, 59);
    bool sawCapWarning = false;
    for (const auto& d : sum.value->diagnostics) {
        if (d.severity == DiagnosticSeverity::Warning && d.ruleId == "RUNTIME-CAP") {
            sawCapWarning = true;
        }
    }
    CHECK(sawCapWarning);

    CHECK(areaEngine->applyRecommendedRunTimes(proj).ok());
    const auto& cvAfter = std::get<ControlValveEntity>(*proj.findEntity(cvId));
    CHECK_EQ(cvAfter.runTime.hours, 23);
    CHECK_EQ(cvAfter.runTime.minutes, 59);
}

TEST_CASE("WP2 Show Flow counts tape crossings at tape vertices and ignores corner touches (§7.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();
    TapeCatalogItem tCat;
    tCat.base.id = "tape1";
    tCat.base.description = "Tape";
    tCat.base.supplierCode = "TEST";
    tCat.nominalSdrLphPer100m = 100.0;  // 1 L/h per metre
    proj.catalog.tapes.push_back(tCat);
    const auto lasso = makeRect(0.0, 0.0, 50.0, 50.0);

    // Zig-zag whose vertices sit exactly on the left edge: out->in at (0,15),
    // in->out at (0,25), out->in at (0,35) = 3 crossings -> must be excluded.
    {
        auto p2 = proj;
        TapeEntity zz;
        zz.catalogTapeId = "tape1";
        zz.vertices = {{-5.0, 10.0}, {0.0, 15.0}, {5.0, 20.0}, {0.0, 25.0},
                       {-5.0, 30.0}, {0.0, 35.0}, {5.0, 40.0}};
        p2.addEntity(zz);
        const auto s = areaEngine->computeShowFlowLasso(p2, lasso);
        CHECK_EQ(s.skippedMultiCrossingTapeCount, 1);
        CHECK_EQ(s.tapeCount, 0);
        CHECK_NEAR(s.totalNominalFlowLh, 0.0, 1e-9);
    }

    // Tape that only touches the SW corner (0,0) from outside, then really enters through
    // the bottom edge and leaves through the right edge: 2 crossings -> included.
    // Inside length = |(50/3,0)-(25,25)| + |(25,25)-(50,25)| = sqrt(8125)/3 + 25.
    {
        auto p2 = proj;
        TapeEntity t;
        t.catalogTapeId = "tape1";
        t.vertices = {{-5.0, 5.0}, {5.0, -5.0}, {25.0, 25.0}, {60.0, 25.0}};
        p2.addEntity(t);
        const auto s = areaEngine->computeShowFlowLasso(p2, lasso);
        CHECK_EQ(s.skippedMultiCrossingTapeCount, 0);
        CHECK_EQ(s.tapeCount, 1);
        CHECK_NEAR(s.totalNominalFlowLh, std::sqrt(8125.0) / 3.0 + 25.0, 1e-6);
    }
}

// ---------------------------------------------------------------------------
// WP2-1: structural checks on the triangulation itself.
// ---------------------------------------------------------------------------

namespace {

struct TinCheckResult {
    int verticesMissing = 0;          // input vertices not used by any triangle
    int nonCcwTriangles = 0;
    int nonDelaunayEdges = 0;         // unconstrained interior edges failing the in-circle test
    int constraintEdgesMissing = 0;   // constraint segments that are not triangle edges
    double areaSum = 0.0;
    double hullArea = 0.0;
};

double cross3(const Point3D& o, const Point3D& a, const Point3D& b) {
    // Relative to o to keep georeferenced inputs well conditioned.
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

double convexHullArea(std::vector<Point3D> pts) {
    std::sort(pts.begin(), pts.end(), [](const Point3D& a, const Point3D& b) {
        return a.x < b.x || (a.x == b.x && a.y < b.y);
    });
    std::vector<Point3D> hull;
    for (int pass = 0; pass < 2; ++pass) {
        const std::size_t start = hull.size();
        for (const auto& p : pts) {
            while (hull.size() >= start + 2 &&
                   cross3(hull[hull.size() - 2], hull.back(), p) <= 0.0) {
                hull.pop_back();
            }
            hull.push_back(p);
        }
        hull.pop_back();
        std::reverse(pts.begin(), pts.end());
    }
    double a2 = 0.0;
    const Point3D& o = hull.front();
    for (std::size_t i = 1; i + 1 < hull.size(); ++i) {
        a2 += cross3(o, hull[i], hull[i + 1]);
    }
    return 0.5 * a2;
}

TinCheckResult checkTriangulation(const TerrainTriangulationSnapshot& snap) {
    TinCheckResult r;
    const auto& V = snap.vertices;
    std::vector<int> used(V.size(), 0);
    std::set<std::pair<int, int>> constraints;
    for (const auto& [a, b] : snap.constraintEdges) {
        constraints.insert({std::min(a, b), std::max(a, b)});
    }
    std::map<std::pair<int, int>, std::pair<int, int>> directed;  // (u,v) -> (tri, opposite)
    for (std::size_t t = 0; t < snap.triangles.size(); ++t) {
        const auto& tri = snap.triangles[t];
        for (int k = 0; k < 3; ++k) {
            used[static_cast<std::size_t>(tri[static_cast<std::size_t>(k)])] = 1;
        }
        const auto& a = V[static_cast<std::size_t>(tri[0])];
        const auto& b = V[static_cast<std::size_t>(tri[1])];
        const auto& c = V[static_cast<std::size_t>(tri[2])];
        const double area2 = cross3(a, b, c);
        if (!(area2 > 0.0)) {
            ++r.nonCcwTriangles;
        }
        r.areaSum += 0.5 * area2;
        for (int k = 0; k < 3; ++k) {
            const int u = tri[static_cast<std::size_t>(k)];
            const int v = tri[static_cast<std::size_t>((k + 1) % 3)];
            const int w = tri[static_cast<std::size_t>((k + 2) % 3)];
            directed[{u, v}] = {static_cast<int>(t), w};
        }
    }
    for (std::size_t i = 0; i < V.size(); ++i) {
        if (used[i] == 0) {
            ++r.verticesMissing;
        }
    }
    for (const auto& e : constraints) {
        if (!directed.contains({e.first, e.second}) && !directed.contains({e.second, e.first})) {
            ++r.constraintEdgesMissing;
        }
    }
    // Local Delaunay test of every unconstrained interior edge: the opposite vertex d of
    // the neighbouring triangle must not lie clearly inside the circumcircle of (u, v, w).
    // Evaluated relative to d with a relative tolerance so near-cocircular inputs pass.
    for (const auto& [uv, tw] : directed) {
        const auto [u, v] = uv;
        if (u > v) {
            continue;  // each undirected edge once
        }
        const auto other = directed.find({v, u});
        if (other == directed.end()) {
            continue;  // hull edge
        }
        if (constraints.contains({u, v})) {
            continue;
        }
        const auto& a = V[static_cast<std::size_t>(u)];
        const auto& b = V[static_cast<std::size_t>(v)];
        const auto& c = V[static_cast<std::size_t>(tw.second)];
        const auto& d = V[static_cast<std::size_t>(other->second.second)];
        const double adx = a.x - d.x, ady = a.y - d.y;
        const double bdx = b.x - d.x, bdy = b.y - d.y;
        const double cdx = c.x - d.x, cdy = c.y - d.y;
        const double al = adx * adx + ady * ady;
        const double bl = bdx * bdx + bdy * bdy;
        const double cl = cdx * cdx + cdy * cdy;
        const double det = al * (bdx * cdy - cdx * bdy) + bl * (cdx * ady - adx * cdy) +
                           cl * (adx * bdy - bdx * ady);
        const double perm = al * (std::fabs(bdx * cdy) + std::fabs(cdx * bdy)) +
                            bl * (std::fabs(cdx * ady) + std::fabs(adx * cdy)) +
                            cl * (std::fabs(adx * bdy) + std::fabs(bdx * ady));
        if (det > 1e-9 * perm) {
            ++r.nonDelaunayEdges;
        }
    }
    r.hullArea = convexHullArea(V);
    return r;
}

void requireCompleteDelaunay(const TerrainTriangulationSnapshot& snap, std::size_t expectedVertices) {
    CHECK_EQ(snap.vertices.size(), expectedVertices);
    CHECK(snap.uninsertedVertices.empty());
    CHECK(snap.unrecoveredConstraintEdges.empty());
    CHECK(snap.diagnostics.empty());
    const auto r = checkTriangulation(snap);
    CHECK_EQ(r.verticesMissing, 0);
    CHECK_EQ(r.nonCcwTriangles, 0);
    CHECK_EQ(r.nonDelaunayEdges, 0);
    CHECK_EQ(r.constraintEdgesMissing, 0);
    // Triangles tile the convex hull exactly once: no holes, no overlaps.
    CHECK_NEAR(r.areaSum, r.hullArea, 1e-9 * std::max(1.0, r.hullArea));
}

}  // namespace

TEST_CASE("WP2 TIN snapshot: road survey and ring inputs keep every vertex and are Delaunay") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        {
            auto proj = Project::createNew(UnitPreset::Metric);
            buildSquareWithRoadSurvey(proj, origin.x, origin.y);
            requireCompleteDelaunay(buildTerrainTriangulationSnapshot(proj), 5 + 499);
        }
        {
            auto proj = Project::createNew(UnitPreset::Metric);
            buildSiteWithRing(proj, origin.x, origin.y, 3000.0, 50.0, 720);
            requireCompleteDelaunay(buildTerrainTriangulationSnapshot(proj), 4 + 720);
        }
    }
}

TEST_CASE("WP2 TIN snapshot: closed ring contour (720 constrained segments) on a georeferenced 3 km site") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        auto proj = Project::createNew(UnitPreset::Metric);
        auto terrain = createTerrainEngine();
        const double L = 3000.0;
        addSpotHeightAt(proj, origin.x, origin.y, 0.0);
        addSpotHeightAt(proj, origin.x + L, origin.y, 0.0);
        addSpotHeightAt(proj, origin.x + L, origin.y + L, 0.0);
        addSpotHeightAt(proj, origin.x, origin.y + L, 0.0);
        ContourEntity ring;
        const double cx = origin.x + L / 2.0 + 0.123;
        const double cy = origin.y + L / 2.0 + 0.456;
        for (int k = 0; k <= 720; ++k) {
            const double ang = 2.0 * std::numbers::pi * static_cast<double>(k % 720) / 720.0;
            ring.vertices.push_back({cx + 50.0 * std::cos(ang), cy + 50.0 * std::sin(ang)});
        }
        ring.heightM = 12.0;
        REQUIRE(terrain->addContour(proj, ring).ok());

        const auto snap = buildTerrainTriangulationSnapshot(proj);
        CHECK_EQ(snap.constraintEdges.size(), std::size_t{720});
        requireCompleteDelaunay(snap, 4 + 720);

        // Inside the closed contour the terrain is flat at the contour height.
        const auto inside = terrain->sampleElevation(proj, {cx + 10.0, cy - 7.0});
        REQUIRE(inside.elevationM.has_value());
        CHECK_NEAR(*inside.elevationM, 12.0, 1e-9);
    }
}

TEST_CASE("WP2 TIN snapshot: random cloud with near-duplicates, collinear hull rows, tight arc and exact grid") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        auto proj = Project::createNew(UnitPreset::Metric);
        std::size_t count = 0;
        std::uint64_t rng = 0x243F6A8885A308D3ULL;
        auto uniform = [&rng]() {
            rng ^= rng << 13;
            rng ^= rng >> 7;
            rng ^= rng << 17;
            return static_cast<double>(rng >> 11) * (1.0 / 9007199254740992.0);
        };
        // 1500 random points on a 1 km site, each with a near-duplicate 3 um away
        // (above the 1 um merge tolerance, so both must be kept).
        for (int i = 0; i < 1500; ++i) {
            const double x = origin.x + 1000.0 * uniform();
            const double y = origin.y + 1000.0 * uniform();
            addSpotHeightAt(proj, x, y, 100.0 * uniform());
            addSpotHeightAt(proj, x + 3e-6, y, 100.0 * uniform());
            count += 2;
        }
        // Corners and a 1 m collinear row along the top and left hull edges.
        addSpotHeightAt(proj, origin.x - 1.0, origin.y - 1.0, 0.0);
        addSpotHeightAt(proj, origin.x + 1001.0, origin.y - 1.0, 0.0);
        addSpotHeightAt(proj, origin.x + 1001.0, origin.y + 1001.0, 0.0);
        addSpotHeightAt(proj, origin.x - 1.0, origin.y + 1001.0, 0.0);
        count += 4;
        for (int i = 0; i < 1001; ++i) {
            addSpotHeightAt(proj, origin.x + static_cast<double>(i), origin.y + 1001.0, 1.0);
            addSpotHeightAt(proj, origin.x - 1.0, origin.y + static_cast<double>(i), 1.0);
            count += 2;
        }
        // Tight bend: half circle r = 0.5 m with vertices every ~5 mm.
        const int nArc = 314;
        for (int k = 0; k <= nArc; ++k) {
            const double ang = std::numbers::pi * static_cast<double>(k) / nArc;
            addSpotHeightAt(proj, origin.x + 300.0 + 0.5 * std::cos(ang),
                            origin.y + 700.0 + 0.5 * std::sin(ang), 2.0);
            ++count;
        }
        // Exact 2 m grid patch (every quad cocircular).
        for (int gx = 0; gx < 20; ++gx) {
            for (int gy = 0; gy < 20; ++gy) {
                addSpotHeightAt(proj, origin.x + 600.0 + 2.0 * gx, origin.y + 200.0 + 2.0 * gy, 3.0);
                ++count;
            }
        }
        requireCompleteDelaunay(buildTerrainTriangulationSnapshot(proj), count);
    }
}

TEST_CASE("WP2 interpolateProjectNodeElevations reports no TIN diagnostics for a valid survey") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto terrain = createTerrainEngine();
    buildSquareWithRoadSurvey(proj, 650000.0, 5250000.0);
    HydraulicJunctionEntity j;
    j.position = {650000.0 + 2.0, 5250000.0 + 1e-3};
    const EntityId jId = proj.addEntity(j);
    const auto summary = terrain->interpolateProjectNodeElevations(proj);
    CHECK(summary.diagnostics.empty());
    const auto& jAfter = std::get<HydraulicJunctionEntity>(*proj.findEntity(jId));
    REQUIRE(jAfter.elevationM.has_value());
    // Spot at x=2 (i=1, odd) has z = 1; 1 mm inside the hull the value is ~1.
    CHECK_NEAR(*jAfter.elevationM, 1.0, 0.01);
}

// ---------------------------------------------------------------------------
// R7 (final review 2026-12-19): constraint recovery robustness, TIN diagnostics on
// every public path, Fixed-head arc consistency, fallback insertion coverage.
// ---------------------------------------------------------------------------

namespace {

void addContourAt(Project& proj, std::vector<Point2D> vertices, double z) {
    ContourEntity c;
    c.vertices = std::move(vertices);
    c.heightM = z;
    proj.addEntity(std::move(c));
}

bool hasConstraintEdgeBetween(const TerrainTriangulationSnapshot& snap, const Point2D& p, const Point2D& q) {
    const auto findVertex = [&](const Point2D& pt) {
        for (std::size_t i = 0; i < snap.vertices.size(); ++i) {
            if (snap.vertices[i].x == pt.x && snap.vertices[i].y == pt.y) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    const int a = findVertex(p);
    const int b = findVertex(q);
    if (a < 0 || b < 0) {
        return false;
    }
    for (const auto& [u, v] : snap.constraintEdges) {
        if ((u == a && v == b) || (u == b && v == a)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("R7 crossing contours in a sub-centimetre window are split at the crossing and both kept") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        const double ox = origin.x;
        const double oy = origin.y;
        auto proj = Project::createNew(UnitPreset::Metric);
        // 1 mm horizontal contour (z = 1) crossed by a 0.503 mm vertical contour (z = 2)
        // whose lower end is only 3 um below it.
        addContourAt(proj, {{ox, oy}, {ox + 0.001, oy}}, 1.0);
        addContourAt(proj, {{ox + 0.0005, oy - 3e-6}, {ox + 0.0005, oy + 0.0005}}, 2.0);
        addSpotHeightAt(proj, ox + 1.0, oy + 1.0, 0.0);
        addSpotHeightAt(proj, ox - 1.0, oy + 1.0, 0.0);
        addSpotHeightAt(proj, ox, oy - 1.0, 0.0);

        const auto snap = buildTerrainTriangulationSnapshot(proj);
        // 7 input points + the crossing (x0 + 0.5 mm, y0); 4 constraint pieces.
        requireCompleteDelaunay(snap, 8);
        CHECK_EQ(snap.constraintEdges.size(), std::size_t{4});
        int crossing = -1;
        for (std::size_t i = 0; i < snap.vertices.size(); ++i) {
            if (std::fabs(snap.vertices[i].x - (ox + 0.0005)) < 1e-9 && std::fabs(snap.vertices[i].y - oy) < 1e-9) {
                crossing = static_cast<int>(i);
            }
        }
        REQUIRE(crossing >= 0);
        // METHODS §5.2 rule 2: the crossing carries the mean of both contour heights.
        CHECK_NEAR(snap.vertices[static_cast<std::size_t>(crossing)].z, 1.5, 1e-12);
    }
}

TEST_CASE("R7 1000 m breakline with exactly collinear points within 10 um of its ends is fully recovered") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        const double ox = origin.x;
        const double oy = origin.y;
        auto proj = Project::createNew(UnitPreset::Metric);
        addContourAt(proj, {{ox, oy}, {ox + 1000.0, oy}}, 1.0);
        // On the breakline (same y), 5 um from the start and 10 um from the end:
        // above the 1 um merge tolerance, so both are kept as their own vertices.
        addSpotHeightAt(proj, ox + 5e-6, oy, 7.0);
        addSpotHeightAt(proj, ox + 1000.0 - 1e-5, oy, 8.0);
        addSpotHeightAt(proj, ox + 500.0, oy + 300.0, 0.0);
        addSpotHeightAt(proj, ox + 500.0, oy - 300.0, 0.0);

        const auto snap = buildTerrainTriangulationSnapshot(proj);
        requireCompleteDelaunay(snap, 6);
        // The breakline is split into start-spot, spot-spot and spot-end pieces.
        CHECK_EQ(snap.constraintEdges.size(), std::size_t{3});
        CHECK(hasConstraintEdgeBetween(snap, {ox, oy}, {ox + 5e-6, oy}));
        CHECK(hasConstraintEdgeBetween(snap, {ox + 5e-6, oy}, {ox + 1000.0 - 1e-5, oy}));
        CHECK(hasConstraintEdgeBetween(snap, {ox + 1000.0 - 1e-5, oy}, {ox + 1000.0, oy}));
    }
}

TEST_CASE("R7 Fixed head rotated for a catalog arc carries that arc in arcDeg and includedAngleDeg (§8.3)") {
    auto proj = Project::createNew(UnitPreset::Metric);
    auto areaEngine = createIrrigationAreaEngine();
    proj.catalog.outlets.push_back(makeOutletCatalog("FIX90", OutletArcType::Fixed, 90.0));

    IrrigationAreaEntity area;
    area.vertices = makeRect(0.0, 0.0, 20.0, 20.0);
    REQUIRE(areaEngine->addIrrigationArea(proj, area, false).ok());

    // Entity still carries a stale full-circle arc; the catalog nozzle is a fixed 90 deg.
    OutletEntity out;
    out.position = {0.0, 0.0};
    out.catalogOutletId = "FIX90";
    out.arcDeg = 360.0;
    out.flowLh = 200.0;
    out.radiusM = 5.0;
    out.orientationDeg = 180.0;
    WettedRadiusArc wr;
    wr.radiusM = 5.0;
    wr.startAngleDeg = 180.0;
    wr.includedAngleDeg = 360.0;
    out.wettedRadius = wr;
    const EntityId outId = proj.addEntity(out);

    // SW corner: inside sector [0, 90] deg, bisector 45 deg -> the 90 deg arc starts at 0.
    CHECK(areaEngine->alignSingleOutletToEnclosingArea(proj, outId));
    const auto& after = std::get<OutletEntity>(*proj.findEntity(outId));
    REQUIRE(after.wettedRadius.has_value());
    CHECK_NEAR(after.wettedRadius->startAngleDeg, 0.0, 1e-6);
    CHECK_NEAR(after.orientationDeg, 0.0, 1e-6);
    CHECK_NEAR(after.wettedRadius->includedAngleDeg, 90.0, 1e-9);
    CHECK_NEAR(after.arcDeg, 90.0, 1e-9);
    // Q is a property of the fixed nozzle and stays; intensity follows the 90 deg sector:
    // 200 L/h / (pi * 5^2 / 4) m2 = 10.18592 mm/h.
    CHECK_NEAR(after.flowLh, 200.0, 1e-9);
    CHECK_NEAR(after.intensityMmh, 800.0 / (std::numbers::pi * 25.0), 1e-9);
}

namespace {

// Two contours crossing at (5, 5) with no vertex there, inside a ring of spot heights.
void buildCrossingDiagonals(Project& proj) {
    addContourAt(proj, {{0.0, 0.0}, {10.0, 10.0}}, 1.0);
    addContourAt(proj, {{0.0, 10.0}, {10.0, 0.0}}, 2.0);
    addSpotHeightAt(proj, 5.0, -3.0, 0.0);
    addSpotHeightAt(proj, 5.0, 13.0, 0.0);
    addSpotHeightAt(proj, -3.0, 5.0, 0.0);
    addSpotHeightAt(proj, 13.0, 5.0, 0.0);
}

bool isMeshEdge(const TerrainTriangulationSnapshot& snap, int a, int b) {
    for (const auto& t : snap.triangles) {
        for (std::size_t k = 0; k < 3; ++k) {
            const int u = t[k];
            const int v = t[(k + 1) % 3];
            if ((u == a && v == b) || (u == b && v == a)) {
                return true;
            }
        }
    }
    return false;
}

int countRule(const std::vector<Diagnostic>& diags, const std::string& ruleId) {
    return static_cast<int>(std::count_if(diags.begin(), diags.end(),
                                          [&](const Diagnostic& d) { return d.ruleId == ruleId; }));
}

}  // namespace

TEST_CASE("R7 constraint recovery never flips out an already recovered constraint") {
    auto proj = Project::createNew(UnitPreset::Metric);
    buildCrossingDiagonals(proj);
    // Without splitting at the crossing the two diagonals cannot both be mesh edges.
    TerrainTinTestOptions opts;
    opts.skipConstraintSplitting = true;
    const auto snap = buildTerrainTriangulationSnapshot(proj, opts);
    REQUIRE(snap.constraintEdges.size() == 2);
    CHECK(snap.uninsertedVertices.empty());
    CHECK_EQ(snap.unrecoveredConstraintEdges.size(), std::size_t{1});
    CHECK_EQ(countRule(snap.diagnostics, "TIN-CONSTRAINT-NOT-RECOVERED"), 1);
    // Every constraint is either a mesh edge or reported - never silently lost.
    int present = 0;
    for (const auto& [a, b] : snap.constraintEdges) {
        bool reported = false;
        for (const auto& [ua, ub] : snap.unrecoveredConstraintEdges) {
            reported = reported || (std::min(a, b) == std::min(ua, ub) && std::max(a, b) == std::max(ua, ub));
        }
        const bool inMesh = isMeshEdge(snap, a, b);
        CHECK(inMesh != reported);
        present += inMesh ? 1 : 0;
    }
    CHECK_EQ(present, 1);
    const auto r = checkTriangulation(snap);
    CHECK_EQ(r.verticesMissing, 0);
    CHECK_EQ(r.nonCcwTriangles, 0);
    CHECK_NEAR(r.areaSum, r.hullArea, 1e-9 * r.hullArea);

    // The production path splits both diagonals at (5, 5) and keeps all four pieces.
    const auto split = buildTerrainTriangulationSnapshot(proj);
    requireCompleteDelaunay(split, 9);
    CHECK_EQ(split.constraintEdges.size(), std::size_t{4});
}

TEST_CASE("R7 TIN diagnostics are returned by every public path that builds the TIN") {
    auto proj = Project::createNew(UnitPreset::Metric);
    buildCrossingDiagonals(proj);
    HydraulicJunctionEntity j1;
    j1.position = {4.0, 2.0};
    const EntityId j1Id = proj.addEntity(j1);
    HydraulicJunctionEntity j2;
    j2.position = {6.0, 2.0};
    const EntityId j2Id = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    const EntityId pipeId = proj.addEntity(pipe);

    TerrainTinTestOptions opts;
    opts.skipConstraintSplitting = true;  // leaves one crossing diagonal unrecoverable
    const auto faulty = createTerrainEngineForTesting(opts);
    const std::string rule = "TIN-CONSTRAINT-NOT-RECOVERED";

    // computePipeLength3D on fresh junctions (no cached elevation) builds the TIN.
    const auto len = faulty->computePipeLength3D(proj, pipeId);
    REQUIRE(len.ok());
    CHECK_EQ(countRule(len.diagnostics, rule), 1);

    const auto sample = faulty->sampleElevation(proj, {5.0, 1.0});
    REQUIRE(sample.elevationM.has_value());
    CHECK_EQ(countRule(sample.triangulationDiagnostics, rule), 1);

    CHECK_EQ(countRule(buildTerrainTriangulationSnapshot(proj, opts).diagnostics, rule), 1);

    auto projCopy = proj;
    const auto summary = faulty->interpolateProjectNodeElevations(projCopy);
    CHECK_EQ(countRule(summary.diagnostics, rule), 1);

    // The production engine splits the crossing: no triangulation diagnostics anywhere.
    const auto terrain = createTerrainEngine();
    CHECK(terrain->sampleElevation(proj, {5.0, 1.0}).triangulationDiagnostics.empty());
    const auto lenOk = terrain->computePipeLength3D(proj, pipeId);
    REQUIRE(lenOk.ok());
    CHECK(lenOk.diagnostics.empty());
}

TEST_CASE("R7 fallback insertion path (forced) yields the same complete constrained Delaunay TIN") {
    for (const auto& origin : {Point2D{0.0, 0.0}, Point2D{650000.0, 5250000.0}}) {
        auto proj = Project::createNew(UnitPreset::Metric);
        std::size_t count = 0;
        std::uint64_t rng = 0x9E3779B97F4A7C15ULL;
        auto uniform = [&rng]() {
            rng ^= rng << 13;
            rng ^= rng >> 7;
            rng ^= rng << 17;
            return static_cast<double>(rng >> 11) * (1.0 / 9007199254740992.0);
        };
        for (int i = 0; i < 400; ++i) {
            addSpotHeightAt(proj, origin.x + 500.0 * uniform(), origin.y + 500.0 * uniform(), 10.0 * uniform());
            ++count;
        }
        // Exact grid (cocircular quads), a collinear hull row and points exactly on hull edges.
        for (int gx = 0; gx < 8; ++gx) {
            for (int gy = 0; gy < 8; ++gy) {
                addSpotHeightAt(proj, origin.x + 100.0 + 2.0 * gx, origin.y + 100.0 + 2.0 * gy, 3.0);
                ++count;
            }
        }
        for (int i = 0; i <= 50; ++i) {
            addSpotHeightAt(proj, origin.x - 10.0 + 10.4 * i, origin.y - 10.0, 1.0);
            ++count;
        }
        addSpotHeightAt(proj, origin.x - 10.0, origin.y + 510.0, 0.0);
        addSpotHeightAt(proj, origin.x + 510.0, origin.y + 510.0, 0.0);
        count += 2;
        // A constrained contour (8 vertices, 7 segments) crossing the cloud.
        std::vector<Point2D> contour;
        for (int k = 0; k < 8; ++k) {
            contour.push_back({origin.x + 20.0 + 60.0 * k, origin.y + 250.0 + 40.0 * std::sin(0.9 * k)});
        }
        addContourAt(proj, contour, 5.0);
        count += 8;

        TerrainTinTestOptions opts;
        opts.forceFallbackInsertion = true;
        const auto forced = buildTerrainTriangulationSnapshot(proj, opts);
        // Every vertex except the initial triangle goes through the fallback.
        CHECK_EQ(forced.fallbackInsertionCount, static_cast<int>(count) - 3);
        requireCompleteDelaunay(forced, count);
        CHECK_EQ(forced.constraintEdges.size(), std::size_t{7});

        const auto normal = buildTerrainTriangulationSnapshot(proj);
        CHECK_EQ(normal.fallbackInsertionCount, 0);
        requireCompleteDelaunay(normal, count);
        // Same vertex set and hull -> same triangle count (2n - 2 - h).
        CHECK_EQ(forced.triangles.size(), normal.triangles.size());
    }
}
