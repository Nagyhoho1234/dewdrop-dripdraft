#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/curve_fitting.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
namespace fs = std::filesystem;

namespace {

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("irrigation_m2_acc_" + tag + "_" + std::to_string(stamp));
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

[[nodiscard]] std::string toLowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
    });
    return value;
}

[[nodiscard]] bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    return toLowerAscii(haystack).find(toLowerAscii(needle)) != std::string::npos;
}

[[nodiscard]] double allowablePressureVariationPct(const OutletCatalogItem& outlet,
                                                   const NozzleCatalogItem& nozzle) {
    const double hNom = outlet.defaultPressureM;
    const double n = nozzle.flowIndex;
    const double hMin = hNom * std::pow(1.0 - outlet.flowToleranceBelowPct / 100.0, 1.0 / n);
    const double hMax = hNom * std::pow(1.0 + outlet.flowToleranceAbovePct / 100.0, 1.0 / n);
    return ((hMax - hMin) / hNom) * 100.0;
}

[[nodiscard]] const NozzleCatalogItem* findNozzle(const CatalogSnapshot& catalog,
                                                  const CatalogItemId& id) {
    for (const auto& nozzle : catalog.nozzles) {
        if (nozzle.base.id == id) {
            return &nozzle;
        }
    }
    return nullptr;
}

[[nodiscard]] const OutletCatalogItem* findOutletByDesc(const CatalogSnapshot& catalog,
                                                        const std::string& token) {
    for (const auto& outlet : catalog.outlets) {
        if (containsInsensitive(outlet.base.description, token)) {
            return &outlet;
        }
    }
    return nullptr;
}

[[nodiscard]] const PipeCatalogItem* findPipeById(const CatalogSnapshot& catalog,
                                                  const CatalogItemId& id) {
    for (const auto& pipe : catalog.pipes) {
        if (pipe.base.id == id) {
            return &pipe;
        }
    }
    return nullptr;
}

// Removes all occurrences of a JSON string property named `key` (pure string pass).
[[nodiscard]] std::string stripJsonProperty(std::string json, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    std::size_t pos = 0;
    while ((pos = json.find(needle, pos)) != std::string::npos) {
        std::size_t lineStart = json.rfind('\n', pos);
        if (lineStart == std::string::npos) {
            lineStart = 0;
        }
        std::size_t valPos = json.find(':', pos + needle.size());
        if (valPos == std::string::npos) {
            break;
        }
        ++valPos;
        while (valPos < json.size() &&
               (json[valPos] == ' ' || json[valPos] == '\t')) {
            ++valPos;
        }
        std::size_t endPos = valPos;
        if (endPos < json.size() && json[endPos] == '"') {
            ++endPos;
            while (endPos < json.size() && json[endPos] != '"') {
                if (json[endPos] == '\\' && endPos + 1 < json.size()) {
                    ++endPos;
                }
                ++endPos;
            }
            if (endPos < json.size()) {
                ++endPos;
            }
        } else {
            while (endPos < json.size() && json[endPos] != ',' && json[endPos] != '}' &&
                   json[endPos] != '\n' && json[endPos] != '\r') {
                ++endPos;
            }
        }

        while (endPos < json.size() &&
               (json[endPos] == ' ' || json[endPos] == '\t')) {
            ++endPos;
        }
        const bool hadTrailingComma = (endPos < json.size() && json[endPos] == ',');
        if (hadTrailingComma) {
            ++endPos;
            while (endPos < json.size() &&
                   (json[endPos] == '\r' || json[endPos] == '\n')) {
                ++endPos;
            }
            const std::size_t eraseStart = (lineStart > 0) ? lineStart + 1 : 0;
            json.erase(eraseStart, endPos - eraseStart);
            pos = eraseStart;
        } else {
            // Last property in object: remove preceding comma if present.
            std::size_t eraseStart = pos;
            if (lineStart > 0 &&
                json.find_first_not_of(" \t", lineStart + 1) == pos) {
                eraseStart = lineStart;
            }
            std::size_t commaPos = json.rfind(',', eraseStart);
            if (commaPos != std::string::npos &&
                json.find_first_not_of(" \t\r\n", commaPos + 1) == eraseStart) {
                eraseStart = commaPos;
            }
            json.erase(eraseStart, endPos - eraseStart);
            pos = eraseStart;
        }
    }
    return json;
}

}  // namespace

// ============================================================================
// Curve Fitting Acceptance Tests (AC-M2-FIT-001 .. AC-M2-FIT-007)
// ============================================================================

TEST_CASE("AC-M2-FIT-001: Outlet flow power curve fit recovers exact synthetic K and n") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    const double kTrue = 52.5;
    const double nTrue = 0.48;
    std::vector<DataPoint> pts;
    for (double h : {10.0, 15.0, 20.0, 25.0, 30.0, 40.0}) {
        pts.push_back({h, kTrue * std::pow(h, nTrue)});
    }

    const auto res = fitter->fitOutletFlow(pts);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->kind, CurveFitKind::OutletFlow);
    CHECK_NEAR(res.value->coeffA, kTrue, 1e-6);
    CHECK_NEAR(res.value->coeffB, nTrue, 1e-6);
    CHECK_NEAR(res.value->coeffC, 0.0, 1e-6);
    CHECK(res.value->rSquared >= 0.999999);
    CHECK(!res.value->usedConstantFallback);
    CHECK(!res.value->lowRSquaredWarning);
    CHECK_EQ(res.value->validPointCount, 6);
}

