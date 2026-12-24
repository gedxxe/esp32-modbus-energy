# Decisions in force

Every rule that still applies, by topic, with its reason. A date is the day the owner decided it or the day a test showed it. When the owner decides something new, edit the rule in place, change its date and say in the commit what it replaced. Tables, byte layouts and evidence are in the [reference](../docs/REFERENCE.md).

## Hardware

- `H1` The only target is the Heltec WiFi LoRa 32 V3.4: ESP32-S3FN8, 8 MB flash, internal RAM, onboard OLED and high-band SX1262. Firmware and diagnostic sketch share the pins in `HeltecBoardPins.h`.
- `H2` (2026-12-04) Rev.5 wiring: GPIO42 to DI, GPIO40 from RO, GPIO41 to the tied DE and /RE with a 10 kΩ pull-down. Images before rc.9 used other pins, so an image and its wiring must match.
- `H3` (2026-12-04) GPIO47 and GPIO48 stay unused. They failed the level test and the UART loopback on the V3.4 station. The compiler rejects them. Strapping pins 0, 3, 45 and 46 take no external part.
- `H4` DS3231 on GPIO6 (SDA) and GPIO7 (SCL). Core 1 owns this bus.
- `H5` (2026-12-02) The passive buzzer on GPIO5 is triggered by a low level. Hold GPIO5 HIGH from the first line of `setup()` and keep the PWM output inverted (`BUZZER_ACTIVE_LOW`). Otherwise the buzzer sounds during the start.
- `H6` GPIO35 is a single-colour LED for the network state. The old RGB setting and its API stay readable.
- `H7` The RS485 module works with 3.3 V logic, and the station is the only master on the bus. The RS485 port of the Fort is not used by anything else. These facts are confirmed: do not question them again and do not invent a PLC or BMS connection.
- `H8` Fort communication terminals are 58/A and 59/B. Terminal 70/COM belongs to the switch inputs and is never an RS485 ground.
- `H9` Never erase the flash of a station, never upload a filesystem image, never write the factory image to it. An erase destroys everything. `uploadfs` replaces the archives. The padding of the factory image covers the settings area.
- `H10` The OLED USER button must be released during a normal reset, because it selects the bootloader.
- `H11` The order of the legs of a transistor depends on the part and its package. Leave it open in a drawing instead of guessing.

## Tasks and ownership

- `T1` Core 1 alone owns the meter UART, the external RTC bus, Preferences, the energy tracker, checkpoints and hourly records. Core 0 owns HTTP, Wi-Fi, HTTPS, OLED, buzzer, LED and radio. They exchange copies through queues. The upload task on core 0 also writes flash (trend points, upload positions, refused records), so every filesystem access takes the one lock.
- `T2` Every wait is bounded and leaves time for the idle and Wi-Fi tasks. The start does not wait for a USB console, and a missing OLED does not stop access point or measurement.
- `T3` A command that was accepted into a queue is never dropped silently. A full queue answers `queue_busy`. Core 1 checks its mode and age again when it runs (`command_policy.h`).
- `T4` `uart_history.h` holds the only copy of the UART events. A page copies one entry per critical section. Never format, allocate or send while the lock is held, and keep this history out of `Snapshot`, because both cores stop on it.
- `T5` Tick samples of the process monitor are samples. Do not present them as exact CPU accounting.

## Meter reading

