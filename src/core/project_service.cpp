// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/project_service.hpp"
#include "utf8_text.hpp"

#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace irrigation::core {

namespace {

constexpr std::size_t kMinUndoSteps = 5;
constexpr std::size_t kMaxUndoSteps = 200;
constexpr std::size_t kMaxUndoBudgetBytes = 256u * 1024u * 1024u;  // 256 MiB

std::size_t estimateEntitySizeBytes(const EntityVariant& ent) {
    std::size_t bytes = sizeof(EntityVariant) + 64u;
    std::visit(
        [&bytes](const auto& e) {
            using T = std::decay_t<decltype(e)>;
            bytes += e.base.layer.capacity();
            bytes += e.base.userAttributes.capacity();
            bytes += e.base.unknown.extraJson.capacity();
            if constexpr (std::is_same_v<T, PipeEntity>) {
                bytes += e.catalogPipeId.capacity();
            } else if constexpr (std::is_same_v<T, TapeEntity>) {
                bytes += e.catalogTapeId.capacity();
                bytes += e.vertices.size() * sizeof(Point2D);
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, WaterSupplyEntity>) {
                bytes += e.name.capacity() + e.symbolName.capacity();
            } else if constexpr (std::is_same_v<T, ControlValveEntity>) {
                bytes += e.zoneName.capacity() + e.catalogValveId.capacity();
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, OutletEntity>) {
                bytes += e.catalogOutletId.capacity() + e.linkedNozzleId.capacity() +
                         e.riserId.capacity();
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, PumpEntity>) {
                bytes += e.catalogPumpId.capacity();
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, MiscHydraulicEntity>) {
                bytes += e.catalogItemId.capacity();
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, HydraulicJunctionEntity>) {
                bytes += e.symbolName.capacity();
                bytes += e.selectedFittings.size() * sizeof(SelectedFittingRecord);
            } else if constexpr (std::is_same_v<T, IrrigationAreaEntity>) {
                bytes += e.name.capacity();
                bytes += e.vertices.size() * sizeof(Point2D);
            } else if constexpr (std::is_same_v<T, ContourEntity>) {
                bytes += e.vertices.size() * sizeof(Point2D);
            } else if constexpr (std::is_same_v<T, WireEntity>) {
                bytes += e.catalogWireId.capacity();
            } else if constexpr (std::is_same_v<T, ControllerEntity>) {
                bytes += e.catalogControllerId.capacity() + e.name.capacity();
            } else if constexpr (std::is_same_v<T, LightEntity>) {
                bytes += e.catalogLightId.capacity();
            } else if constexpr (std::is_same_v<T, MiscElectricalEntity>) {
                bytes += e.catalogItemId.capacity();
            } else if constexpr (std::is_same_v<T, GeometricPrimitiveEntity>) {
                bytes += e.points.size() * sizeof(Point2D);
                bytes += e.text.capacity() + e.styleName.capacity();
            } else if constexpr (std::is_same_v<T, RasterImageEntity>) {
                bytes += e.filePath.capacity();
            }
        },
        ent);
    return bytes;
}

std::size_t estimateProjectSizeBytes(const Project& p) {
    std::size_t bytes = sizeof(Project);
    bytes += p.metadata.projectName.capacity();
    bytes += p.metadata.unknown.extraJson.capacity();
    bytes += p.metadata.company.unknown.extraJson.capacity();
    bytes += p.metadata.client.unknown.extraJson.capacity();
    bytes += p.metadata.designDetails.unknown.extraJson.capacity();
    bytes += p.metadata.designDetails.notes.capacity();
    bytes += p.persistedUiSettingsJson.capacity();
    bytes += p.unknown.extraJson.capacity();
    bytes += p.layers.size() * sizeof(Layer);
    bytes += p.layerGroups.size() * sizeof(LayerGroup);
    bytes += p.savedViews.size() * sizeof(SavedView);
    bytes += p.lastDesignDiagnostics.size() * sizeof(Diagnostic);
    for (const auto& raw : p.unknownEntitiesJson) {
        bytes += sizeof(std::string) + raw.capacity();
    }
    for (const auto& [_, ent] : p.entities) {
        bytes += estimateEntitySizeBytes(ent);
    }
    bytes += (p.catalog.pipes.size() + p.catalog.tapes.size() +
              p.catalog.valves.size() + p.catalog.otherHydraulics.size() +
              p.catalog.pumps.size() + p.catalog.outlets.size() +
              p.catalog.nozzles.size() + p.catalog.outletConnectors.size() +
              p.catalog.lateralTakeOffs.size() + p.catalog.couplers.size() +
              p.catalog.elbows.size() + p.catalog.tees.size() +
              p.catalog.crosses.size() + p.catalog.wires.size() +
              p.catalog.controllers.size() + p.catalog.lights.size() +
              p.catalog.otherElectrics.size() + p.catalog.miscellaneous.size()) *
             512u;
    bytes += p.catalog.pipeFittingMatches.size() * sizeof(PipeFittingMatchEntry);
    bytes += p.catalog.supplierMultipliers.size() * sizeof(SupplierMultiplierEntry);
    return bytes;
}

struct UndoEntry {
    Project snapshot;
    std::string label;
    std::size_t estimatedBytes = 0;
};

class ProjectService final : public IProjectService {
public:
    ProjectService(std::unique_ptr<IProjectRepository> repository,
                   std::unique_ptr<IProjectValidator> validator,
                   std::unique_ptr<IAutoBackupService> autoBackup)
        : repository_(std::move(repository)),
          validator_(std::move(validator)),
          autoBackup_(std::move(autoBackup)),
          project_(Project::createNew(UnitPreset::Metric, DesignSize::Medium)),
          savedBaseline_(project_) {}

