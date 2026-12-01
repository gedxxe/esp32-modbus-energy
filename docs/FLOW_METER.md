# UNILAND gas flow meter

**English** · [Bahasa Indonesia](id/FLOW_METER.md)

## Select and read the meter

Open **Meter setup → Meter mode**, choose **Gas flow meter**, set the dial full scale in Nm³/h, and save. The dashboard confirms the active mode after the firmware verifies the settings write. The mode and scale survive restart. Existing units without a mode record start in Power meter mode.

Attach the gas meter to the Energy Station's existing RS485 circuit and use the communication terminals identified for the installation. Follow the [Rev.3 board wiring](WIRING.md) for GPIO47 TX, GPIO48 RX and GPIO4 to the tied DE and /RE inputs. The flow profile uses slave 1, 9600 baud, 8N1 and manual direction. Verify the profile and values at the approved test connection described in the [upstream operating guide](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/OPERATING_GUIDE.md).

Overview shows an animated standard-flow dial, standard volume total, actual flow, pressure and temperature. The dial defaults to 50 Nm³/h. An over-scale value stays visible while the needle stops at the end. A failed or stale sample clears the number and needle. Zero is a valid reading. Reduced-motion settings disable the animation. The OLED main page shows standard flow and the UART panels can inspect observed bytes without interrupting acquisition.

## Modbus profile

The reader uses the shared FC03 transport with one 12-word operation starting at PDU address 0. The query for slave 1 is `01 03 00 00 00 0C 45 CF`. The acceptance path verifies the exact response length, function, slave and CRC before it decodes the CDAB Float32 values. The source map and field frames come from the owner's [UNILAND data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) and [captured response fixtures](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp).

| Zero-based PDU | Field | Unit |
| --- | --- | --- |
| 0 | Temperature | °C |
| 2 | Pressure | kPa |
| 4 | Actual flow | m³/h |
| 6 | Standard flow | Nm³/h |
| 8 and 10 | Total high and low components | Reconstructed as Nm³ |

The standard conditions are 20 °C and 101.325 kPa. The decoder computes `double(high) × 100 + double(low)`. It rejects non-finite values, a non-integer or out-of-range high component, and low outside [0, 100). A full valid block replaces the display sample atomically. The nominal poll gap is one second after completion, the response timeout is 450 ms, and three consecutive failures extend the poll gap to five seconds. A sample expires after 3.5 seconds.

## Data boundaries

Only one production reader owns UART1. Switching mode waits for the current transaction, saves the new selection, and clears the live readings before enabling the other map. Power intervals are interrupted on the switch and completed checkpoints remain readable. Choose Power meter again to resume the saved model and serial settings. When both mode records fail validation the firmware waits for an explicit save before issuing production reads.

Gas measurements are live only in this release. Power archives are still available from **Device & records**. The existing Energy Station v1 LoRa and HTTPS payloads carry power data and archives. They do not carry gas readings. Power-only scanner and maintenance commands require Power meter mode. Recorded UART evidence remains available in both modes.

`/api/status` reports `meterSource` with `mode`, `ready`, `degraded`, and `gaugeMax`. In active flow mode it also reports `gas.sample`, which is null until a valid reading is fresh. Sample fields are `standard`, `actual`, `total`, `temperature`, `pressure`, and `ageMs` in the units above. The authenticated `/api/meter-source` POST accepts `mode=power|flow` and integer `gaugeMax=1..10000000`. HTTP 202 confirms queue admission, and command completion confirms the verified save.
