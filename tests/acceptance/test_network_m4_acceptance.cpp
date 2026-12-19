#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;
namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kCoordTol = 1e-4;
constexpr double kFlowTol = 1e-4;

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("irrigation_m4_acc_" + tag + "_" + std::to_string(stamp));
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

[[nodiscard]] bool pointsNear(const Point2D& a, const Point2D& b, double tol = kCoordTol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol;
}

[[nodiscard]] bool containsId(const std::vector<EntityId>& ids, EntityId target) {
    return std::find(ids.begin(), ids.end(), target) != ids.end();
}

[[nodiscard]] std::optional<Point2D> getNodePosition(const Project& project, EntityId id) {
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
    if (const auto* ctrl = std::get_if<ControllerEntity>(ent)) return ctrl->position;
    if (const auto* lt = std::get_if<LightEntity>(ent)) return lt->position;
    if (const auto* me = std::get_if<MiscElectricalEntity>(ent)) return me->position;
    if (const auto* ej = std::get_if<ElectricalJunctionEntity>(ent)) return ej->position;
    return std::nullopt;
}

[[nodiscard]] double pipeLength2d(const Project& project, const PipeEntity& pipe) {
    const auto a = getNodePosition(project, pipe.startNodeId);
    const auto b = getNodePosition(project, pipe.endNodeId);
    if (!a.has_value() || !b.has_value()) {
        return 0.0;
    }
    return std::hypot(b->x - a->x, b->y - a->y);
}

[[nodiscard]] std::vector<EntityId> findEntitiesOfType(const Project& project, EntityType type) {
    std::vector<EntityId> ids;
    for (const auto& [id, ent] : project.entities) {
        if (getEntityType(ent) == type) {
            ids.push_back(id);
        }
    }
    return ids;
}

[[nodiscard]] bool hasJunctionNear(const Project& project,
                                   const Point2D& pt,
                                   double tol = kCoordTol) {
    for (const auto& [id, ent] : project.entities) {
        (void)id;
        if (const auto* hj = std::get_if<HydraulicJunctionEntity>(&ent)) {
            if (pointsNear(hj->position, pt, tol)) {
                return true;
            }
        }
    }
    return false;
}

[[nodiscard]] const OutletCatalogItem* findOutletCatalog(const CatalogSnapshot& cat,
                                                         const CatalogItemId& id) {
    for (const auto& o : cat.outlets) {
        if (o.base.id == id) {
            return &o;
        }
    }
    return nullptr;
}

[[nodiscard]] const NozzleCatalogItem* findNozzleCatalog(const CatalogSnapshot& cat,
                                                         const CatalogItemId& id) {
    for (const auto& nz : cat.nozzles) {
        if (nz.base.id == id) {
            return &nz;
        }
    }
    return nullptr;
}

[[nodiscard]] Project makeSeededProject(UnitPreset preset = UnitPreset::Metric) {
    auto catMgr = createCatalogManager();
    REQUIRE(catMgr != nullptr);
    Project p = Project::createNew(preset, DesignSize::Medium);
    p.catalog = catMgr->createReferenceTestCatalog();
    return p;
}

