# Adaptive-LoRa Client experiment 0.1.0

Branch `LoraExperimentalv0.1.0` starts at station `5a5d2c476273e6ec6ad3b4e1f72082a2d139b270` (4.2.0-rc.12). The new dependency is Adaptive-LoRa `c95ee94bd9d8a8faf2d600e053f406cc01cbeabe` (0.3.0-alpha.1). The old snapshot was `e6181be081638f9ebb29b0a94bff488161cdcfbf` (0.2.0-alpha.4).

## Compatibility decision before implementation

The station already selects one SX1262 owner at boot. Wire v1 remains the default. Only the optional Adaptive Client changes. The existing application bytes, HTTPS path and accepted-bitmap cursor remain independent. Wire v7 retains a 28-byte header, but the schedule field at offset 24 changes from 2 to 4. These revisions cannot operate together. Use a matching Gateway with ordinary application delivery (configuration version zero), 32-byte ceiling and matching registry and RF profile. The optional record-delivery extension is outside this contract.

The old 24-byte schema 1 and AL07 pair lacks a regional profile. Preserve it in place for rollback. Require explicit reprovisioning with schema 3 application credentials and profile-bound AL08 for this experiment. Store the new pair together under a separate key. Do not infer site facts, transplant a single-sided frequency change or permit an unprofiled fallback. Both peers must use the same reviewed settings. No Gateway firmware is deployed here.

## Failure analysis

| Observation | Classification | Evidence and next check |
| --- | --- | --- |
| Revision 2 station with a revision 4 Gateway | FAIL for that combination, confirmed incompatibility | The v7 decoder checks the schedule field before admission. A shared sync word cannot fix it. Inspect both builds. |
| New provisioning CSV with the baseline station | FAIL for that combination, confirmed incompatibility | The old parser accepts only a 24-byte device record and a 109-byte AL07 record. New sizes are 36 and 141 bytes. |
| Wire v1 selected, disabled, missing credentials, unsaved draft, no matching Beacon, no offered sample or healthy HTTPS suppressing live telemetry | PARTIAL, possible intentional silence | Inspect active and stored stack, reboot flag, credential error, link phase, delivery counters and telemetry policy. A Client does not autonomously broadcast meter values. |
| Duty-limited startup | PASS by inspection, possible intentional silence on this branch | The accountant charges the whole window at boot. Let the oldest charge age out including bucket rounding. Rebooting repeatedly extends the wait. |
| TCXO, RF switch, antenna, power, PLL, BUSY, DIO1, SPI, loss, drift, watchdog or TLS pressure | NOT MEASURED | No trace identifies the installed image, peer settings or failure stage. Capture both ends before assigning a cause. |

There is no confirmed or probable physical root cause from the available evidence. The baseline's v1 path already sets DIO2, OCP and CRC. The old Adaptive adapter already polled the driver and checked authenticated results. A schedule change cannot diagnose a failed RF path.

## Architecture and timing

The selected FC03 meter feeds existing processing and immutable archives. Core 1 chooses one pending record and encodes the existing application format. The optional radio worker copies one offer into PayloadPort. The production Client follows authenticated Beacons, sends a Request in its assigned slot, verifies Grant and challenge echo, transmits encrypted DATA and waits for the signed bitmap. Only ACCEPTED advances durable delivery. Missing, unknown and refused results remain under the existing sender retry and stop policy. The Gateway consumer must implement idempotence. Radio acceptance alone says nothing about website persistence. HTTPS keeps its own worker and cursor.

The [pinned source list](../../firmware/lib/AdaptiveLoRa/provenance.json) includes both selectors, the frame codec, RF checks, airtime accountant, RadioDriver, SX1262 adapter, SecureLink and MulticlientLink. No research entry point, console or upstream task is started. The 96-byte inner frame has a 28-byte header and four-byte application prefix. The secure radio limit is 237 bytes. The Client accepts a 32-byte application ceiling. AES-CCM, P-256 signatures, per-session challenges and sequence checks remain upstream responsibilities. Session identity now comes from SecureLink. No station random boot callback substitutes for that session.

