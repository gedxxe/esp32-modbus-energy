# Build and flash

**English** · [Bahasa Indonesia](id/FLASHING.md)

Firmware **4.2.0-rc.2** targets the **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 with 8 MB QIO flash and no PSRAM. The earlier DevKit flash layout extends beyond this board's capacity. Export its archives and record its configuration on the old board before disconnecting it. Commission the new Heltec using the [README](../README.md#3-first-startup-and-meter-scan). The new factory MAC determines its own AP and hostname.

## Build and flash

From the repository-root **computer terminal**, run these commands. Close any monitor on the CP2102 port before uploading.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Use the interpreter printed by the setup script to run `-m platformio` if the PIO command is unavailable. The SDK cache verifies internal Mbed TLS allocation and certificate date, bundle and key-usage settings. The first build needs time for SDK compilation.

The onboard USB-C connector is routed through CP2102. Use 115200 baud for the log. If entering the bootloader manually, hold USER while tapping RESET, then release USER. For a normal boot keep USER released through reset.

## Release images

| File | Offset | Purpose |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0000 | Complete image for first deployment |
| `energy-station-app.bin` | 0x10000 | App-only image for the matching layout and app0 boot slot |
| `bootloader.bin` | 0x0000 | Bootloader component |
| `partitions.bin` | 0x8000 | Heltec 8 MB partition table |
| `boot_app0.bin` | 0xE000 | Initial app selection |

The [partition source](../firmware/heltec_8mb.csv) reserves two 3 MiB app slots and places LittleFS at 0x610000. Prefer PlatformIO for routine updates on this layout. The merged factory image pads through NVS and can erase its saved settings. Store archive CSV backups before maintenance. When LittleFS fails to mount, use the [storage recovery procedure](POWER_LOSS.md#dashboard-storage-recovery).

## Rebuild a release

Run `npm ci`, `npm run build:web` and `npm run check:web` with Node 24.22.1 after changing dashboard sources. Build the firmware from a clean source tree without the local development IoT credentials header. From the repository-root **computer terminal**, run `python tools/package.py` after the build to generate a ZIP, binaries and a SHA-256 manifest under `output/releases`. The [standalone diagnostic](../examples/FortSerialDebug/README.md) uses the same hardware target and FortMeter library.