void runAt02Scenario(UnitPreset preset,
                     double sideM,
                     double wsXM,
                     double wsHeadM,
                     double wsMaxFlowLs,
                     double cvXM,
                     double outletPressureM,
                     double symbolSizeM) {
    auto engine = createNetworkLayoutEngine();
    auto snapEngine = createSnapEngine();
    auto geomEditor = createGeometryEditor();
    auto validator = createProjectValidator();
    REQUIRE(engine != nullptr);
    REQUIRE(snapEngine != nullptr);
    REQUIRE(geomEditor != nullptr);
    REQUIRE(validator != nullptr);

    const double midY = 0.5 * sideM;
    const Point2D ptBL{0.0, 0.0};
    const Point2D ptTL{0.0, sideM};
    const Point2D ptTR{sideM, sideM};
    const Point2D ptBR{sideM, 0.0};
    const Point2D ptMid{sideM, midY};
    const Point2D ptWS{wsXM, midY};
    const Point2D ptCV{cvXM, midY};

    // Step 1: New project with Reference Test Catalog, Pipe Line Width = 2, Create Wetted Radii = true.
    Project project = makeSeededProject(preset);
    project.workspace.defaultPipeLineWidth = 2.0;
    project.workspace.createWettedRadii = true;

    const auto* gardenCat = findOutletCatalog(project.catalog, "OUT-GARDEN-SPRAY");
    const auto* nozzleCat = findNozzleCatalog(project.catalog, "NZ-10GARDEN");
    REQUIRE(gardenCat != nullptr);
    REQUIRE(nozzleCat != nullptr);

    // Step 2: 2-Point Rectangle resized to exact dimensions.
    const EntityId rectId = project.addEntity(
        makeRectangle2Point({0.0, 0.0}, {1.0, 1.0}, builtInLayerName(BuiltInLayerId::Drawing)));
    RectangleResizeParams resizeParams;
    resizeParams.lowerLeft = Point2D{0.0, 0.0};
    resizeParams.widthM = sideM;
    resizeParams.heightM = sideM;
    REQUIRE(geomEditor->resizeRectangle(project, rectId, resizeParams).ok());

    const auto* rect = std::get_if<GeometricPrimitiveEntity>(project.findEntity(rectId));
    REQUIRE(rect != nullptr);
    const BoundingBox2D rectBounds = computeEntityBounds(*project.findEntity(rectId));
    CHECK_NEAR(rectBounds.width(), sideM, kCoordTol);
    CHECK_NEAR(rectBounds.height(), sideM, kCoordTol);

    // Step 3: Place Water Supply to the right.
    WaterSupplyEntity ws;
    ws.position = ptWS;
    ws.name = "Main Supply";
    ws.headM = wsHeadM;
    ws.staticHeadM = wsHeadM;
    ws.maxFlowLs = wsMaxFlowLs;
    const auto wsRes = engine->placeWaterSupply(project, ws);
    REQUIRE(wsRes.ok());
    const EntityId wsId = wsRes.value->placedId;

    // Step 4: Set Base Database Symbol Size with Update Database Symbols = true.
    REQUIRE(engine->updateBaseDatabaseSymbolSize(project, symbolSizeM, true).ok());
    CHECK_NEAR(project.workspace.baseDatabaseSymbolSizeM, symbolSizeM, kCoordTol);

    // Step 5: Place 4 corner Garden Spray outlets + Flexible Swing Joint risers.
    const auto placeCorner = [&](const Point2D& pos) -> EntityId {
        OutletEntity o;
        o.position = pos;
        o.catalogOutletId = "OUT-GARDEN-SPRAY";
        o.linkedNozzleId = "NZ-10GARDEN";
        o.targetPressureM = outletPressureM;
        o.arcDeg = 90.0;
        o.riserId = "OC-SWING-15";
        PlacementOptions opts;
        opts.autoCreateWettedRadius = true;
        const auto res = engine->placeOutlet(project, o, opts);
        REQUIRE(res.ok());
        return res.value->placedId;
    };
    const EntityId oBL = placeCorner(ptBL);
    const EntityId oTL = placeCorner(ptTL);
    const EntityId oTR = placeCorner(ptTR);
    const EntityId oBR = placeCorner(ptBR);

    // Step 6: Orient wetted arcs strictly inward (0°, 270°, 180°, 90°, included 90°).
    REQUIRE(engine->updateOutletWettedArc(project, oBL, 0.0, 90.0).ok());
    REQUIRE(engine->updateOutletWettedArc(project, oTL, 270.0, 90.0).ok());
    REQUIRE(engine->updateOutletWettedArc(project, oTR, 180.0, 90.0).ok());
    REQUIRE(engine->updateOutletWettedArc(project, oBR, 90.0, 90.0).ok());

    const auto checkArc = [&](EntityId oid, double expectedStart) {
        const auto* out = std::get_if<OutletEntity>(project.findEntity(oid));
        REQUIRE(out != nullptr);
        CHECK_NEAR(out->arcDeg, 90.0, kCoordTol);
        REQUIRE(out->wettedRadius.has_value());
        CHECK_NEAR(out->wettedRadius->startAngleDeg, expectedStart, kCoordTol);
        CHECK_NEAR(out->wettedRadius->includedAngleDeg, 90.0, kCoordTol);
        CHECK(out->wettedRadius->radiusM > 0.0);
    };
    checkArc(oBL, 0.0);
    checkArc(oTL, 270.0);
    checkArc(oTR, 180.0);
    checkArc(oBR, 90.0);

    // Step 7: U-perimeter pipe chain: O_TL -> O_TR -> O_BR -> O_BL.
    PipeEntity pipeProto;
    pipeProto.computerSized = true;
    pipeProto.lineWidth = 2.0;

    REQUIRE(engine->placePipeSegment(project, ptTL, ptTR, pipeProto).ok());
    REQUIRE(engine->placePipeSegment(project, ptTR, ptBR, pipeProto).ok());
    REQUIRE(engine->placePipeSegment(project, ptBR, ptBL, pipeProto).ok());

    // Verify expected single-outlet flow from public coupling function.
    const auto singleOutletCoupling =
        evaluateOutletFromPressure(*gardenCat, nozzleCat, outletPressureM, 90.0);
    REQUIRE(singleOutletCoupling.ok());
    const double expectedTotalFlowLs = 4.0 * (singleOutletCoupling.value->flowLh / 3600.0);
    CHECK(expectedTotalFlowLs > 0.0);
    CHECK(expectedTotalFlowLs <= wsMaxFlowLs);

    // Step 8: Supply branch pipe from Water Supply to Midpoint of right edge (O_TR, O_BR).
    const auto branchRes = engine->placePipeSegment(project, ptWS, ptMid, pipeProto);
    REQUIRE(branchRes.ok());

    // Verify right-edge pipe split into two equal 1.75 m (5.7 ft) segments at a 3-pipe junction.
    const auto junctionsAfterSplit = findEntitiesOfType(project, EntityType::HydraulicJunction);
    CHECK_EQ(junctionsAfterSplit.size(), static_cast<std::size_t>(1));
    REQUIRE(hasJunctionNear(project, ptMid, kCoordTol));
    const EntityId midJunctionId = junctionsAfterSplit.front();

    int pipesAtMid = 0;
    int equalRightHalfCount = 0;
    for (const EntityId pid : findEntitiesOfType(project, EntityType::Pipe)) {
        const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pid));
        REQUIRE(pipe != nullptr);
        if (pipe->startNodeId == midJunctionId || pipe->endNodeId == midJunctionId) {
            ++pipesAtMid;
            const auto otherId =
                (pipe->startNodeId == midJunctionId) ? pipe->endNodeId : pipe->startNodeId;
            if (otherId == oTR || otherId == oBR) {
                CHECK_NEAR(pipeLength2d(project, *pipe), 0.5 * sideM, 0.001);
                ++equalRightHalfCount;
            }
        }
    }
    CHECK_EQ(pipesAtMid, 3);
    CHECK_EQ(equalRightHalfCount, 2);

    // Step 9: Place inline 1" (25 mm) Electric Valve with Pipe Type = L.
    ControlValveEntity cv;
    cv.position = ptCV;
    cv.catalogValveId = "VLV-25-EL";
    cv.downstreamPipeType = ZonePipeType::L;
    PlacementOptions cvOpts;
    cvOpts.autoNumberName = true;
    const auto cvRes = engine->placeControlValve(project, cv, cvOpts);
    REQUIRE(cvRes.ok());
    const EntityId cvId = cvRes.value->placedId;

    const auto* placedCv = std::get_if<ControlValveEntity>(project.findEntity(cvId));
    REQUIRE(placedCv != nullptr);
    CHECK_EQ(placedCv->zoneName, std::string("Zone no. 1"));

    // Verify pipe classification: 1 Mainline + 5 Zone pipes = 6 total pipes.
    int mainlineCount = 0;
    int zoneCount = 0;
    for (const EntityId pid : findEntitiesOfType(project, EntityType::Pipe)) {
        const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pid));
        REQUIRE(pipe != nullptr);
        if (pipe->networkRole == PipeNetworkRole::Mainline) {
            ++mainlineCount;
            CHECK_NEAR(pipeLength2d(project, *pipe), std::fabs(wsXM - cvXM), 0.001);
        } else if (pipe->networkRole == PipeNetworkRole::Zone) {
            ++zoneCount;
        }
    }
    CHECK_EQ(mainlineCount, 1);
    CHECK_EQ(zoneCount, 5);

    // Zero visible junctions at WS, CV, or 4 corner outlets; only the T-junction remains.
    CHECK(!hasJunctionNear(project, ptWS));
    CHECK(!hasJunctionNear(project, ptCV));
    CHECK(!hasJunctionNear(project, ptBL));
    CHECK(!hasJunctionNear(project, ptTL));
    CHECK(!hasJunctionNear(project, ptTR));
    CHECK(!hasJunctionNear(project, ptBR));
    CHECK_EQ(findEntitiesOfType(project, EntityType::HydraulicJunction).size(),
             static_cast<std::size_t>(1));

    // Live flow check: 4q <= 40 L/min (Metric) / 10 gpm (US).
    const LiveFlowSummary live = engine->computeLiveFlow(project, wsId);
    CHECK(live.hasWaterSupply);
    CHECK_EQ(live.connectedOutletCount, static_cast<std::size_t>(4));
    CHECK_NEAR(live.supplyMaxFlowLs, wsMaxFlowLs, kFlowTol);
    CHECK_NEAR(live.connectedZoneFlowLs, expectedTotalFlowLs, kFlowTol);
    CHECK(!live.exceedsSupply);

    // Validation clean.
    const ValidationReport report = validator->validateProject(project);
    CHECK(report.isValid());
    CHECK(!report.hasWarnings());
}

}  // namespace

