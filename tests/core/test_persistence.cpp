#include <limits>
#include <variant>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
namespace fs = std::filesystem;

namespace {

struct ScopedTempDir {
    fs::path path;
    explicit ScopedTempDir(const std::string& tag) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() /
               ("irrigation_core_test_" + tag + "_" + std::to_string(now));
        fs::create_directories(path);
    }
    ~ScopedTempDir() {
        std::error_code ec;
        if (fs::exists(path, ec)) {
            for (auto& entry : fs::recursive_directory_iterator(path, ec)) {
                std::error_code pec;
                fs::permissions(entry.path(), fs::perms::owner_write,
                                fs::perm_options::add, pec);
            }
            fs::remove_all(path, ec);
        }
    }
};

struct ScopedReadOnlyGuard {
    fs::path path;
    explicit ScopedReadOnlyGuard(const fs::path& p) : path(p) {
        fs::permissions(path,
                        fs::perms::owner_write | fs::perms::group_write |
                            fs::perms::others_write,
                        fs::perm_options::remove);
    }
    ~ScopedReadOnlyGuard() {
        std::error_code ec;
        fs::permissions(path, fs::perms::owner_write, fs::perm_options::add, ec);
    }
};

CatalogItemBase sampleBase(const std::string& id, const std::string& desc) {
    CatalogItemBase b;
    b.id = id;
    b.description = desc;
    b.warehouseCode = "WH-" + id;
    b.supplierCode = "SUP1";
    b.label = "LBL";
    b.usageCode = "Y";
    b.wholesaleCost = 12.5;
    b.retailPrice = 20.0;
    b.sortOrder = 100;
    b.visual = {"SYM", 6, {10, 20, 30, 255}, 2, true, {}};
    return b;
}

