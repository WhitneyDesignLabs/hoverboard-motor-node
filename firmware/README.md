# Firmware

| Folder | |
|---|---|
| `node-fw-v2/` | **firmware v2**, the current firmware (build **v2.12b-t91**, 20 Dec 2026, the phase-1 release): settings file; serial, potentiometer and FlySky i-BUS control; radio-to-USB handover; a Wi-Fi setup page with a bench drive, Measure this motor and factory settings. **Run on one real motor, on a breadboard node, wheel off the ground**, up to 16 turns/s with the speed unlock. Not yet run on the node PCB, on the ground or under load. |
| `baseline-v1.6/` | firmware v1.6 source (`node-test/node-test.ino`), the firmware the breadboard prototype ran on the real wheel at 53 V. In mode serial, v2 answers every v1.6 command the same way (compared command by command). |

Everything about setup, modes, commands, settings, the setup page and the API is in
[../docs/firmware.md](../docs/firmware.md). For anyone writing a controller that talks to nodes over USB, the full
contract is [../docs/node-interface.md](../docs/node-interface.md) (interface version 5).

**Setup password:** a new node's setup Wi-Fi password is `hovernode`, public on purpose. Why that is acceptable, and
how to change it or get it back (BOOT held 10 s): [../docs/firmware.md](../docs/firmware.md#the-setup-password).

## Build
Board: ESP32-S3 SuperMini (4 MB flash, 2 MB PSRAM). Arduino ESP32 core 3.2.1. With arduino-cli, from the repository
root:

    arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs --build-path build/node-fw-v2 firmware/node-fw-v2

v2.12b-t91 builds to 1,195,002 bytes (60 % of one app slot) with core 3.2.1. v1.6: the same FQBN without
`,PartitionScheme=min_spiffs`, on `firmware/baseline-v1.6/node-test`.

Flash with esptool, battery out, only that one board on USB: bootloader at 0x0, partitions at 0x8000, `boot_app0.bin`
(from the core) at 0xe000, the app at 0x10000. Full command: [../docs/firmware.md](../docs/firmware.md#building-and-flashing). The SHA-256 of the
images tested on the bench nodes: [node-fw-v2/SHA256SUMS-tested-v2.12b-t91.txt](node-fw-v2/SHA256SUMS-tested-v2.12b-t91.txt)
(the images are not published: they carry the build PC's folder paths).

If you change `web/page.html`, rebuild the page header first: `python tools/build_page.py` (writes
`src/page_gz.h`; `--check` tells you if it is out of date).

## Tests
- **Host tests:** `tests/host_tests.cpp` tests the settings table, the input parsers (pot, i-BUS), the drive logic
  (ramps, brake, brake to stop), the speed estimate, the runaway rule, measure this motor, the handover and the
  status lines on the PC, without a board. v2.12b: 1702 pass, 0 fail. `tests/run_host_tests.bat` builds and runs
  them with Microsoft Visual C++ 2017 Build Tools (the only compiler we have used; the path in the file is the
  default install path). `host_tests --glossary <file.md>` writes the settings table
  ([tests/glossary.md](node-fw-v2/tests/glossary.md), 63 settings); `host_tests --apicfg <file.json>` writes the
  settings description for the stand-in node.
- **Page tests:** `tools/t89_page.py` (27 pass) and `tools/t82_page.py` (15 pass) drive the setup page in headless
  Microsoft Edge against `tools/mock_node.py`, at 1280 and 400 px. They need the Python package `websockets`.
  How to run them: [../docs/firmware.md](../docs/firmware.md#page-tests).

## Tools (`node-fw-v2/tools/`, Python 3)
| | |
|---|---|
| `build_page.py` | page source to `src/page_gz.h`; refuses a page that calls a browser pop-up |
| `mock_node.py` | a PC stand-in for the node's page API on 127.0.0.1, for working on the page without a board. Not the firmware: its replies are close, not exact |
| `page_cdp.py` | drives headless Microsoft Edge over its DevTools protocol, for the page tests (Windows Edge path; change `EDGE` elsewhere) |
| `t82_page.py`, `t89_page.py` | the page tests (above) |
| `node_serial.py` | serial helper the other tools use (pyserial); logs every line, keeps the setup password out of the log |
| `settings_snapshot.py` | save a node's settings to a file and put them back. The file holds the setup password: keep it out of Git if you changed the password |
| `v16_commands.py`, `compare_commands.py` | send every v1.6 command once and compare the replies of two firmware versions. **Only on a bare board with nothing wired**: some commands move the motor output |

## Notes on the source
- Comments carry markers like "Task 91" or "Stage 2". They are our internal work-step numbers, kept because they
  date each change; the test results are written up in [../docs/test-results.md](../docs/test-results.md).
- The build string (`FW_V2_BUILD`, for example `v2.12b-t91`) carries the same numbers. `id` over USB reports it with
  the interface version (`iface=5`).
- The i-BUS parser is written fresh; no i-BUS library is linked or copied (see the comment at the top of
  `src/ibus.h`).
- Only libraries that come with the ESP32 Arduino core are used (WiFi, the ESP-IDF web server, DNSServer, LittleFS,
  cJSON). Nothing is fetched from the internet by the node or its page.
