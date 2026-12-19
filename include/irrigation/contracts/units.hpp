// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <string>

#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class UnitPreset {
    Metric,
    US
};

enum class LengthUnit {
    Meter,
    Millimeter,
    Foot,
    Inch,
    Centimeter
};

enum class PressureUnit {
    MeterHead,
    FootHead,
    KPa,
    KgPerCm2,
    Psi,
    Atm,
    Bar
};

enum class FlowUnit {
    LitersPerSecond,
    LitersPerMinute,
    LitersPerHour,
    CubicMetersPerHour,
    UsGpm,
    UsGph,
    ImperialGpm,
    ImperialGph
};

enum class VelocityUnit {
    MetersPerSecond,
    FeetPerSecond
};

enum class AreaUnit {
    SquareMeters,
    Hectares,
    SquareFeet,
    Acres
};

enum class VolumeUnit {
    CubicMeters,
    Liters,
    UsGallons,
    CubicFeet,
    AcreFeet
};

enum class PrecipitationUnit {
    MillimetersPerHour,
    InchesPerHour
};

enum class PaperUnit {
    Millimeter,
    Inch
};

struct UnitSettings {
    UnitPreset preset = UnitPreset::Metric;
    LengthUnit distance = LengthUnit::Meter;
    LengthUnit diameter = LengthUnit::Millimeter;
    PressureUnit pressure = PressureUnit::MeterHead;
    FlowUnit flow = FlowUnit::LitersPerMinute;
    VelocityUnit velocity = VelocityUnit::MetersPerSecond;
    AreaUnit area = AreaUnit::SquareMeters;
    VolumeUnit volume = VolumeUnit::CubicMeters;
    PrecipitationUnit precipitation = PrecipitationUnit::MillimetersPerHour;
    PaperUnit paper = PaperUnit::Millimeter;
    LengthUnit importedCadBase = LengthUnit::Meter;
    int statusBarPrecision = 2;
    UnknownData unknown;

    static UnitSettings fromPreset(UnitPreset p);

    bool operator==(const UnitSettings& other) const = default;
};

[[nodiscard]] double convertLength(double value, LengthUnit from, LengthUnit to);
[[nodiscard]] double convertPressure(double value, PressureUnit from, PressureUnit to);
[[nodiscard]] double convertFlow(double value, FlowUnit from, FlowUnit to);
[[nodiscard]] double convertVelocity(double value, VelocityUnit from, VelocityUnit to);
[[nodiscard]] double convertArea(double value, AreaUnit from, AreaUnit to);
[[nodiscard]] double convertVolume(double value, VolumeUnit from, VolumeUnit to);
[[nodiscard]] double convertPrecipitation(double value,
                                          PrecipitationUnit from,
                                          PrecipitationUnit to);

[[nodiscard]] std::string unitPresetLabel(UnitPreset preset);
[[nodiscard]] std::string lengthUnitSymbol(LengthUnit unit);
[[nodiscard]] std::string pressureUnitSymbol(PressureUnit unit);
[[nodiscard]] std::string flowUnitSymbol(FlowUnit unit);

}  // namespace irrigation::core
