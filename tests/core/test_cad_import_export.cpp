#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <locale>
#include <string>
#include <vector>

#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

std::filesystem::path makeTempDir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void writeTextFile(const std::filesystem::path& path, const std::string& content) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    ofs.close();
}

void setReadOnly(const std::filesystem::path& path, bool ro) {
    std::error_code ec;
    const auto writeBits = std::filesystem::perms::owner_write |
                           std::filesystem::perms::group_write |
                           std::filesystem::perms::others_write;
    std::filesystem::permissions(
        path,
        writeBits,
        ro ? std::filesystem::perm_options::remove : std::filesystem::perm_options::add,
        ec);
}

void cleanupDir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (std::filesystem::exists(dir, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
            if (!ec && entry.is_regular_file()) {
                setReadOnly(entry.path(), false);
            }
        }
    }
    std::filesystem::remove_all(dir, ec);
}

}  // namespace

TEST_CASE("projectWgs84LatLonToUtm matches known WGS84 reference coordinates") {
    // Equator at central meridian of Zone 31 (lon = 3 deg): E = 500000, N = 0
    const UtmPoint eq = projectWgs84LatLonToUtm(0.0, 3.0);
    CHECK(eq.zone == 31);
    CHECK(eq.northernHemisphere);
    CHECK_NEAR(eq.eastingM, 500000.0, 0.01);
    CHECK_NEAR(eq.northingM, 0.0, 0.01);

    // London-ish (51.5074 N, -0.1278 W) -> Zone 30N
    const UtmPoint london = projectWgs84LatLonToUtm(51.5074, -0.1278);
    CHECK(london.zone == 30);
    CHECK(london.northernHemisphere);
    CHECK_NEAR(london.eastingM, 699317.7, 2.0);
    CHECK_NEAR(london.northingM, 5710164.0, 2.0);

    // Sydney (-33.8688 S, 151.2093 E) -> Zone 56S
    const UtmPoint sydney = projectWgs84LatLonToUtm(-33.8688, 151.2093);
    CHECK(sydney.zone == 56);
    CHECK(!sydney.northernHemisphere);
    CHECK_NEAR(sydney.eastingM, 334369.0, 2.0);
    CHECK_NEAR(sydney.northingM, 6250948.0, 2.0);

    // Forced zone override
    const UtmPoint forced = projectWgs84LatLonToUtm(0.0, 3.0, 32);
    CHECK(forced.zone == 32);
    CHECK(forced.eastingM < 500000.0);
}

TEST_CASE("detectVectorFormat and isSupportedRasterExtension match case-insensitively") {
    CHECK(detectVectorFormat("plan.dxf") == VectorFileFormat::Dxf);
    CHECK(detectVectorFormat("PLAN.DXF") == VectorFileFormat::Dxf);
    CHECK(detectVectorFormat("site.dwg") == VectorFileFormat::Dwg);
    CHECK(detectVectorFormat("parcels.SHP") == VectorFileFormat::Shp);
    CHECK(detectVectorFormat("map.Mif") == VectorFileFormat::Mif);
    CHECK(detectVectorFormat("points.csv") == VectorFileFormat::Csv);
    CHECK(detectVectorFormat("survey.TXT") == VectorFileFormat::Csv);
    CHECK(detectVectorFormat("elev.xyz") == VectorFileFormat::Xyz);
    CHECK(detectVectorFormat("unknown.bin") == VectorFileFormat::Auto);

    CHECK(isSupportedRasterExtension("a.bmp"));
    CHECK(isSupportedRasterExtension("a.JPG"));
    CHECK(isSupportedRasterExtension("a.jpeg"));
    CHECK(isSupportedRasterExtension("a.gif"));
    CHECK(isSupportedRasterExtension("a.tif"));
    CHECK(isSupportedRasterExtension("a.TIFF"));
    CHECK(isSupportedRasterExtension("a.wmf"));
    CHECK(isSupportedRasterExtension("a.pcx"));
    CHECK(isSupportedRasterExtension("a.PNG"));
    CHECK(!isSupportedRasterExtension("a.pdf"));
    CHECK(!isSupportedRasterExtension("a.dxf"));
}

TEST_CASE("DWG and MIF export/import round-trips and corrupt DWG error handling") {
    const auto dir = makeTempDir("irr_cad_dwg_test");

    auto engine = createCadImportExportEngine();
    Project src = Project::createNew();
    Layer surveyLayer;
    surveyLayer.name = "SURVEY";
    surveyLayer.color = {255, 0, 0, 255};
    surveyLayer.lineType = 1;
    surveyLayer.lineWidth = 1.0;
    surveyLayer.isBuiltIn = false;
    surveyLayer.show = true;
    surveyLayer.print = true;
    src.layers.push_back(surveyLayer);

    GeometricPrimitiveEntity line;
    line.base.layer = "SURVEY";
    line.kind = GeometricPrimitiveKind::SingleLine;
    line.points = {{0.0, 0.0}, {12.5, 4.0}};
    src.addEntity(line);

    GeometricPrimitiveEntity poly;
    poly.base.layer = "SURVEY";
    poly.kind = GeometricPrimitiveKind::Polyline;
    poly.points = {{0.0, 0.0}, {5.0, 0.0}, {5.0, 5.0}, {0.0, 5.0}};
    poly.closed = true;
    src.addEntity(poly);

    GeometricPrimitiveEntity circle;
    circle.base.layer = "SURVEY";
    circle.kind = GeometricPrimitiveKind::Circle;
    circle.points = {{3.0, 3.0}};
    circle.radiusA = 2.0;
    circle.radiusB = 2.0;
    src.addEntity(circle);

    GeometricPrimitiveEntity arc;
    arc.base.layer = "SURVEY";
    arc.kind = GeometricPrimitiveKind::Arc;
    arc.points = {{8.0, 3.0}};
    arc.radiusA = 1.5;
    arc.radiusB = 1.5;
    arc.startAngleDeg = 0.0;
    arc.includedAngleDeg = 90.0;
    src.addEntity(arc);

    GeometricPrimitiveEntity pt;
    pt.base.layer = "SURVEY";
    pt.kind = GeometricPrimitiveKind::Point;
    pt.points = {{2.0, 7.0}};
    src.addEntity(pt);

    GeometricPrimitiveEntity text;
    text.base.layer = "SURVEY";
    text.kind = GeometricPrimitiveKind::Text;
    text.points = {{1.0, 8.0}};
    text.text = "Zone 1";
    text.textHeightM = 0.6;
    text.rotationDeg = 15.0;
    src.addEntity(text);

    GeometricPrimitiveEntity sym;
    sym.base.layer = "SURVEY";
    sym.kind = GeometricPrimitiveKind::Symbol;
    sym.points = {{6.0, 6.0}};
    sym.styleName = "SPRAY_SYM";
    sym.rotationDeg = 30.0;
    src.addEntity(sym);

    ContourEntity contour;
    contour.base.layer = builtInLayerName(BuiltInLayerId::Elevations);
    contour.vertices = {{0.0, 10.0}, {5.0, 10.5}, {10.0, 10.0}};
    contour.heightM = 12.25;
    src.addEntity(contour);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    const EntityId wsId = src.addEntity(ws);
    HydraulicJunctionEntity j;
    j.position = {10.0, 0.0};
    j.elevationM = 1.5;
    const EntityId jId = src.addEntity(j);
    PipeEntity pipe;
    pipe.startNodeId = wsId;
    pipe.endNodeId = jId;
    pipe.catalogPipeId = "P25";
    src.addEntity(pipe);

    // Binary DWG export (R2000 AC1015) and re-import round-trip.
    const auto dwgOut = dir / "roundtrip.dwg";
    VectorExportOptions dwgExpOpts;
    dwgExpOpts.format = VectorFileFormat::Dwg;
    dwgExpOpts.targetUnit = LengthUnit::Meter;
    const auto exp = engine->exportVectorFile(src, dwgOut, dwgExpOpts);
    CHECK(exp.ok());

    {
        std::ifstream ifs(dwgOut, std::ios::binary);
        std::string header(6, '\0');
        ifs.read(header.data(), 6);
        CHECK(header.compare(0, 6, "AC1015") == 0);
    }

    Project dst = Project::createNew();
    const auto imp = engine->importVectorFile(dst, dwgOut);
    CHECK(imp.ok());
    CHECK(imp.value->detectedFormat == VectorFileFormat::Dwg);
    CHECK(imp.value->entitiesImported >= 10);

    bool foundText = false;
    bool foundCircle = false;
    bool foundArc = false;
    bool foundClosedPoly = false;
    bool foundSymbol = false;
    for (const auto& [id, ent] : dst.entities) {
        (void)id;
        if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
            if (g->kind == GeometricPrimitiveKind::Text && g->text == "Zone 1") {
                foundText = true;
                CHECK(std::abs(g->rotationDeg - 15.0) < 0.1);
            } else if (g->kind == GeometricPrimitiveKind::Circle &&
                       std::abs(g->radiusA - 2.0) < 1e-3) {
                foundCircle = true;
            } else if (g->kind == GeometricPrimitiveKind::Arc &&
                       std::abs(g->includedAngleDeg - 90.0) < 0.2) {
                foundArc = true;
            } else if (g->kind == GeometricPrimitiveKind::Polyline && g->closed &&
                       g->points.size() == 4) {
                foundClosedPoly = true;
            } else if (g->kind == GeometricPrimitiveKind::Symbol &&
                       g->styleName == "SPRAY_SYM") {
                foundSymbol = true;
            }
        }
    }
    CHECK(foundText);
    CHECK(foundCircle);
    CHECK(foundArc);
    CHECK(foundClosedPoly);
    CHECK(foundSymbol);

    // Corrupt DWG payload returns ParseError (not NotImplemented).
    // Build with explicit length so embedded NUL bytes are preserved (FH-P1-17).
    const auto corruptPath = dir / "corrupt.dwg";
    const std::string corruptPayload(
        "AC1027\x00\x00invalid-binary-payload", 30);
    CHECK(corruptPayload.size() == 30);
    writeTextFile(corruptPath, corruptPayload);
    Project corruptProj = Project::createNew();
    const auto corruptRes = engine->importVectorFile(corruptProj, corruptPath);
    CHECK(!corruptRes.ok());
    CHECK(corruptRes.error == ErrorCode::ParseError);

    // ASCII MIF + MID export and re-import round-trip.
    const auto mifOut = dir / "roundtrip.mif";
    VectorExportOptions mifExpOpts;
    mifExpOpts.format = VectorFileFormat::Mif;
    mifExpOpts.targetUnit = LengthUnit::Meter;
    CHECK(engine->exportVectorFile(src, mifOut, mifExpOpts).ok());
    CHECK(std::filesystem::exists(dir / "roundtrip.mid"));

    Project mifDst = Project::createNew();
    const auto mifImp = engine->importVectorFile(mifDst, mifOut);
    CHECK(mifImp.ok());
    CHECK(mifImp.value->detectedFormat == VectorFileFormat::Mif);
    CHECK(mifImp.value->entitiesImported >= 5);

    // Missing file guard
    const auto missing = engine->importVectorFile(dst, dir / "does_not_exist.dxf");
    CHECK(!missing.ok());
    CHECK(missing.error == ErrorCode::FileNotFound);

    cleanupDir(dir);
}

