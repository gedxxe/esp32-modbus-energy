# Release history

**English** · [Bahasa Indonesia](CHANGELOG.id.md)

## 4.2.0-rc.15

This change has not run on a board. The rest is the same as in rc.14.

- Send an hourly gas record over LoRa also when it reaches its day file late. Before, a day file that could not be renamed for more than six hours across 00:00 UTC could give the last hour of the old day to the archive while the LoRa scan was already at the next day. The position then passed that hour, and it was never sent. It stayed in the archive.

## 4.2.0-rc.14

Tested in part on a bench board without a meter on 2026-12-23. LoRa turns, the clock over a change of transport and failing flash were not tested on a board. [Validation](docs/VALIDATION.md#2026-12-23--client-420-rc14-on-a-bench-board)

- Start a board with a gas-turbine card and no saved meter mode in gas mode, with slave 1 and 9600 baud. Before, it started in power mode and sent no readings. The choice is not saved, so the operator's first save in Setup decides. A saved mode always wins, also from the older settings key. When it does not match the card, the serial console prints one line that names the mode to choose. Damaged saved settings still stop reading until a mode is saved.
- Keep a valid NTP clock over a controlled restart, such as a change of transport or the dashboard restart. A station without a usable DS3231 then records on when the network does not answer after the restart. The age of the clock still counts from the real NTP answer, and a carried clock never repairs the DS3231.
- Use the last NTP answer for 72 hours instead of 6. A station without a usable DS3231 records through a network outage of up to three days. At an assumed 40 ppm the clock drifts about 10 seconds in that time; this was not measured. The DS3231 is still repaired only from an answer less than six hours old. A forward clock correction can skip the one hourly record or checkpoint that it jumps over.
- Add an optional time server that is set over USB with `time-server`. The three fixed servers are on the internet, so a station without a DS3231 on a network without internet never got its first clock and recorded nothing. The set server is asked first, and the first two fixed servers stay as fallback. An empty line removes it. Without a set server nothing changes.
- Set a stored record aside when the website refuses it for good (400, 409, 413 or 415), and send the records behind it. Before, one refused power checkpoint or gas hour held its whole stream. The record stays in the archive. The station offers it again after every restart and every four hours, and removes it from the list when the website accepts it. The list is in flash and has 16 places for each kind of record. When it is full, the stream waits at the next refused record as before. The dashboard shows the number set aside, and `iot.recordsSetAside`, `iot.setAsideOldestDay` and `set_aside` in the `[Upload]` line report it. The dashboard text for a card that does not match the saved meter mode now names the mode to select.
- Do not change to LoRa because the website refused a stored record. Before, a refused record counted as waiting for a path to the website, and a station with a LoRa credential restarted into a LoRa turn after ten minutes although the website was healthy. A record that is held because the station clock is ahead of the website does not cause a change either. No answer, a server error and a rate limit count as before.
- Do not send a record from the future after a clock correction, over HTTPS or LoRa. The station chooses the next stored record again after every change of its clock, and leaves a record alone until its capture time has passed. Before, such a record could be sent before its time. Without a valid clock, no stored record is chosen for LoRa, now also for power. After a clock that was ahead is corrected, no new gas hour is recorded until the time of the newest stored one is reached, and the checkpoints that the clock passed stay marked as missed. This is unchanged.
- Keep sending heartbeats when the saved meter mode does not match the website card. Before, the station sent nothing, the website showed it as offline, and a station with a LoRa credential restarted into a LoRa turn every ten minutes. No reading is sent in this state, and `active_meter_profile_mismatch` stays visible.
- End a LoRa turn after 10 minutes when no Gateway Beacon was heard. After an outage such a turn could last up to 60 minutes while the website was back.
- Refuse a dashboard page with 503 `low_memory` when less than 24,576 bytes of heap are free. Before, only the largest block was checked, and a page during an enterprise login in a LoRa turn could leave too little memory for the web server, which stops the firmware.
- Keep recording after nine damaged files of the same name. Before, writes that ended short for about 20 seconds used up the names `.bad` to `.bad9`, and the station then stored no gas hour and no power checkpoint file any more, also after a restart. The newest damaged file now replaces `.bad9`. An older damaged copy of a Wi-Fi certificate no longer prevents storing that certificate again.
- Keep storing trend points when the flash does not return one day file of the trend ring. Before, that file kept the whole ring closed after a restart, and points were only sent while the website could be reached. After five failed attempts over at least one minute the other days now go on. The file stays in place, and its points are sent when the flash returns it again.

## 4.2.0-rc.13

Measured on a bench board without a meter on 2026-12-23. [Validation](docs/VALIDATION.md#2026-12-23--client-420-rc13-on-a-bench-board)

- Admit HTTPS sessions, dashboard pages and Wi-Fi scans through one heap ledger with limits derived from named parts. Uploads and pages take turns when the heap does not cover both. An upload that waits for memory or runs out of it no longer counts as a network failure. A PEAP station serves no page during an upload. [Heap admission](docs/REFERENCE.md#heap-admission)
- Free about 38.9 KB of static and queue memory, calculated from object sizes: the diagnostic log is allocated by the first diagnostic command, Meter Lab keeps one copy of its report instead of three, and the station CA buffers exist only when they are used. The Energy Station v1 LoRa task and its queues start only when that protocol is enabled.
- Retry after a rejected heartbeat or stored record every 15 minutes instead of stopping until reboot. A rejected live sample no longer stops stored records. Trend points are captured whatever the upload state, and hourly records take turns with a trend backlog.
- Stop retiring trend points after five rejections in a row, and continue past an archive day with damaged content, over HTTPS and LoRa, while leaving its file in place.
- Keep up to six hourly gas records in RAM while a flash write fails, refuse an hour that lies ahead of the station clock or that the website confirms as a clock error, and delay a transport restart near a scheduled capture. A draining backlog no longer triggers a transport switch.
- Treat an archive file that cannot be opened as a reason to try again. It no longer counts as absent or damaged, which could skip a day, lose an hour or start an empty checkpoint day while the heap was low. A file for which the flash reports a fault over at least one minute counts as damaged. A damaged file is kept under the first free name from `.bad` to `.bad9`, so the new day can be stored. Content counts as damaged only after two wrong reads in a row, also in the five-minute trend files.
- Keep the HTTPS upload position after a new website registration. Before, a changed `device_id`, `meter_id` or profile stopped all stored records for good while heartbeats and live readings continued. Two damaged position files now restart the upload with the oldest stored record, and they no longer block setting the clock back.
- Send five-minute gas trend points that still wait after a new website registration. Before, they were hidden, never sent and not counted.
- Start LoRa delivery after the last record that the website confirmed over HTTPS. Before, a station that changed from Wi-Fi to LoRa could first repeat up to 300 checkpoints or 1,488 hourly gas records.
- Load a delivery cursor again when it cannot be read, so that a short heap no longer causes old records to be sent again.
- Print `[Upload]`, `[HeapUse]` and `[HeapTLS]` lines on the serial console and add main RAM values to `[Heap]`. `[HeapBoot]` lines show the heap used by each start stage. The `[Stack]` line and the process list include the HTTPS task.
- Document HTTPS delivery to any compatible website endpoint, including LAN servers with a private root CA, and Wi-Fi setup for any WPA2-Enterprise PEAP/MSCHAPv2 SSID. Use a provider-neutral URL in the example config.
- Show the Rev.5 UART pins before the dashboard receives its first captured frame.

## 4.2.0-rc.12

- Store every five-minute gas trend point in a 14-day LittleFS ring (4,032 slots in 32-byte CRC records, one append-only file per UTC day) as soon as it is captured, and resend unacknowledged points oldest first after a Wi-Fi, TLS or website outage. A resend has the same body and `gast_` event ID, so the website deduplicates it. A point is retired only after the website accepts it, returns its duplicate receipt or rejects it permanently. When the ring is full the oldest day is overwritten, and points older than 14 days are never resent. Upload order is heartbeat, newest trend point, live, trend backlog, then hourly archive. [Trend store](docs/REFERENCE.md#record-formats)
- Widen the trend capture window from 30 to 120 seconds. The point for a slot is the first fresh, valid sample captured in its first two minutes.
- Compare **Read now** requests with the device clock corrected by the website offset from the last heartbeat, so a station clock a few seconds behind still serves the request.
- Report `trendQueued`, `trendBacklogOldestUTC`, `trendBacklogDropped` and `trendResent` under `iot` in `/api/status`.
- Worst-case LittleFS use including the new ring is 245 of 480 blocks, leaving 49% of the partition free. [Validation](docs/VALIDATION.md#gas-trend-store-and-forward-for-420-rc12)

## 4.2.0-rc.11

- Report gas live lease, sample age, decision counts and POST outcomes in `/api/status` and the serial console. Include current heap minimum and largest block in `/api/status`.
- Identify whether a stored core dump's ELF prefix matches the active build and distinguish stored dump evidence from the most recent reset.

## 4.2.0-rc.10

- Keep one shared copy of the 8 KiB diagnostic log for the web view instead of separate copies in the core 1 view, the queue slot and the HTTP handler. The view queue item shrank from 8,352 to 160 bytes, saving 8,192 bytes of queue storage. Static RAM fell by 8,352 bytes. Together these changes free about 16 KiB for HTTPS before accounting for the new mutex. Core 1 never waits for the lock: it retries a skipped publish on its next pass. `/api/diagnostic` returns the same fields.

## 4.2.0-rc.9

- Make the owner's Rev.5 wiring the Heltec V3.4 default: UART1 TX GPIO42 to RS485 DI, RX GPIO40 from RO, GPIO41 drives tied DE and /RE, the DS3231 stays on GPIO6 SDA and GPIO7 SCL, and GPIO5 still drives the active-low buzzer. On the station board GPIO47 to GPIO48 failed both level and 9600-baud UART loopback, while GPIO42 to GPIO41, GPIO41 to GPIO42 and GPIO7 to GPIO40 passed; the flow meter read correctly over RS485 on ordinary GPIOs. GPIO47 and GPIO48 stay unused, and a compile-time check rejects them. Fit a 10 kΩ pull-down on GPIO41. [Rev.5 wiring](docs/MANUAL.md#rev-5-wiring)
- Apply the dynamic Wi-Fi RX cap before Arduino starts the Wi-Fi driver. This keeps Arduino from restoring its 32-buffer default and preserves heap for HTTPS (PR #51).

## 4.2.0-rc.8

- Upload five-minute gas trend readings over HTTPS after an authenticated heartbeat, even when nobody is watching. Each point uses a fresh reading captured in the first 30 seconds of its UTC slot. The website retains the trend for 14 days with migration 014.
- Allow one retry for transient trend failures before the two-minute slot deadline. Report accepted and dropped trend slots in `/api/status`. Gas live uploads offer each sample once and recheck the sample age and watch lease before starting HTTPS.

## 4.2.0-rc.7

- The rc.6 field station failed all 11 HTTPS heartbeats with `heartbeat_tls_out_of_memory` at 46.6 KB of free internal heap and a 31.7 KB largest block, leaving the website source Unverified. HTTPS now uses ESP-IDF's default TLS record buffers of 16 KB inbound and 4 KB outbound. This saves about 12 KB per connection and keeps support for full-size incoming records.
- That change alone still ran out of heap during certificate verification (`MPI_ALLOC_FAILED`, 64 bytes minimum free). TLS now also uses ESP-IDF dynamic record buffers, which allocate each record at its real size (about 4 KB for the website's certificate record) and release it after each handshake step. ESP-IDF requires DTLS to be disabled for this, and the firmware does not use DTLS. ESP-IDF activates the feature through linker `--wrap` options that the Arduino link does not inherit, so `tools/pio_tls_wrap.py` now adds them when the compiled SDK enables dynamic buffers. The first field build lacked them and still used fixed buffers; the owner confirmed it connected, intermittently on its first boot.
- Share one meter snapshot buffer between the Arduino loop and HTTP handlers to free approximately 5,640 bytes of static RAM. The loop refreshes its copy after HTTP dispatch.

## 4.2.0-rc.6

- Fix the dashboard staying on **Connecting** with every control locked. ArduinoJson 7 stores a `const char[N]` value by pointer, as if it were a string literal. The Adaptive-LoRa status copied its view into a local variable and assigned `link.error` from it, so `/api/status` printed freed memory, including raw control bytes, and the browser rejected the JSON. Every char array written into a JSON response now goes through `jsonText()`, which makes ArduinoJson copy the text.
- Cut the heap one dashboard request needs. Measured per request on the field station, `/api/status` held 26 to 31 KB and occasionally left under 1 KB free, so a second phone could exhaust the heap and abort the firmware. `/api/status` is now sent with chunked transfer in parts, the 13 KB `meterProfiles` array one profile at a time, responses are written in whole TCP segments (2 x MSS) instead of 512-byte pieces, and the Wi-Fi driver buffers and the per-connection TCP send buffer are capped in `custom_sdkconfig`. The JSON is unchanged. A `[HeapReq]` Serial line names any request that drops free heap below 16 KB.
- Keep the last good status for nine seconds before the dashboard reports the station as unreachable, and retry a failed status request after 0.8 s. One slow reply on a busy access point no longer locks the settings.
- Answer repeated dashboard loads with `304 Not Modified` using entity tags computed from the asset bytes at boot, so a refresh no longer re-sends about 240 KB per phone and stalls the OLED and buzzer loop. On the field station two phones loading the dashboard had driven the minimum free heap to 224 bytes.
- Close the connection instead of aborting when the heap is too low to send a finished JSON document. A pre-release build of rc.6 that added a separate display task and an output floor ran out of heap and stalled responses on the field station; both were removed before release.

## 4.2.0-rc.5

- Fix the restart loop when the DS3231 does not answer. A core dump from the field station showed `meter-acquisition` blocked forever in `TwoWire::end()`. The rc.3 bus restart ran every five seconds; once `Wire.begin()` failed for lack of heap, `endTransmission()` returned without releasing the Wire mutex and the next `Wire.end()` deadlocked until the task watchdog reset the board. The bus is now started once, checked with a quiet address probe before every read, and never restarted at runtime. A missing module backs off from 5 s to 5 min and logs one line per state change. The dashboard says `rtc_not_responding` and names the pins to check. [Wiring](docs/MANUAL.md#rev-5-wiring)
- Keep the acquisition task watchdog from interrupting a dashboard LittleFS format, show when formatting is running, and add a read-only storage report. When neither LittleFS superblock block holds data, the boot reports `no_superblock` and offers the typed format without a retry first. [Storage recovery](docs/MANUAL.md#dashboard-storage-recovery)
- Make the core dump download report its errors on the page instead of saving them as a file, read the dump through the partition API, and refuse early when memory is low. Keep a heap sample from the previous run across a watchdog or panic reset, and print a `[Heap]` line every minute. [Crash diagnosis](docs/MANUAL.md#crash-diagnosis)
- Free 23 KB of static RAM by allocating rarely used certificate, clock-recovery and command buffers only while they are needed. On the field station idle free heap rose from 28 KB to 51 KB and the largest block from 18 KB to 31 KB, which leaves room for the dashboard and Wi-Fi clients.

## 4.2.0-rc.4

- Keep restart evidence without a serial cable. The boot reads the reset reason and the ESP-IDF core dump summary, keeps the last eight reset reasons in a CRC-protected NVS record, and shows the faulting task, program counter and backtrace on the Device page. The raw core dump can be downloaded or erased only from a client joined to the station access point with the session token, because it contains RAM. [Crash diagnosis](docs/MANUAL.md#crash-diagnosis)
- Read Wi-Fi scan results directly from the driver instead of letting the Arduino scan callback allocate a copy of the whole access point list on the heap. The scan no longer re-enters the HTTP server while it copies results.
- Require a failed mount probe from the current boot before the dashboard or the headless recovery page offers or accepts a LittleFS format. The blank-partition check is a native-tested helper, and the format call targets the verified `spiffs` partition directly.
- Retry a gas hourly record that is still waiting in RAM after a switch to Power mode. Negative pressure and flow values decode as unavailable, as the flow meter guide already described.
- Keep checkpoint and hourly delivery moving when one stored record can never be accepted. HTTPS and Adaptive-LoRa leave that record local, report it, and continue with the next one. When an acknowledgement is older than the 62-day gas ring, delivery reports the gap and continues from the oldest retained hour.

## 4.2.0-rc.3

- Fix the restart when the dashboard opens. A field crash log showed `operator new` failing in `WebServer::sendHeader` while `/api/status` held its whole JSON document and a full `String` copy. Large JSON responses now stream in 512-byte pieces with a precomputed length, the status checkpoints are built in place, large polled routes answer `503 low_memory` when contiguous heap is short, and the server drops a request instead of parsing it when the heap cannot hold its arguments.
- Stop the DS3231 I2C error flood. After three failed reads the RTC bus is reinitialised and probed every five seconds, because the I2C driver otherwise stays in `ESP_ERR_INVALID_STATE` and every acquisition cycle waited for timeouts.
- Initialise a fully erased LittleFS partition at boot. A full chip erase before flashing leaves the partition all `0xFF`, which no longer appears as a damaged filesystem. A partition that holds any other bytes still needs the confirmed dashboard or physical recovery. [Storage recovery](docs/MANUAL.md#dashboard-storage-recovery)

## 4.2.0-rc.2

- Fix a constant tone from the low-level-triggered buzzer module. GPIO5 is driven HIGH at the start of `setup()` and the PWM output is inverted, so the module is silent between the startup melody and alarms. [Wiring](docs/MANUAL.md#rev-5-wiring)
- Run the Adaptive-LoRa v7 client as a selectable LoRa stack. A core-0 task drives the unmodified upstream link only when the stack is selected, core 1 delivers power checkpoints or hourly gas records after a verified LoRa cursor, and the dashboard stores the client credential, refuses gateway files and applies the protocol after reset. The radio stays at the fixed upstream 915.0 MHz profile. [Adaptive-LoRa v7 client](docs/MANUAL.md#adaptive-lora)
- Restore the light dashboard, animated navigation and observed RS485 playback from the preferred November UI. Serve Inter and Overused Grotesk from flash. Add LittleFS mount retry, guarded format and device restart to the dashboard, and bound the time spent receiving a request on the local network. [Dashboard guide](docs/MANUAL.md#dashboard-pages)
- Add tested station records for the Adaptive-LoRa client: a two-bank LoRa stack selection that falls back to wire v1, a strict gate for the upstream client credential CSV that refuses gateway credentials, and a LoRa delivery cursor bound to the credential. [Station records](docs/MANUAL.md#adaptive-station-records)
- Compile the pinned Adaptive-LoRa wire-v7 sources for Heltec and check their byte-level provenance in CI. [Adaptive-LoRa build dependency](docs/MANUAL.md#adaptive-lora)
- Define the [LoRa application payload v1](docs/REFERENCE.md#lora-application-payload) within the 32-byte adaptive link budget. Host tests verify exact HTTPS JSON for power and hourly gas checkpoints and verify telemetry JSON with binary32 current.
- Keep authenticated HTTPS heartbeats active after a confirmed reading payload rejection. After boot or a station clock change, hold live and archived readings until a fresh heartbeat provides a usable clock reference and shows the station is at most 240 seconds ahead. [HTTPS uplink](docs/MANUAL.md#diagnose-https-delivery)

## 4.2.0-rc.1

- Fall back to fresh SNTP time when the DS3231 cannot supply a protected recording time. Keep an available RTC as the first choice. Report the active source in the status API and on the OLED. Repair a present, invalid RTC from NTP once per boot when the recorded day is protected. [Clock design](docs/REFERENCE.md#design-decisions-and-limitations)
- Add opt-in leaf certificate pinning for Enterprise PEAP. The device remembers the first authenticated RADIUS leaf for each enrolled SSID and blocks a replacement until its fingerprint is approved through the recovery AP. The public bundle remains the default. [Enterprise Wi-Fi](docs/MANUAL.md#enterprise-wifi)
- Play a short, configurable startup melody and an intermittent two-tone alarm. The existing mute controls still silence the alarm. [Buzzer wiring](docs/MANUAL.md#rev-5-wiring)

Overview puts the current readings and their status first. Power mode shows energy, supported current and power or power factor. Gas mode keeps the dial, alarms and hourly chart together. Meter details and RS485 activity open on demand. The dashboard follows the system color scheme and fits the checkpoint table on narrow phones. The English and Indonesian guides now lead with wiring, setup, exports and troubleshooting.

## 4.1.0-rc.1

Adds a saved Power meter or Gas turbine flow meter selection. Flow mode uses the field-identified CDAB map through the shared FC03 transport, with editable serial settings, a live dial and configurable alarms. It records the cumulative volume at whole RTC hours, displays WIB consumption on the dashboard and OLED, and uploads hourly records and viewer-requested live readings through the HTTPS worker. [Flow meter guide](docs/MANUAL.md#gas-flow-operation)

The power mode keeps the existing kWh capture and uplink format. To provision a flow node, register `gas-turbine` on the website, put the downloaded header in `firmware/include/` unchanged, and build the Heltec image for that node. Enable the site's gas feature and apply migration 013 before bringing the node online. Each accepted heartbeat reports the difference between the RTC and the website clock, and the dashboard warns when it exceeds 10 seconds. [Website provisioning](docs/MANUAL.md#provision-a-website-node)

## 4.0.0-rc.1

The first Heltec WiFi LoRa 32 V3.4 release candidate replaces the ESP32-S3 DevKit deployment. The Heltec build uses 8 MB flash, internal RAM and the onboard USB-UART bridge. Modbus, RTC and the PWM-driven passive buzzer follow the Rev.3 perfboard. The onboard OLED has a dedicated I²C controller and uses the single USER button. The onboard monochrome LED indicates local Wi-Fi availability.

Wi-Fi serves the dashboard over AP, client with AP recovery, or dual mode. Enterprise PEAP retains certificate and system-time validation with the internal TLS allocator. The onboard 915 MHz SX1262 uses the existing authenticated Energy Station v1 gateway protocol. Release firmware starts with LoRa disabled and the development HTTPS uplink unprovisioned.

The documented meter profiles, immutable checkpoint formats and WIB capture schedule carry forward. Export archives from the previous board before migration. The 8 MB Heltec flash layout requires a fresh deployment onto the replacement board. See the [flashing guide](docs/MANUAL.md#compatible-target) and [verification record](docs/VALIDATION.md).

### Version names

Software uses SemVer. A major release changes a deployment or compatibility contract. A minor release adds a compatible capability. A patch fixes a compatible issue. Release candidates use `-rc.N` until verification is complete. The hardware label `heltec-v3.4` and the Energy Station v1 protocol version are independent. The ZIP name includes both software and hardware, for example `midea-energy-station-4.0.0-rc.1-heltec-v3.4.zip`.
