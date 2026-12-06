# Skill: build and flash

Authoritative guide: [docs/MANUAL.md section 3, Building and flashing](../../docs/MANUAL.md#3-building-and-flashing). This is the agent checklist.

## Toolchain

- pioarduino platform `55.03.311`, Arduino `3.3.11`, ESP-IDF `5.5.x` hybrid build; environment `heltec_v3`.
- `tools/sdk_bootstrap.py` builds the SDK into the shared cache keyed by platformio options. `custom_component_add` pins `espressif/esp-dl@3.3.15` because the registry's 3.3.16 broke `esp-sr`.
- `tools/pio_tls_wrap.py` adds the Mbed TLS `--wrap` linker options when the SDK enables dynamic TLS buffers. Without them HTTPS runs out of heap.
- First-time setup: `python tools/setup-core.py` at the repository root.

## Build

```sh
pio run -d firmware -e heltec_v3
```

Check first that no other `pio.exe` is running. A build with the private header present produces the provisioned image (contains the device key).

## Upload (board on USB, normally COM8)

```sh
python -m serial.tools.list_ports -v          # CP2102, VID:PID 10C4:EA60
PYTHONIOENCODING=utf-8 pio run -d firmware -e heltec_v3 -t upload --upload-port COM8
```

Expect "Hash of data verified" for bootloader, partitions, boot_app0 and app, then a hard reset. VS Code users: PlatformIO -> heltec_v3 -> Upload does the same.

## Recovery

- Upload stopped mid-write: kill stray esptool/python processes, rerun the same upload once (do not erase).
- Port busy: find and close the program holding the port (Serial Monitor, another capture). Ask before killing VS Code.
- `MissingPackageManifestError` for the framework: an install was interrupted; delete that package folder and rebuild once without interruption.
- `FRAMEWORK_DIR None` in VS Code: the shared framework was replaced by another platform's version; restore Arduino 3.3.11 by building this project once (and keep other projects in their own core directory).
