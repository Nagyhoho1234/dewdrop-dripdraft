#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "fixture_builders.hpp"
#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

namespace {

constexpr double kPressureSymmetryTolM = 0.001;
constexpr double kFlowRelTol = 0.02;
constexpr double kPressureFormatTol = 0.15;
constexpr double kPercentFormatTol = 0.25;
constexpr double kAreaFormatTol = 0.2;
constexpr double kVolumeFormatTol = 0.05;
constexpr double kDepthMmFormatTol = 0.2;
constexpr double kPrecipFormatTol = 0.25;

[[nodiscard]] std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return s;
}

[[nodiscard]] std::string trimAscii(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

[[nodiscard]] bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    return toLowerAscii(haystack).find(toLowerAscii(needle)) != std::string::npos;
}

[[nodiscard]] std::optional<double> extractFirstNumber(const std::string& text) {
    const std::size_t len = text.size();
    for (std::size_t i = 0; i < len; ++i) {
        const char ch = text[i];
        const bool isSign = (ch == '-' || ch == '+') && i + 1 < len &&
                            (std::isdigit(static_cast<unsigned char>(text[i + 1])) ||
                             text[i + 1] == '.');
        const bool isDigit = std::isdigit(static_cast<unsigned char>(ch));
        const bool isDot = (ch == '.') && i + 1 < len &&
                           std::isdigit(static_cast<unsigned char>(text[i + 1]));
        if (isSign || isDigit || isDot) {
            const char* begin = text.c_str() + i;
            char* end = nullptr;
            const double val = std::strtod(begin, &end);
            if (end != begin) {
                return val;
            }
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::vector<double> extractAllNumbers(const std::string& text) {
    std::vector<double> values;
    const std::size_t len = text.size();
    std::size_t i = 0;
    while (i < len) {
        const char ch = text[i];
        const bool isSign = (ch == '-' || ch == '+') && i + 1 < len &&
                            (std::isdigit(static_cast<unsigned char>(text[i + 1])) ||
                             text[i + 1] == '.');
        const bool isDigit = std::isdigit(static_cast<unsigned char>(ch));
        const bool isDot = (ch == '.') && i + 1 < len &&
                           std::isdigit(static_cast<unsigned char>(text[i + 1]));
        if (isSign || isDigit || isDot) {
            const char* begin = text.c_str() + i;
            char* end = nullptr;
            const double val = std::strtod(begin, &end);
            if (end != begin) {
                values.push_back(val);
                i = static_cast<std::size_t>(end - text.c_str());
                continue;
            }
        }
        ++i;
    }
    return values;
}

[[nodiscard]] bool hasNumberNear(const std::string& text, double expected, double tol) {
    const auto nums = extractAllNumbers(text);
    for (double v : nums) {
        if (std::fabs(v - expected) <= tol) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::string joinRow(const ReportRow& row) {
    std::string out;
    for (std::size_t i = 0; i < row.cells.size(); ++i) {
        if (i > 0) {
            out += " | ";
        }
        out += row.cells[i];
    }
    return out;
}

[[nodiscard]] std::string joinReportText(const GeneratedReport& report) {
    std::ostringstream oss;
    oss << report.title << "\n" << report.projectName << "\n" << report.activeUnitsSummary << "\n";
    for (const auto& sec : report.sections) {
        oss << sec.title << "\n";
        for (const auto& [k, v] : sec.metadata) {
            oss << k << ": " << v << "\n";
        }
        for (const auto& col : sec.columns) {
            oss << col.key << " " << col.header << " | ";
        }
        oss << "\n";
        for (const auto& row : sec.rows) {
            oss << joinRow(row) << "\n";
        }
        for (const auto& note : sec.notes) {
            oss << note << "\n";
        }
    }
    return oss.str();
}

[[nodiscard]] std::optional<std::size_t> findColumnIndex(
    const ReportSection& sec,
    const std::vector<std::string>& includeAny,
    const std::vector<std::string>& excludeAny = {}) {
    for (std::size_t i = 0; i < sec.columns.size(); ++i) {
        const std::string combined = toLowerAscii(sec.columns[i].key + " " + sec.columns[i].header);
        bool excluded = false;
        for (const auto& ex : excludeAny) {
            if (combined.find(toLowerAscii(ex)) != std::string::npos) {
                excluded = true;
                break;
            }
        }
        if (excluded) {
            continue;
        }
        for (const auto& inc : includeAny) {
            if (combined.find(toLowerAscii(inc)) != std::string::npos) {
                return i;
            }
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<std::size_t> findColumnIndexAll(
    const ReportSection& sec,
    const std::vector<std::string>& requireAll,
    const std::vector<std::string>& excludeAny = {}) {
    for (std::size_t i = 0; i < sec.columns.size(); ++i) {
        const std::string combined = toLowerAscii(sec.columns[i].key + " " + sec.columns[i].header);
        bool excluded = false;
        for (const auto& ex : excludeAny) {
            if (combined.find(toLowerAscii(ex)) != std::string::npos) {
                excluded = true;
                break;
            }
        }
        if (excluded) {
            continue;
        }
        bool matchedAll = true;
        for (const auto& req : requireAll) {
            if (combined.find(toLowerAscii(req)) == std::string::npos) {
                matchedAll = false;
                break;
            }
        }
        if (matchedAll) {
            return i;
        }
    }
    return std::nullopt;
}

[[nodiscard]] const ReportRow* findRowContaining(const ReportSection& sec,
                                                 const std::string& needle) {
    for (const auto& row : sec.rows) {
        for (const auto& cell : row.cells) {
            if (containsInsensitive(cell, needle)) {
                return &row;
            }
        }
    }
    return nullptr;
}

[[nodiscard]] const ReportSection* findSectionWithRow(const GeneratedReport& report,
                                                      const std::string& needle) {
    for (const auto& sec : report.sections) {
        if (findRowContaining(sec, needle) != nullptr) {
            return &sec;
        }
    }
    return nullptr;
}

[[nodiscard]] std::string formatDurationHm(const RunTimeDuration& d) {
    std::ostringstream oss;
    oss << d.hours << ":" << (d.minutes < 10 ? "0" : "") << d.minutes;
    return oss.str();
}

[[nodiscard]] bool cellMatchesDuration(const std::string& cell, const RunTimeDuration& d) {
    const std::string padded = formatDurationHm(d);
    if (cell.find(padded) != std::string::npos) {
        return true;
    }
    std::ostringstream unpadded;
    unpadded << d.hours << ":" << d.minutes;
    if (cell.find(unpadded.str()) != std::string::npos) {
        return true;
    }
    return false;
}

[[nodiscard]] bool checkColumnOrRowValue(const ReportSection& sec,
                                         const ReportRow& row,
                                         const std::optional<std::size_t>& colIdx,
                                         double expected,
                                         double tol) {
    if (colIdx.has_value() && *colIdx < row.cells.size()) {
        const auto val = extractFirstNumber(row.cells[*colIdx]);
        if (val.has_value() && std::fabs(*val - expected) <= tol) {
            return true;
        }
    }
    // Verify column header matched when columns exist, otherwise fall back to row scan.
    if (!colIdx.has_value()) {
        return hasNumberNear(joinRow(row), expected, tol);
    }
    // Keep column check strict when column was explicitly identified.
    (void)sec;
    return false;
}

[[nodiscard]] std::string readFileBytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) {
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

[[nodiscard]] std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

// RFC-4180 CSV line parser supporting quoted commas and escaped "" quotes.
[[nodiscard]] bool parseCsvLine(const std::string& line, std::vector<std::string>& outFields) {
    outFields.clear();
    std::string field;
    bool inQuotes = false;
    bool fieldStartedQuoted = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    field.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.push_back(ch);
            }
        } else {
            if (ch == ',' ) {
                outFields.push_back(field);
                field.clear();
                fieldStartedQuoted = false;
            } else if (ch == '"') {
                if (!field.empty() || fieldStartedQuoted) {
                    return false;
                }
                inQuotes = true;
                fieldStartedQuoted = true;
            } else {
                field.push_back(ch);
            }
        }
    }
    if (inQuotes) {
        return false;
    }
    outFields.push_back(field);
    return true;
}

[[nodiscard]] bool validateCsvStructure(const std::string& csv,
                                        std::size_t minExpectedColumns,
                                        std::vector<std::vector<std::string>>* parsedRows = nullptr) {
    const auto lines = splitLines(csv);
    std::vector<std::vector<std::string>> tableRows;
    for (const auto& line : lines) {
        if (trimAscii(line).empty()) {
            continue;
        }
        std::vector<std::string> fields;
        if (!parseCsvLine(line, fields)) {
            return false;
        }
        if (fields.size() >= minExpectedColumns) {
            tableRows.push_back(std::move(fields));
        }
    }
    if (tableRows.empty()) {
        return false;
    }
    const std::size_t colCount = tableRows.front().size();
    for (const auto& r : tableRows) {
        if (r.size() != colCount) {
            return false;
        }
    }
    if (parsedRows) {
        *parsedRows = std::move(tableRows);
    }
    return true;
}

[[nodiscard]] bool validateTsvStructure(const std::string& tsv, std::size_t expectedColumns) {
    const auto lines = splitLines(tsv);
    const std::size_t expectedTabs = expectedColumns > 0 ? expectedColumns - 1 : 0;
    bool sawMatchingSection = false;
    bool inSection = false;
    std::size_t sectionTabs = 0;

    for (const auto& line : lines) {
        if (trimAscii(line).empty()) {
            inSection = false;
            continue;
        }
        const auto tabCount = static_cast<std::size_t>(std::count(line.begin(), line.end(), '\t'));
        if (tabCount == 0) {
            // Section heading or single-column metadata line delimits contiguous table blocks.
            inSection = false;
            continue;
        }
        if (!inSection) {
            inSection = true;
            sectionTabs = tabCount;
            if (tabCount == expectedTabs) {
                sawMatchingSection = true;
            }
        } else if (tabCount != sectionTabs) {
            return false;
        }
    }
    return sawMatchingSection;
}

[[nodiscard]] bool validateXmlWellFormed(const std::string& xml) {
    const std::string trimmed = trimAscii(xml);
    if (trimmed.rfind("<?xml", 0) != 0) {
        return false;
    }

    std::vector<std::string> stack;
    std::size_t i = 0;
    const std::size_t n = trimmed.size();
    bool sawRoot = false;

    while (i < n) {
        if (trimmed[i] != '<') {
            ++i;
            continue;
        }
        if (i + 1 >= n) {
            return false;
        }
        if (trimmed[i + 1] == '?') {
            const auto endDecl = trimmed.find("?>", i + 2);
            if (endDecl == std::string::npos) {
                return false;
            }
            i = endDecl + 2;
            continue;
        }
        if (trimmed.compare(i, 4, "<!--") == 0) {
            const auto endComment = trimmed.find("-->", i + 4);
            if (endComment == std::string::npos) {
                return false;
            }
            i = endComment + 3;
            continue;
        }
        if (trimmed.compare(i, 9, "<![CDATA[") == 0) {
            const auto endCdata = trimmed.find("]]>", i + 9);
            if (endCdata == std::string::npos) {
                return false;
            }
            i = endCdata + 3;
            continue;
        }
        const auto closePos = trimmed.find('>', i + 1);
        if (closePos == std::string::npos) {
            return false;
        }
        std::string tagBody = trimAscii(trimmed.substr(i + 1, closePos - i - 1));
        if (tagBody.empty()) {
            return false;
        }

        if (tagBody.front() == '/') {
            const std::string closeName = trimAscii(tagBody.substr(1));
            if (stack.empty() || stack.back() != closeName) {
                return false;
            }
            stack.pop_back();
        } else {
            const bool selfClosing = (tagBody.back() == '/');
            if (selfClosing) {
                tagBody.pop_back();
                tagBody = trimAscii(tagBody);
            }
            std::size_t nameEnd = 0;
            while (nameEnd < tagBody.size() &&
                   !std::isspace(static_cast<unsigned char>(tagBody[nameEnd]))) {
                ++nameEnd;
            }
            const std::string openName = tagBody.substr(0, nameEnd);
            if (openName.empty()) {
                return false;
            }
            sawRoot = true;
            if (!selfClosing) {
                stack.push_back(openName);
            }
        }
        i = closePos + 1;
    }

    return sawRoot && stack.empty();
}

[[nodiscard]] bool validateExportFormatContent(ReportExportFormat format,
                                               const std::string& content,
                                               std::size_t expectedColumns) {
    if (content.empty()) {
        return false;
    }
    switch (format) {
        case ReportExportFormat::Txt: {
            const auto lines = splitLines(content);
            return std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
                return !trimAscii(l).empty();
            });
        }
        case ReportExportFormat::Html: {
            const std::string lower = toLowerAscii(content);
            return lower.find("<!doctype html>") != std::string::npos &&
                   lower.find("<html") != std::string::npos &&
                   lower.find("<table") != std::string::npos &&
                   lower.find("</html>") != std::string::npos;
        }
        case ReportExportFormat::Rtf: {
            const std::string trimmed = trimAscii(content);
            return trimmed.rfind("{\\rtf1", 0) == 0 && trimmed.back() == '}';
        }
        case ReportExportFormat::Csv:
            return validateCsvStructure(content, std::max<std::size_t>(1, expectedColumns));
        case ReportExportFormat::Tsv:
            return validateTsvStructure(content, expectedColumns);
        case ReportExportFormat::Xml:
            return validateXmlWellFormed(content);
    }
    return false;
}

class ScopedTempFile {
public:
    explicit ScopedTempFile(std::filesystem::path path) : path_(std::move(path)) {}
    ~ScopedTempFile() {
        std::error_code ec;
        if (std::filesystem::exists(path_, ec)) {
            std::filesystem::permissions(
                path_,
                std::filesystem::perms::owner_write | std::filesystem::perms::group_write,
                std::filesystem::perm_options::add,
                ec);
            std::filesystem::remove(path_, ec);
        }
    }

    ScopedTempFile(const ScopedTempFile&) = delete;
    ScopedTempFile& operator=(const ScopedTempFile&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

[[nodiscard]] std::filesystem::path makeUniqueTempPath(const std::string& name) {
    return std::filesystem::temp_directory_path() / name;
}

[[nodiscard]] double distance2D(const Point2D& a, const Point2D& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

EntityId addPipe(Project& project,
                 EntityId startId,
                 EntityId endId,
                 PipeNetworkRole role,
                 bool computerSized = true) {
    PipeEntity p;
    p.base.layer = defaultLayerForEntityType(EntityType::Pipe);
    p.startNodeId = startId;
    p.endNodeId = endId;
    p.computerSized = computerSized;
    p.networkRole = role;
    return project.addEntity(p);
}

[[nodiscard]] const ZonePressureMarker* findMarker(
    const std::vector<ZonePressureMarker>& markers,
    EntityId valveId,
    bool isMax) {
    for (const auto& m : markers) {
        if (m.controlValveId == valveId && m.isMaxPressure == isMax) {
            return &m;
        }
    }
    return nullptr;
}

[[nodiscard]] double formatFlowInProjectUnits(const Project& project, double flowLs) {
    return convertFlow(flowLs, FlowUnit::LitersPerSecond, project.units.flow);
}

[[nodiscard]] double formatPressureInProjectUnits(const Project& project, double pressureM) {
    return convertPressure(pressureM, PressureUnit::MeterHead, project.units.pressure);
}

void verifyAt01ReportsAndMarkers(UnitPreset preset) {
    auto engine = createHydraulicDesignEngine();
    auto reporter = createHydraulicReportGenerator();
    REQUIRE(engine != nullptr);
    REQUIRE(reporter != nullptr);

    At01Result at01 = makeAt01SingleOutletProject(preset);
    Project& project = at01.project;

    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = false;
    opts.applyResultsToProject = true;
    opts.interpolateElevations = true;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{at01.controlValveId, {1, 0}}};

    const auto designRes = engine->runDesign(project, opts);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& design = *designRes.value;
    REQUIRE(design.zones.size() == 1);
    REQUIRE(design.systemDutyRows.size() == 1);

    const ZoneDesignSummary& zone = design.zones[0];
    const SystemDutyRow& duty = design.systemDutyRows[0];

    // 1. Design Summary Report
    const GeneratedReport summary = reporter->generateReport(
        HydraulicReportKind::DesignSummary, project, design);
    CHECK_EQ(summary.kind, HydraulicReportKind::DesignSummary);
    CHECK(!summary.sections.empty());
    CHECK(!summary.activeUnitsSummary.empty());

    const ReportSection* zoneSec = findSectionWithRow(summary, "Zone no. 1");
    REQUIRE(zoneSec != nullptr);
    const ReportRow* zoneRow = findRowContaining(*zoneSec, "Zone no. 1");
    REQUIRE(zoneRow != nullptr);
    CHECK(zoneRow->cells.size() == zoneSec->columns.size());

    const double expFlow = formatFlowInProjectUnits(project, zone.totalFlowLs);
    const double expValveLoss = formatPressureInProjectUnits(project, zone.valveHeadlossM);
    const double expPresentValveDs = formatPressureInProjectUnits(
        project, zone.presentValveDownstreamPressureM);
    const double expReqValveDs = formatPressureInProjectUnits(
        project, zone.requiredValveDownstreamPressureM);
    const double expMinActual = formatPressureInProjectUnits(project, zone.minActualOutletPressureM);
    const double expMaxActual = formatPressureInProjectUnits(project, zone.maxActualOutletPressureM);
    const double expMinAllow = formatPressureInProjectUnits(
        project, zone.minAllowableOutletPressureM);
    const double expMaxAllow = formatPressureInProjectUnits(
        project, zone.maxAllowableOutletPressureM);

    const double flowTol = (preset == UnitPreset::US) ? 0.05 : 0.15;
    const auto flowCol = findColumnIndex(*zoneSec, {"flow"});
    const auto allowVarCol = findColumnIndexAll(*zoneSec, {"allow", "var"});
    const auto actualVarCol = findColumnIndexAll(*zoneSec, {"actual", "var"});
    const auto valveLossCol = findColumnIndexAll(*zoneSec, {"valve", "loss"});
    const auto reqPressCol = findColumnIndexAll(*zoneSec, {"req", "press"});
    const auto presValveCol = findColumnIndexAll(*zoneSec, {"present", "valve"});
    const auto minActualCol = findColumnIndexAll(*zoneSec, {"min", "actual"});
    const auto maxActualCol = findColumnIndexAll(*zoneSec, {"max", "actual"});
    const auto minAllowCol = findColumnIndexAll(*zoneSec, {"min", "allow"}, {"var"});
    const auto maxAllowCol = findColumnIndexAll(*zoneSec, {"max", "allow"}, {"var"});

    CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, flowCol, expFlow, flowTol));
    CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, allowVarCol, zone.allowableVariationPct,
                                kPercentFormatTol));
    CHECK_NEAR(zone.allowableVariationPct, 14.11, 0.2);
    CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, actualVarCol, 0.0, 0.05));
    CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, valveLossCol, expValveLoss, kPressureFormatTol));
    CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, reqPressCol, expReqValveDs, kPressureFormatTol));
    if (presValveCol.has_value()) {
        CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, presValveCol, expPresentValveDs,
                                    kPressureFormatTol));
    } else {
        CHECK(hasNumberNear(joinRow(*zoneRow), expPresentValveDs, kPressureFormatTol));
    }
    if (minActualCol.has_value()) {
        CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, minActualCol, expMinActual,
                                    kPressureFormatTol));
    } else {
        CHECK(hasNumberNear(joinRow(*zoneRow), expMinActual, kPressureFormatTol));
    }
    if (maxActualCol.has_value()) {
        CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, maxActualCol, expMaxActual,
                                    kPressureFormatTol));
    } else {
        CHECK(hasNumberNear(joinRow(*zoneRow), expMaxActual, kPressureFormatTol));
    }
    if (minAllowCol.has_value()) {
        CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, minAllowCol, expMinAllow,
                                    kPressureFormatTol));
    }
    if (maxAllowCol.has_value()) {
        CHECK(checkColumnOrRowValue(*zoneSec, *zoneRow, maxAllowCol, expMaxAllow,
                                    kPressureFormatTol));
    }

    // 2. System Duty Report
    const GeneratedReport dutyReport = reporter->generateReport(
        HydraulicReportKind::SystemDuty, project, design);
    CHECK_EQ(dutyReport.kind, HydraulicReportKind::SystemDuty);
    CHECK(!dutyReport.sections.empty());

    const ReportSection* dutySec = findSectionWithRow(dutyReport, "Zone no. 1");
    REQUIRE(dutySec != nullptr);
    const ReportRow* dutyRow = findRowContaining(*dutySec, "Zone no. 1");
    REQUIRE(dutyRow != nullptr);
    CHECK(dutyRow->cells.size() == dutySec->columns.size());

    const auto dutyNoCol = findColumnIndex(*dutySec, {"duty"});
    const auto timeOnCol = findColumnIndexAll(*dutySec, {"time", "on"});
    const auto timeOffCol = findColumnIndexAll(*dutySec, {"time", "off"});
    const auto dutyFlowCol = findColumnIndex(*dutySec, {"flow"});
    const auto dutyReqCol = findColumnIndexAll(*dutySec, {"req", "press"});

    CHECK(checkColumnOrRowValue(*dutySec, *dutyRow, dutyNoCol, 1.0, 1e-6));
    if (timeOnCol.has_value() && *timeOnCol < dutyRow->cells.size()) {
        CHECK(cellMatchesDuration(dutyRow->cells[*timeOnCol], {0, 0}));
    } else {
        CHECK(cellMatchesDuration(joinRow(*dutyRow), {0, 0}));
    }
    if (timeOffCol.has_value() && *timeOffCol < dutyRow->cells.size()) {
        CHECK(cellMatchesDuration(dutyRow->cells[*timeOffCol], {1, 0}));
    } else {
        CHECK(cellMatchesDuration(joinRow(*dutyRow), {1, 0}));
    }
    const double expDutyFlow = formatFlowInProjectUnits(project, duty.flowLs);
    const double expDutyReqP = formatPressureInProjectUnits(project, duty.requiredPressureM);
    CHECK(checkColumnOrRowValue(*dutySec, *dutyRow, dutyFlowCol, expDutyFlow, flowTol));
    CHECK(checkColumnOrRowValue(*dutySec, *dutyRow, dutyReqCol, expDutyReqP, kPressureFormatTol));

    // 3. Pressure markers for Zone no. 1 (both min and max markers returned)
    const PressureLimitMarkerSettings markerSettings;
    const auto markers = reporter->buildZonePressureMarkers(project, design, {}, markerSettings);
    const auto* minM = findMarker(markers, at01.controlValveId, false);
    const auto* maxM = findMarker(markers, at01.controlValveId, true);
    REQUIRE(minM != nullptr);
    REQUIRE(maxM != nullptr);
    CHECK_EQ(minM->zoneName, std::string("Zone no. 1"));
    CHECK_EQ(maxM->zoneName, std::string("Zone no. 1"));
    CHECK_EQ(minM->outletId, at01.outletId);
    CHECK_EQ(maxM->outletId, at01.outletId);
    CHECK_NEAR(minM->pressureM, zone.minActualOutletPressureM, kPressureSymmetryTolM);
    CHECK_NEAR(maxM->pressureM, zone.maxActualOutletPressureM, kPressureSymmetryTolM);
    CHECK(!minM->formattedLabel.empty());
    CHECK(!maxM->formattedLabel.empty());

    // 4. Export DesignSummary to all 6 formats and verify non-empty valid files
    const std::string tag = (preset == UnitPreset::US) ? "us" : "metric";
    const std::vector<std::pair<ReportExportFormat, std::string>> formats = {
        {ReportExportFormat::Txt, "irr_m7_at01_" + tag + ".txt"},
        {ReportExportFormat::Html, "irr_m7_at01_" + tag + ".htm"},
        {ReportExportFormat::Rtf, "irr_m7_at01_" + tag + ".rtf"},
        {ReportExportFormat::Csv, "irr_m7_at01_" + tag + ".csv"},
        {ReportExportFormat::Tsv, "irr_m7_at01_" + tag + ".tsv"},
        {ReportExportFormat::Xml, "irr_m7_at01_" + tag + ".xml"},
    };
    const std::size_t colCount = zoneSec->columns.size();
    for (const auto& [fmt, filename] : formats) {
        ScopedTempFile tmp(makeUniqueTempPath(filename));
        const Status st = reporter->exportReportToFile(summary, fmt, tmp.path());
        CHECK(st.ok());
        const std::string content = readFileBytes(tmp.path());
        CHECK(!content.empty());
        CHECK(validateExportFormatContent(fmt, content, colCount));
    }
}

