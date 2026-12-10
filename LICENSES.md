# Licences (PROPOSAL, not decided)

This branch holds a proposed licence split. It is not in force: until the owner chooses, no licence is granted.

| What | Folders | Proposed licence | SPDX |
|---|---|---|---|
| Firmware and scripts | `firmware/`, the `.py` and `.tsx` build and check scripts in `pcb/`, `mount/`, `cad/` | MIT, text in [LICENSE](LICENSE) | `MIT` |
| Hardware | `pcb/` (board source, Gerbers, KiCad), `printed/`, `mount/` (cutting program, jig), `cad/` (as designs) | CERN Open Hardware Licence v2, Permissive | `CERN-OHL-P-2.0` |
| Documents and pictures | `docs/`, `media/`, the README files | Creative Commons Attribution 4.0 International | `CC-BY-4.0` |

Before this is merged, add the full official texts as `LICENSES/CERN-OHL-P-2.0.txt` and `LICENSES/CC-BY-4.0.txt`
(from https://ohwr.org/cern_ohl_p_v2.txt and https://creativecommons.org/licenses/by/4.0/legalcode.txt), and
replace the "Licence" section of the README.

Third-party material: none is copied into this repository. The firmware is built against the ESP32 Arduino core
(LGPL-2.1) and ESP-IDF (Apache-2.0, with components such as cJSON under MIT), which are linked into a built
firmware image; this repository holds source only, no firmware images. No GPL library is used: the iBUS parser is
written fresh, not taken from an iBUS library. The PCB files are output of the tscircuit tools from our own source. The npm and Python packages
the build and check scripts install are not part of the repository and keep their own licences.
