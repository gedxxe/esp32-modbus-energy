# Connect a station to the website

**English** · [Bahasa Indonesia](id/WEBSITE_CONNECTION.md)

This guide takes one Heltec station from an empty website registration to an accepted reading. It covers power meters and the gas turbine flow meter, explains which name or ID belongs where, and lists the status codes that tell you what to fix. The protocol details live in [HTTPS uplink](IOT_HTTPS.md), [Gas turbine flow meter](FLOW_METER.md) and the website's `docs/iot.md`. This page only connects them in the order an engineer performs the work.

## Three kinds of identity

A station carries three independent identities. Mixing them up is the most common cause of a rejected upload, so decide all three before you register anything.

| Identity | Where it is set | Format | Purpose |
| --- | --- | --- | --- |
| Website source: `device_id`, `meter_id`, `meter_profile` | Website **Add meter** dialog, then compiled into the firmware from the downloaded header | 1 to 64 characters `A-Z a-z 0-9 _ -`, starting with a letter or digit | Authenticates HTTPS uploads and binds them to one meter and one profile. Fixed after registration. |
| Hardware Device ID | Derived by firmware from the factory MAC | 12 hexadecimal characters, for example `A1B2C3D4E5F6` | Unique AP name and hostname, `energy-a1b2c3d4e5f6`. Never sent to the website as `device_id`. |
| LoRa radio IDs: network, node, gateway | LoRa settings on the local dashboard | 16-bit numbers. Gateway default `1`, node default `2` | Addresses radio frames. Unrelated to the website IDs. |

The website card name (`display_name`, up to 80 characters) is a fourth, purely cosmetic label. You can rename it at any time without touching the firmware.

## Choose names before registering

`device_id`, `meter_id` and `meter_profile` cannot be edited after registration. A wrong name means archiving the source and registering a new one, and the old history stays under the old ID. Use a pattern that still makes sense when the fleet grows.

| Field | Recommended pattern | Example |
| --- | --- | --- |
| `device_id` | `<plant>-<area>-<kind>-<nn>` in lower case | `uniland-a-gas-01`, `jre-mdp1-pwr-03` |
| `meter_id` | Meter model and Modbus slave ID | `pm5110-s1`, `turbine-s1` |
| `meter_profile` | Exactly the profile key used by the firmware | `schneider-pm5100-dr`, `gas-turbine` |
| Card name | Free text for operators | `UNILAND Building A gas inlet` |

Never reuse a `device_id` for a different physical station, even after archiving. The website identifies an event by `device_id` plus `event_id`, so a reused ID can collide with old immutable events and return `EVENT_CONFLICT`.

The profile key must match the meter mode saved on the station. The firmware recognizes these keys for new sources.

| Meter | Profile key |
| --- | --- |
| Fort | `fort` |
| Habuer | `habuer` |
| Acrel ADL400 | `acrel-adl400` |
| Acrel ACR10R-DxxTE | `acrel-acr` |
| Acrel APM800/801/810 | `acrel-apm` |
| Schneider PM5110, Delivered + Received kWh | `schneider-pm5100-dr` |
| Gas turbine flow meter | `gas-turbine` |

`schneider-pm5100` and `adl400-legacy` only keep archived data readable. Do not register new sources with them.

## One station, one binding

A station compiles exactly one website binding. When the saved meter mode or power profile differs from the compiled `meter_profile`, the uploader stops with `active_meter_profile_mismatch` and sends nothing, which protects the website from receiving power data under a gas source or the reverse. To move a board from power to gas, register a second source with `gas-turbine`, download its header, rebuild and flash the image, and then save **Gas turbine flow meter** under **Meter mode**. The power archives on the board stay intact.

## Prepare the website deployment

The website operator completes this once per deployment. Check each item before provisioning the first station, because a station cannot tell a missing database migration from a broken network.

1. `APP_ORIGIN` and `IOT_PUBLIC_ORIGIN` hold the exact public HTTPS origin, without a path or trailing slash. The ingest endpoint is that origin followed by `/api/iot-ingest`.
2. `IOT_ENABLED=1`. Gas sources additionally need `IOT_GAS_ENABLED=1` and migration `013_iot_gas_live.sql`. The **Read now** button for power sources needs `IOT_MANUAL_REFRESH_ENABLED=1` and migration `010`.
3. The station must reach the endpoint without an interactive login. A Vercel preview protected by deployment authentication answers with its own 401 page, which the firmware reports as `heartbeat_401_upstream_protection`. Use a production or unprotected development domain for devices.
4. The firmware validates the server certificate with the ESP-IDF public CA bundle and never follows redirects. Register the final hostname, not a domain that redirects to it.

## Provision a power meter station

