# Release history

**English** · [Bahasa Indonesia](CHANGELOG.id.md)

## 4.1.0-rc.1

Adds a stored Power meter or UNILAND Gas flow meter selection and an animated, configurable flow dial. The flow profile replays the field-identified CDAB map through the shared FC03 transport. The browser shows live gas data while the existing power archives and gateway data contract retain their original units. Build-time Zopfli compression keeps the expanded dashboard inside the gzip budget. See the [flow guide](docs/FLOW_METER.md).

## 4.0.0-rc.1

The first Heltec WiFi LoRa 32 V3.4 release candidate replaces the ESP32-S3 DevKit deployment. The Heltec build uses 8 MB flash, internal RAM and the onboard USB-UART bridge. Modbus, RTC and the PWM-driven passive buzzer follow the Rev.3 perfboard. The onboard OLED has a dedicated I²C controller and uses the single USER button. The onboard monochrome LED indicates local Wi-Fi availability.

Wi-Fi serves the dashboard over AP, client with AP recovery, or dual mode. Enterprise PEAP retains certificate and system-time validation with the internal TLS allocator. The onboard 915 MHz SX1262 uses the existing authenticated Energy Station v1 gateway protocol. Release firmware starts with LoRa disabled and the development HTTPS uplink unprovisioned.

The documented meter profiles, immutable checkpoint formats and WIB capture schedule carry forward. Export archives from the previous board before migration. The 8 MB Heltec flash layout requires a fresh deployment onto the replacement board. See the [flashing guide](docs/FLASHING.md) and [verification record](docs/VALIDATION.md).

### Version names

Software uses SemVer. A major release changes a deployment or compatibility contract. A minor release adds a compatible capability. A patch fixes a compatible issue. Release candidates use `-rc.N` until verification is complete. The hardware label `heltec-v3.4` and the Energy Station v1 protocol version are independent. The ZIP name includes both software and hardware, for example `midea-energy-station-4.0.0-rc.1-heltec-v3.4.zip`.
