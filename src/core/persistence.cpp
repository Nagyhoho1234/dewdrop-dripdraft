// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/persistence.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "irrigation/contracts/validation.hpp"
#include "utf8_text.hpp"

namespace irrigation::core {

namespace {

using json = nlohmann::json;

// ---------- JSON pre-scanner (FH-P0-01) ----------

constexpr std::size_t kMaxJsonPayloadBytes = 64u * 1024u * 1024u;  // 64 MiB
constexpr std::size_t kMaxJsonNestingDepth = 64u;

bool validateJsonDepthAndSize(std::string_view input, std::string& errorMessage) {
    if (input.size() > kMaxJsonPayloadBytes) {
        errorMessage = "JSON payload exceeds maximum allowed size of 64 MiB.";
        return false;
    }

    std::array<char, kMaxJsonNestingDepth> stack{};
    std::size_t depth = 0;
    bool inString = false;
    bool escaped = false;

    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (inString) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                inString = false;
            }
            continue;
        }

        if (ch == '"') {
            inString = true;
            escaped = false;
        } else if (ch == '{' || ch == '[') {
            if (depth >= kMaxJsonNestingDepth) {
                errorMessage = "JSON nesting depth exceeds maximum allowed depth of 64.";
                return false;
            }
            stack[depth++] = ch;
        } else if (ch == '}' || ch == ']') {
            if (depth == 0) {
                errorMessage = "Malformed JSON: unexpected closing delimiter.";
                return false;
            }
            const char expected = (ch == '}') ? '{' : '[';
            if (stack[depth - 1] != expected) {
                errorMessage = "Malformed JSON: mismatched closing delimiter.";
                return false;
            }
            --depth;
        }
    }

    if (inString) {
        errorMessage = "Malformed JSON: unterminated string literal.";
        return false;
    }
    if (depth != 0) {
        errorMessage = "Malformed JSON: unclosed object or array.";
        return false;
    }
    return true;
}

// ---------- UnknownData helpers ----------

void mergeUnknownInto(json& obj, const UnknownData& unknown) {
    if (unknown.empty()) {
        return;
    }
    std::string scanErr;
    if (!validateJsonDepthAndSize(unknown.extraJson, scanErr)) {
        return;
    }
    const json extra = json::parse(unknown.extraJson, nullptr, false);
    if (!extra.is_object()) {
        return;
    }
    for (auto it = extra.begin(); it != extra.end(); ++it) {
        if (!obj.contains(it.key())) {
            obj[it.key()] = it.value();
        }
    }
}

void captureUnknownFrom(const json& obj,
                        std::initializer_list<const char*> knownKeys,
                        UnknownData& unknown) {
    std::unordered_set<std::string_view> known;
    known.reserve(knownKeys.size());
    for (const char* k : knownKeys) {
        known.emplace(k);
    }
    json extra = json::object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!known.contains(it.key())) {
            extra[it.key()] = it.value();
        }
    }
    if (!extra.empty()) {
        unknown.extraJson = extra.dump();
    } else {
        unknown.extraJson.clear();
    }
}

// ---------- Safe JSON getters ----------

[[noreturn]] void throwBadNumber(const char* key, const char* why) {
    throw json::other_error::create(
        501, std::string("Invalid numeric value for '") + key + "': " + why, nullptr);
}

double jsonToFiniteDouble(const json& v, const char* key) {
    if (!v.is_number()) {
        throw json::type_error::create(302, std::string("'") + key + "' must be a number", &v);
    }
    const double d = v.get<double>();
    if (!std::isfinite(d)) {
        throwBadNumber(key, "non-finite (NaN/inf/overflow)");
    }
    // Subnormal magnitudes (e.g. 1e-320) are never a real physical quantity and lose all
    // precision; they would pass "> 0" checks while behaving like zero in divisions.
    if (d != 0.0 && std::abs(d) < std::numeric_limits<double>::min()) {
        throwBadNumber(key, "subnormal (denormalized) value");
    }
    return d;
}

// Range-checked integer conversion: no wrap-around, no float->int UB.
template <typename T>
T jsonToIntegral(const json& v, const char* key) {
    if (v.is_number_unsigned()) {
        const auto u = v.get<std::uint64_t>();
        if (!std::in_range<T>(u)) {
            throwBadNumber(key, "out of range");
        }
        return static_cast<T>(u);
    }
    if (v.is_number_integer()) {
        const auto i = v.get<std::int64_t>();
        if (!std::in_range<T>(i)) {
            throwBadNumber(key, "out of range");
        }
        return static_cast<T>(i);
    }
    if (v.is_number_float()) {
        const double d = v.get<double>();
        if (!std::isfinite(d) || d != std::floor(d) || d < -9.2e18 || d > 9.2e18) {
            throwBadNumber(key, "not an in-range integer");
        }
        const auto i = static_cast<std::int64_t>(d);
        if (!std::in_range<T>(i)) {
            throwBadNumber(key, "out of range");
        }
        return static_cast<T>(i);
    }
    throw json::type_error::create(302, std::string("'") + key + "' must be an integer", &v);
}

template <typename T>
T getOr(const json& j, const char* key, const T& fallback) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    if constexpr (std::is_same_v<T, bool>) {
        return it->get<bool>();
    } else if constexpr (std::is_integral_v<T>) {
        return jsonToIntegral<T>(*it, key);
    } else if constexpr (std::is_floating_point_v<T>) {
        return static_cast<T>(jsonToFiniteDouble(*it, key));
    } else {
        return it->get<T>();
    }
}

std::optional<std::string> getOptionalString(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return std::nullopt;
    }
    return it->get<std::string>();
}

std::optional<double> getOptionalDouble(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return std::nullopt;
    }
    return jsonToFiniteDouble(*it, key);
}

// Entity ids / references: integers in [0, kMaxEntityId] only (no wrap-around).
EntityId jsonToEntityId(const json& v, const char* key) {
    const EntityId id = jsonToIntegral<EntityId>(v, key);
    if (id > kMaxEntityId) {
        throwBadNumber(key, "entity id exceeds 2^53-1");
    }
    return id;
}

EntityId getEntityIdOr(const json& j, const char* key, EntityId fallback) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    return jsonToEntityId(*it, key);
}

std::optional<EntityId> getOptionalEntityId(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return std::nullopt;
    }
    return jsonToEntityId(*it, key);
}

json optStringToJson(const std::optional<std::string>& v) {
    return v.has_value() ? json(*v) : json(nullptr);
}

json optDoubleToJson(const std::optional<double>& v) {
    return v.has_value() ? json(*v) : json(nullptr);
}

json optEntityIdToJson(const std::optional<EntityId>& v) {
    return v.has_value() ? json(*v) : json(nullptr);
}

// ---------- Enum string conversions (ARCHITECTURE.md Section 4.3) ----------

std::string toString(UnitPreset v) {
    return v == UnitPreset::US ? "us" : "metric";
}
UnitPreset parseUnitPreset(const std::string& s) {
    if (s == "metric") return UnitPreset::Metric;
    if (s == "us") return UnitPreset::US;
    throw json::other_error::create(501, "Unknown unit preset: " + s, nullptr);
}

std::string toString(LengthUnit v) {
    switch (v) {
        case LengthUnit::Meter: return "m";
        case LengthUnit::Millimeter: return "mm";
        case LengthUnit::Foot: return "ft";
        case LengthUnit::Inch: return "in";
        case LengthUnit::Centimeter: return "cm";
    }
    return "m";
}
LengthUnit parseLengthUnit(const std::string& s) {
    if (s == "m") return LengthUnit::Meter;
    if (s == "mm") return LengthUnit::Millimeter;
    if (s == "ft") return LengthUnit::Foot;
    if (s == "in") return LengthUnit::Inch;
    if (s == "cm") return LengthUnit::Centimeter;
    throw json::other_error::create(501, "Unknown length unit: " + s, nullptr);
}

std::string toString(PaperUnit v) {
    return v == PaperUnit::Inch ? "in" : "mm";
}
PaperUnit parsePaperUnit(const std::string& s) {
    if (s == "mm") return PaperUnit::Millimeter;
    if (s == "in") return PaperUnit::Inch;
    throw json::other_error::create(501, "Unknown paper unit: " + s, nullptr);
}

std::string toString(PressureUnit v) {
    switch (v) {
        case PressureUnit::MeterHead: return "m";
        case PressureUnit::FootHead: return "ft";
        case PressureUnit::KPa: return "kPa";
        case PressureUnit::KgPerCm2: return "kg/cm2";
        case PressureUnit::Psi: return "psi";
        case PressureUnit::Atm: return "atm";
        case PressureUnit::Bar: return "bar";
    }
    return "m";
}
PressureUnit parsePressureUnit(const std::string& s) {
    if (s == "m") return PressureUnit::MeterHead;
    if (s == "ft") return PressureUnit::FootHead;
    if (s == "kPa") return PressureUnit::KPa;
    if (s == "kg/cm2") return PressureUnit::KgPerCm2;
    if (s == "psi") return PressureUnit::Psi;
    if (s == "atm") return PressureUnit::Atm;
    if (s == "bar") return PressureUnit::Bar;
    throw json::other_error::create(501, "Unknown pressure unit: " + s, nullptr);
}

std::string toString(FlowUnit v) {
    switch (v) {
        case FlowUnit::LitersPerSecond: return "L/s";
        case FlowUnit::LitersPerMinute: return "L/min";
        case FlowUnit::LitersPerHour: return "L/h";
        case FlowUnit::CubicMetersPerHour: return "m3/h";
        case FlowUnit::UsGpm: return "us_gpm";
        case FlowUnit::UsGph: return "us_gph";
        case FlowUnit::ImperialGpm: return "imp_gpm";
        case FlowUnit::ImperialGph: return "imp_gph";
    }
    return "L/min";
}
FlowUnit parseFlowUnit(const std::string& s) {
    if (s == "L/s") return FlowUnit::LitersPerSecond;
    if (s == "L/min") return FlowUnit::LitersPerMinute;
    if (s == "L/h") return FlowUnit::LitersPerHour;
    if (s == "m3/h") return FlowUnit::CubicMetersPerHour;
    if (s == "us_gpm") return FlowUnit::UsGpm;
    if (s == "us_gph") return FlowUnit::UsGph;
    if (s == "imp_gpm") return FlowUnit::ImperialGpm;
    if (s == "imp_gph") return FlowUnit::ImperialGph;
    throw json::other_error::create(501, "Unknown flow unit: " + s, nullptr);
}

std::string toString(VelocityUnit v) {
    return v == VelocityUnit::FeetPerSecond ? "ft/s" : "m/s";
}
VelocityUnit parseVelocityUnit(const std::string& s) {
    if (s == "m/s") return VelocityUnit::MetersPerSecond;
    if (s == "ft/s") return VelocityUnit::FeetPerSecond;
    throw json::other_error::create(501, "Unknown velocity unit: " + s, nullptr);
}

std::string toString(AreaUnit v) {
    switch (v) {
        case AreaUnit::SquareMeters: return "m2";
        case AreaUnit::Hectares: return "ha";
        case AreaUnit::SquareFeet: return "ft2";
        case AreaUnit::Acres: return "ac";
    }
    return "m2";
}
AreaUnit parseAreaUnit(const std::string& s) {
    if (s == "m2") return AreaUnit::SquareMeters;
    if (s == "ha") return AreaUnit::Hectares;
    if (s == "ft2") return AreaUnit::SquareFeet;
    if (s == "ac") return AreaUnit::Acres;
    throw json::other_error::create(501, "Unknown area unit: " + s, nullptr);
}

std::string toString(VolumeUnit v) {
    switch (v) {
        case VolumeUnit::CubicMeters: return "m3";
        case VolumeUnit::Liters: return "L";
        case VolumeUnit::UsGallons: return "us_gal";
        case VolumeUnit::CubicFeet: return "ft3";
        case VolumeUnit::AcreFeet: return "ac_ft";
    }
    return "m3";
}
VolumeUnit parseVolumeUnit(const std::string& s) {
    if (s == "m3") return VolumeUnit::CubicMeters;
    if (s == "L") return VolumeUnit::Liters;
    if (s == "us_gal") return VolumeUnit::UsGallons;
    if (s == "ft3") return VolumeUnit::CubicFeet;
    if (s == "ac_ft") return VolumeUnit::AcreFeet;
    throw json::other_error::create(501, "Unknown volume unit: " + s, nullptr);
}

std::string toString(PrecipitationUnit v) {
    return v == PrecipitationUnit::InchesPerHour ? "in/h" : "mm/h";
}
PrecipitationUnit parsePrecipitationUnit(const std::string& s) {
    if (s == "mm/h") return PrecipitationUnit::MillimetersPerHour;
    if (s == "in/h") return PrecipitationUnit::InchesPerHour;
    throw json::other_error::create(501, "Unknown precipitation unit: " + s, nullptr);
}

std::string toString(DesignSize v) {
    switch (v) {
        case DesignSize::Small: return "small";
        case DesignSize::Medium: return "medium";
        case DesignSize::Large: return "large";
    }
    return "medium";
}
DesignSize parseDesignSize(const std::string& s) {
    if (s == "small") return DesignSize::Small;
    if (s == "medium") return DesignSize::Medium;
    if (s == "large") return DesignSize::Large;
    throw json::other_error::create(501, "Unknown design_size: " + s, nullptr);
}

std::string toString(PricingType v) {
    switch (v) {
        case PricingType::Wholesale: return "wholesale";
        case PricingType::Retail: return "retail";
        case PricingType::Multiplier: return "multiplier";
    }
    return "wholesale";
}
PricingType parsePricingType(const std::string& s) {
    if (s == "wholesale") return PricingType::Wholesale;
    if (s == "retail") return PricingType::Retail;
    if (s == "multiplier") return PricingType::Multiplier;
    throw json::other_error::create(501, "Unknown default_pricing_type: " + s, nullptr);
}

std::string toString(BasePriceType v) {
    return v == BasePriceType::Retail ? "retail" : "wholesale";
}
BasePriceType parseBasePriceType(const std::string& s) {
    if (s == "wholesale") return BasePriceType::Wholesale;
    if (s == "retail") return BasePriceType::Retail;
    throw json::other_error::create(501, "Unknown base_price: " + s, nullptr);
}

std::string toString(PriceBasis v) {
    return v == PriceBasis::PerRoll ? "per_roll" : "per_length";
}
PriceBasis parsePriceBasis(const json& j) {
    auto it = j.find("price_basis");
    if (it == j.end() || !it->is_string()) {
        return PriceBasis::PerLength;
    }
    const std::string s = it->get<std::string>();
    if (s == "per_roll") {
        return PriceBasis::PerRoll;
    }
    // DEC-12: legacy/missing/unknown values default to PerLength.
    return PriceBasis::PerLength;
}

std::string toString(ConnectionGender v) {
    switch (v) {
        case ConnectionGender::None: return "none";
        case ConnectionGender::Male: return "male";
        case ConnectionGender::Female: return "female";
    }
    return "none";
}
ConnectionGender parseConnectionGender(const std::string& s) {
    if (s == "none") return ConnectionGender::None;
    if (s == "male") return ConnectionGender::Male;
    if (s == "female") return ConnectionGender::Female;
    throw json::other_error::create(501, "Unknown gender: " + s, nullptr);
}

