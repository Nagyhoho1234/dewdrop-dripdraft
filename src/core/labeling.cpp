// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/labeling.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/number_format.hpp"
#include "irrigation/contracts/units.hpp"
#include "elevation_resolver.hpp"

namespace irrigation::core {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::string toUpperAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::toupper(ch)));
    }
    return out;
}

std::string trimAscii(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() &&
           std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

int decimalsForStep(double step) {
    if (step <= 0.0 || !std::isfinite(step)) {
        return 2;
    }
    double scale = 1.0;
    for (int d = 0; d <= 6; ++d) {
        const double scaled = step * scale;
        if (std::abs(scaled - std::round(scaled)) < 1e-9 * std::max(1.0, std::abs(scaled))) {
            return d;
        }
        scale *= 10.0;
    }
    return 6;
}

std::string formatDouble(double value, std::optional<double> step) {
    if (std::isinf(value)) {
        return "--";  // e.g. "no upper limit" pressure windows (maxPressureM <= 0)
    }
    if (!std::isfinite(value)) {
        return "0";
    }
    if (step.has_value() && *step > 0.0) {
        double rounded = roundToStep(value, *step);
        if (std::abs(rounded) < 1e-12) {
            rounded = 0.0;
        }
        const int decimals = decimalsForStep(*step);
        std::ostringstream oss;
        oss.imbue(std::locale::classic());
        oss << std::fixed << std::setprecision(decimals) << rounded;
        return localizeDecimalPoint(oss.str());  // plan label text is user-facing
    }
    double cleaned = value;
    if (std::abs(cleaned) < 1e-12) {
        cleaned = 0.0;
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(3) << cleaned;
    std::string s = oss.str();
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
        while (!s.empty() && s.back() == '0') {
            s.pop_back();
        }
        if (!s.empty() && s.back() == '.') {
            s.pop_back();
        }
    }
    if (s == "-0") {
        return "0";
    }
    return localizeDecimalPoint(std::move(s));
}

// Parses a number typed by the user inside a label template (operand, ;step) or
// an attribute tag. Templates and tags are project data: '.' AND ',' are always
// accepted as the decimal separator, whatever the display locale is (';' separates
// the step and ',' is not used elsewhere in the grammar). Only output is localized.
std::optional<double> parseTemplateNumber(std::string_view sv) {
    std::string body(sv);
    for (char& c : body) {
        if (c == ',') c = '.';
    }
    return parseDisplayNumber(body);
}

// Machine-format parse ('.' only); used for the AUTO_LABEL metadata attributes.
std::optional<double> parseDoubleStrict(std::string_view sv) {
    const std::string trimmed = trimAscii(sv);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    const char* begin = trimmed.data();
    const char* end = trimmed.data() + trimmed.size();
    if (*begin == '+') {
        ++begin;
        if (begin == end) {
            return std::nullopt;
        }
    }
    double val = 0.0;
    const auto [ptr, ec] = std::from_chars(begin, end, val, std::chars_format::general);
    if (ec != std::errc{} || ptr != end || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val;
}

std::optional<double> parsePositiveDoubleStrict(std::string_view sv) {
    const auto val = parseTemplateNumber(sv);
    if (!val.has_value() || *val <= 0.0) {
        return std::nullopt;
    }
    return val;
}

std::optional<EntityId> parseEntityIdStrict(std::string_view sv) {
    const std::string trimmed = trimAscii(sv);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    for (unsigned char ch : trimmed) {
        if (!std::isdigit(ch)) {
            return std::nullopt;
        }
    }
    unsigned long long val = 0;
    const char* begin = trimmed.data();
    const char* end = trimmed.data() + trimmed.size();
    const auto [ptr, ec] = std::from_chars(begin, end, val, 10);
    if (ec != std::errc{} || ptr != end || val == 0) {
        return std::nullopt;
    }
    return static_cast<EntityId>(val);
}

std::string velocityUnitSymbol(VelocityUnit unit) {
    return unit == VelocityUnit::FeetPerSecond ? "ft/s" : "m/s";
}

// ---------- Catalog lookups ----------

template <typename T>
const T* findCatalogById(const std::vector<T>& items, const CatalogItemId& id) {
    if (id.empty()) {
        return nullptr;
    }
    for (const auto& item : items) {
        if (item.base.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const PipeFittingMatchEntry* findPipeFittingMatch(const CatalogSnapshot& catalog,
                                                  const std::string& pipeType) {
    for (const auto& entry : catalog.pipeFittingMatches) {
        if (entry.pipeType == pipeType) {
            return &entry;
        }
    }
    return nullptr;
}

// ---------- Node position / elevation helpers ----------

std::optional<Point2D> getEntityPosition2D(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> std::optional<Point2D> {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity> ||
                          std::is_same_v<T, ControlValveEntity> ||
                          std::is_same_v<T, OutletEntity> ||
                          std::is_same_v<T, PumpEntity> ||
                          std::is_same_v<T, MiscHydraulicEntity> ||
                          std::is_same_v<T, HydraulicJunctionEntity> ||
                          std::is_same_v<T, SpotHeightEntity> ||
                          std::is_same_v<T, ControllerEntity> ||
                          std::is_same_v<T, LightEntity> ||
                          std::is_same_v<T, MiscElectricalEntity> ||
                          std::is_same_v<T, ElectricalJunctionEntity>) {
                return e.position;
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity> ||
                                 std::is_same_v<T, ContourEntity>) {
                if (e.vertices.empty()) {
                    return std::nullopt;
                }
                double sx = 0.0;
                double sy = 0.0;
                for (const auto& p : e.vertices) {
                    sx += p.x;
                    sy += p.y;
                }
                const double inv = 1.0 / static_cast<double>(e.vertices.size());
                return Point2D{sx * inv, sy * inv};
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                if (e.points.empty()) {
                    return std::nullopt;
                }
                double sx = 0.0;
                double sy = 0.0;
                for (const auto& p : e.points) {
                    sx += p.x;
                    sy += p.y;
                }
                const double inv = 1.0 / static_cast<double>(e.points.size());
                return Point2D{sx * inv, sy * inv};
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                return e.origin;
            } else {
                return std::nullopt;
            }
        },
        entity);
}

// `elevations` is built once per labeling pass / template evaluation, not per
// lookup (its constructor scans the project).
std::optional<double> getNodeElevationM(const Project& project,
                                        const NodeElevationResolver& elevations,
                                        EntityId nodeId) {
    const EntityVariant* ent = project.findEntity(nodeId);
    if (!ent) {
        return std::nullopt;
    }
    if (const auto* spot = std::get_if<SpotHeightEntity>(ent)) {
        return spot->heightM;
    }
    if (const auto* contour = std::get_if<ContourEntity>(ent)) {
        return contour->heightM;
    }
    // D-R2-1: hydraulic nodes use the shared resolver (user-set / terrain / flat).
    return elevations.resolve(nodeId);
}

struct PipeGeometryInfo {
    bool valid = false;
    Point2D start;
    Point2D end;
    Point2D midpoint;
    double length2dM = 0.0;
    double length3dM = 0.0;
    double angleDeg = 0.0;  // normalized to (-90, 90] for readable text
    double rawDirAngleDeg = 0.0;  // [0, 360)
};

PipeGeometryInfo computePipeGeometry(const Project& project,
                                     const NodeElevationResolver& elevations,
                                     const PipeEntity& pipe) {
    PipeGeometryInfo info;
    const EntityVariant* sEnt = project.findEntity(pipe.startNodeId);
    const EntityVariant* eEnt = project.findEntity(pipe.endNodeId);
    if (!sEnt || !eEnt) {
        return info;
    }
    const auto sp = getEntityPosition2D(*sEnt);
    const auto ep = getEntityPosition2D(*eEnt);
    if (!sp.has_value() || !ep.has_value()) {
        return info;
    }
    info.valid = true;
    info.start = *sp;
    info.end = *ep;
    info.midpoint = Point2D{0.5 * (sp->x + ep->x), 0.5 * (sp->y + ep->y)};
    const double dx = ep->x - sp->x;
    const double dy = ep->y - sp->y;
    info.length2dM = std::hypot(dx, dy);

    const double z1 = getNodeElevationM(project, elevations, pipe.startNodeId).value_or(0.0);
    const double z2 = getNodeElevationM(project, elevations, pipe.endNodeId).value_or(0.0);
    const double dz = z2 - z1;
    info.length3dM = std::sqrt(dx * dx + dy * dy + dz * dz);

    double deg = std::atan2(dy, dx) * (180.0 / kPi);
    if (deg < 0.0) {
        deg += 360.0;
    }
    info.rawDirAngleDeg = deg;

    double textDeg = std::atan2(dy, dx) * (180.0 / kPi);
    if (textDeg > 90.0) {
        textDeg -= 180.0;
    } else if (textDeg <= -90.0) {
        textDeg += 180.0;
    }
    info.angleDeg = textDeg;
    return info;
}

double polylineLength(const std::vector<Point2D>& pts, bool closed) {
    if (pts.size() < 2) {
        return 0.0;
    }
    double total = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        total += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    }
    if (closed) {
        total += std::hypot(pts.front().x - pts.back().x, pts.front().y - pts.back().y);
    }
    return total;
}

// ---------- User attribute helpers ----------

std::vector<std::string> splitUserAttributeEntries(const std::string& raw) {
    std::vector<std::string> entries;
    std::string cur;
    for (char ch : raw) {
        if (ch == '\n' || ch == ';') {
            entries.push_back(trimAscii(cur));
            cur.clear();
        } else if (ch != '\r') {
            cur.push_back(ch);
        }
    }
    if (!cur.empty() || (!raw.empty() && (raw.back() == '\n' || raw.back() == ';'))) {
        entries.push_back(trimAscii(cur));
    }
    return entries;
}

// Finds a user tag; nullopt when the tag is absent (an empty value is still found).
std::optional<std::string> findUserTag(const std::string& raw, const std::string& tag) {
    std::string key = trimAscii(tag);
    if (key.size() >= 2 && key.front() == '<' && key.back() == '>') {
        key = trimAscii(key.substr(1, key.size() - 2));
    }
    if (key.empty()) {
        return std::nullopt;
    }
    const std::string upperKey = toUpperAscii(key);

    // Try XML-style <tag>value</tag> lookup first.
    const std::string upperRaw = toUpperAscii(raw);
    const std::string openTag = "<" + upperKey + ">";
    const std::string closeTag = "</" + upperKey + ">";
    const auto openPos = upperRaw.find(openTag);
    if (openPos != std::string::npos) {
        const auto valStart = openPos + openTag.size();
        const auto closePos = upperRaw.find(closeTag, valStart);
        if (closePos != std::string::npos) {
            return trimAscii(raw.substr(valStart, closePos - valStart));
        }
    }

    // Try key=value lookup across ';' or '\n' separated entries.
    const auto entries = splitUserAttributeEntries(raw);
    for (const auto& entry : entries) {
        const auto eq = entry.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string entryKey = toUpperAscii(trimAscii(entry.substr(0, eq)));
        if (entryKey == upperKey) {
            return trimAscii(entry.substr(eq + 1));
        }
    }
    return std::nullopt;
}

std::string lookupUserTag(const std::string& raw, const std::string& tag) {
    return findUserTag(raw, tag).value_or(std::string{});
}

// ---------- Hydraulic design report lookup helpers ----------

const ZoneDesignSummary* findZoneSummaryByValve(const HydraulicDesignReport* report,
                                                EntityId valveId) {
    if (!report) {
        return nullptr;
    }
    for (const auto& z : report->zones) {
        if (z.controlValveId == valveId) {
            return &z;
        }
    }
    return nullptr;
}

const OutletHydraulicResult* findOutletResult(const HydraulicDesignReport* report,
                                              EntityId outletId) {
    if (!report) {
        return nullptr;
    }
    for (const auto& z : report->zones) {
        for (const auto& o : z.outletResults) {
            if (o.outletId == outletId) {
                return &o;
            }
        }
    }
    return nullptr;
}

const PipeDesignResult* findPipeResult(const HydraulicDesignReport* report,
                                       EntityId pipeId) {
    if (!report) {
        return nullptr;
    }
    for (const auto& p : report->pipeResults) {
        if (p.pipeId == pipeId) {
            return &p;
        }
    }
    return nullptr;
}

// ---------- Entity label data snapshot ----------

struct EntityLabelData {
    std::string desc;
    std::string label;
    std::string name;
    std::string type;
    std::string userAttributes;
    bool isCombined = false;  // merged collinear pipe run: hydraulic results are not aggregable
    EntityId uid = kInvalidEntityId;

    double depthM = 0.0;
    double dia1Mm = 0.0;
    double dia2Mm = 0.0;
    double elevM = 0.0;
    double hyElvChgM = 0.0;
    double hyElvPChgM = 0.0;
    double hyFlowLs = 0.0;
    double hyHlM = 0.0;
    double hyMaxFlowLs = 0.0;
    double hyMaxHlM = 0.0;
    double hyMaxPressM = 0.0;
    double hyMaxPabsM = 0.0;
    double hyMaxVelMs = 0.0;
    double hyMinFlowLs = 0.0;
    double hyMinHlM = 0.0;
    double hyMinPressM = 0.0;
    double hyMinPabsM = 0.0;
    double hyMinVelMs = 0.0;
    double hyPressM = 0.0;
    double hyPabsM = 0.0;
    double length2dM = 0.0;
    double length3dM = 0.0;
    double rolls2d = 0.0;
    double rolls3d = 0.0;
};

std::string entityTypeName(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply: return "WaterSupply";
        case EntityType::Pipe: return "Pipe";
        case EntityType::Tape: return "Tape";
        case EntityType::ControlValve: return "ControlValve";
        case EntityType::Outlet: return "Outlet";
        case EntityType::Pump: return "Pump";
        case EntityType::MiscHydraulic: return "MiscHydraulic";
        case EntityType::HydraulicJunction: return "HydraulicJunction";
        case EntityType::IrrigationArea: return "IrrigationArea";
        case EntityType::Contour: return "Contour";
        case EntityType::SpotHeight: return "SpotHeight";
        case EntityType::Wire: return "Wire";
        case EntityType::Controller: return "Controller";
        case EntityType::Light: return "Light";
        case EntityType::MiscElectrical: return "MiscElectrical";
        case EntityType::ElectricalJunction: return "ElectricalJunction";
        case EntityType::GeometricPrimitive: return "GeometricPrimitive";
        case EntityType::RasterImage: return "RasterImage";
    }
    return "Entity";
}

std::string outletArcTypeName(OutletArcType type) {
    switch (type) {
        case OutletArcType::Fixed: return "Fixed";
        case OutletArcType::Variable: return "Variable";
        case OutletArcType::Matched: return "Matched";
        case OutletArcType::DemandPoint: return "DemandPoint";
    }
    return "Outlet";
}

EntityLabelData buildEntityLabelData(const Project& project,
                                     const NodeElevationResolver& elevations,
                                     EntityId entityId,
                                     const HydraulicDesignReport* designReport) {
    EntityLabelData data;
    data.uid = entityId;
    const EntityVariant* ent = project.findEntity(entityId);
    if (!ent) {
        return data;
    }

    const EntityBase& base = getEntityBase(*ent);
    data.userAttributes = base.userAttributes;
    data.type = entityTypeName(getEntityType(*ent));

    // Optional DEPTH user tag fallback.
    const std::string depthTag = lookupUserTag(base.userAttributes, "DEPTH");
    if (auto d = parseTemplateNumber(depthTag); d.has_value()) {
        data.depthM = *d;
    }

    if (const auto* pipe = std::get_if<PipeEntity>(ent)) {
        const auto geom = computePipeGeometry(project, elevations, *pipe);
        data.length2dM = geom.length2dM;
        data.length3dM = geom.length3dM;

        const double z1 = getNodeElevationM(project, elevations, pipe->startNodeId).value_or(0.0);
        const double z2 = getNodeElevationM(project, elevations, pipe->endNodeId).value_or(0.0);
        data.elevM = 0.5 * (z1 + z2);
        data.hyElvChgM = z2 - z1;
        data.hyElvPChgM = z2 - z1;

        if (const auto* cat = findCatalogById(project.catalog.pipes, pipe->catalogPipeId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
            data.type = cat->pipeType.empty() ? data.type : cat->pipeType;
            data.dia1Mm = cat->nominalDiameterMm;
            data.dia2Mm = cat->actualDiameterMm;
            data.hyMaxPabsM = cat->allowablePressureM;
            if (const auto* match = findPipeFittingMatch(project.catalog, cat->pipeType);
                match && match->rollLengthM > 0.0) {
                data.rolls2d = data.length2dM / match->rollLengthM;
                data.rolls3d = data.length3dM / match->rollLengthM;
            }
        }

        const PipeHydraulicResult* hy = nullptr;
        if (const auto* pr = findPipeResult(designReport, entityId)) {
            hy = &pr->hydraulic;
        } else if (pipe->hydraulicResult.has_value()) {
            hy = &(*pipe->hydraulicResult);
        }
        if (hy) {
            if (hy->length2dM > 0.0) {
                data.length2dM = hy->length2dM;
            }
            if (hy->length3dM > 0.0) {
                data.length3dM = hy->length3dM;
            }
            data.hyFlowLs = hy->flowLs;
            data.hyMaxFlowLs = hy->flowLs;
            data.hyMinFlowLs = hy->flowLs;
            data.hyHlM = hy->headlossM;
            data.hyMaxHlM = hy->headlossM;
            data.hyMinHlM = hy->headlossM;
            data.hyMaxVelMs = hy->velocityMs;
            data.hyMinVelMs = hy->velocityMs;
            data.hyElvChgM = hy->elevationChangeM;
            data.hyElvPChgM = hy->elevationChangeM;
            const double minP = std::min(hy->startPressureM, hy->endPressureM);
            const double maxP = std::max(hy->startPressureM, hy->endPressureM);
            data.hyMinPressM = minP;
            data.hyMaxPressM = maxP;
            data.hyPressM = 0.5 * (hy->startPressureM + hy->endPressureM);
            if (data.hyMaxPabsM <= 0.0) {
                data.hyMaxPabsM = maxP;
            }
            data.hyMinPabsM = minP;
            data.hyPabsM = data.hyPressM;
        }
        if (const auto* cat = findCatalogById(project.catalog.pipes, pipe->catalogPipeId)) {
            if (const auto* match = findPipeFittingMatch(project.catalog, cat->pipeType);
                match && match->rollLengthM > 0.0) {
                data.rolls2d = data.length2dM / match->rollLengthM;
                data.rolls3d = data.length3dM / match->rollLengthM;
            }
        }
    } else if (const auto* tape = std::get_if<TapeEntity>(ent)) {
        double len2d = 0.0;
        for (std::size_t i = 1; i < tape->vertices.size(); ++i) {
            len2d += std::hypot(tape->vertices[i].x - tape->vertices[i - 1].x,
                                tape->vertices[i].y - tape->vertices[i - 1].y);
        }
        data.length2dM = len2d;
        data.length3dM = len2d;
        data.hyPressM = tape->inletPressureM;
        if (const auto* cat = findCatalogById(project.catalog.tapes, tape->catalogTapeId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.type = cat->pipeType;
            data.dia1Mm = cat->nominalDiameterMm;
            data.dia2Mm = cat->actualDiameterMm;
            if (const auto* match = findPipeFittingMatch(project.catalog, cat->pipeType);
                match && match->rollLengthM > 0.0) {
                data.rolls2d = data.length2dM / match->rollLengthM;
                data.rolls3d = data.length3dM / match->rollLengthM;
            }
        }
        if (const auto& hy = tape->hydraulicResult; hy.has_value()) {
            data.length2dM = hy->totalLength2dM;
            data.length3dM = hy->totalLength3dM;
            data.hyFlowLs = hy->totalFlowLs;
            data.hyPressM = hy->inletPressureActualM;
            data.hyMinPressM = hy->minEmitterPressureM;
            data.hyMaxPressM = hy->maxEmitterPressureM;
            data.hyMinPabsM = hy->minEmitterPressureM;
            data.hyMaxPabsM = hy->maxEmitterPressureM;
        }
    } else if (const auto* ws = std::get_if<WaterSupplyEntity>(ent)) {
        data.name = ws->name;
        data.desc = ws->name;
        data.hyPressM = ws->headM;
        data.hyPabsM = ws->staticHeadM > 0.0 ? ws->staticHeadM : ws->headM;
        data.hyMaxPressM = ws->headM;
        data.hyMinPressM = ws->headM;
        data.hyMaxPabsM = data.hyPabsM;
        data.hyMinPabsM = data.hyPabsM;
        data.hyFlowLs = ws->maxFlowLs;
        data.hyMaxFlowLs = ws->maxFlowLs;
    } else if (const auto* cv = std::get_if<ControlValveEntity>(ent)) {
        data.name = cv->zoneName;
        if (const auto* cat = findCatalogById(project.catalog.valves, cv->catalogValveId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.dia1Mm = cat->inlet.nominalDiameterMm;
            data.dia2Mm = cat->outlet.nominalDiameterMm;
            data.hyMinFlowLs = cat->minFlowM3h * (1000.0 / 3600.0);
            data.hyMaxFlowLs = cat->maxFlowM3h * (1000.0 / 3600.0);
        }
        if (const auto* zs = findZoneSummaryByValve(designReport, entityId)) {
            data.hyFlowLs = zs->totalFlowLs;
            data.hyHlM = zs->valveHeadlossM;
            data.hyMaxHlM = zs->valveHeadlossM;
            data.hyMinHlM = zs->valveHeadlossM;
            data.hyPressM = zs->presentValveDownstreamPressureM > 0.0
                                ? zs->presentValveDownstreamPressureM
                                : zs->requiredValveDownstreamPressureM;
            data.hyPabsM = zs->availableValveUpstreamPressureM > 0.0
                               ? zs->availableValveUpstreamPressureM
                               : data.hyPressM;
            data.hyMinPressM = zs->minActualOutletPressureM;
            data.hyMaxPressM = zs->maxActualOutletPressureM;
            data.hyMinPabsM = zs->minAllowableOutletPressureM;
            data.hyMaxPabsM = zs->maxAllowableOutletPressureM;
        }
    } else if (const auto* outlet = std::get_if<OutletEntity>(ent)) {
        data.hyFlowLs = outlet->flowLh / 3600.0;
        data.hyPressM = outlet->targetPressureM;
        data.hyPabsM = outlet->targetPressureM;
        if (const auto* cat = findCatalogById(project.catalog.outlets, outlet->catalogOutletId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
            data.type = outletArcTypeName(cat->arcType);
            data.dia1Mm = cat->inlet.nominalDiameterMm;
        }
        if (const auto* noz = findCatalogById(project.catalog.nozzles, outlet->linkedNozzleId)) {
            data.hyMinPressM = noz->minPressureM;
            data.hyMaxPressM = noz->maxPressureM;
            data.hyMinPabsM = noz->minPressureM;
            data.hyMaxPabsM = noz->maxPressureM;
        }
        if (const auto* riser =
                findCatalogById(project.catalog.outletConnectors, outlet->riserId)) {
            if (riser->heightAboveGroundM < 0.0) {
                data.depthM = -riser->heightAboveGroundM;
            }
            data.hyElvChgM = riser->heightAboveGroundM;
            data.hyElvPChgM = riser->heightAboveGroundM;
        }
        if (const auto* res = findOutletResult(designReport, entityId)) {
            data.hyPressM = res->actualPressureM;
            data.hyPabsM = res->actualPressureM;
            data.hyFlowLs = res->nominalFlowLh / 3600.0;
            data.hyMinPressM = res->minAllowablePressureM;
            data.hyMaxPressM = res->maxAllowablePressureM;
            data.hyMinPabsM = res->minAllowablePressureM;
            data.hyMaxPabsM = res->maxAllowablePressureM;
        }
    } else if (const auto* pump = std::get_if<PumpEntity>(ent)) {
        if (const auto* cat = findCatalogById(project.catalog.pumps, pump->catalogPumpId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
            data.dia1Mm = cat->inlet.nominalDiameterMm;
            data.dia2Mm = cat->outlet.nominalDiameterMm;
            data.hyMinFlowLs = cat->minFlowM3h * (1000.0 / 3600.0);
            data.hyMaxFlowLs = cat->maxFlowM3h * (1000.0 / 3600.0);
        }
    } else if (const auto* misc = std::get_if<MiscHydraulicEntity>(ent)) {
        if (const auto* cat =
                findCatalogById(project.catalog.otherHydraulics, misc->catalogItemId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
            data.type = cat->fittingType.empty() ? data.type : cat->fittingType;
            data.dia1Mm = cat->inlet.nominalDiameterMm;
            data.dia2Mm = cat->outlet.nominalDiameterMm;
            data.hyMinFlowLs = cat->minFlowM3h * (1000.0 / 3600.0);
            data.hyMaxFlowLs = cat->maxFlowM3h * (1000.0 / 3600.0);
        }
        if (misc->targetDownstreamPressureM.has_value()) {
            data.hyPressM = *misc->targetDownstreamPressureM;
            data.hyPabsM = *misc->targetDownstreamPressureM;
        }
    } else if (std::holds_alternative<HydraulicJunctionEntity>(*ent)) {
        data.elevM = elevations.resolve(entityId);  // D-R2-1
        data.name = "J" + std::to_string(entityId);
    } else if (const auto* area = std::get_if<IrrigationAreaEntity>(ent)) {
        data.name = area->name;
        data.desc = area->name;
        data.length2dM = polylineLength(area->vertices, true);
        data.length3dM = data.length2dM;
    } else if (const auto* contour = std::get_if<ContourEntity>(ent)) {
        data.elevM = contour->heightM;
        data.length2dM = polylineLength(contour->vertices, false);
        data.length3dM = data.length2dM;
    } else if (const auto* spot = std::get_if<SpotHeightEntity>(ent)) {
        data.elevM = spot->heightM;
    } else if (const auto* wire = std::get_if<WireEntity>(ent)) {
        const EntityVariant* sEnt = project.findEntity(wire->startNodeId);
        const EntityVariant* eEnt = project.findEntity(wire->endNodeId);
        if (sEnt && eEnt) {
            const auto sp = getEntityPosition2D(*sEnt);
            const auto ep = getEntityPosition2D(*eEnt);
            if (sp.has_value() && ep.has_value()) {
                data.length2dM = std::hypot(ep->x - sp->x, ep->y - sp->y);
                data.length3dM = data.length2dM;
            }
        }
        if (const auto* cat = findCatalogById(project.catalog.wires, wire->catalogWireId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
            data.type = cat->wireType.empty() ? data.type : cat->wireType;
            data.dia1Mm = cat->nominalSize;
        }
    } else if (const auto* ctrl = std::get_if<ControllerEntity>(ent)) {
        data.name = ctrl->name;
        if (const auto* cat =
                findCatalogById(project.catalog.controllers, ctrl->catalogControllerId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            if (data.name.empty()) {
                data.name = cat->base.description;
            }
        }
    } else if (const auto* light = std::get_if<LightEntity>(ent)) {
        if (const auto* cat = findCatalogById(project.catalog.lights, light->catalogLightId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
        }
    } else if (const auto* miscEl = std::get_if<MiscElectricalEntity>(ent)) {
        if (const auto* cat =
                findCatalogById(project.catalog.otherElectrics, miscEl->catalogItemId)) {
            data.desc = cat->base.description;
            data.label = cat->base.label;
            data.name = cat->base.description;
        }
    } else if (const auto* geo = std::get_if<GeometricPrimitiveEntity>(ent)) {
        data.desc = geo->text;
        data.name = geo->text;
        data.label = geo->styleName;
    }

    return data;
}

EntityLabelData combinePipeLabelData(const std::vector<EntityLabelData>& items) {
    if (items.empty()) {
        return {};
    }
    if (items.size() == 1) {
        return items.front();
    }
    EntityLabelData out = items.front();
    out.isCombined = true;
    out.length2dM = 0.0;
    out.length3dM = 0.0;
    out.rolls2d = 0.0;
    out.rolls3d = 0.0;
    out.hyHlM = 0.0;
    out.hyElvChgM = 0.0;
    out.hyElvPChgM = 0.0;
    double sumFlow = 0.0;
    double sumPress = 0.0;
    double sumPabs = 0.0;
    double sumVel = 0.0;

    out.hyMinFlowLs = std::numeric_limits<double>::max();
    out.hyMaxFlowLs = std::numeric_limits<double>::lowest();
    out.hyMinHlM = std::numeric_limits<double>::max();
    out.hyMaxHlM = std::numeric_limits<double>::lowest();
    out.hyMinPressM = std::numeric_limits<double>::max();
    out.hyMaxPressM = std::numeric_limits<double>::lowest();
    out.hyMinPabsM = std::numeric_limits<double>::max();
    out.hyMaxPabsM = std::numeric_limits<double>::lowest();
    out.hyMinVelMs = std::numeric_limits<double>::max();
    out.hyMaxVelMs = std::numeric_limits<double>::lowest();

    for (const auto& it : items) {
        out.length2dM += it.length2dM;
        out.length3dM += it.length3dM;
        out.rolls2d += it.rolls2d;
        out.rolls3d += it.rolls3d;
        out.hyHlM += it.hyHlM;
        out.hyElvChgM += it.hyElvChgM;
        out.hyElvPChgM += it.hyElvPChgM;
        sumFlow += it.hyFlowLs;
        sumPress += it.hyPressM;
        sumPabs += it.hyPabsM;
        sumVel += it.hyMaxVelMs;

        out.hyMinFlowLs = std::min(out.hyMinFlowLs, it.hyMinFlowLs);
        out.hyMaxFlowLs = std::max(out.hyMaxFlowLs, it.hyMaxFlowLs);
        out.hyMinHlM = std::min(out.hyMinHlM, it.hyMinHlM);
        out.hyMaxHlM = std::max(out.hyMaxHlM, it.hyMaxHlM);
        out.hyMinPressM = std::min(out.hyMinPressM, it.hyMinPressM);
        out.hyMaxPressM = std::max(out.hyMaxPressM, it.hyMaxPressM);
        out.hyMinPabsM = std::min(out.hyMinPabsM, it.hyMinPabsM);
        out.hyMaxPabsM = std::max(out.hyMaxPabsM, it.hyMaxPabsM);
        out.hyMinVelMs = std::min(out.hyMinVelMs, it.hyMinVelMs);
        out.hyMaxVelMs = std::max(out.hyMaxVelMs, it.hyMaxVelMs);
    }
    const double n = static_cast<double>(items.size());
    out.hyFlowLs = sumFlow / n;
    out.hyPressM = sumPress / n;
    out.hyPabsM = sumPabs / n;
    (void)sumVel;
    return out;
}

bool resolvePlanKeyword(const std::string& rawKeyword,
                        std::optional<double> step,
                        const EntityLabelData& data,
                        const UnitSettings& units,
                        std::string& outValue) {
    const std::string kw = toUpperAscii(rawKeyword);
    auto convLen = [&](double m) {
        return convertLength(m, LengthUnit::Meter, units.distance);
    };
    auto convDia = [&](double mm) {
        return convertLength(mm, LengthUnit::Millimeter, units.diameter);
    };
    auto convPress = [&](double m) {
        return convertPressure(m, PressureUnit::MeterHead, units.pressure);
    };
    auto convFlow = [&](double ls) {
        return convertFlow(ls, FlowUnit::LitersPerSecond, units.flow);
    };
    auto convVel = [&](double ms) {
        return convertVelocity(ms, VelocityUnit::MetersPerSecond, units.velocity);
    };

    // Hydraulic result keywords cannot be aggregated across a combined pipe run.
    if (data.isCombined && (kw.rfind("HY_", 0) == 0 || kw == "ACTFLOW")) {
        outValue = "****";
        return true;
    }
    if (kw == "ACTFLOW") { outValue = formatDouble(convFlow(data.hyFlowLs), step); return true; }
    if (kw == "HY_VEL") { outValue = formatDouble(convVel(data.hyMaxVelMs), step); return true; }
    if (kw == "HY_MAX_FLOW") { outValue = formatDouble(convFlow(data.hyMaxFlowLs), step); return true; }
    if (kw == "HY_MIN_FLOW") { outValue = formatDouble(convFlow(data.hyMinFlowLs), step); return true; }
    if (kw == "HY_MAX_VEL") { outValue = formatDouble(convVel(data.hyMaxVelMs), step); return true; }
    if (kw == "HY_MIN_VEL") { outValue = formatDouble(convVel(data.hyMinVelMs), step); return true; }
    if (kw == "HY_MAX_PRESS") { outValue = formatDouble(convPress(data.hyMaxPressM), step); return true; }
    if (kw == "HY_MIN_PRESS") { outValue = formatDouble(convPress(data.hyMinPressM), step); return true; }
    if (kw == "DEPTH") { outValue = formatDouble(convLen(data.depthM), step); return true; }
    if (kw == "DEPTHUNIT") { outValue = lengthUnitSymbol(units.distance); return true; }
    if (kw == "DESC") { outValue = data.desc; return true; }
    if (kw == "DIA1") { outValue = formatDouble(convDia(data.dia1Mm), step); return true; }
    if (kw == "DIA2") { outValue = formatDouble(convDia(data.dia2Mm), step); return true; }
    if (kw == "DIAUNIT") { outValue = lengthUnitSymbol(units.diameter); return true; }
    if (kw == "ELEV") { outValue = formatDouble(convLen(data.elevM), step); return true; }
    if (kw == "ELEVUNIT") { outValue = lengthUnitSymbol(units.distance); return true; }
    if (kw == "HY_ELVCHG") { outValue = formatDouble(convLen(data.hyElvChgM), step); return true; }
    if (kw == "HY_ELVPCHG") { outValue = formatDouble(convPress(data.hyElvPChgM), step); return true; }
    if (kw == "HY_FLOW") { outValue = formatDouble(convFlow(data.hyFlowLs), step); return true; }
    if (kw == "HY_HL") { outValue = formatDouble(convPress(data.hyHlM), step); return true; }
    if (kw == "HY_MAX_F") { outValue = formatDouble(convFlow(data.hyMaxFlowLs), step); return true; }
    if (kw == "HY_MAX_HL") { outValue = formatDouble(convPress(data.hyMaxHlM), step); return true; }
    if (kw == "HY_MAX_P") { outValue = formatDouble(convPress(data.hyMaxPressM), step); return true; }
    if (kw == "HY_MAX_PABS") { outValue = formatDouble(convPress(data.hyMaxPabsM), step); return true; }
    if (kw == "HY_MAX_V") { outValue = formatDouble(convVel(data.hyMaxVelMs), step); return true; }
    if (kw == "HY_MIN_F") { outValue = formatDouble(convFlow(data.hyMinFlowLs), step); return true; }
    if (kw == "HY_MIN_HL") { outValue = formatDouble(convPress(data.hyMinHlM), step); return true; }
    if (kw == "HY_MIN_P") { outValue = formatDouble(convPress(data.hyMinPressM), step); return true; }
    if (kw == "HY_MIN_PABS") { outValue = formatDouble(convPress(data.hyMinPabsM), step); return true; }
    if (kw == "HY_MIN_V") { outValue = formatDouble(convVel(data.hyMinVelMs), step); return true; }
    if (kw == "HY_PRESS") { outValue = formatDouble(convPress(data.hyPressM), step); return true; }
    if (kw == "HY_PABS") { outValue = formatDouble(convPress(data.hyPabsM), step); return true; }
    if (kw == "LABEL") { outValue = data.label; return true; }
    if (kw == "LENGTH") { outValue = formatDouble(convLen(data.length2dM), step); return true; }
    if (kw == "LENGTH3D") { outValue = formatDouble(convLen(data.length3dM), step); return true; }
    if (kw == "LENUNIT") { outValue = lengthUnitSymbol(units.distance); return true; }
    if (kw == "NAME") { outValue = data.name; return true; }
    if (kw == "PRESSUNIT") { outValue = pressureUnitSymbol(units.pressure); return true; }
    if (kw == "ROLLS") { outValue = formatDouble(data.rolls2d, step); return true; }
    if (kw == "ROLLS3D") { outValue = formatDouble(data.rolls3d, step); return true; }
    if (kw == "TYPE") { outValue = data.type; return true; }
    if (kw == "UID") { outValue = std::to_string(data.uid); return true; }
    if (kw == "VELUNIT") { outValue = velocityUnitSymbol(units.velocity); return true; }
    if (kw == "USER") { outValue = data.userAttributes; return true; }

    if (kw.size() > 4 && kw.rfind("USER", 0) == 0) {
        const std::string suffix = rawKeyword.substr(4);
        bool allDigits = !suffix.empty();
        for (unsigned char ch : suffix) {
            if (!std::isdigit(ch)) {
                allDigits = false;
                break;
            }
        }
        if (allDigits) {
            const auto idxOpt = parseEntityIdStrict(suffix);
            const auto entries = splitUserAttributeEntries(data.userAttributes);
            if (idxOpt.has_value() && *idxOpt >= 1 && *idxOpt <= entries.size()) {
                outValue = entries[*idxOpt - 1];
            } else {
                outValue.clear();
            }
            return true;
        }
        // #USER<tag># or #USERTAG# lookup
        outValue = lookupUserTag(data.userAttributes, suffix);
        return true;
    }

    return false;
}

bool isNumericPlanKeyword(const std::string& upperKw) {
    static const std::unordered_set<std::string> kNumericKeywords = {
        "DEPTH", "DIA1", "DIA2", "ELEV",
        "HY_ELVCHG", "HY_ELVPCHG", "HY_FLOW", "HY_HL",
        "HY_MAX_F", "HY_MAX_HL", "HY_MAX_P", "HY_MAX_PABS", "HY_MAX_V",
        "HY_MIN_F", "HY_MIN_HL", "HY_MIN_P", "HY_MIN_PABS", "HY_MIN_V",
        "HY_PRESS", "HY_PABS",
        "LENGTH", "LENGTH3D", "ROLLS", "ROLLS3D", "UID"
    };
    return kNumericKeywords.contains(upperKw);
}

std::optional<double> resolveNumericPlanKeywordRaw(const std::string& rawKeyword,
                                                   const EntityLabelData& data,
                                                   const UnitSettings& units) {
    const std::string kw = toUpperAscii(rawKeyword);
    auto convLen = [&](double m) {
        return convertLength(m, LengthUnit::Meter, units.distance);
    };
    auto convDia = [&](double mm) {
        return convertLength(mm, LengthUnit::Millimeter, units.diameter);
    };
    auto convPress = [&](double m) {
        return convertPressure(m, PressureUnit::MeterHead, units.pressure);
    };
    auto convFlow = [&](double ls) {
        return convertFlow(ls, FlowUnit::LitersPerSecond, units.flow);
    };
    auto convVel = [&](double ms) {
        return convertVelocity(ms, VelocityUnit::MetersPerSecond, units.velocity);
    };

    double v = 0.0;
    bool matched = true;
    if (kw == "DEPTH") { v = convLen(data.depthM); }
    else if (kw == "DIA1") { v = convDia(data.dia1Mm); }
    else if (kw == "DIA2") { v = convDia(data.dia2Mm); }
    else if (kw == "ELEV") { v = convLen(data.elevM); }
    else if (kw == "HY_ELVCHG") { v = convLen(data.hyElvChgM); }
    else if (kw == "HY_ELVPCHG") { v = convPress(data.hyElvPChgM); }
    else if (kw == "HY_FLOW") { v = convFlow(data.hyFlowLs); }
    else if (kw == "HY_HL") { v = convPress(data.hyHlM); }
    else if (kw == "HY_MAX_F") { v = convFlow(data.hyMaxFlowLs); }
    else if (kw == "HY_MAX_HL") { v = convPress(data.hyMaxHlM); }
    else if (kw == "HY_MAX_P") { v = convPress(data.hyMaxPressM); }
    else if (kw == "HY_MAX_PABS") { v = convPress(data.hyMaxPabsM); }
    else if (kw == "HY_MAX_V") { v = convVel(data.hyMaxVelMs); }
    else if (kw == "HY_MIN_F") { v = convFlow(data.hyMinFlowLs); }
    else if (kw == "HY_MIN_HL") { v = convPress(data.hyMinHlM); }
    else if (kw == "HY_MIN_P") { v = convPress(data.hyMinPressM); }
    else if (kw == "HY_MIN_PABS") { v = convPress(data.hyMinPabsM); }
    else if (kw == "HY_MIN_V") { v = convVel(data.hyMinVelMs); }
    else if (kw == "HY_PRESS") { v = convPress(data.hyPressM); }
    else if (kw == "HY_PABS") { v = convPress(data.hyPabsM); }
    else if (kw == "LENGTH") { v = convLen(data.length2dM); }
    else if (kw == "LENGTH3D") { v = convLen(data.length3dM); }
    else if (kw == "ROLLS") { v = data.rolls2d; }
    else if (kw == "ROLLS3D") { v = data.rolls3d; }
    else if (kw == "UID") { v = static_cast<double>(data.uid); }
    else { matched = false; }

    if (matched) {
        return std::isfinite(v) ? std::optional<double>(v) : std::nullopt;
    }

    if (kw.size() > 4 && kw.rfind("USER", 0) == 0) {
        std::string resolved;
        if (resolvePlanKeyword(rawKeyword, std::nullopt, data, units, resolved)) {
            return parseTemplateNumber(resolved);
        }
    }
    return std::nullopt;
}

std::size_t findClosingTokenHash(const std::string& text, std::size_t startHashPos) {
    int bracketDepth = 0;
    for (std::size_t pos = startHashPos + 1; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (ch == '[') {
            ++bracketDepth;
        } else if (ch == ']') {
            if (bracketDepth > 0) {
                --bracketDepth;
            }
        } else if (ch == '#' && bracketDepth == 0) {
            return pos;
        }
    }
    // Unbalanced '[' inside token: fall back to next raw '#' so later valid tokens work.
    return text.find('#', startHashPos + 1);
}

std::string evaluateTemplateWithData(const std::string& templateText,
                                     const EntityLabelData& data,
                                     const UnitSettings& units) {
    std::string out;
    out.reserve(templateText.size() + 16);

    std::size_t i = 0;
    while (i < templateText.size()) {
        if (templateText[i] != '#') {
            out.push_back(templateText[i]);
            ++i;
            continue;
        }
        const std::size_t endPos = findClosingTokenHash(templateText, i);
        if (endPos == std::string::npos) {
            out.append(templateText.substr(i));
            break;
        }
        const std::string inner = templateText.substr(i + 1, endPos - i - 1);
        if (inner.empty()) {
            out.push_back('#');
            ++i;
            continue;
        }

        // Split optional rounding modifier #KEYWORD[+/-operand];step#
        std::string expr = inner;
        std::optional<double> step;
        std::size_t semiPos = std::string::npos;
        {
            int bDepth = 0;
            for (std::size_t k = 0; k < inner.size(); ++k) {
                if (inner[k] == '[') ++bDepth;
                else if (inner[k] == ']' && bDepth > 0) --bDepth;
                else if (inner[k] == ';' && bDepth == 0) {
                    semiPos = k;
                    break;
                }
            }
        }
        bool invalidStep = false;
        if (semiPos != std::string::npos) {
            expr = inner.substr(0, semiPos);
            const std::string stepStr = inner.substr(semiPos + 1);
            step = parsePositiveDoubleStrict(stepStr);
            if (!step.has_value()) {
                // Spec order #KW;step<op><operand>#: numeric step prefix followed
                // by the arithmetic suffix.
                std::size_t n = 0;
                while (n < stepStr.size() &&
                       (std::isdigit(static_cast<unsigned char>(stepStr[n])) ||
                        stepStr[n] == '.' || stepStr[n] == ',')) {
                    ++n;
                }
                if (n + 2 < stepStr.size() &&
                    (stepStr[n] == 'e' || stepStr[n] == 'E')) {
                    std::size_t m = n + 1;
                    if (stepStr[m] == '+' || stepStr[m] == '-') ++m;
                    std::size_t d0 = m;
                    while (m < stepStr.size() &&
                           std::isdigit(static_cast<unsigned char>(stepStr[m]))) {
                        ++m;
                    }
                    if (m > d0) n = m;
                }
                const auto lead = parsePositiveDoubleStrict(stepStr.substr(0, n));
                if (n > 0 && n < stepStr.size() && lead.has_value() &&
                    std::string("+-*/^|%").find(stepStr[n]) != std::string::npos) {
                    step = lead;
                    expr += stepStr.substr(n);
                } else {
                    invalidStep = true;
                }
            }
        }

        if (invalidStep) {
            out.append(templateText.substr(i, endPos - i + 1));
            i = endPos + 1;
            continue;
        }

        // M11 / FH-P3-05 / METHODS_AND_ALGORITHMS.md §11 #2: Full 7-operator
        // arithmetic label grammar (+, -, *, /, ^, |, %) supporting both literal
        // numbers and bracketed keyword operands (#KEYWORD+[#OTHER#]#, etc.),
        // with optional ;step rounding computed AFTER arithmetic on unrounded values.
        std::string keyword = expr;
        double rhsVal = 0.0;
        char op = '+';
        bool hasArithmetic = false;
        bool invalidArithmetic = false;

        auto isArithOp = [](char ch) -> bool {
            return ch == '+' || ch == '-' || ch == '*' || ch == '/' ||
                   ch == '^' || ch == '|' || ch == '%';
        };

        bool combinedBlocked = false;
        const auto isBlockedHy = [&](const std::string& k) {
            const std::string u = toUpperAscii(trimAscii(k));
            return data.isCombined && (u.rfind("HY_", 0) == 0 || u == "ACTFLOW");
        };
        const std::string upperExpr = toUpperAscii(expr);
        const bool startsUser = upperExpr.size() > 4 && upperExpr.rfind("USER", 0) == 0;
        {
            std::size_t opPos = std::string::npos;
            int bDepth = 0;
            for (std::size_t k = 0; k < expr.size(); ++k) {
                if (expr[k] == '[') ++bDepth;
                else if (expr[k] == ']' && bDepth > 0) --bDepth;
                else if (bDepth == 0 && isArithOp(expr[k])) {
                    opPos = k;
                    break;
                }
            }
            // USER<TAG> may be the left operand; a tag containing an operator
            // character that does not resolve to a number stays a plain tag.
            // An exact tag-name match always wins over arithmetic (#USERA-B# with
            // tags A and A-B reads tag "A-B").
            const bool exactUserTag =
                startsUser && findUserTag(data.userAttributes, trimAscii(expr.substr(4))).has_value();
            const bool userLhsNumeric =
                startsUser && !exactUserTag && opPos != std::string::npos && opPos > 4 &&
                resolveNumericPlanKeywordRaw(expr.substr(0, opPos), data, units)
                    .has_value();
            if (opPos != std::string::npos && (!startsUser || userLhsNumeric)) {
                hasArithmetic = true;
                if (opPos == 0 || opPos + 1 >= expr.size()) {
                    invalidArithmetic = true;
                } else {
                    keyword = expr.substr(0, opPos);
                    op = expr[opPos];
                    const std::string rhsStr = expr.substr(opPos + 1);
                    if (!startsUser && !isNumericPlanKeyword(toUpperAscii(keyword))) {
                        invalidArithmetic = true;
                    } else if (rhsStr.size() >= 3 && rhsStr.front() == '[' &&
                               rhsStr.back() == ']') {
                        const std::string inside =
                            trimAscii(rhsStr.substr(1, rhsStr.size() - 2));
                        if (inside.size() >= 3 && inside.front() == '#' &&
                            inside.back() == '#') {
                            const std::string otherKw =
                                inside.substr(1, inside.size() - 2);
                            if (isBlockedHy(otherKw)) {
                                combinedBlocked = true;
                            }
                            const auto resolvedRhs =
                                resolveNumericPlanKeywordRaw(otherKw, data, units);
                            if (!resolvedRhs.has_value()) {
                                if (!combinedBlocked) invalidArithmetic = true;
                            } else {
                                rhsVal = *resolvedRhs;
                            }
                        } else {
                            const auto parsedRhs = parseTemplateNumber(inside);
                            if (!parsedRhs.has_value()) {
                                invalidArithmetic = true;
                            } else {
                                rhsVal = *parsedRhs;
                            }
                        }
                    } else {
                        // Unbracketed numeric operand, may be signed / exponent
                        // form (#LENGTH*1e-3#, #LENGTH+-5#).
                        const auto parsedOffset = parseTemplateNumber(rhsStr);
                        if (!parsedOffset.has_value()) {
                            invalidArithmetic = true;
                        } else {
                            rhsVal = *parsedOffset;
                        }
                    }
                }
            }
        }
        if (hasArithmetic && !invalidArithmetic && isBlockedHy(keyword)) {
            combinedBlocked = true;
        }

        if (invalidArithmetic) {
            out.append(templateText.substr(i, endPos - i + 1));
            i = endPos + 1;
            continue;
        }

        std::string resolved;
        if (hasArithmetic && combinedBlocked) {
            // Hydraulic results cannot be aggregated over a combined run, with
            // or without arithmetic applied.
            out.append("****");
        } else if (hasArithmetic) {
            // Compute arithmetic on exact unrounded values before 3-dp or ;step rounding.
            const auto baseNum = resolveNumericPlanKeywordRaw(keyword, data, units);
            if (!baseNum.has_value()) {
                out.append(templateText.substr(i, endPos - i + 1));
            } else {
                double adjusted = 0.0;
                bool ok = true;
                switch (op) {
                    case '+': adjusted = *baseNum + rhsVal; break;
                    case '-': adjusted = *baseNum - rhsVal; break;
                    case '*': adjusted = *baseNum * rhsVal; break;
                    case '/':
                        if (std::abs(rhsVal) < 1e-12) {
                            ok = false;
                        } else {
                            adjusted = *baseNum / rhsVal;
                        }
                        break;
                    case '^': adjusted = std::pow(*baseNum, rhsVal); break;
                    case '|': adjusted = std::fabs(*baseNum - rhsVal); break;
                    case '%':
                        if (std::abs(rhsVal) < 1e-12) {
                            ok = false;
                        } else {
                            adjusted = std::fmod(*baseNum, rhsVal);
                        }
                        break;
                    default: ok = false; break;
                }
                if (!ok || !std::isfinite(adjusted)) {
                    out.append(templateText.substr(i, endPos - i + 1));
                } else {
                    if (std::abs(adjusted) < 1e-12) {
                        adjusted = 0.0;
                    }
                    out.append(formatDouble(adjusted, step));
                }
            }
        } else if (resolvePlanKeyword(keyword, step, data, units, resolved)) {
            out.append(resolved);
        } else {
            // Preserve unknown tokens unchanged.
            out.append(templateText.substr(i, endPos - i + 1));
        }
        i = endPos + 1;
    }
    return out;
}

// ---------- Label metadata encode / decode ----------

std::string formatCoordForAttr(double v) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(6) << v;
    return oss.str();
}

std::string buildLabelUserAttributes(const std::vector<EntityId>& targetIds,
                                     const Point2D& origin) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "AUTO_LABEL;TARGET=";
    for (std::size_t i = 0; i < targetIds.size(); ++i) {
        if (i > 0) {
            oss << ',';
        }
        oss << targetIds[i];
    }
    oss << ";ORIG=" << formatCoordForAttr(origin.x) << ',' << formatCoordForAttr(origin.y);
    return oss.str();
}

struct ParsedLabelMetadata {
    bool valid = false;
    std::vector<EntityId> targetIds;
    Point2D origin;
};

ParsedLabelMetadata parseLabelUserAttributes(const std::string& attrs) {
    ParsedLabelMetadata meta;
    const auto entries = splitUserAttributeEntries(attrs);
    if (entries.empty() || entries[0] != "AUTO_LABEL") {
        return meta;
    }
    bool hasTarget = false;
    bool hasOrig = false;
    for (std::size_t i = 1; i < entries.size(); ++i) {
        const auto eq = entries[i].find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = toUpperAscii(trimAscii(entries[i].substr(0, eq)));
        const std::string val = trimAscii(entries[i].substr(eq + 1));
        if (key == "TARGET") {
            std::size_t pos = 0;
            while (pos < val.size()) {
                const std::size_t comma = val.find(',', pos);
                const std::string tok = (comma == std::string::npos)
                                            ? val.substr(pos)
                                            : val.substr(pos, comma - pos);
                if (auto id = parseEntityIdStrict(tok); id.has_value()) {
                    meta.targetIds.push_back(*id);
                }
                if (comma == std::string::npos) {
                    break;
                }
                pos = comma + 1;
            }
            hasTarget = !meta.targetIds.empty();
        } else if (key == "ORIG") {
            const auto comma = val.find(',');
            if (comma != std::string::npos) {
                const auto ox = parseDoubleStrict(val.substr(0, comma));
                const auto oy = parseDoubleStrict(val.substr(comma + 1));
                if (ox.has_value() && oy.has_value()) {
                    meta.origin = Point2D{*ox, *oy};
                    hasOrig = true;
                }
            }
        }
    }
    meta.valid = hasTarget && hasOrig;
    return meta;
}

// ---------- Angle & geometry helpers for pipe grouping ----------

double undirectedAngleDiffDeg(double aDeg, double bDeg) {
    double diff = std::fmod(std::abs(aDeg - bDeg), 180.0);
    if (diff > 90.0) {
        diff = 180.0 - diff;
    }
    return diff;
}

const LabelRule* findRuleForType(const LabelSettings& settings, EntityType type) {
    for (const auto& rule : settings.rules) {
        if (rule.targetType == type && rule.enabled && !rule.templateText.empty()) {
            return &rule;
        }
    }
    return nullptr;
}

double adjustTextHeightForLength(double baseHeightM,
                                 const std::string& text,
                                 double segmentLengthM,
                                 bool checkLabelLength,
                                 double lengthAllowance = 0.9) {
    if (!checkLabelLength || segmentLengthM <= 1e-6 || text.empty()) {
        return baseHeightM;
    }
    const double allowance =
        (std::isfinite(lengthAllowance) && lengthAllowance > 0.0 && lengthAllowance <= 1.0)
            ? lengthAllowance
            : 0.9;
    const double allowedLenM = segmentLengthM * allowance;
    const double estimatedWidthM = static_cast<double>(text.size()) * baseHeightM * 0.6;
    if (estimatedWidthM > allowedLenM) {
        return std::max(0.05, baseHeightM * (allowedLenM / estimatedWidthM));
    }
    return baseHeightM;
}

std::string formatDiameterPair(double d1, double d2) {
    const double larger = std::max(d1, d2);
    const double smaller = std::min(d1, d2);
    return formatDouble(larger, std::nullopt) + "x" + formatDouble(smaller, std::nullopt);
}

std::string evaluateEntityTemplate(const std::string& templateText,
                                   const Project& project,
                                   const NodeElevationResolver& elevations,
                                   EntityId entityId,
                                   const HydraulicDesignReport* designReport) {
    const EntityLabelData data =
        buildEntityLabelData(project, elevations, entityId, designReport);
    return evaluateTemplateWithData(templateText, data, project.units);
}

// ---------- Concrete Labeling Engine ----------

class LabelingEngine final : public ILabelingEngine {
public:
    Result<LabelGenerationResult> createLabels(
        Project& project,
        const LabelSettings& settings,
        const HydraulicDesignReport* designReport) const override {
        LabelGenerationResult result;
        const std::string defaultLayer = builtInLayerName(BuiltInLayerId::Annotations);
        // One elevation resolver for the whole pass (D-R2-1); adding labels does not
        // change any node elevation.
        const NodeElevationResolver elevations(project);

        // Snapshot target entities first so adding labels does not mutate iteration order.
        std::vector<EntityId> pipeIds;
        std::vector<EntityId> nonPipeIds;
        for (const auto& [id, ent] : project.entities) {
            const EntityType type = getEntityType(ent);
            if (!findRuleForType(settings, type)) {
                continue;
            }
            if (type == EntityType::Pipe) {
                pipeIds.push_back(id);
            } else {
                nonPipeIds.push_back(id);
            }
        }

        // Handle pipes (optionally combining collinear connected same-catalog segments).
        if (const LabelRule* pipeRule = findRuleForType(settings, EntityType::Pipe)) {
            std::unordered_map<EntityId, PipeGeometryInfo> pipeGeoms;
            std::unordered_map<EntityId, std::vector<EntityId>> nodeToPipes;
            for (EntityId pid : pipeIds) {
                const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pid));
                if (!pipe) {
                    continue;
                }
                const auto geom = computePipeGeometry(project, elevations, *pipe);
                pipeGeoms.emplace(pid, geom);
                if (pipe->startNodeId != kInvalidEntityId) {
                    nodeToPipes[pipe->startNodeId].push_back(pid);
                }
                if (pipe->endNodeId != kInvalidEntityId) {
                    nodeToPipes[pipe->endNodeId].push_back(pid);
                }
            }

            // Combine: connected same-catalog pipes joined at a plain junction
            // (exactly two pipes) form a chain. Each chain is walked from a
            // canonical end (lowest pipe id) and cut into runs whose direction
            // stays within tolerance (strict <) of the run's FIRST segment, a
            // fixed reference, so the result does not depend on seed order.
            std::unordered_map<EntityId, std::vector<EntityId>> runOf;
            if (settings.combinePipeLabels) {
                std::sort(pipeIds.begin(), pipeIds.end());
                std::unordered_map<EntityId, std::vector<EntityId>> nbrs;
                for (EntityId pid : pipeIds) {
                    const auto* pipe = std::get_if<PipeEntity>(project.findEntity(pid));
                    if (!pipe || !pipeGeoms[pid].valid) {
                        continue;
                    }
                    auto& list = nbrs[pid];
                    for (EntityId nodeId : {pipe->startNodeId, pipe->endNodeId}) {
                        if (nodeId == kInvalidEntityId) {
                            continue;
                        }
                        const EntityVariant* nodeEnt = project.findEntity(nodeId);
                        if (!nodeEnt ||
                            getEntityType(*nodeEnt) != EntityType::HydraulicJunction) {
                            continue;
                        }
                        const auto it = nodeToPipes.find(nodeId);
                        if (it == nodeToPipes.end() || it->second.size() != 2) {
                            continue;
                        }
                        for (EntityId nextId : it->second) {
                            if (nextId == pid) {
                                continue;
                            }
                            const auto* nextPipe =
                                std::get_if<PipeEntity>(project.findEntity(nextId));
                            if (!nextPipe || !pipeGeoms[nextId].valid ||
                                nextPipe->catalogPipeId != pipe->catalogPipeId) {
                                continue;
                            }
                            if (std::find(list.begin(), list.end(), nextId) == list.end()) {
                                list.push_back(nextId);
                            }
                        }
                    }
                    std::sort(list.begin(), list.end());
                }
                std::unordered_set<EntityId> walked;
                const auto walkFrom = [&](EntityId start) {
                    std::vector<EntityId> chain;
                    EntityId cur = start;
                    while (!walked.contains(cur)) {
                        walked.insert(cur);
                        chain.push_back(cur);
                        EntityId next = kInvalidEntityId;
                        for (EntityId n : nbrs[cur]) {
                            if (!walked.contains(n)) {
                                next = n;
                                break;
                            }
                        }
                        if (next == kInvalidEntityId) {
                            break;
                        }
                        cur = next;
                    }
                    std::vector<EntityId> run;
                    double refAngle = 0.0;
                    for (EntityId pid : chain) {
                        const double ang = pipeGeoms[pid].rawDirAngleDeg;
                        if (run.empty()) {
                            refAngle = ang;
                        } else if (!(undirectedAngleDiffDeg(refAngle, ang) <
                                     settings.combineAngleToleranceDeg)) {
                            for (EntityId r : run) runOf[r] = run;
                            run.clear();
                            refAngle = ang;
                        }
                        run.push_back(pid);
                    }
                    for (EntityId r : run) runOf[r] = run;
                };
                // Open chains first (from their lowest-id end), then closed loops.
                for (EntityId pid : pipeIds) {
                    if (!walked.contains(pid) && nbrs.contains(pid) &&
                        nbrs[pid].size() <= 1) {
                        walkFrom(pid);
                    }
                }
                for (EntityId pid : pipeIds) {
                    if (!walked.contains(pid) && nbrs.contains(pid)) {
                        walkFrom(pid);
                    }
                }
            }

            std::unordered_set<EntityId> visited;
            for (EntityId seedId : pipeIds) {
                if (visited.contains(seedId)) {
                    continue;
                }
                std::vector<EntityId> group;
                if (settings.combinePipeLabels && runOf.contains(seedId)) {
                    group = runOf[seedId];
                    for (EntityId g : group) visited.insert(g);
                    std::sort(group.begin(), group.end());
                } else {
                    visited.insert(seedId);
                    group.push_back(seedId);
                }

                if (group.size() >= 2) {
                    ++result.combinedPipeGroups;
                }

                std::vector<EntityLabelData> groupData;
                groupData.reserve(group.size());
                double sumX = 0.0;
                double sumY = 0.0;
                double totalLen = 0.0;
                int validPosCount = 0;
                double angleDeg = 0.0;

                for (EntityId pid : group) {
                    groupData.push_back(buildEntityLabelData(project, elevations, pid, designReport));
                    const auto& g = pipeGeoms[pid];
                    if (g.valid) {
                        sumX += g.midpoint.x;
                        sumY += g.midpoint.y;
                        totalLen += g.length2dM;
                        if (validPosCount == 0) {
                            angleDeg = g.angleDeg;
                        }
                        ++validPosCount;
                    }
                }
                const Point2D anchor =
                    validPosCount > 0
                        ? Point2D{sumX / static_cast<double>(validPosCount),
                                  sumY / static_cast<double>(validPosCount)}
                        : Point2D{};

                const EntityLabelData combined = combinePipeLabelData(groupData);
                const std::string text =
                    evaluateTemplateWithData(pipeRule->templateText, combined, project.units);

                GeometricPrimitiveEntity lbl;
                lbl.kind = GeometricPrimitiveKind::Text;
                lbl.styleName = "AUTO_LABEL";
                lbl.filled = pipeRule->backgroundFill;
                lbl.lineType = pipeRule->border ? 1 : 0;
                lbl.textHeightM = adjustTextHeightForLength(
                    pipeRule->textHeightM, text, totalLen,
                    settings.checkLabelLength, settings.lengthAllowance);
                lbl.color = pipeRule->color;
                lbl.base.layer = pipeRule->layer.empty() ? defaultLayer : pipeRule->layer;
                lbl.points = {anchor};
                lbl.rotationDeg = angleDeg;
                lbl.text = text;
                lbl.base.userAttributes = buildLabelUserAttributes(group, anchor);

                const EntityId newId = project.addEntity(std::move(lbl));
                ++result.labelsCreated;
                result.labelEntityIds.push_back(newId);
            }
        }

        // Handle non-pipe entities.
        for (EntityId id : nonPipeIds) {
            const EntityVariant* ent = project.findEntity(id);
            if (!ent) {
                continue;
            }
            const LabelRule* rule = findRuleForType(settings, getEntityType(*ent));
            if (!rule) {
                continue;
            }
            const Point2D anchor = getEntityPosition2D(*ent).value_or(Point2D{});
            const std::string text =
                evaluateEntityTemplate(rule->templateText, project, elevations, id, designReport);

            GeometricPrimitiveEntity lbl;
            lbl.kind = GeometricPrimitiveKind::Text;
            lbl.styleName = "AUTO_LABEL";
            lbl.filled = rule->backgroundFill;
            lbl.lineType = rule->border ? 1 : 0;
            lbl.textHeightM = rule->textHeightM;
            lbl.color = rule->color;
            lbl.base.layer = rule->layer.empty() ? defaultLayer : rule->layer;
            lbl.points = {anchor};
            lbl.rotationDeg = 0.0;
            lbl.text = text;
            lbl.base.userAttributes = buildLabelUserAttributes({id}, anchor);

            const EntityId newId = project.addEntity(std::move(lbl));
            ++result.labelsCreated;
            result.labelEntityIds.push_back(newId);
        }

        return Result<LabelGenerationResult>::success(std::move(result));
    }

    Result<LabelGenerationResult> updateLabels(
        Project& project,
        const LabelSettings& settings,
        const HydraulicDesignReport* designReport) const override {
        LabelGenerationResult result;
        const std::string defaultLayer = builtInLayerName(BuiltInLayerId::Annotations);
        // One elevation resolver for the whole pass (D-R2-1); adding labels does not
        // change any node elevation.
        const NodeElevationResolver elevations(project);

        std::vector<EntityId> labelIds;
        for (const auto& [id, ent] : project.entities) {
            const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent);
            if (geo && geo->kind == GeometricPrimitiveKind::Text &&
                geo->styleName == "AUTO_LABEL") {
                labelIds.push_back(id);
            }
        }

        std::vector<EntityId> orphanIds;
        for (EntityId labelId : labelIds) {
            EntityVariant* labelVar = project.findEntityMutable(labelId);
            if (!labelVar) {
                continue;
            }
            auto* lbl = std::get_if<GeometricPrimitiveEntity>(labelVar);
            if (!lbl) {
                continue;
            }
            const ParsedLabelMetadata meta = parseLabelUserAttributes(lbl->base.userAttributes);
            if (!meta.valid) {
                continue;
            }

            std::vector<EntityId> liveTargets;
            for (EntityId tid : meta.targetIds) {
                if (project.findEntity(tid) != nullptr) {
                    liveTargets.push_back(tid);
                }
            }
            if (liveTargets.empty()) {
                orphanIds.push_back(labelId);
                continue;
            }

            const EntityVariant* firstTarget = project.findEntity(liveTargets.front());
            const EntityType targetType = getEntityType(*firstTarget);
            const LabelRule* rule = findRuleForType(settings, targetType);
            if (!rule) {
                continue;
            }

            std::string newText;
            Point2D freshAnchor{};
            double freshAngle = 0.0;
            double totalPipeLen = 0.0;

            if (targetType == EntityType::Pipe) {
                std::vector<EntityLabelData> items;
                items.reserve(liveTargets.size());
                double sx = 0.0;
                double sy = 0.0;
                int count = 0;
                for (EntityId tid : liveTargets) {
                    const auto* pipe = std::get_if<PipeEntity>(project.findEntity(tid));
                    if (!pipe) {
                        continue;
                    }
                    items.push_back(buildEntityLabelData(project, elevations, tid, designReport));
                    const auto geom = computePipeGeometry(project, elevations, *pipe);
                    if (geom.valid) {
                        sx += geom.midpoint.x;
                        sy += geom.midpoint.y;
                        totalPipeLen += geom.length2dM;
                        if (count == 0) {
                            freshAngle = geom.angleDeg;
                        }
                        ++count;
                    }
                }
                if (count > 0) {
                    freshAnchor = Point2D{sx / static_cast<double>(count),
                                          sy / static_cast<double>(count)};
                }
                const EntityLabelData combined = combinePipeLabelData(items);
                newText = evaluateTemplateWithData(rule->templateText, combined, project.units);
            } else {
                freshAnchor = getEntityPosition2D(*firstTarget).value_or(Point2D{});
                newText = evaluateEntityTemplate(rule->templateText, project, elevations,
                                                 liveTargets.front(), designReport);
            }

            const Point2D currentPos = lbl->points.empty() ? meta.origin : lbl->points.front();
            const double movedDist =
                std::hypot(currentPos.x - meta.origin.x, currentPos.y - meta.origin.y);

            lbl->text = newText;
            lbl->color = rule->color;
            lbl->filled = rule->backgroundFill;
            lbl->lineType = rule->border ? 1 : 0;
            lbl->base.layer = rule->layer.empty() ? defaultLayer : rule->layer;
            lbl->textHeightM =
                targetType == EntityType::Pipe
                    ? adjustTextHeightForLength(
                          rule->textHeightM, newText, totalPipeLen, settings.checkLabelLength,
                          settings.lengthAllowance)
                    : rule->textHeightM;

            if (movedDist > settings.moveToleranceM) {
                // Keep the user's manually moved position intact.
                ++result.labelsPreservedByMoveTolerance;
            } else {
                lbl->points = {freshAnchor};
                lbl->rotationDeg = freshAngle;
                lbl->base.userAttributes = buildLabelUserAttributes(liveTargets, freshAnchor);
            }

            ++result.labelsUpdated;
            result.labelEntityIds.push_back(labelId);
        }

        for (EntityId orphanId : orphanIds) {
            project.entities.erase(orphanId);
        }

        return Result<LabelGenerationResult>::success(std::move(result));
    }

    Result<PipeReductionResult> createPipeReductions(
        Project& project,
        const std::string& targetLayer) const override {
        PipeReductionResult result;
        const std::string layer =
            targetLayer.empty() ? builtInLayerName(BuiltInLayerId::Annotations) : targetLayer;

        // Collect existing PIPE_REDUCTION symbol locations for idempotence.
        std::vector<Point2D> existingReductions;
        for (const auto& [id, ent] : project.entities) {
            (void)id;
            const auto* geo = std::get_if<GeometricPrimitiveEntity>(&ent);
            if (geo && geo->kind == GeometricPrimitiveKind::Symbol &&
                geo->styleName == "PIPE_REDUCTION" && !geo->points.empty()) {
                existingReductions.push_back(geo->points.front());
            }
        }

        // Map nodeId -> attached pipes.
        std::map<EntityId, std::vector<const PipeEntity*>> nodeToPipes;
        for (const auto& [id, ent] : project.entities) {
            (void)id;
            const auto* pipe = std::get_if<PipeEntity>(&ent);
            if (!pipe) {
                continue;
            }
            if (pipe->startNodeId != kInvalidEntityId) {
                nodeToPipes[pipe->startNodeId].push_back(pipe);
            }
            if (pipe->endNodeId != kInvalidEntityId) {
                nodeToPipes[pipe->endNodeId].push_back(pipe);
            }
        }

        for (const auto& [nodeId, pipes] : nodeToPipes) {
            if (pipes.size() < 2) {
                continue;
            }
            const EntityVariant* nodeEnt = project.findEntity(nodeId);
            if (!nodeEnt || getEntityType(*nodeEnt) != EntityType::HydraulicJunction) {
                continue;
            }
            const auto posOpt = getEntityPosition2D(*nodeEnt);
            if (!posOpt.has_value()) {
                continue;
            }
            const Point2D pos = *posOpt;

            // Collect attached pipes paired with their catalog nominal diameter.
            struct AttachedPipeInfo {
                const PipeEntity* pipe = nullptr;
                const PipeCatalogItem* cat = nullptr;
                double nominalDiaMm = 0.0;
            };
            std::vector<AttachedPipeInfo> attached;
            attached.reserve(pipes.size());
            for (const PipeEntity* pipe : pipes) {
                const auto* cat = findCatalogById(project.catalog.pipes, pipe->catalogPipeId);
                if (cat && cat->nominalDiameterMm > 0.0) {
                    attached.push_back(AttachedPipeInfo{pipe, cat, cat->nominalDiameterMm});
                }
            }
            if (attached.size() < 2) {
                continue;
            }

            std::sort(attached.begin(), attached.end(),
                      [](const AttachedPipeInfo& a, const AttachedPipeInfo& b) {
                          return a.nominalDiaMm < b.nominalDiaMm;
                      });
            const AttachedPipeInfo& smallest = attached.front();
            const double minDia = smallest.nominalDiaMm;
            const double maxDia = attached.back().nominalDiaMm;
            if (std::abs(maxDia - minDia) <= 1e-3) {
                continue;
            }

            // METHODS_AND_ALGORITHMS.md §11 #3: offset reducer symbol along the
            // smaller-diameter pipe by k_space * B_base * (S_sym / 5.0), capped inside
            // the segment so it never crosses past the pipe midpoint.
            const EntityId otherNodeId =
                (smallest.pipe->startNodeId == nodeId) ? smallest.pipe->endNodeId
                                                       : smallest.pipe->startNodeId;
            double dirX = 1.0;
            double dirY = 0.0;
            double smallLen = 0.0;
            if (const auto* otherEnt = project.findEntity(otherNodeId)) {
                if (const auto otherPos = getEntityPosition2D(*otherEnt); otherPos.has_value()) {
                    const double dx = otherPos->x - pos.x;
                    const double dy = otherPos->y - pos.y;
                    smallLen = std::hypot(dx, dy);
                    if (smallLen > 1e-9) {
                        dirX = dx / smallLen;
                        dirY = dy / smallLen;
                    }
                }
            }
            constexpr double kSpaceFactor = 1.0;
            constexpr double kBaseOffsetM = 0.5;
            constexpr double kSymbolSize = 5.0;
            const double rawOffsetM = kSpaceFactor * kBaseOffsetM * (kSymbolSize / 5.0);
            const double offsetM = (smallLen > 1e-6)
                                       ? std::min(0.45 * smallLen, rawOffsetM)
                                       : 0.0;
            const Point2D placedPos{pos.x + dirX * offsetM, pos.y + dirY * offsetM};

            // Idempotence check: skip if a PIPE_REDUCTION already exists near either
            // the placed offset location or the junction itself.
            // Only an existing symbol at (essentially) the same spot counts; a
            // wide radius would suppress real symbols on short middle pipes.
            constexpr double idempTol = 1e-3;
            bool alreadyExists = false;
            for (const Point2D& existing : existingReductions) {
                if (std::hypot(existing.x - placedPos.x, existing.y - placedPos.y) <= 1e-3 ||
                    std::hypot(existing.x - pos.x, existing.y - pos.y) <= idempTol) {
                    alreadyExists = true;
                    break;
                }
            }
            if (alreadyExists) {
                continue;
            }

            const double rotDeg = (smallLen > 1e-9)
                                      ? (std::atan2(dirY, dirX) * 180.0 / kPi)
                                      : 0.0;

            GeometricPrimitiveEntity sym;
            sym.kind = GeometricPrimitiveKind::Symbol;
            sym.styleName = "PIPE_REDUCTION";
            sym.text = formatDiameterPair(maxDia, minDia);
            sym.points = {placedPos};
            sym.rotationDeg = rotDeg;
            sym.base.layer = layer;
            if (smallest.cat && smallest.cat->base.visual.plottingColor.a > 0) {
                sym.color = smallest.cat->base.visual.plottingColor;
            }

            const EntityId newId = project.addEntity(std::move(sym));
            existingReductions.push_back(placedPos);
            ++result.reductionsCreated;
            result.createdEntityIds.push_back(newId);
        }

        return Result<PipeReductionResult>::success(std::move(result));
    }
};

}  // namespace

LabelSettings LabelSettings::createDefaults() {
    LabelSettings s;
    s.combinePipeLabels = true;
    s.combineAngleToleranceDeg = 5.0;
    s.checkLabelLength = true;
    s.moveToleranceM = 0.5;

    const std::string layer = builtInLayerName(BuiltInLayerId::Annotations);

    s.rules.push_back(LabelRule{
        EntityType::Pipe,
        true,
        "#DIA1##DIAUNIT# #LENGTH;0.1##LENUNIT#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});

    s.rules.push_back(LabelRule{
        EntityType::ControlValve,
        true,
        "#NAME#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});

    s.rules.push_back(LabelRule{
        EntityType::Outlet,
        true,
        "#DESC# #HY_PRESS;0.1##PRESSUNIT#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});

    s.rules.push_back(LabelRule{
        EntityType::WaterSupply,
        true,
        "#NAME# #HY_PRESS;0.1##PRESSUNIT#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});

    s.rules.push_back(LabelRule{
        EntityType::HydraulicJunction,
        true,
        "#ELEV;0.01##ELEVUNIT#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});


    // Milestone 13: tapes have their own label category (disabled by default).
    s.rules.push_back(LabelRule{
        EntityType::Tape,
        false,
        "#DESC# #LENGTH;0.1##LENUNIT#",
        layer,
        0.25,
        ColorRgba{0, 0, 0, 255},
        false,
        false});

    return s;
}

double roundToStep(double value, double step) {
    if (step <= 0.0 || !std::isfinite(step) || !std::isfinite(value)) {
        return value;
    }
    // Half-way cases must round away from zero even though value/step is
    // inexact (0.35/0.1 = 3.4999999999999996): nudge by a relative epsilon.
    const double q = value / step;
    // Capped: a purely relative eps reaches 0.5 at q = 5e8 and would round .4 up.
    const double eps = std::min(1e-9 * std::max(1.0, std::abs(q)), 1e-6);
    return std::round(q + (q < 0.0 ? -eps : eps)) * step;
}

std::string evaluateEntityLabelTemplate(
    const std::string& templateText,
    const Project& project,
    EntityId entityId,
    const HydraulicDesignReport* designReport) {
    const NodeElevationResolver elevations(project);
    return evaluateEntityTemplate(templateText, project, elevations, entityId, designReport);
}

std::unique_ptr<ILabelingEngine> createLabelingEngine() {
    return std::make_unique<LabelingEngine>();
}

}  // namespace irrigation::core