// ============================================================================
// AC-M4-AT01: Full AT-01 layout & connectivity end-to-end
// ============================================================================

TEST_CASE("AC-M4-AT01: Full AT-01 layout, inline valve split, live flow, validate & round-trip") {
    auto engine = createNetworkLayoutEngine();
    auto validator = createProjectValidator();
    auto repo = createProjectRepository();
    auto catMgr = createCatalogManager();
    REQUIRE(engine != nullptr);
    REQUIRE(validator != nullptr);
    REQUIRE(repo != nullptr);
    REQUIRE(catMgr != nullptr);

    Project project = makeSeededProject(UnitPreset::Metric);
    const auto* lawnCat = findOutletCatalog(project.catalog, "OUT-LAWN-POPUP");
    const auto* nzCat = findNozzleCatalog(project.catalog, "NZ-16-9");
    REQUIRE(lawnCat != nullptr);
    REQUIRE(nzCat != nullptr);

    // 1. Place WaterSupply at (0, 0).
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "WS-1";
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 40.0 / 60.0;  // 40 L/min
    const auto wsRes = engine->placeWaterSupply(project, ws);
    REQUIRE(wsRes.ok());
    const EntityId wsId = wsRes.value->placedId;

    // 2. Place continuous pipe from (0, 0) to (30, 0).
    PipeEntity pipeProto;
    pipeProto.computerSized = true;
    const auto pipeRes = engine->placePipeSegment(project, {0.0, 0.0}, {30.0, 0.0}, pipeProto);
    REQUIRE(pipeRes.ok());

    // 3. Place Lawn Pop-Up Outlet with 16/9 nozzle at (30, 0).
    OutletEntity outlet;
    outlet.position = {30.0, 0.0};
    outlet.catalogOutletId = "OUT-LAWN-POPUP";
    outlet.linkedNozzleId = "NZ-16-9";
    outlet.targetPressureM = lawnCat->defaultPressureM;
    outlet.arcDeg = 360.0;
    const auto outRes = engine->placeOutlet(project, outlet);
    REQUIRE(outRes.ok());
    const EntityId outId = outRes.value->placedId;

    // 4. Place inline 3/4" ControlValve at (15, 0) -> splits pipe into Mainline + Zone.
    ControlValveEntity cv;
    cv.position = {15.0, 0.0};
    cv.catalogValveId = "VLV-20-EL";
    cv.downstreamPipeType = ZonePipeType::Z;
    PlacementOptions cvOpts;
    cvOpts.autoNumberName = true;
    const auto cvRes = engine->placeControlValve(project, cv, cvOpts);
    REQUIRE(cvRes.ok());
    const EntityId cvId = cvRes.value->placedId;

    const auto* placedCv = std::get_if<ControlValveEntity>(project.findEntity(cvId));
    REQUIRE(placedCv != nullptr);
    CHECK_EQ(placedCv->zoneName, std::string("Zone no. 1"));

    // Verify Mainline and Zone split.
    const auto pipeIds = findEntitiesOfType(project, EntityType::Pipe);
    CHECK_EQ(pipeIds.size(), static_cast<std::size_t>(2));
    int mainlineCount = 0;
    int zoneCount = 0;
    for (const EntityId pid : pipeIds) {
        const auto* p = std::get_if<PipeEntity>(project.findEntity(pid));
        REQUIRE(p != nullptr);
        CHECK_NEAR(pipeLength2d(project, *p), 15.0, kCoordTol);
        if (p->networkRole == PipeNetworkRole::Mainline) {
            ++mainlineCount;
            CHECK((p->startNodeId == wsId && p->endNodeId == cvId) ||
                  (p->startNodeId == cvId && p->endNodeId == wsId));
        } else if (p->networkRole == PipeNetworkRole::Zone) {
            ++zoneCount;
            CHECK((p->startNodeId == cvId && p->endNodeId == outId) ||
                  (p->startNodeId == outId && p->endNodeId == cvId));
        }
    }
    CHECK_EQ(mainlineCount, 1);
    CHECK_EQ(zoneCount, 1);

    // Zero visible junctions at WS, CV, or Outlet.
    CHECK(!hasJunctionNear(project, {0.0, 0.0}));
    CHECK(!hasJunctionNear(project, {15.0, 0.0}));
    CHECK(!hasJunctionNear(project, {30.0, 0.0}));
    CHECK_EQ(findEntitiesOfType(project, EntityType::HydraulicJunction).size(),
             static_cast<std::size_t>(0));

    // Connectivity query returns all 5 hydraulic entities.
    const auto connected = engine->selectConnected(project, wsId);
    CHECK_EQ(connected.size(), static_cast<std::size_t>(5));
    CHECK(containsId(connected, wsId));
    CHECK(containsId(connected, cvId));
    CHECK(containsId(connected, outId));
    for (const EntityId pid : pipeIds) {
        CHECK(containsId(connected, pid));
    }

    // Live flow & object info checks.
    const auto expectedCoupling =
        evaluateOutletFromPressure(*lawnCat, nzCat, lawnCat->defaultPressureM, 360.0);
    REQUIRE(expectedCoupling.ok());
    const LiveFlowSummary live = engine->computeLiveFlow(project, wsId);
    CHECK(live.hasWaterSupply);
    CHECK_EQ(live.connectedOutletCount, static_cast<std::size_t>(1));
    CHECK_NEAR(live.connectedZoneFlowLs, expectedCoupling.value->flowLh / 3600.0, kFlowTol);
    CHECK(!live.exceedsSupply);

    const ObjectInfoSummary info = engine->computeObjectInfo(project, pipeIds);
    CHECK_EQ(info.selectedCount, static_cast<std::size_t>(2));
    CHECK_NEAR(info.cumulativeLength2dM, 30.0, kCoordTol);

    // Validation clean.
    const ValidationReport report = validator->validateProject(project);
    CHECK(report.isValid());
    CHECK(!report.hasWarnings());

    // Round-trip .irrproj persistence.
    ScopedTempDir tmp("at01");
    const fs::path filePath = tmp.path() / "at01_m4.irrproj";
    REQUIRE(repo->saveToFile(project, filePath).ok());
    const auto loaded = repo->loadFromFile(filePath);
    REQUIRE(loaded.ok());
    CHECK(*loaded.value == project);
}

