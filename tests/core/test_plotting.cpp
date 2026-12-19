// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

Project makePlotTestProject() {
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.projectName = "Meadow Park";
    proj.metadata.company.name = "AquaDesign Co";
    proj.metadata.company.address = "123 Water Way";
    proj.metadata.company.phone = "555-0100";
    proj.metadata.company.fax = "555-0101";
    proj.metadata.company.branch = "North Branch";

    proj.metadata.client.name = "City Parks";
    proj.metadata.client.address = "900 Civic Plaza";
    proj.metadata.client.phone = "555-0200";
    proj.metadata.client.fax = "555-0201";
    proj.metadata.client.contact = "Jane Doe";

    proj.metadata.designDetails.title = "Zone 1 Irrigation";
    proj.metadata.designDetails.description = "Turf spray upgrade";
    proj.metadata.designDetails.designer = "Alex Smith";
    proj.metadata.designDetails.designDateIso = "2026-12-19";
    proj.metadata.designDetails.quoteNumber = "Q-42";
    proj.metadata.designDetails.jobAddress = "456 Park Ave";
    proj.metadata.designDetails.notes = "Install in spring";

    // Catalog entries for legend tests.
    PipeCatalogItem p50;
    p50.base.id = "PIPE-50";
    p50.base.description = "Main PVC 50";
    p50.base.sortOrder = 200;
    p50.base.visual.plottingColor = {0, 0, 255, 255};
    p50.base.visual.plottingLineType = 1;
    p50.nominalDiameterMm = 50.0;
    proj.catalog.pipes.push_back(p50);

    PipeCatalogItem p25;
    p25.base.id = "PIPE-25";
    p25.base.description = "Alpha Poly 25";
    p25.base.sortOrder = 100;
    p25.base.visual.plottingColor = {255, 0, 0, 255};
    p25.base.visual.plottingLineType = 2;
    p25.nominalDiameterMm = 25.0;
    proj.catalog.pipes.push_back(p25);

    OutletCatalogItem outCat;
    outCat.base.id = "OUT-1";
    outCat.base.description = "Beta Rotor";
    outCat.base.sortOrder = 50;
    outCat.base.visual.plottingSymbol = "ROTOR";
    outCat.base.visual.plottingColor = {0, 128, 0, 255};
    proj.catalog.outlets.push_back(outCat);

    PipeEntity pe1;
    pe1.catalogPipeId = "PIPE-50";
    proj.addEntity(pe1);

    PipeEntity pe2;
    pe2.catalogPipeId = "PIPE-25";
    proj.addEntity(pe2);

    // Duplicate pipe to verify deduplication in legend.
    PipeEntity pe2Dup;
    pe2Dup.catalogPipeId = "PIPE-25";
    proj.addEntity(pe2Dup);

    OutletEntity oe;
    oe.catalogOutletId = "OUT-1";
    proj.addEntity(oe);

    return proj;
}

}  // namespace

TEST_CASE("paperDimensionsMm returns ISO and ANSI sizes oriented correctly") {
    const auto a4p = paperDimensionsMm(PaperSize::A4, PageOrientation::Portrait);
    CHECK_NEAR(a4p.widthMm, 210.0, 1e-6);
    CHECK_NEAR(a4p.heightMm, 297.0, 1e-6);

    const auto a3l = paperDimensionsMm(PaperSize::A3, PageOrientation::Landscape);
    CHECK_NEAR(a3l.widthMm, 420.0, 1e-6);
    CHECK_NEAR(a3l.heightMm, 297.0, 1e-6);

    const auto letter = paperDimensionsMm(PaperSize::Letter, PageOrientation::Portrait);
    CHECK_NEAR(letter.widthMm, 215.9, 1e-6);
    CHECK_NEAR(letter.heightMm, 279.4, 1e-6);

    const auto archD = paperDimensionsMm(PaperSize::ArchD, PageOrientation::Landscape);
    CHECK_NEAR(archD.widthMm, 914.4, 1e-6);
    CHECK_NEAR(archD.heightMm, 609.6, 1e-6);
}

