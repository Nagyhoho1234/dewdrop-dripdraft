# License & Third-Party Dependency Audit (`LICENSE_AUDIT.md`)

- **Audit Date:** 2026-12-19
- **Final Licensing Decision:** **GNU General Public License version 3 (`GPL-3.0-or-later`)** for the complete distributed application, core, UI, and first-party code. *(Supersedes the earlier MIT-only proposal; LibreDWG remains linked directly in `irrigation_core` with no parser rewrite or helper process required.)*
- **Primary License File:** [`LICENSE`](../../LICENSE) (verbatim GNU GPL v3.0 text).
- **Notices File:** [`THIRD_PARTY_NOTICES`](../../THIRD_PARTY_NOTICES).

---

## 1. Third-Party Component Inventory

| Component | Version | License | Copyright Holder | Linkage / Execution Mode | Deployed with App? | Source-Distribution Obligation | Copyleft Effect |
|---|---|---|---|---|---|---|---|
| **GNU LibreDWG** | `0.13.3#1` | `GPL-3.0-or-later` | Free Software Foundation, Inc. | Dynamic (`libredwg.dll`, linked `PRIVATE` in `irrigation_core`) | Yes | **GPL-3.0 §6:** provide corresponding source (`https://ftp.gnu.org/gnu/libredwg/libredwg-0.13.3.tar.xz` / vcpkg port recipe) | Triggers GPL-3.0 on the combined distributed application — **accepted by final licensing decision** |
| **Qt 6** (`Core`, `Gui`, `Widgets`, `Svg`, `SvgWidgets`, `PrintSupport`, `Test`) | `6.8.3` | `LGPL-3.0` / `GPL-3.0` | The Qt Company Ltd. | Dynamic (`Qt6*.dll` + plugins incl. `qwindows[d].dll`, `qoffscreen[d].dll`) | Yes (excl. `Test`) | Provide Qt license notice + dynamic relinking / source link (`https://code.qt.io/`) | Compatible with GPL-3.0 |
| **GNU libiconv / libcharset** | vcpkg x64 | `LGPL-2.1-or-later` | Free Software Foundation, Inc. | Transitive dynamic (`iconv-2.dll`, `charset-1.dll`, loaded by `libredwg.dll`) | Yes | LGPL-2.1 §6 notice + source link (`https://www.gnu.org/software/libiconv/`) | Compatible with GPL-3.0 |
| **SQLite** | vcpkg x64 | Public Domain | N/A (dedicated to public domain) | Dynamic (`sqlite3.dll`, linked `PRIVATE` in `irrigation_core`) | Yes | None (notice retained in `THIRD_PARTY_NOTICES`) | None |
| **nlohmann/json** | `3.12.0` | `MIT` | Niels Lohmann (2013–2025) | Header-only (`PRIVATE` in `irrigation_core`) | Compiled in | Retain MIT copyright/permission notice | Compatible with GPL-3.0 |
| **Windows `gdi32`** | Windows SDK | System Library | Microsoft Corp. | Dynamic OS system library | No (OS-provided) | Exempt under GPL-3.0 §1 System Libraries | None |
| **SVG Icons** | bundled | MIT / first-party | See `resources/icons/LICENSE.md` | Compiled into Qt resource (`irrigation_design_assets`) | Yes | Retain `resources/icons/LICENSE.md` | Compatible with GPL-3.0 |
| **DWG Test Fixtures** (`testdata/dwg/`) | LibreDWG `0.13.3` | `GPL-3.0-or-later` | Free Software Foundation, Inc. | Static test data (`sample_2000.dwg`, `sample_2018.dwg`, `external_mixed_2000.dwg`) | **No** (test-only) | Included in repo; provenance in `testdata/dwg/README.md` | Compatible with GPL-3.0 |

---

## 2. Compliance Checks
1. **Primary `LICENSE`:** Verbatim GNU GPL v3.0 text placed at `C:\IrrigationApp\LICENSE` (`35,147` bytes).
2. **No Stripped Headers:** Zero third-party source files were copied into `src/` or `include/` (`0` third-party copyright headers found); LibreDWG, Qt, SQLite, and `nlohmann/json` are consumed strictly via vcpkg/Qt SDK headers and libraries.
3. **About Dialog & Documentation Alignment:** `src/ui/style/about_dialog.cpp` (`Version 1.0.0`) and `docs/DESIGN_SYSTEM.md` / `docs/ARCHITECTURE.md` consistently state **GNU General Public License v3.0 (`GPL-3.0`)** as the distributed application license while preserving MIT attribution for original SVG icon assets (`resources/icons/LICENSE.md`).
4. **Deployment & Bare-Environment Check (2026-12-19):** Verified all required legal & runtime files exist in `build\src\app\Debug\`: `LICENSE` (`35,147` B), `THIRD_PARTY_NOTICES` (`4,531` B), `ICONS_LICENSE.md` (`3,502` B), `platforms\qoffscreend.dll`, `platforms\qwindowsd.dll`, `sqlite3.dll`, `libredwg.dll`, `iconv-2.dll`, `charset-1.dll`, `Qt6Cored.dll`, `Qt6Guid.dll`, `Qt6Widgetsd.dll`. Bare-environment launch (`QT_PLUGIN_PATH` unset, Qt/vcpkg stripped from `PATH`) succeeded cleanly.
5. **Compatibility Verdict:** **COMPLIANT** under `GPL-3.0-or-later`.
