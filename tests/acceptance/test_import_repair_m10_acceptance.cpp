#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/project_maintenance.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;
namespace fs = std::filesystem;

namespace {

// Valid minimal 1x1 RGB PNG (signature + IHDR + IDAT + IEND with valid CRCs).
constexpr std::array<std::uint8_t, 69> kMinimalPng1x1 = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
    0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
    0x08, 0x02, 0x00, 0x00, 0x00, 0x90, 0x77, 0x53,
    0xDE, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41,
    0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0x00,
    0x00, 0x03, 0x01, 0x01, 0x00, 0xC9, 0xFE, 0x92,
    0xEF, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E,
    0x44, 0xAE, 0x42, 0x60, 0x82
};

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("irrigation_m10_" + tag + "_" + std::to_string(stamp));
        fs::create_directories(path_);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        for (const auto& entry : fs::recursive_directory_iterator(path_, ec)) {
            if (!ec) {
                std::error_code permEc;
                fs::permissions(entry.path(),
                                fs::perms::owner_write | fs::perms::group_write |
                                    fs::perms::others_write,
                                fs::perm_options::add, permEc);
            }
        }
        fs::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    [[nodiscard]] const fs::path& path() const noexcept { return path_; }

private:
    fs::path path_;
};

class ScopedReadOnlyGuard {
public:
    explicit ScopedReadOnlyGuard(fs::path filePath) : path_(std::move(filePath)) {
        std::error_code ec;
        fs::permissions(path_,
                        fs::perms::owner_write | fs::perms::group_write |
                            fs::perms::others_write,
                        fs::perm_options::remove, ec);
    }

    ~ScopedReadOnlyGuard() {
        std::error_code ec;
        fs::permissions(path_,
                        fs::perms::owner_write | fs::perms::group_write |
                            fs::perms::others_write,
                        fs::perm_options::add, ec);
    }

    ScopedReadOnlyGuard(const ScopedReadOnlyGuard&) = delete;
    ScopedReadOnlyGuard& operator=(const ScopedReadOnlyGuard&) = delete;

private:
    fs::path path_;
};

void writeTextFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
    REQUIRE(out.good());
}

void writeBinaryFile(const fs::path& path, const std::uint8_t* data, std::size_t size) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    out.close();
    REQUIRE(out.good());
}

[[nodiscard]] std::vector<std::uint8_t> readBinaryFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.is_open());
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

[[nodiscard]] bool pointsNear(const Point2D& a, const Point2D& b, double tol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol;
}

[[nodiscard]] bool segmentMatchesUnordered(const Point2D& a1,
                                           const Point2D& a2,
                                           const Point2D& b1,
                                           const Point2D& b2,
                                           double tol) {
    return (pointsNear(a1, b1, tol) && pointsNear(a2, b2, tol)) ||
           (pointsNear(a1, b2, tol) && pointsNear(a2, b1, tol));
}

void ensureUserLayer(Project& project, const std::string& name) {
    const auto it = std::find_if(project.layers.begin(), project.layers.end(),
                                 [&](const Layer& layer) { return layer.name == name; });
    if (it == project.layers.end()) {
        Layer layer;
        layer.name = name;
        layer.isBuiltIn = false;
        layer.show = true;
        layer.print = true;
        layer.color = {80, 120, 160, 255};
        project.layers.push_back(layer);
    }
}

[[nodiscard]] std::optional<Point2D> entityNodePosition(const EntityVariant& entity) {
    if (const auto* ws = std::get_if<WaterSupplyEntity>(&entity)) {
        return ws->position;
    }
    if (const auto* cv = std::get_if<ControlValveEntity>(&entity)) {
        return cv->position;
    }
    if (const auto* o = std::get_if<OutletEntity>(&entity)) {
        return o->position;
    }
    if (const auto* p = std::get_if<PumpEntity>(&entity)) {
        return p->position;
    }
    if (const auto* m = std::get_if<MiscHydraulicEntity>(&entity)) {
        return m->position;
    }
    if (const auto* j = std::get_if<HydraulicJunctionEntity>(&entity)) {
        return j->position;
    }
    return std::nullopt;
}

struct CorruptedAt01 {
    Project project;
    EntityId duplicatePipeId = kInvalidEntityId;
    EntityId orphanJunctionId = kInvalidEntityId;
    EntityId zeroLengthPipeId = kInvalidEntityId;
    EntityId brokenPipeId = kInvalidEntityId;
    EntityId driftedJunctionId = kInvalidEntityId;
    EntityId outletId = kInvalidEntityId;
    EntityId zonePipeId = kInvalidEntityId;
};

[[nodiscard]] CorruptedAt01 makeCorruptedAt01Project() {
    CorruptedAt01 c;
    auto at01 = makeAt01SingleOutletProject(UnitPreset::Metric);
    c.project = std::move(at01.project);
    c.outletId = at01.outletId;
    c.zonePipeId = at01.zonePipeId;

    // 1. Duplicate parallel pipe between water supply and control valve.
    PipeEntity dupPipe;
    dupPipe.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    dupPipe.startNodeId = at01.waterSupplyId;
    dupPipe.endNodeId = at01.controlValveId;
    dupPipe.computerSized = true;
    dupPipe.networkRole = PipeNetworkRole::Mainline;
    c.duplicatePipeId = c.project.addEntity(dupPipe);

    // 2. Orphan non-permanent junction with zero connected pipes.
    HydraulicJunctionEntity orphan;
    orphan.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    orphan.position = {50.0, 50.0};
    orphan.permanent = false;
    c.orphanJunctionId = c.project.addEntity(orphan);

    // 3. Zero-length pipe (startNodeId == endNodeId on a permanent junction).
    HydraulicJunctionEntity permJunc;
    permJunc.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    permJunc.position = {25.0, 25.0};
    permJunc.permanent = true;
    const EntityId permJuncId = c.project.addEntity(permJunc);

    PipeEntity zeroPipe;
    zeroPipe.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    zeroPipe.startNodeId = permJuncId;
    zeroPipe.endNodeId = permJuncId;
    zeroPipe.computerSized = true;
    zeroPipe.networkRole = PipeNetworkRole::Zone;
    c.zeroLengthPipeId = c.project.addEntity(zeroPipe);

    // 4. Broken pipe link referencing a non-existent entity UID.
    PipeEntity brokenPipe;
    brokenPipe.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    brokenPipe.startNodeId = at01.controlValveId;
    brokenPipe.endNodeId = 99999;
    brokenPipe.computerSized = true;
    brokenPipe.networkRole = PipeNetworkRole::Zone;
    c.brokenPipeId = c.project.addEntity(brokenPipe);

    // 5. Drifted pipe endpoint (0.0224 m <= 0.05 m from outlet at (30.0, 0.0)).
    HydraulicJunctionEntity drifted;
    drifted.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    drifted.position = {30.02, 0.01};
    drifted.permanent = false;
    c.driftedJunctionId = c.project.addEntity(drifted);

    auto* zonePipeVar = c.project.findEntityMutable(at01.zonePipeId);
    REQUIRE(zonePipeVar != nullptr);
    auto* zonePipe = std::get_if<PipeEntity>(zonePipeVar);
    REQUIRE(zonePipe != nullptr);
    zonePipe->endNodeId = c.driftedJunctionId;

    return c;
}

