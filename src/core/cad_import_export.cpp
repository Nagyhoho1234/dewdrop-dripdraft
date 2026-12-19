// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/cad_import_export.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "elevation_resolver.hpp"
#include "utf8_text.hpp"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#ifdef DLL_EXPORT
#undef DLL_EXPORT
#endif
#if __has_include(<libredwg/dwg.h>)
#include <libredwg/dwg.h>
#include <libredwg/dwg_api.h>
#else
#include <dwg.h>
#include <dwg_api.h>
#endif
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace irrigation::core {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

std::string toLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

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

std::string trimNullAndSpace(const char* data, std::size_t len) {
    std::size_t actualLen = 0;
    while (actualLen < len && data[actualLen] != '\0') {
        ++actualLen;
    }
    return trimAscii(std::string_view(data, actualLen));
}

bool parseDoubleStrict(std::string_view sv, double& outVal) {
    const std::string t = trimAscii(sv);
    if (t.empty()) {
        return false;
    }
    const char* begin = t.data();
    const char* end = t.data() + t.size();
    // std::from_chars does not accept a leading '+'; strip it if present.
    if (*begin == '+') {
        ++begin;
        if (begin == end) {
            return false;
        }
    }
    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(begin, end, v, std::chars_format::general);
    if (ec != std::errc{} || ptr != end || !std::isfinite(v)) {
        return false;
    }
    outVal = v;
    return true;
}

bool parseIntStrict(std::string_view sv, int& outVal) {
    const std::string t = trimAscii(sv);
    if (t.empty()) {
        return false;
    }
    const char* begin = t.data();
    const char* end = t.data() + t.size();
    if (*begin == '+') {
        ++begin;
        if (begin == end) {
            return false;
        }
    }
    long v = 0;
    const auto [ptr, ec] = std::from_chars(begin, end, v, 10);
    if (ec != std::errc{} || ptr != end ||
        v < static_cast<long>(std::numeric_limits<int>::min()) ||
        v > static_cast<long>(std::numeric_limits<int>::max())) {
        return false;
    }
    outVal = static_cast<int>(v);
    return true;
}

std::string formatCoord(double v) {
    if (!std::isfinite(v)) {
        return "0";
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(10) << v;
    return oss.str();
}

std::string formatDxfReal(double v) {
    if (!std::isfinite(v)) {
        return "0.0";
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(6) << v;
    std::string s = oss.str();
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
        while (s.size() > dot + 2 && s.back() == '0') {
            s.pop_back();
        }
    }
    return s;
}

ColorRgba aciToColor(int aci, const std::map<int, ColorRgba>& colorMap) {
    if (auto it = colorMap.find(aci); it != colorMap.end()) {
        return it->second;
    }
    switch (aci) {
        case 1: return ColorRgba{255, 0, 0, 255};
        case 2: return ColorRgba{255, 255, 0, 255};
        case 3: return ColorRgba{0, 255, 0, 255};
        case 4: return ColorRgba{0, 255, 255, 255};
        case 5: return ColorRgba{0, 0, 255, 255};
        case 6: return ColorRgba{255, 0, 255, 255};
        case 7: return ColorRgba{0, 0, 0, 255};
        case 8: return ColorRgba{128, 128, 128, 255};
        case 9: return ColorRgba{192, 192, 192, 255};
        default: return ColorRgba{0, 0, 0, 255};
    }
}

int colorToAci(const ColorRgba& c) {
    struct Entry {
        int aci;
        ColorRgba rgb;
    };
    static constexpr std::array<Entry, 9> kTable{{
        {1, {255, 0, 0, 255}},
        {2, {255, 255, 0, 255}},
        {3, {0, 255, 0, 255}},
        {4, {0, 255, 255, 255}},
        {5, {0, 0, 255, 255}},
        {6, {255, 0, 255, 255}},
        {7, {0, 0, 0, 255}},
        {8, {128, 128, 128, 255}},
        {9, {192, 192, 192, 255}},
    }};
    int bestAci = 7;
    int bestDist = std::numeric_limits<int>::max();
    for (const auto& e : kTable) {
        const int dr = static_cast<int>(c.r) - static_cast<int>(e.rgb.r);
        const int dg = static_cast<int>(c.g) - static_cast<int>(e.rgb.g);
        const int db = static_cast<int>(c.b) - static_cast<int>(e.rgb.b);
        const int d = dr * dr + dg * dg + db * db;
        if (d < bestDist) {
            bestDist = d;
            bestAci = e.aci;
        }
    }
    return bestAci;
}

// Truncates to at most maxBytes without splitting a multi-byte UTF-8 sequence.
std::string truncateUtf8Bytes(const std::string& s, std::size_t maxBytes) {
    if (s.size() <= maxBytes) {
        return s;
    }
    std::size_t i = 0;
    while (i < s.size()) {
        const std::size_t n = utf8::validSequenceLength(s, i);
        const std::size_t step = n == 0 ? 1 : n;
        if (i + step > maxBytes) {
            break;
        }
        i += step;
    }
    return s.substr(0, i);
}

std::string ensureLayer(Project& project,
                        const std::string& requestedName,
                        const std::string& fallbackName,
                        EntityType type) {
    std::string layerName = utf8::sanitizeUtf8(trimAscii(requestedName));
    if (layerName.empty()) {
        layerName = utf8::sanitizeUtf8(trimAscii(fallbackName));
    }
    if (layerName.empty()) {
        layerName = defaultLayerForEntityType(type);
    }
    for (const auto& l : project.layers) {
        if (l.name == layerName) {
            return layerName;
        }
    }
    Layer newLayer;
    newLayer.name = layerName;
    newLayer.isBuiltIn = isBuiltInLayerName(layerName);
    newLayer.show = true;
    newLayer.print = true;
    project.layers.push_back(std::move(newLayer));
    return layerName;
}

std::unordered_set<std::string> buildVisibleLayerSet(const Project& project) {
    std::unordered_set<std::string> visible;
    for (const auto& l : project.layers) {
        if (l.show) {
            visible.insert(l.name);
        }
    }
    return visible;
}

bool isLayerExportable(const Project& project,
                       const std::unordered_set<std::string>& visibleSet,
                       const std::string& layerName,
                       bool visibleLayersOnly) {
    if (!visibleLayersOnly) {
        return true;
    }
    if (visibleSet.contains(layerName)) {
        return true;
    }
    // If the layer is not registered in project.layers, treat as visible.
    for (const auto& l : project.layers) {
        if (l.name == layerName) {
            return l.show;
        }
    }
    return true;
}

bool isFileReadOnlyOnDisk(const std::filesystem::path& filePath) {
    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec) || ec) {
        return false;
    }
    const auto status = std::filesystem::status(filePath, ec);
    if (ec) {
        return false;
    }
    const auto writeBits = std::filesystem::perms::owner_write |
                           std::filesystem::perms::group_write |
                           std::filesystem::perms::others_write;
    return (status.permissions() & writeBits) == std::filesystem::perms::none;
}

std::atomic<std::uint64_t> g_tempCounter{0};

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
    if (targetPath.empty()) {
        return Status::failure(ErrorCode::InvalidArgument, "Target file path is empty.");
    }
    if (isFileReadOnlyOnDisk(targetPath)) {
        return Status::failure(ErrorCode::ReadOnlyFile,
                               "Target file is read-only: " + utf8::pathToUtf8(targetPath));
    }
    std::error_code ec;
    if (targetPath.has_parent_path()) {
        std::filesystem::create_directories(targetPath.parent_path(), ec);
        if (ec) {
            return Status::failure(ErrorCode::IoError,
                                   "Failed to create parent directory: " + ec.message());
        }
    }
    const std::uint64_t id = g_tempCounter.fetch_add(1, std::memory_order_relaxed);
    std::filesystem::path tmpPath = targetPath;
    tmpPath += ".tmp." + std::to_string(id);

    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return Status::failure(ErrorCode::IoError,
                                   "Failed to open temporary file for write: " + utf8::pathToUtf8(tmpPath));
        }
        ofs.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            std::filesystem::remove(tmpPath, ec);
            return Status::failure(ErrorCode::IoError,
                                   "Failed while writing temporary file: " + utf8::pathToUtf8(tmpPath));
        }
    }

    std::string replaceErr;
    if (!atomicReplaceFile(tmpPath, targetPath, replaceErr)) {
        std::error_code rmEc;
        std::filesystem::remove(tmpPath, rmEc);
        return Status::failure(ErrorCode::IoError,
                               "Failed to replace target file: " + replaceErr);
    }
    return Status::success();
}

bool readAllBytes(const std::filesystem::path& filePath, std::string& outBytes) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (!ifs.good() && !ifs.eof()) {
        return false;
    }
    outBytes = oss.str();
    return true;
}

bool isDwgBinaryHeader(const std::string& bytes) {
    return bytes.size() >= 4 && bytes.compare(0, 4, "AC10") == 0;
}

std::optional<Point2D> getNodePosition(const Project& project, EntityId id) {
    const EntityVariant* ent = project.findEntity(id);
    if (ent == nullptr) {
        return std::nullopt;
    }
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
            } else {
                return std::nullopt;
            }
        },
        *ent);
}

struct CoordTransformer {
    const ImportExportSettings& settings;
    int utmZoneUsed = 0;
    bool utmNorthernHemisphere = true;

    Point2D transform(double rawX, double rawY) {
        if (settings.isGeographicLatLon) {
            // Out-of-range geographic coordinates become NaN; the post-import sanitizer drops
            // those entities with a diagnostic (so no NaN ever reaches the project).
            if (!std::isfinite(rawX) || !std::isfinite(rawY) ||
                std::abs(rawY) > 90.0 || std::abs(rawX) > 180.0) {
                const double nan = std::numeric_limits<double>::quiet_NaN();
                return Point2D{nan, nan};
            }
            const int forced = utmZoneUsed > 0 ? utmZoneUsed : settings.forcedUtmZone;
            const UtmPoint u = projectWgs84LatLonToUtm(rawY, rawX, forced);
            if (utmZoneUsed == 0) {
                utmZoneUsed = u.zone;
                utmNorthernHemisphere = u.northernHemisphere;
            }
            // The zone AND the hemisphere (false northing) are fixed by the first point;
            // later points across the equator continue the same northing convention
            // instead of jumping by 10,000 km.
            double northing = u.northingM;
            if (u.northernHemisphere != utmNorthernHemisphere) {
                northing += utmNorthernHemisphere ? -10000000.0 : 10000000.0;
            }
            return Point2D{u.eastingM, northing};
        }
        return Point2D{
            convertLength(rawX, settings.sourceUnit, LengthUnit::Meter),
            convertLength(rawY, settings.sourceUnit, LengthUnit::Meter)};
    }

    double transformLength(double rawLen) const {
        return convertLength(rawLen, settings.sourceUnit, LengthUnit::Meter);
    }

    double transformElevation(double rawZ) const {
        return convertLength(rawZ, settings.sourceUnit, LengthUnit::Meter);
    }
};

std::filesystem::path findSiblingFileCaseInsensitive(
    const std::filesystem::path& primaryPath,
    std::string_view targetExtLower) {
    std::error_code ec;
    const std::filesystem::path parent =
        primaryPath.has_parent_path() ? primaryPath.parent_path() : std::filesystem::path(".");
    const std::string stemLower = toLowerAscii(utf8::pathToUtf8(primaryPath.stem()));
    if (!std::filesystem::exists(parent, ec) || ec) {
        return {};
    }
    for (const auto& entry : std::filesystem::directory_iterator(parent, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        const std::string entryStem = toLowerAscii(utf8::pathToUtf8(entry.path().stem()));
        const std::string entryExt = toLowerAscii(utf8::pathToUtf8(entry.path().extension()));
        if (entryStem == stemLower && entryExt == targetExtLower) {
            return entry.path();
        }
    }
    return {};
}

// ---------- Binary endian helpers ----------

std::uint32_t readBeU32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint32_t readLeU32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t readLeI32(const unsigned char* p) {
    return static_cast<std::int32_t>(readLeU32(p));
}

std::uint16_t readLeU16(const unsigned char* p) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(p[0]) |
        (static_cast<std::uint16_t>(p[1]) << 8));
}

double readLeDouble(const unsigned char* p) {
    std::uint64_t bits = 0;
    for (int i = 0; i < 8; ++i) {
        bits |= (static_cast<std::uint64_t>(p[i]) << (i * 8));
    }
    double val = 0.0;
    std::memcpy(&val, &bits, sizeof(double));
    return val;
}

void appendBeU32(std::string& buf, std::uint32_t v) {
    buf.push_back(static_cast<char>((v >> 24) & 0xFF));
    buf.push_back(static_cast<char>((v >> 16) & 0xFF));
    buf.push_back(static_cast<char>((v >> 8) & 0xFF));
    buf.push_back(static_cast<char>(v & 0xFF));
}

void appendBeI32(std::string& buf, std::int32_t v) {
    appendBeU32(buf, static_cast<std::uint32_t>(v));
}

void appendLeU32(std::string& buf, std::uint32_t v) {
    buf.push_back(static_cast<char>(v & 0xFF));
    buf.push_back(static_cast<char>((v >> 8) & 0xFF));
    buf.push_back(static_cast<char>((v >> 16) & 0xFF));
    buf.push_back(static_cast<char>((v >> 24) & 0xFF));
}

void appendLeI32(std::string& buf, std::int32_t v) {
    appendLeU32(buf, static_cast<std::uint32_t>(v));
}

void appendLeU16(std::string& buf, std::uint16_t v) {
    buf.push_back(static_cast<char>(v & 0xFF));
    buf.push_back(static_cast<char>((v >> 8) & 0xFF));
}

void appendLeDouble(std::string& buf, double val) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &val, sizeof(double));
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<char>((bits >> (i * 8)) & 0xFF));
    }
}

void writeBeI32At(std::string& buf, std::size_t offset, std::int32_t v) {
    const auto u = static_cast<std::uint32_t>(v);
    buf[offset + 0] = static_cast<char>((u >> 24) & 0xFF);
    buf[offset + 1] = static_cast<char>((u >> 16) & 0xFF);
    buf[offset + 2] = static_cast<char>((u >> 8) & 0xFF);
    buf[offset + 3] = static_cast<char>(u & 0xFF);
}

// ---------- DBF (dBASE III) helpers ----------

struct DbfFieldDesc {
    std::string nameUpper;
    char type = 'C';
    std::uint8_t length = 0;
    std::uint8_t decimals = 0;
};

struct DbfTable {
    std::vector<DbfFieldDesc> fields;
    std::vector<std::unordered_map<std::string, std::string>> records;
    std::string error;  // non-empty: the file was rejected (records/fields are empty)
};

// Reads a .dbf attribute table. Only the columns named in `wantedKeys` (upper-case) are
// kept per record, so memory is bounded by the file size even for hostile headers.
// A structurally invalid table (zero-length/duplicate fields, fields wider than the record,
// too many fields) is rejected with `error` set instead of allocating from header claims.
DbfTable readDbfFile(const std::filesystem::path& dbfPath,
                     const std::unordered_set<std::string>& wantedKeys) {
    constexpr std::size_t kMaxFields = 255;
    DbfTable table;
    if (dbfPath.empty()) {
        return table;
    }
    std::string bytes;
    if (!readAllBytes(dbfPath, bytes)) {
        table.error = "DBF file could not be read.";
        return table;
    }
    if (bytes.size() < 32) {
        table.error = "DBF file is shorter than its 32-byte header.";
        return table;
    }
    const auto* raw = reinterpret_cast<const unsigned char*>(bytes.data());
    const std::uint32_t numRecords = readLeU32(raw + 4);
    const std::uint16_t headerSize = readLeU16(raw + 8);
    const std::uint16_t recordSize = readLeU16(raw + 10);
    if (headerSize < 32 || recordSize < 1 || headerSize > bytes.size()) {
        table.error = "DBF header is inconsistent (header/record size).";
        return table;
    }

    std::size_t pos = 32;
    std::size_t totalFieldBytes = 0;
    std::unordered_set<std::string> seen;
    while (pos + 32 <= headerSize && raw[pos] != 0x0D) {
        DbfFieldDesc fd;
        fd.nameUpper = toUpperAscii(
            trimNullAndSpace(reinterpret_cast<const char*>(raw + pos), 11));
        fd.type = static_cast<char>(raw[pos + 11]);
        fd.length = raw[pos + 16];
        fd.decimals = raw[pos + 17];
        if (fd.length == 0 || fd.nameUpper.empty() || !seen.insert(fd.nameUpper).second) {
            table.fields.clear();
            table.error = "DBF contains zero-length, unnamed or duplicate fields.";
            return table;
        }
        totalFieldBytes += fd.length;
        if (table.fields.size() >= kMaxFields || 1 + totalFieldBytes > recordSize) {
            table.fields.clear();
            table.error = "DBF field definitions exceed the record size or the field limit.";
            return table;
        }
        table.fields.push_back(std::move(fd));
        pos += 32;
    }

    // Never trust the header record count: cap it by what the file can actually hold.
    const std::size_t available = (bytes.size() - headerSize) / recordSize;
    const std::size_t count = std::min<std::size_t>(numRecords, available);
    table.records.reserve(count);
    std::size_t recPos = headerSize;
    for (std::size_t r = 0; r < count; ++r) {
        const unsigned char delFlag = raw[recPos];
        std::unordered_map<std::string, std::string> row;
        if (delFlag != '*') {
            std::size_t fPos = recPos + 1;
            for (const auto& fd : table.fields) {
                if (wantedKeys.contains(fd.nameUpper)) {
                    row[fd.nameUpper] = utf8::sanitizeUtf8(trimAscii(std::string_view(
                        reinterpret_cast<const char*>(raw + fPos), fd.length)));
                }
                fPos += fd.length;
            }
        }
        table.records.push_back(std::move(row));
        recPos += recordSize;
    }
    return table;
}

std::string buildDbfBytes(const std::vector<std::tuple<std::string, double, std::string>>& attrs) {
    // Fields: LAYER (C,32), ELEV (N,16,4), LABEL (C,40)
    constexpr std::uint16_t kLayerLen = 32;
    constexpr std::uint16_t kElevLen = 16;
    constexpr std::uint16_t kLabelLen = 40;
    constexpr std::uint16_t kNumFields = 3;
    constexpr std::uint16_t kHeaderSize = 32 + kNumFields * 32 + 1;
    constexpr std::uint16_t kRecordSize = 1 + kLayerLen + kElevLen + kLabelLen;

    std::string buf;
    buf.reserve(kHeaderSize + attrs.size() * kRecordSize + 1);

    // 32-byte header
    buf.push_back(0x03);  // dBASE III without memo
    buf.push_back(126);   // Year offset from 1900 (2026)
    buf.push_back(12);    // Month
    buf.push_back(19);    // Day
    appendLeU32(buf, static_cast<std::uint32_t>(attrs.size()));
    appendLeU16(buf, kHeaderSize);
    appendLeU16(buf, kRecordSize);
    buf.append(20, '\0');

    auto appendFieldDesc = [&](const char* name, char type, std::uint8_t len, std::uint8_t dec) {
        std::string n(11, '\0');
        const std::size_t copyLen = std::min<std::size_t>(std::strlen(name), 11);
        std::memcpy(n.data(), name, copyLen);
        buf.append(n);
        buf.push_back(type);
        buf.append(4, '\0');
        buf.push_back(static_cast<char>(len));
        buf.push_back(static_cast<char>(dec));
        buf.append(14, '\0');
    };

    appendFieldDesc("LAYER", 'C', static_cast<std::uint8_t>(kLayerLen), 0);
    appendFieldDesc("ELEV", 'N', static_cast<std::uint8_t>(kElevLen), 4);
    appendFieldDesc("LABEL", 'C', static_cast<std::uint8_t>(kLabelLen), 0);
    buf.push_back(0x0D);  // Header terminator

    for (const auto& [layer, elev, label] : attrs) {
        buf.push_back(' ');  // Active record marker

        std::string layerField(kLayerLen, ' ');
        const std::string layerCut = truncateUtf8Bytes(layer, kLayerLen);
        layerField.replace(0, layerCut.size(), layerCut);
        buf.append(layerField);

        std::ostringstream oss;
        oss.imbue(std::locale::classic());
        oss << std::fixed << std::setprecision(4) << (std::isfinite(elev) ? elev : 0.0);
        std::string elevStr = oss.str();
        if (elevStr.size() > kElevLen) {
            elevStr = elevStr.substr(0, kElevLen);
        }
        std::string elevField(kElevLen, ' ');
        elevField.replace(kElevLen - elevStr.size(), elevStr.size(), elevStr);
        buf.append(elevField);

        std::string labelField(kLabelLen, ' ');
        const std::string labelCut = truncateUtf8Bytes(label, kLabelLen);
        labelField.replace(0, labelCut.size(), labelCut);
        buf.append(labelField);
    }
    buf.push_back(0x1A);  // EOF marker
    return buf;
}

// Elevation sentinel: values at or below -10,000 (source units) mean "no elevation" in CSV/SHP
// contour imports (METHODS_AND_ALGORITHMS section 5).
constexpr double kNoElevationSentinel = -10000.0;

void addNoElevationDiagnostic(VectorImportResult& result, int skipped) {
    if (skipped <= 0) {
        return;
    }
    Diagnostic d;
    d.severity = DiagnosticSeverity::Warning;
    d.code = ErrorCode::Ok;
    d.ruleId = "IMPORT-NO-ELEVATION";
    d.message = std::to_string(skipped) +
                " feature(s) with no elevation (value <= -10,000) were skipped.";
    result.diagnostics.push_back(std::move(d));
}

// ---------- ASCII DXF Import ----------

struct DxfPair {
    int code = 0;
    std::string value;
};

