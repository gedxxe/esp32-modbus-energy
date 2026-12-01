# Gas turbine flow meter

**English** · [Bahasa Indonesia](id/FLOW_METER.md)

## Select and read the meter

Open **Meter setup → Meter mode**, choose **Gas turbine flow meter**, and save. The dashboard confirms the active mode after the firmware verifies the settings write. Units without a saved mode start in Power meter mode. A version 1 mode record keeps its mode and scale and uses the defaults below for the added settings.

Attach the meter to the Rev.3 RS485 circuit. The manual direction circuit uses GPIO47 to DI, GPIO48 from RO and GPIO4 to tied DE and /RE. The DS3231 uses GPIO6/7 and the passive buzzer uses GPIO5. Use the meter's A/B terminals and the settings from its communication menu. [Rev.3 wiring](WIRING.md)

| Setting | Default | Accepted values |
| --- | --- | --- |
| Modbus slave ID | 1 | 1 to 247 |
| Baud | 9600 | 1200, 2400, 4800 or 9600 with 8N1 |
| Poll interval | 1,000 ms | 1,000 to 60,000 ms |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 Nm³/h |
| Totalizer rollover | 100,000,000 Nm³ | 1 to 1,000,000,000 Nm³ |

Overview shows standard flow, total standard volume, actual flow, pressure and temperature. Values past the end of the dial remain visible. A failed or stale sample clears the display reading and the needle. Zero is a valid reading. Reduced motion disables the needle animation. Set the pressure interpretation in the meter menu and read the displayed value in kPa. On an LPG supply line, configure the meter's gas parameters, including density and compressibility correction, for LPG. The firmware reads the meter with FC03.

## Modbus profile

The register map was identified from field responses and compared with the meter display. The shared FC03 transport reads 12 words from PDU address 0. It verifies the response length, function, slave and CRC before decoding the CDAB Float32 values. [Field data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) · [Captured response fixtures](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)

| Zero-based PDU | Field | Unit |
| --- | --- | --- |
| 0 | Temperature | °C |
| 2 | Pressure | kPa |
| 4 | Actual flow | m³/h |
| 6 | Standard flow | Nm³/h |
| 8 and 10 | Total high and low components | Reconstructed as Nm³ |

The standard conditions are 293.15 K (20 °C) and 101.325 kPa. The decoder computes `double(high) × 100 + double(low)`. It rejects non-finite total components, a non-integer or out-of-range high component, and low outside [0, 100). A frame with a valid total and an unavailable optional reading still supplies the total. The missing reading is blank in the dashboard and omitted from HTTPS. The response timeout is 450 ms. After three failures the gap between attempts is at least five seconds. A sample expires at 3.5 seconds.

## Hourly records and alarms

The DS3231 stores UTC and supplies the clock when valid. A fresh NTP sync can supply UTC while the RTC is unavailable. Flow mode schedules a new request at each whole hour and records the result if it arrived within two seconds of the request and five seconds of the hour. A failed boundary reading is retried after 500 ms while the five-second window is still open. A missing clock, an interrupted window or no valid reading inside the window leaves a gap. LittleFS retains the 62-day ring of immutable CRC-verified records, with staging recovery after power loss. The dashboard shows 24 or 48 hours of consumption and the OLED shows 24 hourly bars, with time labels in WIB.

Consumption for an hour is the difference between the total at its start and at the start of the next hour. When a total within the configured range drops from above 90% of the rollover modulus to below 10%, the calculation adds the remaining volume before rollover to the new total. An absent endpoint or another decrease leaves the hour empty.

For a non-default modulus, use the same value in the dashboard and the website's `IOT_GAS_ROLLOVER_NM3` deployment setting so they calculate the same hourly consumption. The website setting applies to the deployment.

Low pressure, high pressure, high standard flow and link loss start disabled. Enable and configure them under **Flow alarms** in **Meter mode**. The threshold alarms use a configurable hysteresis and default to three consecutive samples for activation and clearing. The link alarm activates after its configured timeout without a good sample and clears after the configured number of fresh samples. Its default timeout is ten seconds. Alarm transitions go to the serial log. Active alarms appear on the OLED and dashboard. Hold USER in Flow mode or use the dashboard mute control to silence the buzzer while keeping the visual alarm.

## HTTPS and mode changes

The existing HTTPS worker requires a source registered as `gas-turbine` for Flow mode. A profile mismatch blocks uploads and appears in IoT status. Hourly records are queued after verified flash storage and acknowledged by their UTC event ID, such as `gas_20261201T05Z`. The local copy remains after upload. Hourly uploads, which save the acknowledgement cursor to flash, pause from 15 seconds before each whole hour until 20 seconds after it. Live posts continue in that period. The worker sends a heartbeat every 15 seconds by default and follows the server's 10 to 60 second interval. A viewer on the website opens a short live window. During that window the worker posts fresh readings at the requested interval of 1 to 10 seconds, typically two seconds. A rate-limit response suspends live uploads until the next authenticated acknowledgement. The live stream carries active alarms when it has a fresh sample.

Each accepted heartbeat compares the active device clock with the website `server_time`. `/api/status` reports the difference as `iot.clockSkewSeconds` (null before the first accepted heartbeat). The live window is measured on the website clock, so a few seconds of RTC drift do not cut it short. When the difference exceeds 10 seconds the dashboard shows a warning. Use **Sync RTC from this browser** on a computer with correct time. Only a present, invalid RTC may be repaired from NTP, with a protected-day check and one attempt per boot.

### Provision a website node

1. Confirm that the website deployment has IoT ingestion enabled, `IOT_GAS_ENABLED=1`, and migration 013 (`013_iot_gas_live.sql`) applied.
2. In the site's admin IoT Devices page, open **Add meter**, choose **Gas turbine flow meter** (`gas-turbine`), and register this source.
3. Download the one-time `iot_credentials.local.h` header shown with the key. Place it in `firmware/include/` unchanged. Keep it private with this device's build.
4. Build the `heltec_v3` firmware and install the resulting device-specific image according to the Heltec guide. [Flashing guide](FLASHING.md)
5. Open the local dashboard. Select and save **Gas turbine flow meter** under **Meter mode**, connect the station to Wi-Fi, and set its RTC if the clock status requires it. If the dashboard shows a profile mismatch, select the meter named by the header or build with the header generated for the intended meter.
6. In the website, confirm that the card shows **Connected**. Open the card while it is visible to start the live stream. A valid first hourly record can arrive after the next whole hour.

Saving a mode change hands UART1 to the selected reader after the active transaction and clears live measurements. Power checkpoints, archives and LoRa framing retain their power units and format. Completed power archives remain available in **Device & records**. If the saved mode records cannot be recovered, save a mode explicitly to resume.

`/api/status` keeps the existing `meterSource` and `gas.sample` fields. It adds the saved `meterSource.flow` settings and, in Flow mode, `gas.alarms`, `gas.archiveReady` and `gas.hourly`. The hourly object contains the UTC end timestamp and 48 ordered consumption values in Nm³. Missing values are null. The authenticated `/api/meter-source` POST queues a save. HTTP 202 confirms queue acceptance and command completion confirms the verified save.
