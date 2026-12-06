# Checks and CI

No custom git hooks. Run these locally before a PR; CI runs the same and more.

| Command | Checks |
| --- | --- |
| `powershell -NoProfile -ExecutionPolicy Bypass -File tools/test.ps1` | Native host regression tests (checkpoints, Modbus, gas contract, LoRa, storage, crash records). Exit code must be 0. |
| `python tools/check_docs.py` | Markdown links and anchors (all tracked `.md`, including `agentic/`), SVGs, wiring netlists, pin map and version consistency. |
| `python tools/check_web.py` | Web bundle source hashes, generated header and gzip budget. |
| `python tools/security_audit.py --current` | Credential patterns and recovery-password rules. Not a complete secret detector. |
| `python tools/test_iot_status_schema.py` | `/api/status` IoT field schema. |
| `node tools/test-iot-gas-contract.cjs` | Firmware gas bodies against the website validator (needs a website checkout). |

CI workflow "Firmware and documentation" (`.github/workflows/ci.yml`): `logic-and-docs` (source audit, native tests, docs/assets), `firmware` (managed core, Heltec build, standalone diagnostic sketch, HTTPS variant with synthetic credentials, about 17-20 minutes) and `browser` (web assets and Playwright suites).
