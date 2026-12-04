# Gas turbine flow meter

**English** · [Bahasa Indonesia](id/FLOW_METER.md)

## Select and read the meter

1. Connect the meter's A and B to the Rev.3 RS485 module. Match the serial settings with the meter's communication menu. [Rev.3 wiring](WIRING.md)
2. Open **Meter setup → Meter mode** and choose **Gas turbine flow meter**. Enter the ID, baud and poll interval, set the dial range, then save. Check **Active on device** to confirm the verified setting.
3. Compare the standard flow and total with the meter display. Set the pressure interpretation in the meter menu. For LPG, configure the meter's density and compressibility for LPG.

A unit without a saved mode starts in Power meter mode. A version 1 mode record keeps the old mode and scale and initializes the added fields to the defaults below.

| Setting | Default | Accepted values |
| --- | --- | --- |
| Modbus slave ID | 1 | 1 to 247 |
| Baud | 9600 | 1200, 2400, 4800 or 9600 with 8N1 |
| Poll interval | 1,000 ms | 1,000 to 60,000 ms |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 Nm³/h |
| Totalizer rollover | 100,000,000 Nm³ | 1 to 1,000,000,000 Nm³ |

Overview shows the sample age alongside the standard flow and gauge. It also shows standard total, actual flow, pressure in kPa and temperature. A reading beyond full scale keeps its numeric value. A failed or stale sample clears the value and needle. Zero is shown as a reading. Reduced motion keeps the needle static between updates.

## Modbus profile

