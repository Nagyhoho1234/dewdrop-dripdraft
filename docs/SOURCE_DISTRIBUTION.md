# Source Distribution & GPL-3.0 Section 6 Compliance

IrrigationApp is distributed as a whole under the **GNU General Public License
version 3 or later (`GPL-3.0-or-later`)**. See `LICENSE` for the full license
text and `THIRD_PARTY_NOTICES` for component-level notices and licenses.

This document accompanies both source and binary distributions to satisfy
GPL-3.0 Section 6 (Conveying Non-Source Forms), including reproducible build
instructions, exact pinned dependency versions, upstream Corresponding Source
locations, and a written-offer template.

---

## 1. Written Offer for Corresponding Source (GPL-3.0 Section 6(b))

> **Before public distribution:** Replace the bracketed placeholder fields
> below with the actual distributor name, postal/email contact, and release
> date/version.

```text
WRITTEN OFFER FOR CORRESPONDING SOURCE CODE

In accordance with Section 6(b) of the GNU General Public License, Version 3,
[DISTRIBUTOR / MAINTAINER NAME] offers to provide any third party, for a charge
no more than the reasonable cost of physically performing this conveying of
source, a complete machine-readable copy of the Corresponding Source code for
IrrigationApp [VERSION] and its GPL/LGPL-licensed third-party dependencies
(including GNU LibreDWG 0.13.3, GNU libiconv/libcharset 1.18, and Qt 6.8.3)
on a durable physical medium customarily used for software interchange, or via
electronic network transmission at no charge.

This offer is valid for at least three (3) years from [RELEASE DATE], and for
as long as [DISTRIBUTOR / MAINTAINER NAME] offers spare parts or customer
support for this product version.

To request the Corresponding Source, contact:
  Maintainer: [MAINTAINER NAME]
  Email:      [MAINTAINER EMAIL PLACEHOLDER]
  Address:    [POSTAL ADDRESS PLACEHOLDER]
  Reference:  IrrigationApp [VERSION] (vcpkg baseline 58950f88544e4637524dbd6a01d0317cf4cb77fc)
```

---

## 2. Exact Dependency Versions & Upstream Corresponding Source

All vcpkg port pins are also recorded in the repository-root `vcpkg.json`
manifest against vcpkg baseline commit
`58950f88544e4637524dbd6a01d0317cf4cb77fc`.

| Component | Exact Version / Port | License | Upstream Corresponding Source |
| :--- | :--- | :--- | :--- |
| **GNU LibreDWG** | `0.13.3` (vcpkg `libredwg[core,tools]:x64-windows@0.13.3#1`) | GPL-3.0-or-later | <https://ftp.gnu.org/gnu/libredwg/libredwg-0.13.3.tar.xz> · <https://github.com/LibreDWG/libredwg/tree/0.13.3> |
| **GNU libiconv & libcharset** | `1.18` (vcpkg `libiconv:x64-windows@1.18#3`; ships `iconv-2.dll` and `charset-1.dll`) | LGPL-2.1-or-later | <https://ftp.gnu.org/gnu/libiconv/libiconv-1.18.tar.gz> · <https://ftpmirror.gnu.org/gnu/libiconv/libiconv-1.18.tar.gz> |
| **Qt** | `6.8.3` (`Core`, `Gui`, `Widgets`, `Svg`, `SvgWidgets`, `PrintSupport`, `Test`) | LGPL-3.0 / GPL-3.0 | <https://download.qt.io/official_releases/qt/6.8/6.8.3/> · <https://code.qt.io/> |
| **SQLite** | `3.52.0` (vcpkg `sqlite3[core,json1,rtree,tool]:x64-windows@3.52.0`) | Public Domain (`blessing`) | <https://sqlite.org/2026/sqlite-autoconf-3520000.tar.gz> |
| **nlohmann/json** | `3.12.0` (vcpkg `nlohmann-json:x64-windows@3.12.0#2`) | MIT | <https://github.com/nlohmann/json/tree/v3.12.0> |

> Note: When conveying binaries, keep the exact upstream source archives (and
> any vcpkg port patches from the pinned baseline commit) archived alongside
> the release artifact so that Section 6(a)/6(b) fulfillment matches the exact
> binaries built.

---

## 3. Reproducible Build & Packaging Instructions (Windows / MSVC)

### Prerequisites

- Visual Studio 2022 (MSVC v143 toolset, x64)
- CMake 3.24 or newer
- Qt 6.8.3 (`msvc2022_64`) installed at `C:/Qt/6.8.3/msvc2022_64` (or pass `-DCMAKE_PREFIX_PATH=...`)
- vcpkg checked out at commit `58950f88544e4637524dbd6a01d0317cf4cb77fc`

### Option A — Classic vcpkg mode (default)

By default, `CMakeLists.txt` sets `VCPKG_MANIFEST_MODE=OFF` so builds reuse
pre-installed packages in `C:/vcpkg/installed/x64-windows`:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64;C:/vcpkg/installed/x64-windows"

cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

### Option B — Manifest vcpkg mode (`vcpkg.json`)

To resolve and build exact pinned dependency versions directly from
`vcpkg.json`:

```powershell
cmake -S . -B build-manifest -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="C:/vcpkg/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_MANIFEST_MODE=ON `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"

cmake --build build-manifest --config Release --parallel
ctest --test-dir build-manifest -C Release --output-on-failure
```

### Packaging Binary & Source Archives (CPack)

Generate the Release binary ZIP package (includes `irrigation_app.exe`,
config-matched Release Qt/vcpkg runtime DLLs and plugin folders, VC++ runtime
DLLs via `InstallRequiredSystemLibraries`, `LICENSE`, `THIRD_PARTY_NOTICES`,
`ICONS_LICENSE.md`, `SOURCE_DISTRIBUTION.md`, and `vcpkg.json`; excludes `.pdb`,
`.lib`, `.ilk`, `.exp`, and `.obj` files):

```powershell
cpack --config build/CPackConfig.cmake -C Release -G ZIP
```

Generate the Corresponding Source ZIP archive of IrrigationApp (excludes build
directories, `.git`, symbols, and compiled binaries):

```powershell
cpack --config build/CPackSourceConfig.cmake -G ZIP
```

Both archives should be distributed together (or alongside the written offer in
Section 1 and the pinned third-party source archives listed in Section 2).
