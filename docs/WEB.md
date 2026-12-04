# Using the local dashboard

**English** · [Bahasa Indonesia](id/WEB.md)

Connect to the station's AP for first setup. For a station already on Wi-Fi, use the client IP on its OLED **WI-FI / LORA** page. Select **EN** or **ID** in the header. [First startup](../README.md#3-first-startup-and-meter-scan)

| Page | What to use it for |
| --- | --- |
| **Overview** | Read live values and history. Power mode shows cumulative energy, supported current and power or power factor. Gas mode shows the dial, totalizer, pressure, temperature and hourly consumption. |
| **Meter setup** | Set the meter mode and serial link, scan a known address, or open diagnostics and raw trace. |
| **Device & records** | Check the clock, Wi-Fi, OLED, LoRa and device health, or download available archives. |

The header reports the station connection and meter status. The Overview shows register values and plays observed RS485 requests and replies as they arrive. A dash indicates an unavailable reading.

## Retrieve scheduled meter readings

In **Scheduled kWh checkpoints**, check the WIB date, choose the shift and download the CSV. Open **Previous checkpoint days** for older records. Show differences adds a column for comparable adjacent readings. The morning schedule runs every half hour from 06:00 through 08:00. The evening schedule runs from 17:00 through 19:00. [Capture rules and storage](CHECKPOINTS.md)

