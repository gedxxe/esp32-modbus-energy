# Adaptive-LoRa build dependency

**English** · [Bahasa Indonesia](id/ADAPTIVE_LORA.md)

The Heltec firmware build compiles selected Adaptive-LoRa 0.2.0-alpha.4 modules for secure wire v7 and schedule version 2. The [vendor snapshot](../firmware/lib/AdaptiveLoRa/PROVENANCE.md) records the pinned revision and byte-level hashes. The sources are kept unmodified so the station and the upstream gateway can build from the same protocol and radio implementations.

The `heltec_v3` environment defines `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128` and `ADAPTIVE_LORA_SECURE=1`. The compile anchor checks the wire version, schedule version and 32-byte bench payload size. The dashboard continues to offer only [Energy Station wire v1](LORA.md).

The [upstream PHY configuration](../firmware/lib/AdaptiveLoRa/include/radio_config.h) sets a provisional frequency of 915.0 MHz, 125 kHz bandwidth, SF9 control, SF7 to SF10 data, coding rate 4/5, an eight-symbol preamble, sync word `0x12` and a requested transmit power of 22 dBm. The upstream configuration must be changed for both roles before field use in Indonesia, where the AS923 plan uses 920 to 923 MHz.

## Station records

Three small records prepare the station for the Adaptive-LoRa client. They are defined and tested in [`adaptive_lora_store.h`](../firmware/include/adaptive_lora_store.h), and the firmware does not use them yet.

**Stack selection.** Two NVS banks, `lstk_a` and `lstk_b` in the `fort` namespace, store the selected LoRa stack, the telemetry policy and the telemetry interval, each with a generation counter and checksum. The newest valid bank wins. When no record exists the station keeps Energy Station wire v1. When records exist but none is readable, the station also keeps wire v1 and reports the damage, so a corrupted record can never switch the radio to Adaptive-LoRa by accident.

| Field | Values | Default |
| --- | --- | --- |
| Stack | wire v1, Adaptive-LoRa v7 | wire v1 |
| Telemetry policy | off, only while HTTPS is offline, always | only while HTTPS is offline |
| Telemetry interval | 10 to 1440 minutes | 10 minutes |

**Client credential.** The network owner runs the upstream `tools/secure_provision.py` without `--bin`, in a private directory outside any checkout. It writes one `gateway-<id>.csv` and one `client-<id>.csv` per station. A station accepts only its own client file. The parser requires the exact five lines the generator writes, with LF or CRLF line endings, and decodes two blobs that the station later stores under the upstream NVS names, `alora_v7cfg/device` and `alora_sec/v7`. It checks the device blob checksum, schema, client role, IDs and interval, then the v7 record header, matching IDs, registry membership, a non-zero generation, the uncompressed public key marker and a non-zero pair key. The network, gateway and node IDs therefore always come from the credential and cannot disagree with it.

A gateway file is refused with `gateway_credential_refused`, even when it is larger than the 1 KiB client limit, because it contains the network signing key and the keys of every client. Keep gateway files on the gateway and on protected offline storage only. The station shows a short `tag` derived from the credential generation so two people can confirm they hold the same generation. The tag is an identifier, not a secret or a checksum of the key. These checks run before anything is written. At runtime the unmodified upstream `NvsConfigStore` and `SecureLink` still decide whether the credential is usable.

**Delivery cursor.** A 24-byte record remembers the last durable record that the Adaptive-LoRa link accepted, separately for power checkpoints and gas hourly records. It stores the stream, day, slot or hour, a sequence number and the credential identity, which combines the network, gateway and node IDs with the generation. A cursor written under a different credential is ignored, so a new credential starts its delivery history again. The website deduplicates re-sent durable events by `device_id` and `event_id`, which makes that repetition safe.
