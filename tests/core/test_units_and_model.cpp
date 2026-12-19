#include <array>
#include <cmath>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/units.hpp"
#include "test_harness.hpp"

using namespace irrigation::core;

TEST_CASE("Unit presets populate expected defaults and symbols") {
    const UnitSettings metric = UnitSettings::fromPreset(UnitPreset::Metric);
    CHECK(metric.preset == UnitPreset::Metric);
    CHECK(metric.distance == LengthUnit::Meter);
    CHECK(metric.diameter == LengthUnit::Millimeter);
    CHECK(metric.pressure == PressureUnit::MeterHead);
    CHECK(metric.flow == FlowUnit::LitersPerMinute);
    CHECK(metric.velocity == VelocityUnit::MetersPerSecond);
    CHECK(metric.area == AreaUnit::SquareMeters);
    CHECK(metric.volume == VolumeUnit::CubicMeters);
    CHECK(metric.precipitation == PrecipitationUnit::MillimetersPerHour);
    CHECK(metric.paper == PaperUnit::Millimeter);
    CHECK(unitPresetLabel(UnitPreset::Metric) == "Metric");

    const UnitSettings us = UnitSettings::fromPreset(UnitPreset::US);
    CHECK(us.preset == UnitPreset::US);
    CHECK(us.distance == LengthUnit::Foot);
    CHECK(us.diameter == LengthUnit::Inch);
    CHECK(us.pressure == PressureUnit::Psi);
    CHECK(us.flow == FlowUnit::UsGpm);
    CHECK(us.velocity == VelocityUnit::FeetPerSecond);
    CHECK(us.area == AreaUnit::SquareFeet);
    CHECK(us.volume == VolumeUnit::UsGallons);
    CHECK(us.precipitation == PrecipitationUnit::InchesPerHour);
    CHECK(us.paper == PaperUnit::Inch);
    CHECK(unitPresetLabel(UnitPreset::US) == "US");

    CHECK(lengthUnitSymbol(LengthUnit::Meter) == "m");
    CHECK(lengthUnitSymbol(LengthUnit::Millimeter) == "mm");
    CHECK(lengthUnitSymbol(LengthUnit::Foot) == "ft");
    CHECK(lengthUnitSymbol(LengthUnit::Inch) == "in");

    CHECK(pressureUnitSymbol(PressureUnit::MeterHead) == "m");
    CHECK(pressureUnitSymbol(PressureUnit::FootHead) == "ft");
    CHECK(pressureUnitSymbol(PressureUnit::KPa) == "kPa");
    CHECK(pressureUnitSymbol(PressureUnit::KgPerCm2) == "kg/cm2");
    CHECK(pressureUnitSymbol(PressureUnit::Psi) == "psi");
    CHECK(pressureUnitSymbol(PressureUnit::Atm) == "atm");
    CHECK(pressureUnitSymbol(PressureUnit::Bar) == "bar");

    CHECK(flowUnitSymbol(FlowUnit::LitersPerSecond) == "L/s");
    CHECK(flowUnitSymbol(FlowUnit::LitersPerMinute) == "L/min");
    CHECK(flowUnitSymbol(FlowUnit::LitersPerHour) == "L/h");
    CHECK(flowUnitSymbol(FlowUnit::CubicMetersPerHour) == "m3/h");
    CHECK(flowUnitSymbol(FlowUnit::UsGpm) == "US gpm");
    CHECK(flowUnitSymbol(FlowUnit::UsGph) == "US gph");
    CHECK(flowUnitSymbol(FlowUnit::ImperialGpm) == "Imp gpm");
    CHECK(flowUnitSymbol(FlowUnit::ImperialGph) == "Imp gph");
}

TEST_CASE("Length conversions and exact round-trips") {
    CHECK_NEAR(convertLength(1.0, LengthUnit::Meter, LengthUnit::Millimeter), 1000.0, 1e-9);
    CHECK_NEAR(convertLength(1.0, LengthUnit::Foot, LengthUnit::Meter), 0.3048, 1e-9);
    CHECK_NEAR(convertLength(1.0, LengthUnit::Inch, LengthUnit::Millimeter), 25.4, 1e-9);
    CHECK_NEAR(convertLength(1.0, LengthUnit::Foot, LengthUnit::Inch), 12.0, 1e-9);

    const std::array<LengthUnit, 4> units = {
        LengthUnit::Meter, LengthUnit::Millimeter, LengthUnit::Foot, LengthUnit::Inch};
    const double val = 123.456789;
    for (auto u1 : units) {
        for (auto u2 : units) {
            const double rt = convertLength(convertLength(val, u1, u2), u2, u1);
            CHECK_NEAR(rt, val, 1e-9);
        }
    }
}

