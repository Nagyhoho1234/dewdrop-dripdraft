#include <cmath>
#include <filesystem>
#include <fstream>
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
