# Midea Energy Station operator and engineer manual

**English** · [Bahasa Indonesia](id/MANUAL.md)

<a id="using-the-manual"></a>

## 0. How to use this manual

<p align="center"><img src="assets/badges/firmware.svg" alt="Firmware 4.2.0-rc.13." width="182"></p>
<p align="center"><sub><b>Figure 0.1</b> The badge identifies the current firmware version.</sub></p>


Use the commissioning sequence for a new board. For an installed station, find your task below and check
the active mode before changing settings or comparing readings. Section links use the same anchors in
both editions.

| I want to… | Go to |
| --- | --- |
| Choose a starting point | [How to use this manual](#using-the-manual) |
| Understand the station and data flow | [System overview](#system-overview) |
| Wire a board, meter or peripheral | [Hardware and wiring](#hardware-and-wiring) |
| Build or update an image | [Building and flashing](#building-and-flashing) |
| Update a station that is in service | [Update an installed station](#update-an-installed-station) |
| Start a station and verify its readings | [First commissioning](#first-commissioning) |
| Use the dashboard, OLED and kWh records | [Daily operation](#daily-operation) |
| Configure gas readings, hourly records or alarms | [Gas turbine flow meter](#gas-flow-operation) |
| Recover Wi-Fi, set up PEAP or provision HTTPS | [Networking and website connection](#networking) |
| Pair a radio or commission Adaptive-LoRa | [Onboard LoRa](#lora) |
| Recover archives after a power or storage fault | [Data integrity and recovery](#data-integrity) |
| Investigate Modbus faults or a restart | [Diagnostics and troubleshooting](#diagnostics-and-troubleshooting) |
| Look up a term or a figure | [Appendix](#appendix) |

<a id="system-overview"></a>

## 1. System overview

<p align="center"><img src="assets/system-overview.svg" alt="Meter and RS485 transceiver connected to a dual-core Heltec station, local dashboard, website, LoRa gateway and DS3231." width="920"></p>
<p align="center"><sub><b>Figure 1.1</b> A single Modbus RTU master reads the selected meter and serves local and provisioned delivery paths.</sub></p>

<p align="center"><img src="assets/architecture.svg" alt="Two ESP32 task panels connected by command and snapshot queues." width="920"></p>
<p align="center"><sub><b>Figure 1.2</b> The UI and acquisition tasks exchange commands and snapshots through RTOS queues.</sub></p>


Firmware **4.2.0-rc.13** runs on the Heltec WiFi LoRa 32 V3.4, an ESP32-S3FN8 with 8 MB flash, internal
RAM, onboard OLED and high-band SX1262. One station is the sole Modbus RTU master on its RS485 bus and
operates one configured meter at a time. Power profiles cover Fort, Acrel ADL400, Habuer, Acrel
ACR10R-DxxTE, Acrel APM800/801/810 and Schneider PM5100. Gas mode reads a turbine meter and uses its
standard-volume totalizer for hourly records.

Core 1 owns UART1, saved settings, the external RTC bus and the recording state. It validates the meter
reply before making a reading available. Core 0 runs the dashboard, Wi-Fi, HTTPS, OLED, buzzer, LED and
the selected radio service. The cores exchange copies through queues and lock shared resources.
Acquisition uses UTC and the local record dates use WIB. A valid sample may feed the display
immediately, while a scheduled record must meet its own time window and storage checks.

Local recording runs with the browser and router offline while the station has power, a usable clock and
storage. Website delivery needs a private station-specific build and Wi-Fi. The radio sends through a
separate compatible gateway when enabled. A displayed sample, an authenticated connection, a verified
flash record and an acknowledged delivery each answer a different commissioning question.

The [engineering design reference](REFERENCE.md#design-decisions-and-limitations) describes the
acquisition and scheduling constraints. Use the [validation record](VALIDATION.md) for field evidence
and the [release history](../CHANGELOG.md) to identify changes between builds.

<a id="hardware-and-wiring"></a>

## 2. Hardware and wiring

<p align="center"><img src="assets/wiring-overview.svg" alt="Logical Rev.5 wiring with supply, ground, RTC I²C, tied DE and /RE, Fort bus terminals and buzzer." width="920"></p>
<p align="center"><sub><b>Figure 2.1</b> The installed manual-direction wiring joins the Fort 58/A and 59/B terminals, external RTC and passive buzzer to the station.</sub></p>


<a id="rev-5-wiring"></a>

### Rev.5 wiring, terminals and RTC checks

<p align="center"><img src="assets/rs485-auto.svg" alt="Alternate 3.3 V serial module with crossed TX and RX and an unused direction pin." width="920"></p>
<p align="center"><sub><b>Figure 2.2</b> A supported automatic-direction module crosses TXD and RXD and leaves the external direction GPIO disconnected.</sub></p>


Power the perfboard over USB or from isolated 5 V DC. Keep 220 VAC off the perfboard and leave the
unrouted HLK area unenergized. Use the Heltec as the sole master on the RS485 bus.

Read the pad table from the component side with USB on the right. JP3 numbering comes from the Heltec
V3.2 reference schematic. Pad coordinates follow the owner's Rev.5 perfboard drawing, with rows A to AA
and columns 1 to 22. Verify them against the V3.4 board before soldering. When rewiring a Rev.3 board,
disconnect the old GPIO47 and GPIO48 leads. The diagram is a logical wiring view. Repeated 3V3 and GND
labels identify shared nets. Check the module labels before soldering.

| Heltec signal | Module signal | Rev.5 pads |
| --- | --- | --- |
| GPIO42 UART1 TX (JP3.7) | RS485 DI | J16 → K1 |
| GPIO40 UART1 RX (JP3.9) | RS485 RO | J14 ← K4 |
| GPIO41 direction (JP3.8) | RS485 DE and /RE tied | J15 → K2/K3 |
| GPIO6 I²C SDA (JP3.17) | DS3231 SDA | J6 ↔ P13 |
| GPIO7 I²C SCL (JP3.18) | DS3231 SCL | J5 → Q13 |
| GPIO5 PWM (JP3.16) | Passive buzzer module I/O | J7 → W13 |
| 3V3 | RS485, DS3231 and buzzer VCC | J21 → AA4, O13, X13 |
| GND | RS485, DS3231 and buzzer GND | J22 → AA1, N13, V13 |
| Optional isolated 5 V DC input | Heltec 5V and GND | A21 and A22 |

Fit a 10 kΩ pull-down from GPIO41 (DE and /RE) to GND. It keeps the transceiver receiving while the
ESP32-S3 resets, before the firmware drives the pin LOW. GPIO40 to GPIO42 are the ESP32-S3 pad-JTAG
pins. They work as GPIO while JTAG uses native USB, which is the default. GPIO47 and GPIO48 failed level
and UART loopback tests on the station board and must stay unused.

Use the confirmed 3.3 V-compatible RS485 transceiver and a three-pin passive buzzer module with its own
input stage. GPIO5 plays a short startup melody and an intermittent two-tone alarm. An active buzzer may
click on and off at its own pitch. The firmware cannot detect the module type. The installed module is
low-level triggered: it sounds while its input is LOW. On Rev.5 the firmware drives GPIO5 HIGH as the
first step of `setup()` and uses an inverted PWM output, so silence is a steady HIGH and a tone is a
square wave. Between reset and that first step the pin floats for a fraction of a second. If the module
chirps during reset or flashing, fit a 10 kΩ pull-up from the module input to 3V3. The DS3231 uses
address 0x68 and stores UTC. Leave SQW and 32K open. Use an isolated DC supply or USB power. Keep the
perfboard's unrouted HLK area unenergized.

At the Fort meter, connect A to terminal **58/A** and B to **59/B**. Leave **70/COM** out of the RS485
circuit. It is the switch-input common. For other meters use the
[terminal references](REFERENCE.md#meter-profiles).

An `rtc_not_responding` status means the DS3231 did not acknowledge its address (0x68). Check for 3.3 V
at VCC, a shared GND, SDA on GPIO6, SCL on GPIO7 and the module's pull-up resistors.
`i2c_bus_unavailable` indicates that the station could not start the RTC bus. `i2c_read_failed`
indicates that the module acknowledged the probe and the register read failed. After a failure the
station waits 5, 10, 20, 40, 80, 160 and then 300 seconds between attempts. A successful read restores
normal polling. The station can record using a fresh network time sync while the RTC is unavailable.
Scheduled recording pauses if neither clock is usable.

For the gas turbine meter, use the same Rev.5 circuit and match A to A and B to B.
[Flow meter guide](#gas-flow-operation)

The manual driver allows 100 µs before TX and 100 µs after it switches back to RX, with a UART flush
before releasing the line. For an [automatic transceiver](assets/rs485-auto.svg), select Automatic.
Connect the module's TTL input to GPIO42 and TTL output to GPIO40. Leave GPIO41 disconnected.

The internal display uses GPIO17 SDA, GPIO18 SCL, GPIO21 reset and GPIO36 to enable Vext. The onboard
USER button is GPIO0. Press it after reset for UI or storage actions because its level at reset selects
the boot mode. GPIO35 drives the onboard Wi-Fi status LED. See the
[manufacturer schematic](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf)
and [onboard LoRa connections](#raw-lora-and-antenna).

<a id="wiring-netlists"></a>

### Wiring netlists and component checks

The pin assignments were verified against
[HeltecBoardPins.h](../firmware/lib/FortMeter/src/HeltecBoardPins.h), which the application and
standalone sketch share. GPIO47 and GPIO48 belong to the VDD_SPI domain. The
[validation record](VALIDATION.md#rev5-wiring-for-420-rc9) documents the failed tests and the tests on
the replacement pins. Tie DE and /RE at the module so GPIO41 HIGH enables TX and LOW restores RX. If
using a discrete transistor stage, verify the base, collector and emitter locations for the exact part
and package before soldering.

| Drawing or netlist | Use |
| --- | --- |
| [Rev.5 netlist](wiring-netlist.csv) | Check shared 3V3 and GND, UART direction, the RTC and the buzzer against the wiring overview. |
| [Automatic-direction drawing](assets/rs485-auto.svg) | Check the optional wiring for a module that controls direction by itself. |
| [Acrel ADL400 drawing](assets/wiring-acrel-adl400.svg) and [netlist](wiring-acrel-adl400.csv) | Confirm the terminal labels against the installed meter. |
| [Habuer drawing](assets/wiring-habuer.svg) and [netlist](wiring-habuer.csv) | Follow the A/B labels on the installed meter. |
| [Onboard LoRa netlist](wiring-lora.csv) | Identify the radio's reserved onboard connections. |

The [scanned Fort manual](../Fort%20Power%20Meter_User%20Manual_compressed.pdf) is the primary terminal
reference for Fort. For other models, open the applicable
[profile reference](REFERENCE.md#meter-profiles) before connecting A/B.

<a id="building-and-flashing"></a>

## 3. Building and flashing

<p align="center"><img src="assets/build-pipeline.svg" alt="Core and platform versions, SDK cache and asset checks, and four flash component offsets." width="920"></p>
<p align="center"><sub><b>Figure 3.1</b> The pinned toolchain reuses a matching SDK cache and produces images for the listed flash offsets.</sub></p>


<a id="compatible-target"></a>

### Compatible target and migration

Firmware **4.2.0-rc.13** targets the **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 with 8 MB QIO flash and
no PSRAM. The earlier DevKit flash layout extends beyond this board's capacity. Export its archives and
record its configuration on the old board before disconnecting it. Commission the new Heltec using the
[first startup](#first-startup). The new factory MAC determines its own AP and hostname.

<a id="build-and-upload-with-platformio"></a>

### Build and upload with PlatformIO

For VS Code, install the PlatformIO IDE extension and open this repository’s `firmware` folder as the
project. On a new setup, first run `python tools/setup-core.py` in a
**computer terminal at the repository root** to prepare the pinned pioarduino Core. Restart VS Code so
the extension picks up that Core. If it selects a different Core, disable **Use Builtin PIO Core** in
the workspace settings and set **Custom PATH** to the directory containing the pinned `pio` executable
(`%USERPROFILE%\.platformio\penv\Scripts` on a default Windows installation). Close any monitor using
the CP2102 port, then select **PlatformIO → Project Tasks → heltec_v3 → General → Upload**. Upload
builds the firmware and writes the images to the board.

The project pins the pioarduino platform to `55.03.311` with Arduino `3.3.11`. The first build after
changing `custom_sdkconfig`, `custom_component_add` or the SDK build flags rebuilds the SDK and can take
about 30 minutes. Let each build finish while PlatformIO is installing packages. Build projects that use
a different `espressif32` platform in a separate PlatformIO core directory. For example, the standalone
UNILAND Gas Flow Monitor uses `espressif32@6.9.0` with Arduino `2.0.17` and stores its packages in
`%USERPROFILE%\.platformio-gasflow`. Keep directory overrides scoped to the intended project. A shared
packages directory can replace the Energy Station’s framework or upload tool with the other project's
version.

`setup-core.py` refuses to replace a different PlatformIO Core. If the current directory already
contains another Core such as 6.2.0, set `PLATFORMIO_CORE_DIR` to a separate directory for Energy Station,
rerun the script from the repository root, then point VS Code to that Core.

For the equivalent workflow outside VS Code, run these commands from the repository-root **computer terminal**.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Use the interpreter printed by the setup script to run `-m platformio` if the PIO command is
unavailable. The SDK cache verifies internal Mbed TLS allocation and certificate date, bundle and
key-usage settings.

The onboard USB-C connector is routed through CP2102. Use 115200 baud for the log. If entering the
bootloader manually, hold USER while tapping RESET, then release USER. For a normal boot keep USER
released through reset.

<a id="sdk-cache-and-windows"></a>

### SDK cache and Windows recovery

The first build compiles the SDK and fetches its pinned components in addition to building the
application. A successful run prints
**PASS: verified Heltec SDK cache, certificate date checks and internal TLS allocator**. The cache is
under `midea-sdk-cache` within the PlatformIO Core directory. Its path must have no spaces. Subsequent
builds reuse the cache while the build options and installed SDK hashes still match. A change to the
platform, board, SDK options, component list, build flags, variant or flash configuration selects a
different cache key. Missing cached configuration or a changed global SDK package also invalidates
verification. The [SDK bootstrap script](../tools/sdk_bootstrap.py) shows the inputs and checks.

If Windows reports **Error removing framework libs**, close VS Code and any serial monitors and let
antivirus scanning release locks on the PlatformIO framework directory. Open a fresh computer terminal
with the intended Core selected and rerun the build. Keep projects pinned to different platforms in
separate Core directories so they cannot replace each other's framework packages.

For an upload redirected to a file on Windows, set `$env:PYTHONUTF8 = '1'` in the PowerShell computer
terminal before invoking PlatformIO or esptool. `$env:PYTHONIOENCODING = 'utf-8'` explicitly sets the
console stream encoding as shown in the component flash example.

<a id="release-images"></a>

### Release images

| File | Offset | Purpose |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0000 | Complete image for first deployment |
| `energy-station-app.bin` | 0x10000 | App-only image for the matching layout and app0 boot slot |
| `bootloader.bin` | 0x0000 | Bootloader component |
| `partitions.bin` | 0x8000 | Heltec 8 MB partition table |
| `boot_app0.bin` | 0xE000 | Initial app selection |

The [Heltec partition table](../firmware/heltec_8mb.csv) places LittleFS at `0x610000` to `0x7EFFFF`. For a
routine update on this layout, export your archive CSVs and use the PlatformIO `-t upload` command
above. It writes the bootloader, partition table, initial app selection and app in separate regions
below LittleFS. Leave any **Erase All Flash Before Sketch Upload** option in Arduino IDE set to
**Disabled**. Also leave full-chip erase disabled in other flash tools. Avoid PlatformIO `-t erase`,
esptool `erase-flash` or `write-flash --erase-all`, and `-t uploadfs` on a station whose records you
need.

For a manual routine update, write the app-only image at `0x10000` if the matching Heltec layout already
boots app0. Reserve the merged factory image for first deployment. It ends at the end of the app, below
LittleFS, but its padding crosses NVS and can erase settings, credentials and saved checkpoints. Keep
the [diagnostic sketch](#install-fortserialdebug) on a separate board if using the Arduino IDE's
partition table.

<a id="flash-prebuilt-components-with-esptool-5"></a>

#### Flash prebuilt components with esptool 5

The command below writes four files and does not fit a station in service. For that case follow
[Update an installed station](#update-an-installed-station).

If PlatformIO Upload is unavailable, use the four component files from the same release. Close the
serial monitor and open a **PowerShell computer terminal in the directory containing the `.bin` files**
(`output/firmware` inside the extracted release ZIP). Replace `COM5` with the Heltec’s CP2102 port. The
example uses the Python interpreter from the default Energy Station Core and checks that it runs esptool
5 before writing. If your esptool 5 installation is in another Python environment, use that
interpreter’s path instead.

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

For an app-only update on the matching layout and boot slot, leave only the `0x10000`,
`energy-station-app.bin` pair in `$flashArgs`. When redirecting output to a log, set
`PYTHONIOENCODING=utf-8` before invoking esptool so its progress characters can be written on Windows.
For example, replace the esptool invocation and exit check above with these lines.

```powershell
$env:PYTHONIOENCODING = 'utf-8'
& $pioPython -m esptool @flashArgs *> flash.log
if ($LASTEXITCODE -ne 0) { throw 'esptool upload failed. See flash.log.' }
```

A full-chip erase leaves LittleFS empty. Releases before 4.2.0-rc.3 reported a failed mount on that
empty partition until it was initialized. On the earlier 16 MB DevKit layout, LittleFS began at
`0xC90000`. Changing the partition table does not migrate those archives. The supported Heltec update
path does not explain repeated mount failures on an existing volume. Collect the upload log and boot
storage status and follow [storage recovery](#dashboard-storage-recovery) before formatting.

<a id="update-an-installed-station"></a>

### Update an installed station

An installed station holds records, settings and the only wiring that fits it. Work in this order and stop
at the first step that fails. Take esptool 5, the CP2102 driver, the new image, the old image, the
endpoint URL and the root CA file with you, because the site may have no internet.

Do not flash or restart around a full hour on a gas station, or around a scheduled checkpoint on a power
station. A reading missed at that time cannot be taken later. Start soon after a record is saved.

1. **Version and wires.** Read `[Boot] Energy Station ...` in the Arduino IDE Serial Monitor OUTPUT at 115200 baud. Then look at the RS485 wires. Since 4.2.0-rc.9 the station uses GPIO40 for RO, GPIO42 for DI and GPIO41 for DE and /RE, with a 10 kΩ pull-down on GPIO41. Before, it used GPIO48, GPIO47 and GPIO4. A board with the old wires loses the meter after the update. Rewire it to [Rev.5](#rev-5-wiring) in the same visit, or do not update it.
2. **Status and CSV.** Join the station's own access point. Write down `iot.lastAckDay`, `iot.lastAckSlot` and, if present, `iot.trendQueued` from `/api/status`. Download the archive CSVs. Close the page.
3. **Old image.** Close the Serial Monitor. Read the old content from the board with the first command below. It also holds the records and settings, and the station does not record while it runs. The file contains the device key and the Wi-Fi password, so keep it private.
4. **New image.** Write only the application at `0x10000` with the second command.
5. **Boot log.** Look for `[Storage] LittleFS mount=OK`. A station with a private endpoint must also show `[IoT] website endpoint set over USB, trust=private CA`.
6. **Meter and clock.** The live value and the total on the OLED must be plausible, and the time must be right.
7. **Wi-Fi.** The OLED network page must show an address of the site network. If PEAP reports a changed server certificate, [approve it](#trust-the-first-server-certificate) through the station's access point.
8. **Endpoint, if needed.** Builds before 20 December 2026, including rc.7 and the released rc.12, cannot store an endpoint. After such a build, or if the line of step 5 is missing or says that the endpoint is invalid, enter it again as described in [Private website endpoint over USB](#private-website-endpoint). `website-probe` must report `http=405`.
9. **First checks.** Run checks 1 to 7 of the [board checklist](../agentic/workflows/board-checklist.md). The right card on the website must become Connected.
10. **One full hour.** Stay until the console shows `saved UTC hour` and the website card shows that hour. On a power station, wait for the next scheduled checkpoint.

Run both commands in a **PowerShell computer terminal**. Replace `COM5` and the file names.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 read-flash 0 0x800000 old-full.bin
```

```powershell
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 station-private-app.bin
```

**Use the private image of this station.** The device ID and key are compiled into it, so every station
needs its own file. Label the files, because the console does not print the device ID. The released
`energy-station-app.bin` has no private header, and a station that runs it stops uploading to the website.

**Do not use the four-file command, the factory image or any erase option here.** The factory image and
an erase destroy saved settings.

**Do not press USER while the station starts.** If the OLED shows `Storage not ready` and
`Hold USER for 5 sec`, do not hold the button and do not select Format in the dashboard. Both erase the
stored records. Put the old image back and follow [storage recovery](#dashboard-storage-recovery).

To go back, write the old application to `0x10000`. If you only have the full copy, read the application
from the board before step 4 with `read-flash 0x10000 0x300000 old-app.bin`. Going back to a build before
rc.9 also needs the old wires.

<a id="rebuild-a-release"></a>

### Rebuild a release

Run `npm ci`, `npm run build:web` and `npm run check:web` with Node 24.22.1 after changing dashboard
sources. Build the firmware from a clean source tree without the local development IoT credentials
header. From the repository-root **computer terminal**, run `python tools/package.py` after the build to
generate a ZIP, binaries and a SHA-256 manifest under `output/releases`. The
[standalone diagnostic](#install-fortserialdebug) uses the same hardware target and FortMeter library.

<a id="build-dependencies"></a>

### Pinned build dependencies and licenses

The pinned build uses pioarduino 55.03.311, PlatformIO Core 6.1.19, Arduino ESP32 3.3.11 and ESP-IDF
5.5.5, with the ESP-IDF component espressif/esp-dl pinned to 3.3.15 because 3.3.16 breaks clean SDK
builds. Dependencies are ModbusMaster 2.0.1 + fort.1, Adafruit SSD1306 2.5.13, GFX 1.11.11, BusIO
1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, RadioLib 7.8.1 and
[Adaptive-LoRa (vendored, GPL-3.0-only, c95ee94)](#adaptive-lora).

[Architecture](REFERENCE.md#design-decisions-and-limitations) · [OLED and USER](#oled-and-user-button) ·
[Gateway protocol](REFERENCE.md#lora-wire-protocol) · [Standalone diagnostic](#install-fortserialdebug)
· [Release history](../CHANGELOG.md)

Original project code is GPL-3.0-only. See [LICENSE](../LICENSE) and [third-party notices](../NOTICE).

<a id="first-commissioning"></a>

## 4. First commissioning

<p align="center"><img src="assets/boot-flow.svg" alt="Six startup steps covering OLED, storage, the AP and the two task loops." width="920"></p>
<p align="center"><sub><b>Figure 4.1</b> Startup holds the OLED artwork, checks storage, starts the AP and launches acquisition.</sub></p>

<p align="center"><img src="assets/oled-boot.svg" alt="Monochrome station splash as rendered from the firmware bitmap." width="920"></p>
<p align="center"><sub><b>Figure 4.2</b> The representative rendering reproduces the 128-by-64 logical splash bitmap before loading.</sub></p>


<a id="first-startup"></a>

### First startup and meter settings

1. Join **Midea Engineering-XXXXXXXXXXXX** with **betahdijre12345**, then open **http://192.168.4.1**. The suffix is the board's factory Device ID. Use **EN / ID** in the dashboard header to change the language.
2. Under **Meter setup → Meter mode**, choose the meter type and save. For **Power meter**, select the actual model, enter the meter's address and serial format, select **Manual direction** for Rev.5 and save the connection. A new unit needs an explicit save. ACR and APM also need a verified saved-device binding. [Power meter profiles](REFERENCE.md#meter-profiles) · [Discovery and binding](#meter-discovery)
3. For **Gas turbine flow meter**, enter its ID, baud rate and polling interval. Save the settings and compare the live flow and total with the meter display. Set the dial range and enable only the alarms needed for the installation. [Flow meter setup](#select-and-read-the-meter)
4. Confirm the time and storage status before relying on scheduled records. If the archive cannot mount, use the dashboard to retry the mount and restart. Formatting erases LittleFS archives. The dashboard requires typed confirmation after a failed mount probe or a `no_superblock` boot classification. There is also a physical confirmation procedure. [Storage recovery](#dashboard-storage-recovery)
5. If the station restarts unexpectedly, open **Device** and read the reset reason. A stored crash record shows the faulting task and backtrace, and the core dump can be downloaded from the station access point. [Crash diagnosis](#crash-diagnosis)

The standard build uses the full factory-MAC Device ID suffix. The legacy SSID Midea Engineering AP is
available only when the corresponding build option is deliberately selected. To recover access after
changing Wi-Fi, use the active IP shown under WI-FI / LORA on the OLED.

<a id="commissioning-evidence"></a>

### Commissioning evidence for the installed model

Start with the actual model and serial settings. For Fort, use the Rev.5 manual transceiver with GPIO41
direction. Verify that the standalone ModbusMaster sketch reads the installed meter and record its
results. [Power meter profiles](REFERENCE.md#meter-profiles) · [Gas flow setup](#gas-flow-operation)

<a id="bench-checks"></a>

### Bench checks

Boot the Heltec without a serial monitor, join its AP and confirm the firmware and target in the
dashboard footer. Test the onboard OLED, USER button and passive buzzer. If the archive fails to mount,
start with the dashboard recovery sequence in [storage recovery](#storage-after-a-power-cut).

With A/B disconnected, run a bounded diagnostic and retain its output. RX with the meter disconnected is
local activity. For a UART-only loopback on Rev.5, remove the module TTL leads and temporarily join TX
GPIO42 to RX GPIO40. The expected result is an exact TX echo, which the validator rejects. Remove the
jumper and reconnect the module before testing the meter.

<a id="fort-connection-and-scaling"></a>

### Fort connection and scaling

Follow [Rev.5 wiring](#rev-5-wiring), then match ID, baud and parity with CONi. Use the web
**Command input + Run command** for each command in the table. Keep the resulting **OUTPUT**, including
raw TX/RX and the 0x00 result from the 0x0058 probe. Copy that output to the support chat if needed.

| Command | What to compare |
| --- | --- |
| `status`, then `intermediate` | Saved format, direction, and the intermediate probe output |
| `reg 0042 2`, `reg 006A 2`, `reg 0080 1` | Voltage, power, and frequency on the corresponding display pages |
| `reg 0082 2` | Secondary import counter, with PT numerator, PT denominator and CT checked separately |
| `primary` | Candidate float orders against the physical reading |

A CRC-valid exception confirms protocol contact. Data and scaling acceptance require a valid register
response and comparison with the meter.

<a id="choosing-a-power-profile"></a>

### Choose the production power profile

Compare the selected profile with the correct page of the meter display. A ratio-adjusted secondary
counter and a meter-reported total use different conversions. The reference gives the supported maps,
scaling and revision constraints.

| Profile | What to verify at the panel |
| --- | --- |
| [Fort](REFERENCE.md#fort) | Match CONi and compare the secondary counter and ratios with the corresponding Fort display. |
| [Acrel ADL400](REFERENCE.md#acrel-adl400) | Select the current ADL400 profile and compare total kWh. Historical forward-only records keep their original basis. |
| [Acrel ACR and APM](REFERENCE.md#acrel-acr-and-apm) | Make a verified named-device binding and compare the candidate measurement with the physical display. |
| [Habuer](REFERENCE.md#habuer) | Check each required independent read and compare the meter-reported totals. |
| [Schneider PM5100](REFERENCE.md#schneider-pm5100) | Compare Delivered + Received active kWh for new captures. Historical Delivered-only data keeps its original basis. |

<a id="scan-checks"></a>

### Scan checks

Test a known ID at the saved format before expanding the range. A result should require two valid
transactions, remain unapplied until selected and preserve direction when saved. Cancellation must
interrupt a receive wait and restore the saved connection. Keep the output for invalid ID/CRC/timeout
cases without interpreting those counters as component-presence sensors.

<a id="scheduled-intervals-and-recovery"></a>

### Scheduled intervals and recovery checks

Set phone time after verifying its date/timezone, then compare the displayed WIB clock with the RTC and
a restart. Check a complete morning/evening boundary, a deliberately interrupted interval and preserved
completed rows. Invalid time, changed CT/PT, gaps and counter reset must not create complete
consumption. Verify CSV exports and backup-preserving recovery after a deliberate, recorded power-cut
test.

<a id="checkpoint-acceptance"></a>

### Checkpoint acceptance

Before field acceptance, verify the RTC date and WIB time against the meter/operator reference. Keep the
logger powered through a real scheduled checkpoint with the phone disconnected and router unavailable,
then reconnect later and compare the saved cumulative reading, actual timestamp and CSV with the meter
observation. Verify all ten configured schedule entries through the native clock-injection tests rather
than changing an installed production clock to fabricate earlier records.

After exporting a test day's records, perform a planned power-cycle test and verify that the saved row
remains unchanged. An unavailable meter through the complete five-second admission window must yield
Missed, not a value taken later. Confirm that a new-day archive and an older-day download remain
readable, that both OLED capture pages show the record date, and that storage failure is visible without
overwriting an unarchived earlier day. These physical checks complement the native CRC/fault tests and
browser mock checks.

<a id="acceptance-record"></a>

### Acceptance record

Retain firmware version/commit, physical module and wiring mode, meter menu values, raw words, display
comparisons, RTC checks, interval/CSV samples and observed heap/stack headroom. The core monitor is a
tick-sampling aid rather than an instruction profiler, and multi-client AP latency still needs an
on-target run. [VALIDATION](VALIDATION.md) distinguishes these checks from local compiler/native/browser
results.

From the web Wi-Fi panel, verify AP-only, client and combined modes with a known 2.4 GHz network. Record
the DHCP address, the 15-second client-mode AP grace and fallback when the router is removed. Check
password retention, a rejected invalid credential, recovery after reboot and a router subnet that
overlaps 192.168.4.0/24. Confirm UART polling continues during reconnect attempts, then return to the
intended deployment mode.

In combined mode, repeat the test with a router on a different channel from the station's initial AP
channel 6. Note whether phones follow the channel change or need to rejoin. Connect four AP clients,
then try joining from a fifth before freeing a slot. Check that a phone can reach the local dashboard
after accepting the no-internet prompt. If a reset occurs during Wi-Fi traffic, record the boot reset
reason and check the station's supply at the board during the test. The firmware uses the SDK's default
Wi-Fi transmit power. [Dashboard connection and recovery](#reach-the-application)

Set the OLED screensaver to ten seconds and wait for the animation. Hold USER beyond 900 ms to wake it
and verify that mute and navigation stay unchanged. Release USER and press again to check normal
control. Check orientation, timeout persistence after reboot and disabled playback. Check dashboard
access and acquisition during a full animation loop.

<a id="verify-the-integrated-installation"></a>

### Verify the integrated installation

Check the firmware in the footer. Compare the accepted reading with the physical meter, exercise
Stop/Resume during a timeout, then verify exports and the desired Wi-Fi mode. For client mode, test AP
recovery after the router drops. Record field results alongside the separate software evidence.
[Verification record](VALIDATION.md)

<a id="daily-operation"></a>

## 5. Daily operation

<p align="center"><img src="assets/checkpoint-schedule.svg" alt="24-hour WIB timeline with five morning and five evening cumulative-kWh targets." width="920"></p>
<p align="center"><sub><b>Figure 5.1</b> Ten WIB checkpoints admit accepted reads within five seconds of their scheduled targets.</sub></p>


Use Overview for live readings and the dated checkpoint or hourly panels for stored records. A live
value can be valid even when the corresponding scheduled window was missed.

<a id="dashboard-pages"></a>

### Dashboard pages and live readings

Connect to the station's AP for first setup. For a station already on Wi-Fi, use the client IP on its
OLED **WI-FI / LORA** page. Select **EN** or **ID** in the header. [First startup](#first-startup)

| Page | What to use it for |
| --- | --- |
| **Overview** | Read live values and history. Power mode shows cumulative energy, supported current and power or power factor. Gas mode shows the dial, totalizer, pressure, temperature and hourly consumption. |
| **Meter setup** | Set the meter mode and serial link, scan a known address, or open diagnostics and raw trace. |
| **Device & records** | Check the clock, Wi-Fi, OLED, LoRa and device health, or download available archives. |

The header reports the station connection and meter status. The Overview shows register values and plays
observed RS485 requests and replies as they arrive. A dash indicates an unavailable reading.

Read the sample age before comparing values. In power mode, open **Meter details** to see registers and
ratios. The rolling counter displays accepted kWh with three locale-aware decimals and shows a
placeholder when unavailable.

Open Device & records → Wi-Fi connection to find the active IP. Open Meter setup for raw reads, scans
and saved-device binding. RS485 activity shows the observed traffic. For website delivery, use the
private build procedure in chapter 7.

<a id="oled-and-user-button"></a>

### OLED, status LED and USER button

<p align="center"><img src="assets/oled-pages.svg" alt="Six simulated monochrome OLED panels with startup and five power-mode pages." width="920"></p>
<p align="center"><sub><b>Figure 5.2</b> Representative power-mode screens show loading, live data, checkpoints, connections and diagnostics.</sub></p>

<p align="center"><img src="assets/oled-screensaver.svg" alt="Monochrome idle-animation frames 0, 250 and 500." width="920"></p>
<p align="center"><sub><b>Figure 5.3</b> Three representative frames show the idle artwork decoded from the firmware animation data.</sub></p>


Tap **USER** to cycle pages. In power mode, the pages show energy, morning captures, evening captures,
Wi-Fi/LoRa and diagnostics. In gas mode, the first two pages show standard flow and 24 hourly
consumption bars.

Hold USER for about one second on a power capture page to browse its slots. On other pages this toggles
alarm mute. If the screen is idle, the first press only wakes it and returns to the first page. Set the
idle timeout in **Device & records**.

Open the **WI-FI / LORA** page to read AP and station IPs and see whether LoRa is off, initializing,
waiting for an authenticated ACK, or paired. Use the browser dashboard to change connection settings.
The GPIO35 LED lights while an AP or station connection is available.

At startup the OLED holds the splash for three seconds before showing progress. Wi-Fi and acquisition
start even if the OLED is absent. The 128 × 64 display and the DS3231 use separate I²C controllers. Use
`OLED_ROTATE_180` to rotate the display. [Board configuration](../firmware/include/board.h)

The screensaver defaults to 60 seconds. Supported timeouts are 10 to 3600 seconds, with zero disabling
playback. The splash bitmap is rendered LSB-first from the repository assets. See the
[OLED asset attribution](../NOTICE).

<a id="clock"></a>

### Clock

<p align="center"><img src="assets/clock-source.svg" alt="DS3231, fresh SNTP and unavailable choices, with one guarded repair per boot and continuity break conditions." width="920"></p>
<p align="center"><sub><b>Figure 5.4</b> A valid DS3231 takes priority over fresh SNTP holdover, and guarded repair protects previously recorded days.</sub></p>


Verify the displayed WIB time before relying on scheduled captures. The browser displays time from the
station's UTC reference and refreshes that reference every five minutes or after a clock revision or
reconnect. **Sync RTC from this browser** is an explicit action. Use a browser with correct time and
avoid the capture window. [Checkpoint timing](#what-the-device-saves)

For recording, the station prefers the DS3231. A network sync less than six hours old supplies the
active clock if the RTC is unavailable. NTP can repair a present, invalid RTC once per boot if the
correction passes the protected-day checks.

<a id="buzzer"></a>

### Buzzer

Use **Mute alarm** in **Device & records** to silence the sound. Alarm states remain visible in the
dashboard and OLED. The [OLED guide](#oled-and-user-button) explains the USER button shortcut.

**Startup sound** in the same panel controls the brief melody at the next boot and defaults to on. The
alarm uses two intermittent tones. The dashboard mute control and the existing USER long press still
silence that alarm.

<a id="retrieve-scheduled-meter-readings"></a>

### Retrieve scheduled meter readings

In **Scheduled kWh checkpoints**, check the WIB date, choose the shift and download the CSV. Open
**Previous checkpoint days** for older records. Show differences adds a column for comparable adjacent
readings. The morning schedule runs every half hour from 06:00 through 08:00. The evening schedule runs
from 17:00 through 19:00. [Capture rules and storage](#what-the-device-saves)

In gas mode, select **24 hours** or **48 hours** under **Hourly consumption**. A zero bar is a valid
zero. A gap means the required totalizers could not be paired.
[Gas hourly records](#hourly-records-and-alarms)

<a id="what-the-device-saves"></a>

### What the device saves

Checkpoints store the cumulative kWh shown by the selected meter profile at specific times. If 07:00
records 128,400.000 kWh and 07:30 records 128,408.000 kWh, the two original readings remain available at
09:20. The optional difference is 8.000 kWh.

The ESP32 stores these records. It does not add memory to the Fort or write registers in the meter. The
logger must remain powered, with a valid DS3231 clock or a fresh NTP sync and accepted meter readings,
when the checkpoint occurs. Router coverage, a connected phone and an open web page are not required for
recording.

<a id="daily-schedule"></a>

### Daily schedule

All schedule labels and archive dates use WIB, UTC+7. The DS3231 stores UTC.

| Morning | Evening |
| --- | --- |
| 06:00 | 17:00 |
| 06:30 | 17:30 |
| 07:00 | 18:00 |
| 07:30 | 18:30 |
| 08:00 | 19:00 |

The schedule is defined in `CAPTURE_MINUTES` in
[checkpoint_log.h](../firmware/include/checkpoint_log.h). It has a separate record schema from the
earlier nine interval windows. This release does not convert old interpolated interval boundaries into
raw checkpoints. The new checkpoint series starts when the upgraded firmware runs, so a checkpoint that
already passed before installation cannot be reconstructed.

<a id="collect-readings-after-the-scheduled-time"></a>

### Collect readings after the scheduled time

1. Connect the phone to **Midea Engineering-XXXXXXXXXXXX**, password **betahdijre12345**, and open **http://192.168.4.1**. In client or combined mode, the device's current local address also works.
2. Open **Overview → Scheduled kWh checkpoints** and verify the displayed record date. Choose Morning or Evening to view its five rows. The meter-reading column contains cumulative kWh, and Read at shows the actual response time in WIB.
3. Choose **Download checkpoints CSV** to save the displayed day. To collect an earlier day, expand **Previous checkpoint days**, select its date and then download the CSV. The current day and previous available days are retained for a rolling 31-day range.
4. Enable **Show differences between checkpoints** when consumption between readings is useful. The default view remains the original meter readings. Tap USER to select the morning or evening capture page and hold USER to cycle its five saved readings with their record date.

A Recorded row is immutable for that day. Its observed time and delay remain attached to the reading.
Waiting means the checkpoint has not been finalized. Missed means no acceptable read was recorded inside
its admission window. The storage badge refers to the stored day, so always check its date if storage is
reporting a backlog.

<a id="timing-and-admission"></a>

### Timing and admission

Normal acquisition targets a two-second cycle. From two seconds before an unfilled checkpoint through
five seconds after it, the acquisition task gives kWh priority over optional power/electrical refreshes
and defers ratio refresh when existing ratios are valid. An eligible checkpoint can retry at a 250 ms
target, still subject to the shared transport's spacing and bounded response timeout. Handshake backoff
does not prevent a direct energy read during this priority period.

A checkpoint accepts the first validated energy read whose active-clock bracket begins at or after the
target and ends no later than target + 5 seconds. The bracket must be ordered, span at most two seconds
and complete within 2500 monotonic milliseconds. The recorder uses the selected profile's energy basis.
It applies validated PT and CT once to secondary counters and directly records meter-reported primary
kWh. The record keeps the raw value and scale inputs as well as the cumulative `double` value.

DS3231 reads have whole-second resolution, and the meter updates its own counter internally. The
scheduled label therefore does not assert an atomic sample at precisely 07:00:00.000. Both software
bracket timestamps and the response delay are retained so that the actual observation is visible. Raw
checkpoints are never interpolated, filled with zero on failure, or populated later with a value taken
outside the window.

Loss or change of the active clock, absent power, unavailable readings or active maintenance can leave a
checkpoint missed. An NTP sync less than six hours old can supply valid time when the DS3231 is
unavailable. The dashboard reports when recording needs a clock, and live readings can continue.
Diagnostic test values never enter production records. A clock correction cannot overwrite an already
recorded or missed row, and an earlier calendar day is rejected when it would precede retained records.

<a id="differences-are-derived-data"></a>

### Differences are derived data

There are four adjacent pairs per shift, giving eight possible differences per day. No difference is
taken from 08:00 to 17:00. A pair must have two recorded endpoints with matching meter/serial/ratio
metadata and the same uninterrupted recording generation. Reboots, detected resets, changed settings and
excessive accepted-sample gaps invalidate a crossing difference without deleting the raw readings.

A valid difference represents the change between the actual observed endpoints, whose times may differ
slightly from the nominal labels. An unavailable difference remains blank in CSV and displays as a dash
in the UI. The earlier continuity-tracked nine intervals retain their own semantics and can be opened
under **Previous interval schedule and analysis** or exported through `/api/export`.

<a id="checkpoint-api-and-csv"></a>

### Checkpoint API and CSV

`/api/status` carries the current `checkpoints` projection. Read-only `/api/checkpoints?day=<day>`
returns a selected day, and adding `&format=csv` downloads it. `/api/history?kind=checkpoints` lists
available checkpoint days, including current/previous NVS records during a filesystem failure. The
earlier history/export endpoints retain their interval format.

CSV columns include the record date, shift, scheduled WIB time, actual bracket times, response delay,
cumulative kWh, secondary raw count, PT numerator/denominator, CT, slave ID, baud/parity, status and
optional difference from the preceding checkpoint. A blank value represents unavailable data rather than
zero. File names begin with `fort-checkpoints-` to distinguish this export from the older interval CSV.

Schema 3 uses 42-byte rows and a 446-byte day record, retaining the profile at row byte 38 and
named-meter ID at bytes 40 to 41. Schema 1/2 remain readable with their original 40-byte rows and 426-byte
size. Older captures receive saved ID zero. New CSV exports add `saved_meter_id`, and differences do not
cross an inventory selection. See [Meter discovery](#meter-discovery) for ID allocation and registry
recovery.

<a id="gas-flow-operation"></a>

## 6. Gas turbine flow meter

<p align="center"><img src="assets/gas-hourly-archive.svg" alt="Active-clock hour transition, five-second window, verified staging and a 62-day gas ring." width="920"></p>
<p align="center"><sub><b>Figure 6.1</b> A timely whole-hour reading enters its own CRC-checked LittleFS archive with 62-day retention.</sub></p>


<a id="select-and-read-the-meter"></a>

### Select and read the meter

1. Connect the meter's A and B to the Rev.5 RS485 module. Match the serial settings with the meter's communication menu. [Rev.5 wiring](#rev-5-wiring)
2. Open **Meter setup → Meter mode** and choose **Gas turbine flow meter**. Enter the ID, baud and poll interval, set the dial range, then save. Check **Active on device** to confirm the verified setting.
3. Compare the standard flow and total with the meter display. Set the pressure interpretation in the meter menu. For LPG, configure the meter's density and compressibility for LPG.

A unit without a saved mode starts in Power meter mode. A version 1 mode record keeps the old mode and
scale and initializes the added fields to the defaults below.

| Setting | Default | Accepted values |
| --- | --- | --- |
| Modbus slave ID | 1 | 1 to 247 |
| Baud | 9600 | 1200, 2400, 4800 or 9600 with 8N1 |
| Poll interval | 1,000 ms | 1,000 to 60,000 ms |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 Nm³/h |
| Totalizer rollover | 100,000,000 Nm³ | 1 to 1,000,000,000 Nm³ |

Overview shows the sample age alongside the standard flow and gauge. It also shows standard total,
actual flow, pressure in kPa and temperature. A reading beyond full scale keeps its numeric value. A
failed or stale sample clears the value and needle. Zero is shown as a reading. Reduced motion keeps the
needle static between updates.

To establish a baseline, check both the configured dial full scale and the numeric reading with the
meter operating. Increase the full scale only if you need a different gauge range. The full-scale
control affects the dial display, while the saved totalizer modulus governs rollover handling.

<a id="gas-profile-and-sample-quality"></a>

### Gas profile and sample quality

The shared read-only FC03 transport validates the turbine meter's reply before decoding flow, pressure,
temperature and totalizer fields. See the
[gas flow meter register map](REFERENCE.md#gas-flow-meter-register-map) for word order, addresses,
units, standard conditions and exact totalizer reconstruction. The
[field data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md)
and
[captured response fixtures](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)
document the observations behind the map.

A verified totalizer can remain available when an individual value is missing. Non-finite values and
negative pressures or flows stay blank in the dashboard, are excluded from threshold alarms and are
omitted from HTTPS. A finite negative temperature is accepted. A reply has a 450 ms timeout. After three
failures the station waits at least five seconds between attempts. Local live samples expire after 3.5
seconds, so at a polling interval longer than that a healthy link can still show a gap between samples.

<a id="hourly-records-and-alarms"></a>

### Hourly records and alarms

The DS3231 stores UTC and supplies the clock when valid. A fresh NTP sync can supply UTC while the RTC
is unavailable. Flow mode schedules a new request at each whole hour and records the result if it
arrived within two seconds of the request and five seconds of the hour. A failed boundary reading is
retried after 500 ms while the five-second window is still open. A missing clock, an interrupted window
or no valid reading inside the window leaves a gap. LittleFS retains the 62-day ring of immutable
CRC-verified records, with staging recovery after power loss. The dashboard shows 24 or 48 hours of
consumption and the OLED shows 24 hourly bars, with time labels in WIB.

Consumption for an hour is the difference between the total at its start and at the start of the next
hour. When a total within the configured range drops from above 90% of the rollover modulus to below
10%, the calculation adds the remaining volume before rollover to the new total. An absent endpoint or
another decrease leaves the hour empty.

If the archive write encounters a busy filesystem, the logger retries the pending hour even after a
switch to Power mode. An hour waiting in RAM remains at risk until verified staging on flash. Recording
needs a usable DS3231 or an NTP sync less than six hours old. The dashboard reports the missing clock
while live readings can still be available.

For a non-default modulus, use the same value in the dashboard and the website's `IOT_GAS_ROLLOVER_NM3`
deployment setting so they calculate the same hourly consumption. The website setting applies to the
deployment.

Enable low pressure, high pressure, high standard flow or link loss in **Meter mode → Flow alarms**. All
start disabled. Threshold alarms use adjustable hysteresis and require three consecutive samples by
default to activate or clear. Link loss defaults to ten seconds without a good sample. It clears after
the configured number of fresh samples.

Active alarms appear on the OLED and dashboard. Transitions also go to the serial log. Hold USER in Flow
mode or use the mute control to silence the sound while keeping the visual alarm.

<a id="gas-delivery-and-trends"></a>

### Gas delivery, live viewing and trends

The existing HTTPS worker requires a source registered as `gas-turbine` for Flow mode. A profile
mismatch blocks uploads and appears in IoT status. Hourly records are queued after verified flash
storage and acknowledged by their UTC event ID, such as `gas_20261201T05Z`. The local copy remains after
upload. Hourly uploads, which save the acknowledgement cursor to flash, pause from 15 seconds before
each whole hour until 20 seconds after it. Live posts continue in that period. The worker sends a
heartbeat every 15 seconds by default and follows the server's 10 to 60 second interval. A viewer on the
website opens a short live window. During that window the worker posts fresh readings at the requested
interval of 1 to 10 seconds, typically two seconds. A rate-limit response to a heartbeat, live post or
hourly post suspends live uploads until the next authenticated acknowledgement. The live stream carries
active alarms when it has a fresh sample.

Each accepted heartbeat compares the active device clock with the website `server_time`. `/api/status`
reports the difference as `iot.clockSkewSeconds` (null before the first accepted heartbeat). The live
window is measured on the website clock, so a few seconds of RTC drift do not cut it short. When the
difference exceeds 10 seconds the dashboard shows a warning. Use **Sync RTC from this browser** on a
computer with correct time. Only a present, invalid RTC may be repaired from NTP, with a protected-day
check and one attempt per boot.

If the last verified HTTPS acknowledgement is older than the 62-day ring, the hours in between no longer
exist on the station. The uploader reports `gas_archive_window_exceeded` and continues from the oldest
retained hour, so delivery resumes instead of stalling. Adaptive-LoRa follows the same rule. Export or
upload records before a station stays offline for more than 61 days.

The trend stream records one reading for each five-minute UTC slot, even without a viewer. The point
for a slot is the first fresh, valid sample captured in the first 120 seconds of the slot, and it needs
cumulative standard volume and standard flow rate. The station stores every point in a 14-day flash ring
as soon as it is captured, so a Wi-Fi, TLS or website outage no longer leaves a gap in the chart. Points
that the website has not acknowledged are resent later with the same body and `gast_` event ID, and the
website deduplicates them. The worker gives due heartbeats priority, followed by the newest trend point
and live samples. Stored records come next. When a trend backlog and hourly records both wait, they take
turns, so hourly records get at least every second turn. After three live samples in a row, one stored
record goes first. Capturing a trend point does not depend on the upload state: a rejected heartbeat or a
website outage delays delivery and leaves the five-minute series complete on the station.

A stored point is retired only after the website accepts it, returns its duplicate receipt or rejects
that point permanently (`EVENT_CONFLICT`, `TREND_EXPIRED` or an invalid event). Rate limits,
authentication failures, redirects and a missing trend table keep every point for a later attempt. After
five rejections in a row without an accepted point, the station keeps the remaining points and tries again
after the normal trend delay, which grows to at most five minutes, because a series of rejections points to the website rather than to the records. When
the ring is full, the first point of a new UTC day replaces the day stored 14 days earlier, and points
older than 14 days are never resent. Captures and retire records are written outside the hourly boundary
hold. The website holds 14 days of trend history with migration 014. The worker offers each live sample
once and checks the five-second age limit and watch lease before starting HTTPS.

`/api/status` reports `iot.trendSent` for slots acknowledged since boot, resent ones included, and
`iot.trendDropped` for points discarded since boot: a point that was neither stored nor acknowledged
before the next one, or one that the website rejected permanently. `iot.lastTrendUTC` is the scheduled
Unix UTC second of the most recent acknowledged slot, or zero before the first acknowledgement.
`iot.trendQueued` counts stored points that still wait for an acknowledgement and
`iot.trendBacklogOldestUTC` is the slot of the oldest one the uploader will still send, or zero.
`iot.trendBacklogDropped` counts unacknowledged points lost to the ring overwrite or the 14-day limit
since boot, and `iot.trendResent` counts backlog points acknowledged after a resend since boot.

<a id="provision-a-website-node"></a>

#### Provision a website node

Provision the deployment and register the gas source using
[Provision a gas flow meter station](#provision-a-gas-flow-meter-station). Save Gas mode and compare the
standard flow and totalizer before confirming delivery. Build privately with the matching website
header.

Saving a mode change hands UART1 to the selected reader after the active transaction and clears live
measurements. Power checkpoints, archives and LoRa framing retain their power units and format.
Completed power archives remain available in **Device & records**. If the saved mode records cannot be
recovered, save a mode explicitly to resume.

`/api/status` keeps the existing `meterSource` and `gas.sample` fields. It adds the saved
`meterSource.flow` settings and, in Flow mode, `gas.alarms`, `gas.archiveReady` and `gas.hourly`. The
hourly object contains the UTC end timestamp and 48 ordered consumption values in Nm³. Missing values
are null. The authenticated `/api/meter-source` POST queues a save. HTTP 202 confirms queue acceptance
and command completion confirms the verified save.

<a id="networking"></a>

## 7. Networking and website connection

<p align="center"><img src="assets/network-modes.svg" alt="AP-only, client with recovery AP and dual mode, with a queue from settings persistence to the Wi-Fi driver." width="920"></p>
<p align="center"><sub><b>Figure 7.1</b> The same dashboard is reachable through active AP and client interfaces according to the saved mode.</sub></p>


<a id="reach-the-application"></a>

### Reach the application

In **Device & records → Wi-Fi connection**, choose a mode and select a 2.4 GHz network or enter its
exact SSID in the manual field. For a Personal network, enter 8 to 63 printable ASCII characters or a
64-digit hexadecimal WPA key. A blank password reuses the saved key for the same SSID. Select the
open-network option explicitly when needed. Check **Connection result** after saving.

| Mode | Where to open the dashboard |
| --- | --- |
| Access point only | On the station's AP. Saved client credentials are retained. |
| Client with AP recovery | On the AP during connection, then at the DHCP address after a 15-second AP grace period. |
| Access point + client | On either interface. The AP follows the router's channel. |

A successful settings save is followed by an eight-second delay before applying the new mode. A failed
save keeps the previous connection. A failed or lost client link brings back the recovery AP. Automatic
retry intervals start at roughly 30 seconds for Personal or Open and 60 seconds for PEAP, increase with
repeated failures and are capped at five minutes. A rejected PEAP login or changed server certificate
may require operator action. The interface serves local HTTP with a per-boot mutation token. Use a
trusted LAN where clients are allowed to reach one another.

The AP starts on channel 6 and supports four associated devices. Each unit has a distinct SSID by
default and uses the shared setup password. Control physical access to the station during provisioning.
If a fifth device cannot join, disconnect one of the four and try again. A dashboard that is already
connected may temporarily show stale readings when the station returns HTTP 503 for low memory. It polls
again automatically.

In combined mode, the AP and client use one radio. Router association can move the AP to the router's
channel. Phones that miss the channel change may need to rejoin the station's SSID and reopen the
dashboard at the AP address on the OLED. If the router's subnet overlaps the configured AP subnet, check
the OLED for the updated AP address. In client or combined mode, opening **Device & records** without a
recent scan result or selecting **Scan again** can briefly interrupt traffic while the radio visits
other channels. Stay on **Overview** for routine monitoring.

The AP provides local access. If the phone warns that the network has no internet, choose to stay
connected (on iPhone or iPad, choose **Without Internet** when offered), then enter the displayed AP
address directly in your browser. The device does not intercept operating-system connectivity probes.

<a id="network-selection-custom-ip-and-oled"></a>

### Network selection, custom IP and OLED

<p align="center"><img src="assets/oled-network.svg" alt="Simulated OLED connection page in AP-only, client and dual states." width="920"></p>
<p align="center"><sub><b>Figure 7.2</b> Representative OLED states show AP and station addresses alongside wire-v1 LoRa status.</sub></p>


**Scan again** refreshes the network list. The automatic scan runs if the cache is empty or older than
30 seconds and retains up to 16 visible networks. Use manual entry for a hidden SSID. The scan label
describes advertised security. Use the security mode supplied by IT.

The custom AP address takes a private IPv4 host address with a /24 subnet. Rejoin the AP after changing
it. If the router subnet overlaps, firmware tries another address from the recovery list. The panel
distinguishes the preferred and active AP addresses. Read the active IP on the
[OLED network page](#oled-and-user-button) if the old address stops responding.

<a id="scan-progress-and-recovery"></a>

### Scan progress and recovery

<p align="center"><img src="assets/network-attempt-states.svg" alt="Wi-Fi stages with timeouts, PEAP leaf-pinning branch and retry through recovery AP." width="920"></p>
<p align="center"><sub><b>Figure 7.3</b> Station readiness follows a fresh GOT_IP after preparation, authentication and address acquisition.</sub></p>


The driver scan preserves an established client link. The scanner allows three start/failure attempts
with 750 ms between retries, a 12-second radio deadline and a 20-second overall deadline. It spends
100 to 200 ms per channel and returns to the home channel for 50 ms. Acquisition stays on core 1. The scan
starts after a 300 ms wait for the station interface and holds a pending association until it finishes.

| Result | Meaning |
| --- | --- |
| `radio_start` | Driver rejected the start. |
| `radio_failed` | Driver reported failure on completion. |
| `radio_timeout` | Radio deadline expired. |
| `radio_enable` | Station interface could not start. |

A completed scan can also have an empty network list. If HTTP drops, the browser retries the current
scan generation and keeps the last list. Copy the scan reason and driver code to the support chat. From
**Arduino IDE Serial Monitor at 115200 baud**, copy the resulting **OUTPUT** line that begins
`[WiFi scan]`.

<a id="enterprise-wifi"></a>

### Enterprise Wi-Fi setup

Select Enterprise for any WPA2-Enterprise SSID that uses PEAP/MSCHAPv2, such as `CorpWiFi`. Use
the station AP to add or change credentials and follow the [PEAP connection steps](#peap-connection-steps).

Use the dashboard Wi-Fi scan to check the network before provisioning. For a detailed scan of the
saved SSID, open the **Arduino IDE Serial Monitor** at **115200 baud** with **New Line** selected.
Enter `wifi-scan-ssid` in the **INPUT** field and press
**Enter/Send**. Repeat after each scan has completed, allowing at least two seconds between scans.
Copy the resulting `[WiFi bench]` **OUTPUT** lines to the support chat. The report lists the radio's
channel range and each matching BSSID with channel, RSSI, ESP-IDF authentication and pairwise cipher
codes, and advertised PMF flags. A PMF flag of `-1` means the advertisement was unavailable. Hold
Enterprise commissioning if the SSID is absent from three completed scans at the installation site.

<a id="peap-connection-steps"></a>

### Connect with PEAP

1. Join the Energy Station's local AP, open **Device & records → Wi-Fi**, and select **Client + AP recovery** or **AP + client**.
2. Scan or enter the SSID, select **Enterprise**, and enter the username and password. If IT gives you the RADIUS DNS name, enter it. Otherwise use [Trust the first server certificate](#trust-the-first-server-certificate), which needs no CA file. Keep automatic outer identity unless IT gives a separate value. A private CA upload stays available in the advanced settings.
3. Check the device clock before connecting. A valid DS3231 or a fresh NTP sync is needed for certificate dates. Save and allow eight seconds for the interface to switch. The panel shows authentication and DHCP separately. Use the OLED's **WI-FI / LORA** page to recover the current AP or station IP.
4. A station is online after a fresh matching GOT_IP event. Check the lease and reach the dashboard at the new IP, then repeat after router loss. Use [validation](VALIDATION.md) for the hardware acceptance gates.

<a id="enterprise-connection-and-storage"></a>

### Enterprise trust and credential storage

<p align="center"><img src="assets/enterprise-wifi.svg" alt="Enterprise station trust choices, PEAP exchange and corporate AP or RADIUS link." width="920"></p>
<p align="center"><sub><b>Figure 7.4</b> The station uses PEAP and checks the configured server trust before inner authentication.</sub></p>


The Heltec uses PEAP with EAP-MSCHAPv2 and checks the RADIUS certificate chain, validity, key usage and,
when one is set, the server DNS name. The pinned SDK uses the public CA bundle by default. For private
PKI, provide its CA in PEM. Measure internal RAM headroom on Heltec during the handshake.

New credentials are sent only through the protected local AP. An unchanged saved login can be retried
over either local interface. New credentials never appear in HTTP status. The default AP uses WPA2, and
stock NVS credentials are stored without encryption.

Use the server name supplied by IT for a new CA-backed login. The pinned ESP-IDF 5.5.5 SDK supplies the
full public CA bundle.

<a id="trust-the-first-server-certificate"></a>

### Trust the first server certificate

The public CA bundle is the default. When the office CA or server name is unavailable, open the
protected AP, select the Enterprise SSID, and check **Trust the first server certificate**. Enter the
PEAP username and password, then save. You can leave the server name blank or enter a name confirmed by
IT. Use a known network for enrollment because the first connection trusts the server it reaches without
an independent CA. The login's outer identity remains configurable.

The firmware records the authenticated leaf certificate's SHA-256 fingerprint, subject common name and
issuer for that SSID. Subsequent connections require that exact leaf, including after restarting the
device. The pinned ESP-IDF 5.5.5 supplicant installs an EAP-only TLS verifier before inner
authentication. Leaf validity dates, key usage and a configured server name remain enforced.

If the panel says **Server certificate changed**, reconnect the operator's browser through the recovery
AP. Compare the displayed replacement fingerprint with the fingerprint supplied by IT. Confirm the check
and select **Approve replacement certificate**. The device verifies the saved fingerprint in flash
before retrying. A certificate rotation or a different RADIUS leaf in a server pool also triggers this
step.

To pin a known fingerprint before the first connection, use a USB serial terminal at 115200 baud
with logging disabled. Enter `wifi-enterprise` and answer the prompts: SSID (required, 1 to 32 bytes, 2.4 GHz only), outer
identity (Enter uses the username; some networks expect `anonymous@realm`), username, password and the
RADIUS leaf SHA-256 as 64 hexadecimal characters. Input is not echoed. The
device saves the PEAP profile with leaf pinning and the fingerprint together. The first attempt then
accepts only that leaf, so the login never reaches another server. Take the fingerprint from a client
that already trusts the network, or from the Gateway's `wifi-enterprise-learn` output, after
comparing it with that client. The reply line
`OUTPUT: enterprise=saved` repeats the SSID, username length and fingerprint. An AP or dual mode setting
is kept; AP-only becomes dual so the recovery AP stays available.

SNTP starts after the station obtains a lease. With a failed RTC and no prior sync, the TLS system
clock is raised to one day before the firmware build date, so PEAP can check certificate dates. Records
never use this floor. They wait for the DS3231 or SNTP, which replaces the floor once PEAP is up.

The station verifies the first authenticated leaf in NVS before reporting the link online. A changed
leaf is rejected before inner authentication.

<a id="station-to-website"></a>

### Connect the station to the website

<p align="center"><img src="assets/iot-uplink.svg" alt="Heartbeat, ephemeral gas live and archive sources enter a shared worker, with durable receipts advancing stream cursors." width="920"></p>
<p align="center"><sub><b>Figure 7.5</b> One HTTPS worker handles heartbeat, leased gas live data and archive delivery with separate durable cursors.</sub></p>


Bring up the meter locally before registering the website source. Use the sections below for identities,
deployment prerequisites, private builds and verification. The website repository’s `docs/iot.md`
documents the receiving contract.

<a id="three-kinds-of-identity"></a>

### Three kinds of identity

A station carries three independent identities. Use each identity in its own registration or
configuration field.

| Identity | Where it is set | Format | Purpose |
| --- | --- | --- | --- |
| Website source: `device_id`, `meter_id`, `meter_profile` | Website **Add meter** dialog, then compiled into the firmware from the downloaded header | 1 to 64 characters `A-Z a-z 0-9 _ -`, starting with a letter or digit | Authenticates HTTPS uploads and binds them to one meter and one profile. Fixed after registration. |
| Hardware Device ID | Derived by firmware from the factory MAC | 12 hexadecimal characters, for example the synthetic ID `A1B2C3D4E5F6` | Unique AP name and hostname, `energy-a1b2c3d4e5f6`. Never sent to the website as `device_id`. |
| LoRa radio IDs: network, node, gateway | LoRa settings on the local dashboard | 16-bit numbers. Gateway default `1`, node default `2` | Addresses radio frames. Unrelated to the website IDs. |

The website card name (`display_name`, up to 80 characters) is a fourth, purely cosmetic label. You can
rename it at any time without touching the firmware.

<a id="choose-names-before-registering"></a>

### Choose names before registering

`device_id`, `meter_id` and `meter_profile` cannot be edited after registration. A wrong name means
archiving the source and registering a new one, and the old history stays under the old ID. Use a
pattern that still makes sense when the fleet grows.

| Field | Recommended pattern | Example |
| --- | --- | --- |
| `device_id` | `<plant>-<area>-<kind>-<nn>` in lower case | `uniland-a-gas-01`, `jre-mdp1-pwr-03` |
| `meter_id` | Meter model and Modbus slave ID | `pm5110-s1`, `turbine-s1` |
| `meter_profile` | Exactly the profile key used by the firmware | `schneider-pm5100-dr`, `gas-turbine` |
| Card name | Free text for operators | `UNILAND Building A gas inlet` |

Never reuse a `device_id` for a different physical station, even after archiving. The website identifies
an event by `device_id` plus `event_id`, so a reused ID can collide with old immutable events and return
`EVENT_CONFLICT`.

A station that already holds records can be registered again, for example after a change of profile key.
It keeps its upload position. Records delivered over HTTPS under the old card stay there and are not sent
again, and stored records after that position go to the new card. Before you flash the new header, wait
until `iot.lastAckDay` and `iot.lastAckSlot` in `/api/status` show the newest record. This matters in two
cases. If the profile key changes, records of the old profile that are still waiting cannot go to the new
card and stay on the station. If the station moves to another meter, waiting records of the old meter
appear under the new card. A card that replaces a deleted one, or a card on another website, does not
receive the older records again. This also applies when the station changes to LoRa and its Gateway
uploads to another website.

The profile key must match the meter mode saved on the station. The firmware recognizes these keys for
new sources.

| Meter | Profile key |
| --- | --- |
| Fort | `fort` |
| Habuer | `habuer` |
| Acrel ADL400 | `acrel-adl400` |
| Acrel ACR10R-DxxTE | `acrel-acr` |
| Acrel APM800/801/810 | `acrel-apm` |
| Schneider PM5110, Delivered + Received kWh | `schneider-pm5100-dr` |
| Gas turbine flow meter | `gas-turbine` |

`schneider-pm5100` and `adl400-legacy` only keep archived data readable. Do not register new sources with them.

<a id="one-station-one-binding"></a>

### One station, one binding

A station compiles exactly one website binding. When the saved meter mode or power profile differs from
the compiled `meter_profile`, the uploader reports `active_meter_profile_mismatch` and sends only the
heartbeat. The card on the website stays **Connected** but receives no readings, which protects the
website from power data under a gas source or the reverse. The dashboard names the mode to select. To move a board
from power to gas, register a second source with `gas-turbine`, download its header, rebuild and flash
the image, and then save **Gas turbine flow meter** under **Meter mode**. The power archives on the
board stay intact.

<a id="prepare-the-website-deployment"></a>

### Prepare the website deployment

The station can send records to any reachable HTTPS website endpoint that implements the IoT ingest API.
The website operator completes these steps once per deployment. Check each item before provisioning
the first station, because a station cannot tell a missing database migration from a broken network.

1. For this project's website, set `APP_ORIGIN` and `IOT_PUBLIC_ORIGIN` to the exact HTTPS origin, omitting the path and trailing slash. The ingest endpoint adds `/api/iot-ingest`, as in `https://server.example/api/iot-ingest`.
2. `IOT_ENABLED=1`. Gas sources additionally need `IOT_GAS_ENABLED=1` and migration `013_iot_gas_live.sql`. The **Read now** button for power sources needs `IOT_MANUAL_REFRESH_ENABLED=1` and migration `010`. The station compares the request time with its own clock corrected by the website offset measured at the last heartbeat, so a clock a few seconds behind still serves the request.
3. The station must reach the endpoint without an interactive login. Deployment access protection can return its own HTTP 401 before the request reaches the ingest API. The firmware reports this as `heartbeat_401_upstream_protection`.
4. Use the final ingest URL because the firmware never follows redirects. The firmware uses the ESP-IDF public CA bundle by default. For a LAN endpoint signed by an internal CA, [install its long-lived root CA over USB](#private-website-endpoint).

<a id="private-station-build"></a>

### Prepare a private station build

1. In the website's admin IoT Devices page, register the installed meter and select the profile used in the local dashboard. Gas also needs the site's gas feature and migration. [Gas provisioning](#provision-a-website-node)
2. Download the device's `iot_credentials.local.h` and place it unchanged in `firmware/include/`. Build `heltec_v3` for that device. Keep the header and resulting image private. The public package ships without the header and logs locally.
3. Connect the station to Wi-Fi. Confirm the website receives an authenticated heartbeat and accepts readings for the selected profile.

<a id="provision-a-power-meter-station"></a>

### Provision a power meter station

1. On the station's local dashboard, open **Meter setup**, select the installed meter and save. Compare the live kWh with the meter display before you go further. A station that reads the wrong register will upload the wrong number with a valid signature.
2. On the website, open **Smart Meter Reading**, choose **Add meter**, select the factory and the profile key from the table above, and enter `device_id` and `meter_id`.
3. Download the private header `iot_credentials.local.h` while the dialog still shows the key. The key is shown once. If it is lost, use **Replace key** and download a new header.
4. Copy the header unchanged to `firmware/include/iot_credentials.local.h`. Git ignores this file. Do not paste the key into chat, screenshots, commit messages or issue trackers.
5. Build and flash the `heltec_v3` image from the `firmware` directory as described in the [flashing guide](#compatible-target). The header is compiled in, so each station needs its own build.
6. Connect the station to Wi-Fi in the network settings of the local dashboard and confirm that the clock is valid. TLS needs correct time.
7. Open `/api/status` or the dashboard status panel and wait for `iot.error` to read `heartbeat_accepted`. The website card then changes to **Connected** within one heartbeat, normally 60 seconds.
8. Wait for the next checkpoint at 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 or 19:00 WIB, or for the ten-minute live reading. Compare the website value with the meter display.

<a id="private-website-endpoint"></a>

### Private website endpoint over USB

A station can switch to a LAN HTTPS endpoint without rebuilding. Keep the same private provisioning
header when the destination server has the same device registration. Connect over USB and open the
**Arduino IDE Serial Monitor** at **115200 baud** with **New Line** selected. For each command or
prompt response below, use the **INPUT** field and press **Enter/Send**.

1. Enter `website-endpoint`. At the URL prompt, enter the full ingest URL, such as `https://192.0.2.10:8443/api/iot-ingest`. If the URL uses an IP address, the server's certificate must list that IP in its subject alternative names.
2. Install the **long-lived root certificate of the server's internal CA** so trust survives rotation of the short-lived server leaf. Paste the root CA in PEM format and submit a line containing only `.`. The firmware accepts CA certificates only, rejects non-CA PEMs such as the server leaf, and limits the PEM to 2,048 bytes. For an endpoint already trusted by the public CA bundle, submit an empty line at the CA prompt.
3. Wait for `OUTPUT: website=saved` and restart the station. The boot log shows `[IoT] website endpoint set over USB`.
4. Enter `website-probe`. The station sends one GET with no key or payload. For a POST-only ingest route, `[IoT] probe ... http=405` confirms TLS trust and routing. Check the authenticated heartbeat separately. A TLS failure shows `http=0` with a TLS error.

Enter `website-endpoint-clear` in the same **INPUT** field and press **Enter/Send** to restore the
compiled endpoint after the next restart. The firmware verifies the saved record by reading it back from NVS.

<a id="provision-a-gas-flow-meter-station"></a>

### Provision a gas flow meter station

Follow the power steps with these differences.

1. Save **Gas turbine flow meter** under **Meter mode** on the station and check standard flow and total against the meter display.
2. Register the source on the website with profile `gas-turbine`. The deployment must have `IOT_GAS_ENABLED=1` and migration 013.
3. After flashing, the card should read **Connected** within about 15 seconds, because gas heartbeats run more often than power heartbeats.
4. Open the gas card in the browser. While it stays visible, the website grants a live window and the station posts a fresh sample about every two seconds. Closing or hiding the card ends the window.
5. The first hourly record arrives shortly after the next whole UTC hour. Missing hours remain gaps and are never estimated.
6. With migration 014 applied, the website records gas trend points in five-minute UTC slots independently of the live window. The station uses the first fresh sample from the first 120 seconds of each slot, stores it in flash and resends it after an outage for up to 14 days. The chart shows gaps only for slots without a captured point.

<a id="read-the-station-status"></a>

### Read the station status

`/api/status` reports the uploader under `iot`. `phase` is 0 when uploads are disabled, 1 when idle or
healthy, 2 while a request is in progress, 3 while waiting to retry and 4 when blocked until someone
fixes the cause. `iot.error` names the current state and `iot.heartbeatError` keeps the last heartbeat
failure visible.

For gas sources, `iot.trendSent` counts slots acknowledged by the website and `iot.trendDropped` counts
trend points discarded since boot. `iot.trendQueued` and `iot.trendBacklogOldestUTC` show the stored
backlog, `iot.trendResent` counts resent points that were acknowledged and `iot.trendBacklogDropped`
counts unacknowledged points lost to the ring overwrite or the 14-day limit. `iot.lastTrendUTC` is the
scheduled Unix UTC second of the last acknowledged trend, or zero until the first acknowledgement. An
absent trend migration keeps points queued while heartbeats, live and hourly uploads continue.

| Status | Meaning | Action |
| --- | --- | --- |
| `iot_header_not_compiled` | The build did not contain `iot_credentials.local.h` | Place the header in `firmware/include/` and rebuild |
| `iot_binding_invalid`, `iot_bearer_length_invalid`, `iot_endpoint_path_invalid` | The header was edited or truncated | Download a fresh header and do not edit it |
| `waiting_for_wifi_rtc` | No station connection or no valid clock | Check the network settings and the clock status on the local dashboard |
| `waiting_for_meter_mode` | No verified meter mode is saved | Save the meter mode on the station |
| `active_meter_profile_mismatch` | Saved meter mode differs from the compiled profile. Heartbeats continue, readings are not sent | Save the mode named by the header, or flash an image built for this meter |
| `heartbeat_accepted` | Authenticated contact works | None. Readings follow on their own schedule |
| `heartbeat_accepted_waiting_for_meter` | Website contact works but no fresh Modbus reading exists | Check RS485 wiring and meter settings |
| `heartbeat_device_unauthorized` | The website rejected the key | The key was replaced or the source was removed. Download a new header and reflash |
| `heartbeat_401_upstream_protection`, `heartbeat_403_upstream_protection` | A proxy or deployment protection answered instead of the application | Use an unprotected device-facing domain |
| `heartbeat_binding_mismatch`, `cloud_binding_mismatch` | `meter_id` or `meter_profile` differs from the website record | Rebuild with the header that belongs to this source |
| `heartbeat_endpoint_not_found`, `heartbeat_redirect_blocked` | Wrong host or a redirecting domain | Register the final HTTPS origin |
| `heartbeat_cloud_disabled` | `IOT_ENABLED` is off on the website | Ask the website operator to enable it |
| `gas_website_setup_required` | The website lacks the gas tables or grants | Apply migration 013 and set `IOT_GAS_ENABLED=1` |
| `heartbeat_tls_certificate_rejected` | Certificate or clock problem | Check the clock first, then the domain certificate |
| `heartbeat_tls_out_of_memory` | Not enough contiguous internal heap for TLS. The station tries again after 30 seconds | Report the heap values in `iot` together with the active features |
| `local_memory_wait` | An upload waits for free heap, or for a dashboard page or Wi-Fi scan to finish. Nothing was sent, and no retry delay grows | None if it clears within seconds. If it stays, copy the `[Heap]` and `[HeapUse]` lines |
| `heartbeat_rate_limited`, `http_rate_limited` | More than 120 requests per minute for this source | Make sure only one station uses this `device_id` |
| `checkpoint_window_hold` | Uploads pause around a power checkpoint | None. Uploads resume after the window |
| `clock_ahead_of_website` (4.2.0-rc.2 and later) | The station clock is more than 240 seconds ahead of the website, so readings are held while heartbeats continue | Correct the station clock. Readings resume after the next accepted heartbeat |
| `clock_reference_unknown` (4.2.0-rc.2 and later) | The station clock changed, or the last accepted heartbeat carried no usable website time | None if it clears after the next heartbeat. Otherwise check the website version |
| `stored_record_set_aside` | The website refused one stored record. The records behind it go on, and the station offers this one again after a restart and every four hours | Look for `stored record refused` in the serial log and correct the cause on the website |
| `event_id_conflict` | The list of refused records is full, and the website holds different content for the next record as well | Stop and investigate. This usually means a reused `device_id` |
| `archive_window_exceeded` | The power cursor is older than the 30-day lookback, so uploads resume with retained checkpoints | Reconcile the older gap with the website operator |

From 4.2.0-rc.2, readings also wait for the first accepted heartbeat after each boot and after each
station clock change. A stored record that the website refuses is set aside, and the next record follows
([Refused records](#refused-records)). A
rejected live sample is dropped and counted, and it does not hold stored records. A confirmed heartbeat
payload rejection sets `iot.heartbeatBlocked` and pauses uploads, and the heartbeat is repeated every 15
minutes. Both flags clear with the next accepted request, so a correction on the website takes effect
without a visit or a restart. For confirmed 401 or 403 responses, readings pause while the station
retries the authenticated heartbeat. They resume after the website accepts that heartbeat again.

`iot.clockSkewSeconds` is the website time minus the station time, measured on each accepted heartbeat.
The website rejects readings stamped more than five minutes in the future, so a station clock running
ahead needs correction before readings can be accepted. Use **Sync RTC from this browser** on a computer
with correct time.

<a id="refused-records"></a>

#### Refused records

A website can refuse a single power checkpoint or gas hour for good, for example because it holds other
content under the same event ID (409) or because the content does not pass its check (400, 413 or 415).
The station then writes the position of that record to a small list in flash and continues with the next
record. The record itself stays in the archive. The station offers it again after every restart and every
four hours, once the newer records are delivered, and removes it from the list when the website accepts
it. No visit is needed after a correction on the website. An answer that says nothing about the record,
such as 401, 403, 429, a server error or no answer at all, sets nothing aside. The stream then waits and
tries again.

The dashboard shows how many records are set aside. `iot.recordsSetAside` holds the same number, and
`iot.setAsideOldestDay` holds the UTC day number of the oldest one, or zero. The list has 16 places. When
it is full, the stream waits at the next refused record, `iot.readingsBlocked` is set and the station
offers that record again every 15 minutes, while heartbeats and gas trends continue. This protects the
archive from a website that refuses everything. Only a 409 makes room in a full list, and only after the
website has accepted another stored record in the meantime. The oldest entry with a 409 then leaves the
list, one serial line names it, and it is not offered again.

Three limits follow from this. When the station restarts with a full list and the first new record is
refused with a 409, the stream waits until the website accepts a record of the list or the waiting one. A
station that later uses only LoRa does not offer the records of the list, because LoRa starts after the
HTTPS position. A new website registration keeps the list, so the new card receives those records at the
next start.

<a id="gas-live-status"></a>

#### Gas live status

In `GET /api/status`, `iot.liveUntilUTC` is the deadline from the last accepted gas ACK,
`iot.liveLeaseSeenUTC` records when a positive deadline was last decoded, and `iot.liveIntervalSeconds`
is the decoded cadence. A deadline of zero means that ACK did not grant a lease. The effective lease can
also clear locally after a clock revision or an upload error.

`liveAttempts` counts POST starts. `liveAccepted` and `liveFailures` count results, and `liveLastHttp`
and `liveLastError` describe the last result. HTTP zero means the request produced no HTTP status.
`liveDropped` groups skipped work as `stale`, `noLease`, `noSample` or `sameSample`. The worker counts
each reason transition and each distinct sample under the same reason. A persistent condition without a
new sample counts once.

`lastLiveSentUTC`, `lastLiveCapturedUTC` and `lastLiveSampleAgeMs` record the last POST start and
selected sample. `lastGasSampleQueuedUTC` records the queue time of the latest fresh gas sample consumed
by the worker, and `lastGasSampleAgeMs` is its age since the Modbus response. Timestamps are UTC
seconds. An unset timestamp is zero. Heap fields `heap`, `heapMin` and `heapLargest` are in bytes.

Read the **Arduino IDE Serial Monitor OUTPUT** at **115200 baud**. The `[Gas live status]` line prints
once per minute while the gas uplink worker runs. Its `drops` order is stale/no lease/no sample/same
sample, and `effective` is the current local deadline. Copy the resulting OUTPUT into the support chat
when reporting a problem.

<a id="diagnose-https-delivery"></a>

### Diagnose HTTPS delivery

TLS validates the server certificate, hostname and time. Check the transport code and the verified
heartbeat response before accepting delivery. Measure free internal heap and its largest contiguous
block with Wi-Fi, LoRa and the browser active. The PSRAM fields report zero on Heltec.
[Field checks](VALIDATION.md)

At boot and after a station clock change, live and archived uploads wait for an accepted heartbeat with
usable website time. Before the first accepted heartbeat, the uplink keeps the heartbeat status visible.
After that, `clock_reference_unknown` means the reply provided no usable time or the station clock has
changed since that reply. The uplink reports `clock_ahead_of_website` when the station clock is more
than 240 seconds ahead. Heartbeats continue during either clock hold and after a confirmed reading
payload rejection. After a confirmed authorization or binding rejection, readings wait for the next
accepted heartbeat. After a confirmed payload rejection of the heartbeat itself, the station repeats the
heartbeat every 15 minutes and resumes when the website accepts it.

The station prints two delivery lines every minute. Read them in the **Arduino IDE Serial Monitor
OUTPUT** at **115200 baud**. `[HTTPS]` shows the last status, the heartbeat counters and
`accepted_without_trends`, which counts accepted readings other than trend points. Its
`memory_failures` counts requests that ran out of memory after they had started. Such a request is
repeated after 30 seconds and leaves the network retry delays unchanged. `[Upload]` shows the state of
each stream:

| Part of `[Upload]` | Meaning |
| --- | --- |
| `trend sent`, `queued`, `oldest`, `dropped` | Trend points acknowledged since boot, still waiting, the oldest waiting slot in UTC seconds, and discarded |
| `held=1` | Five trend rejections in a row. The remaining points are kept |
| `http`, `transport`, `tls` | Result of the last trend request. HTTP zero with a transport code means that no answer arrived |
| `ack day`, `slot`, `waiting` | Last acknowledged stored record, and whether another one waits for a path to the website |
| `refused=1` | The list of refused records is full, or cannot be read, and the website refused the next record. The stream waits and offers it again every 15 minutes |
| `bad_days` | Archive days whose file is damaged. The files stay in place and later days continue. A file that cannot be opened for a passing reason is not counted, because the station tries it again |
| `live_refused` | Live samples rejected by the website |
| `set_aside` | Stored records that the website refused and that the station offers again later, 16 at most |
| `retry_s` | Seconds until the next attempt for heartbeat, readings, trends and all requests, zero when due |

The station treats a file that cannot be opened differently from a damaged one. Opening a file needs
memory, so it can fail while the file is intact, and the station then tries again without giving up the
day or the hour. A file counts as damaged when its content was read completely and fails its check, or when
the flash reports a fault for it in at least five attempts over at least one minute. These
lines in the same **OUTPUT** report such cases:

| Line | Meaning |
| --- | --- |
| `[Gas history] damaged day file kept under a .bad name` | A damaged hourly day file stood in the place of a new one. It was renamed to the first free name from `.bad` to `.bad9`, and the hour was stored in a new file |
| `[Gas history] newest stored hour ... is ahead of the clock ...` | An earlier clock error stored a future hour. Capture resumes when the clock reaches it |
| `[Gas history] UTC hour ... cannot be stored (...)` | The hour was given up for the reason in brackets. An hour that seems to lie in the future is refused only when it is ahead of the station clock, or when the website confirms that the station clock is wrong |
| `[Adaptive] archive day ... is damaged` | The LoRa delivery passed this day after four attempts. The file stays in place |
| `[Stack] min free bytes: ... uplink=...` | Lowest free stack of each task since boot, printed every minute. `uplink` is the HTTPS task and is 0 when it does not run |
| `[Capture] file of day ... cannot be read now, trying again` | The checkpoint file of that day could not be opened. The station does not start an empty day in its place |

<a id="keep-the-key-private"></a>

### Keep the key private

The bearer key is the only secret that lets a station write to the website. It sits in plain text in the
private header and in the flash of the station that carries it. Keep a private master copy outside the
repository. Place a device copy in the ignored build location when building. Give each station only its
own image, and replace the key on the website if a board is lost or handed over. Replacing the key
immediately stops uploads from the old image with `heartbeat_device_unauthorized`.

<a id="lora"></a>

## 8. Onboard LoRa

<p align="center"><img src="assets/wiring-lora.svg" alt="Onboard SX1262 pins mapped to Heltec ESP32-S3 GPIOs." width="920"></p>
<p align="center"><sub><b>Figure 8.1</b> The logical onboard radio wiring identifies SPI, control lines, the RF switch and the TCXO.</sub></p>


<a id="raw-lora-and-antenna"></a>

### Radio ownership, antenna and settings

Fit an antenna for the operating frequency to the LoRa U.FL port before enabling the radio. LoRa ships
disabled. The high-band Heltec SX1262 supports 863 to 928 MHz, with **915.000 MHz** selected by default.
DIO2 controls the RF switch and DIO3 powers the 1.8 V TCXO.
The saved radio stack selects Energy Station wire v1 or Adaptive-LoRa v7 at boot. Use the stack-specific
evidence below to confirm the connection.

<a id="configure-raw-lora"></a>

### Configure through the ESP32 website

1. Open **Device & records → LoRa uplink** on the local dashboard. Set the Network ID, the gateway’s ID, a unique Node ID, the shared key and radio parameters. Use matching values on the gateway. The Node ID is independent of the factory MAC and the Modbus slave ID.
2. Save the configuration and enable the radio. The active values shown in the panel come from firmware. Pair and Sample operate on the saved configuration. A listening SX1262 indicates successful driver initialization. Pairing requires an authenticated acknowledgement for the active session.
3. Observe the matching telemetry at the receiver. LoRa uses the existing [Energy Station v1 framing and authentication](REFERENCE.md#lora-wire-protocol). A generic LoRaWAN gateway or receiver running another point-to-point protocol requires firmware compatible with that contract.

<a id="half-duplex-operation-and-offline-records"></a>

### Half-duplex operation and offline records

Wi-Fi carries the local dashboard. LoRa carries telemetry and requested checkpoints while using its own
radio task on core 0. Core 1 handles meter and archive access. CAD contention, a shared airtime budget,
ACK timeouts and retries can delay delivery. Checkpoint capture continues offline. The gateway can
request an available saved day. Review the
[shared-receiver topology](REFERENCE.md#lora-point-to-multipoint) before installing multiple nodes.

<a id="check-the-installed-link"></a>

### Check the installed link

Match the channel and modulation on both ends. Check a valid HELLO acknowledgement, then correlate a
sample at the gateway with its node, meter profile and capture timestamp. Inspect ACKs, RSSI/SNR,
retries, CRC and authentication counters independently. Run this alongside Wi-Fi AP and station tests to
establish coexistence on the target board.

Leave supply current margin and suitable decoupling for transmission bursts. Check the board voltage
under Wi-Fi and LoRa load if resets occur.

<a id="lora-identifiers"></a>

### LoRa identifiers

The radio IDs are independent of the website binding. These settings apply to Energy Station wire v1.

| Setting | Rule |
| --- | --- |
| Network ID | Same value on the gateway and every station that shares it |
| Gateway ID | The gateway's own ID, default `1`. Every station points to the same value |
| Node ID | Unique per station inside one network. Never leave several stations at the factory value `2` |
| Key | 32-byte key shared only between this station and its gateway, entered through the authorized dashboard |

Keep a plain table that maps each LoRa node ID to its website `device_id`. A gateway that forwards
readings to the website needs exactly this mapping, and the radio IDs alone never prove which website
source a frame belongs to. A practical rule is to number nodes in the same order as the `nn` suffix in
`device_id`, for example node `3` for `uniland-a-gas-03`.

From 4.2.0-rc.2 a station can use the Adaptive-LoRa v7 scheduled protocol instead of wire v1. Select it
in the **Adaptive-LoRa v7** panel after storing the station's client credential, then reset the station.
Client IDs follow the Adaptive-LoRa registry, so with gateway `1` the usable client IDs are `2` to
`129`, and the same node-to-`device_id` table applies. [Adaptive-LoRa v7 client](#adaptive-lora)

Each Adaptive-LoRa slot carries one record in the
[LoRa application payload v1](REFERENCE.md#lora-application-payload) format. The gateway turns it into
the same website JSON the station would send over HTTPS.

<a id="gateway-engineering"></a>

### Gateway engineering references

For implementation, see the [Energy Station wire protocol](REFERENCE.md#lora-wire-protocol),
[point-to-multipoint topology and airtime](REFERENCE.md#lora-point-to-multipoint), and
[ESP32-C3 gateway handoff](REFERENCE.md#c3-gateway-handoff). An installation with several nodes shares
one RF channel and airtime budget. Set unique node IDs within a network, and measure coexistence under
active Wi-Fi and radio traffic.

<a id="adaptive-lora"></a>

### Adaptive-LoRa v7 client

<p align="center"><img src="assets/adaptive-lora-sequence.svg" alt="Station and gateway exchange beacon, slot request, grant, encrypted data and signed bitmap using a matched profile." width="920"></p>
<p align="center"><sub><b>Figure 8.2</b> A signed gateway bitmap confirms receipt before the station saves its durable delivery cursor.</sub></p>


Adaptive-LoRa v7 gives clients scheduled transmit slots and confirms encrypted records with a signed
bitmap. The gateway is maintained in the separate Adaptive-LoRa repository.
[Adaptive-LoRa protocol](REFERENCE.md#adaptive-lora-protocol)

<a id="adaptive-core-ownership"></a>

#### How it fits in the firmware

Only one protocol can own the SX1262. Core 1 reads the saved selection before creating the radio worker. With Adaptive selected, wire v1 exposes only a disabled status view. Invalid Adaptive settings leave the radio off. To erase credentials, save Energy Station v1 and restart first. Saving the selection alone does not stop a running Client.

| Part | Core | Responsibility |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, DIO1 interrupt, beacon tracking, slot timing, signatures and encryption through the upstream `RadioDriver`, `SecureLink` and `MulticlientLink` |
| Adaptive section of `main.cpp` | 1 | Protocol record, credential storage, archive reads, record selection, delivery cursor |
| `adaptive_lora_sender.h` | 1 | Offer, retry and stop rules, tested natively |
| `adaptive_lora_web.cpp` | 0 | Dashboard routes and the `adaptiveLora` status object |

Core 0 never opens NVS. Core 1 reads the credential once at boot, validates it and hands a copy to the
radio task, where an in-memory storage adapter serves it to the upstream `NvsConfigStore` and
`SecureLink` loaders. Those loaders remain the authority on whether the credential is usable. The radio
task runs at priority 5 so that HTTPS handshakes and dashboard work on core 0 cannot delay a slot, and
it yields every millisecond. Interrupt completion times are latched by the upstream driver, so this
polling period does not move slot timing.

<a id="set-up-a-station"></a>

#### Set up a station

1. In a trusted computer terminal use upstream `tools/secure_provision.py` at `c95ee94` with `--workload application`, a 32-byte ceiling and the approved site RF profile. Generate CSV files in a private directory outside the repository. The default synthetic workload is rejected.
2. Provision the gateway with `gateway-1.csv` using the Adaptive-LoRa procedure. Never copy that file to a station. It holds the network signing key and every client key, and the station refuses it with `gateway_credential_refused`.
3. Open the station dashboard, go to **Adaptive-LoRa v7**, choose that station's `client-<id>.csv` and select **Store credential**. The dashboard then shows the network, gateway and node IDs and a short tag. Compare the tag with another station of the same generation if you need to confirm that both came from one run.
4. Select **Adaptive-LoRa v7** as the protocol, choose the live kWh option and select **Save protocol**. Use **Restart device** in **Storage and restart**, or press RST. After restart the Adaptive-LoRa panel shows the active protocol. To use the Energy Station v1 radio controls again, save **Energy Station v1** and restart.
5. After the reset, the link phase changes from **Searching for the gateway beacon** to **Synchronised with the gateway** once the gateway is running and in range. Checkpoints and hourly gas records then move from the archive to the gateway.

Keep a table that maps each client ID to the website `device_id`, `meter_id` and `meter_profile` of that
station. The gateway needs it to forward records to the website. See
[Connect a station to the website](#station-to-website).

<a id="what-the-station-sends"></a>

#### What the station sends

Each LoRa DATA slot carries one [application payload v1](REFERENCE.md#lora-application-payload) of at
most 32 bytes, the per-client ceiling of the upstream build.

- **Power mode** sends every recorded checkpoint after the delivery cursor, oldest first, within the same 30-day window as the HTTPS uploader.
- **Gas mode** sends every recorded hourly gas record after the cursor, within the 62-day gas retention.
- **Live kWh** follows the active path in power mode. Durable checkpoints take priority. Each path keeps its own delivery cursor, so the website can receive a stored record through either one and deduplicate it.
- **Alternating transports.** The Heltec V3 runs one path per boot when both are provisioned. On power-up it starts with Wi-Fi if the website header is compiled in and a station network is configured. Otherwise it starts with LoRa. On Wi-Fi, an accepted heartbeat counts as success while no durable record has waited more than 10 minutes for website acceptance. The station switches to LoRa when it has been up for the failure window and either no healthy heartbeat or the oldest unaccepted durable record reaches that window. An earlier heartbeat does not extend the record's deadline, but an accepted durable record restarts it, so a backlog that is still draining does not cause a switch. A record that the website refused, or that is held because the station clock is ahead of the website, does not cause a switch either, because LoRa ends at the same website. On LoRa, a missing Gateway Beacon or a durable record still waiting for Gateway acceptance triggers a Wi-Fi turn at the failure window. The station also tries Wi-Fi after 60 minutes on LoRa. After a failed Wi-Fi turn followed by a failed LoRa turn, the failure window advances from 10 to 20, 40 and at most 60 minutes. A successful turn resets it to 10 minutes. Only a software restart reuses the retained mode and backoff. If Adaptive-LoRa fails to start, HTTPS resumes immediately. The station selects Wi-Fi for the next software restart only when a station network is configured. The serial log records the boot mode and switch reasons. A switch waits while a scheduled capture is less than a minute away or its window is open. In gas mode it also waits up to 10 minutes for an hourly record that is not yet in flash.

A durable record stays in flight until the gateway's signed bitmap marks it accepted. Only then does the
station write the delivery cursor, with a verified two-bank LittleFS write. A missing or unknown result
re-offers the same bytes after 15 seconds, so a record is never skipped because of a radio outcome.
Three consecutive `NOT_ADMITTED` refusals stop delivery with `payload_not_admitted`, which means the
gateway build announces a smaller payload budget than the station expects. Live kWh is a snapshot and is
dropped instead of retried.

An accepted record means that the gateway's receive callback took it. It does not prove that the website
stored it, so the gateway must persist and forward records idempotently. Checkpoint and hourly gas JSON
built from the payload is byte-identical to the station's own HTTPS body, so a record that reaches the
website both ways is stored once. Live kWh event IDs differ by path: LoRa boot IDs have the top bit set
and HTTPS boot IDs have it clear.

<a id="read-adaptive-lora-status"></a>

#### Read the status

In the Adaptive-LoRa panel, **Active transport** shows the preferred path. **Last success** lists the age in seconds for the latest authenticated HTTPS success and the latest gateway ACK. A gateway ACK confirms receipt at the gateway. Check the website card to confirm that a relayed reading reached the website. These fields are under `adaptiveLora.delivery` in `GET /api/status`.

| Field | Meaning |
| --- | --- |
| `activeStack`, `storedStack`, `rebootRequired` | The protocol in use, the protocol after the next reset, and whether they differ |
| `credential.stored`, `credential.error` | Whether a valid client credential is stored, and why not |
| `link.phase` | `off`, `config_error`, `radio_error`, `searching`, `online` or `stale` |
| `link.error` | The upstream loader error, such as `security_invalid_record` |
| `link.gatewayAgeMs`, `link.rssi`, `link.snr`, `link.dataSf` | Age and quality of the last gateway frame and the current DATA spreading factor |
| `delivery.stream`, `delivery.cursorDay`, `delivery.cursorIndex` | Which archive is sent and the last confirmed record |
| `delivery.offered`, `accepted`, `retried` | Offer counters since boot |
| `delivery.transport`, `delivery.httpsAgeS`, `delivery.loraAgeS` | Preferred path and seconds since the last success on each path |
| `delivery.error` | `archive_read_retry`, `record_time_in_future`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` and similar |
| `link.stackFreeMin` | Lowest free stack of the radio task in bytes |

<a id="fixed-radio-settings"></a>

#### Radio profile

Match both RF profiles, BW 125 kHz, SF9 control, SF7 through SF10 DATA, CR 4/5, preamble 8, sync 0x12 and two-byte CRC. Missing site settings keep the radio off.

<a id="adaptive-build-dependency"></a>

#### Build dependency

This branch pins Adaptive-LoRa 0.3.0-alpha.1, wire 7, schedule 4. See [FRESHNESS / ROTATION](engineering/LORA_EXPERIMENTAL_V0_1_0.md).

<a id="adaptive-evidence-and-limits"></a>

#### Limits of the current evidence

All results come from host tests and the firmware build. No RF exchange between this firmware and a
physical Adaptive-LoRa gateway has been recorded yet, and gateway forwarding to the website is a
separate step in the Adaptive-LoRa repository. Stock NVS is not encrypted, so anyone with physical flash
access can read the client key, as with the other credentials on this board.

<a id="adaptive-station-records"></a>

#### Station records

Three small records prepare the station for the Adaptive-LoRa client. They are defined and tested in
[`adaptive_lora_store.h`](../firmware/include/adaptive_lora_store.h), and the runtime above uses them.

**Stack selection.** Two NVS banks, `lstk_a` and `lstk_b` in the `fort` namespace, store the selected
LoRa stack, the telemetry policy and the telemetry interval, each with a generation counter and
checksum. The newest valid bank wins. When no record exists the station keeps Energy Station wire v1.
When records exist but none is readable, the station also keeps wire v1 and reports the damage, so a
corrupted record can never switch the radio to Adaptive-LoRa by accident.

| Field | Values | Default |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Telemetry policy | off, only while HTTPS is offline, always | only while HTTPS is offline |
| Telemetry interval | 10 to 1440 minutes | 10 minutes |

**Client credential.** Upload only the schema 3 and AL08 Client CSV. Core 1 stores both blobs in one verified `alora_sec/client4` record and the generation and session floor in `floor4`. Legacy records stay available for rollback. Explicit erase removes both versions. Never upload the Gateway CSV.

**Delivery cursor.** A 24-byte record remembers the last durable record that the Adaptive-LoRa link
accepted, separately for power checkpoints and gas hourly records. It stores the stream, day, slot or
hour, a sequence number and the credential identity, which combines the network, gateway and node IDs
with the generation. A cursor written under a different credential is ignored, so a new credential
starts its delivery history again. The website deduplicates re-sent durable events by `device_id` and
`event_id`, which makes that repetition safe.

A gas cursor older than the retained window resumes from the oldest available hour. Use chapter 6 to
plan an export before an extended outage. An out-of-contract power checkpoint stays local and increments
skippedInvalid.

<a id="data-integrity"></a>

## 9. Data integrity and recovery

<p align="center"><img src="assets/storage-pipeline.svg" alt="Core 1 capture, NVS readback, LittleFS staging and promotion, recovery slots and all-0xFF initialization." width="920"></p>
<p align="center"><sub><b>Figure 9.1</b> Core 1 writes a CRC checkpoint through verified NVS and LittleFS paths and preserves recovery candidates across reboot.</sub></p>


<a id="storage-after-a-power-cut"></a>

### Storage after a power cut

<p align="center"><img src="assets/power-recovery.svg" alt="CRC capture, verified persistence and candidate selection after a restart." width="920"></p>
<p align="center"><sub><b>Figure 9.2</b> Restart recovery preserves valid checkpoints and starts a new continuity interval.</sub></p>


After a power cut, check the storage status and export any recovered records before maintenance. At boot
the logger checks CRCs and recovers an intact saved copy. A reading still in RAM or a write interrupted
by the outage can be lost. NVS and LittleFS store separate copies on the same flash chip. Recovery
requires at least one intact copy.

The essential data is the ten-point daily cumulative-kWh log. Each capture keeps its actual
request/response timestamps, raw counter, engineering value and meter/ratio identity. Captures are not
inferred from a browser's last displayed number. The earlier nine consumption intervals remain a
separate legacy analysis.

<a id="configuration-and-archive-recovery"></a>

### Configuration and archive recovery

Meter and Wi-Fi configuration now use generation banks with readback and explicit degraded-copy status.
Fresh units wait for a confirmed meter save, and stale staging cannot roll back a newer archive or
replace conflicting immutable points. The inner payloads and capture schema stay compatible. See
[fleet readiness](VALIDATION.md) for migration, downgrade and first-installation limits.

<a id="findings-corrected-in-340"></a>

### Findings corrected in 3.4.0

| Finding | Previous exposure | Corrected behavior |
| --- | --- | --- |
| NVS capture save checked only the returned byte count | An inconsistent write could be called durable without readback | Compare exact stored length and bytes before setting the verified marker |
| A valid staging file could be opened again with truncation | Another outage during rewriting could destroy the newest staging copy | Validate and promote recoverable staging before reusing its name |
| Backup promotion trusted an existing canonical file | A corrupt canonical file could replace a valid backup | Validate existing copies and quarantine rejected files under bounded `.bad` names |
| File recovery returned the first valid copy | A newer valid alternate could be overlooked | Compare valid day, revision and generation |
| Invalid meter settings could fall back to defaults | A valid response at a guessed address could be interpreted under the wrong profile | Pause production until verified settings are saved, retaining log, web and diagnostics |
| Legacy restore checked size, magic and CRC only | Non-finite values or inconsistent completion flags could pass structural checks | Validate day, numeric values, boolean representations and interval quality |
| Some setting writes lacked consistent readback | A RAM change could be mistaken for verified persistence | Apply bounded write/readback verification and report failures |

Meter registers, immutable profile IDs, schema-1/2/3 capture readers, CT/PT conversion and the capture
schedule are unchanged. LoRa settings use a separate versioned two-bank record.

<a id="capture-and-persistence"></a>

### Capture and persistence

Core 1 admits a capture only after the normal FC03 transport and selected profile validate the sample.
Its request and response must fit the five-second scheduled admission window. A captured point is
immutable for that day.

The owner serializes the explicit 446-byte schema-3 record with CRC16. It writes NVS and compares the
readback. It also writes `/capture.pending`, flushes it, checks its exact bytes, validates existing
alternatives and promotes the new file to `/c<day>.bin` using a backup. The promoted canonical record is
validated again before its backup is removed. A failed final validation leaves the backup available. A
valid pending record is rescued before its staging name is opened again. A previously quarantined
invalid file can stop promotion rather than being overwritten. Invalid `/capture.pending` is now moved
to the first free bounded `.bad` through `.bad9` name before any new truncating write. Exhausted names
or failed rename stop the write without erasing forensic evidence. Another verified copy can still
preserve the capture, while storage remains degraded until recovery succeeds.

A capture is marked durable when at least one current saved copy passes this path. NVS/file status and
the boot recovery source are exposed separately. A successful flash acknowledgement and readback cannot
prove that the supply will remain within specification immediately afterward. This is a verified
software state, not a hardware power-loss guarantee.

<a id="checkpoint-retention-and-recovery"></a>

### Checkpoint retention and recovery

Core 1 exclusively mutates captures and writes Preferences. Each day is encoded as a 446-byte schema-3
record with an explicit little-endian schema, schedule marker, day/revision/generation fields, ten
fixed-size rows and CRC16. Encoding does not depend on C++ structure padding. Captured rows retain the
request/response UTC times, raw counter, cumulative value, serial metadata, ratios and continuity
generation. Decoding checks CRC, schema, calendar, timing bounds and the stored value's agreement with
its source.

A changed record is written immediately to the `captures` NVS key and `/c<day>.bin` in LittleFS. A
flushed temporary file is verified before installation, and the existing backup-preserving rename policy
retains a recoverable copy on failure. Boot recovery compares valid NVS, archive, backup, temporary and
previous-day records. Corrupt data does not trigger automatic formatting.

If the filesystem cannot archive a completed day, one previous day can be pinned under `capture_prev`
while a new current day uses `captures`. A further rollover is blocked if it would overwrite that
unarchived previous day. The UI reports storage attention and retains available records for download.
Failed storage is retried, while identical successful NVS records are not rewritten on each retry.
Successful archival applies the documented 31-day retention range.

If a stored checkpoint exceeds the upload contract's limits, the website would reject it permanently.
HTTPS and Adaptive-LoRa therefore leave that record local, report `power_checkpoint_payload_invalid`
(HTTPS) or increment `skippedInvalid` (Adaptive-LoRa), and continue with the next checkpoint so later
records are not blocked. The local record remains available for CSV export.

An upgrade preserves the legacy `day` NVS record and `/d<day>.csv` files. The physical format
confirmation after a filesystem mount failure erases filesystem archives, including checkpoint days, so
export available records before using it. NVS and filesystem power-loss behavior still require the
on-board acceptance checks in [COMMISSIONING](#commissioning-evidence).

<a id="restart-and-a-multi-day-outage"></a>

### Restart and a multi-day outage

Recovery examines NVS, canonical files, backups and flushed staging. The boot index now checks up to
4,096 directory entries and keeps the newest 64 unique archive days irrespective of listing order.
**A 65th distinct day is always reported as incomplete, including when it sorts newer than all indexed days**.
An incomplete scan, more than 64 distinct production days or unavailable filesystem lock fails closed
and blocks capture-day advancement **and archive file writes**, preserving files and independently
verified NVS captures rather than guessing which archive is newest. It rejects truncation, bad CRC,
non-finite energy, invalid source/ratio metadata and out-of-window timestamps. The newest valid
day/revision/generation is restored with sampling continuity broken. Completed captures stay completed,
while elapsed uncaptured windows become missed. Late readings cannot backfill a scheduled value.

Before rollover, the current day must reach the archive or a protected previous-day NVS slot. One
previous day can wait there during a filesystem failure. When both recovery slots are occupied, another
rollover is blocked to protect earlier unarchived data. A prolonged storage failure can therefore stop
new captures. Check backlog and recovery status before leaving the panel room.

A restored ACTIVE legacy interval becomes interrupted, not complete. Legacy interval NVS saves occur at
quality transitions and the existing five-minute cadence. The five-minute pass now verifies existing NVS
bytes and skips identical writes, repairing missing, damaged or changed records through the original
readback-verified write. Legacy CSV similarly skips an identical verified canonical file, but
short/corrupt files and leftover staging still use a bounded, readback-verified staging/promotion path.
This reduces redundant flash writes without delaying changed interval persistence. The latest
in-progress analysis can still lag RAM. Its CSV is a human-readable export with backup promotion rather
than an independently CRC-protected primary record. CSVs remain available for inspection, but are not
parsed to invent a trusted primary capture.

<a id="power-dips-and-hardware-limits"></a>

### Power dips and hardware limits

The pinned SDK enables brownout detection, and the main build rejects a configuration that disables it.
Boot output and the dashboard expose Espressif's reset reason. A reported brownout is that reset
classification, not a calibrated voltage trace or a history of every dip. A fast power cut may appear as
POWERON on the next boot. The DS3231 battery maintains the clock and does not power the ESP32 or finish
a flash write.

The confirmed board has no power-fail input or guaranteed hold-up energy. An interrupt cannot save data
after usable energy has gone. Stronger protection requires a stable supply and a hardware supervisor/UPS
with measured hold-up time at combined ESP32 Wi-Fi and radio load. A capacitor value alone does not
prove sufficient hold-up. See [radio supply wiring](#raw-lora-and-antenna) for SX1262 decoupling and
current margin.

Espressif documents
[NVS recovery after power loss](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/storage/nvs_flash.html),
including possible loss of the key being written. This does not remove flash wear, electrical failures
or voltage limits. Local exports and a gateway that durably stores validated records add recovery
options. A radio ACK alone does not prove a database commit.

<a id="verification-and-bench-acceptance"></a>

### Verification and bench acceptance

Native tests inject every truncation position in the 80-byte LoRa settings bank and 446-byte capture
record. They exercise dishonest success returns, readback corruption, generation selection, rejected
final readback with a preserved backup and failures between archive promotion operations with valid or
corrupt canonical copies. Existing tests cover bytewise corruption, immutable points, RTC rejection,
reboot continuity and protected rollover. These are fault models, not electrical simulations of the
flash chip.

For bench acceptance, export existing data and use a reference meter/counter. Power-cycle outside and
inside a capture window, then interrupt capture/settings saves at varied delays. After restart, compare
recovery source, verified-copy flags, raw/source fields and CSV. Recovery must match a complete saved
version or remain missing, without NaN, a manufactured zero or a false complete interval. Repeat with
full/unmountable storage and verify that earlier days remain protected. Use controlled low-voltage
supply tests to investigate dips, recording rail voltage and reset reason when adding the radio.

No physical power-cut, endurance, regulator-transient or RF test was performed by these software checks.
[VALIDATION](VALIDATION.md) records actual automated outcomes and pending hardware work.

<a id="cloud-ack-cursor-and-rtc-backward-day-repair"></a>

#### Cloud ACK cursor and RTC backward-day repair

When direct HTTPS uplink is enabled, a backward-day RTC repair now requires the uploader to report
`iot.cursorVerified=true`: the search for the persisted ACK cursor after boot must have an answer.
A cursor written under an earlier website registration counts as well, and so do two absent files.
`archiveReady=true` alone only means LittleFS mounted, not that the ACK was verified. If both cursor
files are damaged, uploads start again with the oldest stored record, so no unsent record can be hidden
and the repair is allowed. While a file cannot be read, the repair fails with
`rtc_recovery_ack_cursor_unverified`, preserving RTC and archives. Normal forward or same-day sync
and data acquisition are unaffected. The guard prevents an unverified cloud ACK from being interpreted
as day zero while the real one may still be readable. It does not change any on-flash schema or radio protocol.

<a id="dashboard-storage-recovery"></a>

### Dashboard storage recovery

When LittleFS fails to mount, the station redirects its home page to `/storage-recovery`, which works
without an OLED or buttons. The same controls are under **Device & records → Storage and restart** on
`/dashboard`. Use **Retry mount** first. If it succeeds, use **Restart device** to mount normally and
reconcile the archives with NVS before delivery resumes.

If the probe fails, check the partition table and back up any recoverable archives before choosing
**Format** and typing `FORMAT`. A failed mount probe normally unlocks Format. The boot classification
`no_superblock` also unlocks it. If formatting fails, run **Retry mount** again before requesting
another format. Wait for a successful format result before restarting. Formatting removes LittleFS power
and gas history and delivery cursors. It preserves settings, credentials and verified power checkpoints
stored in NVS. The firmware blocks maintenance near the active meter’s scheduled capture window. A
missing partition requires checking the flashed layout.

If a reset interrupts the format while LittleFS is writing its root metadata, the partition can be left
unmountable. Starting with 4.2.0-rc.5, the acquisition task leaves the task watchdog during the
dashboard format call and rejoins immediately afterward. The page shows **Formatting LittleFS…** and
pauses mount and format requests until the operation finishes.

Before formatting an unmountable volume, choose **Copy storage report** on the recovery page or Device
storage card. If the browser blocks clipboard access, select and copy the JSON displayed below the
button. Paste the resulting report into the support chat with the boot log and the last sketch and
partition scheme flashed. The signature hints can help distinguish LittleFS metadata from a possible ESP
app header. They do not establish which bytes are recoverable.

A partition that reads entirely as `0xFF`, which is what a full chip erase before flashing leaves, holds
no filesystem and no data. From 4.2.0-rc.3 the firmware checks the whole partition at boot and
initialises it automatically in that case. The boot log reports `initialized_blank_partition`. Any other
failed mount keeps the confirmed procedure above.

On a matching Heltec partition table, the regular PlatformIO upload writes below the LittleFS range. A
full erase, a filesystem upload, or a change in the location of the filesystem can explain a mount
failure after flashing. An interrupted normal app upload cannot partially erase the separate LittleFS
region. The reported repeated mount failures could not be tied to a particular upload without a field
log and flash evidence. Follow the [archive-preserving flash procedure](#building-and-flashing).

One hypothesis to check is whether another sketch was flashed with a different partition scheme. The
Arduino IDE default 8 MB scheme starts SPIFFS at `0x670000`, while the station expects LittleFS at
`0x610000`. Switching between schemes can change what occupies the station’s expected flash range.

The field case read from a station on 2 December 2026 looked like this: 479 of the 480 sectors were
erased, including blocks 0 and 1, and one sector at offset `0x5F000` held unstructured bytes. Blocks 0
and 1 hold the LittleFS superblock pair, so with both erased LittleFS has no entry point and nothing in
the partition is reachable. From 4.2.0-rc.5 the boot classifies this case as `no_superblock`, prints the
number of stray sectors and offers **Format** on the dashboard and the recovery page without a retry
first. The typed `FORMAT` confirmation is still required and nothing is formatted automatically. The
cause of the stray sector is unknown, because the pinned LittleFS formatter does not erase the whole
partition.

When LittleFS is unavailable, power checkpoint writes to NVS can continue subject to the rollover limits
above. Gas history cannot be saved to flash. Up to six hourly records wait in RAM while a flash write
fails, and they are lost on reboot. When a seventh arrives, the oldest is given up and the serial log
names the hour.
A configured HTTPS uploader can still report authenticated presence when connected, with archive
delivery paused. Adaptive-LoRa pauses durable history and cursor updates while its configured live
telemetry policy still applies.

<a id="physical-initialization"></a>

### Physical initialization

For a confirmed empty partition after a mount failure, reset with USER released. Press USER during the
startup animation and keep holding through the five-second confirmation. Release before the timeout to
cancel. Formatting erases LittleFS archives. NVS settings are stored separately.

<a id="diagnostics-and-troubleshooting"></a>

## 10. Diagnostics and troubleshooting

<p align="center"><img src="assets/troubleshooting-tree.svg" alt="Seven symptom branches with next checks and a note about interpreting UART silence." width="920"></p>
<p align="center"><sub><b>Figure 10.1</b> The first observed failure directs checks for meter, scaling, network, website, LoRa or build problems.</sub></p>


<a id="diagnostic-console"></a>

### Diagnostic console and serial defaults

<p align="center"><img src="assets/diagnostic-flow.svg" alt="Diagnostic commands and evidence flow between the browser, RTOS queues and the core-1 UART owner." width="920"></p>
<p align="center"><sub><b>Figure 10.2</b> Read-only diagnostic requests use the shared UART owner, and active diagnostic trials remain outside production records.</sub></p>


Start with the installed meter model and saved serial settings. Use the console to compare a known
register with the meter display, inspect timeouts, or capture the bytes from a failing request. For a
wider read-only survey or a named installation record, use [Meter discovery](#meter-discovery). The
examples below use Fort registers. [Meter profiles](REFERENCE.md#meter-profiles) ·
[Habuer field map](REFERENCE.md#habuer)

Firmware 4.2.0-rc.13 uses the same FortMeter/ModbusMaster source for normal reads, scanner probes and
the standalone sketch. The diagnostic console exercises the same reading path as production. Its default connection is manual direction on TX GPIO42, RX GPIO40 and direction
GPIO41, with a 2000 ms response timeout, 100 µs driver/receiver settling and 200 ms between requests.

The web console now also shows the current session settings and evidence counters, with structured
register and trial-setting controls. The primary-float preset prepares the same `primary` command
available to the standalone sketch. Use the [API map](#integration-map) and [connection steps](#reach-the-application) for dashboard integration.

<a id="first-run-at-the-panel"></a>

### First run at the panel

Enter each example through the **web Command input + Run command**, one command per submission.

1. Join **Midea Engineering-XXXXXXXXXXXX**, password **betahdijre12345**, open **http://192.168.4.1**, and confirm Firmware 4.2.0-rc.13 in the footer. In Meter setup, match the Fort CONi ID/baud/parity and select Manual direction for the confirmed DE-/RE installation.
2. Open **Diagnostic console**. Type `status` into the web **Command input**, then choose **Run command**. Read the printed ID, format, direction and timings before starting a test. These command lines are device input, not messages for a support chat.
3. Enter `intermediate` as a new command and choose Run command. This sends the manual's phase-A current request at `0x0058`, two registers, and prints TX/RX plus the ModbusMaster result. At ID 1 the request bytes are `01 03 00 58 00 02 45 D8`.
4. Enter `diagnose` separately when a wider record is needed. It first observes RX without TX for three seconds, then tries the selected probe and the configured raw register plan, including energy/ratio decoding when enabled. A silent first address does not prevent the later plan entries from running.
5. Wait for `[REPORT_END]` in **Device diagnostic output**, then choose **Download output**. Keep that TXT file. If requesting analysis, copy the resulting OUTPUT or file to the support chat rather than pasting log labels back into Command input.
6. Choose **Resume measurement** after testing. Confirm that the maintenance warning disappears and the saved production connection returns before leaving the panel.

An active UART test enters maintenance, pauses RTC/interval sampling and interrupts continuity for the
current interval, while preserving completed intervals. Its settings and values remain in RAM. Closing a
panel or browser does not resume recording, so reopening the dashboard is the way to check whether a
session remains active. Read-only `status`, `report`, `help`, `compare` and `plan show` can inspect
retained information without entering maintenance.

<a id="read-the-transaction-result"></a>

### Read the transaction result

| Output | Meaning and next action |
| --- | --- |
| `0x00 OK` and `[VALID_RESPONSE]` | ID, FC03, count, captured length and CRC passed, compare the returned value with the correct Fort display. |
| `0x01` to `0x04` with `[COMM_VALID_EXCEPTION]` | A matching CRC-verified exception arrived, the requested data was not read, so inspect the address/count and meter support. |
| `0xE0 WRONG_SLAVE_ID` | The received prefix belongs to another ID or is malformed, inspect HEX rather than treating it as a Fort reply. |
| `0xE1 WRONG_FUNCTION` | The received function differs from FC03 or its exception form. |
| `0xE2 RESPONSE_TIMEOUT` | No complete response arrived before the deadline, partial RX can also end in this status. |
| `0xE3 CRC_ERROR` | The captured response failed integrity, including exception CRCs. |
| `0xE4 ABORTED` | Stop/resume interrupted the wait and no reading was accepted. |
| `0xE5 LOCAL_UART_ERROR` | The local driver or byte write failed, so the transaction cannot assess the external path. |
| `0xE6 INVALID_FRAME_LENGTH_OR_ECHO` | The requested shape did not match, or the complete request was echoed back, nothing is stripped. |
| `0xE7 RX_OVERFLOW` | Input exceeded the bounded capture/receive limit and was rejected. |

RX bytes, CRC errors and BREAK events are observations of the local UART path. None alone proves that
the Fort replied or that a module is powered and healthy. With A/B disconnected, received activity is
local to the remaining circuitry. Conversely, a slave may remain silent until requested, so passive
silence does not prove a failed component. The output preserves that uncertainty instead of converting
it into a hardware verdict.

<a id="choose-a-bounded-test"></a>

### Choose a bounded test

Enter each command below
**one line at a time in web Command input and choose Run command for that line**. Address arguments are
hexadecimal PDU addresses and quantities are 16-bit words. No 40001 offset is added.

| Purpose | Command |
| --- | --- |
| Repeat the manual current example | `probe 0058 2`, then `intermediate` |
| Read voltage, power or frequency directly | `reg 0042 2`, `reg 006A 2`, `reg 0080 1` |
| Inspect the secondary energy counter | `reg 0082 2` |
| Compare primary float word orders | `primary` |
| Observe RX without sending a request | `listen 5` |
| Inspect weak-pull response at the TTL input | `rxcheck` |
| Print retained evidence without another request | `report` |
| Stop a running test and older queued work | `x` or Stop test |
| Restore saved production settings and recording | `resume` or Resume measurement |

Runtime configuration includes `id 1`, `baud 9600`, `parity N`, `pins 40 42` (RX, TX),
`direction manual`, `settle 100`, `gap 200`, `timeout 2000` and `interval 2000`. `direction auto` is
available for an actual automatic-direction circuit. It is not a way to operate a manual transceiver
without its DE-/RE wiring. The diagnostic pin guard excludes the direction pin while manual control is
selected.

The raw plan accepts `plan clear`, up to eight `plan add ADDRESS WORDS` entries, and `plan show`. The
energy view accepts `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal` or `order swap`, and
`decode on/off`. Those overrides affect only the test session. The manual's energy-length inconsistency
can be investigated with one/two/three-word raw reads, but a primary float must not be reinterpreted as
a secondary integer simply because one value looks plausible.

<a id="search-connection-settings"></a>

### Search connection settings

Enter each example through the **web Command input + Run command**, one command per submission.

The production scanner starts with the saved baud/parity/direction and the selected ID range, using
`0x0058/2` by default. A valid data/exception result is repeated before being offered. Apply result
saves the reader's connection and leaves energy/ratio checks to normal acquisition. Discovery does not
authenticate a meter model or validate the physical energy scale.

At the default two-second timeout, 16 silent IDs take roughly 35 seconds including request spacing. A
full 18-format matrix over 1 to 247 takes about three hours when silent, so start with the actual CONi
settings or a narrow range. Console lists can be restricted with `range 1 16`, `scanmode current`,
`bauds 9600 19200`, `parities NE` and `scan`. Issue `x` to cancel during a wait. A production scan and
active console test never own UART concurrently.

<a id="follow-the-meter-pipeline"></a>

### Follow the meter pipeline

1. In **Meter setup**, match the model, address and serial format on the meter. Use **Manual direction** with the Rev.5 GPIO41 circuit. A narrow scan of the known ID is the quickest connection check. A Fort probe uses FC03 at `0x0058`, two words. A data or exception frame must repeat with valid CRC before the scan offers a candidate. Energy acceptance is checked separately by the selected profile. [Power profiles](REFERENCE.md#meter-profiles) · [Discovery](#meter-discovery)
2. Open **Diagnostic console** to see the actual UART settings, responses and errors. For a direct read, enter the hexadecimal PDU address and one to three words in **Read a register directly**, then select **Read raw words**. The **Primary float** preset prepares `primary` in the web **Command input**. Select **Run command** to compare ABCD and CDAB.
3. Use the web **Command input + Run command** for supported commands such as `status`, `report` and `help`. These inspections leave recording active. A raw read or change to trial settings enters maintenance and breaks interval continuity. **Stop test** interrupts the test. **Resume measurement** restores saved production settings and pins. Download the output before leaving and copy the resulting **OUTPUT** to the support chat if needed. [Command reference and field recipes](#diagnostic-console)

<a id="live-communication-and-process-monitor"></a>

### Live communication and process monitor

The communication view follows queued and completed TX, the first RX byte and the transaction result.
The 32-event ring exposes sequence gaps. These events measure software observations. For replay pacing
and actual timestamps, see [Reading the communication diagram](#reading-the-communication-diagram).

Device & records contains the process monitor, which samples non-idle core state and displays heap, task
priority/state and stack high-water values. It polls only while open, as do the detailed log panels.
Stack minima are historical headroom, and tick samples are not instruction-time accounting. Use them to
find pressure before performing on-device load and endurance tests.

<a id="reading-the-communication-diagram"></a>

### Reading the communication diagram

Open **RS485 activity** to see UART1, the transceiver, and the meter. TX moves toward the meter. An
observed RX frame travels back, with amber marking a failed validation. A timeout shows the request
alone. The DE and /RE labels show last observed software direction. The event ring carries actual device
timestamps and retains 32 events.

The browser reads up to eight events per page every 500 ms, with faster backlog catch-up and a
1.2-second retry after a failed request. A failure to retrieve events concerns the browser-to-device
link. Use an actual raw capture to diagnose the bus.

The replay slows an observed exchange to about 3.2 seconds and finishes before taking the newest pending
transaction. Actual timestamp differences are shown below the replay. Initial history, sequence gaps and
orphan replies cannot start a replay. Reduced motion disables replay and rolling numerals.

<a id="serial-monitor-alternative-in-the-main-firmware"></a>

### Serial Monitor alternative in the main firmware

Open **Arduino IDE/PlatformIO Serial Monitor at 115200 baud with Newline**. Type `debug` into
**Serial Monitor INPUT** and press Enter/Send to enter maintenance, then type `status` and
`intermediate` as separate input lines. `x` stops a test and `resume` restores normal measurement. The
same resulting OUTPUT may be copied to the support chat, and the web log can be downloaded even when USB
is not attached.

<a id="paired-physical-observations"></a>

### Paired physical observations

Enter each example through the **web Command input + Run command**, one command per submission.

`check connected`, `check isolated` and `compare` retain user-labeled captures with matching settings
and completion guards. Only use those labels when you actually change A/B at the module between
captures. Do not run both on an unchanged physical connection and interpret them as automatic cable
detection. The [eight field recipes](#choose-the-test-by-the-observation) provide bounded variations for
passive RX, format search, raw-map and word-order checks.

[Habuer field-reference diagnostics](REFERENCE.md#habuer) use the same console and transport. Select the
profile before reading or scanning.

ADL400 uses the owner-tested total counter and provides the one-shot `adl400` comparison report.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="meter-discovery"></a>

### Meter Lab and saved devices

<p align="center"><img src="assets/meter-discovery.svg" alt="Probe plan, serial sweep and reply evidence feed operator verification and the saved-device registry." width="920"></p>
<p align="center"><sub><b>Figure 10.3</b> A bounded read-only survey provides communication evidence for a later, explicit profile decision.</sub></p>


Use discovery to find an RS485 address that answers read-only FC03 or to save a named installation in
flash. Select a production profile only after confirming the installed model and comparing the readings.
A valid reply provides address and transport evidence. The profile specifies register meaning and
engineering units.
[Modbus application specification, section 6.3](https://modbus.org/docs/Modbus_Application_Protocol_V1_1b3.pdf)

<a id="run-a-survey-from-the-esp32-website"></a>

### Run a survey from the ESP32 website

Open **Meter setup → Meter discovery and saved devices** on the local dashboard. The normal meter
connection form remains the place to choose a documented production profile. Opening the discovery panel
or downloading a report does not pause measurement. **Start discovery** is an active maintenance
operation and interrupts interval continuity until the saved reader is restored.

1. Begin with the installed slave ID or a small range. **Current format** uses the saved baud, parity and one stop bit, so known communication settings avoid an expensive search. The direction circuit follows the saved manual/automatic choice, with the installed GPIO42/40/41 (TX/RX/DIR) manual circuit remaining the default.
2. Review **FC03 probe plan**. It uses hexadecimal PDU offsets in `HEX:WORDS` pairs, separated by commas, with no 40001 adjustment. The generated default plan contains the built-in contact and energy signatures, plus CT/PT queries only for profiles that require them. Its eight queries cover Fort, Acrel and Habuer. Edit the whole plan for a different manual, for example `0000:1,0100:2,0102:2`. Up to eight unique queries of one to three registers fit the bounded capture buffers.
3. Set the response timeout between 150 and 3000 ms. The initial 350 ms is a survey setting, while normal production retains its established 2000 ms response timeout and 200 ms request spacing. Raise the survey timeout for a meter whose documented response is slower. A silent query does not stop the remaining queries for that candidate.
4. Choose **Start discovery**. The task tries each query, confirms a matching data or exception response with a second request and completes the candidate's plan before publishing a finding. It continues looking for other candidates instead of stopping at the first slave. Up to four complete findings are retained in RAM, after which the run stops and the previous production reader returns.
5. As soon as the desired finding appears, choose **Stop discovery** if the remaining range is unnecessary. Completed findings remain available, while the unfinished candidate is retained only as an investigation record in the report. There is no need to wait for the full range before saving a completed finding.
6. Inspect its captured frames and enter an **Installation name**, an **Operator supplied model** and optional **Development notes**. Keep **Unknown / observation only** when the model or register meaning is unresolved, then choose **Save finding to flash**. Saving evidence does not change the production connection.
7. To use a known meter, explicitly bind the finding to its documented production profile and confirm that the manual, transformer ratios and import-energy LCD have been checked. **Use for measurement** is available only when the selected profile's contact/energy queries and any required ratio query each returned two accepted data frames, the serial rate fits that profile and one stop bit is used. An exception-only discovery remains useful evidence but cannot satisfy those checks.
8. Download **Development report** before starting another survey. A new run replaces the previous unsaved findings, while named records stay in flash. The JSON export includes both saved records and the latest failed or incomplete candidate. Keep a copy outside the station when collecting evidence for a new driver.

The first four saved records fit the local registry. Remove an inactive record after exporting it when
another slot is needed. The active reader cannot be removed. Selecting another saved reader, even with
identical baud, ID and profile, interrupts continuity and stores that reader's distinct ID with
subsequent checkpoints.

<a id="search-bounds-and-interpretation"></a>

### Search bounds and interpretation

The broad matrix covers eight rates: 1200, 2400, 4800, 9600, 19200, 38400, 57600 and 115200 baud. It
combines N/E/O parity with one and two stop bits and prioritizes the configured ID. The current-format
path searches only the saved serial format. A large silent matrix can take hours because every query has
a response deadline and bus-spacing cost. Progress counts completed query slots, while request-attempt
counters include confirmation and locally rejected attempts. They are not wire-level packet counters.

Only FC03 is transmitted. This is a general scanner for FC03-compatible Modbus RTU devices, not a claim
that every power-meter protocol can be discovered. A device that requires FC04, a vendor handshake,
another baud outside the configured matrix or unsupported framing can remain silent. The tool does not
read FC43 device identification, reset devices, alter addresses or write meter configuration. A valid
exception is evidence that a slave answered, while a timeout alone cannot distinguish a disconnected
module from a silent or differently configured meter.

The transport still requires the expected slave ID, function, byte count, frame length and CRC. It
rejects request echoes, extra bytes and overflow without stripping a prefix to manufacture a plausible
response. Discovery consumes that same validated result and does not introduce a second acceptance
parser. Captured bytes may be truncated at 16 per reply when an invalid input exceeds the fixed buffer,
in which case the report marks the capture as truncated.

Address-set hints mean that the current, energy and ratio addresses of a built-in profile returned data.
They do not establish identity or units. The website can display U16 words, U32/I32 interpretations and
both normal/swapped float candidates for the first two words. These are unscaled developer views and
never enter the checkpoint tracker. Each probe retains the first reply and its confirmation so a
changing value or a data/exception disagreement stays visible.

Attempt durations include request spacing, UART-driver waits and response processing. They are not exact
RS485 propagation latency. The report records the boot identifier, run identifier, monotonic elapsed
time and a whole-second RTC reference when available. That RTC reference is the task's time before its
final probe, not an atomic timestamp for every returned register. No report claims to measure A/B
voltage or prove the health of an external transceiver.

<a id="named-records-and-flash-recovery"></a>

### Named records and flash recovery

Each saved entry retains a stable 16-bit ID, the operator's name/model/notes, explicit profile binding,
verification flag, serial format, direction and complete probe evidence. Names allow 31 printable ASCII
characters, model labels 39 and notes 63. Blank or control-character names are rejected. Names and
models remain operator declarations, while raw observations stay separate. An identical save request for
the same completed finding is idempotent and does not allocate another ID or write flash again.

The registry is explicitly serialized with a version and CRC16 into two alternating NVS banks,
`meters_a` and `meters_b`. A new bank is read back and compared before it replaces the running registry.
Boot selects the newest valid generation and retains the other bank for recovery. Both invalid banks are
preserved for investigation and new writes are blocked rather than resetting the registry automatically.
This storage is independent from the LittleFS checkpoint archive, and no automatic format or erase is
introduced.

A separate CRC-protected `meter_seq` record reserves the next ID before a registry bank is written.
Losing the newer bank therefore cannot cause its IDs to be reused after falling back to an older bank.
Reservation can leave a gap after a failed write, which is intentional. IDs are never silently wrapped.
The 16-bit namespace stops accepting new entries when exhausted, while existing saved records and
exports remain readable.

Production settings use a separate explicit 16-byte record containing the selected saved ID and a CRC.
The previous v1/v2/v2.5 records are decoded and migrated without changing their documented Fort/Acrel
meaning. If a saved ID no longer resolves to a compatible verified entry after recovery, the station
reports configuration attention and does not silently attribute measurements to a different named
device.

Checkpoint schema 3 stores the saved meter ID in each 42-byte row, producing a 446-byte day record.
Schema 1 and 2 remain readable at their original 426 bytes and receive saved ID zero because they
predate named inventory. Completed rows are retained. Optional differences compare saved ID as well as
profile, serial settings, ratios and continuity generation. The CSV adds `saved_meter_id`, and the table
shows that ID beside the profile. Removing a registry entry does not delete historical checkpoint IDs,
but its human label is no longer retained in the four-entry registry, so export the development report
before removal.

<a id="standalone-arduino-investigation"></a>

### Standalone Arduino investigation

The [FortSerialDebug guide](#install-fortserialdebug) retains its path for compatibility. It uses the
same discovery controller and transport as production, with no NVS or filesystem writes from the
standalone sketch. In **Arduino IDE Serial Monitor**, select **115200 baud** and **Newline**. Type one
command at a time into Serial Monitor **INPUT**, then press **Enter/Send** for that line:

```text
range 1 16
scanmode current
timeout 350
discoverplan 0000:1,0058:2,0064:1,0082:2,000A:2,002C:3,008D:2
discover
discoveryreport
```

Use `x` or `stop` in the same Serial Monitor INPUT to cancel, then run `discoveryreport` again for
completed evidence. `scanmode matrix` enables the broad survey. `stops 1` or `stops 2` changes the
diagnostic current format explicitly. Raw `reg HEX WORDS` investigations can be performed after
selecting the desired baud, ID and parity. These remain trial settings and do not establish a production
energy map.

The same lines can be entered one at a time in the website's
**Diagnostic console → Command input → Run command**. Active console discovery interrupts recording, and
**Resume measurement** restores the saved production configuration. The named flash registry belongs to
the website discovery panel rather than the standalone INO. `status`, `report` and `discoveryreport`
inspect existing state without starting maintenance. Copy resulting **OUTPUT** or the downloaded report
to the support chat when requesting analysis. Do not paste output labels back into Command input.

<a id="discovery-modules-and-verification"></a>

### Modules and verification

[SerialSweep.h](../firmware/lib/FortMeter/src/SerialSweep.h) owns candidate enumeration and bounds.
[MeterDiscovery.h](../firmware/lib/FortMeter/src/MeterDiscovery.h) owns the editable plan, confirmation
policy, fixed-size evidence and lifecycle. The existing FortTransport/ModbusMaster stack owns
transmission and response acceptance. [meter_registry.h](../firmware/include/meter_registry.h) owns
record validation/encoding, while [meter_registry_store.h](../firmware/include/meter_registry_store.h)
owns the two-bank Preferences adapter and ID reservation.
[meter_lab_web.cpp](../firmware/src/meter_lab_web.cpp) owns HTTP parsing and report serialization
through callbacks, with no direct UART or Preferences access.
[meter_config.h](../firmware/include/meter_config.h) centralizes settings equality and migration.

Core 1 owns discovery, registry mutation and flash writes. Core 0 receives queue copies, serves the
report and sends bounded requests to the owner. Stop uses a separate atomic run token checked by the
cooperative transport service, so it does not wait behind an ordinary settings command. A stale run or
queued mode revision cannot save a result from a newer survey. The ordinary profile scanner clears an
old result when a new manual configuration is saved, and the Acrel ratio command uses the correct
two-word boundary.

Native tests execute the real ModbusMaster implementation and actual standalone INO, including
silent-first-probe continuation, exception-only findings, four-result capacity, stop handling, serial
framing changes, record CRCs, old settings/checkpoints, bank failure/recovery and ID reservation across
a lost newer bank. Browser tests use the actual embedded gzip arrays with simulated APIs for naming,
save/reload, profile activation, active-delete protection, export, stale-view retention, priority Stop,
languages and small-screen layout. Physical NVS power cuts, stack headroom, radio behavior and agreement
with real meters still need field acceptance. No software-only test is presented as that hardware
result.

ACR and APM use a two-query profile-specific initial plan in the web panel or after the corresponding
diagnostic profile command. The universal eight-query default retains the older three-profile
signatures. See [ACR/APM commissioning](REFERENCE.md#acrel-acr-and-apm).

<a id="install-fortserialdebug"></a>

### Install and run FortSerialDebug

In Arduino IDE, install the supplied **FortMeter-library-v4.2.0-rc.13.zip** through
**Sketch → Include Library → Add .ZIP Library**, then open `FortSerialDebug.ino`. The ZIP includes the
documented ModbusMaster 2.0.1+fort.1 source. Installing only the stock ModbusMaster library does not
supply its runtime service hooks. From a source checkout, copying the entire
[FortMeter folder](../firmware/lib/FortMeter) into your configured Sketchbook `libraries` folder is the
equivalent installation.

Select an ESP32-S3 board with 8 MB flash, PSRAM and USB CDC On Boot disabled, then compile/upload with
Arduino ESP32 3.3.11. PlatformIO is an alternative: from the repository-root **computer terminal**, run
`pio run -d examples/FortSerialDebug`, or add `-t upload`. It resolves the same local library
automatically. Neither route requires the React build to run this standalone sketch.

The sketch uses GPIO42 TX, GPIO40 RX and GPIO41 direction, a 100 µs settle on each direction change, a
200 ms request gap and a two-second response timeout. For a Habuer comparison, type `profile habuer` in
Arduino IDE Serial Monitor INPUT at 115200 baud with Newline, then press Enter/Send. Use `read` for the
four required reads or `deeper` for raw parameters and conversion. For ADL400, use `profile
acrel-adl400` through the same input and confirm the ID. The recipes assume Fort until you explicitly
select another profile. Copy the resulting OUTPUT to the support chat when requesting analysis.

<a id="sketch-wiring-and-timing"></a>

### Sketch wiring and timing

<p align="center"><img src="assets/rtu-timing.svg" alt="Fort energy request bytes above a schematic manual-direction exchange." width="920"></p>
<p align="center"><sub><b>Figure 10.4</b> The eight-byte FC03 request transmits while the driver is enabled, followed by a bounded reply wait.</sub></p>


Enter commands and the non-comment lines in recipe files one at a time in
**Arduino IDE Serial Monitor INPUT at 115200 baud with Newline**, then press **Enter/Send**. On main
firmware use the **web Command input + Run command**. Copy diagnostic **OUTPUT** to the support chat
when requesting analysis.

TX GPIO42 connects to DI, RX GPIO40 receives from RO, and GPIO41 connects to DE and /RE joined together.
The compatible module shares the ESP32's low-voltage supply/ground, with A going to Fort terminal 58/A
and B to 59/B. Terminal 70/COM is a switch-input common rather than RS485 ground. Use `direction auto`
only for a physical automatic-direction module, with no GPIO41 connection.

<a id="sketch-console-input"></a>

### Enter commands in Serial Monitor INPUT

Open **Arduino IDE Serial Monitor at 115200 baud and choose Newline**. Type `status` into
**Serial Monitor INPUT**, press Enter/Send, and read the resulting **OUTPUT** before continuing. Then
type `intermediate`, press Enter/Send and inspect the manual's current request at 0x0058/two words.
These lines are typed into the device console, not sent to a support chat.

For a wider test, type `diagnose` as another input line and wait for `[REPORT_END]`. Copy the resulting
OUTPUT, beginning at `[REPORT_BEGIN]` together with preceding settings/TX/RX, to the support chat if
requesting analysis. Never type those output labels back into Serial Monitor INPUT. On the main
firmware, the corresponding destination is **web Command input + Run command**, one line per click,
after opening Diagnostic console.

<a id="choose-the-test-by-the-observation"></a>

### Choose the test by the observation

Enter commands and the non-comment lines in recipe files one at a time in
**Arduino IDE Serial Monitor INPUT at 115200 baud with Newline**, then press **Enter/Send**. On main
firmware use the **web Command input + Run command**. Copy diagnostic **OUTPUT** to the support chat
when requesting analysis.

| Observation or purpose | Recipe |
| --- | --- |
| RX activity without sending requests | [01 passive RX](../examples/FortSerialDebug/cases/01-passive-rx.txt) |
| Exact echo or no valid response | [02 echo/reply](../examples/FortSerialDebug/cases/02-echo-or-no-reply.txt) |
| Search a bounded ID/format set | [03 serial matrix](../examples/FortSerialDebug/cases/03-serial-matrix.txt) |
| Separate a valid exception from readable data | [04 register exception](../examples/FortSerialDebug/cases/04-register-exception.txt) |
| Audit ambiguous register width without assuming energy | [05 raw map](../examples/FortSerialDebug/cases/05-raw-map-audit.txt) |
| Decode the secondary counter with explicit CT/PT | [06 configured kWh](../examples/FortSerialDebug/cases/06-configured-kwh.txt) |
| Compare configured timeout budgets | [07 timeout comparison](../examples/FortSerialDebug/cases/07-timeout-comparison.txt) |
| Compare integer word order explicitly | [08 word order](../examples/FortSerialDebug/cases/08-word-order-comparison.txt) |

The recipe comments name INPUT and OUTPUT destinations. For Serial Monitor, type/paste non-comment lines
and allow each test to finish. The bounded console can retain up to sixteen lines, while `x` interrupts
a wait and clears older queued commands. For the web console, enter each non-comment line separately and
choose Run command. Multi-line web paste is rejected to prevent ambiguous execution.

In the standalone sketch, x stops work while retaining trial settings and resume restores startup
defaults. In the main firmware, Resume measurement restores the saved production connection.

<a id="sketch-runtime-reference"></a>

### Sketch runtime reference

Enter commands and the non-comment lines in recipe files one at a time in
**Arduino IDE Serial Monitor INPUT at 115200 baud with Newline**, then press **Enter/Send**. On main
firmware use the **web Command input + Run command**. Copy diagnostic **OUTPUT** to the support chat
when requesting analysis.

| Setting or action | Example and meaning |
| --- | --- |
| Link | `id 1`, `baud 9600`, `parity N`, `pins 40 42` (RX then TX) |
| Direction and settling | `direction manual`, `settle 100`, `gap 200`, times are µs then ms |
| Response and poll timing | `timeout 2000`, `interval 2000`, milliseconds |
| Contact probe | `probe 0058 2`, then `intermediate` |
| Raw words | `reg 0082 2`, addresses are hexadecimal PDU values |
| Primary float comparison | `primary`, prints ABCD/CDAB candidates without selecting either |
| Raw plan | `plan clear`, `plan add 0080 1`, `plan show`, at most eight queries |
| Energy view | `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal/swap`, `decode on/off` |
| Discovery | `range 1 16`, `scanmode current/matrix`, `bauds 9600 19200`, `parities NE`, `scan` |
| Passive evidence | `listen 5`, `rxcheck`, `report`, `stats clear` |
| User-labeled comparison | `check connected`, physically change A/B, `check isolated`, `compare` |
| Repeated measurement and stop | `read`, `poll`, `x`, `resume` |

Invalid parameters leave the existing configuration intact. The manual direction pin is excluded from
UART trial pins. A full 4,446-candidate matrix at two seconds can take about three hours, whereas recipe
03 deliberately uses a smaller timeout/range. Start with the actual meter menu settings rather than a
full search.

<a id="sketch-read-the-result"></a>

### Read the result, then choose an action

`0x00` requires matching ID/function/count/length/CRC, while an exception is separately CRC-verified and
does not produce kWh. `0xE0`, `0xE1`, `0xE2` and `0xE3` retain ModbusMaster's wrong-ID, wrong-function,
timeout and CRC meanings. The integration adds cancellation/local-I/O/shape/overflow results at
0xE4 to 0xE7. [The main guide](#read-the-transaction-result) explains next actions for each result.

Passive silence cannot identify a missing, unpowered or defective module. When A/B is physically
disconnected, local RX activity is not a Fort reply, even when repeated request bytes produce repeated
noise. `rxcheck` only observes weak-pull behavior, and paired labels are operator assertions that
require a real physical change between matching completed captures. A valid transport result must still
be compared with the correct meter page before accepting scaling or float word order.

<a id="sketch-verification"></a>

### Boundaries and verification

The host suite compiles this actual INO together with the vendored ModbusMaster source and runs every
field recipe. PlatformIO also compiles the same library for the Heltec target. Those checks establish
software behavior, not the installed module's signal levels, DE-/RE waveform or meter-display agreement.
Record those separately using [COMMISSIONING](#commissioning-evidence).

For ACR/APM, enter `profile acrel-acr` or `profile acrel-apm` in
**Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, then Enter/Send**. The `read` result is a
RAM-only candidate. [ACR/APM commissioning](REFERENCE.md#acrel-acr-and-apm) explains manual
discrepancies and verification through the main firmware website.

Use `adl400` in **Arduino IDE Serial Monitor INPUT at 115200/Newline + Enter/Send**, or
**web Command input + Run command**, after selecting `profile acrel-adl400` and the installed slave ID.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="crash-diagnosis"></a>

### Diagnose an unexpected restart

This guide explains how to find out why a station restarted without a serial cable attached. From
4.2.0-rc.4 the firmware keeps three pieces of evidence across a restart: the ESP-IDF reset reason of the
current boot, a short boot history in NVS, and the ESP-IDF core dump that the SDK writes to the
`coredump` flash partition (`0x7F0000`, 64 KiB) when the CPU panics.

<a id="what-each-reset-reason-means"></a>

### What each reset reason means

The dashboard shows the reason under **Device → Restart and checkpoint recovery**, and `GET /api/crash`
returns it as `resetReason`.

| Reason | Typical cause | What to check |
| --- | --- | --- |
| `power_on` | Supply was switched on or interrupted | Normal after a power cut. Repeated entries without anyone switching power point to a loose connector. |
| `software_restart` | Dashboard restart, a settings change that requires a restart, or a recovery path | Normal when an operator asked for it. |
| `panic` | Firmware fault: failed allocation, invalid pointer, assertion | A core dump is normally stored. Download it and decode the backtrace. |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | A watched task missed its deadline or interrupts stopped running | Check the serial panic output and use the core dump to inspect task stacks. |
| `brownout` | Supply voltage dropped, usually during Wi-Fi or LoRa transmit bursts | Measure the 5 V supply under load and shorten or thicken the USB cable. No core dump is written. |
| `external_pin` | The RST button or the USB serial adapter reset the board | Normal while flashing or when a serial monitor opens. |

The boot history keeps the last eight reasons, newest first, together with a total boot counter. It is
stored in NVS under `boot_hist` with its own CRC. A damaged record restarts the history rather than
blocking startup.

<a id="heap-evidence-from-the-previous-run"></a>

### Heap evidence from the previous run

Once per second, the dashboard task saves a CRC-protected sample in retained RTC memory. It includes
uptime in seconds, free heap, the minimum free heap since boot, the largest free block in bytes, the
number of clients joined to the station AP, and the ID of the last API path dispatched. On a restart
with valid retained data, the Device tab shows the last sample and the station prints one
`[Boot] Previous run` line. The full sample appears as `previousRun` in `/api/crash` and as
`recovery.previousRun` in `/api/status`. The numeric `lastApiId` is accompanied by a fixed `lastApiPath`
without query parameters. A power-on reset discards the RTC sample, and a restart during startup or an
interrupted sample write can leave this field absent.

The station also prints `[Heap] free=... min=... largest=... main_free=... main_min=... main_largest=...
ap_clients=... uptime=...` every 60 seconds. The `main_` values cover main RAM only, while the first three
also include the smaller separate areas. `min` adds the lowest value of each area, and the areas can reach
their lowest values at different times, so the real minimum is equal or higher. `main_min` describes one
area and has no such uncertainty. Open **Arduino IDE Serial Monitor** at **115200 baud** and copy the resulting OUTPUT lines into
the support chat along with any reset and watchdog lines. The last sample describes heap state before
the restart. The largest block matters because an allocation can fail even when the total free space is
larger than the requested block.

After the first request of a kind, a `[HeapUse]` line follows for `https` and for `page`. It gives the
number of requests, free heap and largest block before and after the last one, the least free heap during
it (`min`) and the smallest value since boot (`least`), then the same two values for main RAM as
`main_min` and `main_least`. `min=0` means that another request was being
measured at that moment. A `[HeapUse] refused` line counts uploads and pages that had to wait, by cause:
`_low` for too little heap and `_busy` for another large user. `rescue` counts upload attempts with the
smaller reserve. An upload during which free heap falls below 16 KB also prints one `[HeapTLS]` line.
The first diagnostic command prints `[Heap] diagnostic log allocated`, and free heap stays about 16 KB
lower until the next restart. [Heap admission](REFERENCE.md#heap-admission) explains the limits.

During start, the station prints one `[HeapBoot] <stage> free=<bytes> used=<bytes>` line per stage in the
same **Arduino IDE Serial Monitor OUTPUT** at **115200 baud**. `used` is the heap taken since the previous
line, and a negative value means that heap was released. The usual order is `setup entry`, `display`,
`queues`, `storage mounted`, `access point`, `web routes`, `uplink task`, `acquisition task` and
`settings loaded`, followed by `station connected` and `first HTTPS session` when each happens for the
first time. The last tasks start on both cores, so their lines can change places, and `used` then
includes what the other core took in between. Copy all `[HeapBoot]` lines into the support chat when you
compare two firmware versions.

<a id="reading-the-crash-summary"></a>

### Reading the crash summary

`crash.elfMatch` compares the stored ELF prefix with the running build and reports `match`, `different`
or `unknown`. A different prefix identifies a dump from another build. A matching prefix identifies the
build, and the dump may still come from an earlier boot. The latest reset reason is reported separately.

When a valid core dump exists, the dashboard shows a **Stored crash record** panel with the task name,
the faulting program counter, the panic reason and the backtrace as one line of hexadecimal addresses.
The same fields are available as `recovery.crash` in `/api/status` and as `crash` in `/api/crash`.

To decode the backtrace you need the `firmware.elf` of exactly the build that crashed. The panel shows
the first 16 hex digits of that ELF's SHA-256 so you can match it against
`firmware/.pio/build/heltec_v3/firmware.elf` or the release package. On a computer terminal in the
repository, run:

```text
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <backtrace addresses from the panel>
```

The result lists the function and source line for each address. The first lines usually show the SDK
abort path, and the first line from `firmware/src` or `firmware/lib` is where the firmware fault
started.

After a task watchdog reset, the dump usually names an `IDLE` task as the running task. In the serial
panic output, look for the task listed under **did not reset the watchdog** when identifying which task
missed its deadline. Use its stack from the full dump to investigate where it was blocked.

<a id="downloading-and-erasing-the-core-dump"></a>

### Downloading and erasing the core dump

The raw core dump contains task stacks and other RAM contents, which can include fragments of
credentials that were in use at the moment of the crash. The station therefore only sends it to a client
joined to its own access point, and only with the current dashboard session token.

1. Join the station access point from a phone or laptop and open the dashboard at the AP address.
2. In **Device → Stored crash record**, select **Download core dump**. The file is named `coredump-<elf prefix>.bin`.
3. Keep the file private. Share it only with the person who maintains the firmware.
4. Select **Erase crash record** and confirm. The stored dump and its summary disappear. A valid previous-run sample remains visible.

The download and erase routes answer `403 ap_required` when the request arrives through the station's
client Wi-Fi interface. In dual mode, use the AP address even if your device has already joined the AP
network. The summary remains readable from either interface. If the download reports low memory, wait a
few seconds and try again. If it reports that the session expired after a reboot, reload the dashboard.

To decode the whole dump on a computer terminal, install the ESP-IDF core dump tool
(`pip install esp-coredump`) and run:

```text
esp-coredump info_corefile --core-format raw --core coredump-<elf prefix>.bin firmware/.pio/build/heltec_v3/firmware.elf
```

The report shows every task, its stack and the registers at the time of the fault.

<a id="crash-evidence-limitations"></a>

### Known limitations

A brownout or a hard power loss can stop the CPU before the SDK writes a core dump. The core dump
partition holds one record, and a later crash replaces it. Download the record soon after an unexpected
restart, then erase it so the panel only reports new faults. The SDK panic handler writes the dump. The
application keeps the one-second heap sample separately, so the sample can predate the request that
triggered a crash. If the server cannot reserve enough heap to parse the request, or the connection
drops partway through the transfer, the dashboard reports an incomplete download.

<a id="troubleshooting-table"></a>

### Troubleshooting by symptom

| Symptom | Possible cause or evidence | Action |
| --- | --- | --- |
| Dashboard unreachable or fifth phone cannot join | The IP or channel changed, the phone left the AP, or four clients are already associated | Read the OLED address, check the Wi-Fi mode and rejoin. Free one AP slot if needed. [Network recovery](#reach-the-application) |
| Dashboard works and the meter is offline | Serial format, slave ID, direction setting or A/B wiring may differ from the installation | Compare with the meter menu, save known settings and run a bounded read. [Console checks](#first-run-at-the-panel) |
| CRC-valid exception or an unexpected kWh value | Communication works for the probe, but the data address, model or scaling needs confirmation | Compare raw words and engineering values against the specific display page. [Power profile checks](#choosing-a-power-profile) |
| Capture marked Missed or hourly bar absent | Clock unavailable, maintenance, a missing read, storage failure or a totalizer discontinuity | Check the row date, live sample age, clock, alarm state and storage. [Power admission](#timing-and-admission) · [Gas hours](#hourly-records-and-alarms) |
| LittleFS fails to mount | Filesystem or partition layout needs inspection | Export recoverable data and collect the storage report. Follow the confirmed re-mount and format procedure. [Storage recovery](#dashboard-storage-recovery) |
| Enterprise authentication or DHCP stalls | Time, trust, credentials or lease failure | Read the authentication stage and retry from the recovery AP after checking the relevant setting. [PEAP setup](#peap-connection-steps) |
| Radio listens but remains unpaired | A driver can initialize before the gateway responds | Check the saved stack, channel, IDs, key and matching ACK at the gateway. [Raw LoRa link check](#check-the-installed-link) · [Adaptive status](#read-adaptive-lora-status) |
| Website shows Connected but values are missing | The heartbeat, live lease and durable receipts each have a separate status | Check the mode/profile, clock and freshness, then read the delivery counters. [HTTPS status](#read-the-station-status) |
| Station restarts under load | A brownout, watchdog or panic has different evidence | Record the boot reason, previous heap sample, supply voltage or private core dump as applicable. [Crash diagnosis](#crash-diagnosis) |

<a id="appendix"></a>

## A. Appendix

<p align="center"><img src="assets/modbus-fc03-frame.svg" alt="Hex bytes of FC03 request and reply for 0x0082, including CRC and ABCD decode to 123456." width="920"></p>
<p align="center"><sub><b>Figure A.1</b> A synthetic Fort exchange shows byte order, CRC placement and the decoding of two words into an unsigned counter.</sub></p>


<a id="integration-map"></a>

### Dashboard and local API map

| Web feature | HTTP path | Device owner and result |
| --- | --- | --- |
| SX1262 node parameters and pairing controls | `/api/lora/config`, `/api/lora/control` | Verified core 1 settings generation, bounded core 0 radio queues |
| Adaptive-LoRa v7 protocol, credential upload and erase | `/api/lora/stack`, `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Validated core 0 input, verified core 1 NVS writes, protocol applied after reset |
| Adaptive-LoRa airtime wait waiver | `/api/lora/adaptive/airtime/waive` | Operator attestation (`attestation=SILENT_ONE_WINDOW`); the radio worker applies it only before the first frame of the boot |
| Live measurements, quality, saved connection and Wi-Fi state | `/api/status` | Copied acquisition snapshot plus core 0 network state |
| Meter connection and confirmed scan result | `/api/config`, `/api/scan/start`, `/api/scan/cancel`, `/api/scan/apply` | Core 1 command execution, shared FC03 reader |
| Trial settings, raw reads, float comparison and diagnostic recipes | `/api/diagnostic` GET/POST | Core 1 FortDiagnostics, same FortTransport as acquisition and INO |
| UART direction and frame replay | `/api/uart` | Bounded software event ring, including sequence gaps |
| Passive raw transaction capture and export | `/api/trace`, `/api/trace/start`, `/api/trace/stop` | Bounded copied trace, without changing CRC acceptance |
| Core/task/heap observations | `/api/system` | Tick sampling and owned/idle task metrics |
| Network modes, custom AP IP and credentials | `/api/network` | Core 1 persistence, one-entry message to core 0 Wi-Fi state machine |
| Approve a changed PEAP leaf fingerprint | `/api/network/approve-peer` | Protected AP, exact fingerprint and verified core 1 write before reconnect |
| Nearby SSID scan and picker | `/api/network/scan` GET/POST | Core 0 asynchronous radio scan and bounded visible-network cache |
| OLED idle animation and startup sound | `/api/display` | Core 1 CRC-protected display preferences, core 0 playback |
| RTC synchronization | `/api/time` | Explicit operator action |
| Alarm mute | `/api/mute` | Toggle alarm on the device |
| Active meter mode, flow serial settings, gauge scale and alarm thresholds | `/api/meter-source` | Verified settings bank and queued UART handoff |
| Legacy RGB API | `/api/led` | Reports unavailable on Heltec V3.4 |
| Scheduled cumulative readings and checkpoint CSV | `/api/checkpoints` | Copied current/recovery day or CRC-checked bounded archive |
| Completed records and CSV | `/api/history`, `/api/export` | Bounded filesystem access with existing recovery rules |
| Storage re-mount, dashboard format and device restart | `/api/storage/retry`, `/api/storage/format`, `/api/device/restart` | Format requires typed `FORMAT` confirmation after a failed mount probe or boot classification `no_superblock`. Maintenance waits for power or gas capture windows to pass. |
| Read-only storage report | `GET /api/storage/inspect?token=…` | Use the current per-boot token from `/api/status` on either local interface. Returns the partition address and size, erased and programmed 4 KiB sector counts, the first programmed byte offset relative to the partition (or `null`), two 32-byte block prefixes in hex, and a signature hint. Returns HTTP 409 while storage is mounted, missing or busy. |
| Crash summary, core dump download and erase | `/api/crash`, `/api/crash/download`, `/api/crash/erase` | The summary and boot history are readable from either interface. Download and erase require the session token and a client joined to the station access point, because the dump holds RAM contents. See [crash diagnosis](#crash-diagnosis). |

HTTP 202 means the command was queued. Wait for the matching execution result to confirm the save. UART
ownership checks still apply at execution. Stop/Resume use a priority mailbox. Closing a detail panel
stops its polling. The browser shares one API socket through complete body reception with an
eight-second active deadline.

<a id="discovery-and-named-device-api"></a>

### Discovery and named-device API

The modular meter-lab adapter exposes the same queue-owned discovery and flash registry used by the
local panel. Read-only requests do not interrupt measurement. The operator workflow and limits are
documented in [Meter discovery](#meter-discovery).

| Route | Methods | Behavior |
| --- | --- | --- |
| `/api/meter-lab` | GET, POST | GET returns live evidence and named records, with `download=1` for JSON export. POST queues `start`, `save`, `select` or `remove`, with a completion ID. |
| `/api/meter-lab/stop` | POST | Priority stop for the exact discovery run. It uses a separate atomic token and does not abort an accepted POST. |

[Habuer field-reference diagnostics](REFERENCE.md#habuer) use the same console and transport. Select the
profile before reading or scanning.

[Acrel ACR/APM profiles and commissioning](REFERENCE.md#acrel-acr-and-apm) describe the additive IDs,
Float32 energy, manual conflicts and verified saved-device workflow.

ADL400 keeps one model choice and offers a diagnostic comparison preset without a source selector.
[ADL400](REFERENCE.md#acrel-adl400).

<a id="glossary"></a>

### Glossary

| Term | Meaning in this station |
| --- | --- |
| ACK | An acknowledgement. A radio ACK and a website receipt describe different stages of delivery. |
| AP, STA, SSID | The station's access point, its client connection to a router, and the Wi-Fi network name. |
| Checkpoint, bracket, continuity | A stored cumulative kWh observation, its actual request and response times, and the uninterrupted acquisition generation used to qualify differences. |
| CRC | A checksum used to reject corrupted Modbus frames or stored records. |
| CT and PT | Current and potential transformer ratios. Follow the profile to determine whether a secondary counter requires these factors. |
| FC03 and PDU address | Modbus Read Holding Registers and the zero-based address transmitted on the bus. |
| NVS and LittleFS | Flash settings storage and the device's local archive filesystem. |
| PEAP, RADIUS and leaf | The Enterprise authentication tunnel, its authentication server infrastructure and the server's end-entity certificate. |
| Raw LoRa, SX1262 and CAD | The station's direct radio option, the onboard transceiver and the channel activity check used before transmission. |
| Record cursor | The stored record position that a delivery path has acknowledged. |
| RTC, UTC, WIB and SNTP | The hardware clock, its UTC time basis, Western Indonesian Time at UTC+7 and the network time sync used as a fallback. |
| Totalizer and Nm³ | A cumulative gas volume counter and the unit for gas volume corrected to standard conditions. Nm³/h measures the corresponding rate. |

<a id="list-of-figures"></a>

### List of figures

| Figure | Caption |
| --- | --- |
| [Figure 0.1](#using-the-manual) | The badge identifies the current firmware version. |
| [Figure 1.1](#system-overview) | A single Modbus RTU master reads the selected meter and serves local and provisioned delivery paths. |
| [Figure 1.2](#system-overview) | The UI and acquisition tasks exchange commands and snapshots through RTOS queues. |
| [Figure 2.1](#hardware-and-wiring) | The installed manual-direction wiring joins the Fort 58/A and 59/B terminals, external RTC and passive buzzer to the station. |
| [Figure 2.2](#rev-5-wiring) | A supported automatic-direction module crosses TXD and RXD and leaves the external direction GPIO disconnected. |
| [Figure 3.1](#building-and-flashing) | The pinned toolchain reuses a matching SDK cache and produces images for the listed flash offsets. |
| [Figure 4.1](#first-commissioning) | Startup holds the OLED artwork, checks storage, starts the AP and launches acquisition. |
| [Figure 4.2](#first-commissioning) | The representative rendering reproduces the 128-by-64 logical splash bitmap before loading. |
| [Figure 5.1](#daily-operation) | Ten WIB checkpoints admit accepted reads within five seconds of their scheduled targets. |
| [Figure 5.2](#oled-and-user-button) | Representative power-mode screens show loading, live data, checkpoints, connections and diagnostics. |
| [Figure 5.3](#oled-and-user-button) | Three representative frames show the idle artwork decoded from the firmware animation data. |
| [Figure 5.4](#clock) | A valid DS3231 takes priority over fresh SNTP holdover, and guarded repair protects previously recorded days. |
| [Figure 6.1](#gas-flow-operation) | A timely whole-hour reading enters its own CRC-checked LittleFS archive with 62-day retention. |
| [Figure 7.1](#networking) | The same dashboard is reachable through active AP and client interfaces according to the saved mode. |
| [Figure 7.2](#network-selection-custom-ip-and-oled) | Representative OLED states show AP and station addresses alongside wire-v1 LoRa status. |
| [Figure 7.3](#scan-progress-and-recovery) | Station readiness follows a fresh GOT_IP after preparation, authentication and address acquisition. |
| [Figure 7.4](#enterprise-connection-and-storage) | The station uses PEAP and checks the configured server trust before inner authentication. |
| [Figure 7.5](#station-to-website) | One HTTPS worker handles heartbeat, leased gas live data and archive delivery with separate durable cursors. |
| [Figure 8.1](#lora) | The logical onboard radio wiring identifies SPI, control lines, the RF switch and the TCXO. |
| [Figure 8.2](#adaptive-lora) | A signed gateway bitmap confirms receipt before the station saves its durable delivery cursor. |
| [Figure 9.1](#data-integrity) | Core 1 writes a CRC checkpoint through verified NVS and LittleFS paths and preserves recovery candidates across reboot. |
| [Figure 9.2](#storage-after-a-power-cut) | Restart recovery preserves valid checkpoints and starts a new continuity interval. |
| [Figure 10.1](#diagnostics-and-troubleshooting) | The first observed failure directs checks for meter, scaling, network, website, LoRa or build problems. |
| [Figure 10.2](#diagnostic-console) | Read-only diagnostic requests use the shared UART owner, and active diagnostic trials remain outside production records. |
| [Figure 10.3](#meter-discovery) | A bounded read-only survey provides communication evidence for a later, explicit profile decision. |
| [Figure 10.4](#sketch-wiring-and-timing) | The eight-byte FC03 request transmits while the driver is enabled, followed by a bounded reply wait. |
| [Figure A.1](#appendix) | A synthetic Fort exchange shows byte order, CRC placement and the decoding of two words into an unsigned counter. |
