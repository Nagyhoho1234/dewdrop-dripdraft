#include <cmath>

#include "fixture_builders.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/validation.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

namespace {

bool hasDiagnosticWithLocation(const ValidationReport& report,
                               DiagnosticSeverity severity,
                               double x,
                               double y,
                               double tol = 0.05) {
    for (const auto& d : report.diagnostics) {
        if (d.severity == severity && d.location.has_value()) {
            if (std::fabs(d.location->x - x) <= tol &&
                std::fabs(d.location->y - y) <= tol) {
                return true;
            }
        }
    }
    return false;
}

bool hasErrorCode(const ValidationReport& report, ErrorCode code) {
    for (const auto& d : report.diagnostics) {
        if (d.severity == DiagnosticSeverity::Error && d.code == code) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("AC-VAL-001: AT-01 and AT-02 (both ZonePipeType L and Z) pass validation") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto at01Metric = makeAt01SingleOutletProject(UnitPreset::Metric);
    CHECK(validator->validateProject(at01Metric.project).isValid());

    const auto at01Us = makeAt01SingleOutletProject(UnitPreset::US);
    CHECK(validator->validateProject(at01Us.project).isValid());

    const auto at02L = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    CHECK(validator->validateProject(at02L.project).isValid());

    const auto at02Z = makeAt02FourCornerTurfProject(UnitPreset::US, ZonePipeType::Z);
    CHECK(validator->validateProject(at02Z.project).isValid());

    const auto refCatalog = makeReferenceTestCatalog();
    CHECK(validator->validateCatalog(refCatalog).isValid());
}

TEST_CASE("AC-VAL-AT03a: Unconnected 5th outlet at (5.0 ft, 5.0 ft) produces diagnostic with location") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto at03a = makeAt03aUnconnectedOutletProject(UnitPreset::US);
    const auto report = validator->validateProject(at03a.base.project);

    const double expectedX = 5.0 * kFeetToMeters;
    const double expectedY = 5.0 * kFeetToMeters;
    bool found = hasDiagnosticWithLocation(report, DiagnosticSeverity::Warning, expectedX, expectedY) ||
                 hasDiagnosticWithLocation(report, DiagnosticSeverity::Error, expectedX, expectedY);
    CHECK(found);
}

TEST_CASE("AC-VAL-AT03b: Unconnected control valve blocks with error and location") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto at03b = makeAt03bUnconnectedValveProject(UnitPreset::Metric);
    const auto report = validator->validateProject(at03b.base.project);

    CHECK(report.hasErrors());
    CHECK(hasDiagnosticWithLocation(report, DiagnosticSeverity::Error, 15.0, 0.0));
}

TEST_CASE("AC-VAL-AT03c: Direct outlet-to-water-supply connection rejected") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto at03c = makeAt03cDirectOutletToSupplyProject(UnitPreset::US);
    const auto report = validator->validateProject(at03c.project);

    CHECK(report.hasErrors());
    CHECK(hasErrorCode(report, ErrorCode::TopologicalViolation));
}

TEST_CASE("AC-VAL-AT03d: canDeleteEntity blocks deleting control valve between mainline and zone pipes") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto at03d = makeAt03dValveDeletionTargetProject(UnitPreset::Metric);
    const auto status = validator->canDeleteEntity(at03d.project, at03d.controlValveId);
    CHECK(!status.ok());
    CHECK(status.error == ErrorCode::TopologicalViolation ||
          status.error == ErrorCode::ValidationFailed);
}

