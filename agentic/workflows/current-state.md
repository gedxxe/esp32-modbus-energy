# Current state (firmware)

Last updated: 2026-12-07 by the rc.12 worker (store-and-forward branch `feat/rc12-store-forward`).

| Item | State |
| --- | --- |
| `main` | `4.2.0-rc.11` (release merge `a5e37a0`, documentation consolidation `dc9bf23`, this `agentic/` folder merged in #59 as `57e939f`; check `git log -1 origin/main` for newer) |
| Installed station (panel box) | `4.2.0-rc.10`, Rev.5 wiring, reading the gas flow meter, heartbeats HTTP 200 |
| rc.11 hardware check | PENDING: needs USB access to flash and a 5-minute live-path observation |
| rc.12 | PR from `feat/rc12-store-forward` (gas trend store-and-forward, 120 s window, Read now clock offset); not merged or flashed. Needs website 0.12.3-alpha (branch `codex/v0.12.3-alpha`) for 14-day late trend uploads and the 120 s window |
| Open PRs | check `gh pr list -R gedxxe/esp32-modbus-energy --state open` |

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
- rc.12 (PR, pending merge): five-minute gas trend points are stored in a 14-day LittleFS ring (`/gt<n>.bin`, 32-byte CRC records) and resent oldest first after outages; capture window 120 s; Read now uses the heartbeat clock offset; `/api/status` iot gains `trendQueued`, `trendBacklogOldestUTC`, `trendBacklogDropped`, `trendResent`. Worst-case LittleFS use 245 of 480 blocks (49% free).

## Open issue: intermittent gas live upload

Details and the observation plan: [iot-gas-live.md](iot-gas-live.md).

The website shows live samples only some of the time. Website side was verified correct (lease renewal, numeric `live_until_utc`, operator access). Firmware drops samples older than 3.5 s and opens a new TLS connection per POST. Next step: flash rc.11, open the website gas page, record the rc.11 live counters for 5 minutes, then choose the fix (connection reuse, sample-age budget or lease timing) from evidence. The website now holds the last value (greyed) meanwhile.

## Next hardware step for rc.12

Flash a provisioned rc.12 build, then disconnect the site Wi-Fi (or block the website) for 20 to 30 minutes. Expect `iot.trendQueued` to grow by one every five minutes while `trendDropped` stays put, and after reconnecting expect `trendResent` to rise until `trendQueued` returns to 0 or 1 and the website chart shows no gap. HTTP keep-alive (reusing one TLS connection) was deliberately left out of rc.12: it needs a heap measurement on the station first.

## Earlier panic

The station restarted once with `resetReason=panic` around uptime 125 s on rc.10; the stored core dump belonged to an older build, so the cause is unknown. It did not recur in a later 13-minute capture. rc.11 labels stale dumps; capture serial if it happens again.

## Field facts (2026-12-04)

- Station `flow-01` (Heltec V3.4, factory MAC ending `6f:00:e0`) joins the site Wi-Fi in dual mode (its own AP `192.168.4.1` stays up); it had station IP `192.168.110.167`. A laptop on another network cannot reach that IP; use serial or join the same network.
- Gas flow meter: Modbus RTU slave 1, 9600 8N1, FC03 register 0, 12 words, poll 1000 ms. Rev.5 soldered wiring reads correctly.
- Owner checkout `D:/2026 - Midea Internship/Project Modbus Smart Meter Data Acquisition` is on `main` (run `git pull --ff-only` before work; it was at `dc9bf23` before #59); it holds the private `firmware/include/iot_credentials.local.h` and an untracked register-list workbook (`.xls`). Keep both.
- Firmware backups with keys: `D:/2026 - Midea Internship/firmware-backups/` (`rc6-field-20261203/`, `rc7-final-ready/`, outdated). Never share.

## Deferred work and owner decisions

The full cross-repository backlog lives in the website repository `agentic/workflows/backlog.md`. Firmware items there: reliability (new TLS handshake per request, 401/403 upload latch until reboot, no soak test, RS485/RTC battery commissioning), bloat items not applied (idle wire-v1 LoRa service about 9.7 KB RAM, OLED packet de-duplication about 52 KB flash) and the rc.11 hardware check.

## Housekeeping

- `%USERPROFILE%\.platformio\packages-moved-20261203` can be deleted after owner approval.
- The gas flow monitor repository builds in `%USERPROFILE%\.platformio-gasflow` (merged on its `main`).
