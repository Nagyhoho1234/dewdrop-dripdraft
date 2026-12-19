// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <algorithm>
#include <cmath>

#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

namespace {

bool containsId(const std::vector<EntityId>& ids, EntityId target) {
    return std::find(ids.begin(), ids.end(), target) != ids.end();
}

}  // namespace

TEST_CASE("SelectionFilter and ISelectionEngine window/crossing/lasso/adjoining/invert") {
    Project p = Project::createNew();
    auto sel = createSelectionEngine();

    auto lineIn = makeSingleLine({1.0, 1.0}, {4.0, 4.0}, "DRAWING");
    lineIn.color = {255, 0, 0, 255};
    lineIn.lineType = 2;
    lineIn.lineWidth = 1.5;
    const EntityId idIn = p.addEntity(lineIn);

    const EntityId idCross = p.addEntity(makeSingleLine({3.0, 3.0}, {12.0, 3.0}, "DRAWING"));
    const EntityId idChain1 = p.addEntity(makeSingleLine({20.0, 0.0}, {25.0, 0.0}, "DRAWING"));
    const EntityId idChain2 = p.addEntity(makeSingleLine({25.0, 0.0}, {25.0, 5.0}, "DRAWING"));
    const EntityId idFar = p.addEntity(makeSingleLine({50.0, 50.0}, {55.0, 50.0}, "DRAWING"));

    OutletEntity outlet;
    outlet.position = {2.0, 2.3};
    const EntityId idOutlet = p.addEntity(outlet);

    // Filter tests
    SelectionFilter fDraw;
    fDraw.group = EntityGroupFilter::Drawing;
    fDraw.color = ColorRgba{255, 0, 0, 255};
    fDraw.lineType = 2;
    fDraw.lineWidth = 1.5;
    CHECK(fDraw.matches(*p.findEntity(idIn)));
    CHECK(!fDraw.matches(*p.findEntity(idCross)));
    CHECK(!fDraw.matches(*p.findEntity(idOutlet)));

    SelectionFilter fHyd;
    fHyd.group = EntityGroupFilter::Hydraulic;
    CHECK(fHyd.matches(*p.findEntity(idOutlet)));
    CHECK(!fHyd.matches(*p.findEntity(idIn)));

    // HitTest sorted ascending by distance
    auto hits = sel->hitTest(p, {2.0, 2.25}, 1.0);
    REQUIRE(hits.size() >= 2);
    CHECK(hits.front().id == idOutlet);
    CHECK_NEAR(hits.front().distanceM, 0.05, 1e-9);
    CHECK(hits[1].id == idIn);

    // Window vs Crossing
    BoundingBox2D box{{0.0, 0.0}, {5.0, 5.0}, true};
    auto win = sel->selectWindow(p, box);
    CHECK(containsId(win, idIn));
    CHECK(containsId(win, idOutlet));
    CHECK(!containsId(win, idCross));

    auto cross = sel->selectCrossing(p, box);
    CHECK(containsId(cross, idIn));
    CHECK(containsId(cross, idOutlet));
    CHECK(containsId(cross, idCross));
    CHECK(!containsId(cross, idFar));

    // Lasso
    auto lasso = sel->selectLasso(p, {{0.0, 0.0}, {6.0, 0.0}, {6.0, 6.0}, {0.0, 6.0}});
    CHECK(containsId(lasso, idIn));
    CHECK(containsId(lasso, idCross));
    CHECK(!containsId(lasso, idFar));

    // Adjoining chain
    auto adj = sel->selectAdjoining(p, idChain1, 1e-4);
    CHECK_EQ(adj.size(), std::size_t{2});
    CHECK(containsId(adj, idChain1));
    CHECK(containsId(adj, idChain2));

    // SelectAll + InvertSelection
    auto all = sel->selectAll(p);
    CHECK_EQ(all.size(), std::size_t{6});
    auto inv = sel->invertSelection(p, {idIn, idOutlet});
    CHECK_EQ(inv.size(), std::size_t{4});
    CHECK(!containsId(inv, idIn));
    CHECK(!containsId(inv, idOutlet));
    CHECK(containsId(inv, idFar));
}

