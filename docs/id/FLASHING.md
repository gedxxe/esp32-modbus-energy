# Build dan flash

[Bahasa Inggris](../FLASHING.md) · **Bahasa Indonesia**

Firmware **4.2.0-rc.4** memakai **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 dengan flash QIO 8 MB tanpa PSRAM. Layout DevKit sebelumnya melampaui kapasitas Heltec. Ekspor arsip dan catat konfigurasi dari board lama sebelum mencabutnya. Lakukan [konfigurasi awal](../../README.id.md#3-menyalakan-pertama-kali) pada Heltec. MAC pabrik menentukan SSID AP dan hostname baru.

## Build dan flash

Jalankan dari **terminal komputer di root repo**. Tutup monitor yang memakai port CP2102 sebelum upload.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Jika perintah PIO belum tersedia, jalankan `-m platformio` dengan interpreter yang ditampilkan setup. Cache SDK memverifikasi Mbed TLS di RAM internal, validasi tanggal sertifikat, trust bundle, dan key usage. Build pertama membutuhkan kompilasi SDK.

USB-C bawaan melalui CP2102. Baca log di 115200 baud. Untuk masuk bootloader manual, tahan USER sambil menekan RESET, lalu lepas USER. Biarkan USER terlepas saat reset normal.

## Image rilis

| File | Offset | Fungsi |
| --- | --- | --- |
| `energy-station-factory.bin` | 0x0000 | Image gabungan untuk deployment pertama |
| `energy-station-app.bin` | 0x10000 | Aplikasi untuk layout yang cocok dengan slot boot app0 |
| `bootloader.bin` | 0x0000 | Komponen bootloader |
| `partitions.bin` | 0x8000 | Tabel partisi Heltec 8 MB |
| `boot_app0.bin` | 0xE000 | Pemilihan slot awal |

[Tabel partisi Heltec](../../firmware/heltec_8mb.csv) menempatkan LittleFS pada `0x610000–0x7EFFFF`. Untuk pembaruan rutin dengan layout ini, ekspor CSV arsip dan gunakan perintah PlatformIO `-t upload` di atas. PlatformIO menulis bootloader, tabel partisi, pemilihan aplikasi awal, dan aplikasi pada area terpisah di bawah LittleFS. Biarkan opsi **Erase All Flash Before Sketch Upload** di Arduino IDE pada **Disabled**. Nonaktifkan juga penghapusan seluruh chip pada alat flash lain. Hindari PlatformIO `-t erase`, esptool `erase-flash` atau `write-flash --erase-all`, dan `-t uploadfs` pada stasiun yang datanya masih diperlukan.

Untuk pembaruan manual, tulis image aplikasi saja pada `0x10000` jika layout Heltec yang sesuai sudah menjalankan app0. Gunakan image factory gabungan untuk pemasangan pertama. Image itu berakhir di akhir aplikasi, di bawah LittleFS, tetapi area padding-nya melintasi NVS dan dapat menghapus pengaturan, kredensial, dan checkpoint tersimpan. Jika menggunakan tabel partisi bawaan Arduino IDE, jalankan [sketch diagnostik](../../examples/FortSerialDebug/README.id.md) pada papan terpisah.

Penghapusan seluruh chip membuat LittleFS kosong. Sebelum 4.2.0-rc.3, firmware melaporkan kegagalan mount pada partisi kosong hingga partisi tersebut diinisialisasi. Pada layout DevKit 16 MB sebelumnya, LittleFS dimulai di `0xC90000`. Mengganti tabel partisi tidak memindahkan arsip tersebut. Jalur pembaruan Heltec yang didukung tidak menjelaskan kegagalan mount berulang pada volume yang sudah ada. Simpan log upload dan status penyimpanan saat boot, lalu ikuti [pemulihan penyimpanan](POWER_LOSS.md#pemulihan-penyimpanan-dari-dashboard) sebelum memformat.

## Membuat paket rilis

Setelah perubahan dashboard, jalankan `npm ci`, `npm run build:web`, dan `npm run check:web` dengan Node 24.22.1. Build firmware dari source bersih tanpa header kredensial IoT lokal. Jalankan `python tools/package.py` dari **terminal komputer di root repo** untuk menghasilkan ZIP, binary, dan manifest SHA-256 di `output/releases`. [Diagnostik mandiri](../../examples/FortSerialDebug/README.id.md) memakai target hardware dan library FortMeter yang sama.
