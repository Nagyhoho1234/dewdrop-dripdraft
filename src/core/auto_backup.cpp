// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/contracts/persistence.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace irrigation::core {

namespace {

constexpr const char* kBackupMarker = ".backup.";

std::string toLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

bool isUncPrefix(std::string_view s) noexcept {
    return s.size() >= 2 &&
           ((s[0] == '\\' && s[1] == '\\') || (s[0] == '/' && s[1] == '/'));
}

std::string normalizeComponent(const std::filesystem::path& comp) {
    const std::string s = comp.string();
#if defined(_WIN32)
    return toLowerAscii(s);
#else
    return s;
#endif
}

bool isPathWithinDirectory(const std::filesystem::path& candidate,
                           const std::filesystem::path& baseDir) {
    auto bIt = baseDir.begin();
    const auto bEnd = baseDir.end();
    auto cIt = candidate.begin();
    const auto cEnd = candidate.end();

    for (; bIt != bEnd; ++bIt) {
        const std::string bComp = normalizeComponent(*bIt);
        if (bComp.empty() || bComp == ".") {
            continue;
        }
        while (cIt != cEnd) {
            const std::string cComp = normalizeComponent(*cIt);
            if (!cComp.empty() && cComp != ".") {
                break;
            }
            ++cIt;
        }
        if (cIt == cEnd) {
            return false;
        }
        if (normalizeComponent(*cIt) != bComp) {
            return false;
        }
        ++cIt;
    }
    return true;
}

bool isStrictBackupFilename(std::string_view filename) {
    const std::size_t markerPos = filename.find(kBackupMarker);
    if (markerPos == std::string_view::npos || markerPos == 0) {
        return false;
    }
    const std::string_view rest =
        filename.substr(markerPos + std::string_view(kBackupMarker).size());
    const std::size_t dotPos = rest.rfind('.');
    if (dotPos == std::string_view::npos || dotPos == 0 || dotPos + 1 >= rest.size()) {
        return false;
    }
    const std::string_view tsPart = rest.substr(0, dotPos);
    const std::string_view extPart = rest.substr(dotPos);

    if (toLowerAscii(extPart) != toLowerAscii(kProjectFileExtension)) {
        return false;
    }
    if (!std::isdigit(static_cast<unsigned char>(tsPart.front()))) {
        return false;
    }
    for (unsigned char ch : tsPart) {
        if (!std::isdigit(ch) && ch != '_') {
            return false;
        }
    }
    return true;
}

std::string makeTimestampString() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t tt = system_clock::to_time_t(now);
    std::tm tmBuf{};
#if defined(_WIN32)
    gmtime_s(&tmBuf, &tt);
#else
    gmtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y%m%d_%H%M%S")
        << "_" << std::setw(3) << std::setfill('0') << ms.count();
    return oss.str();
}

Result<std::filesystem::path> resolveBackupDirectory(
    const Project& project,
    const std::filesystem::path& primaryFilePath) {
    std::error_code ec;
    const std::filesystem::path rawParent = primaryFilePath.parent_path().empty()
                                                ? std::filesystem::current_path(ec)
                                                : primaryFilePath.parent_path();
    if (ec) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Failed to resolve primary project directory: " + ec.message());
    }

    const std::filesystem::path primaryParent =
        std::filesystem::weakly_canonical(rawParent, ec);
    if (ec) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Failed to canonicalize primary project directory: " + ec.message());
    }

    if (project.autoBackup.backupDirectory.empty()) {
        return Result<std::filesystem::path>::success(primaryParent / ".backups");
    }

    const std::string& rawDirStr = project.autoBackup.backupDirectory;
    if (isUncPrefix(rawDirStr)) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Backup directory must not be a UNC path: '" + rawDirStr + "'.");
    }

    const std::filesystem::path rawDir(rawDirStr);
    const std::filesystem::path combined =
        rawDir.is_absolute() ? rawDir : (primaryParent / rawDir);
    const std::filesystem::path candidate =
        std::filesystem::weakly_canonical(combined, ec);
    if (ec) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Failed to resolve backup directory '" + rawDirStr + "': " + ec.message());
    }

    if (!isPathWithinDirectory(candidate, primaryParent)) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Backup directory '" + rawDirStr +
                "' must reside within the project directory '" +
                primaryParent.string() + "'.");
    }

    return Result<std::filesystem::path>::success(candidate);
}

