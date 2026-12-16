# Adaptive-LoRa Client dependency

Unmodified blobs from https://github.com/gedxxe/Adaptive-LoRa.git commit `c95ee94bd9d8a8faf2d600e053f406cc01cbeabe` (0.3.0-alpha.1, wire 7, schedule 4). See the [file hashes](provenance.json) and [license](LICENSE). The station owns startup, application delivery and persistence. No upstream console, display driver or entry point is included.

The station builds RadioLib with RADIOLIB_STATIC_ONLY=1 and uses ADAPTIVE_LORA_SECURE_APP_ONLY=1. ADAPTIVE_LORA_SCHEDULER selects 1 for FRESHNESS or 0 for ROTATION. Only a Gateway ranks positions.

**Local patch (owner decision, 2026-12-14).** `include/board_profile.h` opens the Heltec V3.4 HF band from 902-928 MHz to 863-928 MHz (`bandLowKhz` 902000 -> 863000) so `EU_868_SRD` can be provisioned. It is listed under `local_patches` in [provenance.json](provenance.json) with the hash of the upstream blob it replaces, and it is identical in the Gateway and the Client. Regional profiles still bound every channel, power and duty value; `EU_868_SRD` keeps its 1 % per hour duty limit.
