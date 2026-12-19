// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "raster_codec.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <atomic>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QTemporaryFile>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace irrigation::ui {

namespace {

constexpr std::uint64_t kMaxRasterFileBytes = 64ULL * 1024ULL * 1024ULL;  // 64 MiB
constexpr std::uint32_t kMaxRasterDimension = 16384u;
constexpr std::uint64_t kMaxRasterPixels = 64'000'000ULL;                 // 64M px
constexpr std::uint64_t kMaxRasterBytes = 256ULL * 1024ULL * 1024ULL;     // 256 MiB

std::uint16_t readU16(const std::uint8_t* p, bool le) {
    if (le) {
        return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
    }
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}

std::uint32_t readU32(const std::uint8_t* p, bool le) {
    if (le) {
        return static_cast<std::uint32_t>(p[0]) |
               (static_cast<std::uint32_t>(p[1]) << 8) |
               (static_cast<std::uint32_t>(p[2]) << 16) |
               (static_cast<std::uint32_t>(p[3]) << 24);
    }
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

void appendU16LE(std::vector<std::uint8_t>& buf, std::uint16_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
    buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

void appendU32LE(std::vector<std::uint8_t>& buf, std::uint32_t v) {
    buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
    buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
}

void appendI16LE(std::vector<std::uint8_t>& buf, std::int16_t v) {
    appendU16LE(buf, static_cast<std::uint16_t>(v));
}

// ---------- Baseline TIFF Decoder (uncompressed & PackBits, 8-bit gray/RGB/RGBA) ----------

std::vector<std::uint8_t> decodePackBits(const std::uint8_t* src,
                                         std::size_t srcLen,
                                         std::size_t expectedLen) {
    if (expectedLen > kMaxRasterBytes) {
        return {};
    }
    const std::uint64_t maxExpandable =
        (static_cast<std::uint64_t>(srcLen) / 2ULL) * 128ULL +
        (static_cast<std::uint64_t>(srcLen) % 2ULL);
    if (static_cast<std::uint64_t>(expectedLen) > maxExpandable) {
        return {};
    }
    std::vector<std::uint8_t> out;
    out.reserve(expectedLen);
    std::size_t i = 0;
    while (i < srcLen && out.size() < expectedLen) {
        const auto n = static_cast<std::int8_t>(src[i++]);
        if (n >= 0) {
            const std::size_t count = static_cast<std::size_t>(n) + 1;
            for (std::size_t k = 0; k < count && i < srcLen && out.size() < expectedLen; ++k) {
                out.push_back(src[i++]);
            }
        } else if (n > -128) {
            if (i >= srcLen) {
                break;
            }
            const std::uint8_t val = src[i++];
            const std::size_t count = static_cast<std::size_t>(1 - n);
            for (std::size_t k = 0; k < count && out.size() < expectedLen; ++k) {
                out.push_back(val);
            }
        }
    }
    return out;
}

std::vector<std::uint32_t> readTiffValues(const std::uint8_t* data,
                                          std::size_t size,
                                          bool le,
                                          std::uint16_t type,
                                          std::uint32_t count,
                                          const std::uint8_t* valueField) {
    std::vector<std::uint32_t> vals;
    const std::size_t elemSize = (type == 3) ? 2 : (type == 4 ? 4 : 1);
    if (count > size || static_cast<std::uint64_t>(count) > static_cast<std::uint64_t>(size) / elemSize) {
        return vals;
    }
    const std::size_t totalBytes = static_cast<std::size_t>(count) * elemSize;
    const std::uint8_t* ptr = valueField;
    if (totalBytes > 4) {
        const std::uint32_t off = readU32(valueField, le);
        if (static_cast<std::size_t>(off) > size || totalBytes > size - static_cast<std::size_t>(off)) {
            return vals;
        }
        ptr = data + off;
    }
    vals.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (type == 3) {
            vals.push_back(readU16(ptr + i * 2, le));
        } else if (type == 4) {
            vals.push_back(readU32(ptr + i * 4, le));
        } else {
            vals.push_back(ptr[i]);
        }
    }
    return vals;
}

QImage decodeTiffBytes(const std::uint8_t* data, std::size_t size) {
    if (size < 8) {
        return {};
    }
    bool le = false;
    if (data[0] == 'I' && data[1] == 'I') {
        le = true;
    } else if (data[0] == 'M' && data[1] == 'M') {
        le = false;
    } else {
        return {};
    }
    if (readU16(data + 2, le) != 42) {
        return {};
    }
    const std::uint32_t ifdOffset = readU32(data + 4, le);
    if (static_cast<std::size_t>(ifdOffset) > size || size - static_cast<std::size_t>(ifdOffset) < 2) {
        return {};
    }
    const std::uint16_t entryCount = readU16(data + ifdOffset, le);
    const std::uint64_t ifdTableBytes = 2ULL + static_cast<std::uint64_t>(entryCount) * 12ULL;
    if (ifdTableBytes > static_cast<std::uint64_t>(size - static_cast<std::size_t>(ifdOffset))) {
        return {};
    }

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t compression = 1;
    std::uint32_t photometric = 2;
    std::uint32_t samplesPerPixel = 1;
    std::uint32_t rowsPerStrip = 0;
    std::vector<std::uint32_t> stripOffsets;
    std::vector<std::uint32_t> stripByteCounts;

    for (std::uint16_t i = 0; i < entryCount; ++i) {
        const std::uint8_t* e = data + ifdOffset + 2 + static_cast<std::size_t>(i) * 12;
        const std::uint16_t tag = readU16(e, le);
        const std::uint16_t type = readU16(e + 2, le);
        const std::uint32_t count = readU32(e + 4, le);
        const auto vals = readTiffValues(data, size, le, type, count, e + 8);
        if (vals.empty()) {
            continue;
        }
        switch (tag) {
            case 256: width = vals[0]; break;
            case 257: height = vals[0]; break;
            case 259: compression = vals[0]; break;
            case 262: photometric = vals[0]; break;
            case 273: stripOffsets = vals; break;
            case 277: samplesPerPixel = vals[0]; break;
            case 278: rowsPerStrip = vals[0]; break;
            case 279: stripByteCounts = vals; break;
            default: break;
        }
    }

    if (width == 0 || height == 0 || width > kMaxRasterDimension || height > kMaxRasterDimension ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > kMaxRasterPixels ||
        stripOffsets.empty() || (compression != 1 && compression != 32773) ||
        (samplesPerPixel != 1 && samplesPerPixel != 3 && samplesPerPixel != 4)) {
        return {};
    }
    if (rowsPerStrip == 0) {
        rowsPerStrip = height;
    }

    const std::uint64_t rowBytes64 =
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(samplesPerPixel);
    if (rowBytes64 == 0 || rowBytes64 > kMaxRasterBytes / static_cast<std::uint64_t>(height)) {
        return {};
    }
    const std::size_t rowBytes = static_cast<std::size_t>(rowBytes64);

    // Pre-validate strip bounds & total required bytes BEFORE allocating QImage.
    {
        std::uint64_t totalRequired = 0;
        std::uint32_t checkY = 0;
        for (std::size_t si = 0; si < stripOffsets.size() && checkY < height; ++si) {
            const std::uint32_t stripRows = std::min(rowsPerStrip, height - checkY);
            const std::size_t off = stripOffsets[si];
            const std::uint64_t expected64 = static_cast<std::uint64_t>(stripRows) * rowBytes64;
            if (off >= size) {
                return {};
            }
            const std::size_t available = (si < stripByteCounts.size())
                                              ? stripByteCounts[si]
                                              : (size - off);
            if (available > size - off) {
                return {};
            }
            if (compression == 1) {
                if (static_cast<std::uint64_t>(available) < expected64) {
                    return {};
                }
                if (expected64 > static_cast<std::uint64_t>(size) ||
                    totalRequired > static_cast<std::uint64_t>(size) - expected64) {
                    return {};
                }
                totalRequired += expected64;
            } else {
                const std::uint64_t maxExpandable =
                    (static_cast<std::uint64_t>(available) / 2ULL) * 128ULL +
                    (static_cast<std::uint64_t>(available) % 2ULL);
                if (expected64 > kMaxRasterBytes || expected64 > maxExpandable) {
                    return {};
                }
            }
            checkY += stripRows;
        }
        if (checkY < height) {
            return {};
        }
    }

    QImage img(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32);
    if (img.isNull()) {
        return {};
    }
    img.fill(Qt::transparent);

    std::uint32_t y = 0;
    for (std::size_t si = 0; si < stripOffsets.size() && y < height; ++si) {
        const std::uint32_t stripRows = std::min(rowsPerStrip, height - y);
        const std::size_t off = stripOffsets[si];
        const std::size_t expected = static_cast<std::size_t>(stripRows) * rowBytes;
        const std::size_t available = (si < stripByteCounts.size())
                                          ? stripByteCounts[si]
                                          : (off < size ? size - off : 0);
        if (off >= size || available > size - off) {
            return {};
        }

        std::vector<std::uint8_t> decoded;
        const std::uint8_t* src = data + off;
        if (compression == 32773) {
            decoded = decodePackBits(src, available, expected);
            if (decoded.size() < expected) {
                return {};
            }
            src = decoded.data();
        } else if (available < expected) {
            return {};
        }

        for (std::uint32_t r = 0; r < stripRows; ++r) {
            auto* dst = reinterpret_cast<QRgb*>(img.scanLine(static_cast<int>(y + r)));
            const std::uint8_t* row = src + static_cast<std::size_t>(r) * rowBytes;
            for (std::uint32_t x = 0; x < width; ++x) {
                const std::uint8_t* px = row + static_cast<std::size_t>(x) * samplesPerPixel;
                if (samplesPerPixel == 1) {
                    const std::uint8_t g = (photometric == 0) ? static_cast<std::uint8_t>(255 - px[0]) : px[0];
                    dst[x] = qRgba(g, g, g, 255);
                } else if (samplesPerPixel == 3) {
                    dst[x] = qRgba(px[0], px[1], px[2], 255);
                } else {
                    dst[x] = qRgba(px[0], px[1], px[2], px[3]);
                }
            }
        }
        y += stripRows;
    }
    return img;
}

bool writeTiffBytes(const QImage& source, std::vector<std::uint8_t>& out) {
    const QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull()) {
        return false;
    }
    const auto w = static_cast<std::uint32_t>(rgba.width());
    const auto h = static_cast<std::uint32_t>(rgba.height());
    const std::uint32_t pixelBytes = w * h * 4u;
    const std::uint32_t ifdOffset = 8u;
    const std::uint16_t numEntries = 9u;
    const std::uint32_t bpsOffset = ifdOffset + 2u + numEntries * 12u + 4u;
    const std::uint32_t pixelOffset = bpsOffset + 8u;

    out.clear();
    out.reserve(pixelOffset + pixelBytes);
    // Header: little-endian TIFF v42
    out.push_back('I');
    out.push_back('I');
    appendU16LE(out, 42);
    appendU32LE(out, ifdOffset);

    auto emitEntry = [&](std::uint16_t tag, std::uint16_t type, std::uint32_t count, std::uint32_t val) {
        appendU16LE(out, tag);
        appendU16LE(out, type);
        appendU32LE(out, count);
        appendU32LE(out, val);
    };

    appendU16LE(out, numEntries);
    emitEntry(256, 4, 1, w);            // ImageWidth
    emitEntry(257, 4, 1, h);            // ImageLength
    emitEntry(258, 3, 4, bpsOffset);    // BitsPerSample (8,8,8,8)
    emitEntry(259, 3, 1, 1);            // Compression = None
    emitEntry(262, 3, 1, 2);            // Photometric = RGB
    emitEntry(273, 4, 1, pixelOffset);  // StripOffsets
    emitEntry(277, 3, 1, 4);            // SamplesPerPixel = 4
    emitEntry(278, 4, 1, h);            // RowsPerStrip
    emitEntry(279, 4, 1, pixelBytes);   // StripByteCounts
    appendU32LE(out, 0);                // Next IFD = none

    // BitsPerSample array
    appendU16LE(out, 8);
    appendU16LE(out, 8);
    appendU16LE(out, 8);
    appendU16LE(out, 8);

    // Pixel data
    for (int y = 0; y < rgba.height(); ++y) {
        const std::uint8_t* line = rgba.constScanLine(y);
        out.insert(out.end(), line, line + static_cast<std::size_t>(w) * 4u);
    }
    return true;
}

// ---------- ZSoft PCX v5 Decoder (8-bit paletted & 24-bit RGB) ----------

QImage decodePcxBytes(const std::uint8_t* data, std::size_t size) {
    if (size < 128 || data[0] != 0x0A || data[2] != 1 || data[3] != 8) {
        return {};
    }
    const std::uint16_t xMin = readU16(data + 4, true);
    const std::uint16_t yMin = readU16(data + 6, true);
    const std::uint16_t xMax = readU16(data + 8, true);
    const std::uint16_t yMax = readU16(data + 10, true);
    if (xMax < xMin || yMax < yMin) {
        return {};
    }
    const std::uint32_t width = static_cast<std::uint32_t>(xMax - xMin + 1);
    const std::uint32_t height = static_cast<std::uint32_t>(yMax - yMin + 1);
    const std::uint8_t planes = data[65];
    const std::uint16_t bytesPerLine = readU16(data + 66, true);
    if (width == 0 || height == 0 || width > kMaxRasterDimension || height > kMaxRasterDimension ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > kMaxRasterPixels ||
        (planes != 1 && planes != 3) || bytesPerLine < width) {
        return {};
    }

    const std::uint64_t scanBytes64 =
        static_cast<std::uint64_t>(planes) * static_cast<std::uint64_t>(bytesPerLine);
    if (scanBytes64 == 0 || scanBytes64 > kMaxRasterBytes / static_cast<std::uint64_t>(height)) {
        return {};
    }
    const std::size_t scanBytes = static_cast<std::size_t>(scanBytes64);
    const std::size_t totalDecoded = scanBytes * static_cast<std::size_t>(height);

    const std::size_t pixelEnd = (planes == 1 && size >= 128 + 769 && data[size - 769] == 0x0C)
                                     ? size - 769
                                     : size;
    if (pixelEnd <= 128) {
        return {};
    }
    const std::uint64_t payloadBytes = static_cast<std::uint64_t>(pixelEnd - 128);
    // In ZSoft PCX RLE, each 2-byte run encodes at most 63 bytes.
    const std::uint64_t maxExpandable = (payloadBytes / 2ULL) * 63ULL + (payloadBytes % 2ULL);
    if (static_cast<std::uint64_t>(totalDecoded) > maxExpandable) {
        return {};
    }

    std::vector<std::uint8_t> decoded;
    decoded.reserve(totalDecoded);

    std::size_t pos = 128;
    while (pos < pixelEnd && decoded.size() < totalDecoded) {
        const std::uint8_t b = data[pos++];
        if ((b & 0xC0) == 0xC0) {
            const std::size_t count = b & 0x3F;
            if (pos >= pixelEnd) {
                break;
            }
            const std::uint8_t val = data[pos++];
            for (std::size_t k = 0; k < count && decoded.size() < totalDecoded; ++k) {
                decoded.push_back(val);
            }
        } else {
            decoded.push_back(b);
        }
    }
    if (decoded.size() < totalDecoded) {
        return {};
    }

    std::array<QRgb, 256> palette{};
    if (planes == 1) {
        if (size >= 128 + 769 && data[size - 769] == 0x0C) {
            const std::uint8_t* pal = data + size - 768;
            for (int i = 0; i < 256; ++i) {
                palette[static_cast<std::size_t>(i)] =
                    qRgba(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2], 255);
            }
        } else {
            for (int i = 0; i < 256; ++i) {
                palette[static_cast<std::size_t>(i)] = qRgba(i, i, i, 255);
            }
        }
    }

