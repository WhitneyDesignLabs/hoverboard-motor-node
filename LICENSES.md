# Licences

This repository is under three licences, one for each kind of material.

| What | Folders | Licence | SPDX | Text |
|---|---|---|---|---|
| Firmware and scripts | `firmware/`; the `.py`, `.tsx` and build files in `pcb/`, `mount/`, `cad/` | MIT | `MIT` | [LICENSE](LICENSE) |
| Hardware | `pcb/` (board source, Gerbers, KiCad), `printed/`, `mount/` (cutting program, weld jig), `cad/` (as designs) | CERN Open Hardware Licence Version 2 - Permissive | `CERN-OHL-P-2.0` | [LICENSES/CERN-OHL-P-2.0.txt](LICENSES/CERN-OHL-P-2.0.txt) |
| Documents and pictures | `docs/`, `media/`, the README files | Creative Commons Attribution 4.0 International | `CC-BY-4.0` | [LICENSES/CC-BY-4.0.txt](LICENSES/CC-BY-4.0.txt) |

Copyright (c) 2026 Whitney Design Labs.

The Fusion 360 scripts in `cad/` are code (MIT); the parts they make, and the STL files, are hardware designs
(CERN-OHL-P-2.0). The same holds for the board: `node-board-*.circuit.tsx` is the design source of the hardware
(CERN-OHL-P-2.0); the build script in `pcb/build/` and the check scripts are code (MIT).

When you make or share a node, or a changed version of the design, keep the licence notices and say where the
source is: https://github.com/WhitneyDesignLabs/hoverboard-motor-node

Third-party material: none is copied into this repository. The firmware is built against the ESP32 Arduino core
(LGPL-2.1) and ESP-IDF (Apache-2.0, with components such as cJSON under MIT), which are linked into a built
firmware image; this repository holds source only, no firmware images. No GPL library is used: the iBUS parser is
written fresh, not taken from an iBUS library. The npm and Python packages that the build and check scripts install
are not part of the repository and keep their own licences.