TEST_CASE("DXF export and import round-trip with unit scaling, layers, and contours") {
    const auto dir = makeTempDir("irr_cad_dxf_rt_test");
    const auto dxfPath = dir / "roundtrip.dxf";

    Project src = Project::createNew();
    Layer hiddenLayer;
    hiddenLayer.name = "HIDDEN_TEST";
    hiddenLayer.show = false;
    src.layers.push_back(hiddenLayer);

    GeometricPrimitiveEntity line;
    line.base.layer = "SITE_LINES";
    line.kind = GeometricPrimitiveKind::SingleLine;
    line.points = {{0.0, 0.0}, {10.0, 0.0}};
    line.color = {255, 0, 0, 255};
    src.addEntity(line);

    GeometricPrimitiveEntity hiddenLine;
    hiddenLine.base.layer = "HIDDEN_TEST";
    hiddenLine.kind = GeometricPrimitiveKind::SingleLine;
    hiddenLine.points = {{1.0, 1.0}, {2.0, 2.0}};
    src.addEntity(hiddenLine);

    GeometricPrimitiveEntity circle;
    circle.base.layer = "SITE_LINES";
    circle.kind = GeometricPrimitiveKind::Circle;
    circle.points = {{5.0, 5.0}};
    circle.radiusA = 2.0;
    src.addEntity(circle);

    GeometricPrimitiveEntity arc;
    arc.base.layer = "SITE_LINES";
    arc.kind = GeometricPrimitiveKind::Arc;
    arc.points = {{8.0, 2.0}};
    arc.radiusA = 3.0;
    arc.startAngleDeg = 0.0;
    arc.includedAngleDeg = 90.0;
    src.addEntity(arc);

    GeometricPrimitiveEntity text;
    text.base.layer = "SITE_TEXT";
    text.kind = GeometricPrimitiveKind::Text;
    text.points = {{1.0, 2.0}};
    text.text = "North Lawn";
    text.textHeightM = 0.5;
    src.addEntity(text);

    ContourEntity contour;
    contour.base.layer = builtInLayerName(BuiltInLayerId::Elevations);
    contour.vertices = {{0.0, 10.0}, {5.0, 12.0}, {10.0, 10.0}};
    contour.heightM = 15.0;
    src.addEntity(contour);

    SpotHeightEntity spot;
    spot.base.layer = builtInLayerName(BuiltInLayerId::Elevations);
    spot.position = {3.0, 4.0};
    spot.heightM = 12.5;
    src.addEntity(spot);

    auto engine = createCadImportExportEngine();

    // Export in Feet with visibleLayersOnly = true
    VectorExportOptions expOpts;
    expOpts.format = VectorFileFormat::Dxf;
    expOpts.targetUnit = LengthUnit::Foot;
    expOpts.visibleLayersOnly = true;
    const Status expSt = engine->exportVectorFile(src, dxfPath, expOpts);
    CHECK(expSt.ok());

    // Read-only guard
    setReadOnly(dxfPath, true);
    const Status roSt = engine->exportVectorFile(src, dxfPath, expOpts);
    CHECK(!roSt.ok());
    CHECK(roSt.error == ErrorCode::ReadOnlyFile);
    setReadOnly(dxfPath, false);

    // Import back specifying sourceUnit = Foot
    Project dst = Project::createNew();
    ImportExportSettings impSettings;
    impSettings.sourceUnit = LengthUnit::Foot;
    const auto impRes = engine->importVectorFile(dst, dxfPath, impSettings);
    CHECK(impRes.ok());
    // hiddenLine excluded -> 6 entities imported
    CHECK(impRes.value->detectedFormat == VectorFileFormat::Dxf);
    CHECK(impRes.value->entitiesImported == 6);

    bool foundScaledLine = false;
    bool foundCircle = false;
    bool foundText = false;
    bool foundArc = false;
    for (EntityId id : impRes.value->createdEntityIds) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(dst.findEntity(id));
        if (!geo) continue;
        if (geo->kind == GeometricPrimitiveKind::SingleLine && geo->base.layer == "SITE_LINES") {
            CHECK_NEAR(geo->points[1].x, 10.0, 1e-4);
            CHECK(geo->color.r == 255 && geo->color.g == 0);
            foundScaledLine = true;
        } else if (geo->kind == GeometricPrimitiveKind::Circle) {
            CHECK_NEAR(geo->radiusA, 2.0, 1e-4);
            foundCircle = true;
        } else if (geo->kind == GeometricPrimitiveKind::Arc) {
            CHECK_NEAR(geo->radiusA, 3.0, 1e-4);
            CHECK_NEAR(geo->includedAngleDeg, 90.0, 1e-4);
            foundArc = true;
        } else if (geo->kind == GeometricPrimitiveKind::Text) {
            CHECK(geo->text == "North Lawn");
            CHECK_NEAR(geo->textHeightM, 0.5, 1e-4);
            foundText = true;
        }
    }
    CHECK(foundScaledLine);
    CHECK(foundCircle);
    CHECK(foundArc);
    CHECK(foundText);

    // Import POLYLINE+VERTEX+SEQEND as Contours
    const auto polyDxf = dir / "contours.dxf";
    writeTextFile(
        polyDxf,
        "0\nSECTION\n2\nENTITIES\n"
        "0\nPOLYLINE\n8\nCONT\n30\n100.0\n70\n0\n"
        "0\nVERTEX\n10\n0.0\n20\n0.0\n30\n100.0\n"
        "0\nVERTEX\n10\n10.0\n20\n5.0\n30\n100.0\n"
        "0\nSEQEND\n"
        "0\nPOINT\n8\nPTS\n10\n2.0\n20\n3.0\n30\n101.5\n"
        "0\nENDSEC\n0\nEOF\n");

    Project cProj = Project::createNew();
    ImportExportSettings cSet;
    cSet.importAsContours = true;
    const auto cRes = engine->importVectorFile(cProj, polyDxf, cSet);
    CHECK(cRes.ok());
    CHECK(cRes.value->contoursCreated == 1);
    CHECK(cRes.value->spotHeightsCreated == 1);

    cleanupDir(dir);
}

TEST_CASE("CSV point and ID-grouped contour imports handle delimiters and headers") {
    const auto dir = makeTempDir("irr_cad_csv_test");
    auto engine = createCadImportExportEngine();

    // Point CSV with header
    const auto ptCsv = dir / "points.csv";
    writeTextFile(
        ptCsv,
        "X,Y,Z,Label\n"
        "10.0,20.0,5.5,BM1\n"
        "30.0,40.0,6.25,BM2\n");

    Project p1 = Project::createNew();
    const auto r1 = engine->importVectorFile(p1, ptCsv);
    CHECK(r1.ok());
    CHECK(r1.value->detectedFormat == VectorFileFormat::Csv);
    CHECK(r1.value->spotHeightsCreated == 2);

    // Grouped contour CSV (tab-delimited)
    const auto grpCsv = dir / "contours.txt";
    writeTextFile(
        grpCsv,
        "ID\tX\tY\tZ\n"
        "C1\t0\t0\t10\n"
        "C1\t10\t0\t10\n"
        "C2\t0\t5\t12\n"
        "C2\t10\t5\t12\n"
        "C2\t20\t5\t12\n");

    Project p2 = Project::createNew();
    ImportExportSettings grpSet;
    grpSet.csvGroupedById = true;
    grpSet.importAsContours = true;
    const auto r2 = engine->importVectorFile(p2, grpCsv, grpSet);
    CHECK(r2.ok());
    CHECK(r2.value->contoursCreated == 2);

    // XYZ with UTM geographic coordinates
    const auto xyzPath = dir / "geo.xyz";
    writeTextFile(
        xyzPath,
        "3.0 0.0 10.0\n"
        "3.001 0.0 11.0\n");
    Project p3 = Project::createNew();
    ImportExportSettings geoSet;
    geoSet.isGeographicLatLon = true;
    const auto r3 = engine->importVectorFile(p3, xyzPath, geoSet);
    CHECK(r3.ok());
    CHECK(r3.value->utmZoneUsed == 31);
    CHECK(r3.value->utmNorthernHemisphere);
    CHECK(r3.value->spotHeightsCreated == 2);

    cleanupDir(dir);
}

