// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/units.hpp"

namespace irrigation::core {

UnitSettings UnitSettings::fromPreset(UnitPreset p) {
    UnitSettings s;
    s.preset = p;
    if (p == UnitPreset::US) {
        s.distance = LengthUnit::Foot;
        s.diameter = LengthUnit::Inch;
        s.pressure = PressureUnit::Psi;
        s.flow = FlowUnit::UsGpm;
        s.velocity = VelocityUnit::FeetPerSecond;
        s.area = AreaUnit::SquareFeet;
        s.volume = VolumeUnit::UsGallons;
        s.precipitation = PrecipitationUnit::InchesPerHour;
        s.paper = PaperUnit::Inch;
        s.importedCadBase = LengthUnit::Foot;
    } else {
        s.distance = LengthUnit::Meter;
        s.diameter = LengthUnit::Millimeter;
        s.pressure = PressureUnit::MeterHead;
        s.flow = FlowUnit::LitersPerMinute;
        s.velocity = VelocityUnit::MetersPerSecond;
        s.area = AreaUnit::SquareMeters;
        s.volume = VolumeUnit::CubicMeters;
        s.precipitation = PrecipitationUnit::MillimetersPerHour;
        s.paper = PaperUnit::Millimeter;
        s.importedCadBase = LengthUnit::Meter;
    }
    return s;
}

namespace {

constexpr double kGravityMs2 = 9.80665;
constexpr double kFootToMeter = 0.3048;
constexpr double kInchToMeter = 0.0254;
constexpr double kUsGallonToLiter = 3.785411784;
constexpr double kImperialGallonToLiter = 4.54609;
constexpr double kPsiToKpa = 6.894757293168361;
constexpr double kAtmToKpa = 101.325;
constexpr double kKgPerCm2ToKpa = 98.0665;
constexpr double kBarToKpa = 100.0;

[[nodiscard]] double lengthFactorToMeters(LengthUnit unit) {
    switch (unit) {
        case LengthUnit::Meter: return 1.0;
        case LengthUnit::Millimeter: return 0.001;
        case LengthUnit::Foot: return kFootToMeter;
        case LengthUnit::Inch: return kInchToMeter;
        case LengthUnit::Centimeter: return 0.01;
    }
    return 1.0;
}

[[nodiscard]] double pressureFactorToKpa(PressureUnit unit) {
    switch (unit) {
        case PressureUnit::MeterHead: return kGravityMs2;
        case PressureUnit::FootHead: return kFootToMeter * kGravityMs2;
        case PressureUnit::KPa: return 1.0;
        case PressureUnit::KgPerCm2: return kKgPerCm2ToKpa;
        case PressureUnit::Psi: return kPsiToKpa;
        case PressureUnit::Atm: return kAtmToKpa;
        case PressureUnit::Bar: return kBarToKpa;
    }
    return 1.0;
}

[[nodiscard]] double flowFactorToLps(FlowUnit unit) {
    switch (unit) {
        case FlowUnit::LitersPerSecond: return 1.0;
        case FlowUnit::LitersPerMinute: return 1.0 / 60.0;
        case FlowUnit::LitersPerHour: return 1.0 / 3600.0;
        case FlowUnit::CubicMetersPerHour: return 1000.0 / 3600.0;
        case FlowUnit::UsGpm: return kUsGallonToLiter / 60.0;
        case FlowUnit::UsGph: return kUsGallonToLiter / 3600.0;
        case FlowUnit::ImperialGpm: return kImperialGallonToLiter / 60.0;
        case FlowUnit::ImperialGph: return kImperialGallonToLiter / 3600.0;
    }
    return 1.0;
}

[[nodiscard]] double velocityFactorToMps(VelocityUnit unit) {
    switch (unit) {
        case VelocityUnit::MetersPerSecond: return 1.0;
        case VelocityUnit::FeetPerSecond: return kFootToMeter;
    }
    return 1.0;
}

[[nodiscard]] double areaFactorToSqMeters(AreaUnit unit) {
    switch (unit) {
        case AreaUnit::SquareMeters: return 1.0;
        case AreaUnit::Hectares: return 10000.0;
        case AreaUnit::SquareFeet: return kFootToMeter * kFootToMeter;
        case AreaUnit::Acres: return 43560.0 * kFootToMeter * kFootToMeter;
    }
    return 1.0;
}

[[nodiscard]] double volumeFactorToCubicMeters(VolumeUnit unit) {
    switch (unit) {
        case VolumeUnit::CubicMeters: return 1.0;
        case VolumeUnit::Liters: return 0.001;
        case VolumeUnit::UsGallons: return kUsGallonToLiter * 0.001;
        case VolumeUnit::CubicFeet: return kFootToMeter * kFootToMeter * kFootToMeter;
        case VolumeUnit::AcreFeet:
            return 43560.0 * kFootToMeter * kFootToMeter * kFootToMeter;
    }
    return 1.0;
}

[[nodiscard]] double precipitationFactorToMmh(PrecipitationUnit unit) {
    switch (unit) {
        case PrecipitationUnit::MillimetersPerHour: return 1.0;
        case PrecipitationUnit::InchesPerHour: return 25.4;
    }
    return 1.0;
}

}  // namespace

double convertLength(double value, LengthUnit from, LengthUnit to) {
    if (from == to) {
        return value;
    }
    return value * (lengthFactorToMeters(from) / lengthFactorToMeters(to));
}

double convertPressure(double value, PressureUnit from, PressureUnit to) {
    if (from == to) {
        return value;
    }
    return value * (pressureFactorToKpa(from) / pressureFactorToKpa(to));
}

double convertFlow(double value, FlowUnit from, FlowUnit to) {
    if (from == to) {
        return value;
    }
    return value * (flowFactorToLps(from) / flowFactorToLps(to));
}

double convertVelocity(double value, VelocityUnit from, VelocityUnit to) {
    if (from == to) {
        return value;
    }
    return value * (velocityFactorToMps(from) / velocityFactorToMps(to));
}

double convertArea(double value, AreaUnit from, AreaUnit to) {
    if (from == to) {
        return value;
    }
    return value * (areaFactorToSqMeters(from) / areaFactorToSqMeters(to));
}

double convertVolume(double value, VolumeUnit from, VolumeUnit to) {
    if (from == to) {
        return value;
    }
    return value * (volumeFactorToCubicMeters(from) / volumeFactorToCubicMeters(to));
}

double convertPrecipitation(double value,
                            PrecipitationUnit from,
                            PrecipitationUnit to) {
    if (from == to) {
        return value;
    }
    return value * (precipitationFactorToMmh(from) / precipitationFactorToMmh(to));
}

std::string unitPresetLabel(UnitPreset preset) {
    return preset == UnitPreset::US ? "US" : "Metric";
}

std::string lengthUnitSymbol(LengthUnit unit) {
    switch (unit) {
        case LengthUnit::Meter: return "m";
        case LengthUnit::Millimeter: return "mm";
        case LengthUnit::Foot: return "ft";
        case LengthUnit::Inch: return "in";
        case LengthUnit::Centimeter: return "cm";
    }
    return "m";
}

std::string pressureUnitSymbol(PressureUnit unit) {
    switch (unit) {
        case PressureUnit::MeterHead: return "m";
        case PressureUnit::FootHead: return "ft";
        case PressureUnit::KPa: return "kPa";
        case PressureUnit::KgPerCm2: return "kg/cm2";
        case PressureUnit::Psi: return "psi";
        case PressureUnit::Atm: return "atm";
        case PressureUnit::Bar: return "bar";
    }
    return "m";
}

std::string flowUnitSymbol(FlowUnit unit) {
    switch (unit) {
        case FlowUnit::LitersPerSecond: return "L/s";
        case FlowUnit::LitersPerMinute: return "L/min";
        case FlowUnit::LitersPerHour: return "L/h";
        case FlowUnit::CubicMetersPerHour: return "m3/h";
        case FlowUnit::UsGpm: return "US gpm";
        case FlowUnit::UsGph: return "US gph";
        case FlowUnit::ImperialGpm: return "Imp gpm";
        case FlowUnit::ImperialGph: return "Imp gph";
    }
    return "L/min";
}

}  // namespace irrigation::core