- `M1` Modbus function 03 only. Register writes, meter setup and resets need an explicit order of the owner.
- `M2` Reject bad CRC, wrong ID, function or length, and exception frames. Never bypass the CRC to match a typing error in a manual, and never strip echo bytes silently: the record would hold a value that no meter sent.
- `M3` Apply CT and PT once to secondary integer counters. Totals that the meter reports as primary are not multiplied again. Cumulative values stay in `double`.
- `M4` Missing data is never zero and never replaced by an older or calculated value. A reading is accepted only when all required fields of its profile are valid (`MeterReadings.h`).
- `M5` Loss or change of the clock, a restart, a counter reset, a changed CT or PT, a changed profile and a long gap break the continuity of an interval. Completed intervals stay.
- `M6` Keep the direction times of `FortTransport.h`, tested in the field. Both paths wait 100 µs after GPIO41 goes HIGH. The ModbusMaster path (Fort, Habuer, ACR, APM, gas) waits 100 µs more after it goes LOW. The raw path (ADL400, Schneider) holds it HIGH for 150 µs after the last byte and then listens at once. Automatic direction is an explicit choice, never a guess.
- `M7` There is one Modbus transport, `FortTransport.h`, for firmware, search and sketch. Do not add a second parser. Power diagnostics keep their small read limit; only the gas map reads 12 words.
- `M8` A counter that goes down is accepted and breaks the interval, because a wrap cannot be told from a reset. An increase that means more than 100 MW is rejected. Rejected readings that agree with each other for 10 s become a new base and break the interval, because one wrong low reading would otherwise block all correct ones for hours. A reading that continues the counter from before a fall within 15 s is accepted at once, so that a checkpoint after one wrong low reading is not missed (`energy_gate.h`).
- `M9` ModbusMaster 2.0.1 is vendored with a recorded patch. A change updates patch and hashes, checked by `tools/check_meter.py`.

## Meter profiles

- `P1` Profile IDs are stored in settings, records and saved devices. Never give an ID another register, type, scale or ratio. Old records would change their meaning.
- `P2` The Fort manual is a scan, and the example in the APM manual contradicts its table. Look at the page image before you change a terminal, register or scale. A manual and a field value that disagree are reported, not averaged.
- `P3` ID 0 Fort. Settings and records of schema 1 without a profile mean Fort.
- `P4` ID 1 is the old ADL400 forward counter: readable, not selectable. ID 5 `acrel-adl400` is the only ADL400 choice: total at 0x0000, UInt32 ABCD / 100, PT and CT once, as tested by the owner. PT 0x008D and CT 0x008E are two separate requests. Do not require the current probe at 0x0064, offer a choice of counter or add an offset to match the display.
- `P5` ID 2 Habuer follows the field sketch of the owner: four separate two-word reads at 0x0030, 0x0032, 0x0034 and 0x0035, totals without ratio. Never invent current, voltage, power or CT/PT registers for it.
- `P6` ID 3 ACR and ID 4 APM are candidates. They need a saved and verified device before production. APM energy is at decimal 3000 from the table, not 3050 from the example. Unit and word order of ACR energy are not verified.
- `P7` (2026-11-06) ID 7 `schneider-pm5100-dr` is the only Schneider profile for new records: active energy delivered plus received, register 2704, PDU 2703, Float32 ABCD, kWh, no ratio. ID 6 is delivered-only history at register 2700. Old settings are read as ID 7, their saved-device binding is removed, and no difference is calculated between the two. The reactive value is kvarh and separate. Do not cut the four-register Wh counter into the 32-bit slot of a record.
- `P8` Float counters keep their raw 32 bits in the record. A value that is not finite is rejected.
- `P9` An answer on the bus does not identify a manufacturer. Search results stay separate from profiles, and a device ID of the registry is reserved before the bank is written and never used again.

## Clock

- `C1` Day boundaries, checkpoints and displays use WIB, UTC+7. The DS3231 stores UTC.
- `C2` (2026-12-02) The DS3231 is first. Recording must survive its failure, so a valid SNTP answer is the substitute, for 72 hours after the answer.
- `C3` A present DS3231 without a valid time is repaired at most once in each start, only from an answer less than six hours old that was received in this run. A wrong write would rule the clock for months.
- `C8` SNTP has no authentication, and a false later day would stop the recording (`C4`). An answer that differs from the running clock by more than 120 s, or from the website by more than 60 s, waits for a second equal answer after 50 minutes, or after 6 hours when the running time was confirmed. While the website agrees with the station, no repetition helps, and the clock runs on. The website alone never takes the time from a station, because it can be wrong too. The DS3231 is repaired only from a confirmed time.
- `C4` No correction may move the clock before the newest recorded day. That day would be recorded twice.
- `C5` Core 0 owns SNTP and the system clock for TLS. Core 1 gets copies and decides. The browser clock never sets the RTC by itself.
- `C6` Without a valid clock nothing is stored. A record from the future is kept and waits for its time; it is not sent and not deleted (`U7`).
- `C7` The time server that is set over USB is asked before the fixed servers. Without it the fixed list is used as it is.

