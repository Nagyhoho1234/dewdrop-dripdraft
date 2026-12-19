#include "test_harness.hpp"

#include <cmath>
#include <filesystem>
#include <string>

#include "fixture_builders.hpp"
#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/validation.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

TEST_CASE("AC-M11-ARITH: Documented arithmetic label expressions with units, rounding, and safe fallback") {
    Project proj = makeEmptyProject(UnitPreset::Metric);

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    j1.elevationM = 10.0;
    j1.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity j2;
    j2.position = {12.5, 0.0};
    j2.elevationM = 12.25;
    j2.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity p;
    p.startNodeId = j1Id;
    p.endNodeId = j2Id;
    p.catalogPipeId = "P25";
    p.hydraulicResult = PipeHydraulicResult{};
    p.hydraulicResult->length2dM = 12.5;
    p.hydraulicResult->length3dM = 12.7;
    p.hydraulicResult->startPressureM = 30.0;
    p.hydraulicResult->endPressureM = 28.0;
    const EntityId pipeId = proj.addEntity(p);

    // Addition, subtraction, and rounding modifier.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+1.5#", proj, pipeId), "14");
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-0.5#", proj, pipeId), "12");
    CHECK_EQ(evaluateEntityLabelTemplate("#ELEV+0.5;0.1#", proj, j2Id), "12.8");
    CHECK_EQ(evaluateEntityLabelTemplate("#HY_PRESS-2;0.5#", proj, pipeId), "27.0");

    // Deterministic across repeated evaluations.
    const std::string first = evaluateEntityLabelTemplate("L=#LENGTH+2.3;0.5#", proj, pipeId);
    const std::string second = evaluateEntityLabelTemplate("L=#LENGTH+2.3;0.5#", proj, pipeId);
    CHECK_EQ(first, second);

    // Display-unit offset (US feet): 12.5 m = ~41.010 ft; +1.0 ft = ~42.010 ft.
    proj.units = UnitSettings::fromPreset(UnitPreset::US);
    const std::string usVal = evaluateEntityLabelTemplate("#LENGTH+1#", proj, pipeId);
    const double usNum = std::stod(usVal);
    CHECK_NEAR(usNum, convertLength(12.5, LengthUnit::Meter, LengthUnit::Foot) + 1.0, 0.05);

    // Missing/unknown keyword, non-numeric keyword, and malformed offset preserved verbatim;
    // multiplicative operator '*' is now supported per METHODS_AND_ALGORITHMS.md §11 #2.
    CHECK_EQ(evaluateEntityLabelTemplate("#UNKNOWN+1#", proj, pipeId), "#UNKNOWN+1#");
    CHECK_EQ(evaluateEntityLabelTemplate("#NAME+1#", proj, pipeId), "#NAME+1#");
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+abc#", proj, pipeId), "#LENGTH+abc#");
    CHECK_NEAR(std::stod(evaluateEntityLabelTemplate("#LENGTH*2#", proj, pipeId)),
               convertLength(12.5, LengthUnit::Meter, LengthUnit::Foot) * 2.0,
               0.05);
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH/0#", proj, pipeId), "#LENGTH/0#");
}