    QImage img(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32);
    if (img.isNull()) {
        return {};
    }
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* row = decoded.data() + static_cast<std::size_t>(y) * scanBytes;
        auto* dst = reinterpret_cast<QRgb*>(img.scanLine(static_cast<int>(y)));
        if (planes == 1) {
            for (std::uint32_t x = 0; x < width; ++x) {
                dst[x] = palette[row[x]];
            }
        } else {
            const std::uint8_t* rPlane = row;
            const std::uint8_t* gPlane = row + bytesPerLine;
            const std::uint8_t* bPlane = row + bytesPerLine * 2u;
            for (std::uint32_t x = 0; x < width; ++x) {
                dst[x] = qRgba(rPlane[x], gPlane[x], bPlane[x], 255);
            }
        }
    }
    return img;
}

// ---------- Windows WMF / EMF Decoder & Encoder ----------

bool writePlaceableWmfBytes(const QImage& source, std::vector<std::uint8_t>& out) {
    // Write a pure binary Aldus Placeable WMF wrapping META_STRETCHDIB so it
    // works identically on desktop and headless offscreen environments.
    const QImage bgr = source.convertToFormat(QImage::Format_RGB888);
    if (bgr.isNull()) {
        return false;
    }
    const auto w = static_cast<std::uint32_t>(bgr.width());
    const auto h = static_cast<std::uint32_t>(bgr.height());
    const std::uint32_t stride = (w * 3u + 3u) & ~3u;
    const std::uint32_t dibPixelsSize = stride * h;
    const std::uint32_t bmiHeaderSize = 40u;

    // Record size in 16-bit WORDs:
    //   3 (hdr) + 11 (StretchDIB params) + (bmiHeaderSize + dibPixelsSize) / 2
    const std::uint32_t stretchWords = 3u + 11u + (bmiHeaderSize + dibPixelsSize) / 2u;
    const std::uint32_t wmfHeaderWords = 9u;
    const std::uint32_t winObjWords = 5u;  // SetWindowOrg + SetWindowExt = 2 * 5
    const std::uint32_t eofWords = 3u;
    const std::uint32_t totalWords = wmfHeaderWords + winObjWords + winObjWords + stretchWords + eofWords;

    out.clear();
    out.reserve(22u + totalWords * 2u);

    // Aldus Placeable Metafile Header (22 bytes)
    appendU32LE(out, 0x9AC6CDD7u);
    appendU16LE(out, 0);  // hmf
    appendI16LE(out, 0);  // left
    appendI16LE(out, 0);  // top
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(w, 32767u)));
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(h, 32767u)));
    appendU16LE(out, 96);  // inch (twips/units per inch)
    appendU32LE(out, 0);   // reserved
    std::uint16_t checksum = 0;
    for (std::size_t i = 0; i < 20; i += 2) {
        checksum = static_cast<std::uint16_t>(checksum ^ readU16(out.data() + i, true));
    }
    appendU16LE(out, checksum);

    // Standard WMF Header (18 bytes = 9 words)
    appendU16LE(out, 1);  // FileType = MEMORYMETAFILE
    appendU16LE(out, 9);  // HeaderSize in WORDs
    appendU16LE(out, 0x0300);  // Version = 3.0
    appendU32LE(out, totalWords);
    appendU16LE(out, 0);  // NumOfObjects
    appendU32LE(out, stretchWords);
    appendU16LE(out, 0);  // NumOfMembers

    // META_SETWINDOWORG (0, 0)
    appendU32LE(out, 5);
    appendU16LE(out, 0x020B);
    appendI16LE(out, 0);
    appendI16LE(out, 0);

    // META_SETWINDOWEXT (w, h)
    appendU32LE(out, 5);
    appendU16LE(out, 0x020C);
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(h, 32767u)));
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(w, 32767u)));

    // META_STRETCHDIB (0x0F43)
    appendU32LE(out, stretchWords);
    appendU16LE(out, 0x0F43);
    appendU32LE(out, 0x00CC0020u);  // SRCCOPY
    appendU16LE(out, 0);            // DIB_RGB_COLORS
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(h, 32767u)));
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(w, 32767u)));
    appendI16LE(out, 0);  // ySrc
    appendI16LE(out, 0);  // xSrc
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(h, 32767u)));
    appendI16LE(out, static_cast<std::int16_t>(std::min<std::uint32_t>(w, 32767u)));
    appendI16LE(out, 0);  // yDest
    appendI16LE(out, 0);  // xDest

    // BITMAPINFOHEADER (40 bytes)
    appendU32LE(out, bmiHeaderSize);
    appendU32LE(out, w);
    appendU32LE(out, h);  // positive = bottom-up DIB
    appendU16LE(out, 1);  // planes
    appendU16LE(out, 24); // bitCount
    appendU32LE(out, 0);  // BI_RGB
    appendU32LE(out, dibPixelsSize);
    appendU32LE(out, 3780);
    appendU32LE(out, 3780);
    appendU32LE(out, 0);
    appendU32LE(out, 0);

    // Bottom-up 24-bit BGR pixel data
    std::vector<std::uint8_t> rowBuf(stride, 0);
    for (int y = bgr.height() - 1; y >= 0; --y) {
        const std::uint8_t* src = bgr.constScanLine(y);
        for (std::uint32_t x = 0; x < w; ++x) {
            rowBuf[x * 3u + 0u] = src[x * 3u + 2u];
            rowBuf[x * 3u + 1u] = src[x * 3u + 1u];
            rowBuf[x * 3u + 2u] = src[x * 3u + 0u];
        }
        out.insert(out.end(), rowBuf.begin(), rowBuf.end());
    }

    // META_EOF
    appendU32LE(out, 3);
    appendU16LE(out, 0x0000);
    return true;
}

