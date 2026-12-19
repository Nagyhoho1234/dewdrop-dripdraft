// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/hydraulic_reports.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/hydraulics_models.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/units.hpp"
#include "utf8_text.hpp"

namespace irrigation::core {

namespace {

// ---------- Unit symbol & formatting helpers ----------

[[nodiscard]] std::string areaUnitSymbol(AreaUnit unit) {
    switch (unit) {
        case AreaUnit::SquareMeters: return "m2";
        case AreaUnit::Hectares: return "ha";
        case AreaUnit::SquareFeet: return "ft2";
        case AreaUnit::Acres: return "ac";
    }
    return "m2";
}

[[nodiscard]] std::string volumeUnitSymbol(VolumeUnit unit) {
    switch (unit) {
        case VolumeUnit::CubicMeters: return "m3";
        case VolumeUnit::Liters: return "L";
        case VolumeUnit::UsGallons: return "US gal";
        case VolumeUnit::CubicFeet: return "ft3";
        case VolumeUnit::AcreFeet: return "ac-ft";
    }
    return "m3";
}

[[nodiscard]] std::string precipitationUnitSymbol(PrecipitationUnit unit) {
    switch (unit) {
        case PrecipitationUnit::MillimetersPerHour: return "mm/h";
        case PrecipitationUnit::InchesPerHour: return "in/h";
    }
    return "mm/h";
}

[[nodiscard]] LengthUnit depthUnitForSettings(const UnitSettings& units) {
    return units.precipitation == PrecipitationUnit::InchesPerHour
               ? LengthUnit::Inch
               : LengthUnit::Millimeter;
}

[[nodiscard]] std::string buildActiveUnitsSummary(const UnitSettings& units) {
    std::string s;
    s += "Preset: ";
    s += unitPresetLabel(units.preset);
    s += " | Flow: ";
    s += flowUnitSymbol(units.flow);
    s += " | Pressure: ";
    s += pressureUnitSymbol(units.pressure);
    s += " | Area: ";
    s += areaUnitSymbol(units.area);
    s += " | Volume: ";
    s += volumeUnitSymbol(units.volume);
    s += " | Precip: ";
    s += precipitationUnitSymbol(units.precipitation);
    return s;
}

[[nodiscard]] std::string formatFixed(double value, int decimals) {
    // User-facing: uses the display (system) decimal separator.
    return formatDisplayFixed(value, decimals);
}

// XML is a machine-readable interchange format: numbers always use '.'. Report cells
// are built with the display separator, so undo that for numeric tokens (a run of
// digits and one display separator between digits, bounded by non-alphanumerics).
[[nodiscard]] std::string machineNumbers(const std::string& text) {
    const char sep = displayNumberFormat().decimalSeparator;
    if (sep == '.' || text.find(sep) == std::string::npos) {
        return text;
    }
    auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
    auto isAlnum = [&](char c) {
        return isDigit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
    };
    std::string out = text;
    for (std::size_t i = 1; i + 1 < out.size(); ++i) {
        if (out[i] != sep || !isDigit(out[i - 1]) || !isDigit(out[i + 1])) {
            continue;
        }
        std::size_t b = i;
        while (b > 0 && isDigit(out[b - 1])) --b;
        std::size_t e = i + 1;
        while (e < out.size() && isDigit(out[e])) ++e;
        const bool leftOk = b == 0 || !isAlnum(out[b - 1]);
        const bool rightOk = e == out.size() || !isAlnum(out[e]);
        if (leftOk && rightOk) {
            out[i] = '.';
        }
        i = e;
    }
    return out;
}

[[nodiscard]] std::string formatRunTimeDdHhMm(const RunTimeDuration& duration) {
    const int totalMinutes = std::max(0, duration.hours * 60 + duration.minutes);
    const int days = totalMinutes / (24 * 60);
    const int hours = (totalMinutes / 60) % 24;
    const int minutes = totalMinutes % 60;
    std::ostringstream oss;
    oss << days << ':' << std::setw(2) << std::setfill('0') << hours << ':' << std::setw(2) << std::setfill('0') << minutes;
    return oss.str();
}

[[nodiscard]] std::string formatRunTime(const RunTimeDuration& duration) {
    const int totalMinutes = std::max(0, duration.hours * 60 + duration.minutes);
    const int hours = totalMinutes / 60;
    const int minutes = totalMinutes % 60;
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << hours << ':' << std::setw(2) << std::setfill('0') << minutes;
    return oss.str();
}

[[nodiscard]] std::string formatFlowFromLs(double flowLs, const UnitSettings& units) {
    return formatFixed(convertFlow(flowLs, FlowUnit::LitersPerSecond, units.flow), 2);
}

[[nodiscard]] std::string formatFlowFromLh(double flowLh, const UnitSettings& units) {
    return formatFixed(convertFlow(flowLh, FlowUnit::LitersPerHour, units.flow), 2);
}

[[nodiscard]] std::string formatPressureFromM(double pressureM, const UnitSettings& units) {
    return formatFixed(convertPressure(pressureM, PressureUnit::MeterHead, units.pressure), 2);
}

[[nodiscard]] std::string formatAreaFromM2(double areaM2, const UnitSettings& units) {
    return formatFixed(convertArea(areaM2, AreaUnit::SquareMeters, units.area), 2);
}

[[nodiscard]] std::string formatDepthFromM(double depthM, const UnitSettings& units) {
    const LengthUnit depthUnit = depthUnitForSettings(units);
    return formatFixed(convertLength(depthM, LengthUnit::Meter, depthUnit), 2);
}

[[nodiscard]] std::string formatVolumeFromM3(double volumeM3, const UnitSettings& units) {
    return formatFixed(convertVolume(volumeM3, VolumeUnit::CubicMeters, units.volume), 2);
}

[[nodiscard]] std::string formatPrecipFromMmh(double precipMmh, const UnitSettings& units) {
    return formatFixed(
        convertPrecipitation(precipMmh, PrecipitationUnit::MillimetersPerHour, units.precipitation),
        2);
}

[[nodiscard]] std::string severityLabel(DiagnosticSeverity severity) {
    switch (severity) {
        case DiagnosticSeverity::Info: return "INFO";
        case DiagnosticSeverity::Warning: return "WARNING";
        case DiagnosticSeverity::Error: return "ERROR";
    }
    return "INFO";
}

void appendDiagnosticNotes(const std::vector<Diagnostic>& diagnostics,
                           std::vector<std::string>& notes) {
    int errorCount = 0;
    int warningCount = 0;
    for (const auto& d : diagnostics) {
        if (d.severity == DiagnosticSeverity::Error) {
            ++errorCount;
        } else if (d.severity == DiagnosticSeverity::Warning) {
            ++warningCount;
        }
    }
    if (errorCount == 0 && warningCount == 0) {
        return;
    }

    std::ostringstream summary;
    summary.imbue(std::locale::classic());
    summary << "Diagnostics: " << errorCount << " error(s), " << warningCount << " warning(s).";
    notes.push_back(summary.str());

    for (const auto& d : diagnostics) {
        if (d.severity == DiagnosticSeverity::Info) {
            continue;
        }
        std::string line = "[" + severityLabel(d.severity) + "] ";
        if (!d.ruleId.empty()) {
            line += d.ruleId + ": ";
        }
        line += d.message;
        notes.push_back(std::move(line));
    }
}

[[nodiscard]] std::string lookupWaterSupplyName(const Project& project) {
    for (const auto& [_, ent] : project.entities) {
        if (const auto* ws = std::get_if<WaterSupplyEntity>(&ent)) {
            if (!ws->name.empty()) {
                return ws->name;
            }
            break;
        }
    }
    return "Water Supply";
}

[[nodiscard]] bool hasTerrainData(const Project& project) {
    for (const auto& [_, ent] : project.entities) {
        if (std::holds_alternative<ContourEntity>(ent) ||
            std::holds_alternative<SpotHeightEntity>(ent)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::optional<Point2D> getHydraulicNodePosition(const EntityVariant& ent) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity>) {
                return e.position;
            } else {
                return std::nullopt;
            }
        },
        ent);
}

class ReportElevationResolver {
public:
    explicit ReportElevationResolver(const Project& project)
        : project_(project), hasTerrain_(hasTerrainData(project)) {}

