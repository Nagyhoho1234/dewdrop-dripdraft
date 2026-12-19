#include <algorithm>
#include <vector>
#include <cmath>
#include <locale>
#include <string>

#include "irrigation/contracts/labeling.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

Project makeLabelTestProject() {
    Project proj = Project::createNew(UnitPreset::Metric);

    // Pipe catalog items
    PipeCatalogItem p25;
    p25.base.id = "P-PVC-25";
    p25.base.description = "PVC 25mm";
    p25.base.label = "PVC25";
    p25.pipeType = "PVC";
    p25.nominalDiameterMm = 25.0;
    p25.actualDiameterMm = 22.0;
    p25.roughnessC = 150.0;
    p25.allowablePressureM = 100.0;
    proj.catalog.pipes.push_back(p25);

    PipeCatalogItem p50;
    p50.base.id = "P-PVC-50";
    p50.base.description = "PVC 50mm";
    p50.base.label = "PVC50";
    p50.pipeType = "PVC";
    p50.nominalDiameterMm = 50.0;
    p50.actualDiameterMm = 45.0;
    p50.roughnessC = 150.0;
    p50.allowablePressureM = 100.0;
    proj.catalog.pipes.push_back(p50);

    PipeFittingMatchEntry match;
    match.pipeType = "PVC";
    match.rollLengthM = 10.0;
    proj.catalog.pipeFittingMatches.push_back(match);

    ValveCatalogItem v25;
    v25.base.id = "V-25";
    v25.base.description = "Solenoid 25mm";
    v25.base.label = "SV25";
    v25.inlet.nominalDiameterMm = 25.0;
    v25.outlet.nominalDiameterMm = 25.0;
    v25.minFlowM3h = 0.5;
    v25.maxFlowM3h = 10.0;
    proj.catalog.valves.push_back(v25);

    OutletCatalogItem outCat;
    outCat.base.id = "OUT-1";
    outCat.base.description = "Popup Spray";
    outCat.base.label = "PS1";
    outCat.arcType = OutletArcType::Fixed;
    outCat.inlet.nominalDiameterMm = 15.0;
    proj.catalog.outlets.push_back(outCat);

    NozzleCatalogItem noz;
    noz.base.id = "NZ-1";
    noz.base.description = "10F Nozzle";
    noz.minPressureM = 15.0;
    noz.maxPressureM = 35.0;
    proj.catalog.nozzles.push_back(noz);

    OutletConnectorCatalogItem riser;
    riser.base.id = "RS-1";
    riser.heightAboveGroundM = -0.35;
    proj.catalog.outletConnectors.push_back(riser);

    return proj;
}

}  // namespace

TEST_CASE("Labeling roundToStep handles positive, zero, and negative values") {
    CHECK_NEAR(roundToStep(1.23, 0.0), 1.23, 1e-9);
    CHECK_NEAR(roundToStep(1.23, -0.5), 1.23, 1e-9);
    CHECK_NEAR(roundToStep(1.24, 0.1), 1.2, 1e-9);
    CHECK_NEAR(roundToStep(1.25, 0.1), 1.3, 1e-9);  // half away from zero
    CHECK_NEAR(roundToStep(-1.25, 0.1), -1.3, 1e-9);
    CHECK_NEAR(roundToStep(12.3, 5.0), 10.0, 1e-9);
    CHECK_NEAR(roundToStep(12.5, 5.0), 15.0, 1e-9);
}

TEST_CASE("LabelSettings createDefaults enables core entity rules") {
    const auto defaults = LabelSettings::createDefaults();
    CHECK(defaults.rules.size() == 6);
    CHECK(defaults.combinePipeLabels);
    CHECK(defaults.checkLabelLength);

    auto hasTapeDisabled = [&]() {
        for (const auto& r : defaults.rules) {
            if (r.targetType == EntityType::Tape && !r.enabled && !r.templateText.empty() &&
                r.layer == builtInLayerName(BuiltInLayerId::Annotations)) {
                return true;
            }
        }
        return false;
    };
    CHECK(hasTapeDisabled());

    auto hasRule = [&](EntityType t) {
        for (const auto& r : defaults.rules) {
            if (r.targetType == t && r.enabled && !r.templateText.empty() &&
                r.layer == builtInLayerName(BuiltInLayerId::Annotations)) {
                return true;
            }
        }
        return false;
    };
    CHECK(hasRule(EntityType::Pipe));
    CHECK(hasRule(EntityType::ControlValve));
    CHECK(hasRule(EntityType::Outlet));
    CHECK(hasRule(EntityType::WaterSupply));
    CHECK(hasRule(EntityType::HydraulicJunction));
}