TEST_CASE("AC-LIM-001: Control valve limit accepts 36 and rejects 37") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto p36 = makeProjectWithControlValves(36);
    CHECK(validator->validateProject(p36).isValid());

    const auto p37 = makeProjectWithControlValves(37);
    const auto report37 = validator->validateProject(p37);
    CHECK(report37.hasErrors());
    CHECK(hasErrorCode(report37, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-LIM-002: Junction pipe connection limit accepts 4 and rejects 5") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto j4 = makeProjectWithJunctionConnections(4);
    CHECK(validator->validateNetworkTopology(j4.project).isValid());

    const auto j5 = makeProjectWithJunctionConnections(5);
    const auto report5 = validator->validateNetworkTopology(j5.project);
    CHECK(report5.hasErrors());
    CHECK(hasErrorCode(report5, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-LIM-003: Irrigation area vertex limit accepts 91 and rejects 92") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto a91 = makeProjectWithIrrigationAreaVertices(91);
    CHECK(validator->validateProject(a91).isValid());

    const auto a92 = makeProjectWithIrrigationAreaVertices(92);
    const auto report92 = validator->validateProject(a92);
    CHECK(report92.hasErrors());
    CHECK(hasErrorCode(report92, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-LIM-004: Supplier code limit accepts 260 and rejects 261") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto c260 = makeCatalogWithSupplierCodes(260);
    CHECK(validator->validateCatalog(c260).isValid());

    const auto c261 = makeCatalogWithSupplierCodes(261);
    const auto report261 = validator->validateCatalog(c261);
    CHECK(report261.hasErrors());
    CHECK(hasErrorCode(report261, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-VAL-002: Pump connection limit accepts 2 and rejects 3") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto p2 = makeProjectWithPumpConnections(2);
    CHECK(validator->validateNetworkTopology(p2.project).isValid());

    const auto p3 = makeProjectWithPumpConnections(3);
    const auto report3 = validator->validateNetworkTopology(p3.project);
    CHECK(report3.hasErrors());
    CHECK(hasErrorCode(report3, ErrorCode::TopologicalViolation) ||
          hasErrorCode(report3, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-VAL-003: Duplicate parallel pipe is rejected by validateNetworkTopology and canAddPipe") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto dup = makeProjectWithDuplicateParallelPipe();
    const auto report = validator->validateNetworkTopology(dup.project);
    CHECK(report.hasErrors());
    CHECK(hasErrorCode(report, ErrorCode::TopologicalViolation));

    const auto addStatus = validator->canAddPipe(dup.project, dup.nodeA, dup.nodeB);
    CHECK(!addStatus.ok());
}

TEST_CASE("AC-VAL-004: Valve-under-head coincident exception passes while coincident outlets fail") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto vuh = makeProjectWithValveUnderHeadException();
    CHECK(validator->validateNetworkTopology(vuh.project).isValid());

    const auto twoOutlets = makeProjectWithTwoCoincidentOutlets();
    const auto report = validator->validateNetworkTopology(twoOutlets);
    CHECK(report.hasErrors());
}

TEST_CASE("AC-VAL-005: Two water supplies violate 1-supply limit") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto twoWs = makeProjectWithTwoWaterSupplies();
    const auto report = validator->validateProject(twoWs);
    CHECK(report.hasErrors());
    CHECK(hasErrorCode(report, ErrorCode::LimitExceeded));
}

TEST_CASE("AC-CAT-001: Assembly cycle, 2-outlet outlet assembly, and forbidden assemblies rejected") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto cycle = makeCatalogWithAssemblyCycle();
    CHECK(validator->validateCatalog(cycle).hasErrors());

    const auto twoOut = makeCatalogWithOutletAssemblyTwoOutlets();
    CHECK(validator->validateCatalog(twoOut).hasErrors());

    CHECK(validator->validateCatalog(makeCatalogWithForbiddenAssembly(CatalogGroup::Pipes)).hasErrors());
    CHECK(validator->validateCatalog(makeCatalogWithForbiddenAssembly(CatalogGroup::Wires)).hasErrors());
    // M12 (reopened DEC-13): Nozzle assemblies are now permitted with valid members
    // and cycle detection (tested thoroughly in AC-M12-NZASM).
}

TEST_CASE("AC-LAY-001: Built-in and non-empty user layers cannot be deleted; empty user layer can") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    const auto p = makeProjectWithUserLayers();
    CHECK(!validator->canDeleteLayer(p, builtInLayerName(BuiltInLayerId::Pipes)).ok());
    CHECK(!validator->canDeleteLayer(p, "USER_OCCUPIED").ok());
    CHECK(validator->canDeleteLayer(p, "USER_EMPTY").ok());
}

TEST_CASE("AC-CAT-002: portsCanMate enforces matching code, gender complementarity, and diameter") {
    ConnectionPort male20{"THD", ConnectionGender::Male, "T", 20.0};
    ConnectionPort female20{"THD", ConnectionGender::Female, "T", 20.0};
    ConnectionPort male25{"THD", ConnectionGender::Male, "T", 25.0};
    ConnectionPort nonePort{"NONE", ConnectionGender::None, "", 0.0};

    CHECK(portsCanMate(male20, female20));
    CHECK(!portsCanMate(male20, male20));
    CHECK(!portsCanMate(male20, male25));
    CHECK(!portsCanMate(male20, nonePort));
}

TEST_CASE("AC-DEC-001: DEC-05 n=0 nozzle, DEC-13 no nozzle assembly, DEC-16 unique nozzle IDs") {
    auto validator = createProjectValidator();
    REQUIRE(validator != nullptr);

    Project pcProj = Project::createNew(UnitPreset::Metric);
    NozzleCatalogItem pcNozzle;
    pcNozzle.base.id = "nz_pc_same_prefix_a";
    pcNozzle.base.description = "PC Emitter 01 Alpha";
    pcNozzle.base.supplierCode = "SUP1";
    pcNozzle.flowConstant = 4.0;
    pcNozzle.flowIndex = 0.0;
    pcNozzle.minPressureM = 10.0;
    pcNozzle.maxPressureM = 35.0;
    pcNozzle.arcDeg = 360.0;

    NozzleCatalogItem pcNozzle2 = pcNozzle;
    pcNozzle2.base.id = "nz_pc_same_prefix_b";
    pcNozzle2.base.description = "PC Emitter 02 Beta";
    pcNozzle2.flowConstant = 8.0;

    pcProj.catalog.nozzles.push_back(pcNozzle);
    pcProj.catalog.nozzles.push_back(pcNozzle2);

    OutletCatalogItem outlet;
    outlet.base.id = "out_pc";
    outlet.base.description = "PC Drip Body";
    outlet.base.supplierCode = "SUP1";
    outlet.arcType = OutletArcType::Matched;
    outlet.linkedNozzleIds = {pcNozzle.base.id, pcNozzle2.base.id};
    outlet.defaultNozzleId = pcNozzle2.base.id;
    pcProj.catalog.outlets.push_back(outlet);

    const auto pcReport = validator->validateCatalog(pcProj.catalog);
    CHECK(pcReport.isValid());
    CHECK_EQ(pcProj.catalog.outlets.front().defaultNozzleId, std::string("nz_pc_same_prefix_b"));

    // M12 (reopened DEC-13): Nozzle assemblies are permitted when valid;
    // cyclic nozzle assemblies are rejected by validation.
    CatalogSnapshot validNozzleAsm = pcProj.catalog;
    MiscellaneousCatalogItem misc;
    misc.base.id = "misc_1";
    misc.base.description = "Nozzle Screen";
    misc.base.supplierCode = "SUP1";
    misc.base.wholesaleCost = 0.25;
    misc.base.retailPrice = 0.50;
    misc.base.usageCode = "Y";
    validNozzleAsm.miscellaneous.push_back(misc);
    validNozzleAsm.nozzles.front().base.isAssembly = true;
    validNozzleAsm.nozzles.front().base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "misc_1", 1.0, std::nullopt, {}});
    CHECK(validator->validateCatalog(validNozzleAsm).isValid());

    CatalogSnapshot cyclicNozzleAsm = validNozzleAsm;
    cyclicNozzleAsm.nozzles.front().base.assemblyMembers.push_back(
        {CatalogGroup::Nozzles, cyclicNozzleAsm.nozzles.front().base.id, 1.0, std::nullopt, {}});
    CHECK(validator->validateCatalog(cyclicNozzleAsm).hasErrors());
}
