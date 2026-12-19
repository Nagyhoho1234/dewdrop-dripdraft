// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/validation.hpp"

namespace irrigation::core {

// Terrain elevation sampling result (DEC-08).
struct ElevationSampleResult {
    std::optional<double> elevationM;
    bool isFlatDefault = false;
    bool exactFeatureMatch = false;
    bool outsideSupportedDomain = false;
    std::string warningMessage;
    // Problems of the terrain triangulation the sample was taken from (vertices or
    // contour segments it could not honour). Empty for every valid input.
    std::vector<Diagnostic> triangulationDiagnostics;
};

struct ConvertToElevationsParams {
    double simplificationToleranceM = 0.5;
    int maxSolverSegments = 4000;
    double defaultHeightM = 0.0;
    bool replaceSourceGeometry = true;
};

struct ConvertToElevationsResult {
    std::vector<EntityId> createdContourIds;
    std::vector<EntityId> createdSpotHeightIds;
    int originalSegmentCount = 0;
    int simplifiedSegmentCount = 0;
    bool exceededSegmentCapWarning = false;
    std::string warningMessage;
};

struct NodeElevationUpdateSummary {
    int interpolatedCount = 0;
    int unknownOutsideDomainCount = 0;
    int userSetKeptCount = 0;  // hand-entered junction elevations left untouched (D-R2-1)
    bool isFlatProject = false;
    std::vector<Diagnostic> diagnostics;
};

// Read-only view of the terrain triangulation built from a project's contours and
// spot heights (QA, diagnostics and tests). Indices refer to `vertices`, which are
// the merged elevation features in world coordinates.
struct TerrainTriangulationSnapshot {
    std::vector<Point3D> vertices;
    std::vector<std::array<int, 3>> triangles;  // counter-clockwise
    std::vector<std::pair<int, int>> constraintEdges;
    // Vertices / constraint segments the triangulation could not honour (each one also
    // reported in `diagnostics`). Empty for every valid input.
    std::vector<int> uninsertedVertices;
    std::vector<std::pair<int, int>> unrecoveredConstraintEdges;
    std::vector<Diagnostic> diagnostics;
    // Vertices inserted by the split-and-flip fallback instead of the Bowyer-Watson
    // cavity (QA only; 0 for every input the exact predicates handle directly).
    int fallbackInsertionCount = 0;
};

[[nodiscard]] TerrainTriangulationSnapshot buildTerrainTriangulationSnapshot(const Project& project);

// Test hooks (QA only, never used by the application): they let tests reach
// triangulation code paths that valid input never takes.
struct TerrainTinTestOptions {
    // Insert every vertex through the split-and-flip fallback instead of the
    // Bowyer-Watson cavity.
    bool forceFallbackInsertion = false;
    // Hand the raw contour segments to constraint recovery without splitting them at
    // crossings or at vertices lying on them.
    bool skipConstraintSplitting = false;
};

[[nodiscard]] TerrainTriangulationSnapshot buildTerrainTriangulationSnapshot(
    const Project& project,
    const TerrainTinTestOptions& testOptions);

// Pure geometry utilities.
[[nodiscard]] std::vector<Point2D> simplifyPolylineDouglasPeucker(
    const std::vector<Point2D>& points,
    double toleranceM);

[[nodiscard]] double computePipe3DLengthM(
    const Point2D& a,
    double zA,
    const Point2D& b,
    double zB);

// Constrained Delaunay / TIN terrain engine (REQ-DOM-039, REQ-CALC-003, DEC-08).
// Flat projects (no contours/spot heights) default to Z = 0 without blocking hydraulics.
// Outside the supported triangulation domain, returns std::nullopt with an explicit warning
// (never silently clamps to nearest elevation).
class ITerrainEngine {
public:
    virtual ~ITerrainEngine() = default;

    virtual Result<EntityId> addContour(
        Project& project,
        const ContourEntity& contour,
        double simplificationToleranceM = 0.0) const = 0;

    virtual Result<EntityId> addSpotHeight(
        Project& project,
        const SpotHeightEntity& spotHeight) const = 0;

