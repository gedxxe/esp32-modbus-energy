# Checks and CI

No custom git hooks. Run these locally before a PR; CI runs the same and more.

| Command | Checks |
| --- | --- |
| `powershell -NoProfile -ExecutionPolicy Bypass -File tools/test.ps1` | Native host regression tests (checkpoints, Modbus, gas contract, LoRa, storage, crash records). Exit code must be 0. |
| `python tools/check_docs.py` | Markdown links and anchors (all tracked `.md`, including `agentic/`), SVGs, wiring netlists, pin map and version consistency. |
| `python tools/check_web.py` | Web bundle source hashes, generated header and gzip budget. |
| `python tools/security_audit.py --current` | Credential patterns and recovery-password rules. Not a complete secret detector. |
| `python tools/test_iot_status_schema.py` | `/api/status` IoT field schema. |
| `IOT_WEB_CONTRACT_PATH=<website checkout>/iot-contract.js node tools/test-iot-gas-contract.cjs` | Firmware gas bodies against the website validator. Without the variable it prints `SKIP`, which is not a pass. |

`node tools/build-web.cjs` requires Node 24.22.1 exactly; this machine defaults to Node 22.16.0. Use `npx node@24.22.1 tools/build-web.cjs`, or the cached binary `%LOCALAPPDATA%/npm-cache/_npx/<hash>/node_modules/node/bin/node.exe` (find it with `ls`).

CI workflow "Firmware and documentation" (`.github/workflows/ci.yml`): `logic-and-docs` (source audit, native tests, docs/assets), `firmware` (managed core, Heltec build, standalone diagnostic sketch, HTTPS variant with synthetic credentials, about 17-20 minutes) and `browser` (web assets and Playwright suites).