// ============================================================================
// AC-M4-AT02: Full AT-02 steps 1-9 end-to-end (Metric & US)
// ============================================================================

TEST_CASE("AC-M4-AT02: Full AT-02 steps 1-9 in Metric (3.5 m x 3.5 m) and US (11.4 ft x 11.4 ft)") {
    // Metric: 3.5 m x 3.5 m, WS (10.0, 1.75), Head 21 m, Flow 40 L/min, CV (6.75, 1.75), P_out 20 m, Symbol 0.5 m
    runAt02Scenario(UnitPreset::Metric,
                    3.5,
                    10.0,
                    21.0,
                    40.0 / 60.0,
                    6.75,
                    20.0,
                    0.5);

    // US: 11.4 ft x 11.4 ft, WS (32.8 ft, 5.7 ft), Head 30 psi, Flow 10 gpm, CV (22.1 ft, 5.7 ft), P_out 28 psi, Symbol 1.5 ft
    runAt02Scenario(UnitPreset::US,
                    11.4 * kFeetToMeters,
                    32.8 * kFeetToMeters,
                    30.0 * kPsiToMetersHead,
                    10.0 * kUsGpmToLitersPerSecond,
                    22.1 * kFeetToMeters,
                    28.0 * kPsiToMetersHead,
                    1.5 * kFeetToMeters);
}

// ============================================================================
// AC-M4-AT03d: deleteHydraulicEntity blocks CV deletion & restores junction
// ============================================================================

TEST_CASE("AC-M4-AT03d: deleteHydraulicEntity blocks CV between Mainline/Zone and restores junction on outlet delete") {
    auto engine = createNetworkLayoutEngine();
    auto validator = createProjectValidator();
    REQUIRE(engine != nullptr);
    REQUIRE(validator != nullptr);

    Project project = makeSeededProject(UnitPreset::Metric);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 40.0 / 60.0;
    REQUIRE(engine->placeWaterSupply(project, ws).ok());

    PipeEntity pipeProto;
    pipeProto.computerSized = true;
    REQUIRE(engine->placePipeSegment(project, {0.0, 0.0}, {30.0, 0.0}, pipeProto).ok());

    OutletEntity endOut;
    endOut.position = {30.0, 0.0};
    endOut.catalogOutletId = "OUT-LAWN-POPUP";
    endOut.linkedNozzleId = "NZ-16-9";
    endOut.targetPressureM = 21.0;
    endOut.arcDeg = 360.0;
    const auto endOutRes = engine->placeOutlet(project, endOut);
    REQUIRE(endOutRes.ok());
    const EntityId endOutId = endOutRes.value->placedId;

    ControlValveEntity cv;
    cv.position = {15.0, 0.0};
    cv.catalogValveId = "VLV-20-EL";
    cv.downstreamPipeType = ZonePipeType::Z;
    const auto cvRes = engine->placeControlValve(project, cv);
    REQUIRE(cvRes.ok());
    const EntityId cvId = cvRes.value->placedId;

    // Deleting CV between Mainline and Zone pipes MUST be blocked.
    const Status canDel = validator->canDeleteEntity(project, cvId);
    CHECK(!canDel.ok());

    const Status delCvStatus = engine->deleteHydraulicEntity(project, cvId);
    CHECK(!delCvStatus.ok());
    CHECK(delCvStatus.error == ErrorCode::TopologicalViolation ||
          delCvStatus.error == ErrorCode::ValidationFailed);
    CHECK(project.findEntity(cvId) != nullptr);

    // Insert an inline zone outlet at (22.5, 0), then delete it -> restores a HydraulicJunction.
    OutletEntity midOut;
    midOut.position = {22.5, 0.0};
    midOut.catalogOutletId = "OUT-GARDEN-SPRAY";
    midOut.linkedNozzleId = "NZ-10GARDEN";
    midOut.targetPressureM = 20.0;
    midOut.arcDeg = 360.0;
    const auto midOutRes = engine->placeOutlet(project, midOut);
    REQUIRE(midOutRes.ok());
    const EntityId midOutId = midOutRes.value->placedId;
    CHECK(!hasJunctionNear(project, {22.5, 0.0}));

    REQUIRE(engine->deleteHydraulicEntity(project, midOutId).ok());
    CHECK(project.findEntity(midOutId) == nullptr);
    CHECK(hasJunctionNear(project, {22.5, 0.0}));

    // Delete endpoint zone outlet at (30, 0) -> restores a HydraulicJunction at (30, 0).
    REQUIRE(engine->deleteHydraulicEntity(project, endOutId).ok());
    CHECK(project.findEntity(endOutId) == nullptr);
    CHECK(hasJunctionNear(project, {30.0, 0.0}));
}

// ============================================================================
// AC-M4-COUPLE: Pressure <-> Flow <-> Radius <-> Intensity coupling (DEC-03/05)
// ============================================================================

