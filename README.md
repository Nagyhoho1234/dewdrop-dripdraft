<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/branding/wordmark-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="resources/branding/wordmark-light.svg">
    <img alt="Dewdrop DripDraft" src="resources/branding/wordmark-light.svg" width="380">
  </picture>
</p>

<p align="center">
  <strong>Cross-platform agricultural irrigation CAD and hydraulic design desktop application.</strong>
</p>

<p align="center">
  <a href="https://doi.org/10.5281/zenodo.25427801"><img alt="DOI" src="https://zenodo.org/badge/DOI/10.5281/zenodo.25427801.svg"></a>
  <a href="https://github.com/Nagyhoho1234/dewdrop-dripdraft/releases"><img alt="Releases" src="https://img.shields.io/github/v/release/Nagyhoho1234/dewdrop-dripdraft"></a>
  <a href="LICENSE"><img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg"></a>
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C.svg">
  <img alt="Qt 6" src="https://img.shields.io/badge/Qt-6-41CD52.svg">
</p>

---

## Features

- **2D Irrigation CAD Drafting** — Pipes, drip tapes/laterals, emitters, sprinklers, valves, pumps, miscellaneous hydraulic and electrical components, snapping, array/mirror/offset editing, break/trim/extend/resize tools.
- **Hydraulic Design & Analysis** — Zone flow and pressure calculations, slope-aware elevation interpolation over TIN/contour terrain, tape factor & iterative methods, valve/PRV headloss modeling.
- **Fitting Selection & BOM Costing** — Automatic fitting selection across connection ports, assembly explosion (`Y`/`A`/`X` usage codes), length/count allowances, rounding, and bill-of-materials reporting.
- **Component Catalog Editor** — SQLite-backed catalog CRUD across all component groups (including drip tapes and assemblies), find/replace with undo/redo, metric/US units, and read-only SQL query tool.
- **CAD & GIS Interoperability** — DXF, DWG (via GNU LibreDWG), SHP, MIF, CSV/XYZ, PDF, PNG, JPG, BMP, TIFF, and PCX support *(WMF/EMF on Windows only)*.
- **Light & Dark Themes** — Vector SVG icons and stylesheets designed for HiDPI displays.

## Downloads

Prebuilt packages for **Windows (x64)**, **Linux (x64)**, and **macOS** along with the corresponding source archive and `SHA256SUMS.txt` are published on the [Releases](https://github.com/Nagyhoho1234/dewdrop-dripdraft/releases) page.

| Platform | Artifact |
| :--- | :--- |
| Windows (x64) | `Dewdrop-DripDraft-*-windows-x64.zip` |
| Linux (x64) | `Dewdrop-DripDraft-*-linux-x64.tar.gz` |
| macOS | `Dewdrop-DripDraft-*-macos.dmg` |
| Corresponding Source | `Dewdrop-DripDraft-*-source.zip` |

## Building from Source

Requires C++20, CMake 3.24+, Qt 6 (`Core`, `Gui`, `Widgets`, `Svg`, `SvgWidgets`, `PrintSupport`, `Test`), `nlohmann/json`, `SQLite3`, and `GNU LibreDWG`.

- **Windows (MSVC + vcpkg):** See [docs/SOURCE_DISTRIBUTION.md](docs/SOURCE_DISTRIBUTION.md).
- **Linux & macOS:** See [docs/PORTING_LINUX_MACOS.md](docs/PORTING_LINUX_MACOS.md).

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Design System](docs/DESIGN_SYSTEM.md)
- [Specification](docs/SPEC.md)
- [Methods & Algorithms](docs/METHODS_AND_ALGORITHMS.md)
- [Porting (Linux / macOS)](docs/PORTING_LINUX_MACOS.md)
- [Source Distribution & GPL-3.0 Notes](docs/SOURCE_DISTRIBUTION.md)

## Citation

Metadata for academic citation and Zenodo archiving is provided in [CITATION.cff](CITATION.cff) and [.zenodo.json](.zenodo.json).

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25427801.svg)](https://doi.org/10.5281/zenodo.25427801)

> Fehér, Z. Z. (2026). *Dewdrop DripDraft: Cross-platform Agricultural Irrigation CAD and Hydraulic Design Desktop Application* (Version 1.0.1) [Computer software]. Zenodo. https://doi.org/10.5281/zenodo.25427801

```bibtex
@software{feher2026dewdrop,
  author    = {Fehér, Zsolt Zoltán},
  title     = {Dewdrop DripDraft: Cross-platform Agricultural Irrigation CAD and Hydraulic Design Desktop Application},
  version   = {1.0.1},
  year      = {2026},
  publisher = {Zenodo},
  doi       = {10.5281/zenodo.25427801},
  license   = {GPL-3.0-or-later},
  url       = {https://doi.org/10.5281/zenodo.25427801}
}
```

## License

Dewdrop DripDraft is licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES) for full license texts and third-party dependency notices.