Only the Gateway selects groups. ROTATION walks the registry. FRESHNESS keeps PositionHistory for up to 128 positions, decays observations by 1/16 per turn, estimates Request likelihood and conditional delivery from outcomes and ranks expected age reduction. Saturation protection limits the feedback from infrequent polling. Forced positions take priority at twice the rotation sweep in aired turns, longest wait first. This is a selection rule, not a wall-clock delivery guarantee. Exact reservation limits each canonical group to at most eight positions on the 15 s lattice. Both rules use the same airtime admission. Optional duty pricing stays off. DATA spreading factor adaptation is independent. Neither preset creates a second history on the station. The unmodified dual-role class still physically contains the Gateway arrays.

| Context | Core | Priority and allocated stack | Ownership |
| --- | --- | --- | --- |
| Arduino loop | 0 | Arduino default, 16,384 bytes | HTTP, dashboard, Wi-Fi, SNTP, OLED, button and board UI |
| HTTPS | 0 | 1, 12,288 bytes | Existing one-element input and status mailboxes and TLS |
| Wire v1 service | 0 | 1, 8,192 bytes | Created only when wire v1 was selected |
| Adaptive worker | 0 | 5, 12,288 bytes | Only created for a valid selected Client. Owns SPI, radio, crypto and protocol |
| Acquisition | 1 | 2, 12,288 bytes | UART, RTC, tracker, Preferences, archive selection and delivery cursor |

Wi-Fi and Arduino event handling stay on core 0. Setup initializes networking, HTTP, the 8 s task watchdog and both idle subscriptions, radio status mailboxes and HTTPS before starting acquisition. The saved stack suppresses v1 before activating Adaptive. Offer depth is one, result depth four, latest view depth one. Only one offer is outstanding. Sends are nonblocking and the worker yields one tick per active iteration. Error handling waits up to 500 ms per receive. Radio retries are spaced 30 s apart. A fault reinitializes the driver and informs the same link via radioRestarted, retaining airtime charges. During bounded RadioLib detection only the radio worker drops to idle priority and leaves its watchdog subscription because detection can run ten probes. It must resubscribe before normal traffic. This does not change the watchdog for either idle task, HTTP or acquisition.

DIO1 uses the upstream IRAM timestamp latch under a short ISR critical section. The worker polls it and the pin. No SPI, allocation, crypto, logging or blocking runs in the ISR. RadioLib owns reset and bounded BUSY waits. The worker enters standby or RX, consumes IRQ status and completion timestamps, validates length and CRC, stages TX through the driver with deadline and airtime checks and returns to receive through the link. No new filesystem or IÂ²C lock enters this path. No new lock cycle was found. Timing under contention remains unmeasured.

The one-time boot copy supplies the upstream configuration and credentials. Both HTTP intake and core 1 validate the schema, role, application workload, digest, regional rules and schedule feasibility. Core 1 verifies a single 177-byte pair at alora_sec/client4. The old keys stay intact unless the operator explicitly erases credentials. The Client publishes a confirmed session floor through an atomic word. Core 1 saves the 16-byte generation and little-endian floor at alora_sec/floor4, verifies readback and retries failures after five seconds. Before verification the adapter reports no synchronous persistence to SecureLink. Check sessionFloorPending before power cycling. An interruption before commit can lose the newest replay floor. The upstream challenge and authentication checks remain active. Changing generations requires coordinated provisioning. Stock NVS and station crash dumps require physical protection. The independent application's core-dump linker policy is outside this import. The existing protected-AP crash workflow remains in place.

## Hardware and builds

Heltec WiFi LoRa 32 V3.4, ESP32-S3FN8, high-band SX1262, internal RAM only, 8 MiB QIO flash. The unchanged partition map has 20 KiB NVS, two 3 MiB application slots, 1,920 KiB filesystem and 64 KiB crash partition. Use the pinned pioarduino 6.1.19 Core, platform 55.03.311, Arduino 3.3.11, ESP-IDF 5.5.5 and RadioLib 7.8.1. The station pre-script sets RADIOLIB_STATIC_ONLY=1 globally for consistent RadioLib buffers and ADAPTIVE_LORA_SECURE_APP_ONLY=1 for application data. The historical build flags remain in the SDK cache key. ADAPTIVE_LORA_SCHEDULER alone selects the upstream rule. The Client preset describes the build, never the scheduler observed at the peer.