TEST_CASE("Label template evaluates keywords, rounding modifiers, and defers arithmetic") {
    Project proj = makeLabelTestProject();

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    j1.elevationM = 10.0;
    j1.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity j2;
    j2.position = {12.34, 0.0};
    j2.elevationM = 13.0;
    j2.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    pipe.catalogPipeId = "P-PVC-25";
    pipe.base.userAttributes = "line1;line2;ZONE=North;DEPTH=0.6";
    PipeHydraulicResult hy;
    hy.flowLs = 1.5;
    hy.velocityMs = 1.25;
    hy.headlossM = 0.85;
    hy.startPressureM = 30.0;
    hy.endPressureM = 28.0;
    hy.elevationChangeM = 3.0;
    hy.length2dM = 12.34;
    hy.length3dM = 12.70;
    pipe.hydraulicResult = hy;
    const EntityId pipeId = proj.addEntity(pipe);

    CHECK(evaluateEntityLabelTemplate("#DIA1##DIAUNIT#", proj, pipeId) == "25mm");
    CHECK(evaluateEntityLabelTemplate("#DIA2##DIAUNIT#", proj, pipeId) == "22mm");
    CHECK(evaluateEntityLabelTemplate("#DESC#", proj, pipeId) == "PVC 25mm");
    CHECK(evaluateEntityLabelTemplate("#LABEL#", proj, pipeId) == "PVC25");
    CHECK(evaluateEntityLabelTemplate("#TYPE#", proj, pipeId) == "PVC");
    CHECK(evaluateEntityLabelTemplate("#UID#", proj, pipeId) == std::to_string(pipeId));
    CHECK(evaluateEntityLabelTemplate("#LENGTH;0.1##LENUNIT#", proj, pipeId) == "12.3m");
    CHECK(evaluateEntityLabelTemplate("#LENGTH3D;0.1##LENUNIT#", proj, pipeId) == "12.7m");
    CHECK(evaluateEntityLabelTemplate("#ROLLS;0.1#", proj, pipeId) == "1.2");
    CHECK(evaluateEntityLabelTemplate("#ROLLS3D;1#", proj, pipeId) == "1");
    CHECK(evaluateEntityLabelTemplate("#HY_HL;0.1##PRESSUNIT#", proj, pipeId) == "0.9m");
    CHECK(evaluateEntityLabelTemplate("#HY_PRESS;0.1##PRESSUNIT#", proj, pipeId) == "29.0m");
    CHECK(evaluateEntityLabelTemplate("#HY_MIN_P;0.1#", proj, pipeId) == "28.0");
    CHECK(evaluateEntityLabelTemplate("#HY_MAX_P;0.1#", proj, pipeId) == "30.0");
    CHECK(evaluateEntityLabelTemplate("#HY_ELVCHG;0.1#", proj, pipeId) == "3.0");
    CHECK(evaluateEntityLabelTemplate("#HY_ELVPCHG;0.1#", proj, pipeId) == "3.0");
    CHECK(evaluateEntityLabelTemplate("#VELUNIT#", proj, pipeId) == "m/s");
    CHECK(evaluateEntityLabelTemplate("#HY_MAX_V;0.01##VELUNIT#", proj, pipeId) == "1.25m/s");
    CHECK(evaluateEntityLabelTemplate("#HY_MIN_V;0.01##VELUNIT#", proj, pipeId) == "1.25m/s");
    CHECK(evaluateEntityLabelTemplate("#DEPTH;0.1##DEPTHUNIT#", proj, pipeId) == "0.6m");
    CHECK(evaluateEntityLabelTemplate("#ELEV;0.01##ELEVUNIT#", proj, j2Id) == "13.00m");
    CHECK(evaluateEntityLabelTemplate("#USER1#", proj, pipeId) == "line1");
    CHECK(evaluateEntityLabelTemplate("#USER2#", proj, pipeId) == "line2");
    CHECK(evaluateEntityLabelTemplate("#USER<ZONE>#", proj, pipeId) == "North");
    CHECK(evaluateEntityLabelTemplate("#USERZONE#", proj, pipeId) == "North");
    CHECK(evaluateEntityLabelTemplate("#USER#", proj, pipeId) == "line1;line2;ZONE=North;DEPTH=0.6");

    // M11 (reopened DEC-13): Arithmetic label expressions evaluate offset in
    // display units before optional ;step rounding.
    CHECK(evaluateEntityLabelTemplate("L=#LENGTH+1#", proj, pipeId) == "L=13.34");
    CHECK(evaluateEntityLabelTemplate("P=#HY_PRESS-2#", proj, pipeId) == "P=27");
    CHECK(evaluateEntityLabelTemplate("E=#ELEV+0.5;0.1#", proj, j2Id) == "E=13.5");
    // Invalid, unknown, or non-numeric arithmetic tokens remain unexpanded.
    CHECK(evaluateEntityLabelTemplate("U=#UNKNOWN+1#", proj, pipeId) == "U=#UNKNOWN+1#");
    CHECK(evaluateEntityLabelTemplate("N=#NAME+1#", proj, pipeId) == "N=#NAME+1#");
    CHECK(evaluateEntityLabelTemplate("M=#LENGTH+abc#", proj, pipeId) == "M=#LENGTH+abc#");

    // DesignReport overrides for zone/outlet keywords.
    ControlValveEntity cv;
    cv.position = {0.0, 0.0};
    cv.catalogValveId = "V-25";
    cv.zoneName = "Front Lawn";
    const EntityId cvId = proj.addEntity(cv);

    OutletEntity out;
    out.position = {5.0, 0.0};
    out.catalogOutletId = "OUT-1";
    out.linkedNozzleId = "NZ-1";
    out.riserId = "RS-1";
    out.targetPressureM = 20.0;
    out.flowLh = 360.0;
    const EntityId outId = proj.addEntity(out);

    HydraulicDesignReport report;
    ZoneDesignSummary zs;
    zs.controlValveId = cvId;
    zs.totalFlowLs = 0.5;
    zs.valveHeadlossM = 1.2;
    zs.presentValveDownstreamPressureM = 25.0;
    zs.minActualOutletPressureM = 21.0;
    zs.maxActualOutletPressureM = 24.0;
    zs.minAllowableOutletPressureM = 18.0;
    zs.maxAllowableOutletPressureM = 26.0;
    OutletHydraulicResult oRes;
    oRes.outletId = outId;
    oRes.actualPressureM = 22.5;
    oRes.nominalFlowLh = 720.0;
    oRes.minAllowablePressureM = 19.0;
    oRes.maxAllowablePressureM = 25.0;
    zs.outletResults.push_back(oRes);
    report.zones.push_back(zs);

    CHECK(evaluateEntityLabelTemplate("#NAME#", proj, cvId, &report) == "Front Lawn");
    CHECK(evaluateEntityLabelTemplate("#HY_MIN_P;0.1#", proj, cvId, &report) == "21.0");
    CHECK(evaluateEntityLabelTemplate("#HY_MAX_P;0.1#", proj, cvId, &report) == "24.0");
    CHECK(evaluateEntityLabelTemplate("#HY_MIN_PABS;0.1#", proj, cvId, &report) == "18.0");
    CHECK(evaluateEntityLabelTemplate("#HY_MAX_PABS;0.1#", proj, cvId, &report) == "26.0");
    CHECK(evaluateEntityLabelTemplate("#HY_PRESS;0.1##PRESSUNIT#", proj, outId, &report) == "22.5m");
    CHECK(evaluateEntityLabelTemplate("#DEPTH;0.01##DEPTHUNIT#", proj, outId, &report) == "0.35m");
}