TEST_CASE("Rectangle resize in metric (3.5x3.5 m) and US (11.4x11.4 ft) produces exact vertices") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();

    const EntityId rectId = p.addEntity(makeRectangle2Point({0.0, 0.0}, {10.0, 10.0}));
    REQUIRE(editor->resizeRectangle(p, rectId, {Point2D{1.0, 2.0}, 3.5, 3.5}).ok());
    auto* r = std::get_if<GeometricPrimitiveEntity>(p.findEntityMutable(rectId));
    REQUIRE(r != nullptr);
    REQUIRE(r->points.size() == 4);
    CHECK_NEAR(r->points[0].x, 1.0, 1e-9);
    CHECK_NEAR(r->points[0].y, 2.0, 1e-9);
    CHECK_NEAR(r->points[2].x, 4.5, 1e-9);
    CHECK_NEAR(r->points[2].y, 5.5, 1e-9);

    const double wM = convertLength(11.4, LengthUnit::Foot, LengthUnit::Meter);
    REQUIRE(editor->resizeRectangle(p, rectId, {Point2D{0.0, 0.0}, wM, wM}).ok());
    auto b = computeEntityBounds(*p.findEntity(rectId));
    CHECK_NEAR(b.width(), wM, 1e-9);
    CHECK_NEAR(b.height(), wM, 1e-9);
}

TEST_CASE("Copy operations: radial 360 non-overlap, linear, array, mirror, offset") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();

    const EntityId lineId = p.addEntity(makeSingleLine({10.0, 0.0}, {12.0, 0.0}));

    // 360 deg radial copy with copies=4 yields 3 additional copies (4 total, no overlap!)
    auto radRes = editor->copyRadial(p, {lineId}, {0.0, 0.0}, 360.0, 4);
    REQUIRE(radRes.ok());
    CHECK_EQ(radRes.value->size(), std::size_t{3});
    const auto* r0 = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*radRes.value)[0]));
    REQUIRE(r0 != nullptr);
    CHECK_NEAR(r0->points[0].x, 0.0, 1e-9);
    CHECK_NEAR(r0->points[0].y, 10.0, 1e-9);

    // Linear copy
    auto linRes = editor->copyLinear(p, {lineId}, {0.0, 5.0}, 2);
    REQUIRE(linRes.ok());
    CHECK_EQ(linRes.value->size(), std::size_t{2});

    // Array copy (3x2 grid -> 5 additional copies)
    auto arrRes = editor->copyArray(p, {lineId}, 3, 2, 10.0, 10.0);
    REQUIRE(arrRes.ok());
    CHECK_EQ(arrRes.value->size(), std::size_t{5});

    // Mirror copy across Y axis
    auto mirRes = editor->copyMirror(p, {lineId}, {0.0, 0.0}, {0.0, 1.0}, true);
    REQUIRE(mirRes.ok());
    REQUIRE(mirRes.value->size() == 1);
    const auto* m = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*mirRes.value)[0]));
    REQUIRE(m != nullptr);
    CHECK_NEAR(m->points[0].x, -10.0, 1e-9);
    CHECK_NEAR(m->points[1].x, -12.0, 1e-9);

    // Offset line left by 2.0
    auto offRes = editor->copyOffset(p, lineId, 2.0, true);
    REQUIRE(offRes.ok());
    REQUIRE(offRes.value->size() == 1);
    const auto* off = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*offRes.value)[0]));
    REQUIRE(off != nullptr);
    CHECK_NEAR(off->points[0].y, 2.0, 1e-9);
    CHECK_NEAR(off->points[1].y, 2.0, 1e-9);

    // Offset circle
    const EntityId cid = p.addEntity(makeCircleCenterRadius({0.0, 0.0}, 5.0));
    auto offC = editor->copyOffset(p, cid, 1.5, true);
    REQUIRE(offC.ok());
    const auto* offCircle = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*offC.value)[0]));
    REQUIRE(offCircle != nullptr);
    CHECK_NEAR(offCircle->radiusA, 6.5, 1e-9);
}