TEST_CASE("AC-M2-FIT-002: Constant-flow PC dataset triggers n=0 horizontal fallback") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    const double qConst = 120.0;
    const std::vector<DataPoint> pts = {
        {10.0, qConst},
        {20.0, qConst},
        {30.0, qConst},
        {40.0, qConst},
    };

    const auto res = fitter->fitOutletFlow(pts);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->kind, CurveFitKind::OutletFlow);
    CHECK(res.value->usedConstantFallback);
    CHECK_NEAR(res.value->coeffA, qConst, 1e-6);
    CHECK_NEAR(res.value->coeffB, 0.0, 1e-12);
    CHECK_NEAR(res.value->coeffC, 0.0, 1e-12);
    CHECK(res.value->rSquared > 0.90);
    CHECK_EQ(res.value->validPointCount, 4);
}

TEST_CASE("AC-M2-FIT-003: Outlet radius curve fit supports power curve and constant fallback") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    // Power fit: R = K_r * H^n_r
    const double krTrue = 1.65;
    const double nrTrue = 0.34;
    std::vector<DataPoint> powerPts;
    for (double h : {15.0, 20.0, 25.0, 30.0, 35.0, 45.0}) {
        powerPts.push_back({h, krTrue * std::pow(h, nrTrue)});
    }
    const auto powerRes = fitter->fitOutletRadius(powerPts);
    REQUIRE(powerRes.ok());
    CHECK_EQ(powerRes.value->kind, CurveFitKind::OutletRadius);
    CHECK_NEAR(powerRes.value->coeffA, krTrue, 1e-6);
    CHECK_NEAR(powerRes.value->coeffB, nrTrue, 1e-6);
    CHECK_NEAR(powerRes.value->coeffC, 0.0, 1e-6);
    CHECK(powerRes.value->rSquared >= 0.999999);
    CHECK(!powerRes.value->usedConstantFallback);
    CHECK_EQ(powerRes.value->validPointCount, 6);

    // Constant fallback: R = const (n_r = 0)
    const double rConst = 4.5;
    const std::vector<DataPoint> constPts = {
        {15.0, rConst},
        {25.0, rConst},
        {35.0, rConst},
        {45.0, rConst},
    };
    const auto constRes = fitter->fitOutletRadius(constPts);
    REQUIRE(constRes.ok());
    CHECK_EQ(constRes.value->kind, CurveFitKind::OutletRadius);
    CHECK(constRes.value->usedConstantFallback);
    CHECK_NEAR(constRes.value->coeffA, rConst, 1e-6);
    CHECK_NEAR(constRes.value->coeffB, 0.0, 1e-12);
    CHECK(constRes.value->rSquared > 0.90);
}

TEST_CASE("AC-M2-FIT-004: Valve/Misc headloss fits without and with positive intercept") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    // Without intercept: H = K * Q^n
    const double k1 = 0.42;
    const double n1 = 1.88;
    std::vector<DataPoint> noIntPts;
    for (double q : {1.0, 2.0, 3.0, 4.0, 5.0, 6.0}) {
        noIntPts.push_back({q, k1 * std::pow(q, n1)});
    }
    const auto noIntRes = fitter->fitHeadloss(noIntPts, false);
    REQUIRE(noIntRes.ok());
    CHECK_EQ(noIntRes.value->kind, CurveFitKind::ValveHeadlossPower);
    CHECK_NEAR(noIntRes.value->coeffA, k1, 1e-6);
    CHECK_NEAR(noIntRes.value->coeffB, n1, 1e-6);
    CHECK_NEAR(noIntRes.value->coeffC, 0.0, 1e-6);
    CHECK(noIntRes.value->rSquared >= 0.999999);
    CHECK(!noIntRes.value->usedConstantFallback);

    // With positive intercept: H = K * Q^n + C
    const double k2 = 0.35;
    const double n2 = 1.85;
    const double c2 = 0.75;
    std::vector<DataPoint> intPts;
    for (double q : {1.0, 2.0, 3.5, 5.0, 7.0, 10.0}) {
        intPts.push_back({q, k2 * std::pow(q, n2) + c2});
    }
    const auto intRes = fitter->fitHeadloss(intPts, true);
    REQUIRE(intRes.ok());
    CHECK_EQ(intRes.value->kind, CurveFitKind::ValveHeadlossWithIntercept);
    CHECK_NEAR(intRes.value->coeffA, k2, 1e-6);
    CHECK_NEAR(intRes.value->coeffB, n2, 1e-6);
    CHECK_NEAR(intRes.value->coeffC, c2, 1e-6);
    CHECK(intRes.value->rSquared >= 0.999999);
    CHECK(!intRes.value->usedConstantFallback);
}

TEST_CASE("AC-M2-FIT-005: Pump quadratic curve fit recovers A, B, C within 1e-6") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    const double aTrue = -0.08;
    const double bTrue = -0.60;
    const double cTrue = 48.0;
    std::vector<DataPoint> pts;
    for (double q : {0.0, 4.0, 8.0, 12.0, 16.0, 20.0}) {
        pts.push_back({q, aTrue * q * q + bTrue * q + cTrue});
    }

    const auto res = fitter->fitPumpCurve(pts);
    REQUIRE(res.ok());
    CHECK_EQ(res.value->kind, CurveFitKind::PumpHeadFlow);
    CHECK_NEAR(res.value->coeffA, aTrue, 1e-6);
    CHECK_NEAR(res.value->coeffB, bTrue, 1e-6);
    CHECK_NEAR(res.value->coeffC, cTrue, 1e-6);
    CHECK(res.value->rSquared >= 0.999999);
    CHECK_EQ(res.value->validPointCount, 6);
}

