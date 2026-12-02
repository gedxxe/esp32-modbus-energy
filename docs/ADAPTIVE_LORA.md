# Adaptive-LoRa build dependency

**English** · [Bahasa Indonesia](id/ADAPTIVE_LORA.md)

The Heltec firmware build compiles selected Adaptive-LoRa 0.2.0-alpha.4 modules for secure wire v7 and schedule version 2. The [vendor snapshot](../firmware/lib/AdaptiveLoRa/PROVENANCE.md) records the pinned revision and byte-level hashes. The sources are kept unmodified so the station and the upstream gateway can build from the same protocol and radio implementations.

The `heltec_v3` environment defines `ADAPTIVE_LORA_MULTICLIENT=1`, `ADAPTIVE_LORA_LINK_ADAPTATION=1`, `ADAPTIVE_LORA_ROTATING=1`, `ADAPTIVE_LORA_REGISTERED_CLIENTS=128` and `ADAPTIVE_LORA_SECURE=1`. The compile anchor checks the wire version, schedule version and 32-byte bench payload size. The dashboard continues to offer only [Energy Station wire v1](LORA.md).

The [upstream PHY configuration](../firmware/lib/AdaptiveLoRa/include/radio_config.h) sets a provisional frequency of 915.0 MHz, 125 kHz bandwidth, SF9 control, SF7 to SF10 data, coding rate 4/5, an eight-symbol preamble, sync word `0x12` and a requested transmit power of 22 dBm. The upstream configuration must be changed for both roles before field use in Indonesia, where the AS923 plan uses 920 to 923 MHz.
