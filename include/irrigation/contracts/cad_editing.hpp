// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class EntityGroupFilter {
    Drawing,
    Hydraulic,
    Electrical
};

struct SelectionFilter {
    std::optional<std::string> layerName;
    std::optional<ColorRgba> color;
    std::optional<int> lineType;
    std::optional<double> lineWidth;
    std::optional<EntityType> entityType;
    std::optional<GeometricPrimitiveKind> geometricKind;
    std::optional<EntityGroupFilter> group;

    [[nodiscard]] bool isActive() const noexcept {
        return layerName.has_value() || color.has_value() || lineType.has_value() ||
               lineWidth.has_value() || entityType.has_value() ||
               geometricKind.has_value() || group.has_value();
    }

    [[nodiscard]] bool matches(const EntityVariant& entity) const;
};

struct SelectionHit {
    EntityId id = kInvalidEntityId;
    double distanceM = 0.0;
};

class ISelectionEngine {
public:
    virtual ~ISelectionEngine() = default;

    [[nodiscard]] virtual std::vector<SelectionHit> hitTest(
        const Project& project,
        const Point2D& point,
        double toleranceM,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectWindow(
        const Project& project,
        const BoundingBox2D& box,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectCrossing(
        const Project& project,
        const BoundingBox2D& box,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectLasso(
        const Project& project,
        const std::vector<Point2D>& polygon,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectAdjoining(
        const Project& project,
        EntityId seedId,
        double toleranceM = 1e-4,
        const SelectionFilter& filter = {}) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> selectAll(
        const Project& project,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;

    [[nodiscard]] virtual std::vector<EntityId> invertSelection(
        const Project& project,
        const std::vector<EntityId>& current,
        const SelectionFilter& filter = {},
        bool visibleLayersOnly = true) const = 0;
};

struct RectangleResizeParams {
    std::optional<Point2D> lowerLeft;
    double widthM = 0.0;
    double heightM = 0.0;
};

struct ChangeTypeMatchSpec {
    std::optional<std::string> layerName;
    std::optional<ColorRgba> color;
    std::optional<int> lineType;
    std::optional<double> lineWidth;
    std::optional<GeometricPrimitiveKind> geometricKind;
};

struct ChangeTypeApplySpec {
    std::optional<std::string> layerName;
    std::optional<ColorRgba> color;
    std::optional<int> lineType;
    std::optional<double> lineWidth;
};

class IGeometryEditor {
public:
    virtual ~IGeometryEditor() = default;

    // Entity modification operations (geometric-only ops reject hydraulic entities).
    virtual Status deleteEntities(Project& project, const std::vector<EntityId>& ids) const = 0;
    virtual Status moveEntities(Project& project, const std::vector<EntityId>& ids, const Point2D& delta) const = 0;
    virtual Status moveVertex(Project& project, EntityId id, std::size_t vertexIndex, const Point2D& newPosition) const = 0;
    virtual Status resizeRectangle(Project& project, EntityId rectId, const RectangleResizeParams& params) const = 0;
    virtual Status resizeEntity(Project& project, EntityId id, double scaleX, double scaleY, const Point2D& anchor) const = 0;
    virtual Status rotateEntities(Project& project, const std::vector<EntityId>& ids, const Point2D& pivot, double angleDeg) const = 0;

    virtual Result<std::vector<EntityId>> copyLinear(Project& project, const std::vector<EntityId>& ids, const Point2D& step, int copies) const = 0;
    // Suppresses overlapping final copy when total span is a multiple of 360 deg (REQ-CMD-011).
    virtual Result<std::vector<EntityId>> copyRadial(Project& project, const std::vector<EntityId>& ids, const Point2D& center, double spanAngleDeg, int copies) const = 0;
    virtual Result<std::vector<EntityId>> copyArray(Project& project, const std::vector<EntityId>& ids, int cols, int rows, double dx, double dy) const = 0;
    virtual Result<std::vector<EntityId>> copyMirror(Project& project, const std::vector<EntityId>& ids, const Point2D& axisA, const Point2D& axisB, bool keepOriginal = true) const = 0;
    virtual Result<std::vector<EntityId>> copyOffset(Project& project, EntityId id, double distanceM, bool leftSide = true) const = 0;

    virtual Result<std::vector<EntityId>> explodeEntity(Project& project, EntityId id) const = 0;
    virtual Result<std::vector<EntityId>> breakSegment(Project& project, EntityId id, const Point2D& breakPoint) const = 0;
    virtual Status trimSegment(Project& project, EntityId targetId, EntityId cuttingEdgeId, const Point2D& keepSideHint) const = 0;
    virtual Status extendSegment(Project& project, EntityId targetId, EntityId boundaryId, bool extendEnd = true) const = 0;

    virtual Status bringToFront(Project& project, const std::vector<EntityId>& ids) const = 0;
    virtual Status sendToBack(Project& project, const std::vector<EntityId>& ids) const = 0;

    virtual Result<int> changeType(Project& project, const std::vector<EntityId>& candidates, const ChangeTypeMatchSpec& match, const ChangeTypeApplySpec& apply) const = 0;
    virtual Result<int> deleteType(Project& project, const std::vector<EntityId>& candidates, const ChangeTypeMatchSpec& match) const = 0;

    // Layer, LayerGroup & SavedView management (REQ-DOM-004).
    virtual Status addUserLayer(Project& project, const Layer& layer) const = 0;
    virtual Status renameUserLayer(Project& project, const std::string& oldName, const std::string& newName) const = 0;
    virtual Status deleteUserLayer(Project& project, const std::string& name) const = 0;
    virtual Status setLayerProperties(Project& project, const Layer& layer) const = 0;
    virtual Status saveLayerGroup(Project& project, const LayerGroup& group) const = 0;
    virtual Status applyLayerGroup(Project& project, const std::string& groupName) const = 0;
    virtual Status saveView(Project& project, const SavedView& view) const = 0;
    virtual Result<SavedView> applySavedView(Project& project, const std::string& viewName) const = 0;
};

[[nodiscard]] std::unique_ptr<ISelectionEngine> createSelectionEngine();
[[nodiscard]] std::unique_ptr<IGeometryEditor> createGeometryEditor();

}  // namespace irrigation::core