struct DxfEntityRecord {
    std::string type;
    std::string layer;
    int colorAci = 7;
    int flags = 0;
    double x1 = 0.0, y1 = 0.0, z1 = 0.0;
    double x2 = 0.0, y2 = 0.0, z2 = 0.0;
    double elev = 0.0;
    bool hasElev = false;
    double radius = 0.0;
    double startAngle = 0.0;
    double endAngle = 360.0;
    double textHeight = 0.25;
    double rotation = 0.0;
    std::string text;
    std::string styleName;
    std::vector<Point3D> vertices;
    std::vector<double> bulges;  // parallel to vertices (DXF code 42)
    double normalX = 0.0;        // extrusion direction X (DXF code 210)
    double normalY = 0.0;        // extrusion direction Y (DXF code 220)
    double normalZ = 1.0;        // extrusion direction Z (DXF code 230)
};

// Classification of an OCS extrusion direction for the 2D import. Only the two axis-aligned
// normals (0,0,1) and (0,0,-1) can be mapped exactly onto the plan view; any other direction
// tilts the entity's plane (circles become ellipses, arcs lose their angles) and is rejected
// with a diagnostic instead of being silently imported as a pure mirror.
enum class ExtrusionKind { Normal, Mirrored, Tilted };

ExtrusionKind classifyExtrusion(double nx, double ny, double nz) {
    constexpr double kTiltEps = 1e-6;
    if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(nz)) {
        return ExtrusionKind::Normal;  // malformed: treat as default
    }
    if (std::abs(nx) > kTiltEps || std::abs(ny) > kTiltEps) {
        return ExtrusionKind::Tilted;
    }
    return nz < 0.0 ? ExtrusionKind::Mirrored : ExtrusionKind::Normal;
}

Diagnostic makeTiltedExtrusionDiagnostic(const std::string& entityType, const std::string& layer) {
    Diagnostic d;
    d.severity = DiagnosticSeverity::Warning;
    d.code = ErrorCode::InvalidArgument;
    d.ruleId = "CAD-EXTRUSION-TILTED";
    d.message = "Skipped " + entityType + " entity on layer '" + layer +
                "': its extrusion direction is tilted (not parallel to the Z axis), so it "
                "cannot be represented in the plan view.";
    return d;
}

// Expands bulge segments (DXF 42: tan(sweep/4)) into chord approximations (<= 5 degrees each).
std::vector<Point3D> expandBulges(const std::vector<Point3D>& v,
                                  const std::vector<double>& bulges,
                                  bool closed) {
    bool any = false;
    for (double b : bulges) {
        if (b != 0.0 && std::isfinite(b)) {
            any = true;
            break;
        }
    }
    if (!any || v.size() < 2) {
        return v;
    }
    std::vector<Point3D> out;
    const std::size_t n = v.size();
    const std::size_t segCount = closed ? n : n - 1;
    for (std::size_t i = 0; i < segCount; ++i) {
        const Point3D& p0 = v[i];
        const Point3D& p1 = v[(i + 1) % n];
        out.push_back(p0);
        const double b = i < bulges.size() ? bulges[i] : 0.0;
        const double chord = std::hypot(p1.x - p0.x, p1.y - p0.y);
        if (b == 0.0 || !std::isfinite(b) || chord < 1e-12) {
            continue;
        }
        const double theta = 4.0 * std::atan(b);  // signed included angle, |theta| < 2*pi
        const double radius = chord / (2.0 * std::abs(std::sin(theta / 2.0)));
        const double alpha = std::atan2(p1.y - p0.y, p1.x - p0.x);
        const double toCenter = alpha + (theta >= 0.0 ? 1.0 : -1.0) * (kPi / 2.0) - theta / 2.0;
        const double cx = p0.x + radius * std::cos(toCenter);
        const double cy = p0.y + radius * std::sin(toCenter);
        const double phi0 = std::atan2(p0.y - cy, p0.x - cx);
        const int steps = std::clamp(
            static_cast<int>(std::ceil(std::abs(theta) / (5.0 * kDegToRad))), 1, 72);
        for (int k = 1; k < steps; ++k) {
            const double a = phi0 + theta * static_cast<double>(k) / static_cast<double>(steps);
            out.push_back(Point3D{cx + radius * std::cos(a), cy + radius * std::sin(a), p0.z});
        }
    }
    if (!closed) {
        out.push_back(v.back());
    }
    return out;
}

void finalizeDxfEntity(Project& project,
                       const DxfEntityRecord& recIn,
                       const ImportExportSettings& settings,
                       CoordTransformer& xf,
                       VectorImportResult& result) {
    DxfEntityRecord rec = recIn;
    // Extrusion normal (0,0,-1): the entity's OCS is mirrored about the Y axis (arbitrary
    // axis algorithm: Ax = (-1,0,0)). Convert to WCS so arcs/circles/polylines are not mirrored.
    const std::string extType = toUpperAscii(rec.type);
    const bool ocsEntity = extType == "ARC" || extType == "CIRCLE" || extType == "LWPOLYLINE" ||
                           extType == "POLYLINE" || extType == "TEXT" || extType == "INSERT";
    // (MTEXT insertion point and direction are WCS values, so its extrusion is irrelevant.)
    const bool polyline3d = extType == "POLYLINE" && (rec.flags & 8) != 0;  // WCS vertices
    const ExtrusionKind extKind =
        (ocsEntity && !polyline3d) ? classifyExtrusion(rec.normalX, rec.normalY, rec.normalZ)
                                   : ExtrusionKind::Normal;
    if (extKind == ExtrusionKind::Tilted) {
        result.diagnostics.push_back(makeTiltedExtrusionDiagnostic("DXF " + extType, rec.layer));
        return;
    }
    if (extKind == ExtrusionKind::Mirrored) {
        const std::string& t = extType;
        rec.x1 = -rec.x1;
        if (t == "TEXT" || t == "INSERT") {
            // Direction (cos r, sin r) in the mirrored OCS maps to (-cos r, sin r) in WCS.
            rec.rotation = 180.0 - rec.rotation;
        }
        if (t == "ARC") {
            const double s0 = rec.startAngle;
            rec.startAngle = 180.0 - rec.endAngle;
            rec.endAngle = 180.0 - s0;
        }
        if (t == "LWPOLYLINE" || t == "POLYLINE") {
            for (auto& v : rec.vertices) {
                v.x = -v.x;
            }
            for (auto& b : rec.bulges) {
                b = -b;
            }
        }
    }
    const std::string fallbackLayer =
        settings.importAsContours
            ? builtInLayerName(BuiltInLayerId::Elevations)
            : settings.defaultLayer;
    const ColorRgba col = aciToColor(rec.colorAci, settings.colorMap);
    const std::string upperType = toUpperAscii(rec.type);

    if (upperType == "POINT") {
        const Point2D pt = xf.transform(rec.x1, rec.y1);
        const double z = xf.transformElevation(rec.z1);
        if (settings.importAsContours) {
            SpotHeightEntity sh;
            sh.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::SpotHeight);
            sh.position = pt;
            sh.heightM = (std::abs(rec.z1) > 1e-12) ? z : xf.transformElevation(settings.defaultContourHeightM);
            const EntityId id = project.addEntity(sh);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
            ++result.spotHeightsCreated;
        } else {
            GeometricPrimitiveEntity g;
            g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
            g.kind = GeometricPrimitiveKind::Point;
            g.points = {pt};
            g.color = col;
            const EntityId id = project.addEntity(g);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
        }
    } else if (upperType == "LINE") {
        const Point2D p1 = xf.transform(rec.x1, rec.y1);
        const Point2D p2 = xf.transform(rec.x2, rec.y2);
        const double z = xf.transformElevation(rec.z1);
        if (settings.importAsContours) {
            ContourEntity c;
            c.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::Contour);
            c.vertices = {p1, p2};
            c.heightM = (std::abs(rec.z1) > 1e-12) ? z : xf.transformElevation(settings.defaultContourHeightM);
            const EntityId id = project.addEntity(c);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
            ++result.contoursCreated;
        } else {
            GeometricPrimitiveEntity g;
            g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
            g.kind = GeometricPrimitiveKind::SingleLine;
            g.points = {p1, p2};
            g.color = col;
            const EntityId id = project.addEntity(g);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
        }
    } else if (upperType == "LWPOLYLINE" || upperType == "POLYLINE") {
        if (rec.vertices.empty()) {
            return;
        }
        const bool closed = (rec.flags & 1) != 0;
        const double rawZ = rec.hasElev ? rec.elev : rec.vertices.front().z;
        const std::vector<Point3D> verts = expandBulges(rec.vertices, rec.bulges, closed);
        const double z = xf.transformElevation(rawZ);
        if (settings.importAsContours) {
            ContourEntity c;
            c.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::Contour);
            c.vertices.reserve(verts.size());
            for (const auto& v : verts) {
                c.vertices.push_back(xf.transform(v.x, v.y));
            }
            if (closed && c.vertices.size() >= 3) {
                c.vertices.push_back(c.vertices.front());
            }
            c.heightM = (rec.hasElev || std::abs(rawZ) > 1e-12) ? z : xf.transformElevation(settings.defaultContourHeightM);
            const EntityId id = project.addEntity(c);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
            ++result.contoursCreated;
        } else {
            GeometricPrimitiveEntity g;
            g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
            g.kind = GeometricPrimitiveKind::Polyline;
            g.closed = closed;
            g.color = col;
            g.points.reserve(verts.size());
            for (const auto& v : verts) {
                g.points.push_back(xf.transform(v.x, v.y));
            }
            const EntityId id = project.addEntity(g);
            result.createdEntityIds.push_back(id);
            ++result.entitiesImported;
        }
    } else if (upperType == "CIRCLE") {
        if (!std::isfinite(rec.x1) || !std::isfinite(rec.y1) ||
            !std::isfinite(rec.radius) || rec.radius <= 0.0) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DXF-CIRCLE-INVALID";
            d.message = "Skipped malformed DXF CIRCLE entity on layer '" + rec.layer +
                        "': non-finite coordinate or non-positive radius.";
            result.diagnostics.push_back(std::move(d));
            return;
        }
        GeometricPrimitiveEntity g;
        g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
        g.kind = GeometricPrimitiveKind::Circle;
        g.points = {xf.transform(rec.x1, rec.y1)};
        g.radiusA = xf.transformLength(rec.radius);
        g.color = col;
        const EntityId id = project.addEntity(g);
        result.createdEntityIds.push_back(id);
        ++result.entitiesImported;
    } else if (upperType == "ARC") {
        if (!std::isfinite(rec.x1) || !std::isfinite(rec.y1) ||
            !std::isfinite(rec.radius) || rec.radius <= 0.0 ||
            !std::isfinite(rec.startAngle) || !std::isfinite(rec.endAngle)) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DXF-ARC-INVALID";
            d.message = "Skipped malformed DXF ARC entity on layer '" + rec.layer +
                        "': non-finite coordinate/angle/radius or non-positive radius.";
            result.diagnostics.push_back(std::move(d));
            return;
        }
        const double rawDiff = rec.endAngle - rec.startAngle;
        if (!std::isfinite(rawDiff)) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DXF-ARC-INVALID";
            d.message = "Skipped malformed DXF ARC entity on layer '" + rec.layer +
                        "': non-finite angle sweep.";
            result.diagnostics.push_back(std::move(d));
            return;
        }
        if (std::abs(rawDiff) < 1e-9) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DXF-ARC-DEGENERATE";
            d.message = "Skipped degenerate DXF ARC entity on layer '" + rec.layer +
                        "': zero sweep (startAngle == endAngle).";
            result.diagnostics.push_back(std::move(d));
            return;
        }
        double startNorm = std::fmod(rec.startAngle, 360.0);
        if (startNorm < 0.0) {
            startNorm += 360.0;
        }
        double sweep = std::fmod(rawDiff, 360.0);
        if (sweep <= 0.0) {
            sweep += 360.0;
        }
        if (!std::isfinite(startNorm) || !std::isfinite(sweep)) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DXF-ARC-INVALID";
            d.message = "Skipped malformed DXF ARC entity on layer '" + rec.layer +
                        "': normalized angles are not finite.";
            result.diagnostics.push_back(std::move(d));
            return;
        }

        GeometricPrimitiveEntity g;
        g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
        g.kind = GeometricPrimitiveKind::Arc;
        g.points = {xf.transform(rec.x1, rec.y1)};
        g.radiusA = xf.transformLength(rec.radius);
        g.startAngleDeg = startNorm;
        g.includedAngleDeg = sweep;
        g.color = col;
        const EntityId id = project.addEntity(g);
        result.createdEntityIds.push_back(id);
        ++result.entitiesImported;
    } else if (upperType == "TEXT" || upperType == "MTEXT") {
        GeometricPrimitiveEntity g;
        g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
        g.kind = GeometricPrimitiveKind::Text;
        g.points = {xf.transform(rec.x1, rec.y1)};
        g.text = rec.text;
        g.textHeightM = std::max(0.01, xf.transformLength(rec.textHeight));
        g.rotationDeg = rec.rotation;
        g.color = col;
        if (!rec.styleName.empty()) {
            if (auto it = settings.fontMap.find(rec.styleName); it != settings.fontMap.end()) {
                g.styleName = it->second;
            } else {
                g.styleName = rec.styleName;
            }
        }
        const EntityId id = project.addEntity(g);
        result.createdEntityIds.push_back(id);
        ++result.entitiesImported;
    } else if (upperType == "INSERT") {
        GeometricPrimitiveEntity g;
        g.base.layer = ensureLayer(project, rec.layer, fallbackLayer, EntityType::GeometricPrimitive);
        g.kind = GeometricPrimitiveKind::Symbol;
        g.points = {xf.transform(rec.x1, rec.y1)};
        g.styleName = rec.styleName;
        g.rotationDeg = rec.rotation;
        g.color = col;
        const EntityId id = project.addEntity(g);
        result.createdEntityIds.push_back(id);
        ++result.entitiesImported;
    }
}

Result<VectorImportResult> importDxf(Project& project,
                                     const std::string& bytes,
                                     const ImportExportSettings& settings) {
    VectorImportResult result;
    result.detectedFormat = VectorFileFormat::Dxf;
    CoordTransformer xf{settings, 0, true};

    std::istringstream iss(bytes);
    std::string codeLine, valLine;
    std::vector<DxfPair> pairs;
    while (std::getline(iss, codeLine) && std::getline(iss, valLine)) {
        if (!valLine.empty() && valLine.back() == '\r') {
            valLine.pop_back();
        }
        int code = 0;
        if (!parseIntStrict(codeLine, code)) {
            continue;
        }
        pairs.push_back(DxfPair{code, trimAscii(valLine)});
    }

    bool inSection = false;
    bool expectingSectionName = false;
    std::string sectionName;
    bool inPolyline = false;
    bool inVertex = false;
    DxfEntityRecord current;
    bool hasCurrent = false;
    Point3D pendingLwPt{0.0, 0.0, 0.0};
    bool hasPendingLwX = false;
    Point3D pendingVertex{0.0, 0.0, 0.0};
    double pendingVertexBulge = 0.0;
    bool hasPendingVertex = false;

    auto flushPendingLw = [&]() {
        if (hasPendingLwX) {
            current.vertices.push_back(pendingLwPt);
            current.bulges.push_back(0.0);
            hasPendingLwX = false;
        }
    };
    auto pushPendingVertex = [&]() {
        if (hasPendingVertex) {
            current.vertices.push_back(pendingVertex);
            current.bulges.push_back(pendingVertexBulge);
            hasPendingVertex = false;
        }
        pendingVertexBulge = 0.0;
    };

    auto flushCurrent = [&]() {
        if (!hasCurrent) {
            return;
        }
        flushPendingLw();
        finalizeDxfEntity(project, current, settings, xf, result);
        current = DxfEntityRecord{};
        hasCurrent = false;
    };

    for (const auto& pair : pairs) {
        if (pair.code == 0) {
            const std::string kw = toUpperAscii(pair.value);
            if (kw == "SECTION") {
                flushCurrent();
                inSection = true;
                expectingSectionName = true;
                sectionName.clear();
                inPolyline = false;
                inVertex = false;
                continue;
            }
            if (kw == "ENDSEC") {
                if (sectionName == "ENTITIES") {
                    flushCurrent();
                }
                inSection = false;
                expectingSectionName = false;
                sectionName.clear();
                inPolyline = false;
                inVertex = false;
                continue;
            }
            if (kw == "EOF") {
                flushCurrent();
                break;
            }

            if (sectionName == "ENTITIES") {
                if (inPolyline) {
                    if (kw == "VERTEX") {
                        pushPendingVertex();
                        pendingVertex = Point3D{0.0, 0.0, current.elev};
                        hasPendingVertex = true;
                        inVertex = true;
                        continue;
                    }
                    if (kw == "SEQEND") {
                        pushPendingVertex();
                        inVertex = false;
                        inPolyline = false;
                        flushCurrent();
                        continue;
                    }
                    // POLYLINE without SEQEND: close it here so its state cannot leak
                    // into the following entity.
                    pushPendingVertex();
                    inVertex = false;
                    inPolyline = false;
                }
                flushCurrent();
                if (kw == "POLYLINE") {
                    current = DxfEntityRecord{};
                    current.type = kw;
                    hasCurrent = true;
                    inPolyline = true;
                    inVertex = false;
                    hasPendingVertex = false;
                } else {
                    current = DxfEntityRecord{};
                    current.type = kw;
                    hasCurrent = true;
                }
            }
            continue;
        }

        if (expectingSectionName && pair.code == 2) {
            sectionName = toUpperAscii(pair.value);
            expectingSectionName = false;
            continue;
        }

        if (!inSection || sectionName != "ENTITIES" || !hasCurrent) {
            continue;
        }

        if (inPolyline && inVertex) {
            double v = 0.0;
            if (pair.code == 10 && parseDoubleStrict(pair.value, v)) {
                pendingVertex.x = v;
            } else if (pair.code == 20 && parseDoubleStrict(pair.value, v)) {
                pendingVertex.y = v;
            } else if (pair.code == 30 && parseDoubleStrict(pair.value, v)) {
                pendingVertex.z = v;
            } else if (pair.code == 42 && parseDoubleStrict(pair.value, v)) {
                pendingVertexBulge = v;
            }
            continue;
        }

        const std::string upperType = toUpperAscii(current.type);
        double dv = 0.0;
        int iv = 0;

        switch (pair.code) {
            case 8:
                current.layer = pair.value;
                break;
            case 62:
                if (parseIntStrict(pair.value, iv)) {
                    current.colorAci = iv;
                }
                break;
            case 70:
                if (parseIntStrict(pair.value, iv)) {
                    current.flags = iv;
                }
                break;
            case 10:
                if (parseDoubleStrict(pair.value, dv)) {
                    if (upperType == "LWPOLYLINE") {
                        flushPendingLw();
                        pendingLwPt = Point3D{dv, 0.0, current.elev};
                        hasPendingLwX = true;
                    } else {
                        current.x1 = dv;
                    }
                } else if (upperType == "ARC") {
                    current.x1 = std::numeric_limits<double>::quiet_NaN();
                }
                break;
            case 20:
                if (parseDoubleStrict(pair.value, dv)) {
                    if (upperType == "LWPOLYLINE") {
                        pendingLwPt.y = dv;
                        flushPendingLw();
                    } else {
                        current.y1 = dv;
                    }
                } else if (upperType == "ARC") {
                    current.y1 = std::numeric_limits<double>::quiet_NaN();
                }
                break;
            case 30:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.z1 = dv;
                    if (upperType == "POLYLINE") {
                        current.elev = dv;
                        current.hasElev = true;
                    }
                }
                break;
            case 11:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.x2 = dv;
                }
                break;
            case 21:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.y2 = dv;
                }
                break;
            case 31:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.z2 = dv;
                }
                break;
            case 38:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.elev = dv;
                    current.hasElev = true;
                }
                break;
            case 40:
                if (parseDoubleStrict(pair.value, dv)) {
                    if (upperType == "TEXT" || upperType == "MTEXT") {
                        current.textHeight = dv;
                    } else {
                        current.radius = dv;
                    }
                } else if (upperType == "ARC") {
                    current.radius = std::numeric_limits<double>::quiet_NaN();
                }
                break;
            case 50:
                if (parseDoubleStrict(pair.value, dv)) {
                    if (upperType == "TEXT" || upperType == "MTEXT" || upperType == "INSERT") {
                        current.rotation = dv;
                    } else {
                        current.startAngle = dv;
                    }
                } else if (upperType == "ARC") {
                    current.startAngle = std::numeric_limits<double>::quiet_NaN();
                }
                break;
            case 42:
                if (upperType == "LWPOLYLINE" && !current.bulges.empty() &&
                    parseDoubleStrict(pair.value, dv)) {
                    current.bulges.back() = dv;
                }
                break;
            case 210:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.normalX = dv;
                }
                break;
            case 220:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.normalY = dv;
                }
                break;
            case 230:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.normalZ = dv;
                }
                break;
            case 51:
                if (parseDoubleStrict(pair.value, dv)) {
                    current.endAngle = dv;
                } else if (upperType == "ARC") {
                    current.endAngle = std::numeric_limits<double>::quiet_NaN();
                }
                break;
            case 1:
                current.text += pair.value;
                break;
            case 2:
                if (upperType == "INSERT") {
                    current.styleName = pair.value;
                }
                break;
            case 3:
                if (upperType == "MTEXT") {
                    current.text += pair.value;
                }
                break;
            case 7:
                current.styleName = pair.value;
                break;
            default:
                break;
        }
    }

    flushCurrent();
    result.utmZoneUsed = xf.utmZoneUsed;
    result.utmNorthernHemisphere = xf.utmNorthernHemisphere;
    return Result<VectorImportResult>::success(std::move(result));
}

// ---------- ASCII DXF Export ----------

// DXF group values are single lines: control characters would corrupt the file.
std::string dxfText(const std::string& v) {
    std::string out = utf8::sanitizeUtf8(v);
    for (char& ch : out) {
        if (static_cast<unsigned char>(ch) < 0x20) {
            ch = ' ';
        }
    }
    return out;
}

