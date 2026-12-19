#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;
namespace fs = std::filesystem;

namespace {

class ScopedTempDir {
public:
    explicit ScopedTempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("irrigation_m9_" + tag + "_" + std::to_string(stamp));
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

[[nodiscard]] std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return s;
}

[[nodiscard]] bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    return toLowerAscii(haystack).find(toLowerAscii(needle)) != std::string::npos;
}

[[nodiscard]] std::optional<double> parseLeadingNumber(const std::string& text) {
    std::size_t idx = 0;
    while (idx < text.size() && std::isspace(static_cast<unsigned char>(text[idx]))) {
        ++idx;
    }
    if (idx >= text.size()) {
        return std::nullopt;
    }
    try {
        std::size_t consumed = 0;
        const double value = std::stod(text.substr(idx), &consumed);
        if (consumed == 0) {
            return std::nullopt;
        }
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

[[nodiscard]] bool isPipeLike(const EntityVariant& entity) {
    return std::holds_alternative<PipeEntity>(entity);
}

[[nodiscard]] bool isTextPrimitive(const EntityVariant& entity) {
    const auto* geom = std::get_if<GeometricPrimitiveEntity>(&entity);
    return geom != nullptr && geom->kind == GeometricPrimitiveKind::Text;
}

[[nodiscard]] std::optional<Point2D> getEntityPosition2D(const EntityVariant& entity) {
    if (const auto* j = std::get_if<HydraulicJunctionEntity>(&entity)) {
        return j->position;
    }
    if (const auto* g = std::get_if<GeometricPrimitiveEntity>(&entity)) {
        if (!g->points.empty()) {
            return g->points.front();
        }
    }
    return std::nullopt;
}

[[nodiscard]] double dist2d(const Point2D& a, const Point2D& b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

TEST_CASE("AC-M9-KEYWORDS: roundToStep and evaluateEntityLabelTemplate cover all required tokens and DEC-13 deferral") {
    // Direct rounding helper checks.
    CHECK_NEAR(roundToStep(3.26, 0.5), 3.5, 1e-9);
    CHECK_NEAR(roundToStep(3.24, 0.5), 3.0, 1e-9);
    CHECK_NEAR(roundToStep(2.01, 1.0), 2.0, 1e-9);
    CHECK_NEAR(roundToStep(1.23, 0.0), 1.23, 1e-9);
    CHECK_NEAR(roundToStep(1.23, -0.5), 1.23, 1e-9);

    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& project = at02.project;

    auto designEngine = createHydraulicDesignEngine();
    REQUIRE(designEngine != nullptr);
    const auto designRes = designEngine->runDesign(project);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& report = *designRes.value;

    // Populate user attributes on pipe, valve, outlet, and junction.
    {
        auto* pipe = std::get_if<PipeEntity>(project.findEntityMutable(at02.zoneFeedPipeId));
        REQUIRE(pipe != nullptr);
        REQUIRE(pipe->hydraulicResult.has_value());
        pipe->base.userAttributes = "MainFeed\nLine2\ntag=FEED-A";
    }
    {
        auto* valve = std::get_if<ControlValveEntity>(project.findEntityMutable(at02.controlValveId));
        REQUIRE(valve != nullptr);
        valve->base.userAttributes = "ValveNote\ntag=V-01";
    }
    {
        auto* outlet = std::get_if<OutletEntity>(project.findEntityMutable(at02.outletBL));
        REQUIRE(outlet != nullptr);
        outlet->base.userAttributes = "CornerBL\ntag=O-BL";
    }
    {
        auto* junc = std::get_if<HydraulicJunctionEntity>(
            project.findEntityMutable(at02.midpointJunctionId));
        REQUIRE(junc != nullptr);
        junc->elevationM = 12.5;
        junc->elevationUserSet = true;  // hand-entered (D-R2-1)
        junc->base.userAttributes = "MidJunc\ntag=J-MID";
    }

    const auto* feedPipe = std::get_if<PipeEntity>(project.findEntity(at02.zoneFeedPipeId));
    REQUIRE(feedPipe != nullptr);
    REQUIRE(feedPipe->hydraulicResult.has_value());

    const auto evalPipe = [&](const std::string& tpl) {
        return evaluateEntityLabelTemplate(tpl, project, at02.zoneFeedPipeId, &report);
    };

    // Pipe diameter and unit tokens.
    const std::string dia1Str = evalPipe("#DIA1#");
    const std::string dia2Str = evalPipe("#DIA2#");
    CHECK(dia1Str.find('#') == std::string::npos);
    CHECK(dia2Str.find('#') == std::string::npos);
    const auto dia1Val = parseLeadingNumber(dia1Str);
    const auto dia2Val = parseLeadingNumber(dia2Str);
    REQUIRE(dia1Val.has_value());
    REQUIRE(dia2Val.has_value());
    CHECK(*dia1Val > 0.0);
    CHECK(*dia2Val > 0.0);
    CHECK_EQ(evalPipe("#DIAUNIT#"), lengthUnitSymbol(project.units.diameter));

    // Pipe length, step-rounded length, 3D length, and rolls.
    const std::string lenStr = evalPipe("#LENGTH#");
    const std::string lenRoundedStr = evalPipe("#LENGTH;0.5#");
    const std::string len3dStr = evalPipe("#LENGTH3D#");
    const std::string rollsStr = evalPipe("#ROLLS;1#");
    const auto lenVal = parseLeadingNumber(lenStr);
    const auto lenRoundedVal = parseLeadingNumber(lenRoundedStr);
    const auto len3dVal = parseLeadingNumber(len3dStr);
    const auto rollsVal = parseLeadingNumber(rollsStr);
    REQUIRE(lenVal.has_value());
    REQUIRE(lenRoundedVal.has_value());
    REQUIRE(len3dVal.has_value());
    REQUIRE(rollsVal.has_value());
    CHECK_NEAR(*lenVal, feedPipe->hydraulicResult->length2dM, 0.05);
    CHECK_NEAR(*lenRoundedVal, roundToStep(feedPipe->hydraulicResult->length2dM, 0.5), 1e-6);
    CHECK_NEAR(*len3dVal, feedPipe->hydraulicResult->length3dM, 0.05);
    CHECK(*rollsVal >= 0.0);
    CHECK_NEAR(*rollsVal, std::round(*rollsVal), 1e-6);
    CHECK_NEAR(*rollsVal, roundToStep(feedPipe->hydraulicResult->length2dM / 100.0, 1.0), 1e-6);
    CHECK_EQ(evalPipe("#LENUNIT#"), lengthUnitSymbol(project.units.distance));

    // Pipe hydraulic, identity, user attribute, and unit tokens.
    const auto pipeFlow = parseLeadingNumber(evalPipe("#HY_FLOW#"));
    const auto pipePress = parseLeadingNumber(evalPipe("#HY_PRESS#"));
    REQUIRE(pipeFlow.has_value());
    REQUIRE(pipePress.has_value());
    CHECK(*pipeFlow > 0.0);
    CHECK(*pipePress > 0.0);
    CHECK(!evalPipe("#DESC#").empty());
    CHECK_EQ(evalPipe("#UID#"), std::to_string(at02.zoneFeedPipeId));
    CHECK(evalPipe("#USER#").find("MainFeed") != std::string::npos);
    CHECK_EQ(evalPipe("#USER1#"), "MainFeed");
    CHECK_EQ(evalPipe("#USER<tag>#"), "FEED-A");
    CHECK_EQ(evalPipe("#ELEVUNIT#"), lengthUnitSymbol(project.units.distance));
    CHECK_EQ(evalPipe("#VELUNIT#"), "m/s");
    CHECK_EQ(evalPipe("#PRESSUNIT#"), pressureUnitSymbol(project.units.pressure));

    // M11 (reopened DEC-13): Arithmetic expression #LENGTH+1# evaluates numeric addition.
    const auto baseLen = parseLeadingNumber(evalPipe("#LENGTH#"));
    const auto plusLen = parseLeadingNumber(evalPipe("#LENGTH+1#"));
    REQUIRE(baseLen.has_value());
    REQUIRE(plusLen.has_value());
    CHECK_NEAR(*plusLen, *baseLen + 1.0, 1e-2);
    // Unknown arithmetic expression remains safely unexpanded.
    CHECK(evalPipe("#NO_SUCH_KEY+1#").find("#NO_SUCH_KEY+1#") != std::string::npos);

    // Valve tokens.
    const auto evalValve = [&](const std::string& tpl) {
        return evaluateEntityLabelTemplate(tpl, project, at02.controlValveId, &report);
    };
    CHECK_EQ(evalValve("#NAME#"), "Zone no. 1");
    CHECK(containsInsensitive(evalValve("#DESC#"), "valve"));
    CHECK_EQ(evalValve("#UID#"), std::to_string(at02.controlValveId));
    const auto valveFlow = parseLeadingNumber(evalValve("#HY_FLOW#"));
    const auto valvePress = parseLeadingNumber(evalValve("#HY_PRESS#"));
    REQUIRE(valveFlow.has_value());
    REQUIRE(valvePress.has_value());
    CHECK(*valveFlow > 0.0);
    CHECK(*valvePress > 0.0);
    CHECK(evalValve("#USER#").find("ValveNote") != std::string::npos);
    CHECK_EQ(evalValve("#USER1#"), "ValveNote");
    CHECK_EQ(evalValve("#USER<tag>#"), "V-01");

    // Outlet tokens.
    const auto evalOutlet = [&](const std::string& tpl) {
        return evaluateEntityLabelTemplate(tpl, project, at02.outletBL, &report);
    };
    CHECK(containsInsensitive(evalOutlet("#DESC#"), "spray"));
    CHECK_EQ(evalOutlet("#UID#"), std::to_string(at02.outletBL));
    const auto outletFlow = parseLeadingNumber(evalOutlet("#HY_FLOW#"));
    const auto outletPress = parseLeadingNumber(evalOutlet("#HY_PRESS#"));
    REQUIRE(outletFlow.has_value());
    REQUIRE(outletPress.has_value());
    CHECK(*outletFlow > 0.0);
    CHECK(*outletPress > 0.0);
    CHECK_EQ(evalOutlet("#USER1#"), "CornerBL");
    CHECK_EQ(evalOutlet("#USER<tag>#"), "O-BL");

    // Junction tokens.
    const auto evalJunc = [&](const std::string& tpl) {
        return evaluateEntityLabelTemplate(tpl, project, at02.midpointJunctionId, &report);
    };
    const auto juncElev = parseLeadingNumber(evalJunc("#ELEV#"));
    REQUIRE(juncElev.has_value());
    CHECK_NEAR(*juncElev, 12.5, 1e-4);
    CHECK_EQ(evalJunc("#ELEVUNIT#"), lengthUnitSymbol(project.units.distance));
    CHECK_EQ(evalJunc("#UID#"), std::to_string(at02.midpointJunctionId));
    CHECK_EQ(evalJunc("#USER1#"), "MidJunc");
    CHECK_EQ(evalJunc("#USER<tag>#"), "J-MID");
}

TEST_CASE("AC-M9-LABELS: createLabels, pipe label combining, move tolerance preservation, and .irrproj round-trip") {
    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& project = at02.project;

    auto designEngine = createHydraulicDesignEngine();
    REQUIRE(designEngine != nullptr);
    const auto designRes = designEngine->runDesign(project);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& report = *designRes.value;

    // Insert a collinear 2-pipe split along the zone feed pipe (same catalog pipe) so
    // combinePipeLabels merges an authentic degree-2 collinear continuation.
    {
        auto* feedPipe = std::get_if<PipeEntity>(project.findEntityMutable(at02.zoneFeedPipeId));
        REQUIRE(feedPipe != nullptr);
        const EntityId origEnd = feedPipe->endNodeId;
        const std::string catId = feedPipe->catalogPipeId;
        const PipeNetworkRole role = feedPipe->networkRole;
        HydraulicJunctionEntity midJ;
        midJ.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
        midJ.position = {5.125, 1.75};
        midJ.permanent = true;
        const EntityId midJId = project.addEntity(midJ);
        feedPipe = std::get_if<PipeEntity>(project.findEntityMutable(at02.zoneFeedPipeId));
        REQUIRE(feedPipe != nullptr);
        feedPipe->endNodeId = midJId;
        PipeEntity secondHalf;
        secondHalf.base.layer = defaultLayerForEntityType(EntityType::Pipe);
        secondHalf.startNodeId = midJId;
        secondHalf.endNodeId = origEnd;
        secondHalf.catalogPipeId = catId;
        secondHalf.computerSized = false;
        secondHalf.networkRole = role;
        project.addEntity(secondHalf);
    }

    auto labelEngine = createLabelingEngine();
    REQUIRE(labelEngine != nullptr);

    LabelSettings settings = LabelSettings::createDefaults();
    REQUIRE(!settings.rules.empty());
    settings.combinePipeLabels = true;
    settings.combineAngleToleranceDeg = 5.0;
    settings.moveToleranceM = 0.5;

    const auto createRes = labelEngine->createLabels(project, settings, &report);
    REQUIRE(createRes.ok());
    CHECK(createRes.value->labelsCreated > 0);
    CHECK_EQ(createRes.value->labelsCreated,
             static_cast<int>(createRes.value->labelEntityIds.size()));
    CHECK(createRes.value->combinedPipeGroups >= 1);

    // Every created label must be a Text GeometricPrimitiveEntity tagged AUTO_LABEL.
    for (EntityId id : createRes.value->labelEntityIds) {
        const auto* ent = project.findEntity(id);
        REQUIRE(ent != nullptr);
        CHECK(isTextPrimitive(*ent));
        const auto* geom = std::get_if<GeometricPrimitiveEntity>(ent);
        REQUIRE(geom != nullptr);
        CHECK_EQ(geom->styleName, "AUTO_LABEL");
        CHECK(!geom->base.layer.empty());
        CHECK(!geom->text.empty());
        CHECK(!geom->points.empty());
    }

    // Move one label well beyond moveToleranceM (0.5 m) and verify updateLabels preserves it.
    const EntityId movedLabelId = createRes.value->labelEntityIds.front();
    Point2D movedPos{};
    std::string originalText;
    {
        auto* geom = std::get_if<GeometricPrimitiveEntity>(project.findEntityMutable(movedLabelId));
        REQUIRE(geom != nullptr);
        REQUIRE(!geom->points.empty());
        originalText = geom->text;
        geom->points[0].x += 2.0;
        geom->points[0].y += 1.5;
        movedPos = geom->points[0];
    }

    const auto updateRes = labelEngine->updateLabels(project, settings, &report);
    REQUIRE(updateRes.ok());
    CHECK(updateRes.value->labelsPreservedByMoveTolerance >= 1);

    {
        const auto* geom = std::get_if<GeometricPrimitiveEntity>(project.findEntity(movedLabelId));
        REQUIRE(geom != nullptr);
        REQUIRE(!geom->points.empty());
        CHECK_NEAR(geom->points[0].x, movedPos.x, 1e-6);
        CHECK_NEAR(geom->points[0].y, movedPos.y, 1e-6);
        CHECK_EQ(geom->styleName, "AUTO_LABEL");
        CHECK_EQ(geom->text, originalText);
    }

    // .irrproj JSON round-trip preserves all generated labels including the moved position.
    auto repo = createProjectRepository();
    REQUIRE(repo != nullptr);
    const auto json = repo->serializeToJson(project, true);
    REQUIRE(json.ok());

    LoadOptions opts;
    opts.validateOnLoad = false;
    const auto reloaded = repo->deserializeFromJson(*json.value, opts);
    REQUIRE(reloaded.ok());

    for (EntityId id : createRes.value->labelEntityIds) {
        const auto* orig = project.findEntity(id);
        const auto* back = reloaded.value->findEntity(id);
        REQUIRE(orig != nullptr);
        REQUIRE(back != nullptr);
        CHECK(*orig == *back);
    }

    const auto* movedBack =
        std::get_if<GeometricPrimitiveEntity>(reloaded.value->findEntity(movedLabelId));
    REQUIRE(movedBack != nullptr);
    REQUIRE(!movedBack->points.empty());
    CHECK_NEAR(movedBack->points[0].x, movedPos.x, 1e-6);
    CHECK_NEAR(movedBack->points[0].y, movedPos.y, 1e-6);
    CHECK_EQ(movedBack->styleName, "AUTO_LABEL");
}

TEST_CASE("AC-M9-REDUCTIONS: createPipeReductions detects 20 mm to 15 mm transition and is idempotent") {
    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& project = at02.project;
    // Pin zone velocity limit to 1.5 m/s so AT-02 Metric produces a 20 mm feed
    // meeting 15 mm branches (default FQHelp Fig 5-117 limit is 2.0 m/s).
    project.designParameters.maxZonePipeVelocityMs = 1.5;

    auto designEngine = createHydraulicDesignEngine();
    REQUIRE(designEngine != nullptr);
    const auto designRes = designEngine->runDesign(project);
    REQUIRE(designRes.ok());

    // Confirm AT-02 Metric sized a 20 mm feed meeting 15 mm branches at the midpoint junction.
    const auto* feedPipe = std::get_if<PipeEntity>(project.findEntity(at02.zoneFeedPipeId));
    REQUIRE(feedPipe != nullptr);
    CHECK_EQ(feedPipe->catalogPipeId, "pipe_ldp_l_20");

    int branch15Count = 0;
    for (const auto& [id, ent] : project.entities) {
        if (!isPipeLike(ent)) {
            continue;
        }
        const auto& p = std::get<PipeEntity>(ent);
        if (p.startNodeId == at02.midpointJunctionId || p.endNodeId == at02.midpointJunctionId) {
            if (p.catalogPipeId == "pipe_ldp_l_15") {
                ++branch15Count;
            }
        }
    }
    CHECK(branch15Count >= 1);

    const auto* midJunc =
        std::get_if<HydraulicJunctionEntity>(project.findEntity(at02.midpointJunctionId));
    REQUIRE(midJunc != nullptr);

    auto labelEngine = createLabelingEngine();
    REQUIRE(labelEngine != nullptr);

    const auto firstRun = labelEngine->createPipeReductions(project, "HYDRAULIC_LABELS");
    REQUIRE(firstRun.ok());
    CHECK(firstRun.value->reductionsCreated >= 1);
    CHECK_EQ(firstRun.value->createdEntityIds.size(),
             static_cast<std::size_t>(firstRun.value->reductionsCreated));

    bool foundAtMidpoint = false;
    for (EntityId id : firstRun.value->createdEntityIds) {
        const auto* ent = project.findEntity(id);
        REQUIRE(ent != nullptr);
        CHECK_EQ(getEntityBase(*ent).layer, "HYDRAULIC_LABELS");
        const auto pos = getEntityPosition2D(*ent);
        if (pos.has_value() && dist2d(*pos, midJunc->position) <= 1.0) {
            foundAtMidpoint = true;
        }
    }
    CHECK(foundAtMidpoint);

    const std::size_t entityCountAfterFirst = project.entities.size();

    // Second invocation must be idempotent (0 duplicates created).
    const auto secondRun = labelEngine->createPipeReductions(project, "HYDRAULIC_LABELS");
    REQUIRE(secondRun.ok());
    CHECK_EQ(secondRun.value->reductionsCreated, 0);
    CHECK(secondRun.value->createdEntityIds.empty());
    CHECK_EQ(project.entities.size(), entityCountAfterFirst);
}

TEST_CASE("AC-M9-PLOT: template I/O, paper/scale math, title-block keywords, legends, and placePlotLayout") {
    auto plotEngine = createPlotLayoutEngine();
    REQUIRE(plotEngine != nullptr);

    // 1. Default template + save/load round-trip + read-only guard.
    ScopedTempDir tmp("plot_tpl");
    PlotTemplate tpl = plotEngine->createDefaultTemplate(PaperSize::A3, PageOrientation::Landscape);
    CHECK_EQ(tpl.paperSize, PaperSize::A3);
    CHECK_EQ(tpl.orientation, PageOrientation::Landscape);
    CHECK(tpl.activeAreaMm.widthMm > 0.0);
    CHECK(tpl.activeAreaMm.heightMm > 0.0);
    CHECK(!tpl.legends.empty());
    CHECK(!tpl.titleBlockFields.empty());

    const fs::path tplPath = tmp.path() / "standard_a3.irrplt";
    const auto saveOk = plotEngine->saveTemplateToFile(tpl, tplPath);
    REQUIRE(saveOk.ok());

    const auto loadedTpl = plotEngine->loadTemplateFromFile(tplPath);
    REQUIRE(loadedTpl.ok());
    CHECK(*loadedTpl.value == tpl);

    {
        ScopedReadOnlyGuard readOnly(tplPath);
        const auto blockedSave = plotEngine->saveTemplateToFile(tpl, tplPath);
        CHECK(!blockedSave.ok());
        CHECK_EQ(blockedSave.error, ErrorCode::ReadOnlyFile);
    }

    // 2. paperDimensionsMm exact checks.
    const auto a4Port = paperDimensionsMm(PaperSize::A4, PageOrientation::Portrait);
    CHECK_NEAR(a4Port.widthMm, 210.0, 1e-6);
    CHECK_NEAR(a4Port.heightMm, 297.0, 1e-6);

    const auto a4Land = paperDimensionsMm(PaperSize::A4, PageOrientation::Landscape);
    CHECK_NEAR(a4Land.widthMm, 297.0, 1e-6);
    CHECK_NEAR(a4Land.heightMm, 210.0, 1e-6);

    const auto a3Land = paperDimensionsMm(PaperSize::A3, PageOrientation::Landscape);
    CHECK_NEAR(a3Land.widthMm, 420.0, 1e-6);
    CHECK_NEAR(a3Land.heightMm, 297.0, 1e-6);

    const auto a2Land = paperDimensionsMm(PaperSize::A2, PageOrientation::Landscape);
    CHECK_NEAR(a2Land.widthMm, 594.0, 1e-6);
    CHECK_NEAR(a2Land.heightMm, 420.0, 1e-6);

    const auto a1Land = paperDimensionsMm(PaperSize::A1, PageOrientation::Landscape);
    CHECK_NEAR(a1Land.widthMm, 841.0, 1e-6);
    CHECK_NEAR(a1Land.heightMm, 594.0, 1e-6);

    const auto letterPort = paperDimensionsMm(PaperSize::Letter, PageOrientation::Portrait);
    CHECK_NEAR(letterPort.widthMm, 215.9, 1e-6);
    CHECK_NEAR(letterPort.heightMm, 279.4, 1e-6);

    const auto legalPort = paperDimensionsMm(PaperSize::Legal, PageOrientation::Portrait);
    CHECK_NEAR(legalPort.widthMm, 215.9, 1e-6);
    CHECK_NEAR(legalPort.heightMm, 355.6, 1e-6);

    const auto tabloidPort = paperDimensionsMm(PaperSize::Tabloid, PageOrientation::Portrait);
    CHECK_NEAR(tabloidPort.widthMm, 279.4, 1e-6);
    CHECK_NEAR(tabloidPort.heightMm, 431.8, 1e-6);

    const auto archDLand = paperDimensionsMm(PaperSize::ArchD, PageOrientation::Landscape);
    CHECK_NEAR(archDLand.widthMm, 914.4, 1e-6);
    CHECK_NEAR(archDLand.heightMm, 609.6, 1e-6);

    // 3. calculateFitScaleDenominator exact checks.
    const PlotRectMm activeRect{10.0, 10.0, 200.0, 100.0};
    {
        BoundingBox2D wb{{0.0, 0.0}, {20.0, 10.0}, true};
        CHECK_NEAR(calculateFitScaleDenominator(wb, activeRect), 100.0, 1e-6);
    }
    {
        BoundingBox2D wb{{0.0, 0.0}, {40.0, 10.0}, true};
        CHECK_NEAR(calculateFitScaleDenominator(wb, activeRect), 200.0, 1e-6);
    }
    {
        BoundingBox2D wb{{0.0, 0.0}, {10.0, 30.0}, true};
        CHECK_NEAR(calculateFitScaleDenominator(wb, activeRect), 300.0, 1e-6);
    }

    // 4. Prepare AT-02 (Metric), run design, and populate metadata + PlotContext.
    auto at02 = makeAt02FourCornerTurfProject(UnitPreset::Metric, ZonePipeType::L);
    Project& project = at02.project;
    project.metadata.company.name = "Acme Irrigation";
    project.metadata.company.address = "100 Water Way";
    project.metadata.company.branch = "North Branch";
    project.metadata.client.name = "Green Park";
    project.metadata.client.address = "42 Turf Ave";
    project.metadata.designDetails.title = "AT-02 Turf";
    project.metadata.designDetails.designer = "Jane Doe";
    project.metadata.designDetails.designDateIso = "2026-12-19";
    project.metadata.designDetails.quoteNumber = "Q-9001";

    auto designEngine = createHydraulicDesignEngine();
    REQUIRE(designEngine != nullptr);
    const auto designRes = designEngine->runDesign(project);
    REQUIRE(designRes.ok());

    PlotContext ctx;
    ctx.projectFileName = "at02_plan.irrproj";
    ctx.printScaleDenominator = 50.0;
    ctx.currentDateIso = "2026-12-19";
    ctx.materialCost = 1234.50;
    ctx.laborCost = 450.00;
    ctx.installCost = 300.00;
    ctx.taxRatePct = 8.5;

    // 5. evaluateTitleBlockTemplate checks covering company, branch, client, project, and cost.
    const auto evalTB = [&](const std::string& text) {
        return evaluateTitleBlockTemplate(text, project, ctx);
    };

    CHECK_EQ(evalTB("#CONA#"), "Acme Irrigation");
    CHECK_EQ(evalTB("#COAD#"), "100 Water Way");
    CHECK_EQ(evalTB("#BRNM#"), "North Branch");
    CHECK_EQ(evalTB("#CLNA#"), "Green Park");
    CHECK_EQ(evalTB("#CLAD#"), "42 Turf Ave");
    CHECK_EQ(evalTB("#TITL#"), "AT-02 Turf");
    CHECK_EQ(evalTB("#NUMB#"), "at02_plan.irrproj");
    CHECK_EQ(evalTB("#DESG#"), "Jane Doe");
    CHECK(evalTB("#SCAL#").find("50") != std::string::npos);
    CHECK_EQ(evalTB("#DATE#"), "2026-12-19");
    CHECK_EQ(evalTB("#QNUM#"), "Q-9001");

    const auto mcost = parseLeadingNumber(evalTB("#MCOST#"));
    const auto lcost = parseLeadingNumber(evalTB("#LCOST#"));
    const auto icost = parseLeadingNumber(evalTB("#ICOST#"));
    const auto taxr = parseLeadingNumber(evalTB("#TAXR#"));
    REQUIRE(mcost.has_value());
    REQUIRE(lcost.has_value());
    REQUIRE(icost.has_value());
    REQUIRE(taxr.has_value());
    CHECK_NEAR(*mcost, 1234.50, 1e-2);
    CHECK_NEAR(*lcost, 450.00, 1e-2);
    CHECK_NEAR(*icost, 300.00, 1e-2);
    CHECK_NEAR(*taxr, 8.5, 1e-2);

    // 6. collectLegendEntries for Pipe, Symbol, and Combined across all 3 orderings.
    for (LegendOrder order :
         {LegendOrder::CatalogSortOrder, LegendOrder::Alphabetical, LegendOrder::DiameterAscending}) {
        LegendSpec pipeSpec;
        pipeSpec.kind = LegendKind::Pipe;
        pipeSpec.order = order;
        const auto pipeEntries = plotEngine->collectLegendEntries(project, pipeSpec);
        REQUIRE(!pipeEntries.empty());
        for (const auto& entry : pipeEntries) {
            CHECK(entry.isPipe);
            CHECK(!entry.label.empty());
            CHECK(entry.diameterMm > 0.0);
        }
        for (std::size_t i = 1; i < pipeEntries.size(); ++i) {
            if (order == LegendOrder::CatalogSortOrder) {
                CHECK(pipeEntries[i - 1].sortOrder <= pipeEntries[i].sortOrder);
            } else if (order == LegendOrder::Alphabetical) {
                CHECK(toLowerAscii(pipeEntries[i - 1].label) <= toLowerAscii(pipeEntries[i].label));
            } else {
                CHECK(pipeEntries[i - 1].diameterMm <= pipeEntries[i].diameterMm);
            }
        }

        LegendSpec symSpec;
        symSpec.kind = LegendKind::Symbol;
        symSpec.order = order;
        const auto symEntries = plotEngine->collectLegendEntries(project, symSpec);
        REQUIRE(!symEntries.empty());
        for (const auto& entry : symEntries) {
            CHECK(!entry.isPipe);
            CHECK(!entry.label.empty());
        }
        for (std::size_t i = 1; i < symEntries.size(); ++i) {
            if (order == LegendOrder::CatalogSortOrder) {
                CHECK(symEntries[i - 1].sortOrder <= symEntries[i].sortOrder);
            } else if (order == LegendOrder::Alphabetical) {
                CHECK(toLowerAscii(symEntries[i - 1].label) <= toLowerAscii(symEntries[i].label));
            }
        }

        LegendSpec combSpec;
        combSpec.kind = LegendKind::Combined;
        combSpec.order = order;
        const auto combEntries = plotEngine->collectLegendEntries(project, combSpec);
        REQUIRE(!combEntries.empty());
        bool hasPipe = false;
        bool hasSymbol = false;
        for (const auto& entry : combEntries) {
            hasPipe = hasPipe || entry.isPipe;
            hasSymbol = hasSymbol || !entry.isPipe;
        }
        CHECK(hasPipe);
        CHECK(hasSymbol);
    }

    // 7. placePlotLayout with keepFills = true creates border, active area, title-block text,
    //    legend entries, and masking fills with zOrder < 0.
    tpl.keepFills = true;
    if (tpl.maskingFillsMm.empty()) {
        tpl.maskingFillsMm.push_back({300.0, 10.0, 110.0, 60.0});
    }
    tpl.titleBlockFields.push_back({
        "summary",
        "#TITL# | #CONA# | #MCOST#",
        {305.0, 15.0, 100.0, 10.0},
        3.5});

    const auto layoutRes = plotEngine->placePlotLayout(project, tpl, ctx, {0.0, 0.0}, true);
    REQUIRE(layoutRes.ok());
    CHECK(!layoutRes.value->createdEntityIds.empty());
    CHECK(!layoutRes.value->pipeLegendEntries.empty());
    CHECK(!layoutRes.value->symbolLegendEntries.empty());
    CHECK_NEAR(layoutRes.value->worldWidthM, a3Land.widthMm * 1e-3 * ctx.printScaleDenominator, 1e-4);
    CHECK_NEAR(layoutRes.value->worldHeightM, a3Land.heightMm * 1e-3 * ctx.printScaleDenominator, 1e-4);

    int borderOrAreaCount = 0;
    bool foundResolvedTitle = false;
    bool foundLegendText = false;
    bool foundMaskingFillBehind = false;

    for (EntityId id : layoutRes.value->createdEntityIds) {
        const auto* ent = project.findEntity(id);
        REQUIRE(ent != nullptr);
        const auto* geom = std::get_if<GeometricPrimitiveEntity>(ent);
        if (geom == nullptr) {
            continue;
        }
        if ((geom->kind == GeometricPrimitiveKind::Rectangle ||
             (geom->kind == GeometricPrimitiveKind::Polyline && geom->closed)) &&
            !geom->filled) {
            ++borderOrAreaCount;
        }
        if (geom->kind == GeometricPrimitiveKind::Fill && geom->filled && geom->zOrder < 0) {
            foundMaskingFillBehind = true;
        }
        if (geom->kind == GeometricPrimitiveKind::Text) {
            if (geom->text.find("AT-02 Turf") != std::string::npos &&
                geom->text.find("Acme Irrigation") != std::string::npos &&
                geom->text.find("#TITL#") == std::string::npos &&
                geom->text.find("#CONA#") == std::string::npos) {
                foundResolvedTitle = true;
            }
            for (const auto& entry : layoutRes.value->pipeLegendEntries) {
                if (!entry.label.empty() && geom->text.find(entry.label) != std::string::npos) {
                    foundLegendText = true;
                }
            }
            for (const auto& entry : layoutRes.value->symbolLegendEntries) {
                if (!entry.label.empty() && geom->text.find(entry.label) != std::string::npos) {
                    foundLegendText = true;
                }
            }
        }
    }

    CHECK(borderOrAreaCount >= 2);
    CHECK(foundResolvedTitle);
    CHECK(foundLegendText);
    CHECK(foundMaskingFillBehind);
}