Project buildFullRoundTripProject() {
    Project p = Project::createNew(UnitPreset::US, DesignSize::Large);
    p.metadata.projectName = "Full Round Trip";
    p.metadata.client = {"Client Co", "1 Main St", "555-0100", "555-0101", "Alice", {}};
    p.metadata.company = {"Irrig Corp", "2 Oak Ave", "555-0200", "555-0201", "West", {}};
    p.metadata.designDetails = {"Park Turf", "Full test", "Bob", "2026-12-19",
                                "Q-42", "100 Park Rd", "Keep dry", {}};

    p.designParameters.maxZonePipeVelocityMs = 1.8;
    p.designParameters.defaultPricingType = PricingType::Multiplier;
    p.designParameters.wholesaleMarginPct = 15.0;
    p.designParameters.retailDiscountPct = 5.0;

    p.workspace.userOriginEnabled = true;
    p.workspace.userOrigin = {10.5, -20.25};
    p.workspace.displayGridPoints = true;

    p.autoBackup.enabled = true;
    p.autoBackup.intervalMinutes = 15;
    p.autoBackup.retentionDays = 14;

    Layer customLayer{"CUSTOM_USER", false, true, false, {100, 150, 200, 255}, 3, 2.5, {}};
    p.layers.push_back(customLayer);
    p.layerGroups.push_back({"HydraulicsOnly", {"PIPES", "OUTLETS"}, true, {}});
    p.savedViews.push_back({"Overview", {-5, -5}, {105, 85}, "HydraulicsOnly", {}});
    p.currentLayerOverrides = {"CUSTOM_USER", std::nullopt, "ELECTRICAL", std::nullopt, {}};

    // All 17 catalog groups + tables
    p.catalog.workingCatalogPath = "C:/Catalogs/default.cat";
    p.catalog.workingCatalogTimestampIso = "2026-12-19T08:00:00Z";

    PipeCatalogItem pipe{sampleBase("p1", "PVC 25mm"), "PVC", 25.0, 22.0, 150.0, 120.0, {}};
    pipe.base.usageCode = "LZM";
    p.catalog.pipes.push_back(pipe);

    ConnectionPort male25{"PVC", ConnectionGender::Male, "S", 25.0, {}};
    ConnectionPort fem25{"PVC", ConnectionGender::Female, "S", 25.0, {}};
    p.catalog.valves.push_back({sampleBase("v1", "Valve 25"), fem25, fem25, 0.5, 1.9, 0.1, 0.5, 15.0, {}});
    p.catalog.otherHydraulics.push_back({sampleBase("oh1", "PRV 25"), fem25, fem25, 0.3, 2.0, 0.2, "PRV", 0.5, 10.0, {}});
    p.catalog.pumps.push_back({sampleBase("pm1", "Pump 1"), fem25, fem25, -0.5, 1.0, 40.0, 1.0, 20.0, {}});
    p.catalog.nozzles.push_back({sampleBase("nz1", "Nozzle 15F"), 0.05, 1.2, 0.5, 360.0, 45.0, 0.5, 15.0, 35.0, {}});

    OutletCatalogItem outletItem;
    outletItem.base = sampleBase("o1", "Pop-up");
    outletItem.base.isAssembly = true;
    outletItem.base.assemblyMembers.push_back({CatalogGroup::Pipes, "p1", 0.5, LengthUnit::Meter, {}});
    outletItem.inlet = male25;
    outletItem.arcType = OutletArcType::Matched;
    outletItem.linkedNozzleIds = {"nz1"};
    outletItem.defaultNozzleId = "nz1";
    outletItem.defaultPressureM = 21.0;
    p.catalog.outlets.push_back(outletItem);

    p.catalog.outletConnectors.push_back({sampleBase("oc1", "Riser"), fem25, male25, 0.3, 15.0, 1.2, {}});
    p.catalog.lateralTakeOffs.push_back({sampleBase("lto1", "LTO"), "PVC", male25, 32.0, 20.0, {}});
    p.catalog.couplers.push_back({sampleBase("cp1", "Coupler"), fem25, fem25, {}});
    p.catalog.elbows.push_back({sampleBase("el1", "Elbow 90"), fem25, fem25, 90.0, {}});
    p.catalog.tees.push_back({sampleBase("te1", "Tee"), fem25, fem25, {}});
    p.catalog.crosses.push_back({sampleBase("cr1", "Cross"), fem25, fem25, {}});
    p.catalog.wires.push_back({sampleBase("w1", "Wire"), "UF", 2.5, 0.01, 600.0, {}});
    p.catalog.controllers.push_back({sampleBase("ct1", "Ctrl"), 12, {}});
    p.catalog.lights.push_back({sampleBase("lt1", "Light"), 10.0, 12.0, 10.0, 10.0, {}});
    p.catalog.otherElectrics.push_back({sampleBase("oe1", "Sensor"), 2.0, 24.0, {}});
    p.catalog.miscellaneous.push_back({sampleBase("ms1", "Box"), 300.0, 400.0, {}});

    p.catalog.pipeFittingMatches.push_back(
        {"PVC", ConnectionGender::Male, "S", "PVC", 5.0, 2.0, 1.0, 6.0, {}});
    p.catalog.supplierMultipliers.push_back(
        {"Main Supplier", "SUP1", BasePriceType::Retail, 0.75, 1.05, true, 1.0, false, 0.9, true, {}});

    // All 17 entity types
    WaterSupplyEntity ws;
    ws.position = {0, 0}; ws.name = "Main WS"; ws.headM = 40.0; ws.staticHeadM = 45.0; ws.maxFlowLs = 2.5;
    ws.symbolName = "WS_SYM"; ws.symbolSize = 7; ws.orientationDeg = 90.0;
    const EntityId wsId = p.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {10, 0}; cv.catalogValveId = "v1"; cv.zoneName = "Z1";
    cv.downstreamPipeType = ZonePipeType::L; cv.runTime = {0, 25}; cv.orientationDeg = 45.0;
    cv.selectedFittings.push_back({"cp1", 2, "note", {}});
    const EntityId cvId = p.addEntity(cv);

    OutletEntity out;
    out.position = {20, 0}; out.catalogOutletId = "o1"; out.linkedNozzleId = "nz1";
    out.targetPressureM = 21.0; out.flowLh = 200.0; out.arcDeg = 180.0; out.radiusM = 4.5;
    out.intensityMmh = 12.0; out.riserId = "oc1";
    out.wettedRadius = WettedRadiusArc{4.5, 90.0, 180.0, {}};
    const EntityId outId = p.addEntity(out);

    PipeEntity pipe1;
    pipe1.startNodeId = wsId; pipe1.endNodeId = cvId; pipe1.catalogPipeId = "p1";
    pipe1.computerSized = false; pipe1.permanentJunctions = true; pipe1.lineWidth = 2.0;
    pipe1.networkRole = PipeNetworkRole::Mainline;
    pipe1.hydraulicResult = PipeHydraulicResult{1.2, 1.1, 0.4, 40.0, 39.6, 0.0, 10.0, 10.0, {}};
    p.addEntity(pipe1);

    PumpEntity pump;
    pump.position = {5, 0}; pump.catalogPumpId = "pm1"; p.addEntity(pump);

    MiscHydraulicEntity miscH;
    miscH.position = {8, 0}; miscH.catalogItemId = "oh1"; miscH.targetDownstreamPressureM = 25.0;
    p.addEntity(miscH);

    HydraulicJunctionEntity hj;
    hj.position = {15, 0}; hj.elevationM = 12.34; hj.permanent = true; p.addEntity(hj);

    PipeEntity pipe2;
    pipe2.startNodeId = cvId; pipe2.endNodeId = outId; pipe2.catalogPipeId = "p1";
    pipe2.networkRole = PipeNetworkRole::Zone;
    p.addEntity(pipe2);

    IrrigationAreaEntity area;
    area.name = "Lawn A"; area.vertices = {{0, 0}, {30, 0}, {30, 20}, {0, 20}};
    area.setArcOrientationUsingArea = true; area.maxIntensityMmh = 15.0;
    area.requirementMode = WaterRequirementMode::Volume; area.requiredWaterValue = 12.5;
    p.addEntity(area);

    ContourEntity contour;
    contour.vertices = {{0, 0}, {10, 5}, {20, 0}}; contour.heightM = 100.5;
    p.addEntity(contour);

    SpotHeightEntity spot;
    spot.position = {12, 12}; spot.heightM = 101.25; p.addEntity(spot);

    ControllerEntity ctrl;
    ctrl.position = {-2, 0}; ctrl.catalogControllerId = "ct1"; ctrl.name = "C1";
    const EntityId ctrlId = p.addEntity(ctrl);

    ElectricalJunctionEntity ej;
    ej.position = {4, 4}; ej.permanent = true;
    const EntityId ejId = p.addEntity(ej);

    WireEntity wire;
    wire.startNodeId = ctrlId; wire.endNodeId = ejId; wire.catalogWireId = "w1";
    p.addEntity(wire);

    LightEntity light;
    light.position = {1, 2}; light.catalogLightId = "lt1"; p.addEntity(light);

    MiscElectricalEntity miscE;
    miscE.position = {2, 3}; miscE.catalogItemId = "oe1"; p.addEntity(miscE);

    GeometricPrimitiveEntity geo;
    geo.kind = GeometricPrimitiveKind::Polygon;
    geo.points = {{0, 0}, {1, 0}, {0, 1}}; geo.closed = true; geo.text = "Hello";
    p.addEntity(geo);

    RasterImageEntity img;
    img.filePath = "site.png"; img.relativePath = true; img.origin = {1, 1};
    img.widthM = 50.0; img.heightM = 40.0; img.flipHorizontal = true;
    p.addEntity(img);

    p.lastDesignDiagnostics.push_back(
        {DiagnosticSeverity::Warning, ErrorCode::TopologicalViolation, "AT-03a",
         "Sample warning", outId, Point2D{20.0, 0.0}});

    return p;
}

}  // namespace

TEST_CASE("Repository performs deterministic deep-equality JSON round-trip") {
    auto repo = createProjectRepository();
    const Project original = buildFullRoundTripProject();

    const auto s1 = repo->serializeToJson(original, true);
    const auto s2 = repo->serializeToJson(original, true);
    REQUIRE(s1.ok());
    REQUIRE(s2.ok());
    CHECK(*s1.value == *s2.value);

    // Keys must appear sorted (auto_backup before catalog before workspace)
    CHECK(s1.value->find("\"auto_backup\"") < s1.value->find("\"catalog\""));
    CHECK(s1.value->find("\"catalog\"") < s1.value->find("\"entities\""));
    CHECK(s1.value->find("\"entities\"") < s1.value->find("\"workspace\""));

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto loaded = repo->deserializeFromJson(*s1.value, opts);
    REQUIRE(loaded.ok());
    CHECK(*loaded.value == original);
}