// Layer / block / style names additionally may not contain < > / \ " : ; ? * | = `
std::string dxfName(const std::string& v) {
    std::string out = dxfText(v);
    for (char& ch : out) {
        switch (ch) {
            case '<': case '>': case '/': case '\\': case '"': case ':':
            case ';': case '?': case '*': case '|': case '=': case '`':
                ch = '_';
                break;
            default:
                break;
        }
    }
    return out;
}

std::string buildDxfBytes(const Project& project, const VectorExportOptions& options) {
    const auto visibleSet = buildVisibleLayerSet(project);
    // D-R2-1: junction Z from the shared resolver (user-set / terrain / 0), one per export.
    const NodeElevationResolver elevations(project);
    auto conv = [&](double m) -> double {
        return convertLength(m, LengthUnit::Meter, options.targetUnit);
    };
    int insUnits = 6;  // meters
    switch (options.targetUnit) {
        case LengthUnit::Meter: insUnits = 6; break;
        case LengthUnit::Millimeter: insUnits = 4; break;
        case LengthUnit::Foot: insUnits = 2; break;
        case LengthUnit::Inch: insUnits = 1; break;
        case LengthUnit::Centimeter: insUnits = 5; break;
    }

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "0\nSECTION\n2\nHEADER\n";
    oss << "9\n$ACADVER\n1\nAC1009\n";
    oss << "9\n$INSUNITS\n70\n" << insUnits << "\n";
    oss << "0\nENDSEC\n";

    // Sanitizing can map different project layers ("A/B" and "A_B") onto one DXF name, which
    // would merge them on re-import. Hand out unique (case-insensitive, as DXF layers are)
    // names: the first layer keeps its sanitized name, later collisions get "_2", "_3", ...
    std::unordered_map<std::string, std::string> layerNameMap;
    std::unordered_set<std::string> usedLayerNamesUpper;
    auto uniqueLayerName = [&](const std::string& raw) -> std::string {
        if (auto it = layerNameMap.find(raw); it != layerNameMap.end()) {
            return it->second;
        }
        const std::string base = dxfName(raw);
        std::string candidate = base;
        for (int n = 2; usedLayerNamesUpper.count(toUpperAscii(candidate)) != 0; ++n) {
            candidate = base + "_" + std::to_string(n);
        }
        usedLayerNamesUpper.insert(toUpperAscii(candidate));
        layerNameMap.emplace(raw, candidate);
        return candidate;
    };

    // TABLES / LAYER
    oss << "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nLAYER\n";
    for (const auto& layer : project.layers) {
        if (options.visibleLayersOnly && !layer.show) {
            continue;
        }
        oss << "0\nLAYER\n2\n" << uniqueLayerName(layer.name) << "\n70\n0\n62\n"
            << colorToAci(layer.color) << "\n6\nCONTINUOUS\n";
    }
    oss << "0\nENDTAB\n0\nENDSEC\n";

    // ENTITIES
    oss << "0\nSECTION\n2\nENTITIES\n";

    auto emitPoint = [&](const std::string& layer, const Point2D& pt, double z, int aci) {
        oss << "0\nPOINT\n8\n" << layer << "\n62\n" << aci
            << "\n10\n" << formatDxfReal(conv(pt.x))
            << "\n20\n" << formatDxfReal(conv(pt.y))
            << "\n30\n" << formatDxfReal(conv(z)) << "\n";
    };

    auto emitLine = [&](const std::string& layer, const Point2D& p1, const Point2D& p2, int aci) {
        oss << "0\nLINE\n8\n" << layer << "\n62\n" << aci
            << "\n10\n" << formatDxfReal(conv(p1.x))
            << "\n20\n" << formatDxfReal(conv(p1.y))
            << "\n30\n0.0"
            << "\n11\n" << formatDxfReal(conv(p2.x))
            << "\n21\n" << formatDxfReal(conv(p2.y))
            << "\n31\n0.0\n";
    };

    auto emitLwPolyline = [&](const std::string& layer,
                              const std::vector<Point2D>& pts,
                              bool closed,
                              bool hasElev,
                              double elevM,
                              int aci) {
        if (pts.empty()) {
            return;
        }
        oss << "0\nLWPOLYLINE\n8\n" << layer << "\n62\n" << aci
            << "\n90\n" << pts.size()
            << "\n70\n" << (closed ? 1 : 0) << "\n";
        if (hasElev) {
            oss << "38\n" << formatDxfReal(conv(elevM)) << "\n";
        }
        for (const auto& p : pts) {
            oss << "10\n" << formatDxfReal(conv(p.x))
                << "\n20\n" << formatDxfReal(conv(p.y)) << "\n";
        }
    };

    for (const auto& [id, ent] : project.entities) {
        (void)id;
        const EntityBase& base = getEntityBase(ent);
        if (!isLayerExportable(project, visibleSet, base.layer, options.visibleLayersOnly)) {
            continue;
        }
        const std::string layer = uniqueLayerName(
            base.layer.empty() ? defaultLayerForEntityType(getEntityType(ent)) : base.layer);

        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    const int aci = colorToAci(e.color);
                    if (e.kind == GeometricPrimitiveKind::Point && !e.points.empty()) {
                        emitPoint(layer, e.points.front(), 0.0, aci);
                    } else if ((e.kind == GeometricPrimitiveKind::SingleLine ||
                                e.kind == GeometricPrimitiveKind::DoubleLine) &&
                               e.points.size() >= 2) {
                        emitLine(layer, e.points[0], e.points[1], aci);
                    } else if (e.kind == GeometricPrimitiveKind::Circle && !e.points.empty()) {
                        oss << "0\nCIRCLE\n8\n" << layer << "\n62\n" << aci
                            << "\n10\n" << formatDxfReal(conv(e.points[0].x))
                            << "\n20\n" << formatDxfReal(conv(e.points[0].y))
                            << "\n30\n0.0\n40\n" << formatDxfReal(conv(e.radiusA)) << "\n";
                    } else if (e.kind == GeometricPrimitiveKind::Arc && !e.points.empty()) {
                        oss << "0\nARC\n8\n" << layer << "\n62\n" << aci
                            << "\n10\n" << formatDxfReal(conv(e.points[0].x))
                            << "\n20\n" << formatDxfReal(conv(e.points[0].y))
                            << "\n30\n0.0\n40\n" << formatDxfReal(conv(e.radiusA))
                            << "\n50\n" << formatDxfReal(e.startAngleDeg)
                            << "\n51\n" << formatDxfReal(e.startAngleDeg + e.includedAngleDeg)
                            << "\n";
                    } else if (e.kind == GeometricPrimitiveKind::Text && !e.points.empty()) {
                        oss << "0\nTEXT\n8\n" << layer << "\n62\n" << aci
                            << "\n10\n" << formatDxfReal(conv(e.points[0].x))
                            << "\n20\n" << formatDxfReal(conv(e.points[0].y))
                            << "\n30\n0.0\n40\n" << formatDxfReal(conv(e.textHeightM))
                            << "\n50\n" << formatDxfReal(e.rotationDeg)
                            << "\n1\n" << dxfText(e.text) << "\n";
                        if (!e.styleName.empty()) {
                            oss << "7\n" << dxfName(e.styleName) << "\n";
                        }
                    } else if (e.kind == GeometricPrimitiveKind::Symbol && !e.points.empty()) {
                        oss << "0\nINSERT\n8\n" << layer << "\n62\n" << aci
                            << "\n2\n" << (e.styleName.empty() ? std::string("SYMBOL") : dxfName(e.styleName))
                            << "\n10\n" << formatDxfReal(conv(e.points[0].x))
                            << "\n20\n" << formatDxfReal(conv(e.points[0].y))
                            << "\n30\n0.0\n50\n" << formatDxfReal(e.rotationDeg) << "\n";
                    } else if (e.points.size() >= 2) {
                        const bool isClosed = e.closed ||
                                              e.kind == GeometricPrimitiveKind::Rectangle ||
                                              e.kind == GeometricPrimitiveKind::Polygon;
                        emitLwPolyline(layer, e.points, isClosed, false, 0.0, aci);
                    }
                } else if constexpr (std::is_same_v<T, ContourEntity>) {
                    emitLwPolyline(layer, e.vertices, false, true, e.heightM, 3);
                } else if constexpr (std::is_same_v<T, TapeEntity>) {
                    emitLwPolyline(layer, e.vertices, false, false, 0.0, 2);
                } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                    emitPoint(layer, e.position, e.heightM, 3);
                } else if constexpr (std::is_same_v<T, PipeEntity>) {
                    const auto p1 = getNodePosition(project, e.startNodeId);
                    const auto p2 = getNodePosition(project, e.endNodeId);
                    if (p1.has_value() && p2.has_value()) {
                        emitLine(layer, *p1, *p2, 5);
                    }
                } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                    emitPoint(layer, e.position, 0.0, 5);
                } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                    emitPoint(layer, e.position, 0.0, 1);
                } else if constexpr (std::is_same_v<T, OutletEntity>) {
                    emitPoint(layer, e.position, 0.0, 4);
                } else if constexpr (std::is_same_v<T, PumpEntity>) {
                    emitPoint(layer, e.position, 0.0, 6);
                } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                    emitPoint(layer, e.position, elevations.resolve(id), 7);
                }
            },
            ent);
    }

    oss << "0\nENDSEC\n0\nEOF\n";
    return oss.str();
}

// ---------- CSV / TXT / XYZ Import & Export ----------

// Delimiter priority: ';' (a European spreadsheet export, where ',' is the decimal mark),
// then TAB, then ',', else whitespace.
char detectDelimiter(std::string_view line) {
    if (line.find(';') != std::string_view::npos) {
        return ';';
    }
    if (line.find('\t') != std::string_view::npos) {
        return '\t';
    }
    if (line.find(',') != std::string_view::npos) {
        return ',';
    }
    return ' ';
}

// Number parsing for delimited text. With a ';' or TAB delimiter (',' cannot be the field
// separator there) a decimal comma ("12,5") is accepted. Locale-independent (std::from_chars underneath).
bool parseDelimitedNumber(const std::string& token, char delim, double& out) {
    if ((delim == ';' || delim == '\t') && token.find(',') != std::string::npos &&
        token.find('.') == std::string::npos) {
        std::string t = token;
        std::replace(t.begin(), t.end(), ',', '.');
        return parseDoubleStrict(t, out);
    }
    return parseDoubleStrict(token, out);
}

std::vector<std::string> splitDelimited(std::string_view line, char delim) {
    std::vector<std::string> tokens;
    if (delim == ' ') {
        std::size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) {
                ++i;
            }
            if (i >= line.size()) {
                break;
            }
            std::size_t j = i;
            while (j < line.size() && !std::isspace(static_cast<unsigned char>(line[j]))) {
                ++j;
            }
            tokens.push_back(std::string(line.substr(i, j - i)));
            i = j;
        }
        return tokens;
    }

    // Quote-aware split: a field wrapped in double quotes may contain the delimiter;
    // a doubled quote inside a quoted field is a literal quote.
    std::string cur;
    bool inQuotes = false;
    bool wasQuoted = false;
    auto finishField = [&]() {
        tokens.push_back(wasQuoted ? cur : trimAscii(cur));
        cur.clear();
        wasQuoted = false;
    };
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    cur.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.push_back(ch);
            }
        } else if (ch == '"' && trimAscii(cur).empty()) {
            cur.clear();
            inQuotes = true;
            wasQuoted = true;
        } else if (ch == delim) {
            finishField();
        } else {
            cur.push_back(ch);
        }
    }
    finishField();
    return tokens;
}

Result<VectorImportResult> importCsvLike(Project& project,
                                         const std::string& bytes,
                                         VectorFileFormat fmt,
                                         const ImportExportSettings& settings) {
    VectorImportResult result;
    result.detectedFormat = fmt;
    CoordTransformer xf{settings, 0, true};

    std::istringstream iss(bytes);
    std::string rawLine;
    bool delimiterDetected = false;
    char delim = ',';
    bool firstDataRowChecked = false;
    int rejectedRows = 0;
    int noElevSkipped = 0;
    const double noElevThreshold = xf.transformElevation(kNoElevationSentinel);

    const std::string fallbackLayer =
        settings.importAsContours
            ? builtInLayerName(BuiltInLayerId::Elevations)
            : settings.defaultLayer;

    struct GroupData {
        std::vector<Point2D> pts;
        std::vector<double> zs;
    };
    std::vector<std::string> groupOrder;
    std::unordered_map<std::string, GroupData> groups;

    while (std::getline(iss, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.pop_back();
        }
        const std::string line = trimAscii(rawLine);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (!delimiterDetected) {
            delim = detectDelimiter(line);
            delimiterDetected = true;
        }
        const auto tokens = splitDelimited(line, delim);
        if (tokens.empty()) {
            continue;
        }

        if (settings.csvGroupedById) {
            if (tokens.size() < 3) {
                if (firstDataRowChecked) {
                    ++rejectedRows;
                }
                firstDataRowChecked = true;
                continue;
            }
            double rx = 0.0, ry = 0.0;
            const bool validXY = parseDelimitedNumber(tokens[1], delim, rx) &&
                                 parseDelimitedNumber(tokens[2], delim, ry);
            if (!firstDataRowChecked) {
                firstDataRowChecked = true;
                if (!validXY) {
                    continue;  // Header row
                }
            }
            if (!validXY) {
                ++rejectedRows;
                continue;
            }
            const std::string& groupId = tokens[0];
            auto [it, inserted] = groups.try_emplace(groupId);
            if (inserted) {
                groupOrder.push_back(groupId);
            }
            it->second.pts.push_back(xf.transform(rx, ry));
            if (tokens.size() >= 4) {
                double rz = 0.0;
                if (parseDelimitedNumber(tokens[3], delim, rz)) {
                    it->second.zs.push_back(xf.transformElevation(rz));
                }
            }
        } else {
            if (tokens.size() < 2) {
                if (firstDataRowChecked) {
                    ++rejectedRows;
                }
                firstDataRowChecked = true;
                continue;
            }
            double rx = 0.0, ry = 0.0;
            const bool validXY = parseDelimitedNumber(tokens[0], delim, rx) &&
                                 parseDelimitedNumber(tokens[1], delim, ry);
            if (!firstDataRowChecked) {
                firstDataRowChecked = true;
                if (!validXY) {
                    continue;  // Header row
                }
            }
            if (!validXY) {
                ++rejectedRows;
                continue;
            }
            const Point2D pt = xf.transform(rx, ry);
            bool hasZ = false;
            double z = xf.transformElevation(settings.defaultContourHeightM);
            std::string label;
            if (tokens.size() >= 3) {
                double rz = 0.0;
                if (parseDelimitedNumber(tokens[2], delim, rz)) {
                    z = xf.transformElevation(rz);
                    hasZ = true;
                    if (tokens.size() >= 4) {
                        label = tokens[3];
                    }
                } else {
                    label = tokens[2];
                }
            }

            if (hasZ && z <= noElevThreshold) {
                ++noElevSkipped;
                continue;
            }
            if (settings.importAsContours || hasZ || fmt == VectorFileFormat::Xyz) {
                SpotHeightEntity sh;
                sh.base.layer = ensureLayer(project, "", fallbackLayer, EntityType::SpotHeight);
                sh.base.userAttributes = label;
                sh.position = pt;
                sh.heightM = z;
                const EntityId id = project.addEntity(sh);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
                ++result.spotHeightsCreated;
            } else {
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, "", fallbackLayer, EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Point;
                g.points = {pt};
                g.text = label;
                const EntityId id = project.addEntity(g);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
            }
        }
    }

    if (settings.csvGroupedById) {
        for (const auto& groupId : groupOrder) {
            const auto& g = groups[groupId];
            if (g.pts.empty()) {
                continue;
            }
            double elev = xf.transformElevation(settings.defaultContourHeightM);
            if (!g.zs.empty()) {
                elev = g.zs.front();
            }
            if (elev <= noElevThreshold) {
                ++noElevSkipped;
                continue;
            }
            if (g.pts.size() >= 2) {
                ContourEntity c;
                c.base.layer = ensureLayer(project, "", fallbackLayer, EntityType::Contour);
                c.base.userAttributes = groupId;
                c.vertices = g.pts;
                c.heightM = elev;
                const EntityId id = project.addEntity(c);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
                ++result.contoursCreated;
            } else {
                SpotHeightEntity sh;
                sh.base.layer = ensureLayer(project, "", fallbackLayer, EntityType::SpotHeight);
                sh.base.userAttributes = groupId;
                sh.position = g.pts.front();
                sh.heightM = elev;
                const EntityId id = project.addEntity(sh);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
                ++result.spotHeightsCreated;
            }
        }
    }

    addNoElevationDiagnostic(result, noElevSkipped);
    if (result.entitiesImported == 0) {
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError,
            "No data rows could be imported (" + std::to_string(rejectedRows + noElevSkipped) +
                " row(s) rejected). Check the delimiter (',', ';', TAB, space) and the "
                "decimal separator: with ';' or TAB both '12.5' and '12,5' are accepted.",
            result.diagnostics);
    }
    if (rejectedRows > 0) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::ParseError;
        d.ruleId = "IMPORT-CSV-ROWS";
        d.message = std::to_string(rejectedRows) + " row(s) could not be parsed and were skipped.";
        result.diagnostics.push_back(std::move(d));
    }
    result.utmZoneUsed = xf.utmZoneUsed;
    result.utmNorthernHemisphere = xf.utmNorthernHemisphere;
    return Result<VectorImportResult>::success(std::move(result));
}

// CSV field for export: quoted when it contains a delimiter, quote or line break
// (line breaks are flattened to a space so every record stays on one line).
std::string csvField(const std::string& v, char sep) {
    std::string flat = v;
    for (char& ch : flat) {
        if (ch == '\r' || ch == '\n') {
            ch = ' ';
        }
    }
    if (flat.find(sep) == std::string::npos && flat.find('"') == std::string::npos &&
        flat.find(',') == std::string::npos && flat.find(';') == std::string::npos) {
        return flat;
    }
    std::string out = "\"";
    for (char ch : flat) {
        if (ch == '"') {
            out.push_back('"');
        }
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

std::string buildCsvBytes(const Project& project,
                          const VectorExportOptions& options,
                          bool isXyz) {
    const auto visibleSet = buildVisibleLayerSet(project);
    // D-R2-1: junction Z from the shared resolver (user-set / terrain / 0), one per export.
    const NodeElevationResolver elevations(project);
    auto conv = [&](double m) -> double {
        return convertLength(m, LengthUnit::Meter, options.targetUnit);
    };

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    if (!isXyz) {
        oss << "X,Y,Z,Label\n";
    }
    const char sep = isXyz ? ' ' : ',';

    auto emitRow = [&](const Point2D& pt, double z, const std::string& label) {
        oss << formatCoord(conv(pt.x)) << sep
            << formatCoord(conv(pt.y)) << sep
            << formatCoord(conv(z));
        if (!isXyz) {
            oss << sep << csvField(label, sep);
        }
        oss << "\n";
    };

    for (const auto& [id, ent] : project.entities) {
        const EntityBase& base = getEntityBase(ent);
        if (!isLayerExportable(project, visibleSet, base.layer, options.visibleLayersOnly)) {
            continue;
        }
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                    emitRow(e.position, e.heightM, e.base.userAttributes);
                } else if constexpr (std::is_same_v<T, ContourEntity>) {
                    for (const auto& v : e.vertices) {
                        emitRow(v, e.heightM, "CONTOUR_" + std::to_string(id));
                    }
                } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    for (const auto& p : e.points) {
                        emitRow(p, 0.0, e.text);
                    }
                } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                    emitRow(e.position, 0.0, e.name);
                } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                    emitRow(e.position, 0.0, e.zoneName);
                } else if constexpr (std::is_same_v<T, OutletEntity>) {
                    emitRow(e.position, 0.0, "OUTLET_" + std::to_string(id));
                } else if constexpr (std::is_same_v<T, PumpEntity>) {
                    emitRow(e.position, 0.0, "PUMP_" + std::to_string(id));
                } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                    emitRow(e.position, elevations.resolve(id), "JCT_" + std::to_string(id));
                }
            },
            ent);
    }

    return oss.str();
}

// ---------- Binary SHP Import ----------

