# Agents

Roles are defined once in the website repository (`gedxxe/Midea-JRE-UNILAND-Waste-Calculator`, `agentic/README.md`): coordinator, workers, reviewer, the models in use and the owner.

Firmware-specific expectations for workers:

- Name the exact files, the target environment `heltec_v3`, and whether the task needs hardware (COM port) or only host tests.
- Never start a second PlatformIO build while one is running on the machine; never interrupt package installation.
- Hardware steps are skipped and reported PENDING when the board is not connected; do not poll for the port.
