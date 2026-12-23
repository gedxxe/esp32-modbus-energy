# Heltec V3.4 validation

**English** · [Bahasa Indonesia](id/VALIDATION.md)

## 2026-12-23 · Client 4.2.0-rc.14 on a bench board

One spare Heltec V3.4 board at a desk ran the rc.14 image built from `171f09a`, on a copy of the `flow-02`
storage of 22 December, without a DS3231 and without an RS485 meter. It used enterprise Wi-Fi and a test
website on a laptop that uses the validators of the real website. The values were read from the serial
lines and from the test website. This is bench evidence for this image only.

**Meter mode.** With erased settings the board chose gas mode from its card, with slave 1 and 9600 baud,
and printed no message about a wrong mode. With power mode saved it named gas mode as the mode to choose.
In the next 11 minutes the website accepted 45 heartbeats, no reading was sent and the station did not
change to LoRa. After gas mode was saved again, records arrived without a restart: 3 hourly records and 6
trend points in 30 seconds. An earlier attempt at this step does not count, because the test website had
been stopped by mistake.

**Refused records.** The website refused three hourly records with 409, 400 and 413. Each was set aside
and the next record followed. Answers with 401 and 503, a hanging answer and cut connections set nothing
aside, and the upload went on by itself after each of them. More than ten minutes after the first refusal
the station was still on Wi-Fi. The list of three survived a restart, and the website then accepted all
three. At the end it held all 35 hourly records without a gap or a duplicate, and nothing was dropped. The
run ended with 84 of 415 trend points delivered, so the complete trend backlog was not shown for this
image. When the website refused every record, the station set 16 aside, reported a full list and waited at
the next record.

**Time server and records from the future.** The address set over USB was saved, used after the restart
and removed again. In a second run the clock was set to 22 December 00:05, before 19 of the 35 stored
hours. The website received the 16 hours that had passed and none of the others. After the clock was
right, the other 19 followed, without a duplicate.

**Memory.** The least free heap during uploads was 75,272 bytes. No memory failure, unplanned restart or
crash occurred in these runs.

**Bench errors.** Three checks of the first run with a wrong clock failed. After its second restart the
station most likely took the real time from a fixed time server, while the test website was about a day
behind. It then sent heartbeats and held its records. This is inferred, because no line prints the clock
value. After the website had the right time, 15 of 35 hours arrived in the 150 seconds that the check
allowed.

**Not shown on a board.** The offer of a full list of 16 after a restart, the clock carried over a change
of transport and the end of a LoRa turn after 10 minutes without a Beacon were not tested. The reaction to
a failing flash, the NTP drift over 72 hours and everything that needs a meter, 24 hours, power cuts or an
installed station are open as well. See checks 18 and 49 to 54 of the [board
checklist](../agentic/workflows/board-checklist.md).

## 2026-12-23 · Client 4.2.0-rc.14, host checks

The native suites and the document, web and provenance checks of
`ci.yml` that need no firmware build passed on this branch and on a trial merge with the upload branch,
where the test of the uploader against every website answer passed as well. The changed `main.cpp` passed
a syntax check with the ESP32-S3 compiler, which is not a firmware build. Checks 49 to 54 of the
[board checklist](../agentic/workflows/board-checklist.md) cover the new meter mode and clock behaviour.
The bench entry above gives the results of the image itself.

## 2026-12-23 · Client 4.2.0-rc.13 on a bench board

Two spare Heltec V3.4 boards at a desk ran the rc.13 image built from `e9c51ee`, without a DS3231 and
without an RS485 meter. Every value below was read from the serial lines. It is bench evidence for this
image only. Nothing here was measured with a meter on the bus, over 24 hours or on an installed station.

The image of `flow-01` started with empty storage on the real website over WPA2-Enterprise. The 802.1X
login succeeded on the first attempt, the clock came from NTP, the private root CA was installed over USB
and 24 of 24 heartbeats were accepted. The idle heap was 104,020 bytes free with a 51,188-byte largest
block, above the calculated 93,300 to 101,200. During uploads the least free heap was 82,968 bytes and
the least of main RAM 43,188 bytes, with `memory_failures=0`. The board had no saved meter mode and
therefore ran in power mode, so it sent no readings until gas mode was chosen. rc.14 fixes this.

The image of `flow-02` ran on a copy of the rc.12 storage of 22 December against a test website on a
laptop that uses the validators of the real website. The station mounted and read that storage, with 415
trend points and the hourly records queued. With one client on the station access point, uploads kept
83,640 to 98,456 bytes free, a least value of 75,816 and 36,036 bytes in main RAM, without a memory
failure or an unplanned restart. With 30 % of the connections cut nothing was lost or refused. After 80
seconds of `503` and 80 seconds without an answer nothing was dropped and the trend points resumed by
themselves. At the end the test website held all 35 hourly records and 415 trend points of that storage,
without a gap or a duplicate.

The same image showed two weaknesses that rc.14 addresses. An hourly record answered with `409
EVENT_CONFLICT` stopped the hourly stream at that record, with the next attempt after 900 seconds, while
the trend points continued. That refused record also counted as a record waiting for transport, so about
ten minutes later the station restarted into a LoRa turn although the website was healthy. Without a
Gateway it sent nothing until it returned to Wi-Fi about ten minutes later.

In that LoRa turn, with one access point client, the heap was 54,348 to 54,724 bytes free, the least value
35,708, the largest block 31,732, the least of main RAM 284 bytes and the largest block of main RAM 13,812
bytes. Main RAM was most likely filled by the 802.1X login, and further requests came from the separate
SRAM. This is inferred from times and sizes. No allocation failed.

The checks of the [board checklist](../agentic/workflows/board-checklist.md) that need a meter, 24 hours,
power cuts or an installed station are still open.

## 2026-12-22 · Client upload and heap rework, host checks only

The native suites passed on Windows with GCC, including three new ones for heap admission, upload
scheduling and pending hourly records. They cover the edge of each limit, 100 rounds of alternating
demand between uploads and pages, 20 deferred attempts without a change in the retry delay, a queue of
209 trends and 17 hourly records, a website that rejects 50 trend points, failed flash writes, and a
restart request close to an hour boundary. The changed source files also passed a syntax check with the
pinned Xtensa compiler, which produces no object code.

A host run of the pinned Mbed TLS sources with dynamic buffers gave a handshake peak of 14,308 bytes for
an RSA-2048 chain and 21,948 bytes for RSA-4096, without the TLS context, HTTP client and socket. The
memory saving in the changelog is calculated from object sizes.