void verifyAt02ReportsAndMarkers(UnitPreset preset, ZonePipeType pipeType) {
    auto engine = createHydraulicDesignEngine();
    auto reporter = createHydraulicReportGenerator();
    REQUIRE(engine != nullptr);
    REQUIRE(reporter != nullptr);

    At02Result at02 = makeAt02FourCornerTurfProject(preset, pipeType);
    Project& project = at02.project;

    DesignRunOptions opts;
    opts.continueWithUnconnectedOutlets = false;
    opts.applyResultsToProject = true;
    opts.interpolateElevations = true;
    opts.zoneRunTimesOverride = std::map<EntityId, RunTimeDuration>{{at02.controlValveId, {1, 0}}};

    const auto designRes = engine->runDesign(project, opts);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& design = *designRes.value;
    REQUIRE(design.zones.size() == 1);
    const ZoneDesignSummary& zone = design.zones[0];
    CHECK_EQ(zone.connectedOutletCount, 4);
    CHECK_NEAR(zone.allowableVariationPct, 12.8, 0.9);
    CHECK(zone.actualVariationPct >= 0.01 && zone.actualVariationPct <= 0.50);

    const double expFlow = formatFlowInProjectUnits(project, zone.totalFlowLs);
    const double flowTol = (preset == UnitPreset::US) ? 0.05 : 0.15;

    // 1. DesignSummary
    const GeneratedReport summary = reporter->generateReport(
        HydraulicReportKind::DesignSummary, project, design);
    const ReportSection* sumSec = findSectionWithRow(summary, "Zone no. 1");
    REQUIRE(sumSec != nullptr);
    const ReportRow* sumRow = findRowContaining(*sumSec, "Zone no. 1");
    REQUIRE(sumRow != nullptr);

    const auto sumFlowCol = findColumnIndex(*sumSec, {"flow"});
    const auto sumAllowVarCol = findColumnIndexAll(*sumSec, {"allow", "var"});
    const auto sumActualVarCol = findColumnIndexAll(*sumSec, {"actual", "var"});
    const auto sumOutletsCol = findColumnIndex(*sumSec, {"count", "outlets"},
                                               {"press", "var", "limit", "min", "max"});
    const auto sumTimeCol = findColumnIndexAll(*sumSec, {"run", "time"});

    CHECK(checkColumnOrRowValue(*sumSec, *sumRow, sumFlowCol, expFlow, flowTol));
    CHECK(checkColumnOrRowValue(*sumSec, *sumRow, sumAllowVarCol, zone.allowableVariationPct,
                                kPercentFormatTol));
    CHECK(checkColumnOrRowValue(*sumSec, *sumRow, sumActualVarCol, zone.actualVariationPct, 0.15));
    if (sumOutletsCol.has_value() && *sumOutletsCol < sumRow->cells.size()) {
        const auto countVal = extractFirstNumber(sumRow->cells[*sumOutletsCol]);
        REQUIRE(countVal.has_value());
        CHECK_NEAR(*countVal, 4.0, 1e-6);
    }
    if (sumTimeCol.has_value() && *sumTimeCol < sumRow->cells.size()) {
        CHECK(cellMatchesDuration(sumRow->cells[*sumTimeCol], {1, 0}));
    }

    // 2. ZoneFlow Report
    const GeneratedReport zoneFlow = reporter->generateReport(
        HydraulicReportKind::ZoneFlow, project, design);
    CHECK_EQ(zoneFlow.kind, HydraulicReportKind::ZoneFlow);
    CHECK(!zoneFlow.sections.empty());
    const ReportSection* zfSec = findSectionWithRow(zoneFlow, "Zone no. 1");
    REQUIRE(zfSec != nullptr);
    const ReportRow* zfRow = findRowContaining(*zfSec, "Zone no. 1");
    REQUIRE(zfRow != nullptr);

    const auto zfFlowCol = findColumnIndex(*zfSec, {"flow"});
    const auto zfOutletsCol = findColumnIndex(*zfSec, {"count", "outlets"},
                                              {"press", "var", "limit", "min", "max"});
    const auto zfRunTimeCol = findColumnIndex(*zfSec, {"time", "oper"}, {"duty", "on", "off"});

    CHECK(checkColumnOrRowValue(*zfSec, *zfRow, zfFlowCol, expFlow, flowTol));
    if (zfOutletsCol.has_value() && *zfOutletsCol < zfRow->cells.size()) {
        const auto countVal = extractFirstNumber(zfRow->cells[*zfOutletsCol]);
        REQUIRE(countVal.has_value());
        CHECK_NEAR(*countVal, 4.0, 1e-6);
    } else {
        CHECK(hasNumberNear(joinRow(*zfRow), 4.0, 1e-6));
    }
    if (zfRunTimeCol.has_value() && *zfRunTimeCol < zfRow->cells.size()) {
        CHECK(cellMatchesDuration(zfRow->cells[*zfRunTimeCol], {1, 0}));
    } else {
        CHECK(cellMatchesDuration(joinRow(*zfRow), {1, 0}));
    }

    // 3. SystemDuty Report
    const GeneratedReport dutyReport = reporter->generateReport(
        HydraulicReportKind::SystemDuty, project, design);
    const ReportSection* dutySec = findSectionWithRow(dutyReport, "Zone no. 1");
    REQUIRE(dutySec != nullptr);
    const ReportRow* dutyRow = findRowContaining(*dutySec, "Zone no. 1");
    REQUIRE(dutyRow != nullptr);
    CHECK(cellMatchesDuration(joinRow(*dutyRow), {0, 0}));
    CHECK(cellMatchesDuration(joinRow(*dutyRow), {1, 0}));

    // 4. Zone Pressure Markers: O_TR/O_BR max pressure, O_TL/O_BL min pressure
    const PressureLimitMarkerSettings settings;
    const auto allMarkers = reporter->buildZonePressureMarkers(project, design, {}, settings);
    const auto* minM = findMarker(allMarkers, at02.controlValveId, false);
    const auto* maxM = findMarker(allMarkers, at02.controlValveId, true);
    REQUIRE(minM != nullptr);
    REQUIRE(maxM != nullptr);

    const bool maxIsRight = (maxM->outletId == at02.outletTR || maxM->outletId == at02.outletBR);
    const bool minIsLeft = (minM->outletId == at02.outletTL || minM->outletId == at02.outletBL);
    CHECK(maxIsRight);
    CHECK(minIsLeft);
    CHECK_NEAR(maxM->pressureM, zone.maxActualOutletPressureM, kPressureSymmetryTolM);
    CHECK_NEAR(minM->pressureM, zone.minActualOutletPressureM, kPressureSymmetryTolM);
    CHECK(maxM->pressureM > minM->pressureM);

    const auto* maxOut = std::get_if<OutletEntity>(project.findEntity(maxM->outletId));
    const auto* minOut = std::get_if<OutletEntity>(project.findEntity(minM->outletId));
    REQUIRE(maxOut && minOut);
    CHECK(distance2D(maxM->position, maxOut->position) <= settings.offsetWorldM + 1e-4);
    CHECK(distance2D(minM->position, minOut->position) <= settings.offsetWorldM + 1e-4);

    // 5. selectedValveIds filtering: empty vs matching vs non-matching
    const auto matchingMarkers = reporter->buildZonePressureMarkers(
        project, design, {at02.controlValveId}, settings);
    CHECK_EQ(matchingMarkers.size(), allMarkers.size());
    CHECK(findMarker(matchingMarkers, at02.controlValveId, false) != nullptr);
    CHECK(findMarker(matchingMarkers, at02.controlValveId, true) != nullptr);

    const EntityId nonMatchingValveId = at02.controlValveId + 99999;
    const auto filteredEmpty = reporter->buildZonePressureMarkers(
        project, design, {nonMatchingValveId}, settings);
    CHECK(filteredEmpty.empty());
}

}  // namespace