TEST_CASE("Explode, break, trim, extend, changeType, deleteType, zOrder and hydraulic guards") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();

    // Hydraulic entities rejected by geometric-only ops
    HydraulicJunctionEntity j1; j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2; j2.position = {10.0, 0.0};
    const EntityId j1Id = p.addEntity(j1);
    const EntityId j2Id = p.addEntity(j2);
    PipeEntity pipe; pipe.startNodeId = j1Id; pipe.endNodeId = j2Id;
    const EntityId pipeId = p.addEntity(pipe);

    CHECK(!editor->moveVertex(p, pipeId, 0, {1.0, 1.0}).ok());
    CHECK(!editor->resizeEntity(p, pipeId, 2.0, 2.0, {0.0, 0.0}).ok());
    CHECK(!editor->explodeEntity(p, pipeId).ok());
    CHECK(!editor->breakSegment(p, pipeId, {5.0, 0.0}).ok());
    CHECK(!editor->copyLinear(p, {pipeId}, {1.0, 0.0}, 1).ok());
    CHECK(!editor->copyRadial(p, {pipeId}, {0.0, 0.0}, 90.0, 2).ok());
    CHECK(!editor->copyArray(p, {pipeId}, 2, 2, 1.0, 1.0).ok());
    CHECK(!editor->copyMirror(p, {pipeId}, {0.0, 0.0}, {0.0, 1.0}).ok());
    CHECK(!editor->copyOffset(p, pipeId, 1.0).ok());

    const EntityId cutter = p.addEntity(makeSingleLine({5.0, -5.0}, {5.0, 5.0}));
    CHECK(!editor->trimSegment(p, pipeId, cutter, {2.0, 0.0}).ok());
    CHECK(!editor->extendSegment(p, pipeId, cutter, true).ok());

    // Explode rectangle -> 4 SingleLine entities
    const EntityId rectId = p.addEntity(makeRectangle2Point({0.0, 0.0}, {4.0, 2.0}));
    auto exRes = editor->explodeEntity(p, rectId);
    REQUIRE(exRes.ok());
    CHECK_EQ(exRes.value->size(), std::size_t{4});
    CHECK(p.findEntity(rectId) == nullptr);

    // Break SingleLine
    const EntityId segId = p.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}));
    auto brRes = editor->breakSegment(p, segId, {4.0, 0.0});
    REQUIRE(brRes.ok());
    REQUIRE(brRes.value->size() == 2);
    const auto* part1 = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*brRes.value)[0]));
    const auto* part2 = std::get_if<GeometricPrimitiveEntity>(p.findEntity((*brRes.value)[1]));
    REQUIRE(part1 != nullptr && part2 != nullptr);
    CHECK_NEAR(part1->points[1].x, 4.0, 1e-9);
    CHECK_NEAR(part2->points[0].x, 4.0, 1e-9);

    // Trim SingleLine against cutter at x=5, keep left side
    const EntityId trimTarget = p.addEntity(makeSingleLine({0.0, 0.0}, {10.0, 0.0}));
    REQUIRE(editor->trimSegment(p, trimTarget, cutter, {2.0, 0.0}).ok());
    const auto* trimmed = std::get_if<GeometricPrimitiveEntity>(p.findEntity(trimTarget));
    REQUIRE(trimmed != nullptr);
    CHECK_NEAR(trimmed->points[0].x, 0.0, 1e-9);
    CHECK_NEAR(trimmed->points[1].x, 5.0, 1e-9);

    // Extend SingleLine to cutter at x=5
    const EntityId extTarget = p.addEntity(makeSingleLine({0.0, 1.0}, {2.0, 1.0}));
    REQUIRE(editor->extendSegment(p, extTarget, cutter, true).ok());
    const auto* extended = std::get_if<GeometricPrimitiveEntity>(p.findEntity(extTarget));
    REQUIRE(extended != nullptr);
    CHECK_NEAR(extended->points[1].x, 5.0, 1e-9);

    // zOrder bringToFront / sendToBack
    REQUIRE(editor->bringToFront(p, {trimTarget}).ok());
    REQUIRE(editor->sendToBack(p, {extTarget}).ok());
    CHECK(std::get<GeometricPrimitiveEntity>(*p.findEntity(trimTarget)).zOrder >
          std::get<GeometricPrimitiveEntity>(*p.findEntity(extTarget)).zOrder);

    // changeType & deleteType
    ChangeTypeMatchSpec match;
    match.geometricKind = GeometricPrimitiveKind::SingleLine;
    match.layerName = "DRAWING";
    ChangeTypeApplySpec apply;
    const ColorRgba green{0, 255, 0, 255};
    apply.color = green;
    auto chRes = editor->changeType(p, {trimTarget, extTarget}, match, apply);
    REQUIRE(chRes.ok());
    CHECK_EQ(*chRes.value, 2);
    CHECK(std::get<GeometricPrimitiveEntity>(*p.findEntity(trimTarget)).color == green);

    ChangeTypeMatchSpec delMatch;
    delMatch.color = ColorRgba{0, 255, 0, 255};
    auto delRes = editor->deleteType(p, {trimTarget, extTarget}, delMatch);
    REQUIRE(delRes.ok());
    CHECK_EQ(*delRes.value, 2);
    CHECK(p.findEntity(trimTarget) == nullptr);
}

