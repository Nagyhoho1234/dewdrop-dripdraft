#include <cmath>

#include "fixture_builders.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;
using namespace irrigation::fixtures;

TEST_CASE("AC-LAYER-001: New project contains exactly 16 built-in layers") {
    const auto layers = createBuiltInLayers();
    CHECK(layers.size() == 16);

    int builtInCount = 0;
    for (const auto& layer : layers) {
        CHECK(layer.isBuiltIn);
        CHECK(isBuiltInLayerName(layer.name));
        CHECK(!layer.name.empty());
        if (layer.isBuiltIn) {
            ++builtInCount;
        }
        if (layer.name == builtInLayerName(BuiltInLayerId::Temporary)) {
            CHECK(!layer.print);
            CHECK(!layer.isPrintable());
        } else {
            CHECK(layer.print);
            CHECK(layer.isPrintable());
        }
    }
    CHECK_EQ(builtInCount, 16);

    const auto emptyProj = makeEmptyProject(UnitPreset::Metric);
    CHECK_EQ(emptyProj.layers.size(), static_cast<std::size_t>(16));
    CHECK_EQ(emptyProj.schemaVersion, kCurrentProjectSchemaVersion);
}

TEST_CASE("AC-UNIT-001: Metric and US presets configure expected unit enums and labels") {
    const auto metric = UnitSettings::fromPreset(UnitPreset::Metric);
    CHECK_EQ(metric.preset, UnitPreset::Metric);
    CHECK_EQ(metric.distance, LengthUnit::Meter);
    CHECK_EQ(metric.diameter, LengthUnit::Millimeter);
    CHECK_EQ(metric.pressure, PressureUnit::MeterHead);
    CHECK_EQ(metric.flow, FlowUnit::LitersPerMinute);
    CHECK_EQ(metric.velocity, VelocityUnit::MetersPerSecond);
    CHECK_EQ(metric.area, AreaUnit::SquareMeters);
    CHECK_EQ(metric.volume, VolumeUnit::CubicMeters);
    CHECK_EQ(metric.precipitation, PrecipitationUnit::MillimetersPerHour);
    CHECK_EQ(metric.paper, PaperUnit::Millimeter);
    CHECK_EQ(unitPresetLabel(UnitPreset::Metric), std::string("Metric"));

    const auto us = UnitSettings::fromPreset(UnitPreset::US);
    CHECK_EQ(us.preset, UnitPreset::US);
    CHECK_EQ(us.distance, LengthUnit::Foot);
    CHECK_EQ(us.diameter, LengthUnit::Inch);
    CHECK_EQ(us.pressure, PressureUnit::Psi);
    CHECK_EQ(us.flow, FlowUnit::UsGpm);
    CHECK_EQ(us.velocity, VelocityUnit::FeetPerSecond);
    CHECK_EQ(us.area, AreaUnit::SquareFeet);
    CHECK_EQ(us.volume, VolumeUnit::UsGallons);
    CHECK_EQ(us.precipitation, PrecipitationUnit::InchesPerHour);
    CHECK_EQ(us.paper, PaperUnit::Inch);
    CHECK_EQ(unitPresetLabel(UnitPreset::US), std::string("US"));
}

TEST_CASE("AC-UNIT-002: Length, pressure, flow, velocity, area, volume, precipitation conversions") {
    // Length
    CHECK_NEAR(convertLength(100.0, LengthUnit::Foot, LengthUnit::Meter), 30.48, 1e-4);
    CHECK_NEAR(convertLength(1.0, LengthUnit::Inch, LengthUnit::Millimeter), 25.4, 1e-4);
    CHECK_NEAR(convertLength(convertLength(11.4, LengthUnit::Foot, LengthUnit::Meter),
                             LengthUnit::Meter, LengthUnit::Foot),
               11.4, 1e-6);

    // Pressure
    CHECK_NEAR(convertPressure(42.0, PressureUnit::Psi, PressureUnit::MeterHead),
               42.0 * kPsiToMetersHead, 0.05);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::Bar, PressureUnit::KPa), 100.0, 1e-3);
    CHECK_NEAR(convertPressure(convertPressure(28.0, PressureUnit::Psi, PressureUnit::KPa),
                               PressureUnit::KPa, PressureUnit::Psi),
               28.0, 1e-5);

    // Flow
    CHECK_NEAR(convertFlow(10.0, FlowUnit::UsGpm, FlowUnit::LitersPerMinute),
               10.0 * kUsGpmToLitersPerMinute, 0.01);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::LitersPerSecond, FlowUnit::CubicMetersPerHour),
               3.6, 1e-4);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::LitersPerSecond, FlowUnit::LitersPerHour),
               3600.0, 1e-3);

    // Velocity
    CHECK_NEAR(convertVelocity(5.0, VelocityUnit::FeetPerSecond, VelocityUnit::MetersPerSecond),
               1.524, 1e-3);

    // Area
    CHECK_NEAR(convertArea(1.0, AreaUnit::Hectares, AreaUnit::SquareMeters), 10000.0, 1e-3);
    CHECK_NEAR(convertArea(1.0, AreaUnit::Acres, AreaUnit::SquareFeet), 43560.0, 0.5);

    // Volume
    CHECK_NEAR(convertVolume(1.0, VolumeUnit::CubicMeters, VolumeUnit::Liters), 1000.0, 1e-3);
    CHECK_NEAR(convertVolume(1.0, VolumeUnit::UsGallons, VolumeUnit::Liters), 3.785411784, 1e-4);

    // Precipitation
    CHECK_NEAR(convertPrecipitation(1.0, PrecipitationUnit::InchesPerHour,
                                    PrecipitationUnit::MillimetersPerHour),
               25.4, 1e-3);
}

int main() {
    return irrigation::test::runAllTests();
}
