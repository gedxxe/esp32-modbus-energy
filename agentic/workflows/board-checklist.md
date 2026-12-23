# Board checklist, Client 4.2.0-rc.15

For the day a board is available. Host tests and CI builds are software evidence only. rc.13 ran on a bench board on 2026-12-23, see below. rc.14 ran there on the same day without a meter and without LoRa, see the [validation log](../../docs/VALIDATION.md#2026-12-23--client-420-rc14-on-a-bench-board).

Read the serial lines at 115200 baud. Only the owner decides when a unit is flashed.

Where a number comes from: **source** is a limit in the code, **calculated** comes from the sizes in the linked image, **estimate** needs this check. The check numbers are shared by the Client and Gateway repositories.

## Bench result of rc.13, 2026-12-23

Two spare boards, no DS3231, no RS485 meter, a few hours. Values are in [VALIDATION.md](../../docs/VALIDATION.md#2026-12-23--client-420-rc13-on-a-bench-board). Repeat the checks marked done on rc.14 before an installed station is updated, because rc.14 changes start-up and upload code.

| Checks | Result on the bench |
| --- | --- |
| Storage mount, 1 | Done: the rc.12 storage copy was mounted and read, and its backlog arrived without a gap or a duplicate. The ack day and slot were not compared |
| Clock, endpoint over USB, heartbeat, 6 | Done: NTP clock, private root CA over USB, 24 of 24 heartbeats |
| 2, 4, 5 | Done: idle 104,020 free and 51,188 largest; least 82,968 and 75,816 during uploads; `memory_failures=0` |
| 7 | Done on the rc.12 storage copy against a test website. Failed on the empty board, which had no saved meter mode (fixed in rc.14, check 49) |
| 18 | Done: the refused record held the hourly stream, trends continued. It also started a LoRa turn ten minutes later (B1). rc.14 changes the expected result |
| Meter answers, 3, 8 to 15, 16, 17, 19 to 22, 45, 23 to 26, 48 | Open. 16 was covered only in part: an unreachable website for 10 minutes, `503` and silence for 80 s each, and 30 % cut connections lost nothing |

## Before the first flash

- [ ] CI is green on the exact commit, including the stack and memory checks.
- [ ] Update the application only, at `0x10000`. No factory image, no erase option, no `uploadfs`: the stored records and settings must survive.
- [ ] Try the image on a bench unit first, not on an installed one. If the owner updates an installed unit without that, say so in the report. Checks 1 to 7 on site and the old image at hand are then the minimum, not a replacement.
- [ ] Write down from the old firmware, before the update: last acknowledged day and slot, queued trends, and the newest record on the website. Old builds print no `[Upload]` line, so read `iot.lastAckDay`, `iot.lastAckSlot` and `iot.trendQueued` in `/api/status`. rc.7 has no trends.
- [ ] Keep the old image, so that you can go back. If you do not have the exact file, read it from the board. It contains keys: never in Git or chat.

**An installed unit has more stop points.** The commands and the order are in [Update an installed station](../../docs/MANUAL.md#update-an-installed-station). Do not flash if one of these is not true.

- [ ] The installed version is known. A build made on site can also print `4.2.0-rc.12`; it differs from the released one by the boot line `website endpoint set over USB`.
- [ ] The RS485 wires fit the new image. They changed in rc.9 to GPIO40, GPIO42 and GPIO41.
- [ ] The image was built with the private header of this unit. The file label says so, because no serial line prints the device ID.
- [ ] The endpoint URL and the root CA file are on the laptop. rc.7 and the released rc.12 have no saved endpoint, so it must be entered after the update.
- [ ] The archive CSVs are exported.
- [ ] The next full hour or power checkpoint is far enough away.

## Directly after the flash

Do not press USER during the start. If the OLED asks to hold USER for 5 seconds, do not do it and do not choose Format: both erase the records.

- [ ] `[Storage] LittleFS mount=OK`. If not, no new hour is saved: put the old image back.
- [ ] The meter answers: live value and total on the OLED are plausible. If not, check the RS485 wires.
- [ ] The clock is right.
- [ ] The OLED network page shows an address of the site network.
- [ ] `[IoT] website endpoint set over USB, trust=private CA`, on a unit with a private server. If not, enter the endpoint again; `website-probe` must report `http=405`.
- [ ] The right card on the website becomes Connected.

## First 15 minutes, decides whether a unit may stay unattended

| # | Check | Serial line | Pass | Fail |
|---|---|---|---|---|
| 1 | Stored data survived | `[Upload] ... ack day= slot=` | Same day and slot as before, or later | Earlier than before, or 0 |
| 2 | Idle heap, 5 minutes after boot. Close every dashboard page first | `[Heap] free= largest=` | free at least 67,328 and largest at least 17,396 (source). Expected with enterprise Wi-Fi: 93,300 to 101,200 (calculated); rc.13 bench: 104,020 and 51,188 | free below 50,944 between sessions: **do not leave the unit alone** |
| 3 | Sessions start normally | `[HeapUse] refused ... rescue=` | `rescue=0` and `https_low` does not grow | `rescue` grows: the unit only works in the emergency mode |
| 4 | Memory during a session | `[HeapUse] https ... least= main_least=` | `least` at least 23,296 (source: the reserve) | Below 13,312. Between the two: watch it for a day. `least` adds the lowest value of several areas, so compare `main_least` too |
| 5 | No memory failure | `[HTTPS] ... memory_failures=` | 0 | Any growth |
| 6 | Heartbeat | `[HTTPS] hb_ok= hb_fail=` | `hb_ok` grows, and `hb_fail` grows at most now and then | Only `hb_fail` grows |
| 7 | Both streams move | `[Upload] trend sent= queued=` and `ack day= slot=` | Both advance within 10 minutes while a backlog exists, the meter still answers and the storage is mounted. Then stay until one full hour is saved (`saved UTC hour`) and shown on the website card; on a power unit, the next checkpoint | One of them stands still, the meter is silent, the storage is not mounted, or the hour is missing |

If check 2, 3 or 7 fails, put the old image back: the same command, with the old application at `0x10000`. The saved endpoint stays, but builds that cannot store one ignore it. A build before rc.9 also needs the old wires.

## 24 hours

| # | Check | How | Pass |
|---|---|---|---|
| 8 | Backlog goes away | `[Upload] queued= waiting=` | `queued` returns to 0 or 1, `waiting=0` |
| 9 | Nothing lost | `[Upload] dropped= bad_days= refused=` | All 0 |
| 10 | Every hour arrives | Hourly table of the card on the website | 24 records for the full day |
| 11 | Heap does not shrink | `[Heap] free= largest=` once an hour | No steady fall. One step of about 16 KB is normal after `diagnostic log allocated` |
| 12 | Page during a backlog | Keep the dashboard open for 30 minutes | The page loads, `[HeapUse] page ... least=` at least 13,312, uploads continue |
| 13 | Largest block after a page | Read `/api/status` twice, then no request for 150 s | `largest` comes back after about 120 s. If it stays low, a long-lived block is the cause; note `main_largest` |
| 14 | Stacks | `[Stack] min free bytes`. It includes the uplink task | Every task at least 1,024. Before this check, nobody may reduce a stack |
| 15 | Start stages | Copy all `[HeapBoot]` lines | None. They replace the estimates in the [memory map](../../docs/MEMORY.md) |

## Faults, bench unit only

| # | Check | How | Pass |
|---|---|---|---|
| 16 | Wi-Fi off for 30 minutes | Switch the access point off, then on | Everything recorded meanwhile arrives. `dropped=0` |
| 17 | Power cut during uploads, ten times | Pull the plug | No hour is missing that had the line `saved UTC hour`. Repeats on the website are normal |
| 18 | Server refuses one hourly record | Bench server answers 400 for one record | `stored record refused http=400 ... set aside 1/16, the next record follows`, then `refused=0 ... set_aside=1`, and `ack` goes on. No LoRa turn follows |
| 19 | Server refuses everything | Bench server answers 400 for 20 trends | At most 5 are given up, `held=1`, normal again after the first acceptance |
| 20 | Damaged day file | Damage today's file. Repeat with an older `.bad` file present | `damaged day file kept under a .bad name`, then `saved UTC hour`, both times |
| 21 | Little memory | Dashboard open during a backlog, 60 days of records | No repeated `damaged`, `cannot be stored` or `cannot be read now` |
| 22 | Restart in the middle of a day, power unit | Restart after two checkpoints | Both are still there |
| 45 | New device ID | Flash a header with another `device_id`, keep the storage | `/api/status` shows `cursorVerified: true`. Only readings that were still waiting arrive under the new card, gas trend points included |

## Only for some units

| # | Unit | Check | Pass |
|---|---|---|---|
| 23 | PEAP | Force a new login during an upload | `[HeapTLS] main_min=` stays above 0 with room to spare. Calculated: about 9,700 bytes left. Below 4,096: do not update more units |
| 24 | PEAP | Open a page during an upload | It waits, then loads |
| 48 | Wi-Fi, then LoRa | Note `iot.lastAckDay` and `iot.lastAckSlot` in `/api/status`, then change the station to LoRa | The first stored record on the website comes after that position. One older record after the start is allowed |
| 25 | LoRa | One damaged archive day | `[Adaptive] archive day ... is damaged`, later days continue |
| 26 | LoRa and Wi-Fi | Ask for a change of transport 30 s before a full hour | `saved UTC hour` comes before the restart |
| 49 | Gas card, no saved mode | Image with a gas-turbine card on a board without a saved meter mode | `[Meter] no saved meter mode: gas mode for card gas-turbine, slave 1, 9600 baud`, then gas readings and uploads. After a mode is saved in Setup the line no longer appears |
| 50 | Saved mode against the card | Save power mode, restart with a gas card | The station stays in power mode and prints one `[Meter] saved power mode does not match card gas-turbine: choose gas mode` line; the page names the mode to select. `hb_ok` keeps growing, the website card stays Connected and no reading arrives. With a LoRa credential no LoRa turn follows |
| 51 | NTP clock over a restart | No DS3231, NTP clock valid, router without internet, then the dashboard restart | `[Clock] NTP clock kept over the restart`, after it `NTP clock carried over the restart` and `source=ntp` at once. The next hour is recorded |
| 52 | Time server over USB | No DS3231, network without internet, a time server in that network. `time-server` in the serial **INPUT** field, the address, restart | `OUTPUT: time_server=saved`, then `[NTP] time server set over USB` and `[Clock] source=ntp`. An empty line and a restart bring back the fixed servers. With the server not synchronised at first, `[NTP] no answer` appears after 15 min and the clock follows once it is |
| 53 | LoRa turn without a Gateway | LoRa credential stored, Gateway off, website unreachable until the LoRa turn has started | `[Transport] change requested: no Gateway Beacon within the failure window` 10 minutes after the start of the LoRa turn, also in the second and third turn |
| 54 | Record from the future, no meter needed | No DS3231, stored hours that are not uploaded yet, a clock set before the newest of them. Steps [below](#check-54-record-from-the-future) | Hours later than the clock stay on the station. The next one is sent when the clock reaches it, the rest after the clock is right |

## After the checks

Write the measured values with date, image and unit into [VALIDATION.md](../../docs/VALIDATION.md) and the [memory map](../../docs/MEMORY.md). Only then reduce task stacks, change a heap limit, or call an upload problem of an installed unit solved. The last one also needs its own backlog to arrive.

The checks of the Gateway are in its repository, `docs/BOARD_CHECKS.md`.

### Check 54: record from the future

The station gets a clock that is behind its newest stored hours. For the station these hours then lie in
the future, as after the correction of a clock that was ahead. The numbers below belong to the copy of the
`flow-02` storage of 22 December, with its upload position restored as well. A board that has already
delivered these hours shows nothing.

1. Keep the test website stopped, so that no hour leaves before the clock is set. Its certificate must be valid on 22 December.
2. Run a time server in the bench network that answers 22 December 2026, 15:40 WIB (08:40 UTC). The website keeps the right time. The clock must stay on 22 December WIB, because the station refuses a time before its newest recorded day.
3. Enter `time-server` in the serial **INPUT** field at 115200 baud, then the address of that server. **OUTPUT** shows `OUTPUT: time_server=saved`. Restart with **RST**. The restart of the dashboard would keep the old clock until the server answers.
4. **OUTPUT** must show the three lines below. If the second number is not close to 1797928800, the clock is not the test clock: stop.
5. Start the test website. Once a minute read `ack day= slot=` in the `[Upload]` line. The slot is the UTC hour.
6. Let the time server answer with the right time and press **RST** again.
7. Enter `time-server` and an empty line at the end, then restart.

```text
[NTP] time server set over USB; the fixed servers are the fallback
[Clock] source=ntp previous=none
[Gas history] newest stored hour 1797940800 is ahead of the clock 1797928800; no hour is captured until then
```

| Moment | Pass | Fail |
| --- | --- | --- |
| Station clock 15:40 to 16:00 WIB | `ack day=20809 slot=8 waiting=0`, `refused=0`, `set_aside=0`. `trend queued` stops above 0. `hb_ok` grows | `slot` above 8, or `[IoT] stored record refused` |
| Station clock about 16:01 WIB | `slot=9`, one step only | `slot` stays at 8, or goes above 9 |
| After step 6 | `slot=12` and `trend queued=0`. The website holds every hour once | An hour is missing |

The upload itself prints no line of its own for a held record. This check needs no meter. With a meter, one
more fact can be seen: after a clock that was ahead, the station captures no hour until that time is
reached. The gap is intended, because a stored hour is never replaced.