TEST_CASE("Layer, LayerGroup and synced SavedView management") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();

    Layer userLayer{"USER_A", false, true, true, {10, 20, 30, 255}, 1, 1.0, {}};
    REQUIRE(editor->addUserLayer(p, userLayer).ok());
    CHECK(!editor->addUserLayer(p, userLayer).ok());  // duplicate rejected
    CHECK(!editor->addUserLayer(p, Layer{"", false, true, true, {}, 1, 1.0, {}}).ok());
    CHECK(!editor->addUserLayer(p, Layer{"PIPES", false, true, true, {}, 1, 1.0, {}}).ok());

    const EntityId lineId = p.addEntity(makeSingleLine({0, 0}, {5, 0}, "USER_A"));
    // Non-empty layer cannot be deleted
    CHECK(!editor->deleteUserLayer(p, "USER_A").ok());
    // Built-in layer cannot be renamed or deleted
    CHECK(!editor->renameUserLayer(p, "PIPES", "MY_PIPES").ok());
    CHECK(!editor->deleteUserLayer(p, "PIPES").ok());

    // Rename updates entity references
    REQUIRE(editor->renameUserLayer(p, "USER_A", "USER_B").ok());
    CHECK_EQ(getEntityBase(*p.findEntity(lineId)).layer, std::string("USER_B"));

    // LayerGroup & SavedView auto-sync by matching name
    REQUIRE(editor->saveLayerGroup(p, {"PlanView", {"DRAWING", "USER_B"}, true, {}}).ok());
    REQUIRE(editor->saveView(p, {"PlanView", {0, 0}, {50, 50}, std::nullopt, {}}).ok());
    auto viewRes = editor->applySavedView(p, "PlanView");
    REQUIRE(viewRes.ok());
    CHECK_EQ(viewRes.value->name, std::string("PlanView"));

    auto findShow = [&](const std::string& name) -> bool {
        for (const auto& l : p.layers) {
            if (l.name == name) return l.show;
        }
        return false;
    };
    CHECK(findShow("DRAWING"));
    CHECK(findShow("USER_B"));
    CHECK(!findShow("PIPES"));

    // Empty renamed layer can now be deleted
    REQUIRE(editor->deleteEntities(p, {lineId}).ok());
    REQUIRE(editor->deleteUserLayer(p, "USER_B").ok());
}

TEST_CASE("ProjectService multi-step Undo/Redo, dirty flag and Undelete") {
    auto svc = createProjectService();
    REQUIRE(svc->newProject().ok());
    CHECK(!svc->canUndo());
    CHECK(!svc->canRedo());
    CHECK(!svc->sessionState().dirty);

    EntityId lineId = kInvalidEntityId;
    REQUIRE(svc->applyMutation("Add Line", [&](Project& p) -> Status {
        lineId = p.addEntity(makeSingleLine({0, 0}, {10, 0}));
        return Status::success();
    }).ok());
    CHECK(svc->canUndo());
    CHECK(!svc->canRedo());
    CHECK_EQ(svc->undoLabel(), std::string("Add Line"));
    CHECK(svc->sessionState().dirty);
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{1});

    REQUIRE(svc->applyMutation("Delete Line", [&](Project& p) -> Status {
        auto editor = createGeometryEditor();
        return editor->deleteEntities(p, {lineId});
    }).ok());
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{0});
    CHECK_EQ(svc->undoLabel(), std::string("Delete Line"));

    // Undelete restores the deleted line via undoable mutation
    REQUIRE(svc->undelete().ok());
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{1});
    CHECK_EQ(svc->undoLabel(), std::string("Undelete"));
    CHECK(!svc->undelete().ok());  // nothing left to undelete

    // Multi-step undo all the way back to clean state
    REQUIRE(svc->undo().ok());  // undo Undelete
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{0});
    CHECK(svc->canRedo());
    CHECK_EQ(svc->redoLabel(), std::string("Undelete"));

    REQUIRE(svc->undo().ok());  // undo Delete Line
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{1});

    REQUIRE(svc->undo().ok());  // undo Add Line
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{0});
    CHECK(!svc->sessionState().dirty);
    CHECK(!svc->canUndo());

    // Redo clears on new mutation
    REQUIRE(svc->redo().ok());
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{1});
    REQUIRE(svc->applyMutation("Add Circle", [](Project& p) -> Status {
        p.addEntity(makeCircleCenterRadius({5, 5}, 2.0));
        return Status::success();
    }).ok());
    CHECK(!svc->canRedo());
    CHECK_EQ(svc->currentProject().entities.size(), std::size_t{2});

    // newProject resets stacks
    REQUIRE(svc->newProject().ok());
    CHECK(!svc->canUndo());
    CHECK(!svc->canRedo());
    CHECK(!svc->undelete().ok());
}

TEST_CASE("ProjectService undo stack enforces 200-step max cap and 256 MiB budget with 5-step minimum (FH-P2-08)") {
    auto svc = createProjectService();

    // 1. Small project: 205 mutations cap at 200 undo steps.
    for (int i = 0; i < 205; ++i) {
        REQUIRE(svc->applyMutation("Step " + std::to_string(i), [i](Project& p) -> Status {
            p.metadata.projectName = "P" + std::to_string(i);
            return Status::success();
        }).ok());
    }
    int smallUndos = 0;
    while (svc->canUndo()) {
        REQUIRE(svc->undo().ok());
        ++smallUndos;
    }
    CHECK_EQ(smallUndos, 200);

    // 2. Large project (~60 MiB per snapshot): 8 mutations exceed 256 MiB budget,
    // so oldest snapshots are evicted while retaining at least 5 undo steps.
    REQUIRE(svc->newProject().ok());
    constexpr std::size_t kLargeBlobBytes = 60u * 1024u * 1024u;
    REQUIRE(svc->applyMutation("Seed Large", [kLargeBlobBytes](Project& p) -> Status {
        p.persistedUiSettingsJson.assign(kLargeBlobBytes, 'x');
        return Status::success();
    }).ok());
    for (int i = 0; i < 7; ++i) {
        REQUIRE(svc->applyMutation("Large " + std::to_string(i), [i](Project& p) -> Status {
            p.metadata.projectName = "L" + std::to_string(i);
            return Status::success();
        }).ok());
    }
    int largeUndos = 0;
    while (svc->canUndo()) {
        REQUIRE(svc->undo().ok());
        ++largeUndos;
    }
    CHECK(largeUndos >= 5);
    CHECK(largeUndos < 8);
}

