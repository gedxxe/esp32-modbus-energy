# Midea Energy Station

**English** · [Bahasa Indonesia](README.id.md)

![Firmware 4.2.0-rc.10](docs/assets/badges/firmware.svg) ![Heltec V3.4](docs/assets/badges/board.svg) ![License](docs/assets/badges/license.svg)

The Heltec WiFi LoRa 32 V3.4 reads one RS485 meter over Modbus RTU. In power mode it records ten cumulative kWh readings a day. In gas mode it shows flow, pressure and temperature, raises configured alarms and records the totalizer each hour. Both modes record locally when the router or browser is offline.

## 1. Wire the board

| Module | Rev.5 connections |
| --- | --- |
| 3.3 V RS485 module | GPIO42 → DI, GPIO40 ← RO, GPIO41 → tied DE and /RE |
| DS3231 | GPIO6 → SDA, GPIO7 → SCL |
| Passive buzzer module | GPIO5 → I/O |
| External modules | Shared 3V3 and GND |
| Fort meter | RS485 A → 58/A, B → 59/B |

Use the [wiring guide](docs/WIRING.md) for the pad coordinates, supply limits and RS485 precautions. Follow the [meter profile guide](docs/METER_PROFILES.md) for terminals on other power meters and the [flow guide](docs/FLOW_METER.md) for the turbine meter.

## 2. Flash the Heltec

Use the `heltec_v3` PlatformIO environment or the matching 8 MB Heltec release image. The [flashing guide](docs/FLASHING.md) gives the commands, offsets and data backup steps. Leave USER released during a normal reset.

## 3. First startup and meter scan

1. Join **Midea Engineering-XXXXXXXXXXXX** with **betahdijre12345**, then open **http://192.168.4.1**. The suffix is the board's factory Device ID. Use **EN / ID** in the dashboard header to change the language.
2. Under **Meter setup → Meter mode**, choose the meter type and save. For **Power meter**, select the actual model, enter the meter's address and serial format, select **Manual direction** for Rev.5 and save the connection. A new unit needs an explicit save. ACR and APM also need a verified saved-device binding. [Power meter profiles](docs/METER_PROFILES.md) · [Discovery and binding](docs/METER_DISCOVERY.md)
3. For **Gas turbine flow meter**, enter its ID, baud rate and polling interval. Save the settings and compare the live flow and total with the meter display. Set the dial range and enable only the alarms needed for the installation. [Flow meter setup](docs/FLOW_METER.md#select-and-read-the-meter)
4. Confirm the time and storage status before relying on scheduled records. If the archive cannot mount, use the dashboard to retry the mount and restart. Formatting erases LittleFS archives and requires a failed retry and typed confirmation through the dashboard, or the physical confirmation procedure. [Storage recovery](docs/POWER_LOSS.md#dashboard-storage-recovery)
5. If the station restarts unexpectedly, open **Device** and read the reset reason. A stored crash record shows the faulting task and backtrace, and the core dump can be downloaded from the station access point. [Crash diagnosis](docs/CRASH_DIAGNOSIS.md)

## Daily use

| Task | Where to go |
| --- | --- |
| Check readings and sample age | **Overview**. In power mode, open **Meter details** for registers and ratios. |
| Export cumulative kWh | **Scheduled kWh checkpoints**. Check the date, select the shift and download CSV. Previous days are under the history disclosure. |
| Check gas consumption | **Hourly consumption**. Choose 24 or 48 hours. An empty hour means no usable pair of readings. |
| Check RS485 traffic | Open **RS485 activity**. For raw reads, scans or a saved-device binding, use **Meter setup**. |
| Find the active IP | Open **Device & records → Wi-Fi connection**, or tap USER to reach **WI-FI / LORA** on the OLED. |

The public image logs locally. Website delivery requires the site's private `iot_credentials.local.h` for the specific device and meter profile. Keep the downloaded header unchanged in `firmware/include/` and build the device image privately. [HTTPS setup](docs/IOT_HTTPS.md) · [Website connection and naming](docs/WEBSITE_CONNECTION.md) · [Register a gas node](docs/FLOW_METER.md#provision-a-website-node)

## Troubleshooting

- If the dashboard is offline, check the current address on the OLED. If the dashboard opens but the meter is offline, check A/B, meter address, baud and parity. Save the connection before expanding a scan. [Dashboard](docs/WEB.md) · [Diagnostics](docs/DIAGNOSTICS.md)
- If a checkpoint or hour is missing, check the device time, storage, and whether measurement was paused during the capture window. [kWh checkpoints](docs/CHECKPOINTS.md) · [Gas hourly records](docs/FLOW_METER.md#hourly-records-and-alarms)
- If Enterprise or LoRa needs commissioning, use the respective guide and record the observed connection result. [Wi-Fi Enterprise](docs/ENTERPRISE_WIFI.md) · [LoRa](docs/LORA.md) · [Verification and field checks](docs/VALIDATION.md)

## Build references

The pinned build uses pioarduino 55.03.311, PlatformIO Core 6.1.19, Arduino ESP32 3.3.11 and ESP-IDF 5.5.5, with the ESP-IDF component espressif/esp-dl pinned to 3.3.15 because 3.3.16 breaks clean SDK builds. Dependencies are ModbusMaster 2.0.1 + fort.1, Adafruit SSD1306 2.5.13, GFX 1.11.11, BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, RadioLib 7.8.1 and [Adaptive-LoRa (vendored, GPL-3.0-only, e6181be)](docs/ADAPTIVE_LORA.md).

[Architecture](docs/DESIGN.md) · [OLED and USER](docs/OLED.md) · [Gateway protocol](docs/LORA_PROTOCOL.md) · [Standalone diagnostic](examples/FortSerialDebug/README.md) · [Release history](CHANGELOG.md)

Original project code is GPL-3.0-only. See [LICENSE](LICENSE) and [third-party notices](NOTICE).
