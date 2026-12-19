// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

struct ValidationReport {
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] bool hasErrors() const noexcept {
        return std::any_of(diagnostics.begin(), diagnostics.end(),
                           [](const Diagnostic& d) {
                               return d.severity == DiagnosticSeverity::Error;
                           });
    }

    [[nodiscard]] bool hasWarnings() const noexcept {
        return std::any_of(diagnostics.begin(), diagnostics.end(),
                           [](const Diagnostic& d) {
                               return d.severity == DiagnosticSeverity::Warning;
                           });
    }

    [[nodiscard]] bool isValid() const noexcept { return !hasErrors(); }
};

class IProjectValidator {
public:
    virtual ~IProjectValidator() = default;

    [[nodiscard]] virtual ValidationReport validateProject(const Project& project) const = 0;
    [[nodiscard]] virtual ValidationReport validateCatalog(const CatalogSnapshot& catalog) const = 0;
    [[nodiscard]] virtual ValidationReport validateNetworkTopology(const Project& project) const = 0;

    [[nodiscard]] virtual Status canDeleteEntity(const Project& project, EntityId entityId) const = 0;
    [[nodiscard]] virtual Status canDeleteLayer(const Project& project, const std::string& layerName) const = 0;
    [[nodiscard]] virtual Status canAddPipe(const Project& project,
                                            EntityId startNodeId,
                                            EntityId endNodeId) const = 0;
};

[[nodiscard]] std::unique_ptr<IProjectValidator> createProjectValidator();

}  // namespace irrigation::core
