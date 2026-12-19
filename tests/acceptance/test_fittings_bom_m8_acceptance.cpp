#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

namespace {

[[nodiscard]] std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return s;
}

[[nodiscard]] bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    return toLowerAscii(haystack).find(toLowerAscii(needle)) != std::string::npos;
}

[[nodiscard]] ConnectionPort makeTestPort(const std::string& code,
                                          ConnectionGender gender,
                                          const std::string& connType,
                                          double nominalMm) {
    ConnectionPort port;
    port.matchingCode = code;
    port.gender = gender;
    port.connectionType = connType;
    port.nominalDiameterMm = nominalMm;
    return port;
}

[[nodiscard]] PipeCatalogItem makeTestPipeItem(const std::string& id,
                                               const std::string& pipeType,
                                               const std::string& usage,
                                               double nominalMm,
                                               double actualMm,
                                               double wholesale,
                                               double retail,
                                               PriceBasis basis = PriceBasis::PerLength) {
    PipeCatalogItem p;
    p.base.id = id;
    p.base.description = id;
    p.base.warehouseCode = "WH-" + id;
    p.base.supplierCode = "REFP";
    p.base.label = id;
    p.base.usageCode = usage;
    p.base.wholesaleCost = wholesale;
    p.base.retailPrice = retail;
    p.pipeType = pipeType;
    p.nominalDiameterMm = nominalMm;
    p.actualDiameterMm = actualMm;
    p.roughnessC = 145.0;
    p.allowablePressureM = 100.0;
    p.priceBasis = basis;
    return p;
}

EntityId addPipe(Project& project,
                 EntityId startId,
                 EntityId endId,
                 PipeNetworkRole role,
                 const std::string& catalogPipeId,
                 bool computerSized = false) {
    PipeEntity pipe;
    pipe.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    pipe.startNodeId = startId;
    pipe.endNodeId = endId;
    pipe.catalogPipeId = catalogPipeId;
    pipe.computerSized = computerSized;
    pipe.permanentJunctions = false;
    pipe.networkRole = role;
    return project.addEntity(pipe);
}

[[nodiscard]] EntityId addJunction(Project& project, Point2D pos, bool permanent = true) {
    HydraulicJunctionEntity j;
    j.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    j.position = pos;
    j.permanent = permanent;
    j.symbolName = "JUNCTION";
    return project.addEntity(j);
}

[[nodiscard]] Project makeMinimalSingleValveBase(UnitPreset preset = UnitPreset::Metric) {
    Project p = makeEmptyProject(preset);
    p.catalog = makeReferenceTestCatalog();

    WaterSupplyEntity ws;
    ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 35.0;
    ws.staticHeadM = 35.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = p.addEntity(ws);

    ControlValveEntity cv;
    cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "valve_25mm";
    cv.zoneName = "Zone no. 1";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.runTime = {1, 0};
    const EntityId cvId = p.addEntity(cv);

    addPipe(p, wsId, cvId, PipeNetworkRole::Mainline, "pipe_pvc_m_20", false);
    return p;
}

[[nodiscard]] EntityId findValveId(const Project& project) {
    for (const auto& [id, ent] : project.entities) {
        if (std::holds_alternative<ControlValveEntity>(ent)) {
            return id;
        }
    }
    return kInvalidEntityId;
}

[[nodiscard]] const JunctionFittingAssignment* findAssignment(
    const FittingSelectionReport& report,
    EntityId nodeId) {
    for (const auto& a : report.assignments) {
        if (a.nodeId == nodeId) {
            return &a;
        }
    }
    return nullptr;
}

[[nodiscard]] int countFittingId(const std::vector<SelectedFittingRecord>& fittings,
                                 const CatalogItemId& itemId) {
    int total = 0;
    for (const auto& rec : fittings) {
        if (rec.itemId == itemId) {
            total += rec.quantity;
        }
    }
    return total;
}

[[nodiscard]] const PipeCatalogItem* findPipeItem(const CatalogSnapshot& catalog,
                                                  const CatalogItemId& id) {
    for (const auto& pipe : catalog.pipes) {
        if (pipe.base.id == id) {
            return &pipe;
        }
    }
    return nullptr;
}

[[nodiscard]] const PipeFittingMatchEntry* findMatchRule(const CatalogSnapshot& catalog,
                                                         const std::string& pipeType) {
    for (const auto& rule : catalog.pipeFittingMatches) {
        if (rule.pipeType == pipeType) {
            return &rule;
        }
    }
    return nullptr;
}

[[nodiscard]] double sumBomQuantity(const BomReportResult& bom,
                                    const CatalogItemId& itemId,
                                    std::optional<CatalogGroup> group = std::nullopt) {
    double total = 0.0;
    for (const auto& item : bom.items) {
        if (item.itemId == itemId && (!group.has_value() || item.group == *group)) {
            total += item.quantity;
        }
    }
    return total;
}

[[nodiscard]] bool hasBomItem(const BomReportResult& bom, const CatalogItemId& itemId) {
    return std::any_of(bom.items.begin(), bom.items.end(), [&](const BomLineItem& item) {
        return item.itemId == itemId && item.quantity > 0.0;
    });
}

[[nodiscard]] std::optional<Point2D> getEntityPoint2D(const Project& project, EntityId id) {
    const EntityVariant* ent = project.findEntity(id);
    if (!ent) {
        return std::nullopt;
    }
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        *ent);
}

