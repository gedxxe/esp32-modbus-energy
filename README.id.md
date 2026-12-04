# Midea Energy Station

[English](README.md) · **Bahasa Indonesia**

![Firmware 4.2.0-rc.10](docs/assets/badges/firmware.svg) ![Heltec V3.4](docs/assets/badges/board.svg) ![Lisensi](docs/assets/badges/license.svg)

Heltec WiFi LoRa 32 V3.4 membaca satu meter RS485 melalui Modbus RTU. Mode listrik mencatat sepuluh angka kWh kumulatif setiap hari. Mode gas menampilkan debit, tekanan, dan suhu, mengaktifkan alarm yang dipilih, serta mencatat angka totalizer setiap pergantian jam. Pencatatan lokal tetap berjalan saat router atau browser terputus.

## 1. Sambungkan perangkat

| Modul | Sambungan Rev.5 |
| --- | --- |
| Modul RS485 3,3 V | GPIO42 → DI, GPIO40 ← RO, GPIO41 → DE dan /RE yang disatukan |
| DS3231 | GPIO6 → SDA, GPIO7 → SCL |
| Modul buzzer pasif | GPIO5 → I/O |
| Modul eksternal | 3V3 dan GND bersama |
| Meter Fort | RS485 A → 58/A, B → 59/B |

Lihat [panduan wiring](docs/id/WIRING.md) untuk posisi pad, batas catu daya, dan ketentuan RS485. Periksa [profil meter listrik](docs/id/METER_PROFILES.md) atau [panduan flow meter](docs/id/FLOW_METER.md) untuk terminal meter lain.

## 2. Flash Heltec

Gunakan environment PlatformIO `heltec_v3` atau image rilis yang sesuai untuk Heltec 8 MB. [Panduan flashing](docs/id/FLASHING.md) memuat perintah, offset, dan langkah pencadangan. Lepaskan tombol USER saat reset normal.

## 3. Menyalakan pertama kali