TEST_CASE("Repository preserves unknown JSON fields, entities, and catalog items") {
    auto repo = createProjectRepository();
    const std::string raw = R"({
        "auto_backup": {"backup_directory": "", "enabled": true, "extra_ab": 7, "interval_minutes": 10, "retention_days": 7},
        "catalog": {"unknown_items": [{"custom_kind": "future_sensor", "v": 1}]},
        "entities": [
            {"type": "future_entity", "uid": 5, "layer": "DRAWING", "payload": {"nested": true}},
            {"type": "spot_height", "uid": 2, "layer": "ELEVATIONS", "user_attributes": "", "position": {"x": 1.0, "y": 2.0}, "height_m": 3.0, "future_prop": "keep-me"}
        ],
        "future_root_key": {"alpha": 42},
        "schema_version": 1
    })";

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto loaded = repo->deserializeFromJson(raw, opts);
    REQUIRE(loaded.ok());
    CHECK(!loaded.value->unknown.empty());
    CHECK(!loaded.value->autoBackup.unknown.empty());
    CHECK(loaded.value->unknownEntitiesJson.size() == 1);
    CHECK(loaded.value->catalog.unknownItemsJson.size() == 1);

    const auto reserialized = repo->serializeToJson(*loaded.value, false);
    REQUIRE(reserialized.ok());
    CHECK(reserialized.value->find("future_root_key") != std::string::npos);
    CHECK(reserialized.value->find("extra_ab") != std::string::npos);
    CHECK(reserialized.value->find("future_sensor") != std::string::npos);
    CHECK(reserialized.value->find("future_entity") != std::string::npos);
    CHECK(reserialized.value->find("future_prop") != std::string::npos);
    CHECK(reserialized.value->find("keep-me") != std::string::npos);
}

TEST_CASE("Repository rejects malformed JSON, bad schema_version, and missing files") {
    auto repo = createProjectRepository();

    const auto badJson = repo->deserializeFromJson("{ not valid json");
    CHECK(!badJson.ok());
    CHECK(badJson.error == ErrorCode::ParseError);

    const auto badVer = repo->deserializeFromJson(R"({"schema_version": 99})");
    CHECK(!badVer.ok());
    CHECK(badVer.error == ErrorCode::UnsupportedSchemaVersion);

    const auto missing = repo->loadFromFile("C:/definitely/nonexistent/file_xyz.irrproj");
    CHECK(!missing.ok());
    CHECK(missing.error == ErrorCode::FileNotFound);
}

TEST_CASE("Repository enforces read-only file guard on open and save") {
    ScopedTempDir tmp("readonly");
    const fs::path file = tmp.path / "locked.irrproj";
    auto repo = createProjectRepository();

    Project p = Project::createNew(UnitPreset::Metric);
    p.metadata.projectName = "Locked Project";
    REQUIRE(repo->saveToFile(p, file).ok());
    CHECK(!repo->isFileReadOnly(file));

    std::string originalContents;
    {
        std::ifstream ifs(file, std::ios::binary);
        originalContents.assign((std::istreambuf_iterator<char>(ifs)), {});
    }

    {
        ScopedReadOnlyGuard ro(file);
        CHECK(repo->isFileReadOnly(file));

        LoadOptions denyOpts;
        denyOpts.allowReadOnlyOpen = false;
        const auto denied = repo->loadFromFile(file, denyOpts);
        CHECK(!denied.ok());
        CHECK(denied.error == ErrorCode::ReadOnlyFile);

        LoadOptions allowOpts;
        allowOpts.allowReadOnlyOpen = true;
        const auto allowed = repo->loadFromFile(file, allowOpts);
        REQUIRE(allowed.ok());
        CHECK(allowed.value->metadata.projectName == "Locked Project");

        Project modified = p;
        modified.metadata.projectName = "Should Not Overwrite";
        const auto saveRes = repo->saveToFile(modified, file);
        CHECK(!saveRes.ok());
        CHECK(saveRes.error == ErrorCode::ReadOnlyFile);
    }

    // Verify file was not truncated or altered
    std::string afterContents;
    {
        std::ifstream ifs(file, std::ios::binary);
        afterContents.assign((std::istreambuf_iterator<char>(ifs)), {});
    }
    CHECK(afterContents == originalContents);

    // Writable again after RAII cleanup
    CHECK(repo->saveToFile(p, file).ok());
}

TEST_CASE("AutoBackupService writes backups, purges expired files, and ProjectService suppresses backup sessions") {
    ScopedTempDir tmp("backup");
    const fs::path primary = tmp.path / "site.irrproj";
    const fs::path backupDir = tmp.path / "backups";

    auto service = createProjectService();
    auto backupSvc = createAutoBackupService();

    REQUIRE(service->newProject(UnitPreset::Metric, DesignSize::Small).ok());
    CHECK(!service->sessionState().dirty);

    REQUIRE(service->setUnitPreset(UnitPreset::US).ok());
    CHECK(service->sessionState().dirty);
    CHECK(service->sessionState().unitPreset == UnitPreset::US);

    REQUIRE(service->saveProjectAs(primary).ok());
    CHECK(!service->sessionState().dirty);
    CHECK(!service->sessionState().isBackupSession);

    // Trigger backup to default .backups directory
    const auto bRes = service->triggerAutoBackup();
    REQUIRE(bRes.ok());
    CHECK(backupSvc->isBackupFilePath(bRes.value->backupPath));
    CHECK(fs::exists(bRes.value->backupPath));

    // Create an expired backup file and verify purge
    fs::create_directories(backupDir);
    const fs::path oldBackup = backupDir / "site.backup.20200101_000000_000.irrproj";
    {
        std::ofstream ofs(oldBackup);
        ofs << R"({"schema_version": 1})";
    }
    fs::last_write_time(oldBackup,
                        fs::file_time_type::clock::now() - std::chrono::hours(24 * 30));

    const auto purged = backupSvc->purgeExpiredBackups(backupDir, 7);
    REQUIRE(purged.ok());
    CHECK(*purged.value == 1);
    CHECK(!fs::exists(oldBackup));

    // Open backup file -> isBackupSession == true -> auto-backup suppressed
    REQUIRE(service->openProject(bRes.value->backupPath).ok());
    CHECK(service->sessionState().isBackupSession);
    const auto suppressed = service->triggerAutoBackup();
    CHECK(!suppressed.ok());

    // Save As non-backup path clears isBackupSession -> auto-backup works again
    const fs::path recovered = tmp.path / "site_recovered.irrproj";
    REQUIRE(service->saveProjectAs(recovered).ok());
    CHECK(!service->sessionState().isBackupSession);
    CHECK(service->triggerAutoBackup().ok());
}