TEST_CASE("Binary SHP + SHX + DBF write and read round-trip preserves geometry and attributes") {
    const auto dir = makeTempDir("irr_cad_shp_test");
    const auto shpPath = dir / "contours.shp";

    Project src = Project::createNew();
    ContourEntity c1;
    c1.base.layer = "CONTOURS";
    c1.base.userAttributes = "Major100";
    c1.heightM = 100.25;
    c1.vertices = {{0.0, 0.0}, {10.0, 5.0}, {20.0, 0.0}};
    src.addEntity(c1);

    ContourEntity c2;
    c2.base.layer = "MINOR";
    c2.base.userAttributes = "Minor105";
    c2.heightM = 105.5;
    c2.vertices = {{0.0, 10.0}, {15.0, 15.0}};
    src.addEntity(c2);

    auto engine = createCadImportExportEngine();
    VectorExportOptions expOpts;
    expOpts.format = VectorFileFormat::Shp;
    expOpts.targetUnit = LengthUnit::Meter;
    const Status expSt = engine->exportVectorFile(src, shpPath, expOpts);
    CHECK(expSt.ok());
    CHECK(std::filesystem::exists(shpPath));
    CHECK(std::filesystem::exists(dir / "contours.shx"));
    CHECK(std::filesystem::exists(dir / "contours.dbf"));

    Project dst = Project::createNew();
    ImportExportSettings impSet;
    impSet.importAsContours = true;
    const auto impRes = engine->importVectorFile(dst, shpPath, impSet);
    CHECK(impRes.ok());
    CHECK(impRes.value->detectedFormat == VectorFileFormat::Shp);
    CHECK(impRes.value->contoursCreated == 2);

    bool foundMajor = false;
    bool foundMinor = false;
    for (EntityId id : impRes.value->createdEntityIds) {
        const auto* c = std::get_if<ContourEntity>(dst.findEntity(id));
        CHECK(c != nullptr);
        if (c->base.userAttributes == "Major100") {
            CHECK(c->base.layer == "CONTOURS");
            CHECK_NEAR(c->heightM, 100.25, 1e-3);
            CHECK(c->vertices.size() == 3);
            CHECK_NEAR(c->vertices[1].x, 10.0, 1e-6);
            CHECK_NEAR(c->vertices[1].y, 5.0, 1e-6);
            foundMajor = true;
        } else if (c->base.userAttributes == "Minor105") {
            CHECK(c->base.layer == "MINOR");
            CHECK_NEAR(c->heightM, 105.5, 1e-3);
            CHECK(c->vertices.size() == 2);
            foundMinor = true;
        }
    }
    CHECK(foundMajor);
    CHECK(foundMinor);

    cleanupDir(dir);
}

TEST_CASE("MIF + MID import parses Point, Line, Pline, and Region with attributes") {
    const auto dir = makeTempDir("irr_cad_mif_test");
    const auto mifPath = dir / "site.mif";
    const auto midPath = dir / "site.mid";

    writeTextFile(
        mifPath,
        "Version 300\n"
        "Columns 3\n"
        "  LAYER Char(20)\n"
        "  ELEV Float\n"
        "  LABEL Char(20)\n"
        "Data\n"
        "Point 1.0 2.0\n"
        "Line 0.0 0.0 5.0 0.0\n"
        "Pline 3\n"
        "0 10\n"
        "5 12\n"
        "10 10\n"
        "Region 1\n"
        "4\n"
        "0 0\n"
        "4 0\n"
        "4 4\n"
        "0 0\n");

    writeTextFile(
        midPath,
        "\"L_PTS\",12.5,\"P1\"\n"
        "\"L_LINE\",0.0,\"LineA\"\n"
        "\"L_POLY\",15.0,\"PolyB\"\n"
        "\"L_REG\",0.0,\"Bed1\"\n");

    Project proj = Project::createNew();
    auto engine = createCadImportExportEngine();
    const auto res = engine->importVectorFile(proj, mifPath);
    CHECK(res.ok());
    CHECK(res.value->detectedFormat == VectorFileFormat::Mif);
    CHECK(res.value->entitiesImported == 4);

    cleanupDir(dir);
}

TEST_CASE("convertLinesToPipes and convertSymbolsToOutlets replace geometry and connect") {
    Project proj = Project::createNew();
    GeometricPrimitiveEntity line;
    line.kind = GeometricPrimitiveKind::SingleLine;
    line.points = {{0.0, 0.0}, {10.0, 0.0}};
    const EntityId lineId = proj.addEntity(line);

    GeometricPrimitiveEntity sym;
    sym.kind = GeometricPrimitiveKind::Symbol;
    sym.points = {{10.0, 0.05}};  // Within 0.25m snap tolerance
    const EntityId symId = proj.addEntity(sym);

    auto engine = createCadImportExportEngine();
    GeometryConversionOptions opts;
    opts.snapToleranceM = 0.25;
    opts.catalogPipeId = "PIPE-25";
    opts.pipeComputerSized = false;
    opts.catalogOutletId = "OUT-1";
    opts.outletTargetPressureM = 20.0;
    opts.outletArcDeg = 180.0;

    const auto pipeRes = engine->convertLinesToPipes(proj, {lineId}, opts);
    CHECK(pipeRes.ok());
    CHECK(pipeRes.value->convertedCount == 1);
    CHECK(pipeRes.value->createdEntityIds.size() == 1);
    CHECK(proj.findEntity(lineId) == nullptr);

    const auto outRes = engine->convertSymbolsToOutlets(proj, {symId}, opts);
    CHECK(outRes.ok());
    CHECK(outRes.value->convertedCount == 1);
    CHECK(outRes.value->createdEntityIds.size() == 1);
    CHECK(proj.findEntity(symId) == nullptr);

    const EntityId pipeId = pipeRes.value->createdEntityIds.front();
    const EntityId outletId = outRes.value->createdEntityIds.front();
    const auto* pipe = std::get_if<PipeEntity>(proj.findEntity(pipeId));
    CHECK(pipe != nullptr);
    CHECK(pipe->catalogPipeId == "PIPE-25");
    CHECK(!pipe->computerSized);
    CHECK((pipe->startNodeId == outletId || pipe->endNodeId == outletId));
}

TEST_CASE("Raster image import enforces DEC-13 embedded=false, relative path guard, and 2-point scaling") {
    const auto dir = makeTempDir("irr_cad_raster_test");
    const auto imgDir = dir / "images";
    std::filesystem::create_directories(imgDir);
    const auto imgPath = imgDir / "aerial.png";
    writeTextFile(imgPath, "fake_png_bytes");
    const auto projPath = dir / "site.irrproj";

    Project proj = Project::createNew();
    auto engine = createCadImportExportEngine();

    // Unsupported extension
    const auto badExt = dir / "doc.pdf";
    writeTextFile(badExt, "pdf");
    const auto badExtRes = engine->importRasterImage(proj, badExt);
    CHECK(!badExtRes.ok());
    CHECK(badExtRes.error == ErrorCode::InvalidArgument);

    // Relative path without projectFilePath rejected
    RasterImportOptions relNoProj;
    relNoProj.relativePath = true;
    const auto guardRes = engine->importRasterImage(proj, imgPath, relNoProj);
    CHECK(!guardRes.ok());
    CHECK(guardRes.error == ErrorCode::InvalidArgument);

    // Relative path with saved project path succeeds and keeps embedded=false
    RasterImportOptions opts;
    opts.relativePath = true;
    opts.projectFilePath = projPath;
    opts.origin = {2.0, 3.0};
    opts.widthM = 20.0;
    opts.heightM = 10.0;
    const auto okRes = engine->importRasterImage(proj, imgPath, opts);
    CHECK(okRes.ok());

    const EntityId imgId = *okRes.value;
    const auto* img = std::get_if<RasterImageEntity>(proj.findEntity(imgId));
    CHECK(img != nullptr);
    CHECK(!img->embedded);
    CHECK(img->relativePath);
    CHECK(img->filePath == "images/aerial.png");

    // 2-point scaling: prevDist = 5.0m, target = 12.5m => factor = 2.5 => 50x25m
    const auto scaleRes = engine->scaleImageByTwoPoints(
        proj, imgId, Point2D{0.0, 0.0}, Point2D{3.0, 4.0}, 12.5);
    CHECK(scaleRes.ok());
    CHECK_NEAR(scaleRes.value->previousDistanceM, 5.0, 1e-6);
    CHECK_NEAR(scaleRes.value->scaleFactor, 2.5, 1e-6);
    CHECK_NEAR(scaleRes.value->newWidthM, 50.0, 50.0 * 0.0001);
    CHECK_NEAR(scaleRes.value->newHeightM, 25.0, 25.0 * 0.0001);
    CHECK_NEAR(img->widthM, 50.0, 50.0 * 0.0001);
    CHECK_NEAR(img->heightM, 25.0, 25.0 * 0.0001);

    // Invalid scale inputs
    CHECK(engine->scaleImageByTwoPoints(proj, 99999, {0, 0}, {1, 0}, 5.0).error ==
          ErrorCode::NotFound);
    CHECK(engine->scaleImageByTwoPoints(proj, imgId, {1, 1}, {1, 1}, 5.0).error ==
          ErrorCode::InvalidArgument);
    CHECK(engine->scaleImageByTwoPoints(proj, imgId, {0, 0}, {1, 0}, 0.0).error ==
          ErrorCode::InvalidArgument);

    cleanupDir(dir);
}