TEST_CASE("AC-M2-FIT-006: Curve-fitting input validation, (0,0) ignore, and low R^2 warning") {
    auto fitter = createCurveFitter();
    REQUIRE(fitter != nullptr);

    // Fewer than 3 points rejected
    CHECK(!fitter->fitOutletFlow({{10.0, 50.0}, {20.0, 70.0}}).ok());
    CHECK(!fitter->fitOutletRadius({{10.0, 3.0}, {20.0, 4.0}}).ok());
    CHECK(!fitter->fitHeadloss({{1.0, 0.5}, {2.0, 1.5}}, false).ok());
    CHECK(!fitter->fitHeadloss({{1.0, 0.5}, {2.0, 1.5}}, true).ok());
    CHECK(!fitter->fitPumpCurve({{0.0, 40.0}, {5.0, 35.0}}).ok());

    // Negative values rejected
    CHECK(!fitter->fitOutletFlow({{-5.0, 50.0}, {10.0, 60.0}, {20.0, 80.0}}).ok());
    CHECK(!fitter->fitOutletFlow({{5.0, -50.0}, {10.0, 60.0}, {20.0, 80.0}}).ok());
    CHECK(!fitter->fitHeadloss({{1.0, -0.2}, {2.0, 1.0}, {3.0, 2.0}}, false).ok());
    CHECK(!fitter->fitPumpCurve({{-1.0, 40.0}, {5.0, 35.0}, {10.0, 25.0}}).ok());

    // Single-column zero rejected for power curves
    CHECK(!fitter->fitOutletFlow({{0.0, 50.0}, {10.0, 60.0}, {20.0, 80.0}}).ok());
    CHECK(!fitter->fitOutletFlow({{5.0, 0.0}, {10.0, 60.0}, {20.0, 80.0}}).ok());
    CHECK(!fitter->fitHeadloss({{0.0, 1.0}, {2.0, 2.0}, {4.0, 4.0}}, false).ok());

    // Duplicate X rejected
    CHECK(!fitter->fitOutletFlow({{10.0, 50.0}, {10.0, 55.0}, {20.0, 70.0}}).ok());
    CHECK(!fitter->fitPumpCurve({{5.0, 35.0}, {5.0, 34.0}, {10.0, 25.0}}).ok());

    // (0,0) ignored; remaining 3 valid points fit accurately
    const double kTrue = 40.0;
    const double nTrue = 0.5;
    const std::vector<DataPoint> withOrigin = {
        {0.0, 0.0},
        {9.0, kTrue * std::pow(9.0, nTrue)},
        {16.0, kTrue * std::pow(16.0, nTrue)},
        {25.0, kTrue * std::pow(25.0, nTrue)},
    };
    const auto originRes = fitter->fitOutletFlow(withOrigin);
    REQUIRE(originRes.ok());
    CHECK_EQ(originRes.value->validPointCount, 3);
    CHECK_NEAR(originRes.value->coeffA, kTrue, 1e-6);
    CHECK_NEAR(originRes.value->coeffB, nTrue, 1e-6);

    // Only 2 valid points after ignoring (0,0) -> rejected
    const std::vector<DataPoint> tooFewAfterOrigin = {
        {0.0, 0.0},
        {9.0, 120.0},
        {16.0, 160.0},
    };
    CHECK(!fitter->fitOutletFlow(tooFewAfterOrigin).ok());

    // Noisy data sets lowRSquaredWarning == true
    const std::vector<DataPoint> noisyPts = {
        {5.0, 10.0},
        {10.0, 90.0},
        {15.0, 12.0},
        {20.0, 85.0},
        {25.0, 15.0},
    };
    const auto noisyHl = fitter->fitHeadloss(noisyPts, false);
    REQUIRE(noisyHl.ok());
    CHECK(noisyHl.value->lowRSquaredWarning);
    CHECK(noisyHl.value->rSquared < 0.90);

    const auto noisyOutlet = fitter->fitOutletFlow(noisyPts);
    REQUIRE(noisyOutlet.ok());
    CHECK(noisyOutlet.value->lowRSquaredWarning);
}

TEST_CASE("AC-M2-FIT-007: DEC-03 / REF-VER-02 single-outlet intensity regression") {
    const double radiusM = 4.0;
    const double fullCircleFlowLh = 600.0;
    const double expectedFullIntensity =
        fullCircleFlowLh / (std::numbers::pi * radiusM * radiusM);

    // Matched outlet: flow scales proportionally with arc angle -> constant intensity.
    const double iMatched90 =
        computeSingleOutletIntensityMmh(fullCircleFlowLh * (90.0 / 360.0), radiusM, 90.0);
    const double iMatched180 =
        computeSingleOutletIntensityMmh(fullCircleFlowLh * (180.0 / 360.0), radiusM, 180.0);
    const double iMatched360 =
        computeSingleOutletIntensityMmh(fullCircleFlowLh, radiusM, 360.0);

    CHECK_NEAR(iMatched90, expectedFullIntensity, 1e-9);
    CHECK_NEAR(iMatched180, expectedFullIntensity, 1e-9);
    CHECK_NEAR(iMatched360, expectedFullIntensity, 1e-9);

    // Variable outlet: fixed flow -> intensity scales inversely with arc angle.
    const double iVar90 = computeSingleOutletIntensityMmh(fullCircleFlowLh, radiusM, 90.0);
    const double iVar180 = computeSingleOutletIntensityMmh(fullCircleFlowLh, radiusM, 180.0);
    const double iVar360 = computeSingleOutletIntensityMmh(fullCircleFlowLh, radiusM, 360.0);

    CHECK_NEAR(iVar360, expectedFullIntensity, 1e-9);
    CHECK_NEAR(iVar180, 2.0 * iVar360, 1e-9);
    CHECK_NEAR(iVar90, 4.0 * iVar360, 1e-9);
}

// ============================================================================
// Catalog Storage, Management & Session Tests (AC-M2-CAT-001 .. AC-M2-CAT-009)
// ============================================================================

