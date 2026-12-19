// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/number_format.hpp"

#include <atomic>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <system_error>

namespace irrigation::core {

namespace {

std::atomic<char> gDecimalSeparator{'.'};
std::atomic<char> gListSeparator{','};

std::string_view trimSpaces(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

}  // namespace

DisplayNumberFormat makeDisplayNumberFormat(char decimalSeparator) {
    DisplayNumberFormat f;
    f.decimalSeparator = (decimalSeparator == ',') ? ',' : '.';
    f.listSeparator = (f.decimalSeparator == ',') ? ';' : ',';
    return f;
}

void setDisplayNumberFormat(const DisplayNumberFormat& format) {
    const auto f = makeDisplayNumberFormat(format.decimalSeparator);
    gDecimalSeparator.store(f.decimalSeparator, std::memory_order_relaxed);
    gListSeparator.store(f.listSeparator, std::memory_order_relaxed);
}

DisplayNumberFormat displayNumberFormat() {
    DisplayNumberFormat f;
    f.decimalSeparator = gDecimalSeparator.load(std::memory_order_relaxed);
    f.listSeparator = gListSeparator.load(std::memory_order_relaxed);
    return f;
}

std::string localizeDecimalPoint(std::string classicNumber) {
    const char sep = gDecimalSeparator.load(std::memory_order_relaxed);
    if (sep != '.') {
        for (char& c : classicNumber) {
            if (c == '.') c = sep;
        }
    }
    return classicNumber;
}

std::string formatDisplayFixed(double value, int decimals) {
    if (!std::isfinite(value)) {
        return "-";
    }
    if (decimals < 0) decimals = 0;
    if (decimals > 15) decimals = 15;
    const double threshold = 0.5 * std::pow(10.0, -decimals);
    if (std::fabs(value) < threshold) {
        value = 0.0;
    }
    char buf[512];  // 1.8e308 with 15 decimals needs ~330 chars
    const auto res = std::to_chars(buf, buf + sizeof(buf), value, std::chars_format::fixed, decimals);
    if (res.ec != std::errc{}) {
        return "-";
    }
    return localizeDecimalPoint(std::string(buf, res.ptr));
}

std::string formatDisplaySignificant(double value, int digits) {
    if (!std::isfinite(value)) {
        return "-";
    }
    if (digits < 1) digits = 1;
    if (digits > 17) digits = 17;
    if (value == 0.0) value = 0.0;  // drop negative zero
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value, std::chars_format::general, digits);
    if (res.ec != std::errc{}) {
        return "-";
    }
    return localizeDecimalPoint(std::string(buf, res.ptr));
}

std::string formatDisplayPair(double x, double y, int decimals) {
    std::string out = formatDisplayFixed(x, decimals);
    out += gListSeparator.load(std::memory_order_relaxed);
    out += ' ';
    out += formatDisplayFixed(y, decimals);
    return out;
}

std::optional<double> parseDisplayNumber(std::string_view text) {
    std::string_view s = trimSpaces(text);
    if (s.empty()) {
        return std::nullopt;
    }
    std::string body;
    body.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        // U+2212 MINUS SIGN (UTF-8 E2 88 92), emitted by some locales, is a '-'.
        if (i + 2 < s.size() && static_cast<unsigned char>(s[i]) == 0xE2 &&
            static_cast<unsigned char>(s[i + 1]) == 0x88 && static_cast<unsigned char>(s[i + 2]) == 0x92) {
            body.push_back('-');
            i += 2;
        } else {
            body.push_back(s[i]);
        }
    }
    const char sep = gDecimalSeparator.load(std::memory_order_relaxed);
    if (sep != '.') {
        for (char& c : body) {
            if (c == sep) c = '.';
        }
    }
    std::string_view v = body;
    bool negative = false;
    if (v.front() == '+' || v.front() == '-') {
        negative = v.front() == '-';
        v.remove_prefix(1);
    }
    if (v.empty() || v.front() == '+' || v.front() == '-') {
        return std::nullopt;
    }
    if (v.size() >= 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
        return std::nullopt;
    }
    if (v.find('.') != v.rfind('.')) {
        return std::nullopt;  // "1.2.3" or mixed separators
    }
    double out = 0.0;
    const auto res = std::from_chars(v.data(), v.data() + v.size(), out, std::chars_format::general);
    if (res.ec != std::errc{} || res.ptr != v.data() + v.size() || !std::isfinite(out)) {
        return std::nullopt;
    }
    return negative ? -out : out;
}

}  // namespace irrigation::core