## Records and storage

- `R1` Power checkpoints are at 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 and 19:00 WIB. The request must start at the target or within five seconds after it.
- `R2` A checkpoint holds the real cumulative reading with the real request and response time. Never interpolate, backfill, or take a value from the live page. A stored point is never replaced.
- `R3` The nine consumption windows are an older, separate analysis. They interpolate between samples and never overwrite checkpoints.
- `R4` Schema 3 of the day record is 446 bytes with the ID of the saved device. Keep the readers of schema 1 and 2 with 426 bytes: such files still exist.
- `R5` Core 1 writes a checkpoint at once to NVS and LittleFS, reads it back and only then promotes the staging file. An unfinished previous day is saved before the day changes. When both recovery slots are in use, the day does not change. Two valid copies of one day that disagree are joined (`joinCaptureDay()`), because a copy that can never be promoted would stop all later saves. A reading wins over a missed point in both directions (2026-12-24).
- `R6` Reading an archive file has four results: absent, valid, invalid, unreadable. Only `Invalid` may skip a day, refuse an hour, start an empty day or rename a file. It means wrong content in two reads, or a flash fault (`EIO`, `EBADMSG`, short read) in five attempts over at least one minute. Everything else is tried again without a limit.
- `R7` Never use `LittleFS.exists()` or a failed open to decide that a file is absent. Both allocate memory, so an intact file looks absent when the heap is short. Use `station_files.h`.
- `R8` Never format automatically after a failed mount. Only a partition that reads completely as 0xFF is initialised at the start, because it holds no data. Format from the page needs a failed mount, a present partition, the typed confirmation and a time outside a capture. At the board it needs USER held for five seconds after a failed mount.
- `R9` A damaged file is kept under a `.bad` name through `setAside()`. When `.bad` to `.bad9` are used, the newest replaces `.bad9`. The trend file keeps only its first one, `/gt.bad`. A full set of names never stops recording.
- `R10` Settings live in two banks with generation, CRC and read back (`settings_bank.h`). Old single records are imported only while no bank exists. When no bank is valid, measurement stops until an operator saves the settings: a guessed meter setup would store wrong energy.
- `R11` Power days are kept for 31 days, hourly gas records for 62, trend points for 14. A day change retires one exact day and never a range, so that a clock error cannot delete the archive. A day without a record leaves one file behind, and these filled the flash after about two years. So above 62 stored days the oldest one is removed as well, at most one for each recorded day and each start. 62 later days prove its age without the clock (2026-12-24).
- `R12` A controlled restart waits while a capture is near or an hour is only in RAM (`pending_hours.h`).
- `R13` Every access to NVS goes through `StationNvs` (`nvs_guard.h`). "Cannot be read" is never "absent" or a reason for the older bank: nothing is written, the fault is shown and the station starts again with growing pauses. A write that does not fit is refused before the SDK sees it, because the SDK can destroy the old value, and a record over 500 bytes leaves 40 entries free. Old keys go only at a later start, when their bank was read back (2026-12-24).

## Gas

- `G1` The gas flow meter has its own register map, settings, records and upload messages. Its volume and flow never go into power checkpoints, wire v1 LoRa frames or power messages.
- `G2` Core 1 changes between power and gas on the one UART only after the new mode was saved and read back.
- `G3` An hourly record is a real sample near the full hour, stored once and never replaced. An hour that lies ahead of the clock is refused, because it would block all captures until then.
- `G4` Alarms count new successful samples for their delay. Loss of the link counts time.
- `G5` Live gas values are temporary. Only hourly records and five-minute trend points are kept and sent again.
- `G6` A gas card without a saved meter mode starts in gas mode with slave 1 and 9600 baud, without saving it. A saved mode always wins, also over the card.