TEST_CASE("DXF ARC rejects non-finite/degenerate values and handles huge/reversed angles without hanging (FH-P0-02)") {
    const auto dir = makeTempDir("irr_cad_dxf_arc_safety_test");
    auto engine = createCadImportExportEngine();

    // Exact 69-byte reproducer: ARC with 50=1e20, 51=0 (must terminate immediately)
    {
        const auto reproPath = dir / "repro_arc.dxf";
        const std::string repro =
            "0\nSECTION\n2\nENTITIES\n0\nARC\n10\n0\n20\n0\n40\n1\n50\n1e20\n51\n0\n0\nENDSEC\n0\nEOF\n";
        writeTextFile(reproPath, repro);

        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, reproPath);
        REQUIRE(res.ok());
        // Huge angle sweep is finite and bounded in (0, 360]
        for (const auto& [id, ent] : proj.entities) {
            (void)id;
            if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
                CHECK(g->kind == GeometricPrimitiveKind::Arc);
                CHECK(std::isfinite(g->startAngleDeg));
                CHECK(g->startAngleDeg >= 0.0 && g->startAngleDeg < 360.0);
                CHECK(std::isfinite(g->includedAngleDeg));
                CHECK(g->includedAngleDeg > 0.0 && g->includedAngleDeg <= 360.0);
            }
        }
    }

    // NaN, +inf, -inf angles/radius, zero/negative radius -> warnings emitted, skipped safely
    {
        const auto badPath = dir / "bad_arcs.dxf";
        writeTextFile(
            badPath,
            "0\nSECTION\n2\nENTITIES\n"
            "0\nARC\n10\n0\n20\n0\n40\n1\n50\nnan\n51\n90\n"
            "0\nARC\n10\n0\n20\n0\n40\n1\n50\ninf\n51\n90\n"
            "0\nARC\n10\n0\n20\n0\n40\n1\n50\n-inf\n51\n90\n"
            "0\nARC\n10\n0\n20\n0\n40\n0\n50\n0\n51\n90\n"
            "0\nARC\n10\n0\n20\n0\n40\n-2\n50\n0\n51\n90\n"
            "0\nARC\n10\n0\n20\n0\n40\n1\n50\n45\n51\n45\n"
            "0\nARC\n10\n0\n20\n0\n40\n2\n50\n-1e20\n51\n0\n"
            "0\nARC\n10\n0\n20\n0\n40\n5\n50\n270\n51\n90\n"
            "0\nENDSEC\n0\nEOF\n");

        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, badPath);
        REQUIRE(res.ok());

        // Check warnings emitted for invalid arcs
        int warningCount = 0;
        for (const auto& d : res.value->diagnostics) {
            if (d.severity == DiagnosticSeverity::Warning) {
                ++warningCount;
            }
        }
        CHECK(warningCount >= 1);

        // Verify reversed arc (270 -> 90 => sweep 180) imported accurately
        bool foundReversed = false;
        for (const auto& [id, ent] : proj.entities) {
            (void)id;
            if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
                if (g->kind == GeometricPrimitiveKind::Arc && std::abs(g->radiusA - 5.0) < 1e-6) {
                    CHECK_NEAR(g->startAngleDeg, 270.0, 1e-6);
                    CHECK_NEAR(g->includedAngleDeg, 180.0, 1e-6);
                    foundReversed = true;
                }
            }
        }
        CHECK(foundReversed);
    }

    cleanupDir(dir);
}

TEST_CASE("MIF rejects unbounded PLINE and REGION allocations without OOM (FH-P1-04)") {
    const auto dir = makeTempDir("irr_cad_mif_alloc_test");
    auto engine = createCadImportExportEngine();

    // Exact 37-byte PLINE reproducer
    {
        const auto plinePath = dir / "huge_pline.mif";
        writeTextFile(plinePath, "Version 300\nData\nPline 2000000000\n0 0\n");
        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, plinePath);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // Huge REGION polygon count
    {
        const auto regCountPath = dir / "huge_region_count.mif";
        writeTextFile(regCountPath, "Version 300\nData\nRegion 2000000000\n4\n0 0\n");
        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, regCountPath);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // Huge REGION vertex count
    {
        const auto regPtsPath = dir / "huge_region_pts.mif";
        writeTextFile(regPtsPath, "Version 300\nData\nRegion 1\n50000000\n0 0\n");
        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, regPtsPath);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // PLINE MULTIPLE with huge part count
    {
        const auto multiPath = dir / "huge_pline_multi.mif";
        writeTextFile(multiPath, "Version 300\nData\nPline Multiple 500000\n1\n0 0\n");
        Project proj = Project::createNew();
        const auto res = engine->importVectorFile(proj, multiPath);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    cleanupDir(dir);
}

TEST_CASE("CAD CSV/DXF parsing and formatting are locale-independent under decimal-comma locale (FH-RT-01)") {
    struct ScopedLocale {
        std::locale saved;
        bool switched = false;
        ScopedLocale() : saved(std::locale::global(std::locale::classic())) {
            std::locale::global(saved);
            for (const char* name : {"de_DE.UTF-8", "de-DE", "German_Germany.1252", "de_DE"}) {
                try {
                    std::locale de(name);
                    std::locale::global(de);
                    switched = true;
                    break;
                } catch (const std::runtime_error&) {
                }
            }
        }
        ~ScopedLocale() { std::locale::global(saved); }
    } guard;

    const auto dir = makeTempDir("cad_locale_de");
    auto engine = createCadImportExportEngine();

    Project p = Project::createNew(UnitPreset::Metric);
    SpotHeightEntity sh;
    sh.position = {12.3456, 78.9012};
    sh.heightM = 3.25;
    p.addEntity(sh);

    const auto csvPath = dir / "points.csv";
    VectorExportOptions expOpts;
    expOpts.format = VectorFileFormat::Csv;
    REQUIRE(engine->exportVectorFile(p, csvPath, expOpts).ok());

    std::ifstream ifs(csvPath, std::ios::binary);
    std::string csvBytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    CHECK(csvBytes.find("12.3456,78.9012,3.25") != std::string::npos);

    const auto dxfPath = dir / "points.dxf";
    expOpts.format = VectorFileFormat::Dxf;
    REQUIRE(engine->exportVectorFile(p, dxfPath, expOpts).ok());
    std::ifstream dxfIfs(dxfPath, std::ios::binary);
    std::string dxfBytes((std::istreambuf_iterator<char>(dxfIfs)), std::istreambuf_iterator<char>());
    CHECK(dxfBytes.find("12.3456") != std::string::npos);
    CHECK(dxfBytes.find("12,3456") == std::string::npos);

    // Re-import DXF and CSV under active locale
    Project pFromDxf = Project::createNew(UnitPreset::Metric);
    ImportExportSettings impOpts;
    impOpts.importAsContours = true;
    REQUIRE(engine->importVectorFile(pFromDxf, dxfPath, impOpts).ok());
    bool foundDxfPt = false;
    for (const auto& [_, ent] : pFromDxf.entities) {
        if (const auto* s = std::get_if<SpotHeightEntity>(&ent)) {
            if (std::abs(s->position.x - 12.3456) < 1e-4 &&
                std::abs(s->position.y - 78.9012) < 1e-4 &&
                std::abs(s->heightM - 3.25) < 1e-4) {
                foundDxfPt = true;
            }
        }
    }
    CHECK(foundDxfPt);

    cleanupDir(dir);
}

TEST_CASE("CAD export overwrites existing DXF and DWG atomically with no stray temp files (FH-P2-07)") {
    const auto dir = makeTempDir("cad_atomic_overwrite");
    auto engine = createCadImportExportEngine();

    Project p1 = Project::createNew(UnitPreset::Metric);
    SpotHeightEntity s1;
    s1.position = {1.0, 2.0};
    s1.heightM = 3.0;
    p1.addEntity(s1);

    Project p2 = Project::createNew(UnitPreset::Metric);
    SpotHeightEntity s2;
    s2.position = {4.0, 5.0};
    s2.heightM = 6.0;
    p2.addEntity(s2);

    const auto dxfPath = dir / "plan.dxf";
    VectorExportOptions dxfOpts;
    dxfOpts.format = VectorFileFormat::Dxf;
    REQUIRE(engine->exportVectorFile(p1, dxfPath, dxfOpts).ok());
    REQUIRE(engine->exportVectorFile(p2, dxfPath, dxfOpts).ok());

    const auto dwgPath = dir / "plan.dwg";
    VectorExportOptions dwgOpts;
    dwgOpts.format = VectorFileFormat::Dwg;
    REQUIRE(engine->exportVectorFile(p1, dwgPath, dwgOpts).ok());
    REQUIRE(engine->exportVectorFile(p2, dwgPath, dwgOpts).ok());

    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        CHECK(name.find(".tmp.") == std::string::npos);
        ++count;
    }
    CHECK_EQ(count, 2);

    cleanupDir(dir);
}

