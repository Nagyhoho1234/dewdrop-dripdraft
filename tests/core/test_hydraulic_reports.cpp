// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/hydraulic_reports.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <limits>
#include <string>
#include <vector>

#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

std::string fmt2(double value) {
    if (std::fabs(value) < 0.005) {
        value = 0.0;
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(2) << value;
    return oss.str();
}

std::string fmt3(double value) {
    if (std::fabs(value) < 0.0005) {
        value = 0.0;
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(3) << value;
    return oss.str();
}

std::string readFileBytes(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::filesystem::path makeTempTestDir(const std::string& tag) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = std::filesystem::temp_directory_path() /
               ("irrigation_reports_test_" + tag + "_" + std::to_string(now));
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void removeTempDirSafe(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) {
        return;
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
        std::error_code pEc;
        std::filesystem::permissions(
            entry.path(),
            std::filesystem::perms::owner_write | std::filesystem::perms::owner_read,
            std::filesystem::perm_options::add,
            pEc);
    }
    std::filesystem::remove_all(dir, ec);
}

int countRtfBraceBalance(const std::string& rtf) {
    int balance = 0;
    for (std::size_t i = 0; i < rtf.size(); ++i) {
        if (rtf[i] == '\\' && i + 1 < rtf.size()) {
            const char next = rtf[i + 1];
            if (next == '\\' || next == '{' || next == '}') {
                ++i;
                continue;
            }
        }
        if (rtf[i] == '{') {
            ++balance;
        } else if (rtf[i] == '}') {
            --balance;
            if (balance < 0) {
                return balance;
            }
        }
    }
    return balance;
}

Project makeReportCatalogProject(UnitPreset preset) {
    auto proj = Project::createNew(preset, DesignSize::Medium);
    proj.metadata.projectName = "Report Test Project";
    proj.designParameters.maxZonePipeVelocityMs = 1.5;
    proj.designParameters.maxMainlinePipeVelocityMs = 1.5;
    proj.designParameters.maxVelocityIterations = 20;

    auto addPipe = [&](const std::string& id, double dMm, double c,
                       double allowM, double cost, const std::string& usage) {
        PipeCatalogItem p;
        p.base.id = id;
        p.base.description = id;
        p.base.supplierCode = "SUP1";
        p.base.usageCode = usage;
        p.base.wholesaleCost = cost;
        p.base.retailPrice = cost * 2.0;
        p.pipeType = "PVC";
        p.nominalDiameterMm = dMm;
        p.actualDiameterMm = dMm;
        p.roughnessC = c;
        p.allowablePressureM = allowM;
        proj.catalog.pipes.push_back(p);
    };
    addPipe("P15", 15.0, 140.0, 60.0, 1.0, "MLZ");
    addPipe("P20", 20.0, 142.0, 60.0, 1.5, "MLZ");
    addPipe("P25", 25.0, 144.0, 60.0, 2.0, "MLZ");
    addPipe("P32", 32.0, 146.0, 60.0, 3.0, "MLZ");

    ValveCatalogItem v;
    v.base.id = "V25";
    v.base.description = "25mm Electric Valve";
    v.base.supplierCode = "SUP1";
    v.headlossConstant = 0.2;
    v.headlossIndex = 2.0;
    v.headlossIntercept = 0.1;
    v.minFlowM3h = 0.05;
    v.maxFlowM3h = 20.0;
    proj.catalog.valves.push_back(v);

    NozzleCatalogItem n;
    n.base.id = "N_STD";
    n.base.description = "Std Nozzle";
    n.base.supplierCode = "SUP1";
    n.flowConstant = 100.0;
    n.flowIndex = 0.5;
    n.radiusEqA = 1.0;
    n.radiusEqB = 0.5;
    n.minPressureM = 10.0;
    n.maxPressureM = 35.0;
    proj.catalog.nozzles.push_back(n);

    OutletCatalogItem o;
    o.base.id = "O_STD";
    o.base.description = "Std Sprinkler";
    o.base.supplierCode = "SUP1";
    o.arcType = OutletArcType::Matched;
    o.defaultNozzleId = "N_STD";
    o.linkedNozzleIds = {"N_STD"};
    o.defaultPressureM = 20.0;
    o.defaultArcDeg = 90.0;
    o.flowToleranceAbovePct = 3.2;
    o.flowToleranceBelowPct = 3.2;
    proj.catalog.outlets.push_back(o);

    return proj;
}

std::pair<Project, HydraulicDesignReport> buildAt01(UnitPreset preset) {
    Project proj = makeReportCatalogProject(preset);
    proj.metadata.projectName = "AT-01 Single Outlet";

    WaterSupplyEntity ws;
    ws.name = "Main Supply";
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 0.6667;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.catalogValveId = "V25";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.position = {15.0, 0.0};
    cv.runTime = {1, 0};
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.catalogOutletId = "O_STD";
    out.linkedNozzleId = "N_STD";
    out.position = {30.0, 0.0};
    out.targetPressureM = 20.0;
    out.arcDeg = 90.0;
    out.flowLh = 100.0 * std::sqrt(20.0) * 0.25;
    const EntityId outId = proj.addEntity(out);

    PipeEntity mainPipe;
    mainPipe.startNodeId = wsId;
    mainPipe.endNodeId = cvId;
    mainPipe.computerSized = true;
    proj.addEntity(mainPipe);

    PipeEntity zonePipe;
    zonePipe.startNodeId = cvId;
    zonePipe.endNodeId = outId;
    zonePipe.computerSized = true;
    proj.addEntity(zonePipe);

    auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{cvId, {1, 0}}};
    auto res = engine->runDesign(proj, opts);
    REQUIRE(res.ok());
    return {proj, *res.value};
}

struct At02Fixture {
    Project project;
    HydraulicDesignReport report;
    EntityId valveId = kInvalidEntityId;
    EntityId blId = kInvalidEntityId;
    EntityId tlId = kInvalidEntityId;
    EntityId trId = kInvalidEntityId;
    EntityId brId = kInvalidEntityId;
};

At02Fixture buildAt02(UnitPreset preset) {
    At02Fixture fx;
    fx.project = makeReportCatalogProject(preset);
    fx.project.metadata.projectName = "AT-02 Four Corner";

    WaterSupplyEntity ws;
    ws.name = "Turf Supply";
    ws.position = {10.0, 1.75};
    ws.headM = 21.0;
    ws.staticHeadM = 21.0;
    ws.maxFlowLs = 0.6667;
    const EntityId wsId = fx.project.addEntity(ws);

    ControlValveEntity cv;
    cv.catalogValveId = "V25";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = ZonePipeType::L;
    cv.position = {6.75, 1.75};
    cv.runTime = {0, 28};
    fx.valveId = fx.project.addEntity(cv);

    HydraulicJunctionEntity midJ;
    midJ.position = {3.5, 1.75};
    midJ.permanent = true;
    const EntityId midId = fx.project.addEntity(midJ);

    auto addCorner = [&](const Point2D& pos) {
        OutletEntity o;
        o.catalogOutletId = "O_STD";
        o.linkedNozzleId = "N_STD";
        o.position = pos;
        o.targetPressureM = 20.0;
        o.arcDeg = 90.0;
        o.flowLh = 100.0 * std::sqrt(20.0) * 0.25;
        return fx.project.addEntity(o);
    };

    fx.blId = addCorner({0.0, 0.0});
    fx.tlId = addCorner({0.0, 3.5});
    fx.trId = addCorner({3.5, 3.5});
    fx.brId = addCorner({3.5, 0.0});

    auto addPipe = [&](EntityId a, EntityId b) {
        PipeEntity p;
        p.startNodeId = a;
        p.endNodeId = b;
        p.computerSized = true;
        fx.project.addEntity(p);
    };
    addPipe(wsId, fx.valveId);
    addPipe(fx.valveId, midId);
    addPipe(midId, fx.trId);
    addPipe(midId, fx.brId);
    addPipe(fx.trId, fx.tlId);
    addPipe(fx.brId, fx.blId);

    auto engine = createHydraulicDesignEngine();
    DesignRunOptions opts;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{fx.valveId, {0, 28}}};
    auto res = engine->runDesign(fx.project, opts);
    REQUIRE(res.ok());
    fx.report = *res.value;
    return fx;
}