TEST_CASE("calculateFitScaleDenominator computes binding axis scale and handles edge cases") {
    BoundingBox2D bounds;
    bounds.expand(Point2D{0.0, 0.0});
    bounds.expand(Point2D{30.0, 10.0});
    const PlotRectMm active{10.0, 10.0, 300.0, 200.0};
    // X: 30000mm / 300mm = 100, Y: 10000mm / 200mm = 50 -> max = 100
    CHECK_NEAR(calculateFitScaleDenominator(bounds, active), 100.0, 1e-6);

    BoundingBox2D empty;
    CHECK_NEAR(calculateFitScaleDenominator(empty, active), 100.0, 1e-6);
    CHECK_NEAR(calculateFitScaleDenominator(bounds, PlotRectMm{0, 0, 0, 0}), 100.0, 1e-6);
}

TEST_CASE("evaluateTitleBlockTemplate resolves company, client, project, and cost keywords") {
    const Project proj = makePlotTestProject();
    PlotContext ctx;
    ctx.projectFileName = "meadow.irrproj";
    ctx.printScaleDenominator = 200.0;
    ctx.currentDateIso = "2026-12-20";
    ctx.materialCost = 1234.5;
    ctx.laborCost = 500.0;
    ctx.installCost = 250.25;
    ctx.taxRatePct = 8.5;

    CHECK(evaluateTitleBlockTemplate("#CONA# - #TITL#", proj, ctx) ==
          "AquaDesign Co - Zone 1 Irrigation");
    CHECK(evaluateTitleBlockTemplate("#CLNA# (#CLCO#)", proj, ctx) ==
          "City Parks (Jane Doe)");
    CHECK(evaluateTitleBlockTemplate("#NUMB# @ #SCAL#", proj, ctx) ==
          "meadow.irrproj @ 1:200");
    CHECK(evaluateTitleBlockTemplate("#DATE# / #CDAT# / #DESG#", proj, ctx) ==
          "2026-12-19 / 2026-12-20 / Alex Smith");
    CHECK(evaluateTitleBlockTemplate("#QNUM# #JOAD# #BRNM#", proj, ctx) ==
          "Q-42 456 Park Ave North Branch");
    CHECK(evaluateTitleBlockTemplate("M=#MCOST# L=#LCOST# I=#ICOST# T=#TAXR#", proj, ctx) ==
          "M=1234.50 L=500.00 I=250.25 T=8.50");
    CHECK(evaluateTitleBlockTemplate("#UNKNOWN_TOKEN#", proj, ctx) == "#UNKNOWN_TOKEN#");
}

TEST_CASE("PlotTemplate JSON save/load round-trip and read-only guard") {
    auto engine = createPlotLayoutEngine();
    const PlotTemplate tpl = engine->createDefaultTemplate(PaperSize::A3, PageOrientation::Landscape);
    CHECK(tpl.keepFills);
    CHECK(!tpl.legends.empty());
    CHECK(!tpl.titleBlockFields.empty());
    CHECK(!tpl.maskingFillsMm.empty());

    const auto tempDir = std::filesystem::temp_directory_path() / "irrigation_app_plot_test";
    std::filesystem::create_directories(tempDir);
    const auto filePath = tempDir / "default_a3.irrtpl";
    std::error_code ec;
    std::filesystem::permissions(
        filePath,
        std::filesystem::perms::owner_write,
        std::filesystem::perm_options::add,
        ec);
    std::filesystem::remove(filePath, ec);

    const Status saveSt = engine->saveTemplateToFile(tpl, filePath);
    CHECK(saveSt.ok());

    const auto loaded = engine->loadTemplateFromFile(filePath);
    CHECK(loaded.ok());
    CHECK(*loaded.value == tpl);

    // Read-only guard
    std::filesystem::permissions(
        filePath,
        std::filesystem::perms::owner_write | std::filesystem::perms::group_write |
            std::filesystem::perms::others_write,
        std::filesystem::perm_options::remove,
        ec);
    const Status roSt = engine->saveTemplateToFile(tpl, filePath);
    CHECK(!roSt.ok());
    CHECK(roSt.error == ErrorCode::ReadOnlyFile);

    // Cleanup
    std::filesystem::permissions(
        filePath,
        std::filesystem::perms::owner_write,
        std::filesystem::perm_options::add,
        ec);
    std::filesystem::remove(filePath, ec);

    const auto missing = engine->loadTemplateFromFile(tempDir / "missing.irrtpl");
    CHECK(!missing.ok());
    CHECK(missing.error == ErrorCode::FileNotFound);
    std::filesystem::remove(tempDir, ec);
}