TEST_CASE("AC-M4-COUPLE: Outlet coupling across Fixed, Variable, Matched, DemandPoint & PC n=0") {
    auto catMgr = createCatalogManager();
    REQUIRE(catMgr != nullptr);
    const CatalogSnapshot refCat = catMgr->createReferenceTestCatalog();

    // 1. Fixed (OUT-LAWN-POPUP + NZ-16-9)
    {
        const auto* out = findOutletCatalog(refCat, "OUT-LAWN-POPUP");
        const auto* nz = findNozzleCatalog(refCat, "NZ-16-9");
        REQUIRE(out != nullptr);
        REQUIRE(nz != nullptr);

        const double H = 21.0;
        const auto st = evaluateOutletFromPressure(*out, nz, H, 360.0);
        REQUIRE(st.ok());
        const double expectedFlow = nz->flowConstant * std::pow(H, nz->flowIndex);
        const double expectedRadius = nz->radiusEqA * std::pow(H, nz->radiusEqB);
        const double expectedIntensity = expectedFlow / (kPi * expectedRadius * expectedRadius);

        CHECK_NEAR(st.value->pressureM, H, 1e-4);
        CHECK_NEAR(st.value->flowLh, expectedFlow, 1e-3);
        CHECK_NEAR(st.value->radiusM, expectedRadius, 1e-4);
        CHECK_NEAR(st.value->intensityMmh, expectedIntensity, 1e-3);
        CHECK(!st.value->pressureOutsideRecommended);

        // Inverse: evaluateOutletFromFlow recovers pressureM.
        const auto inv = evaluateOutletFromFlow(*out, nz, expectedFlow, 360.0, 10.0);
        REQUIRE(inv.ok());
        CHECK_NEAR(inv.value->pressureM, H, 1e-3);

        // Outside [minPressureM, maxPressureM] warns.
        const auto lowSt = evaluateOutletFromPressure(*out, nz, 10.0, 360.0);
        REQUIRE(lowSt.ok());
        CHECK(lowSt.value->pressureOutsideRecommended);
        CHECK(!lowSt.value->warningMessage.empty());

        const auto highSt = evaluateOutletFromPressure(*out, nz, 40.0, 360.0);
        REQUIRE(highSt.ok());
        CHECK(highSt.value->pressureOutsideRecommended);
        CHECK(!highSt.value->warningMessage.empty());
    }

    // 2. Variable: constant flow across arc changes; intensity scales inversely with arc.
    {
        OutletCatalogItem varOut;
        varOut.base.id = "TEST-VAR";
        varOut.arcType = OutletArcType::Variable;
        varOut.defaultPressureM = 20.0;
        varOut.defaultArcDeg = 180.0;

        NozzleCatalogItem varNz;
        varNz.base.id = "TEST-VAR-NZ";
        varNz.arcDeg = 360.0;
        varNz.flowConstant = 200.0;
        varNz.flowIndex = 0.5;
        varNz.radiusEqA = 4.0;
        varNz.radiusEqB = 0.15;
        varNz.minPressureM = 10.0;
        varNz.maxPressureM = 30.0;

        const auto st90 = evaluateOutletFromPressure(varOut, &varNz, 20.0, 90.0);
        const auto st180 = evaluateOutletFromPressure(varOut, &varNz, 20.0, 180.0);
        const auto st360 = evaluateOutletFromPressure(varOut, &varNz, 20.0, 360.0);
        REQUIRE(st90.ok());
        REQUIRE(st180.ok());
        REQUIRE(st360.ok());

        CHECK_NEAR(st90.value->flowLh, st180.value->flowLh, 1e-4);
        CHECK_NEAR(st180.value->flowLh, st360.value->flowLh, 1e-4);
        CHECK_NEAR(st90.value->intensityMmh, 2.0 * st180.value->intensityMmh, 1e-3);
        CHECK_NEAR(st180.value->intensityMmh, 2.0 * st360.value->intensityMmh, 1e-3);
    }

    // 3. Matched (OUT-GARDEN-SPRAY + NZ-10GARDEN): flow proportional to arc; intensity constant.
    {
        const auto* out = findOutletCatalog(refCat, "OUT-GARDEN-SPRAY");
        const auto* nz = findNozzleCatalog(refCat, "NZ-10GARDEN");
        REQUIRE(out != nullptr);
        REQUIRE(nz != nullptr);

        const auto st90 = evaluateOutletFromPressure(*out, nz, 20.0, 90.0);
        const auto st180 = evaluateOutletFromPressure(*out, nz, 20.0, 180.0);
        const auto st360 = evaluateOutletFromPressure(*out, nz, 20.0, 360.0);
        REQUIRE(st90.ok());
        REQUIRE(st180.ok());
        REQUIRE(st360.ok());

        CHECK_NEAR(st90.value->flowLh, 0.25 * st360.value->flowLh, 1e-3);
        CHECK_NEAR(st180.value->flowLh, 0.5 * st360.value->flowLh, 1e-3);
        CHECK_NEAR(st90.value->intensityMmh, st180.value->intensityMmh, 1e-3);
        CHECK_NEAR(st180.value->intensityMmh, st360.value->intensityMmh, 1e-3);
    }

    // 4. DemandPoint: fixed flow, zero radius/intensity, editing flow keeps pressure unchanged.
    {
        OutletCatalogItem dp;
        dp.base.id = "TEST-DP";
        dp.arcType = OutletArcType::DemandPoint;
        dp.defaultPressureM = 20.0;
        dp.defaultFlowLh = 500.0;

        const auto st = evaluateOutletFromPressure(dp, nullptr, 25.0, 360.0);
        REQUIRE(st.ok());
        CHECK_NEAR(st.value->flowLh, 500.0, 1e-4);
        CHECK_NEAR(st.value->radiusM, 0.0, 1e-4);
        CHECK_NEAR(st.value->intensityMmh, 0.0, 1e-4);

        const auto edited = evaluateOutletFromFlow(dp, nullptr, 750.0, 360.0, 22.0);
        REQUIRE(edited.ok());
        CHECK_NEAR(edited.value->flowLh, 750.0, 1e-4);
        CHECK_NEAR(edited.value->pressureM, 22.0, 1e-4);
    }

    // 5. Pressure-compensating nozzle (n = 0, DEC-05):
    // Flow constant across [min, max], pressure outside warns, editing flow keeps pressure.
    {
        OutletCatalogItem pcOut;
        pcOut.base.id = "TEST-PC";
        pcOut.arcType = OutletArcType::Fixed;
        pcOut.defaultPressureM = 20.0;

        NozzleCatalogItem pcNz;
        pcNz.base.id = "TEST-PC-NZ";
        pcNz.arcDeg = 360.0;
        pcNz.flowConstant = 240.0;
        pcNz.flowIndex = 0.0;
        pcNz.radiusEqA = 3.0;
        pcNz.radiusEqB = 0.0;
        pcNz.minPressureM = 10.0;
        pcNz.maxPressureM = 35.0;

        const auto s1 = evaluateOutletFromPressure(pcOut, &pcNz, 12.0, 360.0);
        const auto s2 = evaluateOutletFromPressure(pcOut, &pcNz, 20.0, 360.0);
        const auto s3 = evaluateOutletFromPressure(pcOut, &pcNz, 32.0, 360.0);
        REQUIRE(s1.ok());
        REQUIRE(s2.ok());
        REQUIRE(s3.ok());

        CHECK_NEAR(s1.value->flowLh, 240.0, 1e-4);
        CHECK_NEAR(s2.value->flowLh, 240.0, 1e-4);
        CHECK_NEAR(s3.value->flowLh, 240.0, 1e-4);
        CHECK(!s1.value->pressureOutsideRecommended);
        CHECK(!s2.value->pressureOutsideRecommended);
        CHECK(!s3.value->pressureOutsideRecommended);

        // Outside [min, max] warns.
        const auto sLow = evaluateOutletFromPressure(pcOut, &pcNz, 8.0, 360.0);
        const auto sHigh = evaluateOutletFromPressure(pcOut, &pcNz, 40.0, 360.0);
        REQUIRE(sLow.ok());
        REQUIRE(sHigh.ok());
        CHECK(sLow.value->pressureOutsideRecommended);
        CHECK(!sLow.value->warningMessage.empty());
        CHECK(sHigh.value->pressureOutsideRecommended);
        CHECK(!sHigh.value->warningMessage.empty());

        // DEC-05: editing flow updates demand without altering pressure.
        const auto flowEdit = evaluateOutletFromFlow(pcOut, &pcNz, 300.0, 360.0, 20.0);
        REQUIRE(flowEdit.ok());
        CHECK_NEAR(flowEdit.value->flowLh, 300.0, 1e-4);
        CHECK_NEAR(flowEdit.value->pressureM, 20.0, 1e-4);
    }
}