// ============================================================================
// WP4 regression tests (code review 2026-12-19)
// ============================================================================

namespace {

bool hasDiag(const std::vector<Diagnostic>& diags, const std::string& ruleId) {
    for (const auto& d : diags) {
        if (d.ruleId == ruleId) {
            return true;
        }
    }
    return false;
}

std::string leU32(std::uint32_t v) {
    std::string s(4, '\0');
    for (int i = 0; i < 4; ++i) s[static_cast<std::size_t>(i)] = static_cast<char>((v >> (8 * i)) & 0xFF);
    return s;
}
std::string leU16(std::uint16_t v) {
    std::string s(2, '\0');
    s[0] = static_cast<char>(v & 0xFF);
    s[1] = static_cast<char>((v >> 8) & 0xFF);
    return s;
}
std::string beI32(std::int32_t v) {
    std::string s(4, '\0');
    for (int i = 0; i < 4; ++i) s[static_cast<std::size_t>(i)] = static_cast<char>((v >> (8 * (3 - i))) & 0xFF);
    return s;
}
std::string leF64(double d) {
    std::uint64_t u = 0;
    std::memcpy(&u, &d, 8);
    std::string s(8, '\0');
    for (int i = 0; i < 8; ++i) s[static_cast<std::size_t>(i)] = static_cast<char>((u >> (8 * i)) & 0xFF);
    return s;
}

// Minimal 2D point shapefile (shape type 1) with the given points.
std::string makePointShp(const std::vector<Point2D>& pts) {
    std::string body;
    int recNo = 1;
    for (const auto& p : pts) {
        body += beI32(recNo++);
        body += beI32(10);  // content length in words (20 bytes)
        body += leU32(1);
        body += leF64(p.x);
        body += leF64(p.y);
    }
    std::string h;
    h += beI32(9994);
    h += std::string(20, '\0');
    h += beI32(static_cast<std::int32_t>((100 + body.size()) / 2));
    h += leU32(1000);
    h += leU32(1);
    for (int i = 0; i < 8; ++i) h += leF64(0.0);
    return h + body;
}

// DBF header with `fieldCount` fields of length `fieldLen` and a (claimed) record layout.
std::string makeDbfHeader(std::uint32_t claimedRecords, std::size_t fieldCount,
                          std::uint8_t fieldLen, std::uint16_t recordSize) {
    const std::uint16_t headerSize = static_cast<std::uint16_t>(32 + fieldCount * 32 + 1);
    std::string h;
    h.push_back(0x03);
    h += std::string(3, '\0');
    h += leU32(claimedRecords);
    h += leU16(headerSize);
    h += leU16(recordSize);
    h += std::string(20, '\0');
    for (std::size_t i = 0; i < fieldCount; ++i) {
        std::string name = "F" + std::to_string(i);
        name.resize(11, '\0');
        h += name;
        h.push_back('C');
        h += std::string(4, '\0');
        h.push_back(static_cast<char>(fieldLen));
        h.push_back('\0');
        h += std::string(14, '\0');
    }
    h.push_back(0x0D);
    return h;
}

std::string dxfDoc(const std::string& entities) {
    return "0\nSECTION\n2\nENTITIES\n" + entities + "0\nENDSEC\n0\nEOF\n";
}

bool isValidUtf8Independent(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::size_t n = 0;
        if (c < 0x80) n = 1;
        else if ((c & 0xE0) == 0xC0 && c >= 0xC2) n = 2;
        else if ((c & 0xF0) == 0xE0) n = 3;
        else if ((c & 0xF8) == 0xF0 && c <= 0xF4) n = 4;
        else return false;
        if (i + n > s.size()) return false;
        for (std::size_t k = 1; k < n; ++k) {
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        }
        i += n;
    }
    return true;
}

}  // namespace

TEST_CASE("WP4: hostile DBF (zero-length fields, huge record counts) yields a diagnostic, no allocation blow-up") {
    const auto dir = makeTempDir("irr_cad_hostile_dbf");
    auto engine = createCadImportExportEngine();

    // Case 1: 2046 zero-length fields, header claims 40,000 records, record size 1.
    {
        const auto shp = dir / "evil1.shp";
        writeTextFile(shp, makePointShp({{1.0, 2.0}, {3.0, 4.0}}));
        std::string dbf = makeDbfHeader(40000, 2046, 0, 1);
        dbf += std::string(40000, ' ');
        writeTextFile(dir / "evil1.dbf", dbf);
        Project p = Project::createNew();
        const auto r = engine->importVectorFile(p, shp);
        REQUIRE(r.ok());
        CHECK(hasDiag(r.value->diagnostics, "IMPORT-DBF"));
        CHECK_EQ(r.value->entitiesImported, 2);  // geometry still imported
    }
    // Case 2: fields wider than the record, record count 0xFFFFFFFF.
    {
        const auto shp = dir / "evil2.shp";
        writeTextFile(shp, makePointShp({{1.0, 2.0}}));
        std::string dbf = makeDbfHeader(0xFFFFFFFFu, 200, 255, 10);
        writeTextFile(dir / "evil2.dbf", dbf);
        Project p = Project::createNew();
        const auto r = engine->importVectorFile(p, shp);
        REQUIRE(r.ok());
        CHECK(hasDiag(r.value->diagnostics, "IMPORT-DBF"));
    }
    // Case 3: structurally valid header, but the record count claims far more than the file holds.
    {
        const auto shp = dir / "evil3.shp";
        writeTextFile(shp, makePointShp({{1.0, 2.0}}));
        std::string dbf = makeDbfHeader(0xFFFFFFFFu, 1, 5, 6);
        dbf += " ABCDE";
        writeTextFile(dir / "evil3.dbf", dbf);
        Project p = Project::createNew();
        ImportExportSettings st;
        st.labelAttributeField = "F0";
        const auto r = engine->importVectorFile(p, shp, st);
        REQUIRE(r.ok());
        CHECK_EQ(r.value->entitiesImported, 1);
        const auto* g = std::get_if<GeometricPrimitiveEntity>(p.findEntity(r.value->createdEntityIds.front()));
        REQUIRE(g != nullptr);
        CHECK(g->text == "ABCDE");
    }
    cleanupDir(dir);
}

TEST_CASE("WP4: raster path with non-ASCII folder is stored as valid UTF-8") {
    const auto dir = makeTempDir("irr_cad_raster_utf8");
    const std::string folderUtf8 = "\xC3\xA1rv\xC3\xADzt\xC5\xB1r\xC5\x91";  // "árvíztűrő"
    const std::filesystem::path imgDir = dir / std::filesystem::path(std::u8string(
        reinterpret_cast<const char8_t*>(folderUtf8.data()), folderUtf8.size()));
    std::filesystem::create_directories(imgDir);
    const auto img = imgDir / "aerial.png";
    writeTextFile(img, "x");

    auto engine = createCadImportExportEngine();
    Project proj = Project::createNew();

    const auto abs = engine->importRasterImage(proj, img);
    REQUIRE(abs.ok());
    const auto* a = std::get_if<RasterImageEntity>(proj.findEntity(*abs.value));
    REQUIRE(a != nullptr);
    CHECK(isValidUtf8Independent(a->filePath));
    const std::string tail = "/" + folderUtf8 + "/aerial.png";
    CHECK(a->filePath.size() > tail.size() &&
          a->filePath.compare(a->filePath.size() - tail.size(), tail.size(), tail) == 0);

    RasterImportOptions rel;
    rel.relativePath = true;
    rel.projectFilePath = dir / "site.irrproj";
    const auto relRes = engine->importRasterImage(proj, img, rel);
    REQUIRE(relRes.ok());
    const auto* r = std::get_if<RasterImageEntity>(proj.findEntity(*relRes.value));
    REQUIRE(r != nullptr);
    CHECK(r->filePath == folderUtf8 + "/aerial.png");
    cleanupDir(dir);
}

TEST_CASE("WP4: SHP export with lines AND points keeps the points (separate _points bundle)") {
    const auto dir = makeTempDir("irr_cad_shp_mixed");
    Project src = Project::createNew();
    ContourEntity c;
    c.heightM = 10.0;
    c.vertices = {{0.0, 0.0}, {10.0, 0.0}};
    src.addEntity(c);
    SpotHeightEntity sh;
    sh.position = {5.0, 6.0};
    sh.heightM = 7.5;
    src.addEntity(sh);

    auto engine = createCadImportExportEngine();
    VectorExportOptions eo;
    eo.format = VectorFileFormat::Shp;
    REQUIRE(engine->exportVectorFile(src, dir / "plan.shp", eo).ok());
    CHECK(std::filesystem::exists(dir / "plan.shp"));
    CHECK(std::filesystem::exists(dir / "plan_points.shp"));
    CHECK(std::filesystem::exists(dir / "plan_points.dbf"));

    ImportExportSettings is;
    is.importAsContours = true;
    Project a = Project::createNew();
    const auto ra = engine->importVectorFile(a, dir / "plan.shp", is);
    REQUIRE(ra.ok());
    CHECK_EQ(ra.value->contoursCreated, 1);
    Project b = Project::createNew();
    const auto rb = engine->importVectorFile(b, dir / "plan_points.shp", is);
    REQUIRE(rb.ok());
    CHECK_EQ(rb.value->spotHeightsCreated, 1);
    const auto* s = std::get_if<SpotHeightEntity>(b.findEntity(rb.value->createdEntityIds.front()));
    REQUIRE(s != nullptr);
    CHECK_NEAR(s->position.x, 5.0, 1e-9);
    CHECK_NEAR(s->position.y, 6.0, 1e-9);
    CHECK_NEAR(s->heightM, 7.5, 1e-3);
    cleanupDir(dir);
}