    Status newProject(UnitPreset preset, DesignSize size) override {
        project_ = Project::createNew(preset, size);
        project_.isBackupSession = false;
        filePath_.reset();
        savedBaseline_ = project_;
        dirty_ = false;
        undoStack_.clear();
        totalUndoBytes_ = 0;
        redoStack_.clear();
        lastDeleteSnapshot_.reset();
        return Status::success();
    }

    Status openProject(const std::filesystem::path& filePath,
                       const LoadOptions& options) override {
        if (!repository_) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Project repository is not configured.");
        }
        auto res = repository_->loadFromFile(filePath, options);
        if (!res.ok()) {
            return Status::failure(res.error, res.message, res.diagnostics);
        }
        project_ = std::move(*res.value);
        project_.isBackupSession =
            autoBackup_ ? autoBackup_->isBackupFilePath(filePath) : false;
        filePath_ = filePath;
        savedBaseline_ = project_;
        dirty_ = false;
        undoStack_.clear();
        totalUndoBytes_ = 0;
        redoStack_.clear();
        lastDeleteSnapshot_.reset();
        return Status::success(res.diagnostics);
    }

    Status saveProject(const SaveOptions& options) override {
        if (!filePath_.has_value()) {
            return Status::failure(ErrorCode::InvalidArgument, "No file path assigned.");
        }
        return saveProjectAs(*filePath_, options);
    }

