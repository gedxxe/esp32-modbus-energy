# Build dan flash

[Bahasa Inggris](../FLASHING.md) · **Bahasa Indonesia**

Firmware **4.2.0-rc.11** memakai **Heltec WiFi LoRa 32 V3.4**, ESP32-S3FN8 dengan flash QIO 8 MB tanpa PSRAM. Layout DevKit sebelumnya melampaui kapasitas Heltec. Ekspor arsip dan catat konfigurasi dari board lama sebelum mencabutnya. Lakukan [konfigurasi awal](../../README.id.md#3-menyalakan-pertama-kali) pada Heltec. MAC pabrik menentukan SSID AP dan hostname baru.

## Build dan upload dengan PlatformIO

Untuk VS Code, pasang ekstensi PlatformIO IDE dan buka folder `firmware` di repo ini sebagai proyek. Pada pemasangan baru, jalankan dahulu `python tools/setup-core.py` dari **terminal komputer di root repo** untuk menyiapkan pioarduino Core dengan versi yang ditentukan proyek. Mulai ulang VS Code agar ekstensi memakai Core tersebut. Jika ekstensi memilih Core lain, nonaktifkan **Use Builtin PIO Core** di pengaturan workspace dan arahkan **Custom PATH** ke folder yang berisi executable `pio` yang sesuai (`%USERPROFILE%\.platformio\penv\Scripts` pada instalasi Windows standar). Tutup monitor yang memakai port CP2102, lalu pilih **PlatformIO → Project Tasks → heltec_v3 → General → Upload**. Tugas Upload mengompilasi firmware dan menulis image ke papan.

Proyek ini menetapkan platform pioarduino `55.03.311` dengan Arduino `3.3.11`. Build pertama setelah perubahan `custom_sdkconfig`, `custom_component_add` atau flag build SDK mengompilasi ulang SDK dan dapat memakan waktu sekitar 30 menit. Biarkan build selesai saat PlatformIO sedang memasang paket. Build proyek yang memakai platform `espressif32` berbeda di direktori Core PlatformIO terpisah. Contohnya, UNILAND Gas Flow Monitor mandiri memakai `espressif32@6.9.0` dengan Arduino `2.0.17` dan menyimpan paketnya di `%USERPROFILE%\.platformio-gasflow`. Batasi override direktori pada proyek yang membutuhkannya. Direktori paket bersama dapat menyebabkan framework atau alat upload Energy Station terganti oleh versi dari proyek lain.

Untuk menjalankan alur yang sama di luar VS Code, gunakan perintah berikut dari **terminal komputer di root repo**.

```text
python tools/setup-core.py
pio run -d firmware -e heltec_v3
pio run -d firmware -e heltec_v3 -t upload
pio device monitor -d firmware -e heltec_v3
```

Jika perintah PIO belum tersedia, jalankan `-m platformio` dengan interpreter yang ditampilkan setup. Cache SDK memverifikasi Mbed TLS di RAM internal, validasi tanggal sertifikat, trust bundle, dan key usage.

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

### Flash komponen rilis siap pakai dengan esptool 5

Jika PlatformIO Upload tidak tersedia, gunakan empat file komponen dari satu paket rilis. Tutup monitor serial lalu buka **terminal PowerShell di komputer, di folder yang berisi file `.bin`** (`output/firmware` di dalam ZIP rilis yang sudah diekstrak). Ganti `COM5` dengan port CP2102 Heltec. Contoh ini memakai interpreter Python dari instalasi standar Core Energy Station dan memeriksa bahwa interpreter menjalankan esptool 5 sebelum menulis ke flash. Jika esptool 5 terpasang di environment Python lain, gunakan path interpreter dari environment tersebut.

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
$espToolVersion = & $pioPython -m esptool version
if ($LASTEXITCODE -ne 0 -or ($espToolVersion -join ' ') -notmatch 'esptool v5\.') {
    throw 'Perintah ini memerlukan esptool 5.'
}

$flashArgs = @(
    '--chip', 'esp32s3', '--port', 'COM5', '--baud', '460800',
    '--before', 'default-reset', '--after', 'hard-reset',
    'write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
    '0x0', 'bootloader.bin', '0x8000', 'partitions.bin',
    '0xe000', 'boot_app0.bin', '0x10000', 'energy-station-app.bin'
)
& $pioPython -m esptool @flashArgs
if ($LASTEXITCODE -ne 0) { throw 'Upload dengan esptool gagal.' }
```

Untuk memperbarui aplikasi saja pada layout dan slot boot yang cocok, sisakan pasangan `0x10000`, `energy-station-app.bin` di `$flashArgs`. Saat mengalihkan output ke file log, atur `PYTHONIOENCODING=utf-8` sebelum menjalankan esptool agar Windows dapat menulis karakter indikator progres. Ganti pemanggilan esptool dan pemeriksaan status di atas dengan baris berikut.

```powershell
$env:PYTHONIOENCODING = 'utf-8'
& $pioPython -m esptool @flashArgs *> flash.log
if ($LASTEXITCODE -ne 0) { throw 'Upload dengan esptool gagal. Lihat flash.log.' }
```

Penghapusan seluruh chip membuat LittleFS kosong. Sebelum 4.2.0-rc.3, firmware melaporkan kegagalan mount pada partisi kosong hingga partisi tersebut diinisialisasi. Pada layout DevKit 16 MB sebelumnya, LittleFS dimulai di `0xC90000`. Mengganti tabel partisi tidak memindahkan arsip tersebut. Jalur pembaruan Heltec yang didukung tidak menjelaskan kegagalan mount berulang pada volume yang sudah ada. Simpan log upload dan status penyimpanan saat boot, lalu ikuti [pemulihan penyimpanan](POWER_LOSS.md#pemulihan-penyimpanan-dari-dashboard) sebelum memformat.

## Membuat paket rilis

Setelah perubahan dashboard, jalankan `npm ci`, `npm run build:web`, dan `npm run check:web` dengan Node 24.22.1. Build firmware dari source bersih tanpa header kredensial IoT lokal. Jalankan `python tools/package.py` dari **terminal komputer di root repo** untuk menghasilkan ZIP, binary, dan manifest SHA-256 di `output/releases`. [Diagnostik mandiri](../../examples/FortSerialDebug/README.id.md) memakai target hardware dan library FortMeter yang sama.
