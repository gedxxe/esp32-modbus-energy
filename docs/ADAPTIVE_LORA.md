# Adaptive-LoRa v7 client

**English** · [Bahasa Indonesia](id/ADAPTIVE_LORA.md)

A station can send its records over the Adaptive-LoRa scheduled protocol instead of Energy Station wire v1. Adaptive-LoRa is a time-slotted research protocol: the gateway transmits a signed beacon, each client requests a slot, the gateway grants it, the client sends encrypted DATA, and a signed bitmap confirms what arrived. This page explains how a station is set up for it, what it sends and how to read its status. The gateway side lives in the separate Adaptive-LoRa repository.

## How it fits in the firmware

Only one protocol can own the SX1262. The station chooses the owner once at boot from the saved protocol record. With Adaptive-LoRa selected, the wire-v1 service receives its settings with the radio switched off, so it never touches SPI, and a dedicated core-0 task named `adaptive-lora` runs the unmodified upstream client objects. With wire v1 selected, the Adaptive task is not created at all.

| Part | Core | Responsibility |
| --- | --- | --- |
| `adaptive_lora_link.cpp` | 0 | SX1262, DIO1 interrupt, beacon tracking, slot timing, signatures and encryption through the upstream `RadioDriver`, `SecureLink` and `MulticlientLink` |
| Adaptive section of `main.cpp` | 1 | Protocol record, credential storage, archive reads, record selection, delivery cursor |
| `adaptive_lora_sender.h` | 1 | Offer, retry and stop rules, tested natively |
| `adaptive_lora_web.cpp` | 0 | Dashboard routes and the `adaptiveLora` status object |

Core 0 never opens NVS. Core 1 reads the credential once at boot, validates it and hands a copy to the radio task, where an in-memory storage adapter serves it to the upstream `NvsConfigStore` and `SecureLink` loaders. Those loaders remain the authority on whether the credential is usable. The radio task runs at priority 5 so that HTTPS handshakes and dashboard work on core 0 cannot delay a slot, and it yields every millisecond. Interrupt completion times are latched by the upstream driver, so this polling period does not move slot timing.

## Set up a station

1. On a trusted computer, run the upstream `tools/secure_provision.py` from the Adaptive-LoRa repository without `--bin`, in a new private directory outside any checkout, for example `python tools/secure_provision.py --out PRIVATE_DIR --clients 4`. It writes `gateway-1.csv` and one `client-<id>.csv` per station. With gateway 1, client IDs start at 2.
2. Provision the gateway with `gateway-1.csv` using the Adaptive-LoRa procedure. Never copy that file to a station. It holds the network signing key and every client key, and the station refuses it with `gateway_credential_refused`.
3. Open the station dashboard, go to **Adaptive-LoRa v7**, choose that station's `client-<id>.csv` and select **Store credential**. The dashboard then shows the network, gateway and node IDs and a short tag. Compare the tag with another station of the same generation if you need to confirm that both came from one run.
4. Select **Adaptive-LoRa v7** as the protocol, choose the live kWh option and select **Save protocol**. Use **Restart device** in **Storage and restart**, or press RST. After restart the Adaptive-LoRa panel shows the active protocol. To use the Energy Station v1 radio controls again, save **Energy Station v1** and restart.
5. After the reset, the link phase changes from **Searching for the gateway beacon** to **Synchronised with the gateway** once the gateway is running and in range. Checkpoints and hourly gas records then move from the archive to the gateway.

Keep a table that maps each client ID to the website `device_id`, `meter_id` and `meter_profile` of that station. The gateway needs it to forward records to the website. See [Connect a station to the website](WEBSITE_CONNECTION.md).

## What the station sends

Each LoRa DATA slot carries one [application payload v1](LORA_APP_PAYLOAD.md) of at most 32 bytes, the per-client ceiling of the upstream build.

- **Power mode** sends every recorded checkpoint after the delivery cursor, oldest first, within the same 30-day window as the HTTPS uploader.
- **Gas mode** sends every recorded hourly gas record after the cursor, within the 62-day gas retention.
- **Live kWh** in power mode is optional. By default it is sent only while HTTPS is offline, meaning no authenticated heartbeat was accepted within 180 seconds. Durable records always go first.

A durable record stays in flight until the gateway's signed bitmap marks it accepted. Only then does the station write the delivery cursor, with a verified two-bank LittleFS write. A missing or unknown result re-offers the same bytes after 15 seconds, so a record is never skipped because of a radio outcome. Three consecutive `NOT_ADMITTED` refusals stop delivery with `payload_not_admitted`, which means the gateway build announces a smaller payload budget than the station expects. Live kWh is a snapshot and is dropped instead of retried.