TEST_CASE("WP4: lat/lon across the equator stays continuous; out-of-range latitude is rejected") {
    const auto dir = makeTempDir("irr_cad_latlon");
    auto engine = createCadImportExportEngine();
    ImportExportSettings st;
    st.isGeographicLatLon = true;

    // lon lat z : 0.001 deg north, then 0.001 deg south of the equator (central meridian of zone 31).
    writeTextFile(dir / "eq.xyz", "3.0 0.001 10\n3.0 -0.001 11\n");
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "eq.xyz", st);
    REQUIRE(r.ok());
    REQUIRE((r.value->createdEntityIds.size()) == (static_cast<std::size_t>(2)));
    const auto* s0 = std::get_if<SpotHeightEntity>(p.findEntity(r.value->createdEntityIds[0]));
    const auto* s1 = std::get_if<SpotHeightEntity>(p.findEntity(r.value->createdEntityIds[1]));
    REQUIRE(s0 != nullptr);
    REQUIRE(s1 != nullptr);
    // 0.002 deg of latitude at the equator is ~221 m (110.57 km/deg), NOT ~10,000 km.
    CHECK_NEAR(s0->position.y - s1->position.y, 221.0, 1.5);
    CHECK_NEAR(s0->position.x, 500000.0, 1e-3);

    // Latitude 95 is invalid: that point is dropped with a diagnostic, nothing non-finite survives.
    writeTextFile(dir / "bad.xyz", "3.0 95.0 10\n3.0 10.0 5\n");
    Project q = Project::createNew();
    const auto rq = engine->importVectorFile(q, dir / "bad.xyz", st);
    REQUIRE(rq.ok());
    CHECK_EQ(rq.value->entitiesImported, 1);
    CHECK(hasDiag(rq.value->diagnostics, "IMPORT-NONFINITE"));
    for (const EntityId id : rq.value->createdEntityIds) {
        const auto* s = std::get_if<SpotHeightEntity>(q.findEntity(id));
        REQUIRE(s != nullptr);
        CHECK(std::isfinite(s->position.x) && std::isfinite(s->position.y));
    }
    cleanupDir(dir);
}

TEST_CASE("WP4: MIF/MID attributes stay aligned with Delimiter clause, quotes and unsupported objects") {
    const auto dir = makeTempDir("irr_cad_mif_align");
    writeTextFile(dir / "a.mif",
        "Version 300\n"
        "Charset \"Neutral\"\n"
        "Delimiter \";\"\n"
        "CoordSys NonEarth Units \"m\"\n"
        "Columns 2\n"
        "  LAYER Char(20)\n"
        "  LABEL Char(40)\n"
        "Data\n"
        "Text \"hello\"\n"
        "  1 1 2 2\n"
        "Point 10 20\n"
        "    Symbol (35,0,12)\n"
        "Arc 0 0 4 4\n"
        "  0 90\n"
        "Line 0 0 5 5\n"
        "Region 1\n"
        "  3\n"
        "0 0\n"
        "1 0\n"
        "1 1\n");
    writeTextFile(dir / "a.mid",
        "\"TXT\";\"text row\"\n"
        "\"PTS\";\"a;b \"\"q\"\"\"\n"
        "\"ARCL\";\"arc row\"\n"
        "\"LNS\";\"line row\"\n"
        "\"REG\";\"region row\"\n");
    auto engine = createCadImportExportEngine();
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "a.mif");
    REQUIRE(r.ok());
    CHECK_EQ(r.value->entitiesImported, 3);
    CHECK(hasDiag(r.value->diagnostics, "IMPORT-MIF-UNSUPPORTED"));
    bool pt = false, ln = false, rg = false;
    for (const EntityId id : r.value->createdEntityIds) {
        const auto* g = std::get_if<GeometricPrimitiveEntity>(p.findEntity(id));
        REQUIRE(g != nullptr);
        if (g->kind == GeometricPrimitiveKind::Point) {
            pt = true;
            CHECK(g->base.layer == "PTS");
            CHECK(g->text == "a;b \"q\"");
        } else if (g->kind == GeometricPrimitiveKind::SingleLine) {
            ln = true;
            CHECK(g->base.layer == "LNS");
            CHECK(g->text == "line row");
        } else if (g->kind == GeometricPrimitiveKind::Polygon) {
            rg = true;
            CHECK(g->base.layer == "REG");
        }
    }
    CHECK(pt);
    CHECK(ln);
    CHECK(rg);
    cleanupDir(dir);
}

TEST_CASE("WP4: exporters escape text (DXF layer/text, CSV label, MIF Text/MID)") {
    const auto dir = makeTempDir("irr_cad_escape");
    auto engine = createCadImportExportEngine();
    Project src = Project::createNew();
    GeometricPrimitiveEntity t;
    t.base.layer = "L:1<x>";
    t.kind = GeometricPrimitiveKind::Text;
    t.points = {{1.0, 2.0}};
    t.text = "a\nb\"c";
    src.addEntity(t);
    GeometricPrimitiveEntity pt;
    pt.base.layer = "P";
    pt.kind = GeometricPrimitiveKind::Point;
    pt.points = {{3.0, 4.0}};
    pt.text = "after";
    src.addEntity(pt);

    // DXF: newline must not split the TEXT value; reserved layer characters are replaced.
    VectorExportOptions eo;
    eo.format = VectorFileFormat::Dxf;
    REQUIRE(engine->exportVectorFile(src, dir / "t.dxf", eo).ok());
    Project back = Project::createNew();
    const auto rd = engine->importVectorFile(back, dir / "t.dxf");
    REQUIRE(rd.ok());
    CHECK_EQ(rd.value->entitiesImported, 2);
    bool sawText = false;
    for (const EntityId id : rd.value->createdEntityIds) {
        const auto* g = std::get_if<GeometricPrimitiveEntity>(back.findEntity(id));
        REQUIRE(g != nullptr);
        if (g->kind == GeometricPrimitiveKind::Text) {
            sawText = true;
            CHECK(g->text == "a b\"c");
            CHECK(g->base.layer == "L_1_x_");
        }
    }
    CHECK(sawText);

    // CSV: label with comma/quote/newline stays one properly quoted record.
    SpotHeightEntity sh;
    sh.position = {1.0, 2.0};
    sh.heightM = 3.0;
    sh.base.userAttributes = "x,\"y\"\nz";
    Project csvSrc = Project::createNew();
    csvSrc.addEntity(sh);
    eo.format = VectorFileFormat::Csv;
    REQUIRE(engine->exportVectorFile(csvSrc, dir / "t.csv", eo).ok());
    Project csvBack = Project::createNew();
    const auto rc = engine->importVectorFile(csvBack, dir / "t.csv");
    REQUIRE(rc.ok());
    REQUIRE((rc.value->spotHeightsCreated) == (1));
    const auto* s = std::get_if<SpotHeightEntity>(csvBack.findEntity(rc.value->createdEntityIds.front()));
    REQUIRE(s != nullptr);
    CHECK(s->base.userAttributes == "x,\"y\" z");

    // MIF: Text string is quoted/escaped; attributes of the following Point stay aligned.
    eo.format = VectorFileFormat::Mif;
    REQUIRE(engine->exportVectorFile(src, dir / "t.mif", eo).ok());
    std::ifstream mifIn(dir / "t.mif", std::ios::binary);
    const std::string mifText((std::istreambuf_iterator<char>(mifIn)), std::istreambuf_iterator<char>());
    CHECK(mifText.find("Text \"a\\nb\"\"c\"\n") != std::string::npos);
    Project mifBack = Project::createNew();
    const auto rm = engine->importVectorFile(mifBack, dir / "t.mif");
    REQUIRE(rm.ok());
    REQUIRE((rm.value->entitiesImported) == (1));
    // (The exported MID carries an ELEV column, so the point comes back as a spot height.)
    const auto* mp = std::get_if<SpotHeightEntity>(mifBack.findEntity(rm.value->createdEntityIds.front()));
    REQUIRE(mp != nullptr);
    CHECK(mp->base.layer == "P");
    CHECK(mp->base.userAttributes == "after");
    CHECK_NEAR(mp->position.x, 3.0, 1e-9);
    cleanupDir(dir);
}