A second pass added a simulated day of rescue attempts, in which 703 of 1,407 sessions carried stored
records, and a file test with failing opens, failing status queries, short reads, failing renames and
damaged content. One hundred failures of each kind skipped no day, lost no hour, started no empty
checkpoint day and changed no stored byte. The rules that decide about
records, retries and admission were also replaced by the old ones, and the matching tests then failed.

A third pass simulated flash faults. With `EIO` or `EBADMSG` on a staging or day file, that file was set
aside after one minute and all 95 later hours were saved, while `ENOMEM` and `EINVAL` skipped nothing in
100 attempts over 25 minutes. A damaged day file next to a valid backup kept 239 of 239 hours with up to
eight older `.bad` files present.

No firmware was linked or flashed for this entry. The bench entry of 23 December above measured the
resulting rc.13 image.

## 2026-12-20 · LoraExperimental v0.3.0 Client bench baseline

The installed Client reported 72,692 to 72,708 bytes of free heap on COM8 at 605 and 665 seconds of
uptime, with a 35,688-byte minimum and a 31,732-byte largest free block. The loop and acquisition task
stack high-water marks were 7,244 and 5,076 free bytes. The Adaptive task was inactive. The station
reported 11 accepted HTTPS heartbeats, zero failures or heap skips, and a 31,732-byte largest internal
allocation before the last POST. It was waiting for a meter reading, so these are heartbeat and idle
observations. They leave the PEAP, Modbus and radio workload peaks unmeasured.

The native suite passed. A host fixture also checked BSSID matching, advertised PMF flags, truncated
RSN elements and observer cleanup. The rebuilt SDK passed the PlatformIO cache check at 12:07 WIB,
then all four fingerprinted SDK files changed at 12:11 WIB during the Client build. The application
stopped at the certificate-date compile guard. The scan firmware still needs a verified build, a flash
and three scans on COM8.

## 2026-12-16 · Client production re-audit

The native Adaptive-LoRa sender suite passed 209 assertions, including the failed-pair backoff, recovery on either transport, and the Wi-Fi switch when an unaccepted durable record reaches its deadline despite a recent heartbeat. The native archive suite passed its staging, promotion and interrupted-write checks. The task diagnostics now report ESP-IDF stack high-water marks in bytes.

The software checks cover policy and archive behavior. Verify meter select, save and remove with a pre-existing archive on the station, and measure the task stack under that workload. Offline failover, RTC retention across controlled restart, and TLS and radio behavior also require bench verification.

The task stack gate (`tools/check_stack.py`) first failed meter-acquisition (768 bytes spare on gas hourly promotion) and iot-https-uplink (640 bytes spare on a heartbeat POST). Both stacks are now 13 KiB and every task keeps at least 1 KiB spare. On a Heltec V3.4 with no reachable station network, the flashed build left its power-on Wi-Fi turn after 10 minutes ("no healthy website heartbeat within the failure window"), restarted into LoRa, joined the re-paired Gateway and had its status heartbeats accepted. No meter was connected, so no power telemetry was sent.

## 2026-12-16 · LoraExperimental v0.2.1 Client transport policy

The native Adaptive-LoRa sender suite passed 154 assertions. It covers power-on transport selection, software-reset handoff validation, Adaptive startup fallback, heartbeat and durable-record health, the 60-minute LoRa limit, and restart timing across the 32-bit millisecond rollover. The Adaptive-LoRa provenance check passed for all 42 files. Documentation and the current-tree credential scan passed.

The locked PlatformIO build passed for `heltec_v3`. PlatformIO reported 136,484 bytes of static RAM and 2,198,053 bytes of flash.

This entry records software checks. Reset behavior, Wi-Fi and LoRa failover with a live meter, Gateway-to-website delivery, and TLS heap headroom during recovery require bench verification.

## 2026-12-16 · LoraExperimental v0.2.0 Client

**Bench, alternating transports.** Heltec V3.4 Client with the office-001 website header and a stored Adaptive-LoRa credential; the Gateway (gw_jre_1, node 2 bound to office-001, fingerprint `c3ac4edc`) was held silent in its ROM bootloader. The LoRa boot started at 15:34:32 with the Adaptive runtime (32,368 bytes) and HTTPS paused. At 15:44:28 the station logged "switching to Wi-Fi: no Gateway Beacon for 10 min" and restarted (`RTC_SW_CPU_RST`). The Wi-Fi boot allocated no Adaptive runtime and had 73 KB free with a 31.7 KB largest block. Three of three heartbeats were accepted with no TLS heap skip; the minimum free heap was 35,232 bytes. The development website recorded office-001 with `last_transport=wifi`. Before the fix in this entry, a Wi-Fi boot still allocated the runtime (30 KB free, 18 KB largest) and the 36 KB guard skipped every attempt. For the return path, office-001 was set inactive on the development website at 16:17, so heartbeats failed (logged as `heartbeat_transport_failed`, not as HTTP 401). At 16:27:04 the station logged "switching to LoRa: no website success for 10 min", restarted and booted in LoRa mode; the card was reactivated at once. Authenticated Beacons arrived within 30 s, the first submission was accepted at 16:28:40, and the website refreshed the node 2 binding at 16:28:15. The upstream line `V3_SESSION,result=floor_write_failed` is expected: the station adapter queues the floor and core 1 wrote session 945 with read-back (no `session floor write failed` line). Website deduplication with a real meter is not yet tested.


The Windows native suite passed for the 13- and 17-byte station status layouts, fingerprint `dev_source` → `7c98d70e`, byte-identical checkpoint and hourly gas JSON, the eight Wi-Fi/website/LoRa availability combinations and disjoint telemetry boot IDs. The Adaptive-LoRa provenance self-test rejected a modified upstream byte. The contract and both shared firmware headers matched the Gateway checkout byte for byte.

The generated dashboard fit at 171,914 bytes gzip with Node 24.22.1. Chromium ran the generated bytes against a localhost device mock and verified HTTPS → LoRa → HTTPS, last success on both paths, the unavailable state and the bilingual panel at widths from 320 to 1440 px.

The clean-credential `heltec_v3` build passed with 133,276 bytes of static RAM and 2,115,953 bytes of flash reported by PlatformIO. The ELF contains `__wrap_mbedtls_ssl_setup`. The build was not flashed.