// ============================================================================
// AC-M7-AT01: DesignSummary, SystemDuty, Pressure Markers & 6-Format Export
// ============================================================================
TEST_CASE("AC-M7-AT01: Metric & US reports, pressure markers, and 6-format export") {
    verifyAt01ReportsAndMarkers(UnitPreset::Metric);
    verifyAt01ReportsAndMarkers(UnitPreset::US);
}

// ============================================================================
// AC-M7-AT02: L & Z (Metric & US), ZoneFlow, SystemDuty & Marker Filtering
// ============================================================================
TEST_CASE("AC-M7-AT02: L & Z (Metric & US) reports and pressure marker filtering") {
    verifyAt02ReportsAndMarkers(UnitPreset::Metric, ZonePipeType::L);
    verifyAt02ReportsAndMarkers(UnitPreset::Metric, ZonePipeType::Z);
    verifyAt02ReportsAndMarkers(UnitPreset::US, ZonePipeType::L);
    verifyAt02ReportsAndMarkers(UnitPreset::US, ZonePipeType::Z);
}

// ============================================================================
// AC-M7-WATER: Multi-zone shared IrrigationArea (DEC-10)
// ============================================================================
TEST_CASE("AC-M7-WATER: Multi-zone shared IrrigationArea DEC-10 proportional split") {
    auto areas = createIrrigationAreaEngine();
    auto engine = createHydraulicDesignEngine();
    auto reporter = createHydraulicReportGenerator();
    REQUIRE(areas != nullptr);
    REQUIRE(engine != nullptr);
    REQUIRE(reporter != nullptr);

    Project project = makeEmptyProject(UnitPreset::Metric);
    project.catalog = makeReferenceTestCatalog();
    project.metadata.projectName = "Shared Area Multi-Zone";

    // Single 10 m x 10 m = 100 m^2 IrrigationArea in Depth mode (7 mm, max intensity 20 mm/h).
    IrrigationAreaEntity shared;
    shared.base.layer = defaultLayerForEntityType(EntityType::IrrigationArea);
    shared.name = "Shared Turf";
    shared.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}};
    shared.requirementMode = WaterRequirementMode::Depth;
    shared.requiredWaterValue = 0.007;  // 7 mm
    shared.maxIntensityMmh = 20.0;
    const auto areaRes = areas->addIrrigationArea(project, shared, /*alignEnclosedOutlets=*/false);
    REQUIRE(areaRes.ok());

    WaterSupplyEntity ws;
    ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
    ws.position = {-8.0, 5.0};
    ws.name = "Water Supply";
    ws.headM = 30.0;
    ws.staticHeadM = 30.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = project.addEntity(ws);

    HydraulicJunctionEntity jMain;
    jMain.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    jMain.position = {-5.0, 5.0};
    jMain.permanent = true;
    const EntityId jMainId = project.addEntity(jMain);

    addPipe(project, wsId, jMainId, PipeNetworkRole::Mainline);

    // Zone 1: 1 outlet -> ~1/3 of total flow & contributing area.
    ControlValveEntity cv1;
    cv1.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv1.position = {-3.0, 2.5};
    cv1.catalogValveId = "valve_20mm";
    cv1.zoneName = "Zone no. 1";
    cv1.downstreamPipeType = ZonePipeType::Z;
    cv1.runTime = {0, 30};
    const EntityId cv1Id = project.addEntity(cv1);

    OutletEntity o1;
    o1.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    o1.position = {3.0, 2.5};
    o1.catalogOutletId = "outlet_lawn_popup";
    o1.linkedNozzleId = "nozzle_16_9";
    o1.targetPressureM = 20.0;
    o1.flowLh = 50.0 * std::sqrt(20.0);
    const EntityId o1Id = project.addEntity(o1);

    addPipe(project, jMainId, cv1Id, PipeNetworkRole::Mainline);
    addPipe(project, cv1Id, o1Id, PipeNetworkRole::Zone);

    // Zone 2: 2 identical outlets -> ~2/3 of total flow & contributing area.
    ControlValveEntity cv2;
    cv2.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv2.position = {-3.0, 7.5};
    cv2.catalogValveId = "valve_25mm";
    cv2.zoneName = "Zone no. 2";
    cv2.downstreamPipeType = ZonePipeType::Z;
    cv2.runTime = {0, 30};
    const EntityId cv2Id = project.addEntity(cv2);

    HydraulicJunctionEntity j2;
    j2.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    j2.position = {2.0, 7.5};
    j2.permanent = true;
    const EntityId j2Id = project.addEntity(j2);

    OutletEntity o2a = o1;
    o2a.position = {6.0, 6.0};
    const EntityId o2aId = project.addEntity(o2a);

    OutletEntity o2b = o1;
    o2b.position = {6.0, 9.0};
    const EntityId o2bId = project.addEntity(o2b);

    addPipe(project, jMainId, cv2Id, PipeNetworkRole::Mainline);
    addPipe(project, cv2Id, j2Id, PipeNetworkRole::Zone);
    addPipe(project, j2Id, o2aId, PipeNetworkRole::Zone);
    addPipe(project, j2Id, o2bId, PipeNetworkRole::Zone);

    const auto designRes = engine->runDesign(project);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& design = *designRes.value;
    REQUIRE(design.zones.size() == 2);

    const auto summaries = areas->computeAllAreaSummaries(project);
    REQUIRE(summaries.size() == 1);
    const AreaWaterSummary& areaSum = summaries[0];
    REQUIRE(areaSum.zoneAllocations.size() == 2);

    const ZoneAreaAllocation* alloc1 = nullptr;
    const ZoneAreaAllocation* alloc2 = nullptr;
    for (const auto& a : areaSum.zoneAllocations) {
        if (a.controlValveId == cv1Id) alloc1 = &a;
        if (a.controlValveId == cv2Id) alloc2 = &a;
    }
    REQUIRE(alloc1 && alloc2);
    CHECK_NEAR(alloc1->contributingAreaM2 + alloc2->contributingAreaM2, areaSum.netAreaM2, 1e-4);
    CHECK_NEAR(alloc1->contributingAreaM2 / areaSum.netAreaM2,
               alloc1->zoneFlowLh / areaSum.totalFlowLh, 1e-4);
    CHECK_NEAR(alloc2->contributingAreaM2 / areaSum.netAreaM2,
               alloc2->zoneFlowLh / areaSum.totalFlowLh, 1e-4);
    CHECK(alloc2->contributingAreaM2 > alloc1->contributingAreaM2 * 1.8);

    // WaterRequirements Report
    const GeneratedReport waterReport = reporter->generateReport(
        HydraulicReportKind::WaterRequirements, project, design);
    CHECK_EQ(waterReport.kind, HydraulicReportKind::WaterRequirements);
    CHECK(!waterReport.sections.empty());

    const std::string waterText = joinReportText(waterReport);
    CHECK(containsInsensitive(waterText, "Shared Turf"));
    CHECK(containsInsensitive(waterText, "Zone no. 1"));
    CHECK(containsInsensitive(waterText, "Zone no. 2"));

    // Verify WaterRequirements columns: Depth Req., Volume Req., and sum of Contrib. Area.
    const auto depthReqCheck = convertLength(areaSum.requiredDepthM, LengthUnit::Meter,
                                             LengthUnit::Millimeter);
    const double expVolReq = convertVolume(areaSum.requiredVolumeM3, VolumeUnit::CubicMeters,
                                           project.units.volume);
    const double expGrossArea = convertArea(areaSum.grossAreaM2, AreaUnit::SquareMeters,
                                            project.units.area);
    const double expNetArea = convertArea(areaSum.netAreaM2, AreaUnit::SquareMeters,
                                          project.units.area);
    const double expPrecip = convertPrecipitation(areaSum.precipitationRateMmh,
                                                  PrecipitationUnit::MillimetersPerHour,
                                                  project.units.precipitation);
    const double expMaxPrecip = convertPrecipitation(shared.maxIntensityMmh,
                                                     PrecipitationUnit::MillimetersPerHour,
                                                     project.units.precipitation);

    // Verify per-zone proportional Contrib. Area, Applied/Req Depth, Applied/Req Volume, Run Time.
    double reportedContribSum = 0.0;
    for (const ZoneAreaAllocation* alloc : {alloc1, alloc2}) {
        const ReportSection* sec = findSectionWithRow(waterReport, alloc->zoneName);
        REQUIRE(sec != nullptr);
        const ReportRow* row = findRowContaining(*sec, alloc->zoneName);
        REQUIRE(row != nullptr);

        const auto contribCol = findColumnIndex(*sec, {"contrib"});
        const auto depthAppCol = findColumnIndexAll(*sec, {"depth", "app"});
        const auto depthReqCol = findColumnIndexAll(*sec, {"depth", "req"});
        const auto volAppCol = findColumnIndexAll(*sec, {"vol", "app"});
        const auto volReqCol = findColumnIndexAll(*sec, {"vol", "req"});
        const auto runTimeCol = findColumnIndex(*sec, {"time", "run"});

        const double expContrib = convertArea(alloc->contributingAreaM2, AreaUnit::SquareMeters,
                                              project.units.area);
        const double expAppDepthMm = alloc->appliedDepthM * 1000.0;
        const double expAppVol = convertVolume(alloc->appliedVolumeM3, VolumeUnit::CubicMeters,
                                               project.units.volume);

        REQUIRE(contribCol.has_value() && *contribCol < row->cells.size());
        const auto cVal = extractFirstNumber(row->cells[*contribCol]);
        REQUIRE(cVal.has_value());
        CHECK_NEAR(*cVal, expContrib, kAreaFormatTol);
        reportedContribSum += *cVal;

        REQUIRE(depthAppCol.has_value() && *depthAppCol < row->cells.size());
        const auto dAppVal = extractFirstNumber(row->cells[*depthAppCol]);
        REQUIRE(dAppVal.has_value());
        CHECK(std::fabs(*dAppVal - expAppDepthMm) <= kDepthMmFormatTol ||
              std::fabs(*dAppVal - alloc->appliedDepthM) <= 0.002);

        REQUIRE(depthReqCol.has_value() && *depthReqCol < row->cells.size());
        const auto dReqVal = extractFirstNumber(row->cells[*depthReqCol]);
        REQUIRE(dReqVal.has_value());
        CHECK(std::fabs(*dReqVal - depthReqCheck) <= kDepthMmFormatTol ||
              std::fabs(*dReqVal - areaSum.requiredDepthM) <= 0.002);

        CHECK(checkColumnOrRowValue(*sec, *row, volAppCol, expAppVol, kVolumeFormatTol));
        CHECK(checkColumnOrRowValue(*sec, *row, volReqCol, expVolReq, kVolumeFormatTol));
        if (runTimeCol.has_value() && *runTimeCol < row->cells.size()) {
            CHECK(cellMatchesDuration(row->cells[*runTimeCol], alloc->recommendedRunTime));
        } else {
            CHECK(cellMatchesDuration(joinRow(*row), alloc->recommendedRunTime));
        }
    }
    CHECK_NEAR(reportedContribSum, expGrossArea, kAreaFormatTol);
    CHECK_NEAR(reportedContribSum, expNetArea, kAreaFormatTol);

    // ZoneFlow Report includes both zones, flow shares, Precip. Rate, and Max Precip. Rate.
    const GeneratedReport zoneFlow = reporter->generateReport(
        HydraulicReportKind::ZoneFlow, project, design);
    CHECK_EQ(zoneFlow.kind, HydraulicReportKind::ZoneFlow);
    CHECK(!zoneFlow.sections.empty());
    for (const auto& z : design.zones) {
        const ReportSection* zfSec = findSectionWithRow(zoneFlow, z.zoneName);
        REQUIRE(zfSec != nullptr);
        const ReportRow* zfRow = findRowContaining(*zfSec, z.zoneName);
        REQUIRE(zfRow != nullptr);
        const auto flowCol = findColumnIndex(*zfSec, {"flow"});
        const auto precipCol = findColumnIndexAll(*zfSec, {"precip"}, {"max"});
        const auto maxPrecipCol = findColumnIndexAll(*zfSec, {"max", "precip"});
        const double expFlow = formatFlowInProjectUnits(project, z.totalFlowLs);
        CHECK(checkColumnOrRowValue(*zfSec, *zfRow, flowCol, expFlow,
                                    std::max(0.2, expFlow * kFlowRelTol)));
        CHECK(checkColumnOrRowValue(*zfSec, *zfRow, precipCol, expPrecip, kPrecipFormatTol));
        CHECK(checkColumnOrRowValue(*zfSec, *zfRow, maxPrecipCol, expMaxPrecip, kPrecipFormatTol));
    }
}

