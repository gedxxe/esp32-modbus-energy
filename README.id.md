# Midea Energy Station

[Bahasa Inggris](README.md) · **Bahasa Indonesia**

![Firmware 4.2.0-rc.1](docs/assets/badges/firmware.svg) ![Heltec V3.4](docs/assets/badges/board.svg) ![Lisensi](docs/assets/badges/license.svg)

Energy Station berjalan di **Heltec WiFi LoRa 32 V3.4**. Pilih meter listrik RS485 untuk sepuluh checkpoint kWh per hari, atau Flow meter turbin gas untuk debit langsung, alarm, dan catatan totalizer per jam. Dashboard Wi-Fi lokal dipakai untuk konfigurasi, diagnosis, dan ekspor. SX1262 bawaan dapat mengirim pembacaan listrik ke gateway Energy Station v1 dengan frekuensi awal 915,000 MHz. Pencatatan tetap berjalan tanpa jaringan.

## 1. Sambungan hardware

Ikuti [tabel pin dan pad Rev.3](docs/id/WIRING.md) dan [diagram sambungan](docs/assets/wiring-overview.svg). Hubungkan DI RS485 ke GPIO47, RO ke GPIO48, dan DE serta /RE yang disatukan ke GPIO4. Pasang DS3231 ke GPIO6 SDA dan GPIO7 SCL. GPIO5 menggerakkan input I/O modul buzzer pasif tiga pin. Modul eksternal memakai 3V3 dan GND bersama. OLED dan radio sudah terpasang di Heltec.

## 2. Build dan upload

Ikuti [panduan flashing Heltec](docs/id/FLASHING.md) untuk layout flash 8 MB dan offset masing-masing image. Environment PlatformIO yang dipakai adalah `heltec_v3`. Build dipin ke pioarduino 55.03.311, Core 6.1.19, Arduino ESP32 3.3.11, dan ESP-IDF 5.5.5.

## 3. Menyalakan pertama kali

1. Hubungkan HP ke **Midea Engineering-XXXXXXXXXXXX** dengan password **betahdijre12345**, lalu buka **http://192.168.4.1**. Akhiran SSID berasal dari Device ID board. Footer dashboard menampilkan versi perangkat lunak dan target Heltec.
2. Untuk listrik, pilih **Meter listrik** di **Koneksi meter → Mode meter**, lalu pilih [profil listrik](docs/id/METER_PROFILES.md), cocokkan alamat Modbus dan format serial, pilih arah manual, lalu simpan. Perekaman pada unit baru membutuhkan penyimpanan eksplisit. Balasan FC03 menunjukkan komunikasi. Binding perangkat dan pembacaan energi tetap diverifikasi tersendiri.
3. Atur DS3231 secara eksplisit dari **Perangkat & arsip** dan periksa jam WIB. Untuk partisi arsip yang dipastikan kosong, ikuti [prosedur inisialisasi fisik](docs/id/POWER_LOSS.md). Ekspor data yang masih dapat dipulihkan sebelum perawatan.
4. Atur **Wi-Fi** dan **LoRa uplink** secara terpisah dari **Perangkat & arsip**. Tekan singkat tombol USER untuk berpindah halaman OLED. Halaman **WI-FI / LORA** menampilkan IP station, IP AP, dan status radio.

Pilih Meter listrik atau Flow meter turbin gas dari **Koneksi meter → Mode meter**. Panduan ini mencakup gauge, alarm, riwayat per jam, pengiriman HTTPS, dan peta register. [Panduan flow meter](docs/id/FLOW_METER.md)

## Operasi dan perawatan

- [Dashboard dan API](docs/id/WEB.md) · [Wi-Fi Enterprise](docs/id/ENTERPRISE_WIFI.md) · [LoRa bawaan](docs/id/LORA.md) · [Protokol gateway](docs/id/LORA_PROTOCOL.md)
- [Pencatatan checkpoint](docs/id/CHECKPOINTS.md) · [Pemulihan listrik dan penyimpanan](docs/id/POWER_LOSS.md) · [OLED dan USER](docs/id/OLED.md)
- [Pencarian meter](docs/id/METER_DISCOVERY.md) · [Diagnostik](docs/id/DIAGNOSTICS.md) · [Sketch mandiri](examples/FortSerialDebug/README.id.md)
- [Arsitektur](docs/id/DESIGN.md) · [Rilis dan migrasi](CHANGELOG.id.md) · [Verifikasi dan uji lapangan](docs/id/VALIDATION.md)

Kode asli proyek memakai GPL-3.0-only. Lihat [LICENSE](LICENSE) dan [pemberitahuan pihak ketiga](NOTICE).