[[nodiscard]] std::uint32_t readBigEndianU32(const std::vector<std::uint8_t>& buf,
                                             std::size_t offset) {
    return (static_cast<std::uint32_t>(buf[offset]) << 24) |
           (static_cast<std::uint32_t>(buf[offset + 1]) << 16) |
           (static_cast<std::uint32_t>(buf[offset + 2]) << 8) |
           static_cast<std::uint32_t>(buf[offset + 3]);
}

[[nodiscard]] std::string makeMinimalDxfForConversion() {
    return
        "0\nSECTION\n2\nHEADER\n"
        "9\n$ACADVER\n1\nAC1009\n"
        "0\nENDSEC\n"
        "0\nSECTION\n2\nBLOCKS\n"
        "0\nBLOCK\n8\n0\n2\nSPRINKLER\n70\n0\n10\n0.0\n20\n0.0\n30\n0.0\n"
        "0\nCIRCLE\n8\n0\n10\n0.0\n20\n0.0\n30\n0.0\n40\n0.25\n"
        "0\nENDBLK\n"
        "0\nENDSEC\n"
        "0\nSECTION\n2\nENTITIES\n"
        "0\nLINE\n8\nDESIGN\n10\n0.0\n20\n0.0\n30\n0.0\n11\n10.0\n21\n0.0\n31\n0.0\n"
        "0\nLINE\n8\nDESIGN\n10\n10.0\n20\n0.0\n30\n0.0\n11\n20.0\n21\n0.0\n31\n0.0\n"
        "0\nLINE\n8\nDESIGN\n10\n10.0\n20\n0.0\n30\n0.0\n11\n10.0\n21\n10.0\n31\n0.0\n"
        "0\nINSERT\n8\nSPRINKLERS\n2\nSPRINKLER\n10\n20.0\n20\n0.0\n30\n0.0\n"
        "0\nINSERT\n8\nSPRINKLERS\n2\nSPRINKLER\n10\n10.0\n20\n10.0\n30\n0.0\n"
        "0\nENDSEC\n"
        "0\nEOF\n";
}

}  // namespace