std::string toString(OutletArcType v) {
    switch (v) {
        case OutletArcType::Fixed: return "fixed";
        case OutletArcType::Variable: return "variable";
        case OutletArcType::Matched: return "matched";
        case OutletArcType::DemandPoint: return "demand_point";
    }
    return "fixed";
}
OutletArcType parseOutletArcType(const std::string& s) {
    if (s == "fixed") return OutletArcType::Fixed;
    if (s == "variable") return OutletArcType::Variable;
    if (s == "matched") return OutletArcType::Matched;
    if (s == "demand_point") return OutletArcType::DemandPoint;
    throw json::other_error::create(501, "Unknown arc_type: " + s, nullptr);
}

std::string toString(PipeNetworkRole v) {
    switch (v) {
        case PipeNetworkRole::Unclassified: return "unclassified";
        case PipeNetworkRole::Mainline: return "mainline";
        case PipeNetworkRole::Zone: return "zone";
    }
    return "unclassified";
}
PipeNetworkRole parsePipeNetworkRole(const std::string& s) {
    if (s == "unclassified") return PipeNetworkRole::Unclassified;
    if (s == "mainline") return PipeNetworkRole::Mainline;
    if (s == "zone") return PipeNetworkRole::Zone;
    throw json::other_error::create(501, "Unknown network_role: " + s, nullptr);
}

std::string toString(ZonePipeType v) {
    return v == ZonePipeType::L ? "L" : "Z";
}
ZonePipeType parseZonePipeType(const std::string& s) {
    if (s == "L") return ZonePipeType::L;
    if (s == "Z") return ZonePipeType::Z;
    throw json::other_error::create(501, "Unknown downstream_pipe_type: " + s, nullptr);
}

std::string toString(WaterRequirementMode v) {
    return v == WaterRequirementMode::Volume ? "volume" : "depth";
}
WaterRequirementMode parseWaterRequirementMode(const std::string& s) {
    if (s == "depth") return WaterRequirementMode::Depth;
    if (s == "volume") return WaterRequirementMode::Volume;
    throw json::other_error::create(501, "Unknown requirement_mode: " + s, nullptr);
}

std::string toString(DiagnosticSeverity v) {
    switch (v) {
        case DiagnosticSeverity::Info: return "info";
        case DiagnosticSeverity::Warning: return "warning";
        case DiagnosticSeverity::Error: return "error";
    }
    return "info";
}
DiagnosticSeverity parseDiagnosticSeverity(const std::string& s) {
    if (s == "info") return DiagnosticSeverity::Info;
    if (s == "warning") return DiagnosticSeverity::Warning;
    if (s == "error") return DiagnosticSeverity::Error;
    throw json::other_error::create(501, "Unknown severity: " + s, nullptr);
}

std::string toString(CatalogGroup v) {
    switch (v) {
        case CatalogGroup::Pipes: return "pipes";
        case CatalogGroup::Tapes: return "tapes";
        case CatalogGroup::Valves: return "valves";
        case CatalogGroup::OtherHydraulics: return "other_hydraulics";
        case CatalogGroup::Pumps: return "pumps";
        case CatalogGroup::Outlets: return "outlets";
        case CatalogGroup::Nozzles: return "nozzles";
        case CatalogGroup::OutletConnectors: return "outlet_connectors";
        case CatalogGroup::LateralTakeOffs: return "lateral_take_offs";
        case CatalogGroup::Couplers: return "couplers";
        case CatalogGroup::Elbows: return "elbows";
        case CatalogGroup::Tees: return "tees";
        case CatalogGroup::Crosses: return "crosses";
        case CatalogGroup::Wires: return "wires";
        case CatalogGroup::Controllers: return "controllers";
        case CatalogGroup::Lights: return "lights";
        case CatalogGroup::OtherElectrics: return "other_electrics";
        case CatalogGroup::Miscellaneous: return "miscellaneous";
    }
    return "miscellaneous";
}
CatalogGroup parseCatalogGroup(const std::string& s) {
    if (s == "pipes") return CatalogGroup::Pipes;
    if (s == "tapes") return CatalogGroup::Tapes;
    if (s == "valves") return CatalogGroup::Valves;
    if (s == "other_hydraulics") return CatalogGroup::OtherHydraulics;
    if (s == "pumps") return CatalogGroup::Pumps;
    if (s == "outlets") return CatalogGroup::Outlets;
    if (s == "nozzles") return CatalogGroup::Nozzles;
    if (s == "outlet_connectors") return CatalogGroup::OutletConnectors;
    if (s == "lateral_take_offs") return CatalogGroup::LateralTakeOffs;
    if (s == "couplers") return CatalogGroup::Couplers;
    if (s == "elbows") return CatalogGroup::Elbows;
    if (s == "tees") return CatalogGroup::Tees;
    if (s == "crosses") return CatalogGroup::Crosses;
    if (s == "wires") return CatalogGroup::Wires;
    if (s == "controllers") return CatalogGroup::Controllers;
    if (s == "lights") return CatalogGroup::Lights;
    if (s == "other_electrics") return CatalogGroup::OtherElectrics;
    if (s == "miscellaneous") return CatalogGroup::Miscellaneous;
    throw json::other_error::create(501, "Unknown catalog_group: " + s, nullptr);
}

std::string toString(GeometricPrimitiveKind v) {
    switch (v) {
        case GeometricPrimitiveKind::Point: return "point";
        case GeometricPrimitiveKind::SingleLine: return "single_line";
        case GeometricPrimitiveKind::DoubleLine: return "double_line";
        case GeometricPrimitiveKind::Polyline: return "polyline";
        case GeometricPrimitiveKind::Rectangle: return "rectangle";
        case GeometricPrimitiveKind::Polygon: return "polygon";
        case GeometricPrimitiveKind::Circle: return "circle";
        case GeometricPrimitiveKind::Ellipse: return "ellipse";
        case GeometricPrimitiveKind::BezierCurve: return "bezier_curve";
        case GeometricPrimitiveKind::SplineCurve: return "spline_curve";
        case GeometricPrimitiveKind::Arc: return "arc";
        case GeometricPrimitiveKind::Hatch: return "hatch";
        case GeometricPrimitiveKind::Fill: return "fill";
        case GeometricPrimitiveKind::Text: return "text";
        case GeometricPrimitiveKind::Symbol: return "symbol";
        case GeometricPrimitiveKind::Dimension: return "dimension";
    }
    return "polyline";
}
GeometricPrimitiveKind parseGeometricPrimitiveKind(const std::string& s) {
    if (s == "point") return GeometricPrimitiveKind::Point;
    if (s == "single_line") return GeometricPrimitiveKind::SingleLine;
    if (s == "double_line") return GeometricPrimitiveKind::DoubleLine;
    if (s == "polyline") return GeometricPrimitiveKind::Polyline;
    if (s == "rectangle") return GeometricPrimitiveKind::Rectangle;
    if (s == "polygon") return GeometricPrimitiveKind::Polygon;
    if (s == "circle") return GeometricPrimitiveKind::Circle;
    if (s == "ellipse") return GeometricPrimitiveKind::Ellipse;
    if (s == "bezier_curve") return GeometricPrimitiveKind::BezierCurve;
    if (s == "spline_curve") return GeometricPrimitiveKind::SplineCurve;
    if (s == "arc") return GeometricPrimitiveKind::Arc;
    if (s == "hatch") return GeometricPrimitiveKind::Hatch;
    if (s == "fill") return GeometricPrimitiveKind::Fill;
    if (s == "text") return GeometricPrimitiveKind::Text;
    if (s == "symbol") return GeometricPrimitiveKind::Symbol;
    if (s == "dimension") return GeometricPrimitiveKind::Dimension;
    throw json::other_error::create(501, "Unknown geometric_primitive.kind: " + s, nullptr);
}

// ---------- Helper sub-object serialization ----------

json toJson(const Point2D& p) {
    return json{{"x", p.x}, {"y", p.y}};
}
Point2D parsePoint2D(const json& j) {
    return Point2D{getOr<double>(j, "x", 0.0), getOr<double>(j, "y", 0.0)};
}

std::vector<Point2D> parsePoint2DArray(const json& j, const char* key) {
    std::vector<Point2D> out;
    auto it = j.find(key);
    if (it != j.end() && it->is_array()) {
        out.reserve(it->size());
        for (const auto& elem : *it) {
            out.push_back(parsePoint2D(elem));
        }
    }
    return out;
}

json toJson(const std::vector<Point2D>& pts) {
    json arr = json::array();
    for (const auto& p : pts) {
        arr.push_back(toJson(p));
    }
    return arr;
}

json toJson(const ColorRgba& c) {
    return json{{"a", c.a}, {"b", c.b}, {"g", c.g}, {"r", c.r}};
}
ColorRgba parseColorRgba(const json& j) {
    ColorRgba c;
    c.r = getOr<std::uint8_t>(j, "r", 0);
    c.g = getOr<std::uint8_t>(j, "g", 0);
    c.b = getOr<std::uint8_t>(j, "b", 0);
    c.a = getOr<std::uint8_t>(j, "a", 255);
    return c;
}

json toJson(const RunTimeDuration& rt) {
    return json{{"hours", rt.hours}, {"minutes", rt.minutes}};
}
RunTimeDuration parseRunTimeDuration(const json& j) {
    return RunTimeDuration{getOr<int>(j, "hours", 0), getOr<int>(j, "minutes", 0)};
}

json toJson(const ConnectionPort& cp) {
    json j = {
        {"connection_type", cp.connectionType},
        {"gender", toString(cp.gender)},
        {"matching_code", cp.matchingCode},
        {"nominal_diameter_mm", cp.nominalDiameterMm}
    };
    mergeUnknownInto(j, cp.unknown);
    return j;
}
ConnectionPort parseConnectionPort(const json& j) {
    ConnectionPort cp;
    cp.connectionType = getOr<std::string>(j, "connection_type", "");
    cp.gender = parseConnectionGender(getOr<std::string>(j, "gender", "none"));
    cp.matchingCode = getOr<std::string>(j, "matching_code", "");
    cp.nominalDiameterMm = getOr<double>(j, "nominal_diameter_mm", 0.0);
    captureUnknownFrom(
        j, {"connection_type", "gender", "matching_code", "nominal_diameter_mm"},
        cp.unknown);
    return cp;
}

json toJson(const VisualStyle& vs) {
    json j = {
        {"plotting_color", toJson(vs.plottingColor)},
        {"plotting_line_type", vs.plottingLineType},
        {"plotting_symbol", vs.plottingSymbol},
        {"symbol_size", vs.symbolSize},
        {"use_symbol_colors", vs.useSymbolColors}
    };
    mergeUnknownInto(j, vs.unknown);
    return j;
}
VisualStyle parseVisualStyle(const json& j) {
    VisualStyle vs;
    if (auto it = j.find("plotting_color"); it != j.end() && it->is_object()) {
        vs.plottingColor = parseColorRgba(*it);
    }
    vs.plottingLineType = getOr<int>(j, "plotting_line_type", 1);
    vs.plottingSymbol = getOr<std::string>(j, "plotting_symbol", "");
    vs.symbolSize = getOr<int>(j, "symbol_size", 5);
    vs.useSymbolColors = getOr<bool>(j, "use_symbol_colors", false);
    captureUnknownFrom(
        j, {"plotting_color", "plotting_line_type", "plotting_symbol",
            "symbol_size", "use_symbol_colors"},
        vs.unknown);
    return vs;
}

json toJson(const SelectedFittingRecord& rec) {
    json j = {
        {"item_id", rec.itemId},
        {"note", rec.note},
        {"quantity", rec.quantity}
    };
    mergeUnknownInto(j, rec.unknown);
    return j;
}
SelectedFittingRecord parseSelectedFittingRecord(const json& j) {
    SelectedFittingRecord rec;
    rec.itemId = getOr<std::string>(j, "item_id", "");
    rec.note = getOr<std::string>(j, "note", "");
    rec.quantity = getOr<int>(j, "quantity", 1);
    captureUnknownFrom(j, {"item_id", "note", "quantity"}, rec.unknown);
    return rec;
}

json toJson(const std::vector<SelectedFittingRecord>& recs) {
    json arr = json::array();
    for (const auto& r : recs) {
        arr.push_back(toJson(r));
    }
    return arr;
}
std::vector<SelectedFittingRecord> parseSelectedFittings(const json& j) {
    std::vector<SelectedFittingRecord> out;
    auto it = j.find("selected_fittings");
    if (it != j.end() && it->is_array()) {
        out.reserve(it->size());
        for (const auto& elem : *it) {
            out.push_back(parseSelectedFittingRecord(elem));
        }
    }
    return out;
}

json toJson(const PipeHydraulicResult& r) {
    json j = {
        {"elevation_change_m", r.elevationChangeM},
        {"end_pressure_m", r.endPressureM},
        {"flow_ls", r.flowLs},
        {"headloss_m", r.headlossM},
        {"length_2d_m", r.length2dM},
        {"length_3d_m", r.length3dM},
        {"start_pressure_m", r.startPressureM},
        {"velocity_ms", r.velocityMs}
    };
    mergeUnknownInto(j, r.unknown);
    return j;
}
PipeHydraulicResult parsePipeHydraulicResult(const json& j) {
    PipeHydraulicResult r;
    r.elevationChangeM = getOr<double>(j, "elevation_change_m", 0.0);
    r.endPressureM = getOr<double>(j, "end_pressure_m", 0.0);
    r.flowLs = getOr<double>(j, "flow_ls", 0.0);
    r.headlossM = getOr<double>(j, "headloss_m", 0.0);
    r.length2dM = getOr<double>(j, "length_2d_m", 0.0);
    r.length3dM = getOr<double>(j, "length_3d_m", 0.0);
    r.startPressureM = getOr<double>(j, "start_pressure_m", 0.0);
    r.velocityMs = getOr<double>(j, "velocity_ms", 0.0);
    captureUnknownFrom(
        j, {"elevation_change_m", "end_pressure_m", "flow_ls", "headloss_m",
            "length_2d_m", "length_3d_m", "start_pressure_m", "velocity_ms"},
        r.unknown);
    return r;
}

json toJson(const WettedRadiusArc& arc) {
    json j = {
        {"included_angle_deg", arc.includedAngleDeg},
        {"radius_m", arc.radiusM},
        {"start_angle_deg", arc.startAngleDeg}
    };
    mergeUnknownInto(j, arc.unknown);
    return j;
}
WettedRadiusArc parseWettedRadiusArc(const json& j) {
    WettedRadiusArc arc;
    arc.includedAngleDeg = getOr<double>(j, "included_angle_deg", 360.0);
    arc.radiusM = getOr<double>(j, "radius_m", 0.0);
    arc.startAngleDeg = getOr<double>(j, "start_angle_deg", 0.0);
    captureUnknownFrom(j, {"included_angle_deg", "radius_m", "start_angle_deg"},
                       arc.unknown);
    return arc;
}