Result<VectorImportResult> importShp(Project& project,
                                     const std::filesystem::path& shpPath,
                                     const std::string& bytes,
                                     const ImportExportSettings& settings) {
    if (bytes.size() < 100) {
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError, "Shapefile is shorter than 100-byte header.");
    }
    const auto* raw = reinterpret_cast<const unsigned char*>(bytes.data());
    const std::uint32_t fileCode = readBeU32(raw);
    if (fileCode != 9994) {
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError, "Invalid Shapefile magic code (expected 9994).");
    }

    const std::filesystem::path dbfPath = findSiblingFileCaseInsensitive(shpPath, ".dbf");
    const std::string elevKey = toUpperAscii(settings.elevationAttributeField);
    const std::string layerKey = toUpperAscii(settings.layerAttributeField);
    const std::string labelKey = toUpperAscii(settings.labelAttributeField);
    const DbfTable dbf = readDbfFile(dbfPath, {elevKey, layerKey, labelKey});

    const std::string fallbackLayer =
        settings.importAsContours
            ? builtInLayerName(BuiltInLayerId::Elevations)
            : settings.defaultLayer;

    VectorImportResult result;
    result.detectedFormat = VectorFileFormat::Shp;
    CoordTransformer xf{settings, 0, true};
    if (!dbf.error.empty()) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::ParseError;
        d.ruleId = "IMPORT-DBF";
        d.message = dbf.error + " Attributes were ignored; geometry was imported without them.";
        result.diagnostics.push_back(std::move(d));
    }

    std::size_t pos = 100;
    std::size_t recIndex = 0;
    int noElevSkipped = 0;
    const double noElevThreshold = xf.transformElevation(kNoElevationSentinel);

    while (pos + 8 <= bytes.size()) {
        (void)readBeU32(raw + pos);  // record number
        const std::uint32_t contentWords = readBeU32(raw + pos + 4);
        const std::size_t contentBytes = static_cast<std::size_t>(contentWords) * 2;
        pos += 8;
        if (pos + contentBytes > bytes.size() || contentBytes < 4) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::ParseError;
            d.ruleId = "IMPORT-SHP-CORRUPT";
            d.message = "Shapefile record " + std::to_string(recIndex + 1) +
                        " is truncated or has an invalid length; it and all following records were ignored.";
            result.diagnostics.push_back(std::move(d));
            break;
        }
        const unsigned char* rec = raw + pos;
        const std::int32_t shapeType = readLeI32(rec);

        std::string attrLayer;
        std::string attrLabel;
        double attrElev = settings.defaultContourHeightM;
        bool hasAttrElev = false;

        if (recIndex < dbf.records.size()) {
            const auto& row = dbf.records[recIndex];
            if (auto it = row.find(layerKey); it != row.end() && !it->second.empty()) {
                attrLayer = it->second;
            }
            if (auto it = row.find(labelKey); it != row.end() && !it->second.empty()) {
                attrLabel = it->second;
            }
            if (auto it = row.find(elevKey); it != row.end() && !it->second.empty()) {
                double ev = 0.0;
                if (parseDoubleStrict(it->second, ev)) {
                    attrElev = ev;
                    hasAttrElev = true;
                }
            }
        }

        if ((shapeType == 1 || shapeType == 11) && contentBytes >= 20) {
            const double rx = readLeDouble(rec + 4);
            const double ry = readLeDouble(rec + 12);
            double rz = attrElev;
            bool hasZ = hasAttrElev;
            if (shapeType == 11 && contentBytes >= 28) {
                rz = readLeDouble(rec + 20);
                hasZ = true;
            }
            const Point2D pt = xf.transform(rx, ry);
            const double z = xf.transformElevation(rz);

            if ((settings.importAsContours || hasZ) && z <= noElevThreshold) {
                ++noElevSkipped;
            } else if (settings.importAsContours || hasZ) {
                SpotHeightEntity sh;
                sh.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::SpotHeight);
                sh.base.userAttributes = attrLabel;
                sh.position = pt;
                sh.heightM = z;
                const EntityId id = project.addEntity(sh);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
                ++result.spotHeightsCreated;
            } else {
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Point;
                g.points = {pt};
                g.text = attrLabel;
                const EntityId id = project.addEntity(g);
                result.createdEntityIds.push_back(id);
                ++result.entitiesImported;
            }
        } else if ((shapeType == 3 || shapeType == 5 || shapeType == 13 || shapeType == 15) &&
                   contentBytes >= 44) {
            const bool isPolygon = (shapeType == 5 || shapeType == 15);
            const bool isZ = (shapeType == 13 || shapeType == 15);
            const std::int32_t numParts = readLeI32(rec + 36);
            const std::int32_t numPoints = readLeI32(rec + 40);
            if (numParts < 0 || numPoints < 0) {
                pos += contentBytes;
                ++recIndex;
                continue;
            }
            const std::size_t partsOffset = 44;
            const std::size_t ptsOffset = partsOffset + static_cast<std::size_t>(numParts) * 4;
            const std::size_t zOffset = ptsOffset + static_cast<std::size_t>(numPoints) * 16;
            if (zOffset > contentBytes) {
                pos += contentBytes;
                ++recIndex;
                continue;
            }

            std::vector<std::int32_t> partStarts;
            partStarts.reserve(static_cast<std::size_t>(numParts));
            for (std::int32_t p = 0; p < numParts; ++p) {
                partStarts.push_back(readLeI32(rec + partsOffset + static_cast<std::size_t>(p) * 4));
            }
            if (partStarts.empty() && numPoints > 0) {
                partStarts.push_back(0);
            }

            std::vector<Point2D> allPts;
            allPts.reserve(static_cast<std::size_t>(numPoints));
            for (std::int32_t i = 0; i < numPoints; ++i) {
                const std::size_t off = ptsOffset + static_cast<std::size_t>(i) * 16;
                const double rx = readLeDouble(rec + off);
                const double ry = readLeDouble(rec + off + 8);
                allPts.push_back(xf.transform(rx, ry));
            }

            std::vector<double> allZ;
            const std::size_t zArrayOffset = zOffset + 16;
            if (isZ && zArrayOffset + static_cast<std::size_t>(numPoints) * 8 <= contentBytes) {
                allZ.reserve(static_cast<std::size_t>(numPoints));
                for (std::int32_t i = 0; i < numPoints; ++i) {
                    const double rz = readLeDouble(rec + zArrayOffset + static_cast<std::size_t>(i) * 8);
                    allZ.push_back(xf.transformElevation(rz));
                }
            }

            for (std::size_t pi = 0; pi < partStarts.size(); ++pi) {
                const std::size_t startIdx = static_cast<std::size_t>(std::max(0, partStarts[pi]));
                const std::size_t endIdx =
                    (pi + 1 < partStarts.size())
                        ? static_cast<std::size_t>(std::max(0, partStarts[pi + 1]))
                        : allPts.size();
                if (startIdx >= endIdx || endIdx > allPts.size()) {
                    continue;
                }
                std::vector<Point2D> partPts(allPts.begin() + static_cast<std::ptrdiff_t>(startIdx),
                                             allPts.begin() + static_cast<std::ptrdiff_t>(endIdx));
                double elevM = xf.transformElevation(attrElev);
                if (!allZ.empty() && startIdx < allZ.size() && !hasAttrElev) {
                    elevM = allZ[startIdx];
                }

                if (settings.importAsContours && elevM <= noElevThreshold) {
                    ++noElevSkipped;
                } else if (settings.importAsContours) {
                    ContourEntity c;
                    c.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::Contour);
                    c.base.userAttributes = attrLabel;
                    c.vertices = std::move(partPts);
                    c.heightM = elevM;
                    const EntityId id = project.addEntity(c);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                    ++result.contoursCreated;
                } else {
                    GeometricPrimitiveEntity g;
                    g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                    g.base.userAttributes = attrLabel;
                    g.kind = isPolygon ? GeometricPrimitiveKind::Polygon : GeometricPrimitiveKind::Polyline;
                    g.closed = isPolygon;
                    g.points = std::move(partPts);
                    g.text = attrLabel;
                    const EntityId id = project.addEntity(g);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                }
            }
        }

        pos += contentBytes;
        ++recIndex;
    }

    addNoElevationDiagnostic(result, noElevSkipped);
    result.utmZoneUsed = xf.utmZoneUsed;
    result.utmNorthernHemisphere = xf.utmNorthernHemisphere;
    return Result<VectorImportResult>::success(std::move(result));
}

// ---------- Binary SHP Export (+ SHX + DBF) ----------

Status exportShpBundle(const Project& project,
                       const std::filesystem::path& shpPath,
                       const VectorExportOptions& options) {
    const auto visibleSet = buildVisibleLayerSet(project);
    // D-R2-1: junction Z from the shared resolver (user-set / terrain / 0), one per export.
    const NodeElevationResolver elevations(project);
    auto conv = [&](double m) -> double {
        return convertLength(m, LengthUnit::Meter, options.targetUnit);
    };

    struct PolyRecord {
        std::vector<Point3D> pts;
        std::string layer;
        double elev = 0.0;
        std::string label;
    };
    struct PtRecord {
        Point3D pt;
        std::string layer;
        std::string label;
    };

    std::vector<PolyRecord> polyRecs;
    std::vector<PtRecord> ptRecs;

    for (const auto& [id, ent] : project.entities) {
        const EntityBase& base = getEntityBase(ent);
        if (!isLayerExportable(project, visibleSet, base.layer, options.visibleLayersOnly)) {
            continue;
        }
        const std::string layer =
            base.layer.empty() ? defaultLayerForEntityType(getEntityType(ent)) : base.layer;

        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, ContourEntity>) {
                    if (e.vertices.size() >= 2) {
                        PolyRecord r;
                        r.layer = layer;
                        r.elev = conv(e.heightM);
                        r.label = e.base.userAttributes.empty()
                                      ? "CONTOUR_" + std::to_string(id)
                                      : e.base.userAttributes;
                        for (const auto& v : e.vertices) {
                            r.pts.push_back(Point3D{conv(v.x), conv(v.y), conv(e.heightM)});
                        }
                        polyRecs.push_back(std::move(r));
                    }
                } else if constexpr (std::is_same_v<T, PipeEntity>) {
                    const auto p1 = getNodePosition(project, e.startNodeId);
                    const auto p2 = getNodePosition(project, e.endNodeId);
                    if (p1.has_value() && p2.has_value()) {
                        PolyRecord r;
                        r.layer = layer;
                        r.label = "PIPE_" + std::to_string(id);
                        r.pts = {
                            Point3D{conv(p1->x), conv(p1->y), 0.0},
                            Point3D{conv(p2->x), conv(p2->y), 0.0}};
                        polyRecs.push_back(std::move(r));
                    }
                } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    if (e.kind == GeometricPrimitiveKind::Point && !e.points.empty()) {
                        ptRecs.push_back(PtRecord{
                            Point3D{conv(e.points[0].x), conv(e.points[0].y), 0.0},
                            layer, e.text});
                    } else if (e.points.size() >= 2) {
                        PolyRecord r;
                        r.layer = layer;
                        r.label = e.text;
                        for (const auto& p : e.points) {
                            r.pts.push_back(Point3D{conv(p.x), conv(p.y), 0.0});
                        }
                        if (e.closed && r.pts.size() >= 3) {
                            r.pts.push_back(r.pts.front());
                        }
                        polyRecs.push_back(std::move(r));
                    }
                } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), conv(e.heightM)},
                        layer, e.base.userAttributes});
                } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), 0.0},
                        layer, e.name});
                } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), 0.0},
                        layer, e.zoneName});
                } else if constexpr (std::is_same_v<T, OutletEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), 0.0},
                        layer, "OUTLET_" + std::to_string(id)});
                } else if constexpr (std::is_same_v<T, PumpEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), 0.0},
                        layer, "PUMP_" + std::to_string(id)});
                } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                    ptRecs.push_back(PtRecord{
                        Point3D{conv(e.position.x), conv(e.position.y), conv(elevations.resolve(id))},
                        layer, "JCT_" + std::to_string(id)});
                }
            },
            ent);
    }

    // A shapefile holds a single shape type: lines/polygons go to <name>.shp (PolyLineZ),
    // points go to <name>.shp when there are no lines, else to <name>_points.shp (PointZ).
    auto emitBundle = [&](const std::filesystem::path& outShpPath, bool writePolyLineZ) -> Status {
    const std::int32_t shapeType = writePolyLineZ ? 13 : 11;  // PolyLineZ or PointZ

    double xMin = 0.0, yMin = 0.0, xMax = 0.0, yMax = 0.0, zMin = 0.0, zMax = 0.0;
    bool boundsInit = false;
    auto expandBounds = [&](const Point3D& p) {
        if (!boundsInit) {
            xMin = xMax = p.x;
            yMin = yMax = p.y;
            zMin = zMax = p.z;
            boundsInit = true;
        } else {
            xMin = std::min(xMin, p.x);
            xMax = std::max(xMax, p.x);
            yMin = std::min(yMin, p.y);
            yMax = std::max(yMax, p.y);
            zMin = std::min(zMin, p.z);
            zMax = std::max(zMax, p.z);
        }
    };

    std::string shpBody;
    std::string shxBody;
    std::vector<std::tuple<std::string, double, std::string>> dbfAttrs;

    auto writeHeader = [&](std::string& dst, std::int32_t totalBytes) {
        dst.clear();
        dst.reserve(100);
        appendBeI32(dst, 9994);
        dst.append(20, '\0');
        appendBeI32(dst, totalBytes / 2);  // file length in 16-bit words
        appendLeI32(dst, 1000);
        appendLeI32(dst, shapeType);
        appendLeDouble(dst, xMin);
        appendLeDouble(dst, yMin);
        appendLeDouble(dst, xMax);
        appendLeDouble(dst, yMax);
        appendLeDouble(dst, zMin);
        appendLeDouble(dst, zMax);
        appendLeDouble(dst, 0.0);
        appendLeDouble(dst, 0.0);
    };

    std::int32_t recNum = 1;
    if (writePolyLineZ) {
        for (const auto& pr : polyRecs) {
            double bxMin = pr.pts[0].x, bxMax = pr.pts[0].x;
            double byMin = pr.pts[0].y, byMax = pr.pts[0].y;
            double bzMin = pr.pts[0].z, bzMax = pr.pts[0].z;
            for (const auto& p : pr.pts) {
                bxMin = std::min(bxMin, p.x);
                bxMax = std::max(bxMax, p.x);
                byMin = std::min(byMin, p.y);
                byMax = std::max(byMax, p.y);
                bzMin = std::min(bzMin, p.z);
                bzMax = std::max(bzMax, p.z);
                expandBounds(p);
            }

            const std::int32_t numPts = static_cast<std::int32_t>(pr.pts.size());
            const std::int32_t contentBytes =
                4 + 32 + 4 + 4 + 4 + numPts * 16 + 16 + numPts * 8;
            const std::int32_t offsetWords = static_cast<std::int32_t>((100 + shpBody.size()) / 2);
            appendBeI32(shxBody, offsetWords);
            appendBeI32(shxBody, contentBytes / 2);

            appendBeI32(shpBody, recNum++);
            appendBeI32(shpBody, contentBytes / 2);
            appendLeI32(shpBody, 13);
            appendLeDouble(shpBody, bxMin);
            appendLeDouble(shpBody, byMin);
            appendLeDouble(shpBody, bxMax);
            appendLeDouble(shpBody, byMax);
            appendLeI32(shpBody, 1);
            appendLeI32(shpBody, numPts);
            appendLeI32(shpBody, 0);
            for (const auto& p : pr.pts) {
                appendLeDouble(shpBody, p.x);
                appendLeDouble(shpBody, p.y);
            }
            appendLeDouble(shpBody, bzMin);
            appendLeDouble(shpBody, bzMax);
            for (const auto& p : pr.pts) {
                appendLeDouble(shpBody, p.z);
            }

            dbfAttrs.emplace_back(pr.layer, pr.elev, pr.label);
        }
    } else {
        for (const auto& ptRec : ptRecs) {
            expandBounds(ptRec.pt);
            constexpr std::int32_t contentBytes = 4 + 8 + 8 + 8 + 8;  // PointZ
            const std::int32_t offsetWords = static_cast<std::int32_t>((100 + shpBody.size()) / 2);
            appendBeI32(shxBody, offsetWords);
            appendBeI32(shxBody, contentBytes / 2);

            appendBeI32(shpBody, recNum++);
            appendBeI32(shpBody, contentBytes / 2);
            appendLeI32(shpBody, 11);
            appendLeDouble(shpBody, ptRec.pt.x);
            appendLeDouble(shpBody, ptRec.pt.y);
            appendLeDouble(shpBody, ptRec.pt.z);
            appendLeDouble(shpBody, 0.0);  // M value

            dbfAttrs.emplace_back(ptRec.layer, ptRec.pt.z, ptRec.label);
        }
    }

    std::string shpBytes;
    writeHeader(shpBytes, static_cast<std::int32_t>(100 + shpBody.size()));
    shpBytes.append(shpBody);

    std::string shxBytes;
    writeHeader(shxBytes, static_cast<std::int32_t>(100 + shxBody.size()));
    shxBytes.append(shxBody);

    const std::string dbfBytes = buildDbfBytes(dbfAttrs);

    std::filesystem::path shxPath = outShpPath;
    shxPath.replace_extension(".shx");
    std::filesystem::path dbfPath = outShpPath;
    dbfPath.replace_extension(".dbf");

    if (const Status st = atomicWriteBytes(outShpPath, shpBytes); !st.ok()) {
        return st;
    }
    if (const Status st = atomicWriteBytes(shxPath, shxBytes); !st.ok()) {
        return st;
    }
    if (const Status st = atomicWriteBytes(dbfPath, dbfBytes); !st.ok()) {
        return st;
    }
    return Status::success();
    };

    if (!polyRecs.empty() && !ptRecs.empty()) {
        if (const Status st = emitBundle(shpPath, true); !st.ok()) {
            return st;
        }
        std::filesystem::path ptsPath = shpPath;
        ptsPath.replace_filename(
            shpPath.stem().concat("_points").concat(shpPath.extension().native()));
        return emitBundle(ptsPath, false);
    }
    return emitBundle(shpPath, !polyRecs.empty());
}

// ---------- MIF (+ MID) Import ----------

// Parses a MIF header for its `Delimiter "x"` clause (before the Data line).
// Returns 0 when the header has no such clause (MapInfo default is TAB; see readMidFile).
char readMifDelimiter(const std::string& mifBytes) {
    std::istringstream iss(mifBytes);
    std::string line;
    while (std::getline(iss, line)) {
        const std::string t = trimAscii(line);
        const std::string up = toUpperAscii(t);
        if (up == "DATA" || up.rfind("DATA ", 0) == 0) {
            break;
        }
        if (up.rfind("DELIMITER", 0) == 0) {
            const std::size_t q1 = t.find('"');
            if (q1 != std::string::npos && q1 + 1 < t.size()) {
                if (t[q1 + 1] == '"') {
                    return 0;
                }
                return t[q1 + 1];
            }
            return 0;
        }
    }
    return 0;
}

// Reads a MID attribute file: quote-aware (embedded delimiters, doubled quotes and line breaks
// inside quoted fields) with the delimiter declared in the MIF header. Without a Delimiter
// clause the delimiter is TAB when the first record contains one, else ','.
std::vector<std::vector<std::string>> readMidFile(const std::filesystem::path& midPath,
                                                  char delimiter) {
    std::vector<std::vector<std::string>> rows;
    if (midPath.empty()) {
        return rows;
    }
    std::string bytes;
    if (!readAllBytes(midPath, bytes)) {
        return rows;
    }
    bytes = utf8::sanitizeUtf8(bytes);
    if (delimiter == 0) {
        const std::size_t eol = bytes.find('\n');
        const std::string_view first = std::string_view(bytes).substr(0, eol);
        delimiter = first.find('\t') != std::string_view::npos ? '\t' : ',';
    }

    std::vector<std::string> row;
    std::string cur;
    bool inQuotes = false;
    bool wasQuoted = false;
    bool rowHasContent = false;
    auto endField = [&]() {
        row.push_back(wasQuoted ? cur : trimAscii(cur));
        cur.clear();
        wasQuoted = false;
    };
    auto endRow = [&]() {
        endField();
        if (rowHasContent) {
            rows.push_back(std::move(row));
        }
        row.clear();
        rowHasContent = false;
    };
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const char ch = bytes[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < bytes.size() && bytes[i + 1] == '"') {
                    cur.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.push_back(ch);
            }
        } else if (ch == '"' && trimAscii(cur).empty()) {
            cur.clear();
            inQuotes = true;
            wasQuoted = true;
            rowHasContent = true;
        } else if (ch == delimiter) {
            endField();
            rowHasContent = true;
        } else if (ch == '\n') {
            endRow();
        } else if (ch == '\r') {
            // ignored (CRLF)
        } else {
            cur.push_back(ch);
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                rowHasContent = true;
            }
        }
    }
    if (!cur.empty() || !row.empty() || wasQuoted) {
        endRow();
    }
    return rows;
}