#if defined(_WIN32)
QImage decodeMetafileWin32(const std::uint8_t* data, std::size_t size, bool isEmf) {
    int width = 0;
    int height = 0;
    HMETAFILE hmf = nullptr;
    HENHMETAFILE hemf = nullptr;

    if (size == 0 || size > static_cast<std::size_t>(std::numeric_limits<UINT>::max())) {
        return {};
    }

    if (isEmf) {
        hemf = SetEnhMetaFileBits(static_cast<UINT>(size), data);
        if (hemf == nullptr) {
            return {};
        }
        ENHMETAHEADER hdr{};
        if (GetEnhMetaFileHeader(hemf, sizeof(hdr), &hdr) == 0) {
            DeleteEnhMetaFile(hemf);
            return {};
        }
        const std::int64_t rawW = static_cast<std::int64_t>(hdr.rclBounds.right) -
                                  static_cast<std::int64_t>(hdr.rclBounds.left) + 1;
        const std::int64_t rawH = static_cast<std::int64_t>(hdr.rclBounds.bottom) -
                                  static_cast<std::int64_t>(hdr.rclBounds.top) + 1;
        width = static_cast<int>(std::clamp<std::int64_t>(rawW, 1, 4096));
        height = static_cast<int>(std::clamp<std::int64_t>(rawH, 1, 4096));
    } else {
        const std::uint8_t* wmfStart = data;
        std::size_t wmfSize = size;
        if (size >= 22 && readU32(data, true) == 0x9AC6CDD7u) {
            const auto left = static_cast<std::int16_t>(readU16(data + 6, true));
            const auto top = static_cast<std::int16_t>(readU16(data + 8, true));
            const auto right = static_cast<std::int16_t>(readU16(data + 10, true));
            const auto bottom = static_cast<std::int16_t>(readU16(data + 12, true));
            width = std::max(1, std::abs(static_cast<int>(right) - static_cast<int>(left)));
            height = std::max(1, std::abs(static_cast<int>(bottom) - static_cast<int>(top)));
            wmfStart = data + 22;
            wmfSize = size - 22;
        } else {
            width = 256;
            height = 256;
        }
        hmf = SetMetaFileBitsEx(static_cast<UINT>(wmfSize), wmfStart);
        if (hmf == nullptr) {
            return {};
        }
    }

    width = std::clamp(width, 1, 4096);
    height = std::clamp(height, 1, 4096);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC memDc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (memDc == nullptr || bmp == nullptr || bits == nullptr) {
        if (bmp != nullptr) DeleteObject(bmp);
        if (memDc != nullptr) DeleteDC(memDc);
        if (hmf != nullptr) DeleteMetaFile(hmf);
        if (hemf != nullptr) DeleteEnhMetaFile(hemf);
        return {};
    }

    HGDIOBJ oldObj = SelectObject(memDc, bmp);
    RECT rc{0, 0, width, height};
    FillRect(memDc, &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

    if (isEmf) {
        PlayEnhMetaFile(memDc, hemf, &rc);
        DeleteEnhMetaFile(hemf);
    } else {
        SetMapMode(memDc, MM_ANISOTROPIC);
        SetWindowOrgEx(memDc, 0, 0, nullptr);
        SetWindowExtEx(memDc, width, height, nullptr);
        SetViewportOrgEx(memDc, 0, 0, nullptr);
        SetViewportExtEx(memDc, width, height, nullptr);
        PlayMetaFile(memDc, hmf);
        DeleteMetaFile(hmf);
    }
    GdiFlush();

    QImage img(width, height, QImage::Format_ARGB32);
    if (img.isNull()) {
        SelectObject(memDc, oldObj);
        DeleteObject(bmp);
        DeleteDC(memDc);
        return {};
    }
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* src = static_cast<const std::uint8_t*>(bits) +
                                  static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4u;
        std::memcpy(img.scanLine(y), src, static_cast<std::size_t>(width) * 4u);
    }

    SelectObject(memDc, oldObj);
    DeleteObject(bmp);
    DeleteDC(memDc);
    return img;
}

