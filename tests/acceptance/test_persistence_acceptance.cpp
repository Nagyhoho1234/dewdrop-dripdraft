#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "fixture_builders.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;
namespace fs = std::filesystem;

namespace {

fs::path testdataPath(const char* filename) {
    return fs::path(IRRIGATION_TESTDATA_DIR) / filename;
}

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() / ("irrigation_acc_" + tag + "_" + std::to_string(stamp));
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

// Restores write permissions on Windows before file removal so cleanup succeeds.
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

void checkRoundTripFixture(const char* filename,
                           bool expectValid,
                           UnitPreset expectedPreset,
                           std::size_t minExpectedEntities) {
    auto repo = createProjectRepository();
    auto validator = createProjectValidator();
    REQUIRE(repo != nullptr);
    REQUIRE(validator != nullptr);

    LoadOptions opts;
    opts.validateOnLoad = expectValid;
    const auto loaded = repo->loadFromFile(testdataPath(filename), opts);
    REQUIRE(loaded.ok());

    CHECK_EQ(loaded.value->schemaVersion, kCurrentProjectSchemaVersion);
    CHECK_EQ(loaded.value->units.preset, expectedPreset);
    CHECK_EQ(loaded.value->layers.size(), static_cast<std::size_t>(16));
    CHECK(loaded.value->entities.size() >= minExpectedEntities);

    if (expectValid) {
        const auto report = validator->validateProject(*loaded.value);
        CHECK(report.isValid());
    }

    const auto json1 = repo->serializeToJson(*loaded.value, true);
    REQUIRE(json1.ok());

    const auto reloaded = repo->deserializeFromJson(*json1.value, opts);
    REQUIRE(reloaded.ok());
    CHECK(*loaded.value == *reloaded.value);

    const auto json2 = repo->serializeToJson(*reloaded.value, true);
    REQUIRE(json2.ok());
    CHECK_EQ(*json1.value, *json2.value);
}

}  // namespace

TEST_CASE("AC-PERS-001: Empty project fixture loads, validates, and round-trips deterministically") {
    checkRoundTripFixture("empty_project.irrproj", true, UnitPreset::Metric, 0);
}

TEST_CASE("AC-PERS-002: AT-01 US and Metric fixtures load, validate, and round-trip losslessly") {
    checkRoundTripFixture("at01_single_outlet_us.irrproj", true, UnitPreset::US, 5);
    checkRoundTripFixture("at01_single_outlet_metric.irrproj", true, UnitPreset::Metric, 5);
}

TEST_CASE("AC-PERS-003: AT-02 US and Metric fixtures load, validate, and round-trip losslessly") {
    checkRoundTripFixture("at02_four_corner_turf_us.irrproj", true, UnitPreset::US, 14);
    checkRoundTripFixture("at02_four_corner_turf_metric.irrproj", true, UnitPreset::Metric, 14);
}

TEST_CASE("AC-PERS-004: Unknown keys, catalog items, and entity types survive round-trip") {
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    LoadOptions opts;
    opts.validateOnLoad = true;
    const auto loaded = repo->loadFromFile(testdataPath("unknown_fields_project.irrproj"), opts);
    REQUIRE(loaded.ok());

    CHECK(!loaded.value->unknown.empty());
    CHECK(!loaded.value->catalog.unknown.empty());
    CHECK(!loaded.value->catalog.unknownItemsJson.empty());
    CHECK(!loaded.value->unknownEntitiesJson.empty());

    const auto json1 = repo->serializeToJson(*loaded.value, true);
    REQUIRE(json1.ok());

    CHECK(json1.value->find("\"x_future_feature\"") != std::string::npos);
    CHECK(json1.value->find("\"x_project_note\"") != std::string::npos);
    CHECK(json1.value->find("\"preserve-top-level-key\"") != std::string::npos);
    CHECK(json1.value->find("\"x_catalog_revision\"") != std::string::npos);
    CHECK(json1.value->find("\"future_widget\"") != std::string::npos);
    CHECK(json1.value->find("\"future_item_1\"") != std::string::npos);
    CHECK(json1.value->find("\"x_sensor_tag\"") != std::string::npos);
    CHECK(json1.value->find("\"WS-ALPHA-01\"") != std::string::npos);
    CHECK(json1.value->find("\"future_sensor\"") != std::string::npos);
    CHECK(json1.value->find("9001") != std::string::npos);

    const auto reloaded = repo->deserializeFromJson(*json1.value, opts);
    REQUIRE(reloaded.ok());
    CHECK(*loaded.value == *reloaded.value);

    const auto json2 = repo->serializeToJson(*reloaded.value, true);
    REQUIRE(json2.ok());
    CHECK_EQ(*json1.value, *json2.value);
}

