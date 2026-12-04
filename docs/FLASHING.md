# Build and flash

**English** · [Bahasa Indonesia](id/FLASHING.md)

Firmware **4.2.0-rc.10** targets the **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 with 8 MB QIO flash and no PSRAM. The earlier DevKit flash layout extends beyond this board's capacity. Export its archives and record its configuration on the old board before disconnecting it. Commission the new Heltec using the [README](../README.md#3-first-startup-and-meter-scan). The new factory MAC determines its own AP and hostname.

## Build and upload with PlatformIO

For VS Code, install the PlatformIO IDE extension and open this repository’s `firmware` folder as the project. On a new setup, first run `python tools/setup-core.py` in a **computer terminal at the repository root** to prepare the pinned pioarduino Core. Restart VS Code so the extension picks up that Core. If it selects a different Core, disable **Use Builtin PIO Core** in the workspace settings and set **Custom PATH** to the directory containing the pinned `pio` executable (`%USERPROFILE%\.platformio\penv\Scripts` on a default Windows installation). Close any monitor using the CP2102 port, then select **PlatformIO → Project Tasks → heltec_v3 → General → Upload**. Upload builds the firmware and writes the images to the board.

The project pins the pioarduino platform to `55.03.311` with Arduino `3.3.11`. The first build after changing `custom_sdkconfig`, `custom_component_add` or the SDK build flags rebuilds the SDK and can take about 30 minutes. Let each build finish while PlatformIO is installing packages. Build projects that use a different `espressif32` platform in a separate PlatformIO core directory. For example, the standalone UNILAND Gas Flow Monitor uses `espressif32@6.9.0` with Arduino `2.0.17` and stores its packages in `%USERPROFILE%\.platformio-gasflow`. Keep directory overrides scoped to the intended project. A shared packages directory can replace the Energy Station’s framework or upload tool with the other project's version.

For the equivalent workflow outside VS Code, run these commands from the repository-root **computer terminal**.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Use the interpreter printed by the setup script to run `-m platformio` if the PIO command is unavailable. The SDK cache verifies internal Mbed TLS allocation and certificate date, bundle and key-usage settings.

The onboard USB-C connector is routed through CP2102. Use 115200 baud for the log. If entering the bootloader manually, hold USER while tapping RESET, then release USER. For a normal boot keep USER released through reset.

## Release images

| File | Offset | Purpose |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0000 | Complete image for first deployment |
| `energy-station-app.bin` | 0x10000 | App-only image for the matching layout and app0 boot slot |
| `bootloader.bin` | 0x0000 | Bootloader component |
| `partitions.bin` | 0x8000 | Heltec 8 MB partition table |
| `boot_app0.bin` | 0xE000 | Initial app selection |

The [Heltec partition table](../firmware/heltec_8mb.csv) places LittleFS at `0x610000–0x7EFFFF`. For a routine update on this layout, export your archive CSVs and use the PlatformIO `-t upload` command above. It writes the bootloader, partition table, initial app selection and app in separate regions below LittleFS. Leave any **Erase All Flash Before Sketch Upload** option in Arduino IDE set to **Disabled**. Also leave full-chip erase disabled in other flash tools. Avoid PlatformIO `-t erase`, esptool `erase-flash` or `write-flash --erase-all`, and `-t uploadfs` on a station whose records you need.

For a manual routine update, write the app-only image at `0x10000` if the matching Heltec layout already boots app0. Reserve the merged factory image for first deployment. It ends at the end of the app, below LittleFS, but its padding crosses NVS and can erase settings, credentials and saved checkpoints. Keep the [diagnostic sketch](../examples/FortSerialDebug/README.md) on a separate board if using the Arduino IDE's partition table.

### Flash prebuilt components with esptool 5

If PlatformIO Upload is unavailable, use the four component files from the same release. Close the serial monitor and open a **PowerShell computer terminal in the directory containing the `.bin` files** (`output/firmware` inside the extracted release ZIP). Replace `COM5` with the Heltec’s CP2102 port. The example uses the Python interpreter from the default Energy Station Core and checks that it runs esptool 5 before writing. If your esptool 5 installation is in another Python environment, use that interpreter’s path instead.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
$espToolVersion = & $pioPython -m esptool version
if ($LASTEXITCODE -ne 0 -or ($espToolVersion -join ' ') -notmatch 'esptool v5\.') {
    throw 'This command requires esptool 5.'
}

$flashArgs = @(
    '--chip', 'esp32s3', '--port', 'COM5', '--baud', '460800',
    '--before', 'default-reset', '--after', 'hard-reset',
    'write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
    '0x0', 'bootloader.bin', '0x8000', 'partitions.bin',
    '0xe000', 'boot_app0.bin', '0x10000', 'energy-station-app.bin'
)
& $pioPython -m esptool @flashArgs
if ($LASTEXITCODE -ne 0) { throw 'esptool upload failed.' }
```

For an app-only update on the matching layout and boot slot, leave only the `0x10000`, `energy-station-app.bin` pair in `$flashArgs`. When redirecting output to a log, set `PYTHONIOENCODING=utf-8` before invoking esptool so its progress characters can be written on Windows. For example, replace the esptool invocation and exit check above with these lines.

```powershell
$env:PYTHONIOENCODING = 'utf-8'
& $pioPython -m esptool @flashArgs *> flash.log
if ($LASTEXITCODE -ne 0) { throw 'esptool upload failed. See flash.log.' }
```

A full-chip erase leaves LittleFS empty. Releases before 4.2.0-rc.3 reported a failed mount on that empty partition until it was initialized. On the earlier 16 MB DevKit layout, LittleFS began at `0xC90000`. Changing the partition table does not migrate those archives. The supported Heltec update path does not explain repeated mount failures on an existing volume. Collect the upload log and boot storage status and follow [storage recovery](POWER_LOSS.md#dashboard-storage-recovery) before formatting.

## Rebuild a release

Run `npm ci`, `npm run build:web` and `npm run check:web` with Node 24.22.1 after changing dashboard sources. Build the firmware from a clean source tree without the local development IoT credentials header. From the repository-root **computer terminal**, run `python tools/package.py` after the build to generate a ZIP, binaries and a SHA-256 manifest under `output/releases`. The [standalone diagnostic](../examples/FortSerialDebug/README.md) uses the same hardware target and FortMeter library.