Result<VectorImportResult> importMif(Project& project,
                                     const std::filesystem::path& mifPath,
                                     const std::string& bytes,
                                     const ImportExportSettings& settings) {
    const std::filesystem::path midPath = findSiblingFileCaseInsensitive(mifPath, ".mid");
    const auto midRows = readMidFile(midPath, readMifDelimiter(bytes));

    VectorImportResult result;
    result.detectedFormat = VectorFileFormat::Mif;
    CoordTransformer xf{settings, 0, true};

    const std::string fallbackLayer =
        settings.importAsContours
            ? builtInLayerName(BuiltInLayerId::Elevations)
            : settings.defaultLayer;

    const std::string elevKey = toUpperAscii(settings.elevationAttributeField);
    const std::string layerKey = toUpperAscii(settings.layerAttributeField);
    const std::string labelKey = toUpperAscii(settings.labelAttributeField);

    constexpr int kMaxMifParts = 100000;
    constexpr int kMaxMifVertices = 1000000;

    std::istringstream iss(bytes);
    std::string rawLine;
    bool inData = false;
    bool inColumns = false;
    int columnsRemaining = 0;
    std::vector<std::string> colNamesUpper;
    std::size_t recIndex = 0;
    int subObjects = 0;      // remaining members of a COLLECTION (they share its MID row)
    int unsupportedObjects = 0;
    // Every MIF object (supported or not) owns exactly one MID row.
    auto advance = [&]() {
        if (subObjects > 0) {
            --subObjects;
        } else {
            ++recIndex;
        }
    };

    auto remainingBytes = [&]() -> std::size_t {
        const std::streampos pos = iss.tellg();
        if (pos < 0) {
            return 0;
        }
        const auto uPos = static_cast<std::size_t>(pos);
        return (uPos < bytes.size()) ? (bytes.size() - uPos) : 0;
    };

    auto failMifParse = [&](std::string message) -> Result<VectorImportResult> {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Error;
        d.code = ErrorCode::ParseError;
        d.ruleId = "MIF-INVALID-COUNT";
        d.message = message;
        result.diagnostics.push_back(std::move(d));
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError, std::move(message), result.diagnostics);
    };

    auto isValidMifVertexCount = [&](int nPts) -> bool {
        if (nPts < 0 || nPts > kMaxMifVertices) {
            return false;
        }
        const std::size_t rem = remainingBytes();
        return static_cast<std::size_t>(nPts) <= (rem / 3u) + 1u;
    };

    auto nextNonEmptyLine = [&](std::string& outLine) -> bool {
        while (std::getline(iss, outLine)) {
            if (!outLine.empty() && outLine.back() == '\r') {
                outLine.pop_back();
            }
            outLine = trimAscii(outLine);
            if (!outLine.empty()) {
                return true;
            }
        }
        return false;
    };

    auto lookupAttrs = [&](std::size_t idx,
                           std::string& layer,
                           std::string& label,
                           double& elev,
                           bool& hasElev) {
        layer.clear();
        label.clear();
        elev = settings.defaultContourHeightM;
        hasElev = false;
        if (idx >= midRows.size()) {
            return;
        }
        const auto& row = midRows[idx];
        for (std::size_t ci = 0; ci < colNamesUpper.size() && ci < row.size(); ++ci) {
            if (colNamesUpper[ci] == layerKey) {
                layer = row[ci];
            } else if (colNamesUpper[ci] == labelKey) {
                label = row[ci];
            } else if (colNamesUpper[ci] == elevKey) {
                double ev = 0.0;
                if (parseDoubleStrict(row[ci], ev)) {
                    elev = ev;
                    hasElev = true;
                }
            }
        }
    };

    while (nextNonEmptyLine(rawLine)) {
        const auto toks = splitDelimited(rawLine, ' ');
        if (toks.empty()) {
            continue;
        }
        const std::string kw = toUpperAscii(toks[0]);

        if (!inData) {
            if (kw == "COLUMNS" && toks.size() >= 2) {
                int cnt = 0;
                if (parseIntStrict(toks[1], cnt) && cnt > 0) {
                    inColumns = true;
                    columnsRemaining = cnt;
                }
                continue;
            }
            if (inColumns && columnsRemaining > 0) {
                colNamesUpper.push_back(toUpperAscii(toks[0]));
                --columnsRemaining;
                if (columnsRemaining == 0) {
                    inColumns = false;
                }
                continue;
            }
            if (kw == "DATA") {
                inData = true;
            }
            continue;
        }

        std::string attrLayer, attrLabel;
        double attrElev = settings.defaultContourHeightM;
        bool hasAttrElev = false;
        lookupAttrs(subObjects > 0 && recIndex > 0 ? recIndex - 1 : recIndex,
                    attrLayer, attrLabel, attrElev, hasAttrElev);

        if (kw == "POINT") {
            double rx = 0.0, ry = 0.0;
            if (toks.size() >= 3 && parseDoubleStrict(toks[1], rx) &&
                parseDoubleStrict(toks[2], ry)) {
                const Point2D pt = xf.transform(rx, ry);
                if (settings.importAsContours || hasAttrElev) {
                    SpotHeightEntity sh;
                    sh.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::SpotHeight);
                    sh.base.userAttributes = attrLabel;
                    sh.position = pt;
                    sh.heightM = xf.transformElevation(attrElev);
                    const EntityId id = project.addEntity(sh);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                    ++result.spotHeightsCreated;
                } else {
                    GeometricPrimitiveEntity g;
                    g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                    g.base.userAttributes = attrLabel;
                    g.kind = GeometricPrimitiveKind::Point;
                    g.points = {pt};
                    g.text = attrLabel;
                    const EntityId id = project.addEntity(g);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                }
            }
            advance();
        } else if (kw == "LINE") {
            double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
            if (toks.size() >= 5 &&
                parseDoubleStrict(toks[1], x1) && parseDoubleStrict(toks[2], y1) &&
                parseDoubleStrict(toks[3], x2) && parseDoubleStrict(toks[4], y2)) {
                const Point2D p1 = xf.transform(x1, y1);
                const Point2D p2 = xf.transform(x2, y2);
                if (settings.importAsContours) {
                    ContourEntity c;
                    c.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::Contour);
                    c.base.userAttributes = attrLabel;
                    c.vertices = {p1, p2};
                    c.heightM = xf.transformElevation(attrElev);
                    const EntityId id = project.addEntity(c);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                    ++result.contoursCreated;
                } else {
                    GeometricPrimitiveEntity g;
                    g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                    g.base.userAttributes = attrLabel;
                    g.kind = GeometricPrimitiveKind::SingleLine;
                    g.points = {p1, p2};
                    g.text = attrLabel;
                    const EntityId id = project.addEntity(g);
                    result.createdEntityIds.push_back(id);
                    ++result.entitiesImported;
                }
            }
            advance();
        } else if (kw == "PLINE") {
            int numParts = 1;
            int firstPartPts = 0;
            bool hasFirstPartPts = false;
            if (toks.size() >= 3 && toUpperAscii(toks[1]) == "MULTIPLE") {
                if (!parseIntStrict(toks[2], numParts) ||
                    numParts < 0 || numParts > kMaxMifParts) {
                    return failMifParse(
                        "Invalid MIF PLINE MULTIPLE part count: '" + toks[2] + "'.");
                }
            } else if (toks.size() >= 2) {
                if (!parseIntStrict(toks[1], firstPartPts)) {
                    return failMifParse(
                        "Invalid MIF PLINE vertex count: '" + toks[1] + "'.");
                }
                hasFirstPartPts = true;
            }
            for (int part = 0; part < numParts; ++part) {
                int nPts = 0;
                if (part == 0 && hasFirstPartPts) {
                    nPts = firstPartPts;
                } else {
                    std::string cntLine;
                    if (!nextNonEmptyLine(cntLine)) {
                        break;
                    }
                    if (!parseIntStrict(cntLine, nPts)) {
                        return failMifParse(
                            "Invalid MIF PLINE part vertex count: '" + cntLine + "'.");
                    }
                }
                if (!isValidMifVertexCount(nPts)) {
                    return failMifParse(
                        "MIF PLINE vertex count out of bounds or exceeds remaining input: " +
                        std::to_string(nPts) + ".");
                }
                std::vector<Point2D> pts;
                pts.reserve(static_cast<std::size_t>(nPts));
                for (int i = 0; i < nPts; ++i) {
                    std::string ptLine;
                    if (!nextNonEmptyLine(ptLine)) {
                        break;
                    }
                    const auto ptToks = splitDelimited(ptLine, ' ');
                    double rx = 0.0, ry = 0.0;
                    if (ptToks.size() >= 2 &&
                        parseDoubleStrict(ptToks[0], rx) &&
                        parseDoubleStrict(ptToks[1], ry)) {
                        pts.push_back(xf.transform(rx, ry));
                    }
                }
                if (!pts.empty()) {
                    if (settings.importAsContours) {
                        ContourEntity c;
                        c.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::Contour);
                        c.base.userAttributes = attrLabel;
                        c.vertices = std::move(pts);
                        c.heightM = xf.transformElevation(attrElev);
                        const EntityId id = project.addEntity(c);
                        result.createdEntityIds.push_back(id);
                        ++result.entitiesImported;
                        ++result.contoursCreated;
                    } else {
                        GeometricPrimitiveEntity g;
                        g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                        g.base.userAttributes = attrLabel;
                        g.kind = GeometricPrimitiveKind::Polyline;
                        g.points = std::move(pts);
                        g.text = attrLabel;
                        const EntityId id = project.addEntity(g);
                        result.createdEntityIds.push_back(id);
                        ++result.entitiesImported;
                    }
                }
            }
            advance();
        } else if (kw == "REGION" && toks.size() >= 2) {
            int numPolys = 0;
            if (!parseIntStrict(toks[1], numPolys) ||
                numPolys < 0 || numPolys > kMaxMifParts) {
                return failMifParse(
                    "Invalid MIF REGION polygon count: '" + toks[1] + "'.");
            }
            for (int part = 0; part < numPolys; ++part) {
                std::string cntLine;
                if (!nextNonEmptyLine(cntLine)) {
                    break;
                }
                int nPts = 0;
                if (!parseIntStrict(cntLine, nPts)) {
                    return failMifParse(
                        "Invalid MIF REGION vertex count: '" + cntLine + "'.");
                }
                if (!isValidMifVertexCount(nPts)) {
                    return failMifParse(
                        "MIF REGION vertex count out of bounds or exceeds remaining input: " +
                        std::to_string(nPts) + ".");
                }
                std::vector<Point2D> pts;
                pts.reserve(static_cast<std::size_t>(nPts));
                for (int i = 0; i < nPts; ++i) {
                    std::string ptLine;
                    if (!nextNonEmptyLine(ptLine)) {
                        break;
                    }
                    const auto ptToks = splitDelimited(ptLine, ' ');
                    double rx = 0.0, ry = 0.0;
                    if (ptToks.size() >= 2 &&
                        parseDoubleStrict(ptToks[0], rx) &&
                        parseDoubleStrict(ptToks[1], ry)) {
                        pts.push_back(xf.transform(rx, ry));
                    }
                }
                if (!pts.empty()) {
                    if (settings.importAsContours) {
                        ContourEntity c;
                        c.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::Contour);
                        c.base.userAttributes = attrLabel;
                        c.vertices = std::move(pts);
                        c.heightM = xf.transformElevation(attrElev);
                        const EntityId id = project.addEntity(c);
                        result.createdEntityIds.push_back(id);
                        ++result.entitiesImported;
                        ++result.contoursCreated;
                    } else {
                        GeometricPrimitiveEntity g;
                        g.base.layer = ensureLayer(project, attrLayer, fallbackLayer, EntityType::GeometricPrimitive);
                        g.base.userAttributes = attrLabel;
                        g.kind = GeometricPrimitiveKind::Polygon;
                        g.closed = true;
                        g.points = std::move(pts);
                        g.text = attrLabel;
                        const EntityId id = project.addEntity(g);
                        result.createdEntityIds.push_back(id);
                        ++result.entitiesImported;
                    }
                }
            }
            advance();
        } else if (kw == "ARC" || kw == "TEXT" || kw == "RECT" || kw == "ROUNDRECT" ||
                   kw == "ELLIPSE" || kw == "MULTIPOINT" || kw == "NONE") {
            // Not imported, but each owns a MID row: advance so later attributes stay aligned.
            ++unsupportedObjects;
            advance();
        } else if (kw == "COLLECTION") {
            ++unsupportedObjects;
            advance();
            int members = 0;
            if (toks.size() >= 2 && parseIntStrict(toks[1], members) && members > 0) {
                subObjects = members;
            }
        }
    }

    if (unsupportedObjects > 0) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::Ok;
        d.ruleId = "IMPORT-MIF-UNSUPPORTED";
        d.message = std::to_string(unsupportedObjects) +
                    " MIF object(s) of unsupported type (Arc/Text/Rect/Ellipse/Multipoint/Collection/None) were skipped.";
        result.diagnostics.push_back(std::move(d));
    }
    result.utmZoneUsed = xf.utmZoneUsed;
    result.utmNorthernHemisphere = xf.utmNorthernHemisphere;
    return Result<VectorImportResult>::success(std::move(result));
}

// ---------- Binary DWG Import & Export (LibreDWG 0.13.3) ----------

struct DwgDataGuard {
    Dwg_Data dwg{};
    bool active = false;

    DwgDataGuard() { std::memset(&dwg, 0, sizeof(dwg)); }
    ~DwgDataGuard() {
        if (active) {
            dwg_free(&dwg);
        }
    }
    DwgDataGuard(const DwgDataGuard&) = delete;
    DwgDataGuard& operator=(const DwgDataGuard&) = delete;
};

struct DwgPtrGuard {
    Dwg_Data* dwg = nullptr;

    explicit DwgPtrGuard(Dwg_Data* p) : dwg(p) {}
    ~DwgPtrGuard() {
        if (dwg != nullptr) {
            dwg_free(dwg);
            std::free(dwg);
        }
    }
    DwgPtrGuard(const DwgPtrGuard&) = delete;
    DwgPtrGuard& operator=(const DwgPtrGuard&) = delete;
};

// libredwg opens files with the narrow-character C runtime, so on Windows a path with
// non-ANSI characters cannot be handed to it (path::string() would throw or garble it).
// DwgIoPath yields a path libredwg can use: the path itself when it is plain ASCII, the 8.3
// short name when the file exists and has one, otherwise a temporary ASCII-named copy that is
// removed again by the destructor.
class DwgIoPath {
public:
    DwgIoPath() = default;
    DwgIoPath(const DwgIoPath&) = delete;
    DwgIoPath& operator=(const DwgIoPath&) = delete;
    ~DwgIoPath() {
        if (!temp_.empty()) {
            std::error_code ec;
            std::filesystem::remove(temp_, ec);
        }
    }

    // Prepares `source` (must exist) for reading.
    bool prepareRead(const std::filesystem::path& source, std::string& error) {
#ifdef _WIN32
        if (!isAscii(source)) {
            const std::filesystem::path shortPath = shortName(source);
            if (!shortPath.empty() && isAscii(shortPath)) {
                usable_ = shortPath;
                return true;
            }
            const std::filesystem::path tmp = uniqueTempFile(error);
            if (tmp.empty()) return false;
            temp_ = tmp;
            std::error_code ec;
            std::filesystem::copy_file(source, tmp, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                error = "Could not copy the DWG file to a temporary ASCII path: " + ec.message();
                return false;
            }
            usable_ = tmp;
            return true;
        }
#else
        (void)error;
#endif
        usable_ = source;
        return true;
    }

    // Prepares a scratch output file for `target`. `needsCopy()` tells whether the result has
    // to be copied to the real (non-ASCII) destination afterwards.
    bool prepareWrite(const std::filesystem::path& target, const std::filesystem::path& directOut,
                      std::string& error) {
#ifdef _WIN32
        if (!isAscii(directOut) || !isAscii(target)) {
            const std::filesystem::path tmp = uniqueTempFile(error);
            if (tmp.empty()) return false;
            temp_ = tmp;
            usable_ = tmp;
            needsCopy_ = true;
            return true;
        }
#else
        (void)target;
        (void)error;
#endif
        usable_ = directOut;
        return true;
    }

    [[nodiscard]] const std::filesystem::path& usable() const { return usable_; }
    [[nodiscard]] bool needsCopy() const { return needsCopy_; }

private:
#ifdef _WIN32
    static bool isAscii(const std::filesystem::path& p) {
        for (wchar_t c : p.native()) {
            if (c >= 0x80) return false;
        }
        return true;
    }
    static std::filesystem::path shortName(const std::filesystem::path& p) {
        const DWORD need = ::GetShortPathNameW(p.c_str(), nullptr, 0);
        if (need == 0) return {};
        std::wstring buf(need, L'\0');
        const DWORD got = ::GetShortPathNameW(p.c_str(), buf.data(), need);
        if (got == 0 || got >= need) return {};
        buf.resize(got);
        return std::filesystem::path(buf);
    }
    static std::filesystem::path uniqueTempFile(std::string& error) {
        std::vector<std::filesystem::path> dirs;
        std::error_code ec;
        const std::filesystem::path sys = std::filesystem::temp_directory_path(ec);
        if (!ec) {
            dirs.push_back(sys);
            const std::filesystem::path s = shortName(sys);
            if (!s.empty()) dirs.push_back(s);
        }
        {
            wchar_t pub[MAX_PATH] = {};
            const DWORD n = ::GetEnvironmentVariableW(L"PUBLIC", pub, MAX_PATH);
            if (n > 0 && n < MAX_PATH) dirs.emplace_back(pub);
        }
        dirs.emplace_back(L"C:\\Users\\Public");
        dirs.emplace_back(L"C:\\Windows\\Temp");
        static std::atomic<std::uint64_t> counter{0};
        for (const auto& d : dirs) {
            if (!isAscii(d)) continue;
            std::error_code dec;
            if (!std::filesystem::is_directory(d, dec) || dec) continue;
            return d / ("irrig_dwg_" + std::to_string(::GetCurrentProcessId()) + "_" +
                        std::to_string(counter.fetch_add(1)) + ".dwg");
        }
        error = "No ASCII-only temporary directory is available for the DWG file.";
        return {};
    }
#else
    static bool isAscii(const std::filesystem::path&) { return true; }
#endif

    std::filesystem::path usable_;
    std::filesystem::path temp_;
    bool needsCopy_ = false;
};

std::string stripMtextFormatting(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            const char next = raw[i + 1];
            if (next == 'P' || next == 'p') {
                out.push_back('\n');
                ++i;
                continue;
            }
            if (next == '{' || next == '}' || next == '\\') {
                out.push_back(next);
                ++i;
                continue;
            }
            // Skip inline formatting codes such as \f...;, \H...;, \C...;
            if (std::isalpha(static_cast<unsigned char>(next))) {
                const std::size_t semi = raw.find(';', i + 1);
                if (semi != std::string::npos && semi - i <= 64) {
                    i = semi;
                    continue;
                }
            }
        }
        if (raw[i] == '{' || raw[i] == '}') {
            continue;
        }
        out.push_back(raw[i]);
    }
    return trimAscii(out);
}

std::string dwgUtf8Field(void* entity, const char* dxfName, const char* fieldName, const char* fallback) {
    char* text = nullptr;
    int isNew = 0;
    if (dwg_dynapi_entity_utf8text(entity, dxfName, fieldName, &text, &isNew, nullptr) &&
        text != nullptr) {
        std::string result(text);
        if (isNew) {
            std::free(text);
        }
        return result;
    }
    return fallback != nullptr ? std::string(fallback) : std::string();
}

std::string dwgEntityLayerName(const Dwg_Data& dwg, const Dwg_Object_Entity* ent) {
    if (ent == nullptr || ent->layer == nullptr) {
        return "0";
    }
    const Dwg_Object* layerObj = dwg_resolve_handle_silent(&dwg, ent->layer->absolute_ref);
    if (layerObj != nullptr && layerObj->fixedtype == DWG_TYPE_LAYER &&
        layerObj->tio.object != nullptr && layerObj->tio.object->tio.LAYER != nullptr) {
        char* name = nullptr;
        int isNew = 0;
        if (dwg_dynapi_entity_utf8text(layerObj->tio.object->tio.LAYER, "LAYER", "name",
                                       &name, &isNew, nullptr) && name != nullptr) {
            std::string out(name);
            if (isNew) {
                std::free(name);
            }
            if (!out.empty()) {
                return out;
            }
        }
        if (layerObj->tio.object->tio.LAYER->name != nullptr) {
            std::string out(layerObj->tio.object->tio.LAYER->name);
            if (!out.empty()) {
                return out;
            }
        }
    }
    return "0";
}

std::string dwgEntityHandleHex(const Dwg_Object* obj) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::hex << std::uppercase << (obj != nullptr ? obj->handle.value : 0ULL);
    return oss.str();
}

std::string dwgEntityTypeName(const Dwg_Object* obj) {
    if (obj == nullptr) {
        return "UNKNOWN";
    }
    if (obj->dxfname != nullptr && obj->dxfname[0] != '\0') {
        return std::string(obj->dxfname);
    }
    if (obj->name != nullptr && obj->name[0] != '\0') {
        return std::string(obj->name);
    }
    return "TYPE_" + std::to_string(static_cast<int>(obj->fixedtype));
}

int dwgEntityAci(const Dwg_Object_Entity* ent) {
    if (ent == nullptr) {
        return 7;
    }
    const int idx = static_cast<int>(ent->color.index);
    return (idx >= 1 && idx <= 255) ? idx : 7;
}

std::string dwgBlockHeaderName(const Dwg_Data& dwg, BITCODE_H blockHeaderRef) {
    if (blockHeaderRef == nullptr) {
        return {};
    }
    const Dwg_Object* bhObj = dwg_resolve_handle_silent(&dwg, blockHeaderRef->absolute_ref);
    if (bhObj == nullptr || bhObj->fixedtype != DWG_TYPE_BLOCK_HEADER ||
        bhObj->tio.object == nullptr || bhObj->tio.object->tio.BLOCK_HEADER == nullptr) {
        return {};
    }
    char* name = nullptr;
    int isNew = 0;
    if (dwg_dynapi_entity_utf8text(bhObj->tio.object->tio.BLOCK_HEADER, "BLOCK_HEADER", "name",
                                   &name, &isNew, nullptr) && name != nullptr) {
        std::string out(name);
        if (isNew) {
            std::free(name);
        }
        return out;
    }
    if (bhObj->tio.object->tio.BLOCK_HEADER->name != nullptr) {
        return std::string(bhObj->tio.object->tio.BLOCK_HEADER->name);
    }
    return {};
}

int lengthUnitToDwgInsUnits(LengthUnit unit) {
    switch (unit) {
        case LengthUnit::Inch: return 1;
        case LengthUnit::Centimeter: return 5;
        case LengthUnit::Foot: return 2;
        case LengthUnit::Millimeter: return 4;
        case LengthUnit::Meter: return 6;
    }
    return 6;
}

std::string formatDwgReadErrorSummary(int err) {
    std::vector<std::string> parts;
    if (err & DWG_ERR_WRONGCRC) parts.emplace_back("WRONGCRC");
    if (err & DWG_ERR_NOTYETSUPPORTED) parts.emplace_back("NOTYETSUPPORTED");
    if (err & DWG_ERR_UNHANDLEDCLASS) parts.emplace_back("UNHANDLEDCLASS");
    if (err & DWG_ERR_INVALIDTYPE) parts.emplace_back("INVALIDTYPE");
    if (err & DWG_ERR_INVALIDHANDLE) parts.emplace_back("INVALIDHANDLE");
    if (err & DWG_ERR_INVALIDEED) parts.emplace_back("INVALIDEED");
    if (err & DWG_ERR_VALUEOUTOFBOUNDS) parts.emplace_back("VALUEOUTOFBOUNDS");
    if (err & DWG_ERR_CLASSESNOTFOUND) parts.emplace_back("CLASSESNOTFOUND");
    if (err & DWG_ERR_SECTIONNOTFOUND) parts.emplace_back("SECTIONNOTFOUND");
    if (err & DWG_ERR_PAGENOTFOUND) parts.emplace_back("PAGENOTFOUND");
    if (err & DWG_ERR_INTERNALERROR) parts.emplace_back("INTERNALERROR");
    if (err & DWG_ERR_INVALIDDWG) parts.emplace_back("INVALIDDWG");
    if (err & DWG_ERR_IOERROR) parts.emplace_back("IOERROR");
    if (err & DWG_ERR_OUTOFMEM) parts.emplace_back("OUTOFMEM");
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += "|";
        out += parts[i];
    }
    return out.empty() ? ("ERR_" + std::to_string(err)) : out;
}