TEST_CASE("AC-PERS-005: Malformed JSON fixture returns ParseError") {
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    const auto res = repo->loadFromFile(testdataPath("invalid_malformed.irrproj"));
    CHECK(!res.ok());
    CHECK_EQ(res.error, ErrorCode::ParseError);
}

TEST_CASE("AC-PERS-006: Unsupported schema version returns UnsupportedSchemaVersion") {
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    const auto res = repo->loadFromFile(testdataPath("invalid_schema_version.irrproj"));
    CHECK(!res.ok());
    CHECK_EQ(res.error, ErrorCode::UnsupportedSchemaVersion);
}

TEST_CASE("AC-PERS-007: Two water supplies fixture fails validation with LimitExceeded") {
    auto repo = createProjectRepository();
    auto validator = createProjectValidator();
    REQUIRE(repo != nullptr);
    REQUIRE(validator != nullptr);

    LoadOptions validatingOpts;
    validatingOpts.validateOnLoad = true;
    const auto strictRes =
        repo->loadFromFile(testdataPath("invalid_two_water_supplies.irrproj"), validatingOpts);
    CHECK(!strictRes.ok());
    CHECK(strictRes.error == ErrorCode::LimitExceeded ||
          strictRes.error == ErrorCode::ValidationFailed);

    LoadOptions rawOpts;
    rawOpts.validateOnLoad = false;
    const auto rawRes =
        repo->loadFromFile(testdataPath("invalid_two_water_supplies.irrproj"), rawOpts);
    REQUIRE(rawRes.ok());
    const auto report = validator->validateProject(*rawRes.value);
    CHECK(report.hasErrors());
    bool foundLimitError = false;
    for (const auto& d : report.diagnostics) {
        if (d.severity == DiagnosticSeverity::Error && d.code == ErrorCode::LimitExceeded) {
            foundLimitError = true;
        }
    }
    CHECK(foundLimitError);
}

TEST_CASE("AC-PERS-008: Direct outlet-to-supply fixture fails validation (AT-03c)") {
    auto repo = createProjectRepository();
    auto validator = createProjectValidator();
    REQUIRE(repo != nullptr);
    REQUIRE(validator != nullptr);

    LoadOptions validatingOpts;
    validatingOpts.validateOnLoad = true;
    const auto strictRes =
        repo->loadFromFile(testdataPath("invalid_direct_outlet_supply.irrproj"), validatingOpts);
    CHECK(!strictRes.ok());
    CHECK(strictRes.error == ErrorCode::TopologicalViolation ||
          strictRes.error == ErrorCode::ValidationFailed);

    LoadOptions rawOpts;
    rawOpts.validateOnLoad = false;
    const auto rawRes =
        repo->loadFromFile(testdataPath("invalid_direct_outlet_supply.irrproj"), rawOpts);
    REQUIRE(rawRes.ok());
    const auto report = validator->validateProject(*rawRes.value);
    CHECK(report.hasErrors());
    bool foundTopoError = false;
    for (const auto& d : report.diagnostics) {
        if (d.severity == DiagnosticSeverity::Error &&
            (d.code == ErrorCode::TopologicalViolation ||
             d.code == ErrorCode::ValidationFailed)) {
            foundTopoError = true;
        }
    }
    CHECK(foundTopoError);
}

TEST_CASE("AC-PERS-009: Read-only file guard blocks open (unless allowed) and blocks save") {
    ScopedTempDir tmp("readonly");
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    const fs::path filePath = tmp.path() / "protected.irrproj";
    const Project project = makeAt01SingleOutletProject(UnitPreset::Metric).project;
    const auto saveOk = repo->saveToFile(project, filePath);
    REQUIRE(saveOk.ok());

    const auto origJson = repo->serializeToJson(project, true);
    REQUIRE(origJson.ok());

    ScopedReadOnlyGuard readOnly(filePath);
    CHECK(repo->isFileReadOnly(filePath));

    LoadOptions defaultOpts;
    defaultOpts.allowReadOnlyOpen = false;
    const auto blockedOpen = repo->loadFromFile(filePath, defaultOpts);
    CHECK(!blockedOpen.ok());
    CHECK_EQ(blockedOpen.error, ErrorCode::ReadOnlyFile);

    LoadOptions allowRoOpts;
    allowRoOpts.allowReadOnlyOpen = true;
    const auto allowedOpen = repo->loadFromFile(filePath, allowRoOpts);
    CHECK(allowedOpen.ok());

    Project modified = project;
    modified.metadata.projectName = "Should Not Overwrite";
    const auto blockedSave = repo->saveToFile(modified, filePath);
    CHECK(!blockedSave.ok());
    CHECK_EQ(blockedSave.error, ErrorCode::ReadOnlyFile);

    // Confirm file contents were not corrupted or overwritten.
    const auto reloaded = repo->loadFromFile(filePath, allowRoOpts);
    REQUIRE(reloaded.ok());
    CHECK_EQ(reloaded.value->metadata.projectName, project.metadata.projectName);
}

