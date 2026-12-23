# Workstream: intermittent gas live upload

## Symptom

With the website gas page open, the `flow-01` card shows "Live" with a fresh sample, then "Stale"/"Meter silent" for a while, then live again. Heartbeats and five-minute trend uploads succeed.

## What is already verified

- Website (v0.11.70+): the page renews a 45 s viewer lease every 20 s; the heartbeat ACK returns `live_until_utc` as a JSON number in Unix seconds and `live_interval_seconds` (default 2). Operators can renew the lease for the admin fleet. Integration tests use a real PostgreSQL, so the numeric type is proven.
- Website v0.11.71 holds the last accepted values greyed with age instead of clearing the gauge.
- Firmware ACK parsing: `firmware/include/iot_gas_ack.h` (numeric `live_until_utc` only; a string invalidates the ACK).
- Firmware sending rule: `firmware/src/iot_uplink.cpp`, priority heartbeat > newest trend point > live > stored records, with one stored record after three live samples in a row, one live POST per interval while the lease is active, sample must be younger than 3.5 s at selection (`FRESH_MS` in `firmware/include/flow_settings.h`) and 5 s before HTTPS (`GAS_LIVE_MAX_AGE_MS` in `firmware/include/iot_gas_contract.h`). Each POST opens a new TLS connection.

## rc.11 instrumentation (use it to decide the fix)

`/api/status` -> `iot`:

| Field | Meaning |
| --- | --- |
| `liveUntilUTC`, `liveLeaseSeenUTC`, `liveIntervalSeconds` | Last lease deadline parsed from any ACK, when a lease was last seen, cadence. |
| `liveAttempts`, `liveAccepted`, `liveFailures`, `liveLastHttp`, `liveLastError` | POST outcomes. |
| `liveDropped.stale`, `.noLease`, `.noSample`, `.sameSample` | Why a live slot was skipped before HTTPS. |
| `lastLiveSentUTC`, `lastLiveCapturedUTC`, `lastLiveSampleAgeMs` | Timing of the last sent sample. |

Serial lines: `[Gas live] decision=... lease=... effective=... interval=...` on decision changes and `[Gas live] result=... http=... error=... durationMs=... lease=...` per POST (rate-limited).

`recovery.crash.elfMatch` tells whether a stored core dump belongs to the running build.

## Observation plan (5 minutes, owner present, board on USB)

1. Flash the current release ([../skills/build-and-flash.md](../skills/build-and-flash.md)).
2. Open the website gas page (admin or operator) and keep it visible.
3. Passive serial capture for 5 minutes ([../skills/serial-and-status.md](../skills/serial-and-status.md)); if the PC can reach the station IP, also read `/api/status` every 60 s.
4. Classify:
   - many `noLease` while the page is open: lease not reaching the device (heartbeat interval vs 45 s lease, ACK parse) -> inspect ACK timing.
   - many `stale` / high `lastLiveSampleAgeMs`: sample older than the budget when its turn comes -> raise freshness of the queued sample or relax the selection budget within the website's accepted skew.
   - attempts with long `durationMs` (several seconds) and failures: TLS per POST too slow -> connection reuse / keep-alive (needs owner approval; TLS settings are guarded).
   - `noSample`: Modbus not producing fresh samples (check `gas.sample.ageMs`, poll period 1000 ms).
5. Write the finding with numbers into this file and open a fix branch with a regression test.
