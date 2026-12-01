# Heltec V3.4 wiring

**English** · [Bahasa Indonesia](id/WIRING.md)

![Heltec Rev.3 logical wiring](assets/wiring-overview.svg)

The table maps the supplied Rev.3 perfboard drawing from the component side, with USB on the right. Verify the actual component labels before soldering. The GPIO labels in the diagram describe logical connections. Repeated 3V3 and GND labels denote shared nets.

| Heltec signal | Module signal | Rev.3 pads |
| --- | --- | --- |
| GPIO47 UART1 TX | RS485 DI | J1 → A11 |
| GPIO48 UART1 RX | RS485 RO | I1 ← D11 |
| GPIO4 direction | RS485 DE and /RE tied | H10 → B11/C11 |
| GPIO6 I²C SDA | DS3231 SDA | F10 ↔ M16 |
| GPIO7 I²C SCL | DS3231 SCL | E10 → M17 |
| GPIO5 PWM | Passive buzzer module I/O | G10 → M24 |
| 3V3 | RS485, DS3231 and buzzer VCC | U10 → D27, M15, M25 |
| GND | RS485, DS3231 and buzzer GND | V10 → A27, M14, M23 |
| Optional isolated 5 V DC input | Heltec 5V and GND | U1 and V1 |

Use the confirmed 3.3 V-compatible RS485 transceiver and a three-pin passive buzzer module with its own input stage. GPIO5 plays a short startup melody and an intermittent two-tone alarm. An active buzzer may click on and off at its own pitch. The firmware cannot detect the module type. The DS3231 uses address 0x68 and stores UTC. Leave SQW and 32K open. Use an isolated DC supply or USB power. Keep the perfboard's unrouted HLK area unenergized.

At the Fort meter, connect A to terminal **58/A** and B to **59/B**. Terminal **70/COM** is the switch-input common. For other meters follow their [register and terminal references](METER_PROFILES.md). The logger is the only Modbus master on the Fort connection. The driver asserts GPIO4 for 100 µs before TX, waits for UART flush, then allows 100 µs after returning to RX. For an [automatic transceiver](assets/rs485-auto.svg), select Automatic and leave GPIO4 disconnected.

Flow mode uses the Rev.3 RS485 wiring in the table. The standalone flow prototype used GPIO4/5/6 for its serial wiring. That assignment overlaps the Rev.3 DS3231 connection on GPIO6/7 and the buzzer on GPIO5. Connect the flow meter's RS485 A and B terminals to A and B on the transceiver, with GPIO47 to DI, GPIO48 from RO, and GPIO4 to tied DE and /RE. [Flow meter guide](FLOW_METER.md)

The internal display uses GPIO17 SDA, GPIO18 SCL, GPIO21 reset and GPIO36 to enable Vext. The onboard USER button is GPIO0. Press it after reset for UI or storage actions because its level at reset selects the boot mode. GPIO35 drives the onboard Wi-Fi status LED. See the [manufacturer schematic](https://resource.heltec.cn/download/WiFi_LoRa_32_V3/schematic/WiFi_LoRa_32_V3.2_Schematic_Diagram.pdf) and [onboard LoRa connections](LORA.md).