TEST_CASE("AC-M2-CAT-001: Seeded Reference Test Catalog validates and meets fixture bounds") {
    auto manager = createCatalogManager();
    auto validator = createProjectValidator();
    REQUIRE(manager != nullptr);
    REQUIRE(validator != nullptr);

    const CatalogSnapshot cat = manager->createReferenceTestCatalog();
    const auto report = validator->validateCatalog(cat);
    CHECK(report.isValid());

    // Pipes with M, Z, L usages
    bool hasM = false;
    bool hasZ = false;
    bool hasL = false;
    for (const auto& pipe : cat.pipes) {
        CHECK(pipe.actualDiameterMm > 0.0);
        CHECK(pipe.roughnessC > 0.0);
        if (pipe.base.usageCode.find('M') != std::string::npos) {
            hasM = true;
        }
        if (pipe.base.usageCode.find('Z') != std::string::npos) {
            hasZ = true;
        }
        if (pipe.base.usageCode.find('L') != std::string::npos) {
            hasL = true;
        }
    }
    CHECK(hasM);
    CHECK(hasZ);
    CHECK(hasL);

    // 3/4" (20 mm) and 1" (25 mm) control valves
    bool hasValve20 = false;
    bool hasValve25 = false;
    for (const auto& valve : cat.valves) {
        if (containsInsensitive(valve.base.description, "3/4") ||
            std::fabs(valve.inlet.nominalDiameterMm - 20.0) < 0.5) {
            hasValve20 = true;
        }
        if (containsInsensitive(valve.base.description, "1\"") ||
            containsInsensitive(valve.base.description, "1in") ||
            std::fabs(valve.inlet.nominalDiameterMm - 25.0) < 0.5) {
            hasValve25 = true;
        }
    }
    CHECK(hasValve20);
    CHECK(hasValve25);

    // Lawn Pop-Up + 16/9 nozzle (15.2% +/- 0.2% allowable pressure variation)
    const OutletCatalogItem* lawn = findOutletByDesc(cat, "Lawn Pop-Up");
    REQUIRE(lawn != nullptr);
    const NozzleCatalogItem* n169 = findNozzle(cat, lawn->defaultNozzleId);
    REQUIRE(n169 != nullptr);
    CHECK(containsInsensitive(n169->base.description, "16/9"));
    CHECK_NEAR(allowablePressureVariationPct(*lawn, *n169), 15.2, 0.2);

    // Garden Spray + 10 Garden Nozzle (12.8% +/- 0.9% variation at ~20 m, 4q <= 40 L/min)
    const OutletCatalogItem* garden = findOutletByDesc(cat, "Garden Spray");
    REQUIRE(garden != nullptr);
    const NozzleCatalogItem* n10g = findNozzle(cat, garden->defaultNozzleId);
    REQUIRE(n10g != nullptr);
    CHECK(containsInsensitive(n10g->base.description, "10 Garden"));
    CHECK_NEAR(garden->defaultPressureM, 20.0, 1.0);
    CHECK_NEAR(allowablePressureVariationPct(*garden, *n10g), 12.8, 0.9);
    const double arcFactor =
        (garden->arcType == OutletArcType::Matched) ? (garden->defaultArcDeg / 360.0) : 1.0;
    const double qGardenLh =
        n10g->flowConstant * std::pow(garden->defaultPressureM, n10g->flowIndex) * arcFactor;
    const double fourQLpm = 4.0 * (qGardenLh / 60.0);
    CHECK(fourQLpm <= 40.0);

    // Big Impact + 4.9 mm nozzle
    const OutletCatalogItem* impact = findOutletByDesc(cat, "Big Impact");
    REQUIRE(impact != nullptr);
    const NozzleCatalogItem* n49 = findNozzle(cat, impact->defaultNozzleId);
    REQUIRE(n49 != nullptr);
    CHECK(containsInsensitive(n49->base.description, "4.9"));

    // Flexible Swing Joint riser
    bool hasSwingJoint = false;
    for (const auto& conn : cat.outletConnectors) {
        if (containsInsensitive(conn.base.description, "Flexible Swing Joint")) {
            hasSwingJoint = true;
            CHECK(conn.hlEquivLengthM > 0.0);
            CHECK(conn.equivLengthDiameterMm > 0.0);
        }
    }
    CHECK(hasSwingJoint);

    // Matching table, supplier multipliers, and fittings
    CHECK(!cat.pipeFittingMatches.empty());
    CHECK(!cat.supplierMultipliers.empty());
    const std::size_t fittingCount = cat.couplers.size() + cat.elbows.size() +
                                     cat.tees.size() + cat.crosses.size() +
                                     cat.lateralTakeOffs.size();
    CHECK(fittingCount > 0);
}

TEST_CASE("AC-M2-CAT-002: SQLite .irrcat round-trip preserves catalog and guards read-only files") {
    ScopedTempDir tmp("sqlite_roundtrip");
    auto manager = createCatalogManager();
    auto repo = createCatalogRepository();
    REQUIRE(manager != nullptr);
    REQUIRE(repo != nullptr);

    const fs::path catPath = tmp.path() / "reference.irrcat";
    const CatalogSnapshot original = manager->createReferenceTestCatalog();

    REQUIRE(repo->saveToFile(original, catPath).ok());
    CHECK(fs::exists(catPath));

    const auto versionRes = repo->schemaVersionOfFile(catPath);
    REQUIRE(versionRes.ok());
    CHECK_EQ(*versionRes.value, kCurrentCatalogSchemaVersion);

    CatalogLoadOptions loadOpts;
    loadOpts.validateOnLoad = true;
    const auto loaded = repo->loadFromFile(catPath, loadOpts);
    REQUIRE(loaded.ok());
    CHECK(*loaded.value == original);

    // Read-only guard with RAII Windows permission restore
    ScopedReadOnlyGuard readOnly(catPath);
    CHECK(repo->isFileReadOnly(catPath));

    CatalogLoadOptions strictRo;
    strictRo.allowReadOnlyOpen = false;
    const auto blockedOpen = repo->loadFromFile(catPath, strictRo);
    CHECK(!blockedOpen.ok());
    CHECK_EQ(blockedOpen.error, ErrorCode::ReadOnlyFile);

    CatalogLoadOptions allowRo;
    allowRo.allowReadOnlyOpen = true;
    const auto allowedOpen = repo->loadFromFile(catPath, allowRo);
    CHECK(allowedOpen.ok());
    CHECK(*allowedOpen.value == original);

    CatalogSnapshot modified = original;
    if (!modified.pipes.empty()) {
        modified.pipes.front().base.wholesaleCost += 99.0;
    }
    const auto blockedSave = repo->saveToFile(modified, catPath);
    CHECK(!blockedSave.ok());
    CHECK_EQ(blockedSave.error, ErrorCode::ReadOnlyFile);

    // Confirm contents were not overwritten
    const auto verified = repo->loadFromFile(catPath, allowRo);
    REQUIRE(verified.ok());
    CHECK(*verified.value == original);
}