// ============================================================================
// AC-M7-MIXED: DEC-05 mixed-outlet zone (PC n=0 + power-law outlet)
// ============================================================================
TEST_CASE("AC-M7-MIXED: DEC-05 mixed limits and worstNormalizedDeviation in DesignSummary") {
    auto engine = createHydraulicDesignEngine();
    auto reporter = createHydraulicReportGenerator();
    REQUIRE(engine != nullptr);
    REQUIRE(reporter != nullptr);

    Project mixed = makeEmptyProject(UnitPreset::Metric);
    mixed.catalog = makeReferenceTestCatalog();
    mixed.metadata.projectName = "Mixed Limits Test";

    // Add a pressure-compensating (n = 0) nozzle and outlet to the catalog.
    NozzleCatalogItem pcNozzle;
    pcNozzle.base.id = "nozzle_pc_m7";
    pcNozzle.base.description = "PC Dripper 120 L/h";
    pcNozzle.base.usageCode = "E";
    pcNozzle.flowConstant = 120.0;
    pcNozzle.flowIndex = 0.0;
    pcNozzle.arcDeg = 360.0;
    pcNozzle.minPressureM = 15.0;
    pcNozzle.maxPressureM = 35.0;
    mixed.catalog.nozzles.push_back(pcNozzle);

    OutletCatalogItem pcOutletCat;
    pcOutletCat.base.id = "outlet_pc_m7";
    pcOutletCat.base.description = "PC Emitter Body";
    pcOutletCat.base.usageCode = "E";
    pcOutletCat.arcType = OutletArcType::Fixed;
    pcOutletCat.linkedNozzleIds = {pcNozzle.base.id};
    pcOutletCat.defaultNozzleId = pcNozzle.base.id;
    pcOutletCat.defaultPressureM = 25.0;
    pcOutletCat.defaultArcDeg = 360.0;
    pcOutletCat.flowToleranceBelowPct = 5.0;
    pcOutletCat.flowToleranceAbovePct = 5.0;
    mixed.catalog.outlets.push_back(pcOutletCat);

    WaterSupplyEntity ws;
    ws.base.layer = defaultLayerForEntityType(EntityType::WaterSupply);
    ws.position = {0.0, 0.0};
    ws.name = "Water Supply";
    ws.headM = 32.0;
    ws.staticHeadM = 32.0;
    ws.maxFlowLs = 2.0;
    const EntityId wsId = mixed.addEntity(ws);

    ControlValveEntity cv;
    cv.base.layer = defaultLayerForEntityType(EntityType::ControlValve);
    cv.position = {5.0, 0.0};
    cv.catalogValveId = "valve_25mm";
    cv.zoneName = "Zone Mixed";
    cv.downstreamPipeType = ZonePipeType::Z;
    cv.runTime = {1, 0};
    const EntityId cvId = mixed.addEntity(cv);

    HydraulicJunctionEntity junc;
    junc.base.layer = defaultLayerForEntityType(EntityType::HydraulicJunction);
    junc.position = {10.0, 0.0};
    junc.permanent = true;
    const EntityId jId = mixed.addEntity(junc);

    // PC outlet (n = 0, allowable [15 m, 35 m]).
    OutletEntity outPc;
    outPc.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outPc.position = {15.0, 5.0};
    outPc.catalogOutletId = pcOutletCat.base.id;
    outPc.linkedNozzleId = pcNozzle.base.id;
    outPc.targetPressureM = 25.0;
    outPc.flowLh = 120.0;
    const EntityId outPcId = mixed.addEntity(outPc);

    // Power-law outlet (Lawn Pop-Up + 16/9 nozzle at 20 m nominal).
    OutletEntity outPow;
    outPow.base.layer = defaultLayerForEntityType(EntityType::Outlet);
    outPow.position = {15.0, -5.0};
    outPow.catalogOutletId = "outlet_lawn_popup";
    outPow.linkedNozzleId = "nozzle_16_9";
    outPow.targetPressureM = 20.0;
    outPow.flowLh = 50.0 * std::sqrt(20.0);
    const EntityId outPowId = mixed.addEntity(outPow);

    addPipe(mixed, wsId, cvId, PipeNetworkRole::Mainline);
    addPipe(mixed, cvId, jId, PipeNetworkRole::Zone);
    addPipe(mixed, jId, outPcId, PipeNetworkRole::Zone);
    addPipe(mixed, jId, outPowId, PipeNetworkRole::Zone);

    const auto designRes = engine->runDesign(mixed);
    REQUIRE(designRes.ok());
    const HydraulicDesignReport& design = *designRes.value;
    REQUIRE(design.zones.size() == 1);
    const ZoneDesignSummary& mz = design.zones[0];
    CHECK(mz.mixedLimits);
    CHECK_EQ(mz.limitsDisplayText, std::string("mixed limits"));

    const GeneratedReport summary = reporter->generateReport(
        HydraulicReportKind::DesignSummary, mixed, design);
    const ReportSection* sec = findSectionWithRow(summary, "Zone Mixed");
    REQUIRE(sec != nullptr);
    const ReportRow* row = findRowContaining(*sec, "Zone Mixed");
    REQUIRE(row != nullptr);

    const std::string rowText = joinRow(*row);
    CHECK(containsInsensitive(rowText, "mixed limits"));

    const auto devCol = findColumnIndex(*sec, {"deviation", "worst"});
    CHECK(checkColumnOrRowValue(*sec, *row, devCol, mz.worstNormalizedDeviation, 0.05));
}