json toJson(const Diagnostic& d) {
    return json{
        {"code", static_cast<int>(d.code)},
        {"entity_id", optEntityIdToJson(d.entityId)},
        {"location", d.location.has_value() ? toJson(*d.location) : json(nullptr)},
        {"message", d.message},
        {"rule_id", d.ruleId},
        {"severity", toString(d.severity)}
    };
}
Diagnostic parseDiagnostic(const json& j) {
    Diagnostic d;
    d.code = static_cast<ErrorCode>(getOr<int>(j, "code", 0));
    d.entityId = getOptionalEntityId(j, "entity_id");
    if (auto it = j.find("location"); it != j.end() && it->is_object()) {
        d.location = parsePoint2D(*it);
    }
    d.message = getOr<std::string>(j, "message", "");
    d.ruleId = getOr<std::string>(j, "rule_id", "");
    d.severity = parseDiagnosticSeverity(getOr<std::string>(j, "severity", "info"));
    return d;
}

// ---------- Layers, Groups, Views ----------

json toJson(const Layer& l) {
    json j = {
        {"color", toJson(l.color)},
        {"is_built_in", l.isBuiltIn},
        {"line_type", l.lineType},
        {"line_width", l.lineWidth},
        {"name", l.name},
        {"print", l.print},
        {"show", l.show}
    };
    mergeUnknownInto(j, l.unknown);
    return j;
}
Layer parseLayer(const json& j) {
    Layer l;
    if (auto it = j.find("color"); it != j.end() && it->is_object()) {
        l.color = parseColorRgba(*it);
    }
    l.isBuiltIn = getOr<bool>(j, "is_built_in", false);
    l.lineType = getOr<int>(j, "line_type", 1);
    l.lineWidth = getOr<double>(j, "line_width", 1.0);
    l.name = getOr<std::string>(j, "name", "");
    l.print = getOr<bool>(j, "print", true);
    l.show = getOr<bool>(j, "show", true);
    captureUnknownFrom(
        j, {"color", "is_built_in", "line_type", "line_width", "name", "print", "show"},
        l.unknown);
    return l;
}

json toJson(const LayerGroup& g) {
    json j = {
        {"is_global_default", g.isGlobalDefault},
        {"name", g.name},
        {"visible_layers", g.visibleLayers}
    };
    mergeUnknownInto(j, g.unknown);
    return j;
}
LayerGroup parseLayerGroup(const json& j) {
    LayerGroup g;
    g.isGlobalDefault = getOr<bool>(j, "is_global_default", false);
    g.name = getOr<std::string>(j, "name", "");
    g.visibleLayers = getOr<std::vector<std::string>>(j, "visible_layers", {});
    captureUnknownFrom(j, {"is_global_default", "name", "visible_layers"}, g.unknown);
    return g;
}

json toJson(const SavedView& v) {
    json j = {
        {"max_corner", toJson(v.maxCorner)},
        {"min_corner", toJson(v.minCorner)},
        {"name", v.name},
        {"synced_layer_group", optStringToJson(v.syncedLayerGroup)}
    };
    mergeUnknownInto(j, v.unknown);
    return j;
}
SavedView parseSavedView(const json& j) {
    SavedView v;
    if (auto it = j.find("max_corner"); it != j.end() && it->is_object()) {
        v.maxCorner = parsePoint2D(*it);
    }
    if (auto it = j.find("min_corner"); it != j.end() && it->is_object()) {
        v.minCorner = parsePoint2D(*it);
    }
    v.name = getOr<std::string>(j, "name", "");
    v.syncedLayerGroup = getOptionalString(j, "synced_layer_group");
    captureUnknownFrom(j, {"max_corner", "min_corner", "name", "synced_layer_group"},
                       v.unknown);
    return v;
}

json toJson(const CurrentLayerOverrides& o) {
    json j = {
        {"drawing", optStringToJson(o.drawing)},
        {"electrical", optStringToJson(o.electrical)},
        {"elevation", optStringToJson(o.elevation)},
        {"hydraulic", optStringToJson(o.hydraulic)}
    };
    mergeUnknownInto(j, o.unknown);
    return j;
}
CurrentLayerOverrides parseCurrentLayerOverrides(const json& j) {
    CurrentLayerOverrides o;
    o.drawing = getOptionalString(j, "drawing");
    o.electrical = getOptionalString(j, "electrical");
    o.elevation = getOptionalString(j, "elevation");
    o.hydraulic = getOptionalString(j, "hydraulic");
    captureUnknownFrom(j, {"drawing", "electrical", "elevation", "hydraulic"}, o.unknown);
    return o;
}

// ---------- Units, Settings, Metadata ----------

json toJson(const UnitSettings& u) {
    json j = {
        {"area", toString(u.area)},
        {"diameter", toString(u.diameter)},
        {"distance", toString(u.distance)},
        {"flow", toString(u.flow)},
        {"imported_cad_base", toString(u.importedCadBase)},
        {"paper", toString(u.paper)},
        {"precipitation", toString(u.precipitation)},
        {"preset", toString(u.preset)},
        {"pressure", toString(u.pressure)},
        {"status_bar_precision", u.statusBarPrecision},
        {"velocity", toString(u.velocity)},
        {"volume", toString(u.volume)}
    };
    mergeUnknownInto(j, u.unknown);
    return j;
}
UnitSettings parseUnitSettings(const json& j) {
    UnitSettings u;
    u.preset = parseUnitPreset(getOr<std::string>(j, "preset", "metric"));
    u.area = parseAreaUnit(getOr<std::string>(j, "area", "m2"));
    u.diameter = parseLengthUnit(getOr<std::string>(j, "diameter", "mm"));
    u.distance = parseLengthUnit(getOr<std::string>(j, "distance", "m"));
    u.flow = parseFlowUnit(getOr<std::string>(j, "flow", "L/min"));
    u.importedCadBase = parseLengthUnit(getOr<std::string>(j, "imported_cad_base", "m"));
    u.paper = parsePaperUnit(getOr<std::string>(j, "paper", "mm"));
    u.precipitation =
        parsePrecipitationUnit(getOr<std::string>(j, "precipitation", "mm/h"));
    u.pressure = parsePressureUnit(getOr<std::string>(j, "pressure", "m"));
    u.statusBarPrecision = getOr<int>(j, "status_bar_precision", 2);
    u.velocity = parseVelocityUnit(getOr<std::string>(j, "velocity", "m/s"));
    u.volume = parseVolumeUnit(getOr<std::string>(j, "volume", "m3"));
    captureUnknownFrom(
        j, {"area", "diameter", "distance", "flow", "imported_cad_base", "paper",
            "precipitation", "preset", "pressure", "status_bar_precision", "velocity",
            "volume"},
        u.unknown);
    return u;
}

json toJson(const DesignParameters& dp) {
    json j = {
        {"autohead_max_spacing_pct", dp.autoheadMaxSpacingPct},
        {"autohead_min_spacing_pct", dp.autoheadMinSpacingPct},
        {"contour_simplification_tolerance_m", dp.contourSimplificationToleranceM},
        {"default_pricing_type", toString(dp.defaultPricingType)},
        {"dem_grid_size_m", dp.demGridSizeM},
        {"mainline_analysis_factor", dp.mainlineAnalysisFactor},
        {"max_contours_for_interpolation", dp.maxContoursForInterpolation},
        {"max_mainline_pipe_velocity_ms", dp.maxMainlinePipeVelocityMs},
        {"max_velocity_iterations", dp.maxVelocityIterations},
        {"max_zone_pipe_velocity_ms", dp.maxZonePipeVelocityMs},
        {"retail_discount_pct", dp.retailDiscountPct},
        {"wholesale_margin_pct", dp.wholesaleMarginPct}
    };
    mergeUnknownInto(j, dp.unknown);
    return j;
}
DesignParameters parseDesignParameters(const json& j) {
    DesignParameters dp;
    dp.autoheadMaxSpacingPct = getOr<double>(j, "autohead_max_spacing_pct", 60.0);
    dp.autoheadMinSpacingPct = getOr<double>(j, "autohead_min_spacing_pct", 40.0);
    dp.contourSimplificationToleranceM =
        getOr<double>(j, "contour_simplification_tolerance_m", 0.5);
    dp.defaultPricingType =
        parsePricingType(getOr<std::string>(j, "default_pricing_type", "wholesale"));
    dp.demGridSizeM = getOr<double>(j, "dem_grid_size_m", 0.0);
    dp.mainlineAnalysisFactor = getOr<double>(j, "mainline_analysis_factor", 0.001);
    dp.maxContoursForInterpolation = getOr<int>(j, "max_contours_for_interpolation", 20);
    dp.maxMainlinePipeVelocityMs = getOr<double>(j, "max_mainline_pipe_velocity_ms", 1.5);
    dp.maxVelocityIterations = getOr<int>(j, "max_velocity_iterations", 1000);
    dp.maxZonePipeVelocityMs = getOr<double>(j, "max_zone_pipe_velocity_ms", 2.0);
    dp.retailDiscountPct = getOr<double>(j, "retail_discount_pct", 0.0);
    dp.wholesaleMarginPct = getOr<double>(j, "wholesale_margin_pct", 0.0);
    captureUnknownFrom(
        j, {"autohead_max_spacing_pct", "autohead_min_spacing_pct",
            "contour_simplification_tolerance_m", "default_pricing_type",
            "dem_grid_size_m", "mainline_analysis_factor",
            "max_contours_for_interpolation", "max_mainline_pipe_velocity_ms",
            "max_velocity_iterations", "max_zone_pipe_velocity_ms",
            "retail_discount_pct", "wholesale_margin_pct"},
        dp.unknown);
    return dp;
}

json toJson(const WorkspaceSettings& ws) {
    json j = {
        {"base_database_symbol_size_m", ws.baseDatabaseSymbolSizeM},
        {"create_wetted_radii", ws.createWettedRadii},
        {"default_pipe_line_width", ws.defaultPipeLineWidth},
        {"display_grid_points", ws.displayGridPoints},
        {"grid_origin", toJson(ws.gridOrigin)},
        {"grid_spacing_x", ws.gridSpacingX},
        {"grid_spacing_y", ws.gridSpacingY},
        {"max_snap_tolerance_m", ws.maxSnapToleranceM},
        {"min_snap_tolerance_m", ws.minSnapToleranceM},
        {"ortho_angle_deg", ws.orthoAngleDeg},
        {"snap_tolerance_paper_mm", ws.snapTolerancePaperMm},
        {"user_origin", toJson(ws.userOrigin)},
        {"user_origin_enabled", ws.userOriginEnabled}
    };
    mergeUnknownInto(j, ws.unknown);
    return j;
}
WorkspaceSettings parseWorkspaceSettings(const json& j) {
    WorkspaceSettings ws;
    ws.baseDatabaseSymbolSizeM = getOr<double>(j, "base_database_symbol_size_m", 0.5);
    ws.createWettedRadii = getOr<bool>(j, "create_wetted_radii", true);
    ws.defaultPipeLineWidth = getOr<double>(j, "default_pipe_line_width", 1.0);
    ws.displayGridPoints = getOr<bool>(j, "display_grid_points", false);
    if (auto it = j.find("grid_origin"); it != j.end() && it->is_object()) {
        ws.gridOrigin = parsePoint2D(*it);
    }
    ws.gridSpacingX = getOr<double>(j, "grid_spacing_x", 1.0);
    ws.gridSpacingY = getOr<double>(j, "grid_spacing_y", 1.0);
    ws.maxSnapToleranceM = getOr<double>(j, "max_snap_tolerance_m", 2.0);
    ws.minSnapToleranceM = getOr<double>(j, "min_snap_tolerance_m", 0.05);
    ws.orthoAngleDeg = getOr<double>(j, "ortho_angle_deg", 0.0);
    ws.snapTolerancePaperMm = getOr<double>(j, "snap_tolerance_paper_mm", 2.0);
    if (auto it = j.find("user_origin"); it != j.end() && it->is_object()) {
        ws.userOrigin = parsePoint2D(*it);
    }
    ws.userOriginEnabled = getOr<bool>(j, "user_origin_enabled", false);
    captureUnknownFrom(
        j, {"base_database_symbol_size_m", "create_wetted_radii",
            "default_pipe_line_width", "display_grid_points", "grid_origin",
            "grid_spacing_x", "grid_spacing_y", "max_snap_tolerance_m",
            "min_snap_tolerance_m", "ortho_angle_deg", "snap_tolerance_paper_mm",
            "user_origin", "user_origin_enabled"},
        ws.unknown);
    return ws;
}

json toJson(const AutoBackupSettings& ab) {
    json j = {
        {"backup_directory", ab.backupDirectory},
        {"enabled", ab.enabled},
        {"interval_minutes", ab.intervalMinutes},
        {"retention_days", ab.retentionDays}
    };
    mergeUnknownInto(j, ab.unknown);
    return j;
}
AutoBackupSettings parseAutoBackupSettings(const json& j) {
    AutoBackupSettings ab;
    ab.backupDirectory = getOr<std::string>(j, "backup_directory", "");
    ab.enabled = getOr<bool>(j, "enabled", true);
    ab.intervalMinutes = getOr<int>(j, "interval_minutes", 10);
    ab.retentionDays = getOr<int>(j, "retention_days", 7);
    captureUnknownFrom(
        j, {"backup_directory", "enabled", "interval_minutes", "retention_days"},
        ab.unknown);
    return ab;
}

json toJson(const ClientDetails& c) {
    json j = {
        {"address", c.address},
        {"contact", c.contact},
        {"fax", c.fax},
        {"name", c.name},
        {"phone", c.phone}
    };
    mergeUnknownInto(j, c.unknown);
    return j;
}
ClientDetails parseClientDetails(const json& j) {
    ClientDetails c;
    c.address = getOr<std::string>(j, "address", "");
    c.contact = getOr<std::string>(j, "contact", "");
    c.fax = getOr<std::string>(j, "fax", "");
    c.name = getOr<std::string>(j, "name", "");
    c.phone = getOr<std::string>(j, "phone", "");
    captureUnknownFrom(j, {"address", "contact", "fax", "name", "phone"}, c.unknown);
    return c;
}

json toJson(const CompanyDetails& c) {
    json j = {
        {"address", c.address},
        {"branch", c.branch},
        {"fax", c.fax},
        {"name", c.name},
        {"phone", c.phone}
    };
    mergeUnknownInto(j, c.unknown);
    return j;
}
CompanyDetails parseCompanyDetails(const json& j) {
    CompanyDetails c;
    c.address = getOr<std::string>(j, "address", "");
    c.branch = getOr<std::string>(j, "branch", "");
    c.fax = getOr<std::string>(j, "fax", "");
    c.name = getOr<std::string>(j, "name", "");
    c.phone = getOr<std::string>(j, "phone", "");
    captureUnknownFrom(j, {"address", "branch", "fax", "name", "phone"}, c.unknown);
    return c;
}