Result<VectorImportResult> importDwg(Project& project,
                                     const std::filesystem::path& filePath,
                                     const ImportExportSettings& settings) {
    DwgDataGuard guard;
    guard.dwg.opts = 0;
    const std::string pathStr = utf8::pathToUtf8(filePath);
    DwgIoPath ioPath;
    {
        std::string prepErr;
        if (!ioPath.prepareRead(filePath, prepErr)) {
            return Result<VectorImportResult>::failure(
                ErrorCode::IoError,
                "Failed to read binary DWG file '" + pathStr + "': " + prepErr);
        }
    }
    const std::string readPath = ioPath.usable().string();
    const int readErr = dwg_read_file(readPath.c_str(), &guard.dwg);
    guard.active = true;

    if (readErr >= DWG_ERR_CRITICAL) {
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError,
            "Failed to read binary DWG file '" + pathStr + "': " +
                formatDwgReadErrorSummary(readErr));
    }

    VectorImportResult result;
    result.detectedFormat = VectorFileFormat::Dwg;
    if (readErr != DWG_NOERR) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::Ok;
        d.ruleId = "REQ-PERS-006";
        d.message = "Binary DWG opened with non-critical LibreDWG flags: " +
                    formatDwgReadErrorSummary(readErr);
        result.diagnostics.push_back(std::move(d));
    }

    CoordTransformer xf{settings, 0, true};
    const std::string fallbackLayer =
        settings.importAsContours
            ? builtInLayerName(BuiltInLayerId::Elevations)
            : settings.defaultLayer;

    // Import layers declared in DWG table so empty/referenced layers are registered.
    for (BITCODE_BL i = 0; i < guard.dwg.num_objects; ++i) {
        const Dwg_Object* obj = &guard.dwg.object[i];
        if (obj->supertype == DWG_SUPERTYPE_OBJECT && obj->fixedtype == DWG_TYPE_LAYER &&
            obj->tio.object != nullptr && obj->tio.object->tio.LAYER != nullptr) {
            const std::string layerName = dwgUtf8Field(
                obj->tio.object->tio.LAYER, "LAYER", "name",
                obj->tio.object->tio.LAYER->name);
            if (!layerName.empty()) {
                (void)ensureLayer(project, layerName, fallbackLayer,
                                  EntityType::GeometricPrimitive);
            }
        }
    }

    Dwg_Object* mspace = dwg_model_space_object(&guard.dwg);
    if (mspace == nullptr) {
        return Result<VectorImportResult>::failure(
            ErrorCode::ParseError,
            "Binary DWG file contains no Model Space block header: " + pathStr);
    }

    for (Dwg_Object* obj = get_first_owned_entity(mspace);
         obj != nullptr;
         obj = get_next_owned_entity(mspace, obj)) {
        if (obj->supertype != DWG_SUPERTYPE_ENTITY || obj->tio.entity == nullptr) {
            continue;
        }
        const Dwg_Object_Entity* ent = obj->tio.entity;
        const std::string layerName = dwgEntityLayerName(guard.dwg, ent);
        const ColorRgba color = aciToColor(dwgEntityAci(ent), settings.colorMap);

        auto pushUnsupported = [&]() {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::Ok;
            d.ruleId = "REQ-PERS-006";
            d.message = "Unsupported DWG entity '" + dwgEntityTypeName(obj) +
                        "' (handle 0x" + dwgEntityHandleHex(obj) +
                        ", layer '" + layerName + "') was skipped.";
            result.diagnostics.push_back(std::move(d));
        };

        auto pushInvalid = [&]() {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::InvalidArgument;
            d.ruleId = "DWG-ENTITY-INVALID";
            d.message = "Skipped malformed DWG entity '" + dwgEntityTypeName(obj) +
                        "' (handle 0x" + dwgEntityHandleHex(obj) + ", layer '" + layerName +
                        "'): non-finite coordinate/angle or non-positive radius.";
            result.diagnostics.push_back(std::move(d));
        };

        auto addPolylinePoints = [&](const std::vector<Point2D>& rawPts,
                                     bool closed,
                                     double elevRaw,
                                     bool hasElev) {
            if (rawPts.size() < 2) {
                return;
            }
            if (settings.importAsContours) {
                ContourEntity c;
                c.base.layer = ensureLayer(project, layerName, fallbackLayer, EntityType::Contour);
                c.vertices = rawPts;
                c.heightM = xf.transformElevation(hasElev ? elevRaw : settings.defaultContourHeightM);
                result.createdEntityIds.push_back(project.addEntity(c));
                ++result.entitiesImported;
                ++result.contoursCreated;
            } else {
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Polyline;
                g.points = rawPts;
                g.closed = closed;
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
            }
        };

        switch (obj->fixedtype) {
            case DWG_TYPE_LINE: {
                const Dwg_Entity_LINE* ln = ent->tio.LINE;
                if (ln == nullptr) { pushUnsupported(); break; }
                const Point2D p1 = xf.transform(ln->start.x, ln->start.y);
                const Point2D p2 = xf.transform(ln->end.x, ln->end.y);
                if (settings.importAsContours) {
                    ContourEntity c;
                    c.base.layer = ensureLayer(project, layerName, fallbackLayer, EntityType::Contour);
                    c.vertices = {p1, p2};
                    const double z = std::abs(ln->start.z) > 1e-12
                                         ? ln->start.z
                                         : settings.defaultContourHeightM;
                    c.heightM = xf.transformElevation(z);
                    result.createdEntityIds.push_back(project.addEntity(c));
                    ++result.entitiesImported;
                    ++result.contoursCreated;
                } else {
                    GeometricPrimitiveEntity g;
                    g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                               EntityType::GeometricPrimitive);
                    g.kind = GeometricPrimitiveKind::SingleLine;
                    g.points = {p1, p2};
                    g.color = color;
                    result.createdEntityIds.push_back(project.addEntity(g));
                    ++result.entitiesImported;
                }
                break;
            }
            case DWG_TYPE_LWPOLYLINE: {
                const Dwg_Entity_LWPOLYLINE* pl = ent->tio.LWPOLYLINE;
                if (pl == nullptr || pl->points == nullptr || pl->num_points < 2) {
                    pushUnsupported();
                    break;
                }
                // flag bit 512 = closed (bit 1 means "has extrusion", NOT closed).
                const bool closed = (pl->flag & 512) != 0;
                const ExtrusionKind lwKind =
                    classifyExtrusion(pl->extrusion.x, pl->extrusion.y, pl->extrusion.z);
                if (lwKind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG LWPOLYLINE", layerName));
                    break;
                }
                const double flipX = (pl->extrusion.z < 0.0) ? -1.0 : 1.0;
                std::vector<Point3D> rawVerts;
                std::vector<double> rawBulges(pl->num_points, 0.0);
                rawVerts.reserve(pl->num_points);
                for (BITCODE_BL vi = 0; vi < pl->num_points; ++vi) {
                    rawVerts.push_back(Point3D{flipX * pl->points[vi].x, pl->points[vi].y, 0.0});
                    if (pl->bulges != nullptr && vi < pl->num_bulges) {
                        rawBulges[vi] = flipX * pl->bulges[vi];
                    }
                }
                std::vector<Point2D> pts;
                for (const auto& v : expandBulges(rawVerts, rawBulges, closed)) {
                    pts.push_back(xf.transform(v.x, v.y));
                }
                const bool hasElev = (pl->flag & 8) != 0 || std::abs(pl->elevation) > 1e-12;
                addPolylinePoints(pts, closed, pl->elevation, hasElev);
                break;
            }
            case DWG_TYPE_POLYLINE_2D: {
                const Dwg_Entity_POLYLINE_2D* pl = ent->tio.POLYLINE_2D;
                if (pl == nullptr) { pushUnsupported(); break; }
                const ExtrusionKind p2Kind =
                    classifyExtrusion(pl->extrusion.x, pl->extrusion.y, pl->extrusion.z);
                if (p2Kind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG POLYLINE_2D", layerName));
                    break;
                }
                const double p2FlipX = (p2Kind == ExtrusionKind::Mirrored) ? -1.0 : 1.0;
                std::vector<Point2D> pts;
                for (BITCODE_BL vi = 0; vi < pl->num_owned; ++vi) {
                    if (pl->vertex == nullptr || pl->vertex[vi] == nullptr) continue;
                    const Dwg_Object* vObj =
                        dwg_resolve_handle_silent(&guard.dwg, pl->vertex[vi]->absolute_ref);
                    if (vObj != nullptr && vObj->fixedtype == DWG_TYPE_VERTEX_2D &&
                        vObj->tio.entity != nullptr && vObj->tio.entity->tio.VERTEX_2D != nullptr) {
                        const auto* v = vObj->tio.entity->tio.VERTEX_2D;
                        pts.push_back(xf.transform(p2FlipX * v->point.x, v->point.y));
                    }
                }
                if (pts.size() < 2) { pushUnsupported(); break; }
                const bool closed = (pl->flag & 1) != 0;
                const bool hasElev = std::abs(pl->elevation) > 1e-12;
                addPolylinePoints(pts, closed, pl->elevation, hasElev);
                break;
            }
            case DWG_TYPE_POLYLINE_3D: {
                const Dwg_Entity_POLYLINE_3D* pl = ent->tio.POLYLINE_3D;
                if (pl == nullptr) { pushUnsupported(); break; }
                std::vector<Point2D> pts;
                double firstZ = 0.0;
                bool hasZ = false;
                for (BITCODE_BL vi = 0; vi < pl->num_owned; ++vi) {
                    if (pl->vertex == nullptr || pl->vertex[vi] == nullptr) continue;
                    const Dwg_Object* vObj =
                        dwg_resolve_handle_silent(&guard.dwg, pl->vertex[vi]->absolute_ref);
                    if (vObj != nullptr && vObj->fixedtype == DWG_TYPE_VERTEX_3D &&
                        vObj->tio.entity != nullptr && vObj->tio.entity->tio.VERTEX_3D != nullptr) {
                        const auto* v = vObj->tio.entity->tio.VERTEX_3D;
                        if (!hasZ) {
                            firstZ = v->point.z;
                            hasZ = std::abs(firstZ) > 1e-12;
                        }
                        pts.push_back(xf.transform(v->point.x, v->point.y));
                    }
                }
                if (pts.size() < 2) { pushUnsupported(); break; }
                const bool closed = (pl->flag & 1) != 0;
                addPolylinePoints(pts, closed, firstZ, hasZ);
                break;
            }
            case DWG_TYPE_CIRCLE: {
                const Dwg_Entity_CIRCLE* ci = ent->tio.CIRCLE;
                if (ci == nullptr) { pushUnsupported(); break; }
                if (!std::isfinite(ci->center.x) || !std::isfinite(ci->center.y) ||
                    !std::isfinite(ci->radius) || ci->radius <= 0.0) {
                    pushInvalid();
                    break;
                }
                const ExtrusionKind ciKind =
                    classifyExtrusion(ci->extrusion.x, ci->extrusion.y, ci->extrusion.z);
                if (ciKind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG CIRCLE", layerName));
                    break;
                }
                const double flipX = (ciKind == ExtrusionKind::Mirrored) ? -1.0 : 1.0;
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Circle;
                g.points = {xf.transform(flipX * ci->center.x, ci->center.y)};
                g.radiusA = xf.transformElevation(ci->radius);
                g.radiusB = g.radiusA;
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            case DWG_TYPE_ARC: {
                const Dwg_Entity_ARC* ar = ent->tio.ARC;
                if (ar == nullptr) { pushUnsupported(); break; }
                if (!std::isfinite(ar->center.x) || !std::isfinite(ar->center.y) ||
                    !std::isfinite(ar->radius) || ar->radius <= 0.0 ||
                    !std::isfinite(ar->start_angle) || !std::isfinite(ar->end_angle)) {
                    pushInvalid();
                    break;
                }
                // Extrusion (0,0,-1): OCS X axis points to -X, so the arc is mirrored in WCS.
                const ExtrusionKind arKind =
                    classifyExtrusion(ar->extrusion.x, ar->extrusion.y, ar->extrusion.z);
                if (arKind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG ARC", layerName));
                    break;
                }
                const bool flipArc = arKind == ExtrusionKind::Mirrored;
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Arc;
                g.points = {xf.transform(flipArc ? -ar->center.x : ar->center.x, ar->center.y)};
                g.radiusA = xf.transformElevation(ar->radius);
                g.radiusB = g.radiusA;
                const double arcStartRad = flipArc ? kPi - ar->end_angle : ar->start_angle;
                const double arcEndRad = flipArc ? kPi - ar->start_angle : ar->end_angle;
                const double startDeg = arcStartRad * (180.0 / kPi);
                const double endDeg = arcEndRad * (180.0 / kPi);
                double incDeg = std::fmod(endDeg - startDeg, 360.0);
                if (incDeg <= 0.0) {
                    incDeg += 360.0;
                }
                g.startAngleDeg = startDeg;
                g.includedAngleDeg = incDeg;
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            case DWG_TYPE_ELLIPSE: {
                const Dwg_Entity_ELLIPSE* el = ent->tio.ELLIPSE;
                if (el == nullptr) { pushUnsupported(); break; }
                if (!std::isfinite(el->center.x) || !std::isfinite(el->center.y) ||
                    !std::isfinite(el->sm_axis.x) || !std::isfinite(el->sm_axis.y) ||
                    !std::isfinite(el->axis_ratio) || el->axis_ratio <= 0.0 ||
                    std::hypot(el->sm_axis.x, el->sm_axis.y) <= 0.0 ||
                    !std::isfinite(el->start_angle) || !std::isfinite(el->end_angle)) {
                    pushInvalid();
                    break;
                }
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Ellipse;
                g.points = {xf.transform(el->center.x, el->center.y)};
                const double majorLen = std::hypot(el->sm_axis.x, el->sm_axis.y);
                g.radiusA = xf.transformElevation(majorLen);
                g.radiusB = g.radiusA * std::max(0.0, el->axis_ratio);
                g.rotationDeg = std::atan2(el->sm_axis.y, el->sm_axis.x) * (180.0 / kPi);
                const double startDeg = el->start_angle * (180.0 / kPi);
                const double endDeg = el->end_angle * (180.0 / kPi);
                double incDeg = std::fmod(endDeg - startDeg, 360.0);
                if (incDeg <= 0.0) {
                    incDeg += 360.0;
                }
                g.startAngleDeg = startDeg;
                g.includedAngleDeg = incDeg;
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            case DWG_TYPE_POINT: {
                const Dwg_Entity_POINT* pt = ent->tio.POINT;
                if (pt == nullptr) { pushUnsupported(); break; }
                const Point2D p = xf.transform(pt->x, pt->y);
                if (settings.importAsContours) {
                    SpotHeightEntity sh;
                    sh.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                                EntityType::SpotHeight);
                    sh.position = p;
                    sh.heightM = xf.transformElevation(
                        std::abs(pt->z) > 1e-12 ? pt->z : settings.defaultContourHeightM);
                    result.createdEntityIds.push_back(project.addEntity(sh));
                    ++result.entitiesImported;
                    ++result.spotHeightsCreated;
                } else {
                    GeometricPrimitiveEntity g;
                    g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                               EntityType::GeometricPrimitive);
                    g.kind = GeometricPrimitiveKind::Point;
                    g.points = {p};
                    g.color = color;
                    result.createdEntityIds.push_back(project.addEntity(g));
                    ++result.entitiesImported;
                }
                break;
            }
            case DWG_TYPE_TEXT: {
                Dwg_Entity_TEXT* tx = ent->tio.TEXT;
                if (tx == nullptr) { pushUnsupported(); break; }
                const ExtrusionKind txKind =
                    classifyExtrusion(tx->extrusion.x, tx->extrusion.y, tx->extrusion.z);
                if (txKind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG TEXT", layerName));
                    break;
                }
                const bool txMirror = txKind == ExtrusionKind::Mirrored;
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Text;
                g.points = {xf.transform(txMirror ? -tx->ins_pt.x : tx->ins_pt.x, tx->ins_pt.y)};
                g.text = dwgUtf8Field(tx, "TEXT", "text_value", tx->text_value);
                g.textHeightM = std::max(0.01, xf.transformElevation(tx->height));
                g.rotationDeg = txMirror ? 180.0 - tx->rotation * (180.0 / kPi)
                                         : tx->rotation * (180.0 / kPi);
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            case DWG_TYPE_MTEXT: {
                Dwg_Entity_MTEXT* mt = ent->tio.MTEXT;
                if (mt == nullptr) { pushUnsupported(); break; }
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Text;
                g.points = {xf.transform(mt->ins_pt.x, mt->ins_pt.y)};
                g.text = stripMtextFormatting(dwgUtf8Field(mt, "MTEXT", "text", mt->text));
                g.textHeightM = std::max(0.01, xf.transformElevation(mt->text_height));
                if (std::hypot(mt->x_axis_dir.x, mt->x_axis_dir.y) > 1e-12) {
                    g.rotationDeg = std::atan2(mt->x_axis_dir.y, mt->x_axis_dir.x) * (180.0 / kPi);
                }
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            case DWG_TYPE_INSERT: {
                const Dwg_Entity_INSERT* ins = ent->tio.INSERT;
                if (ins == nullptr) { pushUnsupported(); break; }
                const ExtrusionKind insKind =
                    classifyExtrusion(ins->extrusion.x, ins->extrusion.y, ins->extrusion.z);
                if (insKind == ExtrusionKind::Tilted) {
                    result.diagnostics.push_back(
                        makeTiltedExtrusionDiagnostic("DWG INSERT", layerName));
                    break;
                }
                const bool insMirror = insKind == ExtrusionKind::Mirrored;
                GeometricPrimitiveEntity g;
                g.base.layer = ensureLayer(project, layerName, fallbackLayer,
                                           EntityType::GeometricPrimitive);
                g.kind = GeometricPrimitiveKind::Symbol;
                g.points = {xf.transform(insMirror ? -ins->ins_pt.x : ins->ins_pt.x, ins->ins_pt.y)};
                std::string blockName = dwgBlockHeaderName(guard.dwg, ins->block_header);
                if (blockName.empty() && ins->block_name != nullptr) {
                    blockName = std::string(ins->block_name);
                }
                g.styleName = blockName.empty() ? std::string("SYMBOL") : blockName;
                g.rotationDeg = insMirror ? 180.0 - ins->rotation * (180.0 / kPi)
                                          : ins->rotation * (180.0 / kPi);
                g.color = color;
                result.createdEntityIds.push_back(project.addEntity(g));
                ++result.entitiesImported;
                break;
            }
            default:
                pushUnsupported();
                break;
        }
    }

    result.utmZoneUsed = xf.utmZoneUsed;
    result.utmNorthernHemisphere = xf.utmNorthernHemisphere;
    return Result<VectorImportResult>::success(std::move(result));
}

Status exportDwg(const Project& project,
                 const std::filesystem::path& filePath,
                 const VectorExportOptions& options) {
    const bool isImperial = (options.targetUnit == LengthUnit::Foot ||
                             options.targetUnit == LengthUnit::Inch);
    Dwg_Data* dwg = dwg_new_Document(R_2000, isImperial ? 1 : 0, 0);
    if (dwg == nullptr) {
        return Status::failure(ErrorCode::IoError,
                               "Failed to allocate LibreDWG document for export.");
    }
    DwgPtrGuard guard(dwg);

    dwg->header_vars.INSUNITS = static_cast<BITCODE_BS>(lengthUnitToDwgInsUnits(options.targetUnit));

    Dwg_Object* mspaceObj = dwg_model_space_object(dwg);
    if (mspaceObj == nullptr || mspaceObj->tio.object == nullptr ||
        mspaceObj->tio.object->tio.BLOCK_HEADER == nullptr) {
        return Status::failure(ErrorCode::IoError,
                               "Failed to initialize Model Space in LibreDWG document.");
    }
    Dwg_Object_BLOCK_HEADER* mspace = mspaceObj->tio.object->tio.BLOCK_HEADER;

    const auto visibleSet = buildVisibleLayerSet(project);
    // D-R2-1: junction Z from the shared resolver (user-set / terrain / 0), one per export.
    const NodeElevationResolver elevations(project);
    auto conv = [&](double meters) {
        return convertLength(meters, LengthUnit::Meter, options.targetUnit);
    };

    std::unordered_map<std::string, BITCODE_H> layerRefs;
    auto ensureDwgLayer = [&](const std::string& rawName, int aci) -> BITCODE_H {
        const std::string name = rawName.empty() ? std::string("0") : rawName;
        if (auto it = layerRefs.find(name); it != layerRefs.end()) {
            return it->second;
        }
        BITCODE_H existing = dwg_find_tablehandle(dwg, name.c_str(), "LAYER");
        if (existing != nullptr) {
            layerRefs[name] = existing;
            return existing;
        }
        Dwg_Object_LAYER* layer = dwg_add_LAYER(dwg, name.c_str());
        if (layer == nullptr) {
            return nullptr;
        }
        layer->color.index = static_cast<BITCODE_BS>(aci);
        if (layer->parent != nullptr && layer->parent->objid < dwg->num_objects) {
            const Dwg_Object* obj = &dwg->object[layer->parent->objid];
            BITCODE_H ref = dwg_add_handleref(dwg, 5, obj->handle.value, nullptr);
            layerRefs[name] = ref;
            return ref;
        }
        return nullptr;
    };

    for (const auto& layer : project.layers) {
        if (options.visibleLayersOnly && !layer.show) {
            continue;
        }
        (void)ensureDwgLayer(layer.name, colorToAci(layer.color));
    }

    auto applyStyle = [&](void* specificEnt, const std::string& layerName, int aci) {
        if (specificEnt == nullptr) {
            return;
        }
        // First field of every Dwg_Entity_* struct is struct _dwg_object_entity *parent.
        Dwg_Object_Entity* parent = *reinterpret_cast<Dwg_Object_Entity**>(specificEnt);
        if (parent == nullptr) {
            return;
        }
        BITCODE_H lref = ensureDwgLayer(layerName, aci);
        if (lref != nullptr) {
            parent->layer = lref;
        }
        parent->color.index = static_cast<BITCODE_BS>(aci);
    };

    std::unordered_set<std::string> createdBlocks;
    auto ensureBlock = [&](const std::string& blockName) {
        if (createdBlocks.contains(blockName)) {
            return;
        }
        if (dwg_find_tablehandle(dwg, blockName.c_str(), "BLOCK_HEADER") != nullptr) {
            createdBlocks.insert(blockName);
            return;
        }
        Dwg_Object_BLOCK_HEADER* bh = dwg_add_BLOCK_HEADER(dwg, blockName.c_str());
        if (bh != nullptr) {
            (void)dwg_add_BLOCK(bh, blockName.c_str());
            dwg_point_3d origin{0.0, 0.0, 0.0};
            Dwg_Entity_POINT* marker = dwg_add_POINT(bh, &origin);
            (void)marker;
            (void)dwg_add_ENDBLK(bh);
            createdBlocks.insert(blockName);
        }
    };

    auto emitPoint = [&](const std::string& layer, const Point2D& pt, double z, int aci) {
        dwg_point_3d p{conv(pt.x), conv(pt.y), conv(z)};
        Dwg_Entity_POINT* ent = dwg_add_POINT(mspace, &p);
        applyStyle(ent, layer, aci);
    };

    auto emitLine = [&](const std::string& layer, const Point2D& p1, const Point2D& p2, int aci) {
        dwg_point_3d s{conv(p1.x), conv(p1.y), 0.0};
        dwg_point_3d e{conv(p2.x), conv(p2.y), 0.0};
        Dwg_Entity_LINE* ent = dwg_add_LINE(mspace, &s, &e);
        applyStyle(ent, layer, aci);
    };

    auto emitPolyline = [&](const std::string& layer,
                            const std::vector<Point2D>& pts,
                            bool closed,
                            bool hasElev,
                            double elevM,
                            int aci) {
        if (pts.size() < 2) {
            return;
        }
        std::vector<dwg_point_2d> dpts;
        dpts.reserve(pts.size());
        for (const auto& p : pts) {
            dpts.push_back(dwg_point_2d{conv(p.x), conv(p.y)});
        }
        Dwg_Entity_LWPOLYLINE* ent =
            dwg_add_LWPOLYLINE(mspace, static_cast<int>(dpts.size()), dpts.data());
        if (ent != nullptr) {
            if (closed) {
                ent->flag = static_cast<BITCODE_BS>(ent->flag | 512);
            }
            if (hasElev) {
                ent->flag = static_cast<BITCODE_BS>(ent->flag | 8);
                ent->elevation = conv(elevM);
            }
            applyStyle(ent, layer, aci);
        }
    };

    for (const auto& [id, ent] : project.entities) {
        (void)id;
        const EntityBase& base = getEntityBase(ent);
        if (!isLayerExportable(project, visibleSet, base.layer, options.visibleLayersOnly)) {
            continue;
        }
        const std::string layer =
            base.layer.empty() ? defaultLayerForEntityType(getEntityType(ent)) : base.layer;

        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    const int aci = colorToAci(e.color);
                    if (e.kind == GeometricPrimitiveKind::Point && !e.points.empty()) {
                        emitPoint(layer, e.points.front(), 0.0, aci);
                    } else if ((e.kind == GeometricPrimitiveKind::SingleLine ||
                                e.kind == GeometricPrimitiveKind::DoubleLine) &&
                               e.points.size() >= 2) {
                        emitLine(layer, e.points[0], e.points[1], aci);
                    } else if (e.kind == GeometricPrimitiveKind::Circle && !e.points.empty()) {
                        dwg_point_3d c{conv(e.points[0].x), conv(e.points[0].y), 0.0};
                        Dwg_Entity_CIRCLE* ci = dwg_add_CIRCLE(mspace, &c, conv(e.radiusA));
                        applyStyle(ci, layer, aci);
                    } else if (e.kind == GeometricPrimitiveKind::Arc && !e.points.empty()) {
                        dwg_point_3d c{conv(e.points[0].x), conv(e.points[0].y), 0.0};
                        const double sRad = e.startAngleDeg * kDegToRad;
                        const double eRad = (e.startAngleDeg + e.includedAngleDeg) * kDegToRad;
                        Dwg_Entity_ARC* ar = dwg_add_ARC(mspace, &c, conv(e.radiusA), sRad, eRad);
                        applyStyle(ar, layer, aci);
                    } else if (e.kind == GeometricPrimitiveKind::Ellipse && !e.points.empty()) {
                        dwg_point_3d c{conv(e.points[0].x), conv(e.points[0].y), 0.0};
                        const double maj = conv(e.radiusA);
                        const double ratio = (e.radiusA > 1e-12) ? (e.radiusB / e.radiusA) : 1.0;
                        Dwg_Entity_ELLIPSE* el = dwg_add_ELLIPSE(mspace, &c, maj, ratio);
                        if (el != nullptr) {
                            const double rot = e.rotationDeg * kDegToRad;
                            el->sm_axis.x = maj * std::cos(rot);
                            el->sm_axis.y = maj * std::sin(rot);
                            el->sm_axis.z = 0.0;
                            el->start_angle = e.startAngleDeg * kDegToRad;
                            el->end_angle = (e.startAngleDeg + e.includedAngleDeg) * kDegToRad;
                            applyStyle(el, layer, aci);
                        }
                    } else if (e.kind == GeometricPrimitiveKind::Text && !e.points.empty()) {
                        dwg_point_3d ins{conv(e.points[0].x), conv(e.points[0].y), 0.0};
                        const std::string textVal = e.text.empty() ? std::string(" ") : e.text;
                        Dwg_Entity_TEXT* tx =
                            dwg_add_TEXT(mspace, textVal.c_str(), &ins,
                                         std::max(0.01, conv(e.textHeightM)));
                        if (tx != nullptr) {
                            tx->rotation = e.rotationDeg * kDegToRad;
                            applyStyle(tx, layer, aci);
                        }
                    } else if (e.kind == GeometricPrimitiveKind::Symbol && !e.points.empty()) {
                        const std::string blkName =
                            e.styleName.empty() ? std::string("SYMBOL") : e.styleName;
                        ensureBlock(blkName);
                        dwg_point_3d ins{conv(e.points[0].x), conv(e.points[0].y), 0.0};
                        Dwg_Entity_INSERT* insEnt =
                            dwg_add_INSERT(mspace, &ins, blkName.c_str(), 1.0, 1.0, 1.0,
                                           e.rotationDeg * kDegToRad);
                        applyStyle(insEnt, layer, aci);
                    } else if (e.points.size() >= 2) {
                        const bool isClosed = e.closed ||
                                              e.kind == GeometricPrimitiveKind::Rectangle ||
                                              e.kind == GeometricPrimitiveKind::Polygon;
                        emitPolyline(layer, e.points, isClosed, false, 0.0, aci);
                    }
                } else if constexpr (std::is_same_v<T, ContourEntity>) {
                    emitPolyline(layer, e.vertices, false, true, e.heightM, 3);
                } else if constexpr (std::is_same_v<T, TapeEntity>) {
                    emitPolyline(layer, e.vertices, false, false, 0.0, 2);
                } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                    emitPoint(layer, e.position, e.heightM, 3);
                } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                    emitPolyline(layer, e.vertices, true, false, 0.0, colorToAci(e.color));
                } else if constexpr (std::is_same_v<T, PipeEntity>) {
                    const auto p1 = getNodePosition(project, e.startNodeId);
                    const auto p2 = getNodePosition(project, e.endNodeId);
                    if (p1.has_value() && p2.has_value()) {
                        emitLine(layer, *p1, *p2, 5);
                    }
                } else if constexpr (std::is_same_v<T, WireEntity>) {
                    const auto p1 = getNodePosition(project, e.startNodeId);
                    const auto p2 = getNodePosition(project, e.endNodeId);
                    if (p1.has_value() && p2.has_value()) {
                        emitLine(layer, *p1, *p2, 2);
                    }
                } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                    emitPoint(layer, e.position, 0.0, 5);
                } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                    emitPoint(layer, e.position, 0.0, 1);
                } else if constexpr (std::is_same_v<T, OutletEntity>) {
                    emitPoint(layer, e.position, 0.0, 4);
                    if (e.wettedRadius.has_value() && e.wettedRadius->radiusM > 0.0) {
                        dwg_point_3d c{conv(e.position.x), conv(e.position.y), 0.0};
                        if (e.wettedRadius->includedAngleDeg >= 359.99) {
                            Dwg_Entity_CIRCLE* ci =
                                dwg_add_CIRCLE(mspace, &c, conv(e.wettedRadius->radiusM));
                            applyStyle(ci, layer, 4);
                        } else {
                            const double sRad = e.wettedRadius->startAngleDeg * kDegToRad;
                            const double eRad =
                                (e.wettedRadius->startAngleDeg + e.wettedRadius->includedAngleDeg) *
                                kDegToRad;
                            Dwg_Entity_ARC* ar =
                                dwg_add_ARC(mspace, &c, conv(e.wettedRadius->radiusM), sRad, eRad);
                            applyStyle(ar, layer, 4);
                        }
                    }
                } else if constexpr (std::is_same_v<T, PumpEntity>) {
                    emitPoint(layer, e.position, 0.0, 6);
                } else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) {
                    emitPoint(layer, e.position, 0.0, 6);
                } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                    emitPoint(layer, e.position, elevations.resolve(id), 7);
                } else if constexpr (std::is_same_v<T, ControllerEntity> ||
                                     std::is_same_v<T, LightEntity> ||
                                     std::is_same_v<T, MiscElectricalEntity> ||
                                     std::is_same_v<T, ElectricalJunctionEntity>) {
                    emitPoint(layer, e.position, 0.0, 2);
                }
            },
            ent);
    }

    std::error_code ec;
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), ec);
        if (ec) {
            return Status::failure(ErrorCode::IoError,
                                   "Failed to create parent directory: " + ec.message());
        }
    }

    const std::uint64_t tmpId = g_tempCounter.fetch_add(1, std::memory_order_relaxed);
    std::filesystem::path tmpPath = filePath;
    tmpPath += ".tmp." + std::to_string(tmpId) + ".dwg";

    DwgIoPath ioPath;
    {
        std::string prepErr;
        if (!ioPath.prepareWrite(filePath, tmpPath, prepErr)) {
            return Status::failure(ErrorCode::IoError,
                                   "Failed to write binary DWG file '" +
                                       utf8::pathToUtf8(filePath) + "': " + prepErr);
        }
    }
    const std::string writePath = ioPath.usable().string();
    const int writeErr = dwg_write_file(writePath.c_str(), dwg);
    if (writeErr >= DWG_ERR_CRITICAL) {
        std::filesystem::remove(tmpPath, ec);
        return Status::failure(ErrorCode::IoError,
                               "Failed to write binary DWG file '" + utf8::pathToUtf8(filePath) +
                                   "': " + formatDwgReadErrorSummary(writeErr));
    }
    if (ioPath.needsCopy()) {
        // The scratch file has an ASCII name; bring it next to the destination (the final
        // rename below stays atomic) via the wide-character filesystem API.
        std::error_code copyEc;
        std::filesystem::copy_file(ioPath.usable(), tmpPath,
                                   std::filesystem::copy_options::overwrite_existing, copyEc);
        if (copyEc) {
            std::filesystem::remove(tmpPath, ec);
            return Status::failure(ErrorCode::IoError,
                                   "Failed to write binary DWG file '" +
                                       utf8::pathToUtf8(filePath) + "': " + copyEc.message());
        }
    }

    std::string replaceErr;
    if (!atomicReplaceFile(tmpPath, filePath, replaceErr)) {
        std::error_code rmEc;
        std::filesystem::remove(tmpPath, rmEc);
        return Status::failure(ErrorCode::IoError,
                               "Failed to move temporary DWG into place: " + replaceErr);
    }
    return Status::success();
}