TEST_CASE("Labeling engine combines collinear pipes and scales short pipe labels") {
    Project proj = makeLabelTestProject();
    auto engine = createLabelingEngine();

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity j2;
    j2.position = {10.0, 0.0};
    const EntityId j2Id = proj.addEntity(j2);

    HydraulicJunctionEntity j3;
    j3.position = {20.0, 0.0};
    const EntityId j3Id = proj.addEntity(j3);

    HydraulicJunctionEntity j4;
    j4.position = {20.5, 0.0};  // Very short segment (0.5 m)
    const EntityId j4Id = proj.addEntity(j4);

    PipeEntity p1;
    p1.startNodeId = j1Id;
    p1.endNodeId = j2Id;
    p1.catalogPipeId = "P-PVC-25";
    proj.addEntity(p1);

    PipeEntity p2;
    p2.startNodeId = j2Id;
    p2.endNodeId = j3Id;
    p2.catalogPipeId = "P-PVC-25";
    proj.addEntity(p2);

    // Different catalog pipe on short segment so it is NOT combined with p1+p2
    PipeEntity pShort;
    pShort.startNodeId = j3Id;
    pShort.endNodeId = j4Id;
    pShort.catalogPipeId = "P-PVC-50";
    proj.addEntity(pShort);

    LabelSettings settings;
    settings.combinePipeLabels = true;
    settings.combineAngleToleranceDeg = 5.0;
    settings.checkLabelLength = true;
    settings.rules.push_back(LabelRule{
        EntityType::Pipe,
        true,
        "#DIA1##DIAUNIT# #LENGTH;0.1##LENUNIT#",
        "ANNOTATIONS",
        0.5,
        ColorRgba{10, 20, 30, 255},
        true,
        true});

    const auto res = engine->createLabels(proj, settings);
    CHECK(res.ok());
    CHECK(res.value->combinedPipeGroups == 1);
    CHECK(res.value->labelsCreated == 2);

    bool foundCombined = false;
    bool foundScaledShort = false;
    for (EntityId lid : res.value->labelEntityIds) {
        const auto* geo = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(lid));
        CHECK(geo != nullptr);
        CHECK(geo->kind == GeometricPrimitiveKind::Text);
        CHECK(geo->styleName == "AUTO_LABEL");
        CHECK(geo->filled);
        CHECK(geo->lineType == 1);
        if (geo->text == "25mm 20.0m") {
            foundCombined = true;
            CHECK_NEAR(geo->points.front().x, 10.0, 1e-6);
        } else if (geo->text == "50mm 0.5m") {
            foundScaledShort = true;
            CHECK(geo->textHeightM < 0.5);
        }
    }
    CHECK(foundCombined);
    CHECK(foundScaledShort);
}

