# Working on this repository

For every agent and maintainer: the rules that apply to any change, the map of the code and the way to work. Details are in the documents under [Which document to read](#which-document-to-read).

## What the project is

Firmware for the Midea Energy Station, the Client. A Heltec WiFi LoRa 32 V3.4 (ESP32-S3FN8, 8 MB flash, no PSRAM) reads one power meter or one gas flow meter over RS485 Modbus RTU. It stores records in flash, serves a local dashboard in English and Indonesian, and sends records to a website over HTTPS or through a LoRa Gateway.

It monitors only. It never writes to a meter and controls nothing. Stations are installed in a factory: a wrong image, an erase or a lost record cannot be undone from a desk.

Arduino C++ on ESP-IDF, built with PlatformIO, environment `heltec_v3`. The version is in `firmware/include/version.h`.

## Binding rules

A new instruction of the owner wins over this file and `agentic/decisions.md`; then update them. Codes such as `M1` are rules in [agentic/decisions.md](agentic/decisions.md).

### Meter reading

- Modbus function 03 only. No register write, no meter setup, no reset (`M1`).
- Reject a bad CRC, a wrong ID, function or length, and exception frames. Never bypass a check to make a meter answer (`M2`).
- Never change register, type, scale or ratio of an existing profile ID. New semantics get a new ID (`P1`). Check the page image of the meter manual first (`P2`).
- Apply CT and PT once to secondary counters, never to totals that the meter already multiplied (`M3`).

### Missing data

- Missing is never zero. Never interpolate, backfill or invent a reading or a capture time (`M4`, `R2`).
- Without a valid clock nothing is recorded. Day boundaries are WIB, UTC+7 (`C1`, `C6`).

### Stored records

- Never format or erase storage because a mount or a read failed (`R8`).
- Only `FileRead::Invalid` may skip, replace or rename an archive file. A failed open or read says nothing about the content (`R6`).
- Write to staging, read back, then promote. Keep the readers of old record formats (`R4`, `R5`).
- Every upload state has a next attempt. One bad record, card or node never stops the others (`U1`, `U4`).

### Memory and tasks

- Little heap is free. Ask `heap_gate.h` before a large temporary allocation. A limit is a sum of named parts, never a bare number (`A1`, `A2`).
- Text arrays go into JSON through `fort::jsonText()`. Large answers are streamed (`A5`, `A6`).
- Core 1 owns the meter UART, Preferences and records. Core 0 owns network, page, OLED and radio. They exchange copies through queues, and every access to files takes the lock (`T1`).

### Security

- Never print, log, commit or paste a key, password, token or certificate. `firmware/include/iot_credentials.local.h` holds a device key and is ignored by Git. An image built with it contains the key: never share it (`S1`, `S2`).
- The repository is public. No internal address, serial number, MAC address, operational reading or personal data in Git (`S3`).
- Certificate checks of TLS and Enterprise Wi-Fi stay on (`S4`, `W3`). Do not repeat a rejected Enterprise login: it can lock the account.
- The answer of `/api/status` holds a session `token`. Leave it out of reports.

### Hardware

- Never erase the flash of a station: no `-t erase`, `erase-flash`, `--erase-all`, `-t uploadfs` or factory image. They destroy settings, credentials or records (`H9`).
- An image belongs to one station. Never flash the private image of another one (`S2`). A build without the private header has no website access: on a station it stops the uploads.
- Only the owner decides when a unit is flashed. Try an image on a bench board first. Read [operations](agentic/operations.md#flash) before you run an upload command.
- No flash and no restart near a full hour (gas) or a checkpoint (power). That reading cannot be taken later.
- Opening a serial port resets the board, unless DTR and RTS are set to off first.
- Do not press USER during a start and do not choose Format on a station. After a failed mount both can erase the records (`R8`).
- Pins are fixed for Rev.5: RS485 DI 42, RO 40, DE and /RE 41. GPIO47 and GPIO48 stay unused (`H2`, `H3`).

### Needs the owner's approval, each time

- Flashing or restarting an installed station, formatting storage, a new meter profile or changed scaling.
- A change of pins, TLS, Wi-Fi buffers, upload timing or priority, LoRa or OLED behaviour, record formats or wire formats. Give the measured reason.
- A new library, service or tool, a change in vendored code, a licence change.

Only the coordinator merges, after an audit and green CI on that exact commit. Never force push, rewrite `main`, bypass a check, or delete a branch, tag, folder or backup that you did not create.

## Repository map

- `firmware/src/main.cpp`: drivers, tasks, persistence, HTTP API. The other sources hold one subject each.
- `firmware/include/`: most logic, in headers that host tests can run.
  - Meter: `meter_config.h`, `meter_registry*.h`, `meter_lab.h`, `meter_mode.h`, `trace.h`, `uart_history.h`.
  - Power records: `checkpoint_log.h`, `energy.h`, `energy_gate.h`, `capture_archive.h`.
  - Gas: `flow_*.h`, `pending_hours.h`, `hourly_files.h`, `gas_trend_store.h`.
  - Storage: `archive_file.h`, `station_files.h`, `settings_bank.h`, `verified_record.h`, `recovery.h`, `storage_*.h`.
  - Clock: `clock_*.h`, `rtc_*.h`, `ntp_carry.h`, `ntp_server.h`.
  - Website: `iot_*.h`, `uplink_policy.h`, `uplink_cursor.h`, `refused_records.h`, with `src/iot_uplink.cpp`.
  - Memory: `heap_admission.h`, `heap_gate.h`, `json_text.h`, `bounded_web_server.h`.
  - Network: `network_*.h`, `enterprise_*.h`.
  - LoRa: `lora_*.h` (wire v1, payload), `adaptive_lora_*.h`, `airtime_ledger.h`.
- `firmware/lib/FortMeter/`: pins (`HeltecBoardPins.h`), meter profiles, Modbus transport, search, diagnostic console. The firmware and the standalone sketch share it.
- `firmware/lib/AdaptiveLoRa/`: vendored and hash-checked. Do not edit.
- `firmware/test/`: host tests. `firmware/platformio.ini`: pinned platform, libraries, SDK options.
- `examples/FortSerialDebug/`: read-only diagnostic sketch with recipes in `cases/`.
- `web/`: dashboard sources. `firmware/include/web_ui.h` and `web/bundle.json` are generated from them.
- `docs/`: manual, reference, figures, wiring lists, test vectors, `docs/memory/` with the sizes of the memory figures.
- `tools/`: build scripts, checks, figures, packaging. `agentic/`: rules and state for agents.

Data path: core 1 reads the meter, checks and stores the record, and offers it to the upload or LoRa task on core 0. The position in the archive moves when the receiver has accepted the record.

## How to work

The same steps for every model and person.

1. Run `git status` and `git log --oneline -5`. Work in your own worktree and branch. Leave work that is not yours as it is.
2. Read the task, the binding rules, the section of your area in `agentic/decisions.md`, and the document that the index names.
3. Search the code before you write any. Read the whole function and its callers. The code says what happens today; report a document that disagrees.
4. Reproduce a bug first with a host test that fails.
5. Make the smallest change that solves the task, in the file that owns the subject.
6. Run the checks of the area. Look at the page or figure when it changed.
7. Read your own diff against the binding rules.
8. Commit with a plain message. Push and open a pull request only when the task says so. Do not poll CI.
9. Report what you changed, what you checked with which result, and what was not checked, above all on hardware.

Stop and ask when a rule contradicts the task, stored data could be lost, the unit or its wiring is unknown, or an approval is needed. Do not guess.

Changes that need a second file:

- Version: see [release](agentic/operations.md#release).
- `web/`: `npm run build:web` with Node 24.22.1. The size limit is in `tools/check_web.py`.
- HTTP route: the page that uses it, and the API tables of both manuals.
- Pins: `docs/wiring-*.csv`, figures, `tools/check_docs.py`.
- Static data, stack or queue: [memory numbers](agentic/operations.md#memory-numbers).
- Operator behaviour: `docs/MANUAL.md` and `docs/MANUAL.id.md`, with the same anchors and figures.
- Wire format or website contract: three repositories together (`U9`).
- SDK options in `platformio.ini`: a rebuild of the SDK, so collect such changes (`B2`).

## Commands

In a computer terminal at the repository root. Times are from a Windows laptop.

- `powershell -NoProfile -ExecutionPolicy Bypass -File tools/test.ps1`: host tests, 40 s, exit code 0. Needs `g++`. `SKIP` is not a pass.
- `python tools/generate_docs.py`: draws figures, writes wiring lists, tables and figure numbers. Seconds.
- `python tools/check_docs.py`: links, versions, pins, netlists, API tables, figures. Seconds, `PASS`.
- `python tools/check_web.py`: under 1 s, `PASS`.
- `python tools/security_audit.py --current`: seconds, `PASS`.
- `npm ci`, once `npx playwright install chromium`, then `npm run test:ui`: browser tests against a mock, minutes.
- `pio run -d firmware -e heltec_v3`: builds only, minutes. If `pio` is not found, see [operations](agentic/operations.md#build). The first build and a changed SDK option take 18 to 35 minutes. One build at a time on a computer (`B3`).

Flash, serial capture, bench checks, release and CI: [operations](agentic/operations.md).

## Definition of done

- The task is solved and nothing outside it changed.
- Changed behaviour has a test that fails without the change. No test was removed or loosened.
- The checks of the area pass, and the firmware builds when `firmware/` changed.
- Old records and settings are still readable.
- Documents match the code. Generated files are rebuilt, not edited.
- The diff has no secret, reading, address or private image.
- The report separates host test, build, bench board and installed station. Hardware counts as checked only when you read the result.

## Which document to read

- [agentic/decisions.md](agentic/decisions.md): always the section of your area, and before you question a rule.
- [agentic/guardrails.md](agentic/guardrails.md): before you touch a board, storage, memory or upload code.
- [agentic/operations.md](agentic/operations.md): to build, flash, observe, test on a bench or release.
- [agentic/current-state.md](agentic/current-state.md): at the start of a session, and before a station visit.
- [agentic/figure-style.md](agentic/figure-style.md): before you draw or change a figure.
- [docs/MANUAL.md](docs/MANUAL.md): wiring, commissioning, operation, recovery, troubleshooting.
- [docs/REFERENCE.md](docs/REFERENCE.md): register maps, record formats, protocols, memory, evidence.
- [Website contract](docs/engineering/WEBSITE_CONTRACT_V0_2_0.md): messages between Client, Gateway and website.
- [CHANGELOG.md](CHANGELOG.md): what changed in a version. [NOTICE](NOTICE): before you touch third-party code.

Roles, models, briefs and Orca workers are described once for all repositories, in [`agentic/` of the website](https://github.com/gedxxe/Midea-JRE-UNILAND-Waste-Calculator/tree/main/agentic).
