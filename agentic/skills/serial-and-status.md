# Skill: serial capture, status and crash decoding

## Passive serial capture (no reset)

Run with the PlatformIO Python (`%USERPROFILE%/.platformio/penv/Scripts/python.exe`), which has pyserial; the system Python does not.

```python
import serial
s = serial.Serial()
s.port, s.baudrate, s.timeout = "COM8", 115200, 1
s.dtr = False
s.rts = False
s.open()
# read lines for N seconds; drop or redact any line containing Authorization, bearer or token
```

Only one program may hold the port. Report the version banner, Wi-Fi state and IP, heap lines (free, minimum, largest block), heartbeat results, Modbus results and any panic or watchdog line.

## Status API

The station serves `http://<station-ip>/api/status` (and `/api/diagnostic`, `/api/system`). The laptop must be on the same network as the station (the station also runs its own access point at `192.168.4.1`). Useful fields:

- `iot`: heartbeat attempts/accepted/failures, `lastHttp`, TLS/transport errors, heap before POST, `clockSkewSeconds`, trend counters; from 4.2.0-rc.11 also gas live lease and live attempt/accept/drop counters.
- `gas.sample`: latest flow reading and `ageMs`; `meterSource.flow`: slave, baud, poll period.
- `recovery`: reset reason, previous run heap/uptime, crash summary with `elf` prefix. From rc.11 the crash record says whether the stored core dump matches the running firmware; an old dump from another build must not be read as the cause of the current reset.

## Decode a crash

Match the crash `elf` prefix to a build first: the app ELF SHA is in the image descriptor, or compute `sha256sum firmware/.pio/build/heltec_v3/firmware.elf`. Then:

```sh
xtensa-esp32s3-elf-addr2line -pfiaC -e <matching firmware.elf> <backtrace addresses>
```

Decoding with a different ELF gives misleading frames.
