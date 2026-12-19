# Deployment, Dependency & Packaging Health Audit (Agent E)

- **Audit Scope:** `C:\IrrigationApp\build\src\app\Debug\*`, `build\tests\ui\Debug\*`, `CMakeLists.txt`, `src/app/CMakeLists.txt`, `tests/ui/CMakeLists.txt`, isolated deployment at `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_e\isolated_app\`
- **Tooling:** `dumpbin.exe` (MSVC `14.44.35207`, x64)
- **Allowed Statuses:** `PASS`, `WARN`, `FAIL`, `BLOCKED`, `NOT_RUN`, `NOT_VERIFIED`, `OUT_OF_SCOPE`

---

## 1. Executive Summary

| Check | Status | Summary |
|---|---|---|
| Isolated Debug Launch (`QT_QPA_PLATFORM=offscreen`, stripped `PATH`, no `QT_PLUGIN_PATH`) | **PASS** | App launched cleanly and stayed alive **≥ 2.5 s** (PID 44844, empty stderr with `QT_QPA_FONTDIR=C:\Windows\Fonts`) |
| Third-Party / Qt DLL Completeness (Direct `dumpbin /DEPENDENTS`) | **PASS** | All app/3P/Qt DLLs required by `irrigation_app.exe`, `libredwg.dll`, `sqlite3.dll`, `iconv-2.dll`, `charset-1.dll`, `qoffscreend.dll`, `qwindowsd.dll` are present locally |
| **Redistributable CRT / Release Build Readiness** | **FAIL** | **P0 release blocker:** Only Debug build exists (`build/src/app/Release/` missing). All binaries depend on **4 non-redistributable Debug CRT DLLs** |
| **Installer / Packaging (`CPack`, `NSIS`, `WiX`, `install()`)** | **FAIL** | **P1 release blocker:** Zero `install()` rules, zero `CPack` config, no NSIS/WiX installed |
| Deployed Legal Files in App Bundle | **PASS** | `LICENSE`, `THIRD_PARTY_NOTICES`, and `ICONS_LICENSE.md` deployed in `build/src/app/Debug/` |
| Bundle Size & Debug Artifacts | **WARN** | Isolated Debug bundle is **282.21 MB** (includes 101.9 MB `.pdb` and 70.5 MB debug `libredwg.dll` vs 16.9 MB release) |
| Offscreen Font Warning & `qt.conf` | **WARN** | No `qt.conf` or bundled fonts; offscreen launch without `QT_QPA_FONTDIR` logs `Cannot find font directory .../lib/fonts` |
| GUI Desktop (`qwindowsd.dll`) Interactive Launch on Clean Machine | **NOT_VERIFIED** | Host has VS Debug CRT in `System32` and is headless/offscreen for automated audit |
| `charset-1.dll` / Extra Qt Network/TLS Plugins | **WARN** | Deployed via post-build / `windeployqt` despite not being directly linked by `irrigation_app.exe` |

---

## 2. Dependency Audit (`dumpbin.exe /DEPENDENTS`)

All targets inspected directly from `C:\IrrigationApp\build\src\app\Debug\` and `build\tests\ui\Debug\`.

### 2.1 Binary-by-Binary Direct Dependencies

| Binary | App / 3rd-Party / Qt DLLs | Debug CRT DLLs (Non-Redistributable) | Windows OS / System32 DLLs |
|---|---|---|---|
| `irrigation_app.exe` | `sqlite3.dll`, `libredwg.dll`, `Qt6SvgWidgetsd.dll`, `Qt6Svgd.dll`, `Qt6PrintSupportd.dll`, `Qt6Widgetsd.dll`, `Qt6Guid.dll`, `Qt6Cored.dll` | `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `VCRUNTIME140_1D.dll`, `ucrtbased.dll` | `GDI32.dll`, `USER32.dll`, `KERNEL32.dll` |
| `libredwg.dll` (70.5 MB Debug / 16.9 MB Release in vcpkg) | `iconv-2.dll` | `VCRUNTIME140D.dll`, `ucrtbased.dll` | `KERNEL32.dll` |
| `sqlite3.dll` (3.6 MB Debug / 1.1 MB Release in vcpkg) | *(none)* | `VCRUNTIME140D.dll`, `ucrtbased.dll` | `KERNEL32.dll` |
| `iconv-2.dll` (1.4 MB Debug / 1.0 MB Release in vcpkg) | *(none)* | `VCRUNTIME140D.dll`, `ucrtbased.dll` | `KERNEL32.dll` |
| `charset-1.dll` (50 KB Debug / 10 KB Release in vcpkg) | *(none)* | `VCRUNTIME140D.dll`, `ucrtbased.dll` | `KERNEL32.dll` |
| `platforms\qoffscreend.dll` | `Qt6Guid.dll`, `Qt6Cored.dll` | `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `ucrtbased.dll` | `KERNEL32.dll` |
| `platforms\qwindowsd.dll` | `Qt6Guid.dll`, `Qt6Cored.dll` | `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `VCRUNTIME140_1D.dll`, `ucrtbased.dll` | `ADVAPI32.dll`, `dwmapi.dll`, `GDI32.dll`, `IMM32.dll`, `ole32.dll`, `OLEAUT32.dll`, `SETUPAPI.dll`, `SHELL32.dll`, `SHLWAPI.dll`, `USER32.dll`, `WINMM.dll`, `WTSAPI32.dll`, `COMDLG32.dll`, `d3d9.dll`, `UIAutomationCore.DLL`, `api-ms-win-shcore-scaling-l1-1-1.dll`, `api-ms-win-core-winrt-string-l1-1-0.dll`, `api-ms-win-core-winrt-l1-1-0.dll` |
| `test_ui_shell.exe` | `Qt6Testd.dll`, `sqlite3.dll`, `libredwg.dll`, `Qt6SvgWidgetsd.dll`, `Qt6Svgd.dll`, `Qt6PrintSupportd.dll`, `Qt6Widgetsd.dll`, `Qt6Guid.dll`, `Qt6Cored.dll` | `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `VCRUNTIME140_1D.dll`, `ucrtbased.dll` | `GDI32.dll`, `USER32.dll`, `KERNEL32.dll` |
| `test_ui_interactive.exe` | Same as `test_ui_shell.exe` | Same 4 Debug CRT DLLs | `GDI32.dll`, `USER32.dll`, `KERNEL32.dll` |

### 2.2 Dependency Resolution Summary (vs `isolated_app\`)
- **Local App / 3P / Qt DLLs:** `sqlite3.dll`, `libredwg.dll`, `Qt6SvgWidgetsd.dll`, `Qt6Svgd.dll`, `Qt6PrintSupportd.dll`, `Qt6Widgetsd.dll`, `Qt6Guid.dll`, `Qt6Cored.dll`, `iconv-2.dll` — **all present**.
- **Missing Third-Party / Qt DLLs:** **NONE**.
- **Debug CRT DLLs:** `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `VCRUNTIME140_1D.dll`, `ucrtbased.dll` — **local=False, sys32=True** (only present on this machine because Visual Studio 2022 is installed; **NOT legally redistributable** and **absent on end-user Windows PCs**).