TEST_CASE("Pressure conversions and exact round-trips") {
    CHECK_NEAR(convertPressure(1.0, PressureUnit::MeterHead, PressureUnit::KPa), 9.80665, 1e-9);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::FootHead, PressureUnit::Psi),
               0.4335275019, 1e-6);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::Bar, PressureUnit::KPa), 100.0, 1e-9);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::Atm, PressureUnit::KPa), 101.325, 1e-9);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::KgPerCm2, PressureUnit::KPa), 98.0665, 1e-9);
    CHECK_NEAR(convertPressure(1.0, PressureUnit::MeterHead, PressureUnit::KgPerCm2), 0.1, 1e-9);

    const std::array<PressureUnit, 7> units = {
        PressureUnit::MeterHead, PressureUnit::FootHead, PressureUnit::KPa,
        PressureUnit::KgPerCm2,  PressureUnit::Psi,      PressureUnit::Atm,
        PressureUnit::Bar};
    const double val = 42.5;
    for (auto u1 : units) {
        for (auto u2 : units) {
            const double rt = convertPressure(convertPressure(val, u1, u2), u2, u1);
            CHECK_NEAR(rt, val, 1e-9);
        }
    }
}

TEST_CASE("Flow conversions and exact round-trips") {
    CHECK_NEAR(convertFlow(1.0, FlowUnit::LitersPerSecond, FlowUnit::LitersPerMinute), 60.0, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::LitersPerSecond, FlowUnit::LitersPerHour), 3600.0, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::LitersPerSecond, FlowUnit::CubicMetersPerHour), 3.6, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::UsGpm, FlowUnit::LitersPerMinute), 3.785411784, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::UsGpm, FlowUnit::UsGph), 60.0, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::ImperialGpm, FlowUnit::LitersPerMinute), 4.54609, 1e-9);
    CHECK_NEAR(convertFlow(1.0, FlowUnit::ImperialGpm, FlowUnit::ImperialGph), 60.0, 1e-9);

    const std::array<FlowUnit, 8> units = {
        FlowUnit::LitersPerSecond, FlowUnit::LitersPerMinute, FlowUnit::LitersPerHour,
        FlowUnit::CubicMetersPerHour, FlowUnit::UsGpm, FlowUnit::UsGph,
        FlowUnit::ImperialGpm, FlowUnit::ImperialGph};
    const double val = 17.25;
    for (auto u1 : units) {
        for (auto u2 : units) {
            const double rt = convertFlow(convertFlow(val, u1, u2), u2, u1);
            CHECK_NEAR(rt, val, 1e-9);
        }
    }
}

TEST_CASE("Velocity, Area, Volume, and Precipitation conversions and round-trips") {
    CHECK_NEAR(convertVelocity(1.0, VelocityUnit::FeetPerSecond, VelocityUnit::MetersPerSecond),
               0.3048, 1e-9);
    CHECK_NEAR(convertVelocity(convertVelocity(5.0, VelocityUnit::FeetPerSecond,
                                               VelocityUnit::MetersPerSecond),
                               VelocityUnit::MetersPerSecond, VelocityUnit::FeetPerSecond),
               5.0, 1e-9);

    CHECK_NEAR(convertArea(1.0, AreaUnit::Hectares, AreaUnit::SquareMeters), 10000.0, 1e-9);
    CHECK_NEAR(convertArea(1.0, AreaUnit::Acres, AreaUnit::SquareFeet), 43560.0, 1e-9);
    const std::array<AreaUnit, 4> aUnits = {
        AreaUnit::SquareMeters, AreaUnit::Hectares, AreaUnit::SquareFeet, AreaUnit::Acres};
    for (auto u1 : aUnits) {
        for (auto u2 : aUnits) {
            CHECK_NEAR(convertArea(convertArea(150.25, u1, u2), u2, u1), 150.25, 1e-9);
        }
    }

    CHECK_NEAR(convertVolume(1.0, VolumeUnit::CubicMeters, VolumeUnit::Liters), 1000.0, 1e-9);
    CHECK_NEAR(convertVolume(1.0, VolumeUnit::UsGallons, VolumeUnit::Liters), 3.785411784, 1e-9);
    CHECK_NEAR(convertVolume(1.0, VolumeUnit::AcreFeet, VolumeUnit::CubicFeet), 43560.0, 1e-9);
    const std::array<VolumeUnit, 5> vUnits = {
        VolumeUnit::CubicMeters, VolumeUnit::Liters, VolumeUnit::UsGallons,
        VolumeUnit::CubicFeet, VolumeUnit::AcreFeet};
    for (auto u1 : vUnits) {
        for (auto u2 : vUnits) {
            CHECK_NEAR(convertVolume(convertVolume(88.5, u1, u2), u2, u1), 88.5, 1e-9);
        }
    }

    CHECK_NEAR(convertPrecipitation(1.0, PrecipitationUnit::InchesPerHour,
                                    PrecipitationUnit::MillimetersPerHour),
               25.4, 1e-9);
    CHECK_NEAR(convertPrecipitation(convertPrecipitation(12.7,
                                                         PrecipitationUnit::MillimetersPerHour,
                                                         PrecipitationUnit::InchesPerHour),
                                    PrecipitationUnit::InchesPerHour,
                                    PrecipitationUnit::MillimetersPerHour),
               12.7, 1e-9);
}

