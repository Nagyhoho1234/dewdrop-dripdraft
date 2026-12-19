# Binary DWG Test Fixtures

These real external-CAD binary `.dwg` fixtures originate from LibreDWG 0.13.3's public test-data suite (GPL-3.0, sourced from the installed vcpkg buildtree `C:\vcpkg\buildtrees\libredwg\src\0.13.3-06ea0448c0.clean\test\test-data\`).

| File | DWG Version | Purpose |
|---|---|---|
| `sample_2000.dwg` | AutoCAD R2000 (`AC1015`) | Verifies native binary DWG reading of standard CAD geometry, layers, and metadata. |
| `sample_2018.dwg` | AutoCAD R2018 (`AC1032`) | Verifies reading modern R2018 binary DWG files (Unicode/UTF-8 text & newer structures). |
| `external_mixed_2000.dwg` | AutoCAD R2000 (`AC1015`, copied from `example_2000.dwg`) | Verifies mixed supported + unsupported entities, ensuring every unsupported Model Space entity produces an individual `Warning` diagnostic naming its type and handle while supported entities continue importing cleanly. |

No fixture in this directory was fabricated by IrrigationApp's exporter. Round-trip export -> re-import tests write to isolated temporary directories.
