#include "test_harness.hpp"

#include <clocale>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "irrigation/contracts/bom_costing.hpp"
#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/cad_import_export.hpp"
#include "irrigation/contracts/catalog_store.hpp"
#include "irrigation/contracts/fitting_selection.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/validation.hpp"

using namespace irrigation::core;

namespace {

Project makeTapeZoneProject(int numLaterals, bool regulated, double supplyHeadM) {
    Project proj = Project::createNew(UnitPreset::Metric, DesignSize::Medium);
    auto mgr = createCatalogManager();
    proj.catalog = mgr->createReferenceTestCatalog();

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "Supply 1";
    ws.headM = supplyHeadM;
    ws.staticHeadM = supplyHeadM;
    ws.maxFlowLs = 10.0;
    const EntityId wsId = proj.addEntity(ws);

    ControlValveEntity cv;
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "VLV-25-EL";
    cv.zoneName = "Tape Zone 1";
    cv.downstreamPipeType = ZonePipeType::L;
    cv.runTime = {1, 0};
    const EntityId cvId = proj.addEntity(cv);

    PipeEntity mainPipe;
    mainPipe.startNodeId = wsId;
    mainPipe.endNodeId = cvId;
    mainPipe.computerSized = true;
    mainPipe.networkRole = PipeNetworkRole::Mainline;
    proj.addEntity(mainPipe);

    EntityId prevNode = cvId;
    for (int i = 0; i < numLaterals; ++i) {
        const double x = 8.0 + static_cast<double>(i) * 2.0;
        HydraulicJunctionEntity j;
        j.position = {x, 0.0};
        j.permanent = true;
        const EntityId jId = proj.addEntity(j);

        PipeEntity sub;
        sub.startNodeId = prevNode;
        sub.endNodeId = jId;
        sub.computerSized = true;
        sub.networkRole = PipeNetworkRole::Zone;
        proj.addEntity(sub);
        prevNode = jId;

        TapeEntity tape;
        tape.startNodeId = jId;
        tape.catalogTapeId = "tape_eurodrip_16";
        tape.inletPressureM = 10.0;
        tape.regulated = regulated;
        tape.submainMinPressureM = regulated ? 3.0 : 0.0;
        tape.vertices = {{x, 0.0}, {x, 20.0}, {x + 1.0, 30.0}};
        proj.addEntity(tape);
    }
    return proj;
}

}  // namespace

