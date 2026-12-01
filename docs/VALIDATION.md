# Heltec V3.4 validation

**English** · [Bahasa Indonesia](id/VALIDATION.md)

## Flow meter candidate 4.1.0-rc.1

The complete native suite passed on 1 December 2026. The shared ModbusMaster path replayed a captured 29-byte UNILAND response and produced 18.212661743164 Nm³/h and 16094.288414001465 Nm³. Regression cases covered CRC, wrong response size, a too-small destination, non-finite values, fractional high, low at or above 100, zero, counter rollover arithmetic, poll backoff and millisecond rollover. The mode bank recovered the previous verified selection after a failed save and rejected invalid configuration with no valid copy.

Both Heltec images compiled. PlatformIO reports 1,912,137 application bytes and 158,732 static RAM bytes for the main image. The offline dashboard bundle measures 160,631 bytes against the 163,840-byte gzip budget. Edge exercised a mode save, retained power setup, return to the checkpoints view, a stale sample, zero, an out-of-range scale and reading, EN/ID and reduced-motion behavior using the firmware gzip and a simulated API. The desktop and mobile captures and animation are simulated.

The reference frame originated on the previous standalone flow project. This integration still needs a meter comparison, a power cycle to confirm the saved mode on the board, and a disconnect/reconnect check on the actual RS485 bus. See the [flow meter guide](FLOW_METER.md).

## Software audit on 1 December 2026

| Check | Evidence |
| --- | --- |
| Wiring and board ownership | The Rev.3 drawing matches UART1 GPIO47/48, direction GPIO4, DS3231 GPIO6/7 and PWM GPIO5. Heltec V3.2 is the reference for the onboard routes on the owner-specified V3.4 target. Generated netlists check the external and internal assignments for overlap. |
| Firmware and diagnostic | Both compiled using pioarduino 55.03.311, Arduino ESP32 3.3.11 and ESP-IDF 5.5.5. Main uses 1,908,785 of 3,145,728 app-slot bytes and 156,940 of 327,680 bytes of static RAM reported by PlatformIO. The sketch uses 336,051 app-slot bytes and 35,064 static RAM bytes. The compiled SDK reports 8 MB flash, no PSRAM, internal TLS and certificate-date checks. |
| Native tests | Passed ModbusMaster FC03 frames and errors, actual INO recipes, checkpoint timing and interrupted writes, settings recovery, station and PEAP adapter behavior, LoRa address/session/ACK rules and the 863–928 MHz bounds. The independent Energy Station v1 HMAC vector passed. |
| Dashboard and diagrams | Microsoft Edge exercised the actual firmware gzip with local simulated APIs, including EN/ID, traces, AP/client/dual recovery, LoRa state, key handling and pairing controls. The 34 generated and local SVGs rendered. Gzip payload is 163,717 bytes against 163,840. |
| Release package | The packager checks the 8 MB partition table and its MD5, app0 selection, component offsets, merged application bytes, ZIP CRC and per-file SHA-256. The public image was built from a clean tree without the local IoT header. |

PlatformIO reports static allocations. Record minimum free heap, the largest contiguous block and stack high-water while PEAP, LoRa and the browser operate together on Heltec.

## Hardware acceptance

Use the [Rev.3 wiring](WIRING.md) for the power, RTC, UART and PWM check. Verify the USB log identifies `4.0.0-rc.1` and `heltec-v3.4`. Read a CRC-valid sample on the installed meter and compare it to the same meter total. Verify the DS3231 advances after a power cycle and an admitted checkpoint is saved under the expected WIB day. Check the mount-failure path and recovery separately.

Test AP, station, dual and router loss. Use an IT test account to confirm PEAP, lease recovery, certificate/date rejection and internal heap margin. Test LoRa while the dashboard is open. An authenticated HELLO ACK, one matching live sample and a checkpoint request establish the initial link. Measure retries and packet loss before expanding the deployment. Physical power, UART timing, OLED, buzzer, RF and live Enterprise remain field checks.
