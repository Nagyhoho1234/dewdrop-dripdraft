// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class HydraulicReportKind {
    DesignSummary,
    SystemDuty,
    ZoneFlow,
    WaterRequirements,
    ZoneDesignFull,
    ZoneDesignPipe,
    MainlineDesignFull,
    MainlineDesignPipe
};

enum class ReportExportFormat {
    Txt,
    Html,
    Rtf,
    Csv,
    Tsv,
    Xml
};

struct ReportColumn {
    std::string key;
    std::string header;
    bool rightAlign = false;

    bool operator==(const ReportColumn& other) const = default;
};

struct ReportRow {
    std::vector<std::string> cells;

    bool operator==(const ReportRow& other) const = default;
};

struct ReportSection {
    std::string title;
    std::vector<std::pair<std::string, std::string>> metadata;
    std::vector<ReportColumn> columns;
    std::vector<ReportRow> rows;
    std::vector<std::string> notes;

    bool operator==(const ReportSection& other) const = default;
};

struct GeneratedReport {
    HydraulicReportKind kind = HydraulicReportKind::DesignSummary;
    std::string title;
    std::string projectName;
    std::string activeUnitsSummary;
    std::vector<ReportSection> sections;
    std::vector<Diagnostic> diagnostics;

    // Machine-readable twin of `sections` / `diagnostics`, built by the generator
    // with '.' as decimal separator. Only filled (hasMachineForm) when the display
    // decimal separator at generation time was not '.'; the XML export uses it and
    // otherwise emits the display strings verbatim. Free text is never rewritten.
    bool hasMachineForm = false;
    std::vector<ReportSection> machineSections;
    std::vector<Diagnostic> machineDiagnostics;

    bool operator==(const GeneratedReport& other) const = default;
};

struct ZonePressureMarker {
    EntityId controlValveId = kInvalidEntityId;
    std::string zoneName;
    EntityId outletId = kInvalidEntityId;
    Point2D position;
    bool isMaxPressure = false;
    double pressureM = 0.0;
    std::string formattedLabel;

    bool operator==(const ZonePressureMarker& other) const = default;
};

struct PressureLimitMarkerSettings {
    bool showBorder = true;
    bool fillBackground = true;
    ColorRgba minMarkerColor{0, 51, 136, 255};     // dark blue (GUI_LAYOUT_AND_TOOLBARS 2.5)
    ColorRgba maxMarkerColor{139, 0, 0, 255};      // dark red / maroon
    ColorRgba backgroundColor{224, 224, 224, 235}; // grey filled callout box
    std::string targetLayer = "HYDRAULIC_LABELS";
    double offsetWorldM = 0.6;
    // Reports Settings dialog fields (DIALOGS_AND_CONTROLS 6.4 #1)
    int printerPageLength = 58;
    std::string borderType = "IBM";
    bool showMinPressure = true;
    bool showMaxPressure = true;
    int symbolSize = 6;

    bool operator==(const PressureLimitMarkerSettings& other) const = default;
};

// Pure Qt-independent hydraulic report generator, exporter, and pressure-limit
// marker builder (REQ-CMD-021, DEC-05, DEC-10).
class IHydraulicReportGenerator {
public:
    virtual ~IHydraulicReportGenerator() = default;

    [[nodiscard]] virtual GeneratedReport generateReport(
        HydraulicReportKind kind,
        const Project& project,
        const HydraulicDesignReport& designReport) const = 0;

    [[nodiscard]] virtual std::string formatReport(
        const GeneratedReport& report,
        ReportExportFormat format) const = 0;

    [[nodiscard]] virtual Status exportReportToFile(
        const GeneratedReport& report,
        ReportExportFormat format,
        const std::filesystem::path& filePath) const = 0;

    [[nodiscard]] virtual std::vector<ZonePressureMarker> buildZonePressureMarkers(
        const Project& project,
        const HydraulicDesignReport& designReport,
        const std::vector<EntityId>& selectedValveIds = {},
        const PressureLimitMarkerSettings& settings = {}) const = 0;
};

[[nodiscard]] std::unique_ptr<IHydraulicReportGenerator> createHydraulicReportGenerator();

}  // namespace irrigation::core
