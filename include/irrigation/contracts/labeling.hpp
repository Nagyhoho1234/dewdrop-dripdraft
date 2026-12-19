// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

struct LabelRule {
    EntityType targetType = EntityType::Pipe;
    bool enabled = true;
    std::string templateText;
    std::string layer;
    double textHeightM = 0.25;
    ColorRgba color{0, 0, 0, 255};
    bool backgroundFill = false;
    bool border = false;

    bool operator==(const LabelRule& other) const = default;
};

struct LabelSettings {
    std::vector<LabelRule> rules;
    bool combinePipeLabels = true;
    double combineAngleToleranceDeg = 5.0;
    bool checkLabelLength = true;
    double lengthAllowance = 0.9;
    double moveToleranceM = 0.5;

    static LabelSettings createDefaults();

    bool operator==(const LabelSettings& other) const = default;
};

struct LabelGenerationResult {
    int labelsCreated = 0;
    int labelsUpdated = 0;
    int labelsPreservedByMoveTolerance = 0;
    int combinedPipeGroups = 0;
    std::vector<EntityId> labelEntityIds;

    bool operator==(const LabelGenerationResult& other) const = default;
};

struct PipeReductionResult {
    int reductionsCreated = 0;
    std::vector<EntityId> createdEntityIds;

    bool operator==(const PipeReductionResult& other) const = default;
};

// Rounds value to the nearest multiple of step (> 0). Returns value unchanged if step <= 0.
[[nodiscard]] double roundToStep(double value, double step);

// Evaluates plan label #KEYWORD# and #KEYWORD;step# tokens for a given entity
// per SPEC.md Section 6.3 and METHODS_AND_ALGORITHMS.md Section 11, including
// the 7-operator arithmetic grammar (+, -, *, /, ^, |, %) and bracketed RHS.
[[nodiscard]] std::string evaluateEntityLabelTemplate(
    const std::string& templateText,
    const Project& project,
    EntityId entityId,
    const HydraulicDesignReport* designReport = nullptr);

// Pure Qt-independent automatic labeling & pipe-reduction engine
// (REQ-PERS-007, DEC-13).
class ILabelingEngine {
public:
    virtual ~ILabelingEngine() = default;

    [[nodiscard]] virtual Result<LabelGenerationResult> createLabels(
        Project& project,
        const LabelSettings& settings,
        const HydraulicDesignReport* designReport = nullptr) const = 0;

    [[nodiscard]] virtual Result<LabelGenerationResult> updateLabels(
        Project& project,
        const LabelSettings& settings,
        const HydraulicDesignReport* designReport = nullptr) const = 0;

    [[nodiscard]] virtual Result<PipeReductionResult> createPipeReductions(
        Project& project,
        const std::string& targetLayer = "HYDRAULIC_LABELS") const = 0;
};

[[nodiscard]] std::unique_ptr<ILabelingEngine> createLabelingEngine();

}  // namespace irrigation::core
