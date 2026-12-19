// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "irrigation/contracts/catalog.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/contracts/validation.hpp"

namespace irrigation::core {

inline constexpr const char* kCatalogFileExtension = ".irrcat";
inline constexpr std::uint32_t kCurrentCatalogSchemaVersion = 1;

struct CatalogMergeReport {
    int itemsAdded = 0;
    int itemsSkippedDuplicate = 0;
    int matchingEntriesAdded = 0;
    int supplierEntriesAdded = 0;
    std::vector<std::string> log;
};

struct CleanFieldsReport {
    int itemsModified = 0;
    int fieldsTrimmed = 0;
};

struct OrphanNozzleReport {
    int removedCount = 0;
    std::vector<CatalogItemId> removedIds;
};

struct BulkPriceUpdateCriteria {
    std::optional<CatalogGroup> group;
    std::optional<std::string> supplierCode;
    double wholesaleMultiplier = 1.0;
    double retailMultiplier = 1.0;
};

struct CatalogSyncReport {
    bool updated = false;
    int itemsRefreshed = 0;
    int missingItems = 0;
    std::string previousTimestampIso;
    std::string newTimestampIso;
};

struct CatalogLoadOptions {
    bool allowReadOnlyOpen = false;
    bool validateOnLoad = true;
};

struct CatalogSaveOptions {
    bool validateBeforeSave = false;
};

// SQLite-backed external component catalog repository (DEC-13).
class ICatalogRepository {
public:
    virtual ~ICatalogRepository() = default;

    [[nodiscard]] virtual Status saveToFile(
        const CatalogSnapshot& catalog,
        const std::filesystem::path& filePath,
        const CatalogSaveOptions& options = {}) const = 0;

    [[nodiscard]] virtual Result<CatalogSnapshot> loadFromFile(
        const std::filesystem::path& filePath,
        const CatalogLoadOptions& options = {}) const = 0;

    [[nodiscard]] virtual Result<std::uint32_t> schemaVersionOfFile(
        const std::filesystem::path& filePath) const = 0;

    [[nodiscard]] virtual bool isFileReadOnly(
        const std::filesystem::path& filePath) const = 0;
};

// Stateless catalog manipulation & synchronization utilities.
class ICatalogManager {
public:
    virtual ~ICatalogManager() = default;

    [[nodiscard]] virtual CatalogSnapshot createReferenceTestCatalog() const = 0;

    [[nodiscard]] virtual Result<CatalogMergeReport> mergeCatalog(
        CatalogSnapshot& target,
        const CatalogSnapshot& source) const = 0;

    [[nodiscard]] virtual Result<CatalogItemId> copyPasteComponent(
        CatalogSnapshot& catalog,
        CatalogGroup group,
        const CatalogItemId& sourceId) const = 0;

    [[nodiscard]] virtual CleanFieldsReport cleanFields(
        CatalogSnapshot& catalog) const = 0;

    [[nodiscard]] virtual OrphanNozzleReport deleteOrphanNozzles(
        CatalogSnapshot& catalog) const = 0;

    [[nodiscard]] virtual Result<int> applyBulkPriceUpdate(
        CatalogSnapshot& catalog,
        const BulkPriceUpdateCriteria& criteria) const = 0;

    [[nodiscard]] virtual Status recalculateAssemblyPrices(
        CatalogSnapshot& catalog) const = 0;

    [[nodiscard]] virtual Result<CatalogSyncReport> syncEmbeddedCatalog(
        Project& project,
        const CatalogSnapshot& workingCatalog) const = 0;

    [[nodiscard]] virtual Status validatePipeTypeDeletion(
        const CatalogSnapshot& catalog,
        const std::string& pipeType) const = 0;
};

// Stateful catalog editing session with multi-step Undo/Redo (DEC-15).
class ICatalogSession {
public:
    virtual ~ICatalogSession() = default;

    virtual Status newCatalog() = 0;
    virtual Status seedReferenceCatalog() = 0;
    virtual Status openCatalog(const std::filesystem::path& filePath,
                               const CatalogLoadOptions& options = {}) = 0;
    virtual Status saveCatalog(const CatalogSaveOptions& options = {}) = 0;
    virtual Status saveCopyAs(const std::filesystem::path& filePath,
                              const CatalogSaveOptions& options = {}) = 0;
    virtual Result<CatalogMergeReport> mergeFromFile(
        const std::filesystem::path& filePath) = 0;

    // Applies an atomic mutation and pushes the prior state onto the undo stack.
    virtual Status applyMutation(
        const std::string& label,
        const std::function<Status(CatalogSnapshot&)>& mutator) = 0;

    [[nodiscard]] virtual bool canUndo() const = 0;
    [[nodiscard]] virtual bool canRedo() const = 0;
    virtual Status undo() = 0;
    virtual Status redo() = 0;

    [[nodiscard]] virtual const CatalogSnapshot& currentCatalog() const = 0;
    [[nodiscard]] virtual std::optional<std::filesystem::path> filePath() const = 0;
    [[nodiscard]] virtual bool isDirty() const = 0;
    [[nodiscard]] virtual ValidationReport validate() const = 0;
};

[[nodiscard]] std::unique_ptr<ICatalogRepository> createCatalogRepository();
[[nodiscard]] std::unique_ptr<ICatalogManager> createCatalogManager();
[[nodiscard]] std::unique_ptr<ICatalogSession> createCatalogSession();
[[nodiscard]] std::unique_ptr<ICatalogSession> createCatalogSession(
    std::unique_ptr<ICatalogRepository> repository,
    std::unique_ptr<ICatalogManager> manager,
    std::unique_ptr<IProjectValidator> validator);

}  // namespace irrigation::core
