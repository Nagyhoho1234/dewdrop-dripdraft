// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

// User-facing ("display") number formatting.
//
// Every number a user reads or types (dialogs, coordinate entry, reports, labels,
// dimension text, spreadsheet CSV) uses the operating system's decimal separator.
// The UI sets the process-wide display format once at start-up from the system
// locale (Windows regional settings, LC_NUMERIC on Linux, macOS preferences).
//
// Machine formats never use this: project JSON, .irrcat, DXF/DWG/MIF/SHP, templates
// and any file meant to be read back by software always use '.' via the classic
// locale / std::to_chars.
//
// When the decimal separator is ',', the list separator becomes ';' (coordinate
// pairs "X;Y", spreadsheet CSV columns), matching spreadsheet conventions.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace irrigation::core {

struct DisplayNumberFormat {
    char decimalSeparator = '.';
    char listSeparator = ',';  // ';' whenever decimalSeparator is ','
};

// Builds a consistent format for a decimal separator ('.' or ',').
[[nodiscard]] DisplayNumberFormat makeDisplayNumberFormat(char decimalSeparator);

// Process-wide display format. Set once at start-up (and by tests); default '.' / ','.
void setDisplayNumberFormat(const DisplayNumberFormat& format);
[[nodiscard]] DisplayNumberFormat displayNumberFormat();

// Fixed-point with `decimals` digits using the display decimal separator.
// Rounds "-0.00" to "0.00"; non-finite values give "-".
[[nodiscard]] std::string formatDisplayFixed(double value, int decimals);

// Replaces the '.' of a classic-locale number string with the display separator.
[[nodiscard]] std::string localizeDecimalPoint(std::string classicNumber);

// Parses a user-typed number, locale-independently: accepts the display decimal
// separator and '.', a leading '+' or '-', and exponents. No group separators,
// no hex, no trailing garbage, finite results only. Surrounding spaces are trimmed.
[[nodiscard]] std::optional<double> parseDisplayNumber(std::string_view text);

}  // namespace irrigation::core
