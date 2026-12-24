# Operations

How to build, flash, observe, test and release. Commands run in a computer terminal at the repository root unless a line says otherwise. What needs the owner's yes is in [AGENTS.md](../AGENTS.md#needs-the-owners-approval-each-time). The steps for people are in the [manual](../docs/MANUAL.md#3-build-and-flash).

## Build

```sh
python tools/setup-core.py          # once: pinned pioarduino Core, prints its interpreter
pio run -d firmware -e heltec_v3
```

- If `pio` is not on the PATH, use `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`. The Python next to it has pyserial and esptool 5, the system Python has not.
- Never interrupt a build that installs packages: a half-unpacked framework breaks every later build.
- `setup-core.py` refuses to replace another Core. Set `PLATFORMIO_CORE_DIR` to a separate directory without spaces and run it again.
- A build without `firmware/include/iot_credentials.local.h` succeeds, but that image has no website access. `tools/check_iot_provision.py` tests only itself and does not prove that an image is private. Check before a private build:

```sh
test -f firmware/include/iot_credentials.local.h && git check-ignore -q firmware/include/iot_credentials.local.h || echo "NOT PROVISIONED"
```

- In a worktree, copy the header of the right station from the owner's checkout only for that build and delete the copy afterwards. Never print it.
- Label every private image with station, version and commit. No serial line prints the device ID.

### SDK cache

`tools/sdk_bootstrap.py` builds the SDK once into `<PLATFORMIO_CORE_DIR>/midea-sdk-cache/<key>`. The key is a hash of platform, board, SDK options, component pins, flash settings and build flags. A new key takes 18 to 35 minutes. A cache is usable only when its `verified-sdk.json` matches the installed libraries. Success prints `PASS: verified Heltec SDK cache, certificate date checks and internal TLS allocator`.

| Message | Cause and step |
| --- | --- |
| `Error removing framework libs` | VS Code or antivirus holds `packages/framework-arduinoespressif32-libs`. Close it and build again |
| `MissingPackageManifestError` | An installation was interrupted. Delete that one package folder and build once without interruption |
| `FRAMEWORK_DIR None` | Another project replaced the framework. Build this project once and give the other one its own Core directory |
| `UnicodeEncodeError` in an upload | Set `PYTHONUTF8=1` before output goes to a file on Windows. Otherwise esptool can stop in the middle of the flash |

## Flash

Only with the owner's yes for this unit. For an installed station follow the steps in the [manual](../docs/MANUAL.md#3-build-and-flash). They write only the application at `0x10000`.

```sh
<that Python> -m serial.tools.list_ports -v     # CP2102, 10C4:EA60. Not there: stop and report, do not poll
PYTHONUTF8=1 pio run -d firmware -e heltec_v3 -t upload --upload-port <port>
```

The upload leaves settings and records. Expect `Hash of data verified` four times, then a reset. It uses the image of this checkout, so it needs the right header.

If an upload stops, end the stray esptool process and run the same upload once more. Do not erase. If the port is busy, find the program that holds it, and ask before you close an editor of the owner.

## Observe

### Serial console

115200 baud, one program at a time. Set DTR and RTS to off before the port opens, otherwise the board resets.

```python
import serial
s = serial.Serial()
s.port, s.baudrate, s.timeout = "COM5", 115200, 1
s.dtr = s.rts = False
s.open()   # read for N seconds; drop every line with Authorization, bearer or token
```

| Line | Tells |
| --- | --- |
| `[Boot] Energy Station` | Version. Next lines: reset reason and the last sample of the previous run |
| `[Storage] LittleFS mount=` | `OK`. With `FAILED` no gas hour and no archive file is saved |
| `[Clock] source=` | `rtc`, `ntp` or `none` |
| `[Heap]`, each minute | Free heap, lowest value, largest block. `main_min=0` alone is no fault |
| `[HeapUse]` | Need of the last HTTPS session and page. `rescue` above 0: only emergency uploads |
| `[HTTPS]` | Heartbeats accepted and failed, last error, memory failures |
| `[Upload]` | Position (`ack day= slot=`), waiting, dropped, refused, set aside, seconds to the next attempt |
| `[Upload] live http=200 2310 ms: connect 420, TLS 1380, request 12, answer 498 ms` | One line for each request: `heartbeat`, `live`, `record`, `trend` or `probe`. `connect` is the name and the TCP connection, `TLS` the handshake, `answer` the time of the website. A failed request ends with the step in which it stopped |
| `[Gas live]` | Decision and result of live values |
| `[Stack]` | Least free stack of each task |

