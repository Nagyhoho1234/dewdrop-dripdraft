// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/layers.hpp"

#include <array>

namespace irrigation::core {

namespace {
constexpr std::array<BuiltInLayerId, 16> kAllBuiltInLayers = {
    BuiltInLayerId::Annotations,
    BuiltInLayerId::Temporary,
    BuiltInLayerId::Text,
    BuiltInLayerId::DrawingSymbols,
    BuiltInLayerId::Drawing,
    BuiltInLayerId::Elevations,
    BuiltInLayerId::Outlets,
    BuiltInLayerId::ControlValves,
    BuiltInLayerId::Pipes,
    BuiltInLayerId::Spraylines,
    BuiltInLayerId::Junctions,
    BuiltInLayerId::IrrigationAreas,
    BuiltInLayerId::MiscHydraulic,
    BuiltInLayerId::Electrical,
    BuiltInLayerId::OutletWettedRadii,
    BuiltInLayerId::PlotTemplate
};
}  // namespace

std::string builtInLayerName(BuiltInLayerId id) {
    switch (id) {
        case BuiltInLayerId::Annotations: return "ANNOTATIONS";
        case BuiltInLayerId::Temporary: return "TEMPORARY";
        case BuiltInLayerId::Text: return "TEXT";
        case BuiltInLayerId::DrawingSymbols: return "DRAWING_SYMBOLS";
        case BuiltInLayerId::Drawing: return "DRAWING";
        case BuiltInLayerId::Elevations: return "ELEVATIONS";
        case BuiltInLayerId::Outlets: return "OUTLETS";
        case BuiltInLayerId::ControlValves: return "CONTROL_VALVES";
        case BuiltInLayerId::Pipes: return "PIPES";
        case BuiltInLayerId::Spraylines: return "SPRAYLINES";
        case BuiltInLayerId::Junctions: return "JUNCTIONS";
        case BuiltInLayerId::IrrigationAreas: return "IRRIGATION_AREAS";
        case BuiltInLayerId::MiscHydraulic: return "MISC_HYDRAULIC";
        case BuiltInLayerId::Electrical: return "ELECTRICAL";
        case BuiltInLayerId::OutletWettedRadii: return "OUTLET_WETTED_RADII";
        case BuiltInLayerId::PlotTemplate: return "PLOT_TEMPLATE";
    }
    return "DRAWING";
}

bool isBuiltInLayerName(const std::string& name) {
    for (BuiltInLayerId id : kAllBuiltInLayers) {
        if (builtInLayerName(id) == name) {
            return true;
        }
    }
    return false;
}

std::vector<Layer> createBuiltInLayers() {
    std::vector<Layer> layers;
    layers.reserve(kAllBuiltInLayers.size());
    for (BuiltInLayerId id : kAllBuiltInLayers) {
        Layer layer;
        layer.name = builtInLayerName(id);
        layer.isBuiltIn = true;
        layer.show = (id != BuiltInLayerId::Temporary);
        layer.print = (id != BuiltInLayerId::Temporary);
        switch (id) {
            case BuiltInLayerId::Temporary: layer.color = ColorRgba{192, 192, 192, 255}; break;
            case BuiltInLayerId::Annotations: layer.color = ColorRgba{128, 128, 128, 255}; break;
            case BuiltInLayerId::Elevations: layer.color = ColorRgba{255, 128, 0, 255}; break;
            case BuiltInLayerId::IrrigationAreas: layer.color = ColorRgba{0, 192, 192, 255}; break;
            case BuiltInLayerId::PlotTemplate: layer.color = ColorRgba{220, 40, 40, 255}; break;
            default: break;
        }
        layers.push_back(std::move(layer));
    }
    return layers;
}

}  // namespace irrigation::core