TEST_CASE("moveEntities deletes AUTO_LABEL on stretched pipes and preserves on rigidly moved pipes") {
    auto editor = createGeometryEditor();
    Project proj = Project::createNew(UnitPreset::Metric);

    HydraulicJunctionEntity j1;
    j1.position = {0.0, 0.0};
    HydraulicJunctionEntity j2;
    j2.position = {10.0, 0.0};
    const EntityId j1Id = proj.addEntity(j1);
    const EntityId j2Id = proj.addEntity(j2);

    PipeEntity pipe;
    pipe.startNodeId = j1Id;
    pipe.endNodeId = j2Id;
    const EntityId pipeId = proj.addEntity(pipe);

    GeometricPrimitiveEntity lbl;
    lbl.kind = GeometricPrimitiveKind::Text;
    lbl.styleName = "AUTO_LABEL";
    lbl.points = {{5.0, 0.5}};
    lbl.text = "25mm 10.0m";
    lbl.base.userAttributes = "AUTO_LABEL;TARGET=" + std::to_string(pipeId) + ";ORIG=5.0,0.5";
    const EntityId lblId = proj.addEntity(lbl);

    // Rigid move (both endpoints via pipe move) preserves auto-label.
    REQUIRE(editor->moveEntities(proj, {pipeId}, {1.0, 2.0}).ok());
    CHECK(proj.findEntity(lblId) != nullptr);

    // Stretching move (one endpoint only) deletes auto-label.
    REQUIRE(editor->moveEntities(proj, {j2Id}, {3.0, 0.0}).ok());
    CHECK(proj.findEntity(lblId) == nullptr);
}

TEST_CASE("explodeEntity supports Dimension and Symbol primitives") {
    auto editor = createGeometryEditor();
    Project proj = Project::createNew(UnitPreset::Metric);

    GeometricPrimitiveEntity dim;
    dim.kind = GeometricPrimitiveKind::Dimension;
    dim.points = {{0.0, 0.0}, {5.0, 0.0}, {5.0, 2.0}};
    dim.text = "5.00m";
    const EntityId dimId = proj.addEntity(dim);

    const auto dimExpl = editor->explodeEntity(proj, dimId);
    REQUIRE(dimExpl.ok());
    CHECK(proj.findEntity(dimId) == nullptr);
    CHECK_EQ(dimExpl.value->size(), std::size_t{3});  // 2 segments + 1 text

    GeometricPrimitiveEntity sym;
    sym.kind = GeometricPrimitiveKind::Symbol;
    sym.points = {{10.0, 10.0}};
    sym.radiusA = 1.0;
    sym.radiusB = 2.0;
    const EntityId symId = proj.addEntity(sym);

    const auto symExpl = editor->explodeEntity(proj, symId);
    REQUIRE(symExpl.ok());
    CHECK(proj.findEntity(symId) == nullptr);
    CHECK_EQ(symExpl.value->size(), std::size_t{4});  // 4 box edges
}

// ---------------- WP7 review fixes ----------------

TEST_CASE("WP7: copies of tapes attached to a node are rejected (REQ-CMD-011); free tapes copy") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();
    HydraulicJunctionEntity j; j.position = {0.0, 0.0};
    const EntityId jId = p.addEntity(j);
    TapeEntity attached; attached.startNodeId = jId; attached.vertices = {{0.0, 0.0}, {10.0, 0.0}};
    const EntityId tAttached = p.addEntity(attached);
    TapeEntity freeTape; freeTape.vertices = {{0.0, 5.0}, {10.0, 5.0}};
    const EntityId tFree = p.addEntity(freeTape);
    const std::size_t before = p.entities.size();

    CHECK(!editor->copyLinear(p, {tAttached}, {0.0, 3.0}, 1).ok());
    CHECK(!editor->copyRadial(p, {tAttached}, {0.0, 0.0}, 90.0, 2).ok());
    CHECK(!editor->copyArray(p, {tAttached}, 2, 2, 1.0, 1.0).ok());
    CHECK(!editor->copyMirror(p, {tAttached}, {0.0, 0.0}, {1.0, 0.0}, true).ok());
    CHECK(!editor->copyMirror(p, {tAttached}, {0.0, 0.0}, {1.0, 0.0}, false).ok());
    CHECK_EQ(p.entities.size(), before);
    CHECK_NEAR(std::get<TapeEntity>(*p.findEntity(tAttached)).vertices[0].y, 0.0, 1e-12);

    auto ok = editor->copyLinear(p, {tFree}, {0.0, 3.0}, 1);
    REQUIRE(ok.ok());
    const auto& copy = std::get<TapeEntity>(*p.findEntity((*ok.value)[0]));
    CHECK_EQ(copy.startNodeId, kInvalidEntityId);
    CHECK_NEAR(copy.vertices[0].y, 8.0, 1e-12);
}