// ============================================================================
// AC-M7-EXPORT: All 6 formats (escaping & structure) + Read-Only Guard
// ============================================================================
TEST_CASE("AC-M7-EXPORT: All 6 export formats, special char escaping, and read-only file guard") {
    auto reporter = createHydraulicReportGenerator();
    REQUIRE(reporter != nullptr);

    // Build a synthetic report containing HTML/XML/CSV special characters.
    GeneratedReport report;
    report.kind = HydraulicReportKind::DesignSummary;
    report.title = "Design & Summary <A> \"Quoted\"";
    report.projectName = "North, Field & Co. <Site \"1\">";
    report.activeUnitsSummary = "Metric (m, L/min, m head)";

    ReportSection sec;
    sec.title = "Zones & Performance";
    sec.metadata = {{"Supplier", "Acme & Sons, \"Best\" <Pipe>"}};
    sec.columns = {
        {"zone", "Zone", false},
        {"flow", "Flow (L/min)", true},
        {"limits", "Limits / Notes", false},
    };
    sec.rows = {
        {{"Zone \"A\", North & West", "12.34", "min < max & ok"}},
        {{"Zone B", "25.67", "mixed limits"}},
    };
    sec.notes = {"Note with commas, \"quotes\", <tags> & ampersand."};
    report.sections.push_back(sec);

    // 1. TXT: non-empty lines containing report data.
    const std::string txt = reporter->formatReport(report, ReportExportFormat::Txt);
    CHECK(validateExportFormatContent(ReportExportFormat::Txt, txt, 3));
    CHECK(txt.find("Zone B") != std::string::npos);

    // 2. HTML: <!DOCTYPE html>, <html>, <table>, properly escaped entities.
    const std::string html = reporter->formatReport(report, ReportExportFormat::Html);
    CHECK(validateExportFormatContent(ReportExportFormat::Html, html, 3));
    CHECK(html.find("&amp;") != std::string::npos);
    CHECK(html.find("&lt;") != std::string::npos);
    CHECK(html.find("&gt;") != std::string::npos);
    CHECK(html.find("<tags>") == std::string::npos);

    // 3. RTF: starts with {\rtf1 and ends with }.
    const std::string rtf = reporter->formatReport(report, ReportExportFormat::Rtf);
    CHECK(validateExportFormatContent(ReportExportFormat::Rtf, rtf, 3));

    // 4. CSV: consistent column count per row, quoted comma and doubled "" quote preserved.
    const std::string csv = reporter->formatReport(report, ReportExportFormat::Csv);
    std::vector<std::vector<std::string>> parsedCsv;
    CHECK(validateCsvStructure(csv, 3, &parsedCsv));
    CHECK(csv.find("\"Zone \"\"A\"\", North & West\"") != std::string::npos);
    bool foundDecodedCell = false;
    for (const auto& row : parsedCsv) {
        for (const auto& field : row) {
            if (field == "Zone \"A\", North & West") {
                foundDecodedCell = true;
            }
        }
    }
    CHECK(foundDecodedCell);

    // 5. TSV: tab count matches columns - 1.
    const std::string tsv = reporter->formatReport(report, ReportExportFormat::Tsv);
    CHECK(validateTsvStructure(tsv, 3));

    // 6. XML: starts with <?xml, well-formed balanced tags, escaped & < >.
    const std::string xml = reporter->formatReport(report, ReportExportFormat::Xml);
    CHECK(validateExportFormatContent(ReportExportFormat::Xml, xml, 3));
    CHECK(xml.find("&amp;") != std::string::npos);
    CHECK(xml.find("&lt;") != std::string::npos);
    CHECK(xml.find("&gt;") != std::string::npos);
    CHECK(xml.find("<tags>") == std::string::npos);

    // 7. Read-only existing target rejection (ErrorCode::ReadOnlyFile).
    ScopedTempFile roFile(makeUniqueTempPath("irr_m7_readonly_export.csv"));
    {
        std::ofstream ofs(roFile.path(), std::ios::binary | std::ios::trunc);
        REQUIRE(static_cast<bool>(ofs));
        ofs << "original content\n";
    }
    std::error_code ec;
    std::filesystem::permissions(
        roFile.path(),
        std::filesystem::perms::owner_write | std::filesystem::perms::group_write |
            std::filesystem::perms::others_write,
        std::filesystem::perm_options::remove,
        ec);
    REQUIRE(!ec);

    const Status roStatus = reporter->exportReportToFile(
        report, ReportExportFormat::Csv, roFile.path());
    CHECK(!roStatus.ok());
    CHECK_EQ(roStatus.error, ErrorCode::ReadOnlyFile);
    CHECK_EQ(readFileBytes(roFile.path()), std::string("original content\n"));

    // Restore write permission explicitly before ScopedTempFile cleanup.
    std::filesystem::permissions(
        roFile.path(),
        std::filesystem::perms::owner_write,
        std::filesystem::perm_options::add,
        ec);
}