TEST_CASE("collectLegendEntries supports Pipe, Symbol, Combined and all 3 LegendOrders") {
    const Project proj = makePlotTestProject();
    auto engine = createPlotLayoutEngine();

    LegendSpec spec;
    spec.kind = LegendKind::Pipe;
    spec.order = LegendOrder::DiameterAscending;
    const auto pipesAsc = engine->collectLegendEntries(proj, spec);
    CHECK(pipesAsc.size() == 2);
    CHECK(pipesAsc[0].diameterMm == 25.0);
    CHECK(pipesAsc[1].diameterMm == 50.0);

    spec.kind = LegendKind::Symbol;
    const auto symbols = engine->collectLegendEntries(proj, spec);
    CHECK(symbols.size() == 1);
    CHECK(!symbols[0].isPipe);
    CHECK(symbols[0].symbolName == "ROTOR");

    spec.kind = LegendKind::Combined;
    spec.order = LegendOrder::CatalogSortOrder;
    const auto combinedCat = engine->collectLegendEntries(proj, spec);
    CHECK(combinedCat.size() == 3);
    CHECK(combinedCat[0].label == "Beta Rotor");   // sortOrder 50
    CHECK(combinedCat[1].label == "Alpha Poly 25"); // sortOrder 100
    CHECK(combinedCat[2].label == "Main PVC 50");   // sortOrder 200

    spec.order = LegendOrder::Alphabetical;
    const auto combinedAlpha = engine->collectLegendEntries(proj, spec);
    CHECK(combinedAlpha.size() == 3);
    CHECK(combinedAlpha[0].label == "Alpha Poly 25");
    CHECK(combinedAlpha[1].label == "Beta Rotor");
    CHECK(combinedAlpha[2].label == "Main PVC 50");
}

TEST_CASE("placePlotLayout applies masking fills at zOrder -10 and resolves fields") {
    Project proj = makePlotTestProject();
    auto engine = createPlotLayoutEngine();
    const PlotTemplate tpl = engine->createDefaultTemplate(PaperSize::A3, PageOrientation::Landscape);
    PlotContext ctx;
    ctx.projectFileName = "plan.irrproj";
    ctx.printScaleDenominator = 100.0;
    ctx.currentDateIso = "2026-12-19";

    // Verify #LHRS# and #MILE# substitute real DesignDetails fields (not hardcoded "0").
    proj.metadata.designDetails.laborHours = 12.5;
    proj.metadata.designDetails.mileage = 42.75;
    CHECK(evaluateTitleBlockTemplate("Labor=#LHRS#;Miles=#MILE#", proj, ctx) ==
          "Labor=12.5;Miles=42.75");

    const auto res = engine->placePlotLayout(proj, tpl, ctx, Point2D{5.0, 10.0}, true);
    CHECK(res.ok());
    CHECK_NEAR(res.value->worldWidthM, 42.0, 1e-6);
    CHECK_NEAR(res.value->worldHeightM, 29.7, 1e-6);
    CHECK(res.value->pipeLegendEntries.size() == 2);
    CHECK(res.value->symbolLegendEntries.size() == 1);
    CHECK(!res.value->createdEntityIds.empty());

    bool foundMaskFill = false;
    bool foundResolvedTitle = false;
    for (EntityId id : res.value->createdEntityIds) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(id));
        CHECK(geo != nullptr);
        CHECK(geo->base.layer == builtInLayerName(BuiltInLayerId::PlotTemplate));
        if (geo->kind == GeometricPrimitiveKind::Fill) {
            foundMaskFill = true;
            CHECK(geo->filled);
            CHECK(geo->zOrder == -10);
        }
        if (geo->kind == GeometricPrimitiveKind::Text &&
            geo->text == "Zone 1 Irrigation") {
            foundResolvedTitle = true;
        }
    }
    CHECK(foundMaskFill);
    CHECK(foundResolvedTitle);
}