Project makeSharedAreaProject(UnitPreset preset, HydraulicDesignReport& outReport) {
    Project proj = makeReportCatalogProject(preset);
    proj.metadata.projectName = "Shared Area Project";

    WaterSupplyEntity ws;
    ws.name = "Park Supply";
    ws.position = {0.0, 0.0};
    ws.headM = 30.0;
    ws.maxFlowLs = 5.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv1;
    cv1.catalogValveId = "V25";
    cv1.zoneName = "Zone A";
    cv1.position = {5.0, 2.0};
    cv1.runTime = {0, 30};
    const EntityId cv1Id = proj.addEntity(cv1);

    ControlValveEntity cv2;
    cv2.catalogValveId = "V25";
    cv2.zoneName = "Zone B";
    cv2.position = {5.0, 8.0};
    cv2.runTime = {0, 45};
    const EntityId cv2Id = proj.addEntity(cv2);

    // 10m x 10m = 100 m2 irrigation area, required depth = 0.01 m (10 mm), max intensity = 20 mm/h.
    IrrigationAreaEntity area;
    area.name = "Lawn 1";
    area.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}};
    area.requirementMode = WaterRequirementMode::Depth;
    area.requiredWaterValue = 0.01;
    area.maxIntensityMmh = 20.0;
    proj.addEntity(area);

    // Zone A has 1 outlet (200 L/h), Zone B has 3 outlets (600 L/h) -> 25% / 75% flow split.
    auto addOutlet = [&](const Point2D& pos, double flowLh) {
        OutletEntity o;
        o.catalogOutletId = "O_STD";
        o.linkedNozzleId = "N_STD";
        o.position = pos;
        o.targetPressureM = 20.0;
        o.arcDeg = 90.0;
        o.flowLh = flowLh;
        return proj.addEntity(o);
    };
    const EntityId o1 = addOutlet({2.0, 2.0}, 200.0);
    const EntityId o2 = addOutlet({2.0, 8.0}, 200.0);
    const EntityId o3 = addOutlet({5.0, 8.0}, 200.0);
    const EntityId o4 = addOutlet({8.0, 8.0}, 200.0);

    auto addPipe = [&](EntityId a, EntityId b) {
        PipeEntity p;
        p.startNodeId = a;
        p.endNodeId = b;
        p.computerSized = true;
        proj.addEntity(p);
    };
    addPipe(wsId, cv1Id);
    addPipe(cv1Id, o1);
    addPipe(wsId, cv2Id);
    addPipe(cv2Id, o2);
    addPipe(o2, o3);
    addPipe(o3, o4);

    outReport.executed = true;
    outReport.converged = true;
    outReport.isFlatProject = true;

    ZoneDesignSummary z1;
    z1.controlValveId = cv1Id;
    z1.zoneName = "Zone A";
    z1.runTime = {0, 30};
    z1.connectedOutletCount = 1;
    z1.totalFlowLh = 200.0;
    z1.totalFlowLs = 200.0 / 3600.0;

    ZoneDesignSummary z2;
    z2.controlValveId = cv2Id;
    z2.zoneName = "Zone B";
    z2.runTime = {0, 45};
    z2.connectedOutletCount = 3;
    z2.totalFlowLh = 600.0;
    z2.totalFlowLs = 600.0 / 3600.0;

    outReport.zones = {z1, z2};
    return proj;
}

}  // namespace

