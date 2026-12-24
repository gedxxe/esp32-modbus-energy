# Midea Energy Station

Firmware for a Heltec WiFi LoRa 32 V3.4 that reads one power meter or one gas flow meter over RS485 and keeps the readings. This is the **Client**. Firmware 4.2.0-rc.16. A summary in Indonesian is [at the end](#bahasa-indonesia).

The station reads the meter with Modbus RTU and never writes to it. It stores each record in its own flash, shows a dashboard in English and Indonesian without the internet, and sends records to a website over HTTPS or through a LoRa Gateway. [Fig. 1](#fig-system-overview) shows the path of a reading.

<a id="fig-system-overview"></a>

![Fig. 1. From the meter to the website](docs/assets/system-overview.svg)

## Supported meters

| Meter | Reads | State |
| --- | --- | --- |
| Fort power meter | Imported kWh | Supported |
| Acrel ADL400 | Total kWh | Supported |
| Habuer | Total kWh, kvarh, power factor, frequency | Supported, model name unknown |
| Schneider PM5100 | Delivered plus received kWh | Supported, tried on a PM5110 |
| Acrel ACR10R-DxxTE, APM800, APM801, APM810 | Imported kWh, primary side | Candidate, needs a verified saved meter before it records |
| Gas turbine flow meter | Volume, flow, pressure, temperature | Supported |

The register maps of the supported meters were tried on a real meter with a separate reader. The complete firmware is not yet compared with the display of a power meter ([Evidence](docs/REFERENCE.md#evidence)).

A power station stores ten checkpoints a day, at 06:00 to 08:00 and 17:00 to 19:00 WIB every 30 minutes. A gas station stores one record each hour and one trend point every five minutes.

## Hardware and versions

- Heltec WiFi LoRa 32 V3.4 with ESP32-S3FN8, 8 MB flash and no PSRAM. No other board works.
- RS485 module for 3.3 V logic, DS3231 clock module, passive buzzer module triggered by a low level.
- pioarduino platform 55.03.311 with Core 6.1.19, Arduino ESP32 3.3.11, ESP-IDF 5.5.5, esp-dl 3.3.15.
- ModbusMaster 2.0.1 with the patch fort.1, Adafruit SSD1306 2.5.13, Adafruit GFX 1.11.11, Adafruit BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, RadioLib 7.8.1, Adaptive-LoRa from commit c95ee94.

## Quick start

**A station that is already in use holds records.** Do not use these steps for it. Do not erase its flash and do not write the factory image to it. Follow [Update an installed station](docs/MANUAL.md#update-an-installed-station).

1. Wire the station as shown in [Hardware and wiring](docs/MANUAL.md#2-hardware-and-wiring). Connect the antenna before you switch the board on.
2. In a **computer terminal** at the root of this repository, install the pinned tools, build and upload. The first build also builds the SDK and can take more than half an hour. If `pio` is not found, use the command that the first script prints.

   ```text
   python tools/setup-core.py
   pio run -d firmware -e heltec_v3
   pio run -d firmware -e heltec_v3 -t upload
   ```

3. Join the access point of the station and open `http://192.168.4.1`.
4. Choose the meter, save, and compare the reading with the display of the meter. [First commissioning](docs/MANUAL.md#4-first-commissioning)

## Documents

| Document | For |
| --- | --- |
| [Manual](docs/MANUAL.md), also [in Indonesian](docs/MANUAL.id.md) | Mounting, starting, using and repairing a station |
| [Technical reference](docs/REFERENCE.md) | Register maps, record formats, protocols, memory, evidence |
| [Release history](CHANGELOG.md) | Changes of each version |
| [Website contract](docs/engineering/WEBSITE_CONTRACT_V0_2_0.md) | Messages between Client, Gateway and website |
| [AGENTS.md](AGENTS.md) | Rules, code map and commands for contributors and AI agents |

The other parts of the system are the [Gateway](https://github.com/gedxxe/esp32-modbus-energy-gateway) and the [website](https://github.com/gedxxe/Midea-JRE-UNILAND-Waste-Calculator).

## Limits that matter

- For monitoring only. It is not certified, not a billing meter and not a control system.
- Without a valid clock nothing is recorded. A reading that was missed stays missing: the station never estimates one.
- Website access needs a private build with the key of that station. The published firmware has none.
- Settings in flash are not encrypted. Who holds the board can read its keys and passwords.
- Delivery of meter records over LoRa to the website, long runs and power cuts are not proven on hardware yet. [Evidence](docs/REFERENCE.md#evidence)

## Contributing and licence

Read [AGENTS.md](AGENTS.md) first, keep a change small, and add a test that fails without it. The commands for tests and checks are there. A change of a register needs the page of the meter manual and a comparison with a real meter.

Original code is licensed under the GNU GPL, version 3 only ([LICENSE](LICENSE)). Libraries, meter manuals and brand artwork keep their own terms ([NOTICE](NOTICE)).

## Bahasa Indonesia

Firmware ini membuat Heltec WiFi LoRa 32 V3.4 membaca satu meter listrik atau satu meter aliran gas lewat RS485 Modbus RTU. Stasiun hanya membaca dan tidak pernah menulis ke meter. Setiap catatan disimpan di flash, ditampilkan di dasbor tanpa internet, lalu dikirim ke situs web lewat HTTPS atau lewat Gateway LoRa ([Gambar 1](#fig-system-overview)).

**Meter:** Fort, Acrel ADL400, Habuer, Schneider PM5100 dan meter aliran gas turbin. Acrel ACR10R dan APM800/801/810 baru mencatat setelah perangkatnya diverifikasi.

**Stasiun yang sudah dipakai berisi catatan.** Jangan pakai langkah di bawah ini untuk stasiun itu. Jangan hapus flash dan jangan tulis image factory. Ikuti [langkah pembaruan di manual](docs/MANUAL.id.md#update-an-installed-station).

**Mulai:**

1. Pasang kabel sesuai [bab 2 manual](docs/MANUAL.id.md). Pasang antena sebelum papan diberi daya.
2. Jalankan tiga perintah di [Quick start](#quick-start) dari **terminal komputer** di folder utama repositori. Build pertama bisa lebih dari setengah jam.
3. Sambungkan ponsel atau laptop ke access point stasiun, lalu buka `http://192.168.4.1`.
4. Pilih meter, simpan, lalu bandingkan hasilnya dengan layar meter.

**Penting:**

- Tanpa jam yang benar, tidak ada yang dicatat. Pembacaan yang terlewat tetap kosong dan tidak pernah diperkirakan.
- Kiriman ke situs web memerlukan build pribadi dengan kunci stasiun itu. Jangan bagikan image tersebut.
- Alat ini hanya untuk pemantauan, bukan untuk penagihan atau kendali.

Petunjuk lengkap ada di [manual bahasa Indonesia](docs/MANUAL.id.md). Referensi teknis dan riwayat rilis hanya tersedia dalam bahasa Inggris. Lisensi kode asli: GNU GPL versi 3 saja.
