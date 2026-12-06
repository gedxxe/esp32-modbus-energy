# Skill: build and flash

Authoritative guide: [docs/MANUAL.md section 3, Building and flashing](../../docs/MANUAL.md#3-building-and-flashing). This is the agent checklist.

## Toolchain

- pioarduino platform `55.03.311`, Arduino `3.3.11`, ESP-IDF `5.5.x` hybrid build; environment `heltec_v3`.
- `tools/sdk_bootstrap.py` builds the SDK into the shared cache keyed by platformio options. `custom_component_add` pins `espressif/esp-dl@3.3.15` because the registry's 3.3.16 broke `esp-sr`.
- `tools/pio_tls_wrap.py` adds the Mbed TLS `--wrap` linker options when the SDK enables dynamic TLS buffers. Without them HTTPS runs out of heap.
- First-time setup: `python tools/setup-core.py` at the repository root.

## Tool paths on this machine

`pio` is not on PATH. Use `%USERPROFILE%\.platformio\penv\Scripts\pio.exe` (Git Bash: `"$USERPROFILE/.platformio/penv/Scripts/pio.exe"`). The system Python has no pyserial; use `%USERPROFILE%\.platformio\penv\Scripts\python.exe` for `-m serial.tools.list_ports` and capture scripts.

## Build

```sh
"$USERPROFILE/.platformio/penv/Scripts/pio.exe" run -d firmware -e heltec_v3
```

Check first that no other `pio.exe` is running. A build with the private header present produces the provisioned image (contains the device key).

**Flash only a provisioned image.** Build in the owner's checkout (or a worktree with a temporary copy of the header) and check first with `test -f firmware/include/iot_credentials.local.h && git check-ignore -q firmware/include/iot_credentials.local.h || { echo "NOT PROVISIONED"; exit 1; }` (note: `tools/check_iot_provision.py` only runs a self-test and prints PASS even without the header, and the build also succeeds without it, so neither proves the image is provisioned). An image built without `firmware/include/iot_credentials.local.h` boots without the website credentials, so the station stops uploading until it is reflashed.

## Upload (board on USB, normally COM8)

```sh
"$USERPROFILE/.platformio/penv/Scripts/python.exe" -m serial.tools.list_ports -v   # CP2102, VID:PID 10C4:EA60
PYTHONIOENCODING=utf-8 "$USERPROFILE/.platformio/penv/Scripts/pio.exe" run -d firmware -e heltec_v3 -t upload --upload-port COM8
```

Expect "Hash of data verified" for bootloader, partitions, boot_app0 and app, then a hard reset. VS Code users: PlatformIO -> heltec_v3 -> Upload does the same.

## Never

- `-t erase`, `erase-flash`, `write-flash --erase-all`: wipes NVS settings, credentials and archives.
- `-t uploadfs` on a station whose records you need (replaces LittleFS).
- Writing the merged factory image on a commissioned station: its padding crosses NVS (see [MANUAL section 3](../../docs/MANUAL.md#3-building-and-flashing)). Use the normal upload (app and boot regions only).

## Recovery

- Upload stopped mid-write: kill stray esptool/python processes, rerun the same upload once (do not erase).
- Port busy: find and close the program holding the port (Serial Monitor, another capture). Ask before killing VS Code.
- `MissingPackageManifestError` for the framework: an install was interrupted; delete that package folder and rebuild once without interruption.
- `FRAMEWORK_DIR None` in VS Code: the shared framework was replaced by another platform's version; restore Arduino 3.3.11 by building this project once (and keep other projects in their own core directory).
