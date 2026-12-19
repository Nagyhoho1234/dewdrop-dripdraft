// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/entities.hpp"

#include "irrigation/contracts/layers.hpp"

namespace irrigation::core {

EntityId getEntityId(const EntityVariant& entity) {
    return getEntityBase(entity).uid;
}

EntityType getEntityType(const EntityVariant& entity) {
    return std::visit(
        [](const auto& e) -> EntityType {
            using T = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<T, WaterSupplyEntity>) return EntityType::WaterSupply;
            else if constexpr (std::is_same_v<T, PipeEntity>) return EntityType::Pipe;
            else if constexpr (std::is_same_v<T, TapeEntity>) return EntityType::Tape;
            else if constexpr (std::is_same_v<T, ControlValveEntity>) return EntityType::ControlValve;
            else if constexpr (std::is_same_v<T, OutletEntity>) return EntityType::Outlet;
            else if constexpr (std::is_same_v<T, PumpEntity>) return EntityType::Pump;
            else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) return EntityType::MiscHydraulic;
            else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) return EntityType::HydraulicJunction;
            else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) return EntityType::IrrigationArea;
            else if constexpr (std::is_same_v<T, ContourEntity>) return EntityType::Contour;
            else if constexpr (std::is_same_v<T, SpotHeightEntity>) return EntityType::SpotHeight;
            else if constexpr (std::is_same_v<T, WireEntity>) return EntityType::Wire;
            else if constexpr (std::is_same_v<T, ControllerEntity>) return EntityType::Controller;
            else if constexpr (std::is_same_v<T, LightEntity>) return EntityType::Light;
            else if constexpr (std::is_same_v<T, MiscElectricalEntity>) return EntityType::MiscElectrical;
            else if constexpr (std::is_same_v<T, ElectricalJunctionEntity>) return EntityType::ElectricalJunction;
            else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) return EntityType::GeometricPrimitive;
            else return EntityType::RasterImage;
        },
        entity);
}

const EntityBase& getEntityBase(const EntityVariant& entity) {
    return std::visit([](const auto& e) -> const EntityBase& { return e.base; }, entity);
}

EntityBase& getEntityBaseMutable(EntityVariant& entity) {
    return std::visit([](auto& e) -> EntityBase& { return e.base; }, entity);
}

std::string defaultLayerForEntityType(EntityType type) {
    switch (type) {
        case EntityType::WaterSupply:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
            return builtInLayerName(BuiltInLayerId::MiscHydraulic);
        case EntityType::Pipe:
        case EntityType::Tape:
            return builtInLayerName(BuiltInLayerId::Pipes);
        case EntityType::ControlValve:
            return builtInLayerName(BuiltInLayerId::ControlValves);
        case EntityType::Outlet:
            return builtInLayerName(BuiltInLayerId::Outlets);
        case EntityType::HydraulicJunction:
            return builtInLayerName(BuiltInLayerId::Junctions);
        case EntityType::IrrigationArea:
            return builtInLayerName(BuiltInLayerId::IrrigationAreas);
        case EntityType::Contour:
        case EntityType::SpotHeight:
            return builtInLayerName(BuiltInLayerId::Elevations);
        case EntityType::Wire:
        case EntityType::Controller:
        case EntityType::Light:
        case EntityType::MiscElectrical:
        case EntityType::ElectricalJunction:
            return builtInLayerName(BuiltInLayerId::Electrical);
        case EntityType::GeometricPrimitive:
        case EntityType::RasterImage:
            return builtInLayerName(BuiltInLayerId::Drawing);
    }
    return builtInLayerName(BuiltInLayerId::Drawing);
}

void setUserJunctionElevation(HydraulicJunctionEntity& junction, double elevationM) {
    junction.elevationM = elevationM;
    junction.elevationUserSet = true;
}

void clearUserJunctionElevation(HydraulicJunctionEntity& junction) {
    junction.elevationUserSet = false;
    junction.elevationM.reset();
}

bool hasUserJunctionElevation(const HydraulicJunctionEntity& junction) {
    return junction.elevationUserSet && junction.elevationM.has_value();
}

}  // namespace irrigation::core
