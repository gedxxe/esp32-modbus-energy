# Hardware session template

Use when the owner says the board is connected. Send to a worker (or follow it yourself) as one message.

```markdown
The owner says the station is connected now. Do only this, once, in order:
1. `"$USERPROFILE/.platformio/penv/Scripts/python.exe" -m serial.tools.list_ports -v`: expect CP2102 10C4:EA60 (normally COM8). If absent, stop and report what you see.
2. Confirm no other pio.exe or serial reader is running.
3. Build <branch/sha> in a checkout that has the private header, verified with `test -f firmware/include/iot_credentials.local.h && git check-ignore -q firmware/include/iot_credentials.local.h || { echo "NOT PROVISIONED"; exit 1; }` (note: `tools/check_iot_provision.py` only runs a self-test and prints PASS even without the header, and the build also succeeds without it, so neither proves the image is provisioned); an unprovisioned image removes the station website credentials. Build command: `"$USERPROFILE/.platformio/penv/Scripts/pio.exe" run -d firmware -e heltec_v3`.
4. Upload with `PYTHONIOENCODING=utf-8 "$USERPROFILE/.platformio/penv/Scripts/pio.exe" run -d firmware -e heltec_v3 -t upload --upload-port <port>`; expect "Hash of data verified" for all four regions. Never erase.
5. Passive serial capture for <N> minutes (dtr/rts False before open). Redact Authorization/bearer/token lines.
6. Report: version banner, reset reason, Wi-Fi/IP, heap free/min/largest, heartbeat result, Modbus result, <task-specific counters>, any panic (decode with the matching ELF).
7. Delete any credentials copy; git status clean.
```