// ---------- MIF (+ MID) Export ----------

// MID field: double-quoted, embedded quotes doubled, line breaks flattened to spaces.
std::string escapeMidCsv(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (char ch : value) {
        if (ch == '"') {
            out.push_back('"');
        }
        out.push_back((ch == '\r' || ch == '\n') ? ' ' : ch);
    }
    out.push_back('"');
    return out;
}

// Text object string in a MIF file: quotes doubled, line breaks written as the \n escape.
std::string escapeMifText(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char ch = value[i];
        if (ch == '"') {
            out.push_back('"');
            out.push_back('"');
        } else if (ch == '\r') {
            if (i + 1 < value.size() && value[i + 1] == '\n') {
                ++i;
            }
            out += "\\n";
        } else if (ch == '\n') {
            out += "\\n";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

Status exportMifBundle(const Project& project,
                       const std::filesystem::path& mifPath,
                       const VectorExportOptions& options) {
    const auto visibleSet = buildVisibleLayerSet(project);
    auto conv = [&](double meters) {
        return convertLength(meters, LengthUnit::Meter, options.targetUnit);
    };

    std::ostringstream mif;
    mif.imbue(std::locale::classic());
    std::ostringstream mid;
    mid.imbue(std::locale::classic());
    mif << "Version 300\n"
        << "Charset \"Neutral\"\n"
        << "Delimiter \",\"\n"
        << "CoordSys NonEarth Units \"" << lengthUnitSymbol(options.targetUnit) << "\"\n"
        << "Columns 3\n"
        << "  LAYER Char(64)\n"
        << "  ELEV Float\n"
        << "  LABEL Char(128)\n"
        << "Data\n";

    auto emitMidRow = [&](const std::string& layer, double elevM, const std::string& label) {
        mid << escapeMidCsv(layer) << "," << formatCoord(conv(elevM)) << ","
            << escapeMidCsv(label) << "\n";
    };

    for (const auto& [id, ent] : project.entities) {
        (void)id;
        const EntityBase& base = getEntityBase(ent);
        if (!isLayerExportable(project, visibleSet, base.layer, options.visibleLayersOnly)) {
            continue;
        }
        const std::string layer =
            base.layer.empty() ? defaultLayerForEntityType(getEntityType(ent)) : base.layer;

        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                    if (e.kind == GeometricPrimitiveKind::Point && !e.points.empty()) {
                        mif << "Point " << formatCoord(conv(e.points[0].x)) << " "
                            << formatCoord(conv(e.points[0].y)) << "\n";
                        emitMidRow(layer, 0.0, e.text);
                    } else if ((e.kind == GeometricPrimitiveKind::SingleLine ||
                                e.kind == GeometricPrimitiveKind::DoubleLine) &&
                               e.points.size() >= 2) {
                        mif << "Line " << formatCoord(conv(e.points[0].x)) << " "
                            << formatCoord(conv(e.points[0].y)) << " "
                            << formatCoord(conv(e.points[1].x)) << " "
                            << formatCoord(conv(e.points[1].y)) << "\n";
                        emitMidRow(layer, 0.0, e.text);
                    } else if (e.kind == GeometricPrimitiveKind::Text && !e.points.empty()) {
                        mif << "Text " << escapeMifText(e.text) << "\n  "
                            << formatCoord(conv(e.points[0].x)) << " "
                            << formatCoord(conv(e.points[0].y)) << " "
                            << formatCoord(conv(e.points[0].x + e.textHeightM)) << " "
                            << formatCoord(conv(e.points[0].y + e.textHeightM)) << "\n";
                        emitMidRow(layer, 0.0, e.text);
                    } else if (e.points.size() >= 2) {
                        const bool isRegion = e.closed ||
                                              e.kind == GeometricPrimitiveKind::Rectangle ||
                                              e.kind == GeometricPrimitiveKind::Polygon;
                        if (isRegion && e.points.size() >= 3) {
                            mif << "Region 1\n  " << e.points.size() << "\n";
                        } else {
                            mif << "Pline " << e.points.size() << "\n";
                        }
                        for (const auto& p : e.points) {
                            mif << formatCoord(conv(p.x)) << " " << formatCoord(conv(p.y)) << "\n";
                        }
                        emitMidRow(layer, 0.0, e.text);
                    }
                } else if constexpr (std::is_same_v<T, ContourEntity>) {
                    if (e.vertices.size() >= 2) {
                        mif << "Pline " << e.vertices.size() << "\n";
                        for (const auto& p : e.vertices) {
                            mif << formatCoord(conv(p.x)) << " " << formatCoord(conv(p.y)) << "\n";
                        }
                        emitMidRow(layer, e.heightM, "");
                    }
                } else if constexpr (std::is_same_v<T, SpotHeightEntity>) {
                    mif << "Point " << formatCoord(conv(e.position.x)) << " "
                        << formatCoord(conv(e.position.y)) << "\n";
                    emitMidRow(layer, e.heightM, "");
                } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                    if (e.vertices.size() >= 3) {
                        mif << "Region 1\n  " << e.vertices.size() << "\n";
                        for (const auto& p : e.vertices) {
                            mif << formatCoord(conv(p.x)) << " " << formatCoord(conv(p.y)) << "\n";
                        }
                        emitMidRow(layer, 0.0, e.name);
                    }
                } else if constexpr (std::is_same_v<T, PipeEntity>) {
                    const auto p1 = getNodePosition(project, e.startNodeId);
                    const auto p2 = getNodePosition(project, e.endNodeId);
                    if (p1.has_value() && p2.has_value()) {
                        mif << "Line " << formatCoord(conv(p1->x)) << " "
                            << formatCoord(conv(p1->y)) << " "
                            << formatCoord(conv(p2->x)) << " "
                            << formatCoord(conv(p2->y)) << "\n";
                        emitMidRow(layer, 0.0, e.catalogPipeId);
                    }
                } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                    mif << "Point " << formatCoord(conv(e.position.x)) << " "
                        << formatCoord(conv(e.position.y)) << "\n";
                    emitMidRow(layer, 0.0, e.name);
                } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                    mif << "Point " << formatCoord(conv(e.position.x)) << " "
                        << formatCoord(conv(e.position.y)) << "\n";
                    emitMidRow(layer, 0.0, e.zoneName);
                } else if constexpr (std::is_same_v<T, OutletEntity> ||
                                     std::is_same_v<T, PumpEntity> ||
                                     std::is_same_v<T, HydraulicJunctionEntity>) {
                    mif << "Point " << formatCoord(conv(e.position.x)) << " "
                        << formatCoord(conv(e.position.y)) << "\n";
                    emitMidRow(layer, 0.0, "");
                }
            },
            ent);
    }

    const Status stMif = atomicWriteBytes(mifPath, mif.str());
    if (!stMif.ok()) {
        return stMif;
    }
    std::filesystem::path midPath = mifPath;
    midPath.replace_extension(".mid");
    return atomicWriteBytes(midPath, mid.str());
}

