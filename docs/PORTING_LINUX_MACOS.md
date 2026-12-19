# Porting & Building IrrigationApp on Linux and macOS

Roughly 99% of `IrrigationApp` is standard cross-platform C++20 STL (`include/irrigation/contracts/`, `src/core/`) and Qt 6 Widgets/SVG/PrintSupport (`src/ui/`, `src/app/`). Windows-only APIs are isolated behind `#if defined(_WIN32)` guards (`MoveFileExW` has POSIX `rename()` fallbacks; `src/ui/path_utils.hpp` handles UTF-8 vs UTF-16 `std::filesystem::path` conversions).

> **Platform Difference — WMF / EMF:** Decoding WMF/EMF and exporting EMF in `src/ui/raster_codec.cpp` rely on Win32 GDI (`gdi32`). On Linux and macOS those branches compile cleanly as disabled; **PNG, JPG, BMP, TIFF, PCX, PDF, DXF, DWG (via LibreDWG), SHP, MIF, and CSV/XYZ** are fully cross-platform.

---

## 1. Install Dependencies

### Option A — Ubuntu / Debian (System Packages + LibreDWG via vcpkg or source)
```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-svg-dev libqt6svgwidgets6 \
  nlohmann-json3-dev libsqlite3-dev libiconv-hook-dev
```
LibreDWG (`0.13.3` or newer) can be installed via **vcpkg** (`-DVCPKG_MANIFEST_MODE=ON` using the repo's `vcpkg.json`) or built from source (`https://ftp.gnu.org/gnu/libredwg/`).

### Option B — Fedora
```bash
sudo dnf install -y \
  gcc-c++ cmake ninja-build pkgconf-pkg-config \
  qt6-qtbase-devel qt6-qtsvg-devel \
  json-devel sqlite-devel
```
Install `libredwg` via vcpkg or from GNU source tarball.

### Option C — macOS (Homebrew + vcpkg / source LibreDWG)
```bash
brew install cmake ninja pkg-config qt nlohmann-json sqlite libredwg
```
*(Or pass `-DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake -DVCPKG_MANIFEST_MODE=ON` to build all pinned C++ dependencies from `vcpkg.json`.)*

---

## 2. Configure, Build & Run All 6 Test Suites

### Linux
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

### macOS
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```
*(Pass `-DIRRIGATION_MACOS_BUNDLE=OFF` if you want a plain CLI executable instead of `IrrigationApp.app`.)*

### Using vcpkg Manifest Mode on Either OS
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_MANIFEST_MODE=ON
```

### Overriding LibreDWG Location Manually
If `unofficial-libredwg` and `pkg-config libredwg` are not available:
```bash
cmake -S . -B build -G Ninja \
  -DLIBREDWG_INCLUDE_DIR=/opt/libredwg/include \
  -DLIBREDWG_LIBRARY=/opt/libredwg/lib/libredwg.so   # or .dylib on macOS
```

---

## 3. Packaging

- **Default tarball (`TGZ`):**
  ```bash
  cpack --config build/CPackConfig.cmake -B build/packages
  cpack --config build/CPackSourceConfig.cmake -B build/packages
  ```
- **Linux AppImage / DEB:** Run `cmake --install build --prefix build/AppDir/usr` followed by `linuxdeployqt`, or pass `-G DEB` / `-G RPM` to `cpack` after adding package maintainer metadata.
- **macOS `.app` / DMG:** With `IRRIGATION_MACOS_BUNDLE=ON`, `macdeployqt` runs automatically post-build when detected on `PATH`. Wrap `IrrigationApp.app` in a `.dmg` with `hdiutil` or `create-dmg` and sign/notarize for distribution.

---

## 4. Known Non-Windows Checklist (Before Tagging a Release)
1. Compile with GCC 12+ and Apple Clang 15+ under `-Wall -Wextra -Wpedantic` (zero errors/warnings).
2. Verify all 6 CTest suites pass (`core_tests`, `acceptance_tests`, `ui_shell_tests`, `ui_interactive_tests`, `ui_catalog_tests`, `ui_new_gui_tests`).
3. Verify native desktop UI on Wayland/X11 (Linux) and Cocoa (macOS): HiDPI scaling, docking toolbars, printing (`QPrintDialog`), file dialogs, `Curve Fit` dock (`Ctrl+T`), and `User Tools` launch.
4. Keep GPL-3.0-or-later compliance (`LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, `SOURCE_DISTRIBUTION.md`, `vcpkg.json`).
