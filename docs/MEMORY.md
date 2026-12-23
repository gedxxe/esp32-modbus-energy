# Memory allocation of the Client firmware

**English** · [Bahasa Indonesia](id/MEMORY.md)

The Heltec V3.4 has no external RAM. Everything the station does at the same time has to fit into the 512 KiB of RAM inside the ESP32-S3: program code, caches, meter data, web pages, Wi-Fi and encrypted uploads. This page shows which part uses how much, on which core, and what keeps them from running out of memory together. [Technical reference](REFERENCE.md#heap-admission) · [Validation log](VALIDATION.md)

Sizes in the figures use scientific notation, 1.23 × 10<sup>4</sup> B = 12 300 bytes. The tables give exact bytes. The last column says where a number comes from:

| Source of the number | Meaning |
| --- | --- |
| linked firmware | Size of the object in the linked firmware |
| source code | Constant in the source or in the pinned SDK |
| field, bench board | Measured on a board |
| computer | Measured on a computer with the SDK sources and its heap allocator |
| calculated, estimate | Not measured. A board check is still needed |

## Address map

<p align="center"><img src="assets/memory-map.svg" alt="Address map of the internal RAM with program code, static data, four heap areas and caches, drawn to scale." width="920"></p>

<!-- memory:areas -->

| Area | Bytes | Notes |
| --- | ---: | --- |
| Program code in RAM | 73 984 | code that must run while flash is busy |
| Static data | 113 210 | `.data` and `.bss` |
| Heap area 1, main RAM | 228 304 | largest area |
| Heap area 2, reused boot ROM area | 26 864 |  |
| Heap area 3, separate SRAM | 32 768 |  |
| Heap area 4, RTC fast RAM | 8 152 | no DMA |
| RTC slow RAM, in use | 68 | kept over a restart: transport, last run and NTP clock |
| Caches | 49 152 | 16 KiB instructions, 32 KiB data |

<!-- /memory -->

The heap has four separate areas. One allocation has to fit into one of them, so the sum of free bytes does not say whether a large block is available. That is why the firmware checks both the free heap and the largest free block.

## What each block is used for

<p align="center"><img src="assets/memory-blocks.svg" alt="Blocks of the internal RAM with areas proportional to their size, grouped by core 0, core 1, both cores, SDK, code, unattributed heap and free heap." width="920"></p>

The white hatched block is heap that is in use but not assigned to an owner. The Wi-Fi driver is a closed library and does not report its allocations. The firmware does not hide this rest.

### Static data

These objects exist from start to restart. Static data that is not listed belongs to objects below 1 KB, the C library and the SDK.

<!-- memory:static -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Meter readers, two | 11 712 | 1 | Modbus state of normal polling and of the diagnostic console | linked firmware |
| Meter registry | 8 448 | 1 | Saved meters with address, profile and ratios | linked firmware |
| Meter discovery view | 5 856 | 0 and 1 | Result of a meter search, written by core 1 and read by the dashboard under a lock | linked firmware |
| Live station state | 3 280 | 1 | Readings, day record and storage state | linked firmware |
| State copy for the page | 3 280 | 0 | One consistent copy for the screen and the dashboard | linked firmware |
| Command copies, two | 2 680 | 0 and 1 | Command in work on core 1 and credential check on core 0 | linked firmware |
| Web server | 2 508 | 0 | Request parser and send buffer | linked firmware |
| UART history | 2 388 | 0 and 1 | Last meter frames and one raw capture, written by core 1 and copied entry by entry for a page | linked firmware |
| Network settings | 2 388 | 1 | Two saved Wi-Fi records | linked firmware |
| Website certificate | 2 049 | 0 | Private root CA of the website | linked firmware |
| USB Wi-Fi login entry | 1 140 | 0 | Enterprise login typed over USB | linked firmware |
| Meter bus | 1 140 | 1 | RS485 transport | linked firmware |

<!-- /memory -->

## Core 0 and core 1

<p align="center"><img src="assets/memory-cores.svg" alt="Tasks of core 0 and core 1 with priority and stack size, and the queues and shared blocks between them." width="920"></p>

Core 1 owns the meter bus and all writes of records. Core 0 owns the network, the dashboard and the screen. A slow upload or page therefore cannot delay a meter reading. The cores never share a pointer to changing data. They exchange copies through queues, or use a lock for the meter discovery view and the UART history.

### Task stacks

<!-- memory:tasks -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| loopTask | 16 384 | 0 | Dashboard, screen, Wi-Fi control | source code |
| meter-acquisition | 13 312 | 1 | Reads the meter, writes records to flash | source code |
| iot-https-uplink | 13 312 | 0 | HTTPS uploads and their retries | source code |
| esp_timer | 8 704 | 0 | Timer callbacks | source code |
| wifi | 6 656 | 0 | Wi-Fi driver | source code |
| sys_evt | 4 608 | 0 | Wi-Fi and IP events | source code |
| tcpip | 4 608 | 0 | TCP/IP stack | source code |
| arduino_events | 4 096 | 0 | Event handlers of the framework | source code |
| Tmr Svc | 3 120 | 0 and 1 | Software timers of FreeRTOS | source code |
| ipc0 | 2 048 | 0 | Calls from core 1 to core 0 | source code |
| ipc1 | 2 048 | 1 | Calls from core 0 to core 1 | source code |
| idle0 | 1 024 | 0 | Idle task and watchdog | source code |
| idle1 | 1 024 | 1 | Idle task | source code |

<!-- /memory -->

The stack audit (`tools/check_stack.py`) runs on every firmware build and fails when a task has too little reserve.

### Queues and fixed heap blocks

<!-- memory:queues -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Commands to the meter | 5 360 | 0 and 1 | Four commands, core 0 to core 1 | linked firmware |
| State snapshot | 3 280 | 0 and 1 | Latest station state, core 1 to core 0 | linked firmware |
| Diagnostic input | 1 600 | 0 and 1 | Console steps, core 0 to core 1 | source code |
| Upload records | 1 088 | 0 | Readings for the upload task | source code |
| Network settings update | 1 004 | 0 and 1 | Changed Wi-Fi settings, core 0 to core 1 | linked firmware |
| Network events, 16 slots | 704 | 0 | Wi-Fi driver to the dashboard task | linked firmware |
| Upload status | 592 | 0 | Upload state for the dashboard | linked firmware |

<!-- /memory -->

<!-- memory:heap -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Wi-Fi buffers, fixed | 25 600 | SDK | 8 receive and 8 transmit buffers of the driver | source code |
| Screen buffer | 1 024 | 0 | 128 x 64 pixels | source code |

<!-- /memory -->

### Only when a function is used

<!-- memory:optional -->

| Block | Bytes | Core | Used for | Source of the number |
| --- | ---: | --- | --- | --- |
| Adaptive-LoRa runtime | 32 368 | 0 | Only during a LoRa turn. Uploads over Wi-Fi are paused then | linked firmware |
| Diagnostic log and its copy | 16 385 | 0 and 1 | First diagnostic command until the next restart | source code |
| Adaptive-LoRa stack | 12 288 | 0 | Only during a LoRa turn | source code |
| Enterprise Wi-Fi login state | 10 000 | 0 | While enterprise Wi-Fi is in use, includes the task wpa2T | bench board |
| LoRa v1 stack | 8 192 | 0 | Only when wire v1 is selected and enabled | source code |
| Wi-Fi login certificate | 4 097 | 0 | First login with an uploaded CA until the next restart | source code |

<!-- /memory -->

## Temporary users and the limits

<p align="center"><img src="assets/memory-overlap.svg" alt="Bars of uploads, pages, receive buffers and a Wi-Fi login on top of the idle heap, compared with the free heap." width="920"></p>

An upload, a dashboard page and a Wi-Fi scan each need a large part of the heap for a short time. They ask `heap_gate.h` first. [Heap admission](REFERENCE.md#heap-admission) lists the limits. Three rules follow from them:

1. An upload and a page run together only when the heap covers both and the reserve. Otherwise they take turns. On enterprise Wi-Fi they always take turns.
2. A refused upload sends nothing and does not count as a network failure. The record stays in flash and the next attempt follows after two seconds.
3. After ten minutes of refusals, a station with a private root CA makes one attempt per minute with a smaller reserve.

A login to an enterprise Wi-Fi cannot ask first, because the access point starts it. The last bar shows that case. It fits into the calculated idle heap with a small margin. The bench board below had more idle heap than calculated, but a new login during an upload has not been measured, so a station with enterprise Wi-Fi still needs board check 23.

### One HTTPS session

<p align="center"><img src="assets/memory-tls.svg" alt="Heap use of one HTTPS session over its phases for an RSA-2048 and an RSA-4096 certificate chain." width="920"></p>

The certificate chain of the server decides the peak. The largest single request is 4 770 bytes with a short answer and 16 458 bytes when the answer fills a 16 KB record.

| Certificate chain | Peak, short answer | Open session | Peak, 16 000-byte answer |
| --- | ---: | ---: | ---: |
| Private, EC P-256 | 13 524 | 6 252 | 23 612 |
| Private, RSA-2048 | 15 236 | 7 956 | 25 328 |
| Private, RSA-4096 root and RSA-2048 server | 19 920 | 9 336 | 26 696 |
| Private, RSA-4096 | 20 688 | 10 132 | 27 504 |
| Public, RSA | 22 728 | 9 420 | 26 776 |
| Public, ECDSA | 21 052 | 7 976 | 25 336 |

These values are from the computer and cover the TLS library only. The HTTP client adds about 2 300 bytes.

## Measured on a bench board, 23 December 2026

Image 4.2.0-rc.13, two spare Heltec V3.4 boards without a DS3231 and without an RS485 meter. The values are read from `[Heap]`, `[HeapUse]` and `[HTTPS]` lines. The figures and tables above keep their calculated values, because one bench run without a meter does not replace them. Details are in the [validation log](VALIDATION.md#2026-12-23--client-420-rc13-on-a-bench-board).

| State | Free heap | Least free | Largest block | Main RAM, least | Main RAM, largest |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle, enterprise Wi-Fi, empty storage | 104 020 | | 51 188 | | |
| Uploads, enterprise Wi-Fi, empty storage | | 82 968 | | 43 188 | |
| Uploads of an rc.12 backlog, one access point client | 83 640 to 98 456 | 75 816 | | 36 036 | |
| LoRa turn, one access point client | 54 348 to 54 724 | 35 708 | 31 732 | 284 | 13 812 |

The calculated idle range is 93 300 to 101 200 bytes. No memory failure and no unplanned restart occurred. In the LoRa turn main RAM fell to 284 free bytes, most likely during the 802.1X login, and further requests came from the separate SRAM. The lowest free heap over all areas was 35 708 bytes and no allocation failed. The login is inferred from times and sizes, because no serial line names the allocation. An empty cell means that the bench gave no value for that state.

## Reading the heap on a station

The serial console prints these lines:

- `[HeapBoot]` once for each start stage: free heap and the bytes this stage took. These lines show how much of the hatched block in Fig. 2 belongs to Wi-Fi, storage and web routes.
- `[Heap]` once a minute: free heap, lowest value since start, largest block, and the same for main RAM. Here main RAM means heap areas 1 and 2 together. `main_min=0` is not a fault, because further requests then come from areas 3 and 4. The number to watch is `min`.
- `[HeapUse] https` and `[HeapUse] page`: free heap and largest block before and after the last request, and the lowest value during it.
- `[HeapTLS]`: one line for each session whose lowest value is below 16 KB.

The SDK adds the lowest values of the separate heap areas, even when they occurred at different times. A lowest value is therefore a lower bound of the free heap.

Do not open the status page while you measure the idle heap. The page itself needs heap.

## Keeping this page correct

`docs/memory/budget.json` holds the blocks, `docs/memory/measured.json` the sizes of the last measured build and `docs/memory/tls-session.json` the session curve. `tools/generate_docs.py` draws the figures and fills the tables. It stops when a stack, queue or limit in the source no longer matches the file. After a change of static data, run:

```sh
python tools/memory_docs.py measure firmware/.pio/build/heltec_v3/firmware.elf firmware/.pio/build/heltec_v3/firmware.map
python tools/generate_docs.py
```
