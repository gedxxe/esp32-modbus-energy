# Adaptive-LoRa Client experiment 0.1.0

Branch `LoraExperimentalv0.1.0` starts at station `5a5d2c476273e6ec6ad3b4e1f72082a2d139b270` (4.2.0-rc.12). The new dependency is Adaptive-LoRa `c95ee94bd9d8a8faf2d600e053f406cc01cbeabe` (0.3.0-alpha.1). The old snapshot was `e6181be081638f9ebb29b0a94bff488161cdcfbf` (0.2.0-alpha.4).

## Compatibility decision before implementation

The station already selects one SX1262 owner at boot. Wire v1 remains the default. Only the optional Adaptive Client changes. The existing application bytes, HTTPS path and accepted-bitmap cursor remain independent. Wire v7 retains a 28-byte header, but the schedule field at offset 24 changes from 2 to 4. These revisions cannot operate together. Use a matching Gateway with ordinary application delivery (configuration version zero), 32-byte ceiling and matching registry and RF profile. The optional record-delivery extension is outside this contract.

The old 24-byte schema 1 and AL07 pair lacks a regional profile. Preserve it in place for rollback. Require explicit reprovisioning with schema 3 application credentials and profile-bound AL08 for this experiment. Store the new pair together under a separate key. Do not infer site facts, transplant a single-sided frequency change or permit an unprofiled fallback. Both peers must use the same reviewed settings. No Gateway firmware is deployed here.
