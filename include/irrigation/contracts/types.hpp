// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace irrigation::core {

using EntityId = std::uint64_t;
inline constexpr EntityId kInvalidEntityId = 0;

using CatalogItemId = std::string;

struct Point2D {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const Point2D& other) const = default;
};

struct Point3D {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    bool operator==(const Point3D& other) const = default;
};

struct ColorRgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    bool operator==(const ColorRgba& other) const = default;
};

struct RunTimeDuration {
    int hours = 0;
    int minutes = 0;

    bool operator==(const RunTimeDuration& other) const = default;
};

// Stores verbatim unknown JSON object fields serialized as a JSON object string
// so unrecognized valid fields survive load/save round-trips without loss.
struct UnknownData {
    std::string extraJson;

    [[nodiscard]] bool empty() const noexcept { return extraJson.empty(); }
    bool operator==(const UnknownData& other) const = default;
};

enum class ErrorCode {
    Ok = 0,
    InvalidArgument,
    NotFound,
    DuplicateId,
    ReadOnlyFile,
    FileNotFound,
    IoError,
    ParseError,
    UnsupportedSchemaVersion,
    ValidationFailed,
    TopologicalViolation,
    LimitExceeded,
    NotImplemented
};

enum class DiagnosticSeverity {
    Info,
    Warning,
    Error
};

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    ErrorCode code = ErrorCode::Ok;
    std::string ruleId;
    std::string message;
    std::optional<EntityId> entityId;
    std::optional<Point2D> location;

    bool operator==(const Diagnostic& other) const = default;
};

template <typename T>
struct Result {
    std::optional<T> value;
    ErrorCode error = ErrorCode::Ok;
    std::string message;
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] bool ok() const noexcept {
        return error == ErrorCode::Ok && value.has_value();
    }

    static Result<T> success(T val, std::vector<Diagnostic> diags = {}) {
        Result<T> r;
        r.value = std::move(val);
        r.error = ErrorCode::Ok;
        r.diagnostics = std::move(diags);
        return r;
    }

    static Result<T> failure(ErrorCode code,
                             std::string msg,
                             std::vector<Diagnostic> diags = {}) {
        Result<T> r;
        r.error = code;
        r.message = std::move(msg);
        r.diagnostics = std::move(diags);
        return r;
    }
};

struct Status {
    ErrorCode error = ErrorCode::Ok;
    std::string message;
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] bool ok() const noexcept { return error == ErrorCode::Ok; }

    static Status success(std::vector<Diagnostic> diags = {}) {
        Status s;
        s.error = ErrorCode::Ok;
        s.diagnostics = std::move(diags);
        return s;
    }

    static Status failure(ErrorCode code,
                          std::string msg,
                          std::vector<Diagnostic> diags = {}) {
        Status s;
        s.error = code;
        s.message = std::move(msg);
        s.diagnostics = std::move(diags);
        return s;
    }
};

}  // namespace irrigation::core