TEST_CASE("AC-M10-DXF: Feet round-trip, geometry conversion, and DWG stub") {
    ScopedTempDir tmp("dxf");
    auto engine = createCadImportExportEngine();
    REQUIRE(engine != nullptr);

    // 1. Export project with lines, contour, and symbol in Feet, then re-import in Feet.
    Project src = makeEmptyProject(UnitPreset::Metric);
    const std::string surveyLayer = "SITE_SURVEY";
    ensureUserLayer(src, surveyLayer);
    const std::string elevLayer = builtInLayerName(BuiltInLayerId::Elevations);

    const Point2D lineStart{0.0, 0.0};
    const Point2D lineEnd{100.0 * kFeetToMeters, 0.0};  // 30.48 m
    const Point2D symPos{50.0 * kFeetToMeters, 25.0 * kFeetToMeters};  // (15.24, 7.62) m
    const double contourHeightM = 40.0 * kFeetToMeters;  // 12.192 m
    const std::vector<Point2D> contourPts = {
        {0.0, 10.0 * kFeetToMeters},
        {50.0 * kFeetToMeters, 10.0 * kFeetToMeters},
        {100.0 * kFeetToMeters, 20.0 * kFeetToMeters},
    };

    {
        GeometricPrimitiveEntity line;
        line.base.layer = surveyLayer;
        line.kind = GeometricPrimitiveKind::SingleLine;
        line.points = {lineStart, lineEnd};
        src.addEntity(line);
    }
    {
        ContourEntity contour;
        contour.base.layer = elevLayer;
        contour.vertices = contourPts;
        contour.heightM = contourHeightM;
        src.addEntity(contour);
    }
    {
        GeometricPrimitiveEntity sym;
        sym.base.layer = surveyLayer;
        sym.kind = GeometricPrimitiveKind::Symbol;
        sym.points = {symPos};
        sym.styleName = "TREE";
        src.addEntity(sym);
    }

    const fs::path dxfPath = tmp.path() / "roundtrip_feet.dxf";
    VectorExportOptions exportOpts;
    exportOpts.format = VectorFileFormat::Dxf;
    exportOpts.targetUnit = LengthUnit::Foot;
    exportOpts.visibleLayersOnly = false;

    const Status exportStatus = engine->exportVectorFile(src, dxfPath, exportOpts);
    REQUIRE(exportStatus.ok());
    REQUIRE(fs::exists(dxfPath));
    CHECK(fs::file_size(dxfPath) > 0);

    // Re-import in Feet as regular geometry (check scaling, layers, symbol).
    Project dst = makeEmptyProject(UnitPreset::Metric);
    ImportExportSettings importOpts;
    importOpts.sourceUnit = LengthUnit::Foot;
    importOpts.importAsContours = false;

    const auto importRes = engine->importVectorFile(dst, dxfPath, importOpts);
    REQUIRE(importRes.ok());
    CHECK_EQ(importRes.value->detectedFormat, VectorFileFormat::Dxf);
    CHECK(importRes.value->entitiesImported >= 3);

    bool foundLine = false;
    bool foundSymbol = false;
    for (const auto& [id, ent] : dst.entities) {
        (void)id;
        if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
            if ((g->kind == GeometricPrimitiveKind::SingleLine ||
                 g->kind == GeometricPrimitiveKind::Polyline) &&
                g->points.size() == 2 &&
                segmentMatchesUnordered(g->points[0], g->points[1], lineStart, lineEnd, 1e-3)) {
                foundLine = true;
                CHECK_EQ(g->base.layer, surveyLayer);
            } else if ((g->kind == GeometricPrimitiveKind::Symbol ||
                        g->kind == GeometricPrimitiveKind::Point) &&
                       !g->points.empty() && pointsNear(g->points[0], symPos, 1e-3)) {
                foundSymbol = true;
                CHECK_EQ(g->base.layer, surveyLayer);
            }
        }
    }
    CHECK(foundLine);
    CHECK(foundSymbol);

    // Re-import in Feet with importAsContours = true to verify contour height extraction.
    Project dstContours = makeEmptyProject(UnitPreset::Metric);
    ImportExportSettings contourOpts;
    contourOpts.sourceUnit = LengthUnit::Foot;
    contourOpts.importAsContours = true;

    const auto contourRes = engine->importVectorFile(dstContours, dxfPath, contourOpts);
    REQUIRE(contourRes.ok());
    CHECK(contourRes.value->contoursCreated >= 1);

    bool foundContourWithHeight = false;
    for (const auto& [id, ent] : dstContours.entities) {
        (void)id;
        if (const auto* c = std::get_if<ContourEntity>(&ent)) {
            if (c->vertices.size() == contourPts.size() &&
                std::fabs(c->heightM - contourHeightM) <= 1e-3 &&
                pointsNear(c->vertices[0], contourPts[0], 1e-3) &&
                pointsNear(c->vertices[1], contourPts[1], 1e-3) &&
                pointsNear(c->vertices[2], contourPts[2], 1e-3)) {
                foundContourWithHeight = true;
            }
        }
    }
    CHECK(foundContourWithHeight);

    // 2. Import DXF with lines & point symbols, then convertLinesToPipes + convertSymbolsToOutlets.
    const fs::path convDxfPath = tmp.path() / "layout_convert.dxf";
    writeTextFile(convDxfPath, makeMinimalDxfForConversion());

    Project convProj = makeEmptyProject(UnitPreset::Metric);
    convProj.catalog = makeReferenceTestCatalog();
    ImportExportSettings convImportOpts;
    convImportOpts.sourceUnit = LengthUnit::Meter;
    convImportOpts.importAsContours = false;

    const auto convImport = engine->importVectorFile(convProj, convDxfPath, convImportOpts);
    REQUIRE(convImport.ok());
    CHECK_EQ(convImport.value->detectedFormat, VectorFileFormat::Dxf);

    std::vector<EntityId> lineIds;
    std::vector<EntityId> symbolIds;
    for (EntityId eid : convImport.value->createdEntityIds) {
        const auto* ent = convProj.findEntity(eid);
        REQUIRE(ent != nullptr);
        if (const auto* g = std::get_if<GeometricPrimitiveEntity>(ent)) {
            if (g->kind == GeometricPrimitiveKind::SingleLine ||
                g->kind == GeometricPrimitiveKind::Polyline) {
                lineIds.push_back(eid);
            } else if (g->kind == GeometricPrimitiveKind::Symbol ||
                       g->kind == GeometricPrimitiveKind::Point) {
                symbolIds.push_back(eid);
            }
        }
    }
    REQUIRE(lineIds.size() == 3);
    REQUIRE(symbolIds.size() == 2);

    GeometryConversionOptions convOpts;
    convOpts.snapToleranceM = 0.25;
    convOpts.catalogPipeId = "pipe_pvc_z_20";
    convOpts.pipeComputerSized = true;
    convOpts.catalogOutletId = "outlet_garden_spray";
    convOpts.linkedNozzleId = "nozzle_10_garden";
    convOpts.riserId = "riser_flex_swing_15";
    convOpts.outletTargetPressureM = 20.0;
    convOpts.outletArcDeg = 360.0;

    const auto pipeConv = engine->convertLinesToPipes(convProj, lineIds, convOpts);
    REQUIRE(pipeConv.ok());
    CHECK_EQ(pipeConv.value->convertedCount, 3);
    CHECK_EQ(pipeConv.value->skippedCount, 0);

    const auto outletConv = engine->convertSymbolsToOutlets(convProj, symbolIds, convOpts);
    REQUIRE(outletConv.ok());
    CHECK_EQ(outletConv.value->convertedCount, 2);
    CHECK_EQ(outletConv.value->skippedCount, 0);

    int pipeCount = 0;
    int outletCount = 0;
    std::map<EntityId, int> nodeDegree;
    for (const auto& [id, ent] : convProj.entities) {
        (void)id;
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            ++pipeCount;
            CHECK(p->startNodeId != kInvalidEntityId);
            CHECK(p->endNodeId != kInvalidEntityId);
            CHECK(p->startNodeId != p->endNodeId);
            CHECK(convProj.findEntity(p->startNodeId) != nullptr);
            CHECK(convProj.findEntity(p->endNodeId) != nullptr);
            ++nodeDegree[p->startNodeId];
            ++nodeDegree[p->endNodeId];
        } else if (std::holds_alternative<OutletEntity>(ent)) {
            ++outletCount;
        }
    }
    CHECK_EQ(pipeCount, 3);
    CHECK_EQ(outletCount, 2);

    // Every outlet must be connected to at least one pipe, and the tee at (10,0) has degree 3.
    int teeDegree3Count = 0;
    for (const auto& [id, ent] : convProj.entities) {
        if (std::holds_alternative<OutletEntity>(ent)) {
            CHECK(nodeDegree[id] >= 1);
        }
        if (nodeDegree[id] == 3) {
            const auto pos = entityNodePosition(ent);
            CHECK(pos.has_value());
            if (pos.has_value()) {
                CHECK(pointsNear(*pos, {10.0, 0.0}, 1e-3));
            }
            ++teeDegree3Count;
        }
    }
    CHECK_EQ(teeDegree3Count, 1);

    // 3. Format detection.
    CHECK_EQ(detectVectorFormat("site_plan.dwg"), VectorFileFormat::Dwg);
    CHECK_EQ(detectVectorFormat("SITE_PLAN.DWG"), VectorFileFormat::Dwg);
    CHECK_EQ(detectVectorFormat("plan.dxf"), VectorFileFormat::Dxf);
    CHECK_EQ(detectVectorFormat("parcels.shp"), VectorFileFormat::Shp);
    CHECK_EQ(detectVectorFormat("layer.mif"), VectorFileFormat::Mif);
    CHECK_EQ(detectVectorFormat("points.csv"), VectorFileFormat::Csv);
    CHECK_EQ(detectVectorFormat("survey.xyz"), VectorFileFormat::Xyz);

    // 4. AC-M10-DWG: Real external-CAD binary DWG fixtures + per-entity unsupported warnings.
    const fs::path dwgDir = fs::path(IRRIGATION_TESTDATA_DIR) / "dwg";
    for (const char* name : {"sample_2000.dwg", "sample_2018.dwg", "external_mixed_2000.dwg"}) {
        const fs::path fixturePath = dwgDir / name;
        REQUIRE(fs::exists(fixturePath));
        Project extProj = makeEmptyProject(UnitPreset::Metric);
        const auto extRes = engine->importVectorFile(extProj, fixturePath, ImportExportSettings{});
        REQUIRE(extRes.ok());
        CHECK_EQ(extRes.value->detectedFormat, VectorFileFormat::Dwg);
        CHECK(extRes.value->entitiesImported >= 1);
    }

    // Verify external mixed DWG emits individual Warning diagnostics for unsupported entities.
    {
        Project mixedProj = makeEmptyProject(UnitPreset::Metric);
        const auto mixedRes = engine->importVectorFile(
            mixedProj, dwgDir / "external_mixed_2000.dwg", ImportExportSettings{});
        REQUIRE(mixedRes.ok());
        bool sawUnsupportedWarning = false;
        for (const auto& d : mixedRes.value->diagnostics) {
            if (d.severity == DiagnosticSeverity::Warning &&
                d.message.find("Unsupported DWG entity '") != std::string::npos &&
                d.message.find("handle 0x") != std::string::npos) {
                sawUnsupportedWarning = true;
                break;
            }
        }
        CHECK(sawUnsupportedWarning);
    }

    // 5. Binary DWG export -> re-import semantic round-trip (R2000 AC1015).
    const fs::path dwgOutPath = tmp.path() / "out_roundtrip.dwg";
    VectorExportOptions dwgExportOpts;
    dwgExportOpts.format = VectorFileFormat::Dwg;
    dwgExportOpts.targetUnit = LengthUnit::Meter;
    const Status dwgExportRes = engine->exportVectorFile(src, dwgOutPath, dwgExportOpts);
    REQUIRE(dwgExportRes.ok());

    Project dwgReimp = makeEmptyProject(UnitPreset::Metric);
    const auto dwgReimpRes = engine->importVectorFile(dwgReimp, dwgOutPath, ImportExportSettings{});
    REQUIRE(dwgReimpRes.ok());
    CHECK_EQ(dwgReimpRes.value->detectedFormat, VectorFileFormat::Dwg);
    CHECK(dwgReimpRes.value->entitiesImported >= 1);

    // 6. ASCII MIF export -> re-import round-trip.
    const fs::path mifOutPath = tmp.path() / "out_roundtrip.mif";
    VectorExportOptions mifExportOpts;
    mifExportOpts.format = VectorFileFormat::Mif;
    mifExportOpts.targetUnit = LengthUnit::Meter;
    REQUIRE(engine->exportVectorFile(src, mifOutPath, mifExportOpts).ok());
    Project mifReimp = makeEmptyProject(UnitPreset::Metric);
    const auto mifReimpRes = engine->importVectorFile(mifReimp, mifOutPath, ImportExportSettings{});
    REQUIRE(mifReimpRes.ok());
    CHECK_EQ(mifReimpRes.value->detectedFormat, VectorFileFormat::Mif);
    CHECK(mifReimpRes.value->entitiesImported >= 1);
}