json toJson(const DesignDetails& d) {
    json j = {
        {"approval_date_iso", d.approvalDateIso},
        {"description", d.description},
        {"design_date_iso", d.designDateIso},
        {"designer", d.designer},
        {"end_date_iso", d.endDateIso},
        {"job_address", d.jobAddress},
        {"labor_hours", d.laborHours},
        {"mileage", d.mileage},
        {"notes", d.notes},
        {"quote_number", d.quoteNumber},
        {"representative_company", d.representativeCompany},
        {"representative_name", d.representativeName},
        {"signature_name", d.signatureName},
        {"signature_title", d.signatureTitle},
        {"start_date_iso", d.startDateIso},
        {"title", d.title}
    };
    mergeUnknownInto(j, d.unknown);
    return j;
}
DesignDetails parseDesignDetails(const json& j) {
    DesignDetails d;
    d.approvalDateIso = getOr<std::string>(j, "approval_date_iso", "");
    d.description = getOr<std::string>(j, "description", "");
    d.designDateIso = getOr<std::string>(j, "design_date_iso", "");
    d.designer = getOr<std::string>(j, "designer", "");
    d.endDateIso = getOr<std::string>(j, "end_date_iso", "");
    d.jobAddress = getOr<std::string>(j, "job_address", "");
    d.laborHours = getOr<double>(j, "labor_hours", 0.0);
    d.mileage = getOr<double>(j, "mileage", 0.0);
    d.notes = getOr<std::string>(j, "notes", "");
    d.quoteNumber = getOr<std::string>(j, "quote_number", "");
    d.representativeCompany = getOr<std::string>(j, "representative_company", "");
    d.representativeName = getOr<std::string>(j, "representative_name", "");
    d.signatureName = getOr<std::string>(j, "signature_name", "");
    d.signatureTitle = getOr<std::string>(j, "signature_title", "");
    d.startDateIso = getOr<std::string>(j, "start_date_iso", "");
    d.title = getOr<std::string>(j, "title", "");
    captureUnknownFrom(
        j, {"approval_date_iso", "description", "design_date_iso", "designer",
            "end_date_iso", "job_address", "labor_hours", "mileage", "notes",
            "quote_number", "representative_company", "representative_name",
            "signature_name", "signature_title", "start_date_iso", "title"},
        d.unknown);
    return d;
}

json toJson(const ProjectMetadata& m) {
    json j = {
        {"client", toJson(m.client)},
        {"company", toJson(m.company)},
        {"design_details", toJson(m.designDetails)},
        {"design_size", toString(m.designSize)},
        {"project_name", m.projectName}
    };
    mergeUnknownInto(j, m.unknown);
    return j;
}
ProjectMetadata parseProjectMetadata(const json& j) {
    ProjectMetadata m;
    if (auto it = j.find("client"); it != j.end() && it->is_object()) {
        m.client = parseClientDetails(*it);
    }
    if (auto it = j.find("company"); it != j.end() && it->is_object()) {
        m.company = parseCompanyDetails(*it);
    }
    if (auto it = j.find("design_details"); it != j.end() && it->is_object()) {
        m.designDetails = parseDesignDetails(*it);
    }
    m.designSize = parseDesignSize(getOr<std::string>(j, "design_size", "medium"));
    m.projectName = getOr<std::string>(j, "project_name", "Untitled");
    captureUnknownFrom(
        j, {"client", "company", "design_details", "design_size", "project_name"},
        m.unknown);
    return m;
}

// ---------- Catalog serialization ----------

json toJson(const AssemblyMember& am) {
    json j = {
        {"group", toString(am.group)},
        {"item_id", am.itemId},
        {"pipe_length_unit", am.pipeLengthUnit.has_value()
                                 ? json(toString(*am.pipeLengthUnit))
                                 : json(nullptr)},
        {"quantity", am.quantity}
    };
    mergeUnknownInto(j, am.unknown);
    return j;
}
AssemblyMember parseAssemblyMember(const json& j) {
    AssemblyMember am;
    am.group = parseCatalogGroup(getOr<std::string>(j, "group", "miscellaneous"));
    am.itemId = getOr<std::string>(j, "item_id", "");
    if (auto s = getOptionalString(j, "pipe_length_unit"); s.has_value()) {
        am.pipeLengthUnit = parseLengthUnit(*s);
    }
    am.quantity = getOr<double>(j, "quantity", 1.0);
    captureUnknownFrom(j, {"group", "item_id", "pipe_length_unit", "quantity"},
                       am.unknown);
    return am;
}

json toJson(const CatalogItemBase& b) {
    json members = json::array();
    for (const auto& m : b.assemblyMembers) {
        members.push_back(toJson(m));
    }
    json j = {
        {"assembly_members", members},
        {"description", b.description},
        {"id", b.id},
        {"is_assembly", b.isAssembly},
        {"label", b.label},
        {"retail_price", b.retailPrice},
        {"sort_order", b.sortOrder},
        {"supplier_code", b.supplierCode},
        {"usage_code", b.usageCode},
        {"visual", toJson(b.visual)},
        {"warehouse_code", b.warehouseCode},
        {"wholesale_cost", b.wholesaleCost}
    };
    mergeUnknownInto(j, b.unknown);
    return j;
}
CatalogItemBase parseCatalogItemBase(const json& j) {
    CatalogItemBase b;
    if (auto it = j.find("assembly_members"); it != j.end() && it->is_array()) {
        b.assemblyMembers.reserve(it->size());
        for (const auto& m : *it) {
            b.assemblyMembers.push_back(parseAssemblyMember(m));
        }
    }
    b.description = getOr<std::string>(j, "description", "");
    b.id = getOr<std::string>(j, "id", "");
    b.isAssembly = getOr<bool>(j, "is_assembly", false);
    b.label = getOr<std::string>(j, "label", "");
    b.retailPrice = getOr<double>(j, "retail_price", 0.0);
    b.sortOrder = getOr<int>(j, "sort_order", 10000);
    b.supplierCode = getOr<std::string>(j, "supplier_code", "");
    b.usageCode = getOr<std::string>(j, "usage_code", "");
    if (auto it = j.find("visual"); it != j.end() && it->is_object()) {
        b.visual = parseVisualStyle(*it);
    }
    b.warehouseCode = getOr<std::string>(j, "warehouse_code", "");
    b.wholesaleCost = getOr<double>(j, "wholesale_cost", 0.0);
    captureUnknownFrom(
        j, {"assembly_members", "description", "id", "is_assembly", "label",
            "retail_price", "sort_order", "supplier_code", "usage_code", "visual",
            "warehouse_code", "wholesale_cost"},
        b.unknown);
    return b;
}

CatalogItemBase readBaseField(const json& j) {
    auto it = j.find("base");
    if (it != j.end() && it->is_object()) {
        return parseCatalogItemBase(*it);
    }
    return {};
}