// ============================================================================
// AC-M4-MACRO: Sprayline, Autohead & ConnectOutlets
// ============================================================================

TEST_CASE("AC-M4-MACRO: Sprayline fixed/even-fit/+120% warning, Autohead polygon, ConnectOutlets") {
    auto engine = createNetworkLayoutEngine();
    auto validator = createProjectValidator();
    REQUIRE(engine != nullptr);
    REQUIRE(validator != nullptr);

    // 1. Sprayline fixed spacing + offset -> discrete Pipes + Outlets
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        SpraylineParams params;
        params.start = {0.0, 0.0};
        params.end = {10.0, 0.0};
        params.catalogPipeId = "PIPE-LDP-L-20";
        params.catalogOutletId = "OUT-GARDEN-SPRAY";
        params.linkedNozzleId = "NZ-10GARDEN";
        params.targetPressureM = 20.0;
        params.arcDeg = 360.0;
        params.outletSpacingM = 2.5;
        params.offsetM = 0.5;
        params.fixedSpacing = true;

        const auto res = engine->placeSprayline(project, params);
        REQUIRE(res.ok());
        CHECK_NEAR(res.value->actualSpacingM, 2.5, kCoordTol);
        CHECK(!res.value->spacingExceeds120PctRadiusWarning);
        REQUIRE(res.value->outletIds.size() >= 3);
        REQUIRE(res.value->pipeIds.size() >= res.value->outletIds.size() - 1);

        // First outlet at offset 0.5 m; consecutive outlets spaced by 2.5 m.
        const auto firstPos = getNodePosition(project, res.value->outletIds.front());
        REQUIRE(firstPos.has_value());
        CHECK_NEAR(firstPos->x, 0.5, kCoordTol);
        CHECK_NEAR(firstPos->y, 0.0, kCoordTol);

        for (std::size_t i = 1; i < res.value->outletIds.size(); ++i) {
            const auto prev = getNodePosition(project, res.value->outletIds[i - 1]);
            const auto cur = getNodePosition(project, res.value->outletIds[i]);
            REQUIRE(prev.has_value());
            REQUIRE(cur.has_value());
            CHECK_NEAR(std::hypot(cur->x - prev->x, cur->y - prev->y), 2.5, kCoordTol);
        }

        // Verify immediate decomposition into discrete Pipe and Outlet entities.
        CHECK_EQ(findEntitiesOfType(project, EntityType::Outlet).size(),
                 res.value->outletIds.size());
        CHECK_EQ(findEntitiesOfType(project, EntityType::Pipe).size(),
                 res.value->pipeIds.size());
    }

    // 2. Sprayline even-fit spacing
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        SpraylineParams params;
        params.start = {0.0, 0.0};
        params.end = {10.0, 0.0};
        params.catalogPipeId = "PIPE-LDP-L-20";
        params.catalogOutletId = "OUT-GARDEN-SPRAY";
        params.linkedNozzleId = "NZ-10GARDEN";
        params.targetPressureM = 20.0;
        params.arcDeg = 360.0;
        params.outletSpacingM = 3.0;
        params.offsetM = 0.0;
        params.fixedSpacing = false;

        const auto res = engine->placeSprayline(project, params);
        REQUIRE(res.ok());
        // SPEC 5.5: k = round((L - s_0) / s) = round(10 / 3) = 3 intervals -> 4 outlets, 3.333 m spacing.
        REQUIRE(res.value->outletIds.size() == static_cast<std::size_t>(4));
        CHECK_NEAR(res.value->actualSpacingM, 10.0 / 3.0, kCoordTol);

        const auto firstPos = getNodePosition(project, res.value->outletIds.front());
        const auto lastPos = getNodePosition(project, res.value->outletIds.back());
        REQUIRE(firstPos.has_value());
        REQUIRE(lastPos.has_value());
        CHECK_NEAR(firstPos->x, 0.0, kCoordTol);
        CHECK_NEAR(lastPos->x, 10.0, kCoordTol);

        const double expectedStep = 10.0 / static_cast<double>(res.value->outletIds.size() - 1);
        CHECK_NEAR(res.value->actualSpacingM, expectedStep, kCoordTol);
        for (std::size_t i = 1; i < res.value->outletIds.size(); ++i) {
            const auto prev = getNodePosition(project, res.value->outletIds[i - 1]);
            const auto cur = getNodePosition(project, res.value->outletIds[i]);
            REQUIRE(prev.has_value());
            REQUIRE(cur.has_value());
            CHECK_NEAR(std::hypot(cur->x - prev->x, cur->y - prev->y), expectedStep, kCoordTol);
        }
    }

    // 3. Sprayline > 120% radius warning (NZ-10GARDEN @ 20 m has R ~ 3.5 m, 120% ~ 4.2 m)
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        SpraylineParams params;
        params.start = {0.0, 0.0};
        params.end = {12.0, 0.0};
        params.catalogPipeId = "PIPE-LDP-L-20";
        params.catalogOutletId = "OUT-GARDEN-SPRAY";
        params.linkedNozzleId = "NZ-10GARDEN";
        params.targetPressureM = 20.0;
        params.arcDeg = 360.0;
        params.outletSpacingM = 6.0;
        params.offsetM = 0.0;
        params.fixedSpacing = true;

        const auto res = engine->placeSprayline(project, params);
        REQUIRE(res.ok());
        CHECK(res.value->spacingExceeds120PctRadiusWarning);
        CHECK(!res.value->warningMessage.empty());
    }

    // 4. Autohead irregular polygon fill within 40%-60% overlap
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        const auto* outCat = findOutletCatalog(project.catalog, "OUT-GARDEN-SPRAY");
        const auto* nzCat = findNozzleCatalog(project.catalog, "NZ-10GARDEN");
        REQUIRE(outCat != nullptr);
        REQUIRE(nzCat != nullptr);
        const auto coupling = evaluateOutletFromPressure(*outCat, nzCat, 20.0, 360.0);
        REQUIRE(coupling.ok());
        const double radiusM = coupling.value->radiusM;

        AutoheadParams params;
        // Irregular L-shaped polygon
        params.polygon = {
            {0.0, 0.0}, {12.0, 0.0}, {12.0, 6.0},
            {7.0, 6.0}, {7.0, 10.0}, {0.0, 10.0}
        };
        params.catalogOutletId = "OUT-GARDEN-SPRAY";
        params.linkedNozzleId = "NZ-10GARDEN";
        params.targetPressureM = 20.0;
        params.minOverlapPct = 40.0;
        params.maxOverlapPct = 60.0;
        params.autoCreateWettedRadius = true;

        const auto res = engine->placeAutohead(project, params);
        REQUIRE(res.ok());
        CHECK(!res.value->outletIds.empty());
        // For 40%-60% diameter overlap: spacing in [0.8 * R, 1.2 * R].
        CHECK(res.value->chosenSpacingM >= 0.8 * radiusM - kCoordTol);
        CHECK(res.value->chosenSpacingM <= 1.2 * radiusM + kCoordTol);
        CHECK(!res.value->summary.empty());

        for (const EntityId oid : res.value->outletIds) {
            const auto pos = getNodePosition(project, oid);
            REQUIRE(pos.has_value());
            CHECK(pos->x >= -kCoordTol && pos->x <= 12.0 + kCoordTol);
            CHECK(pos->y >= -kCoordTol && pos->y <= 10.0 + kCoordTol);
        }
    }

    // 5. ConnectOutlets: direct snap, stub pipe, out-of-range skip
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        PipeEntity pipeProto;
        pipeProto.catalogPipeId = "PIPE-LDP-L-20";
        pipeProto.computerSized = true;
        const auto pipeRes = engine->placePipeSegment(project, {0.0, 0.0}, {20.0, 0.0}, pipeProto);
        REQUIRE(pipeRes.ok());

        PlacementOptions placeOnly;
        placeOnly.snapBehavior = DefaultSnapBehavior::Place;
        placeOnly.snapToleranceM = 0.25;

        const auto addUnconnected = [&](const Point2D& pt) -> EntityId {
            OutletEntity o;
            o.position = pt;
            o.catalogOutletId = "OUT-GARDEN-SPRAY";
            o.linkedNozzleId = "NZ-10GARDEN";
            o.targetPressureM = 20.0;
            o.arcDeg = 360.0;
            const auto res = engine->placeOutlet(project, o, placeOnly);
            REQUIRE(res.ok());
            return res.value->placedId;
        };

        const EntityId snapId = addUnconnected({5.0, 0.1});    // <= 0.25 m -> direct snap
        const EntityId stubId = addUnconnected({10.0, 2.0});   // <= 5.0 m -> stub pipe
        const EntityId farId = addUnconnected({15.0, 12.0});   // > 5.0 m -> skipped

        ConnectOutletsParams params;
        params.maxConnectingPipeLengthM = 5.0;
        params.matchNearestPipe = true;
        params.fallbackPipeId = "PIPE-LDP-L-20";
        params.computerSized = true;
        params.snapToleranceM = 0.25;

        const auto res = engine->connectUnconnectedOutlets(project, params);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->snappedDirectlyCount, 1);
        CHECK_EQ(res.value->connectedCount, 1);  // Stub-pipe connections (mutually exclusive with direct snaps)
        CHECK_EQ(res.value->skippedOutOfRangeCount, 1);
        CHECK(!res.value->createdPipeIds.empty());

        const auto connectedFromStub = engine->selectConnected(project, stubId);
        CHECK(containsId(connectedFromStub, snapId));
        CHECK(containsId(connectedFromStub, stubId));
        CHECK(!containsId(connectedFromStub, farId));
    }
}

