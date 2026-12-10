# Firmware

| Folder | |
|---|---|
| `node-fw-v2/` | **firmware v2**, the current firmware (build v2.3): settings file, serial / potentiometer / FlySky iBUS control, Wi-Fi setup page with a bench drive panel. **Proven only against a simulated wheel; it has not turned a real motor.** |
| `baseline-v1.6/` | firmware v1.6 source (`node-test/node-test.ino`), the firmware the breadboard prototype ran on the real wheel at 53 V. In mode serial, v2 answers every v1.6 command the same way (compared command by command). |

Everything about modes, commands, settings, the setup page and the API is in [../docs/firmware.md](../docs/firmware.md).

## Build
Board: ESP32-S3 SuperMini (4 MB flash, 2 MB PSRAM). Arduino ESP32 core 3.2.1. With arduino-cli, from the repository
root:

    arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=enabled,PartitionScheme=min_spiffs --build-path build/node-fw-v2 firmware/node-fw-v2

v2.3 builds to 1 152 830 bytes with core 3.2.1. v1.6: the same FQBN without `,PartitionScheme=min_spiffs`, on
`firmware/baseline-v1.6/node-test`. Flashing: [../docs/firmware.md](../docs/firmware.md#building-and-flashing).

If you change `web/page.html`, rebuild the page header first: `python tools/build_page.py` (writes
`src/page_gz.h`; `--check` tells you if it is out of date).

## Host tests
`tests/host_tests.cpp` tests the settings table, the input parsers (pot, iBUS), the drive logic, the simulated wheel
and the page's API on the PC, without a board. v2.3: 800 pass, 0 fail. `tests/run_host_tests.bat` builds and runs
them with Microsoft Visual C++ 2017 Build Tools (the only compiler we have used; the path in the file is the default
install path). `host_tests --glossary <file.md>` writes the settings table ([tests/glossary.md](node-fw-v2/tests/glossary.md)).

## Tools (`node-fw-v2/tools/`, Python 3, pyserial)
| | |
|---|---|
| `build_page.py` | page source to `src/page_gz.h` |
| `node_serial.py` | serial helper the other tools use; logs every line, keeps the setup password out of the log |
| `settings_snapshot.py` | save a node's settings to a file and put them back (the file holds the setup password: keep it out of Git) |
| `v16_commands.py`, `compare_commands.py` | send every v1.6 command once and compare the replies of two firmware versions. **Only on a bare board with nothing wired**: some commands move the motor output |
| `mock_node.py` | a PC stand-in for the node's page API on 127.0.0.1, for working on the page without a board |

## Notes on the source
- Comments carry markers like "Task 59" or "Stage 2". They are our internal work-step numbers, kept because they
  date each change; the test results are written up in [../docs/test-results.md](../docs/test-results.md).
- The build string (`FW_V2_BUILD`, for example `v2.3-t61`) carries the same numbers.
- The iBUS parser is written fresh; no iBUS library is linked or copied (see the comment at the top of `src/ibus.h`).
- Only libraries that come with the ESP32 Arduino core are used (WiFi, the ESP-IDF web server, DNSServer, LittleFS,
  cJSON). Nothing is fetched from the internet by the node or its page.
