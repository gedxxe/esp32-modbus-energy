# Midea Energy Station technical reference

**English** · [Bahasa Indonesia](id/REFERENCE.md)

<a id="how-to-read-this-reference"></a>

## How to read this reference

This reference describes the Heltec station firmware **4.2.0-rc.14**. Start with the installed meter profile for register interpretation and with the selected radio protocol for gateway integration. Read the test evidence in each section as specific to its source and configuration. PDF page numbers count the cover as page 1. [Project overview](../README.md) · [Software and hardware validation](VALIDATION.md)

[Design decisions and limitations](#design-decisions-and-limitations) · [Meter profiles](#meter-profiles) · [Gas flow meter register map](#gas-flow-meter-register-map) · [Record formats](#record-formats) · [LoRa wire protocol](#lora-wire-protocol) · [LoRa point to multipoint](#lora-point-to-multipoint) · [LoRa application payload](#lora-application-payload) · [Adaptive-LoRa protocol](#adaptive-lora-protocol) · [C3 gateway handoff](#c3-gateway-handoff)

<a id="design-decisions-and-limitations"></a>

## Design decisions and limitations

Firmware 4.2.0-rc.14 targets `heltec_v3` only: Heltec WiFi LoRa 32 V3.4, ESP32-S3FN8, 8 MB flash, internal RAM, onboard OLED and high-band SX1262. UART1 Rev.5 uses GPIO42 for DI, GPIO40 for RO and GPIO41 for tied DE and /RE. GPIO47 and GPIO48 remain unused. DS3231 uses GPIO6 SDA and GPIO7 SCL. GPIO5 starts HIGH and uses inverted LEDC for the active-low buzzer. Boot does not wait for USB Serial and acquisition starts without an OLED. [Board pins](../firmware/lib/FortMeter/src/HeltecBoardPins.h) · [Signal netlist](wiring-netlist.csv)

The Heltec reads one configured RS485 source. Core 1 owns UART, acquisition and storage, while core 0 serves the dashboard and owns the OLED, buzzer and Wi-Fi and LoRa drivers. The cores exchange snapshots and commands through queues. Power and gas use separate storage and upload records. [Meter profiles](#meter-profiles) · [Flow meter](#gas-flow-meter-register-map)

Discovery uses the shared read-only FC03 transport. Its evidence, named flash registry and immutable checkpoint source IDs are described in the operator guide. [Meter discovery](MANUAL.md#meter-discovery) · [Habuer field reference](#habuer)

Version 3.1.0 retired the v1 software-gap collector and moved polling, discovery and standalone diagnostics to FortMeter. FortTransport defaults to ModbusMaster 2.0.1+fort.1 and also provides the bounded raw FC03 mode selected for ADL400 and Schneider.

The [meter mode](#gas-flow-meter-register-map) is a separate settings bank. Core 1 switches the same UART at a transaction boundary and interrupts power continuity before another measurement map can run. Gas samples have their own validity and freshness state.

<a id="uart-and-transceiver-state"></a>

### UART and transceiver state


<p align="center"><img src="assets/modbus-fc03-frame.svg" alt="Hex bytes of FC03 request and reply for 0x0082, including CRC and ABCD decode to 123456." width="920"></p>
<p align="center"><sub><b>Figure 1.1</b> A synthetic Fort exchange shows byte order, CRC placement and the decoding of two words into an unsigned counter.</sub></p>

<p align="center"><img src="assets/rs485-direction-timing.svg" alt="Schematic GPIO41 direction, GPIO42 TX and GPIO40 RX traces on a microsecond axis." width="920"></p>
<p align="center"><sub><b>Figure 1.2</b> Direction settles for 100 µs before transmission and again after UART flush switches the transceiver to receive.</sub></p>

<p align="center"><img src="assets/rtu-timing.svg" alt="Fort energy request bytes above a schematic manual-direction exchange." width="920"></p>
<p align="center"><sub><b>Figure 1.3</b> The eight-byte FC03 request transmits while the driver is enabled, followed by a bounded reply wait.</sub></p>


These are RTU byte layouts. The address and word count are big-endian, and the CRC16 is low byte first. A validated exception can establish contact during discovery. It never supplies a production measurement.

| Frame | Fields in wire order | Bytes |
| --- | --- | ---: |
| Request | Slave ID, `0x03`, start address u16, word count u16, CRC16 | 8 |
| Data response | Slave ID, `0x03`, byte count `2 × words`, register data, CRC16 | `5 + 2 × words` |
| Exception response | Slave ID, `0x83`, exception code, CRC16 | 5 |

The Rev.5 wiring uses GPIO42→DI, GPIO40←RO and GPIO41→DE+/RE. FortTransport configures the line in receive mode before beginning UART1. ModbusMaster drains the receive stream, calls preTransmission to assert direction and wait 100 µs, writes its eight-byte request, flushes the UART transmitter, and calls postTransmission to deassert direction and wait 100 µs. Reception then completes when the expected response length has been collected, or returns a status at the configured timeout. A complete reply does not need a task-observed t3.5 delimiter.

The default inter-request spacing is 200 ms and the response timeout is 2000 ms, matching the successful sketch. The waiting path cooperates with the scheduler, services the watchdog and checks stop/resume. The adapter bounds pre-TX draining and capture storage so continuous input cannot turn a buffer operation into an unbounded loop. Automatic direction is an explicit connection setting, with no DE-/RE GPIO transitions in that mode.

The upstream transaction loop remains recognizable in `firmware/lib/FortMeter/src/ModbusMaster.cpp`. The documented patch adds runtime timeout, cancellation and initialization fixes. It does not replace the request builder with a custom scanner parser. `provenance.json` records upstream and current hashes, and `fort-hooks.patch` records changes. The wrapper separately verifies ID, function, requested byte count, exact captured length and CRC, including exception frames because upstream 2.0.1 returns those before its normal CRC check. Capture limits prevent oversized input from reaching the upstream ADU buffer without a bound.

Application code exposes only FC03 reads. A complete request echo is rejected and is never stripped to manufacture a response. Extra buffered bytes also fail strict acceptance. Raw traffic and ModbusMaster status remain visible even when a value is rejected. UART and I2C are hardware peripherals, so the GPIO direction callbacks and CRC loop do not bit-bang their serial waveforms.

The raw FC03 path can wait through noise, an eight-byte local echo or a bad candidate for a distinct matching frame. Echo alone never qualifies as meter data. ADL400 discovery retains the verified frame in its evidence record and preserves the raw burst in the trace. The standard ModbusMaster path retains its strict echo and trailing-byte rejection. Compare captures only when both runs completed with the same profile, link, direction pin, settling and gap settings. The transceiver provides no independent presence or power-good signal, so a silent UART or weak-pull observation cannot establish module condition. [Transport](../firmware/lib/FortMeter/src/FortTransport.h) · [ModbusMaster provenance](../firmware/lib/FortMeter/third_party/ModbusMaster/provenance.json) · [Service-hook patch](../firmware/lib/FortMeter/third_party/ModbusMaster/fort-hooks.patch)

<a id="task-and-lock-model"></a>

### Task and lock model


<p align="center"><img src="assets/core-ownership.svg" alt="Core 0 and core 1 responsibilities, with directional queue arrows and shared I²C and filesystem mutexes." width="920"></p>
<p align="center"><sub><b>Figure 1.4</b> The station separates hardware and persistence ownership and moves copied data through bounded queues.</sub></p>

<p align="center"><img src="assets/architecture.svg" alt="Two ESP32 task panels connected by command and snapshot queues." width="920"></p>
<p align="center"><sub><b>Figure 1.5</b> The UI and acquisition tasks exchange commands and snapshots through RTOS queues.</sub></p>


Core 1's acquisition task owns UART1, ModbusMaster, direction GPIO, Preferences and tracker mutation. Core 0 owns the synchronous WebServer, button/OLED UI and passive buzzer on the onboard target. Core 0 submits value-copy commands rather than entering the UART or NVS driver. Core 1 publishes snapshots through a single-element overwrite queue. The diagnostic view also crosses a single-element queue. Its log, which retains the newest 8 KiB and a discard count, is one shared copy under a mutex: core 1 skips and retries a publish instead of waiting, and the HTTP handler holds the lock only while ArduinoJson copies the text.

Ordinary controls carry a command ID, admission time and mode revision. Core 1 validates disruptive controls again at execution, rejecting requests older than ten seconds or belonging to another mode revision. LED/mute/raw-capture controls execute at transaction boundaries, so their NVS writes do not intentionally interrupt UART collection. At most six ordinary controls and sixteen inactive diagnostic inputs are handled per outer pass, leaving time for acquisition and idle/system tasks.

Stop/resume uses a separate mailbox and a cancellation generation. Only core 1 removes diagnostic inputs, which avoids the former cross-core reset/peek race. Input admitted after Resume belongs to a later generation and can enter a new session. The transport checks cancellation inside its receive loop as well as during delays, including when input remains continuously available.

I2C is protected by a mutex, with RTC operations bounded by driver timeouts and OLED refresh allowed to skip a busy lock. Filesystem writes use a separate bounded mutex, and no normal path holds both locks while waiting for network output. HTTP response writes are nonblocking in 2 × MSS (2872-byte) chunks with a five-second budget and watchdog/LED service. The upstream request parser remains a separate on-device load-testing boundary.

<a id="acquisition-and-scheduling"></a>

### Acquisition and scheduling

A failed contact attempt reads only the selected profile's probe and backs off for three seconds, avoiding a burst through the entire profile when the link is unavailable. Once contact succeeds, normal polling targets a two-second period, ratios refresh on their existing retry/backoff schedule, and electrical comparison values refresh approximately every ten seconds. Each transaction has its own bound, so target periods can lengthen under timeouts. These are cooperative periods, not hard real-time deadlines.

Fort and Acrel secondary energy reads are independent of ratio validation. Raw secondary kWh remains visible when CT/PT is unavailable, but the primary counter and Tracker receive no fabricated or unscaled substitute. The energy timestamp is bracketed by reads of the active clock, and slow or inconsistent brackets interrupt continuity instead of producing a complete interval.

The allocation-free `MeterReadings.h` policy separates wire transactions from typed snapshot acceptance. Required fields come from `MeterProfiles.h`, and production and diagnostics share the same policy. Habuer requires four independent requests at 0x0030, 0x0032, 0x0034 and 0x0035. The last two starting addresses overlap by design in the supplied reference, so a bulk-read optimization would change the proven transactions. A candidate replaces the accepted snapshot only after all required transport and value checks pass. Habuer active energy is the UInt32 total multiplied by 0.1, with no extra CT/PT read or multiplication. Optional current, voltage and power descriptors are absent instead of pointing to guessed registers.

The timestamp pair brackets the actual energy request within the four-query group. A 2.5-second group budget and the checkpoint admission rules reject slow candidates for recording. Snapshot failure interrupts continuity, while the last accepted readings retain their age. Reactive kvarh remains live telemetry and does not change the active-kWh checkpoint schema.

<a id="rtc-counter-conversion-and-continuity"></a>

### RTC, counter conversion and continuity


<p align="center"><img src="assets/energy-decode-pipeline.svg" alt="FC03 to ABCD, typed decode, scale, secondary CT/PT or direct total, then validation and atomic acceptance." width="920"></p>
<p align="center"><sub><b>Figure 1.6</b> The profile controls decoding and scaling, and only a complete required-reading set replaces the accepted snapshot.</sub></p>


The DS3231 stores UTC. WIB determines display, local day selection and both the ten checkpoint times and the nine legacy interval windows. The Fort production counter is `uint32_secondary × 0.001 × PT_num / PT_den × CT`, evaluated in double precision with validated nonzero ratios. Changes to ratios, raw-counter decreases, excessive increases, loss or change of the active clock, reboot and sample gaps beyond 15 seconds all break continuity. Completed intervals survive that interruption. Only the legacy interval tracker interpolates, using accepted neighboring samples inside the gap limit.

A valid DS3231 supplies the clock first. After the station obtains an IP address, ESP-IDF SNTP uses the servers in [clock_source.h](../firmware/include/clock_source.h). A successful response must pass the calendar and retained-day checks before it can supply timestamps. The last accepted sync advances using monotonic time for up to 72 hours, including during an outage. That time counts the crystal; at an assumed 40 ppm it drifts about 10 seconds in 72 hours, which was not measured. When the next answer moves the clock, no gas hour, five-minute slot or power checkpoint is stored twice. A forward step can skip the one time it jumps over: a gas hour with a step of more than two seconds, a power checkpoint with more than five. In the host test a step of 15 seconds skips the gas hour at 16 of the 3,600 seconds of an hour, and a step of 10 seconds at 11. A controlled software restart, such as a change of transport or the dashboard restart, keeps that clock: directly before the restart the station stores the UTC, the age of the NTP answer and the RTC timer in RTC memory with a checksum (`ntp_carry.h`). The next start uses it once, only after a software reset that took less than five minutes, and the age keeps counting from the real NTP answer. The DS3231 is repaired only from an answer of the present run that is less than six hours old, never from a carried one. After a power cut, a crash or a watchdog reset the station waits for a new NTP answer. With neither source available, timed recording and HTTPS upload wait.

Core 0 copies each SNTP sample to core 1 and sets the TLS system clock from the selected source. Core 1 may repair a present DS3231 that fails oscillator or calendar validation. It makes one guarded write attempt per boot and logs the outcome. A readable RTC earlier than the protected day remains unchanged. A source switch increments the clock revision and interrupts ongoing record admission. The OLED status page and `/api/status` report the active source. The API also reports `ntpSyncAgeMs`, which starts as null. Checkpoint and hourly record formats are unchanged. SNTP uses unauthenticated time servers.

An operator can store one more time server over USB ([steps](MANUAL.md#clock)). `ntp_server.h` accepts a host name or a dotted IPv4 address of up to 63 characters and keeps it as plain text under the NVS key `ntp_server` in the namespace `fort`. An absent key means that no server was set. The SDK holds three SNTP servers (`CONFIG_LWIP_SNTP_MAX_SERVERS`), so a stored server takes the first place and the third fixed server is left out. lwIP does not ask a server again after an answer with stratum 0, which a server that is not synchronised gives. With a stored server the station therefore starts SNTP again after 15 minutes without a first answer, or 15 minutes after a missed three-hour poll.

`clock_guard.h` validates calendar bounds and protects the retained day even when RTC health is false. A queued phone timestamp is compensated for whole seconds spent waiting, bounded to ten seconds, then checked again before writing. Automatic rollover also refuses a day earlier than the retained records. The OLED rotation flag applies before any boot/recovery drawing and does not affect timekeeping.

<a id="scan-controller"></a>

### Scan controller

The bounded scan separates CRC-valid FC03 contact from acceptance of a production map. It can test one or two stop bits, and persists independently confirmed raw evidence in Meter Lab before a reading profile is selected.

Discovery enumerates the saved ID/format first, then the selected current-format or 18-format range without duplicate candidates. Its probe comes from the profile descriptor, which this reference lists in each profile table. A valid data response or CRC-checked exception is repeated once. Only a second valid contact promotes a candidate. The scan result remains distinct from profile compatibility, because an exception can prove protocol contact without proving the requested register is readable.

Direction is retained from the selected connection throughout the search. Settings are not reconfigured on the meter and no broadcast/write functions are called. Failed probes are not misreported as proof of a defective module. Cancellation is serviced during a request and the saved production connection is restored afterward.

Discovery can enumerate six baud rates for Fort and five for the supplied ADL400 revision, each with N/E/O parity. The default 18-format, 247-ID matrix has 4,446 candidates. At two seconds per silent request it can take about three hours with spacing. Narrow the range when settings are known, preserve the selected direction and continue a multi-address plan after any silent first probe.

<a id="persistence-and-export"></a>

### Persistence and export

The v2 connection record uses a new magic while retaining its 12-byte layout, assigning former padding bytes to direction and a reserved byte. CRC-valid v1 connection records are migrated to the confirmed manual installation while keeping slave ID, baud and parity. Active-day/LED records are unchanged. A failed migration write is surfaced as storage failure rather than reported as saved.

A day checkpoint has a magic and CRC. CSV replacement writes a temporary file and uses a backup-preserving install sequence. Failure keeps recoverable copies. LittleFS initializes a partition at boot only if it reads entirely as 0xFF. A failed mount on a populated partition requires explicit recovery or confirmation before formatting. CSV downloads copy a small bounded file under lock, then release filesystem ownership before network transfer. Retention is limited to the configured 31-day archive window.

Dashboard format requires a failed mount probe, a present partition, typed `FORMAT` confirmation and a safe capture window. The physical boot confirmation is available after a failed mount. Both paths preserve recovery options until format is deliberately requested.

<a id="http-and-browser-delivery"></a>

### HTTP and browser delivery

`fort::jsonText()` copies character arrays into ArduinoJson documents. The HTTP owner guards the largest free heap block after building JSON and closes the socket below 4 KB. It streams `/api/status` with chunked transfer and emits large arrays such as `meterProfiles` one element at a time. The installed gzip dashboard and the bounded writer also preserve a usable heap margin. [Web bundle provenance](../web/bundle.json)

The API publishes transport identity, direction, last Modbus status, primary/secondary energy and direct comparison registers. HTTP 202 only acknowledges queue admission. The browser waits for the exact result in the last-eight completion ring before treating ordinary controls as executed, while Stop/Resume remains available through its priority path. Input and payload schemas prevent malformed rows from crashing the device, archive, trace or process views.

The communication view groups observed events with polling/network delay and replays them on a separate presentation timeline. It represents queued TX, completed UART transmission, received bytes and transaction outcome, not measured propagation or A/B voltage. Process percentages sample non-idle task state at tick boundaries over roughly one second. ISR work is attributed to the interrupted task and stack high-water values are historical minima. Neither animation nor a process table substitutes for on-target acceptance.

<a id="heap-admission"></a>

### Heap admission

The [memory map](MEMORY.md) shows every block of the internal RAM and what remains for these requests.

An HTTPS session, a dashboard request that builds JSON or parses a certificate, and a Wi-Fi scan are the large temporary users of internal RAM. Each asks `heap_gate.h` before it starts, and the limits are constants in `heap_admission.h`. A session with a private root CA may take 27,648 bytes, which is an RSA-4096 handshake plus the TLS context and HTTP client. A page may take 16,384 bytes, which is an estimate. It starts only with 24,576 bytes free, its own peak plus one parse block and 4 KB, because the Arduino web server allocates with `new` and stops the firmware when that fails. A reserve of 23,296 bytes stays free for 12 dynamic Wi-Fi receive buffers and one web server parse block, because those cannot ask first.

| Request | Free heap needed | Largest block needed |
| --- | --- | --- |
| HTTPS with a private root CA | 50,944 | 17,396 |
| HTTPS with the public bundle | 53,248 | 28,672 |
| Dashboard page while no upload runs | 24,576 | 12,276 |
| Private-CA upload and page together | 67,328 | both blocks above |
| Rescue attempt, private root CA only | 40,960 | 5,108 |

When the heap does not cover both, an upload and a page take turns, and the side that waited goes next. An upload does not start during a scan. A scan waits up to three seconds for an active upload and then starts, so a slow upload and a scan can still overlap briefly. An upload that is not admitted sends nothing, waits two seconds and leaves the network retry delays unchanged. After 10 minutes of refusals, a private-CA station makes one attempt a minute with the smaller rescue reserve. While stored records wait, heartbeats take at most every second of these attempts, so records continue to leave the station and the card stays **Connected**. The first attempt after a boot belongs to the heartbeat, and live samples pause until normal admission returns.

The free-heap limit protects the other tasks. The block limit only avoids attempts that would end with an allocation error. The allocator reports the largest block rounded down to its size class less 12 bytes, which is why the block limits end in unusual digits. A PEAP login that the access point starts during an upload cannot ask for admission and may use heap at the same time. A station that uses PEAP therefore serves no dashboard page during an upload, whatever the free heap, and the two take turns.

A request that is admitted and still runs out of memory is repeated after 30 seconds. It does not count as a network failure, because the server had no part in it.

Opening a LittleFS file with the Arduino or C library calls takes about 4.7 KB for its buffers, and Arduino's `LittleFS.exists()` opens the file as well. With little free heap, an intact file can therefore look absent. The archive code asks for the file status instead (`station_files.h`) and separates four results in `archive_file.h`: absent, valid, invalid and unreadable. Archive files and delivery cursors are read with the POSIX calls, which need no 4,096-byte buffer and keep the error code. Only an invalid file may lead to a skipped day, a refused hour or a renamed file. If the check of the content fails, the file is read a second time, because a single read can return wrong bytes without an error.

An unreadable file is tried again without a limit, because the cause can pass. The one exception is a flash fault, which LittleFS reports as `EIO` or `EBADMSG`, or by returning fewer bytes than the file holds. A file that fails this way in at least five attempts over at least one minute, without a good read in between, counts as invalid. Otherwise it would hold every later record of its stream. While the largest free block is below 4,096 bytes such a failure is not counted, because the flash driver may need a temporary buffer and LittleFS reports its absence as `EIO` too.

The HTTPS upload keeps its position in two 20-byte files that it writes in turn (`uplink_cursor.h`). Each holds the day, the slot, a sequence number, a hash of the website registration and a checksum. The file with the highest sequence wins, even if an earlier registration wrote it, because a record that HTTPS delivered under one card is not sent to another one. The position does not know the records that went over LoRa, so a new card can receive those as well. LoRa does use the HTTPS position: its scan skips every power checkpoint or hourly gas record that the website has already confirmed over HTTPS. The next save writes the current registration. Only if neither file holds a valid position does the upload start with the oldest retained record, and the website answers a record that it already has with 200. If the newer file alone is damaged, the position moves back by one record. After a new registration, that one record can then appear under both cards.

<a id="standalone-arduino-diagnostic"></a>

### Standalone Arduino diagnostic

The standalone INO includes FortDiagnostics from the same FortMeter library as production. There is no generated copy of the old parser. The preserved `diagnostic_engine.h` and `build-diagnostic.py` paths are compatibility/provenance entry points. Arduino IDE installation uses the supplied FortMeter library ZIP so its patched hooks and notices match the firmware source. Every test recipe can also be entered one command at a time in the web console, and test settings stay in RAM.

<a id="references"></a>

### References

The root scanned Fort manual supplies the register map, the user's reported working sketch supplies the confirmed manual-direction baseline, and [ModbusMaster v2.0.1](https://github.com/4-20ma/ModbusMaster/tree/v2.0.1) supplies the transaction implementation. Local software results and the remaining integrated hardware checks are recorded in [VALIDATION](VALIDATION.md), with field steps in [DIAGNOSTICS](MANUAL.md#diagnostic-console).

<a id="wi-fi-state-and-persistence"></a>

### Wi-Fi state and persistence

The Wi-Fi driver runs on core 0, while core 1 validates and stores the 779-byte v3/v4 credential payload in alternating 793-byte `wifi_a`/`wifi_b` Preferences envelopes. The record explicitly encodes mode, SSID, Personal/EAP credential fields, optional server constraint, CA hash, AP IPv4 preference and CRC16, avoiding structure-padding dependencies. Legacy 104/108-byte records remain readable. CRC detects a damaged record and does not encrypt credentials. WiFi.persistent(false) prevents the driver from maintaining a second persistent configuration outside the application's core 1 ownership.

An accepted network command must pass normal-mode/revision/age guards and save successfully before a one-entry queue hands it to core 0. The eight-second deferred application preserves time for its HTTP execution result. A failed save keeps the current driver configuration, and a corrupt boot record leaves the default AP available. Switching to AP retains client credentials without exposing the saved password through GET endpoints.

NetworkPolicy in network_settings.h makes rollover-safe decisions without driver calls. Core 0 samples the link on a 250 ms target, which bounded HTTP work can defer, and retains an AP during connection attempts and retry backoff, and allows a 15-second grace after client DHCP before disabling AP in client-only mode. Losing the client link restores AP, while explicit connection attempts use a 30-second base retry for Personal or a 60-second base retry for PEAP. AP + client keeps both interfaces on the shared radio, and overlapping LAN/AP subnets are checked with the less-specific prefix before choosing another AP address. WLAN transition timing, DHCP and router isolation still require on-device acceptance.

The diagnostic HTTP view now carries actual session settings and evidence counts, with production connection/status substituted when maintenance is inactive. Structured browser controls prepare the same commands used by the standalone console. Capture comparisons require matching direction, direction pin and settling/gap timing as well as their existing register/profile settings, preventing a changed transport setup from being interpreted as only an A/B change. The full route-to-owner map and operator steps are in [WEB](MANUAL.md#dashboard-pages).

<a id="network-ui-and-clock-changes-in-22"></a>

### Network UI and clock changes in 2.2

Both current versions retain the explicit preferred AP IPv4 field. Legacy 104-byte v1 and 108-byte v2 records are imported before any bank exists, with v1 supplying 192.168.4.1. Serialization never depends on struct padding. The AP keeps a /24 network, prefers the configured address and still avoids an overlapping client subnet.

SSID scan is asynchronous through the core 0 driver and shares a bounded 16-row cache between web and OLED. Saved credentials remain with core 1, and both input surfaces create the same SET_NETWORK command. The pure OledNetworkMenu state machine handles mode, network selection, masked ASCII entry and IP tools without touching GPIO or NVS, allowing host transition tests. Physical button repeat starts after 450 ms and steps at 80 ms, with a suppressed release event to avoid an extra character.

The status API publishes device UTC, its monotonic sample age and a clock revision. Browser presentation extrapolates seconds without RTC writes, retaining its anchor for five minutes unless the device/session/time validity changes. OLED presentation uses the same sampled-age concept, while the acquisition tracker continues to receive only validated reads from the active clock. UART event pages are capped at eight entries, with a more flag preserving catch-up and sequence-gap reporting.

<a id="idle-rendering-ownership"></a>

### Idle rendering ownership

Display preferences have an independent eight-byte CRC record and pass through core 1 like LED settings. Core 0 observes physical input and consumes the entire wake press through a release guard before the existing debouncer events can reach the monitoring/menu controls. A pure IdleScreen policy covers timeout, disable, wake and rollover without peripheral calls.

The artwork is stored as per-frame RLE packets with checked offsets. build-oled.py decodes all 772 frames and verifies their combined raw SHA256 before checking/generated C++ output, so the scattered reference headers are unnecessary at deployment. Playback decodes one 1 KiB working bitmap, uses the existing display rotation and bounded I2C mutex, and advances by elapsed time at a nominal 42 ms period. HTTP work and I2C transfer latency may drop frames, while acquisition remains independent and never receives animation-derived samples.

<a id="radio-discovery-and-http-scheduling"></a>

### Radio discovery and HTTP scheduling

Wi-Fi discovery and client association share the radio on core 0. The scanner therefore waits 300 ms after preparation, suspends an unfinished association, retries driver rejection/failure at 750 ms up to three attempts and bounds each accepted scan to 12 seconds within a 20-second operation. Its zero-initialized IDF configuration explicitly sets active dwell to 100 to 200 ms and home-channel dwell to 50 ms. It waits for the Arduino event task to finish collecting results, then receives completion status and timestamp through a one-element RTOS mailbox. Core 0 copies up to 16 strongest visible networks and releases Arduino's list. A deadline is judged against completion time rather than a later HTTP-loop observation, and the prior list survives a failed scan.

The managed adapter targets the pinned Arduino ESP32 3.3.11 scan internals. Its purpose is to avoid the wrapper's uninitialized configuration fields and dwell × 20 completion timeout while retaining a single owner of Arduino's result storage. It must be reviewed when upgrading that framework. Physical scan success, AP continuity and driver resource failures still require radio acceptance.

The browser scheduler serializes all API fetches through full response-body reception. Each active request has an eight-second deadline, with queue wait excluded. POSTs take precedence over queued telemetry, and explicit diagnostic Stop/Resume may abort an active GET while leaving an accepted POST intact. On the firmware side, an empty connection waiting longer than 250 ms yields when another socket is available. The upstream parser and five-second bounded writer retain their existing limits. This is request scheduling for the single-client WebServer, not a change to core 1 acquisition.

<a id="browser-animation-ownership"></a>

### Browser animation ownership

FrameAssembler consumes validated event metadata rather than parsing Modbus bytes. It rejects discontinuous sequences, mismatched link/pin context and outcomes without an observed TX-complete event. FlowPlayback owns a constant-size visual queue with one active transaction and the newest pending transaction. Its RAF accumulator caps a single browser frame step at 48 ms, preventing a delayed render from teleporting across the track. Rendering uses the supplied WakeSlider as an inert visual and keeps its smooth presentation timing separate from the device microsecond timestamps. No animation state is sent to acquisition or persistence.

DeviceClock uses the device UTC and sample-age reference. It memoizes each Counter unit and exposes the complete time to assistive technology. Navigation uses native buttons with the active page marked by `aria-current`. Opening **RS485 activity** starts event polling. Closing it discards browser playback state. Hidden, failed or restarted event streams also clear playback, and reduced motion disables the animation.

<a id="primary-checkpoint-pipeline"></a>

### Primary checkpoint pipeline

The ten-point raw recorder is separate from the retained legacy Tracker. Its pure admission, continuity and explicit serialization live in [checkpoint_log.h](../firmware/include/checkpoint_log.h), while main.cpp owns the active-clock bracket, urgent UART scheduling, NVS/LittleFS commits and queue projections. The web never creates a capture. [CHECKPOINTS](#record-formats) documents the 446-byte schema 3 and 426-byte historical formats, first-success window, rollover protection and derived differences.

GPIO35 indicates an active AP or station link. The passive buzzer uses LEDC PWM at 2.4 kHz. Core 0 switches the tone without delay loops during normal operation.

<a id="meter-profiles"></a>

## Meter profiles


<p align="center"><img src="assets/meter-profile-matrix.svg" alt="IDs 0 through 7 with PDU start, encoding, scale, ratio basis and selectability." width="920"></p>
<p align="center"><sub><b>Figure 2.1</b> Eight immutable profile IDs distinguish current recording maps from decode-only history.</sub></p>


The station uses FC03 Read Holding Registers for every meter request. It does not write registers, reset the meter or reconfigure it automatically. Addresses are zero-based PDU offsets unless the table explicitly gives a one-based workbook number. A register is 16 bits with its high byte first. ABCD places the high word first and CDAB swaps the two words. Diagnostics preserve raw words for explicit `order normal` and `order swap` comparisons. Confirm the installed revision, unit, order and scaling against the matching LCD page. A plausible number or valid CRC alone cannot establish any of them.

Use `double` for cumulative kWh arithmetic. For a secondary active-energy counter, compute `raw × scale × PT numerator / PT denominator × CT` once, with ratios 1 to 9999. For example, Acrel raw 123456, PT 2 and CT 40 produces `123456 × 0.01 × 2 × 40 = 98764.8 kWh`. Direct meter totals do not use an additional transformer multiplier. Missing or rejected measurements remain unavailable. Comparison voltage, current and power use their listed register conversions without additional CT/PT.

| ID | Key | Recording source | Production eligibility |
| ---: | --- | --- | --- |
| 0 | `fort` | Fort secondary import | Selectable |
| 1 | `adl400-legacy` | ADL400 forward | Archived only |
| 2 | `habuer` | Habuer direct total | Selectable |
| 3 | `acrel-acr` | ACR candidate primary import | Verified saved-device binding required |
| 4 | `acrel-apm` | APM primary import | Verified saved-device binding required |
| 5 | `acrel-adl400` | ADL400 total | Only selectable ADL400 |
| 6 | `schneider-pm5100` | Schneider Delivered-only | Archived only |
| 7 | `schneider-pm5100-dr` | Schneider active D+R | Only selectable Schneider |

[MeterProfiles.h](../firmware/lib/FortMeter/src/MeterProfiles.h) is the allocation-free source of register descriptors, encoding, scale, ratio layout, scan baud limit and terminal labels. Acquisition and diagnostics consume these descriptors through the shared FortTransport. The status API publishes the same catalog to the browser, which uses it for selection and register labels. No second brand-specific CRC or frame parser is introduced.

The in-memory Settings layout remains 12 bytes, while the explicit 16-byte persisted configuration adds the selected saved-meter ID and CRC. CRC-valid v1/v2 configurations migrate to Fort, and v2.5 configurations retain their Fort/Acrel profile. Captures use schema 3 at 446 bytes with a saved-meter ID in every recorded row. The decoder still reads the old 426-byte schema 1/2 records, preserving their profile and assigning inventory ID zero. Model or saved-device changes interrupt continuity and clear live readings. Optional differences compare saved ID, profile, serial settings, ratios and generation. [Meter discovery](MANUAL.md#meter-discovery) explains named records and the separate raw-evidence workflow.

Add another meter by defining a new immutable profile ID with reviewed sources, descriptors and tests. Never repurpose an existing profile ID for a different scale or map because archived rows rely on its meaning. A new encoding, ratio layout or byte-order variant requires an explicit typed decoder and fixtures before it is enabled. Future revisions with different meanings need their own profile rather than a silent fallback after a failed probe.

Core ownership, bounded retries, active-maintenance arbitration, Wi-Fi modes, RTC handling and checkpoint admission windows remain shared across profiles. Native tests exercise both widths, signed power, CT/PT conversion, scan bounds, legacy settings and record migration through the real ModbusMaster library. Browser verification uses simulated APIs and the actual shipped gzip assets. Neither those checks nor PDF review substitutes for acceptance on the installed Acrel hardware.

Unsupported descriptors appear as null in the catalog. Diagnostic and discovery plans use the same descriptors. The legacy FortMeter names and NVS keys remain compatible across manufacturers.

<a id="field-acceptance"></a>

### Field acceptance

1. Connect the actual meter and select its model in **Meter setup**. Match its installed ID, baud, parity and direction, then save. The model becomes the scanner default only after the save completes. Fort defaults remain available for installations upgraded from earlier releases.
2. Observe the register panel. A valid reply confirms a matching FC03 transaction, including CRC, ID, function, byte count and length. A valid exception confirms communication but does not accept that register map. RX noise, an echo or CRC errors do not confirm a meter connection.
3. If settings are unknown, start with a small ID range using **Saved format**. The full matrix covers six rates for Fort and five for the supplied ADL400 revision, each with N/E/O parity. ADL400 V1.3 lists 1200, 2400, 4800, 9600 and 19200 baud on PDF page 15. Its prose says None while its menu lists None/Odd/Even, so the selected menu setting determines the test. Use normal Modbus slave IDs 1 to 247 despite the menu table's inconsistent upper bound.
4. In the web **Command input**, enter `status` and choose **Run command**, then enter `intermediate` and choose **Run command**. Enter `deeper` separately for the profile's complete read-only plan. Inspect raw words, ratio values, decoded import kWh and any exceptions. Copy resulting **OUTPUT** to the support chat if analysis is needed. Log labels are not commands.
5. Compare the decoded import kWh with the meter's LCD page matching the selected counter basis at the same time. Confirm CT/PT against its menu and check representative current, voltage and frequency. The ESP32 cannot infer the meter revision from a successful CRC response. Keep the raw output when there is a factor-of-ten discrepancy or the counter does not track the LCD.
6. Choose **Resume measurement**. Check that production resumes with the saved model and wait for a scheduled checkpoint to become Recorded. The checkpoint table and CSV identify the model that produced each row.

<a id="standalone-arduino-diagnostics"></a>

### Standalone Arduino diagnostics

The existing [FortSerialDebug sketch](../examples/FortSerialDebug/README.md) retains its path for compatibility and supports the selectable profiles through the same library. After uploading, open **Arduino IDE Serial Monitor**, choose **115200 baud** and **Newline**. Type each following line into Serial Monitor **INPUT**, then press **Enter/Send** after that line:

```text
profile acrel-adl400
id 1
baud 9600
parity N
status
intermediate
deeper
report
```

The ID and serial settings are examples and must match the installed meter. For Fort, use `profile fort`. The profile command resets its probe, energy address/scale, ratio layout, raw plan and matrix rates while retaining UART pins and link settings. It does not change saved production settings. `primary` reports unsupported for ADL400 because this revision has no documented primary float energy register. Existing custom raw commands remain available for controlled comparisons, and all eight case recipes are Fort examples unless a recipe explicitly selects another profile.

<a id="fort"></a>

### Fort

The supplied scanned [Fort manual](../Fort%20Power%20Meter_User%20Manual_compressed.pdf) is the register reference. PDF page 26, printed page 24, contains the request `01 03 00 58 00 02 45 D8` for phase-A current. Its example data `0000 C317` means 4.9943 A. The response CRC printed in that table does not match a recomputation, so the implementation calculates CRC and does not copy the printed CRC into acceptance logic.

| PDU address | Words | Interpretation | Manual PDF page |
| --- | ---: | --- | ---: |
| 0x002C to 0x002E | 3 | PT numerator, PT denominator, CT, uint16, range 1 to 9999 | 27 |
| 0x0042 to 0x0043 | 2 | Phase-A voltage, uint32 / 10000 V | 28 |
| 0x0058 to 0x0059 | 2 | Phase-A current, uint32 / 10000 A | 26, 29 |
| 0x006A to 0x006B | 2 | Total active power, int32 / 10000 kW | 29 |
| 0x0080 | 1 | Frequency, uint16 / 100 Hz | 30 |
| 0x0082 to 0x0083 | 2 | Secondary import energy, uint32 / 1000 kWh | 30 |
| 0x008A to 0x008B | 2 | Primary import energy, float32 word-order candidates | 30 |

The energy table visibly prints length 3 beside an unsigned-long value occupying two addresses. V2 reads two 16-bit registers, consistent with those addresses and the user's successful reference, while the raw diagnostic plan can explicitly compare one/two/three-word reads. It never treats an extra word as energy by default. UINT32 words are combined high first. Float candidates are shown in ABCD and CDAB order because a finite-looking number does not verify the meter's float order.

Direct current, voltage, frequency and power values follow the conversions in the reference sketch. Only the production energy calculation multiplies the secondary counter by the validated PT/CT ratio. The primary float is not used as a silent fallback when that ratio fails.

ID 0 (`fort`) is the default interpretation for old settings and schema-1 captures. The contact probe is `0x0058/2`. The only RS485 master on the installed Fort link is the ESP32. The root manual shows terminal **58/A** and **59/B** in table 3 (PDF page 7) and figure 5 (PDF page 9). Terminal **70/COM** is switch-input common. [Fort manual](../Fort%20Power%20Meter_User%20Manual_compressed.pdf)

<a id="acrel-adl400"></a>

### Acrel ADL400

The Heltec reading path follows the supplied independent diagnostic requests: contact and energy use FC03 `0x0000/2`, PT uses `0x008D/1`, and CT uses `0x008E/1`. Optional current at `0x0064` is no longer a prerequisite for energy. UInt32 ABCD /100 and PT × CT once are unchanged. The field installation still requires slave 220, 9600 and 8N1 to be saved in Meter setup.

Choose **Acrel ADL400** to record total active energy. The source is `0x0000`, read as a high-word-first UInt32 from two holding registers. This is the field-tested source introduced in 3.3.0. Forward `0x000A` and reverse `0x0014` are diagnostic comparisons. The dashboard offers one ADL400 profile. [Owner’s energy sketch](references/adl400-energy-field-reference.ino.txt)

The V1.3 manual has 27 PDF pages, with page numbers four higher than the printed numbers. On PDF page 16 the reactive-energy block carries a kVarh note and the active-energy block omits its unit. A later [manufacturer ADL400 T1.4 manual](https://www.acrel.ng/uploads/file/20240819/adl400-installation-and-operation-instruction.pdf), table 8, explicitly identifies the low-address active-energy block as UINT32, 0.01 kWh, with PT×CT applied once. That later document corroborates the conversion but does not replace the supplied revision. In particular, later ADL400/MID documents give different power resolutions and floating-point maps. The historical implementation used the supplied V1.3 extended power scale and does not claim compatibility with every ADL400 revision, MID variant, ADL400-D or ADL400W.

<a id="findings-and-cause"></a>

#### Findings and cause

The earlier reader used forward energy `0x000A`, while the independently confirmed raw value 9798 came from total energy `0x0000`. The prior configuration could therefore query a different quantity from the owner's successful scan. Its secondary energy scale and PT/CT formula were already correct. There is no evidence of a CRC bug or a reason to add a fitted correction factor. The old power descriptor at `0x016A` is documented in the supplied V1.3 manual, but the field scan exercised the lower integer power register `0x006A` and the separate `0x53xx` float block. The corrected reader follows those observed addresses.

On the previous DevKit, the field configuration was slave **220**, **9600**, **8N1**, with TX17, RX18 and tied DE-/RE on GPIO16. ID 220 is an installation setting, not an ADL400 default. Save the actual address in Meter setup. A scan restricted to IDs 1 to 16 cannot find 220, and there is no need to run that scan when the address is already known.

<a id="final-production-descriptors"></a>

#### Final production descriptors


<p align="center"><img src="assets/wiring-acrel-adl400.svg" alt="Rev.5 station wiring with DS3231, buzzer, manual RS485 and ADL400 A1 and B1." width="920"></p>
<p align="center"><sub><b>Figure 2.2</b> The Rev.5 station cable connects the RS485 A and B lines to ADL400 terminals 21/A1 and 22/B1.</sub></p>


All requests use FC03, with hexadecimal PDU addresses and no 40001 offset. Each Float32 uses two registers in **ABCD** order, based on the owner's verified voltage/frequency readings and the supplied manual's float block. No CT/PT multiplier is applied to electrical measurements.

| Quantity | Address | Registers | Decode and output | PDF page |
| --- | --- | --- | --- | ---: |
| Contact probe | `0x0000` | 2 | UInt32 ABCD × 0.01 kWh | 16 |
| Total active energy | `0x0000` | 2 | UInt32 ABCD × 0.01 kWh, then PT × CT once | 16 |
| PT / CT | `0x008D` / `0x008E` | 1 per independent request | UInt16 PT and UInt16 CT, each 1 to 9999 | 18 |
| Phase-A voltage | `0x5300` | 2 | Float32 ABCD, V | 22 |
| Phase-A current | `0x530C` | 2 | Float32 ABCD, A | 22 |
| Total active power | `0x006A` | 1 | Signed Int16 × 0.001 kW | 17 |
| Total PF | `0x5330` | 2 | Float32 ABCD, dimensionless | 23 |
| Frequency | `0x5332` | 2 | Float32 ABCD, Hz | 23 |

The [supplied manual](../Acrel%20ADL400%20Manual.pdf) was visually checked at PDF pages 16 to 19 and 22 to 23. Its length column is bytes: length 4 means two 16-bit registers. Page 17 prints kWh beside active *power*, which is dimensionally inconsistent. The low power descriptor uses 0.001 kW, consistent with the quantity and the separately documented kW power block. The field report does not include a calibrated power value, so exact power agreement still needs a matching LCD reading. Float power at `0x5318`, reactive power at `0x5320` and apparent power at `0x5328` remain raw diagnostic comparisons because their engineering units were not established by the supplied scan values. Their mere availability does not justify inventing a scale.

Optional electrical samples retain the existing comparison cadence. They do not become prerequisites for accepting a valid energy sample. Missing or rejected values remain missing rather than zero. PF age is not presented as if it were sampled with every energy request.

The ADL400 comparison prints two-word Float32 candidates in ABCD and CDAB at `0x5300`, `0x530C`, `0x5318`, `0x5320`, `0x5328`, `0x5330` and `0x5332`. The three total power measurements in the float map (active, reactive and apparent) remain raw diagnostics because the scan did not establish their engineering scales.

<a id="energy-calculation-and-the-lcd-difference"></a>

#### Energy calculation and the LCD difference

```text
raw = (uint32_t(highWord) << 16) | lowWord
secondary_kWh = double(raw) / 100.0
energy_kWh = secondary_kWh × PT × CT
9798 / 100 × 1 × 80 = 7838.40 kWh
```

The reference LCD value is 7838.9 kWh. At PT 1 and CT 80, one raw count represents **0.8 kWh**, so the 0.5 kWh difference is smaller than one counter increment. Quantization, sequential sample timing or comparing different counter pages can account for a difference of this size, but the evidence does not isolate one cause. No offset, gain adjustment or forced 7838.9 result is implemented. Forward/reverse readings are logged rather than presumed equal to the total, and reverse energy is never assumed to be zero.

The main path combines the words before scaling. `state.meterEnergy` contains the decoded secondary value, while `profiles::primaryEnergy` computes the final double kWh once. Checkpoints receive raw UInt32 plus PT/CT metadata and independently serialize the same final result, rather than multiplying an already scaled API value. The API and UI receive engineering values. CT/PT is not applied again by the browser.

<a id="use-the-existing-firmware-website"></a>

#### Use the existing firmware website

1. Choose **Acrel ADL400** in **Meter setup**, set the installed slave address and serial settings, then save. For the reported installation use 220, 9600 and N parity. The firmware does not change the meter settings.
2. Overview shows **Total active energy**. The register panel identifies `0x0000` and the secondary value, while the main counter includes PT/CT. Voltage/frequency use the verified Float32 map.
3. If you want the full field comparison, open **Diagnostic console**, choose the **ADL400 energy comparison** preset, then choose **Run command**. This is an active read-only investigation, so scheduled recording pauses until **Resume measurement**. It is not required to select the energy source.

Alternatively, enter these lines into **web Command input + Run command**, one line per click after entering diagnostics. On the standalone INO, type each into **Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, then Enter/Send**. They are device-console commands, not computer-terminal commands.

```text
profile acrel-adl400
id 220
baud 9600
parity N
read
adl400
resume
```

`read` follows the actual production energy path. `adl400` performs a single bounded report: PT/CT before and after the reads, total/forward/reverse/reactive raw UInt32 values, secondary and scaled energy, resolution, observed read times, reverse-zero/nonzero status and seven ABCD/CDAB float comparisons. If ratios fail or change, the report withholds scaled comparisons. Missing registers print unavailable, not zero. The measurements are sequential and the report says so. Stop interrupts through the existing transport service hooks. Normal polling does not repeatedly print this report, which keeps the serial/web log bounded.

The reactive counter at `0x001E` is reported in kvarh using the same ratio interpretation. It remains diagnostic telemetry rather than a new persisted checkpoint series. For isolated comparisons, `reg 0000 2`, `reg 000A 2`, `reg 0014 2`, `reg 001E 2`, `reg 008D 2` or `reg 5300 2` go into the same device command input. Copy resulting **OUTPUT** to support only when sharing logs.

<a id="compatibility-and-evidence"></a>

#### Compatibility and evidence

Historical profile ID 1 retains the earlier forward-energy meaning and conversion. It is decoded for archived records but hidden from selectors and cannot be activated as a saved production binding. Current ADL400 uses immutable internal ID 5 with the same public `acrel-adl400` key. Old active configurations upgrade automatically while retaining slave ID, baud, parity and direction. The old named binding is detached rather than falsely claiming it verified the new counter. Its registry record and captured data are preserved. Source changes break continuity, and completed records are not rewritten. No extra ADL400 source option is exposed.

Fort and Habuer descriptors and their transaction behavior remain unchanged. No packet parser, Wi-Fi settings, checkpoint schedule or flash-record schema was replaced. Host tests replay valid frames addressed to 220 through the real ModbusMaster source and verify 7838.40 kWh, float decoding, PT/CT stability, reverse-zero/nonzero cases, unavailable energy without fallback, config migration and checkpoint round trips. Browser tests exercise the actual generated gzip assets and verify that only one ADL400 option is offered.

The owner's successful physical scan is accepted as the reference evidence. The integrated release has not been connected to that physical meter here. Remaining acceptance is a new firmware run compared with the same LCD page at matching times, including observing total, forward and reverse together. It is not a request to repeat the wiring investigation or to change the verified scan findings.

<a id="additional-diagnostic-and-uart-parser-hardening-post-merge-audit"></a>

#### Additional diagnostic and UART parser hardening (post-merge audit)

- The ADL400 `deeper` audit now issues two independent FC03 requests for PT `0x008D/1` and CT `0x008E/1`, just like the verified standalone energy sketch and production ratio path. It no longer requests `0x008D/2` in this profile.
- A captured eight-byte request echo remains **invalid as meter data**. The ADL400 raw-FC03 receiver now continues waiting for a *separate* matching ID/function/length/CRC response **after** that echo. Echo only, bad CRC only and wrong-slave-only cases are still rejected. Valid replies following noise, echo or a bad candidate are tested in the host UART simulator.
- This is a parser/diagnostic correction, not evidence of a new physical-meter test. The installed meter's address remains configurable (the field installation used 220). Fort/Habuer still use their existing ModbusMaster transport path.
- Discovery persists the matching CRC-validated frame rather than a noise/echo-prefixed burst when accepting ADL400 replies. Raw UART evidence remains in trace diagnostics. Synthetic ID-220 discovery verifies saved-meter evidence remains valid when every reply follows an eight-byte local echo.

ID 1 retained these additional historical V1.3 descriptors. The meter’s optional frozen history is independent of station checkpoints and is never imported or configured. The supplied map has no documented primary float energy register, so `primary` reports unsupported on this profile.

| Historical or diagnostic reading | PDU | Words | Decoder and scale | PDF page |
| --- | --- | ---: | --- | ---: |
| Forward active energy (ID 1) | `0x000A` | 2 | UInt32 ABCD × 0.01 kWh | 16 |
| Reverse active energy | `0x0014` | 2 | UInt32 ABCD × 0.01 kWh | 16 |
| Reactive energy | `0x001E` | 2 | UInt32 ABCD × 0.01 kvarh | 16 |
| Old contact/current | `0x0064` | 1 | UInt16 × 0.01 A | 17 |
| Old phase-A voltage | `0x0061` | 1 | UInt16 × 0.1 V | 17 |
| Old total active power | `0x016A` | 2 | Int32 ABCD × 0.0001 kW | 19 |
| Old frequency | `0x0077` | 1 | UInt16 × 0.01 Hz | 17 |

For Rev.5, ESP32 GPIO42 goes to DI, GPIO40 receives RO and GPIO41 connects to tied DE and /RE. The direction callbacks allow 100 µs to settle before transmission and after switching to receive. The purchased transceiver is confirmed compatible with the ESP32's 3.3 V TTL signals.

For **Acrel ADL400 V1.3**, connect transceiver A to meter **21/A1** and B to **22/B1**, as drawn on PDF page 9, figure 7. Meter terminals 17/Ep+ and 18/Ep− are pulse outputs. The communication drawing does not provide an RS485 ground terminal. For **Fort**, use **58/A and 59/B**. Fort 70/COM belongs to the switch inputs. These are signal-terminal assignments, not instructions for the meter's mains or CT circuits. Refer to the [Acrel signal netlist](wiring-acrel-adl400.csv) or the [Fort wiring guide](MANUAL.md#rev-5-wiring) for the other ESP32 peripherals.

<a id="acrel-acr-and-apm"></a>

### Acrel ACR and APM

Select the ACR10R-DxxTE or APM800/801/810 profile, then verify and bind the actual device before recording. Compare the proposed kWh source with the meter display during commissioning. Profile IDs 3 (`acrel-acr`) and 4 (`acrel-apm`) were introduced in 3.2.0 alongside the original IDs 0 to 2. Both profiles use the shared read-only FC03 transport.

<a id="what-the-supplied-manuals-establish"></a>

#### What the supplied manuals establish

The [ACR manual](../Acrel%20ACR%20Modbus.pdf) concerns ACR10R-DxxTE, not every ACR model. PDF pages 14 to 15 (printed 11 to 12) specify the hexadecimal map below. The energy table calls its floats primary energy but omits the energy unit and Float32 word order. This profile therefore proposes ABCD Float32 in kWh/kvarh as a **commissioning candidate**, not a verified statement from that table. Production requires an explicit saved binding after comparison with the installed LCD. If units or order differ, retain it as an observation and do not activate this profile.

The [APM manual](../Acrel%20APM%20Modbus.pdf) uses **decimal PDU addresses**, with no subtraction of one. PDF pages 55 to 57 establish the primary electrical map, page 63 (printed 60) gives primary Float32 import energy at **3000 to 3001 in Wh**, and page 74 (printed 71) describes high-word-first IEEE754 values. That example instead mentions **3050 to 3051**, contradicting the table. This release follows the table at decimal 3000 (`0x0BB8`). It never silently switches addresses or selects whichever value looks plausible. Compare the installed model/revision with the LCD before activating the binding. The illustrated 52140-to-kWh arithmetic on page 74 is also inconsistent with Wh. Conversion follows the explicit 1Wh table unit and the same page's 589000Wh = 589kWh example. The initial scope is APM800, APM801 and APM810.

<a id="production-read-descriptors"></a>

#### Production read descriptors

Every listed request is read-only FC03. A 32-bit value uses two words with the high word first (ABCD), while 16-bit values use one word. Scale converts the decoded value to the output unit shown. Both energy profiles are primary totals, so the firmware applies no additional CT/PT multiplier. Physical transformers need not be 1:1.

| Profile | Value | PDU address | Words | Decoder | Scale | Output / basis | PDF page |
| --- | --- | --- | --- | --- | --- | --- | ---: |
| ACR | Current / contact probe | `0x0064` | 1 | UInt16 | 0.01 | A, manual measurement | 14 |
| ACR | Voltage | `0x0061` | 1 | UInt16 | 0.1 | V, manual measurement | 14 |
| ACR | Active power | `0x0067` | 1 | Int16 | 0.001 | kW, signed | 14 |
| ACR | PF | `0x0073` | 1 | UInt16 | 0.01 | dimensionless | 15 |
| ACR | Frequency | `0x0077` | 1 | UInt16 | 0.01 | Hz | 15 |
| ACR | Import energy | `0x0047` | 2 | Float32 | 1 | candidate primary kWh | 15 |
| ACR | Reactive energy | `0x004B` | 2 | Float32 | 1 | candidate primary kvarh | 15 |
| APM | Current | 1100 (`0x044C`) | 2 | Int32 | 0.001 | A, primary | 55 |
| APM | Voltage | 1120 (`0x0460`) | 2 | Int32 | 0.1 | V, primary | 56 |
| APM | Active power | 1156 (`0x0484`) | 2 | Float32 | 0.00001 | kW, primary (raw × 0.01 W / 1000) | 56 |
| APM | PF | 1183 (`0x049F`) | 1 | Int16 | 0.001 | dimensionless, primary map | 57 |
| APM | Frequency / contact probe | 252 (`0x00FC`) | 1 | Int16 | 0.01 | Hz, manual labels nominal frequency | 55 |
| APM | Import energy | 3000 (`0x0BB8`) | 2 | Float32 | 0.001 | kWh, primary Wh / 1000 | 63 |
| APM | Inductive reactive energy | 3004 (`0x0BBC`) | 2 | Float32 | 0.001 | kvarh, primary varh / 1000 | 63 |

For each new profile PF, frequency, import energy and reactive energy must pass as one accepted snapshot. Transport checks remain ID, function, exact length and CRC. Values must be finite, PF within −1.05…1.05, frequency within the shared 40…70 Hz runtime guard, and energy nonnegative with no Float32 sign bit set. The runtime guard is not a claimed vendor operating range. Optional electrical comparisons retain their existing polling cadence. The main counter and checkpoint remain unavailable before commissioning. A failed group preserves the last accepted readings and cannot create a checkpoint.

The live catalog exposes function, address, words, encoding, ABCD order, scale, output unit, basis and validation status for its descriptors. `commissioningRequired` records the profile policy, while `profileReady` reports whether the active saved binding satisfies it. A static manual-derived descriptor remains labeled for LCD verification even after an individual installation is confirmed.

<a id="commission-from-the-local-website"></a>

#### Commission from the local website

1. In **Meter setup → Meter model**, choose the exact ACR or APM profile, match the installed ID/baud/parity and save. Rev.5 manual direction uses GPIO42→DI, GPIO40←RO and GPIO41→tied DE and /RE. Both supplied manuals list up to 38400 baud. No meter settings are written.
2. Open **Meter discovery and saved devices**. For these profiles its initial plan selects the profile probe and import energy. ACR uses `0064:1,0047:2`, while APM uses `00FC:1,0BB8:2`. Addresses in this plan editor are **hexadecimal**, including those converted from the APM decimal manual. Start a bounded scan matching known serial settings.
3. Inspect both confirmed responses and the raw UInt32/Float32 ABCD/CDAB candidates. Use diagnostics below to compare active and reactive energy against the corresponding LCD pages. A valid CRC alone does not establish units, manufacturer identity or word order. If the ACR values are Wh or CDAB rather than this candidate's kWh/ABCD, or APM energy is only at 3050, do not verify this binding.
4. Name the installation, enter its actual model/revision, select the production profile and record the compared LCD/raw values in Development notes or a downloaded report. Check the existing verification box **only after** address, word order, units and conversion agree, then save. Choose **Use for measurement** on that saved record. This is an on-device operator action, not a request for a software administrator or another firmware upload.
5. Overview now reports the saved binding as verified and accepts production energy. Selection survives restart through the existing CRC records. Editing connection settings directly clears that binding, so these profiles require selecting the verified saved record again. Unknown or incompatible units remain observations.

The existing universal default plan remains bounded to eight probes and preserves its prior Fort/ADL400/Habuer signatures. It cannot hold every signature from all profiles simultaneously. The new profile-specific plan includes the relevant new addresses without expanding the persisted evidence record. Custom FC03 plans remain editable.

<a id="read-only-diagnostic-comparisons"></a>

#### Read-only diagnostic comparisons

Enter each command into **web Command input + Run command** after entering diagnostics. For the standalone INO use **Arduino IDE Serial Monitor INPUT, 115200 baud, Newline, then Enter/Send** for each line. These are device-console commands, not computer-terminal commands. Trial values are RAM-only and cannot authorize production.

```text
profile acrel-acr
id 1
baud 9600
parity N
read
reg 0047 2
reg 004B 2
report
resume
```

For APM, enter `profile acrel-apm` in the same input, set the actual link, then `read`. Compare `reg 0BB8 2` (decimal 3000) with `reg 0BEA 2` (decimal 3050, PDU `0x0BEA`) explicitly if investigating the manual conflict. The `order normal` / `order swap` and `scale` commands are diagnostic trials, not saved production changes. Copy resulting **OUTPUT** to support only when sharing observations.

Additional manual entries remain available through explicit raw FC03 diagnostics rather than new dashboard cards:

| Profile | Parameter | Starting address | Words / type | Unit or status | PDF page |
| --- | --- | --- | --- | --- | ---: |
| ACR | Export energy | `0x0049` | 2 / Float32 | primary, unit/order require verification | 15 |
| ACR | Capacitive energy | `0x004D` | 2 / Float32 | primary, unit/order require verification | 15 |
| ACR | Reactive power | `0x006B` | 1 / Int16 | × 0.001 kvar | 15 |
| ACR | Apparent power | `0x006F` | 1 / UInt16 | × 0.001 kVA | 15 |
| APM | Export primary energy | 3002 (`0x0BBA`) | 2 / Float32 | Wh × 0.001 to kWh | 63 |
| APM | Capacitive primary energy | 3006 (`0x0BBE`) | 2 / Float32 | varh × 0.001 to kvarh | 63 |
| APM | Primary reactive power | 1164 (`0x048C`) | 2 / Float32 | × 0.01 var / 1000 to kvar | 56 |
| APM | Secondary voltage/current | 243 / 249 (`0x00F3` / `0x00F9`) | 1 / Int16 | × 0.1 V / × 0.001 A | 54 to 55 |
| APM | Secondary PF | 280 (`0x0118`) | 1 / Int16 | × 0.001 | 55 |
| APM | Secondary active power | 259 (`0x0103`) | 2 / Int32 | × 0.01 W | 55 |
| APM | Secondary reactive power | 267 (`0x010B`) | 2 / Int32 | × 0.01 var | 55 |
| APM | Secondary import/export energy | 300 / 302 (`0x012C` / `0x012E`) | 2 / Int32 | Wh, not used for final energy | 55 |
| APM | Secondary reactive in/out | 304 / 306 (`0x0130` / `0x0132`) | 2 / Int32 | table prints 1WH, reactive unit must be verified | 55 |

The ACR manual prints “1 Word = 8 Byte” beside its two-word Float32 description. FC03 uses 16-bit words, and the register widths above follow the Modbus wire layout.

<a id="storage-and-acceptance-limits"></a>

#### Storage and acceptance limits

The existing schema-3 checkpoint remains 446 bytes, with the 32-bit raw slot holding the exact IEEE754 payload for Float32 profiles. The immutable profile ID determines how it decodes to the separately retained double kWh value. Integer profiles preserve their original arithmetic. CRC-valid but non-finite, negative or inconsistent reconstructed Float32 records are rejected. Historical schema-1/2 readers and the registry bank format remain unchanged. Counter reset checks compare nonnegative Float32 payload order, while jump checks use decoded energy and Float32 resolution rather than treating bit differences as energy increments.

Only active kWh is persisted in the ten scheduled checkpoints. Reactive energy remains live telemetry. These software checks do not establish hardware commissioning or prove that a different ACR/APM revision uses the same map. No Wi-Fi, LoRa, RTC scheduling, partition or Modbus library changes are part of this integration.

The `primary` command also reads the selected primary energy pair and prints both Float32 word-order candidates. Its raw APM Float32 value is Wh, while `read` applies the profile conversion to kWh.

Use at least two nonzero readings that change with consumption. A zero counter or unchanged/palindromic word pair cannot establish word order or unit conversion.

<a id="habuer"></a>

### Habuer

Use **Habuer** when the installed meter matches the field-tested read plan below. Confirm the readings against its display before recording. This profile sends four separate FC03 requests through the shared ModbusMaster transport. The field evidence is the project owner's working ESP32-S3 sketch, with no exact model designation or vendor manual. The retained sketch has SHA-256 `6ad372465827f8636a0dd2644bd205f86be4e954c68fb18da6454d642ee1447b`. [Original reference sketch](references/habuer-field-reference.ino.txt)

<a id="read-plan-and-conversion"></a>

#### Read plan and conversion

| Order | Parameter | FC03 starting address | Words | Decoder | Unit |
| --- | --- | --- | --- | --- | --- |
| 1 | Power factor | `0x0030` | 2 | IEEE754 Float32, ABCD | cos φ |
| 2 | Frequency | `0x0032` | 2 | IEEE754 Float32, ABCD | Hz |
| 3 | Total active energy | `0x0034` | 2 | UInt32 ABCD × 0.1 | kWh |
| 4 | Total reactive energy | `0x0035` | 2 | UInt32 ABCD × 0.1 | kvarh |

The first returned word contains the high 16 bits. For example, active-energy words `0001 E240` represent raw 123456 and produce 12345.6 kWh. These are meter-reported cumulative totals. No additional CT/PT multiplier is applied. The identity ratio stored with a checkpoint describes the firmware conversion and does not claim that the physical transformers have a 1:1 ratio.

The overlapping starting addresses `0x0034` and `0x0035` are intentional references to the supplied working transactions. The reader does not merge them into a contiguous register request or infer a new address from the width of the previous parameter. This distinction also applies to diagnostic audit plans. Neither current, voltage nor instantaneous active power has a verified address in the supplied code, so those registers are not queried and their cards are not presented as measured values.

A new snapshot requires all four responses to pass ID, function, count, length and CRC validation. Power factor must be finite and within −1.05 to 1.05, and frequency must be finite and within 40 to 70 Hz, following the reference sketch. A failed or invalid parameter rejects the whole candidate. It does not replace a missing measurement with zero or combine a new counter with an older PF/frequency reading. The last accepted snapshot remains identifiable by its age, while UART frames and the rejection quality show what failed.

The profile descriptor declares required fields using a bit mask rather than a manufacturer branch. `readingQuality` exposes `required`, `transportFailed`, `invalid` and `complete`. Its bits are PF=1, frequency=2, active energy=4 and reactive energy=8. A successful last UART transaction can coexist with an incomplete snapshot if an earlier parameter failed, so inspect this group result as well as the individual Modbus status.

<a id="select-habuer-from-the-website"></a>

#### Select Habuer from the website

1. Connect to the station and open **Meter setup → Meter model**. Choose **Habuer**, set the installed serial settings, select **Manual direction** and choose **Save settings**. The supplied reference uses slave ID 1, 9600 baud and 8N1. Changing the model preserves the operator's serial choices instead of silently reprogramming the meter.
2. Open **Overview**. The main counter shows accepted active kWh. The additional measurements show PF, frequency and reactive energy, while the conversion status says **Meter total**. The live acquisition uses the existing approximately two-second schedule, rather than copying the reference sketch's 15-second print loop.
3. If contact is missing, the production scanner starts with `0x0030`, two words. A confirmed response establishes transport evidence. Normal acquisition must still pass the complete required snapshot. The bounded production baud matrix extends through 38400 as a search policy, while only 9600/8N1 is established by the supplied reference. Other candidates are not claimed as manufacturer specifications.
4. **Meter discovery and saved devices** also includes the Habuer probe and energy signature in its generated default plan. A named finding can be bound to Habuer after checking the installed unit. The saved evidence is not automatic manufacturer identification, and production still performs the four-read validation after activation.

<a id="diagnose-without-changing-production-settings"></a>

#### Diagnose without changing production settings

In **Meter setup → UART diagnostics**, enter diagnostics, type each line below into the **web Command input and choose Run command**. In the standalone sketch, type the same lines into **Arduino IDE Serial Monitor INPUT at 115200 baud with Newline**, then press **Enter/Send** after each line. These are device commands, not computer-terminal commands or messages to a support chat.

```text
profile habuer
id 1
baud 9600
parity N
direction manual
read
report
```

`read` runs the complete required snapshot. `deeper` prints the four independent raw queries and the conversion result. To investigate a specific parameter, use `reg 0030 2`, `reg 0032 2`, `reg 0034 2` or `reg 0035 2` in that same command input. Trial settings remain in RAM. Choose **Resume measurement** or enter `resume` to restore the saved production configuration. Copy resulting **OUTPUT** to a support chat only when sharing evidence.

<a id="checkpoints-and-wiring"></a>

#### Checkpoints and wiring


<p align="center"><img src="assets/wiring-habuer.svg" alt="Rev.5 station wiring with manual RS485 and Habuer A and B labels." width="920"></p>
<p align="center"><sub><b>Figure 2.3</b> The Rev.5 station wires the Habuer by the meter's printed A and B labels.</sub></p>


The ten daily active-kWh checkpoints use the existing DS3231 UTC clock and WIB schedule. The timestamps bracket the actual energy request and response, even though PF and frequency are read earlier in the snapshot. The existing five-second admission window and bounded cycle checks remain in force. A rejected snapshot cannot create a checkpoint or advance the active-energy continuity baseline. Fort and Acrel historical IDs and conversion semantics remain unchanged, with Habuer assigned immutable profile ID 2. Reactive energy is live telemetry in this release and is not a second persisted checkpoint series.

Connect the ESP32's GPIO42 to DI, GPIO40 from RO and GPIO41 to tied DE and /RE. The shared direction adapter settles for 100 µs before TX and after returning to RX. Connect the module A/B pair to the labels on the installed meter. Numeric Habuer terminal assignments were not provided, so the diagram does not borrow Fort or Acrel terminal numbers. The figure is a logical wiring representation, not a photograph of package pin positions.

Native tests execute the real ModbusMaster source with the exact four-request sequence, missing replies, invalid floats, complete-snapshot retention, direct conversion and checkpoint/registry round trips. Browser tests exercise the shipped gzip UI. The owner's working sketch is hardware evidence for the reference map, while this integrated release still requires comparison against the installed meter's LCD and physical timing checks.

The live API exposes `meterEnergy` and `meterAge` as the generic register-value fields. The older `secondaryEnergy` and `secondaryAge` names remain compatibility aliases. Read `meter.energyBasis` to distinguish a meter-reported total from a secondary counter that needs transformer conversion.

[Habuer signal netlist](wiring-habuer.csv)

<a id="schneider-pm5100"></a>

### Schneider PM5100

Select **Schneider PM5110 (D+R kWh)** for new recordings. It reads active Delivered + Received energy directly in kWh from register 2704. Match the serial settings with the meter menu. The earlier Delivered-only profile remains available when reading archives. [Rev.5 wiring](MANUAL.md#rev-5-wiring)

<a id="physical-meter-evidence"></a>

#### Physical meter evidence

The owner tested a **Schneider Electric PM5110**, product ID `15270` (`0x3BA6`), on the previous DevKit using manual RS485 direction (GPIO17 TX, GPIO18 RX, GPIO16 DE and /RE). Slave **1**, **19200 baud**, **8E1**, Modbus RTU **FC03** returned correctly framed, CRC-validated replies. No Modbus writes are needed.

The field requirement is **active energy D+R (Delivered + Received)** as the **primary recorded kWh**. This is *not* reactive energy (kvarh) and *not* the legacy Delivered-only (D) counter. A CRC-valid read returned:

| Counter | Schneider register (one-based) | PDU decimal / hex | Words / encoding | Hardware result |
| --- | ---: | --- | --- | ---: |
| **Active energy D+R: production kWh** | **2704** | **2703 / `0x0A8F`** | **2 / IEEE754 Float32 ABCD** | **412691.00000 kWh** |
| Active energy Delivered-only: archived source | 2700 | 2699 / `0x0A8B` | 2 / Float32 ABCD | 411196.75000 kWh |

Verified D+R Modbus frame: TX `01 03 0A 8F 00 02 F6 38` and RX `01 03 04 48 C9 82 60 5D 25` (CRC OK). The Float32 payload `48 C9 82 60` decodes to **412691.0 kWh**. The Delivered-only payload `48 C8 C7 98` decodes to **411196.75 kWh**. The difference of **1494.25 kWh** reflects a different cumulative basis and **must never** be treated as an interval consumption.

The workbook `PM51xx_PM53xx_PMC Register List_v2011_v2021_R01.xls` uses one-based register numbers. Subtract one to construct the zero-based Modbus PDU address. There is PM5110 reports both readings directly in kWh with CT/VT already applied. Float32 precision around 412691 kWh is 0.03125 kWh per ULP. Displaying additional decimals does not improve measurement resolution.

<a id="immutable-profile-ids-and-archives"></a>

#### Immutable profile IDs and archives

| ID | Key | Source | Use |
| --- | --- | --- | --- |
| 6 | `schneider-pm5100` | 2700 / Delivered-only kWh | **Archived legacy data only**, hidden from new meter setup and rejected as a new saved-device activation |
| **7** | **`schneider-pm5100-dr`** | **2704 / D+R kWh** | **Normal Schneider PM5110 recording** |

A saved ID-6 meter configuration **decodes to ID 7** on firmware upgrade. Its old saved-device binding is detached (ID cleared) because it verified the earlier counter. Old checkpoints remain ID 6 and are **not rewritten or backfilled**. A new ID-7 sample causes source-change continuity interruption that prevents any cross-source daily or interval delta. Migration changes the runtime reading profile, but existing NVS bytes are preserved until the operator saves Meter setup again.

Checkpoint persistence continues using the original 32-bit Float32 payload with the existing schema-3 archive layout. The independent 64-bit Wh counter (register 3212 / PDU 3211) is diagnostic only and requires four registers. The checkpoint preserves all 32 bits of the Float32 kWh source.

<a id="measurement-and-diagnostic-map"></a>

#### Measurement and diagnostic map

| Field | Workbook register | PDU / hex | Encoding | Unit |
| --- | ---: | --- | --- | --- |
| Active D+R energy (required) | 2704 | 2703 / `0x0A8F` | Float32 ABCD, 2 words | kWh |
| Active D energy (legacy only) | 2700 | 2699 / `0x0A8B` | Float32 ABCD, 2 words | kWh |
| Current A (optional) | 3000 | 2999 / `0x0BB7` | Float32 ABCD, 2 words | A |
| Voltage A-to-neutral (optional) | 3028 | 3027 / `0x0BD3` | Float32 ABCD, 2 words | V |
| Total active power (optional) | 3060 | 3059 / `0x0BF3` | Float32 ABCD, 2 words | kW |
| Total power factor (optional) | 3084 | 3083 / `0x0C0B` | 4Q Float32, 2 words | cos φ |
| Frequency (optional) | 3110 | 3109 / `0x0C25` | Float32 ABCD, 2 words | Hz |
| Reactive **Delivered** (optional, distinct from D+R) | 2708 | 2707 / `0x0A93` | Float32 ABCD, 2 words | kvarh |

The physical validation sketch used Current Average at 3010 and Voltage L-L Average at 3026, whereas the optional production descriptors above use phase-A current and phase A-N voltage. Compare each value against its corresponding measurement on the meter. The required kWh read does **not** depend on optional fields being available.

PF uses the four-quadrant encoding from workbook worksheet *Data Types*: use `2 - raw` for a raw value above 1 and `-2 - raw` below −1. Reject non-finite values and magnitudes above 2. The existing API stores decoded cos φ without a separate lead/lag flag.

[Workbook register extract](references/pm5100-registers.json).

<a id="restoring-the-known-good-acquisition-path"></a>

#### Restoring the known-good acquisition path

The standalone ESP32-S3 scanner confirmed ID **1**, **19200 8E1**, manual GPIO16 direction, FC03 PDU **0x0A8F** ×2. Latest field capture: `48C9 EE18` = **413552.750 kWh** (D+R Float32) and independent Int64 Wh counter = **413552.798 kWh**. Float32 quantization and energy used between the sequential reads can explain small differences. Neither D-only register 2700 nor reactive kvarh should ever be forwarded as active D+R kWh.

The production firmware now selects the existing **bounded CRC-validated raw FC03 reader** for Schneider profiles, matching the successful scanner's RTU transaction style. It preserves the shared strict ID/function/count/CRC checks and also supports the ADL400 raw-FC03 path. Fort, Habuer, ACR and APM use ModbusMaster. Schneider D+R continues using immutable profile **7**, `schneider-pm5100-dr`, without changing the checkpoint/archive or website/LoRa payload contracts. A native regression replays the verified D+R frame, asserts successful production decoding, and rejects CRC corruption, wrong slave and TX echo. Physical UART timing still needs acceptance with the integrated firmware.

Platform `55.03.311` requires **pioarduino Core 6.1.19**. If the Windows upload terminal reports `6.2.0 is running`, set `PLATFORMIO_CORE_DIR` to a separate directory and run `python tools/setup-core.py` from the repository-root computer terminal. Point VS Code to that Core before trying the upload again. The script preserves an existing different Core. Resolving a host build-version error requires no changes to NVS, CT/PT, or RS485 wiring.

<a id="commissioning-and-website-integration"></a>

#### Commissioning and website integration

1. Open ESP32 **Meter setup**. Choose **Schneider PM5110 (D+R kWh)** and set slave **1**, baud **19200**, parity **Even**, one stop bit, and manual GPIO41 direction for the Heltec. Save the configuration.
2. In **Meter setup → Diagnostic console**, type each of these commands separately in **web Command input**, click **Run command** after each (or use Arduino IDE Serial Monitor INPUT at 115200 baud, *Newline*, then Enter/Send):

  ```text
  profile schneider-pm5100-dr
  id 1
  baud 19200
  parity E
  status
  intermediate
  read
  deeper
  ```

  The `read` command should show D+R cumulative kWh, not 411196.75 Delivered-only kWh. The actual counter increases with time. **412691.0** is a field snapshot, not an expected constant. Resume measurement after active diagnostics.

3. Verify the local dashboard, scheduled checkpoints, LoRa telemetry and IoT uploader all carry **profile ID 7** and D+R kWh. The firmware reports the external IoT key **`schneider-pm5100-dr`**. If a separate website/device registration still expects `schneider-pm5100`, update that integration explicitly. Do **not** disguise D+R events as Delivered-only events or bypass profile matching.

The production scheme remains read-only FC03 and checks Modbus CRC/length/function/ID, finite nonnegative kWh, source continuity, RTC validity and physical jump limits. The field serial logs establish meter interoperability. Final acceptance of the full flashed firmware, gateway and website still requires hardware/end-to-end tests.

<a id="gas-flow-meter-register-map"></a>

## Gas flow meter register map


<p align="center"><img src="assets/gas-hourly-archive.svg" alt="Active-clock hour transition, five-second window, verified staging and a 62-day gas ring." width="920"></p>
<p align="center"><sub><b>Figure 3.1</b> A timely whole-hour reading enters its own CRC-checked LittleFS archive with 62-day retention.</sub></p>


The register map was identified from field responses and compared with the meter display. The shared FC03 transport reads 12 words from PDU address 0. It verifies the response length, function, slave and CRC before decoding the CDAB Float32 values. [Field data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) · [Captured response fixtures](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)

| Zero-based PDU | Field | Unit |
| --- | --- | --- |
| 0 | Temperature | °C |
| 2 | Pressure | kPa |
| 4 | Actual flow | m³/h |
| 6 | Standard flow | Nm³/h |
| 8 and 10 | Total high and low components | Reconstructed as Nm³ |

The standard conditions are 293.15 K (20 °C) and 101.325 kPa. The decoder computes `double(high) × 100 + double(low)`. It rejects non-finite total components, a non-integer or out-of-range high component, and low outside [0, 100). A frame with a valid total still supplies it when individual readings are unavailable. Non-finite values and negative pressure or flow values remain blank in the dashboard, do not count toward threshold alarms, and are omitted from HTTPS. Finite negative temperatures are accepted. The response timeout is 450 ms. After three failures the gap between attempts is at least five seconds. A sample expires at 3.5 seconds.

Every listed field occupies two words in the single FC03 read. The high component must be an integer in [0, 10,000,000]. The profile key is `gas-turbine` and its trace/profile identifier is 254. Temperature is signed. Standard conditions describe the meter’s normalized volume. Set the pressure interpretation and, for LPG, density and compressibility on the meter itself.

<a id="gas-mode-settings-record"></a>

### Gas mode settings record

The separate settings bank defaults to Power mode until the operator saves another mode. Core 1 applies a verified save at a UART transaction boundary and clears the previous live measurements. An unrecoverable settings bank requires an explicit save to resume. Version 1 keeps mode and gauge scale and supplies defaults for fields added in version 2. Only the selected reader owns UART1.

| Setting | Default | Accepted values |
| --- | --- | --- |
| Modbus slave ID | 1 | 1 to 247 |
| Baud | 9600 | 1200, 2400, 4800 or 9600 with 8N1 |
| Poll interval | 1,000 ms | 1,000 to 60,000 ms |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 Nm³/h |
| Totalizer rollover | 100,000,000 Nm³ | 1 to 1,000,000,000 Nm³ |

The alarm mask assigns bits 0 to 3 to `pressure_low`, `pressure_high`, `flow_high` and `link_lost`. The default mask is zero. Thresholds use three consecutive samples by default (range 1 to 30) for activation or clearing. The link-loss default is 10,000 ms, range 3,500 to 3,600,000 ms, and clearing requires the configured number of fresh samples. Default thresholds are 0 and 50,000 kPa for pressure, and 50 Nm³/h for flow. Pressure is limited to 50,000 kPa and flow to 10,000,000 Nm³/h. Hysteresis defaults to zero and must be nonnegative and finite. The maximum is 50,000 minus the low-pressure threshold for the low alarm, or the threshold value itself for either high alarm.

The 49-byte v2 payload is wrapped in a verified, generation-numbered CRC envelope under `source2_a` and `source2_b`. The six-byte v1 bank (`source_a`, `source_b`) contains version, mode and gauge scale at offsets 0, 1 and 2. It is consulted only before any v2 bank exists. Numeric fields occupy little-endian bytes. `/api/meter-source` POST requires authorization and queues the write. HTTP 202 acknowledges admission and completion confirms verified storage. `/api/status` reports `meterSource.flow` alongside the existing `meterSource` and `gas.sample`. In Flow mode it also carries `gas.alarms`, `gas.archiveReady` and `gas.hourly`, whose UTC end timestamp precedes 48 ordered consumption values in Nm³, with null for gaps.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | Version 2 |
| 1 | u8 | Mode (0 Power, 1 Flow) |
| 2 | u32 | Gauge full scale |
| 6 | u8 | Modbus slave ID |
| 7 | u32 | Baud |
| 11 | u32 | Poll interval (ms) |
| 15 | u32 | Rollover modulus (Nm³) |
| 19 | u8 | Alarm enable mask |
| 20 | u8 | Debounce |
| 21 | u32 | Link-loss timeout (ms) |
| 25, 29 | f32, f32 | Low pressure threshold and hysteresis |
| 33, 37 | f32, f32 | High pressure threshold and hysteresis |
| 41, 45 | f32, f32 | High standard-flow threshold and hysteresis |

[Decoder](../firmware/include/flow_meter.h) · [Settings codec](../firmware/include/flow_settings.h)

<a id="record-formats"></a>

## Record formats


<p align="center"><img src="assets/storage-pipeline.svg" alt="Core 1 capture, NVS readback, LittleFS staging and promotion, recovery slots and all-0xFF initialization." width="920"></p>
<p align="center"><sub><b>Figure 4.1</b> Core 1 writes a CRC checkpoint through verified NVS and LittleFS paths and preserves recovery candidates across reboot.</sub></p>


Power days are 446 bytes (schema 3) or 426 bytes (schemas 1 and 2). Gas days are 778 bytes with 24 UTC-hour rows. All multibyte fields are little-endian. Row offsets are relative to the start of each row. The CRC uses polynomial `0xA001` and initial `0xFFFF`. Power and gas archives are distinct. [Power codec](../firmware/include/checkpoint_log.h) · [Hourly gas codec](../firmware/include/flow_hourly.h)

| Record | Offsets and types | Size |
| --- | --- | ---: |
| `CPT1` | 0 ASCII magic, 4 u16 schema, 6 u16 count = 10, 8 u32 WIB day, 12 u32 revision, 16 u32 generation, 20 u32 schedule marker `0x06001900` | 24 |
| Power row | 0 u8 state, 1 u8 slave, 2 ASCII parity, 3 u8 direction, 4 u32 start UTC, 8 u32 capture UTC, 12 u32 raw counter bits, 16 u32 baud, 20 u16 PT numerator, 22 u16 PT denominator, 24 u16 CT, 26 f64 engineering kWh, 34 u32 generation, 38 u8 profile, 39 zero, 40 u16 saved meter ID (schema 3 only) | 42 / 40 |
| `GHR1` | 0 ASCII magic, 4 u32 UTC day | 8 |
| Gas row | 0 u32 start UTC, 4 u32 capture UTC, 8 f64 total Nm³, 16 f32 temperature °C, 20 f32 pressure kPa, 24 f32 actual m³/h, 28 f32 standard Nm³/h | 32 |
| Trailer for either format | u16 Modbus CRC over all preceding bytes | 2 |
| `GTR1` trend file header | 0 ASCII magic, 4 u32 UTC day, 8 u32 binding fingerprint, 12 u16 zero, 14 u16 CRC over bytes 0 to 13 | 16 |
| Trend record | 0 u8 kind (`C` capture, `A` accepted, `R` rejected), 1 u8 capture offset in seconds, 2 u32 slot UTC, 6 f64 total Nm³, 14 f32 temperature °C, 18 f32 pressure kPa, 22 f32 actual m³/h, 26 f32 standard Nm³/h, 30 u16 CRC over bytes 0 to 29 | 32 |

The ten slots are 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 and 19:00 WIB (UTC+7). States 0, 1 and 2 mean waiting, recorded and missed. For waiting and missed rows, bytes after the state are zero. Schema 1 requires byte 38 to be zero and implies Fort ID 0. Schema 2 reads the stored profile but has no saved meter ID. Decode either legacy schema with a saved-meter ID of zero. Day and row generations, source settings and ratios must pass codec checks. Float32 raw bits are interpreted according to the immutable profile, and the resulting finite, nonnegative kWh must agree with the stored binary64 value within `16 × DBL_EPSILON × max(1, expected)`. Missing points stay unfilled. Derived differences require neighboring captured slots from the same shift, source and continuity generation, without a decrease in raw or decoded counters.

Both record types require the request to start at or after its target, with capture no more than two seconds after the request and no later than target + 5 seconds. Power also bounds the actual monotonic group time to 2.5 seconds. The gas decoder accepts a missing hour only when all 32 bytes are zero. A populated hour requires a finite nonnegative total. An hour’s consumption uses consecutive totals, allowing rollover only across the documented upper 90% and lower 10% bands. A gas hour whose flash staging is busy remains pending in RAM and is retried even after switching to Power. An unavailable clock can leave a gap. LittleFS retains gas for 62 days and power for a rolling 31-day range including the active day.

The five-minute gas trend uses a separate store-and-forward ring ([trend store](../firmware/include/gas_trend_store.h)). Each UTC day has one append-only file, `/gt<day mod 14>.bin`, of at most 16 + 600 × 32 = 19,216 bytes: 288 captures, 288 retire records and room for 24 records padded after a power cut. 14 files hold 4,032 slots. A capture record is appended and read back as soon as the point is taken, and a retire record follows only after the website has answered. Retire records keep bytes 1 and 6 to 29 zero. A record that fails its CRC is ignored, a record cut short by a power loss is padded to the next record boundary on the next append, a damaged header moves its file to `/gt.bad` (one copy is kept). A file that was started under an earlier website registration is used like any other: points without an answer go to the current card, and answered points are not sent again. The first capture of a new UTC day replaces the file in the same position, which holds the day 14 days earlier, and counts its unacknowledged records as dropped. Records older than 14 days are never resent. The uploader reads one 256-byte chunk at a time and holds only the newest point in RAM.

Power source validation requires slave 1 to 247, a positive baud at most 1,000,000, ASCII parity N/E/O and direction 0 or 1. Ratios are 1 to 9999, with denominator 1 except for the Fort fraction, and identity ratios for direct totals. Power samples become urgent two seconds before the checkpoint. During its five-second window, an eligible retry targets 250 ms subject to transport spacing. A failed hourly gas boundary request instead retries after 500 ms within the same five-second window. The hourly ACK cursor write holds archive uploads between 15 seconds before and 20 seconds after each whole hour. Flash storage retains valid staged copies before replacing canonical records. An unarchived power day must be protected before rollover, and if both recovery slots are occupied rollover pauses.

<a id="lora-wire-protocol"></a>

## LoRa wire protocol


<p align="center"><img src="assets/lora-link.svg" alt="Station and gateway exchange HELLO, samples, fragments, ACKs and polls." width="920"></p>
<p align="center"><sub><b>Figure 5.1</b> Addressed link frames and authenticated acknowledgments coordinate the station and a separate gateway.</sub></p>


Use this binary contract on both the Heltec S3 station and the separate ESP32-C3 gateway. Energy Station v1 uses raw LoRa with explicit headers, normal IQ, packet CRC and a shared 32-byte key. Parse the application bytes with the layout below. [Radio setup](MANUAL.md#raw-lora-and-antenna) · [Gateway development notes](#c3-gateway-handoff)

The editable v1 radio starts disabled. Defaults are Network 1, Gateway 1, Node 2, 14 dBm, a 60-second telemetry period, 10-second ACK deadline, two retries and an unset 32-byte key. The validator accepts 863 to 928 MHz, 125/250/500 kHz, SF7 to SF12, CR4/5 through 4/8, preamble 8 to 64, 0 to 22 dBm, 30 to 3600 second telemetry, 1 to 60 second ACK deadline and 0 to 4 retries. The network ID may be 1 to 65535. Enabling requires a nonzero key. The bounds describe the codec, and the configured frequency, power and airtime must satisfy site spectrum requirements.

<a id="representation-and-radio-defaults"></a>

### Representation and radio defaults

Both ends use the selected carrier, bandwidth, SF, coding denominator, preamble and logical sync byte. Defaults are 915 MHz, 125 kHz, SF7, CR4/5, preamble 8 and sync 0x12. RadioLib's SX126x mapping turns logical 0x12 into register sync 0x1424. All multibyte application integers below are little endian, independent of Modbus register order. Never transmit a native C/C++ struct with padding.

A packet has a 24-byte header, 0 to 112 payload bytes and a 16-byte tag, for a maximum of 152 bytes. The tag is the first 16 bytes of `HMAC-SHA256(key, header || payload)`. Compare it in constant time before interpreting the frame. The physical LoRa CRC is separate from a capture record's CRC16. Payloads are authenticated but not encrypted.

| Offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 2 | ASCII `ES` |
| 2 | 1 | Protocol version 1 |
| 3 | 1 | HELLO 1, ACK 2, TELEMETRY 3, POLL 4 or CHECKPOINT 5 |
| 4 | 2 | Nonzero network ID |
| 6 | 2 | Source ID, 1 to 65534 |
| 8 | 2 | Destination ID, 1 to 65534, different from source |
| 10 | 1 | Exact payload length, at most 112 |
| 11 | 1 | Reserved, zero |
| 12 | 4 | Nonzero sequence |
| 16 | 8 | Nonzero node session nonce |
| 24 | variable | Payload |
| 24 + length | 16 | Truncated HMAC-SHA256 tag |

Wrong version, reserved bits, length, addresses, network, session or authentication cause rejection. The node creates a fresh random 64-bit session on boot, radio reconfiguration or explicit re-pair. Session is not an RTC timestamp. Node sequence increases within the session, which is rotated before sequence wrap. Gateway POLL sequences increase with a signed 32-bit forward distance and restart only for a new node session. Persist reservations across gateway resets within a node session as specified in the gateway handoff.

<a id="hello-and-ack"></a>

### HELLO and ACK

| Type | Payload offset | Bytes | Field |
| --- | ---: | ---: | --- |
| HELLO | 0 | 1 | Checkpoint schema 3 |
| HELLO | 1 | 1 | Capabilities `0x07` (live, checkpoint, authentication) |
| HELLO | 2 | 22 | NUL-terminated firmware version, zero padded |
| ACK | 0 | 1 | Acknowledged frame type |

HELLO has 24 payload bytes. Byte 0 is checkpoint schema 3, byte 1 has capability bits 0 to 2 for live telemetry, checkpoint retrieval and authenticated framing, and bytes 2 to 23 contain a zero-terminated firmware version with zero padding. The gateway validates HMAC and configured IDs before treating the HELLO as a candidate session.

An ACK has one payload byte containing the acknowledged type. It swaps source/destination, preserves network and node session, and echoes the exact acknowledged sequence. HELLO ACK therefore contains 1, telemetry ACK 3 and checkpoint ACK 5. An unrelated ACK cannot complete the outstanding packet. A paired session is reported only after the node's own HELLO receives a matching authenticated ACK.

A gateway serving several nodes should keep a separate key for each configured node ID. The gateway should deduplicate `(network, node, session, sequence)` and ACK a valid duplicate again without inserting duplicate data. Once the first TX starts, retries retain the exact bytes and sequence. A key is never broadcast or negotiated through an unauthenticated message.

<a id="telemetry"></a>

### TELEMETRY

The 32-byte payload carries the selected meter's already-scaled engineering kWh. The gateway must not apply CT/PT again.

| Payload offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 4 | Correlated POLL sequence, or 0 for periodic telemetry |
| 4 | 4 | Device UTC from the DS3231, 0 when RTC is not the active clock |
| 8 | 4 | Meter sample age in milliseconds |
| 12 | 1 | Validity flags below |
| 13 | 1 | Immutable meter profile ID |
| 14 | 2 | Saved inventory ID, 0 if unbound |
| 16 | 4 | Current WIB day number |
| 20 | 4 | Current checkpoint revision |
| 24 | 8 | IEEE754 binary64 engineering kWh, little endian |

Flags are bit 0: accepted energy present and no older than 15 seconds, bit 1: valid DS3231 RTC reference, bit 2: current capture record durable locally, bit 3: meter contact online, and bit 4: diagnostics/discovery/scan active. The kWh slot is absent when bit 0 is clear even if placeholder bytes are zero. Missing data must never become a measured zero. Age includes radio-worker waiting time. UTC is the owner's sampled reference, not browser time.

<a id="gateway-poll-and-checkpoint-fragments"></a>

### Gateway POLL and checkpoint fragments

| POLL offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 1 | Mode 0 for live telemetry or 1 for checkpoint day |
| 1 | 4 | Little-endian WIB day, zero for current day |

POLL has five payload bytes. Byte 0 selects 0 for live telemetry or 1 for checkpoints, and bytes 1 to 4 give the WIB day number. Day 0 selects the current capture day. The node accepts polls after pairing, rejects replayed sequences and supports one pending archive query. A busy/rejected poll does not acknowledge a successful read. Use a new increasing poll sequence after a response timeout. Version 1 provides no register writes, RTC changes, reboot or radio-reconfiguration commands.

A live poll returns telemetry with the request sequence in payload bytes 0 to 3. An archive poll returns CHECKPOINT fragments. Each fragment has a new node sequence and requires ACK before the next fragment. A due or requested live telemetry frame can be interleaved between fragments without ending the archive transfer. The scheduler allows at most one live frame before the next fragment, so neither stream starves when radio pacing exceeds the telemetry interval.

| Fragment payload offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 4 | Correlated POLL sequence |
| 4 | 4 | Actual WIB day number |
| 8 | 2 | Byte offset in reconstructed record |
| 10 | 2 | Total record size, 446 |
| 12 | 1 to 100 | Contiguous record bytes |

The final fragment is shorter. Validate bounds, overlap, duplicate content, session, poll sequence and day before accepting bytes. One transfer uses a frozen record image. The reconstructed schema 3 record follows `checkpoint_log.h`, including magic, exact size, semantic validation and trailing Modbus-polynomial CRC16, little endian. Captured timestamps/source IDs remain immutable. Old schema 1/2 files are decoded and reserialized as schema 3 without inventing a saved inventory ID.

Validate the full record before database insertion. Use day, revision and captured/source identities for idempotence, not only the radio sequence. ACK confirms packet acceptance, not database durability. The node retains local records regardless of ACK, so the whole day can be requested again after a gateway crash. A missing day currently returns no fragments and increments the node drop counter. Report it as unavailable, never zero or an empty successful record.

<a id="timing-and-limits"></a>

### Timing and limits

Only one node packet is outstanding. The radio returns to continuous RX after TX completion and waits for ACK, default 10 seconds. Two default retries permit three total attempts. Random backoff and a shared per-boot 1% airtime gate pace outgoing frames. Since 3.4.1 a matching ACK for an already transmitted outstanding frame is also accepted during retry backoff. ACKs for retired frames, new sessions or an active TX are rejected. The first-TX random contention window is at least 5 seconds for HELLO and 1.5 seconds for other frames, scales with packet airtime and is capped at 30 seconds before the small node-ID offset. The selected delay can be anywhere within that window. Unsent live telemetry is refreshed before its first TX. A live packet older than 15 seconds is dropped rather than retried as fresh, while record fragments remain valid dated data. At slow settings, the gate can exceed the ACK timeout. Retries wait for that budget rather than transmitting immediately. The gateway must schedule compatible responses across its own half-duplex link and multiple nodes. POLL deadlines must cover contention, duty and owner-service waits rather than using the node ACK timeout as a response deadline.

After retry exhaustion the node becomes unpaired and makes a later HELLO attempt. It does not reset the ESP32 or erase measurements. Live telemetry coalesces to the latest sample. Archive/control queues are bounded. Core 1 reads archives outside urgent capture admission, while core 0 owns SPI/radio. Gateway request rates must respect these limits.

The [public software vector](lora-v1-vector.json) contains a HELLO body, test key, tag and complete packet. Never use that public key in an installation. It supports independent gateway codec/HMAC checks and is not RF evidence. Gateway firmware, database durability, range and physical pairing remain separate acceptance work.

The initial contention window is max(5000 ms, 8 × airtime) for HELLO or max(1500 ms, 3 × airtime) otherwise, capped at 30,000 ms before the offset `17 × (nodeId mod 23)` ms. The duty gate waits 100 × airtime from a TX start, using the rounded-up on-air duration. CAD backoff adds a base of airtime + 300 ms (1500 ms above 1200 ms airtime) to a random delay below min(12,000, 1,000 × 2^min(streak, 4)) ms. The Heltec uses DIO3 for TCXO and DIO2 for the RF switch, with 10 ms reset settling and 100 ms BUSY timeout. Check the gateway module before using these board-specific settings.

<a id="wire-v1-radio-settings-record"></a>

### Wire v1 radio settings record

Core 1 verifies the 80-byte settings record after writing the alternate NVS bank (`lora_a`, `lora_b`). The newest valid generation wins. The record is separate from transmitted frames. Its multibyte values are little-endian.

| Offset | Field |
| --- | --- |
| 0 to 4 | ASCII `LRC1` then u8 schema 1 |
| 5 to 7 | Enable, SF and coding denominator (three u8 values) |
| 8, 10, 12 | u16 bandwidth (kHz), u16 preamble, u32 carrier (Hz) |
| 16, 18, 20 | u16 node, gateway and network IDs |
| 22 to 25 | i8 dBm, u8 sync word, u8 retries, reserved zero |
| 26, 30 | u32 telemetry and ACK periods (ms) |
| 34 to 65 | 32-byte node key |
| 66 to 77 | u32 nonzero generation, followed by eight zero bytes |
| 78 to 79 | u16 CRC16 of bytes 0 to 77 |

[Wire codec](../firmware/include/lora_protocol.h) · [Radio service](../firmware/src/lora_service.cpp) · [Radio netlist](wiring-lora.csv)

<a id="lora-point-to-multipoint"></a>

## LoRa point to multipoint


<p align="center"><img src="assets/lora-ptmp.svg" alt="Three panel stations converge on one office gateway and its network backend." width="920"></p>
<p align="center"><sub><b>Figure 6.1</b> Three independently addressed stations share one gateway and its half-duplex radio airtime.</sub></p>


Connect multiple Heltec stations to one ESP32-C3 gateway in a star. Every board uses its own SX1262. Set the radio parameters on both ends and configure the matching station IDs and keys before expecting an authenticated ACK. [Energy Station v1](#lora-wire-protocol) · [Separate ESP32-C3 receiver](https://github.com/gedxxe/esp32-modbus-energy-gateway)

The gateway normally listens for the stations' periodic uplinks, authenticates each frame with that station's key and sends an addressed ACK. It can request a live value or a saved checkpoint day from one station. Its Wi-Fi connection uploads accepted data to the office backend independently of the radio worker. A panel-room station needs neither router coverage nor the gateway's Wi-Fi credentials to acquire and retain measurements.

<a id="what-the-identifiers-mean"></a>

### What the identifiers mean

| Setting | Meaning | Example |
| --- | --- | --- |
| Network ID | Application network carried in every radio header. Match it on the gateway and its stations. It does not select a frequency or prevent RF collisions. | `1` throughout this installation |
| Gateway ID | Radio destination address of the receiver. All its stations use this value. | `1` for the office gateway |
| Node ID | Radio source address of this station. It must be unique in that network and different from the gateway address. | `2`, `3`, `4` for three panels |
| Modbus slave ID | Address of the power meter on one station's local RS485 cable. Separate cables can each have slave `1`. | `1` on each independent panel bus |
| Saved meter ID | Inventory reference local to one station, retained in its checkpoint source. It is not a global radio address. | Store it together with Network ID and Node ID |
| Profile ID | Immutable decoding identity such as Fort or the verified ADL400 map. It describes the source, not a station address. | Current ADL400 total is profile `5` |
| Pairing key | Per-station 32-byte secret used for HMAC. The gateway stores the corresponding key under that station's ID. | A different generated key for each station |

Node `2` and gateway `1` are different endpoints in the same address space. Network `1` can also contain node `3` and node `4`. Do not enable several stations with the shared factory Node ID `2`. Neither an SSID nor an IP address substitutes for these radio identifiers. A matching sync word assists PHY reception but is not an authentication key.

<a id="configure-a-three-station-installation"></a>

### Configure a three-station installation

1. Build the separate [ESP32-C3 gateway](https://github.com/gedxxe/esp32-modbus-energy-gateway) from its `firmware/` PlatformIO workspace. The [gateway handoff](#c3-gateway-handoff) defines its implementation contract. Give it Gateway ID `1`, Network ID `1` and the same PHY settings as the nodes. Default carrier is editable `915 MHz`, with `125 kHz`, `SF7`, `CR4/5`, preamble `8`, logical sync `0x12`, explicit header, normal IQ and LoRa CRC enabled. Follow the installation's spectrum requirements described in [LORA](MANUAL.md#raw-lora-and-antenna).
2. At the first S3, open its AP or client address and choose **Device & records → LoRa node / SX1262**. Set Node ID `2`, Gateway ID `1` and Network ID `1`. Generate a key and copy that new key into the gateway's inventory entry for node `2` before saving. Saved secrets are not returned by HTTP.
3. Use Node ID `3` at the second panel and `4` at the third, with the same gateway/network/PHY. Generate and register their own keys. Modbus settings stay specific to the meter connected to each panel.
4. Enable and test one station first. SX1262 initialization must succeed, then HELLO needs its matching authenticated ACK. Inspect RX/ACK counters and last RSSI/SNR. A configured gateway ID or a successful SPI initialization alone does not prove a radio exchange.
5. Add the other stations one at a time. The gateway should display a separate row for every `(network, node)` with its name, session, latest value, receive time, sample age and errors. Verify that a packet from node `3` never updates node `2`.
6. Request one saved day from one station. The gateway reassembles five acknowledged fragments into the frozen 446-byte record, checks CRC and semantics, then stores it idempotently. A missing day stays unavailable. Compare the result with that station's local checkpoint export.
7. Disconnect office Wi-Fi, restart the gateway and power-cycle a station in separate tests. Local acquisition must continue. Verify receiver backlog recovery and a new authenticated session after a node restart before treating the installation as accepted.

<a id="shared-radio-time-and-capacity"></a>

### Shared radio time and capacity

One SX1262 listens on one selected configuration and cannot receive another station while transmitting. The v1 link uses addressed packets, SX1262 nonblocking CAD before node uplinks, bounded random backoff and retries. It has no negotiated TDMA slots, collision-free reservation, mesh routing or multichannel concentrator. Gateway polling serializes requested work but cannot silence the nodes' autonomous periodic uplinks.

Since 3.4.1, initial HELLO contention has at least a five-second random window, increased for longer airtime up to 30 seconds. Other first transmissions use an airtime-dependent window with a 1.5-second minimum. A correctly addressed ACK for an already transmitted outstanding frame can arrive during retry backoff. It is rejected after that frame retires or its session changes. Retry bytes remain immutable and stale live values retain the existing expiry rule.

The 1% software pacing budget is local to each radio, so the gateway must budget its own ACKs and POLLs across all stations. As a calculation example, RadioLib 7.8.1's SX126x airtime equation gives about 133.4 ms for a 72-byte telemetry packet and 87.3 ms for a 41-byte ACK at the default PHY. Three telemetry ACKs per minute occupy about 0.44% gateway TX time before HELLOs, retries or archive work. Ten occupy about 1.46%, already beyond that software budget. These are calculated airtimes, not measured range or capacity results. Use the selected PHY's actual `getTimeOnAir()` result, leave headroom and increase station intervals as the installation grows. Slower spreading factors change these figures substantially.

The gateway scheduler needs one shared TX budget and radio owner. ACKs have priority, repeated pending ACKs for the same frame are coalesced, and only one archive transfer should run globally at a time. Keep normal telemetry reception active between archive fragments. A station can also interleave one due/requested live frame of its own between checkpoint fragments, so the receiver must keep its archive assembly while processing that telemetry. Do not poll every live value when periodic telemetry already supplies it. A busy gateway should defer work visibly instead of accumulating an unbounded queue. Poll deadlines must account for up to 30 seconds of node contention, duty waits and archive service, independently of a node's ACK timeout.

<a id="receiver-implementation-boundaries"></a>

### Receiver implementation boundaries

The gateway inventory maps `(Network ID, Node ID)` to a name, key and expected receiver address. Treat a valid HELLO as a candidate session, then confirm current reachability with a fresh correlated live POLL before replacing an established session. This avoids promoting recorded old HELLO traffic to current online data. Preserve monotonic per-session POLL sequences across receiver restarts by reserving sequence blocks before transmitting. Never reset a sequence to `1` while the station still remembers a later sequence in that session.

ACK means radio packet acceptance. Database durability is a separate status. Retain validated records in a recoverable local gateway outbox before reporting durable collection, retry backend delivery idempotently and never delete a station's records because an ACK was sent. Record missing energy as missing, preserve UTC/sample age/source metadata and do not multiply already-scaled kWh by CT/PT again.

The ESP32-C3 gateway has a single RISC-V application core, so all application tasks run on that core. Use bounded worker queues and short tasks on its supported application core. Exact gateway GPIOs depend on its board/module and must be checked before wiring.

Software tests cover three addressed nodes, foreign-node/session rejection, delayed outstanding ACKs and bounded contention. Physical multi-node RF reception, collision behavior, gateway scheduling, power failure and backend delivery remain installation acceptance tests. The [gateway prompt](#c3-gateway-handoff) specifies the required implementation and test evidence.

<a id="esp32-s3-channel-sensing-update-wire-v1-unchanged"></a>

### ESP32-S3 channel sensing update (wire v1 unchanged)

The node's independent [PTMP medium-access PR #5](https://github.com/gedxxe/esp32-modbus-energy/pull/5) now checks for LoRa preamble/channel activity using RadioLib 7.8.1's interrupt-driven SX1262 CAD before each HELLO, TELEMETRY and CHECKPOINT uplink. Busy-channel observations defer the **same immutable authenticated frame** through bounded random backoff. The receiver gateway gives ACKs priority and performs its own CAD before lower-priority POLLs. Both ends keep their factory software default **915 MHz**, SX1262 PHY, 14 dBm configured TX and protocol v1 packet layout. This is a software collision-mitigation mechanism, not deterministic TDMA or proof of zero hidden-node collisions. Physical four-node RF acceptance remains outstanding.

<a id="lora-application-payload"></a>

## LoRa application payload

Application payload v1 carries meter records in the selectable Adaptive-LoRa v7 DATA slot and has its own application version byte. Energy Station wire v1 uses its separate frame types and layouts. [Application codec](../firmware/include/lora_app_payload.h)

<a id="payload-budget"></a>

### Payload budget

The station retains its 32-byte ceiling within a 96-byte inner frame with a 28-byte header and four-byte prefix.

The firmware constant `PAYLOAD_CEILING` is a cross-repository contract and must match `multiclient::kBenchPayloadBytes` in the gateway build. Update the constant and this specification together when that gateway value changes. Secure wire v7 DATA occupies 48 bytes plus the application length on air, including the 16-byte authentication tag. See `src/common/protocol/multiclient_protocol.h:112` and `src/common/protocol/secure_wire.h:9`.

An Adaptive-LoRa ACK confirms that the gateway receive callback accepted the bytes. Website persistence requires a separate delivery result. Gas live samples have no encoding in this version. A link heartbeat uses the station status kind below. Adaptive archive scanning when idle targets a 15-second interval.

<a id="binary-layout"></a>

### Binary layout

All multibyte fields are little-endian. `f32` and `f64` carry IEEE 754 binary32 and binary64 values. Each kind begins with the same three bytes.

| Offset | Type | Field | Value |
| ---: | --- | --- | --- |
| 0 | u8 | Magic | `0x4D` |
| 1 | u8 | Version | `1` |
| 2 | u8 | Kind | `1` power checkpoint, `2` power telemetry, `3` gas hourly, `4` station status |

| Kind | Fields after kind (byte offset) | Total bytes |
| --- | --- | ---: |
| Power checkpoint | `u8 profile` (3), `u8 slot` (4), `u16 WIB day` (5), `u8 start offset` (7), `u8 capture offset` (8), `f64 energy_kwh` (9) | 17 |
| Power telemetry | `u8 profile` (3), `u8 flags` (4), `u32 boot ID` (5), `u32 sequence` (9), `u32 captured_utc` (13), `f64 energy_kwh` (17), optional `f32 current_a` (25) | 25 or 29 |
| Gas hourly | `u8 UTC hour` (3), `u16 UTC day` (4), `u8 start offset` (6), `u8 capture offset` (7), `f64 total_nm3` (8), `f32 temperature_c` (16), `f32 pressure_kpa` (20), `f32 actual_m3h` (24), `f32 standard_nm3h` (28) | 32 |
| Station status | `u8 profile` (3: `0` no meter source, the gas profile, or a valid power profile ID), `u8 flags` (4), `u32 boot ID` (5), `u32 sequence` (9), `u32 device_fingerprint` (13) | 17, or 13 from a legacy sender |

The power profile is a valid immutable [power profile ID](#meter-profiles), including historical profile IDs. The power checkpoint slot is `0..9`, and its day is `CaptureDay.number` in WIB. The gas profile is implied as `gas-turbine`. Its index is the UTC hour `0..23`, and its day is the scheduled UTC hour epoch divided by 86,400. The codec validates both day values against the existing calendar range, whose last day number is 47,481. Encode checks the full input day before narrowing to `u16`.

Checkpoint times are reconstructed by adding the encoded second offsets to `captureTarget(day, slot)` for power or `hourAt(day, hour)` for gas. Both offsets must be within 0 to 5 seconds. Capture must follow or coincide with start and may be at most two seconds later. Telemetry carries an absolute UTC epoch in seconds. Its boot ID and sequence are nonzero. Bit 0 is set when current is present, and all other flag bits must be zero. There are no reserved bytes.

Station status is a link heartbeat without a measurement. Bits 0 to 3 indicate meter answering, reading fresh, clock valid and HTTPS online, respectively. Bits 4 to 7 must be zero. The nonzero boot ID and sequence share the telemetry counter. The station offers the heartbeat when synchronised and the sender is idle, at first contact and about every two minutes after an accepted status. It retries a failed status after 30 seconds. The gateway can use the fingerprint to verify the website card binding. Station status has no website ingest event.

`device_fingerprint` is the IEEE CRC-32 of the ASCII `IOT_DEV_DEVICE_ID` in the compiled-in credential header, or zero when the header is absent. The encoder always emits 17 bytes. The decoder also accepts former 13-byte heartbeats and assigns fingerprint zero. For `dev_source`, the CRC is `7c98d70e` and the exact status vector is `4d 01 04 00 0c 01 00 00 80 07 00 00 00 0e d7 98 7c`. See the [exact vectors](lora-app-payload-v1-vectors.json).

The codec requires the exact size for the kind and flags. Energy, present current and gas total must be finite. Current must also fit in binary32. The gas formatter omits non-finite optional measurements. The website event builders apply the existing admission and formatting rules.

<a id="gateway-identity-and-website-delivery"></a>

### Gateway identity and website delivery

The gateway stores an explicit binding for each authenticated LoRa client ID.

| Gateway binding field | Source |
| --- | --- |
| LoRa client ID | Provisioned Adaptive-LoRa sender identity |
| `device_id` | Website registration for the station |
| `meter_id` | Website registration for the bound meter |
| `meter_profile` | Website profile key. It must match the power profile ID or the implied gas profile. |

Provision these associations on the gateway. The gateway never infers a website identifier from the payload, a LoRa client ID, a factory MAC or a Modbus slave ID.

The website validates the request, rebuilds the event in a fixed key order and hashes `JSON.stringify` of that normalized object. Whitespace and input key order do not affect the hash. The values still matter, including IDs, timestamps, decimal strings with six fractional digits and the presence or omission of optional readings. A repeated `device_id` and `event_id` receives a 200 duplicate response when the hash matches and a 409 `EVENT_CONFLICT` when it differs. See website commit `77a0cca70b00db886c3b8d6baf71707ee204e7b0`, `iot-contract.js:165-247,249-338` and `server/iot.js:88-97,162-172`.

For power and gas checkpoints, the transmitted fields preserve the inputs needed to reproduce the station's HTTPS JSON byte for byte. This gives both paths the same normalized values for the same reading and binding. For telemetry, the comparison uses the existing telemetry builder with the current rounded to binary32 and widened to double before formatting. This can change the decimal string compared with the station's original double. The station must never issue the same boot ID and sequence pair on both paths, because that would reuse `live_<boot>_<seq>` and could cause a 409. The station sets the top bit on LoRa boot IDs and clears it on HTTPS boot IDs. The gateway forwards the received identity.

The [canonical vectors](lora-app-payload-v1-vectors.json) include encoded hex, byte counts and exact website JSON for the checkpoint kinds and both telemetry variants.

<a id="adaptive-lora-protocol"></a>

## Adaptive-LoRa protocol

A station can send its records over the Adaptive-LoRa scheduled protocol instead of Energy Station wire v1. Adaptive-LoRa is a time-slotted research protocol: the gateway transmits a signed beacon, each client requests a slot, the gateway grants it, the client sends encrypted DATA, and a signed bitmap confirms what arrived. The gateway side lives in the separate Adaptive-LoRa repository.

<a id="how-it-fits-in-the-firmware"></a>

### How it fits in the firmware

Only one protocol can own the SX1262. Core 1 reads the saved selection before creating the radio worker. With Adaptive selected, wire v1 exposes only a disabled status view. Invalid Adaptive settings leave the radio off. To erase credentials, save Energy Station v1 and restart first. Saving the selection alone does not stop a running Client.

| Part | Core | Responsibility |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, DIO1 interrupt, beacon tracking, slot timing, signatures and encryption through the upstream `RadioDriver`, `SecureLink` and `MulticlientLink` |
| Adaptive section of `main.cpp` | 1 | Protocol record, credential storage, archive reads, record selection, delivery cursor |
| `adaptive_lora_sender.h` | 1 | Offer, retry and stop rules, tested natively |
| `adaptive_lora_web.cpp` | 0 | Dashboard routes and the `adaptiveLora` status object |

Core 0 never opens NVS. Core 1 reads the credential once at boot, validates it and hands a copy to the radio task, where an in-memory storage adapter serves it to the upstream `NvsConfigStore` and `SecureLink` loaders. Those loaders remain the authority on whether the credential is usable. The radio task runs at priority 5 so that HTTPS handshakes and dashboard work on core 0 cannot delay a slot, and it yields every millisecond. Interrupt completion times are latched by the upstream driver, so this polling period does not move slot timing.

<a id="what-the-station-sends"></a>

### What the station sends


<p align="center"><img src="assets/adaptive-lora-sequence.svg" alt="Station and gateway exchange beacon, slot request, grant, encrypted data and signed bitmap using a matched profile." width="920"></p>
<p align="center"><sub><b>Figure 8.1</b> A signed gateway bitmap confirms receipt before the station saves its durable delivery cursor.</sub></p>


Each LoRa DATA slot carries one [application payload v1](#lora-application-payload) of at most 32 bytes, the per-client ceiling of the upstream build.

- **Power mode** sends every eligible recorded checkpoint after the delivery cursor, oldest first, within the same 30-day window as the HTTPS uploader.
- **Gas mode** sends every recorded hourly gas record after the cursor, within the 62-day gas retention.
- **Live kWh** in power mode defaults to automatic fallback. HTTPS is preferred while Wi-Fi, the upload clock and the authenticated website path are ready. Losing Wi-Fi or an upload failure enables Adaptive-LoRa when synchronised. HTTPS continues to probe and retry in the background, and resumes preference after successful direct delivery. Durable records have priority over live kWh and may use both paths independently. The `always` and `off` policies affect LoRa live kWh only.

A durable record stays in flight until the gateway's signed bitmap marks it accepted. Only then does the station write the delivery cursor, with a verified two-bank LittleFS write. A missing or unknown result re-offers the same bytes after 15 seconds, so a record is never skipped because of a radio outcome. Three consecutive `NOT_ADMITTED` refusals stop delivery with `payload_not_admitted`, which means the gateway build announces a smaller payload budget than the station expects. Live kWh is a snapshot and is dropped instead of retried.

An accepted record means that the gateway's receive callback took it. It does not prove that the website stored it, so the gateway must persist and forward records idempotently. Checkpoint and hourly gas JSON built from the payload is byte-identical to the station's own HTTPS body, so a record that reaches the website both ways is stored once. Live kWh event IDs differ by path: LoRa boot IDs have the top bit set and HTTPS boot IDs have it clear.

<a id="read-the-status"></a>

### Read the status

`/api/status` reports `adaptiveLora`. The most useful fields are listed below.

| Field | Meaning |
| --- | --- |
| `activeStack`, `storedStack`, `rebootRequired` | The protocol in use, the protocol after the next reset, and whether they differ |
| `credential.stored`, `credential.error` | Whether a valid client credential is stored, and why not |
| `link.phase` | `off`, `config_error`, `radio_error`, `searching`, `online` or `stale` |
| `link.error` | The upstream loader error, such as `security_invalid_record` |
| `link.gatewayAgeMs`, `link.rssi`, `link.snr`, `link.dataSf` | Age and quality of the last gateway frame and the current DATA spreading factor |
| `delivery.stream`, `delivery.cursorDay`, `delivery.cursorIndex` | Which archive is sent and the last confirmed record |
| `delivery.offered`, `accepted`, `retried` | Offer counters since boot |
| `delivery.transport` | Preferred path: `HTTPS`, `LoRa`, or an empty string if neither is ready |
| `delivery.httpsAgeS`, `delivery.loraAgeS` | Seconds since the last authenticated website success and the last gateway bitmap ACK, respectively. Each is omitted before the first success on its path. |
| `delivery.error` | `archive_read_retry`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` and similar |
| `link.stackFreeMin` | Lowest free stack of the radio task in bytes |

<a id="fixed-radio-settings"></a>

### Radio profile

Match both RF profiles, BW 125 kHz, SF9 control, SF7 through SF10 DATA, CR 4/5, preamble 8, sync 0x12 and two-byte CRC. Missing site settings keep the radio off.

<a id="build-dependency"></a>

### Build dependency

This branch pins Adaptive-LoRa 0.3.0-alpha.1, wire 7, schedule 4. See [FRESHNESS / ROTATION](engineering/LORA_EXPERIMENTAL_V0_1_0.md).

<a id="limits-of-the-current-evidence"></a>

### Limits of the current evidence

All results come from host tests and the firmware build. No RF exchange between this firmware and a physical Adaptive-LoRa gateway has been recorded yet, and gateway forwarding to the website is a separate step in the Adaptive-LoRa repository. Stock NVS is not encrypted, so anyone with physical flash access can read the client key, as with the other credentials on this board.

<a id="station-records"></a>

### Station records

Three small records prepare the station for the Adaptive-LoRa client. They are defined and tested in [`adaptive_lora_store.h`](../firmware/include/adaptive_lora_store.h), and the runtime above uses them.

**Stack selection.** Two NVS banks, `lstk_a` and `lstk_b` in the `fort` namespace, store the selected LoRa stack, the telemetry policy and the telemetry interval, each with a generation counter and checksum. The newest valid bank wins. When no record exists the station keeps Energy Station wire v1. When records exist but none is readable, the station also keeps wire v1 and reports the damage, so a corrupted record can never switch the radio to Adaptive-LoRa by accident.

| Field | Values | Default |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Telemetry policy | off, only while HTTPS is offline, always | only while HTTPS is offline |
| Telemetry interval | 10 to 1440 minutes | 10 minutes |

**Client credential.** Upload only the schema 3 and AL08 Client CSV. Core 1 stores both blobs in one verified `alora_sec/client4` record and the generation and session floor in `floor4`. Legacy records stay available for rollback. Explicit erase removes both versions. Never upload the Gateway CSV.

**Delivery cursor.** A 24-byte record remembers the last durable record that the Adaptive-LoRa link accepted, separately for power checkpoints and gas hourly records. It stores the stream, day, slot or hour, a sequence number and the credential identity, which combines the network, gateway and node IDs with the generation. A cursor written under a different credential is ignored, so a new credential starts its delivery history again. The website deduplicates re-sent durable events by `device_id` and `event_id`, which makes that repetition safe.

The serialized cursor is little-endian. A valid record requires a matching stream and credential identity, a nonzero sequence and a valid day/index combination.

| Offset | Field |
| --- | --- |
| 0 to 3 | ASCII `LACK` |
| 4 | Version 1 |
| 5 | Stream (1 power, 3 gas) |
| 6 | Power slot 0 to 9 or UTC gas hour 0 to 23 |
| 7 | Reserved zero |
| 8 to 11 | u32 day (WIB for power, UTC for gas) |
| 12 to 15 | u32 sequence |
| 16 to 19 | u32 credential identity |
| 20 to 21 | Reserved zero |
| 22 to 23 | u16 CRC of bytes 0 to 21 |

Delivery scans past absent files, unrecorded points and stored records that cannot be encoded or fail the payload contract permanently. Unsendable records remain local and increment `skippedInvalid`. A busy file reports `archive_read_retry`. Corrupt power/gas archives instead report `archive_corrupt_needs_review` or `gas_archive_corrupt_needs_review`. Both power uploaders report `archive_window_exceeded` when a cursor falls outside the 30-day lookback (31 dates inclusive), then resume at the oldest day in the window. Gas resumes at the oldest retained day if its cursor fell outside the 62-day ring. Cursors advance only on an ACK for an actual record.

Provisioning produces `gateway-1.csv` and one `client-<id>.csv` per station. With gateway 1, client IDs begin at 2. Keep the gateway and client files private and bind each authenticated client to the explicit website identifiers described above. The gateway and station records provide different roles and the station accepts only the client role.

<a id="c3-gateway-handoff"></a>

## C3 gateway handoff

The prompt targets the Heltec station contract. Its wire version remains Energy Station v1, compatible with 3.4.0. Read the actual source and public vector when implementing the gateway. The older public HELLO fixture deliberately contains firmware text `3.4.0`, which does not change its protocol version.

<a id="target-and-sources"></a>

### Target and sources

Build a separate, compile-ready ESP32-C3 + SX1262 raw-LoRa PTMP gateway for the Midea Energy Station nodes. Implement the gateway in the separate `gedxxe/esp32-modbus-energy-gateway` repository, not in this ESP32-S3 node repository. The ESP32-S3 node project is the read-only interoperability reference and must not become the gateway build target.

Use the station source as an interoperability reference. Start with [the v1 wire contract](#lora-wire-protocol) and [the PTMP model](#lora-point-to-multipoint), then read [lora_protocol.h](../firmware/include/lora_protocol.h), [checkpoint_log.h](../firmware/include/checkpoint_log.h), [energy.h](../firmware/include/energy.h), [clock_guard.h](../firmware/include/clock_guard.h), [MeterProfiles.h](../firmware/lib/FortMeter/src/MeterProfiles.h) and [lora_service.cpp](../firmware/src/lora_service.cpp). Use the [v1 software vector](lora-v1-vector.json) and [vector checker](../tools/check_lora.py) during integration. [Station radio setup](MANUAL.md#raw-lora-and-antenna) · [Enterprise Wi-Fi](MANUAL.md#enterprise-wifi)

Inspect the exact C3 development board, radio module, available GPIOs, installed SDK and build tools before selecting wiring. Pin a compatible supported framework and RadioLib 7.8.1. The C3 application has one high-performance application core. Do not copy S3 core-1 affinity, PSRAM assumptions, GPIO assignments, OLED, Modbus polling or RGB/RMT setup. Produce a C3 pin table and generated SVG after checking the actual board/module. Keep RF-switch/TCXO configuration specific to that module. Do not infer that every SX1262 module has the same TCXO and RF switch circuit.

The topology is several independent S3 meter stations to one office C3 gateway, then Wi-Fi to a configurable backend. Use raw LoRa, not a LoRaWAN server/concentrator, mesh, broadcast-only receiver, text payload or JSON over RF. Default carrier is editable 915 MHz. Default PHY is 125 kHz, SF7, CR4/5, preamble 8, logical sync 0x12, explicit header, normal IQ and LoRa CRC. Match the node's RadioLib sync-byte semantics. Keep radio disabled until configured. Document applicable regional limits without silently changing the owner-selected default.

<a id="inventory-and-authenticated-sessions"></a>

### Inventory and authenticated sessions

Implement a bounded gateway inventory, initially 16 entries with an explicit capacity constant. Each entry contains Network ID, unique Node ID, name, a nonzero 32-byte per-node key, enabled state and commissioning notes. Gateway ID defaults to 1, Network ID to 1, with example nodes 2, 3 and 4. Node and gateway addresses must differ. A station's local Modbus slave/profile/saved-meter IDs are payload metadata and must not be used as its radio source ID. Keys must not appear in logs, status JSON or browser storage. Allow key configuration through an authorized local dashboard, as the station does on its AP or client interface. Keep key entry on a trusted local connection and never expose saved keys.

Implement the exact Energy Station v1 binary codec from the source, with explicit little-endian fields and no native-struct wire casts. Header is 24 bytes, payload at most 112, tag 16, total at most 152. Verify the first 16 bytes of HMAC-SHA256 over header plus payload in constant time before accepting data. Check magic, version, reserved bits, length, network, source, destination, session and expected type. Select the node key using a bounded lookup, and reject unknown/disabled nodes. HMAC authenticates the existing plaintext protocol, so do not silently introduce encryption or a new packet layout.

Support HELLO=1, ACK=2, TELEMETRY=3, POLL=4 and CHECKPOINT=5. For a node HELLO/telemetry/fragment, ACK swaps addresses, keeps its network and node session, echoes the exact sequence and has one payload byte containing the acknowledged type. Never create a gateway session in that ACK or increment its echoed sequence. Duplicate valid packets need another ACK without duplicate insertion. Wrong-node, wrong-session, wrong-type and malformed ACKs must not complete another transaction.

Maintain candidate/current session state per node. A correctly signed HELLO is a candidate, not sufficient proof of current reachability after replay or receiver reboot. ACK it, then issue a fresh correlated live POLL and confirm its authenticated response before replacing an established current session. Keep established data while a candidate is pending, rate-limit candidate work and reject stale data/session promotion. Preserve a monotonically increasing per-session gateway POLL sequence across gateway resets, using CRC-protected sequence-block reservations written before transmission. A node rejects replayed/decreasing poll sequences. Handle missing sequence state explicitly rather than guessing or resetting it to 1 for the same live session.

<a id="radio-scheduling-and-record-collection"></a>

### Radio scheduling and record collection

The radio owner must be a bounded, nonblocking worker. The ISR only records an IRQ flag. Return to RX after TX_DONE. Bound BUSY, reset/startup, ACK queues, retries and all network waits. One SX1262 can receive on one selected PHY and cannot receive while it transmits. Use one shared gateway airtime budget across every ACK and POLL. Prioritize ACKs, coalesce duplicate queued ACKs, expire obsolete work, and use round-robin fairness for optional node requests. Prefer passive periodic telemetry over redundant live polls. Run at most one checkpoint transfer globally, while admitting unrelated live uplinks between its fragments. Nodes still have autonomous uplinks, so central polling does not provide TDMA or a collision-free channel. Use actual frame airtime and leave headroom when calculating station intervals/capacity. The node ACK default is 10 seconds, its first-TX contention can reach 30 seconds, and a matching late ACK may be accepted during retry backoff only while that exact frame remains outstanding. Do not assume a polling deadline equals an ACK deadline.

Decode the 32-byte telemetry payload exactly, including request correlation, device UTC, sample age, validity flags, immutable profile ID, local saved-meter ID, WIB day, checkpoint revision and IEEE754 binary64 kWh. Keep missing/stale energy unavailable, never zero. Preserve gateway receive time separately from node time. Do not multiply CT/PT again. A telemetry value is not a scheduled checkpoint capture.

Implement POLL mode 0 for live telemetry and mode 1 for checkpoint days. A day of zero means the station's current capture day. The five-byte request contains mode plus little-endian day. Use the current node session and a fresh increasing POLL sequence. Match responses to network, node, session and correlated request. A missing day currently produces no fragments, so report timeout/unavailable rather than an empty successful record.

Reassemble CHECKPOINT fragments using the 12-byte fragment header, 100-byte maximum chunk and exact total 446. Accept out-of-order/duplicate bytes only when bounds and content agree. Retire partial transfers on session change or bounded timeout. A station can interleave its own live telemetry between archive fragments. Process that frame without resetting the correlated archive assembly. Reassemble one frozen image, ACK each accepted fragment, then run CRC and semantic validation matching checkpoint_log.h before publishing the day. Preserve the ten WIB schedule points, request/response timestamps, immutable recorded values and source/ratio IDs. Keep historical profile IDs intact. Use the supplied pure decoder and its dependencies where practical, retaining their GPL-3.0-only terms. Never backfill a missing point from a later telemetry value or recompute meter maps at the gateway.

<a id="durability-and-local-management"></a>

### Durability and local management

Keep radio packet acceptance, locally durable collection and backend delivery as separate statuses. Use a recoverable CRC-protected local outbox with verified writes and bounded retention. Never format failed storage automatically. Do not call a transient queue entry durable. ACK is not a database-commit acknowledgement, and nodes retain records regardless of ACK. After a gateway crash, request the saved day again when necessary. Make backend ingestion idempotent using node/network, day/revision and captured-source identity, so retry cannot duplicate energy or overwrite a completed point with an older version. Define the backend payload/schema and configurable HTTPS endpoint without inventing a server URL or credentials. Backend absence must not block radio acquisition.

Provide local AP/client/dual configuration and Wi-Fi scanning without a hardcoded corporate SSID. Support Personal and optional PEAP/EAP-MSCHAPv2 through official APIs for the pinned SDK. Preserve server CA-chain/date validation, with the public CA bundle by default, optional private CA and optional certificate DNS constraint. Keep identity automatic from username unless explicitly edited. Never disable validation or require an unexplained mandatory certificate upload. New credentials go through the protected AP, and every form must show local submit/progress/error feedback. Provide a deliberate local clock-setting route before Enterprise/TLS if no trusted current time is available. Do not assume the gateway has a DS3231, that NVS contains current time or that SNTP can run before Wi-Fi authentication. Any radio time-bootstrap policy must authenticate and confirm a fresh authorized node first and be explicit.

Provide a compact English/Indonesian dashboard with node inventory, RF settings, session/pairing status, node time/receive age, values, checkpoint retrieval, outbox/backend state, RSSI/SNR, ACK/retry/auth/CRC counters and bounded logs. Distinguish configured, chip initialized, authenticated radio exchange, live-data freshness and database durability. Show measured metadata and label schematic animation honestly.

<a id="gateway-verification-and-deliverables"></a>

### Gateway verification and deliverables

Complete verification before packaging: real C3 compile, public codec/HMAC vector, three independent nodes/keys, foreign-node and replay rejection, delayed/duplicate ACK handling, sequence reservation across reset, candidate-session challenge, concurrent telemetry during one archive transfer, fragment corruption/reordering, outbox power-loss faults, backend outage/idempotence, and actual generated-byte web tests for both languages. Document software mocks separately from pending RF/power tests. Deliver source, pinned dependencies, wiring SVG/netlist, protocol compatibility notes, setup steps and verified binaries with manifest. Do not claim field pairing, range or zero data loss without hardware evidence.

The gateway work should report its exact target, framework, source-contract version and completed checks. Its first hardware test should use one node before adding the other two. The [PTMP guide](#lora-point-to-multipoint) contains the operator-facing ID table and commissioning sequence.