The register map was identified from field responses and compared with the meter display. The shared FC03 transport reads 12 words from PDU address 0. It verifies the response length, function, slave and CRC before decoding the CDAB Float32 values. [Field data contract](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/docs/DATA_CONTRACT.md) · [Captured response fixtures](https://github.com/gedxxe/Midea-UNILAND-FlowMeter/blob/main/tests/field_frames.hpp)

| Zero-based PDU | Field | Unit |
| --- | --- | --- |
| 0 | Temperature | °C |
| 2 | Pressure | kPa |
| 4 | Actual flow | m³/h |
| 6 | Standard flow | Nm³/h |
| 8 and 10 | Total high and low components | Reconstructed as Nm³ |

The standard conditions are 293.15 K (20 °C) and 101.325 kPa. The decoder computes `double(high) × 100 + double(low)`. It rejects non-finite total components, a non-integer or out-of-range high component, and low outside [0, 100). A frame with a valid total still supplies it when individual readings are unavailable. Non-finite values and negative pressure or flow values remain blank in the dashboard, do not count toward threshold alarms, and are omitted from HTTPS. Finite negative temperatures are accepted. The response timeout is 450 ms. After three failures the gap between attempts is at least five seconds. A sample expires at 3.5 seconds.

## Hourly records and alarms

The DS3231 stores UTC and supplies the clock when valid. A fresh NTP sync can supply UTC while the RTC is unavailable. Flow mode schedules a new request at each whole hour and records the result if it arrived within two seconds of the request and five seconds of the hour. A failed boundary reading is retried after 500 ms while the five-second window is still open. A missing clock, an interrupted window or no valid reading inside the window leaves a gap. LittleFS retains the 62-day ring of immutable CRC-verified records, with staging recovery after power loss. The dashboard shows 24 or 48 hours of consumption and the OLED shows 24 hourly bars, with time labels in WIB.

Consumption for an hour is the difference between the total at its start and at the start of the next hour. When a total within the configured range drops from above 90% of the rollover modulus to below 10%, the calculation adds the remaining volume before rollover to the new total. An absent endpoint or another decrease leaves the hour empty.

If the archive write encounters a busy filesystem, the logger retries the pending hour even after a switch to Power mode. An hour waiting in RAM remains at risk until verified staging on flash. Recording needs a usable DS3231 or an NTP sync less than six hours old. The dashboard reports the missing clock while live readings can still be available.

For a non-default modulus, use the same value in the dashboard and the website's `IOT_GAS_ROLLOVER_NM3` deployment setting so they calculate the same hourly consumption. The website setting applies to the deployment.

Enable low pressure, high pressure, high standard flow or link loss in **Meter mode → Flow alarms**. All start disabled. Threshold alarms use adjustable hysteresis and require three consecutive samples by default to activate or clear. Link loss defaults to ten seconds without a good sample. It clears after the configured number of fresh samples.

Active alarms appear on the OLED and dashboard. Transitions also go to the serial log. Hold USER in Flow mode or use the mute control to silence the sound while keeping the visual alarm.

## HTTPS and mode changes

The existing HTTPS worker requires a source registered as `gas-turbine` for Flow mode. A profile mismatch blocks uploads and appears in IoT status. Hourly records are queued after verified flash storage and acknowledged by their UTC event ID, such as `gas_20261201T05Z`. The local copy remains after upload. Hourly uploads, which save the acknowledgement cursor to flash, pause from 15 seconds before each whole hour until 20 seconds after it. Live posts continue in that period. The worker sends a heartbeat every 15 seconds by default and follows the server's 10 to 60 second interval. A viewer on the website opens a short live window. During that window the worker posts fresh readings at the requested interval of 1 to 10 seconds, typically two seconds. A rate-limit response to a heartbeat, live post or hourly post suspends live uploads until the next authenticated acknowledgement. The live stream carries active alarms when it has a fresh sample.

Each accepted heartbeat compares the active device clock with the website `server_time`. `/api/status` reports the difference as `iot.clockSkewSeconds` (null before the first accepted heartbeat). The live window is measured on the website clock, so a few seconds of RTC drift do not cut it short. When the difference exceeds 10 seconds the dashboard shows a warning. Use **Sync RTC from this browser** on a computer with correct time. Only a present, invalid RTC may be repaired from NTP, with a protected-day check and one attempt per boot.

If the last verified HTTPS acknowledgement is older than the 62-day ring, the hours in between no longer exist on the station. The uploader reports `gas_archive_window_exceeded` and continues from the oldest retained hour, so delivery resumes instead of stalling. Adaptive-LoRa follows the same rule. Export or upload records before a station stays offline for more than 61 days.

The trend stream sends one fresh reading from the first 30 seconds of each five-minute UTC slot, even without a viewer. A point requires cumulative standard volume and standard flow rate. The worker gives due heartbeats priority, followed by trend, live and hourly backfill. A transient trend failure allows one retry with the same body if it can start before the slot is two minutes old. An upload started within the deadline can still be acknowledged when its reply arrives later. The chart shows gaps for slots without an accepted upload. The website holds 14 days of trend history with migration 014. The worker offers each live sample once and checks the five-second age limit and watch lease before starting HTTPS.

`/api/status` reports `iot.trendSent` for acknowledged slots and `iot.trendDropped` for discarded attempts since boot, counted once per slot. A slot without an eligible attempt appears only as a gap. `iot.lastTrendUTC` is the scheduled Unix UTC second of the most recent acknowledged trend slot, or zero before the first acknowledgement.

### Provision a website node

1. Confirm that the website deployment has IoT ingestion enabled, `IOT_GAS_ENABLED=1`, and migration 013 (`013_iot_gas_live.sql`) applied. Five-minute trends also require migration 014 (`014_iot_gas_trend.sql`).
2. In the site's admin IoT Devices page, open **Add meter**, choose **Gas turbine flow meter** (`gas-turbine`), and register this source.
3. Download the one-time `iot_credentials.local.h` header shown with the key. Place it in `firmware/include/` unchanged. Keep it private with this device's build.
4. Build the `heltec_v3` firmware and install the resulting device-specific image according to the Heltec guide. [Flashing guide](FLASHING.md)
5. Open the local dashboard. Select and save **Gas turbine flow meter** under **Meter mode**, connect the station to Wi-Fi, and set its RTC if the clock status requires it. If the dashboard shows a profile mismatch, select the meter named by the header or build with the header generated for the intended meter.
6. In the website, confirm that the card shows **Connected**. Open the card while it is visible to start the live stream. A valid first hourly record can arrive after the next whole hour.

Saving a mode change hands UART1 to the selected reader after the active transaction and clears live measurements. Power checkpoints, archives and LoRa framing retain their power units and format. Completed power archives remain available in **Device & records**. If the saved mode records cannot be recovered, save a mode explicitly to resume.

`/api/status` keeps the existing `meterSource` and `gas.sample` fields. It adds the saved `meterSource.flow` settings and, in Flow mode, `gas.alarms`, `gas.archiveReady` and `gas.hourly`. The hourly object contains the UTC end timestamp and 48 ordered consumption values in Nm³. Missing values are null. The authenticated `/api/meter-source` POST queues a save. HTTP 202 confirms queue acceptance and command completion confirms the verified save.
