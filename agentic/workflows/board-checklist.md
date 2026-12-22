# Board checklist, Client 4.2.0-rc.13

For the day a board is available. Host tests and CI builds are software evidence only, so nothing in the upload and heap rework is proven on hardware before these checks pass.

Read the serial lines at 115200 baud. Only the owner decides when a unit is flashed.

Where a number comes from: **source** is a limit in the code, **calculated** comes from the sizes in the linked image, **estimate** needs this check. The check numbers are shared by the Client and Gateway repositories.

## Before the first flash

- [ ] CI is green on the exact commit, including the stack and memory checks.
- [ ] Update the application only. Do not erase the flash: the stored records must survive.
- [ ] Try the image on a bench unit first, not on an installed one.
- [ ] Write down from the old firmware, before the update: last acknowledged day and slot, queued trends, and the newest record on the website.
- [ ] Keep the old image, so that you can go back.

## First 15 minutes, decides whether a unit may stay unattended

| # | Check | Serial line | Pass | Fail |
|---|---|---|---|---|
| 1 | Stored data survived | `[Upload] ... ack day= slot=` | Same day and slot as before, or later | Earlier than before, or 0 |
| 2 | Idle heap, 5 minutes after boot, no page open | `[Heap] free= largest=` | free at least 67,328 and largest at least 17,396 (source). Expected with enterprise Wi-Fi: 93,300 to 101,200 (calculated from the CI build of 4.2.0-rc.13) | free below 50,944 between sessions: **do not leave the unit alone** |
| 3 | Sessions start normally | `[HeapUse] refused ... rescue=` | `rescue=0` and `https_low` does not grow | `rescue` grows: the unit only works in the emergency mode |
| 4 | Memory during a session | `[HeapUse] https ... least= main_least=` | `least` at least 23,296 (source: the reserve) | Below 13,312. Between the two: watch it for a day. `least` adds the lowest value of several areas, so compare `main_least` too |
| 5 | No memory failure | `[HTTPS] ... memory_failures=` | 0 | Any growth |
| 6 | Heartbeat | `[HTTPS] hb_ok= hb_fail=` | `hb_ok` grows, and `hb_fail` grows at most now and then | Only `hb_fail` grows |
| 7 | Both streams move | `[Upload] trend sent= queued=` and `ack day= slot=` | Both advance within 10 minutes while a backlog exists | One of them stands still |

If check 2, 3 or 7 fails, put the old image back.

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
| 18 | Server refuses one hourly record | Bench server answers 400 for one record | `refused=1`, trends continue, next attempt after 15 minutes |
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

## After the checks

Write the measured values with date, image and unit into [VALIDATION.md](../../docs/VALIDATION.md) and the [memory map](../../docs/MEMORY.md). Only then reduce task stacks, change a heap limit, or call an upload problem of an installed unit solved. The last one also needs its own backlog to arrive.

The checks of the Gateway are in its repository, `docs/BOARD_CHECKS.md`.