In gas mode, select **24 hours** or **48 hours** under **Hourly consumption**. A zero bar is a valid zero. A gap means the required totalizers could not be paired. [Gas hourly records](FLOW_METER.md#hourly-records-and-alarms)

## Reach the application

In **Device & records → Wi-Fi connection**, choose a mode and select a 2.4 GHz network or enter its exact SSID in the manual field. For a Personal network, enter 8–63 printable ASCII characters or a 64-digit hexadecimal WPA key. A blank password reuses the saved key for the same SSID. Select the open-network option explicitly when needed. Check **Connection result** after saving.

| Mode | Where to open the dashboard |
| --- | --- |
| Access point only | On the station's AP. Saved client credentials are retained. |
| Client with AP recovery | On the AP during connection, then at the DHCP address after a 15-second AP grace period. |
| Access point + client | On either interface. The AP follows the router's channel. |

A successful settings save is followed by an eight-second delay before applying the new mode. A failed save keeps the previous connection. A failed or lost client link brings back the recovery AP. Automatic retry intervals start at roughly 30 seconds for Personal or Open and 60 seconds for PEAP, increase with repeated failures and are capped at five minutes. A rejected PEAP login or changed server certificate may require operator action. The interface serves local HTTP with a per-boot mutation token. Use a trusted LAN where clients are allowed to reach one another.

The AP starts on channel 6 and supports four associated devices. Each unit has a distinct SSID by default and uses the shared setup password. Control physical access to the station during provisioning. If a fifth device cannot join, disconnect one of the four and try again. A dashboard that is already connected may temporarily show stale readings when the station returns HTTP 503 for low memory. It polls again automatically.

In combined mode, the AP and client use one radio. Router association can move the AP to the router's channel. Phones that miss the channel change may need to rejoin the station's SSID and reopen the dashboard at the AP address on the OLED. If the router's subnet overlaps the configured AP subnet, check the OLED for the updated AP address. In client or combined mode, opening **Device & records** without a recent scan result or selecting **Scan again** can briefly interrupt traffic while the radio visits other channels. Stay on **Overview** for routine monitoring.

The AP provides local access. If the phone warns that the network has no internet, choose to stay connected (on iPhone or iPad, choose **Without Internet** when offered), then enter the displayed AP address directly in your browser. The device does not intercept operating-system connectivity probes.

![Wi-Fi modes and recovery](assets/network-modes.svg)

## Wi-Fi Enterprise

Select Enterprise for a PEAP network and use the station AP to add or change credentials. Follow the [Wi-Fi Enterprise setup](ENTERPRISE_WIFI.md) for server trust, authentication and DHCP.

## Network selection, custom IP and OLED

**Scan again** refreshes the network list. The automatic scan runs if the cache is empty or older than 30 seconds and retains up to 16 visible networks. Use manual entry for a hidden SSID. The scan label describes advertised security. Use the security mode supplied by IT.

The custom AP address takes a private IPv4 host address with a /24 subnet. Rejoin the AP after changing it. If the router subnet overlaps, firmware tries another address from the recovery list. The panel distinguishes the preferred and active AP addresses. Read the active IP on the [OLED network page](OLED.md) if the old address stops responding.

## Clock

Verify the displayed WIB time before relying on scheduled captures. The browser displays time from the station's UTC reference and refreshes that reference every five minutes or after a clock revision or reconnect. **Sync RTC from this browser** is an explicit action. Use a browser with correct time and avoid the capture window. [Checkpoint timing](CHECKPOINTS.md)

## Buzzer

Use **Mute alarm** in **Device & records** to silence the sound. Alarm states remain visible in the dashboard and OLED. The [OLED guide](OLED.md) explains the USER button shortcut.

## Follow the meter pipeline

1. In **Meter setup**, match the model, address and serial format on the meter. Use **Manual direction** with the Rev.5 GPIO41 circuit. A narrow scan of the known ID is the quickest connection check. A Fort probe uses FC03 at `0x0058`, two words. A data or exception frame must repeat with valid CRC before the scan offers a candidate. Energy acceptance is checked separately by the selected profile. [Power profiles](METER_PROFILES.md) · [Discovery](METER_DISCOVERY.md)
2. Open **Diagnostic console** to see the actual UART settings, responses and errors. For a direct read, enter the hexadecimal PDU address and one to three words in **Read a register directly**, then select **Read raw words**. The **Primary float** preset prepares `primary` in the web **Command input**. Select **Run command** to compare ABCD and CDAB.
3. Use the web **Command input + Run command** for supported commands such as `status`, `report` and `help`. These inspections leave recording active. A raw read or change to trial settings enters maintenance and breaks interval continuity. **Stop test** interrupts the test. **Resume measurement** restores saved production settings and pins. Download the output before leaving and copy the resulting **OUTPUT** to the support chat if needed. [Command reference and field recipes](DIAGNOSTICS.md)

## Integration map

| Web feature | HTTP path | Device owner and result |
| --- | --- | --- |
| SX1262 node parameters and pairing controls | `/api/lora/config`, `/api/lora/control` | Verified core 1 settings generation, bounded core 0 radio queues |
| Adaptive-LoRa v7 protocol, credential upload and erase | `/api/lora/stack`, `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Validated core 0 input, verified core 1 NVS writes, protocol applied after reset |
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
| Storage re-mount, dashboard format and device restart | `/api/storage/retry`, `/api/storage/format`, `/api/device/restart` | A failed mount probe and typed `FORMAT` confirmation are required to erase LittleFS. Maintenance waits for power or gas capture windows to pass. |
| Read-only storage report | `GET /api/storage/inspect?token=…` | Use the current per-boot token from `/api/status` on either local interface. Returns the partition address and size, erased and programmed 4 KiB sector counts, the first programmed byte offset relative to the partition (or `null`), two 32-byte block prefixes in hex, and a signature hint. Returns HTTP 409 while storage is mounted, missing or busy. |
| Crash summary, core dump download and erase | `/api/crash`, `/api/crash/download`, `/api/crash/erase` | The summary and boot history are readable from either interface. Download and erase require the session token and a client joined to the station access point, because the dump holds RAM contents. See [crash diagnosis](CRASH_DIAGNOSIS.md). |

HTTP 202 means the command was queued. Wait for the matching execution result to confirm the save. UART ownership checks still apply at execution. Stop/Resume use a priority mailbox. Closing a detail panel stops its polling. The browser shares one API socket through complete body reception with an eight-second active deadline.

## Verify the integrated installation

Check the firmware in the footer. Compare the accepted reading with the physical meter, exercise Stop/Resume during a timeout, then verify exports and the desired Wi-Fi mode. For client mode, test AP recovery after the router drops. Record field results alongside the separate software evidence. [Verification record](VALIDATION.md)

**Startup sound** in the same panel controls the brief melody at the next boot and defaults to on. The alarm uses two intermittent tones. The dashboard mute control and the existing USER long press still silence that alarm.

### Scan progress and recovery

The driver scan preserves an established client link. The scanner allows three start/failure attempts with 750 ms between retries, a 12-second radio deadline and a 20-second overall deadline. It spends 100–200 ms per channel and returns to the home channel for 50 ms. Acquisition stays on core 1. The scan starts after a 300 ms wait for the station interface and holds a pending association until it finishes.

| Result | Meaning |
| --- | --- |
| `radio_start` | Driver rejected the start. |
| `radio_failed` | Driver reported failure on completion. |
| `radio_timeout` | Radio deadline expired. |
| `radio_enable` | Station interface could not start. |

A completed scan can also have an empty network list. If HTTP drops, the browser retries the current scan generation and keeps the last list. Copy the scan reason and driver code to the support chat. From **Arduino IDE Serial Monitor at 115200 baud**, copy the resulting **OUTPUT** line that begins `[WiFi scan]`.

### Reading the communication diagram

Open **RS485 activity** to see UART1, the transceiver, and the meter. TX moves toward the meter. An observed RX frame travels back, with amber marking a failed validation. A timeout shows the request alone. The DE and /RE labels show last observed software direction. The event ring carries actual device timestamps and retains 32 events.

The browser reads up to eight events per page every 500 ms, with faster backlog catch-up and a 1.2-second retry after a failed request. A failure to retrieve events concerns the browser-to-device link. Use an actual raw capture to diagnose the bus.

The replay slows an observed exchange to about 3.2 seconds and finishes before taking the newest pending transaction. Actual timestamp differences are shown below the replay. Initial history, sequence gaps and orphan replies cannot start a replay. Reduced motion disables replay and rolling numerals.

## Discovery and named-device API

The modular meter-lab adapter exposes the same queue-owned discovery and flash registry used by the local panel. Read-only requests do not interrupt measurement. The operator workflow and limits are documented in [Meter discovery](METER_DISCOVERY.md).

| Route | Methods | Behavior |
| --- | --- | --- |
| `/api/meter-lab` | GET, POST | GET returns live evidence and named records, with `download=1` for JSON export. POST queues `start`, `save`, `select` or `remove`, with a completion ID. |
| `/api/meter-lab/stop` | POST | Priority stop for the exact discovery run. It uses a separate atomic token and does not abort an accepted POST. |


[Habuer field-reference diagnostics](HABUER.md) use the same console and transport. Select the profile before reading or scanning.

[Acrel ACR/APM profiles and commissioning](ACREL_ACR_APM.md) describe the additive IDs, Float32 energy, manual conflicts and verified saved-device workflow.

ADL400 keeps one model choice and offers a diagnostic comparison preset without a source selector. [ADL400](ADL400_FIX.md).