TEST_CASE("AC-M13-01..06: Eurodrip tape catalog, multi-lateral zone, regulation, BOM, labels, reports, and round-trip") {
    // AC-M13-01: SQLite .irrcat round-trip for CatalogGroup::Tapes
    auto mgr = createCatalogManager();
    CatalogSnapshot refCat = mgr->createReferenceTestCatalog();
    REQUIRE(!refCat.tapes.empty());
    CHECK_EQ(refCat.tapes.front().base.id, std::string("tape_eurodrip_16"));
    CHECK_NEAR(refCat.tapes.front().nominalSdrLphPer100m, 425.0, 1e-6);

    const auto catFile = std::filesystem::temp_directory_path() / "irr_m13_tapes.irrcat";
    auto catRepo = createCatalogRepository();
    REQUIRE(catRepo->saveToFile(refCat, catFile).ok());
    const auto loadedCat = catRepo->loadFromFile(catFile);
    std::error_code ec;
    std::filesystem::remove(catFile, ec);
    REQUIRE(loadedCat.ok());
    CHECK_EQ(loadedCat.value->tapes.size(), refCat.tapes.size());
    CHECK_NEAR(loadedCat.value->tapes.front().emitterBarbFactorKd, 0.5, 1e-9);

    // AC-M13-02 & AC-M13-03: Multi-lateral unregulated bent-tape zone
    Project proj = makeTapeZoneProject(3, false, 20.0);
    auto hydEngine = createHydraulicDesignEngine();
    const auto res = hydEngine->runDesign(proj);
    REQUIRE(res.ok());
    REQUIRE(!res.value->zones.empty());
    const auto& z = res.value->zones.front();
    CHECK(z.totalFlowLs > 0.0);
    CHECK(z.maxActualOutletPressureM >= z.minActualOutletPressureM);
    CHECK(z.actualVariationPct >= 0.0);
    CHECK(std::isfinite(z.actualVariationPct));

    EntityId firstTapeId = kInvalidEntityId;
    int solvedTapes = 0;
    for (const auto& [id, ent] : proj.entities) {
        if (const auto* t = std::get_if<TapeEntity>(&ent)) {
            if (firstTapeId == kInvalidEntityId) firstTapeId = id;
            REQUIRE(t->hydraulicResult.has_value());
            CHECK(t->hydraulicResult->converged);
            CHECK(t->hydraulicResult->totalFlowLs > 0.0);
            CHECK(t->hydraulicResult->emitterCount > 50);
            ++solvedTapes;
        }
    }
    CHECK_EQ(solvedTapes, 3);

    // AC-M13-04: Regulated tape maintains inlet at 10.0 m when submain >= 13.0 m,
    // and warns when submain < 13.0 m.
    {
        Project regOk = makeTapeZoneProject(1, true, 22.0);
        REQUIRE(hydEngine->runDesign(regOk).ok());
        for (const auto& [id, ent] : regOk.entities) {
            if (const auto* t = std::get_if<TapeEntity>(&ent)) {
                REQUIRE(t->hydraulicResult.has_value());
                CHECK_NEAR(t->hydraulicResult->inletPressureActualM, 10.0, 0.05);
            }
        }

        Project regLow = makeTapeZoneProject(1, true, 9.0);
        const auto lowRes = hydEngine->runDesign(regLow);
        REQUIRE(lowRes.ok());
        bool sawRegWarn = false;
        for (const auto& d : lowRes.value->diagnostics) {
            if (d.ruleId == "REQ-CALC-010" && d.severity == DiagnosticSeverity::Warning) {
                sawRegWarn = true;
            }
        }
        CHECK(sawRegWarn);
    }

    // AC-M13-06: BOM includes tape lengths/cost, labels resolve, reports build, .irrproj round-trips.
    auto bomEngine = createBomCostingEngine();
    const auto bomRes = bomEngine->generateBomReport(BomReportKind::BomWithCosts, proj, {});
    REQUIRE(bomRes.ok());
    bool foundTapeBom = false;
    for (const auto& item : bomRes.value->items) {
        if (item.itemId == "tape_eurodrip_16") {
            foundTapeBom = true;
            CHECK(item.quantity > 80.0);
            CHECK(item.extendedPrice > 0.0);
        }
    }
    CHECK(foundTapeBom);

    REQUIRE(firstTapeId != kInvalidEntityId);
    const std::string lbl = evaluateEntityLabelTemplate(
        "#DESC# L=#LENGTH;0.1# Q=#HY_FLOW;0.01#", proj, firstTapeId, &(*res.value));
    CHECK(lbl.find("Eurodrip") != std::string::npos);

    auto repGen = createHydraulicReportGenerator();
    const auto fullRep = repGen->generateReport(HydraulicReportKind::ZoneDesignFull, proj, *res.value);
    CHECK(!fullRep.sections.empty());

    const auto projFile = std::filesystem::temp_directory_path() / "irr_m13_proj.irrproj";
    auto projRepo = createProjectRepository();
    REQUIRE(projRepo->saveToFile(proj, projFile).ok());
    const auto loadedProj = projRepo->loadFromFile(projFile);
    std::filesystem::remove(projFile, ec);
    REQUIRE(loadedProj.ok());
    int loadedTapes = 0;
    for (const auto& [id, ent] : loadedProj.value->entities) {
        if (const auto* t = std::get_if<TapeEntity>(&ent)) {
            CHECK(t->hydraulicResult.has_value());
            ++loadedTapes;
        }
    }
    CHECK_EQ(loadedTapes, 3);
}