TEST_CASE("AC-M10-SHP-CSV: SHP round-trip, UTM projection, CSV contours, and MIF import") {
    ScopedTempDir tmp("shp_csv");
    auto engine = createCadImportExportEngine();
    REQUIRE(engine != nullptr);

    // 1. Binary SHP/DBF Polyline (Contour) round-trip.
    {
        Project src = makeEmptyProject(UnitPreset::Metric);
        const std::string elevLayer = builtInLayerName(BuiltInLayerId::Elevations);

        ContourEntity c1;
        c1.base.layer = elevLayer;
        c1.vertices = {{10.0, 20.0}, {30.0, 20.0}, {30.0, 40.0}};
        c1.heightM = 15.25;
        src.addEntity(c1);

        ContourEntity c2;
        c2.base.layer = elevLayer;
        c2.vertices = {{0.0, 0.0}, {25.0, 5.0}};
        c2.heightM = 22.75;
        src.addEntity(c2);

        const fs::path shpPath = tmp.path() / "contours.shp";
        const fs::path dbfPath = tmp.path() / "contours.dbf";
        VectorExportOptions opts;
        opts.format = VectorFileFormat::Shp;
        opts.targetUnit = LengthUnit::Meter;
        opts.visibleLayersOnly = false;

        const Status exp = engine->exportVectorFile(src, shpPath, opts);
        REQUIRE(exp.ok());
        REQUIRE(fs::exists(shpPath));
        REQUIRE(fs::exists(dbfPath));

        const auto shpBytes = readBinaryFile(shpPath);
        REQUIRE(shpBytes.size() >= 100);
        // ESRI Shapefile binary header file code (big-endian 9994).
        CHECK_EQ(readBigEndianU32(shpBytes, 0), static_cast<std::uint32_t>(9994));

        Project dst = makeEmptyProject(UnitPreset::Metric);
        ImportExportSettings impOpts;
        impOpts.sourceUnit = LengthUnit::Meter;
        impOpts.importAsContours = true;
        impOpts.elevationAttributeField = "ELEV";
        impOpts.layerAttributeField = "LAYER";

        const auto imp = engine->importVectorFile(dst, shpPath, impOpts);
        REQUIRE(imp.ok());
        CHECK_EQ(imp.value->detectedFormat, VectorFileFormat::Shp);
        CHECK_EQ(imp.value->contoursCreated, 2);

        bool foundC1 = false;
        bool foundC2 = false;
        for (const auto& [id, ent] : dst.entities) {
            (void)id;
            if (const auto* c = std::get_if<ContourEntity>(&ent)) {
                if (c->vertices.size() == 3 &&
                    std::fabs(c->heightM - 15.25) <= 1e-3 &&
                    pointsNear(c->vertices[0], {10.0, 20.0}, 1e-3) &&
                    pointsNear(c->vertices[1], {30.0, 20.0}, 1e-3) &&
                    pointsNear(c->vertices[2], {30.0, 40.0}, 1e-3)) {
                    foundC1 = true;
                } else if (c->vertices.size() == 2 &&
                           std::fabs(c->heightM - 22.75) <= 1e-3 &&
                           pointsNear(c->vertices[0], {0.0, 0.0}, 1e-3) &&
                           pointsNear(c->vertices[1], {25.0, 5.0}, 1e-3)) {
                    foundC2 = true;
                }
            }
        }
        CHECK(foundC1);
        CHECK(foundC2);
    }

    // 2. Binary SHP/DBF Point (SpotHeight) round-trip.
    {
        Project src = makeEmptyProject(UnitPreset::Metric);
        const std::string elevLayer = builtInLayerName(BuiltInLayerId::Elevations);

        SpotHeightEntity s1;
        s1.base.layer = elevLayer;
        s1.position = {5.0, 6.0};
        s1.heightM = 10.5;
        src.addEntity(s1);

        SpotHeightEntity s2;
        s2.base.layer = elevLayer;
        s2.position = {15.0, 16.0};
        s2.heightM = 12.75;
        src.addEntity(s2);

        const fs::path shpPath = tmp.path() / "spots.shp";
        const fs::path dbfPath = tmp.path() / "spots.dbf";
        VectorExportOptions opts;
        opts.format = VectorFileFormat::Shp;
        opts.targetUnit = LengthUnit::Meter;
        opts.visibleLayersOnly = false;

        const Status exp = engine->exportVectorFile(src, shpPath, opts);
        REQUIRE(exp.ok());
        REQUIRE(fs::exists(shpPath));
        REQUIRE(fs::exists(dbfPath));

        Project dst = makeEmptyProject(UnitPreset::Metric);
        ImportExportSettings impOpts;
        impOpts.sourceUnit = LengthUnit::Meter;
        impOpts.importAsContours = true;

        const auto imp = engine->importVectorFile(dst, shpPath, impOpts);
        REQUIRE(imp.ok());
        CHECK_EQ(imp.value->detectedFormat, VectorFileFormat::Shp);
        CHECK_EQ(imp.value->spotHeightsCreated, 2);

        bool foundS1 = false;
        bool foundS2 = false;
        for (const auto& [id, ent] : dst.entities) {
            (void)id;
            if (const auto* s = std::get_if<SpotHeightEntity>(&ent)) {
                if (pointsNear(s->position, {5.0, 6.0}, 1e-3) &&
                    std::fabs(s->heightM - 10.5) <= 1e-3) {
                    foundS1 = true;
                } else if (pointsNear(s->position, {15.0, 16.0}, 1e-3) &&
                           std::fabs(s->heightM - 12.75) <= 1e-3) {
                    foundS2 = true;
                }
            }
        }
        CHECK(foundS1);
        CHECK(foundS2);
    }

    // 3. WGS84 Lat/Lon -> UTM projection accuracy.
    {
        const UtmPoint eq = projectWgs84LatLonToUtm(0.0, 3.0);
        CHECK_EQ(eq.zone, 31);
        CHECK(eq.northernHemisphere);
        CHECK_NEAR(eq.eastingM, 500000.0, 0.05);
        CHECK_NEAR(eq.northingM, 0.0, 0.05);

        const UtmPoint phl = projectWgs84LatLonToUtm(40.0, -75.0);
        CHECK_EQ(phl.zone, 18);
        CHECK(phl.northernHemisphere);
        CHECK_NEAR(phl.eastingM, 500000.0, 0.05);
        CHECK_NEAR(phl.northingM, 4427757.22, 1.0);

        const UtmPoint forced = projectWgs84LatLonToUtm(40.0, -74.0, 18);
        CHECK_EQ(forced.zone, 18);
        CHECK(forced.northernHemisphere);
        CHECK_NEAR(forced.eastingM, 585360.46, 1.0);
        CHECK_NEAR(forced.northingM, 4428236.06, 1.0);

        const UtmPoint syd = projectWgs84LatLonToUtm(-33.8688, 151.2093);
        CHECK_EQ(syd.zone, 56);
        CHECK(!syd.northernHemisphere);
        CHECK_NEAR(syd.eastingM, 334368.63, 2.0);
        CHECK_NEAR(syd.northingM, 6250948.35, 2.0);
    }

    // 4. ID-grouped CSV contour import (ID,X,Y,Z).
    {
        const fs::path csvPath = tmp.path() / "contours.csv";
        writeTextFile(csvPath,
                      "ID,X,Y,Z\n"
                      "1,0.0,0.0,10.0\n"
                      "1,10.0,0.0,10.0\n"
                      "1,20.0,5.0,10.0\n"
                      "2,0.0,15.0,12.5\n"
                      "2,15.0,15.0,12.5\n");

        Project csvProj = makeEmptyProject(UnitPreset::Metric);
        ImportExportSettings csvOpts;
        csvOpts.sourceUnit = LengthUnit::Meter;
        csvOpts.importAsContours = true;
        csvOpts.csvGroupedById = true;

        const auto csvRes = engine->importVectorFile(csvProj, csvPath, csvOpts);
        REQUIRE(csvRes.ok());
        CHECK_EQ(csvRes.value->detectedFormat, VectorFileFormat::Csv);
        CHECK_EQ(csvRes.value->contoursCreated, 2);

        bool foundGroup1 = false;
        bool foundGroup2 = false;
        for (const auto& [id, ent] : csvProj.entities) {
            (void)id;
            if (const auto* c = std::get_if<ContourEntity>(&ent)) {
                if (c->vertices.size() == 3 &&
                    std::fabs(c->heightM - 10.0) <= 1e-4 &&
                    pointsNear(c->vertices[0], {0.0, 0.0}, 1e-4) &&
                    pointsNear(c->vertices[1], {10.0, 0.0}, 1e-4) &&
                    pointsNear(c->vertices[2], {20.0, 5.0}, 1e-4)) {
                    foundGroup1 = true;
                } else if (c->vertices.size() == 2 &&
                           std::fabs(c->heightM - 12.5) <= 1e-4 &&
                           pointsNear(c->vertices[0], {0.0, 15.0}, 1e-4) &&
                           pointsNear(c->vertices[1], {15.0, 15.0}, 1e-4)) {
                    foundGroup2 = true;
                }
            }
        }
        CHECK(foundGroup1);
        CHECK(foundGroup2);
    }

    // 5. Minimal MIF import verifying imported geometry.
    {
        const fs::path mifPath = tmp.path() / "site.mif";
        writeTextFile(mifPath,
                      "Version 300\n"
                      "Charset \"WindowsLatin1\"\n"
                      "Delimiter \",\"\n"
                      "CoordSys Earth Projection 1, 104\n"
                      "Columns 2\n"
                      "  ELEV Float\n"
                      "  LAYER Char(32)\n"
                      "Data\n\n"
                      "Pline 3\n"
                      "0.0 0.0\n"
                      "10.0 0.0\n"
                      "10.0 10.0\n"
                      "Line 20.0 0.0 30.0 10.0\n"
                      "Point 5.0 5.0\n");

        CHECK_EQ(detectVectorFormat(mifPath), VectorFileFormat::Mif);
        Project mifProj = makeEmptyProject(UnitPreset::Metric);
        const auto mifRes = engine->importVectorFile(mifProj, mifPath, ImportExportSettings{});
        REQUIRE(mifRes.ok());
        CHECK_EQ(mifRes.value->detectedFormat, VectorFileFormat::Mif);
        CHECK(mifRes.value->entitiesImported >= 3);

        bool foundPline = false;
        bool foundLine = false;
        bool foundPoint = false;
        for (const auto& [id, ent] : mifProj.entities) {
            (void)id;
            if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
                if (g->kind == GeometricPrimitiveKind::Polyline && g->points.size() == 3 &&
                    pointsNear(g->points[0], {0.0, 0.0}, 1e-3) &&
                    pointsNear(g->points[1], {10.0, 0.0}, 1e-3) &&
                    pointsNear(g->points[2], {10.0, 10.0}, 1e-3)) {
                    foundPline = true;
                } else if (g->kind == GeometricPrimitiveKind::SingleLine &&
                           g->points.size() == 2 &&
                           segmentMatchesUnordered(g->points[0], g->points[1],
                                                   {20.0, 0.0}, {30.0, 10.0}, 1e-3)) {
                    foundLine = true;
                } else if ((g->kind == GeometricPrimitiveKind::Point ||
                            g->kind == GeometricPrimitiveKind::Symbol) &&
                           !g->points.empty() && pointsNear(g->points[0], {5.0, 5.0}, 1e-3)) {
                    foundPoint = true;
                }
            }
        }
        CHECK(foundPline);
        CHECK(foundLine);
        CHECK(foundPoint);
    }
}

