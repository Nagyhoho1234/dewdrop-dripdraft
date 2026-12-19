// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

enum class BuiltInLayerId {
    Annotations,
    Temporary,
    Text,
    DrawingSymbols,
    Drawing,
    Elevations,
    Outlets,
    ControlValves,
    Pipes,
    Spraylines,
    Junctions,
    IrrigationAreas,
    MiscHydraulic,
    Electrical,
    OutletWettedRadii,
    PlotTemplate
};

struct Layer {
    std::string name;
    bool isBuiltIn = false;
    bool show = true;
    bool print = true;
    ColorRgba color{0, 0, 0, 255};
    int lineType = 1;
    double lineWidth = 1.0;
    UnknownData unknown;

    [[nodiscard]] bool isPrintable() const noexcept { return show && print; }
    bool operator==(const Layer& other) const = default;
};

struct LayerGroup {
    std::string name;
    std::vector<std::string> visibleLayers;
    bool isGlobalDefault = false;
    UnknownData unknown;

    bool operator==(const LayerGroup& other) const = default;
};

struct SavedView {
    std::string name;
    Point2D minCorner{0.0, 0.0};
    Point2D maxCorner{100.0, 100.0};
    std::optional<std::string> syncedLayerGroup;
    UnknownData unknown;

    bool operator==(const SavedView& other) const = default;
};

struct CurrentLayerOverrides {
    std::optional<std::string> drawing;
    std::optional<std::string> hydraulic;
    std::optional<std::string> electrical;
    std::optional<std::string> elevation;
    UnknownData unknown;

    bool operator==(const CurrentLayerOverrides& other) const = default;
};

[[nodiscard]] std::string builtInLayerName(BuiltInLayerId id);
[[nodiscard]] bool isBuiltInLayerName(const std::string& name);
[[nodiscard]] std::vector<Layer> createBuiltInLayers();

}  // namespace irrigation::core