TEST_CASE("AC-M2-CAT-003: Non-destructive merge skips duplicate [Description + WarehouseCode]") {
    auto manager = createCatalogManager();
    REQUIRE(manager != nullptr);

    CatalogSnapshot target = manager->createReferenceTestCatalog();
    REQUIRE(!target.pipes.empty());
    const std::size_t origPipeCount = target.pipes.size();
    const std::size_t origValveCount = target.valves.size();
    const std::size_t origMatchCount = target.pipeFittingMatches.size();
    const std::size_t origSupplierCount = target.supplierMultipliers.size();

    CatalogSnapshot source;
    // Duplicate by [Description + Warehouse Code] with a different ID and cost.
    PipeCatalogItem dupPipe = target.pipes.front();
    dupPipe.base.id = "different_id_dup_pipe";
    dupPipe.base.wholesaleCost = 999.99;
    source.pipes.push_back(dupPipe);

    // Non-matching new pipe.
    PipeCatalogItem newPipe = target.pipes.front();
    newPipe.base.id = "pipe_merge_new_1";
    newPipe.base.description = "Merged HDPE 63mm";
    newPipe.base.warehouseCode = "WH-MERGE-63";
    newPipe.base.wholesaleCost = 6.50;
    source.pipes.push_back(newPipe);

    // Non-matching new valve.
    ValveCatalogItem newValve;
    newValve.base.id = "valve_merge_new_1";
    newValve.base.description = "Merged 2in Valve";
    newValve.base.warehouseCode = "WH-MERGE-V2";
    newValve.base.supplierCode = "MRG1";
    newValve.headlossConstant = 0.15;
    newValve.headlossIndex = 1.9;
    newValve.minFlowM3h = 0.5;
    newValve.maxFlowM3h = 20.0;
    source.valves.push_back(newValve);

    PipeFittingMatchEntry newMatch;
    newMatch.pipeType = "HDP";
    newMatch.gender = ConnectionGender::Male;
    newMatch.connectionType = "C";
    newMatch.fittingType = "HDP";
    newMatch.maxAngleDeg = 5.0;
    source.pipeFittingMatches.push_back(newMatch);

    SupplierMultiplierEntry newSupplier;
    newSupplier.description = "Merged Supplier";
    newSupplier.supplierCode = "MRG1";
    newSupplier.multiplierA = 0.85;
    source.supplierMultipliers.push_back(newSupplier);

    const auto mergeRes = manager->mergeCatalog(target, source);
    REQUIRE(mergeRes.ok());
    CHECK_EQ(mergeRes.value->itemsSkippedDuplicate, 1);
    CHECK_EQ(mergeRes.value->itemsAdded, 2);
    CHECK_EQ(mergeRes.value->matchingEntriesAdded, 1);
    CHECK_EQ(mergeRes.value->supplierEntriesAdded, 1);
    CHECK(!mergeRes.value->log.empty());

    CHECK_EQ(target.pipes.size(), origPipeCount + 1);
    CHECK_EQ(target.valves.size(), origValveCount + 1);
    CHECK_EQ(target.pipeFittingMatches.size(), origMatchCount + 1);
    CHECK_EQ(target.supplierMultipliers.size(), origSupplierCount + 1);

    // Original item must remain unmodified.
    CHECK(findPipeById(target, "different_id_dup_pipe") == nullptr);
    CHECK(findPipeById(target, "pipe_merge_new_1") != nullptr);
    CHECK(target.pipes.front().base.wholesaleCost != 999.99);
}

