# LoRa application payload v1

**English** · [Bahasa Indonesia](id/LORA_APP_PAYLOAD.md)

This specification defines the application bytes a meter station can pass to a future Adaptive-LoRa integration. The shipping firmware uses only the [Energy Station v1 wire protocol](LORA_PROTOCOL.md). Application payload v1 has a separate version field and is currently exercised by host tests.

## Payload budget

Adaptive-LoRa at `e6181be081638f9ebb29b0a94bff488161cdcfbf` defines a 96-byte frame budget and a 28-byte header, leaving 68 payload bytes. The four-byte multiclient prefix leaves 64 bytes in `PayloadPort`. The secure adaptive runtime uses a 32-byte per-client ceiling. It passes the roster budget to the link, rejects larger submissions and refuses payloads beyond the budget announced for the client. See `include/project_config.h:22,33–34`, `src/common/protocol/multiclient_protocol.h:34–35`, `src/app/payload_port.h:29–34,50`, `include/research_roster.h:6–9`, `src/app/firmware_runtime.cpp:196–197,286–288` and `src/app/multiclient_link.cpp:72,742–744` at that commit.

The firmware constant `PAYLOAD_CEILING` is a cross-repository contract and must match `multiclient::kBenchPayloadBytes` in the gateway build. Update the constant and this specification together when that gateway value changes. Secure wire v7 DATA occupies 48 bytes plus the application length on air, including the 16-byte authentication tag. See `src/common/protocol/multiclient_protocol.h:112` and `src/common/protocol/secure_wire.h:9`.

An Adaptive-LoRa ACK confirms that the gateway receive callback accepted the bytes. Website persistence requires a separate delivery result. Gas live and heartbeats have no encoding in this version. The gas live sample becomes stale after about 11 seconds, while LoRa scheduling is 15 seconds or slower. A later gateway design can define presence handling.

## Binary layout

All multibyte fields are little-endian. `f32` and `f64` carry IEEE 754 binary32 and binary64 values. Each kind begins with the same three bytes.

| Offset | Type | Field | Value |
| ---: | --- | --- | --- |
| 0 | u8 | Magic | `0x4D` |
| 1 | u8 | Version | `1` |
| 2 | u8 | Kind | `1` power checkpoint, `2` power telemetry, `3` gas hourly |

| Kind | Fields after kind (byte offset) | Total bytes |
| --- | --- | ---: |
| Power checkpoint | `u8 profile` (3), `u8 slot` (4), `u16 WIB day` (5), `u8 start offset` (7), `u8 capture offset` (8), `f64 energy_kwh` (9) | 17 |
| Power telemetry | `u8 profile` (3), `u8 flags` (4), `u32 boot ID` (5), `u32 sequence` (9), `u32 captured_utc` (13), `f64 energy_kwh` (17), optional `f32 current_a` (25) | 25 or 29 |
| Gas hourly | `u8 UTC hour` (3), `u16 UTC day` (4), `u8 start offset` (6), `u8 capture offset` (7), `f64 total_nm3` (8), `f32 temperature_c` (16), `f32 pressure_kpa` (20), `f32 actual_m3h` (24), `f32 standard_nm3h` (28) | 32 |

The power profile is a valid immutable [power profile ID](METER_PROFILES.md), including historical profile IDs. The power checkpoint slot is `0..9`, and its day is `CaptureDay.number` in WIB. The gas profile is implied as `gas-turbine`. Its index is the UTC hour `0..23`, and its day is the scheduled UTC hour epoch divided by 86,400. The codec validates both day values against the existing calendar range, whose last day number is 47,481. Encode checks the full input day before narrowing to `u16`.

Checkpoint times are reconstructed by adding the encoded second offsets to `captureTarget(day, slot)` for power or `hourAt(day, hour)` for gas. Both offsets must be within 0–5 seconds. Capture must follow or coincide with start and may be at most two seconds later. Telemetry carries an absolute UTC epoch in seconds. Its boot ID and sequence are nonzero. Bit 0 is set when current is present, and all other flag bits must be zero. There are no reserved bytes.

The codec requires the exact size for the kind and flags. Energy, present current and gas total must be finite. Current must also fit in binary32. The gas formatter omits non-finite optional measurements. The website event builders apply the existing admission and formatting rules.

## Gateway identity and website delivery

The gateway stores an explicit binding for each authenticated LoRa client ID.

| Gateway binding field | Source |
| --- | --- |
| LoRa client ID | Provisioned Adaptive-LoRa sender identity |
| `device_id` | Website registration for the station |
| `meter_id` | Website registration for the bound meter |
| `meter_profile` | Website profile key. It must match the power profile ID or the implied gas profile. |

Provision these associations on the gateway. The gateway never infers a website identifier from the payload, a LoRa client ID, a factory MAC or a Modbus slave ID.

The website validates the request, rebuilds the event in a fixed key order and hashes `JSON.stringify` of that normalized object. Whitespace and input key order do not affect the hash. The values still matter, including IDs, timestamps, decimal strings with six fractional digits and the presence or omission of optional readings. A repeated `device_id` and `event_id` receives a 200 duplicate response when the hash matches and a 409 `EVENT_CONFLICT` when it differs. See website commit `77a0cca70b00db886c3b8d6baf71707ee204e7b0`, `iot-contract.js:165–247,249–338` and `server/iot.js:88–97,162–172`.

For power and gas checkpoints, the transmitted fields preserve the inputs needed to reproduce the station's HTTPS JSON byte for byte. This gives both paths the same normalized values for the same reading and binding. For telemetry, the comparison uses the existing telemetry builder with the current rounded to binary32 and widened to double before formatting. This can change the decimal string compared with the station's original double. The station must never issue the same boot ID and sequence pair on both paths, because that would reuse `live_<boot>_<seq>` and could cause a 409. A later station integration will assign telemetry identity through a single owner. The gateway forwards the received identity.

The [canonical vectors](lora-app-payload-v1-vectors.json) include encoded hex, byte counts and exact website JSON for the checkpoint kinds and both telemetry variants.
