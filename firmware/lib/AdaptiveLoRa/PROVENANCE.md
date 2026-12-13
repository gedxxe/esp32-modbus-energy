# Adaptive-LoRa Client dependency

Unmodified blobs from https://github.com/gedxxe/Adaptive-LoRa.git commit `c95ee94bd9d8a8faf2d600e053f406cc01cbeabe` (0.3.0-alpha.1, wire 7, schedule 4). See the [file hashes](provenance.json) and [license](LICENSE). The station owns startup, application delivery and persistence. No upstream console, display driver or entry point is included.

The station builds RadioLib with RADIOLIB_STATIC_ONLY=1 and uses ADAPTIVE_LORA_SECURE_APP_ONLY=1. ADAPTIVE_LORA_SCHEDULER selects 1 for FRESHNESS or 0 for ROTATION. Only a Gateway ranks positions.