TEST_CASE("AC-M2-CAT-004: Copy/Paste clones item and linked nozzles with unique IDs and '~' suffix") {
    auto manager = createCatalogManager();
    REQUIRE(manager != nullptr);

    CatalogSnapshot cat = manager->createReferenceTestCatalog();
    REQUIRE(!cat.outlets.empty());
    const OutletCatalogItem origOutlet = cat.outlets.front();
    const std::size_t origOutletCount = cat.outlets.size();
    const std::size_t origNozzleCount = cat.nozzles.size();
    const std::size_t linkedCount = origOutlet.linkedNozzleIds.size();
    REQUIRE(linkedCount > 0);

    const auto clonedIdRes =
        manager->copyPasteComponent(cat, CatalogGroup::Outlets, origOutlet.base.id);
    REQUIRE(clonedIdRes.ok());
    CHECK(*clonedIdRes.value != origOutlet.base.id);
    CHECK_EQ(cat.outlets.size(), origOutletCount + 1);
    CHECK_EQ(cat.nozzles.size(), origNozzleCount + linkedCount);

    const OutletCatalogItem* clonedOutlet = nullptr;
    for (const auto& o : cat.outlets) {
        if (o.base.id == *clonedIdRes.value) {
            clonedOutlet = &o;
            break;
        }
    }
    REQUIRE(clonedOutlet != nullptr);
    CHECK(clonedOutlet->base.description.find('~') != std::string::npos);
    CHECK_EQ(clonedOutlet->linkedNozzleIds.size(), linkedCount);

    for (const auto& clonedNozzleId : clonedOutlet->linkedNozzleIds) {
        const bool isOriginalId =
            std::find(origOutlet.linkedNozzleIds.begin(),
                      origOutlet.linkedNozzleIds.end(),
                      clonedNozzleId) != origOutlet.linkedNozzleIds.end();
        CHECK(!isOriginalId);
        CHECK(findNozzle(cat, clonedNozzleId) != nullptr);
    }
    CHECK(findNozzle(cat, clonedOutlet->defaultNozzleId) != nullptr);
    CHECK(clonedOutlet->defaultNozzleId != origOutlet.defaultNozzleId);

    // Simple item clone (valve) also receives unique ID and '~' collision suffix.
    REQUIRE(!cat.valves.empty());
    const std::string origValveId = cat.valves.front().base.id;
    const auto clonedValveRes =
        manager->copyPasteComponent(cat, CatalogGroup::Valves, origValveId);
    REQUIRE(clonedValveRes.ok());
    CHECK(*clonedValveRes.value != origValveId);
    const ValveCatalogItem* clonedValve = nullptr;
    for (const auto& v : cat.valves) {
        if (v.base.id == *clonedValveRes.value) {
            clonedValve = &v;
            break;
        }
    }
    REQUIRE(clonedValve != nullptr);
    CHECK(clonedValve->base.description.find('~') != std::string::npos);
}

TEST_CASE("AC-M2-CAT-005: Clean Fields, Delete Orphan Nozzles, and Bulk Price Update") {
    auto manager = createCatalogManager();
    REQUIRE(manager != nullptr);

    CatalogSnapshot cat = manager->createReferenceTestCatalog();
    REQUIRE(!cat.pipes.empty());

    // 1. Clean Fields
    cat.pipes.front().base.description = "  " + cat.pipes.front().base.description + "  ";
    cat.pipes.front().base.warehouseCode = "  WH-TRIM  ";
    cat.pipes.front().base.supplierCode = " REFP ";
    const CleanFieldsReport cleanReport = manager->cleanFields(cat);
    CHECK(cleanReport.itemsModified >= 1);
    CHECK(cleanReport.fieldsTrimmed >= 3);
    CHECK(cat.pipes.front().base.description.front() != ' ');
    CHECK(cat.pipes.front().base.description.back() != ' ');
    CHECK_EQ(cat.pipes.front().base.warehouseCode, std::string("WH-TRIM"));
    CHECK_EQ(cat.pipes.front().base.supplierCode, std::string("REFP"));

    // 2. Delete Orphan Nozzles
    NozzleCatalogItem orphan;
    orphan.base.id = "nozzle_orphan_unused";
    orphan.base.description = "Unused Orphan Nozzle";
    orphan.base.supplierCode = "REFP";
    orphan.flowConstant = 30.0;
    orphan.flowIndex = 0.5;
    orphan.minPressureM = 10.0;
    orphan.maxPressureM = 30.0;
    cat.nozzles.push_back(orphan);
    const std::size_t beforeOrphanCount = cat.nozzles.size();

    const OrphanNozzleReport orphanReport = manager->deleteOrphanNozzles(cat);
    CHECK_EQ(orphanReport.removedCount, 1);
    CHECK_EQ(orphanReport.removedIds.size(), static_cast<std::size_t>(1));
    CHECK_EQ(orphanReport.removedIds.front(), std::string("nozzle_orphan_unused"));
    CHECK_EQ(cat.nozzles.size(), beforeOrphanCount - 1);
    CHECK(findNozzle(cat, "nozzle_orphan_unused") == nullptr);

    // 3. Bulk Price Update scoped to Pipes + supplierCode
    const std::string targetSupplier = cat.pipes.front().base.supplierCode;
    const double origPipeW = cat.pipes.front().base.wholesaleCost;
    const double origPipeR = cat.pipes.front().base.retailPrice;
    const double origValveW = cat.valves.front().base.wholesaleCost;
    const double origValveR = cat.valves.front().base.retailPrice;

    BulkPriceUpdateCriteria criteria;
    criteria.group = CatalogGroup::Pipes;
    criteria.supplierCode = targetSupplier;
    criteria.wholesaleMultiplier = 1.10;
    criteria.retailMultiplier = 1.25;

    const auto updatedRes = manager->applyBulkPriceUpdate(cat, criteria);
    REQUIRE(updatedRes.ok());
    CHECK(*updatedRes.value >= 1);
    CHECK_NEAR(cat.pipes.front().base.wholesaleCost, origPipeW * 1.10, 1e-6);
    CHECK_NEAR(cat.pipes.front().base.retailPrice, origPipeR * 1.25, 1e-6);
    // Unmatched group remains untouched.
    CHECK_NEAR(cat.valves.front().base.wholesaleCost, origValveW, 1e-9);
    CHECK_NEAR(cat.valves.front().base.retailPrice, origValveR, 1e-9);
}