1. Sambungkan HP ke **Midea Engineering-XXXXXXXXXXXX** dengan kata sandi **betahdijre12345**, lalu buka **http://192.168.4.1**. Akhiran SSID adalah ID perangkat dari pabrik. Pilih **EN / ID** di bagian atas dashboard untuk mengganti bahasa.
2. Buka **Koneksi meter → Mode meter**, pilih jenis meter, lalu simpan. Untuk **Meter listrik**, pilih model yang terpasang, isi alamat dan format serial dari menu meter, pilih **Arah manual** untuk Rev.5, lalu simpan koneksinya. Unit baru memerlukan penyimpanan ini sebelum mulai membaca. ACR dan APM juga perlu ikatan ke perangkat tersimpan yang sudah diverifikasi. [Profil meter](docs/id/METER_PROFILES.md) · [Pencarian dan pengikatan perangkat](docs/id/METER_DISCOVERY.md)
3. Untuk **Flow meter turbin gas**, isi ID, baud, dan interval polling. Simpan, lalu bandingkan debit serta total di dashboard dengan tampilan meter. Atur skala dial dan aktifkan alarm sesuai kebutuhan instalasi. [Pengaturan flow meter](docs/id/FLOW_METER.md#pilih-dan-baca-meter)
4. Periksa waktu dan status penyimpanan sebelum mengandalkan pencatatan terjadwal. Jika arsip gagal dimuat, coba muat ulang dan restart dari dashboard. Format menghapus arsip LittleFS dan memerlukan percobaan muat ulang yang gagal serta konfirmasi dengan mengetik di dashboard, atau konfirmasi fisik. [Pemulihan penyimpanan](docs/id/POWER_LOSS.md#pemulihan-penyimpanan-dari-dashboard)
5. Jika stasiun restart tanpa diduga, buka **Device** dan baca alasan reset. Catatan crash tersimpan menampilkan task yang mengalami fault beserta backtrace, dan core dump dapat diunduh dari access point stasiun. [Diagnosis crash](docs/id/CRASH_DIAGNOSIS.md)

## Penggunaan harian

| Keperluan | Buka |
| --- | --- |
| Melihat pembacaan dan umur sampel | **Ringkasan**. Pada mode listrik, **Rincian meter** menampilkan register dan rasio. |
| Mengunduh kWh kumulatif | **Checkpoint kWh terjadwal**. Periksa tanggal, pilih shift, lalu unduh CSV. Buka bagian riwayat untuk hari sebelumnya. |
| Memeriksa konsumsi gas | **Konsumsi per jam**. Pilih 24 atau 48 jam. Jam kosong berarti pasangan pembacaan yang dibutuhkan tidak tersedia. |
| Memeriksa komunikasi RS485 | Buka **Aktivitas RS485**. Untuk pembacaan mentah, scan, atau pemilihan perangkat tersimpan, buka **Koneksi meter**. |
| Mencari IP yang aktif | Buka **Perangkat & arsip → Koneksi Wi-Fi**, atau tekan USER hingga halaman **WI-FI / LORA** tampil di OLED. |

Image publik mencatat data secara lokal. Pengiriman ke situs memakai `iot_credentials.local.h` privat untuk perangkat dan profil meter yang terdaftar. Simpan header unduhan tanpa perubahan di `firmware/include/`, lalu build image perangkat secara privat. [Pengaturan HTTPS](docs/id/IOT_HTTPS.md) · [Koneksi website dan penamaan](docs/id/WEBSITE_CONNECTION.md) · [Pendaftaran node gas](docs/id/FLOW_METER.md#daftarkan-node-ke-situs)

## Pemecahan masalah

- Jika dashboard tidak terbuka, lihat alamat aktif pada OLED. Jika dashboard terbuka tetapi meter terputus, periksa A/B, alamat meter, baud, dan parity. Simpan koneksi sebelum memperluas scan. [Dashboard](docs/id/WEB.md) · [Diagnostik](docs/id/DIAGNOSTICS.md)
- Jika checkpoint atau data per jam kosong, periksa jam perangkat, penyimpanan, dan apakah pengukuran sedang dijeda saat jadwal. [Checkpoint kWh](docs/id/CHECKPOINTS.md) · [Catatan gas per jam](docs/id/FLOW_METER.md#catatan-per-jam-dan-alarm)
- Ikuti panduan Enterprise atau LoRa saat commissioning jaringan, lalu catat hasil koneksi yang terlihat. [Wi-Fi Enterprise](docs/id/ENTERPRISE_WIFI.md) · [LoRa](docs/id/LORA.md) · [Verifikasi dan uji lapangan](docs/id/VALIDATION.md)

## Referensi build

Versi build yang dipatok adalah pioarduino 55.03.311, PlatformIO Core 6.1.19, Arduino ESP32 3.3.11, dan ESP-IDF 5.5.5, dengan komponen ESP-IDF espressif/esp-dl dipatok ke 3.3.15 karena 3.3.16 membuat build SDK dari awal gagal. Pustaka yang digunakan adalah ModbusMaster 2.0.1 + fort.1, Adafruit SSD1306 2.5.13, GFX 1.11.11, BusIO 1.17.0, RTClib 2.1.4, ArduinoJson 7.3.1, RadioLib 7.8.1, dan [Adaptive-LoRa (salinan upstream, GPL-3.0-only, e6181be)](docs/id/ADAPTIVE_LORA.md).

[Arsitektur](docs/id/DESIGN.md) · [OLED dan USER](docs/id/OLED.md) · [Protokol gateway](docs/id/LORA_PROTOCOL.md) · [Diagnostik mandiri](examples/FortSerialDebug/README.id.md) · [Riwayat rilis](CHANGELOG.id.md)

Kode asli proyek memakai GPL-3.0-only. Lihat [LICENSE](LICENSE) dan [pemberitahuan pihak ketiga](NOTICE).