## Upload to the website

- `U1` No upload state may exist without a next attempt. A restart is not a recovery plan.
- `U2` An attempt that waits for heap, a page or a scan is not a network failure and changes no failure count.
- `U3` The upload position is stored in two files. The highest valid sequence wins, whatever registration wrote it, so a new card does not get what an old one already received. Only when no position is valid does the upload start again at the oldest record.
- `U4` A record that the website refused for good (400, 409, 413, 415) goes to a list of 16 places for each kind, and the stream goes on. Write the list before the position. Hold the stream when the list is full or was not read. In a full list only an entry with 409 makes room, and only after a normal record was accepted. Only `eventRefused()` sets a record aside. A refused trend point is marked in its own file; after five in a row the points are kept.
- `U5` Never move the position for a record of the list that is offered again.
- `U6` A LoRa scan starts after the later of the LoRa and the HTTPS position. HTTPS never uses the LoRa position, because a record that LoRa delivered may have reached only the Gateway.
- `U7` A LoRa scan stops at a record from the future and chooses nothing without a clock.
- `U8` Gas order: heartbeat, newest trend point, live value, stored records. After three live values in a row a stored record gets a turn. Trend backlog and hourly records take turns. While live values are accepted a heartbeat goes every 45 s, because their answers renew the lease; after a failed one or 15 s without one the normal interval counts again (2026-12-24).
- `U9` The [website contract](../docs/engineering/WEBSITE_CONTRACT_V0_2_0.md) is byte-equal in Client, Gateway and website. Change all three or none, with a time in which old and new work together.
- `U10` "Connected" on the website means a heartbeat. It says nothing about records.
- `U11` Without the private header the upload is switched off. Without a network the station measures and records as before.
- `U12` (2026-12-24) Live values, stored records, trend points and heartbeats have separate retry states. A position that flash does not save has its own wait up to 15 minutes, because each attempt writes to flash.

## Memory and HTTP

- `A1` HTTPS sessions, dashboard pages and Wi-Fi scans ask `heap_gate.h` before they start. Ask it before you add another large temporary allocation.
- `A2` A heap limit is a sum of named parts with their source (`heap_admission.h`). A fixed number from an older build stopped uploads in December 2026.
- `A3` With PEAP no page is served during an upload, because the access point can start a login of about 28 KB at any time.
- `A4` The web server answers one request at a time. In the browser one queue (`web/request.js`) holds the slot until the body is complete. Stop and Resume go first. Never abort an accepted POST to refresh telemetry.
- `A5` Every `char` array goes into ArduinoJson through `fort::jsonText()`. ArduinoJson 7 keeps the pointer of a `const char[N]`, and the answer then holds freed memory.
- `A6` Check the heap again after a JSON document is built, and close the socket when the largest block is below 4,096 bytes: a failed allocation in the web server stops the firmware. Keep `/api/status` chunked, large arrays element by element, and writes of 2,872 bytes (two TCP segments).
- `A7` (2026-12-03) Keep the caps of Wi-Fi receive buffers, A-MPDU and TCP send buffer in `custom_sdkconfig`. Three open pages left 12.8 KB of heap only with all of them. Arduino can set its own Wi-Fi buffer counts at runtime, so the option alone does not prove the value.
- `A8` (2026-12-03) Keep TLS buffers of 16 KB in and 4 KB out, `CONFIG_MBEDTLS_DYNAMIC_BUFFER=y` and `CONFIG_MBEDTLS_SSL_PROTO_DTLS=n`. Without them every handshake at the station ran out of memory. DTLS switches the dynamic buffers off silently.
- `A9` Keep `tools/pio_tls_wrap.py` in `extra_scripts`. The Arduino link does not take over the `--wrap` options of ESP-IDF. Look for `__wrap_mbedtls_ssl_setup` in the ELF after a change of the platform.
- `A10` After a change of a web route, watch the `[Heap]` and `[HeapUse]` lines with several pages open.

## Wi-Fi