TEST_CASE("AC-M2-CAT-006: Assembly auto-pricing, cycle detection, and PipeType deletion guard") {
    auto manager = createCatalogManager();
    auto validator = createProjectValidator();
    REQUIRE(manager != nullptr);
    REQUIRE(validator != nullptr);

    CatalogSnapshot cat = manager->createReferenceTestCatalog();
    REQUIRE(!cat.valves.empty());

    // Build two miscellaneous parts and an assembly referencing them.
    MiscellaneousCatalogItem partA;
    partA.base.id = "misc_part_a";
    partA.base.description = "Assembly Part A";
    partA.base.supplierCode = "REFP";
    partA.base.wholesaleCost = 4.50;
    partA.base.retailPrice = 7.00;
    cat.miscellaneous.push_back(partA);

    MiscellaneousCatalogItem partB;
    partB.base.id = "misc_part_b";
    partB.base.description = "Assembly Part B";
    partB.base.supplierCode = "REFP";
    partB.base.wholesaleCost = 10.00;
    partB.base.retailPrice = 15.00;
    cat.miscellaneous.push_back(partB);

    MiscellaneousCatalogItem kit;
    kit.base.id = "misc_kit_ab";
    kit.base.description = "Assembly Kit AB";
    kit.base.supplierCode = "REFP";
    kit.base.isAssembly = true;
    kit.base.wholesaleCost = 0.0;
    kit.base.retailPrice = 0.0;
    kit.base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "misc_part_a", 2.0, std::nullopt, {}});
    kit.base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "misc_part_b", 3.0, std::nullopt, {}});
    cat.miscellaneous.push_back(kit);

    REQUIRE(manager->recalculateAssemblyPrices(cat).ok());
    const MiscellaneousCatalogItem* updatedKit = nullptr;
    for (const auto& m : cat.miscellaneous) {
        if (m.base.id == "misc_kit_ab") {
            updatedKit = &m;
            break;
        }
    }
    REQUIRE(updatedKit != nullptr);
    CHECK_NEAR(updatedKit->base.wholesaleCost, 2.0 * 4.50 + 3.0 * 10.00, 1e-6);
    CHECK_NEAR(updatedKit->base.retailPrice, 2.0 * 7.00 + 3.0 * 15.00, 1e-6);

    // Cycle detection
    CatalogSnapshot cyclic = cat;
    MiscellaneousCatalogItem cycA;
    cycA.base.id = "cyc_a";
    cycA.base.description = "Cycle A";
    cycA.base.supplierCode = "REFP";
    cycA.base.isAssembly = true;
    cycA.base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "cyc_b", 1.0, std::nullopt, {}});

    MiscellaneousCatalogItem cycB;
    cycB.base.id = "cyc_b";
    cycB.base.description = "Cycle B";
    cycB.base.supplierCode = "REFP";
    cycB.base.isAssembly = true;
    cycB.base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "cyc_a", 1.0, std::nullopt, {}});

    cyclic.miscellaneous.push_back(cycA);
    cyclic.miscellaneous.push_back(cycB);
    CHECK(!manager->recalculateAssemblyPrices(cyclic).ok());
    CHECK(validator->validateCatalog(cyclic).hasErrors());

    // PipeType deletion guard
    REQUIRE(!cat.pipes.empty());
    const std::string activePipeType = cat.pipes.front().pipeType;
    CHECK(!manager->validatePipeTypeDeletion(cat, activePipeType).ok());
    CHECK(manager->validatePipeTypeDeletion(cat, "UNUS").ok());
}

TEST_CASE("AC-M2-CAT-007: DEC-12 PipeCatalogItem priceBasis persists in SQLite/JSON with legacy default") {
    ScopedTempDir tmp("price_basis");
    auto catRepo = createCatalogRepository();
    auto projRepo = createProjectRepository();
    auto manager = createCatalogManager();
    REQUIRE(catRepo != nullptr);
    REQUIRE(projRepo != nullptr);
    REQUIRE(manager != nullptr);

    CatalogSnapshot cat = manager->createReferenceTestCatalog();
    REQUIRE(cat.pipes.size() >= 2);
    const CatalogItemId lenPipeId = cat.pipes[0].base.id;
    const CatalogItemId rollPipeId = cat.pipes[1].base.id;
    cat.pipes[0].priceBasis = PriceBasis::PerLength;
    cat.pipes[1].priceBasis = PriceBasis::PerRoll;

    // 1. SQLite .irrcat persistence
    const fs::path catPath = tmp.path() / "basis.irrcat";
    REQUIRE(catRepo->saveToFile(cat, catPath).ok());
    const auto reloadedCat = catRepo->loadFromFile(catPath);
    REQUIRE(reloadedCat.ok());
    const PipeCatalogItem* sqlLen = findPipeById(*reloadedCat.value, lenPipeId);
    const PipeCatalogItem* sqlRoll = findPipeById(*reloadedCat.value, rollPipeId);
    REQUIRE(sqlLen != nullptr);
    REQUIRE(sqlRoll != nullptr);
    CHECK_EQ(sqlLen->priceBasis, PriceBasis::PerLength);
    CHECK_EQ(sqlRoll->priceBasis, PriceBasis::PerRoll);

    // 2. Project JSON round-trip
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.catalog = cat;
    const auto jsonRes = projRepo->serializeToJson(proj, true);
    REQUIRE(jsonRes.ok());

    LoadOptions loadOpts;
    loadOpts.validateOnLoad = false;
    const auto reloadedProj = projRepo->deserializeFromJson(*jsonRes.value, loadOpts);
    REQUIRE(reloadedProj.ok());
    const PipeCatalogItem* jsonLen = findPipeById(reloadedProj.value->catalog, lenPipeId);
    const PipeCatalogItem* jsonRoll = findPipeById(reloadedProj.value->catalog, rollPipeId);
    REQUIRE(jsonLen != nullptr);
    REQUIRE(jsonRoll != nullptr);
    CHECK_EQ(jsonLen->priceBasis, PriceBasis::PerLength);
    CHECK_EQ(jsonRoll->priceBasis, PriceBasis::PerRoll);

    // 3. Legacy JSON omitting "price_basis" defaults to PriceBasis::PerLength
    const std::string legacyJson = stripJsonProperty(*jsonRes.value, "price_basis");
    REQUIRE(legacyJson.find("\"price_basis\"") == std::string::npos);

    const auto legacyProj = projRepo->deserializeFromJson(legacyJson, loadOpts);
    REQUIRE(legacyProj.ok());
    const PipeCatalogItem* legacyLen = findPipeById(legacyProj.value->catalog, lenPipeId);
    const PipeCatalogItem* legacyRoll = findPipeById(legacyProj.value->catalog, rollPipeId);
    REQUIRE(legacyLen != nullptr);
    REQUIRE(legacyRoll != nullptr);
    CHECK_EQ(legacyLen->priceBasis, PriceBasis::PerLength);
    CHECK_EQ(legacyRoll->priceBasis, PriceBasis::PerLength);
}