TEST_CASE("AC-M10-IMAGE: Referenced PNG import (DEC-13), relative path validation, and 2-point scaling") {
    ScopedTempDir tmp("image");
    auto engine = createCadImportExportEngine();
    REQUIRE(engine != nullptr);

    // Extension helper sanity.
    CHECK(isSupportedRasterExtension("plan.png"));
    CHECK(isSupportedRasterExtension("AERIAL.JPG"));
    CHECK(isSupportedRasterExtension("map.jpeg"));
    CHECK(isSupportedRasterExtension("scan.bmp"));
    CHECK(isSupportedRasterExtension("ortho.tif"));
    CHECK(isSupportedRasterExtension("ortho.tiff"));
    CHECK(!isSupportedRasterExtension("notes.txt"));
    CHECK(!isSupportedRasterExtension("drawing.dxf"));

    const fs::path pngPath = tmp.path() / "images" / "site_1x1.png";
    writeBinaryFile(pngPath, kMinimalPng1x1.data(), kMinimalPng1x1.size());
    REQUIRE(fs::exists(pngPath));
    CHECK_EQ(fs::file_size(pngPath), kMinimalPng1x1.size());

    // 1. Absolute referenced import: embedded MUST be false (DEC-13).
    Project proj = makeEmptyProject(UnitPreset::Metric);
    RasterImportOptions absOpts;
    absOpts.origin = {2.0, 3.0};
    absOpts.widthM = 10.0;
    absOpts.heightM = 5.0;
    absOpts.relativePath = false;
    absOpts.showBorder = true;
    absOpts.showImage = true;

    const auto absRes = engine->importRasterImage(proj, pngPath, absOpts);
    REQUIRE(absRes.ok());
    const EntityId absId = *absRes.value;

    const auto* absEntVar = proj.findEntity(absId);
    REQUIRE(absEntVar != nullptr);
    const auto* absImg = std::get_if<RasterImageEntity>(absEntVar);
    REQUIRE(absImg != nullptr);
    CHECK(!absImg->embedded);
    CHECK(!absImg->relativePath);
    CHECK(!absImg->filePath.empty());
    CHECK_NEAR(absImg->origin.x, 2.0, 1e-6);
    CHECK_NEAR(absImg->origin.y, 3.0, 1e-6);
    CHECK_NEAR(absImg->widthM, 10.0, 1e-6);
    CHECK_NEAR(absImg->heightM, 5.0, 1e-6);

    // JSON round-trip preserves referenced-only metadata without embedding raw bytes.
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);
    const auto jsonRes = repo->serializeToJson(proj);
    REQUIRE(jsonRes.ok());
    const auto reloaded = repo->deserializeFromJson(*jsonRes.value);
    REQUIRE(reloaded.ok());
    const auto* reloadedImg = std::get_if<RasterImageEntity>(reloaded.value->findEntity(absId));
    REQUIRE(reloadedImg != nullptr);
    CHECK(!reloadedImg->embedded);
    CHECK_EQ(reloadedImg->filePath, absImg->filePath);

    // 2. relativePath == true MUST fail with InvalidArgument when projectFilePath is empty.
    RasterImportOptions badRelOpts = absOpts;
    badRelOpts.relativePath = true;
    badRelOpts.projectFilePath.clear();
    const auto badRelRes = engine->importRasterImage(proj, pngPath, badRelOpts);
    CHECK(!badRelRes.ok());
    CHECK_EQ(badRelRes.error, ErrorCode::InvalidArgument);

    // 3. relativePath == true succeeds when projectFilePath is provided.
    const fs::path projPath = tmp.path() / "plans" / "site.irrproj";
    fs::create_directories(projPath.parent_path());
    RasterImportOptions relOpts = absOpts;
    relOpts.relativePath = true;
    relOpts.projectFilePath = projPath;
    const auto relRes = engine->importRasterImage(proj, pngPath, relOpts);
    REQUIRE(relRes.ok());

    const auto* relImg = std::get_if<RasterImageEntity>(proj.findEntity(*relRes.value));
    REQUIRE(relImg != nullptr);
    CHECK(!relImg->embedded);
    CHECK(relImg->relativePath);
    CHECK(fs::path(relImg->filePath).is_relative());
    const fs::path resolved = fs::weakly_canonical(projPath.parent_path() / relImg->filePath);
    CHECK_EQ(resolved, fs::weakly_canonical(pngPath));

    // 4. Two-point scaling accuracy within +/-0.01%.
    const auto scaleRes1 =
        engine->scaleImageByTwoPoints(proj, absId, {2.0, 3.0}, {7.0, 3.0}, 12.5);
    REQUIRE(scaleRes1.ok());
    CHECK_NEAR(scaleRes1.value->previousDistanceM, 5.0, 1e-6);
    CHECK_NEAR(scaleRes1.value->scaleFactor, 2.5, 2.5 * 1e-4);
    CHECK_NEAR(scaleRes1.value->newWidthM, 25.0, 25.0 * 1e-4);
    CHECK_NEAR(scaleRes1.value->newHeightM, 12.5, 12.5 * 1e-4);

    const auto* scaledImg1 = std::get_if<RasterImageEntity>(proj.findEntity(absId));
    REQUIRE(scaledImg1 != nullptr);
    CHECK_NEAR(scaledImg1->widthM, 25.0, 25.0 * 1e-4);
    CHECK_NEAR(scaledImg1->heightM, 12.5, 12.5 * 1e-4);

    // Diagonal two-point scale: (0,0)-(3,4) has distance 5.0 -> target 20.0 (factor 4.0).
    const auto scaleRes2 =
        engine->scaleImageByTwoPoints(proj, absId, {0.0, 0.0}, {3.0, 4.0}, 20.0);
    REQUIRE(scaleRes2.ok());
    CHECK_NEAR(scaleRes2.value->previousDistanceM, 5.0, 1e-6);
    CHECK_NEAR(scaleRes2.value->scaleFactor, 4.0, 4.0 * 1e-4);
    CHECK_NEAR(scaleRes2.value->newWidthM, 100.0, 100.0 * 1e-4);
    CHECK_NEAR(scaleRes2.value->newHeightM, 50.0, 50.0 * 1e-4);

    // Invalid scaling inputs rejected cleanly.
    const auto zeroDistRes =
        engine->scaleImageByTwoPoints(proj, absId, {1.0, 1.0}, {1.0, 1.0}, 5.0);
    CHECK(!zeroDistRes.ok());
    CHECK_EQ(zeroDistRes.error, ErrorCode::InvalidArgument);

    const auto negTargetRes =
        engine->scaleImageByTwoPoints(proj, absId, {0.0, 0.0}, {1.0, 0.0}, -5.0);
    CHECK(!negTargetRes.ok());
    CHECK_EQ(negTargetRes.error, ErrorCode::InvalidArgument);
}

