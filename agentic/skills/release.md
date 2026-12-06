# Skill: firmware release

## Version

`firmware/include/version.h` is the firmware version (`4.2.0-rc.N`). A release bump touches the same set every time: `version.h`, `package.json` and `package-lock.json`, `firmware/lib/FortMeter/library.properties`, the banner in `firmware/lib/FortMeter/src/FortDiagnostics.h`, `examples/FortSerialDebug` (INO and both READMEs), both READMEs, `docs/MANUAL.md` and `docs/REFERENCE.md` (English and Indonesian), `docs/assets/badges/firmware.svg` (regenerate with `python tools/generate_docs.py`), `web/bundle.json` (rebuild with `node tools/build-web.cjs` using Node 24.22.1 exactly), and a new section in `CHANGELOG.md`, `CHANGELOG.id.md`, `docs/VALIDATION.md` and `docs/id/VALIDATION.md`. Find every current-version reference with `git grep -l 4.2.0-rc.N`. Keep historical sections unchanged.

## Local gates

```sh
powershell -NoProfile -ExecutionPolicy Bypass -File tools/test.ps1   # native host tests, exit code 0
python tools/check_docs.py      # links, SVGs, pin map, version consistency
python tools/check_web.py       # web bundle hashes and generated header
python tools/security_audit.py --current
python tools/test_iot_status_schema.py
"$USERPROFILE/.platformio/penv/Scripts/pio.exe" run -d firmware -e heltec_v3                                      # provisioned build, report RAM/Flash lines
```

## CI and merge

CI jobs `browser`, `firmware` (about 17-20 minutes, includes a clean SDK build) and `logic-and-docs`. Watch once in the background, then merge only on all-green with `gh pr merge <n> -R gedxxe/esp32-modbus-energy --merge --match-head-commit <sha>`. Afterwards fast-forward the owner's checkout with `git pull --ff-only` and confirm `iot_credentials.local.h` and untracked owner files are still present.
