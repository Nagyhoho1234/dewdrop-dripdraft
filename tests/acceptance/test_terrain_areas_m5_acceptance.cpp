#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

namespace {

constexpr double kElevTol = 1e-4;
constexpr double kLenTol = 1e-4;
constexpr double kAreaTol = 1e-4;
constexpr double kFlowTol = 1e-4;
constexpr double kTimeTol = 1e-4;
constexpr double kAngleTolDeg = 0.5;

[[nodiscard]] double normalizeAngleDeg(double deg) {
    double a = std::fmod(deg, 360.0);
    if (a < 0.0) {
        a += 360.0;
    }
    if (std::fabs(a - 360.0) <= 1e-9) {
        a = 0.0;
    }
    return a;
}

[[nodiscard]] double angleDiffDeg(double a, double b) {
    const double na = normalizeAngleDeg(a);
    const double nb = normalizeAngleDeg(b);
    double d = std::fabs(na - nb);
    if (d > 180.0) {
        d = 360.0 - d;
    }
    return d;
}

[[nodiscard]] std::optional<Point2D> getNodePos2D(const Project& project, EntityId id) {
    const auto* ent = project.findEntity(id);
    if (!ent) {
        return std::nullopt;
    }
    if (const auto* ws = std::get_if<WaterSupplyEntity>(ent)) return ws->position;
    if (const auto* cv = std::get_if<ControlValveEntity>(ent)) return cv->position;
    if (const auto* out = std::get_if<OutletEntity>(ent)) return out->position;
    if (const auto* p = std::get_if<PumpEntity>(ent)) return p->position;
    if (const auto* mh = std::get_if<MiscHydraulicEntity>(ent)) return mh->position;
    if (const auto* hj = std::get_if<HydraulicJunctionEntity>(ent)) return hj->position;
    return std::nullopt;
}

[[nodiscard]] std::vector<Point2D> makeRectVertices(double x0, double y0, double x1, double y1) {
    return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
}

[[nodiscard]] std::vector<Point2D> makeRegularPolygonVertices(const Point2D& center,
                                                              double radius,
                                                              int vertexCount) {
    std::vector<Point2D> verts;
    verts.reserve(static_cast<std::size_t>(vertexCount));
    for (int i = 0; i < vertexCount; ++i) {
        const double theta = (2.0 * std::numbers::pi * static_cast<double>(i)) /
                             static_cast<double>(vertexCount);
        verts.push_back({center.x + radius * std::cos(theta),
                         center.y + radius * std::sin(theta)});
    }
    return verts;
}

[[nodiscard]] IrrigationAreaEntity makeAreaEntity(const std::string& name,
                                                  std::vector<Point2D> vertices,
                                                  bool alignArcs = false) {
    IrrigationAreaEntity area;
    area.base.layer = defaultLayerForEntityType(EntityType::IrrigationArea);
    area.name = name;
    area.vertices = std::move(vertices);
    area.setArcOrientationUsingArea = alignArcs;
    area.maxIntensityMmh = 0.0;
    area.requirementMode = WaterRequirementMode::Depth;
    area.requiredWaterValue = 0.007;
    return area;
}

EntityId addSimplePipe(Project& project,
                      EntityId startId,
                      EntityId endId,
                      PipeNetworkRole role) {
    PipeEntity p;
    p.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    p.startNodeId = startId;
    p.endNodeId = endId;
    p.computerSized = true;
    p.networkRole = role;
    return project.addEntity(p);
}

[[nodiscard]] const ZoneAreaAllocation* findZoneAlloc(const AreaWaterSummary& summary,
                                                      const std::string& zoneName) {
    for (const auto& z : summary.zoneAllocations) {
        if (z.zoneName == zoneName) {
            return &z;
        }
    }
    return nullptr;
}

[[nodiscard]] bool hasWarningDiagnostic(const std::vector<Diagnostic>& diags) {
    return std::any_of(diags.begin(), diags.end(), [](const Diagnostic& d) {
        return d.severity == DiagnosticSeverity::Warning;
    });
}

}  // namespace

// ============================================================================
// AC-M5-FLAT: Flat-project default (Z = 0, isFlatDefault == true, L3D == L2D)
// per DEC-08 / AT-04c.
// ============================================================================
TEST_CASE("AC-M5-FLAT: Flat project defaults to Z=0 with L3D equal to L2D") {
    auto terrain = createTerrainEngine();
    REQUIRE(terrain != nullptr);

    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& project = at02.project;

    const ElevationSampleResult s1 = terrain->sampleElevation(project, {0.0, 0.0});
    REQUIRE(s1.elevationM.has_value());
    CHECK_NEAR(*s1.elevationM, 0.0, 1e-6);
    CHECK(s1.isFlatDefault);
    CHECK(!s1.outsideSupportedDomain);
    CHECK(s1.warningMessage.empty());

    const ElevationSampleResult s2 = terrain->sampleElevation(project, {123.4, -56.7});
    REQUIRE(s2.elevationM.has_value());
    CHECK_NEAR(*s2.elevationM, 0.0, 1e-6);
    CHECK(s2.isFlatDefault);
    CHECK(!s2.outsideSupportedDomain);
    CHECK(s2.warningMessage.empty());

    const NodeElevationUpdateSummary upd = terrain->interpolateProjectNodeElevations(project);
    CHECK(upd.isFlatProject);
    CHECK_EQ(upd.unknownOutsideDomainCount, 0);
    CHECK(!hasWarningDiagnostic(upd.diagnostics));

    const auto* midEnt = project.findEntity(at02.midpointJunctionId);
    REQUIRE(midEnt != nullptr);
    const auto* midJ = std::get_if<HydraulicJunctionEntity>(midEnt);
    REQUIRE(midJ != nullptr);
    REQUIRE(midJ->elevationM.has_value());
    CHECK_NEAR(*midJ->elevationM, 0.0, 1e-6);

    // Every pipe in a flat project must have 3D length == 2D length.
    int pipeCount = 0;
    for (const auto& [id, ent] : project.entities) {
        const auto* pipe = std::get_if<PipeEntity>(&ent);
        if (!pipe) {
            continue;
        }
        ++pipeCount;
        const auto posA = getNodePos2D(project, pipe->startNodeId);
        const auto posB = getNodePos2D(project, pipe->endNodeId);
        REQUIRE(posA.has_value());
        REQUIRE(posB.has_value());
        const double len2d = std::hypot(posB->x - posA->x, posB->y - posA->y);
        const auto len3d = terrain->computePipeLength3D(project, id);
        REQUIRE(len3d.ok());
        CHECK_NEAR(*len3d.value, len2d, 1e-6);
    }
    CHECK_EQ(pipeCount, 6);

    // Pure geometry utility check.
    CHECK_NEAR(computePipe3DLengthM({0.0, 0.0}, 0.0, {3.0, 4.0}, 0.0), 5.0, 1e-9);
}

