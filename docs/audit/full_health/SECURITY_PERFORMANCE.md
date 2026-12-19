# Security, Robustness & Performance Audit (Agent E)

- **Audit Scope:** `C:\IrrigationApp` (`src/core/*`, `src/ui/raster_codec.cpp`, `src/ui/import_repair_dialogs.cpp`, `src/ui/main_window.cpp`, `src/ui/plan_viewport_widget.cpp`)
- **Build Configuration Audited:** Debug (`build/src/core/Debug/irrigation_core.lib`, MSVC 14.44.35207, C++20, `/W4 /permissive-`)
- **Temp Artifacts:** `C:\Users\de8xh\AppData\Local\Temp\irrigation_health_audit\agent_e\` (`probe_agent_e.exe`, `probe_raster_e.exe`, `bench_hy.exe`)
- **Allowed Statuses:** `PASS`, `WARN`, `FAIL`, `BLOCKED`, `NOT_RUN`, `NOT_VERIFIED`, `OUT_OF_SCOPE`

---

## 1. Executive Summary

| Domain | Status | Summary |
|---|---|---|
| JSON `.irrproj` Deep Nesting Robustness | **FAIL** | **P0 crash:** 3,000-level nested JSON object crashes process with `STATUS_STACK_OVERFLOW` (`0xC00000FD`) |
| DXF Parser Infinite-Loop Resistance | **FAIL** | **P0 hang:** 69-byte crafted DXF `ARC` (`50: 1e20`, `51: 0`) hangs indefinitely |
| MIF Parser Allocation Bounds | **FAIL** | **P1 DoS/OOM:** 37-byte MIF `Pline 2000000000` reserves 32 GB (`pts.reserve`) and stalls 5.56 s |
| BOM Assembly DAG Expansion | **FAIL** | **P1 CPU DoS:** 24-level diamond assembly DAG hangs (>3 s) — no memoization or depth cap |
| Auto-Backup Path Traversal | **FAIL** | **P1 security:** Untrusted `.irrproj` `auto_backup.backup_directory` causes arbitrary dir creation/write/purge |
| TIFF / PCX Raster Dimension Bombs | **FAIL** | **P1 memory DoS:** 110 B TIFF allocates/fills 1 GB `QImage`; 129 B PCX reserves 768 MB (115 ms) before failing |
| Atomic Save / Partial-File Safety | **WARN** | JSON/SQLite/Reports/Plot use temp+rename; DXF/SHP/DWG fallback deletes target before 2nd rename; TIFF/WMF truncate directly |
| DWG / SHP / DBF / CSV / SQLite Malformed Input Handling | **PASS** | All tested truncated/corrupt/bad-magic inputs returned clean errors without crash or hang |
| REQ-LIM-001 Hydraulic Solver (36 valves, 216 pipes) | **PASS** | Converged in 37 iterations, **13.75 ms avg** (20x), WS 9.89 → 10.70 MB |
| REQ-LIM-001 BOM Costing (2,000 active items) | **PASS** | Exact total `3000.00`, **31.20 ms avg** (10x), WS 18.39 MB |
| REQ-LIM-001 JSON Save/Load (4,673 entities, 2,000 catalog) | **WARN** | **903.56 ms avg** (Debug), 1.69 MB compact JSON; no leak across 25 cycles (WS 12.84 → 18.54 MB) |
| REQ-LIM-001 TIN / 4,000 Contours (12,000 pts) | **FAIL** | **P1 perf:** Single `sampleElevation()` took **20,113 ms (20.1 s)** — $O(N^2)$ Bowyer-Watson + zero caching |
| Project Undo Snapshot Memory (`kMaxUndoSteps = 200`) | **WARN** | **P2 memory:** 20 copies = **+143.81 MB** (projects to **~1,438 MB / 1.44 GB** at 200 steps) |
| Static Analysis (`MSVC /analyze`) | **PASS** | `persistence.cpp` and `cad_import_export.cpp` exited `0` with zero warnings |
| External Static/Dynamic Analyzers (`clang-tidy`, `cppcheck`, `ASan`) | **NOT_RUN** | `clang-tidy` / `cppcheck` not installed; MSVC ASan runtime libs exist, not rebuilt with `/fsanitize=address` |

---

## 2. Detailed Security & Robustness Findings

### P0 — Critical

| ID | Status | Module | Evidence | Reproduction & Impact |
|---|---|---|---|---|
| **SEC-01** | **FAIL** | `irrigation_core` (`persistence.cpp`) | `src/core/persistence.cpp:2492` (`json::parse(jsonText)` with no depth limit); `captureUnknownFrom` recursive dump (`src/core/persistence.cpp:54`); `mergeUnknownInto` (`src/core/persistence.cpp:27`) | Probe `json_deep_obj_3000`: crafted `{"schema_version":1,"extra":{"a":{...3000...}}}` crashes process with **`EXIT=-1073741571` (`0xC00000FD`, `STATUS_STACK_OVERFLOW`)** in 574 ms. Opening an untrusted `.irrproj` immediately terminates the app with an uncatchable stack overflow. |
| **SEC-02** | **FAIL** | `irrigation_core` (`cad_import_export.cpp`) | `src/core/cad_import_export.cpp:754-756` (`while (sweep <= 0.0) { sweep += 360.0; }`) | Probe `dxf_arc_hang`: 69-byte DXF containing `0/ARC/50/1e20/51/0` hangs indefinitely (**TIMEOUT > 3,006 ms**). In IEEE-754 double precision, `-1e20 + 360.0 == -1e20`. Contrast with DWG import (`cad_import_export.cpp:2590, 2625`), which correctly uses `std::fmod`. |

### P1 — High

| ID | Status | Module | Evidence | Reproduction & Impact |
|---|---|---|---|---|
| **SEC-03** | **FAIL** | `irrigation_core` (`cad_import_export.cpp`) | `src/core/cad_import_export.cpp:2137` (`Pline`), `2187` (`Region`): `pts.reserve(static_cast<std::size_t>(std::max(0, nPts)));` | Probe `mif_oom_pline`: 37-byte MIF file (`Version 300\nData\nPline 2000000000\n0 0\n`) calls `reserve(2,000,000,000)` (~32 GB virtual memory) and stalls **5,556 ms** before returning `ok=1` (would throw uncaught `std::bad_alloc` and abort under lower RAM/commit limit). |
| **SEC-04** | **FAIL** | `irrigation_core` (`bom_costing.cpp`) | `src/core/bom_costing.cpp:388-423` (`accumulateCatalogQuantity` checks `activeStack` for cycles but has no memoization or recursion-depth limit) | Probe `bom_dag_hang`: valid acyclic diamond assembly DAG of depth 24 (branching factor 2) triggers $2^{24}$ recursive expansions (**TIMEOUT > 3,012 ms**). Deep linear assembly chains also risk stack overflow. |
| **SEC-05** | **FAIL** | `irrigation_core` (`auto_backup.cpp`) | `src/core/auto_backup.cpp:33-37` (`resolveBackupDirectory` trusts `project.autoBackup.backupDirectory` verbatim); `58` (`create_directories`); `129` (`filesystem::remove`) | Probe `backup_traversal`: setting `project.autoBackup.backupDirectory` to an external directory wrote `demo.backup.*.irrproj` outside the project folder (`wrote_outside=1`). Auto-backup purge also deletes matching `*.backup.*` files older than `retentionDays` inside that untrusted path. |
| **SEC-06** | **FAIL** | `irrigation_ui` (`raster_codec.cpp`) | `src/ui/raster_codec.cpp:178-187` (TIFF allocates/fills up to `16384×16384×4` = **1 GB** before validating strip data); `311-313` (PCX reserves up to `16384×16384×3` = **768 MB** before reading pixel stream); `621` (`f.readAll()` with no file-size cap) | Probe `probe_raster_e.exe`: 110-byte `bomb_16k.tif` returns `null=1` after full `QImage` allocation path; 129-byte `bomb_16k.pcx` stalls **115 ms** allocating and freeing ~768 MB before returning `null=1`. Multiple linked rasters or large files can exhaust process memory. |

### P2 — Medium

| ID | Status | Module | Evidence | Reproduction & Impact |
|---|---|---|---|---|
| **SEC-07** | **WARN** | `irrigation_core` (`cad_import_export.cpp`) | `src/core/cad_import_export.cpp:292-302` (`atomicWriteBytes`) and `3059-3069` (`exportDwg`) | If `rename(tmpPath, targetPath)` fails, the fallback calls `filesystem::remove(targetPath)` and retries `rename`. If the second rename fails (e.g., transient lock/AV scan), the original target file is permanently deleted. |
| **SEC-08** | **WARN** | `irrigation_ui` (`raster_codec.cpp`) | `src/ui/raster_codec.cpp:672, 691` (`QIODevice::WriteOnly \| QIODevice::Truncate`) | TIFF and WMF exports open the destination directly with truncate instead of temp-file + rename, leaving corrupt partial files on write failure or cancellation. |
| **SEC-09** | **WARN** | `irrigation_core` (`persistence.cpp`, `catalog_sqlite.cpp`, `cad_import_export.cpp`) | `persistence.cpp:2678` (`oss << ifs.rdbuf()`); `catalog_sqlite.cpp:400, 1087` (`json::parse` with no depth limit); `cad_import_export.cpp:307-318` (`readAllBytes`) | No maximum input file-size guard before buffering entire `.irrproj`, `.dxf`, `.mif`, `.shp`, `.csv`, or raster files into memory; SQLite `visual_json`/`type_payload_json` share the `nlohmann::json` deep-nesting risk of SEC-01. |
| **SEC-10** | **WARN** | `irrigation_core` (`persistence.cpp`) | `src/core/persistence.cpp:2591` (`entities` non-array silently ignored), `2589` (`next_entity_uid` accepts `UINT64_MAX`) | Probe `json_basic`: `{"schema_version":1,"entities":123}` and `{"schema_version":1,"next_entity_uid":18446744073709551615}` both return `ok=1` without diagnostic error or warning. |
| **SEC-11** | **WARN** | `irrigation_core` (`cad_import_export.cpp`) | `src/core/cad_import_export.cpp:2432` (`filePath.string()` passed to `dwg_read_file`), `3050` (`dwg_write_file`) | Uses narrow ANSI code page rather than UTF-8/wide path handling; non-ASCII Windows paths fail to open/save DWG files. |
| **SEC-12** | **WARN** | `irrigation_core` (`catalog_sqlite.cpp`) | `src/core/catalog_sqlite.cpp:85` (`sqlite3_open_v2` without `SQLITE_DBCONFIG_DEFENSIVE` / `SQLITE_DBCONFIG_TRUSTED_SCHEMA=0`) | Untrusted `.irrcat` files are opened read-only (good), but defense-in-depth SQLite hardening flags are not enabled. `readSchemaVersion` fallback (`catalog_sqlite.cpp:881`) also uses `std::stoul` without rejecting negative strings. |
| **SEC-13** | **WARN** | `irrigation_ui` (`main_window.cpp`, `import_repair_dialogs.cpp`) | `src/ui/main_window.cpp:4830-4832` (`QProcess::splitCommand` + `QProcess::startDetached`); `src/ui/import_repair_dialogs.cpp:598` (`*.exe *.bat *.cmd`) | Does not directly invoke a shell for `.exe` targets (mitigates classic shell metacharacter injection on arguments), but allows unvalidated arbitrary executable and `.bat`/`.cmd` script paths persisted in `QSettings` with no confirmation prompt or allowlist. |

### P3 — Low / Informational

| ID | Status | Module | Evidence | Notes |
|---|---|---|---|---|
| **SEC-14** | **WARN** | `irrigation_core` (`project_maintenance.cpp`) | `src/core/project_maintenance.cpp:125` (`val = val * 10 + ...`) | No `uint64_t` overflow check when parsing `AUTO_LABEL;TARGET=...` ID tokens. |
| **SEC-15** | **WARN** | `irrigation_ui` (`raster_codec.cpp`) | `src/ui/raster_codec.cpp:439, 463` (`static_cast<UINT>(size)`) | Unchecked 64→32-bit truncation when passing buffer size to Win32 `SetEnhMetaFileBits` / `SetMetaFileBitsEx` (mitigated in practice by RAM limits; Win32 GDI metafile decoding remains legacy attack surface, though DIB size is clamped to `4096×4096`). |
| **SEC-16** | **PASS** | `irrigation_core` (`hydraulic_reports.cpp`) | `src/core/hydraulic_reports.cpp:201, 217, 813-836` | HTML/XML report outputs properly escape entities (`escapeHtml`, `escapeXml`); file export uses atomic temp-file + rename and checks read-only guard. |
| **SEC-17** | **PASS** | `irrigation_core` (`plotting.cpp`) | `src/core/plotting.cpp:447-485` | Plot template save uses atomic temp-file + rename and checks read-only guard. |
| **SEC-18** | **PASS** | `irrigation_core` (`persistence.cpp`, `catalog_sqlite.cpp`) | `persistence.cpp:2620-2662`; `catalog_sqlite.cpp:940-962` | Both `.irrproj` and `.irrcat` saves use unique temp files + atomic rename (`MoveFileExW` replacement on Windows) and respect read-only guards. |

---

## 3. Standalone Adversarial Probe Matrix

Command executed: `probe_agent_e.exe <mode> <workdir>` (isolated subprocesses with 3–8 s timeouts) and `probe_raster_e.exe`.

| Test Case | Input | Exit Code | Elapsed | Observed Result | Status |
|---|---|---|---|---|---|
| `json.empty` | `""` | `0` | <50 ms | `ok=0 err=7` (ParseError) | **PASS** |
| `json.garbage` | `"{not json!!!\0binary"` | `0` | <50 ms | `ok=0 err=7` (ParseError) | **PASS** |
| `json.array_root` | `"[1,2,3]"` | `0` | <50 ms | `ok=0 err=7` (root must be object) | **PASS** |
| `json.missing_schema` | `"{\"entities\":[]}"` | `0` | <50 ms | `ok=0 err=7` | **PASS** |
| `json.bad_schema_99` / `-1` | schema 99 / -1 | `0` | <50 ms | `ok=0 err=8` (UnsupportedSchemaVersion) | **PASS** |
| `json.bad_uid_type` | string UID | `0` | <50 ms | `ok=0 err=7` | **PASS** |
| `json.bad_entities_type` | `"entities": 123` | `0` | <50 ms | `ok=1 err=0` (silently ignored) | **WARN** |
| `json.huge_uid` | `UINT64_MAX` | `0` | <50 ms | `ok=1 err=0` (silently accepted) | **WARN** |
| `json.bad_enum` | `"preset": "martian"` | `0` | <50 ms | `ok=0 err=7` | **PASS** |
| `json.unknown_entity` | unknown `"alien"` entity | `0` | <50 ms | `ok=1 err=0` (preserved verbatim) | **PASS** |
| `json_deep_2000` / `5000` | bare nested arrays | `0` | <100 ms | `ok=0 err=7` (rejected at root-object check) | **PASS** |
| `json_deep_obj_3000` | 3,000-deep object under `"extra"` | **`0xC00000FD`** | 574 ms | **CRASH: Stack Overflow** | **FAIL** |
| `dwg_bad` | `AC1015`+garbage, empty, truncated 512 B `sample_2000.dwg` | `0` | <200 ms | All 3 returned `ok=0 err=7` (`INVALIDDWG`) | **PASS** |
| `dxf_bad` | `NaN`/`Inf` LINE, LWPOLYLINE `90=999999999` | `0` | <100 ms | `NaN/Inf` skipped (`imported=0`); huge `90` ignored (`imported=1`) | **PASS** |
| `dxf_arc_hang` | 69 B DXF `ARC` `50=1e20, 51=0` | **TIMEOUT** | >3,006 ms | **Infinite loop / hang** | **FAIL** |
| `mif_bad` | `Columns -5`, `Pline -10`, `Region -1` | `0` | <50 ms | `ok=1 imported=0` | **PASS** |
| `mif_oom_pline` | 37 B MIF `Pline 2000000000` | `0` | **5,556 ms** | Reserved ~32 GB vector before EOF bailout (`ok=1`) | **FAIL** |
| `shp_bad` | 5 B file; `contentWords=0xFFFFFFFF` + DBF `numRecords=0x7FFFFFFF`; huge `numParts`/`numPoints` | `0` | <50 ms | Clean errors / zero crash | **PASS** |
| `csv_bad` | `NaN`/`Inf`, `1e309`, valid row, 100 KB line | `0` | <50 ms | `ok=1 imported=2` (non-finite rejected) | **PASS** |
| `sqlite_bad` | garbage file, empty file | `0` | <50 ms | Both returned `ok=0 err=7` | **PASS** |
| `backup_traversal` | `backupDirectory = external_dir` | `0` | <50 ms | `ok=1 wrote_outside=1` | **FAIL** |
| `bom_dag_hang` | 24-level diamond assembly DAG | **TIMEOUT** | >3,012 ms | **Exponential CPU hang** | **FAIL** |
| `tiff.bomb_16k` | 110 B TIFF (`16384×16384×3`) | `0` | — | `null=1` (after allocating/filling 1 GB `QImage` buffer) | **FAIL** |
| `pcx.bomb_16k` | 129 B PCX (`16384×16384×3`) | `0` | **115 ms** | `null=1` (after reserving 768 MB `decoded` vector) | **FAIL** |
| `wmf.bad_max` | 40 B garbage WMF (`32767×32767`) | `0` | <20 ms | `null=1` (Win32 DIB clamped to `4096×4096`) | **PASS** |

---

## 4. Performance & REQ-LIM-001 Limit Stress Benchmarks

Measured in **Debug** build (`irrigation_core.lib`) on host x64 Windows machine via `probe_agent_e.exe` and `bench_hy.exe`. Note that Release optimization (`/O2`) is not yet built; Debug timings represent conservative upper bounds for CPU-bound loops, while algorithmic complexities ($O(N^2)$ TIN, full-snapshot undo RAM) affect Release builds equally.

| Workload (REQ-LIM-001 Limits) | Iterations | Total (ms) | Avg (ms) | Memory (Working Set) | Status |
|---|---|---|---|---|---|
| Project construction (36 valves, 200 pipes, 400 junctions, 4,000 contours, 2,000 catalog items = 4,673 entities) | 1 | — | — | 4.85 → 12.84 MB | **PASS** |
| JSON Save + Load (`1,689.78 KB` compact) | 25 | 22,589 | **903.56** | 12.84 → 18.54 MB (stable) | **WARN** |
| Hydraulic Solver (`36` valid parallel zones, `216` pipes, `144` junctions, `36` outlets, `converged=1`, `37` iters, `interpolateElevations=false`) | 20 | 275 | **13.75** | 9.89 → 10.70 MB (stable) | **PASS** |
| BOM Costing (`2,000` active costed items, exact total `3000.00`) | 10 | 312 | **31.20** | 18.39 MB | **PASS** |
| DXF Export + Import (`4,673` entities) | 10 | 2,492 | **249.20** | 19.10 MB | **PASS** |
| DWG Export + Import (`4,673` entities, LibreDWG) | 3 | 459 | **153.00** | 22.73 MB | **PASS** |
| **TIN Elevation Query (`4,000` contours × 3 verts = 12,000 pts)** | **1** | **20,113** | **20,113.00** | 13.61 MB | **FAIL** |
| **Undo Snapshot Copies (`20` copies of 4,673-entity project; `kMaxUndoSteps=200`)** | 20 | — | — | **+143.81 MB** (proj. **~1,438 MB** at 200 steps) | **WARN** |

### Algorithmic & Memory Root Causes
- **PERF-01 (P1, `FAIL`, `src/core/terrain_areas.cpp:766-811, 1323-1326`):** `TerrainTin::build()` uses unindexed $O(N^2)$ Bowyer-Watson insertion (linear scan of all triangles per inserted point) and linear `findTrianglesSharingEdge()` during constraint recovery. Worse, `sampleElevation()` rebuilds the entire TIN from scratch on **every single call** with zero caching. Even 10–20 vertices per contour at 4,000 contours would hang for minutes.
- **PERF-02 (P2, `WARN`, `src/core/project_service.cpp:11`):** `kMaxUndoSteps = 200` stores complete `Project` value snapshots. At REQ-LIM-001 size, 200 edits consume **~1.44 GB** of RAM (projected from measured 20 copies = +143.81 MB). `src/core/catalog_manager.cpp:1553` uses the same full-snapshot pattern for `CatalogSnapshot`.

---

## 5. Static Analysis & Tool Availability

| Check | Status | Result |
|---|---|---|
| MSVC `/W4 /permissive- /analyze` on `src/core/persistence.cpp` | **PASS** | Exit code `0`, 0 warnings (`msvc_analyze_persistence.txt`) |
| MSVC `/W4 /permissive- /analyze` on `src/core/cad_import_export.cpp` | **PASS** | Exit code `0`, 0 warnings (`msvc_analyze_cad.txt`) |
| `clang-tidy` | **NOT_RUN** | Binary not installed on host (`Get-Command clang-tidy` → `NOT_FOUND`) |
| `cppcheck` | **NOT_RUN** | Binary not installed on host (`Get-Command cppcheck` → `NOT_FOUND`) |
| AddressSanitizer (`ASan`) | **NOT_RUN** | MSVC ASan libraries are present (`clang_rt.asan_dbg_dynamic-x86_64.lib`, etc.), but project build is Debug without `/fsanitize=address` and no isolated ASan rebuild was executed |

---

## 6. Recommended Fixes (Priority Order)

1. **P0 (`SEC-01`):** Enforce JSON nesting depth cap (e.g., max depth 64) via custom SAX parser or pre-scan before `nlohmann::json::parse` and `captureUnknownFrom`/`mergeUnknownInto` in `persistence.cpp` and `catalog_sqlite.cpp`.
2. **P0 (`SEC-02`):** Replace `while (sweep <= 0.0) sweep += 360.0;` in `cad_import_export.cpp:754` with `std::fmod` plus `std::isfinite` validation.
3. **P1 (`SEC-03`):** Cap `nPts` / `numParts` in `importMif()` (`cad_import_export.cpp:2137, 2187`) against remaining byte count and a reasonable upper bound before calling `reserve()`.
4. **P1 (`SEC-04`):** Add memoization or total-expansion/depth caps in `accumulateCatalogQuantity()` (`bom_costing.cpp:388`).
5. **P1 (`SEC-05`):** Do not silently trust `project.autoBackup.backupDirectory` loaded from an untrusted `.irrproj` for `create_directories`, writes, or `filesystem::remove` purges; restrict to project-local `.backups/` unless explicitly overridden by local user settings.
6. **P1 (`SEC-06`):** Validate TIFF/PCX strip/stream byte availability and cap total decoded pixel budget (e.g., 64–128 MP) before allocating `QImage` / `decoded` vector in `raster_codec.cpp`.
7. **P1 (`PERF-01`):** Replace unindexed Bowyer-Watson with spatial bucketing / adjacency walk + cache `TerrainTin` keyed by terrain revision hash in `terrain_areas.cpp`.
8. **P2 (`SEC-07`/`SEC-08`/`PERF-02`):** Use safe atomic replace (`MoveFileExW` / backup-then-rename) without premature target deletion; switch TIFF/WMF exports to temp+rename; reduce `kMaxUndoSteps` or switch to delta/command-based undo.