---

## 3. Isolated Deployment Verification

Copied `C:\IrrigationApp\build\src\app\Debug\*` → `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_e\isolated_app\`, removed `QT_PLUGIN_PATH`, stripped `C:\Qt\6.8.3` and `C:\vcpkg\installed` from `PATH`, set `QT_QPA_PLATFORM=offscreen`:

| Run | `QT_QPA_FONTDIR` | Alive ≥ 2 s | Stderr Output | Status |
|---|---|---|---|---|
| Isolated Run 1 | `C:\Windows\Fonts` | **True** (2.5 s, PID 44844, clean kill) | *(empty)* | **PASS** |
| Isolated Run 2 | *(unset)* | **True** (2.2 s, clean kill) | `QFontDatabase: Cannot find font directory .../isolated_app/lib/fonts.` + `This plugin does not support propagateSizeHints()` | **WARN** |

### Deployed Plugins & Assets Check
- **Platforms:** `platforms\qoffscreend.dll`, `platforms\qwindowsd.dll` — sufficient for desktop and offscreen testing.
- **Image formats:** `qgifd.dll`, `qicod.dll`, `qjpegd.dll`, `qsvgd.dll` (custom TIFF/PCX/WMF/EMF codecs live in `src/ui/raster_codec.cpp`). No `qtiff` or `qwebp` plugin deployed (acceptable for current formats).
- **Styles / Icon engines:** `styles\qmodernwindowsstyled.dll`, `iconengines\qsvgicond.dll` — sufficient.
- **Unreferenced/Extra deployed items:** `Qt6Networkd.dll`, `networkinformation\qnetworklistmanagerd.dll`, `tls\qcertonlybackendd.dll`, `tls\qschannelbackendd.dll`, `generic\qtuiotouchplugind.dll`, `D3Dcompiler_47.dll`, `dxcompiler.dll`, `dxil.dll`, `charset-1.dll`, `irrigation_app.pdb` (101.9 MB).
- **Legal files deployed:** `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md` — all present.
- **Test fixtures excluded:** Verified zero `.dwg`, `.tif`, `.pcx`, `.wmf` files inside `build\src\app\Debug\`.
- **`qt.conf`:** Absent (works via Qt default plugin probing next to exe).
- **Total Debug bundle size:** **282.21 MB**.

---

## 4. Packaging, Release Build & Installer Findings

| ID | Severity | Status | Owning Module | Evidence | Details |
|---|---|---|---|---|---|
| **DEP-01** | **P0** | **FAIL** | Build / Release (`CMakeLists.txt`, `src/app/CMakeLists.txt`) | `build/src/app/Release/irrigation_app.exe` does not exist; `dumpbin /DEPENDENTS` shows `MSVCP140D.dll`, `VCRUNTIME140D.dll`, `VCRUNTIME140_1D.dll`, `ucrtbased.dll` | Only Debug build has been compiled and deployed. Debug CRT DLLs cannot be redistributed and are missing on clean end-user machines. Release vcpkg binaries **do** exist at `C:\vcpkg\installed\x64-windows\bin\` (`libredwg.dll` 16.9 MB, `sqlite3.dll` 1.1 MB, `iconv-2.dll` 1.0 MB, `charset-1.dll` 10 KB), so a Release build is feasible immediately once built and verified. |
| **DEP-02** | **P1** | **FAIL** | Build / Packaging (`CMakeLists.txt`) | `Select-String` across `CMakeLists.txt` and `src/**/CMakeLists.txt` returned 0 matches for `install(` or `CPack`; `makensis`, `candle`, `wix` are `NOT_FOUND` (only `cpack.exe` exists at `C:\Program Files\CMake\bin\cpack.exe`) | No CMake `install()` rules, no `CPack` configuration, no installer script (NSIS/WiX/Inno), and no VC++ Redistributable bootstrapper (`vc_redist.x64.exe`). |
| **DEP-03** | **P2** | **WARN** | `src/app/CMakeLists.txt` | `src/app/CMakeLists.txt:46-54`; `CMakeLists.txt:39-48` | Post-build `windeployqt` omits explicit `--release`/`--debug` flag, unconditionally copies `qoffscreend.dll` (test-only plugin) into app deploy dir, leaves `irrigation_app.pdb` (101.9 MB) alongside exe, and copies unused `charset-1.dll` / `Qt6Network*` / `tls/*`. |
| **DEP-04** | **P2** | **WARN** | `src/app` (`src/ui/style/splash_screen.cpp`) | `src/ui/style/splash_screen.cpp:87` vs `CMakeLists.txt:3` & `src/ui/style/about_dialog.cpp:41` | Splash screen displays stale version string **`"Version 0.1.0 — Milestone 1"`** while `CMakeLists.txt` and About dialog report **`1.0.0`**. |
| **DEP-05** | **P3** | **WARN** | Offscreen Deployment | Isolated Run 2 stderr | Missing `lib/fonts/` emits warning under headless `offscreen` mode without `QT_QPA_FONTDIR`. Desktop `qwindows` uses OS fonts (not verified on clean non-dev VM). |
| **DEP-06** | **P3** | **WARN** | `CMakeLists.txt` | `CMakeLists.txt:9-14` | Hard-coded host paths `C:/Qt/6.8.3/msvc2022_64`, `C:/vcpkg/installed/x64-windows` (`CMakeLists.txt:9-14, 39-40`); no `vcpkg.json` manifest or CMake preset for reproducible builds on another machine. |

---

## 5. Required Actions Before Release
1. Configure and build **Release** (`--config Release`), run `windeployqt --release --no-translations --no-opengl-sw`, strip `.pdb` and `qoffscreen.dll` from end-user payload, and re-run `dumpbin /DEPENDENTS` to confirm zero `*D.dll` / `ucrtbased.dll` dependencies.
2. Bundle/chain Microsoft Visual C++ 2015–2022 x64 Redistributable (`vc_redist.x64.exe`).
3. Add CMake `install()` targets + `CPack` (or NSIS/WiX) installer packaging including `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`, and clean end-user VM smoke test (`qwindows.dll`).
4. Update `splash_screen.cpp:87` to version `1.0.0` (matching `CMakeLists.txt:3` and `about_dialog.cpp:41`).