// ============================================================================
// AC-M5-TIN: Tilted plane & ridge constrained Delaunay/TIN interpolation,
// coincident averaging, 3D slope pipe length, and outside-domain warning
// (NO silent clamping per DEC-08 / AT-04c).
// ============================================================================
TEST_CASE("AC-M5-TIN: Tilted plane, constrained ridge, averaging, 3D length, and OOB warning") {
    auto terrain = createTerrainEngine();
    REQUIRE(terrain != nullptr);

    // Pure geometry utilities check.
    CHECK_NEAR(computePipe3DLengthM({0.0, 0.0}, 10.0, {3.0, 4.0}, 11.0),
               std::sqrt(26.0), 1e-9);
    const auto simplified = simplifyPolylineDouglasPeucker(
        {{0.0, 0.0}, {5.0, 0.2}, {10.0, 0.0}}, 0.5);
    REQUIRE(simplified.size() == 2);
    CHECK_NEAR(simplified[0].x, 0.0, 1e-9);
    CHECK_NEAR(simplified[1].x, 10.0, 1e-9);

    // 1. Tilted plane z(x, y) = 10.0 + 0.2*x + 0.1*y on [0, 10] x [0, 10].
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        const auto addSpot = [&](double x, double y, double z) {
            SpotHeightEntity sh;
            sh.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
            sh.position = {x, y};
            sh.heightM = z;
            return terrain->addSpotHeight(proj, sh);
        };

        REQUIRE(addSpot(0.0, 0.0, 10.0).ok());
        REQUIRE(addSpot(10.0, 0.0, 12.0).ok());
        REQUIRE(addSpot(0.0, 10.0, 11.0).ok());
        REQUIRE(addSpot(10.0, 10.0, 13.0).ok());

        const auto exact = terrain->sampleElevation(proj, {0.0, 0.0});
        REQUIRE(exact.elevationM.has_value());
        CHECK(!exact.isFlatDefault);
        CHECK(!exact.outsideSupportedDomain);
        CHECK(exact.exactFeatureMatch);
        CHECK_NEAR(*exact.elevationM, 10.0, kElevTol);

        const auto sCenter = terrain->sampleElevation(proj, {5.0, 5.0});
        REQUIRE(sCenter.elevationM.has_value());
        CHECK(!sCenter.isFlatDefault);
        CHECK(!sCenter.outsideSupportedDomain);
        CHECK_NEAR(*sCenter.elevationM, 11.5, kElevTol);

        const auto sPt1 = terrain->sampleElevation(proj, {2.5, 7.5});
        REQUIRE(sPt1.elevationM.has_value());
        CHECK_NEAR(*sPt1.elevationM, 11.25, kElevTol);

        const auto sPt2 = terrain->sampleElevation(proj, {3.0, 4.0});
        REQUIRE(sPt2.elevationM.has_value());
        CHECK_NEAR(*sPt2.elevationM, 11.0, kElevTol);

        // Outside-domain points MUST return std::nullopt + warning (no clamping).
        for (const Point2D& oob : std::vector<Point2D>{{-5.0, 5.0}, {15.0, 5.0}, {5.0, 15.0}}) {
            const auto sOob = terrain->sampleElevation(proj, oob);
            CHECK(!sOob.elevationM.has_value());
            CHECK(!sOob.isFlatDefault);
            CHECK(sOob.outsideSupportedDomain);
            CHECK(!sOob.warningMessage.empty());
        }

        // Sloped 3D pipe length and node elevation interpolation (in-domain vs OOB).
        HydraulicJunctionEntity jStart;
        jStart.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
        jStart.position = {0.0, 0.0};
        const EntityId jStartId = proj.addEntity(jStart);

        HydraulicJunctionEntity jEnd;
        jEnd.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
        jEnd.position = {3.0, 4.0};
        const EntityId jEndId = proj.addEntity(jEnd);

        HydraulicJunctionEntity jOob;
        jOob.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
        jOob.position = {20.0, 5.0};
        const EntityId jOobId = proj.addEntity(jOob);

        const EntityId slopedPipeId = addSimplePipe(proj, jStartId, jEndId, PipeNetworkRole::Zone);

        const NodeElevationUpdateSummary upd = terrain->interpolateProjectNodeElevations(proj);
        CHECK(!upd.isFlatProject);
        CHECK(upd.interpolatedCount >= 2);
        CHECK_EQ(upd.unknownOutsideDomainCount, 1);
        CHECK(hasWarningDiagnostic(upd.diagnostics));

        const auto* startJ = std::get_if<HydraulicJunctionEntity>(proj.findEntity(jStartId));
        const auto* endJ = std::get_if<HydraulicJunctionEntity>(proj.findEntity(jEndId));
        const auto* oobJ = std::get_if<HydraulicJunctionEntity>(proj.findEntity(jOobId));
        REQUIRE(startJ && endJ && oobJ);
        REQUIRE(startJ->elevationM.has_value());
        REQUIRE(endJ->elevationM.has_value());
        CHECK_NEAR(*startJ->elevationM, 10.0, kElevTol);
        CHECK_NEAR(*endJ->elevationM, 11.0, kElevTol);
        CHECK(!oobJ->elevationM.has_value());

        const auto len3d = terrain->computePipeLength3D(proj, slopedPipeId);
        REQUIRE(len3d.ok());
        CHECK_NEAR(*len3d.value, std::sqrt(26.0), kLenTol);
    }

    // 2. Ridge contour constraint: unconstrained Delaunay prefers vertical edge (5,3)-(5,7)
    //    (length 4, Z=0). Constrained Delaunay MUST preserve horizontal ridge contour
    //    (0,5)-(10,5) (Z=10), giving Z(5,5) == 10.0 and Z(5,4) == Z(5,6) == 5.0.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);

        ContourEntity ridge;
        ridge.base.layer = defaultLayerForEntityType(EntityType::Contour);
        ridge.vertices = {{0.0, 5.0}, {10.0, 5.0}};
        ridge.heightM = 10.0;
        REQUIRE(terrain->addContour(proj, ridge).ok());

        SpotHeightEntity sSouth;
        sSouth.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
        sSouth.position = {5.0, 3.0};
        sSouth.heightM = 0.0;
        REQUIRE(terrain->addSpotHeight(proj, sSouth).ok());

        SpotHeightEntity sNorth;
        sNorth.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
        sNorth.position = {5.0, 7.0};
        sNorth.heightM = 0.0;
        REQUIRE(terrain->addSpotHeight(proj, sNorth).ok());

        const auto sMidRidge = terrain->sampleElevation(proj, {5.0, 5.0});
        REQUIRE(sMidRidge.elevationM.has_value());
        CHECK_NEAR(*sMidRidge.elevationM, 10.0, kElevTol);

        const auto sSouthSlope = terrain->sampleElevation(proj, {5.0, 4.0});
        REQUIRE(sSouthSlope.elevationM.has_value());
        CHECK_NEAR(*sSouthSlope.elevationM, 5.0, kElevTol);

        const auto sNorthSlope = terrain->sampleElevation(proj, {5.0, 6.0});
        REQUIRE(sNorthSlope.elevationM.has_value());
        CHECK_NEAR(*sNorthSlope.elevationM, 5.0, kElevTol);
    }

    // 3. Coincident contour/spot height averaging.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);

        ContourEntity c;
        c.base.layer = defaultLayerForEntityType(EntityType::Contour);
        c.vertices = {{0.0, 5.0}, {5.0, 5.0}, {10.0, 5.0}};
        c.heightM = 4.0;
        REQUIRE(terrain->addContour(proj, c).ok());

        SpotHeightEntity shCoinc;
        shCoinc.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
        shCoinc.position = {5.0, 5.0};
        shCoinc.heightM = 8.0;
        REQUIRE(terrain->addSpotHeight(proj, shCoinc).ok());

        // Add surrounding spot heights to form a non-degenerate triangulation.
        for (const Point2D& pt : std::vector<Point2D>{{0.0, 0.0}, {10.0, 0.0}, {0.0, 10.0}, {10.0, 10.0}}) {
            SpotHeightEntity s;
            s.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
            s.position = pt;
            s.heightM = 0.0;
            REQUIRE(terrain->addSpotHeight(proj, s).ok());
        }

        // Coincident spot heights at (2, 2): average of 3.0 and 7.0 is 5.0.
        SpotHeightEntity shA;
        shA.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
        shA.position = {2.0, 2.0};
        shA.heightM = 3.0;
        REQUIRE(terrain->addSpotHeight(proj, shA).ok());

        SpotHeightEntity shB;
        shB.base.layer = defaultLayerForEntityType(EntityType::SpotHeight);
        shB.position = {2.0, 2.0};
        shB.heightM = 7.0;
        REQUIRE(terrain->addSpotHeight(proj, shB).ok());

        const auto avgContourSpot = terrain->sampleElevation(proj, {5.0, 5.0});
        REQUIRE(avgContourSpot.elevationM.has_value());
        CHECK_NEAR(*avgContourSpot.elevationM, 6.0, kElevTol);

        const auto avgSpotSpot = terrain->sampleElevation(proj, {2.0, 2.0});
        REQUIRE(avgSpotSpot.elevationM.has_value());
        CHECK_NEAR(*avgSpotSpot.elevationM, 5.0, kElevTol);
    }
}

