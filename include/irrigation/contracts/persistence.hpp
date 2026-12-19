// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/types.hpp"

namespace irrigation::core {

inline constexpr const char* kProjectFileExtension = ".irrproj";

struct LoadOptions {
    bool allowReadOnlyOpen = false;
    bool validateOnLoad = true;
};

struct SaveOptions {
    bool validateBeforeSave = false;
    bool prettyPrint = true;
    // When true, non-finite numbers (NaN/inf) are written as 0 instead of failing the save, and
    // the returned Status carries a warning naming each replaced entity/field. Used by
    // auto-backup so one bad value cannot stop backups forever; a normal Save still refuses.
    bool sanitizeNonFinite = false;
};

class IProjectRepository {
public:
    virtual ~IProjectRepository() = default;

    [[nodiscard]] virtual Result<std::string> serializeToJson(
        const Project& project,
        bool prettyPrint = true) const = 0;

    [[nodiscard]] virtual Result<Project> deserializeFromJson(
        const std::string& jsonText,
        const LoadOptions& options = {}) const = 0;

    [[nodiscard]] virtual Status saveToFile(
        const Project& project,
        const std::filesystem::path& filePath,
        const SaveOptions& options = {}) const = 0;

    [[nodiscard]] virtual Result<Project> loadFromFile(
        const std::filesystem::path& filePath,
        const LoadOptions& options = {}) const = 0;

    [[nodiscard]] virtual bool isFileReadOnly(
        const std::filesystem::path& filePath) const = 0;
};

struct BackupResult {
    std::filesystem::path backupPath;
    int purgedCount = 0;
};

class IAutoBackupService {
public:
    virtual ~IAutoBackupService() = default;

    [[nodiscard]] virtual Result<BackupResult> writeBackup(
        const Project& project,
        const std::filesystem::path& primaryFilePath) const = 0;

    // When primaryFilePath is non-empty only backups of that project (same stem) are purged;
    // when empty every well-formed backup file in backupDir is considered (legacy behaviour).
    [[nodiscard]] virtual Result<int> purgeExpiredBackups(
        const std::filesystem::path& backupDir,
        int retentionDays,
        const std::filesystem::path& primaryFilePath = {}) const = 0;

    [[nodiscard]] virtual bool isBackupFilePath(
        const std::filesystem::path& filePath) const = 0;
};

[[nodiscard]] std::unique_ptr<IProjectRepository> createProjectRepository();
[[nodiscard]] std::unique_ptr<IAutoBackupService> createAutoBackupService();

}  // namespace irrigation::core