bool allFinite(const Point2D& p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

// Douglas-Peucker (iterative, no recursion) on an open vertex run; endpoints are kept.
std::vector<Point2D> simplifyDouglasPeucker(const std::vector<Point2D>& pts, double tol) {
    const std::size_t n = pts.size();
    if (n < 3 || !(tol > 0.0)) {
        return pts;
    }
    std::vector<char> keep(n, 0);
    keep.front() = 1;
    keep.back() = 1;
    std::vector<std::pair<std::size_t, std::size_t>> stack;
    stack.emplace_back(0, n - 1);
    while (!stack.empty()) {
        const auto [lo, hi] = stack.back();
        stack.pop_back();
        if (hi <= lo + 1) {
            continue;
        }
        const Point2D& a = pts[lo];
        const Point2D& b = pts[hi];
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double len2 = dx * dx + dy * dy;
        double maxD = -1.0;
        std::size_t maxI = lo;
        for (std::size_t i = lo + 1; i < hi; ++i) {
            double d;
            if (len2 <= 0.0) {
                d = std::hypot(pts[i].x - a.x, pts[i].y - a.y);
            } else {
                d = std::abs(dy * (pts[i].x - a.x) - dx * (pts[i].y - a.y)) / std::sqrt(len2);
            }
            if (d > maxD) {
                maxD = d;
                maxI = i;
            }
        }
        if (maxD > tol) {
            keep[maxI] = 1;
            stack.emplace_back(lo, maxI);
            stack.emplace_back(maxI, hi);
        }
    }
    std::vector<Point2D> out;
    for (std::size_t i = 0; i < n; ++i) {
        if (keep[i] != 0) {
            out.push_back(pts[i]);
        }
    }
    return out;
}

// Removes imported entities that carry non-finite numbers (NaN/inf from corrupt files or
// out-of-range lat/lon) so they can never reach the project; reports them in one diagnostic.
void sanitizeImportedEntities(Project& project, VectorImportResult& result) {
    std::vector<EntityId> kept;
    kept.reserve(result.createdEntityIds.size());
    int dropped = 0;
    for (const EntityId id : result.createdEntityIds) {
        const EntityVariant* ent = project.findEntity(id);
        bool ok = true;
        bool isContour = false;
        bool isSpot = false;
        if (ent != nullptr) {
            if (const auto* g = std::get_if<GeometricPrimitiveEntity>(ent)) {
                for (const auto& p : g->points) {
                    ok = ok && allFinite(p);
                }
                ok = ok && std::isfinite(g->radiusA) && std::isfinite(g->radiusB) &&
                     std::isfinite(g->startAngleDeg) && std::isfinite(g->includedAngleDeg) &&
                     std::isfinite(g->textHeightM) && std::isfinite(g->rotationDeg);
            } else if (const auto* c = std::get_if<ContourEntity>(ent)) {
                isContour = true;
                for (const auto& p : c->vertices) {
                    ok = ok && allFinite(p);
                }
                ok = ok && std::isfinite(c->heightM);
            } else if (const auto* sh = std::get_if<SpotHeightEntity>(ent)) {
                isSpot = true;
                ok = allFinite(sh->position) && std::isfinite(sh->heightM);
            }
        }
        if (ok) {
            kept.push_back(id);
            continue;
        }
        ++dropped;
        project.entities.erase(id);
        --result.entitiesImported;
        if (isContour) {
            --result.contoursCreated;
        }
        if (isSpot) {
            --result.spotHeightsCreated;
        }
    }
    result.createdEntityIds = std::move(kept);
    if (dropped > 0) {
        Diagnostic d;
        d.severity = DiagnosticSeverity::Warning;
        d.code = ErrorCode::InvalidArgument;
        d.ruleId = "IMPORT-NONFINITE";
        d.message = std::to_string(dropped) +
                    " entity(ies) with non-finite or out-of-range coordinates "
                    "(e.g. latitude outside +-90 or longitude outside +-180 degrees) were skipped.";
        result.diagnostics.push_back(std::move(d));
    }
}

// ---------- Engine Implementation ----------

class CadImportExportEngine final : public ICadImportExportEngine {
public:
    Result<VectorImportResult> importVectorFile(
        Project& project,
        const std::filesystem::path& filePath,
        const ImportExportSettings& settings) const override {
        // No exception (bad_alloc from hostile headers, system_error from odd paths, ...)
        // may escape into the UI: report it as a clean failure instead.
        try {
            return importVectorFileImpl(project, filePath, settings);
        } catch (const std::bad_alloc&) {
            return Result<VectorImportResult>::failure(
                ErrorCode::ParseError, "Import failed: the file is too large or malformed (out of memory).");
        } catch (const std::exception& ex) {
            return Result<VectorImportResult>::failure(
                ErrorCode::ParseError, std::string("Import failed: ") + ex.what());
        } catch (...) {
            return Result<VectorImportResult>::failure(ErrorCode::ParseError, "Import failed: unknown error.");
        }
    }

    Status exportVectorFile(
        const Project& project,
        const std::filesystem::path& filePath,
        const VectorExportOptions& options) const override {
        try {
            return exportVectorFileImpl(project, filePath, options);
        } catch (const std::bad_alloc&) {
            return Status::failure(ErrorCode::IoError, "Export failed: out of memory.");
        } catch (const std::exception& ex) {
            return Status::failure(ErrorCode::IoError, std::string("Export failed: ") + ex.what());
        } catch (...) {
            return Status::failure(ErrorCode::IoError, "Export failed: unknown error.");
        }
    }

private:
    Result<VectorImportResult> importVectorFileImpl(
        Project& project,
        const std::filesystem::path& filePath,
        const ImportExportSettings& settings) const {
        auto res = importByFormat(project, filePath, settings);
        if (!res.ok() || !res.value.has_value()) {
            return res;
        }
        VectorImportResult& r = *res.value;
        sanitizeImportedEntities(project, r);

        // Douglas-Peucker simplification of imported contours (METHODS section 5.1).
        if (settings.importAsContours && settings.contourSimplifyToleranceM > 0.0) {
            for (const EntityId id : r.createdEntityIds) {
                EntityVariant* ent = project.findEntityMutable(id);
                auto* c = ent != nullptr ? std::get_if<ContourEntity>(ent) : nullptr;
                if (c != nullptr) {
                    c->vertices =
                        simplifyDouglasPeucker(c->vertices, settings.contourSimplifyToleranceM);
                }
            }
        }
        // Spec: import warns at 32,750 contour segments.
        std::size_t segments = 0;
        for (const EntityId id : r.createdEntityIds) {
            const EntityVariant* ent = project.findEntity(id);
            const auto* c = ent != nullptr ? std::get_if<ContourEntity>(ent) : nullptr;
            if (c != nullptr && c->vertices.size() > 1) {
                segments += c->vertices.size() - 1;
            }
        }
        if (segments > 32750) {
            Diagnostic d;
            d.severity = DiagnosticSeverity::Warning;
            d.code = ErrorCode::Ok;
            d.ruleId = "IMPORT-CONTOUR-SEGMENTS";
            d.message = "The import created " + std::to_string(segments) +
                        " contour segments (more than 32,750). Consider simplifying the contours.";
            r.diagnostics.push_back(std::move(d));
        }
        return res;
    }

    Result<VectorImportResult> importByFormat(
        Project& project,
        const std::filesystem::path& filePath,
        const ImportExportSettings& settings) const {
        if (filePath.empty()) {
            return Result<VectorImportResult>::failure(
                ErrorCode::InvalidArgument, "Import file path is empty.");
        }
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec) || ec) {
            return Result<VectorImportResult>::failure(
                ErrorCode::FileNotFound, "File not found: " + utf8::pathToUtf8(filePath));
        }

        const VectorFileFormat fmt = detectVectorFormat(filePath);
        if (fmt == VectorFileFormat::Dwg) {
            return importDwg(project, filePath, settings);
        }

        std::string bytes;
        if (!readAllBytes(filePath, bytes)) {
            return Result<VectorImportResult>::failure(
                ErrorCode::IoError, "Failed to read file: " + utf8::pathToUtf8(filePath));
        }

        if (isDwgBinaryHeader(bytes)) {
            return importDwg(project, filePath, settings);
        }
        if (fmt != VectorFileFormat::Shp) {
            // Text formats: invalid UTF-8 (e.g. ANSI accents) must not reach JSON project files.
            bytes = utf8::sanitizeUtf8(bytes);
        }

        switch (fmt) {
            case VectorFileFormat::Dxf:
                return importDxf(project, bytes, settings);
            case VectorFileFormat::Csv:
                return importCsvLike(project, bytes, VectorFileFormat::Csv, settings);
            case VectorFileFormat::Xyz:
                return importCsvLike(project, bytes, VectorFileFormat::Xyz, settings);
            case VectorFileFormat::Shp:
                return importShp(project, filePath, bytes, settings);
            case VectorFileFormat::Mif:
                return importMif(project, filePath, bytes, settings);
            case VectorFileFormat::Dwg:
                return importDwg(project, filePath, settings);
            case VectorFileFormat::Auto:
                return Result<VectorImportResult>::failure(
                    ErrorCode::InvalidArgument,
                    "Unsupported or unrecognized vector file extension: " +
                        utf8::pathToUtf8(filePath.extension()));
        }
        return Result<VectorImportResult>::failure(
            ErrorCode::InvalidArgument, "Unsupported vector file format.");
    }

    Status exportVectorFileImpl(
        const Project& project,
        const std::filesystem::path& filePath,
        const VectorExportOptions& options) const {
        if (filePath.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Export file path is empty.");
        }
        if (isFileReadOnlyOnDisk(filePath)) {
            return Status::failure(ErrorCode::ReadOnlyFile,
                                   "Export target file is read-only: " + utf8::pathToUtf8(filePath));
        }

        VectorFileFormat fmt = options.format;
        if (fmt == VectorFileFormat::Auto) {
            fmt = detectVectorFormat(filePath);
        }
        if (fmt == VectorFileFormat::Auto) {
            fmt = VectorFileFormat::Dxf;
        }

        switch (fmt) {
            case VectorFileFormat::Dxf:
                return atomicWriteBytes(filePath, buildDxfBytes(project, options));
            case VectorFileFormat::Dwg:
                return exportDwg(project, filePath, options);
            case VectorFileFormat::Csv:
                return atomicWriteBytes(filePath, buildCsvBytes(project, options, false));
            case VectorFileFormat::Xyz:
                return atomicWriteBytes(filePath, buildCsvBytes(project, options, true));
            case VectorFileFormat::Shp:
                return exportShpBundle(project, filePath, options);
            case VectorFileFormat::Mif:
                return exportMifBundle(project, filePath, options);
            case VectorFileFormat::Auto:
                return Status::failure(
                    ErrorCode::InvalidArgument, "Unsupported export format.");
        }
        return Status::failure(ErrorCode::InvalidArgument, "Unsupported export format.");
    }

public:
    Result<GeometryConversionResult> convertLinesToPipes(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const GeometryConversionOptions& options) const override {
        GeometryConversionResult result;
        auto layout = createNetworkLayoutEngine();

        PlacementOptions placeOpts;
        placeOpts.snapBehavior = DefaultSnapBehavior::Connect;
        placeOpts.snapToleranceM = options.snapToleranceM;

        for (EntityId geomId : geomIds) {
            const EntityVariant* ent = project.findEntity(geomId);
            const auto* geo =
                ent != nullptr ? std::get_if<GeometricPrimitiveEntity>(ent) : nullptr;
            if (geo == nullptr ||
                (geo->kind != GeometricPrimitiveKind::SingleLine &&
                 geo->kind != GeometricPrimitiveKind::Polyline) ||
                geo->points.size() < 2) {
                ++result.skippedCount;
                continue;
            }

            const std::vector<Point2D> pts = geo->points;
            const bool isClosed = geo->closed && pts.size() >= 3;
            const std::string userAttrs = geo->base.userAttributes;

            int segsCreated = 0;
            std::size_t segsAttempted = 0;
            const std::size_t segCount = isClosed ? pts.size() : (pts.size() - 1);

            // All-or-nothing per source line: a multi-segment line that only partly converts
            // is rolled back (pipes, junctions and any split of existing pipes) so the source
            // line stays intact and re-running does not duplicate the converted part.
            std::size_t convertibleSegs = 0;
            for (std::size_t i = 0; i < segCount; ++i) {
                const Point2D& a = pts[i];
                const Point2D& c = pts[(i + 1) % pts.size()];
                if (std::hypot(c.x - a.x, c.y - a.y) >= 1e-9) {
                    ++convertibleSegs;
                }
            }
            std::map<EntityId, EntityVariant> entitiesBackup;
            EntityId nextUidBackup = project.nextEntityUid;
            const bool needRollback = convertibleSegs > 1;
            if (needRollback) {
                entitiesBackup = project.entities;
            }
            const std::size_t createdBefore = result.createdEntityIds.size();
            for (std::size_t i = 0; i < segCount; ++i) {
                const Point2D& p0 = pts[i];
                const Point2D& p1 = pts[(i + 1) % pts.size()];
                if (std::hypot(p1.x - p0.x, p1.y - p0.y) < 1e-9) {
                    continue;  // repeated vertex: nothing to convert, not a failure
                }
                ++segsAttempted;
                PipeEntity proto;
                proto.catalogPipeId = options.catalogPipeId;
                proto.computerSized = options.pipeComputerSized;
                proto.base.userAttributes = userAttrs;
                auto placed = layout->placePipeSegment(project, p0, p1, proto, placeOpts);
                if (placed.ok()) {
                    result.createdEntityIds.push_back(placed.value->placedId);
                    ++segsCreated;
                } else {
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = placed.error;
                    d.ruleId = "CONVERT-LINE-PIPE";
                    d.message = placed.message;
                    d.entityId = geomId;
                    d.location = p0;
                    result.diagnostics.push_back(std::move(d));
                }
            }

            if (segsCreated > 0 && static_cast<std::size_t>(segsCreated) == segsAttempted) {
                project.entities.erase(geomId);
                ++result.convertedCount;
            } else {
                // Nothing converted, or only part of the line: keep the source geometry and undo
                // the partial result.
                if (segsCreated > 0) {
                    if (needRollback) {
                        project.entities = std::move(entitiesBackup);
                        project.nextEntityUid = nextUidBackup;
                        result.createdEntityIds.resize(createdBefore);
                    }
                    Diagnostic d;
                    d.severity = DiagnosticSeverity::Warning;
                    d.code = ErrorCode::InvalidArgument;
                    d.ruleId = "CONVERT-LINE-PIPE";
                    d.message = "Only " + std::to_string(segsCreated) + " of " +
                                std::to_string(segsAttempted) +
                                " segments could be converted; the line was left unchanged "
                                "(all-or-nothing per source line).";
                    d.entityId = geomId;
                    result.diagnostics.push_back(std::move(d));
                }
                ++result.skippedCount;
            }
        }

        return Result<GeometryConversionResult>::success(std::move(result));
    }

    Result<GeometryConversionResult> convertSymbolsToOutlets(
        Project& project,
        const std::vector<EntityId>& geomIds,
        const GeometryConversionOptions& options) const override {
        GeometryConversionResult result;
        auto layout = createNetworkLayoutEngine();

        PlacementOptions placeOpts;
        placeOpts.snapBehavior = DefaultSnapBehavior::Connect;
        placeOpts.snapToleranceM = options.snapToleranceM;

        for (EntityId geomId : geomIds) {
            const EntityVariant* ent = project.findEntity(geomId);
            const auto* geo =
                ent != nullptr ? std::get_if<GeometricPrimitiveEntity>(ent) : nullptr;
            if (geo == nullptr ||
                (geo->kind != GeometricPrimitiveKind::Point &&
                 geo->kind != GeometricPrimitiveKind::Symbol &&
                 geo->kind != GeometricPrimitiveKind::Circle) ||
                geo->points.empty()) {
                ++result.skippedCount;
                continue;
            }

            OutletEntity oe;
            oe.position = geo->points.front();
            oe.catalogOutletId = options.catalogOutletId;
            oe.linkedNozzleId = options.linkedNozzleId;
            oe.riserId = options.riserId;
            oe.targetPressureM = options.outletTargetPressureM;
            oe.arcDeg = options.outletArcDeg;
            oe.orientationDeg = geo->rotationDeg;
            oe.base.userAttributes = geo->base.userAttributes;

            auto placed = layout->placeOutlet(project, oe, placeOpts);
            if (placed.ok()) {
                project.entities.erase(geomId);
                result.createdEntityIds.push_back(placed.value->placedId);
                ++result.convertedCount;
            } else {
                Diagnostic d;
                d.severity = DiagnosticSeverity::Warning;
                d.code = placed.error;
                d.ruleId = "CONVERT-SYMBOL-OUTLET";
                d.message = placed.message;
                d.entityId = geomId;
                d.location = oe.position;
                result.diagnostics.push_back(std::move(d));
                ++result.skippedCount;
            }
        }

        return Result<GeometryConversionResult>::success(std::move(result));
    }

    Result<EntityId> importRasterImage(
        Project& project,
        const std::filesystem::path& imageFilePath,
        const RasterImportOptions& options) const override {
        if (!isSupportedRasterExtension(imageFilePath)) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Unsupported raster image extension: " + utf8::pathToUtf8(imageFilePath.extension()));
        }
        std::error_code ec;
        if (!std::filesystem::exists(imageFilePath, ec) || ec) {
            return Result<EntityId>::failure(
                ErrorCode::FileNotFound,
                "Raster image file not found: " + utf8::pathToUtf8(imageFilePath));
        }
        if (!std::isfinite(options.widthM) || options.widthM <= 0.0 ||
            !std::isfinite(options.heightM) || options.heightM <= 0.0) {
            return Result<EntityId>::failure(
                ErrorCode::InvalidArgument,
                "Raster image dimensions must be positive finite values.");
        }

        std::string storedPath;
        if (options.relativePath) {
            if (options.projectFilePath.empty()) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Relative image paths require a saved project file.");
            }
            const std::filesystem::path baseDir =
                options.projectFilePath.has_parent_path()
                    ? options.projectFilePath.parent_path()
                    : std::filesystem::path(".");
            const std::filesystem::path absImg = std::filesystem::absolute(imageFilePath, ec);
            if (ec) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Failed to resolve image path: " + ec.message());
            }
            const std::filesystem::path absBase = std::filesystem::absolute(baseDir, ec);
            if (ec) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Failed to resolve project directory: " + ec.message());
            }
            const std::filesystem::path rel = std::filesystem::relative(absImg, absBase, ec);
            if (ec || rel.empty()) {
                return Result<EntityId>::failure(
                    ErrorCode::InvalidArgument,
                    "Cannot compute relative path between project file and raster image.");
            }
            storedPath = utf8::genericPathToUtf8(rel);
        } else {
            storedPath = utf8::genericPathToUtf8(imageFilePath);
        }

        RasterImageEntity img;
        img.base.layer = ensureLayer(project, "", "", EntityType::RasterImage);
        img.filePath = std::move(storedPath);
        img.embedded = false;  // DEC-13: never embed raw binary image bytes in JSON.
        img.relativePath = options.relativePath;
        img.origin = options.origin;
        img.widthM = options.widthM;
        img.heightM = options.heightM;
        img.rotationDeg = options.rotationDeg;
        img.flipHorizontal = options.flipHorizontal;
        img.flipVertical = options.flipVertical;
        img.showBorder = options.showBorder;
        img.showImage = options.showImage;

        return Result<EntityId>::success(project.addEntity(std::move(img)));
    }

    Result<ImageScaleResult> scaleImageByTwoPoints(
        Project& project,
        EntityId rasterEntityId,
        const Point2D& point1,
        const Point2D& point2,
        double targetDistanceM) const override {
        EntityVariant* ent = project.findEntityMutable(rasterEntityId);
        auto* img = ent != nullptr ? std::get_if<RasterImageEntity>(ent) : nullptr;
        if (img == nullptr) {
            return Result<ImageScaleResult>::failure(
                ErrorCode::NotFound,
                "Raster image entity not found: " + std::to_string(rasterEntityId));
        }
        if (!std::isfinite(targetDistanceM) || targetDistanceM <= 0.0) {
            return Result<ImageScaleResult>::failure(
                ErrorCode::InvalidArgument,
                "Target distance must be positive and finite.");
        }
        const double prevDist = std::hypot(point2.x - point1.x, point2.y - point1.y);
        if (!std::isfinite(prevDist) || prevDist <= 1e-9) {
            return Result<ImageScaleResult>::failure(
                ErrorCode::InvalidArgument,
                "Calibration points must be distinct (distance > 1e-9 m).");
        }
        const double scaleFactor = targetDistanceM / prevDist;
        img->widthM *= scaleFactor;
        img->heightM *= scaleFactor;

        ImageScaleResult res;
        res.previousDistanceM = prevDist;
        res.scaleFactor = scaleFactor;
        res.newWidthM = img->widthM;
        res.newHeightM = img->heightM;
        return Result<ImageScaleResult>::success(res);
    }
};

}  // namespace

UtmPoint projectWgs84LatLonToUtm(
    double latDeg,
    double lonDeg,
    int forcedZone) {
    constexpr double a = 6378137.0;
    constexpr double f = 1.0 / 298.257223563;
    constexpr double e2 = f * (2.0 - f);
    constexpr double ep2 = e2 / (1.0 - e2);
    constexpr double k0 = 0.9996;
    constexpr double E0 = 500000.0;

    const int zone =
        (forcedZone > 0)
            ? std::clamp(forcedZone, 1, 60)
            : std::clamp(static_cast<int>(std::floor((lonDeg + 180.0) / 6.0)) + 1, 1, 60);

    const bool northern = latDeg >= 0.0;
    const double N0 = northern ? 0.0 : 10000000.0;

    const double lat = latDeg * kDegToRad;
    const double lon = lonDeg * kDegToRad;
    const double lon0 = static_cast<double>((zone - 1) * 6 - 180 + 3) * kDegToRad;

    const double sinLat = std::sin(lat);
    const double cosLat = std::cos(lat);
    const double tanLat = std::tan(lat);

    const double N = a / std::sqrt(1.0 - e2 * sinLat * sinLat);
    const double T = tanLat * tanLat;
    const double C = ep2 * cosLat * cosLat;
    const double A = cosLat * (lon - lon0);

    const double e4 = e2 * e2;
    const double e6 = e4 * e2;
    const double M =
        a * ((1.0 - e2 / 4.0 - 3.0 * e4 / 64.0 - 5.0 * e6 / 256.0) * lat -
             (3.0 * e2 / 8.0 + 3.0 * e4 / 32.0 + 45.0 * e6 / 1024.0) * std::sin(2.0 * lat) +
             (15.0 * e4 / 256.0 + 45.0 * e6 / 1024.0) * std::sin(4.0 * lat) -
             (35.0 * e6 / 3072.0) * std::sin(6.0 * lat));

    const double A2 = A * A;
    const double A3 = A2 * A;
    const double A4 = A2 * A2;
    const double A5 = A4 * A;
    const double A6 = A4 * A2;

    const double easting =
        E0 + k0 * N *
                 (A + (1.0 - T + C) * A3 / 6.0 +
                  (5.0 - 18.0 * T + T * T + 72.0 * C - 58.0 * ep2) * A5 / 120.0);

    const double northing =
        N0 + k0 * (M + N * tanLat *
                           (A2 / 2.0 +
                            (5.0 - T + 9.0 * C + 4.0 * C * C) * A4 / 24.0 +
                            (61.0 - 58.0 * T + T * T + 600.0 * C - 330.0 * ep2) * A6 / 720.0));

    UtmPoint out;
    out.eastingM = easting;
    out.northingM = northing;
    out.zone = zone;
    out.northernHemisphere = northern;
    return out;
}

VectorFileFormat detectVectorFormat(const std::filesystem::path& filePath) {
    const std::string ext = toLowerAscii(utf8::pathToUtf8(filePath.extension()));
    if (ext == ".dxf") return VectorFileFormat::Dxf;
    if (ext == ".dwg") return VectorFileFormat::Dwg;
    if (ext == ".shp") return VectorFileFormat::Shp;
    if (ext == ".mif") return VectorFileFormat::Mif;
    if (ext == ".csv" || ext == ".txt") return VectorFileFormat::Csv;
    if (ext == ".xyz") return VectorFileFormat::Xyz;
    return VectorFileFormat::Auto;
}

bool isSupportedRasterExtension(const std::filesystem::path& filePath) {
    const std::string ext = toLowerAscii(utf8::pathToUtf8(filePath.extension()));
    return ext == ".bmp" || ext == ".jpg" || ext == ".jpeg" ||
           ext == ".gif" || ext == ".tif" || ext == ".tiff" ||
           ext == ".wmf" || ext == ".pcx" || ext == ".png";
}

std::unique_ptr<ICadImportExportEngine> createCadImportExportEngine() {
    return std::make_unique<CadImportExportEngine>();
}

}  // namespace irrigation::core