// ============================================================================
// AC-M5-CONV: convertGeometryToElevations auto-chaining, Douglas-Peucker
// simplification (0.5 m tolerance), Point/Symbol -> SpotHeight, >4000 cap warn.
// ============================================================================
TEST_CASE("AC-M5-CONV: Convert geometry to elevations, chain, simplify, and >4000 cap warning") {
    auto terrain = createTerrainEngine();
    REQUIRE(terrain != nullptr);

    // 1. Connected line segments in shuffled order / orientation auto-chained and simplified.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        const auto addLine = [&](Point2D a, Point2D b) {
            GeometricPrimitiveEntity g;
            g.base.layer = defaultLayerForEntityType(EntityType::GeometricPrimitive);
            g.kind = GeometricPrimitiveKind::SingleLine;
            g.points = {a, b};
            return proj.addEntity(g);
        };

        // True simplified contour: (0,0) -> (20,0) -> (20,10); deviations <= 0.2 m < 0.5 m.
        const EntityId l3 = addLine({15.0, 0.2}, {10.0, 0.0});  // reversed
        const EntityId l1 = addLine({0.0, 0.0}, {5.0, 0.1});
        const EntityId l5 = addLine({20.0, 0.0}, {20.0, 10.0});
        const EntityId l2 = addLine({5.0, 0.1}, {10.0, 0.0});
        const EntityId l4 = addLine({15.0, 0.2}, {20.0, 0.0});
        const std::vector<EntityId> lineIds{l3, l1, l5, l2, l4};

        ConvertToElevationsParams params;
        params.simplificationToleranceM = 0.5;
        params.maxSolverSegments = 4000;
        params.defaultHeightM = 12.5;
        params.replaceSourceGeometry = true;

        const auto res = terrain->convertGeometryToElevations(proj, lineIds, params);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->createdContourIds.size(), static_cast<std::size_t>(1));
        CHECK_EQ(res.value->createdSpotHeightIds.size(), static_cast<std::size_t>(0));
        CHECK_EQ(res.value->originalSegmentCount, 5);
        CHECK(res.value->simplifiedSegmentCount < res.value->originalSegmentCount);
        CHECK_EQ(res.value->simplifiedSegmentCount, 2);
        CHECK(!res.value->exceededSegmentCapWarning);

        for (EntityId oldId : lineIds) {
            CHECK(proj.findEntity(oldId) == nullptr);
        }

        const auto* cEnt = proj.findEntity(res.value->createdContourIds.front());
        REQUIRE(cEnt != nullptr);
        const auto* contour = std::get_if<ContourEntity>(cEnt);
        REQUIRE(contour != nullptr);
        CHECK_NEAR(contour->heightM, 12.5, 1e-6);
        CHECK_EQ(contour->vertices.size(), static_cast<std::size_t>(3));
    }

    // 2. Point & Symbol primitives -> SpotHeight entities (preserving source when requested).
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);

        GeometricPrimitiveEntity pt;
        pt.base.layer = defaultLayerForEntityType(EntityType::GeometricPrimitive);
        pt.kind = GeometricPrimitiveKind::Point;
        pt.points = {{3.0, 4.0}};
        const EntityId ptId = proj.addEntity(pt);

        GeometricPrimitiveEntity sym;
        sym.base.layer = defaultLayerForEntityType(EntityType::GeometricPrimitive);
        sym.kind = GeometricPrimitiveKind::Symbol;
        sym.points = {{7.0, 8.0}};
        sym.styleName = "SPOT";
        const EntityId symId = proj.addEntity(sym);

        ConvertToElevationsParams params;
        params.defaultHeightM = 5.25;
        params.replaceSourceGeometry = false;

        const auto res = terrain->convertGeometryToElevations(proj, {ptId, symId}, params);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->createdSpotHeightIds.size(), static_cast<std::size_t>(2));
        CHECK(proj.findEntity(ptId) != nullptr);
        CHECK(proj.findEntity(symId) != nullptr);

        bool foundPt = false;
        bool foundSym = false;
        for (EntityId sid : res.value->createdSpotHeightIds) {
            const auto* sh = std::get_if<SpotHeightEntity>(proj.findEntity(sid));
            REQUIRE(sh != nullptr);
            CHECK_NEAR(sh->heightM, 5.25, 1e-6);
            if (std::fabs(sh->position.x - 3.0) <= 1e-6 && std::fabs(sh->position.y - 4.0) <= 1e-6) {
                foundPt = true;
            }
            if (std::fabs(sh->position.x - 7.0) <= 1e-6 && std::fabs(sh->position.y - 8.0) <= 1e-6) {
                foundSym = true;
            }
        }
        CHECK(foundPt);
        CHECK(foundSym);
    }

    // 3. >4000 segment cap triggers explicit warning flag and message.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);

        GeometricPrimitiveEntity zigzag;
        zigzag.base.layer = defaultLayerForEntityType(EntityType::GeometricPrimitive);
        zigzag.kind = GeometricPrimitiveKind::Polyline;
        const int segCount = 4005;
        zigzag.points.reserve(static_cast<std::size_t>(segCount + 1));
        for (int i = 0; i <= segCount; ++i) {
            const double x = static_cast<double>(i);
            const double y = (i % 2 == 0) ? 0.0 : 2.0;  // 2 m > 0.5 m tolerance
            zigzag.points.push_back({x, y});
        }
        const EntityId zId = proj.addEntity(zigzag);

        ConvertToElevationsParams params;
        params.simplificationToleranceM = 0.5;
        params.maxSolverSegments = 4000;
        params.defaultHeightM = 1.0;

        const auto res = terrain->convertGeometryToElevations(proj, {zId}, params);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->originalSegmentCount, segCount);
        CHECK(res.value->exceededSegmentCapWarning);
        CHECK(!res.value->warningMessage.empty());
    }
}

