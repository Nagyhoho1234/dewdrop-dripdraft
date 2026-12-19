// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/catalog_store.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <optional>
#include <stdexcept>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <sqlite3.h>

#include "irrigation/contracts/validation.hpp"
#include "utf8_text.hpp"

namespace irrigation::core {

namespace {

using json = nlohmann::json;

// ---------- Filesystem / timestamp helpers ----------

using utf8::pathToUtf8;

std::filesystem::path makeUniqueTempPath(const std::filesystem::path& target) {
    static std::atomic<std::uint64_t> counter{0};
    const auto seq = counter.fetch_add(1, std::memory_order_relaxed);
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string name =
        "." + pathToUtf8(target.filename()) + ".tmp." + std::to_string(now) + "." +
        std::to_string(seq);
    return target.parent_path() / utf8::pathFromUtf8(name);
}

std::string utcNowIso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm utcTm{};
#if defined(_WIN32)
    gmtime_s(&utcTm, &tt);
#else
    gmtime_r(&tt, &utcTm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utcTm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

// ---------- RAII SQLite wrappers ----------

class SqliteDb {
public:
    SqliteDb() = default;
    ~SqliteDb() { close(); }

    SqliteDb(const SqliteDb&) = delete;
    SqliteDb& operator=(const SqliteDb&) = delete;

    SqliteDb(SqliteDb&& other) noexcept : db_(std::exchange(other.db_, nullptr)) {}
    SqliteDb& operator=(SqliteDb&& other) noexcept {
        if (this != &other) {
            close();
            db_ = std::exchange(other.db_, nullptr);
        }
        return *this;
    }

    int open(const std::filesystem::path& path, int flags) {
        close();
        const std::string utf8 = pathToUtf8(path);
        const int rc = sqlite3_open_v2(utf8.c_str(), &db_, flags, nullptr);
        if (rc != SQLITE_OK) {
            lastOpenError_ = (db_ != nullptr) ? sqlite3_errmsg(db_) : "sqlite3_open_v2 failed";
            close();
        } else {
            // Harden against malformed/crafted schemas when opening untrusted catalogs.
            sqlite3_db_config(db_, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
        }
        return rc;
    }

    void close() noexcept {
        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
    }

    [[nodiscard]] sqlite3* get() const noexcept { return db_; }
    [[nodiscard]] std::string lastError() const {
        if (db_ != nullptr) {
            const char* msg = sqlite3_errmsg(db_);
            return msg != nullptr ? std::string(msg) : std::string("SQLite error");
        }
        return lastOpenError_;
    }

private:
    sqlite3* db_ = nullptr;
    std::string lastOpenError_;
};

class SqliteStmt {
public:
    SqliteStmt() = default;
    ~SqliteStmt() { finalize(); }

    SqliteStmt(const SqliteStmt&) = delete;
    SqliteStmt& operator=(const SqliteStmt&) = delete;

    SqliteStmt(SqliteStmt&& other) noexcept : stmt_(std::exchange(other.stmt_, nullptr)) {}
    SqliteStmt& operator=(SqliteStmt&& other) noexcept {
        if (this != &other) {
            finalize();
            stmt_ = std::exchange(other.stmt_, nullptr);
        }
        return *this;
    }

    int prepare(sqlite3* db, const char* sql) {
        finalize();
        return sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr);
    }

    void finalize() noexcept {
        if (stmt_ != nullptr) {
            sqlite3_finalize(stmt_);
            stmt_ = nullptr;
        }
    }

    void reset() noexcept {
        if (stmt_ != nullptr) {
            sqlite3_reset(stmt_);
            sqlite3_clear_bindings(stmt_);
        }
    }

    [[nodiscard]] sqlite3_stmt* get() const noexcept { return stmt_; }

private:
    sqlite3_stmt* stmt_ = nullptr;
};

Status execSql(sqlite3* db, const char* sql) {
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = errMsg != nullptr ? std::string(errMsg) : std::string(sqlite3_errmsg(db));
        if (errMsg != nullptr) {
            sqlite3_free(errMsg);
        }
        return Status::failure(ErrorCode::IoError, "SQLite exec failed: " + msg);
    }
    return Status::success();
}

int bindText(sqlite3_stmt* stmt, int idx, const std::string& val) {
    return sqlite3_bind_text(stmt, idx, val.c_str(), static_cast<int>(val.size()),
                             SQLITE_TRANSIENT);
}

int bindOptText(sqlite3_stmt* stmt, int idx, const std::optional<std::string>& val) {
    if (!val.has_value()) {
        return sqlite3_bind_null(stmt, idx);
    }
    return bindText(stmt, idx, *val);
}

std::string colText(sqlite3_stmt* stmt, int col) {
    const unsigned char* raw = sqlite3_column_text(stmt, col);
    if (raw == nullptr) {
        return {};
    }
    const int len = sqlite3_column_bytes(stmt, col);
    // Catalog text ends up in JSON / the UI: never let invalid UTF-8 escape the reader.
    return utf8::sanitizeUtf8(
        std::string_view(reinterpret_cast<const char*>(raw), static_cast<std::size_t>(len)));
}

// Maximum nesting depth accepted in JSON payloads read from SQLite (stack-overflow guard).
constexpr int kMaxJsonDepth = 64;

// True when the JSON text nests arrays/objects deeper than maxDepth (string-aware scan).
bool jsonTooDeep(std::string_view text, int maxDepth = kMaxJsonDepth) {
    int depth = 0;
    bool inString = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (inString) {
            if (c == '\\') {
                ++i;
            } else if (c == '"') {
                inString = false;
            }
        } else if (c == '"') {
            inString = true;
        } else if (c == '[' || c == '{') {
            if (++depth > maxDepth) {
                return true;
            }
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return false;
}

// Text column holding JSON: same as colText, but rejects pathologically deep nesting.
std::string colJsonText(sqlite3_stmt* stmt, int col) {
    std::string text = colText(stmt, col);
    if (jsonTooDeep(text)) {
        throw std::runtime_error("JSON payload nesting exceeds " +
                                 std::to_string(kMaxJsonDepth) + " levels");
    }
    return text;
}

// Steps a SELECT: true on SQLITE_ROW, false on SQLITE_DONE, throws on any other result
// (truncated / corrupt database must not load as a partial catalog).
bool stepRow(sqlite3_stmt* stmt, sqlite3* db) {
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    const char* msg = sqlite3_errmsg(db);
    throw std::runtime_error(std::string("SQLite read failed (rc=") + std::to_string(rc) +
                             "): " + (msg != nullptr ? msg : "unknown error"));
}

std::optional<std::string> colOptText(sqlite3_stmt* stmt, int col) {
    if (sqlite3_column_type(stmt, col) == SQLITE_NULL) {
        return std::nullopt;
    }
    return colText(stmt, col);
}

bool tableExists(sqlite3* db, const char* tableName) {
    SqliteStmt stmt;
    if (stmt.prepare(db,
                     "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?1 LIMIT 1;") !=
        SQLITE_OK) {
        return false;
    }
    bindText(stmt.get(), 1, tableName);
    return sqlite3_step(stmt.get()) == SQLITE_ROW;
}

// ---------- Enum / JSON helpers ----------

std::string groupToString(CatalogGroup g) {
    switch (g) {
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

std::optional<CatalogGroup> parseGroup(const std::string& s) {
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
    return std::nullopt;
}

std::string genderToString(ConnectionGender g) {
    switch (g) {
        case ConnectionGender::None: return "none";
        case ConnectionGender::Male: return "male";
        case ConnectionGender::Female: return "female";
    }
    return "none";
}

ConnectionGender parseGender(const std::string& s) {
    if (s == "male") return ConnectionGender::Male;
    if (s == "female") return ConnectionGender::Female;
    if (s == "none") return ConnectionGender::None;
    throw json::other_error::create(501, "Unknown gender: " + s, nullptr);
}

std::string lengthUnitToString(LengthUnit u) {
    switch (u) {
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

std::string basePriceToString(BasePriceType b) {
    return b == BasePriceType::Retail ? "retail" : "wholesale";
}

BasePriceType parseBasePrice(const std::string& s) {
    if (s == "retail") return BasePriceType::Retail;
    if (s == "wholesale") return BasePriceType::Wholesale;
    throw json::other_error::create(501, "Unknown base_price: " + s, nullptr);
}

std::string priceBasisToString(PriceBasis p) {
    return p == PriceBasis::PerRoll ? "per_roll" : "per_length";
}

PriceBasis parsePriceBasis(const json& j) {
    auto it = j.find("price_basis");
    if (it == j.end() || !it->is_string()) {
        return PriceBasis::PerLength;
    }
    if (it->get<std::string>() == "per_roll") {
        return PriceBasis::PerRoll;
    }
    return PriceBasis::PerLength;
}

std::string arcTypeToString(OutletArcType t) {
    switch (t) {
        case OutletArcType::Fixed: return "fixed";
        case OutletArcType::Variable: return "variable";
        case OutletArcType::Matched: return "matched";
        case OutletArcType::DemandPoint: return "demand_point";
    }
    return "fixed";
}

OutletArcType parseArcType(const std::string& s) {
    if (s == "fixed") return OutletArcType::Fixed;
    if (s == "variable") return OutletArcType::Variable;
    if (s == "matched") return OutletArcType::Matched;
    if (s == "demand_point") return OutletArcType::DemandPoint;
    throw json::other_error::create(501, "Unknown arc_type: " + s, nullptr);
}

void mergeUnknownInto(json& obj, const UnknownData& unknown) {
    if (unknown.empty()) {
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
    unknown.extraJson = extra.empty() ? std::string() : extra.dump();
}

template <typename T>
T getOr(const json& j, const char* key, const T& fallback) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    return it->get<T>();
}

json colorToJson(const ColorRgba& c) {
    return json{{"a", c.a}, {"b", c.b}, {"g", c.g}, {"r", c.r}};
}

ColorRgba parseColor(const json& j) {
    ColorRgba c;
    c.r = getOr<std::uint8_t>(j, "r", 0);
    c.g = getOr<std::uint8_t>(j, "g", 0);
    c.b = getOr<std::uint8_t>(j, "b", 0);
    c.a = getOr<std::uint8_t>(j, "a", 255);
    return c;
}

json visualToJson(const VisualStyle& vs) {
    json j = {
        {"plotting_color", colorToJson(vs.plottingColor)},
        {"plotting_line_type", vs.plottingLineType},
        {"plotting_symbol", vs.plottingSymbol},
        {"symbol_size", vs.symbolSize},
        {"use_symbol_colors", vs.useSymbolColors},
    };
    mergeUnknownInto(j, vs.unknown);
    return j;
}

VisualStyle parseVisual(const std::string& raw) {
    VisualStyle vs;
    if (raw.empty()) {
        return vs;
    }
    const json j = json::parse(raw);
    if (!j.is_object()) {
        return vs;
    }
    if (auto it = j.find("plotting_color"); it != j.end() && it->is_object()) {
        vs.plottingColor = parseColor(*it);
    }
    vs.plottingLineType = getOr<int>(j, "plotting_line_type", 1);
    vs.plottingSymbol = getOr<std::string>(j, "plotting_symbol", "");
    vs.symbolSize = getOr<int>(j, "symbol_size", 5);
    vs.useSymbolColors = getOr<bool>(j, "use_symbol_colors", false);
    captureUnknownFrom(j,
                       {"plotting_color", "plotting_line_type", "plotting_symbol",
                        "symbol_size", "use_symbol_colors"},
                       vs.unknown);
    return vs;
}

json portToJson(const ConnectionPort& cp) {
    json j = {
        {"connection_type", cp.connectionType},
        {"gender", genderToString(cp.gender)},
        {"matching_code", cp.matchingCode},
        {"nominal_diameter_mm", cp.nominalDiameterMm},
    };
    mergeUnknownInto(j, cp.unknown);
    return j;
}

ConnectionPort parsePort(const json& j) {
    ConnectionPort cp;
    cp.connectionType = getOr<std::string>(j, "connection_type", "");
    cp.gender = parseGender(getOr<std::string>(j, "gender", "none"));
    cp.matchingCode = getOr<std::string>(j, "matching_code", "");
    cp.nominalDiameterMm = getOr<double>(j, "nominal_diameter_mm", 0.0);
    captureUnknownFrom(
        j, {"connection_type", "gender", "matching_code", "nominal_diameter_mm"},
        cp.unknown);
    return cp;
}

ConnectionPort parsePortField(const json& parent, const char* key) {
    auto it = parent.find(key);
    if (it != parent.end() && it->is_object()) {
        return parsePort(*it);
    }
    return {};
}

// ---------- Per-group type payload serialization ----------

json payloadOf(const TapeCatalogItem& item) {
    return json{
        {"actual_diameter_mm", item.actualDiameterMm},
        {"allowable_pressure_m", item.allowablePressureM},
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
        {"price_basis", priceBasisToString(item.priceBasis)},
        {"roughness_c", item.roughnessC},
        {"use_iteration_method", item.useIterationMethod},
        {"zone_pressure_tol_above_pct", item.zonePressureTolAbovePct},
        {"zone_pressure_tol_below_pct", item.zonePressureTolBelowPct},
    };
}
void readPayload(const json& j, TapeCatalogItem& item) {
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
}

json payloadOf(const PipeCatalogItem& item) {
    return json{
        {"actual_diameter_mm", item.actualDiameterMm},
        {"allowable_pressure_m", item.allowablePressureM},
        {"nominal_diameter_mm", item.nominalDiameterMm},
        {"pipe_type", item.pipeType},
        {"price_basis", priceBasisToString(item.priceBasis)},
        {"roughness_c", item.roughnessC},
    };
}
void readPayload(const json& j, PipeCatalogItem& item) {
    item.actualDiameterMm = getOr<double>(j, "actual_diameter_mm", 0.0);
    item.allowablePressureM = getOr<double>(j, "allowable_pressure_m", 0.0);
    item.nominalDiameterMm = getOr<double>(j, "nominal_diameter_mm", 0.0);
    item.pipeType = getOr<std::string>(j, "pipe_type", "");
    item.priceBasis = parsePriceBasis(j);
    item.roughnessC = getOr<double>(j, "roughness_c", 0.0);
}

json payloadOf(const ValveCatalogItem& item) {
    return json{
        {"headloss_constant", item.headlossConstant},
        {"headloss_index", item.headlossIndex},
        {"headloss_intercept", item.headlossIntercept},
        {"inlet", portToJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", portToJson(item.outlet)},
    };
}
void readPayload(const json& j, ValveCatalogItem& item) {
    item.headlossConstant = getOr<double>(j, "headloss_constant", 0.0);
    item.headlossIndex = getOr<double>(j, "headloss_index", 0.0);
    item.headlossIntercept = getOr<double>(j, "headloss_intercept", 0.0);
    item.inlet = parsePortField(j, "inlet");
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    item.outlet = parsePortField(j, "outlet");
}

json payloadOf(const OtherHydraulicCatalogItem& item) {
    return json{
        {"fitting_type", item.fittingType},
        {"headloss_constant", item.headlossConstant},
        {"headloss_index", item.headlossIndex},
        {"headloss_intercept", item.headlossIntercept},
        {"inlet", portToJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", portToJson(item.outlet)},
    };
}
void readPayload(const json& j, OtherHydraulicCatalogItem& item) {
    item.fittingType = getOr<std::string>(j, "fitting_type", "");
    item.headlossConstant = getOr<double>(j, "headloss_constant", 0.0);
    item.headlossIndex = getOr<double>(j, "headloss_index", 0.0);
    item.headlossIntercept = getOr<double>(j, "headloss_intercept", 0.0);
    item.inlet = parsePortField(j, "inlet");
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    item.outlet = parsePortField(j, "outlet");
}

json payloadOf(const PumpCatalogItem& item) {
    return json{
        {"curve_a", item.curveA},
        {"curve_b", item.curveB},
        {"curve_c", item.curveC},
        {"inlet", portToJson(item.inlet)},
        {"max_flow_m3h", item.maxFlowM3h},
        {"min_flow_m3h", item.minFlowM3h},
        {"outlet", portToJson(item.outlet)},
    };
}
void readPayload(const json& j, PumpCatalogItem& item) {
    item.curveA = getOr<double>(j, "curve_a", 0.0);
    item.curveB = getOr<double>(j, "curve_b", 0.0);
    item.curveC = getOr<double>(j, "curve_c", 0.0);
    item.inlet = parsePortField(j, "inlet");
    item.maxFlowM3h = getOr<double>(j, "max_flow_m3h", 0.0);
    item.minFlowM3h = getOr<double>(j, "min_flow_m3h", 0.0);
    item.outlet = parsePortField(j, "outlet");
}

json payloadOf(const OutletCatalogItem& item) {
    return json{
        {"arc_type", arcTypeToString(item.arcType)},
        {"default_arc_deg", item.defaultArcDeg},
        {"default_flow_lh", item.defaultFlowLh},
        {"default_nozzle_id", item.defaultNozzleId},
        {"default_pressure_m", item.defaultPressureM},
        {"flow_tolerance_above_pct", item.flowToleranceAbovePct},
        {"flow_tolerance_below_pct", item.flowToleranceBelowPct},
        {"inlet", portToJson(item.inlet)},
        {"linked_nozzle_ids", item.linkedNozzleIds},
        {"pressure_tolerance_above_pct", item.pressureToleranceAbovePct},
        {"pressure_tolerance_below_pct", item.pressureToleranceBelowPct},
    };
}
void readPayload(const json& j, OutletCatalogItem& item) {
    item.arcType = parseArcType(getOr<std::string>(j, "arc_type", "fixed"));
    item.defaultArcDeg = getOr<double>(j, "default_arc_deg", 360.0);
    item.defaultFlowLh = getOr<double>(j, "default_flow_lh", 0.0);
    item.defaultNozzleId = getOr<std::string>(j, "default_nozzle_id", "");
    item.defaultPressureM = getOr<double>(j, "default_pressure_m", 0.0);
    item.flowToleranceAbovePct = getOr<double>(j, "flow_tolerance_above_pct", 0.0);
    item.flowToleranceBelowPct = getOr<double>(j, "flow_tolerance_below_pct", 0.0);
    item.inlet = parsePortField(j, "inlet");
    item.linkedNozzleIds = getOr<std::vector<std::string>>(j, "linked_nozzle_ids", {});
    item.pressureToleranceAbovePct =
        getOr<double>(j, "pressure_tolerance_above_pct", 0.0);
    item.pressureToleranceBelowPct =
        getOr<double>(j, "pressure_tolerance_below_pct", 0.0);
}

json payloadOf(const NozzleCatalogItem& item) {
    return json{
        {"arc_deg", item.arcDeg},
        {"cov", item.cov},
        {"flow_constant", item.flowConstant},
        {"flow_index", item.flowIndex},
        {"max_pressure_m", item.maxPressureM},
        {"min_pressure_m", item.minPressureM},
        {"radius_eq_a", item.radiusEqA},
        {"radius_eq_b", item.radiusEqB},
    };
}
void readPayload(const json& j, NozzleCatalogItem& item) {
    item.arcDeg = getOr<double>(j, "arc_deg", 360.0);
    item.cov = getOr<double>(j, "cov", 0.0);
    item.flowConstant = getOr<double>(j, "flow_constant", 0.0);
    item.flowIndex = getOr<double>(j, "flow_index", 0.0);
    item.maxPressureM = getOr<double>(j, "max_pressure_m", 0.0);
    item.minPressureM = getOr<double>(j, "min_pressure_m", 0.0);
    item.radiusEqA = getOr<double>(j, "radius_eq_a", 0.0);
    item.radiusEqB = getOr<double>(j, "radius_eq_b", 0.0);
}

json payloadOf(const OutletConnectorCatalogItem& item) {
    return json{
        {"equiv_length_diameter_mm", item.equivLengthDiameterMm},
        {"height_above_ground_m", item.heightAboveGroundM},
        {"hl_equiv_length_m", item.hlEquivLengthM},
        {"inlet", portToJson(item.inlet)},
        {"outlet", portToJson(item.outlet)},
    };
}
void readPayload(const json& j, OutletConnectorCatalogItem& item) {
    item.equivLengthDiameterMm = getOr<double>(j, "equiv_length_diameter_mm", 0.0);
    item.heightAboveGroundM = getOr<double>(j, "height_above_ground_m", 0.0);
    item.hlEquivLengthM = getOr<double>(j, "hl_equiv_length_m", 0.0);
    item.inlet = parsePortField(j, "inlet");
    item.outlet = parsePortField(j, "outlet");
}

json payloadOf(const LateralTakeOffCatalogItem& item) {
    return json{
        {"lateral_diameter_mm", item.lateralDiameterMm},
        {"major_pipe_type", item.majorPipeType},
        {"min_submain_diameter_mm", item.minSubmainDiameterMm},
        {"minor_port", portToJson(item.minorPort)},
    };
}
void readPayload(const json& j, LateralTakeOffCatalogItem& item) {
    item.lateralDiameterMm = getOr<double>(j, "lateral_diameter_mm", 0.0);
    item.majorPipeType = getOr<std::string>(j, "major_pipe_type", "");
    item.minSubmainDiameterMm = getOr<double>(j, "min_submain_diameter_mm", 0.0);
    item.minorPort = parsePortField(j, "minor_port");
}

json payloadOf(const CouplerCatalogItem& item) {
    return json{
        {"major_port", portToJson(item.majorPort)},
        {"minor_port", portToJson(item.minorPort)},
    };
}
void readPayload(const json& j, CouplerCatalogItem& item) {
    item.majorPort = parsePortField(j, "major_port");
    item.minorPort = parsePortField(j, "minor_port");
}

json payloadOf(const ElbowCatalogItem& item) {
    return json{
        {"bend_angle_deg", item.bendAngleDeg},
        {"major_port", portToJson(item.majorPort)},
        {"minor_port", portToJson(item.minorPort)},
    };
}
void readPayload(const json& j, ElbowCatalogItem& item) {
    item.bendAngleDeg = getOr<double>(j, "bend_angle_deg", 90.0);
    item.majorPort = parsePortField(j, "major_port");
    item.minorPort = parsePortField(j, "minor_port");
}

json payloadOf(const TeeCatalogItem& item) {
    return json{
        {"major_port", portToJson(item.majorPort)},
        {"minor_port", portToJson(item.minorPort)},
    };
}
void readPayload(const json& j, TeeCatalogItem& item) {
    item.majorPort = parsePortField(j, "major_port");
    item.minorPort = parsePortField(j, "minor_port");
}

json payloadOf(const CrossCatalogItem& item) {
    return json{
        {"major_port", portToJson(item.majorPort)},
        {"minor_port", portToJson(item.minorPort)},
    };
}
void readPayload(const json& j, CrossCatalogItem& item) {
    item.majorPort = parsePortField(j, "major_port");
    item.minorPort = parsePortField(j, "minor_port");
}

json payloadOf(const WireCatalogItem& item) {
    return json{
        {"nominal_size", item.nominalSize},
        {"resistance", item.resistance},
        {"voltage_rating", item.voltageRating},
        {"wire_type", item.wireType},
    };
}
void readPayload(const json& j, WireCatalogItem& item) {
    item.nominalSize = getOr<double>(j, "nominal_size", 0.0);
    item.resistance = getOr<double>(j, "resistance", 0.0);
    item.voltageRating = getOr<double>(j, "voltage_rating", 0.0);
    item.wireType = getOr<std::string>(j, "wire_type", "");
}

json payloadOf(const ControllerCatalogItem& item) {
    return json{
        {"station_count", item.stationCount},
    };
}
void readPayload(const json& j, ControllerCatalogItem& item) {
    item.stationCount = getOr<int>(j, "station_count", 0);
}

json payloadOf(const LightCatalogItem& item) {
    return json{
        {"nominal_voltage_v", item.nominalVoltageV},
        {"rating_w", item.ratingW},
        {"volt_tolerance_above_pct", item.voltToleranceAbovePct},
        {"volt_tolerance_below_pct", item.voltToleranceBelowPct},
    };
}
void readPayload(const json& j, LightCatalogItem& item) {
    item.nominalVoltageV = getOr<double>(j, "nominal_voltage_v", 0.0);
    item.ratingW = getOr<double>(j, "rating_w", 0.0);
    item.voltToleranceAbovePct = getOr<double>(j, "volt_tolerance_above_pct", 0.0);
    item.voltToleranceBelowPct = getOr<double>(j, "volt_tolerance_below_pct", 0.0);
}

json payloadOf(const OtherElectricCatalogItem& item) {
    return json{
        {"rating_w", item.ratingW},
        {"voltage_v", item.voltageV},
    };
}
void readPayload(const json& j, OtherElectricCatalogItem& item) {
    item.ratingW = getOr<double>(j, "rating_w", 0.0);
    item.voltageV = getOr<double>(j, "voltage_v", 0.0);
}

json payloadOf(const MiscellaneousCatalogItem& item) {
    return json{
        {"size1_mm", item.size1Mm},
        {"size2_mm", item.size2Mm},
    };
}
void readPayload(const json& j, MiscellaneousCatalogItem& item) {
    item.size1Mm = getOr<double>(j, "size1_mm", 0.0);
    item.size2Mm = getOr<double>(j, "size2_mm", 0.0);
}

// ---------- Schema creation (docs/ARCHITECTURE.md Section 6) ----------

Status createSchemaV1(sqlite3* db) {
    static constexpr const char* kSchemaSql = R"sql(
CREATE TABLE IF NOT EXISTS schema_migrations (
    version INTEGER PRIMARY KEY,
    applied_at TEXT NOT NULL,
    description TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS catalog_meta (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS catalog_items (
    id TEXT PRIMARY KEY,
    group_name TEXT NOT NULL,
    description TEXT NOT NULL,
    warehouse_code TEXT NOT NULL,
    supplier_code TEXT NOT NULL,
    label TEXT NOT NULL,
    usage_code TEXT NOT NULL,
    wholesale_cost REAL NOT NULL,
    retail_price REAL NOT NULL,
    sort_order INTEGER NOT NULL,
    is_assembly INTEGER NOT NULL,
    visual_json TEXT NOT NULL,
    type_payload_json TEXT NOT NULL,
    base_unknown_json TEXT NOT NULL,
    item_unknown_json TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS assembly_members (
    parent_item_id TEXT NOT NULL,
    ordinal INTEGER NOT NULL,
    member_group TEXT NOT NULL,
    member_item_id TEXT NOT NULL,
    quantity REAL NOT NULL,
    pipe_length_unit TEXT,
    unknown_json TEXT NOT NULL,
    PRIMARY KEY (parent_item_id, ordinal)
);

CREATE TABLE IF NOT EXISTS pipe_fitting_matches (
    pipe_type TEXT PRIMARY KEY,
    gender TEXT NOT NULL,
    connection_type TEXT NOT NULL,
    fitting_type TEXT NOT NULL,
    max_angle_deg REAL NOT NULL,
    extra_allowance_pct REAL NOT NULL,
    rounding_m REAL NOT NULL,
    roll_length_m REAL NOT NULL,
    unknown_json TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS supplier_multipliers (
    supplier_code TEXT PRIMARY KEY,
    description TEXT NOT NULL,
    base_price TEXT NOT NULL,
    mult_a REAL NOT NULL,
    mult_b REAL NOT NULL,
    mult_b_enabled INTEGER NOT NULL,
    mult_c REAL NOT NULL,
    mult_c_enabled INTEGER NOT NULL,
    mult_d REAL NOT NULL,
    mult_d_enabled INTEGER NOT NULL,
    unknown_json TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS unknown_items (
    ordinal INTEGER PRIMARY KEY,
    raw_json TEXT NOT NULL
);
)sql";
    return execSql(db, kSchemaSql);
}

std::optional<std::uint32_t> parseStrictSchemaVersion(const std::string& raw) {
    if (raw.empty()) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (char ch : raw) {
        if (ch < '0' || ch > '9') {
            return std::nullopt;
        }
        value = value * 10u + static_cast<std::uint64_t>(ch - '0');
        if (value > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())) {
            return std::nullopt;
        }
    }
    return static_cast<std::uint32_t>(value);
}

Result<std::uint32_t> readSchemaVersion(sqlite3* db) {
    std::optional<std::uint32_t> migrationsVer;
    if (tableExists(db, "schema_migrations")) {
        SqliteStmt stmt;
        if (stmt.prepare(db, "SELECT MAX(version) FROM schema_migrations;") == SQLITE_OK) {
            const int rc = sqlite3_step(stmt.get());
            if (rc == SQLITE_ROW && sqlite3_column_type(stmt.get(), 0) != SQLITE_NULL) {
                const sqlite3_int64 ver = sqlite3_column_int64(stmt.get(), 0);
                if (ver < 0 ||
                    ver > static_cast<sqlite3_int64>(std::numeric_limits<std::uint32_t>::max())) {
                    return Result<std::uint32_t>::failure(
                        ErrorCode::UnsupportedSchemaVersion,
                        "Invalid catalog schema version: " + std::to_string(ver));
                }
                migrationsVer = static_cast<std::uint32_t>(ver);
            }
        }
    }

    std::optional<std::uint32_t> metaVer;
    if (tableExists(db, "catalog_meta")) {
        SqliteStmt stmt;
        if (stmt.prepare(db, "SELECT value FROM catalog_meta WHERE key='schema_version';") ==
            SQLITE_OK) {
            if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
                const std::string raw = colText(stmt.get(), 0);
                const auto parsed = parseStrictSchemaVersion(raw);
                if (!parsed.has_value()) {
                    return Result<std::uint32_t>::failure(
                        ErrorCode::ParseError,
                        "Invalid schema_version in catalog_meta: " + raw);
                }
                metaVer = *parsed;
            }
        }
    }

    if (migrationsVer.has_value() && metaVer.has_value() && *migrationsVer != *metaVer) {
        return Result<std::uint32_t>::failure(
            ErrorCode::ParseError,
            "Catalog schema_version mismatch between schema_migrations (" +
                std::to_string(*migrationsVer) + ") and catalog_meta (" +
                std::to_string(*metaVer) + ").");
    }

    if (migrationsVer.has_value()) {
        return Result<std::uint32_t>::success(*migrationsVer);
    }
    if (metaVer.has_value()) {
        return Result<std::uint32_t>::success(*metaVer);
    }

    return Result<std::uint32_t>::failure(
        ErrorCode::ParseError,
        "Database does not contain catalog schema_migrations or catalog_meta version.");
}

Status runMigrationsIfNeeded(sqlite3* /*db*/, std::uint32_t fromVersion) {
    if (fromVersion == 0 || fromVersion > kCurrentCatalogSchemaVersion) {
        return Status::failure(
            ErrorCode::UnsupportedSchemaVersion,
            "Unsupported catalog schema version: " + std::to_string(fromVersion) +
                " (supported max: " + std::to_string(kCurrentCatalogSchemaVersion) + ").");
    }
    // Future migrations (v1 -> v2, etc.) plug in here.
    return Status::success();
}

// Payload keys this version does not know are kept in item.unknown (merged with the
// separate item_unknown_json column) so that a load/save cycle does not drop them.
template <typename ItemT>
void capturePayloadUnknown(const json& payload, ItemT& item) {
    if (!payload.is_object()) {
        return;
    }
    const json known = payloadOf(item);
    json extra = json::object();
    if (!item.unknown.extraJson.empty()) {
        json existing = json::parse(item.unknown.extraJson, nullptr, false);
        if (existing.is_object()) {
            extra = std::move(existing);
        }
    }
    bool changed = false;
    for (auto it = payload.begin(); it != payload.end(); ++it) {
        if (!known.contains(it.key()) && !extra.contains(it.key())) {
            extra[it.key()] = it.value();
            changed = true;
        }
    }
    if (changed) {
        item.unknown.extraJson = extra.dump();
    }
}

// ---------- Repository implementation ----------

class SqliteCatalogRepository final : public ICatalogRepository {
public:
    Status saveToFile(const CatalogSnapshot& catalog,
                      const std::filesystem::path& filePath,
                      const CatalogSaveOptions& options) const override {
        std::error_code ec;
        if (std::filesystem::exists(filePath, ec) && isFileReadOnly(filePath)) {
            return Status::failure(
                ErrorCode::ReadOnlyFile,
                "Cannot save catalog: target file is read-only: " + pathToUtf8(filePath));
        }

        if (options.validateBeforeSave) {
            auto validator = createProjectValidator();
            auto report = validator->validateCatalog(catalog);
            if (report.hasErrors()) {
                return Status::failure(ErrorCode::ValidationFailed,
                                       "Catalog validation failed before save.",
                                       std::move(report.diagnostics));
            }
        }

        const auto parent = filePath.parent_path();
        if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
            std::filesystem::create_directories(parent, ec);
            if (ec) {
                return Status::failure(
                    ErrorCode::IoError,
                    "Failed to create directory '" + pathToUtf8(parent) + "': " + ec.message());
            }
        }

        const std::filesystem::path tmpPath = makeUniqueTempPath(filePath);
        Status writeStatus = writeDatabaseToPath(catalog, tmpPath);
        if (!writeStatus.ok()) {
            std::error_code rmEc;
            std::filesystem::remove(tmpPath, rmEc);
            return writeStatus;
        }

        std::filesystem::rename(tmpPath, filePath, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(tmpPath, rmEc);
            return Status::failure(
                ErrorCode::IoError,
                "Failed to replace catalog file '" + pathToUtf8(filePath) + "': " + ec.message());
        }
        return Status::success();
    }

    Result<CatalogSnapshot> loadFromFile(
        const std::filesystem::path& filePath,
        const CatalogLoadOptions& options) const override {
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec)) {
            return Result<CatalogSnapshot>::failure(
                ErrorCode::FileNotFound,
                "Catalog file not found: " + pathToUtf8(filePath));
        }

        if (isFileReadOnly(filePath) && !options.allowReadOnlyOpen) {
            return Result<CatalogSnapshot>::failure(
                ErrorCode::ReadOnlyFile,
                "Catalog file is read-only: " + pathToUtf8(filePath));
        }

        SqliteDb db;
        if (db.open(filePath, SQLITE_OPEN_READONLY) != SQLITE_OK) {
            return Result<CatalogSnapshot>::failure(
                ErrorCode::ParseError,
                "Failed to open SQLite catalog: " + db.lastError());
        }

        auto verRes = readSchemaVersion(db.get());
        if (!verRes.ok()) {
            return Result<CatalogSnapshot>::failure(verRes.error, verRes.message);
        }

        auto migStatus = runMigrationsIfNeeded(db.get(), *verRes.value);
        if (!migStatus.ok()) {
            return Result<CatalogSnapshot>::failure(migStatus.error, migStatus.message);
        }

        // Verify all required v1 catalog tables exist so truncated/incomplete
        // databases fail cleanly instead of silently loading as empty catalogs.
        static constexpr const char* kRequiredTables[] = {
            "catalog_meta",
            "catalog_items",
            "assembly_members",
            "pipe_fitting_matches",
            "supplier_multipliers",
            "unknown_items",
        };
        for (const char* tbl : kRequiredTables) {
            if (!tableExists(db.get(), tbl)) {
                return Result<CatalogSnapshot>::failure(
                    ErrorCode::ParseError,
                    std::string("Catalog database is missing required table: ") + tbl);
            }
        }

        try {
            CatalogSnapshot catalog;

            // catalog_meta
            if (tableExists(db.get(), "catalog_meta")) {
                SqliteStmt stmt;
                if (stmt.prepare(db.get(), "SELECT key, value FROM catalog_meta;") !=
                    SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read catalog_meta: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    const std::string key = colText(stmt.get(), 0);
                    const std::string value = (key == "unknown_json") ? colJsonText(stmt.get(), 1)
                                                                       : colText(stmt.get(), 1);
                    if (key == "working_catalog_path") {
                        catalog.workingCatalogPath = value;
                    } else if (key == "working_catalog_timestamp_iso") {
                        catalog.workingCatalogTimestampIso = value;
                    } else if (key == "unknown_json") {
                        catalog.unknown.extraJson = value;
                    }
                }
            }

            // assembly_members (load first, grouped by parent_item_id)
            std::unordered_map<CatalogItemId, std::vector<AssemblyMember>> membersByParent;
            if (tableExists(db.get(), "assembly_members")) {
                SqliteStmt stmt;
                if (stmt.prepare(
                        db.get(),
                        "SELECT parent_item_id, member_group, member_item_id, quantity, "
                        "pipe_length_unit, unknown_json FROM assembly_members "
                        "ORDER BY parent_item_id, ordinal;") != SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read assembly_members: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    const std::string parentId = colText(stmt.get(), 0);
                    AssemblyMember am;
                    const std::string grpStr = colText(stmt.get(), 1);
                    am.group = parseGroup(grpStr).value_or(CatalogGroup::Miscellaneous);
                    am.itemId = colText(stmt.get(), 2);
                    am.quantity = sqlite3_column_double(stmt.get(), 3);
                    if (auto unitStr = colOptText(stmt.get(), 4);
                        unitStr.has_value() && !unitStr->empty()) {
                        am.pipeLengthUnit = parseLengthUnit(*unitStr);
                    }
                    am.unknown.extraJson = colJsonText(stmt.get(), 5);
                    membersByParent[parentId].push_back(std::move(am));
                }
            }

            // catalog_items
            if (tableExists(db.get(), "catalog_items")) {
                SqliteStmt stmt;
                if (stmt.prepare(
                        db.get(),
                        "SELECT id, group_name, description, warehouse_code, supplier_code, "
                        "label, usage_code, wholesale_cost, retail_price, sort_order, "
                        "is_assembly, visual_json, type_payload_json, base_unknown_json, "
                        "item_unknown_json FROM catalog_items ORDER BY sort_order, id;") !=
                    SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read catalog_items: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    CatalogItemBase base;
                    base.id = colText(stmt.get(), 0);
                    const std::string groupName = colText(stmt.get(), 1);
                    base.description = colText(stmt.get(), 2);
                    base.warehouseCode = colText(stmt.get(), 3);
                    base.supplierCode = colText(stmt.get(), 4);
                    base.label = colText(stmt.get(), 5);
                    base.usageCode = colText(stmt.get(), 6);
                    base.wholesaleCost = sqlite3_column_double(stmt.get(), 7);
                    base.retailPrice = sqlite3_column_double(stmt.get(), 8);
                    base.sortOrder = sqlite3_column_int(stmt.get(), 9);
                    base.isAssembly = sqlite3_column_int(stmt.get(), 10) != 0;
                    const std::string visualRaw = colJsonText(stmt.get(), 11);
                    const std::string payloadRaw = colJsonText(stmt.get(), 12);
                    base.unknown.extraJson = colJsonText(stmt.get(), 13);
                    UnknownData itemUnknown;
                    itemUnknown.extraJson = colJsonText(stmt.get(), 14);

                    if (auto mit = membersByParent.find(base.id);
                        mit != membersByParent.end()) {
                        base.assemblyMembers = std::move(mit->second);
                    }

                    const json payload = payloadRaw.empty() ? json::object()
                                                            : json::parse(payloadRaw);
                    const auto groupOpt = parseGroup(groupName);
                    if (!groupOpt.has_value()) {
                        // Unknown group (written by a newer version): keep the complete row
                        // so that a save round-trips it without loss.
                        json rawUnknown = {
                            {"group_name", groupName},
                            {"id", base.id},
                            {"description", base.description},
                            {"warehouse_code", base.warehouseCode},
                            {"supplier_code", base.supplierCode},
                            {"label", base.label},
                            {"usage_code", base.usageCode},
                            {"wholesale_cost", base.wholesaleCost},
                            {"retail_price", base.retailPrice},
                            {"sort_order", base.sortOrder},
                            {"is_assembly", base.isAssembly},
                            {"visual", visualRaw.empty() ? json::object()
                                                         : json::parse(visualRaw)},
                            {"type_payload", payload},
                            {"base_unknown_json", base.unknown.extraJson},
                            {"item_unknown_json", itemUnknown.extraJson},
                        };
                        json members = json::array();
                        for (const auto& am : base.assemblyMembers) {
                            json m = {{"group", groupToString(am.group)},
                                      {"item_id", am.itemId},
                                      {"quantity", am.quantity},
                                      {"unknown_json", am.unknown.extraJson}};
                            if (am.pipeLengthUnit.has_value()) {
                                m["pipe_length_unit"] = lengthUnitToString(*am.pipeLengthUnit);
                            }
                            members.push_back(std::move(m));
                        }
                        rawUnknown["assembly_members"] = std::move(members);
                        catalog.unknownItemsJson.push_back(rawUnknown.dump());
                        continue;
                    }
                    base.visual = parseVisual(visualRaw);

                    auto assignItem = [&](auto& vec) {
                        using ItemT = typename std::decay_t<decltype(vec)>::value_type;
                        ItemT item;
                        item.base = std::move(base);
                        readPayload(payload, item);
                        item.unknown = std::move(itemUnknown);
                        capturePayloadUnknown(payload, item);
                        vec.push_back(std::move(item));
                    };

                    switch (*groupOpt) {
                        case CatalogGroup::Pipes: assignItem(catalog.pipes); break;
                        case CatalogGroup::Tapes: assignItem(catalog.tapes); break;
                        case CatalogGroup::Valves: assignItem(catalog.valves); break;
                        case CatalogGroup::OtherHydraulics:
                            assignItem(catalog.otherHydraulics);
                            break;
                        case CatalogGroup::Pumps: assignItem(catalog.pumps); break;
                        case CatalogGroup::Outlets: assignItem(catalog.outlets); break;
                        case CatalogGroup::Nozzles: assignItem(catalog.nozzles); break;
                        case CatalogGroup::OutletConnectors:
                            assignItem(catalog.outletConnectors);
                            break;
                        case CatalogGroup::LateralTakeOffs:
                            assignItem(catalog.lateralTakeOffs);
                            break;
                        case CatalogGroup::Couplers: assignItem(catalog.couplers); break;
                        case CatalogGroup::Elbows: assignItem(catalog.elbows); break;
                        case CatalogGroup::Tees: assignItem(catalog.tees); break;
                        case CatalogGroup::Crosses: assignItem(catalog.crosses); break;
                        case CatalogGroup::Wires: assignItem(catalog.wires); break;
                        case CatalogGroup::Controllers:
                            assignItem(catalog.controllers);
                            break;
                        case CatalogGroup::Lights: assignItem(catalog.lights); break;
                        case CatalogGroup::OtherElectrics:
                            assignItem(catalog.otherElectrics);
                            break;
                        case CatalogGroup::Miscellaneous:
                            assignItem(catalog.miscellaneous);
                            break;
                    }
                }
            }

            // pipe_fitting_matches
            if (tableExists(db.get(), "pipe_fitting_matches")) {
                SqliteStmt stmt;
                if (stmt.prepare(
                        db.get(),
                        "SELECT pipe_type, gender, connection_type, fitting_type, "
                        "max_angle_deg, extra_allowance_pct, rounding_m, roll_length_m, "
                        "unknown_json FROM pipe_fitting_matches ORDER BY pipe_type;") !=
                    SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read pipe_fitting_matches: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    PipeFittingMatchEntry entry;
                    entry.pipeType = colText(stmt.get(), 0);
                    {
                        // Missing/empty gender defaults to "none" (ARCHITECTURE.md 4.4, as persistence).
                        const std::string g = colText(stmt.get(), 1);
                        entry.gender = g.empty() ? ConnectionGender::None : parseGender(g);
                    }
                    entry.connectionType = colText(stmt.get(), 2);
                    entry.fittingType = colText(stmt.get(), 3);
                    entry.maxAngleDeg = sqlite3_column_double(stmt.get(), 4);
                    entry.extraAllowancePct = sqlite3_column_double(stmt.get(), 5);
                    entry.roundingM = sqlite3_column_double(stmt.get(), 6);
                    entry.rollLengthM = sqlite3_column_double(stmt.get(), 7);
                    entry.unknown.extraJson = colJsonText(stmt.get(), 8);
                    catalog.pipeFittingMatches.push_back(std::move(entry));
                }
            }

            // supplier_multipliers
            if (tableExists(db.get(), "supplier_multipliers")) {
                SqliteStmt stmt;
                if (stmt.prepare(
                        db.get(),
                        "SELECT supplier_code, description, base_price, mult_a, mult_b, "
                        "mult_b_enabled, mult_c, mult_c_enabled, mult_d, mult_d_enabled, "
                        "unknown_json FROM supplier_multipliers "
                        "ORDER BY supplier_code;") != SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read supplier_multipliers: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    SupplierMultiplierEntry entry;
                    entry.supplierCode = colText(stmt.get(), 0);
                    entry.description = colText(stmt.get(), 1);
                    entry.basePrice = parseBasePrice(colText(stmt.get(), 2));
                    entry.multiplierA = sqlite3_column_double(stmt.get(), 3);
                    entry.multiplierB = sqlite3_column_double(stmt.get(), 4);
                    entry.multiplierBEnabled = sqlite3_column_int(stmt.get(), 5) != 0;
                    entry.multiplierC = sqlite3_column_double(stmt.get(), 6);
                    entry.multiplierCEnabled = sqlite3_column_int(stmt.get(), 7) != 0;
                    entry.multiplierD = sqlite3_column_double(stmt.get(), 8);
                    entry.multiplierDEnabled = sqlite3_column_int(stmt.get(), 9) != 0;
                    entry.unknown.extraJson = colJsonText(stmt.get(), 10);
                    catalog.supplierMultipliers.push_back(std::move(entry));
                }
            }

            // unknown_items
            if (tableExists(db.get(), "unknown_items")) {
                SqliteStmt stmt;
                if (stmt.prepare(db.get(),
                                 "SELECT raw_json FROM unknown_items ORDER BY ordinal;") !=
                    SQLITE_OK) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ParseError,
                        "Failed to read unknown_items: " + db.lastError());
                }
                while (stepRow(stmt.get(), db.get())) {
                    catalog.unknownItemsJson.push_back(colJsonText(stmt.get(), 0));
                }
            }

            std::vector<Diagnostic> diags;
            if (options.validateOnLoad) {
                auto validator = createProjectValidator();
                auto report = validator->validateCatalog(catalog);
                if (report.hasErrors()) {
                    return Result<CatalogSnapshot>::failure(
                        ErrorCode::ValidationFailed,
                        "Catalog validation failed on load.",
                        std::move(report.diagnostics));
                }
                diags = std::move(report.diagnostics);
            }

            return Result<CatalogSnapshot>::success(std::move(catalog), std::move(diags));
        } catch (const std::exception& ex) {
            return Result<CatalogSnapshot>::failure(
                ErrorCode::ParseError,
                std::string("Failed to deserialize SQLite catalog: ") + ex.what());
        }
    }

    Result<std::uint32_t> schemaVersionOfFile(
        const std::filesystem::path& filePath) const override {
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec)) {
            return Result<std::uint32_t>::failure(
                ErrorCode::FileNotFound,
                "Catalog file not found: " + pathToUtf8(filePath));
        }

        SqliteDb db;
        if (db.open(filePath, SQLITE_OPEN_READONLY) != SQLITE_OK) {
            return Result<std::uint32_t>::failure(
                ErrorCode::ParseError,
                "Failed to open SQLite catalog: " + db.lastError());
        }

        return readSchemaVersion(db.get());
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

private:
    Status writeDatabaseToPath(const CatalogSnapshot& catalog,
                               const std::filesystem::path& path) const {
        SqliteDb db;
        if (db.open(path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE) != SQLITE_OK) {
            return Status::failure(
                ErrorCode::IoError,
                "Failed to create temporary SQLite catalog: " + db.lastError());
        }

        auto st = createSchemaV1(db.get());
        if (!st.ok()) {
            return st;
        }

        st = execSql(db.get(), "BEGIN IMMEDIATE TRANSACTION;");
        if (!st.ok()) {
            return st;
        }

        auto rollbackAndFail = [&](ErrorCode code, std::string msg) -> Status {
            execSql(db.get(), "ROLLBACK;");
            return Status::failure(code, std::move(msg));
        };

        // schema_migrations
        {
            SqliteStmt stmt;
            if (stmt.prepare(db.get(),
                             "INSERT INTO schema_migrations(version, applied_at, description) "
                             "VALUES(?1, ?2, ?3);") != SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
            sqlite3_bind_int64(stmt.get(), 1, static_cast<sqlite3_int64>(kCurrentCatalogSchemaVersion));
            bindText(stmt.get(), 2, utcNowIso8601());
            bindText(stmt.get(), 3, "Initial M2 catalog schema v1");
            if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
        }

        // catalog_meta
        {
            SqliteStmt stmt;
            if (stmt.prepare(db.get(),
                             "INSERT INTO catalog_meta(key, value) VALUES(?1, ?2);") !=
                SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
            auto putMeta = [&](const std::string& k, const std::string& v) -> Status {
                stmt.reset();
                bindText(stmt.get(), 1, k);
                bindText(stmt.get(), 2, v);
                if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
                    return Status::failure(ErrorCode::IoError, db.lastError());
                }
                return Status::success();
            };
            if (auto r = putMeta("schema_version",
                                 std::to_string(kCurrentCatalogSchemaVersion));
                !r.ok()) {
                return rollbackAndFail(r.error, r.message);
            }
            if (auto r = putMeta("working_catalog_path", catalog.workingCatalogPath);
                !r.ok()) {
                return rollbackAndFail(r.error, r.message);
            }
            if (auto r = putMeta("working_catalog_timestamp_iso",
                                 catalog.workingCatalogTimestampIso);
                !r.ok()) {
                return rollbackAndFail(r.error, r.message);
            }
            if (auto r = putMeta("unknown_json", catalog.unknown.extraJson); !r.ok()) {
                return rollbackAndFail(r.error, r.message);
            }
        }

        // catalog_items + assembly_members
        {
            SqliteStmt itemStmt;
            if (itemStmt.prepare(
                    db.get(),
                    "INSERT INTO catalog_items(id, group_name, description, warehouse_code, "
                    "supplier_code, label, usage_code, wholesale_cost, retail_price, "
                    "sort_order, is_assembly, visual_json, type_payload_json, "
                    "base_unknown_json, item_unknown_json) "
                    "VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15);") !=
                SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }

            SqliteStmt memberStmt;
            if (memberStmt.prepare(
                    db.get(),
                    "INSERT INTO assembly_members(parent_item_id, ordinal, member_group, "
                    "member_item_id, quantity, pipe_length_unit, unknown_json) "
                    "VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7);") != SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }

            auto insertGroup = [&](CatalogGroup group, const auto& items) -> Status {
                const std::string grpName = groupToString(group);
                for (const auto& item : items) {
                    itemStmt.reset();
                    bindText(itemStmt.get(), 1, item.base.id);
                    bindText(itemStmt.get(), 2, grpName);
                    bindText(itemStmt.get(), 3, item.base.description);
                    bindText(itemStmt.get(), 4, item.base.warehouseCode);
                    bindText(itemStmt.get(), 5, item.base.supplierCode);
                    bindText(itemStmt.get(), 6, item.base.label);
                    bindText(itemStmt.get(), 7, item.base.usageCode);
                    sqlite3_bind_double(itemStmt.get(), 8, item.base.wholesaleCost);
                    sqlite3_bind_double(itemStmt.get(), 9, item.base.retailPrice);
                    sqlite3_bind_int(itemStmt.get(), 10, item.base.sortOrder);
                    sqlite3_bind_int(itemStmt.get(), 11, item.base.isAssembly ? 1 : 0);
                    bindText(itemStmt.get(), 12, visualToJson(item.base.visual).dump());
                    json payloadJson = payloadOf(item);
                    mergeUnknownInto(payloadJson, item.unknown);
                    bindText(itemStmt.get(), 13, payloadJson.dump());
                    bindText(itemStmt.get(), 14, item.base.unknown.extraJson);
                    bindText(itemStmt.get(), 15, item.unknown.extraJson);

                    const int rc = sqlite3_step(itemStmt.get());
                    if (rc != SQLITE_DONE) {
                        const ErrorCode errCode =
                            (rc == SQLITE_CONSTRAINT ||
                             sqlite3_errcode(db.get()) == SQLITE_CONSTRAINT)
                                ? ErrorCode::DuplicateId
                                : ErrorCode::IoError;
                        return Status::failure(errCode,
                                               "Failed to insert catalog item '" +
                                                   item.base.id + "': " + db.lastError());
                    }

                    for (std::size_t idx = 0; idx < item.base.assemblyMembers.size(); ++idx) {
                        const auto& am = item.base.assemblyMembers[idx];
                        memberStmt.reset();
                        bindText(memberStmt.get(), 1, item.base.id);
                        sqlite3_bind_int64(memberStmt.get(), 2,
                                           static_cast<sqlite3_int64>(idx));
                        bindText(memberStmt.get(), 3, groupToString(am.group));
                        bindText(memberStmt.get(), 4, am.itemId);
                        sqlite3_bind_double(memberStmt.get(), 5, am.quantity);
                        std::optional<std::string> unitOpt;
                        if (am.pipeLengthUnit.has_value()) {
                            unitOpt = lengthUnitToString(*am.pipeLengthUnit);
                        }
                        bindOptText(memberStmt.get(), 6, unitOpt);
                        bindText(memberStmt.get(), 7, am.unknown.extraJson);
                        if (sqlite3_step(memberStmt.get()) != SQLITE_DONE) {
                            return Status::failure(ErrorCode::IoError,
                                                   "Failed to insert assembly member for '" +
                                                       item.base.id + "': " + db.lastError());
                        }
                    }
                }
                return Status::success();
            };

            auto check = [&](Status s) -> bool {
                if (!s.ok()) {
                    st = std::move(s);
                    return false;
                }
                return true;
            };

            if (!check(insertGroup(CatalogGroup::Pipes, catalog.pipes)) ||
                !check(insertGroup(CatalogGroup::Tapes, catalog.tapes)) ||
                !check(insertGroup(CatalogGroup::Valves, catalog.valves)) ||
                !check(insertGroup(CatalogGroup::OtherHydraulics, catalog.otherHydraulics)) ||
                !check(insertGroup(CatalogGroup::Pumps, catalog.pumps)) ||
                !check(insertGroup(CatalogGroup::Outlets, catalog.outlets)) ||
                !check(insertGroup(CatalogGroup::Nozzles, catalog.nozzles)) ||
                !check(insertGroup(CatalogGroup::OutletConnectors, catalog.outletConnectors)) ||
                !check(insertGroup(CatalogGroup::LateralTakeOffs, catalog.lateralTakeOffs)) ||
                !check(insertGroup(CatalogGroup::Couplers, catalog.couplers)) ||
                !check(insertGroup(CatalogGroup::Elbows, catalog.elbows)) ||
                !check(insertGroup(CatalogGroup::Tees, catalog.tees)) ||
                !check(insertGroup(CatalogGroup::Crosses, catalog.crosses)) ||
                !check(insertGroup(CatalogGroup::Wires, catalog.wires)) ||
                !check(insertGroup(CatalogGroup::Controllers, catalog.controllers)) ||
                !check(insertGroup(CatalogGroup::Lights, catalog.lights)) ||
                !check(insertGroup(CatalogGroup::OtherElectrics, catalog.otherElectrics)) ||
                !check(insertGroup(CatalogGroup::Miscellaneous, catalog.miscellaneous))) {
                return rollbackAndFail(st.error, st.message);
            }
        }

        // pipe_fitting_matches
        {
            SqliteStmt stmt;
            if (stmt.prepare(
                    db.get(),
                    "INSERT INTO pipe_fitting_matches(pipe_type, gender, connection_type, "
                    "fitting_type, max_angle_deg, extra_allowance_pct, rounding_m, "
                    "roll_length_m, unknown_json) "
                    "VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9);") != SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
            for (const auto& e : catalog.pipeFittingMatches) {
                stmt.reset();
                bindText(stmt.get(), 1, e.pipeType);
                bindText(stmt.get(), 2, genderToString(e.gender));
                bindText(stmt.get(), 3, e.connectionType);
                bindText(stmt.get(), 4, e.fittingType);
                sqlite3_bind_double(stmt.get(), 5, e.maxAngleDeg);
                sqlite3_bind_double(stmt.get(), 6, e.extraAllowancePct);
                sqlite3_bind_double(stmt.get(), 7, e.roundingM);
                sqlite3_bind_double(stmt.get(), 8, e.rollLengthM);
                bindText(stmt.get(), 9, e.unknown.extraJson);
                const int rc = sqlite3_step(stmt.get());
                if (rc != SQLITE_DONE) {
                    const ErrorCode errCode =
                        (rc == SQLITE_CONSTRAINT ||
                         sqlite3_errcode(db.get()) == SQLITE_CONSTRAINT)
                            ? ErrorCode::DuplicateId
                            : ErrorCode::IoError;
                    return rollbackAndFail(errCode,
                                           "Failed to insert pipe_fitting_match '" +
                                               e.pipeType + "': " + db.lastError());
                }
            }
        }

        // supplier_multipliers
        {
            SqliteStmt stmt;
            if (stmt.prepare(
                    db.get(),
                    "INSERT INTO supplier_multipliers(supplier_code, description, "
                    "base_price, mult_a, mult_b, mult_b_enabled, mult_c, mult_c_enabled, "
                    "mult_d, mult_d_enabled, unknown_json) "
                    "VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);") != SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
            for (const auto& e : catalog.supplierMultipliers) {
                stmt.reset();
                bindText(stmt.get(), 1, e.supplierCode);
                bindText(stmt.get(), 2, e.description);
                bindText(stmt.get(), 3, basePriceToString(e.basePrice));
                sqlite3_bind_double(stmt.get(), 4, e.multiplierA);
                sqlite3_bind_double(stmt.get(), 5, e.multiplierB);
                sqlite3_bind_int(stmt.get(), 6, e.multiplierBEnabled ? 1 : 0);
                sqlite3_bind_double(stmt.get(), 7, e.multiplierC);
                sqlite3_bind_int(stmt.get(), 8, e.multiplierCEnabled ? 1 : 0);
                sqlite3_bind_double(stmt.get(), 9, e.multiplierD);
                sqlite3_bind_int(stmt.get(), 10, e.multiplierDEnabled ? 1 : 0);
                bindText(stmt.get(), 11, e.unknown.extraJson);
                const int rc = sqlite3_step(stmt.get());
                if (rc != SQLITE_DONE) {
                    const ErrorCode errCode =
                        (rc == SQLITE_CONSTRAINT ||
                         sqlite3_errcode(db.get()) == SQLITE_CONSTRAINT)
                            ? ErrorCode::DuplicateId
                            : ErrorCode::IoError;
                    return rollbackAndFail(errCode,
                                           "Failed to insert supplier_multiplier '" +
                                               e.supplierCode + "': " + db.lastError());
                }
            }
        }

        // unknown_items
        {
            SqliteStmt stmt;
            if (stmt.prepare(db.get(),
                             "INSERT INTO unknown_items(ordinal, raw_json) VALUES(?1, ?2);") !=
                SQLITE_OK) {
                return rollbackAndFail(ErrorCode::IoError, db.lastError());
            }
            for (std::size_t idx = 0; idx < catalog.unknownItemsJson.size(); ++idx) {
                stmt.reset();
                sqlite3_bind_int64(stmt.get(), 1, static_cast<sqlite3_int64>(idx));
                bindText(stmt.get(), 2, catalog.unknownItemsJson[idx]);
                if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
                    return rollbackAndFail(ErrorCode::IoError, db.lastError());
                }
            }
        }

        st = execSql(db.get(), "COMMIT;");
        if (!st.ok()) {
            return rollbackAndFail(st.error, st.message);
        }
        return Status::success();
    }
};

}  // namespace

std::unique_ptr<ICatalogRepository> createCatalogRepository() {
    return std::make_unique<SqliteCatalogRepository>();
}

}  // namespace irrigation::core