Computer terminal commands in PowerShell from this checkout follow. Run one PlatformIO build at a time. Preserve each log before changing presets.

```powershell
$pio = "$HOME\.platformio\penv\Scripts\platformio.exe"
$env:STATION_SCHEDULER = 'ROTATION'
& $pio run -d firmware -e heltec_v3
$env:STATION_SCHEDULER = 'FRESHNESS'
& $pio run -d firmware -e heltec_v3
./tools/test.ps1
python tools/check_docs.py
python tools/check_adaptive_lora.py --self-test
npm run build:web
node tools/preview-test.cjs playwright chromium --adaptive-lora-only
```

FRESHNESS is the explicit experimental default (1), ROTATION is the control (0). Both build the same Client role. Use Node 24.22.1 with the lockfile. For the baseline, build a clean archive of the station base SHA with its original configuration. For the cross-project test use Python 3.12, a C++17 compiler, the upstream native PlatformIO dependencies and Mbed TLS 3.6.6. In a Linux computer terminal set ADAPTIVE_LORA_MBEDTLS_DIR to those sources and run `python3 tools/test_adaptive_profile.py /path/to/Adaptive-LoRa`. The runner extracts only the pinned revision into a temporary directory. Each preset runs the real upstream codec and both scheduler paths with the station payload. A clean build has no website bearer and must never replace a provisioned station.

## Bench procedure and stop conditions