// ============================================================================
// AC-M5-ARC: 0.5 R boundary arc alignment on 3.5 m x 3.5 m square turf
// (corners 0/270/180/90 with 90 deg, edge ~180 deg, interior 360 deg),
// retroactive & auto-alignment on newly placed Matched outlet + flow rescaling.
// ============================================================================
TEST_CASE("AC-M5-ARC: 0.5R boundary arc alignment and Matched outlet flow rescaling") {
    auto areas = createIrrigationAreaEngine();
    auto net = createNetworkLayoutEngine();
    REQUIRE(areas != nullptr);
    REQUIRE(net != nullptr);

    Project proj = makeEmptyProject(UnitPreset::Metric);
    proj.catalog = makeReferenceTestCatalog();

    // Add a Matched arc outlet item linked to a 360-degree nozzle (K = 60, n = 0.5).
    NozzleCatalogItem matchedNoz;
    matchedNoz.base.id = "nozzle_matched_m5";
    matchedNoz.base.description = "Matched 360 Nozzle";
    matchedNoz.base.supplierCode = "REFN";
    matchedNoz.base.usageCode = "Y";
    matchedNoz.radiusEqA = 0.78;
    matchedNoz.radiusEqB = 0.45;
    matchedNoz.arcDeg = 360.0;
    matchedNoz.flowConstant = 60.0;
    matchedNoz.flowIndex = 0.5;
    matchedNoz.minPressureM = 14.0;
    matchedNoz.maxPressureM = 28.0;
    proj.catalog.nozzles.push_back(matchedNoz);

    OutletCatalogItem matchedItem;
    matchedItem.base.id = "outlet_matched_m5";
    matchedItem.base.description = "Matched Spray Head";
    matchedItem.base.supplierCode = "REFN";
    matchedItem.base.usageCode = "Y";
    matchedItem.inlet.matchingCode = "THD";
    matchedItem.inlet.gender = ConnectionGender::Female;
    matchedItem.inlet.connectionType = "T";
    matchedItem.inlet.nominalDiameterMm = 15.0;
    matchedItem.arcType = OutletArcType::Matched;
    matchedItem.linkedNozzleIds = {matchedNoz.base.id};
    matchedItem.defaultNozzleId = matchedNoz.base.id;
    matchedItem.defaultPressureM = 20.0;
    matchedItem.defaultArcDeg = 360.0;
    proj.catalog.outlets.push_back(matchedItem);

    // 1. Retroactive alignment on 3.5 m x 3.5 m square turf.
    auto addOutletRaw = [&](Point2D pos, double radiusM) {
        OutletEntity o;
        o.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        o.position = pos;
        o.catalogOutletId = "outlet_garden_spray";
        o.linkedNozzleId = "nozzle_10_garden";
        o.targetPressureM = 20.0;
        o.flowLh = 60.0 * std::sqrt(20.0);
        o.arcDeg = 360.0;
        o.radiusM = radiusM;
        o.wettedRadius = WettedRadiusArc{radiusM, 45.0, 360.0};
        return proj.addEntity(o);
    };

    const EntityId oBL = addOutletRaw({0.0, 0.0}, 3.0);
    const EntityId oTL = addOutletRaw({0.0, 3.5}, 3.0);
    const EntityId oTR = addOutletRaw({3.5, 3.5}, 3.0);
    const EntityId oBR = addOutletRaw({3.5, 0.0}, 3.0);
    const EntityId oEdge = addOutletRaw({1.75, 0.0}, 2.0);        // 0.5R = 1.0 m -> ~180 deg
    const EntityId oInterior = addOutletRaw({1.75, 1.75}, 1.5);   // 0.5R = 0.75 m < 1.75 m -> 360 deg

    const auto areaEnt = makeAreaEntity("Turf 3.5x3.5",
                                        makeRectVertices(0.0, 0.0, 3.5, 3.5),
                                        /*alignArcs=*/true);
    const auto areaRes = areas->addIrrigationArea(proj, areaEnt, /*alignEnclosedOutlets=*/true);
    REQUIRE(areaRes.ok());

    auto checkArc = [&](EntityId id, double expStart, double expIncluded) {
        const auto* o = std::get_if<OutletEntity>(proj.findEntity(id));
        REQUIRE(o != nullptr);
        REQUIRE(o->wettedRadius.has_value());
        CHECK(angleDiffDeg(o->wettedRadius->includedAngleDeg, expIncluded) <= kAngleTolDeg);
        CHECK_NEAR(o->arcDeg, expIncluded, kAngleTolDeg);
        if (expIncluded < 359.5) {
            CHECK(angleDiffDeg(o->wettedRadius->startAngleDeg, expStart) <= kAngleTolDeg);
        }
    };

    checkArc(oBL, 0.0, 90.0);
    checkArc(oTL, 270.0, 90.0);
    checkArc(oTR, 180.0, 90.0);
    checkArc(oBR, 90.0, 90.0);
    checkArc(oEdge, 0.0, 180.0);
    checkArc(oInterior, 0.0, 360.0);

    // 2. Auto-alignment on newly placed Matched outlet + flow rescaling (360 -> 90 deg => Q/4).
    const double fullCircleFlowLh = 60.0 * std::sqrt(20.0);

    Project projMatched = makeEmptyProject(UnitPreset::Metric);
    projMatched.catalog = proj.catalog;
    const auto mAreaRes = areas->addIrrigationArea(
        projMatched,
        makeAreaEntity("Matched Turf", makeRectVertices(0.0, 0.0, 3.5, 3.5), /*alignArcs=*/true),
        /*alignEnclosedOutlets=*/false);
    REQUIRE(mAreaRes.ok());

    OutletEntity newMatched;
    newMatched.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    newMatched.position = {0.0, 0.0};
    newMatched.catalogOutletId = matchedItem.base.id;
    newMatched.linkedNozzleId = matchedNoz.base.id;
    newMatched.targetPressureM = 20.0;
    newMatched.flowLh = fullCircleFlowLh;
    newMatched.arcDeg = 360.0;
    newMatched.radiusM = 3.0;
    newMatched.wettedRadius = WettedRadiusArc{3.0, 0.0, 360.0};

    PlacementOptions opts;
    opts.snapBehavior = DefaultSnapBehavior::Place;
    const auto placed = net->placeOutlet(projMatched, newMatched, opts);
    REQUIRE(placed.ok());

    const auto* placedOut = std::get_if<OutletEntity>(projMatched.findEntity(placed.value->placedId));
    REQUIRE(placedOut != nullptr);
    REQUIRE(placedOut->wettedRadius.has_value());
    CHECK(angleDiffDeg(placedOut->wettedRadius->startAngleDeg, 0.0) <= kAngleTolDeg);
    CHECK(angleDiffDeg(placedOut->wettedRadius->includedAngleDeg, 90.0) <= kAngleTolDeg);
    CHECK_NEAR(placedOut->arcDeg, 90.0, kAngleTolDeg);
    CHECK_NEAR(placedOut->flowLh, fullCircleFlowLh * (90.0 / 360.0), 1e-3);

    // 3. Single-outlet alignment helper on a directly added Matched head at TL corner.
    OutletEntity directMatched = newMatched;
    directMatched.position = {0.0, 3.5};
    directMatched.flowLh = fullCircleFlowLh;
    directMatched.arcDeg = 360.0;
    directMatched.wettedRadius = WettedRadiusArc{3.0, 0.0, 360.0};
    const EntityId directId = projMatched.addEntity(directMatched);
    CHECK(areas->alignSingleOutletToEnclosingArea(projMatched, directId));

    const auto* directOut = std::get_if<OutletEntity>(projMatched.findEntity(directId));
    REQUIRE(directOut != nullptr);
    REQUIRE(directOut->wettedRadius.has_value());
    CHECK(angleDiffDeg(directOut->wettedRadius->startAngleDeg, 270.0) <= kAngleTolDeg);
    CHECK(angleDiffDeg(directOut->wettedRadius->includedAngleDeg, 90.0) <= kAngleTolDeg);
    CHECK_NEAR(directOut->arcDeg, 90.0, kAngleTolDeg);
    CHECK_NEAR(directOut->flowLh, fullCircleFlowLh * (90.0 / 360.0), 1e-3);
}