1. On the station's local dashboard, open **Meter setup**, select the installed meter and save. Compare the live kWh with the meter display before you go further. A station that reads the wrong register will upload the wrong number with a valid signature.
2. On the website, open **Smart Meter Reading**, choose **Add meter**, select the factory and the profile key from the table above, and enter `device_id` and `meter_id`.
3. Download the private header `iot_credentials.local.h` while the dialog still shows the key. The key is shown once. If it is lost, use **Replace key** and download a new header.
4. Copy the header unchanged to `firmware/include/iot_credentials.local.h`. Git ignores this file. Do not paste the key into chat, screenshots, commit messages or issue trackers.
5. Build and flash the `heltec_v3` image from the `firmware` directory as described in the [flashing guide](FLASHING.md). The header is compiled in, so each station needs its own build.
6. Connect the station to Wi-Fi in the network settings of the local dashboard and confirm that the clock is valid. TLS needs correct time.
7. Open `/api/status` or the dashboard status panel and wait for `iot.error` to read `heartbeat_accepted`. The website card then changes to **Connected** within one heartbeat, normally 60 seconds.
8. Wait for the next checkpoint at 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 or 19:00 WIB, or for the ten-minute live reading. Compare the website value with the meter display.

## Provision a gas flow meter station

Follow the power steps with these differences.

1. Save **Gas turbine flow meter** under **Meter mode** on the station and check standard flow and total against the meter display.
2. Register the source on the website with profile `gas-turbine`. The deployment must have `IOT_GAS_ENABLED=1` and migration 013.
3. After flashing, the card should read **Connected** within about 15 seconds, because gas heartbeats run more often than power heartbeats.
4. Open the gas card in the browser. While it stays visible, the website grants a live window and the station posts a fresh sample about every two seconds. Closing or hiding the card ends the window.
5. The first hourly record arrives shortly after the next whole UTC hour. Missing hours remain gaps and are never estimated.
6. With migration 014 applied, the website records gas trend points in five-minute UTC slots independently of the live window. The station uses a sample from the first 30 seconds of each slot and stops retrying at the two-minute deadline. The chart shows gaps for missing points.

## Read the station status

`/api/status` reports the uploader under `iot`. `phase` is 0 when uploads are disabled, 1 when idle or healthy, 2 while a request is in progress, 3 while waiting to retry and 4 when blocked until someone fixes the cause. `iot.error` names the current state and `iot.heartbeatError` keeps the last heartbeat failure visible.

For gas sources, `iot.trendSent` counts slots acknowledged by the website and `iot.trendDropped` counts discarded trend attempts since boot, once per slot. `iot.lastTrendUTC` is the scheduled Unix UTC second of the last acknowledged trend, or zero until the first acknowledgement. An absent trend migration can increase the drop counter while heartbeats, live and hourly uploads continue.

| Status | Meaning | Action |
| --- | --- | --- |
| `iot_header_not_compiled` | The build did not contain `iot_credentials.local.h` | Place the header in `firmware/include/` and rebuild |
| `iot_binding_invalid`, `iot_bearer_length_invalid`, `iot_endpoint_path_invalid` | The header was edited or truncated | Download a fresh header and do not edit it |
| `waiting_for_wifi_rtc` | No station connection or no valid clock | Check the network settings and the clock status on the local dashboard |
| `waiting_for_meter_mode` | No verified meter mode is saved | Save the meter mode on the station |
| `active_meter_profile_mismatch` | Saved meter mode differs from the compiled profile | Save the mode named by the header, or flash an image built for this meter |
| `heartbeat_accepted` | Authenticated contact works | None. Readings follow on their own schedule |
| `heartbeat_accepted_waiting_for_meter` | Website contact works but no fresh Modbus reading exists | Check RS485 wiring and meter settings |
| `heartbeat_device_unauthorized` | The website rejected the key | The key was replaced or the source was removed. Download a new header and reflash |
| `heartbeat_401_upstream_protection`, `heartbeat_403_upstream_protection` | A proxy or deployment protection answered instead of the application | Use an unprotected device-facing domain |
| `heartbeat_binding_mismatch`, `cloud_binding_mismatch` | `meter_id` or `meter_profile` differs from the website record | Rebuild with the header that belongs to this source |
| `heartbeat_endpoint_not_found`, `heartbeat_redirect_blocked` | Wrong host or a redirecting domain | Register the final HTTPS origin |
| `heartbeat_cloud_disabled` | `IOT_ENABLED` is off on the website | Ask the website operator to enable it |
| `gas_website_setup_required` | The website lacks the gas tables or grants | Apply migration 013 and set `IOT_GAS_ENABLED=1` |
| `heartbeat_tls_certificate_rejected` | Certificate or clock problem | Check the clock first, then the domain certificate |
| `heartbeat_tls_out_of_memory` | Not enough contiguous internal heap for TLS | Report the heap values in `iot` together with the active features |
| `heartbeat_rate_limited`, `http_rate_limited` | More than 120 requests per minute for this source | Make sure only one station uses this `device_id` |
| `checkpoint_window_hold` | Uploads pause around a power checkpoint | None. Uploads resume after the window |
| `clock_ahead_of_website` (4.2.0-rc.2 and later) | The station clock is more than 240 seconds ahead of the website, so readings are held while heartbeats continue | Correct the station clock. Readings resume after the next accepted heartbeat |
| `clock_reference_unknown` (4.2.0-rc.2 and later) | The station clock changed, or the last accepted heartbeat carried no usable website time | None if it clears after the next heartbeat. Otherwise check the website version |
| `event_id_conflict` | An event ID already exists with different content | Stop and investigate. This usually means a reused `device_id` |
| `archive_window_exceeded` | More than 30 days of power checkpoints are unacknowledged | Export the local archive and reconcile with the website operator |