TEST_CASE("WP7: moving a node drags the first vertex of tapes starting there; moving a tape drags its node") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();
    HydraulicJunctionEntity j; j.position = {0.0, 0.0};
    const EntityId jId = p.addEntity(j);
    TapeEntity t; t.startNodeId = jId; t.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 4.0}};
    const EntityId tId = p.addEntity(t);

    // Move only the junction by (1, 2): tape inlet follows, the rest of the tape stays.
    REQUIRE(editor->moveEntities(p, {jId}, {1.0, 2.0}).ok());
    const auto* jn = std::get_if<HydraulicJunctionEntity>(p.findEntity(jId));
    REQUIRE(jn != nullptr);
    CHECK_NEAR(jn->position.x, 1.0, 1e-12);
    CHECK_NEAR(jn->position.y, 2.0, 1e-12);
    const auto& t1 = std::get<TapeEntity>(*p.findEntity(tId));
    CHECK_NEAR(t1.vertices[0].x, 1.0, 1e-12);
    CHECK_NEAR(t1.vertices[0].y, 2.0, 1e-12);
    CHECK_NEAR(t1.vertices[1].x, 10.0, 1e-12);
    CHECK_NEAR(t1.vertices[2].y, 4.0, 1e-12);

    // Move the whole tape by (5, 0): all vertices move, and so does its feed node (no detachment).
    REQUIRE(editor->moveEntities(p, {tId}, {5.0, 0.0}).ok());
    const auto& t2 = std::get<TapeEntity>(*p.findEntity(tId));
    CHECK_NEAR(t2.vertices[0].x, 6.0, 1e-12);
    CHECK_NEAR(t2.vertices[1].x, 15.0, 1e-12);
    CHECK_NEAR(t2.vertices[2].x, 15.0, 1e-12);
    CHECK_NEAR(std::get<HydraulicJunctionEntity>(*p.findEntity(jId)).position.x, 6.0, 1e-12);
    CHECK_NEAR(t2.vertices[0].y, 2.0, 1e-12);
    CHECK_NEAR(std::get<HydraulicJunctionEntity>(*p.findEntity(jId)).position.y, 2.0, 1e-12);
}

TEST_CASE("WP7: raster mirror places the mirrored rectangle on the far side of the axis") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();
    RasterImageEntity r;
    r.origin = {1.0, 1.0};
    r.widthM = 4.0;
    r.heightM = 2.0;
    const EntityId id = p.addEntity(r);
    // Mirror about the X axis (y = 0): rect [1,5] x [1,3] -> [1,5] x [-3,-1].
    auto res = editor->copyMirror(p, {id}, {0.0, 0.0}, {1.0, 0.0}, true);
    REQUIRE(res.ok());
    const auto& m = std::get<RasterImageEntity>(*p.findEntity((*res.value)[0]));
    CHECK_NEAR(m.origin.x, 1.0, 1e-9);
    CHECK_NEAR(m.origin.y, -3.0, 1e-9);   // lower-left corner of the mirrored rectangle
    CHECK_NEAR(m.rotationDeg, 0.0, 1e-9);
    CHECK(m.flipVertical);

    // Rotated 90 deg: rect spans x in [-2,0], y in [0,4]; mirrored about the X axis it must
    // span y in [-4,0]. New frame: rotation 270, local x -> (0,-1), local y -> (1,0).
    RasterImageEntity r2;
    r2.origin = {0.0, 0.0};
    r2.widthM = 4.0;
    r2.heightM = 2.0;
    r2.rotationDeg = 90.0;
    const EntityId id2 = p.addEntity(r2);
    auto res2 = editor->copyMirror(p, {id2}, {0.0, 0.0}, {1.0, 0.0}, true);
    REQUIRE(res2.ok());
    const auto& m2 = std::get<RasterImageEntity>(*p.findEntity((*res2.value)[0]));
    CHECK_NEAR(m2.origin.x, -2.0, 1e-9);
    CHECK_NEAR(m2.origin.y, 0.0, 1e-9);
    CHECK_NEAR(m2.rotationDeg, 270.0, 1e-9);
    CHECK(m2.flipVertical);
}