// ============================================================================
// AC-M5-RUNTIME: Exact 28 min run-time from Depth+Area+Flow, Volume mode,
// nested inner area subtraction, Max. Intensity warning, DEC-10 proportional
// Contrib. Area partitioning across 2 zones in 1 shared Area.
// ============================================================================
TEST_CASE("AC-M5-RUNTIME: 28 min run-time, Volume mode, nesting, Max Intensity, DEC-10 split") {
    auto areas = createIrrigationAreaEngine();
    REQUIRE(areas != nullptr);

    // 1. Depth mode: 100 m^2 * 0.007 m = 0.7 m^3 (700 L) / 1500 L/h (25 L/min) = 28 min exactly.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        IrrigationAreaEntity area = makeAreaEntity("Lawn Depth", makeRectVertices(0.0, 0.0, 10.0, 10.0));
        area.requirementMode = WaterRequirementMode::Depth;
        area.requiredWaterValue = 0.007;  // 7 mm
        area.maxIntensityMmh = 20.0;
        const auto aRes = areas->addIrrigationArea(proj, area, false);
        REQUIRE(aRes.ok());

        WaterSupplyEntity ws;
        ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
        ws.position = {-5.0, 5.0};
        ws.headM = 30.0;
        ws.maxFlowLs = 2.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv.position = {-2.0, 5.0};
        cv.zoneName = "Zone no. 1";
        const EntityId cvId = proj.addEntity(cv);

        OutletEntity out;
        out.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        out.position = {5.0, 5.0};
        out.flowLh = 1500.0;
        const EntityId outId = proj.addEntity(out);

        addSimplePipe(proj, wsId, cvId, PipeNetworkRole::Mainline);
        addSimplePipe(proj, cvId, outId, PipeNetworkRole::Zone);

        const auto sumRes = areas->computeAreaWaterSummary(proj, *aRes.value);
        REQUIRE(sumRes.ok());
        const AreaWaterSummary& s = *sumRes.value;
        CHECK_NEAR(s.grossAreaM2, 100.0, kAreaTol);
        CHECK_NEAR(s.netAreaM2, 100.0, kAreaTol);
        CHECK_EQ(s.enclosedOutletCount, 1);
        CHECK_NEAR(s.totalFlowLh, 1500.0, kFlowTol);
        CHECK_NEAR(s.precipitationRateMmh, 15.0, kFlowTol);
        CHECK(!s.exceedsMaxIntensity);
        CHECK_NEAR(s.requiredDepthM, 0.007, 1e-6);
        CHECK_NEAR(s.requiredVolumeM3, 0.7, 1e-6);
        CHECK_NEAR(s.recommendedRunTimeMinutes, 28.0, kTimeTol);
        CHECK_EQ(s.recommendedRunTime.hours, 0);
        CHECK_EQ(s.recommendedRunTime.minutes, 28);

        // Max. Intensity warning when limit < 15.0 mm/h.
        auto* aMut = std::get_if<IrrigationAreaEntity>(proj.findEntityMutable(*aRes.value));
        REQUIRE(aMut != nullptr);
        aMut->maxIntensityMmh = 10.0;
        const auto warnRes = areas->computeAreaWaterSummary(proj, *aRes.value);
        REQUIRE(warnRes.ok());
        CHECK(warnRes.value->exceedsMaxIntensity);
        CHECK(hasWarningDiagnostic(warnRes.value->diagnostics));

        // 2. Volume mode: 0.7 m^3 / 1500 L/h = 28 min exactly.
        aMut->requirementMode = WaterRequirementMode::Volume;
        aMut->requiredWaterValue = 0.7;
        aMut->maxIntensityMmh = 0.0;
        const auto volRes = areas->computeAreaWaterSummary(proj, *aRes.value);
        REQUIRE(volRes.ok());
        CHECK_NEAR(volRes.value->requiredVolumeM3, 0.7, 1e-6);
        CHECK_NEAR(volRes.value->requiredDepthM, 0.007, 1e-6);
        CHECK_NEAR(volRes.value->recommendedRunTimeMinutes, 28.0, kTimeTol);
        CHECK_EQ(volRes.value->recommendedRunTime.hours, 0);
        CHECK_EQ(volRes.value->recommendedRunTime.minutes, 28);
    }

    // 3. Nested inner area net-area subtraction: 100 - 16 = 84 m^2.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        IrrigationAreaEntity outer = makeAreaEntity("Outer", makeRectVertices(0.0, 0.0, 10.0, 10.0));
        outer.requirementMode = WaterRequirementMode::Depth;
        outer.requiredWaterValue = 0.007;
        const auto outerRes = areas->addIrrigationArea(proj, outer, false);
        REQUIRE(outerRes.ok());

        IrrigationAreaEntity inner = makeAreaEntity("Inner", makeRectVertices(3.0, 3.0, 7.0, 7.0));
        inner.requirementMode = WaterRequirementMode::Depth;
        inner.requiredWaterValue = 0.005;
        const auto innerRes = areas->addIrrigationArea(proj, inner, false);
        REQUIRE(innerRes.ok());

        WaterSupplyEntity ws;
        ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
        ws.position = {-5.0, 5.0};
        ws.headM = 30.0;
        ws.maxFlowLs = 2.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv.position = {-2.0, 5.0};
        cv.zoneName = "Zone no. 1";
        const EntityId cvId = proj.addEntity(cv);

        // 84 m^2 * 0.007 m = 0.588 m^3 (588 L) / 1260 L/h (21 L/min) = 28.0 min.
        OutletEntity out;
        out.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        out.position = {1.0, 1.0};
        out.flowLh = 1260.0;
        const EntityId outId = proj.addEntity(out);

        addSimplePipe(proj, wsId, cvId, PipeNetworkRole::Mainline);
        addSimplePipe(proj, cvId, outId, PipeNetworkRole::Zone);

        CHECK_NEAR(areas->computeNetAreaM2(proj, *outerRes.value), 84.0, kAreaTol);
        CHECK_NEAR(areas->computeNetAreaM2(proj, *innerRes.value), 16.0, kAreaTol);

        const auto outerSum = areas->computeAreaWaterSummary(proj, *outerRes.value);
        REQUIRE(outerSum.ok());
        CHECK_NEAR(outerSum.value->grossAreaM2, 100.0, kAreaTol);
        CHECK_NEAR(outerSum.value->netAreaM2, 84.0, kAreaTol);
        CHECK_NEAR(outerSum.value->requiredVolumeM3, 0.588, 1e-6);
        CHECK_NEAR(outerSum.value->precipitationRateMmh, 15.0, kFlowTol);
        CHECK_NEAR(outerSum.value->recommendedRunTimeMinutes, 28.0, kTimeTol);
        CHECK_EQ(outerSum.value->recommendedRunTime.hours, 0);
        CHECK_EQ(outerSum.value->recommendedRunTime.minutes, 28);
    }

    // 4. DEC-10 proportional Contrib. Area partitioning across 2 zones in 1 shared Area.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        IrrigationAreaEntity shared = makeAreaEntity("Shared", makeRectVertices(0.0, 0.0, 10.0, 10.0));
        shared.requirementMode = WaterRequirementMode::Depth;
        shared.requiredWaterValue = 0.007;
        const auto sharedRes = areas->addIrrigationArea(proj, shared, false);
        REQUIRE(sharedRes.ok());

        WaterSupplyEntity ws;
        ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
        ws.position = {-6.0, 5.0};
        ws.headM = 30.0;
        ws.maxFlowLs = 2.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv1;
        cv1.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv1.position = {-2.0, 3.0};
        cv1.zoneName = "Zone no. 1";
        const EntityId cv1Id = proj.addEntity(cv1);

        ControlValveEntity cv2;
        cv2.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv2.position = {-2.0, 7.0};
        cv2.zoneName = "Zone no. 2";
        const EntityId cv2Id = proj.addEntity(cv2);

        OutletEntity o1;
        o1.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        o1.position = {3.0, 3.0};
        o1.flowLh = 500.0;
        const EntityId o1Id = proj.addEntity(o1);

        OutletEntity o2;
        o2.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        o2.position = {7.0, 7.0};
        o2.flowLh = 1000.0;
        const EntityId o2Id = proj.addEntity(o2);

        addSimplePipe(proj, wsId, cv1Id, PipeNetworkRole::Mainline);
        addSimplePipe(proj, wsId, cv2Id, PipeNetworkRole::Mainline);
        addSimplePipe(proj, cv1Id, o1Id, PipeNetworkRole::Zone);
        addSimplePipe(proj, cv2Id, o2Id, PipeNetworkRole::Zone);

        const auto sumRes = areas->computeAreaWaterSummary(proj, *sharedRes.value);
        REQUIRE(sumRes.ok());
        const AreaWaterSummary& s = *sumRes.value;
        CHECK_NEAR(s.totalFlowLh, 1500.0, kFlowTol);
        REQUIRE(s.zoneAllocations.size() == 2);

        const auto* z1 = findZoneAlloc(s, "Zone no. 1");
        const auto* z2 = findZoneAlloc(s, "Zone no. 2");
        REQUIRE(z1 != nullptr);
        REQUIRE(z2 != nullptr);

        CHECK_NEAR(z1->zoneFlowLh, 500.0, kFlowTol);
        CHECK_NEAR(z1->contributingAreaM2, 100.0 * (500.0 / 1500.0), kAreaTol);
        CHECK_NEAR(z1->appliedDepthM, 0.007, 1e-6);
        CHECK_NEAR(z1->appliedVolumeM3, 0.7 * (500.0 / 1500.0), 1e-6);
        CHECK_EQ(z1->recommendedRunTime.hours, 0);
        CHECK_EQ(z1->recommendedRunTime.minutes, 28);

        CHECK_NEAR(z2->zoneFlowLh, 1000.0, kFlowTol);
        CHECK_NEAR(z2->contributingAreaM2, 100.0 * (1000.0 / 1500.0), kAreaTol);
        CHECK_NEAR(z2->appliedDepthM, 0.007, 1e-6);
        CHECK_NEAR(z2->appliedVolumeM3, 0.7 * (1000.0 / 1500.0), 1e-6);
        CHECK_EQ(z2->recommendedRunTime.hours, 0);
        CHECK_EQ(z2->recommendedRunTime.minutes, 28);

        CHECK_NEAR(z1->contributingAreaM2 + z2->contributingAreaM2, s.netAreaM2, kAreaTol);

        const auto allSummaries = areas->computeAllAreaSummaries(proj);
        CHECK_EQ(allSummaries.size(), static_cast<std::size_t>(1));

        REQUIRE(areas->applyRecommendedRunTimes(proj).ok());
        const auto* v1 = std::get_if<ControlValveEntity>(proj.findEntity(cv1Id));
        const auto* v2 = std::get_if<ControlValveEntity>(proj.findEntity(cv2Id));
        REQUIRE(v1 && v2);
        CHECK_EQ(v1->runTime.hours, 0);
        CHECK_EQ(v1->runTime.minutes, 28);
        CHECK_EQ(v2->runTime.hours, 0);
        CHECK_EQ(v2->runTime.minutes, 28);
    }
}

