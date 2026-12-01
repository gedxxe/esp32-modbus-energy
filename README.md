# Midea Energy Station

**English** · [Bahasa Indonesia](README.id.md)

![Firmware 4.1.0-rc.1](docs/assets/badges/firmware.svg) ![Heltec V3.4](docs/assets/badges/board.svg) ![License](docs/assets/badges/license.svg)

Energy Station runs on a **Heltec WiFi LoRa 32 V3.4**. Select an RS485 power meter for ten daily kWh checkpoints or the Gas turbine flow meter for live flow, alarms and hourly totalizer records. The board serves a local Wi-Fi dashboard for commissioning, diagnostics and exports. Its onboard SX1262 can forward power readings to an Energy Station v1 gateway at 915.000 MHz by default. Recording continues offline.

## 1. Connect the hardware

Use the [Rev.3 pin and pad table](docs/WIRING.md) and [logical wiring diagram](docs/assets/wiring-overview.svg). Connect RS485 DI to GPIO47, RO to GPIO48, and the tied DE and /RE to GPIO4. Connect the DS3231 to GPIO6 SDA and GPIO7 SCL. GPIO5 drives the I/O of the three-pin passive buzzer module. The external modules share regulated 3V3 and ground. The OLED and radio are onboard.

## 2. Build and upload

Use the [Heltec flashing guide](docs/FLASHING.md) for the 8 MB partition map and image offsets. The single PlatformIO environment is `heltec_v3`. The pinned build uses pioarduino 55.03.311, Core 6.1.19, Arduino ESP32 3.3.11 and ESP-IDF 5.5.5.

| Library | Version |
| --- | --- |
| ModbusMaster | 2.0.1 + fort.1 |
| Adafruit SSD1306 | 2.5.13 |
| Adafruit GFX | 1.11.11 |
| Adafruit BusIO | 1.17.0 |
| RTClib | 2.1.4 |
| ArduinoJson | 7.3.1 |
| RadioLib | 7.8.1 |

## 3. First startup and meter scan

1. Join **Midea Engineering-XXXXXXXXXXXX** using **betahdijre12345**, then open **http://192.168.4.1**. The suffix is the board's factory Device ID. The dashboard footer identifies the firmware and Heltec target.
2. For power, choose **Power meter** under **Meter setup → Meter mode**, then select the installed [power profile](docs/METER_PROFILES.md), enter its Modbus address and serial format, choose **Manual direction**, then save. A new unit requires an explicit save before production polling. A valid FC03 response confirms contact. A saved-device binding and an accepted energy reading are separate checks.
3. Set the DS3231 explicitly from **Device & records** and check the displayed WIB time. Initialize a confirmed empty archive partition via the [physical storage procedure](docs/POWER_LOSS.md). Export recoverable records before maintenance.
4. Configure **Wi-Fi** and **LoRa uplink** independently from **Device & records**. A tap of the onboard USER button cycles the OLED pages. The **WI-FI / LORA** page lists the station and AP IPs plus the radio state.

Choose Power meter or Gas turbine flow meter from **Meter setup → Meter mode**. The flow guide covers the gauge, alarms, hourly history, HTTPS delivery and the register map. [Flow meter guide](docs/FLOW_METER.md)

## Operation and maintenance

- [Dashboard and API](docs/WEB.md) · [Enterprise Wi-Fi](docs/ENTERPRISE_WIFI.md) · [Onboard LoRa](docs/LORA.md) · [Gateway protocol](docs/LORA_PROTOCOL.md)
- [Checkpoint recording](docs/CHECKPOINTS.md) · [Power loss and storage](docs/POWER_LOSS.md) · [OLED and USER](docs/OLED.md)
- [Meter discovery](docs/METER_DISCOVERY.md) · [Diagnostics](docs/DIAGNOSTICS.md) · [Standalone sketch](examples/FortSerialDebug/README.md)
- [Architecture](docs/DESIGN.md) · [Release and migration](CHANGELOG.md) · [Verification and field gates](docs/VALIDATION.md)

Original project code is GPL-3.0-only. See [LICENSE](LICENSE) and the [third-party notices](NOTICE).