json toJson(const TapeCatalogItem& item) {
    json j = {
        {"actual_diameter_mm", item.actualDiameterMm},
        {"allowable_pressure_m", item.allowablePressureM},
        {"base", toJson(item.base)},
        {"cov", item.cov},
        {"default_inlet_pressure_m", item.defaultInletPressureM},
        {"emitter_barb_factor_kd", item.emitterBarbFactorKd},
        {"emitter_constant_k", item.emitterConstantK},
        {"emitter_index_n", item.emitterIndexN},
        {"emitter_spacing_m", item.emitterSpacingM},
        {"legacy_constant", item.legacyConstant},
        {"legacy_length_factor", item.legacyLengthFactor},
        {"legacy_pressure_factor", item.legacyPressureFactor},
        {"legacy_slope_factor", item.legacySlopeFactor},
        {"max_pressure_m", item.maxPressureM},
        {"min_pressure_m", item.minPressureM},
        {"nominal_diameter_mm", item.nominalDiameterMm},
        {"nominal_sdr_lph_per_100m", item.nominalSdrLphPer100m},
        {"pipe_type", item.pipeType},
        {"price_basis", toString(item.priceBasis)},
        {"roughness_c", item.roughnessC},
        {"use_iteration_method", item.useIterationMethod},
        {"zone_pressure_tol_above_pct", item.zonePressureTolAbovePct},
        {"zone_pressure_tol_below_pct", item.zonePressureTolBelowPct}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
TapeCatalogItem parseTapeCatalogItem(const json& j) {
    TapeCatalogItem item;
    item.base = readBaseField(j);
    item.actualDiameterMm = getOr<double>(j, "actual_diameter_mm", 0.0);
    item.allowablePressureM = getOr<double>(j, "allowable_pressure_m", 0.0);
    item.cov = getOr<double>(j, "cov", 0.0);
    item.defaultInletPressureM = getOr<double>(j, "default_inlet_pressure_m", 10.0);
    item.emitterBarbFactorKd = getOr<double>(j, "emitter_barb_factor_kd", 0.0);
    item.emitterConstantK = getOr<double>(j, "emitter_constant_k", 0.0);
    item.emitterIndexN = getOr<double>(j, "emitter_index_n", 0.5);
    item.emitterSpacingM = getOr<double>(j, "emitter_spacing_m", 0.4);
    item.legacyConstant = getOr<double>(j, "legacy_constant", 0.0);
    item.legacyLengthFactor = getOr<double>(j, "legacy_length_factor", 0.0);
    item.legacyPressureFactor = getOr<double>(j, "legacy_pressure_factor", 0.0);
    item.legacySlopeFactor = getOr<double>(j, "legacy_slope_factor", 0.0);
    item.maxPressureM = getOr<double>(j, "max_pressure_m", 0.0);
    item.minPressureM = getOr<double>(j, "min_pressure_m", 0.0);
    item.nominalDiameterMm = getOr<double>(j, "nominal_diameter_mm", 0.0);
    item.nominalSdrLphPer100m = getOr<double>(j, "nominal_sdr_lph_per_100m", 0.0);
    item.pipeType = getOr<std::string>(j, "pipe_type", "");
    item.priceBasis = parsePriceBasis(j);
    item.roughnessC = getOr<double>(j, "roughness_c", 140.0);
    item.useIterationMethod = getOr<bool>(j, "use_iteration_method", true);
    item.zonePressureTolAbovePct = getOr<double>(j, "zone_pressure_tol_above_pct", 10.0);
    item.zonePressureTolBelowPct = getOr<double>(j, "zone_pressure_tol_below_pct", 10.0);
    captureUnknownFrom(
        j, {"actual_diameter_mm", "allowable_pressure_m", "base", "cov",
            "default_inlet_pressure_m", "emitter_barb_factor_kd",
            "emitter_constant_k", "emitter_index_n", "emitter_spacing_m",
            "legacy_constant", "legacy_length_factor", "legacy_pressure_factor",
            "legacy_slope_factor", "max_pressure_m", "min_pressure_m",
            "nominal_diameter_mm", "nominal_sdr_lph_per_100m", "pipe_type",
            "price_basis", "roughness_c", "use_iteration_method",
            "zone_pressure_tol_above_pct", "zone_pressure_tol_below_pct"},
        item.unknown);
    return item;
}

json toJson(const TapeHydraulicResult& r) {
    return json{
        {"converged", r.converged},
        {"emitter_count", r.emitterCount},
        {"inlet_out_of_tolerance", r.inletOutOfTolerance},
        {"inlet_pressure_actual_m", r.inletPressureActualM},
        {"iterations_used", r.iterationsUsed},
        {"max_emitter_flow_lh", r.maxEmitterFlowLh},
        {"max_emitter_pressure_m", r.maxEmitterPressureM},
        {"min_emitter_flow_lh", r.minEmitterFlowLh},
        {"min_emitter_pressure_m", r.minEmitterPressureM},
        {"pressure_variation_pct", r.pressureVariationPct},
        {"total_flow_ls", r.totalFlowLs},
        {"total_length_2d_m", r.totalLength2dM},
        {"total_length_3d_m", r.totalLength3dM}
    };
}
TapeHydraulicResult parseTapeHydraulicResult(const json& j) {
    TapeHydraulicResult r;
    r.converged = getOr<bool>(j, "converged", true);
    r.emitterCount = getOr<int>(j, "emitter_count", 0);
    r.inletOutOfTolerance = getOr<bool>(j, "inlet_out_of_tolerance", false);
    r.inletPressureActualM = getOr<double>(j, "inlet_pressure_actual_m", 0.0);
    r.iterationsUsed = getOr<int>(j, "iterations_used", 0);
    r.maxEmitterFlowLh = getOr<double>(j, "max_emitter_flow_lh", 0.0);
    r.maxEmitterPressureM = getOr<double>(j, "max_emitter_pressure_m", 0.0);
    r.minEmitterFlowLh = getOr<double>(j, "min_emitter_flow_lh", 0.0);
    r.minEmitterPressureM = getOr<double>(j, "min_emitter_pressure_m", 0.0);
    r.pressureVariationPct = getOr<double>(j, "pressure_variation_pct", 0.0);
    r.totalFlowLs = getOr<double>(j, "total_flow_ls", 0.0);
    r.totalLength2dM = getOr<double>(j, "total_length_2d_m", 0.0);
    r.totalLength3dM = getOr<double>(j, "total_length_3d_m", 0.0);
    return r;
}

json toJson(const PipeCatalogItem& item) {
    json j = {
        {"actual_diameter_mm", item.actualDiameterMm},
        {"allowable_pressure_m", item.allowablePressureM},
        {"base", toJson(item.base)},
        {"nominal_diameter_mm", item.nominalDiameterMm},
        {"pipe_type", item.pipeType},
        {"price_basis", toString(item.priceBasis)},
        {"roughness_c", item.roughnessC}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
PipeCatalogItem parsePipeCatalogItem(const json& j) {
    PipeCatalogItem item;
    item.base = readBaseField(j);
    item.actualDiameterMm = getOr<double>(j, "actual_diameter_mm", 0.0);
    item.allowablePressureM = getOr<double>(j, "allowable_pressure_m", 0.0);
    item.nominalDiameterMm = getOr<double>(j, "nominal_diameter_mm", 0.0);
    item.pipeType = getOr<std::string>(j, "pipe_type", "");
    item.priceBasis = parsePriceBasis(j);
    item.roughnessC = getOr<double>(j, "roughness_c", 0.0);
    captureUnknownFrom(
        j, {"actual_diameter_mm", "allowable_pressure_m", "base",
            "nominal_diameter_mm", "pipe_type", "price_basis", "roughness_c"},
        item.unknown);
    return item;
}

json toJson(const ValveCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"headloss_constant", item.headlossConstant},
        {"headloss_index", item.headlossIndex},
        {"headloss_intercept", item.headlossIntercept},
        {"inlet", toJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", toJson(item.outlet)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
ValveCatalogItem parseValveCatalogItem(const json& j) {
    ValveCatalogItem item;
    item.base = readBaseField(j);
    item.headlossConstant = getOr<double>(j, "headloss_constant", 0.0);
    item.headlossIndex = getOr<double>(j, "headloss_index", 0.0);
    item.headlossIntercept = getOr<double>(j, "headloss_intercept", 0.0);
    if (auto it = j.find("inlet"); it != j.end() && it->is_object()) {
        item.inlet = parseConnectionPort(*it);
    }
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    if (auto it = j.find("outlet"); it != j.end() && it->is_object()) {
        item.outlet = parseConnectionPort(*it);
    }
    captureUnknownFrom(
        j, {"base", "headloss_constant", "headloss_index", "headloss_intercept",
            "inlet", "max_flow_m3h", "min_flow_m3h", "outlet"},
        item.unknown);
    return item;
}

json toJson(const OtherHydraulicCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"fitting_type", item.fittingType},
        {"headloss_constant", item.headlossConstant},
        {"headloss_index", item.headlossIndex},
        {"headloss_intercept", item.headlossIntercept},
        {"inlet", toJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", toJson(item.outlet)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
OtherHydraulicCatalogItem parseOtherHydraulicCatalogItem(const json& j) {
    OtherHydraulicCatalogItem item;
    item.base = readBaseField(j);
    item.fittingType = getOr<std::string>(j, "fitting_type", "");
    item.headlossConstant = getOr<double>(j, "headloss_constant", 0.0);
    item.headlossIndex = getOr<double>(j, "headloss_index", 0.0);
    item.headlossIntercept = getOr<double>(j, "headloss_intercept", 0.0);
    if (auto it = j.find("inlet"); it != j.end() && it->is_object()) {
        item.inlet = parseConnectionPort(*it);
    }
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    if (auto it = j.find("outlet"); it != j.end() && it->is_object()) {
        item.outlet = parseConnectionPort(*it);
    }
    captureUnknownFrom(
        j, {"base", "fitting_type", "headloss_constant", "headloss_index",
            "headloss_intercept", "inlet", "max_flow_m3h", "min_flow_m3h", "outlet"},
        item.unknown);
    return item;
}

json toJson(const PumpCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"curve_a", item.curveA},
        {"curve_b", item.curveB},
        {"curve_c", item.curveC},
        {"inlet", toJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", toJson(item.outlet)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
PumpCatalogItem parsePumpCatalogItem(const json& j) {
    PumpCatalogItem item;
    item.base = readBaseField(j);
    item.curveA = getOr<double>(j, "curve_a", 0.0);
    item.curveB = getOr<double>(j, "curve_b", 0.0);
    item.curveC = getOr<double>(j, "curve_c", 0.0);
    if (auto it = j.find("inlet"); it != j.end() && it->is_object()) {
        item.inlet = parseConnectionPort(*it);
    }
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    if (auto it = j.find("outlet"); it != j.end() && it->is_object()) {
        item.outlet = parseConnectionPort(*it);
    }
    captureUnknownFrom(
        j, {"base", "curve_a", "curve_b", "curve_c", "inlet", "max_flow_m3h",
            "min_flow_m3h", "outlet"},
        item.unknown);
    return item;
}

json toJson(const OutletCatalogItem& item) {
    json j = {
        {"arc_type", toString(item.arcType)},
        {"base", toJson(item.base)},
        {"default_arc_deg", item.defaultArcDeg},
        {"default_flow_lh", item.defaultFlowLh},
        {"default_nozzle_id", item.defaultNozzleId},
        {"default_pressure_m", item.defaultPressureM},
        {"flow_tolerance_above_pct", item.flowToleranceAbovePct},
        {"flow_tolerance_below_pct", item.flowToleranceBelowPct},
        {"inlet", toJson(item.inlet)},
        {"linked_nozzle_ids", item.linkedNozzleIds},
        {"pressure_tolerance_above_pct", item.pressureToleranceAbovePct},
        {"pressure_tolerance_below_pct", item.pressureToleranceBelowPct}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
OutletCatalogItem parseOutletCatalogItem(const json& j) {
    OutletCatalogItem item;
    item.base = readBaseField(j);
    item.arcType = parseOutletArcType(getOr<std::string>(j, "arc_type", "fixed"));
    item.defaultArcDeg = getOr<double>(j, "default_arc_deg", 360.0);
    item.defaultFlowLh = getOr<double>(j, "default_flow_lh", 0.0);
    item.defaultNozzleId = getOr<std::string>(j, "default_nozzle_id", "");
    item.defaultPressureM = getOr<double>(j, "default_pressure_m", 0.0);
    item.flowToleranceAbovePct = getOr<double>(j, "flow_tolerance_above_pct", 0.0);
    item.flowToleranceBelowPct = getOr<double>(j, "flow_tolerance_below_pct", 0.0);
    if (auto it = j.find("inlet"); it != j.end() && it->is_object()) {
        item.inlet = parseConnectionPort(*it);
    }
    item.linkedNozzleIds = getOr<std::vector<std::string>>(j, "linked_nozzle_ids", {});
    item.pressureToleranceAbovePct =
        getOr<double>(j, "pressure_tolerance_above_pct", 0.0);
    item.pressureToleranceBelowPct =
        getOr<double>(j, "pressure_tolerance_below_pct", 0.0);
    captureUnknownFrom(
        j, {"arc_type", "base", "default_arc_deg", "default_flow_lh",
            "default_nozzle_id", "default_pressure_m", "flow_tolerance_above_pct",
            "flow_tolerance_below_pct", "inlet", "linked_nozzle_ids",
            "pressure_tolerance_above_pct", "pressure_tolerance_below_pct"},
        item.unknown);
    return item;
}

json toJson(const NozzleCatalogItem& item) {
    json j = {
        {"arc_deg", item.arcDeg},
        {"base", toJson(item.base)},
        {"cov", item.cov},
        {"flow_constant", item.flowConstant},
        {"flow_index", item.flowIndex},
        {"max_pressure_m", item.maxPressureM},
        {"min_pressure_m", item.minPressureM},
        {"radius_eq_a", item.radiusEqA},
        {"radius_eq_b", item.radiusEqB}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
NozzleCatalogItem parseNozzleCatalogItem(const json& j) {
    NozzleCatalogItem item;
    item.base = readBaseField(j);
    item.arcDeg = getOr<double>(j, "arc_deg", 360.0);
    item.cov = getOr<double>(j, "cov", 0.0);
    item.flowConstant = getOr<double>(j, "flow_constant", 0.0);
    item.flowIndex = getOr<double>(j, "flow_index", 0.0);
    item.maxPressureM = getOr<double>(j, "max_pressure_m", 0.0);
    item.minPressureM = getOr<double>(j, "min_pressure_m", 0.0);
    item.radiusEqA = getOr<double>(j, "radius_eq_a", 0.0);
    item.radiusEqB = getOr<double>(j, "radius_eq_b", 0.0);
    captureUnknownFrom(
        j, {"arc_deg", "base", "cov", "flow_constant", "flow_index", "max_pressure_m",
            "min_pressure_m", "radius_eq_a", "radius_eq_b"},
        item.unknown);
    return item;
}

json toJson(const OutletConnectorCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"equiv_length_diameter_mm", item.equivLengthDiameterMm},
        {"height_above_ground_m", item.heightAboveGroundM},
        {"hl_equiv_length_m", item.hlEquivLengthM},
        {"inlet", toJson(item.inlet)},
        {"outlet", toJson(item.outlet)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
OutletConnectorCatalogItem parseOutletConnectorCatalogItem(const json& j) {
    OutletConnectorCatalogItem item;
    item.base = readBaseField(j);
    item.equivLengthDiameterMm = getOr<double>(j, "equiv_length_diameter_mm", 0.0);
    item.heightAboveGroundM = getOr<double>(j, "height_above_ground_m", 0.0);
    item.hlEquivLengthM = getOr<double>(j, "hl_equiv_length_m", 0.0);
    if (auto it = j.find("inlet"); it != j.end() && it->is_object()) {
        item.inlet = parseConnectionPort(*it);
    }
    if (auto it = j.find("outlet"); it != j.end() && it->is_object()) {
        item.outlet = parseConnectionPort(*it);
    }
    captureUnknownFrom(
        j, {"base", "equiv_length_diameter_mm", "height_above_ground_m",
            "hl_equiv_length_m", "inlet", "outlet"},
        item.unknown);
    return item;
}

json toJson(const LateralTakeOffCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"lateral_diameter_mm", item.lateralDiameterMm},
        {"major_pipe_type", item.majorPipeType},
        {"min_submain_diameter_mm", item.minSubmainDiameterMm},
        {"minor_port", toJson(item.minorPort)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
LateralTakeOffCatalogItem parseLateralTakeOffCatalogItem(const json& j) {
    LateralTakeOffCatalogItem item;
    item.base = readBaseField(j);
    item.lateralDiameterMm = getOr<double>(j, "lateral_diameter_mm", 0.0);
    item.majorPipeType = getOr<std::string>(j, "major_pipe_type", "");
    item.minSubmainDiameterMm = getOr<double>(j, "min_submain_diameter_mm", 0.0);
    if (auto it = j.find("minor_port"); it != j.end() && it->is_object()) {
        item.minorPort = parseConnectionPort(*it);
    }
    captureUnknownFrom(
        j, {"base", "lateral_diameter_mm", "major_pipe_type",
            "min_submain_diameter_mm", "minor_port"},
        item.unknown);
    return item;
}

json toJson(const CouplerCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"major_port", toJson(item.majorPort)},
        {"minor_port", toJson(item.minorPort)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
CouplerCatalogItem parseCouplerCatalogItem(const json& j) {
    CouplerCatalogItem item;
    item.base = readBaseField(j);
    if (auto it = j.find("major_port"); it != j.end() && it->is_object()) {
        item.majorPort = parseConnectionPort(*it);
    }
    if (auto it = j.find("minor_port"); it != j.end() && it->is_object()) {
        item.minorPort = parseConnectionPort(*it);
    }
    captureUnknownFrom(j, {"base", "major_port", "minor_port"}, item.unknown);
    return item;
}

json toJson(const ElbowCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"bend_angle_deg", item.bendAngleDeg},
        {"major_port", toJson(item.majorPort)},
        {"minor_port", toJson(item.minorPort)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
ElbowCatalogItem parseElbowCatalogItem(const json& j) {
    ElbowCatalogItem item;
    item.base = readBaseField(j);
    item.bendAngleDeg = getOr<double>(j, "bend_angle_deg", 90.0);
    if (auto it = j.find("major_port"); it != j.end() && it->is_object()) {
        item.majorPort = parseConnectionPort(*it);
    }
    if (auto it = j.find("minor_port"); it != j.end() && it->is_object()) {
        item.minorPort = parseConnectionPort(*it);
    }
    captureUnknownFrom(j, {"base", "bend_angle_deg", "major_port", "minor_port"},
                       item.unknown);
    return item;
}

json toJson(const TeeCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"major_port", toJson(item.majorPort)},
        {"minor_port", toJson(item.minorPort)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
TeeCatalogItem parseTeeCatalogItem(const json& j) {
    TeeCatalogItem item;
    item.base = readBaseField(j);
    if (auto it = j.find("major_port"); it != j.end() && it->is_object()) {
        item.majorPort = parseConnectionPort(*it);
    }
    if (auto it = j.find("minor_port"); it != j.end() && it->is_object()) {
        item.minorPort = parseConnectionPort(*it);
    }
    captureUnknownFrom(j, {"base", "major_port", "minor_port"}, item.unknown);
    return item;
}

json toJson(const CrossCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"major_port", toJson(item.majorPort)},
        {"minor_port", toJson(item.minorPort)}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
CrossCatalogItem parseCrossCatalogItem(const json& j) {
    CrossCatalogItem item;
    item.base = readBaseField(j);
    if (auto it = j.find("major_port"); it != j.end() && it->is_object()) {
        item.majorPort = parseConnectionPort(*it);
    }
    if (auto it = j.find("minor_port"); it != j.end() && it->is_object()) {
        item.minorPort = parseConnectionPort(*it);
    }
    captureUnknownFrom(j, {"base", "major_port", "minor_port"}, item.unknown);
    return item;
}

json toJson(const WireCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"nominal_size", item.nominalSize},
        {"resistance", item.resistance},
        {"voltage_rating", item.voltageRating},
        {"wire_type", item.wireType}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
WireCatalogItem parseWireCatalogItem(const json& j) {
    WireCatalogItem item;
    item.base = readBaseField(j);
    item.nominalSize = getOr<double>(j, "nominal_size", 0.0);
    item.resistance = getOr<double>(j, "resistance", 0.0);
    item.voltageRating = getOr<double>(j, "voltage_rating", 0.0);
    item.wireType = getOr<std::string>(j, "wire_type", "");
    captureUnknownFrom(
        j, {"base", "nominal_size", "resistance", "voltage_rating", "wire_type"},
        item.unknown);
    return item;
}

json toJson(const ControllerCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"station_count", item.stationCount}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
ControllerCatalogItem parseControllerCatalogItem(const json& j) {
    ControllerCatalogItem item;
    item.base = readBaseField(j);
    item.stationCount = getOr<int>(j, "station_count", 0);
    captureUnknownFrom(j, {"base", "station_count"}, item.unknown);
    return item;
}

json toJson(const LightCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"nominal_voltage_v", item.nominalVoltageV},
        {"rating_w", item.ratingW},
        {"volt_tolerance_above_pct", item.voltToleranceAbovePct},
        {"volt_tolerance_below_pct", item.voltToleranceBelowPct}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
LightCatalogItem parseLightCatalogItem(const json& j) {
    LightCatalogItem item;
    item.base = readBaseField(j);
    item.nominalVoltageV = getOr<double>(j, "nominal_voltage_v", 0.0);
    item.ratingW = getOr<double>(j, "rating_w", 0.0);
    item.voltToleranceAbovePct = getOr<double>(j, "volt_tolerance_above_pct", 0.0);
    item.voltToleranceBelowPct = getOr<double>(j, "volt_tolerance_below_pct", 0.0);
    captureUnknownFrom(
        j, {"base", "nominal_voltage_v", "rating_w", "volt_tolerance_above_pct",
            "volt_tolerance_below_pct"},
        item.unknown);
    return item;
}

json toJson(const OtherElectricCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"rating_w", item.ratingW},
        {"voltage_v", item.voltageV}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
OtherElectricCatalogItem parseOtherElectricCatalogItem(const json& j) {
    OtherElectricCatalogItem item;
    item.base = readBaseField(j);
    item.ratingW = getOr<double>(j, "rating_w", 0.0);
    item.voltageV = getOr<double>(j, "voltage_v", 0.0);
    captureUnknownFrom(j, {"base", "rating_w", "voltage_v"}, item.unknown);
    return item;
}

json toJson(const MiscellaneousCatalogItem& item) {
    json j = {
        {"base", toJson(item.base)},
        {"size1_mm", item.size1Mm},
        {"size2_mm", item.size2Mm}
    };
    mergeUnknownInto(j, item.unknown);
    return j;
}
MiscellaneousCatalogItem parseMiscellaneousCatalogItem(const json& j) {
    MiscellaneousCatalogItem item;
    item.base = readBaseField(j);
    item.size1Mm = getOr<double>(j, "size1_mm", 0.0);
    item.size2Mm = getOr<double>(j, "size2_mm", 0.0);
    captureUnknownFrom(j, {"base", "size1_mm", "size2_mm"}, item.unknown);
    return item;
}

json toJson(const PipeFittingMatchEntry& e) {
    json j = {
        {"connection_type", e.connectionType},
        {"extra_allowance_pct", e.extraAllowancePct},
        {"fitting_type", e.fittingType},
        {"gender", toString(e.gender)},
        {"max_angle_deg", e.maxAngleDeg},
        {"pipe_type", e.pipeType},
        {"roll_length_m", e.rollLengthM},
        {"rounding_m", e.roundingM}
    };
    mergeUnknownInto(j, e.unknown);
    return j;
}
PipeFittingMatchEntry parsePipeFittingMatchEntry(const json& j) {
    PipeFittingMatchEntry e;
    e.connectionType = getOr<std::string>(j, "connection_type", "");
    e.extraAllowancePct = getOr<double>(j, "extra_allowance_pct", 0.0);
    e.fittingType = getOr<std::string>(j, "fitting_type", "");
    e.gender = parseConnectionGender(getOr<std::string>(j, "gender", "none"));
    e.maxAngleDeg = getOr<double>(j, "max_angle_deg", 0.0);
    e.pipeType = getOr<std::string>(j, "pipe_type", "");
    e.rollLengthM = getOr<double>(j, "roll_length_m", 0.0);
    e.roundingM = getOr<double>(j, "rounding_m", 0.0);
    captureUnknownFrom(
        j, {"connection_type", "extra_allowance_pct", "fitting_type", "gender",
            "max_angle_deg", "pipe_type", "roll_length_m", "rounding_m"},
        e.unknown);
    return e;
}

json toJson(const SupplierMultiplierEntry& e) {
    json j = {
        {"base_price", toString(e.basePrice)},
        {"description", e.description},
        {"multiplier_a", e.multiplierA},
        {"multiplier_b", e.multiplierB},
        {"multiplier_b_enabled", e.multiplierBEnabled},
        {"multiplier_c", e.multiplierC},
        {"multiplier_c_enabled", e.multiplierCEnabled},
        {"multiplier_d", e.multiplierD},
        {"multiplier_d_enabled", e.multiplierDEnabled},
        {"supplier_code", e.supplierCode}
    };
    mergeUnknownInto(j, e.unknown);
    return j;
}
SupplierMultiplierEntry parseSupplierMultiplierEntry(const json& j) {
    SupplierMultiplierEntry e;
    e.basePrice = parseBasePriceType(getOr<std::string>(j, "base_price", "wholesale"));
    e.description = getOr<std::string>(j, "description", "");
    e.multiplierA = getOr<double>(j, "multiplier_a", 1.0);
    e.multiplierB = getOr<double>(j, "multiplier_b", 1.0);
    e.multiplierBEnabled = getOr<bool>(j, "multiplier_b_enabled", false);
    e.multiplierC = getOr<double>(j, "multiplier_c", 1.0);
    e.multiplierCEnabled = getOr<bool>(j, "multiplier_c_enabled", false);
    e.multiplierD = getOr<double>(j, "multiplier_d", 1.0);
    e.multiplierDEnabled = getOr<bool>(j, "multiplier_d_enabled", false);
    e.supplierCode = getOr<std::string>(j, "supplier_code", "");
    captureUnknownFrom(
        j, {"base_price", "description", "multiplier_a", "multiplier_b",
            "multiplier_b_enabled", "multiplier_c", "multiplier_c_enabled",
            "multiplier_d", "multiplier_d_enabled", "supplier_code"},
        e.unknown);
    return e;
}

template <typename Vec>
json arrayToJson(const Vec& vec) {
    json arr = json::array();
    for (const auto& elem : vec) {
        arr.push_back(toJson(elem));
    }
    return arr;
}

template <typename T, typename Parser>
void parseArrayInto(const json& j, const char* key, std::vector<T>& out, Parser parser) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        out.push_back(parser(elem));
    }
}

json toJson(const CatalogSnapshot& cat) {
    json unknownItems = json::array();
    for (const auto& raw : cat.unknownItemsJson) {
        std::string scanErr;
        if (!validateJsonDepthAndSize(raw, scanErr)) {
            continue;
        }
        json parsed = json::parse(raw, nullptr, false);
        if (!parsed.is_discarded()) {
            unknownItems.push_back(std::move(parsed));
        }
    }

    json j = {
        {"controllers", arrayToJson(cat.controllers)},
        {"couplers", arrayToJson(cat.couplers)},
        {"crosses", arrayToJson(cat.crosses)},
        {"elbows", arrayToJson(cat.elbows)},
        {"lateral_take_offs", arrayToJson(cat.lateralTakeOffs)},
        {"lights", arrayToJson(cat.lights)},
        {"miscellaneous", arrayToJson(cat.miscellaneous)},
        {"nozzles", arrayToJson(cat.nozzles)},
        {"other_electrics", arrayToJson(cat.otherElectrics)},
        {"other_hydraulics", arrayToJson(cat.otherHydraulics)},
        {"outlet_connectors", arrayToJson(cat.outletConnectors)},
        {"outlets", arrayToJson(cat.outlets)},
        {"pipe_fitting_matches", arrayToJson(cat.pipeFittingMatches)},
        {"pipes", arrayToJson(cat.pipes)},
        {"tapes", arrayToJson(cat.tapes)},
        {"pumps", arrayToJson(cat.pumps)},
        {"supplier_multipliers", arrayToJson(cat.supplierMultipliers)},
        {"tees", arrayToJson(cat.tees)},
        {"unknown_items", unknownItems},
        {"valves", arrayToJson(cat.valves)},
        {"wires", arrayToJson(cat.wires)},
        {"working_catalog_path", cat.workingCatalogPath},
        {"working_catalog_timestamp_iso", cat.workingCatalogTimestampIso}
    };
    mergeUnknownInto(j, cat.unknown);
    return j;
}

CatalogSnapshot parseCatalogSnapshot(const json& j) {
    CatalogSnapshot cat;
    cat.workingCatalogPath = getOr<std::string>(j, "working_catalog_path", "");
    cat.workingCatalogTimestampIso =
        getOr<std::string>(j, "working_catalog_timestamp_iso", "");

    parseArrayInto(j, "pipes", cat.pipes, parsePipeCatalogItem);
    parseArrayInto(j, "tapes", cat.tapes, parseTapeCatalogItem);
    parseArrayInto(j, "valves", cat.valves, parseValveCatalogItem);
    parseArrayInto(j, "other_hydraulics", cat.otherHydraulics,
                   parseOtherHydraulicCatalogItem);
    parseArrayInto(j, "pumps", cat.pumps, parsePumpCatalogItem);
    parseArrayInto(j, "outlets", cat.outlets, parseOutletCatalogItem);
    parseArrayInto(j, "nozzles", cat.nozzles, parseNozzleCatalogItem);
    parseArrayInto(j, "outlet_connectors", cat.outletConnectors,
                   parseOutletConnectorCatalogItem);
    parseArrayInto(j, "lateral_take_offs", cat.lateralTakeOffs,
                   parseLateralTakeOffCatalogItem);
    parseArrayInto(j, "couplers", cat.couplers, parseCouplerCatalogItem);
    parseArrayInto(j, "elbows", cat.elbows, parseElbowCatalogItem);
    parseArrayInto(j, "tees", cat.tees, parseTeeCatalogItem);
    parseArrayInto(j, "crosses", cat.crosses, parseCrossCatalogItem);
    parseArrayInto(j, "wires", cat.wires, parseWireCatalogItem);
    parseArrayInto(j, "controllers", cat.controllers, parseControllerCatalogItem);
    parseArrayInto(j, "lights", cat.lights, parseLightCatalogItem);
    parseArrayInto(j, "other_electrics", cat.otherElectrics,
                   parseOtherElectricCatalogItem);
    parseArrayInto(j, "miscellaneous", cat.miscellaneous,
                   parseMiscellaneousCatalogItem);
    parseArrayInto(j, "pipe_fitting_matches", cat.pipeFittingMatches,
                   parsePipeFittingMatchEntry);
    parseArrayInto(j, "supplier_multipliers", cat.supplierMultipliers,
                   parseSupplierMultiplierEntry);

    if (auto it = j.find("unknown_items"); it != j.end() && it->is_array()) {
        for (const auto& elem : *it) {
            cat.unknownItemsJson.push_back(elem.dump());
        }
    }

    captureUnknownFrom(
        j, {"controllers", "couplers", "crosses", "elbows", "lateral_take_offs",
            "lights", "miscellaneous", "nozzles", "other_electrics",
            "other_hydraulics", "outlet_connectors", "outlets",
            "pipe_fitting_matches", "pipes", "pumps", "supplier_multipliers", "tapes", "tees",
            "unknown_items", "valves", "wires", "working_catalog_path",
            "working_catalog_timestamp_iso"},
        cat.unknown);
    return cat;
}

// ---------- Entity serialization (all 17 types) ----------

void writeEntityBase(json& j, const char* typeStr, const EntityBase& base) {
    j["type"] = typeStr;
    j["uid"] = base.uid;
    j["layer"] = base.layer;
    j["user_attributes"] = base.userAttributes;
}

EntityBase readEntityBase(const json& j) {
    EntityBase b;
    b.uid = getEntityIdOr(j, "uid", kInvalidEntityId);
    b.layer = getOr<std::string>(j, "layer", "");
    b.userAttributes = getOr<std::string>(j, "user_attributes", "");
    return b;
}

json entityToJson(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> json {
            using T = std::decay_t<decltype(e)>;
            json j = json::object();
            if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                writeEntityBase(j, "water_supply", e.base);
                j["position"] = toJson(e.position);
                j["name"] = e.name;
                j["head_m"] = e.headM;
                j["static_head_m"] = e.staticHeadM;
                j["max_flow_ls"] = e.maxFlowLs;
                j["symbol_name"] = e.symbolName;
                j["symbol_size"] = e.symbolSize;
                j["color"] = toJson(e.color);
                j["orientation_deg"] = e.orientationDeg;
            } else if constexpr (std::is_same_v<T, TapeEntity>) {
                writeEntityBase(j, "tape", e.base);
                j["start_node_id"] = e.startNodeId;
                j["vertices"] = toJson(e.vertices);
                j["catalog_tape_id"] = e.catalogTapeId;
                j["inlet_pressure_m"] = e.inletPressureM;
                j["regulated"] = e.regulated;
                j["submain_min_pressure_m"] = e.submainMinPressureM;
                j["use_iteration_method"] = e.useIterationMethod;
                j["hydraulic_result"] = e.hydraulicResult.has_value()
                                            ? toJson(*e.hydraulicResult)
                                            : json(nullptr);
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, PipeEntity>) {
                writeEntityBase(j, "pipe", e.base);
                j["start_node_id"] = e.startNodeId;
                j["end_node_id"] = e.endNodeId;
                j["catalog_pipe_id"] = e.catalogPipeId;
                j["computer_sized"] = e.computerSized;
                j["permanent_junctions"] = e.permanentJunctions;
                j["line_width"] = e.lineWidth;
                j["network_role"] = toString(e.networkRole);
                j["hydraulic_result"] = e.hydraulicResult.has_value()
                                            ? toJson(*e.hydraulicResult)
                                            : json(nullptr);
            } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                writeEntityBase(j, "control_valve", e.base);
                j["position"] = toJson(e.position);
                j["catalog_valve_id"] = e.catalogValveId;
                j["zone_name"] = e.zoneName;
                j["downstream_pipe_type"] = toString(e.downstreamPipeType);
                j["run_time"] = toJson(e.runTime);
                j["orientation_deg"] = e.orientationDeg;
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, OutletEntity>) {
                writeEntityBase(j, "outlet", e.base);
                j["position"] = toJson(e.position);
                j["catalog_outlet_id"] = e.catalogOutletId;
                j["linked_nozzle_id"] = e.linkedNozzleId;
                j["target_pressure_m"] = e.targetPressureM;
                j["flow_lh"] = e.flowLh;
                j["arc_deg"] = e.arcDeg;
                j["radius_m"] = e.radiusM;
                j["intensity_mmh"] = e.intensityMmh;
                j["demand_point_symbol"] = e.demandPointSymbol;
                j["riser_id"] = e.riserId;
                j["orientation_deg"] = e.orientationDeg;
                j["wetted_radius"] = e.wettedRadius.has_value()
                                         ? toJson(*e.wettedRadius)
                                         : json(nullptr);
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, PumpEntity>) {
                writeEntityBase(j, "pump", e.base);
                j["position"] = toJson(e.position);
                j["catalog_pump_id"] = e.catalogPumpId;
                j["orientation_deg"] = e.orientationDeg;
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) {
                writeEntityBase(j, "misc_hydraulic", e.base);
                j["position"] = toJson(e.position);
                j["catalog_item_id"] = e.catalogItemId;
                j["target_downstream_pressure_m"] =
                    optDoubleToJson(e.targetDownstreamPressureM);
                j["orientation_deg"] = e.orientationDeg;
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                writeEntityBase(j, "hydraulic_junction", e.base);
                j["position"] = toJson(e.position);
                j["elevation_m"] = optDoubleToJson(e.elevationM);
                j["elevation_user_set"] = e.elevationUserSet;
                j["permanent"] = e.permanent;
                j["symbol_name"] = e.symbolName;
                j["symbol_size"] = e.symbolSize;
                j["color"] = toJson(e.color);
                j["orientation_deg"] = e.orientationDeg;
                j["selected_fittings"] = toJson(e.selectedFittings);
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                writeEntityBase(j, "irrigation_area", e.base);
                j["name"] = e.name;
                j["vertices"] = toJson(e.vertices);
                j["set_arc_orientation_using_area"] = e.setArcOrientationUsingArea;
                j["max_intensity_mmh"] = e.maxIntensityMmh;
                j["requirement_mode"] = toString(e.requirementMode);
                j["required_water_value"] = e.requiredWaterValue;
                j["color"] = toJson(e.color);
                j["line_type"] = e.lineType;
                j["line_width"] = e.lineWidth;
            } else if constexpr (std::is_same_v<T, ContourEntity>) {
                writeEntityBase(j, "contour", e.base);
                j["vertices"] = toJson(e.vertices);
                j["height_m"] = e.heightM;
            } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                writeEntityBase(j, "spot_height", e.base);
                j["position"] = toJson(e.position);
                j["height_m"] = e.heightM;
            } else if constexpr (std::is_same_v<T, WireEntity>) {
                writeEntityBase(j, "wire", e.base);
                j["start_node_id"] = e.startNodeId;
                j["end_node_id"] = e.endNodeId;
                j["catalog_wire_id"] = e.catalogWireId;
            } else if constexpr (std::is_same_v<T, ControllerEntity>) {
                writeEntityBase(j, "controller", e.base);
                j["position"] = toJson(e.position);
                j["catalog_controller_id"] = e.catalogControllerId;
                j["name"] = e.name;
                j["orientation_deg"] = e.orientationDeg;
            } else if constexpr (std::is_same_v<T, LightEntity>) {
                writeEntityBase(j, "light", e.base);
                j["position"] = toJson(e.position);
                j["catalog_light_id"] = e.catalogLightId;
                j["orientation_deg"] = e.orientationDeg;
            } else if constexpr (std::is_same_v<T, MiscElectricalEntity>) {
                writeEntityBase(j, "misc_electrical", e.base);
                j["position"] = toJson(e.position);
                j["catalog_item_id"] = e.catalogItemId;
                j["orientation_deg"] = e.orientationDeg;
            } else if constexpr (std::is_same_v<T, ElectricalJunctionEntity>) {
                writeEntityBase(j, "electrical_junction", e.base);
                j["position"] = toJson(e.position);
                j["permanent"] = e.permanent;
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                writeEntityBase(j, "geometric_primitive", e.base);
                j["kind"] = toString(e.kind);
                j["points"] = toJson(e.points);
                j["closed"] = e.closed;
                j["text"] = e.text;
                j["rotation_deg"] = e.rotationDeg;
                j["color"] = toJson(e.color);
                j["line_type"] = e.lineType;
                j["line_width"] = e.lineWidth;
                j["radius_a"] = e.radiusA;
                j["radius_b"] = e.radiusB;
                j["start_angle_deg"] = e.startAngleDeg;
                j["included_angle_deg"] = e.includedAngleDeg;
                j["filled"] = e.filled;
                j["style_name"] = e.styleName;
                j["text_height_m"] = e.textHeightM;
                j["z_order"] = e.zOrder;
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                writeEntityBase(j, "raster_image", e.base);
                j["file_path"] = e.filePath;
                j["embedded"] = e.embedded;
                j["relative_path"] = e.relativePath;
                j["origin"] = toJson(e.origin);
                j["width_m"] = e.widthM;
                j["height_m"] = e.heightM;
                j["rotation_deg"] = e.rotationDeg;
                j["flip_horizontal"] = e.flipHorizontal;
                j["flip_vertical"] = e.flipVertical;
                j["show_border"] = e.showBorder;
                j["show_image"] = e.showImage;
            }
            mergeUnknownInto(j, e.base.unknown);
            return j;
        },
        entity);
}

std::optional<EntityVariant> parseEntity(const json& j) {
    if (!j.is_object()) {
        throw json::other_error::create(501, "Entity entry must be a JSON object.", nullptr);
    }
    const std::string type = getOr<std::string>(j, "type", "");
    if (type == "water_supply") {
        WaterSupplyEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.name = getOr<std::string>(j, "name", "");
        e.headM = getOr<double>(j, "head_m", 0.0);
        e.staticHeadM = getOr<double>(j, "static_head_m", 0.0);
        e.maxFlowLs = getOr<double>(j, "max_flow_ls", 0.0);
        e.symbolName = getOr<std::string>(j, "symbol_name", "");
        e.symbolSize = getOr<int>(j, "symbol_size", 5);
        if (auto it = j.find("color"); it != j.end() && it->is_object()) {
            e.color = parseColorRgba(*it);
        }
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position", "name",
                "head_m", "static_head_m", "max_flow_ls", "symbol_name",
                "symbol_size", "color", "orientation_deg"},
            e.base.unknown);
        return e;
    }
    if (type == "tape") {
        TapeEntity e;
        e.base = readEntityBase(j);
        e.startNodeId = getEntityIdOr(j, "start_node_id", kInvalidEntityId);
        if (auto it = j.find("vertices"); it != j.end() && it->is_array()) {
            for (const auto& vp : *it) {
                if (vp.is_object()) {
                    e.vertices.push_back(parsePoint2D(vp));
                }
            }
        }
        e.catalogTapeId = getOr<std::string>(j, "catalog_tape_id", "");
        e.inletPressureM = getOr<double>(j, "inlet_pressure_m", 10.0);
        e.regulated = getOr<bool>(j, "regulated", false);
        e.submainMinPressureM = getOr<double>(j, "submain_min_pressure_m", 0.0);
        e.useIterationMethod = getOr<bool>(j, "use_iteration_method", true);
        if (auto it = j.find("hydraulic_result"); it != j.end() && it->is_object()) {
            e.hydraulicResult = parseTapeHydraulicResult(*it);
        }
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "start_node_id",
                "vertices", "catalog_tape_id", "inlet_pressure_m", "regulated",
                "submain_min_pressure_m", "use_iteration_method",
                "hydraulic_result", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "pipe") {
        PipeEntity e;
        e.base = readEntityBase(j);
        e.startNodeId = getEntityIdOr(j, "start_node_id", kInvalidEntityId);
        e.endNodeId = getEntityIdOr(j, "end_node_id", kInvalidEntityId);
        e.catalogPipeId = getOr<std::string>(j, "catalog_pipe_id", "");
        e.computerSized = getOr<bool>(j, "computer_sized", true);
        e.permanentJunctions = getOr<bool>(j, "permanent_junctions", false);
        e.lineWidth = getOr<double>(j, "line_width", 1.0);
        e.networkRole =
            parsePipeNetworkRole(getOr<std::string>(j, "network_role", "unclassified"));
        if (auto it = j.find("hydraulic_result"); it != j.end() && it->is_object()) {
            e.hydraulicResult = parsePipeHydraulicResult(*it);
        }
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "start_node_id",
                "end_node_id", "catalog_pipe_id", "computer_sized",
                "permanent_junctions", "line_width", "network_role",
                "hydraulic_result"},
            e.base.unknown);
        return e;
    }
    if (type == "control_valve") {
        ControlValveEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogValveId = getOr<std::string>(j, "catalog_valve_id", "");
        e.zoneName = getOr<std::string>(j, "zone_name", "");
        e.downstreamPipeType =
            parseZonePipeType(getOr<std::string>(j, "downstream_pipe_type", "Z"));
        if (auto it = j.find("run_time"); it != j.end() && it->is_object()) {
            e.runTime = parseRunTimeDuration(*it);
        }
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_valve_id", "zone_name", "downstream_pipe_type", "run_time",
                "orientation_deg", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "outlet") {
        OutletEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogOutletId = getOr<std::string>(j, "catalog_outlet_id", "");
        e.linkedNozzleId = getOr<std::string>(j, "linked_nozzle_id", "");
        e.targetPressureM = getOr<double>(j, "target_pressure_m", 0.0);
        e.flowLh = getOr<double>(j, "flow_lh", 0.0);
        e.arcDeg = getOr<double>(j, "arc_deg", 360.0);
        e.radiusM = getOr<double>(j, "radius_m", 0.0);
        e.intensityMmh = getOr<double>(j, "intensity_mmh", 0.0);
        e.demandPointSymbol = getOr<std::string>(j, "demand_point_symbol", "");
        e.riserId = getOr<std::string>(j, "riser_id", "");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        if (auto it = j.find("wetted_radius"); it != j.end() && it->is_object()) {
            e.wettedRadius = parseWettedRadiusArc(*it);
        }
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_outlet_id", "linked_nozzle_id", "target_pressure_m",
                "flow_lh", "arc_deg", "radius_m", "intensity_mmh",
                "demand_point_symbol", "riser_id", "orientation_deg",
                "wetted_radius", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "pump") {
        PumpEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogPumpId = getOr<std::string>(j, "catalog_pump_id", "");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_pump_id", "orientation_deg", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "misc_hydraulic") {
        MiscHydraulicEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogItemId = getOr<std::string>(j, "catalog_item_id", "");
        e.targetDownstreamPressureM =
            getOptionalDouble(j, "target_downstream_pressure_m");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_item_id", "target_downstream_pressure_m",
                "orientation_deg", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "hydraulic_junction") {
        HydraulicJunctionEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.elevationM = getOptionalDouble(j, "elevation_m");
        // D-R2-1: legacy files have no flag -> their elevations are a run cache.
        e.elevationUserSet = getOr<bool>(j, "elevation_user_set", false);
        e.permanent = getOr<bool>(j, "permanent", false);
        e.symbolName = getOr<std::string>(j, "symbol_name", "");
        e.symbolSize = getOr<int>(j, "symbol_size", 5);
        if (auto it = j.find("color"); it != j.end() && it->is_object()) {
            e.color = parseColorRgba(*it);
        }
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        e.selectedFittings = parseSelectedFittings(j);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "elevation_m", "elevation_user_set", "permanent", "symbol_name",
                "symbol_size", "color", "orientation_deg", "selected_fittings"},
            e.base.unknown);
        return e;
    }
    if (type == "irrigation_area") {
        IrrigationAreaEntity e;
        e.base = readEntityBase(j);
        e.name = getOr<std::string>(j, "name", "");
        e.vertices = parsePoint2DArray(j, "vertices");
        e.setArcOrientationUsingArea =
            getOr<bool>(j, "set_arc_orientation_using_area", false);
        e.maxIntensityMmh = getOr<double>(j, "max_intensity_mmh", 0.0);
        e.requirementMode =
            parseWaterRequirementMode(getOr<std::string>(j, "requirement_mode", "depth"));
        e.requiredWaterValue = getOr<double>(j, "required_water_value", 0.0);
        if (auto it = j.find("color"); it != j.end() && it->is_object()) {
            e.color = parseColorRgba(*it);
        }
        e.lineType = getOr<int>(j, "line_type", 1);
        e.lineWidth = getOr<double>(j, "line_width", 1.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "name", "vertices",
                "set_arc_orientation_using_area", "max_intensity_mmh",
                "requirement_mode", "required_water_value", "color", "line_type",
                "line_width"},
            e.base.unknown);
        return e;
    }
    if (type == "contour") {
        ContourEntity e;
        e.base = readEntityBase(j);
        e.vertices = parsePoint2DArray(j, "vertices");
        e.heightM = getOr<double>(j, "height_m", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "vertices", "height_m"},
            e.base.unknown);
        return e;
    }
    if (type == "spot_height") {
        SpotHeightEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.heightM = getOr<double>(j, "height_m", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position", "height_m"},
            e.base.unknown);
        return e;
    }
    if (type == "wire") {
        WireEntity e;
        e.base = readEntityBase(j);
        e.startNodeId = getEntityIdOr(j, "start_node_id", kInvalidEntityId);
        e.endNodeId = getEntityIdOr(j, "end_node_id", kInvalidEntityId);
        e.catalogWireId = getOr<std::string>(j, "catalog_wire_id", "");
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "start_node_id",
                "end_node_id", "catalog_wire_id"},
            e.base.unknown);
        return e;
    }
    if (type == "controller") {
        ControllerEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogControllerId = getOr<std::string>(j, "catalog_controller_id", "");
        e.name = getOr<std::string>(j, "name", "");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_controller_id", "name", "orientation_deg"},
            e.base.unknown);
        return e;
    }
    if (type == "light") {
        LightEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogLightId = getOr<std::string>(j, "catalog_light_id", "");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_light_id", "orientation_deg"},
            e.base.unknown);
        return e;
    }
    if (type == "misc_electrical") {
        MiscElectricalEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.catalogItemId = getOr<std::string>(j, "catalog_item_id", "");
        e.orientationDeg = getOr<double>(j, "orientation_deg", 0.0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position",
                "catalog_item_id", "orientation_deg"},
            e.base.unknown);
        return e;
    }
    if (type == "electrical_junction") {
        ElectricalJunctionEntity e;
        e.base = readEntityBase(j);
        if (auto it = j.find("position"); it != j.end() && it->is_object()) {
            e.position = parsePoint2D(*it);
        }
        e.permanent = getOr<bool>(j, "permanent", false);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "position", "permanent"},
            e.base.unknown);
        return e;
    }
    if (type == "geometric_primitive") {
        GeometricPrimitiveEntity e;
        e.base = readEntityBase(j);
        e.kind = parseGeometricPrimitiveKind(getOr<std::string>(j, "kind", "polyline"));
        e.points = parsePoint2DArray(j, "points");
        e.closed = getOr<bool>(j, "closed", false);
        e.text = getOr<std::string>(j, "text", "");
        e.rotationDeg = getOr<double>(j, "rotation_deg", 0.0);
        if (auto it = j.find("color"); it != j.end() && it->is_object()) {
            e.color = parseColorRgba(*it);
        }
        e.lineType = getOr<int>(j, "line_type", 1);
        e.lineWidth = getOr<double>(j, "line_width", 1.0);
        e.radiusA = getOr<double>(j, "radius_a", 0.0);
        e.radiusB = getOr<double>(j, "radius_b", 0.0);
        e.startAngleDeg = getOr<double>(j, "start_angle_deg", 0.0);
        e.includedAngleDeg = getOr<double>(j, "included_angle_deg", 360.0);
        e.filled = getOr<bool>(j, "filled", false);
        e.styleName = getOr<std::string>(j, "style_name", "");
        e.textHeightM = getOr<double>(j, "text_height_m", 0.25);
        e.zOrder = getOr<int>(j, "z_order", 0);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "kind", "points",
                "closed", "text", "rotation_deg", "color", "line_type", "line_width",
                "radius_a", "radius_b", "start_angle_deg", "included_angle_deg",
                "filled", "style_name", "text_height_m", "z_order"},
            e.base.unknown);
        return e;
    }
    if (type == "raster_image") {
        RasterImageEntity e;
        e.base = readEntityBase(j);
        e.filePath = getOr<std::string>(j, "file_path", "");
        e.embedded = getOr<bool>(j, "embedded", false);
        e.relativePath = getOr<bool>(j, "relative_path", false);
        if (auto it = j.find("origin"); it != j.end() && it->is_object()) {
            e.origin = parsePoint2D(*it);
        }
        e.widthM = getOr<double>(j, "width_m", 0.0);
        e.heightM = getOr<double>(j, "height_m", 0.0);
        e.rotationDeg = getOr<double>(j, "rotation_deg", 0.0);
        e.flipHorizontal = getOr<bool>(j, "flip_horizontal", false);
        e.flipVertical = getOr<bool>(j, "flip_vertical", false);
        e.showBorder = getOr<bool>(j, "show_border", true);
        e.showImage = getOr<bool>(j, "show_image", true);
        captureUnknownFrom(
            j, {"type", "uid", "layer", "user_attributes", "file_path", "embedded",
                "relative_path", "origin", "width_m", "height_m", "rotation_deg",
                "flip_horizontal", "flip_vertical", "show_border", "show_image"},
            e.base.unknown);
        return e;
    }
    // Unrecognized entity type -> preserve verbatim in unknownEntitiesJson
    return std::nullopt;
}

