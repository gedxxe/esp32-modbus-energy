# Build dan flash

[Bahasa Inggris](../FLASHING.md) · **Bahasa Indonesia**

Gunakan build `heltec_v3` atau image rilis yang sesuai untuk **Heltec WiFi LoRa 32 V3.4**. Firmware **4.1.0-rc.1** memakai ESP32-S3FN8 dengan flash QIO 8 MB tanpa PSRAM. Jika mengganti DevKit, ekspor arsip dan catat setelannya sebelum melepas board lama. Layout flash DevKit melebihi kapasitas Heltec. MAC board pengganti menentukan SSID AP dan hostname. [Konfigurasi awal](../../README.id.md#3-menyalakan-pertama-kali)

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

[Layout partisi](../../firmware/heltec_8mb.csv) menyediakan dua slot aplikasi 3 MiB dan menempatkan LittleFS di 0x610000. Untuk update rutin pada layout tersebut gunakan PlatformIO. Area padding image factory melintasi NVS dan dapat menghapus pengaturan tersimpan. Cadangkan CSV sebelum perawatan. Jika partisi arsip baru gagal dimuat, ikuti [konfirmasi fisik](POWER_LOSS.md).

## Membuat paket rilis

Setelah perubahan dashboard, jalankan `npm ci`, `npm run build:web`, dan `npm run check:web` dengan Node 24.22.1. Build firmware dari source bersih tanpa header kredensial IoT lokal. Jalankan `python tools/package.py` dari **terminal komputer di root repo** untuk menghasilkan ZIP, binary, dan manifest SHA-256 di `output/releases`. [Diagnostik mandiri](../../examples/FortSerialDebug/README.id.md) memakai target hardware dan library FortMeter yang sama.