TEST_CASE("AC-M2-CAT-008: Timestamp synchronization refreshes embedded project catalog when newer") {
    auto manager = createCatalogManager();
    REQUIRE(manager != nullptr);

    CatalogSnapshot embedded = manager->createReferenceTestCatalog();
    REQUIRE(!embedded.pipes.empty());
    const CatalogItemId updatedPipeId = embedded.pipes.front().base.id;
    embedded.workingCatalogTimestampIso = "2026-01-01T00:00:00Z";
    const double oldCost = embedded.pipes.front().base.wholesaleCost;

    Project project = Project::createNew(UnitPreset::Metric);
    project.catalog = embedded;

    // Equal timestamp -> no update
    CatalogSnapshot sameTime = embedded;
    sameTime.pipes.front().base.wholesaleCost = oldCost + 5.0;
    const auto noopSync = manager->syncEmbeddedCatalog(project, sameTime);
    REQUIRE(noopSync.ok());
    CHECK(!noopSync.value->updated);
    CHECK_NEAR(project.catalog.pipes.front().base.wholesaleCost, oldCost, 1e-9);

    // Newer working catalog -> embedded catalog refreshed
    CatalogSnapshot newer = embedded;
    newer.workingCatalogTimestampIso = "2026-06-15T12:30:00Z";
    newer.pipes.front().base.wholesaleCost = oldCost + 12.50;
    newer.pipes.front().base.description = "Updated Pipe Desc";

    const auto syncRes = manager->syncEmbeddedCatalog(project, newer);
    REQUIRE(syncRes.ok());
    CHECK(syncRes.value->updated);
    CHECK(syncRes.value->itemsRefreshed >= 1);
    CHECK_EQ(syncRes.value->previousTimestampIso, std::string("2026-01-01T00:00:00Z"));
    CHECK_EQ(syncRes.value->newTimestampIso, std::string("2026-06-15T12:30:00Z"));
    CHECK_EQ(project.catalog.workingCatalogTimestampIso, std::string("2026-06-15T12:30:00Z"));

    const PipeCatalogItem* refreshed = findPipeById(project.catalog, updatedPipeId);
    REQUIRE(refreshed != nullptr);
    CHECK_NEAR(refreshed->base.wholesaleCost, oldCost + 12.50, 1e-9);
    CHECK_EQ(refreshed->base.description, std::string("Updated Pipe Desc"));
}

TEST_CASE("AC-M2-CAT-009: ICatalogSession multi-step Undo/Redo (DEC-15) clears redo on new mutation") {
    auto session = createCatalogSession();
    REQUIRE(session != nullptr);

    CHECK(!session->canUndo());
    CHECK(!session->canRedo());
    REQUIRE(session->seedReferenceCatalog().ok());
    CHECK(session->canUndo());
    CHECK(!session->canRedo());
    CHECK(session->validate().isValid());

    REQUIRE(!session->currentCatalog().pipes.empty());
    const double cost0 = session->currentCatalog().pipes.front().base.wholesaleCost;
    const double cost1 = cost0 + 2.00;
    const double cost2 = cost0 + 5.00;
    const double cost3 = cost0 + 9.00;

    // Mutation 1
    REQUIRE(session->applyMutation("Set cost 1", [cost1](CatalogSnapshot& cat) {
        cat.pipes.front().base.wholesaleCost = cost1;
        return Status::success();
    }).ok());
    CHECK(session->canUndo());
    CHECK(!session->canRedo());
    CHECK(session->isDirty());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost1, 1e-9);

    // Mutation 2
    REQUIRE(session->applyMutation("Set cost 2", [cost2](CatalogSnapshot& cat) {
        cat.pipes.front().base.wholesaleCost = cost2;
        return Status::success();
    }).ok());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost2, 1e-9);

    // Undo back to state 1, then state 0
    REQUIRE(session->undo().ok());
    CHECK(session->canUndo());
    CHECK(session->canRedo());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost1, 1e-9);

    REQUIRE(session->undo().ok());
    CHECK(session->canUndo());  // Undo can still revert seedReferenceCatalog()
    CHECK(session->canRedo());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost0, 1e-9);

    // Redo forward to state 1
    REQUIRE(session->redo().ok());
    CHECK(session->canUndo());
    CHECK(session->canRedo());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost1, 1e-9);

    // New mutation branches history and clears redo stack
    REQUIRE(session->applyMutation("Set cost 3", [cost3](CatalogSnapshot& cat) {
        cat.pipes.front().base.wholesaleCost = cost3;
        return Status::success();
    }).ok());
    CHECK(session->canUndo());
    CHECK(!session->canRedo());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost3, 1e-9);

    // Undo returns to state 1 (not discarded state 2)
    REQUIRE(session->undo().ok());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost1, 1e-9);

    // Failed mutation must not alter state or push an undo entry
    const auto failRes = session->applyMutation("Failing mutation", [](CatalogSnapshot& cat) {
        cat.pipes.front().base.wholesaleCost = -123.0;
        return Status::failure(ErrorCode::ValidationFailed, "Negative cost rejected");
    });
    CHECK(!failRes.ok());
    CHECK_NEAR(session->currentCatalog().pipes.front().base.wholesaleCost, cost1, 1e-9);
}