    double resolve(EntityId nodeId) {
        if (auto it = cache_.find(nodeId); it != cache_.end()) {
            return it->second;
        }
        const EntityVariant* ent = project_.findEntity(nodeId);
        if (ent == nullptr) {
            return 0.0;
        }
        double elev = 0.0;
        if (const auto* j = std::get_if<HydraulicJunctionEntity>(ent)) {
            if (j->elevationM.has_value()) {
                elev = *j->elevationM;
                cache_.emplace(nodeId, elev);
                return elev;
            }
        }
        if (hasTerrain_) {
            const auto pos = getHydraulicNodePosition(*ent);
            if (pos.has_value()) {
                if (!terrain_) {
                    terrain_ = createTerrainEngine();
                }
                const ElevationSampleResult sample =
                    terrain_->sampleElevation(project_, *pos);
                if (!sample.outsideSupportedDomain && sample.elevationM.has_value()) {
                    elev = *sample.elevationM;
                }
            }
        }
        cache_.emplace(nodeId, elev);
        return elev;
    }

private:
    const Project& project_;
    bool hasTerrain_ = false;
    std::unique_ptr<ITerrainEngine> terrain_;
    std::unordered_map<EntityId, double> cache_;
};

[[nodiscard]] double resolveZoneFlowLs(const ZoneDesignSummary& zone) {
    if (zone.totalFlowLs != 0.0 || zone.totalFlowLh == 0.0) {
        return zone.totalFlowLs;
    }
    return zone.totalFlowLh / 3600.0;
}

// ---------- Escaping helpers ----------

[[nodiscard]] std::string escapeHtml(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

[[nodiscard]] std::string escapeXml(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

[[nodiscard]] std::string escapeRtf(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    const std::size_t n = input.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto c = static_cast<unsigned char>(input[i]);
        if (c == '\\') {
            out += "\\\\";
        } else if (c == '{') {
            out += "\\{";
        } else if (c == '}') {
            out += "\\}";
        } else if (c == '\r') {
            continue;
        } else if (c == '\n') {
            out += "\\line ";
        } else if (c == '\t') {
            out += "\\tab ";
        } else if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else {
            // Decode UTF-8 scalar value and emit RTF signed 16-bit Unicode escape.
            std::uint32_t cp = '?';
            if ((c & 0xE0) == 0xC0 && i + 1 < n) {
                cp = ((c & 0x1FU) << 6) | (static_cast<unsigned char>(input[i + 1]) & 0x3FU);
                i += 1;
            } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
                cp = ((c & 0x0FU) << 12) |
                     ((static_cast<unsigned char>(input[i + 1]) & 0x3FU) << 6) |
                     (static_cast<unsigned char>(input[i + 2]) & 0x3FU);
                i += 2;
            } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
                cp = ((c & 0x07U) << 18) |
                     ((static_cast<unsigned char>(input[i + 1]) & 0x3FU) << 12) |
                     ((static_cast<unsigned char>(input[i + 2]) & 0x3FU) << 6) |
                     (static_cast<unsigned char>(input[i + 3]) & 0x3FU);
                i += 3;
            }
            if (cp <= 0xFFFFU) {
                const auto signedCp = static_cast<std::int16_t>(static_cast<std::uint16_t>(cp));
                out += "\\u";
                out += std::to_string(signedCp);
                out += "?";
            } else {
                // UTF-16 surrogate pair for code points above BMP.
                const std::uint32_t adj = cp - 0x10000U;
                const auto hi = static_cast<std::int16_t>(static_cast<std::uint16_t>(0xD800U + (adj >> 10)));
                const auto lo = static_cast<std::int16_t>(static_cast<std::uint16_t>(0xDC00U + (adj & 0x3FFU)));
                out += "\\u" + std::to_string(hi) + "?\\u" + std::to_string(lo) + "?";
            }
        }
    }
    return out;
}