TEST_CASE("Built-in layers cover all 16 layers with expected printability") {
    const auto layers = createBuiltInLayers();
    CHECK(layers.size() == 16);
    CHECK(isBuiltInLayerName("PIPES"));
    CHECK(isBuiltInLayerName("TEMPORARY"));
    CHECK(isBuiltInLayerName("OUTLET_WETTED_RADII"));
    CHECK(!isBuiltInLayerName("USER_CUSTOM_LAYER"));

    for (const auto& layer : layers) {
        CHECK(layer.isBuiltIn);
        if (layer.name == "TEMPORARY") {
            CHECK(!layer.show);
            CHECK(!layer.print);
            CHECK(!layer.isPrintable());
            CHECK(layer.color == ColorRgba({192, 192, 192, 255}));
        } else {
            CHECK(layer.show);
            CHECK(layer.print);
            CHECK(layer.isPrintable());
        }
        if (layer.name == "ELEVATIONS") {
            CHECK(layer.color == ColorRgba({255, 128, 0, 255}));
        }
        if (layer.name == "PLOT_TEMPLATE") {
            CHECK(layer.color == ColorRgba({220, 40, 40, 255}));
        }
    }
}

TEST_CASE("portsCanMate enforces exact connection tuple and gender opposition") {
    ConnectionPort pvcMale25{"PVC", ConnectionGender::Male, "S", 25.0, {}};
    ConnectionPort pvcFemale25{"PVC", ConnectionGender::Female, "S", 25.0, {}};
    ConnectionPort pvcMale25Other{"PVC", ConnectionGender::Male, "S", 25.0, {}};
    ConnectionPort pvcFemale32{"PVC", ConnectionGender::Female, "S", 32.0, {}};
    ConnectionPort pvcFemale25Threaded{"PVC", ConnectionGender::Female, "T", 25.0, {}};
    ConnectionPort nptFemale25{"NPT", ConnectionGender::Female, "S", 25.0, {}};
    ConnectionPort nonePort{"NONE", ConnectionGender::None, "", 25.0, {}};
    ConnectionPort emptyPort;
    ConnectionPort blankCodeMale{"", ConnectionGender::Male, "S", 25.0, {}};
    ConnectionPort blankCodeFemale{"", ConnectionGender::Female, "S", 25.0, {}};

    CHECK(portsCanMate(pvcMale25, pvcFemale25));
    CHECK(portsCanMate(pvcFemale25, pvcMale25));
    CHECK(!portsCanMate(pvcMale25, pvcMale25Other));
    CHECK(!portsCanMate(pvcMale25, pvcFemale32));
    CHECK(!portsCanMate(pvcMale25, pvcFemale25Threaded));
    CHECK(!portsCanMate(pvcMale25, nptFemale25));
    CHECK(!portsCanMate(pvcMale25, nonePort));
    CHECK(!portsCanMate(nonePort, nonePort));
    CHECK(!portsCanMate(pvcMale25, emptyPort));
    CHECK(!portsCanMate(blankCodeMale, blankCodeFemale));
}

TEST_CASE("Project addEntity assigns UIDs and default layers") {
    Project proj = Project::createNew(UnitPreset::US, DesignSize::Small);
    CHECK(proj.metadata.designSize == DesignSize::Small);
    CHECK(proj.units.preset == UnitPreset::US);
    CHECK(proj.layers.size() == 16);

    WaterSupplyEntity ws;
    ws.position = {0.0, 0.0};
    ws.name = "WS 1";
    const EntityId wsId = proj.addEntity(ws);
    CHECK(wsId == 1);
    const auto* found = proj.findEntity(wsId);
    REQUIRE(found != nullptr);
    CHECK(getEntityBase(*found).layer == "MISC_HYDRAULIC");
    CHECK(getEntityType(*found) == EntityType::WaterSupply);

    OutletEntity out;
    out.base.uid = 10;
    out.base.layer = "CUSTOM";
    const EntityId outId = proj.addEntity(out);
    CHECK(outId == 10);
    CHECK(proj.nextEntityUid == 11);
    CHECK(getEntityBase(*proj.findEntity(outId)).layer == "CUSTOM");
}

TEST_CASE("WP3: Project uid allocation never wraps and rejects out-of-range uids") {
    Project p = Project::createNew();
    p.nextEntityUid = kMaxEntityId;
    HydraulicJunctionEntity a;
    CHECK_EQ(p.addEntity(a), kMaxEntityId);
    HydraulicJunctionEntity b;
    CHECK_EQ(p.addEntity(b), kInvalidEntityId);  // exhausted: no wrap to 0/1
    CHECK(p.entities.size() == 1u);

    HydraulicJunctionEntity huge;
    huge.base.uid = kMaxEntityId + 1;
    CHECK_EQ(p.addEntity(huge), kInvalidEntityId);
    CHECK(p.entities.size() == 1u);
}