TEST_CASE("Labeling updateLabels preserves user-moved labels beyond moveToleranceM") {
    Project proj = makeLabelTestProject();
    auto engine = createLabelingEngine();

    ControlValveEntity cv;
    cv.position = {0.0, 0.0};
    cv.catalogValveId = "V-25";
    cv.zoneName = "Zone Old";
    const EntityId cvId = proj.addEntity(cv);

    LabelSettings settings;
    settings.moveToleranceM = 0.5;
    settings.rules.push_back(LabelRule{
        EntityType::ControlValve, true, "#NAME#", "ANNOTATIONS", 0.25});

    const auto created = engine->createLabels(proj, settings);
    CHECK(created.ok());
    CHECK(created.value->labelsCreated == 1);
    const EntityId labelId = created.value->labelEntityIds.front();

    // Move the label beyond moveToleranceM.
    auto* lbl = std::get_if<GeometricPrimitiveEntity>(proj.findEntityMutable(labelId));
    CHECK(lbl != nullptr);
    lbl->points = {Point2D{5.0, 3.0}};

    // Update target entity name.
    auto* cvMut = std::get_if<ControlValveEntity>(proj.findEntityMutable(cvId));
    cvMut->zoneName = "Zone New";
    cvMut->position = {1.0, 1.0};

    const auto updated = engine->updateLabels(proj, settings);
    CHECK(updated.ok());
    CHECK(updated.value->labelsUpdated == 1);
    CHECK(updated.value->labelsPreservedByMoveTolerance == 1);

    const auto* lblAfter = std::get_if<GeometricPrimitiveEntity>(proj.findEntity(labelId));
    CHECK(lblAfter->text == "Zone New");
    CHECK_NEAR(lblAfter->points.front().x, 5.0, 1e-6);
    CHECK_NEAR(lblAfter->points.front().y, 3.0, 1e-6);
}

TEST_CASE("createPipeReductions emits reducer symbol and is idempotent") {
    Project proj = makeLabelTestProject();
    auto engine = createLabelingEngine();

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity jMid;
    jMid.position = {10.0, 0.0};
    const EntityId jMidId = proj.addEntity(jMid);

    HydraulicJunctionEntity j2;
    j2.position = {20.0, 0.0};
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity pLarge;
    pLarge.startNodeId = j1Id;
    pLarge.endNodeId = jMidId;
    pLarge.catalogPipeId = "P-PVC-50";
    proj.addEntity(pLarge);

    PipeEntity pSmall;
    pSmall.startNodeId = jMidId;
    pSmall.endNodeId = j2Id;
    pSmall.catalogPipeId = "P-PVC-25";
    proj.addEntity(pSmall);

    const auto first = engine->createPipeReductions(proj, "HYDRAULIC_LABELS");
    CHECK(first.ok());
    CHECK(first.value->reductionsCreated == 1);

    const auto* sym =
        std::get_if<GeometricPrimitiveEntity>(proj.findEntity(first.value->createdEntityIds.front()));
    CHECK(sym != nullptr);
    CHECK(sym->kind == GeometricPrimitiveKind::Symbol);
    CHECK(sym->styleName == "PIPE_REDUCTION");
    CHECK(sym->text == "50x25");
    CHECK(sym->base.layer == "HYDRAULIC_LABELS");
    // METHODS_AND_ALGORITHMS.md §11 #3: offset along the smaller-diameter pipe (+X from x=10).
    CHECK(sym->points.front().x > 10.0 && sym->points.front().x < 15.0);
    CHECK_NEAR(sym->points.front().y, 0.0, 1e-6);
    CHECK_NEAR(sym->rotationDeg, 0.0, 1e-6);

    // Calling again is idempotent.
    const auto second = engine->createPipeReductions(proj, "HYDRAULIC_LABELS");
    CHECK(second.ok());
    CHECK(second.value->reductionsCreated == 0);
}

TEST_CASE("Labeling supports bracketed keyword arithmetic, pre-round offsets, and WireEntity length (FH-P3-05)") {
    Project proj = makeLabelTestProject();

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    j1.elevationM = 10.0;
    j1.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j1Id = proj.addEntity(j1);

    HydraulicJunctionEntity j2;
    j2.position = {1.2344, 0.0};
    j2.elevationM = 10.0;
    j2.elevationUserSet = true;  // hand-entered (D-R2-1)
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    pipe.catalogPipeId = "P-PVC-25";
    pipe.base.userAttributes = "DEPTH=0.25";
    const EntityId pipeId = proj.addEntity(pipe);

    // Offset applied BEFORE 3-dp rounding:
    // 1.2344 + 0.0004 = 1.2348 -> rounds to 1.235 (rounding first would yield 1.2344 -> 1.234).
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+0.0004#", proj, pipeId), std::string("1.235"));

    // Bracketed keyword arithmetic: #KEYWORD-[#OTHER#]# and #KEYWORD+[#OTHER#]#.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#]#", proj, pipeId), std::string("0.984"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+[#DEPTH#]#", proj, pipeId), std::string("1.484"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#];0.1#", proj, pipeId), std::string("1.0"));
    CHECK_EQ(evaluateEntityLabelTemplate("#ELEV-[#DEPTH#]#", proj, pipeId), std::string("9.75"));

    // Missing/unknown/non-numeric bracketed keyword stays unexpanded.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#NO_SUCH#]#", proj, pipeId),
             std::string("#LENGTH-[#NO_SUCH#]#"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#NAME#]#", proj, pipeId),
             std::string("#LENGTH-[#NAME#]#"));

    // WireEntity #LENGTH# computed from endpoint geometry (3-4-5 triangle -> 5).
    ControllerEntity ctrl;
    ctrl.position = {0.0, 0.0};
    const EntityId ctrlId = proj.addEntity(ctrl);
    LightEntity light;
    light.position = {3.0, 4.0};
    const EntityId lightId = proj.addEntity(light);
    WireEntity wire;
    wire.startNodeId = ctrlId;
    wire.endNodeId = lightId;
    const EntityId wireId = proj.addEntity(wire);
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1##LENUNIT#", proj, wireId),
             std::string("5.0m"));
}