The lowest heap of the SDK adds the lowest values of separate areas from different moments: a lower bound.

### Status API

`http://<station>/api/status`, `/api/diagnostic`, `/api/system`, `/api/crash`. The access point of the station is `192.168.4.1`. The answer of `/api/status` holds a session `token`: leave it out of reports. The page itself needs heap, so do not open it while you measure the idle heap.

- `iot`: heartbeats, `lastHttp`, `lastAckDay`, `lastAckSlot`, `cursorVerified`, `trendQueued`, `recordsSetAside`, `clockSkewSeconds`, live counters.
- `gas.sample`: last flow reading and its age. `recovery`: reset reason, previous run, crash.
- `accepted` counts live and stored readings together, `trendSent` trend points. The position of the stored records is `lastAckDay` and `lastAckSlot`.

### Crash

Compare the ELF prefix of the crash record with the build first (`elfMatch`). A decode with another ELF gives wrong names.

```sh
sha256sum firmware/.pio/build/heltec_v3/firmware.elf
xtensa-esp32s3-elf-addr2line -pfiaC -e <matching firmware.elf> <addresses>
```

The tool is in `packages/toolchain-xtensa-esp-elf/bin` of the Core. Keep the dump private (`D6`).

## Checks

- `tools/test.ps1` runs the host tests. Three of them (website answers, uploader, soak) print `SKIP` there and run in CI. `SKIP` is not a pass. The old MinGW accepts code that CI refuses, so test with a current GCC too. On Linux use the commands in `.github/workflows/ci.yml`.
- `python tools/test_iot_status_schema.py`: fields of `/api/status`.
- `IOT_WEB_CONTRACT_PATH=<website>/iot-contract.js node tools/test-iot-gas-contract.cjs`: gas messages against the website, after PlatformIO has installed ArduinoJson.
- `npm run test:ui` and the other `test:*` scripts in `package.json`: the generated page against a mock.
- `npm run build:web` needs exactly Node 24.22.1, for example `npx node@24.22.1 tools/build-web.cjs`.

### Memory numbers

After a change of static data, a stack or a queue, build the HTTPS variant and refresh the numbers. CI compares them.

```sh
python tools/memory_docs.py measure firmware/.pio/build/heltec_v3/firmware.elf firmware/.pio/build/heltec_v3/firmware.map
python tools/generate_docs.py
```

## Release

