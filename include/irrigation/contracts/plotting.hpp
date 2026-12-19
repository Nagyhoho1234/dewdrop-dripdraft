// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class PaperSize {
    A4,
    A3,
    A2,
    A1,
    Letter,
    Legal,
    Tabloid,
    ArchD
};

enum class PageOrientation {
    Portrait,
    Landscape
};

enum class LegendKind {
    Pipe,
    Symbol,
    Combined
};

enum class LegendOrder {
    CatalogSortOrder,
    Alphabetical,
    DiameterAscending
};

enum class RasterImageFormat {
    Png,
    Bmp,
    Jpg,
    Tiff,
    Wmf,
    Emf
};

struct PaperDimensionsMm {
    double widthMm = 297.0;
    double heightMm = 210.0;

    bool operator==(const PaperDimensionsMm& other) const = default;
};

struct PlotRectMm {
    double xMm = 0.0;
    double yMm = 0.0;
    double widthMm = 0.0;
    double heightMm = 0.0;

    bool operator==(const PlotRectMm& other) const = default;
};

struct LegendSpec {
    LegendKind kind = LegendKind::Combined;
    LegendOrder order = LegendOrder::CatalogSortOrder;
    double betweenLineSpacingPct = 120.0;
    PlotRectMm boundsMm;
    std::string title = "Legend";
    int orderIndex = 1;

    bool operator==(const LegendSpec& other) const = default;
};

struct TitleBlockField {
    std::string key;
    std::string templateText;
    PlotRectMm boundsMm;
    double fontHeightMm = 3.5;

    bool operator==(const TitleBlockField& other) const = default;
};

struct PlotTemplate {
    std::string name = "Standard A3 Landscape";
    PaperSize paperSize = PaperSize::A3;
    PageOrientation orientation = PageOrientation::Landscape;
    PlotRectMm activeAreaMm;
    std::vector<LegendSpec> legends;
    std::vector<TitleBlockField> titleBlockFields;
    std::vector<PlotRectMm> maskingFillsMm;
    bool keepFills = true;

    bool operator==(const PlotTemplate& other) const = default;
};

struct LegendEntry {
    bool isPipe = false;
    std::string label;
    std::string detail;
    ColorRgba color{0, 0, 0, 255};
    int lineType = 1;
    std::string symbolName;
    double diameterMm = 0.0;
    int sortOrder = 0;

    bool operator==(const LegendEntry& other) const = default;
};

struct PlotContext {
    std::string projectFileName;
    double printScaleDenominator = 100.0;
    std::string currentDateIso;
    double materialCost = 0.0;
    double laborCost = 0.0;
    double installCost = 0.0;
    double taxRatePct = 0.0;

    bool operator==(const PlotContext& other) const = default;
};

struct PlotLayoutInstance {
    std::string templateName;
    PaperSize paperSize = PaperSize::A3;
    PageOrientation orientation = PageOrientation::Landscape;
    double printScaleDenominator = 100.0;
    Point2D worldOrigin;
    double worldWidthM = 0.0;
    double worldHeightM = 0.0;
    PlotTemplate resolvedTemplate;
    std::vector<LegendEntry> pipeLegendEntries;
    std::vector<LegendEntry> symbolLegendEntries;
    std::vector<EntityId> createdEntityIds;

    bool operator==(const PlotLayoutInstance& other) const = default;
};

struct PrintExportOptions {
    PaperSize paperSize = PaperSize::A3;
    PageOrientation orientation = PageOrientation::Landscape;
    double printScaleDenominator = 100.0;
    bool fitToPage = true;
    bool selectionOnly = false;
    bool allColorsToBlack = false;
    bool includeFileStamp = false;
    std::string fileStampText;
    std::string watermarkText;
    int dpi = 150;
    std::string pdfTitle;
    std::string pdfAuthor;
    std::string pdfSubject;

    bool operator==(const PrintExportOptions& other) const = default;
};

[[nodiscard]] PaperDimensionsMm paperDimensionsMm(
    PaperSize size,
    PageOrientation orientation);

[[nodiscard]] double calculateFitScaleDenominator(
    const BoundingBox2D& worldBounds,
    const PlotRectMm& activeAreaMm);

// Evaluates plot-template title-block #KEYWORD# tokens per SPEC.md Section 6.3.
[[nodiscard]] std::string evaluateTitleBlockTemplate(
    const std::string& templateText,
    const Project& project,
    const PlotContext& ctx);

// Pure Qt-independent plot template, legend, and layout engine (REQ-CMD-022, REQ-PERS-007).
class IPlotLayoutEngine {
public:
    virtual ~IPlotLayoutEngine() = default;

    [[nodiscard]] virtual PlotTemplate createDefaultTemplate(
        PaperSize size = PaperSize::A3,
        PageOrientation orientation = PageOrientation::Landscape) const = 0;

    [[nodiscard]] virtual Status saveTemplateToFile(
        const PlotTemplate& tpl,
        const std::filesystem::path& filePath) const = 0;

    [[nodiscard]] virtual Result<PlotTemplate> loadTemplateFromFile(
        const std::filesystem::path& filePath) const = 0;

    [[nodiscard]] virtual std::vector<LegendEntry> collectLegendEntries(
        const Project& project,
        const LegendSpec& spec) const = 0;

    [[nodiscard]] virtual Result<PlotLayoutInstance> placePlotLayout(
        Project& project,
        const PlotTemplate& tpl,
        const PlotContext& ctx,
        const Point2D& worldOrigin,
        bool applyToProject = true) const = 0;
};

[[nodiscard]] std::unique_ptr<IPlotLayoutEngine> createPlotLayoutEngine();

}  // namespace irrigation::core