[[nodiscard]] std::string escapeCsvCell(const std::string& input, char delimiter) {
    bool needsQuotes = false;
    for (char ch : input) {
        if (ch == delimiter || ch == '"' || ch == '\n' || ch == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return input;
    }
    std::string out;
    out.reserve(input.size() + 2);
    out.push_back('"');
    for (char ch : input) {
        if (ch == '"') {
            out += "\"\"";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

[[nodiscard]] std::string sanitizeTsvCell(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        if (ch == '\t' || ch == '\r' || ch == '\n') {
            out.push_back(' ');
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

[[nodiscard]] std::string reportKindKey(HydraulicReportKind kind) {
    switch (kind) {
        case HydraulicReportKind::DesignSummary: return "design_summary";
        case HydraulicReportKind::SystemDuty: return "system_duty";
        case HydraulicReportKind::ZoneFlow: return "zone_flow";
        case HydraulicReportKind::WaterRequirements: return "water_requirements";
        case HydraulicReportKind::ZoneDesignFull: return "zone_design_full";
        case HydraulicReportKind::ZoneDesignPipe: return "zone_design_pipe";
        case HydraulicReportKind::MainlineDesignFull: return "mainline_design_full";
        case HydraulicReportKind::MainlineDesignPipe: return "mainline_design_pipe";
    }
    return "design_summary";
}

// ---------- Formatters ----------

[[nodiscard]] std::string formatTxt(const GeneratedReport& report) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());

    oss << report.title << '\n';
    oss << std::string(std::max<std::size_t>(report.title.size(), 1), '=') << '\n';
    oss << "Project: " << report.projectName << '\n';
    oss << "Units: " << report.activeUnitsSummary << '\n';

    for (const auto& section : report.sections) {
        oss << '\n';
        if (!section.title.empty()) {
            oss << section.title << '\n';
            oss << std::string(section.title.size(), '-') << '\n';
        }
        for (const auto& [k, v] : section.metadata) {
            oss << k << ": " << v << '\n';
        }

        if (!section.columns.empty()) {
            if (!section.metadata.empty()) {
                oss << '\n';
            }
            const std::size_t colCount = section.columns.size();
            std::vector<std::size_t> widths(colCount, 0);
            for (std::size_t c = 0; c < colCount; ++c) {
                widths[c] = section.columns[c].header.size();
            }
            for (const auto& row : section.rows) {
                for (std::size_t c = 0; c < colCount && c < row.cells.size(); ++c) {
                    widths[c] = std::max(widths[c], row.cells[c].size());
                }
            }

            auto writeRow = [&](const std::vector<std::string>& cells, bool useHeaderAlign) {
                for (std::size_t c = 0; c < colCount; ++c) {
                    if (c > 0) {
                        oss << " | ";
                    }
                    const std::string val = (c < cells.size()) ? cells[c] : std::string{};
                    const std::size_t pad = (widths[c] > val.size()) ? (widths[c] - val.size()) : 0;
                    const bool rightAlign = !useHeaderAlign && section.columns[c].rightAlign;
                    if (rightAlign) {
                        oss << std::string(pad, ' ') << val;
                    } else {
                        oss << val << std::string(pad, ' ');
                    }
                }
                oss << '\n';
            };

            std::vector<std::string> headers;
            headers.reserve(colCount);
            for (const auto& col : section.columns) {
                headers.push_back(col.header);
            }
            writeRow(headers, true);

            for (std::size_t c = 0; c < colCount; ++c) {
                if (c > 0) {
                    oss << "-+-";
                }
                oss << std::string(widths[c], '-');
            }
            oss << '\n';

            for (const auto& row : section.rows) {
                writeRow(row.cells, false);
            }
        }

        if (!section.notes.empty()) {
            oss << "\nNotes:\n";
            for (const auto& note : section.notes) {
                oss << "- " << note << '\n';
            }
        }
    }

    return oss.str();
}

[[nodiscard]] std::string formatHtml(const GeneratedReport& report) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());

    oss << "<!DOCTYPE html>\n"
        << "<html lang=\"en\">\n"
        << "<head>\n"
        << "<meta charset=\"UTF-8\">\n"
        << "<title>" << escapeHtml(report.title) << "</title>\n"
        << "<style>\n"
        << "body { font-family: -apple-system, BlinkMacSystemFont, \"Segoe UI\", Roboto, sans-serif; "
           "color: #1f2933; margin: 24px; line-height: 1.4; }\n"
        << "h1 { font-size: 1.5rem; margin: 0 0 8px 0; border-bottom: 2px solid #334e68; "
           "padding-bottom: 6px; }\n"
        << "h2 { font-size: 1.15rem; margin: 20px 0 8px 0; color: #334e68; }\n"
        << ".meta { font-size: 0.9rem; color: #52606d; margin: 0 0 12px 0; }\n"
        << ".meta dt { font-weight: 600; display: inline; }\n"
        << ".meta dd { display: inline; margin: 0 16px 0 4px; }\n"
        << "table { border-collapse: collapse; width: 100%; margin: 12px 0; font-size: 0.9rem; }\n"
        << "th, td { border: 1px solid #cbd2d9; padding: 6px 10px; text-align: left; }\n"
        << "th { background: #f0f4f8; color: #102a43; font-weight: 600; }\n"
        << "tr:nth-child(even) td { background: #f9fbfc; }\n"
        << ".num { text-align: right; font-variant-numeric: tabular-nums; }\n"
        << ".notes { margin-top: 10px; padding-left: 20px; font-size: 0.85rem; color: #52606d; }\n"
        << "</style>\n"
        << "</head>\n"
        << "<body>\n"
        << "<h1>" << escapeHtml(report.title) << "</h1>\n"
        << "<p class=\"meta\"><strong>Project:</strong> " << escapeHtml(report.projectName)
        << " &nbsp;|&nbsp; <strong>Units:</strong> " << escapeHtml(report.activeUnitsSummary)
        << "</p>\n";

    for (const auto& section : report.sections) {
        oss << "<section>\n";
        if (!section.title.empty()) {
            oss << "<h2>" << escapeHtml(section.title) << "</h2>\n";
        }
        if (!section.metadata.empty()) {
            oss << "<dl class=\"meta\">";
            for (const auto& [k, v] : section.metadata) {
                oss << "<dt>" << escapeHtml(k) << ":</dt><dd>" << escapeHtml(v) << "</dd>";
            }
            oss << "</dl>\n";
        }
        if (!section.columns.empty()) {
            oss << "<table>\n<thead>\n<tr>";
            for (const auto& col : section.columns) {
                if (col.rightAlign) {
                    oss << "<th class=\"num\">" << escapeHtml(col.header) << "</th>";
                } else {
                    oss << "<th>" << escapeHtml(col.header) << "</th>";
                }
            }
            oss << "</tr>\n</thead>\n<tbody>\n";
            for (const auto& row : section.rows) {
                oss << "<tr>";
                for (std::size_t c = 0; c < section.columns.size(); ++c) {
                    const std::string val = (c < row.cells.size()) ? row.cells[c] : std::string{};
                    if (section.columns[c].rightAlign) {
                        oss << "<td class=\"num\">" << escapeHtml(val) << "</td>";
                    } else {
                        oss << "<td>" << escapeHtml(val) << "</td>";
                    }
                }
                oss << "</tr>\n";
            }
            oss << "</tbody>\n</table>\n";
        }
        if (!section.notes.empty()) {
            oss << "<ul class=\"notes\">\n";
            for (const auto& note : section.notes) {
                oss << "<li>" << escapeHtml(note) << "</li>\n";
            }
            oss << "</ul>\n";
        }
        oss << "</section>\n";
    }

    oss << "</body>\n</html>\n";
    return oss.str();
}

[[nodiscard]] std::string formatRtf(const GeneratedReport& report) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());

    oss << "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Segoe UI;}{\\f1 Consolas;}}\\f0\\fs20\n";
    oss << "\\b\\fs28 " << escapeRtf(report.title) << "\\b0\\fs20\\par\n";
    oss << "\\b Project: \\b0 " << escapeRtf(report.projectName) << "\\par\n";
    oss << "\\b Units: \\b0 " << escapeRtf(report.activeUnitsSummary) << "\\par\n";

    for (const auto& section : report.sections) {
        oss << "\\par\n";
        if (!section.title.empty()) {
            oss << "\\b\\fs24 " << escapeRtf(section.title) << "\\b0\\fs20\\par\n";
        }
        for (const auto& [k, v] : section.metadata) {
            oss << "\\b " << escapeRtf(k) << ": \\b0 " << escapeRtf(v) << "\\par\n";
        }

        if (!section.columns.empty()) {
            const std::size_t colCount = section.columns.size();
            const int totalWidthTwips = 14400;
            const int colWidthTwips = std::max(720, static_cast<int>(totalWidthTwips / std::max<std::size_t>(colCount, 1)));

            auto writeTableRow = [&](const std::vector<std::string>& cells, bool isHeader) {
                oss << "\\trowd\\trgaph108\\trleft0";
                for (std::size_t c = 0; c < colCount; ++c) {
                    oss << "\\cellx" << (static_cast<int>(c + 1) * colWidthTwips);
                }
                oss << "\n";
                for (std::size_t c = 0; c < colCount; ++c) {
                    const std::string val = (c < cells.size()) ? cells[c] : std::string{};
                    const bool rightAlign = !isHeader && section.columns[c].rightAlign;
                    oss << "\\pard\\intbl" << (rightAlign ? "\\qr " : "\\ql ");
                    if (isHeader) {
                        oss << "\\b " << escapeRtf(val) << "\\b0";
                    } else {
                        oss << escapeRtf(val);
                    }
                    oss << "\\cell";
                }
                oss << "\\row\n";
            };

            std::vector<std::string> headers;
            headers.reserve(colCount);
            for (const auto& col : section.columns) {
                headers.push_back(col.header);
            }
            writeTableRow(headers, true);
            for (const auto& row : section.rows) {
                writeTableRow(row.cells, false);
            }
            oss << "\\pard\n";
        }

        if (!section.notes.empty()) {
            oss << "\\par\\b Notes:\\b0\\par\n";
            for (const auto& note : section.notes) {
                oss << "- " << escapeRtf(note) << "\\par\n";
            }
        }
    }

    oss << "}\n";
    return oss.str();
}

[[nodiscard]] std::string formatDelimited(const GeneratedReport& report,
                                          char delimiter,
                                          bool rfc4180) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());

    auto formatCell = [&](const std::string& cell) {
        return rfc4180 ? escapeCsvCell(cell, delimiter) : sanitizeTsvCell(cell);
    };

    const bool multiSection = report.sections.size() > 1;
    for (std::size_t s = 0; s < report.sections.size(); ++s) {
        const auto& section = report.sections[s];
        if (s > 0) {
            oss << '\n';
        }
        if (multiSection && !section.title.empty()) {
            oss << formatCell(section.title) << '\n';
        }
        if (!section.columns.empty()) {
            for (std::size_t c = 0; c < section.columns.size(); ++c) {
                if (c > 0) {
                    oss << delimiter;
                }
                oss << formatCell(section.columns[c].header);
            }
            oss << '\n';
            for (const auto& row : section.rows) {
                for (std::size_t c = 0; c < section.columns.size(); ++c) {
                    if (c > 0) {
                        oss << delimiter;
                    }
                    const std::string val = (c < row.cells.size()) ? row.cells[c] : std::string{};
                    oss << formatCell(val);
                }
                oss << '\n';
            }
        }
    }
    return oss.str();
}

[[nodiscard]] std::string formatXml(const GeneratedReport& report) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());

    oss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    oss << "<report kind=\"" << escapeXml(reportKindKey(report.kind))
        << "\" title=\"" << escapeXml(report.title)
        << "\" project=\"" << escapeXml(report.projectName)
        << "\" units=\"" << escapeXml(report.activeUnitsSummary) << "\">\n";

    for (const auto& section : report.sections) {
        oss << "  <section title=\"" << escapeXml(section.title) << "\">\n";
        if (!section.metadata.empty()) {
            oss << "    <metadata>\n";
            for (const auto& [k, v] : section.metadata) {
                oss << "      <entry key=\"" << escapeXml(k)
                    << "\" value=\"" << escapeXml(machineNumbers(v)) << "\"/>\n";
            }
            oss << "    </metadata>\n";
        }
        oss << "    <columns>\n";
        for (const auto& col : section.columns) {
            oss << "      <column key=\"" << escapeXml(col.key)
                << "\" header=\"" << escapeXml(col.header)
                << "\" align=\"" << (col.rightAlign ? "right" : "left") << "\"/>\n";
        }
        oss << "    </columns>\n";
        oss << "    <rows>\n";
        for (const auto& row : section.rows) {
            oss << "      <row>\n";
            for (std::size_t c = 0; c < section.columns.size(); ++c) {
                const std::string val = (c < row.cells.size()) ? row.cells[c] : std::string{};
                oss << "        <cell key=\"" << escapeXml(section.columns[c].key) << "\">"
                    << escapeXml(machineNumbers(val)) << "</cell>\n";
            }
            oss << "      </row>\n";
        }
        oss << "    </rows>\n";
        if (!section.notes.empty()) {
            oss << "    <notes>\n";
            for (const auto& note : section.notes) {
                oss << "      <note>" << escapeXml(machineNumbers(note)) << "</note>\n";
            }
            oss << "    </notes>\n";
        }
        oss << "  </section>\n";
    }

    if (!report.diagnostics.empty()) {
        oss << "  <diagnostics>\n";
        for (const auto& d : report.diagnostics) {
            oss << "    <diagnostic severity=\"" << escapeXml(severityLabel(d.severity))
                << "\" ruleId=\"" << escapeXml(d.ruleId)
                << "\" message=\"" << escapeXml(d.message) << "\"/>\n";
        }
        oss << "  </diagnostics>\n";
    }

    oss << "</report>\n";
    return oss.str();
}