1. Set the version in `firmware/include/version.h`, `package.json`, `package-lock.json`, `firmware/lib/FortMeter/library.properties`, the banner in `FortDiagnostics.h`, the comment in `FortSerialDebug.ino`, `README.md` and a new entry in `CHANGELOG.md`. Rebuild `web/bundle.json`. `git grep` for the old version finds the rest, for example both manuals and the reference.
2. Run the checks in [AGENTS.md](../AGENTS.md#commands) and a build. Note RAM and flash use.
3. Open a pull request. Look at CI once in the background. Merge the audited commit only: `gh pr merge <n> --merge --match-head-commit <sha>`.
4. For a package, build from a clean checkout without the private header, then `python tools/package.py`. It refuses an image that holds a device key or a website endpoint, checks the partition table and offsets and writes ZIP, images, `FLASHING.md` and SHA-256 list to `output/releases`.
5. Update [current-state.md](current-state.md).

CI, workflow "Firmware and documentation":

- `logic-and-docs`: secret scan with history, provenance, host tests, figures and documents. Up to 10 minutes.
- `firmware`: clean SDK build, uploader tests, stack check, sketch, HTTPS variant with invented credentials, memory numbers. About 17 to 20 minutes.
- `browser`: page bundle and Playwright.

## Bench checks

The numbers are shared with the Gateway repository. Write results with date, image and unit into the evidence table of the [reference](../docs/REFERENCE.md#evidence). Before that nobody reduces a stack, changes a heap limit or calls an upload problem solved.

### Update of a unit

Before the first flash: CI is green on that commit, the image ran on a bench board, the old image is at hand, version and wires are known, the CSVs are exported, and the last acknowledged day and slot are written down. If the owner skips the bench, say so in the report. During the start nobody presses USER: holding it can format the storage.

Checks 1 to 7 decide in 15 minutes whether a unit may stay alone. If 2, 3 or 7 fails, put the old image back. One from before rc.9 also needs the old wires.

| # | Check | Pass |
| --- | --- | --- |
| 1 | `[Upload] ack day= slot=` after the update | Same as before or later |
| 2 | `[Heap]` 5 minutes after the start, no page open | Private root CA: free at least 67,328, largest at least 17,396. Below 50,944 free: do not leave it alone. Public bundle: 77,568, 28,672 and 53,248 |
| 3 | `[HeapUse] refused` | `rescue=0`, `https_low` does not grow |
| 4 | `[HeapUse] https least=` | At least 23,296. Below 13,312 is a fault |
| 5 | `[HTTPS] memory_failures=` | 0 |
| 6 | `[HTTPS] hb_ok=` | Grows |
| 7 | Trend and stored records | Both move within 10 minutes, the meter answers, one full hour or checkpoint is saved and visible on the website |

### Open

rc.13 and rc.14 passed 1 to 7 only in parts, on bench boards without a meter: storage mount, heartbeats and heap (2 to 6). Refused records (18), the choice of the gas mode (49), the mismatch of mode and card (50), the time server (52) and a record from the future (54) passed on rc.14. Everything below is open.

- **With a meter:** 1 and 7 complete.
- **24 hours:** 8 backlog returns to 0 or 1. 9 `dropped=`, `bad_days=`, `refused=` stay 0. 10 the website has 24 hours of a day. 11 no steady fall of the heap; one step of 16 KB after the first diagnostic command is normal. 12 page open for 30 minutes during a backlog, `page least` at least 13,312. 13 the largest block returns about 120 s after the last page. 14 every task keeps 1,024 bytes of stack. 15 copy the `[HeapBoot]` lines.
- **Faults, bench only:** 16 Wi-Fi off for 30 minutes, nothing dropped. 17 ten power cuts during uploads, no hour with `saved UTC hour` is missing. 19 400 for 20 trend points: at most 5 are given up, `held=1`, normal after the next acceptance. 20 damaged day file, also with an older `.bad` present: kept, and the hour is saved. 21 page open, 60 days of records: no repeated `damaged` or `cannot be read now`. 22 power unit restarted after two checkpoints: both are there. 45 new device ID on old storage: `cursorVerified: true`, only waiting readings arrive under the new card.
- **PEAP:** 23 new login during an upload, `[HeapTLS] main_min=` above 4,096. Below: update no more units. 24 a page during an upload waits, then loads.
- **LoRa:** 25 one damaged archive day, later days go on. 26 change of transport 30 s before a full hour: the hour is saved first. 48 change from Wi-Fi to LoRa: the first record comes after the HTTPS position, one older record is allowed. 53 no Gateway: every LoRa turn ends after 10 minutes with `no Gateway Beacon within the failure window`. A unit with rc.15: a late hour of the old UTC day also arrives over LoRa.
- **Clock:** 51 no DS3231, router without internet, restart from the page: `NTP clock carried over the restart`, next hour recorded. 52 in part: with a time server that is not yet synchronised, `[NTP] no answer` after 15 minutes, then the clock follows. The drift over 72 hours was not measured.
- **Flash:** the list of 16 refused records after a restart, and the reaction to a failing flash.

To repeat 54, give the board stored hours that are not uploaded, stop the test website, set a `time-server` that answers a time before the newest hour but on the same WIB day, and press RST. The restart of the page would keep the old clock. Then start the website. Only hours up to the station clock may arrive, the next one when its time comes. Correct the time server, press RST, and the rest arrives once.

### Gas live values

The website shows live values only at times. Its side is verified: the page renews a lease of 45 s every 20 s, and the heartbeat answer carries `live_until_utc` as a number. The station drops samples older than 3.5 s and opens a TLS connection for each POST.

Connect a meter, open the gas page of the website and capture serial output for five minutes. Then read the live counters of `iot` and the `[Gas live]` lines:

- Many `noLease` while the page is open: the lease does not reach the station. Look at heartbeat interval and answer.
- Many `stale` or a high sample age: the sample is too old when its turn comes. Look at the age limits.
- Long `durationMs` and failures: one TLS connection for each POST is too slow. Keeping it open needs a heap measurement and the owner's yes.
- Many `noSample`: the meter side. Look at `gas.sample.ageMs`.
