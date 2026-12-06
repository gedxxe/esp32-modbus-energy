# Current state (firmware)

Last updated: 2026-12-06 by the Claude coordinator before an account switch.

| Item | State |
| --- | --- |
| `main` | `4.2.0-rc.11` (merge `a5e37a0`, followed by documentation consolidation `dc9bf23`) |
| Installed station (panel box) | `4.2.0-rc.10`, Rev.5 wiring, reading the gas flow meter, heartbeats HTTP 200 |
| rc.11 hardware check | PENDING: needs USB access to flash and a 5-minute live-path observation |
| Open PRs | none |

## What each recent release did

- rc.7: TLS heap fixes so HTTPS heartbeats work (asymmetric and dynamic Mbed TLS buffers, linker wraps, Wi-Fi RX buffer cap).
- rc.8: five-minute gas trend uploads.
- rc.9: Rev.5 pin map (GPIO42/40/41); GPIO47/48 rejected at compile time.
- rc.10: one shared diagnostic log copy (about 16 KB more internal heap).
- rc.11: live-path observability counters and serial lines; core dump attribution against the running ELF.

## Open issue: intermittent gas live upload

Details and the observation plan: [iot-gas-live.md](iot-gas-live.md).

The website shows live samples only some of the time. Website side was verified correct (lease renewal, numeric `live_until_utc`, operator access). Firmware drops samples older than 3.5 s and opens a new TLS connection per POST. Next step: flash rc.11, open the website gas page, record the rc.11 live counters for 5 minutes, then choose the fix (connection reuse, sample-age budget or lease timing) from evidence. The website now holds the last value (greyed) meanwhile.

## Earlier panic

The station restarted once with `resetReason=panic` around uptime 125 s on rc.10; the stored core dump belonged to an older build, so the cause is unknown. It did not recur in a later 13-minute capture. rc.11 labels stale dumps; capture serial if it happens again.

## Housekeeping

- `%USERPROFILE%\.platformio\packages-moved-20261203` can be deleted after owner approval.
- The gas flow monitor repository builds in `%USERPROFILE%\.platformio-gasflow` (merged on its `main`).