TEST_CASE("Labeling formatting and parsing are locale-independent under decimal-comma locale (FH-RT-01, FH-P2-17)") {
    struct ScopedLocale {
        std::locale saved;
        ScopedLocale() : saved(std::locale::global(std::locale::classic())) {
            std::locale::global(saved);
            for (const char* name : {"de_DE.UTF-8", "de-DE", "German_Germany.1252", "de_DE"}) {
                try {
                    std::locale::global(std::locale(name));
                    break;
                } catch (const std::runtime_error&) {
                }
            }
        }
        ~ScopedLocale() { std::locale::global(saved); }
    } guard;

    Project proj = makeLabelTestProject();
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);
    HydraulicJunctionEntity j2;
    j2.position = {12.5, 0.0};
    const EntityId j2Id = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    pipe.catalogPipeId = "P-PVC-25";
    pipe.base.userAttributes = "DEPTH=0.75";
    const EntityId pipeId = proj.addEntity(pipe);

    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1#", proj, pipeId), std::string("12.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#]#", proj, pipeId), std::string("11.75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+1.25#", proj, pipeId), std::string("13.75"));
}

TEST_CASE("Labeling: #ACTFLOW# resolves on a single pipe and equals #HY_FLOW#") {
    Project proj = Project::createNew(UnitPreset::Metric);
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {10.0, 0.0};
    const EntityId a = proj.addEntity(j1);
    const EntityId b = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = a;
    pipe.endNodeId = b;
    PipeHydraulicResult hy;
    hy.flowLs = 1.5;
    pipe.hydraulicResult = hy;
    const EntityId pipeId = proj.addEntity(pipe);
    const std::string act = evaluateEntityLabelTemplate("#ACTFLOW;0.01#", proj, pipeId);
    CHECK(!act.empty());
    CHECK(act != "#ACTFLOW;0.01#");
    CHECK(act == evaluateEntityLabelTemplate("#HY_FLOW;0.01#", proj, pipeId));
}

TEST_CASE("Labeling: 7-operator arithmetic, div/mod-by-zero safety, and lengthAllowance (§11 #1-2)") {
    Project proj = Project::createNew(UnitPreset::Metric);
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {10.0, 0.0};
    const EntityId a = proj.addEntity(j1);
    const EntityId b = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = a;
    pipe.endNodeId = b;
    pipe.base.userAttributes = "DEPTH=4";
    const EntityId pipeId = proj.addEntity(pipe);

    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*2#", proj, pipeId), std::string("20"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH/4#", proj, pipeId), std::string("2.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH^2#", proj, pipeId), std::string("100"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH|14#", proj, pipeId), std::string("4"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH%3#", proj, pipeId), std::string("1"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH/[#DEPTH#]#", proj, pipeId), std::string("2.5"));
    // Division/modulo by zero left unexpanded safely.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH/0#", proj, pipeId), std::string("#LENGTH/0#"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH%0#", proj, pipeId), std::string("#LENGTH%0#"));

    // Verify default lengthAllowance is 0.9.
    const LabelSettings defaults = LabelSettings::createDefaults();
    CHECK_NEAR(defaults.lengthAllowance, 0.9, 1e-9);
}
// ---------------- WP6 regression tests ----------------

namespace {

Project makeStraightPipeProject(double lengthM, EntityId& pipeIdOut,
                                const std::string& userAttrs = {}) {
    Project proj = Project::createNew(UnitPreset::Metric);
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {lengthM, 0.0};
    const EntityId a = proj.addEntity(j1);
    const EntityId b = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = a;
    pipe.endNodeId = b;
    pipe.base.userAttributes = userAttrs;
    pipeIdOut = proj.addEntity(pipe);
    return proj;
}

}  // namespace

TEST_CASE("WP6 label rounding: half-way goes away from zero (0.35 step 0.1 -> 0.4)") {
    CHECK_NEAR(roundToStep(0.35, 0.1), 0.4, 1e-12);
    CHECK_NEAR(roundToStep(-0.35, 0.1), -0.4, 1e-12);
    CHECK_NEAR(roundToStep(2.675, 0.01), 2.68, 1e-12);
    EntityId pid = 0;
    Project proj = makeStraightPipeProject(0.35, pid);
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1#", proj, pid), std::string("0.4"));
}