TEST_CASE("WP4: DXF extrusion, bulges, finiteness and unterminated POLYLINE") {
    const auto dir = makeTempDir("irr_cad_dxf_misc");
    auto engine = createCadImportExportEngine();

    // ARC with extrusion (0,0,-1): OCS center x=5 -> WCS x=-5; angles 0..90 -> 90..180.
    writeTextFile(dir / "ext.dxf", dxfDoc(
        "0\nARC\n8\nA\n10\n5\n20\n1\n30\n0\n40\n2\n50\n0\n51\n90\n210\n0\n220\n0\n230\n-1\n"));
    Project p1 = Project::createNew();
    const auto r1 = engine->importVectorFile(p1, dir / "ext.dxf");
    REQUIRE(r1.ok());
    REQUIRE((r1.value->entitiesImported) == (1));
    const auto* arc = std::get_if<GeometricPrimitiveEntity>(p1.findEntity(r1.value->createdEntityIds.front()));
    REQUIRE(arc != nullptr);
    CHECK_NEAR(arc->points[0].x, -5.0, 1e-9);
    CHECK_NEAR(arc->points[0].y, 1.0, 1e-9);
    CHECK_NEAR(arc->startAngleDeg, 90.0, 1e-9);
    CHECK_NEAR(arc->includedAngleDeg, 90.0, 1e-9);

    // CIRCLE radius 0 is rejected with a diagnostic.
    writeTextFile(dir / "circ.dxf", dxfDoc(
        "0\nCIRCLE\n8\nA\n10\n1\n20\n1\n40\n0\n0\nCIRCLE\n8\nA\n10\n1\n20\n1\n40\n3\n"));
    Project p2 = Project::createNew();
    const auto r2 = engine->importVectorFile(p2, dir / "circ.dxf");
    REQUIRE(r2.ok());
    CHECK_EQ(r2.value->entitiesImported, 1);
    CHECK(hasDiag(r2.value->diagnostics, "DXF-CIRCLE-INVALID"));

    // LWPOLYLINE with bulge 1 from (0,0) to (2,0): CCW semicircle below the chord, centre (1,0), R=1.
    writeTextFile(dir / "bulge.dxf", dxfDoc(
        "0\nLWPOLYLINE\n8\nA\n90\n2\n70\n0\n10\n0\n20\n0\n42\n1\n10\n2\n20\n0\n"));
    Project p3 = Project::createNew();
    const auto r3 = engine->importVectorFile(p3, dir / "bulge.dxf");
    REQUIRE(r3.ok());
    const auto* pl = std::get_if<GeometricPrimitiveEntity>(p3.findEntity(r3.value->createdEntityIds.front()));
    REQUIRE(pl != nullptr);
    CHECK(pl->points.size() > 20);
    double minY = 0.0;
    for (const auto& q : pl->points) {
        CHECK_NEAR(std::hypot(q.x - 1.0, q.y), 1.0, 1e-9);
        minY = std::min(minY, q.y);
    }
    CHECK_NEAR(minY, -1.0, 1e-3);
    CHECK_NEAR(pl->points.front().x, 0.0, 1e-12);
    CHECK_NEAR(pl->points.back().x, 2.0, 1e-12);

    // POLYLINE without SEQEND must not swallow the following LINE.
    writeTextFile(dir / "noseq.dxf", dxfDoc(
        "0\nPOLYLINE\n8\nA\n66\n1\n70\n0\n"
        "0\nVERTEX\n8\nA\n10\n0\n20\n0\n"
        "0\nVERTEX\n8\nA\n10\n1\n20\n0\n"
        "0\nVERTEX\n8\nA\n10\n2\n20\n1\n"
        "0\nLINE\n8\nB\n10\n10\n20\n10\n11\n20\n21\n10\n"));
    Project p4 = Project::createNew();
    const auto r4 = engine->importVectorFile(p4, dir / "noseq.dxf");
    REQUIRE(r4.ok());
    REQUIRE((r4.value->entitiesImported) == (2));
    const auto* poly = std::get_if<GeometricPrimitiveEntity>(p4.findEntity(r4.value->createdEntityIds[0]));
    const auto* line = std::get_if<GeometricPrimitiveEntity>(p4.findEntity(r4.value->createdEntityIds[1]));
    REQUIRE(poly != nullptr);
    REQUIRE(line != nullptr);
    CHECK_EQ(poly->points.size(), static_cast<std::size_t>(3));
    CHECK_NEAR(poly->points[2].y, 1.0, 1e-12);
    CHECK(line->kind == GeometricPrimitiveKind::SingleLine);
    CHECK_NEAR(line->points[0].x, 10.0, 1e-12);
    CHECK_NEAR(line->points[1].x, 20.0, 1e-12);
    cleanupDir(dir);
}

TEST_CASE("WP4: DWG round trip keeps open polylines open and closed ones closed") {
    const auto dir = makeTempDir("irr_cad_dwg_closed");
    auto engine = createCadImportExportEngine();
    Project src = Project::createNew();
    GeometricPrimitiveEntity open;
    open.kind = GeometricPrimitiveKind::Polyline;
    open.points = {{0.0, 0.0}, {5.0, 0.0}, {5.0, 5.0}};
    open.closed = false;
    src.addEntity(open);
    GeometricPrimitiveEntity closed;
    closed.kind = GeometricPrimitiveKind::Polyline;
    closed.points = {{10.0, 0.0}, {15.0, 0.0}, {15.0, 5.0}};
    closed.closed = true;
    src.addEntity(closed);
    VectorExportOptions eo;
    eo.format = VectorFileFormat::Dwg;
    REQUIRE(engine->exportVectorFile(src, dir / "c.dwg", eo).ok());
    Project back = Project::createNew();
    const auto r = engine->importVectorFile(back, dir / "c.dwg");
    REQUIRE(r.ok());
    REQUIRE((r.value->entitiesImported) == (2));
    for (const EntityId id : r.value->createdEntityIds) {
        const auto* g = std::get_if<GeometricPrimitiveEntity>(back.findEntity(id));
        REQUIRE(g != nullptr);
        CHECK_EQ(g->closed, g->points.front().x >= 10.0);
    }
    cleanupDir(dir);
}

TEST_CASE("WP4: default contour height is converted from the source unit in DXF and CSV") {
    const auto dir = makeTempDir("irr_cad_defheight");
    auto engine = createCadImportExportEngine();
    ImportExportSettings st;
    st.importAsContours = true;
    st.sourceUnit = LengthUnit::Foot;
    st.defaultContourHeightM = 10.0;  // source units (feet) like SHP/MIF/DWG

    writeTextFile(dir / "h.dxf", dxfDoc("0\nPOINT\n8\nA\n10\n0\n20\n0\n30\n0\n"));
    Project p1 = Project::createNew();
    const auto r1 = engine->importVectorFile(p1, dir / "h.dxf", st);
    REQUIRE(r1.ok());
    const auto* s1 = std::get_if<SpotHeightEntity>(p1.findEntity(r1.value->createdEntityIds.front()));
    REQUIRE(s1 != nullptr);
    CHECK_NEAR(s1->heightM, 3.048, 1e-9);

    writeTextFile(dir / "h.csv", "1,2\n");
    Project p2 = Project::createNew();
    const auto r2 = engine->importVectorFile(p2, dir / "h.csv", st);
    REQUIRE(r2.ok());
    const auto* s2 = std::get_if<SpotHeightEntity>(p2.findEntity(r2.value->createdEntityIds.front()));
    REQUIRE(s2 != nullptr);
    CHECK_NEAR(s2->heightM, 3.048, 1e-9);
    cleanupDir(dir);
}

TEST_CASE("WP4: semicolon CSV with decimal comma imports; unparsable CSV fails loudly") {
    const auto dir = makeTempDir("irr_cad_csv_semicolon");
    auto engine = createCadImportExportEngine();

    writeTextFile(dir / "de.csv", "X;Y;Z;Label\n10,5;20,25;3,5;BM1\n11.5;21;4;BM2\n");
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "de.csv");
    REQUIRE(r.ok());
    REQUIRE((r.value->spotHeightsCreated) == (2));
    const auto* a = std::get_if<SpotHeightEntity>(p.findEntity(r.value->createdEntityIds[0]));
    const auto* b = std::get_if<SpotHeightEntity>(p.findEntity(r.value->createdEntityIds[1]));
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK_NEAR(a->position.x, 10.5, 1e-12);
    CHECK_NEAR(a->position.y, 20.25, 1e-12);
    CHECK_NEAR(a->heightM, 3.5, 1e-12);
    CHECK(a->base.userAttributes == "BM1");
    CHECK_NEAR(b->position.x, 11.5, 1e-12);

    writeTextFile(dir / "bad.csv", "X,Y\nfoo,bar\nbaz,qux\n");
    Project q = Project::createNew();
    const auto rq = engine->importVectorFile(q, dir / "bad.csv");
    CHECK(!rq.ok());
    CHECK(rq.error == ErrorCode::ParseError);
    cleanupDir(dir);
}

TEST_CASE("WP4: -10,000 no-elevation sentinel, Douglas-Peucker and the 32,750-segment warning") {
    const auto dir = makeTempDir("irr_cad_import_contours");
    auto engine = createCadImportExportEngine();
    ImportExportSettings st;
    st.importAsContours = true;

    writeTextFile(dir / "pts.csv", "1,2,-10000\n3,4,5\n5,6,-20000\n");
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "pts.csv", st);
    REQUIRE(r.ok());
    CHECK_EQ(r.value->spotHeightsCreated, 1);
    CHECK(hasDiag(r.value->diagnostics, "IMPORT-NO-ELEVATION"));

    // Douglas-Peucker: the 0.01 m wiggle disappears with a 0.1 m tolerance, the 5 m corner stays.
    writeTextFile(dir / "dp.dxf", dxfDoc(
        "0\nLWPOLYLINE\n8\nC\n90\n6\n70\n0\n38\n100\n"
        "10\n0\n20\n0\n10\n1\n20\n0.01\n10\n2\n20\n0\n10\n3\n20\n0.01\n10\n4\n20\n0\n"
        "10\n4\n20\n5\n"));
    st.contourSimplifyToleranceM = 0.1;
    Project q = Project::createNew();
    const auto rq = engine->importVectorFile(q, dir / "dp.dxf", st);
    REQUIRE(rq.ok());
    const auto* c = std::get_if<ContourEntity>(q.findEntity(rq.value->createdEntityIds.front()));
    REQUIRE(c != nullptr);
    REQUIRE((c->vertices.size()) == (static_cast<std::size_t>(3)));
    CHECK_NEAR(c->vertices[1].x, 4.0, 1e-12);
    CHECK_NEAR(c->vertices[1].y, 0.0, 1e-12);

    // 32,760 vertices in one grouped CSV contour -> 32,759 segments -> warning.
    std::string big = "ID,X,Y,Z\n";
    for (int i = 0; i < 32760; ++i) {
        big += "C1," + std::to_string(i) + "," + std::to_string(i % 7) + ",10\n";
    }
    writeTextFile(dir / "big.csv", big);
    ImportExportSettings gs;
    gs.importAsContours = true;
    gs.csvGroupedById = true;
    Project g = Project::createNew();
    const auto rg = engine->importVectorFile(g, dir / "big.csv", gs);
    REQUIRE(rg.ok());
    CHECK(hasDiag(rg.value->diagnostics, "IMPORT-CONTOUR-SEGMENTS"));
    cleanupDir(dir);
}