bool writeEmfFileWin32(const QImage& source, const QString& filePath) {
    const QImage rgb = source.convertToFormat(QImage::Format_RGB32);
    if (rgb.isNull()) {
        return false;
    }
    const int w = rgb.width();
    const int h = rgb.height();
    // 0.01 mm units assuming 96 DPI (~0.264583 mm/px -> 26.46 units/px)
    RECT frame{0, 0, static_cast<LONG>(w * 26.4583), static_cast<LONG>(h * 26.4583)};
    HDC refDc = CreateCompatibleDC(nullptr);
    HDC emfDc = CreateEnhMetaFileW(refDc, reinterpret_cast<LPCWSTR>(filePath.utf16()), &frame, L"IrrigationApp\0Plan\0");
    if (emfDc == nullptr) {
        if (refDc != nullptr) DeleteDC(refDc);
        return false;
    }
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    StretchDIBits(emfDc, 0, 0, w, h, 0, 0, w, h,
                  rgb.constBits(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    HENHMETAFILE hemf = CloseEnhMetaFile(emfDc);
    if (refDc != nullptr) DeleteDC(refDc);
    if (hemf == nullptr) {
        return false;
    }
    DeleteEnhMetaFile(hemf);
    return true;
}
#endif

bool writeBytesAtomically(const QString& filePath,
                          const std::vector<std::uint8_t>& bytes,
                          QString* errorMessage,
                          const QString& formatLabel) {
    static std::atomic<std::uint64_t> counter{0};
    const QFileInfo fi(filePath);
    const QString tmpl = fi.absolutePath() + QLatin1Char('/') +
                         fi.fileName() + QStringLiteral(".%1.%2.XXXXXX.tmp")
                             .arg(QCoreApplication::applicationPid())
                             .arg(++counter);

    QString tmpPath;
    bool writeOk = false;
    {
        QTemporaryFile tmp(tmpl);
        tmp.setAutoRemove(false);
        if (!tmp.open()) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to create temporary %1 file.").arg(formatLabel);
            }
            return false;
        }
        tmpPath = tmp.fileName();
        const qint64 written = tmp.write(
            reinterpret_cast<const char*>(bytes.data()),
            static_cast<qint64>(bytes.size()));
        const bool flushed = tmp.flush();
        writeOk = (written == static_cast<qint64>(bytes.size()) && flushed);
    }

    if (!writeOk) {
        QFile::remove(tmpPath);
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to write temporary %1 file.").arg(formatLabel);
        }
        return false;
    }