class AutoBackupService final : public IAutoBackupService {
public:
    Result<BackupResult> writeBackup(
        const Project& project,
        const std::filesystem::path& primaryFilePath) const override {
        if (primaryFilePath.empty()) {
            return Result<BackupResult>::failure(
                ErrorCode::InvalidArgument,
                "Primary file path is empty; cannot create backup.");
        }

        const auto backupDirRes = resolveBackupDirectory(project, primaryFilePath);
        if (!backupDirRes.ok()) {
            return Result<BackupResult>::failure(
                backupDirRes.error, backupDirRes.message, backupDirRes.diagnostics);
        }
        const std::filesystem::path& backupDir = *backupDirRes.value;

        std::error_code ec;
        if (!std::filesystem::exists(backupDir, ec)) {
            std::filesystem::create_directories(backupDir, ec);
            if (ec) {
                return Result<BackupResult>::failure(
                    ErrorCode::IoError,
                    "Failed to create backup directory '" + backupDir.string() +
                        "': " + ec.message());
            }
        }

        const std::string stem = primaryFilePath.stem().string();
        std::string ext = primaryFilePath.extension().string();
        if (ext.empty()) {
            ext = kProjectFileExtension;
        }
        const std::string ts = makeTimestampString();

        std::filesystem::path backupPath =
            backupDir / (stem + kBackupMarker + ts + ext);
        int suffix = 1;
        while (std::filesystem::exists(backupPath, ec)) {
            backupPath = backupDir /
                         (stem + kBackupMarker + ts + "_" + std::to_string(suffix++) + ext);
        }

        auto repo = createProjectRepository();
        const SaveOptions saveOpts{/*validateBeforeSave=*/false, /*prettyPrint=*/true};
        const Status saveStatus = repo->saveToFile(project, backupPath, saveOpts);
        if (!saveStatus.ok()) {
            return Result<BackupResult>::failure(
                saveStatus.error, saveStatus.message, saveStatus.diagnostics);
        }

        int purged = 0;
        const auto purgeRes =
            purgeExpiredBackups(backupDir, project.autoBackup.retentionDays);
        if (purgeRes.ok()) {
            purged = *purgeRes.value;
        }

        return Result<BackupResult>::success(BackupResult{backupPath, purged});
    }

    Result<int> purgeExpiredBackups(const std::filesystem::path& backupDir,
                                    int retentionDays) const override {
        std::error_code ec;
        if (backupDir.empty() || !std::filesystem::exists(backupDir, ec) ||
            !std::filesystem::is_directory(backupDir, ec)) {
            return Result<int>::success(0);
        }

        const int clampedDays = std::clamp(retentionDays, 1, 365);
        const auto now = std::filesystem::file_time_type::clock::now();
        const auto maxAge = std::chrono::hours(24 * clampedDays);

        int purgedCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(backupDir, ec)) {
            if (ec) {
                return Result<int>::failure(
                    ErrorCode::IoError,
                    "Failed iterating backup directory '" + backupDir.string() +
                        "': " + ec.message());
            }
            std::error_code entryEc;
            const auto symStatus = std::filesystem::symlink_status(entry.path(), entryEc);
            if (entryEc || symStatus.type() != std::filesystem::file_type::regular) {
                continue;
            }
            if (!isStrictBackupFilename(entry.path().filename().string())) {
                continue;
            }
            const auto mtime = std::filesystem::last_write_time(entry.path(), entryEc);
            if (entryEc) {
                continue;
            }
            if (now > mtime && (now - mtime) > maxAge) {
                std::filesystem::remove(entry.path(), entryEc);
                if (!entryEc) {
                    ++purgedCount;
                }
            }
        }

        return Result<int>::success(purgedCount);
    }

    bool isBackupFilePath(const std::filesystem::path& filePath) const override {
        const std::string filename = filePath.filename().string();
        return filename.find(kBackupMarker) != std::string::npos;
    }
};

}  // namespace

std::unique_ptr<IAutoBackupService> createAutoBackupService() {
    return std::make_unique<AutoBackupService>();
}

}  // namespace irrigation::core