TEST_CASE("R4: DXF TEXT/INSERT honour negative-Z extrusion; tilted normals are skipped with a diagnostic") {
    const auto dir = makeTempDir("irr_cad_r4_extrusion");
    auto engine = createCadImportExportEngine();

    // OCS (0,0,-1): x is mirrored, a rotation r becomes 180 - r.
    writeTextFile(dir / "ext.dxf", dxfDoc(
        "0\nTEXT\n8\nA\n10\n5\n20\n1\n30\n0\n40\n0.5\n1\nHi\n50\n30\n210\n0\n220\n0\n230\n-1\n"
        "0\nINSERT\n8\nA\n2\nBLK\n10\n7\n20\n2\n30\n0\n50\n10\n210\n0\n220\n0\n230\n-1\n"));
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "ext.dxf");
    REQUIRE(r.ok());
    REQUIRE(r.value->createdEntityIds.size() == 2u);
    const auto* t = std::get_if<GeometricPrimitiveEntity>(p.findEntity(r.value->createdEntityIds[0]));
    const auto* ins = std::get_if<GeometricPrimitiveEntity>(p.findEntity(r.value->createdEntityIds[1]));
    REQUIRE(t != nullptr);
    REQUIRE(ins != nullptr);
    CHECK_NEAR(t->points[0].x, -5.0, 1e-9);
    CHECK_NEAR(t->points[0].y, 1.0, 1e-9);
    CHECK_NEAR(t->rotationDeg, 150.0, 1e-9);
    CHECK_NEAR(ins->points[0].x, -7.0, 1e-9);
    CHECK_NEAR(ins->rotationDeg, 170.0, 1e-9);

    // Tilted normal (0.6, 0, 0.8): cannot be shown in plan -> skipped + diagnostic; the plain
    // entity after it still imports.
    writeTextFile(dir / "tilt.dxf", dxfDoc(
        "0\nCIRCLE\n8\nA\n10\n1\n20\n1\n40\n3\n210\n0.6\n220\n0\n230\n0.8\n"
        "0\nTEXT\n8\nA\n10\n1\n20\n1\n40\n0.5\n1\nT\n210\n0\n220\n0.6\n230\n0.8\n"
        "0\nCIRCLE\n8\nA\n10\n2\n20\n2\n40\n1\n"));
    Project q = Project::createNew();
    const auto rq = engine->importVectorFile(q, dir / "tilt.dxf");
    REQUIRE(rq.ok());
    CHECK_EQ(rq.value->entitiesImported, 1);
    CHECK(hasDiag(rq.value->diagnostics, "CAD-EXTRUSION-TILTED"));
    cleanupDir(dir);
}

TEST_CASE("R4: TAB-delimited CSV with decimal commas imports") {
    const auto dir = makeTempDir("irr_cad_r4_tabcsv");
    auto engine = createCadImportExportEngine();
    writeTextFile(dir / "tab.txt", "X\tY\tZ\n10,5\t20,25\t3,5\n11.5\t21\t4\n");
    Project p = Project::createNew();
    const auto r = engine->importVectorFile(p, dir / "tab.txt");
    REQUIRE(r.ok());
    REQUIRE(r.value->spotHeightsCreated == 2);
    const auto* a = std::get_if<SpotHeightEntity>(p.findEntity(r.value->createdEntityIds[0]));
    REQUIRE(a != nullptr);
    CHECK_NEAR(a->position.x, 10.5, 1e-12);
    CHECK_NEAR(a->position.y, 20.25, 1e-12);
    CHECK_NEAR(a->heightM, 3.5, 1e-12);
    cleanupDir(dir);
}

TEST_CASE("R4: DXF export keeps sanitized layer names unique (A/B vs A_B)") {
    const auto dir = makeTempDir("irr_cad_r4_layers");
    auto engine = createCadImportExportEngine();
    Project src = Project::createNew();
    for (const char* name : {"A/B", "A_B"}) {
        Layer l;
        l.name = name;
        l.isBuiltIn = false;
        l.show = true;
        l.print = true;
        src.layers.push_back(l);
        GeometricPrimitiveEntity g;
        g.base.layer = name;
        g.kind = GeometricPrimitiveKind::SingleLine;
        g.points = {{0.0, 0.0}, {1.0, 1.0}};
        src.addEntity(g);
    }
    const auto out = dir / "layers.dxf";
    REQUIRE(engine->exportVectorFile(src, out).ok());

    Project dst = Project::createNew();
    const auto imp = engine->importVectorFile(dst, out);
    REQUIRE(imp.ok());
    std::map<std::string, int> perLayer;
    for (const auto& [id, ent] : dst.entities) {
        (void)id;
        if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&ent)) {
            ++perLayer[g->base.layer];
        }
    }
    CHECK_EQ(perLayer.size(), std::size_t{2});
    CHECK_EQ(perLayer["A_B"], 1);
    CHECK_EQ(perLayer["A_B_2"], 1);
    cleanupDir(dir);
}

TEST_CASE("R4: convertLinesToPipes is all-or-nothing per source line") {
    Project proj = Project::createNew();
    GeometricPrimitiveEntity line;
    line.kind = GeometricPrimitiveKind::Polyline;
    // Second segment (0.1 m) is below the 0.25 m snap tolerance: it collapses onto the shared
    // junction and cannot be placed as a pipe.
    line.points = {{0.0, 0.0}, {10.0, 0.0}, {10.1, 0.0}};
    const EntityId lineId = proj.addEntity(line);

    auto engine = createCadImportExportEngine();
    GeometryConversionOptions opts;
    opts.snapToleranceM = 0.25;
    opts.catalogPipeId = "PIPE-25";

    const auto countPipes = [&]() {
        int n = 0;
        for (const auto& [id, ent] : proj.entities) {
            (void)id;
            if (std::holds_alternative<PipeEntity>(ent)) ++n;
        }
        return n;
    };
    const std::size_t entitiesBefore = proj.entities.size();
    const auto r1 = engine->convertLinesToPipes(proj, {lineId}, opts);
    REQUIRE(r1.ok());
    if (r1.value->convertedCount == 1) {
        // The placement engine accepted every segment: the source line is gone, no leftovers.
        CHECK(proj.findEntity(lineId) == nullptr);
        CHECK_EQ(countPipes(), 2);
    } else {
        // Partial failure: nothing may remain of the partial conversion; the source is kept.
        CHECK_EQ(r1.value->skippedCount, 1);
        CHECK(proj.findEntity(lineId) != nullptr);
        CHECK_EQ(countPipes(), 0);
        CHECK_EQ(proj.entities.size(), entitiesBefore);
        CHECK(r1.value->createdEntityIds.empty());
        // Re-running cannot duplicate anything.
        const auto r2 = engine->convertLinesToPipes(proj, {lineId}, opts);
        REQUIRE(r2.ok());
        CHECK_EQ(proj.entities.size(), entitiesBefore);
    }
}

TEST_CASE("R4: DWG export/import works through a folder with non-ANSI characters") {
    const auto base = makeTempDir("irr_cad_r4_dwg_unicode");
    const auto dir = base / std::filesystem::path(u8"\u00F6nt\u00F6z\u00E9s_\u0171_\u704C\u6E89");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    REQUIRE(!ec);
    auto engine = createCadImportExportEngine();

    Project src = Project::createNew();
    GeometricPrimitiveEntity line;
    line.kind = GeometricPrimitiveKind::SingleLine;
    line.points = {{0.0, 0.0}, {12.5, 4.0}};
    src.addEntity(line);

    const auto out = dir / std::filesystem::path(u8"terv_\u0151.dwg");
    VectorExportOptions dwgOpts;
    dwgOpts.format = VectorFileFormat::Dwg;
    const auto ex = engine->exportVectorFile(src, out, dwgOpts);
    REQUIRE(ex.ok());
    CHECK(std::filesystem::exists(out));
    {
        std::ifstream ifs(out, std::ios::binary);
        std::string header(6, '\0');
        ifs.read(header.data(), 6);
        CHECK(header.compare(0, 6, "AC1015") == 0);
    }
    // No stray temp files next to the result.
    int files = 0;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        (void)e;
        ++files;
    }
    CHECK_EQ(files, 1);

    Project dst = Project::createNew();
    const auto imp = engine->importVectorFile(dst, out);
    REQUIRE(imp.ok());
    CHECK(imp.value->entitiesImported >= 1);
    cleanupDir(base);
}