    Status saveProjectAs(const std::filesystem::path& filePath,
                         const SaveOptions& options) override {
        if (!repository_) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "Project repository is not configured.");
        }
        auto st = repository_->saveToFile(project_, filePath, options);
        if (!st.ok()) {
            return st;
        }
        filePath_ = filePath;
        project_.isBackupSession =
            autoBackup_ ? autoBackup_->isBackupFilePath(filePath) : false;
        savedBaseline_ = project_;
        dirty_ = false;
        return st;
    }

    Status setUnitPreset(UnitPreset preset) override {
        project_.units = UnitSettings::fromPreset(preset);
        dirty_ = savedBaseline_.has_value() ? !(project_ == *savedBaseline_) : true;
        return Status::success();
    }

    ValidationReport validateCurrentProject() const override {
        if (!validator_) {
            return {};
        }
        return validator_->validateProject(project_);
    }

    Result<BackupResult> triggerAutoBackup() const override {
        if (!autoBackup_) {
            return Result<BackupResult>::failure(
                ErrorCode::InvalidArgument,
                "Auto-backup service is not configured.");
        }
        if (!project_.autoBackup.enabled) {
            return Result<BackupResult>::failure(
                ErrorCode::InvalidArgument,
                "Automatic backup is disabled for this project.");
        }
        if (!filePath_.has_value()) {
            return Result<BackupResult>::failure(
                ErrorCode::InvalidArgument,
                "Project has not been saved yet.");
        }
        if (project_.isBackupSession) {
            return Result<BackupResult>::failure(
                ErrorCode::ValidationFailed,
                "Auto-backup is suppressed while a backup file is open. Use Save As to save to a non-backup path.");
        }
        return autoBackup_->writeBackup(project_, *filePath_);
    }

    const Project& currentProject() const override { return project_; }

    ProjectSessionState sessionState() const override {
        ProjectSessionState state;
        state.displayName = filePath_.has_value() ? utf8::pathToUtf8(filePath_->filename())
                                                  : project_.metadata.projectName;
        state.filePath = filePath_;
        state.dirty = dirty_;
        state.isBackupSession = project_.isBackupSession;
        state.unitPreset = project_.units.preset;
        state.designSize = project_.metadata.designSize;
        state.entityCount = project_.entities.size();
        return state;
    }

    void markDirty() override { dirty_ = true; }

    Status applyMutation(
        const std::string& label,
        const std::function<Status(Project&)>& mutator) override {
        if (!mutator) {
            return Status::failure(ErrorCode::InvalidArgument, "Null mutator.");
        }
        Project before = project_;
        auto st = mutator(project_);
        if (!st.ok()) {
            project_ = std::move(before);
            return st;
        }

        // Preserve backup-session flag invariant if a mutator touched it accidentally.
        project_.isBackupSession = before.isBackupSession;

        bool deletedAny = false;
        for (const auto& [id, _] : before.entities) {
            if (project_.entities.find(id) == project_.entities.end()) {
                deletedAny = true;
                break;
            }
        }
        if (deletedAny) {
            lastDeleteSnapshot_ = before;
        }

        const std::size_t entryBytes = estimateProjectSizeBytes(before);
        while (!undoStack_.empty() &&
               (undoStack_.size() >= kMaxUndoSteps ||
                (undoStack_.size() >= kMinUndoSteps &&
                 totalUndoBytes_ + entryBytes > kMaxUndoBudgetBytes))) {
            totalUndoBytes_ -= undoStack_.front().estimatedBytes;
            undoStack_.erase(undoStack_.begin());
        }
        totalUndoBytes_ += entryBytes;
        undoStack_.push_back(UndoEntry{std::move(before), label, entryBytes});
        redoStack_.clear();
        updateDirtyFlag();
        return st;
    }

    bool canUndo() const override { return !undoStack_.empty(); }
    bool canRedo() const override { return !redoStack_.empty(); }

    Status undo() override {
        if (undoStack_.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to undo.");
        }
        UndoEntry entry = std::move(undoStack_.back());
        undoStack_.pop_back();
        if (totalUndoBytes_ >= entry.estimatedBytes) {
            totalUndoBytes_ -= entry.estimatedBytes;
        } else {
            totalUndoBytes_ = 0;
        }
        const std::size_t curBytes = estimateProjectSizeBytes(project_);
        redoStack_.push_back(UndoEntry{std::move(project_), entry.label, curBytes});
        project_ = std::move(entry.snapshot);
        updateDirtyFlag();
        return Status::success();
    }

    Status redo() override {
        if (redoStack_.empty()) {
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to redo.");
        }
        UndoEntry entry = std::move(redoStack_.back());
        redoStack_.pop_back();
        const std::size_t curBytes = estimateProjectSizeBytes(project_);
        totalUndoBytes_ += curBytes;
        undoStack_.push_back(UndoEntry{std::move(project_), entry.label, curBytes});
        project_ = std::move(entry.snapshot);
        updateDirtyFlag();
        return Status::success();
    }

    Status undelete() override {
        if (!lastDeleteSnapshot_.has_value()) {
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to undelete.");
        }
        Project snapshot = *lastDeleteSnapshot_;
        bool hasMissing = false;
        for (const auto& [id, _] : snapshot.entities) {
            if (project_.entities.find(id) == project_.entities.end()) {
                hasMissing = true;
                break;
            }
        }
        if (!hasMissing) {
            lastDeleteSnapshot_.reset();
            return Status::failure(ErrorCode::InvalidArgument, "Nothing to undelete.");
        }

        auto st = applyMutation("Undelete", [&snapshot](Project& p) -> Status {
            for (const auto& [id, ent] : snapshot.entities) {
                if (p.entities.find(id) == p.entities.end()) {
                    p.entities.emplace(id, ent);
                }
            }
            p.nextEntityUid = std::max(p.nextEntityUid, snapshot.nextEntityUid);
            return Status::success();
        });
        if (st.ok()) {
            lastDeleteSnapshot_.reset();
        }
        return st;
    }

    std::string undoLabel() const override {
        return undoStack_.empty() ? std::string{} : undoStack_.back().label;
    }

    std::string redoLabel() const override {
        return redoStack_.empty() ? std::string{} : redoStack_.back().label;
    }

private:
    void updateDirtyFlag() {
        dirty_ = savedBaseline_.has_value() ? !(project_ == *savedBaseline_) : true;
    }

    std::unique_ptr<IProjectRepository> repository_;
    std::unique_ptr<IProjectValidator> validator_;
    std::unique_ptr<IAutoBackupService> autoBackup_;
    Project project_;
    std::optional<Project> savedBaseline_;
    std::optional<std::filesystem::path> filePath_;
    std::vector<UndoEntry> undoStack_;
    std::size_t totalUndoBytes_ = 0;
    std::vector<UndoEntry> redoStack_;
    std::optional<Project> lastDeleteSnapshot_;
    bool dirty_ = false;
};

}  // namespace

std::unique_ptr<IProjectService> createProjectService() {
    return createProjectService(createProjectRepository(),
                                createProjectValidator(),
                                createAutoBackupService());
}

std::unique_ptr<IProjectService> createProjectService(
    std::unique_ptr<IProjectRepository> repository,
    std::unique_ptr<IProjectValidator> validator,
    std::unique_ptr<IAutoBackupService> autoBackup) {
    return std::make_unique<ProjectService>(std::move(repository),
                                            std::move(validator),
                                            std::move(autoBackup));
}

}  // namespace irrigation::core
