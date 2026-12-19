// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

struct JunctionFittingError {
    EntityId nodeId = kInvalidEntityId;
    EntityType nodeType = EntityType::HydraulicJunction;
    Point2D position;
    std::string reason;

    bool operator==(const JunctionFittingError& other) const = default;
};

struct JunctionFittingAssignment {
    EntityId nodeId = kInvalidEntityId;
    EntityType nodeType = EntityType::HydraulicJunction;
    Point2D position;
    int pipeDegree = 0;
    std::optional<double> bendAngleDeg;
    std::vector<SelectedFittingRecord> fittings;
    double totalUnitCost = 0.0;
    bool solved = true;
    std::string errorMessage;

    bool operator==(const JunctionFittingAssignment& other) const = default;
};

struct FittingSelectionReport {
    bool executed = false;
    int junctionsProcessed = 0;
    int junctionsSolved = 0;
    int junctionsUnsolved = 0;
    int collinearJunctionsStripped = 0;
    std::vector<JunctionFittingAssignment> assignments;
    std::vector<JunctionFittingError> errors;
    std::vector<Diagnostic> diagnostics;

    bool operator==(const FittingSelectionReport& other) const = default;
};

struct FittingSelectionOptions {
    bool applyResultsToProject = true;
    bool stripNonPermanentCollinearJunctions = true;
};

enum class BatchFittingFilterMode {
    AllFittings,
    ExactErrors,
    BendAngleRange
};

struct BatchFittingFilter {
    BatchFittingFilterMode mode = BatchFittingFilterMode::AllFittings;
    std::string exactErrorSubstring;
    double minBendAngleDeg = 0.0;
    double maxBendAngleDeg = 180.0;
};

// Pure Qt-independent automatic minimum-cost fitting selection engine
// (REQ-CALC-006, REQ-VAL-010, DEC-11, DEC-17).
class IFittingSelectionEngine {
public:
    virtual ~IFittingSelectionEngine() = default;

    [[nodiscard]] virtual Result<FittingSelectionReport> selectFittings(
        Project& project,
        const FittingSelectionOptions& options = {}) const = 0;

    [[nodiscard]] virtual Result<int> applyBatchFittingOverride(
        Project& project,
        const BatchFittingFilter& filter,
        const std::vector<SelectedFittingRecord>& replacementFittings,
        const FittingSelectionReport* lastReport = nullptr) const = 0;

    [[nodiscard]] virtual Status setEntityFittings(
        Project& project,
        EntityId entityId,
        const std::vector<SelectedFittingRecord>& fittings) const = 0;
};

[[nodiscard]] std::unique_ptr<IFittingSelectionEngine> createFittingSelectionEngine();

}  // namespace irrigation::core
