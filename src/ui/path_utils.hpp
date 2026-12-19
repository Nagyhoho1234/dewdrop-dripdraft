// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>

namespace irrigation::ui {

inline std::filesystem::path toFileSystemPath(const QString& path) {
#if defined(_WIN32)
    return std::filesystem::path(path.toStdWString());
#else
    const QByteArray encoded = QFile::encodeName(path);
    return std::filesystem::path(encoded.constData());
#endif
}

inline QString fromFileSystemPath(const std::filesystem::path& path) {
#if defined(_WIN32)
    return QString::fromStdWString(path.wstring());
#else
    const std::string native = path.string();
    return QFile::decodeName(native.c_str());
#endif
}

// True for UNC shares (\\server\share, //server/share) and Win32 device or
// long-path prefixes (\\?\..., \\.\...). Merely probing such a path (exists(),
// open()) makes Windows authenticate to the remote host with the user's NTLM
// credentials, so callers must not touch the file system for these paths
// unless the user explicitly agreed.
inline bool isUncOrDevicePath(const QString& path) {
    const QString p = path.trimmed();
    if (p.size() < 2) {
        return false;
    }
    const auto isSep = [](QChar c) { return c == QLatin1Char('\\') || c == QLatin1Char('/'); };
    return isSep(p.at(0)) && isSep(p.at(1));
}

// Normalised absolute form used for path containment checks (no file-system
// access: QDir::cleanPath only rewrites the string).
inline QString normalizedAbsolutePath(const QString& path) {
    if (path.trimmed().isEmpty()) {
        return {};
    }
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

// True if `filePath` lies inside `directory` (or is the directory itself),
// comparing normalised strings only - never touches the file system.
// Comparison is case-insensitive on Windows.
inline bool isPathInsideDirectory(const QString& filePath, const QString& directory) {
    const QString file = normalizedAbsolutePath(filePath);
    QString dir = normalizedAbsolutePath(directory);
    if (file.isEmpty() || dir.isEmpty() || QDir::isRelativePath(file) ||
        QDir::isRelativePath(dir)) {
        return false;
    }
#if defined(_WIN32)
    constexpr Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    if (file.compare(dir, cs) == 0) {
        return true;
    }
    if (!dir.endsWith(QLatin1Char('/'))) {
        dir += QLatin1Char('/');
    }
    return file.startsWith(dir, cs);
}

}  // namespace irrigation::ui