    virtual Result<ConvertToElevationsResult> convertGeometryToElevations(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const ConvertToElevationsParams& params = {}) const = 0;

    [[nodiscard]] virtual ElevationSampleResult sampleElevation(
        const Project& project,
        const Point2D& pt) const = 0;

    virtual NodeElevationUpdateSummary interpolateProjectNodeElevations(
        Project& project) const = 0;

    [[nodiscard]] virtual Result<double> computePipeLength3D(
        const Project& project,
        EntityId pipeId) const = 0;
};

// Irrigation areas, 0.5R boundary arc alignment, water requirements & Show Flow
// (REQ-DOM-037, REQ-CALC-005, REQ-VAL-007, REQ-CMD-021, DEC-10).
struct ZoneAreaAllocation {
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    double zoneFlowLh = 0.0;
    double contributingAreaM2 = 0.0;  // Flow-proportional (DEC-10)
    double appliedDepthM = 0.0;
    double appliedVolumeM3 = 0.0;
    RunTimeDuration recommendedRunTime;
};

struct AreaWaterSummary {
    EntityId areaId = kInvalidEntityId;
    std::string areaName;
    double grossAreaM2 = 0.0;
    double netAreaM2 = 0.0;
    int enclosedOutletCount = 0;
    double totalFlowLh = 0.0;
    double precipitationRateMmh = 0.0;
    bool exceedsMaxIntensity = false;
    double requiredDepthM = 0.0;
    double requiredVolumeM3 = 0.0;
    double recommendedRunTimeMinutes = 0.0;
    RunTimeDuration recommendedRunTime;
    std::vector<ZoneAreaAllocation> zoneAllocations;
    std::vector<Diagnostic> diagnostics;
};

struct ArcAlignmentResult {
    int outletsAligned = 0;
    std::vector<EntityId> alignedOutletIds;
};

struct ShowFlowSummary {
    double planAreaM2 = 0.0;
    int outletCount = 0;
    int tapeCount = 0;
    int skippedMultiCrossingTapeCount = 0;
    double totalNominalFlowLh = 0.0;
    double totalNominalFlowLs = 0.0;
    double meanPrecipitationRateMmh = 0.0;
    std::vector<Diagnostic> diagnostics;
};

class IIrrigationAreaEngine {
public:
    virtual ~IIrrigationAreaEngine() = default;

    virtual Result<EntityId> addIrrigationArea(
        Project& project,
        const IrrigationAreaEntity& area,
        bool alignEnclosedOutlets = true) const = 0;

    [[nodiscard]] virtual ValidationReport validateIrrigationAreas(
        const Project& project) const = 0;

    [[nodiscard]] virtual double computePolygonAreaM2(
        const std::vector<Point2D>& vertices) const = 0;

    [[nodiscard]] virtual double computeNetAreaM2(
        const Project& project,
        EntityId areaId) const = 0;

    virtual ArcAlignmentResult alignOutletsInArea(
        Project& project,
        EntityId areaId) const = 0;

    virtual bool alignSingleOutletToEnclosingArea(
        Project& project,
        EntityId outletId) const = 0;

    [[nodiscard]] virtual Result<AreaWaterSummary> computeAreaWaterSummary(
        const Project& project,
        EntityId areaId) const = 0;

    [[nodiscard]] virtual std::vector<AreaWaterSummary> computeAllAreaSummaries(
        const Project& project) const = 0;

    virtual Status applyRecommendedRunTimes(Project& project) const = 0;

    [[nodiscard]] virtual ShowFlowSummary computeShowFlowLasso(
        const Project& project,
        const std::vector<Point2D>& lassoPolygon) const = 0;
};

[[nodiscard]] std::unique_ptr<ITerrainEngine> createTerrainEngine();
// QA only: a terrain engine whose triangulations use the given test options.
[[nodiscard]] std::unique_ptr<ITerrainEngine> createTerrainEngineForTesting(
    const TerrainTinTestOptions& testOptions);
[[nodiscard]] std::unique_ptr<IIrrigationAreaEngine> createIrrigationAreaEngine();

}  // namespace irrigation::core
