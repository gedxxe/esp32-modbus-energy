# Heltec V3.4 wiring

**English** · [Bahasa Indonesia](id/WIRING.md)

![Heltec Rev.5 logical wiring](assets/wiring-overview.svg)

Power the perfboard over USB or from isolated 5 V DC. Keep 220 VAC off the perfboard and leave the unrouted HLK area unenergized. Use the Heltec as the sole master on the RS485 bus.

Read the pad table from the component side with USB on the right. JP3 numbering comes from the Heltec V3.2 reference schematic. Pad coordinates follow the owner's Rev.5 perfboard drawing, with rows A to AA and columns 1 to 22. Verify them against the V3.4 board before soldering. When rewiring a Rev.3 board, disconnect the old GPIO47 and GPIO48 leads. The diagram is a logical wiring view. Repeated 3V3 and GND labels identify shared nets. Check the module labels before soldering.

| Heltec signal | Module signal | Rev.5 pads |
| --- | --- | --- |
| GPIO42 UART1 TX (JP3.7) | RS485 DI | J16 → K1 |
| GPIO40 UART1 RX (JP3.9) | RS485 RO | J14 ← K4 |
| GPIO41 direction (JP3.8) | RS485 DE and /RE tied | J15 → K2/K3 |
| GPIO6 I²C SDA (JP3.17) | DS3231 SDA | J6 ↔ P13 |
| GPIO7 I²C SCL (JP3.18) | DS3231 SCL | J5 → Q13 |
| GPIO5 PWM (JP3.16) | Passive buzzer module I/O | J7 → W13 |
| 3V3 | RS485, DS3231 and buzzer VCC | J21 → AA4, O13, X13 |
| GND | RS485, DS3231 and buzzer GND | J22 → AA1, N13, V13 |
| Optional isolated 5 V DC input | Heltec 5V and GND | A21 and A22 |

Fit a 10 kΩ pull-down from GPIO41 (DE and /RE) to GND. It keeps the transceiver receiving while the ESP32-S3 resets, before the firmware drives the pin LOW. GPIO40 to GPIO42 are the ESP32-S3 pad-JTAG pins. They work as GPIO while JTAG uses native USB, which is the default. GPIO47 and GPIO48 failed level and UART loopback tests on the station board and must stay unused.

Use the confirmed 3.3 V-compatible RS485 transceiver and a three-pin passive buzzer module with its own input stage. GPIO5 plays a short startup melody and an intermittent two-tone alarm. An active buzzer may click on and off at its own pitch. The firmware cannot detect the module type. The installed module is low-level triggered: it sounds while its input is LOW. On Rev.5 the firmware drives GPIO5 HIGH as the first step of `setup()` and uses an inverted PWM output, so silence is a steady HIGH and a tone is a square wave. Between reset and that first step the pin floats for a fraction of a second. If the module chirps during reset or flashing, fit a 10 kΩ pull-up from the module input to 3V3. The DS3231 uses address 0x68 and stores UTC. Leave SQW and 32K open. Use an isolated DC supply or USB power. Keep the perfboard's unrouted HLK area unenergized.

At the Fort meter, connect A to terminal **58/A** and B to **59/B**. Leave **70/COM** out of the RS485 circuit. It is the switch-input common. For other meters use the [terminal references](METER_PROFILES.md).

An `rtc_not_responding` status means the DS3231 did not acknowledge its address (0x68). Check for 3.3 V at VCC, a shared GND, SDA on GPIO6, SCL on GPIO7 and the module's pull-up resistors. `i2c_bus_unavailable` indicates that the station could not start the RTC bus. `i2c_read_failed` indicates that the module acknowledged the probe and the register read failed. After a failure the station waits 5, 10, 20, 40, 80, 160 and then 300 seconds between attempts. A successful read restores normal polling. The station can record using a fresh network time sync while the RTC is unavailable. Scheduled recording pauses if neither clock is usable.

For the gas turbine meter, use the same Rev.5 circuit and match A to A and B to B. [Flow meter guide](FLOW_METER.md)

The manual driver allows 100 µs before TX and 100 µs after it switches back to RX, with a UART flush before releasing the line. For an [automatic transceiver](assets/rs485-auto.svg), select Automatic. Connect the module's TTL input to GPIO42 and TTL output to GPIO40. Leave GPIO41 disconnected.

The internal display uses GPIO17 SDA, GPIO18 SCL, GPIO21 reset and GPIO36 to enable Vext. The onboard USER button is GPIO0. Press it after reset for UI or storage actions because its level at reset selects the boot mode. GPIO35 drives the onboard Wi-Fi status LED. See the [manufacturer schematic](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf) and [onboard LoRa connections](LORA.md).