- `W1` The station offers its own access point, joins a network, or both. A connection counts only after a fresh GOT_IP event of the same attempt. Every stage has a time limit and keeps its last failure for the page.
- `W2` Core 0 makes the Wi-Fi calls, core 1 stores the settings. Status answers never contain a saved password.
- `W3` Enterprise login is PEAP with MSCHAPv2 only. Certificate checks and the method selection stay on. The public CA bundle is the default, a private CA is optional. After a rejected login (reasons 23 and 202) the station stops trying, because repeated attempts can lock the account.
- `W4` (2026-12-24) Pinning by fingerprint is a choice for each saved network, made through the station's own access point. A certificate that is not stored is refused before the inner login, the first one too: the station keeps the login in flash before it meets the server, and a false access point could otherwise be the first. An operator approves the exact fingerprint at the access point and with a short press of USER within 60 seconds, because `W7` publishes the password. The first setup stays possible, since new logins need the access point (`W5`) and so a person near the unit. Without an OLED only the login over USB with a known fingerprint works: a press would answer a question that nobody can read. This replaced trust on first connection. After a refused certificate the station tries again every 5 minutes, but not while the OLED asks: a false access point or a second server must not keep it offline until somebody comes, and a refused server never got the login, so this cannot lock the account. An attempt in which the stored certificate was accepted stays under `W3`.
- `W5` New Enterprise credentials are accepted only through the access point. An unchanged saved login may be tried again from the client side.
- `W6` The certificate hook uses an internal SDK interface. Keep the SDK guards and check the hook again after every SDK update.
- `W7` The published default password of the access point stays, also without an OLED, because it is the way back into a station that lost its network. `tools/security_audit.py` checks it.
- `W8` (2026-12-24) IP forwarding and NAT stay off in `custom_sdkconfig`, because `W7` lets anybody nearby join the access point. `tools/sdk_bootstrap.py` refuses an SDK in which an option is on that the project sets to `n`.

## LoRa

- `L1` The radio is off by default, at 915 MHz. An initialised radio is not a paired station. No meter write goes over the air.
- `L2` Wire v1: core 0 owns SPI and interrupt, core 1 reads settings and archives. Every frame is addressed and authenticated, waits are bounded, and an old value is not sent as fresh. An ACK that matches the open frame is accepted also during the retry wait.
- `L3` Do not call polling TDMA, and do not claim a link with several stations from software tests.
- `L4` Adaptive-LoRa is vendored from commit `c95ee94`, wire 7. Never edit it. The one local patch (2026-12-14, board band 863 to 928 MHz) is recorded in `provenance.json` and is the same in the Gateway.
- `L5` One owner of the SX1262, chosen at the start. The Adaptive task and its objects exist only when that protocol is selected, because they need about 45 KB of heap.
- `L6` The position of the LoRa stream moves only after the bitmap of the Gateway accepted the record. A stored record is never skipped. After three answers "not admitted" in a row or a record that is too large, delivery reports the stop and makes one offer every 15 minutes (`U1`). The first admitted offer starts normal delivery. A record that is too large is not skipped, because all records of a stream have one size.
- `L7` Never accept the credential of a Gateway on a station, and never change the radio profile on one side only.
- `L8` HTTPS and Adaptive-LoRa never run in the same turn. Wire v1 does not suspend HTTPS. When both are set up, 10 minutes without success restart the station into the other path. The time grows to 20, 40 and 60 minutes while both paths fail. A LoRa turn without a Beacon always ends after 10 minutes, any other after 60 at the latest.
- `L9` Never derive a LoRa Node ID from the MAC address. It is assigned by the operator, and two stations with one ID would take each other's records.
- `L10` (2026-12-24) After every start the Gateway hears a station status first. Records and live values wait for one accepted status, because the Gateway tags them with the last card that it heard. After 20 statuses without acceptance they go anyway and the page reports it (`U1`).

## Diagnostics and crashes

