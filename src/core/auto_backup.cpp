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

#include "utf8_text.hpp"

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
    const std::string s = utf8::pathToUtf8(comp);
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

// `projectStem` empty: any well-formed `<name>.backup.<timestamp><ext>` file.
// Otherwise the name must be exactly `<projectStem>.backup.<timestamp><ext>`.
bool isStrictBackupFilename(std::string_view filename, std::string_view projectStem = {}) {
    std::size_t markerPos = filename.find(kBackupMarker);
    if (!projectStem.empty()) {
        // Windows and macOS file systems are case-insensitive by default: "Plan.irr" and
        // "plan.irr" are the same project, so its backups match whatever case was used.
#if defined(_WIN32) || defined(__APPLE__)
        const bool stemMatches =
            filename.size() >= projectStem.size() &&
            toLowerAscii(filename.substr(0, projectStem.size())) == toLowerAscii(projectStem);
#else
        const bool stemMatches = filename.substr(0, projectStem.size()) == projectStem;
#endif
        if (filename.size() <= projectStem.size() + std::string_view(kBackupMarker).size() ||
            !stemMatches ||
            filename.substr(projectStem.size(), std::string_view(kBackupMarker).size()) !=
                std::string_view(kBackupMarker)) {
            return false;
        }
        markerPos = projectStem.size();
    }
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

    const std::filesystem::path rawDir = utf8::pathFromUtf8(rawDirStr);
    const std::filesystem::path combined =
        rawDir.is_absolute() ? rawDir : (primaryParent / rawDir);
    const std::filesystem::path candidate =
        std::filesystem::weakly_canonical(combined, ec);
    if (ec) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Failed to resolve backup directory '" + rawDirStr + "': " + ec.message());
    }

    // The project folder itself is not a valid backup folder: purge would then run among
    // the user's project files. Require a proper sub-directory.
    if (isPathWithinDirectory(primaryParent, candidate) &&
        isPathWithinDirectory(candidate, primaryParent)) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Backup directory '" + rawDirStr +
                "' must be a sub-directory of the project directory, not the project directory itself.");
    }

    if (!isPathWithinDirectory(candidate, primaryParent)) {
        return Result<std::filesystem::path>::failure(
            ErrorCode::InvalidArgument,
            "Backup directory '" + rawDirStr +
                "' must reside within the project directory '" +
                utf8::pathToUtf8(primaryParent) + "'.");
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
                    "Failed to create backup directory '" + utf8::pathToUtf8(backupDir) +
                        "': " + ec.message());
            }
        }

        const std::string stem = utf8::pathToUtf8(primaryFilePath.stem());
        std::string ext = utf8::pathToUtf8(primaryFilePath.extension());
        if (ext.empty()) {
            ext = kProjectFileExtension;
        }
        const std::string ts = makeTimestampString();

        std::filesystem::path backupPath =
            backupDir / utf8::pathFromUtf8(stem + kBackupMarker + ts + ext);
        int suffix = 1;
        while (std::filesystem::exists(backupPath, ec)) {
            backupPath = backupDir / utf8::pathFromUtf8(stem + kBackupMarker + ts + "_" +
                                                        std::to_string(suffix++) + ext);
        }

        auto repo = createProjectRepository();
        // A non-finite value in the live project must not make every backup fail: write a
        // sanitized copy and surface the replaced fields as a warning diagnostic.
        const SaveOptions saveOpts{/*validateBeforeSave=*/false, /*prettyPrint=*/true,
                                   /*sanitizeNonFinite=*/true};
        const Status saveStatus = repo->saveToFile(project, backupPath, saveOpts);
        if (!saveStatus.ok()) {
            return Result<BackupResult>::failure(
                saveStatus.error, saveStatus.message, saveStatus.diagnostics);
        }

        int purged = 0;
        const auto purgeRes =
            purgeExpiredBackups(backupDir, project.autoBackup.retentionDays, primaryFilePath);
        if (purgeRes.ok()) {
            purged = *purgeRes.value;
        }

        return Result<BackupResult>::success(BackupResult{backupPath, purged},
                                             saveStatus.diagnostics);
    }

    Result<int> purgeExpiredBackups(const std::filesystem::path& backupDir,
                                    int retentionDays,
                                    const std::filesystem::path& primaryFilePath) const override {
        // Only this project's backups are ever deleted; the backup folder may also hold
        // other projects' backups (or, via a custom setting, other files).
        const std::string ownStem = primaryFilePath.empty()
                                        ? std::string()
                                        : utf8::pathToUtf8(primaryFilePath.stem());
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
                    "Failed iterating backup directory '" + utf8::pathToUtf8(backupDir) +
                        "': " + ec.message());
            }
            std::error_code entryEc;
            const auto symStatus = std::filesystem::symlink_status(entry.path(), entryEc);
            if (entryEc || symStatus.type() != std::filesystem::file_type::regular) {
                continue;
            }
            if (!isStrictBackupFilename(utf8::pathToUtf8(entry.path().filename()), ownStem)) {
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
        const std::string filename = utf8::pathToUtf8(filePath.filename());
        return filename.find(kBackupMarker) != std::string::npos;
    }
};

}  // namespace

std::unique_ptr<IAutoBackupService> createAutoBackupService() {
    return std::make_unique<AutoBackupService>();
}

}  // namespace irrigation::core
