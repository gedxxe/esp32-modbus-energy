# Current state (firmware)

Last updated: 2026-12-23, bench of rc.14.

| Item | State |
| --- | --- |
| `main` | `4.2.0-rc.12` plus unreleased changes, last merge #63 (LoraExperimental v0.3.0) |
| Rework branch `gedxxe/fw-client-rework` | `4.2.0-rc.14`, which contains rc.13: upload recovery, heap admission, archive reading, a new registration keeps its position, and the [memory map](../../docs/MEMORY.md). rc.13 ran on two bench boards without a meter on 2026-12-23 ([result](board-checklist.md#bench-result-of-rc13-2026-12-23)) |
| Image `4.2.0-rc.14` | Built from `171f09a`. The meter mode, refused records, the time server over USB and records from the future were tested on a bench board without a meter on 2026-12-23 ([result](../../docs/VALIDATION.md#2026-12-23--client-420-rc14-on-a-bench-board)). Not tested there: LoRa turns, the clock over a change of transport, the offer of a full list of refused records and failing flash. Contents are in the [changelog](../../CHANGELOG.md) |
| Private images of `4.2.0-rc.13` | Exist on the owner's laptop. Each one fits only the station it was built for. Never share them |
| Installed gas station `flow-02` | A build made on site on 2026-12-22, before the rework. Heartbeats and records were accepted when it was left. Its low heap limit is not proven safe |
| Installed gas station `flow-01` | Not updated on 2026-12-22. First station for rc.14, because it does not upload to the present server yet. Read its version and look at its RS485 wires first: the notes below say Rev.5, and a build before rc.9 cannot read a meter on that wiring. Do not flash it with the image of `flow-02` |
| Open PRs | check `gh pr list -R gedxxe/esp32-modbus-energy --state open` |

## Next steps, in this order

1. Merge the rework when CI is green on its last commit and the owner agrees.
2. Finish the [board checklist](board-checklist.md) for rc.14 on a bench unit: the open checks of 1 to 7, 18, 51 and 53 before an installed station, checks 8 to 15 within 24 hours. No bench had a meter, so the meter checks are still open.
3. Update `flow-01` first, as described in [Update an installed station](../../docs/MANUAL.md#update-an-installed-station). Update `flow-02` only after `flow-01` has passed.

The reasons are in [lessons from the field](../policies/lessons.md).

## 2026-12-20 Client bench note

On `LoraExperimentalv0.3.0`, COM8 accepted HTTPS heartbeats on the installed firmware. The diagnostic
scan build encountered a change to the shared SDK during compilation. The certificate-date guard
stopped the build before upload. Reserve the shared PlatformIO core for the next build and confirm
the SDK fingerprints before flashing. See the [baseline](../../docs/VALIDATION.md#2026-12-20--loraexperimental-v030-client-bench-baseline).

## What each recent release did

- rc.7: TLS heap fixes so HTTPS heartbeats work (asymmetric and dynamic Mbed TLS buffers, linker wraps, Wi-Fi RX buffer cap).
- rc.8: five-minute gas trend uploads.
- rc.9: Rev.5 pin map (GPIO42/40/41); GPIO47/48 rejected at compile time.
- rc.10: one shared diagnostic log copy (about 16 KB more internal heap).
- rc.11: live-path observability counters and serial lines; core dump attribution against the running ELF.
- rc.12: five-minute gas trend points are stored in a 14-day LittleFS ring (`/gt<n>.bin`, 32-byte CRC records) and resent oldest first after outages; capture window 120 s; Read now uses the heartbeat clock offset; `/api/status` iot gains `trendQueued`, `trendBacklogOldestUTC`, `trendBacklogDropped`, `trendResent`. Worst-case LittleFS use 245 of 480 blocks (49% free).
- rc.13: upload and heap rework (see the changelog). Bench run on 2026-12-23 without a meter.
- rc.14: gas mode from the card when no mode is saved, refused records are set aside and start no LoRa turn, records from the future are held, shorter LoRa turns without a Gateway, NTP clock kept over a restart and for 72 hours, time server over USB.

## Open issue: intermittent gas live upload

Details and the observation plan: [iot-gas-live.md](iot-gas-live.md).

The website shows live samples only some of the time. Website side was verified correct (lease renewal, numeric `live_until_utc`, operator access). Firmware drops samples older than 3.5 s and opens a new TLS connection per POST. Next step: on the next bench run with a meter, open the website gas page, record the live counters (in every image since rc.11) for 5 minutes, then choose the fix (connection reuse, sample-age budget or lease timing) from evidence. The website now holds the last value (greyed) meanwhile.

## Earlier panic

The station restarted once with `resetReason=panic` around uptime 125 s on rc.10; the stored core dump belonged to an older build, so the cause is unknown. It did not recur in a later 13-minute capture. rc.11 labels stale dumps; capture serial if it happens again.

## Field facts (2026-12-04)

- Station `flow-01` joins the site Wi-Fi in dual mode, so its own access point stays up. A laptop on another network cannot reach the station address. Use serial or join the same network.
- Gas flow meter: Modbus RTU slave 1, 9600 8N1, FC03 register 0, 12 words, poll 1000 ms. Rev.5 soldered wiring reads correctly.
- Owner checkout `D:/2026 - Midea Internship/Project Modbus Smart Meter Data Acquisition` is on `main` (run `git pull --ff-only` before work; it was at `dc9bf23` before #59); it holds the private `firmware/include/iot_credentials.local.h` and an untracked register-list workbook (`.xls`). Keep both.
- Firmware backups with keys: `D:/2026 - Midea Internship/firmware-backups/` (`rc6-field-20261203/`, `rc7-final-ready/`, outdated). Never share.

## Deferred work and owner decisions

The full cross-repository backlog lives in the website repository `agentic/workflows/backlog.md`. Firmware items there: reliability (new TLS handshake per request, no soak test, RS485/RTC battery commissioning), bloat items not applied (idle wire-v1 LoRa service about 9.7 KB RAM, OLED packet de-duplication about 52 KB flash) and the rc.11 hardware check.

## Housekeeping

- `%USERPROFILE%\.platformio\packages-moved-20261203` can be deleted after owner approval.
- The gas flow monitor repository builds in `%USERPROFILE%\.platformio-gasflow` (merged on its `main`).
