# Midea Energy Station

[English](README.md) · **Bahasa Indonesia**

![Firmware 4.2.0-rc.15](docs/assets/badges/firmware.svg) ![Heltec WiFi LoRa 32 V3.4](docs/assets/badges/board.svg) ![GPL-3.0-only](docs/assets/badges/license.svg)

<p align="center"><img src="docs/assets/system-overview.svg" alt="Meter RS485 terhubung ke Heltec yang melayani dasbor lokal dan dapat mengirim rekaman ke situs web atau gateway LoRa." width="920"></p>
<p align="center"><sub><b>Gambar 1</b> Satu master Modbus RTU membaca meter yang dipilih dan menyimpan rekamannya secara lokal untuk ditampilkan atau dikirim.</sub></p>

Midea Energy Station memakai Heltec WiFi LoRa 32 V3.4 sebagai stasiun Modbus RTU baca-saja untuk satu meter RS485. Dasbor dwibahasa berjalan pada perangkat. DS3231 menyediakan waktu untuk pencatatan lokal saat router dan browser offline.

## Kemampuan stasiun

| Kemampuan | Penggunaan |
| --- | --- |
| Pengukuran daya | Baca kWh kumulatif dari Fort, model Acrel yang didukung, atau meter seri Schneider PM5100. Ekspor sepuluh checkpoint terjadwal setiap hari ke CSV. |
| Pengukuran gas | Pantau laju alir, tekanan, suhu, dan totalizer pada flow meter turbin yang didukung. Tinjau selisih volume per jam dan atur alarm. |
| Commissioning meter | Cocokkan pengaturan serial, periksa frame TX/RX yang tertangkap, dan verifikasi binding perangkat bernama dari dasbor. |
| Akses lokal dan jarak jauh | Gunakan AP stasiun, Wi-Fi personal, atau SSID WPA2-Enterprise apa pun yang memakai PEAP/MSCHAPv2. Kirim catatan ke endpoint website HTTPS yang menerapkan API ingest, atau atur SX1262 bawaan untuk gateway LoRa yang kompatibel. |
| Pemulihan rekaman | Tinjau rekaman yang bertahan dan status penyimpanan setelah restart. Ikuti pemeriksaan pemulihan sebelum memformat penyimpanan. |

## Mulai di sini

| Pekerjaan | Bagian manual |
| --- | --- |
| Hubungkan RS485, DS3231, dan buzzer pasif | [Perangkat keras dan wiring Rev.5](docs/id/MANUAL.md#hardware-and-wiring) |
| Build dari source atau flash image rilis | [Build dan flashing](docs/id/MANUAL.md#building-and-flashing) |
| Buka dasbor, simpan pengaturan meter, dan verifikasi pembacaan | [Commissioning awal](docs/id/MANUAL.md#first-commissioning) |
| Baca OLED, ekspor kWh, atau tinjau volume gas per jam | [Pengoperasian harian](docs/id/MANUAL.md#daily-operation) · [Flow meter turbin gas](docs/id/MANUAL.md#gas-flow-operation) |
| Atur Wi-Fi, pengiriman ke situs web, atau radio | [Jaringan dan koneksi ke situs web](docs/id/MANUAL.md#networking) · [LoRa bawaan](docs/id/MANUAL.md#lora) |
| Pulihkan rekaman atau telusuri gangguan komunikasi | [Integritas dan pemulihan data](docs/id/MANUAL.md#data-integrity) · [Diagnostik dan pemecahan masalah](docs/id/MANUAL.md#diagnostics-and-troubleshooting) |

## Build dan flashing

Jalankan perintah berikut dari terminal komputer di root repositori saat Heltec V3.4 terhubung melalui USB. Pakai Core dan interpreter yang ditampilkan skrip setup. Tutup monitor serial sebelum upload dan lepaskan tombol USER selama reset biasa.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
```

Target ini memiliki flash 8 MB dan memakai RAM internal. Untuk memprogram bootloader, tabel partisi, dan aplikasi secara terpisah, ikuti [offset image rilis](docs/id/MANUAL.md#release-images).

Build memakai platform pioarduino 55.03.311, pioarduino Core 6.1.19, Arduino ESP32 3.3.11, ESP-IDF 5.5.5, serta esp-dl 3.3.15. Transport meter memakai ModbusMaster 2.0.1 dengan patch fort.1. Pustaka lainnya mencakup Adafruit SSD1306 2.5.13, Adafruit GFX 1.11.11, Adafruit BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, dan RadioLib 7.8.1.

## Peta dokumentasi

| Dokumen | Isi |
| --- | --- |
| Manual operator dan teknisi | Pemasangan, konfigurasi, pengoperasian, dan pemecahan masalah. [English](docs/MANUAL.md) · [Indonesia](docs/id/MANUAL.md) |
| Referensi teknis | Peta register, format rekaman, protokol radio, dan keputusan desain. [English](docs/REFERENCE.md) · [Indonesia](docs/id/REFERENCE.md) |
| Peta memori | Pemakaian RAM internal per blok, task, dan core. [English](docs/MEMORY.md) · [Indonesia](docs/id/MEMORY.md) |
| Catatan validasi | Pemeriksaan software dan bukti pengujian perangkat yang dicatat menurut tanggal. [English](docs/VALIDATION.md) · [Indonesia](docs/id/VALIDATION.md) |
| FortSerialDebug mandiri | Pemasangan Arduino, Serial Monitor, dan resep uji lapangan. [English](examples/FortSerialDebug/README.md) · [Indonesia](examples/FortSerialDebug/README.id.md) |
| Pengembangan dan rilis | [Instruksi agen](AGENTS.md) · Panduan kontribusi [EN](CONTRIBUTING.md) / [ID](CONTRIBUTING.id.md) · Riwayat rilis [EN](CHANGELOG.md) / [ID](CHANGELOG.id.md) |

## Lisensi

Kode orisinal proyek memakai GNU GPL versi 3 saja. Dependensi dan manual meter mengikuti ketentuan masing-masing. [LICENSE](LICENSE) · [NOTICE](NOTICE)