TEST_CASE("evaluateTitleBlockTemplate resolves schedule, representative, and signature fields strictly without aliasing (FH-P1-16, FH-P2-06)") {
    Project proj = makePlotTestProject();
    PlotContext ctx;
    ctx.currentDateIso = "2026-12-20";

    // When the 7 dedicated DesignDetails fields are empty, keywords must resolve to ""
    // rather than silently aliasing currentDateIso, designDateIso, company.branch, or designer.
    CHECK(evaluateTitleBlockTemplate("#SDATE#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#EDATE#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#ADATE#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#REPCO#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#REPNM#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#SIGNT#", proj, ctx).empty());
    CHECK(evaluateTitleBlockTemplate("#SIGTL#", proj, ctx).empty());

    // When populated, each resolves strictly from its dedicated field.
    proj.metadata.designDetails.startDateIso = "2027-01-10";
    proj.metadata.designDetails.endDateIso = "2027-02-20";
    proj.metadata.designDetails.approvalDateIso = "2027-01-05";
    proj.metadata.designDetails.representativeCompany = "West Rep LLC";
    proj.metadata.designDetails.representativeName = "Pat Jordan";
    proj.metadata.designDetails.signatureName = "Morgan Lee";
    proj.metadata.designDetails.signatureTitle = "Senior Designer";

    CHECK(evaluateTitleBlockTemplate("#SDATE#", proj, ctx) == "2027-01-10");
    CHECK(evaluateTitleBlockTemplate("#EDATE#", proj, ctx) == "2027-02-20");
    CHECK(evaluateTitleBlockTemplate("#ADATE#", proj, ctx) == "2027-01-05");
    CHECK(evaluateTitleBlockTemplate("#REPCO#", proj, ctx) == "West Rep LLC");
    CHECK(evaluateTitleBlockTemplate("#REPNM#", proj, ctx) == "Pat Jordan");
    CHECK(evaluateTitleBlockTemplate("#SIGNT#", proj, ctx) == "Morgan Lee");
    CHECK(evaluateTitleBlockTemplate("#SIGTL#", proj, ctx) == "Senior Designer");
}

TEST_CASE("evaluateTitleBlockTemplate distinguishes #SCLE# (denominator) from #SCAL# (full scale) and resolves aliases") {
    Project proj = Project::createNew(UnitPreset::Metric);
    proj.metadata.designDetails.representativeName = "R. Rep";
    proj.metadata.designDetails.signatureName = "S. Sign";
    proj.metadata.designDetails.laborHours = 12.5;
    PlotContext ctx;
    ctx.printScaleDenominator = 200.0;
    ctx.projectFileName = "meadow.irrproj";
    CHECK(evaluateTitleBlockTemplate("#SCLE# | #SCAL#", proj, ctx) == "200 | 1:200");
    CHECK(evaluateTitleBlockTemplate("#REPN# #SIGN# #LABR# #FILE#", proj, ctx) ==
          "R. Rep S. Sign 12.5 meadow.irrproj");
}

TEST_CASE("placePlotLayout wipes pre-existing PLOT_TEMPLATE entities while keeping DRAWING entities") {
    Project proj = makePlotTestProject();
    GeometricPrimitiveEntity stalePlot;
    stalePlot.base.layer = builtInLayerName(BuiltInLayerId::PlotTemplate);
    stalePlot.kind = GeometricPrimitiveKind::SingleLine;
    stalePlot.points = {{0.0, 0.0}, {1.0, 1.0}};
    const EntityId stalePlotId = proj.addEntity(stalePlot);

    GeometricPrimitiveEntity drawingLine;
    drawingLine.base.layer = builtInLayerName(BuiltInLayerId::Drawing);
    drawingLine.kind = GeometricPrimitiveKind::SingleLine;
    drawingLine.points = {{2.0, 2.0}, {5.0, 2.0}};
    const EntityId drawingId = proj.addEntity(drawingLine);

    auto engine = createPlotLayoutEngine();
    const PlotTemplate tpl = engine->createDefaultTemplate(PaperSize::A3, PageOrientation::Landscape);
    PlotContext ctx;
    ctx.printScaleDenominator = 100.0;

    const auto res = engine->placePlotLayout(proj, tpl, ctx, Point2D{0.0, 0.0}, true);
    CHECK(res.ok());
    CHECK(proj.findEntity(stalePlotId) == nullptr);
    CHECK(proj.findEntity(drawingId) != nullptr);
    CHECK(!res.value->createdEntityIds.empty());
}