TEST_CASE("AC-PERS-010: Auto-backup writes timestamped copy, purges expired files, and suppresses in backup session") {
    ScopedTempDir tmp("autobackup");
    auto backupSvc = createAutoBackupService();
    auto repo = createProjectRepository();
    REQUIRE(backupSvc != nullptr);
    REQUIRE(repo != nullptr);

    const fs::path primaryPath = tmp.path() / "site.irrproj";
    const fs::path backupDir = tmp.path() / "backups";
    fs::create_directories(backupDir);

    Project project = makeAt01SingleOutletProject(UnitPreset::Metric).project;
    project.autoBackup.enabled = true;
    project.autoBackup.backupDirectory = backupDir.string();
    project.autoBackup.retentionDays = 7;

    REQUIRE(repo->saveToFile(project, primaryPath).ok());

    // Create an old expired backup file (30 days old).
    const fs::path expiredBackup = backupDir / "site.backup.20200101_000000.irrproj";
    {
        std::ofstream ofs(expiredBackup);
        ofs << "{}";
    }
    const auto oldTime = fs::file_time_type::clock::now() - std::chrono::hours(24 * 30);
    std::error_code ec;
    fs::last_write_time(expiredBackup, oldTime, ec);

    const auto backupRes = backupSvc->writeBackup(project, primaryPath);
    REQUIRE(backupRes.ok());
    CHECK(fs::exists(backupRes.value->backupPath));
    CHECK(backupSvc->isBackupFilePath(backupRes.value->backupPath));
    CHECK(backupRes.value->backupPath != primaryPath);
    CHECK(backupRes.value->backupPath.string().find(".backup.") != std::string::npos);

    const auto purged = backupSvc->purgeExpiredBackups(backupDir, 7);
    REQUIRE(purged.ok());
    CHECK((backupRes.value->purgedCount + purged.value.value()) >= 1);
    CHECK(!fs::exists(expiredBackup));

    // Backup-session suppression via IProjectService.
    auto service = createProjectService();
    REQUIRE(service != nullptr);
    REQUIRE(service->openProject(backupRes.value->backupPath).ok());
    CHECK(service->sessionState().isBackupSession);

    const auto suppressed = service->triggerAutoBackup();
    CHECK(!suppressed.ok());
}

TEST_CASE("AC-DEC-002: DEC-13 referenced external raster image and DEC-17 cross port axes round-trip") {
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);

    Project original = Project::createNew(UnitPreset::Metric);
    original.metadata.projectName = "Decision Regression RoundTrip";

    RasterImageEntity img;
    img.filePath = "underlays/site_aerial.png";
    img.embedded = false;
    img.relativePath = true;
    img.origin = {0.0, 0.0};
    img.widthM = 40.0;
    img.heightM = 30.0;
    original.addEntity(img);

    CrossCatalogItem cross;
    cross.base.id = "cross_25x20";
    cross.base.description = "Cross 25x20 PVC";
    cross.base.supplierCode = "SUP1";
    cross.majorPort = {"PVC", ConnectionGender::Female, "S", 25.0, {}};
    cross.minorPort = {"PVC", ConnectionGender::Female, "S", 20.0, {}};
    original.catalog.crosses.push_back(cross);

    NozzleCatalogItem nz1;
    nz1.base.id = "nz_shared_1";
    nz1.base.description = "SharedPref Alpha";
    nz1.base.supplierCode = "SUP1";
    nz1.flowIndex = 0.0;
    nz1.minPressureM = 12.0;
    nz1.maxPressureM = 30.0;
    NozzleCatalogItem nz2 = nz1;
    nz2.base.id = "nz_shared_2";
    nz2.base.description = "SharedPref Beta";
    original.catalog.nozzles.push_back(nz1);
    original.catalog.nozzles.push_back(nz2);

    OutletCatalogItem out;
    out.base.id = "out_shared";
    out.base.description = "Shared Outlet";
    out.base.supplierCode = "SUP1";
    out.linkedNozzleIds = {nz1.base.id, nz2.base.id};
    out.defaultNozzleId = nz2.base.id;
    original.catalog.outlets.push_back(out);

    const auto json = repo->serializeToJson(original, true);
    REQUIRE(json.ok());

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto reloaded = repo->deserializeFromJson(*json.value, opts);
    REQUIRE(reloaded.ok());
    CHECK(*reloaded.value == original);
    CHECK_EQ(reloaded.value->catalog.outlets.front().defaultNozzleId, std::string("nz_shared_2"));
    CHECK_NEAR(reloaded.value->catalog.crosses.front().majorPort.nominalDiameterMm, 25.0, 1e-9);
    CHECK_NEAR(reloaded.value->catalog.crosses.front().minorPort.nominalDiameterMm, 20.0, 1e-9);
}
