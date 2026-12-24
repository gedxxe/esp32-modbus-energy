# Changelog

The latest version stands first. What was tested on which board stands under [Evidence](docs/REFERENCE.md#evidence).

## 4.2.0-rc.17

Not run on a board.

Records:

- One wrong low energy reading no longer stops the recording for hours. Before, every correct reading after it was refused as too large an increase.
- One false answer of a time server no longer moves the clock. An answer that does not agree with the running clock or the website needs a second equal answer. Before, a false later day could stop the recording until somebody cleared it.
- A waiting answer of a time server is kept over the restart between Wi-Fi and LoRa. Before, a station without a working DS3231 could record with a wrong time for up to 72 hours.
- Checkpoint files of days without recording are deleted when they are older than 62 days. Before, they could fill the flash after about two years.
- Two copies of a power day that disagree are joined. Before, one of them was dropped.
- Stored settings that cannot be read for a moment no longer count as absent. The station writes nothing over them, shows the fault and restarts with growing pauses until they can be read.
- A write into nearly full settings memory is refused. Before, the SDK could destroy the old value.
- Old single setting records are removed at a later start. **After that, a firmware from before the two setting banks would start with default settings.**
- LoRa delivery that the Gateway refused is tried again every 15 minutes. Before, it stopped until a restart.
- After a start the Gateway hears the card of the station before the first record. Before, a record of a new meter could go to the old card.

Uploads:

- A change between the two clocks that agree within 2 seconds no longer restarts the uploads.
- After a refused certificate the station tries again every 5 minutes. Before, one wrong server could keep it offline until somebody came.
- Live gas values, stored records and trend points no longer share one waiting time, so a fault of one does not silence the others.
- One request ends after 60 seconds at the latest. A line `[Upload]` on USB serial shows the time of each step.
- While live values are accepted, a heartbeat goes every 45 seconds instead of 15, so more live values reach the page.

Security:

- A new or changed certificate of the login server is approved with a press of USER at the unit. The published password of the access point is not enough. **A station with a pinned certificate but without a saved fingerprint needs this press once after the update.**
- The core dump is downloaded only after a press of USER. The OLED shows the address that asks, and the page shows its own. Both must be equal.
- A press counts only when the question was visible on the OLED.
- The access point no longer forwards packets to the factory network.
- Every page and every command answers only when the page is opened by its IP address, and other sites cannot show the page in a frame.

Page:

- One network name with control characters no longer hides the whole Wi-Fi list.
- A long network name no longer widens the page on a phone.

## 4.2.0-rc.16

Not run on a board.

Records:

- Stored gas hours go to the website also while somebody watches the live values and the live requests fail. Before, they waited until the page was closed. They stayed in flash.
- One failed read of the DS3231 at the full hour no longer loses the hour when the network time agrees within two seconds.
- The restart button waits for an hour that is not in flash yet, for at most 10 minutes.
- Power stations: more than 64 days with a checkpoint file no longer stop the recording after a restart. A folder scan that failed at the start is repeated.

Security:

- A page request with more than 32 fields is refused. Before, one large request without a token could restart the station.
- Status and commands answer only when the page is opened by its IP address. A website can no longer reach the station through a name of its own.
- `tools/package.py` refuses an image that holds a device key or a website endpoint.

Texts:

- The serial help and the console reference name the pins of the Rev.5 board. The APM terminals are 21/A1 and 22/B1.

## 4.2.0-rc.15

Not run on a board. Everything else is the same as in rc.14.

- An hourly gas record that reaches its day file late is also sent over LoRa. Before, the LoRa scan could already be at the next UTC day and skip the last hour of the old one. The record stayed in the archive.

## 4.2.0-rc.14

Tested in part on a bench board without a meter on 2026-12-23. LoRa turns, the clock over a change of transport and failing flash were not tested on a board.

Meter and clock:

- A board with a gas card and no saved meter mode starts in gas mode with slave 1 and 9600 baud. The choice is not saved. A saved mode always wins, and damaged settings still stop reading.
- When the saved mode does not match the card, the station keeps sending heartbeats and no readings. The dashboard and the serial console name the mode to choose.
- One NTP answer counts for 72 hours instead of 6. The DS3231 is still repaired only from an answer that is less than 6 hours old.
- The NTP clock survives a controlled restart.
- The USB command `time-server` sets one extra time server. An empty line removes it.
- A record from the future is not sent, over HTTPS or LoRa. The station chooses again after each change of its clock.

Upload and LoRa:

- A stored record that the website refuses with 400, 409, 413 or 415 is set aside, and the next records follow. The station offers it again after each start and every four hours. The list has 16 places for each kind of record. Status fields: `iot.recordsSetAside` and `iot.setAsideOldestDay`.
- A refused record no longer causes a change to LoRa.
- A LoRa turn without a Gateway Beacon ends after 10 minutes instead of up to 60.

Memory and storage:

- A dashboard page needs 24,576 bytes of free heap. Otherwise it answers 503 `low_memory`.
- Recording goes on after nine damaged files of one name. The latest replaces `.bad9`.
- One trend file that flash does not return no longer closes the whole trend ring.

## 4.2.0-rc.13

Measured on a bench board without a meter on 2026-12-23.

Upload:

- Uploads, dashboard pages and Wi-Fi scans ask for memory before they start and take turns when it is short. Waiting for memory is not a network failure. With an enterprise login the station serves no page during an upload.
- A refused heartbeat or stored record is tried again every 15 minutes, not only after a restart. A refused live sample no longer stops stored records.
- The upload position stays after a changed website registration. Before, all stored records stopped for good. Waiting trend points are sent as well.
- LoRa starts after the last record that HTTPS delivered.
- After five refused trend points in a row the station keeps the points. A damaged archive day is skipped and its file stays.

Storage and memory:

- Up to six hourly gas records wait in RAM while flash fails. A restart for a change of transport waits near a capture.
- A file that cannot be opened is tried again. It no longer counts as absent or damaged. Damaged files keep the names `.bad` to `.bad9`.
- About 38.9 KB of memory is free, calculated. The diagnostic log and the wire v1 radio task exist only when they are used.
- Serial lines `[Upload]`, `[HeapUse]`, `[HeapTLS]` and `[HeapBoot]`. `[Heap]` also shows main RAM.

Setup:

- HTTPS works with any compatible website address, also in a local network with a private root CA. The guide covers any WPA2-Enterprise network with PEAP and MSCHAPv2.

## 4.2.0-rc.12

- Every five-minute gas trend point is stored in a 14-day ring in flash and sent again after an outage, oldest first, with the same `gast_` event ID. A point leaves the queue only after an answer of the website. Points older than 14 days are not sent.
- The capture window of a trend point is 120 seconds instead of 30.
- **Read now** uses the clock difference to the website, so a station a few seconds behind still answers.
- Status fields under `iot`: `trendQueued`, `trendBacklogOldestUTC`, `trendBacklogDropped`, `trendResent`.

## 4.2.0-rc.1 to rc.11

Hardware:

- Rev.5 wiring is the default since rc.9: GPIO42 to DI, GPIO40 from RO, GPIO41 to DE and /RE with a 10 kΩ pull-down. GPIO47 and GPIO48 stay unused.
- The low-level triggered buzzer is silent at rest. It plays a start melody that can be switched off, and a two-tone alarm.
- Without a usable DS3231 the station uses SNTP. A missing DS3231 no longer restarts the station.

Network and website:

- Pinning of the enterprise login server at the first connection, as a choice for one SSID.
- Five-minute gas trend for the website.
- TLS buffers of 16 KB in and 4 KB out with dynamic allocation, so that uploads fit into the memory.

LoRa:

- Adaptive-LoRa as a second radio stack with its own credential, delivery position and [32-byte payload](docs/REFERENCE.md#lora-application-payload). Wire v1 stays the default.
- The LoraExperimental line inside this series: wire v7 with schedule 4 and regional radio profiles. It needs a schema 3 and `AL08` credential and a Gateway of the same line. One boot uses Wi-Fi or LoRa. The used airtime survives a restart. The station sends a status without a meter.

Dashboard and storage:

- Light dashboard with RS485 playback in English and Indonesian. The status page needs less memory and works with several tabs.
- Restart history, core dump download and erase through the access point.
- Guarded format and retry for the storage. An erased partition is initialised at start.
- One stored record that can never be sent no longer stops the others.

## 4.1.0-rc.1

- Gas turbine flow meter as a second meter mode: live dial, alarms, hourly records and their upload. The website needs a card with the profile `gas-turbine`.
- Warning when station and website clock differ by more than 10 seconds.

## 4.0.0-rc.1

- First version for the Heltec WiFi LoRa 32 V3.4. It replaces the ESP32-S3 DevKit. The flash layout differs, so export the archives of the old board first and install from scratch.
- Dashboard over access point, client or both, enterprise login, onboard OLED and SX1262. LoRa and the website upload start disabled.
- Meter profiles, checkpoint formats and the capture schedule are the same as before.

<a id="version-names"></a>

## Version names

- Semantic versions. Major: a deployment or compatibility contract changes. Minor: a compatible function is added. Patch: a compatible fix. A candidate ends in `-rc.N` until its verification is complete.
- The hardware name `heltec-v3.4` and the radio protocol versions are independent of the firmware version.
- A release ZIP carries both names, for example `midea-energy-station-4.0.0-rc.1-heltec-v3.4.zip`.
