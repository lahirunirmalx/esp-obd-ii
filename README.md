# esp-obd-ii

[![CI](https://github.com/lahirunirmalx/esp-obd-ii/actions/workflows/ci.yml/badge.svg)](https://github.com/lahirunirmalx/esp-obd-ii/actions/workflows/ci.yml)

A reusable **ESP-IDF component** for OBD-II vehicle data, plus a build/verify
harness. Read live PIDs, supported-PID maps, and DTCs from an **ELM327** adapter
(Bluetooth Classic SPP **or** BLE) **or directly off the CAN bus** via the
on-chip TWAI controller. Targets the original ESP32 and the ESP32-C3 SuperMini
(and other BLE/CAN-capable variants).

## Layout

```
components/esp_obd_ii/     <- THE publishable component (this is what you ship/install)
  include/  src/  Kconfig  idf_component.yml  LICENSE  README.md  CHANGELOG.md
  examples/obd_demo/       <- standalone ESP-IDF example
main/                      <- demo + cross-target build/verify harness (PlatformIO)
test/test_obd_native/      <- host unit tests for the pure logic
platformio.ini            <- 5 board x link envs for local verification
```

The component is self-contained: install just `components/esp_obd_ii` and you
get the decode layer, both links, and the transport/CAN ports. Full component
docs (install, menuconfig options, API, hardware support, status) are in
[components/esp_obd_ii/README.md](components/esp_obd_ii/README.md).

## Use the component in your own project

```bash
idf.py add-dependency --git https://github.com/lahirunirmalx/esp-obd-ii.git \
                      --git-path components/esp_obd_ii
idf.py menuconfig          # "ESP OBD-II": pick link, transport, UUIDs, CAN pins
```

## Verify locally (this repo)

```bash
pio test -e native                          # host logic tests (no hardware)
pio run                                      # default: C3 SuperMini + BLE
pio run -e esp32_elm_spp_dev                 # ESP32 + Classic SPP
pio run -e esp32_can_dev                     # ESP32 + direct CAN
```

Envs: `esp32c3_elm_ble_dev` (default), `esp32c3_can_dev`, `esp32_elm_ble_dev`,
`esp32_elm_spp_dev`, `esp32_can_dev`. Each selects the link via a per-link
`sdkconfig.*.defaults` (which sets `CONFIG_OBD_LINK_*` and the BT host stack).

## Status

Decode / ISO-TP / ELM327 parsing are unit-tested on host; all 5 build configs
compile clean. The BLE/SPP connect flow is API-correct but not yet validated
against physical adapters - see the component CHANGELOG.