[[nodiscard]] std::map<CatalogItemId, double> computeRawPipeLengthsById(const Project& project) {
    std::map<CatalogItemId, double> lengths;
    for (const auto& [id, ent] : project.entities) {
        const auto* pipe = std::get_if<PipeEntity>(&ent);
        if (!pipe) {
            continue;
        }
        double len = 0.0;
        if (pipe->hydraulicResult.has_value() && pipe->hydraulicResult->length3dM > 0.0) {
            len = pipe->hydraulicResult->length3dM;
        } else {
            const auto p1 = getEntityPoint2D(project, pipe->startNodeId);
            const auto p2 = getEntityPoint2D(project, pipe->endNodeId);
            if (p1 && p2) {
                len = std::hypot(p2->x - p1->x, p2->y - p1->y);
            }
        }
        lengths[pipe->catalogPipeId] += len;
    }
    return lengths;
}

[[nodiscard]] bool reportMentionsText(const GeneratedReport& report, const std::string& needle) {
    if (containsInsensitive(report.title, needle)) {
        return true;
    }
    for (const auto& section : report.sections) {
        if (containsInsensitive(section.title, needle)) {
            return true;
        }
        for (const auto& [k, v] : section.metadata) {
            if (containsInsensitive(k, needle) || containsInsensitive(v, needle)) {
                return true;
            }
        }
        for (const auto& note : section.notes) {
            if (containsInsensitive(note, needle)) {
                return true;
            }
        }
    }
    return false;
}

// Removes all occurrences of a JSON property named `key` (for legacy default test).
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
        while (valPos < json.size() && (json[valPos] == ' ' || json[valPos] == '\t')) {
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
        while (endPos < json.size() && (json[endPos] == ' ' || json[endPos] == '\t')) {
            ++endPos;
        }
        if (endPos < json.size() && json[endPos] == ',') {
            ++endPos;
            if (endPos < json.size() && json[endPos] == '\r') {
                ++endPos;
            }
            if (endPos < json.size() && json[endPos] == '\n') {
                ++endPos;
            }
            json.erase(lineStart + (lineStart == 0 ? 0 : 1),
                       endPos - (lineStart + (lineStart == 0 ? 0 : 1)));
            pos = lineStart;
        } else {
            std::size_t prevComma = json.rfind(',', pos);
            if (prevComma != std::string::npos) {
                json.erase(prevComma, endPos - prevComma);
                pos = prevComma;
            } else {
                json.erase(pos, endPos - pos);
            }
        }
    }
    return json;
}

[[nodiscard]] bool hasDuplicateCatalogIds(const CatalogSnapshot& cat) {
    std::set<CatalogItemId> seen;
    auto checkVec = [&](const auto& vec) {
        for (const auto& item : vec) {
            if (!seen.insert(item.base.id).second) {
                return true;
            }
        }
        return false;
    };
    return checkVec(cat.pipes) || checkVec(cat.valves) || checkVec(cat.otherHydraulics) ||
           checkVec(cat.pumps) || checkVec(cat.outlets) || checkVec(cat.nozzles) ||
           checkVec(cat.outletConnectors) || checkVec(cat.lateralTakeOffs) ||
           checkVec(cat.couplers) || checkVec(cat.elbows) || checkVec(cat.tees) ||
           checkVec(cat.crosses) || checkVec(cat.wires) || checkVec(cat.controllers) ||
           checkVec(cat.lights) || checkVec(cat.otherElectrics) ||
           checkVec(cat.miscellaneous);
}

void verifyAt02Case(UnitPreset preset, ZonePipeType zonePipeType, double expectedTotalRawM) {
    auto designEngine = createHydraulicDesignEngine();
    auto fittingEngine = createFittingSelectionEngine();
    auto bomEngine = createBomCostingEngine();
    REQUIRE(designEngine != nullptr);
    REQUIRE(fittingEngine != nullptr);
    REQUIRE(bomEngine != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(preset, zonePipeType);
    CHECK(!hasDuplicateCatalogIds(at02.project.catalog));

    const auto designRes = designEngine->runDesign(at02.project);
    REQUIRE(designRes.ok());
    REQUIRE(designRes.value->executed);
    REQUIRE(designRes.value->converged);

    const auto fitRes = fittingEngine->selectFittings(at02.project);
    REQUIRE(fitRes.ok());
    const FittingSelectionReport& fitReport = *fitRes.value;
    CHECK(fitReport.executed);
    CHECK_EQ(fitReport.junctionsUnsolved, 0);
    CHECK(fitReport.errors.empty());
    CHECK(fitReport.junctionsProcessed > 0);
    CHECK_EQ(fitReport.junctionsSolved, fitReport.junctionsProcessed);

    const auto bomRes =
        bomEngine->generateBomReport(BomReportKind::Bom, at02.project, {}, &fitReport);
    REQUIRE(bomRes.ok());
    const BomReportResult& bom = *bomRes.value;
    CHECK(bom.fittingErrors.empty());

    // Required AT-02 component counts per ACCEPTANCE_TESTS.md Section 3.4.6.
    CHECK_NEAR(sumBomQuantity(bom, "outlet_garden_spray", CatalogGroup::Outlets), 4.0, 1e-6);
    CHECK_NEAR(sumBomQuantity(bom, "nozzle_10_garden", CatalogGroup::Nozzles), 4.0, 1e-6);
    CHECK_NEAR(sumBomQuantity(bom, "riser_flex_swing_15", CatalogGroup::OutletConnectors), 4.0,
               1e-6);
    CHECK_NEAR(sumBomQuantity(bom, "valve_25mm", CatalogGroup::Valves), 1.0, 1e-6);

    // Raw pipe lengths sum to AT-02 geometry (~17.0 m Metric / ~16.95 m US).
    const auto rawLengths = computeRawPipeLengthsById(at02.project);
    double totalRawM = 0.0;
    for (const auto& [pipeId, len] : rawLengths) {
        totalRawM += len;
        const PipeCatalogItem* pipeItem = findPipeItem(at02.project.catalog, pipeId);
        REQUIRE(pipeItem != nullptr);
        const PipeFittingMatchEntry* matchRule =
            findMatchRule(at02.project.catalog, pipeItem->pipeType);
        const PipeTakeoffCalculation expectedTakeoff = computePipeTakeoff(
            *pipeItem, len, matchRule, at02.project.designParameters,
            at02.project.catalog.supplierMultipliers);

        bool foundPipeRow = false;
        for (const auto& row : bom.items) {
            if (row.group == CatalogGroup::Pipes && row.itemId == pipeId) {
                foundPipeRow = true;
                CHECK_NEAR(row.quantity, expectedTakeoff.roundedLengthM, 1e-3);
                CHECK_EQ(row.rolls, expectedTakeoff.wholeRolls);
                CHECK(row.quantity >= len * (1.0 + expectedTakeoff.extraAllowancePct / 100.0) -
                                          1e-6);
                break;
            }
        }
        CHECK(foundPipeRow);
    }
    CHECK_NEAR(totalRawM, expectedTotalRawM, 0.15);

    // Junction BOM must succeed and report non-empty sections with zero errors.
    const auto jBomRes =
        bomEngine->generateBomReport(BomReportKind::JunctionBom, at02.project, {}, &fitReport);
    REQUIRE(jBomRes.ok());
    CHECK(jBomRes.value->fittingErrors.empty());
    CHECK(!jBomRes.value->report.sections.empty());
    CHECK(!jBomRes.value->items.empty());
}

}  // namespace