std::filesystem::path makeUniqueTempPath(const std::filesystem::path& targetPath) {
    static std::atomic<std::uint64_t> counter{0};
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto seq = counter.fetch_add(1, std::memory_order_relaxed);
    // Build the name as a path (not a narrow string) so non-ANSI file names survive.
    std::filesystem::path tempName = targetPath.filename();
    tempName += "." + std::to_string(now) + "." + std::to_string(seq) + ".tmp";
    const auto parent = targetPath.parent_path();
    return parent.empty() ? tempName : (parent / tempName);
}

// Writes `bytes` to a new file and forces them to stable storage before returning,
// so the following rename cannot publish a file whose contents are still only in cache.
bool writeAndFlushFile(const std::filesystem::path& path, const std::string& bytes) {
#ifdef _WIN32
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool ok = true;
    std::size_t written = 0;
    while (ok && written < bytes.size()) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(bytes.size() - written, 1u << 24));
        DWORD done = 0;
        ok = ::WriteFile(h, bytes.data() + written, chunk, &done, nullptr) != 0 && done > 0;
        written += done;
    }
    ok = ok && ::FlushFileBuffers(h) != 0;
    ok = (::CloseHandle(h) != 0) && ok;
    return ok;
#else
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return false;
    }
    bool ok = true;
    std::size_t written = 0;
    while (ok && written < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.data() + written, bytes.size() - written);
        if (n <= 0) {
            ok = false;
        } else {
            written += static_cast<std::size_t>(n);
        }
    }
    ok = ok && ::fsync(fd) == 0;
    ok = (::close(fd) == 0) && ok;
    return ok;