From 4.2.0-rc.2, readings also wait for the first accepted heartbeat after each boot and after each station clock change. A payload rejection (`review_binding_or_payload`, `event_id_conflict` and similar) sets `iot.readingsBlocked` and stops readings until reboot while heartbeats keep the card **Connected**, so the cause stays visible. A confirmed rejection of the heartbeat itself sets `iot.heartbeatBlocked` and stops everything until reboot.

`iot.clockSkewSeconds` is the website time minus the station time, measured on each accepted heartbeat. The website rejects readings stamped more than five minutes in the future, so a station clock running ahead needs correction before readings can be accepted. Use **Sync RTC from this browser** on a computer with correct time.

### Gas live status

In `GET /api/status`, `iot.liveUntilUTC` is the deadline from the last accepted gas ACK, `iot.liveLeaseSeenUTC` records when a positive deadline was last decoded, and `iot.liveIntervalSeconds` is the decoded cadence. A deadline of zero means that ACK did not grant a lease. The effective lease can also clear locally after a clock revision or an upload error.

`liveAttempts` counts POST starts. `liveAccepted` and `liveFailures` count results, and `liveLastHttp` and `liveLastError` describe the last result. HTTP zero means the request produced no HTTP status. `liveDropped` groups skipped work as `stale`, `noLease`, `noSample` or `sameSample`. The worker counts each reason transition and each distinct sample under the same reason. A persistent condition without a new sample counts once.

`lastLiveSentUTC`, `lastLiveCapturedUTC` and `lastLiveSampleAgeMs` record the last POST start and selected sample. `lastGasSampleQueuedUTC` records the queue time of the latest fresh gas sample consumed by the worker, and `lastGasSampleAgeMs` is its age since the Modbus response. Timestamps are UTC seconds. An unset timestamp is zero. Heap fields `heap`, `heapMin` and `heapLargest` are in bytes.

Read the **Arduino IDE Serial Monitor OUTPUT** at **115200 baud**. The `[Gas live status]` line prints once per minute while the gas uplink worker runs. Its `drops` order is stale/no lease/no sample/same sample, and `effective` is the current local deadline. Copy the resulting OUTPUT into the support chat when reporting a problem.

## LoRa identifiers

The onboard LoRa link is optional and disabled by default. It does not replace the website binding. Today it uses the wire v1 protocol described in [LoRa protocol](LORA_PROTOCOL.md) and talks to the separate gateway firmware.

| Setting | Rule |
| --- | --- |
| Network ID | Same value on the gateway and every station that shares it |
| Gateway ID | The gateway's own ID, default `1`. Every station points to the same value |
| Node ID | Unique per station inside one network. Never leave several stations at the factory value `2` |
| Key | 32-byte key shared only between this station and its gateway, entered through the authorized dashboard |

Keep a plain table that maps each LoRa node ID to its website `device_id`. A gateway that forwards readings to the website needs exactly this mapping, and the radio IDs alone never prove which website source a frame belongs to. A practical rule is to number nodes in the same order as the `nn` suffix in `device_id`, for example node `3` for `uniland-a-gas-03`.

From 4.2.0-rc.2 a station can use the Adaptive-LoRa v7 scheduled protocol instead of wire v1. Select it in the **Adaptive-LoRa v7** panel after storing the station's client credential, then reset the station. Client IDs follow the Adaptive-LoRa registry, so with gateway `1` the usable client IDs are `2` to `129`, and the same node-to-`device_id` table applies. [Adaptive-LoRa v7 client](ADAPTIVE_LORA.md)

Each Adaptive-LoRa slot carries one record in the [LoRa application payload v1](LORA_APP_PAYLOAD.md) format. The gateway turns it into the same website JSON the station would send over HTTPS.

## Keep the key private

The bearer key is the only secret that lets a station write to the website. It sits in plain text in the private header and in the flash of the station that carries it. Store the headers outside the repository, give each station only its own image, and replace the key on the website if a board is lost or handed over. Replacing the key immediately stops uploads from the old image with `heartbeat_device_unauthorized`.