// ============================================================================
// AC-M5-VAL: Irrigation Area limits & integrity (<=50 areas, 3..91 vertices,
// partial overlap rejected, nesting depth <=10, zone spanning area boundary).
// ============================================================================
TEST_CASE("AC-M5-VAL: Irrigation Area limits, overlap, nesting depth, and zone spanning") {
    auto areas = createIrrigationAreaEngine();
    REQUIRE(areas != nullptr);

    // 1. Area count limit: 50 valid, 51 rejected.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        for (int i = 0; i < 50; ++i) {
            const double x0 = static_cast<double>(i * 10);
            const auto res = areas->addIrrigationArea(
                proj,
                makeAreaEntity("A" + std::to_string(i), makeRectVertices(x0, 0.0, x0 + 5.0, 5.0)),
                false);
            REQUIRE(res.ok());
        }
        CHECK(areas->validateIrrigationAreas(proj).isValid());

        // 51st area added directly must fail validation.
        proj.addEntity(makeAreaEntity("A50", makeRectVertices(500.0, 0.0, 505.0, 5.0)));
        CHECK(areas->validateIrrigationAreas(proj).hasErrors());
    }

    // 2. Vertex count bounds: 2 rejected, 3 valid, 91 valid, 92 rejected.
    {
        Project proj2 = makeEmptyProject(UnitPreset::Metric);
        auto twoVerts = makeAreaEntity("Two", {{0.0, 0.0}, {1.0, 0.0}});
        CHECK(!areas->addIrrigationArea(proj2, twoVerts, false).ok());
        proj2.addEntity(twoVerts);
        CHECK(areas->validateIrrigationAreas(proj2).hasErrors());

        Project proj3 = makeEmptyProject(UnitPreset::Metric);
        REQUIRE(areas->addIrrigationArea(
            proj3, makeAreaEntity("Tri", {{0.0, 0.0}, {5.0, 0.0}, {2.5, 4.0}}), false).ok());
        CHECK(areas->validateIrrigationAreas(proj3).isValid());

        Project proj91 = makeEmptyProject(UnitPreset::Metric);
        REQUIRE(areas->addIrrigationArea(
            proj91, makeAreaEntity("Poly91", makeRegularPolygonVertices({0.0, 0.0}, 10.0, 91)), false).ok());
        CHECK(areas->validateIrrigationAreas(proj91).isValid());

        Project proj92 = makeEmptyProject(UnitPreset::Metric);
        proj92.addEntity(makeAreaEntity("Poly92", makeRegularPolygonVertices({0.0, 0.0}, 10.0, 92)));
        CHECK(areas->validateIrrigationAreas(proj92).hasErrors());
    }

    // 3. Partial overlap rejected.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        proj.addEntity(makeAreaEntity("Left", makeRectVertices(0.0, 0.0, 10.0, 10.0)));
        proj.addEntity(makeAreaEntity("Right", makeRectVertices(5.0, 5.0, 15.0, 15.0)));
        CHECK(areas->validateIrrigationAreas(proj).hasErrors());
    }

    // 4. Nesting depth: 10 valid, 11 rejected.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        for (int depth = 0; depth < 10; ++depth) {
            const double half = 100.0 - static_cast<double>(depth * 8);
            proj.addEntity(makeAreaEntity("N" + std::to_string(depth),
                                          makeRectVertices(-half, -half, half, half)));
        }
        CHECK(areas->validateIrrigationAreas(proj).isValid());

        proj.addEntity(makeAreaEntity("N10", makeRectVertices(-10.0, -10.0, 10.0, 10.0)));
        CHECK(areas->validateIrrigationAreas(proj).hasErrors());
    }

    // 5. Zone spanning area boundary rejected.
    {
        Project proj = makeEmptyProject(UnitPreset::Metric);
        proj.addEntity(makeAreaEntity("Turf", makeRectVertices(0.0, 0.0, 10.0, 10.0)));

        WaterSupplyEntity ws;
        ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
        ws.position = {-5.0, 5.0};
        ws.headM = 30.0;
        ws.maxFlowLs = 2.0;
        const EntityId wsId = proj.addEntity(ws);

        ControlValveEntity cv;
        cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
        cv.position = {-2.0, 5.0};
        cv.zoneName = "Zone no. 1";
        const EntityId cvId = proj.addEntity(cv);

        OutletEntity insideOut;
        insideOut.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        insideOut.position = {5.0, 5.0};
        insideOut.flowLh = 200.0;
        const EntityId inId = proj.addEntity(insideOut);

        OutletEntity outsideOut;
        outsideOut.base.layer = defaultLayerForEntityType(EntityType::Outlet);
        outsideOut.position = {15.0, 5.0};
        outsideOut.flowLh = 200.0;
        const EntityId outId = proj.addEntity(outsideOut);

        addSimplePipe(proj, wsId, cvId, PipeNetworkRole::Mainline);
        addSimplePipe(proj, cvId, inId, PipeNetworkRole::Zone);
        addSimplePipe(proj, inId, outId, PipeNetworkRole::Zone);

        CHECK(areas->validateIrrigationAreas(proj).hasErrors());
    }
}