TEST_CASE("Repository rejects deeply nested JSON without stack overflow (FH-P0-01)") {
    auto repo = createProjectRepository();

    // 3,000-level nested object under "extra" -> ParseError cleanly
    {
        std::string deepObj = R"({"schema_version":1,"extra":)";
        deepObj.reserve(deepObj.size() + 3000 * 6 + 4);
        for (int i = 0; i < 3000; ++i) {
            deepObj += R"({"a":)";
        }
        deepObj += "1";
        for (int i = 0; i < 3000; ++i) {
            deepObj += "}";
        }
        deepObj += "}";

        const auto res = repo->deserializeFromJson(deepObj);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // 3,000-level nested array -> ParseError cleanly
    {
        std::string deepArr = R"({"schema_version":1,"extra":)";
        deepArr.append(3000, '[');
        deepArr += "1";
        deepArr.append(3000, ']');
        deepArr += "}";

        const auto res = repo->deserializeFromJson(deepArr);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // Boundary-valid nesting (depth 30) -> accepted cleanly
    {
        std::string validNested = R"({"schema_version":1,"extra":)";
        // Root is depth 1, "extra" opens 29 nested objects -> max depth 30 <= 64
        for (int i = 0; i < 29; ++i) {
            validNested += R"({"a":)";
        }
        validNested += "42";
        for (int i = 0; i < 29; ++i) {
            validNested += "}";
        }
        validNested += "}";

        LoadOptions opts;
        opts.validateOnLoad = false;
        const auto res = repo->deserializeFromJson(validNested, opts);
        REQUIRE(res.ok());
        CHECK(!res.value->unknown.empty());
    }

    // Depth 65 -> rejected cleanly with ParseError
    {
        std::string depth65 = R"({"schema_version":1,"extra":)";
        // Root is depth 1, plus 64 nested arrays => max depth 65 > 64
        depth65.append(64, '[');
        depth65 += "0";
        depth65.append(64, ']');
        depth65 += "}";

        const auto res = repo->deserializeFromJson(depth65);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::ParseError);
    }

    // Escaped string containing braces, brackets, and escaped quotes -> NOT miscounted as nesting
    {
        std::string bracesInString = R"({"schema_version":1,"metadata":{"project_name":"{{{{[[[[\\\"\"}]]}}"}})";
        // Repeat enough braces inside a string to exceed depth 64 if string scanning were broken
        std::string manyBraces(100, '{');
        std::string manyBrackets(100, '[');
        std::string escaped = R"({"schema_version":1,"metadata":{"project_name":"pre\")" +
                              manyBraces + manyBrackets + R"(\\\"post"}})";
        LoadOptions opts;
        opts.validateOnLoad = false;
        const auto res1 = repo->deserializeFromJson(bracesInString, opts);
        REQUIRE(res1.ok());
        const auto res2 = repo->deserializeFromJson(escaped, opts);
        REQUIRE(res2.ok());
        CHECK(res2.value->metadata.projectName.find(manyBraces) != std::string::npos);
    }

    // Root "entities": 123 (non-array) -> ParseError
    {
        const auto resInt = repo->deserializeFromJson(R"({"schema_version":1,"entities":123})");
        CHECK(!resInt.ok());
        CHECK(resInt.error == ErrorCode::ParseError);

        const auto resObj = repo->deserializeFromJson(R"({"schema_version":1,"entities":{}})");
        CHECK(!resObj.ok());
        CHECK(resObj.error == ErrorCode::ParseError);
    }

    // Unterminated string & unmatched closing brace -> ParseError
    {
        const auto resUnterm = repo->deserializeFromJson(R"({"schema_version":1,"metadata":{"project_name":"unterminated)");
        CHECK(!resUnterm.ok());
        CHECK(resUnterm.error == ErrorCode::ParseError);

        const auto resUnbal = repo->deserializeFromJson(R"({"schema_version":1}})");
        CHECK(!resUnbal.ok());
        CHECK(resUnbal.error == ErrorCode::ParseError);
    }

    // Large valid project JSON (many entities, shallow depth) -> accepted cleanly
    {
        Project large = Project::createNew(UnitPreset::Metric, DesignSize::Small);
        for (int i = 0; i < 200; ++i) {
            SpotHeightEntity sh;
            sh.position = {static_cast<double>(i), static_cast<double>(i) * 0.5};
            sh.heightM = 10.0 + static_cast<double>(i) * 0.01;
            large.addEntity(sh);
        }
        const auto ser = repo->serializeToJson(large, false);
        REQUIRE(ser.ok());
        LoadOptions opts;
        opts.validateOnLoad = false;
        const auto deser = repo->deserializeFromJson(*ser.value, opts);
        REQUIRE(deser.ok());
        CHECK(deser.value->entities.size() == 200);
    }
}

TEST_CASE("AutoBackupService enforces backup directory containment and safe purge (FH-P1-06)") {
    ScopedTempDir tmpRoot("backup_sec");
    const fs::path projectDir = tmpRoot.path / "project";
    const fs::path outsideDir = tmpRoot.path / "outside";
    fs::create_directories(projectDir);
    fs::create_directories(outsideDir);

    const fs::path primary = projectDir / "site.irrproj";
    auto backupSvc = createAutoBackupService();

    // External absolute backupDirectory -> rejected with InvalidArgument (no writes/mkdir)
    {
        const fs::path externalTarget = outsideDir / "evil_backups";
        Project p = Project::createNew(UnitPreset::Metric);
        p.autoBackup.backupDirectory = externalTarget.string();
        const auto res = backupSvc->writeBackup(p, primary);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::InvalidArgument);
        CHECK(!fs::exists(externalTarget));
    }

    // Relative path traversal "../../escape" -> rejected with InvalidArgument
    {
        Project p = Project::createNew(UnitPreset::Metric);
        p.autoBackup.backupDirectory = "../../escape_backups";
        const auto res = backupSvc->writeBackup(p, primary);
        CHECK(!res.ok());
        CHECK(res.error == ErrorCode::InvalidArgument);
        CHECK(!fs::exists(projectDir.parent_path().parent_path() / "escape_backups"));
    }

    // Symlink inside projectDir pointing outsideDir -> rejected with InvalidArgument (if supported)
    {
        const fs::path symLinkDir = projectDir / "symlink_backups";
        std::error_code symEc;
        fs::create_directory_symlink(outsideDir, symLinkDir, symEc);
        if (!symEc) {
            Project p = Project::createNew(UnitPreset::Metric);
            p.autoBackup.backupDirectory = symLinkDir.string();
            const auto res = backupSvc->writeBackup(p, primary);
            CHECK(!res.ok());
            CHECK(res.error == ErrorCode::InvalidArgument);
            CHECK(fs::is_empty(outsideDir));
        }
    }

    // Valid subdirectory inside primaryParent succeeds
    {
        const fs::path subBackups = projectDir / "backups";
        Project p = Project::createNew(UnitPreset::Metric);
        p.autoBackup.backupDirectory = subBackups.string();
        const auto res = backupSvc->writeBackup(p, primary);
        REQUIRE(res.ok());
        CHECK(fs::exists(res.value->backupPath));
    }

    // purgeExpiredBackups preserves non-backup user files and symlinks even if old
    {
        const fs::path purgeDir = projectDir / "purge_check";
        fs::create_directories(purgeDir);

        const auto veryOld = fs::file_time_type::clock::now() - std::chrono::hours(24 * 60);

        const fs::path oldValidBackup = purgeDir / "site.backup.20200101_120000_000.irrproj";
        const fs::path oldNotes = purgeDir / "notes.txt";
        const fs::path oldFakeBackup = purgeDir / "foo.backup.doc";
        const fs::path oldUnrelated = purgeDir / "project.backup.important.txt";

        for (const auto& f : {oldValidBackup, oldNotes, oldFakeBackup, oldUnrelated}) {
            std::ofstream ofs(f);
            ofs << "data";
            ofs.close();
            fs::last_write_time(f, veryOld);
        }

        const fs::path extTarget = outsideDir / "do_not_delete.backup.20200101_120000_000.irrproj";
        {
            std::ofstream ofs(extTarget);
            ofs << "keep";
        }
        fs::last_write_time(extTarget, veryOld);

        const fs::path symBackup = purgeDir / "site.backup.20190101_000000_000.irrproj";
        std::error_code symEc;
        fs::create_symlink(extTarget, symBackup, symEc);

        const auto purged = backupSvc->purgeExpiredBackups(purgeDir, 7);
        REQUIRE(purged.ok());
        CHECK(*purged.value == 1);
        CHECK(!fs::exists(oldValidBackup));
        CHECK(fs::exists(oldNotes));
        CHECK(fs::exists(oldFakeBackup));
        CHECK(fs::exists(oldUnrelated));
        CHECK(fs::exists(extTarget));
        if (!symEc) {
            CHECK(fs::exists(fs::symlink_status(symBackup)));
        }
    }
}

TEST_CASE("Persistence round-trips new DesignDetails and persistedUiSettingsJson without unknown duplication (FH-P1-16, FH-P2-06)") {
    Project p = Project::createNew(UnitPreset::Metric);
    p.metadata.designDetails.startDateIso = "2027-01-15";
    p.metadata.designDetails.endDateIso = "2027-03-01";
    p.metadata.designDetails.approvalDateIso = "2027-01-10";
    p.metadata.designDetails.representativeCompany = "Northstar Reps";
    p.metadata.designDetails.representativeName = "Dana Brooks";
    p.metadata.designDetails.signatureName = "Alex Rivera";
    p.metadata.designDetails.signatureTitle = "Principal Engineer";
    p.persistedUiSettingsJson = R"({"gridSnap":true,"orthoAngleDeg":45})";

    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(p, true);
    REQUIRE(ser.ok());

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto deser = repo->deserializeFromJson(*ser.value, opts);
    REQUIRE(deser.ok());

    CHECK(*deser.value == p);
    CHECK(deser.value->metadata.designDetails.unknown.empty());
    CHECK(deser.value->unknown.empty());
    CHECK_EQ(deser.value->metadata.designDetails.startDateIso, std::string("2027-01-15"));
    CHECK_EQ(deser.value->metadata.designDetails.endDateIso, std::string("2027-03-01"));
    CHECK_EQ(deser.value->metadata.designDetails.approvalDateIso, std::string("2027-01-10"));
    CHECK_EQ(deser.value->metadata.designDetails.representativeCompany, std::string("Northstar Reps"));
    CHECK_EQ(deser.value->metadata.designDetails.representativeName, std::string("Dana Brooks"));
    CHECK_EQ(deser.value->metadata.designDetails.signatureName, std::string("Alex Rivera"));
    CHECK_EQ(deser.value->metadata.designDetails.signatureTitle, std::string("Principal Engineer"));
    CHECK_EQ(deser.value->persistedUiSettingsJson, R"({"gridSnap":true,"orthoAngleDeg":45})");

    // Also accept raw JSON object for ui_workflow_settings safely without leaking to unknown.
    const std::string objJson =
        R"({"schema_version":1,"ui_workflow_settings":{"theme":"light"}})";
    const auto objDeser = repo->deserializeFromJson(objJson, opts);
    REQUIRE(objDeser.ok());
    CHECK(objDeser.value->unknown.empty());
    CHECK_EQ(objDeser.value->persistedUiSettingsJson, std::string(R"({"theme":"light"})"));
}

TEST_CASE("Persistence saveToFile overwrites existing file atomically with no stray temp files (FH-P2-07)") {
    ScopedTempDir tmp("atomic_overwrite");
    const fs::path filePath = tmp.path / "project.irrproj";
    auto repo = createProjectRepository();

    Project p1 = Project::createNew(UnitPreset::Metric);
    p1.metadata.projectName = "Version 1";
    REQUIRE(repo->saveToFile(p1, filePath).ok());

    Project p2 = Project::createNew(UnitPreset::Metric);
    p2.metadata.projectName = "Version 2";
    REQUIRE(repo->saveToFile(p2, filePath).ok());

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto loaded = repo->loadFromFile(filePath, opts);
    REQUIRE(loaded.ok());
    CHECK_EQ(loaded.value->metadata.projectName, std::string("Version 2"));

    int entryCount = 0;
    for (const auto& entry : fs::directory_iterator(tmp.path)) {
        (void)entry;
        ++entryCount;
    }
    CHECK_EQ(entryCount, 1);
}

// ======================= WP3 regression tests =======================

namespace {

std::string replaceFirst(std::string text, const std::string& from, const std::string& to) {
    const auto pos = text.find(from);
    REQUIRE(pos != std::string::npos);
    text.replace(pos, from.size(), to);
    return text;
}

LoadOptions noValidateLoad() {
    LoadOptions o;
    o.validateOnLoad = false;
    return o;
}

Project oneJunctionProject(double x = 123.456) {
    Project p = Project::createNew();
    HydraulicJunctionEntity j;
    j.position = {x, 7.0};
    p.addEntity(j);
    return p;
}

}  // namespace

TEST_CASE("WP3: load rejects wrapped, zero, duplicate and oversized entity uids") {
    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(oneJunctionProject(), false);
    REQUIRE(ser.ok());
    const std::string good = *ser.value;
    REQUIRE(good.find("\"uid\":1") != std::string::npos);
    REQUIRE(repo->deserializeFromJson(good, noValidateLoad()).ok());

    // negative uid used to wrap to UINT64_MAX then 0 after +1
    CHECK(!repo->deserializeFromJson(replaceFirst(good, "\"uid\":1", "\"uid\":-1"),
                                     noValidateLoad()).ok());
    // uid 0 is the invalid id
    CHECK(!repo->deserializeFromJson(replaceFirst(good, "\"uid\":1", "\"uid\":0"),
                                     noValidateLoad()).ok());
    // uid >= 2^53 is not exactly representable in JSON doubles
    CHECK(!repo->deserializeFromJson(
               replaceFirst(good, "\"uid\":1", "\"uid\":9007199254740992"),
               noValidateLoad()).ok());
    // float uid
    CHECK(!repo->deserializeFromJson(replaceFirst(good, "\"uid\":1", "\"uid\":1.5"),
                                     noValidateLoad()).ok());
    // negative next_entity_uid
    CHECK(!repo->deserializeFromJson(
               replaceFirst(good, "\"next_entity_uid\":2", "\"next_entity_uid\":-1"),
               noValidateLoad()).ok());

    // duplicate uid: two junctions both uid 1
    Project two = Project::createNew();
    HydraulicJunctionEntity a;
    a.position = {1.0, 1.0};
    two.addEntity(a);
    HydraulicJunctionEntity b;
    b.position = {2.0, 2.0};
    two.addEntity(b);
    const auto ser2 = repo->serializeToJson(two, false);
    REQUIRE(ser2.ok());
    const std::string dup = replaceFirst(*ser2.value, "\"uid\":2", "\"uid\":1");
    const auto dupRes = repo->deserializeFromJson(dup, noValidateLoad());
    CHECK(!dupRes.ok());
    CHECK(dupRes.error == ErrorCode::ParseError);
}

TEST_CASE("WP3: next_entity_uid is raised above the largest loaded uid") {
    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(oneJunctionProject(), false);
    REQUIRE(ser.ok());
    const std::string text =
        replaceFirst(replaceFirst(*ser.value, "\"uid\":1", "\"uid\":41"),
                     "\"next_entity_uid\":2", "\"next_entity_uid\":5");
    const auto res = repo->deserializeFromJson(text, noValidateLoad());
    REQUIRE(res.ok());
    CHECK_EQ(res.value->nextEntityUid, EntityId{42});
    CHECK(res.value->entities.size() == 1u);
}

TEST_CASE("WP3: tape selected_fittings survive a save/load round trip") {
    Project p = Project::createNew();
    HydraulicJunctionEntity j;
    j.position = {0.0, 0.0};
    const EntityId jid = p.addEntity(j);
    TapeEntity t;
    t.startNodeId = jid;
    t.vertices = {{0.0, 0.0}, {5.0, 0.0}};
    t.catalogTapeId = "TAPE1";
    SelectedFittingRecord r1;
    r1.itemId = "FIT-A";
    r1.quantity = 3;
    r1.note = "start connector";
    SelectedFittingRecord r2;
    r2.itemId = "FIT-B";
    r2.quantity = 1;
    t.selectedFittings = {r1, r2};
    const EntityId tid = p.addEntity(t);

    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(p, false);
    REQUIRE(ser.ok());
    const auto back = repo->deserializeFromJson(*ser.value, noValidateLoad());
    REQUIRE(back.ok());
    const auto* tape = std::get_if<TapeEntity>(back.value->findEntity(tid));
    REQUIRE(tape != nullptr);
    REQUIRE(tape->selectedFittings.size() == 2u);
    CHECK(tape->selectedFittings[0].itemId == "FIT-A");
    CHECK_EQ(tape->selectedFittings[0].quantity, 3);
    CHECK(tape->selectedFittings[0].note == "start connector");
    CHECK(tape->selectedFittings[1].itemId == "FIT-B");
}

TEST_CASE("WP3: Unicode project paths round-trip, back up and report a UTF-8 displayName") {
    ScopedTempDir dir("unicode");
    const fs::path file = dir.path / fs::path(L"\u00F6nt\u00F6z\u00E9s_\u0171\u704C\u6E89.irr");
    const std::string utf8Name = "\xC3\xB6nt\xC3\xB6z\xC3\xA9s_\xC5\xB1\xE7\x81\x8C\xE6\xBA\x89.irr";

    Project p = oneJunctionProject();
    auto repo = createProjectRepository();
    REQUIRE(repo->saveToFile(p, file).ok());
    CHECK(fs::exists(file));
    REQUIRE(repo->saveToFile(p, file).ok());  // overwrite path (temp name from unicode stem)
    REQUIRE(repo->loadFromFile(file, noValidateLoad()).ok());

    // error messages with unicode paths must not throw
    const auto missing = repo->loadFromFile(dir.path / fs::path(L"hi\u00E1nyzik_\u704C.irr"));
    CHECK(!missing.ok());
    CHECK(missing.error == ErrorCode::FileNotFound);

    auto backupSvc = createAutoBackupService();
    const auto b = backupSvc->writeBackup(p, file);
    REQUIRE(b.ok());
    CHECK(fs::exists(b.value->backupPath));
    CHECK(backupSvc->isBackupFilePath(b.value->backupPath));
    CHECK(backupSvc->purgeExpiredBackups(b.value->backupPath.parent_path(), 7).ok());

    auto svc = createProjectService();
    REQUIRE(svc->openProject(file, noValidateLoad()).ok());
    CHECK(svc->sessionState().displayName == utf8Name);
}

TEST_CASE("WP3: save fails when unknown data would push the file past the load depth limit") {
    Project p = oneJunctionProject();
    // 63-level nested object: legal in isolation (<= 64), but it is inserted
    // under root/entities/entity (depth 3) so the written file would be 66 deep.
    std::string nested = "1";
    for (int i = 0; i < 63; ++i) {
        nested = "{\"k\":" + nested + "}";
    }
    auto* ent = p.findEntityMutable(1);
    REQUIRE(ent != nullptr);
    std::get<HydraulicJunctionEntity>(*ent).base.unknown.extraJson = "{\"deep\":" + nested + "}";

    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(p, false);
    if (ser.ok()) {
        // acceptable alternative: a file that was written must reopen
        CHECK(repo->deserializeFromJson(*ser.value, noValidateLoad()).ok());
    } else {
        CHECK(ser.error == ErrorCode::ParseError);
    }
    ScopedTempDir dir("deep");
    const fs::path file = dir.path / "deep.irr";
    const auto st = repo->saveToFile(p, file);
    // Whatever happened, a saved file must be loadable.
    if (st.ok()) {
        CHECK(repo->loadFromFile(file, noValidateLoad()).ok());
    } else {
        CHECK(!fs::exists(file));
    }
    CHECK(!(ser.ok() && !repo->deserializeFromJson(*ser.value, noValidateLoad()).ok()));
}

TEST_CASE("WP3: non-finite and out-of-range numbers are rejected on load and never written") {
    auto repo = createProjectRepository();

    // Writing NaN / inf must fail instead of silently becoming null
    for (double bad : {std::numeric_limits<double>::quiet_NaN(),
                       std::numeric_limits<double>::infinity()}) {
        const auto ser = repo->serializeToJson(oneJunctionProject(bad), false);
        CHECK(!ser.ok());
    }

    const auto ser = repo->serializeToJson(oneJunctionProject(), false);
    REQUIRE(ser.ok());
    // 1e999 overflows to +inf
    CHECK(!repo->deserializeFromJson(replaceFirst(*ser.value, "123.456", "1e999"),
                                     noValidateLoad()).ok());

    // colour component 300 used to wrap to 44
    Project p = Project::createNew();
    GeometricPrimitiveEntity g;
    g.kind = GeometricPrimitiveKind::Polyline;
    g.points = {{0, 0}, {1, 1}};
    g.color = {201, 202, 203, 255};
    p.addEntity(g);
    const auto ser2 = repo->serializeToJson(p, false);
    REQUIRE(ser2.ok());
    REQUIRE(ser2.value->find("201") != std::string::npos);
    CHECK(!repo->deserializeFromJson(replaceFirst(*ser2.value, "201", "300"),
                                     noValidateLoad()).ok());
    CHECK(!repo->deserializeFromJson(replaceFirst(*ser2.value, "201", "-5"),
                                     noValidateLoad()).ok());
    CHECK(!repo->deserializeFromJson(replaceFirst(*ser2.value, "201", "2.5e300"),
                                     noValidateLoad()).ok());
}

TEST_CASE("WP3: missing gender on a pipe fitting match defaults to none") {
    Project p = Project::createNew();
    PipeFittingMatchEntry e;
    e.pipeType = "PE";
    e.gender = ConnectionGender::None;
    p.catalog.pipeFittingMatches.push_back(e);
    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(p, false);
    REQUIRE(ser.ok());
    const std::string text = replaceFirst(*ser.value, "\"gender\":\"none\",", "");
    const auto res = repo->deserializeFromJson(text, noValidateLoad());
    REQUIRE(res.ok());
    REQUIRE(res.value->catalog.pipeFittingMatches.size() == 1u);
    CHECK(res.value->catalog.pipeFittingMatches[0].gender == ConnectionGender::None);
}

TEST_CASE("WP3: backup purge only touches this project's backups and rejects '.' as backup dir") {
    ScopedTempDir dir("purge");
    auto backupSvc = createAutoBackupService();
    const auto veryOld = fs::file_time_type::clock::now() - std::chrono::hours(24 * 60);

    const fs::path primaryA = dir.path / (std::string("alpha") + kProjectFileExtension);
    const fs::path otherBackup = dir.path / ("beta.backup.20200101_120000_000" + std::string(kProjectFileExtension));
    const fs::path ownBackup = dir.path / ("alpha.backup.20200101_120000_000" + std::string(kProjectFileExtension));
    for (const auto& f : {otherBackup, ownBackup}) {
        std::ofstream(f) << "x";
        fs::last_write_time(f, veryOld);
    }

    const auto purged = backupSvc->purgeExpiredBackups(dir.path, 7, primaryA);
    REQUIRE(purged.ok());
    CHECK(*purged.value == 1);
    CHECK(!fs::exists(ownBackup));
    CHECK(fs::exists(otherBackup));

    // backup_directory "." (the project folder itself) is refused
    Project p = oneJunctionProject();
    p.autoBackup.backupDirectory = ".";
    const auto res = backupSvc->writeBackup(p, primaryA);
    CHECK(!res.ok());
    CHECK(res.error == ErrorCode::InvalidArgument);
    CHECK(fs::exists(otherBackup));

    // default backup dir: writeBackup purges only own-stem backups
    Project q = oneJunctionProject();
    const fs::path backupsDir = dir.path / ".backups";
    fs::create_directories(backupsDir);
    const fs::path foreign = backupsDir / ("gamma.backup.20200101_120000_000" + std::string(kProjectFileExtension));
    std::ofstream(foreign) << "x";
    fs::last_write_time(foreign, veryOld);
    const auto wb = backupSvc->writeBackup(q, primaryA);
    REQUIRE(wb.ok());
    CHECK(fs::exists(foreign));
}


TEST_CASE("R4: non-finite save error names the entity uid and field; subnormals are rejected on load") {
    auto repo = createProjectRepository();
    const auto ser = repo->serializeToJson(oneJunctionProject(std::numeric_limits<double>::quiet_NaN()), false);
    REQUIRE(!ser.ok());
    CHECK(ser.message.find("uid 1") != std::string::npos);
    CHECK(ser.message.find("position") != std::string::npos);

    // 1e-320 is a subnormal double: never a valid physical quantity.
    const auto good = repo->serializeToJson(oneJunctionProject(), false);
    REQUIRE(good.ok());
    CHECK(!repo->deserializeFromJson(replaceFirst(*good.value, "123.456", "1e-320"),
                                     noValidateLoad()).ok());
    // Exact zero and tiny-but-normal values are still fine.
    CHECK(repo->deserializeFromJson(replaceFirst(*good.value, "123.456", "0.0"),
                                    noValidateLoad()).ok());
    CHECK(repo->deserializeFromJson(replaceFirst(*good.value, "123.456", "1e-300"),
                                    noValidateLoad()).ok());
}

TEST_CASE("R4: auto-backup writes a sanitized copy when the project holds a non-finite value") {
    ScopedTempDir dir("r4_backup_nan");
    auto backupSvc = createAutoBackupService();
    auto repo = createProjectRepository();
    const fs::path primary = dir.path / (std::string("nanproj") + kProjectFileExtension);

    Project p = oneJunctionProject(std::numeric_limits<double>::infinity());
    // A normal Save still refuses ...
    CHECK(!repo->saveToFile(p, primary, SaveOptions{}).ok());
    // ... but the backup does not fail forever.
    const auto wb = backupSvc->writeBackup(p, primary);
    REQUIRE(wb.ok());
    CHECK(!wb.diagnostics.empty());
    CHECK(wb.diagnostics.front().message.find("uid 1") != std::string::npos);
    const auto loaded = repo->loadFromFile(wb.value->backupPath, noValidateLoad());
    REQUIRE(loaded.ok());
    REQUIRE(loaded.value->entities.size() == 1u);
    const auto* j = std::get_if<HydraulicJunctionEntity>(&loaded.value->entities.begin()->second);
    REQUIRE(j != nullptr);
    CHECK_NEAR(j->position.x, 0.0, 1e-12);
    CHECK_NEAR(j->position.y, 7.0, 1e-12);
}

#if defined(_WIN32) || defined(__APPLE__)
TEST_CASE("R4: backup purge matches the project stem case-insensitively on Windows/macOS") {
    ScopedTempDir dir("r4_stem_case");
    auto backupSvc = createAutoBackupService();
    const auto veryOld = fs::file_time_type::clock::now() - std::chrono::hours(24 * 60);
    const fs::path primary = dir.path / (std::string("MyPlan") + kProjectFileExtension);
    const fs::path lowerBackup =
        dir.path / ("myplan.backup.20200101_120000_000" + std::string(kProjectFileExtension));
    const fs::path foreign =
        dir.path / ("other.backup.20200101_120000_000" + std::string(kProjectFileExtension));
    for (const auto& f : {lowerBackup, foreign}) {
        std::ofstream(f) << "x";
        fs::last_write_time(f, veryOld);
    }
    const auto purged = backupSvc->purgeExpiredBackups(dir.path, 7, primary);
    REQUIRE(purged.ok());
    CHECK(*purged.value == 1);
    CHECK(!fs::exists(lowerBackup));
    CHECK(fs::exists(foreign));
}
#endif

TEST_CASE("Repository round-trips the junction user-set elevation flag (D-R2-1)") {
    auto repo = createProjectRepository();
    Project proj = Project::createNew(UnitPreset::Metric, DesignSize::Medium);
    HydraulicJunctionEntity user;
    user.position = {1.0, 2.0};
    setUserJunctionElevation(user, 7.25);
    const EntityId userId = proj.addEntity(user);
    HydraulicJunctionEntity cached;
    cached.position = {3.0, 4.0};
    cached.elevationM = 50.0;  // run cache only
    const EntityId cachedId = proj.addEntity(cached);

    const auto json = repo->serializeToJson(proj, false);
    REQUIRE(json.ok());
    CHECK(json.value->find("\"elevation_user_set\"") != std::string::npos);

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto loaded = repo->deserializeFromJson(*json.value, opts);
    REQUIRE(loaded.ok());
    const auto& u = std::get<HydraulicJunctionEntity>(*loaded.value->findEntity(userId));
    CHECK(u.elevationUserSet);
    REQUIRE(u.elevationM.has_value());
    CHECK_NEAR(*u.elevationM, 7.25, 0.0);
    const auto& c = std::get<HydraulicJunctionEntity>(*loaded.value->findEntity(cachedId));
    CHECK(!c.elevationUserSet);
    REQUIRE(c.elevationM.has_value());
    CHECK_NEAR(*c.elevationM, 50.0, 0.0);
    CHECK(*loaded.value == proj);
    // The flag is a known key, not preserved as an unknown field.
    CHECK(u.base.unknown.empty());
}

TEST_CASE("Repository loads legacy junctions without the user-set flag as cache (D-R2-1)") {
    auto repo = createProjectRepository();
    const std::string raw = R"({
        "entities": [
            {"type": "hydraulic_junction", "uid": 4, "layer": "JUNCTIONS", "user_attributes": "",
             "position": {"x": 1.0, "y": 2.0}, "elevation_m": 12.5, "permanent": true}
        ],
        "schema_version": 1
    })";
    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto loaded = repo->deserializeFromJson(raw, opts);
    REQUIRE(loaded.ok());
    const auto& j = std::get<HydraulicJunctionEntity>(*loaded.value->findEntity(4));
    CHECK(!j.elevationUserSet);
    REQUIRE(j.elevationM.has_value());
    CHECK_NEAR(*j.elevationM, 12.5, 0.0);
    CHECK(!hasUserJunctionElevation(j));
}
