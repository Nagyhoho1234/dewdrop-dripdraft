// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <QImage>
#include <QString>

#include "irrigation/contracts/plotting.hpp"

namespace irrigation::ui {

// Loads raster/metafile images including PNG, BMP, JPG, GIF, ICO, SVG (via Qt)
// plus built-in decoders for baseline TIFF (uncompressed & PackBits), ZSoft PCX
// (8-bit paletted & 24-bit RGB), and Windows WMF/EMF metafiles.
[[nodiscard]] QImage loadRasterImageFile(const QString& resolvedPath);

// Saves rendered plan images for PNG, BMP, JPG (via Qt) plus built-in writers
// for uncompressed baseline TIFF, Aldus Placeable WMF, and Windows EMF.
[[nodiscard]] bool saveRasterImageFile(
    const QImage& image,
    irrigation::core::RasterImageFormat format,
    const QString& filePath,
    QString* errorMessage = nullptr);

}  // namespace irrigation::ui
