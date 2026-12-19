# License & Legal Compliance Audit (Agent E)

- **Audit Scope:** `LICENSE`, `THIRD_PARTY_NOTICES`, `resources/icons/LICENSE.md`, `testdata/dwg/README.md`, `testdata/rasters/*`, `src/ui/style/about_dialog.cpp`, `docs/ARCHITECTURE.md`, `docs/DESIGN_SYSTEM.md`, all 84 first-party `.hpp`/`.h`/`.cpp` files under `include/` and `src/`, deployed `build/src/app/Debug/` legal files, and installed vcpkg SPDX/copyright records
- **Allowed Statuses:** `PASS`, `WARN`, `FAIL`, `BLOCKED`, `NOT_RUN`, `NOT_VERIFIED`, `OUT_OF_SCOPE`

---

## 1. Executive Summary

| Check | Status | Summary |
|---|---|---|
| `LICENSE` Verbatim GNU GPL v3.0 Verification | **PASS** | Byte-for-byte identical to LibreDWG 0.13.3 `COPYING` (SHA-256 `8CEB4B9E...5B903`, 35,147 bytes) |
| Copyleft Compatibility (GPL-3.0-or-later whole-work model) | **PASS** | LibreDWG (GPL-3.0-or-later), Qt 6.8.3 (LGPL-3.0/GPL-3.0), libiconv/libcharset (LGPL-2.1+), SQLite (PD), nlohmann/json (MIT), `gdi32` (GPL-3.0 §1 System Library), SVG icons (MIT) are mutually compatible |
| **GPL-3.0 §6 Corresponding Source Distribution / Written Offer** | **FAIL** | **P1 compliance blocker (on binary distribution):** No source tarball, no `vcpkg.json` manifest pin, no written offer (§6(b)), and no hosted Corresponding Source link for the exact built `IrrigationApp`, `Qt 6.8.3`, `libiconv 1.18#3`, or patched `LibreDWG 0.13.3#1` binaries |
| **First-Party Source License Headers (`include/`, `src/`)** | **FAIL** | **P2 compliance gap:** **0 / 84** first-party `.hpp`/`.h`/`.cpp` files carry a GPL-3.0 / SPDX license or copyright header (GPL-3.0 §5(a)/howto expectation) |
| `THIRD_PARTY_NOTICES` Accuracy & Completeness | **WARN** | Lists all 8 categories accurately at high level, but omits exact versions for `libiconv` (`1.18#3`) and `sqlite3` (`3.52.0`), omits MIT license text/copyright notice verbatim for `nlohmann/json`, and slightly conflicts with `resources/icons/LICENSE.md` on icon origin wording |
| `testdata/rasters/` Provenance & License | **WARN** | No `README.md` or license/provenance notice for `sample.pcx`, `sample.tif`, `sample.wmf` (headers match repo's own encoder format, undocumented) |
| `testdata/dwg/` Provenance & Non-Bundling | **PASS** | SHA-256 matches LibreDWG 0.13.3 `test/test-data/` 3/3; README present; excluded from `build/src/app/Debug/` |
| Third-Party Source Copied Into `include/` or `src/` | **PASS** | Zero copied third-party source files detected (only `#include <sqlite3.h>`, `<nlohmann/json.hpp>`, `<libredwg/dwg.h>`) |
| Deployed Legal Files in App Bundle | **PASS** | `LICENSE`, `THIRD_PARTY_NOTICES`, and `ICONS_LICENSE.md` deployed in `build/src/app/Debug/` |
| About Dialog & Docs Alignment | **WARN** | Minor wording drift: `about_dialog.cpp:77` omits `or later` and third-party library names; `DESIGN_SYSTEM.md` §8 still lists splash version `0.1.0 — Milestone 1` |

---

## 2. Independent Verification of Primary Legal Artifacts

### 2.1 `C:\IrrigationApp\LICENSE` (GNU GPL v3.0)
- **Length:** `35,147` bytes
- **Header:** `GNU GENERAL PUBLIC LICENSE / Version 3, 29 June 2007`
- **SHA-256 (`C:\IrrigationApp\LICENSE`):** `8CEB4B9EE5ADEDDE47B31E975C1D90C73AD27B6B165A1DCD80C7C545EB65B903`
- **SHA-256 (`C:\vcpkg\buildtrees\libredwg\src\0.13.3-06ea0448c0.clean\COPYING`):** `8CEB4B9EE5ADEDDE47B31E975C1D90C73AD27B6B165A1DCD80C7C545EB65B903`
- **Result:** **PASS** (exact byte-for-byte match).

### 2.2 Installed Dependency Versions vs `THIRD_PARTY_NOTICES`

Verified directly from `C:\vcpkg\installed\x64-windows\share\*\vcpkg.spdx.json` and `copyright` files:

| Component | Actual Installed Version | License (Verified) | In `THIRD_PARTY_NOTICES`? | Version Match? | Source URL / Offer? |
|---|---|---|---|---|---|
| **GNU LibreDWG** | `libredwg:x64-windows@0.13.3#1` | GPL-3.0-or-later | Yes (`THIRD_PARTY_NOTICES:12-22`) | **Yes** (`0.13.3#1`) | Upstream tarball URL listed; **no local bundle / vcpkg port patches / written offer** |
| **Qt 6** | `6.8.3` (`C:\Qt\6.8.3\msvc2022_64`) | LGPL-3.0 / GPL-3.0 | Yes (`THIRD_PARTY_NOTICES:25-32`) | **Yes** (`6.8.3`) | Homepage only (`code.qt.io`); **no exact 6.8.3 source archive URL or build config** |
| **GNU libiconv & libcharset** | `libiconv:x64-windows@1.18#3` | LGPL-2.1-or-later (per `share\libiconv\copyright`) | Yes (`THIRD_PARTY_NOTICES:35-41`) | **Missing version (`1.18#3`)** | Homepage only; **no exact 1.18 tarball URL or LGPL text** |
| **SQLite 3** | `sqlite3:x64-windows@3.52.0` | Public Domain (per `share\sqlite3\copyright`) | Yes (`THIRD_PARTY_NOTICES:44-49`) | **Missing version (`3.52.0`)** | Public domain link listed |
| **nlohmann/json** | `nlohmann-json:x64-windows@3.12.0#2` | MIT (per `share\nlohmann-json\copyright`) | Yes (`THIRD_PARTY_NOTICES:52-58`) | **Yes** (`3.12.0`) | GitHub URL listed; **full MIT permission text omitted** from `THIRD_PARTY_NOTICES` |
| **Windows `gdi32.lib`/`.dll`** | OS System Library | GPL-3.0 §1 System Library exception | Yes (`THIRD_PARTY_NOTICES:61-66`) | N/A | Not redistributed |
| **SVG Icons & Branding** | 144 icon + 3 branding = 147 SVGs | MIT (`resources/icons/LICENSE.md`) | Yes (`THIRD_PARTY_NOTICES:69-73`) | Yes (`ICONS_LICENSE.md` deployed) | First-party originals |
| **DWG Test Fixtures** | LibreDWG 0.13.3 `test/test-data/` | GPL-3.0-or-later | Yes (`THIRD_PARTY_NOTICES:76-81`) | **Yes** (3/3 SHA-256 verified) | Test-only; excluded from runtime bundle |

### 2.3 DWG Test Fixture Provenance (`testdata/dwg/`)
- `sample_2000.dwg` == vcpkg `sample_2000.dwg`: **True** (`4B8D9B1396A6D0DECAA328DFC7CF17A09F2AFA716FF8F40E9CA62AD1F1504FFA`)
- `sample_2018.dwg` == vcpkg `sample_2018.dwg`: **True** (`CBBAC87415E5FC90AB8B0FAD2DF7CDBF6DDA55907C7BF58694A7606D008AD4EF`)
- `external_mixed_2000.dwg` == vcpkg `example_2000.dwg`: **True** (`34574244D7556D1EF7B437443D9B3D1AD8662E1C669C42D80CFF6A8A19799BE9`)
- Verified **not bundled** in `build/src/app/Debug/`.

### 2.4 Raster Test Fixtures (`testdata/rasters/`)
- `sample.pcx` (1,280 B, header `0A 05 01 08 00 00 00 00 0F 00 0F 00` — 16×16 PCX)
- `sample.tif` (1,154 B, header `49 49 2A 00 08 00 00 00 09 00` — 16×16 uncompressed TIFF, 9 IFD entries)
- `sample.wmf` (902 B, header `D7 CD C6 9A ... 10 00 10 00` — 16×16 Aldus Placeable WMF)
- **Gap:** Zero `README.md` or license/provenance notice in `testdata/rasters/`.

### 2.5 First-Party Source Headers & Copied Code Check
- Scanned all `.hpp`, `.h`, `.cpp` files under `C:\IrrigationApp\include` and `C:\IrrigationApp\src`:
  - **Total files:** `84`
  - **Files with GPL/SPDX license header in first 20 lines:** **`0`**
  - **Files with `Copyright` notice in first 20 lines:** **`0`**
  - **Third-party source copied into `include/` or `src/`:** None found (the single regex hit in `src/core/catalog_sqlite.cpp` is `#include <sqlite3.h>`).

---

## 3. Compliance Findings Table

| ID | Severity | Status | Owning Module | Evidence | Details & Remediation |
|---|---|---|---|---|---|
| **LIC-01** | **P1** | **FAIL** | Release / Legal | No source archive, `COPYING*`, `*OFFER*`, or `vcpkg.json` anywhere in `C:\IrrigationApp` | **GPL-3.0 §6 obligation:** Distributing binaries requires accompanying Corresponding Source (§6(a)), a valid 3-year written offer (§6(b)), or accessible network source hosting (§6(d)) covering `IrrigationApp` source, `libredwg` `0.13.3#1` (incl. vcpkg patches/portfile), `libiconv` `1.18#3` (LGPL-2.1), and `Qt 6.8.3`. Add a release source bundle / offer text and `vcpkg.json` manifest before any external binary distribution. |
| **LIC-02** | **P2** | **FAIL** | All first-party code (`include/`, `src/`) | 0 / 84 `.hpp`/`.h`/`.cpp` files contain `SPDX-License-Identifier`, `GPL`, or `Copyright` headers | Add standard copyright + `SPDX-License-Identifier: GPL-3.0-or-later` (and GPL-3.0 notice) to first-party source files before public source/binary release. |
| **LIC-03** | **P2** | **WARN** | `THIRD_PARTY_NOTICES` | `THIRD_PARTY_NOTICES:35-58, 69-73` | Record exact versions `libiconv 1.18#3` and `sqlite3 3.52.0`; add exact archive URLs for `libiconv 1.18` and `Qt 6.8.3`; include the verbatim MIT copyright/permission text for `nlohmann/json` (required by MIT license terms when distributing); clarify item 7 wording (`resources/icons/LICENSE.md` states all 147 SVGs are original MIT assets, not mixed third-party icons). |
| **LIC-04** | **P3** | **WARN** | `testdata/rasters/` | Missing `testdata/rasters/README.md` | Add a short provenance README confirming these 3 small fixtures are original synthetic test images (and noting they are test-only, not bundled in runtime). |
| **LIC-05** | **P3** | **WARN** | `src/ui/style/about_dialog.cpp` & `docs/DESIGN_SYSTEM.md` | `src/ui/style/about_dialog.cpp:77` (`GPL-3.0`); `docs/DESIGN_SYSTEM.md` §8 (`0.1.0 — Milestone 1`) | Clarify `GPL-3.0-or-later` and mention key linked libraries (`LibreDWG`, `Qt 6.8.3`, `libiconv`, `SQLite`, `nlohmann/json`) in About dialog (alongside existing `LICENSE` and `THIRD_PARTY_NOTICES` references); update `DESIGN_SYSTEM.md` §8 version line when splash screen is updated. |
| **LIC-06** | **P3** | **WARN** | `THIRD_PARTY_NOTICES` / LGPL-2.1 | `C:\vcpkg\installed\x64-windows\share\libiconv\copyright` (62,960 B, contains LGPL-2.1 + GPL text) | Include `COPYING.LIB` / LGPL-2.1 text alongside `THIRD_PARTY_NOTICES` (or in a `licenses/` subfolder) for full compliance with `libiconv` / `libcharset` and Qt LGPL-3.0 notice requirements. |
