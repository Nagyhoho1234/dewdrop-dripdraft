// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <filesystem>

#include <QByteArray>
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

}  // namespace irrigation::ui
