# Midea Energy Station

<a id="fig-system-overview"></a>

![Fig. 1. From the meter to the website](docs/assets/system-overview.svg)

**English** · [Bahasa Indonesia](README.id.md)

![Firmware 4.2.0-rc.15](docs/assets/badges/firmware.svg) ![Heltec WiFi LoRa 32 V3.4](docs/assets/badges/board.svg) ![GPL-3.0-only](docs/assets/badges/license.svg)

<p align="center"><img src="docs/assets/system-overview.svg" alt="An RS485 meter connects to the Heltec station, which serves a local dashboard and can send records to a website or LoRa gateway." width="920"></p>
<p align="center"><sub><b>Figure 1</b> A single Modbus RTU master reads the selected meter and stores records locally for viewing and delivery.</sub></p>

Midea Energy Station turns a Heltec WiFi LoRa 32 V3.4 into a read-only Modbus RTU station for one RS485 meter. The bilingual dashboard runs on the device. A DS3231 supplies time for local records when the router and browser are offline.

## What the station does

| Capability | What you can do |
| --- | --- |
| Power measurement | Read cumulative kWh from a Fort, supported Acrel model or Schneider PM5100 series meter. Export ten scheduled checkpoints per day as CSV. |
| Gas measurement | View flow, pressure, temperature and totalizer values from a supported turbine flow meter. Review hourly volume changes and set operating alarms. |
| Meter commissioning | Match the installed serial settings, inspect captured TX/RX frames and verify named meter bindings from the dashboard. |
| Local and remote access | Use the station AP, personal Wi-Fi or any WPA2-Enterprise SSID using PEAP/MSCHAPv2. Send records to any HTTPS website endpoint that implements the ingest API, or configure the onboard SX1262 for a compatible LoRa gateway. |
| Record recovery | Review retained records and storage health after a restart. Use the documented recovery checks before formatting storage. |

## Start here

| If you are setting up or operating the station | Open the manual |
| --- | --- |
| Connect RS485, the DS3231 and the passive buzzer | [Hardware and Rev.5 wiring](docs/MANUAL.md#hardware-and-wiring) |
| Build from source or program release images | [Building and flashing](docs/MANUAL.md#building-and-flashing) |
| Open the dashboard, save meter settings and verify live readings | [First commissioning](docs/MANUAL.md#first-commissioning) |
| Read the OLED, export kWh or review hourly gas volume | [Daily operation](docs/MANUAL.md#daily-operation) · [Gas turbine flow meter](docs/MANUAL.md#gas-flow-operation) |
| Set up Wi-Fi, website delivery or the radio | [Networking and website connection](docs/MANUAL.md#networking) · [Onboard LoRa](docs/MANUAL.md#lora) |
| Recover records or diagnose loss of communication | [Data integrity and recovery](docs/MANUAL.md#data-integrity) · [Diagnostics and troubleshooting](docs/MANUAL.md#diagnostics-and-troubleshooting) |

## Build and flash

Run these commands from the repository-root computer terminal with the Heltec V3.4 connected over USB. Use the Core and interpreter printed by the setup script. Close any serial monitor before upload, and leave USER released during normal reset.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
```

The target has 8 MB flash and uses internal RAM. To program the bootloader, partition table and application separately, follow the [release-image offsets](docs/MANUAL.md#release-images).

The build pins pioarduino platform 55.03.311, pioarduino Core 6.1.19, Arduino ESP32 3.3.11, ESP-IDF 5.5.5 and esp-dl 3.3.15. The meter transport uses ModbusMaster 2.0.1 with the fort.1 patch. The other firmware libraries are Adafruit SSD1306 2.5.13, Adafruit GFX 1.11.11, Adafruit BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1 and RadioLib 7.8.1.

## Documentation map

| Document | What it covers |
| --- | --- |
| Operator and engineering manual | Installation, configuration, operation and troubleshooting. [English](docs/MANUAL.md) · [Indonesia](docs/id/MANUAL.md) |
| Technical reference | Register maps, record formats, radio protocols and design decisions. [English](docs/REFERENCE.md) · [Indonesia](docs/id/REFERENCE.md) |
| Memory map | Use of the internal RAM by block, task and core. [English](docs/MEMORY.md) · [Indonesia](docs/id/MEMORY.md) |
| Validation log | Dated software checks and physical evidence. [English](docs/VALIDATION.md) · [Indonesia](docs/id/VALIDATION.md) |
| Standalone FortSerialDebug | Arduino installation, Serial Monitor and field recipes. [English](examples/FortSerialDebug/README.md) · [Indonesia](examples/FortSerialDebug/README.id.md) |
| Development and releases | [Agent instructions](AGENTS.md) · Contribution guide [EN](CONTRIBUTING.md) / [ID](CONTRIBUTING.id.md) · Changelog [EN](CHANGELOG.md) / [ID](CHANGELOG.id.md) |

## Licence

Original project code is licensed under GNU GPL version 3 only. Dependencies and meter manuals retain their own terms. [LICENSE](LICENSE) · [NOTICE](NOTICE)