TEST_CASE("M13 Acceptance: True 3D sloped tape elevations, US units, legacy mode, reports, DES-499 skip, and CAD/fitting/legend wiring") {
    auto hydEngine = createHydraulicDesignEngine();
    auto bomEngine = createBomCostingEngine();
    auto repGen = createHydraulicReportGenerator();
    auto areaEngine = createIrrigationAreaEngine();
    auto snapEngine = createSnapEngine();
    auto selEngine = createSelectionEngine();
    auto editor = createGeometryEditor();
    auto fitEngine = createFittingSelectionEngine();
    auto plotEngine = createPlotLayoutEngine();

    // 1. Uphill (+5%) and downhill (-3%) sloped tapes on real TIN terrain.
    auto makeSlopedProj = [](double zSlopePerM) {
        Project p = makeTapeZoneProject(1, true, 22.0);
        // Terrain plane covering [0, 20] x [-5, 40]: z(x, y) = zSlopePerM * y.
        SpotHeightEntity s0; s0.position = {0.0, -5.0};  s0.heightM = zSlopePerM * -5.0;  p.addEntity(s0);
        SpotHeightEntity s1; s1.position = {20.0, -5.0}; s1.heightM = zSlopePerM * -5.0;  p.addEntity(s1);
        SpotHeightEntity s2; s2.position = {20.0, 40.0}; s2.heightM = zSlopePerM * 40.0;  p.addEntity(s2);
        SpotHeightEntity s3; s3.position = {0.0, 40.0};  s3.heightM = zSlopePerM * 40.0;  p.addEntity(s3);
        return p;
    };

    Project upProj = makeSlopedProj(0.05);   // +5% uphill
    Project dnProj = makeSlopedProj(-0.03);  // -3% downhill
    Project flProj = makeTapeZoneProject(1, true, 22.0);
    REQUIRE(hydEngine->runDesign(upProj).ok());
    REQUIRE(hydEngine->runDesign(dnProj).ok());
    REQUIRE(hydEngine->runDesign(flProj).ok());

    auto getFirstTape = [](const Project& p) -> const TapeEntity* {
        for (const auto& [_, ent] : p.entities) {
            if (const auto* t = std::get_if<TapeEntity>(&ent)) return t;
        }
        return nullptr;
    };
    const TapeEntity* tUp = getFirstTape(upProj);
    const TapeEntity* tDn = getFirstTape(dnProj);
    const TapeEntity* tFl = getFirstTape(flProj);
    REQUIRE(tUp && tDn && tFl && tUp->hydraulicResult && tDn->hydraulicResult && tFl->hydraulicResult);
    CHECK(tUp->hydraulicResult->minEmitterPressureM < tFl->hydraulicResult->minEmitterPressureM - 1.0);
    CHECK(tUp->hydraulicResult->pressureVariationPct > tFl->hydraulicResult->pressureVariationPct + 5.0);
    CHECK(tDn->hydraulicResult->maxEmitterPressureM > tFl->hydraulicResult->maxEmitterPressureM);

    // 2. Tape-only zone computes allowableVariationPct from catalog zonePressureTol*.
    const auto upRes = hydEngine->runDesign(upProj);
    REQUIRE(upRes.ok());
    REQUIRE(!upRes.value->zones.empty());
    CHECK(upRes.value->zones[0].allowableVariationPct > 0.0);

    // 3. US units (ft/psi/gpm) end-to-end.
    Project usProj = makeTapeZoneProject(1, true, 22.0);
    usProj.units = UnitSettings::fromPreset(UnitPreset::US);
    const auto usRes = hydEngine->runDesign(usProj);
    REQUIRE(usRes.ok());
    const auto usBom = bomEngine->generateBomReport(BomReportKind::BomWithCosts, usProj);
    REQUIRE(usBom.ok());
    bool foundFt = false;
    for (const auto& row : usBom.value->report.sections[0].rows) {
        if (row.cells.size() >= 7 && row.cells[1] == "tape_eurodrip_16" && row.cells[6] == "ft") {
            foundFt = true;
        }
    }
    CHECK(foundFt);

    // 4. useIterationMethod == false emits FQHelp §3.8.2 warning through runDesign().
    Project legProj = makeTapeZoneProject(1, true, 22.0);
    for (auto& [_, ent] : legProj.entities) {
        if (auto* t = std::get_if<TapeEntity>(&ent)) {
            t->useIterationMethod = false;
        }
    }
    const auto legRes = hydEngine->runDesign(legProj);
    REQUIRE(legRes.ok());
    bool sawLegacyWarn = false;
    for (const auto& d : legRes.value->diagnostics) {
        if (d.severity == DiagnosticSeverity::Warning &&
            d.message.find("FQHelp") != std::string::npos) {
            sawLegacyWarn = true;
        }
    }
    CHECK(sawLegacyWarn);

    // 5. Nominal SDR in ZoneFlow / ZoneDesignFull / ZoneDesignPipe / Show Flow (unsolved tape).
    Project sdrProj = makeTapeZoneProject(1, false, 20.0);
    HydraulicDesignReport emptyRep;
    ZoneDesignSummary zsEmpty;
    for (const auto& [id, ent] : sdrProj.entities) {
        if (const auto* cv = std::get_if<ControlValveEntity>(&ent)) {
            zsEmpty.controlValveId = id;
            zsEmpty.zoneName = cv->zoneName;
            break;
        }
    }
    emptyRep.zones.push_back(zsEmpty);
    const auto zfRep = repGen->generateReport(HydraulicReportKind::ZoneFlow, sdrProj, emptyRep);
    bool zfMentionsSdr = false;
    for (const auto& note : zfRep.sections[0].notes) {
        if (note.find("Nominal SDR") != std::string::npos) zfMentionsSdr = true;
    }
    CHECK(zfMentionsSdr);
    const auto zdfRep = repGen->generateReport(HydraulicReportKind::ZoneDesignFull, sdrProj, emptyRep);
    CHECK(!zdfRep.sections[0].rows.empty());
    const auto zdpRep = repGen->generateReport(HydraulicReportKind::ZoneDesignPipe, sdrProj, emptyRep);
    CHECK(!zdpRep.sections[0].rows.empty());

    const auto showFlow = areaEngine->computeShowFlowLasso(
        sdrProj, {{0.0, -5.0}, {20.0, -5.0}, {20.0, 40.0}, {0.0, 40.0}});
    CHECK(showFlow.totalNominalFlowLh > 0.0);

    // 6. DES 499 tape connected directly to ControlValve is skipped in Step 3.
    Project des499Proj = makeTapeZoneProject(1, false, 20.0);
    EntityId cvId = kInvalidEntityId;
    for (const auto& [id, ent] : des499Proj.entities) {
        if (std::holds_alternative<ControlValveEntity>(ent)) cvId = id;
    }
    TapeEntity badDirect;
    badDirect.startNodeId = cvId;
    badDirect.catalogTapeId = "tape_eurodrip_16";
    badDirect.vertices = {{5.0, 0.0}, {5.0, 20.0}};
    const EntityId badTapeId = des499Proj.addEntity(badDirect);
    const auto desRes = hydEngine->runDesign(des499Proj);
    // Either validation rejects or Step 3 skips solving direct-to-CV tape.
    if (desRes.ok()) {
        const auto* bt = std::get_if<TapeEntity>(des499Proj.findEntity(badTapeId));
        REQUIRE(bt != nullptr);
        CHECK(!bt->hydraulicResult.has_value());
    }

    // 7. CAD bounds, snaps, hit-test, move, moveVertex, rotate, copy, delete, fittings, legend.
    Project cadProj = makeTapeZoneProject(1, false, 20.0);
    EntityId tapeId = kInvalidEntityId;
    for (const auto& [id, ent] : cadProj.entities) {
        if (std::holds_alternative<TapeEntity>(ent)) tapeId = id;
    }
    REQUIRE(tapeId != kInvalidEntityId);
    const auto* tapeEnt = std::get_if<TapeEntity>(cadProj.findEntity(tapeId));
    const BoundingBox2D tb = computeEntityBounds(*cadProj.findEntity(tapeId));
    CHECK(tb.valid);
    CHECK_NEAR(tb.min.x, 8.0, 1e-6);
    CHECK_NEAR(tb.max.y, 30.0, 1e-6);

    SnapQuery sq;
    sq.cursor = {8.05, 0.05};
    sq.toleranceM = 0.5;
    sq.activeModes = {SnapMode::Endpoint};
    const SnapResult sr = snapEngine->findSnap(cadProj, sq);
    CHECK(sr.found);

    const auto hits = selEngine->hitTest(cadProj, {8.0, 10.0}, 0.5);
    bool hitTape = false;
    for (const auto& h : hits) if (h.id == tapeId) hitTape = true;
    CHECK(hitTape);

    // Legend includes TapeEntity catalog entry.
    LegendSpec lSpec;
    lSpec.kind = LegendKind::Pipe;
    const auto legEntries = plotEngine->collectLegendEntries(cadProj, lSpec);
    bool foundTapeLegend = false;
    for (const auto& le : legEntries) {
        if (le.label.find("Eurodrip") != std::string::npos) foundTapeLegend = true;
    }
    CHECK(foundTapeLegend);

    // Fitting selection does NOT emit false end-cap error on submain node feeding a tape.
    REQUIRE(hydEngine->runDesign(cadProj).ok());
    const auto fitRes = fitEngine->selectFittings(cadProj);
    REQUIRE(fitRes.ok());
    for (const auto& err : fitRes.value->errors) {
        CHECK(err.nodeId != tapeEnt->startNodeId);
    }

    // Move, moveVertex, rotate, copy, delete for TapeEntity.
    REQUIRE(editor->moveEntities(cadProj, {tapeId}, {1.0, 2.0}).ok());
    CHECK_NEAR(std::get<TapeEntity>(*cadProj.findEntity(tapeId)).vertices[0].x, 9.0, 1e-6);
    REQUIRE(editor->moveVertex(cadProj, tapeId, 1, {9.0, 25.0}).ok());
    CHECK_NEAR(std::get<TapeEntity>(*cadProj.findEntity(tapeId)).vertices[1].y, 25.0, 1e-6);
    REQUIRE(editor->rotateEntities(cadProj, {tapeId}, {9.0, 2.0}, 90.0).ok());
    // REQ-CMD-011: a tape attached to a node cannot be copied (the copy would stay fed by the
    // original node). WP7: detached tapes still copy.
    CHECK(!editor->copyLinear(cadProj, {tapeId}, {5.0, 0.0}, 1).ok());
    std::get<TapeEntity>(*cadProj.findEntityMutable(tapeId)).startNodeId = kInvalidEntityId;
    const auto copied = editor->copyLinear(cadProj, {tapeId}, {5.0, 0.0}, 1);
    REQUIRE(copied.ok());
    REQUIRE(copied.value->size() == 1);
    REQUIRE(editor->deleteEntities(cadProj, {*copied.value}).ok());
    CHECK(cadProj.findEntity((*copied.value)[0]) == nullptr);
}

