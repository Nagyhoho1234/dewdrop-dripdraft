// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <chrono>
#include <cmath>
#include <string>

#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

[[nodiscard]] Project makeSampleProject() {
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.projectName = "M8 BOM Test";
    auto mgr = createCatalogManager();
    proj.catalog = mgr->createReferenceTestCatalog();

    // Add a supplier with multipliers for DEC-11 tests.
    SupplierMultiplierEntry sup;
    sup.supplierCode = "SUPM";
    sup.description = "Multiplied Supplier";
    sup.basePrice = BasePriceType::Wholesale;
    sup.multiplierA = 1.2;
    sup.multiplierB = 0.9;
    sup.multiplierBEnabled = true;
    sup.multiplierC = 1.5;
    sup.multiplierCEnabled = false;
    proj.catalog.supplierMultipliers.push_back(sup);

    // Build small network: WS --(PVC M 25, 10m)--> CV --(LDP L 15, 20.4m)--> Outlet + Riser
    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "WS-1";
    ws.headM = 30.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = proj.addEntity(std::move(ws));

    ControlValveEntity cv;
    cv.position = {10.0, 0.0};
    cv.catalogValveId = "VLV-20-EL";
    cv.zoneName = "Zone A";
    cv.selectedFittings.push_back({"ADP-PVC-20S-LDP15", 1});
    const EntityId cvId = proj.addEntity(std::move(cv));

    OutletEntity out;
    out.position = {30.4, 0.0};
    out.catalogOutletId = "OUT-GARDEN-SPRAY";
    out.linkedNozzleId = "NZ-10GARDEN";
    out.riserId = "OC-SWING-15";
    out.selectedFittings.push_back({"ADP-LDP-15B-15TF", 1});
    const EntityId outId = proj.addEntity(std::move(out));

    PipeEntity pMain;
    pMain.startNodeId = wsId;
    pMain.endNodeId = cvId;
    pMain.catalogPipeId = "PIPE-PVC-M-25";
    pMain.computerSized = false;
    pMain.networkRole = PipeNetworkRole::Mainline;
    proj.addEntity(std::move(pMain));

    PipeEntity pZone;
    pZone.startNodeId = cvId;
    pZone.endNodeId = outId;
    pZone.catalogPipeId = "PIPE-LDP-L-15";
    pZone.computerSized = false;
    pZone.networkRole = PipeNetworkRole::Zone;
    proj.addEntity(std::move(pZone));

    return proj;
}

[[nodiscard]] const BomLineItem* findBomLine(const BomReportResult& res,
                                             const CatalogItemId& id) {
    for (const auto& item : res.items) {
        if (item.itemId == id) {
            return &item;
        }
    }
    return nullptr;
}

