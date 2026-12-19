// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "irrigation/contracts/persistence.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/units.hpp"
#include "irrigation/contracts/validation.hpp"

namespace irrigation::core {

struct ProjectSessionState {
    std::string displayName = "Untitled";
    std::optional<std::filesystem::path> filePath;
    bool dirty = false;
    bool isBackupSession = false;
    UnitPreset unitPreset = UnitPreset::Metric;
    DesignSize designSize = DesignSize::Medium;
    std::size_t entityCount = 0;
};

class IProjectService {
public:
    virtual ~IProjectService() = default;

    virtual Status newProject(UnitPreset preset = UnitPreset::Metric,
                              DesignSize size = DesignSize::Medium) = 0;
    virtual Status openProject(const std::filesystem::path& filePath,
                               const LoadOptions& options = {}) = 0;
    virtual Status saveProject(const SaveOptions& options = {}) = 0;
    virtual Status saveProjectAs(const std::filesystem::path& filePath,
                                 const SaveOptions& options = {}) = 0;
    virtual Status setUnitPreset(UnitPreset preset) = 0;

    [[nodiscard]] virtual ValidationReport validateCurrentProject() const = 0;
    virtual Result<BackupResult> triggerAutoBackup() const = 0;

    [[nodiscard]] virtual const Project& currentProject() const = 0;
    [[nodiscard]] virtual ProjectSessionState sessionState() const = 0;
    virtual void markDirty() = 0;

    // Multi-step Undo/Redo & atomic mutations (DEC-15).
    virtual Status applyMutation(
        const std::string& label,
        const std::function<Status(Project&)>& mutator) = 0;
    [[nodiscard]] virtual bool canUndo() const = 0;
    [[nodiscard]] virtual bool canRedo() const = 0;
    virtual Status undo() = 0;
    virtual Status redo() = 0;
    virtual Status undelete() = 0;
    [[nodiscard]] virtual std::string undoLabel() const = 0;
    [[nodiscard]] virtual std::string redoLabel() const = 0;
};

[[nodiscard]] std::unique_ptr<IProjectService> createProjectService();
[[nodiscard]] std::unique_ptr<IProjectService> createProjectService(
    std::unique_ptr<IProjectRepository> repository,
    std::unique_ptr<IProjectValidator> validator,
    std::unique_ptr<IAutoBackupService> autoBackup);

}  // namespace irrigation::core
