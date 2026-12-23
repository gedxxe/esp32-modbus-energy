# Firmware guardrails

These add to the shared guardrails in the website repository (`agentic/guardrails.md`).

## Secrets

- `firmware/include/iot_credentials.local.h` holds the per-device IoT bearer. It is git-ignored. Never print, commit or copy it into logs or reports. When a worktree build needs it, copy it from the owner's main checkout after `git check-ignore` confirms it is ignored, and delete the copy when done.
- Images built with that header contain the device key. Do not upload or share them. Local backups under `D:/2026 - Midea Internship/firmware-backups/` contain keys too.
- `/api/status` returns a local UI `token` field; do not repeat it in reports.

## Hardware

- Never erase flash on the station: it wipes NVS settings, credentials and LittleFS archives. Upload writes only the image regions.
- Read serial passively: set `dtr=False` and `rts=False` before opening the port so the board does not reset.
- GPIO47/48 do not work on the station board (proven by loopback). Rev.5 pins: TX GPIO42 -> RS485 DI, RX GPIO40 <- RO, GPIO41 -> DE and /RE with a 10 kOhm pull-down. Strapping pins 0, 3, 45, 46 stay free.

## Build machine

- One PlatformIO build at a time in `%USERPROFILE%\.platformio`. Do not interrupt package installation (a half-extracted framework breaks every later build).
- The SDK is compiled into `%USERPROFILE%\.platformio\midea-sdk-cache\<key>`; changing `custom_sdkconfig`, `custom_component_add` or SDK build flags rebuilds it (about 35 minutes).
- Projects on another `espressif32` platform (the gas flow monitor uses 6.9.0 / Arduino 2.0.17) build in their own core directory, never in the default one.
- Run esptool with `PYTHONIOENCODING=utf-8` when output is redirected on Windows; otherwise the progress bar can crash the upload mid-write.

## Behaviour changes

- TLS, Wi-Fi buffers, upload timing and priorities, pins, LoRa and OLED behaviour change only with a measured reason and owner approval.
- Wire formats shared with the website change on both sides together (see the firmware hand-off in the website `agentic/operations.md`).