TEST_CASE("placePlotLayout applies 1+spacingPct/100 row pitch and spills legends by orderIndex (§10 #4)") {
    Project proj = makePlotTestProject();
    auto engine = createPlotLayoutEngine();

    PlotTemplate tpl;
    tpl.name = "Spill Test";
    tpl.paperSize = PaperSize::A3;
    tpl.orientation = PageOrientation::Landscape;
    tpl.activeAreaMm = {10.0, 10.0, 300.0, 270.0};

    // Short legend box #1 fits title + 1 row at 50% spacing (step = 3.5 * 1.5 = 5.25 mm),
    // spilling the second pipe entry into box #2 (orderIndex = 2).
    LegendSpec lg1;
    lg1.kind = LegendKind::Pipe;
    lg1.order = LegendOrder::DiameterAscending;
    lg1.betweenLineSpacingPct = 50.0;
    lg1.boundsMm = {320.0, 200.0, 80.0, 12.0};
    lg1.title = "Pipes A";
    lg1.orderIndex = 1;

    LegendSpec lg2;
    lg2.kind = LegendKind::Pipe;
    lg2.order = LegendOrder::DiameterAscending;
    lg2.betweenLineSpacingPct = 50.0;
    lg2.boundsMm = {320.0, 100.0, 80.0, 50.0};
    lg2.title = "Pipes B";
    lg2.orderIndex = 2;

    tpl.legends = {lg2, lg1};  // intentionally out of order to verify sorting by orderIndex

    PlotContext ctx;
    ctx.printScaleDenominator = 100.0;
    const auto res = engine->placePlotLayout(proj, tpl, ctx, Point2D{0.0, 0.0}, true);
    REQUIRE(res.ok());

    double yTitleA = 0.0;
    double yEntryInA = 0.0;
    bool foundEntryInB = false;
    for (EntityId id : res.value->createdEntityIds) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(id));
        if (!geo || geo->styleName != "PLOT_LEGEND" || geo->points.empty()) continue;
        const double yMm = geo->points.front().y * 10.0;  // 1:100 -> 1 m = 10 mm
        if (geo->text == "Pipes A") yTitleA = yMm;
        else if (yMm >= 195.0 && yMm <= 215.0) yEntryInA = yMm;
        else if (geo->text != "Pipes B" && yMm >= 100.0 && yMm <= 155.0) foundEntryInB = true;
    }
    // Verify row pitch: 3.5 * (1 + 50/100) = 5.25 mm (no overlap!).
    CHECK_NEAR(yTitleA - yEntryInA, 5.25, 1e-4);
    CHECK(foundEntryInB);
}
namespace {

// Y positions (mm at 1:100) of PLOT_LEGEND texts inside [yLo, yHi], top-down.
std::vector<double> legendYs(const Project& proj, const PlotLayoutInstance& inst, double yLo,
                             double yHi, double xLo, double xHi) {
    std::vector<double> ys;
    for (EntityId id : inst.createdEntityIds) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(id));
        if (!geo || geo->styleName != "PLOT_LEGEND" || geo->points.empty()) continue;
        const double x = geo->points.front().x * 10.0;
        const double y = geo->points.front().y * 10.0;
        if (x >= xLo && x <= xHi && y >= yLo && y <= yHi) ys.push_back(y);
    }
    std::sort(ys.begin(), ys.end(), std::greater<double>());
    return ys;
}

PlotTemplate makeLegendTemplate() {
    PlotTemplate tpl;
    tpl.name = "WP6 Legend";
    tpl.paperSize = PaperSize::A3;
    tpl.orientation = PageOrientation::Landscape;
    tpl.activeAreaMm = {10.0, 10.0, 300.0, 270.0};
    return tpl;
}

}  // namespace

