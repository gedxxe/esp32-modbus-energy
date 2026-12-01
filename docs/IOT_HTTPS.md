# Development HTTPS uplink

**English** · [Bahasa Indonesia](id/IOT_HTTPS.md)

The public Heltec image runs as a local logger and ships without HTTPS credentials. The opt-in development uplink uses the existing device ingest contract with TLS server, hostname and time validation. Build with a local ignored credentials header only for a private device test. The packaging tool rejects that header.

Heltec uses internal DRAM for TLS. Inspect the free internal heap, largest contiguous block, transport code and heartbeat response before treating an endpoint as reachable. Measure under concurrent Wi-Fi, LoRa and browser load. The PSRAM telemetry fields remain available for API compatibility and report zero on Heltec. A verified server response is required for delivery acceptance. See [validation](VALIDATION.md) for the current field gates.