#endif
}

bool atomicReplaceFile(const std::filesystem::path& tmpPath,
                       const std::filesystem::path& targetPath,
                       std::string& errorMessage) {
#ifdef _WIN32
    if (::MoveFileExW(tmpPath.c_str(), targetPath.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        errorMessage = "MoveFileExW failed with Win32 error " +
                       std::to_string(::GetLastError());
        return false;
    }
    return true;
#else
    std::error_code ec;
    std::filesystem::rename(tmpPath, targetPath, ec);
    if (ec) {
        errorMessage = ec.message();
        return false;
    }
    return true;
#endif
}

Status atomicWriteBytes(const std::filesystem::path& targetPath,
                        const std::string& bytes) {
    std::error_code ec;
    const auto parent = targetPath.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            return Status::failure(
                ErrorCode::IoError,
                "Failed to create directory '" + utf8::pathToUtf8(parent) +
                    "': " + ec.message());
        }
    }

    const std::filesystem::path tmpPath = makeUniqueTempPath(targetPath);
    if (!writeAndFlushFile(tmpPath, bytes)) {
        std::filesystem::remove(tmpPath, ec);
        return Status::failure(
            ErrorCode::IoError,
            "Failed to write data to temporary file: " + utf8::pathToUtf8(tmpPath));
    }

    std::string replaceErr;
    if (!atomicReplaceFile(tmpPath, targetPath, replaceErr)) {
        std::error_code rmEc;
        std::filesystem::remove(tmpPath, rmEc);
        return Status::failure(
            ErrorCode::IoError,
            "Failed to replace target file '" + utf8::pathToUtf8(targetPath) +
                "': " + replaceErr);
    }

    return Status::success();
}

