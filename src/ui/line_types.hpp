// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors
#pragma once

#include <QStringList>

namespace irrigation::ui {

/// Built-in line type identifiers listed in docs/REPORTS_TEMPLATES_AND_UI_APPENDICES.md 5.1.
/// Line type id stored in layers/entities = index + 1.
/// NOTE: the spec text claims 51 entries but its table enumerates 52 identifiers
/// (the utilities row lists 13 names while labelled 12). All listed names are kept.
inline const QStringList& builtInLineTypeNames() {
    static const QStringList names = {
        QStringLiteral("0 (SOLID)"),
        QStringLiteral("SOLID"),
        QStringLiteral("BORDER"),
        QStringLiteral("CENTER"),
        QStringLiteral("DASHDOT"),
        QStringLiteral("DASHED"),
        QStringLiteral("DASHED48"),
        QStringLiteral("DIVIDE"),
        QStringLiteral("DOTS"),
        QStringLiteral("HIDDEN"),
        QStringLiteral("PHANTOM"),
        QStringLiteral("TIE_LINE"),
        QStringLiteral("BORDR_X1"),
        QStringLiteral("BORDR_X2"),
        QStringLiteral("BORDR_X3"),
        QStringLiteral("CL____X1"),
        QStringLiteral("CL____X2"),
        QStringLiteral("CL____X3"),
        QStringLiteral("DOTS__X1"),
        QStringLiteral("DOTS__X2"),
        QStringLiteral("DOTS__X3"),
        QStringLiteral("TYPE___1"),
        QStringLiteral("TYPE___2"),
        QStringLiteral("TYPE___3"),
        QStringLiteral("TYPE___4"),
        QStringLiteral("TYPE___6"),
        QStringLiteral("TYPE___8"),
        QStringLiteral("DIRT__RD"),
        QStringLiteral("GRAVELRD"),
        QStringLiteral("PAVED_RD"),
        QStringLiteral("DITS__X1"),
        QStringLiteral("DITS__X2"),
        QStringLiteral("DITS__X3"),
        QStringLiteral("FL____X1"),
        QStringLiteral("FL____X2"),
        QStringLiteral("FL____X3"),
        QStringLiteral("PL____X1"),
        QStringLiteral("PL____X2"),
        QStringLiteral("PL____X3"),
        QStringLiteral("WATER_X1"),
        QStringLiteral("WATER_X2"),
        QStringLiteral("WATER_X3"),
        QStringLiteral("COLD___W"),
        QStringLiteral("HOT____W"),
        QStringLiteral("RETURN_W"),
        QStringLiteral("SAN___X1"),
        QStringLiteral("SAN___X2"),
        QStringLiteral("SAN___X3"),
        QStringLiteral("GAS___X1"),
        QStringLiteral("GAS___X2"),
        QStringLiteral("GAS___X3"),
        QStringLiteral("VENT____"),
    };
    return names;
}

}  // namespace irrigation::ui