// ---------- File helpers ----------

[[nodiscard]] bool isFileReadOnly(const std::filesystem::path& filePath) {
    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec) || ec) {
        return false;
    }
    const auto st = std::filesystem::status(filePath, ec);
    if (ec) {
        return false;
    }
    const auto writeBits = std::filesystem::perms::owner_write |
                           std::filesystem::perms::group_write |
                           std::filesystem::perms::others_write;
    return (st.permissions() & writeBits) == std::filesystem::perms::none;
}

[[nodiscard]] std::filesystem::path makeUniqueTempPath(const std::filesystem::path& targetPath) {
    static std::atomic<std::uint64_t> counter{0};
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto seq = counter.fetch_add(1, std::memory_order_relaxed);
    std::string tempName = utf8::pathToUtf8(targetPath.filename()) + "." +
                           std::to_string(now) + "." + std::to_string(seq) + ".tmp";
    const auto parent = targetPath.parent_path();
    const auto tempPath = utf8::pathFromUtf8(tempName);
    return parent.empty() ? tempPath : (parent / tempPath);
}

// ---------- Zone area aggregation for ZoneFlow report ----------

struct ZonePrecipStats {
    double weightedFlowLh = 0.0;
    double weightedContribAreaM2 = 0.0;
    double fallbackPrecipMmh = 0.0;
    bool hasArea = false;
    double minPositiveMaxIntensityMmh = 0.0;
    bool hasMaxIntensity = false;
};

// ---------- Report generator implementation ----------

class HydraulicReportGenerator final : public IHydraulicReportGenerator {
public:
    GeneratedReport generateReport(
        HydraulicReportKind kind,
        const Project& project,
        const HydraulicDesignReport& designReport) const override {
        GeneratedReport report;
        report.kind = kind;
        report.projectName = project.metadata.projectName;
        report.activeUnitsSummary = buildActiveUnitsSummary(project.units);
        report.diagnostics = designReport.diagnostics;

        switch (kind) {
            case HydraulicReportKind::DesignSummary:
                buildDesignSummary(report, project, designReport);
                break;
            case HydraulicReportKind::SystemDuty:
                buildSystemDuty(report, project, designReport);
                break;
            case HydraulicReportKind::ZoneFlow:
                buildZoneFlow(report, project, designReport);
                break;
            case HydraulicReportKind::WaterRequirements:
                buildWaterRequirements(report, project);
                break;
            case HydraulicReportKind::ZoneDesignFull:
                buildPipeTableReport(report, project, designReport, PipeNetworkRole::Zone, true, "Zone Design Full");
                break;
            case HydraulicReportKind::ZoneDesignPipe:
                buildPipeTableReport(report, project, designReport, PipeNetworkRole::Zone, false, "Zone Design Pipe Report");
                break;
            case HydraulicReportKind::MainlineDesignFull:
                buildPipeTableReport(report, project, designReport, PipeNetworkRole::Mainline, true, "Mainline Design Full");
                break;
            case HydraulicReportKind::MainlineDesignPipe:
                buildPipeTableReport(report, project, designReport, PipeNetworkRole::Mainline, false, "Mainline Design Pipe Report");
                break;
        }
        // Standard project header block (Client/Site/Designer/Job/Quote/Date/Description/Notes)
        // appended to the first section's metadata whenever populated.
        if (!report.sections.empty()) {
            const auto& md = project.metadata;
            const auto& dd = md.designDetails;
            const std::pair<const char*, const std::string*> headerFields[] = {
                {"Client", &md.client.name},
                {"Site", &dd.title},
                {"Designer", &dd.designer},
                {"Job Address", &dd.jobAddress},
                {"Quote Number", &dd.quoteNumber},
                {"Date", &dd.designDateIso},
                {"Description", &dd.description},
                {"Notes / Comments", &dd.notes},
            };
            for (const auto& [label, value] : headerFields) {
                if (!value->empty()) {
                    report.sections.front().metadata.emplace_back(label, *value);
                }
            }
        }
        return report;
    }

    std::string formatReport(
        const GeneratedReport& report,
        ReportExportFormat format) const override {
        switch (format) {
            case ReportExportFormat::Txt:
                return formatTxt(report);
            case ReportExportFormat::Html:
                return formatHtml(report);
            case ReportExportFormat::Rtf:
                return formatRtf(report);
            case ReportExportFormat::Csv:
                // Spreadsheet CSV: ";" when the display decimal separator is ",".
                return formatDelimited(report, displayNumberFormat().listSeparator, true);
            case ReportExportFormat::Tsv:
                return formatDelimited(report, '\t', false);
            case ReportExportFormat::Xml:
                return formatXml(report);
        }
        return formatTxt(report);
    }

    Status exportReportToFile(
        const GeneratedReport& report,
        ReportExportFormat format,
        const std::filesystem::path& filePath) const override {
        if (filePath.empty()) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Export file path must not be empty.");
        }

        std::error_code ec;
        if (std::filesystem::exists(filePath, ec) && !ec) {
            if (std::filesystem::is_directory(filePath, ec) && !ec) {
                return Status::failure(ErrorCode::InvalidArgument,
                                       "Export target path is a directory: " + utf8::pathToUtf8(filePath));
            }
            if (isFileReadOnly(filePath)) {
                return Status::failure(
                    ErrorCode::ReadOnlyFile,
                    "Cannot export report: target file is read-only: " + utf8::pathToUtf8(filePath));
            }
        }