// Returns the JSON path of the first non-finite float in `v` (they would be written as null).
std::optional<std::string> findNonFinite(const json& v, const std::string& path) {
    if (v.is_number_float()) {
        if (!std::isfinite(v.get<double>())) {
            return path;
        }
        return std::nullopt;
    }
    if (v.is_array()) {
        std::size_t i = 0;
        for (const auto& e : v) {
            if (auto r = findNonFinite(e, path + "[" + std::to_string(i++) + "]")) {
                return r;
            }
        }
    } else if (v.is_object()) {
        for (auto it = v.begin(); it != v.end(); ++it) {
            if (auto r = findNonFinite(it.value(), path + "." + it.key())) {
                return r;
            }
        }
    }
    return std::nullopt;
}

// Replaces every non-finite float in `v` with 0 and appends the JSON path of each to `out`.
void replaceNonFinite(json& v, const std::string& path, std::vector<std::string>& out) {
    if (v.is_number_float()) {
        if (!std::isfinite(v.get<double>())) {
            v = 0.0;
            out.push_back(path);
        }
    } else if (v.is_array()) {
        std::size_t i = 0;
        for (auto& e : v) {
            replaceNonFinite(e, path + "[" + std::to_string(i++) + "]", out);
        }
    } else if (v.is_object()) {
        for (auto it = v.begin(); it != v.end(); ++it) {
            replaceNonFinite(it.value(), path + "." + it.key(), out);
        }
    }
}

// "uid 12 (pipe)" for an entity JSON object, used in non-finite diagnostics.
std::string describeEntityJson(const json& el) {
    std::string out = "uid ";
    if (el.is_object()) {
        auto uidIt = el.find("uid");
        out += (uidIt != el.end() && uidIt->is_number_integer()) ? std::to_string(uidIt->get<std::int64_t>())
                                                                 : std::string("?");
        auto typeIt = el.find("type");
        if (typeIt != el.end() && typeIt->is_string()) {
            out += " (" + typeIt->get<std::string>() + ")";
        }
    }
    return out;
}

// ---------- Repository implementation ----------

class ProjectRepository final : public IProjectRepository {
public:
    Result<std::string> serializeToJson(const Project& project,
                                        bool prettyPrint) const override {
        return serializeImpl(project, prettyPrint, false, nullptr);
    }

    // `sanitize`: replace non-finite numbers by 0 (reported through `replaced`) instead of
    // refusing to serialize.
    Result<std::string> serializeImpl(const Project& project,
                                      bool prettyPrint,
                                      bool sanitize,
                                      std::vector<std::string>* replaced) const {
        try {
            json entities = json::array();
            for (const auto& [_, ent] : project.entities) {
                entities.push_back(entityToJson(ent));
            }
            for (auto& el : entities) {
                if (sanitize) {
                    std::vector<std::string> local;
                    replaceNonFinite(el, "", local);
                    if (replaced != nullptr) {
                        for (const auto& l : local) {
                            replaced->push_back("entity " + describeEntityJson(el) + ", field '" +
                                                l.substr(l.empty() || l[0] != '.' ? 0 : 1) + "'");
                        }
                    }
                } else if (const auto bad = findNonFinite(el, "")) {
                    return Result<std::string>::failure(
                        ErrorCode::ParseError,
                        "Refusing to write non-finite number (NaN/inf) in entity " +
                            describeEntityJson(el) + ", field '" +
                            bad->substr(bad->empty() || (*bad)[0] != '.' ? 0 : 1) + "'.");
                }
            }
            for (const auto& raw : project.unknownEntitiesJson) {
                std::string scanErr;
                if (!validateJsonDepthAndSize(raw, scanErr)) {
                    continue;
                }
                json parsed = json::parse(raw, nullptr, false);
                if (!parsed.is_discarded()) {
                    entities.push_back(std::move(parsed));
                }
            }

            json root = {
                {"auto_backup", toJson(project.autoBackup)},
                {"catalog", toJson(project.catalog)},
                {"current_layer_overrides", toJson(project.currentLayerOverrides)},
                {"design_parameters", toJson(project.designParameters)},
                {"entities", entities},
                {"last_design_diagnostics", arrayToJson(project.lastDesignDiagnostics)},
                {"layer_groups", arrayToJson(project.layerGroups)},
                {"layers", arrayToJson(project.layers)},
                {"metadata", toJson(project.metadata)},
                {"next_entity_uid", project.nextEntityUid},
                {"saved_views", arrayToJson(project.savedViews)},
                {"schema_version", project.schemaVersion},
                {"ui_workflow_settings", project.persistedUiSettingsJson},
                {"units", toJson(project.units)},
                {"workspace", toJson(project.workspace)}
            };
            mergeUnknownInto(root, project.unknown);
            if (sanitize) {
                std::vector<std::string> local;
                replaceNonFinite(root, "$", local);
                if (replaced != nullptr) {
                    for (const auto& l : local) {
                        replaced->push_back("field '" + l + "'");
                    }
                }
            }
            if (const auto bad = findNonFinite(root, "$")) {
                return Result<std::string>::failure(
                    ErrorCode::ParseError,
                    "Refusing to write non-finite number (NaN/inf) at " + *bad + ".");
            }
            std::string text = root.dump(prettyPrint ? 2 : -1);
            // The file must be loadable again: re-run the loader's own depth/size gate
            // on the final text (unknown-data fragments are inserted several levels deep).
            std::string gateError;
            if (!validateJsonDepthAndSize(text, gateError)) {
                return Result<std::string>::failure(
                    ErrorCode::ParseError,
                    "Project cannot be saved because the written file would not reopen: " +
                        gateError);
            }
            return Result<std::string>::success(std::move(text));
        } catch (const std::exception& ex) {
            return Result<std::string>::failure(
                ErrorCode::ParseError,
                std::string("Failed to serialize project: ") + ex.what());
        }
    }

    Result<Project> deserializeFromJson(const std::string& jsonText,
                                        const LoadOptions& options) const override {
        std::string scanError;
        if (!validateJsonDepthAndSize(jsonText, scanError)) {
            return Result<Project>::failure(ErrorCode::ParseError, scanError);
        }

        json root;
        try {
            root = json::parse(jsonText);
        } catch (const json::exception& ex) {
            return Result<Project>::failure(
                ErrorCode::ParseError,
                std::string("Malformed JSON: ") + ex.what());
        }

        if (!root.is_object()) {
            return Result<Project>::failure(
                ErrorCode::ParseError,
                "Project JSON root must be an object.");
        }

        auto verIt = root.find("schema_version");
        if (verIt == root.end() || !verIt->is_number_integer()) {
            return Result<Project>::failure(
                ErrorCode::ParseError,
                "Missing or non-integer 'schema_version' field.");
        }
        const auto schemaVer = verIt->get<std::int64_t>();
        if (schemaVer != static_cast<std::int64_t>(kCurrentProjectSchemaVersion)) {
            return Result<Project>::failure(
                ErrorCode::UnsupportedSchemaVersion,
                "Unsupported schema_version: " + std::to_string(schemaVer) +
                    " (expected " + std::to_string(kCurrentProjectSchemaVersion) + ").");
        }

        try {
            Project p;
            p.schemaVersion = static_cast<std::uint32_t>(schemaVer);

            if (auto it = root.find("auto_backup"); it != root.end() && it->is_object()) {
                p.autoBackup = parseAutoBackupSettings(*it);
            }
            if (auto it = root.find("catalog"); it != root.end() && it->is_object()) {
                p.catalog = parseCatalogSnapshot(*it);
            }
            if (auto it = root.find("current_layer_overrides");
                it != root.end() && it->is_object()) {
                p.currentLayerOverrides = parseCurrentLayerOverrides(*it);
            }
            if (auto it = root.find("design_parameters");
                it != root.end() && it->is_object()) {
                p.designParameters = parseDesignParameters(*it);
            }
            if (auto it = root.find("metadata"); it != root.end() && it->is_object()) {
                p.metadata = parseProjectMetadata(*it);
            }
            if (auto it = root.find("units"); it != root.end() && it->is_object()) {
                p.units = parseUnitSettings(*it);
            }
            if (auto it = root.find("workspace"); it != root.end() && it->is_object()) {
                p.workspace = parseWorkspaceSettings(*it);
            }

            parseArrayInto(root, "layers", p.layers, parseLayer);
            parseArrayInto(root, "layer_groups", p.layerGroups, parseLayerGroup);
            parseArrayInto(root, "saved_views", p.savedViews, parseSavedView);
            parseArrayInto(root, "last_design_diagnostics", p.lastDesignDiagnostics,
                           parseDiagnostic);

            p.nextEntityUid = getEntityIdOr(root, "next_entity_uid", 1);
            if (p.nextEntityUid == kInvalidEntityId) {
                p.nextEntityUid = 1;
            }

            if (auto it = root.find("entities"); it != root.end()) {
                if (!it->is_array()) {
                    return Result<Project>::failure(
                        ErrorCode::ParseError,
                        "Project JSON field 'entities' must be an array.");
                }
                for (const auto& elem : *it) {
                    if (auto ent = parseEntity(elem)) {
                        const EntityId uid = getEntityId(*ent);
                        if (uid == kInvalidEntityId || uid > kMaxEntityId) {
                            return Result<Project>::failure(
                                ErrorCode::ParseError,
                                "Entity has a missing, zero or out-of-range uid.");
                        }
                        if (!p.entities.emplace(uid, std::move(*ent)).second) {
                            return Result<Project>::failure(
                                ErrorCode::ParseError,
                                "Duplicate entity uid " + std::to_string(uid) +
                                    " in project file.");
                        }
                        if (uid >= p.nextEntityUid) {
                            p.nextEntityUid = uid + 1;
                        }
                    } else {
                        p.unknownEntitiesJson.push_back(elem.dump());
                    }
                }
            }

            if (auto it = root.find("ui_workflow_settings"); it != root.end()) {
                if (it->is_string()) {
                    p.persistedUiSettingsJson = it->get<std::string>();
                } else if (it->is_object()) {
                    p.persistedUiSettingsJson = it->dump();
                } else if (it->is_null()) {
                    p.persistedUiSettingsJson.clear();
                } else {
                    return Result<Project>::failure(
                        ErrorCode::ParseError,
                        "Project JSON field 'ui_workflow_settings' must be a string, object, or null.");
                }
            }

            captureUnknownFrom(
                root, {"auto_backup", "catalog", "current_layer_overrides",
                       "design_parameters", "entities", "last_design_diagnostics",
                       "layer_groups", "layers", "metadata", "next_entity_uid",
                       "saved_views", "schema_version", "ui_workflow_settings",
                       "units", "workspace"},
                p.unknown);

            std::vector<Diagnostic> diags;
            if (options.validateOnLoad) {
                auto validator = createProjectValidator();
                auto report = validator->validateProject(p);
                if (report.hasErrors()) {
                    ErrorCode failCode = ErrorCode::ValidationFailed;
                    for (const auto& d : report.diagnostics) {
                        if (d.severity == DiagnosticSeverity::Error) {
                            failCode = d.code;
                            break;
                        }
                    }
                    return Result<Project>::failure(
                        failCode,
                        "Project validation failed on load.",
                        std::move(report.diagnostics));
                }
                diags = std::move(report.diagnostics);
            }
            return Result<Project>::success(std::move(p), std::move(diags));
        } catch (const std::exception& ex) {
            return Result<Project>::failure(
                ErrorCode::ParseError,
                std::string("Failed to deserialize project: ") + ex.what());
        }
    }

    Status saveToFile(const Project& project,
                      const std::filesystem::path& filePath,
                      const SaveOptions& options) const override {
        std::error_code ec;
        if (std::filesystem::exists(filePath, ec) && isFileReadOnly(filePath)) {
            return Status::failure(
                ErrorCode::ReadOnlyFile,
                "Cannot save: target file is read-only: " + utf8::pathToUtf8(filePath));
        }

        if (options.validateBeforeSave) {
            auto validator = createProjectValidator();
            auto report = validator->validateProject(project);
            if (report.hasErrors()) {
                return Status::failure(ErrorCode::ValidationFailed,
                                       "Project validation failed before save.",
                                       std::move(report.diagnostics));
            }
        }

        std::vector<std::string> replaced;
        auto serialized = serializeImpl(project, options.prettyPrint, options.sanitizeNonFinite,
                                        &replaced);
        if (!serialized.ok()) {
            return Status::failure(serialized.error, serialized.message,
                                   serialized.diagnostics);
        }

        Status written = atomicWriteBytes(filePath, *serialized.value);
        if (written.ok() && !replaced.empty()) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::Ok;
            d.ruleId = "PERS-NONFINITE-SANITIZED";
            d.message = "Wrote a sanitized copy: " + std::to_string(replaced.size()) +
                        " non-finite value(s) replaced by 0, first: " + replaced.front() + ".";
            written.diagnostics.push_back(std::move(d));
        }
        return written;
    }

    Result<Project> loadFromFile(const std::filesystem::path& filePath,
                                 const LoadOptions& options) const override {
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec)) {
            return Result<Project>::failure(
                ErrorCode::FileNotFound,
                "Project file not found: " + utf8::pathToUtf8(filePath));
        }

        if (isFileReadOnly(filePath) && !options.allowReadOnlyOpen) {
            return Result<Project>::failure(
                ErrorCode::ReadOnlyFile,
                "Project file is read-only: " + utf8::pathToUtf8(filePath));
        }

        {
            std::error_code sizeEc;
            const auto fileBytes = std::filesystem::file_size(filePath, sizeEc);
            if (!sizeEc && fileBytes > kMaxJsonPayloadBytes) {
                return Result<Project>::failure(
                    ErrorCode::ParseError,
                    "Project file exceeds maximum allowed size of 64 MiB: " +
                        utf8::pathToUtf8(filePath));
            }
        }

        std::ifstream ifs(filePath, std::ios::binary);
        if (!ifs.is_open()) {
            return Result<Project>::failure(
                ErrorCode::IoError,
                "Failed to open project file for reading: " + utf8::pathToUtf8(filePath));
        }

        std::ostringstream oss;
        oss << ifs.rdbuf();
        if (ifs.bad()) {
            return Result<Project>::failure(
                ErrorCode::IoError,
                "Failed to read project file: " + utf8::pathToUtf8(filePath));
        }

        return deserializeFromJson(oss.str(), options);
    }

    bool isFileReadOnly(const std::filesystem::path& filePath) const override {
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
};

}  // namespace

std::unique_ptr<IProjectRepository> createProjectRepository() {
    return std::make_unique<ProjectRepository>();
}

}  // namespace irrigation::core