TEST_CASE("HydraulicReports: DesignSummary Metric and US exact formatting") {
    auto gen = createHydraulicReportGenerator();

    // Metric preset
    {
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        REQUIRE(design.zones.size() == 1);
        const auto& z = design.zones.front();

        const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
        CHECK_EQ(rep.kind, HydraulicReportKind::DesignSummary);
        CHECK_EQ(rep.title, std::string("Design Summary"));
        CHECK_EQ(rep.projectName, std::string("AT-01 Single Outlet"));
        CHECK_EQ(rep.activeUnitsSummary,
                 std::string("Preset: Metric | Flow: L/min | Pressure: m | Area: m2 | Volume: m3 | Precip: mm/h"));
        REQUIRE(rep.sections.size() == 2);
        const auto& sec = rep.sections.front();
        CHECK_EQ(sec.columns.size(), static_cast<std::size_t>(15));
        REQUIRE(sec.rows.size() == 1);
        const auto& cells = sec.rows.front().cells;
        REQUIRE(cells.size() == 15);

        CHECK_EQ(cells[0], std::string("Zone no. 1"));
        CHECK_EQ(cells[1], fmt2(convertFlow(z.totalFlowLs, FlowUnit::LitersPerSecond, FlowUnit::LitersPerMinute)));
        CHECK_EQ(cells[2], fmt2(z.minAllowableOutletPressureM));
        CHECK_EQ(cells[3], fmt2(z.maxAllowableOutletPressureM));
        CHECK_EQ(cells[4], fmt2(z.allowableVariationPct));
        CHECK_EQ(cells[5], std::string("0.00"));
        CHECK_EQ(cells[6], fmt3(z.worstNormalizedDeviation));
        CHECK_EQ(cells[7], fmt2(z.presentValveDownstreamPressureM));
        CHECK_EQ(cells[8], fmt2(z.valveHeadlossM));
        CHECK_EQ(cells[9], fmt2(z.requiredValveDownstreamPressureM));
        CHECK_EQ(cells[10], fmt2(z.minActualOutletPressureM));
        CHECK(cells[11].rfind(fmt2(z.maxActualOutletPressureM), 0) == 0);  // may carry " ***"

        // FH-P2-19 / FH-P3-05: Outlet Locations (X,Y) table
        const auto& locSec = rep.sections[1];
        CHECK_EQ(locSec.title, std::string("Outlet Locations (X,Y)"));
        REQUIRE(locSec.rows.size() == 1);
        CHECK_EQ(locSec.rows[0].cells[1], std::string("Zone no. 1"));
        CHECK_EQ(locSec.rows[0].cells[2], std::string("30.00"));
        CHECK_EQ(locSec.rows[0].cells[3], std::string("0.00"));
        CHECK_EQ(locSec.rows[0].cells[4], std::string("0.00"));
    }

    // US preset
    {
        const auto [proj, design] = buildAt01(UnitPreset::US);
        REQUIRE(design.zones.size() == 1);
        const auto& z = design.zones.front();

        const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
        CHECK_EQ(rep.activeUnitsSummary,
                 std::string("Preset: US | Flow: US gpm | Pressure: psi | Area: ft2 | Volume: US gal | Precip: in/h"));
        REQUIRE(rep.sections.size() == 2);
        REQUIRE(rep.sections.front().rows.size() == 1);
        const auto& cells = rep.sections.front().rows.front().cells;
        CHECK_EQ(cells[1], fmt2(convertFlow(z.totalFlowLs, FlowUnit::LitersPerSecond, FlowUnit::UsGpm)));
        CHECK_EQ(cells[2], fmt2(convertPressure(z.minAllowableOutletPressureM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[3], fmt2(convertPressure(z.maxAllowableOutletPressureM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[7], fmt2(convertPressure(z.presentValveDownstreamPressureM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[8], fmt2(convertPressure(z.valveHeadlossM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[9], fmt2(convertPressure(z.requiredValveDownstreamPressureM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[10], fmt2(convertPressure(z.minActualOutletPressureM, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK(cells[11].rfind(fmt2(convertPressure(z.maxActualOutletPressureM, PressureUnit::MeterHead, PressureUnit::Psi)), 0) == 0);  // may carry " ***"
    }
}

TEST_CASE("HydraulicReports: DEC-05 mixed limits and diagnostics notes in DesignSummary") {
    auto proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.projectName = "Mixed Zone Test";

    HydraulicDesignReport design;
    design.executed = true;
    design.converged = false;

    ZoneDesignSummary z;
    z.controlValveId = 42;
    z.zoneName = "Mixed Zone";
    z.totalFlowLs = 0.25;
    z.mixedLimits = true;
    z.limitsDisplayText = "mixed limits";
    z.minAllowableOutletPressureM = 12.0;
    z.maxAllowableOutletPressureM = 30.0;
    z.allowableVariationPct = 50.0;
    z.actualVariationPct = 20.0;
    z.worstNormalizedDeviation = 0.3456;
    z.presentValveDownstreamPressureM = 24.5;
    z.valveHeadlossM = 1.25;
    z.requiredValveDownstreamPressureM = 21.0;
    z.minActualOutletPressureM = 19.5;
    z.maxActualOutletPressureM = 23.0;
    design.zones.push_back(z);

    Diagnostic w;
    w.severity = DiagnosticSeverity::Warning;
    w.code = ErrorCode::ValidationFailed;
    w.ruleId = "HYD-WARN";
    w.message = "Sample warning message";
    design.diagnostics.push_back(w);

    Diagnostic e;
    e.severity = DiagnosticSeverity::Error;
    e.code = ErrorCode::TopologicalViolation;
    e.ruleId = "HYD-ERR";
    e.message = "Sample error message";
    design.diagnostics.push_back(e);

    auto gen = createHydraulicReportGenerator();
    const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
    REQUIRE(rep.sections.size() == 1);
    const auto& sec = rep.sections.front();
    REQUIRE(sec.rows.size() == 1);
    const auto& cells = sec.rows.front().cells;
    REQUIRE(cells.size() == 15);

    // DEC-05: display "mixed limits" for allowable min/max & variations.
    CHECK_EQ(cells[2], std::string("mixed limits"));
    CHECK_EQ(cells[3], std::string("mixed limits"));
    CHECK_EQ(cells[4], std::string("mixed limits"));
    CHECK_EQ(cells[5], std::string("mixed limits"));
    // Actual deviation and pressures must still be formatted numerically.
    CHECK_EQ(cells[6], std::string("0.346"));
    CHECK_EQ(cells[7], std::string("24.50"));
    CHECK_EQ(cells[8], std::string("1.25"));
    CHECK_EQ(cells[9], std::string("21.00"));
    CHECK_EQ(cells[10], std::string("19.50"));
    CHECK_EQ(cells[11], std::string("23.00"));

    bool sawConvergedNo = false;
    for (const auto& [k, v] : sec.metadata) {
        if (k == "Converged" && v == "No") {
            sawConvergedNo = true;
        }
    }
    CHECK(sawConvergedNo);

    bool sawDiagSummary = false;
    bool sawWarning = false;
    bool sawError = false;
    for (const auto& note : sec.notes) {
        if (note.find("1 error(s), 1 warning(s)") != std::string::npos) sawDiagSummary = true;
        if (note.find("Sample warning message") != std::string::npos) sawWarning = true;
        if (note.find("Sample error message") != std::string::npos) sawError = true;
    }
    CHECK(sawDiagSummary);
    CHECK(sawWarning);
    CHECK(sawError);
}

TEST_CASE("HydraulicReports: SystemDuty report Metric, US, and Water Supply fallback") {
    auto gen = createHydraulicReportGenerator();

    // Named water supply, Metric
    {
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        REQUIRE(design.systemDutyRows.size() == 1);
        const auto& d = design.systemDutyRows.front();

        const auto rep = gen->generateReport(HydraulicReportKind::SystemDuty, proj, design);
        CHECK_EQ(rep.title, std::string("System Duty Report"));
        REQUIRE(rep.sections.size() == 1);
        const auto& sec = rep.sections.front();
        CHECK_EQ(sec.columns.size(), static_cast<std::size_t>(8));
        REQUIRE(sec.rows.size() == 1);
        const auto& cells = sec.rows.front().cells;
        CHECK_EQ(cells[0], std::string("Main Supply"));
        CHECK_EQ(cells[1], std::string("1"));
        CHECK_EQ(cells[2], std::string("Zone no. 1"));
        CHECK_EQ(cells[3], std::string("0:00"));
        CHECK_EQ(cells[4], std::string("1:00"));
        CHECK_EQ(cells[5], fmt2(d.requiredPressureM));
        CHECK_EQ(cells[6], fmt2(d.availablePressureM));
        CHECK_EQ(cells[7], fmt2(convertFlow(d.flowLs, FlowUnit::LitersPerSecond, FlowUnit::LitersPerMinute)));
    }

    // Fallback water supply name + US units + 0:28 duration
    {
        Project proj = Project::createNew(UnitPreset::US);
        HydraulicDesignReport design;
        SystemDutyRow row;
        row.dutyNo = 2;
        row.controlValveId = 10;
        row.zoneName = "Spray Zone";
        row.timeOn = {0, 0};
        row.timeOff = {0, 28};
        row.requiredPressureM = 20.0;
        row.availablePressureM = 25.0;
        row.flowLs = 0.5;
        design.systemDutyRows.push_back(row);

        const auto rep = gen->generateReport(HydraulicReportKind::SystemDuty, proj, design);
        REQUIRE(rep.sections.size() == 1);
        REQUIRE(rep.sections.front().rows.size() == 1);
        const auto& cells = rep.sections.front().rows.front().cells;
        CHECK_EQ(cells[0], std::string("Water Supply"));
        CHECK_EQ(cells[1], std::string("2"));
        CHECK_EQ(cells[3], std::string("0:00"));
        CHECK_EQ(cells[4], std::string("0:28"));
        CHECK_EQ(cells[5], fmt2(convertPressure(20.0, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[6], fmt2(convertPressure(25.0, PressureUnit::MeterHead, PressureUnit::Psi)));
        CHECK_EQ(cells[7], fmt2(convertFlow(0.5, FlowUnit::LitersPerSecond, FlowUnit::UsGpm)));
    }
}

TEST_CASE("HydraulicReports: ZoneFlow report with and without Irrigation Areas") {
    auto gen = createHydraulicReportGenerator();

    // Without Irrigation Areas -> "-" for precip rate and max precip rate
    {
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
        CHECK_EQ(rep.title, std::string("Zone Flow Report"));
        REQUIRE(rep.sections.size() == 1);
        const auto& sec = rep.sections.front();
        CHECK_EQ(sec.columns.size(), static_cast<std::size_t>(6));
        REQUIRE(sec.rows.size() == 1);
        const auto& cells = sec.rows.front().cells;
        CHECK_EQ(cells[0], std::string("Zone no. 1"));
        CHECK_EQ(cells[1], std::string("1"));
        CHECK_EQ(cells[3], std::string("0:01:00"));
        CHECK_EQ(cells[4], std::string("-"));
        CHECK_EQ(cells[5], std::string("-"));
    }

    // With shared Irrigation Area -> precip rate = 800 L/h / 100 m2 = 8.00 mm/h, max = 20.00 mm/h
    {
        HydraulicDesignReport design;
        Project proj = makeSharedAreaProject(UnitPreset::Metric, design);
        const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
        REQUIRE(rep.sections.size() == 1);
        const auto& rows = rep.sections.front().rows;
        REQUIRE(rows.size() == 2);
        CHECK_EQ(rows[0].cells[0], std::string("Zone A"));
        CHECK_EQ(rows[0].cells[3], std::string("0:00:30"));
        CHECK_EQ(rows[0].cells[4], std::string("8.00"));
        CHECK_EQ(rows[0].cells[5], std::string("20.00"));
        CHECK_EQ(rows[1].cells[0], std::string("Zone B"));
        CHECK_EQ(rows[1].cells[3], std::string("0:00:45"));
        CHECK_EQ(rows[1].cells[4], std::string("8.00"));
        CHECK_EQ(rows[1].cells[5], std::string("20.00"));
    }

    // Same shared area in US preset -> inches/hour
    {
        HydraulicDesignReport design;
        Project proj = makeSharedAreaProject(UnitPreset::US, design);
        const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
        const auto& rows = rep.sections.front().rows;
        REQUIRE(rows.size() == 2);
        const std::string expectedPrecip =
            fmt2(convertPrecipitation(8.0, PrecipitationUnit::MillimetersPerHour, PrecipitationUnit::InchesPerHour));
        const std::string expectedMax =
            fmt2(convertPrecipitation(20.0, PrecipitationUnit::MillimetersPerHour, PrecipitationUnit::InchesPerHour));
        CHECK_EQ(rows[0].cells[4], expectedPrecip);
        CHECK_EQ(rows[0].cells[5], expectedMax);
    }
}

TEST_CASE("HydraulicReports: WaterRequirements DEC-10 flow-proportional area and empty note") {
    auto gen = createHydraulicReportGenerator();

    // No areas -> clear note
    {
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        const auto rep = gen->generateReport(HydraulicReportKind::WaterRequirements, proj, design);
        CHECK_EQ(rep.title, std::string("Water Requirements"));
        REQUIRE(rep.sections.size() == 1);
        CHECK(rep.sections.front().rows.empty());
        CHECK(!rep.sections.front().notes.empty());
    }

    // Shared area DEC-10: Zone A (200 L/h) -> 25 m2, Zone B (600 L/h) -> 75 m2 (total 100 m2).
    {
        HydraulicDesignReport design;
        Project proj = makeSharedAreaProject(UnitPreset::Metric, design);
        const auto rep = gen->generateReport(HydraulicReportKind::WaterRequirements, proj, design);
        REQUIRE(rep.sections.size() == 1);
        const auto& sec = rep.sections.front();
        CHECK_EQ(sec.columns.size(), static_cast<std::size_t>(9));
        REQUIRE(sec.rows.size() == 2);

        const auto& rA = sec.rows[0].cells;
        CHECK_EQ(rA[0], std::string("Lawn 1"));
        CHECK_EQ(rA[1], std::string("Zone A"));
        CHECK_EQ(rA[2], fmt2(convertFlow(200.0, FlowUnit::LitersPerHour, FlowUnit::LitersPerMinute)));
        CHECK_EQ(rA[3], std::string("25.00"));
        CHECK_EQ(rA[4], std::string("10.00"));  // 0.01 m = 10.00 mm
        CHECK_EQ(rA[5], std::string("10.00"));
        CHECK_EQ(rA[6], std::string("0.25"));   // 25% of 1.00 m3
        CHECK_EQ(rA[7], std::string("1.00"));
        CHECK_EQ(rA[8], std::string("1:15"));   // 1000 L / 800 L/h = 75 min = 1:15

        const auto& rB = sec.rows[1].cells;
        CHECK_EQ(rB[0], std::string("Lawn 1"));
        CHECK_EQ(rB[1], std::string("Zone B"));
        CHECK_EQ(rB[2], fmt2(convertFlow(600.0, FlowUnit::LitersPerHour, FlowUnit::LitersPerMinute)));
        CHECK_EQ(rB[3], std::string("75.00"));
        CHECK_EQ(rB[4], std::string("10.00"));
        CHECK_EQ(rB[5], std::string("10.00"));
        CHECK_EQ(rB[6], std::string("0.75"));   // 75% of 1.00 m3
        CHECK_EQ(rB[7], std::string("1.00"));
        CHECK_EQ(rB[8], std::string("1:15"));
    }

    // US preset checks on same DEC-10 area
    {
        HydraulicDesignReport design;
        Project proj = makeSharedAreaProject(UnitPreset::US, design);
        const auto rep = gen->generateReport(HydraulicReportKind::WaterRequirements, proj, design);
        const auto& rA = rep.sections.front().rows[0].cells;
        CHECK_EQ(rA[3], fmt2(convertArea(25.0, AreaUnit::SquareMeters, AreaUnit::SquareFeet)));
        CHECK_EQ(rA[4], fmt2(convertLength(0.01, LengthUnit::Meter, LengthUnit::Inch)));
        CHECK_EQ(rA[6], fmt2(convertVolume(0.25, VolumeUnit::CubicMeters, VolumeUnit::UsGallons)));
    }
}

TEST_CASE("HydraulicReports: All 6 export formats structure and escaping") {
    GeneratedReport rep;
    rep.kind = HydraulicReportKind::DesignSummary;
    rep.title = "A & B <Summary> \"Test\"";
    rep.projectName = "Lawn, North \"Wing\" {1}";
    rep.activeUnitsSummary = "Preset: Metric | Flow: L/min";

    ReportSection sec;
    sec.title = "Zones & {Limits}";
    sec.metadata = {{"Key <1>", "Val & \"2\""}};
    sec.columns = {
        {"zone", "Zone, Name", false},
        {"note", "Note \\ Details", false},
        {"flow", "Flow", true}
    };
    sec.rows.push_back(ReportRow{{"North & \"Main\"", "a<b, {c}\\d\te\nf", "12.34"}});
    sec.notes.push_back("Note with & < > \" {braces} \\backslash");
    rep.sections.push_back(std::move(sec));

    auto gen = createHydraulicReportGenerator();

    // TXT
    const std::string txt = gen->formatReport(rep, ReportExportFormat::Txt);
    CHECK(txt.find(rep.title) != std::string::npos);
    CHECK(txt.find("====") != std::string::npos);
    CHECK(txt.find("----") != std::string::npos);
    CHECK(txt.find("12.34") != std::string::npos);
    CHECK(txt.find("Notes:") != std::string::npos);

    // HTML
    const std::string html = gen->formatReport(rep, ReportExportFormat::Html);
    CHECK(html.find("<!DOCTYPE html>") == 0);
    CHECK(html.find("</html>") != std::string::npos);
    CHECK(html.find("<style>") != std::string::npos);
    CHECK(html.find("A &amp; B &lt;Summary&gt; &quot;Test&quot;") != std::string::npos);
    CHECK(html.find("a&lt;b, {c}\\d\te\nf") != std::string::npos);
    CHECK(html.find("North &amp; &quot;Main&quot;") != std::string::npos);

    // RTF
    const std::string rtf = gen->formatReport(rep, ReportExportFormat::Rtf);
    CHECK(rtf.find("{\\rtf1\\ansi\\deff0") == 0);
    CHECK(rtf.find("\\{c\\}\\\\d") != std::string::npos);
    CHECK(rtf.find("\\{1\\}") != std::string::npos);
    CHECK_EQ(countRtfBraceBalance(rtf), 0);

    // CSV (RFC 4180)
    const std::string csv = gen->formatReport(rep, ReportExportFormat::Csv);
    CHECK(csv.find("\"Zone, Name\"") != std::string::npos);
    CHECK(csv.find("\"North & \"\"Main\"\"\"") != std::string::npos);
    CHECK(csv.find("\"a<b, {c}\\d\te\nf\"") != std::string::npos);

    // TSV (tabs/newlines sanitized inside cells)
    const std::string tsv = gen->formatReport(rep, ReportExportFormat::Tsv);
    CHECK(tsv.find("a<b, {c}\\d e f") != std::string::npos);
    CHECK(tsv.find("Zone, Name\tNote \\ Details\tFlow\n") != std::string::npos);

    // XML
    const std::string xml = gen->formatReport(rep, ReportExportFormat::Xml);
    CHECK(xml.find("<?xml version=\"1.0\" encoding=\"UTF-8\"?>") == 0);
    CHECK(xml.find("</report>") != std::string::npos);
    CHECK(xml.find("&amp;") != std::string::npos);
    CHECK(xml.find("&lt;") != std::string::npos);
    CHECK(xml.find("&gt;") != std::string::npos);
    CHECK(xml.find("&quot;") != std::string::npos);
}

TEST_CASE("HydraulicReports: exportReportToFile guards, atomic replace, and read-only check") {
    auto gen = createHydraulicReportGenerator();
    const auto [proj, design] = buildAt01(UnitPreset::Metric);
    const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);

    // Empty path guard
    const Status emptyRes = gen->exportReportToFile(rep, ReportExportFormat::Txt, {});
    CHECK(!emptyRes.ok());
    CHECK_EQ(emptyRes.error, ErrorCode::InvalidArgument);

    const auto tmpDir = makeTempTestDir("export");
    const auto nestedDir = tmpDir / "sub" / "reports";
    const auto targetPath = nestedDir / "summary.csv";

    // Directory path guard
    const Status dirRes = gen->exportReportToFile(rep, ReportExportFormat::Csv, tmpDir);
    CHECK(!dirRes.ok());
    CHECK_EQ(dirRes.error, ErrorCode::InvalidArgument);

    // Round-trip create missing parent dirs + write
    const Status writeRes = gen->exportReportToFile(rep, ReportExportFormat::Csv, targetPath);
    CHECK(writeRes.ok());
    const std::string expectedCsv = gen->formatReport(rep, ReportExportFormat::Csv);
    CHECK_EQ(readFileBytes(targetPath), expectedCsv);

    // Replace existing writable file atomically
    const auto repHtml = gen->generateReport(HydraulicReportKind::SystemDuty, proj, design);
    const Status overwriteRes = gen->exportReportToFile(repHtml, ReportExportFormat::Html, targetPath);
    CHECK(overwriteRes.ok());
    CHECK_EQ(readFileBytes(targetPath), gen->formatReport(repHtml, ReportExportFormat::Html));

    // Read-only guard
    std::error_code ec;
    std::filesystem::permissions(
        targetPath,
        std::filesystem::perms::owner_write |
            std::filesystem::perms::group_write |
            std::filesystem::perms::others_write,
        std::filesystem::perm_options::remove,
        ec);
    const std::string beforeRoContent = readFileBytes(targetPath);

    const Status roRes = gen->exportReportToFile(rep, ReportExportFormat::Txt, targetPath);
    CHECK(!roRes.ok());
    CHECK_EQ(roRes.error, ErrorCode::ReadOnlyFile);
    CHECK_EQ(readFileBytes(targetPath), beforeRoContent);

    // Restore permissions before cleanup on Windows
    std::filesystem::permissions(
        targetPath,
        std::filesystem::perms::owner_write,
        std::filesystem::perm_options::add,
        ec);
    removeTempDirSafe(tmpDir);
}

TEST_CASE("HydraulicReports: buildZonePressureMarkers AT-01 offset and AT-02 symmetry") {
    auto gen = createHydraulicReportGenerator();

    // AT-01 single outlet -> min & max offset from identical outlet coordinates
    {
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        PressureLimitMarkerSettings settings;
        settings.offsetWorldM = 0.75;

        const auto markers = gen->buildZonePressureMarkers(proj, design, {}, settings);
        REQUIRE(markers.size() == 2);
        const auto& minM = markers[0];
        const auto& maxM = markers[1];
        CHECK(!minM.isMaxPressure);
        CHECK(maxM.isMaxPressure);
        CHECK_EQ(minM.outletId, maxM.outletId);
        CHECK(std::hypot(maxM.position.x - minM.position.x,
                         maxM.position.y - minM.position.y) > 1.0);
        CHECK_NEAR(maxM.position.y - minM.position.y, 1.5, 1e-6);
        CHECK(minM.formattedLabel.find("Min: ") == 0);
        CHECK(minM.formattedLabel.find(" m") != std::string::npos);
        CHECK(maxM.formattedLabel.find("Max: ") == 0);
        CHECK(maxM.formattedLabel.find(" m") != std::string::npos);
    }

    // AT-02 symmetry -> distinct min (left) and max (right) markers at exact outlet positions
    {
        auto fx = buildAt02(UnitPreset::US);
        const auto markers = gen->buildZonePressureMarkers(fx.project, fx.report);
        REQUIRE(markers.size() == 2);
        const auto& minM = markers[0];
        const auto& maxM = markers[1];
        CHECK(!minM.isMaxPressure);
        CHECK(maxM.isMaxPressure);
        CHECK(minM.outletId == fx.tlId || minM.outletId == fx.blId);
        CHECK(maxM.outletId == fx.trId || maxM.outletId == fx.brId);
        CHECK(maxM.pressureM > minM.pressureM);
        CHECK_NEAR(minM.position.x, 0.0, 1e-6);
        CHECK_NEAR(maxM.position.x, 3.5, 1e-6);
        CHECK(minM.formattedLabel.find("Min: ") == 0);
        CHECK(minM.formattedLabel.find(" psi") != std::string::npos);
        CHECK(maxM.formattedLabel.find("Max: ") == 0);
        CHECK(maxM.formattedLabel.find(" psi") != std::string::npos);

        // Selected valve filter: non-matching valve returns empty
        const auto none = gen->buildZonePressureMarkers(fx.project, fx.report, {999999});
        CHECK(none.empty());

        // Selected valve filter: matching valve returns both markers
        const auto filtered = gen->buildZonePressureMarkers(fx.project, fx.report, {fx.valveId});
        CHECK_EQ(filtered.size(), static_cast<std::size_t>(2));
    }
}

TEST_CASE("HydraulicReports: non-junction nodes sample terrain elevation in reports (FH-P2-16)") {
    auto [proj, design] = buildAt01(UnitPreset::Metric);

    // Add sloped terrain spanning X in [0, 30], Y in [-10, 10]: Z = 0.2 * X
    // => WS(0,0)=0.00, CV(15,0)=3.00, Outlet(30,0)=6.00
    SpotHeightEntity s1; s1.position = {0.0, -10.0}; s1.heightM = 0.0; proj.addEntity(s1);
    SpotHeightEntity s2; s2.position = {0.0, 10.0}; s2.heightM = 0.0; proj.addEntity(s2);
    SpotHeightEntity s3; s3.position = {30.0, -10.0}; s3.heightM = 6.0; proj.addEntity(s3);
    SpotHeightEntity s4; s4.position = {30.0, 10.0}; s4.heightM = 6.0; proj.addEntity(s4);

    auto gen = createHydraulicReportGenerator();

    // DesignSummary Outlet Locations (X,Y) includes sampled Z=6.00
    const auto sumRep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
    REQUIRE(sumRep.sections.size() == 2);
    CHECK_EQ(sumRep.sections[1].title, std::string("Outlet Locations (X,Y)"));
    REQUIRE(sumRep.sections[1].rows.size() == 1);
    CHECK_EQ(sumRep.sections[1].rows[0].cells[4], std::string("6.00"));

    // ZoneDesignPipe samples CV (3.00) and Outlet (6.00) start/end Z.
    const auto zPipeRep = gen->generateReport(HydraulicReportKind::ZoneDesignPipe, proj, design);
    REQUIRE(!zPipeRep.sections.empty());
    REQUIRE(!zPipeRep.sections[0].rows.empty());
    const auto& zCells = zPipeRep.sections[0].rows[0].cells;
    REQUIRE(zCells.size() >= 8);
    CHECK_EQ(zCells[6], std::string("3.00"));
    CHECK_EQ(zCells[7], std::string("6.00"));
}

TEST_CASE("HydraulicReports: Design Summary flags out-of-range actuals with *** and adds valve/head columns") {
    auto gen = createHydraulicReportGenerator();
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.client.name = "ACME Turf";
    proj.metadata.designDetails.designer = "J. Smith";
    proj.metadata.designDetails.notes = "Check pressures";
    HydraulicDesignReport design;
    ZoneDesignSummary z;
    z.zoneName = "Zone no. 1";
    z.totalFlowLs = 1.0;
    z.minAllowableOutletPressureM = 20.0;
    z.maxAllowableOutletPressureM = 30.0;
    z.allowableVariationPct = 10.0;
    z.actualVariationPct = 14.0;       // exceeds allowable -> flagged
    z.minActualOutletPressureM = 18.0; // below min allowable -> flagged
    z.maxActualOutletPressureM = 28.0; // within -> not flagged
    z.presentValveDownstreamPressureM = 25.0;
    z.valveHeadlossM = 2.0;
    design.zones.push_back(z);

    const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
    REQUIRE(!rep.sections.empty());
    const auto& sec = rep.sections.front();
    REQUIRE(sec.rows.size() == 1);
    const auto& cells = sec.rows.front().cells;
    REQUIRE(cells.size() == sec.columns.size());
    CHECK(cells[5].find("***") != std::string::npos);
    CHECK(cells[10].find("***") != std::string::npos);
    CHECK(cells[11].find("***") == std::string::npos);
    CHECK_EQ(cells[13], fmt2(25.0));  // Zone Head (D/S)
    CHECK_EQ(cells[14], fmt2(27.0));  // Zone Head (U/S) = D/S + valve headloss

    bool sawClient = false;
    bool sawNotes = false;
    for (const auto& kv : sec.metadata) {
        if (kv.first == "Client" && kv.second == "ACME Turf") sawClient = true;
        if (kv.first == "Notes / Comments" && kv.second == "Check pressures") sawNotes = true;
    }
    CHECK(sawClient);
    CHECK(sawNotes);
}

TEST_CASE("HydraulicReports: Zone Flow report carries the cycle banner and dd:hh:mm times") {
    auto gen = createHydraulicReportGenerator();
    const auto [proj, design] = buildAt01(UnitPreset::Metric);
    const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
    REQUIRE(rep.sections.size() == 1);
    bool banner = false;
    for (const auto& n : rep.sections.front().notes) {
        if (n.find("Cycle Time is 1 day") != std::string::npos) banner = true;
    }
    CHECK(banner);
}

TEST_CASE("PressureLimitMarkerSettings defaults and showMinPressure/showMaxPressure filtering") {
    PressureLimitMarkerSettings settings;
    CHECK_EQ(settings.printerPageLength, 58);
    CHECK_EQ(settings.borderType, std::string("IBM"));
    CHECK_EQ(settings.symbolSize, 6);
    CHECK(settings.showMinPressure);
    CHECK(settings.showMaxPressure);

    auto gen = createHydraulicReportGenerator();
    const auto [proj, design] = buildAt01(UnitPreset::Metric);

    const auto both = gen->buildZonePressureMarkers(proj, design, {}, settings);
    CHECK(both.size() == 2);

    settings.showMinPressure = false;
    const auto onlyMax = gen->buildZonePressureMarkers(proj, design, {}, settings);
    REQUIRE(onlyMax.size() == 1);
    CHECK(onlyMax.front().isMaxPressure);

    settings.showMinPressure = true;
    settings.showMaxPressure = false;
    const auto onlyMin = gen->buildZonePressureMarkers(proj, design, {}, settings);
    REQUIRE(onlyMin.size() == 1);
    CHECK(!onlyMin.front().isMaxPressure);
}
TEST_CASE("WP7: pipe table never prints \"-0.00\" or \"nan\"") {
    auto [proj, design] = buildAt01(UnitPreset::Metric);
    bool patched = false;
    for (auto& pr : design.pipeResults) {
        if (pr.role == PipeNetworkRole::Zone) {
            pr.hydraulic.elevationChangeM = -0.001;  // rounds to 0.00 -> must not show "-0.00"
            pr.hydraulic.velocityMs = std::numeric_limits<double>::quiet_NaN();
            pr.hydraulic.headlossM = -0.0001;  // rounds to 0.000 at 3 decimals
            patched = true;
        }
    }
    REQUIRE(patched);
    auto gen = createHydraulicReportGenerator();
    const auto rep = gen->generateReport(HydraulicReportKind::ZoneDesignFull, proj, design);
    REQUIRE(!rep.sections.empty());
    REQUIRE(!rep.sections[0].rows.empty());
    const auto& cells = rep.sections[0].rows[0].cells;
    REQUIRE(cells.size() >= 7);
    CHECK_EQ(cells[4], std::string("-"));      // NaN velocity
    CHECK_EQ(cells[5], std::string("0.000"));  // -0.0001 -> no negative zero
    CHECK_EQ(cells[6], std::string("0.00"));   // -0.001 -> no negative zero
}

TEST_CASE("WP7: report export works for Unicode (non-ANSI) file and folder names") {
    auto gen = createHydraulicReportGenerator();
    const auto [proj, design] = buildAt01(UnitPreset::Metric);
    const auto rep = gen->generateReport(HydraulicReportKind::DesignSummary, proj, design);
    const auto tmpDir = makeTempTestDir("export_unicode");
    const std::u8string dirName = u8"jelent\u00E9s-\u0151\u0171-\u56FE";
    const std::u8string fileName = u8"\u00F6sszegz\u00E9s-\u0151.csv";
    const auto target = tmpDir / std::filesystem::path(dirName) / std::filesystem::path(fileName);
    const Status st = gen->exportReportToFile(rep, ReportExportFormat::Csv, target);
    CHECK(st.ok());
    CHECK_EQ(readFileBytes(target), gen->formatReport(rep, ReportExportFormat::Csv));
}

TEST_CASE("WP7: an unset (non-finite) max allowable pressure prints an em dash, never inf") {
    auto gen = createHydraulicReportGenerator();
    auto [proj, design] = buildAt01(UnitPreset::Metric);
    for (auto& z : design.zones) {
        z.mixedLimits = false;
        z.maxAllowableOutletPressureM = std::numeric_limits<double>::infinity();
    }
    bool checked = false;
    for (auto kind : {HydraulicReportKind::DesignSummary, HydraulicReportKind::SystemDuty,
                      HydraulicReportKind::ZoneFlow}) {
        const auto rep = gen->generateReport(kind, proj, design);
        for (const auto& sec : rep.sections) {
            for (std::size_t c = 0; c < sec.columns.size(); ++c) {
                if (sec.columns[c].key != "max_allow_pressure") continue;
                for (const auto& row : sec.rows) {
                    CHECK_EQ(row.cells[c], std::string("\xE2\x80\x94"));
                    checked = true;
                }
            }
        }
    }
    CHECK(checked);
}

namespace {
// Restores the process-wide display format when a test ends.
struct DisplayFormatGuard {
    DisplayNumberFormat saved = displayNumberFormat();
    explicit DisplayFormatGuard(char decimal) { setDisplayNumberFormat(makeDisplayNumberFormat(decimal)); }
    ~DisplayFormatGuard() { setDisplayNumberFormat(saved); }
};
}  // namespace

TEST_CASE("P3: reports use the display decimal separator; CSV delimiter is ';' for decimal comma") {
    auto gen = createHydraulicReportGenerator();
    {
        DisplayFormatGuard g(',');
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
        REQUIRE(rep.sections.size() == 1);
        // Generated numeric cells carry a decimal comma and never a point.
        bool sawComma = false;
        for (const auto& row : rep.sections.front().rows) {
            for (const auto& cell : row.cells) {
                if (cell.find(',') != std::string::npos) sawComma = true;
            }
        }
        CHECK(sawComma);
        const std::string csv = gen->formatReport(rep, ReportExportFormat::Csv);
        CHECK(csv.find(';') != std::string::npos);
        CHECK(csv.find("\",\"") == std::string::npos);
        const auto firstLineEnd = csv.find('\n');
        CHECK(csv.substr(0, firstLineEnd).find(',') == std::string::npos);
    }
    {
        DisplayFormatGuard g('.');
        const auto [proj, design] = buildAt01(UnitPreset::Metric);
        const auto rep = gen->generateReport(HydraulicReportKind::ZoneFlow, proj, design);
        const std::string csv = gen->formatReport(rep, ReportExportFormat::Csv);
        CHECK(csv.find(';') == std::string::npos);
        CHECK(csv.find(',') != std::string::npos);
    }
}

TEST_CASE("P3: every human-readable format localizes numbers, XML stays machine-readable") {
    auto gen = createHydraulicReportGenerator();
    GeneratedReport rep;
    rep.kind = HydraulicReportKind::DesignSummary;
    rep.title = "T";
    ReportSection sec;
    sec.title = "S";
    sec.metadata = {{"Total", "12,34 m"}};
    sec.columns = {{"name", "Name; Zone", false}, {"flow", "Flow", true}};
    sec.rows.push_back(ReportRow{{"Zone A1,5 a;b", "12,34"}});
    sec.notes.push_back("Flow is 1,25 L/s");
    rep.sections.push_back(sec);

    DisplayFormatGuard g(',');
    const std::string txt = gen->formatReport(rep, ReportExportFormat::Txt);
    CHECK(txt.find("12,34") != std::string::npos);
    const std::string html = gen->formatReport(rep, ReportExportFormat::Html);
    CHECK(html.find("12,34") != std::string::npos);
    const std::string rtf = gen->formatReport(rep, ReportExportFormat::Rtf);
    CHECK(rtf.find("12,34") != std::string::npos);

    // CSV: ';' delimiter, cells containing ';' are quoted.
    const std::string csv = gen->formatReport(rep, ReportExportFormat::Csv);
    CHECK(csv.find("\"Name; Zone\";Flow\n") != std::string::npos);
    CHECK(csv.find("\"Zone A1,5 a;b\";12,34\n") != std::string::npos);

    // TSV: tab delimiter, localized numbers.
    const std::string tsv = gen->formatReport(rep, ReportExportFormat::Tsv);
    CHECK(tsv.find("Zone A1,5 a;b\t12,34\n") != std::string::npos);

    // XML (interchange): generated from the machine-formatted twin ('.'); free text
    // such as "Zone A1,5 a;b" is verbatim (no digit,digit guessing).
    GeneratedReport twin = rep;
    twin.sections[0].metadata = {{"Total", "12.34 m"}};
    twin.sections[0].rows[0].cells = {"Zone A1,5 a;b", "12.34"};
    twin.sections[0].notes = {"Flow is 1.25 L/s"};
    rep.hasMachineForm = true;
    rep.machineSections = twin.sections;
    rep.machineDiagnostics.push_back(Diagnostic{DiagnosticSeverity::Warning, ErrorCode::Ok, "R1",
                                                "Pressure 3.50 m too low", std::nullopt, std::nullopt});
    const std::string xml = gen->formatReport(rep, ReportExportFormat::Xml);
    CHECK(xml.find(">12.34</cell>") != std::string::npos);
    CHECK(xml.find("value=\"12.34 m\"") != std::string::npos);
    CHECK(xml.find("1.25 L/s") != std::string::npos);
    CHECK(xml.find("Zone A1,5 a;b") != std::string::npos);
    CHECK(xml.find("message=\"Pressure 3.50 m too low\"") != std::string::npos);
    CHECK(xml.find("12,34") == std::string::npos);

    // A report without a machine twin is emitted verbatim (nothing is rewritten).
    rep.hasMachineForm = false;
    const std::string verbatim = gen->formatReport(rep, ReportExportFormat::Xml);
    CHECK(verbatim.find(">12,34</cell>") != std::string::npos);
    CHECK(verbatim.find("Zone A1,5 a;b") != std::string::npos);
}