// ============================================================================
// AC-M5-SHOWFLOW: Show Flow lasso on AT-02 layout.
// ============================================================================
TEST_CASE("AC-M5-SHOWFLOW: Show Flow lasso aggregates AT-02 area, count, flow, and precip") {
    auto areas = createIrrigationAreaEngine();
    REQUIRE(areas != nullptr);

    const auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    const double qOutletLh = 60.0 * std::sqrt(20.0);

    // 1. Full lasso enclosing all 4 corner outlets (4.5 m x 4.5 m = 20.25 m^2).
    const std::vector<Point2D> fullLasso = makeRectVertices(-0.5, -0.5, 4.0, 4.0);
    const ShowFlowSummary full = areas->computeShowFlowLasso(at02.project, fullLasso);
    CHECK_NEAR(full.planAreaM2, 20.25, kAreaTol);
    CHECK_EQ(full.outletCount, 4);
    CHECK_NEAR(full.totalNominalFlowLh, 4.0 * qOutletLh, kFlowTol);
    CHECK_NEAR(full.totalNominalFlowLs, (4.0 * qOutletLh) / 3600.0, 1e-6);
    CHECK_NEAR(full.meanPrecipitationRateMmh, (4.0 * qOutletLh) / 20.25, kFlowTol);

    // 2. Half lasso enclosing O_TR and O_BR (2.25 m x 4.5 m = 10.125 m^2).
    const std::vector<Point2D> rightLasso = makeRectVertices(1.75, -0.5, 4.0, 4.0);
    const ShowFlowSummary right = areas->computeShowFlowLasso(at02.project, rightLasso);
    CHECK_NEAR(right.planAreaM2, 10.125, kAreaTol);
    CHECK_EQ(right.outletCount, 2);
    CHECK_NEAR(right.totalNominalFlowLh, 2.0 * qOutletLh, kFlowTol);
    CHECK_NEAR(right.totalNominalFlowLs, (2.0 * qOutletLh) / 3600.0, 1e-6);
    CHECK_NEAR(right.meanPrecipitationRateMmh, (2.0 * qOutletLh) / 10.125, kFlowTol);

    // 3. Empty lasso far from outlets (5 m x 5 m = 25.0 m^2).
    const std::vector<Point2D> emptyLasso = makeRectVertices(20.0, 20.0, 25.0, 25.0);
    const ShowFlowSummary empty = areas->computeShowFlowLasso(at02.project, emptyLasso);
    CHECK_NEAR(empty.planAreaM2, 25.0, kAreaTol);
    CHECK_EQ(empty.outletCount, 0);
    CHECK_NEAR(empty.totalNominalFlowLh, 0.0, kFlowTol);
    CHECK_NEAR(empty.totalNominalFlowLs, 0.0, 1e-9);
    CHECK_NEAR(empty.meanPrecipitationRateMmh, 0.0, kFlowTol);
}