TEST_CASE("P4 Locale safety: JSON, DXF, CSV, and labeling remain dot-decimal under decimal-comma locale") {
    const char* prevLocaleRaw = std::setlocale(LC_NUMERIC, nullptr);
    const std::string prevLocale = prevLocaleRaw ? prevLocaleRaw : "C";
    struct LocaleGuard {
        std::string saved;
        ~LocaleGuard() { std::setlocale(LC_NUMERIC, saved.c_str()); }
    } guard{prevLocale};

    const char* activated = std::setlocale(LC_NUMERIC, "de_DE");
    if (activated == nullptr) {
        activated = std::setlocale(LC_NUMERIC, "German");
    }
    if (activated == nullptr) {
        // OS lacks German locale; cleanly skip without failing.
        return;
    }

    Project proj = makeTapeZoneProject(1, false, 20.5);
    GeometricPrimitiveEntity line;
    line.kind = GeometricPrimitiveKind::SingleLine;
    line.points = {{1.25, 2.5}, {3.75, 4.125}};
    proj.addEntity(line);

    const auto tmpDir = std::filesystem::temp_directory_path();
    const auto projPath = tmpDir / "irr_locale_test.irrproj";
    const auto dxfPath = tmpDir / "irr_locale_test.dxf";
    const auto csvPath = tmpDir / "irr_locale_test.csv";

    auto projRepo = createProjectRepository();
    REQUIRE(projRepo->saveToFile(proj, projPath).ok());
    const auto loaded = projRepo->loadFromFile(projPath);
    REQUIRE(loaded.ok());

    auto cadIo = createCadImportExportEngine();
    VectorExportOptions vOpts;
    vOpts.format = VectorFileFormat::Dxf;
    REQUIRE(cadIo->exportVectorFile(proj, dxfPath, vOpts).ok());
    {
        std::ifstream ifs(dxfPath);
        std::ostringstream oss;
        oss << ifs.rdbuf();
        const std::string dxfText = oss.str();
        CHECK(dxfText.find("1.25") != std::string::npos);
        CHECK(dxfText.find("1,25") == std::string::npos);
    }

    auto hydEngine = createHydraulicDesignEngine();
    const auto dRes = hydEngine->runDesign(proj);
    REQUIRE(dRes.ok());
    auto repGen = createHydraulicReportGenerator();
    const auto rep = repGen->generateReport(HydraulicReportKind::DesignSummary, proj, *dRes.value);
    const std::string csv = repGen->formatReport(rep, ReportExportFormat::Csv);
    CHECK(csv.find('.') != std::string::npos);
    CHECK(repGen->exportReportToFile(rep, ReportExportFormat::Csv, csvPath).ok());

    // Labeling numeric formatting uses '.' decimal separator.
    EntityId tapeId = kInvalidEntityId;
    for (const auto& [id, ent] : proj.entities) {
        if (std::holds_alternative<TapeEntity>(ent)) tapeId = id;
    }
    REQUIRE(tapeId != kInvalidEntityId);
    const std::string lbl = evaluateEntityLabelTemplate("#LENGTH;0.01#", proj, tapeId, &(*dRes.value));
    CHECK(lbl.find('.') != std::string::npos);
    CHECK(lbl.find(',') == std::string::npos);

    std::error_code ec;
    std::filesystem::remove(projPath, ec);
    std::filesystem::remove(dxfPath, ec);
    std::filesystem::remove(csvPath, ec);
}