        const auto parent = filePath.parent_path();
        if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
            std::filesystem::create_directories(parent, ec);
            if (ec) {
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to create directory '" + utf8::pathToUtf8(parent) + "': " + ec.message());
            }
        }

        const std::string content = formatReport(report, format);
        const std::filesystem::path tmpPath = makeUniqueTempPath(filePath);
        {
            std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to open temporary file for writing: " + utf8::pathToUtf8(tmpPath));
            }
            ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
            ofs.flush();
            if (!ofs.good()) {
                ofs.close();
                std::error_code rmEc;
                std::filesystem::remove(tmpPath, rmEc);
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to write data to temporary file: " + utf8::pathToUtf8(tmpPath));
            }
            ofs.close();
        }

        ec.clear();
        std::filesystem::rename(tmpPath, filePath, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(tmpPath, rmEc);
            return Status::failure(
                ErrorCode::IoError,
                "Failed to replace target file '" + utf8::pathToUtf8(filePath) + "': " + ec.message());
        }

        return Status::success();
    }

    std::vector<ZonePressureMarker> buildZonePressureMarkers(
        const Project& project,
        const HydraulicDesignReport& designReport,
        const std::vector<EntityId>& selectedValveIds,
        const PressureLimitMarkerSettings& settings) const override {
        std::unordered_set<EntityId> filterSet(selectedValveIds.begin(), selectedValveIds.end());
        const bool applyFilter = !filterSet.empty();
        const std::string pressSym = pressureUnitSymbol(project.units.pressure);

        std::vector<ZonePressureMarker> markers;
        for (const auto& zone : designReport.zones) {
            if (applyFilter && !filterSet.contains(zone.controlValveId)) {
                continue;
            }

            struct Candidate {
                const OutletHydraulicResult* result = nullptr;
                Point2D pos;
            };
            std::vector<Candidate> candidates;
            for (const auto& outletRes : zone.outletResults) {
                if (!outletRes.connected) {
                    continue;
                }
                const EntityVariant* ent = project.findEntity(outletRes.outletId);
                if (!ent) {
                    continue;
                }
                const auto* outletEnt = std::get_if<OutletEntity>(ent);
                if (!outletEnt) {
                    continue;
                }
                candidates.push_back(Candidate{&outletRes, outletEnt->position});
            }

            if (candidates.empty()) {
                continue;
            }

            auto pickClosest = [&](double targetPressureM, bool pickMinOnFallback) -> const Candidate& {
                constexpr double kMatchTol = 1e-6;
                const Candidate* best = nullptr;
                double bestDiff = std::numeric_limits<double>::infinity();
                for (const auto& cand : candidates) {
                    const double diff = std::fabs(cand.result->actualPressureM - targetPressureM);
                    if (diff <= kMatchTol && diff < bestDiff - 1e-12) {
                        bestDiff = diff;
                        best = &cand;
                    }
                }
                if (best != nullptr) {
                    return *best;
                }
                best = &candidates.front();
                for (std::size_t i = 1; i < candidates.size(); ++i) {
                    const bool better = pickMinOnFallback
                                            ? (candidates[i].result->actualPressureM < best->result->actualPressureM)
                                            : (candidates[i].result->actualPressureM > best->result->actualPressureM);
                    if (better) {
                        best = &candidates[i];
                    }
                }
                return *best;
            };

            const Candidate& minCand = pickClosest(zone.minActualOutletPressureM, true);
            const Candidate& maxCand = pickClosest(zone.maxActualOutletPressureM, false);
            const bool sameOutlet = (minCand.result->outletId == maxCand.result->outletId);

            ZonePressureMarker minMarker;
            minMarker.controlValveId = zone.controlValveId;
            minMarker.zoneName = zone.zoneName;
            minMarker.outletId = minCand.result->outletId;
            minMarker.position = minCand.pos;
            if (sameOutlet) {
                minMarker.position.y -= settings.offsetWorldM;
            }
            minMarker.isMaxPressure = false;
            minMarker.pressureM = minCand.result->actualPressureM;
            minMarker.formattedLabel =
                "Min: " + formatPressureFromM(minMarker.pressureM, project.units) + " " + pressSym;

            ZonePressureMarker maxMarker;
            maxMarker.controlValveId = zone.controlValveId;
            maxMarker.zoneName = zone.zoneName;
            maxMarker.outletId = maxCand.result->outletId;
            maxMarker.position = maxCand.pos;
            if (sameOutlet) {
                maxMarker.position.y += settings.offsetWorldM;
            }
            maxMarker.isMaxPressure = true;
            maxMarker.pressureM = maxCand.result->actualPressureM;
            maxMarker.formattedLabel =
                "Max: " + formatPressureFromM(maxMarker.pressureM, project.units) + " " + pressSym;

            if (settings.showMinPressure) {
                markers.push_back(std::move(minMarker));
            }
            if (settings.showMaxPressure) {
                markers.push_back(std::move(maxMarker));
            }
        }

        return markers;
    }