#if defined(_WIN32)
    if (!MoveFileExW(reinterpret_cast<LPCWSTR>(tmpPath.utf16()),
                     reinterpret_cast<LPCWSTR>(filePath.utf16()),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD winErr = GetLastError();
        QFile::remove(tmpPath);
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to replace %1 output file (Win32 error %2).")
                                .arg(formatLabel)
                                .arg(winErr);
        }
        return false;
    }
#else
    QFile::remove(filePath);
    if (!QFile::rename(tmpPath, filePath)) {
        QFile::remove(tmpPath);
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to move temporary %1 file into place.")
                                .arg(formatLabel);
        }
        return false;
    }
#endif
    return true;
}

}  // namespace

QImage loadRasterImageFile(const QString& resolvedPath) {
    QImage img(resolvedPath);
    if (!img.isNull()) {
        return img;
    }

    QFile f(resolvedPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const qint64 fileSize = f.size();
    if (fileSize <= 0 || static_cast<std::uint64_t>(fileSize) > kMaxRasterFileBytes) {
        return {};
    }
    const QByteArray bytes = f.readAll();
    if (bytes.isEmpty() || static_cast<std::uint64_t>(bytes.size()) > kMaxRasterFileBytes) {
        return {};
    }
    const auto* raw = reinterpret_cast<const std::uint8_t*>(bytes.constData());
    const auto size = static_cast<std::size_t>(bytes.size());
    const QString ext = QFileInfo(resolvedPath).suffix().toLower();

    if (ext == QStringLiteral("tif") || ext == QStringLiteral("tiff")) {
        return decodeTiffBytes(raw, size);
    }
    if (ext == QStringLiteral("pcx")) {
        return decodePcxBytes(raw, size);
    }
#if defined(_WIN32)
    if (ext == QStringLiteral("wmf")) {
        return decodeMetafileWin32(raw, size, false);
    }
    if (ext == QStringLiteral("emf")) {
        return decodeMetafileWin32(raw, size, true);
    }
#endif
    return {};
}

bool saveRasterImageFile(
    const QImage& image,
    irrigation::core::RasterImageFormat format,
    const QString& filePath,
    QString* errorMessage) {
    using irrigation::core::RasterImageFormat;
    if (image.isNull()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Cannot save null image.");
        }
        return false;
    }

    switch (format) {
        case RasterImageFormat::Png:
            return image.save(filePath, "PNG");
        case RasterImageFormat::Bmp:
            return image.save(filePath, "BMP");
        case RasterImageFormat::Jpg:
            return image.save(filePath, "JPG");
        case RasterImageFormat::Tiff: {
            std::vector<std::uint8_t> bytes;
            if (!writeTiffBytes(image, bytes)) {
                if (errorMessage != nullptr) {
                    *errorMessage = QStringLiteral("Failed to encode TIFF image.");
                }
                return false;
            }
            return writeBytesAtomically(filePath, bytes, errorMessage, QStringLiteral("TIFF"));
        }
        case RasterImageFormat::Wmf: {
            std::vector<std::uint8_t> bytes;
            if (!writePlaceableWmfBytes(image, bytes)) {
                if (errorMessage != nullptr) {
                    *errorMessage = QStringLiteral("Failed to encode WMF metafile.");
                }
                return false;
            }
            return writeBytesAtomically(filePath, bytes, errorMessage, QStringLiteral("WMF"));
        }
        case RasterImageFormat::Emf: {
#if defined(_WIN32)
            if (writeEmfFileWin32(image, filePath)) {
                return true;
            }
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to encode EMF metafile.");
            }
            return false;
#else
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("EMF export is only supported on Windows.");
            }
            return false;
#endif
        }
    }
    return false;
}

}  // namespace irrigation::ui irrigation::ui