TEST_CASE("WP6 legend rows are spaced by the drawn 3.0 mm row height (not the 3.5 mm title)") {
    Project proj = makePlotTestProject();
    auto engine = createPlotLayoutEngine();
    PlotTemplate tpl = makeLegendTemplate();
    LegendSpec lg;
    lg.kind = LegendKind::Pipe;
    lg.order = LegendOrder::DiameterAscending;
    lg.betweenLineSpacingPct = 100.0;
    lg.boundsMm = {320.0, 100.0, 80.0, 100.0};
    lg.title = "Pipes";
    tpl.legends = {lg};
    PlotContext ctx;
    ctx.printScaleDenominator = 100.0;
    const auto res = engine->placePlotLayout(proj, tpl, ctx, Point2D{0.0, 0.0}, true);
    REQUIRE(res.ok());
    const auto ys = legendYs(proj, *res.value, 90.0, 210.0, 315.0, 405.0);
    REQUIRE(ys.size() >= 3);  // title + >= 2 pipe rows
    CHECK_NEAR(ys[0] - ys[1], 3.5 * 2.0, 1e-4);  // title step
    CHECK_NEAR(ys[1] - ys[2], 3.0 * 2.0, 1e-4);  // row pitch = 3.0 mm * (1 + 100/100)
}

TEST_CASE("WP6 legacy legends (all orderIndex defaulted) each list every entry; zero-height box does not swallow rows") {
    Project proj = makePlotTestProject();
    auto engine = createPlotLayoutEngine();
    PlotContext ctx;
    ctx.printScaleDenominator = 100.0;

    // Legacy: two same-kind boxes, orderIndex left at 1 -> both show all entries.
    PlotTemplate tpl = makeLegendTemplate();
    LegendSpec a;
    a.kind = LegendKind::Pipe;
    a.order = LegendOrder::DiameterAscending;
    a.boundsMm = {320.0, 200.0, 80.0, 12.0};
    a.title = "A";
    LegendSpec b = a;
    b.boundsMm = {420.0, 200.0, 80.0, 12.0};
    b.title = "B";
    tpl.legends = {a, b};
    const auto res = engine->placePlotLayout(proj, tpl, ctx, Point2D{0.0, 0.0}, true);
    REQUIRE(res.ok());
    const auto left = legendYs(proj, *res.value, 0.0, 400.0, 315.0, 415.0);
    const auto right = legendYs(proj, *res.value, 0.0, 400.0, 415.0, 515.0);
    CHECK(left.size() >= 3);
    CHECK_EQ(left.size(), right.size());

    // Explicit orderIndex: a zero-height first box keeps only its title; rows spill on.
    Project proj2 = makePlotTestProject();
    LegendSpec z = a;
    z.boundsMm = {320.0, 200.0, 80.0, 0.0};
    z.orderIndex = 1;
    LegendSpec n = b;
    n.boundsMm = {420.0, 100.0, 80.0, 100.0};
    n.orderIndex = 2;
    PlotTemplate tpl2 = makeLegendTemplate();
    tpl2.legends = {z, n};
    const auto res2 = engine->placePlotLayout(proj2, tpl2, ctx, Point2D{0.0, 0.0}, true);
    REQUIRE(res2.ok());
    CHECK_EQ(legendYs(proj2, *res2.value, 0.0, 400.0, 315.0, 415.0).size(), std::size_t{1});
    CHECK(legendYs(proj2, *res2.value, 0.0, 400.0, 415.0, 515.0).size() >= 3);
}

TEST_CASE("evaluateTitleBlockTemplate uses the display decimal separator") {
    struct FormatGuard {
        DisplayNumberFormat saved = displayNumberFormat();
        FormatGuard() { setDisplayNumberFormat(makeDisplayNumberFormat(',')); }
        ~FormatGuard() { setDisplayNumberFormat(saved); }
    } guard;

    const Project proj = makePlotTestProject();
    PlotContext ctx;
    ctx.projectFileName = "meadow.irrproj";
    ctx.printScaleDenominator = 200.5;
    ctx.materialCost = 1234.5;
    ctx.laborCost = 500.0;
    ctx.installCost = 250.25;
    ctx.taxRatePct = 8.5;

    CHECK(evaluateTitleBlockTemplate("M=#MCOST# L=#LCOST# I=#ICOST# T=#TAXR#", proj, ctx) ==
          "M=1234,50 L=500,00 I=250,25 T=8,50");
    CHECK(evaluateTitleBlockTemplate("#SCAL#", proj, ctx) == "1:200,5");
}
