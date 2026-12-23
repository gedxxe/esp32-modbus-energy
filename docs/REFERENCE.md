# Midea Energy Station technical reference

## Design rules and limits

## Serial bus

<a id="fig-modbus-frame"></a>

![Fig. 18. Modbus request and response, function 03](assets/modbus-frame.svg)

<a id="fig-rs485-timing"></a>

![Fig. 19. Direction control and timing of one exchange](assets/rs485-timing.svg)

## Meter profiles

<a id="fig-energy-decode"></a>

![Fig. 20. From registers to an accepted reading](assets/energy-decode.svg)

## Gas flow meter

## Record formats

## Wi-Fi and HTTP

## Heap admission

## Memory

<a id="memory"></a>

<a id="fig-memory-map"></a>

![Fig. 21. Address map of the internal RAM, to scale](assets/memory-map.svg)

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

<a id="fig-memory-blocks"></a>

![Fig. 22. Use of the internal RAM, grouped by core](assets/memory-blocks.svg)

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

<a id="fig-memory-cores"></a>

![Fig. 23. Tasks of the two cores, their stacks and the memory they share](assets/memory-cores.svg)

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

<a id="fig-memory-overlap"></a>

![Fig. 24. Temporary heap users compared with the free heap](assets/memory-overlap.svg)

<a id="fig-memory-tls"></a>

![Fig. 25. Heap use of one HTTPS session](assets/memory-tls.svg)

## LoRa wire v1

<a id="fig-lora-topology"></a>

![Fig. 26. Stations, Gateway and shared channel](assets/lora-topology.svg)

## LoRa application payload

## Adaptive-LoRa

## Evidence

## Sources