// ============================================================================
// AC-M4-CONV: DEC-18 singleton Water Supply conversion
// ============================================================================

TEST_CASE("AC-M4-CONV: Singleton Water Supply conversion from Point/Symbol/Circle (reject Line/Text & duplicate)") {
    auto engine = createNetworkLayoutEngine();
    auto validator = createProjectValidator();
    REQUIRE(engine != nullptr);
    REQUIRE(validator != nullptr);

    WaterSupplyEntity wsProto;
    wsProto.name = "Converted Supply";
    wsProto.headM = 30.0;
    wsProto.staticHeadM = 32.0;
    wsProto.maxFlowLs = 1.0;

    // Point -> WS succeeds; Line & Text rejected; subsequent Symbol/Circle rejected while WS exists.
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        const EntityId ptId = project.addEntity(makePointEntity({3.0, 4.0}));
        const EntityId symId = project.addEntity(makeSymbolEntity({5.0, 6.0}, "HYDRANT"));
        const EntityId cirId = project.addEntity(makeCircleCenterRadius({7.0, 8.0}, 0.5));
        const EntityId lineId = project.addEntity(makeSingleLine({0.0, 0.0}, {5.0, 0.0}));
        const EntityId textId = project.addEntity(makeTextEntity({1.0, 2.0}, "Note"));

        CHECK(!engine->convertGeometryToWaterSupply(project, lineId, wsProto).ok());
        CHECK(!engine->convertGeometryToWaterSupply(project, textId, wsProto).ok());
        CHECK_EQ(findEntitiesOfType(project, EntityType::WaterSupply).size(),
                 static_cast<std::size_t>(0));

        const auto convPt = engine->convertGeometryToWaterSupply(project, ptId, wsProto);
        REQUIRE(convPt.ok());
        const auto* ws = std::get_if<WaterSupplyEntity>(project.findEntity(*convPt.value));
        REQUIRE(ws != nullptr);
        CHECK_NEAR(ws->position.x, 3.0, kCoordTol);
        CHECK_NEAR(ws->position.y, 4.0, kCoordTol);
        CHECK_NEAR(ws->headM, 30.0, kCoordTol);
        CHECK_EQ(project.findEntity(ptId), nullptr);
        CHECK_EQ(findEntitiesOfType(project, EntityType::WaterSupply).size(),
                 static_cast<std::size_t>(1));

        // Second conversion must be rejected while a WaterSupply already exists.
        CHECK(!engine->convertGeometryToWaterSupply(project, symId, wsProto).ok());
        CHECK(!engine->convertGeometryToWaterSupply(project, cirId, wsProto).ok());
        CHECK_EQ(findEntitiesOfType(project, EntityType::WaterSupply).size(),
                 static_cast<std::size_t>(1));
        CHECK(validator->validateProject(project).isValid());
    }

    // Symbol -> WS succeeds when no supply exists.
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        const EntityId symId = project.addEntity(makeSymbolEntity({5.0, 6.0}, "VALVEBOX"));
        const auto convSym = engine->convertGeometryToWaterSupply(project, symId, wsProto);
        REQUIRE(convSym.ok());
        const auto* ws = std::get_if<WaterSupplyEntity>(project.findEntity(*convSym.value));
        REQUIRE(ws != nullptr);
        CHECK_NEAR(ws->position.x, 5.0, kCoordTol);
        CHECK_NEAR(ws->position.y, 6.0, kCoordTol);
        CHECK_EQ(project.findEntity(symId), nullptr);
    }

    // Circle -> WS succeeds when no supply exists (uses circle center).
    {
        Project project = makeSeededProject(UnitPreset::Metric);
        const EntityId cirId = project.addEntity(makeCircleCenterRadius({7.0, 8.0}, 0.5));
        const auto convCir = engine->convertGeometryToWaterSupply(project, cirId, wsProto);
        REQUIRE(convCir.ok());
        const auto* ws = std::get_if<WaterSupplyEntity>(project.findEntity(*convCir.value));
        REQUIRE(ws != nullptr);
        CHECK_NEAR(ws->position.x, 7.0, kCoordTol);
        CHECK_NEAR(ws->position.y, 8.0, kCoordTol);
        CHECK_EQ(project.findEntity(cirId), nullptr);
    }
}