TEST_CASE("WP7: crossing and lasso selection do not pick a circle that merely encloses the box") {
    Project p = Project::createNew();
    auto sel = createSelectionEngine();
    const EntityId big = p.addEntity(makeCircleCenterRadius({0.0, 0.0}, 100.0));
    const EntityId small = p.addEntity(makeCircleCenterRadius({0.0, 0.0}, 1.0));
    BoundingBox2D box{{-5.0, -5.0}, {5.0, 5.0}, true};
    const auto cross = sel->selectCrossing(p, box);
    CHECK(!containsId(cross, big));   // box strictly inside the big circle, no crossing
    CHECK(containsId(cross, small));  // small circle lies inside the box
    const auto lasso = sel->selectLasso(p, {{-5.0, -5.0}, {5.0, -5.0}, {5.0, 5.0}, {-5.0, 5.0}});
    CHECK(!containsId(lasso, big));
    CHECK(containsId(lasso, small));
    // A box that really crosses the big circle still selects it.
    BoundingBox2D edge{{95.0, -5.0}, {105.0, 5.0}, true};
    CHECK(containsId(sel->selectCrossing(p, edge), big));
    CHECK(containsId(sel->selectLasso(p, {{95.0, -5.0}, {105.0, -5.0}, {105.0, 5.0}, {95.0, 5.0}}), big));
}

TEST_CASE("WP7: resizeEntity with a negative scale reflects arc and ellipse angles") {
    Project p = Project::createNew();
    auto editor = createGeometryEditor();
    // Quarter arc, centre (0,0), R=1, from 0 deg through +90 deg.
    const EntityId arcId = p.addEntity(makeArcCenterStartEnd({0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}));
    REQUIRE(editor->resizeEntity(p, arcId, -1.0, 1.0, {0.0, 0.0}).ok());
    const auto& a = std::get<GeometricPrimitiveEntity>(*p.findEntity(arcId));
    // Reflected about the Y axis: now from 180 deg sweeping -90 deg (to 90 deg).
    CHECK_NEAR(a.startAngleDeg, 180.0, 1e-9);
    CHECK_NEAR(a.includedAngleDeg, -90.0, 1e-9);
    CHECK_NEAR(a.radiusA, 1.0, 1e-12);

    const EntityId elId = p.addEntity(makeEllipse({0.0, 0.0}, 4.0, 2.0, 30.0));
    REQUIRE(editor->resizeEntity(p, elId, 1.0, -1.0, {0.0, 0.0}).ok());
    CHECK_NEAR(std::get<GeometricPrimitiveEntity>(*p.findEntity(elId)).rotationDeg, 330.0, 1e-9);
    const EntityId el2 = p.addEntity(makeEllipse({0.0, 0.0}, 4.0, 2.0, 30.0));
    REQUIRE(editor->resizeEntity(p, el2, -1.0, 1.0, {0.0, 0.0}).ok());
    CHECK_NEAR(std::get<GeometricPrimitiveEntity>(*p.findEntity(el2)).rotationDeg, 150.0, 1e-9);
}

// ---------------------------------------------------------------------------
// R1 (2026-12-19 final review): Rotate / Move Vertex keep tapes attached (mirror Move).
// ---------------------------------------------------------------------------
namespace {

struct R1TapeFixture {
    Project p = Project::createNew();
    EntityId j0 = kInvalidEntityId;    // (0,0)
    EntityId j = kInvalidEntityId;     // (10,0), feeds the tapes
    EntityId pipe = kInvalidEntityId;  // j0 - j
    EntityId label = kInvalidEntityId; // AUTO_LABEL on the pipe
    EntityId tape = kInvalidEntityId;  // (10,0) -> (10,5)
    EntityId tape2 = kInvalidEntityId; // (10,0) -> (15,0)

    R1TapeFixture() {
        HydraulicJunctionEntity a; a.position = {0.0, 0.0};
        HydraulicJunctionEntity b; b.position = {10.0, 0.0};
        j0 = p.addEntity(a);
        j = p.addEntity(b);
        PipeEntity pe; pe.startNodeId = j0; pe.endNodeId = j;
        pipe = p.addEntity(pe);
        GeometricPrimitiveEntity lbl;
        lbl.kind = GeometricPrimitiveKind::Text;
        lbl.styleName = "AUTO_LABEL";
        lbl.points = {{5.0, 0.5}};
        lbl.text = "x";
        lbl.base.userAttributes = "AUTO_LABEL;TARGET=" + std::to_string(pipe) + ";ORIG=5.0,0.5";
        label = p.addEntity(lbl);
        TapeEntity t; t.startNodeId = j; t.vertices = {{10.0, 0.0}, {10.0, 5.0}};
        tape = p.addEntity(t);
        TapeEntity t2; t2.startNodeId = j; t2.vertices = {{10.0, 0.0}, {15.0, 0.0}};
        tape2 = p.addEntity(t2);
    }
    [[nodiscard]] Point2D jPos() const {
        return std::get<HydraulicJunctionEntity>(*p.findEntity(j)).position;
    }
    [[nodiscard]] const TapeEntity& t(EntityId id) const {
        return std::get<TapeEntity>(*p.findEntity(id));
    }
};

}  // namespace

