# Midea Energy Station technical reference

This page describes firmware 4.2.0-rc.17 for the Heltec WiFi LoRa 32 V3.4. The operator guide is the [manual](MANUAL.md). Addresses are zero-based Modbus PDU addresses unless a table says otherwise. Fields of stored records and radio frames are little-endian unless a table says otherwise. PDF page numbers count the cover as page 1.

## Design rules and limits

<a id="design-decisions-and-limitations"></a>

### Target

| Item | Value |
| --- | --- |
| Board | Heltec WiFi LoRa 32 V3.4, ESP32-S3FN8, 8 MB flash, no PSRAM, SX1262 for the high band |
| Build environment | `heltec_v3`, the only supported one |
| Platform | pioarduino 55.03.311 with Core 6.1.19, Arduino 3.3.11, ESP-IDF 5.5.5 |
| Libraries | RadioLib 7.8.1, ArduinoJson 7.3.1, RTClib 2.1.4, Adafruit SSD1306 2.5.13, GFX 1.11.11, BusIO 1.17.0, ModbusMaster 2.0.1 with a local patch |
| Pinned component | `espressif/esp-dl` 3.3.15, because a later version broke a clean SDK build. Check the pin when the platform changes |

| Partition | Offset | Size | Use |
| --- | --- | --- | --- |
| `nvs` | `0x9000` | `0x5000` | Settings and recovery copies |
| `otadata` | `0xE000` | `0x2000` | Application selection |
| `app0`, `app1` | `0x10000`, `0x310000` | `0x300000` each | Firmware |
| `spiffs` | `0x610000` | `0x1E0000` | LittleFS archives |
| `coredump` | `0x7F0000` | `0x10000` | Last crash |

### Pins