// ============================================================================
// AC-M4-ELEC: Electrical placement (<= 4 wire cap) & .irrproj round-trip
// ============================================================================

TEST_CASE("AC-M4-ELEC: Electrical placement, ElectricalJunction <= 4 wire cap & .irrproj round-trip") {
    auto engine = createNetworkLayoutEngine();
    auto validator = createProjectValidator();
    auto repo = createProjectRepository();
    REQUIRE(engine != nullptr);
    REQUIRE(validator != nullptr);
    REQUIRE(repo != nullptr);

    Project project = makeSeededProject(UnitPreset::Metric);

    // Seed electrical catalog entries (not included in Reference Test Catalog).
    {
        ControllerCatalogItem ctrl;
        ctrl.base.id = "CTRL-8";
        ctrl.base.description = "8-Station Controller";
        ctrl.base.supplierCode = "REF1";
        ctrl.base.usageCode = "Y";
        ctrl.stationCount = 8;
        project.catalog.controllers.push_back(ctrl);

        LightCatalogItem light;
        light.base.id = "LT-12V";
        light.base.description = "12V Path Light";
        light.base.supplierCode = "REF1";
        light.base.usageCode = "Y";
        light.ratingW = 5.0;
        light.nominalVoltageV = 12.0;
        project.catalog.lights.push_back(light);

        OtherElectricCatalogItem oe;
        oe.base.id = "OE-SEN";
        oe.base.description = "Rain Sensor";
        oe.base.supplierCode = "REF1";
        oe.base.usageCode = "Y";
        oe.ratingW = 2.0;
        oe.voltageV = 24.0;
        project.catalog.otherElectrics.push_back(oe);

        WireCatalogItem wire;
        wire.base.id = "WR-18G";
        wire.base.description = "18 AWG Direct Burial Wire";
        wire.base.supplierCode = "REF1";
        wire.base.usageCode = "Y";
        wire.wireType = "18G";
        wire.nominalSize = 1.0;
        wire.voltageRating = 30.0;
        project.catalog.wires.push_back(wire);
    }

    ControllerEntity ctrlEnt;
    ctrlEnt.position = {0.0, 0.0};
    ctrlEnt.catalogControllerId = "CTRL-8";
    ctrlEnt.name = "Controller A";
    REQUIRE(engine->placeElectricalNode(project, ctrlEnt).ok());

    ElectricalJunctionEntity ejEnt;
    ejEnt.position = {5.0, 0.0};
    REQUIRE(engine->placeElectricalNode(project, ejEnt).ok());

    LightEntity lt1;
    lt1.position = {10.0, 0.0};
    lt1.catalogLightId = "LT-12V";
    REQUIRE(engine->placeElectricalNode(project, lt1).ok());

    LightEntity lt2;
    lt2.position = {5.0, 5.0};
    lt2.catalogLightId = "LT-12V";
    REQUIRE(engine->placeElectricalNode(project, lt2).ok());

    MiscElectricalEntity meEnt;
    meEnt.position = {5.0, -5.0};
    meEnt.catalogItemId = "OE-SEN";
    REQUIRE(engine->placeElectricalNode(project, meEnt).ok());

    LightEntity lt3;
    lt3.position = {2.0, 4.0};
    lt3.catalogLightId = "LT-12V";
    REQUIRE(engine->placeElectricalNode(project, lt3).ok());

    // First 4 wires connected to ElectricalJunction (5, 0) succeed.
    REQUIRE(engine->placeWireSegment(project, {0.0, 0.0}, {5.0, 0.0}, "WR-18G").ok());
    REQUIRE(engine->placeWireSegment(project, {5.0, 0.0}, {10.0, 0.0}, "WR-18G").ok());
    REQUIRE(engine->placeWireSegment(project, {5.0, 0.0}, {5.0, 5.0}, "WR-18G").ok());
    REQUIRE(engine->placeWireSegment(project, {5.0, 0.0}, {5.0, -5.0}, "WR-18G").ok());
    CHECK_EQ(findEntitiesOfType(project, EntityType::Wire).size(),
             static_cast<std::size_t>(4));

    // 5th wire connected to the same ElectricalJunction must be rejected (<= 4 wire cap).
    const auto wire5Res = engine->placeWireSegment(project, {5.0, 0.0}, {2.0, 4.0}, "WR-18G");
    CHECK(!wire5Res.ok());
    CHECK(wire5Res.error == ErrorCode::LimitExceeded ||
          wire5Res.error == ErrorCode::TopologicalViolation);
    CHECK_EQ(findEntitiesOfType(project, EntityType::Wire).size(),
             static_cast<std::size_t>(4));

    // Round-trip .irrproj preserves all electrical nodes and wires identically.
    ScopedTempDir tmp("elec");
    const fs::path filePath = tmp.path() / "elec_m4.irrproj";
    REQUIRE(repo->saveToFile(project, filePath).ok());
    const auto loaded = repo->loadFromFile(filePath);
    REQUIRE(loaded.ok());
    CHECK(*loaded.value == project);
}
