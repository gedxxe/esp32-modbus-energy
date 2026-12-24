# Midea Energy Station manual

**English** · [Bahasa Indonesia](MANUAL.id.md)

This manual is for people who mount, start, use and repair the station. It describes firmware 4.2.0-rc.17. Register maps and formats are in the [technical reference](REFERENCE.md). Each command names its place:

| Place | Meaning |
| --- | --- |
| **Computer terminal** | A shell on your computer, in the folder that the step names |
| **Dashboard** | The page of the station, for example `http://192.168.4.1` |
| **Command input** | The field in the dashboard under **Meter setup → Diagnostic console**. Select **Run command** after each line |
| **Serial Monitor INPUT** | The input line of the Arduino IDE Serial Monitor at 115200 baud with **Newline**. Press Enter after each line |

The answer of the station is the **OUTPUT**. Copy it to the support chat if you need help.

## 1. What the station does

The station is a Heltec WiFi LoRa 32 V3.4 board with an RS485 module, a clock module and a buzzer. It reads one power meter or one gas flow meter, stores scheduled readings in flash and shows them on a local page. It can send them to the website over Wi-Fi or through a LoRa Gateway. [Fig. 2](#fig-architecture) shows its parts.

<a id="fig-architecture"></a>

![Fig. 2. Tasks, queues and hardware of the station](assets/architecture.svg)

- The station is the only Modbus master on its RS485 bus. It only reads (function 03) and never writes to a meter.
- Recording works without a browser, router or website. It needs power, a valid clock, a meter that answers and working storage.
- Schedules and record dates use WIB (UTC+7). The clock module stores UTC.

## 2. Hardware and wiring

<a id="rev-5-wiring"></a>

### 2.1 Station wiring, Rev.5

[Fig. 3](#fig-wiring-overview) shows the logical wiring. It is not a picture of the board.

<a id="fig-wiring-overview"></a>

![Fig. 3. Wiring of the station, Rev.5](assets/wiring-overview.svg)

**Supply.** Use USB or an isolated 5 V DC supply. Never bring 220 VAC onto the perfboard. Leave the unrouted HLK area without power.

The pads are seen from the component side with USB on the right, rows A to AA, columns 1 to 22. The JP3 numbers come from the Heltec V3.2 schematic. Compare them with your V3.4 board before you solder.

| Heltec signal | Goes to | Rev.5 pads |
| --- | --- | --- |
| GPIO42, UART TX (JP3.7) | RS485 DI | J16 → K1 |
| GPIO40, UART RX (JP3.9) | RS485 RO | J14 ← K4 |
| GPIO41, direction (JP3.8) | RS485 DE and /RE, tied together | J15 → K2/K3 |
| GPIO6, SDA (JP3.17) | DS3231 SDA | J6 ↔ P13 |
| GPIO7, SCL (JP3.18) | DS3231 SCL | J5 → Q13 |
| GPIO5, PWM (JP3.16) | Buzzer module I/O | J7 → W13 |
| 3V3 | VCC of RS485, DS3231 and buzzer | J21 → AA4, O13, X13 |
| GND | GND of RS485, DS3231 and buzzer | J22 → AA1, N13, V13 |
| 5V and GND | Optional isolated 5 V DC input | A21 and A22 |

- Fit a 10 kΩ pull-down from GPIO41 to GND. It keeps the RS485 module in receive during a reset.
- Never use GPIO47 and GPIO48. They failed the tests on the station board. Remove such leads from an older board.
- The RS485 module must work with 3.3 V signals.
- The buzzer is a three-pin passive module that sounds while its input is LOW. If it chirps during a reset, fit a 10 kΩ pull-up from its input to 3V3.
- The DS3231 has address 0x68. Its module must have pull-up resistors on SDA and SCL. Leave SQW and 32K open.
- OLED, USER button (GPIO0), status LED (GPIO35) and radio are on the Heltec board. In the radio, DIO2 controls the RF switch and DIO3 supplies the 1.8 V TCXO.

**RS485 module with automatic direction.** Connect its RXD (TTL input) to GPIO42 and its TXD (TTL output) to GPIO40. Leave GPIO41 open and select **Automatic module: no direction GPIO** in the dashboard. Never use this setting with DE and /RE pins.

**Netlists:** [Fort](wiring-netlist.csv), [Acrel ADL400](wiring-acrel-adl400.csv), [Habuer](wiring-habuer.csv), [onboard radio](wiring-lora.csv).

### 2.2 Meter terminals

[Fig. 4](#fig-wiring-meters) shows the communication terminals. Connect A to A and B to B.

<a id="fig-wiring-meters"></a>

![Fig. 4. Communication terminals of each meter](assets/wiring-meters.svg)

| Meter | A | B | Highest baud rate |
| --- | --- | --- | --- |
| Fort | 58 | 59 | 38400 |
| Acrel ADL400 | 21 (A1) | 22 (B1) | 19200 |
| Acrel APM800/801/810 | 21 (A1) | 22 (B1) | 38400 |
| Acrel ACR10R-DxxTE | label A | label B | 38400 |
| Habuer | label A | label B | 38400 |
| Schneider PM5100 series | labels + and − | labels + and − | 38400 |
| Gas turbine flow meter | label A | label B | 9600 |

- **Fort terminal 70/COM belongs to the switch inputs. Never use it as RS485 ground.**
- **ACR10R:** the cable has a third wire, COM2. Never connect COM2 to earth.
- **Schneider:** no document of this project says which of + and − is A. Check the manuals of the meter and of the module.
- Use a shielded twisted pair, away from power cables. Fort asks for at least 0.5 mm². Acrel connects the shield to earth and recommends a resistor of 120 Ω to 10 kΩ between A and B at the last meter.
- The panel contains dangerous voltage. Only a qualified person works at the meter terminals.

<a id="check-before-power"></a>

### 2.3 Check before power

1. Compare every wire with the pad table.
2. Measure that 3V3, 5V and GND are not shorted to each other.
3. Check that DE and /RE go to GPIO41 and that the 10 kΩ pull-down is fitted.
4. Check A and B at both ends, and that nothing goes to Fort terminal 70.
5. Fit an antenna for the operating frequency to the LoRa U.FL connector.
6. Check that no mains voltage reaches the perfboard. Then connect USB or 5 V DC.

<a id="building-and-flashing"></a>

## 3. Build and flash

### 3.1 Which image fits

The only target is the Heltec WiFi LoRa 32 V3.4: ESP32-S3FN8, 8 MB flash, no PSRAM.

| Image | Fits |
| --- | --- |
| Public release image | A station for local use or LoRa only. It has no website key, so HTTPS uploads stop |
| Private image | Only the station whose `iot_credentials.local.h` was compiled in |

**Never share a private image or its header.** Both contain the device ID and the website key in plain text. Label each file with its station, because the serial log does not print the website device ID. Keep both out of Git, chat and releases.

### 3.2 Build and upload with PlatformIO

In a **computer terminal** at the repository root:

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

- For a station with website upload, first put its header into `firmware/include/` ([section 8.2](#register-a-station)).
- `setup-core.py` installs the pinned build tool. If it finds another PlatformIO Core, set `PLATFORMIO_CORE_DIR` to a separate folder without spaces and run it again. If `pio` is not found, run `-m platformio` with the Python that the script prints.
- The first build can take about 30 minutes.
- Close every serial monitor before an upload.
- In VS Code, open the folder `firmware` and select **heltec_v3 → General → Upload**.
- To enter the bootloader by hand, hold USER, tap RST, release USER.
- `Error removing framework libs`: close VS Code and serial monitors, wait for the virus scanner, build again in a new terminal.

After a change in `web/`, run `npm ci`, `npm run build:web` and `npm run check:web` with Node 24.22.1. `python tools/package.py` makes the public release from a clean build without a private header.

<a id="release-images"></a>

### 3.3 Flash a release image

| File | Address | Use |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0 | Empty board only. It erases settings and saved checkpoints |
| `energy-station-app.bin` | 0x10000 | Application, for a board with this partition layout |
| `bootloader.bin`, `partitions.bin`, `boot_app0.bin` | 0x0, 0x8000, 0xE000 | Components for an empty board |

**Empty board.** Open a **PowerShell computer terminal** in the folder with the `.bin` files. Replace `COM5`. The version must be esptool 5.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool version
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 energy-station-app.bin
```

A new partition layout does not move old files. Export them before the flash.

**On a station with records, never use** `erase-flash`, `write-flash --erase-all`, `pio run -t erase`, `pio run -t uploadfs`, the factory image, the four-file command above, or **Erase All Flash Before Sketch Upload** in the Arduino IDE.

<a id="update-an-installed-station"></a>

### 3.4 Update an installed station without data loss

Take esptool 5, the CP2102 driver, the new and the old image, the website URL and the root CA file. Stop at the first step that fails.

Start soon after a full hour (gas) or a checkpoint (power). A missed reading cannot be taken later.

1. **Version.** In the Serial Monitor at 115200 baud, tap RST and read `[Boot] Energy Station …` in the OUTPUT.
2. **Wires.** Compare the RS485 wires with [section 2.1](#rev-5-wiring). Versions before 4.2.0-rc.9 used GPIO48, GPIO47 and GPIO4. Rewire such a board in the same visit, or do not update it.
3. **Position and CSV.** Open `/api/status` in the browser. Note `iot.lastAckDay`, `iot.lastAckSlot` and `iot.trendQueued`. Download the CSV files ([section 5.3](#collect-readings)). Close the page.
4. **Copy of the old flash.** Close the Serial Monitor and run the `read-flash` command below. The station does not record during this time. The file holds keys and the Wi-Fi password: keep it private.
5. **New application.** Check the label: use only the private image of this station. A public image stops website uploads, and the image of another station sends with its identity. Then run the `write-flash` command. It writes only the application.
6. **Do not press USER during the start.** If the OLED shows `Storage not ready` and `Hold USER for 5 sec`, do not hold the button and do not format: both erase the records. Write the old image back and go to [section 10.3](#storage-recovery).
7. **Log.** The OUTPUT must show `[Storage] LittleFS mount=OK`. With a private website it must also show `[IoT] website endpoint set over USB, trust=private CA`. If not, enter the endpoint again ([section 8.4](#private-website-endpoint)).
8. **Reading, time, network.** Compare the live value with the meter, then check the time and the address on the OLED. If a company network asks for a new certificate approval, see [section 7.2](#enterprise-wi-fi).
9. **Website.** The correct card must become Connected. Check the table below for 15 minutes.
10. **One record.** Stay until the next record is on the website. A gas station prints `[Gas history] saved UTC hour`.

Step 4:

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 read-flash 0 0x800000 old-full.bin
```

Step 5, in the same window and only when the copy is complete (8,388,608 bytes):

```powershell
& $pioPython -m esptool --chip esp32s3 --port COM5 --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 station-app.bin
```

| Line in the OUTPUT | Good |
| --- | --- |
| `[Upload] … ack day= slot=` | Same as before the update, or later |
| `[Upload] … queued= waiting=` | Both go down |
| `[HTTPS] … hb_ok= memory_failures=` | `hb_ok` grows, `memory_failures` is 0 |
| `[Heap] free= largest=`, page closed, after 5 minutes | With a private CA: at least 67,328 and 17,396. If `free` stays below 50,944, normal uploads cannot start: do not leave the station alone |

**Go back.** Write the old application to `0x10000`. If you do not have the file, read it from the board before step 5: use the step 4 command, but end it with `read-flash 0x10000 0x300000 old-app.bin`. This file also holds the key. A version before 4.2.0-rc.9 also needs the old wires.

<a id="first-commissioning"></a>

## 4. First commissioning

[Fig. 5](#fig-boot-flow) shows the start. The OLED shows the logo for three seconds. The station also starts without the OLED.

<a id="fig-boot-flow"></a>

![Fig. 5. Start of the station](assets/boot-flow.svg)

<a id="open-the-page"></a>

### 4.1 Open the page

1. Power the station. Do not press USER.
2. On a phone or computer, join the Wi-Fi network **Midea Engineering-XXXXXXXXXXXX**. The 12 characters are the Device ID of the board. The password is **betahdijre12345**. It is public, the same on every station and cannot be changed. While the access point is on, anybody near the station can join it, read the values and change settings. Mode **Client with AP recovery** closes it while the station is connected ([section 7.1](#connect-to-wi-fi)).
3. Stay connected if the phone reports no internet.
4. Open `http://192.168.4.1` in the browser.
5. Select **English** or **Indonesia** in the language list at the top. The firmware version is at the bottom.

### 4.2 Set the clock

Check the date and time of your computer or phone. In the dashboard, open **Device & records → Clock** and select **Sync RTC from this browser**. Compare the displayed WIB time.

This needs a working DS3231. Without one the page answers `rtc_write_failed`, and the station takes its time from the network: connect Wi-Fi first ([section 7.1](#connect-to-wi-fi)), then continue here.

<a id="choose-the-meter"></a>

### 4.3 Choose the meter

A new station needs one explicit save, even if the shown values are right. For a gas meter, go to [section 6](#gas-flow-meter).

1. Read the slave ID, baud rate and parity in the menu of the meter.
2. In the dashboard, open **Meter setup → Meter mode**, select **Power meter** and **Save meter mode**.
3. In **Serial connection**, select the **Meter model** and enter **Slave ID**, **Baud rate** and **Parity / stop bit**.
4. For Rev.5, select **Manual: GPIO41 drives DE and /RE**.
5. Select **Save connection** and wait for the confirmation.

Acrel ACR10R and APM also need a saved device with a confirmed profile before they record ([section 11.4](#meter-discovery)).

**Unknown slave ID.** Save the meter model, then use **Find your meter**: enter the first and last ID, keep **Current saved baud/parity**, select **Scan meter**, then **Apply result**. A hit has answered twice. An error answer (exception) also counts, so a hit does not prove the model. 16 silent IDs take about 35 seconds, all formats and IDs about three hours. Recording is paused during a scan.

<a id="compare-the-reading"></a>

### 4.4 Compare the reading with the meter

A meter that answers can still have the wrong profile. Compare first.

| Meter | Compare with |
| --- | --- |
| Fort | Primary imported active kWh, and PT and CT. The station applies PT and CT once |
| Acrel ADL400 | Total active kWh, not forward only. PT and CT are applied once |
| Habuer | Total kWh. No ratio is applied |
| Acrel ACR10R, APM | Imported active kWh, primary side. No ratio is applied. These profiles are candidates until this comparison is done |
| Schneider PM5100 series | Active kWh **Delivered + Received** (register 2704), not Delivered only (2700). Tested on a PM5110 |
| Gas turbine | Standard flow in Nm³/h and standard total in Nm³ |

Addresses and scales: [Meter profiles](REFERENCE.md#meter-profiles).

### 4.5 Acceptance

1. Compare live value and meter display, and take a photo of the display.
2. Test the OLED pages, **Mute alarm** and the buzzer.
3. Disconnect the phone and wait for a scheduled record. Compare its value, time and CSV with the meter.
4. Export the data, switch the power off and on. The record must be unchanged and the clock right.
5. Test the final network mode, and the access point while the router is off.
6. Check that no reset occurs while Wi-Fi and radio are active.
7. Note firmware version, settings and results.

<a id="move-a-station"></a>

### 4.6 Move a station

The records stay in flash. Hours or checkpoints without power are lost.

**The same meter at another place, or another network:**

1. With a website, wait until `iot.lastAckDay` and `iot.lastAckSlot` in `/api/status` show the newest record. Download the CSV files ([section 5.3](#collect-readings)).
2. Switch the power off soon after a full hour (gas) or a checkpoint (power).
3. At the new place, do the checks of [section 2.3](#check-before-power). Switch the power on and do not press USER.
4. Check the time. Without a DS3231 the station records again only after a network has given the time.
5. If the old network is out of reach, the access point opens by itself. Join it and save the new network ([section 7.1](#connect-to-wi-fi)). Another RADIUS certificate needs a new approval ([section 7.2](#approve-certificate)).
6. Compare the reading with the meter and wait for one record.

**Another meter.** Never let it continue on the card of the old meter: its counter has another value. After step 1, register a new card and build a new image ([section 8.2](#register-a-station)). Flash it, then save the meter mode and the connection again ([section 4.3](#choose-the-meter)).

<a id="replace-a-unit"></a>

### 4.7 Replace a unit

The new board continues on the same website card. It does not get the old records: they stay on the old board and on the website.

1. If the old unit still works, wait until its last record is delivered and download the CSV files. Note the meter settings, the network, the website address, the time server and the LoRa settings. Then switch it off and take it out.
2. On the website, select **Replace key** on the card and download the new header. From now on the old board cannot send, also not its waiting records.
3. Build a new private image and flash the new board ([section 3](#building-and-flashing)).
4. Connect it ([section 2.1](#rev-5-wiring)) and do the first commissioning from [section 4.1](#open-the-page).
5. Enter again what the image does not hold: website address and CA ([section 8.4](#private-website-endpoint)), time server ([section 5.4](#clock)), Wi-Fi login, and LoRa settings with their credential ([section 9.1](#wire-v1) or [9.2](#adaptive-lora)).
6. The card must become Connected. Wait for one record and compare it with the meter.

Never run both boards with the same `device_id`. If both recorded the same hour, the website keeps the first record and refuses the second ([section 8.3](#refused-records)). The old board still holds records, passwords and keys without encryption: keep it locked away.

## 5. Daily operation

### 5.1 The page

**Overview** shows readings and records. **Meter setup** holds the meter connection and the diagnostics. **Device & records** holds storage, network, LoRa, OLED and clock.

- Look at the age of the sample. A dash means no valid reading, not zero.
- **Live communication** replays real requests slowly. Amber marks a reply that failed a check or reports an error.
- "Command queued" is not a result. At most four commands wait, then the answer is `queue_busy`. Wait for the confirmation. If the session has expired, reload the page.

### 5.2 OLED, USER button and LED

[Fig. 6](#fig-oled-screens) shows the pages. A tap on USER opens the next one.

<a id="fig-oled-screens"></a>

![Fig. 6. Pages of the OLED](assets/oled-screens.svg)

| Page | Content |
| --- | --- |
| 1 | `MIDEA \| ENERGY`: kWh, time, address. Gas mode: `GAS TURBINE FLOW` |
| 2 | `MORNING CAPTURES`. Gas mode: `HOURLY CONSUMPTION`, 24 bars |
| 3 | `EVENING CAPTURES`. Not in gas mode |
| 4 | `WI-FI / LORA`: station address (STA), access point address (AP), radio state of wire v1 |
| 5 | `DIAGNOSTICS`: errors, clock source, storage, serial settings, mute |

- Hold USER for about one second: on a capture page it shows the next of the five readings, on other pages it mutes or enables the alarm.
- `APPROVE LOGIN SERVER?` replaces every page for up to 60 seconds when somebody asks for the approval of a certificate ([section 7.2](#approve-certificate)). `DOWNLOAD CORE DUMP?` does the same for a download ([section 11.5](#crash-diagnosis)). Only then a tap approves and holding refuses.
- The first press during the screensaver only wakes the display. Set the time in **OLED screensaver**: 10 to 3600 seconds, default 60, 0 is off.
- The LED lights while the access point or the client connection is available.

**Buzzer.** A short melody plays at the start. **Startup sound** in the OLED panel switches it off. An alarm is two tones about every ten seconds. **Mute alarm** in **Device & records** silences it. The alarm stays visible.

<a id="collect-readings"></a>

### 5.3 Checkpoints of a power meter

[Fig. 7](#fig-checkpoint-schedule) shows the ten checkpoints: 06:00, 06:30, 07:00, 07:30, 08:00, 17:00, 17:30, 18:00, 18:30 and 19:00 WIB.

<a id="fig-checkpoint-schedule"></a>

![Fig. 7. Ten checkpoints of a day](assets/checkpoint-schedule.svg)

1. Open **Overview → Scheduled kWh checkpoints**.
2. Check the record date and select **Morning** or **Evening**.
3. Select **Download checkpoints CSV**. For an older day, open **Previous checkpoint days** first.

| Status | Meaning |
| --- | --- |
| **Recorded** | The first valid reading within five seconds after the scheduled time. It never changes |
| **Waiting** | The row is not final |
| **Missed** | No valid reading in these five seconds. The station never fills the row later |

- A row is the cumulative kWh with its real read time. An empty CSV field is not zero.
- **Show differences between checkpoints** needs two recorded rows with the same meter and settings and no restart between them. There is no difference from 08:00 to 17:00.
- A falling counter is stored but breaks the difference. An increase above 100 MW is refused. When the refused readings agree with each other for 10 seconds, for example after a meter exchange, the station continues from the new counter without a difference. A reading that returns to the old counter within 15 seconds after a fall is accepted at once.
- The station keeps today and 30 days before it.
- Rows are missed without power, clock or meter answer, and during a scan, a survey or a diagnostic test.
- **CSV records** and **Previous interval schedule and analysis** hold half-hour estimates. For the meter reading, use the checkpoints.

<a id="clock"></a>

### 5.4 Clock

[Fig. 8](#fig-clock-source) shows the choice. A valid DS3231 comes first. Without it, the station uses a network time that is less than 72 hours old. Without both it records nothing, but live readings continue.

<a id="fig-clock-source"></a>

![Fig. 8. Choice of the clock](assets/clock-source.svg)

- The network repairs a present but invalid DS3231 at most once per start, with an answer of this start that is less than six hours old.
- A dashboard restart keeps the network clock. A power cut or a crash does not.
- The station refuses a date before its newest stored day.
- The answers of a time server are not protected: a wrong server, or somebody in the same network, can give a false time. A DS3231 with a good battery protects the station, so fit one where possible.
- The page warns when the clock differs by more than 10 seconds from the website. Select **Sync RTC from this browser** on a computer with the correct time, not near a scheduled record.

**Time server over USB.** The fixed servers `pool.ntp.org`, `time.google.com` and `time.cloudflare.com` need internet. A station without a DS3231 on a network without internet needs a time server of that network. It must show the correct time. In the **Serial Monitor INPUT** at 115200 baud with **Newline**:

1. Enter `time-server`.
2. Enter a host name or IPv4 address, for example `192.0.2.20`: no port, no path, at most 63 characters. An empty line removes the stored server.
3. Wait for `OUTPUT: time_server=saved restart_required=1` or `time_server=cleared`. `time_server=rejected error=…` keeps the old setting.
4. Restart. The OUTPUT shows `[NTP] time server set over USB; the fixed servers are the fallback`, then `[Clock] source=ntp` on a station without a DS3231.

`[NTP] no answer; starting the time requests again` means 15 minutes without an answer.

<a id="gas-flow-meter"></a>

## 6. Gas flow meter

### 6.1 Connect and select

1. Read the slave ID and baud rate in the menu of the meter. The format is 8N1. Check the pressure type. For LPG, set its density and compressibility in the meter.
2. In the dashboard, open **Meter setup → Meter mode** and select **Gas turbine flow meter**.
3. Enter the values and select **Save meter mode**. **Active on device** confirms the mode.
4. Compare standard flow and total with the meter display.

| Setting | Default | Allowed |
| --- | --- | --- |
| Modbus slave ID | 1 | 1 to 247 |
| Baud rate | 9600 | 1200, 2400, 4800, 9600 |
| Poll interval | 1000 ms | 1000 to 60,000 ms |
| Gauge full scale | 50 Nm³/h | 1 to 10,000,000 |
| Totalizer rollover | 100,000,000 Nm³ | 1 to 1,000,000,000 |

The gauge scale only changes the display. The rollover value changes the hourly consumption, and the website must use the same one (`IOT_GAS_ROLLOVER_NM3`). A sample is valid for 3.5 seconds, so a longer poll interval shows gaps. A board with a private gas image and no saved mode starts in gas mode with the defaults. Save the mode anyway.

### 6.2 Alarms

Set them in **Meter mode → Flow alarms**. All are off at first.

| Alarm | Allowed | Default |
| --- | --- | --- |
| Low pressure, high pressure | 0 to 50,000 kPa | 0 and 50,000 |
| High standard flow | 0 to 10,000,000 Nm³/h | 50 |
| Meter link lost | 3500 to 3,600,000 ms without a good sample | 10,000 ms |
| Consecutive samples to switch an alarm | 1 to 30 | 3 |

The hysteresis is the distance that the value must return before the alarm ends.

<a id="gas-records"></a>

### 6.3 Hourly records and trend

[Fig. 9](#fig-gas-records) shows the three kinds of gas data.

<a id="fig-gas-records"></a>

![Fig. 9. Gas samples, hourly records and their delivery](assets/gas-records.svg)

| Data | When | Kept on the station |
| --- | --- | --- |
| Live sample | About every two seconds while somebody watches the gas card on the website | Not stored |
| Trend point | First valid sample in the first 120 seconds of each five minutes | 14 days |
| Hourly total | New reading within five seconds after each full hour | 62 days |

- **Hourly consumption** in the Overview shows 24 or 48 hours. A gap is a missing record, not zero.
- Consumption is the total at the end minus the total at the start of an hour. If one is missing, the hour stays empty.
- If the total drops from above 90 % to below 10 % of the rollover value, the station counts a rollover. Any other drop leaves the hour empty.
- Do not leave a station without delivery or export for more than 61 days.
- If flash cannot be written, up to six hours wait in RAM. A power cut loses them.

## 7. Network

<a id="connect-to-wi-fi"></a>

### 7.1 Connect to Wi-Fi

[Fig. 10](#fig-network-states) shows the states.

<a id="fig-network-states"></a>

![Fig. 10. States of the Wi-Fi connection](assets/network-states.svg)

| Mode | Where the page is |
| --- | --- |
| **Access point only** | AP address, `192.168.4.1` by default |
| **Client with AP recovery** | Address from the router. The access point closes 15 seconds after the connection and returns when it is lost |
| **Access point + client** | Both addresses |

1. In the dashboard, open **Device & records → Wi-Fi connection** and select the **Operating mode**.
2. Select a network or enter the SSID. Only 2.4 GHz works. **Scan again** can briefly interrupt the page. Names with control characters are not listed.
3. Enter the password: 8 to 63 characters or 64 hexadecimal digits. An empty field keeps the saved password of the same SSID. An open network has its own box.
4. Select **Save Wi-Fi settings**. The change starts after eight seconds.
5. Read the new address in the result or on the OLED page `WI-FI / LORA`, join that network and open `http://` with this address.

- The station passes no traffic between its access point and the client network.
- The access point accepts four devices. In combined mode it uses the channel of the router, so a phone may have to join again.
- **AP address / IPv4** can be another private address. If the router uses the same subnet, the station chooses another one.
- After a failure the station tries again after 30 seconds (PEAP 60 seconds). The time doubles up to 5 minutes.
- The page has no encryption. Use it only in a trusted network.
- Scan error `radio_…`: scan again. If it repeats, copy the `[WiFi scan]` lines.

<a id="enterprise-wi-fi"></a>

### 7.2 Company network with 802.1X (PEAP)

The station supports WPA2-Enterprise with PEAP and MSCHAPv2. It checks the certificate of the RADIUS server before it sends the password, see [Fig. 11](#fig-enterprise-wifi).

<a id="fig-enterprise-wifi"></a>

![Fig. 11. Checks of an enterprise login](assets/enterprise-wifi.svg)

Ask IT for the exact DNS name in the RADIUS certificate and, for a private CA, for the root CA file. Without such a name, ask for the SHA-256 fingerprint of the certificate.

1. Join the access point of the station. It accepts new enterprise logins only there. A clock is not required: without one, the station checks the certificate dates against the build date of the firmware.
2. In **Device & records → Wi-Fi connection**, select **Client with AP recovery** or **Access point + client**, the SSID and **WPA2-Enterprise · PEAP username and password**.
3. Choose one check of the server:
   - In **Advanced Wi-Fi settings**, enter the **RADIUS certificate DNS name**. For a private CA, also upload its PEM file, at most 4096 bytes. Without a file the public CA list is used.
   - Above the username, tick **Approve the server certificate at the station**. The first connection stops before the login, and you approve the certificate as described below. You need the fingerprint from IT and somebody at the station.
4. Enter the username and the password.
5. Keep **Use the username as the outer identity**, unless IT gives another value.
6. Select **Save Wi-Fi settings** and read the result. The login has 60 seconds, the address 15 seconds.

<a id="approve-certificate"></a>

**Approve a certificate.** The page shows **New server certificate. Connection blocked.** at the first connection and **Server certificate changed. Connection blocked.** when the certificate is another one than before. The password was not sent. Everybody knows the password of the access point, so an approval also needs a person at the station:

1. Join the access point and compare the fingerprint on the page with the one from IT. Never approve it without IT.
2. Tick **I verified the fingerprint with IT.** and select **Approve certificate**.
3. The OLED shows `APPROVE LOGIN SERVER?` with the first 16 digits of the fingerprint. Compare them with the page.
4. Tap USER within 60 seconds. The station saves the certificate and connects.

Holding USER, waiting, changed Wi-Fi settings or a restart refuse it. A press in the first two seconds does not count. If the OLED asks and you did not select anything on the page, hold USER and tell IT: somebody else asks. A station without an OLED refuses the request. Use the login over USB there.

Without an approval the station tries again every 5 minutes and connects by itself when the server with the stored certificate answers. During an attempt the page does not show the certificate for up to a minute. An open question on the OLED is not interrupted.

**Login with a known fingerprint over USB.** The password then never goes to another server. Switch off the log file of the terminal. In the **Serial Monitor INPUT** at 115200 baud with **Newline**, enter `wifi-enterprise` and answer `SSID`, `Outer identity (Enter = username)`, `Username`, `Password` and `RADIUS leaf SHA-256 (64 hex)`. The station does not repeat your input. `OUTPUT: enterprise=saved …` confirms it. `enterprise=rejected error=…` names the wrong field. Each prompt waits 90 seconds. The login replaces the saved network. The mode **Access point only** becomes **Access point + client**.

**Signal check.** Enter `wifi-scan-ssid` in the same INPUT. The `[WiFi bench]` lines list the access points of the saved SSID. If three scans find none, 2.4 GHz does not reach this place.

Passwords and keys are stored in flash without encryption.

| Result | Action |
| --- | --- |
| SSID not found | Check name, distance and 2.4 GHz |
| Authentication failed or rejected | Check username, password, server name and CA with IT. After a rejected login, save once to try again |
| The server fingerprint could not be verified in storage | The saved fingerprint is damaged. The page cannot replace it. Use the login over USB |
| `enterprise_heap_wait` | Too little free memory for the login. The station tries again by itself |
| No IP address | Ask IT about DHCP and access rules |

<a id="no-network"></a>

### 7.3 No access over the network

The station keeps recording. Power records stay for 30 days, gas records for 62 days, and it sends them when the network is back. Without a DS3231 the time stays valid for 72 hours after the last answer and does not survive a power cut.

1. Go to the station and look for its access point. It is open whenever the station has no connection.
2. Join it as in [section 4.1](#open-the-page). If the address does not open, read it on the OLED page `WI-FI / LORA`. Without an OLED, use the address that the phone shows as gateway or router.
3. Read the result in **Device & records → Wi-Fi connection** and use the table in [section 7.2](#enterprise-wi-fi). After a rejected company login the station does not try again until you save once.
4. If the network stays away, download the CSV files here.

**Connected, but the page does not open.** The access point is closed then, and the network may separate its devices. Ask IT, or switch the router off for a moment so that the access point opens. Then save the mode **Access point + client**.

## 8. Website connection

### 8.1 Path of a record

[Fig. 12](#fig-iot-uplink) shows the path. A record is saved in flash first. The station moves its position only after the website has confirmed the record.

<a id="fig-iot-uplink"></a>

![Fig. 12. Path of a record to the website](assets/iot-uplink.svg)

A power station sends a heartbeat every 60 seconds and a live reading every 10 minutes. A gas station sends a heartbeat every 15 seconds, or every 10 to 60 seconds as the website asks. While the website accepts live values, 45 seconds between heartbeats are normal. After an outage the station delivers checkpoints of the last 30 days, gas hours of 62 days and trend points of 14 days.

<a id="register-a-station"></a>

### 8.2 Register a station

First check the local reading. The website needs a final HTTPS address without login page or redirect.

1. On the website, add the meter. Choose `device_id`, `meter_id` and the profile key. They cannot be changed later.
2. Download `iot_credentials.local.h`. The key is shown once. If it is lost, replace the key and download the file again.
3. Copy the file unchanged into `firmware/include/`. Git ignores it.
4. Build and flash this station ([section 3](#building-and-flashing)).
5. For a private server, enter the endpoint over USB ([section 8.4](#private-website-endpoint)).
6. Connect Wi-Fi and check the clock. `iot.error` in `/api/status` must become `heartbeat_accepted`, and the website card Connected.
7. Wait for the next record and compare it with the meter display.

| Meter | Profile key |
| --- | --- |
| Fort, Habuer | `fort`, `habuer` |
| Acrel ADL400, ACR10R, APM | `acrel-adl400`, `acrel-acr`, `acrel-apm` |
| Schneider PM5100 series, Delivered + Received | `schneider-pm5100-dr` |
| Gas turbine flow meter | `gas-turbine` |

Do not register `schneider-pm5100` or `adl400-legacy`. They only keep old data readable.

- The website IDs (1 to 64 letters, digits, `_` or `-`, for example `plant-a-gas-01`), the Device ID of the board and the LoRa IDs are independent.
- One image has one website source. If the saved meter mode differs, the station sends only heartbeats, and the page names the mode to select.
- Never use a `device_id` again for another meter or place. Only a replacement board for the same meter takes it over ([section 4.7](#replace-a-unit)).
- **New registration of a station.** It keeps its position and does not send delivered records again. Before you flash the new header, wait until `iot.lastAckDay` and `iot.lastAckSlot` show the newest record. Waiting records of another profile cannot go to the new card.
- If a board is lost, replace its key on the website.

<a id="refused-records"></a>

### 8.3 Refused records

The website can refuse a stored record for good, for example because it holds other data for the same event. The station then puts the record on a list, continues with the next one and keeps it in the archive. It offers the record again after each restart and every four hours.

- The page shows **The website refused records** and the number, at most 16.
- Read `stored record refused` in the OUTPUT and correct the cause on the website.
- With a full list, stored records wait, and the station tries again every 15 minutes. Heartbeats and gas trends continue. Only a conflict (409) makes room, and only after another stored record was accepted.
- A station that later uses only LoRa does not offer the records of this list.

<a id="private-website-endpoint"></a>

### 8.4 Private website address over USB

A station can use another HTTPS address without a new build, for example a company server with its own root CA. The key in the image must be registered on that server.

You need the full URL and the **root CA** in PEM format, at most 2048 bytes. The station refuses a server certificate. If the URL contains an IP address, the server certificate must list it.

In the **Serial Monitor INPUT** at 115200 baud with **Newline**:

1. Enter `website-endpoint`.
2. Enter the URL, for example `https://192.0.2.10:8443/api/iot-ingest`. The path must be exactly `/api/iot-ingest`.
3. Paste the root CA with its BEGIN and END lines, then enter a line with only `.`. For a server with a public certificate, only press Enter.
4. Wait for `OUTPUT: website=saved trust=private_ca restart_required=1` (or `trust=public_bundle`).
5. Restart. The OUTPUT shows `[IoT] website endpoint set over USB, trust=private CA`.
6. When Wi-Fi is connected, enter `website-probe`. `[IoT] probe … http=405` is correct: address, certificate and route work. `http=0` means that the connection failed.
7. Wait for an accepted heartbeat, because the probe does not check the key.

An application update keeps address and CA. `website-endpoint-clear` removes them: after `website=cleared restart_required=1` and a restart, the address of the image is used.

| `website=rejected error=` | Action |
| --- | --- |
| `invalid_url`, `iot_endpoint_…`, `endpoint_too_long`, `input_too_long` | Correct the URL: `https://`, the exact path, less than 256 characters |
| `website_ca_invalid`, `website_ca_too_long` | Use only the root CA in PEM format, at most 2048 bytes |
| `iot_header_not_compiled`, `iot_binding_invalid`, `iot_bearer_…` | Flash the private image of this station |
| `timeout` | Each prompt waits 90 seconds. Start again |
| `low_memory`, `website_storage_failed` | Restart and try again |

`[IoT] stored website endpoint is invalid; using the compiled endpoint` means: enter it again.

<a id="website-status"></a>

### 8.5 Status of the website connection

`/api/status` holds the state in `iot.error` and the last heartbeat error in `iot.heartbeatError`. `iot.phase` is 0 off, 1 idle, 2 sending, 3 waiting to retry, 4 blocked until the cause is corrected.

| Status | Meaning and action |
| --- | --- |
| `heartbeat_accepted` | Contact works |
| `heartbeat_accepted_waiting_for_meter` | The meter does not answer. Check the bus |
| `heartbeat_accepted_storage_unavailable`, `filesystem_unavailable…` | Storage is not mounted ([section 10.3](#storage-recovery)) |
| `waiting_for_wifi_rtc` | No Wi-Fi connection or no valid clock |
| `waiting_for_meter_mode` | Save the meter mode |
| `active_meter_profile_mismatch` | Select the mode that the page names, or flash the image for this meter |
| `iot_header_not_compiled`, `iot_disabled` | The image has no active website header |
| `iot_binding_invalid`, `iot_bearer_…`, `iot_endpoint_…` | Header changed. Download it again |
| `…_device_unauthorized` | Key replaced or source removed. Flash an image with the new header |
| `…_binding_mismatch` | `meter_id` or profile differs. Use the header of this source |
| `…_401_upstream_protection`, `…_403_upstream_protection` | A proxy or login page answered. The address must be open for the station |
| `…_redirect_blocked`, `…endpoint_not_found` | Use the final address |
| `…cloud_disabled`, `cloud_iot_disabled`, `gas_website_setup_required` | The website operator must enable IoT or gas |
| `…tls_certificate_rejected` | Check the station clock, the server certificate and the stored CA |
| `…tls_handshake_failed`, `…transport_failed`, `…no_response`, `…server_error` | Server or network fault. It tries again |
| `…tls_out_of_memory`, `…http_no_memory` | Too little memory. Next attempt after 30 seconds. If it repeats, copy the `[Heap…]` lines |
| `local_memory_wait` | Waits for memory, a page or a scan. Normal for some seconds |
| `…rate_limited` | The station waits as long as the website asks, at most 15 minutes. Check that only one station uses this `device_id` |
| `…ack_mismatch`, `receipt_id_mismatch`, `…unverified_http_error`, `…unexpected…` | Not a valid answer of the website. Check address and proxy |
| `ack_storage_failed`, `refused_list_storage_failed` | Flash did not save the progress, so the record is sent again, after 5 seconds and later every 15 minutes at most. If it repeats, check the storage |
| `checkpoint_window_hold` | Normal pause of the uploads, from 15 seconds before a power checkpoint to 20 seconds after it |
| `clock_ahead_of_website` | The clock is more than 240 seconds ahead. Correct it. Records wait |
| `clock_reference_unknown` | Normal after a start until the next heartbeat |
| `stored_record_set_aside`, `event_id_conflict`, `review_binding_or_payload` | Refused record ([section 8.3](#refused-records)) |
| `heartbeat_binding_or_payload_invalid` | Heartbeat refused. Uploads wait, next attempt every 15 minutes |
| `archive_window_exceeded`, `gas_archive_window_exceeded` | The outage was longer than the archive. Delivery continues with the oldest record left |
| `archive_read_retry`, `archive_lock_busy` | File busy. The station tries again |
| `archive_corrupt_needs_review`, `gas_archive_corrupt_needs_review` | A day file is damaged. It is kept, and later days continue |
| `power_checkpoint_payload_invalid`, `gas_hourly_payload_invalid` | One record is outside the limits of the website and stays on the station |
| `lora_transport_active` | This start uses LoRa |

The OUTPUT shows `[HTTPS]` and `[Upload]` every minute. In `[Upload]`, `queued` counts waiting trend points, `dropped` lost ones. `held=1` means that five trend points in a row were refused and the others are kept. `ack day` and `slot` are the last confirmed record, `waiting` tells whether another one waits. `refused=1` means a full list of refused records, `set_aside` its number. `bad_days` counts damaged archive days, and `retry_s` the seconds until the next attempt.

## 9. LoRa

LoRa is off in a new station. **Fit the antenna before you enable the radio.** The radio works from 863 to 928 MHz. Use only frequencies and powers that are allowed at your site. Station and Gateway must use the same protocol: **Adaptive-LoRa v7** for several stations with one Gateway, or the older **Energy Station wire v1**.

<a id="wire-v1"></a>

### 9.1 Energy Station wire v1

1. In the dashboard, open **Device & records → LoRa node / SX1262**.
2. Enter **Network ID** and **Gateway ID** of the Gateway and a **Node ID** that no other station uses.
3. Select **Generate key**, or enter the key of the Gateway (64 hexadecimal characters). Keep it private.
4. In **Radio parameters and retry timing**, use the values of the Gateway.
5. Tick **Enable the SX1262 radio** and select **Save radio settings**.
6. Wait for **Session paired**. **Listening** only says that the radio works. Then select **Send current sample** and check it at the Gateway.

| Setting | Default | Allowed |
| --- | --- | --- |
| Frequency | 915.000 MHz | 863 to 928 MHz |
| Bandwidth, SF, coding | 125 kHz, 7, 4:5 | 125, 250 or 500 kHz, 7 to 12, 4:5 to 4:8 |
| TX power | 14 dBm | 0 to 22 dBm |
| Preamble, sync word | 8, 18 | 8 to 64, 0 to 255 |
| Network, node, gateway ID | 1, 2, 1 | From 1. Node and gateway must differ |
| Sample interval | 60 s | 30 to 3600 s |
| ACK timeout, retries | 10 s, 2 | 1 to 60 s, 0 to 4 |

<a id="adaptive-lora"></a>

### 9.2 Adaptive-LoRa v7

The Gateway sends a Beacon and gives each station a time slot, see [Fig. 13](#fig-adaptive-lora-sequence). Records are encrypted and confirmed.

<a id="fig-adaptive-lora-sequence"></a>

![Fig. 13. One Adaptive-LoRa turn](assets/adaptive-lora-sequence.svg)

**Set up a station**

1. On a trusted computer, create the credential files with `tools/secure_provision.py` of the Adaptive-LoRa repository at commit `c95ee94`: `--workload application`, a payload ceiling of 32 bytes and the approved RF profile of the site. Keep them in a private folder outside the repository.
2. Install the gateway file on the Gateway as its manual says. **Never upload it to a station.** It contains the keys of all stations.
3. In the dashboard, open **Device & records → Adaptive-LoRa v7**. Choose `client-<id>.csv` of this station and select **Store credential**. The tag on the page is equal on all stations of one generation.
4. Select **Adaptive-LoRa v7** in **Protocol after reset**, and **Live kWh over LoRa**: **Off**, **Only while HTTPS is offline** or **Always**, every 10 to 1440 minutes.
5. Select **Save protocol**, then **Restart device**.
6. **Searching for gateway beacon** changes to **Synchronised with gateway**.
7. On the Gateway, assign the node ID to the correct website source. Keep a list of both.

To erase the credential, save **Energy Station wire v1**, restart, then select **Erase credential**.

**What it sends.** Checkpoints of 30 days or gas hours of 62 days, oldest first. Gas trend points and live samples do not go over LoRa. An accepted record is on the Gateway. Check on the website that it arrived.

**Wi-Fi and LoRa.** The station uses one path per start. In a LoRa turn, HTTPS uploads are suspended. With wire v1 they are not. With a website header and a client network it starts with Wi-Fi, otherwise with LoRa. It changes the path when no heartbeat or no Beacon was received, or a record waits, for 10 minutes. After repeated failures of both paths this time grows to 20, 40 and 60 minutes. A LoRa turn without any Beacon always ends after 10 minutes. After 60 minutes of LoRa it tries Wi-Fi. Each change is a controlled restart that waits for a near record and for unsaved gas hours.

**Duty wait.** After a start the station can wait until its airtime budget is free. Frames from before the restart count too. **Skip wait** works only before the first frame of this start. Tick **I confirm this radio did not transmit in the last 60 min.** only if that is true.

**Status codes.** The panel and `adaptiveLora` in `/api/status` show them. The link state is `off`, `config_error` (settings refused), `radio_error`, `searching`, `online` or `stale` (Beacon lost).

| Credential code | Meaning and action |
| --- | --- |
| `credential_absent`, `adaptive_credential_required` | Store the client credential first |
| `gateway_credential_refused` | This is the gateway file. Use the client file |
| `credential_empty`, `credential_format`, `credential_too_large`, `credential_device_length`, `credential_device_corrupt`, `config_length`, `config_corrupt` | File empty, damaged or over 1024 bytes. Export it again and do not edit it |
| `unsupported_schema`, `rf_profile_required`, `rf_profile_missing` | File too old or without an RF profile. Create it as in step 1 |
| `invalid_role`, `invalid_network_id`, `invalid_node_id`, `invalid_gateway_id`, `client_id_conflict`, `invalid_hello_interval`, `invalid_frequency`, `invalid_tx_power`, `invalid_antenna_gain`, `invalid_feeder_loss`, `invalid_payload_ceiling`, `invalid_workload`, `synthetic_sample_exceeds_ceiling` | The named value is wrong. Correct it in the provisioning |
| `station_profile_mismatch` | Not an application client with 32 bytes. Use the options of step 1 |
| `security_invalid_length`, `security_invalid_record`, `security_invalid_public_key`, `security_missing_key`, `security_profile_mismatch` | Key part damaged, or not from the same run as the device part |
| `security_invalid_registry` | Node ID outside the registry of the Gateway (at most 128 stations) |
| `rf_profile_unknown`, `rf_profile_revision`, `rf_profile_not_verified` | This firmware does not accept the RF profile |
| `rf_band_outside_board`, `rf_channel_not_permitted`, `rf_bandwidth_not_permitted` | Frequency or bandwidth not allowed |
| `rf_hopping_required`, `rf_lbt_required`, `rf_band_filter_required` | A required function or filter is missing |
| `rf_conducted_power_exceeds_limit`, `rf_eirp_exceeds_limit` | Too much power for profile and antenna |
| `rf_dwell_exceeds_limit`, `rf_duty_cycle_below_one_packet`, `schedule_gateway_frame_exceeds_access_rule`, `schedule_client_frame_exceeds_access_rule` | A frame is longer than the airtime rule allows |
| `schedule_invalid_network` | Wrong number of stations or payload size |
| `select_wire_v1_first`, `restart_wire_v1_first`, `confirmation_required` | Before you erase: save wire v1, restart, then confirm |
| `invalid_lora_stack`, `lora_stack_storage_failed`, `adaptive_storage_failed` | Wrong selection, or flash did not keep it. Save again |
| `session_floor_unreadable` | The stored session counter cannot be read, so the radio stays off. Restart. If it stays, report it |

| Link code | Meaning and action |
| --- | --- |
| `gateway_beacon_timeout` | No Beacon in the last periods. Check Gateway, distance and antennas |
| `radio_init_failed`, `radio_restart_failed`, `radio_fault` | The SX1262 failed. Restart. If it repeats, check supply and board |
| `radio_watchdog_failed`, `queue_allocation_failed`, `runtime_allocation_failed`, `task_allocation_failed` | The radio task did not start, usually for lack of memory. Copy the `[Heap]` lines |
| `station_requires_client_role` | The stored file is not a client file |
| `airtime_write_unclaimed`, `airtime_write_timeout`, `airtime_write_unverified` | The airtime record was not saved in flash, so the radio does not send. Restart. If it repeats, report it |
| `airtime_frame_exceeds_budget` | One frame is longer than the airtime budget. Check the RF profile |
| `alora_waiver_queued` | **Skip wait** was accepted |
| `alora_waiver_unavailable`, `attestation_required` | **Skip wait** is not possible now, or the box is not ticked |

| Delivery code | Meaning and action |
| --- | --- |
| `cursor_read_retry` | Position not readable at this moment. The station tries again |
| `archive_…`, `gas_archive_…` | As in [section 8.5](#website-status) |
| `record_time_in_future` | The next record lies after the station clock. Check the clock |
| `payload_not_admitted` | The Gateway refused the size three times in a row. The station offers one record every 15 minutes until one is admitted. Use the same payload ceiling on both sides. No restart is needed |
| `payload_too_large` | The record does not fit into a frame. The station offers it again every 15 minutes and skips no record. Check the versions |
| `station_status_not_accepted` | The Gateway accepted none of 20 station statuses since the start. Records are sent without it. Update the Gateway |
| `adaptive_start_failed` | Adaptive-LoRa did not start. HTTPS uploads continue. Read the link code |

A record ends as `accepted`, as `missing`, `unknown` or `inactive` (sent again after 15 seconds), or as `not_admitted` or `too_large`. `skippedInvalid` counts records outside the limits of the website. They stay on the station.

**Not proven on hardware:** meter records through the Gateway to the website, a real meter on a LoRa station, and several stations with one Gateway. See [Evidence](REFERENCE.md#evidence).

## 10. Storage and recovery

### 10.1 How a reading is stored

[Fig. 14](#fig-storage-pipeline) shows the way of a checkpoint. The station writes it to the settings memory (NVS) and to the file system (LittleFS), reads both back and compares them. Both are on the same flash chip, so export regularly.

<a id="fig-storage-pipeline"></a>

![Fig. 14. Path of a reading into flash](assets/storage-pipeline.svg)

Gas data is only in LittleFS. When LittleFS fails, NVS holds the checkpoints of the current and one previous day. After that the station blocks a new day to protect the older one.

### 10.2 After a power cut

[Fig. 15](#fig-power-recovery) shows the start. The station takes the newest valid copy of each day.

<a id="fig-power-recovery"></a>

![Fig. 15. Start after a power cut](assets/power-recovery.svg)

1. Check the date and time.
2. Check the storage: `FS:OK` on the OLED page `DIAGNOSTICS`. `FS:ERR` can also mean unsaved records.
3. Check the last records. Rows during the cut are **Missed**.
4. Compare the live reading with the meter.

A reading in RAM or a write in progress can be lost. The battery of the DS3231 only keeps the clock. If power dips are common, use a UPS with a measured hold time. If the saved meter settings are damaged, the station stops recording until you save the meter mode and connection again.

<a id="storage-recovery"></a>

### 10.3 Storage does not mount

The home page then opens `/storage-recovery`. The dashboard has the same functions in **Device & records → Storage and restart**. **Do not format first.** A failed mount does not prove that the records are lost.

1. After an update, first write the old image back ([section 3.4](#update-an-installed-station)).
2. Select **Retry mount** (dashboard: **Re-mount**). It erases nothing.
3. If it works, select **Restart device** and stop here.
4. If it fails, select **Copy storage report**. Paste it into the support chat with the boot log and the last flashed sketch name.
5. If the records matter, copy the whole flash as in step 4 of [section 3.4](#update-an-installed-station). Keep the file private.
6. Only if you accept the loss, select **Format…** (recovery page: **Format LittleFS…**) and type `FORMAT`.
7. Wait for the result, then select **Restart device**. If the format failed, start again at step 2.

Format erases the power and gas archives, trend points, upload positions and the list of refused records. It also erases the CA file of the company network: upload it again over the access point ([section 7.2](#enterprise-wi-fi)). It keeps settings, passwords, keys, the website address with its CA and the checkpoints in NVS.

| State | Meaning |
| --- | --- |
| `mount_failed` | Unknown cause. Follow the steps |
| `no_superblock` | The start of the file system is empty. LittleFS cannot recover anything. Format is offered at once |
| `partition_missing` | Do not format. Flash the correct partition table |
| `initialized_blank_partition` | The partition was completely empty, and the station prepared it |

Near a scheduled record the station refuses a restart, mount or format. With a gas meter it also refuses a restart while an hour is not in flash yet, for at most 10 minutes after the first try. Try again after a minute.

**Without the page,** only after a failed mount. **This erases the same data.** Reset with USER released, press USER during the start animation and hold it for the five seconds of `Hold USER for 5 sec`. An earlier release cancels it.

### 10.4 Full or damaged storage

The station deletes old days by itself. A damaged file gets a name from `.bad` to `.bad9`. When all names are used, the newest damaged file replaces `.bad9`. Recording continues.

| Line in the OUTPUT | Meaning |
| --- | --- |
| `[Gas history] newest stored hour … is ahead of the clock …` | The clock is or was wrong. No hour is stored until the clock reaches that time |
| `[Gas history] UTC hour … cannot be stored (…)` | This hour is lost for the reason in brackets |
| `[Capture] file of day … cannot be read now, trying again` | File busy. No empty day is started |
| `[NVS] stored settings cannot be read …`, page error `settings_unreadable` | The settings memory gave no answer. Nothing is measured or written over it. The station restarts by itself, first after 10 seconds, later after up to 11 minutes. If it stays, report it and do not erase the flash |
| `[NVS] WARNING: settings memory nearly full …` | New settings, saved meters or a root CA can be refused. The stored ones stay. Report it |

`rtc_recovery_ack_cursor_unverified` while you set the clock back: the upload position is not read yet. Try again later.

## 11. Diagnostics

<a id="diagnostic-console"></a>

### 11.1 Diagnostic console

The console sends single read requests and shows every byte. **A test pauses recording.** Do not test near a scheduled record, and always finish with **Resume measurement**. Closing the browser does not resume it.

Enter each line in **Command input** and select **Run command**:

1. Open **Meter setup → Diagnostic console** and enter `status`. Check ID, baud rate, parity, direction and pins.
2. Enter `intermediate`: one request with TX, RX and result.
3. Enter `diagnose` for the full test: three seconds of listening, one probe, all reads of the profile, a report.
4. Wait for `[REPORT_END]`, then select **Download output**.
5. Select **Resume measurement** and check the live reading.

Over USB, enter `debug` in the **Serial Monitor INPUT** at 115200 baud with **Newline**, then the same commands, and `resume` at the end. This works only in power meter mode. `status`, `report`, `help`, `compare`, `plan show` and `discoveryreport` do not pause recording. A line has at most 95 characters. The first command takes about 16 KB of memory until the next restart.

<a id="diagnostic-results"></a>

| Result | Meaning and next step |
| --- | --- |
| `0x00`, `[VALID_RESPONSE]` | ID, function, length and CRC are right. Compare the value with the display |
| `0x01` to `0x04`, `[COMM_VALID_EXCEPTION]` | The meter answered but refused the address. The bus works. Check the model |
| `0xE0 WRONG_SLAVE_ID` | Check the ID and look for a second device |
| `0xE1 WRONG_FUNCTION` | Look at the RX bytes |
| `0xE2 RESPONSE_TIMEOUT` | No complete answer. Check ID, baud rate, parity, direction, A and B |
| `0xE3 CRC_ERROR` | Damaged answer. Check baud rate, parity and cable |
| `0xE4 ABORTED` | The test was stopped |
| `0xE5 LOCAL_UART_ERROR` | The UART of the station failed. Not a meter fault |
| `0xE6 INVALID_FRAME_LENGTH_OR_ECHO` | Wrong length, or only the own request came back. Check DE, /RE and the direction setting |
| `0xE7 RX_OVERFLOW` | Too many bytes. Look for noise or a second master |

With ADL400 and Schneider, the station skips an echo and uses a valid answer after it. With other meters it refuses an answer with an echo before it. The answer limit is 2000 ms for power meters and 450 ms for the gas meter.

**Silence does not prove a broken or missing module.** The module cannot report that it has power. Measure its supply, or test with a module that works.

<a id="diagnostic-commands"></a>

### 11.2 Commands

Addresses are hexadecimal as sent on the bus. Do not add 40001. The number after it is the count of words, 1 to 3.

| Purpose | Command |
| --- | --- |
| Listen without sending | `basic` or `listen 5` (1 to 30 s) |
| Level at the RX pin | `rxcheck` |
| One request, all reads, full test | `intermediate`, `deeper`, `diagnose` |
| Read an address, set the probe | `reg 0082 2`, `probe 0058 2` |
| Read energy once, or repeatedly | `read`, `poll` |
| Compare word orders, ADL400 counters | `primary`, `adl400` |
| Profile of the test | `profile fort`, or another power meter key of [section 8.2](#register-a-station) |
| Serial settings | `id 1`, `baud 9600`, `parity N`, `stops 1` |
| Pins (RX, TX) and direction | `pins 40 42`, `direction manual`, `direction auto` |
| Times | `timeout 2000` (50 to 5000 ms), `interval 2000` (ms), `gap 200` (ms), `settle 100` (µs) |
| Search | `range 1 16`, `bauds 9600 19200`, `parities NEO`, `scanmode current` or `matrix`, `scan` |
| Survey | `discoverplan 0000:1,0058:2`, `discover`, `discoveryreport` |
| Own list, at most 8 reads | `plan clear`, `plan add 0080 1`, `plan show`, then `deeper` |
| Conversion | `energy 0082`, `ratios 002C`, `scale 0.001`, `order normal` or `swap`, `decode on` or `off` |
| Compare with and without A/B | `check connected`, `check isolated`, `compare` |
| Counters, report, stop, end | `stats clear`, `report`, `x`, `resume` |

- `rxcheck` prints `[RX_WEAK_BIAS_FOLLOWING]`, `[RX_HIGH_HELD]`, `[RX_LOW_HELD]` or `[RX_VARIABLE]`. It describes the level at GPIO40 and does not detect the module.
- Run `check connected` with A and B connected. Then remove only A and B at the module and run `check isolated`. Bytes without A and B are local noise.
- Loopback: switch off, remove the TTL wires of the module and connect GPIO42 to GPIO40. Switch on and run `intermediate`. An echo (`0xE6`, Fort profile) is the expected result. Remove the jumper afterwards.
- **Raw TX/RX diagnostics** in **Meter setup** records 12 exchanges without a pause: **Capture next 12**, then **Download raw log**.

<a id="install-fortserialdebug"></a>

### 11.3 Standalone sketch FortSerialDebug

The sketch in `examples/FortSerialDebug` tests the bus without the main firmware. It only reads and stores nothing. **Use a spare board.** Another partition table can make the records of a station unreachable.

**PlatformIO,** in a **computer terminal** at the repository root: `pio run -d examples/FortSerialDebug -t upload`

**Arduino IDE:**

1. Select **Sketch → Include Library → Add .ZIP Library** and choose `FortMeter-library-v4.2.0-rc.17.zip` of the release, or copy `firmware/lib/FortMeter` into the `libraries` folder of the Sketchbook.
2. Open `FortSerialDebug.ino`. Select an ESP32-S3 board with 8 MB flash, Arduino ESP32 3.3.11, PSRAM and **USB CDC On Boot** disabled. Upload it.

**Run a test.** The wiring is the one of [section 2.1](#rev-5-wiring). In the **Serial Monitor INPUT** at 115200 baud with **Newline**, enter `status`. Then enter the lines of a recipe from [`cases/`](../examples/FortSerialDebug/cases) one by one, without the comments, and wait for each result. The commands are those of section 11.2. The recipes use the Fort profile.

| What you see or want | Recipe |
| --- | --- |
| Bytes without a request | `01-passive-rx.txt` |
| Only an echo, or no answer | `02-echo-or-no-reply.txt` |
| Unknown baud rate or parity | `03-serial-matrix.txt` |
| An exception | `04-register-exception.txt` |
| Unclear register width | `05-raw-map-audit.txt` |
| kWh with PT and CT | `06-configured-kwh.txt` |
| Slow answers | `07-timeout-comparison.txt` |
| Unclear word order | `08-word-order-comparison.txt` |

<a id="meter-discovery"></a>

### 11.4 Search an unknown meter and save a device

[Fig. 16](#fig-meter-discovery) shows the search. An answer does not prove the brand or the meaning of a register.

<a id="fig-meter-discovery"></a>

![Fig. 16. Search for an unknown meter](assets/meter-discovery.svg)

1. Open **Meter setup → Meter discovery and saved devices**.
2. Enter a small ID range. Keep the saved format, or select **Full serial matrix** (1200 to 115200 baud, three parities, one or two stop bits). This can take hours.
3. Check **FC03 probe plan**: at most eight entries `HEX:WORDS`, for example `0000:1,0100:2`. The timeout is 150 to 3000 ms, default 350.
4. Select **Start discovery**. Recording is paused. A finding needs two valid answers. An exception counts too. **Stop discovery** restores the saved reader. The search ends after four findings.
5. Enter an **Installation name** and a model and select **Save finding to flash**. Keep **Unknown / observation only** if you do not know the meter.
6. For a known meter, select its production profile. Confirm that you compared address, word order, units and ratios with the display.
7. Select **Use for measurement**. It needs two data answers without exception for each required read, an allowed baud rate and one stop bit.
8. Select **Download development report** before the next search, which replaces findings that are not saved.

Acrel ACR and APM meters need steps 5 to 7 before the station records. The station keeps four devices. Export the report before you remove one. The active device cannot be removed.

<a id="crash-diagnosis"></a>

### 11.5 Unexpected restart and crash report

The dashboard shows the last reason in **Device & records → Restart and checkpoint recovery**. `/api/crash` holds the last eight.

| Reason | Meaning and action |
| --- | --- |
| `power_on` | Power was switched on. If nobody did that, check plugs and supply |
| `software_restart` | Restart from the page or change of the transport |
| `external_pin` | RST button or USB serial adapter |
| `brownout`, `power_glitch` | The supply voltage dropped. Measure 5 V under load, use a better cable. A core dump is not to be expected |
| `panic`, `cpu_lockup` | Fault in the firmware. Download the core dump |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | A task was blocked. Download the core dump and copy the OUTPUT |

**Previous run** shows uptime and free memory shortly before the restart.

1. Join the access point and open its address. Over the client network the station answers `ap_required`.
2. In **Device & records → Stored crash record**, select **Download core dump**.
3. The OLED shows `DOWNLOAD CORE DUMP?` and the address that asks. Your page shows your own address. **If both are equal,** tap USER within 60 seconds, and the page downloads the file. If they differ, or the page says that the OLED shows another question, somebody else asks: hold USER. Waiting or a restart refuses too.
4. Keep the file private, because it can contain passwords and keys. Give it only to the person who maintains the firmware.
5. Select **Erase crash record**. A new crash replaces the record.

A station without an OLED refuses the download. Read the record over USB there, with the COM port of the board. The command restarts the station, so keep away from a full hour (gas) or a checkpoint (power). `$pioPython` is set as in [section 3.4](#update-an-installed-station):

```text
& $pioPython -m esptool --chip esp32s3 --port COM5 read-flash 0x7F0000 0x10000 coredump.bin
```

To decode it you need `firmware.elf` of exactly the same build. The panel shows the start of its SHA-256. In a **computer terminal** at the repository root:

```text
pip install esp-coredump
esp-coredump info_corefile --core-format raw --core coredump-<elf prefix>.bin firmware/.pio/build/heltec_v3/firmware.elf
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <addresses of the panel>
```

After a task watchdog reset, the blocked task stands in the OUTPUT below `did not reset the watchdog`.

The station prints `[Heap]` every 60 seconds. `min` is the lowest free memory since the start ([limits](REFERENCE.md#heap-admission)). In a LoRa turn with enterprise Wi-Fi, restart the station after a diagnostic command, because memory is short.

## 12. Troubleshooting

[Fig. 17](#fig-troubleshooting) leads from the symptom to the cause. Change one thing at a time.

<a id="fig-troubleshooting"></a>

![Fig. 17. From the symptom to the cause](assets/troubleshooting.svg)

| Symptom | Next step |
| --- | --- |
| Page does not open | Read the address on the OLED page `WI-FI / LORA`. Use `http://`. [Section 7.1](#connect-to-wi-fi) |
| Old values or HTTP 503 | Memory is short. Wait and close other tabs |
| OLED dark | Press USER once |
| **Meter offline**, timeouts, CRC errors, echo | Check ID, baud rate, parity, direction, A and B. Run `intermediate`. [Section 11.1](#diagnostic-results) |
| Meter offline after an update | Old RS485 wires. Rewire to Rev.5, or write the old image back |
| Wrong kWh | Check model, PT, CT and display page. [Section 4.4](#compare-the-reading) |
| Row **Missed**, or an hour is missing | Check clock, meter, storage, and tests at that time. [Section 5.3](#collect-readings), [section 6.3](#gas-records) |
| Clock wrong or **RTC not set** | `rtc_not_responding`, `i2c_bus_unavailable`, `i2c_read_failed`: check 3.3 V, GND, GPIO6, GPIO7 and pull-ups. The wait starts at 5 seconds and doubles up to 300 seconds. [Section 5.4](#clock) |
| Storage does not mount | Do not format. [Section 10.3](#storage-recovery) |
| Company Wi-Fi login fails | [Section 7.2](#enterprise-wi-fi) |
| Website card not Connected, records refused | Read `iot.error`. [Section 8.5](#website-status) |
| **Searching for gateway beacon** does not end | Check Gateway, antennas, RF profile and generation. [Section 9.2](#adaptive-lora) |
| Wire v1 stays at **Awaiting gateway** | Compare IDs, key and radio values. [Section 9.1](#wire-v1) |
| Station restarts | [Section 11.5](#crash-diagnosis) |
| Buzzer sounds all the time | Wrong module type. [Section 2.1](#rev-5-wiring) |

**Report to support:** firmware version, meter model and settings, what you changed, the OUTPUT and a photo of the meter display. Remove passwords and keys. Never send a flash copy, a private image or a core dump to a chat.

## Appendix A. Local API

A POST, `/api/storage/inspect` and `/api/crash/download` need the `token` of the status answer, which changes with each restart. HTTP 202 means that the command is queued. The result appears in the status.

<a id="integration-map"></a>

### A.1 Dashboard and records

| Route | Purpose |
| --- | --- |
| `/api/status` | Live reading, clock, network, storage and delivery state |
| `/api/config` | Save the power meter connection |
| `/api/meter-source` | Save meter mode, gas settings and alarms |
| `/api/scan/start`, `/api/scan/cancel`, `/api/scan/apply` | Find a meter |
| `/api/checkpoints` | Checkpoints, `?day=<day>`, as CSV with `&format=csv` |
| `/api/history` | Available days, checkpoint days with `?kind=checkpoints` |
| `/api/export` | CSV of the older half-hour intervals |
| `/api/diagnostic` | Diagnostic console, GET and POST |
| `/api/uart` | Last 32 events of the bus |
| `/api/trace`, `/api/trace/start`, `/api/trace/stop` | Raw capture |
| `/api/system` | Tasks, stacks, memory and entries of the settings memory |
| `/api/network` | Save the Wi-Fi settings |
| `/api/network/scan` | List of networks (GET), start a scan (POST) |
| `/api/network/approve-peer` | Ask at the station for the approval of a RADIUS certificate, only over the access point |
| `/api/display` | OLED screensaver and startup sound |
| `/api/time`, `/api/mute` | Set the clock, mute the alarm |
| `/api/led` | Not available on this board |
| `/api/lora/config`, `/api/lora/control` | Wire v1 settings, pairing and sample |
| `/api/lora/stack` | Select the LoRa protocol |
| `/api/lora/adaptive/credential`, `/api/lora/adaptive/credential/erase` | Store or erase the client credential |
| `/api/lora/adaptive/airtime/waive` | Skip the duty wait, with `attestation=SILENT_ONE_WINDOW` |
| `/api/storage/retry`, `/api/storage/format` | Mount again, format with `confirm=FORMAT` |
| `/api/storage/inspect` | Storage report, only while the storage is not mounted |
| `/api/device/restart` | Restart with `confirm=restart` |
| `/api/crash` | Crash summary and reset history |
| `/api/crash/download`, `/api/crash/erase` | Core dump, access point only. The download also needs USER |

<a id="discovery-and-named-device-api"></a>

### A.2 Discovery and saved devices

| Route | Purpose |
| --- | --- |
| `/api/meter-lab` | GET: findings and saved devices, `download=1` as a file. POST: `start`, `save`, `select`, `remove` |
| `/api/meter-lab/stop` | Stop the running search |

<a id="glossary"></a>

## Appendix B. Glossary

| Term | Meaning |
| --- | --- |
| AP, client | Access point of the station, its connection to a router |
| CT, PT | Ratios of the current and voltage transformers |
| NVS, LittleFS | Settings memory and file system in flash |
| Nm³ | Gas volume at standard conditions (20 °C, 101.325 kPa) |
| Duty | Share of time in which a radio may send |