TEST_CASE("AC-M10-REPAIR: Heal AT-01 corruptions in-memory and on-disk with read-only guard") {
    ScopedTempDir tmp("repair");
    auto maint = createProjectMaintenanceEngine();
    auto validator = createProjectValidator();
    auto hydraulics = createHydraulicDesignEngine();
    auto repo = createProjectRepository();
    REQUIRE(maint != nullptr);
    REQUIRE(validator != nullptr);
    REQUIRE(hydraulics != nullptr);
    REQUIRE(repo != nullptr);

    // In-memory repair verification.
    CorruptedAt01 corrupted = makeCorruptedAt01Project();
    Project inMem = corrupted.project;

    RepairOptions opts;
    opts.endpointDriftToleranceM = 0.05;
    opts.removeOrphanJunctions = true;
    opts.removeDuplicatePipes = true;
    opts.removeZeroLengthPipes = true;
    opts.healBrokenLinks = true;
    opts.healEndpointDrift = true;
    opts.logToProjectDiagnostics = true;

    const auto repRes = maint->repairProject(inMem, opts);
    REQUIRE(repRes.ok());
    CHECK(repRes.value->duplicatePipesRemoved >= 1);
    CHECK(repRes.value->orphanJunctionsRemoved >= 1);
    CHECK(repRes.value->zeroLengthPipesRemoved >= 1);
    CHECK(repRes.value->brokenLinksHealed >= 1);
    CHECK(repRes.value->driftedEndpointsHealed >= 1);
    CHECK(repRes.value->totalFixes() >= 5);
    CHECK(!inMem.lastDesignDiagnostics.empty());

    // Confirm topological invariants post-repair.
    CHECK(inMem.findEntity(corrupted.orphanJunctionId) == nullptr);
    CHECK(inMem.findEntity(corrupted.zeroLengthPipeId) == nullptr);
    std::set<std::pair<EntityId, EntityId>> seenPairs;
    for (const auto& [id, ent] : inMem.entities) {
        (void)id;
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            CHECK(p->startNodeId != kInvalidEntityId);
            CHECK(p->endNodeId != kInvalidEntityId);
            CHECK(p->startNodeId != p->endNodeId);
            CHECK(inMem.findEntity(p->startNodeId) != nullptr);
            CHECK(inMem.findEntity(p->endNodeId) != nullptr);
            const auto pairKey = std::make_pair(std::min(p->startNodeId, p->endNodeId),
                                                std::max(p->startNodeId, p->endNodeId));
            CHECK(seenPairs.insert(pairKey).second);
        }
    }

    CHECK(validator->validateProject(inMem).isValid());
    const auto designRes = hydraulics->runDesign(inMem);
    REQUIRE(designRes.ok());
    CHECK(designRes.value->executed);
    CHECK(designRes.value->converged);
    CHECK(!designRes.value->abortedDueToValidation);
    CHECK(!designRes.value->abortedDueToUnconnectedOutlets);
    REQUIRE(designRes.value->zones.size() == 1);
    CHECK_EQ(designRes.value->zones[0].connectedOutletCount, 1);

    // On-disk unopened .irrproj repair + read-only guard verification.
    const fs::path corruptedPath = tmp.path() / "corrupted_at01.irrproj";
    SaveOptions saveOpts;
    saveOpts.validateBeforeSave = false;
    REQUIRE(repo->saveToFile(corrupted.project, corruptedPath, saveOpts).ok());

    {
        ScopedReadOnlyGuard ro(corruptedPath);
        const auto roRes = maint->repairProjectFile(corruptedPath, opts);
        CHECK(!roRes.ok());
        CHECK_EQ(roRes.error, ErrorCode::ReadOnlyFile);
    }

    const auto fileRepRes = maint->repairProjectFile(corruptedPath, opts);
    REQUIRE(fileRepRes.ok());
    CHECK(fileRepRes.value->duplicatePipesRemoved >= 1);
    CHECK(fileRepRes.value->orphanJunctionsRemoved >= 1);
    CHECK(fileRepRes.value->zeroLengthPipesRemoved >= 1);
    CHECK(fileRepRes.value->brokenLinksHealed >= 1);
    CHECK(fileRepRes.value->driftedEndpointsHealed >= 1);
    CHECK(fileRepRes.value->totalFixes() >= 5);

    const auto reloadedRes = repo->loadFromFile(corruptedPath);
    REQUIRE(reloadedRes.ok());
    Project reloaded = *reloadedRes.value;
    CHECK(validator->validateProject(reloaded).isValid());
    const auto reloadedDesign = hydraulics->runDesign(reloaded);
    REQUIRE(reloadedDesign.ok());
    CHECK(reloadedDesign.value->executed);
    CHECK(reloadedDesign.value->converged);
    REQUIRE(reloadedDesign.value->zones.size() == 1);
    CHECK_EQ(reloadedDesign.value->zones[0].connectedOutletCount, 1);
}

