# Agent C — Runtime Health & Build Audit (`RUNTIME_HEALTH.md`)

- **Isolated Build Dir**: `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\build_c\`
- **Logs / Artifacts Dir**: `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_c\`
- **Configuration**: Visual Studio 17 2022 (`MSVC 19.44.35230.0`), `x64`, `Debug`, `vcpkg` toolchain (`C:/vcpkg/scripts/buildsystems/vcpkg.cmake`), Qt `6.8.3`
- **Status Vocabulary**: `PASS` | `WARN` | `FAIL` | `BLOCKED` | `NOT_RUN` | `NOT_VERIFIED` | `OUT_OF_SCOPE`
- **Audit Date**: 2026-12-19

---

## 1. Executive Summary

| Check | Result | Duration | Status | Owning Module |
|---|---|---:|---|---|
| Clean CMake configure | Exit `0` | 10.38s | PASS | `CMakeLists.txt` |
| Clean Debug build (`/W4 /permissive-`, `/m`) | Exit `0`, 0 C++/linker warnings; 11 `MSB8029` (temp build dir); 3 `windeployqt` `VCINSTALLDIR` warnings | 89.32s | WARN | `src/app/CMakeLists.txt`, `tests/ui/CMakeLists.txt` |
| CTest verbose (all 4 targets) | 4/4 passed (277 cases), 0 failed, 0 skipped, 0 blacklisted | 16.75s | PASS | `tests/` |
| Bare-env `test_ui_shell.exe` (`offscreen`) | Exit `0`, 14/14 passed | 8.71s | PASS | `tests/ui/` |
| Bare-env `test_ui_interactive.exe` (`offscreen`) | Exit `0`, 9/9 passed | 2.22s | PASS | `tests/ui/` |
| Bare-env `irrigation_app.exe` smoke (`offscreen`) | Alive at 2.5s (50.88 MB WS, 205 handles); killed after `CloseMainWindow()=False` | 2.50s | WARN | `src/app/` |
| 5-iter soak: `test_core.exe` | 5/5 passed (`147 passed, 0 failed`), **leaks `%TEMP%\irr_cad_dwg_test\`** | 0.45–0.50s/run | WARN | `tests/core/test_cad_import_export.cpp:204` |
| 5-iter soak: `test_acceptance.exe` | 5/5 passed (`107 passed, 0 failed`), no CWD/irr* leftovers | 1.55–5.57s/run | PASS | `tests/acceptance/` |
| 5-iter soak + 10-iter repro: `test_ui_shell.exe` | **1/17 abrupt early exit** (soak iter 2: 0.464s, 2.55 MB WS, 180 B stdout); 16/17 passed | 5.80–12.21s/run | WARN | `tests/ui/test_ui_shell.cpp` / Qt offscreen runtime |
| 5-iter soak: `test_ui_interactive.exe` | 5/5 passed (`9 passed, 0 failed`), no leftovers | 2.26–3.44s/run | PASS | `tests/ui/` |
| Native Win32 (`windows` plugin) runtime check | Not executed in headless audit environment | — | NOT_RUN | `src/app/`, `src/ui/` |

---

## 2. Clean Configure & Build

### 2.1 Configure
- Command: `cmake -S C:\IrrigationApp -B C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\build_c -G "Visual Studio 17 2022" -A x64 "-DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake"`
- Exit code: `0` | Duration: `10.38s` (`configure.log`)
- Notable messages:
  - `nlohmann_json 3.12.0` found.
  - `Windows SDK 10.0.26100.0` targeting `Windows 10.0.26300`.
  - `Could NOT find WrapVulkanHeaders (missing: Vulkan_INCLUDE_DIR)` (expected/harmless for Widgets app).
  - `pthread` probes failed (normal on MSVC).
- Status: **PASS**

### 2.2 Build (Debug)
- Command: `cmake --build C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\build_c --config Debug -- /m`
- Exit code: `0` | Duration: `89.32s` (`build.log`)
- C++ compiler warnings (`C4xxx`): **0**
- Linker warnings (`LNK4xxx`): **0**
- MSBuild warnings: **11× `MSB8029`** (`Intermediate directory or Output directory cannot reside under the Temporary directory`) — artifact of placing the isolated build under `%TEMP%`.
- `windeployqt` notices & warnings (repeated for `irrigation_app`, `test_ui_shell`, `test_ui_interactive`):
  - **RH-01 (`WARN`, P2, `src/app/CMakeLists.txt:49-56`, `tests/ui/CMakeLists.txt:41-48`)**: `warning : Cannot find Visual Studio installation directory, VCINSTALLDIR is not set.` MSVC runtime DLLs (`vcruntime140d.dll`, `msvcp140d.dll`, `ucrtbased.dll`) are **not** bundled into the output directory; standalone execution on a machine without VS/VC++ redistributable will fail.
  - Notice: `Skipping plugin qopensslbackendd.dll. Use -force-openssl or specify -openssl-root if you want to use it.`
  - `imageformats/` deployed: `qgifd.dll`, `qicod.dll`, `qjpegd.dll`, `qsvgd.dll`. (`qtiffd.dll` is **not** deployed; TIFF relies on custom codec in `src/ui/raster_codec.cpp`, which supports only uncompressed & PackBits 8-bit gray/RGB/RGBA.)
  - `platforms/` deployed: `qwindowsd.dll` (via `windeployqt`) and `qoffscreend.dll` (via custom POST_BUILD copy).
  - License/notice files deployed next to `irrigation_app.exe`: `LICENSE`, `THIRD_PARTY_NOTICES`, `ICONS_LICENSE.md`.
  - Footprint observation (Debug): `libredwg.dll` = `73,936,384` bytes (~70.5 MiB); `sqlite3.dll` = `3,811,328` bytes; `iconv-2.dll` = `1,510,400` bytes; `charset-1.dll` = `51,712` bytes.

---

## 3. CTest Verbose Execution

Command: `ctest --test-dir C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\build_c -C Debug --output-on-failure -V` (`ctest.log`)
Exit code: `0` | Total wall time: `16.75s` (`16.78s` wrapper)

| # | CTest Target | Passed | Failed | Skipped | Disabled | Blacklisted | Not Run | Time | Status |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---|
| 1 | `core_tests` | 147 | 0 | 0 | 0 | 0 | 0 | 0.57s | PASS |
| 2 | `acceptance_tests` | 107 | 0 | 0 | 0 | 0 | 0 | 3.93s | PASS |
| 3 | `ui_shell_tests` | 14 | 0 | 0 | 0 | 0 | 0 | 10.04s | PASS |
| 4 | `ui_interactive_tests` | 9 | 0 | 0 | 0 | 0 | 0 | 2.15s | PASS |
| — | **Total** | **277** | **0** | **0** | **0** | **0** | **0** | **16.75s** | **PASS** |

*Note*: `test_harness.hpp` has no skip/disable API; skipped/disabled counts for `core_tests` and `acceptance_tests` are 0 by construction.

### Runtime Warnings Observed in CTest (`QWARN`)
- `ui_shell_tests`:
  - `QFontDatabase: Cannot find font directory .../tests/ui/Debug/lib/fonts.`
  - `catalogEditorAndCurveFitWorkflow()`: `This plugin does not support raise()`
- `ui_interactive_tests`:
  - `QFontDatabase: Cannot find font directory .../tests/ui/Debug/lib/fonts.`
  - `mouseClickDraftingAndSelectionAndUndoRedo()`: `This plugin does not support propagateSizeHints()`
  - `modifyActionsMoveRotateCopyExplodeWithUndo()`: `This plugin does not support propagateSizeHints()` (×2)
  - `layerManagerAndCatalogEditorInteractiveOps()`: `This plugin does not support raise()` and `propagateSizeHints()` (×2)

---

## 4. Bare-Environment Standalone Execution

Environment verified before launch:
- `C:\Qt\6.8.3` stripped from `PATH` (`BARE_PATH_HAS_QT=False`)
- `C:\vcpkg\installed` stripped from `PATH` (`BARE_PATH_HAS_VCPKG=False`)
- `QT_PLUGIN_PATH` unset (`BARE_QT_PLUGIN_PATH_SET=False`)
- `QT_QPA_PLATFORM=offscreen`

Logs: `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_c\bare_env\`

| Executable | Exit Code | Duration | Output / Diagnostics | Status |
|---|---:|---:|---|---|
| `test_ui_shell.exe` | `0` | 8.71s | `Totals: 14 passed, 0 failed, 0 skipped, 0 blacklisted, 8656ms`; stderr 0 bytes | PASS |
| `test_ui_interactive.exe` | `0` | 2.22s | `Totals: 9 passed, 0 failed, 0 skipped, 0 blacklisted, 2120ms`; stderr 0 bytes | PASS |
| `irrigation_app.exe` | Force-killed after 2.5s | 2.50s+ | Alive at 2.5s (`WS_MB=50.88`, `HANDLES=205`). `CloseMainWindow()` returned `False` (expected under `offscreen` plugin, no Win32 HWND close dispatch). `stdout=0 B`, `stderr=310 B` (`QFontDatabase: Cannot find font directory .../src/app/Debug/lib/fonts.` + `This plugin does not support propagateSizeHints()`). | WARN |

*Caveat*: Bare-env check ran on this developer machine where MSVC Debug runtime DLLs (`vcruntime140d.dll`, `msvcp140d.dll`, `ucrtbased.dll`) are installed in `System32`. True clean-VM portability is **`NOT_VERIFIED`** (see RH-01).

---

## 5. Soak / Repeatability Testing (5 Iterations per Suite + 10-Iter Repro)

Working dirs: `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_c\soak\<suite>\` (`QT_QPA_PLATFORM=offscreen`).
*Measurement note*: PowerShell 5.1 `Start-Process -PassThru` with stdout/stderr redirection left `$p.ExitCode` empty; completion status was verified from stdout `Summary:` / `Totals:` lines for all 20 runs, and a follow-up 10-iteration direct invocation (`& test_ui_shell.exe`) captured exact integer exit codes.

| Suite | Iter 1 | Iter 2 | Iter 3 | Iter 4 | Iter 5 | Peak WS (MB) | Peak Handles | Trend / Leftovers | Status |
|---|---|---|---|---|---|---|---|---|---|
| `test_core.exe` | 0.457s (147/0) | 0.498s (147/0) | 0.480s (147/0) | 0.453s (147/0) | 0.448s (147/0) | 16.70–18.00 | 51–54 | Flat; **0 CWD leftovers**, **3 files leaked in `%TEMP%\irr_cad_dwg_test\`** | WARN |
| `test_acceptance.exe` | 4.688s (107/0) | 5.565s (107/0) | 2.886s (107/0) | 3.920s (107/0) | 1.548s (107/0) | 23.17–23.37 | 53 | No degradation; 0 CWD/irr* leftovers | PASS |
| `test_ui_shell.exe` | 7.049s (14/0) | **0.464s (ABORT)** | 12.205s (14/0) | 9.701s (14/0) | 7.207s (14/0) | 102.13–102.64 (2.55 on iter 2) | 212–220 (33 on iter 2) | **1/5 abrupt early exit**; no memory/handle growth across completed runs; 0 CWD leftovers | WARN |
| `test_ui_interactive.exe` | 2.566s (9/0) | 2.259s (9/0) | 3.444s (9/0) | 2.711s (9/0) | 2.276s (9/0) | 58.09–58.41 | 225–226 | Flat; 0 CWD leftovers | PASS |

### Follow-Up 10-Iteration Direct Repro of `test_ui_shell.exe` (`soak_repro\`)
- All 10 runs passed with exit code `0` (`0x00000000`), durations: `6.12s, 9.54s, 8.79s, 6.64s, 6.84s, 8.01s, 7.83s, 6.08s, 5.80s, 5.86s` (mean `7.15s`, range `5.80s–9.54s`).

---

## 6. Runtime Health Findings

### RH-02 — Intermittent Abrupt Early Exit in `test_ui_shell.exe` (`WARN`, P2)
- **Evidence**: `soak\test_ui_shell\iter_2_out.log` (mtime `2026-12-19T12:33:59.2418638+01:00`, size `180` bytes, stderr `0` bytes):
  ```
  ********* Start testing of TestUiShell *********
  Config: Using QtTest library 6.8.3, Qt 6.8.3 (x86_64-little_endian-llp64 shared (dynamic) debug build; by MSVC 2022), windows 11
  ```
  Process terminated at `0.464s` (`peakWs=2.55 MB`, `peakHandles=33`) before logging `initTestCase()` or `QFontDatabase`. No Windows Application Error / WER event was recorded in the ±2 min window.
- **Frequency**: **1 / 17** total invocations (1 CTest + 1 bare-env + 5 soak + 10 repro).
- **Root cause**: `NOT_VERIFIED` (exit code not captured by `Start-Process -PassThru` wrapper; did not reproduce in 10 direct follow-up runs).
- **Reproduction**: Run `test_ui_shell.exe` repeatedly under `QT_QPA_PLATFORM=offscreen` while capturing stdout, stderr, and `$LASTEXITCODE`.
- **Owning module**: `tests/ui/test_ui_shell.cpp` / Qt `offscreen` startup path.

### RH-03 — `test_core.exe` Leaks `%TEMP%\irr_cad_dwg_test\` on Every Run (`WARN`, P2)
- **Evidence**: `Get-ChildItem $env:TEMP\irr_cad_dwg_test` after soak shows 3 files (`roundtrip.dwg` 3851 B, `roundtrip.mid` 139 B, `roundtrip.mif` 279 B) dated `12/19/2026 12:33:32 PM`.
- **Root cause**: `tests/core/test_cad_import_export.cpp:204` opens `std::ifstream ifs(dwgOut, std::ios::binary);` and never closes it before `cleanupDir(dir)` at line `274`. On Windows the open handle blocks `std::filesystem::remove_all(dir, ec)`, which silently ignores the error.
- **Reproduction**: Delete `%TEMP%\irr_cad_dwg_test`, run `test_core.exe`, list `%TEMP%\irr_cad_dwg_test`.
- **Owning module**: `tests/core/test_cad_import_export.cpp`.

### RH-04 — Unrelated `%TEMP%\*.tmp` Diff During Soak (`WARN`, P3)
- 6 UUID-named `.tmp` files appeared in `%TEMP%` during the soak window (`014dc302-...tmp`, `059de8b1-...tmp`, `63c17e2f-...tmp`, `b8dc9f50-...tmp`, `d0541264-...tmp`, `f55972b5-...tmp`). One disappeared immediately after and one (`d0541264-...tmp`, 17,529 B) had an mtime *after* `task-95` ended, consistent with concurrent system/host activity rather than `IrrigationApp` tests.

### RH-01 — `windeployqt` Missing `VCINSTALLDIR` / Unbundled MSVC Runtime (`WARN`, P2)
- **Evidence**: `build.log:150,198,241` — `EXEC : warning : Cannot find Visual Studio installation directory, VCINSTALLDIR is not set.`
- **Impact**: Release/Debug package portability to clean Windows machines without VS or the VC++ Redistributable is `NOT_VERIFIED`.
- **Reproduction**: Run clean CMake build from a non-Developer PowerShell shell (without `vcvars64.bat`).
- **Owning module**: `src/app/CMakeLists.txt`, `tests/ui/CMakeLists.txt`.

### RH-05 — Missing Bundled Fonts Directory Under `offscreen` (`WARN`, P3)
- **Evidence**: Every Qt binary (`test_ui_shell.exe`, `test_ui_interactive.exe`, `irrigation_app.exe`) emits `QFontDatabase: Cannot find font directory .../lib/fonts.` under `QT_QPA_PLATFORM=offscreen`.
- **Owning module**: Qt deployment / test harness.

### RH-06 — Native Win32 Desktop (`windows` Plugin) Runtime Not Exercised (`NOT_RUN`, P1)
- All runtime checks in this audit used `QT_QPA_PLATFORM=offscreen`. Native Win32 windowing, DPI scaling, OS `QPrintDialog`/`QFileDialog`, `UserToolsDialog` `QProcess` launch, graceful `WM_CLOSE`, and visual rendering are **`NOT_VERIFIED`**.