TEST_CASE("AC-M8-AT02: Four-corner turf fitting selection and BOM (L & Z, Metric & US)") {
    // Metric: 3 * 3.5 m perimeter + 3.25 m zone feed + 3.25 m mainline = 17.0 m.
    verifyAt02Case(UnitPreset::Metric, ZonePipeType::L, 17.0);
    verifyAt02Case(UnitPreset::Metric, ZonePipeType::Z, 17.0);
    // US: 3 * 11.4 ft + 10.7 ft + 10.7 ft = 55.6 ft = 16.947 m.
    verifyAt02Case(UnitPreset::US, ZonePipeType::L, 16.947);
    verifyAt02Case(UnitPreset::US, ZonePipeType::Z, 16.947);
}

TEST_CASE("AC-M8-PREREQ: REQ-VAL-010 rejects unsized pipes and re-run overwrites manual edits") {
    auto designEngine = createHydraulicDesignEngine();
    auto fittingEngine = createFittingSelectionEngine();
    REQUIRE(designEngine != nullptr);
    REQUIRE(fittingEngine != nullptr);

    // 1. Fresh AT-02 before hydraulic design has computerSized pipes with empty catalogPipeId.
    {
        At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::Z);
        const auto res = fittingEngine->selectFittings(at02.project);
        CHECK(!res.ok());
        CHECK_EQ(res.error, ErrorCode::ValidationFailed);
    }

    // 2. Single computerSized pipe cleared after design still fails validation.
    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::Z);
    REQUIRE(designEngine->runDesign(at02.project).ok());
    {
        auto* pipe = std::get_if<PipeEntity>(at02.project.findEntityMutable(at02.zoneFeedPipeId));
        REQUIRE(pipe != nullptr);
        const CatalogItemId savedId = pipe->catalogPipeId;
        pipe->catalogPipeId.clear();
        pipe->computerSized = true;

        const auto failRes = fittingEngine->selectFittings(at02.project);
        CHECK(!failRes.ok());
        CHECK_EQ(failRes.error, ErrorCode::ValidationFailed);

        pipe->catalogPipeId = savedId;
    }

    // 3. Re-running selectFittings overwrites manual setEntityFittings edits on processed nodes.
    const auto firstRun = fittingEngine->selectFittings(at02.project);
    REQUIRE(firstRun.ok());
    REQUIRE(firstRun.value->junctionsUnsolved == 0);

    const std::vector<SelectedFittingRecord> manualEdit = {
        {"tee_pvc_20", 7, "manual override sentinel", {}}};
    REQUIRE(fittingEngine->setEntityFittings(at02.project, at02.midpointJunctionId, manualEdit)
                .ok());

    const auto* midAfterEdit =
        std::get_if<HydraulicJunctionEntity>(at02.project.findEntity(at02.midpointJunctionId));
    REQUIRE(midAfterEdit != nullptr);
    CHECK_EQ(countFittingId(midAfterEdit->selectedFittings, "tee_pvc_20"), 7);

    const auto secondRun = fittingEngine->selectFittings(at02.project);
    REQUIRE(secondRun.ok());
    const auto* midAfterRerun =
        std::get_if<HydraulicJunctionEntity>(at02.project.findEntity(at02.midpointJunctionId));
    REQUIRE(midAfterRerun != nullptr);
    CHECK(midAfterRerun->selectedFittings != manualEdit);
    CHECK_EQ(countFittingId(midAfterRerun->selectedFittings, "tee_pvc_20"), 0);
}