[[nodiscard]] bool sectionHasMetadata(const ReportSection& sec,
                                      const std::string& key,
                                      const std::string& value) {
    for (const auto& [k, v] : sec.metadata) {
        if (k == key && v == value) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("DEC-12 computePipeTakeoff allowance, rounding order, and PerLength vs PerRoll") {
    PipeCatalogItem pipe;
    pipe.base.id = "P-TEST";
    pipe.base.supplierCode = "REF1";
    pipe.base.wholesaleCost = 2.0;
    pipe.pipeType = "LDP";
    pipe.priceBasis = PriceBasis::PerLength;

    PipeFittingMatchEntry rule;
    rule.pipeType = "LDP";
    rule.extraAllowancePct = 10.0;
    rule.roundingM = 5.0;
    rule.rollLengthM = 50.0;

    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;

    // Raw = 100.0 -> L1 = 110.0 -> L2 = ceil(110/5)*5 = 110.0 -> rolls = ceil(110/50) = 3.
    const auto rLen = computePipeTakeoff(pipe, 100.0, &rule, params, {});
    CHECK_NEAR(rLen.lengthWithAllowanceM, 110.0, 1e-9);
    CHECK_NEAR(rLen.roundedLengthM, 110.0, 1e-9);
    CHECK_NEAR(rLen.zoneRoundedLengthM, 110.0, 1e-9);
    CHECK_EQ(rLen.wholeRolls, 3);
    CHECK_NEAR(rLen.extendedCost, 3.0 * 50.0 * 2.0, 1e-9);

    // Raw = 46.0 -> L1 = 50.6 -> L2 = ceil(50.6/5)*5 = 55.0 -> zoneRounded = 51 -> rolls = 2.
    const auto rRound = computePipeTakeoff(pipe, 46.0, &rule, params, {});
    CHECK_NEAR(rRound.lengthWithAllowanceM, 50.6, 1e-9);
    CHECK_NEAR(rRound.roundedLengthM, 55.0, 1e-9);
    CHECK_NEAR(rRound.zoneRoundedLengthM, 51.0, 1e-9);
    CHECK_EQ(rRound.wholeRolls, 2);
    CHECK_NEAR(rRound.extendedCost, 2.0 * 50.0 * 2.0, 1e-9);

    // PerRoll basis: charges wholeRolls * unitPrice
    pipe.priceBasis = PriceBasis::PerRoll;
    pipe.base.wholesaleCost = 75.0;
    const auto rRoll = computePipeTakeoff(pipe, 46.0, &rule, params, {});
    CHECK_EQ(rRoll.wholeRolls, 2);
    CHECK_NEAR(rRoll.extendedCost, 2.0 * 75.0, 1e-9);

    // No rolls (rollLengthM == 0): charges L2 * unitPrice
    rule.rollLengthM = 0.0;
    pipe.priceBasis = PriceBasis::PerLength;
    pipe.base.wholesaleCost = 3.0;
    const auto rNoRoll = computePipeTakeoff(pipe, 46.0, &rule, params, {});
    CHECK_EQ(rNoRoll.wholeRolls, 0);
    CHECK_NEAR(rNoRoll.extendedCost, 55.0 * 3.0, 1e-9);
}

TEST_CASE("WP6 BOM decimal-safe rounding, zone rolls from rounded length, per-roll without roll length") {
    PipeCatalogItem pipe;
    pipe.base.id = "P-WP6";
    pipe.base.wholesaleCost = 2.0;
    pipe.pipeType = "LDP";
    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;

    // 64.4 m + 10% = 70.84 (fp: 70.84000000000001) with 0.01 rounding -> 70.84, not 70.85.
    PipeFittingMatchEntry rule;
    rule.pipeType = "LDP";
    rule.extraAllowancePct = 10.0;
    rule.roundingM = 0.01;
    const auto a = computePipeTakeoff(pipe, 64.4, &rule, params, {});
    CHECK_NEAR(a.roundedLengthM, 70.84, 1e-9);

    // 180 m + 10% = 198 m, roll 6 -> exactly 33 rolls (not 34).
    rule.roundingM = 0.0;
    rule.rollLengthM = 6.0;
    const auto b = computePipeTakeoff(pipe, 180.0, &rule, params, {});
    CHECK_EQ(b.wholeRolls, 33);
    CHECK_NEAR(b.extendedCost, 33.0 * 6.0 * 2.0, 1e-9);

    // 60 m + 2.5% = 61.5 -> half-up 62 (Zone/Mainline).
    PipeFittingMatchEntry rule2;
    rule2.pipeType = "LDP";
    rule2.extraAllowancePct = 2.5;
    const auto c = computePipeTakeoff(pipe, 60.0, &rule2, params, {});
    CHECK_NEAR(c.zoneRoundedLengthM, 62.0, 1e-9);

    // D-R2-2: rolls = tolerant ceil of the REAL length incl. allowance (100.4 m on
    // 100 m rolls = 2), also for the Zone/Mainline variant whose displayed length
    // is rounded half-up to 100.  Cost = 2 rolls * 100 m * 2.0.
    PipeFittingMatchEntry rule3;
    rule3.pipeType = "LDP";
    rule3.roundingM = 10.0;
    rule3.rollLengthM = 100.0;
    const auto d = computePipeTakeoff(pipe, 100.4, &rule3, params, {});
    CHECK_NEAR(d.zoneRoundedLengthM, 100.0, 1e-9);
    CHECK_EQ(d.zoneWholeRolls, 2);
    CHECK_NEAR(d.zoneExtendedCost, 2.0 * 100.0 * 2.0, 1e-9);
    CHECK_EQ(d.wholeRolls, 2);
    CHECK_NEAR(d.roundedLengthM, 110.0, 1e-9);

    // Per-roll price with no Roll/Len: warning, not 100 m * roll price.
    PipeCatalogItem rollPipe = pipe;
    rollPipe.priceBasis = PriceBasis::PerRoll;
    rollPipe.base.wholesaleCost = 50.0;
    PipeFittingMatchEntry rule4;
    rule4.pipeType = "LDP";
    const auto e = computePipeTakeoff(rollPipe, 100.0, &rule4, params, {});
    // D-R2-3: costed as exactly 1 roll, flagged and warned.
    CHECK(!e.warning.empty());
    CHECK(e.rollLengthMissing);
    CHECK_EQ(e.wholeRolls, 1);
    CHECK_EQ(e.zoneWholeRolls, 1);
    CHECK_NEAR(e.extendedCost, 50.0, 1e-12);
    CHECK_NEAR(e.zoneExtendedCost, 50.0, 1e-12);
    const auto g = computePipeTakeoff(pipe, 100.0, &rule4, params, {});
    CHECK(g.warning.empty());
    CHECK_NEAR(g.extendedCost, 200.0, 1e-9);
}

TEST_CASE("DEC-11 BOM with Costs pricing modes and header label") {
    Project proj = makeSampleProject();
    // Point valve to multiplied supplier for clear pricing difference.
    for (auto& v : proj.catalog.valves) {
        if (v.base.id == "VLV-20-EL") {
            v.base.supplierCode = "SUPM";
            v.base.wholesaleCost = 100.0;
            v.base.retailPrice = 200.0;
        }
    }

    auto engine = createBomCostingEngine();

    // Wholesale + 10% margin => 110.0
    proj.designParameters.defaultPricingType = PricingType::Wholesale;
    proj.designParameters.wholesaleMarginPct = 10.0;
    auto resW = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(resW.ok());
    CHECK_EQ(resW.value->activePricingBasis, PricingType::Wholesale);
    CHECK_EQ(resW.value->pricingBasisLabel, std::string("Wholesale"));
    CHECK(sectionHasMetadata(resW.value->report.sections[0], "Pricing Basis", "Wholesale"));
    REQUIRE(findBomLine(*resW.value, "VLV-20-EL") != nullptr);
    CHECK_NEAR(findBomLine(*resW.value, "VLV-20-EL")->unitPrice, 110.0, 1e-9);

    // Retail - 15% discount => 170.0
    proj.designParameters.defaultPricingType = PricingType::Retail;
    proj.designParameters.retailDiscountPct = 15.0;
    auto resR = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(resR.ok());
    CHECK_EQ(resR.value->activePricingBasis, PricingType::Retail);
    CHECK_EQ(resR.value->pricingBasisLabel, std::string("Retail"));
    CHECK(sectionHasMetadata(resR.value->report.sections[0], "Pricing Basis", "Retail"));
    CHECK_NEAR(findBomLine(*resR.value, "VLV-20-EL")->unitPrice, 170.0, 1e-9);

    // Multiplier (FH-P3-04): sup.basePrice is Wholesale, so retailDiscountPct must NOT apply.
    // 100 * 1.2 * 0.9 = 108.0
    proj.designParameters.defaultPricingType = PricingType::Multiplier;
    auto resM = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(resM.ok());
    CHECK_EQ(resM.value->activePricingBasis, PricingType::Multiplier);
    CHECK_EQ(resM.value->pricingBasisLabel, std::string("Multiplier"));
    CHECK(sectionHasMetadata(resM.value->report.sections[0], "Pricing Basis", "Multiplier"));
    CHECK_NEAR(findBomLine(*resM.value, "VLV-20-EL")->unitPrice, 108.0, 1e-9);
}

TEST_CASE("BOM Assembly expansion for Y/A/X usage codes and cycle detection") {
    // Per FQHelp §3.7.3.1 (lines 8367-8380) and docs/SPEC.md:69:
    // - Usage "Y": enabled; EXPLODE into constituent parts in BOM reports.
    // - Usage "A": enabled; keep as a SINGLE assembly line item (do NOT explode).
    // - Usage "X": enabled; keep as a SINGLE line item in the main BOM AND (when
    //              expandUsageXAssemblies is true) append a trailing
    //              "Usage X Assembly Breakdown" section listing constituent parts.
    // - Usage "N" or blank: disabled (excluded / do not expand).
    Project proj = makeSampleProject();

    MiscellaneousCatalogItem part;
    part.base.id = "PART-LEAF";
    part.base.description = "Leaf Part";
    part.base.supplierCode = "REF1";
    part.base.usageCode = "Y";
    part.base.wholesaleCost = 5.0;
    proj.catalog.miscellaneous.push_back(part);

    auto addAsm = [&](const char* id, const char* usage) {
        MiscellaneousCatalogItem a;
        a.base.id = id;
        a.base.description = id;
        a.base.supplierCode = "REF1";
        a.base.usageCode = usage;
        a.base.wholesaleCost = 10.0;
        a.base.isAssembly = true;
        a.base.assemblyMembers.push_back(
            {CatalogGroup::Miscellaneous, "PART-LEAF", 2.0, std::nullopt, {}});
        proj.catalog.miscellaneous.push_back(std::move(a));
    };
    addAsm("ASM-Y", "Y");
    addAsm("ASM-A", "A");
    addAsm("ASM-X", "X");
    addAsm("ASM-N", "N");
    addAsm("ASM-BLANK", "");

    // Cyclic Usage "Y" assembly (must emit diagnostic without infinite loop).
    MiscellaneousCatalogItem cyc;
    cyc.base.id = "ASM-CYC";
    cyc.base.description = "Cyclic Asm";
    cyc.base.supplierCode = "REF1";
    cyc.base.usageCode = "Y";
    cyc.base.isAssembly = true;
    cyc.base.assemblyMembers.push_back(
        {CatalogGroup::Miscellaneous, "ASM-CYC", 1.0, std::nullopt, {}});
    proj.catalog.miscellaneous.push_back(std::move(cyc));

    HydraulicJunctionEntity j;
    j.position = {1.0, 1.0};
    j.selectedFittings = {{"ASM-Y", 1}, {"ASM-A", 1}, {"ASM-X", 2},
                          {"ASM-N", 1}, {"ASM-BLANK", 1}, {"ASM-CYC", 1}};
    proj.addEntity(std::move(j));

    auto engine = createBomCostingEngine();

    auto findSection = [](const GeneratedReport& rep,
                          const std::string& title) -> const ReportSection* {
        for (const auto& s : rep.sections) {
            if (s.title == title) {
                return &s;
            }
        }
        return nullptr;
    };

    // expandUsageXAssemblies = true:
    // - ASM-Y explodes into PART-LEAF (qty 2); ASM-Y absent from main BOM.
    // - ASM-A stays single line item (not exploded).
    // - ASM-X stays single line item (qty 2) in main BOM AND appends
    //   "Usage X Assembly Breakdown" listing PART-LEAF (qty 2*2 = 4).
    // - ASM-N and ASM-BLANK are disabled and excluded.
    CostingReportOptions optsExp;
    optsExp.expandUsageXAssemblies = true;
    auto resExp = engine->generateBomReport(BomReportKind::Bom, proj, optsExp);
    REQUIRE(resExp.ok());
    CHECK(findBomLine(*resExp.value, "ASM-Y") == nullptr);
    REQUIRE(findBomLine(*resExp.value, "ASM-A") != nullptr);
    CHECK_NEAR(findBomLine(*resExp.value, "ASM-A")->quantity, 1.0, 1e-9);
    REQUIRE(findBomLine(*resExp.value, "ASM-X") != nullptr);
    CHECK_NEAR(findBomLine(*resExp.value, "ASM-X")->quantity, 2.0, 1e-9);
    CHECK(findBomLine(*resExp.value, "ASM-N") == nullptr);
    CHECK(findBomLine(*resExp.value, "ASM-BLANK") == nullptr);
    REQUIRE(findBomLine(*resExp.value, "PART-LEAF") != nullptr);
    CHECK_NEAR(findBomLine(*resExp.value, "PART-LEAF")->quantity, 2.0, 1e-9);

    const ReportSection* brk =
        findSection(resExp.value->report, "Usage X Assembly Breakdown");
    REQUIRE(brk != nullptr);
    bool foundScaledLeafInBreakdown = false;
    for (const auto& row : brk->rows) {
        if (row.cells.size() >= 5 && row.cells[0] == "ASM-X" &&
            row.cells[2] == "PART-LEAF" && row.cells[4] == "4") {
            foundScaledLeafInBreakdown = true;
        }
    }
    CHECK(foundScaledLeafInBreakdown);
    // Cycle emitted warning diagnostic without crashing/infinite loop
    CHECK(!resExp.value->report.diagnostics.empty());

    // expandUsageXAssemblies = false:
    // - ASM-Y still explodes (2 leaves), ASM-A & ASM-X stay single lines,
    //   and NO "Usage X Assembly Breakdown" section is appended.
    CostingReportOptions optsNoExp;
    optsNoExp.expandUsageXAssemblies = false;
    auto resNoExp = engine->generateBomReport(BomReportKind::Bom, proj, optsNoExp);
    REQUIRE(resNoExp.ok());
    CHECK(findBomLine(*resNoExp.value, "ASM-Y") == nullptr);
    CHECK(findBomLine(*resNoExp.value, "ASM-A") != nullptr);
    CHECK(findBomLine(*resNoExp.value, "ASM-X") != nullptr);
    CHECK(findBomLine(*resNoExp.value, "ASM-N") == nullptr);
    CHECK(findBomLine(*resNoExp.value, "ASM-BLANK") == nullptr);
    REQUIRE(findBomLine(*resNoExp.value, "PART-LEAF") != nullptr);
    CHECK_NEAR(findBomLine(*resNoExp.value, "PART-LEAF")->quantity, 2.0, 1e-9);
    CHECK(findSection(resNoExp.value->report, "Usage X Assembly Breakdown") == nullptr);
}

TEST_CASE("BOM FH-P1-05 24-level acyclic diamond DAG memoization and depth cap") {
    Project proj = makeSampleProject();

    MiscellaneousCatalogItem leaf;
    leaf.base.id = "DAG-LEAF";
    leaf.base.description = "DAG Leaf";
    leaf.base.supplierCode = "REF1";
    leaf.base.usageCode = "Y";
    leaf.base.wholesaleCost = 1.0;
    proj.catalog.miscellaneous.push_back(leaf);

    // 24-level diamond DAG: each level references next level twice -> 2^24 leaves.
    constexpr int kLevels = 24;
    for (int i = 0; i < kLevels; ++i) {
        MiscellaneousCatalogItem node;
        node.base.id = "DAG-L" + std::to_string(i);
        node.base.description = node.base.id;
        node.base.supplierCode = "REF1";
        node.base.usageCode = "Y";
        node.base.isAssembly = true;
        const std::string childId =
            (i + 1 < kLevels) ? ("DAG-L" + std::to_string(i + 1)) : "DAG-LEAF";
        node.base.assemblyMembers.push_back(
            {CatalogGroup::Miscellaneous, childId, 1.0, std::nullopt, {}});
        node.base.assemblyMembers.push_back(
            {CatalogGroup::Miscellaneous, childId, 1.0, std::nullopt, {}});
        proj.catalog.miscellaneous.push_back(std::move(node));
    }

    HydraulicJunctionEntity j;
    j.position = {2.0, 2.0};
    j.selectedFittings = {{"DAG-L0", 1}};
    proj.addEntity(std::move(j));

    auto engine = createBomCostingEngine();
    const auto t0 = std::chrono::steady_clock::now();
    auto res = engine->generateBomReport(BomReportKind::Bom, proj);
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();

    REQUIRE(res.ok());
    CHECK(elapsedMs < 2000);
    const BomLineItem* leafLine = findBomLine(*res.value, "DAG-LEAF");
    REQUIRE(leafLine != nullptr);
    CHECK_NEAR(leafLine->quantity, 16777216.0, 1e-6);  // Exact 2^24

    // Depth cap (> 32) emits warning diagnostic without runaway recursion.
    Project deepProj = makeSampleProject();
    MiscellaneousCatalogItem dLeaf;
    dLeaf.base.id = "DEEP-LEAF";
    dLeaf.base.description = "Deep Leaf";
    dLeaf.base.supplierCode = "REF1";
    dLeaf.base.usageCode = "Y";
    deepProj.catalog.miscellaneous.push_back(dLeaf);
    for (int i = 0; i < 35; ++i) {
        MiscellaneousCatalogItem node;
        node.base.id = "DEEP-" + std::to_string(i);
        node.base.description = node.base.id;
        node.base.supplierCode = "REF1";
        node.base.usageCode = "Y";
        node.base.isAssembly = true;
        const std::string nextId =
            (i + 1 < 35) ? ("DEEP-" + std::to_string(i + 1)) : "DEEP-LEAF";
        node.base.assemblyMembers.push_back(
            {CatalogGroup::Miscellaneous, nextId, 1.0, std::nullopt, {}});
        deepProj.catalog.miscellaneous.push_back(std::move(node));
    }
    HydraulicJunctionEntity dj;
    dj.position = {3.0, 3.0};
    dj.selectedFittings = {{"DEEP-0", 1}};
    deepProj.addEntity(std::move(dj));
    auto deepRes = engine->generateBomReport(BomReportKind::Bom, deepProj);
    REQUIRE(deepRes.ok());
    bool sawDepthWarn = false;
    for (const auto& d : deepRes.value->report.diagnostics) {
        if (d.ruleId == "REQ-DOM-013" && d.message.find("depth") != std::string::npos) {
            sawDepthWarn = true;
        }
    }
    CHECK(sawDepthWarn);
}

TEST_CASE("BOM M13 Tape takeoff, US units conversion, and zone classification") {
    Project proj = makeSampleProject();
    // Attach a submain junction and a 30 m TapeEntity in Zone A.
    EntityId cvId = kInvalidEntityId;
    for (const auto& [id, ent] : proj.entities) {
        if (std::holds_alternative<ControlValveEntity>(ent)) {
            cvId = id;
            break;
        }
    }
    REQUIRE(cvId != kInvalidEntityId);

    HydraulicJunctionEntity jSub;
    jSub.position = {15.0, 0.0};
    const EntityId jSubId = proj.addEntity(jSub);

    PipeEntity pSub;
    pSub.startNodeId = cvId;
    pSub.endNodeId = jSubId;
    pSub.catalogPipeId = "PIPE-LDP-L-15";
    pSub.networkRole = PipeNetworkRole::Zone;
    proj.addEntity(pSub);

    TapeEntity tape;
    tape.startNodeId = jSubId;
    tape.catalogTapeId = "tape_eurodrip_16";
    tape.vertices = {{15.0, 0.0}, {15.0, 30.0}};
    proj.addEntity(tape);

    auto engine = createBomCostingEngine();
    auto resZone = engine->generateBomReport(BomReportKind::ZoneMainlineBom, proj);
    REQUIRE(resZone.ok());

    bool tapeInZoneA = false;
    bool tapeInMainline = false;
    for (const auto& sec : resZone.value->report.sections) {
        for (const auto& row : sec.rows) {
            if (row.cells.size() >= 2 && row.cells[1] == "tape_eurodrip_16") {
                if (sec.title == "Zone: Zone A") {
                    tapeInZoneA = true;
                } else if (sec.title == "Mainline") {
                    tapeInMainline = true;
                }
            }
        }
    }
    CHECK(tapeInZoneA);
    CHECK(!tapeInMainline);

    // US units conversion: 30 m tape -> ~98.43 ft
    proj.units = UnitSettings::fromPreset(UnitPreset::US);
    auto resUs = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(resUs.ok());
    const BomLineItem* tapeLine = findBomLine(*resUs.value, "tape_eurodrip_16");
    REQUIRE(tapeLine != nullptr);
    CHECK_EQ(tapeLine->unitLabel, std::string("m"));
    CHECK(tapeLine->extendedPrice > 0.0);
    bool foundFtRow = false;
    for (const auto& row : resUs.value->report.sections[0].rows) {
        if (row.cells.size() >= 7 && row.cells[1] == "tape_eurodrip_16" &&
            row.cells[6] == "ft") {
            const double qtyFt = std::stod(row.cells[5]);
            CHECK(qtyFt >= 98.0);
            foundFtRow = true;
        }
    }
    CHECK(foundFtRow);
}

TEST_CASE("BOM REQ-LIM-001 2000 unique catalog items cap returns LimitExceeded") {
    Project proj = makeSampleProject();
    HydraulicJunctionEntity j;
    j.position = {0.0, 0.0};
    for (int i = 0; i < 2001; ++i) {
        MiscellaneousCatalogItem m;
        m.base.id = "BIG-" + std::to_string(i);
        m.base.description = m.base.id;
        m.base.supplierCode = "REF1";
        m.base.usageCode = "Y";
        m.base.wholesaleCost = 1.0;
        proj.catalog.miscellaneous.push_back(m);
        j.selectedFittings.push_back({m.base.id, 1});
    }
    proj.addEntity(std::move(j));

    auto engine = createBomCostingEngine();
    auto res = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    CHECK(!res.ok());
    CHECK_EQ(res.error, ErrorCode::LimitExceeded);
    CHECK_EQ(res.message, std::string("Design too big to cost"));
}

TEST_CASE("BOM CostingReportOptions filtering and all 5 BomReportKind reports") {
    Project proj = makeSampleProject();
    auto engine = createBomCostingEngine();

    // Filter out pipes & fittings
    CostingReportOptions filt;
    filt.includePipes = false;
    filt.includeFittings = false;
    auto resFilt = engine->generateBomReport(BomReportKind::Bom, proj, filt);
    REQUIRE(resFilt.ok());
    CHECK(findBomLine(*resFilt.value, "PIPE-PVC-M-25") == nullptr);
    CHECK(findBomLine(*resFilt.value, "PIPE-LDP-L-15") == nullptr);
    CHECK(findBomLine(*resFilt.value, "ADP-PVC-20S-LDP15") == nullptr);
    CHECK(findBomLine(*resFilt.value, "VLV-20-EL") != nullptr);
    CHECK(findBomLine(*resFilt.value, "OUT-GARDEN-SPRAY") != nullptr);

    // Attach a fitting error report and confirm propagation across all 5 reports.
    FittingSelectionReport fitRep;
    fitRep.errors.push_back(
        {99, EntityType::HydraulicJunction, {1.0, 2.0}, "Sample unsolved fitting"});

    const BomReportKind kinds[] = {
        BomReportKind::Bom,
        BomReportKind::ZoneMainlineBom,
        BomReportKind::BomBySupplier,
        BomReportKind::JunctionBom,
        BomReportKind::BomWithCosts,
    };

    for (BomReportKind k : kinds) {
        auto res = engine->generateBomReport(k, proj, {}, &fitRep);
        REQUIRE(res.ok());
        CHECK_EQ(res.value->kind, k);
        CHECK_EQ(res.value->fittingErrors.size(), static_cast<std::size_t>(1));
        CHECK(!res.value->report.title.empty());
        CHECK(!res.value->report.sections.empty());
        CHECK_EQ(res.value->report.sections.back().title,
                 std::string("Fitting Selection Errors"));
    }

    // Verify ZoneMainlineBom has Mainline and Zone A sections
    auto resZone = engine->generateBomReport(BomReportKind::ZoneMainlineBom, proj);
    REQUIRE(resZone.ok());
    REQUIRE(resZone.value->report.sections.size() >= 2);
    CHECK_EQ(resZone.value->report.sections[0].title, std::string("Mainline"));
    CHECK_EQ(resZone.value->report.sections[1].title, std::string("Zone: Zone A"));

    // Verify BomBySupplier groups by supplier code
    auto resSup = engine->generateBomReport(BomReportKind::BomBySupplier, proj);
    REQUIRE(resSup.ok());
    REQUIRE(!resSup.value->report.sections.empty());
    CHECK_EQ(resSup.value->report.sections[0].title, std::string("Supplier: REF1"));

    // Verify JunctionBom includes UID and (X, Y) metadata and unrounded pipe length
    auto resJunc = engine->generateBomReport(BomReportKind::JunctionBom, proj);
    REQUIRE(resJunc.ok());
    REQUIRE(!resJunc.value->report.sections.empty());
    bool foundUnroundedPipe = false;
    for (const auto& sec : resJunc.value->report.sections) {
        for (const auto& row : sec.rows) {
            if (row.cells.size() >= 4 && row.cells[1] == "PIPE-LDP-L-15" &&
                row.cells[3] == "20.400") {
                foundUnroundedPipe = true;
            }
        }
    }
    CHECK(foundUnroundedPipe);
}

TEST_CASE("BOM 3D pipe length samples terrain elevation for non-junction nodes (FH-P2-16)") {
    Project proj = Project::createNew(UnitPreset::Metric);
    auto mgr = createCatalogManager();
    proj.catalog = mgr->createReferenceTestCatalog();

    // Planar slope rising from Z=0 at x=0 to Z=6 at x=8 => 2D=8, dZ=6, 3D=10.
    SpotHeightEntity s1; s1.position = {0.0, 0.0}; s1.heightM = 0.0; proj.addEntity(s1);
    SpotHeightEntity s2; s2.position = {0.0, 20.0}; s2.heightM = 0.0; proj.addEntity(s2);
    SpotHeightEntity s3; s3.position = {8.0, 0.0}; s3.heightM = 6.0; proj.addEntity(s3);
    SpotHeightEntity s4; s4.position = {8.0, 20.0}; s4.heightM = 6.0; proj.addEntity(s4);

    WaterSupplyEntity ws;
    ws.position = {0.0, 10.0};
    ws.name = "WS";
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {8.0, 10.0};
    cv.catalogValveId = "VLV-20-EL";
    cv.zoneName = "Z1";
    const EntityId cvId = proj.addEntity(cv);

    PipeEntity pipe;
    pipe.startNodeId = wsId;
    pipe.endNodeId = cvId;
    pipe.catalogPipeId = "PIPE-PVC-M-25";
    pipe.networkRole = PipeNetworkRole::Mainline;
    proj.addEntity(pipe);

    auto engine = createBomCostingEngine();
    auto juncRes = engine->generateBomReport(BomReportKind::JunctionBom, proj);
    REQUIRE(juncRes.ok());

    bool found10m = false;
    for (const auto& sec : juncRes.value->report.sections) {
        for (const auto& row : sec.rows) {
            if (row.cells.size() >= 4 && row.cells[1] == "PIPE-PVC-M-25" &&
                row.cells[3] == "10.000") {
                found10m = true;
            }
        }
    }
    CHECK(found10m);
}

TEST_CASE("BOM fitting selection error notes use 2-line format and respect includeFittingSelectionErrors") {
    Project proj = Project::createNew(UnitPreset::Metric);
    HydraulicJunctionEntity j;
    j.position = {3.5, 4.25};
    const EntityId jId = proj.addEntity(j);

    FittingSelectionReport fitReport;
    JunctionFittingError err;
    err.nodeId = jId;
    err.nodeType = EntityType::HydraulicJunction;
    err.position = {3.5, 4.25};
    err.reason = "No matching tee";
    fitReport.errors.push_back(err);

    auto engine = createBomCostingEngine();

    CostingReportOptions optsWith;
    optsWith.includeFittingSelectionErrors = true;
    auto resWith = engine->generateBomReport(BomReportKind::Bom, proj, optsWith, &fitReport);
    REQUIRE(resWith.ok());
    const ReportSection* errSec = nullptr;
    for (const auto& sec : resWith.value->report.sections) {
        if (sec.title == "Fitting Selection Errors") {
            errSec = &sec;
            break;
        }
    }
    REQUIRE(errSec != nullptr);
    REQUIRE(errSec->notes.size() >= 2);
    CHECK(errSec->notes[0].rfind("Problem selecting suitable fitting   X: ", 0) == 0);
    CHECK(errSec->notes[1].find("No matching tee") != std::string::npos);

    CostingReportOptions optsWithout;
    optsWithout.includeFittingSelectionErrors = false;
    auto resWithout = engine->generateBomReport(BomReportKind::Bom, proj, optsWithout, &fitReport);
    REQUIRE(resWithout.ok());
    bool foundSec = false;
    for (const auto& sec : resWithout.value->report.sections) {
        if (sec.title == "Fitting Selection Errors") {
            foundSec = true;
        }
    }
    CHECK(!foundSec);
}

TEST_CASE("BOM report appends standard project header metadata when populated") {
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.client.name = "Valley Golf";
    proj.metadata.designDetails.title = "Hole 9";
    proj.metadata.designDetails.designer = "A. Engineer";
    proj.metadata.designDetails.quoteNumber = "Q-42";
    proj.metadata.designDetails.notes = "Verify main depth";

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {5.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);
    const EntityId j2Id = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    proj.addEntity(pipe);

    auto engine = createBomCostingEngine();
    const auto res = engine->generateBomReport(BomReportKind::Bom, proj);
    REQUIRE(res.ok());
    REQUIRE(!res.value->report.sections.empty());
    const auto& meta = res.value->report.sections.front().metadata;
    auto hasMeta = [&](const std::string& k, const std::string& v) {
        for (const auto& kv : meta) {
            if (kv.first == k && kv.second == v) return true;
        }
        return false;
    };
    CHECK(hasMeta("Client", "Valley Golf"));
    CHECK(hasMeta("Site", "Hole 9"));
    CHECK(hasMeta("Designer", "A. Engineer"));
    CHECK(hasMeta("Quote Number", "Q-42"));
    CHECK(hasMeta("Notes / Comments", "Verify main depth"));
}

namespace {
// Restores the process-wide display format when a test ends.
struct DisplayFormatGuard {
    DisplayNumberFormat saved = displayNumberFormat();
    explicit DisplayFormatGuard(char decimal) { setDisplayNumberFormat(makeDisplayNumberFormat(decimal)); }
    ~DisplayFormatGuard() { setDisplayNumberFormat(saved); }
};
}  // namespace

TEST_CASE("P3: BOM report uses the display decimal separator, CSV uses ';', XML stays '.'") {
    Project proj = makeSampleProject();
    for (auto& v : proj.catalog.valves) {
        if (v.base.id == "VLV-20-EL") {
            v.base.supplierCode = "SUPM";
            v.base.wholesaleCost = 100.0;
        }
    }
    proj.designParameters.defaultPricingType = PricingType::Multiplier;  // 100 * 1.2 * 0.9 = 108.00
    auto engine = createBomCostingEngine();
    auto gen = createHydraulicReportGenerator();

    const auto resDot = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(resDot.ok());
    const std::string csvDot = gen->formatReport(resDot.value->report, ReportExportFormat::Csv);
    CHECK(csvDot.find("108.00") != std::string::npos);
    CHECK(csvDot.find(';') == std::string::npos);

    DisplayFormatGuard g(',');
    const auto res = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(res.ok());
    CHECK_NEAR(findBomLine(*res.value, "VLV-20-EL")->unitPrice, 108.0, 1e-9);
    const std::string csv = gen->formatReport(res.value->report, ReportExportFormat::Csv);
    CHECK(csv.find("108,00") != std::string::npos);
    CHECK(csv.find("108.00") == std::string::npos);
    CHECK(csv.find(';') != std::string::npos);
    const std::string txt = gen->formatReport(res.value->report, ReportExportFormat::Txt);
    CHECK(txt.find("108,00") != std::string::npos);
    const std::string xml = gen->formatReport(res.value->report, ReportExportFormat::Xml);
    CHECK(xml.find("108.00") != std::string::npos);
    CHECK(xml.find("108,00") == std::string::npos);
}

TEST_CASE("D-R2-2 tolerant roll count of the real length incl. allowance") {
    PipeCatalogItem pipe;
    pipe.base.id = "P-ROLL";
    pipe.base.wholesaleCost = 2.0;
    pipe.pipeType = "LDP";
    DesignParameters params;
    params.defaultPricingType = PricingType::Wholesale;
    PipeFittingMatchEntry rule;
    rule.pipeType = "LDP";
    rule.rollLengthM = 100.0;

    const auto a = computePipeTakeoff(pipe, 100.4, &rule, params, {});
    CHECK_EQ(a.wholeRolls, 2);
    CHECK_EQ(a.zoneWholeRolls, 2);
    CHECK(!a.rollLengthMissing);
    const auto b = computePipeTakeoff(pipe, 0.4, &rule, params, {});
    CHECK_EQ(b.wholeRolls, 1);
    CHECK_EQ(b.zoneWholeRolls, 1);  // displayed zone length rounds to 0, still 1 roll
    // Exactly on a boundary (with floating-point noise) stays at 1 roll.
    rule.extraAllowancePct = 10.0;
    const auto c = computePipeTakeoff(pipe, 90.90909090909091, &rule, params, {});  // *1.1 = 100
    CHECK_EQ(c.wholeRolls, 1);
    // Allowance pushes over: 95 * 1.1 = 104.5 -> 2 rolls.
    const auto d = computePipeTakeoff(pipe, 95.0, &rule, params, {});
    CHECK_EQ(d.zoneWholeRolls, 2);
}

TEST_CASE("D-R2-3 per-roll pipe without roll length: one roll, visible marker, warning") {
    Project proj = makeSampleProject();
    for (auto& p : proj.catalog.pipes) {
        p.priceBasis = PriceBasis::PerRoll;
        p.base.wholesaleCost = 40.0;
        p.base.retailPrice = 40.0;
    }
    for (auto& m : proj.catalog.pipeFittingMatches) {
        m.rollLengthM = 0.0;
    }
    auto engine = createBomCostingEngine();
    auto res = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(res.ok());
    const BomLineItem* line = findBomLine(*res.value, "PIPE-LDP-L-15");
    REQUIRE(line != nullptr);
    CHECK_EQ(line->rolls, 1);
    CHECK(line->rollLengthMissing);
    CHECK_NEAR(line->extendedPrice, line->unitPrice, 1e-9);
    CHECK(line->unitPrice > 0.0);

    bool markerRow = false;
    for (const auto& sec : res.value->report.sections) {
        for (const auto& row : sec.rows) {
            for (const auto& cell : row.cells) {
                if (cell.find("roll length missing") != std::string::npos) markerRow = true;
            }
        }
    }
    CHECK(markerRow);
    bool warned = false;
    for (const auto& d : res.value->report.diagnostics) {
        if (d.ruleId == "BOM-ROLL-LEN-MISSING") warned = true;
    }
    CHECK(warned);
}

TEST_CASE("XML export of a generated BOM under a decimal-comma display format uses '.' and keeps free text") {
    Project proj = makeSampleProject();
    proj.metadata.projectName = "Zone 1,5 LPE 1,5 bar";
    const DisplayNumberFormat saved = displayNumberFormat();
    setDisplayNumberFormat(makeDisplayNumberFormat(','));
    auto engine = createBomCostingEngine();
    auto res = engine->generateBomReport(BomReportKind::BomWithCosts, proj);
    REQUIRE(res.ok());
    auto reporter = createHydraulicReportGenerator();
    const std::string xml = reporter->formatReport(res.value->report, ReportExportFormat::Xml);
    const std::string csv = reporter->formatReport(res.value->report, ReportExportFormat::Csv);
    setDisplayNumberFormat(saved);

    CHECK(res.value->report.hasMachineForm);
    // Display form uses the comma; the XML cells do not.
    CHECK(csv.find(",") != std::string::npos);
    bool anyDecimalCell = false;
    std::size_t pos = 0;
    while ((pos = xml.find("<cell key=", pos)) != std::string::npos) {
        const auto gt = xml.find('>', pos);
        const auto lt = xml.find('<', gt);
        const std::string content = xml.substr(gt + 1, lt - gt - 1);
        if (!content.empty() && content.find_first_not_of("0123456789.,-") == std::string::npos) {
            CHECK(content.find(',') == std::string::npos);
            if (content.find('.') != std::string::npos) anyDecimalCell = true;
        }
        pos = lt;
    }
    CHECK(anyDecimalCell);
    CHECK(xml.find("project=\"Zone 1,5 LPE 1,5 bar\"") != std::string::npos);
}