private:
    static void buildPipeTableReport(
        GeneratedReport& report,
        const Project& project,
        const HydraulicDesignReport& designReport,
        PipeNetworkRole targetRole,
        bool isFull,
        const char* titleText) {
        report.title = titleText;
        const UnitSettings& u = project.units;
        const std::string lenSym = lengthUnitSymbol(u.distance);
        const std::string flowSym = flowUnitSymbol(u.flow);
        const std::string velSym = (u.velocity == VelocityUnit::FeetPerSecond) ? "ft/s" : "m/s";
        const std::string pSym = pressureUnitSymbol(u.pressure);

        // formatFixed: no "-0.00" for tiny negatives, "-" instead of "nan"/"inf".
        auto fmtVal = [](double val, int dec) { return formatFixed(val, dec); };

        ReportElevationResolver elevResolver(project);
        auto nodeElev = [&](EntityId nid) -> double {
            return elevResolver.resolve(nid);
        };

        ReportSection sec;
        sec.title = titleText;
        if (isFull) {
            sec.columns = {
                {"pipe_id", "Pipe ID", true},
                {"catalog_id", "Catalog Pipe", false},
                {"length", "Length (" + lenSym + ")", true},
                {"flow", "Flow (" + flowSym + ")", true},
                {"velocity", "Velocity (" + velSym + ")", true},
                {"headloss", "Headloss (" + pSym + ")", true},
                {"elev_chg", "Elev. Chg (" + lenSym + ")", true},
                {"flag", "Flag", false},
            };
        } else {
            sec.columns = {
                {"pipe_id", "Pipe ID", true},
                {"catalog_id", "Catalog Pipe", false},
                {"length", "Length (" + lenSym + ")", true},
                {"flow", "Flow (" + flowSym + ")", true},
                {"start_p", "Start P (" + pSym + ")", true},
                {"end_p", "End P (" + pSym + ")", true},
                {"start_z", "Start Z (" + lenSym + ")", true},
                {"end_z", "End Z (" + lenSym + ")", true},
                {"flag", "Flag", false},
            };
        }

        for (const auto& pr : designReport.pipeResults) {
            if (pr.role != targetRole) {
                continue;
            }
            const auto& h = pr.hydraulic;
            std::string flag;
            if (pr.hasNegativePressure) flag += "-";
            if (pr.zeroFlowSentinel) flag += "0";
            if (pr.exceedsMaxVelocity) flag += "V";
            if (pr.exceedsAllowablePressure) flag += "P";

            const double len = convertLength(h.length3dM > 0.0 ? h.length3dM : h.length2dM,
                                             LengthUnit::Meter, u.distance);
            const double flow = convertFlow(h.flowLs, FlowUnit::LitersPerSecond, u.flow);

            ReportRow row;
            if (isFull) {
                const double vel = convertVelocity(h.velocityMs, VelocityUnit::MetersPerSecond, u.velocity);
                const double hl = convertPressure(h.headlossM, PressureUnit::MeterHead, u.pressure);
                const double dz = convertLength(h.elevationChangeM, LengthUnit::Meter, u.distance);
                row.cells = {
                    std::to_string(pr.pipeId),
                    pr.assignedCatalogPipeId,
                    fmtVal(len, 2),
                    fmtVal(flow, 2),
                    fmtVal(vel, 2),
                    fmtVal(hl, 3),
                    fmtVal(dz, 2),
                    flag,
                };
            } else {
                const EntityVariant* pe = project.findEntity(pr.pipeId);
                const auto* pipeEnt = pe ? std::get_if<PipeEntity>(pe) : nullptr;
                const double zStart = pipeEnt ? convertLength(nodeElev(pipeEnt->startNodeId), LengthUnit::Meter, u.distance) : 0.0;
                const double zEnd = pipeEnt ? convertLength(nodeElev(pipeEnt->endNodeId), LengthUnit::Meter, u.distance) : 0.0;
                const double pStart = convertPressure(h.startPressureM, PressureUnit::MeterHead, u.pressure);
                const double pEnd = convertPressure(h.endPressureM, PressureUnit::MeterHead, u.pressure);
                row.cells = {
                    std::to_string(pr.pipeId),
                    pr.assignedCatalogPipeId,
                    fmtVal(len, 2),
                    fmtVal(flow, 2),
                    fmtVal(pStart, 2),
                    fmtVal(pEnd, 2),
                    fmtVal(zStart, 2),
                    fmtVal(zEnd, 2),
                    flag,
                };
            }
            sec.rows.push_back(std::move(row));
        }

        if (targetRole == PipeNetworkRole::Zone) {
            bool sawNominalSdr = false;
            for (const auto& [tid, ent] : project.entities) {
                const auto* tape = std::get_if<TapeEntity>(&ent);
                if (tape == nullptr || tape->vertices.size() < 2) {
                    continue;
                }
                const TapeCatalogItem* tCat = nullptr;
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tape->catalogTapeId) {
                        tCat = &tc;
                        break;
                    }
                }
                double len2d = 0.0;
                for (std::size_t i = 1; i < tape->vertices.size(); ++i) {
                    len2d += std::hypot(tape->vertices[i].x - tape->vertices[i - 1].x,
                                        tape->vertices[i].y - tape->vertices[i - 1].y);
                }
                double lenM = len2d;
                double flowLs = 0.0;
                double pStart = tape->inletPressureM;
                double pEnd = tape->inletPressureM;
                std::string flag = "T";
                if (tape->hydraulicResult.has_value() && tape->hydraulicResult->converged) {
                    lenM = tape->hydraulicResult->totalLength3dM > 0.0
                               ? tape->hydraulicResult->totalLength3dM
                               : tape->hydraulicResult->totalLength2dM;
                    flowLs = tape->hydraulicResult->totalFlowLs;
                    pStart = tape->hydraulicResult->inletPressureActualM;
                    pEnd = tape->hydraulicResult->minEmitterPressureM;
                    if (tape->hydraulicResult->inletOutOfTolerance) flag += "P";
                } else if (tCat != nullptr) {
                    double sdr = tCat->nominalSdrLphPer100m;
                    if (sdr <= 0.0 && tCat->emitterConstantK > 0.0 && tCat->emitterSpacingM > 0.0) {
                        const double pNom = tape->inletPressureM > 0.0
                                                ? tape->inletPressureM
                                                : tCat->defaultInletPressureM;
                        if (pNom > 0.0) {
                            const double qEmitLh =
                                tCat->emitterConstantK * std::pow(pNom, tCat->emitterIndexN);
                            sdr = computeTapeNominalSdrLphPer100m(qEmitLh, tCat->emitterSpacingM);
                        }
                    }
                    if (sdr > 0.0) {
                        flowLs = ((len2d / 100.0) * sdr) / 3600.0;
                        sawNominalSdr = true;
                        flag += "S";
                    }
                }
                const double lenDisp = convertLength(lenM, LengthUnit::Meter, u.distance);
                const double flowDisp = convertFlow(flowLs, FlowUnit::LitersPerSecond, u.flow);
                ReportRow row;
                if (isFull) {
                    const double hlDisp = convertPressure(
                        std::max(0.0, pStart - pEnd), PressureUnit::MeterHead, u.pressure);
                    const double velMs = (tCat != nullptr && tCat->actualDiameterMm > 0.0)
                                             ? computePipeVelocityMs(flowLs / 1000.0,
                                                                     tCat->actualDiameterMm)
                                             : 0.0;
                    const double velDisp =
                        convertVelocity(velMs, VelocityUnit::MetersPerSecond, u.velocity);
                    row.cells = {
                        std::to_string(tid),
                        tape->catalogTapeId,
                        fmtVal(lenDisp, 2),
                        fmtVal(flowDisp, 2),
                        fmtVal(velDisp, 2),
                        fmtVal(hlDisp, 3),
                        fmtVal(0.0, 2),
                        flag,
                    };
                } else {
                    const double zStart = convertLength(nodeElev(tape->startNodeId),
                                                        LengthUnit::Meter, u.distance);
                    row.cells = {
                        std::to_string(tid),
                        tape->catalogTapeId,
                        fmtVal(lenDisp, 2),
                        fmtVal(flowDisp, 2),
                        fmtVal(convertPressure(pStart, PressureUnit::MeterHead, u.pressure), 2),
                        fmtVal(convertPressure(pEnd, PressureUnit::MeterHead, u.pressure), 2),
                        fmtVal(zStart, 2),
                        fmtVal(zStart, 2),
                        flag,
                    };
                }
                sec.rows.push_back(std::move(row));
            }
            if (sawNominalSdr) {
                sec.notes.push_back(
                    "Unsolved tape lateral flow shown using Nominal SDR (L/h per 100 m).");
            }
        }

        if (sec.rows.empty()) {
            sec.notes.push_back("No pipes found for this network role.");
        }
        report.sections.push_back(std::move(sec));
    }

    static void buildDesignSummary(GeneratedReport& report,
                                   const Project& project,
                                   const HydraulicDesignReport& designReport) {
        const auto& units = project.units;
        const std::string flowSym = flowUnitSymbol(units.flow);
        const std::string pressSym = pressureUnitSymbol(units.pressure);

        report.title = "Design Summary";

        ReportSection section;
        section.title = "Design Summary";
        section.metadata = {
            {"Project Name", project.metadata.projectName},
            {"Units", report.activeUnitsSummary},
            {"Flat Project", designReport.isFlatProject ? "Yes" : "No"},
            {"Converged", designReport.converged ? "Yes" : "No"},
            {"Total Zones", std::to_string(designReport.zones.size())}
        };
        section.columns = {
            {"zone_name", "Zone Name", false},
            {"total_zone_flow", "Total Zone Flow (" + flowSym + ")", true},
            {"min_allow_pressure", "Min Allowable Pressure (" + pressSym + ")", true},
            {"max_allow_pressure", "Max Allowable Pressure (" + pressSym + ")", true},
            {"allow_variation_pct", "Allowable Variation (%)", true},
            {"actual_variation_pct", "Actual Variation (%)", true},
            {"worst_norm_dev", "Worst Norm. Deviation", true},
            {"present_valve_ds_pressure", "Present Valve DS Pressure (" + pressSym + ")", true},
            {"valve_headloss", "Valve Headloss (" + pressSym + ")", true},
            {"required_valve_ds_pressure", "Required Valve DS Pressure (" + pressSym + ")", true},
            {"present_min_outlet_pressure", "Present Min Outlet Pressure (" + pressSym + ")", true},
            {"present_max_outlet_pressure", "Present Max Outlet Pressure (" + pressSym + ")", true},
            {"valve_description", "Valve Description", false},
            {"zone_head_ds", "Zone Head (D/S) (" + pressSym + ")", true},
            {"zone_head_us", "Zone Head (U/S) (" + pressSym + ")", true}
        };

        for (const auto& zone : designReport.zones) {
            ReportRow row;
            row.cells.reserve(section.columns.size());
            row.cells.push_back(zone.zoneName);
            row.cells.push_back(formatFlowFromLs(resolveZoneFlowLs(zone), units));

            if (zone.mixedLimits) {
                const std::string mixedText = "mixed limits";
                row.cells.push_back(mixedText);
                row.cells.push_back(mixedText);
                row.cells.push_back(mixedText);
                row.cells.push_back(mixedText);
            } else {
                row.cells.push_back(formatPressureFromM(zone.minAllowableOutletPressureM, units));
                row.cells.push_back(std::isfinite(zone.maxAllowableOutletPressureM)
                                        ? formatPressureFromM(zone.maxAllowableOutletPressureM, units)
                                        : std::string("\xE2\x80\x94"));  // unset/no limit: em dash
                row.cells.push_back(formatFixed(zone.allowableVariationPct, 2));
                row.cells.push_back(formatFixed(zone.actualVariationPct, 2));
            }

            row.cells.push_back(formatFixed(zone.worstNormalizedDeviation, 3));
            row.cells.push_back(formatPressureFromM(zone.presentValveDownstreamPressureM, units));
            row.cells.push_back(formatPressureFromM(zone.valveHeadlossM, units));
            row.cells.push_back(formatPressureFromM(zone.requiredValveDownstreamPressureM, units));
            row.cells.push_back(formatPressureFromM(zone.minActualOutletPressureM, units));
            row.cells.push_back(formatPressureFromM(zone.maxActualOutletPressureM, units));
            // Out-of-range markers: append *** to violating actual values.
            if (!zone.mixedLimits) {
                constexpr double kEps = 1e-6;
                if (zone.allowableVariationPct > 0.0 &&
                    zone.actualVariationPct > zone.allowableVariationPct + kEps) {
                    row.cells[5] += " ***";
                }
                if (zone.minActualOutletPressureM < zone.minAllowableOutletPressureM - kEps) {
                    row.cells[10] += " ***";
                }
                if (zone.maxActualOutletPressureM > zone.maxAllowableOutletPressureM + kEps) {
                    row.cells[11] += " ***";
                }
            }
            std::string valveDescription;
            if (const auto* cvEnt = std::get_if<ControlValveEntity>(project.findEntity(zone.controlValveId))) {
                for (const auto& vc : project.catalog.valves) {
                    if (vc.base.id == cvEnt->catalogValveId) {
                        valveDescription = vc.base.description;
                        break;
                    }
                }
            }
            row.cells.push_back(valveDescription);
            row.cells.push_back(formatPressureFromM(zone.presentValveDownstreamPressureM, units));
            row.cells.push_back(formatPressureFromM(
                zone.presentValveDownstreamPressureM + zone.valveHeadlossM, units));
            section.rows.push_back(std::move(row));
        }

        if (!designReport.converged) {
            section.notes.push_back("Hydraulic design did not converge within the iteration limit.");
        }
        if (designReport.zones.empty()) {
            section.notes.push_back("No control-valve zones present in design report.");
        }
        appendDiagnosticNotes(designReport.diagnostics, section.notes);

        report.sections.push_back(std::move(section));

        // FH-P2-19 / FH-P3-05: Outlet Locations (X,Y) summary section.
        std::vector<std::pair<EntityId, const OutletEntity*>> outlets;
        for (const auto& [uid, ent] : project.entities) {
            if (const auto* outlet = std::get_if<OutletEntity>(&ent)) {
                outlets.emplace_back(uid, outlet);
            }
        }
        if (!outlets.empty()) {
            std::unordered_map<EntityId, std::string> outletZoneName;
            for (const auto& zone : designReport.zones) {
                for (const auto& oRes : zone.outletResults) {
                    outletZoneName.emplace(oRes.outletId, zone.zoneName);
                }
            }
            ReportElevationResolver elevResolver(project);
            const std::string distSym = lengthUnitSymbol(units.distance);
            ReportSection locSec;
            locSec.title = "Outlet Locations (X,Y)";
            locSec.columns = {
                {"outlet_id", "Outlet ID", true},
                {"zone_name", "Zone Name", false},
                {"x", "X (" + distSym + ")", true},
                {"y", "Y (" + distSym + ")", true},
                {"z", "Z (" + distSym + ")", true}
            };
            for (const auto& [oid, outlet] : outlets) {
                const Point2D disp = project.workspace.userOriginEnabled
                                         ? Point2D{outlet->position.x - project.workspace.userOrigin.x,
                                                   outlet->position.y - project.workspace.userOrigin.y}
                                         : outlet->position;
                const double xDisp = convertLength(disp.x, LengthUnit::Meter, units.distance);
                const double yDisp = convertLength(disp.y, LengthUnit::Meter, units.distance);
                const double zDisp = convertLength(elevResolver.resolve(oid),
                                                   LengthUnit::Meter, units.distance);
                std::string zName;
                if (auto it = outletZoneName.find(oid); it != outletZoneName.end()) {
                    zName = it->second;
                }
                ReportRow row;
                row.cells = {
                    std::to_string(oid),
                    zName,
                    formatFixed(xDisp, 2),
                    formatFixed(yDisp, 2),
                    formatFixed(zDisp, 2)
                };
                locSec.rows.push_back(std::move(row));
            }
            report.sections.push_back(std::move(locSec));
        }
    }

    static void buildSystemDuty(GeneratedReport& report,
                                const Project& project,
                                const HydraulicDesignReport& designReport) {
        const auto& units = project.units;
        const std::string flowSym = flowUnitSymbol(units.flow);
        const std::string pressSym = pressureUnitSymbol(units.pressure);
        const std::string supplyName = lookupWaterSupplyName(project);

        report.title = "System Duty Report";

        ReportSection section;
        section.title = "System Duty Report";
        section.metadata = {
            {"Project Name", project.metadata.projectName},
            {"Units", report.activeUnitsSummary},
            {"Water Supply", supplyName},
            {"Total Duties", std::to_string(designReport.systemDutyRows.size())}
        };
        section.columns = {
            {"water_supply", "Water Supply", false},
            {"duty_no", "Duty No", true},
            {"zone_name", "Zone Name", false},
            {"time_on", "Time On", true},
            {"time_off", "Time Off", true},
            {"required_pressure", "Required Pressure (" + pressSym + ")", true},
            {"available_pressure", "Available Pressure (" + pressSym + ")", true},
            {"flow", "Flow (" + flowSym + ")", true}
        };

        for (const auto& duty : designReport.systemDutyRows) {
            ReportRow row;
            row.cells.reserve(section.columns.size());
            row.cells.push_back(supplyName);
            row.cells.push_back(std::to_string(duty.dutyNo));
            row.cells.push_back(duty.zoneName);
            row.cells.push_back(formatRunTime(duty.timeOn));
            row.cells.push_back(formatRunTime(duty.timeOff));
            row.cells.push_back(formatPressureFromM(duty.requiredPressureM, units));
            row.cells.push_back(formatPressureFromM(duty.availablePressureM, units));
            row.cells.push_back(formatFlowFromLs(duty.flowLs, units));
            section.rows.push_back(std::move(row));
        }

        if (designReport.systemDutyRows.empty()) {
            section.notes.push_back("No system duty rows present in design report.");
        }
        appendDiagnosticNotes(designReport.diagnostics, section.notes);

        report.sections.push_back(std::move(section));
    }

    static void buildZoneFlow(GeneratedReport& report,
                              const Project& project,
                              const HydraulicDesignReport& designReport) {
        const auto& units = project.units;
        const std::string flowSym = flowUnitSymbol(units.flow);
        const std::string precipSym = precipitationUnitSymbol(units.precipitation);

        auto areaEngine = createIrrigationAreaEngine();
        const auto areaSummaries = areaEngine->computeAllAreaSummaries(project);

        // Index area maxIntensityMmh by areaId for quick lookup.
        std::unordered_map<EntityId, double> maxIntensityByAreaId;
        for (const auto& [id, ent] : project.entities) {
            if (const auto* area = std::get_if<IrrigationAreaEntity>(&ent)) {
                maxIntensityByAreaId[id] = area->maxIntensityMmh;
            }
        }

        std::unordered_map<EntityId, ZonePrecipStats> statsByValve;
        for (const auto& areaSummary : areaSummaries) {
            double maxIntensity = 0.0;
            if (auto it = maxIntensityByAreaId.find(areaSummary.areaId);
                it != maxIntensityByAreaId.end()) {
                maxIntensity = it->second;
            }
            for (const auto& alloc : areaSummary.zoneAllocations) {
                if (alloc.controlValveId == kInvalidEntityId) {
                    continue;
                }
                auto& st = statsByValve[alloc.controlValveId];
                st.hasArea = true;
                st.weightedFlowLh += alloc.zoneFlowLh;
                st.weightedContribAreaM2 += alloc.contributingAreaM2;
                st.fallbackPrecipMmh = areaSummary.precipitationRateMmh;
                if (maxIntensity > 0.0) {
                    if (!st.hasMaxIntensity || maxIntensity < st.minPositiveMaxIntensityMmh) {
                        st.minPositiveMaxIntensityMmh = maxIntensity;
                        st.hasMaxIntensity = true;
                    }
                }
            }
            for (const auto& diag : areaSummary.diagnostics) {
                report.diagnostics.push_back(diag);
            }
        }

        report.title = "Zone Flow Report";

        ReportSection section;
        section.title = "Zone Flow Report";
        section.notes.push_back("Cycle Time is 1 day    Times are per cycle (dd:hh:mm)");
        section.metadata = {
            {"Project Name", project.metadata.projectName},
            {"Units", report.activeUnitsSummary},
            {"Total Zones", std::to_string(designReport.zones.size())},
            {"Irrigation Areas", std::to_string(areaSummaries.size())}
        };
        section.columns = {
            {"zone_name", "Zone Name", false},
            {"outlet_count", "# Outlets", true},
            {"flow", "Flow (" + flowSym + ")", true},
            {"operating_time", "Operating Time", true},
            {"precip_rate", "Precip. Rate (" + precipSym + ")", true},
            {"max_precip_rate", "Maximum Precip. Rate (" + precipSym + ")", true}
        };

        // Compute tape nominal SDR flows per zone for fallback reporting (M13).
        std::unordered_map<EntityId, double> tapeNominalLsByValve;
        double totalProjectTapeNominalLs = 0.0;
        {
            std::unordered_map<EntityId, std::vector<std::pair<EntityId, EntityId>>> adj;
            for (const auto& [uid, ent] : project.entities) {
                if (const auto* pipe = std::get_if<PipeEntity>(&ent)) {
                    adj[pipe->startNodeId].push_back({uid, pipe->endNodeId});
                    if (pipe->endNodeId != pipe->startNodeId) {
                        adj[pipe->endNodeId].push_back({uid, pipe->startNodeId});
                    }
                }
            }
            std::unordered_map<EntityId, EntityId> nodeToValve;
            for (const auto& [uid, ent] : project.entities) {
                if (!std::holds_alternative<ControlValveEntity>(ent)) {
                    continue;
                }
                std::vector<EntityId> stack;
                std::unordered_set<EntityId> vis;
                stack.push_back(uid);
                vis.insert(uid);
                while (!stack.empty()) {
                    const EntityId cur = stack.back();
                    stack.pop_back();
                    auto itAdj = adj.find(cur);
                    if (itAdj == adj.end()) continue;
                    for (const auto& [pid, nxt] : itAdj->second) {
                        const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pid));
                        if (pipe == nullptr || pipe->networkRole == PipeNetworkRole::Mainline) {
                            continue;
                        }
                        if (vis.contains(nxt)) continue;
                        const EntityVariant* ne = project.findEntity(nxt);
                        if (ne == nullptr) continue;
                        const EntityType nt = getEntityType(*ne);
                        if (nt == EntityType::ControlValve || nt == EntityType::WaterSupply) {
                            continue;
                        }
                        vis.insert(nxt);
                        nodeToValve[nxt] = uid;
                        stack.push_back(nxt);
                    }
                }
            }
            for (const auto& [tid, ent] : project.entities) {
                const auto* tape = std::get_if<TapeEntity>(&ent);
                if (tape == nullptr || tape->vertices.size() < 2) {
                    continue;
                }
                const TapeCatalogItem* tCat = nullptr;
                for (const auto& tc : project.catalog.tapes) {
                    if (tc.base.id == tape->catalogTapeId) {
                        tCat = &tc;
                        break;
                    }
                }
                if (tCat == nullptr) continue;
                double sdr = tCat->nominalSdrLphPer100m;
                if (sdr <= 0.0 && tCat->emitterConstantK > 0.0 && tCat->emitterSpacingM > 0.0) {
                    const double pNom = tape->inletPressureM > 0.0
                                            ? tape->inletPressureM
                                            : tCat->defaultInletPressureM;
                    if (pNom > 0.0) {
                        const double qEmitLh =
                            tCat->emitterConstantK * std::pow(pNom, tCat->emitterIndexN);
                        sdr = computeTapeNominalSdrLphPer100m(qEmitLh, tCat->emitterSpacingM);
                    }
                }
                if (sdr <= 0.0) continue;
                double len2d = 0.0;
                for (std::size_t i = 1; i < tape->vertices.size(); ++i) {
                    len2d += std::hypot(tape->vertices[i].x - tape->vertices[i - 1].x,
                                        tape->vertices[i].y - tape->vertices[i - 1].y);
                }
                const double qLs = ((len2d / 100.0) * sdr) / 3600.0;
                totalProjectTapeNominalLs += qLs;
                if (auto vit = nodeToValve.find(tape->startNodeId); vit != nodeToValve.end()) {
                    tapeNominalLsByValve[vit->second] += qLs;
                }
            }
        }

        for (const auto& zone : designReport.zones) {
            ReportRow row;
            row.cells.reserve(section.columns.size());
            row.cells.push_back(zone.zoneName);
            row.cells.push_back(std::to_string(zone.connectedOutletCount));
            double flowLs = resolveZoneFlowLs(zone);
            if (flowLs <= 0.0) {
                if (auto tit = tapeNominalLsByValve.find(zone.controlValveId);
                    tit != tapeNominalLsByValve.end()) {
                    flowLs = tit->second;
                }
            }
            row.cells.push_back(formatFlowFromLs(flowLs, units));
            row.cells.push_back(formatRunTimeDdHhMm(zone.runTime));

            if (auto it = statsByValve.find(zone.controlValveId);
                it != statsByValve.end() && it->second.hasArea) {
                const auto& st = it->second;
                const double precipMmh =
                    (st.weightedContribAreaM2 > 1e-12)
                        ? (st.weightedFlowLh / st.weightedContribAreaM2)
                        : st.fallbackPrecipMmh;
                row.cells.push_back(formatPrecipFromMmh(precipMmh, units));
                if (st.hasMaxIntensity) {
                    row.cells.push_back(formatPrecipFromMmh(st.minPositiveMaxIntensityMmh, units));
                } else {
                    row.cells.push_back("-");
                }
            } else {
                row.cells.push_back("-");
                row.cells.push_back("-");
            }
            section.rows.push_back(std::move(row));
        }

        if (totalProjectTapeNominalLs > 0.0) {
            section.notes.push_back(
                "Tape Nominal SDR flow total: " +
                formatFlowFromLs(totalProjectTapeNominalLs, units) + " " + flowSym + ".");
        }
        if (areaSummaries.empty()) {
            section.notes.push_back("No Irrigation Areas defined; precipitation rates are shown as '-'.");
        }
        appendDiagnosticNotes(report.diagnostics, section.notes);

        report.sections.push_back(std::move(section));
    }

    static void buildWaterRequirements(GeneratedReport& report,
                                       const Project& project) {
        const auto& units = project.units;
        const std::string flowSym = flowUnitSymbol(units.flow);
        const std::string areaSym = areaUnitSymbol(units.area);
        const std::string depthSym = lengthUnitSymbol(depthUnitForSettings(units));
        const std::string volSym = volumeUnitSymbol(units.volume);

        auto areaEngine = createIrrigationAreaEngine();
        const auto areaSummaries = areaEngine->computeAllAreaSummaries(project);

        report.title = "Water Requirements";

        ReportSection section;
        section.title = "Water Requirements";
        section.metadata = {
            {"Project Name", project.metadata.projectName},
            {"Units", report.activeUnitsSummary},
            {"Irrigation Areas", std::to_string(areaSummaries.size())}
        };
        section.columns = {
            {"area_name", "Area Name", false},
            {"zone_name", "Zone Name", false},
            {"flow", "Flow (" + flowSym + ")", true},
            {"contrib_area", "Contrib. Area (" + areaSym + ")", true},
            {"depth_app", "Depth App. (" + depthSym + ")", true},
            {"depth_req", "Depth Req. (" + depthSym + ")", true},
            {"volume_app", "Volume App. (" + volSym + ")", true},
            {"volume_req", "Volume Req. (" + volSym + ")", true},
            {"run_time", "Run Time", true}
        };

        for (const auto& summary : areaSummaries) {
            for (const auto& diag : summary.diagnostics) {
                report.diagnostics.push_back(diag);
            }

            if (summary.zoneAllocations.empty()) {
                ReportRow row;
                row.cells.reserve(section.columns.size());
                row.cells.push_back(summary.areaName);
                row.cells.push_back("(unassigned)");
                row.cells.push_back(formatFlowFromLh(summary.totalFlowLh, units));
                row.cells.push_back(formatAreaFromM2(summary.netAreaM2, units));
                row.cells.push_back("-");
                row.cells.push_back(formatDepthFromM(summary.requiredDepthM, units));
                row.cells.push_back("-");
                row.cells.push_back(formatVolumeFromM3(summary.requiredVolumeM3, units));
                row.cells.push_back(formatRunTime(summary.recommendedRunTime));
                section.rows.push_back(std::move(row));
                continue;
            }

            for (const auto& alloc : summary.zoneAllocations) {
                ReportRow row;
                row.cells.reserve(section.columns.size());
                row.cells.push_back(summary.areaName);
                row.cells.push_back(alloc.zoneName);
                row.cells.push_back(formatFlowFromLh(alloc.zoneFlowLh, units));
                row.cells.push_back(formatAreaFromM2(alloc.contributingAreaM2, units));
                row.cells.push_back(formatDepthFromM(alloc.appliedDepthM, units));
                row.cells.push_back(formatDepthFromM(summary.requiredDepthM, units));
                row.cells.push_back(formatVolumeFromM3(alloc.appliedVolumeM3, units));
                row.cells.push_back(formatVolumeFromM3(summary.requiredVolumeM3, units));
                row.cells.push_back(formatRunTime(alloc.recommendedRunTime));
                section.rows.push_back(std::move(row));
            }
        }

        if (areaSummaries.empty()) {
            section.notes.push_back("No Irrigation Areas exist in the project.");
        }
        appendDiagnosticNotes(report.diagnostics, section.notes);

        report.sections.push_back(std::move(section));
    }
};

}  // namespace

std::unique_ptr<IHydraulicReportGenerator> createHydraulicReportGenerator() {
    return std::make_unique<HydraulicReportGenerator>();
}

}  // namespace irrigation::core