TEST_CASE("AC-M8-JUNCTIONS: End cap, reducer, elbow, LTO preference, DEC-17 cross, unsolved log") {
    auto fittingEngine = createFittingSelectionEngine();
    REQUIRE(fittingEngine != nullptr);

    // 1. 1-pipe free end selects End Cap.
    {
        Project p = makeMinimalSingleValveBase();
        const EntityId cvId = findValveId(p);
        const EntityId endJ = addJunction(p, {10.0, 0.0}, true);
        addPipe(p, cvId, endJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        const auto* assign = findAssignment(*res.value, endJ);
        REQUIRE(assign != nullptr);
        CHECK_EQ(assign->pipeDegree, 1);
        CHECK(assign->solved);
        CHECK_EQ(countFittingId(assign->fittings, "cap_pvc_15"), 1);
    }

    // 2. 2-pipe straight size transition selects coupler/reducer.
    {
        Project p = makeMinimalSingleValveBase();
        const EntityId cvId = findValveId(p);
        const EntityId midJ = addJunction(p, {10.0, 0.0}, true);
        const EntityId endJ = addJunction(p, {15.0, 0.0}, true);
        addPipe(p, cvId, midJ, PipeNetworkRole::Zone, "pipe_pvc_z_20", false);
        addPipe(p, midJ, endJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        const auto* assign = findAssignment(*res.value, midJ);
        REQUIRE(assign != nullptr);
        CHECK_EQ(assign->pipeDegree, 2);
        CHECK(assign->solved);
        CHECK_EQ(countFittingId(assign->fittings, "cpl_pvc_20_15"), 1);
    }

    // 3. 2-pipe 90-degree bend selects 90-degree elbow.
    {
        Project p = makeMinimalSingleValveBase();
        const EntityId cvId = findValveId(p);
        const EntityId bendJ = addJunction(p, {10.0, 0.0}, true);
        const EntityId endJ = addJunction(p, {10.0, 5.0}, true);
        addPipe(p, cvId, bendJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);
        addPipe(p, bendJ, endJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        const auto* assign = findAssignment(*res.value, bendJ);
        REQUIRE(assign != nullptr);
        CHECK_EQ(assign->pipeDegree, 2);
        CHECK(assign->solved);
        CHECK_EQ(countFittingId(assign->fittings, "elb_pvc_15_90"), 1);
    }

    // 4. 3-pipe junction prefers LateralTakeOff over Tee when compatible.
    {
        Project p = makeMinimalSingleValveBase();
        LateralTakeOffCatalogItem lto;
        lto.base.id = "lto_ldp_20_15_compat";
        lto.base.description = "LDP Compat LTO 20x15";
        lto.base.warehouseCode = "WH-LTOCOMPAT";
        lto.base.supplierCode = "REFF";
        lto.base.usageCode = "Y";
        lto.base.wholesaleCost = 0.50;
        lto.base.retailPrice = 0.85;
        lto.majorPipeType = "LDP";
        lto.minorPort = makeTestPort("LDP", ConnectionGender::Male, "B", 15.0);
        lto.minSubmainDiameterMm = 20.0;
        lto.lateralDiameterMm = 15.0;
        p.catalog.lateralTakeOffs.push_back(lto);

        const EntityId cvId = findValveId(p);
        const EntityId tJ = addJunction(p, {10.0, 0.0}, true);
        const EntityId eastJ = addJunction(p, {15.0, 0.0}, true);
        const EntityId northJ = addJunction(p, {10.0, 5.0}, true);
        addPipe(p, cvId, tJ, PipeNetworkRole::Zone, "pipe_ldp_l_20", false);
        addPipe(p, tJ, eastJ, PipeNetworkRole::Zone, "pipe_ldp_l_20", false);
        addPipe(p, tJ, northJ, PipeNetworkRole::Zone, "pipe_ldp_l_15", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        const auto* assign = findAssignment(*res.value, tJ);
        REQUIRE(assign != nullptr);
        CHECK_EQ(assign->pipeDegree, 3);
        CHECK(assign->solved);
        CHECK(countFittingId(assign->fittings, "lto_ldp_20_15_compat") >= 1);
        CHECK_EQ(countFittingId(assign->fittings, "tee_ldp_20_15"), 0);
    }

    // 5a. 4-pipe junction selects DEC-17 reducing Cross (major = collinear primary axis).
    {
        Project p = makeMinimalSingleValveBase();
        const EntityId cvId = findValveId(p);
        const EntityId xJ = addJunction(p, {10.0, 0.0}, true);
        const EntityId eastJ = addJunction(p, {15.0, 0.0}, true);
        const EntityId northJ = addJunction(p, {10.0, 5.0}, true);
        const EntityId southJ = addJunction(p, {10.0, -5.0}, true);
        addPipe(p, cvId, xJ, PipeNetworkRole::Zone, "pipe_pvc_z_25", false);
        addPipe(p, xJ, eastJ, PipeNetworkRole::Zone, "pipe_pvc_z_25", false);
        addPipe(p, xJ, northJ, PipeNetworkRole::Zone, "pipe_pvc_z_20", false);
        addPipe(p, xJ, southJ, PipeNetworkRole::Zone, "pipe_pvc_z_20", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        const auto* assign = findAssignment(*res.value, xJ);
        REQUIRE(assign != nullptr);
        CHECK_EQ(assign->pipeDegree, 4);
        CHECK(assign->solved);
        CHECK_EQ(countFittingId(assign->fittings, "crs_pvc_25_20"), 1);

        // 5b. Removing crosses falls back to two tees.
        p.catalog.crosses.clear();
        TeeCatalogItem tee2520;
        tee2520.base.id = "tee_pvc_25_20";
        tee2520.base.description = "PVC Reducing Tee 25x20S";
        tee2520.base.warehouseCode = "WH-TEE2520P";
        tee2520.base.supplierCode = "REFF";
        tee2520.base.usageCode = "Y";
        tee2520.base.wholesaleCost = 1.30;
        tee2520.base.retailPrice = 2.10;
        tee2520.majorPort = makeTestPort("PVC", ConnectionGender::Female, "S", 25.0);
        tee2520.minorPort = makeTestPort("PVC", ConnectionGender::Female, "S", 20.0);
        p.catalog.tees.push_back(tee2520);

        const auto fallbackRes = fittingEngine->selectFittings(p);
        REQUIRE(fallbackRes.ok());
        const auto* fallbackAssign = findAssignment(*fallbackRes.value, xJ);
        REQUIRE(fallbackAssign != nullptr);
        CHECK_EQ(fallbackAssign->pipeDegree, 4);
        CHECK(fallbackAssign->solved);
        CHECK_EQ(countFittingId(fallbackAssign->fittings, "crs_pvc_25_20"), 0);
        int totalTeeQty = 0;
        for (const auto& rec : fallbackAssign->fittings) {
            for (const auto& t : p.catalog.tees) {
                if (rec.itemId == t.base.id) {
                    totalTeeQty += rec.quantity;
                }
            }
        }
        CHECK_EQ(totalTeeQty, 2);
    }

    // 6. Unsolved incompatible junction does not halt execution and logs (X, Y) coordinates.
    {
        Project p = makeMinimalSingleValveBase();
        p.catalog.pipes.push_back(
            makeTestPipeItem("pipe_unk_19", "UNK", "Z", 19.0, 19.0, 1.0, 1.5));

        const EntityId cvId = findValveId(p);
        const EntityId goodJ = addJunction(p, {8.0, 0.0}, true);
        addPipe(p, cvId, goodJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);

        const Point2D badPos{12.34, 56.78};
        const EntityId badJ = addJunction(p, badPos, true);
        const EntityId badEndJ = addJunction(p, {17.34, 56.78}, true);
        addPipe(p, badJ, badEndJ, PipeNetworkRole::Zone, "pipe_unk_19", false);

        const auto res = fittingEngine->selectFittings(p);
        REQUIRE(res.ok());
        CHECK(res.value->executed);
        CHECK(res.value->junctionsSolved >= 1);
        CHECK(res.value->junctionsUnsolved >= 1);
        REQUIRE(!res.value->errors.empty());

        bool foundBadError = false;
        for (const auto& err : res.value->errors) {
            if (err.nodeId == badJ) {
                foundBadError = true;
                CHECK_NEAR(err.position.x, badPos.x, 1e-4);
                CHECK_NEAR(err.position.y, badPos.y, 1e-4);
                CHECK(!err.reason.empty());
            }
        }
        CHECK(foundBadError);
    }
}

TEST_CASE("AC-M8-OVERRIDES: setEntityFittings validation and BatchFittingFilterMode overrides") {
    auto fittingEngine = createFittingSelectionEngine();
    REQUIRE(fittingEngine != nullptr);

    // Build project with: 1x 90-deg bend, 1x straight transition, 1x unsolved incompatible node.
    Project p = makeMinimalSingleValveBase();
    p.catalog.pipes.push_back(
        makeTestPipeItem("pipe_unk_99", "UNK", "Z", 99.0, 99.0, 2.0, 3.0));

    const EntityId cvId = findValveId(p);
    const EntityId straightJ = addJunction(p, {8.0, 0.0}, true);
    const EntityId bendJ = addJunction(p, {12.0, 0.0}, true);
    const EntityId endJ = addJunction(p, {12.0, 5.0}, true);
    addPipe(p, cvId, straightJ, PipeNetworkRole::Zone, "pipe_pvc_z_20", false);
    addPipe(p, straightJ, bendJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);
    addPipe(p, bendJ, endJ, PipeNetworkRole::Zone, "pipe_pvc_z_15", false);

    const EntityId badJ = addJunction(p, {25.0, 25.0}, true);
    const EntityId badEndJ = addJunction(p, {30.0, 25.0}, true);
    addPipe(p, badJ, badEndJ, PipeNetworkRole::Zone, "pipe_unk_99", false);

    const auto reportRes = fittingEngine->selectFittings(p);
    REQUIRE(reportRes.ok());
    const FittingSelectionReport& lastReport = *reportRes.value;
    REQUIRE(!lastReport.errors.empty());

    // setEntityFittings rejects quantity <= 0.
    CHECK(!fittingEngine->setEntityFittings(p, bendJ, {{"elb_pvc_15_90", 0, "", {}}}).ok());
    CHECK(!fittingEngine->setEntityFittings(p, bendJ, {{"elb_pvc_15_90", -2, "", {}}}).ok());

    // setEntityFittings accepts valid positive quantity.
    const std::vector<SelectedFittingRecord> singleRec = {
        {"elb_pvc_15_90", 2, "single override", {}}};
    REQUIRE(fittingEngine->setEntityFittings(p, bendJ, singleRec).ok());
    {
        const auto* j = std::get_if<HydraulicJunctionEntity>(p.findEntity(bendJ));
        REQUIRE(j != nullptr);
        CHECK(j->selectedFittings == singleRec);
    }

    // BatchFittingFilterMode::BendAngleRange targets only the ~90-degree bend.
    const std::vector<SelectedFittingRecord> bendReplacement = {
        {"elb_pvc_20_90", 3, "bend batch", {}}};
    BatchFittingFilter bendFilter;
    bendFilter.mode = BatchFittingFilterMode::BendAngleRange;
    bendFilter.minBendAngleDeg = 80.0;
    bendFilter.maxBendAngleDeg = 100.0;
    const auto bendRes =
        fittingEngine->applyBatchFittingOverride(p, bendFilter, bendReplacement, &lastReport);
    REQUIRE(bendRes.ok());
    CHECK(*bendRes.value >= 1);
    {
        const auto* bendNode = std::get_if<HydraulicJunctionEntity>(p.findEntity(bendJ));
        const auto* straightNode = std::get_if<HydraulicJunctionEntity>(p.findEntity(straightJ));
        REQUIRE(bendNode != nullptr);
        REQUIRE(straightNode != nullptr);
        CHECK(bendNode->selectedFittings == bendReplacement);
        CHECK(straightNode->selectedFittings != bendReplacement);
    }

    // BatchFittingFilterMode::ExactErrors targets only the matching unsolved error node.
    std::string targetReason;
    for (const auto& err : lastReport.errors) {
        if (err.nodeId == badJ) {
            targetReason = err.reason;
            break;
        }
    }
    REQUIRE(!targetReason.empty());
    int expectedErrMatches = 0;
    for (const auto& err : lastReport.errors) {
        if (containsInsensitive(err.reason, targetReason)) {
            ++expectedErrMatches;
        }
    }
    REQUIRE(expectedErrMatches >= 1);
    const std::vector<SelectedFittingRecord> errReplacement = {
        {"cap_pvc_15", 1, "error batch", {}}};
    BatchFittingFilter errFilter;
    errFilter.mode = BatchFittingFilterMode::ExactErrors;
    errFilter.exactErrorSubstring = targetReason;
    const auto errRes =
        fittingEngine->applyBatchFittingOverride(p, errFilter, errReplacement, &lastReport);
    REQUIRE(errRes.ok());
    CHECK_EQ(*errRes.value, expectedErrMatches);
    {
        const auto* badNode = std::get_if<HydraulicJunctionEntity>(p.findEntity(badJ));
        const auto* bendNode = std::get_if<HydraulicJunctionEntity>(p.findEntity(bendJ));
        REQUIRE(badNode != nullptr);
        REQUIRE(bendNode != nullptr);
        CHECK(badNode->selectedFittings == errReplacement);
        CHECK(bendNode->selectedFittings == bendReplacement);
    }

    // BatchFittingFilterMode::AllFittings updates every junction with fittings.
    const std::vector<SelectedFittingRecord> allReplacement = {
        {"tee_pvc_15", 1, "all batch", {}}};
    BatchFittingFilter allFilter;
    allFilter.mode = BatchFittingFilterMode::AllFittings;
    const auto allRes =
        fittingEngine->applyBatchFittingOverride(p, allFilter, allReplacement, &lastReport);
    REQUIRE(allRes.ok());
    CHECK(*allRes.value >= 3);
    for (const EntityId jId : {straightJ, bendJ, badJ}) {
        const auto* node = std::get_if<HydraulicJunctionEntity>(p.findEntity(jId));
        REQUIRE(node != nullptr);
        CHECK(node->selectedFittings == allReplacement);
    }
}

TEST_CASE("AC-M8-AT04D: DEC-12 roll pricing formula and legacy omitted price_basis default") {
    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;

    SupplierMultiplierEntry supplier;
    supplier.supplierCode = "REFP";
    supplier.description = "Ref Pipe";
    supplier.basePrice = BasePriceType::Wholesale;
    supplier.multiplierA = 1.0;
    const std::vector<SupplierMultiplierEntry> suppliers = {supplier};

    PipeFittingMatchEntry rule;
    rule.pipeType = "PVC";
    rule.gender = ConnectionGender::Male;
    rule.connectionType = "S";
    rule.fittingType = "PVC";
    rule.extraAllowancePct = 10.0;
    rule.roundingM = 0.5;
    rule.rollLengthM = 6.0;

    // 1. PerLength with rollLengthM > 0:
    //    raw 10.1 -> +10% = 11.11 -> ceil to 0.5 = 11.5 -> ceil(11.5/6.0) = 2 rolls
    //    charge = 2 * 6.0 * 2.50 = 30.00
    {
        const PipeCatalogItem pipe =
            makeTestPipeItem("p_len", "PVC", "M", 20.0, 21.4, 2.50, 4.00, PriceBasis::PerLength);
        const PipeTakeoffCalculation calc =
            computePipeTakeoff(pipe, 10.1, &rule, params, suppliers);
        CHECK_NEAR(calc.rawLength3dM, 10.1, 1e-6);
        CHECK_NEAR(calc.lengthWithAllowanceM, 11.11, 1e-6);
        CHECK_NEAR(calc.roundedLengthM, 11.5, 1e-6);
        CHECK_EQ(calc.wholeRolls, 2);
        CHECK_EQ(calc.priceBasis, PriceBasis::PerLength);
        CHECK_NEAR(calc.extendedCost, 30.00, 1e-6);
    }

    // 2. PerRoll with rollLengthM > 0:
    //    same 2 whole rolls -> charge = 2 * 14.00 = 28.00
    {
        const PipeCatalogItem pipe =
            makeTestPipeItem("p_roll", "PVC", "M", 20.0, 21.4, 14.00, 20.00, PriceBasis::PerRoll);
        const PipeTakeoffCalculation calc =
            computePipeTakeoff(pipe, 10.1, &rule, params, suppliers);
        CHECK_NEAR(calc.roundedLengthM, 11.5, 1e-6);
        CHECK_EQ(calc.wholeRolls, 2);
        CHECK_EQ(calc.priceBasis, PriceBasis::PerRoll);
        CHECK_NEAR(calc.extendedCost, 28.00, 1e-6);
    }

    // 3. rollLengthM == 0 charges roundedLengthM * unitPrice.
    {
        PipeFittingMatchEntry noRollRule = rule;
        noRollRule.rollLengthM = 0.0;
        const PipeCatalogItem pipe =
            makeTestPipeItem("p_noroll", "PVC", "M", 20.0, 21.4, 2.50, 4.00, PriceBasis::PerLength);
        const PipeTakeoffCalculation calc =
            computePipeTakeoff(pipe, 10.1, &noRollRule, params, suppliers);
        CHECK_NEAR(calc.roundedLengthM, 11.5, 1e-6);
        CHECK_EQ(calc.wholeRolls, 0);
        CHECK_NEAR(calc.extendedCost, 11.5 * 2.50, 1e-6);
    }

    // 4. Legacy JSON omitting "price_basis" still defaults to PriceBasis::PerLength.
    {
        auto repo = createProjectRepository();
        REQUIRE(repo != nullptr);

        Project p = makeEmptyProject(UnitPreset::Metric);
        p.catalog = makeReferenceTestCatalog();
        REQUIRE(!p.catalog.pipes.empty());
        p.catalog.pipes.front().priceBasis = PriceBasis::PerRoll;

        const auto jsonRes = repo->serializeToJson(p, true);
        REQUIRE(jsonRes.ok());
        const std::string legacyJson = stripJsonProperty(*jsonRes.value, "price_basis");
        REQUIRE(legacyJson.find("\"price_basis\"") == std::string::npos);

        LoadOptions opts;
        opts.validateOnLoad = false;
        const auto loadedRes = repo->deserializeFromJson(legacyJson, opts);
        REQUIRE(loadedRes.ok());
        REQUIRE(!loadedRes.value->catalog.pipes.empty());
        for (const auto& pipe : loadedRes.value->catalog.pipes) {
            CHECK_EQ(pipe.priceBasis, PriceBasis::PerLength);
        }
    }
}

TEST_CASE("AC-M8-PRICING: DEC-11 pricing modes, Y/A/X assemblies, 5 BOM reports, 6-format export") {
    auto designEngine = createHydraulicDesignEngine();
    auto fittingEngine = createFittingSelectionEngine();
    auto bomEngine = createBomCostingEngine();
    auto reportGen = createHydraulicReportGenerator();
    REQUIRE(designEngine != nullptr);
    REQUIRE(fittingEngine != nullptr);
    REQUIRE(bomEngine != nullptr);
    REQUIRE(reportGen != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::Z);
    for (auto& supplier : at02.project.catalog.supplierMultipliers) {
        supplier.basePrice = BasePriceType::Wholesale;
        supplier.multiplierA = 0.80;
    }

    REQUIRE(designEngine->runDesign(at02.project).ok());
    const auto fitRes = fittingEngine->selectFittings(at02.project);
    REQUIRE(fitRes.ok());

    // 1. DEC-11: Wholesale, Retail, and Multiplier produce distinct consistent totals & header label.
    auto runWithPricing = [&](PricingType basis) -> BomReportResult {
        at02.project.designParameters.defaultPricingType = basis;
        at02.project.designParameters.wholesaleMarginPct = 0.0;
        at02.project.designParameters.retailDiscountPct = 0.0;
        const auto res = bomEngine->generateBomReport(BomReportKind::BomWithCosts, at02.project, {},
                                                      &(*fitRes.value));
        REQUIRE(res.ok());
        return *res.value;
    };

    const BomReportResult wholesaleBom = runWithPricing(PricingType::Wholesale);
    const BomReportResult retailBom = runWithPricing(PricingType::Retail);
    const BomReportResult multiplierBom = runWithPricing(PricingType::Multiplier);

    CHECK_EQ(wholesaleBom.activePricingBasis, PricingType::Wholesale);
    CHECK_EQ(retailBom.activePricingBasis, PricingType::Retail);
    CHECK_EQ(multiplierBom.activePricingBasis, PricingType::Multiplier);

    CHECK(multiplierBom.grandTotalCost > 0.0);
    CHECK(multiplierBom.grandTotalCost < wholesaleBom.grandTotalCost);
    CHECK(wholesaleBom.grandTotalCost < retailBom.grandTotalCost);
    CHECK_NEAR(multiplierBom.grandTotalCost, wholesaleBom.grandTotalCost * 0.80, 0.05);

    CHECK(!wholesaleBom.pricingBasisLabel.empty());
    CHECK(!retailBom.pricingBasisLabel.empty());
    CHECK(!multiplierBom.pricingBasisLabel.empty());
    CHECK(reportMentionsText(wholesaleBom.report, "wholesale"));
    CHECK(reportMentionsText(retailBom.report, "retail"));
    CHECK(reportMentionsText(multiplierBom.report, "multiplier"));

    // 2. Assembly expansion rules: Y stays single, A always expands, X depends on option.
    auto addMiscItem = [&](const std::string& id, const std::string& usage, bool isAsm,
                           const std::string& memberId = "") {
        MiscellaneousCatalogItem m;
        m.base.id = id;
        m.base.description = id;
        m.base.warehouseCode = "WH-" + id;
        m.base.supplierCode = "REFF";
        m.base.usageCode = usage;
        m.base.wholesaleCost = 5.0;
        m.base.retailPrice = 8.0;
        m.base.isAssembly = isAsm;
        if (isAsm && !memberId.empty()) {
            m.base.assemblyMembers.push_back(
                {CatalogGroup::Miscellaneous, memberId, 2.0, std::nullopt, {}});
        }
        at02.project.catalog.miscellaneous.push_back(m);
    };

    addMiscItem("misc_mem_y", "Y", false);
    addMiscItem("misc_mem_a", "Y", false);
    addMiscItem("misc_mem_x", "Y", false);
    addMiscItem("asm_y", "Y", true, "misc_mem_y");
    addMiscItem("asm_a", "A", true, "misc_mem_a");
    addMiscItem("asm_x", "X", true, "misc_mem_x");

    auto* midJunction =
        std::get_if<HydraulicJunctionEntity>(at02.project.findEntityMutable(at02.midpointJunctionId));
    REQUIRE(midJunction != nullptr);
    midJunction->selectedFittings.push_back({"asm_y", 1, "", {}});
    midJunction->selectedFittings.push_back({"asm_a", 1, "", {}});
    midJunction->selectedFittings.push_back({"asm_x", 1, "", {}});

    // Per FQHelp §3.7.3.1 (lines 8367-8380) & SPEC.md:69:
    //   Y = explode into constituent parts in main BOM
    //   A = keep as single assembly line item
    //   X = keep as single assembly line item + trailing breakdown section when enabled
    CostingReportOptions noExpandX;
    noExpandX.expandUsageXAssemblies = false;
    const auto bomNoXRes =
        bomEngine->generateBomReport(BomReportKind::Bom, at02.project, noExpandX, &(*fitRes.value));
    REQUIRE(bomNoXRes.ok());
    CHECK(!hasBomItem(*bomNoXRes.value, "asm_y"));
    CHECK(hasBomItem(*bomNoXRes.value, "misc_mem_y"));
    CHECK(hasBomItem(*bomNoXRes.value, "asm_a"));
    CHECK(!hasBomItem(*bomNoXRes.value, "misc_mem_a"));
    CHECK(hasBomItem(*bomNoXRes.value, "asm_x"));
    CHECK(!hasBomItem(*bomNoXRes.value, "misc_mem_x"));
    auto hasBreakdownSection = [](const BomReportResult& rep, const std::string& memberId) {
        for (const auto& sec : rep.report.sections) {
            if (sec.title.find("Usage X") != std::string::npos) {
                for (const auto& row : sec.rows) {
                    for (const auto& cell : row.cells) {
                        if (cell.find(memberId) != std::string::npos) return true;
                    }
                }
            }
        }
        return false;
    };
    CHECK(!hasBreakdownSection(*bomNoXRes.value, "misc_mem_x"));

    CostingReportOptions expandX;
    expandX.expandUsageXAssemblies = true;
    const auto bomXRes =
        bomEngine->generateBomReport(BomReportKind::Bom, at02.project, expandX, &(*fitRes.value));
    REQUIRE(bomXRes.ok());
    CHECK(!hasBomItem(*bomXRes.value, "asm_y"));
    CHECK(hasBomItem(*bomXRes.value, "misc_mem_y"));
    CHECK(hasBomItem(*bomXRes.value, "asm_a"));
    CHECK(!hasBomItem(*bomXRes.value, "misc_mem_a"));
    CHECK(hasBomItem(*bomXRes.value, "asm_x"));
    CHECK(!hasBomItem(*bomXRes.value, "misc_mem_x"));
    CHECK(hasBreakdownSection(*bomXRes.value, "misc_mem_x"));

    // 3. All 5 BomReportKind reports generate non-empty sections and export to all 6 formats.
    const std::vector<BomReportKind> allKinds = {
        BomReportKind::Bom,
        BomReportKind::ZoneMainlineBom,
        BomReportKind::BomBySupplier,
        BomReportKind::JunctionBom,
        BomReportKind::BomWithCosts};
    const std::vector<ReportExportFormat> allFormats = {
        ReportExportFormat::Txt,
        ReportExportFormat::Html,
        ReportExportFormat::Rtf,
        ReportExportFormat::Csv,
        ReportExportFormat::Tsv,
        ReportExportFormat::Xml};

    for (const BomReportKind kind : allKinds) {
        const auto res =
            bomEngine->generateBomReport(kind, at02.project, expandX, &(*fitRes.value));
        REQUIRE(res.ok());
        CHECK(!res.value->items.empty());
        CHECK(!res.value->report.sections.empty());

        for (const ReportExportFormat fmt : allFormats) {
            const std::string formatted = reportGen->formatReport(res.value->report, fmt);
            CHECK(!formatted.empty());
            if (fmt == ReportExportFormat::Html || fmt == ReportExportFormat::Xml) {
                CHECK(formatted.find('<') != std::string::npos);
            } else if (fmt == ReportExportFormat::Rtf) {
                CHECK(formatted.find("{\\rtf") != std::string::npos);
            } else if (fmt == ReportExportFormat::Csv) {
                CHECK(formatted.find(',') != std::string::npos);
            } else if (fmt == ReportExportFormat::Tsv) {
                CHECK(formatted.find('\t') != std::string::npos);
            }
        }
    }
}