TEST_CASE("WP6 label arithmetic: unbracketed signed/exponent operands and both modifier orders") {
    EntityId pid = 0;
    Project proj = makeStraightPipeProject(12.5, pid, "W=2.5;ZONE=North");
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*1e-3#", proj, pid), std::string("0.013"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+-5#", proj, pid), std::string("7.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH--5#", proj, pid), std::string("17.5"));
    // Spec order: #KW;step<op><operand>#  (step applied to the result).
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1+5#", proj, pid), std::string("17.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;1*2#", proj, pid), std::string("25"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.001+[10]#", proj, pid), std::string("22.500"));
    // Legacy order still works.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+5;1#", proj, pid), std::string("18"));
    // Garbage stays literal.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;abc+5#", proj, pid),
             std::string("#LENGTH;abc+5#"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+5+3#", proj, pid),
             std::string("#LENGTH+5+3#"));
}

TEST_CASE("WP6 label arithmetic: USER<TAG> / USERTAG as left operand") {
    EntityId pid = 0;
    Project proj = makeStraightPipeProject(12.5, pid, "W=2.5;ZONE=North");
    CHECK_EQ(evaluateEntityLabelTemplate("#USER<W>*2#", proj, pid), std::string("5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#USERW+1#", proj, pid), std::string("3.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#USER<W>+[#LENGTH#]#", proj, pid), std::string("15"));
    // Non-numeric tag: no arithmetic is applied (whole text is looked up as a tag,
    // which does not exist -> empty, as before); plain tag still resolves.
    CHECK_EQ(evaluateEntityLabelTemplate("#USER<ZONE>+1#", proj, pid), std::string());
    CHECK_EQ(evaluateEntityLabelTemplate("#USER<ZONE>#", proj, pid), std::string("North"));
}

TEST_CASE("WP6 combined labels: arithmetic cannot bypass **** for hydraulic keywords") {
    Project proj = makeLabelTestProject();
    HydraulicJunctionEntity j;
    j.position = {0.0, 0.0};
    const EntityId j1 = proj.addEntity(j);
    j.position = {10.0, 0.0};
    const EntityId j2 = proj.addEntity(j);
    j.position = {20.0, 0.0};
    const EntityId j3 = proj.addEntity(j);
    PipeEntity p;
    p.catalogPipeId = "P-PVC-25";
    PipeHydraulicResult hy;
    hy.flowLs = 1.5;
    p.hydraulicResult = hy;
    p.startNodeId = j1;
    p.endNodeId = j2;
    proj.addEntity(p);
    p.startNodeId = j2;
    p.endNodeId = j3;
    proj.addEntity(p);

    LabelSettings settings;
    settings.combinePipeLabels = true;
    settings.checkLabelLength = false;
    settings.rules.push_back(LabelRule{EntityType::Pipe, true,
                                       "#HY_FLOW#|#HY_FLOW*2#|#HY_FLOW;0.1+1#|#LENGTH+[#HY_FLOW#]#|#LENGTH*2#",
                                       "ANNOTATIONS", 0.25});
    auto engine = createLabelingEngine();
    const auto res = engine->createLabels(proj, settings);
    REQUIRE(res.ok());
    REQUIRE(res.value->labelsCreated == 1);
    const auto* lbl =
        std::get_if<GeometricPrimitiveEntity>(proj.findEntity(res.value->labelEntityIds.front()));
    REQUIRE(lbl != nullptr);
    CHECK_EQ(lbl->text, std::string("****|****|****|****|40"));
}