Use one Gateway and one Client on stable regulated supplies with approved antennas or a suitable attenuated 50-ohm bench setup. Verify authorization, hardware band, site facts, gain, loss, filtering, TX power and channel for both ends first. There is no approved site profile bundled here. Use the [station setup procedure](../MANUAL.md#set-up-a-station). Read Serial OUTPUT at 115200 baud on both boards. No Serial input is required. Redact credentials, identifiers and session information before sharing output.

1. **A, radio.** Verify global SPI (ESP32-S3 FSPI) mode 0 at 1 MHz with NSS 8, SCK 9, MOSI 10, MISO 11, RESET 12, BUSY 13 and DIO1 14. Check DIO2 switching, DIO3 1.8 V TCXO, 140 mA OCP, explicit header, two-byte CRC, sync 0x12, preamble 8, BW 125 kHz, CR 4/5, control SF9 and DATA SF7 to SF10. Measure actual power, initialization time, BUSY release, IRQ latency, RX turnaround, RSSI, SNR and CRC results.
2. **B, protocol.** Verify the registered Client ID, schedule 4, matched generation and application ceiling. Observe Beacon, Request, Grant, DATA and signed acceptance. Lose one ACK. Check retry bytes and cursor stability. Interrupt radio service and restart each peer separately. Check the durable floor, reconnection, authentication drops and duty waits.
3. **C, scheduling.** Record Gateway scheduler=FRESHNESS and selected positions. Repeat with ROTATION using identical traffic, loss, PHY and duration. Measure delivery gaps, information age, forced revisit turns and airtime. One Client proves exchange only. Ranking and fairness need competing registry positions and multiple active sources.
4. **D, coexistence.** Run dashboard polling, HTTPS and Modbus together through actual capture windows. Compare accepted records, actual timestamps, gaps, HTTPS ACKs and LoRa cursors. Record internal free, minimum and largest block at startup, after link, during TLS and after dashboard load, plus task high-water marks. Check heap integrity during a quiet diagnostic window.
5. **E, stress.** Repeat loss, interruption, Wi-Fi reconnects and three-tab dashboard traffic under TLS during a long soak. Stop on a watchdog reset, allocation failure, invalid heap, unauthorized RF setting, corrupted record, early cursor advance or acquisition regression. Retain redacted traces and actual duration.

## Rollback

No flash or publication is part of this experiment. For a later bench trial, select Energy Station v1 with radio disabled, save and reboot before rollback. Do not erase credentials or format storage. Restore the matching provisioned baseline application using the [release image procedure](../MANUAL.md#release-images) only with separate authorization. Never use a full-chip erase. The old image ignores client4 and floor4. The shared stack settings and cursors reflect saves and accepted deliveries, so use a separate test unit for a reversible trial.

For source rollback, with a clean experimental worktree use the computer terminal command `git switch backup-main-wifi` to use the frozen Wi-Fi baseline, or `git switch --detach 5a5d2c476273e6ec6ad3b4e1f72082a2d139b270` for the exact baseline. Neither command deletes the experiment or changes main.

## Verification log, 13â€“14 December 2026 WIB

| Check | Result | Evidence and interpretation |
| --- | --- | --- |
| Base and experimental station logic | PASS | Windows tools/test.ps1 before and after, including Modbus, Wi-Fi, Enterprise, persistence, application vectors, sender and credential parsing. The vendor self-test needed the upstream rename to board_profile.h and then rejected a changed byte. |
| Upstream native default | PASS | 460/460 under Linux C++17 with Mbed TLS 3.6.6. Includes real mixed-reporting FRESHNESS and ROTATION, scoring, revisit, packing, reservations, crypto, radio and loss tests. The Windows MinGW fallback could not compile std::clamp. |
| Entire upstream suite globally compiled with ADAPTIVE_LORA_SCHEDULER=1 | FAIL | 459 passes and one assertion failure in test_secure_link/test_main.cpp line 1646. Seed 228's ideal rotation sweep expects exactly 128 deliveries. FRESHNESS yielded 129. The test uses the compiled default in the soak harness. This does not establish a duplicate or fairness violation. Do not use this result as evidence of strict rotation equivalence. The upstream sources and assertions were left intact. Resolved on 14 December 2026 as a ROTATION-only assertion; see [Gateway pairing](#gateway-pairing-and-seed-228-resolution-14-december-2026). |
| Station and upstream secure exchange | PASS | Three cases per preset. The profile gate checks role, workload, ceiling and digest. Each run delivers the same 25-byte station telemetry through both selectors and requires one byte-identical sink delivery and an accepted result. No RF hardware participates. |
| Dashboard | PASS | Node 24.22.1, locked dependencies, 171,754 bytes gzip at base and 171,775 in this branch. Limit 172,032. Generated-byte browser regressions before and after plus the bilingual Adaptive panel. |
| HTTPS and security regression | PASS for software checks | Security audit and self-test, provisioning self-test, 75-field status schema and synthetic gas contract with website v0.12.3-alpha at a8b4640. Live TLS sessions and physical coexistence remain unmeasured. |
| Hardware acceptance | NOT MEASURED | No flash, field trace, instrumented heap, antenna measurement, soak or Gateway deployment. |

The first build overlapped another PlatformIO invocation while the shared SDK files were being generated. The first application build failed because sdkconfig.defaults was missing. Repeat builds were serialized. The small SDK bootstrap application is excluded from all station size comparisons.

## Initial target size comparison before the follow-up audit

PlatformIO reports static bytes against 327,680 RAM and 3,145,728 application flash bytes. Xtensa GDB type sizes supply the allocation figures. No board was attached. The linker debug ranges produced a warning in GDB, but the named types resolved. Object disassembly independently showed selector 1 and 0 in the respective preset functions. All three ELFs contain __wrap_mbedtls_ssl_setup.

| Bytes unless stated | Baseline | FRESHNESS | ROTATION |
| --- | ---: | ---: | ---: |
| Heltec build | PASS | PASS | PASS |
| Static RAM | 131,508 | 131,676 | 131,676 |
| Application flash | 2,087,821 | 2,106,085 | 2,106,085 |
| Conditional Runtime object | 22,048 | 31,872 | 31,872 |
| MulticlientLink within Runtime | 10,496 | 15,816 | 15,816 |
| RadioDriver within Runtime | 20 | 2,376 | 2,376 |
| SerialLogger within Runtime | 8,228 | 10,296 | 10,296 |
| SecureLink within Runtime | 2,652 | 2,716 | 2,716 |
| Adaptive queue items | 188 | 188 | 188 |
| Six command queue items | 7,776 | 8,040 | 8,040 |
| Adaptive worker stack allocation | 12,288 | 12,288 | 12,288 |
| Free internal 8-bit heap | NOT MEASURED | NOT MEASURED | NOT MEASURED |
| Largest contiguous block | NOT MEASURED | NOT MEASURED | NOT MEASURED |
| Minimum free heap | NOT MEASURED | NOT MEASURED | NOT MEASURED |
| Fragmentation and integrity | NOT MEASURED | NOT MEASURED | NOT MEASURED |
| Stack high-water mark | NOT MEASURED | NOT MEASURED | NOT MEASURED |

Static growth is 168 bytes. The selected worker needs an additional 9,824 bytes for Runtime. Queue item storage excludes FreeRTOS metadata and allocator overhead. The offer is 40 bytes, four results are 32 total and the view is 116. The six commands each grow by 44 bytes for the two longer credential fields. The one-time setup trace reports internal 8-bit free, largest and minimum before allocating Runtime. Neither the 44,160 bytes for Runtime plus stack nor the static usage includes all transient allocations. The shared link includes 128 Ã— 32 bytes of position history. The logger bounds output to 16 Ã— 640 bytes. Fixed RadioLib SPI buffers and bounded frame copies avoid resizing application packets. Mbed TLS operations can allocate temporary memory. The driver's larger object includes two 65-slot airtime rings. No stack was increased. The decisive open risk is whether a contiguous allocation and sufficient simultaneous TLS, dashboard and crypto headroom exist on the station.

The control build initially exposed an Arduino word macro collision when the profile header preceded Arduino.h. Restoring the station include order fixed it without changing FortMeter. The successful builds used matching station sources. Neither a successful build nor a passing host exchange proves field operation.

## Review map

| Change | Files |
| --- | --- |
| Pin, license and hashes | firmware/lib/AdaptiveLoRa, tools/check_adaptive_lora.py |
| Preset and library flags | firmware/platformio.ini, tools/pio_adaptive.py |
| Radio and provisioning | firmware/include/adaptive_lora_link.h, adaptive_lora_profile.h, adaptive_lora_store.h, firmware/src/adaptive_lora_link.cpp, adaptive_lora_web.cpp and main.cpp |
| Payload | firmware/include/lora_app_payload.h changed only in a comment |
| Tests | firmware/test/test_adaptive_lora_store.cpp, test_adaptive_profile.cpp, tools/test_adaptive_profile.py, preview-test.cjs and test-adaptive-lora.cjs |
| UI | web/adaptive-lora-i18n.js, web/bundle.json, firmware/include/web_ui.h |
| Documentation | English and Indonesian manuals, references and validation logs, tools/generate_docs.py, the generated sequence SVG and this record |

The complete file list is available in a computer terminal with `git diff --name-status 5a5d2c476273e6ec6ad3b4e1f72082a2d139b270 HEAD`. Modbus mappings, Wi-Fi, HTTPS, flash layout and SDK option values are unchanged. The common RadioLib build now uses static SPI buffers for both radio modes. Include wire v1 in physical regression testing.

## Client follow-up, 14 December 2026

The follow-up changes wire-v1 startup in firmware/src/lora_service.cpp and its header. Only the boot-selected worker and its work queues are created. Both status mailboxes remain available. A missing credential or failed Adaptive allocation never starts a fallback transmitter. The dashboard and firmware now require a reboot into v1 before credential erasure.

In firmware/src/main.cpp a failed filesystem lock defers cursor loading. Archive selection reads at most one day per acquisition cycle and defers floor and cursor writes in the active capture window. The sender may supersede pending telemetry with a durable record or a newer scheduled reading. The radio task uses the upstream replacement gate and waits for a committed turn to end. The sender ignores results for superseded IDs. The refusal counter now requires three consecutive NOT_ADMITTED results.

Local FRESHNESS build PASS with 131,476 bytes static RAM, 2,106,921 bytes flash and 171,780 bytes dashboard gzip. The 8,192-byte v1 stack is no longer requested on Adaptive boot. Actual free heap is NOT MEASURED. Both presets passed the focused secure exchange suite, including replacement before Request and refusal while committed. The earlier forced-selector sweep failure is still recorded above. No CI or physical acceptance is claimed for this follow-up.

## Gateway pairing and seed-228 resolution, 14 December 2026

The matching Gateway is `gedxxe/esp32-modbus-energy-gateway`, branch `LoraExperimentalv0.1.0`, on the same Heltec V3.4 board. It vendors the identical Adaptive-LoRa c95ee94 blobs and this branch's `lora_app_payload.h` byte-for-byte, checked by its `tools/check_vendor.py` against this repository's git objects. No protocol, codec or vendored file changed on this branch.

Its `tools/test_client_gateway_compatibility.py` builds this Client's encoder, `Sender` and profile gate with the upstream Gateway and Client link roles. It also runs upstream `tools/secure_provision.py` and feeds the generated `client-*.csv` through this branch's `parseCredentialCsv` and `validateProfile`, then runs the link with the real airtime accountant. Results (HOST STATE MACHINE, no RF): 495/495 checks per scheduler for PTP, PTMP up to 32 Clients, lost ACKs and resets of either peer; provisioned-credential runs pass for a bench profile and for `ID_920_923`. Durable records advance the cursor only on ACCEPTED, and NOT_ADMITTED never occurred.

| Item | Classification | Evidence |
| --- | --- | --- |
| Seed 228, 129 deliveries under FRESHNESS | INTENTIONAL PROTOCOL BEHAVIOR | Same window: 129 distinct samples, 0 from the Gateway ID, all attributed to Clients, no duplicate application delivery or false ACK (the soak harness aborts on either). 11 positions not yet served, 9 served two or three times. Within two sweeps (88 frames) every position is served. ROTATION serves each position exactly once. The assertion is a ROTATION property applied to FRESHNESS. Networks of 1, 2, 4 and 8 Clients starve no Client under either scheduler. |
| `ID_920_923` startup silence on the original build | INTENTIONAL PROTOCOL BEHAVIOR | The original accountant charged the whole one-hour window after every reset. The first Gateway Beacon and Client Request occurred about 3,660 s after boot. The Gateway credential requires a declared band filter (`rf_band_filter_required`). |

This branch now prints, from the Adaptive worker, a duty-wait notice at boot and one `[Adaptive] heap free=… largest=… min=… stack_hw=…` line every 30 s. These lines are the bench evidence for heap headroom with Wi-Fi, HTTPS, the dashboard and the radio active together. Free heap remains NOT MEASURED until a board runs this image.

## Persistent airtime history

For `ID_920_923`, the first boot after flashing without a usable airtime record charges the full duty budget and waits about 61 minutes. Keep both peers running through that wait and until the first lease is stored. Later boots use the CRC-protected record in `alora_air/ledger`. A missing, unreadable, corrupt or incompatible record returns to the full boot charge. The Client reports the result and remaining wait on Serial once at boot. While a frame does not fit, the radio worker saves the aged charges once a minute (same record, same core-1 verified write), so a reset resumes the remaining wait instead of starting a new window; ages stay frozen while the board is off, so the saved wait is never shorter than the true one. The LoRa panel shows the wait and offers "Skip wait" behind an attestation that this radio has not transmitted during the last 60 minutes (`POST /api/lora/adaptive/airtime/waive`, `attestation=SILENT_ONE_WINDOW`). The radio worker applies it only before the first frame of the boot; the duty limit applies to every later frame. A false attestation can exceed the regional limit. When both peers have budget and the Client has a record ready, a restored link can transmit within one or two 15-second frames.

The core-0 radio worker prepares a flash lease during a quiet link phase. Core 1 commits it to NVS and checks the readback before confirming it. Each lease includes a small allowance for transmission plus the TX watchdog, bounded by the remaining regional budget. A failed or interrupted write leaves the worker without new credit. A cut after commit may charge an unused lease. Restore keeps the recorded ages relative to the last snapshot, assumes zero elapsed time across shutdown, and accounts for the saved lease as used at boot. This preserves the 36 s per rolling 3,600 s rule for `ID_920_923` across the resets covered by the ledger.

The shared C++17 ledger and transport are exercised by the matching Gateway's native and provisioned-peer tests. See the [English validation log](../VALIDATION.md) and its [Indonesian counterpart](../id/VALIDATION.md) for verification status. A previous image that can transmit without updating the ledger, or a switch through a different radio stack, requires invalidating the retained ledger before relying on Adaptive restore.

## Board band opened to 863-928 MHz, 14 December 2026

At the owner's request the vendored `board_profile.h` now accepts 863-928 MHz (Heltec V3.4 HF variant) instead of 902-928 MHz, so a Gateway can provision `EU_868_SRD` (868.0-868.6 MHz, 16.1 dBm EIRP, 1 % per hour). The change is recorded as a local patch in `firmware/lib/AdaptiveLoRa/provenance.json` and matches the Gateway byte for byte. Both peers must run firmware with this patch before an EU network is used. Frequency hopping (`US_FCC_15_247_FHSS`) remains unavailable: the link uses one channel.

## Station status heartbeat (2026-12-15)

Bench capture with a diagnostic build (Client COM8, Gateway COM10, US_FCC_15_249, 915.000 MHz): the Client authenticated every Beacon (`rx=5 auth=5 auth_drop=0`, RSSI -28 dBm, SNR 11 dB) but never transmitted, because it offered POWER_TELEMETRY only with a fresh Modbus reading and a valid clock. A Client without a meter, or with a DS3231 that does not answer, was therefore invisible to the Gateway, and the panel said "searching" while it was synchronised.

The Client now sends the 13-byte station status record ([layout](../REFERENCE.md#binary-layout)) while synchronised and idle. After the change the Gateway logged `V3_DATA_RX` from Client 2 (-27 dBm, 12 dB SNR) and `app_ack=1`; the Client reported `accepted=1`. The link phase is "online" while authenticated Beacons arrive. The 30-second Serial line adds `radio rx/auth/auth_drop/stale/radio_err submitted accepted` and the public header of the last received frame.

## LoraExperimental v0.2.1 Client handoff

The [website contract](WEBSITE_CONTRACT_V0_2_0.md) binds the local HTTPS identity and the uploaded AL08 Client credential to one website card. Station status now appends a little-endian CRC-32 fingerprint of the compiled website device ID. The shared codec accepts both status lengths. Checkpoint and hourly gas encodings stay byte-for-byte compatible with the existing website event builders. When a website meter profile is compiled in, both paths filter archived checkpoints by that profile before forwarding. Captures for other profiles remain local.

The Heltec V3 runs one transport per boot because the Adaptive-LoRa runtime and a TLS handshake compete for internal RAM. A Wi-Fi turn allocates no Adaptive-LoRa runtime. A LoRa turn pauses the HTTPS worker with status `lora_transport_active`. Power-on selects Wi-Fi when the firmware includes the website header and station networking is configured. Otherwise it selects LoRa.

Wi-Fi success requires an accepted heartbeat while no durable checkpoint or hourly record has waited more than 10 minutes for website acceptance. After the minimum boot dwell, the Wi-Fi turn ends when either the time since the last healthy heartbeat or the age of the oldest unaccepted durable record reaches the current failure window. On LoRa, the same failure window applies to missing Gateway Beacons and unaccepted durable records. An accepted Beacon with no overdue durable record qualifies as LoRa success. A failed Wi-Fi turn followed by a failed LoRa turn raises the window from 10 to 20, 40 and at most 60 minutes. A LoRa turn in which no Beacon was heard still ends after 10 minutes, so a station without a Gateway in reach returns to Wi-Fi soon after the website is back. Success on either path resets the window to 10 minutes. The station still tests direct HTTPS after 60 minutes on LoRa because wire v7 has no website delivery status. The timers use 64-bit uptime. Each record's waiting time is tracked during the active turn without applying subsequent RTC corrections.

The acquisition task owns both the retained mode and backoff state. Only `ESP_RST_SW` restores them. Failed Adaptive startup resumes HTTPS immediately and retains Wi-Fi for the next restart only if a station network is configured.

The TLS guard skips an attempt below a 28 KiB largest block or 60 KiB free internal heap. The Wi-Fi uploader still applies the upload-clock guard, capture-window holds and server rate limits. A valid heartbeat clears a temporary credential rejection. A matching reading receipt clears a reading failure. Independent power cursors resume at the oldest day within each path's 30-day lookback window.

The panel shows the preferred path and last success ages. Direct success is an authenticated website heartbeat or reading receipt. LoRa success is a gateway bitmap ACK. Adaptive-LoRa carries power checkpoints, live power telemetry and hourly gas records. Gas watch samples and five-minute gas trends remain HTTPS-only because the contract defines no matching LoRa kinds for them. See the [validation log](../VALIDATION.md) for software and hardware evidence.
