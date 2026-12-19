// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <QColor>

#include "irrigation/ui/theme_contract.hpp"

namespace irrigation::ui::style::detail {

struct ThemeTokens {
    QColor windowBg;
    QColor surface;
    QColor surfaceElevated;
    QColor surfaceSunken;
    QColor surfaceHover;
    QColor surfacePressed;
    QColor surfaceChecked;

    QColor borderSubtle;
    QColor border;
    QColor borderStrong;

    QColor textPrimary;
    QColor textSecondary;
    QColor textMuted;
    QColor textDisabled;

    QColor accent;
    QColor accentHover;
    QColor accentPressed;
    QColor accentTint;
    QColor accentText;

    QColor selectionBg;
    QColor selectionText;

    QColor success;
    QColor warning;
    QColor error;
    QColor info;

    QColor canvasBg;
    QColor canvasGridMinor;
    QColor canvasGridMajor;

    QColor tooltipBg;
    QColor tooltipText;
};

inline ThemeTokens tokensFor(ThemeMode mode) {
    if (mode == ThemeMode::Dark) {
        return ThemeTokens{
            QColor(QStringLiteral("#1B2026")),  // windowBg
            QColor(QStringLiteral("#222830")),  // surface
            QColor(QStringLiteral("#272E37")),  // surfaceElevated
            QColor(QStringLiteral("#161A20")),  // surfaceSunken
            QColor(QStringLiteral("#303945")),  // surfaceHover
            QColor(QStringLiteral("#3A4554")),  // surfacePressed
            QColor(QStringLiteral("#203946")),  // surfaceChecked
            QColor(QStringLiteral("#2C343F")),  // borderSubtle
            QColor(QStringLiteral("#394350")),  // border
            QColor(QStringLiteral("#4E5B6B")),  // borderStrong
            QColor(QStringLiteral("#E2E8EF")),  // textPrimary
            QColor(QStringLiteral("#A8B4C2")),  // textSecondary
            QColor(QStringLiteral("#7E8C9C")),  // textMuted
            QColor(QStringLiteral("#5C6775")),  // textDisabled
            QColor(QStringLiteral("#4FA3C2")),  // accent
            QColor(QStringLiteral("#64B4D1")),  // accentHover
            QColor(QStringLiteral("#3C8CA9")),  // accentPressed
            QColor(QStringLiteral("#1F3946")),  // accentTint
            QColor(QStringLiteral("#0F1A22")),  // accentText
            QColor(QStringLiteral("#26495A")),  // selectionBg
            QColor(QStringLiteral("#EDF4F8")),  // selectionText
            QColor(QStringLiteral("#4EA882")),  // success
            QColor(QStringLiteral("#DCA04A")),  // warning
            QColor(QStringLiteral("#DE6B6B")),  // error
            QColor(QStringLiteral("#5FA0E0")),  // info
            QColor(QStringLiteral("#171C22")),  // canvasBg
            QColor(QStringLiteral("#222933")),  // canvasGridMinor
            QColor(QStringLiteral("#2E3744")),  // canvasGridMajor
            QColor(QStringLiteral("#11151A")),  // tooltipBg
            QColor(QStringLiteral("#E2E8EF")),  // tooltipText
        };
    }

    return ThemeTokens{
        QColor(QStringLiteral("#F3F5F7")),  // windowBg
        QColor(QStringLiteral("#FFFFFF")),  // surface
        QColor(QStringLiteral("#F8FAFC")),  // surfaceElevated
        QColor(QStringLiteral("#EBEEF2")),  // surfaceSunken
        QColor(QStringLiteral("#E6ECF2")),  // surfaceHover
        QColor(QStringLiteral("#D8E2EC")),  // surfacePressed
        QColor(QStringLiteral("#DCECF2")),  // surfaceChecked
        QColor(QStringLiteral("#E1E6EC")),  // borderSubtle
        QColor(QStringLiteral("#CFD7E0")),  // border
        QColor(QStringLiteral("#AEB9C6")),  // borderStrong
        QColor(QStringLiteral("#1E2833")),  // textPrimary
        QColor(QStringLiteral("#4D5C6B")),  // textSecondary
        QColor(QStringLiteral("#6E7D8C")),  // textMuted
        QColor(QStringLiteral("#98A4B0")),  // textDisabled
        QColor(QStringLiteral("#1F6F8B")),  // accent
        QColor(QStringLiteral("#185A72")),  // accentHover
        QColor(QStringLiteral("#12475B")),  // accentPressed
        QColor(QStringLiteral("#E4F0F5")),  // accentTint
        QColor(QStringLiteral("#FFFFFF")),  // accentText
        QColor(QStringLiteral("#CCE3EC")),  // selectionBg
        QColor(QStringLiteral("#132632")),  // selectionText
        QColor(QStringLiteral("#2E7D5B")),  // success
        QColor(QStringLiteral("#B36B16")),  // warning
        QColor(QStringLiteral("#B83B3B")),  // error
        QColor(QStringLiteral("#2B6CB0")),  // info
        QColor(QStringLiteral("#F7F9FB")),  // canvasBg
        QColor(QStringLiteral("#E4EAF0")),  // canvasGridMinor
        QColor(QStringLiteral("#D2DCE6")),  // canvasGridMajor
        QColor(QStringLiteral("#1E2833")),  // tooltipBg
        QColor(QStringLiteral("#F3F5F7")),  // tooltipText
    };
}

}  // namespace irrigation::ui::style::detail