namespace {

// Chain of 10 m pipes with successive directions `anglesDeg`; pipes are inserted
// in `insertOrder` so entity ids differ in relation to the geometric order.
std::vector<std::string> combinedTexts(const std::vector<double>& anglesDeg,
                                       const std::vector<int>& insertOrder, double tolDeg) {
    Project proj = Project::createNew(UnitPreset::Metric);
    PipeCatalogItem cat;
    cat.base.id = "P-X";
    cat.nominalDiameterMm = 25.0;
    proj.catalog.pipes.push_back(cat);
    std::vector<EntityId> nodes;
    Point2D pos{0.0, 0.0};
    HydraulicJunctionEntity j;
    j.position = pos;
    nodes.push_back(proj.addEntity(j));
    for (double a : anglesDeg) {
        const double r = a * 3.14159265358979323846 / 180.0;
        pos = {pos.x + 10.0 * std::cos(r), pos.y + 10.0 * std::sin(r)};
        j.position = pos;
        nodes.push_back(proj.addEntity(j));
    }
    for (int k : insertOrder) {
        PipeEntity p;
        p.catalogPipeId = "P-X";
        p.startNodeId = nodes[static_cast<std::size_t>(k)];
        p.endNodeId = nodes[static_cast<std::size_t>(k) + 1];
        proj.addEntity(p);
    }
    LabelSettings settings;
    settings.combinePipeLabels = true;
    settings.combineAngleToleranceDeg = tolDeg;
    settings.checkLabelLength = false;
    settings.rules.push_back(
        LabelRule{EntityType::Pipe, true, "#LENGTH;0.1#", "ANNOTATIONS", 0.25});
    auto engine = createLabelingEngine();
    const auto res = engine->createLabels(proj, settings);
    std::vector<std::string> out;
    for (EntityId id : res.value->labelEntityIds) {
        out.push_back(std::get<GeometricPrimitiveEntity>(*proj.findEntity(id)).text);
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

TEST_CASE("WP6 Combine Pipe Labels: no tolerance accumulation, seed-order independent, strict <") {
    // 0 / 4 / 8 degrees, tolerance 5: the 8-degree pipe is 8 > 5 from the run's reference.
    const std::vector<std::string> expected = {"10.0", "20.0"};
    CHECK(combinedTexts({0.0, 4.0, 8.0}, {0, 1, 2}, 5.0) == expected);
    CHECK(combinedTexts({0.0, 4.0, 8.0}, {1, 0, 2}, 5.0) == expected);
    CHECK(combinedTexts({0.0, 4.0, 8.0}, {2, 1, 0}, 5.0) == expected);
    // All within tolerance of the reference: one label.
    CHECK(combinedTexts({0.0, 3.0, 2.0}, {1, 2, 0}, 5.0) == std::vector<std::string>{"30.0"});
    // Deflection exactly at tolerance does not merge (strict <): 0 then 45 with tol 45.
    CHECK(combinedTexts({0.0, 45.0}, {0, 1}, 45.0) ==
          std::vector<std::string>({"10.0", "10.0"}));
}

TEST_CASE("WP6 updateLabels honours lengthAllowance when rescaling pipe label height") {
    EntityId pid = 0;
    Project proj = makeStraightPipeProject(2.0, pid);
    LabelSettings settings;
    settings.checkLabelLength = true;
    settings.lengthAllowance = 0.5;
    settings.rules.push_back(
        LabelRule{EntityType::Pipe, true, "#LENGTH;0.1##LENUNIT#", "ANNOTATIONS", 0.5});
    auto engine = createLabelingEngine();
    const auto created = engine->createLabels(proj, settings);
    REQUIRE(created.ok());
    const EntityId lid = created.value->labelEntityIds.front();
    const double h0 = std::get<GeometricPrimitiveEntity>(*proj.findEntity(lid)).textHeightM;
    // "2.0m": width 4*0.5*0.6 = 1.2 m > 0.5*2 = 1.0 m -> scaled to 0.5*1.0/1.2.
    CHECK_NEAR(h0, 0.5 * 1.0 / 1.2, 1e-9);
    const auto updated = engine->updateLabels(proj, settings);
    REQUIRE(updated.ok());
    const double h1 = std::get<GeometricPrimitiveEntity>(*proj.findEntity(lid)).textHeightM;
    CHECK_NEAR(h1, h0, 1e-9);
}

TEST_CASE("WP6 createPipeReductions: short middle pipe keeps both reducer symbols") {
    Project proj = makeLabelTestProject();
    auto engine = createLabelingEngine();
    HydraulicJunctionEntity j;
    j.position = {0.0, 0.0};
    const EntityId a = proj.addEntity(j);
    j.position = {10.0, 0.0};
    const EntityId b = proj.addEntity(j);
    j.position = {11.0, 0.0};  // 1 m middle pipe
    const EntityId c = proj.addEntity(j);
    j.position = {21.0, 0.0};
    const EntityId d = proj.addEntity(j);
    PipeEntity p;
    p.catalogPipeId = "P-PVC-50";
    p.startNodeId = a;
    p.endNodeId = b;
    proj.addEntity(p);
    p.catalogPipeId = "P-PVC-25";
    p.startNodeId = b;
    p.endNodeId = c;
    proj.addEntity(p);
    p.catalogPipeId = "P-PVC-50";
    p.startNodeId = c;
    p.endNodeId = d;
    proj.addEntity(p);

    const auto res = engine->createPipeReductions(proj, "HYDRAULIC_LABELS");
    REQUIRE(res.ok());
    CHECK_EQ(res.value->reductionsCreated, 2);
    const auto again = engine->createPipeReductions(proj, "HYDRAULIC_LABELS");
    CHECK_EQ(again.value->reductionsCreated, 0);
}

TEST_CASE("Labeling: decimal-comma display separator in label text and template operands") {
    struct FormatGuard {
        DisplayNumberFormat saved = displayNumberFormat();
        FormatGuard() { setDisplayNumberFormat(makeDisplayNumberFormat(',')); }
        ~FormatGuard() { setDisplayNumberFormat(saved); }
    } guard;

    Project proj = makeLabelTestProject();
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);
    HydraulicJunctionEntity j2;
    j2.position = {12.5, 0.0};
    const EntityId j2Id = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    pipe.catalogPipeId = "P-PVC-25";
    pipe.base.userAttributes = "DEPTH=0.75";
    const EntityId pipeId = proj.addEntity(pipe);

    // Output uses the display separator.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0,1#", proj, pipeId), std::string("12,5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1#", proj, pipeId), std::string("12,5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH#", proj, pipeId), std::string("12,5"));
    // Operands accept ',' as well as '.'.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*1,5#", proj, pipeId), std::string("18,75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*1.5#", proj, pipeId), std::string("18,75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+[0,25]#", proj, pipeId), std::string("12,75"));
    // Spec order: step first, then the operator and operand.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0,1*1,5#", proj, pipeId), std::string("18,8"));
    // Bracketed keyword operand with step.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#];0,01#", proj, pipeId),
             std::string("11,75"));
    // Stored label metadata stays machine-format ('.').
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0,5#", proj, pipeId), std::string("12,5"));
}

namespace {
struct LabelFormatGuard {
    DisplayNumberFormat saved = displayNumberFormat();
    explicit LabelFormatGuard(char sep) { setDisplayNumberFormat(makeDisplayNumberFormat(sep)); }
    ~LabelFormatGuard() { setDisplayNumberFormat(saved); }
};

// Pipe of 12.5 m with the given user attributes.
struct PortablePipe {
    Project proj = makeLabelTestProject();
    EntityId pipeId = 0;
    explicit PortablePipe(const std::string& attrs) {
        HydraulicJunctionEntity j1;
        j1.position = {0.0, 0.0};
        const EntityId j1Id = proj.addEntity(j1);
        HydraulicJunctionEntity j2;
        j2.position = {12.5, 0.0};
        const EntityId j2Id = proj.addEntity(j2);
        PipeEntity pipe;
        pipe.startNodeId = j1Id;
        pipe.endNodeId = j2Id;
        pipe.catalogPipeId = "P-PVC-25";
        pipe.base.userAttributes = attrs;
        pipeId = proj.addEntity(pipe);
    }
};
}  // namespace

TEST_CASE("Labeling: templates and numeric tags are portable across display locales (decimal comma authored, '.' display)") {
    LabelFormatGuard g('.');
    PortablePipe p("DEPTH=0,75;W=0,5");
    // Operands, ;step and DEPTH/USER values with ',' parse under a '.' display format.
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*1,5#", p.proj, p.pipeId), std::string("18.75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH+[0,25]#", p.proj, p.pipeId), std::string("12.75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0,1*1,5#", p.proj, p.pipeId), std::string("18.8"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0,5#", p.proj, p.pipeId), std::string("12.5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#]#", p.proj, p.pipeId), std::string("11.75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#DEPTH;0.01##DEPTHUNIT#", p.proj, p.pipeId), std::string("0.75m"));
    CHECK_EQ(evaluateEntityLabelTemplate("#USERW*2#", p.proj, p.pipeId), std::string("1"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#USERW#]#", p.proj, p.pipeId), std::string("12"));
}

TEST_CASE("Labeling: templates and numeric tags are portable across display locales ('.' authored, decimal-comma display)") {
    LabelFormatGuard g(',');
    PortablePipe p("DEPTH=0.75;W=0.5");
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH*1.5#", p.proj, p.pipeId), std::string("18,75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.1*1.5#", p.proj, p.pipeId), std::string("18,8"));
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#]#", p.proj, p.pipeId), std::string("11,75"));
    CHECK_EQ(evaluateEntityLabelTemplate("#USERW*2#", p.proj, p.pipeId), std::string("1"));
    // Comma-authored tags too.
    PortablePipe q("DEPTH=0,75");
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH-[#DEPTH#]#", q.proj, q.pipeId), std::string("11,75"));
}

TEST_CASE("Labeling: roundToStep epsilon is capped for large quotients") {
    CHECK_NEAR(roundToStep(500000000.4, 1.0), 500000000.0, 1e-6);
    CHECK_NEAR(roundToStep(-500000000.4, 1.0), -500000000.0, 1e-6);
    CHECK_NEAR(roundToStep(0.35, 0.1), 0.4, 1e-12);  // half-way nudge still works
    CHECK_NEAR(roundToStep(2.5, 1.0), 3.0, 1e-12);

    LabelFormatGuard g('.');
    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {1234.5678, 0.0};
    Project proj = makeLabelTestProject();
    const EntityId a = proj.addEntity(j1);
    const EntityId b = proj.addEntity(j2);
    PipeEntity pipe;
    pipe.startNodeId = a;
    pipe.endNodeId = b;
    pipe.catalogPipeId = "P-PVC-25";
    const EntityId pipeId = proj.addEntity(pipe);
    CHECK_EQ(evaluateEntityLabelTemplate("#LENGTH;0.000001#", proj, pipeId), std::string("1234.567800"));
}

TEST_CASE("Labeling: exact USER tag name wins over arithmetic") {
    LabelFormatGuard g('.');
    PortablePipe p("A=3;A-B=5");
    CHECK_EQ(evaluateEntityLabelTemplate("#USERA-B#", p.proj, p.pipeId), std::string("5"));
    CHECK_EQ(evaluateEntityLabelTemplate("#USERA#", p.proj, p.pipeId), std::string("3"));
    // Without a tag "B" the tag "A" minus 2 is still arithmetic.
    CHECK_EQ(evaluateEntityLabelTemplate("#USERA-2#", p.proj, p.pipeId), std::string("1"));
}