TEST_CASE("AC-M10-COMPRESS: Compact sparse UID gaps in AT-02 preserving connectivity and hydraulics") {
    auto maint = createProjectMaintenanceEngine();
    auto validator = createProjectValidator();
    auto hydraulics = createHydraulicDesignEngine();
    REQUIRE(maint != nullptr);
    REQUIRE(validator != nullptr);
    REQUIRE(hydraulics != nullptr);

    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project proj = std::move(at02.project);
    const std::size_t entityCount = proj.entities.size();
    REQUIRE(entityCount >= 3);

    // Remap UIDs with explicit sparse gaps (100, 500, 1000, 1500, ...).
    std::map<EntityId, EntityId> sparseMap;
    EntityId nextSparse = 100;
    std::size_t idx = 0;
    for (const auto& [oldId, ent] : proj.entities) {
        (void)ent;
        EntityId assigned = nextSparse;
        if (idx == 0) {
            assigned = 100;
            nextSparse = 500;
        } else if (idx == 1) {
            assigned = 500;
            nextSparse = 1000;
        } else if (idx == 2) {
            assigned = 1000;
            nextSparse = 1500;
        } else {
            nextSparse += 500;
        }
        sparseMap[oldId] = assigned;
        ++idx;
    }

    std::map<EntityId, EntityVariant> remappedEntities;
    EntityId maxSparse = 0;
    for (auto& [oldId, ent] : proj.entities) {
        const EntityId newId = sparseMap.at(oldId);
        maxSparse = std::max(maxSparse, newId);
        getEntityBaseMutable(ent).uid = newId;
        if (auto* p = std::get_if<PipeEntity>(&ent)) {
            p->startNodeId = sparseMap.at(p->startNodeId);
            p->endNodeId = sparseMap.at(p->endNodeId);
        } else if (auto* w = std::get_if<WireEntity>(&ent)) {
            w->startNodeId = sparseMap.at(w->startNodeId);
            w->endNodeId = sparseMap.at(w->endNodeId);
        }
        remappedEntities.emplace(newId, std::move(ent));
    }
    proj.entities = std::move(remappedEntities);
    const EntityId oldNextUid = maxSparse + 500;
    proj.nextEntityUid = oldNextUid;

    // Snapshot sparse pipe connectivity before compression.
    std::map<EntityId, std::pair<EntityId, EntityId>> oldPipeLinks;
    for (const auto& [id, ent] : proj.entities) {
        if (const auto* p = std::get_if<PipeEntity>(&ent)) {
            oldPipeLinks[id] = {p->startNodeId, p->endNodeId};
        }
    }
    REQUIRE(!oldPipeLinks.empty());
    CHECK(validator->validateProject(proj).isValid());

    // Compress UIDs.
    const auto compRes = maint->compressProject(proj);
    REQUIRE(compRes.ok());
    const CompressReport& report = *compRes.value;

    CHECK_EQ(report.entitiesCompacted, static_cast<int>(entityCount));
    CHECK_EQ(report.previousNextUid, oldNextUid);
    CHECK_EQ(report.newNextUid, static_cast<EntityId>(entityCount + 1));
    CHECK_EQ(proj.nextEntityUid, static_cast<EntityId>(entityCount + 1));
    CHECK_EQ(proj.entities.size(), entityCount);
    CHECK_EQ(report.uidMap.size(), entityCount);

    // Verify strictly contiguous UIDs 1..N.
    EntityId expectedId = 1;
    for (const auto& [id, ent] : proj.entities) {
        CHECK_EQ(id, expectedId);
        CHECK_EQ(getEntityBase(ent).uid, expectedId);
        ++expectedId;
    }

    // Verify every pipe link was remapped accurately via uidMap.
    for (const auto& [oldPipeId, oldEnds] : oldPipeLinks) {
        const EntityId newPipeId = report.uidMap.at(oldPipeId);
        const auto* pipeVar = proj.findEntity(newPipeId);
        REQUIRE(pipeVar != nullptr);
        const auto* pipe = std::get_if<PipeEntity>(pipeVar);
        REQUIRE(pipe != nullptr);
        CHECK_EQ(pipe->startNodeId, report.uidMap.at(oldEnds.first));
        CHECK_EQ(pipe->endNodeId, report.uidMap.at(oldEnds.second));
        CHECK(proj.findEntity(pipe->startNodeId) != nullptr);
        CHECK(proj.findEntity(pipe->endNodeId) != nullptr);
    }

    CHECK(validator->validateProject(proj).isValid());
    const auto designRes = hydraulics->runDesign(proj);
    REQUIRE(designRes.ok());
    CHECK(designRes.value->executed);
    CHECK(designRes.value->converged);
    CHECK(!designRes.value->abortedDueToValidation);
    CHECK(!designRes.value->abortedDueToUnconnectedOutlets);
    REQUIRE(designRes.value->zones.size() == 1);
    CHECK_EQ(designRes.value->zones[0].connectedOutletCount, 4);
}
