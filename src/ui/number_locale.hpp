// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

// UI number display/input in the system decimal separator (Windows, Linux, macOS).
//
// Rules for UI code:
//  * Show numbers with formatNumber(...) (or a QDoubleSpinBox, which already uses
//    the default QLocale) — never QString::number / arg(double) for user-facing text.
//  * Read typed numbers with parseNumber(...) — never QString::toDouble /
//    QLineEdit text().toDouble(), which only accept '.'.
//  * Pairs/lists typed or shown to the user are separated by listSeparator()
//    (';' when the decimal separator is ',', otherwise ',').
//  * Machine data (JSON, QSettings, files read back by software) stays '.'.
//
// installSystemNumberFormat() runs once in main(); tests may instead call
// setNumberLocaleForTesting(QLocale(QLocale::Hungarian)) to exercise ',' input.

#pragma once

#include <charconv>
#include <clocale>
#include <cmath>
#include <optional>
#include <string>
#include <system_error>

#include <QChar>
#include <QLocale>
#include <QString>

#include "irrigation/contracts/number_format.hpp"

namespace irrigation::ui {

// Locale used for user-facing numbers: the default QLocale without group separators.
inline QLocale numberLocale() {
    QLocale loc;  // default locale == system locale after installSystemNumberFormat()
    loc.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
    return loc;
}

inline QChar decimalSeparator() {
    return QChar::fromLatin1(irrigation::core::displayNumberFormat().decimalSeparator);
}

inline QChar listSeparator() {
    return QChar::fromLatin1(irrigation::core::displayNumberFormat().listSeparator);
}

// Fixed-point text with the display decimal separator ("-0.00" -> "0.00", non-finite -> "-").
inline QString formatNumber(double value, int decimals) {
    return QString::fromStdString(irrigation::core::formatDisplayFixed(value, decimals));
}

// `significant` significant digits ('%g' style) in the display decimal separator, ASCII
// digits and '-' only, so the text always parses back with parseNumber() whatever the
// system locale (QLocale::toString would emit U+2212 minus, native digits, x10^ exponents).
inline QString formatSignificant(double value, int significant) {
    if (!std::isfinite(value)) {
        return QStringLiteral("-");
    }
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value, std::chars_format::general,
                                   significant < 1 ? 1 : significant);
    if (res.ec != std::errc{}) {
        return QStringLiteral("-");
    }
    return QString::fromStdString(
        irrigation::core::localizeDecimalPoint(std::string(buf, res.ptr)));
}

// "x<sep> y" pair text, e.g. "650123,5; 5250000,2" on a decimal-comma system.
inline QString formatPair(double x, double y, int decimals) {
    return formatNumber(x, decimals) + listSeparator() + QLatin1Char(' ') + formatNumber(y, decimals);
}

// Accepts the display decimal separator and '.', locale-independently.
inline std::optional<double> parseNumber(const QString& text) {
    return irrigation::core::parseDisplayNumber(text.trimmed().toStdString());
}

// Points the core display format and the default QLocale at `locale`.
inline void applyNumberLocale(const QLocale& locale) {
    const QString dp = locale.decimalPoint();  // QString in Qt 6
    const bool comma = dp == QLatin1String(",");
    const bool dot = dp == QLatin1String(".");
    // Separator neither '.' nor ',' (e.g. U+066B): spin boxes (default QLocale) and the
    // core display format would disagree, so fall back to the classic C locale ('.').
    QLocale::setDefault((comma || dot) ? locale : QLocale::c());
    const char sep = comma ? ',' : '.';
    irrigation::core::setDisplayNumberFormat(irrigation::core::makeDisplayNumberFormat(sep));
}

inline void setNumberLocaleForTesting(const QLocale& locale) { applyNumberLocale(locale); }

// Call once after constructing QApplication.
inline void installSystemNumberFormat() {
    // Qt calls setlocale(LC_ALL, "") on Unix, which makes C/C++ number
    // parsing/printing (strtod, printf, std::to_string, iostreams with the global
    // locale, third-party libraries) locale-dependent. All of that is machine
    // I/O; keep it in the "C" numeric locale on every platform.
    std::setlocale(LC_NUMERIC, "C");
    applyNumberLocale(QLocale::system());
}

}  // namespace irrigation::ui