[HeltecBoardPins.h](../firmware/lib/FortMeter/src/HeltecBoardPins.h) is the only pin map. The firmware and the diagnostic sketch share it. The wiring is in the [manual](MANUAL.md#rev-5-wiring), the netlist in [wiring-netlist.csv](wiring-netlist.csv).

| Function | GPIO | Rule |
| --- | --- | --- |
| RS485 DI, RO, tied DE and /RE | 42, 40, 41 | GPIO41 HIGH transmits |
| DS3231 SDA, SCL | 6, 7 | `Wire`, 100 kHz, address `0x68` |
| OLED SDA, SCL, reset | 17, 18, 21 | `Wire1`, address `0x3C` |
| OLED supply (VEXT) | 36 | |
| Buzzer | 5 | Low-level triggered. Drive it HIGH in the first line of `setup()` and keep the LEDC output inverted, otherwise it sounds without a break |
| USER button | 0 | Strapping pin. Leave it released during a reset |
| Status LED | 35 | Monochrome |
| SX1262 NSS, SCK, MOSI, MISO, RESET, BUSY, DIO1 | 8, 9, 10, 11, 12, 13, 14 | DIO2 drives the RF switch, DIO3 the 1.8 V TCXO |
| Never use | 47, 48 | VDD_SPI domain. They failed the level and UART loopback on the station board |
| Reserved | 0, 3, 45, 46 and 19, 20 | Strapping pins and USB |

### Ownership

[Fig. 2](MANUAL.md#fig-architecture) shows the parts of the station, [Fig. 23](#fig-memory-cores) the tasks.

| Resource | Owner | Rule |
| --- | --- | --- |
| UART1, RS485 direction | Core 1, `meter-acquisition` | One reader at a time: power, gas, discovery or diagnostics |
| DS3231, clock choice, recording | Core 1 | Core 0 receives copies |
| Settings banks in NVS, day archives, LoRa positions | Core 1 | Core 0 sends a command |
| HTTP server, OLED, button, buzzer, LED, Wi-Fi control, SNTP | Core 0, `loopTask` | No blocking wait |
| HTTPS upload, its positions and the gas trend ring | Core 0, `iot-https-uplink` | The only HTTPS client. LittleFS therefore has two users under one lock |
| SX1262 and its SPI bus | Core 0, one task selected at boot | Never two radio stacks in one boot |

Rules between the cores:

- Exchange copies through queues. Never share a pointer to changing data. Only the meter discovery view, the diagnostic log and the UART history use a short lock.
- Never format text, allocate or send while a lock is held. Never hold the I2C or the filesystem lock while waiting for the network.
- After the start, a wait for the filesystem lock is at most 250 ms. An OLED refresh skips a busy bus.
- The task watchdog resets the station after 8 s. It also watches both idle tasks. Feed it in every long loop.
- The radio interrupt stores a flag and a time. It does no SPI, no allocation and no logging.
- Every task keeps at least 1 KiB of stack spare. `tools/check_stack.py` checks this in every build.

### Commands

The dashboard answers 202 when a command enters the queue. This is not a result. Core 1 publishes the last eight results, and the browser waits for its command ID.

| Limit | Value | Reason |
| --- | --- | --- |
| Command queue | 4 entries | One command is about 1.3 KB. A full queue answers 503 `queue_busy` |
| Age of a command | 10 s | An old command must not change a later state |
| Diagnostic inputs | 16 | Stop and Resume use their own mailbox and pass the queue |
| Diagnostic log | 8 KiB, latest text | The first diagnostic command allocates it |
| UART history | 32 events, 29 bytes each | A page returns at most 8 events |

A command also carries the mode revision. Core 1 refuses it when the mode changed after it was sent.

### Clock

[Fig. 8](MANUAL.md#fig-clock-source) shows the choice of the clock. The DS3231 stores UTC. Power records use WIB days (UTC+7), gas records use UTC days.

| Rule | Value |
| --- | --- |
| Accepted calendar | 2024-01-01 to 2099-12-31 |
| Order | Valid DS3231, then SNTP |
| Use of one SNTP answer | 72 h by monotonic time. At an assumed 40 ppm the drift is about 10 s, not measured |
| Repair of the DS3231 | Once per boot, only when the module answers but its time is invalid, only from an SNTP answer of this run that is less than 6 h old |
| Protected day | Neither a clock source nor a phone sets a day before the stored records |
| Fixed servers | `pool.ntp.org`, `time.google.com`, `time.cloudflare.com` |
| Extra server | At most 63 characters. It takes the first place and the third fixed server is left out, because the SDK holds three |
| No answer with an extra server | SNTP starts again after 15 min |
| Controlled restart | The clock is kept once, only over a software reset that takes less than 5 min |
| DS3231 does not answer | Probe again after 5 s, doubled up to 5 min. Never restart the I2C bus at run time, because `Wire.end()` can block forever |
| Change between DS3231 and SNTP, or a break without a clock | Uploads go on when the time agrees within 2 s. Otherwise the website clock is asked again and the waiting record is chosen again |
| Difference to the website | Warning above 10 s |

SNTP is not authenticated. The station compares each answer with its running clock (120 s) and with the website time (60 s). An answer that does not agree is used only when a second equal answer comes at least 50 minutes later, or 6 hours later when the running time was already confirmed. It asks again every 10 minutes until then. While the website agrees with the station, a different answer is never used. The first answer after a start must also be less than 32 days after the newest record, or be repeated. A DS3231 without a valid time is set only after the website or a second answer has confirmed the time. A false first answer after a start without a DS3231 cannot be noticed without the website. After a power cut, a crash or a watchdog reset, a station without a usable DS3231 waits for an SNTP answer. Without a clock it records nothing.

A step of the clock interrupts recording and never stores one time twice. A forward step of more than 2 s can skip one gas hour, and one of more than 5 s a power checkpoint, when it jumps over that time.

### Acquisition

| Step | Period or limit |
| --- | --- |
| Contact probe without an answer | Every 3 s, only the probe register |
| Energy and power | Every 2 s |
| Current, voltage and other optional values | Every 10 s |
| PT and CT | Every 60 s. A failure is retried after 5 s. After 120 s without success the ratio is invalid |
| Energy request and its two clock reads | Clock difference at most 2 s, group at most 2.5 s |
| Gap that breaks continuity | More than 15 s |
| Largest accepted energy increase | 100 MW times the elapsed time, plus two counter steps. At least three refused readings that agree with each other for 10 s become a new base without a difference. A reading that continues the old counter within 15 s after a fall is accepted at once, also without a difference |

### What the firmware must not do

- Write a meter register. Function 03 is the only function. No broadcast, no reset, no change of the meter setup.
- Accept a frame with a wrong CRC, ID, function or length, or strip an echo to make a frame valid.
- Show a missing value as zero, interpolate a checkpoint or fill one later.
- Apply CT or PT to a total that the meter has already scaled, or apply it twice.
- Change the meaning of a profile ID. Stored records depend on it.
- Use `LittleFS.exists()` or a failed open to decide that an archive is absent. Both allocate memory.
- Format a filesystem that holds data without the confirmation of an operator. Only a partition that reads entirely as `0xFF` is initialised at boot.
- Report a module as absent or damaged because the UART is silent. The transceiver has no presence signal.
- Send a stored password, key or credential in an HTTP answer.
- Set a LoRa node ID automatically.

Counters use `double`. A lower counter is accepted and breaks the interval, because a rollover and a reset look the same. A change of the clock source, a restart, a changed ratio, a changed source and a long gap break continuity. Completed records stay.

## Serial bus

<a id="uart-and-transceiver-state"></a>

The ESP32 is the only Modbus master. [Fig. 18](#fig-modbus-frame) shows a request and its response.

<a id="fig-modbus-frame"></a>

![Fig. 18. Modbus request and response, function 03](assets/modbus-frame.svg)

| Frame | Fields in wire order | Bytes |
| --- | --- | ---: |
| Request | ID, `03`, start address u16, words u16, CRC | 8 |
| Response | ID, `03`, byte count, register data, CRC | 5 + 2 × words |
| Exception | ID, `83`, code, CRC | 5 |

Address, count and register data are big-endian. The CRC16 (polynomial `0xA001`, start `0xFFFF`) is low byte first. ABCD means that the first register holds the high word, CDAB that it holds the low word.

[Fig. 19](#fig-rs485-timing) shows the direction control.

<a id="fig-rs485-timing"></a>

![Fig. 19. Direction control and timing of one exchange](assets/rs485-timing.svg)

| Parameter | Value |
| --- | --- |
| Default link | 9600 baud, 8N1, ID 1 |
| Response timeout | 2000 ms for power, 450 ms for gas |
| Pause between requests | 200 ms |
| Direction HIGH before the first byte | 100 µs |
| Direction HIGH after the last byte | None with ModbusMaster, 150 µs in the raw reader |
| Pause after the return to receive, ModbusMaster | 100 µs |
| Words in one request | 1 to 12 |
| Slave ID | 1 to 247 |
| Old bytes discarded before a request | At most 256 |
| Capture of one exchange | 64 bytes |

[FortTransport.h](../firmware/lib/FortMeter/src/FortTransport.h) has two readers:

| Reader | Used for | Behaviour |
| --- | --- | --- |
| ModbusMaster | Fort, Habuer, ACR, APM, gas | Refuses an echo and any extra byte |
| Raw FC03 | ADL400, Schneider | Searches a valid frame after noise, a bad candidate or an 8-byte echo. The echo alone is never data |

Automatic direction is a separate connection setting for a module that switches by itself. Its RXD goes to GPIO42 and its TXD to GPIO40. GPIO41 stays open and the firmware does not drive it. The patch of ModbusMaster adds the timeout, the cancel and the service hook. Its [source and hashes](../firmware/lib/FortMeter/third_party/ModbusMaster/provenance.json) must match the code.

| Status | Meaning |
| --- | --- |
| `0x00` | Valid response |
| `0x01` to `0x7F` | Modbus exception. It proves contact, not a register map |
| `0xE0`, `0xE1` | Wrong ID, wrong function |
| `0xE2`, `0xE3` | Timeout, wrong CRC |
| `0xE4`, `0xE5` | Cancelled, port or write error |
| `0xE6`, `0xE7` | Wrong length or echo, overflow |

UART events: 1 transmission starts, 2 transmission done, 3 first byte received, 4 reception done, 5 cancelled or partial, 6 timeout, 7 old bytes discarded, 8 write error.

### Discovery limits

Discovery sends FC03 only and never changes the meter. A finding needs two valid answers to the same request. They need not be equal, and a Modbus exception counts. An answer does not identify a manufacturer. [Fig. 16](MANUAL.md#fig-meter-discovery) shows the flow.

| Item | Limit |
| --- | --- |
| Probes in a plan | 8, each 1 to 3 words |
| Plan text | 63 characters, for example `0064:1,0047:2` with hexadecimal addresses |
| Results | 4 devices |
| Response timeout | 150 to 3000 ms, default 350 ms |
| IDs | 1 to 247, default 1 to 16. The saved ID comes first |
| Baud | At most 8 rates from 1200 to 1,000,000 |
| Frame | Parity N, E or O, one or two stop bits |

A discovery finding, a saved meter and a production profile are three separate states. A finding does not start recording.

## Meter profiles

[MeterProfiles.h](../firmware/lib/FortMeter/src/MeterProfiles.h) holds every descriptor. [Fig. 20](#fig-energy-decode) shows how registers become an accepted reading.

<a id="fig-energy-decode"></a>

![Fig. 20. From registers to an accepted reading](assets/energy-decode.svg)

| ID | Key | Recorded energy | Ratio | Status |
| ---: | --- | --- | --- | --- |
| 0 | `fort` | Secondary import | PT numerator, PT denominator, CT | Selectable |
| 1 | `adl400-legacy` | Forward | PT, CT | Retired, archive only |
| 2 | `habuer` | Meter total | None | Selectable |
| 3 | `acrel-acr` | Primary import | None | Candidate, needs a verified saved meter |
| 4 | `acrel-apm` | Primary import | None | Candidate, needs a verified saved meter |
| 5 | `acrel-adl400` | Total | PT, CT | Selectable |
| 6 | `schneider-pm5100` | Delivered only | None | Retired, archive only |
| 7 | `schneider-pm5100-dr` | Delivered + Received | None | Selectable |

ID 255 means unknown and 254 marks gas frames in the UART history. Never reuse an ID for another map or scale. A different map gets its own ID, descriptor and tests. IDs 1 and 6 stay because old records carry them. A saved configuration with ID 1 or 6 loads as ID 5 or 7 and loses its link to the saved meter, because that link verified another counter. Old records keep their ID, and no difference is built across two IDs.

### Conversion and acceptance

```text
secondary counter:  kWh = raw × scale × PT numerator / PT denominator × CT
meter total:        kWh = raw × scale
example ADL400:     123456 × 0.01 × 2 / 1 × 40 = 98764.8 kWh
example Habuer:     words 0001 E240 = 123456, × 0.1 = 12345.6 kWh
```

| Rule | Value |
| --- | --- |
| Ratios | 1 to 9999 each. An invalid ratio stops the primary value and recording. The secondary value stays visible |
| Float32 energy | Finite, sign bit clear |
| Required power factor | −1.05 to 1.05 |
| Required frequency | 40 to 70 Hz. This is a check of the firmware, not a limit of the meter |
| Required group | ACR, APM and Habuer accept power factor, frequency, active and reactive energy only together |
| Other profiles | Only energy is required |
| Optional values | An error gives an empty value and never stops energy |

`readingQuality` reports the bits 1 power factor, 2 frequency, 4 active energy, 8 reactive energy in `required`, `transportFailed` and `invalid`. Reactive energy is a live value. It is not stored.

A valid CRC proves the exchange, not the register, unit or word order. Compare at least two different non-zero readings with the matching display page of the meter before you trust a profile.

### Fort

Terminals 58/A and 59/B (PDF pages 7 and 9). Terminal 70/COM belongs to the switch inputs and is not an RS485 ground. The manual asks for a shielded twisted pair (page 18). Highest baud in a search: 38400.

| Value | PDU dec | PDU hex | Words | Type and scale | PDF page |
| --- | ---: | --- | ---: | --- | ---: |
| PT numerator, PT denominator, CT | 44 to 46 | `0x002C` to `0x002E` | 3 | U16 | 27 |
| Voltage A | 66 | `0x0042` | 2 | U32 ABCD × 0.0001 V | 28 |
| Current A, probe | 88 | `0x0058` | 2 | U32 ABCD × 0.0001 A | 26, 29 |
| Total active power | 106 | `0x006A` | 2 | I32 ABCD × 0.0001 kW | 29 |
| Frequency | 128 | `0x0080` | 1 | U16 × 0.01 Hz | 30 |
| Import energy, secondary | 130 | `0x0082` | 2 | U32 ABCD × 0.001 kWh | 30 |
| Import energy, primary, diagnostic only | 138 | `0x008A` | 2 | Float32, word order not verified | 30 |

Page 30 prints length 3 for the energy, which uses two addresses. The firmware reads two words. The response CRC printed on page 26 is wrong. The primary Float32 never replaces the counter when a ratio fails.

### Acrel ADL400

Terminals 21/A1 and 22/B1 (PDF page 9). Terminals 17 and 18 are pulse outputs. Highest baud in a search: 19200. The ID, baud and parity depend on the installation.

| Value | PDU dec | PDU hex | Words | Type and scale | PDF page |
| --- | ---: | --- | ---: | --- | ---: |
| Total active energy, probe | 0 | `0x0000` | 2 | U32 ABCD × 0.01 kWh × PT × CT | 16 |
| PT | 141 | `0x008D` | 1 | U16 | 18 |
| CT | 142 | `0x008E` | 1 | U16 | 18 |
| Voltage A | 21248 | `0x5300` | 2 | Float32 ABCD, V | 22 |
| Current A | 21260 | `0x530C` | 2 | Float32 ABCD, A | 22 |
| Total active power | 106 | `0x006A` | 1 | I16 × 0.001 kW | 17 |
| Power factor | 21296 | `0x5330` | 2 | Float32 ABCD | 23 |
| Frequency | 21298 | `0x5332` | 2 | Float32 ABCD, Hz | 23 |

Rules:

- Read PT and CT with two separate requests. Some meters refuse the combined request.
- Do not make current at `0x0064` a condition for energy.
- Do not add an offset to match the display. With PT 1 and CT 80 one counter step is 0.8 kWh, so the display can differ by less than one step.
- Offer one ADL400 profile only. The key is `acrel-adl400`.

The energy source comes from the [sketch of the owner](references/adl400-energy-field-reference.ino.txt). The manual omits the unit of active energy on page 16. The T1.4 manual of the manufacturer ([Sources](#sources)) states 0.01 kWh with PT × CT. Page 17 prints kWh beside active power. The scale of 0.001 kW is not compared with a display. The profile does not claim to fit every ADL400, MID, ADL400-D or ADL400W version.

Registers for diagnostics, and the map of the retired ID 1:

| Value | PDU hex | Words | Type and scale | Use |
| --- | --- | ---: | --- | --- |
| Forward energy | `0x000A` | 2 | U32 × 0.01 kWh | Energy of ID 1, comparison |
| Reverse energy | `0x0014` | 2 | U32 × 0.01 kWh | Comparison. Do not assume zero |
| Reactive energy | `0x001E` | 2 | U32 × 0.01 kvarh | Comparison |
| Voltage, current, frequency | `0x0061`, `0x0064`, `0x0077` | 1 | U16 × 0.1 V, 0.01 A, 0.01 Hz | ID 1 |
| Active power | `0x016A` | 2 | I32 × 0.0001 kW | ID 1 |
| Active, reactive, apparent power | `0x5318`, `0x5320`, `0x5328` | 2 | Float32, unit not verified | Raw comparison only |

### Habuer

The map comes from a [working sketch](references/habuer-field-reference.ino.txt). There is no manual and no exact model name. Use the A and B labels on the meter. No terminal numbers are known. The sketch uses ID 1, 9600 baud, 8N1. Higher rates in a search (up to 38400) say nothing about the meter.

| Order | Value | PDU dec | PDU hex | Words | Type and scale |
| ---: | --- | ---: | --- | ---: | --- |
| 1 | Power factor, probe | 48 | `0x0030` | 2 | Float32 ABCD |
| 2 | Frequency | 50 | `0x0032` | 2 | Float32 ABCD, Hz |
| 3 | Total active energy | 52 | `0x0034` | 2 | U32 ABCD × 0.1 kWh |
| 4 | Total reactive energy | 53 | `0x0035` | 2 | U32 ABCD × 0.1 kvarh |

Send four separate requests. The addresses `0x0034` and `0x0035` overlap in the working sketch. Never merge them into one read. Current, voltage and power have no known register and stay empty. The energy is a meter total, so no CT or PT applies.

### Acrel ACR and APM

Both profiles are candidates. No energy is accepted until a saved meter with checked address, unit, word order and conversion is active. A direct edit of the connection removes that binding. Neither map uses CT or PT, because the registers are primary values. The highest baud of both manuals is 38400. Both recommend a resistor of 120 Ω to 10 kΩ between A and B at the last meter.

**ACR10R-DxxTE, ID 3.** The manual asks for a shielded cable with A, B and COM2 (PDF page 12). COM2 must not go to earth. The energy table on PDF page 15 names no unit and no word order. ABCD and kWh are assumptions.

| Value | PDU dec | PDU hex | Words | Type and scale | PDF page |
| --- | ---: | --- | ---: | --- | ---: |
| Current, probe | 100 | `0x0064` | 1 | U16 × 0.01 A | 14 |
| Voltage | 97 | `0x0061` | 1 | U16 × 0.1 V | 14 |
| Active power | 103 | `0x0067` | 1 | I16 × 0.001 kW | 14 |
| Power factor | 115 | `0x0073` | 1 | U16 × 0.01 | 15 |
| Frequency | 119 | `0x0077` | 1 | U16 × 0.01 Hz | 15 |
| Import energy | 71 | `0x0047` | 2 | Float32 ABCD, assumed kWh | 15 |
| Reactive energy | 75 | `0x004B` | 2 | Float32 ABCD, assumed kvarh | 15 |

**APM800, APM801, APM810, ID 4.** Terminals 21/A1 and 22/B1, cable shield to earth (PDF pages 7 and 9). The manual uses decimal PDU addresses. Do not subtract one.

| Value | PDU dec | PDU hex | Words | Type and scale | PDF page |
| --- | ---: | --- | ---: | --- | ---: |
| Frequency, probe | 252 | `0x00FC` | 1 | I16 × 0.01 Hz | 55 |
| Current | 1100 | `0x044C` | 2 | I32 ABCD × 0.001 A | 55 |
| Voltage | 1120 | `0x0460` | 2 | I32 ABCD × 0.1 V | 56 |
| Active power | 1156 | `0x0484` | 2 | Float32 ABCD × 0.00001 kW | 56 |
| Power factor | 1183 | `0x049F` | 1 | I16 × 0.001 | 57 |
| Import energy | 3000 | `0x0BB8` | 2 | Float32 ABCD, Wh × 0.001 = kWh | 63 |
| Reactive energy, inductive | 3004 | `0x0BBC` | 2 | Float32 ABCD, varh × 0.001 = kvarh | 63 |

The table on page 63 gives import energy at 3000. The example on page 74 uses 3050 (`0x0BEA`). The firmware follows the table and never switches by itself. If only 3050 matches the display, do not verify the binding.

Further registers for a raw read in diagnostics:

| Meter | Value | PDU | Words, type, scale | PDF page |
| --- | --- | --- | --- | ---: |
| ACR | Export energy, capacitive energy | `0x0049`, `0x004D` | 2, Float32, unit and order not verified | 15 |
| ACR | Reactive power, apparent power | `0x006B`, `0x006F` | 1, I16 × 0.001 kvar, U16 × 0.001 kVA | 15 |
| APM | Export energy, capacitive energy | 3002, 3006 | 2, Float32 × 0.001 kWh, kvarh | 63 |
| APM | Reactive power, primary | 1164 | 2, Float32 × 0.00001 kvar | 56 |
| APM | Secondary voltage, current, power factor | 243, 249, 280 | 1, I16 × 0.1 V, 0.001 A, 0.001 | 54, 55 |
| APM | Secondary active, reactive power | 259, 267 | 2, I32 × 0.01 W, 0.01 var | 55 |
| APM | Secondary import, export energy | 300, 302 | 2, I32 Wh, not for recording | 55 |
| APM | Secondary reactive energy in, out | 304, 306 | 2, I32, the printed unit is doubtful | 55 |

### Schneider PM5100

The tested meter is a PM5110 with ID 1, 19200 baud, 8E1. Use the plus and minus labels of the meter. No document of this project says which of them is A. Its workbook counts registers from 1, so the PDU address is one lower. [pm5100-registers.json](references/pm5100-registers.json) holds the extract. Highest baud in a search: 38400.

| Value | Register | PDU dec | PDU hex | Type | Unit |
| --- | ---: | ---: | --- | --- | --- |
| Active energy Delivered + Received, probe, ID 7 | 2704 | 2703 | `0x0A8F` | Float32 ABCD | kWh |
| Active energy Delivered, ID 6 | 2700 | 2699 | `0x0A8B` | Float32 ABCD | kWh |
| Reactive energy Delivered | 2708 | 2707 | `0x0A93` | Float32 ABCD | kvarh |
| Current A | 3000 | 2999 | `0x0BB7` | Float32 ABCD | A |
| Voltage A to neutral | 3028 | 3027 | `0x0BD3` | Float32 ABCD | V |
| Total active power | 3060 | 3059 | `0x0BF3` | Float32 ABCD | kW |
| Power factor | 3084 | 3083 | `0x0C0B` | Four-quadrant Float32 | |
| Frequency | 3110 | 3109 | `0x0C25` | Float32 ABCD | Hz |

Rules:

- CT and VT are already applied. Never multiply again.
- Power factor: above 1 use `2 − raw`, below −1 use `−2 − raw`. Refuse a magnitude above 2.
- The Delivered and the Delivered + Received counters are two different totals. Their difference is not a consumption.
- Register 3212 (PDU 3211) holds the energy as INT64 in Wh. It needs four registers. Do not cut it into the 32-bit slot of a checkpoint.
- Near 400,000 kWh one Float32 step is 0.03125 kWh. More decimals show no more detail.
- The website key is `schneider-pm5100-dr`. Do not send these records under the older key.

## Gas flow meter

<a id="gas-flow-meter-register-map"></a>

One FC03 request reads 12 words from address 0. Every field is a Float32 with the low word first (CDAB). The [decoder](../firmware/include/flow_meter.h) checks ID, function, length and CRC first. The profile key is `gas-turbine`.

| PDU | Field | Unit | Rule |
| ---: | --- | --- | --- |
| 0 | Temperature | °C | Signed |
| 2 | Pressure | kPa | Negative is not available |
| 4 | Actual flow | m³/h | Negative is not available |
| 6 | Standard flow | Nm³/h | Negative is not available |
| 8 | Total, high part | 100 Nm³ | Integer, 0 to 10,000,000 |
| 10 | Total, low part | Nm³ | 0 or more, below 100 |

The total is `high × 100 + low`. Standard conditions are 20 °C (293.15 K) and 101.325 kPa. Set the pressure type and, for LPG, density and compressibility at the meter. A frame with a valid total counts even when another value is not available. A missing value stays empty in the dashboard, starts no alarm and is left out of the upload.

### Sampling and alarms

| Item | Default | Limit |
| --- | --- | --- |
| Slave ID | 1 | 1 to 247 |
| Serial | 9600, 8N1 | 1200, 2400, 4800 or 9600, always 8N1 |
| Poll interval | 1 s | 1 to 60 s |
| Response timeout | 450 ms | Fixed |
| After 3 failures | At least 5 s between attempts | Fixed |
| Age of a fresh sample | Below 3.5 s | Fixed |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 |
| Rollover of the total | 100,000,000 Nm³ | 1 to 1,000,000,000 |
| Alarm mask | 0, all off | Bit 0 pressure low, 1 pressure high, 2 standard flow high, 3 link lost |
| Debounce | 3 samples | 1 to 30, for start and end |
| Link lost after | 10 s | 3.5 s to 1 h |
| Pressure limits, low and high | 0 and 50,000 kPa | 0 to 50,000 kPa |
| Flow limit | 50 Nm³/h | 0 to 10,000,000 |
| Hysteresis | 0 | 0 or more. Low pressure: at most 50,000 minus the limit. High alarms: at most the limit |

Threshold alarms count samples, not time. Only a fresh sample counts.

### Mode at start

[Fig. 5](MANUAL.md#fig-boot-flow) shows the start. A saved mode always wins. Damaged saved settings stop reading until an operator saves a mode. Without a saved mode the station uses power mode. When its website card is a gas card, it uses gas mode with slave 1 and 9600 baud. It does not save that choice. When the saved mode differs from the card, the station sends heartbeats and no readings.

### Hourly records

[Fig. 9](MANUAL.md#fig-gas-records) shows the way of a record. A record holds the total at a full UTC hour.

| Rule | Value |
| --- | --- |
| Request | Starts at the hour or later, never before |
| Capture | At most 2 s after the request and 5 s after the hour |
| Retry in this window | 500 ms |
| Retention | 62 days, one file for each UTC day |
| History on the page | 48 hours |
| Waiting for flash | At most 6 hours in RAM, retried every 2 s, also after a change to power mode |
| Given up | After 30 attempts in which two valid copies of the day file disagree. A seventh waiting hour pushes out the oldest. A flash or memory error is retried without a limit |
| Clock ahead | An hour ahead of the clock, or not later than the last stored hour, is refused |
| Restart by the station or the page | Held from 75 s before to 20 s after each hour, and at most 10 min for a waiting hour. The same times hold around a power point |
| Upload of stored hours and trend points | Held from 15 s before to 20 s after each hour. Heartbeats, the newest trend point and live samples go on |

Consumption is the difference of two consecutive hours. A lower total counts as a rollover only when the old value is above 90 % and the next below 10 % of the rollover value. A missed hour stays empty.

### Five-minute trend

A trend point is the first fresh valid sample in the first 120 s of a five-minute UTC slot. The station stores it before the upload, whatever the state of the network. The website gets it over HTTPS only. The ring holds 14 days. A point older than 14 days is never sent.

## Record formats

CRC means CRC16 with polynomial `0xA001` and start `0xFFFF` over all bytes before it, unless a table says otherwise. Offsets are decimal and stand in parentheses. [Fig. 14](MANUAL.md#fig-storage-pipeline) shows the write path, [Fig. 15](MANUAL.md#fig-power-recovery) the recovery.

### Power day

[checkpoint_log.h](../firmware/include/checkpoint_log.h) encodes one WIB day with ten points at 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 and 19:00. [Fig. 7](MANUAL.md#fig-checkpoint-schedule) shows them. Schema 3 has 446 bytes. Schemas 1 and 2 have 426 bytes and stay readable.

| Offset | Type | Header field |
| ---: | --- | --- |
| 0 | 4 bytes | `CPT1` |
| 4 | u16 | Schema |
| 6 | u16 | Number of points, 10 |
| 8 | u32 | WIB day number |
| 12 | u32 | Revision |
| 16 | u32 | Generation |
| 20 | u32 | Schedule mark `0x06001900` |
| 24 | 10 rows | 42 bytes each in schema 3, 40 bytes in schemas 1 and 2 |
| last 2 | u16 | CRC |

| Offset in row | Type | Field |
| ---: | --- | --- |
| 0 | u8 | 0 waiting, 1 recorded, 2 missed |
| 1 | u8 | Slave ID |
| 2 | u8 | Parity as ASCII N, E or O |
| 3 | u8 | Direction, 0 or 1 |
| 4 | u32 | UTC of the request |
| 8 | u32 | UTC of the capture |
| 12 | u32 | Raw counter. For Float32 the unchanged IEEE 754 bits |
| 16 | u32 | Baud |
| 20, 22, 24 | u16 | PT numerator, PT denominator, CT |
| 26 | f64 | Energy in kWh |
| 34 | u32 | Generation of the row |
| 38 | u8 | Profile ID. Schema 1 requires 0 and means Fort |
| 39 | u8 | 0 |
| 40 | u16 | ID of the saved meter, schema 3 only |

Bytes after the state of a waiting or missed row are zero. A request starts at the target or later. The capture is at most 2 s after the request and 5 s after the target. The first valid reading wins and never changes. The energy must match the raw value and the ratios within `16 × DBL_EPSILON × max(1, expected)`. A difference needs two neighbouring points of one shift, one source and one generation, without a decrease. Polling becomes urgent 2 s before a point, and a failed read in the window is repeated after 250 ms. Uploads pause from 15 s before to 20 s after a point.

The day also exists in NVS. The day before is protected in a second NVS slot until its file is stored. When both slots are in use, the change of day waits.

The older CSV files `/d<day>.csv` hold nine half-hour windows that start at 06:00, 06:30, 07:00, 07:30, 08:00, 08:30, 16:30, 17:00 and 17:30 WIB. They are a separate estimate that interpolates between neighbouring samples. They never change a checkpoint.

### Gas day

[flow_hourly.h](../firmware/include/flow_hourly.h) encodes one UTC day in 778 bytes: `GHR1` (0), u32 UTC day (4), 24 rows of 32 bytes (8), CRC (776). A missing hour has 32 zero bytes.

| Offset in row | Type | Field |
| ---: | --- | --- |
| 0, 4 | u32 | UTC of the request, UTC of the capture |
| 8 | f64 | Total, Nm³ |
| 16, 20 | f32 | Temperature °C, pressure kPa |
| 24, 28 | f32 | Actual flow m³/h, standard flow Nm³/h |

### Gas trend file

[gas_trend_store.h](../firmware/include/gas_trend_store.h) appends to one file for each UTC day.

| Part | Offset | Type | Field |
| --- | ---: | --- | --- |
| Header, 16 bytes | 0 | 4 bytes | `GTR1` |
| | 4 | u32 | UTC day |
| | 8 | u32 | Fingerprint of the website registration |
| | 12 | u16 | 0 |
| | 14 | u16 | CRC of bytes 0 to 13 |
| Record, 32 bytes | 0 | u8 | `C` captured, `A` accepted, `R` refused |
| | 1 | u8 | Seconds from slot to capture |
| | 2 | u32 | UTC of the slot |
| | 6 | f64 | Total, Nm³ |
| | 14, 18, 22, 26 | f32 | Temperature, pressure, actual flow, standard flow |
| | 30 | u16 | CRC of bytes 0 to 29 |

`A` and `R` records keep byte 1 and bytes 6 to 29 zero. The station writes them only after an answer of the website. A record with a wrong CRC is ignored. A record that a power cut shortened is padded at the next append. A file has room for 288 captures, 288 answers and 24 padded records, together 19,216 bytes. A changed registration does not hide points that wait. A file with a damaged header becomes `/gt.bad`. When `/gt.bad` exists already, the damaged file is deleted. A file that flash does not return stays in place, and the other days go on.

### Positions and lists of the upload

| Record | Bytes | Layout |
| --- | ---: | --- |
| HTTPS position | 20 | `IACK`, u8 version 1 (4), u8 slot or hour (5), u32 day (6), u32 sequence (10), u32 FNV-1a of the registration (14), CRC (18) |
| Refused records | 124 | `IREF`, u8 version 1 (4), u8 count (5), u32 sequence (6), 16 entries of 7 bytes (10), CRC (122). Entry: u32 day, u8 slot, u16 HTTP status |
| LoRa position | 24 | `LACK`, u8 version 1 (4), u8 stream 1 power or 3 gas (5), u8 slot 0 to 9 or hour 0 to 23 (6), 0 (7), u32 day (8), u32 sequence (12), u32 credential identity (16), 0 (20), CRC (22) |

Each has two files that the station writes in turn. The highest valid sequence wins. Rules:

- The HTTPS position counts whatever registration wrote it. A changed card does not receive again what HTTPS delivered. It can receive records that went over LoRa, because this position does not know them.
- A LoRa position of another credential is ignored. LoRa starts after the later of the LoRa and the HTTPS position.
- HTTPS never uses the LoRa position, because such a record may have reached only the Gateway.
- Without any valid position the upload starts with the oldest kept record.
- Write the list of refused records before the position. A power cut between the two repeats a record and loses none.
- A list that cannot be read holds a refused record. Accepted records go on.

### Files

| File | Content | Kept |
| --- | --- | --- |
| `/c<day>.bin`, `.bak` | Power day | 31 days, leftovers longer |
| `/d<day>.csv`, `.bak` | Older windows | 31 days, leftovers longer |
| `/gh<day mod 62>.bin`, `.bak` | Gas day | 62 days |
| `/gt<day mod 14>.bin` | Gas trend | 14 days |
| `/capture.pending`, `/pending.csv`, `/gas-hour.pending` | Staging copies | Until promoted |
| `/iot_ack_a.bin`, `_b` and `/iot_gas_ack_a.bin`, `_b` | HTTPS positions | |
| `/iot_refused_a.bin`, `_b` and `/iot_gas_refused_a.bin`, `_b` | Refused records | |
| `/alora_ack_power_a.bin`, `_b` and `/alora_ack_gas_a.bin`, `_b` | LoRa positions | |
| `*.bad`, `*.bad2` to `*.bad9`, `/gt.bad` | Damaged files | The latest replaces `.bad9`. `/gt.bad` keeps the first |
| `/q*` | Files that a clock repair set aside: empty future days, and the older windows of the repaired day, which can hold real values | Not removed |
| `/wifi-ca-<hash>.pem` | Private CA for the Enterprise login, at most 8 files | Not in the budget below |

A change of day removes the file of 31 days before. A day without a record leaves that file behind. When more than 62 days of one kind are in flash, the station also removes the oldest one, at most one for each recorded day and each start, and only when it is older than 31 days. So there are never fewer than 62 of them after a clean-up, also when the clock is wrong. `/q*` and `.bad` files are not touched.

<a id="storage-budget"></a>

**Storage budget, calculated by a host test.** The partition has 480 blocks of 4,096 bytes. Files up to 512 bytes lie inside the directory blocks.

| Content | Blocks |
| --- | ---: |
| Power CSV, 62 days with leftovers × 1,080 bytes | 62 |
| Gas days, 62 × 778 bytes | 62 |
| Staging copies | 3 |
| Damaged copies, only after a fault | 18 |
| Directory blocks | 86 |
| Superblock and copy reserve | 6 |
| Trend ring, 14 × 19,216 bytes, 5 blocks each | 70 |
| Damaged trend file | 5 |
| **Worst case** | **312 (65.0 %)** |
| **Free** | **168 (35.0 %)** |

### Reading and writing archives

Every read has one of four results. [archive_file.h](../firmware/include/archive_file.h) decides.

| Result | Meaning | Action |
| --- | --- | --- |
| Absent | The file status says so | Next day |
| Valid | Content and CRC agree | Use it |
| Invalid | Read twice and wrong both times, or a confirmed flash fault | Set the file aside, or skip the day after 4 scans |
| Unreadable | Any other error, for example low memory | Try again without a limit |

A flash fault is `EIO`, `EBADMSG` or a short read in 5 attempts over at least 60 s without a good read. It does not count while the largest free block is below 4,096 bytes, because LittleFS reports missing memory as `EIO` too. Only Invalid may skip a day, refuse an hour, start an empty day or rename a file.

A write goes to a staging file, is read back and then replaces the old file. The old file waits as `.bak` and is removed when the new one reads back correctly. A `.bak` that stays shows an interrupted change. A valid staging copy is kept after a power cut. It never replaces a later archive or a different recorded point. When a staging file and the day file of one power day disagree, the readings of the day file win, the other points are added, a reading wins over a missed point, and the old staging file becomes a `.bad` file. NVS writes are read back and compared.

### Settings in NVS

Most banks use the envelope of [settings_bank.h](../firmware/include/settings_bank.h): `SBK1` (0), u8 version 1 (4), 0 (5), u16 payload size (6), u32 generation (8), payload (12), CRC. It adds 14 bytes. Two keys are written in turn and the highest valid generation wins. An older single record is read only when no bank exists. When banks exist and none is valid, the station does not fall back to an older record.

| Namespace and key | Payload bytes | Content |
| --- | ---: | --- |
| `fort` `config_a`, `config_b` | 16 | Meter connection |
| `fort` `source2_a`, `source2_b` | 49 | Meter mode and gas settings |
| `fort` `source_a`, `source_b` | 6 | Older gas settings: u8 version, u8 mode, u32 gauge |
| `fort` `wifi_a`, `wifi_b` | 779 | Network |
| `fort` `meters_a`, `meters_b` | 2818, own format | Saved meters |
| `fort` `meter_seq` | 6 | u16 next ID, its complement, CRC. Written before a bank, so an ID is never used twice |
| `fort` `lora_a`, `lora_b` | 80, own format | LoRa wire v1 |
| `fort` `lstk_a`, `lstk_b` | 16, own format | Selected LoRa stack |
| `fort` `captures`, `capture_prev` | 446 | Power day and protected day before |
| `fort` `day` | variable | Older windows of the current day |
| `fort` `wp` and 13 hex digits | 263 | Pinned login server of one network |
| `fort` `boot_hist` | 24 | Boot history |
| `fort` `display`, `led` | 8, 12 | Display and LED |
| `fort` `ntp_server` | up to 63 characters | Extra time server |
| `iotsite` `rec` | variable | Website address and private root CA set over USB |
| `alora_sec` `client4`, `floor4` | 177, 26 | Adaptive-LoRa credential and session floor |
| `alora_air` `ledger` | 342 | Airtime history |

| Record | Layout |
| --- | --- |
| Meter connection | u32 mark `0x46525434` (0), u32 baud (4), u8 slave (8), parity (9), direction (10), profile (11), u16 saved meter ID (12), CRC (14) |
| Gas settings, version 2 | u8 version (0), u8 mode 0 power or 1 gas (1), u32 gauge (2), u8 slave (6), u32 baud (7), u32 poll ms (11), u32 rollover (15), u8 alarm mask (19), u8 debounce (20), u32 link-lost ms (21), then f32 limit and hysteresis for low pressure (25, 29), high pressure (33, 37), high flow (41, 45) |
| Network, `FW` | u8 schema 3, or 4 with certificate pinning (2), u8 mode (3), SSID 33 (4), password 65 (37), access point IPv4 in network order (102), u8 login type (106), identity 128 (107), user name 128 (235), login password 128 (363), server name 254 (491), CA hash 32 (745), CRC (777) |
| Pinned login server, `FP`, 263 bytes | u8 version 1 (2), 0 (3), SSID 33 (4), SHA-256 32 (37), common name 64 (69), issuer 128 (133), CRC (261) |
| Saved meters | u32 mark `0x3147524D` (0), u16 schema 1 (4), u8 count up to 4 (6), 0 (7), u16 next ID (8), u32 generation (12), 4 entries of 700 bytes (16), CRC (2816) |
| Saved meter entry | u16 ID (0), u8 profile (2), u8 verified (3), name 32 (4), model 40 (36), notes 64 (76), evidence 560 (140) |
| Boot history | u8 schema 1 (0), u32 boots (1), u8 count (5), 8 pairs of reset reason and dump flag (6), CRC (22) |
| Display | `OS`, u8 version 2 (2), u8 flags (3), u16 idle time 0 or 10 to 3600 s (4), CRC (6) |
| Website, `SITE` | u8 version 1 (4), u16 URL length (5), u16 CA length (7), URL (9), CA in PEM, CRC. The CA has one to three certificates, each of them a CA |

**Reading.** A read of NVS has three results ([nvs_guard.h](../firmware/include/nvs_guard.h)): value, absent, unreadable. After one failed flash read the library drops the whole page until the next start, and every key of it looks absent. So "absent" counts only while the statistics of NVS answer. The start reads every record once. When something stays unreadable, nothing is written to NVS, the error is `settings_unreadable`, and the station starts again after 10 s. The pause doubles up to 640 s.

**Room.** NVS has 504 usable entries of 32 bytes. A record takes 2 entries and one for each 32 bytes: 16 for a power day, 27 for a network bank, 91 for a bank of saved meters, 75 for a root CA of 2,048 bytes, 11 for each pinned login server. The SDK can destroy the old value when a write does not fit. So a write that does not fit is refused first, and a record over 500 bytes must leave 40 entries free for the checkpoints. Below 40 free entries the serial log warns at the start and each minute. `/api/system` shows `nvsReadable`, `nvsUsed` and `nvsFree`.

**Old keys.** `config`, `wifi`, `source_a` and `source_b` of older versions are removed one by one when their new bank was read back, and leftovers of the Wi-Fi library (`nvs.net80211`, up to 143 entries) with them. The first start only sets the mark `old_keys`, a later start removes. Versions before the two banks then find no settings.

NVS is not encrypted. Whoever holds the board can read the passwords and keys. Network records of 104 and 108 bytes from older firmware remain readable.

### Kept in RAM over a software restart

| Record | Use |
| --- | --- |
| NTP clock, 24 bytes: `NTPC`, u32 UTC, u16 ms, u32 age, u64 RTC timer in µs, CRC | Used once |
| Transport and back-off, mark `0x58505433` | Continues the change between Wi-Fi and LoRa |
| Last run, 25 bytes with CRC | Uptime, heap values, access point clients and last page before a crash |

### Test vectors

[lora-v1-vector.json](lora-v1-vector.json) holds a HELLO of wire v1 with a public test key. Never use that key. [lora-app-payload-v1-vectors.json](lora-app-payload-v1-vectors.json) holds payloads with their bytes and the JSON for the website.

## Wi-Fi and HTTP

### Connection

[Fig. 10](MANUAL.md#fig-network-states) shows the states. Core 0 owns the driver, core 1 stores the credentials. The driver itself stores nothing.

| Limit | Value |
| --- | --- |
| Preparation, DHCP | 5 s, 15 s |
| Whole attempt | 30 s, enterprise login 60 s |
| Next attempt | After 30 s, enterprise 60 s, doubled up to three times, plus a random time of at most 10 s. Never more than 300 s. After a refused certificate 300 s, and not while the OLED asks for an approval |
| Changed settings | Applied 8 s after the save, so that the browser gets its answer |
| Access point in client mode | Off 15 s after an address is received, on again after the link is lost |
| Access point address | Saved address, by default 192.168.4.1. It moves to 192.168.5.1, 10.42.0.1 or 172.23.42.1 when the client network overlaps |
| Network search | 3 attempts, 12 s for one search, 20 s in total, 16 strongest networks |

Only an address event of the current attempt confirms a connection. The search uses internals of Arduino 3.3.11. Review it when the framework changes.

### Enterprise login

[Fig. 11](MANUAL.md#fig-enterprise-wifi) shows the check of the server. The firmware supports PEAP with MSCHAPv2 only.

- The public certificate bundle of the SDK is the default. A private CA file has at most 4,096 bytes and is stored under its hash.
- Certificate dates are always checked. Without a DS3231 or SNTP time the check uses the build date of the firmware. Records never use that date. There is no switch that turns the check off.
- A login starts only with 40,960 bytes of free heap and a largest block of 18,432 bytes. Otherwise it waits with `enterprise_heap_wait` and does not contact the login server.
- Pinning by fingerprint is a choice for one saved SSID, set through the protected access point. A certificate that is not the stored one stops the login before the inner authentication, also when nothing is stored yet. Without a stored one, the certificate must also pass the date, key usage and name checks before it can be approved.
- The approval names the exact fingerprint through the access point and needs a short press of USER within 60 seconds ([press_approval.h](../firmware/include/press_approval.h)). The OLED shows the first 16 digits. A press counts when it began at least 2 seconds after the first paint of the question. A long press, the end of the time, a new connection attempt, changed settings and a restart refuse. The station then stores the SHA-256 and starts a new login.
- After a refused certificate the next attempt starts 300 s later (`peerRetryDue` in [enterprise_peer.h](../firmware/include/enterprise_peer.h)). It waits for an open question on the OLED. The refused server got the outer identity, but not the password. An attempt in which the stored certificate was accepted does not count as refused.
- Driver reasons 23 and 202 stop further attempts, so that a wrong password does not lock the account.
- The check uses an internal hook of ESP-IDF 5.5.5. Review it again when the SDK changes.

### Local web server

The server handles one request at a time. The [manual](MANUAL.md#integration-map) lists the routes.

| Limit | Value | Reason |
| --- | --- | --- |
| Header, body | 2,048 and 18,688 bytes | Bounded memory |
| Fields in one request | 32 | The web server allocates an entry for each field before the token is checked |
| Receive a request | 5 s | A slow client must not stop the screen and Wi-Fi |
| Idle connection | 250 ms when another client waits | Browsers open spare connections |
| Send a response | 5 s, in pieces of 2,872 bytes | Two TCP segments. Pieces of 512 bytes need about three times the memory |
| Free block before parsing | 4,096 bytes | The Arduino server stops the firmware when an allocation fails |
| Browser deadline | 8 s for each request | |

Rules for a route:

1. Copy every character array into JSON with `fort::jsonText()`. ArduinoJson 7 stores only the pointer of a `const char[N]`, and the text can be gone when the answer is sent.
2. Check the largest free block after the document is built. Close the connection below 4 KB.
3. Send `/api/status` in chunks, large arrays one element at a time.
4. Require the session token for a change. New enterprise logins, certificate approval and the crash dump also need the protected access point. Its password is published, so the approval of a certificate and the download of the crash dump also need a press of USER. One question is open at a time, and the dump goes only to the address that asked.
5. Every `/api` route needs an IPv4 address in the `Host` header. Another value, or none, gets 403 `address_required`. Otherwise a website could point its own name to the station and read the token and the readings. `tools/check_docs.py` checks each handler.
6. Pages carry `X-Frame-Options: DENY`. Another site cannot show the dashboard in a frame and lead a click to it.

### SDK settings

These values in `custom_sdkconfig` belong together. Measure on a board after a change.

| Setting | Value | Reason |
| --- | --- | --- |
| Dynamic Wi-Fi receive buffers | 12 | Memory. Arduino sets 32 at run time, so the firmware initialises the driver first |
| A-MPDU receive and transmit | Off | Memory |
| TCP send buffer | 2,872 bytes | Memory of each connection |
| TLS records | 16 KB in, 4 KB out | Symmetric 16 KB buffers made every handshake fail |
| Dynamic TLS buffers | On, with DTLS off | The certificate check ran out of memory without them. ESP-IDF ignores the option while DTLS is on |
| IP forwarding and NAT | Off | The access point has a published password. A device on it reaches the station and not the client network behind it |

Arduino does not take over the `--wrap` options of ESP-IDF. `tools/pio_tls_wrap.py` adds them. After an SDK change check that the ELF contains `__wrap_mbedtls_ssl_setup`.

### HTTPS upload

[Fig. 12](MANUAL.md#fig-iot-uplink) shows the order. The manual explains the address and the certificate under [private website](MANUAL.md#private-website-endpoint), and [WEBSITE_CONTRACT_V0_2_0.md](engineering/WEBSITE_CONTRACT_V0_2_0.md) binds the website, Client and Gateway. A body has at most 768 bytes, an answer 512 bytes. Redirects are not followed. The network timeout is 6 s.

| Record | Period | Event ID |
| --- | --- | --- |
| Heartbeat, power | 60 s | |
| Heartbeat, gas | 15 s, the website can set 10 to 60 s. At least 45 s while the website accepts live samples, because their answers renew the live request too | |
| Power reading | 10 min, or on a request that is at most 120 s old | `live_<boot>_<sequence>` |
| Power checkpoint | When stored, up to 30 days back | `cp_<day>_<slot>` |
| Gas live sample | 2 s while somebody watches, the website can set 1 to 10 s | |
| Gas hour | When stored, up to 62 days back | `gas_YYYYMMDDTHHZ` |
| Gas trend | 5 min, up to 14 days back | `gast_YYYYMMDDTHHMMZ` |

| Answer or state | What the station does |
| --- | --- |
| Accepted or already known | Moves the position |
| No answer, 5xx, 429 | Waits 5 s, doubled up to 300 s. `Retry-After` counts up to 900 s. Heartbeats, stored records, trend points and live values wait separately, a live gas sample at most 15 s of its own accord. A 429 holds all of them |
| Accepted, but flash does not save the position | Sends the same record again after 5 s, doubled up to 15 min. The rest goes on |
| A request takes 60 s | Ends it at the next byte, at most 6 s later, also when the server still sends. Counts as no answer |
| No memory for the session | Asks again after 2 s. Not a network failure |
| Out of memory during the session | Tries again after 30 s. Not a network failure |
| Heartbeat refused with 400, 409, 413 or 415 | Tries again after 15 min |
| Station refused with 401 or 403 | Holds readings until a heartbeat is accepted. Heartbeats go on |
| Stored record refused with 400, 409, 413 or 415 | Sets it aside and goes on. Offers it again after every start and every 4 h |
| List of 16 full | The stream waits. Only an entry with 409 makes room, and only after a normal record was accepted |
| Trend point refused with 400, 409 or 413 | Marks it. After 5 refusals in a row it keeps the points |
| Station more than 240 s ahead of the website | Holds readings until a heartbeat shows a usable clock |

A refusal counts only when the answer also has the error text of the website, listed in `confirmedIngestRejection()` in [iot_contract.h](../firmware/include/iot_contract.h). The same status from a proxy is tried again. `classifyAnswer()` and `eventRefused()` in [iot_uplink.cpp](../firmware/src/iot_uplink.cpp) decide whether a record is set aside. No state may be without a next attempt. A record whose time is still to come waits.

## Heap admission

An upload, a dashboard page and a Wi-Fi scan are the large temporary users of memory. Each asks [heap_gate.h](../firmware/include/heap_gate.h) before it starts. [heap_admission.h](../firmware/include/heap_admission.h) builds the limits from named parts.

| Part | Bytes | Source |
| --- | ---: | --- |
| Wi-Fi receive burst | 19,200 | 12 buffers × 1,600 |
| One request of the web server | 4,096 | It cannot ask |
| **Reserve** | **23,296** | Sum |
| HTTPS session, private root CA | 27,648 | RSA-4096 handshake, TLS context and HTTP client |
| HTTPS session, public bundle | 37,888 | Established limit |
| Dashboard page | 16,384 | Estimate |

| Request | Free heap | Largest block |
| --- | ---: | ---: |
| HTTPS, private root CA | 50,944 | 17,396 |
| HTTPS, public bundle | 53,248 | 28,672 |
| Dashboard page | 24,576 | 12,276 |
| Upload and page together, private root CA | 67,328 | Both |
| Upload and page together, public bundle | 77,568 | Both |
| Rescue attempt, private root CA only | 40,960 | 5,108 |

Rules:

- When the heap does not cover both, an upload and a page take turns. The side that waited goes next.
- A station with an enterprise login never serves a page during an upload. The access point can start a login of about 28 KB at any time, and a login cannot ask.
- No upload starts during a scan. A scan waits at most 3 s for an upload.
- After 10 min of refusals a station with a private root CA makes one rescue attempt each minute. Heartbeats take at most every second attempt while records wait.
- A page below its limit answers 503 `low_memory`.
- Ask the gate before you add another large temporary allocation.

The free heap protects the other tasks. The block limit only avoids an attempt that ends in an error. The allocator reports the largest block rounded down to its size class less 12 bytes.

## Memory

<a id="memory"></a>

The board has no external RAM. Program code, caches, meter data, web pages, Wi-Fi and TLS share the 512 KiB inside the ESP32-S3. The last column of a table says where a number comes from:

| Source of the number | Meaning |
| --- | --- |
| linked firmware | Size of the object in the linked firmware |
| source code | Constant in the source or in the pinned SDK |
| field, bench board | Measured on a board |
| computer | Measured on a computer with the SDK sources and its heap allocator |
| calculated, estimate | Not measured. A board check is still needed |

### Address map

[Fig. 21](#fig-memory-map) shows the areas. The heap has four of them. One allocation must fit into one area, so the sum of free bytes does not say whether a large block is available. The firmware therefore checks the free heap and the largest block.

<a id="fig-memory-map"></a>

![Fig. 21. Address map of the internal RAM, to scale](assets/memory-map.svg)

<!-- memory:areas -->

| Area | Bytes | Notes |
| --- | ---: | --- |
| Program code in RAM | 73 984 | code that must run while flash is busy |
| Static data | 112 346 | `.data` and `.bss` |
| Heap area 1, main RAM | 229 168 | largest area |
| Heap area 2, reused boot ROM area | 26 864 |  |
| Heap area 3, separate SRAM | 32 768 |  |
| Heap area 4, RTC fast RAM | 8 152 | no DMA |
| RTC slow RAM, in use | 128 | kept over a restart: transport, last run and NTP clock |
| Caches | 49 152 | 16 KiB instructions, 32 KiB data |

<!-- /memory -->

### Blocks

[Fig. 22](#fig-memory-blocks) groups the blocks by owner. The white hatched block is heap in use without a known owner. The Wi-Fi driver is a closed library and does not report its allocations.

<a id="fig-memory-blocks"></a>

![Fig. 22. Use of the internal RAM, grouped by core](assets/memory-blocks.svg)

Static data exists from start to restart. Objects below 1 KB, the C library and the SDK are not listed.

<!-- memory:static -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Meter readers, two | 11 712 | 1 | Modbus state of normal polling and of the diagnostic console | linked firmware |
| Meter registry | 8 448 | 1 | Saved meters with address, profile and ratios | linked firmware |
| Meter discovery view | 5 856 | 0 and 1 | Result of a meter search, written by core 1 and read by the dashboard under a lock | linked firmware |
| Live station state | 3 296 | 1 | Readings, day record and storage state | linked firmware |
| State copy for the page | 3 296 | 0 | One consistent copy for the screen and the dashboard | linked firmware |
| Command copies, two | 2 680 | 0 and 1 | Command in work on core 1 and credential check on core 0 | linked firmware |
| Web server | 2 508 | 0 | Request parser and send buffer | linked firmware |
| UART history | 2 388 | 0 and 1 | Last meter frames and one raw capture, written by core 1 and copied entry by entry for a page | linked firmware |
| Network settings | 2 388 | 1 | Two saved Wi-Fi records | linked firmware |
| Website certificate | 2 049 | 0 | Private root CA of the website | linked firmware |
| USB Wi-Fi login entry | 1 140 | 0 | Enterprise login typed over USB | linked firmware |
| Meter bus | 1 140 | 1 | RS485 transport | linked firmware |

<!-- /memory -->

### Tasks and queues

[Fig. 23](#fig-memory-cores) shows the tasks and the memory that both cores use.

<a id="fig-memory-cores"></a>

![Fig. 23. Tasks of the two cores, their stacks and the memory they share](assets/memory-cores.svg)

<!-- memory:tasks -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| loopTask | 16 384 | 0 | Dashboard, screen, Wi-Fi control | source code |
| meter-acquisition | 13 312 | 1 | Reads the meter, writes records to flash | source code |
| iot-https-uplink | 13 312 | 0 | HTTPS uploads and their retries | source code |
| esp_timer | 8 704 | 0 | Timer callbacks | source code |
| wifi | 6 656 | 0 | Wi-Fi driver | source code |
| sys_evt | 4 608 | 0 | Wi-Fi and IP events | source code |
| tcpip | 4 608 | 0 | TCP/IP stack | source code |
| arduino_events | 4 096 | 0 | Event handlers of the framework | source code |
| Tmr Svc | 3 120 | 0 and 1 | Software timers of FreeRTOS | source code |
| ipc0 | 2 048 | 0 | Calls from core 1 to core 0 | source code |
| ipc1 | 2 048 | 1 | Calls from core 0 to core 1 | source code |
| idle0 | 1 024 | 0 | Idle task and watchdog | source code |
| idle1 | 1 024 | 1 | Idle task | source code |

<!-- /memory -->

Queues:

<!-- memory:queues -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Commands to the meter | 5 360 | 0 and 1 | Four commands, core 0 to core 1 | linked firmware |
| State snapshot | 3 296 | 0 and 1 | Latest station state, core 1 to core 0 | linked firmware |
| Diagnostic input | 1 600 | 0 and 1 | Console steps, core 0 to core 1 | source code |
| Upload records | 1 088 | 0 | Readings for the upload task | source code |
| Network settings update | 1 004 | 0 and 1 | Changed Wi-Fi settings, core 0 to core 1 | linked firmware |
| Network events, 16 slots | 704 | 0 | Wi-Fi driver to the dashboard task | linked firmware |
| Upload status | 592 | 0 | Upload state for the dashboard | linked firmware |

<!-- /memory -->

Fixed heap blocks:

<!-- memory:heap -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Wi-Fi buffers, fixed | 25 600 | SDK | 8 receive and 8 transmit buffers of the driver | source code |
| Screen buffer | 1 024 | 0 | 128 x 64 pixels | source code |

<!-- /memory -->

Only while a function is in use:

<!-- memory:optional -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Adaptive-LoRa runtime | 32 368 | 0 | Only during a LoRa turn. Uploads over Wi-Fi are paused then | linked firmware |
| Diagnostic log and its copy | 16 385 | 0 and 1 | First diagnostic command until the next restart | source code |
| Adaptive-LoRa stack | 12 288 | 0 | Only during a LoRa turn | source code |
| Enterprise Wi-Fi login state | 10 000 | 0 | While enterprise Wi-Fi is in use, includes the task wpa2T | bench board |
| LoRa v1 stack | 8 192 | 0 | Only when wire v1 is selected and enabled | source code |
| Wi-Fi login certificate | 4 097 | 0 | First login with an uploaded CA until the next restart | source code |

<!-- /memory -->

### Temporary users

[Fig. 24](#fig-memory-overlap) compares the temporary users with the free heap. [Heap admission](#heap-admission) holds the limits. An enterprise login during an upload fits into the calculated idle heap with a small margin. That case is not measured.

<a id="fig-memory-overlap"></a>

![Fig. 24. Temporary heap users compared with the free heap](assets/memory-overlap.svg)

[Fig. 25](#fig-memory-tls) shows one HTTPS session. The certificate chain of the server decides the peak.

<a id="fig-memory-tls"></a>

![Fig. 25. Heap use of one HTTPS session](assets/memory-tls.svg)

| Certificate chain | Peak, short answer | Open session | Peak, 16,000-byte answer |
| --- | ---: | ---: | ---: |
| Private, EC P-256 | 13 524 | 6 252 | 23 612 |
| Private, RSA-2048 | 15 236 | 7 956 | 25 328 |
| Private, RSA-4096 root and RSA-2048 server | 19 920 | 9 336 | 26 696 |
| Private, RSA-4096 | 20 688 | 10 132 | 27 504 |
| Public, RSA | 22 728 | 9 420 | 26 776 |
| Public, ECDSA | 21 052 | 7 976 | 25 336 |

These bytes come from a computer and cover the TLS library only. The HTTP client adds about 2 300 bytes. The largest single request is 4 770 bytes, or 16 458 bytes for a full 16 KB record.

### Measured on a bench board

4.2.0-rc.13 on 23 December 2026, two boards without a DS3231 and without a meter. The figures and the generated tables keep their calculated values, because one run without a meter does not replace them.

| State | Free heap | Least free | Largest block | Main RAM, least | Main RAM, largest |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle, enterprise Wi-Fi, empty storage | 104 020 | | 51 188 | | |
| Uploads, enterprise Wi-Fi, empty storage | | 82 968 | | 43 188 | |
| Uploads of a backlog, one access point client | 83 640 to 98 456 | 75 816 | | 36 036 | |
| LoRa turn, one access point client | 54 348 to 54 724 | 35 708 | 31 732 | 284 | 13 812 |

An empty cell means that the run gave no value. The calculated idle range is 93 300 to 101 200 bytes. With 4.2.0-rc.14 the least free heap during uploads was 75 272 bytes. No allocation failed in these runs. In the LoRa turn the main RAM was most likely filled by the enterprise login. This is inferred from times and sizes.

### Read the heap on a station

The station prints these lines in the Serial Monitor output at 115200 baud:

| Line | Content |
| --- | --- |
| `[HeapBoot]` | Free heap after each start stage and the bytes that the stage took |
| `[Heap]` | Once a minute: free heap, lowest value since start, largest block, then the same for main RAM |
| `[HeapUse] https`, `[HeapUse] page` | Before, after and lowest value of the last request |
| `[HeapTLS]` | A session whose lowest value was below 16 KB |
| `[HeapReq]` | A page request whose lowest value was below 16 KB |
| `[Stack]` | Lowest stack reserve of the tasks |

Main RAM means heap areas 1 and 2. `main_min=0` is not a fault, because further requests then come from areas 3 and 4. Watch `min`. The SDK adds the lowest values of the areas even when they occurred at different times, so `min` is a lower bound. Close the dashboard while you measure the idle heap.

### Refresh the numbers

`docs/memory/budget.json` holds the blocks, `measured.json` the sizes of the last measured build and `tls-session.json` the session curve. Never edit between the `memory:` markers. After a change of static data run in a computer terminal, in the root of the repository:

```sh
python tools/memory_docs.py measure firmware/.pio/build/heltec_v3/firmware.elf firmware/.pio/build/heltec_v3/firmware.map
python tools/generate_docs.py
```

The generator stops when a stack, queue or limit differs from the source.

## LoRa wire v1

<a id="lora-wire-protocol"></a>
<a id="lora-point-to-multipoint"></a>

Wire v1 is the default radio stack and starts disabled. [Fig. 26](#fig-lora-topology) shows its star topology. One Gateway serves several stations on one channel. [lora_protocol.h](../firmware/include/lora_protocol.h) holds the codec, [lora_service.cpp](../firmware/src/lora_service.cpp) the radio task, [wiring-lora.csv](wiring-lora.csv) the radio pins.

<a id="fig-lora-topology"></a>

![Fig. 26. Stations, Gateway and shared channel](assets/lora-topology.svg)

### Settings

| Setting | Default | Limit |
| --- | --- | --- |
| Carrier | 915 MHz | 863 to 928 MHz |
| Bandwidth | 125 kHz | 125, 250 or 500 kHz |
| Spreading factor | 7 | 7 to 12 |
| Coding rate | 4/5 | 4/5 to 4/8 |
| Preamble | 8 | 8 to 64 |
| Sync byte | `0x12` | RadioLib writes `0x1424` |
| Power | 14 dBm | 0 to 22 dBm |
| Network, Gateway, node ID | 1, 1, 2 | Network 1 to 65535, others 1 to 65534 and different |
| Telemetry period | 60 s | 30 to 3600 s |
| Wait for the ACK | 10 s | 1 to 60 s |
| Repeats | 2 | 0 to 4 |
| Key | None | 32 bytes, not all zero, one for each station |

Both ends use an explicit header, normal IQ and the radio CRC. The site decides which frequency, power and airtime are permitted. Give every station its own node ID. The node ID is not the Modbus slave ID and not the saved meter ID.

### Frame

A frame has 24 header bytes, 0 to 112 payload bytes and a 16-byte tag, at most 152 bytes. The tag is the first 16 bytes of `HMAC-SHA256(key, header + payload)`. Compare it in constant time before you read the frame. The payload is authenticated, not encrypted.

| Offset | Type | Field |
| ---: | --- | --- |
| 0 | 2 bytes | `ES` |
| 2 | u8 | Version 1 |
| 3 | u8 | 1 HELLO, 2 ACK, 3 TELEMETRY, 4 POLL, 5 CHECKPOINT |
| 4 | u16 | Network ID |
| 6 | u16 | Source ID |
| 8 | u16 | Destination ID |
| 10 | u8 | Payload length |
| 11 | u8 | 0 |
| 12 | u32 | Sequence, not 0 |
| 16 | u64 | Random session of the station, not 0 |
| 24 | | Payload, then the tag |

| Payload | Bytes | Layout |
| --- | ---: | --- |
| HELLO | 24 | u8 checkpoint schema 3 (0), u8 `0x07` for live, checkpoint and authentication (1), firmware version 22 (2) |
| ACK | 1 | Type of the confirmed frame |
| POLL | 5 | u8 mode 0 live or 1 checkpoint day (0), u32 WIB day, 0 for the current day (1) |
| CHECKPOINT | 13 to 112 | u32 sequence of the POLL (0), u32 day (4), u16 offset (8), u16 total 446 (10), 1 to 100 bytes of the power day (12) |

| TELEMETRY offset | Type | Field |
| ---: | --- | --- |
| 0 | u32 | Sequence of the POLL, 0 for a periodic frame |
| 4 | u32 | UTC of the DS3231, 0 when it is not the active clock |
| 8 | u32 | Age of the sample in ms |
| 12 | u8 | Bit 0 energy present, 1 DS3231 valid, 2 record stored, 3 meter online, 4 diagnostics or scan active |
| 13 | u8 | Profile ID |
| 14 | u16 | Saved meter ID, 0 without one |
| 16 | u32 | WIB day |
| 20 | u32 | Revision of the power day |
| 24 | f64 | Energy in kWh, already scaled |

Without bit 0 the energy is missing, not zero. Bit 0 needs a sample of at most 15 s.

### Exchange

- An ACK swaps the addresses and repeats network, session and sequence. A station counts as paired only after the ACK of its own HELLO.
- One frame is outstanding. A repeat has the same bytes and sequence. An ACK for it also counts during the back-off. An ACK for another frame or session does not.
- The session changes at every boot, radio change and new pairing.
- The station accepts only a POLL with a higher sequence in the session. A POLL gives no right to write, set the clock or restart.
- A day goes out as frozen fragments, each confirmed before the next. At most one live frame can come between two fragments. A missing day sends nothing. Treat that as not available, not as an empty record.
- An ACK confirms the radio frame, not the storage in a database. The station keeps its records.
- Schemas 1 and 2 are sent as schema 3 with the saved meter ID 0.
- After the last repeat the station is no longer paired and sends a HELLO later. A live value older than 15 s is dropped, a fragment stays valid.

### Timing

| Item | Value |
| --- | --- |
| Random wait before the first frame | Below max(5 s, 8 × airtime) for HELLO, max(1.5 s, 3 × airtime) for others, at most 30 s, plus 17 ms × (node ID mod 23) |
| Airtime limit | The next frame starts at least 100 × airtime after the last start (1 %) |
| Busy channel | Channel activity check before each frame. Wait airtime + 300 ms, or 1500 ms when the airtime is above 1200 ms, plus a random time below min(12 s, 1 s × 2<sup>n</sup>), n up to 4 |
| Reset and BUSY of the radio | 10 ms, at most 100 ms |
| SPI clock | 2 MHz |

Calculated for the default settings: telemetry about 133 ms, ACK about 87 ms. The limit counts for each radio. A Gateway with ten stations and one ACK each minute for every station already needs about 1.46 %. The channel check lowers the number of collisions. It is not a time-slot protocol, and hidden stations can still collide.

The settings record has 80 bytes: `LRC1` (0), u8 schema 1 (4), u8 enabled (5), u8 spreading factor (6), u8 coding denominator (7), u16 bandwidth kHz (8), u16 preamble (10), u32 carrier Hz (12), u16 node (16), gateway (18), network (20), i8 power (22), u8 sync (23), u8 repeats (24), 0 (25), u32 telemetry ms (26), u32 ACK ms (30), key 32 (34), u32 generation (66), 8 zero bytes (70), CRC (78).

<a id="c3-gateway-handoff"></a>

The Gateway has its own [repository](https://github.com/gedxxe/esp32-modbus-energy-gateway). A Gateway for wire v1 must keep the POLL sequence of a session over its own restart, because the station refuses a lower one. It must treat a HELLO as a candidate until a fresh POLL is answered, because a HELLO can be a recording.

## LoRa application payload

[lora_app_payload.h](../firmware/include/lora_app_payload.h) packs one record for Adaptive-LoRa. The limit is 32 bytes. The constant `PAYLOAD_CEILING` must equal the one of the Gateway. A change needs both repositories. Wire v1 does not use this format.

<a id="binary-layout"></a>

Every record starts with u8 `0x4D` (0), u8 version 1 (1) and u8 kind (2).

| Kind | Bytes | Fields after the kind |
| --- | ---: | --- |
| 1 power checkpoint | 17 | u8 profile (3), u8 slot 0 to 9 (4), u16 WIB day (5), u8 start offset (7), u8 capture offset (8), f64 kWh (9) |
| 2 power reading | 25 or 29 | u8 profile (3), u8 flags (4), u32 boot ID (5), u32 sequence (9), u32 UTC (13), f64 kWh (17), f32 current when flag bit 0 is set (25) |
| 3 gas hour | 32 | u8 UTC hour (3), u16 UTC day (4), u8 start offset (6), u8 capture offset (7), f64 Nm³ (8), f32 temperature (16), pressure (20), actual flow (24), standard flow (28) |
| 4 station status | 17, older senders 13 | u8 profile, 254 for gas, 0 for Fort or without a valid meter mode (3), u8 flags (4), u32 boot ID (5), u32 sequence (9), u32 device fingerprint (13) |

Rules:

- Offsets are seconds after the target, 0 to 5. The capture is at most 2 s after the start.
- Boot ID and sequence are not 0. LoRa sets the top bit of the boot ID and HTTPS clears it, so the same `live_` event ID cannot appear on both paths.
- Status flags: bit 0 meter answers, 1 reading fresh, 2 clock valid, 3 HTTPS online. Other bits are 0. A status is not a measurement and creates no website event.
- The fingerprint is the CRC-32 (IEEE) of the website `device_id`, or 0 without a card. The Gateway uses it to check the binding. For `dev_source` it is `0x7C98D70E`.
- Energy, current and gas total are finite. Other gas values can be missing (not finite).
- The length must match the kind and the flags exactly.
- The Gateway gets `device_id`, `meter_id` and `meter_profile` from its own binding. It never derives them from the payload, a MAC address or a slave ID.
- The website builds the event from the fields and compares it with a stored event of the same ID. The same content gives 200, different content 409 `EVENT_CONFLICT`. A checkpoint gives the same JSON over both paths. The current of a power reading is rounded to Float32 first.

Gas live samples and five-minute trend points have no kind. They use HTTPS only.

## Adaptive-LoRa

<a id="adaptive-lora-protocol"></a>
<a id="how-it-fits-in-the-firmware"></a>

Adaptive-LoRa is a protocol with time slots. [Fig. 13](MANUAL.md#fig-adaptive-lora-sequence) shows one turn: Beacon, Request, Grant, encrypted DATA and a signed bitmap. The [manual](MANUAL.md#adaptive-lora) covers the setup.

### Vendored code

| Item | Value |
| --- | --- |
| Source | `github.com/gedxxe/Adaptive-LoRa`, commit `c95ee94bd9d8a8faf2d600e053f406cc01cbeabe` (0.3.0-alpha.1), 42 files |
| Place | `firmware/lib/AdaptiveLoRa`, hashes in [provenance.json](../firmware/lib/AdaptiveLoRa/provenance.json) |
| Local patch | `include/board_profile.h`: board band 863 to 928 MHz instead of 902 to 928 MHz. The Gateway has the same patch |
| Check | `python tools/check_adaptive_lora.py` in a computer terminal |

Do not change another vendored file. The wire version is 7 and the schedule version 4. Schedule 2 and 4 do not understand each other. Station and Gateway need the same versions, payload limit, registry and radio profile.

| Part | Core | Task |
| --- | --- | --- |
| [adaptive_lora_link.cpp](../firmware/src/adaptive_lora_link.cpp) | 0 | Radio, slots, signatures, encryption. Priority 5, stack 12,288 bytes |
| `main.cpp` | 1 | Credential, choice of the record, position, airtime record |
| [adaptive_lora_sender.h](../firmware/include/adaptive_lora_sender.h) | 1 | Offer, repeat and stop rules |
| [adaptive_lora_web.cpp](../firmware/src/adaptive_lora_web.cpp) | 0 | Dashboard routes |

### Frames

Every inner frame has a 28-byte header.

| Offset | Type | Field |
| ---: | --- | --- |
| 0 | u16 | `0x4D4C` |
| 2 | u8 | Wire version 7 |
| 3 | u8 | `0x10` Beacon, `0x11` DATA, `0x12` bitmap, `0x13` Request, `0x14` Grant |
| 4 | u8 | 0 |
| 5 | u8 | Header length 28 |
| 6, 8, 10 | u16 | Network, source, destination. Group is `0xFFFF` |
| 12 | u32 | Boot ID |
| 16 | u32 | Frame ID |
| 20 | u16 | Sequence |
| 22 | u16 | Configuration version. The station uses 0, normal delivery |
| 24 | u16 | Schedule version 4 |
| 26 | u8 | Payload length |
| 27 | u8 | 0 |

| Frame | Payload | Protection |
| --- | --- | --- |
| Beacon | u32 period µs (0), u8 count (4), then 3 bytes for each station: u16 ID, u8 payload limit with bit 7 for a slower Request | 16-byte epoch, then a P-256 signature of 64 bytes |
| Request | u32 boot ID of the Gateway (0), u8 payload size (4), u32 last confirmed frame (5) | 16-byte challenge, then a 16-byte HMAC-SHA-256 tag |
| Grant | u8 count (0), then 6 bytes for each station: u8 size or `0xFF`, u32 boot ID, u8 spreading factor | 12-byte echo for each station, then the signature |
| DATA | u32 boot ID of the Gateway (0), application payload (4) | AES-CCM, 16-byte tag |
| Bitmap | u8 count (0), u8 accepted bits (1), u8 repeat bits (2), u32 boot ID for each station (3) | Signature |

DATA has 48 bytes plus the application payload on air. A radio packet has at most 237 bytes.

### Radio and time

| Item | Value |
| --- | --- |
| Period | 15 s |
| Stations in one turn, in the registry | 8, 128 |
| DATA attempts in one turn | 4 |
| Bandwidth, coding, preamble, sync | 125 kHz, 4/5, 8, `0x12` |
| Spreading factor | 9 for control, 7 to 10 for DATA |
| Board limits | Carrier inside 863 to 928 MHz, −9 to 22 dBm |
| SPI, TCXO, current limit | 1 MHz, 1.8 V, 140 mA |
| Channels, listen before talk | 1, none |

The carrier, power, antenna gain and loss come from the credential. There is no setting for one side only.

| Radio profile | Band MHz | Highest EIRP, Gateway and Client | Transmit time |
| --- | --- | --- | --- |
| `ID_920_923` | 920 to 923 | 26 and 20 dBm | 1 % in 3600 s. The Gateway needs a declared band filter |
| `US_FCC_15_249` | 902 to 928 | −1.3 dBm | No limit in the table |
| `EU_868_SRD` | 868.0 to 868.6 | 16.1 dBm | 1 % in 3600 s |
| `US_FCC_15_247_FHSS` | 902 to 928 | 36 dBm | Not usable. It needs 50 channels and the link uses one |

These checks do not replace a type approval or a site permission.

### Delivery

| Result | Number | What the station does |
| --- | ---: | --- |
| Accepted | 1 | Saves the position. If that fails it tries again after 2 s |
| Missing, unknown, inactive | 2, 3, 5 | Offers the same record again after 15 s |
| Not admitted | 4 | After 3 results in a row it reports the stop and offers one record every 15 min. The first admitted offer starts normal delivery |
| Too large | 6 | Reports the stop and offers the same record every 15 min. All records of a stream have one size, so it skips none |

- One record is on offer at a time. A stored record is never skipped because of a radio result. A power reading is offered once.
- Only an accepted bitmap moves the position. It means that the Gateway took the bytes, not that the website has them.
- A record that can never be packed stays in the archive and counts in `skippedInvalid`.
- The power scan goes back 30 days, the gas scan 62 days. A position outside this range continues with the oldest day. Only the power scan reports it, as `archive_window_exceeded`.
- A record from the future ends the scan with `record_time_in_future`. After a change of the clock the station chooses again. Without a clock it chooses nothing.
- An hour that reaches its day file late is offered as well, also when the scan was already at the next day.
- The status record goes out when nothing else waits: at first contact, about every 2 min, and 30 s after a failure.
- After every start, stored records and power readings wait for one accepted status, because the Gateway tags them with the last card that it heard. After 20 statuses without acceptance they go out anyway, and the page shows `station_status_not_accepted`.

### Choice of the transport

One boot uses one transport, HTTPS or Adaptive-LoRa, because the radio task and a TLS session do not fit into the memory together. A change is a controlled restart. The rules below need a website card, a stored credential and Adaptive-LoRa as the selected protocol. Wire v1 does not pause HTTPS.

| Rule | Value |
| --- | --- |
| After power on | Wi-Fi with a website card and a saved network, otherwise LoRa |
| Wi-Fi turn is healthy | Heartbeat accepted, and no stored record waits longer than 10 min for a path |
| Leave Wi-Fi | After 10 min without this, only with a LoRa credential |
| Leave LoRa | After 10 min without a Beacon or with a waiting record, and always after 60 min, only when Wi-Fi is set up |
| Both paths fail | The time grows to 20, 40 and 60 min. A LoRa turn without any Beacon still ends after 10 min |
| Success | Back to 10 min |
| Failed start of the radio task | HTTPS continues in this boot |

A record that the website refused does not cause a change. Only a software reset keeps the state.

### Airtime history

For a profile with a limit the station keeps the used airtime over a restart. The rolling window has 64 parts, so a restart cannot free airtime.

- Without a usable record the whole limit counts as used. With 1 % in one hour the first start waits about 61 min. Keep the station on.
- Core 0 asks for a lease, core 1 writes it and reads it back, and only then does the radio send. A power cut can charge a lease that was not used.
- The time while the board is off does not count. The saved wait is never too short. While it waits, the station saves the rest once a minute.
- **Skip wait** in the dashboard needs the statement that this radio did not send for 60 min. It works only before the first frame of a boot. A false statement can break the limit of the region.
- After an image or a radio stack that can send without this record, the record must be made invalid first.

Record of 342 bytes: `AIR1` (0), first 28 bytes of the credential (4), u8 profile (32), u8 revision (33), u64 window and limit of the duty rule in µs (34, 42), the same for the dwell rule (50, 58), u64 phase (66), u32 lease (74), 65 × u32 used µs, latest first (78), CRC-32 (338).

### Station records

<a id="station-records"></a>

| Record | Layout |
| --- | --- |
| Stack, 16 bytes | `LSK1` (0), u8 version 1 (4), u8 stack (5), u8 policy (6), 0 (7), u16 minutes (8), u32 generation (10), CRC (14) |
| Credential, 177 bytes | Device part 36, then security part 141 |
| Device part | u32 `0x4344464D` (0), u16 schema 3 (4), u8 role 2 (6), u8 workload 0 (7), u16 network (8), node (10), gateway (12), u8 payload limit (14), u8 flags (15), u32 interval ms, 1000 to 3,600,000 (16), u32 carrier kHz (20), i8 power (24), u8 profile (25), u8 revision (26), 0 (27), i16 antenna gain 0.1 dBi (28), u16 loss 0.1 dB (30), FNV-1a (32) |
| Security part | `AL08` (0), u8 role 2 (4), u16 network (5), gateway (7), node (9), u8 stations (11), generation 16 (12), public key of the Gateway 65 (28), pair key 16 (93), digest of the profile 32 (109) |
| Session floor, 26 bytes | Generation 16 (0), u32 floor (16), u16 network, gateway, node (20) |

- The stack setting has a telemetry policy: off, only while HTTPS is offline (default) or always. The interval is 10 to 1440 min, default 10. A damaged record means wire v1, so an error never switches the radio to Adaptive-LoRa.
- The station takes only a Client file. A Gateway file is refused by its role. The dashboard never returns the key.
- To erase the credential, select wire v1 and restart first.
- The session floor protects against a replay after a restart. Wait until `sessionFloorPending` is false before you cut the power.
- Older credentials (24 and 109 bytes, `AL07`) have no radio profile. The station keeps them for older firmware and does not use them.

## Evidence

The table shows the strongest proof of each capability. "Host test" means native tests, simulators or a browser with a simulated device. It is not a proof on hardware. No version of the 4.2.0 series has passed a complete acceptance with a meter, 24 hours, power cuts and an installed station.

| Capability | Proven on | Version or date | Limit of the proof |
| --- | --- | --- | --- |
| Changes of 4.2.0-rc.15, late gas hour over LoRa | Host test | rc.15 | Not run on a board |
| Changes of 4.2.0-rc.16, gas hours, checkpoints, page requests | Host test | rc.16 | Not run on a board |
| Changes of 4.2.0-rc.17, clock, energy gate, uploads, storage, approval with USER | Host test and simulation | rc.17 | Not run on a board |
| Fort energy and wiring map | Field, working sketch | Before 4.0 | The integrated Rev.5 firmware is not compared with the display |
| ADL400 total energy, PT and CT, voltage, frequency | Field, standalone reader | Before 4.0 | Integrated firmware against the display, active power scale and forward, reverse, total together are open |
| Habuer map | Field, working sketch | Before 4.0 | Model unknown. Integrated firmware against the display and the timing are open |
| PM5110 Delivered + Received | Field, standalone reader | 6 Nov 2026 | Integrated firmware, Gateway and website with this meter are open |
| ACR and APM | Manual and host test | | Never connected to a meter |
| Gas map | Field, standalone reader compared with the display | Before 4.1 | Rollover of a real counter and alarms on site are open |
| Rev.5 UART pins | Station board, loopback | 4 Dec 2026 | The soldered Rev.5 board has no recorded acceptance |
| Buzzer silent at rest, start melody | Host test | rc.2 | Not confirmed by ear in the record |
| DS3231 | Fault behaviour in the field | 2 and 3 Dec 2026 | SCL of that station was open. Operation after the repair is not recorded |
| NTP clock without a DS3231, extra time server | Bench board | rc.13, rc.14 | Drift over 72 h and the clock over a change of transport are open |
| Records from the future held | Bench board, HTTPS | rc.14 | Not shown over LoRa |
| Meter mode from the card | Bench board, no meter | rc.14 | |
| Refused records set aside, list over a restart | Bench board, test website | rc.14 | Offer of a full list of 16 after a restart is open |
| Upload of a copied archive with cut connections and 503 | Bench board, test website | rc.13 | No meter on the bus. In rc.14 the trend backlog was not sent to its end |
| HTTPS with a private root CA | Bench board | rc.13 | Heartbeats to the website. The board had no meter |
| HTTPS with the public bundle | Field station | rc.7 | Connected, but not at every try in the first start. No later measurement is recorded |
| Hourly gas record of a real meter stored in flash | Field station | rc.14, 23 Dec 2026 | One hour. Its arrival at the website is not recorded |
| Trend ring over a Wi-Fi outage | Host test, copied archive on a bench board | rc.13 | An outage of 20 min or more with a meter is open |
| Failing flash, `.bad` files | Host test | rc.13, rc.14 | Not tested on a board |
| Power cuts while writing, NVS brownout | Host test | | Not tested on a board |
| Format of a partition without superblock from the dashboard | Host test | rc.5 | Not tested on a board. The start on an erased partition is proven in the field |
| Enterprise login (PEAP) | Bench board | rc.13 | A login during an upload is not measured |
| Certificate approval and core dump download with USER | Host test | after rc.16 | No record on a board |
| Dashboard with 3 tabs and a poller, no HTTPS | Field station | rc.6 | Least free heap 12,816 bytes. Four phones, and several clients during uploads, are open |
| Heap during uploads | Bench board, no meter | rc.13, rc.14 | With a meter, over 24 h and with LoRa and TLS in one run are open |
| Reset evidence and stored core dump | Field station over USB | rc.4, rc.5 | Download through the access point is open |
| `int_wdt` and `panic` resets of 15 Dec 2026 | Seen on a bench board | | The cause was never found, because the dumps were overwritten |
| Wire v1 codec, addresses, HMAC | Host test, public vector | | No recorded radio exchange, range, several stations or collisions |
| Adaptive-LoRa exchange with a Gateway | Two boards, few metres, 915 MHz | 15 Dec 2026 | Status record only. Range and several stations are open |
| Adaptive-LoRa delivery of meter records | Host test with the real codec | | No meter, no `ID_920_923` run, no 868 MHz measurement |
| Change from LoRa to Wi-Fi after 10 min without a Beacon | Bench board | 16 Dec 2026 | The end of a turn after a longer outage (rc.14) is open |
| Change from Wi-Fi to LoRa after 10 min | Bench board | 16 Dec 2026 | With a live meter open |
| Airtime history, saved wait, **Skip wait** | Host test, 10,000 random power cuts | 14 Dec 2026 | Not measured on a board |
| Same record over both paths at the website | Host test | | With a real station, Gateway and website open |
| Radio time next to TLS and pages | Not proven | | Not measured |

The 1 % rule of wire v1 and the channel check are software rules. They are not a proof that a site meets its radio regulation. No RF power, antenna or spurious emission was measured.

## Sources

| Document | Pages used | Subject |
| --- | --- | --- |
| [Fort manual](../Fort%20Power%20Meter_User%20Manual_compressed.pdf), scanned | 7, 9, 18, 26 to 30 | Terminals, cable, frames, registers |
| [Acrel ADL400 manual V1.3](../Acrel%20ADL400%20Manual.pdf) | 9, 15 to 19, 22, 23 | Terminals, serial menu, registers. PDF pages are 4 higher than the printed ones |
| [Acrel ADL400 manual T1.4](https://www.acrel.ng/uploads/file/20240819/adl400-installation-and-operation-instruction.pdf) | Table 8 | Unit of the energy |
| [Acrel ACR10R-DxxTE](../Acrel%20ACR%20Modbus.pdf) | 12, 14, 15 | Cable, registers |
| [Acrel APM](../Acrel%20APM%20Modbus.pdf) | 7, 9, 54 to 57, 63, 74 | Terminals, registers, word order. Page 74 has the conflicting example |
| `PM51xx_PM53xx_PMC Register List_v2011_v2021_R01.xls` | Register List, Data Types | [Extract](references/pm5100-registers.json) |
| [ADL400 sketch](references/adl400-energy-field-reference.ino.txt), [Habuer sketch](references/habuer-field-reference.ino.txt) | | Field-tested reads |
| [Gas data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) | | Gas registers and captured frames |
| [ModbusMaster 2.0.1](https://github.com/4-20ma/ModbusMaster/tree/v2.0.1) | | Upstream of the transport |
