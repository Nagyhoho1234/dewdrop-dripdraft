// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

enum class VectorFileFormat {
    Auto,
    Dxf,
    Dwg,
    Shp,
    Mif,
    Csv,
    Xyz
};

struct ImportExportSettings {
    LengthUnit sourceUnit = LengthUnit::Meter;
    bool importAsContours = false;
    bool isGeographicLatLon = false;  // Projects via UTM WGS84 when true
    int forcedUtmZone = 0;            // 0 = auto from first longitude
    std::string defaultLayer = "BACKGROUND";
    std::string elevationAttributeField = "ELEV";
    std::string layerAttributeField = "LAYER";
    std::string labelAttributeField = "LABEL";
    bool csvGroupedById = false;      // ID,X,Y[,Z] contour polylines
    double defaultContourHeightM = 0.0;  // in the source length unit (converted like all other elevations)
    // Douglas-Peucker tolerance (metres) for imported contours; 0 = no simplification.
    // METHODS section 5.1 default is 0.5 m; the UI decides whether to enable it.
    double contourSimplifyToleranceM = 0.0;
    std::map<std::string, std::string> fontMap;
    std::map<int, ColorRgba> colorMap;

    // DWG settings tab (DIALOGS_AND_CONTROLS 4.2). Persisted; consumed by DWG import/export.
    bool xrefConvertToNative = true;       // false = keep XRef as DWG
    bool symbolScalePlacement = true;      // false = scale symbol
    bool importIgnoreFontMap = true;
    std::string importDefaultFont = "Arial";
    bool importPaperSpace = false;
    LengthUnit exportUnit = LengthUnit::Meter;
    int exportCadVersion = 3;              // index: R12,R13,R14,R2000,R2004,R2007,R2010
    bool exportIgnoreFontMap = true;
    std::string exportDefaultFont = "Arial";
    std::map<std::string, std::string> exportFontMap;  // app font -> CAD font
    bool importColorCustom = false;
    std::string importColorMapName = "Default";
    bool importUseLinewidthMapping = false;
    bool importSingleColor = false;
    int importSingleColorIndex = 0;
    bool exportColorCustom = false;
    std::string exportColorMapName = "Default";
    bool exportLinewidthToColorOnly = false;

    bool operator==(const ImportExportSettings& other) const = default;
};

struct VectorImportResult {
    VectorFileFormat detectedFormat = VectorFileFormat::Auto;
    int entitiesImported = 0;
    int contoursCreated = 0;
    int spotHeightsCreated = 0;
    int utmZoneUsed = 0;
    bool utmNorthernHemisphere = true;
    std::vector<EntityId> createdEntityIds;
    std::vector<Diagnostic> diagnostics;

    bool operator==(const VectorImportResult& other) const = default;
};

struct VectorExportOptions {
    VectorFileFormat format = VectorFileFormat::Dxf;
    LengthUnit targetUnit = LengthUnit::Meter;
    bool visibleLayersOnly = true;

    bool operator==(const VectorExportOptions& other) const = default;
};

struct GeometryConversionOptions {
    double snapToleranceM = 0.25;
    CatalogItemId catalogPipeId;
    bool pipeComputerSized = true;
    CatalogItemId catalogOutletId;
    CatalogItemId linkedNozzleId;
    CatalogItemId riserId;
    double outletTargetPressureM = 20.0;
    double outletArcDeg = 360.0;

    bool operator==(const GeometryConversionOptions& other) const = default;
};

struct GeometryConversionResult {
    int convertedCount = 0;
    int skippedCount = 0;
    std::vector<EntityId> createdEntityIds;
    std::vector<Diagnostic> diagnostics;

    bool operator==(const GeometryConversionResult& other) const = default;
};

struct RasterImportOptions {
    Point2D origin{0.0, 0.0};
    double widthM = 10.0;
    double heightM = 10.0;
    bool relativePath = false;
    std::filesystem::path projectFilePath;  // Required when relativePath == true
    double rotationDeg = 0.0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    bool showBorder = true;
    bool showImage = true;

    bool operator==(const RasterImportOptions& other) const = default;
};

struct ImageScaleResult {
    double previousDistanceM = 0.0;
    double scaleFactor = 1.0;
    double newWidthM = 0.0;
    double newHeightM = 0.0;

    bool operator==(const ImageScaleResult& other) const = default;
};

struct UtmPoint {
    double eastingM = 0.0;
    double northingM = 0.0;
    int zone = 0;
    bool northernHemisphere = true;

    bool operator==(const UtmPoint& other) const = default;
};

// WGS84 Transverse Mercator UTM projection (REQ-PERS-006).
[[nodiscard]] UtmPoint projectWgs84LatLonToUtm(
    double latDeg,
    double lonDeg,
    int forcedZone = 0);

[[nodiscard]] VectorFileFormat detectVectorFormat(
    const std::filesystem::path& filePath);

[[nodiscard]] bool isSupportedRasterExtension(
    const std::filesystem::path& filePath);

// Pure Qt-independent CAD/GIS/CSV vector import-export, geometric-to-hydraulic
// conversion, referenced raster image import, and 2-point scaling engine
// (REQ-PERS-006, DEC-13, DEC-14, DEC-18).
class ICadImportExportEngine {
public:
    virtual ~ICadImportExportEngine() = default;

    [[nodiscard]] virtual Result<VectorImportResult> importVectorFile(
        Project& project,
        const std::filesystem::path& filePath,
        const ImportExportSettings& settings = ImportExportSettings()) const = 0;

    [[nodiscard]] virtual Status exportVectorFile(
        const Project& project,
        const std::filesystem::path& filePath,
        const VectorExportOptions& options = VectorExportOptions()) const = 0;

    [[nodiscard]] virtual Result<GeometryConversionResult> convertLinesToPipes(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const GeometryConversionOptions& options = GeometryConversionOptions()) const = 0;

    [[nodiscard]] virtual Result<GeometryConversionResult> convertSymbolsToOutlets(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const GeometryConversionOptions& options = GeometryConversionOptions()) const = 0;

    [[nodiscard]] virtual Result<EntityId> importRasterImage(
        Project& project,
        const std::filesystem::path& imageFilePath,
        const RasterImportOptions& options = RasterImportOptions()) const = 0;

    [[nodiscard]] virtual Result<ImageScaleResult> scaleImageByTwoPoints(
        Project& project,
        EntityId rasterEntityId,
        const Point2D& point1,
        const Point2D& point2,
        double targetDistanceM) const = 0;
};

[[nodiscard]] std::unique_ptr<ICadImportExportEngine> createCadImportExportEngine();

}  // namespace irrigation::core