- `D1` A diagnostic session breaks interval continuity and keeps its settings and values out of production records. Resume restores pins and saved serial settings. Stop and resume are bounded. Reading a report or a status does not pause recording.
- `D2` Silence on the bus does not prove that a module is absent, without power or damaged: the four-pin module gives no such signal. Keep measurement, statement of the operator and assumption apart.
- `D3` A search over several addresses goes on after a silent first probe. Two valid answers, also exceptions, prove communication, not a correct energy map. Compare only complete tests with equal settings.
- `D4` The page shows received bytes only when bytes were captured. Animation time is not UART time.
- `D5` The standalone sketch reads only and uses the same library as the firmware. Its recipes in `cases/` are run by host tests.
- `D6` The crash dump can contain credentials. Download and erase work only through the station's access point. The download also needs a press of USER (2026-12-24), because the password of the access point is published. The OLED shows the address that asks and the page its own, so that the press cannot serve somebody else who asked first. A dump of another build is marked and is not the cause of the present restart.

## Interface

- `I1` The page works without the internet, in English and Indonesian, with English first. No external asset.
- `I2` The kWh counter animates only accepted readings, with three decimals and a placeholder for a missing value. Animation stops under reduced motion.
- `I3` The page clock runs from the time of the station and never writes it back.
- `I4` An unsaved form is never shown as the active configuration. A form error opens the closed section that holds the field. Save of LoRa settings stays separate from Pair and Sample.
- `I5` The first USER press wakes the screen and does nothing else. A short press changes the page. A long press changes the capture slot or mutes the buzzer. While the OLED asks a question (`W4`, `D6`), the button only answers that question.
- `I6` React Bits parts are vendored with their licence and hashes. The compressed page stays under 168 KiB (2026-12-02). Fonts are separate.

## Security

- `S1` Keys, passwords and private certificates never appear in Git, logs, status answers or chat. Settings in NVS are not encrypted: who holds the board can read them.
- `S2` Device ID and key are compiled into the private image of one station. Two stations with one key would mix their records.
- `S3` No device key, serial number or MAC address in tests or documents. Card names such as `flow-01` are allowed. Examples use `192.0.2.x`, `example.invalid` and `192.168.4.1`.
- `S4` HTTPS checks chain, name and date, against the public bundle or the private root CA that was set over USB. A server certificate is refused as root, because it expires within hours or weeks.

## Build and release

- `B1` Platform, Core, SDK components and libraries are pinned to exact versions. esp-dl stays at 3.3.15, because 3.3.16 broke clean builds (2026-12-04).
- `B2` `tools/sdk_bootstrap.py` hashes platform, board, SDK options and build flags. A change of one value rebuilds the SDK. Collect such changes.
- `B3` One PlatformIO build at a time in one Core directory. A project with another `espressif32` platform uses its own Core directory, otherwise it replaces the framework.
- `B4` Versions follow SemVer with `-rc.N` until verification is complete. Hardware label and radio protocol have their own versions.
- `B5` Original code is GPL-3.0-only. Never relicense a dependency or a meter manual, and never claim plain MIT for React Bits. Shipped dependencies are named in `NOTICE` and in the notices of the page.
- `B6` A release package comes from a clean checkout without the private header. It holds the sources and never only binaries.
- `B7` Every task keeps at least 1,024 bytes of free stack. `tools/check_stack.py` checks the build. Nobody reduces a stack before bench check 14.

## Documents

- `N1` (2026-12-24) People get `README.md`, the manual in English and Indonesian, one reference and one changelog in English. Agents get `AGENTS.md` and `agentic/`. No other document. `tools/check_docs.py` refuses more files.
- `N2` (2026-12-24) Every figure has the style of the memory heap map, which the owner chose for all future figures: [figure style](figure-style.md). Figures come from `tools/generate_docs.py` with the library `tools/figures.py`. Never edit an SVG by hand. No badges.
- `N3` A mock screenshot, a drawn OLED page or a host test is never presented as a hardware result.
- `N4` Every command example names its place: computer terminal, dashboard or Serial Monitor input with baud rate and line ending. Output that a reader copies is named as output.
- `N5` Plain sentences, no em dash, no claim of certification. Never invent a test result.
