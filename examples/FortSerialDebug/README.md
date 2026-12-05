# FortSerialDebug 4.2.0-rc.11

**English** · [Bahasa Indonesia](README.id.md)

This standalone sketch uses the same FortMeter and ModbusMaster sources as the Heltec WiFi LoRa 32 V3.4 firmware. It sends FC03 reads and keeps trial settings in RAM. Use the main firmware dashboard to save production settings and named devices.

## Install and upload

In Arduino IDE, select **Sketch → Include Library → Add .ZIP Library** to install `FortMeter-library-v4.2.0-rc.11.zip`, then open `FortSerialDebug.ino`. From a source checkout, you can instead copy the entire [FortMeter folder](../../firmware/lib/FortMeter) into the Sketchbook `libraries` directory. The library includes ModbusMaster 2.0.1 with the fort.1 patch.

Use Arduino ESP32 3.3.11 with an ESP32-S3 target, 8 MB flash and PSRAM disabled. Disable **USB CDC On Boot** to use the onboard CP2102 for Serial. With PlatformIO, run `pio run -d examples/FortSerialDebug -t upload` from the repository-root computer terminal. [Installation and build options](../../docs/MANUAL.md#install-fortserialdebug)

## Connect the RS485 module

Connect GPIO42 to DI, RO to GPIO40, and GPIO41 to the tied DE and /RE pins. The compatible RS485 module shares 3V3 and ground with the Heltec. For a Fort meter, connect A to 58/A and B to 59/B. Terminal 70/COM belongs to the switch inputs. The sketch defaults to manual direction with 100 µs settling, a 200 ms request gap and a two-second timeout. [Rev.5 wiring](../../docs/MANUAL.md#rev-5-wiring) · [Direction and timing options](../../docs/MANUAL.md#sketch-wiring-and-timing)

## Run a test

Open **Arduino IDE Serial Monitor INPUT at 115200 baud with Newline**, type `status` and press **Enter/Send**. For a recipe below, enter each non-comment line in the same input, press **Enter/Send**, and wait for the result before entering the next line. If requesting help, copy the resulting **OUTPUT** to the support chat with the serial settings and observed connection state.

| Observation or purpose | Recipe |
| --- | --- |
| RX activity without sending requests | [01 passive RX](cases/01-passive-rx.txt) |
| Exact echo or no valid response | [02 echo/reply](cases/02-echo-or-no-reply.txt) |
| Search a bounded ID/format set | [03 serial matrix](cases/03-serial-matrix.txt) |
| Separate a valid exception from readable data | [04 register exception](cases/04-register-exception.txt) |
| Audit ambiguous register width without assuming energy | [05 raw map](cases/05-raw-map-audit.txt) |
| Decode the secondary counter with explicit CT/PT | [06 configured kWh](cases/06-configured-kwh.txt) |
| Compare configured timeout budgets | [07 timeout comparison](cases/07-timeout-comparison.txt) |
| Compare integer word order explicitly | [08 word order](cases/08-word-order-comparison.txt) |

See the [runtime command reference](../../docs/MANUAL.md#sketch-runtime-reference) for more examples, [transaction results](../../docs/MANUAL.md#sketch-read-the-result) for reply interpretation, and [meter profiles](../../docs/REFERENCE.md#meter-profiles) for register maps. The host suite runs all eight recipes against this sketch. Record physical results separately using the [acceptance record](../../docs/MANUAL.md#acceptance-record).