TEST_CASE("R1 rotating a tape feed junction drags the tapes' inlet vertex") {
    R1TapeFixture f;
    auto editor = createGeometryEditor();
    // 90 deg CCW about the origin: (10,0) -> (0,10).
    REQUIRE(editor->rotateEntities(f.p, {f.j}, {0.0, 0.0}, 90.0).ok());
    CHECK_NEAR(f.jPos().x, 0.0, 1e-9);
    CHECK_NEAR(f.jPos().y, 10.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[0].x, 0.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[0].y, 10.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[1].x, 10.0, 1e-12);  // rest of the tape stays
    CHECK_NEAR(f.t(f.tape).vertices[1].y, 5.0, 1e-12);
    CHECK_NEAR(f.t(f.tape2).vertices[0].y, 10.0, 1e-9);
    CHECK_NEAR(f.t(f.tape2).vertices[1].x, 15.0, 1e-12);
    // The pipe j0-j was stretched (only j rotated): its auto-label goes, as with Move.
    CHECK(f.p.findEntity(f.label) == nullptr);
}

TEST_CASE("R1 rotating a tape drags its feed node") {
    R1TapeFixture f;
    auto editor = createGeometryEditor();
    // 90 deg CCW about the origin: (10,0)->(0,10), (10,5)->(-5,10); the feed node must follow.
    REQUIRE(editor->rotateEntities(f.p, {f.tape}, {0.0, 0.0}, 90.0).ok());
    CHECK_NEAR(f.t(f.tape).vertices[0].x, 0.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[0].y, 10.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[1].x, -5.0, 1e-9);
    CHECK_NEAR(f.t(f.tape).vertices[1].y, 10.0, 1e-9);
    CHECK_NEAR(f.jPos().x, 0.0, 1e-9);
    CHECK_NEAR(f.jPos().y, 10.0, 1e-9);
    // The other tape fed by the same node keeps its inlet on the node.
    CHECK_NEAR(f.t(f.tape2).vertices[0].x, 0.0, 1e-9);
    CHECK_NEAR(f.t(f.tape2).vertices[0].y, 10.0, 1e-9);
    CHECK_NEAR(f.t(f.tape2).vertices[1].x, 15.0, 1e-12);
}

TEST_CASE("R1 moving tape vertex 0 moves the feed node (inlet stays attached)") {
    R1TapeFixture f;
    auto editor = createGeometryEditor();
    REQUIRE(editor->moveVertex(f.p, f.tape, 0, {12.0, 1.0}).ok());
    CHECK_NEAR(f.jPos().x, 12.0, 1e-12);
    CHECK_NEAR(f.jPos().y, 1.0, 1e-12);
    CHECK_NEAR(f.t(f.tape).vertices[0].x, 12.0, 1e-12);
    CHECK_NEAR(f.t(f.tape).vertices[0].y, 1.0, 1e-12);
    CHECK_NEAR(f.t(f.tape).vertices[1].y, 5.0, 1e-12);
    CHECK_NEAR(f.t(f.tape2).vertices[0].x, 12.0, 1e-12);
    CHECK_NEAR(f.t(f.tape2).vertices[0].y, 1.0, 1e-12);
    CHECK_NEAR(f.t(f.tape2).vertices[1].x, 15.0, 1e-12);
    CHECK(f.p.findEntity(f.label) == nullptr);  // pipe stretched

    // Other vertices still move alone.
    REQUIRE(editor->moveVertex(f.p, f.tape, 1, {20.0, 20.0}).ok());
    CHECK_NEAR(f.t(f.tape).vertices[1].x, 20.0, 1e-12);
    CHECK_NEAR(f.jPos().x, 12.0, 1e-12);

    // A free tape (no feed node) just moves its vertex.
    TapeEntity free; free.vertices = {{50.0, 0.0}, {60.0, 0.0}};
    const EntityId freeId = f.p.addEntity(free);
    REQUIRE(editor->moveVertex(f.p, freeId, 0, {51.0, 1.0}).ok());
    CHECK_NEAR(f.t(freeId).vertices[0].x, 51.0, 1e-12);
    CHECK_NEAR(f.jPos().x, 12.0, 1e-12);
}