TEST_CASE("AC-M12-NZASM: Nozzle assemblies validate, reject cycles, expand BOM, price, solve hydraulics, round-trip, and label") {
    auto validator = createProjectValidator();
    auto bomEngine = createBomCostingEngine();
    auto hydEngine = createHydraulicDesignEngine();
    auto repo = createProjectRepository();

    auto at02 = makeAt02FourCornerTurfProject();
    Project& proj = at02.project;

    // Add a hardware component included in the nozzle assembly.
    MiscellaneousCatalogItem filterScreen;
    filterScreen.base.id = "NZ_FILTER_01";
    filterScreen.base.description = "Nozzle Mesh Filter";
    filterScreen.base.supplierCode = "SUP1";
    filterScreen.base.usageCode = "Y";
    filterScreen.base.wholesaleCost = 0.40;
    filterScreen.base.retailPrice = 0.80;
    proj.catalog.miscellaneous.push_back(filterScreen);

    // Add a valid nozzle assembly using stable catalog IDs.
    REQUIRE(!proj.catalog.nozzles.empty());
    NozzleCatalogItem baseNz = proj.catalog.nozzles.front();
    const CatalogItemId baseNzId = baseNz.base.id;

    NozzleCatalogItem asmNz = baseNz;
    asmNz.base.id = "NZ_ASM_FILTERED";
    asmNz.base.description = "Filtered Spray Nozzle Assembly";
    asmNz.base.usageCode = "Y";  // FQHelp §3.7.3.1 (lines 8367-8380) & SPEC.md:69: "Y" explodes
    asmNz.base.wholesaleCost = 2.00;
    asmNz.base.retailPrice = 4.00;
    asmNz.base.isAssembly = true;
    asmNz.base.assemblyMembers = {
        {CatalogGroup::Nozzles, baseNzId, 1.0, std::nullopt, {}},
        {CatalogGroup::Miscellaneous, "NZ_FILTER_01", 1.0, std::nullopt, {}},
    };
    proj.catalog.nozzles.push_back(asmNz);

    // Valid nozzle assembly passes catalog validation.
    CHECK(validator->validateCatalog(proj.catalog).isValid());

    // Self-cycle and mutual-cycle nozzle assemblies are rejected.
    {
        CatalogSnapshot selfCycle = proj.catalog;
        selfCycle.nozzles.back().base.assemblyMembers.push_back(
            {CatalogGroup::Nozzles, "NZ_ASM_FILTERED", 1.0, std::nullopt, {}});
        CHECK(validator->validateCatalog(selfCycle).hasErrors());

        CatalogSnapshot mutualCycle = proj.catalog;
        NozzleCatalogItem asmB = asmNz;
        asmB.base.id = "NZ_ASM_B";
        asmB.base.assemblyMembers = {
            {CatalogGroup::Nozzles, "NZ_ASM_FILTERED", 1.0, std::nullopt, {}}};
        mutualCycle.nozzles.back().base.assemblyMembers = {
            {CatalogGroup::Nozzles, "NZ_ASM_B", 1.0, std::nullopt, {}}};
        mutualCycle.nozzles.push_back(asmB);
        CHECK(validator->validateCatalog(mutualCycle).hasErrors());
    }

    // Empty and non-positive quantity nozzle assemblies are rejected.
    {
        CatalogSnapshot emptyAsm = proj.catalog;
        emptyAsm.nozzles.back().base.assemblyMembers.clear();
        CHECK(validator->validateCatalog(emptyAsm).hasErrors());

        CatalogSnapshot badQty = proj.catalog;
        badQty.nozzles.back().base.assemblyMembers.front().quantity = 0.0;
        CHECK(validator->validateCatalog(badQty).hasErrors());
    }

    // Link one outlet in AT-02 to the nozzle assembly and run hydraulics, BOM, labeling, and save/load.
    EntityId linkedOutletId = at02.outletBL;
    auto entIt = proj.entities.find(linkedOutletId);
    REQUIRE(entIt != proj.entities.end());
    auto* outEnt = std::get_if<OutletEntity>(&entIt->second);
    REQUIRE(outEnt != nullptr);
    outEnt->linkedNozzleId = "NZ_ASM_FILTERED";

    // Hydraulic design runs cleanly with nozzle assembly.
    const auto designRes = hydEngine->runDesign(proj);
    REQUIRE(designRes.ok());
    CHECK(designRes.value->executed);

    // Per FQHelp §3.7.3.1 (lines 8367-8380) and docs/SPEC.md:69:
    // - Usage "Y" explodes into member items (filter screen appears; assembly absent).
    CostingReportOptions opts;
    auto bomY = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    REQUIRE(bomY.ok());
    bool sawFilterY = false;
    bool sawAsmLineY = false;
    for (const auto& item : bomY.value->items) {
        if (item.itemId == "NZ_FILTER_01") sawFilterY = true;
        if (item.itemId == "NZ_ASM_FILTERED") sawAsmLineY = true;
    }
    CHECK(sawFilterY);
    CHECK(!sawAsmLineY);

    // - Usage "A" keeps nozzle assembly as single line item (do NOT explode).
    proj.catalog.nozzles.back().base.usageCode = "A";
    auto bomA = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    REQUIRE(bomA.ok());
    bool sawFilterA = false;
    bool sawAsmLineA = false;
    for (const auto& item : bomA.value->items) {
        if (item.itemId == "NZ_FILTER_01") sawFilterA = true;
        if (item.itemId == "NZ_ASM_FILTERED") sawAsmLineA = true;
    }
    CHECK(!sawFilterA);
    CHECK(sawAsmLineA);

    // - Usage "X" keeps single line item in main BOM AND appends trailing
    //   "Usage X Assembly Breakdown" section when expandUsageXAssemblies == true.
    proj.catalog.nozzles.back().base.usageCode = "X";
    opts.expandUsageXAssemblies = true;
    auto bomX = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    REQUIRE(bomX.ok());
    bool sawAsmLineX = false;
    for (const auto& item : bomX.value->items) {
        if (item.itemId == "NZ_ASM_FILTERED") sawAsmLineX = true;
    }
    CHECK(sawAsmLineX);
    bool sawFilterXBreakdown = false;
    for (const auto& sec : bomX.value->report.sections) {
        if (sec.title == "Usage X Assembly Breakdown") {
            for (const auto& row : sec.rows) {
                if (row.cells.size() >= 3 && row.cells[2] == "NZ_FILTER_01") {
                    sawFilterXBreakdown = true;
                }
            }
        }
    }
    CHECK(sawFilterXBreakdown);

    opts.expandUsageXAssemblies = false;
    auto bomXNoExp = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    REQUIRE(bomXNoExp.ok());
    bool sawBreakdownWhenDisabled = false;
    for (const auto& sec : bomXNoExp.value->report.sections) {
        if (sec.title == "Usage X Assembly Breakdown") {
            sawBreakdownWhenDisabled = true;
        }
    }
    CHECK(!sawBreakdownWhenDisabled);
    opts.expandUsageXAssemblies = true;

    // Wholesale vs Retail pricing differs cleanly.
    proj.designParameters.defaultPricingType = PricingType::Wholesale;
    auto bomWholesale = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    proj.designParameters.defaultPricingType = PricingType::Retail;
    auto bomRetail = bomEngine->generateBomReport(BomReportKind::Bom, proj, opts);
    REQUIRE(bomWholesale.ok());
    REQUIRE(bomRetail.ok());
    CHECK(bomRetail.value->grandTotalCost >= bomWholesale.value->grandTotalCost);

    // Label formatting for the outlet works.
    const std::string lbl = evaluateEntityLabelTemplate("#UID#:#HY_PRESS#", proj, linkedOutletId, &(*designRes.value));
    CHECK(!lbl.empty());

    // Deterministic .irrproj save/load round-trip preserves nozzle assembly metadata.
    const auto tmpFile = std::filesystem::temp_directory_path() / "irr_m12_nzasm_rt.irrproj";
    REQUIRE(repo->saveToFile(proj, tmpFile).ok());
    const auto loaded = repo->loadFromFile(tmpFile);
    std::error_code ec;
    std::filesystem::remove(tmpFile, ec);
    REQUIRE(loaded.ok());
    bool foundNzAsm = false;
    for (const auto& nz : loaded.value->catalog.nozzles) {
        if (nz.base.id == "NZ_ASM_FILTERED" && nz.base.isAssembly &&
            nz.base.assemblyMembers.size() == 2) {
            foundNzAsm = true;
        }
    }
    CHECK(foundNzAsm);
}
