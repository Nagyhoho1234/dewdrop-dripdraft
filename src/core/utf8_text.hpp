// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

// Internal (non-contract) helpers for UTF-8 text and filesystem paths.
//
// Rules for core code:
//  * Never call std::filesystem::path::string() / generic_string() / filename().string()
//    to obtain text: on MSVC these convert to the ANSI code page and either garble
//    non-ASCII names or throw std::system_error. Use pathToUtf8 / pathFromUtf8.
//  * Text that ends up in JSON must be valid UTF-8 (nlohmann::json::dump throws
//    otherwise). Use sanitizeUtf8 on text from untrusted sources (SQLite, DXF, DBF...).
//  * Truncate with truncateUtf8, never with std::string::substr on a byte count.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace irrigation::core::utf8 {

inline std::string pathToUtf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

inline std::string genericPathToUtf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

inline std::filesystem::path pathFromUtf8(std::string_view text) {
    const std::u8string u8(reinterpret_cast<const char8_t*>(text.data()), text.size());
    return std::filesystem::path(u8);
}

// Length in bytes of the valid UTF-8 sequence starting at s[i], or 0 if invalid.
inline std::size_t validSequenceLength(std::string_view s, std::size_t i) {
    const auto byte = [&](std::size_t k) { return static_cast<std::uint8_t>(s[k]); };
    const std::uint8_t c = byte(i);
    if (c < 0x80) return 1;
    std::size_t len = 0;
    std::uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
    else return 0;
    if (i + len > s.size()) return 0;
    for (std::size_t k = 1; k < len; ++k) {
        const std::uint8_t cc = byte(i + k);
        if ((cc & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (cc & 0x3F);
    }
    // Reject overlong encodings, surrogates and out-of-range code points.
    if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000)) return 0;
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return len;
}

inline bool isValidUtf8(std::string_view s) {
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t n = validSequenceLength(s, i);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

// Replaces every invalid byte with U+FFFD. Valid input is returned unchanged.
inline std::string sanitizeUtf8(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t n = validSequenceLength(s, i);
        if (n == 0) {
            out += "\xEF\xBF\xBD";
            ++i;
        } else {
            out.append(s.substr(i, n));
            i += n;
        }
    }
    return out;
}

// Number of code points (input assumed valid UTF-8; invalid bytes count as one each).
inline std::size_t codePointCount(std::string_view s) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < s.size(); ++count) {
        const std::size_t n = validSequenceLength(s, i);
        i += (n == 0 ? 1 : n);
    }
    return count;
}

// First maxCodePoints code points of s, never splitting a multi-byte sequence.
inline std::string truncateUtf8(std::string_view s, std::size_t maxCodePoints) {
    std::size_t i = 0;
    for (std::size_t count = 0; i < s.size() && count < maxCodePoints; ++count) {
        const std::size_t n = validSequenceLength(s, i);
        i += (n == 0 ? 1 : n);
    }
    return std::string(s.substr(0, i));
}

}  // namespace irrigation::core::utf8