Hardware failover and website deduplication with a provisioned station and gateway remain unverified. The bench sequence is a working direct HTTPS upload, a Wi-Fi or website outage, a gateway-relayed upload to the same card and restored direct delivery. The gateway bitmap alone provides evidence only of station-to-gateway receipt.

## 2026-12-15 · Self-stress bench build

`self_http_stress.h` (identical in both repositories, SHA-256 pinned in the Gateway's `tools/check_vendor.py`) runs bench-only scenarios against the board's own web server through lwIP loopback, so the laptop keeps its network: STALL (read 256 bytes of a large document, then stop reading for 12 s), BURST (complete requests back to back), FLOOD (more simultaneous sockets than the server accepts), SLOW (header one byte per 400 ms), ABORT (TCP reset mid-response) and SQUEEZE (hold a heap block during a request). Every 30 s it prints `[Stress] ...` with heap free/minimum/largest, request/response/503 counts, runs/failures/worst time per scenario, and the worst complete-request time per path. Each repository passes only its path list; every parameter is a `STRESS_*` build define.

Station: `PLATFORMIO_BUILD_FLAGS="-D STATION_STRESS=1" pio run -t upload` (paths `/api/status`, `/`, `/assets/app.js`, `/api/history`); the flag stays on the default env so the SDK cache is reused. Never install this image.

Finding: a Meter Lab discovery start panicked with `Stack canary watchpoint triggered (meter-acquisiti)`. Measured with `-fstack-usage`, the chain acquisition 5120 + processCommands 3440 + processMeterLab 2864 + MeterDiscovery::begin 3184 bytes exceeded the 12,288-byte task stack; `*this=MeterDiscovery{}` built a 2,964-byte temporary. MeterDiscovery now resets in place (begin 224 bytes) and the command buffer is static (processCommands 2096 bytes): the chain is 10,304 bytes. A `[Stack]` line reports the minimum stack margin of loopTask, acquisition and the Adaptive task once a minute. Under stress the station answered every request; it refuses with 503 when the largest block is short (minimum free heap about 13.5 KB).

## 2026-12-15 · Task watchdog while streaming /api/status

The bench Client's boot history recorded `task_wdt`, `int_wdt` and `panic` resets. The stored core dump (task watchdog, loopTask on CPU 0), read from the `coredump` partition and symbolised against a local build of the same commit, showed loopTask inside `/api/status` blocked in `NetworkClient::write` -> `select()`: Arduino's `WebServer::sendContent` writes the chunk terminator with a blocking write. `BoundedWebServer::sendChunk` now sends every byte of a chunked response through the 5 s bounded writer. `./tools/test.ps1` and the firmware build passed; a 10-minute bench capture had no reset. The `int_wdt` and `panic` dumps were overwritten before analysis: NOT DIAGNOSED.

## 2026-12-15 · Station status heartbeat

Hardware bench, two Heltec V3.4 a few metres apart, US_FCC_15_249 at 915.000 MHz: before the change the Client authenticated every Beacon but sent nothing; after it the Gateway received the status record (`V3_DATA_RX`, -27 dBm, 12 dB SNR, `app_ack=1`). `./tools/test.ps1` and the firmware build passed. A real Modbus meter, the ID_920_923 duty profile and multi-Client operation were NOT MEASURED in this session.

## 2026-12-14 · Airtime wait checkpoint and operator waiver

The shared `airtime_ledger.h` (byte-identical with the Gateway) saves the remaining duty wait once a minute and offers an operator waiver before the first frame of a boot. The shared ledger native tests (including 10,000 randomized power-cut sequences with wait checkpoints, worst 16.97 s of 36 s), `./tools/test.ps1`, the Adaptive-LoRa browser test, the vendor self-test and the FRESHNESS build passed. Wait resume and waiver on the board are NOT MEASURED.

## 2026-12-14 · Board band 863-928 MHz

The vendored board profile accepts 863-928 MHz for `EU_868_SRD` (owner decision, recorded local patch identical to the Gateway). `python tools/check_adaptive_lora.py --self-test`, `./tools/test.ps1` and the FRESHNESS build were run for this change. RF performance at 868 MHz is NOT MEASURED.

## 2026-12-14 · Persistent Adaptive-LoRa airtime

The [experiment record](engineering/LORA_EXPERIMENTAL_V0_1_0.md#persistent-airtime-history) describes the flash lease, power-cut recovery and boot diagnostics. The first `ID_920_923` boot with no usable record still waits about 61 minutes. The station native suite, documentation check and Adaptive-LoRa vendor self-test passed. The shared ledger native tests passed 10,000 randomized power-cut sequences. Recovery timing, NVS brownout behavior, airtime and heap on the board remain unmeasured.

## 2026-12-14 · Gateway pairing and trial diagnostics

The Adaptive worker now prints a duty-wait notice at boot and an `[Adaptive] heap free/largest/min/stack_hw` line every 30 s; no protocol, codec, vendored or web bytes changed. `./tools/test.ps1` and `python tools/check_docs.py` passed. The FRESHNESS `heltec_v3` build passed with 131,476 bytes static RAM and 2,107,897 bytes flash. The Gateway repository's cross-repository suite passed with this branch's encoder, sender, credential parser and profile gate, including credentials generated by upstream `secure_provision.py` for a bench profile and `ID_920_923` (first transmission about 3,660 s after boot under the duty charge). The seed-228 sweep is resolved as a ROTATION-only assertion ([details](engineering/LORA_EXPERIMENTAL_V0_1_0.md#gateway-pairing-and-seed-228-resolution-14-december-2026)). Free heap and physical RF remain NOT MEASURED.

## 2026-12-14 · LoRa Client follow-up audit

The local heltec_v3 FRESHNESS build passed with 131,476 bytes static RAM, 2,106,921 bytes flash and the TLS wrapper present. Adaptive boot avoids allocating the 8,192-byte wire-v1 stack. Station native tests, six integration cases across both presets and the bilingual Adaptive browser check passed. Coverage includes pre-Request replacement, post-Request refusal, late ACK isolation and the credential erase interlock. Runtime heap, physical RF, watchdog margins and concurrent HTTPS remain unmeasured. The earlier upstream rotation assertion remains open.

## 2026-12-14 · Experimental Adaptive-LoRa Client

The [experiment record](engineering/LORA_EXPERIMENTAL_V0_1_0.md) covers the isolated schedule 4 Client. The baseline, ROTATION and FRESHNESS Heltec builds passed. The native station suite, generated dashboard, gas website contract and six station integration cases passed. Upstream default passed 460 tests. Forcing FRESHNESS across the entire upstream suite failed one exact rotation sweep assertion (129 deliveries versus 128 expected). Static RAM rose by 168 bytes and the optional Runtime object grew by 9,824 bytes. Physical RF, heap, TLS coexistence and watchdog margins remain unmeasured. No station was flashed.

## Gas trend store-and-forward for 4.2.0-rc.12

`./tools/test.ps1` passed, including the new `test_gas_trend_store` executable. It covers ring wraparound over 4,032 slots with the oldest day's 288 unacknowledged records counted as dropped, a refused write after a clock rollback, CRC rejection of every single-byte change in a record, a power loss after 10 of 32 bytes of a capture and after 31 bytes of a retire record (the truncated record is ignored after reboot and the next append pads to a record boundary), retirement only after an acknowledgement, retirement on the duplicate receipt (HTTP 200 with the same `event_id`), the 14-day cut-off one second either side and removal of a day whose last possible capture is 14 days old, a quarantined damaged header and a file from another binding. `test_iot_contract` checks the capture window at 0, 120 and 121 seconds and **Read now** with device clock offsets of −30, −2, 0 and +2 seconds against the website clock. `python tools/test_iot_status_schema.py` verified the four new status fields.

With `IOT_WEB_CONTRACT_PATH` set to the website 0.12.3-alpha checkout, `node tools/test-iot-gas-contract.cjs` passed. A trend body rebuilt from a stored ring record was accepted by the website validator at 0 and 120 seconds and 13 days later, a 121-second capture was refused on both sides, and the website's actual ingest handler with a stub database returned new (201) and duplicate (200) receipts that the firmware retires, `EVENT_CONFLICT` and `TREND_EXPIRED` (409) that it retires as rejected, and `IOT_GAS_TREND_NOT_READY` (503) and rate limiting (429) that keep the record.

The LittleFS budget below is computed by the native test from the firmware's own constants. The `spiffs` partition is 0x1e0000 bytes, 480 blocks of 4,096 bytes. Files up to 512 bytes are stored inline in directory metadata; each directory entry is budgeted at 64 bytes and each metadata pair (two blocks) at 1,024 bytes of entries, the minimum after a split.

| Contents | Bound | Blocks | Bytes |
| --- | --- | ---: | ---: |
| Power CSV `/d<day>.csv` | 31 days × 1,080 B | 31 | 126,976 |
| Power captures `/c<day>.bin` | 31 days × 446 B, inline | 0 | 0 |
| Gas hourly `/gh<n>.bin` | 62 days × 778 B | 62 | 253,952 |
| ACK cursors (HTTPS power and gas, Adaptive-LoRa) | 8 × 20 B, inline | 0 | 0 |
| Staging copies (`pending.csv`, `capture.pending`, `gas-hour.pending`) | 3 × 1 block | 3 | 12,288 |
| Quarantined staging copies `.bad` to `.bad9` (only after corruption) | 18 × 1 block | 18 | 73,728 |
| Directory metadata | 23,778 B in 24 pairs | 48 | 196,608 |
| Superblock pair and copy-on-write reserve | 2 + 4 | 6 | 24,576 |
| **Existing worst case** | | **168** | **688,128 (35.0%)** |
| Gas trend ring `/gt<n>.bin` (new) | 14 days × 19,216 B (5 blocks each) | 70 | 286,720 |
| Trend quarantine `/gt.bad` (new, only after corruption) | 1 × 19,216 B | 5 | 20,480 |
| Additional directory metadata (new) | 25 pairs instead of 24 | 2 | 8,192 |
| **Worst case with the ring** | | **245** | **1,003,520 (51.0%)** |
| **Free** | | **235** | **962,560 (49.0%)** |

The 25% free requirement holds with 14 days, so the ring keeps 4,032 slots. A trend record is 32 bytes and a day file at most 19,216 bytes. Settings, crash records, the core dump and web assets are not on LittleFS (NVS, the `coredump` partition and the application image). Power archives are retired one exact day per rollover, so a power station that stayed off for more than a day can keep older power files beyond 31 days; no power files are written in Gas mode.

RAM: the ring keeps no backlog in memory. It reads 256-byte chunks on the uplink task stack and holds only the newest point (32 bytes of sample and times) in RAM. The new static objects in the linked ELF are `ring` (24 bytes), `filesystem` (4), `adapter` (1) and `ready` (1); none is over 1 KiB. The unprovisioned `pio run -d firmware -e heltec_v3` passed with 131,508 bytes of static RAM (40.1%) and 2,087,805 bytes of application flash (66.4%), against 131,468 and 2,087,573 bytes for `bc40d98`; in that build the uplink worker is compiled out. To measure the uplink itself, the same build was repeated with a synthetic header produced by the website's generator (dummy key, `synthetic.invalid` endpoint, never flashed): 133,612 bytes of static RAM and 2,167,681 bytes of flash, against 133,564 and 2,160,901 bytes for the `bc40d98` uplink sources, so 48 bytes of static RAM and 6,780 bytes of flash. The ELF contains `__wrap_mbedtls_ssl_setup`. Runtime heap and the uplink task's stack high-water mark were not measured; they need a provisioned station.

TLS buffers, Wi-Fi settings, pins, LoRa, OLED and HTTP connection handling are unchanged. Reusing one TLS connection (HTTP keep-alive) needs a heap measurement on the station first and remains a follow-up. Hardware validation of the ring, including a Wi-Fi outage of at least 20 minutes followed by the backlog upload, is pending.

## 2026-12-05 repository consolidation

The bilingual manual, technical reference and landing pages now link to the same topics in both languages. The cleanup retired 52 guides and removed four unused source or tool files. The generator reproduced the 48 SVGs checked by the documentation tool. Relative links and images were checked against exact filename case.

The Windows native suite, documentation checker, tracked-file security audit, Adaptive-LoRa provenance check and IoT status schema check passed. The web build and its reproducibility check ran with Node 24.22.1 and produced 171,754 gzip bytes within the 168 KiB budget. The browser suite exercised the embedded bundle against a simulated API and rendered all 48 SVGs. This verification covered source and browser behavior. Firmware compilation, release packaging and hardware tests remain pending.

## Gas live and crash diagnostics for 4.2.0-rc.11

Windows native tests covered decision counts across repeated samples and ELF prefix match, mismatch and unknown cases. The IoT schema test checked the live status fields, and the generated dashboard test showed a different-build dump alongside retained previous-run heap data. Serial delivery, the active viewer lease and live POST results require a provisioned station with its meter connected and the website live view open.

## Shared diagnostic log for 4.2.0-rc.10

The provisioned `pio run -d firmware -e heltec_v3` build passed with 133,452 bytes of static RAM, against 141,804 bytes for the same build of 4.2.0-rc.9. In the linked images `diagnosticView` fell from 8,352 to 160 bytes, which is also the queue item size, and `diagnosticLogView` added one 8,193-byte shared log. Hardware acceptance of `/api/diagnostic` and the heap figures in `/api/status` is pending.

## Rev.5 wiring for 4.2.0-rc.9

On 4 December 2026 a bare-board pin test ran on the station Heltec V3.4 with only jumper wires fitted. GPIO47 driven HIGH and LOW never reached GPIO48 and an 8-byte 9600-baud UART frame returned zero bytes in every round. GPIO4 to GPIO5, GPIO41 to GPIO42, GPIO42 to GPIO41, GPIO7 to GPIO40 and GPIO40 to GPIO7 passed both the level test and the UART frame comparison. With a scanner, the soldered Rev.3 path returned no byte for 1,198 FC03 and FC04 queries across eight baud rates and four frame formats, while the same flow meter answered over RS485 on ordinary GPIOs. The Rev.5 firmware was built without an SDK rebuild. Hardware acceptance on the soldered Rev.5 board is pending.

## Five-minute gas trend for 4.2.0-rc.8

`./tools/test.ps1` passed the native suite, including byte-exact trend JSON, slot boundaries, missing metrics, payload capacity and retry classification. `python tools/test_iot_status_schema.py` verified the three new status fields. `python tools/security_audit.py --current` passed. `node tools/test-iot-gas-contract.cjs` verified the firmware trend body against the website validator in the local gas-trend API checkout and exercised the existing heartbeat and live receipts using a stub database.

With Node 24.22.1, `npm ci` and `npm run build:web` passed. The gzip payload stayed at 171,555 bytes. `python tools/check_docs.py` passed the version, documentation and asset checks.

The unprovisioned Heltec `pio run` reused the verified SDK cache and used 139,708 bytes of static RAM (42.6%) and 2,093,265 bytes of application flash (66.5%). The ELF contains `__wrap_mbedtls_ssl_setup`. These figures are from the build that uses the stock HTTP request path and checks gas deadlines before starting HTTPS.

`python tools/package.py` verified the release ZIP, partition layout and manifest hashes. Hardware validation remains pending.

## HTTPS heap for 4.2.0-rc.7

On 3 December 2026, the field station on rc.6 in Gas mode had Wi-Fi at −51 dBm and a valid RTC sample 220 ms old. `/api/status` reported 11 heartbeat attempts, zero accepted and 11 failures, with `heartbeat_tls_out_of_memory`, TLS error 32512 (`MBEDTLS_ERR_SSL_ALLOC_FAILED`) and transport error 28674 (`ESP_ERR_HTTP_CONNECT`). Before posting, 46,604 bytes of internal heap were free and the largest block was 31,732 bytes. The station had no PSRAM. The asymmetric TLS buffer fix has yet to be verified on hardware.

`./tools/test.ps1` passed all 13 native executables and four companion checks. `python tools/test_iot_status_schema.py` passed its 55-field check and the conditional field checks. `python tools/check_iot_provision.py --self-test` passed. `python tools/security_audit.py --current` passed after scanning 397 files and extracting four PDF text streams.

`python tools/check_docs.py` passed after regeneration updated the bundle version and npm metadata hashes. The gzip payload stayed at 171,555 bytes within the 168 KiB limit. The unprovisioned `pio run` build passed with 145,340 bytes of static RAM (44.4%) and 2,103,161 bytes of application flash (66.9%). `python tools/package.py` verified the 405-file release ZIP, including the partition layout, ZIP CRCs and manifest hashes. Hardware testing remains pending.

With the TLS change, `pio run` rebuilt the SDK and application. The generated SDK configuration and the compiled SDK header both enable asymmetric TLS records with 16,384 bytes inbound and 4,096 bytes outbound. The unprovisioned application uses 145,340 bytes of static RAM (44.4%) and 2,103,137 bytes of flash (66.9%), a decrease of 24 flash bytes from the gas clock diagnostic build.

The provisioned asymmetric build was flashed to the field station. Handshakes then failed later, during certificate verification: serial showed `esp-x509-crt-bundle: PK verify failed with error 0x10` (`MBEDTLS_ERR_MPI_ALLOC_FAILED`), TLS error 0x3000 and a 64-byte minimum free heap, also with no dashboard client. The website's TLS 1.2 certificate record measured 3,978 bytes. The next build adds `CONFIG_MBEDTLS_SSL_PROTO_DTLS=n` and `CONFIG_MBEDTLS_DYNAMIC_BUFFER=y`. The compiled SDK header confirmed `CONFIG_MBEDTLS_DYNAMIC_BUFFER 1` without DTLS. Sharing the core-0 snapshot lowered provisioned static RAM from 147,436 to 141,804 bytes. On the first boot the serial log still showed allocation failures inside the RSA operation (`0x4290`) with a 596-byte minimum, so success was intermittent. The owner then confirmed that the station connected to the website with this build. Arduino 3.3.11 replaces the SDK dynamic Wi-Fi RX buffer count with 32 at runtime, which is the remaining suspect for the heap consumed during a handshake. The follow-up caps it and needs a separate hardware check.

An independent review of the field ELF then found no `__wrap_mbedtls_ssl_*` symbols and no `--wrap` options in the Arduino `ld_flags`, although `libmbedtls_2.a` defines all twelve wrappers. The flashed build therefore still used fixed TLS buffers. `tools/pio_tls_wrap.py` adds the same twelve `--wrap` options as ESP-IDF's mbedTLS CMakeLists when the compiled SDK header enables dynamic buffers. The `waiting_for_gas_clock` diagnostic from this candidate was withdrawn because it could replace a retry status and reset `lastHttp`. The rebuilt image with linked wrappers has yet to be flashed and measured.

## Dashboard restoration and local recovery for 4.2.0-rc.2

The Windows native suite passed, including the captured gas frames, power profiles, ModbusMaster transport, LoRa stores and delivery, and fragmented HTTP request framing. The HTTP server receives a request within a five-second budget while yielding to the scheduler. The Arduino parser reads the complete buffered request. This removes a path where the live parser could stall the UI core and trigger the watchdog.

Node 24.22.1 reproduced the committed 168,913-byte gzip bundle within the 168 KiB budget. Browser regressions passed for the restored layout and RS485 playback, gas and power views, meter discovery, Enterprise Wi-Fi, and both LoRa protocols. The storage test exercised the generated dashboard and the flash-resident recovery page. It checked the failed-probe requirement, typed format confirmation, queued completion and separate restart using a mock device. The website contract check used the adjacent website checkout with synthetic gas credentials and stubbed persistence.

The clean Heltec release built with 168,108 bytes of static RAM (51.3%) and 2,081,989 bytes of app flash (66.2% of the 3 MiB slot). The separate local build with HTTPS provisioning used 170,204 bytes of static RAM and 2,151,681 bytes of app flash. The standalone FortSerialDebug sketch built successfully.

Verification used host tests and compiled images. Bench acceptance still needs AP association with and without loading the dashboard, checks of the reset reason over USB Serial at 115200 baud, and verified radio startup and RF exchange for each selected stack. The watchdog path was identified in source. A reset log from the affected station is needed to establish its field cause.

## Adaptive-LoRa compile integration for 4.2.0-rc.2

The [source provenance](../firmware/lib/AdaptiveLoRa/PROVENANCE.md) records the 36 files copied byte for byte from Adaptive-LoRa `e6181be`. The hashes and staged Git objects matched upstream. The checker rejected a one-byte edit in a temporary copy, and none of the 23 upstream header names collided with station files.

The `pio run` build compiled all 12 vendored source files and the station assertions for wire v7, schedule version 2 and the 32-byte bench payload. Against the `7ff6f318` baseline, linked RAM stayed at 163,420 bytes (49.9%) and flash at 1,937,449 bytes (61.6%). The effective ESP-IDF configuration enables HKDF, CCM, ECDSA and P-256. The SDK's Mbed TLS port enables CTR-DRBG in its C configuration header.

`pio run -d examples/FortSerialDebug`, `./tools/test.ps1`, `python tools/check_docs.py` and all eight browser suites passed. The browser checks used the committed gzip and a simulated local API. This package defers the release ZIP. Verification is software-only.

## Flow meter candidate 4.1.0-rc.1

The shared ModbusMaster path replayed all 14 captured gas turbine responses and matched the expected standard flow and total volume. Native checks covered the exact pre-change power heartbeat, telemetry and checkpoint bodies, the separate gas fields, hourly timing and missing records, archive CRC and immutable rows, totalizer rollover and drops, alarm hysteresis and debounce, and version 1 settings recovery and version 2 readback.

Chromium exercised the embedded gzip against a simulated API. The checks included saved serial and alarm settings, the live dial, zero, missing and stale samples, the 24/48-hour WIB chart with gaps, the alarm badge, the website profile warning, return to power checkpoints, English and Indonesian, reduced motion, and mobile layout. The gzip bundle uses 162,538 bytes of its 163,840-byte budget.

The website contract check compiled an unchanged synthetic header generated by the website. The website validators accepted the firmware's heartbeat, hourly and live bodies and rejected mixed readings and a late capture. The firmware parser accepted watched and idle replies from the website ingest handler with a stub database, and rejected the rate-limit response as an acknowledgement.

The meter map has been identified on the standalone reader and compared with the meter display. The combined Rev.3 firmware, DS3231 hour timing on the board, actual website HTTPS delivery and viewing, local alarm output, and physical totalizer rollover remain to be checked in service. No board was flashed and the meter bus was untouched during these software checks. [Flow meter guide](MANUAL.md#gas-flow-operation)

## Software audit on 1 December 2026

| Check | Evidence |
| --- | --- |
| Wiring and board ownership | The Rev.3 drawing matches UART1 GPIO47/48, direction GPIO4, DS3231 GPIO6/7 and PWM GPIO5. Heltec V3.2 is the reference for the onboard routes on the owner-specified V3.4 target. Generated netlists check the external and internal assignments for overlap. |
| Firmware and diagnostic | Both compiled using pioarduino 55.03.311, Arduino ESP32 3.3.11 and ESP-IDF 5.5.5. Main uses 1,908,785 of 3,145,728 app-slot bytes and 156,940 of 327,680 bytes of static RAM reported by PlatformIO. The sketch uses 336,051 app-slot bytes and 35,064 static RAM bytes. The compiled SDK reports 8 MB flash, no PSRAM, internal TLS and certificate-date checks. |
| Native tests | Passed ModbusMaster FC03 frames and errors, actual INO recipes, checkpoint timing and interrupted writes, settings recovery, station and PEAP adapter behavior, LoRa address/session/ACK rules and the 863 to 928 MHz bounds. The independent Energy Station v1 HMAC vector passed. |
| Dashboard and diagrams | Microsoft Edge exercised the actual firmware gzip with local simulated APIs, including EN/ID, traces, AP/client/dual recovery, LoRa state, key handling and pairing controls. The 34 generated and local SVGs rendered. Gzip payload is 163,717 bytes against 163,840. |
| Release package | The packager checks the 8 MB partition table and its MD5, app0 selection, component offsets, merged application bytes, ZIP CRC and per-file SHA-256. The public image was built from a clean tree without the local IoT header. |

PlatformIO reports static allocations. Record minimum free heap, the largest contiguous block and stack high-water while PEAP, LoRa and the browser operate together on Heltec.

## HTTPS uplink software checks

`./tools/test.ps1` passed, including the clock guard boundaries, unclamped skew and reading rejection policy. `python tools/check_docs.py` passed its documentation, asset, link and version checks. The website clone at `77a0cca70b00db886c3b8d6baf71707ee204e7b0` passed `npm ci --ignore-scripts --omit=dev`. With `IOT_WEB_CONTRACT_PATH` set to its `iot-contract.js`, `node tools/test-iot-gas-contract.cjs` passed the stubbed ingest and firmware ACK checks, including a 232-byte gas heartbeat reply with a 64-character device ID.

Source review traced a clock revision change through the power uploader. It invalidates the website clock reference before both the checkpoint and live upload gates and makes the next heartbeat due, subject to the existing backoff and request scheduling. In both meter modes, a clock hold can replace the general uplink status only after the first accepted heartbeat.

From `firmware/`, `pio run` built `heltec_v3` successfully using the installed PlatformIO executable. This worktree had no local IoT credentials. PlatformIO reported 49.9% static RAM (163,420 of 327,680 bytes) and 61.6% flash (1,937,449 of 3,145,728 application slot bytes).

No hardware or website deployment was exercised. The release package was not rebuilt in this change. The coordinator deferred it to the release cut on 2026-12-02.

## LoRa application payload v1 software checks

`./tools/test.ps1` passed the existing byte-identical power body assertions after the checkpoint builder extraction. After the codec was added, it also passed the 17-, 25-, 29- and 32-byte fixed vectors, strict decoding, capture-window and calendar bounds, and exact website event comparison. The power and gas checkpoints match the direct HTTPS builders. Telemetry matches the direct builder with current rounded to binary32.

From `firmware/`, `pio run` built `heltec_v3` with 49.9% static RAM (163,420 of 327,680 bytes) and 61.6% flash (1,937,449 of 3,145,728 application-slot bytes). `pio run -d examples/FortSerialDebug` also succeeded. The website clone at `77a0cca70b00db886c3b8d6baf71707ee204e7b0` passed `npm ci --ignore-scripts --omit=dev`. With `IOT_WEB_CONTRACT_PATH` set to its `iot-contract.js`, `node tools/test-iot-gas-contract.cjs` passed the stubbed ingest checks and firmware response parsing before and after the codec was added.

`python tools/check_docs.py` passed for 61 Markdown files, 447 links and anchors, 34 SVGs, 25 wires, the pin map and the existing 4.2.0-rc.1 build version.

The checks exercised host software, builds and a stubbed website handler. Hardware, RF and a website deployment were outside this verification. The coordinator deferred the release ZIP rebuild to the release cut. [Application payload specification](REFERENCE.md#lora-application-payload)

## Hardware acceptance

The `4.0.0-rc.1` baseline procedure used Rev.3 wiring and expected `heltec-v3.4` in the USB log. The procedure called for comparing a CRC-valid sample to the installed meter total, checking that the DS3231 advanced across a power cycle, and verifying that an admitted checkpoint landed on the expected WIB day. The mount-failure and recovery checks were separate.

Test AP, station, dual and router loss. Use an IT test account to confirm PEAP, lease recovery, certificate/date rejection and internal heap margin. Test LoRa while the dashboard is open. An authenticated HELLO ACK, one matching live sample and a checkpoint request establish the initial link. Measure retries and packet loss before expanding the deployment. Physical power, UART timing, OLED, buzzer, RF and live Enterprise remain field checks.

## Adaptive-LoRa station records for 4.2.0-rc.2

`firmware/test/test_adaptive_lora_store.cpp` passed under `g++ -std=c++11 -Wall -Wextra -Werror`. Its client and gateway vectors were produced by the upstream `config_blob()` and `credential_blob()` functions of Adaptive-LoRa `e6181be`, extracted from `tools/secure_provision.py` and run with synthetic key bytes. The test covers stack bank selection, generation wrap, corruption fallback to wire v1 and failed readback, every credential field rule against the upstream loaders, gateway refusal above the 1 KiB client limit, LF and CRLF files, upstream registry arithmetic and cursor identity, stream and position checks. The records are not yet used by the firmware, so no hardware behaviour changed. Verification is software-only and the release ZIP is deferred to the release cut.

## Adaptive-LoRa v7 client runtime for 4.2.0-rc.2

`pio run` built `heltec_v3` without warnings. Static RAM is 168,124 bytes (51.3%) and flash 2,064,361 bytes (65.6%) of the 3 MiB application slot, compared with 163,420 bytes and 1,937,449 bytes before the runtime. The upstream link, log queue and credential record (about 23 KiB) are allocated on the heap only when Adaptive-LoRa is selected, so a wire-v1 station keeps that memory. `pio run -d examples/FortSerialDebug` also passed.

`./tools/test.ps1` passed, including the new sender test: a durable record is never skipped, re-offered bytes get a fresh offer ID, late results for an old ID are ignored, the cursor is written only after ACCEPTED and retried on a failed write, three `NOT_ADMITTED` results stop delivery, telemetry is dropped instead of retried, retry deadlines survive `millis()` wrap, and LoRa and HTTPS boot IDs never share the top bit. The rule-11 CI steps (`security_audit.py` with history, `check_iot_provision.py`, `test_iot_status_schema.py`, `check_adaptive_lora.py`, `generate_docs.py` with no asset diff, `check_docs.py`) and the gas website contract check against website `77a0cca` passed.

The web bundle was rebuilt with Node 24.22.1 at 160,525 bytes gzip of the 160 KiB budget. `check:web`, `test:ui`, `test:lora`, `test:flow-meter`, `test:enterprise`, `test:meter-lab` and the new `test:adaptive-lora` passed against the localhost mock. The new suite uploads a synthetic client CSV, checks that gateway files are refused by name and by device role, that the CSV is sent unchanged and never stored in the browser, and that protocol, reset and simulated link states render from 320 to 1440 pixels in both languages.

No RF exchange with a physical Adaptive-LoRa gateway was made. Link timing on the board, P-256 verification time next to TLS on core 0, and heap headroom with HTTPS and Adaptive-LoRa running together still need bench measurement. The release ZIP is deferred to the release cut.

## Low-level-triggered buzzer fix for 4.2.0-rc.2

The owner reported on 2 December 2026 that the buzzer sounded continuously from boot. The installed module is low-level triggered, while the firmware idled GPIO5 LOW and wrote duty 0 for silence. The fix drives GPIO5 HIGH as the first statement of `setup()`, attaches LEDC and inverts its output through the GPIO matrix with `ledcOutputInvert`, and falls back to a plain HIGH output if LEDC cannot be attached or inverted. The Arduino-ESP32 3.3.11 source confirms that `ledcWriteTone` changes only the timer and duty, so the inversion persists. `./tools/test.ps1` passed with a new compile-time check of the silent level, and `pio run` built `heltec_v3` at 51.3% RAM and 65.6% flash. The silent idle and the melody still need to be confirmed by ear on the installed module.

## Dashboard crash, RTC bus and blank storage for 4.2.0-rc.3

The owner's Serial log showed `abort()` on core 0. The backtrace, decoded against the matching local ELF (`6445df2bc`), runs from `operator new` in `WebServer::sendHeader` through `WebServer::send` in the `/api/status` handler: the heap was exhausted while that handler held the full JSON document and a full `String` copy. Large responses now stream from the document with `measureJson()` and a 512-byte writer, the status checkpoints are built in place, large polled routes refuse with `503 low_memory` below a 12 KiB contiguous block, and the server drops a request below a 4 KiB block before WebServer allocates its arguments. The same log showed a continuous `ESP_ERR_INVALID_STATE` I2C flood from the DS3231 reads. The bus is now reinitialised after three failures and probed every five seconds. A fully erased LittleFS partition is initialised at boot.

`./tools/test.ps1` passed and `pio run` built `heltec_v3` with the local HTTPS header at 170,212 bytes of static RAM. Heap headroom while the dashboard, HTTPS and LoRa run together, the RTC wiring and the radio start still need confirmation on the station.

## Crash forensics and integration audit for 4.2.0-rc.4

Four audit packages were prepared from the rc.3 base. The storage, Wi-Fi and flow/logging commits were reviewed line by line and integrated. Two behaviours in the flow/logging commit were corrected before merging: a single permanently invalid checkpoint and a gas acknowledgement older than the 62-day ring would each have paused delivery forever. Both now report the condition and continue. The Wi-Fi scan reader no longer calls the HTTP server while it copies driver records. The Arduino core's `WiFiScanClass::_scanDone()` was checked in the installed framework: it returns early unless `WIFI_SCANNING_BIT` is set, so the driver list stays available to the firmware's own reader.

The framework's prebuilt SDK configuration already enables ELF core dumps to flash with CRC32 checksums, so no partition or build flag change was needed. The new code reads the stored summary at boot, records the reset reason history on core 1 and adds `/api/crash`, `/api/crash/download` and `/api/crash/erase`.

`./tools/test.ps1` passed, including the new boot history and storage probe tests. `pio run` built `heltec_v3` with 170,420 bytes of static RAM and 2,159,161 bytes of flash. The web bundle is 169,704 bytes gzip. `python tools/check_docs.py` passed. The full browser suite, `--storage-only` and the new `--crash-only` check passed against the localhost mock. A real panic, the core dump download through the access point, the boot history after a brownout and heap headroom with several phones connected still need confirmation on the station.

## RTC deadlock, storage and memory on the field station for 4.2.0-rc.5

These checks ran on the owner's Heltec V3.4 over USB on 2 and 3 December 2026.

The core dump stored by the rc.4 reset was decoded with GDB against the matching ELF (`e7506e3031f9`). The `meter-acquisition` thread was blocked in `xQueueSemaphoreTake` called from `TwoWire::end()` (`Wire.cpp:330`) inside `rtcRead()`. This confirms the deadlock described in the changelog.

A temporary read-only I2C scanner was flashed to the application slot and then replaced by the station firmware. SDA stayed high with the internal pull-down enabled, so the module's pull-up is present. SCL read low with the pull-down enabled, so SCL has no pull-up. No address acknowledged at 100 kHz or 10 kHz. The SCL connection between the DS3231 and GPIO7 is open on this unit.

The spiffs region was read with `esptool read_flash`: 479 of 480 sectors were erased, including blocks 0 and 1, and one sector at `0x5F000` held unstructured bytes. A copy was kept, the region was erased with `esptool erase_region`, and the boot initialised and mounted LittleFS.

The rc.5 build was then flashed. The station booted with the DS3231 still disconnected. It printed one `rtc_not_responding` line, produced no further I2C errors and had no watchdog reset during the observed minutes. Moving rarely used certificate, clock-recovery and command buffers from static RAM to short heap allocations reduced static RAM from 170,420 to 147,380 bytes. Idle free heap rose from 28,308 to 51,452 bytes and the largest free block from 18,420 to 31,732 bytes.

`./tools/test.ps1`, `python tools/check_docs.py`, `python tools/test_iot_status_schema.py`, and the `--storage-only`, `--crash-only` and full browser suites passed. Not yet confirmed on hardware: several phones on the dashboard at once, a core dump download through the access point, a dashboard format of a `no_superblock` partition, and the DS3231 after its SCL wire is repaired.

## Dashboard heap budget on the field station for 4.2.0-rc.6

All measurements ran on the owner's Heltec V3.4 with the DS3231 disconnected (open SCL joint) on 3 December 2026. A computer joined the station access point, while Serial was recorded on COM8. Each request's heap low-water mark was taken with `heap_caps_monitor_local_minimum_free_size_start()` around the handler.

**Why the dashboard stayed on Connecting.** The rc.5 `/api/status` contained raw control bytes in `adaptiveLora.link.error`, which browsers reject. ArduinoJson 7 stores a `const char[N]` value by pointer, and the field came from a local copy that no longer existed at serialization. All 29 char-array assignments now copy their text through `jsonText()`.

**Why the station crashed with two phones.**
- Decoded core dumps showed `operator new` failing in `WebServer::sendHeader` under `/api/status`.
- Per-request measurement on rc.5 showed `/api/status` holding 26 to 31 KB of the roughly 44 KB free, with occasional minima of 56 to 896 bytes.
- The largest part was the 13.4 KB `meterProfiles` array, rebuilt on every poll.
- Writing responses in 512-byte pieces also inflated lwIP segment memory.

**Two pre-release attempts failed on hardware and were removed:**
- A separate OLED task cost 13.6 KB of heap.
- An output floor waited on heap held by its own response.

**Final build:**
- `/api/status` is streamed with chunked transfer, `meterProfiles` one profile at a time.
- Responses are written in 2 x MSS pieces.
- `custom_sdkconfig` caps dynamic Wi-Fi RX buffers at 12, disables A-MPDU and sets the TCP send buffer to 2872 bytes. The compiled `sdkconfig.h` was checked for these values.

Results with this build:
- Sequentially requesting each endpoint, no request lowered free heap below 16 KB.
- Multi-client run for two minutes: three dashboard tabs in separate browser contexts plus a client polling `/api/status` every second.
  - 148 of 148 tab status replies were valid JSON, with no failed requests and no Connecting or Connection lost samples.
  - The poller received 92 of 92 replies.
  - The station did not reset.
  - The lowest free heap was 12,816 bytes.

`./tools/test.ps1`, `python tools/check_docs.py`, `python tools/test_iot_status_schema.py` and the full, `--storage-only` and `--crash-only` browser suites passed. All clients in these runs shared one Wi-Fi association from the test computer. Four separate phones at the access point limit and a station with HTTPS uploads active at the same time were not measured.