// ============================================================================
// P4: Out-of-TIN runDesign() warning propagation & non-clamping verification.
// ============================================================================
TEST_CASE("AC-M5-OOB-DESIGN: Out-of-TIN node emits warning in runDesign() without silent clamping") {
    auto terrain = createTerrainEngine();
    auto hydEngine = createHydraulicDesignEngine();
    REQUIRE(terrain != nullptr && hydEngine != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& proj = at02.project;

    // Small elevated TIN at Z = 100.0 m covering only [0, 2] x [0, 2].
    // The rest of AT-02 sits outside this TIN domain (x up to 3.5+, WS/CV negative).
    SpotHeightEntity s1; s1.position = {0.0, 0.0}; s1.heightM = 100.0;
    SpotHeightEntity s2; s2.position = {2.0, 0.0}; s2.heightM = 100.0;
    SpotHeightEntity s3; s3.position = {0.0, 2.0}; s3.heightM = 100.0;
    REQUIRE(terrain->addSpotHeight(proj, s1).ok());
    REQUIRE(terrain->addSpotHeight(proj, s2).ok());
    REQUIRE(terrain->addSpotHeight(proj, s3).ok());

    DesignRunOptions opts;
    opts.interpolateElevations = true;
    opts.applyResultsToProject = true;
    const auto res = hydEngine->runDesign(proj, opts);
    REQUIRE(res.ok());
    CHECK(!res.value->isFlatProject);

    bool sawOobWarning = false;
    for (const auto& d : res.value->diagnostics) {
        if (d.severity == DiagnosticSeverity::Warning &&
            (d.message.find("outside") != std::string::npos || d.ruleId == "DEC-08")) {
            sawOobWarning = true;
            break;
        }
    }
    CHECK(sawOobWarning);

    // Out-of-domain outlet must NOT be silently clamped to 100.0 m.
    const auto sampleOut = terrain->sampleElevation(proj, {3.5, 3.5});
    CHECK(!sampleOut.elevationM.has_value());
    CHECK(sampleOut.outsideSupportedDomain);
}