An accepted record means that the gateway's receive callback took it. It does not prove that the website stored it, so the gateway must persist and forward records idempotently. Checkpoint and hourly gas JSON built from the payload is byte-identical to the station's own HTTPS body, so a record that reaches the website both ways is stored once. Live kWh event IDs differ by path: LoRa boot IDs have the top bit set and HTTPS boot IDs have it clear.

## Read the status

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
| `delivery.error` | `archive_read_retry`, `archive_corrupt_needs_review`, `archive_window_exceeded`, `payload_not_admitted` and similar |
| `link.stackFreeMin` | Lowest free stack of the radio task in bytes |

## Fixed radio settings

The [upstream PHY configuration](../firmware/lib/AdaptiveLoRa/include/radio_config.h) fixes 915.0 MHz, 125 kHz bandwidth, SF9 control, SF7 to SF10 data, coding rate 4/5, an eight-symbol preamble, sync word `0x12` and a requested transmit power of 22 dBm. On 2 December 2026 the project owner decided to keep 915.0 MHz for this integration. A different frequency is an upstream change that must be built into the gateway and every station together. The station dashboard shows these values but cannot change them.

## Build dependency

The firmware compiles 36 files from Adaptive-LoRa 0.2.0-alpha.4 (`e6181be`), unmodified, from the [vendor snapshot](../firmware/lib/AdaptiveLoRa/PROVENANCE.md). The `heltec_v3` environment defines `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128` and `ADAPTIVE_LORA_SECURE=1`. `adaptive_lora_link.cpp` asserts wire version 7, schedule version 2 and that the upstream 32-byte payload ceiling equals the station's `PAYLOAD_CEILING`. `tools/check_adaptive_lora.py` verifies every vendored byte in CI.

## Limits of the current evidence

All results come from host tests and the firmware build. No RF exchange between this firmware and a physical Adaptive-LoRa gateway has been recorded yet, and gateway forwarding to the website is a separate step in the Adaptive-LoRa repository. Stock NVS is not encrypted, so anyone with physical flash access can read the client key, as with the other credentials on this board.

## Station records

Three small records prepare the station for the Adaptive-LoRa client. They are defined and tested in [`adaptive_lora_store.h`](../firmware/include/adaptive_lora_store.h), and the runtime above uses them.

**Stack selection.** Two NVS banks, `lstk_a` and `lstk_b` in the `fort` namespace, store the selected LoRa stack, the telemetry policy and the telemetry interval, each with a generation counter and checksum. The newest valid bank wins. When no record exists the station keeps Energy Station wire v1. When records exist but none is readable, the station also keeps wire v1 and reports the damage, so a corrupted record can never switch the radio to Adaptive-LoRa by accident.

| Field | Values | Default |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Telemetry policy | off, only while HTTPS is offline, always | only while HTTPS is offline |
| Telemetry interval | 10 to 1440 minutes | 10 minutes |

**Client credential.** The network owner runs the upstream `tools/secure_provision.py` without `--bin`, in a private directory outside any checkout. It writes one `gateway-<id>.csv` and one `client-<id>.csv` per station. A station accepts only its own client file. The parser requires the exact five lines the generator writes, with LF or CRLF line endings, and decodes two blobs that the station later stores under the upstream NVS names, `alora_v7cfg/device` and `alora_sec/v7`. It checks the device blob checksum, schema, client role, IDs and interval, then the v7 record header, matching IDs, registry membership, a non-zero generation, the uncompressed public key marker and a non-zero pair key. The network, gateway and node IDs therefore always come from the credential and cannot disagree with it.

A gateway file is refused with `gateway_credential_refused`, even when it is larger than the 1 KiB client limit, because it contains the network signing key and the keys of every client. Keep gateway files on the gateway and on protected offline storage only. The station shows a short `tag` derived from the credential generation so two people can confirm they hold the same generation. The tag is an identifier, not a secret or a checksum of the key. These checks run before anything is written. At runtime the unmodified upstream `NvsConfigStore` and `SecureLink` still decide whether the credential is usable.

**Delivery cursor.** A 24-byte record remembers the last durable record that the Adaptive-LoRa link accepted, separately for power checkpoints and gas hourly records. It stores the stream, day, slot or hour, a sequence number and the credential identity, which combines the network, gateway and node IDs with the generation. A cursor written under a different credential is ignored, so a new credential starts its delivery history again. The website deduplicates re-sent durable events by `device_id` and `event_id`, which makes that repetition safe.
